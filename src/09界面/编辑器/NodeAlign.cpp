// 20260914 ZJH M1-T7b：多选节点对齐/分布的几何（见 NodeAlign.h 头注）
#include "NodeAlign.h"

#include <algorithm>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 对齐方式的中文名，菜单与撤销文字用
QString nodeAlignName(NodeAlignMode mode) {
    // 20261031 ZJH 每种方式一个固定说法
    switch (mode) {
    case NodeAlignMode::Left:        return QCoreApplication::translate("quartz::ui::NodeAlign", "左对齐");  // 20261031 ZJH 左边缘对齐
    case NodeAlignMode::HCenter:     return QCoreApplication::translate("quartz::ui::NodeAlign", "水平居中");  // 20261031 ZJH 中线水平对齐
    case NodeAlignMode::Right:       return QCoreApplication::translate("quartz::ui::NodeAlign", "右对齐");   // 20261031 ZJH 右边缘对齐
    case NodeAlignMode::Top:         return QCoreApplication::translate("quartz::ui::NodeAlign", "上对齐");   // 20261031 ZJH 上边缘对齐
    case NodeAlignMode::VCenter:     return QCoreApplication::translate("quartz::ui::NodeAlign", "垂直居中");  // 20261031 ZJH 中线垂直对齐
    case NodeAlignMode::Bottom:      return QCoreApplication::translate("quartz::ui::NodeAlign", "下对齐");   // 20261031 ZJH 下边缘对齐
    case NodeAlignMode::DistributeH: return QCoreApplication::translate("quartz::ui::NodeAlign", "水平等距分布");  // 20261031 ZJH 横向等间距
    case NodeAlignMode::DistributeV: return QCoreApplication::translate("quartz::ui::NodeAlign", "垂直等距分布");  // 20261031 ZJH 纵向等间距
    }
    return QString();  // 20261031 ZJH 未知方式：空串
}

// 20261031 ZJH 按对齐方式算出每张卡片的新左上角，下标与输入一一对应
QVector<QPointF> alignPositions(const QVector<QPointF>& vecTopLeft, double dW, double dH, NodeAlignMode mode) {
    QVector<QPointF> out = vecTopLeft;   // 缺省原样返回（张数不够时就是它）
    const int n = static_cast<int>(vecTopLeft.size());  // 20261031 ZJH 卡片张数
    const bool bDistribute = (mode == NodeAlignMode::DistributeH || mode == NodeAlignMode::DistributeV);  // 20261031 ZJH 是不是两种等距分布之一
    if (n < 2 || (bDistribute && n < 3)) return out;    // 20261031 ZJH 对齐至少两张、分布至少三张，不够就原样返回

    // 20260914 ZJH 各种极值/均值一次算好：左边缘最小值、右边缘最大值、中线均值……
    double dMinX = std::numeric_limits<double>::max(), dMaxRight = std::numeric_limits<double>::lowest();
    double dMinY = std::numeric_limits<double>::max(), dMaxBottom = std::numeric_limits<double>::lowest();  // 20261031 ZJH 上边缘最小值与下边缘最大值
    double dSumCx = 0, dSumCy = 0;  // 20261031 ZJH 横纵中心坐标之和，求均值用
    // 20261031 ZJH 一遍扫完全部卡片求极值与中心和
    for (const QPointF& p : vecTopLeft) {
        dMinX = std::min(dMinX, p.x()); dMaxRight = std::max(dMaxRight, p.x() + dW);                        // 20261031 ZJH 更新最左边缘与最右边缘
        dMinY = std::min(dMinY, p.y()); dMaxBottom = std::max(dMaxBottom, p.y() + dH);                      // 20261031 ZJH 更新最上边缘与最下边缘
        dSumCx += p.x() + dW / 2; dSumCy += p.y() + dH / 2;  // 20261031 ZJH 累加中心坐标
    }
    // 20261031 ZJH 按方式改坐标，只动一个方向
    switch (mode) {
    case NodeAlignMode::Left:    for (QPointF& p : out) p.setX(dMinX); break;  // 20261031 ZJH 全部左边缘贴到最左
    case NodeAlignMode::Right:   for (QPointF& p : out) p.setX(dMaxRight - dW); break;  // 20261031 ZJH 全部右边缘贴到最右
    case NodeAlignMode::HCenter: for (QPointF& p : out) p.setX(dSumCx / n - dW / 2); break;  // 20261031 ZJH 全部中线放到中线均值上
    case NodeAlignMode::Top:     for (QPointF& p : out) p.setY(dMinY); break;                // 20261031 ZJH 全部上边缘贴到最上
    case NodeAlignMode::Bottom:  for (QPointF& p : out) p.setY(dMaxBottom - dH); break;      // 20261031 ZJH 全部下边缘贴到最下
    case NodeAlignMode::VCenter: for (QPointF& p : out) p.setY(dSumCy / n - dH / 2); break;  // 20261031 ZJH 全部中线放到纵向中线均值上
    case NodeAlignMode::DistributeH:  // 20261031 ZJH 横向分布与纵向分布共用下面一段
    case NodeAlignMode::DistributeV: {  // 20261031 ZJH 纵向分布
        // 20260914 ZJH 分布：按当前位置排序，首尾不动，中间按相等间隙摆。排序用下标数组，输出仍按原下标对应
        const bool bH = (mode == NodeAlignMode::DistributeH);
        QVector<int> idx(n);            // 20261031 ZJH 排序用的下标数组
        for (int i = 0; i < n; ++i) idx[i] = i;  // 20261031 ZJH 初始化为 0 到 n 减 1
        // 20261031 ZJH 按横坐标或纵坐标从小到大排下标
        std::sort(idx.begin(), idx.end(), [&](int a, int b) {
            return bH ? vecTopLeft[a].x() < vecTopLeft[b].x() : vecTopLeft[a].y() < vecTopLeft[b].y();  // 20261031 ZJH 横向比左边缘，纵向比上边缘
        });
        const double dSize = bH ? dW : dH;  // 20261031 ZJH 卡片在分布方向上的尺寸
        const double dFirst = bH ? vecTopLeft[idx.first()].x() : vecTopLeft[idx.first()].y();           // 20261031 ZJH 排第一张的起点，不动
        const double dLast = bH ? vecTopLeft[idx.last()].x() : vecTopLeft[idx.last()].y();              // 20261031 ZJH 排最后一张的起点，不动
        // 总空隙 = 首尾跨度 − 全部卡片尺寸，均分到 n−1 个间隙；跨度不够放下全部卡片时间隙为负（卡片重叠）——
        // 那是用户把它们堆在一起时的合理结果，不在这里硬撑开
        const double dGap = ((dLast + dSize - dFirst) - n * dSize) / (n - 1);
        double dCursor = dFirst;  // 20261031 ZJH 摆放游标，从第一张开始
        // 20261031 ZJH 按排好的顺序逐张摆
        for (int k = 0; k < n; ++k) {
            QPointF& p = out[idx[k]];  // 20261031 ZJH 这张卡片在输出里的位置
            if (bH) p.setX(dCursor); else p.setY(dCursor);  // 20261031 ZJH 只改分布方向那一维
            dCursor += dSize + dGap;                        // 20261031 ZJH 下一张的起点：当前起点加卡片尺寸再加间隙
        }
        break;
    }
    }
    return out;  // 20261031 ZJH 返回新位置，张数不够时就是原样
}

}
