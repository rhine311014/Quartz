#pragma once
#include "CaliperParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 卡尺（S1 设计 §3.3）：gen_measure_rectangle2 + measure_pairs；ROI 相对基准系，每轮变换后重建 HMeasure（矩形位置每帧不同）
class CaliperTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Caliper"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("卡尺"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CaliperParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    CaliperParams m_params;
};
}
