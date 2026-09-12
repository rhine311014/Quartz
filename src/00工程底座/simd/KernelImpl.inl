// 20260913 ZJH A4-T3 内核实现体。本文件**不是独立编译单元**，由 Kernels_sse2.cpp / Kernels_avx2.cpp /
// Kernels_avx512.cpp 各 include 一次，分别在不同的 /arch 下编译出三份机器码。
// 三份共用这一份源码，所以「算法对不对」只需要看一次；「跑得快不快」由编译器按各自的指令集自动向量化。
//
// 为什么这一批不手写 intrinsics：
//   · MSVC 对这种「连续内存 + 单遍归约」的循环本来就能自动向量化得很好，手写 _mm256_* 在这里
//     多半只是把编译器已经会做的事重写一遍，还平白引入三份各不相同、各自可能写错的代码；
//   · 本切片要立的是**分发机制**，机制的正确性判据是「三档结果逐位相同 + 老机器不崩」，
//     用自动向量化就能完整验证这两条；
//   · 将来真遇到编译器搞不定的形状（比如带旋转的双线性取样、跨行的 gather），再在**这一份**文件里
//     按档位用 `#if defined(__AVX2__)` 之类的分支写 intrinsics——文件结构不必改，那正是这样安排的目的。
// 写法上刻意保持对自动向量化友好：指针 restrict 语义靠局部拷贝表达、累加器分成 4 路打断依赖链、
// 循环上界提前算好不在条件里重复求值。

namespace {

// 20260913 ZJH u8 缓冲的和与平方和。累加器用 uint64：u8 的平方最大 65025，即便 nCount 到 2^48 也不溢出。
// 分 4 路累加是为了打断归约的串行依赖——单个累加器时每次加法都要等上一次的结果，流水线填不满；
// 分路之后四条链可以并行推进，最后再合并。这个写法对标量档也有好处，不只是为了向量化
quartz::foundation::simd::SumSq sumSqU8Impl(const std::uint8_t* pData, std::size_t nCount) {
    quartz::foundation::simd::SumSq out;
    if (pData == nullptr || nCount == 0) return out;   // 空输入返回零，不是未定义行为
    std::uint64_t nS0 = 0, nS1 = 0, nS2 = 0, nS3 = 0;
    std::uint64_t nQ0 = 0, nQ1 = 0, nQ2 = 0, nQ3 = 0;
    const std::size_t nMain = nCount & ~static_cast<std::size_t>(3);   // 4 的倍数那一段
    for (std::size_t i = 0; i < nMain; i += 4) {
        const std::uint32_t v0 = pData[i + 0];
        const std::uint32_t v1 = pData[i + 1];
        const std::uint32_t v2 = pData[i + 2];
        const std::uint32_t v3 = pData[i + 3];
        nS0 += v0; nS1 += v1; nS2 += v2; nS3 += v3;
        nQ0 += static_cast<std::uint64_t>(v0) * v0;
        nQ1 += static_cast<std::uint64_t>(v1) * v1;
        nQ2 += static_cast<std::uint64_t>(v2) * v2;
        nQ3 += static_cast<std::uint64_t>(v3) * v3;
    }
    for (std::size_t i = nMain; i < nCount; ++i) {   // 尾巴：不足 4 个的那几个
        const std::uint32_t v = pData[i];
        nS0 += v;
        nQ0 += static_cast<std::uint64_t>(v) * v;
    }
    // 20260913 ZJH 合并顺序固定：整数加法可结合，无论怎么合并结果都一样，所以三档必然逐位相同。
    // 这正是本批内核选整数的理由——浮点归约换了向量宽度就会换加法顺序，只能"近似相等"，
    // 那种判据挡不住真正的实现错误
    out.nSum = nS0 + nS1 + nS2 + nS3;
    out.nSumSq = nQ0 + nQ1 + nQ2 + nQ3;
    return out;
}

}   // namespace
