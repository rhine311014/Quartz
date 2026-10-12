// 20261012 ZJH Q8 机台示意视图的纯函数（见 AsmMachineRows.h）
#include "AsmMachineRows.h"

#include <QCoreApplication>   // QCoreApplication::translate：图例与摘要文字
#include <QStringList>
#include <algorithm>          // std::min / std::clamp
#include <cmath>              // std::floor / std::log10 / std::pow / std::isfinite
#include <limits>             // 刻度尺挑选的初值

namespace quartz::ui {

AsmMachineViewport asmMachineFit(const align::Vec2& vMin, const align::Vec2& vMax, const QRectF& rcArea) {
    const double dW = rcArea.width() > 0.0 ? rcArea.width() : 1.0;     // 20261012 ZJH 画区宽（退化按 1）
    const double dH = rcArea.height() > 0.0 ? rcArea.height() : 1.0;   // 20261012 ZJH 画区高
    double dX0 = vMin.dX;   // 20261012 ZJH 框（可能扩到最小跨度）
    double dX1 = vMax.dX;
    double dY0 = vMin.dY;
    double dY1 = vMax.dY;
    // 20261012 ZJH 框比最小跨度窄：以框心扩到最小跨度（只有原点 / 一个点时不至于放到无穷大）
    if (dX1 - dX0 < kAsmMachineMinSpanMm) {
        const double dC = (dX0 + dX1) / 2.0;
        dX0 = dC - kAsmMachineMinSpanMm / 2.0;
        dX1 = dC + kAsmMachineMinSpanMm / 2.0;
    }
    if (dY1 - dY0 < kAsmMachineMinSpanMm) {
        const double dC = (dY0 + dY1) / 2.0;
        dY0 = dC - kAsmMachineMinSpanMm / 2.0;
        dY1 = dC + kAsmMachineMinSpanMm / 2.0;
    }
    const double dAvailW = dW * (1.0 - 2.0 * kAsmMachineMarginFrac);   // 20261012 ZJH 去掉两边留白
    const double dAvailH = dH * (1.0 - 2.0 * kAsmMachineMarginFrac);
    AsmMachineViewport vp;   // 20261012 ZJH 结果
    vp.dScale = std::min(dAvailW / (dX1 - dX0), dAvailH / (dY1 - dY0));   // 20261012 ZJH 等比：取紧的那一边
    vp.dOffX = rcArea.left() + dW / 2.0 - (dX0 + dX1) / 2.0 * vp.dScale;   // 20261012 ZJH 框心落在画区中心
    vp.dOffY = rcArea.top() + dH / 2.0 - (dY0 + dY1) / 2.0 * vp.dScale;
    return vp;   // 20261012 ZJH 交回
}

AsmMachineViewport asmMachineFitScene(const assembly::AsmMachineScene& scene, const QRectF& rcArea) {
    align::Vec2 vMin, vMax;   // 20261012 ZJH 包围盒
    if (assembly::asmMachineBounds(scene, &vMin, &vMax)) return asmMachineFit(vMin, vMax, rcArea);
    return asmMachineFit(align::Vec2{-kAsmMachineDefaultHalfMm, -kAsmMachineDefaultHalfMm},
                         align::Vec2{kAsmMachineDefaultHalfMm, kAsmMachineDefaultHalfMm}, rcArea);   // 20261012 ZJH 什么都没有：看原点附近
}

AsmMachineViewport asmMachineZoom(const AsmMachineViewport& vp, const QPointF& ptAnchor, double dFactor, double dMinScale, double dMaxScale) {
    if (!(dFactor > 0.0) || !std::isfinite(dFactor) || !(dMinScale > 0.0) || !(dMaxScale >= dMinScale)) return vp;   // 20261012 ZJH 不合法：不动
    const align::Vec2 vAnchor = asmMachineFromScreen(vp, ptAnchor);                   // 20261012 ZJH 锚点下的机台点
    AsmMachineViewport out;                                                           // 20261012 ZJH 结果
    out.dScale = std::clamp(vp.dScale * dFactor, dMinScale, dMaxScale);               // 20261012 ZJH 夹在上下限里
    out.dOffX = ptAnchor.x() - vAnchor.dX * out.dScale;                               // 20261012 ZJH 锚点不动
    out.dOffY = ptAnchor.y() - vAnchor.dY * out.dScale;
    return out;   // 20261012 ZJH 交回
}

AsmMachineViewport asmMachinePan(const AsmMachineViewport& vp, const QPointF& ptDelta) {
    AsmMachineViewport out = vp;   // 20261012 ZJH 只动偏移
    out.dOffX += ptDelta.x();
    out.dOffY += ptDelta.y();
    return out;   // 20261012 ZJH 交回
}

QPointF asmMachineToScreen(const AsmMachineViewport& vp, const align::Vec2& v) {
    return QPointF(v.dX * vp.dScale + vp.dOffX, v.dY * vp.dScale + vp.dOffY);   // 20261012 ZJH 等比 + 平移（Y 同向）
}

align::Vec2 asmMachineFromScreen(const AsmMachineViewport& vp, const QPointF& pt) {
    if (!(vp.dScale > 0.0)) return align::Vec2{};   // 20261012 ZJH 视口退化：不出非有限数
    return align::Vec2{(pt.x() - vp.dOffX) / vp.dScale, (pt.y() - vp.dOffY) / vp.dScale};   // 20261012 ZJH 反算
}

QVector<AsmMachineLegendRow> asmMachineLegend(const assembly::AsmMachineScene& scene) {
    QVector<AsmMachineLegendRow> vec;   // 20261012 ZJH 结果
    bool bFov = false;                  // 20261012 ZJH 有对象 / 共用那份的视野
    bool bFovTarget = false;            // 20261012 ZJH 有目标那份的视野
    for (const assembly::AsmMachineFov& f : scene.vecFov) {
        if (f.eRole == assembly::AsmRole::Target) bFovTarget = true;
        else bFov = true;
    }
    bool bTarget = false;   // 20261012 ZJH 有目标 Mark
    bool bObject = false;   // 20261012 ZJH 有对象 Mark
    for (const assembly::AsmMachineMark& m : scene.vecMarks) {
        if (m.eRole == assembly::AsmRole::Target) bTarget = true;
        else bObject = true;
    }
    if (bFov) vec.push_back({AsmMachineItem::Fov, QCoreApplication::translate("AsmMachineRows", "相机视野")});
    if (bFovTarget) vec.push_back({AsmMachineItem::FovTarget, QCoreApplication::translate("AsmMachineRows", "相机视野（目标那份标定）")});
    if (bTarget) vec.push_back({AsmMachineItem::TargetMark, QCoreApplication::translate("AsmMachineRows", "目标 Mark")});
    if (bObject) vec.push_back({AsmMachineItem::ObjectMark, QCoreApplication::translate("AsmMachineRows", "对象 Mark")});
    if (!scene.vecBaselines.isEmpty()) vec.push_back({AsmMachineItem::Baseline, QCoreApplication::translate("AsmMachineRows", "基线（mm）")});
    // 20261012 ZJH 旋转中心总画（零位在原点）
    vec.push_back({AsmMachineItem::RotCenter, scene.bHasRotNow ? QCoreApplication::translate("AsmMachineRows", "旋转中心（零位 / 最近拍照时）")
                                                               : QCoreApplication::translate("AsmMachineRows", "旋转中心（零位）")});
    if (!scene.vecAxes.isEmpty()) {
        QString strStage;   // 20261012 ZJH 运控平台那一行
        switch (scene.eStage) {
        case align::StageKind::Uvw: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 UVW（连接点，零位）"); break;
        case align::StageKind::Dxy: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 θXY（零位）"); break;
        case align::StageKind::Xyd: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 XYθ（零位）"); break;
        }
        vec.push_back({AsmMachineItem::StageAxis, strStage});
    }
    if (scene.bRobot) vec.push_back({AsmMachineItem::Robot, QCoreApplication::translate("AsmMachineRows", "机械手工作范围")});
    if (!scene.vecOutline.isEmpty()) vec.push_back({AsmMachineItem::Outline, QCoreApplication::translate("AsmMachineRows", "工件外形")});
    return vec;   // 20261012 ZJH 交回
}

QString asmMachineSummary(const assembly::AsmMachineScene& scene) {
    QStringList lst;   // 20261012 ZJH 各段
    lst << QCoreApplication::translate("AsmMachineRows", "视野 %1").arg(scene.vecFov.size())
        << QCoreApplication::translate("AsmMachineRows", "Mark %1").arg(scene.vecMarks.size())
        << QCoreApplication::translate("AsmMachineRows", "基线 %1").arg(scene.vecBaselines.size());
    if (!scene.vecOutline.isEmpty()) lst << QCoreApplication::translate("AsmMachineRows", "外形 %1 条").arg(scene.vecOutline.size());
    if (scene.bRobot) lst << QCoreApplication::translate("AsmMachineRows", "机械手范围");
    return lst.join(QStringLiteral(" · "));   // 20261012 ZJH 交回
}

QString asmMachineHoverText(const align::Vec2& v) {
    return QCoreApplication::translate("AsmMachineRows", "X %1  Y %2 mm").arg(v.dX, 0, 'f', 3).arg(v.dY, 0, 'f', 3);   // 20261012 ZJH 机台系
}

double asmMachineScaleBarMm(double dScale, double dTargetPx) {
    if (!(dScale > 0.0) || !(dTargetPx > 0.0) || !std::isfinite(dScale) || !std::isfinite(dTargetPx)) return 0.0;   // 20261012 ZJH 不合法
    const double dTargetMm = dTargetPx / dScale;                        // 20261012 ZJH 目标像素合多少毫米
    const int nExp = static_cast<int>(std::floor(std::log10(dTargetMm)));   // 20261012 ZJH 数量级
    double dBest = 0.0;                                                 // 20261012 ZJH 选中的长度
    double dBestDiff = std::numeric_limits<double>::infinity();         // 20261012 ZJH 它与目标之差
    // 20261012 ZJH 在上下各一个数量级里挑 1 / 2 / 5 × 10ⁿ 中最接近的
    for (int e = nExp - 1; e <= nExp + 1; ++e) {
        for (double dM : {1.0, 2.0, 5.0}) {
            const double d = dM * std::pow(10.0, e);
            const double dDiff = std::fabs(d - dTargetMm);
            if (dDiff < dBestDiff) {
                dBest = d;
                dBestDiff = dDiff;
            }
        }
    }
    return dBest;   // 20261012 ZJH 交回
}

QString asmMachineScaleBarText(double dMm) {
    // 20261012 ZJH 一律 mm：1 及以上不带小数，以下按有效数字
    const QString strNum = dMm >= 1.0 ? QString::number(dMm, 'f', 0) : QString::number(dMm, 'g', 3);
    return QCoreApplication::translate("AsmMachineRows", "%1 mm").arg(strNum);
}

}  // namespace quartz::ui
