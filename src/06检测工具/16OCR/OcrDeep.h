#pragma once
// 20261027 ZJH A1-a1b（设计 docs/superpowers/specs/2026-10-27-quartz-a1-ai-ocr-design.md 裁定 A1-4…A1-7）：OCR 的深度引擎——
// HALCON 26.05 装机自带的深度 OCR（pretrained_deep_ocr_detection / recognition，default / compact 两档，免训练）：
// create_deep_ocr 建一次（模型档 + 设备不变不重建）、apply_deep_ocr 'auto'（先找字、再认字、自己转正），交回逐词的结果。
// 结果怎么拼成 text / lines / charCount / confidence 由 OcrTool 定（与传统字体同一口径）
#include <HalconCpp.h>
#include <QString>
#include <QVector>

namespace quartz::tools {

// 20261027 ZJH 一个词（识别图坐标）
struct DeepOcrWord {
    QString strWord;          // 认出的字
    int     nChars = 0;       // 字数
    double  dMinConf = 0.0;   // 这个词里各字首选的最小置信度（没有字时无意义）
    double  dRow = 0.0, dCol = 0.0, dPhi = 0.0, dLen1 = 0.0, dLen2 = 0.0;   // 词框（rect2，弧度）
    int     nLine = 0;        // 第几行（line_index）
};

// 20261027 ZJH 深度 OCR（每个节点实例一份，只在工位线程上用）
class DeepOcrEngine {
public:
    enum class Status { Ok, ConfigError, Failed, TimedOut };  // 20261031 ZJH 识别结果四态：成功 / 配置错 / 推理出错 / 超时
    // 20261027 ZJH 识别一张图：strModel default / compact，strDevice auto / cpu / gpu，nTimeoutMs 单帧上限（0 = 自动兜底）。
    // 交回 Ok 时 *pWords 是按阅读顺序的词；ConfigError（模型读不到 / 设备不可用）/ Failed（推理出错）写原因；TimedOut 什么都不交
    Status read(const HalconCpp::HImage& hoImage, const QString& strModel, const QString& strDevice, int nTimeoutMs,
                QVector<DeepOcrWord>* pWords, QString* pWhy);
    QString deviceText() const { return m_strDeviceText; }   // 20261027 ZJH 实际用的设备
    int     loadCount() const { return m_nLoads; }            // 20261027 ZJH 建过几次（诊断：同参数不重建）

private:
    bool ensure(const QString& strModel, const QString& strDevice, QString* pWhy);  // 20261031 ZJH 按模型档与设备建好句柄（参数没变不重建），失败写原因

    HalconCpp::HTuple m_hvOcr;          // 深度 OCR 句柄（空 = 没建）
    QString           m_strModel;       // 建的时候的模型档
    QString           m_strDevice;      // 建的时候的设备选项
    QString           m_strDeviceText;  // 设备说明
    QString           m_strFailKey;     // 20261027 ZJH 评审重要 3：上次失败的「模型档|设备」（同参数不再重试）
    QString           m_strFailWhy;     // 20261027 ZJH 那次失败的原因
    int               m_nLoads = 0;     // 20261027 ZJH 建过几次
};

}   // namespace quartz::tools
