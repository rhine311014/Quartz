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
using PlacedRoi = PlacedShape;  // 20261031 ZJH 本文件沿用的旧名
// 20261031 ZJH 区域过基准系，转给公共的三形状实现
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }

// 20260916 ZJH 把一张 real 图压回 byte。两条路：
//   bStretch=true  ——按本帧极值拉满 0–255（对比最强，但阈值随帧漂）；
//   bStretch=false ——带通类输出是零均值、有正有负，以 128 为零点平移；低通/顶帽类本来就是灰度量纲，原样截断。
// 用 min_max_gray 取极值而不是 scale_image_max：后者对 real 图的行为是「拉到 real 的满量程」，不是 0–255
HalconCpp::HImage toByte(const HalconCpp::HImage& hoReal, bool bStretch, bool bZeroMean) {
    if (bStretch) {  // 20261031 ZJH 按本帧极值拉满
        HalconCpp::HTuple htMin, htMax, htRange;  // 20261031 ZJH 最小、最大灰度与极差
        hoReal.GetDomain().MinMaxGray(hoReal, 0.0, &htMin, &htMax, &htRange);  // 20261031 ZJH 在图的定义域内取极值
        const double dMin = htMin[0].D(), dRange = htRange[0].D();             // 20261031 ZJH 最小值与极差
        if (dRange < 1e-9) return hoReal.ScaleImage(0.0, 0.0).ConvertImageType(HalconCpp::HString("byte"));   // 全平：出全零，别除零
        // 20261031 ZJH 线性映射到 0 到 255 再转 byte
        return hoReal.ScaleImage(255.0 / dRange, -dMin * 255.0 / dRange).ConvertImageType(HalconCpp::HString("byte"));
    }
    // 20261031 ZJH 不拉满：零均值的以 128 为零点平移，其余原样截断转 byte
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
    const QString strMode = p.mode();  // 20261031 ZJH 增强档位
    if (strMode == QLatin1String("fftLowpass")) {  // 20261031 ZJH 频域高斯低通
        // 20261031 ZJH 生成 rft 布局的高斯低通滤波器
        hoFilter.GenGaussFilter(p.fftSigma(), p.fftSigma(), 0.0, HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
    } else if (strMode == QLatin1String("fftDoG")) {  // 20261031 ZJH 高斯差分带通
        // 书 16.5：宽高斯减窄高斯 = 带通。宽的留低频（渐变照明），窄的留高频（噪点），相减剩中间
        HalconCpp::HImage hoWide, hoNarrow;
        // 20261031 ZJH 宽高斯
        hoWide.GenGaussFilter(p.fftSigmaHigh(), p.fftSigmaHigh(), 0.0, HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
        // 20261031 ZJH 窄高斯
        hoNarrow.GenGaussFilter(p.fftSigma(), p.fftSigma(), 0.0, HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
        hoFilter = hoWide.SubImage(hoNarrow, 1.0, 0.0);  // 20261031 ZJH 宽减窄 = 带通
    } else {           // 20261031 ZJH 其余就是正弦带通
        // 20261031 ZJH 生成 rft 布局的正弦带通滤波器
        hoFilter.GenSinBandpass(p.sinFrequency(), HalconCpp::HString("none"), HalconCpp::HString("rft"), nW, nH);
    }
    return hoFilter;   // 由调用方缓存
}

// 20260928 ZJH 频域图幅偶数化：rft_generic 对奇数宽度与滤波器 Width 对不上（见下面 fftFilter 的注释），统一裁到偶数。
// 单独成函数：run() 取缓存滤波器时要先知道偶数化后的宽，与 fftFilter 里用的必须是同一个值
Hlong fftEvenWidth(Hlong nW0) { return (nW0 % 2) != 0 ? nW0 - 1 : nW0; }

// 20261031 ZJH 频域滤波：偶数化宽度、正变换、乘滤波器、反变换，奇数宽度时补回最右一列
HalconCpp::HImage fftFilter(const HalconCpp::HImage& img, const HalconCpp::HImage& hoFilter) {
    const Hlong nW0 = img.Width(), nH = img.Height();  // 20261031 ZJH 原图幅
    const bool bOdd = (nW0 % 2) != 0;                  // 20261031 ZJH 宽度是否为奇数
    const Hlong nW = fftEvenWidth(nW0);                // 20261031 ZJH 偶数化后的宽
    const HalconCpp::HImage hoIn = bOdd ? img.CropRectangle1(0, 0, nH - 1, nW - 1) : img;  // 20261031 ZJH 奇数宽时裁掉最右一列
    // 20261031 ZJH 实数快速变换到频域
    const HalconCpp::HImage hoFft = hoIn.RftGeneric(HalconCpp::HString("to_freq"), HalconCpp::HString("none"),
                                                    HalconCpp::HString("complex"), nW);
    // 20260928 ZJH HALCON 优化段 5：滤波器由调用方给（节点缓存），不再每帧生成
    const HalconCpp::HImage hoConv = hoFft.ConvolFft(hoFilter);  // 20261031 ZJH 频域里与滤波器相乘
    // 20261031 ZJH 反变换回空域，得到 real 图
    HalconCpp::HImage hoOut = hoConv.RftGeneric(HalconCpp::HString("from_freq"), HalconCpp::HString("n"),
                                                HalconCpp::HString("real"), nW);
    if (bOdd) {  // 20261031 ZJH 原宽是奇数：补回裁掉的那一列
        // 补回最右一列：把最后一列复制一份接在右边，图幅回到原宽
        const HalconCpp::HImage hoLast = hoOut.CropRectangle1(0, nW - 1, nH - 1, nW - 1);
        // 20261031 ZJH 两张图的行偏移都是 0
        HalconCpp::HTuple htOffR; htOffR.Append(static_cast<Hlong>(0)); htOffR.Append(static_cast<Hlong>(0));
        HalconCpp::HTuple htOffC; htOffC.Append(static_cast<Hlong>(0)); htOffC.Append(nW);  // 20261031 ZJH 列偏移：原图在 0，补的一列放在第 nW 列
        // 20261031 ZJH 裁切参数全给 -1，即不裁
        HalconCpp::HTuple htWhole; htWhole.Append(static_cast<Hlong>(-1)); htWhole.Append(static_cast<Hlong>(-1));
        // 20261031 ZJH 两张拼回原宽
        hoOut = hoOut.ConcatObj(hoLast).TileImagesOffset(htOffR, htOffC, htWhole, htWhole, htWhole, htWhole, nW0, nH);
    }
    return hoOut;  // 20261031 ZJH 返回滤波后的 real 图（图幅与输入相同）
}
}   // namespace

// 20261031 ZJH 输出字段声明：增强图、四个纹理特征，加上通过、检查项、叠加三个保留字段
QVector<abi::FieldDesc> SurfaceTextureTool::outputFields() const {
    // 20261031 ZJH 增强图，图像字段的类型记为未知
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
    // 20261031 ZJH 当前参数与图幅组成的键
    const FftFilterKey key{m_params.mode(), m_params.fftSigma(), m_params.fftSigmaHigh(), m_params.sinFrequency(), nW, nH};
    if (!m_bFftFilterValid || !(key == m_fftKey)) {                  // 20261031 ZJH 首帧或键变了：重建
        HalconCpp::HImage hoNew = makeFftFilter(m_params, nW, nH);   // 可能抛 HException，由 run() 的 catch 兜住
        m_hoFftFilter = hoNew;  // 20261031 ZJH 换上新滤波器
        m_fftKey = key;         // 20261031 ZJH 记下新键
        m_bFftFilterValid = true;  // 20261031 ZJH 缓存有效
    }
    return m_hoFftFilter;   // 引用在下一次 fftFilterFor 之前一直有效（本帧内只取一次）
}

// 20261031 ZJH 每帧执行：先按档位出增强图，再在区域内算共生矩阵四特征并各判一条
abi::ToolStatus SurfaceTextureTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();                   // 20261031 ZJH 本帧结果表
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「量不出来」的占位值
    // 在场性：先把全部输出写成「没量到」
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项先清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加先清空
    for (const char* szKey : {"energy", "correlation", "homogeneity", "contrast"})  // 20261031 ZJH 四个特征先写 NaN
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 上游图不在表里：接线错误
        // 20261031 ZJH 报出缺的是哪张图
        ctx.strError = QCoreApplication::translate("SurfaceTextureTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入缺失按 BadInput 报
    }
    try {  // 20261031 ZJH HALCON 异常统一在末尾接住
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游图
        // 20261031 ZJH 图幅，出图预检与求交用
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const QString strMode = m_params.mode();  // 20261031 ZJH 增强档位
        const bool bStretch = m_params.postScale();                       // 20261031 ZJH 是否拉满量程

        // ================= ① 增强 =================
        HalconCpp::HImage hoOut = img;
        // 20261031 ZJH 三个频域档
        if (strMode == QLatin1String("fftLowpass") || strMode == QLatin1String("fftDoG") || strMode == QLatin1String("fftSin")) {
            const bool bZeroMean = strMode != QLatin1String("fftLowpass");   // 带通类是零均值
            // 20260928 ZJH HALCON 优化段 5：滤波器取缓存（键 = 档位 + 频域参数 + 偶数化图幅），键变才重建
            const HalconCpp::HImage& hoFilter = fftFilterFor(fftEvenWidth(img.Width()), img.Height());
            hoOut = toByte(fftFilter(img, hoFilter), bStretch, bZeroMean);   // 20261031 ZJH 频域滤波后压回 byte
        } else if (strMode == QLatin1String("laws")) {                       // 20261031 ZJH Laws 纹理滤波
            // texture_laws 对 byte 输入出 byte（Shift 已把响应压进量程），拉满量程是可选的再加强
            hoOut = img.TextureLaws(HalconCpp::HString(m_params.lawsFilter().toUtf8().constData()),
                                    static_cast<Hlong>(m_params.lawsShift()), static_cast<Hlong>(m_params.lawsSize()));
            if (bStretch) hoOut = hoOut.ScaleImageMax();  // 20261031 ZJH 再拉满量程（可选）
        } else if (strMode == QLatin1String("tophat") || strMode == QLatin1String("bothat")) {  // 20261031 ZJH 灰度顶帽、底帽
            // 20260916 ZJH 灰度顶帽/底帽的结构元是一张**图**（gen_disc_se），不是区域——与二值 top_hat 不同。
            // Smax=0 是平顶圆盘；参数层已保证直径为奇数，圆盘才有正中心
            HalconCpp::HImage hoSe;
            const Hlong nD = static_cast<Hlong>(m_params.seSize());  // 20261031 ZJH 结构元直径
            // 20260929 ZJH 16 位图：gray_tophat / gray_bothat 要求结构元与图同一像素类型（文档原话：The image type of the structuring element
            // must match the image type of the input image），且只收 byte / uint2 / real——结构元原来写死 byte，16 位图进来当场 #9001
            //（16 位守护扫描扫出来的）。byte / uint2 / real 按图的类型造结构元；其余（int2 等）先转 real 再做
            HalconCpp::HImage imgMorph = img;
            QString strSeType = QString::fromUtf8(img.GetImageType()[0].S().Text());  // 20261031 ZJH 输入图的像素类型
            // 20261031 ZJH 不是 byte、uint2、real 这三种
            if (strSeType != QLatin1String("byte") && strSeType != QLatin1String("uint2") && strSeType != QLatin1String("real")) {
                imgMorph = img.ConvertImageType("real");  // 20261031 ZJH 先转 real 再做形态学
                strSeType = QStringLiteral("real");       // 20261031 ZJH 结构元也用 real
            }
            hoSe.GenDiscSe(HalconCpp::HString(strSeType.toUtf8().constData()), nD, nD, 0.0);  // 20261031 ZJH 平顶圆盘结构元，类型与图一致
            // 20261031 ZJH 顶帽留比结构元小的亮细节，底帽留暗的
            hoOut = (strMode == QLatin1String("tophat")) ? imgMorph.GrayTophat(hoSe) : imgMorph.GrayBothat(hoSe);
            if (bStretch) hoOut = hoOut.ScaleImageMax();  // 20261031 ZJH 再拉满量程（可选）
        }
        table.setImage(ctx.strNode, QStringLiteral("image"), hoOut);  // 20261031 ZJH 增强图写进结果表（关档时就是原图）

        // ================= ② 纹理特征（在增强后的图上、ROI 内） =================
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);  // 20261031 ZJH 区域中心是否被推出图外
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加列表
        double dEnergy = dNaN, dCorr = dNaN, dHomo = dNaN, dContrast = dNaN;        // 20261031 ZJH 四个特征先留 NaN
        if (!bOutside) {               // 20261031 ZJH 区域中心在图内才算
            HalconCpp::HRegion hoFull;  // 20261031 ZJH 整幅矩形
            hoFull.GenRectangle1(0.0, 0.0, dHeight - 1.0, dWidth - 1.0);            // 20261031 ZJH 按图幅生成
            const HalconCpp::HRegion reg = roiRegion(p).Intersection(hoFull);       // 20261031 ZJH 区域与图幅求交
            HalconCpp::HTuple htR, htC;  // 20261031 ZJH 重心出参，用不上
            const HalconCpp::HTuple htArea = reg.AreaCenter(&htR, &htC);            // 20261031 ZJH 求交后的面积
            if (htArea.Length() > 0 && htArea[0].D() > 0.0) {                       // 20261031 ZJH 面积为正才算
                // cooc_feature_image 的 Direction 既可是 0/45/90/135 也可是 'mean'（HRegion.h:1572 的 HTuple 重载）
                const QString strDir = m_params.coocDirection();
                // 20261031 ZJH 四向平均传字符串，指定方向传角度整数
                const HalconCpp::HTuple htDir = (strDir == QLatin1String("mean"))
                                                    ? HalconCpp::HTuple("mean")
                                                    : HalconCpp::HTuple(static_cast<Hlong>(strDir.toInt()));
                HalconCpp::HTuple htCorr, htHomo, htContrast;  // 20261031 ZJH 相关性、均匀性、对比度三个出参
                // 20260929 ZJH 16 位图：cooc_feature_image 只收 byte（文档）——关增强、或顶帽 / Laws 关了「输出拉满量程」时 hoOut 还是
                // 原图的位深，原来在这里抛 #9001（16 位守护扫描扫出来的）。非 byte 按「最小..最大拉到 0..255」的 8 位副本算纹理特征
                //（与浓淡检测的熵同一个映射）；写进结果表的输出图 image 仍保留原位深
                const HalconCpp::HImage hoCooc = QString::fromUtf8(hoOut.GetImageType()[0].S().Text()) == QLatin1String("byte")
                                                     ? hoOut
                                                     : hoOut.ScaleImageMax().ConvertImageType("byte");
                // 20261031 ZJH 共生矩阵四特征，返回值是能量
                const HalconCpp::HTuple htEnergy = reg.CoocFeatureImage(hoCooc, static_cast<Hlong>(m_params.coocLdGray()), htDir,
                                                                        &htCorr, &htHomo, &htContrast);
                if (htEnergy.Length() > 0) {  // 20261031 ZJH 有结果才取
                    // 20261031 ZJH 记下四个特征
                    dEnergy = htEnergy[0].D(); dCorr = htCorr[0].D(); dHomo = htHomo[0].D(); dContrast = htContrast[0].D();
                }
            }
        }
        const bool bEnergyOk = abi::CheckItem::inRange(dEnergy, m_params.energyMin(), 1e9);  // 20261031 ZJH 能量判下限
        const bool bCorrOk = abi::CheckItem::inRange(dCorr, m_params.correlationMin(), 1e9);  // 20261031 ZJH 相关性判下限
        const bool bHomoOk = abi::CheckItem::inRange(dHomo, m_params.homogeneityMin(), 1e9);  // 20261031 ZJH 均匀性判下限
        const bool bContrastOk = abi::CheckItem::inRange(dContrast, -1e9, m_params.contrastMax());  // 20261031 ZJH 对比度判上限
        const bool bOk = bEnergyOk && bCorrOk && bHomoOk && bContrastOk;                      // 20261031 ZJH 四项都过才算通过（NaN 一律判不过）
        table.setScalar(ctx.strNode, QStringLiteral("energy"), {dEnergy});                    // 20261031 ZJH 能量
        table.setScalar(ctx.strNode, QStringLiteral("correlation"), {dCorr});                 // 20261031 ZJH 相关性
        table.setScalar(ctx.strNode, QStringLiteral("homogeneity"), {dHomo});                 // 20261031 ZJH 均匀性
        table.setScalar(ctx.strNode, QStringLiteral("contrast"), {dContrast});                // 20261031 ZJH 对比度
        // 20261031 ZJH 造一条检查项：名字、来源字段、读数与上下限
        auto item = [&](const QString& strName, const QString& strKey, double dVal, double dMin, double dMax, bool bItemOk) {
            abi::CheckItem it;  // 20261031 ZJH 一条检查项
            it.strName = strName; it.strSource = abi::ResultTable::keyOf(ctx.strNode, strKey);  // 20261031 ZJH 显示名与来源字段键
            it.dValue = dVal; it.dMin = dMin; it.dMax = dMax; it.bOk = bItemOk;                 // 20261031 ZJH 读数、上下限与结论
            return it;          // 20261031 ZJH 交回这条检查项
        };
        // 恒定四行，顺序稳定
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({
            // 20261031 ZJH 依次是能量、相关性、均匀性、对比度
            item(QStringLiteral("能量"), QStringLiteral("energy"), dEnergy, m_params.energyMin(), 1e9, bEnergyOk),
            item(QStringLiteral("相关性"), QStringLiteral("correlation"), dCorr, m_params.correlationMin(), 1e9, bCorrOk),
            item(QStringLiteral("均匀性"), QStringLiteral("homogeneity"), dHomo, m_params.homogeneityMin(), 1e9, bHomoOk),
            item(QStringLiteral("对比度"), QStringLiteral("contrast"), dContrast, -1e9, m_params.contrastMax(), bContrastOk)}));
        const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 区域框按整体判定着色
        if (p.bCircle) {  // 20261031 ZJH 圆形区域
            abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = color;           // 20261031 ZJH 圆形叠加、判定色
            c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c);         // 20261031 ZJH 圆心与半径（过完基准），加进叠加
        } else {          // 20261031 ZJH 矩形或旋转矩形
            // 20261031 ZJH 四角叠加、判定色，加进叠加
            abi::OverlayItem r = rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2); r.color = color; ov.push_back(r);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 最终判定
        return abi::ToolStatus::Ok;          // 20261031 ZJH 判完了（含 NG）都算正常运行
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 异常：算法故障
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 故障按 Failed 报
    }
}

}   // namespace quartz::tools
