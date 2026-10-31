#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-1：特殊补偿与居中基准的数学部分（S-OFS-07、S-OFS-08、S-OFS-09、S-ITR-07）。
//
// 规格：02 §2.6.4（八字）、§2.6.5（目标补偿与目标固定补偿）、03 §1.7（分区域补偿、居中基准对位）、07-R-31、10 §3.4、§3.7。
// 本文件只放纯数学；何时调用、补偿号怎么改、Bench 区怎么写由引擎（P2-2）按下方「调用时机」接线。
//
// 调用时机（BV Case1 BAT:33204-34069 / Case2 BAT:34072-35033 的顺序）：
//   对象：像素→平台 → 重构 → 补偿（AlignOffset）→ 八字平移（applyEightShape，用补偿后的对象点）；
//   目标：像素→平台 → 轴修正 → 重构 → 目标补偿 → 目标固定补偿（applyTargetFixOffset，Case2 才有、非内部基准）；
//   八字的两个距离（eightShapeMarkDistance）用**换算后、未修正**的点：目标是轴修正与重构之前的目标平台坐标，
//     对象是重构之后、补偿之前的对象平台坐标（BV 读成员 m_TargetMarkPlatformPos / m_ObjectMarkPlatformPos）。
// ============================================================================
#include "AlignSolve.h"  // AlignLayout、AlignSolveParam、solveAlign
#include "AlignTypes.h"  // CoordPos、OffsetEntry、Axis3、AxisSign、AlignStatus
#include <vector>        // std::vector：点列

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261006 ZJH 八字补偿（S-OFS-07；BAT:33684-33776 Case1、34617-34709 Case2）
// ---------------------------------------------------------------------------

// 20261006 ZJH 八字参数（CAlignerParam 的 m_bCheckEightShapeAlign / m_nEightShapeAlignMode / m_dEightShapeAngle，07 §6.3 E 表）
struct EightShapeParam {
    bool bEnable = false;   // 20261006 ZJH EnableEightShapeAlign：是否启用
    int nMode = 0;          // 20261006 ZJH EightShapeAlignMode：0 顺八字，其它值一律按逆八字（BV 只判 ==0）
    double dAngleDeg = 0.0;  // 20261006 ZJH EightShapeAngle（度）：精确为 0 时不补
};

// 20261006 ZJH 八字用的两 Mark 平台距离（GetTargetMarkPlatformDistance BAT:19365-19416、GetObjectMarkPlatformDistance BAT:22743-22796）：
//   一侧点（下标 0 起）取前两个点的距离。BV 只认 N=2、分离 N=4、分离 N=8（全数组下标：目标 2,3 / 4,5，对象 0,1——换成每侧下标
//   都是 0,1），其余位置数返回 FALSE、ExecuteAlign 失败但不设错误码。
//   分离 N=2（1v1）BV 也按 N==2 取全数组下标 0、1：目标侧会拿对象槽 0 与目标槽 1 求距离，毫无意义 → 本库拒绝（D-107【修】）。
// 返回: Ok；InvalidArgument（输出空、位置数不在 {不分离 2、分离 4、分离 8}、点数不足）
AlignStatus eightShapeMarkDistance(const std::vector<CoordPos>& vecSide, const AlignLayout& layout, double* pdDistance);

// 20261006 ZJH 八字 ΔY（BAT:33718-33734）：角度精确为 0 → 0；顺八字（模式 0）ΔY = (d_T − d_O) / (2·tan α)，
//   逆八字（其它模式值）ΔY = (d_O − d_T) / (2·tan α)，α 按度转弧度（π 取 BV skPI）。
// 返回: Ok；InvalidArgument（输出空）；NonFinite（结果非有限，例如 α=90° 附近或输入 NaN——BV 无防护，【修】）
AlignStatus eightShapeDeltaY(double dTargetDistance, double dObjectDistance, const EightShapeParam& param, double* pdDeltaY);

// 20261006 ZJH 八字平移（BAT:33742-33774，4 参 MarkCoordOffsetXYObjectPltfmPt BAT:29333-29405）：ΔY ≠ 0（精确）时
//   每个对象点（主点与 4 个辅助点）沿补偿用产品角平移 (0, −ΔY)（「取反后的负补偿对象」与目标对齐，真实产品偏 +ΔY），
//   不做取反 / 对调，角度清零（新建点只写 XY）；ΔY == 0 原样。处理点数 = alignPairCount（分离时只有前半）。
// 参数: vecObject - 补偿后的对象点；layout / solve - 形态与方式（补偿用位姿）；dDeltaY - eightShapeDeltaY 的结果；pvecOut - 输出
// 返回: Ok；InvalidArgument（输出空、形态无效、点数不足）；Singular（补偿用位姿求不出——BV 用未初始化角，【修】）
AlignStatus applyEightShape(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, const AlignSolveParam& solve, double dDeltaY,
                            std::vector<CoordPos>* pvecOut);

// ---------------------------------------------------------------------------
// 20261006 ZJH 目标固定补偿（S-OFS-08；求取 CaculateTargetFixOffsetForProduct BAT:25287-26364、应用 Case2 BAT:34738-34772）
// ---------------------------------------------------------------------------

// 20261006 ZJH 求取前把目标点「退回目标标定轴位坐标系」（BAT:25856-25990 的两段平移合起来）：普通 XYD 下
//   t' = t + s⊙(A_tar,i − Q_{N/2})（主点与辅助点同步，角度不动）。对象轴位两段里同一个下标，正好抵消，与随不随平台移动无关。
//   XYPD / XY / 固定虚拟坐标等平台的变体归 P6；跨 PC 读回目标（FGTW/FGTP）的回补归 P2-2。
CoordPos targetFixOffsetSourcePoint(const CoordPos& posTarget, const Axis3& axisTarget, const Axis3& axisTargetCalibHalf,
                                    const AxisSign& sign);

// 20261006 ZJH 求取目标固定补偿（类型 0 ForProduct；类型 1 ForDmCode 的核心算式相同，BAT:25167-25280）：
//   ① 用当前对位方式完整求解一次（solveAlign：对象 = 前半，目标 = 已退回标定轴位的后半）得产品偏差角 θp（已 SN）；
//   ② ō = mean(对象主点)，t̄ = mean(R(−θp)·目标主点)；③ f = (ō − t̄, −θp)。
//   应用时 R(f_D)T + f_XY 恰把标定时的目标点搬到对象点上（「目标坐标系 → 对象坐标系」的固定刚体变换）。
//   只在分离工位有意义（BV 不分离直接 FALSE）；BV 内部基准时求解用目标前半、取平均用后半——FAFO 不在内部基准下执行，本函数不收该开关。
// 参数: vecObject / vecTarget - 对象点 / 目标点（每侧下标 0 起，各 alignPairCount 个）；layout / solve / eType - 同 solveAlign；pFix - 输出 (X, Y, D)；
//       pSolve - 20261006 ZJH P2-2b 评审 m9：可空，求解成功时写这次求解的结果（BV 求取直接写对位工具的 m_ProductOffset / m_PlatformOffset，引擎据此覆盖）
// 返回: Ok；InvalidArgument（输出空、不分离、点数不足）；以及 solveAlign 的失败原因（非 XYD → NotSupported 等）
AlignStatus computeTargetFixOffset(const std::vector<CoordPos>& vecObject, const std::vector<CoordPos>& vecTarget, const AlignLayout& layout,
                                   const AlignSolveParam& solve, PlatformType eType, OffsetEntry* pFix, AlignSolveResult* pSolve = nullptr);

// 20261006 ZJH 应用目标固定补偿（BAT:34738-34772）：开启 ∧ 非内部基准 ∧ 当前组任一分量非 0（精确比较）时，
//   全部目标点（主点与 4 个辅助点）T' = R(f_D)T + (f_X, f_Y)（绕平台原点），角度不动；否则原样。
//   点胶 Case7 未开启时的缺省偏移（GetDefaultTargetFixOffset）归 P4。
std::vector<CoordPos> applyTargetFixOffset(const std::vector<CoordPos>& vecTarget, bool bEnable, bool bInnerAlignBench, const OffsetEntry& fix);

// ---------------------------------------------------------------------------
// 20261006 ZJH 分区域补偿（S-OFS-09；03 §1.7、07-R-31；查格 VisionAlignGui.cpp:2371、4300-4332，取中点 XVA:34480-34515）
// ---------------------------------------------------------------------------

inline constexpr int kAlignOffsetAreaMax = 25;  // 20261006 ZJH 区域数上限（行 × 列 ≤ 25，界面限制；= 补偿表组数）

// 20261006 ZJH 分区域补偿配置（产品 AlignOffsetByArea，07 §6.3 B 表；缺省 0、1、1、10/10、300/300 px、0）
struct AlignOffsetByArea {
    bool bEnable = false;        // 20261006 ZJH Enable
    int nRows = 1;               // 20261006 ZJH AreaRowNum
    int nCols = 1;               // 20261006 ZJH AreaColNum
    double dStartX = 10.0;       // 20261006 ZJH SearchStartX（像素，位置 0 的图像）
    double dStartY = 10.0;       // 20261006 ZJH SearchStartY
    double dWidth = 300.0;       // 20261006 ZJH SearchWidth
    double dHeight = 300.0;      // 20261006 ZJH SearchHeight
    int nSearchType = 0;         // 20261006 ZJH SearchType：0 用对象两 Mark 中点、1 用目标两 Mark 中点
};

// 20261006 ZJH 配置校验：行、列 ≥ 1 且行 × 列 ≤ 25（界面限制；BV 运行时除以列数 / 行数，0 会除零）；起点与尺寸为有限数。
// 返回: Ok；InvalidArgument
AlignStatus validateRegionOffsetConfig(const AlignOffsetByArea& cfg);

// 20261006 ZJH 本次是否按区域改补偿号：启用 ∧ 不分离 ∧ N=2 ∧ 中点来源是 0 或 1（BV 两个 if 分支的条件）。
//   注意 BV 的副作用（引擎照抄）：只要启用，不论条件成立与否都把「补偿号」与「下料补偿号」一起设成同一个号——条件不成立时
//   这个号是指令自己带的补偿号（XVA:34502-34509）。
bool isRegionOffsetApplicable(const AlignOffsetByArea& cfg, const AlignLayout& layout);

// 20261006 ZJH 区域查号的输入点：两个 Mark **图像**坐标的中点（不换平台坐标，BV 直接平均位置 0、1 的像素，XVA:34485-34496）
Vec2 regionOffsetMidpoint(const CoordPos& posImage0, const CoordPos& posImage1);

// 20261006 ZJH 查区号（CVisionAlignPosOffsetAeraGui::WithIn，VisionAlignGui.cpp:4321-4332）：格宽 = 宽 / 列数、格高 = 高 / 行数，
//   第 (r, c) 格 = [起点 + c·格宽, 起点 + (c+1)·格宽] × [起点 + r·格高, …]；按 r·列数 + c 递增找第一个包含该点的格，
//   区号 = r × 列数 + c（直接当补偿表下标）；都不包含 → 0（BV 返回 0）。例：2 行 3 列、点落在第 1 行第 2 列 → 5。
//   【推断】scRect::Within 闭源，按闭区间（边界点归序号小的格，R-042）。
// 返回: Ok；InvalidArgument（输出空、配置非法）
AlignStatus regionOffsetIndex(const AlignOffsetByArea& cfg, const Vec2& vPoint, int* pnIndex);

// ---------------------------------------------------------------------------
// 20261006 ZJH 居中基准对位的数学部分（S-ITR-07；03 §1.7；BVA:44634-44700、XVA:31437-31525、34526-34560）
// ---------------------------------------------------------------------------

// 20261006 ZJH 图像中心十字（ExecuteAlnCrossBenchSearch 的通用分支）：(W/2, H/2)（浮点除）、角 0。
//   单相机焊接的四种边中点归 P5。分离工位只给目标位置（[N/2, N)）生成，不分离只在焊接时生成（XVA:31444-31511）。
//   十字目标的轴位一律 (0,0,0)（缺省构造的 CPlatformXYDAxisPos）；居中计算时补偿走「内部基准」分支（基准补偿表、按 Mark 坐标系），
//   目标补偿与目标固定补偿不做（AlignOffset / applyTargetFixOffset 的 bInnerAlignBench 参数）。
CoordPos crossBenchImagePoint(int nImageWidth, int nImageHeight);

// 20261006 ZJH 居中基准偏差取哪个输出量
enum class BenchOffsetSource : int {
    PlatformDisplay = 0,  // 20261006 ZJH C（平台偏差显示版）：FAAL / FAAC（XVA:6205-6244、58160-58208）
    PlatformMotion = 1,   // 20261006 ZJH O（运动版）：FACO / FALG（XVA:34526-34560、55491-55527）
};

// 20261006 ZJH 取居中基准偏差：C 或 O（随成功回复写 Bench 区 B+72，单字 B+34）
Pose selectBenchOffset(const AlignOutputs& outputs, BenchOffsetSource eSource);

}  // namespace quartz::align
