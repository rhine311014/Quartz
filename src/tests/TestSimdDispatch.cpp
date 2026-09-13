// 20260913 ZJH A4-T2/T3：SIMD 三档运行时分发的回归保护。
//
// 这套机制要保证的事只有两条，用例逐条对应：
//   ① **同一个二进制在 i5 到 i9 全系都能跑**——三档的表必须全部可取、函数指针全部非空。
//      本机跑不到的档位（比如 12–14 代消费级没有 AVX-512）仍然要能**取到表并调用**：
//      表本身是普通数据，取它不执行任何宽指令；真正会崩的是"在不支持的机器上调用那一档的内核"，
//      所以下面的逐档调用只对 `detectedTier()` 允许的档位做（见 kMaxTier 处的说明）。
//   ② **三档算出来的结果完全一致**——本批内核全用整数累加，加法可结合，所以判据是**逐位相等**，
//      不是近似相等。这是有意的选型：浮点归约的加法顺序随向量宽度而变，只能给容差，
//      而容差判据挡不住真正的实现错误（少加一个元素、尾巴处理漏一位，都可能落在容差内）。
//
// 还守两条边界：空输入与空指针必须返回零而不是未定义行为；非 4 倍数长度的"尾巴"必须算对
//（内核主循环按 4 路展开，尾巴是最容易写漏的地方）。
#include <doctest/doctest.h>
#include "CpuFeatures.h"
#include "Kernels.h"
#include <QString>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

using namespace quartz::foundation::simd;

namespace {
// 20260913 ZJH 与内核完全独立的参考实现：最朴素的单累加器循环。
// 刻意不复用内核那份 4 路展开的写法——若两边共用同一段代码，用例就只能证明"它和自己一致"
struct RefSumSq { std::uint64_t nSum = 0, nSumSq = 0; };
RefSumSq referenceSumSq(const std::vector<std::uint8_t>& vec) {
    RefSumSq r;
    for (std::uint8_t v : vec) {
        r.nSum += v;
        r.nSumSq += static_cast<std::uint64_t>(v) * v;
    }
    return r;
}
std::vector<std::uint8_t> makeData(std::size_t n, unsigned nSeed) {
    std::vector<std::uint8_t> vec(n);
    std::mt19937 rng(nSeed);
    std::uniform_int_distribution<int> dist(0, 255);
    for (std::size_t i = 0; i < n; ++i) vec[i] = static_cast<std::uint8_t>(dist(rng));
    return vec;
}
}   // namespace

TEST_CASE("SIMD 分发 A4: 档位探测自洽、环境变量只能向下、三档表齐全") {
    const SimdTier detected = detectedTier();
    const SimdTier active = activeTier();
    // 20260913 ZJH doctest 的日志流把 const char* 按指针打印，转成 std::string 才看得到字面内容
    INFO("本机探测档位=" << std::string(tierName(detected)) << " 生效档位=" << std::string(tierName(active)));
    // 探测档位必须落在三档之内（枚举有序，Sse2 是保底、Avx512 是上限）
    CHECK(detected >= SimdTier::Sse2);
    CHECK(detected <= SimdTier::Avx512);
    // 生效档位**绝不能高于**探测档位——高于就意味着会在不支持的机器上执行宽指令。
    // 这是整套机制里最要命的一条不变量，所以放在第一条
    CHECK(active <= detected);
    // 档位名与解析互为逆运算（诊断页与 QUARTZ_SIMD 都靠这一对）
    for (SimdTier t : {SimdTier::Sse2, SimdTier::Avx2, SimdTier::Avx512}) {
        SimdTier parsed = SimdTier::Sse2;
        REQUIRE(parseTierName(QString::fromLatin1(tierName(t)), &parsed));
        CHECK(parsed == t);
    }
    // 大小写与空白都要认（现场手敲环境变量不会那么规整）；写错的串必须拒绝而不是当成某一档
    SimdTier tmp = SimdTier::Sse2;
    CHECK(parseTierName(QStringLiteral("  AVX2 "), &tmp));
    CHECK(tmp == SimdTier::Avx2);
    CHECK_FALSE(parseTierName(QStringLiteral("avx3"), &tmp));
    CHECK_FALSE(parseTierName(QString(), &tmp));

    // 三档的表都要能取到，且函数指针全部非空——表里少填一个就是空指针调用。
    // 取表本身不执行任何宽指令（表是普通数据），所以本机不支持的档位也照样要能取
    for (const KernelTable* p : {&tableSse2(), &tableAvx2(), &tableAvx512()}) {
        REQUIRE(p->pfnSumSqU8 != nullptr);
        REQUIRE(p->pfnAccumulateU8 != nullptr);   // 20260913 ZJH M6a 帧平均：表里少填一个就是空指针调用
        REQUIRE(p->pfnAverageToU8 != nullptr);
        CHECK(QString::fromLatin1(p->szTier).isEmpty() == false);
    }
    CHECK(QString::fromLatin1(tableSse2().szTier) == QStringLiteral("sse2"));
    CHECK(QString::fromLatin1(tableAvx2().szTier) == QStringLiteral("avx2"));
    CHECK(QString::fromLatin1(tableAvx512().szTier) == QStringLiteral("avx512"));
    // 生效的那张表必须就是 activeTier() 对应的那一张（分发绑对了没有）
    CHECK(QString::fromLatin1(kernels().szTier) == QString::fromLatin1(tierName(active)));
}

TEST_CASE("SIMD 分发 A4: 三档内核结果逐位一致，并与独立参考实现相等") {
    // 20260913 ZJH 只调用**本机确实支持**的档位。在 12–14 代消费级这类没有 AVX-512 的机器上，
    // 调 tableAvx512() 里的函数会执行 VEX/EVEX 编码的指令而当场 #UD——那不是本用例要测的东西，
    // 也不该让一台正常机器上的回归跑挂。跑不到的档位由「表齐全」那条用例覆盖（取表不执行宽指令）
    const SimdTier kMaxTier = detectedTier();
    std::vector<const KernelTable*> vecTables{&tableSse2()};
    if (kMaxTier >= SimdTier::Avx2) vecTables.push_back(&tableAvx2());
    if (kMaxTier >= SimdTier::Avx512) vecTables.push_back(&tableAvx512());
    INFO("本机可跑档位数=" << vecTables.size() << "（探测=" << std::string(tierName(kMaxTier)) << "）");
    REQUIRE(vecTables.size() >= 1);   // SSE2 永远在

    // 长度刻意覆盖 4 路展开的各种尾巴（0/1/2/3 余数）与若干量级，包括一个大到能看出向量化差异的。
    // 用具名数组而不是 range-for 的初始化列表：混了 size_t 与 int 字面量时 `auto&&` 推不出统一类型（C3535）
    static const std::size_t kLens[] = {0, 1, 2, 3, 4, 5, 7, 15, 16, 17, 63, 64, 65, 1000, 1001, 1000003};
    for (std::size_t n : kLens) {
        const std::vector<std::uint8_t> vec = makeData(n, static_cast<unsigned>(n) + 1u);
        const RefSumSq ref = referenceSumSq(vec);
        const std::uint8_t* pData = vec.empty() ? nullptr : vec.data();
        for (const KernelTable* pT : vecTables) {
            const SumSq got = pT->pfnSumSqU8(pData, n);
            INFO("n=" << n << " 档位=" << std::string(pT->szTier)
                 << " 得到 sum=" << got.nSum << " sumSq=" << got.nSumSq
                 << " 参考 sum=" << ref.nSum << " sumSq=" << ref.nSumSq);
            // 逐位相等，不是近似——整数加法可结合，任何加法顺序结果都一样
            CHECK(got.nSum == ref.nSum);
            CHECK(got.nSumSq == ref.nSumSq);
        }
    }

    // 边界：空指针与零长度都要返回零，不能是未定义行为（生产上「ROI 面积为 0」是会发生的）
    for (const KernelTable* pT : vecTables) {
        const SumSq z1 = pT->pfnSumSqU8(nullptr, 0);
        const SumSq z2 = pT->pfnSumSqU8(nullptr, 123);   // 指针为空时长度必须被忽略
        CHECK(z1.nSum == 0u); CHECK(z1.nSumSq == 0u);
        CHECK(z2.nSum == 0u); CHECK(z2.nSumSq == 0u);
    }

    // 全 255 的缓冲：把平方和推到该长度下的最大值，验算不溢出也不截断
    {
        const std::size_t n = 4096;
        const std::vector<std::uint8_t> vec(n, 255);
        for (const KernelTable* pT : vecTables) {
            const SumSq got = pT->pfnSumSqU8(vec.data(), n);
            CHECK(got.nSum == static_cast<std::uint64_t>(255) * n);
            CHECK(got.nSumSq == static_cast<std::uint64_t>(255) * 255 * n);
        }
    }

    // 便捷入口 sumSqU8() 与「生效那张表」必须给出同一个答案（这是生产代码真正会调的那条路）
    {
        const std::vector<std::uint8_t> vec = makeData(9999, 77);
        const SumSq viaTable = kernels().pfnSumSqU8(vec.data(), vec.size());
        const SumSq viaHelper = sumSqU8(vec.data(), vec.size());
        CHECK(viaHelper.nSum == viaTable.nSum);
        CHECK(viaHelper.nSumSq == viaTable.nSumSq);
    }
}

// 20260913 ZJH M6a 帧平均的两个内核。判据与 sumSqU8 同一套（三档逐位相等 + 与独立参考实现相等），
// 另外多守两条它们特有的约定：
//   · 取回时**四舍五入**而不是截断——截断会让平均值系统性偏小最多 1 个灰度，对亚像素边缘定位
//     那就是实打实的偏置（A2-T4 追的那类系统偏差正是这个量级）；
//   · nFrames=0 与空指针都要是良性的空操作，不能是未定义行为（现场「还没攒够帧就取图」会走到）。
TEST_CASE("SIMD 分发 A4/M6a: 帧平均两个内核三档逐位一致、四舍五入、边界良性") {
    const SimdTier kMaxTier = detectedTier();
    std::vector<const KernelTable*> vecTables{&tableSse2()};
    if (kMaxTier >= SimdTier::Avx2) vecTables.push_back(&tableAvx2());
    if (kMaxTier >= SimdTier::Avx512) vecTables.push_back(&tableAvx512());

    static const std::size_t kLens[] = {0, 1, 3, 7, 16, 17, 63, 64, 65, 1000, 100003};
    for (std::size_t n : kLens) {
        for (std::uint32_t nFrames : {1u, 2u, 3u, 8u, 17u}) {
            // 参考实现：与内核完全独立的朴素循环
            std::vector<std::uint32_t> vecRefAcc(n, 0u);
            std::vector<std::uint8_t> vecRefDst(n, 0u);
            std::vector<std::vector<std::uint8_t>> vecFrames;
            for (std::uint32_t k = 0; k < nFrames; ++k) vecFrames.push_back(makeData(n, static_cast<unsigned>(n * 31 + k)));
            for (const auto& fr : vecFrames)
                for (std::size_t i = 0; i < n; ++i) vecRefAcc[i] += fr[i];
            for (std::size_t i = 0; i < n; ++i)
                vecRefDst[i] = static_cast<std::uint8_t>((vecRefAcc[i] + nFrames / 2) / nFrames);

            for (const KernelTable* pT : vecTables) {
                std::vector<std::uint32_t> vecAcc(n, 0u);
                for (const auto& fr : vecFrames)
                    pT->pfnAccumulateU8(vecAcc.empty() ? nullptr : vecAcc.data(), fr.empty() ? nullptr : fr.data(), n);
                std::vector<std::uint8_t> vecDst(n, 0u);
                pT->pfnAverageToU8(vecDst.empty() ? nullptr : vecDst.data(), vecAcc.empty() ? nullptr : vecAcc.data(), n, nFrames);
                INFO("n=" << n << " frames=" << nFrames << " 档位=" << std::string(pT->szTier));
                CHECK(vecAcc == vecRefAcc);
                CHECK(vecDst == vecRefDst);
            }
        }
    }

    // 四舍五入而不是截断：累加值 5、3 帧 ⇒ (5+1)/3 = 2（截断会给 1）
    for (const KernelTable* pT : vecTables) {
        const std::vector<std::uint32_t> vecAcc{5u, 4u, 3u, 0u};
        std::vector<std::uint8_t> vecDst(4, 0u);
        pT->pfnAverageToU8(vecDst.data(), vecAcc.data(), 4, 3u);
        CHECK(vecDst[0] == 2);   // 5/3 = 1.67 → 2
        CHECK(vecDst[1] == 1);   // 4/3 = 1.33 → 1
        CHECK(vecDst[2] == 1);   // 3/3 = 1.00 → 1
        CHECK(vecDst[3] == 0);
    }

    // 边界：空指针、零长度、零帧数都必须是良性空操作
    for (const KernelTable* pT : vecTables) {
        pT->pfnAccumulateU8(nullptr, nullptr, 0);
        pT->pfnAccumulateU8(nullptr, nullptr, 123);
        pT->pfnAverageToU8(nullptr, nullptr, 0, 1);
        std::vector<std::uint32_t> vecAcc{9u, 9u};
        std::vector<std::uint8_t> vecDst{7u, 7u};
        pT->pfnAverageToU8(vecDst.data(), vecAcc.data(), 2, 0u);   // 零帧 ⇒ 整幅置 0
        CHECK(vecDst[0] == 0);
        CHECK(vecDst[1] == 0);
    }

    // 便捷入口与生效那张表一致（生产代码走的是这条）
    {
        const std::vector<std::uint8_t> vec = makeData(777, 5);
        std::vector<std::uint32_t> a1(777, 0u), a2(777, 0u);
        kernels().pfnAccumulateU8(a1.data(), vec.data(), 777);
        accumulateU8(a2.data(), vec.data(), 777);
        CHECK(a1 == a2);
    }
}
