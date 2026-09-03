#pragma once
#include "ITool.h"
#include "JudgeParams.h"
namespace quartz::tools {
// 20260903 ZJH 判定（S1 设计 §3.5）：不读图；工位 ok = 参与节点 ok 的 AND 且各规则 ok；items 只含规则项（上游检查项由工位线程按节点打包）
class JudgeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Judge"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("判定"); }
    QString category() const override { return QStringLiteral("判定"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return JudgeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    JudgeParams m_params;
};
}
