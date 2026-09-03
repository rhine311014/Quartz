#include "CommandLine.h"
#include <QCommandLineParser>

namespace quartz::app {

CommandLineOptions parseCommandLine(const QStringList& args) {
    CommandLineOptions opt;
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Quartz industrial vision"));
    const QCommandLineOption optHeadless(QStringLiteral("headless"), QStringLiteral("不起界面：装钩子、起日志、加载插件、模拟相机采帧、打印统计后退出"));
    const QCommandLineOption optFrames(QStringLiteral("frames"), QStringLiteral("无头模式累计收到多少条记录后退出"), QStringLiteral("n"), QStringLiteral("50"));
    const QCommandLineOption optFps(QStringLiteral("fps"), QStringLiteral("模拟相机帧率"), QStringLiteral("f"), QStringLiteral("30"));
    const QCommandLineOption optWidth(QStringLiteral("width"), QStringLiteral("模拟相机图宽"), QStringLiteral("w"), QStringLiteral("640"));
    const QCommandLineOption optHeight(QStringLiteral("height"), QStringLiteral("模拟相机图高"), QStringLiteral("h"), QStringLiteral("480"));
    const QCommandLineOption optRoot(QStringLiteral("root"), QStringLiteral("运行根目录（config/logs/plugins 的父目录）"), QStringLiteral("dir"));
    const QCommandLineOption optSolution(QStringLiteral("solution"), QStringLiteral("方案文件；缺省用 recipes/default.json，没有则跑空方案"), QStringLiteral("file"));
    parser.addOptions({optHeadless, optFrames, optFps, optWidth, optHeight, optRoot, optSolution});
    // 20260903 ZJH parse 而不是 process：process 遇错直接 exit，测试与无头模式都需要拿到错误文本自己处理
    if (!parser.parse(args)) { opt.bValid = false; opt.strError = parser.errorText(); return opt; }
    opt.bHeadless = parser.isSet(optHeadless);
    bool bOk = false;
    opt.nFrames = parser.value(optFrames).toInt(&bOk);
    if (!bOk || opt.nFrames < 1) { opt.bValid = false; opt.strError = QStringLiteral("--frames must be >= 1"); return opt; }
    opt.dFps = parser.value(optFps).toDouble(&bOk);
    if (!bOk || opt.dFps <= 0.0 || opt.dFps > 1000.0) { opt.bValid = false; opt.strError = QStringLiteral("--fps must be in (0, 1000]"); return opt; }
    opt.nWidth = parser.value(optWidth).toInt(&bOk);
    if (!bOk || opt.nWidth < 8) { opt.bValid = false; opt.strError = QStringLiteral("--width must be >= 8"); return opt; }
    opt.nHeight = parser.value(optHeight).toInt(&bOk);
    if (!bOk || opt.nHeight < 8) { opt.bValid = false; opt.strError = QStringLiteral("--height must be >= 8"); return opt; }
    opt.strRoot = parser.value(optRoot);
    opt.strSolution = parser.value(optSolution);
    return opt;
}

}
