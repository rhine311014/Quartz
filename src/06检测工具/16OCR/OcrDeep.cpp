// 20261027 ZJH A1-a1b OCR 的深度引擎（见头文件）
#include "OcrDeep.h"
#include "ToolHelpers.h"      // ScopedOperatorTimeout、kErrOperatorTimeout、halconErrorText
#include <QCoreApplication>   // QCoreApplication::translate
#include <cmath>
#include <limits>

namespace quartz::tools {

namespace {

// 20261027 ZJH 模型只收 byte、1 / 3 通道：2 通道取第 1 通道；多于 3 通道取前三个；非 byte（uint2 等）按这张图的最小 / 最大拉到 0–255 再转 byte
HalconCpp::HImage toModelInput(const HalconCpp::HImage& hoSrc) {
    HalconCpp::HImage img = hoSrc;
    const int nChannels = img.CountChannels().I();
    if (nChannels == 2) img = img.AccessChannel(1);
    else if (nChannels > 3) img = img.AccessChannel(1).Compose3(img.AccessChannel(2), img.AccessChannel(3));
    if (QString::fromUtf8(img.GetImageType().S().Text()) == QLatin1String("byte")) return img;
    double dMin = 0.0, dMax = 0.0, dRange = 0.0;
    img.MinMaxGray(img.GetDomain(), 0.0, &dMin, &dMax, &dRange);
    const double dSpan = dMax - dMin;
    HalconCpp::HImage real = img.ConvertImageType("real");
    if (dSpan > 0.0) real = real.ScaleImage(255.0 / dSpan, -dMin * 255.0 / dSpan);
    return real.ConvertImageType("byte");
}

// 20261027 ZJH A1 评审重要 4：字典里有没有这个键（没找到词时结果里的键文档没写一定在——缺了按空处理，不当识别失败）
bool dictHas(const HalconCpp::HTuple& hvDict, const HalconCpp::HTuple& hvKey) {
    HalconCpp::HTuple htExists;
    HalconCpp::GetDictParam(hvDict, HalconCpp::HTuple("key_exists"), hvKey, &htExists);
    return htExists.Length() > 0 && htExists[0].I() != 0;
}

// 20261027 ZJH 取一个键（没有交回空元组）
HalconCpp::HTuple dictTuple(const HalconCpp::HTuple& hvDict, const char* szKey) {
    HalconCpp::HTuple ht;
    if (dictHas(hvDict, HalconCpp::HTuple(szKey))) HalconCpp::GetDictTuple(hvDict, HalconCpp::HTuple(szKey), &ht);
    return ht;
}

}   // namespace

bool DeepOcrEngine::ensure(const QString& strModel, const QString& strDevice, QString* pWhy) {
    using namespace HalconCpp;
    if (m_hvOcr.Length() > 0 && strModel == m_strModel && strDevice == m_strDevice) return true;   // 20261027 ZJH 都没变
    // 20261027 ZJH A1 评审重要 3：同一组参数上次失败过——直接交回原因（不每帧重读模型、每帧慢一秒）；改了模型档或设备才再试
    const QString strKey = strModel + QLatin1Char('|') + strDevice;
    if (!m_strFailKey.isEmpty() && m_strFailKey == strKey) {
        if (pWhy) *pWhy = m_strFailWhy;
        return false;
    }
    auto fnFail = [&](const QString& strWhy) {
        m_hvOcr = HTuple();
        m_strFailKey = strKey;
        m_strFailWhy = strWhy;
        if (pWhy) *pWhy = strWhy;
        return false;
    };
    try {
        // 20261027 ZJH 评审重要 3：先定设备（定不了就不读模型）。自动 = 有 GPU 用 GPU；用不了退回 CPU（明确选 GPU 的照报错）
        HTuple hvGpus, hvCpus;
        QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);
        QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);
        const bool bGpu = strDevice == QLatin1String("gpu") || (strDevice != QLatin1String("cpu") && hvGpus.Length() > 0);
        if (bGpu && hvGpus.Length() == 0) return fnFail(QCoreApplication::translate("DeepOcrEngine", "选了 GPU，但本机没有可用的 GPU"));
        if (!bGpu && hvCpus.Length() == 0) return fnFail(QCoreApplication::translate("DeepOcrEngine", "本机的深度学习运行时认不到 CPU 设备"));
        // 20261027 ZJH 空句柄再装两个组件（评审重要 3：mode=auto 会先读缺省两档再换 compact，白读一轮）；
        // 找字按行排序显式打开（line_index 只在它开着时有）
        HTuple hvOcr;
        CreateDeepOcr(HTuple("mode"), HTuple("empty"), &hvOcr);
        const char* szModel = strModel == QLatin1String("compact") ? "compact" : "default";
        SetDeepOcrParam(hvOcr, HTuple("detection_model"), HTuple(szModel));
        SetDeepOcrParam(hvOcr, HTuple("recognition_model"), HTuple(szModel));
        SetDeepOcrParam(hvOcr, HTuple("detection_sort_by_line"), HTuple("true"));
        bool bOnGpu = bGpu;   // 20261027 ZJH 实际用上的是不是 GPU
        HTuple hvDevice = bGpu ? HTuple(hvGpus[0]) : HTuple(hvCpus[0]);
        try {
            SetDeepOcrParam(hvOcr, HTuple("device"), hvDevice);   // 20261027 ZJH 例程要求先配好模型再设设备
        } catch (const HException&) {
            if (!bGpu || strDevice == QLatin1String("gpu") || hvCpus.Length() == 0) throw;
            hvDevice = hvCpus[0];   // 20261027 ZJH 自动选了 GPU 但用不了：退回 CPU
            SetDeepOcrParam(hvOcr, HTuple("device"), hvDevice);
            bOnGpu = false;
        }
        HTuple htName;
        GetDlDeviceParam(hvDevice, HTuple("name"), &htName);
        m_strDeviceText = (bOnGpu ? QStringLiteral("GPU: ") : QStringLiteral("CPU: ")) + QString::fromUtf8(htName.S().Text());
        m_hvOcr = hvOcr;
        m_strModel = strModel;
        m_strDevice = strDevice;
        m_strFailKey.clear();
        m_strFailWhy.clear();
        ++m_nLoads;
        return true;
    } catch (const HException& e) {
        return fnFail(QCoreApplication::translate("DeepOcrEngine", "深度 OCR 模型载入失败（HALCON 26.05 装全了没有？）：%1").arg(halconErrorText(e)));
    }
}

DeepOcrEngine::Status DeepOcrEngine::read(const HalconCpp::HImage& hoImage, const QString& strModel, const QString& strDevice, int nTimeoutMs,
                                          QVector<DeepOcrWord>* pWords, QString* pWhy) {
    using namespace HalconCpp;
    if (!ensure(strModel, strDevice, pWhy)) return Status::ConfigError;
    try {
        const HImage img = toModelInput(hoImage);
        HTuple hvResult;
        try {
            const ScopedOperatorTimeout guard("apply_deep_ocr", nTimeoutMs);   // 20261027 ZJH 单帧上限（守卫出作用域即清）
            ApplyDeepOcr(img, m_hvOcr, HTuple("auto"), &hvResult);
        } catch (const HException& e) {
            if (e.ErrorCode() == kErrOperatorTimeout) return Status::TimedOut;
            throw;
        }
        QVector<DeepOcrWord> vec;   // 20261027 ZJH 交回（没找到词 = 空：评审重要 4，缺键按空处理）
        const HTuple hvWords = dictTuple(hvResult, "words");
        if (hvWords.Length() > 0) {
            const HTuple htWord = dictTuple(hvWords, "word");
            const HTuple htRow = dictTuple(hvWords, "row");
            const HTuple htCol = dictTuple(hvWords, "col");
            const HTuple htPhi = dictTuple(hvWords, "phi");
            const HTuple htLen1 = dictTuple(hvWords, "length1");
            const HTuple htLen2 = dictTuple(hvWords, "length2");
            const HTuple htLine = dictTuple(hvWords, "line_index");
            const HTuple hvCand = dictTuple(hvWords, "char_candidates");
            for (Hlong i = 0; i < htWord.Length(); ++i) {
                DeepOcrWord w;
                w.strWord = QString::fromUtf8(htWord[i].S().Text());
                w.dRow = i < htRow.Length() ? htRow[i].D() : 0.0;
                w.dCol = i < htCol.Length() ? htCol[i].D() : 0.0;
                w.dPhi = i < htPhi.Length() ? htPhi[i].D() : 0.0;
                w.dLen1 = i < htLen1.Length() ? htLen1[i].D() : 0.0;
                w.dLen2 = i < htLen2.Length() ? htLen2[i].D() : 0.0;
                w.nLine = i < htLine.Length() ? static_cast<int>(htLine[i].L()) : 0;
                // 20261027 ZJH 各字的候选：按词下标取，每字一个字典（candidate / confidence，按置信度降序）——首选的置信度取最小；
                // 字数按逐字候选的个数（评审次要：与置信度同一个口径，不按 UTF-16 单元数）
                HTuple hvChars;
                if (hvCand.Length() > 0 && dictHas(hvCand, HTuple(i))) GetDictTuple(hvCand, HTuple(i), &hvChars);
                double dMin = std::numeric_limits<double>::quiet_NaN();
                for (Hlong j = 0; j < hvChars.Length(); ++j) {
                    const HTuple htConf = dictTuple(hvChars[j], "confidence");
                    if (htConf.Length() < 1) continue;
                    const double d = htConf[0].D();
                    if (std::isnan(dMin) || d < dMin) dMin = d;
                }
                w.nChars = hvChars.Length() > 0 ? static_cast<int>(hvChars.Length()) : static_cast<int>(w.strWord.size());
                w.dMinConf = dMin;
                vec.push_back(w);
            }
        }
        if (pWords) *pWords = vec;
        return Status::Ok;
    } catch (const HException& e) {
        if (pWhy) *pWhy = QCoreApplication::translate("DeepOcrEngine", "深度 OCR 识别失败：%1").arg(halconErrorText(e));
        return Status::Failed;
    }
}

}   // namespace quartz::tools
