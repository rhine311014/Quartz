// 20260913 ZJH A4-T2 CPU 档位探测实现。**本文件绝不能带 /arch**（理由见 CpuFeatures.h 顶部）。
#include "CpuFeatures.h"
#include <QByteArray>
#include <QtGlobal>
#if defined(_MSC_VER)    // 20261031 ZJH MSVC：引入 _xgetbv 与 __cpuid 所在的内建函数头
#include <immintrin.h>   // _xgetbv
#include <intrin.h>      // __cpuid / __cpuidex
#endif

namespace quartz::foundation::simd {
namespace {

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))  // 20261031 ZJH MSVC 编 x86 或 x64：真做 CPUID 探测
// 20260913 ZJH CPUID 叶 1 的 ECX 位与叶 7 子叶 0 的 EBX 位，位号取自 Intel SDM Vol.2 CPUID 一节。
// 用具名常量而不是裸位号：这些位置错一位就是「在不支持的机器上放行」，而那种错只会在客户现场炸
constexpr unsigned kEcx1_Fma      = 1u << 12;   // 20261031 ZJH 叶 1 ECX：FMA
constexpr unsigned kEcx1_OsXsave  = 1u << 27;   // OS 启用了 XGETBV/XSETBV，是下面读 XCR0 的前提
constexpr unsigned kEcx1_Avx      = 1u << 28;   // 20261031 ZJH 叶 1 ECX：CPU 认得 AVX
constexpr unsigned kEbx7_Avx2     = 1u << 5;    // 20261031 ZJH 叶 7 EBX：AVX2
constexpr unsigned kEbx7_Avx512F  = 1u << 16;   // 20261031 ZJH 叶 7 EBX：AVX-512 基础子集 F
constexpr unsigned kEbx7_Avx512Dq = 1u << 17;   // 20261031 ZJH 叶 7 EBX：AVX-512 DQ
constexpr unsigned kEbx7_Avx512Bw = 1u << 30;   // 20261031 ZJH 叶 7 EBX：AVX-512 BW
constexpr unsigned kEbx7_Avx512Vl = 1u << 31;   // 20261031 ZJH 叶 7 EBX：AVX-512 VL
// XCR0：位 1=XMM、位 2=YMM、位 5=opmask、位 6=ZMM 低半、位 7=ZMM 高半。
// 这几位说的是「操作系统在上下文切换时会不会保存这些寄存器」——CPU 认得指令不等于能用
constexpr unsigned long long kXcr0_YmmSet    = 0x6;    // XMM | YMM
constexpr unsigned long long kXcr0_Avx512Set = 0xE0;   // opmask | ZMM_Hi256 | Hi16_ZMM

// 20261031 ZJH 实际探测：按 CPUID 与 XCR0 判本机能用的最高档
SimdTier probe() {
    int arr[4] = {0, 0, 0, 0};  // 20261031 ZJH CPUID 交回的 EAX、EBX、ECX、EDX
    __cpuid(arr, 0);            // 20261031 ZJH 叶 0：问 CPU 支持的最大叶号
    const int nMaxLeaf = arr[0];  // 20261031 ZJH 最大叶号
    if (nMaxLeaf < 1) return SimdTier::Sse2;  // 20261031 ZJH 连叶 1 都没有：只能用基线档
    __cpuid(arr, 1);              // 20261031 ZJH 叶 1：基本特性位
    const unsigned nEcx1 = static_cast<unsigned>(arr[2]);  // 20261031 ZJH 叶 1 的 ECX：OSXSAVE、AVX、FMA 等位
    // 20260913 ZJH 没有 OSXSAVE 就连 _xgetbv 都不能调（那条指令本身会 #UD），必须先挡住
    if (!(nEcx1 & kEcx1_OsXsave) || !(nEcx1 & kEcx1_Avx) || !(nEcx1 & kEcx1_Fma)) return SimdTier::Sse2;
    const unsigned long long nXcr0 = _xgetbv(0);           // 20261031 ZJH 读 XCR0：操作系统接管了哪些寄存器
    if ((nXcr0 & kXcr0_YmmSet) != kXcr0_YmmSet) return SimdTier::Sse2;   // OS 不保存 YMM：AVX 用不了
    if (nMaxLeaf < 7) return SimdTier::Sse2;               // 20261031 ZJH 没有叶 7：查不了 AVX2，按基线档
    __cpuidex(arr, 7, 0);  // 20261031 ZJH 叶 7 子叶 0：扩展特性位
    const unsigned nEbx7 = static_cast<unsigned>(arr[1]);  // 20261031 ZJH 叶 7 的 EBX：AVX2 与 AVX-512 各子集
    if (!(nEbx7 & kEbx7_Avx2)) return SimdTier::Sse2;      // 20261031 ZJH 不支持 AVX2：按基线档
    // 20260913 ZJH AVX-512 要四个子集齐全才算数：F 是基础，DQ/BW 给 8/16/32/64 位整数运算，
    // VL 让 512 位指令能作用在 128/256 位宽上。缺 VL 的机器上按 512 位宽写的内核跑不了窄尾巴，
    // 与其在运行期挑毛病不如这里直接判它不够格、退回 AVX2
    const bool bAvx512 = (nEbx7 & kEbx7_Avx512F) && (nEbx7 & kEbx7_Avx512Dq)
                         && (nEbx7 & kEbx7_Avx512Bw) && (nEbx7 & kEbx7_Avx512Vl);
    // 20261031 ZJH 四个子集齐全、且 OS 接管了 opmask 与 ZMM：用 AVX-512 档
    if (bAvx512 && (nXcr0 & kXcr0_Avx512Set) == kXcr0_Avx512Set) return SimdTier::Avx512;
    return SimdTier::Avx2;  // 20261031 ZJH 其余情况：AVX2 档
}
#else                       // 20261031 ZJH 非 MSVC 或非 x86 平台
// 20260913 ZJH 非 x86（将来若要上 ARM）：统一按基线档，内核的标量实现照样正确，只是不快
SimdTier probe() { return SimdTier::Sse2; }
#endif

}   // namespace

// 20261031 ZJH 档位的名字，日志与诊断用
const char* tierName(SimdTier tier) {
    // 20261031 ZJH 按档位取名字，认不得的值都叫 sse2
    switch (tier) {
    case SimdTier::Avx512: return "avx512";  // 20261031 ZJH AVX-512 档
    case SimdTier::Avx2:   return "avx2";    // 20261031 ZJH AVX2 档
    default:               return "sse2";    // 20261031 ZJH 基线档（含认不得的值）
    }
}

// 20261031 ZJH 把档位名解析成档位，认不得返回假且不动 pOut
bool parseTierName(const QString& strName, SimdTier* pOut) {
    const QString s = strName.trimmed().toLower();  // 20261031 ZJH 大小写、首尾空白不计
    if (s == QLatin1String("sse2"))   { if (pOut) *pOut = SimdTier::Sse2;   return true; }  // 20261031 ZJH 基线档
    if (s == QLatin1String("avx2"))   { if (pOut) *pOut = SimdTier::Avx2;   return true; }  // 20261031 ZJH AVX2 档
    if (s == QLatin1String("avx512")) { if (pOut) *pOut = SimdTier::Avx512; return true; }  // 20261031 ZJH AVX-512 档
    return false;  // 20261031 ZJH 认不得
}

// 20261031 ZJH 纯探测结果，不受环境变量影响，只探测一次
SimdTier detectedTier() {
    // 20260913 ZJH 函数内静态：C++11 起保证线程安全的一次性初始化，不必自己加锁
    static const SimdTier s_tier = probe();
    return s_tier;  // 20261031 ZJH 返回缓存的探测结果
}

// 20261031 ZJH 实际启用的档位：探测结果，可被环境变量 QUARTZ_SIMD 向下强制
SimdTier activeTier() {
    // 20261031 ZJH 函数内静态：首次调用时算一次，之后都返回它
    static const SimdTier s_tier = [] {
        const SimdTier detected = detectedTier();  // 20261031 ZJH 本机实际支持的最高档
        const QByteArray baEnv = qgetenv("QUARTZ_SIMD");  // 20261031 ZJH 读环境变量 QUARTZ_SIMD
        if (baEnv.isEmpty()) return detected;             // 20261031 ZJH 没设：用探测结果
        SimdTier forced = detected;                       // 20261031 ZJH 解析结果的落点，解析失败时保持探测值
        if (!parseTierName(QString::fromLatin1(baEnv), &forced)) return detected;   // 写错了就当没写
        // 20260913 ZJH **只允许向下**。填一个本机不支持的档位会被忽略——否则这个环境变量就成了
        // 「在不支持的机器上执行非法指令」的许可证，而它的正当用途（A/B 基准、现场降级、逐档回归）
        // 一个都不需要向上
        return forced < detected ? forced : detected;
    }();
    return s_tier;  // 20261031 ZJH 返回缓存的启用档位
}

}   // namespace quartz::foundation::simd
