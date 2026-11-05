#include "CommandLine.h"
#include "HalconEngine.h"   // 20260929 ZJH --optimize-fft 的图幅清单校验（parseFftSizes）
#include <QCommandLineParser>

namespace quartz::app {

// 20261031 ZJH 解析命令行：逐项校验取值范围，出错填 bValid 与 strError 后立即返回
CommandLineOptions parseCommandLine(const QStringList& args) {
    CommandLineOptions opt;  // 20261031 ZJH 解析结果，字段缺省值见结构体定义
    QCommandLineParser parser;  // 20261031 ZJH Qt 命令行解析器
    parser.setApplicationDescription(QStringLiteral("Quartz industrial vision"));  // 20261031 ZJH 帮助文本里显示的程序说明
    // 20261031 ZJH 开关项：不起界面的无头模式
    const QCommandLineOption optHeadless(QStringLiteral("headless"), QStringLiteral("不起界面：装钩子、起日志、加载插件、模拟相机采帧、打印统计后退出"));
    // 20261031 ZJH 无头模式的退出条数，缺省 50
    const QCommandLineOption optFrames(QStringLiteral("frames"), QStringLiteral("无头模式累计收到多少条记录后退出"), QStringLiteral("n"), QStringLiteral("50"));
    // 20261031 ZJH 模拟相机帧率，缺省 30
    const QCommandLineOption optFps(QStringLiteral("fps"), QStringLiteral("模拟相机帧率"), QStringLiteral("f"), QStringLiteral("30"));
    // 20261031 ZJH 模拟相机图宽，缺省 640
    const QCommandLineOption optWidth(QStringLiteral("width"), QStringLiteral("模拟相机图宽"), QStringLiteral("w"), QStringLiteral("640"));
    // 20261031 ZJH 模拟相机图高，缺省 480
    const QCommandLineOption optHeight(QStringLiteral("height"), QStringLiteral("模拟相机图高"), QStringLiteral("h"), QStringLiteral("480"));
    // 20261031 ZJH 运行根目录，不给就用 exe 所在目录
    const QCommandLineOption optRoot(QStringLiteral("root"), QStringLiteral("运行根目录（config/logs/plugins 的父目录）"), QStringLiteral("dir"));
    // 20261031 ZJH 方案文件路径
    const QCommandLineOption optSolution(QStringLiteral("solution"), QStringLiteral("方案文件；缺省用 recipes/default.json，没有则跑空方案"), QStringLiteral("file"));
    // 20260905 ZJH S2-b Task 5：连跑分钟数；给了这个就忽略 --frames（HeadlessRunner 里判断，这里只管解析）
    const QCommandLineOption optSoak(QStringLiteral("soak"), QStringLiteral("连跑分钟数：给出时忽略 --frames，跑够这么多分钟后按六条判据出结论退出"), QStringLiteral("minutes"));
    // 20260907 ZJH SM Task 11：评测模式：按配置跑形状匹配经典 vs 通用引擎，写 CSV 与 summary 后退出（0 通过 / 1 错误 / 2 门槛未过）
    const QCommandLineOption optEval(QStringLiteral("eval"), QStringLiteral("评测模式：按配置跑形状匹配经典 vs 通用引擎，写 CSV 与 summary 后退出（0 通过 / 1 错误 / 2 门槛未过）"), QStringLiteral("file"));
    // 20260929 ZJH 讲义精读 P4：一次性生成本机 FFT 优化数据后退出（值是图幅清单，格式由 HalconEngine::parseFftSizes 校验）
    const QCommandLineOption optOptimizeFft(QStringLiteral("optimize-fft"),
                                            QStringLiteral("一次性生成本机 FFT 优化数据：逐个图幅 optimize_rft_speed，写进 config/halcon_fft_optimization.dat 后退出"),
                                            QStringLiteral("WxH[,WxH...]"));
    // 20261021 ZJH HC13-P5（设计 R5-4）：日志级别（原来写死 Info：现场排查要 Debug 只能重编）。缺省读环境变量 QUARTZ_LOG_LEVEL，再缺省 Info
    const QCommandLineOption optLogLevel(QStringLiteral("log-level"), QStringLiteral("日志级别：trace / debug / info / warn / error（缺省读环境变量 QUARTZ_LOG_LEVEL，再缺省 info）"),
                                         QStringLiteral("level"));
    // 20261031 ZJH 把全部选项登记进解析器
    parser.addOptions({optHeadless, optFrames, optFps, optWidth, optHeight, optRoot, optSolution, optSoak, optEval, optOptimizeFft, optLogLevel});
    // 20260903 ZJH parse 而不是 process：process 遇错直接 exit，测试与无头模式都需要拿到错误文本自己处理
    if (!parser.parse(args)) { opt.bValid = false; opt.strError = parser.errorText(); return opt; }
    opt.bHeadless = parser.isSet(optHeadless);  // 20261031 ZJH 只看给没给，不带值
    bool bOk = false;  // 20261031 ZJH 每次数值转换成没成
    opt.nFrames = parser.value(optFrames).toInt(&bOk);  // 20261031 ZJH 退出条数
    if (!bOk || opt.nFrames < 1) { opt.bValid = false; opt.strError = QStringLiteral("--frames must be >= 1"); return opt; }  // 20261031 ZJH 条数至少 1，否则按用法错返回
    opt.dFps = parser.value(optFps).toDouble(&bOk);     // 20261031 ZJH 帧率
    if (!bOk || opt.dFps <= 0.0 || opt.dFps > 1000.0) { opt.bValid = false; opt.strError = QStringLiteral("--fps must be in (0, 1000]"); return opt; }  // 20261031 ZJH 帧率须大于 0 且不超过 1000
    opt.nWidth = parser.value(optWidth).toInt(&bOk);    // 20261031 ZJH 图宽
    if (!bOk || opt.nWidth < 8) { opt.bValid = false; opt.strError = QStringLiteral("--width must be >= 8"); return opt; }  // 20261031 ZJH 图宽至少 8 像素
    opt.nHeight = parser.value(optHeight).toInt(&bOk);  // 20261031 ZJH 图高
    if (!bOk || opt.nHeight < 8) { opt.bValid = false; opt.strError = QStringLiteral("--height must be >= 8"); return opt; }  // 20261031 ZJH 图高至少 8 像素
    opt.strRoot = parser.value(optRoot);                // 20261031 ZJH 空串 = 用 exe 所在目录
    opt.strSolution = parser.value(optSolution);        // 20261031 ZJH 空串 = 缺省方案
    // 20260907 ZJH SM Task 11：未给 --eval 时 parser.value 返回空串，opt.strEvalConfig 空串本身就是"非评测模式"的标记，
    // 不需要像 --soak 那样另外校验一遍数值范围——空串与非空文件路径两种取值都合法，交给 EvalRunner::runFile 去处理打不开的情形
    opt.strEvalConfig = parser.value(optEval);
    // 20260929 ZJH 讲义精读 P4：给了 --optimize-fft 就在这里把图幅清单校验掉，格式错按用法错退出，不等到 HALCON 那一步
    if (parser.isSet(optOptimizeFft)) {
        opt.strOptimizeFft = parser.value(optOptimizeFft);  // 20261031 ZJH 原样保存图幅清单，交给生成步骤用
        QString strFftErr;  // 清单格式错的原因
        if (!vision::HalconEngine::parseFftSizes(opt.strOptimizeFft, nullptr, &strFftErr)) {  // 20261031 ZJH 只校验格式，不要解析结果
            opt.bValid = false; opt.strError = QStringLiteral("--optimize-fft: %1").arg(strFftErr); return opt;  // 20261031 ZJH 格式错按用法错返回，带上原因
        }
    }
    // 20260905 ZJH S2-b Task 5：未给 --soak 时 parser.isSet 为假，nSoakMinutes 保持构造时的 0（未给的标记值），
    // 不去碰 parser.value(optSoak)——它在未设置时返回空串，toInt() 会失败，没必要为「未给」这条路径也校验一遍
    if (parser.isSet(optSoak)) {
        opt.nSoakMinutes = parser.value(optSoak).toInt(&bOk);  // 20261031 ZJH 连跑分钟数
        if (!bOk || opt.nSoakMinutes < 1) { opt.bValid = false; opt.strError = QStringLiteral("--soak must be >= 1"); return opt; }  // 20261031 ZJH 分钟数至少 1
    }
    // 20261021 ZJH HC13-P5：给了 --log-level 就当场核（拼错按用法错退出，不悄悄退回 Info——那样现场以为开了 Debug 其实没开）
    if (parser.isSet(optLogLevel)) {
        opt.strLogLevel = parser.value(optLogLevel).trimmed().toLower();  // 20261031 ZJH 去空白、转小写后再核
        if (!logLevelFromText(opt.strLogLevel, nullptr)) {                // 20261031 ZJH 只核认不认识，不要结果
            opt.bValid = false; opt.strError = QStringLiteral("--log-level must be trace / debug / info / warn / error"); return opt;  // 20261031 ZJH 拼错按用法错返回
        }
    }
    return opt;  // 20261031 ZJH 全部合法，返回解析结果
}

// 20261031 ZJH 级别文字转级别，认不出返回假，pOut 可空
bool logLevelFromText(const QString& strText, foundation::LogLevel* pOut) {
    const QString s = strText.trimmed().toLower();   // 20261021 ZJH 不分大小写
    foundation::LogLevel e = foundation::LogLevel::Info;   // 20261021 ZJH 解析结果
    if (s == QStringLiteral("trace")) e = foundation::LogLevel::Trace;  // 20261031 ZJH 最详细的跟踪级
    else if (s == QStringLiteral("debug")) e = foundation::LogLevel::Debug;  // 20261031 ZJH 调试级
    else if (s == QStringLiteral("info")) e = foundation::LogLevel::Info;    // 20261031 ZJH 常规信息级
    else if (s == QStringLiteral("warn") || s == QStringLiteral("warning")) e = foundation::LogLevel::Warn;  // 20261031 ZJH 警告级，两种拼法都认
    else if (s == QStringLiteral("error")) e = foundation::LogLevel::Error;  // 20261031 ZJH 只记错误
    else return false;   // 20261021 ZJH 不认识
    if (pOut) *pOut = e;  // 20261031 ZJH 调用方要结果才写
    return true;          // 20261031 ZJH 认出来了
}

// 20261031 ZJH 定日志级别：命令行优先、其次环境变量、再缺省 Info
foundation::LogLevel resolveLogLevel(const QString& strArg, const QString& strEnv, QString* pFrom) {
    foundation::LogLevel e = foundation::LogLevel::Info;   // 20261021 ZJH 缺省
    if (!strArg.isEmpty() && logLevelFromText(strArg, &e)) {   // 20261021 ZJH 命令行优先
        if (pFrom) *pFrom = QStringLiteral("--log-level");     // 20261031 ZJH 记来源：命令行
        return e;  // 20261031 ZJH 用命令行给的级别
    }
    if (!strEnv.isEmpty() && logLevelFromText(strEnv, &e)) {   // 20261021 ZJH 其次环境变量（认不出就当没设）
        if (pFrom) *pFrom = QStringLiteral("QUARTZ_LOG_LEVEL");  // 20261031 ZJH 记来源：环境变量
        return e;  // 20261031 ZJH 用环境变量给的级别
    }
    if (pFrom) *pFrom = QStringLiteral("缺省");   // 20261021 ZJH i18n: skip（只进日志）
    return foundation::LogLevel::Info;          // 20261031 ZJH 两处都没给或认不出，用 Info
}

}
