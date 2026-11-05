// 20260923 ZJH 景深融合：见 EdofParams.h 头注
#include "EdofTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <limits>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

// 20261031 ZJH 输出字段声明：合成清晰图、深度图、置信度图与实际层数，加通用的通过 / 检查项 / 叠加
QVector<abi::FieldDesc> EdofTool::outputFields() const {
    // 20260923 ZJH fused 排第一：它是**用户点名要的那一张**（处处清晰），
    // 下游检测节点的「输入图键」多半要指到它
    return {field("fused", "合成清晰图", QMetaType::UnknownType),
            field("depth", "深度图", QMetaType::UnknownType),
            field("confidence", "置信度图", QMetaType::UnknownType),
            field("usedLayers", "实际用了几层", QMetaType::Int),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧景深融合：逐层取图、转灰度、转 byte、核图幅，拼成多通道图求深度与置信度，再按深度挑出合成清晰图
abi::ToolStatus EdofTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    clearStaleOutputImages(table, ctx.strNode, {"fused", "depth", "confidence"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();                   // 20261031 ZJH NaN：没量到的数值写它
    // 20260923 ZJH 在场性：每轮开头预写，任何提前 return 之后面板上都不会挂着上一帧的数字
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});              // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});            // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("usedLayers"), {dNaN});             // 20261031 ZJH 实际层数缺省 NaN

    const QStringList& lstKeys = m_params.imageKeys();  // 20261031 ZJH 按对焦顺序的图键表
    // 20260923 ZJH 逐个点名缺的那张——现场少接一路对焦位置是常见情形，说清楚是哪一个省一轮排查
    for (const QString& strKey : lstKeys) {
        if (!table.hasImage(strKey)) {                  // 20261031 ZJH 缺这一层就报
            // 20261031 ZJH 点名缺的图键与要几层
            ctx.strError = QCoreApplication::translate("EdofTool", "没有输入图：%1（景深融合要 %2 层，按「输入图键」里列的顺序）")
                               .arg(strKey).arg(lstKeys.size());
            return abi::ToolStatus::BadInput;           // 20261031 ZJH 输入错（不是业务 NG）
        }
    }

    try {  // 20261031 ZJH HALCON 调用都在 try 里
        // ---- 把 N 张图打包成 HALCON 要的**多通道图** ----
        // 20260923 ZJH 文档原文：「The images of the focus sequence have to be passed as a
        // multi channel image」。**与光度立体恰好相反**——那边要图像数组（ConcatObj 之后直接用），
        // 这边要先 ConcatObj 成数组、再 ChannelsToImage 合成多通道。抄错就会当场抛异常
        HalconCpp::HImage imgArray;
        int nW = 0, nH = 0;  // 20261031 ZJH 第一层的图宽、图高（后面的都要与它一致）
        for (int i = 0; i < lstKeys.size(); ++i) {  // 20261031 ZJH 按对焦顺序逐层取图
            HalconCpp::HImage one = table.image(lstKeys.at(i));  // 20261031 ZJH 取第 i 层
            // 20260923 ZJH 彩色先转灰：清晰度判据按灰度算；而且 depth_from_focus 的每个通道
            // 就是一个对焦层，彩色图进来会让"通道"这件事有两重含义
            if (one.CountChannels() > 1) one = one.Rgb1ToGray();
            // 20260923 ZJH **只吃 byte**（文档 Parameters 段明写，与光度立体支持 uint2 不同）。
            // 12 bit 相机的 uint2 图直接进去会报错，在这里显式转掉并说清楚
            if (one.GetImageType() != HalconCpp::HTuple("byte")) {
                one = one.ConvertImageType("byte");  // 20261031 ZJH 不是 byte 就转成 byte
            }
            Hlong w = 0, h = 0;                      // 20261031 ZJH 这一层的宽、高
            one.GetImageSize(&w, &h);                // 20261031 ZJH 取图幅
            if (i == 0) { nW = static_cast<int>(w); nH = static_cast<int>(h); }  // 20261031 ZJH 第一层：记下图幅
            else if (static_cast<int>(w) != nW || static_cast<int>(h) != nH) {   // 20261031 ZJH 后面几层：图幅与第一层不同就报
                // 20261031 ZJH 点名是第几层、两边各多大
                ctx.strError = QCoreApplication::translate("EdofTool", "第 %1 层「%2」是 %3×%4，与第一层的 %5×%6 不一致；"
                                              "景深融合要求 N 层是同一视野、只改对焦距离")
                                   .arg(i + 1).arg(lstKeys.at(i)).arg(w).arg(h).arg(nW).arg(nH);
                return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入错
            }
            imgArray = (i == 0) ? one : imgArray.ConcatObj(one);  // 20261031 ZJH 第一层直接用，其余依次拼进图像数组
        }
        const HalconCpp::HImage imgMulti = imgArray.ChannelsToImage();  // 20261031 ZJH 图像数组合成一幅多通道图（每层一个通道）

        // ---- 深度 + 置信度 ----
        // 20260923 ZJH Filter 可以是单个字符串，也可以是 ['highpass', 掩膜宽, 掩膜高]。
        // 我们把窗口做成一个参数，行列同值——现场没有"横着比竖着更清晰"这种需求，
        // 给两个框只会让人多猜一次
        HalconCpp::HTuple htFilter;
        htFilter.Append(m_params.filter().toStdString().c_str());  // 20261031 ZJH 判据名
        htFilter.Append(static_cast<Hlong>(m_params.filterMask()));  // 20261031 ZJH 掩膜宽
        htFilter.Append(static_cast<Hlong>(m_params.filterMask()));  // 20261031 ZJH 掩膜高（与宽同值）
        HalconCpp::HImage imgConfidence;  // 20261031 ZJH 置信度图（出参）
        // 20261031 ZJH 按判据与取层方式求深度图，置信度走出参
        const HalconCpp::HImage imgDepth =
            imgMulti.DepthFromFocus(&imgConfidence, htFilter,
                                    m_params.selection().toStdString().c_str());

        // 20261031 ZJH 深度图有才写进结果表
        if (imgDepth.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("depth"), imgDepth);
        // 20261031 ZJH 置信度图有才写进结果表
        if (imgConfidence.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("confidence"), imgConfidence);

        // ---- 合成清晰图 ----
        // 20260923 ZJH 逐像素按深度图给的层号，从多通道图里挑出那一层的灰度——
        // 这就是"处处清晰"的那张。HALCON 的 select_grayvalues_from_channels 一步到位，
        // 不必自己逐像素搬（那在 20 MP 上是秒级的事）
        if (m_params.outputFused() && imgDepth.IsInitialized()) {
            // 20261031 ZJH 按深度图的层号逐像素挑出那一层的灰度
            const HalconCpp::HImage imgFused = imgMulti.SelectGrayvaluesFromChannels(imgDepth);
            // 20261031 ZJH 合成清晰图有才写进结果表
            if (imgFused.IsInitialized()) table.setImage(ctx.strNode, QStringLiteral("fused"), imgFused);
        }

        table.setScalar(ctx.strNode, QStringLiteral("usedLayers"), {lstKeys.size()});  // 20261031 ZJH 实际用了几层
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});            // 20261031 ZJH 跑通即通过
        return abi::ToolStatus::Ok;  // 20261031 ZJH 跑通即 Ok
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 报错：授权类翻成人话，其余原样透出
        const QString strMsg = QString::fromUtf8(e.ErrorMessage().Text());             // 20261031 ZJH HALCON 原话
        // 20260923 ZJH 授权那一种翻译成人话：depth_from_focus 属 3D Metrology 模块，
        // 不在 Foundation 里，用 Foundation 授权跑会报一句看不懂的许可错误
        if (isHalconLicenseError(e)) {
            // 20260929 ZJH 讲义精读 P3：按错误码判（同光度立体）：#2006 是「这个算子不在授权里」，其余授权码另说
            ctx.strError = (e.ErrorCode() == kErrNoLicenseForOperator)
                ? QCoreApplication::translate("EdofTool", "景深融合需要 HALCON **3D Metrology** 模块授权（不在 Foundation 里）。HALCON 原话：%1").arg(strMsg)
                : QCoreApplication::translate("EdofTool", "HALCON 授权出错（#%1：授权过期、找不到授权或连不上授权服务器）。HALCON 原话：%2")
                      .arg(static_cast<int>(e.ErrorCode())).arg(strMsg);
        } else {  // 20261031 ZJH 其余错误带上出错的算子名
            ctx.strError = QCoreApplication::translate("EdofTool", "景深融合失败：%1").arg(halconErrorText(e));   // 20260929 ZJH 带上出错的算子名
        }
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行失败（不是业务 NG）
    } catch (...) {                      // 20261031 ZJH 其余异常一律接住
        // 20260923 ZJH 兜底：run() 的契约是**绝不抛异常**（ITool::run 声明处原话）
        ctx.strError = QCoreApplication::translate("EdofTool", "景深融合失败：未知异常");
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行失败
    }
}

}   // namespace quartz::tools
