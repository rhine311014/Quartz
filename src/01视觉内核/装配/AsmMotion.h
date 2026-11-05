#pragma once
// 20261010 ZJH Q1 运动输出适配器接口（CONTEXT.md「运动输出适配器」；设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.7）。
// 把运动输出下发给执行机构并等它到位；实现有仿真平台（AsmSimStage）与 PLC 寄存器（AsmPlcMotion），机器人与现场总线在 Q9 / Q11
// （20261014 ZJH 评审 B-m7：现已有机械手文本协议 AsmRobotDrive（Q9a）、周期交换 AsmCyclicMotion（Q11a）；厂商原生驱动走运动插件，Q11b）
// 20261011 ZJH Q4 分两层（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）：
//   · IAsmMotion：引擎看到的一层，轴位是**虚拟 XYD 位姿**（求解、标定都在这一层）；
//   · IAsmAxisDrive：实轴驱动，1–4 根实轴（UVW 的 X1 / X2 / Y …）。
//   XYθ 平台实轴 = 虚拟轴，仿真平台与 PLC 直接当 IAsmMotion 用；UVW / θXY 由 AsmStageMotion 包一层做正逆解。
// 20261014 ZJH Q11a-T1 契约（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §1–§2，裁定 Q11a-R1 / R2）：
//   · 线程：调用方有装配工位运行器、精度体检作业、界面（向导读位姿、记抓取位）、机器人请求监听四类线程，由触发中枢的借用（AsmTriggerHub::borrow）互斥；
//     实现只需保证读当前与下发不同时撕坏自己的状态。
//   · 失败三类：停止旗（中止）/ *pbTimeout 为真（超时）/ 其余（配置或通信）；原因写进 *pErr（已译，点名地址、通道或轴）。
//   · 运动命令一律不重发（一笔下发失败就是失败；读当前可以重问）。
//   · 装配口唯一：组合根经 asmMotionOf（AsmStageMotion.h）把实轴驱动接成虚拟接口——XYθ 直通、物理平台包换算、轴数不符拒；
//     仿真 / PLC 驱动记住自己接的构型，不是 XYθ 时拒虚拟接口（Q4 A-7）。
#include "AlignStage.h"   // 20261011 ZJH Q4 align::AxisVec（实轴）
#include "AlignTypes.h"   // align::Axis3
#include <QString>
#include <atomic>

namespace quartz::assembly {

// 20261014 ZJH Q11a-T1 驱动的自述（裁定 Q11a-R1）：报错与看板点名用的种类、停止旗能不能停住执行机构
struct AsmDriveInfo {
    QString strKind;            // 种类（已译）：仿真平台 / PLC 寄存器 / 机械手文本协议 / 周期交换 / 运动插件（品牌）；空 = 不详（用例里的假运动）
    // 停止旗能停住执行机构（仿真平台、周期交换的停止位、运动插件的中止——20261014 ZJH Q11b 中止失败时临时报假）；
    // 假 = 只停「等」（PLC 撤请求、机械手），执行机构可能还在走
    bool    bStopHalts = false;
};

// 20261031 ZJH 引擎看到的运动输出接口：轴位是虚拟 XYD 位姿
class IAsmMotion {
public:
    virtual ~IAsmMotion() = default;  // 20261031 ZJH 虚析构：经接口指针删除实现时能完整析构
    // 20261010 ZJH 下发目标轴位并阻塞到到位：成功返回 true；超时 / 停止旗 / 通道故障返回 false 并说明（pbTimeout 区分超时）
    virtual bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) = 0;
    // 20261010 ZJH 读当前轴位（拍照时记下，像素 → 平台要用）
    virtual bool currentAxis(align::Axis3* pOut, QString* pErr) = 0;
    // 20261014 ZJH Q11a-T1 驱动自述（缺省：种类不详、停不住——用例里的假运动不用改；真实现转交实轴驱动或自己报）
    virtual AsmDriveInfo driveInfo() const { return AsmDriveInfo{}; }
};

// 20261011 ZJH Q4 实轴驱动：1–4 根实轴（mm；XYθ 的 D、θXY 的 θ 为度），轴序见 align::stageAxisName
class IAsmAxisDrive {
public:
    virtual ~IAsmAxisDrive() = default;  // 20261031 ZJH 虚析构：经接口指针删除实现时能完整析构
    // 20261011 ZJH 实轴根数
    virtual int axisCount() const = 0;
    // 20261011 ZJH 下发实轴目标并阻塞到到位：轴数要等于 axisCount()；失败语义同 IAsmMotion::moveAbsolute
    virtual bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) = 0;
    // 20261011 ZJH 读当前实轴
    virtual bool readAxes(align::AxisVec* pOut, QString* pErr) = 0;
    // 20261014 ZJH Q11a-T1 驱动自述（纯虚：每种驱动都要如实说停得住吗——标定走位被停时的说法靠它）
    virtual AsmDriveInfo driveInfo() const = 0;
};

}   // namespace quartz::assembly
