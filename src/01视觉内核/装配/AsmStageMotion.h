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

// 20261031 ZJH 平台换算层：引擎只看虚拟 XYD，这里与物理平台实轴互换
class AsmStageMotion : public IAsmMotion {
public:
    // 20261011 ZJH pDrive 共享（仿真平台还要交给组合根重画场景）；stage = 工位定义里的物理平台。
    // 20261014 ZJH Q11a-T1：驱动的实轴根数与构型的不符时记下原因、之后每次调用都拒（只经 asmMotionOf 装配时到不了，防御）
    AsmStageMotion(std::shared_ptr<IAsmAxisDrive> pDrive, const align::StageParam& stage);

    bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override;  // 20261031 ZJH 虚拟目标逆解成实轴再交驱动，超时与叫停由驱动处理
    bool currentAxis(align::Axis3* pOut, QString* pErr) override;  // 20261031 ZJH 读实轴再正解成虚拟 XYD 位姿，解不出就读轴失败
    AsmDriveInfo driveInfo() const override;   // 20261014 ZJH Q11a-T1 转交实轴驱动（没接驱动 = 不详）

    IAsmAxisDrive* drive() const { return m_pDrive.get(); }     // 20261011 ZJH 实轴驱动（借用）
    const align::StageParam& stage() const { return m_stage; }  // 20261011 ZJH 物理平台

private:
    std::shared_ptr<IAsmAxisDrive> m_pDrive;   // 20261011 ZJH 实轴驱动
    align::StageParam              m_stage;    // 20261011 ZJH 物理平台参数（构造时定，重装换新对象）
    QString                        m_strBad;   // 20261014 ZJH Q11a-T1 构造时发现的毛病（驱动的实轴根数与构型不符）；空 = 没毛病
};

// 20261014 ZJH Q11a-T1 装配口（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §2，裁定 Q11a-R2，Q4 A-7）：
// 把实轴驱动接成引擎看的虚拟接口——驱动空或实轴根数与构型不符拒（*pErr 点名）；XYθ 且驱动本身就是 IAsmMotion（仿真 / PLC）直接交它
// （老路径逐字节不变）；其余一律包一层平台换算。组合根与用例夹具都只经这里装配
std::shared_ptr<IAsmMotion> asmMotionOf(std::shared_ptr<IAsmAxisDrive> pDrive, const align::StageParam& stage, QString* pErr);

// 20261011 ZJH 实轴读数的一句话：「X1=0.899 X2=1.496 Y=1.006」（轴名不译，3 位小数）
QString asmAxesText(const align::StageParam& stage, const align::AxisVec& axes);
// 20261012 ZJH Q9a 构型名（UVW / θXY / XYθ 不译，机械手要译）：报错与回复里点名平台用（原是本文件的私有函数，中枢也要用）
QString asmStageKindName(const align::StageParam& stage);
// 20261014 ZJH Q11a-T1 只按构型种类取名（驱动只记住了种类，没有整份平台参数）
QString asmStageKindNameOf(align::StageKind eKind);
// 20261011 ZJH 逆解失败的一句话（运动输出节点、看板共用）：「UVW 逆解：目标转角 12.0000° 超出允许的 ±10°（平台转不到）」。
// 20261012 ZJH Q4 评审 A-5：bStartPose 真 = 这是拍照时的位姿（算增量的起点），说「拍照时」不说「目标」；转角 4 位小数（边上不会出现 10.000 超出 ±10.000）
QString asmStageInverseError(const align::StageParam& stage, const align::Pose& pose, align::AlignStatus eStatus, bool bStartPose = false);
// 20261011 ZJH 正解失败的一句话：「UVW 正解无解：X1、X2 的读数之差超出机构几何（X1=100.000 X2=−20.000 Y=0.000）」。
// 20261012 ZJH Q4 评审 A-5：四轴矛盾时给了诊断就点名矛盾的那两根与差值（「Y1、Y2 差 0.080 mm」）
QString asmStageForwardError(const align::StageParam& stage, const align::AxisVec& axes, align::AlignStatus eStatus, const align::StageForwardDiag* pDiag = nullptr);

}   // namespace quartz::assembly
