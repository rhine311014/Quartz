#include "GoldenSample.h"

#include <QCoreApplication>   // 20261012 ZJH 原因与结论的翻译（上下文 GoldenSample）
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <cmath>

namespace quartz::vision::precision {

namespace {

constexpr const char* kJsonName = "golden.json";   // 20261012 ZJH 指标、区域、时刻、操作人
constexpr const char* kImageName = "golden.png";   // 20261012 ZJH 金样图（人看得到当时的样子）

// 20261012 ZJH JSON 里取数（缺键 / 非数给缺省）
double numberOf(const QJsonObject& o, const char* szKey, double dDefault) {
    const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 按键取值，键不存在得到空值
    return v.isDouble() ? v.toDouble() : dDefault;       // 20261031 ZJH 是数就取，否则给缺省
}

}   // 20261012 ZJH namespace

// 20261031 ZJH 指标写成 JSON 对象，键名与 golden.json 一致
QJsonObject GoldenMetrics::toJson() const {
    QJsonObject o;   // 20261012 ZJH 键 → 值
    o.insert(QStringLiteral("meanGray"), dMeanGray);  // 20261031 ZJH 灰度均值
    o.insert(QStringLiteral("gradPeak"), dGradPeak);  // 20261031 ZJH 梯度峰值
    o.insert(QStringLiteral("edgeWidthPx"), dEdgeWidthPx);  // 20261031 ZJH 边缘梯度宽度
    o.insert(QStringLiteral("contrast"), dContrast);        // 20261031 ZJH 对比度
    o.insert(QStringLiteral("clipHighPct"), dClipHighPct);  // 20261031 ZJH 削顶占比
    o.insert(QStringLiteral("clipLowPct"), dClipLowPct);    // 20261031 ZJH 压黑占比
    o.insert(QStringLiteral("width"), nWidth);              // 20261031 ZJH 图宽
    o.insert(QStringLiteral("height"), nHeight);            // 20261031 ZJH 图高
    return o;  // 20261031 ZJH 返回组好的对象
}

// 20261031 ZJH 从 JSON 对象读回指标，缺键或非数一律取 0
GoldenMetrics GoldenMetrics::fromJson(const QJsonObject& o) {
    GoldenMetrics m;   // 20261012 ZJH 缺键按 0
    m.dMeanGray = numberOf(o, "meanGray", 0.0);  // 20261031 ZJH 灰度均值
    m.dGradPeak = numberOf(o, "gradPeak", 0.0);  // 20261031 ZJH 梯度峰值
    m.dEdgeWidthPx = numberOf(o, "edgeWidthPx", 0.0);  // 20261031 ZJH 边缘梯度宽度
    m.dContrast = numberOf(o, "contrast", 0.0);        // 20261031 ZJH 对比度
    m.dClipHighPct = numberOf(o, "clipHighPct", 0.0);  // 20261031 ZJH 削顶占比
    m.dClipLowPct = numberOf(o, "clipLowPct", 0.0);    // 20261031 ZJH 压黑占比
    m.nWidth = static_cast<int>(numberOf(o, "width", 0.0));  // 20261031 ZJH 图宽，存时是整数
    m.nHeight = static_cast<int>(numberOf(o, "height", 0.0));  // 20261031 ZJH 图高，存时是整数
    return m;  // 20261031 ZJH 返回读回的指标
}

// 20261031 ZJH 在 ROI 内量金样指标：灰度均值、对比度、梯度峰值、边缘宽度、削顶压黑
bool measureGolden(const HalconCpp::HImage& hoImage, const GoldenRoi& roi, GoldenMetrics* pOut, QString* pWhy) {
    auto fnFail = [pWhy](const QString& s) {  // 20261031 ZJH 失败出口：写原因并返回假
        if (pWhy) *pWhy = s;                  // 20261031 ZJH 调用方要原因才写
        return false;   // 20261012 ZJH 量不了
    };
    if (!pOut) return fnFail(QString());      // 20261031 ZJH 没有输出位置：返回失败，原因给空串
    if (!hoImage.IsInitialized()) return fnFail(QCoreApplication::translate("GoldenSample", "没有图"));  // 20261031 ZJH 空图量不了
    try {  // 20261031 ZJH HALCON 算子出错统一在下面接住
        // 20261012 ZJH 单通道：彩图转亮度（与图像源转灰度同一个算子），别的多通道取第一通道
        HalconCpp::HImage hoGray = hoImage;
        const Hlong nChannels = hoImage.CountChannels()[0].L();   // 20261012 ZJH 通道数
        if (nChannels == 3) hoGray = hoImage.Rgb1ToGray();        // 20261031 ZJH 三通道按彩图转亮度
        else if (nChannels > 1) hoGray = hoImage.AccessChannel(1);  // 20261031 ZJH 其余多通道只取第一通道
        Hlong nW = 0, nH = 0;   // 20261012 ZJH 图幅
        hoGray.GetImageSize(&nW, &nH);  // 20261031 ZJH 取灰度图的宽高
        // 20261012 ZJH 区域：ROI 与整幅求交（全零 = 整幅）
        HalconCpp::HRegion hoFull;      // 20261031 ZJH 整幅矩形区域
        // 20261031 ZJH 整幅矩形：行列都从 0 到边长减 1
        hoFull.GenRectangle1(0.0, 0.0, static_cast<double>(nH - 1), static_cast<double>(nW - 1));
        HalconCpp::HRegion hoRegion = hoFull;  // 20261031 ZJH 缺省就量整幅
        if (!roi.isEmpty()) {                  // 20261031 ZJH 给了 ROI 才求交
            HalconCpp::HRegion hoRoi;          // 20261031 ZJH ROI 矩形
            hoRoi.GenRectangle1(roi.dRow1, roi.dCol1, roi.dRow2, roi.dCol2);  // 20261031 ZJH 按 ROI 的左上、右下生成矩形
            hoRegion = hoRoi.Intersection(hoFull);     // 20261031 ZJH 只留落在图内的部分
        }
        const double dArea = hoRegion.Area()[0].D();   // 20261012 ZJH 像素数
        if (dArea < 16.0) return fnFail(QCoreApplication::translate("GoldenSample", "量指标的区域在图外或太小"));  // 20261031 ZJH 像素太少量不准：当作量不了
        // 20261012 ZJH 灰度均值
        HalconCpp::HTuple hMean, hDev;
        HalconCpp::Intensity(hoRegion, hoGray, &hMean, &hDev);  // 20261031 ZJH 区域内灰度均值与标准差
        // 20261012 ZJH 对比度：1 分位到 99 分位
        HalconCpp::HTuple hMin, hMax, hRange;
        HalconCpp::MinMaxGray(hoRegion, hoGray, 1.0, &hMin, &hMax, &hRange);  // 20261031 ZJH 区域内去掉两头各 1% 后的最小、最大灰度
        // 20261012 ZJH 梯度峰值：σ = 1 的高斯梯度幅值（归一，DN/px），取 99.9 分位（个别噪点不算）。不取 99.5：一条边在整幅里只占
        // 零点几个百分点（200 × 200 的图里一条竖边就是 0.5%），99.5 分位会落到边的肩上，边变软时量出来几乎不降
        const HalconCpp::HImage hoGrad = hoGray.DerivateGauss(1.0, "gradient");
        HalconCpp::HTuple hGMin, hGMax, hGRange;  // 20261031 ZJH 梯度图的分位最小、最大值
        HalconCpp::MinMaxGray(hoRegion, hoGrad, 0.1, &hGMin, &hGMax, &hGRange);  // 20261031 ZJH 两头各去 0.1%，最大值即 99.9 分位
        GoldenMetrics m;   // 20261012 ZJH 交回
        m.dMeanGray = hMean.D();                  // 20261031 ZJH 灰度均值
        m.dContrast = hMax.D() - hMin.D();        // 20261031 ZJH 对比度 = 99 分位减 1 分位
        m.dGradPeak = hGMax.D();                  // 20261031 ZJH 梯度峰值
        m.dEdgeWidthPx = m.dGradPeak > 1e-9 ? 0.8 * m.dContrast / m.dGradPeak : 0.0;   // 20261012 ZJH 斜坡宽 w 时峰值 ≈ 对比度 / w，10–90% 宽 = 0.8 w
        m.nWidth = static_cast<int>(nW);          // 20261031 ZJH 记下图宽，比对时核图幅
        m.nHeight = static_cast<int>(nH);         // 20261031 ZJH 记下图高
        // 20261012 ZJH 削顶 / 压黑：只对 8 位图算（别的位深上限不定）
        const QString strType = QString::fromLatin1(hoGray.GetImageType()[0].S().Text());   // 20261012 ZJH 像素类型
        if (strType == QLatin1String("byte")) {   // 20261031 ZJH 只有 8 位图才算削顶压黑
            const HalconCpp::HImage hoReduced = hoGray.ReduceDomain(hoRegion);              // 20261031 ZJH 只在量指标的区域里找
            const HalconCpp::HRegion hoHigh = hoReduced.Threshold(250.0, 255.0);            // 20261031 ZJH 接近满幅的像素算削顶
            const HalconCpp::HRegion hoLow = hoReduced.Threshold(0.0, 5.0);                 // 20261031 ZJH 接近全黑的像素算压黑
            m.dClipHighPct = hoHigh.Area()[0].D() / dArea * 100.0;  // 20261031 ZJH 削顶像素占区域的百分比
            m.dClipLowPct = hoLow.Area()[0].D() / dArea * 100.0;    // 20261031 ZJH 压黑像素占区域的百分比
        }
        *pOut = m;  // 20261031 ZJH 写出指标
        return true;  // 20261031 ZJH 返回量成
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH HALCON 报错：转成原因文字
        // 20261031 ZJH 返回失败，带上 HALCON 的出错信息
        return fnFail(QCoreApplication::translate("GoldenSample", "量指标出错：%1").arg(QString::fromLocal8Bit(e.ErrorMessage().Text())));
    }
}

// 20261031 ZJH 当前指标与金样比：图幅不同算没测成，梯度峰值与灰度衰减按阈值判
GoldenVerdict compareGolden(const GoldenMetrics& cur, const GoldenMetrics& gold, const PrecisionThresholds& t) {
    GoldenVerdict v;   // 20261012 ZJH 交回
    if (cur.nWidth != gold.nWidth || cur.nHeight != gold.nHeight) {   // 20261012 ZJH 图幅不一样没法比
        v.bComparable = false;   // 20261012 ZJH 评审 A-M4：不可比（作业记「没测成」，不记超差）
        v.bPeakOk = v.bGrayOk = false;  // 20261031 ZJH 不可比时两项都不算通过
        // 20261031 ZJH 写明两边的图幅，提示重新设金样
        v.strDetail = QCoreApplication::translate("GoldenSample", "图幅变了：金样 %1×%2，现在 %3×%4（换了相机或分辨率？重新设金样）")
                          .arg(gold.nWidth).arg(gold.nHeight).arg(cur.nWidth).arg(cur.nHeight);
        return v;                       // 20261031 ZJH 返回不可比的结论
    }
    // 20261031 ZJH 梯度峰值变化百分比，金样峰值近零时记 0
    v.dPeakChangePct = gold.dGradPeak > 1e-9 ? (cur.dGradPeak - gold.dGradPeak) / gold.dGradPeak * 100.0 : 0.0;
    v.dGrayDropDn = gold.dMeanGray - cur.dMeanGray;  // 20261031 ZJH 灰度衰减：金样减当前，正值表示变暗
    // 20261031 ZJH 边缘宽度变化百分比，只报不判
    v.dEdgeWidthChangePct = gold.dEdgeWidthPx > 1e-9 ? (cur.dEdgeWidthPx - gold.dEdgeWidthPx) / gold.dEdgeWidthPx * 100.0 : 0.0;
    const bool bPeakOk = std::fabs(v.dPeakChangePct) <= t.dOdsPeakChangePct;   // 20261012 ZJH 变强变弱都算变（曝光 / 增益被改也照得出）
    const bool bGrayOk = v.dGrayDropDn <= t.dOdsGrayDropDn;                     // 20261012 ZJH 只判衰减（光源老化）
    v.bPeakOk = bPeakOk;  // 20261031 ZJH 记下峰值是否在限内
    v.bGrayOk = bGrayOk;  // 20261031 ZJH 记下灰度是否在限内
    v.bPass = bPeakOk && bGrayOk;  // 20261031 ZJH 两项都在限内才算通过
    // 20261031 ZJH 一句话结论：各项实测与限值
    v.strDetail = QCoreApplication::translate("GoldenSample", "梯度峰值 %1%（限 ±%2%）· 灰度衰减 %3 DN（限 %4）· 边缘宽度 %5%")
                      .arg(v.dPeakChangePct, 0, 'f', 2)
                      .arg(t.dOdsPeakChangePct, 0, 'f', 1)
                      .arg(v.dGrayDropDn, 0, 'f', 1)
                      .arg(t.dOdsGrayDropDn, 0, 'f', 1)
                      .arg(v.dEdgeWidthChangePct, 0, 'f', 1);
    if (!bPeakOk) {   // 20261012 ZJH 超差时点个常见原因
        // 20261012 ZJH 评审 A-M5：梯度峰值与对比度成正比——光源变暗 / 曝光增益被调，峰值与对比度同比例变、边缘宽度（≈ 对比度 / 峰值）不变；
        // 散焦 / 脏污是边变宽、峰值掉而对比度不怎么变。所以按边缘宽度有没有跟着变来分两类原因
        const bool bWidthMoved = std::fabs(v.dEdgeWidthChangePct) >= std::max(1.0, std::fabs(v.dPeakChangePct) * 0.5);   // 20261012 ZJH 边宽跟着变了
        if (bWidthMoved) {  // 20261031 ZJH 边宽跟着变：边本身变软或变硬
            // 20261031 ZJH 按峰值升降给出对焦方向的原因
            v.strDetail += v.dPeakChangePct < 0.0 ? QCoreApplication::translate("GoldenSample", "；边变软了：镜头散焦或保护镜脏污？")
                                                   : QCoreApplication::translate("GoldenSample", "；边变硬了：对焦或镜头被动过？");
        } else {            // 20261031 ZJH 边宽没变：亮度或曝光增益层面的变化
            // 20261031 ZJH 按峰值升降给出光源或曝光方向的原因
            v.strDetail += v.dPeakChangePct < 0.0 ? QCoreApplication::translate("GoldenSample", "；对比度下降、边宽没变：光源变暗或曝光 / 增益被调低？")
                                                   : QCoreApplication::translate("GoldenSample", "；对比度上升、边宽没变：曝光或增益被调高？");
        }
    }
    // 20261031 ZJH 灰度衰减超限时补一句光源原因
    if (!bGrayOk) v.strDetail += QCoreApplication::translate("GoldenSample", "；整体变暗：光源衰减？");
    return v;  // 20261031 ZJH 返回结论
}

// 20261031 ZJH 目录下有 golden.json 就算有金样
bool hasGolden(const QString& strDir) {
    return QFileInfo::exists(QDir(strDir).filePath(QLatin1String(kJsonName)));  // 20261031 ZJH 只看指标文件，图可以没有
}

// 20261031 ZJH 存金样：先存图，再原子写指标文件
bool saveGolden(const QString& strDir, const GoldenRecord& rec, const HalconCpp::HImage& hoImage, QString* pErr) {
    if (!QDir().mkpath(strDir)) {  // 20261031 ZJH 目录建不了就存不了
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "建不了金样目录 %1").arg(strDir);  // 20261031 ZJH 写明原因
        return false;              // 20261031 ZJH 返回失败
    }
    // 20261012 ZJH 图先存（指标文件在后：有指标文件就表示这份金样齐了）
    if (hoImage.IsInitialized()) {  // 20261031 ZJH 有图才存图
        const QString strImage = QDir(strDir).filePath(QLatin1String(kImageName));  // 20261031 ZJH 金样图的完整路径
        try {                       // 20261031 ZJH 存图失败不影响存指标
            hoImage.WriteImage("png", 0, strImage.toUtf8().constData());   // 20261012 ZJH HALCON 文件名按 UTF-8（路径里有中文工位名）
        } catch (const HalconCpp::HException&) {  // 20261031 ZJH 存不成 png 时走这里
            QFile::remove(strImage);   // 20261012 ZJH 实数图之类存不成 png：只留指标（金样照样能比）
        }
    }
    QJsonObject o;   // 20261012 ZJH 指标、区域、时刻、操作人
    o.insert(QStringLiteral("metrics"), rec.metrics.toJson());  // 20261031 ZJH 指标
    QJsonObject r;   // 20261031 ZJH 量指标的区域
    r.insert(QStringLiteral("row1"), rec.roi.dRow1);            // 20261031 ZJH 左上行
    r.insert(QStringLiteral("col1"), rec.roi.dCol1);            // 20261031 ZJH 左上列
    r.insert(QStringLiteral("row2"), rec.roi.dRow2);            // 20261031 ZJH 右下行
    r.insert(QStringLiteral("col2"), rec.roi.dCol2);            // 20261031 ZJH 右下列
    o.insert(QStringLiteral("roi"), r);  // 20261031 ZJH 区域并进记录
    o.insert(QStringLiteral("when"), rec.tsWhen.toString(Qt::ISODate));  // 20261031 ZJH 设为金样的时刻，ISO 格式
    o.insert(QStringLiteral("operator"), rec.strOperator);               // 20261031 ZJH 谁设的
    QSaveFile f(QDir(strDir).filePath(QLatin1String(kJsonName)));        // 20261031 ZJH 原子写：commit 前不动旧文件
    if (!f.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开就存不了
        // 20261031 ZJH 写明原因
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "写不了金样文件：%1").arg(f.errorString());
        return false;                     // 20261031 ZJH 返回失败
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));  // 20261031 ZJH 写缩进格式的 JSON，人能直接看
    if (!f.commit()) {                    // 20261031 ZJH 提交失败则旧文件保持原样
        // 20261031 ZJH 写明原因
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "金样文件没存上：%1").arg(f.errorString());
        return false;                     // 20261031 ZJH 返回失败
    }
    return true;  // 20261031 ZJH 返回存好
}

// 20261031 ZJH 读金样：没有、读不了、格式坏都返回假并写原因
bool loadGolden(const QString& strDir, GoldenRecord* pRec, QString* pErr) {
    if (!pRec) return false;  // 20261031 ZJH 没有输出位置：直接失败
    QFile f(QDir(strDir).filePath(QLatin1String(kJsonName)));  // 20261031 ZJH 指标文件
    if (!f.exists()) {        // 20261031 ZJH 还没设过金样
        // 20261031 ZJH 提示先去设金样
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "还没有金样：先在精度体检第 1 步「设为金样」");
        return false;         // 20261031 ZJH 返回失败
    }
    if (!f.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开
        // 20261031 ZJH 写明原因
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "读不了金样文件：%1").arg(f.errorString());
        return false;                    // 20261031 ZJH 返回失败
    }
    QJsonParseError err;                 // 20261031 ZJH 解析出错的详情
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);  // 20261031 ZJH 整份读进来解析
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {        // 20261031 ZJH 解析出错或不是对象：文件坏了
        // 20261031 ZJH 写明原因
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "金样文件坏了：%1").arg(err.errorString());
        return false;   // 20261031 ZJH 返回失败
    }
    const QJsonObject o = doc.object();  // 20261031 ZJH 根对象
    GoldenRecord rec;   // 20261012 ZJH 交回
    // 20261031 ZJH 读指标段
    rec.metrics = GoldenMetrics::fromJson(o.value(QStringLiteral("metrics")).toObject());
    const QJsonObject r = o.value(QStringLiteral("roi")).toObject();  // 20261031 ZJH 读区域段
    rec.roi.dRow1 = numberOf(r, "row1", 0.0);  // 20261031 ZJH 左上行
    rec.roi.dCol1 = numberOf(r, "col1", 0.0);  // 20261031 ZJH 左上列
    rec.roi.dRow2 = numberOf(r, "row2", 0.0);  // 20261031 ZJH 右下行
    rec.roi.dCol2 = numberOf(r, "col2", 0.0);  // 20261031 ZJH 右下列
    // 20261031 ZJH 读设金样的时刻
    rec.tsWhen = QDateTime::fromString(o.value(QStringLiteral("when")).toString(), Qt::ISODate);
    rec.strOperator = o.value(QStringLiteral("operator")).toString();  // 20261031 ZJH 读操作人
    *pRec = rec;  // 20261031 ZJH 写出记录
    return true;  // 20261031 ZJH 返回读成
}

}   // 20261012 ZJH namespace quartz::vision::precision
