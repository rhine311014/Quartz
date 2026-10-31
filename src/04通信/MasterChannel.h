#pragma once
// 20260913 ZJH M4-P1 Task4：主站通道。Quartz 主动连 PLC，一次读写走一次请求应答往返。
//
// 【线程模型】独占一条 WorkerHost 线程，传输的 socket 只活在那条线程上。
// 工位线程调 readWords 时，把请求经 WorkerHost::invoke 投过去，再在信号量上等结果。
// 用 invoke 而不是定时器轮询，是为了**没有轮询延迟**——请求一到事件循环立刻醒。
//
// 【绝不能做的事】不得在通道线程里跑死循环。WorkerHost::stop() 靠向 worker 队列投递
// onStopping 与 quit 来收尾，占住事件循环会让 stop() 超时走 terminate 并记 Fatal。
// 由此推出一条硬约束：nRequestTimeoutMs 必须小于 WorkerHost::stop 的 3000 ms 缺省，
// 否则一次卡住的请求就能把停机拖成强制终止。构造时钳到 2000。
//
// 【超时的唯一处置】关连接、进退避重连、报错。**绝不重发**——重发会让 PLC 侧的写操作
// 重复执行（架构设计 §7.2 明文）。
// 20261005 ZJH BV 复刻（评审 R1/R2）：选项 bKeepLinkOnTimeout 打开时例外——超时只作废这一笔、链路保持，
// 「超时之后一直没恢复」由调用方经 reopenIfFaulted（BV 心跳的 ReOpenComm）关掉重开。重发照样绝不做。
#include "CommMonitor.h"
#include "ICommChannel.h"
#include "IProtocol.h"
#include "ITransport.h"
#include "WorkerHost.h"
#include <QMutex>      // 20260929 ZJH ③ 修复（P0-2）：m_hostMutex
#include <QString>
#include <QSemaphore>
#include <atomic>
#include <functional>   // 20260927 ZJH ③-P0：重启工厂
#include <memory>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

// 20261031 ZJH 主站通道的选项：超时、地址前缀、流水容量、停机时限、重连间隔与超时口径
struct MasterChannelOptions {
    // 20260913 ZJH 单次请求（发出到收全应答）的上限。构造时钳到 [50, 2000]，理由见文件头
    int     nRequestTimeoutMs = 1000;
    int     nConnectTimeoutMs = 1000;  // 20261031 ZJH 单次连接尝试的上限，非正值按 1 s
    // 20260913 ZJH ICommAccess 给的地址是数字，协议要的是 "D100" 这样的软元件名。
    // 这里配前缀：MC 3E 常配 "D"，PC-Link 常配 "DM"，Modbus 留空（它本来就是数字地址）
    QString strAddrPrefix;
    int     nMonitorCapacity = 200;  // 20261031 ZJH 收发流水环的容量（条）
    // 20260929 ZJH ③ 修复（P0-1）：停机时等通道线程收尾的上限（WorkerHost::stop 的参数），过了就强杀并置毒。
    // 生产一律用缺省 3000（nRequestTimeoutMs / nConnectTimeoutMs 都钳在 2000 以内，正常收尾等不满）；用例把它调短造强杀
    int     nStopTimeoutMs = 3000;
    // 20261005 ZJH BV 复刻 S-FRM-05：断线后的重连间隔。0（缺省）= 原来的退避表 1/2/4/8/10 s；
    // 正数 = 每次都按这个固定间隔重试（BV 是心跳 1500 ms 一次 ReOpenComm，导入 BV 配置时填 1500）。
    // 构造时钳到 [100, 10000]：再短会把 PLC 与自己都打满，再长现场会以为视觉死了
    int     nReconnectIntervalMs = 0;
    // 20261005 ZJH BV 复刻 S-FRM-05 / S-MV-02（评审 R1/R2）：超时不断链。false（缺省）= 原行为：读写超时即关连接、进重连；
    // true = 超时只作废这一笔，链路照旧开着——迟到的应答由下一笔发送前的 discardInput 丢掉（BV 发送前清接收队列，BVA.cpp:1090-1094）；
    // 只有写不出去、对端断开、分帧自相矛盾才断链。「超时之后一直没恢复」的重连交给 reopenIfFaulted（BV 心跳里的 ReOpenComm）。
    // BV 口径的通道（P1-3 导入）置真：BV 接收超时只把通信状态记成超时、不关套接字（BVA.cpp:1040-1043），
    // MMVA 等到位时下一轮照样在原链路上读（VA.cpp:40085-40098）；超时即断链的话 MMVA 下一笔必然撞上「链路未连接」而失败
    bool    bKeepLinkOnTimeout = false;
};

// 20261031 ZJH 主站通道：传输加协议，独占一条通道线程，一次读写走一次请求应答
class MasterChannel final : public ICommChannel {
public:
    // 20261031 ZJH 构造：通道名、传输、协议与选项，传输与协议先由本类保管，start 时交给通道线程
    MasterChannel(QString strName,
                  std::unique_ptr<ITransport> pTransport,
                  std::unique_ptr<IProtocol>  pProtocol,
                  MasterChannelOptions        opts);
    ~MasterChannel() override;  // 20261031 ZJH 析构时先停通道线程（工作对象持有指向本类成员的指针）

    MasterChannel(const MasterChannel&) = delete;  // 20261031 ZJH 不可拷贝：持有线程、传输与协议
    MasterChannel& operator=(const MasterChannel&) = delete;  // 20261031 ZJH 不可拷贝赋值，理由同上

    // 20260913 ZJH 起通道线程，并**等第一次连接尝试做完**再返回。
    // 「等」是有意的：不等的话调用方 start 之后立刻问 state() 会读到 Offline（开链路发生在
    // 工作线程的 onStarted 里），装配层也没法在 startAll 之后报告「哪几条通道通了」。
    // **首次连不上不算失败**——PLC 后上电是产线常态，不该让整个方案起不来；那种情况下
    // 只记 Warn 并进退避重连，start 仍返回 true。只有「压根没法起线程」才返回 false
    bool start(QString* pErr);
    void stop();  // 20261031 ZJH 停通道线程，传输与协议随线程一起销毁，强杀收场就置毒
    bool isRunning() const;  // 20261031 ZJH 通道线程是否在跑，任意线程可问

    // 20260927 ZJH ③ P2：地址拼法与三句报错文案——通道自己与试跑校验件（CommDryRun）共用，两边永远一字不差
    // 数字地址 → 协议要的软元件名。Modbus 前缀为空即纯数字，MC 3E 配 "D"，PC-Link 配 "DM"
    static QString deviceAddress(const QString& strPrefix, int nAddr) { return strPrefix + QString::number(nAddr); }
    // 协议编不出写 / 读请求（字数超协议上限、地址解析不了）
    static QString writeEncodeError(const QString& strProtocol, const QString& strAddr, int nCount) {
        // 20261031 ZJH 拼出写请求编码失败的文案，带协议、地址与字数
        return QCoreApplication::translate("MasterChannel", "协议 %1 无法编码写请求（地址 %2 数量 %3）").arg(strProtocol, strAddr).arg(nCount);
    }
    // 20261031 ZJH 读请求编不出时的报错文案
    static QString readEncodeError(const QString& strProtocol, const QString& strAddr, int nCount) {
        // 20261031 ZJH 拼出读请求编码失败的文案，带协议、地址与字数
        return QCoreApplication::translate("MasterChannel", "协议 %1 无法编码读请求（地址 %2 数量 %3）").arg(strProtocol, strAddr).arg(nCount);
    }
    // 读取数量不为正
    static QString readCountError(int nCount) { return QCoreApplication::translate("MasterChannel", "读取数量必须为正，收到 %1").arg(nCount); }

    // 20260927 ZJH ③-P0：重启用的工厂。传输与协议在 start 时交给工作线程、stop 时随线程一起销毁，
    // 没有工厂的通道停过就再也起不来（「已停止过，不能重复启动」）——运行画面「停止」再「启动」必然失败。
    // 给了工厂，start 发现手里的已经交出去了就现造一份新的。只在 start 之前调（通道池 build 时），不与 start 并发
    using TransportFactory = std::function<std::unique_ptr<ITransport>()>;
    using ProtocolFactory  = std::function<std::unique_ptr<IProtocol>()>;  // 20261031 ZJH 现造协议对象的工厂
    void setRestartFactories(TransportFactory fnTransport, ProtocolFactory fnProtocol);  // 20261031 ZJH 给重启工厂，只在 start 之前调

    QString   name() const override { return m_strName; }                  // 20261031 ZJH 通道名
    LinkState state() const override { return m_state.load(std::memory_order_relaxed); }  // 20261031 ZJH 链路状态：通道线程写，任意线程读

    // 20261005 ZJH BV 复刻 P1-2：多一个可选出参 pKind（失败分类，见 CommErrorKind）。成功写 None
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr,
                   CommErrorKind* pKind = nullptr) override;
    // 20261031 ZJH 从 nAddr 起连续写：失败写 pErr，pKind 非空时回失败分类
    bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr,
                    CommErrorKind* pKind = nullptr) override;
    // 20261005 ZJH BV 复刻 S-FRM-02（评审 R3）：同 readWords，但被 PLC 拒绝时不补发开链路（BV 只在轮询读指令块时补发）
    bool readWordsNoLinkOpen(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr,
                             CommErrorKind* pKind = nullptr) override;
    // 20261005 ZJH BV 复刻 S-FRM-05（评审 R1/R2）：上一笔超时后还没恢复就关掉重开（只在 bKeepLinkOnTimeout 下有动作）。
    // 只投递不等：之后的读写在通道线程的同一队列里排在它后面，顺序天然保证
    void reopenIfFaulted() override;
    bool sendBytes(const QByteArray& data, QString* pErr) override;  // 20261031 ZJH 按协议套壳后单向发出，不等应答
    // 20261005 ZJH BV 复刻 P1-2：协议的单帧上限。构造时从协议对象抄一份（协议在 start 时交给工作线程，之后本类摸不到它；
    // 重启工厂按同一份配置现造，上限不会变）
    int  maxWordsPerRequest() const override { return m_nMaxWords; }

    const CommMonitor& monitor() const { return m_monitor; }  // 20261031 ZJH 收发流水，供界面与用例读
    // 20260913 ZJH 已经重连了多少次，供界面与错误文案用（「重连中，已重试 N 次」）
    int retryCount() const { return m_nRetry.load(std::memory_order_relaxed); }

private:
    class Worker;  // 20261031 ZJH 活在通道线程上的那一半：持有传输与协议，执行交换
    struct Exchange;  // 20261031 ZJH 一笔交换：调用线程建、通道线程填

    // 20261005 ZJH BV 复刻 P1-2：多回填失败分类（pKind 可空）
    bool submit(const std::shared_ptr<Exchange>& pEx, QString* pErr, CommErrorKind* pKind);
    // 20261005 ZJH 评审 R3：两种读的共同实现；bOpenLinkOnReject = 被 PLC 拒绝时是否允许按协议补发开链路
    bool readImpl(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr, CommErrorKind* pKind, bool bOpenLinkOnReject);

    const QString                           m_strName;         // 20261031 ZJH 通道名
    MasterChannelOptions                    m_opts;            // 20261031 ZJH 通道选项，构造时已钳位
    int                                     m_nMaxWords = 0;   // 20261005 ZJH 协议单帧上限的副本（构造时抄，见 maxWordsPerRequest）
    // 20260913 ZJH 传输与协议在 start() 时交给 Worker；start 之前先由本类保管
    std::unique_ptr<ITransport>             m_pPendingTransport;
    std::unique_ptr<IProtocol>              m_pPendingProtocol;  // 20261031 ZJH start 之前保管的协议对象
    TransportFactory                        m_fnTransport;   // 20260927 ZJH ③-P0：重启时现造传输；空 = 一次性通道（旧行为）
    ProtocolFactory                         m_fnProtocol;    // 20260927 ZJH ③-P0：重启时现造协议；空 = 一次性通道（旧行为）
    std::unique_ptr<foundation::WorkerHost> m_pHost;         // 20261031 ZJH 通道线程的宿主，start 时建、stop 时摘下销毁
    // 20260913 ZJH 归 WorkerHost 所有（线程收尾时 deleteLater），本类只借用。
    // 借用是安全的：投递到 worker 队列的仿函数一定在 deleteLater 之前被处理
    Worker*                                 m_pWorker = nullptr;
    // 20260929 ZJH ③ 修复（P0-2）：护住上面两个指针的发布与读取。写只在控制线程（start / stop），读在任意线程（submit：
    // 工位线程、件号源线程）——原来 stop 的 reset 与 submit 的 invoke 没有互斥，启动失败回滚时件号源还在轮询就是一次释放后使用。
    // 只在摘 / 挂指针与投递时持有，停机的等待与请求的等待都在锁外
    mutable QMutex                          m_hostMutex;
    // 20260929 ZJH ③ 修复（P0-1）：上一次 stop 是强杀收场的——之后 start 一律拒绝（只在控制线程读写）
    bool                                    m_bPoisoned = false;

    // 20260913 ZJH 这两个成员由 Worker 持指针写、由任意线程读，所以放在**本类**而不是 Worker 里：
    // 本类的析构会先 stop()（等线程退出），保证 Worker 绝不会比它们活得久
    std::atomic<LinkState> m_state{LinkState::Offline};
    std::atomic<int>       m_nRetry{0};  // 20261031 ZJH 已重连的次数，界面与报错文案用
    mutable CommMonitor    m_monitor;    // 20261031 ZJH 收发流水：通道线程经指针写，界面经 monitor 读
    // 20260913 ZJH onStarted 跑完（无论连上没连上）由 Worker 释放一次，start() 在此等。
    // 与上面两个成员同理放在本类：本类析构会先 stop()，保证 Worker 不会比它活得久
    QSemaphore             m_readySem{0};
};

}   // namespace quartz::comm
