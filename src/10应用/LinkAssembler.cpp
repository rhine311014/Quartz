#include "LinkAssembler.h"
#include "CommLinkTransport.h"
#include "Clock.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"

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

LinkAssembler::LinkAssembler() = default;
LinkAssembler::~LinkAssembler() { stop(); }

void LinkAssembler::clearAll() {
    // 20260914 ZJH 顺序要紧：先停链路线程，再拆它们指向的东西。
    // 反过来的话，一条还在跑的链路线程下一拍就会去调已经析构的远程执行器
    for (auto& pSlot : m_vecLinks) if (pSlot->pWorker) pSlot->pWorker->stop();
    m_vecLinks.clear();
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

bool LinkAssembler::start(QString* pErr) {
    if (!isActive()) return true;
    for (auto& pSlot : m_vecLinks) {
        if (!pSlot->pWorker->start()) {
            if (pErr) *pErr = QStringLiteral("链路 %1 启动失败").arg(pSlot->strName);
            stop();
            return false;
        }
    }
    m_bStarted = true;
    return true;
}

void LinkAssembler::stop() {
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
