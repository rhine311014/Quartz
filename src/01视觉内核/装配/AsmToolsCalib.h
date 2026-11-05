#pragma once
// 20261011 ZJH Q2a-T5 主干标定段的三个工步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4.2、裁定 Q2a-3 / Q2a-4）：
//   标定走位（AsmCalibWalk，复合节点）：按相机分组、每台相机取点号最小的对象位置；平台走 12 个点（九点 + 正反转 + 回基准），每步到位后
//     一次并行拍全部要标的相机；开求精时按当前旋转中心估计逐台相机再走 3 步 × 求精次数。每步一个子步进工步追踪；停止随时退出；
//   标定求解（AsmCalibSolve）：逐台相机九点求解 + φ + 求精 + 评价（只提示不拦）；
//   存标定（AsmCalibSave）：写「相机/对象」，「目标沿用对象」开着时同一相机的「相机/目标」照抄、作废这些相机上目标位置的已存 Mark（同 BV FCLB）、记审计。
// 三步之间经运行时的本轮上下文传走位记录与求解结果（同计算段五个工步）
#include "AsmToolsSteps.h"   // AsmStepTool

namespace quartz::assembly {

// 20261011 ZJH 标定走位（复合节点）
class AsmCalibWalkTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261011 ZJH 标定求解
class AsmCalibSolveTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261011 ZJH 存标定
class AsmCalibSaveTool : public AsmStepTool {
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
