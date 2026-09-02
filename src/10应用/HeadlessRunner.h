#pragma once
#include <QString>
#include <QTextStream>

namespace quartz::app {

struct HeadlessOptions {
    int     nFrames = 50;
    double  dFps    = 30.0;
    int     nWidth  = 640;
    int     nHeight = 480;
    QString strRoot;
};

// 20260903 ZJH 无头模式（spec §2 原则 1：运行时不依赖界面）。顺序就是 main 的顺序：崩溃守卫 → abi 指纹 → 日志 →
// 看门狗 → HALCON 自检 → 插件 → 相机与队列 → 消费桩 → 统计 → 反序停机。S0-b3 把「消费桩」换成 StationRunner 跑真流程
class HeadlessRunner {
public:
    // 20260903 ZJH 退出码：0 成功；2 HALCON 自检失败；3 等帧超时；4 相机失败；
    // 5 quartz_abi.dll 指纹与本 exe 不符（终审 I5，装错版本的 DLL）。1 由 main 用于命令行参数错误
    static int run(const HeadlessOptions& opt, QTextStream& out);
};

}
