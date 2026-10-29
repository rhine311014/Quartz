// 20260918 ZJH P3 边缘图：见 EdgeImageParams.h 头注
#include "EdgeImageTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"
#include <QMetaType>
#include <limits>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> EdgeImageTool::outputFields() const {
    return {field("image", "边缘图", QMetaType::UnknownType),
            field("edgeCount", "边缘点数", QMetaType::Double, "px"),
            field("edgeRatio", "边缘占比", QMetaType::Double),
            field("maxAmp", "最大幅值", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus EdgeImageTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("edgeCount"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("edgeRatio"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("maxAmp"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("EdgeImageTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        HalconCpp::HImage img = table.image(m_params.imageFrom());
        // 20260918 ZJH 彩色图先转灰度：sobel_amp / edges_image 都只吃单通道。
        // 与二值化、图像运算同一套处理，免得用户在三个节点前各插一个转灰度
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
        const Hlong nW = img.Width().L(), nH = img.Height().L();

        HalconCpp::HImage imgAmp;
        if (m_params.method() == QLatin1String("canny")) {
            // 20260918 ZJH HALCON 偏差（edges_image 文档逐条核过）：NMS 只收 'none'/'nms'/'hvnms'/'inms'
            // 四个值，**没有 'hysteresis' 这一档**（写它会得到 #1303「控制参数 3 取值错误」）。
            // 滞后阈值不是由 NMS 选的，而是由 Low/High 是否为正决定：传正数就做，传负数就不做。
            // 另有两条硬性限制：Low ≠ 0、High ≥ Low——前者靠参数的下限 1 兜住，后者是 fromSet 的跨键校验。
            // ImaDir（边缘方向图）这里用不上，但 C++ 绑定要求给一个出参，接着丢掉
            HalconCpp::HImage imgDir;
            imgAmp = img.EdgesImage(&imgDir, HalconCpp::HString("canny"), m_params.smooth(),
                                    HalconCpp::HString("nms"),
                                    HalconCpp::HTuple(m_params.lowThreshold()),
                                    HalconCpp::HTuple(m_params.highThreshold()));
        } else {
            // 20260918 ZJH sobel_amp 的 Size 必须是 3..13 的**奇数**，偶数会抛异常。
            // 参数那一关只钳位到 [3,13]，奇偶要在这里落地：向下取到最近的奇数，不报错
            // ——用户填 4 的时候他要的是"小窗口"，为这个打断一条产线不值得
            Hlong nSize = static_cast<Hlong>(m_params.filterSize());
            if (nSize % 2 == 0) --nSize;
            if (nSize < 3) nSize = 3;
            const std::string strFilt = m_params.sobelFilter().toStdString();
            imgAmp = img.SobelAmp(HalconCpp::HString(strFilt.c_str()), nSize);
        }

        // 边缘点数：幅值达到阈值的那些像素。这一步与 canny 的滞后阈值无关（见头注）
        const HalconCpp::HRegion regEdge = imgAmp.Threshold(m_params.edgeThreshold(), 255.0);
        const HalconCpp::HTuple htArea = regEdge.Area();
        const double dCount = htArea.Length() > 0 ? htArea[0].D() : 0.0;
        const double dRatio = (nW > 0 && nH > 0) ? dCount / (static_cast<double>(nW) * static_cast<double>(nH)) : dNaN;
        HalconCpp::HTuple htMin, htMax, htRange;
        imgAmp.MinMaxGray(imgAmp, 0, &htMin, &htMax, &htRange);
        const double dMaxAmp = htMax.Length() > 0 ? htMax[0].D() : dNaN;

        // 输出图：二值档把边缘画成 0/255，方便直接接斑点/划痕；灰度档交幅值图本身
        const HalconCpp::HImage imgOut = m_params.binaryOut() ? regEdge.RegionToBin(255, 0, nW, nH) : imgAmp;
        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);
        table.setScalar(ctx.strNode, QStringLiteral("edgeCount"), {dCount});
        table.setScalar(ctx.strNode, QStringLiteral("edgeRatio"), {dRatio});
        table.setScalar(ctx.strNode, QStringLiteral("maxAmp"), {dMaxAmp});

        const bool bOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        abi::CheckItem it;
        it.strName = QStringLiteral("边缘占比");
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("edgeRatio"));
        it.dValue = dRatio;
        it.dMin = m_params.ratioMin();
        it.dMax = m_params.ratioMax();
        it.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({it}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
