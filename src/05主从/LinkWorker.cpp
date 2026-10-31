#include "LinkWorker.h"
#include "Clock.h"
#include "Logger.h"
#include <QElapsedTimer>   // 20261018 ZJH Q13f-T1：waitOutboxEmpty 计时
#include <QThread>
#include <QTimer>
#include <QList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

// 20260914 ZJH 链路线程上的对象。**会话与传输都在这里面创建**（onStarted 在工作线程上跑），
// 拥有者那一侧一个字节的 socket 都不碰——这是本类存在的首要理由
class LinkWorker::Worker : public foundation::WorkerBase {
public:
    // 20261031 ZJH 记下拥有者，线程名用链路名
    Worker(LinkWorker* pOwner, const QString& strName) : WorkerBase(strName), m_pOwner(pOwner) {}

    // 20261031 ZJH 链路线程起来后第一件事：造会话与传输、接好回调、连第一次
    void onStarted() override {
        // 20260914 ZJH 传输在**这里**造：工厂是在链路线程上被调的，于是 socket 从出生就属于这条线程
        m_pSession = std::make_unique<LinkSession>(m_pOwner->m_cfg.session, m_pOwner->m_factory());
        m_pSession->setFrameSink([this](const LinkFrame& f) { if (m_pOwner->m_frameSink) m_pOwner->m_frameSink(f); });  // 20261031 ZJH 业务帧转给拥有者登记的回调
        if (m_pOwner->m_heartbeatPayload) m_pSession->setHeartbeatPayload(m_pOwner->m_heartbeatPayload);                // 20261031 ZJH 接了心跳内容提供者才装进会话
        if (m_pOwner->m_heartbeatSink) m_pSession->setHeartbeatSink(m_pOwner->m_heartbeatSink);  // 20261031 ZJH 接了收心跳回调才装进会话
        QString strErr;  // 20261031 ZJH 首次连接失败的原因
        if (!m_pSession->start(foundation::nowUs(), &strErr)) {  // 20261031 ZJH 连第一次，失败时会话自己进退避重连
            // 20260914 ZJH 起不来不是致命错：会话已经进了退避重连，下面的循环会一直试。
            // 记一条 Warn 是因为「从第一秒起就连不上」与「跑着跑着断了」现场处置不同
            QZ_LOGW("LinkWorker", QStringLiteral("%1 首次连接失败，转入退避重连：%2").arg(name(), strErr));
        }
        publishState();  // 20261031 ZJH 推一次当前状态
        scheduleNext();  // 20261031 ZJH 排第一拍
    }

    // 20261031 ZJH 链路线程收尾：停会话并在本线程析构它
    void onStopping() override {
        m_bStopping = true;  // 20261031 ZJH 标记正在停，之后不再排下一拍
        // 20260914 ZJH 会话与 socket 必须在**本线程**析构，不能留给拥有者
        if (m_pSession) m_pSession->stop();
        m_pSession.reset();  // 20261031 ZJH 在本线程析构会话与传输
        m_pOwner->m_state.store(SessionState::Offline);  // 20261031 ZJH 对外报离线
    }

    // 20260914 ZJH 只许链路线程调
    bool sendHere(LinkMsgType type, const QByteArray& payload, QString* pErr) {
        if (!m_pSession) { if (pErr) *pErr = QStringLiteral("链路未启动"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return m_pSession->send(type, payload, pErr);  // 20261031 ZJH 交给会话发，没上线会被会话拒
    }

private:
    // 20260914 ZJH 状态一变就记一条。现场排查主从问题的第一件事永远是「链路通没通」，
    // 而那件事此前在日志里完全看不出来——只有变化才记，不是每拍记：5 ms 一拍的日志谁也读不了
    // 20261031 ZJH 比对会话阶段，变了就记日志、抄签名表、推状态回调
    void publishState() {
        const SessionState now = m_pSession ? m_pSession->state() : SessionState::Offline;  // 20261031 ZJH 当前阶段，没有会话时算离线
        if (now != m_stateLogged) {  // 20261031 ZJH 跟上次记日志时不同
            m_stateLogged = now;     // 20261031 ZJH 记下这次已经记过的阶段
            static const char* s_szNames[] = {"离线", "连接中", "握手中", "已上线"};                   // 20261031 ZJH 日志里用的阶段名，顺序与枚举一致
            QZ_LOGI("LinkWorker", QStringLiteral("链路 %1：%2%3")  // 20261031 ZJH 记一条链路状态，不在线时带上最近错误
                                      .arg(name(), QString::fromUtf8(s_szNames[static_cast<int>(now)]),
                                           now == SessionState::Online || m_pSession == nullptr || m_pSession->lastError().isEmpty()
                                               ? QString()
                                               : QStringLiteral("（%1）").arg(m_pSession->lastError())));
        }
        m_pOwner->m_state.store(now);  // 20261031 ZJH 更新对外的原子快照
        // 20260914 ZJH HC11：**刚上线**那一刻把对端报的算子签名表抄出来，放在状态回调之前——
        // 回调里主机装配层就要拿它比对。会话只属于本线程，别的线程只能读这份快照
        if (now == SessionState::Online && now != m_stateLogged0 && m_pSession) {
            QMutexLocker locker(&m_pOwner->m_statsMutex);  // 20261031 ZJH 签名表与统计同一把锁
            m_pOwner->m_mapRemoteToolSpecs = m_pSession->remoteToolSpecs();  // 20261031 ZJH 抄出对端报的签名表
        }
        // 20260914 ZJH 推送与日志同一个判据（只在变化时），所以界面看到的档位序列与日志逐条对得上——
        // 排查时那两样能互相印证，是有意的
        if (now != m_stateLogged0 && m_pOwner->m_stateFn) m_pOwner->m_stateFn(now);
        m_stateLogged0 = now;  // 20261031 ZJH 记下这次已推送的阶段
    }

    // 20261031 ZJH 排下一拍，正在停时不再排
    void scheduleNext() {
        if (m_bStopping || stopRequested()) return;  // 20261031 ZJH 正在停或已被要求停，不再排
        // 20260914 ZJH 与 StationRunner 同款的链式 singleShot，而不是死循环——
        // 让事件循环有机会处理 invoke 与 quit。它那边用 0 ms 是因为循环体里会在队列上阻塞 50 ms；
        // 这里的读是不阻塞的，所以必须给一个真正的周期，否则就是满核空转
        QTimer::singleShot(m_pOwner->m_cfg.nTickMs, this, [this] {
            beat();  // 20261031 ZJH 刷新线程心跳，供看门狗判活
            tickOnce();  // 20261031 ZJH 推进一拍
            scheduleNext();  // 20261031 ZJH 接着排下一拍
        });
    }

    // 20261031 ZJH 一拍：推进会话、推状态、排空待发队列、跑各家的 tick、更新统计
    void tickOnce() {
        if (!m_pSession) return;  // 20261031 ZJH 会话没建好就不推进
        const qint64 nNowUs = foundation::nowUs();  // 20261031 ZJH 这一拍的时刻，会话与各家 tick 共用
        m_pSession->poll(nNowUs);                   // 20261031 ZJH 推进会话：读帧、握手、心跳、重连
        publishState();           // 20261031 ZJH 状态变了就推出去

        // 20260914 ZJH 先排空待发队列再跑各家的 tick：队列里装的是别的线程攒下的东西，
        // 它们比本拍新产生的更旧，先发它们才保得住顺序
        drainOutbox();

        for (const TickFn& fn : m_pOwner->m_vecTicks) fn(nNowUs);  // 20261031 ZJH 依登记顺序跑各家的 tick
        QMutexLocker locker(&m_pOwner->m_statsMutex);              // 20261031 ZJH 统计与快照在锁里更新
        ++m_pOwner->m_stats.nTicks;                       // 20261031 ZJH 拍数加一
        m_pOwner->m_sessionStats = m_pSession->stats();   // 快照，供别的线程读
    }

    // 20261031 ZJH 把别的线程送来的消息逐条代发，发完一条摘一条
    void drainOutbox() {
        for (;;) {  // 20261031 ZJH 一直取到队列空为止
            Pending item;  // 20261031 ZJH 本次要发的那一条
            {
                QMutexLocker locker(&m_pOwner->m_statsMutex);  // 20261031 ZJH 与入队、等空互斥
                if (m_pOwner->m_lstOutbox.isEmpty()) return;   // 20261031 ZJH 队列空了，这一拍的代发结束
                // 20261019 ZJH Q13f 评审 A-I1 / B-I1：先看不摘（同 SlaveAgent::poll）——发完、序号记好再摘。原来先摘再发：别的线程在「摘了、序号还没记」
                // 那一下看到队列空，读到上一帧的序号，等应答一次都不等就去停链路（RST 冲掉对端还没读走的 Stop）。只有本线程摘，发完时队首还是这一条
                item = m_pOwner->m_lstOutbox.first();
            }
            QString strErr;  // 20261031 ZJH 发送失败的原因，丢弃前不再上报
            const bool bSent = sendHere(item.type, item.payload, &strErr);   // 20261019 ZJH 锁外发（写 socket 可能要等一下）
            if (m_pOwner->m_fnAfterSendForTest) m_pOwner->m_fnAfterSendForTest();   // 20261019 ZJH Q13f 评审 B-I1：只给用例的窗口（生产不接）
            if (bSent) m_pOwner->m_nLastQueuedSeq.store(m_pSession->lastSentSeq());   // 20261018 ZJH Q13f-T4：记下这一帧的序号（主机等它的应答）——摘之前记
            QMutexLocker locker(&m_pOwner->m_statsMutex);  // 20261019 ZJH 摘与统计在锁里（与入队、waitOutboxEmpty 互斥）
            if (!m_pOwner->m_lstOutbox.isEmpty()) m_pOwner->m_lstOutbox.removeFirst();   // 20261019 ZJH 发完（或丢掉）才摘
            if (!bSent) {  // 20261019 ZJH 没发出去：计被拒
                // 20260914 ZJH 发不出去（多半是还没上线）就**丢掉这一条**而不是放回去。
                // 放回去的话，一条发不出去的消息会把队列永远堵住，后面的全部跟着出不去；
                // 而命令类消息本来就不该补发——补发的触发到达时现场早已换了件。
                // 上报方向的补发归 SlaveAgent 的失联缓冲管，那里有丢弃计数
                ++m_pOwner->m_stats.nOutboxRejected;
                // 20261029 ZJH 审核 A3-6：另计「从队列里丢掉的」——lastQueuedSeq 不为它动，等应答的一方要靠这个数分辨出「排的那条没发出去」
                ++m_pOwner->m_stats.nOutboxDropped;
                continue;
            }
            ++m_pOwner->m_stats.nSentQueued;  // 20261031 ZJH 代发成功计数加一
        }
    }

    LinkWorker*                  m_pOwner;  // 20261031 ZJH 拥有者，回调、配置、队列都在它身上
    std::unique_ptr<LinkSession> m_pSession;  // 20261031 ZJH 本线程上的会话，只在本线程创建与析构
    bool                         m_bStopping = false;                      // 20261031 ZJH 正在停的标记
    SessionState                 m_stateLogged = SessionState::Offline;    // 20261031 ZJH 上一次写日志时的阶段
    SessionState                 m_stateLogged0 = SessionState::Offline;   // 推送用，与日志同判据
};

// 20261031 ZJH 构造：记下参数与传输工厂，夹掉不合理的值
LinkWorker::LinkWorker(const Config& cfg, TransportFactory factory)
    : m_cfg(cfg), m_factory(std::move(factory)) {
    if (m_cfg.nTickMs < 1) m_cfg.nTickMs = 1;  // 20261031 ZJH 一拍至少 1 毫秒
    if (m_cfg.nOutboxMax < 1) m_cfg.nOutboxMax = 1;  // 20261031 ZJH 待发队列至少能放 1 条
}

LinkWorker::~LinkWorker() { stop(); }                // 20261031 ZJH 析构时停链路线程

void LinkWorker::setFrameSink(FrameFn fn) { m_frameSink = std::move(fn); }  // 20261031 ZJH 记下业务帧回调
void LinkWorker::addTick(TickFn fn) { m_vecTicks.push_back(std::move(fn)); }  // 20261031 ZJH 追加一个每拍推进的回调
void LinkWorker::setHeartbeatPayload(LinkSession::PayloadFn fn) { m_heartbeatPayload = std::move(fn); }  // 20261031 ZJH 记下心跳内容提供者
void LinkWorker::setHeartbeatSink(LinkSession::HeartbeatFn fn) { m_heartbeatSink = std::move(fn); }      // 20261031 ZJH 记下收心跳回调

// 20261031 ZJH 起链路线程：清掉上一回的残留，造工作对象并交给线程宿主
bool LinkWorker::start() {
    if (m_pHost) return false;                      // 一个链路只起一次，与 WorkerHost 同款约定
    // 20261019 ZJH Q13f 评审 A-I1：上一回的「最后一帧序号」作废（新会话序号从 1 数，留着旧的大号会让停线前等应答白等到超时）；
    // 上一回没送出去的命令也作废——那是给旧会话的（补发的触发、停止到达时现场早已不是那时），计进被拒
    m_nLastQueuedSeq.store(0);
    {
        QMutexLocker locker(&m_statsMutex);   // 20261019 ZJH 与 send / 统计互斥（此刻还没有链路线程）
        m_stats.nOutboxRejected += static_cast<quint64>(m_lstOutbox.size());   // 20261019 ZJH 丢掉几条
        m_lstOutbox.clear();                  // 20261019 ZJH 清掉
    }
    auto pWorker = std::make_unique<Worker>(this, m_cfg.strName);              // 20261031 ZJH 造链路线程上的工作对象
    m_pWorker = pWorker.get();                // 20261031 ZJH 留一个裸指针，所有权交给宿主
    m_pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));    // 20261031 ZJH 线程宿主接管工作对象
    if (!m_pHost->start()) { m_pHost.reset(); m_pWorker = nullptr; return false; }  // 20261031 ZJH 线程没起来，撤掉宿主
    return true;  // 20261031 ZJH 链路线程已起
}

// 20261031 ZJH 停链路线程，等它收尾后撤掉宿主
foundation::StopResult LinkWorker::stop(int nTimeoutMs) {
    if (!m_pHost) return foundation::StopResult::NotRunning;  // 20261031 ZJH 没起过
    const foundation::StopResult r = m_pHost->stop(nTimeoutMs);  // 20261031 ZJH 请求停并等线程退出，最多等 nTimeoutMs
    m_pWorker = nullptr;  // 20261031 ZJH 工作对象随宿主一起没了
    m_pHost.reset();      // 20261031 ZJH 撤掉宿主
    m_state.store(SessionState::Offline);                        // 20261031 ZJH 对外报离线
    return r;             // 20261031 ZJH 停的结果交给调用方
}

bool LinkWorker::isRunning() const { return m_pHost && m_pHost->isRunning(); }  // 20261031 ZJH 有宿主且线程在跑

// 20261018 ZJH Q13f-T1：等待发队列取空（见头文件）。按片睡：链路线程每拍（缺省 5 ms）排空一次
bool LinkWorker::waitOutboxEmpty(int nMaxMs) const {
    if (!isRunning()) return true;   // 20261018 ZJH 没在跑：没有人会去取，也没有可等的
    QElapsedTimer t;                 // 20261018 ZJH 计时
    t.start();  // 20261019 ZJH 从现在算
    for (;;) {  // 20261019 ZJH 按片看，直到取空或超时
        {
            QMutexLocker locker(&m_statsMutex);        // 20261018 ZJH 与入队 / 排空互斥
            if (m_lstOutbox.isEmpty()) return true;    // 20261018 ZJH 取空了
        }
        if (t.elapsed() >= nMaxMs) return false;       // 20261018 ZJH 等够了还没空：超时
        QThread::msleep(2);                            // 20261018 ZJH 睡一片再看
    }
}

// 20261031 ZJH 取当前的工作对象，线程没起或在停时为空
LinkWorker::Worker* LinkWorker::worker() const {
    // 20260914 ZJH stop() 开始之后 WorkerHost::worker() 返回 nullptr，这里跟着返回空
    return m_pHost ? static_cast<Worker*>(m_pHost->worker()) : nullptr;
}

// 20261031 ZJH 任意线程发一条消息：在链路线程上直发，否则入队等链路线程代发
bool LinkWorker::send(LinkMsgType type, const QByteArray& payload, QString* pErr) {
    Worker* pW = worker();  // 20261031 ZJH 当前工作对象
    if (!pW) { if (pErr) *pErr = QCoreApplication::translate("LinkWorker", "链路 %1 未启动").arg(m_cfg.strName); return false; }  // 20261031 ZJH 链路没起，拒发
    // 20260914 ZJH 调用方就在链路线程上（从机代理的 poll、对时的 tick 都是）⇒ 直发，
    // 省一次入队与一个 tick 的延迟，也让「发出去了没有」当场有答案
    if (QThread::currentThread() == m_pHost->thread()) {
        if (!pW->sendHere(type, payload, pErr)) return false;  // 20261031 ZJH 直发，没上线会被会话拒
        QMutexLocker locker(&m_statsMutex);                    // 20261031 ZJH 统计在锁里改
        ++m_stats.nSentDirect;  // 20261031 ZJH 直发计数加一
        return true;            // 20261031 ZJH 已经发出去了
    }
    // 20260914 ZJH 别的线程：入队，由链路线程代发。**队列满就明确返回 false**——
    // 悄悄丢一条命令，上层会以为它发出去了
    QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 别的线程：入队前加锁
    if (m_lstOutbox.size() >= m_cfg.nOutboxMax) {  // 20261031 ZJH 队列已满
        ++m_stats.nOutboxRejected;                 // 20261031 ZJH 被拒计数加一
        if (pErr) *pErr = QCoreApplication::translate("LinkWorker", "链路 %1 待发队列已满（%2 条）").arg(m_cfg.strName).arg(m_cfg.nOutboxMax);  // 20261031 ZJH 写明队列满了多少条
        return false;  // 20261031 ZJH 明确拒发
    }
    m_lstOutbox.append(Pending{type, payload});  // 20261031 ZJH 入队，由链路线程代发
    m_stats.nOutboxPeak = qMax(m_stats.nOutboxPeak, static_cast<int>(m_lstOutbox.size()));  // 20261031 ZJH 记下队列出现过的最大长度
    return true;  // 20261031 ZJH 已入队，true 只表示排上了
}

// 20261031 ZJH 取计数快照
LinkWorker::Stats LinkWorker::stats() const {
    QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 与链路线程更新统计互斥
    return m_stats;                      // 20261031 ZJH 返回拷贝
}

// 20261031 ZJH 取对端签名表的快照
ToolSpecMap LinkWorker::remoteToolSpecs() const {
    QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 与链路线程抄写互斥
    return m_mapRemoteToolSpecs;         // 20261031 ZJH 返回拷贝
}

// 20261031 ZJH 取会话统计的快照
LinkSession::Stats LinkWorker::sessionStats() const {
    QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 与链路线程更新快照互斥
    return m_sessionStats;               // 20261031 ZJH 返回拷贝
}

}
