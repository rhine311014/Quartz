// 20260918 ZJH P3 颜色提取：见 ColorExtractParams.h 头注
#include "ColorExtractTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"
#include <QMetaType>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

QVector<abi::FieldDesc> ColorExtractTool::outputFields() const {
    return {field("image", "提取图", QMetaType::UnknownType),
            field("imageR", "R 通道", QMetaType::UnknownType), field("imageG", "G 通道", QMetaType::UnknownType),   // 20261021 ZJH Q16c-P4：拆三通道时出
            field("imageB", "B 通道", QMetaType::UnknownType),
            field("selectedCount", "选中点数", QMetaType::Double, "px"),
            field("selectedRatio", "选中占比", QMetaType::Double),
            field("meanValue", "结果均值", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ColorExtractTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image", "imageR", "imageG", "imageB"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("selectedCount"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("selectedRatio"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("meanValue"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("ColorExtractTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage imgIn = table.image(m_params.imageFrom());
        const Hlong nChan = imgIn.CountChannels();
        // 20260918 ZJH 灰度图进来当场报，别静默算。灰度图走 decompose3 会抛一句英文异常，
        // 而真正要告诉用户的是「这个节点要彩色图，你上游给的是灰度」——现场少查半小时
        if (nChan < 3) {
            ctx.strError = QCoreApplication::translate("ColorExtractTool", "输入不是彩色图（只有 %1 个通道）：颜色提取要三通道 RGB 图。"
                                          "请把上游换成彩色相机/彩色图，或者去掉中间那些转灰度的节点")
                               .arg(static_cast<qint64>(nChan));
            return abi::ToolStatus::BadInput;
        }
        const Hlong nW = imgIn.Width().L(), nH = imgIn.Height().L();
        HalconCpp::HImage imgG, imgB;
        const HalconCpp::HImage imgR = imgIn.Decompose3(&imgG, &imgB);

        HalconCpp::HImage imgOut;
        double dCount = dNaN, dRatio = dNaN;
        bool bJudge = false;

        if (m_params.mode() == QLatin1String("split")) {   // 20261021 ZJH Q16c-P4：三张都出，image 给 R
            imgOut = imgR;
            table.setImage(ctx.strNode, QStringLiteral("imageR"), imgR);
            table.setImage(ctx.strNode, QStringLiteral("imageG"), imgG);
            table.setImage(ctx.strNode, QStringLiteral("imageB"), imgB);
        } else if (m_params.mode() == QLatin1String("gray")) {   // 20261021 ZJH Q16c-P4：转灰度（同图像源的转灰度）
            imgOut = imgIn.Rgb1ToGray();
        } else if (m_params.mode() == QLatin1String("channel")) {
            const QString strCh = m_params.channel();
            if (strCh == QLatin1String("r")) {
                imgOut = imgR;
            } else if (strCh == QLatin1String("g")) {
                imgOut = imgG;
            } else if (strCh == QLatin1String("b")) {
                imgOut = imgB;
            } else {
                // 20260918 ZJH HALCON 绑定偏差：trans_from_rgb 的三个输出里，**第一个是返回值**
                // （这里是 H），后两个才是出参（S、V）。照着算子文档的参数顺序写成三个出参会编不过
                HalconCpp::HImage imgS, imgV;
                const HalconCpp::HImage imgH = imgR.TransFromRgb(imgG, imgB, &imgS, &imgV,
                                                                 HalconCpp::HString("hsv"));
                imgOut = (strCh == QLatin1String("h")) ? imgH
                       : (strCh == QLatin1String("s")) ? imgS
                                                       : imgV;
            }
            // 通道提取不产生"选中"，与图像源/几何校正同一套语义：ok 恒真表示这一段跑通了
        } else {
            // 20260918 ZJH 颜色距离：先把三个通道转成 real 再算。**必须转 real**——byte 图上
            // (R − 参考红) 的负值会被截断到 0，于是"比参考色暗"和"正好等于参考色"算出来一样近，
            // 距离图会整片塌掉。这是这段代码里最容易写错、且错了还看着像对的一处
            const HalconCpp::HImage imgRr = imgR.ConvertImageType(HalconCpp::HString("real"));
            const HalconCpp::HImage imgGr = imgG.ConvertImageType(HalconCpp::HString("real"));
            const HalconCpp::HImage imgBr = imgB.ConvertImageType(HalconCpp::HString("real"));
            // scale_image(Image, Mult, Add) = Image × Mult + Add，所以 Mult=1、Add=−参考值 就是做差
            const HalconCpp::HImage dR = imgRr.ScaleImage(1.0, -m_params.refR());
            const HalconCpp::HImage dG = imgGr.ScaleImage(1.0, -m_params.refG());
            const HalconCpp::HImage dB = imgBr.ScaleImage(1.0, -m_params.refB());
            // 平方和：mult_image(A, A, 1, 0) 就是逐像素平方
            const HalconCpp::HImage imgSum = dR.MultImage(dR, 1.0, 0.0)
                                                 .AddImage(dG.MultImage(dG, 1.0, 0.0), 1.0, 0.0)
                                                 .AddImage(dB.MultImage(dB, 1.0, 0.0), 1.0, 0.0);
            const HalconCpp::HImage imgDist = imgSum.SqrtImage();

            // 20260918 ZJH 在 **real** 距离图上做阈值，不在转成 byte 之后：容差可以大到 442，
            // 而 byte 图最多 255——先转 byte 再判的话，容差超过 255 的那一段全部失效
            const HalconCpp::HRegion regSel = imgDist.Threshold(0.0, m_params.tolerance());
            const HalconCpp::HTuple htArea = regSel.Area();
            dCount = htArea.Length() > 0 ? htArea[0].D() : 0.0;
            dRatio = (nW > 0 && nH > 0) ? dCount / (static_cast<double>(nW) * static_cast<double>(nH)) : dNaN;
            bJudge = true;
            // 输出：二值档给 0/255 的选中图（接斑点/当掩模），灰度档给距离图本身（人眼调容差）。
            // 转 byte 时 HALCON 自己会把超过 255 的距离夹到 255，正是想要的"太远就一律最亮"
            imgOut = m_params.binaryOut() ? regSel.RegionToBin(255, 0, nW, nH)
                                          : imgDist.ConvertImageType(HalconCpp::HString("byte"));
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);
        HalconCpp::HTuple htDev;
        const HalconCpp::HTuple htMean = imgOut.GetDomain().Intensity(imgOut, &htDev);
        table.setScalar(ctx.strNode, QStringLiteral("meanValue"),
                        {htMean.Length() > 0 ? htMean[0].D() : dNaN});
        table.setScalar(ctx.strNode, QStringLiteral("selectedCount"), {dCount});
        table.setScalar(ctx.strNode, QStringLiteral("selectedRatio"), {dRatio});

        if (!bJudge) {
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
            return abi::ToolStatus::Ok;
        }
        const bool bOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        abi::CheckItem it;
        it.strName = QStringLiteral("选中占比");
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("selectedRatio"));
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
