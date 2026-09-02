// 20260903 ZJH 入口（10应用 README）：崩溃守卫先装，再起日志，再读配置。无头与界面用不同的 application 类，
// 所以解析前先扫一眼参数决定造哪个；界面路径在 Task 7 填 MainWindow
#include "CommandLine.h"
#include "CrashGuard.h"
#include "Foundation.h"
#include "HalconEngine.h"
#include "HeadlessRunner.h"
#include "Logger.h"
#include "MainWindow.h"
#include "Paths.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "Watchdog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QMessageBox>
#include <QTextStream>
#include <cstdio>

int main(int argc, char* argv[]) {
    QStringList args;
    for (int i = 0; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    const bool bHeadless = args.contains(QStringLiteral("--headless"));
    if (bHeadless) {
        QCoreApplication app(argc, argv);
        QTextStream out(stdout);
        const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(args);
        if (!opt.bValid) { out << "usage error: " << opt.strError << "\n"; out.flush(); return 1; }
        return quartz::app::HeadlessRunner::run({opt.nFrames, opt.dFps, opt.nWidth, opt.nHeight, opt.strRoot}, out);
    }
    QApplication app(argc, argv);
    const quartz::app::CommandLineOptions opt = quartz::app::parseCommandLine(args);
    if (!opt.bValid) { QMessageBox::critical(nullptr, QStringLiteral("Quartz"), QStringLiteral("参数错误：%1").arg(opt.strError)); return 1; }
    using namespace quartz::foundation;
    Paths::setRoot(opt.strRoot);
    QString strErr;
    Paths::ensureDir(Paths::logs(), &strErr);
    // 20260903 ZJH 与无头模式同一顺序：崩溃守卫 → 日志 → 看门狗 → HALCON 自检 → 插件
    CrashGuardConfig crashCfg;
    crashCfg.strCrashDir = Paths::logs() + QStringLiteral("/crash");
    crashCfg.contextProvider = [] { return QStringLiteral("gui, empty solution"); };
    CrashGuard::install(crashCfg, &strErr);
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
    quartz::ui::MainWindow window(host.records(), registry.typeNames());
    window.show();
    const int nExit = app.exec();
    shutdownFoundation();   // 20260903 ZJH 窗口关了再停底座：停机日志要落盘
    return nExit;
}
