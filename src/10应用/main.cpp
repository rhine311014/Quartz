// 20260903 ZJH 入口（10应用 README）：崩溃守卫先装，再起日志，再读配置。无头与界面用不同的 application 类，
// 所以解析前先扫一眼参数决定造哪个；界面路径在 Task 7 填 MainWindow
#include "CommandLine.h"
#include "HeadlessRunner.h"
#include <QApplication>
#include <QCoreApplication>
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
    QTextStream out(stdout);
    out << "GUI mode arrives in Task 7\n";   // 20260903 ZJH 占位：Task 7 换成 MainWindow
    out.flush();
    return 0;
}
