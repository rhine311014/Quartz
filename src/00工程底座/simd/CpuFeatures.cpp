// 20260913 ZJH A4-T2 CPU 档位探测实现。**本文件绝不能带 /arch**（理由见 CpuFeatures.h 顶部）。
#include "CpuFeatures.h"
#include <QByteArray>
#include <QtGlobal>
#if defined(_MSC_VER)
#include <immintrin.h>   // _xgetbv
#include <intrin.h>      // __cpuid / __cpuidex
#endif

namespace quartz::foundation::simd {
namespace {

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
// 20260913 ZJH CPUID 叶 1 的 ECX 位与叶 7 子叶 0 的 EBX 位，位号取自 Intel SDM Vol.2 CPUID 一节。
// 用具名常量而不是裸位号：这些位置错一位就是「在不支持的机器上放行」，而那种错只会在客户现场炸
constexpr unsigned kEcx1_Fma      = 1u << 12;
constexpr unsigned kEcx1_OsXsave  = 1u << 27;   // OS 启用了 XGETBV/XSETBV，是下面读 XCR0 的前提
constexpr unsigned kEcx1_Avx      = 1u << 28;
constexpr unsigned kEbx7_Avx2     = 1u << 5;
constexpr unsigned kEbx7_Avx512F  = 1u << 16;
constexpr unsigned kEbx7_Avx512Dq = 1u << 17;
constexpr unsigned kEbx7_Avx512Bw = 1u << 30;
constexpr unsigned kEbx7_Avx512Vl = 1u << 31;
// XCR0：位 1=XMM、位 2=YMM、位 5=opmask、位 6=ZMM 低半、位 7=ZMM 高半。
// 这几位说的是「操作系统在上下文切换时会不会保存这些寄存器」——CPU 认得指令不等于能用
constexpr unsigned long long kXcr0_YmmSet    = 0x6;    // XMM | YMM
constexpr unsigned long long kXcr0_Avx512Set = 0xE0;   // opmask | ZMM_Hi256 | Hi16_ZMM

SimdTier probe() {
    int arr[4] = {0, 0, 0, 0};
    __cpuid(arr, 0);
    const int nMaxLeaf = arr[0];
    if (nMaxLeaf < 1) return SimdTier::Sse2;
    __cpuid(arr, 1);
    const unsigned nEcx1 = static_cast<unsigned>(arr[2]);
    // 20260913 ZJH 没有 OSXSAVE 就连 _xgetbv 都不能调（那条指令本身会 #UD），必须先挡住
    if (!(nEcx1 & kEcx1_OsXsave) || !(nEcx1 & kEcx1_Avx) || !(nEcx1 & kEcx1_Fma)) return SimdTier::Sse2;
    const unsigned long long nXcr0 = _xgetbv(0);
    if ((nXcr0 & kXcr0_YmmSet) != kXcr0_YmmSet) return SimdTier::Sse2;   // OS 不保存 YMM：AVX 用不了
    if (nMaxLeaf < 7) return SimdTier::Sse2;
    __cpuidex(arr, 7, 0);
    const unsigned nEbx7 = static_cast<unsigned>(arr[1]);
    if (!(nEbx7 & kEbx7_Avx2)) return SimdTier::Sse2;
    // 20260913 ZJH AVX-512 要四个子集齐全才算数：F 是基础，DQ/BW 给 8/16/32/64 位整数运算，
    // VL 让 512 位指令能作用在 128/256 位宽上。缺 VL 的机器上按 512 位宽写的内核跑不了窄尾巴，
    // 与其在运行期挑毛病不如这里直接判它不够格、退回 AVX2
    const bool bAvx512 = (nEbx7 & kEbx7_Avx512F) && (nEbx7 & kEbx7_Avx512Dq)
                         && (nEbx7 & kEbx7_Avx512Bw) && (nEbx7 & kEbx7_Avx512Vl);
    if (bAvx512 && (nXcr0 & kXcr0_Avx512Set) == kXcr0_Avx512Set) return SimdTier::Avx512;
    return SimdTier::Avx2;
}
#else
// 20260913 ZJH 非 x86（将来若要上 ARM）：统一按基线档，内核的标量实现照样正确，只是不快
SimdTier probe() { return SimdTier::Sse2; }
#endif

}   // namespace

const char* tierName(SimdTier tier) {
    switch (tier) {
    case SimdTier::Avx512: return "avx512";
    case SimdTier::Avx2:   return "avx2";
    default:               return "sse2";
    }
}

bool parseTierName(const QString& strName, SimdTier* pOut) {
    const QString s = strName.trimmed().toLower();
    if (s == QLatin1String("sse2"))   { if (pOut) *pOut = SimdTier::Sse2;   return true; }
    if (s == QLatin1String("avx2"))   { if (pOut) *pOut = SimdTier::Avx2;   return true; }
    if (s == QLatin1String("avx512")) { if (pOut) *pOut = SimdTier::Avx512; return true; }
    return false;
}

SimdTier detectedTier() {
    // 20260913 ZJH 函数内静态：C++11 起保证线程安全的一次性初始化，不必自己加锁
    static const SimdTier s_tier = probe();
    return s_tier;
}

SimdTier activeTier() {
    static const SimdTier s_tier = [] {
        const SimdTier detected = detectedTier();
        const QByteArray baEnv = qgetenv("QUARTZ_SIMD");
        if (baEnv.isEmpty()) return detected;
        SimdTier forced = detected;
        if (!parseTierName(QString::fromLatin1(baEnv), &forced)) return detected;   // 写错了就当没写
        // 20260913 ZJH **只允许向下**。填一个本机不支持的档位会被忽略——否则这个环境变量就成了
        // 「在不支持的机器上执行非法指令」的许可证，而它的正当用途（A/B 基准、现场降级、逐档回归）
        // 一个都不需要向上
        return forced < detected ? forced : detected;
    }();
    return s_tier;
}

}   // namespace quartz::foundation::simd
