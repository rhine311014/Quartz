// 20260915 ZJH M3-T3：图集统计与上下限建议（见 ImageSetStats.h 头注）
#include "ImageSetStats.h"

#include <QHash>
#include <QSet>   // 20260928 ZJH ⑤b P3d：一张图里出现过的项
#include <cmath>

namespace quartz::ui {

// 20261031 ZJH 按检查项统计图集批跑结果：按首次出现的顺序给，跳过没跑通的图与无效值
QVector<ItemStats> imageSetStats(const QString& strStation, const QVector<BatchItemResult>& vecResults) {
    QVector<ItemStats> out;                      // 20261031 ZJH 各检查项的统计，按首次出现的顺序
    QHash<QString, int> mapIndex;                // "节点\n来源\n名称" → out 下标（20260928 ZJH ⑤b P3d：加名称）
    QHash<QString, QVector<double>> mapValues;   // 同键 → 样本
    // 20261031 ZJH 逐张图收样本
    for (const BatchItemResult& r : vecResults) {
        if (!r.bRan || !r.pDisplay) continue;    // 20261031 ZJH 没跑通或没显示包的图跳过
        QSet<QString> setSeenInImage;   // 20260928 ZJH ⑤b P3d：这张图里出现过有效样本的项（张数每张图只记一次）
        // 20261031 ZJH 逐个检查项
        for (const abi::CheckItem& ci : r.pDisplay->items) {
            if (std::isnan(ci.dValue) || std::isinf(ci.dValue)) continue;  // 20261031 ZJH NaN 与无穷大不算有效样本
            // 20261031 ZJH 聚合键：节点、来源、名称三段用换行连起来
            const QString strKey = ci.strNode + QLatin1Char('\n') + ci.strSource + QLatin1Char('\n') + ci.strName;
            // 20261031 ZJH 第一次见到这一项：建一条统计
            if (!mapIndex.contains(strKey)) {
                ItemStats s;  // 20261031 ZJH 新的一项
                // 20261031 ZJH 抄下工位、节点、名称、来源与单位
                s.strStation = strStation; s.strNode = ci.strNode; s.strName = ci.strName; s.strSource = ci.strSource; s.strUnit = ci.strUnit;
                mapIndex.insert(strKey, static_cast<int>(out.size()));  // 20261031 ZJH 记下它在结果里的下标
                out.push_back(s);  // 20261031 ZJH 按首次出现的顺序追加
            }
            mapValues[strKey].push_back(ci.dValue);         // 20261031 ZJH 收这个样本
            ItemStats& s = out[mapIndex.value(strKey)];     // 20261031 ZJH 这一项的统计
            if (ci.nInstance >= 0) s.bPerInstance = true;   // 逐个检测的项
            if (!setSeenInImage.contains(strKey)) {         // 20261031 ZJH 这张图里第一次见到这一项
                setSeenInImage.insert(strKey);              // 20261031 ZJH 记下，同一张图不再计张数
                ++s.nImages;  // 20261031 ZJH 有效样本的图张数加一
            }
        }
    }
    // 20261031 ZJH 逐项算个数、最小、最大、均值与总体标准差
    for (auto it = mapIndex.cbegin(); it != mapIndex.cend(); ++it) {
        ItemStats& s = out[it.value()];  // 20261031 ZJH 这一项的统计
        const QVector<double>& v = mapValues.value(it.key());  // 20261031 ZJH 这一项的全部样本
        s.n = static_cast<int>(v.size());                      // 20261031 ZJH 有效样本数
        if (s.n == 0) continue;          // 20261031 ZJH 一个样本都没有就不算
        double dSum = 0.0;               // 20261031 ZJH 样本和
        s.dMin = v[0]; s.dMax = v[0];    // 20261031 ZJH 最小、最大从第一个样本起
        // 20261031 ZJH 累加并更新最小、最大
        for (double d : v) { dSum += d; if (d < s.dMin) s.dMin = d; if (d > s.dMax) s.dMax = d; }
        s.dMean = dSum / s.n;            // 20261031 ZJH 均值
        double dSq = 0.0;                // 20261031 ZJH 离差平方和
        for (double d : v) dSq += (d - s.dMean) * (d - s.dMean);  // 20261031 ZJH 累加离差平方
        s.dSigma = std::sqrt(dSq / s.n);  // 20261031 ZJH 总体标准差（除以 n）
    }
    return out;  // 20261031 ZJH 交回各项统计
}

// 20261031 ZJH 按边距百分比提出上下限：以极差放宽，下限向下取整、上限向上取整到 nDecimals 位
LimitProposal proposeLimits(const ItemStats& stats, double dMarginPct, int nDecimals) {
    const double dScale = std::pow(10.0, nDecimals < 0 ? 0 : nDecimals);  // 20261031 ZJH 取整用的倍率（10 的小数位数次方）
    double dRange = stats.dMax - stats.dMin;  // 20261031 ZJH 极差
    if (dRange <= 0.0) {                      // 20261031 ZJH 极差为 0：换个放宽基准
        // 极差为 0：按 |均值| 放宽；均值也是 0 就放宽 1 个最小刻度——别给出 min == max 的死限
        dRange = std::abs(stats.dMean);
        // 20261031 ZJH 均值也是 0：折算成边距为正时正好放宽 1 个最小刻度
        if (dRange <= 0.0) dRange = 1.0 / dScale * 100.0 / (dMarginPct > 0.0 ? dMarginPct : 1.0);
    }
    const double dPad = dRange * dMarginPct / 100.0;              // 20261031 ZJH 上下各放宽的量
    LimitProposal p;  // 20261031 ZJH 提出的上下限
    p.dMin = std::floor((stats.dMin - dPad) * dScale) / dScale;   // 向下取整：最小样本本身不能被挤出限外
    p.dMax = std::ceil((stats.dMax + dPad) * dScale) / dScale;    // 向上取整：同理
    return p;         // 20261031 ZJH 交回上下限
}

}
