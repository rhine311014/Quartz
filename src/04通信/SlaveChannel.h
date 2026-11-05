#pragma once
// 20260913 ZJH M4-P3 Task11：Modbus 从站通道。Quartz 监听端口维护一份寄存器映像，PLC 主动来读写。
//
// 【为什么要有从站形态】很多现场是 PLC 做主、视觉做从。只做主站接不上那类线。
// 更要紧的是**延迟**：算子写结果只是加锁碰一段内存，不进网络、不换线程，亚微秒级；
// PLC 在自己的扫描周期里来取。主站形态每次读写都是一次网络往返，毫秒级。
// 高速产线上「视觉算完立刻要给运动轴」的场合应当用这一种。
//
// 【两条互不干扰的路径】
//   算子侧：readWords / writeWords 在**调用者线程**直接读写 RegisterImage。
//   网络侧：QTcpServer::newConnection 与 socket 的 readyRead 在通道线程由事件循环驱动，
//           解出请求后从同一份映像取数应答。纯事件驱动，不阻塞。
//
// 从站没有「主动发一条报文」这个语义，故 sendBytes 一律拒绝。
#include "CommMonitor.h"
#include "ICommChannel.h"
#include "RegisterImage.h"
#include "WorkerHost.h"
#include <QSemaphore>
#include <QString>
#include <atomic>
#include <memory>

namespace quartz::comm {

// 20261031 ZJH 从站通道选项：监听端口、单元号、映像字数、流水容量
struct SlaveChannelOptions {
    quint16 nPort = 502;             // 20260913 ZJH 传 0 让 OS 挑，用例靠它避开端口占用
    quint8  nUnitId = 1;             // 20261031 ZJH 本从站的单元号，请求的单元号不符回异常
    int     nRegisterSize = 512;     // 20261031 ZJH 寄存器映像的字数
    int     nMonitorCapacity = 200;  // 20261031 ZJH 收发流水环的容量（条）
};

// 20261031 ZJH Modbus 从站通道：通道线程监听并应答 PLC，算子在调用者线程直接读写映像
class SlaveChannel final : public ICommChannel {
public:
    SlaveChannel(QString strName, SlaveChannelOptions opts);  // 20261031 ZJH 构造：建映像与流水，不起线程、不开端口
    ~SlaveChannel() override;  // 20261031 ZJH 析构时停通道线程

    SlaveChannel(const SlaveChannel&) = delete;               // 20261031 ZJH 不可拷贝：持有线程与映像
    SlaveChannel& operator=(const SlaveChannel&) = delete;    // 20261031 ZJH 不可拷贝赋值，理由同上

    // 20260913 ZJH 起监听。端口占用等**配置性失败**返回 false——那不是「对方还没上电」，
    // 是我方起不来，必须让装配层看见
    bool start(QString* pErr);
    void stop();  // 20261031 ZJH 停通道线程、关监听，映像保留
    bool isRunning() const;  // 20261031 ZJH 通道线程是否在跑

    QString   name() const override { return m_strName; }  // 20261031 ZJH 通道名
    LinkState state() const override { return m_state.load(std::memory_order_relaxed); }  // 20261031 ZJH 有主站连着为 Connected，否则 Offline

    // 20261005 ZJH BV 复刻 P1-2：多一个可选出参 pKind（失败分类）。从站读写只碰映像，唯一的失败是越界 / 数量不对 → Encode
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr,
                   CommErrorKind* pKind = nullptr) override;
    // 20261031 ZJH 在调用者线程直接写映像：写零个字直接成功，越界返回假
    bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr,
                    CommErrorKind* pKind = nullptr) override;
    bool sendBytes(const QByteArray& data, QString* pErr) override;  // 20261031 ZJH 从站不发字节，恒返回假并说明原因
    // 20261005 ZJH BV 复刻 P1-2：从站一次读写的上限就是映像字数（再多必然越界），不受协议帧长限制——不进网络
    int  maxWordsPerRequest() const override { return m_opts.nRegisterSize; }

    quint16            boundPort() const { return m_nBoundPort.load(std::memory_order_relaxed); }  // 20261031 ZJH 实际监听的端口，没在监听为 0
    const CommMonitor& monitor() const { return m_monitor; }  // 20261031 ZJH 收发流水，供界面与用例读

private:
    class Worker;  // 20261031 ZJH 活在通道线程上的那一半：监听、收请求、按映像应答

    const QString                           m_strName;  // 20261031 ZJH 通道名
    SlaveChannelOptions                     m_opts;     // 20261031 ZJH 从站选项
    // 20260913 ZJH 映像归**本类**所有而不是 Worker：算子侧在调用者线程直接碰它，
    // 生命周期必须与通道一致，不能随工作线程起落
    RegisterImage                           m_image;
    std::unique_ptr<foundation::WorkerHost> m_pHost;  // 20261031 ZJH 通道线程的宿主，start 时建、stop 时销毁
    std::atomic<LinkState>                  m_state{LinkState::Offline};  // 20261031 ZJH 链路状态：通道线程写，任意线程读
    std::atomic<quint16>                    m_nBoundPort{0};              // 20261031 ZJH 实际监听的端口：通道线程写，任意线程读
    std::atomic_bool                        m_bListenOk{false};           // 20261031 ZJH 监听是否成功，start 等到就绪后读
    QSemaphore                              m_readySem{0};   // onStarted 跑完释放，start() 在等
    mutable CommMonitor                     m_monitor;       // 20261031 ZJH 收发流水：通道线程经指针写，界面经 monitor 读
    QString                                 m_strListenErr;  // 只在 start() 的等待之后读
};

}   // namespace quartz::comm
