#include "ImageQualityTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
using PlacedRoi = PlacedShape;
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }

// 20260913 ZJH 清晰度：梯度能量（Tenengrad）= ROI 内 |∇I|² 的均值，**再除以灰度均值的平方**。
//
// 归一化这一步是本节点最要紧的一处设计。原始 Tenengrad 随对比度**平方**缩放：
// 同一个场景把曝光调暗一半，读数就掉到四分之一，而焦距一点没动。不归一的话阈值会跟着
// 曝光漂，现场根本没法设一个稳定的下限。除以均值平方之后，读数对「整体乘一个增益」严格不变
// （用例 ② 就是照这一条：亮度减半、清晰度读数必须不变）。
//
// 实现上有两处要注意：
// ① **Sobel 必须在整幅（或外扩过的裁切）上算，不能先 reduce_domain**。在 ROI 上缩域再求导，
//    域的边界本身会被当成一条强边，ROI 越小这条假边占比越大，小 ROI 会莫名其妙地「很清晰」。
// ② **先转 real 再求导**。byte 图上 sobel_amp 的输出还是 byte，强边会被 255 截断——
//    那等于在测清晰度的时候自己制造了一次削顶，恰好把最该被量到的强边抹平。
double sharpnessTenengrad(const HalconCpp::HImage& img, const HalconCpp::HRegion& reg, double dMeanGray) {
    if (!(dMeanGray > 1e-9)) return std::numeric_limits<double>::quiet_NaN();
    Hlong nR1 = 0, nC1 = 0, nR2 = 0, nC2 = 0;
    reg.SmallestRectangle1(&nR1, &nC1, &nR2, &nC2);
    // 外扩 2 px 给 3×3 算子留出核半径，再与图幅夹紧。裁切是为了 20 MP 大图不要整幅转 real
    const Hlong nW = img.Width(), nH = img.Height();
    const Hlong nEr1 = std::max<Hlong>(0, nR1 - 2), nEc1 = std::max<Hlong>(0, nC1 - 2);
    const Hlong nEr2 = std::min<Hlong>(nH - 1, nR2 + 2), nEc2 = std::min<Hlong>(nW - 1, nC2 + 2);
    if (nEr2 < nEr1 || nEc2 < nEc1) return std::numeric_limits<double>::quiet_NaN();
    const HalconCpp::HImage hoCrop = img.CropRectangle1(nEr1, nEc1, nEr2, nEc2);
    const HalconCpp::HImage hoAmp = hoCrop.ConvertImageType(HalconCpp::HString("real"))
                                          .SobelAmp(HalconCpp::HString("sum_sqrt"), 3);
    const HalconCpp::HRegion hoLocal = reg.MoveRegion(-nEr1, -nEc1);
    HalconCpp::HTuple htDev;
    const HalconCpp::HTuple htMean = hoLocal.Intensity(hoAmp, &htDev);
    if (htMean.Length() == 0) return std::numeric_limits<double>::quiet_NaN();
    // E[x²] = E[x]² + Var(x)：intensity 只给均值与标准差，平方的均值这样还原，不必再过一遍图
    const double dM = htMean[0].D(), dS = htDev[0].D();
    return 1000.0 * (dM * dM + dS * dS) / (dMeanGray * dMeanGray);
}
}   // namespace

QVector<abi::FieldDesc> ImageQualityTool::outputFields() const {
    return {field("clipHigh", "削顶占比", QMetaType::Double, "%"), field("clipLow", "压黑占比", QMetaType::Double, "%"),
            field("sharpness", "清晰度", QMetaType::Double), field("contrast", "对比度", QMetaType::Double),
            field("mean", "亮度均值", QMetaType::Double), field("deviation", "灰度标准差", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ImageQualityTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260913 ZJH 在场性：分支能改写之前先把全部输出写成「没量到」，绝不留上一帧的读数
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"clipHigh", "clipLow", "sharpness", "contrast", "mean", "deviation"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("ImageQualityTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        // 20261029 ZJH 全仓审核 A5 第 7 条：只收 8 位图。削顶 / 压黑电平按 0–255 定（highLevel 上限钉在 255），16 位图照样
        // threshold(highLevel, 255) 时，12 位相机满幅 4095 的削顶像素一个都数不进来——过曝图判成零削顶合格，闸门静默放行。
        // 不按 uint2 满量程 65535 换算：帧不带有效位深（FrameBuilder 把 Mono10 / 12 / 16 都装进低位对齐的 uint2），
        // 按 65535 换算对最常见的 Mono10/12 照样数不到削顶。所以明确拒绝（同 51颜色识别），报文说清去预处理第⑥段按相机量程转 8 位
        const QString strType = QString::fromUtf8(img.GetImageType()[0].S().Text());   // 20261029 ZJH 像素类型（多通道取第 1 个，各通道同型）
        if (strType != QLatin1String("byte")) {
            // 20261029 ZJH 非 8 位：配置问题（上游没转位深），开头已把读数写成 NaN、不通过
            ctx.strError = QCoreApplication::translate("ImageQualityTool", "成像质量只收 8 位图（这张是 %1）：削顶 / 压黑电平按 0–255 定，"
                                                       "16 位图里装的是 10 / 12 / 16 位不可知、判不出过曝——上游先用预处理第⑥段"
                                                       "「按灰度区间缩放到 8 位」按相机量程（例如 12 位填 0–4095）转 8 位").arg(strType);
            return abi::ToolStatus::ConfigError;   // 20261029 ZJH 拒绝，不出读数
        }
        // 20261029 ZJH 审核 P3b2：多通道（彩图）的口径。原来 intensity / min_max_gray / threshold / sobel 之后的 intensity 全只看第 1 通道
        //（实测：蓝通道满屏 255 的彩图读出削顶 0%、亮度 = 红通道，过曝判合格）。不拒收（现场彩色相机直连本节点时升级后不至于整站停判），改成：
        // ① 削顶按「像素任一通道 ≥ highLevel」、压黑按「像素所有通道 ≤ lowLevel」——任一 ≥ 高 ⇔ 各通道最大 ≥ 高，全部 ≤ 低 ⇔ 各通道最大 ≤ 低，
        //    所以两条都在「各通道逐像素取最大」合成的一张上阈值（压黑若取最小会变成「任一通道 ≤ 低」，与口径不符）；
        // ② 亮度 / 标准差 / 对比度 / 清晰度按 Rgb1ToGray 的亮度灰度图算（照二值化的做法），不把各通道样本合起来（颜色差会被当成反差）。
        // 单通道图两张都是原图本身，读数逐位不变
        HalconCpp::HImage imgGray = img;   // 20261029 ZJH 亮度 / 标准差 / 对比度 / 清晰度用的图
        HalconCpp::HImage imgClip = img;   // 20261029 ZJH 削顶 / 压黑用的图（多通道时是各通道逐像素最大）
        const Hlong nChannels = img.CountChannels().L();   // 20261029 ZJH 通道数
        if (nChannels > 1) {
            imgGray = img.Rgb1ToGray();          // 20261029 ZJH 亮度灰度（同二值化、图像源「转灰度」的口径）
            imgClip = img.AccessChannel(1);      // 20261029 ZJH 从第 1 通道起
            // 20261029 ZJH 第 2 通道起逐个取逐像素最大（HALCON 通道号 1 起）
            for (Hlong k = 2; k <= nChannels; ++k) {
                imgClip = imgClip.MaxImage(img.AccessChannel(k));   // 20261029 ZJH 并进这一通道
            }
        }
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 出图预检在生成区域之前：ROI 完全在图外时不必再算，直接判业务 NG
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        double dClipHigh = dNaN, dClipLow = dNaN, dSharp = dNaN, dContrast = dNaN, dMean = dNaN, dDev = dNaN;
        if (!bOutside) {
            // 与图幅求交：ROI 伸出图外时分母要用**真正被量到的那块**面积，否则占比会算小
            HalconCpp::HRegion hoFull;
            hoFull.GenRectangle1(0.0, 0.0, dHeight - 1.0, dWidth - 1.0);
            const HalconCpp::HRegion reg = roiRegion(p).Intersection(hoFull);
            HalconCpp::HTuple htRow, htCol;
            const HalconCpp::HTuple htArea = reg.AreaCenter(&htRow, &htCol);
            const double dRoiArea = htArea.Length() > 0 ? htArea[0].D() : 0.0;
            if (dRoiArea > 0.0) {
                HalconCpp::HTuple htDev;
                const HalconCpp::HTuple htMean = reg.Intensity(imgGray, &htDev);   // 20261029 ZJH 审核 P3b2：亮度灰度图（单通道即原图）
                if (htMean.Length() > 0) { dMean = htMean[0].D(); dDev = htDev[0].D(); }
                // 削顶与压黑：**两条各出各的**，不合成一个「曝光分」——
                // 一个分数说不清该把光调大还是调小，而这两条的处理方向正好相反
                // 20260928 ZJH HALCON 优化段 6（「ROI 裁剪」同一思路）：此前是整幅阈值两次再与 ROI 求交，现在先 reduce_domain 到 ROI 再阈值。
                // 两者结果逐像素相同：reduce_domain 的新 domain = 原 domain ∩ ROI，threshold 只在 domain 内取点。
                // 20 MP、1/16 区域：0.97 ms → 0.13 ms（会话基准 B4，面积逐位相同）
                const HalconCpp::HImage imgRoi = imgClip.ReduceDomain(reg);   // 20261029 ZJH 审核 P3b2：各通道逐像素最大（单通道即原图）
                const HalconCpp::HRegion hoHi = imgRoi.Threshold(static_cast<double>(m_params.highLevel()), 255.0);
                const HalconCpp::HRegion hoLo = imgRoi.Threshold(0.0, static_cast<double>(m_params.lowLevel()));
                HalconCpp::HTuple htR, htC;
                const HalconCpp::HTuple htAreaHi = hoHi.AreaCenter(&htR, &htC);
                const HalconCpp::HTuple htAreaLo = hoLo.AreaCenter(&htR, &htC);
                dClipHigh = 100.0 * (htAreaHi.Length() > 0 ? htAreaHi[0].D() : 0.0) / dRoiArea;
                dClipLow = 100.0 * (htAreaLo.Length() > 0 ? htAreaLo[0].D() : 0.0) / dRoiArea;
                // 对比度 = (高百分位 − 低百分位) ÷ 均值。取百分位不取真极值，
                // 是为了不让几个坏点或一粒反光决定整幅的读数
                HalconCpp::HTuple htMin, htMax, htRange;
                reg.MinMaxGray(imgGray, m_params.contrastPercent(), &htMin, &htMax, &htRange);   // 20261029 ZJH 审核 P3b2：亮度灰度图
                if (htRange.Length() > 0 && dMean > 1e-9) dContrast = htRange[0].D() / dMean;
                // 清晰度：两档都已对亮度归一（见 sharpnessTenengrad 的注释）。
                // **换档必须重新示教下限**：两种算法的量纲本来就不同，数值不可比
                if (m_params.sharpMetric() == QLatin1String("variance"))
                    dSharp = (dMean > 1e-9) ? 1000.0 * (dDev * dDev) / (dMean * dMean) : dNaN;
                else
                    dSharp = sharpnessTenengrad(imgGray, reg, dMean);   // 20261029 ZJH 审核 P3b2：亮度灰度图
            }
        }
        // 四条判定各管一种成因。**恒定四行**（不判时上限显示「不限」）：检查项的行数与顺序
        // 在配方之间要稳定，否则现场看板与外发报文会错行
        const bool bClipHiOk = abi::CheckItem::inRange(dClipHigh, -1e9, m_params.clipHighMax());
        const bool bClipLoOk = abi::CheckItem::inRange(dClipLow, -1e9, m_params.clipLowMax());
        const bool bSharpOk = abi::CheckItem::inRange(dSharp, m_params.sharpnessMin(), 1e9);
        const bool bContrastOk = abi::CheckItem::inRange(dContrast, m_params.contrastMin(), 1e9);
        const bool bOk = bClipHiOk && bClipLoOk && bSharpOk && bContrastOk;

        table.setScalar(ctx.strNode, QStringLiteral("clipHigh"), {dClipHigh});
        table.setScalar(ctx.strNode, QStringLiteral("clipLow"), {dClipLow});
        table.setScalar(ctx.strNode, QStringLiteral("sharpness"), {dSharp});
        table.setScalar(ctx.strNode, QStringLiteral("contrast"), {dContrast});
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {dDev});

        auto item = [&](const QString& strName, const QString& strKey, double dVal, double dMin, double dMax, bool bItemOk) {
            abi::CheckItem it;
            it.strName = strName;
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, strKey);
            it.dValue = dVal; it.dMin = dMin; it.dMax = dMax; it.bOk = bItemOk;
            return it;
        };
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({
            item(QStringLiteral("削顶占比"), QStringLiteral("clipHigh"), dClipHigh, -1e9, m_params.clipHighMax(), bClipHiOk),
            item(QStringLiteral("压黑占比"), QStringLiteral("clipLow"), dClipLow, -1e9, m_params.clipLowMax(), bClipLoOk),
            item(QStringLiteral("清晰度"), QStringLiteral("sharpness"), dSharp, m_params.sharpnessMin(), 1e9, bSharpOk),
            item(QStringLiteral("对比度"), QStringLiteral("contrast"), dContrast, m_params.contrastMin(), 1e9, bContrastOk)}));

        const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        if (p.bCircle) {
            abi::OverlayItem c;
            c.kind = abi::OverlayKind::Circle; c.color = color;
            c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius;
            ov.push_back(c);
        } else {
            abi::OverlayItem r = rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2);
            r.color = color;
            ov.push_back(r);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
