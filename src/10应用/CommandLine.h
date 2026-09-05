#pragma once
#include <QString>
#include <QStringList>

namespace quartz::app {

// 20260903 ZJH 解析不退出进程：错误写进 strError 由 main 决定怎么打印，测试也能直接调
struct CommandLineOptions {
    bool    bHeadless = false;
    int     nFrames   = 50;
    double  dFps      = 30.0;
    int     nWidth    = 640;
    int     nHeight   = 480;
    QString strRoot;             // 空 = exe 所在目录（Paths 缺省根）
    QString strSolution;         // 20260903 ZJH 空 = recipes/default.json（存在时）或内建空方案
    // 20260905 ZJH S2-b Task 5：0 = 未给 --soak，走既有的按 nFrames 计数退出那条路；>0 = 连跑分钟数，
    // HeadlessRunner 收到非零值时忽略 nFrames，改成跑够这么多分钟再判定六条 soak 判据退出
    int     nSoakMinutes = 0;
    bool    bValid    = true;
    QString strError;
};

CommandLineOptions parseCommandLine(const QStringList& args);

}
