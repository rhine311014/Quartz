#include "GrayTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
namespace quartz::tools {
namespace {
// 20260913 ZJH A4-T1：几何与口径搬进 00公共/ToolHelpers.h（三形状 rect1/rect2/circle 归一）。
// 这里只留一个别名与一层薄包装：调用点（run() 里的 placeRoi(...)）一个字不用改，
// 而「ROI 怎么过基准系」从此只有一处实现——A1-T4 给半长补尺度那种改动不会再漏文件
using PlacedRoi = PlacedShape;
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }
}
QVector<abi::FieldDesc> GrayTool::outputFields() const {
    return {field("value", "统计值", QMetaType::Double), field("mean", "均值", QMetaType::Double), field("deviation", "标准差", QMetaType::Double),
            field("min", "最小", QMetaType::Double), field("max", "最大", QMetaType::Double), field("range", "极差", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus GrayTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("min"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("max"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("range"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 20260905 ZJH 出图预检在生成区域之前：ROI 完全在图外时不必再算统计量，直接判业务 NG
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
        else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dMean = dNaN, dDev = dNaN, dMin = dNaN, dMax = dNaN, dRange = dNaN;
        if (!bOutside) {
            const HalconCpp::HRegion reg = roiRegion(p);
            // 20260905 ZJH HALCON 偏差（HRegion.h 确认）：Intensity 与 brief 假设一致——
            // `HTuple Intensity(const HImage& Image, HTuple* Deviation) const;`，返回值给 Mean、出参给 Deviation。
            // 但 MinMaxGray 与 brief 假设不同：brief 写的是 `htMin = reg.MinMaxGray(img, percent, &htMax, &htRange)`，
            // 误以为 Min 由返回值给出；实际签名是
            // `void MinMaxGray(const HImage& Image, const HTuple& Percent, HTuple* Min, HTuple* Max, HTuple* Range) const;`——
            // void，Min/Max/Range 三个全部是出参指针，没有返回值这一说，按 brief 写法编不过
            HalconCpp::HTuple htDev;
            const HalconCpp::HTuple htMean = reg.Intensity(img, &htDev);
            HalconCpp::HTuple htMin, htMax, htRange;
            reg.MinMaxGray(img, m_params.percent(), &htMin, &htMax, &htRange);
            // 20260905 ZJH 空区域时这些 HTuple 长度是 0，直接下标会越界；ROI 与图相交为空（预检没拦住的边界情形）会走到这
            if (htMean.Length() > 0) { dMean = htMean[0].D(); dDev = htDev[0].D(); }
            if (htMin.Length() > 0)  { dMin = htMin[0].D(); dMax = htMax[0].D(); dRange = htRange[0].D(); }
        }
        // 20260905 ZJH 选中的统计量同时写进 value：判定只认一个键，下游也只认一个键，
        // 不必知道用户选了哪个统计量
        const QString strStat = m_params.statistic();
        double dValue = dNaN;
        if      (strStat == QStringLiteral("mean"))      dValue = dMean;
        else if (strStat == QStringLiteral("deviation")) dValue = dDev;
        else if (strStat == QStringLiteral("min"))       dValue = dMin;
        else if (strStat == QStringLiteral("max"))       dValue = dMax;
        else                                             dValue = dRange;
        const bool bOk = abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dDev});
        table.setScalar(ctx.strNode, QStringLiteral("min"), {dMin});
        table.setScalar(ctx.strNode, QStringLiteral("max"), {dMax});
        table.setScalar(ctx.strNode, QStringLiteral("range"), {dRange});
        abi::CheckItem itValue;
        itValue.strName = QStringLiteral("统计值"); itValue.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        itValue.dValue = dValue; itValue.dMin = m_params.valueMin(); itValue.dMax = m_params.valueMax(); itValue.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itValue}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
