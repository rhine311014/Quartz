#include "CommandLine.h"
#include "HalconEngine.h"   // 20260929 ZJH --optimize-fft 的图幅清单校验（parseFftSizes）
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
    // 20260905 ZJH S2-b Task 5：连跑分钟数；给了这个就忽略 --frames（HeadlessRunner 里判断，这里只管解析）
    const QCommandLineOption optSoak(QStringLiteral("soak"), QStringLiteral("连跑分钟数：给出时忽略 --frames，跑够这么多分钟后按六条判据出结论退出"), QStringLiteral("minutes"));
    // 20260907 ZJH SM Task 11：评测模式：按配置跑形状匹配经典 vs 通用引擎，写 CSV 与 summary 后退出（0 通过 / 1 错误 / 2 门槛未过）
    const QCommandLineOption optEval(QStringLiteral("eval"), QStringLiteral("评测模式：按配置跑形状匹配经典 vs 通用引擎，写 CSV 与 summary 后退出（0 通过 / 1 错误 / 2 门槛未过）"), QStringLiteral("file"));
    // 20260929 ZJH 讲义精读 P4：一次性生成本机 FFT 优化数据后退出（值是图幅清单，格式由 HalconEngine::parseFftSizes 校验）
    const QCommandLineOption optOptimizeFft(QStringLiteral("optimize-fft"),
                                            QStringLiteral("一次性生成本机 FFT 优化数据：逐个图幅 optimize_rft_speed，写进 config/halcon_fft_optimization.dat 后退出"),
                                            QStringLiteral("WxH[,WxH...]"));
    parser.addOptions({optHeadless, optFrames, optFps, optWidth, optHeight, optRoot, optSolution, optSoak, optEval, optOptimizeFft});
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
    // 20260907 ZJH SM Task 11：未给 --eval 时 parser.value 返回空串，opt.strEvalConfig 空串本身就是"非评测模式"的标记，
    // 不需要像 --soak 那样另外校验一遍数值范围——空串与非空文件路径两种取值都合法，交给 EvalRunner::runFile 去处理打不开的情形
    opt.strEvalConfig = parser.value(optEval);
    // 20260929 ZJH 讲义精读 P4：给了 --optimize-fft 就在这里把图幅清单校验掉，格式错按用法错退出，不等到 HALCON 那一步
    if (parser.isSet(optOptimizeFft)) {
        opt.strOptimizeFft = parser.value(optOptimizeFft);
        QString strFftErr;  // 清单格式错的原因
        if (!vision::HalconEngine::parseFftSizes(opt.strOptimizeFft, nullptr, &strFftErr)) {
            opt.bValid = false; opt.strError = QStringLiteral("--optimize-fft: %1").arg(strFftErr); return opt;
        }
    }
    // 20260905 ZJH S2-b Task 5：未给 --soak 时 parser.isSet 为假，nSoakMinutes 保持构造时的 0（未给的标记值），
    // 不去碰 parser.value(optSoak)——它在未设置时返回空串，toInt() 会失败，没必要为「未给」这条路径也校验一遍
    if (parser.isSet(optSoak)) {
        opt.nSoakMinutes = parser.value(optSoak).toInt(&bOk);
        if (!bOk || opt.nSoakMinutes < 1) { opt.bValid = false; opt.strError = QStringLiteral("--soak must be >= 1"); return opt; }
    }
    return opt;
}

}
