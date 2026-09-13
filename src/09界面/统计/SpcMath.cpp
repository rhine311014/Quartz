// 20260913 ZJH H2 P1：SPC 纯算术的实现。见 SpcMath.h 头注说明这一层为什么要单独存在。
#include "SpcMath.h"
#include <cmath>
#include <algorithm>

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

    out.dMean = limits.dCenter;
    // 20260913 ZJH 整体样本标准差，n−1 分母（样本而非总体：我们看到的是过程的一个样本）
    double dSumSq = 0.0;
    for (double dV : vecValues) {
        const double dDelta = dV - out.dMean;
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

    auto fill = [&](double dSigma, bool& bHasC, double& dC, bool& bHasK, double& dK) {
        if (dSigma <= 0.0) return;
        if (bHasLsl && bHasUsl) { bHasC = true; dC = (dUsl - dLsl) / (6.0 * dSigma); }
        // 20260913 ZJH 单边时 Cpk 就是存在的那一侧；两侧都有时取较小者（离哪边近就受哪边限制）
        double dK1 = 0.0;
        bool bAny = false;
        if (bHasUsl) { dK1 = (dUsl - out.dMean) / (3.0 * dSigma); bAny = true; }
        if (bHasLsl) {
            const double dLow = (out.dMean - dLsl) / (3.0 * dSigma);
            dK1 = bAny ? std::min(dK1, dLow) : dLow;
            bAny = true;
        }
        if (bAny) { bHasK = true; dK = dK1; }
    };
    fill(dSw, out.bHasCp, out.dCp, out.bHasCpk, out.dCpk);
    fill(dSo, out.bHasPp, out.dPp, out.bHasPpk, out.dPpk);
    return out;
}

}
