#pragma once
// 20261013 ZJH Q9c-T3 拾取求解工步（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3–§4、裁定 Q9c-R3–R7）：
// 拾取段的第二步（前一步「拍照定位·料」把料 Mark 写进引擎变量）。
//   动作 7 拾取示教：料坐标系 + 抓取位（参数「抓取位来源」：当前位姿 / 记下的抓取位）→ 写进当前朝向那一槽；记下的抓取位用掉就清（Q9c-R5）。
//   动作 8 拾取：料坐标系 → 选槽（没示教报 NG 点名槽，不回落 0 槽，Q9c-R4）→ 抓取位姿（虚拟 XYD + 实轴）→ 判定 → 写引擎变量的最近一次拾取。
// 只算不走（同「计算」，Q9c-R7）：位姿交给中枢回复 PLC / 机械手，机构自己走、抓、抬
#include "AsmPick.h"
#include "AsmReplay.h"       // AsmFields、AsmStageOut（输出字段在线与重放同一套）
#include "AsmToolsSteps.h"   // AsmStepTool

namespace quartz::assembly {

// 20261031 ZJH 拾取求解工步：动作 7 示教抓取位，动作 8 求抓取位姿
class AsmPickTool : public AsmStepTool {
public:
    using AsmStepTool::AsmStepTool;  // 20261031 ZJH 沿用基类构造：只收运行时目录
    QString typeName() const override;  // 20261031 ZJH 注册类型名，方案文件按它找工厂
    QString displayName() const override;  // 20261031 ZJH 给用户看的工步名（返回中文原文，界面按 Tools 上下文再译）
    const QVector<abi::ParamSpec>& paramSpecs() const override;  // 20261031 ZJH 参数静态声明，不跑也能问
    QVector<abi::FieldDesc> outputFields() const override;       // 20261031 ZJH 输出字段自描述，下游按它挑字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 校验并收下参数，不合法时 pErr 说原因
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一次本工步，结论写进结果表
};

// 20261013 ZJH 判定门限从参数取（在线与重放共用；缺键取工具缺省）
AsmPickLimits asmPickLimitsOf(const abi::ParamSet& ps);
// 20261013 ZJH 槽的朝向文字：分槽时「朝向约 k·90°（槽 k）」，不分槽时空串
QString asmPickSlotText(int nSlot, bool bSlots);

}   // namespace quartz::assembly
