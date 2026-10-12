// 20261012 ZJH Q8 机台示意视图的纯函数（见 AsmMachineRows.h）
#include "AsmMachineRows.h"

#include <QCoreApplication>   // QCoreApplication::translate：图例与摘要文字
#include <QStringList>
#include <algorithm>          // std::min / std::clamp
#include <cmath>              // std::floor / std::log10 / std::pow / std::isfinite / std::round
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
    AsmMachineViewport vpOut;                                                         // 20261012 ZJH 结果
    vpOut.dScale = std::clamp(vp.dScale * dFactor, dMinScale, dMaxScale);             // 20261012 ZJH 夹在上下限里
    vpOut.dOffX = ptAnchor.x() - vAnchor.dX * vpOut.dScale;                           // 20261012 ZJH 锚点不动
    vpOut.dOffY = ptAnchor.y() - vAnchor.dY * vpOut.dScale;
    return vpOut;   // 20261012 ZJH 交回
}

AsmMachineViewport asmMachinePan(const AsmMachineViewport& vp, const QPointF& ptDelta) {
    AsmMachineViewport vpOut = vp;   // 20261012 ZJH 只动偏移
    vpOut.dOffX += ptDelta.x();
    vpOut.dOffY += ptDelta.y();
    return vpOut;   // 20261012 ZJH 交回
}

QPointF asmMachineToScreen(const AsmMachineViewport& vp, const align::Vec2& v) {
    return QPointF(v.dX * vp.dScale + vp.dOffX, v.dY * vp.dScale + vp.dOffY);   // 20261012 ZJH 等比 + 平移（Y 同向）
}

align::Vec2 asmMachineFromScreen(const AsmMachineViewport& vp, const QPointF& pt) {
    if (!(vp.dScale > 0.0)) return align::Vec2{};   // 20261012 ZJH 视口退化：不出非有限数
    return align::Vec2{(pt.x() - vp.dOffX) / vp.dScale, (pt.y() - vp.dOffY) / vp.dScale};   // 20261012 ZJH 反算
}

QVector<AsmMachineLegendRow> asmMachineLegend(const assembly::AsmMachineScene& scene) {
    QVector<AsmMachineLegendRow> vecRows;   // 20261012 ZJH 结果
    bool bFov = false;                  // 20261012 ZJH 有对象 / 共用那份的视野
    bool bFovTarget = false;            // 20261012 ZJH 有目标那份的视野
    for (const assembly::AsmMachineFov& f : scene.vecFov) {
        if (f.eRole == assembly::AsmRole::Target) bFovTarget = true;
        else bFov = true;
    }
    bool bTarget = false;   // 20261012 ZJH 有目标 Mark
    bool bObject = false;   // 20261012 ZJH 有对象 Mark
    for (const assembly::AsmMachineMark& mk : scene.vecMarks) {
        if (mk.eRole == assembly::AsmRole::Target) bTarget = true;
        else bObject = true;
    }
    if (bFov) vecRows.push_back({AsmMachineItem::Fov, QCoreApplication::translate("AsmMachineRows", "相机视野")});
    if (bFovTarget) vecRows.push_back({AsmMachineItem::FovTarget, QCoreApplication::translate("AsmMachineRows", "相机视野（目标那份标定）")});
    if (bTarget) vecRows.push_back({AsmMachineItem::TargetMark, QCoreApplication::translate("AsmMachineRows", "目标 Mark")});
    if (bObject) vecRows.push_back({AsmMachineItem::ObjectMark, QCoreApplication::translate("AsmMachineRows", "对象 Mark")});
    if (!scene.vecBaselines.isEmpty()) vecRows.push_back({AsmMachineItem::Baseline, QCoreApplication::translate("AsmMachineRows", "基线（mm）")});
    // 20261012 ZJH 旋转中心总画（零位在原点）
    vecRows.push_back({AsmMachineItem::RotCenter, scene.bHasRotNow ? QCoreApplication::translate("AsmMachineRows", "旋转中心（零位 / 最近拍照时）")
                                                                   : QCoreApplication::translate("AsmMachineRows", "旋转中心（零位）")});
    if (!scene.vecAxes.isEmpty()) {
        QString strStage;   // 20261012 ZJH 运控平台那一行
        switch (scene.eStage) {
        case align::StageKind::Uvw: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 UVW（连接点，零位）"); break;
        case align::StageKind::Dxy: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 θXY（零位）"); break;
        case align::StageKind::Xyd: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 XYθ（零位）"); break;
        case align::StageKind::Robot: strStage = QCoreApplication::translate("AsmMachineRows", "运控平台 机械手 X / Y / Rz（零位）"); break;   // 20261012 ZJH Q9a
        }
        vecRows.push_back({AsmMachineItem::StageAxis, strStage});
    }
    // 20261012 ZJH Q9a 评审 B-M4：机械手平台的圆环是工作范围（下发会被拦）；别的平台是机台设置里旁边那台机械手的示意
    if (scene.bRobot) {
        vecRows.push_back({AsmMachineItem::Robot, scene.eStage == align::StageKind::Robot ? QCoreApplication::translate("AsmMachineRows", "机械手工作范围")
                                                                                             : QCoreApplication::translate("AsmMachineRows", "旁边的机械手（示意）")});
    }
    if (!scene.vecOutline.isEmpty()) vecRows.push_back({AsmMachineItem::Outline, QCoreApplication::translate("AsmMachineRows", "工件外形")});
    return vecRows;   // 20261012 ZJH 交回
}

QString asmMachineSummary(const assembly::AsmMachineScene& scene) {
    QStringList lstParts;   // 20261012 ZJH 各段
    lstParts << QCoreApplication::translate("AsmMachineRows", "视野 %1").arg(scene.vecFov.size())
        << QCoreApplication::translate("AsmMachineRows", "Mark %1").arg(scene.vecMarks.size())
        << QCoreApplication::translate("AsmMachineRows", "基线 %1").arg(scene.vecBaselines.size());
    if (!scene.vecOutline.isEmpty()) lstParts << QCoreApplication::translate("AsmMachineRows", "外形 %1 条").arg(scene.vecOutline.size());
    // 20261012 ZJH Q9a 评审 B-M4：同图例的两种叫法
    if (scene.bRobot) lstParts << (scene.eStage == align::StageKind::Robot ? QCoreApplication::translate("AsmMachineRows", "机械手范围") : QCoreApplication::translate("AsmMachineRows", "旁边的机械手"));
    return lstParts.join(QStringLiteral(" · "));   // 20261012 ZJH 交回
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
            const double dLen = dM * std::pow(10.0, e);    // 20261012 ZJH 候选长度
            const double dDiff = std::fabs(dLen - dTargetMm);   // 20261012 ZJH 与目标之差
            if (dDiff < dBestDiff) {
                dBest = dLen;
                dBestDiff = dDiff;
            }
        }
    }
    return dBest;   // 20261012 ZJH 交回
}

align::Vec2 asmMachineUnfollowAnchor(const assembly::AsmMachineScene& scene) {
    align::Vec2 vAnchor;   // 20261012 ZJH 跟随时外形放在哪（没有目标 Mark 时留原点）
    assembly::asmMachineTargetCentroid(scene, &vAnchor);
    const double dScale = std::pow(10.0, kAsmMachineSpinDecimals);   // 20261012 ZJH 10 的小数位次方
    return align::Vec2{std::round(vAnchor.dX * dScale) / dScale, std::round(vAnchor.dY * dScale) / dScale};   // 20261012 ZJH 按显示精度取整
}

QString asmMachineScaleBarText(double dMm) {
    // 20261012 ZJH 一律 mm：1 及以上不带小数，以下按有效数字
    const QString strNum = dMm >= 1.0 ? QString::number(dMm, 'f', 0) : QString::number(dMm, 'g', 3);
    return QCoreApplication::translate("AsmMachineRows", "%1 mm").arg(strNum);
}

}  // namespace quartz::ui
