// 20260914 ZJH M1-T7b：多选节点对齐/分布的几何（见 NodeAlign.h 头注）
#include "NodeAlign.h"

#include <algorithm>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QString nodeAlignName(NodeAlignMode mode) {
    switch (mode) {
    case NodeAlignMode::Left:        return QCoreApplication::translate("quartz::ui::NodeAlign", "左对齐");
    case NodeAlignMode::HCenter:     return QCoreApplication::translate("quartz::ui::NodeAlign", "水平居中");
    case NodeAlignMode::Right:       return QCoreApplication::translate("quartz::ui::NodeAlign", "右对齐");
    case NodeAlignMode::Top:         return QCoreApplication::translate("quartz::ui::NodeAlign", "上对齐");
    case NodeAlignMode::VCenter:     return QCoreApplication::translate("quartz::ui::NodeAlign", "垂直居中");
    case NodeAlignMode::Bottom:      return QCoreApplication::translate("quartz::ui::NodeAlign", "下对齐");
    case NodeAlignMode::DistributeH: return QCoreApplication::translate("quartz::ui::NodeAlign", "水平等距分布");
    case NodeAlignMode::DistributeV: return QCoreApplication::translate("quartz::ui::NodeAlign", "垂直等距分布");
    }
    return QString();
}

QVector<QPointF> alignPositions(const QVector<QPointF>& vecTopLeft, double dW, double dH, NodeAlignMode mode) {
    QVector<QPointF> out = vecTopLeft;   // 缺省原样返回（张数不够时就是它）
    const int n = static_cast<int>(vecTopLeft.size());
    const bool bDistribute = (mode == NodeAlignMode::DistributeH || mode == NodeAlignMode::DistributeV);
    if (n < 2 || (bDistribute && n < 3)) return out;

    // 20260914 ZJH 各种极值/均值一次算好：左边缘最小值、右边缘最大值、中线均值……
    double dMinX = std::numeric_limits<double>::max(), dMaxRight = std::numeric_limits<double>::lowest();
    double dMinY = std::numeric_limits<double>::max(), dMaxBottom = std::numeric_limits<double>::lowest();
    double dSumCx = 0, dSumCy = 0;
    for (const QPointF& p : vecTopLeft) {
        dMinX = std::min(dMinX, p.x()); dMaxRight = std::max(dMaxRight, p.x() + dW);
        dMinY = std::min(dMinY, p.y()); dMaxBottom = std::max(dMaxBottom, p.y() + dH);
        dSumCx += p.x() + dW / 2; dSumCy += p.y() + dH / 2;
    }
    switch (mode) {
    case NodeAlignMode::Left:    for (QPointF& p : out) p.setX(dMinX); break;
    case NodeAlignMode::Right:   for (QPointF& p : out) p.setX(dMaxRight - dW); break;
    case NodeAlignMode::HCenter: for (QPointF& p : out) p.setX(dSumCx / n - dW / 2); break;
    case NodeAlignMode::Top:     for (QPointF& p : out) p.setY(dMinY); break;
    case NodeAlignMode::Bottom:  for (QPointF& p : out) p.setY(dMaxBottom - dH); break;
    case NodeAlignMode::VCenter: for (QPointF& p : out) p.setY(dSumCy / n - dH / 2); break;
    case NodeAlignMode::DistributeH:
    case NodeAlignMode::DistributeV: {
        // 20260914 ZJH 分布：按当前位置排序，首尾不动，中间按相等间隙摆。排序用下标数组，输出仍按原下标对应
        const bool bH = (mode == NodeAlignMode::DistributeH);
        QVector<int> idx(n);
        for (int i = 0; i < n; ++i) idx[i] = i;
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            return bH ? vecTopLeft[a].x() < vecTopLeft[b].x() : vecTopLeft[a].y() < vecTopLeft[b].y();
        });
        const double dSize = bH ? dW : dH;
        const double dFirst = bH ? vecTopLeft[idx.first()].x() : vecTopLeft[idx.first()].y();
        const double dLast = bH ? vecTopLeft[idx.last()].x() : vecTopLeft[idx.last()].y();
        // 总空隙 = 首尾跨度 − 全部卡片尺寸，均分到 n−1 个间隙；跨度不够放下全部卡片时间隙为负（卡片重叠）——
        // 那是用户把它们堆在一起时的合理结果，不在这里硬撑开
        const double dGap = ((dLast + dSize - dFirst) - n * dSize) / (n - 1);
        double dCursor = dFirst;
        for (int k = 0; k < n; ++k) {
            QPointF& p = out[idx[k]];
            if (bH) p.setX(dCursor); else p.setY(dCursor);
            dCursor += dSize + dGap;
        }
        break;
    }
    }
    return out;
}

}
