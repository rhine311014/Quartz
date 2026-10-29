// 20260918 ZJH P3 图像运算：见 ImageMathParams.h 头注
#include "ImageMathTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"
#include <QMetaType>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> ImageMathTool::outputFields() const {
    return {field("image", "结果图", QMetaType::UnknownType),
            field("mean", "结果均值", QMetaType::Double),
            field("deviation", "结果标准差", QMetaType::Double),
            field("maxGray", "结果最大灰度", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ImageMathTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("maxGray"), {dNaN});

    // 20260918 ZJH 两张图各报各的：只说"缺输入图"会让用户不知道该去查哪一头
    if (m_params.imageFromB().isEmpty()) {
        ctx.strError = QCoreApplication::translate("ImageMathTool", "没有指定图像 B：本节点要两张图才算得动");
        return abi::ToolStatus::ConfigError;
    }
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("ImageMathTool", "没有图像 A：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    if (!table.hasImage(m_params.imageFromB())) {
        ctx.strError = QCoreApplication::translate("ImageMathTool", "没有图像 B：%1").arg(m_params.imageFromB());
        return abi::ToolStatus::BadInput;
    }
    try {
        HalconCpp::HImage imgA = table.image(m_params.imageFrom());
        HalconCpp::HImage imgB = table.image(m_params.imageFromB());
        if (imgA.CountChannels() > 1) imgA = imgA.Rgb1ToGray();
        if (imgB.CountChannels() > 1) imgB = imgB.Rgb1ToGray();
        const Hlong nWA = imgA.Width().L(), nHA = imgA.Height().L();
        const Hlong nWB = imgB.Width().L(), nHB = imgB.Height().L();
        if (nWA != nWB || nHA != nHB) {
            // 20260918 ZJH **不自动缩放**：缩放会静默改变量测口径（差值的绝对大小、掩模的对齐位置全都变）。
            // 把两边图幅摆出来，让用户自己决定是插一个几何校正还是换个来源
            ctx.strError = QCoreApplication::translate("ImageMathTool", "两张图尺寸不同：A 是 %1×%2，B 是 %3×%4。"
                                          "本节点不自动缩放（那会静默改变量测口径）——请先用几何校正把它们对齐")
                               .arg(static_cast<qint64>(nWA)).arg(static_cast<qint64>(nHA))
                               .arg(static_cast<qint64>(nWB)).arg(static_cast<qint64>(nHB));
            return abi::ToolStatus::BadInput;
        }

        const QString strOp = m_params.op();
        HalconCpp::HImage imgOut;
        if (strOp == QLatin1String("absdiff")) {
            // 20260918 ZJH Mult 参数是结果的整体增益，固定 1.0：放大差值是"增强"，不是"求差"，
            // 想放大的人应该在后面接预处理的拉满量程，那样至少看得见自己放大了多少
            imgOut = imgA.AbsDiffImage(imgB, 1.0);
        } else if (strOp == QLatin1String("sub")) {
            // 20260918 ZJH Add 偏移固定 0、Mult 固定 1：byte 图的负值会被截断到 0，这正是"只要 A 比 B 亮的部分"的语义
            imgOut = imgA.SubImage(imgB, 1.0, 0.0);
        } else if (strOp == QLatin1String("add")) {
            imgOut = imgA.AddImage(imgB, 1.0, 0.0);
        } else if (strOp == QLatin1String("mult")) {
            // 20260918 ZJH 当掩模用时 B 是二值图（0 / 255）：除以 255 才能让掩模内的灰度保持原值，
            // 否则乘完整幅溢出饱和成全白。这个 1/255 不是魔数，是"二值掩模"这个用法的题中之义
            imgOut = imgA.MultImage(imgB, 1.0 / 255.0, 0.0);
        } else {
            // weighted：A×wa + B×wb + offset
            imgOut = imgA.AddImage(imgB, 1.0, 0.0);   // 占位，下面按权重重算
            imgOut = imgA.ScaleImage(m_params.weightA(), 0.0)
                         .AddImage(imgB.ScaleImage(m_params.weightB(), 0.0), 1.0, m_params.offset());
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);
        // 20260918 ZJH HALCON 绑定偏差：intensity 算子要 (Regions, Image)，C++ 里它挂在 HRegion 上、
        // 不在 HImage 上；要整幅的均值就拿这张图自己的定义域当区域。返回值是均值、出参是标准差
        HalconCpp::HTuple htDev;
        const HalconCpp::HTuple htMean = imgOut.GetDomain().Intensity(imgOut, &htDev);
        const double dMean = htMean.Length() > 0 ? htMean[0].D() : dNaN;
        const double dDev = htDev.Length() > 0 ? htDev[0].D() : dNaN;
        HalconCpp::HTuple htMin, htMax, htRange;
        imgOut.MinMaxGray(imgOut, 0, &htMin, &htMax, &htRange);
        const double dMaxGray = htMax.Length() > 0 ? htMax[0].D() : dNaN;
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dDev});
        table.setScalar(ctx.strNode, QStringLiteral("maxGray"), {dMaxGray});

        const bool bOk = abi::CheckItem::inRange(dMean, m_params.meanMin(), m_params.meanMax());
        abi::CheckItem it;
        it.strName = QStringLiteral("结果均值");
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("mean"));
        it.dValue = dMean;
        it.dMin = m_params.meanMin();
        it.dMax = m_params.meanMax();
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
