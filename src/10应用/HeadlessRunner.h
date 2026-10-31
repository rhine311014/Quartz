#pragma once
#include <QString>
#include <QTextStream>

namespace quartz::app {

// 20261031 ZJH 无头模式的运行参数，由命令行解析结果填
struct HeadlessOptions {
    int     nFrames = 50;  // 20261031 ZJH 计数模式下累计收到多少条记录后退出
    double  dFps    = 30.0;  // 20261031 ZJH 模拟相机出帧帧率
    int     nWidth  = 640;   // 20261031 ZJH 模拟相机图宽（像素）
    int     nHeight = 480;   // 20261031 ZJH 模拟相机图高（像素）
    QString strRoot;       // 20261031 ZJH 运行根目录，空 = exe 所在目录
    QString strSolution;   // 20260903 ZJH 空 = recipes/default.json（存在时）或内建空方案
    // 20260905 ZJH S2-b Task 5：0 = 未给，走既有的 nFrames 计数退出路径；>0 = soak 连跑分钟数，忽略 nFrames
    int     nSoakMinutes = 0;
    QString strLogLevel;   // 20261021 ZJH HC13-P5：--log-level（空 = 按环境变量 QUARTZ_LOG_LEVEL，再缺省 info）
};

// 20260903 ZJH 无头模式（spec §2 原则 1：运行时不依赖界面）。顺序就是 main 的顺序：崩溃守卫 → abi 指纹 → 日志 →
// 看门狗 → HALCON 自检 → 插件 → 相机与队列 → 消费桩 → 统计 → 反序停机。S0-b3 把「消费桩」换成 StationRunner 跑真流程
class HeadlessRunner {
public:
    // 20260903 ZJH 退出码：0 成功；2 HALCON 自检失败；3 等记录超时；4 相机失败；5 abi 指纹不符；6 方案加载失败。1 由 main 用于命令行参数错误
    // 20260905 ZJH S2-b Task 5 追加：7 soak 六条判据不通过（仅 nSoakMinutes>0 时才可能出现，见 run() 内 soak 分支）
    static int run(const HeadlessOptions& opt, QTextStream& out);
};

}
