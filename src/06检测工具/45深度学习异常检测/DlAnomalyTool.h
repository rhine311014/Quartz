#pragma once
#include "ITool.h"
#include "DlAnomalyParams.h"

namespace quartz::tools {

// 20260930 ZJH P7c 深度学习异常检测（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：
// 只用良品训练的模型给一个异常分数，分数 ≤ 阈值合格；超线的像素圈出来画在图上（不参与判定）。
// 模型由节点自己持有（裁定 P7-a）、首次运行时载（裁定 P7-e）
class DlAnomalyTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DlAnomaly"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("AI 缺陷检测"); }   // 20261027 ZJH A1：原「深度学习异常检测」
    QString category() const override { return QStringLiteral("AI"); }              // 20261027 ZJH A1：原「检测」
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DlAnomalyParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    DlAnomalyParams m_params;    // 参数
    dl::DlSession   m_session;   // 清单与模型（改参不载，首次运行时载）
};

}   // namespace quartz::tools
