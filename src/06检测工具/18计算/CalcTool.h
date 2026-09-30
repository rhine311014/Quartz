#pragma once
#include "CalcParams.h"
#include "ITool.h"
namespace quartz::tools {
// 20260929 ZJH P5b（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §3）：「计算」节点——
// 按规则算表达式（引用上游 {节点.字段}）、判上下限；输出 ok（NG 级规则全合格）、items（每条一个检查项）、values（按规则序）、value1 … value8（固定槽）。
// 引用落在分支没走到的节点上 → 那条不适用（不出检查项、不判 NG）；规则写错 / 类型不对 → 配置错；除以 0、缺值等 → 这条判 NG 并说清
class CalcTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Calc"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("计算"); }
    QString category() const override { return QStringLiteral("判定"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return CalcParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }

private:
    CalcParams m_params;
};
}
