#pragma once
// ============================================================================
// 20261026 ZJH P2-t5（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-7，D-o「擦除：点掉不稳定的边」）：
// 在模型轮廓上单击，去掉那一段——离点击最近的那条轮廓，短的（≤ 60 px）整条，长的只取点击处沿弧长两边各 30 px；
// 那一段膨胀 5 px 成带，并进掩模（掩模 = 不参与建模的部分，训练域 = 模型框 − 掩模），不另立一种资产。
// 点列一律 QPointF(x = 列, y = 行)，与 abi::OverlayItem 同一约定
// ============================================================================
#include <HalconCpp.h>
#include <QPointF>
#include <QString>
#include <QVector>

namespace quartz::ui {

inline constexpr double kEraseShortLen = 60.0;   // 20261026 ZJH 这么长以内整条擦
inline constexpr double kEraseHalfLen = 30.0;    // 20261026 ZJH 长的擦点击处两边各这么长
inline constexpr double kEraseBand = 5.0;        // 20261026 ZJH 带宽（两侧各 5 px）
inline constexpr double kErasePickRadius = 12.0;  // 20261026 ZJH 点击离轮廓多远以内算点中（屏幕像素；页面按缩放换成图像像素）

// 20261026 ZJH 多条轮廓里离 (dRow, dCol) 最近的点：交回真并写条号、点下标、距离；一条都没有交回假
bool nearestContourPoint(const QVector<QVector<QPointF>>& contours, double dRow, double dCol, int* pContour, int* pIndex, double* pDist);

// 20261026 ZJH 一条轮廓上第 nIndex 个点周围的那一段：整条长 ≤ dShortLen 交回整条（*pWhole = 真）；否则沿弧长两边各 dHalfLen
QVector<QPointF> contourSegmentAround(const QVector<QPointF>& pts, int nIndex, double dHalfLen, double dShortLen, bool* pWhole);

// 20261026 ZJH 折线长度（像素）
double polylineLength(const QVector<QPointF>& pts);

// 20261026 ZJH 那一段膨胀成带状区域（HALCON：折线 → 区域 → 圆膨胀）；点不够两个交回未初始化的区域
HalconCpp::HRegion eraseBandOf(const QVector<QPointF>& seg, double dBand);

// 20261026 ZJH 读参考轮廓的点列（<stem>.contours.hobj 平移到参考图上，同 loadReferenceContours，但不抽稀）；读不到交回空
QVector<QVector<QPointF>> loadReferenceContourPoints(const QString& strStem);

}   // namespace quartz::ui
