#pragma once
#include "Logger.h"   // 20261021 ZJH HC13-P5：LogLevel
#include <QString>
#include <QStringList>

namespace quartz::app {

// 20260903 ZJH 解析不退出进程：错误写进 strError 由 main 决定怎么打印，测试也能直接调
struct CommandLineOptions {
    bool    bHeadless = false;  // 20261031 ZJH 给了 --headless 就走无头模式
    int     nFrames   = 50;     // 20261031 ZJH 无头模式累计收到多少条记录后退出
    double  dFps      = 30.0;   // 20261031 ZJH 模拟相机出帧帧率
    int     nWidth    = 640;    // 20261031 ZJH 模拟相机图宽（像素）
    int     nHeight   = 480;     // 20261031 ZJH 模拟相机图高（像素）
    QString strRoot;             // 空 = exe 所在目录（Paths 缺省根）
    QString strSolution;         // 20260903 ZJH 空 = recipes/default.json（存在时）或内建空方案
    // 20260905 ZJH S2-b Task 5：0 = 未给 --soak，走既有的按 nFrames 计数退出那条路；>0 = 连跑分钟数，
    // HeadlessRunner 收到非零值时忽略 nFrames，改成跑够这么多分钟再判定六条 soak 判据退出
    int     nSoakMinutes = 0;
    // 20260907 ZJH SM Task 11：非空 = 评测模式，走 QCoreApplication 跑完退出（0 通过 / 1 错误 / 2 门槛未过）
    QString strEvalConfig;
    // 20260929 ZJH 讲义精读 P4：非空 = 一次性生成本机 FFT 优化数据（逐个图幅 optimize_rft_speed）写进
    // <root>/config/halcon_fft_optimization.dat 后退出；之后每次启动自动读。值是「宽x高,宽x高」
    QString strOptimizeFft;
    // 20261021 ZJH HC13-P5（设计 R5-4）：--log-level 给的级别（小写；空 = 没给，按环境变量 QUARTZ_LOG_LEVEL，再缺省 info）
    QString strLogLevel;
    bool    bValid    = true;  // 20261031 ZJH 假 = 参数有错，原因见 strError
    QString strError;          // 20261031 ZJH 参数错误的说明，交 main 打印
};

// 20261031 ZJH 解析命令行参数，出错只填 bValid 与 strError，不退出进程
CommandLineOptions parseCommandLine(const QStringList& args);

// 20261021 ZJH HC13-P5：级别文字 → 级别（trace / debug / info / warn(ing) / error，不分大小写）；认不出返回假
bool logLevelFromText(const QString& strText, foundation::LogLevel* pOut);
// 20261021 ZJH HC13-P5：定日志级别——命令行优先、其次环境变量（认不出当没设）、再缺省 Info；*pFrom 写来源（只进日志）
foundation::LogLevel resolveLogLevel(const QString& strArg, const QString& strEnv, QString* pFrom);

}
