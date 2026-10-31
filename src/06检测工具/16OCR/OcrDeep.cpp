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
    HalconCpp::HImage img = hoSrc;  // 20261031 ZJH 先拷一份，按需改通道与类型
    const int nChannels = img.CountChannels().I();  // 20261031 ZJH 通道数
    if (nChannels == 2) img = img.AccessChannel(1);  // 20261031 ZJH 2 通道：只取第 1 通道
    else if (nChannels > 3) img = img.AccessChannel(1).Compose3(img.AccessChannel(2), img.AccessChannel(3));  // 20261031 ZJH 多于 3 通道：取前三个合成三通道
    if (QString::fromUtf8(img.GetImageType().S().Text()) == QLatin1String("byte")) return img;                // 20261031 ZJH 已是 byte：直接交回
    double dMin = 0.0, dMax = 0.0, dRange = 0.0;     // 20261031 ZJH 最小、最大灰度与跨度（跨度不用）
    img.MinMaxGray(img.GetDomain(), 0.0, &dMin, &dMax, &dRange);  // 20261031 ZJH 在图的域里量真实最小 / 最大（不截百分比）
    const double dSpan = dMax - dMin;                // 20261031 ZJH 灰度跨度
    HalconCpp::HImage real = img.ConvertImageType("real");        // 20261031 ZJH 先转浮点，拉伸时不截断
    if (dSpan > 0.0) real = real.ScaleImage(255.0 / dSpan, -dMin * 255.0 / dSpan);  // 20261031 ZJH 有跨度才拉伸：把最小到最大线性映射到 0–255
    return real.ConvertImageType("byte");            // 20261031 ZJH 转回 byte 交给模型
}

// 20261027 ZJH A1 评审重要 4：字典里有没有这个键（没找到词时结果里的键文档没写一定在——缺了按空处理，不当识别失败）
bool dictHas(const HalconCpp::HTuple& hvDict, const HalconCpp::HTuple& hvKey) {
    HalconCpp::HTuple htExists;  // 20261031 ZJH 键在不在（1 / 0）
    HalconCpp::GetDictParam(hvDict, HalconCpp::HTuple("key_exists"), hvKey, &htExists);  // 20261031 ZJH 问字典这个键在不在
    return htExists.Length() > 0 && htExists[0].I() != 0;  // 20261031 ZJH 有结果且为 1 才算在
}

// 20261027 ZJH 取一个键（没有交回空元组）
HalconCpp::HTuple dictTuple(const HalconCpp::HTuple& hvDict, const char* szKey) {
    HalconCpp::HTuple ht;  // 20261031 ZJH 交回的元组，缺省空
    // 20261031 ZJH 键在才取，不在就留空元组
    if (dictHas(hvDict, HalconCpp::HTuple(szKey))) HalconCpp::GetDictTuple(hvDict, HalconCpp::HTuple(szKey), &ht);
    return ht;             // 20261031 ZJH 交回取到的元组（或空）
}

}   // namespace

// 20261031 ZJH 确保句柄按这组模型档与设备建好：已建且参数没变直接用，同参数上次失败过就直接交回原因
bool DeepOcrEngine::ensure(const QString& strModel, const QString& strDevice, QString* pWhy) {
    using namespace HalconCpp;  // 20261031 ZJH 下面的 HALCON 算子名不带前缀
    if (m_hvOcr.Length() > 0 && strModel == m_strModel && strDevice == m_strDevice) return true;   // 20261027 ZJH 都没变
    // 20261027 ZJH A1 评审重要 3：同一组参数上次失败过——直接交回原因（不每帧重读模型、每帧慢一秒）；改了模型档或设备才再试
    const QString strKey = strModel + QLatin1Char('|') + strDevice;
    // 20261031 ZJH 同一组参数上次已失败：不重试
    if (!m_strFailKey.isEmpty() && m_strFailKey == strKey) {
        if (pWhy) *pWhy = m_strFailWhy;  // 20261031 ZJH 交回上次失败的原因
        return false;                    // 20261031 ZJH 按失败返回
    }
    // 20261031 ZJH 失败收口：清掉句柄，记下这组参数与原因（同参数下一帧不再重读模型）
    auto fnFail = [&](const QString& strWhy) {
        m_hvOcr = HTuple();              // 20261031 ZJH 句柄清空 = 没建
        m_strFailKey = strKey;           // 20261031 ZJH 记下失败的那组「模型档|设备」
        m_strFailWhy = strWhy;           // 20261031 ZJH 记下失败原因，同参数再来时直接交回
        if (pWhy) *pWhy = strWhy;        // 20261031 ZJH 原因交给调用方
        return false;                    // 20261031 ZJH 按失败返回
    };
    try {  // 20261031 ZJH 读模型、设设备抛的 HALCON 异常在末尾转成原因
        // 20261027 ZJH 评审重要 3：先定设备（定不了就不读模型）。自动 = 有 GPU 用 GPU；用不了退回 CPU（明确选 GPU 的照报错）
        HTuple hvGpus, hvCpus;
        QueryAvailableDlDevices(HTuple("runtime"), HTuple("gpu"), &hvGpus);  // 20261031 ZJH 列出本机运行时可用的 GPU
        QueryAvailableDlDevices(HTuple("runtime"), HTuple("cpu"), &hvCpus);  // 20261031 ZJH 列出可用的 CPU（GPU 用不了时退回它）
        // 20261031 ZJH 明确选 GPU，或自动且本机有 GPU，就用 GPU
        const bool bGpu = strDevice == QLatin1String("gpu") || (strDevice != QLatin1String("cpu") && hvGpus.Length() > 0);
        // 20261031 ZJH 要 GPU 却没有：说清原因按失败收口
        if (bGpu && hvGpus.Length() == 0) return fnFail(QCoreApplication::translate("DeepOcrEngine", "选了 GPU，但本机没有可用的 GPU"));
        // 20261031 ZJH 要 CPU 却认不到 CPU 设备：同样按失败收口
        if (!bGpu && hvCpus.Length() == 0) return fnFail(QCoreApplication::translate("DeepOcrEngine", "本机的深度学习运行时认不到 CPU 设备"));
        // 20261027 ZJH 空句柄再装两个组件（评审重要 3：mode=auto 会先读缺省两档再换 compact，白读一轮）；
        // 找字按行排序显式打开（line_index 只在它开着时有）
        HTuple hvOcr;
        CreateDeepOcr(HTuple("mode"), HTuple("empty"), &hvOcr);  // 20261031 ZJH 建空句柄，两个组件下面显式装
        const char* szModel = strModel == QLatin1String("compact") ? "compact" : "default";  // 20261031 ZJH 模型档名：compact 之外一律按 default
        SetDeepOcrParam(hvOcr, HTuple("detection_model"), HTuple(szModel));                  // 20261031 ZJH 装找字（检测）模型
        SetDeepOcrParam(hvOcr, HTuple("recognition_model"), HTuple(szModel));                // 20261031 ZJH 装认字（识别）模型，与找字同一档
        SetDeepOcrParam(hvOcr, HTuple("detection_sort_by_line"), HTuple("true"));            // 20261031 ZJH 找字结果按行排序，才有 line_index
        bool bOnGpu = bGpu;   // 20261027 ZJH 实际用上的是不是 GPU
        HTuple hvDevice = bGpu ? HTuple(hvGpus[0]) : HTuple(hvCpus[0]);                      // 20261031 ZJH 先用选中那类设备的第一台
        try {                 // 20261031 ZJH 设备设不上时按下面的规则退回
            SetDeepOcrParam(hvOcr, HTuple("device"), hvDevice);   // 20261027 ZJH 例程要求先配好模型再设设备
        } catch (const HException&) {  // 20261031 ZJH 设备设置失败
            if (!bGpu || strDevice == QLatin1String("gpu") || hvCpus.Length() == 0) throw;  // 20261031 ZJH 不是自动选的 GPU，或没有 CPU 可退：照抛
            hvDevice = hvCpus[0];   // 20261027 ZJH 自动选了 GPU 但用不了：退回 CPU
            SetDeepOcrParam(hvOcr, HTuple("device"), hvDevice);  // 20261031 ZJH 改用 CPU 再设一次
            bOnGpu = false;         // 20261031 ZJH 记下实际落在 CPU 上
        }
        HTuple htName;              // 20261031 ZJH 设备名
        GetDlDeviceParam(hvDevice, HTuple("name"), &htName);  // 20261031 ZJH 问出设备名，写进设备说明
        // 20261031 ZJH 设备说明：「GPU: / CPU: 」加设备名，诊断时看实际用的哪台
        m_strDeviceText = (bOnGpu ? QStringLiteral("GPU: ") : QStringLiteral("CPU: ")) + QString::fromUtf8(htName.S().Text());
        m_hvOcr = hvOcr;            // 20261031 ZJH 建好了：句柄存进成员
        m_strModel = strModel;      // 20261031 ZJH 记下这次建的模型档（下次比对用）
        m_strDevice = strDevice;    // 20261031 ZJH 记下这次的设备选项
        m_strFailKey.clear();       // 20261031 ZJH 成功了就清掉失败记录
        m_strFailWhy.clear();       // 20261031 ZJH 失败原因一并清掉
        ++m_nLoads;                 // 20261031 ZJH 建句柄次数加一（诊断用：同参数不该重建）
        return true;                // 20261031 ZJH 建好，可用
    } catch (const HException& e) {  // 20261031 ZJH 读模型或设设备抛了 HALCON 异常
        // 20261031 ZJH 按失败收口，原因带上 HALCON 原文
        return fnFail(QCoreApplication::translate("DeepOcrEngine", "深度 OCR 模型载入失败（HALCON 26.05 装全了没有？）：%1").arg(halconErrorText(e)));
    }
}

// 20261031 ZJH 识别一张图：先确保句柄，再跑深度 OCR，把结果字典拆成逐词结构
DeepOcrEngine::Status DeepOcrEngine::read(const HalconCpp::HImage& hoImage, const QString& strModel, const QString& strDevice, int nTimeoutMs,
                                          QVector<DeepOcrWord>* pWords, QString* pWhy) {
    using namespace HalconCpp;  // 20261031 ZJH 下面的 HALCON 算子名不带前缀
    if (!ensure(strModel, strDevice, pWhy)) return Status::ConfigError;  // 20261031 ZJH 句柄建不起来：按配置错交回（原因已写进 pWhy）
    try {                       // 20261031 ZJH 识别中的 HALCON 异常在末尾转成失败
        const HImage img = toModelInput(hoImage);                        // 20261031 ZJH 转成模型收的 byte、1 或 3 通道
        HTuple hvResult;        // 20261031 ZJH 结果字典句柄
        try {                   // 20261031 ZJH 只在识别这一段套单帧上限
            const ScopedOperatorTimeout guard("apply_deep_ocr", nTimeoutMs);   // 20261027 ZJH 单帧上限（守卫出作用域即清）
            ApplyDeepOcr(img, m_hvOcr, HTuple("auto"), &hvResult);             // 20261031 ZJH 找字、认字、转正一次做完（auto 模式）
        } catch (const HException& e) {  // 20261031 ZJH 识别算子抛了异常
            if (e.ErrorCode() == kErrOperatorTimeout) return Status::TimedOut;  // 20261031 ZJH 超了单帧上限：按超时交回，什么都不交
            throw;                  // 20261031 ZJH 别的错交给外层转成失败
        }
        QVector<DeepOcrWord> vec;   // 20261027 ZJH 交回（没找到词 = 空：评审重要 4，缺键按空处理）
        const HTuple hvWords = dictTuple(hvResult, "words");  // 20261031 ZJH 逐词结果在「words」子字典里
        // 20261031 ZJH 有词才拆（缺这个键时交回的是空元组）
        if (hvWords.Length() > 0) {
            const HTuple htWord = dictTuple(hvWords, "word");  // 20261031 ZJH 各词的文字
            const HTuple htRow = dictTuple(hvWords, "row");    // 20261031 ZJH 各词框中心行
            const HTuple htCol = dictTuple(hvWords, "col");    // 20261031 ZJH 各词框中心列
            const HTuple htPhi = dictTuple(hvWords, "phi");    // 20261031 ZJH 各词框方向（弧度）
            const HTuple htLen1 = dictTuple(hvWords, "length1");  // 20261031 ZJH 各词框沿方向角的半长
            const HTuple htLen2 = dictTuple(hvWords, "length2");  // 20261031 ZJH 各词框垂直于方向角的半长
            const HTuple htLine = dictTuple(hvWords, "line_index");  // 20261031 ZJH 各词所在的行号
            const HTuple hvCand = dictTuple(hvWords, "char_candidates");  // 20261031 ZJH 各词逐字的候选字典
            // 20261031 ZJH 逐个词拆成结构，各字段元组短了按 0 补
            for (Hlong i = 0; i < htWord.Length(); ++i) {
                DeepOcrWord w;  // 20261031 ZJH 这一个词
                w.strWord = QString::fromUtf8(htWord[i].S().Text());      // 20261031 ZJH 认出的文字（按 UTF-8 转）
                w.dRow = i < htRow.Length() ? htRow[i].D() : 0.0;         // 20261031 ZJH 词框中心行，缺了按 0
                w.dCol = i < htCol.Length() ? htCol[i].D() : 0.0;         // 20261031 ZJH 词框中心列
                w.dPhi = i < htPhi.Length() ? htPhi[i].D() : 0.0;         // 20261031 ZJH 词框方向
                w.dLen1 = i < htLen1.Length() ? htLen1[i].D() : 0.0;      // 20261031 ZJH 词框沿方向角的半长
                w.dLen2 = i < htLen2.Length() ? htLen2[i].D() : 0.0;      // 20261031 ZJH 词框垂直于方向角的半长
                w.nLine = i < htLine.Length() ? static_cast<int>(htLine[i].L()) : 0;  // 20261031 ZJH 行号，缺了按第 0 行
                // 20261027 ZJH 各字的候选：按词下标取，每字一个字典（candidate / confidence，按置信度降序）——首选的置信度取最小；
                // 字数按逐字候选的个数（评审次要：与置信度同一个口径，不按 UTF-16 单元数）
                HTuple hvChars;
                // 20261031 ZJH 取第 i 个词的逐字候选（每字一个字典），没有就留空
                if (hvCand.Length() > 0 && dictHas(hvCand, HTuple(i))) GetDictTuple(hvCand, HTuple(i), &hvChars);
                double dMin = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 首选置信度的最小值，先置 NaN
                // 20261031 ZJH 逐字看首选（第一元）的置信度，取最小
                for (Hlong j = 0; j < hvChars.Length(); ++j) {
                    const HTuple htConf = dictTuple(hvChars[j], "confidence");  // 20261031 ZJH 这个字的候选置信度（降序）
                    if (htConf.Length() < 1) continue;                   // 20261031 ZJH 没有置信度的字跳过
                    const double d = htConf[0].D();                      // 20261031 ZJH 首选置信度
                    if (std::isnan(dMin) || d < dMin) dMin = d;          // 20261031 ZJH 更小就记下
                }
                // 20261031 ZJH 字数按逐字候选的个数，没有候选时按文字长度
                w.nChars = hvChars.Length() > 0 ? static_cast<int>(hvChars.Length()) : static_cast<int>(w.strWord.size());
                w.dMinConf = dMin;  // 20261031 ZJH 记下最小置信度
                vec.push_back(w);   // 20261031 ZJH 收进结果
            }
        }
        if (pWords) *pWords = vec;  // 20261031 ZJH 交回逐词结果
        return Status::Ok;          // 20261031 ZJH 识别完成（可能一个词都没有）
    } catch (const HException& e) {  // 20261031 ZJH 识别抛了 HALCON 异常
        // 20261031 ZJH 原因带上 HALCON 原文交回
        if (pWhy) *pWhy = QCoreApplication::translate("DeepOcrEngine", "深度 OCR 识别失败：%1").arg(halconErrorText(e));
        return Status::Failed;      // 20261031 ZJH 按推理出错交回
    }
}

}   // namespace quartz::tools
