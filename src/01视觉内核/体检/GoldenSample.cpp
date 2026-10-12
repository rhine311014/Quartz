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
    const QJsonValue v = o.value(QLatin1String(szKey));
    return v.isDouble() ? v.toDouble() : dDefault;
}

}   // 20261012 ZJH namespace

QJsonObject GoldenMetrics::toJson() const {
    QJsonObject o;   // 20261012 ZJH 键 → 值
    o.insert(QStringLiteral("meanGray"), dMeanGray);
    o.insert(QStringLiteral("gradPeak"), dGradPeak);
    o.insert(QStringLiteral("edgeWidthPx"), dEdgeWidthPx);
    o.insert(QStringLiteral("contrast"), dContrast);
    o.insert(QStringLiteral("clipHighPct"), dClipHighPct);
    o.insert(QStringLiteral("clipLowPct"), dClipLowPct);
    o.insert(QStringLiteral("width"), nWidth);
    o.insert(QStringLiteral("height"), nHeight);
    return o;
}

GoldenMetrics GoldenMetrics::fromJson(const QJsonObject& o) {
    GoldenMetrics m;   // 20261012 ZJH 缺键按 0
    m.dMeanGray = numberOf(o, "meanGray", 0.0);
    m.dGradPeak = numberOf(o, "gradPeak", 0.0);
    m.dEdgeWidthPx = numberOf(o, "edgeWidthPx", 0.0);
    m.dContrast = numberOf(o, "contrast", 0.0);
    m.dClipHighPct = numberOf(o, "clipHighPct", 0.0);
    m.dClipLowPct = numberOf(o, "clipLowPct", 0.0);
    m.nWidth = static_cast<int>(numberOf(o, "width", 0.0));
    m.nHeight = static_cast<int>(numberOf(o, "height", 0.0));
    return m;
}

bool measureGolden(const HalconCpp::HImage& hoImage, const GoldenRoi& roi, GoldenMetrics* pOut, QString* pWhy) {
    auto fnFail = [pWhy](const QString& s) {
        if (pWhy) *pWhy = s;
        return false;   // 20261012 ZJH 量不了
    };
    if (!pOut) return fnFail(QString());
    if (!hoImage.IsInitialized()) return fnFail(QCoreApplication::translate("GoldenSample", "没有图"));
    try {
        // 20261012 ZJH 单通道：彩图转亮度（与图像源转灰度同一个算子），别的多通道取第一通道
        HalconCpp::HImage hoGray = hoImage;
        const Hlong nChannels = hoImage.CountChannels()[0].L();   // 20261012 ZJH 通道数
        if (nChannels == 3) hoGray = hoImage.Rgb1ToGray();
        else if (nChannels > 1) hoGray = hoImage.AccessChannel(1);
        Hlong nW = 0, nH = 0;   // 20261012 ZJH 图幅
        hoGray.GetImageSize(&nW, &nH);
        // 20261012 ZJH 区域：ROI 与整幅求交（全零 = 整幅）
        HalconCpp::HRegion hoFull;
        hoFull.GenRectangle1(0.0, 0.0, static_cast<double>(nH - 1), static_cast<double>(nW - 1));
        HalconCpp::HRegion hoRegion = hoFull;
        if (!roi.isEmpty()) {
            HalconCpp::HRegion hoRoi;
            hoRoi.GenRectangle1(roi.dRow1, roi.dCol1, roi.dRow2, roi.dCol2);
            hoRegion = hoRoi.Intersection(hoFull);
        }
        const double dArea = hoRegion.Area()[0].D();   // 20261012 ZJH 像素数
        if (dArea < 16.0) return fnFail(QCoreApplication::translate("GoldenSample", "量指标的区域在图外或太小"));
        // 20261012 ZJH 灰度均值
        HalconCpp::HTuple hMean, hDev;
        HalconCpp::Intensity(hoRegion, hoGray, &hMean, &hDev);
        // 20261012 ZJH 对比度：1 分位到 99 分位
        HalconCpp::HTuple hMin, hMax, hRange;
        HalconCpp::MinMaxGray(hoRegion, hoGray, 1.0, &hMin, &hMax, &hRange);
        // 20261012 ZJH 梯度峰值：σ = 1 的高斯梯度幅值（归一，DN/px），取 99.9 分位（个别噪点不算）。不取 99.5：一条边在整幅里只占
        // 零点几个百分点（200 × 200 的图里一条竖边就是 0.5%），99.5 分位会落到边的肩上，边变软时量出来几乎不降
        const HalconCpp::HImage hoGrad = hoGray.DerivateGauss(1.0, "gradient");
        HalconCpp::HTuple hGMin, hGMax, hGRange;
        HalconCpp::MinMaxGray(hoRegion, hoGrad, 0.1, &hGMin, &hGMax, &hGRange);
        GoldenMetrics m;   // 20261012 ZJH 交回
        m.dMeanGray = hMean.D();
        m.dContrast = hMax.D() - hMin.D();
        m.dGradPeak = hGMax.D();
        m.dEdgeWidthPx = m.dGradPeak > 1e-9 ? 0.8 * m.dContrast / m.dGradPeak : 0.0;   // 20261012 ZJH 斜坡宽 w 时峰值 ≈ 对比度 / w，10–90% 宽 = 0.8 w
        m.nWidth = static_cast<int>(nW);
        m.nHeight = static_cast<int>(nH);
        // 20261012 ZJH 削顶 / 压黑：只对 8 位图算（别的位深上限不定）
        const QString strType = QString::fromLatin1(hoGray.GetImageType()[0].S().Text());   // 20261012 ZJH 像素类型
        if (strType == QLatin1String("byte")) {
            const HalconCpp::HImage hoReduced = hoGray.ReduceDomain(hoRegion);
            const HalconCpp::HRegion hoHigh = hoReduced.Threshold(250.0, 255.0);
            const HalconCpp::HRegion hoLow = hoReduced.Threshold(0.0, 5.0);
            m.dClipHighPct = hoHigh.Area()[0].D() / dArea * 100.0;
            m.dClipLowPct = hoLow.Area()[0].D() / dArea * 100.0;
        }
        *pOut = m;
        return true;
    } catch (const HalconCpp::HException& e) {
        return fnFail(QCoreApplication::translate("GoldenSample", "量指标出错：%1").arg(QString::fromLocal8Bit(e.ErrorMessage().Text())));
    }
}

GoldenVerdict compareGolden(const GoldenMetrics& cur, const GoldenMetrics& gold, const PrecisionThresholds& t) {
    GoldenVerdict v;   // 20261012 ZJH 交回
    if (cur.nWidth != gold.nWidth || cur.nHeight != gold.nHeight) {   // 20261012 ZJH 图幅不一样没法比
        v.bComparable = false;   // 20261012 ZJH 评审 A-M4：不可比（作业记「没测成」，不记超差）
        v.bPeakOk = v.bGrayOk = false;
        v.strDetail = QCoreApplication::translate("GoldenSample", "图幅变了：金样 %1×%2，现在 %3×%4（换了相机或分辨率？重新设金样）")
                          .arg(gold.nWidth).arg(gold.nHeight).arg(cur.nWidth).arg(cur.nHeight);
        return v;
    }
    v.dPeakChangePct = gold.dGradPeak > 1e-9 ? (cur.dGradPeak - gold.dGradPeak) / gold.dGradPeak * 100.0 : 0.0;
    v.dGrayDropDn = gold.dMeanGray - cur.dMeanGray;
    v.dEdgeWidthChangePct = gold.dEdgeWidthPx > 1e-9 ? (cur.dEdgeWidthPx - gold.dEdgeWidthPx) / gold.dEdgeWidthPx * 100.0 : 0.0;
    const bool bPeakOk = std::fabs(v.dPeakChangePct) <= t.dOdsPeakChangePct;   // 20261012 ZJH 变强变弱都算变（曝光 / 增益被改也照得出）
    const bool bGrayOk = v.dGrayDropDn <= t.dOdsGrayDropDn;                     // 20261012 ZJH 只判衰减（光源老化）
    v.bPeakOk = bPeakOk;
    v.bGrayOk = bGrayOk;
    v.bPass = bPeakOk && bGrayOk;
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
        if (bWidthMoved) {
            v.strDetail += v.dPeakChangePct < 0.0 ? QCoreApplication::translate("GoldenSample", "；边变软了：镜头散焦或保护镜脏污？")
                                                   : QCoreApplication::translate("GoldenSample", "；边变硬了：对焦或镜头被动过？");
        } else {
            v.strDetail += v.dPeakChangePct < 0.0 ? QCoreApplication::translate("GoldenSample", "；对比度下降、边宽没变：光源变暗或曝光 / 增益被调低？")
                                                   : QCoreApplication::translate("GoldenSample", "；对比度上升、边宽没变：曝光或增益被调高？");
        }
    }
    if (!bGrayOk) v.strDetail += QCoreApplication::translate("GoldenSample", "；整体变暗：光源衰减？");
    return v;
}

bool hasGolden(const QString& strDir) {
    return QFileInfo::exists(QDir(strDir).filePath(QLatin1String(kJsonName)));
}

bool saveGolden(const QString& strDir, const GoldenRecord& rec, const HalconCpp::HImage& hoImage, QString* pErr) {
    if (!QDir().mkpath(strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "建不了金样目录 %1").arg(strDir);
        return false;
    }
    // 20261012 ZJH 图先存（指标文件在后：有指标文件就表示这份金样齐了）
    if (hoImage.IsInitialized()) {
        const QString strImage = QDir(strDir).filePath(QLatin1String(kImageName));
        try {
            hoImage.WriteImage("png", 0, strImage.toUtf8().constData());   // 20261012 ZJH HALCON 文件名按 UTF-8（路径里有中文工位名）
        } catch (const HalconCpp::HException&) {
            QFile::remove(strImage);   // 20261012 ZJH 实数图之类存不成 png：只留指标（金样照样能比）
        }
    }
    QJsonObject o;   // 20261012 ZJH 指标、区域、时刻、操作人
    o.insert(QStringLiteral("metrics"), rec.metrics.toJson());
    QJsonObject r;
    r.insert(QStringLiteral("row1"), rec.roi.dRow1);
    r.insert(QStringLiteral("col1"), rec.roi.dCol1);
    r.insert(QStringLiteral("row2"), rec.roi.dRow2);
    r.insert(QStringLiteral("col2"), rec.roi.dCol2);
    o.insert(QStringLiteral("roi"), r);
    o.insert(QStringLiteral("when"), rec.tsWhen.toString(Qt::ISODate));
    o.insert(QStringLiteral("operator"), rec.strOperator);
    QSaveFile f(QDir(strDir).filePath(QLatin1String(kJsonName)));
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "写不了金样文件：%1").arg(f.errorString());
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "金样文件没存上：%1").arg(f.errorString());
        return false;
    }
    return true;
}

bool loadGolden(const QString& strDir, GoldenRecord* pRec, QString* pErr) {
    if (!pRec) return false;
    QFile f(QDir(strDir).filePath(QLatin1String(kJsonName)));
    if (!f.exists()) {
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "还没有金样：先在精度体检第 1 步「设为金样」");
        return false;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "读不了金样文件：%1").arg(f.errorString());
        return false;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QCoreApplication::translate("GoldenSample", "金样文件坏了：%1").arg(err.errorString());
        return false;
    }
    const QJsonObject o = doc.object();
    GoldenRecord rec;   // 20261012 ZJH 交回
    rec.metrics = GoldenMetrics::fromJson(o.value(QStringLiteral("metrics")).toObject());
    const QJsonObject r = o.value(QStringLiteral("roi")).toObject();
    rec.roi.dRow1 = numberOf(r, "row1", 0.0);
    rec.roi.dCol1 = numberOf(r, "col1", 0.0);
    rec.roi.dRow2 = numberOf(r, "row2", 0.0);
    rec.roi.dCol2 = numberOf(r, "col2", 0.0);
    rec.tsWhen = QDateTime::fromString(o.value(QStringLiteral("when")).toString(), Qt::ISODate);
    rec.strOperator = o.value(QStringLiteral("operator")).toString();
    *pRec = rec;
    return true;
}

}   // 20261012 ZJH namespace quartz::vision::precision
