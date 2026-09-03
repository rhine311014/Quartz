// 20260903 ZJH 入口（10应用 README）：崩溃守卫先装，再校验 abi 指纹，再起日志，再读配置。无头与界面用不同的
// application 类，所以造对象之前先扫一眼 argv 决定造哪个；界面路径在 Task 7 填 MainWindow
#include "CommandLine.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "HeadlessRunner.h"
#include "Logger.h"
#include "MainWindow.h"
#include "Paths.h"
#include "PluginHost.h"
#include "SignalBridge.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "ToolPluginAbi.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QMessageBox>
#include <QTextStream>
#include <cstdio>
#include <cstring>

namespace {

// 20260903 ZJH 装着的 quartz_abi.dll 与本 exe 是不是同一套编译环境（终审 I5）。空串 = 合格。
// 指纹只校验插件是不够的：abi 自己被换成旧版或 Release 版时导出符号照样解析得到，结构布局却已经变了，
// 谁都不报错，直接静默 UB。makeFingerprint 是 inline，在本编译单元展开拿到的是 exe 的宏值；
// abiSelfFingerprint 编在 DLL 里，拿到的是那个 .dll 文件的宏值——两边一比就现形
QString abiFingerprintDiff() {
    return quartz::abi::fingerprintDiff(quartz::abi::makeFingerprint("host", quartz::foundation::versionString()),
                                        quartz::abi::abiSelfFingerprint());
}

}

int main(int argc, char* argv[]) {
    // 20260903 ZJH 只为「造 QCoreApplication 还是 QApplication」这一个决定而扫 argv：这一步必须发生在
    // application 对象存在之前，所以还用不上 QCoreApplication::arguments()。真正的解析在下面用 arguments() 做（终审 M9），
    // 那份才认 Qt 的原生宽字符命令行，中文路径的 --root 不会被本机 ANSI 代码页毁掉
    bool bHeadless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) { bHeadless = true; break; }
    }
    if (bHeadless) {
        QCoreApplication app(argc, argv);
        QTextStream out(stdout);
        const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());
        if (!opt.bValid) { out << "usage error: " << opt.strError << "\n"; out.flush(); return 1; }
        return quartz::app::HeadlessRunner::run({opt.nFrames, opt.dFps, opt.nWidth, opt.nHeight, opt.strRoot, opt.strSolution}, out);
    }
    QApplication app(argc, argv);
    const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(QCoreApplication::arguments());
    if (!opt.bValid) { QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("参数错误：%1").arg(opt.strError)); return 1; }
    using namespace quartz::foundation;
    Paths::setRoot(opt.strRoot);
    QString strErr;
    Paths::ensureDir(Paths::logs(), &strErr);
    // 20260903 ZJH 与无头模式同一顺序：崩溃守卫 → abi 指纹 → 日志 → 看门狗 → HALCON 自检 → 插件
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("gui, empty solution"); };
    CrashGuard::install(crashCfg, &strErr);
    // 20260903 ZJH 紧挨着崩溃守卫之后（终审 I5）：守卫先装好，这一步万一自己崩了也留得下 dump；
    // 而它必须排在日志与 HALCON 之前——abi 都对不上时，后面每一次跨边界调用都是在赌运气
    const QString strAbiDiff = abiFingerprintDiff();
    if (!strAbiDiff.isEmpty()) {
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("abi fingerprint mismatch: %1").arg(strAbiDiff));
        return 5;
    }
    LoggerConfig logCfg;
    logCfg.strDir = Paths::logs();
    Logger::instance().start(logCfg, &strErr);
    Watchdog::instance().start(500);
    if (!quartz::vision::HalconEngine::init(&strErr)) {
        QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("HALCON 自检失败：%1").arg(strErr));
        shutdownFoundation();
        return 2;
    }
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(Paths::pluginsTools(), registry);
    // 20260903 ZJH 方案：--solution → recipes/default.json → 内建缺省方案（GUI 要有东西可看，所以不是空方案）
    quartz::vision::Solution solution;
    const QString strSolutionPath = !opt.strSolution.isEmpty() ? opt.strSolution
                                  : (QFile::exists(quartz::vision::Solution::defaultPath()) ? quartz::vision::Solution::defaultPath() : QString());
    if (!strSolutionPath.isEmpty()) {
        if (!solution.load(strSolutionPath, &strErr)) {
            QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("方案加载失败：%1").arg(strErr));
            shutdownFoundation();
            return 6;
        }
    } else {
        solution = quartz::vision::Solution::makeDefault();
    }
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.dFps = 10.0;   // 20260903 ZJH 界面演示用低帧率，肉眼能看见计数在走
    quartz::app::SolutionAssembler assembler(registry);
    if (!assembler.build(solution, camTemplate, &strErr)) QZ_LOGE("main", QStringLiteral("assemble: %1").arg(strErr));
    quartz::ui::SignalBridge bridge;
    assembler.setPublisher(bridge.publisher());
    quartz::ui::MainWindow window(host.records(), registry.typeNames(), assembler.stationNames());
    QObject::connect(&bridge, &quartz::ui::SignalBridge::recordPublished, &window, &quartz::ui::MainWindow::onRecord);
    if (!assembler.startAll(&strErr)) QZ_LOGE("main", QStringLiteral("start: %1").arg(strErr));
    window.show();
    const int nExit = app.exec();
    assembler.stopAll();      // 20260903 ZJH 先停工位与相机，再停底座
    shutdownFoundation();
    return nExit;
}
