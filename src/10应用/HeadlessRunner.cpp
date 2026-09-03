#include "HeadlessRunner.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "FrameBuilder.h"
#include "FrameQueue.h"
#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "ToolPluginAbi.h"   // 20260903 ZJH abiSelfFingerprint：启动时校验 abi DLL 自身（终审 I5）
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <atomic>
#include <thread>

namespace quartz::app {

using namespace quartz::foundation;
using namespace quartz::vision;

int HeadlessRunner::run(const HeadlessOptions& opt, QTextStream& out) {
    Paths::setRoot(opt.strRoot);
    QString strErr;
    Paths::ensureDir(Paths::logs(), &strErr);
    out << "root=" << Paths::root() << "\n";

    // 20260903 ZJH 崩溃守卫最先装：后面任何一步崩了都要有 dump；contextProvider 给遗言写「无头模式」
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("headless"); };
    if (!CrashGuard::install(crashCfg, &strErr)) out << "crashguard: " << strErr << "\n";

    // 20260903 ZJH 紧挨着崩溃守卫之后校验 abi 自身的指纹（终审 I5）：只校验插件是不够的，
    // quartz_abi.dll 被换成旧版或 Release 版时导出符号照样解析得到，结构布局却已经变了，静默 UB。
    // makeFingerprint 在本编译单元展开 = exe 的宏值，abiSelfFingerprint 编在 DLL 里 = 那个文件的宏值
    const QString strAbiDiff = abi::fingerprintDiff(abi::makeFingerprint("host", versionString()), abi::abiSelfFingerprint());
    if (!strAbiDiff.isEmpty()) {
        out << "abi fingerprint mismatch: " << strAbiDiff << "\n";
        out.flush();
        return 5;   // 20260903 ZJH 日志与看门狗都还没起，没有需要有序停机的东西
    }

    LoggerConfig logCfg;                     // 20260903 ZJH 字段名以 Logger.h 为准：目录、基名、上限
    logCfg.strDir = Paths::logs();
    if (!Logger::instance().start(logCfg, &strErr)) out << "logger: " << strErr << "\n";
    Watchdog::instance().start(500);
    QZ_LOGI("Headless", QStringLiteral("start frames=%1 fps=%2 %3x%4").arg(opt.nFrames).arg(opt.dFps).arg(opt.nWidth).arg(opt.nHeight));

    if (!HalconEngine::init(&strErr)) {
        out << "halcon init failed: " << strErr << "\n";
        out.flush();
        shutdownFoundation();
        return 2;
    }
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

    SimCameraConfig camCfg;
    camCfg.strName = QStringLiteral("Sim1");
    camCfg.nWidth = opt.nWidth; camCfg.nHeight = opt.nHeight; camCfg.dFps = opt.dFps;
    camCfg.nPoolBlocks = kDefaultFrameQueueCapacity + 4;   // 20260903 ZJH 队列容量 + 在途 + 余量（spec §4.3 的估法）
    SimCamera cam(camCfg);
    std::unique_ptr<FrameQueue> pQueue = makeFrameQueue();
    if (!cam.open(camCfg.strName, &strErr)) { out << "camera open failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4; }
    std::atomic<quint64> nBuildFailed{0};
    if (!cam.startGrab([&](const RawFrame& raw) {
            QString strBuildErr;
            abi::FramePtr p = buildFrame(raw, cam.pool(), camCfg.strName, abi::TriggerSource::Continuous, &strBuildErr);
            if (!p) { ++nBuildFailed; return; }
            pQueue->push(std::move(p));                    // 20260903 ZJH 满了丢最旧，丢弃计入队列统计，采集绝不被处理拖住
        }, &strErr)) {
        out << "camera start failed: " << strErr << "\n"; out.flush(); shutdownFoundation(); return 4;
    }

    // 20260903 ZJH 消费桩：S0-b3 之前没有工位线程，用一条普通线程模拟「取帧 → 处理」，并喂看门狗
    std::atomic<int> nConsumed{0};
    std::atomic<bool> bTimeout{false};
    const qint64 nDeadlineUs = nowUs() + static_cast<qint64>(opt.nFrames / opt.dFps * 1000.0 + 5000.0) * 1000;
    Watchdog::instance().registerWorker(QStringLiteral("station-stub"), 500);
    std::thread consumer([&] {
        CrashGuard::installForCurrentThread();   // 20260903 ZJH 应用自己起的线程要自己装每线程处理器（spec §4.5）
        while (nConsumed.load() < opt.nFrames) {
            abi::FramePtr p;
            if (pQueue->pop(p, 200)) { ++nConsumed; }
            Watchdog::instance().beat(QStringLiteral("station-stub"));
            if (nowUs() > nDeadlineUs) { bTimeout.store(true); break; }
        }
    });
    consumer.join();
    cam.stopGrab();
    Watchdog::instance().unregisterWorker(QStringLiteral("station-stub"));

    const QueueStats st = pQueue->stats();
    const BlockPoolStats pst = cam.poolStats();
    out << "frames=" << nConsumed.load() << " pushed=" << st.nPushed << " popped=" << st.nPopped << " dropped=" << st.nDropped
        << " expired=" << st.nExpired << " peak=" << st.nPeak << " buildFailed=" << nBuildFailed.load() << "\n";
    out << "pool total=" << pst.nTotal << " free=" << pst.nFree << " peakUsed=" << pst.nPeakUsed << " failed=" << pst.nFailed << "\n";
    out << "log dropped=" << Logger::instance().droppedCount() << "\n";
    out << "result=" << (bTimeout.load() ? "timeout" : "ok") << "\n";
    out.flush();
    QZ_LOGI("Headless", QStringLiteral("done frames=%1 result=%2").arg(nConsumed.load()).arg(bTimeout.load() ? QStringLiteral("timeout") : QStringLiteral("ok")));
    pQueue->stop();
    pQueue.reset();          // 20260903 ZJH 先放帧再让相机析构：帧的块归的是相机的池
    shutdownFoundation();
    return bTimeout.load() ? 3 : 0;
}

}
