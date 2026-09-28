#pragma once
#include "ConditionParams.h"
#include "ITool.h"
namespace quartz::tools {
// 20260927 ZJH ④ 条件跳过（用户 09-27「没走到的分支 = 中性跳过、不算 NG」，不引入表达式）：「条件」门控节点。
// 本算子只做一件事：看一个上游字段（第几个值），按五种结构化写法之一写出 branch（放行 / 不放行）。
// **谁跑谁不跑由引擎定**（FlowEngine：它后面那一支在不放行时整支记「不适用」）——算子看不见流程结构，也不该看见。
// 不写 ok：它不是检查项，正常跑完不影响工位判定；「落空」（同源的几个条件都没放行）由引擎在它身上补 ok=false
class ConditionTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Condition"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("条件"); }
    QString category() const override { return QStringLiteral("逻辑"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ConditionParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    ConditionParams m_params;
};
}
