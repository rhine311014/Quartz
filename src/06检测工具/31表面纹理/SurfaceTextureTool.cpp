#include "SurfaceTextureTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260916 ZJH field/rectOverlay/centerOutsideImage/roiRegion/placeShapeRoi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
using PlacedRoi = PlacedShape;
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }

// 20260916 ZJH 把一张 real 图压回 byte。两条路：
//   bStretch=true  ——按本帧极值拉满 0–255（对比最强，但阈值随帧漂）；
//   bStretch=false ——带通类输出是零均值、有正有负，以 128 为零点平移；低通/顶帽类本来就是灰度量纲，原样截断。
// 用 min_max_gray 取极值而不是 scale_image_max：后者对 real 图的行为是「拉到 real 的满量程」，不是 0–255
HalconCpp::HImage toByte(const HalconCpp::HImage& hoReal, bool bStretch, bool bZeroMean) {
    if (bStretch) {
        HalconCpp::HTuple htMin, htMax, htRange;
        hoReal.GetDomain().MinMaxGray(hoReal, 0.0, &htMin, &htMax, &htRange);
        const double dMin = htMin[0].D(), dRange = htRange[0].D();
        if (dRange < 1e-9) return hoReal.ScaleImage(0.0, 0.0).ConvertImageType(HalconCpp::HString("byte"));   // 全平：出全零，别除零
        return hoReal.ScaleImage(255.0 / dRange, -dMin * 255.0 / dRange).ConvertImageType(HalconCpp::HString("byte"));
    }
    return hoReal.ScaleImage(1.0, bZeroMean ? 128.0 : 0.0).ConvertImageType(HalconCpp::HString("byte"));
}

// 20260916 ZJH 频域滤波三档共用一条流水线：rft 正变换 → 与滤波器相乘 → 反变换成 real。
// **宽度为奇数时先裁掉最右一列**：rft_generic 是实数快速变换，对奇数宽度的处理与滤波器生成的
// Width 对不上会抛异常；宁可少一列，也不要在这里换算子（fft_generic 要复数图，慢一倍）。
// 裁掉的那一列在输出里用最近一列补回去，图幅保持不变，下游 ROI 不用重摆
// 20260928 ZJH HALCON 优化段 5：滤波器生成从 fftFilter 里拆出来，好让节点按键缓存（SurfaceTextureTool::fftFilterFor）。
// nW / nH 是**偶数化之后**的图幅（与 rft_generic 的 Width 一致），生成逻辑逐字未改
HalconCpp::HImage makeFftFilter(const SurfaceTextureParams& p, Hlong nW, Hlong nH) {
    HalconCpp::HImage hoFilter;   // rft 布局的频域滤波器（real 图，(nW/2+1)×nH）
    const QString strMode = p.mode();
    if (strMode == QLatin1String("fftLowpass")) {
        hoFilter.GenGaussFilter(p.fftSigma(), p.fftSigma(), 0.0, HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
    } else if (strMode == QLatin1String("fftDoG")) {
        // 书 16.5：宽高斯减窄高斯 = 带通。宽的留低频（渐变照明），窄的留高频（噪点），相减剩中间
        HalconCpp::HImage hoWide, hoNarrow;
        hoWide.GenGaussFilter(p.fftSigmaHigh(), p.fftSigmaHigh(), 0.0, HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
        hoNarrow.GenGaussFilter(p.fftSigma(), p.fftSigma(), 0.0, HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
        hoFilter = hoWide.SubImage(hoNarrow, 1.0, 0.0);
    } else {
        hoFilter.GenSinBandpass(p.sinFrequency(), HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
    }
    return hoFilter;   // 由调用方缓存
}

// 20260928 ZJH 频域图幅偶数化：rft_generic 对奇数宽度与滤波器 Width 对不上（见下面 fftFilter 的注释），统一裁到偶数。
// 单独成函数：run() 取缓存滤波器时要先知道偶数化后的宽，与 fftFilter 里用的必须是同一个值
Hlong fftEvenWidth(Hlong nW0) { return (nW0 % 2) != 0 ? nW0 - 1 : nW0; }

HalconCpp::HImage fftFilter(const HalconCpp::HImage& img, const HalconCpp::HImage& hoFilter) {
    const Hlong nW0 = img.Width(), nH = img.Height();
    const bool bOdd = (nW0 % 2) != 0;
    const Hlong nW = fftEvenWidth(nW0);
    const HalconCpp::HImage hoIn = bOdd ? img.CropRectangle1(0, 0, nH - 1, nW - 1) : img;
    const HalconCpp::HImage hoFft = hoIn.RftGeneric(HalconCpp::HString("to_freq"), HalconCpp::HString("none"),
                                                    HalconCpp::HString("complex"), nW);
    // 20260928 ZJH HALCON 优化段 5：滤波器由调用方给（节点缓存），不再每帧生成
    const HalconCpp::HImage hoConv = hoFft.ConvolFft(hoFilter);
    HalconCpp::HImage hoOut = hoConv.RftGeneric(HalconCpp::HString("from_freq"), HalconCpp::HString("n"),
                                                HalconCpp::HString("real"), nW);
    if (bOdd) {
        // 补回最右一列：把最后一列复制一份接在右边，图幅回到原宽
        const HalconCpp::HImage hoLast = hoOut.CropRectangle1(0, nW - 1, nH - 1, nW - 1);
        HalconCpp::HTuple htOffR; htOffR.Append(static_cast<Hlong>(0)); htOffR.Append(static_cast<Hlong>(0));
        HalconCpp::HTuple htOffC; htOffC.Append(static_cast<Hlong>(0)); htOffC.Append(nW);
        HalconCpp::HTuple htWhole; htWhole.Append(static_cast<Hlong>(-1)); htWhole.Append(static_cast<Hlong>(-1));
        hoOut = hoOut.ConcatObj(hoLast).TileImagesOffset(htOffR, htOffC, htWhole, htWhole, htWhole, htWhole, nW0, nH);
    }
    return hoOut;
}
}   // namespace

QVector<abi::FieldDesc> SurfaceTextureTool::outputFields() const {
    return {field("image", "增强图", QMetaType::UnknownType),
            field("energy", "能量", QMetaType::Double), field("correlation", "相关性", QMetaType::Double),
            field("homogeneity", "均匀性", QMetaType::Double), field("contrast", "对比度", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20260928 ZJH HALCON 优化段 5：取当前键的滤波器，键变了才重建。先生成、成功后才改键与缓存——生成抛异常时缓存保持原状，
// 下一帧同样的键会再试一次，不会拿一张与键对不上的旧滤波器去算。每个算子实例只被一条线程使用（工位线程或本地执行器），无需加锁
const HalconCpp::HImage& SurfaceTextureTool::fftFilterFor(Hlong nW, Hlong nH) {
    const FftFilterKey key{m_params.mode(), m_params.fftSigma(), m_params.fftSigmaHigh(), m_params.sinFrequency(), nW, nH};
    if (!m_bFftFilterValid || !(key == m_fftKey)) {
        HalconCpp::HImage hoNew = makeFftFilter(m_params, nW, nH);   // 可能抛 HException，由 run() 的 catch 兜住
        m_hoFftFilter = hoNew;
        m_fftKey = key;
        m_bFftFilterValid = true;
    }
    return m_hoFftFilter;   // 引用在下一次 fftFilterFor 之前一直有效（本帧内只取一次）
}

abi::ToolStatus SurfaceTextureTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 在场性：先把全部输出写成「没量到」
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"energy", "correlation", "homogeneity", "contrast"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("SurfaceTextureTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const QString strMode = m_params.mode();
        const bool bStretch = m_params.postScale();

        // ================= ① 增强 =================
        HalconCpp::HImage hoOut = img;
        if (strMode == QLatin1String("fftLowpass") || strMode == QLatin1String("fftDoG") || strMode == QLatin1String("fftSin")) {
            const bool bZeroMean = strMode != QLatin1String("fftLowpass");   // 带通类是零均值
            // 20260928 ZJH HALCON 优化段 5：滤波器取缓存（键 = 档位 + 频域参数 + 偶数化图幅），键变才重建
            const HalconCpp::HImage& hoFilter = fftFilterFor(fftEvenWidth(img.Width()), img.Height());
            hoOut = toByte(fftFilter(img, hoFilter), bStretch, bZeroMean);
        } else if (strMode == QLatin1String("laws")) {
            // texture_laws 对 byte 输入出 byte（Shift 已把响应压进量程），拉满量程是可选的再加强
            hoOut = img.TextureLaws(HalconCpp::HString(m_params.lawsFilter().toUtf8().constData()),
                                    static_cast<Hlong>(m_params.lawsShift()), static_cast<Hlong>(m_params.lawsSize()));
            if (bStretch) hoOut = hoOut.ScaleImageMax();
        } else if (strMode == QLatin1String("tophat") || strMode == QLatin1String("bothat")) {
            // 20260916 ZJH 灰度顶帽/底帽的结构元是一张**图**（gen_disc_se），不是区域——与二值 top_hat 不同。
            // Smax=0 是平顶圆盘；参数层已保证直径为奇数，圆盘才有正中心
            HalconCpp::HImage hoSe;
            const Hlong nD = static_cast<Hlong>(m_params.seSize());
            // 20260929 ZJH 16 位图：gray_tophat / gray_bothat 要求结构元与图同一像素类型（文档原话：The image type of the structuring element
            // must match the image type of the input image），且只收 byte / uint2 / real——结构元原来写死 byte，16 位图进来当场 #9001
            //（16 位守护扫描扫出来的）。byte / uint2 / real 按图的类型造结构元；其余（int2 等）先转 real 再做
            HalconCpp::HImage imgMorph = img;
            QString strSeType = QString::fromUtf8(img.GetImageType()[0].S().Text());
            if (strSeType != QLatin1String("byte") && strSeType != QLatin1String("uint2") && strSeType != QLatin1String("real")) {
                imgMorph = img.ConvertImageType("real");
                strSeType = QStringLiteral("real");
            }
            hoSe.GenDiscSe(HalconCpp::HString(strSeType.toUtf8().constData()), nD, nD, 0.0);
            hoOut = (strMode == QLatin1String("tophat")) ? imgMorph.GrayTophat(hoSe) : imgMorph.GrayBothat(hoSe);
            if (bStretch) hoOut = hoOut.ScaleImageMax();
        }
        table.setImage(ctx.strNode, QStringLiteral("image"), hoOut);

        // ================= ② 纹理特征（在增强后的图上、ROI 内） =================
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        double dEnergy = dNaN, dCorr = dNaN, dHomo = dNaN, dContrast = dNaN;
        if (!bOutside) {
            HalconCpp::HRegion hoFull;
            hoFull.GenRectangle1(0.0, 0.0, dHeight - 1.0, dWidth - 1.0);
            const HalconCpp::HRegion reg = roiRegion(p).Intersection(hoFull);
            HalconCpp::HTuple htR, htC;
            const HalconCpp::HTuple htArea = reg.AreaCenter(&htR, &htC);
            if (htArea.Length() > 0 && htArea[0].D() > 0.0) {
                // cooc_feature_image 的 Direction 既可是 0/45/90/135 也可是 'mean'（HRegion.h:1572 的 HTuple 重载）
                const QString strDir = m_params.coocDirection();
                const HalconCpp::HTuple htDir = (strDir == QLatin1String("mean"))
                                                    ? HalconCpp::HTuple("mean")
                                                    : HalconCpp::HTuple(static_cast<Hlong>(strDir.toInt()));
                HalconCpp::HTuple htCorr, htHomo, htContrast;
                // 20260929 ZJH 16 位图：cooc_feature_image 只收 byte（文档）——关增强、或顶帽 / Laws 关了「输出拉满量程」时 hoOut 还是
                // 原图的位深，原来在这里抛 #9001（16 位守护扫描扫出来的）。非 byte 按「最小..最大拉到 0..255」的 8 位副本算纹理特征
                //（与浓淡检测的熵同一个映射）；写进结果表的输出图 image 仍保留原位深
                const HalconCpp::HImage hoCooc = QString::fromUtf8(hoOut.GetImageType()[0].S().Text()) == QLatin1String("byte")
                                                     ? hoOut
                                                     : hoOut.ScaleImageMax().ConvertImageType("byte");
                const HalconCpp::HTuple htEnergy = reg.CoocFeatureImage(hoCooc, static_cast<Hlong>(m_params.coocLdGray()), htDir,
                                                                        &htCorr, &htHomo, &htContrast);
                if (htEnergy.Length() > 0) {
                    dEnergy = htEnergy[0].D(); dCorr = htCorr[0].D(); dHomo = htHomo[0].D(); dContrast = htContrast[0].D();
                }
            }
        }
        const bool bEnergyOk = abi::CheckItem::inRange(dEnergy, m_params.energyMin(), 1e9);
        const bool bCorrOk = abi::CheckItem::inRange(dCorr, m_params.correlationMin(), 1e9);
        const bool bHomoOk = abi::CheckItem::inRange(dHomo, m_params.homogeneityMin(), 1e9);
        const bool bContrastOk = abi::CheckItem::inRange(dContrast, -1e9, m_params.contrastMax());
        const bool bOk = bEnergyOk && bCorrOk && bHomoOk && bContrastOk;
        table.setScalar(ctx.strNode, QStringLiteral("energy"), {dEnergy});
        table.setScalar(ctx.strNode, QStringLiteral("correlation"), {dCorr});
        table.setScalar(ctx.strNode, QStringLiteral("homogeneity"), {dHomo});
        table.setScalar(ctx.strNode, QStringLiteral("contrast"), {dContrast});
        auto item = [&](const QString& strName, const QString& strKey, double dVal, double dMin, double dMax, bool bItemOk) {
            abi::CheckItem it;
            it.strName = strName; it.strSource = abi::ResultTable::keyOf(ctx.strNode, strKey);
            it.dValue = dVal; it.dMin = dMin; it.dMax = dMax; it.bOk = bItemOk;
            return it;
        };
        // 恒定四行，顺序稳定
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({
            item(QStringLiteral("能量"), QStringLiteral("energy"), dEnergy, m_params.energyMin(), 1e9, bEnergyOk),
            item(QStringLiteral("相关性"), QStringLiteral("correlation"), dCorr, m_params.correlationMin(), 1e9, bCorrOk),
            item(QStringLiteral("均匀性"), QStringLiteral("homogeneity"), dHomo, m_params.homogeneityMin(), 1e9, bHomoOk),
            item(QStringLiteral("对比度"), QStringLiteral("contrast"), dContrast, -1e9, m_params.contrastMax(), bContrastOk)}));
        const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        if (p.bCircle) {
            abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = color;
            c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c);
        } else {
            abi::OverlayItem r = rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2); r.color = color; ov.push_back(r);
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
