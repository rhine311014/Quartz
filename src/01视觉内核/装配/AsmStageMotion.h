#pragma once
// 20261011 ZJH Q4-T3 平台换算（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2，CONTEXT.md「平台换算」）。
// 照 BV：逻辑平台恒为 XYD，物理平台（UVW / θXY）只在运动输出这一层换算——
//   下发：虚拟 XYD 位姿 → 逆解 → 实轴 → 实轴驱动（仿真平台 / PLC）；
//   读轴：实轴驱动 → 实轴 → 正解 → 虚拟 XYD 位姿（拍照时记下，像素 → 平台要用）。
// 逆解失败（转角超出允许）不动平台、说明原因；正解失败（无实根、超允许转角、四轴矛盾）读轴失败——拍照随之失败，不会拿 0 当轴位。
// XYθ 不经这一层（老路径逐字节不变）。
#include "AsmMotion.h"
#include "AlignStage.h"   // align::StageParam、正逆解
#include <QString>
#include <memory>

namespace quartz::assembly {

class AsmStageMotion : public IAsmMotion {
public:
    // 20261011 ZJH pDrive 共享（仿真平台还要交给组合根重画场景）；stage = 工位定义里的物理平台
    AsmStageMotion(std::shared_ptr<IAsmAxisDrive> pDrive, const align::StageParam& stage);

    bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;
    bool currentAxis(align::Axis3* pOut, QString* pErr) override;

    IAsmAxisDrive* drive() const { return m_pDrive.get(); }     // 20261011 ZJH 实轴驱动（借用）
    const align::StageParam& stage() const { return m_stage; }  // 20261011 ZJH 物理平台

private:
    std::shared_ptr<IAsmAxisDrive> m_pDrive;   // 20261011 ZJH 实轴驱动
    align::StageParam              m_stage;    // 20261011 ZJH 物理平台参数（构造时定，重装换新对象）
};

// 20261011 ZJH 实轴读数的一句话：「X1=0.899 X2=1.496 Y=1.006」（轴名不译，3 位小数）
QString asmAxesText(const align::StageParam& stage, const align::AxisVec& axes);
// 20261011 ZJH 逆解失败的一句话（运动输出节点、看板共用）：「UVW 逆解：目标转角 12.000° 超出允许的 ±10.000°（平台转不到）」
QString asmStageInverseError(const align::StageParam& stage, const align::Pose& pose, align::AlignStatus eStatus);
// 20261011 ZJH 正解失败的一句话：「UVW 正解无解：X1、X2 的读数之差超出机构几何（X1=100.000 X2=−20.000 Y=0.000）」
QString asmStageForwardError(const align::StageParam& stage, const align::AxisVec& axes, align::AlignStatus eStatus);

}   // namespace quartz::assembly
