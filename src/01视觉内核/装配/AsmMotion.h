#pragma once
// 20261010 ZJH Q1 运动输出适配器接口（CONTEXT.md「运动输出适配器」；设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7）。
// 把运动输出下发给执行机构并等它到位；实现有仿真平台（AsmSimStage）与 PLC 寄存器（AsmPlcMotion），机器人与现场总线在 Q9 / Q11
// 20261011 ZJH Q4 分两层（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）：
//   · IAsmMotion：引擎看到的一层，轴位是**虚拟 XYD 位姿**（求解、标定都在这一层）；
//   · IAsmAxisDrive：实轴驱动，1–4 根实轴（UVW 的 X1 / X2 / Y …）。
//   XYθ 平台实轴 = 虚拟轴，仿真平台与 PLC 直接当 IAsmMotion 用；UVW / θXY 由 AsmStageMotion 包一层做正逆解。
#include "AlignStage.h"   // 20261011 ZJH Q4 align::AxisVec（实轴）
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

// 20261011 ZJH Q4 实轴驱动：1–4 根实轴（mm；XYθ 的 D、θXY 的 θ 为度），轴序见 align::stageAxisName
class IAsmAxisDrive {
public:
    virtual ~IAsmAxisDrive() = default;
    // 20261011 ZJH 实轴根数
    virtual int axisCount() const = 0;
    // 20261011 ZJH 下发实轴目标并阻塞到到位：轴数要等于 axisCount()；失败语义同 IAsmMotion::moveAbsolute
    virtual bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) = 0;
    // 20261011 ZJH 读当前实轴
    virtual bool readAxes(align::AxisVec* pOut, QString* pErr) = 0;
};

}   // namespace quartz::assembly
