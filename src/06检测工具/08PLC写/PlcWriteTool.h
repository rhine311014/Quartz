#pragma once
// 20260913 ZJH M4-P5 Task16：PLC 写算子。按输出分配表把结果字段打包写进 PLC 寄存器。
// 这是「视觉算出来的数进 PLC」那条链的终点
#include "ITool.h"
#include "PlcWriteParams.h"
namespace quartz::tools {
class PlcWriteTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("PlcWrite"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("PLC写"); }
    QString category() const override { return QStringLiteral("通信"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return PlcWriteParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    PlcWriteParams m_params;
};
}
