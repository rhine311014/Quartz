// 20260915 ZJH M3-T3：图集统计与上下限建议（见 ImageSetStats.h 头注）
#include "ImageSetStats.h"

#include <QHash>
#include <cmath>

namespace quartz::ui {

QVector<ItemStats> imageSetStats(const QString& strStation, const QVector<BatchItemResult>& vecResults) {
    QVector<ItemStats> out;
    QHash<QString, int> mapIndex;                // "节点\n来源" → out 下标
    QHash<QString, QVector<double>> mapValues;   // 同键 → 样本
    for (const BatchItemResult& r : vecResults) {
        if (!r.bRan || !r.pDisplay) continue;
        for (const abi::CheckItem& ci : r.pDisplay->items) {
            if (std::isnan(ci.dValue) || std::isinf(ci.dValue)) continue;
            const QString strKey = ci.strNode + QLatin1Char('\n') + ci.strSource;
            if (!mapIndex.contains(strKey)) {
                ItemStats s;
                s.strStation = strStation; s.strNode = ci.strNode; s.strName = ci.strName; s.strSource = ci.strSource; s.strUnit = ci.strUnit;
                mapIndex.insert(strKey, static_cast<int>(out.size()));
                out.push_back(s);
            }
            mapValues[strKey].push_back(ci.dValue);
        }
    }
    for (auto it = mapIndex.cbegin(); it != mapIndex.cend(); ++it) {
        ItemStats& s = out[it.value()];
        const QVector<double>& v = mapValues.value(it.key());
        s.n = static_cast<int>(v.size());
        if (s.n == 0) continue;
        double dSum = 0.0;
        s.dMin = v[0]; s.dMax = v[0];
        for (double d : v) { dSum += d; if (d < s.dMin) s.dMin = d; if (d > s.dMax) s.dMax = d; }
        s.dMean = dSum / s.n;
        double dSq = 0.0;
        for (double d : v) dSq += (d - s.dMean) * (d - s.dMean);
        s.dSigma = std::sqrt(dSq / s.n);
    }
    return out;
}

LimitProposal proposeLimits(const ItemStats& stats, double dMarginPct, int nDecimals) {
    const double dScale = std::pow(10.0, nDecimals < 0 ? 0 : nDecimals);
    double dRange = stats.dMax - stats.dMin;
    if (dRange <= 0.0) {
        // 极差为 0：按 |均值| 放宽；均值也是 0 就放宽 1 个最小刻度——别给出 min == max 的死限
        dRange = std::abs(stats.dMean);
        if (dRange <= 0.0) dRange = 1.0 / dScale * 100.0 / (dMarginPct > 0.0 ? dMarginPct : 1.0);
    }
    const double dPad = dRange * dMarginPct / 100.0;
    LimitProposal p;
    p.dMin = std::floor((stats.dMin - dPad) * dScale) / dScale;   // 向下取整：最小样本本身不能被挤出限外
    p.dMax = std::ceil((stats.dMax + dPad) * dScale) / dScale;    // 向上取整：同理
    return p;
}

}
