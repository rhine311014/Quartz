#pragma once
// 20260915 ZJH M3-T3 第四项（判定页「按图集」）：对图集批跑结果按检查项做统计（n / min / max / 均值 / σ），
// 并按"边距 %"提出上下限。纯函数：TestImageSetStats.cpp 离屏钉住。
// 边距按**极差**算：下限 = min − 极差·m%，上限 = max + 极差·m%——图集里全是好件时，这就是"好件的分布再放宽一点"；
// 极差为 0（所有图一个数）时按 |均值| 的 m% 放宽，均值也是 0 就放宽 1 个最小刻度，别给出 min == max 的死限
#include "BatchRunner.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 一个检查项在图集批跑里的统计
struct ItemStats {
    QString strStation;   // 20261031 ZJH 工位名
    QString strNode;      // 20261031 ZJH 节点名
    QString strName;      // 显示名（「直径」）
    QString strSource;    // 节点.字段（「找圆.diameter」）——与判定页的行按它对上
    QString strUnit;      // 20261031 ZJH 单位
    int     n = 0;        // 有效样本数（跑通且值不是 NaN）
    double  dMin = 0.0, dMax = 0.0, dMean = 0.0, dSigma = 0.0;   // σ 是总体标准差
    // 20260928 ZJH ⑤b P3d（设计修订 v2 R12）：逐个检测的项一张图里有 N 个样本——张数与测量次数分开记，文案写「图集 20 张 · 测量 120 次」。
    // **尾部追加**；不是逐个的项 nImages == n
    int     nImages = 0;           // 有这一项有效样本的图张数
    bool    bPerInstance = false;  // 逐个检测的项（样本带序号）
};

// 20260915 ZJH 按 (节点, 来源) 聚合，按首次出现的顺序给；没跑通的图与 NaN 值跳过；一个样本都没有的项不出
// 20260928 ZJH ⑤b P3d：键再加名称（读码的「码文比对」「码文正则」来源同为 .text，只按来源会并错，R12）
QVector<ItemStats> imageSetStats(const QString& strStation, const QVector<BatchItemResult>& vecResults);

// 20261031 ZJH 按统计提出的上下限
struct LimitProposal {
    double dMin = 0.0;  // 20261031 ZJH 下限
    double dMax = 0.0;  // 20261031 ZJH 上限
};
// 20260915 ZJH 边距 dMarginPct（%），按 nDecimals 位小数：下限向下取整、上限向上取整——四舍五入可能把最小样本本身挤出限外
LimitProposal proposeLimits(const ItemStats& stats, double dMarginPct, int nDecimals);

}
