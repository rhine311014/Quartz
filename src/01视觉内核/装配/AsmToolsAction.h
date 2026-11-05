#pragma once
// 20261010 ZJH Q1-5 主干头节点「动作」（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、裁定 Q1-b）。
// 读本轮动作（参数 action：触发中枢每次用 requestRun 的临时参数改它，跑完自动恢复；IO 沿直接触发时用它存着的值），
// 出五个段布尔给五个条件门；顺带告诉运行时「这一轮是哪个动作、谁触发的」（工步追踪）
#include "AsmRuntime.h"
#include "ITool.h"
#include <memory>

namespace quartz::assembly {

// 20261031 ZJH 主干头节点「动作」：读本轮动作，出各段布尔给段门
class AsmActionTool : public abi::ITool {
public:
    explicit AsmActionTool(std::shared_ptr<AsmRuntimeDirectory> pDir);  // 20261031 ZJH pDir 运行时目录，按工位名取本工位服务

    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    QString category() const override;     // 20261031 ZJH 工具分类（装配）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
    void save(QJsonObject& o) const override;                    // 20261031 ZJH 把生效的参数写进方案 JSON
    void load(const QJsonObject& o) override;                    // 20261031 ZJH 从方案 JSON 读回参数（不在这里校验，下次 applyParams 再核）

private:
    std::shared_ptr<AsmRuntimeDirectory> m_pDir;   // 运行时目录（按工位名取服务）
    int m_nAction = 0;                             // 本轮动作（0–5）
    int m_nSource = 0;                             // 来源（0–4）
};

}   // namespace quartz::assembly
