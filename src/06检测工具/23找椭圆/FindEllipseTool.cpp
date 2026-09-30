#include "FindEllipseTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/rectOverlay/centerOutsideImage 的唯一出处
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

QVector<abi::FieldDesc> FindEllipseTool::outputFields() const {
    return {field("row", "中心行", QMetaType::Double, "px"), field("col", "中心列", QMetaType::Double, "px"),
            field("angle", "长轴角度", QMetaType::Double, "°"),
            field("radius1", "长半轴", QMetaType::Double, "px"), field("radius2", "短半轴", QMetaType::Double, "px"),
            // 20260913 ZJH 圆度比单独成一个字段而不是让下游自己除：它是本节点的主判据，
            // 要能直接挂进检查项、能被几何运算引用，也要在结果面板上一眼看见
            field("ratio", "圆度比", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus FindEllipseTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖。不先写的话上一帧的读数
    // 会挂在表里被下游当成本帧的
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"row", "col", "angle", "radius1", "radius2", "ratio"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("FindEllipseTool", "没有输入图：%1").arg(m_params.imageFrom());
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
            m_model.ClearMetrologyObject("all");   // 位姿随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const EllipseRoi roi = m_params.roi();
        // 20260913 ZJH ROI 过基准系：中心走**像素口径**（abi::transformBasePoint），角度加基准旋转，
        // 两个半轴跟着基准尺度走。与八个带 ROI 的算子同一套约定（口径判定见 abi/BaseTransform.h）。
        // 半轴用 lengthScaleOfBase（沿 phi / 垂直 phi 两个方向各自的倍数）而不是找圆那个 radiusScaleOfBase：
        // 椭圆本来就区分长短轴，各向异性基准下两个方向的缩放本就该不同，正好用得上；
        // 找圆只有一个半径、没法分方向，那里才必须退回 sqrt(|det M|) 的等效半径
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);
        const double dR1Expected = roi.dRadius1 * sc.dAlongLen1;
        const double dR2Expected = roi.dRadius2 * sc.dAlongLen2;
        // 中心出图是**正常业务情形**（零件缺失、来料偏位），判业务 NG 而不是让 HALCON 抛异常记 Failed
        if (centerOutsideImage(ptBase.dRow, ptBase.dCol, static_cast<double>(nW), static_cast<double>(nH))) {
            ctx.strError = QCoreApplication::translate("FindEllipseTool", "期望椭圆中心 (%1, %2) 被基准推出图外")
                               .arg(ptBase.dRow, 0, 'f', 1).arg(ptBase.dCol, 0, 'f', 1);
            return abi::ToolStatus::Ok;
        }
        // 20260913 ZJH GenParam 名单与找圆一致（已核实 add_metrology_object_ellipse_measure 的
        // GenParamName「List of values」表含 num_measures / measure_transition / min_score /
        // distance_threshold / rand_seed / measure_interpolation）；measure_sigma 是**位置参数**、
        // 不在这张表内，塞进 GenParam 会被 HALCON 当未知参数名拒绝。
        // HTuple 没有多个 const char* 的构造重载，只能 Append 逐个拼（HTuple.h 确认）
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
        const Hlong nIndex = m_model.AddMetrologyObjectEllipseMeasure(
            ptBase.dRow, ptBase.dCol, dPhi, dR1Expected, dR2Expected,
            m_params.measureLength1(), m_params.measureLength2(), m_params.sigma(), m_params.threshold(),
            htNames, htValues);
        m_model.ApplyMetrologyModel(img);
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");

        QVector<abi::OverlayItem> ov;
        double dFitRow = dNaN, dFitCol = dNaN, dFitPhi = dNaN, dR1 = dNaN, dR2 = dNaN, dRatio = dNaN;
        if (htResult.Length() >= 5) {
            dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dFitPhi = htResult[2].D();
            dR1 = htResult[3].D();     dR2 = htResult[4].D();
            // 圆度比恒在 (0, 1]：HALCON 约定 Radius1 ≥ Radius2，参数层也拦住了填反的情形
            if (dR1 > 0.0) dRatio = dR2 / dR1;
        } else {
            ctx.strError = QCoreApplication::translate("FindEllipseTool", "椭圆拟合失败（minScore=%1）：点数不足或期望椭圆离真实轮廓太远").arg(m_params.minScore());
        }
        // 角度口径与拟合直线/位置修正同源（行向下为正，逆时针为正）：HALCON 的 Phi 所指的方向是
        // (−sinφ, cosφ)，而本项目的角度定义是 atan2(−Δrow, Δcol)，代进去正好还原成 φ——
        // 所以这里只需把弧度换成度，不需要取负
        const double dAngleDeg = std::isnan(dFitPhi) ? dNaN : dFitPhi * kRadToDeg;

        const bool bR1Ok = abi::CheckItem::inRange(dR1, m_params.radius1Min(), m_params.radius1Max());
        const bool bR2Ok = abi::CheckItem::inRange(dR2, m_params.radius2Min(), m_params.radius2Max());
        const bool bRatioOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        const bool bOk = bR1Ok && bR2Ok && bRatioOk;

        if (!std::isnan(dR1)) {
            // 20260913 ZJH OverlayKind 没有 Ellipse 这一档（叠加是「算子只说几何、界面只管画」的窄接口，
            // 加一档要改 abi 与所有消费方）。折线近似 96 段：一个直径 200 px 的椭圆上，
            // 相邻两点间距约 6.5 px，弦高误差 < 0.06 px，肉眼与截图都看不出折角
            constexpr int kSeg = 96;
            abi::OverlayItem el; el.kind = abi::OverlayKind::Polyline;
            el.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            el.pts.reserve(kSeg + 1);
            const double dCos = std::cos(dFitPhi), dSin = std::sin(dFitPhi);
            for (int k = 0; k <= kSeg; ++k) {
                const double t = 2.0 * kPi * (static_cast<double>(k) / kSeg);
                const double u = dR1 * std::cos(t), w = dR2 * std::sin(t);   // 椭圆自身坐标系
                // 转回图坐标：长轴方向 (−sinφ, cosφ)、短轴方向 (cosφ, sinφ)（两者正交，与 rect2 同一套约定）
                el.pts.push_back(QPointF(dFitCol + u * dCos + w * dSin, dFitRow - u * dSin + w * dCos));
            }
            ov.push_back(el);
            // 量测到的边缘点连成折线（青）：现场看得出哪一段没量到
            HalconCpp::HTuple htMRow, htMCol;
            m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            const Hlong nPts = htMRow.Length();
            // 只 reserve、不改取值方式：HTuple::DArr()/LArr() 要求整个元组是单一元素类型的连续数组，
            // 而 HALCON 出参不保证同型，用它会当场抛 #2「Illegal operation on tuple」（A3-T3 的定稿）
            pts.pts.reserve(static_cast<int>(nPts));
            for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);
        }

        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngleDeg});
        table.setScalar(ctx.strNode, QStringLiteral("radius1"), {dR1});
        table.setScalar(ctx.strNode, QStringLiteral("radius2"), {dR2});
        table.setScalar(ctx.strNode, QStringLiteral("ratio"), {dRatio});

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
        addItem(QStringLiteral("长半轴"), "radius1", dR1, m_params.radius1Min(), m_params.radius1Max(), "px", bR1Ok);
        addItem(QStringLiteral("短半轴"), "radius2", dR2, m_params.radius2Min(), m_params.radius2Max(), "px", bR2Ok);
        addItem(QStringLiteral("圆度比"), "ratio", dRatio, m_params.ratioMin(), m_params.ratioMax(), "", bRatioOk);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;   // 拟合不出是业务结果，不是设备故障
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;   // 模型状态不明就重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
