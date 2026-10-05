#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位求解（S-SOL-01、S-SOL-02、S-SOL-03）。
//
// 规格：02 §2.7（对位求解）、10 §3.5（S-SOL）。源码：BAT:38580-40866（位姿与分派）、BAT:41303-41610（几何法与平台变换）。
// 输入是「对象拍照轴位下的旋转中心」坐标系里的对象点与目标点（像素 → 平台、目标轴修正、补偿都已做完）。
// 输出两个偏差：产品偏差（目标 − 对象）与平台偏差（平台该怎么动），角度都规范到 [−180°, 180°)（S-NUM-07）。
//
// P1 范围：1v1 与 2v2 全部九种方式（都走几何法，02 §2.7.2 分支 E），平台只接 XYD。
//   3v3 / 4v4 / 5v5、最优化、权重、自选点归 P2：枚举有值，分支选择表照实现，solveAlign 遇到返回 NotSupported。
//   2v2 方式 7/8：求解本身与方式 0 同式，但 BV 在求解前一定先做「辅助点重构」改写主点（02 §2.5.4）。
//   裁定（期次冲突）：10 §1.2 把 2v2 九种全列为 P1，S-PIX-09 却把重构排在 P2，两条一拼会让方式 7/8 静默按方式 0
//   求解、PLC 收到与 BV 不同的偏差。本库把 2v2 重构（restructPoints）提前到 P1；4v4 / 5v5 的重构仍归 P2。
// 必须照抄的怪行为（10 §4.8）：
//   K-03 求解用位姿（弧度相加除 2，这里 1v1/2v2 只有单线角）与补偿用位姿是两套函数，本文件只放求解用的一套；
//   K-06 移动类型为 XY 时连产品偏差角也清零（影响精度判定）。
// 已登记的【修】：
//   BV 几何分支不检查位姿函数返回值，2v2 方式 5/6 辅助线平行时角度是未初始化值（UB）→ 本库返回 Singular；
//   X-02 对位后对象理论点的角度 BV 写错变量（未初始化），本库按意图 = 原角 + θ（只影响显示）。
// ============================================================================
#include "AlignTypes.h"  // CoordPos、Pose、AlignSolveParam、PlatformType、AlignStatus
#include <vector>        // std::vector：对象点、目标点、开放表

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 工位形态与点对数（S-SOL-01「只有与每侧位置数匹配的 NvsN 生效」）
// ---------------------------------------------------------------------------

// 20261005 ZJH 对位用的工位形态：位置数 N 与目标 / 对象相机是否分离 S
struct AlignLayout {
    int nMarkNum = 2;        // 20261005 ZJH 位置数 N（缺省测试配置 N=2，10 §0.3）
    bool bSeparate = false;  // 20261005 ZJH 目标 / 对象相机分离（分离时对象占前半、目标占后半）
};

// 20261005 ZJH 每侧点数（几 v 几）：分离 N=2/4/6/8/10 → 1..5；不分离 N=1..5 → 1..5；其余组合 → 0（BV 分派 default 返回 FALSE）
int alignPairCount(const AlignLayout& layout);

// 20261005 ZJH 过 a0、a1 的直线与过 b0、b1 的直线求交（BV sfInterSectLineLine，实现在二进制里）。
// 任一条线退化（两点重合）或两线平行（|sin 夹角| ≤ 1e-12，判据为推断值）返回 false 且不写 *pOut
bool intersectLines(const Vec2& a0, const Vec2& a1, const Vec2& b0, const Vec2& b1, Vec2* pOut);

// ---------------------------------------------------------------------------
// 20261005 ZJH 求解用的产品位姿（GetAlignProductPosAngle_*，BAT:38580-40193；02 §2.7.1）
// ---------------------------------------------------------------------------

// 20261005 ZJH 由一侧的点（对象或目标，下标从 0 起、至少 alignPairCount 个）求产品位姿 (v, θ)：
//   1v1：v = P0，θ = 0；
//   2v2 方式 0/7/8：v = (P0+P1)/2，θ = ∠(P0→P1)（方式 7/8 的 P0、P1 必须是 restructPoints 改写后的主点）；
//   方式 1/2：v = P0 / P1，θ 同上；
//   方式 3：v = P0，θ = ∠(P1.aux0→P1.aux1)；方式 4：v = P1，θ = ∠(P0.aux0→P0.aux1)；
//   方式 5/6：v = 直线(P0.aux0,P0.aux1) ∩ 直线(P1.aux0,P1.aux1)，θ = 线 0 / 线 1 的角。
// 角度值域 (−180°, 180°]（scLine::GetRotation 口径），不规范化。
// 返回: Ok；InvalidArgument（输出空、点数不足、形态无效、2v2 方式值非法）；NotSupported（3v3 及以上，P2）；
//       Singular（方式 5/6 两条辅助线平行或退化）
AlignStatus alignProductPose(const std::vector<CoordPos>& vecPoints, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose);

// ---------------------------------------------------------------------------
// 20261005 ZJH 辅助点重构（02 §2.5.4；S-PIX-09 的 2v2 部分，按上面的裁定提前到 P1）
// ---------------------------------------------------------------------------

// 20261005 ZJH 是否需要重构（IsTargetReConstruct BAT:20863-20927 与 IsObjectReConstruct BAT:23633-23700，两者条件相同）：
//   2v2（不分离 N=2 / 分离 N=4）且方式 7/8；4v4（不分离 N=4 / 分离 N=8）且方式 1/3/9/11；分离 N=10 且 5v5 方式 2/4。
//   形态无效时为 false（BV 三个条件都不成立）
bool isRestructRequired(const AlignLayout& layout, const AlignSolveParam& param);

// 20261005 ZJH 一侧点的辅助点重构（ExeTargetPlatformPosRestruct_2VS2 BAT:20054-20217、ExeObjectPlatformPosRestruct_2VS2
// BAT:22798-22967，两份逐行同构）。2v2 规则：
//   θ = SN90(∠(P0→P1))，|θ| < 45° 视为公共边水平：公共边 L0 过 aux0(P0)、aux0(P1)，侧边用 aux1；否则 aux0 / aux1 互换。
//   L1 过 侧边点(P0) 与【方式 7：主点 P0｜方式 8：侧边点(P0) 在 L0 上的垂足】；L2 对 P1 同理。
//   P0 ← L0 ∩ L1，P1 ← L0 ∩ L2；三条线都用改写前的主点构造（BV 先建线再覆盖）。
//   只改主点位置（角度、辅助点不动）；某个交点求不出（平行、线退化）该点保持原值、不报错——BV 2v2 重构恒返回 TRUE，
//   所以对位错误码 −6 / −9 在 2v2 下永不出现。对象版判方向读的是成员 m_ObjectMarkPlatformPos 而不是入参（BAT:22833），
//   但 BV 全部五处调用传的正是这个成员，二者等价。
// 调用时机（BV Case1 / Case2）：对象侧在「像素→平台」之后、补偿之前（BAT:33295、34190）；目标侧在目标轴修正之后、
// 目标补偿之前（BAT:33674、34606）。不需要重构时原样返回 Ok，引擎可以无条件调用。补偿之后不能再调：平台坐标系补偿
// 会把方式 7/8 的辅助点清 0（AlignOffset 头注）。
// 参数: pvecPoints - 输入输出：一侧的点（下标 0 起，对象或目标各自从 0 排）；layout - 形态；param - 取 2v2/4v4/5v5 方式
// 返回: Ok（含无需重构、交点求不出保持原值）；InvalidArgument（输出空、2v2 时点数不足 2）；NotSupported（4v4 / 5v5 的重构，P2）
AlignStatus restructPoints(std::vector<CoordPos>* pvecPoints, const AlignLayout& layout, const AlignSolveParam& param);

// ---------------------------------------------------------------------------
// 20261005 ZJH 算法分支（02 §2.7.2 表，BAT:40335-40726）
// ---------------------------------------------------------------------------

// 20261005 ZJH 求解算法分支（表中 A–E）
enum class SolveBranch : int {
    Invalid = -1,         // 20261005 ZJH 形态无效（点对数为 0）
    Optimize = 0,         // 20261005 ZJH A 最优化：3v3=0；4v4=0/1；5v5=0
    OptimizeWeight4 = 1,  // 20261005 ZJH B 4 点最优化 + 权重：4v4=8/9
    OptimizeWeight5 = 2,  // 20261005 ZJH C 5 点最优化 + 权重：5v5=1/2
    GeometryWeight = 3,   // 20261005 ZJH D 几何 + 权重：4v4=10/11；5v5=3/4
    Geometry = 4,         // 20261005 ZJH E 几何：1v1、2v2 全部、3v3 1-3、4v4 2-7/12、5v5 5
};

// 20261005 ZJH 按形态与对位方式选分支（纯查表，P2 的分支也给出）
SolveBranch selectSolveBranch(const AlignLayout& layout, const AlignSolveParam& param);

// 20261005 ZJH 对位方式开放表回退（07-R-28，DlgKindAlignSetting_AlignParam 装载逻辑）：
//   nCurrent 在表内且开放 → 原值；在表内但被关闭 → 表中第一个开放项的下标；全部关闭、或 nCurrent 不在表内 → 原值。
// 参数: nCurrent - 品种保存的方式枚举值；vecOpen - 开放表（下标 = 枚举值）
int resolveOpenAlignMode(int nCurrent, const std::vector<bool>& vecOpen);

// ---------------------------------------------------------------------------
// 20261005 ZJH 几何法（GetAlginOffset_Geometry，BAT:41303-41517；S-SOL-02、S-SOL-03）
// ---------------------------------------------------------------------------

// 20261005 ZJH 垂直模式（S-SOL-03）：Minus90 → SN(SN(θ_T) − 90°)；Plus90 → SN(SN(θ_T) + 90°)；其它值不变。
// BV 只看模式值、不看 m_bAlignAngleVertical 开关（开关判断被注释掉了）。例：10° → −80 / 100 / 10；−100° 模式 0 → 170；90° 模式 1 → −180
double applyVerticalMode(double dTargetDeg, VerticalMode eMode);

// 20261005 ZJH 几何法（纯查表，02 §2.7.3 表全部平台都给出；P1 的 solveAlign 只放行 XYD）：
//   先按垂直模式改目标角；Δθp = SN(θ_T − θ_O)，ΔXYp = T − O；移动类型 XY 时 Δθp ← 0（K-06）；
//   XYD 类（含 UVW、XD、YD、XDPY…）：θ = Δθp，XY = T − R(θ)O；
//   XYPD 非内部基准：θ = −Δθp，XY = R(θ)T − O；XYPD 内部基准：Δθp ← 0、θ = 0、XY = T − O；
//   XY / X / Y：θ = Δθp（无 D 轴也照填），XY = T − O。
// 输出的两个角都再过一次 SN（BAT:40729-40742）。
// 参数: poseObject / poseTarget - 对象 / 目标产品位姿；param - 取移动类型与垂直模式；eType - 平台类型；
//       bInnerAlignBench - 内部基准对位（只影响 XYPD）；pProduct / pPlatform - 输出产品偏差 / 平台偏差
// 返回: Ok；InvalidArgument（输出空）
AlignStatus solveGeometry(const Pose& poseObject, const Pose& poseTarget, const AlignSolveParam& param, PlatformType eType,
                          bool bInnerAlignBench, Pose* pProduct, Pose* pPlatform);

// ---------------------------------------------------------------------------
// 20261005 ZJH 求解入口（GetAlginOffset，BAT:40302-40866）
// ---------------------------------------------------------------------------

// 20261005 ZJH 一次求解的结果
struct AlignSolveResult {
    Pose poseProduct;   // 20261005 ZJH 产品偏差（目标 − 对象），角度 ∈ [−180, 180)
    Pose posePlatform;  // 20261005 ZJH 平台偏差（平台应移动量，平台坐标系），角度 ∈ [−180, 180)
    Pose poseObject;    // 20261005 ZJH 对象产品位姿（BV m_ObjectBasePos，界面显示用）
    Pose poseTarget;    // 20261005 ZJH 目标产品位姿（BV m_TargetBasePos，垂直模式修正之前）
};

// 20261005 ZJH 求解：选分支 → 两侧位姿 → 几何法。2v2 方式 7/8 的两侧输入必须已经过 restructPoints（本函数不重构：
// 对象侧在 BV 里是补偿之前重构的，补偿后再重构会用到被清 0 的辅助点）。
// 参数: vecObject - 对象点（下标 0 起，至少 alignPairCount 个；分离时就是前半那几个）；
//       vecTarget - 目标点（同上；分离时调用方把后半那几个从 0 起排好，BV Case2 即如此组装）；
//       layout / param / eType / bInnerAlignBench - 见上；pResult - 输出
// 返回: Ok；InvalidArgument（输出空、点数不足、形态无效、方式值非法）；
//       NotSupported（非 XYD 平台；3v3 及以上；非几何分支——均为 P2/P6）；Singular（位姿求不出，【修】）
AlignStatus solveAlign(const std::vector<CoordPos>& vecObject, const std::vector<CoordPos>& vecTarget, const AlignLayout& layout,
                       const AlignSolveParam& param, PlatformType eType, bool bInnerAlignBench, AlignSolveResult* pResult);

// ---------------------------------------------------------------------------
// 20261005 ZJH 对位后的理论点（BAT:40745-40860，02 §2.7.8；界面画图与 XYPD 下一轮用）
// ---------------------------------------------------------------------------

// 20261005 ZJH 对象点按平台偏差变换（PlatformTransformRotateShiftObject）：
//   XYPD / XY / X / Y：只平移 p' = p + XY，角度不变；其它：p' = R(θ)p + XY，角度 + θ（X-02【修】：BV 写错变量）。
//   主点与 4 个辅助点同样处理
std::vector<CoordPos> alignedObjectPoints(const std::vector<CoordPos>& vecObject, const Pose& posePlatform, PlatformType eType);

// 20261005 ZJH 目标点按平台偏差变换（PlatformTransformRotateShiftTarget）：XYPD：p' = R(θ)p、角度 + θ；其它：不变
std::vector<CoordPos> alignedTargetPoints(const std::vector<CoordPos>& vecTarget, const Pose& posePlatform, PlatformType eType);

}  // namespace quartz::align
