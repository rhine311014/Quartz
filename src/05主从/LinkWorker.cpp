#include "LinkWorker.h"
#include "Clock.h"
#include "Logger.h"
#include <QThread>
#include <QTimer>
#include <QList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

// 20260914 ZJH 链路线程上的对象。**会话与传输都在这里面创建**（onStarted 在工作线程上跑），
// 拥有者那一侧一个字节的 socket 都不碰——这是本类存在的首要理由
class LinkWorker::Worker : public foundation::WorkerBase {
public:
    Worker(LinkWorker* pOwner, const QString& strName) : WorkerBase(strName), m_pOwner(pOwner) {}

    void onStarted() override {
        // 20260914 ZJH 传输在**这里**造：工厂是在链路线程上被调的，于是 socket 从出生就属于这条线程
        m_pSession = std::make_unique<LinkSession>(m_pOwner->m_cfg.session, m_pOwner->m_factory());
        m_pSession->setFrameSink([this](const LinkFrame& f) { if (m_pOwner->m_frameSink) m_pOwner->m_frameSink(f); });
        if (m_pOwner->m_heartbeatPayload) m_pSession->setHeartbeatPayload(m_pOwner->m_heartbeatPayload);
        if (m_pOwner->m_heartbeatSink) m_pSession->setHeartbeatSink(m_pOwner->m_heartbeatSink);
        QString strErr;
        if (!m_pSession->start(foundation::nowUs(), &strErr)) {
            // 20260914 ZJH 起不来不是致命错：会话已经进了退避重连，下面的循环会一直试。
            // 记一条 Warn 是因为「从第一秒起就连不上」与「跑着跑着断了」现场处置不同
            QZ_LOGW("LinkWorker", QStringLiteral("%1 首次连接失败，转入退避重连：%2").arg(name(), strErr));
        }
        publishState();
        scheduleNext();
    }

    void onStopping() override {
        m_bStopping = true;
        // 20260914 ZJH 会话与 socket 必须在**本线程**析构，不能留给拥有者
        if (m_pSession) m_pSession->stop();
        m_pSession.reset();
        m_pOwner->m_state.store(SessionState::Offline);
    }

    // 20260914 ZJH 只许链路线程调
    bool sendHere(LinkMsgType type, const QByteArray& payload, QString* pErr) {
        if (!m_pSession) { if (pErr) *pErr = QStringLiteral("链路未启动"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return m_pSession->send(type, payload, pErr);
    }

private:
    // 20260914 ZJH 状态一变就记一条。现场排查主从问题的第一件事永远是「链路通没通」，
    // 而那件事此前在日志里完全看不出来——只有变化才记，不是每拍记：5 ms 一拍的日志谁也读不了
    void publishState() {
        const SessionState now = m_pSession ? m_pSession->state() : SessionState::Offline;
        if (now != m_stateLogged) {
            m_stateLogged = now;
            static const char* s_szNames[] = {"离线", "连接中", "握手中", "已上线"};
            QZ_LOGI("LinkWorker", QStringLiteral("链路 %1：%2%3")
                                      .arg(name(), QString::fromUtf8(s_szNames[static_cast<int>(now)]),
                                           now == SessionState::Online || m_pSession == nullptr || m_pSession->lastError().isEmpty()
                                               ? QString()
                                               : QStringLiteral("（%1）").arg(m_pSession->lastError())));
        }
        m_pOwner->m_state.store(now);
        // 20260914 ZJH HC11：**刚上线**那一刻把对端报的算子签名表抄出来，放在状态回调之前——
        // 回调里主机装配层就要拿它比对。会话只属于本线程，别的线程只能读这份快照
        if (now == SessionState::Online && now != m_stateLogged0 && m_pSession) {
            QMutexLocker locker(&m_pOwner->m_statsMutex);
            m_pOwner->m_mapRemoteToolSpecs = m_pSession->remoteToolSpecs();
        }
        // 20260914 ZJH 推送与日志同一个判据（只在变化时），所以界面看到的档位序列与日志逐条对得上——
        // 排查时那两样能互相印证，是有意的
        if (now != m_stateLogged0 && m_pOwner->m_stateFn) m_pOwner->m_stateFn(now);
        m_stateLogged0 = now;
    }

    void scheduleNext() {
        if (m_bStopping || stopRequested()) return;
        // 20260914 ZJH 与 StationRunner 同款的链式 singleShot，而不是死循环——
        // 让事件循环有机会处理 invoke 与 quit。它那边用 0 ms 是因为循环体里会在队列上阻塞 50 ms；
        // 这里的读是不阻塞的，所以必须给一个真正的周期，否则就是满核空转
        QTimer::singleShot(m_pOwner->m_cfg.nTickMs, this, [this] {
            beat();
            tickOnce();
            scheduleNext();
        });
    }

    void tickOnce() {
        if (!m_pSession) return;
        const qint64 nNowUs = foundation::nowUs();
        m_pSession->poll(nNowUs);
        publishState();

        // 20260914 ZJH 先排空待发队列再跑各家的 tick：队列里装的是别的线程攒下的东西，
        // 它们比本拍新产生的更旧，先发它们才保得住顺序
        drainOutbox();

        for (const TickFn& fn : m_pOwner->m_vecTicks) fn(nNowUs);
        QMutexLocker locker(&m_pOwner->m_statsMutex);
        ++m_pOwner->m_stats.nTicks;
        m_pOwner->m_sessionStats = m_pSession->stats();   // 快照，供别的线程读
    }

    void drainOutbox() {
        for (;;) {
            Pending item;
            {
                QMutexLocker locker(&m_pOwner->m_statsMutex);
                if (m_pOwner->m_lstOutbox.isEmpty()) return;
                item = m_pOwner->m_lstOutbox.takeFirst();
            }
            QString strErr;
            if (!sendHere(item.type, item.payload, &strErr)) {
                // 20260914 ZJH 发不出去（多半是还没上线）就**丢掉这一条**而不是放回去。
                // 放回去的话，一条发不出去的消息会把队列永远堵住，后面的全部跟着出不去；
                // 而命令类消息本来就不该补发——补发的触发到达时现场早已换了件。
                // 上报方向的补发归 SlaveAgent 的失联缓冲管，那里有丢弃计数
                QMutexLocker locker(&m_pOwner->m_statsMutex);
                ++m_pOwner->m_stats.nOutboxRejected;
                continue;
            }
            QMutexLocker locker(&m_pOwner->m_statsMutex);
            ++m_pOwner->m_stats.nSentQueued;
        }
    }

    LinkWorker*                  m_pOwner;
    std::unique_ptr<LinkSession> m_pSession;
    bool                         m_bStopping = false;
    SessionState                 m_stateLogged = SessionState::Offline;
    SessionState                 m_stateLogged0 = SessionState::Offline;   // 推送用，与日志同判据
};

LinkWorker::LinkWorker(const Config& cfg, TransportFactory factory)
    : m_cfg(cfg), m_factory(std::move(factory)) {
    if (m_cfg.nTickMs < 1) m_cfg.nTickMs = 1;
    if (m_cfg.nOutboxMax < 1) m_cfg.nOutboxMax = 1;
}

LinkWorker::~LinkWorker() { stop(); }

void LinkWorker::setFrameSink(FrameFn fn) { m_frameSink = std::move(fn); }
void LinkWorker::addTick(TickFn fn) { m_vecTicks.push_back(std::move(fn)); }
void LinkWorker::setHeartbeatPayload(LinkSession::PayloadFn fn) { m_heartbeatPayload = std::move(fn); }
void LinkWorker::setHeartbeatSink(LinkSession::HeartbeatFn fn) { m_heartbeatSink = std::move(fn); }

bool LinkWorker::start() {
    if (m_pHost) return false;                      // 一个链路只起一次，与 WorkerHost 同款约定
    auto pWorker = std::make_unique<Worker>(this, m_cfg.strName);
    m_pWorker = pWorker.get();
    m_pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker));
    if (!m_pHost->start()) { m_pHost.reset(); m_pWorker = nullptr; return false; }
    return true;
}

foundation::StopResult LinkWorker::stop(int nTimeoutMs) {
    if (!m_pHost) return foundation::StopResult::NotRunning;
    const foundation::StopResult r = m_pHost->stop(nTimeoutMs);
    m_pWorker = nullptr;
    m_pHost.reset();
    m_state.store(SessionState::Offline);
    return r;
}

bool LinkWorker::isRunning() const { return m_pHost && m_pHost->isRunning(); }

LinkWorker::Worker* LinkWorker::worker() const {
    // 20260914 ZJH stop() 开始之后 WorkerHost::worker() 返回 nullptr，这里跟着返回空
    return m_pHost ? static_cast<Worker*>(m_pHost->worker()) : nullptr;
}

bool LinkWorker::send(LinkMsgType type, const QByteArray& payload, QString* pErr) {
    Worker* pW = worker();
    if (!pW) { if (pErr) *pErr = QCoreApplication::translate("LinkWorker", "链路 %1 未启动").arg(m_cfg.strName); return false; }
    // 20260914 ZJH 调用方就在链路线程上（从机代理的 poll、对时的 tick 都是）⇒ 直发，
    // 省一次入队与一个 tick 的延迟，也让「发出去了没有」当场有答案
    if (QThread::currentThread() == m_pHost->thread()) {
        if (!pW->sendHere(type, payload, pErr)) return false;
        QMutexLocker locker(&m_statsMutex);
        ++m_stats.nSentDirect;
        return true;
    }
    // 20260914 ZJH 别的线程：入队，由链路线程代发。**队列满就明确返回 false**——
    // 悄悄丢一条命令，上层会以为它发出去了
    QMutexLocker locker(&m_statsMutex);
    if (m_lstOutbox.size() >= m_cfg.nOutboxMax) {
        ++m_stats.nOutboxRejected;
        if (pErr) *pErr = QCoreApplication::translate("LinkWorker", "链路 %1 待发队列已满（%2 条）").arg(m_cfg.strName).arg(m_cfg.nOutboxMax);
        return false;
    }
    m_lstOutbox.append(Pending{type, payload});
    m_stats.nOutboxPeak = qMax(m_stats.nOutboxPeak, static_cast<int>(m_lstOutbox.size()));
    return true;
}

LinkWorker::Stats LinkWorker::stats() const {
    QMutexLocker locker(&m_statsMutex);
    return m_stats;
}

ToolSpecMap LinkWorker::remoteToolSpecs() const {
    QMutexLocker locker(&m_statsMutex);
    return m_mapRemoteToolSpecs;
}

LinkSession::Stats LinkWorker::sessionStats() const {
    QMutexLocker locker(&m_statsMutex);
    return m_sessionStats;
}

}
