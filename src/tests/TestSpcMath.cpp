// 20260913 ZJH H2 P1：SPC 纯函数。全部用**手算的精确期望值**——SPC 的每个常数都有出处
// （d₂=1.128、I 图 3/d₂=2.660、MR 图 D₄=3.267），用"自洽往返"式的判据照不出常数写错。
// 基准序列刻意选成算出来是整数的那种：X̄=10.0、整体 s=0.2 恰好，便于手工复核。
#include <doctest/doctest.h>
#include "SpcMath.h"
#include <QVector>

using namespace quartz::ui;

namespace {
// 20260913 ZJH 基准序列：8 点，X̄ = 80.0/8 = 10.0；
// MR = 0.2 0.4 0.3 0.2 0.4 0.6 0.3（7 个），ΣMR = 2.4，MR̄ = 2.4/7 = 0.342857142857…
QVector<double> baseSeries() {
    return {10.0, 10.2, 9.8, 10.1, 9.9, 10.3, 9.7, 10.0};
}
}   // namespace

TEST_CASE("SpcMath: I-MR 限线与常数") {
    const SpcLimits lim = computeLimits(baseSeries());
    REQUIRE(lim.bValid);
    CHECK(lim.nPoints == 8);
    CHECK(lim.dCenter == doctest::Approx(10.0));
    CHECK(lim.dMrBar == doctest::Approx(2.4 / 7.0));
    // 20260913 ZJH σ̂ = MR̄/d₂，d₂ = 1.128（n=2 的标准常数）
    CHECK(lim.dSigmaWithin == doctest::Approx((2.4 / 7.0) / 1.128));
    // 20260913 ZJH **常数判据**：2.660 = 3/1.128。这两行在有人把 2.660 写成 2.66 以外的值、
    // 或误用 X-bar/R 的 A₂ 常数时必然失败
    CHECK(lim.dUclI == doctest::Approx(10.0 + 2.660 * (2.4 / 7.0)));
    CHECK(lim.dLclI == doctest::Approx(10.0 - 2.660 * (2.4 / 7.0)));
    CHECK(lim.dUclI == doctest::Approx(10.912));    // 手算值，与上一行互为独立复核
    CHECK(lim.dLclI == doctest::Approx(9.088));
    // 20260913 ZJH MR 图：UCL = D₄·MR̄ = 3.267·MR̄；LCL 在 n=2 时 D₃=0，恒为 0（结构里不单独存）
    CHECK(lim.dUclMr == doctest::Approx(3.267 * (2.4 / 7.0)));
}

TEST_CASE("SpcMath: 点数不足与全同值") {
    // 20260913 ZJH 少于 2 点连一个移动极差都算不出来 → 无效
    CHECK_FALSE(computeLimits(QVector<double>{}).bValid);
    CHECK_FALSE(computeLimits(QVector<double>{5.0}).bValid);
    // 20260913 ZJH 全部点取值相同：MR̄ = 0 → σ̂ = 0，限线退化成一条线。
    // 这种情况**不是错误**（量的是同一个恒定值），但能力指标会除零，故单独标出来：
    // bValid 为真、dSigmaWithin 为 0，由 computeCapability 决定不出 Cp/Cpk
    const SpcLimits lim = computeLimits(QVector<double>{7.0, 7.0, 7.0, 7.0});
    REQUIRE(lim.bValid);
    CHECK(lim.dCenter == doctest::Approx(7.0));
    CHECK(lim.dSigmaWithin == doctest::Approx(0.0));
    CHECK(lim.dUclI == doctest::Approx(7.0));
    CHECK(lim.dLclI == doctest::Approx(7.0));
}

TEST_CASE("SpcMath: 能力指标 Cp/Cpk 用组内 σ、Pp/Ppk 用整体 s") {
    const QVector<double> vec = baseSeries();
    const SpcLimits lim = computeLimits(vec);
    REQUIRE(lim.bValid);
    // 20260913 ZJH 规格 9.0 ~ 11.0，正好以 X̄=10.0 居中
    const SpcCapability cap = computeCapability(vec, lim, 9.0, 11.0);

    CHECK(cap.dMean == doctest::Approx(10.0));
    // 20260913 ZJH 整体样本标准差（n−1 分母）：偏差平方和 = 0.28，/7 = 0.04，开方 = 0.2 **恰好**
    CHECK(cap.dSigmaOverall == doctest::Approx(0.2));

    const double dSigmaW = (2.4 / 7.0) / 1.128;
    REQUIRE(cap.bHasCp);
    CHECK(cap.dCp == doctest::Approx(2.0 / (6.0 * dSigmaW)));
    REQUIRE(cap.bHasCpk);
    CHECK(cap.dCpk == doctest::Approx(1.0 / (3.0 * dSigmaW)));   // 居中时 Cpu = Cpl = Cpk
    // 20260913 ZJH **这两行是 D-7 的判据**：Pp/Ppk 必须用整体 s（0.2）而不是组内 σ̂（≈0.304）。
    // 两者混用时下面两条会算出与 Cp/Cpk 相同的值而失败
    REQUIRE(cap.bHasPp);
    CHECK(cap.dPp == doctest::Approx(2.0 / (6.0 * 0.2)));        // = 1.6667
    REQUIRE(cap.bHasPpk);
    CHECK(cap.dPpk == doctest::Approx(1.0 / (3.0 * 0.2)));       // = 1.6667
    CHECK_FALSE(cap.bOneSided);
}

TEST_CASE("SpcMath: 单边规格、无规格、σ=0 三种边界") {
    const QVector<double> vec = baseSeries();
    const SpcLimits lim = computeLimits(vec);
    const double dSigmaW = (2.4 / 7.0) / 1.128;

    // 20260913 ZJH 只有上限（下限是哨兵 -1e9 = 不限）：Cp 无定义，Cpk 取单边 Cpu
    const SpcCapability capUpper = computeCapability(vec, lim, -1e9, 11.0);
    CHECK_FALSE(capUpper.bHasCp);
    REQUIRE(capUpper.bHasCpk);
    CHECK(capUpper.bOneSided);
    CHECK(capUpper.dCpk == doctest::Approx(1.0 / (3.0 * dSigmaW)));

    // 20260913 ZJH 只有下限：对称地取 Cpl
    const SpcCapability capLower = computeCapability(vec, lim, 9.0, 1e9);
    CHECK_FALSE(capLower.bHasCp);
    REQUIRE(capLower.bHasCpk);
    CHECK(capLower.bOneSided);
    CHECK(capLower.dCpk == doctest::Approx(1.0 / (3.0 * dSigmaW)));

    // 20260913 ZJH 两侧都不限：一个能力指标都出不来（而不是给 0 或无穷大）
    const SpcCapability capNone = computeCapability(vec, lim, -1e9, 1e9);
    CHECK_FALSE(capNone.bHasCp);
    CHECK_FALSE(capNone.bHasCpk);
    CHECK_FALSE(capNone.bHasPp);
    CHECK_FALSE(capNone.bHasPpk);

    // 20260913 ZJH σ=0（全同值）：**不显示**而不是给无穷大（设计 §9）
    const QVector<double> vecFlat{7.0, 7.0, 7.0, 7.0};
    const SpcCapability capFlat = computeCapability(vecFlat, computeLimits(vecFlat), 6.0, 8.0);
    CHECK_FALSE(capFlat.bHasCp);
    CHECK_FALSE(capFlat.bHasCpk);
    CHECK_FALSE(capFlat.bHasPp);
    CHECK_FALSE(capFlat.bHasPpk);
}
