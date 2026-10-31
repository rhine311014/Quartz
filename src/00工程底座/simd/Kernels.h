#pragma once
// 20260913 ZJH A4-T2/T3 内核分发表。
//
// 机制：每个内核写**一份**实现体（KernelImpl.inl），被三个编译单元各 include 一次，分别以
// SSE2 基线 / AVX2 / AVX-512 编译；本表按运行时探测到的档位绑定其中一份。
// 调用方只看到一个普通函数调用，付出的额外代价是一次间接跳转（表在首次使用时绑好，之后不再判断）。
//
// 为什么不用「按函数打 target 属性」那一套：MSVC 没有 GCC/Clang 的 `__attribute__((target))`，
// /arch 只能按**编译单元**给。这是本设计一切形状的由来——三份 .cpp、一份 .inl、一张表。
//
// 三条纪律，违反任何一条都会在老机器上「非法指令」崩溃，而且只在客户现场崩：
//   ① /arch 只加在 Kernels_avx2.cpp 与 Kernels_avx512.cpp 两个文件上（CMake 里用
//      set_source_files_properties 按文件加），**绝不**加在 target 或全局；
//   ② CPUID 探测（CpuFeatures.cpp）与本表的绑定代码（Dispatch.cpp）不带任何 /arch；
//   ③ 任何新内核必须三档齐全——表里少填一个函数指针就是空指针调用。
//
// 正确性判据（见 TestSimdDispatch.cpp）：本批内核全部用**整数**累加，因此三档结果必须**逐位相同**，
// 用例直接断言相等。这是有意的选型：浮点归约的加法顺序随向量宽度而变，结果只能"近似相等"，
// 那样的判据挡不住真正的实现错误。等将来引入必须用浮点的内核，再单独给它定义容差口径。
#include "FoundationExport.h"
#include "CpuFeatures.h"
#include <cstddef>
#include <cstdint>

namespace quartz::foundation::simd {

// 20260913 ZJH 一个 8 位灰度缓冲的和与平方和。选它当第一个内核有三个理由：
//   · **真有用**：均值与标准差是浓淡检测的输出、也是自动阈值（大津法）与差分比对的基础量，
//     在 29 MP / 150 MP 的图上是实打实的每帧全图扫描；
//   · **可逐位验证**：u8 的和与平方和用 64 位整数累加，任何加法顺序结果都一样，三档必须完全相等；
//   · **形状典型**：连续内存、单遍、归约——SIMD 能吃到的收益与写法都具代表性，够验证整套分发机制。
// 上界：nCount 个 u8 的平方和最大 255²×n，n 到 2^48 才溢出 uint64，任何真实图像都远够
struct SumSq {
    std::uint64_t nSum = 0;     // Σ v
    std::uint64_t nSumSq = 0;   // Σ v²
};

// 20260913 ZJH 帧平均用的两个内核（M6a 预处理的「帧平均」段）。为什么这一段该由我们自己写，
// 而不是像其余各段那样交给 HALCON：
//   · 它**有跨帧状态**——一个 uint32 累加器，活在算子成员里。HALCON 没有「攒 N 帧再出一张」的算子，
//     照着 add_image 拼要反复建临时图，每帧多几次全图分配与拷贝；
//   · 缓冲是连续的、由我们掌控，正是 SIMD 吃得最干净的形状；
//   · 全整数，三档结果必须逐位相同，判据强。
// 反过来说：滤波、形态学、直方图这些 HALCON 自己已经向量化且多线程的部分，**不要**用自研内核去重写，
// 那只会更慢还更容易错——A4 立这套分发是为了做 HALCON 没做的事，不是为了跟它比同一件事。
//
// 累加上界：u8 累加到 uint32，最多 2^32/255 ≈ 1684 万帧才溢出；帧平均实际用 2–64 帧，远远够。
struct KernelTable {
    // 20261031 ZJH 求一段 u8 缓冲的和与平方和，算均值与标准差用
    SumSq (*pfnSumSqU8)(const std::uint8_t* pData, std::size_t nCount) = nullptr;
    // pAcc[i] += pSrc[i]，逐元素累加一帧
    void (*pfnAccumulateU8)(std::uint32_t* pAcc, const std::uint8_t* pSrc, std::size_t nCount) = nullptr;
    // pDst[i] = (pAcc[i] + nFrames/2) / nFrames，四舍五入取回 u8；nFrames 为 0 时整幅置 0
    void (*pfnAverageToU8)(std::uint8_t* pDst, const std::uint32_t* pAcc, std::size_t nCount, std::uint32_t nFrames) = nullptr;
    const char* szTier = "";   // 这张表是哪一档编出来的，诊断与用例用
};

// 20260913 ZJH 三档各自的表，由对应的 Kernels_*.cpp 定义（extern 声明放在这里，绑定在 Dispatch.cpp）
QUARTZ_FOUNDATION_API const KernelTable& tableSse2();  // 20261031 ZJH SSE2 基线档的表
QUARTZ_FOUNDATION_API const KernelTable& tableAvx2();  // 20261031 ZJH AVX2 档的表
QUARTZ_FOUNDATION_API const KernelTable& tableAvx512();  // 20261031 ZJH AVX-512 档的表

// 20260913 ZJH 按 activeTier() 绑好的那一张。首次调用时绑定，之后只是返回引用
QUARTZ_FOUNDATION_API const KernelTable& kernels();

// 20260913 ZJH 便捷入口：生产代码调这个，不必知道表的存在
inline SumSq sumSqU8(const std::uint8_t* pData, std::size_t nCount) { return kernels().pfnSumSqU8(pData, nCount); }
// 20261031 ZJH 逐元素把一帧 u8 加进 uint32 累加器（帧平均的累加半段）
inline void accumulateU8(std::uint32_t* pAcc, const std::uint8_t* pSrc, std::size_t nCount) { kernels().pfnAccumulateU8(pAcc, pSrc, nCount); }
// 20261031 ZJH 累加器按帧数四舍五入取回 u8（帧平均的取回半段）
inline void averageToU8(std::uint8_t* pDst, const std::uint32_t* pAcc, std::size_t nCount, std::uint32_t nFrames) { kernels().pfnAverageToU8(pDst, pAcc, nCount, nFrames); }

}   // namespace quartz::foundation::simd
