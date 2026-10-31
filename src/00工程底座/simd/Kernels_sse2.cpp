// 20260913 ZJH A4-T2/T3 sse2 档内核编译单元。编译选项：不带任何 /arch（x86-64 基线，SSE2 是 ABI 的一部分，无条件可用）。
// 本文件**只**做一件事：include 共用的实现体，再把函数指针填进本档的表。算法在 KernelImpl.inl 里只有一份，
// 三个编译单元的差别**仅仅**是编译选项——所以「三档结果不一致」只可能来自编译器，不可能来自我们写岔了逻辑。
// 切勿在这里加业务代码，也切勿让别的文件 include 它：/arch 是整个编译单元生效的，
// 一旦有不该被向量化的代码混进来（尤其是 CPUID 探测那种"用来判断能不能用新指令"的代码），
// 老机器上第一条指令就会崩。
#include "Kernels.h"
#include "KernelImpl.inl"

namespace quartz::foundation::simd {

// 20261031 ZJH SSE2 基线档的内核表：本单元不带任何 arch 选项，所有 x86-64 都能跑
const KernelTable& tableSse2() {
    // 20261031 ZJH 函数内静态：首次调用时填一次，C++11 起保证线程安全
    static const KernelTable s_table = [] {
        KernelTable t;  // 20261031 ZJH 从全空的表开始填
        t.pfnSumSqU8 = &sumSqU8Impl;  // 20261031 ZJH 和与平方和
        t.pfnAccumulateU8 = &accumulateU8Impl;  // 20261031 ZJH 帧平均的累加半段
        t.pfnAverageToU8 = &averageToU8Impl;    // 20261031 ZJH 帧平均的取回半段
        t.szTier = "sse2";                      // 20261031 ZJH 标明档位，诊断与用例用
        return t;  // 20261031 ZJH 填好的表拷进静态变量
    }();
    return s_table;  // 20261031 ZJH 返回本档的表，进程内一直有效
}

}   // namespace quartz::foundation::simd
