#include "FindCircleTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
}
QVector<abi::FieldDesc> FindCircleTool::outputFields() const {
    return {field("row", "圆心行", QMetaType::Double, "px"), field("col", "圆心列", QMetaType::Double, "px"), field("radius", "半径", QMetaType::Double, "px"), field("diameter", "直径", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus FindCircleTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nW = img.Width(), nH = img.Height();
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();
            m_model.SetMetrologyModelImageSize(nW, nH);
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;
        } else {
            m_model.ClearMetrologyObject("all");   // 20260903 ZJH 圆心随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const CircleRoi roi = m_params.roi();
        double dRow = 0, dCol = 0;
        // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
        // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
        // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        dRow = ptBase.dRow;
        dCol = ptBase.dCol;
        // 20260903 ZJH HALCON 偏差（HTuple.h 确认）：HTuple 没有三个 const char* 的构造重载，
        // htNames("num_measures","measure_transition","min_score") 编不过；改用 Append 逐个拼，跟 htValues 手法一致
        HalconCpp::HTuple htNames;
        htNames.Append("num_measures");
        htNames.Append("measure_transition");
        htNames.Append("min_score");
        HalconCpp::HTuple htValues;
        htValues.Append(static_cast<Hlong>(m_params.numMeasures()));
        htValues.Append(m_params.transition().toStdString().c_str());
        htValues.Append(m_params.minScore());
        // 20260903 ZJH HALCON 偏差（HMetrologyModel.h 确认）：AddMetrologyObjectCircleMeasure 返回 Hlong，不是 HTuple；
        // 存 Hlong 直传——GetMetrologyObjectResult 有 (Hlong Index, const char* Instance, …) 的精确重载；
        // GetMetrologyObjectMeasures 没有 Hlong 重载，但 HTuple(Hlong) 非 explicit，隐式转换匹配 (const HTuple&, …) 重载
        const Hlong nIndex = m_model.AddMetrologyObjectCircleMeasure(dRow, dCol, roi.dRadius, m_params.measureLength1(), m_params.measureLength2(), 1.0, m_params.threshold(), htNames, htValues);
        m_model.ApplyMetrologyModel(img);
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");
        QVector<abi::OverlayItem> ov;
        double dFitRow = dNaN, dFitCol = dNaN, dRadius = dNaN;
        if (htResult.Length() >= 3) { dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dRadius = htResult[2].D(); }
        else ctx.strError = QStringLiteral("圆拟合失败（minScore=%1）").arg(m_params.minScore());
        const double dDiameter = std::isnan(dRadius) ? dNaN : dRadius * 2.0;
        const bool bOk = abi::CheckItem::inRange(dDiameter, m_params.diameterMin(), m_params.diameterMax());
        if (!std::isnan(dRadius)) {
            abi::OverlayItem circle; circle.kind = abi::OverlayKind::Circle; circle.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            circle.dRow = dFitRow; circle.dCol = dFitCol; circle.dRadius = dRadius;
            ov.push_back(circle);
            // 20260903 ZJH 量测到的边缘点连成折线（青）：现场看得出哪一段没量到
            HalconCpp::HTuple htMRow, htMCol;
            m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            for (Hlong i = 0; i < htMRow.Length(); ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);
        }
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});
        table.setScalar(ctx.strNode, QStringLiteral("radius"), {dRadius});
        table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dDiameter});
        abi::CheckItem item;
        item.strName = QStringLiteral("直径"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("diameter"));
        item.dValue = dDiameter; item.dMin = m_params.diameterMin(); item.dMax = m_params.diameterMax(); item.strUnit = QStringLiteral("px"); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;   // 20260903 ZJH 模型状态不明就重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
