#include "HeadlessRunner.h"
#include "CameraPluginHost.h"   // 20260904 ZJH Task 6：相机插件宿主，无头模式也要能跑真机（Task 8）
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
// 20260903 ZJH Ruling 14：多个工位各自的发布回调各在自己的工位线程上跑，主线程只按 nPeriodMs 周期醒来看一眼
// nRecords 有没有到 nTarget——轮询醒来之前工位线程可能又发布了好几条，不封顶的话 records 经常比 target 多
// （复现过 9 次跑里 2 次 records=11 target=10）。修法是 Tally 自己在 nTarget 处封顶：add() 里先看是否已到
// nTarget，到了就直接返回、这条记录一次都不算——nRecords 本身、每工位每节点的 avgUs/notOk 聚合，全部只统计
// 「排在前 nTarget 条」的记录，不多不少，所以打印出来的 records=、以及每一条 node 聚合，都是恰好 nTarget 条
// 记录算出来的，不再依赖轮询醒来的时机快慢。但下面打印 station 统计行时用的 runs=/pushed=/popped= 等不是从
// 这里来的，是直接问 StationRunner::stats()/队列自己的统计——工位线程只知道"我自己又跑完一帧"，不知道"全局
// 记录数是否已经达标"，所以主线程判定达标、真正调 stopAll() 让工位停下来之前，工位还会继续跑、继续累加自己的
// runs/pushed/popped，这些数字可能比 target 大，是预期行为，不是 bug（station 输出行边上也有一句同样的话）
struct Tally {
    // 20260903 ZJH nTarget 用构造函数强制"一造出来就定好"：不给默认值再指望调用方另外赋值——那样默认值 0 会让
    // add() 从第一条记录起就直接短路返回，是比忘记设置更隐蔽的坑
    explicit Tally(quint64 nTargetIn) : nTarget(nTargetIn) {}
    QMutex         mutex;
    quint64        nRecords = 0;
    const quint64  nTarget;
    std::map<QString, std::map<QString, std::pair<quint64, qint64>>> mapNode;   // 工位 → 节点 → (次数, 平均 us)
    std::map<QString, std::map<QString, quint64>> mapNodeNotOk;
    void add(const RunRecord& rec) {
        QMutexLocker locker(&mutex);
        if (nRecords >= nTarget) return;   // 20260903 ZJH 已封顶：这条记录不计数，避免 records 超过 target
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
    // 20260905 ZJH S2-b Task 3：soak 判据要看这一趟跑下来看门狗有没有报过 Alarm。setCallback 的回调在巡检线程上
    // 跑，主线程要在结束段读它打印，两边必须是原子操作而不是普通 int（数据竞争，UB）
    std::atomic<int> nAlarms{0};
    Watchdog::instance().setCallback([&nAlarms](const QString& strName, Watchdog::State state, qint64 nSilentMs) {
        if (state == Watchdog::State::Alarm) {
            ++nAlarms;
            QZ_LOGE("Headless", QStringLiteral("看门狗 %1 报警（沉默 %2 ms）").arg(strName).arg(nSilentMs));
        }
    });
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

    // 20260904 ZJH Task 6：相机插件宿主，扫 plugins/cameras 目录、按品牌登记函数表——无头模式同样要跑真机
    // （Task 8 的验收），不能只有界面那条路径才装得上；每条 record 打一行到 out，现场跑无头脚本时不用去翻
    // 日志文件就能看出哪个品牌没装上，格式与上面工具插件那段对齐
    CameraPluginHost camHost;
    const int nCamLoaded = camHost.loadAll(Paths::pluginsCameras());
    const auto vecCamRecords = camHost.records();
    out << "cameraPlugins: loaded=" << nCamLoaded << " skipped=" << (vecCamRecords.size() - nCamLoaded) << "\n";
    for (const CameraPluginRecord& rec : vecCamRecords) {
        out << "cameraPlugin " << rec.strFile << " " << (rec.bLoaded ? "loaded" : "skipped") << " " << rec.strBrand << " " << rec.strVersion;
        if (!rec.strReason.isEmpty()) out << " " << rec.strReason;
        out << "\n";
    }

    // 20260903 ZJH 声明顺序即生命周期契约（终审 I2/I4 + 定向复审）：camHost → tally → 装配器 → 方案；逆序析构正好反过来——
    // 方案先死（它存着裸捕获装配器 this 的 paramChanged 回调，见 bindSolution），装配器随后（工位线程在这里停下，
    // 顺带析构掉它持有的插件相机对象），tally 垫底（工位线程的发布回调里要取 tally.mutex）。camHost 声明最靠前、
    // 析构最靠后（20260904 ZJH Task 6 补：插件相机析构用到的函数表指针全程有效）。两者（tally/装配器）的构造都
    // 不依赖方案，提前到这里没有代价
    Tally tally(static_cast<quint64>(opt.nFrames));   // 20260903 ZJH Ruling 14：造出来就把封顶值定死，见 Tally 定义处注释
    SolutionAssembler assembler(registry, &camHost);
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
    if (!assembler.build(solution, camTemplate, &strErr)) { out << "assemble failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }
    // 20260903 ZJH 终审 I4：无头模式没有属性表，这一跳挂上去也不会有人触发；照样调，是为了让两条路径（界面与无头）
    // 的装配步骤逐字一致——以后谁改其中一条，另一条的差异一眼可见，不会出现「只在界面里才接得上的链」
    assembler.bindSolution(solution);
    assembler.setPublisher([&tally](const RunRecord& rec) { tally.add(rec); });
    if (!assembler.startAll(&strErr)) { out << "start failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }

    // 20260903 ZJH 软触发工位没有别人戳它，无头模式按帧率替它戳；其它模式等记录累计到目标
    const qint64 nDeadlineUs = nowUs() + static_cast<qint64>(opt.nFrames / opt.dFps * 1000.0 + 5000.0) * 1000;
    const int nPeriodMs = static_cast<int>(1000.0 / opt.dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / opt.dFps + 0.5);
    bool bTimeout = false;
    while (true) {
        { QMutexLocker locker(&tally.mutex); if (tally.nRecords >= tally.nTarget) break; }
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
    out << "records=" << nRecords << " target=" << opt.nFrames << "\n";   // 20260903 ZJH Ruling 14：Tally::add() 在 nTarget 处封顶过，这行绝不会比 target 大
    for (const QString& strStation : assembler.stationNames()) {
        StationRunner* pRunner = assembler.runner(strStation);
        const StationStats st = pRunner->stats();
        const QueueStats qs = pRunner->queue().stats();
        // 20260903 ZJH Ruling 14：下面这些数字直接问 StationRunner::stats()/队列自己的统计，不经过 Tally 的封顶——
        // 主线程判定 records 达标到真正调 stopAll() 让工位停下来之间工位还在跑，runs=/pushed=/popped= 等可能比 target 大，是预期行为
        // 20260903 ZJH pass= 是判定口径（rec.bOk），ok= 是引擎口径
        out << "station " << strStation << " runs=" << st.nRuns << " ok=" << st.nOk << " pass=" << st.nPass << " notOk=" << st.nNotOk << " aborted=" << st.nAborted
            << " timeouts=" << st.nTimeouts << " avgUs=" << st.nAvgUs << " pushed=" << qs.nPushed << " popped=" << qs.nPopped
            << " dropped=" << qs.nDropped << " expired=" << qs.nExpired << " peak=" << qs.nPeak << "\n";
        QMutexLocker locker(&tally.mutex);
        for (const auto& [strNode, pairStat] : tally.mapNode[strStation]) {
            out << "node " << strStation << "/" << strNode << " avgUs=" << pairStat.second << " notOk=" << tally.mapNodeNotOk[strStation][strNode] << "\n";
        }
    }
    out << "watchdogAlarms=" << nAlarms.load() << "\n";   // 20260905 ZJH S2-b Task 3：soak 判据，见 run() 顶部 nAlarms 注释
    out << "log dropped=" << Logger::instance().droppedCount() << "\n";
    out << "result=" << (bTimeout ? "timeout" : "ok") << "\n";
    out.flush();
    QZ_LOGI("Headless", QStringLiteral("done records=%1 result=%2").arg(nRecords).arg(bTimeout ? QStringLiteral("timeout") : QStringLiteral("ok")));
    // 20260905 ZJH S2-b Task 3：与 main.cpp 同一纪律（见其退出段注释）——退出前先清回调，抢在 shutdownFoundation()
    // 内部真正 stop() 巡检线程之前，不依赖"这几行离得近"这种脆弱假设
    Watchdog::instance().setCallback(nullptr);
    shutdownFoundation();
    return bTimeout ? 3 : 0;
}

}
