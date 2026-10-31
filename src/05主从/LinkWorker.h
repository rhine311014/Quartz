#pragma once
// 20260914 ZJH HC7-T2：一条链路 = 一条线程（架构文档 §9 的线程表：主从链路，主机每从机 1 条、
// 从机 1 条，只做「收发帧、心跳、重连」）。
//
// 本类是 `05主从` 里**唯一起线程的东西**，其余每个类都坚持「时间当入参收」。
// 这不矛盾：那条规矩说的是「不要每个类各自藏一条线程」，而链路确实需要一条自己的线程——
// socket 有**线程亲和**，只许在首次 open 的那条线程上碰。
//
// ======================= 三条决定 =======================
// **① 传输是在工作线程上现造的**（`TransportFactory`），不是构造时造好再搬过去。
// 在别的线程 open 出一个 socket 再搬给工作线程，Debug 版 Qt 会直接断言，
// Release 版是数据竞争——这种错查起来像见鬼。
//
// **② 本类实现 `ILinkSender`，认得出调用方在不在自己的线程上。** 在就直发（省一次入队与
// 一个 tick 的延迟），不在就入有界队列由工作线程代发。于是工位线程上的 `SlaveAgent::onRecord`、
// 界面线程上的 `RemoteExecutor::trigger` 都能照常调，而 socket 始终只被一条线程碰。
//
// **③ 不自己决定要做什么，只决定什么时候做。** 收帧派给 `setFrameSink`，
// 每拍要推进的东西由 `addTick` 登记（从机是 `SlaveAgent::poll`，主机是 `TimeSync::tick`）。
// 本类不认识代理、执行器、对时——那样它才既能当主机侧用也能当从机侧用。
// =======================================================
#include "LinkSession.h"
#include "WorkerHost.h"
#include <QList>
#include <QMutex>
#include <QString>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace quartz::link {

// 20261031 ZJH 一条链路一条线程：在自己的线程上造传输、跑会话、代发别的线程送来的消息
class LinkWorker : public ILinkSender {
public:
    using TransportFactory = std::function<std::unique_ptr<ILinkTransport>()>;  // 20261031 ZJH 传输工厂，在链路线程上被调，造出的传输归会话所有
    using TickFn  = std::function<void(qint64 nNowUs)>;  // 20261031 ZJH 每拍要推进的回调，参数是当前时刻微秒
    using FrameFn = std::function<void(const LinkFrame&)>;                      // 20261031 ZJH 业务帧回调，在链路线程上被调

    // 20261031 ZJH 链路线程参数
    struct Config {
        QString             strName;          // 日志与错误文案里的「哪一条链路」，如「从机A」
        LinkSession::Config session;          // 20261031 ZJH 交给链路线程上那条会话的参数
        // 20260914 ZJH 推进周期。5 ms：心跳 500 ms 有 100 拍的分辨率，够；再快只是白烧 CPU。
        // 读是不阻塞的（`CommLinkTransport` 的读超时为 0），所以这一拍的代价就是一次
        // 空的 `readAvailable`——微秒级
        int                 nTickMs = 5;
        // 20260914 ZJH 待发队列上界。满了 `send()` 返回 false 让调用方知道，而不是悄悄丢。
        // 正常情况下它几乎总是空的：每 5 ms 就被排空一次，能堆起来只有「链路断着而上层还在猛发」
        int                 nOutboxMax = 4096;
    };

    // 20261031 ZJH 链路线程的累计计数，任意线程经 stats 读快照
    struct Stats {
        quint64 nTicks          = 0;   // 20261031 ZJH 链路线程推进的拍数
        quint64 nSentDirect     = 0;   // 调用方就在链路线程上，直发
        quint64 nSentQueued     = 0;   // 别的线程发起，入队后由链路线程代发
        quint64 nOutboxRejected = 0;   // 队列满而被拒
        int     nOutboxPeak     = 0;   // 20261031 ZJH 待发队列出现过的最大长度
        // 20261029 ZJH 审核 A3-6：入了队、链路线程取出来却没发出去（没上线）而丢掉的累计条数（start() 不清零）。
        // 等应答的一方入队前后各取一次：变了就说明排在队里的有一条没送出去（lastQueuedSeq 不会为它动，不能拿应答序号判「收下了」）
        quint64 nOutboxDropped  = 0;
    };

    // 20261031 ZJH cfg 是链路参数，factory 是传输工厂，start 之后才在链路线程上调它
    LinkWorker(const Config& cfg, TransportFactory factory);
    ~LinkWorker() override;  // 20261031 ZJH 析构时停链路线程
    LinkWorker(const LinkWorker&) = delete;  // 20261031 ZJH 持有线程与会话，禁止拷贝
    LinkWorker& operator=(const LinkWorker&) = delete;  // 20261031 ZJH 同上，禁止拷贝赋值

    // 20260914 ZJH 这两个必须在 start() **之前**接好。工作线程一跑起来就会读它们，
    // 之后再换就是在跨线程改一个正在被调用的 std::function
    void setFrameSink(FrameFn fn);
    void addTick(TickFn fn);  // 20261031 ZJH 登记一个每拍推进的回调，start 之前登记
    // 20260914 ZJH 心跳载荷（从机侧接 SlaveAgent::heartbeatPayload）。会话在链路线程上，
    // 所以这里只是存下来，由 onStarted 在那条线程上装进会话
    void setHeartbeatPayload(LinkSession::PayloadFn fn);
    // 20260914 ZJH HC9：收到心跳时回调（主机侧比对件号用）。与 setFrameSink 同款，start() 之前接好
    void setHeartbeatSink(LinkSession::HeartbeatFn fn);
    // 20260914 ZJH 状态**一变就推**，在链路线程上发。
    // 为什么不能让拥有者去采样：`Handshaking` 可能只存在几百毫秒，采样（哪怕每 100 ms 一次）
    // 铁定漏掉它，而那恰恰是排查「为什么上不了线」最有用的一档。转变点只有这里知道得准——
    // `publishState()` 本来就在这里比新旧状态（记日志用），推送顺着同一处发
    using StateFn = std::function<void(SessionState)>;
    void setStateFn(StateFn fn) { m_stateFn = std::move(fn); }  // 20261031 ZJH 记下状态回调，start 之前接好

    // 20261031 ZJH 起链路线程，已经起过返回 false
    bool start();
    foundation::StopResult stop(int nTimeoutMs = 3000);         // 20261031 ZJH 停链路线程，最多等 nTimeoutMs 毫秒，返回停的结果
    bool isRunning() const;  // 20261031 ZJH 链路线程是否在跑

    // ILinkSender：**任意线程可调**
    bool send(LinkMsgType type, const QByteArray& payload, QString* pErr) override;
    // 20260914 ZJH 读的是原子快照而不是会话里那个成员：会话只属于链路线程
    SessionState state() const override { return m_state.load(); }

    Stats stats() const;  // 20261031 ZJH 计数的快照，加锁读
    // 20261018 ZJH Q13f-T1（设计 R6）：等待发队列被链路线程取空（发出去或因没上线丢掉），最多 nMaxMs。**任意线程，不能在链路线程上调**（会等自己）。
    // 没在跑 / 本来就空：立即回真；超时回假。主机停线前给从机发 Stop、等它送出再停链路用
    // 20261019 ZJH Q13f 评审 A-I1 / B-I1：一条发完、序号记好才摘出队列——等到空的那一刻，lastQueuedSeq 已经是排在最后那一条的
    bool waitOutboxEmpty(int nMaxMs) const;
    // 20261018 ZJH Q13f-T4：从待发队列发出去的最后一帧的序号（任意线程；没发过 = 0）。等它的应答就知道对端收下了排在它前面的全部命令
    // 20261019 ZJH Q13f 评审 A-I1：每次 start() 清零（链路线程重起时会话序号从 1 数）
    quint32 lastQueuedSeq() const { return m_nLastQueuedSeq.load(); }
    // 20261019 ZJH Q13f 评审 B-I1：**只给用例**——链路线程从待发队列发完一条（发成没发成都算）、把它摘出队列之前调一下，好在那个窗口里造时序。
    // start() 之前接好；生产代码不接
    void setAfterSendHookForTest(std::function<void()> fn) { m_fnAfterSendForTest = std::move(fn); }
    // 20260914 ZJH 用例与诊断用：链路线程当前那条会话的统计快照（未启动时全零）
    LinkSession::Stats sessionStats() const;
    // 20260914 ZJH HC11：对端上线时报的算子参数签名表的**快照**，任意线程可读（推方案前比对、
    // 上线时比对都在别的线程上）。会话只属于链路线程，别人不能直接问它。未上线过为空
    ToolSpecMap remoteToolSpecs() const;

private:
    class Worker;  // 20261031 ZJH 链路线程上的工作对象，定义在 cpp 里
    Worker* worker() const;  // 20261031 ZJH 当前的工作对象，没起或已停时为空

    // 20260914 ZJH 待发的一条。别的线程塞进来，链路线程取走代发
    struct Pending { LinkMsgType type; QByteArray payload; };

    Config                           m_cfg;  // 20261031 ZJH 链路参数，构造时已夹过一次
    TransportFactory                 m_factory;  // 20261031 ZJH 传输工厂
    FrameFn                          m_frameSink;  // 20261031 ZJH 业务帧回调
    LinkSession::PayloadFn           m_heartbeatPayload;  // 20261031 ZJH 心跳内容提供者
    LinkSession::HeartbeatFn         m_heartbeatSink;     // 20261031 ZJH 收到心跳时的回调
    StateFn                          m_stateFn;           // 20261031 ZJH 状态变化回调
    std::vector<TickFn>              m_vecTicks;          // 20261031 ZJH 每拍推进的回调表
    std::unique_ptr<foundation::WorkerHost> m_pHost;        // 20261031 ZJH 线程宿主，管工作线程的起停
    Worker*                          m_pWorker = nullptr;   // 归 WorkerHost 所有
    std::atomic<SessionState>        m_state{SessionState::Offline};  // 20261031 ZJH 会话阶段的原子快照，任意线程可读
    // 20260914 ZJH 一把锁同时护待发队列与统计。两者都是每拍碰一下的小结构，
    // 分成两把锁只会多一处要想「谁先谁后」的地方
    mutable QMutex                   m_statsMutex;
    QList<Pending>                   m_lstOutbox;  // 20261031 ZJH 别的线程送来、等链路线程代发的消息
    Stats                            m_stats;      // 20261031 ZJH 累计计数
    // 20260914 ZJH 会话统计的**快照**，每拍由链路线程更新。直接去读会话里那份是跨线程读，
    // 而 LinkSession 的统计没有锁——它本来就只打算被一条线程碰
    LinkSession::Stats               m_sessionStats;
    ToolSpecMap                      m_mapRemoteToolSpecs;   // 受 m_statsMutex 保护
    std::atomic<quint32>             m_nLastQueuedSeq{0};    // 20261018 ZJH Q13f-T4：见 lastQueuedSeq（链路线程写）
    std::function<void()>            m_fnAfterSendForTest;   // 20261019 ZJH Q13f 评审 B-I1：见 setAfterSendHookForTest（链路线程上调）
};

}
