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

// 20261031 ZJH 输出字段声明：边缘图、边缘点数与占比、最大幅值，加通用的通过 / 检查项 / 叠加
QVector<abi::FieldDesc> EdgeImageTool::outputFields() const {
    // 20261031 ZJH 逐项声明字段名、显示名与类型（点数单位 px）
    return {field("image", "边缘图", QMetaType::UnknownType),
            field("edgeCount", "边缘点数", QMetaType::Double, "px"),
            field("edgeRatio", "边缘占比", QMetaType::Double),
            field("maxAmp", "最大幅值", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧提边缘：按方式出幅值图，按边缘阈值数边缘点、算占比与最大幅值，判占比
abi::ToolStatus EdgeImageTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();                   // 20261031 ZJH 本帧的结果表
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH NaN：没量到的数值写它
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先判不通过，走完才改
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("edgeCount"), {dNaN});    // 20261031 ZJH 边缘点数缺省 NaN
    table.setScalar(ctx.strNode, QStringLiteral("edgeRatio"), {dNaN});    // 20261031 ZJH 边缘占比缺省 NaN
    table.setScalar(ctx.strNode, QStringLiteral("maxAmp"), {dNaN});       // 20261031 ZJH 最大幅值缺省 NaN
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 结果表里没有输入图：报输入错
        // 20261031 ZJH 说清缺的是哪个图键
        ctx.strError = QCoreApplication::translate("EdgeImageTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入错（不是业务 NG）
    }
    try {  // 20261031 ZJH HALCON 调用都在 try 里
        HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 从结果表取输入图
        // 20260918 ZJH 彩色图先转灰度：sobel_amp / edges_image 都只吃单通道。
        // 与二值化、图像运算同一套处理，免得用户在三个节点前各插一个转灰度
        if (img.CountChannels() > 1) img = img.Rgb1ToGray();
        const Hlong nW = img.Width().L(), nH = img.Height().L();  // 20261031 ZJH 图宽、图高

        HalconCpp::HImage imgAmp;  // 20261031 ZJH 幅值图
        if (m_params.method() == QLatin1String("canny")) {        // 20261031 ZJH Canny：细化边缘
            // 20260918 ZJH HALCON 偏差（edges_image 文档逐条核过）：NMS 只收 'none'/'nms'/'hvnms'/'inms'
            // 四个值，**没有 'hysteresis' 这一档**（写它会得到 #1303「控制参数 3 取值错误」）。
            // 滞后阈值不是由 NMS 选的，而是由 Low/High 是否为正决定：传正数就做，传负数就不做。
            // 另有两条硬性限制：Low ≠ 0、High ≥ Low——前者靠参数的下限 1 兜住，后者是 fromSet 的跨键校验。
            // ImaDir（边缘方向图）这里用不上，但 C++ 绑定要求给一个出参，接着丢掉
            HalconCpp::HImage imgDir;
            // 20261031 ZJH Canny 提边：平滑 sigma、非极大值抑制、低高两个滞后阈值，方向图丢弃
            imgAmp = img.EdgesImage(&imgDir, HalconCpp::HString("canny"), m_params.smooth(),
                                    HalconCpp::HString("nms"),
                                    HalconCpp::HTuple(m_params.lowThreshold()),
                                    HalconCpp::HTuple(m_params.highThreshold()));
        } else {  // 20261031 ZJH Sobel：幅值图
            // 20260918 ZJH sobel_amp 的 Size 必须是 3..13 的**奇数**，偶数会抛异常。
            // 参数那一关只钳位到 [3,13]，奇偶要在这里落地：向下取到最近的奇数，不报错
            // ——用户填 4 的时候他要的是"小窗口"，为这个打断一条产线不值得
            Hlong nSize = static_cast<Hlong>(m_params.filterSize());
            if (nSize % 2 == 0) --nSize;  // 20261031 ZJH 偶数往下取成奇数
            if (nSize < 3) nSize = 3;     // 20261031 ZJH 不小于 3
            const std::string strFilt = m_params.sobelFilter().toStdString();  // 20261031 ZJH 合成方式（转成 HALCON 认的字符串）
            imgAmp = img.SobelAmp(HalconCpp::HString(strFilt.c_str()), nSize);  // 20261031 ZJH 按合成方式与窗口求 Sobel 幅值
        }

        // 边缘点数：幅值达到阈值的那些像素。这一步与 canny 的滞后阈值无关（见头注）
        const HalconCpp::HRegion regEdge = imgAmp.Threshold(m_params.edgeThreshold(), 255.0);
        const HalconCpp::HTuple htArea = regEdge.Area();  // 20261031 ZJH 边缘区域的面积
        const double dCount = htArea.Length() > 0 ? htArea[0].D() : 0.0;  // 20261031 ZJH 边缘点数，取不到按 0
        // 20261031 ZJH 边缘占比 = 点数 ÷ 图幅，图幅为 0 时 NaN
        const double dRatio = (nW > 0 && nH > 0) ? dCount / (static_cast<double>(nW) * static_cast<double>(nH)) : dNaN;
        HalconCpp::HTuple htMin, htMax, htRange;          // 20261031 ZJH 幅值图的最小、最大与范围
        imgAmp.MinMaxGray(imgAmp, 0, &htMin, &htMax, &htRange);           // 20261031 ZJH 整幅极值，百分比 0 表示不剔除
        const double dMaxAmp = htMax.Length() > 0 ? htMax[0].D() : dNaN;  // 20261031 ZJH 最大幅值，取不到就 NaN

        // 输出图：二值档把边缘画成 0/255，方便直接接斑点/划痕；灰度档交幅值图本身
        const HalconCpp::HImage imgOut = m_params.binaryOut() ? regEdge.RegionToBin(255, 0, nW, nH) : imgAmp;
        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);  // 20261031 ZJH 输出图写进结果表
        table.setScalar(ctx.strNode, QStringLiteral("edgeCount"), {dCount});  // 20261031 ZJH 边缘点数
        table.setScalar(ctx.strNode, QStringLiteral("edgeRatio"), {dRatio});  // 20261031 ZJH 边缘占比
        table.setScalar(ctx.strNode, QStringLiteral("maxAmp"), {dMaxAmp});    // 20261031 ZJH 最大幅值

        // 20261031 ZJH 占比在上下限之内才通过（NaN 不通过）
        const bool bOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        abi::CheckItem it;  // 20261031 ZJH 检查项：边缘占比
        it.strName = QStringLiteral("边缘占比");  // 20261031 ZJH 检查项表里显示的名字
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("edgeRatio"));  // 20261031 ZJH 来源：边缘占比字段
        it.dValue = dRatio;                   // 20261031 ZJH 检查项的值：本帧的边缘占比
        it.dMin = m_params.ratioMin();        // 20261031 ZJH 下限取判定参数「边缘占比下限」
        it.dMax = m_params.ratioMax();        // 20261031 ZJH 上限取判定参数「边缘占比上限」
        it.bOk = bOk;  // 20261031 ZJH 结论沿用上面算好的限内判定
        // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({it}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 节点结论 = 占比是否在限内
        return abi::ToolStatus::Ok;          // 20261031 ZJH 跑完就是 Ok，NG 由通过字段表达
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 报错：节点运行失败
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 运行失败（不是业务 NG）
    }
}

}   // namespace quartz::tools
