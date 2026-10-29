// 20260918 ZJH P3 二值化：见 BinarizeParams.h 头注
#include "BinarizeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <cmath>
#include <limits>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> BinarizeTool::outputFields() const {
    // 20260918 ZJH image 排第一：本节点的**主产物**是那张二值图（下游 imageFrom 指过来接着用），
    // 面积/占比是顺带算出来的读数。usedThreshold 让自动挡（大津法）也有一个可追溯的数字——
    // 现场问"今天为什么判得比昨天松"，它是唯一能回答的字段
    return {field("image", "二值图", QMetaType::UnknownType),
            field("areaFg", "前景面积", QMetaType::Double, "px2"),
            field("areaRatio", "前景占比", QMetaType::Double),
            field("usedThreshold", "实际阈值", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus BinarizeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260918 ZJH 在场性：每轮开头把全部读数预写成 NaN / false。任何一条提前 return（没有输入图、
    // HALCON 异常）之后，面板上都不会挂着上一帧的数字冒充这一帧的结论（同斑点节点的既有做法）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("areaFg"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("areaRatio"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("usedThreshold"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("BinarizeTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        HalconCpp::HImage img = table.image(m_params.imageFrom());
        // 20260918 ZJH 彩色图先转灰度：阈值对三通道没有意义。与图像源的 toGray 同一个口径（Rgb1ToGray）
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
        const bool bLight = (m_params.polarity() == QLatin1String("light"));
        const QString strMethod = m_params.method();
        double dUsedThreshold = dNaN;
        HalconCpp::HRegion regFg;

        if (strMethod == QLatin1String("otsu")) {
            // 20260918 ZJH 大津法：HALCON 的 binary_threshold 直接给出阈值与区域。'max_separability' 就是
            // 大津准则（类间方差最大）。它返回的区域永远是"暗的那一侧"，所以亮前景要取补
            HalconCpp::HTuple htUsed;
            HalconCpp::HRegion regDark = img.BinaryThreshold(HalconCpp::HTuple("max_separability"),
                                                            HalconCpp::HTuple(bLight ? "light" : "dark"), &htUsed);
            regFg = regDark;
            if (htUsed.Length() > 0) dUsedThreshold = htUsed[0].D();
        } else if (strMethod == QLatin1String("dynamic")) {
            // 20260918 ZJH 动态阈值：与**局部均值**比。mean_image 的核要是奇数（参数规格已 bOddOnly）；
            // dyn_threshold 的 LightDark 直接表达极性，不必自己取补
            const Hlong nMask = static_cast<Hlong>(m_params.maskSize());
            const HalconCpp::HImage imgMean = img.MeanImage(nMask, nMask);
            regFg = img.DynThreshold(imgMean, m_params.dynOffset(),
                                     HalconCpp::HTuple(bLight ? "light" : "dark"));
            dUsedThreshold = m_params.dynOffset();   // 动态挡没有单一阈值，回报这一轮真正生效的偏移量
        } else if (strMethod == QLatin1String("range")) {
            // 20260918 ZJH 灰度区间：极性在这一档没有意义（区间本身就说清了要谁），参数提示里已写明
            regFg = img.Threshold(m_params.grayMin(), m_params.grayMax());
            dUsedThreshold = m_params.grayMin();
        } else {
            // fixed
            const double dTh = m_params.threshold();
            regFg = bLight ? img.Threshold(dTh, 255.0) : img.Threshold(0.0, dTh);
            dUsedThreshold = dTh;
        }

        // 20260918 ZJH 形态学：开先、闭后。顺序不是随意的——先开去掉孤立噪点，再闭填孔洞；
        // 反过来会把噪点先连成片，然后开运算也去不掉了
        if (m_params.openRadius() > 0.0) regFg = regFg.OpeningCircle(m_params.openRadius());
        if (m_params.closeRadius() > 0.0) regFg = regFg.ClosingCircle(m_params.closeRadius());

        const Hlong nW = img.Width().L(), nH = img.Height().L();
        double dRow = 0.0, dCol = 0.0;
        // 20260918 ZJH 区域可能为空（一个前景像素都没有）：HALCON 的 area_center 对空区域返回 0，
        // 这是**真结果**而不是错误——"这一帧什么都没有"本身就是一条有意义的判定输入
        const double dAreaFg = static_cast<double>(regFg.AreaCenter(&dRow, &dCol));
        const double dTotal = static_cast<double>(nW) * static_cast<double>(nH);
        const double dRatio = dTotal > 0.0 ? dAreaFg / dTotal : dNaN;

        // 20260918 ZJH 产出那张二值图：前景 255、背景 0，单通道 byte。用 region_to_bin 而不是 paint_region——
        // 前者的语义就是"把区域画成二值图"，图幅由参数给定，与输入图严格同尺寸
        const HalconCpp::HImage imgBin = regFg.RegionToBin(255, 0, nW, nH);
        table.setImage(ctx.strNode, QStringLiteral("image"), imgBin);
        table.setScalar(ctx.strNode, QStringLiteral("areaFg"), {dAreaFg});
        table.setScalar(ctx.strNode, QStringLiteral("areaRatio"), {dRatio});
        table.setScalar(ctx.strNode, QStringLiteral("usedThreshold"), {dUsedThreshold});

        const bool bRatioOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        abi::CheckItem itRatio;
        itRatio.strName = QStringLiteral("前景占比");
        itRatio.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("areaRatio"));
        itRatio.dValue = dRatio;
        itRatio.dMin = m_params.ratioMin();
        itRatio.dMax = m_params.ratioMax();
        itRatio.bOk = bRatioOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itRatio}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bRatioOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        // 20260918 ZJH 算子契约：绝不抛。HALCON 的报文原样带出去——它常常已经说清了原因
        // （核比图还大、图是 real 型之类），比我们再包一句"二值化失败"有用
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
