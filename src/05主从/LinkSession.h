#pragma once
// 20260913 ZJH HC6-T4：主从会话（架构文档 §8.4）——握手、心跳、退避重连。
//
// **传输是注入的**（`ILinkTransport`），不是在这里 new 一个 QTcpSocket。两个理由：
//   ① 会话不该关心字节从 TCP、串口还是别的什么来；
//   ② 用例可以用替身，**不占端口、不靠时序、不会偶发红灯**——真 socket 上最难造的
//      「连不上」「写一半断了」两种情形，用替身两行就能注入。
// 生产上的 TCP 绑定由组合根把 `04通信` 的 `TcpClientTransport` 包一层接进来；
// 那个方向是对的（05主从 在 04通信 之后），但本文件不因此依赖它。
//
// **不自己起线程**：靠调用方 `poll(nNowUs)` 推进，与 `PartAggregator` 同一路数。
// 于是心跳周期、失联判定、退避节奏这些「跟时间有关」的行为全部是确定性的，
// 用例一条都不睡秒。拥有者（将来的 SlaveAgent / 主机主循环）在自己的线程上按节拍调它。
#include "LinkFrame.h"
#include "LinkMessage.h"
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

namespace quartz::link {

// 20260913 ZJH 传输的最小面。刻意比 `comm::ITransport` 还窄——会话只需要这五件事，
// 超时由调用方的 poll 节拍决定，不在这一层暴露
class ILinkTransport {
public:
    virtual ~ILinkTransport() = default;  // 20261031 ZJH 虚析构，会话经基类指针持有传输并析构它
    virtual bool open(QString* pErr) = 0;  // 20261031 ZJH 建立连接，失败时原因写进 pErr
    virtual void close() = 0;              // 20261031 ZJH 断开连接，可重复调
    virtual bool isOpen() const = 0;       // 20261031 ZJH 连接当前是否打开
    virtual bool writeAll(const QByteArray& data, QString* pErr) = 0;  // 20261031 ZJH 整段写出，写不完整算失败
    // 20260913 ZJH **追加**到 pBuf 尾部、不清空（分帧靠累积缓冲）；没数据时返回 true 且不追加。
    // 返回 false = 连接出问题，会话据此转入重连
    virtual bool readAvailable(QByteArray* pBuf, QString* pErr) = 0;
};

// 20261031 ZJH 会话所处的阶段，决定能不能发业务消息
enum class SessionState {
    Offline,       // 没连、也没在重连（还没 start 或已 stop）
    Connecting,    // 连不上，正在按退避重试
    Handshaking,   // 连上了，握手还没完成——**这个阶段不许发业务消息**
    Online,        // 握手通过，可以收发
};

// 20260914 ZJH HC7：**发送端的线程安全缝**。
//
// 为什么需要它：`LinkSession` 不是线程安全的，它底下那个 socket 更有**线程亲和**——
// 只许在首次 open 的那条线程上碰。而想发东西的人来自四面八方：从机代理的 `onRecord`
// 在工位线程上被调，主机的远程执行器在界面线程或主循环上被调。HC6 里这些地方直接拿着
// `LinkSession&` 调 `send()`，在替身上跑得好好的，一接真 socket 就是跨线程访问。
//
// 于是把「能发」这件事抽出来：`LinkSession` 自己实现它（单线程场景、用例里直接用），
// 生产上由 `LinkWorker` 实现——它认得出调用方在不在链路线程上，在就直发，不在就入队
// 由链路线程代发。上层只认这个接口，两种情形一个字不用改。
class ILinkSender {
public:
    virtual ~ILinkSender() = default;  // 20261031 ZJH 虚析构，派生的发送端经基类指针析构时才干净
    // 20260914 ZJH **握手完成前一律拒**。实现方各自负责这条闸
    virtual bool send(LinkMsgType type, const QByteArray& payload, QString* pErr) = 0;
    virtual SessionState state() const = 0;  // 20261031 ZJH 会话当前阶段，调用方据此判在不在线
};

// 20261031 ZJH 一条主从连接：握手、心跳、退避重连，靠拥有者按节拍调 poll 推进
class LinkSession : public ILinkSender {
public:
    // 20261031 ZJH 会话参数，由方案 link 段换算而来
    struct Config {
        bool        bIsMaster = true;      // 主机先发 Hello；从机等 Hello 再回 HelloAck
        HelloMsg    hello;                 // 本端的版本与口令
        QStringList lstLocalTools;         // 从机侧回 HelloAck 时上报的算子清单
        ToolSpecMap mapLocalToolSpecs;     // 20260914 ZJH HC11：从机侧回 HelloAck 时上报的算子参数签名表
        int         nHeartbeatMs    = 500;    // 架构文档 §8.4
        int         nMissesToLose   = 3;      // 连续漏这么多次判失联
        int         nBackoffStartMs = 100;    // 退避起点
        int         nBackoffMaxMs   = 5000;   // 退避封顶
    };

    // 20261031 ZJH 会话的累计计数，排查链路用
    struct Stats {
        quint64 nSent = 0, nGot = 0;        // 20261031 ZJH 发出与收到的帧数
        quint64 nHeartbeatsSent = 0, nHeartbeatsGot = 0;  // 20261031 ZJH 发出与收到的心跳数
        quint64 nHandshakeRejects = 0;      // 版本或口令不符而拒的次数
        quint64 nLost = 0;                  // 失联次数
        quint64 nReconnectAttempts = 0;     // 20261031 ZJH 重连尝试次数
    };

    using FrameFn = std::function<void(const LinkFrame&)>;  // 20261031 ZJH 业务帧回调的类型，握手和心跳帧不进它

    // 20261031 ZJH cfg 是会话参数，pTransport 是注入的传输，会话接管它的所有权
    LinkSession(const Config& cfg, std::unique_ptr<ILinkTransport> pTransport);
    ~LinkSession();  // 20261031 ZJH 析构时先停会话，关掉传输
    LinkSession(const LinkSession&) = delete;  // 20261031 ZJH 持有独占的传输，禁止拷贝
    LinkSession& operator=(const LinkSession&) = delete;  // 20261031 ZJH 同上，禁止拷贝赋值

    // 20260913 ZJH 起会话：连一次。连上了就进 Handshaking（主机顺手把 Hello 发出去），
    // 连不上就进 Connecting 并排好第一次重试的时刻。返回值 = 这一次连上没有。
    // **时间同样是入参**：退避的第一次重试时刻要拿它来排。不收的话只能拿 0 当起点，
    // 而调用方的时钟是个很大的单调微秒数，第一次 poll 就会立刻重试一次——不致命，但
    // nextAttemptUs() 在那之前是个假数，排障时会骗人
    bool start(qint64 nNowUs, QString* pErr);
    void stop();  // 20261031 ZJH 停会话并断开连接，之后 poll 不再重连

    // 20260913 ZJH 推进：读字节、拆帧、处理握手与心跳、到点则重连。
    // 时间作为入参 ⇒ 全部与时间有关的行为都可测
    void poll(qint64 nNowUs);

    // 20260913 ZJH 发一条业务消息。**Online 之前一律拒**——还没确认对端是谁就把方案推过去，
    // 万一接错了机器，推过去的是别条线的方案
    bool send(LinkMsgType type, const QByteArray& payload, QString* pErr) override;
    // 20261018 ZJH Q13f-T4：最近发出去的那一帧的序号（还没发过 = 0）。会话只属于链路线程，只在那条线程上读
    quint32 lastSentSeq() const { return m_nNextSeq - 1; }

    void setFrameSink(FrameFn fn) { m_sink = std::move(fn); }  // 20261031 ZJH 接收在线后的业务帧，握手与心跳帧不进来

    // 20260913 ZJH HC6-T6：心跳的**内容**由拥有者填。会话只知道「该发心跳了」，
    // 而帧数、丢弃数、帧率、相机在没在线、方案版本这些只有从机代理知道。
    // 不接的话发的是一条空心跳——链路照样活着，只是主机看不到从机的运行状况
    using PayloadFn = std::function<QByteArray()>;
    void setHeartbeatPayload(PayloadFn fn) { m_heartbeatPayload = std::move(fn); }  // 20261031 ZJH 记下心跳内容的提供者

    // 20260914 ZJH HC9：**收到**心跳时交给拥有者。心跳不进 frameSink（它是链路的事不是业务的事），
    // 但心跳里装着从机的运行状况与每站最后的件号，主机侧要拿它比对——所以单开这一个出口
    using HeartbeatFn = std::function<void(const HeartbeatMsg&)>;
    void setHeartbeatSink(HeartbeatFn fn) { m_heartbeatSink = std::move(fn); }  // 20261031 ZJH 记下收到心跳时的回调

    SessionState state() const override { return m_state; }         // 20261031 ZJH 当前阶段
    QString      lastError() const { return m_strLastError; }       // 20261031 ZJH 最近一次断开或被拒的原因，上线后清空
    QStringList  remoteTools() const { return m_lstRemoteTools; }   // 主机侧：推方案前比对用
    // 20260914 ZJH HC11：主机侧，对端报的算子参数签名表。空 = 对端没报（老版本），比对方一律不判
    ToolSpecMap  remoteToolSpecs() const { return m_mapRemoteToolSpecs; }
    Stats        stats() const { return m_stats; }                  // 20261031 ZJH 返回计数的拷贝
    // 20260913 ZJH 退避相关的两个观察点，用例直接看它们比数尝试次数稳
    qint64       nextAttemptUs() const { return m_nNextAttemptUs; }
    int          backoffMs() const { return m_nBackoffMs; }         // 20261031 ZJH 当前退避间隔，毫秒

private:
    // 20261029 ZJH 断开、进退避重连。审核 P3c：从握手阶段进来（还没走到 goOnline）算一次失败的重连，退避先翻倍（封顶）；从在线进来不翻倍（归位过）
    void enterConnecting(qint64 nNowUs, const QString& strWhy);
    void tryConnect(qint64 nNowUs);  // 20261031 ZJH 到点重连一次，连上就进握手，连不上就退避翻倍
    bool sendFrame(LinkMsgType type, const QByteArray& payload, QString* pErr);  // 20261031 ZJH 编帧并写出，不看会话阶段，握手消息也走它
    void onFrame(const LinkFrame& frame, qint64 nNowUs);  // 20261031 ZJH 处理一帧：握手、心跳、拒绝应答在这里消化，其余在线时交业务回调
    void handleHello(const LinkFrame& frame, qint64 nNowUs);                     // 20261031 ZJH 从机侧处理主机的 Hello，校验通过就回 HelloAck 并上线
    void handleHelloAck(const LinkFrame& frame, qint64 nNowUs);                  // 20261031 ZJH 主机侧处理从机的 HelloAck，校验通过就上线
    void goOnline(qint64 nNowUs);  // 20261031 ZJH 握手成功：转为在线、退避归位、心跳时刻盖戳
    // 20260913 ZJH 拒绝握手。bNotifyPeer=true 时**先把原因告诉对端再断**——
    // 只断不说的话，对端只知道「连上了又断了」，查不出是版本还是口令；
    // 收到对端送来的拒绝原因而断开时传 false，免得两边互相回执停不下来
    void rejectHandshake(qint64 nNowUs, const QString& strWhy, bool bNotifyPeer);

    Config                            m_cfg;  // 20261031 ZJH 会话参数，构造时已夹过一次
    std::unique_ptr<ILinkTransport>   m_pTransport;  // 20261031 ZJH 注入的传输，会话独占
    FrameParser                       m_parser;      // 20261031 ZJH 增量拆帧器，新连接时重置
    FrameFn                           m_sink;        // 20261031 ZJH 业务帧回调
    PayloadFn                         m_heartbeatPayload;  // 20261031 ZJH 心跳内容提供者
    HeartbeatFn                       m_heartbeatSink;     // 20261031 ZJH 收到心跳时的回调
    SessionState                      m_state = SessionState::Offline;  // 20261031 ZJH 当前阶段，缺省离线
    QString                           m_strLastError;                   // 20261031 ZJH 最近一次断开或被拒的原因
    QStringList                       m_lstRemoteTools;                 // 20261031 ZJH 主机侧：对端报的算子清单
    ToolSpecMap                       m_mapRemoteToolSpecs;             // 20261031 ZJH 主机侧：对端报的算子参数签名表
    Stats                             m_stats;  // 20261031 ZJH 累计计数
    quint32                           m_nNextSeq = 1;                   // 20261031 ZJH 下一帧的序号，从 1 起，0 留作还没发过
    qint64                            m_nLastHeartbeatSentUs = 0;       // 20261031 ZJH 上一次发出心跳的时刻
    qint64                            m_nLastHeartbeatGotUs = 0;        // 20261031 ZJH 上一次收到心跳的时刻，主机判失联的基准
    qint64                            m_nNextAttemptUs = 0;             // 20261031 ZJH 下一次重连的时刻
    int                               m_nBackoffMs = 0;                 // 20261031 ZJH 当前退避间隔，毫秒
    bool                              m_bStarted = false;               // 20261031 ZJH 是否已 start，stop 之后不再重连
};

}
