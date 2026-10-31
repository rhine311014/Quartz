#pragma once
// 20261011 ZJH Q2a-T1 计算链五步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3）：
//   像素→世界 → 补偿 → 对位求解 → 超限与精度判定 → 运动输出。都是纯函数（只读输入、写输出），主干的五个工步节点、
//   闭环对位、复检、重放都调这同一套；computeAssembly 是五步的组合（Q1 的用例与性能闸门照用）。
// 数据在步与步之间用结构体传：点号升序、目标对象等长；a0（输出基准轴位）显式放在世界点里（Q1 是隐式取「最后一个对象」）。
#include "AsmCompute.h"   // AsmPointIn、AsmComputeIn、AsmComputeOut、AsmErr
#include "AsmCalibCore.h"  // 20261011 ZJH Q2a-T5 本轮上下文里的标定走位与求解结果
#include "AsmPick.h"      // 20261013 ZJH Q9c-T3 本轮上下文里的料坐标系与示教
#include "AlignIterate.h"  // align::AlignPrecision
#include "AlignSpecialOffset.h"  // align::EightShapeParam
#include <QString>
#include <QVector>
#include <vector>

namespace quartz::assembly {

// 20261011 ZJH 像素→世界的输出：每个点的对象 / 目标平台坐标（目标已做目标轴修正）
struct AsmWorldPoints {
    QVector<int>                 vecPoints;    // 点号（升序）
    QStringList                  lstObjPos;    // 对象拍照位置名（报错点名用，与点号同序）
    QStringList                  lstTarPos;    // 目标拍照位置名
    std::vector<align::CoordPos> vecObj;       // 对象平台坐标（补偿前）
    std::vector<align::CoordPos> vecTar;       // 目标平台坐标（已做目标轴修正：目标不随平台）
    std::vector<align::Axis3>    vecObjAxis;   // 对象拍照轴位
    align::Axis3                 a0;           // 输出基准轴位 = 对象拍照轴位（一次拍全部对象，取最后一个点的）
    align::PlatformParam         plat;         // 平台
};

// 20261011 ZJH 补偿设置（Q2a-T2 全变体，设计 §3.2）。补偿量 = 当前组 + 基础补偿，经方向开关（先逐轴取反、后 XY 对调）合成：
//   N = 2…5 照 BV applyOffsetCompensation（逐位相同，补过的点角度清 0）；N = 1 / 6…8 用装配自己的同口径实现（角度保留，单点求解要用）；
//   目标补偿 = 求解前目标点在平台坐标系里整体平移 vTarget（对象最后落在「目标 + vTarget」）；八字只收 N = 2（照 BV）
struct AsmCompSettings {
    align::OffsetEntry          cur;                                         // 当前补偿组的量（mm / °）
    align::OffsetEntry          base;                                        // 基础补偿（与组号无关，叠加）
    align::OffsetDirectionFlags flags;                                       // 方向开关：X / Y / D 取反、XY 对调
    align::OffsetCoordType      eCoord = align::OffsetCoordType::MarkCoord;  // 坐标系：Mark / 平台 / 混合（对角 3 / 4 只收 N = 2）
    align::ProductSizeInfo      size;                                        // 对角补偿用的产品尺寸（只 N = 2）
    int                         nPositionMode = 0;                           // 对角模式 0 / 1（只 N = 2）
    bool                        bTargetComp = false;                         // 目标补偿开关
    align::Vec2                 vTarget;                                     // 目标补偿：目标点整体平移量（平台坐标系 mm）
    align::EightShapeParam      eight;                                       // 八字（只 N = 2）
    // 20261012 ZJH Q7 ⑥ EWMA 偏置（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）：开着时目标整体做「−B」——
    // 绕目标点质心转 −B_θ、再平移 −B_xy（主点、辅助点、角度一起），对象最后落在「理想 − B」。B 是「实际 − 理想」的估计（平台坐标系、BV 标准方向）
    bool                        bBias = false;                               // 加不加偏置（补偿节点开关开、且调用方要加：复检不加，裁定 Q7-R1）
    align::Pose                 poseBias;                                    // B（mm / °）
};

// 20261011 ZJH 补偿的输出
struct AsmCompensated {
    std::vector<align::CoordPos> vecObj;   // 补偿后的对象点
    std::vector<align::CoordPos> vecTar;   // 补偿后的目标点（目标补偿关时与输入相同）
    align::OffsetEntry           used;     // 实际加上的补偿量（界面与重放显示用）
    align::Pose                  poseBiasUsed;   // 20261012 ZJH Q7：这一次加上的 EWMA 偏置（没加 = 零）
};

// 20261011 ZJH 求解设置
struct AsmSolveSettings {
    int nMethod = 0;   // 求解方法：0 自动（按点数：1 单点 + 角度、2…5 solveAlign、6…8 刚体）
};

// 20261011 ZJH 求解的输出（原始量，未乘轴向）
struct AsmSolved {
    align::Pose poseProduct;    // 产品偏差（原始）
    align::Pose posePlatform;   // 平台偏差（原始）
    int         nBranch = -1;   // 求解分支（solveAlign 的 SolveBranch 整数值；N = 1 几何、N ≥ 6 最优化）
    int         nPoints = 0;    // 点数 N
};

// 20261011 ZJH 判定设置
struct AsmJudgeSettings {
    align::AxisMoveLimit  limit;   // 超限（判 C，有符号、严格不等）
    align::AlignPrecision prec;    // 精度（判产品偏差 P 与平台偏差 C 的绝对值；nMaxTimes 不用）
};

// 20261011 ZJH 判定的输出
struct AsmJudged {
    align::AlignOutputs out;              // P / C / O / A（与运动输出那一步同一次换算）
    bool                bOverrun = false;  // 超限
    bool                bPrecOk = false;   // 已在精度内（不用再动）
};

// 20261011 ZJH Q2a-T3 本轮上下文：计算段五个工步之间传的结构体（按轮次存在运行时里，一轮结束清掉）。
// 不走结果表：结构体里有辅助点、轴位等，装箱拆箱既慢又容易丢精度；结果表里另写给人看的字段
struct AsmRound {
    bool           bWorld = false;    // 像素→世界算过
    AsmWorldPoints world;             // 世界点
    bool           bComp = false;     // 补偿算过
    AsmCompensated comp;              // 补偿后的点
    bool           bSolved = false;   // 求解算过
    AsmSolved      solved;            // 求解结果
    bool           bJudged = false;   // 判定算过
    AsmJudged      judged;            // 判定结果（含 P / C / O / A）
    // 20261011 ZJH Q2a-T5 标定段三个工步之间传的
    bool                       bCalibWalked = false;   // 标定走位走完
    AsmCalibWalk               calibWalk;              // 走位记录（各相机的像点与轴位）
    bool                       bCalibSolved = false;   // 标定求解算完
    QVector<AsmCalibCamResult> vecCalib;               // 各相机的求解结果
    // 20261013 ZJH Q9c-T3 拾取段：拾取求解用的料坐标系与那一槽示教（重放从它们起算）
    bool          bPicked = false;   // 拾取求解算过（动作 8）
    AsmPickFrame  pickFrame;         // 此刻的料坐标系
    AsmPickTeach  pickTeach;         // 用的那一槽示教
    align::Axis3  pickAxisShot;      // 拍料时的轴位（实轴增量的起点）
    int           nPickSlot = 0;     // 用的槽
};

// 20261011 ZJH ① 像素→世界：形状与点号配对、标定有效、定位成功逐点核对（点名第一处），平台只收 XYD
AsmErr asmPixelToWorld(const AsmComputeIn& in, AsmWorldPoints* pOut, QString* pDetail);
// 20261011 ZJH ② 补偿：对对象点（与可选的目标点）加补偿量
AsmErr asmCompensate(const AsmWorldPoints& world, const AsmCompSettings& set, AsmCompensated* pOut, QString* pDetail);
// 20261011 ZJH ③ 对位求解：按点数选方法
AsmErr asmSolve(const AsmWorldPoints& world, const AsmCompensated& comp, const AsmSolveSettings& set, AsmSolved* pOut, QString* pDetail);
// 20261011 ZJH ④ 超限与精度判定：computeAlignOutputs 得 C → 超限；|P|、|C| ≤ 精度 → 已到位
AsmErr asmJudge(const AsmWorldPoints& world, const AsmSolved& solved, const AsmJudgeSettings& set, AsmJudged* pOut, QString* pDetail);
// 20261011 ZJH ⑤ 运动输出：computeAlignOutputs → A（绝对目标轴位）、O、增量 A − a0（虚拟 XYD；实轴见 asmStageOut，机械手在 Q9）
AsmErr asmMotionOut(const AsmWorldPoints& world, const AsmSolved& solved, align::AlignOutputs* pOut, QString* pDetail);

// 20261011 ZJH Q4-T4 运控平台的实轴输出（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.3）
struct AsmStageOut {
    align::StageParam stage;    // 物理平台（轴数、轴名）
    align::AxisVec    target;   // 实轴目标 = IK(A)
    align::AxisVec    inc;      // 实轴增量 = IK(A) − IK(a0)（两次逆解相减；XYθ 时就是 A − a0）
};
// 20261011 ZJH 由虚拟 A 与 a0 算实轴目标与增量。逆解失败（UVW 转角超出允许）→ AsmErr::OverRun（判 NG，裁定 Q4-R5），pDetail 点名；
// 其它失败 → ComputeFailed
AsmErr asmStageOut(const align::StageParam& stage, const align::Axis3& axisA, const align::Axis3& a0, AsmStageOut* pOut, QString* pDetail);

// 20261012 ZJH Q4 评审 B-11：闭环对位回复给 PLC 的轴位（虚拟 A 与实轴目标）
struct AsmLoopReplyAxes {
    align::Axis3 axis;              // 回复的虚拟轴位
    AsmStageOut  stage;             // 实轴目标（bHasStage 真时有效）
    bool         bHasStage = false;  // 有实轴目标
    bool         bFellBack = false;  // 收敛在允许转角边上：退回了最后一次下发的目标
};
// 参数: axisLast - 最后一次算出的目标 A；bConverged - 闭环收敛了；bHaveSent / axisSent - 下发过没有、最后一次下发的目标
AsmLoopReplyAxes asmLoopReplyAxes(const align::StageParam& stage, const align::Axis3& axisLast, bool bConverged, bool bHaveSent, const align::Axis3& axisSent);

}   // namespace quartz::assembly
