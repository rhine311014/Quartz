#pragma once
// 20260913 ZJH M4-P5 Task15：PLC 读算子。把 PLC 寄存器读成结果字段，供下游判定与显示用。
// 不读图——通信类算子对帧没有依赖，工位没有相机也能跑
#include "ITool.h"
#include "PlcReadParams.h"
namespace quartz::tools {
class PlcReadTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PlcRead"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("PLC读"); }
    QString category() const override { return QStringLiteral("通信"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PlcReadParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    PlcReadParams m_params;
};
}
