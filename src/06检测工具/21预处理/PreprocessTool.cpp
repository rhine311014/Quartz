#include "PreprocessTool.h"
#include "CheckItem.h"
#include "Kernels.h"       // 20260913 ZJH 帧平均与图像统计走自研 SIMD 内核（三档运行时分发）
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <cmath>
#include <limits>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

// 20260913 ZJH 帧平均只对 byte 图成立：累加器是 uint32、取回是 u8，换成 uint2/real 语义就不对了。
// 与其悄悄跳过这一段（用户会以为开了其实没开），不如明确报出来
constexpr const char* kByteType = "byte";

}   // namespace

// 20261031 ZJH 声明本节点的输出字段：处理后的图、灰度统计、帧数、映射区间与系数、判定
QVector<abi::FieldDesc> PreprocessTool::outputFields() const {
    // 20260913 ZJH image 是本节点的主产物：下游把 imageFrom 指到「<本节点名>.image」就用上了，
    // 原图仍原样留在上游，随时可以对照。
    // mean/deviation 不是摆设——照明漂移、镜头脏污、增益被改，都会先在这两个数上现形；
    // 它们由自研 SIMD 内核在**输出图**的连续缓冲上一遍扫出来，不必为此建 HALCON 区域对象
    // 20261029 ZJH 审核 P3b1：彩图（多通道）是全部通道的样本合起来的均值 / 标准差（不是亮度加权、也不只看第 1 通道），见 run() 统计段
    return {field("image", "图像", QMetaType::UnknownType),
            field("mean", "灰度均值", QMetaType::Double), field("deviation", "灰度标准差", QMetaType::Double),
            field("frameCount", "已攒帧数", QMetaType::Int),
            field("grayLo", "映射区间下限", QMetaType::Double), field("grayHi", "映射区间上限", QMetaType::Double),   // 20261021 ZJH Q16c-P4：按区间缩放时用的区间（别的档 NaN）
            field("scaleMult", "缩放系数", QMetaType::Double), field("scaleAdd", "缩放偏移", QMetaType::Double),     // 20261021 ZJH Q16c 评审 B-7：g' = g × 系数 + 偏移（MERLIC Scaling Factor / Offset；别的档 NaN）
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 清空帧平均的累加器与平均图，下一帧重新攒
void PreprocessTool::resetAccumulator() {
    m_vecAcc.clear();  // 20261031 ZJH 累加器清空
    m_vecAvg.clear();  // 20261031 ZJH 平均图清空
    m_nAccW = 0; m_nAccH = 0;  // 20261031 ZJH 图幅归零（下一帧按新图幅重建）
    m_nAccCount = 0;           // 20261031 ZJH 已攒帧数归零
    m_bHasAvg = false;         // 20261031 ZJH 还没有平均图
}

// 20261031 ZJH 跑一帧：六段流水依次处理（各段可关），出处理后的图与灰度统计
abi::ToolStatus PreprocessTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();                   // 20261031 ZJH 本帧的结果表
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没算出来」用的 NaN
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先置不通过，跑完再改
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("mean"), {dNaN});         // 20261031 ZJH 均值先置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dNaN});    // 20261031 ZJH 标准差先置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("frameCount"), {0});  // 20261031 ZJH 已攒帧数先置 0
    table.setScalar(ctx.strNode, QStringLiteral("grayLo"), {dNaN});   // 20261021 ZJH Q16c-P4
    table.setScalar(ctx.strNode, QStringLiteral("grayHi"), {dNaN});      // 20261031 ZJH 映射区间上限先置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("scaleMult"), {dNaN});   // 20261021 ZJH Q16c 评审 B-7
    table.setScalar(ctx.strNode, QStringLiteral("scaleAdd"), {dNaN});    // 20261031 ZJH 缩放偏移先置 NaN
    // 20261031 ZJH 没有输入图：接线错误
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 原因照写
        ctx.strError = QCoreApplication::translate("PreprocessTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 按坏输入返回
    }
    try {  // 20261031 ZJH HALCON 异常统一在末尾转成失败
        HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取输入图，后面各段原地替换它

        // ================= ① 帧平均 =================
        // 20260913 ZJH 放在最前是物理决定的：它作用在**原始帧**上。放到滤波之后等于把已经抹平过的
        // 数据再平均一遍——噪声早就被滤波动过了，平均买不回该有的 √N，白多一次模糊
        if (m_params.frameAvg() >= 2) {
            HalconCpp::HString hsType;  // 20261031 ZJH 像素类型（出参）
            Hlong nW = 0, nH = 0;       // 20261031 ZJH 图宽高（出参）
            void* pPix = img.GetImagePointer1(&hsType, &nW, &nH);  // 20261031 ZJH 第 1 通道的像素缓冲
            const QString strType = QString::fromUtf8(hsType.Text());  // 20261031 ZJH 像素类型名
            // 20261031 ZJH 不是 byte 图：按配置错拒绝
            if (strType != QLatin1String(kByteType)) {
                // 悄悄跳过会让用户以为开了帧平均其实没开——宁可明确拒绝
                ctx.strError = QCoreApplication::translate("PreprocessTool", "帧平均只支持 byte 图，当前是 %1：请在上游转成 8 位灰度，或把帧平均关掉").arg(strType);
                return abi::ToolStatus::ConfigError;  // 20261031 ZJH 按配置错返回
            }
            // 20261029 ZJH 全仓审核 A5 第 10 条：多通道同样拒绝。GetImagePointer1 只取第 1 通道（R），彩色相机关了「转灰度」时
            // 前 N−1 帧出原彩图、攒满那一帧起悄悄变成单通道 R 平均图——下游颜色工具从第 N 帧起报「要彩色图」，灰度算子突然改看 R。
            // 选拒绝不选逐通道累加：改动最小，且与上面「悄悄跳过不如明确拒绝」同一条原则；累加器一字未动，下一帧换回灰度图照常攒
            const Hlong nChannels = img.CountChannels().L();   // 20261029 ZJH 通道数
            // 20261031 ZJH 多于一个通道：按配置错拒绝
            if (nChannels > 1) {
                // 20261029 ZJH 彩图：说清是通道数的问题与两种出路
                ctx.strError = QCoreApplication::translate("PreprocessTool", "帧平均只支持单通道图，当前是 %1 通道：请在图像源打开「转灰度」，或把帧平均关掉").arg(nChannels);
                return abi::ToolStatus::ConfigError;   // 20261029 ZJH 配置问题，不出图
            }
            // 20261031 ZJH 每帧像素数
            const std::size_t nPixels = static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH);
            // 图幅一变，攒到一半的那组就没有意义了（不同尺寸的帧根本没法逐像素相加）
            if (nW != m_nAccW || nH != m_nAccH || m_vecAcc.size() != nPixels) {
                resetAccumulator();  // 20261031 ZJH 先把旧状态全清掉
                m_vecAcc.assign(nPixels, 0u);  // 20261031 ZJH 按新图幅建累加器，全零
                m_vecAvg.assign(nPixels, 0u);  // 20261031 ZJH 平均图缓冲同尺寸
                m_nAccW = nW; m_nAccH = nH;    // 20261031 ZJH 记下累加器对应的图幅
            }
            // 20261031 ZJH 这一帧逐像素加进累加器（SIMD 内核）
            foundation::simd::accumulateU8(m_vecAcc.data(), static_cast<const std::uint8_t*>(pPix), nPixels);
            ++m_nAccCount;                     // 20261031 ZJH 本组已攒帧数加一
            // 20261031 ZJH 攒满一组
            if (m_nAccCount >= m_params.frameAvg()) {
                // 这一组攒满：算出平均图并留着，累加器清零开下一组
                foundation::simd::averageToU8(m_vecAvg.data(), m_vecAcc.data(), nPixels,
                                              static_cast<std::uint32_t>(m_nAccCount));
                m_bHasAvg = true;  // 20261031 ZJH 有平均图了
                std::fill(m_vecAcc.begin(), m_vecAcc.end(), 0u);  // 20261031 ZJH 累加器清零
                m_nAccCount = 0;   // 20261031 ZJH 开下一组
            }
            // 「保持」语义：已经有算好的平均图就一直出它，直到下一组攒满；第一组还没满时原样出当前帧
            //（不能等——下游每帧都要图）。理由见 PreprocessTool.h 的成员注释
            if (m_bHasAvg) {
                img = HalconCpp::HImage(kByteType, nW, nH, m_vecAvg.data());  // 20261031 ZJH 用平均图像素建一张 byte 图换掉输出
            }
        }

        // ================= ② 阴影校正 =================
        // 低频：把照明不均压平。放在去噪之前——两者作用的频段不同、互不干扰；反过来则会把
        // 校正引入的边界效应一起糊开
        if (m_params.shading() == QStringLiteral("illuminate")) {
            const Hlong nMask = static_cast<Hlong>(m_params.shadingMask());  // 20261031 ZJH 校正掩码（宽高同值）
            img = img.Illuminate(nMask, nMask, m_params.shadingFactor());    // 20261031 ZJH 照度均匀化：掩码宽、高与强度
        }

        // ================= ③ 去噪 =================
        if (m_params.denoise() == QStringLiteral("mean")) {
            const Hlong nMask = static_cast<Hlong>(m_params.denoiseMask());  // 20261031 ZJH 均值掩码（宽高同值）
            img = img.MeanImage(nMask, nMask);  // 20261031 ZJH 均值滤波
        } else if (m_params.denoise() == QStringLiteral("median")) {         // 20261031 ZJH 中值
            // 20260913 ZJH HALCON 偏差（HImage.h 确认）：MedianImage(MaskType, Radius, Margin) 取的是
            // **半径**而不是边长，且 Margin 是 HTuple（边界处理方式）。界面上给的是「掩码边长」这一套
            // 与均值一致的口径，这里换算成半径：边长 = 2×半径+1 ⇒ 半径 = (边长−1)/2。
            // 参数层已保证边长是奇数，所以这个除法是精确的
            const Hlong nRadius = static_cast<Hlong>((m_params.denoiseMask() - 1) / 2);
            // 20261031 ZJH 圆形掩码中值，边界按镜像处理
            img = img.MedianImage(HalconCpp::HString("circle"), nRadius, HalconCpp::HTuple("mirrored"));
        } else if (m_params.denoise() == QStringLiteral("gauss")) {  // 20261031 ZJH 高斯
            // gauss_filter 的 Size 只认 3/5/7/9/11，参数做成了枚举，界面上选不出别的来
            img = img.GaussFilter(static_cast<Hlong>(m_params.gaussSize()));
        }

        // ================= ④ 增强 =================
        // 必须在去噪之后：否则等于把噪声一起放大
        if (m_params.enhance() == QStringLiteral("emphasize")) {
            const Hlong nMask = static_cast<Hlong>(m_params.enhanceMask());  // 20261031 ZJH 锐化掩码（宽高同值）
            img = img.Emphasize(nMask, nMask, m_params.enhanceFactor());     // 20261031 ZJH 锐化：掩码宽、高与强度
        } else if (m_params.enhance() == QStringLiteral("equHisto")) {       // 20261031 ZJH 直方图均衡
            img = img.EquHistoImage();  // 20261031 ZJH 全局直方图均衡
        } else if (m_params.enhance() == QStringLiteral("scaleMax")) {       // 20261031 ZJH 拉满量程
            img = img.ScaleImageMax();  // 20261031 ZJH 灰度线性拉满到全量程
        }

        // ================= ⑤ 灰度形态学 =================
        // 20260913 ZJH HALCON 偏差（HImage.h 确认）：这四个的参数序是 (MaskHeight, MaskWidth)，
        // **高在前**，与 mean_image 的 (MaskWidth, MaskHeight) 相反。这里用的是正方形结构元，
        // 两个实参相同所以写反也看不出来——正因为看不出来，更要在注释里点明，免得日后改成矩形时踩
        if (m_params.morph() != QStringLiteral("off")) {
            const Hlong nMask = static_cast<Hlong>(m_params.morphMask());  // 20261031 ZJH 结构元边长（正方形）
            const QString strMorph = m_params.morph();                     // 20261031 ZJH 选的运算
            if      (strMorph == QStringLiteral("open"))   img = img.GrayOpeningRect(nMask, nMask);  // 20261031 ZJH 开运算：压掉比结构元小的亮细节
            else if (strMorph == QStringLiteral("close"))  img = img.GrayClosingRect(nMask, nMask);  // 20261031 ZJH 闭运算：填掉比结构元小的暗细节
            else if (strMorph == QStringLiteral("dilate")) img = img.GrayDilationRect(nMask, nMask);  // 20261031 ZJH 灰度膨胀
            else if (strMorph == QStringLiteral("erode"))  img = img.GrayErosionRect(nMask, nMask);   // 20261031 ZJH 灰度腐蚀
        }

        // ================= ⑥ 灰度映射（20261021 ZJH Q16c-P4，设计 R4）=================
        const QString strMap = m_params.grayMap();
        // 20261031 ZJH 按档位做灰度映射，先看反相
        if (strMap == QStringLiteral("invert")) {
            img = img.InvertImage();   // 20261021 ZJH 反相（byte：255 − g）
        } else if (strMap == QStringLiteral("gainOffset")) {            // 20261031 ZJH 增益 / 偏移
            img = img.ScaleImage(m_params.gain(), m_params.offset());   // 20261021 ZJH g × 增益 + 偏移（byte 自动截到 0–255）
        } else if (strMap == QStringLiteral("byteScaled")) {      // 20261031 ZJH 转 8 位（拉伸）
            img = img.ScaleImageMax().ConvertImageType("byte");   // 20261021 ZJH 整幅拉满再转 8 位
        } else if (strMap == QStringLiteral("byteClipped")) {     // 20261031 ZJH 转 8 位（截断）
            img = img.ConvertImageType("byte");   // 20261021 ZJH 直接转（超出 0–255 的截掉）
        } else if (strMap == QStringLiteral("range8")) {                   // 20261031 ZJH 按灰度区间缩放到 8 位
            double dLo = m_params.rangeMin(), dHi = m_params.rangeMax();   // 20261021 ZJH 指定区间
            if (m_params.rangeSource() != QStringLiteral("fixed")) {   // 20261021 ZJH 整幅 / 区域里量最小 / 最大灰度
                HalconCpp::HRegion hoRoi = img.GetDomain();             // 20261021 ZJH 整幅 = 图的 domain
                if (m_params.rangeSource() == QStringLiteral("roi")) {  // 20261021 ZJH 区域：夹到图内（Q16c 评审 A-6）
                    HalconCpp::HRegion hoBox;  // 20261031 ZJH 用户画的框
                    // 20261031 ZJH 按参数生成轴对齐框
                    hoBox.GenRectangle1(m_params.rangeR1(), m_params.rangeC1(), m_params.rangeR2(), m_params.rangeC2());
                    hoRoi = hoBox.Intersection(hoRoi);     // 20261031 ZJH 与图的域求交，夹到图内
                }
                double dAr = 0.0, dAc = 0.0;   // 20261021 ZJH 面积中心（不用）
                if (hoRoi.AreaCenter(&dAr, &dAc) <= 0) {   // 20261021 ZJH 框整个在图外：说清楚（不是「灰度一样」）
                    // 20261031 ZJH 原因照写
                    ctx.strError = QCoreApplication::translate("PreprocessTool", "量区间的区域整个在图外：把框画到图里，或改成整幅里量");
                    return abi::ToolStatus::ConfigError;   // 20261031 ZJH 按配置错返回
                }
                // 20261021 ZJH 彩图三个通道合起来量（min_max_gray 只看第一通道，按它缩放另两个通道会截掉）
                const Hlong nCh = img.CountChannels().L();
                // 20261031 ZJH 逐通道量最小 / 最大，取全部通道的总区间
                for (Hlong k = 1; k <= nCh; ++k) {
                    double dChLo = 0.0, dChHi = 0.0, dRange = 0.0;  // 20261031 ZJH 这一通道的最小、最大与跨度（跨度不用）
                    // 20261031 ZJH 在区域里量这一通道的真实最小 / 最大
                    hoRoi.MinMaxGray(img.AccessChannel(k), 0.0, &dChLo, &dChHi, &dRange);
                    dLo = k == 1 ? dChLo : std::min(dLo, dChLo);    // 20261031 ZJH 第一通道直接取，之后取更小
                    dHi = k == 1 ? dChHi : std::max(dHi, dChHi);    // 20261031 ZJH 第一通道直接取，之后取更大
                }
            }
            // 20261021 ZJH 外扩：区间宽 × % 算出外扩量，两头各扩一半（同 MERLIC Range Expansion，Q16c 评审 B-3）
            const double dExp = 0.5 * (dHi - dLo) * m_params.rangeExpand() / 100.0;
            dLo -= dExp;          // 20261031 ZJH 下限往下扩
            dHi += dExp;          // 20261031 ZJH 上限往上扩
            if (!(dHi > dLo)) {   // 20261021 ZJH 区域里灰度一样平：没法拉，说原因（配置问题）
                // 20261031 ZJH 原因：区域里灰度没有起伏
                ctx.strError = QCoreApplication::translate("PreprocessTool", "量区间的区域里灰度一样（%1）：换一块有明有暗的区域，或改成指定区间").arg(dLo);
                return abi::ToolStatus::ConfigError;    // 20261031 ZJH 按配置错返回
            }
            const double dMult = 255.0 / (dHi - dLo);   // 20261021 ZJH [lo, hi] → [0, 255]
            // 20261031 ZJH 先转浮点线性拉伸，再转 8 位
            img = img.ConvertImageType("real").ScaleImage(dMult, -dLo * dMult).ConvertImageType("byte");
            table.setScalar(ctx.strNode, QStringLiteral("grayLo"), {dLo});               // 20261031 ZJH 写回用的区间下限
            table.setScalar(ctx.strNode, QStringLiteral("grayHi"), {dHi});               // 20261031 ZJH 写回用的区间上限
            table.setScalar(ctx.strNode, QStringLiteral("scaleMult"), {dMult});          // 20261021 ZJH Q16c 评审 B-7
            table.setScalar(ctx.strNode, QStringLiteral("scaleAdd"), {-dLo * dMult});    // 20261031 ZJH 写回缩放偏移（新灰度 = 灰度 × 系数 + 偏移）
        }

        // ================= 输出与诊断 =================
        table.setImage(ctx.strNode, QStringLiteral("image"), img);
        table.setScalar(ctx.strNode, QStringLiteral("frameCount"), {m_nAccCount});  // 20261031 ZJH 写回本组已攒帧数

        // 20260913 ZJH 灰度统计走自研内核：输出图的像素本来就是一块连续缓冲，直接一遍扫出和与平方和，
        // 不必为此建一个 HALCON 区域对象再调 intensity。统计的是**处理之后**的图——现场看这两个数
        // 判断「照明/增益有没有漂」，看的就该是最终喂给测量算子的那一张。
        // 只对 byte 图统计；其它像素类型留 NaN 而不是硬算（内核的契约是 u8）
        // 20261029 ZJH 审核 P3b1：彩图按**全部通道的样本合起来**统计（与第⑥段「彩图三个通道合起来量区间」同一口径）。原先 GetImagePointer1
        // 只扫第 1 通道（R）：彩色相机上 G / B 的增益漂了这两个数纹丝不动。不取亮度加权（0.299R + 0.587G + 0.114B）：蓝通道只占 0.114，
        // 照明漂移照样看不出；合起来统计对任意通道数都成立（帧组的 N 通道图不是 RGB），且每个通道仍是一遍 SIMD 内核、不另建灰度图
        {
            HalconCpp::HString hsType;  // 20261031 ZJH 像素类型（出参）
            Hlong nW = 0, nH = 0;       // 20261031 ZJH 图宽高（出参）
            void* pPix = img.GetImagePointer1(&hsType, &nW, &nH);                   // 20261031 ZJH 第 1 通道的像素缓冲
            // 20261031 ZJH 只统计非空的 byte 图，别的像素类型留 NaN
            if (QString::fromUtf8(hsType.Text()) == QLatin1String(kByteType) && nW > 0 && nH > 0) {
                // 20261031 ZJH 每个通道的像素数
                const std::size_t nPixels = static_cast<std::size_t>(nW) * static_cast<std::size_t>(nH);
                const Hlong nChannels = img.CountChannels().L();                    // 20261029 ZJH 通道数（各通道同型同尺寸）
                foundation::simd::SumSq st =  // 20261031 ZJH 合计用的统计量（下一行先装第 1 通道）
                    foundation::simd::sumSqU8(static_cast<const std::uint8_t*>(pPix), nPixels);   // 20261029 ZJH 第 1 通道的和与平方和（去掉 const：下面要累加别的通道）
                // 20261029 ZJH 第 2 个通道起逐个累加（单通道图不进循环，与原来逐字相同）
                for (Hlong k = 2; k <= nChannels; ++k) {
                    HalconCpp::HString hsChType;                                     // 20261029 ZJH 这一通道的像素类型（出参，不用）
                    Hlong nChW = 0, nChH = 0;                                        // 20261029 ZJH 这一通道的宽高（出参，不用）
                    const HalconCpp::HImage hoCh = img.AccessChannel(k);             // 20261029 ZJH 取第 k 通道（HALCON 通道 1 起）
                    const void* pCh = hoCh.GetImagePointer1(&hsChType, &nChW, &nChH);   // 20261029 ZJH 这一通道的连续缓冲
                    const foundation::simd::SumSq stCh =  // 20261031 ZJH 第 k 通道的统计量（下一行求）
                        foundation::simd::sumSqU8(static_cast<const std::uint8_t*>(pCh), nPixels);   // 20261029 ZJH 这一通道的和与平方和
                    st.nSum += stCh.nSum;                                            // 20261029 ZJH 合进总和
                    st.nSumSq += stCh.nSumSq;                                        // 20261029 ZJH 合进总平方和
                }
                const double dN = static_cast<double>(nPixels) * static_cast<double>(nChannels);   // 20261029 ZJH 样本数 = 像素数 × 通道数
                const double dMean = static_cast<double>(st.nSum) / dN;              // 20261031 ZJH 样本均值
                // 总体方差 = E[x²] − (E[x])²。像素数以百万计，总体/样本之差可忽略，取总体式少一次除法；
                // 浮点误差在这个量级下也远小于灰度量化本身（1 个灰度）
                const double dVar = static_cast<double>(st.nSumSq) / dN - dMean * dMean;
                table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});  // 20261031 ZJH 写回均值
                // 20261031 ZJH 写回标准差（浮点误差算出负方差时按 0）
                table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dVar > 0.0 ? std::sqrt(dVar) : 0.0});
            }
        }
        // 20260913 ZJH 本节点没有判定项：它不产出测量读数，只产出一张图。ok 恒真表示「这一段跑通了」，
        // 判定留给下游真正量东西的算子——与图像源同一套语义
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
        return abi::ToolStatus::Ok;  // 20261031 ZJH 跑成了
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛了异常
        // 20260913 ZJH 帧平均的累加器状态不明就作废（异常可能发生在累加与取回之间），下一轮重新攒
        resetAccumulator();
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按失败返回
    }
}

}   // namespace quartz::tools
