#pragma once
#include "ITool.h"
#include "DlSegmentParams.h"

namespace quartz::tools {

// 20260930 ZJH P7d 深度学习分割（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：
// 模型逐像素给类别，每个缺陷类（第 0 类背景除外）量面积、画轮廓，每类面积 ≤ 上限合格。
// 模型由节点自己持有（裁定 P7-a）、首次运行时载（裁定 P7-e）
class DlSegmentTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("DlSegment"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("AI 缺陷分割"); }   // 20261027 ZJH A1：原「深度学习分割」
    QString category() const override { return QStringLiteral("AI"); }              // 20261027 ZJH A1：原「检测」
    const QVector<abi::ParamSpec>& paramSpecs() const override { return DlSegmentParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    DlSegmentParams m_params;    // 参数
    dl::DlSession   m_session;   // 清单与模型（改参不载，首次运行时载）
};

}   // namespace quartz::tools
