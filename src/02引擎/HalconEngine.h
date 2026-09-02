#pragma once
#include <QString>
#include <HalconCpp.h>

// 20260903 ZJH HC_LARGE_IMAGES 的 ODR 哨兵（spec §6.1、§17）：哪个 target 少了这个宏，Hlong 就是 4 字节，这里编不过
static_assert(sizeof(Hlong) == 8, "HC_LARGE_IMAGES 没生效：Hlong 必须是 8 字节，检查顶层 CMake 的 add_compile_definitions");

namespace quartz::vision {

// 20260903 ZJH 进程内一次初始化：跑一个最小算子做授权与运行时自检（启动自检，spec §10），版本串来自编译期宏，
// 每条工位线程起始时按并行预算设置线程数（spec §9）
class HalconEngine {
public:
    static bool    init(QString* pErr);              // 幂等；自检失败返回 false 并给 HALCON 的错误文本
    static bool    isInitialized();
    static QString versionString();                  // "26.5"
    static bool    setThreadNum(int nThreads, QString* pErr);   // 当前线程的自动并行线程数（tsp_thread_num）
};

}
