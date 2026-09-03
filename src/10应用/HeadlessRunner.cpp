#include "HeadlessRunner.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QFile>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <map>

namespace quartz::app {

using namespace quartz::foundation;
using namespace quartz::vision;

namespace {
// 20260903 ZJH 记录汇总：发布回调在工位线程上跑，只做加锁累加；每节点平均耗时用增量均值
struct Tally {
    QMutex mutex;
    quint64 nRecords = 0;
    std::map<QString, std::map<QString, std::pair<quint64, qint64>>> mapNode;   // 工位 → 节点 → (次数, 平均 us)
    std::map<QString, std::map<QString, quint64>> mapNodeNotOk;
    void add(const RunRecord& rec) {
        QMutexLocker locker(&mutex);
        ++nRecords;
        for (const NodeReport& nr : rec.report.nodes) {
            auto& [nCount, nAvg] = mapNode[rec.strStation][nr.strName];
            ++nCount;
            nAvg = nAvg + (nr.nUs - nAvg) / static_cast<qint64>(nCount);
            if (nr.status != abi::ToolStatus::Ok) ++mapNodeNotOk[rec.strStation][nr.strName];
        }
    }
};
}

int HeadlessRunner::run(const HeadlessOptions& opt, QTextStream& out) {
    Paths::setRoot(opt.strRoot);
    QString strErr;
    if (!Paths::ensureDir(Paths::logs(), &strErr)) out << "logs dir: " << strErr << "\n";
    out << "root=" << Paths::root() << "\n";

    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("headless"); };
    if (!CrashGuard::install(crashCfg, &strErr)) out << "crashguard: " << strErr << "\n";
    const QString strAbiDiff = abi::fingerprintDiff(abi::makeFingerprint("host", versionString()), abi::abiSelfFingerprint());
    if (!strAbiDiff.isEmpty()) { out << "abi fingerprint mismatch: " << strAbiDiff << "\n"; out.flush(); return 5; }

    LoggerConfig logCfg;
    logCfg.strDir = Paths::logs();
    if (!Logger::instance().start(logCfg, &strErr)) out << "logger: " << strErr << "\n";
    Watchdog::instance().start(500);
    QZ_LOGI("Headless", QStringLiteral("start target=%1 fps=%2 %3x%4 solution=%5").arg(opt.nFrames).arg(opt.dFps).arg(opt.nWidth).arg(opt.nHeight).arg(opt.strSolution));

    if (!HalconEngine::init(&strErr)) { out << "halcon init failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 2; }
    out << "halcon=" << HalconEngine::versionString() << "\n";

    ToolRegistry registry;
    PluginHost host;
    const int nLoaded = host.loadAll(Paths::pluginsTools(), registry);
    const auto records = host.records();
    out << "plugins: loaded=" << nLoaded << " skipped=" << (records.size() - nLoaded) << "\n";
    for (const PluginRecord& rec : records) {
        out << "plugin " << rec.strFile << " " << (rec.bLoaded ? "loaded" : "skipped") << " " << rec.strName << " " << rec.strVersion;
        if (!rec.strReason.isEmpty()) out << " " << rec.strReason;
        out << "\n";
    }
    out << "tools: " << registry.typeNames().join(QLatin1Char(',')) << "\n";

    // 20260903 ZJH 方案来源：--solution → recipes/default.json → 内建空方案
    Solution solution;
    if (!opt.strSolution.isEmpty()) {
        if (!solution.load(opt.strSolution, &strErr)) { out << "solution load failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 6; }
    } else if (QFile::exists(Solution::defaultPath())) {
        if (!solution.load(Solution::defaultPath(), &strErr)) { out << "solution load failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 6; }
    } else {
        solution = Solution::makeEmpty(QStringLiteral("空方案"));
    }
    out << "solution=" << solution.strName << " stations=" << solution.stations.size() << "\n";
    for (const StationDef& def : solution.stations) {
        out << "station " << def.strName << " trigger=" << triggerModeName(def.trigger) << " nodes=" << def.flow.nodes.size() << "\n";
    }
    if (solution.stations.isEmpty()) {   // 20260903 ZJH 空方案：什么都不用起，跑通即成功
        out << "records=0 target=" << opt.nFrames << "\n" << "result=ok\n";
        out.flush();
        shutdownFoundation();
        return 0;
    }

    SimCameraConfig camTemplate;
    camTemplate.nWidth = opt.nWidth; camTemplate.nHeight = opt.nHeight; camTemplate.dFps = opt.dFps;
    camTemplate.nPoolBlocks = kDefaultFrameQueueCapacity * 2 + 4;   // 20260903 ZJH 一台相机可能喂多条队列
    SolutionAssembler assembler(registry);
    Tally tally;
    if (!assembler.build(solution, camTemplate, &strErr)) { out << "assemble failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }
    assembler.setPublisher([&tally](const RunRecord& rec) { tally.add(rec); });
    if (!assembler.startAll(&strErr)) { out << "start failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }

    // 20260903 ZJH 软触发工位没有别人戳它，无头模式按帧率替它戳；其它模式等记录累计到目标
    const qint64 nDeadlineUs = nowUs() + static_cast<qint64>(opt.nFrames / opt.dFps * 1000.0 + 5000.0) * 1000;
    const int nPeriodMs = static_cast<int>(1000.0 / opt.dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / opt.dFps + 0.5);
    bool bTimeout = false;
    while (true) {
        { QMutexLocker locker(&tally.mutex); if (tally.nRecords >= static_cast<quint64>(opt.nFrames)) break; }
        if (nowUs() > nDeadlineUs) { bTimeout = true; break; }
        for (const QString& strStation : assembler.stationNames()) {
            StationRunner* pRunner = assembler.runner(strStation);
            if (pRunner && pRunner->def().trigger == TriggerMode::Software) pRunner->softTrigger();
        }
        QThread::msleep(static_cast<unsigned long>(nPeriodMs));
    }
    assembler.stopAll();

    quint64 nRecords = 0;
    { QMutexLocker locker(&tally.mutex); nRecords = tally.nRecords; }
    out << "records=" << nRecords << " target=" << opt.nFrames << "\n";
    for (const QString& strStation : assembler.stationNames()) {
        StationRunner* pRunner = assembler.runner(strStation);
        const StationStats st = pRunner->stats();
        const QueueStats qs = pRunner->queue().stats();
        out << "station " << strStation << " runs=" << st.nRuns << " ok=" << st.nOk << " notOk=" << st.nNotOk << " aborted=" << st.nAborted
            << " timeouts=" << st.nTimeouts << " avgUs=" << st.nAvgUs << " pushed=" << qs.nPushed << " popped=" << qs.nPopped
            << " dropped=" << qs.nDropped << " expired=" << qs.nExpired << " peak=" << qs.nPeak << "\n";
        QMutexLocker locker(&tally.mutex);
        for (const auto& [strNode, pairStat] : tally.mapNode[strStation]) {
            out << "node " << strStation << "/" << strNode << " avgUs=" << pairStat.second << " notOk=" << tally.mapNodeNotOk[strStation][strNode] << "\n";
        }
    }
    out << "log dropped=" << Logger::instance().droppedCount() << "\n";
    out << "result=" << (bTimeout ? "timeout" : "ok") << "\n";
    out.flush();
    QZ_LOGI("Headless", QStringLiteral("done records=%1 result=%2").arg(nRecords).arg(bTimeout ? QStringLiteral("timeout") : QStringLiteral("ok")));
    shutdownFoundation();
    return bTimeout ? 3 : 0;
}

}
