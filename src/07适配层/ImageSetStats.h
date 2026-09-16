#pragma once
// 20260915 ZJH M3-T3 第四项（判定页「按图集」）：对图集批跑结果按检查项做统计（n / min / max / 均值 / σ），
// 并按"边距 %"提出上下限。纯函数：TestImageSetStats.cpp 离屏钉住。
// 边距按**极差**算：下限 = min − 极差·m%，上限 = max + 极差·m%——图集里全是好件时，这就是"好件的分布再放宽一点"；
// 极差为 0（所有图一个数）时按 |均值| 的 m% 放宽，均值也是 0 就放宽 1 个最小刻度，别给出 min == max 的死限
#include "BatchRunner.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

struct ItemStats {
    QString strStation;
    QString strNode;
    QString strName;      // 显示名（「直径」）
    QString strSource;    // 节点.字段（「找圆.diameter」）——与判定页的行按它对上
    QString strUnit;
    int     n = 0;        // 有效样本数（跑通且值不是 NaN）
    double  dMin = 0.0, dMax = 0.0, dMean = 0.0, dSigma = 0.0;   // σ 是总体标准差
};

// 20260915 ZJH 按 (节点, 来源) 聚合，按首次出现的顺序给；没跑通的图与 NaN 值跳过；一个样本都没有的项不出
QVector<ItemStats> imageSetStats(const QString& strStation, const QVector<BatchItemResult>& vecResults);

struct LimitProposal {
    double dMin = 0.0;
    double dMax = 0.0;
};
// 20260915 ZJH 边距 dMarginPct（%），按 nDecimals 位小数：下限向下取整、上限向上取整——四舍五入可能把最小样本本身挤出限外
LimitProposal proposeLimits(const ItemStats& stats, double dMarginPct, int nDecimals);

}
