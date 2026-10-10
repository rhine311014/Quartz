#pragma once
// 20261010 ZJH Q1-5 主干头节点「动作」（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、裁定 Q1-b）。
// 读本轮动作（参数 action：触发中枢每次用 requestRun 的临时参数改它，跑完自动恢复；IO 沿直接触发时用它存着的值），
// 出五个段布尔给五个条件门；顺带告诉运行时「这一轮是哪个动作、谁触发的」（工步追踪）
#include "AsmRuntime.h"
#include "ITool.h"
#include <memory>

namespace quartz::assembly {

class AsmActionTool : public abi::ITool {
public:
    explicit AsmActionTool(std::shared_ptr<AsmRuntimeDirectory> pDir);

    QString typeName() const override;
    QString displayName() const override;
    QString category() const override;
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override;
    void load(const QJsonObject& o) override;

private:
    std::shared_ptr<AsmRuntimeDirectory> m_pDir;   // 运行时目录（按工位名取服务）
    int m_nAction = 0;                             // 本轮动作（0–5）
    int m_nSource = 0;                             // 来源（0–4）
};

}   // namespace quartz::assembly
