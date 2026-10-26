#pragma once
// 20261026 ZJH P2-d1（设计 docs/superpowers/specs/2026-10-26-quartz-p2d-roi-base-design.md 裁定 P2d-3）：按形状把 ROI 在参考系与这一帧之间换算——
// 跟着上游基准走的工具运行时把 ROI 参数当参考系坐标、按这一帧的基准变到图上（同 placeShapeRoi / placeRect1Roi 的几何），
// 编辑器在图上摆柄、把画的框写回参数都要过这一道。rect2 / circle 精确；rect1 在基准带旋转时摆成 rect2 柄（与运行时折成的转框一致），
// 写回时角度回到 0 就精确成 rect1，被人转过了按参考系里的外接框写。没认得的形状原样
#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>

namespace quartz::vision {

// 20261026 ZJH rect1 在基准旋转多少以内照 rect1 柄摆（只平移缩放）、写回时角度在多少以内算「没转」（弧度：0.05°）
inline constexpr double kRoiRect1RotTolRad = 0.05 * 3.14159265358979323846 / 180.0;

// 20261026 ZJH 摆到图上的框：形状可能和参数不同（rect1 跟着转过的基准摆成 rect2）
struct RoiShown {
    QString     strShape;   // 20261026 ZJH 摆柄用的形状（rect1 / rect2 / circle …）
    QVariantMap roi;        // 20261026 ZJH 这一帧图上的坐标（键照 ViewGeometry 的画框参数）
};

// 20261026 ZJH 认得的形状（rect1 / rect2 / circle：跟定位走的工具只声明这三种）；别的形状在有基准时编辑器不让画
bool roiBaseShapeKnown(const QString& strShape);
// 20261026 ZJH 参考系里的框 → 这一帧图上的框（摆柄、数值框显示）
RoiShown roiFromBase(const QString& strShape, const QVariantMap& roiRef, const HalconCpp::HHomMat2D& hoBase);
// 20261026 ZJH 这一帧图上画的框 → 参考系里的框（写回参数，形状 = strParamShape）。pBoxed 置真 = rect1 被人转过了、按参考系外接框写的
QVariantMap roiToBase(const QString& strParamShape, const RoiShown& shown, const HalconCpp::HHomMat2D& hoBase, bool* pBoxed);

}   // namespace quartz::vision
