#pragma once
// 20261011 ZJH Q2a-T3 计算段五个工步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3.3）：
//   像素转世界（AsmPixelToWorld）→ 补偿（AsmCompensate）→ 对位求解（AsmAlignSolve）→ 超限与精度判定（AsmJudge）→ 运动输出（AsmMotionOut）。
// 都是进程内内置工具（ADR 0002），只在装配工位运行器里跑（Q1 评审 C1 的守卫）；参数一律从运行时的主干节点参数镜像取（裁定 Q2a-2）。
// 五步之间的结构体经运行时的「本轮上下文」传（不走结果表装箱）；结果表里另写给人看的字段。
// 上游没算成时下游报计算失败并说明（中枢按执行顺序取第一个判 NG 的工步定错误码，所以报的还是上游的原因）
#include "AsmToolsSteps.h"   // AsmStepTool

namespace quartz::assembly {

// 20261011 ZJH 像素转世界：引擎变量里的目标 / 对象 Mark + 标定 → 平台坐标（目标做目标轴修正）
class AsmPixelToWorldTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261011 ZJH 补偿：补偿表的一组 + 基础补偿，方向开关、坐标系、目标补偿、八字
class AsmCompensateTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261011 ZJH 对位求解：按点数（或指定刚体）求产品偏差与平台偏差（原始量）
class AsmAlignSolveTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261011 ZJH 超限与精度判定：换算 P / C，超限判 NG（不下发），精度内另出一个布尔
class AsmJudgeTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261011 ZJH 运动输出：换算绝对目标轴位 A、运动版 O、增量（XYD；UVW 在 Q4、机械手在 Q9），写回引擎变量的最近一次输出
class AsmMotionOutTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

}   // namespace quartz::assembly
