// 20260913 ZJH H2 P1：SPC 纯函数。全部用**手算的精确期望值**——SPC 的每个常数都有出处
// （d₂=1.128、I 图 3/d₂=2.660、MR 图 D₄=3.267），用"自洽往返"式的判据照不出常数写错。
// 基准序列刻意选成算出来是整数的那种：X̄=10.0、整体 s=0.2 恰好，便于手工复核。
#include "SpcChart.h"   // 20261028 ZJH P3-f：spreadLabelYs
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

// 20260913 ZJH 造一条限线固定的"标尺"：中心 0、σ̂ = 1，于是点的数值直接就是它偏离中心几个 σ，
// 用例里一眼看得出每个点落在哪个区带。computeLimits 是从数据反推限线的，这里要的是反过来——
// 先钉死限线再喂点，才能精确构造"恰好命中/差一点不命中"的序列
SpcLimits rulerLimits() {
    SpcLimits lim;
    lim.bValid = true;
    lim.dCenter = 0.0;
    lim.dSigmaWithin = 1.0;
    lim.dMrBar = 1.128;            // 使 σ̂ = MR̄/d₂ = 1.0 自洽
    lim.dUclI = 3.0;
    lim.dLclI = -3.0;
    lim.dUclMr = 3.267 * 1.128;
    lim.nPoints = 50;
    return lim;
}

bool hasRule(const QVector<SpcRule>& vec, SpcRule r) { return vec.contains(r); }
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

TEST_CASE("SpcMath: 过程偏心时 Ppk 必须用整体均值、小于 Pp，Cpk 仍用基线中心") {
    // 20260913 ZJH 修复项 1 的回归用例。8 点全在 10.5 附近——序列自己的均值恰好是 10.5，
    // 而 limits 的中心故意钉在 10.0（与规格 9.0~11.0 的正中心重合）。
    // 这组数字专门用来"反向钓鱼"：若将来有人把 Pp/Ppk 改回用 limits.dCenter(=10.0) 算，
    // 10.0 正好居中于规格两侧，算出来的 Ppk 会与 Cpk 走到同一个"完美居中"的假象、
    // 且与 Pp 相等——那正是本次要修的 bug 的症状（Pp==Ppk，偏心被基线中心悄悄接住看不见）。
    // 只有正确地用序列自己的均值 10.5（明显偏向 USL 一侧）算，Ppk 才会小于 Pp。
    const QVector<double> vecEccentric{10.4, 10.6, 10.5, 10.5, 10.4, 10.6, 10.5, 10.5};

    // 20260913 ZJH 基线限线直接手搭一个（不从 vecEccentric 反推）：中心 10.0、σ̂ 任取非零值
    // 供 Cp/Cpk 计算，本用例不关心 Cp/Cpk 的具体数字，只关心它们用的是基线中心而不是整体均值
    SpcLimits lim;
    lim.bValid = true;
    lim.dCenter = 10.0;
    lim.dSigmaWithin = 0.1;
    lim.dMrBar = 0.1 * kSpcD2;
    lim.nPoints = 50;

    const SpcCapability cap = computeCapability(vecEccentric, lim, 9.0, 11.0);

    // 20260913 ZJH dMeanOverall 必须是序列自己的均值（10.5），dMean 仍是基线中心（10.0）
    CHECK(cap.dMeanOverall == doctest::Approx(10.5));
    CHECK(cap.dMean == doctest::Approx(10.0));

    // 20260913 ZJH Cpk 用基线中心 10.0 算：规格 9~11 正好以它居中，Cpu=Cpl，故 Cpk==Cp
    // （这是"相对基线、完美居中"，不代表这批数据自己也居中——下面的 Ppk 会戳破这个假象）
    REQUIRE(cap.bHasCp);
    REQUIRE(cap.bHasCpk);
    CHECK(cap.dCpk == doctest::Approx(cap.dCp));

    // 20260913 ZJH 核心判据：Ppk 必须严格小于 Pp。数据自己的均值 10.5 偏向 USL 一侧
    // （离 USL 只有 0.5，离 LSL 有 1.5），Pp/Ppk 若正确地用 dMeanOverall 算，两者必然不等
    REQUIRE(cap.bHasPp);
    REQUIRE(cap.bHasPpk);
    CHECK(cap.dPpk < cap.dPp);

    // 20260913 ZJH 精确值复核：8 点对 10.5 的偏差为 ∓0.1 × 4 次，偏差平方和 = 0.04，
    // /(8−1) 再开方就是整体 s；Ppk = min(USL−均值, 均值−LSL)/(3s) = min(0.5,1.5)/(3s)
    const double dSigmaOverall = std::sqrt(0.04 / 7.0);
    CHECK(cap.dSigmaOverall == doctest::Approx(dSigmaOverall));
    CHECK(cap.dPp == doctest::Approx(2.0 / (6.0 * dSigmaOverall)));
    CHECK(cap.dPpk == doctest::Approx(0.5 / (3.0 * dSigmaOverall)));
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

TEST_CASE("SpcMath: 判异规则 ①②③⑤ 各有恰好命中与差一点不命中") {
    const SpcLimits lim = rulerLimits();
    const quint32 nAll = 0xFFFFFFFFu;

    // ① 超 3σ：3.0 是限线本身（不算超），3.01 才算
    CHECK_FALSE(hasRule(evaluateRules({0.0, 3.0}, lim, nAll), SpcRule::R1Beyond3Sigma));
    CHECK(hasRule(evaluateRules({0.0, 3.01}, lim, nAll), SpcRule::R1Beyond3Sigma));
    CHECK(hasRule(evaluateRules({0.0, -3.01}, lim, nAll), SpcRule::R1Beyond3Sigma));

    // ② 连续 9 点同侧：8 点不报，第 9 点报。值取 0.5σ，绝不会触发别的规则
    QVector<double> vecEight(8, 0.5);
    CHECK_FALSE(hasRule(evaluateRules(vecEight, lim, nAll), SpcRule::R2NineSameSide));
    QVector<double> vecNine(9, 0.5);
    CHECK(hasRule(evaluateRules(vecNine, lim, nAll), SpcRule::R2NineSameSide));
    // 20260913 ZJH 正好落在中心线上的点**不算任何一侧**，会打断连续计数
    QVector<double> vecBroken(9, 0.5);
    vecBroken[4] = 0.0;
    CHECK_FALSE(hasRule(evaluateRules(vecBroken, lim, nAll), SpcRule::R2NineSameSide));

    // ③ 连续 6 点单调：5 点不报，6 点报；相等**不算**递增
    CHECK_FALSE(hasRule(evaluateRules({0.1, 0.2, 0.3, 0.4, 0.5}, lim, nAll), SpcRule::R3SixTrend));
    CHECK(hasRule(evaluateRules({0.1, 0.2, 0.3, 0.4, 0.5, 0.6}, lim, nAll), SpcRule::R3SixTrend));
    CHECK(hasRule(evaluateRules({0.6, 0.5, 0.4, 0.3, 0.2, 0.1}, lim, nAll), SpcRule::R3SixTrend));
    CHECK_FALSE(hasRule(evaluateRules({0.1, 0.2, 0.3, 0.3, 0.4, 0.5}, lim, nAll), SpcRule::R3SixTrend));

    // ⑤ 连续 3 点中 2 点超同侧 2σ：末点必须是其中之一，否则这条规则会在无关的点上反复报
    CHECK(hasRule(evaluateRules({2.5, 0.1, 2.6}, lim, nAll), SpcRule::R5TwoOfThree));
    CHECK_FALSE(hasRule(evaluateRules({2.5, 2.6, 0.1}, lim, nAll), SpcRule::R5TwoOfThree));
    // 20260913 ZJH 一上一下不算：规则要求**同侧**
    CHECK_FALSE(hasRule(evaluateRules({2.5, 0.1, -2.6}, lim, nAll), SpcRule::R5TwoOfThree));
}

TEST_CASE("SpcMath: 缺省只开四条，其余四条实现但默认关") {
    const SpcLimits lim = rulerLimits();
    // 20260913 ZJH ⑦ 连续 15 点全在 ±1σ 内：全开时报，缺省掩码下不报（设计 D-4：
    // 八条全开误报率叠加到约每 90 点一次，操作员会被淹没）
    const QVector<double> vecFifteen(15, 0.2);
    CHECK(hasRule(evaluateRules(vecFifteen, lim, 0xFFFFFFFFu), SpcRule::R7FifteenInC));
    CHECK_FALSE(hasRule(evaluateRules(vecFifteen, lim, kSpcDefaultRuleMask), SpcRule::R7FifteenInC));
    // 20260913 ZJH 缺省掩码恰好是 ①②③⑤ 四条
    CHECK(kSpcDefaultRuleMask == (spcRuleBit(SpcRule::R1Beyond3Sigma) | spcRuleBit(SpcRule::R2NineSameSide)
                                  | spcRuleBit(SpcRule::R3SixTrend) | spcRuleBit(SpcRule::R5TwoOfThree)));
    // 20260913 ZJH 每条规则都要有中文名，界面直接显示（顶栏提示要说清命中的是哪一条）
    CHECK_FALSE(spcRuleName(SpcRule::R1Beyond3Sigma).isEmpty());
    CHECK_FALSE(spcRuleName(SpcRule::R8EightOutC).isEmpty());
    // 20260913 ZJH 限线无效时一条都不报（基线还没冻结就报警是假警）
    SpcLimits invalid;
    CHECK(evaluateRules({10.0, -10.0}, invalid, 0xFFFFFFFFu).isEmpty());
}

TEST_CASE("SpcMath: 判异规则 ④⑥⑧ 各有恰好命中与差一个点不命中") {
    const SpcLimits lim = rulerLimits();
    const quint32 nAll = 0xFFFFFFFFu;

    // ④ 连续 14 点上下交替：13 点不报，14 点报；相等打断交替
    // 20260913 ZJH 交替序列 13 个：1, -1, 1, -1, 1, -1, 1, -1, 1, -1, 1, -1, 1
    QVector<double> vecAlt13;
    for (int i = 0; i < 13; ++i) vecAlt13.push_back(i % 2 == 0 ? 1.0 : -1.0);
    CHECK_FALSE(hasRule(evaluateRules(vecAlt13, lim, nAll), SpcRule::R4FourteenAlternating));

    // 20260913 ZJH 交替序列 14 个：多加一个 -1，形成完整 14 点交替
    QVector<double> vecAlt14 = vecAlt13;
    vecAlt14.push_back(-1.0);
    CHECK(hasRule(evaluateRules(vecAlt14, lim, nAll), SpcRule::R4FourteenAlternating));

    // 20260913 ZJH 相等打断：14 个点但中间有两个相等则不算交替
    QVector<double> vecAltBroken = vecAlt14;
    vecAltBroken[7] = vecAltBroken[6];   // 20260913 ZJH 位置 6 和 7 相等，打断交替
    CHECK_FALSE(hasRule(evaluateRules(vecAltBroken, lim, nAll), SpcRule::R4FourteenAlternating));

    // ⑥ 连续 5 点中 4 点超同侧 1σ，末点必须是越界点
    // 20260913 ZJH 最后 5 个点中，只有 3 个超 1σ（末点 1.5 也超）：{0.2, 1.2, 0.3, 1.3, 1.5}
    CHECK_FALSE(hasRule(evaluateRules({0.2, 1.2, 0.3, 1.3, 1.5}, lim, nAll), SpcRule::R6FourOfFive));

    // 20260913 ZJH 最后 5 个点中，4 个超 1σ 上侧，末点 1.4 也超：{0.2, 1.2, 1.3, 1.4, 1.5}
    CHECK(hasRule(evaluateRules({0.2, 1.2, 1.3, 1.4, 1.5}, lim, nAll), SpcRule::R6FourOfFive));

    // 20260913 ZJH 末点不超 1σ 的反例：4 个点超但末点无关（0.5 在 1σ 内）：{1.2, 1.3, 1.4, 1.5, 0.5}
    CHECK_FALSE(hasRule(evaluateRules({1.2, 1.3, 1.4, 1.5, 0.5}, lim, nAll), SpcRule::R6FourOfFive));

    // ⑧ 连续 8 点全在 ±1σ 外：7 点不报，8 点报；中间插入 1σ 内的点则打断
    // 20260913 ZJH 最后 7 个点都超 1σ（交替上下，但都在外）：1.5, -1.5, 1.5, -1.5, 1.5, -1.5, 1.5
    QVector<double> vecOut7;
    for (int i = 0; i < 7; ++i) vecOut7.push_back(i % 2 == 0 ? 1.5 : -1.5);
    CHECK_FALSE(hasRule(evaluateRules(vecOut7, lim, nAll), SpcRule::R8EightOutC));

    // 20260913 ZJH 8 个点都超 1σ：多加一个 -1.5
    QVector<double> vecOut8 = vecOut7;
    vecOut8.push_back(-1.5);
    CHECK(hasRule(evaluateRules(vecOut8, lim, nAll), SpcRule::R8EightOutC));

    // 20260913 ZJH 打断的反例：8 个点但最后一个在 1σ 内（0.5）
    QVector<double> vecOutBroken = vecOut7;
    vecOutBroken.push_back(0.5);   // 20260913 ZJH 0.5 在 ±1σ 内，打断规则
    CHECK_FALSE(hasRule(evaluateRules(vecOutBroken, lim, nAll), SpcRule::R8EightOutC));
}

// 20261028 ZJH P3-f（审核 V16）：UCL / CL / LCL 靠得很近时标签不互压——相邻至少一行字高，且都在图里
TEST_CASE("P3-f SPC labels: close limit labels are spread one line apart and stay inside the chart") {
    using quartz::ui::spreadLabelYs;
    const QVector<double> vec = spreadLabelYs({50.0, 52.0, 55.0}, 14.0, 0.0, 200.0);
    REQUIRE(vec.size() == 3);
    CHECK(vec[1] - vec[0] >= 14.0);
    CHECK(vec[2] - vec[1] >= 14.0);
    CHECK(vec[0] == doctest::Approx(50.0));   // 20261028 ZJH 第一个不动
    const QVector<double> vecBottom = spreadLabelYs({190.0, 195.0, 198.0}, 14.0, 0.0, 200.0);
    CHECK(vecBottom.last() <= 200.0 - 7.0);   // 20261028 ZJH 推出了底：整串往上收
    CHECK(vecBottom[2] - vecBottom[1] >= 14.0);
    CHECK(vecBottom[1] - vecBottom[0] >= 14.0);
    const QVector<double> vecFar = spreadLabelYs({20.0, 100.0}, 14.0, 0.0, 200.0);
    CHECK(vecFar == QVector<double>{20.0, 100.0});   // 20261028 ZJH 离得远：原样
}


// 20261028 ZJH P3-z（设计 §6「UCL / CL / LCL 标签挪到右端并避让」）：版面——标签列在绘图区右边、隔一道空，整列落在右半边；左边只留一点边
TEST_CASE("P3-z SPC layout: the limit label column sits at the right end, right of the plot") {
    using quartz::ui::spcChartLayout;
    const QRectF rcWidget(0, 0, 320, 140);   // 20261028 ZJH sizeHint 那么大
    const auto lay = spcChartLayout(rcWidget);
    CHECK(lay.rectLabelCol.left() > rcWidget.center().x());          // 20261028 ZJH 标签列在右半边
    CHECK(lay.rectLabelCol.right() <= rcWidget.right() + 1.0);        // 20261028 ZJH 不出控件
    CHECK(lay.rectPlot.right() < lay.rectLabelCol.left());            // 20261028 ZJH 限线画到绘图区右缘为止，不压标签
    CHECK(lay.rectPlot.left() < 10.0);                                // 20261028 ZJH 左边不再留 38 px 的标签列
    CHECK(lay.rectLabelCol.width() >= 30.0);                          // 20261028 ZJH 放得下「UCL」
    CHECK(lay.rectPlot.height() > 0.0);                               // 20261028 ZJH 绘图区有高度
}
