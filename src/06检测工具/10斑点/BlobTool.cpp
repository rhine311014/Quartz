#include "BlobTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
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
    // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
    // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
    // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
    const abi::BasePoint ptBase = abi::transformBasePoint(hoBase, dRow0, dCol0);
    p.dRow = ptBase.dRow;
    p.dCol = ptBase.dCol;
    // 20260912 ZJH A1-T4：半长/半径也要跟着基准系的**尺度**走。此前只有中心过了基准系
    // （transformBasePoint 套的是整个矩阵、含尺度，所以中心一直是对的）、方向角加了基准系旋转，
    // 尺寸原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），
    // 零件大了一圈而 ROI 还是原来那么大，会把零件边缘切在框外。
    // 取的是 p.dPhi **加基准系旋转之前**的值：那才是参考图坐标里 ROI 自己的方向角，也正是
    // lengthScaleOfBase 要的入参（旋转由助手内部的矩阵自己带）。刚体基准系下倍数恒为 1，既有方案一个数都不变
    if (p.bCircle) {
        const double dRadiusScale = abi::radiusScaleOfBase(hoBase);
        p.dRadius *= dRadiusScale;
        p.dLen1 *= dRadiusScale; p.dLen2 *= dRadiusScale;   // 出图预检的外接正方形同比例缩放
    } else {
        const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(hoBase, p.dPhi);
        p.dLen1 *= scBase.dAlongLen1;
        p.dLen2 *= scBase.dAlongLen2;
    }
    p.dPhi += abi::rotationOfBase(hoBase);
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
// 20260910 ZJH T2 P1（设计 §5.3）四种分割方式收在一个出口：入参是已经 ReduceDomain 过的 ROI 图，
// 出参是二值区域。pdUsedThreshold 只有自动阈值那一支会写——另外三支的「实际阈值」本来就不存在
// （固定阈值是用户自己填的区间，动态/方差阈值是逐像素各不相同的阈值面），写任何数都是假读数。
// polarity（HALCON 的 LightDark）三支自适应阈值共用；固定阈值那支由 [grayMin,grayMax] 表达亮暗，不看 polarity
HalconCpp::HRegion segmentRoi(const HalconCpp::HImage& roiImg, const BlobParams& params, double* pdUsedThreshold) {
    const QString strMode = params.segMode();
    // 20260910 ZJH HString 从 QString 转：先 toUtf8() 拿 QByteArray 临时量，HString 构造时复制一份，
    // 临时量活到本声明语句结束，够用；polarity 的取值受 ParamSpec 枚举表约束，只可能是 light / dark
    const HalconCpp::HString hoPolarity(params.polarity().toUtf8().constData());
    if (strMode == QLatin1String("auto")) {
        HalconCpp::HTuple htUsed;
        // 20260910 ZJH binary_threshold(Image, Region, Method, LightDark, UsedThreshold)：max_separability 就是
        // 大津法（类间方差最大）。HImage.h 里带 HTuple* 出参的重载要求 Method/LightDark 都是 HString，
        // 传 const char* 会挑到 Hlong* 出参那个重载，编译不过
        const HalconCpp::HRegion reg = roiImg.BinaryThreshold(HalconCpp::HString("max_separability"), hoPolarity, &htUsed);
        // 20260910 ZJH 空 HTuple 直接下标会越界：正常路径 UsedThreshold 必有一个元素，但不做假设，
        // 取不到就让调用方保持 NaN（「这一轮没算出阈值」比写个 0 诚实）
        if (pdUsedThreshold && htUsed.Length() > 0) *pdUsedThreshold = htUsed[0].D();
        return reg;
    }
    if (strMode == QLatin1String("dyn")) {
        const Hlong nMask = static_cast<Hlong>(params.maskSize());   // fromSet 已保证是 [3,201] 内的奇数
        // 20260910 ZJH dyn_threshold(OrigImage, ThresholdImage, Region, Offset, LightDark)：参照图用 mean_image
        // 现算，掩码取正方形（现场只给一个「掩码尺寸」，不分行列——分开给两个键在斑点这种各向同性的场景没有收益）
        return roiImg.DynThreshold(roiImg.MeanImage(nMask, nMask), params.dynOffset(), hoPolarity);
    }
    if (strMode == QLatin1String("var")) {
        const Hlong nMask = static_cast<Hlong>(params.maskSize());
        // 20260910 ZJH var_threshold(Image, Region, MaskWidth, MaskHeight, StdDevScale, AbsThreshold, LightDark)：
        // 阈值 = 当地均值 + StdDevScale×当地标准差，再要求与均值的差至少 AbsThreshold——后者是平坦区域的防噪底线
        return roiImg.VarThreshold(nMask, nMask, params.varStdDev(), params.varAbsThreshold(), hoPolarity);
    }
    // 20260910 ZJH 兜底就是老行为（fixed）：枚举表只有四个取值，走到这里必然是 fixed
    return roiImg.Threshold(params.grayMin(), params.grayMax());
}
// 20260910 ZJH T2 P1（设计 §5.3）三条形状筛选合成**一次** select_shape(Features, "and", Min, Max)：
// 拆成三次调用语义等价，但每次都要把区域列表重扫一遍、HALCON 也会把区域矩重算一遍，斑数上千时白白多两轮。
// 三条都用 0 表示「本条关闭」，理由是它们的有效取值都不含 0（圆度/矩形度为 0 的区域不存在，各向异性恒 ≥1）。
// 上下界的方向按各特征的物理含义定死：圆度/矩形度是「越大越像」，给下限、上界钉在 1；
// 各向异性是「越大越细长」，给上限、下界钉在 1（HALCON 的 anisometry = 等效椭圆长轴/短轴，恒 ≥1）。
// 这里不再判 anisometryMax 是否 ≥1：BlobParams::fromSet 已经把 (0,1) 的无意义取值拒在参数层了
// （HALCON 的 select_shape 在 Min > Max 时抛异常，不是筛出 0 个），到这里的值只可能是 0 或 ≥1
HalconCpp::HRegion selectShapeFilters(const HalconCpp::HRegion& blobs, const BlobParams& params) {
    HalconCpp::HTuple htFeatures, htMins, htMaxs;
    if (params.circularityMin() > 0.0)    { htFeatures.Append("circularity");    htMins.Append(params.circularityMin()); htMaxs.Append(1.0); }
    if (params.anisometryMax() > 0.0)     { htFeatures.Append("anisometry");     htMins.Append(1.0);                     htMaxs.Append(params.anisometryMax()); }
    if (params.rectangularityMin() > 0.0) { htFeatures.Append("rectangularity"); htMins.Append(params.rectangularityMin()); htMaxs.Append(1.0); }
    // 20260910 ZJH 三条全关时必须原样返回：select_shape 至少要一个特征名，空元组是无意义输入，
    // 不去赌 HALCON 对它的反应（同一个算子在 Min > Max 时就是抛异常的，见上面的注释）。
    // 而「三条筛选都没开」恰恰是缺省状态，也就是绝大多数老配方每一帧都会走的路径，赌不起
    if (htFeatures.Length() == 0) return blobs;
    return blobs.SelectShape(htFeatures, HalconCpp::HString("and"), htMins, htMaxs);
}
}
QVector<abi::FieldDesc> BlobTool::outputFields() const {
    // 20260910 ZJH T2 P1：usedThreshold 是自动阈值模式实际用上的那个灰度值，现场用它判断「大津法这一帧
    // 找的阈值合不合理」（照明飘了阈值就会跟着飘）。其余三种分割方式写 NaN，下游按缺读数处理。
    // 新字段插在数据字段末尾、ok/items/overlay 三个约定字段之前，与卡尺 T2 P1 的加法同一套排布
    return {field("count", "个数", QMetaType::Double), field("areaSum", "总面积", QMetaType::Double, "px2"),
            field("areaMax", "最大斑面积", QMetaType::Double, "px2"), field("row", "最大斑行", QMetaType::Double, "px"), field("col", "最大斑列", QMetaType::Double, "px"),
            field("usedThreshold", "自动阈值", QMetaType::Double),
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
    // 20260910 ZJH T2 P1 在场性：usedThreshold 每轮**开头**就写成 NaN。只有自动阈值模式会在下面覆盖它，
    // 其余三种模式、出图分支、BadInput、HALCON 异常路径全都停在 NaN 上——否则用户从 auto 切回 fixed 后，
    // 面板上还挂着上一帧的阈值读数，看起来像是固定阈值模式也在自适应
    table.setScalar(ctx.strNode, QStringLiteral("usedThreshold"), {dNaN});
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
        double dUsedThreshold = dNaN;   // 20260910 ZJH 只有自动阈值模式会被 segmentRoi 覆盖，见下
        // 20260906 ZJH Minor 2：提到这里声明——出图分支（bOutside）保持 false，NaN 判 inRange 天然不合格，
        // 不需要另写；扫了的分支在下面算出真实值后立即赋值，供轮廓叠加取色与最终 bOk 共用，不重复调用
        bool bCountOk = false, bAreaOk = false;
        if (!bOutside) {
            const HalconCpp::HRegion reg = roiRegion(p);
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
            // 20260910 ZJH T2 P1 流水顺序（设计 §5.3，逐步都有理由，不能对调）：
            //   ① 分割：四种方式共一个出口，自动阈值顺带回填 dUsedThreshold
            //   ② 开运算 → ③ 闭运算：都在 Connection **之前**——先删碎点再数个数，才不会把噪点数进来；
            //      先填窄缝再数个数，才不会把一个斑数成两个。顺序是先开后闭（先去噪再补缝），
            //      反过来会把噪点先粘到斑上再也去不掉
            //   ④ Connection 标记连通域 → ⑤ 面积筛选 → ⑥ 形状筛选（合成一次 select_shape）
            HalconCpp::HRegion segmented = segmentRoi(roiImg, m_params, &dUsedThreshold);
            if (m_params.openRadius() > 0.0)  segmented = segmented.OpeningCircle(m_params.openRadius());
            if (m_params.closeRadius() > 0.0) segmented = segmented.ClosingCircle(m_params.closeRadius());
            const HalconCpp::HRegion blobs = selectShapeFilters(segmented.Connection().SelectShape("area", "and", m_params.areaMin(), m_params.areaMax()), m_params);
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
                    // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
                    // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
                    // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
                    // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
                    // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档里标 real 的出参也可能把恰好整数的值存成 int）。
                    // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
                    // reserve 这一半没有这个前提，是纯收益，予以保留
                    const Hlong nPts = htContourRow.Length();
                    contour.pts.reserve(static_cast<int>(nPts));
                    for (Hlong j = 0; j < nPts; ++j) contour.pts.push_back(QPointF(htContourCol[j].D(), htContourRow[j].D()));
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
        table.setScalar(ctx.strNode, QStringLiteral("usedThreshold"), {dUsedThreshold});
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
