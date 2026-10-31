// 20260918 ZJH P3 图像运算：见 ImageMathParams.h 头注
#include "ImageMathTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"
#include <QMetaType>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 输出字段声明：结果图、灰度均值、标准差、最大灰度，加通用的通过 / 检查项 / 叠加
QVector<abi::FieldDesc> ImageMathTool::outputFields() const {
    // 20261031 ZJH 逐项声明字段名、显示名与类型
    return {field("image", "结果图", QMetaType::UnknownType),
            field("mean", "结果均值", QMetaType::Double),
            field("deviation", "结果标准差", QMetaType::Double),
            field("maxGray", "结果最大灰度", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧两图运算：先核两张图都在且同尺寸，按运算出结果图，再量均值、标准差、最大灰度并判均值
abi::ToolStatus ImageMathTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();                   // 20261031 ZJH 本帧的结果表
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH NaN：没量到的数值写它
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先判不通过，走完才改
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dNaN});         // 20261031 ZJH 均值缺省 NaN
    table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dNaN});    // 20261031 ZJH 标准差缺省 NaN
    table.setScalar(ctx.strNode, QStringLiteral("maxGray"), {dNaN});      // 20261031 ZJH 最大灰度缺省 NaN

    // 20260918 ZJH 两张图各报各的：只说"缺输入图"会让用户不知道该去查哪一头
    if (m_params.imageFromB().isEmpty()) {
        // 20261031 ZJH 没填图像 B：配置错
        ctx.strError = QCoreApplication::translate("ImageMathTool", "没有指定图像 B：本节点要两张图才算得动");
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错（不是业务 NG）
    }
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 结果表里没有图像 A
        // 20261031 ZJH 说清缺的是哪个键
        ctx.strError = QCoreApplication::translate("ImageMathTool", "没有图像 A：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入错
    }
    if (!table.hasImage(m_params.imageFromB())) {  // 20261031 ZJH 结果表里没有图像 B
        // 20261031 ZJH 说清缺的是哪个键
        ctx.strError = QCoreApplication::translate("ImageMathTool", "没有图像 B：%1").arg(m_params.imageFromB());
        return abi::ToolStatus::BadInput;          // 20261031 ZJH 输入错
    }
    try {  // 20261031 ZJH HALCON 调用都在 try 里
        HalconCpp::HImage imgA = table.image(m_params.imageFrom());  // 20261031 ZJH 取图像 A
        HalconCpp::HImage imgB = table.image(m_params.imageFromB());  // 20261031 ZJH 取图像 B
        if (imgA.CountChannels() > 1) imgA = imgA.Rgb1ToGray();       // 20261031 ZJH 彩色先转灰度
        if (imgB.CountChannels() > 1) imgB = imgB.Rgb1ToGray();       // 20261031 ZJH 彩色先转灰度
        const Hlong nWA = imgA.Width().L(), nHA = imgA.Height().L();  // 20261031 ZJH 图像 A 的宽、高
        const Hlong nWB = imgB.Width().L(), nHB = imgB.Height().L();  // 20261031 ZJH 图像 B 的宽、高
        if (nWA != nWB || nHA != nHB) {  // 20261031 ZJH 尺寸不同就不算
            // 20260918 ZJH **不自动缩放**：缩放会静默改变量测口径（差值的绝对大小、掩模的对齐位置全都变）。
            // 把两边图幅摆出来，让用户自己决定是插一个几何校正还是换个来源
            ctx.strError = QCoreApplication::translate("ImageMathTool", "两张图尺寸不同：A 是 %1×%2，B 是 %3×%4。"
                                          "本节点不自动缩放（那会静默改变量测口径）——请先用几何校正把它们对齐")
                               .arg(static_cast<qint64>(nWA)).arg(static_cast<qint64>(nHA))
                               .arg(static_cast<qint64>(nWB)).arg(static_cast<qint64>(nHB));
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入错：两张图对不齐
        }

        const QString strOp = m_params.op();   // 20261031 ZJH 运算
        HalconCpp::HImage imgOut;              // 20261031 ZJH 结果图
        if (strOp == QLatin1String("absdiff")) {  // 20261031 ZJH 绝对值差
            // 20260918 ZJH Mult 参数是结果的整体增益，固定 1.0：放大差值是"增强"，不是"求差"，
            // 想放大的人应该在后面接预处理的拉满量程，那样至少看得见自己放大了多少
            imgOut = imgA.AbsDiffImage(imgB, 1.0);
        } else if (strOp == QLatin1String("sub")) {  // 20261031 ZJH 相减
            // 20260918 ZJH Add 偏移固定 0、Mult 固定 1：byte 图的负值会被截断到 0，这正是"只要 A 比 B 亮的部分"的语义
            imgOut = imgA.SubImage(imgB, 1.0, 0.0);
        } else if (strOp == QLatin1String("add")) {  // 20261031 ZJH 相加
            imgOut = imgA.AddImage(imgB, 1.0, 0.0);  // 20261031 ZJH 两张直接相加，byte 图超出 255 截到 255
        } else if (strOp == QLatin1String("mult")) {  // 20261031 ZJH 相乘（掩模）
            // 20260918 ZJH 当掩模用时 B 是二值图（0 / 255）：除以 255 才能让掩模内的灰度保持原值，
            // 否则乘完整幅溢出饱和成全白。这个 1/255 不是魔数，是"二值掩模"这个用法的题中之义
            imgOut = imgA.MultImage(imgB, 1.0 / 255.0, 0.0);
        } else {  // 20261031 ZJH 加权融合
            // weighted：A×wa + B×wb + offset
            imgOut = imgA.AddImage(imgB, 1.0, 0.0);   // 占位，下面按权重重算
            // 20261031 ZJH 结果 = A×权重A + B×权重B + 偏移
            imgOut = imgA.ScaleImage(m_params.weightA(), 0.0)
                         .AddImage(imgB.ScaleImage(m_params.weightB(), 0.0), 1.0, m_params.offset());
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);  // 20261031 ZJH 结果图写进结果表
        // 20260918 ZJH HALCON 绑定偏差：intensity 算子要 (Regions, Image)，C++ 里它挂在 HRegion 上、
        // 不在 HImage 上；要整幅的均值就拿这张图自己的定义域当区域。返回值是均值、出参是标准差
        HalconCpp::HTuple htDev;
        const HalconCpp::HTuple htMean = imgOut.GetDomain().Intensity(imgOut, &htDev);  // 20261031 ZJH 整幅灰度均值，标准差走出参
        const double dMean = htMean.Length() > 0 ? htMean[0].D() : dNaN;                // 20261031 ZJH 取不到就 NaN
        const double dDev = htDev.Length() > 0 ? htDev[0].D() : dNaN;                   // 20261031 ZJH 取不到就 NaN
        HalconCpp::HTuple htMin, htMax, htRange;  // 20261031 ZJH 最小、最大灰度与范围
        imgOut.MinMaxGray(imgOut, 0, &htMin, &htMax, &htRange);  // 20261031 ZJH 整幅极值，百分比 0 表示不剔除
        const double dMaxGray = htMax.Length() > 0 ? htMax[0].D() : dNaN;               // 20261031 ZJH 最大灰度，取不到就 NaN
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});                  // 20261031 ZJH 均值
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dDev});              // 20261031 ZJH 标准差
        table.setScalar(ctx.strNode, QStringLiteral("maxGray"), {dMaxGray});            // 20261031 ZJH 最大灰度

        // 20261031 ZJH 均值在上下限之内才通过（NaN 不通过）
        const bool bOk = abi::CheckItem::inRange(dMean, m_params.meanMin(), m_params.meanMax());
        abi::CheckItem it;  // 20261031 ZJH 检查项：结果均值
        it.strName = QStringLiteral("结果均值");  // 20261031 ZJH 检查项表里显示的名字
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("mean"));  // 20261031 ZJH 来源：均值字段
        it.dValue = dMean;                    // 20261031 ZJH 检查项的值：结果图的灰度均值
        it.dMin = m_params.meanMin();         // 20261031 ZJH 下限取判定参数「结果均值下限」
        it.dMax = m_params.meanMax();         // 20261031 ZJH 上限取判定参数「结果均值上限」
        it.bOk = bOk;  // 20261031 ZJH 结论沿用上面算好的限内判定
        // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({it}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 节点结论 = 均值是否在限内
        return abi::ToolStatus::Ok;          // 20261031 ZJH 跑完就是 Ok，NG 由通过字段表达
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 报错：节点运行失败
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 运行失败（不是业务 NG）
    }
}

}   // namespace quartz::tools
