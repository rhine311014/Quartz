#include "BlobTool.h"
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
// 20260904 ZJH 基准系的旋转角：HomMat2dToAffinePar 拆出 Phi（刚体变换 Theta=0、Sx=Sy=1）
// 20260904 ZJH HALCON 偏差（HHomMat2D.h 确认）：HomMat2dToAffinePar 实际只有 5 个出参指针（Sy/Phi/Theta/Tx/Ty），
// 第一个输出 Sx 由返回值给出，不是 6 出参形式；本函数只要 Phi，sx 拿到即弃，标 [[maybe_unused]] 避免 /W4 C4189
double rotationOf(const HalconCpp::HHomMat2D& mat) {
    double sy = 1, phi = 0, theta = 0, tx = 0, ty = 0;
    [[maybe_unused]] const double sx = mat.HomMat2dToAffinePar(&sy, &phi, &theta, &tx, &ty);
    return phi;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260904 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260904 ZJH 出图预检：ROI 被基准系推出图外是正常业务情形（零件缺失、来料偏位、定位到别处），
// 判业务 NG 而不是让 HALCON 抛异常记 Failed——现场看错误码看不懂，运行画面会画成故障色而非 NG 色，notOk 统计也串味。
// 判据只有一条「中心是否出图」，这就够了：矩形与圆都必然包含自己的中心，所以「中心在图内」已经蕴含
// 「ROI 与图必有交集」。既有 CaliperTool.cpp 在中心检查之后还算了一遍四角包围盒相交并注释说它
// 「盖住框整个飞走」，那段是死代码——中心检查放行后 dRow∈[0,H)，dR2≥0 与 dR1<H 恒成立，四个比较全假
// 20260904 ZJH 修复轮 2（评审 Important 1）：原名 rectOutsideImage 声称检查矩形、实际只检查中心，改名对齐行为
bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;
}
// 20260904 ZJH 三形状归一成「中心 + 方向 + 两个半长」或「中心 + 半径」，再统一过基准系。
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
        // 20260904 ZJH gen_rectangle2 的 Length1 是沿 phi 的半长、Length2 是垂直方向半宽；
        // phi=0 时 Length1 沿列（x）、Length2 沿行（y），所以列差配 Len1、行差配 Len2，别写反
        p.dLen1 = std::abs(roi.dC2 - roi.dC1) * 0.5; p.dLen2 = std::abs(roi.dR2 - roi.dR1) * 0.5;
    }
    // 20260904 ZJH HALCON 偏差（HHomMat2D.h 确认）：double 重载 AffineTransPoint2d(Px,Py,*Qy) 只带一个出参，
    // 变换后的第一个坐标由返回值给出，不是四参数形式
    p.dRow = hoBase.AffineTransPoint2d(dRow0, dCol0, &p.dCol);
    p.dPhi += rotationOf(hoBase);
    return p;
}
// 20260904 ZJH 签名先查 HRegion.h：GenRectangle2/GenCircle 在既有测试里是成员函数原地改写自身，
// 见 TestFindCircle.cpp:24 的 HRegion disc; disc.GenCircle(...)
HalconCpp::HRegion roiRegion(const PlacedRoi& p) {
    HalconCpp::HRegion reg;
    if (p.bCircle) reg.GenCircle(p.dRow, p.dCol, p.dRadius);
    else           reg.GenRectangle2(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);
    return reg;
}
}
QVector<abi::FieldDesc> BlobTool::outputFields() const {
    return {field("count", "个数", QMetaType::Double), field("areaSum", "总面积", QMetaType::Double, "px2"),
            field("areaMax", "最大斑面积", QMetaType::Double, "px2"), field("row", "最大斑行", QMetaType::Double, "px"), field("col", "最大斑列", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus BlobTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("areaSum"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("areaMax"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 20260904 ZJH 出图预检在生成区域之前：ReduceDomain 到一个完全在图外的区域，
        // 后续 Threshold/Connection 的行为依 HALCON 版本而异，不如自己先拦下来判业务 NG
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
        else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dCount = dNaN, dAreaSum = dNaN, dAreaMax = dNaN, dMaxRow = dNaN, dMaxCol = dNaN;
        // 20260906 ZJH Minor 2：提到这里声明——出图分支（bOutside）保持 false，NaN 判 inRange 天然不合格，
        // 不需要另写；扫了的分支在下面算出真实值后立即赋值，供轮廓叠加取色与最终 bOk 共用，不重复调用
        bool bCountOk = false, bAreaOk = false;
        if (!bOutside) {
            const HalconCpp::HRegion reg = roiRegion(p);
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
            const HalconCpp::HRegion segmented = roiImg.Threshold(m_params.grayMin(), m_params.grayMax());
            const HalconCpp::HRegion blobs = segmented.Connection().SelectShape("area", "and", m_params.areaMin(), m_params.areaMax());
            HalconCpp::HTuple htArea, htRow, htCol;
            // 20260904 ZJH 先查 HRegion.h：AreaCenter 对多连通域返回面积 HTuple、行列走出参；
            // 空区域时三个 HTuple 长度都是 0，不能直接下标
            htArea = blobs.AreaCenter(&htRow, &htCol);
            dCount = static_cast<double>(htArea.Length());
            dAreaSum = 0.0; dAreaMax = 0.0;
            Hlong nMax = -1;
            for (Hlong i = 0; i < htArea.Length(); ++i) {
                const double dA = htArea[i].D();
                dAreaSum += dA;
                if (dA > dAreaMax) { dAreaMax = dA; nMax = i; }
            }
            // 20260904 ZJH 修复轮 2（评审 Minor 3）：零个斑时循环不执行，dAreaMax 留在初始化的 0——
            // 看起来是一个合法读数，但「没有斑」时「最大斑面积」是未定义，不是 0。dMaxRow/dMaxCol 已经靠
            // nMax 停在 -1 正确留了 NaN，dAreaMax 必须补上同一条契约（Global Constraint 4：无数据→NaN）；
            // dAreaSum 不受影响——零个斑的总面积确实是 0，是有意义的读数，不是「未定义」
            if (nMax >= 0) { dMaxRow = htRow[nMax].D(); dMaxCol = htCol[nMax].D(); } else { dAreaMax = dNaN; }
            // 20260906 ZJH Minor 2：轮廓叠加色要随整体判定走——spec §5.1 写「Ok/Ng 配色」，一维码/二维码/OCR
            // 三个追溯类算子的符号框都是这个取舍（bSymbolOk 之类的命名），斑点这里之前恒为 Ok 色，个数超上限
            // 判 NG 时轮廓还是绿的，跟整体判定不一致。dCount/dAreaSum 到这里已经是本轮最终值，提前算出
            // bCountOk/bAreaOk（下面 bOk 计算时复用，避免重复调用 CheckItem::inRange）
            bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());
            bAreaOk  = abi::CheckItem::inRange(dAreaSum, m_params.areaSumMin(), m_params.areaSumMax());
            // 20260904 ZJH 叠加轮廓上限：噪声图上斑点能上万，全画会把显示包撑爆、拖垮界面线程。
            // 超限就只留 ROI 框，现场看到「框在但没画斑」就知道该收紧面积下限
            if (htArea.Length() <= static_cast<Hlong>(m_params.maxOverlay())) {
                // 20260904 ZJH HALCON 偏差（HRegion.h 确认）：SelectObj 取单个对象的重载是 Hlong 下标，
                // HALCON 对象数组按惯例从 1 起（select_obj 算子文档），故循环变量 i+1
                for (Hlong i = 0; i < htArea.Length(); ++i) {
                    const HalconCpp::HRegion single = blobs.SelectObj(i + 1);
                    HalconCpp::HTuple htContourRow, htContourCol;
                    // 20260904 ZJH HALCON 偏差（HRegion.h 确认）：GetRegionContour 是 void 原地走两个出参 HTuple*，
                    // 不是返回 HTuple 的形式
                    single.GetRegionContour(&htContourRow, &htContourCol);
                    // 20260906 ZJH Minor 2：轮廓色跟着「本轮整体判定」走（bCountOk && bAreaOk），不再恒为 Ok——
                    // 通过/不通过是 count/areaSum 判定项的事，不是单个斑自己的事，不必按斑再分色，但整体 NG 时
                    // 轮廓也该显示 NG 色，跟一维码/二维码/OCR 三个追溯算子的符号框取色同一套约定
                    abi::OverlayItem contour; contour.kind = abi::OverlayKind::Polyline;
                    contour.color = (bCountOk && bAreaOk) ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                    for (Hlong j = 0; j < htContourRow.Length(); ++j) contour.pts.push_back(QPointF(htContourCol[j].D(), htContourRow[j].D()));
                    if (contour.pts.size() >= 2) ov.push_back(contour);
                }
            }
        }
        // 20260906 ZJH Minor 2：bCountOk/bAreaOk 已经在 !bOutside 分支里算过（供轮廓取色用），这里不重复调用
        // CheckItem::inRange——出图分支两者仍是声明时的 false，NaN 判 inRange 本就恒不合格，结果一致
        const bool bOk = bCountOk && bAreaOk;
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});
        table.setScalar(ctx.strNode, QStringLiteral("areaSum"), {dAreaSum});
        table.setScalar(ctx.strNode, QStringLiteral("areaMax"), {dAreaMax});
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dMaxRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dMaxCol});
        abi::CheckItem itCount;
        itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        itCount.dValue = dCount; itCount.dMin = m_params.countMin(); itCount.dMax = m_params.countMax(); itCount.bOk = bCountOk;
        abi::CheckItem itArea;
        itArea.strName = QStringLiteral("总面积"); itArea.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("areaSum"));
        itArea.dValue = dAreaSum; itArea.dMin = m_params.areaSumMin(); itArea.dMax = m_params.areaSumMax();
        itArea.strUnit = QStringLiteral("px2"); itArea.bOk = bAreaOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itCount, itArea}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
