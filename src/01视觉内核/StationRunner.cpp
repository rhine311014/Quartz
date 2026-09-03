#include "StationRunner.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "HalconEngine.h"
#include "Logger.h"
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
    if (m_bRunning.load()) { if (pErr) *pErr = QStringLiteral("already running"); return false; }
    auto pFlow = std::make_unique<FlowInstance>();
    if (!FlowEngine::instantiate(m_def.flow, m_registry, *pFlow, pErr)) return false;
    {
        QMutexLocker locker(&m_mutex);
        m_mapParamMirror.clear();
        for (const FlowNode& n : pFlow->flow.nodes) m_mapParamMirror.insert(n.strName, n.params);   // 实例化后的生效值
        m_vecPending.clear();
    }
    m_pFlow = std::move(pFlow);
    m_bStop.store(false);
    m_bWaitingFrame.store(false);
    m_pQueue->restart();
    auto pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<Worker>(this, m_def.strName), 500);   // 20260903 ZJH 循环每 ≤50 ms 喂一次，500 ms 周期够宽
    if (!pHost->start()) { if (pErr) *pErr = QStringLiteral("worker start failed"); return false; }
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }
    m_bRunning.store(true);
    QZ_LOGI("StationRunner", QStringLiteral("%1 started, trigger=%2, nodes=%3").arg(m_def.strName, QLatin1String(triggerModeName(m_def.trigger))).arg(m_pFlow->order.size()));
    return true;
}

foundation::StopResult StationRunner::stop(int nTimeoutMs) {
    if (!m_bRunning.exchange(false)) return foundation::StopResult::NotRunning;
    m_bStop.store(true);                      // 20260903 ZJH 引擎在节点间看它，长算子在 stopRequested 里看它
    m_pQueue->stop();                         // 唤醒卡在 pop 里的工作线程
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }
    const foundation::StopResult result = pHost ? pHost->stop(nTimeoutMs) : foundation::StopResult::NotRunning;
    if (result == foundation::StopResult::Terminated) QZ_LOGF("StationRunner", QStringLiteral("%1 worker terminated").arg(m_def.strName));
    QZ_LOGI("StationRunner", QStringLiteral("%1 stopped").arg(m_def.strName));
    return result;
}

bool StationRunner::isRunning() const { return m_bRunning.load(); }
void StationRunner::setPublisher(RecordPublisher fn) { QMutexLocker locker(&m_mutex); m_publisher = std::move(fn); }
void StationRunner::setTriggerFn(TriggerFn fn) { QMutexLocker locker(&m_mutex); m_triggerFn = std::move(fn); }

bool StationRunner::softTrigger() {
    if (!m_bRunning.load() || m_def.trigger != TriggerMode::Software) return false;
    if (m_bWaitingFrame.load()) return false;   // 20260903 ZJH 上一次触发还没等到帧或超时，不叠加
    TriggerFn fn;
    { QMutexLocker locker(&m_mutex); fn = m_triggerFn; }
    m_nWaitDeadlineUs.store(foundation::nowUs() + static_cast<qint64>(m_def.nTriggerTimeoutMs) * 1000);
    m_bWaitingFrame.store(true);
    if (fn && !fn()) { m_bWaitingFrame.store(false); return false; }
    return true;
}

bool StationRunner::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    const FlowNode* pNode = m_def.flow.node(strNode);
    if (!pNode) { if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);
    bool bKnownKey = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnownKey = true; break; }
    if (!bKnownKey) { if (pErr) *pErr = QStringLiteral("节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    abi::ParamSet params;
    {
        QMutexLocker locker(&m_mutex);
        params = m_mapParamMirror.value(strNode, pNode->params);
    }
    params.set(strKey, value);
    // 20260903 ZJH 在调用线程同步校验回显（§2 原则 4）；校验过的整套值入队，工作线程两轮之间应用
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;
    QMutexLocker locker(&m_mutex);
    m_mapParamMirror.insert(strNode, params);
    m_vecPending.push_back({strNode, params});
    return true;
}

StationStats StationRunner::stats() const { QMutexLocker locker(&m_mutex); return m_stats; }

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
    RunRecord rec;
    rec.strStation = m_def.strName;
    rec.nRunSeq = rc.nRunSeq;
    rec.nFrameId = pFrame->nFrameId;
    rec.nPartNo = pFrame->nPartNo;
    rec.nFrameTsUs = pFrame->nTsUs;
    rec.source = pFrame->source;
    rec.bHasFrame = true;
    rec.report = FlowEngine::run(*m_pFlow, rc);
    rec.nDoneTsUs = foundation::nowUs();
    rec.queueStats = m_pQueue->stats();
    {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nRuns;
        if (rec.report.bAborted) ++m_stats.nAborted;
        else if (rec.report.bOk) ++m_stats.nOk;
        else ++m_stats.nNotOk;
        m_stats.nLastUs = rec.report.nTotalUs;
        m_stats.nAvgUs = m_stats.nAvgUs + (rec.report.nTotalUs - m_stats.nAvgUs) / static_cast<qint64>(m_stats.nRuns);   // 增量均值
    }
    publish(rec);
}

void StationRunner::publishTimeout() {
    RunRecord rec;
    rec.strStation = m_def.strName;
    rec.nRunSeq = m_nRunSeq.fetch_add(1) + 1;
    rec.bHasFrame = false;
    rec.nDoneTsUs = foundation::nowUs();
    rec.report.bOk = false;
    rec.queueStats = m_pQueue->stats();
    { QMutexLocker locker(&m_mutex); ++m_stats.nRuns; ++m_stats.nTimeouts; }
    QZ_LOGW("StationRunner", QStringLiteral("%1 soft trigger timeout after %2 ms").arg(m_def.strName).arg(m_def.nTriggerTimeoutMs));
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
