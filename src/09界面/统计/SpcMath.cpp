// 20260913 ZJH H2 P1：SPC 纯算术的实现。见 SpcMath.h 头注说明这一层为什么要单独存在。
#include "SpcMath.h"
#include <cmath>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

SpcLimits computeLimits(const QVector<double>& vecValues) {
    SpcLimits out;
    const int nCount = static_cast<int>(vecValues.size());
    if (nCount < 2) return out;      // 20260913 ZJH 少于 2 点没有移动极差，限线无从谈起

    double dSum = 0.0;
    for (double dV : vecValues) dSum += dV;
    out.dCenter = dSum / nCount;

    // 20260913 ZJH 移动极差：相邻两点差的绝对值，共 nCount-1 个
    double dMrSum = 0.0;
    for (int i = 1; i < nCount; ++i) dMrSum += std::fabs(vecValues[i] - vecValues[i - 1]);
    out.dMrBar = dMrSum / (nCount - 1);

    out.dSigmaWithin = out.dMrBar / kSpcD2;
    // 20260913 ZJH 用 kSpcA2I·MR̄ 而不是 3·σ̂：两者数学上等价（2.660 = 3/1.128），
    // 但前者与教科书和现场表格的写法一致，评审对得上
    out.dUclI = out.dCenter + kSpcA2I * out.dMrBar;
    out.dLclI = out.dCenter - kSpcA2I * out.dMrBar;
    out.dUclMr = kSpcD4 * out.dMrBar;
    out.nPoints = nCount;
    out.bValid = true;
    return out;
}

bool specUnlimited(double d) { return d <= -1e9 || d >= 1e9; }

SpcCapability computeCapability(const QVector<double>& vecValues, const SpcLimits& limits,
                                double dLsl, double dUsl) {
    SpcCapability out;
    const int nCount = static_cast<int>(vecValues.size());
    if (nCount < 2 || !limits.bValid) return out;

    // 20260913 ZJH 复审修复轮 2（修复项 1）：dMean 是**基线中心线**，只给 Cp/Cpk 用；
    // dMeanOverall 是这批数据自己的均值，只给 Pp/Ppk 用。此前两组都用 dMean，过程偏心时
    // Pp 与 Ppk 会算出同一个值（骗人的"完美居中"），看不出 Ppk 相对 Cpk 存在的意义
    out.dMean = limits.dCenter;
    double dSumOverall = 0.0;
    for (double dV : vecValues) dSumOverall += dV;
    out.dMeanOverall = dSumOverall / nCount;

    // 20260913 ZJH 整体样本标准差，n−1 分母（样本而非总体：我们看到的是过程的一个样本）。
    // 离差相对 dMeanOverall——这批数据自己的均值——而不是基线中心：σ 要回答"这批数据自己
    // 离散成什么样"，参照点就必须是"这批数据自己的"中心，否则偏心时离差会对着一个偏的点量，
    // 把 σ 算大，再把 Ppk 的偏心信号冲淡掉
    double dSumSq = 0.0;
    for (double dV : vecValues) {
        const double dDelta = dV - out.dMeanOverall;
        dSumSq += dDelta * dDelta;
    }
    out.dSigmaOverall = std::sqrt(dSumSq / (nCount - 1));

    const bool bHasLsl = !specUnlimited(dLsl);
    const bool bHasUsl = !specUnlimited(dUsl);
    if (!bHasLsl && !bHasUsl) return out;          // 20260913 ZJH 没有规格就没有"能力"可言
    out.bOneSided = !(bHasLsl && bHasUsl);

    // 20260913 ZJH σ 为 0 时所有指标都要除零——不显示（设计 §9）。两个 σ 各判各的：
    // 组内为 0 而整体不为 0 是可能的（数据被排过序），那时 Pp/Ppk 仍然有意义
    const double dSw = limits.dSigmaWithin;
    const double dSo = out.dSigmaOverall;

    // 20260913 ZJH fill 现在显式接收"用哪个均值"：Cp/Cpk 传基线中心（dMean），
    // Pp/Ppk 传整体均值（dMeanOverall）——这正是修复项 1 的核心，两组不再共用同一个均值
    auto fill = [&](double dSigma, double dMean, bool& bHasC, double& dC, bool& bHasK, double& dK) {
        if (dSigma <= 0.0) return;
        if (bHasLsl && bHasUsl) { bHasC = true; dC = (dUsl - dLsl) / (6.0 * dSigma); }
        // 20260913 ZJH 单边时 Cpk 就是存在的那一侧；两侧都有时取较小者（离哪边近就受哪边限制）
        double dK1 = 0.0;
        bool bAny = false;
        if (bHasUsl) { dK1 = (dUsl - dMean) / (3.0 * dSigma); bAny = true; }
        if (bHasLsl) {
            const double dLow = (dMean - dLsl) / (3.0 * dSigma);
            dK1 = bAny ? std::min(dK1, dLow) : dLow;
            bAny = true;
        }
        if (bAny) { bHasK = true; dK = dK1; }
    };
    fill(dSw, out.dMean, out.bHasCp, out.dCp, out.bHasCpk, out.dCpk);
    fill(dSo, out.dMeanOverall, out.bHasPp, out.dPp, out.bHasPpk, out.dPpk);
    return out;
}

namespace {

// 20260913 ZJH 点相对中心线偏了几个 σ（带符号）。σ 为 0 时返回 0——那时所有点都在中心线上，
// 区带判断没有意义，各规则据此自然不报
double sigmaOffset(double dValue, const SpcLimits& lim) {
    if (lim.dSigmaWithin <= 0.0) return 0.0;
    return (dValue - lim.dCenter) / lim.dSigmaWithin;
}

}   // namespace

QVector<SpcRule> evaluateRules(const QVector<double>& vecRecent, const SpcLimits& limits, quint32 nEnabledMask) {
    QVector<SpcRule> vecHit;
    if (!limits.bValid || vecRecent.isEmpty()) return vecHit;
    const int n = static_cast<int>(vecRecent.size());

    // 20260913 ZJH 先把全部点换算成"偏离几个 σ"，下面八条规则都只看这个数组
    QVector<double> vecZ;
    vecZ.reserve(n);
    for (double dV : vecRecent) vecZ.push_back(sigmaOffset(dV, limits));
    const double dLast = vecZ.last();

    auto enabled = [&](SpcRule r) { return (nEnabledMask & spcRuleBit(r)) != 0; };
    // 20260913 ZJH 末尾连续 nLen 个点是否都满足 pred
    auto lastRun = [&](int nLen, auto pred) {
        if (n < nLen) return false;
        for (int i = n - nLen; i < n; ++i) if (!pred(vecZ[i])) return false;
        return true;
    };

    // ① 1 点超 3σ。用 > 3.0 而不是 >= ：限线上的点不算超（与教科书一致）
    if (enabled(SpcRule::R1Beyond3Sigma) && std::fabs(dLast) > 3.0) vecHit.push_back(SpcRule::R1Beyond3Sigma);

    // ② 连续 9 点同侧。正好落在中心线上的点不算任何一侧，会打断连续计数
    if (enabled(SpcRule::R2NineSameSide)) {
        if (lastRun(9, [](double z) { return z > 0.0; }) || lastRun(9, [](double z) { return z < 0.0; })) {
            vecHit.push_back(SpcRule::R2NineSameSide);
        }
    }

    // ③ 连续 6 点单调。相等不算递增/递减（现场恒定读数会被误报成趋势）
    if (enabled(SpcRule::R3SixTrend) && n >= 6) {
        bool bUp = true, bDown = true;
        for (int i = n - 5; i < n; ++i) {
            if (!(vecZ[i] > vecZ[i - 1])) bUp = false;
            if (!(vecZ[i] < vecZ[i - 1])) bDown = false;
        }
        if (bUp || bDown) vecHit.push_back(SpcRule::R3SixTrend);
    }

    // ④ 连续 14 点上下交替
    if (enabled(SpcRule::R4FourteenAlternating) && n >= 14) {
        bool bAlt = true;
        for (int i = n - 13; i < n; ++i) {
            const double dPrevDelta = (i >= 2) ? (vecZ[i - 1] - vecZ[i - 2]) : 0.0;
            const double dDelta = vecZ[i] - vecZ[i - 1];
            if (i > n - 13 && dDelta * dPrevDelta >= 0.0) { bAlt = false; break; }
            if (dDelta == 0.0) { bAlt = false; break; }
        }
        if (bAlt) vecHit.push_back(SpcRule::R4FourteenAlternating);
    }

    // ⑤ 连续 3 点中 2 点超同侧 2σ。**末点必须是其中之一**，否则这条会在无关的点上反复报
    if (enabled(SpcRule::R5TwoOfThree) && n >= 3 && std::fabs(dLast) > 2.0) {
        const double dSign = dLast > 0.0 ? 1.0 : -1.0;
        int nBeyond = 0;
        for (int i = n - 3; i < n; ++i) if (vecZ[i] * dSign > 2.0) ++nBeyond;
        if (nBeyond >= 2) vecHit.push_back(SpcRule::R5TwoOfThree);
    }

    // ⑥ 连续 5 点中 4 点超同侧 1σ，末点必须是其中之一
    if (enabled(SpcRule::R6FourOfFive) && n >= 5 && std::fabs(dLast) > 1.0) {
        const double dSign = dLast > 0.0 ? 1.0 : -1.0;
        int nBeyond = 0;
        for (int i = n - 5; i < n; ++i) if (vecZ[i] * dSign > 1.0) ++nBeyond;
        if (nBeyond >= 4) vecHit.push_back(SpcRule::R6FourOfFive);
    }

    // ⑦ 连续 15 点全在 ±1σ 内（过程方差被低估或数据被修饰的信号）
    if (enabled(SpcRule::R7FifteenInC) && lastRun(15, [](double z) { return std::fabs(z) < 1.0; })) {
        vecHit.push_back(SpcRule::R7FifteenInC);
    }

    // ⑧ 连续 8 点全在 ±1σ 外（双峰/混料的信号）
    if (enabled(SpcRule::R8EightOutC) && lastRun(8, [](double z) { return std::fabs(z) > 1.0; })) {
        vecHit.push_back(SpcRule::R8EightOutC);
    }
    return vecHit;
}

QString spcRuleName(SpcRule rule) {
    switch (rule) {
    case SpcRule::R1Beyond3Sigma:    return QCoreApplication::translate("quartz::ui::SpcMath", "超出控制限（3σ）");
    case SpcRule::R2NineSameSide:    return QCoreApplication::translate("quartz::ui::SpcMath", "连续 9 点在中心线同侧");
    case SpcRule::R3SixTrend:        return QCoreApplication::translate("quartz::ui::SpcMath", "连续 6 点单调");
    case SpcRule::R4FourteenAlternating: return QCoreApplication::translate("quartz::ui::SpcMath", "连续 14 点上下交替");
    case SpcRule::R5TwoOfThree:      return QCoreApplication::translate("quartz::ui::SpcMath", "3 点中 2 点超同侧 2σ");
    case SpcRule::R6FourOfFive:      return QCoreApplication::translate("quartz::ui::SpcMath", "5 点中 4 点超同侧 1σ");
    case SpcRule::R7FifteenInC:      return QCoreApplication::translate("quartz::ui::SpcMath", "连续 15 点全在 1σ 内");
    case SpcRule::R8EightOutC:       return QCoreApplication::translate("quartz::ui::SpcMath", "连续 8 点全在 1σ 外");
    }
    return QCoreApplication::translate("quartz::ui::SpcMath", "未知规则");
}

}
