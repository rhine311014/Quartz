// 20260913 ZJH A4-T2 分发绑定。**本文件绝不能带 /arch**：它在运行期选表，本身必须能在最老的目标机上执行。
// 若给它加了 /arch:AVX2，MSVC 会对这里的普通代码也自动向量化，于是「用来选择要不要用 AVX2 的代码」
// 自己先用上了 AVX2——在不支持的机器上第一条指令就崩，而且崩在哪一行完全看编译器心情。
#include "Kernels.h"

namespace quartz::foundation::simd {

// 20261031 ZJH 返回按本机档位绑好的那张内核表，首次调用时绑定
const KernelTable& kernels() {
    // 20260913 ZJH 函数内静态：C++11 起保证线程安全的一次性初始化。绑定只发生一次，
    // 之后每次调用只是返回引用，热路径上的代价就是一次间接跳转
    static const KernelTable& s_table = [] () -> const KernelTable& {
        // 20261031 ZJH 按本机实际可用的最高档（可被环境变量向下强制）选表
        switch (activeTier()) {
        case SimdTier::Avx512: return tableAvx512();  // 20261031 ZJH 支持 AVX-512：用按 AVX-512 编出的表
        case SimdTier::Avx2:   return tableAvx2();    // 20261031 ZJH 支持 AVX2：用按 AVX2 编出的表
        default:               return tableSse2();    // 20261031 ZJH 其余情况（SSE2 基线）一律用保底表
        }
    }();
    return s_table;  // 20261031 ZJH 返回已绑好的表，之后的调用不再判断档位
}

}   // namespace quartz::foundation::simd
