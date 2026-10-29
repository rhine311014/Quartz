#include "LinkAssembler.h"

#include "LocalExecutor.h"   // 20260922 ZJH 配方层 P4：给本机工位装 flowApply
#include "CommLinkTransport.h"
#include "Clock.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "LineTypes.h"     // 20261018 ZJH Q13f-T4：从机心跳里的状态位（linebits）与状态词
#include "LogThrottle.h"
#include "Logger.h"
#include "ParamSignature.h"   // 20260914 ZJH HC11：abi 那一份签名实现，两端共用
#include <QElapsedTimer>   // 20261018 ZJH Q13f-T4：sendControlToSlaves 的共用截止
#include <QJsonDocument>
#include <QThread>
#include <QTimer>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {

// 20260914 ZJH HC9：从机「落后」多少件才算故障。架构文档 §8.6 写的是 1，那个数只在
// 「心跳周期远短于节拍」时成立；10 fps 的线上 500 ms 心跳天然就落后好几件。
// 取 5 是「心跳周期 × 失联门限 × 常见节拍」的量级，宁可晚报一点也不要天天假报警——
// 假报警多了之后，真报警也没人看
constexpr quint64 kBehindTolerance = 5;

// 20261019 ZJH Q13f 评审 A-M3 / B-M1：从机此刻在不在**连续运行**。状态码按不含接管的那一份报（组合根），单次运行（72）不算——
// 从机单次运行时工位门关着（不收主机的触发），发号器也撤回了没对齐（帧盖 0 = 未知）
bool slaveRunsContinuous(int nCode) {
    return nCode == vision::lineStateCode(vision::LineState::Running, false);   // 20261019 ZJH 136
}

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

// 20260914 ZJH HC11：本机装着的每个算子的参数签名表。`paramSpecs()` 是常量表（算法线实测 27 个
// 全是 function-local 的 static const），所以装配期算一次就够
link::ToolSpecMap toolSpecsOf(const vision::ToolRegistry& reg) {
    link::ToolSpecMap map;
    for (const QString& strType : reg.typeNames()) map.insert(strType, abi::paramSignatures(reg.paramSpecs(strType)));
    return map;
}

link::LinkSession::Config sessionCfgOf(const link::LinkConfig& cfg, bool bIsMaster,
                                       const QStringList& lstLocalTools,
                                       const link::ToolSpecMap& mapLocalToolSpecs = {}) {
    link::LinkSession::Config sc;
    sc.bIsMaster = bIsMaster;
    sc.hello = makeHello(cfg);
    sc.lstLocalTools = lstLocalTools;
    sc.mapLocalToolSpecs = mapLocalToolSpecs;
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
    // 20260914 ZJH HC12：fnExtra 每拍在本线程上调一次——停线信号写 PLC 就挂在这里，
    // 因为这是唯一一条本来就在做 PLC 往返的线程
    PartWorker(link::PlcPartSource* pSrc, int nPollMs, std::function<void()> fnExtra)
        : WorkerBase(QStringLiteral("件号源")), m_pSrc(pSrc), m_nPollMs(nPollMs < 1 ? 1 : nPollMs), m_fnExtra(std::move(fnExtra)) {}   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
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
            if (m_fnExtra) m_fnExtra();   // 20260914 ZJH HC12
            scheduleNext();
        });
    }
    link::PlcPartSource* m_pSrc;
    std::function<void()> m_fnExtra;
    int                  m_nPollMs;
    bool                 m_bStopping = false;
};

LinkAssembler::LinkAssembler() = default;
LinkAssembler::~LinkAssembler() {  // 20261019 ZJH 析构：停的时候不推
    // 20261019 ZJH Q13f 评审 A-I2：析构时停链路不推状态——回调抓着的对象（界面桥、用例里的局部变量）可能已经先析构了。
    // 只置一个主线程上的标志、不清回调：链路线程此刻可能正在调它，跨线程改 std::function 是数据竞争（线程停完之后回调随成员一起析构）
    m_bQuietStop = true;  // 20261019 ZJH 下面这次停不推
    stop();  // 20261019 ZJH 停件号源与链路线程
}

void LinkAssembler::clearAll() {
    // 20260914 ZJH 顺序要紧：先停链路线程，再拆它们指向的东西。
    // 反过来的话，一条还在跑的链路线程下一拍就会去调已经析构的远程执行器
    stopLinkWorkers();   // 20261019 ZJH Q13f 评审 A-I2：停之前在跑的推一次离线（停机 / 重装之后状态条不留旧状态）
    m_vecLinks.clear();
    // 20260914 ZJH 件号源那条线程也要先停：它每拍都在调各家执行器的 trigger()，
    // 停晚了就是往已经析构的执行器上打
    if (m_pPartHost) m_pPartHost->stop();
    m_pPartHost.reset();
    m_pPartSource.reset();
    m_vecMasterDriven.clear();
    m_nTriggerFailures.store(0);
    m_mapSequencers.clear();
    m_mapStationCameras.clear();
    m_nCurrentPartNo.store(0);
    {
        QMutexLocker locker(&m_alignMutex);
        m_mapPartAligned.clear();
        m_alignStats = PartAlignStats{};
        m_mapFlowMatched.clear();
        m_mapSpecMatched.clear();
        m_flowStats = FlowMatchStats{};
    }
    m_mapFlowExpected.clear();
    m_mapRemoteFlowJson.clear();   // 20261015 ZJH Q13a：上一代的流程作废
    // 20260922 ZJH 重装配 = 重新开始，上一轮的换型窗口一律作废。
    // 这一句在 build() 的清空段里，链路此刻已经停了，但仍然加锁——**不靠"此刻没有别的线程"这种
    // 时序推理保命**：今天成立不代表明天改了启停顺序还成立，而漏一次就是难复现的崩溃
    { QMutexLocker locker(&m_alignMutex); m_mapFlowSwitchGrace.clear(); }
    m_mapStationTools.clear();
    m_mapLocalToolSpecs.clear();
    {
        QMutexLocker locker(&m_holdMutex);
        m_mapHoldReasons.clear();
        m_holdStats = HoldStats{};
    }
    m_bHeld.store(false);
    m_nHoldOutputPending.store(0);
    m_pCommPool = nullptr;
    m_pAgent.reset();
    m_mapLocals.clear();
    m_mapExecutors.clear();
    m_vecExecutors.clear();
    m_pAggregator.reset();
    m_cfg = link::LinkConfig{};
    m_bStarted = false;
    m_bReconcile = false;   // 20261019 ZJH Q13f 评审 A-C1：拆了就不对账
}

bool LinkAssembler::build(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr) {
    clearAll();
    link::LinkConfig cfg;
    if (!link::LinkConfig::fromJson(solution.link, &cfg, pErr)) return false;
    m_cfg = cfg;
    // 20261015 ZJH Q13b 评审 A-I3：不再是主机（单机 / 从机）了，欠着的推送作废（没有可推的从机）
    if (m_cfg.role != link::LinkRole::Master) m_setPushOwed.clear();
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
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "工位 %1 标为本机执行，但装配器没有它的运行实例").arg(def.strName);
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
    m_mapLocalToolSpecs = toolSpecsOf(assembler.registry());   // 20260914 ZJH HC11
    // 20260914 ZJH HC12：停线信号在件号源那条线程上写给 PLC，没有件号源就没有那条线程。
    // 装配期就拒——留到运行期的表现是「配了停线输出，停线时 PLC 却没收到」，而那正是最不该静默的一种错
    if (m_cfg.holdOutput.configured() && m_cfg.partSource.kind != link::PartSourceKind::Plc) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "link.holdOutput 需要 link.partSource：停线信号在件号源那条线程上写给 PLC"
                                         "（一次往返最长 2 s，不能挂链路线程或界面线程）");
        return false;
    }
    m_pCommPool = &assembler.commPool();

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
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "工位 %1 的执行器「%2」不认识（只认 local 或 slave:<名字>）")
                                  .arg(def.strName, def.strExecutor);
            return false;
        }
        LinkSlot* pSlot = nullptr;
        for (auto& p : m_vecLinks) if (p->strName == strSlave) { pSlot = p.get(); break; }
        if (!pSlot) {
            // 20260914 ZJH 装配期就炸，不留到运行期。留到运行期的表现是那一站永远没有结果，
            // 而件号汇总会把它按「缺席」判 NG——整线大批判 NG，现场会先去怀疑产品
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "工位 %1 派给从机「%2」，但 link.slaves 里没有这一台")
                                  .arg(def.strName, strSlave);
            return false;
        }
        auto pExec = std::make_unique<link::RemoteExecutor>(def.strName, *pSlot->pWorker);
        // 20261029 ZJH 审核 A3（README ⑧）：上报记录的完成时刻按这台从机那条链路的对时折成主机时钟（对时与执行器的 dispatch 都在这条链路线程上）
        pExec->setTimeSync(pSlot->pTimeSync.get());
        // 20260914 ZJH HC10：主机从**自己那份**方案算这一站的指纹。从机那头从它自己那份算，
        // 心跳与记录上报上来，这里比——两边都不需要谁先推一次方案。
        // 记录上对不上就地丢弃（RemoteExecutor 里），丢了一条就走 noteFlowVersion 报一次
        {
            const QByteArray flowJson = QJsonDocument(def.flow.toJson()).toJson(QJsonDocument::Compact);   // 20261015 ZJH 本代方案里这一站的流程
            m_mapRemoteFlowJson.insert(def.strName, flowJson);   // 20261015 ZJH Q13a：留着上线补推用
            const quint32 nFp = link::flowFingerprint(flowJson);
            m_mapFlowExpected.insert(def.strName, nFp);
            m_mapFlowMatched.insert(def.strName, true);
            pExec->setExpectedFlowVersion(nFp);
            const QString strStation = def.strName;
            const QString strLink = pSlot->strName;
            pExec->setStaleRecordSink([this, strStation, strLink](quint32 nGot, quint32 /*nExpected*/) {
                { QMutexLocker locker(&m_alignMutex); ++m_flowStats.nStaleRecords; }
                noteFlowVersion(strStation, strLink, nGot);
            });
            // 20260914 ZJH HC11：这一站的流程用到哪些算子（只比交集），以及推方案前的规格闸。
            // 闸在**调用方线程**上判：主机的签名表装配后只读，对端的那份是 LinkWorker 的带锁快照
            m_mapStationTools.insert(def.strName, link::toolTypesOf(QJsonDocument(def.flow.toJson()).toJson(QJsonDocument::Compact)));
            m_mapSpecMatched.insert(def.strName, true);
            pExec->setPushGate([this, pSlot](const QByteArray& flowJson, QString* pErr) {
                return link::toolSpecsCompatible(m_mapLocalToolSpecs, pSlot->pWorker->remoteToolSpecs(),
                                                 link::toolTypesOf(flowJson), pErr);
            });
            // 20261018 ZJH Q13f-T4（设计 R7）：这台从机报了产线没在跑——触发不发、计入触发失败（件号源线程上判，读锁护的快照）
            pExec->setTriggerGate([this, strLink](QString* pErr) { return remoteMayTrigger(strLink, pErr); });
        }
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
        pExec->setRecordSink([this, pAgg](const vision::RunRecord& rec) {
            // 20260914 ZJH HC11：不可信的远程工位（算子规格与主机不一致）的记录**不进汇总**，
            // 汇总按缺席判 NG。方案文件不一致那种在 RemoteExecutor 里按每条记录的指纹已经丢过了，
            // 这里是工位级的门；本机工位恒可信，一个字不变
            {
                QMutexLocker locker(&m_alignMutex);
                if (!stationTrustedLocked(rec.strStation)) { ++m_flowStats.nStaleRecords; return; }
            }
            // 20261029 ZJH 审核 S4：到达时刻由这里按主机时钟盖（与 tick 喂的 foundation::nowUs() 同一个时钟）。
            // 远程记录的 nDoneTsUs 是从机自己的单调时钟，两台机开机时刻不同，拿它当到达时刻会让超时判定失真
            pAgg->submit(rec, foundation::nowUs());   // 20261029 ZJH 本机、远程记录都在交进来这一刻按主机时钟盖到达时刻
        });

    // 20260914 ZJH HC9：要盯件号的是**主机驱动不了的那些远程工位**——`Hardware` 被 Line0
    // 打出来、`Continuous` 帧到即跑，两者主机都发不了触发，件号只能靠对齐，也就都会错位。
    // 反过来，`Software`/`Comm` 的远程工位件号是主机随触发一起给的（HC6-T5 那条路），
    // 天然不会错位，盯它们只会白报警
    for (const vision::StationDef& def : solution.stations) {
        if (link::isLocalExecutor(def.strExecutor)) continue;
        if (def.trigger == vision::TriggerMode::Software || def.trigger == vision::TriggerMode::Comm) continue;
        m_mapPartAligned.insert(def.strName, false);
    }

    // 每条链路的收帧与推进
    for (auto& pSlot : m_vecLinks) {
        LinkSlot* pRaw = pSlot.get();
        const QString strLink = pSlot->strName;
        pSlot->pWorker->setHeartbeatSink([this, pRaw](const link::HeartbeatMsg& hb) { onSlaveHeartbeat(pRaw, hb); });   // 20261019 ZJH Q13f 评审：带链路槽
        // 20260914 ZJH 状态推送接在**链路线程那一端**，不在 tick 里采样。
        // 采样会漏掉只存在几百毫秒的「握手中」——用例 ⑫ 当场照出来过一次
        pSlot->pWorker->setStateFn([this, strLink, pRaw](link::SessionState st) {
            // 20260914 ZJH HC11：刚上线先比算子规格，再把状态推给界面——界面看到「已上线」时
            // 这一站可不可信已经定了，不会先绿一下再红
            if (st == link::SessionState::Online) checkToolSpecs(pRaw);
            // 20261018 ZJH Q13f-T4：链路状态一变（断开、重连、刚上线），这条链路记的从机产线状态都作废——等这一会话的第一拍心跳
            //（链路线程上，心跳也在这条线程上到：不会把这一会话的新状态冲掉）
            noteSlaveLine(strLink, SlaveLine{});
            pRaw->nLastAckSeq.store(0);   // 20261018 ZJH Q13f-T4：新会话序号从头数，旧会话的应答作废
            // 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：刚上线——等这一会话的第一拍心跳再定要不要立件号基准（上线时从机多半停着）；别的档位不等。
            // 认上升沿用的「上一拍在不在连续运行」也作废（同上面清成不知道）
            pRaw->bBaseAwait = (st == link::SessionState::Online);  // 20261019 ZJH 只有刚上线这一档等第一拍心跳
            pRaw->bSlaveRunning = false;  // 20261019 ZJH 上一会话的作废
            if (m_linkStateFn) m_linkStateFn(strLink, st);
        });
        pSlot->pWorker->setFrameSink([pRaw](const link::LinkFrame& f) {
            // 20261018 ZJH Q13f-T4：应答只记最大序号（停线前发 Stop 要等它）；原来主机不看应答，这里也不判成败（对账看心跳）
            if (f.type == link::LinkMsgType::Ack) {
                link::AckMsg a;   // 20261018 ZJH 应答
                QString strIgnored;   // 20261018 ZJH 解不出来就算了
                if (link::AckMsg::fromPayload(f.payload, &a, &strIgnored) && a.nAckSeq > pRaw->nLastAckSeq.load()) pRaw->nLastAckSeq.store(a.nAckSeq);  // 20261019 ZJH 只往大里记（链路线程独写）
                return;   // 20261018 ZJH 应答不给执行器与对时
            }
            // 20260914 ZJH 逐个问过去：一条链路上挂着这台从机的全部工位。
            // 对时放最后——它只认 TimeSyncAck，被前面的执行器问过也不会误收
            for (link::RemoteExecutor* pEx : pRaw->vecRemotes) if (pEx->dispatch(f)) return;
            pRaw->pTimeSync->dispatch(f, foundation::nowUs());
        });
        pSlot->pWorker->addTick([pRaw](qint64 nNowUs) { pRaw->pTimeSync->tick(nNowUs); });
    }

    // 20260914 ZJH 先接一次「只记日志」的。组合根随后调 setVerdictSink 会把外部消费方并进来，
    // 而日志那一半不会因此丢掉（见 setVerdictSink 的实现）
    setVerdictSink({});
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
    pSlot->strName = QStringLiteral("主机");   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
    link::LinkWorker::Config wc;
    wc.strName = pSlot->strName;
    // 20260914 ZJH 从机在 HelloAck 里回报本机算子清单，主机推方案前逐节点比对（架构文档 §8.4）。
    // 不报的话主机只能把方案推过去、等这一站跑到那个节点才报错——那时产线已经在跑了
    wc.session = sessionCfgOf(m_cfg, /*bIsMaster*/false, assembler.registry().typeNames(),
                              toolSpecsOf(assembler.registry()));   // 20260914 ZJH HC11：连参数规格一起报
    const quint16 nPort = m_cfg.nListenPort;
    pSlot->pWorker = std::make_unique<link::LinkWorker>(wc, [nPort] {
        return makeTcpLinkAcceptor(nPort);
    });

    link::SlaveAgent::Config agCfg;
    agCfg.nMaxBufferedRecords = m_cfg.nUplinkBufferRecords;
    // 20261015 ZJH Q13a 评审 A-C2：注入了「收到推送之后怎么办」时，应用是异步的（投到主线程重装；产线正忙时要等忙完）——
    // 收下推送的当下不改指纹，等真装上了由下面那段按方案登记（重装就是重新 build）。不然从收下到装上这段，旧流程的记录盖着新指纹，
    // 主机当成新配方的结果收下
    agCfg.bFlowVersionOnPush = !m_fnFlowApply;
    m_pAgent = std::make_unique<link::SlaveAgent>(agCfg, *pSlot->pWorker);
    // 20261018 ZJH Q13f-T3（设计 R2）：工位门先关着——链路随装配就起（startEndpoint），起线（start）才开门
    m_pAgent->setStationsOpen(false);
    if (m_fnControl) m_pAgent->setControl(m_fnControl);   // 20261018 ZJH Q13f-T3（设计 R4）：主机的启动 / 停止交给组合根（投递到界面线程）
    {
        QMutexLocker locker(&m_lineMutex);   // 20261018 ZJH 与 setLineStatus 互斥
        // 20261018 ZJH Q13f-T3（设计 R3）：这一代代理补上记着的产线状态（心跳第一拍就带）
        if (m_bHasLineStatus) m_pAgent->setLineStatus(m_nLineCode, m_nLineBits, m_strLineError);
    }
    // 20260922 ZJH 配方层 P4：把「收到主机推来的流程之后怎么办」装到每个本机工位上。
    // 没注入时 LocalExecutor::pushFlow 会**明确拒绝**（而不是假装成功），这是它原来就有的行为，
    // 一个字没改——所以不注入的部署与今天完全一样
    if (m_fnFlowApply) {
        for (auto it = m_mapExecutors.constBegin(); it != m_mapExecutors.constEnd(); ++it) {
            if (auto* pLocal = dynamic_cast<link::LocalExecutor*>(it.value())) pLocal->setFlowApply(m_fnFlowApply);
        }
    }
    for (auto it = m_mapExecutors.constBegin(); it != m_mapExecutors.constEnd(); ++it)
        m_pAgent->addStation(it.key(), it.value());
    // 20260914 ZJH HC10：登记每个本机工位**现在跑的这份**方案的指纹。之后每条记录盖上它、
    // 每拍心跳报它；主机推方案成功时代理自己会从推来的那份重算
    for (const vision::StationDef& def : solution.stations) {
        if (!link::isLocalExecutor(def.strExecutor)) continue;
        m_pAgent->setFlowVersion(def.strName,
                                 link::flowFingerprint(QJsonDocument(def.flow.toJson()).toJson(QJsonDocument::Compact)));
    }

    // 20260914 ZJH HC9：每台本机相机一个发号器，并把「盖章」接到装配器的相机扇出上。
    // 没对齐过时发号器返回 0（= 未知），与 HC9 之前完全一样——**主机没发过对齐的从机，
    // 行为一个字不变**
    for (const vision::StationDef& def : solution.stations) {
        if (!link::isLocalExecutor(def.strExecutor)) continue;
        m_mapStationCameras.insert(def.strName, def.lstCameras);
        for (const QString& strCam : def.lstCameras)
            if (!m_mapSequencers.contains(strCam))
                m_mapSequencers.insert(strCam, std::make_shared<link::PartSequencer>());
    }
    {
        // 20260914 ZJH 按值捕获一份表：这个函数在**相机回调线程**上被调，捕获 this 就是
        // 在采集线程上读一个可能正在被重建的成员
        const QHash<QString, std::shared_ptr<link::PartSequencer>> mapSeq = m_mapSequencers;
        assembler.setPartStamp([mapSeq](const QString& strCamera) -> quint64 {
            const auto it = mapSeq.constFind(strCamera);
            return it == mapSeq.constEnd() ? 0 : it.value()->next();
        });
    }

    link::SlaveAgent* pAgent = m_pAgent.get();
    m_pAgent->setPartBase([this](const QString& strStation, quint64 nNextPartNo, QString* pErr) {
        const auto it = m_mapStationCameras.constFind(strStation);
        if (it == m_mapStationCameras.constEnd() || it.value().isEmpty()) {
            if (pErr) *pErr = QStringLiteral("工位 %1 没有相机，件号无处可盖").arg(strStation);   // 20260930 ZJH P6f：回给主机的应答（走网络）（i18n: skip）
            return false;
        }
        for (const QString& strCam : it.value())
            if (auto pSeq = m_mapSequencers.value(strCam)) pSeq->setBase(nNextPartNo);
        return true;
    });
    pSlot->pWorker->setFrameSink([pAgent](const link::LinkFrame& f) { pAgent->dispatch(f); });
    pSlot->pWorker->addTick([pAgent](qint64 nNowUs) { pAgent->poll(nNowUs); });
    pSlot->pWorker->setHeartbeatPayload([pAgent] { return pAgent->heartbeatPayload(); });
    m_vecLinks.push_back(std::move(pSlot));

    QZ_LOGI("LinkAssembler", QStringLiteral("从机装配完成：监听 %1，本机工位 %2 个")
                                 .arg(nPort).arg(m_mapExecutors.size()));
    return true;
}

void LinkAssembler::onPart(quint64 nPartNo, qint64 nAtUs) {
    m_nCurrentPartNo.store(nPartNo);   // 20260914 ZJH HC9：心跳比对拿它当基准
    // 20260914 ZJH HC12：停线中**一件都不触发**。件号照样记（复位对齐要拿它当基准），只是不驱动工位——
    // 这些件没检过，汇总里不会有它们，谁也别给它们盖章
    if (m_bHeld.load()) {
        { QMutexLocker locker(&m_holdMutex); ++m_holdStats.nPartsSkipped; }
        static thread_local vision::LogThrottle s_holdThrottle{5'000'000};
        int nSuppressed = 0;
        if (s_holdThrottle.shouldLog(QStringLiteral("停线"), 1, nAtUs, &nSuppressed))   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
            QZ_LOGW("LinkAssembler", QStringLiteral("停线中：第 %1 件到了但没检%2").arg(nPartNo)
                                         .arg(nSuppressed > 0 ? QStringLiteral("（期间压住 %1 条）").arg(nSuppressed) : QString()));
        return;
    }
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

void LinkAssembler::sendPartBase(const QString& strStation, quint64 nNextPartNo) {
    link::IStationExecutor* pEx = executor(strStation);
    if (!pEx) return;
    link::PartBaseMsg m;
    m.strStation = strStation;
    m.nNextPartNo = nNextPartNo;
    // 20260914 ZJH 直接走链路发：PartBase 不是 IStationExecutor 的四个动作之一，
    // 而且它只对远程工位有意义（本机工位的件号本来就是本机盖的）
    for (auto& pSlot : m_vecLinks) {
        for (link::RemoteExecutor* pRemote : pSlot->vecRemotes) {
            if (pRemote->station() != strStation) continue;
            QString strErr;
            if (!pSlot->pWorker->send(link::LinkMsgType::PartBase, m.toPayload(), &strErr)) {
                QZ_LOGW("LinkAssembler", QStringLiteral("给工位 %1 发件号对齐失败：%2").arg(strStation, strErr));
                return;
            }
            QMutexLocker locker(&m_alignMutex);
            ++m_alignStats.nBasesSent;
            m_mapPartAligned.insert(strStation, true);
            QZ_LOGI("LinkAssembler", QStringLiteral("工位 %1 件号对齐：下一次触发是第 %2 件")
                                         .arg(strStation).arg(nNextPartNo));
            return;
        }
    }
}

// 20261019 ZJH Q13f 评审 A-C2 / B-C1：给这条链路上要盯件号的远程工位立基准（原来在 tick 里链路上线那一拍做，挪到收心跳的链路线程上）
void LinkAssembler::sendSlotPartBases(LinkSlot* pSlot) {
    const quint64 nNext = m_nCurrentPartNo.load() + 1;   // 20261019 ZJH 下一件 = 主机此刻件号 + 1
    for (link::RemoteExecutor* pRemote : pSlot->vecRemotes) {   // 20261019 ZJH 这台从机上的远程工位
        bool bWatched = false;   // 20261019 ZJH 要不要盯件号（硬触发 / 连续的远程工位）
        { QMutexLocker locker(&m_alignMutex); bWatched = m_mapPartAligned.contains(pRemote->station()); }  // 20261019 ZJH 盯件号的名单（锁护）
        if (bWatched) sendPartBase(pRemote->station(), nNext);   // 20261019 ZJH 链路线程上调：直发
    }
}

void LinkAssembler::realignParts() {
    // 20260914 ZJH 显式复位：把每个要盯的工位重新对齐到「下一件」。
    // 只有这一处与「链路首次上线」会发对齐——偏差超限时**绝不**自动发，见头文件那段
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1：「链路首次上线」改为「这一会话里从机开始出帧」那一拍（见 onSlaveHeartbeat）
    const quint64 nNext = m_nCurrentPartNo.load() + 1;
    QStringList lstStations;
    { QMutexLocker locker(&m_alignMutex); lstStations = m_mapPartAligned.keys(); }
    for (const QString& strStation : lstStations) sendPartBase(strStation, nNext);
}

int LinkAssembler::pushFlowToSlaves(const vision::Solution& solution, QStringList* pFailed) {
    // 20260922 ZJH 配方层 P4（用户 09-22：「从机也要用配方切换」）。
    // 走的是现成的 RemoteExecutor::pushFlow——它自带两道闸：PLC 算子不许下放到从机
    // （flowAllowedOnSlave）、参数规格两端必须兼容（setPushGate）。两道都是架构线既有的，这里一个字不动。
    // 本函数只回答 README 里那句「缺的仍是『谁去调 pushFlow』」。
    int nOk = 0;
    for (const vision::StationDef& def : solution.stations) {
        if (link::isLocalExecutor(def.strExecutor)) continue;   // 本机工位不用推，它就在这台机上
        link::IStationExecutor* pExec = executor(def.strName);
        if (!pExec) {
            // 20260922 ZJH 方案里写着这一站派给从机，但装配时没建出执行器（那条链路没配起来）。
            // 静默跳过是不行的：那一站根本没人跑，得让调用方说出来
            if (pFailed) *pFailed << QCoreApplication::translate("quartz::app::LinkAssembler", "%1（这一站没有可用的链路）").arg(def.strName);
            continue;
        }
        const QByteArray flowJson = QJsonDocument(def.flow.toJson()).toJson(QJsonDocument::Compact);
        const quint32 nFp = link::flowFingerprint(flowJson);
        QString strErr;
        if (!pExec->pushFlow(flowJson, nFp, &strErr)) {
            if (pFailed) *pFailed << QCoreApplication::translate("quartz::app::LinkAssembler", "%1（%2）").arg(def.strName, strErr);
            continue;
        }
        ++nOk;
        openFlowSwitchGrace(def.strName);   // 20261015 ZJH 推出去了就开换型窗口（说明在 openFlowSwitchGrace）
    }
    return nOk;
}

void LinkAssembler::openFlowSwitchGrace(const QString& strStation) {
    // 20260922 ZJH 推出去了**不等于**从机已经换过去了：远程命令没有"等做完"的语义
    // （RemoteExecutor 的 true 只表示"发出去了"，这是 README 记在案的既有局限）。
    // 所以这里开一个换型窗口，让接下来若干次"指纹对不上"先不判——见 noteFlowVersion。
    // 额度按心跳周期估：缺省心跳 500 ms，40 次约 20 秒，够从机停机 + 重装配 + 重算指纹了；
    // 真要是二十秒还没换过去，那就是没换成，照旧停线才对
    // 20260922 ZJH 加锁，理由见 noteFlowVersion 里那段：本函数在主线程，那边在链路线程
    QMutexLocker locker(&m_alignMutex);
    m_mapFlowSwitchGrace.insert(strStation, QDeadlineTimer(m_nFlowSwitchGraceMs));
}

void LinkAssembler::requestFlowPush() {
    for (auto& pSlot : m_vecLinks) {
        if (pSlot->vecRemotes.empty()) continue;   // 20261015 ZJH 这条链路上没有派出去的工位
        // 20261015 ZJH 已经在线（且 tick 已认出过上线那一拍）：等不到下一次上线了，当场推
        if (pSlot->pWorker && pSlot->lastState == link::SessionState::Online && pSlot->pWorker->state() == link::SessionState::Online) {
            pushSlotFlows(pSlot.get());
            continue;
        }
        // 20261015 ZJH 上线那一拍推（停着换型之后起线、在跑换型链路重连都走这里）。Q13b 评审 A-I3：记在装配器这一层，重装 / 释放之后还在
        m_setPushOwed.insert(pSlot->strName);
        QZ_LOGI("LinkAssembler", QStringLiteral("链路 %1 还没上线：新配方的流程等它上线时下发").arg(pSlot->strName));
    }
}

void LinkAssembler::pushSlotFlows(LinkSlot* pSlot) {
    if (!pSlot) return;
    m_setPushOwed.remove(pSlot->strName);   // 20261015 ZJH 这一次推了（失败的由报警台账让人看到，不在这里反复重推）
    for (link::RemoteExecutor* pRemote : pSlot->vecRemotes) {
        const QString strStation = pRemote->station();
        const QByteArray flowJson = m_mapRemoteFlowJson.value(strStation);   // 20261015 ZJH 本代方案里这一站的流程
        if (flowJson.isEmpty()) continue;
        QString strErr;   // 20261015 ZJH 推不出去的原因（PLC 算子不许下放、规格不兼容、链路断）
        if (!pRemote->pushFlow(flowJson, link::flowFingerprint(flowJson), &strErr)) {
            QZ_LOGW("LinkAssembler", QStringLiteral("上线补推流程失败（%1）：%2——这一站还在按旧配方跑").arg(strStation, strErr));
            if (m_fnFlowPushFailed) m_fnFlowPushFailed(strStation, strErr);
            continue;
        }
        openFlowSwitchGrace(strStation);
        QZ_LOGI("LinkAssembler", QStringLiteral("链路 %1 上线：已把工位 %2 的流程下发").arg(pSlot->strName, strStation));
    }
}

void LinkAssembler::noteFlowVersion(const QString& strStation, const QString& strLink, quint32 nGot) {
    // 20260914 ZJH HC10：两边各自从自己那份流程算指纹，这里比。任一边是 0（算不出、
    // 或老版本从机没报）一律不判——拿一个未知的指纹去报警，比不报警更糟
    const quint32 nExpected = m_mapFlowExpected.value(strStation, 0);
    if (nExpected == 0 || nGot == 0) return;
    const bool bMatched = nGot == nExpected;
    // 20260922 ZJH **换型窗口**（配方层 P4，用户 09-22「从机也要用配方切换」）。
    // 刚把新流程推给这一站之后，从机要停机、改方案、重装配、重算指纹，这期间它上报的还是旧指纹。
    // 不管的话每次换配方都会当场停线——而那恰恰是换型**正常工作**的表现。
    // 对上了：立刻销掉额度并照常报「一致」（不必等额度耗完）。
    // 没对上且额度还有：扣一次，本轮不判——注意**不是**无限容忍，见下面一行。
    // 额度用完仍然对不上：落到下面照旧停线。一台悄悄没换过去的从机比停线危险得多
    // **加锁**：本函数跑在链路线程（记录丢弃 / 心跳），而 pushFlowToSlaves 在主线程写这张表。
    // 旁边同类的 m_mapFlowMatched 一直是加锁的（noteTrust 里），这张表当初漏了——复审时补上。
    // 锁只圈住「查表 + 决定」这一小段，**不能跨到下面的 noteTrust**：那里自己还要再取一次
    // 同一把锁，而 QMutex 缺省不可重入，跨着调会当场死锁
    bool bInGrace = false;
    {
        QMutexLocker locker(&m_alignMutex);
        const auto itGrace = m_mapFlowSwitchGrace.find(strStation);
        if (itGrace != m_mapFlowSwitchGrace.end()) {
            if (bMatched || itGrace.value().hasExpired()) {
                // 换过去了、或者窗口到期了：两种都关掉窗口，下面照旧判（到期那种就照旧停线）
                m_mapFlowSwitchGrace.erase(itGrace);
            } else {
                bInGrace = true;   // 还在窗口里，先不判——本次改动**唯一**会跳过既有判据的地方
            }
        }
    }
    if (bInGrace) return;
    // 20260914 ZJH 指纹按 8 位十六进制给：两边对照方案文件时要能报得出「我这份是 xxxxxxxx」
    const QString strGot = QStringLiteral("%1").arg(nGot, 8, 16, QLatin1Char('0'));
    const QString strExp = QStringLiteral("%1").arg(nExpected, 8, 16, QLatin1Char('0'));
    noteTrust(strStation, strLink, TrustKind::Flow, bMatched,
              bMatched ? QStringLiteral("从机的方案指纹 %1 与主机一致").arg(strGot)   // 20260930 ZJH P6f：只进日志（i18n: skip）
                       : QStringLiteral("从机跑的方案指纹是 %1，主机方案里这一站是 %2——两台机的方案不是同一份")   // 20260930 ZJH P6f：只进日志（i18n: skip）
                             .arg(strGot, strExp));
}

void LinkAssembler::checkToolSpecs(LinkSlot* pSlot) {
    // 20260914 ZJH HC11：跑在那条链路的线程上，刚上线那一刻。对端没报（老版本从机）就说一声、不判
    const link::ToolSpecMap remote = pSlot->pWorker->remoteToolSpecs();
    if (remote.isEmpty()) {
        if (!pSlot->vecRemotes.empty())
            QZ_LOGW("LinkAssembler", QStringLiteral("从机「%1」没报算子参数规格（老版本），跳过比对——"
                                                    "同名算子的参数规格是否一致无法校验").arg(pSlot->strName));
        return;
    }
    for (link::RemoteExecutor* pRemote : pSlot->vecRemotes) {
        const QString strStation = pRemote->station();
        QString strWhy;
        QStringList lstUnverifiable;
        const bool bOk = link::toolSpecsCompatible(m_mapLocalToolSpecs, remote, m_mapStationTools.value(strStation),
                                                   &strWhy, &lstUnverifiable);
        // 20260914 ZJH 前提三：主机自己没装那个插件，连指纹都算不出。文案写成「两端都没法校验」
        // 而不是「缺键」——前者才会让人去装插件，后者会被当成小事忽略
        if (!lstUnverifiable.isEmpty())
            QZ_LOGW("LinkAssembler", QStringLiteral("工位 %1 的算子 %2 主机没装，这些节点两端都没法校验")
                                         .arg(strStation, lstUnverifiable.join(QStringLiteral("、"))));
        noteTrust(strStation, pSlot->strName, TrustKind::Spec, bOk,
                  bOk ? QStringLiteral("算子参数规格与主机一致") : strWhy);   // 20260930 ZJH P6f：只进日志（i18n: skip）
    }
}

bool LinkAssembler::stationTrustedLocked(const QString& strStation) const {
    return m_mapFlowMatched.value(strStation, true) && m_mapSpecMatched.value(strStation, true);
}

void LinkAssembler::noteTrust(const QString& strStation, const QString& strLink, TrustKind kind, bool bMatched,
                              const QString& strDetail) {
    bool bTrusted = true;
    bool bOtherBad = false;
    {
        QMutexLocker locker(&m_alignMutex);
        QHash<QString, bool>& map = kind == TrustKind::Flow ? m_mapFlowMatched : m_mapSpecMatched;
        const auto it = map.find(strStation);
        if (it == map.end()) return;                   // 不是远程工位，不归这里管
        if (it.value() == bMatched) return;            // 没变化：一个工位只报一次，不刷屏
        it.value() = bMatched;
        if (!bMatched) ++(kind == TrustKind::Flow ? m_flowStats.nMismatchAlarms : m_flowStats.nSpecMismatchAlarms);
        // 20260914 ZJH 当前不可信的工位数按合起来的结论重数，两张表任一为假就算一个
        quint64 n = 0;
        for (auto jt = m_mapFlowMatched.constBegin(); jt != m_mapFlowMatched.constEnd(); ++jt)
            if (!stationTrustedLocked(jt.key())) ++n;
        m_flowStats.nMismatched = n;
        bTrusted = stationTrustedLocked(strStation);
        bOtherBad = bMatched && !bTrusted;
    }
    const QString strKind = kind == TrustKind::Flow ? QStringLiteral("方案") : QStringLiteral("算子参数规格");   // 20260930 ZJH P6f：只进日志（i18n: skip）
    QString strWhy = strDetail;
    if (bMatched) {
        strWhy += QStringLiteral("，恢复");   // 20260930 ZJH P6f：只进日志（i18n: skip）
        // 一边恢复了、另一边还坏着：界面不能只看到「恢复」两个字
        if (bOtherBad)
            strWhy += kind == TrustKind::Flow ? QStringLiteral("（但算子参数规格仍不一致）")   // 20260930 ZJH P6f：只进日志（i18n: skip）
                                              : QStringLiteral("（但方案文件仍不一致）");   // 20260930 ZJH P6f：只进日志（i18n: skip）
        QZ_LOGI("LinkAssembler", QStringLiteral("工位 %1（链路 %2）%3已一致：%4").arg(strStation, strLink, strKind, strWhy));
    } else {
        // 20260914 ZJH 用 Error：这一站的记录从此被丢弃、汇总按缺席判，整线会一路 NG——
        // 现场第一反应是怀疑产品，这条日志必须刺眼到让人先看它
        QZ_LOGE("LinkAssembler", QStringLiteral("工位 %1（链路 %2）%3不一致：%4。"
                                                "**该工位的记录从此丢弃，直到两端一致**")
                                     .arg(strStation, strLink, strKind, strWhy));
    }
    // 出了锁再推：回调会一路跑到界面那条桥上，持锁推的话界面回头问一次 flowStats() 就是自锁
    if (m_flowMatchFn) m_flowMatchFn(strStation, bTrusted, strWhy);
    // 20260914 ZJH HC12：不一致 ⇒ 停线；恢复一致 ⇒ 只清这一条原因，**不放行**（放行只走 resetLine）
    const QString strKey = (kind == TrustKind::Flow ? QStringLiteral("方案:") : QStringLiteral("规格:")) + strStation;   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
    if (bMatched) dropHoldReason(strKey);
    else addHoldReason(strKey, QStringLiteral("工位 %1 %2不一致：%3").arg(strStation, strKind, strDetail));   // 20260930 ZJH P6f：只进日志（i18n: skip）
}

// ======================= HC12：停线闸 =======================

void LinkAssembler::addHoldReason(const QString& strKey, const QString& strWhy, bool bForce) {
    if (!bForce && !m_cfg.bStopLineOnError) return;   // 关了开关：照样报警、照样丢记录，只是不停线
    bool bFirst = false;
    QString strAll;
    {
        QMutexLocker locker(&m_holdMutex);
        m_mapHoldReasons.insert(strKey, strWhy);
        bFirst = !m_bHeld.exchange(true);
        if (bFirst) ++m_holdStats.nHolds;
        strAll = joinHoldReasonsLocked();
    }
    if (bFirst) {
        // 20260914 ZJH 用 Error：这是整条线停下来的那一刻，日志里必须一眼找得到「为什么停」
        QZ_LOGE("LinkAssembler", QStringLiteral("**停线**：%1。件号源不再驱动工位，需人工复位（resetLine）").arg(strAll));
        if (m_cfg.holdOutput.configured()) m_nHoldOutputPending.store(1);
    } else {
        QZ_LOGW("LinkAssembler", QStringLiteral("停线中又添一条原因：%1").arg(strWhy));
    }
    if (m_lineHoldFn) m_lineHoldFn(true, strAll);
}

void LinkAssembler::dropHoldReason(const QString& strKey) {
    QMutexLocker locker(&m_holdMutex);
    m_mapHoldReasons.remove(strKey);
}

QString LinkAssembler::joinHoldReasonsLocked() const {
    QStringList lst = m_mapHoldReasons.values();
    lst.sort();   // 同一组原因每次拼出来一个字不差
    return lst.join(QStringLiteral("；"));   // 20260930 ZJH P6f：只进日志（i18n: skip）
}

void LinkAssembler::holdLine(const QString& strWhy) {
    addHoldReason(QStringLiteral("手工"), QStringLiteral("手工停线：%1").arg(strWhy), /*bForce*/true);   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
}

bool LinkAssembler::resetLine(QString* pErr) {
    realignParts();   // 件号错位那一类的复位动作；没有要盯的工位时它什么都不做
    // 20260914 ZJH 两把锁**不嵌套**：先抄一份对齐表，再进停线的锁
    QHash<QString, bool> mapAligned;
    { QMutexLocker locker(&m_alignMutex); mapAligned = m_mapPartAligned; }
    bool bReleased = false;
    QString strLeft;
    {
        QMutexLocker locker(&m_holdMutex);
        for (auto it = m_mapHoldReasons.begin(); it != m_mapHoldReasons.end();) {
            const QString& strKey = it.key();
            // 件号类：对齐已经重发成功（partAligned 为真）才算清；手工类：人来复位就是清
            const bool bPartCleared = strKey.startsWith(QStringLiteral("件号:")) && mapAligned.value(strKey.mid(3), true);   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
            if (bPartCleared || strKey == QStringLiteral("手工")) it = m_mapHoldReasons.erase(it);   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
            else ++it;
        }
        if (m_mapHoldReasons.isEmpty()) {
            if (m_bHeld.exchange(false)) { ++m_holdStats.nReleases; bReleased = true; }
        } else {
            strLeft = joinHoldReasonsLocked();
        }
    }
    if (!strLeft.isEmpty()) {
        // 20260914 ZJH 按了按钮没反应比按了没用更糟——拒绝放行时要说清还剩什么
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "不能放行，原因还没清：%1").arg(strLeft);
        QZ_LOGW("LinkAssembler", QStringLiteral("人工复位被拒：%1").arg(strLeft));
        return false;
    }
    if (bReleased) {
        QZ_LOGI("LinkAssembler", QStringLiteral("停线解除（人工复位）"));
        if (m_cfg.holdOutput.configured()) m_nHoldOutputPending.store(2);
        if (m_lineHoldFn) m_lineHoldFn(false, QStringLiteral("人工复位"));   // 20260930 ZJH P6f：只进日志（i18n: skip）
    }
    return true;
}

void LinkAssembler::flushHoldOutput() {
    // 20260914 ZJH 件号源线程上。一次 PLC 往返最长 2 s，所以只能在这条线程做
    const int n = m_nHoldOutputPending.exchange(0);
    if (n == 0 || !m_pCommPool) return;
    const quint16 nValue = static_cast<quint16>(n == 1 ? m_cfg.holdOutput.nHoldValue : m_cfg.holdOutput.nRunValue);
    QString strErr;
    if (m_pCommPool->writeWords(m_cfg.holdOutput.strChannel, m_cfg.holdOutput.nAddress, {nValue}, &strErr)) {
        QZ_LOGI("LinkAssembler", QStringLiteral("停线信号已写 PLC：%1 地址 %2 = %3（%4）")
                                     .arg(m_cfg.holdOutput.strChannel).arg(m_cfg.holdOutput.nAddress).arg(nValue)
                                     .arg(n == 1 ? QStringLiteral("停") : QStringLiteral("行")));
        return;
    }
    { QMutexLocker locker(&m_holdMutex); ++m_holdStats.nOutputFailures; }
    // 20260914 ZJH 写不进去要刺眼：软件以为停了线，PLC 那边传送带还在走。下一拍重试——
    // 但**别盖掉**这期间新挂上的请求（比如刚刚有人复位了）
    QZ_LOGE("LinkAssembler", QStringLiteral("停线信号没写进 PLC（%1 地址 %2 值 %3）：%4，下一拍重试")
                                 .arg(m_cfg.holdOutput.strChannel).arg(m_cfg.holdOutput.nAddress).arg(nValue).arg(strErr));
    int nExpected = 0;
    m_nHoldOutputPending.compare_exchange_strong(nExpected, n);
}

QString LinkAssembler::holdReason() const {
    QMutexLocker locker(&m_holdMutex);
    return joinHoldReasonsLocked();
}

LinkAssembler::HoldStats LinkAssembler::holdStats() const {
    QMutexLocker locker(&m_holdMutex);
    return m_holdStats;
}

void LinkAssembler::onSlaveHeartbeat(LinkSlot* pSlot, const link::HeartbeatMsg& hb) {  // 20261019 ZJH 那条链路的线程上调
    const QString& strLink = pSlot->strName;   // 20261019 ZJH Q13f 评审：链路名（下面沿用原来的名字）
    // 20261018 ZJH Q13f-T4（设计 R3 / R5）：从机报的产线状态先记下（对账、触发闸、界面都看它）；老版本从机不带 = 不知道
    SlaveLine line;   // 20261018 ZJH 这一拍的
    if (hb.bHasLine) {  // 20261019 ZJH 带了 line 段才算知道
        line.bKnown = true;                 // 20261018 ZJH 知道了
        line.nCode = hb.nLineCode;          // 20261018 ZJH 状态码
        line.nBits = hb.nLineBits;          // 20261018 ZJH 状态位
        line.strError = hb.strLineError;    // 20261018 ZJH 出错原因
    }
    noteSlaveLine(strLink, line);  // 20261019 ZJH 记下；变了就推
    // 20260914 ZJH HC10：方案指纹比对**先于**件号比对，而且不依赖件号源——
    // 两台机方案不一致这件事与有没有 PLC 无关
    for (auto it = hb.mapFlowVersion.constBegin(); it != hb.mapFlowVersion.constEnd(); ++it)
        noteFlowVersion(it.key(), strLink, it.value());

    // 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：件号基准改在「这一会话里从机开始出帧」那一拍立——从机链路常驻之后，主机上线时从机多半停着
    //（相机不取流），那一拍立的基准等从机起来已经晚了好几件，从机的第 N+k 件盖成 N+1。要立的两种情形：
    //   ① 上线后的第一拍心跳：从机在连续运行，或没报产线状态（无头从机：照旧当「上线时就在跑」）；
    //   ② 从机报的产线从「不在连续运行」变成「在连续运行」（主机对账带起来的、本机接管后自己起的都算）。
    // 从机起线 / 停线时自己把发号器撤回没对齐（帧盖 0 = 未知，主机不收），所以它起线到收到基准之间的帧不会盖错号
    const bool bRunsNow = line.bKnown && slaveRunsContinuous(line.nCode);   // 20261019 ZJH 这一拍从机在不在连续运行
    bool bBaseDue = false;                                                  // 20261019 ZJH 这一拍要不要立基准
    if (pSlot->bBaseAwait) {                                                // 20261019 ZJH ① 这一会话的第一拍心跳
        pSlot->bBaseAwait = false;                                          // 20261019 ZJH 只认第一拍
        bBaseDue = !line.bKnown || bRunsNow;                                // 20261019 ZJH 没报产线状态，或在连续运行
    } else if (bRunsNow && !pSlot->bSlaveRunning) {                         // 20261019 ZJH ② 刚开始连续运行
        bBaseDue = true;                                                    // 20261019 ZJH 要立
    }
    pSlot->bSlaveRunning = bRunsNow;   // 20261019 ZJH 记下（认下一次上升沿）
    if (bBaseDue) {                    // 20261019 ZJH 立基准
        sendSlotPartBases(pSlot);      // 20261019 ZJH 链路线程上：直发
        return;                        // 20261019 ZJH 这一拍报的件号是基准之前的：不比
    }
    // 20261019 ZJH 从机报了不在连续运行（停着、单次运行、出错、启动中）：它报的件号是上一轮留下的，与主机此刻的件号比没有意义——
    // 原来这里照比，从机停着、主机在跑时几拍之后就报「落后太多」并停线
    if (line.bKnown && !bRunsNow) return;

    // 20260914 ZJH 跑在那条链路的线程上。没有件号源时不比对——没有主机件号就没有基准，
    // 拿 0 去比会把每一拍都判成偏差
    if (!m_pPartSource) return;
    const quint64 nMaster = m_nCurrentPartNo.load();
    if (nMaster == 0) return;

    // 20260914 ZJH 要推给界面的都先攒在这里，**出了锁再发**：回调会一路跑到界面那条桥上，
    // 持锁发的话任何一个读统计的地方都要跟着等；更糟的是界面那边万一回头来问一次
    // alignStats()，就是自锁
    struct Pending { QString strStation; QString strWhy; };
    QList<Pending> lstPush;

    for (auto it = hb.mapLastPartNo.constBegin(); it != hb.mapLastPartNo.constEnd(); ++it) {
        const QString& strStation = it.key();
        const quint64 nSlave = it.value();
        bool bWatched = false;
        { QMutexLocker locker(&m_alignMutex); bWatched = m_mapPartAligned.contains(strStation); }
        if (!bWatched || nSlave == 0) continue;

        // 20260914 ZJH 判据分两个方向，**不对称**，这是想清楚的：
        //   * 从机**跑在主机前面**（nSlave > nMaster）⇒ 它盖出了主机还没见过的件号，
        //     只可能是相机多打了一下。这是确定的故障，一超出就报。
        //   * 从机**落在后面** ⇒ 既可能是相机漏打，也可能只是处理与心跳的正常滞后。
        //     架构文档 §8.6 写的是「偏差超过 1」，那个数只在「心跳周期远短于节拍」时成立；
        //     10 fps 的线上 500 ms 心跳天然就落后好几件，拿 1 去卡会一直假报警。
        //     所以落后方向给一个容差，并在文档里写明这与 §8.6 字面值的出入
        const bool bAhead  = nSlave > nMaster;
        const bool bBehind = nMaster > nSlave && (nMaster - nSlave) > kBehindTolerance;
        if (!bAhead && !bBehind) continue;

        const QString strWhy = QCoreApplication::translate("quartz::app::LinkAssembler", "从机报第 %1 件，主机在第 %2 件%3")
                                   .arg(nSlave).arg(nMaster)
                                   .arg(bAhead ? QCoreApplication::translate("quartz::app::LinkAssembler", "（从机跑在前面，相机多打了一下）")
                                               : QCoreApplication::translate("quartz::app::LinkAssembler", "（从机落后太多，相机漏打或卡住）"));
        {
            QMutexLocker locker(&m_alignMutex);
            if (!m_mapPartAligned.value(strStation, false)) continue;   // 已经报过一次，不刷屏
            m_mapPartAligned.insert(strStation, false);
            ++m_alignStats.nDriftAlarms;
            ++m_alignStats.nMisaligned;
        }
        // 20260914 ZJH 用 Error 而不是 Warn：件号错位之后每条记录看着都正常、汇总照样
        // 「凑齐」，只是凑的是别的件的数据。这是最安静也最贵的一种错，必须刺眼
        QZ_LOGE("LinkAssembler", QStringLiteral("工位 %1（链路 %2）件号错位：%3。"
                                                "**该工位的结果从此不可信，需复位对齐**")
                                     .arg(strStation, strLink, strWhy));
        lstPush.push_back(Pending{strStation, strWhy});
    }

    if (m_partAlignFn)
        for (const Pending& p : lstPush) m_partAlignFn(p.strStation, /*bAligned*/false, p.strWhy);
    // 20260914 ZJH HC12：件号错位是「错数据」⇒ 停线（用户裁定）。原因按工位记，复位对齐之后由 resetLine 清
    for (const Pending& p : lstPush)
        addHoldReason(QStringLiteral("件号:") + p.strStation, QStringLiteral("工位 %1 件号错位：%2").arg(p.strStation, p.strWhy));   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
}

LinkAssembler::PartAlignStats LinkAssembler::alignStats() const {
    QMutexLocker locker(&m_alignMutex);
    return m_alignStats;
}

bool LinkAssembler::partAligned(const QString& strStation) const {
    QMutexLocker locker(&m_alignMutex);
    return m_mapPartAligned.value(strStation, true);   // 不在盯的名单里 ⇒ 无所谓准不准
}

LinkAssembler::FlowMatchStats LinkAssembler::flowStats() const {
    QMutexLocker locker(&m_alignMutex);
    return m_flowStats;
}

bool LinkAssembler::flowMatched(const QString& strStation) const {
    QMutexLocker locker(&m_alignMutex);
    return stationTrustedLocked(strStation);   // 不是远程工位 ⇒ 恒真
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

bool LinkAssembler::start(QString* pErr, bool bOpenStations) {  // 20261019 ZJH 起线（见头文件）
    if (!isActive()) return true;
    for (auto& pSlot : m_vecLinks) {
        if (pSlot->pWorker->isRunning()) continue;   // 20261018 ZJH Q13f-T3：从机链路随装配已经起了（startEndpoint）：不重起
        if (!pSlot->pWorker->start()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "链路 %1 启动失败").arg(pSlot->strName);
            stopLine();   // 20261019 ZJH Q13f 评审 A-M9：从机只关门（起来了的链路照旧在，同 T3 的取舍）；主机整个停（= 原来的 stop）
            return false;
        }
    }
    // 20260914 ZJH 件号源**最后起**：它一起来就会开始触发工位，而那时链路该已经在连了。
    // 反过来的话，第一批件的远程触发会撞上「链路还没上线」而白白失败一批
    if (m_pPartSource) {
        m_pPartHost = std::make_unique<foundation::WorkerHost>(
            std::make_unique<PartWorker>(m_pPartSource.get(), m_cfg.partSource.nPollMs, [this] { flushHoldOutput(); }));
        if (!m_pPartHost->start()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "件号源线程启动失败");
            stopLine();   // 20261019 ZJH Q13f 评审 A-M9：件号源只有主机有——等于原来的 stop
            return false;
        }
    }
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：【从机侧】工位起来之前把件号作废——上一轮的号不能盖到这一轮的帧上；主机看到「在连续运行」那一拍重立基准
    if (m_cfg.role == link::LinkRole::Slave) resetSlavePartNumbering();
    if (bOpenStations) openStations();   // 20261019 ZJH Q13f 评审 B-I2：产线起线传假，全部起来之后再开
    m_bStarted = true;
    m_bReconcile = m_cfg.role == link::LinkRole::Master;   // 20261019 ZJH Q13f 评审 A-C1 / B-C2：主机起线开对账（发过 Stop 就关）
    return true;
}

// 20261018 ZJH Q13f-T3：从机链路随装配起（见头文件）
bool LinkAssembler::startEndpoint(QString* pErr) {
    if (m_cfg.role != link::LinkRole::Slave) return true;   // 20261018 ZJH 主机 / 单机：链路跟着产线起（start）
    for (auto& pSlot : m_vecLinks) {  // 20261019 ZJH 从机只有一条（连主机的那条）
        if (pSlot->pWorker->isRunning()) continue;   // 20261018 ZJH 已经在跑：幂等
        if (!pSlot->pWorker->start()) {              // 20261018 ZJH 起不来（端口被占……）
            // 20261018 ZJH 拒：点名链路（与 start 同一句）
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "链路 %1 启动失败").arg(pSlot->strName);
            return false;  // 20261019 ZJH 起不来（装配失败，产线进出错态）
        }
    }
    return true;   // 20261018 ZJH 监听着（门关着）
}

// 20261018 ZJH Q13f-T3：产线停（见头文件）——从机只关门、链路照旧；主机整个停
void LinkAssembler::stopLine() {
    if (m_cfg.role != link::LinkRole::Slave) {   // 20261018 ZJH 主机（单机时 stop 也什么都不做）
        stop();                                  // 20261018 ZJH 链路跟着产线停（HC9：上线那一拍才是件号基准点）
        // 20261019 ZJH Q13f 评审：上面那句的理由改成——件号基准取主机此刻的件号，主机停着时件号源不跑、那个数是上一轮的
        return;  // 20261019 ZJH 主机：停完了
    }
    if (m_pAgent) m_pAgent->setStationsOpen(false);   // 20261018 ZJH 关门：等正在派的那一条派完（调用方随后停工位）
    resetSlavePartNumbering();                         // 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：停线之后出的帧（本机单次运行）盖 0、心跳不带上一轮的件号
    m_bStarted = false;                                // 20261018 ZJH 产线不在跑了（链路还在）
}

// 20261019 ZJH Q13f 评审 B-I2：开从机的工位门（见头文件）
void LinkAssembler::openStations() {
    if (m_pAgent) m_pAgent->setStationsOpen(true);   // 20261018 ZJH Q13f-T3（设计 R2）：从机起线：开工位门（主机来的触发、改参照收）
}

bool LinkAssembler::stationsOpen() const {  // 20261019 ZJH 工位门开没开（见头文件）
    return m_pAgent && m_pAgent->stationsOpen();   // 20261018 ZJH 只有从机有门
}

bool LinkAssembler::endpointRunning() const {  // 20261019 ZJH 有没有链路线程在跑（见头文件）
    for (const auto& pSlot : m_vecLinks) {  // 20261019 ZJH 逐条看
        if (pSlot->pWorker && pSlot->pWorker->isRunning()) return true;   // 20261018 ZJH 有一条在跑
    }
    return false;   // 20261018 ZJH 一条都没起
}

// 20261019 ZJH Q13f 评审 A-C2 / B-C1：【从机侧】各相机的发号器对齐着没有（见头文件）
QHash<QString, bool> LinkAssembler::slavePartNumbering() const {
    QHash<QString, bool> map;   // 20261019 ZJH 相机名 → 对齐着
    for (auto it = m_mapSequencers.constBegin(); it != m_mapSequencers.constEnd(); ++it) map.insert(it.key(), it.value()->hasBase());   // 20261019 ZJH 逐台问
    return map;   // 20261019 ZJH 主机 / 单机没有发号器：空
}

// 20261018 ZJH Q13f-T3：记下本机产线状态、交给这一代的从机代理（见头文件）
void LinkAssembler::setLineStatus(int nCode, quint16 nBits, const QString& strError) {
    QMutexLocker locker(&m_lineMutex);   // 20261018 ZJH 与装配时补上互斥
    m_bHasLineStatus = true;             // 20261018 ZJH 设过了
    m_nLineCode = nCode;                 // 20261018 ZJH 状态码
    m_nLineBits = nBits;                 // 20261018 ZJH 状态位
    m_strLineError = strError;           // 20261018 ZJH 出错原因
    if (m_pAgent) m_pAgent->setLineStatus(nCode, nBits, strError);   // 20261018 ZJH 从机：随下一拍心跳报给主机（代理内部锁护）
}

void LinkAssembler::release() {
    clearAll();   // 20261015 ZJH Q13a-T2 停链路与件号源线程、拆执行器（clearAll 自己先停线程再拆）
}

void LinkAssembler::stop() {
    // 20260914 ZJH 件号源**最先停**：它每拍都在调执行器的 trigger()，停晚了就是往
    // 正在拆的链路上打。与 start() 的顺序正好相反
    if (m_pPartHost) { m_pPartHost->stop(); m_pPartHost.reset(); }
    stopLinkWorkers();      // 20261019 ZJH Q13f 评审 A-I2：停之前在跑的推一次离线（原来主机停线后状态条一直是「已上线 · 运行中」）
    m_bStarted = false;
    m_bReconcile = false;   // 20261019 ZJH Q13f 评审 A-C1：链路停了，不对账
}

// 20261019 ZJH Q13f 评审 A-I2 / B-I3：停各链路线程（见头文件）
void LinkAssembler::stopLinkWorkers() {
    for (auto& pSlot : m_vecLinks) {  // 20261019 ZJH 逐条停
        if (!pSlot->pWorker) continue;                          // 20261019 ZJH 没有链路线程对象（不会：装配时都建了）
        const bool bWasRunning = pSlot->pWorker->isRunning();   // 20261019 ZJH 停之前在不在跑
        pSlot->pWorker->stop();                                 // 20261019 ZJH 停（等线程退出；会话与 socket 在那条线程上析构）
        pSlot->lastState = link::SessionState::Offline;         // 20261019 ZJH tick 从离线认起上线那一拍（停了马上又起时欠推不漏）
        if (!bWasRunning || m_bQuietStop) continue;             // 20261019 ZJH 本来就没在跑：没有要撤的；析构里停：不推
        if (m_cfg.role == link::LinkRole::Master) noteSlaveLine(pSlot->strName, SlaveLine{});   // 20261019 ZJH 主机：那头从机的产线状态作废
        if (m_linkStateFn) m_linkStateFn(pSlot->strName, link::SessionState::Offline);           // 20261019 ZJH 推「离线」（界面那头转投主线程）
    }
}

// 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：【从机侧】件号作废（见头文件）
void LinkAssembler::resetSlavePartNumbering() {
    for (auto it = m_mapSequencers.constBegin(); it != m_mapSequencers.constEnd(); ++it) it.value()->setBase(0);   // 20261019 ZJH 撤回没对齐：之后的帧盖 0（主机当未知）
    if (m_pAgent) m_pAgent->resetPartTracking();   // 20261019 ZJH 心跳不再带上一轮的最后件号
}

void LinkAssembler::tick(qint64 nNowUs) {
    if (m_pAggregator) m_pAggregator->tick(nNowUs);
    // 20261018 ZJH Q13f-T4（设计 R5）：主机在连续运行（链路起着）——按从机心跳对账：在线、报了就绪（就绪、不忙、没接管）、
    // 距上次发 Start 够 m_nStartRetryMs → 发 Start。上线那一拍不拿旧状态（链路状态一变就清成不知道，等这一会话的第一拍心跳）
    // 20261019 ZJH Q13f 评审 A-C1 / B-C2：判对账开关（m_bReconcile）而不判 m_bStarted——优雅停止等动作的那几秒链路还在、m_bStarted 还真，
    // 发过 Stop 之后从机停下报就绪，原来这里会再发一次 Start 把它拉起来，主机随后停链路、不再发 Stop
    if (m_cfg.role == link::LinkRole::Master && m_bReconcile) {
        for (auto& pSlot : m_vecLinks) {  // 20261019 ZJH 逐台从机对账
            if (!pSlot->pWorker || pSlot->pWorker->state() != link::SessionState::Online) continue;   // 20261018 ZJH 离线：等上线
            SlaveLine sl;   // 20261018 ZJH 这台从机的状态（锁护拷一份）
            {
                QMutexLocker locker(&m_slaveMutex);  // 20261019 ZJH 与链路线程的写互斥
                sl = m_mapSlaveLines.value(pSlot->strName);  // 20261019 ZJH 拷一份（没有 = 不知道）
            }
            if (!sl.bKnown || !(sl.nBits & vision::linebits::kReady)) continue;   // 20261018 ZJH 不知道 / 不是就绪（在跑、出错、接管、忙…）：不发
            const auto it = m_mapLastStartUs.constFind(pSlot->strName);   // 20261018 ZJH 上次发 Start
            if (it != m_mapLastStartUs.constEnd() && nNowUs - it.value() < static_cast<qint64>(m_nStartRetryMs) * 1000) continue;   // 20261018 ZJH 刚发过：等
            QString strErr;   // 20261018 ZJH 发不出去的原因
            if (sendControl(pSlot.get(), QStringLiteral("Start"), &strErr)) {  // 20261019 ZJH 入出站队列（链路线程代发）
                m_mapLastStartUs.insert(pSlot->strName, nNowUs);   // 20261018 ZJH 记下（限频）
                QZ_LOGI("LinkAssembler", QStringLiteral("从机 %1 报就绪：发启动").arg(pSlot->strName));   // i18n: skip（日志）
            } else {
                QZ_LOGW("LinkAssembler", QStringLiteral("给从机 %1 发启动没发出去：%2").arg(pSlot->strName, strErr));   // i18n: skip（日志）
            }
        }
    }
    // 20260914 ZJH HC9：认出「链路刚上线」这个瞬间并建立件号基准。这是**唯一**一处自动
    // 发对齐的地方——偏差超限时绝不自动重发（见头文件 realignParts 那段）。
    // 放在 tick 里而不是心跳回调里：刚上线的那一刻还没有心跳，而基准要在第一件之前立好
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1：这一拍现在只还欠推的流程——件号基准挪到收心跳那条线程上（onSlaveHeartbeat）
    for (auto& pSlot : m_vecLinks) {
        if (!pSlot->pWorker) continue;
        const link::SessionState now = pSlot->pWorker->state();
        const link::SessionState was = pSlot->lastState;
        pSlot->lastState = now;
        // 20260914 ZJH 这里**只管自动对齐**，不管推送。推送接在链路线程那一端
        // （`LinkWorker::setStateFn`）——在这儿推等于按 tick 的节拍采样，
        // 只存在几百毫秒的「握手中」照样会漏，用例 ⑫ 照出来过。
        // 对齐用采样没问题：它只需要知道「已经上线了」，不需要抓瞬态
        if (now != link::SessionState::Online || was == link::SessionState::Online) continue;
        // 20261015 ZJH Q13a：换型之后欠着的流程推送在这一拍还（主线程，与 requestFlowPush 同一条线程）；Q13b 评审 A-I3：欠推按链路名记、跨重装
        if (m_setPushOwed.contains(pSlot->strName)) pushSlotFlows(pSlot.get());
        // 20261019 ZJH Q13f 评审 A-C2 / B-C1：件号基准不再在这一拍立——上线时从机多半停着；等它报「在连续运行」那一拍（onSlaveHeartbeat）
    }
}

void LinkAssembler::onRecord(const vision::RunRecord& rec) {
    // 20260914 ZJH 走执行器而不是直接喂汇总/代理：本机与远程于是是同一条路，
    // 读代码的人不用在脑子里分两种情形
    auto it = m_mapLocals.constFind(rec.strStation);
    if (it != m_mapLocals.constEnd()) it.value()->onRecord(rec);
    // 20260914 ZJH 从机侧还要把它交给代理上送主机（主机侧 m_pAgent 为空，这一句自然跳过）
    if (m_pAgent) m_pAgent->onRecord(rec);
}

void LinkAssembler::logVerdict(const link::PartVerdict& v) {
    // 20260914 ZJH 「没检」与「检出不合格」分开写。§16-4 的原话：「报文要让人一眼分得清
    // 『没检』与『检出不合格』，这两件事绝不能混成同一个红灯」
    QString strWhy;
    if (!v.lstMissing.isEmpty()) strWhy += QStringLiteral("；未到工位：%1").arg(v.lstMissing.join(QStringLiteral("、")));   // 20260930 ZJH P6f：只进日志（i18n: skip）
    if (!v.lstNotOk.isEmpty())   strWhy += QStringLiteral("；判不合格：%1").arg(v.lstNotOk.join(QStringLiteral("、")));   // 20260930 ZJH P6f：只进日志（i18n: skip）
    const QString strText = QStringLiteral("第 %1 件 %2（%3，到 %4/%5，跨度 %6 ms）%7")   // 20260930 ZJH P6f：只进日志（i18n: skip）
                                .arg(v.nPartKey)
                                .arg(v.bOk ? QStringLiteral("合格") : QStringLiteral("**不合格**"))   // 20260930 ZJH P6f：只进日志（i18n: skip）
                                .arg(v.bTimedOut ? QStringLiteral("超时出判定") : QStringLiteral("凑齐出判定"))   // 20260930 ZJH P6f：只进日志（i18n: skip）
                                .arg(v.nReported).arg(v.nExpected)
                                .arg(v.nSpanUs / 1000)
                                .arg(strWhy);
    if (v.bOk) QZ_LOGI("Verdict", strText);
    else       QZ_LOGW("Verdict", strText);
}

void LinkAssembler::setVerdictSink(link::PartAggregator::VerdictFn fn) {
    if (!m_pAggregator) return;
    // 20260914 ZJH 日志**总是**记，外面接不接是另一回事——把两件事串成一个回调，
    // 免得「组合根忘了接」与「判定根本没算出来」在现象上分不开
    m_pAggregator->setVerdictSink([fn = std::move(fn)](const link::PartVerdict& v) {
        logVerdict(v);
        if (fn) fn(v);
    });
}

link::IStationExecutor* LinkAssembler::executor(const QString& strStation) {
    auto it = m_mapExecutors.constFind(strStation);
    return it == m_mapExecutors.constEnd() ? nullptr : it.value();
}

bool LinkAssembler::hasRemoteStations() const {
    for (const auto& pSlot : m_vecLinks) {
        if (!pSlot->vecRemotes.empty()) return true;   // 20261015 ZJH 这台从机上派了工位
    }
    return false;   // 20261015 ZJH 没有（从机侧的链路槽不挂远程执行器）
}

QStringList LinkAssembler::executorNames() const {
    QStringList lst;
    for (auto it = m_mapExecutors.constBegin(); it != m_mapExecutors.constEnd(); ++it) lst << it.key();
    lst.sort();   // 稳定顺序：日志与界面列表不该每次重排
    return lst;
}

// 20261018 ZJH Q13f-T4：从机产线状态快照（见头文件）
QHash<QString, LinkAssembler::SlaveLine> LinkAssembler::slaveLines() const {
    QMutexLocker locker(&m_slaveMutex);   // 20261018 ZJH 与链路线程的写互斥
    return m_mapSlaveLines;               // 20261018 ZJH 拷一份
}

// 20261018 ZJH Q13f-T4：记下这条链路的从机产线状态；变了就推（链路线程上调）
void LinkAssembler::noteSlaveLine(const QString& strLink, const SlaveLine& line) {
    {
        QMutexLocker locker(&m_slaveMutex);   // 20261018 ZJH 与读者互斥
        const auto it = m_mapSlaveLines.constFind(strLink);   // 20261018 ZJH 上一份
        if (it != m_mapSlaveLines.constEnd() && it.value() == line) return;   // 20261018 ZJH 没变：不推
        m_mapSlaveLines.insert(strLink, line);   // 20261018 ZJH 记下
    }
    if (m_fnSlaveLine) m_fnSlaveLine(strLink, line);   // 20261018 ZJH 出了锁再推（回调会一路跑到界面那条桥上）
}

// 20261018 ZJH Q13f-T4（设计 R7）：远程工位的触发闸——从机报了产线没在跑就不发（不知道 = 照发）
bool LinkAssembler::remoteMayTrigger(const QString& strLink, QString* pErr) const {
    SlaveLine sl;   // 20261018 ZJH 这台从机的状态
    {
        QMutexLocker locker(&m_slaveMutex);   // 20261018 ZJH 件号源线程上读
        sl = m_mapSlaveLines.value(strLink);  // 20261019 ZJH 拷一份（没有 = 不知道）
    }
    if (!sl.bKnown) return true;                              // 20261018 ZJH 不知道（老版本从机、刚上线还没心跳）：照发
    // 20261019 ZJH Q13f 评审 A-M3 / B-M1：只认连续运行——原来认运行位（连续或单次），从机单次运行时工位门关着，发过去被拒、主机却计成功
    if (slaveRunsContinuous(sl.nCode)) return true;
    // 20261018 ZJH 不发：点名从机与它此刻的状态（单次运行与连续运行的运行位是同一个词，这里另说）
    const bool bSingle = sl.nCode == vision::lineStateCode(vision::LineState::SingleExecution, false);   // 20261019 ZJH 单次运行中
    const QString strWord = bSingle ? vision::lineStateText(vision::LineState::SingleExecution) : vision::lineBitsWord(sl.nBits);   // 20261019 ZJH 此刻的状态词
    if (pErr) *pErr = QCoreApplication::translate("quartz::app::LinkAssembler", "从机「%1」的产线没有在连续运行（%2）").arg(strLink, strWord);  // 20261019 ZJH 点名从机与状态
    return false;  // 20261019 ZJH 不发
}

// 20261018 ZJH Q13f-T4：往这条链路发一条 Control（入出站队列；链路线程代发）
bool LinkAssembler::sendControl(LinkSlot* pSlot, const QString& strAction, QString* pErr) {
    link::ControlMsg m;           // 20261018 ZJH 控制消息
    m.strAction = strAction;      // 20261018 ZJH 动作名（"Start" / "Stop"）
    return pSlot->pWorker && pSlot->pWorker->send(link::LinkMsgType::Control, m.toPayload(), pErr);  // 20261019 ZJH 入队成败（队列满 / 链路没起回假）
}

// 20261018 ZJH Q13f-T4（设计 R6）：给在线的从机发 Control、等送出（见头文件）
int LinkAssembler::sendControlToSlaves(const QString& strAction, int nMaxWaitMs) {
    if (m_cfg.role != link::LinkRole::Master) return 0;   // 20261018 ZJH 只有主机有从机
    const bool bStop = strAction == QStringLiteral("Stop");   // 20261019 ZJH 是不是停
    // 20261019 ZJH Q13f 评审 A-C1 / B-C2：发 Stop = 要离开运行——先关对账：优雅停止等动作的那几秒 tick 照跑，从机停下报就绪就又会被发 Start
    if (bStop) m_bReconcile = false;
    const qint64 nNowUs = foundation::nowUs();   // 20261019 ZJH Q13f 评审 B-M9：判「刚发过 Start」（与 tick 同一个时钟）
    std::vector<LinkSlot*> vecSent;               // 20261019 ZJH Q13f 评审 A-M8：发给了哪几条（第二轮只等它们，不再重判在线）
    std::vector<quint64> vecDropBefore;           // 20261029 ZJH 审核 A3-6：与 vecSent 一一对应——入队前那条链路从待发队列里丢掉过几条
    for (auto& pSlot : m_vecLinks) {   // 20261018 ZJH 先全部入队（各链路线程并行送）
        if (!pSlot->pWorker || pSlot->pWorker->state() != link::SessionState::Online) continue;   // 20261018 ZJH 离线的不发（不补）
        if (bStop && slaveKnownIdle(pSlot->strName, nNowUs)) continue;   // 20261019 ZJH Q13f 评审 B-M9：已知停着、近来没发过 Start：不发
        const quint64 nDrop0 = pSlot->pWorker->stats().nOutboxDropped;   // 20261029 ZJH 审核 A3-6：入队之前取一次（之后变了 = 队里有一条没发出去）
        QString strErr;   // 20261018 ZJH 发不出去的原因
        if (sendControl(pSlot.get(), strAction, &strErr)) {   // 20261018 ZJH 入队了
            vecSent.push_back(pSlot.get());    // 20261029 ZJH 第二轮要等它
            vecDropBefore.push_back(nDrop0);   // 20261029 ZJH 审核 A3-6：记下入队前的丢弃数
        } else {   // 20261029 ZJH 入不了队（队列满 / 链路没起）：记一句
            QZ_LOGW("LinkAssembler", QStringLiteral("给从机 %1 发 %2 没发出去：%3").arg(pSlot->strName, strAction, strErr));   // i18n: skip（日志）
        }
    }
    if (vecSent.empty()) return 0;   // 20261018 ZJH 一台都没发：不用等
    QElapsedTimer t;            // 20261018 ZJH 共用一个截止
    t.start();  // 20261019 ZJH 从现在算
    int nAcked = 0;             // 20261019 ZJH 应答了几台
    // 20261018 ZJH 再等各链路：出站队列送完、从机的应答追上最后发出去的那一帧（应答按序回，追上就说明 Stop 已经被收下）——
    // 只等到出站队列空还不够：停链路用 abort，对端还没读走的数据会被 RST 冲掉
    for (size_t i = 0; i < vecSent.size(); ++i) {   // 20261019 ZJH Q13f 评审 A-M8：只等第一轮发给了的
        LinkSlot* pSlot = vecSent[i];                  // 20261029 ZJH 审核 A3-6：按下标取（要对上入队前的丢弃数）
        const int nLeft = qMax(0, nMaxWaitMs - static_cast<int>(t.elapsed()));   // 20261018 ZJH 还剩多少
        bool bDone = pSlot->pWorker->waitOutboxEmpty(nLeft);   // 20261018 ZJH 先等送出（Q13f 评审 A-I1：发完、序号记好才出队）
        // 20261029 ZJH 审核 A3-6：队列空了不等于发出去了——其间有一条被链路线程丢掉（链路掉线），那可能就是这一条控制：lastQueuedSeq 不为它动，
        // 再拿应答序号比会把没发出去的算成「收下了」。丢过就不算（宁可少算：被丢的也可能是排在它前面的别的命令）
        if (bDone && pSlot->pWorker->stats().nOutboxDropped != vecDropBefore[i]) {
            bDone = false;   // 20261029 ZJH 不算送到
            QZ_LOGW("LinkAssembler", QStringLiteral("给从机 %1 的 %2 可能没发出去：链路掉线，待发队列里有命令被丢掉").arg(pSlot->strName, strAction));   // i18n: skip（日志）
        }
        const quint32 nSeq = pSlot->pWorker->lastQueuedSeq();   // 20261018 ZJH 最后发出去的那一帧（Stop 或排在它后面的命令）
        while (bDone && pSlot->nLastAckSeq.load() < nSeq) {      // 20261018 ZJH 再等应答追上
            if (t.elapsed() >= nMaxWaitMs) {                     // 20261018 ZJH 到时限了
                bDone = false;  // 20261019 ZJH 没等到
                break;  // 20261019 ZJH 不再等
            }
            QThread::msleep(2);                                  // 20261018 ZJH 睡一片再看
        }
        if (bDone) ++nAcked;   // 20261019 ZJH 送到了
        // 20261018 ZJH 没等到：记一句（之后停链路时它可能丢；从机按自治照跑，下次主机起线对账再管）
        else QZ_LOGW("LinkAssembler", QStringLiteral("给从机 %1 的 %2 在 %3 ms 内没等到应答").arg(pSlot->strName, strAction).arg(nMaxWaitMs));   // i18n: skip（日志）
    }
    QZ_LOGI("LinkAssembler", QStringLiteral("给 %1 台从机发了 %2，%3 台应答").arg(static_cast<int>(vecSent.size())).arg(strAction).arg(nAcked));   // i18n: skip（日志）
    return nAcked;   // 20261019 ZJH 应答了几台
}

// 20261019 ZJH Q13f 评审 B-M9：这台从机已知停着、最近没发过 Start（见头文件）
bool LinkAssembler::slaveKnownIdle(const QString& strLink, qint64 nNowUs) const {
    SlaveLine sl;   // 20261019 ZJH 这台从机的状态（锁护拷一份）
    {
        QMutexLocker locker(&m_slaveMutex);  // 20261019 ZJH 与链路线程的写互斥
        sl = m_mapSlaveLines.value(strLink);  // 20261019 ZJH 拷一份（没有 = 不知道）
    }
    if (!sl.bKnown) return false;   // 20261019 ZJH 不知道：照发
    if (sl.nBits & (vision::linebits::kRunning | vision::linebits::kBusy)) return false;   // 20261019 ZJH 在跑 / 忙（可能正在起）：照发
    const auto it = m_mapLastStartUs.constFind(strLink);   // 20261019 ZJH 上次对账发 Start
    // 20261019 ZJH 刚发过 Start、心跳还没跟上（从机可能马上就起）：照发
    if (it != m_mapLastStartUs.constEnd() && nNowUs - it.value() < static_cast<qint64>(m_nStartRetryMs) * 1000) return false;
    return true;   // 20261019 ZJH 停着：不用发
}

QHash<QString, link::SessionState> LinkAssembler::linkStates() const {
    QHash<QString, link::SessionState> map;
    for (const auto& pSlot : m_vecLinks)
        map.insert(pSlot->strName, pSlot->pWorker ? pSlot->pWorker->state() : link::SessionState::Offline);
    return map;
}

}
