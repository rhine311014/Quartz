#pragma once
// 20260914 ZJH M1-T7b：多选节点的对齐 / 分布——纯几何，输入一组卡片左上角坐标与卡片尺寸，输出新的左上角坐标。
// 不认识 NodeItem 也不认识模型，TestNodeAlign.cpp 离屏钉住每种模式。
// 约定：对齐以**卡片边缘**为准（左对齐 = 所有卡片左边缘齐到最左那张；右对齐 = 右边缘齐到最右那张；居中 = 中线齐到
// 平均中线）；分布 = 首尾两张不动，中间的按相等**间隙**摆开（不是相等中心距——卡片同宽时两者一样，留着以防将来卡片变宽）。
// 少于 2 张对齐无意义、少于 3 张分布无意义：原样返回
#include <QPointF>
#include <QString>
#include <QVector>

namespace quartz::ui {

enum class NodeAlignMode { Left, HCenter, Right, Top, VCenter, Bottom, DistributeH, DistributeV };

// 20260914 ZJH 菜单文字（宏名也用它，撤销提示里显示"已撤销：左对齐"）
QString nodeAlignName(NodeAlignMode mode);

// 20260914 ZJH 算新坐标：与输入一一对应（下标不变）。dW/dH 是卡片宽高（所有卡片同尺寸）
QVector<QPointF> alignPositions(const QVector<QPointF>& vecTopLeft, double dW, double dH, NodeAlignMode mode);

}
