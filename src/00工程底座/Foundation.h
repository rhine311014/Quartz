#pragma once
#include "FoundationExport.h"   // 20260902 ZJH versionString/shutdownFoundation 的实现随 quartz_abi.dll 迁走，需要导出宏跨边界可见
// 20260902 ZJH 工程底座库的版本号，测试冒烟用；也是 S0-b 插件指纹里「软件版本」的来源
namespace quartz::foundation {
inline constexpr int kVersionMajor = 1;              // 20261031 ZJH 主版本号
inline constexpr int kVersionMinor = 0;              // 20261031 ZJH 次版本号
QUARTZ_FOUNDATION_API const char* versionString();   // "1.0"（20261110 ZJH 用户定发布版本 1.0.0：主.次 = 1.0，与顶层 CMake 的 project VERSION 一起改）

// 20260902 ZJH 显式停机（终审 I4）：Logger/Watchdog 单例故意泄漏、永不析构，所以进程退出前必须由 main
// 显式调一次，否则最后那几行日志留在队列里没落盘。顺序是想清楚的，不能换：
//   崩溃守卫不停 —— 它要一直守到进程真正退出的那一刻，停机过程本身崩了也得有 dump；
//   WorkerHost 由应用自己停 —— 底座不知道应用起了哪些工位线程，也不该替它决定停机次序；
//   然后停看门狗 —— 停在 worker 之后，worker 停机慢时看门狗照样能报警；停在日志之前，它自己的日志才写得出去；
//   最后停日志 —— 它一停，上面几步的停机日志就没人写了，所以必须垫底
QUARTZ_FOUNDATION_API void shutdownFoundation();
}
