#pragma once
// ============================================================================
// 20261011 ZJH Q2d：内置工具「触发工位」（设计 docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md §3）。
//
// 一个工位跑到这一步，按**本件件号**软触发本机另一个工位跑一轮——MERLIC「工具也能由别的工具流程触发」在 Quartz 的对应
//（Quartz 的一个工位 = MERLIC 的一条工具流程）。经 RunContext::pComm->triggerStation 出去：
//   · 产线：装配层注入的通信访问按名字现查本机工位运行器、softTrigger(件号)；目标没收下（没在跑、上一件没跑完、不是软触发）不排队，
//     本节点当场 Failed、原因点名目标；
//   · 试跑：试跑替身只记「本来要触发谁」，绝不真触发（与 PLC 写同一条底线）；
//   · 没有宿主服务（单测里裸跑引擎）：Failed，说清楚。
// 进程内内置工具（ADR 0002 同款）：与宿主同一次编译，不经插件 ABI。方案里的目标合不合法（存在、不是自己、软触发、本机、不成环）
// 由 Solution::stationTriggerProblem 在改流程、改目标、装配时就拦。
// ============================================================================
#include "ITool.h"

#include <QString>

namespace quartz::vision {

// 20261011 ZJH 算子类型名（方案 JSON 里的 type；引擎与方案检查按它认）
inline constexpr const char* kTriggerStationType = "TriggerStation";

class TriggerStationTool final : public abi::ITool {
public:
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
    QString m_strTarget;   // 目标工位名（去空白）
};

}   // namespace quartz::vision
