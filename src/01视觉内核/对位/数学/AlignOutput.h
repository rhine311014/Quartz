#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位输出与运动学（S-OUT-01…S-OUT-05）。
//
// 规格：02 §2.8.1–2.8.2、03 §1.7、10 §3.6（S-OUT）。源码：BAT:31917-32175（P / C / O）、BAT:26581-26726（A）、
//       vsBaseVisionAlign.cpp:52179-52207（超限）。
// 求解给出的产品偏差 / 平台偏差都在平台坐标系里（AlignSolve 的输出，下称 raw）。给 PLC / 界面之前按四个口径换算：
//   P 产品偏差      ＝ raw_P ×s → XDPY/XDPY1 翻 Y                                  （显示、精度记录、回报）
//   C 平台偏差显示版 ＝ raw_C ×s → 翻 Y → +贴合轴                                   （显示、超限判定）
//   O 平台偏差运动版 ＝ raw_C ×s → 翻 Y → 反向开关 → +贴合轴 → D 直线驱动（相对量式）（下发相对量，FACO 等）
//   A 绝对目标轴位  ＝ a0 + [raw_C ×s → D 直线驱动（绝对式）→ 翻 Y → 反向开关]（不加贴合轴，FAAL / FALG / MMVA）
// 注意 O 是从 raw 重算的（贴合轴只加一次），不是在 C 上再叠（C 已含贴合轴）。
//
// 必须照抄的怪行为：
//   K-07 D 直线驱动开 D 反向时，A 的「先换算后取反」与 O 的「先取反后反推」结果不一致——两套公式都实现，保持不一致。
// 已登记的【修】：
//   X-05 直线驱动滑动型 |L_e/L| > 1 时 BV asin 得 NaN 并下发 → 本库返回 NonFinite；固定型 |θ| ≥ 90° → OutOfRange；
//   O 在「直线驱动但臂长 ≤ DBL_EPSILON」时 BV 写死 0；本库按 S-OUT-04「L≤ε 时 ΔD = Δθ」给角增量；
//   超限判定遇到 NaN / Inf：BV 的比较全为假（不超限、照发），本库判为超限（拒发）。
// 超限的 UVWR 管控模式（MoveLimitJudgeMode=1）在 BV 里函数体整段注释、恒不超限（X-50）：【兼】照抄。
// P1 的聚合入口 computeAlignOutputs 只放行 XYD；分项函数是 BV 公式按平台类型分支的原样实现。
// ============================================================================
#include "AlignTypes.h"  // Pose、Axis3、PlatformParam、OutputReverseFlags、AlignOutputs、AlignStatus

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 绝对目标基准轴位 a0（S-OUT-02；BAT:26585-26644）
// ---------------------------------------------------------------------------

// 20261005 ZJH a0 的取法所需的工位形态
struct AbsoluteBaseRule {
    bool bSeparate = false;              // 20261005 ZJH 目标 / 对象相机分离
    bool bPositionVirtualSystem = false;  // 20261005 ZJH 系统开了「目标与对象位置虚拟模式」（P2）
    bool bObjectVirtual = false;         // 20261005 ZJH 品种开了对象位置虚拟（P2）
    int nObjectVirtualMode = 0;          // 20261005 ZJH 对象位置虚拟模式 0..3（P2）
};

// 20261005 ZJH a0 在对象拍照轴位表（K 个）里的下标：
//   不分离 → K−1；分离 → K/2 − 1；分离 + 位置虚拟 + 对象虚拟 → 模式 0→0、1→2、2→0、3→1，其它模式 → K/2 − 1。
// 返回 −1 表示越界（K ≤ 0、或算出的下标 ∉ [0,K)；BV 会 .at() 抛异常，【修】）
int absoluteBaseAxisIndex(const AbsoluteBaseRule& rule, int nObjAxisCount);

// ---------------------------------------------------------------------------
// 20261005 ZJH 四个输出量（S-OUT-01、S-OUT-03、S-OUT-04）
// ---------------------------------------------------------------------------

// 20261005 ZJH P：GetAlignProductOffset（BAT:31917-31940）——×s，XDPY / XDPY1 翻 Y
Pose productOffsetOutput(const Pose& poseProductRaw, const PlatformParam& plat);

// 20261005 ZJH C：GetAlignPlatformOffset（BAT:31961-31992）——×s，翻 Y，再加贴合轴偏差（未启用传 (0,0)，P6）
Pose platformOffsetDisplay(const Pose& posePlatformRaw, const PlatformParam& plat, const Vec2& vFitOffset);

// 20261005 ZJH A：GetAlignPlatformMovementResults（BAT:26581-26726）。
//   x = s_X·X，y = s_Y·Y，θ' = s_D·θ；D 增量 = lineDriveDelta(θ', a0.D)（直接驱动或臂长 ≤ ε 时就是 θ'）；
//   XDPY / XDPY1 翻 y；再按反向开关逐轴取反；A = a0 + (x, y, D 增量)。不加贴合轴。
// 返回: Ok；InvalidArgument（输出空）；NonFinite / OutOfRange（直线驱动越界，X-05【修】）
AlignStatus absoluteTargetAxis(const Pose& posePlatformRaw, const Axis3& axisBase, const PlatformParam& plat,
                               const OutputReverseFlags& reverse, Axis3* pOut);

// 20261005 ZJH O：GetAlignPlatformPosOffset（BAT:32096-32175）。
//   ×s → 翻 Y → 反向开关 → +贴合轴；XYD / XYPD / XD / YD / XDPY / XDPY1 且直线驱动时，D 改为相对量式：
//     L_e = A.D（上面 A 的绝对行程），θ'' = 已取反向开关后的角；
//     滑动型 θ_e = asin(L_e/L)，ΔL = L_e − L·sin(θ_e − θ'')；固定型 θ_e = atan(L_e/L)，ΔL = L_e − L·tan(θ_e − θ'')。
//   不开 D 反向时 ΔL 与 A 的 D 增量相同；开了则不同（K-07）。
// 返回: Ok；InvalidArgument（输出空）；NonFinite / OutOfRange（直线驱动越界，X-05【修】）
AlignStatus platformOffsetMotion(const Pose& posePlatformRaw, const Axis3& axisBase, const PlatformParam& plat,
                                 const OutputReverseFlags& reverse, const Vec2& vFitOffset, Pose* pOut);

// 20261005 ZJH 一次换算四个量的上下文
struct OutputContext {
    PlatformParam plat;          // 20261005 ZJH 平台参数（类型、轴符号、D 驱动）
    OutputReverseFlags reverse;  // 20261005 ZJH 运动输出反向开关 AlnOffsetReverseX/Y/D
    Axis3 axisBase;              // 20261005 ZJH a0：绝对目标基准轴位（由 absoluteBaseAxisIndex 从对象拍照轴位里选）
    Vec2 vFitOffset;             // 20261005 ZJH 贴合轴偏差（贴合平台 + 分离才有，P6；缺省 0）
};

// 20261005 ZJH 一次算出 P / C / O / A。P1 只放行 XYD（其余平台 NotSupported）；任一项失败不写 *pOut
AlignStatus computeAlignOutputs(const Pose& poseProductRaw, const Pose& posePlatformRaw, const OutputContext& ctx,
                                AlignOutputs* pOut);

// ---------------------------------------------------------------------------
// 20261005 ZJH 超限判定（S-OUT-05；IsAxisMoveOverRun）
// ---------------------------------------------------------------------------

// 20261005 ZJH 超限判定方式（系统选项 MoveLimitJudgeMode）
enum class MoveLimitJudgeMode : int {
    Normal = 0,  // 20261005 ZJH 按上下限判（缺省）
    Uvwr = 1,    // 20261005 ZJH UVWR 管控：BV 函数体整段注释、恒返回「不超限」（X-50【兼】，界面须明示）
};

// 20261005 ZJH 单次移动量防撞限位（缺省 ±5，07 §5 平台选项表）
struct AxisMoveLimit {
    double dMaxX = 5.0;   // 20261005 ZJH X 上限（mm）
    double dMaxY = 5.0;   // 20261005 ZJH Y 上限（mm）
    double dMaxD = 5.0;   // 20261005 ZJH D 上限（度）
    double dMinX = -5.0;  // 20261005 ZJH X 下限（mm），独立配置，比较带符号
    double dMinY = -5.0;  // 20261005 ZJH Y 下限（mm）
    double dMinD = -5.0;  // 20261005 ZJH D 下限（度）
    MoveLimitJudgeMode eMode = MoveLimitJudgeMode::Normal;  // 20261005 ZJH 判定方式
};

// 20261005 ZJH 超限：(c_x > X_max) ∨ (c_y > Y_max) ∨ (c_d > D_max) ∨ (c_x < X_min) ∨ (c_y < Y_min) ∨ (c_d < D_min)；
// 带符号、严格不等（等于上下限不算超限）、上下限独立。调用方传「C + 目标补偿」（口径见 AlignOffset / AlignIterate）。
// 超限时 BV 记 ePlatformMoveOverFlow，回 PLC 7002 且不发 MMVA（由引擎做）
bool isAxisMoveOverRun(const Pose& poseCheck, const AxisMoveLimit& limit);

}  // namespace quartz::align
