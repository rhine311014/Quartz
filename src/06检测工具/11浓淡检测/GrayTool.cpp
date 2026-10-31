#include "GrayTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <QVariantList>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260913 ZJH A4-T1：几何与口径搬进 00公共/ToolHelpers.h（三形状 rect1/rect2/circle 归一）。
// 这里只留一个别名与一层薄包装：调用点（run() 里的 placeRoi(...)）一个字不用改，
// 而「ROI 怎么过基准系」从此只有一处实现——A1-T4 给半长补尺度那种改动不会再漏文件
using PlacedRoi = PlacedShape;
// 20261031 ZJH 薄包装：ROI 过上游基准，算出这一帧的中心、角度与半长
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }
}
// 20261031 ZJH 声明输出字段：value、五个统计量、熵、直方图，以及通过、检查项、叠加
QVector<abi::FieldDesc> GrayTool::outputFields() const {
    // 20261031 ZJH value 是选中统计量的副本，其余五个统计量全出
    return {field("value", "统计值", QMetaType::Double), field("mean", "均值", QMetaType::Double), field("deviation", "标准差", QMetaType::Double),
            field("min", "最小", QMetaType::Double), field("max", "最大", QMetaType::Double), field("range", "极差", QMetaType::Double),
            // 20260913 ZJH M6c A-24：熵是一个数恒出；直方图是 256 桶的多行字段，由 outputHistogram 开关控制出不出
            field("entropy", "熵", QMetaType::Double, "bit"), listField("histogram", "直方图", QMetaType::Double, "", ""),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 每帧执行：ROI 过基准后在区域内统计灰度，选中的统计量写进 value 并判上下限
abi::ToolStatus GrayTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先清成缺省：未通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});        // 20261031 ZJH 统计值清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dNaN});         // 20261031 ZJH 均值清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dNaN});    // 20261031 ZJH 标准差清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("min"), {dNaN});          // 20261031 ZJH 最小清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("max"), {dNaN});          // 20261031 ZJH 最大清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("range"), {dNaN});        // 20261031 ZJH 极差清成 NaN
    // 20260913 ZJH M6c A-24：熵与直方图一并纳入「在场性」预写——没量到就是 NaN 与空表，
    // 绝不让上一帧的读数留在结果表里冒充本帧
    table.setScalar(ctx.strNode, QStringLiteral("entropy"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("histogram"), {});   // 20261031 ZJH 直方图清成空表
    // 20261031 ZJH 没有输入图（上游没出图或键名写错）：报输入错误
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("GrayTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全部兜住，异常转成运行失败
        HalconCpp::HImage img = table.image(m_params.imageFrom());   // 20261029 ZJH 审核 P3b2：去掉 const——彩图要换成灰度图
        // 20261029 ZJH 审核 P3b2：多通道（彩图）先转成亮度灰度图再统计，照二值化的做法（Rgb1ToGray）。原来 intensity / min_max_gray /
        // entropy_gray / gray_histo 对多通道图都只看第 1 通道（实测：底 100 的红通道配恒 30 的绿、恒 220 的蓝，读出均值 100），绿 / 蓝上的浓淡看不见。
        // 不拒收（现场彩色相机直连本节点时升级后不至于整站停判）；也不把各通道样本合起来统计（颜色差会被当成浓淡）。单通道图原样，读数逐位不变
        if (img.CountChannels().I() > 1) img = img.Rgb1ToGray();   // 20261029 ZJH 多通道：转亮度灰度
        // 20261031 ZJH 图幅，出图预检要用
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);  // 20261031 ZJH ROI 跟随上游基准落到这一帧上
        // 20260905 ZJH 出图预检在生成区域之前：ROI 完全在图外时不必再算统计量，直接判业务 NG
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加：画出这一帧的 ROI
        // 20261031 ZJH 圆形 ROI 画一个圆
        if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
        else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));  // 20261031 ZJH 矩形与旋转矩形都画四角框
        // 20261031 ZJH 各统计量缺省 NaN，ROI 在图外时就这样写出去
        double dMean = dNaN, dDev = dNaN, dMin = dNaN, dMax = dNaN, dRange = dNaN, dEntropy = dNaN;
        QVariantList lstHisto;  // 20261031 ZJH 直方图，没开开关时保持为空
        if (!bOutside) {        // 20261031 ZJH ROI 中心在图内才统计
            const HalconCpp::HRegion reg = roiRegion(p);  // 20261031 ZJH 按这一帧的位姿生成统计区域
            // 20260905 ZJH HALCON 偏差（HRegion.h 确认）：Intensity 与 brief 假设一致——
            // `HTuple Intensity(const HImage& Image, HTuple* Deviation) const;`，返回值给 Mean、出参给 Deviation。
            // 但 MinMaxGray 与 brief 假设不同：brief 写的是 `htMin = reg.MinMaxGray(img, percent, &htMax, &htRange)`，
            // 误以为 Min 由返回值给出；实际签名是
            // `void MinMaxGray(const HImage& Image, const HTuple& Percent, HTuple* Min, HTuple* Max, HTuple* Range) const;`——
            // void，Min/Max/Range 三个全部是出参指针，没有返回值这一说，按 brief 写法编不过
            HalconCpp::HTuple htDev;
            const HalconCpp::HTuple htMean = reg.Intensity(img, &htDev);  // 20261031 ZJH 区域内灰度均值，标准差走出参
            HalconCpp::HTuple htMin, htMax, htRange;                      // 20261031 ZJH 极值的三个出参
            reg.MinMaxGray(img, m_params.percent(), &htMin, &htMax, &htRange);  // 20261031 ZJH 按百分位取最小、最大与极差
            // 20260905 ZJH 空区域时这些 HTuple 长度是 0，直接下标会越界；ROI 与图相交为空（预检没拦住的边界情形）会走到这
            if (htMean.Length() > 0) { dMean = htMean[0].D(); dDev = htDev[0].D(); }
            // 20261031 ZJH 极值也一样：有结果才取
            if (htMin.Length() > 0)  { dMin = htMin[0].D(); dMax = htMax[0].D(); dRange = htRange[0].D(); }
            // 20260913 ZJH M6c A-24 熵（entropy_gray）：HRegion.h 第 1566 行确认是 HRegion 的成员、图作入参，
            // `HTuple EntropyGray(const HImage& Image, HTuple* Anisotropy) const;` 返回值给熵、出参给各向异性。
            // 各向异性这里不出：它描述的是灰度分布相对中位数的偏斜，对「表面是否均匀」这件事没有独立判据，
            // 多一个键就多一处要在界面、结果表、报表三处解释的东西，用得上时再加
            HalconCpp::HTuple htAniso;
            // 20260929 ZJH 16 位图：entropy_gray 只收 byte（文档），16 位图原来在这里抛 HALCON #9001、整节点 Failed（例图 smd 就是 16 位）。
            // 非 byte 图的熵与直方图按「最小..最大拉到 0..255」的 8 位副本算——与 gray_histo 对非 byte 图的做法同一个映射（它自己也这么拉），
            // 熵与直方图口径一致；上面的均值 / 标准差 / 极值照原图的灰度单位算（16 位图就是 16 位的数，判定上下限按它填）
            const bool bByte = QString::fromUtf8(img.GetImageType()[0].S().Text()) == QLatin1String("byte");
            // 20261031 ZJH 非 byte 图先拉到 0..255 再转成 byte 副本，byte 图原样用
            const HalconCpp::HImage imgEight = bByte ? img : img.ScaleImageMax().ConvertImageType("byte");
            const HalconCpp::HTuple htEntropy = reg.EntropyGray(imgEight, &htAniso);  // 20261031 ZJH 区域内的熵，各向异性出参不用
            if (htEntropy.Length() > 0) dEntropy = htEntropy[0].D();                  // 20261031 ZJH 有结果才取
            // 20260913 ZJH M6c A-24 直方图（gray_histo）：返回值是**绝对**直方图（每桶的像素个数），
            // 出参才是相对（归一化）直方图。这里出绝对值——像素个数能直接和面积、和 areaMin 这类
            // 参数对上号，相对值还得乘回总数；界面要画归一化的除一下即可，反过来就除不回去了
            if (m_params.outputHistogram()) {
                HalconCpp::HTuple htRel;  // 20261031 ZJH 相对直方图出参，不用
                const HalconCpp::HTuple htAbs = reg.GrayHisto(imgEight, &htRel);   // 20260929 ZJH 16 位图：与熵同一个 8 位副本
                lstHisto.reserve(static_cast<int>(htAbs.Length()));                // 20261031 ZJH 按桶数预留
                // 20261031 ZJH 逐桶拷进列表，元素是像素个数
                for (Hlong i = 0; i < htAbs.Length(); ++i) lstHisto.push_back(htAbs[i].D());
            }
        }
        // 20260905 ZJH 选中的统计量同时写进 value：判定只认一个键，下游也只认一个键，
        // 不必知道用户选了哪个统计量
        const QString strStat = m_params.statistic();
        double dValue = dNaN;  // 20261031 ZJH 选中的统计量
        if      (strStat == QStringLiteral("mean"))      dValue = dMean;  // 20261031 ZJH 均值
        else if (strStat == QStringLiteral("deviation")) dValue = dDev;   // 20261031 ZJH 标准差
        else if (strStat == QStringLiteral("min"))       dValue = dMin;   // 20261031 ZJH 最小
        else if (strStat == QStringLiteral("max"))       dValue = dMax;   // 20261031 ZJH 最大
        else                                             dValue = dRange;  // 20261031 ZJH 其余（range）取极差
        // 20261031 ZJH value 落在上下限内才合格，NaN 一律不合格
        const bool bOk = abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
        table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});   // 20261031 ZJH 发布统计值
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});     // 20261031 ZJH 发布均值
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dDev});  // 20261031 ZJH 发布标准差
        table.setScalar(ctx.strNode, QStringLiteral("min"), {dMin});        // 20261031 ZJH 发布最小
        table.setScalar(ctx.strNode, QStringLiteral("max"), {dMax});        // 20261031 ZJH 发布最大
        table.setScalar(ctx.strNode, QStringLiteral("range"), {dRange});    // 20261031 ZJH 发布极差
        table.setScalar(ctx.strNode, QStringLiteral("entropy"), {dEntropy});  // 20261031 ZJH 发布熵
        table.setScalar(ctx.strNode, QStringLiteral("histogram"), lstHisto);  // 20261031 ZJH 发布直方图（开关关着时是空表）
        // 20260913 ZJH M6c A-24：熵与直方图**不产生检查项**。它们是调参辅助——
        // 「熵大于多少算不均匀」没有跨产品的普适口径，硬塞进判定只会让现场对着一个说不清的数字调；
        // 真要判均匀性，用已有的标准差/极差，那两个有明确的量纲和物理含义
        abi::CheckItem itValue;
        // 20261031 ZJH 检查项「统计值」，来源指向本节点的 value
        itValue.strName = QStringLiteral("统计值"); itValue.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
        // 20261031 ZJH 读数、上下限与是否合格
        itValue.dValue = dValue; itValue.dMin = m_params.valueMin(); itValue.dMax = m_params.valueMax(); itValue.bOk = bOk;
        // 20261031 ZJH 检查项只有这一条
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itValue}));
        // 20261031 ZJH 发布叠加（ROI 框）
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 发布判定结果
        return abi::ToolStatus::Ok;          // 20261031 ZJH 本帧统计完成
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按运行失败返回
    }
}
}
