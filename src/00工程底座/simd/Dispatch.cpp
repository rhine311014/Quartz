// 20260913 ZJH A4-T2 分发绑定。**本文件绝不能带 /arch**：它在运行期选表，本身必须能在最老的目标机上执行。
// 若给它加了 /arch:AVX2，MSVC 会对这里的普通代码也自动向量化，于是「用来选择要不要用 AVX2 的代码」
// 自己先用上了 AVX2——在不支持的机器上第一条指令就崩，而且崩在哪一行完全看编译器心情。
#include "Kernels.h"

namespace quartz::foundation::simd {

const KernelTable& kernels() {
    // 20260913 ZJH 函数内静态：C++11 起保证线程安全的一次性初始化。绑定只发生一次，
    // 之后每次调用只是返回引用，热路径上的代价就是一次间接跳转
    static const KernelTable& s_table = [] () -> const KernelTable& {
        switch (activeTier()) {
        case SimdTier::Avx512: return tableAvx512();
        case SimdTier::Avx2:   return tableAvx2();
        default:               return tableSse2();
        }
    }();
    return s_table;
}

}   // namespace quartz::foundation::simd
