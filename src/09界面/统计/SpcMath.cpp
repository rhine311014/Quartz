// 20260913 ZJH H2 P1：SPC 纯算术的实现。见 SpcMath.h 头注说明这一层为什么要单独存在。
#include "SpcMath.h"
#include <cmath>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 由单值序列算 I-MR 图的中心线、σ 与三条控制限
SpcLimits computeLimits(const QVector<double>& vecValues) {
    SpcLimits out;                   // 20261031 ZJH 返回值，缺省 bValid 为假
    const int nCount = static_cast<int>(vecValues.size());  // 20261031 ZJH 参与计算的点数
    if (nCount < 2) return out;      // 20260913 ZJH 少于 2 点没有移动极差，限线无从谈起

    double dSum = 0.0;               // 20261031 ZJH 全部点之和，用来求中心线
    for (double dV : vecValues) dSum += dV;  // 20261031 ZJH 累加所有单值
    out.dCenter = dSum / nCount;             // 20261031 ZJH 中心线 X̄ 取全部点的算术平均

    // 20260913 ZJH 移动极差：相邻两点差的绝对值，共 nCount-1 个
    double dMrSum = 0.0;
    for (int i = 1; i < nCount; ++i) dMrSum += std::fabs(vecValues[i] - vecValues[i - 1]);  // 20261031 ZJH 相邻两点差的绝对值逐个累加
    out.dMrBar = dMrSum / (nCount - 1);  // 20261031 ZJH 平均移动极差 MR̄

    out.dSigmaWithin = out.dMrBar / kSpcD2;  // 20261031 ZJH 组内 σ̂ = MR̄/d₂
    // 20260913 ZJH 用 kSpcA2I·MR̄ 而不是 3·σ̂：两者数学上等价（2.660 = 3/1.128），
    // 但前者与教科书和现场表格的写法一致，评审对得上
    out.dUclI = out.dCenter + kSpcA2I * out.dMrBar;
    out.dLclI = out.dCenter - kSpcA2I * out.dMrBar;  // 20261031 ZJH I 图下控制限，可以为负
    out.dUclMr = kSpcD4 * out.dMrBar;                // 20261031 ZJH MR 图上控制限，下限恒为 0
    out.nPoints = nCount;  // 20261031 ZJH 记下参与计算的点数供界面显示
    out.bValid = true;     // 20261031 ZJH 走到这里说明至少 2 点，限线有效
    return out;            // 20261031 ZJH 返回算好的限线
}

// 20261031 ZJH 规格值落在 ±1e9 以外视为该侧不限
bool specUnlimited(double d) { return d <= -1e9 || d >= 1e9; }

// 20261031 ZJH 算工序能力：Cp/Cpk 用组内 σ 配基线中心，Pp/Ppk 用整体 σ 配整体均值
SpcCapability computeCapability(const QVector<double>& vecValues, const SpcLimits& limits,
                                double dLsl, double dUsl) {
    SpcCapability out;  // 20261031 ZJH 返回值，各指标缺省不显示
    const int nCount = static_cast<int>(vecValues.size());  // 20261031 ZJH 本缓冲的点数
    if (nCount < 2 || !limits.bValid) return out;           // 20261031 ZJH 点数不足或基线未冻结时各指标都不显示

    // 20260913 ZJH 复审修复轮 2（修复项 1）：dMean 是**基线中心线**，只给 Cp/Cpk 用；
    // dMeanOverall 是这批数据自己的均值，只给 Pp/Ppk 用。此前两组都用 dMean，过程偏心时
    // Pp 与 Ppk 会算出同一个值（骗人的"完美居中"），看不出 Ppk 相对 Cpk 存在的意义
    out.dMean = limits.dCenter;
    double dSumOverall = 0.0;  // 20261031 ZJH 本缓冲全部点之和
    for (double dV : vecValues) dSumOverall += dV;  // 20261031 ZJH 累加所有单值
    out.dMeanOverall = dSumOverall / nCount;        // 20261031 ZJH 本缓冲自己的样本均值

    // 20260913 ZJH 整体样本标准差，n−1 分母（样本而非总体：我们看到的是过程的一个样本）。
    // 离差相对 dMeanOverall——这批数据自己的均值——而不是基线中心：σ 要回答"这批数据自己
    // 离散成什么样"，参照点就必须是"这批数据自己的"中心，否则偏心时离差会对着一个偏的点量，
    // 把 σ 算大，再把 Ppk 的偏心信号冲淡掉
    double dSumSq = 0.0;
    // 20261031 ZJH 逐点累加离差平方
    for (double dV : vecValues) {
        const double dDelta = dV - out.dMeanOverall;  // 20261031 ZJH 该点相对整体均值的离差
        dSumSq += dDelta * dDelta;                    // 20261031 ZJH 离差平方和
    }
    out.dSigmaOverall = std::sqrt(dSumSq / (nCount - 1));  // 20261031 ZJH 样本标准差 = 根号下离差平方和除以 n−1

    const bool bHasLsl = !specUnlimited(dLsl);     // 20261031 ZJH 下规格限是否存在
    const bool bHasUsl = !specUnlimited(dUsl);     // 20261031 ZJH 上规格限是否存在
    if (!bHasLsl && !bHasUsl) return out;          // 20260913 ZJH 没有规格就没有"能力"可言
    out.bOneSided = !(bHasLsl && bHasUsl);         // 20261031 ZJH 只有一侧规格时 Cpk/Ppk 是单边值

    // 20260913 ZJH σ 为 0 时所有指标都要除零——不显示（设计 §9）。两个 σ 各判各的：
    // 组内为 0 而整体不为 0 是可能的（数据被排过序），那时 Pp/Ppk 仍然有意义
    const double dSw = limits.dSigmaWithin;
    const double dSo = out.dSigmaOverall;  // 20261031 ZJH 整体样本标准差，给 Pp/Ppk 用

    // 20260913 ZJH fill 现在显式接收"用哪个均值"：Cp/Cpk 传基线中心（dMean），
    // Pp/Ppk 传整体均值（dMeanOverall）——这正是修复项 1 的核心，两组不再共用同一个均值
    auto fill = [&](double dSigma, double dMean, bool& bHasC, double& dC, bool& bHasK, double& dK) {
        if (dSigma <= 0.0) return;  // 20261031 ZJH σ 为 0 时除零，该组指标不显示
        if (bHasLsl && bHasUsl) { bHasC = true; dC = (dUsl - dLsl) / (6.0 * dSigma); }  // 20261031 ZJH 两侧规格都有才有 Cp/Pp：公差带宽除以 6σ
        // 20260913 ZJH 单边时 Cpk 就是存在的那一侧；两侧都有时取较小者（离哪边近就受哪边限制）
        double dK1 = 0.0;
        bool bAny = false;  // 20261031 ZJH 是否至少算出了一侧的 K 值
        if (bHasUsl) { dK1 = (dUsl - dMean) / (3.0 * dSigma); bAny = true; }  // 20261031 ZJH 上侧：均值到上限的距离除以 3σ
        if (bHasLsl) {      // 20261031 ZJH 下侧规格存在时算下侧 K 值
            const double dLow = (dMean - dLsl) / (3.0 * dSigma);              // 20261031 ZJH 下侧：均值到下限的距离除以 3σ
            dK1 = bAny ? std::min(dK1, dLow) : dLow;  // 20261031 ZJH 两侧都有时取较小者
            bAny = true;    // 20261031 ZJH 标记已算出一侧
        }
        if (bAny) { bHasK = true; dK = dK1; }         // 20261031 ZJH 至少一侧可算时写出 Cpk 或 Ppk
    };
    fill(dSw, out.dMean, out.bHasCp, out.dCp, out.bHasCpk, out.dCpk);  // 20261031 ZJH 组内 σ 配基线中心，填 Cp 与 Cpk
    fill(dSo, out.dMeanOverall, out.bHasPp, out.dPp, out.bHasPpk, out.dPpk);  // 20261031 ZJH 整体 σ 配整体均值，填 Pp 与 Ppk
    return out;  // 20261031 ZJH 返回能力指标，不可算的各自 bHas 为假
}

namespace {

// 20260913 ZJH 点相对中心线偏了几个 σ（带符号）。σ 为 0 时返回 0——那时所有点都在中心线上，
// 区带判断没有意义，各规则据此自然不报
double sigmaOffset(double dValue, const SpcLimits& lim) {
    if (lim.dSigmaWithin <= 0.0) return 0.0;  // 20261031 ZJH σ 为 0 时所有点都在中心线上，偏离记 0
    return (dValue - lim.dCenter) / lim.dSigmaWithin;  // 20261031 ZJH 带符号的偏离 σ 数，正为高于中心线
}

}   // namespace

// 20261031 ZJH 判断以 vecRecent 末点结尾的窗口命中了哪些已启用的判异规则
QVector<SpcRule> evaluateRules(const QVector<double>& vecRecent, const SpcLimits& limits, quint32 nEnabledMask) {
    QVector<SpcRule> vecHit;  // 20261031 ZJH 命中的规则列表
    if (!limits.bValid || vecRecent.isEmpty()) return vecHit;  // 20261031 ZJH 基线没冻结或没有点时不报任何规则
    const int n = static_cast<int>(vecRecent.size());          // 20261031 ZJH 窗口内点数

    // 20260913 ZJH 先把全部点换算成"偏离几个 σ"，下面八条规则都只看这个数组
    QVector<double> vecZ;
    vecZ.reserve(n);  // 20261031 ZJH 预留空间，与点数相同
    for (double dV : vecRecent) vecZ.push_back(sigmaOffset(dV, limits));  // 20261031 ZJH 每个点换算成偏离中心线几个 σ
    const double dLast = vecZ.last();  // 20261031 ZJH 末点的偏离，多数规则要求末点参与

    auto enabled = [&](SpcRule r) { return (nEnabledMask & spcRuleBit(r)) != 0; };  // 20261031 ZJH 该规则是否在启用掩码里
    // 20260913 ZJH 末尾连续 nLen 个点是否都满足 pred
    auto lastRun = [&](int nLen, auto pred) {
        if (n < nLen) return false;  // 20261031 ZJH 点数不够这条规则所需长度时不报
        for (int i = n - nLen; i < n; ++i) if (!pred(vecZ[i])) return false;  // 20261031 ZJH 末尾 nLen 个点里有一个不满足就不算
        return true;                 // 20261031 ZJH 末尾 nLen 个点全部满足
    };

    // ① 1 点超 3σ。用 > 3.0 而不是 >= ：限线上的点不算超（与教科书一致）
    if (enabled(SpcRule::R1Beyond3Sigma) && std::fabs(dLast) > 3.0) vecHit.push_back(SpcRule::R1Beyond3Sigma);

    // ② 连续 9 点同侧。正好落在中心线上的点不算任何一侧，会打断连续计数
    if (enabled(SpcRule::R2NineSameSide)) {
        // 20261031 ZJH 末尾 9 点全在中心线上方或全在下方
        if (lastRun(9, [](double z) { return z > 0.0; }) || lastRun(9, [](double z) { return z < 0.0; })) {
            vecHit.push_back(SpcRule::R2NineSameSide);  // 20261031 ZJH 命中规则 ②
        }
    }

    // ③ 连续 6 点单调。相等不算递增/递减（现场恒定读数会被误报成趋势）
    if (enabled(SpcRule::R3SixTrend) && n >= 6) {
        bool bUp = true, bDown = true;  // 20261031 ZJH 末尾 6 点是否严格递增与严格递减
        for (int i = n - 5; i < n; ++i) {  // 20261031 ZJH 看末尾 5 个相邻差，即 6 个点
            if (!(vecZ[i] > vecZ[i - 1])) bUp = false;  // 20261031 ZJH 有一处没升就不是递增
            if (!(vecZ[i] < vecZ[i - 1])) bDown = false;  // 20261031 ZJH 有一处没降就不是递减
        }
        if (bUp || bDown) vecHit.push_back(SpcRule::R3SixTrend);  // 20261031 ZJH 全升或全降即命中规则 ③
    }

    // ④ 连续 14 点上下交替
    if (enabled(SpcRule::R4FourteenAlternating) && n >= 14) {
        bool bAlt = true;  // 20261031 ZJH 末尾 14 点是否严格上下交替
        for (int i = n - 13; i < n; ++i) {  // 20261031 ZJH 看末尾 13 个相邻差，即 14 个点
            const double dPrevDelta = (i >= 2) ? (vecZ[i - 1] - vecZ[i - 2]) : 0.0;  // 20261031 ZJH 前一个相邻差，越界时记 0
            const double dDelta = vecZ[i] - vecZ[i - 1];  // 20261031 ZJH 本处相邻差
            if (i > n - 13 && dDelta * dPrevDelta >= 0.0) { bAlt = false; break; }   // 20261031 ZJH 窗口内第二个差起，与前一个差同号或有零就不算交替
            if (dDelta == 0.0) { bAlt = false; break; }   // 20261031 ZJH 相邻两点相等也打断交替
        }
        if (bAlt) vecHit.push_back(SpcRule::R4FourteenAlternating);                  // 20261031 ZJH 13 个差正负交替即命中规则 ④
    }

    // ⑤ 连续 3 点中 2 点超同侧 2σ。**末点必须是其中之一**，否则这条会在无关的点上反复报
    if (enabled(SpcRule::R5TwoOfThree) && n >= 3 && std::fabs(dLast) > 2.0) {
        const double dSign = dLast > 0.0 ? 1.0 : -1.0;  // 20261031 ZJH 末点在哪一侧，只数同侧的点
        int nBeyond = 0;  // 20261031 ZJH 同侧超 2σ 的点数
        for (int i = n - 3; i < n; ++i) if (vecZ[i] * dSign > 2.0) ++nBeyond;  // 20261031 ZJH 末尾 3 点里数同侧超 2σ 的
        if (nBeyond >= 2) vecHit.push_back(SpcRule::R5TwoOfThree);             // 20261031 ZJH 至少 2 点即命中规则 ⑤
    }

    // ⑥ 连续 5 点中 4 点超同侧 1σ，末点必须是其中之一
    if (enabled(SpcRule::R6FourOfFive) && n >= 5 && std::fabs(dLast) > 1.0) {
        const double dSign = dLast > 0.0 ? 1.0 : -1.0;  // 20261031 ZJH 末点在哪一侧，只数同侧的点
        int nBeyond = 0;  // 20261031 ZJH 同侧超 1σ 的点数
        for (int i = n - 5; i < n; ++i) if (vecZ[i] * dSign > 1.0) ++nBeyond;  // 20261031 ZJH 末尾 5 点里数同侧超 1σ 的
        if (nBeyond >= 4) vecHit.push_back(SpcRule::R6FourOfFive);             // 20261031 ZJH 至少 4 点即命中规则 ⑥
    }

    // ⑦ 连续 15 点全在 ±1σ 内（过程方差被低估或数据被修饰的信号）
    if (enabled(SpcRule::R7FifteenInC) && lastRun(15, [](double z) { return std::fabs(z) < 1.0; })) {
        vecHit.push_back(SpcRule::R7FifteenInC);  // 20261031 ZJH 命中规则 ⑦
    }

    // ⑧ 连续 8 点全在 ±1σ 外（双峰/混料的信号）
    if (enabled(SpcRule::R8EightOutC) && lastRun(8, [](double z) { return std::fabs(z) > 1.0; })) {
        vecHit.push_back(SpcRule::R8EightOutC);  // 20261031 ZJH 命中规则 ⑧
    }
    return vecHit;  // 20261031 ZJH 返回全部命中的规则，按编号先后
}

// 20261031 ZJH 判异规则的中文短语，运行画面顶栏的判异提示直接显示
QString spcRuleName(SpcRule rule) {
    switch (rule) {  // 20261031 ZJH 按规则编号取文字
    // 20261031 ZJH ① 1 点超 3σ
    case SpcRule::R1Beyond3Sigma:    return QCoreApplication::translate("quartz::ui::SpcMath", "超出控制限（3σ）");
    // 20261031 ZJH ② 连续 9 点同侧
    case SpcRule::R2NineSameSide:    return QCoreApplication::translate("quartz::ui::SpcMath", "连续 9 点在中心线同侧");
    // 20261031 ZJH ③ 连续 6 点单调
    case SpcRule::R3SixTrend:        return QCoreApplication::translate("quartz::ui::SpcMath", "连续 6 点单调");
    // 20261031 ZJH ④ 连续 14 点上下交替
    case SpcRule::R4FourteenAlternating: return QCoreApplication::translate("quartz::ui::SpcMath", "连续 14 点上下交替");
    // 20261031 ZJH ⑤ 3 点中 2 点超同侧 2σ
    case SpcRule::R5TwoOfThree:      return QCoreApplication::translate("quartz::ui::SpcMath", "3 点中 2 点超同侧 2σ");
    // 20261031 ZJH ⑥ 5 点中 4 点超同侧 1σ
    case SpcRule::R6FourOfFive:      return QCoreApplication::translate("quartz::ui::SpcMath", "5 点中 4 点超同侧 1σ");
    // 20261031 ZJH ⑦ 连续 15 点全在 1σ 内
    case SpcRule::R7FifteenInC:      return QCoreApplication::translate("quartz::ui::SpcMath", "连续 15 点全在 1σ 内");
    // 20261031 ZJH ⑧ 连续 8 点全在 1σ 外
    case SpcRule::R8EightOutC:       return QCoreApplication::translate("quartz::ui::SpcMath", "连续 8 点全在 1σ 外");
    }
    return QCoreApplication::translate("quartz::ui::SpcMath", "未知规则");  // 20261031 ZJH 枚举外的值走兜底文字
}

}
