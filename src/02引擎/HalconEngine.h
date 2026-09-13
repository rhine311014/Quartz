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

    // 20260913 ZJH HC4-T2：HALCON 临时内存缓存策略（HALCON 的 `temporary_mem_cache`）。
    // 本机实测（4 线程 × 12 MP × 180 轮，五轮交错取中位，见 docs/架构基线-HC4.md）：
    //   exclusive（HALCON 缺省，每线程各缓存一份）3233 MB，吞吐中位 211.6 轮/秒
    //   shared（全局共用一个池）                 3001 MB，吞吐中位 219.1 轮/秒
    //   idle（关掉缓存）                          **651 MB**，吞吐中位 215.1 轮/秒
    // 三档的吞吐区间**完全重叠**（209–216 / 214–226 / 210–220），分不出差别；
    // 而内存差 **5 倍**。所以本项目缺省选 Idle —— 这与 HALCON 文档「idle 会降低性能」
    // 的一般性说法不同，原因是本项目的算子在大图上单次耗时远大于分配开销，
    // 缓存省下的那点分配时间淹没在噪声里。**小图高频**的负载不适用这条结论，要另行实测。
    //
    // 还有两件实测到的事实：① 缓存**有上界**（30/90/180 轮 → 1977/2490/2490 MB，会稳住，不是泄漏）；
    // ② 一旦缓存起来就**收不回**——`global_mem_cache=cleanup` 实测还回 0 MB，
    // 因为扣着内存的是每线程的临时缓存，而它根本没有 cleanup 这个动作。
    // 唯一的旋钮就是启动时这一次设置。
    enum class MemCachePolicy { Exclusive, Shared, Idle };
    // 20260913 ZJH init() 会应用一次缺省策略；环境变量 QUARTZ_HALCON_MEM_CACHE
    // （exclusive|shared|idle）可覆盖，便于现场不改代码做 A/B
    static bool           setMemCachePolicy(MemCachePolicy policy, QString* pErr);
    static MemCachePolicy memCachePolicy();          // 从 HALCON 读回来，不是读我们自己存的副本
    static MemCachePolicy defaultMemCachePolicy();   // 缺省 Idle，可被环境变量覆盖
    static QString        memCachePolicyName(MemCachePolicy p);   // 进日志与报文用
};

}
