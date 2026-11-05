#pragma once
// ============================================================================
// 20261012 ZJH Q9a 文本通道（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.5、裁定 Q9a-R3 / R4 / R8）：
// 一行一问一答 + 对端主动来的行。给机械手控制器的通用 TCP 文本协议用（运动输出、机器人请求）。
//
// 【线程】每次 start 独占一条 WorkerHost 线程；传输由工厂**在通道线程上**现造（socket、监听都有线程亲和：
//   服务端传输的 QTcpServer 是值成员，在别的线程造出来再到通道线程上监听会撞套接字通知器的线程检查），stop 时随线程销毁。
//   线程上一个定时器每 nPollMs 跑一拍：客户端传输没连着就按退避重连（1/2/4/8/10 s，或固定间隔）；连着就零等待地读，按结束符切行进队列。
//   服务端传输（对端连进来）在 start 时开始监听，读的时候顺带收新连接（只留一个活动连接，新踢旧，同 TcpServerTransport）。
// 【一问一答】request：在通道线程上**一步**做完「丢掉还没读的输入、半行与队列里的行 → 写这一行」（读循环插不进来：
//   写之前已经到的陈旧行绝不会被当成这一笔的应答），再在调用方线程上等队列里的下一行；单次应答时限钳到 [50, 2000] ms、**从写完算**；
//   **超时不重发**、链路照旧开着。迟到的应答若在下一笔写之前到，由下一笔发送前丢掉；**在那之后才到的分不出来**（文本协议没有序号）——
//   上层要自己兜（机械手驱动：到位行之后读一次位姿核对，见 AsmRobotDrive）。
//   一次 request 最长 = 等通道线程轮到并写完（≤ 1 s 写时限 + 250 ms 余量；通道线程正在写别的时再加 ≤ 2 s）+ 应答时限（Q9a 评审 A-M2）。
//   等应答时通道被停：报「停了（这一行已经发出）」，不算超时。
// 【对端主动来的行】进队列（上限 nQueueMax 行，满了丢最旧并记日志），takeLine 取；stop 叫醒正在等的人。
// 【断线】对端「发完一行就断」时这一行照收（判断线之前先把传输缓冲里已到的读干净、切行）；服务端换了连接时，旧连接没收完的半行丢掉。
// 【字读写】文本通道不读写字（报错点名，试跑校验件说同一句）；sendBytes 原样发（「发送结果」算子能往文本通道发）。
// 【重启】停过可以再 start（通道池停线再启动）；上一次 stop 是强杀收场就置毒、拒绝再启动（同主站：被杀的线程可能还占着 socket）
// ============================================================================
#include "ICommChannel.h"
#include "ITransport.h"
#include "TextTerminator.h"   // 20261012 ZJH 结束符（与配置共用）
#include "WorkerHost.h"

#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QString>
#include <QWaitCondition>
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::comm {

// 20261031 ZJH 文本通道选项：结束符、是否服务端、各项时限、队列上限、重连间隔
struct TextChannelOptions {
    TextTerminator eTerminator = TextTerminator::CrLf;   // 20261012 ZJH 结束符
    bool bServer = false;            // 20261012 ZJH 传输是服务端（对端连进来）：start 时开始监听，监听失败 start 报错
    int  nConnectTimeoutMs = 1000;   // 20261012 ZJH 客户端连一次的时限（传输自己用；这里只决定 start 等第一拍多久）
    int  nPollMs = 5;                // 20261012 ZJH 读循环一拍（钳到 [1, 50]）
    int  nQueueMax = 256;            // 20261012 ZJH 对端主动来的行最多留几行（钳到 [16, 4096]）
    int  nReconnectIntervalMs = 0;   // 20261012 ZJH 0 = 退避 1/2/4/8/10 s；正数 = 固定间隔（钳到 [100, 10000]）
    int  nStopTimeoutMs = 3000;      // 20261012 ZJH 停机时等通道线程收尾的上限
};

// 20261031 ZJH 文本通道：一行一问一答加对端主动来的行，独占一条通道线程，不读写字
class TextChannel final : public ICommChannel {
public:
    using TransportFactory = std::function<std::unique_ptr<ITransport>()>;   // 20261012 ZJH 每次 start 在通道线程上调一次

    TextChannel(QString strName, TransportFactory fnMakeTransport, TextChannelOptions opts);  // 20261031 ZJH 构造：通道名、传输工厂与选项（选项在这里钳位）
    ~TextChannel() override;  // 20261031 ZJH 析构时停通道线程
    TextChannel(const TextChannel&) = delete;  // 20261031 ZJH 不可拷贝：持有线程与队列
    TextChannel& operator=(const TextChannel&) = delete;  // 20261031 ZJH 不可拷贝赋值，理由同上

    // 20261012 ZJH 起通道线程（等第一拍做完再返回）。客户端首连不上不算失败（进退避重连，同主站）；服务端监听失败返回 false（我方配置问题，同从站）
    bool start(QString* pErr);
    void stop();                 // 20261012 ZJH 停并等线程收尾（幂等）；叫醒正在 takeLine / request 里等的人
    bool isRunning() const;      // 20261031 ZJH 通道线程是否在跑
    bool isServer() const { return m_opts.bServer; }   // 20261012 ZJH Q9a 评审 B-5：对端连进来（界面说「等机械手连进来」）

    // ---- ICommChannel ----
    QString   name() const override { return m_strName; }
    LinkState state() const override { return m_eState.load(); }  // 20261031 ZJH 链路状态：通道线程写，任意线程读
    // 20261031 ZJH 不读写字：恒返回假并说明原因
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr, CommErrorKind* pKind = nullptr) override;
    // 20261031 ZJH 不读写字：恒返回假并说明原因
    bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr, CommErrorKind* pKind = nullptr) override;
    int  maxWordsPerRequest() const override { return 0; }   // 20261012 ZJH 不读写字
    bool sendBytes(const QByteArray& data, QString* pErr) override;   // 20261012 ZJH 原样发（不加结束符）

    // ---- 文本 ----
    // 20261012 ZJH 一问一答：丢旧 → 发一行（自动加结束符）→ 等下一行（时限从写完算）；超时 *pbTimeout = true（不重发、不断链）；等的时候停了不算超时
    bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, QString* pErr, bool* pbTimeout = nullptr);
    bool sendLine(const QByteArray& line, QString* pErr);   // 20261012 ZJH 只发一行（自动加结束符）
    bool takeLine(QByteArray* pLine, int nWaitMs);          // 20261012 ZJH 取一行对端主动来的（最多等 nWaitMs；没在跑立刻返回假）
    void discardLines();                                    // 20261012 ZJH 丢掉队列里的行
    int  queuedLines() const;                               // 20261012 ZJH 队列里几行（用例）
    int  droppedLines() const { return m_nDropped.load(); }  // 20261012 ZJH 队列满丢掉的行数（用例与诊断）

    static QByteArray terminatorBytes(TextTerminator e);    // 20261012 ZJH 结束符的字节
    static QString    wordsRefusedText(const QString& strName);   // 20261012 ZJH 「文本通道不读写字」（通道与试跑校验件同一句）

private:
    class Worker;  // 20261031 ZJH 活在通道线程上的那一半：持有传输，跑读循环与重连
    friend class Worker;                     // 20261031 ZJH 让它直接读写本类的选项、状态与队列
    // 20261012 ZJH 在通道线程上跑 fn 并等它做完（最多 nWaitMs + 一截余量）；线程没起 / 停了返回 false
    bool runOnWorker(const std::function<bool(Worker*, QString*)>& fn, int nWaitMs, QString* pErr);
    void pushLine(const QByteArray& line);   // 20261012 ZJH 通道线程收到一行：进队列（满了丢最旧）

    const QString                 m_strName;          // 20261012 ZJH 通道名
    const TransportFactory        m_fnMakeTransport;  // 20261012 ZJH 传输工厂（每次 start 在通道线程上调）
    const TextChannelOptions      m_opts;             // 20261012 ZJH 选项（已钳）
    mutable QMutex                m_mutexLife;        // 20261012 ZJH 护 m_pHost / m_pWorkerRaw / m_bPoisoned
    std::unique_ptr<foundation::WorkerHost> m_pHost;  // 20261012 ZJH 通道线程（没在跑为空）
    Worker*                       m_pWorkerRaw = nullptr;   // 20261012 ZJH 通道线程那一半（借用；stop 一开始就清空）
    bool                          m_bPoisoned = false;      // 20261012 ZJH 上次停机是强杀：拒绝再启动
    std::atomic<LinkState>        m_eState{LinkState::Offline};   // 20261012 ZJH 链路状态
    mutable QMutex                m_mutexQueue;       // 20261012 ZJH 护 m_lstQueue / m_bClosed
    QWaitCondition                m_condQueue;        // 20261012 ZJH 有新行 / 停了
    QList<QByteArray>             m_lstQueue;         // 20261012 ZJH 对端来的行（最早在前）
    bool                          m_bClosed = true;   // 20261012 ZJH 没在跑（takeLine 不等）
    std::atomic<int>              m_nDropped{0};      // 20261012 ZJH 队列满丢掉的行数
};

}   // namespace quartz::comm
