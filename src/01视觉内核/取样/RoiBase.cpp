// 20261026 ZJH P2-d1 按形状换算 ROI（见头文件）
#include "RoiBase.h"

#include "BaseTransform.h"   // 20261026 ZJH transformBasePoint / rotationOfBase / lengthScaleOfBase / radiusScaleOfBase（与工具运行时同一套）
#include "ModelBox.h"        // 20261109 ZJH R1：rect2 规格配老四键值时换成同一个框、转角 0

#include <algorithm>
#include <cmath>

namespace quartz::vision {

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261026 ZJH π

// 20261026 ZJH 角度折到 (−π/2, π/2]：rect2 转半圈是同一个框
double foldHalfTurn(double dPhi) {
    double d = std::fmod(dPhi, kPi);           // 20261026 ZJH 先折到 (−π, π)
    if (d <= -kPi / 2.0) d += kPi;              // 20261026 ZJH 下界
    if (d > kPi / 2.0) d -= kPi;                // 20261026 ZJH 上界
    return d;                                   // 20261026 ZJH 交回
}

// 20261026 ZJH 评审：角度折到 (−π, π]（HALCON 转框的口径；差 2π 的同一个框不算变了）
double foldFullTurn(double dPhi) {
    double d = std::fmod(dPhi + kPi, 2.0 * kPi);   // 20261026 ZJH 平移半圈后取模：(−2π, 2π)
    if (d <= 0.0) d += 2.0 * kPi;                  // 20261026 ZJH 落进 (0, 2π]
    return d - kPi;                                // 20261026 ZJH 平移回 (−π, π]
}

// 20261026 ZJH rect1 的四个键
QVariantMap rect1Of(double dR1, double dC1, double dR2, double dC2) {
    QVariantMap m;                                       // 20261026 ZJH 交回的框
    m.insert(QStringLiteral("r1"), std::min(dR1, dR2));   // 20261026 ZJH 上
    m.insert(QStringLiteral("c1"), std::min(dC1, dC2));   // 20261026 ZJH 左
    m.insert(QStringLiteral("r2"), std::max(dR1, dR2));   // 20261026 ZJH 下
    m.insert(QStringLiteral("c2"), std::max(dC1, dC2));   // 20261026 ZJH 右
    return m;  // 20261031 ZJH 返回规整后的正框（上 ≤ 下、左 ≤ 右）
}

// 20261026 ZJH rect2 的五个键（其余原样留着：roiRef 里可能带别的键）
QVariantMap rect2Of(QVariantMap m, double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    m.insert(QStringLiteral("row"), dRow);    // 20261026 ZJH 中心行
    m.insert(QStringLiteral("col"), dCol);    // 20261026 ZJH 中心列
    m.insert(QStringLiteral("phi"), dPhi);    // 20261026 ZJH 方向（弧度）
    m.insert(QStringLiteral("len1"), dLen1);  // 20261026 ZJH 半长
    m.insert(QStringLiteral("len2"), dLen2);  // 20261026 ZJH 半宽
    return m;  // 20261031 ZJH 返回写好五个键的转框
}

}   // namespace

// 20261031 ZJH 换算认不认得这种形状（正框、转框、圆）
bool roiBaseShapeKnown(const QString& strShape) {
    return strShape == QStringLiteral("rect1") || strShape == QStringLiteral("rect2") || strShape == QStringLiteral("circle");   // 20261026 ZJH 三种
}

// 20261031 ZJH 参考系里的 ROI 按基准摆到这一帧图上，供界面显示
RoiShown roiFromBase(const QString& strShape, const QVariantMap& roiRefIn, const HalconCpp::HHomMat2D& hoBase) {
    // 20261109 ZJH R1：rect2 规格配老四键值（匹配模型框的老配方）——按同一个框、转角 0 摆（ModelBox.h 口径）；别的原样
    const QVariantMap roiRef = (strShape == QStringLiteral("rect2")) ? abi::modelBoxAsRect2(roiRefIn) : roiRefIn;
    RoiShown out{strShape, roiRef};   // 20261026 ZJH 缺省原样（没认得的形状）
    if (strShape == QStringLiteral("rect2")) {   // 20261026 ZJH 转框：中心变换、方向加旋转、长宽按参考系方向缩放（同 CaliperTool / placeShapeRoi）
        const double dPhi = roiRef.value(QStringLiteral("phi")).toDouble();   // 20261026 ZJH 参考系里的方向
        // 20261031 ZJH 中心点按基准变换到这一帧
        const abi::BasePoint pt = abi::transformBasePoint(hoBase, roiRef.value(QStringLiteral("row")).toDouble(), roiRef.value(QStringLiteral("col")).toDouble());
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, dPhi);  // 20261031 ZJH 沿框方向的长度缩放
        // 20261031 ZJH 方向加上基准旋转，半长半宽乘各自方向的缩放
        out.roi = rect2Of(roiRef, pt.dRow, pt.dCol, dPhi + abi::rotationOfBase(hoBase), roiRef.value(QStringLiteral("len1")).toDouble() * sc.dAlongLen1,
                          roiRef.value(QStringLiteral("len2")).toDouble() * sc.dAlongLen2);
    } else if (strShape == QStringLiteral("circle")) {   // 20261026 ZJH 圆：中心变换、半径乘等效缩放
        // 20261031 ZJH 中心点按基准变换到这一帧
        const abi::BasePoint pt = abi::transformBasePoint(hoBase, roiRef.value(QStringLiteral("row")).toDouble(), roiRef.value(QStringLiteral("col")).toDouble());
        out.roi.insert(QStringLiteral("row"), pt.dRow);  // 20261031 ZJH 新中心行
        out.roi.insert(QStringLiteral("col"), pt.dCol);  // 20261031 ZJH 新中心列
        // 20261031 ZJH 半径乘等效缩放
        out.roi.insert(QStringLiteral("radius"), roiRef.value(QStringLiteral("radius")).toDouble() * abi::radiusScaleOfBase(hoBase));
    } else if (strShape == QStringLiteral("rect1")) {   // 20261026 ZJH 正框：运行时折成「方向 = 基准旋转」的转框（placeRect1Roi）
        // 20261031 ZJH 读出正框的上、左
        const double dR1 = roiRef.value(QStringLiteral("r1")).toDouble(), dC1 = roiRef.value(QStringLiteral("c1")).toDouble();
        // 20261031 ZJH 读出正框的下、右
        const double dR2 = roiRef.value(QStringLiteral("r2")).toDouble(), dC2 = roiRef.value(QStringLiteral("c2")).toDouble();
        const abi::BasePoint pt = abi::transformBasePoint(hoBase, 0.5 * (dR1 + dR2), 0.5 * (dC1 + dC2));   // 20261026 ZJH 中心
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, 0.0);   // 20261026 ZJH 参考系 φ = 0 的缩放
        const double dLen1 = 0.5 * std::abs(dC2 - dC1) * sc.dAlongLen1;        // 20261026 ZJH 列向半长
        const double dLen2 = 0.5 * std::abs(dR2 - dR1) * sc.dAlongLen2;        // 20261026 ZJH 行向半宽
        const double dTheta = abi::rotationOfBase(hoBase);                     // 20261026 ZJH 基准的旋转
        if (std::abs(foldHalfTurn(dTheta)) < kRoiRect1RotTolRad) {             // 20261026 ZJH 基本没转：照 rect1 柄（精确）
            out.roi = rect1Of(pt.dRow - dLen2, pt.dCol - dLen1, pt.dRow + dLen2, pt.dCol + dLen1);  // 20261031 ZJH 摆成正框
        } else {                                                               // 20261026 ZJH 转了：摆成 rect2 柄（与运行时那个转框一模一样）
            out.strShape = QStringLiteral("rect2");  // 20261031 ZJH 形状改成转框
            out.roi = rect2Of(QVariantMap(), pt.dRow, pt.dCol, dTheta, dLen1, dLen2);               // 20261031 ZJH 按基准旋转摆成转框
        }
    }
    return out;   // 20261026 ZJH 交回
}

// 20261031 ZJH 图上的 ROI 按逆基准写回参考系，参数是正框而图上转过时按外接框写并置 pBoxed
QVariantMap roiToBase(const QString& strParamShape, const RoiShown& shown, const HalconCpp::HHomMat2D& hoBase, bool* pBoxed) {
    if (pBoxed) *pBoxed = false;   // 20261026 ZJH 缺省没按外接框写
    const QVariantMap& roi = shown.roi;   // 20261026 ZJH 图上的框
    if (!roiBaseShapeKnown(shown.strShape)) return roi;   // 20261026 ZJH 没认得的形状：原样（评审：先判形状再求逆——奇异基准求逆会抛）
    const HalconCpp::HHomMat2D hoInv = hoBase.HomMat2dInvert();   // 20261026 ZJH 逆基准（像素口径的逆：拿逆矩阵再走一遍同一个变换）
    if (shown.strShape == QStringLiteral("circle")) {   // 20261026 ZJH 圆
        // 20261031 ZJH 中心点按逆基准变回参考系
        const abi::BasePoint pt = abi::transformBasePoint(hoInv, roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble());
        QVariantMap out = roi;   // 20261026 ZJH 别的键原样
        out.insert(QStringLiteral("row"), pt.dRow);     // 20261031 ZJH 参考系中心行
        out.insert(QStringLiteral("col"), pt.dCol);     // 20261031 ZJH 参考系中心列
        // 20261031 ZJH 半径除以等效缩放，缩放下限防除零
        out.insert(QStringLiteral("radius"), roi.value(QStringLiteral("radius")).toDouble() / std::max(1e-12, abi::radiusScaleOfBase(hoBase)));
        return out;   // 20261026 ZJH 交回
    }
    if (shown.strShape == QStringLiteral("rect1")) {   // 20261026 ZJH 图上是正框：中心逆变换、长宽除缩放
        // 20261031 ZJH 读出图上正框的上、左
        const double dR1 = roi.value(QStringLiteral("r1")).toDouble(), dC1 = roi.value(QStringLiteral("c1")).toDouble();
        // 20261031 ZJH 读出图上正框的下、右
        const double dR2 = roi.value(QStringLiteral("r2")).toDouble(), dC2 = roi.value(QStringLiteral("c2")).toDouble();
        const abi::BasePoint pt = abi::transformBasePoint(hoInv, 0.5 * (dR1 + dR2), 0.5 * (dC1 + dC2));   // 20261026 ZJH 中心
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, 0.0);   // 20261026 ZJH 参考系 φ = 0 的缩放
        const double dImgHalfW = 0.5 * std::abs(dC2 - dC1);   // 20261026 ZJH 图上半宽（列向）
        const double dImgHalfH = 0.5 * std::abs(dR2 - dR1);   // 20261026 ZJH 图上半高（行向）
        const double dTheta = abi::rotationOfBase(hoBase);     // 20261026 ZJH 基准的旋转
        if (std::abs(foldHalfTurn(dTheta)) < kRoiRect1RotTolRad) {   // 20261026 ZJH 基本没转：精确
            const double dHalfW = dImgHalfW / std::max(1e-12, sc.dAlongLen1);   // 20261026 ZJH 参考系半宽
            const double dHalfH = dImgHalfH / std::max(1e-12, sc.dAlongLen2);   // 20261026 ZJH 参考系半高
            // 20261031 ZJH 返回参考系里的正框
            return rect1Of(pt.dRow - dHalfH, pt.dCol - dHalfW, pt.dRow + dHalfH, pt.dCol + dHalfW);
        }
        // 20261026 ZJH 基准转了、图上画的是正框（新画的那一下）：运行时的框跟着基准转——按能盖住画的那块的转框写（同取样 rect1ToBase），说一声
        if (pBoxed) *pBoxed = true;  // 20261031 ZJH 告诉调用方是按外接框写的
        const double dCos = std::abs(std::cos(dTheta)), dSin = std::abs(std::sin(dTheta));   // 20261026 ZJH 旋转系里的外接
        const double dHalfW = (dImgHalfW * dCos + dImgHalfH * dSin) / std::max(1e-12, sc.dAlongLen1);   // 20261026 ZJH 参考系半宽
        const double dHalfH = (dImgHalfW * dSin + dImgHalfH * dCos) / std::max(1e-12, sc.dAlongLen2);   // 20261026 ZJH 参考系半高
        // 20261031 ZJH 返回能盖住画框的参考系正框
        return rect1Of(pt.dRow - dHalfH, pt.dCol - dHalfW, pt.dRow + dHalfH, pt.dCol + dHalfW);
    }
    // 20261026 ZJH 图上是转框：先回到参考系的转框（同取样 touchRoiToBase）
    // 20261031 ZJH 中心点按逆基准变回参考系
    const abi::BasePoint pt = abi::transformBasePoint(hoInv, roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble());
    const double dPhiRef = foldFullTurn(roi.value(QStringLiteral("phi")).toDouble() - abi::rotationOfBase(hoBase));   // 20261026 ZJH 参考系里的方向（折到 (−π, π]）
    const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, dPhiRef);  // 20261031 ZJH 沿参考系方向的长度缩放
    const double dLen1 = roi.value(QStringLiteral("len1")).toDouble() / std::max(1e-12, sc.dAlongLen1);   // 20261026 ZJH 参考系半长
    const double dLen2 = roi.value(QStringLiteral("len2")).toDouble() / std::max(1e-12, sc.dAlongLen2);   // 20261026 ZJH 参考系半宽
    if (strParamShape != QStringLiteral("rect1")) return rect2Of(roi, pt.dRow, pt.dCol, dPhiRef, dLen1, dLen2);   // 20261026 ZJH 参数本来是 rect2
    // 20261026 ZJH 参数是 rect1：角度回到 0（或 90°：长宽对调）就精确；转过了按外接框
    const double dFold = foldHalfTurn(dPhiRef);   // 20261026 ZJH 折到 (−90°, 90°]
    // 20261031 ZJH 角度近于 0：长宽照原样写成正框
    if (std::abs(dFold) < kRoiRect1RotTolRad) return rect1Of(pt.dRow - dLen2, pt.dCol - dLen1, pt.dRow + dLen2, pt.dCol + dLen1);
    // 20261031 ZJH 角度近于 90°：长宽对调写成正框
    if (std::abs(std::abs(dFold) - kPi / 2.0) < kRoiRect1RotTolRad) return rect1Of(pt.dRow - dLen1, pt.dCol - dLen2, pt.dRow + dLen1, pt.dCol + dLen2);
    if (pBoxed) *pBoxed = true;   // 20261026 ZJH 被人转过了
    const double dCos = std::abs(std::cos(dPhiRef)), dSin = std::abs(std::sin(dPhiRef));   // 20261026 ZJH 外接框
    const double dHalfW = dLen1 * dCos + dLen2 * dSin;   // 20261026 ZJH 列向
    const double dHalfH = dLen1 * dSin + dLen2 * dCos;   // 20261026 ZJH 行向
    // 20261031 ZJH 其余角度：返回外接正框
    return rect1Of(pt.dRow - dHalfH, pt.dCol - dHalfW, pt.dRow + dHalfH, pt.dCol + dHalfW);
}

}   // namespace quartz::vision
