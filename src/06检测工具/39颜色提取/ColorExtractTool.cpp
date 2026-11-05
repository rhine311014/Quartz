// 20260918 ZJH P3 颜色提取：见 ColorExtractParams.h 头注
#include "ColorExtractTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"
#include <QMetaType>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 输出字段声明：提取图、拆通道的三张图、选中点数与占比、结果均值，加通用的通过 / 检查项 / 叠加
QVector<abi::FieldDesc> ColorExtractTool::outputFields() const {
    // 20261031 ZJH 逐项声明字段名、显示名与类型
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

// 20261031 ZJH 每帧提颜色：核输入是彩图，拆出 R / G / B，按方式出图，颜色距离档再数选中像素并判占比
abi::ToolStatus ColorExtractTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    clearStaleOutputImages(table, ctx.strNode, {"image", "imageR", "imageG", "imageB"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH NaN：没量到的数值写它
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});                   // 20261031 ZJH 先判不通过，走完才改
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});                     // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});                   // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("selectedCount"), {dNaN});                 // 20261031 ZJH 选中点数缺省 NaN
    table.setScalar(ctx.strNode, QStringLiteral("selectedRatio"), {dNaN});                 // 20261031 ZJH 选中占比缺省 NaN
    table.setScalar(ctx.strNode, QStringLiteral("meanValue"), {dNaN});                     // 20261031 ZJH 结果均值缺省 NaN
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 结果表里没有输入图：报输入错
        // 20261031 ZJH 说清缺的是哪个图键
        ctx.strError = QCoreApplication::translate("ColorExtractTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入错（不是业务 NG）
    }
    try {  // 20261031 ZJH HALCON 调用都在 try 里
        const HalconCpp::HImage imgIn = table.image(m_params.imageFrom());  // 20261031 ZJH 从结果表取输入图
        const Hlong nChan = imgIn.CountChannels();  // 20261031 ZJH 通道数
        // 20260918 ZJH 灰度图进来当场报，别静默算。灰度图走 decompose3 会抛一句英文异常，
        // 而真正要告诉用户的是「这个节点要彩色图，你上游给的是灰度」——现场少查半小时
        if (nChan < 3) {
            // 20261031 ZJH 说清只有几个通道、该怎么改上游
            ctx.strError = QCoreApplication::translate("ColorExtractTool", "输入不是彩色图（只有 %1 个通道）：颜色提取要三通道 RGB 图。"
                                          "请把上游换成彩色相机/彩色图，或者去掉中间那些转灰度的节点")
                               .arg(static_cast<qint64>(nChan));
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入错
        }
        const Hlong nW = imgIn.Width().L(), nH = imgIn.Height().L();  // 20261031 ZJH 图宽、图高
        HalconCpp::HImage imgG, imgB;          // 20261031 ZJH G、B 通道（出参）
        const HalconCpp::HImage imgR = imgIn.Decompose3(&imgG, &imgB);  // 20261031 ZJH 拆成三个通道，返回值是 R

        HalconCpp::HImage imgOut;              // 20261031 ZJH 输出图
        double dCount = dNaN, dRatio = dNaN;   // 20261031 ZJH 选中点数与占比，缺省 NaN（只有颜色距离档才算）
        bool bJudge = false;                   // 20261031 ZJH 要不要判占比（只有颜色距离档判）

        if (m_params.mode() == QLatin1String("split")) {   // 20261021 ZJH Q16c-P4：三张都出，image 给 R
            imgOut = imgR;                     // 20261031 ZJH 主输出图给 R
            table.setImage(ctx.strNode, QStringLiteral("imageR"), imgR);  // 20261031 ZJH R 通道图
            table.setImage(ctx.strNode, QStringLiteral("imageG"), imgG);  // 20261031 ZJH G 通道图
            table.setImage(ctx.strNode, QStringLiteral("imageB"), imgB);  // 20261031 ZJH B 通道图
        } else if (m_params.mode() == QLatin1String("gray")) {   // 20261021 ZJH Q16c-P4：转灰度（同图像源的转灰度）
            imgOut = imgIn.Rgb1ToGray();  // 20261031 ZJH 按 RGB 转成一张灰度图
        } else if (m_params.mode() == QLatin1String("channel")) {         // 20261031 ZJH 通道提取
            const QString strCh = m_params.channel();  // 20261031 ZJH 选的通道
            if (strCh == QLatin1String("r")) {         // 20261031 ZJH 红
                imgOut = imgR;  // 20261031 ZJH R 通道当输出
            } else if (strCh == QLatin1String("g")) {  // 20261031 ZJH 绿
                imgOut = imgG;  // 20261031 ZJH G 通道当输出
            } else if (strCh == QLatin1String("b")) {  // 20261031 ZJH 蓝
                imgOut = imgB;  // 20261031 ZJH B 通道当输出
            } else {            // 20261031 ZJH H / S / V：先转 HSV
                // 20260918 ZJH HALCON 绑定偏差：trans_from_rgb 的三个输出里，**第一个是返回值**
                // （这里是 H），后两个才是出参（S、V）。照着算子文档的参数顺序写成三个出参会编不过
                HalconCpp::HImage imgS, imgV;
                // 20261031 ZJH RGB 转 HSV：返回 H，S、V 走出参
                const HalconCpp::HImage imgH = imgR.TransFromRgb(imgG, imgB, &imgS, &imgV,
                                                                 HalconCpp::HString("hsv"));
                // 20261031 ZJH 按所选通道取 H、S 或 V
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
            // 20261031 ZJH G 通道转实数
            const HalconCpp::HImage imgGr = imgG.ConvertImageType(HalconCpp::HString("real"));
            // 20261031 ZJH B 通道转实数
            const HalconCpp::HImage imgBr = imgB.ConvertImageType(HalconCpp::HString("real"));
            // scale_image(Image, Mult, Add) = Image × Mult + Add，所以 Mult=1、Add=−参考值 就是做差
            const HalconCpp::HImage dR = imgRr.ScaleImage(1.0, -m_params.refR());
            const HalconCpp::HImage dG = imgGr.ScaleImage(1.0, -m_params.refG());  // 20261031 ZJH G 减参考绿
            const HalconCpp::HImage dB = imgBr.ScaleImage(1.0, -m_params.refB());  // 20261031 ZJH B 减参考蓝
            // 平方和：mult_image(A, A, 1, 0) 就是逐像素平方
            const HalconCpp::HImage imgSum = dR.MultImage(dR, 1.0, 0.0)
                                                 .AddImage(dG.MultImage(dG, 1.0, 0.0), 1.0, 0.0)
                                                 .AddImage(dB.MultImage(dB, 1.0, 0.0), 1.0, 0.0);
            const HalconCpp::HImage imgDist = imgSum.SqrtImage();  // 20261031 ZJH 开方得到逐像素的 RGB 欧氏距离

            // 20260918 ZJH 在 **real** 距离图上做阈值，不在转成 byte 之后：容差可以大到 442，
            // 而 byte 图最多 255——先转 byte 再判的话，容差超过 255 的那一段全部失效
            const HalconCpp::HRegion regSel = imgDist.Threshold(0.0, m_params.tolerance());
            const HalconCpp::HTuple htArea = regSel.Area();  // 20261031 ZJH 选中区域的面积
            dCount = htArea.Length() > 0 ? htArea[0].D() : 0.0;  // 20261031 ZJH 选中点数，取不到按 0
            // 20261031 ZJH 选中占比 = 点数 ÷ 图幅，图幅为 0 时 NaN
            dRatio = (nW > 0 && nH > 0) ? dCount / (static_cast<double>(nW) * static_cast<double>(nH)) : dNaN;
            bJudge = true;  // 20261031 ZJH 这一档要判占比
            // 输出：二值档给 0/255 的选中图（接斑点/当掩模），灰度档给距离图本身（人眼调容差）。
            // 转 byte 时 HALCON 自己会把超过 255 的距离夹到 255，正是想要的"太远就一律最亮"
            imgOut = m_params.binaryOut() ? regSel.RegionToBin(255, 0, nW, nH)
                                          : imgDist.ConvertImageType(HalconCpp::HString("byte"));
        }

        table.setImage(ctx.strNode, QStringLiteral("image"), imgOut);  // 20261031 ZJH 输出图写进结果表
        HalconCpp::HTuple htDev;  // 20261031 ZJH 标准差（本算子不用，只为接出参）
        const HalconCpp::HTuple htMean = imgOut.GetDomain().Intensity(imgOut, &htDev);  // 20261031 ZJH 整幅灰度均值
        // 20261031 ZJH 结果均值，取不到就 NaN
        table.setScalar(ctx.strNode, QStringLiteral("meanValue"),
                        {htMean.Length() > 0 ? htMean[0].D() : dNaN});
        table.setScalar(ctx.strNode, QStringLiteral("selectedCount"), {dCount});        // 20261031 ZJH 选中点数
        table.setScalar(ctx.strNode, QStringLiteral("selectedRatio"), {dRatio});        // 20261031 ZJH 选中占比

        if (!bJudge) {  // 20261031 ZJH 不判占比的方式：跑通即通过
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});         // 20261031 ZJH 通过
            return abi::ToolStatus::Ok;  // 20261031 ZJH 跑通即 Ok
        }
        // 20261031 ZJH 占比在上下限之内才通过（NaN 不通过）
        const bool bOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        abi::CheckItem it;               // 20261031 ZJH 检查项：选中占比
        it.strName = QStringLiteral("选中占比");  // 20261031 ZJH 检查项表里显示的名字
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("selectedRatio"));  // 20261031 ZJH 来源：选中占比字段
        it.dValue = dRatio;                   // 20261031 ZJH 检查项的值：本帧的选中占比
        it.dMin = m_params.ratioMin();        // 20261031 ZJH 下限取判定参数「选中占比下限」
        it.dMax = m_params.ratioMax();        // 20261031 ZJH 上限取判定参数「选中占比上限」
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
