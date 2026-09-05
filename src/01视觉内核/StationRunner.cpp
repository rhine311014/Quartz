#include "StationRunner.h"
#include "CheckItem.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Overlay.h"
#include "ResultTable.h"
#include <QThread>
#include <QTimer>

namespace quartz::vision {

// 20260903 ZJH 工作线程对象：onStarted 设 HALCON 线程预算并启动自驱动循环；用 singleShot(0) 链式调度而不是死循环，
// 让事件循环能处理 invoke 与 quit（spec §4.4）
class StationRunner::Worker : public foundation::WorkerBase {
public:
    Worker(StationRunner* pOwner, const QString& strName) : WorkerBase(strName), m_pOwner(pOwner) {}
    void onStarted() override {
        QString strErr;
        if (!HalconEngine::setThreadNum(m_pOwner->m_nHalconThreads, &strErr)) QZ_LOGW("StationRunner", QStringLiteral("%1 setThreadNum: %2").arg(name(), strErr));
        scheduleNext();
    }
    void onStopping() override { m_bStopping = true; }
private:
    void scheduleNext() {
        if (m_bStopping || stopRequested()) return;
        QTimer::singleShot(0, this, [this] { beat(); m_pOwner->loopOnce(); scheduleNext(); });
    }
    StationRunner* m_pOwner;
    bool           m_bStopping = false;
};

StationRunner::StationRunner(const StationDef& def, ToolRegistry& registry, int nHalconThreads)
    : m_def(def), m_registry(registry), m_nHalconThreads(nHalconThreads < 1 ? 1 : nHalconThreads)
    , m_pQueue(makeFrameQueue(def.nQueueCapacity, def.nQueueMaxAgeMs)) {}

StationRunner::~StationRunner() { stop(); }

bool StationRunner::start(QString* pErr) {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20260903 ZJH Ruling 7：start/stop 全程互斥（含 join），工作线程从不取它，不会死锁
    // 20260903 ZJH 终审建议 4：上一次 stop() 是强杀收场的，被杀线程可能正持着 m_mutex，下面任何取锁的动作都会永久
    // 挂住（连这把生命周期锁一起赔进去）。宁可在这里明确拒绝，让上层看见「需重启进程」，也不要挂死在锁上
    if (m_bPoisoned.load()) { if (pErr) *pErr = QStringLiteral("工位已被强制终止，需重启进程"); return false; }
    if (m_bRunning.load()) { if (pErr) *pErr = QStringLiteral("already running"); return false; }
    auto pFlow = std::make_unique<FlowInstance>();
    if (!FlowEngine::instantiate(m_def.flow, m_registry, *pFlow, pErr)) return false;
    // 20260903 ZJH Ruling 8：把上一轮 setParam 生效过的值集回放到这个新实例上，重启不能悄悄丢掉热更新（spec §5.6「下一轮生效」
    // 一直生效到下次改，不是到下次重启）；持久化进方案文件是 Task 5 的事，这里只保证同进程内 stop()+start() 不丢刚生效的值。
    // FlowEngine::applyParams 校验通过后会把值写回 inst.flow 节点的 params 快照（见 FlowEngine.cpp），所以下面重建镜像时
    // 会自然带上这些回放值，不需要再手工塞回镜像；首次 start 时镜像是空的，回放循环什么也不做
    QMap<QString, abi::ParamSet> mapPrevMirror;
    { QMutexLocker locker(&m_mutex); mapPrevMirror = m_mapParamMirror; }
    for (auto it = mapPrevMirror.constBegin(); it != mapPrevMirror.constEnd(); ++it) {
        QString strReplayErr;
        if (!FlowEngine::applyParams(*pFlow, it.key(), it.value(), &strReplayErr)) QZ_LOGW("StationRunner", QStringLiteral("%1 重启回放 %2 失败：%3").arg(m_def.strName, it.key(), strReplayErr));
    }
    {
        QMutexLocker locker(&m_mutex);
        m_mapParamMirror.clear();
        for (const FlowNode& n : pFlow->flow.nodes) m_mapParamMirror.insert(n.strName, n.params);   // 实例化后的生效值（已含上面回放的热更新值）
        m_vecPending.clear();
    }
    m_pFlow = std::move(pFlow);
    m_bStop.store(false);
    m_bWaitingFrame.store(false);
    // 20260903 ZJH 终审 M7：restart() 只把停止标志放回来，队列里停机前残留的在途帧仍在。这是有意保留的——
    // 换型/改配置重启工位时，停机瞬间已经采到的帧继续跑完比丢掉更符合现场直觉，超龄的由队列的 maxAgeMs
    // （默认 500 ms）自动清掉兜底。S1 若需要「重启即清空」的语义，再给 FrameQueue 加 clear() 并在这里调
    m_pQueue->restart();
    // 20260903 ZJH 终审 I5：心跳周期取工位配的 heartbeatMs，不再写死。原注释「循环每 ≤50 ms 喂一次」只在没帧可跑时
    // 成立——有帧时 beat() 之间隔的是一整轮流程（取帧 + 跑完 FlowEngine + 发布），也就是**喂狗间隔等于一轮流程的
    // 耗时**。周期定得比现场节拍短，看门狗就会每轮 Warn、十轮升 Alarm，工位一直红着，真报警反而没人信了
    auto pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<Worker>(this, m_def.strName), m_def.nHeartbeatMs);
    if (!pHost->start()) {
        // 20260903 ZJH 终审 M4：失败路径必须回滚到「从未 start 过」。上面 restart() 已经把队列放开、m_pFlow 也换了新的，
        // 而 m_bRunning 还是 false，stop() 会走 NotRunning 直接返回，队列从此再没人 stop——相机若已在推帧就一直堆到丢弃
        m_pQueue->stop();
        m_pFlow.reset();
        if (pErr) *pErr = QStringLiteral("worker start failed");
        return false;
    }
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }
    m_bRunning.store(true);
    QZ_LOGI("StationRunner", QStringLiteral("%1 started, trigger=%2, nodes=%3").arg(m_def.strName, QLatin1String(triggerModeName(m_def.trigger))).arg(m_pFlow->order.size()));
    return true;
}

foundation::StopResult StationRunner::stop(int nTimeoutMs) {
    QMutexLocker lifecycle(&m_lifecycleMutex);   // 20260903 ZJH Ruling 7：与 start() 共享同一把生命周期锁；绝不能在工作线程（发布回调内）调用本函数，否则工作线程会等自己 join 自己
    if (!m_bRunning.exchange(false)) return foundation::StopResult::NotRunning;
    m_bStop.store(true);                      // 20260903 ZJH 引擎在节点间看它，长算子在 stopRequested 里看它
    m_pQueue->stop();                         // 唤醒卡在 pop 里的工作线程
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }
    const foundation::StopResult result = pHost ? pHost->stop(nTimeoutMs) : foundation::StopResult::NotRunning;
    if (result == foundation::StopResult::Terminated) {
        // 20260903 ZJH 终审建议 4：被 TerminateThread 杀掉的线程可能正持着 m_mutex（runOne 的统计段、publish 的
        // 取回调段都在锁内），那把锁再也不会被释放。置毒标志让后续 start/setParam/softTrigger 直接报错、stats() 走
        // 不取锁的零值分支，把「永久死锁」换成「一条能查的错误」。恢复只有一条路：重启进程
        m_bPoisoned.store(true);
        QZ_LOGF("StationRunner", QStringLiteral("%1 worker terminated，工位已中毒，需重启进程").arg(m_def.strName));
    }
    QZ_LOGI("StationRunner", QStringLiteral("%1 stopped").arg(m_def.strName));
    return result;
}

bool StationRunner::isRunning() const { return m_bRunning.load(); }
// 20260903 ZJH 定向复审：这两个也要过中毒闸。被强杀的线程可能正持着 m_mutex，而 SolutionAssembler::setPublisher
// 会挨个工位调过来——一个中毒工位就能把整条装配层的换回调挂死。中毒后静默返回：反正这个工位再也不会跑了
void StationRunner::setPublisher(RecordPublisher fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_publisher = std::move(fn); }
void StationRunner::setTriggerFn(TriggerFn fn) { if (m_bPoisoned.load()) return; QMutexLocker locker(&m_mutex); m_triggerFn = std::move(fn); }

bool StationRunner::softTrigger() {
    // 20260903 ZJH 终审建议 4：中毒的工位不再接受触发（下面要取 m_mutex 拿触发函数，可能永远拿不到）
    if (m_bPoisoned.load() || !m_bRunning.load() || m_def.trigger != TriggerMode::Software) return false;
    TriggerFn fn;
    { QMutexLocker locker(&m_mutex); fn = m_triggerFn; }
    // 20260903 ZJH 截止时间必须先于抢位写入（Ruling 7）：工作线程（loopOnce）只有看到 waiting=true 才会去读这个截止时间，
    // 先写后抢就不会出现「抢到位但读到的还是上一轮的旧截止时间」而误发假超时；抢位失败的一方白写了几微秒的截止时间，无害
    m_nWaitDeadlineUs.store(foundation::nowUs() + static_cast<qint64>(m_def.nTriggerTimeoutMs) * 1000);
    bool bExpected = false;
    if (!m_bWaitingFrame.compare_exchange_strong(bExpected, true)) return false;   // 20260903 ZJH 原子抢占等帧位：并发调用只有一个赢家，不会双发触发
    if (fn && !fn()) { m_bWaitingFrame.store(false); return false; }
    return true;
}

bool StationRunner::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    // 20260903 ZJH 终审建议 4：中毒的工位下面取不到 m_mutex，直接说清楚，别挂死在锁上
    if (m_bPoisoned.load()) { if (pErr) *pErr = QStringLiteral("工位已被强制终止，需重启进程"); return false; }
    const FlowNode* pNode = m_def.flow.node(strNode);   // 20260903 ZJH m_def 是构造后只读的副本，不需要锁
    if (!pNode) { if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);   // 20260903 ZJH 注册表自带锁与缓存，锁外查
    bool bKnownKey = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnownKey = true; break; }
    if (!bKnownKey) { if (pErr) *pErr = QStringLiteral("节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    // 20260903 ZJH 终审 I3：读镜像—改一个键—校验—写回镜像并入队，整段必须在同一把锁里。分成两段（锁外改与校验）时，
    // 两个线程各改同一节点的一个键，都读到同一份旧镜像、各自写回**整套**值集，后写者会把先写者的键覆盖回旧值——
    // 丢的是配置，现场表现为「我明明改了，跑起来还是老值」，比崩溃难查。ParamSet::validate 是纯计算：不回调、不阻塞、
    // 不取别的锁，放锁内跑没有死锁风险，代价只是几微秒。校验失败时 validate 保证 params 不动，镜像也没写，事务语义完整
    QMutexLocker locker(&m_mutex);
    abi::ParamSet params = m_mapParamMirror.value(strNode, pNode->params);
    params.set(strKey, value);
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 在调用线程同步校验回显（§2 原则 4）
    m_mapParamMirror.insert(strNode, params);
    m_vecPending.push_back({strNode, params});   // 校验过的整套值入队，工作线程两轮之间应用
    return true;
}

StationStats StationRunner::stats() const {
    // 20260903 ZJH 终审建议 4：中毒后**不取锁**——被强杀的工作线程可能正持着 m_mutex，这里一取就是永久挂起，
    // 而 stats() 的调用方是界面刷新与无头统计行，挂住主线程比读到一行零值糟糕得多
    if (m_bPoisoned.load()) return StationStats{};
    QMutexLocker locker(&m_mutex);
    return m_stats;
}

void StationRunner::applyPendingParams() {
    QVector<QPair<QString, abi::ParamSet>> vecPending;
    { QMutexLocker locker(&m_mutex); vecPending.swap(m_vecPending); }
    for (const auto& [strNode, params] : vecPending) {
        QString strErr;
        if (!FlowEngine::applyParams(*m_pFlow, strNode, params, &strErr)) QZ_LOGE("StationRunner", QStringLiteral("%1 applyParams %2: %3").arg(m_def.strName, strNode, strErr));
    }
}

void StationRunner::loopOnce() {
    applyPendingParams();
    const bool bSoftware = m_def.trigger == TriggerMode::Software;
    if (bSoftware && !m_bWaitingFrame.load()) { QThread::msleep(5); return; }   // 20260903 ZJH 没触发就不取帧；小睡让出 CPU
    abi::FramePtr pFrame;
    if (m_pQueue->pop(pFrame, 50)) {
        m_bWaitingFrame.store(false);
        runOne(pFrame);
        return;
    }
    if (bSoftware && foundation::nowUs() > m_nWaitDeadlineUs.load()) {
        m_bWaitingFrame.store(false);
        publishTimeout();
    }
}

void StationRunner::runOne(const abi::FramePtr& pFrame) {
    abi::ResultTable table;
    abi::RunContext rc;
    rc.frame = pFrame;
    rc.pTable = &table;
    rc.pStop = &m_bStop;
    rc.strStation = m_def.strName;
    rc.nRunSeq = m_nRunSeq.fetch_add(1) + 1;
    // 20260903 ZJH S1：节拍预算进截止时间（S0-b3 终审 M2 的生产写入方）。0 = 不限，引擎与算子都按 nDeadlineUs > 0 判断
    rc.nDeadlineUs = m_def.nBudgetMs > 0 ? foundation::nowUs() + static_cast<qint64>(m_def.nBudgetMs) * 1000 : 0;
    RunRecord rec;
    rec.strStation = m_def.strName;
    rec.nRunSeq = rc.nRunSeq;
    rec.nFrameId = pFrame->nFrameId;
    rec.nPartNo = pFrame->nPartNo;
    rec.nFrameTsUs = pFrame->nTsUs;
    rec.source = pFrame->source;
    rec.bHasFrame = true;
    rec.report = FlowEngine::run(*m_pFlow, rc);
    // 20260903 ZJH S1 显示包（设计 §5.2）：按拓扑序（report.nodes 的顺序）收各节点的 ok/items/overlay，节点状态与耗时来自报告。
    // 节点没写 ok（S0 的算子）就按「状态 Ok 即通过」。工位结果的三道闸门见下面 pPack->bOk 处的注释（终审 I1）。不碰 HALCON、不抛
    {
        auto pPack = std::make_shared<DisplayPack>();
        bool bAll = true;
        bool bHasJudge = false, bJudgeOk = false;
        for (const NodeReport& nr : rec.report.nodes) {
            const QString strOkKey = abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOk));
            bool bNodeOk = nr.status == abi::ToolStatus::Ok;
            if (table.hasScalar(strOkKey)) { const QVariantList lst = table.scalar(strOkKey); bNodeOk = bNodeOk && !lst.isEmpty() && lst.first().toBool(); }
            // 20260904 ZJH 终审 I3：bNodeOk 提到 push 之前算，随 NodeBrief 一起存给界面（RailBar 要靠它区分「NG」与「合格」）
            pPack->nodes.push_back({nr.strName, nr.status, nr.nUs, bNodeOk});
            for (abi::CheckItem it : abi::checkItemsFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldItems))))) { it.strNode = nr.strName; pPack->items.push_back(it); }
            for (abi::OverlayItem ov : abi::overlaysFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOverlay))))) { ov.strNode = nr.strName; pPack->overlays.push_back(ov); }
            const auto itTool = m_pFlow->tools.find(nr.strName);
            if (itTool != m_pFlow->tools.end() && itTool->second && itTool->second->typeName() == QStringLiteral("Judge")) { bHasJudge = true; bJudgeOk = bNodeOk; }
            bAll = bAll && bNodeOk;
        }
        // 20260904 ZJH 终审 I1：三道闸门缺一不可，尤其 bAll 不能像原来那样在有判定节点时被整个丢掉。
        // ① !bAborted：本轮被停止，结论无效；
        // ② bAll：**故障维度**——任何节点 status 非 Ok（引擎超时未跑、算子抛异常被转 Failed）都不许判合格。
        //    判定算子扫的是结果表里的 `节点.ok` 键，而「还没跑到算子第一条语句就挂了」的节点根本没写过这个键，
        //    判定看不见它；判定又只在自己那一刻扫表，排在它后面的节点即使写了 ok=false 它也扫不到。
        //    只看判定 = 一个真故障可以被报成「合格」，踩的正是本项目的红线（spec §2 原则 3）；
        // ③ 判定节点的 ok：**判据维度**，跨节点的业务判据只有这一份（S1 决策 2）。
        // 两个维度正交，AND 起来只会更严，不会互相顶掉。多判定节点也不必单独处理：每个 Judge 都会写自己的
        // `节点.ok`，②的 bAll 已经把它们全部 AND 进来了，bJudgeOk 只是「最后一个」也不会漏判
        pPack->bOk = !rec.report.bAborted && bAll && (bHasJudge ? bJudgeOk : true);
        rec.bOk = pPack->bOk;
        rec.pFrame = pFrame;
        rec.pDisplay = std::move(pPack);
    }
    rec.nDoneTsUs = foundation::nowUs();
    rec.queueStats = m_pQueue->stats();
    {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nRuns;
        if (rec.report.bAborted) ++m_stats.nAborted;
        else if (rec.report.bOk) ++m_stats.nOk;
        else ++m_stats.nNotOk;
        if (rec.bOk) ++m_stats.nPass;
        m_stats.nLastUs = rec.report.nTotalUs;
        m_stats.nAvgUs = m_stats.nAvgUs + (rec.report.nTotalUs - m_stats.nAvgUs) / static_cast<qint64>(m_stats.nRuns);   // 增量均值
    }
    // 20260905 ZJH S2-b Task 3：这一轮真出帧了——如果之前有过软触发超时（m_timeoutThrottle 记着"坏"），在这里
    // 报一次「恢复」，日志里就看得出超时不是一直卡着、什么时候好的。noteOk 的语义是"之前没坏过就什么也不做、
    // 返回 false"（见 LogThrottle.h），所以连续/硬触发工位（这个键从来不会被 shouldLog 标记为坏）、以及一直
    // 正常出帧的软触发工位，每帧调这一下都是一次廉价的哈希查找加返回 false，不会刷屏
    int nRecoverSuppressed = 0;
    if (m_timeoutThrottle.noteOk(QStringLiteral("timeout:") + m_def.strName, &nRecoverSuppressed)) {
        QZ_LOGI("Station", QStringLiteral("工位 %1 软触发超时已恢复（期间抑制 %2 条）").arg(m_def.strName).arg(nRecoverSuppressed));
    }
    publish(rec);
}

void StationRunner::publishTimeout() {
    RunRecord rec;
    rec.strStation = m_def.strName;
    rec.nRunSeq = m_nRunSeq.fetch_add(1) + 1;
    rec.bHasFrame = false;
    rec.nDoneTsUs = foundation::nowUs();
    // 20260903 ZJH 终审 M1：超时记录的触发源要如实写这个工位是怎么被触发的（Ruling 15 刚立的规矩），不能留默认的
    // Continuous——超时只可能发生在软触发工位上，标成连续触发会让界面/日志里的这条记录指向错误的排查方向。
    // nFrameTsUs 保持 0：这一轮根本没有帧，没有采集时刻可写，读的人靠 bHasFrame=false 分辨
    rec.source = triggerSourceOf(m_def.trigger);
    rec.report.bOk = false;
    rec.queueStats = m_pQueue->stats();
    // 20260903 ZJH 终审 M1：超时**不计入 nRuns**，只计 nTimeouts。nRuns 是「真正跑过流程的轮次」，nAvgUs 是这些轮次
    // 的增量均值（见 runOne）；超时那轮没跑流程、没有耗时可算，计进 nRuns 却不更新 nAvgUs，就会让均值的分母被污染，
    // 超时越多均值被拉得越低。两个数各管各的：nRuns/nAvgUs 说「跑起来有多快」，nTimeouts 说「有多少次压根没跑成」
    quint64 nTimeoutsNow = 0;   // 20260905 ZJH 锁内自增顺带取走当前累计值，日志文案里要报「累计第几次」
    { QMutexLocker locker(&m_mutex); nTimeoutsNow = ++m_stats.nTimeouts; }
    // 20260905 ZJH S2-b Task 3：软触发工位一旦长期掉线/取不到帧，每一轮 loopOnce() 都会走到这里——不节流的话，
    // 一个卡住的工位能在几分钟内刷出成百上千条一模一样的 Warn，把 Logger 队列挤爆（droppedCount 涨，
    // 真正有用的日志反而被顶掉）。键="timeout:"+工位名（同一工位的连续超时算一种状态，与另一工位互不影响），
    // 状态码固定传 1（这个类只有"超时"这一种坏状态，用什么数字不重要，同一处 shouldLog/noteOk 只要前后一致），
    // 窗口 1 s：与 CameraSupervisor::m_logThrottle 的节流思路一致，见其成员注释。nowUs 直接复用上面已经取过的
    // rec.nDoneTsUs，不必再问一次时钟——两者本来就该是同一个"现在"
    int nSuppressed = 0;
    if (m_timeoutThrottle.shouldLog(QStringLiteral("timeout:") + m_def.strName, 1, rec.nDoneTsUs, &nSuppressed)) {
        QZ_LOGW("Station", QStringLiteral("工位 %1 软触发超时（timeoutMs=%2，累计 %3 次，期间抑制 %4 条）")
                    .arg(m_def.strName).arg(m_def.nTriggerTimeoutMs).arg(nTimeoutsNow).arg(nSuppressed));
    }
    publish(rec);
}

void StationRunner::publish(const RunRecord& rec) {
    RecordPublisher fn;
    { QMutexLocker locker(&m_mutex); fn = m_publisher; }
    if (!fn) return;
    try { fn(rec); }
    catch (const std::exception& e) { QZ_LOGE("StationRunner", QStringLiteral("publisher threw: %1").arg(QString::fromUtf8(e.what()))); }
    catch (...) { QZ_LOGE("StationRunner", QStringLiteral("publisher threw")); }
}

}
