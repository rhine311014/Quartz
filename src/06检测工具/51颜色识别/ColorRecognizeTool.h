// 20261021 ZJH Q16c-P1（设计 R1，取舍 C-a / C-b / C-c）：颜色识别——按教过的颜色类（YUV 的 U / V 两维高斯）判框里每一格的颜色（MERLIC Recognize Color）
#pragma once
#include "ITool.h"
#include "ColorRecognizeParams.h"

namespace quartz::tools {

// 20261021 ZJH 无状态：模型就在参数里（classes），applyParams 与 run 由引擎串行调用（同其它算子）
class ColorRecognizeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ColorRecognize"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("颜色识别"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ColorRecognizeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ColorRecognizeParams m_params;
};

}
