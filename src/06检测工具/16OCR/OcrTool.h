#pragma once
#include "OcrParams.h"
#include "OcvTemplates.h"   // 20260930 ZJH P8b 字模比对
#include "OcrDeep.h"        // 20261027 ZJH A1-a1b 深度 OCR
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20261027 ZJH A1-a1b：加了 engine——传统字体（下面这段说的）/ 深度 OCR（OcrDeep.h）；判定与输出字段两种共用
// 20260905 ZJH OCR（T1 设计 §5.6，第三个追溯类算子）：经典 OCR（字符分割 + HALCON 预训练字体识别），不做 Deep OCR
// （HDlModelOcr 需要 DL 运行时，与 S6 解耦，v1 加一个 engine 参数即可平滑升级，现在加是 YAGNI）。
// 字体句柄按字体名缓存（读字体是磁盘 IO，每帧读会把节拍拖垮）；.omc→HOCRMlp+DoOcrMultiClassMlp，
// .occ→HOCRCnn+DoOcrMultiClassCnn，两套分类器互不通用，用扩展名分派，不做独立 engine 参数
// （用户选字体已隐含分类器，多一个开关只会让两者不一致时行为不可预测）
class OcrTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Ocr"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("OCR"); }
    QString category() const override { return QStringLiteral("AI"); }   // 20261027 ZJH A1：原「追溯」
    const QVector<abi::ParamSpec>& paramSpecs() const override { return OcrParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    OcrParams          m_params;
    HalconCpp::HOCRMlp m_mlp;
    HalconCpp::HOCRCnn m_cnn;
    bool               m_bFontReady = false;
    QString            m_strLoadedFont;   // 20260905 ZJH 读字体是磁盘 IO，每帧读会把节拍拖垮；字体名变了才重读
    // 20260930 ZJH P8b 字模比对：字模（示教 / 装载 / 比对）与示教计数器的「上一次取值 + 待处理」。
    // 同差分比对：applyParams 只记下「点了示教」，示教要当前帧、在 run() 里做；第一次装参数（打开配方）不算点了示教
    OcvTemplates       m_ocv;
    bool               m_bParamsEverSet = false;
    int                m_nLastOcvTeach = 0;
    bool               m_bOcvTeachPending = false;
    DeepOcrEngine      m_deep;   // 20261027 ZJH A1-a1b 深度 OCR（模型档 + 设备不变不重建）
};
}
