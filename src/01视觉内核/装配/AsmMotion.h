#pragma once
// 20261010 ZJH Q1 运动输出适配器接口（CONTEXT.md「运动输出适配器」；设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7）。
// 把运动输出下发给执行机构并等它到位；实现有仿真平台（AsmSimStage）与 PLC 寄存器（AsmPlcMotion），机器人与现场总线在 Q9 / Q11
#include "AlignTypes.h"   // align::Axis3
#include <QString>
#include <atomic>

namespace quartz::assembly {

class IAsmMotion {
public:
    virtual ~IAsmMotion() = default;
    // 20261010 ZJH 下发目标轴位并阻塞到到位：成功返回 true；超时 / 停止旗 / 通道故障返回 false 并说明（pbTimeout 区分超时）
    virtual bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) = 0;
    // 20261010 ZJH 读当前轴位（拍照时记下，像素 → 平台要用）
    virtual bool currentAxis(align::Axis3* pOut, QString* pErr) = 0;
};

}   // namespace quartz::assembly
