#include "LinkAssembler.h"
#include "CommLinkTransport.h"
#include "Clock.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "LogThrottle.h"
#include "Logger.h"
#include <QThread>
#include <QTimer>

namespace quartz::app {

namespace {

// 20260914 ZJH 本端的自我介绍。三个版本号**都从唯一出处取**，不在这里写死字面量——
// 握手的规则是「任一不同即拒」，而一个写死的版本号在升级那天必然与真实情况脱节，
// 表现是「明明两台都升了，还是握不上手」
link::HelloMsg makeHello(const link::LinkConfig& cfg) {
    link::HelloMsg hello;
    hello.nProtocolVersion = link::LinkFrame::kProtocolVersion;
    hello.strSoftwareVersion = QString::fromLatin1(foundation::versionString());
    hello.strHalconVersion = vision::HalconEngine::versionString();
    hello.strPassword = cfg.strPassword;
    return hello;
}

link::LinkSession::Config sessionCfgOf(const link::LinkConfig& cfg, bool bIsMaster,
                                       const QStringList& lstLocalTools) {
    link::LinkSession::Config sc;
    sc.bIsMaster = bIsMaster;
    sc.hello = makeHello(cfg);
    sc.lstLocalTools = lstLocalTools;
    sc.nHeartbeatMs = cfg.nHeartbeatMs;
    sc.nMissesToLose = cfg.nMissesToLose;
    sc.nBackoffStartMs = cfg.nBackoffStartMs;
    sc.nBackoffMaxMs = cfg.nBackoffMaxMs;
    return sc;
}

}

// 20260914 ZJH HC8：件号源自己那条线程。**必须有**，不能挂在界面线程上——
// `readWords` 走主站通道是一次网络往返，PLC 掉线时最长要等满请求时限（通信层上界 2000 ms）。
// 挂界面线程上的话，一拔网线整个界面就冻住，而操作员看到的是「软件死了」
class LinkAssembler::PartWorker : public foundation::WorkerBase {
public:
    PartWorker(link::PlcPartSource* pSrc, int nPollMs)
        : WorkerBase(QStringLiteral("件号源")), m_pSrc(pSrc), m_nPollMs(nPollMs < 1 ? 1 : nPollMs) {}
    void onStarted() override { scheduleNext(); }
    void onStopping() override { m_bStopping = true; }
private:
    void scheduleNext() {
        if (m_bStopping || stopRequested()) return;
        // 20260914 ZJH 与 StationRunner / LinkWorker 同款的链式 singleShot，不是死循环——
        // 让事件循环有机会处理 quit
        QTimer::singleShot(m_nPollMs, this, [this] {
            beat();
            m_pSrc->tick(foundation::nowUs());
            scheduleNext();
        });
    }
    link::PlcPartSource* m_pSrc;
    int                  m_nPollMs;
    bool                 m_bStopping = false;
};

LinkAssembler::LinkAssembler() = default;
LinkAssembler::~LinkAssembler() { stop(); }

void LinkAssembler::clearAll() {
    // 20260914 ZJH 顺序要紧：先停链路线程，再拆它们指向的东西。
    // 反过来的话，一条还在跑的链路线程下一拍就会去调已经析构的远程执行器
    for (auto& pSlot : m_vecLinks) if (pSlot->pWorker) pSlot->pWorker->stop();
    m_vecLinks.clear();
    // 20260914 ZJH 件号源那条线程也要先停：它每拍都在调各家执行器的 trigger()，
    // 停晚了就是往已经析构的执行器上打
    if (m_pPartHost) m_pPartHost->stop();
    m_pPartHost.reset();
    m_pPartSource.reset();
    m_vecMasterDriven.clear();
    m_nTriggerFailures.store(0);
    m_pAgent.reset();
    m_mapLocals.clear();
    m_mapExecutors.clear();
    m_vecExecutors.clear();
    m_pAggregator.reset();
    m_cfg = link::LinkConfig{};
    m_bStarted = false;
}

bool LinkAssembler::build(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr) {
    clearAll();
    link::LinkConfig cfg;
    if (!link::LinkConfig::fromJson(solution.link, &cfg, pErr)) return false;
    m_cfg = cfg;
    // 20260914 ZJH 单机：什么都不建。这是「单机路径里没有一行网络代码」的最后一步
    if (m_cfg.role == link::LinkRole::Standalone) return true;

    const bool bOk = m_cfg.role == link::LinkRole::Master ? buildMaster(solution, assembler, pErr)
                                                          : buildSlave(solution, assembler, pErr);
    if (!bOk) clearAll();   // 失败回到「什么都没建」，与 SolutionAssembler 的回滚同款
    return bOk;
}

bool LinkAssembler::addLocalStation(const vision::StationDef& def, SolutionAssembler& assembler, QString* pErr) {
    vision::StationRunner* pRunner = assembler.runner(def.strName);
    if (!pRunner) {
        // 20260914 ZJH 一个本机工位没有运行实例，只可能是装配器那边跳过了它（文件来源、
        // 相机没开起来……）。主从这一层不猜原因，只如实说「接不上」并点名
        if (pErr) *pErr = QStringLiteral("工位 %1 标为本机执行，但装配器没有它的运行实例").arg(def.strName);
        return false;
    }
    auto pExec = std::make_unique<link::LocalExecutor>(def.strName, *pRunner);
    m_mapLocals.insert(def.strName, pExec.get());
    m_mapExecutors.insert(def.strName, pExec.get());
    m_vecExecutors.push_back(std::move(pExec));
    return true;
}

bool LinkAssembler::buildMaster(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr) {
    // 20260914 ZJH 件号汇总要认**全线**的工位，本机的与从机的都算。少列一个的话，
    // 那一站的结果到了也没人等它，而缺席判定又会把它算成没到
    link::PartAggregator::Config aggCfg;
    for (const vision::StationDef& def : solution.stations) aggCfg.lstStations << def.strName;
    aggCfg.nTimeoutMs = m_cfg.nAggregateWindowMs;
    aggCfg.nMaxPending = m_cfg.nAggregateMaxPending;
    aggCfg.missing = m_cfg.missing;
    m_pAggregator = std::make_unique<link::PartAggregator>(aggCfg);

    // 每台从机一条链路（架构文档 §9 线程表：主机侧「每从机 1」条）
    for (const link::SlaveEndpoint& ep : m_cfg.vecSlaves) {
        auto pSlot = std::make_unique<LinkSlot>();
        pSlot->strName = ep.strName;
        link::LinkWorker::Config wc;
        wc.strName = ep.strName;
        wc.session = sessionCfgOf(m_cfg, /*bIsMaster*/true, {});
        const QString strHost = ep.strHost;
        const quint16 nPort = ep.nPort;
        pSlot->pWorker = std::make_unique<link::LinkWorker>(wc, [strHost, nPort] {
            return makeTcpLinkTransport(strHost, nPort);
        });
        link::TimeSync::Config tsCfg;
        tsCfg.nIntervalMs = m_cfg.nTimeSyncMs;
        pSlot->pTimeSync = std::make_unique<link::TimeSync>(tsCfg, *pSlot->pWorker);
        m_vecLinks.push_back(std::move(pSlot));
    }

    // 逐工位建执行器
    for (const vision::StationDef& def : solution.stations) {
        if (link::isLocalExecutor(def.strExecutor)) {
            if (!addLocalStation(def, assembler, pErr)) return false;
            continue;
        }
        const QString strSlave = link::slaveNameOf(def.strExecutor);
        if (strSlave.isEmpty()) {
            if (pErr) *pErr = QStringLiteral("工位 %1 的执行器「%2」不认识（只认 local 或 slave:<名字>）")
                                  .arg(def.strName, def.strExecutor);
            return false;
        }
        LinkSlot* pSlot = nullptr;
        for (auto& p : m_vecLinks) if (p->strName == strSlave) { pSlot = p.get(); break; }
        if (!pSlot) {
            // 20260914 ZJH 装配期就炸，不留到运行期。留到运行期的表现是那一站永远没有结果，
            // 而件号汇总会把它按「缺席」判 NG——整线大批判 NG，现场会先去怀疑产品
            if (pErr) *pErr = QStringLiteral("工位 %1 派给从机「%2」，但 link.slaves 里没有这一台")
                                  .arg(def.strName, strSlave);
            return false;
        }
        auto pExec = std::make_unique<link::RemoteExecutor>(def.strName, *pSlot->pWorker);
        pSlot->vecRemotes.push_back(pExec.get());
        m_mapExecutors.insert(def.strName, pExec.get());
        m_vecExecutors.push_back(std::move(pExec));
    }

    // 20260914 ZJH HC8：哪些工位由主机驱动。**只有 Software 与 Comm**——
    // Continuous 与 Hardware 是相机自己出帧的，主机再软触发一次就是平白多跑一轮，
    // 而那一轮拿到的还是同一件的图，结果会以同一个件号重复上报
    for (const vision::StationDef& def : solution.stations) {
        if (def.trigger != vision::TriggerMode::Software && def.trigger != vision::TriggerMode::Comm) continue;
        if (link::IStationExecutor* pEx = executor(def.strName)) m_vecMasterDriven.push_back(pEx);
    }

    if (m_cfg.partSource.kind == link::PartSourceKind::Plc) {
        link::PlcPartSource::Config psCfg;
        psCfg.strChannel = m_cfg.partSource.strChannel;
        psCfg.nAddress = m_cfg.partSource.nAddress;
        psCfg.nWords = m_cfg.partSource.nWords;
        psCfg.bHighWordFirst = m_cfg.partSource.bHighWordFirst;
        psCfg.nPollMs = m_cfg.partSource.nPollMs;
        psCfg.nIdleValue = m_cfg.partSource.nIdleValue;
        // 20260914 ZJH 通道名对不对由通信层在读的时候回答（那时才知道池里有哪些通道）。
        // 这里不预检：装配器的通道池是按方案 comm 段建的，名字写错会在第一次读时报出来并计进
        // nReadFailures——而**装配期就拒**会让「PLC 还没接上就不许开软件」，那不是现场要的
        m_pPartSource = std::make_unique<link::PlcPartSource>(psCfg, assembler.commPool());
        m_pPartSource->setPartSink([this](quint64 nPartNo, qint64 nAtUs) { onPart(nPartNo, nAtUs); });
        if (m_vecMasterDriven.empty())
            QZ_LOGW("LinkAssembler", QStringLiteral("配了件号源，但没有一个工位是 Software/Comm 触发——件号读出来无人可驱动"));
    }

    // 20260914 ZJH 结果一律汇进件号汇总。本机工位与远程工位走同一条路——
    // PartAggregator 一个字都不知道它们的来源有什么不同，这正是执行器抽象要的效果
    link::PartAggregator* pAgg = m_pAggregator.get();
    for (auto& pExec : m_vecExecutors)
        pExec->setRecordSink([pAgg](const vision::RunRecord& rec) { pAgg->submit(rec); });

    // 每条链路的收帧与推进
    for (auto& pSlot : m_vecLinks) {
        LinkSlot* pRaw = pSlot.get();
        pSlot->pWorker->setFrameSink([pRaw](const link::LinkFrame& f) {
            // 20260914 ZJH 逐个问过去：一条链路上挂着这台从机的全部工位。
            // 对时放最后——它只认 TimeSyncAck，被前面的执行器问过也不会误收
            for (link::RemoteExecutor* pEx : pRaw->vecRemotes) if (pEx->dispatch(f)) return;
            pRaw->pTimeSync->dispatch(f, foundation::nowUs());
        });
        pSlot->pWorker->addTick([pRaw](qint64 nNowUs) { pRaw->pTimeSync->tick(nNowUs); });
    }

    QZ_LOGI("LinkAssembler", QStringLiteral("主机装配完成：%1 台从机，%2 个工位执行器")
                                 .arg(m_vecLinks.size()).arg(m_mapExecutors.size()));
    return true;
}

bool LinkAssembler::buildSlave(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr) {
    // 20260914 ZJH 从机只跑本机工位。方案里那些派给别的从机的工位与本机无关——
    // 从机拿到的本来就该是「自己那一份」，但方案是主机推下来的全量，所以这里要能容忍
    for (const vision::StationDef& def : solution.stations) {
        if (!link::isLocalExecutor(def.strExecutor)) continue;
        if (!addLocalStation(def, assembler, pErr)) return false;
    }

    auto pSlot = std::make_unique<LinkSlot>();
    pSlot->strName = QStringLiteral("主机");
    link::LinkWorker::Config wc;
    wc.strName = pSlot->strName;
    // 20260914 ZJH 从机在 HelloAck 里回报本机算子清单，主机推方案前逐节点比对（架构文档 §8.4）。
    // 不报的话主机只能把方案推过去、等这一站跑到那个节点才报错——那时产线已经在跑了
    wc.session = sessionCfgOf(m_cfg, /*bIsMaster*/false, assembler.registry().typeNames());
    const quint16 nPort = m_cfg.nListenPort;
    pSlot->pWorker = std::make_unique<link::LinkWorker>(wc, [nPort] {
        return makeTcpLinkAcceptor(nPort);
    });

    link::SlaveAgent::Config agCfg;
    agCfg.nMaxBufferedRecords = m_cfg.nUplinkBufferRecords;
    m_pAgent = std::make_unique<link::SlaveAgent>(agCfg, *pSlot->pWorker);
    for (auto it = m_mapExecutors.constBegin(); it != m_mapExecutors.constEnd(); ++it)
        m_pAgent->addStation(it.key(), it.value());

    link::SlaveAgent* pAgent = m_pAgent.get();
    pSlot->pWorker->setFrameSink([pAgent](const link::LinkFrame& f) { pAgent->dispatch(f); });
    pSlot->pWorker->addTick([pAgent](qint64 nNowUs) { pAgent->poll(nNowUs); });
    pSlot->pWorker->setHeartbeatPayload([pAgent] { return pAgent->heartbeatPayload(); });
    m_vecLinks.push_back(std::move(pSlot));

    QZ_LOGI("LinkAssembler", QStringLiteral("从机装配完成：监听 %1，本机工位 %2 个")
                                 .arg(nPort).arg(m_mapExecutors.size()));
    return true;
}

void LinkAssembler::onPart(quint64 nPartNo, qint64 nAtUs) {
    // 20260914 ZJH 跑在件号源那条线程上。两种执行器的 trigger 都是线程安全的：
    // 远程那个走 LinkWorker 的待发队列，本机那个走 StationRunner 自己的锁
    static thread_local vision::LogThrottle s_throttle{5'000'000};
    for (link::IStationExecutor* pEx : m_vecMasterDriven) {
        QString strErr;
        if (pEx->trigger(nPartNo, nAtUs, &strErr)) continue;
        // 20260914 ZJH 一站没接住不停整条线：别的站照常检，汇总那边这一站会按「缺席」判。
        // 但要计数并节流记日志——连着失败就是那一站掉线了
        m_nTriggerFailures.fetch_add(1);
        int nSuppressed = 0;
        if (s_throttle.shouldLog(pEx->station(), 1, nAtUs, &nSuppressed))
            QZ_LOGW("LinkAssembler", QStringLiteral("第 %1 件触发工位 %2 失败：%3%4")
                                         .arg(nPartNo).arg(pEx->station(), strErr)
                                         .arg(nSuppressed > 0 ? QStringLiteral("（期间压住 %1 条）").arg(nSuppressed) : QString()));
    }
}

link::PlcPartSource::Stats LinkAssembler::partStats() const {
    return m_pPartSource ? m_pPartSource->stats() : link::PlcPartSource::Stats{};
}

quint64 LinkAssembler::triggerFailures() const { return m_nTriggerFailures.load(); }

bool LinkAssembler::drivesStation(const QString& strStation) const {
    if (!m_pPartSource) return false;
    for (link::IStationExecutor* pEx : m_vecMasterDriven)
        if (pEx->station() == strStation) return true;
    return false;
}

bool LinkAssembler::start(QString* pErr) {
    if (!isActive()) return true;
    for (auto& pSlot : m_vecLinks) {
        if (!pSlot->pWorker->start()) {
            if (pErr) *pErr = QStringLiteral("链路 %1 启动失败").arg(pSlot->strName);
            stop();
            return false;
        }
    }
    // 20260914 ZJH 件号源**最后起**：它一起来就会开始触发工位，而那时链路该已经在连了。
    // 反过来的话，第一批件的远程触发会撞上「链路还没上线」而白白失败一批
    if (m_pPartSource) {
        m_pPartHost = std::make_unique<foundation::WorkerHost>(
            std::make_unique<PartWorker>(m_pPartSource.get(), m_cfg.partSource.nPollMs));
        if (!m_pPartHost->start()) {
            if (pErr) *pErr = QStringLiteral("件号源线程启动失败");
            stop();
            return false;
        }
    }
    m_bStarted = true;
    return true;
}

void LinkAssembler::stop() {
    // 20260914 ZJH 件号源**最先停**：它每拍都在调执行器的 trigger()，停晚了就是往
    // 正在拆的链路上打。与 start() 的顺序正好相反
    if (m_pPartHost) { m_pPartHost->stop(); m_pPartHost.reset(); }
    for (auto& pSlot : m_vecLinks) if (pSlot->pWorker) pSlot->pWorker->stop();
    m_bStarted = false;
}

void LinkAssembler::tick(qint64 nNowUs) {
    if (m_pAggregator) m_pAggregator->tick(nNowUs);
}

void LinkAssembler::onRecord(const vision::RunRecord& rec) {
    // 20260914 ZJH 走执行器而不是直接喂汇总/代理：本机与远程于是是同一条路，
    // 读代码的人不用在脑子里分两种情形
    auto it = m_mapLocals.constFind(rec.strStation);
    if (it != m_mapLocals.constEnd()) it.value()->onRecord(rec);
    // 20260914 ZJH 从机侧还要把它交给代理上送主机（主机侧 m_pAgent 为空，这一句自然跳过）
    if (m_pAgent) m_pAgent->onRecord(rec);
}

void LinkAssembler::setVerdictSink(link::PartAggregator::VerdictFn fn) {
    if (m_pAggregator) m_pAggregator->setVerdictSink(std::move(fn));
}

link::IStationExecutor* LinkAssembler::executor(const QString& strStation) {
    auto it = m_mapExecutors.constFind(strStation);
    return it == m_mapExecutors.constEnd() ? nullptr : it.value();
}

QStringList LinkAssembler::executorNames() const {
    QStringList lst;
    for (auto it = m_mapExecutors.constBegin(); it != m_mapExecutors.constEnd(); ++it) lst << it.key();
    lst.sort();   // 稳定顺序：日志与界面列表不该每次重排
    return lst;
}

QHash<QString, link::SessionState> LinkAssembler::linkStates() const {
    QHash<QString, link::SessionState> map;
    for (const auto& pSlot : m_vecLinks)
        map.insert(pSlot->strName, pSlot->pWorker ? pSlot->pWorker->state() : link::SessionState::Offline);
    return map;
}

}
