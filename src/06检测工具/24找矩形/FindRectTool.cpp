#include "FindRectTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/rectOverlay/centerOutsideImage/angularDiffDeg 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;
}   // namespace

QVector<abi::FieldDesc> FindRectTool::outputFields() const {
    return {field("row", "中心行", QMetaType::Double, "px"), field("col", "中心列", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "deg"),
            // 20260913 ZJH 「边长1/2」而不是「宽/高」：宽高在图上没有固定含义（零件一转就互换），
            // 而 1/2 是绑在 ROI 的角度方向上的，零件转过来时仍然对应同一条边
            field("length1", "边长1", QMetaType::Double, "px"), field("length2", "边长2", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus FindRectTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"row", "col", "angle", "length1", "length2"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("FindRectTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nW = img.Width(), nH = img.Height();
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();
            m_model.SetMetrologyModelImageSize(nW, nH);
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;
        } else {
            m_model.ClearMetrologyObject("all");
        }
        const RectRoi roi = m_params.roi();
        // ROI 过基准系：中心走像素口径、角度加基准旋转、半边长按两个方向各自的尺度缩放
        //（与八个带 ROI 的算子同一套约定，口径判定见 abi/BaseTransform.h）
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dPhiExpected = roi.dPhi + abi::rotationOfBase(ctx.hoBase);
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);
        const double dHalf1 = roi.dLen1 * sc.dAlongLen1;
        const double dHalf2 = roi.dLen2 * sc.dAlongLen2;
        if (centerOutsideImage(ptBase.dRow, ptBase.dCol, static_cast<double>(nW), static_cast<double>(nH))) {
            ctx.strError = QCoreApplication::translate("FindRectTool", "期望矩形中心 (%1, %2) 被基准推出图外")
                               .arg(ptBase.dRow, 0, 'f', 1).arg(ptBase.dCol, 0, 'f', 1);
            return abi::ToolStatus::Ok;   // 业务 NG，不是设备故障
        }
        // GenParam 名单与找圆/找椭圆一致（已核实 add_metrology_object_rectangle2_measure 的
        // GenParamName「List of values」表含这六个键）；measure_sigma 是位置参数、不在表内
        HalconCpp::HTuple htNames;
        htNames.Append("num_measures");
        htNames.Append("measure_transition");
        htNames.Append("min_score");
        htNames.Append("distance_threshold");
        htNames.Append("rand_seed");
        htNames.Append("measure_interpolation");
        HalconCpp::HTuple htValues;
        htValues.Append(static_cast<Hlong>(m_params.numMeasures()));
        htValues.Append(m_params.transition().toStdString().c_str());
        htValues.Append(m_params.minScore());
        htValues.Append(m_params.distanceThreshold());
        htValues.Append(static_cast<Hlong>(m_params.randSeed()));
        htValues.Append(m_params.interpolation().toStdString().c_str());
        const Hlong nIndex = m_model.AddMetrologyObjectRectangle2Measure(
            ptBase.dRow, ptBase.dCol, dPhiExpected, dHalf1, dHalf2,
            m_params.measureLength1(), m_params.measureLength2(), m_params.sigma(), m_params.threshold(),
            htNames, htValues);
        m_model.ApplyMetrologyModel(img);
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");

        QVector<abi::OverlayItem> ov;
        double dFitRow = dNaN, dFitCol = dNaN, dFitPhi = dNaN, dLen1 = dNaN, dLen2 = dNaN;
        if (htResult.Length() >= 5) {
            dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dFitPhi = htResult[2].D();
            dLen1 = htResult[3].D();   dLen2 = htResult[4].D();
        } else {
            ctx.strError = QCoreApplication::translate("FindRectTool", "矩形拟合失败（minScore=%1）：点数不足或期望矩形离真实边太远").arg(m_params.minScore());
        }
        // 角度口径与拟合直线同源：HALCON 的 Phi 所指方向是 (−sinφ, cosφ)，而本项目的角度定义
        // 是 atan2(−Δrow, Δcol)，代进去正好还原成 φ，所以只换单位、不取负。
        // 归一到 [−90, 90]：φ 与 φ+180 是**同一个矩形**，不归一的话同一个零件会时而报 5°、时而报 185°
        double dAngleDeg = dNaN;
        if (!std::isnan(dFitPhi)) {
            dAngleDeg = dFitPhi * kRadToDeg;
            if (dAngleDeg > 90.0)  dAngleDeg -= 180.0;
            if (dAngleDeg < -90.0) dAngleDeg += 180.0;
        }
        // 输出的是**整条边长**（2×半边长）而不是半边长：现场图纸上标的是边长，
        // 让用户在判定里填半边长等于逼他每次心算除以 2
        const double dEdge1 = std::isnan(dLen1) ? dNaN : dLen1 * 2.0;
        const double dEdge2 = std::isnan(dLen2) ? dNaN : dLen2 * 2.0;

        const bool bW = abi::CheckItem::inRange(dEdge1, m_params.widthMin(), m_params.widthMax());
        const bool bH = abi::CheckItem::inRange(dEdge2, m_params.heightMin(), m_params.heightMax());
        // 20260913 ZJH 角度判定走「参考角 + 容差」，参考角就是期望 ROI 自身的角度。
        // 不能用 inRange：角度是循环量，线性窗口在 ±90° 环绕点必然留盲区（裁定见 ToolHelpers.h）
        const double dRefDeg = dPhiExpected * kRadToDeg;
        const double dDiff = angularDiffDeg(dAngleDeg, dRefDeg);
        const bool bA = !std::isnan(dDiff) && (m_params.angleTol() >= 1e9 || dDiff <= m_params.angleTol());
        const bool bOk = bW && bH && bA;

        if (!std::isnan(dLen1)) {
            ov.push_back(rectOverlay(dFitRow, dFitCol, dFitPhi, dLen1, dLen2));
            ov.back().color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            // 量测到的边缘点连成折线（青）：现场看得出哪一条边没量到
            HalconCpp::HTuple htMRow, htMCol;
            m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            const Hlong nPts = htMRow.Length();
            // 只 reserve、不改取值方式（A3-T3 的定稿，理由见找圆的同段注释）
            pts.pts.reserve(static_cast<int>(nPts));
            for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);
        }

        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngleDeg});
        table.setScalar(ctx.strNode, QStringLiteral("length1"), {dEdge1});
        table.setScalar(ctx.strNode, QStringLiteral("length2"), {dEdge2});

        QVector<abi::CheckItem> items;
        auto addItem = [&](const QString& strName, const char* szField, double dValue,
                           double dLo, double dHi, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;
            it.strName = strName;
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));
            it.dValue = dValue; it.dMin = dLo; it.dMax = dHi;
            it.strUnit = QString::fromUtf8(szUnit);   /* 20260930 ZJH P6g 前置修复：按 UTF-8 转 */ it.bOk = bItemOk;
            items.push_back(it);
        };
        addItem(QStringLiteral("边长1"), "length1", dEdge1, m_params.widthMin(), m_params.widthMax(), "px", bW);
        addItem(QStringLiteral("边长2"), "length2", dEdge2, m_params.heightMin(), m_params.heightMax(), "px", bH);
        // 与拟合直线同款：检查项填的是**角差**（偏离参考角多少度），不是绝对角度——
        // 现场看「偏了 X 度」比看绝对角度直接得多，下限恒 0（角差非负）、上限是容差
        addItem(QStringLiteral("角度"), "angle", dDiff, 0.0, m_params.angleTol(), "deg", bA);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
