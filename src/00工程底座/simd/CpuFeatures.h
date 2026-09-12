#pragma once
// 20260913 ZJH A4-T2 CPU 指令集档位探测。
//
// 目标：**同一个二进制在 i5 到 i9 全系都能跑**，快慢随机器而异，绝不因为编译时选了较新的指令集而在
// 老机器上「非法指令」崩掉。做法是把每个内核编三份，运行时按 CPUID 选一份（见 Kernels.h）。
//
// 三档的覆盖面与取舍：
//   · SSE2   ——  所有 x86-64 无条件可用（它是 x86-64 ABI 的一部分），保底档，永不缺席；
//   · AVX2+FMA — 2013 年 Haswell 起的全部 i5/i7/i9，含 12–14 代与 Core Ultra。**现场主力档**，
//                绝大多数机器落在这里；
//   · AVX-512 —— Xeon W、11 代 Tiger Lake / Rocket Lake、AMD Zen4 起的 Ryzen。锦上添花的一档：
//                12–14 代消费级已被 Intel 在硅上禁用，所以它命中率不高，真正保证「有加速」的是 AVX2 档。
//
// 为什么检测要同时看 CPUID **和** XGETBV：CPUID 只说 CPU 认不认得这些指令，而 YMM/ZMM 这些宽寄存器
// 需要操作系统在上下文切换时保存恢复。OS 没开启（老系统、虚拟机限制、启动参数关掉）时指令照样会
// 触发异常。XCR0 那两位才是「OS 真的接管了这些寄存器」的唯一凭据，漏检它是这类分发最常见的坑。
//
// 本文件与 CpuFeatures.cpp **绝不能带任何 /arch 编译选项**（CMake 里只给 Kernels_avx2.cpp /
// Kernels_avx512.cpp 单独加）。MSVC 的 /arch 是**整个编译单元**生效的：它会对该单元里所有函数自动
// 向量化，包括这段"用来判断能不能用新指令"的检测代码本身——那就变成「为了知道能不能跑 AVX2，先跑一段
// AVX2」的死结，在老机器上第一条指令就崩。
#include "FoundationExport.h"
#include <QString>

namespace quartz::foundation::simd {

// 20260913 ZJH 档位是有序的：数值越大能力越强，可以直接比大小做「至少要 AVX2」这类判断
enum class SimdTier : int {
    Sse2   = 0,   // x86-64 基线，无条件可用
    Avx2   = 1,   // AVX2 + FMA + OS 已启用 YMM
    Avx512 = 2,   // AVX-512 F/DQ/BW/VL + OS 已启用 opmask 与 ZMM
};

QUARTZ_FOUNDATION_API const char* tierName(SimdTier tier);

// 20260913 ZJH 本机实际可用的最高档位，只探测一次（首次调用时），之后返回缓存值。
// 环境变量 `QUARTZ_SIMD` 可以**向下**强制（取值 sse2 / avx2 / avx512，大小写不敏感），用途有三：
//   ① 本机做 A/B 基准，同一台机器上逐档对比；
//   ② 现场怀疑某一档算错时一键降级，不必换版本就能先恢复生产；
//   ③ 回归用例里逐档跑同一组数据，断言三档结果一致。
// 只允许向下：填一个本机根本不支持的档位会被忽略并退回实际探测值——否则等于给自己发一张
// 「在不支持的机器上执行非法指令」的许可证
QUARTZ_FOUNDATION_API SimdTier activeTier();

// 20260913 ZJH 纯探测结果，不受环境变量影响。诊断页/日志里「这台机器到底支持到哪一档」用它，
// 与 activeTier() 一起打印才能看出「是机器不行还是被人为降档了」
QUARTZ_FOUNDATION_API SimdTier detectedTier();

// 20260913 ZJH 环境变量解析（无效串返回 false），单独暴露出来是为了让用例能直接测这一段而不必改进程环境
QUARTZ_FOUNDATION_API bool parseTierName(const QString& strName, SimdTier* pOut);

}   // namespace quartz::foundation::simd
