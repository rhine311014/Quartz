#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位求解（S-SOL-01、S-SOL-02、S-SOL-03）。
// 20261006 ZJH P2-1 扩展：3v3 / 4v4 / 5v5 全部方式（S-SOL-01 余下部分）、最优化法（S-SOL-04）、权重合成（S-SOL-05）、
//                      自选点（S-SOL-06，解码在 AlignCustomPoint）、4v4 / 5v5 辅助点重构（S-PIX-09 余下部分）。
//
// 规格：02 §2.7（对位求解）、02 §2.5.4（重构）、10 §3.5（S-SOL）。源码：BAT:38580-40866（位姿与分派）、
//       BAT:40868-41299（最优化与最优化+权重）、BAT:41303-41610（几何法与平台变换）、BAT:20054-23700（重构）。
// 输入是「对象拍照轴位下的旋转中心」坐标系里的对象点与目标点（像素 → 平台、目标轴修正、补偿都已做完）。
// 输出两个偏差：产品偏差（目标 − 对象）与平台偏差（平台该怎么动），角度都规范到 [−180°, 180°)（S-NUM-07）。
//
// 分支（02 §2.7.2，selectSolveBranch）：
//   A 最优化：3v3=0；4v4=0/1；5v5=0 → 产品偏差 = 以对象质心为中心的刚体最小二乘，平台偏差 = 以原点为中心（AlignRigid）；
//   B 4 点最优化 + 权重：4v4=8/9；C 5 点最优化 + 权重：5v5=1/2（去掉圆相机那点、剩 4 点做最优化）；
//   D 几何 + 权重：4v4=10/11；5v5=3/4（基础解 = 几何法、位姿不带辅助）；
//   E 几何：1v1、2v2 全部、3v3 1-3、4v4 2-7/12、5v5 5。
//   权重（B/C/D，S-SOL-05）：权重解由圆心位姿（bAuxiliary=true）几何法得出；角度只取基础解、只混合 XY；
//   权重平台 XY 先按基础解的平台角做平台变换（XYD 类 T_w − R(θ_b)O_w）再与基础平台 XY 按 (1−w)、w 混合。
// 平台只接 XYD（XYPD 的两次求解、XY 类、UVW 归 P6；最优化的 XYPD 两步法在 solveOptimizePoints 里已按源码写好，
// 由 solveAlign 的平台闸门挡住）。
// 必须照抄的怪行为（10 §4.8）：
//   K-03 求解用位姿（弧度相加除 2，不做圆周平均）与补偿用位姿（1.1 倍取向）是两套函数，本文件只放求解用的一套；
//   K-06 移动类型为 XY 时连产品偏差角也清零（影响精度判定；最优化路径同样）；
//   K-14 自选点位置下标在追加重构点之前检查（AlignCustomPoint）；
//   5v5 方式 2/4 重构把四个交点依次写进槽 0..3、槽 4 保持，圆不在位置 4 时槽位语义与求位姿 / 最优化所取的点错位（照抄）。
// 已登记的【修】（BV 不检查位姿函数返回值，求不出时用的是未初始化 / 缺省值）：
//   2v2 方式 5/6 辅助线平行、4v4 / 5v5 矩形中线求交失败、权重分支的位姿求不出、圆位置越界 → 本库返回 Singular / InvalidArgument；
//   X-02 对位后对象理论点的角度 BV 写错变量（未初始化），本库按意图 = 原角 + θ（只影响显示）；
//   X-01 5v5 最优化+权重 + XYPD 按位置数遍历 4 个点的容器越界崩溃 → solveOptimizePoints 按实际点数遍历。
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

// 20261006 ZJH 由一侧的点求产品位姿 (v, θ)（02 §2.7.1 表全部方式）。「avg」= 两条线角（scLine::GetRotation，度）相加除 2 再 SN，
// 不做圆周平均（K-03：两条线角分别在 ±180° 两侧时会平均成 0° 附近，照抄）。4 点布局 CH0 左上、CH1 右上、CH2 左下、CH3 右下。
//   1v1：v = P0，θ = 0；2v2：见下方 P1 重载的说明（bAuxiliary 不影响）；
//   3v3 方式 0/1/2/3：v = 质心 / P0 / P1 / P2，θ = avg(∠01, ∠02)；
//   4v4 方式 0–3：v = 直线(mid01, mid23) ∩ 直线(mid02, mid13)，θ = |P0P1|>|P0P2| ? avg(01,23) : avg(13,02)；
//   4v4 方式 8–11：bAuxiliary=false 同上；true 时 v = 圆相机 k（nCirclePos，越界按 0）的 aux2（圆心），
//     θ：k=0 avg(01,02)、1 avg(01,13)、2 avg(23,02)、3 avg(23,13)；
//   4v4 方式 4/5/6/7：v = P0/P1/P2/P3，θ = avg(01,02) / avg(01,13) / avg(02,23) / avg(13,23)；
//   4v4 方式 12、5v5 方式 5：自选点（customCenterAndAngle，bTargetSide 选目标或对象的启用表与下标）；
//   5v5 方式 0：BV 空分支，返回 Ok **不写输出**（求解里这一支走最优化、不调本函数）；
//   5v5 方式 1–4：圆位置 k ∈ 0..4（否则失败）；去掉 k 后其余四点按下标升序为 TL/TR/BL/BR，
//     bAuxiliary=false：v = 该矩形中线交点；true：v = 圆相机 k 的**主点**；θ 都按该矩形「长边取两条对边平均」的规则。
// 参数: vecPoints - 一侧的点（下标 0 起，至少 alignPairCount 个）；layout - 形态；param - 各 NvsN 方式、圆位置、自选点；
//       bAuxiliary - 取权重点（圆）位姿；bTargetSide - 目标侧（只影响自选点）；pPose - 输出
// 返回: Ok；InvalidArgument（输出空、点数不足、形态无效、方式值非法、5v5 圆位置越界、自选点解码失败）；
//       Singular（辅助线 / 中线平行或退化，求交失败）
AlignStatus alignProductPose(const std::vector<CoordPos>& vecPoints, const AlignLayout& layout, const AlignSolveParam& param, bool bAuxiliary,
                             bool bTargetSide, Pose* pPose);

// 20261005 ZJH P1 重载（1v1 / 2v2 用）：等价于 param 只设 e2v2、bAuxiliary=false、bTargetSide=false 的完整重载。2v2：
//   方式 0/7/8：v = (P0+P1)/2，θ = ∠(P0→P1)（方式 7/8 的 P0、P1 必须是 restructPoints 改写后的主点）；
//   方式 1/2：v = P0 / P1，θ 同上；
//   方式 3：v = P0，θ = ∠(P1.aux0→P1.aux1)；方式 4：v = P1，θ = ∠(P0.aux0→P0.aux1)；
//   方式 5/6：v = 直线(P0.aux0,P0.aux1) ∩ 直线(P1.aux0,P1.aux1)，θ = 线 0 / 线 1 的角。
// 角度值域 (−180°, 180°]（scLine::GetRotation 口径），不规范化。3v3 起按缺省方式（全 0）求。
// 返回: 同完整重载
AlignStatus alignProductPose(const std::vector<CoordPos>& vecPoints, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose);

// ---------------------------------------------------------------------------
// 20261005 ZJH 辅助点重构（02 §2.5.4；S-PIX-09）
// ---------------------------------------------------------------------------

// 20261005 ZJH 是否需要重构（IsTargetReConstruct BAT:20863-20927 与 IsObjectReConstruct BAT:23633-23700，两者条件相同）：
//   2v2（不分离 N=2 / 分离 N=4）且方式 7/8；4v4（不分离 N=4 / 分离 N=8）且方式 1/3/9/11；分离 N=10 且 5v5 方式 2/4。
//   形态无效时为 false（BV 三个条件都不成立）
bool isRestructRequired(const AlignLayout& layout, const AlignSolveParam& param);

// 20261005 ZJH 一侧点的辅助点重构（目标 Exe*Restruct BAT:20054-20837、对象 BAT:22798-23610，两份逐行同构）。
// 2v2 规则（ExeTargetPlatformPosRestruct_2VS2 BAT:20054-20217）：
//   θ = SN90(∠(P0→P1))，|θ| < 45° 视为公共边水平：公共边 L0 过 aux0(P0)、aux0(P1)，侧边用 aux1；否则 aux0 / aux1 互换。
//   L1 过 侧边点(P0) 与【方式 7：主点 P0｜方式 8：侧边点(P0) 在 L0 上的垂足】；L2 对 P1 同理。
//   P0 ← L0 ∩ L1，P1 ← L0 ∩ L2；三条线都用改写前的主点构造（BV 先建线再覆盖）。
// 20261006 ZJH 4v4 规则（_4VS4 BAT:20219-20406；布局 0 1 / 2 3）：上边 L0 = aux0(P0)–aux0(P1)、右边 L1 = aux1(P1)–aux1(P3)、
//   下边 L2 = aux0(P2)–aux0(P3)、左边 L3 = aux1(P0)–aux1(P2)；P0←L0∩L3、P1←L0∩L1、P2←L2∩L3、P3←L2∩L1。
//   位置虚拟（nPositionVirtualMode ≥ 0 且分离 N=8）改为把辅助点投影到已知边上：模式 0：P0←aux1(P0)⊥L0、P1←aux1(P1)⊥L0；
//   1：P2←aux1(P2)⊥L2、P3←aux1(P3)⊥L2；2：P0←aux0(P0)⊥L3、P2←aux0(P2)⊥L3；3：P1←aux0(P1)⊥L1、P3←aux0(P3)⊥L1；
//   其它模式值 BV 返回 FALSE（对位报 −9 / −6）。
// 20261006 ZJH 5v5 规则（_5VS5 BAT:20408-20837，只在分离 N=10）：圆位置 k 之外的四点按下标升序记 a b / c d，同 4v4 建四条边，
//   四个交点**依次写入槽 0..3**、槽 4 保持（重构后槽位语义变成矩形 TL/TR/BL/BR，照抄）；k 不在 0..4 时什么都不做。
// 只改主点位置（角度、辅助点不动）；交点 / 垂足求不出（平行、线退化）该点保持原值、不报错（BV 2v2 / 4v4 / 5v5 重构恒返回 TRUE，
//   只有位置虚拟模式非法时 FALSE）。2v2 对象版判方向读的是成员 m_ObjectMarkPlatformPos 而不是入参（BAT:22833），
//   但 BV 全部五处调用传的正是这个成员，二者等价。
// 20261006 ZJH D-122【修】（P2-1 评审 3）：BV 线退化（两辅助点重合）时 scLine::SetFromStartEnd 返回 false、直线保持缺省
//   （过原点沿 x 轴），照样求交写进垃圾值；本库保持原值，并经 pnUnresolved 报出保持原值的槽数（调用方据此记日志）。
// 调用时机（BV Case1 / Case2）：对象侧在「像素→平台」之后、补偿之前（BAT:33295、34190）；目标侧在目标轴修正之后、
// 目标补偿之前（BAT:33674、34606）。不需要重构时原样返回 Ok，引擎可以无条件调用。补偿之后不能再调：平台坐标系补偿
// 会把方式 7/8 的辅助点清 0（AlignOffset 头注）。
// 参数: pvecPoints - 输入输出：一侧的点（下标 0 起，对象或目标各自从 0 排）；layout - 形态；param - 取 2v2/4v4/5v5 方式与圆位置；
//       nPositionVirtualMode - 该侧位置虚拟模式（−1 = 未启用；BV 条件「该侧位置虚拟开 ∧ 总开关开 ∧ N=8」由调用方折成这个值）；
//       pnUnresolved - 可空，输出交点 / 垂足求不出、保持原值的槽数（20261006 ZJH D-122；不需要重构或失败时为 0）
// 返回: Ok（含无需重构、交点求不出保持原值）；InvalidArgument（输出空、点数不足、位置虚拟模式非法）
AlignStatus restructPoints(std::vector<CoordPos>* pvecPoints, const AlignLayout& layout, const AlignSolveParam& param,
                           int nPositionVirtualMode = -1, int* pnUnresolved = nullptr);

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

// 20261005 ZJH 按形态与对位方式选分支（纯查表）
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

// 20261005 ZJH 几何法（纯查表，02 §2.7.3 表全部平台都给出；solveAlign 只放行 XYD）：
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
// 20261006 ZJH 最优化法（GetAlginOffset_Optimize BAT:41155-41299、_Optimize_Weight BAT:40868-41153；S-SOL-04）
// ---------------------------------------------------------------------------

// 20261006 ZJH 最优化法的平台分派（不应用垂直模式，S-SOL-03）：
//   产品偏差 = rigidTransformProduct(对象 → 目标)（以对象质心为旋转中心）；
//   XYPD 且移动类型非 XY：θd = rigidTransform(目标 → 对象, 原点).θ，T' = R(θd)T，(X, Y) = rigidTransform(对象 → T', 原点) 的平移，
//     平台 = (X, Y, θd)（两步顺序不能换）；
//   其它平台、移动类型非 XY：平台 = rigidTransform(对象 → 目标, 原点)；
//   移动类型 XY（K-06）：产品偏差角 ← 0，平台 = 产品偏差（XY 是以质心为中心的那个平移）。
// 输出角未规范化（atan2 口径 (−180,180]），由 solveAlign 出口统一 SN。
// 参数: vecObj / vecTar - 主点（个数相同且 ≥ 2）；eMove / eType / eMethod - 移动类型、平台类型、刚体方法；pProduct / pPlatform - 输出
// 返回: Ok；InvalidArgument（输出空、点数非法、方法值非法）；Singular / NonFinite（刚体最小二乘退化）
AlignStatus solveOptimizePoints(const std::vector<Vec2>& vecObj, const std::vector<Vec2>& vecTar, AlignMoveType eMove, PlatformType eType,
                                RigidMethod eMethod, Pose* pProduct, Pose* pPlatform);

// 20261006 ZJH 权重解的平台变换（PlatformTransform BAT:41593-41610，平移量传 (0,0)）后求权重平台 XY：
//   XYD 类：T_w − R(θ_b)O_w；XYPD：R(θ_b)T_w − O_w；XY / X / Y：T_w − O_w
Vec2 weightPlatformXY(const Pose& poseObjectWeight, const Pose& poseTargetWeight, double dBasePlatformDeg, PlatformType eType);

// ---------------------------------------------------------------------------
// 20261005 ZJH 求解入口（GetAlginOffset，BAT:40302-40866）
// ---------------------------------------------------------------------------

// 20261005 ZJH 一次求解的结果
struct AlignSolveResult {
    Pose poseProduct;   // 20261005 ZJH 产品偏差（目标 − 对象），角度 ∈ [−180, 180)
    Pose posePlatform;  // 20261005 ZJH 平台偏差（平台应移动量，平台坐标系），角度 ∈ [−180, 180)
    Pose poseObject;    // 20261005 ZJH 对象产品位姿（BV m_ObjectBasePos，界面显示用；分支 A/B/C 不写、保持 0，与 BV 一致）
    Pose poseTarget;    // 20261005 ZJH 目标产品位姿（BV m_TargetBasePos，垂直模式修正之前；分支 A/B/C 保持 0）
    Pose poseObjectWeight;  // 20261006 ZJH 对象权重点位姿（BV m_ObjectWeightPos，只有分支 D 写，界面显示用）
    Pose poseTargetWeight;  // 20261006 ZJH 目标权重点位姿（BV m_TargetWeightPos，只有分支 D 写）
    SolveBranch eBranch = SolveBranch::Invalid;  // 20261006 ZJH 实际走的分支（日志用）
};

// 20261005 ZJH 求解：选分支 → 两侧位姿 / 最优化 → 权重合成 → 出口角 SN。重构必须由调用方先做（restructPoints）：
// 对象侧在 BV 里是补偿之前重构的，补偿后再重构会用到被清 0 的辅助点。
//   分支 A：前 alignPairCount 个主点做 solveOptimizePoints；
//   分支 B：同 A（4 点）作基础解；分支 C：去掉圆相机 k（nCirclePos ∈ 0..4，否则失败）的 4 点作基础解；
//   分支 D：基础解 = 不带辅助的位姿 + 几何法；
//   B/C/D 的权重解：bAuxiliary=true 的两侧位姿 → 几何法得权重产品 XY（= T_w − O_w）→ weightPlatformXY 得权重平台 XY；
//     产品 = (θ_b,prod, (1−w)XY_b,prod + w·XY_w,prod)，平台 = (θ_b,plat, (1−w)XY_b,plat + w·XY_w,plat)；
//   分支 E：两侧位姿（对象 bTargetSide=false、目标 true）+ 几何法。
// 参数: vecObject - 对象点（下标 0 起，至少 alignPairCount 个；分离时就是前半那几个）；
//       vecTarget - 目标点（同上；分离时调用方把后半那几个从 0 起排好，BV Case2 即如此组装）；
//       layout / param / eType / bInnerAlignBench - 见上；pResult - 输出
// 返回: Ok；InvalidArgument（输出空、点数不足、形态无效、方式值非法、圆位置越界、权重非有限、自选点解码失败）；
//       NotSupported（非 XYD 平台，P6）；Singular / NonFinite（位姿求不出、刚体最小二乘退化，【修】）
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
