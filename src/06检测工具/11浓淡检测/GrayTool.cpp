#include "GrayTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260905 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
// 20260905 ZJH HALCON 偏差（HHomMat2D.h 确认）：HomMat2dToAffinePar 实际只有 5 个出参指针（Sy/Phi/Theta/Tx/Ty），
// 第一个输出 Sx 由返回值给出，不是 6 出参形式；本函数只要 Phi，sx 拿到即弃，标 [[maybe_unused]] 避免 /W4 C4189
double rotationOf(const HalconCpp::HHomMat2D& mat) {
    double sy = 1, phi = 0, theta = 0, tx = 0, ty = 0;
    [[maybe_unused]] const double sx = mat.HomMat2dToAffinePar(&sy, &phi, &theta, &tx, &ty);
    return phi;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260905 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260905 ZJH 出图预检：ROI 被基准系推出图外是正常业务情形（零件缺失、来料偏位、定位到别处），
// 判业务 NG 而不是让 HALCON 抛异常记 Failed——现场看错误码看不懂，运行画面会画成故障色而非 NG 色，notOk 统计也串味。
// 判据只有一条「中心是否出图」，这就够了：矩形与圆都必然包含自己的中心，所以「中心在图内」已经蕴含
// 「ROI 与图必有交集」。既有 CaliperTool.cpp 在中心检查之后还算了一遍四角包围盒与 [0,H)×[0,W) 的相交，
// 并注释说它「盖住框整个飞走」——那段是死代码：中心检查放行后 dRow∈[0,H)，于是
// dR2 = dRow+|ay|+|by| ≥ 0 恒真、dR1 = dRow−|ay|−|by| < H 恒真，列同理，四个比较全假。
// 「框整个飞走但中心还在图内」这种情形不存在，不要把那段抄过来
bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;
}
// 20260905 ZJH 三形状归一成「中心 + 方向 + 两个半长」或「中心 + 半径」，再统一过基准系。
// rect1 折成 rect2（phi=0）的理由：基准系带旋转时轴对齐矩形会变成旋转矩形，
// 按 r1c1r2c2 直接生成会得到一个方向错误的框，现场表现是「ROI 不跟着零件转」
struct PlacedRoi { bool bCircle = false; double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0, dRadius = 0; };
PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedRoi p;
    double dRow0 = 0, dCol0 = 0;
    if (roi.strShape == QLatin1String("circle")) {
        p.bCircle = true; dRow0 = roi.dRowC; dCol0 = roi.dColC;
        p.dRadius = roi.dRadius;                           // 基准系是刚体变换（无缩放），半径不变
        p.dLen1 = p.dLen2 = roi.dRadius;                   // 出图预检按外接正方形算，够用且偏保守
    } else if (roi.strShape == QLatin1String("rect2")) {
        dRow0 = roi.dRow2; dCol0 = roi.dCol2; p.dPhi = roi.dPhi; p.dLen1 = roi.dLen1; p.dLen2 = roi.dLen2;
    } else {
        dRow0 = (roi.dR1 + roi.dR2) * 0.5; dCol0 = (roi.dC1 + roi.dC2) * 0.5;
        p.dPhi = 0.0;
        // 20260905 ZJH gen_rectangle2 的 Length1 是沿 phi 的半长、Length2 是垂直方向半宽；
        // phi=0 时 Length1 沿列（x）、Length2 沿行（y），所以列差配 Len1、行差配 Len2，别写反
        p.dLen1 = std::abs(roi.dC2 - roi.dC1) * 0.5; p.dLen2 = std::abs(roi.dR2 - roi.dR1) * 0.5;
    }
    // 20260905 ZJH HALCON 偏差（HHomMat2D.h 确认）：double 重载 AffineTransPoint2d(Px,Py,*Qy) 只带一个出参，
    // 变换后的第一个坐标由返回值给出，不是四参数形式
    p.dRow = hoBase.AffineTransPoint2d(dRow0, dCol0, &p.dCol);
    p.dPhi += rotationOf(hoBase);
    return p;
}
// 20260905 ZJH 签名先查 HRegion.h：GenRectangle2/GenCircle 在既有测试里是成员函数原地改写自身，
// 见 TestFindCircle.cpp:24 的 HRegion disc; disc.GenCircle(...)
HalconCpp::HRegion roiRegion(const PlacedRoi& p) {
    HalconCpp::HRegion reg;
    if (p.bCircle) reg.GenCircle(p.dRow, p.dCol, p.dRadius);
    else           reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);
    return reg;
}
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
