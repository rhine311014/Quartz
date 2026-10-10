#pragma once
// 20261010 ZJH Q1-9 主干的四个工步（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、§5.2–5.4）：
//   拍照定位（AsmCapture）、对位计算（AsmSolve）、闭环对位（AsmClosedLoop，复合节点）、复检（AsmRecheck）。
// 都是进程内内置工具（ADR 0002），按 RunContext::strStation 从运行时目录取本工位的服务。
// 结论的写法：干不成（拍不到、算不出、动不了）= 状态 Failed + ok 假 + err；干成了但不合格（超限、没收敛、复检超差）= 状态 Ok + ok 假 + err
#include "AsmRuntime.h"
#include "ITool.h"
#include <memory>

namespace quartz::assembly {

// 20261010 ZJH 四个工步的共同底子：持运行时目录、取本工位运行时
class AsmStepTool : public abi::ITool {
public:
    explicit AsmStepTool(std::shared_ptr<AsmRuntimeDirectory> pDir) : m_pDir(std::move(pDir)) {}
    QString category() const override;
    void save(QJsonObject& o) const override;
    void load(const QJsonObject& o) override;

protected:
    // 20261010 ZJH 取本工位运行时；取不到写配置错原因、返回空
    std::shared_ptr<AsmRuntime> runtimeOf(abi::ToolContext& ctx) const;
    // 20261010 ZJH 干不成：ok 假、err、原因，返回 Failed（中止时返回 Aborted）
    static abi::ToolStatus fail(abi::ToolContext& ctx, AsmErr eErr, const QString& strWhy);
    // 20261010 ZJH 干成了：ok 与 err 按判定写，返回 Ok
    static abi::ToolStatus done(abi::ToolContext& ctx, AsmErr eErr, const QString& strWhy);
    // 20261010 ZJH 本轮停止旗（RunContext 没给就用一个恒假的）
    static const std::atomic_bool& stopFlag(const abi::ToolContext& ctx);

    std::shared_ptr<AsmRuntimeDirectory> m_pDir;   // 运行时目录
    abi::ParamSet m_params;                        // 生效的参数（校验过的）
};

// 20261010 ZJH 拍照定位：一个用途（目标 / 对象）的全部位置一次并行拍
class AsmCaptureTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;
    QString typeName() const override;
    QString displayName() const override;
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
};

// 20261010 ZJH 对位计算：读引擎变量里的目标与对象 → 目标轴位 A、产品偏差 P、超限
class AsmSolveTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;
    QString typeName() const override;
    QString displayName() const override;
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
};

// 20261010 ZJH 闭环对位（复合节点）：拍对象 → 计算 → 下发 → 等到位，循环到精度达标或次数用完；每轮子步进工步追踪
class AsmClosedLoopTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;
    QString typeName() const override;
    QString displayName() const override;
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
};

// 20261010 ZJH 复检：拍对象 → 产品偏差即残差 → 容差判定
class AsmRecheckTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;
    QString typeName() const override;
    QString displayName() const override;
    const QVector<abi::ParamSpec>& paramSpecs() const override;
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
};

}   // namespace quartz::assembly
