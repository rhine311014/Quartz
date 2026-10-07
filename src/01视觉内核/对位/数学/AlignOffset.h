#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位补偿（S-OFS-01…S-OFS-06，附 S-NUM-03 的对角夹角）。
// 20261006 ZJH P2-1：补偿用位姿 3v3+、对角类型 3/4（S-OFS-03 余下部分）；八字 / 目标固定补偿 / 分区域 / 居中基准在 AlignSpecialOffset。
//
// 规格：02 §2.6（补偿合成）、03 §1.3.2（补偿号写 0 的下游含义）、03 §1.7（目标补偿）、10 §3.4（S-OFS）。
// 源码：BAT:29042-29330（Mark 坐标系）、BAT:31486-31700（平台坐标系）、BAT:32630-33017（总控）、
//       Case2 BAT:34245-34300（内部基准走另一条）、AP:4280-4460（补偿号）、XVA:63831-63875（目标补偿叠绝对位）。
//
// 数据流：对象平台坐标（像素 → 平台之后）→ applyOffsetCompensation → 补偿后的对象点 → 求解（AlignSolve）。
// 补偿作用在对象上：对象虚拟地挪动补偿量后再与目标重合，真实产品最终停在「目标 − 补偿」处（02 §2.6.1）。
//
// 必须照抄的怪行为（10 §4.8）：
//   K-03 补偿用位姿与求解用位姿两套函数（本文件 offsetProductPose 与 AlignSolve 的 alignProductPose 各写一份）；
//   K-05 补偿后对象点角度清零（主点与辅助点角度都清）；
//   K-22 目标补偿的叠加口径各指令不同（FACO/FALG 按轴向取反，其余直接加）；K-21 FACO 超限分支用未取反的原始补偿；
//   平台坐标系补偿只在 2v2 方式 3/5/6 搬辅助点（BV 把方式 3 写了两遍、漏了方式 4），其余输出辅助点为 0。
// 已登记的【修】：
//   Mark 坐标系平移时位姿求不出（方式 5/6 辅助线平行），BV 沿用未初始化的角（UB）→ 本库返回 Singular。
//   20261006 ZJH D-120（P2-1 评审 Major 2）：平台坐标系 / 混合补偿在每侧 4 点且 4v4 方式 8–11 时把 aux2（权重解的圆心）
//   与主点一起搬——BV 清 0 后权重点变成 (0,0)、目标侧圆心是真值，平台偏差差出约 12 mm。其余辅助点仍照 BV 清 0。
// 规格与 BV 源码不一致、做成规则开关的一处（待 QU-01 确认，进差异登记表）：
//   S-OFS-05 / 03-AC-09 写「补偿号写 0 → −1 → 零补偿」，但 BV 的 SetCurAlignerOffsetIndex（AP:4362-4369）与
//   SetCurAlignerBenchOffsetIndex（AP:4435-4443）判 `nIndex < -1 || nIndex > size() - 1`：int 与 size_t 比较时 −1
//   被提升成 SIZE_MAX 而拒收，号保持上一次的值（初值 0，AP:3342），流程层 FACO（XVA:34264-34272）不做特判。
//   这是 PLC 看得见的数值（决定补偿哪一组），按 10 §4.1 第 4 条【兼】：缺省 BvSizeTCompare 与 BV 一致，
//   AcceptAsZeroGroup（规格文字口径）作为修正开关。
// 2v2 方式 7/8：补偿用位姿与方式 0 同式，但对象点必须已经过 AlignSolve 的 restructPoints（BV 先重构、后补偿，BAT:33295）。
//
// 20261006 ZJH P2-1 扩展：
//   · 补偿用位姿 3v3 / 4v4 / 5v5（02 §2.6.2 表，GetProductPosAngle_3VS3…5VS5 BAT:27147-28936）的「1.1 倍取向规则」；
//     K-12 两处「取错值」照 BV（5v5 权重 = 1 时圆位置 4 当成 0、5v5 自选点缺 break 落入失败），AlignSolveParam 里各给修正开关；
//     20261006 ZJH 勘误（P2-1 评审 Major 1，D-112）：自选点那一处 BV 在漏 break 之前已写好位置与角、调用方不看返回值，
//     实际按自选点补偿——缺省就按自选点求、开关删除；只剩「圆位置 4」一个开关；
//   · 对角补偿类型 3 / 4（S-OFS-03 余下部分，ExecuteCoordinateCompensation BAT:32788-33005、AB:287-383）：只在 2v2 有定义；
//     3v3 拒绝（X-03：旋转中心计算被注释、平移用未初始化变量）；1v1 / 4v4 / 5v5 拒绝（BV 两个对角原语对这些点数什么都不写，
//     输出是缺省构造的零点，登记 D-106）；类型 4 的旋转与类型 3 相同（θ_diag + D），区别只在平移方向参考点
//     （类型 3 用原始点、类型 4 用原始点绕同一中心只转 D 后的点）——02 §2.6.3 表第 4 行「只转 D」与源码不符，按源码（R-041）。
// ============================================================================
#include "AlignSolve.h"  // AlignLayout、alignPairCount、intersectLines
#include "AlignTypes.h"  // OffsetEntry、OffsetDirectionFlags、OffsetCoordType、CoordPos、AxisSign、AlignStatus
#include <vector>        // std::vector：补偿表、对象点

namespace quartz::align {

inline constexpr double kOffsetApplyEps = 1e-6;  // 20261005 ZJH 补偿生效阈值：六个分量任一 |·| > 1e-6 才补偿（BAT:32632-32646）

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿号（S-OFS-05；AP:4280-4460、03 §1.3.2）
// ---------------------------------------------------------------------------

// 20261005 ZJH 补偿号写 0（解码成 −1）时的处理规则。缺省值（0）= 与 BV 一致，值初始化的配置字段自动取兼容口径
enum class MinusOneOffsetIndexRule : int {
    BvSizeTCompare = 0,     // 20261005 ZJH 【兼】缺省，BV 实际行为：「nIndex > size()−1」按无符号比较，−1 被拒收、号保持不变（粘滞）
    AcceptAsZeroGroup = 1,  // 20261005 ZJH 修正开关（规格 S-OFS-05 文字口径）：−1 被接受，GetAlignerOffset(−1) 取零补偿，基础补偿照常
};

// 20261005 ZJH PLC 写的号（1 起编号）→ 内部号：P − 1（PLC 写 0 得 −1）
int plcCodeToIndex(int nPlcCode);

// 20261005 ZJH 设置当前补偿号（对位补偿 / 下料补偿同规则，SetCurAlignerOffsetIndex / SetCurAlignerBenchOffsetIndex）：
//   nNew ∈ [0, nGroupCount) → 接受；nNew == −1 → 按 eRule（缺省拒收、粘滞）；其余（< −1 或 ≥ 组数）→ 拒收、*pnCur 保持。
// 返回: 是否接受（BV 调用方从不检查返回值）
bool setCurOffsetIndex(int nNew, int nGroupCount, int* pnCur,
                       MinusOneOffsetIndexRule eRule = MinusOneOffsetIndexRule::BvSizeTCompare);

// 20261005 ZJH 设置当前目标固定补偿号（SetCurAlignerTarFixOffsetIndex）：只收 [0, nGroupCount)，负数与越界拒收、保持旧号
bool setCurTarFixOffsetIndex(int nNew, int nGroupCount, int* pnCur);

// 20261005 ZJH 按号取补偿组（GetAlignerOffset(nIndex)）：号越界（含 −1）→ 零补偿
OffsetEntry offsetEntryAt(const std::vector<OffsetEntry>& vecGroups, int nIndex);

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿量合成（S-OFS-01）
// ---------------------------------------------------------------------------

// 20261005 ZJH 是否需要补偿（IsExecuteCoordinateCompensation）：当前组与基础补偿六个分量任一 |·| > 1e-6
bool isOffsetCompensationNeeded(const OffsetEntry& cur, const OffsetEntry& base);

// 20261005 ZJH 合成补偿量：和 = cur + base（bUseBench 时改用 bench 一组）→ 先逐轴取反 → 后 X/Y 对调（BAT:29197-29220）。
// 例：base=(0.1,0.2,0.3)、cur=(0.01,0,0)、Y 取反、XSetting → (−0.2, 0.11, 0.3)
OffsetEntry composeOffset(const OffsetEntry& cur, const OffsetEntry& base, const OffsetEntry& bench, bool bUseBench,
                          const OffsetDirectionFlags& flags);

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿用的产品位姿（GetProductPosAngle_*，BAT:26957-28936；K-03、S-OFS-04）
// ---------------------------------------------------------------------------

// 20261006 ZJH 补偿用产品位姿（02 §2.6.2 表全部点数）。取向规则 𝓗(a,b ‖ c,d)：|cd| > 1.1·|ab| 时 θ = N180(∠(c→d))、
// θ > 45° 再减 90°；否则 θ = SN90(∠(a→b))（BAT:27185-27203 等）。4 点布局 CH0 左上、CH1 右上、CH2 左下、CH3 右下。
//   1v1：(P0, 0)；2v2 九种方式同下方 P1 重载（与求解用位姿在 1v1/2v2 上同式，但按 K-03 分开实现）；
//   3v3 方式 0/1/2/3：v = 质心 / P0 / P1 / P2，θ = 𝓗(P0,P1 ‖ P0,P2)；
//   4v4 方式 0–3：v = 矩形中线交点，θ = 𝓗(P0,P1 ‖ P0,P2)；
//   4v4 方式 8–11：权重 == 1.0（精确比较）时 v = 圆相机 k（越界按 0）的 aux2，θ：k=0 𝓗(01‖02)、1 𝓗(01‖13)、2 𝓗(23‖02)、3 𝓗(23‖13)；
//     否则同方式 0–3；
//   4v4 方式 4/5/6/7：v = P0/P1/P2/P3，θ 同上表 k=0/1/2/3；方式 12：自选点（对象启用表与下标）；
//   5v5 方式 0–4：去掉圆相机 k 后四点按下标升序 a b / c d，θ = 𝓗(a,b ‖ a,c)；
//     权重 == 1.0：v = 圆相机 k 的主点，k ∈ 0..3 照用、k = 4 按 0（K-12 照抄，bFix5v5OffsetCirclePos4 打开按 4）、其它失败；
//     否则：v = a b / c d 的中线交点，k 越界按 0；
//   5v5 方式 5：自选点（对象表与下标）。20261006 ZJH 勘误：BV 缺 break 落入 default 返回 FALSE，但位姿已写好、调用方不查返回值，
//     实际按自选点——这里直接返回自选点位姿（原「照抄失败 + 修正开关」删除，D-112）；只有自选点本身解码失败才失败。
// 返回: Ok；InvalidArgument（输出空、形态无效、点数不足、方式值非法、圆位置非法、自选点解码失败）；Singular（求交失败）
AlignStatus offsetProductPose(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, const AlignSolveParam& param, Pose* pPose);

// 20261005 ZJH P1 重载：等价于 param 只设 e2v2 的完整重载（3v3 起按缺省方式全 0、权重 0.8 求）
// 返回: 同完整重载
AlignStatus offsetProductPose(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose);

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿应用（S-OFS-02、S-OFS-03；ExecuteCoordinateCompensation）
// ---------------------------------------------------------------------------

// 20261005 ZJH 一次补偿要用的全部参数（补偿号已由调用方经 offsetEntryAt 换成具体的组）
struct OffsetCompensationParam {
    OffsetEntry cur;                                     // 20261005 ZJH 当前对位补偿组（号为 −1 时传零）
    OffsetEntry base;                                    // 20261005 ZJH 基础补偿
    OffsetEntry bench;                                   // 20261005 ZJH 当前下料（基准）补偿组，只在内部基准对位时用
    OffsetDirectionFlags flags;                          // 20261005 ZJH 取反 / 对调开关
    OffsetCoordType eCoord = OffsetCoordType::MarkCoord;  // 20261005 ZJH 补偿坐标系类型（BV 缺省 eMarkCoord）
    bool bInnerAlignBench = false;                       // 20261005 ZJH 内部基准对位（居中基准，S-ITR-07）
    ProductSizeInfo size;                                // 20261006 ZJH 产品尺寸（只有对角类型 3/4 用）
    int nPositionMode = 0;                               // 20261006 ZJH 对角模式 GetPositionModeInfo：0 对角线 (−L/2,−W/2)→(L/2,W/2)、1 (L/2,−W/2)→(−L/2,W/2)
};

// 20261006 ZJH 对对象点做补偿。处理的点数 = alignPairCount(layout)（分离时只有前半是对象，与 BV 循环上界一致）。
//   非内部基准：isOffsetCompensationNeeded 为假 → 原样输出（角度保留）；为真按 eCoord：
//     0 Mark 坐标系：绕补偿用产品中心 c_p 转 D（位姿求不出时 BV 用缺省构造的 (0,0) 作中心）→ 在转后点上重算产品角 α'
//       → 每点（含 4 个辅助点）沿 α' 平移 R(α')(dx,dy)；
//     1 平台坐标系：绕平台原点转 D → 直接平移 (dx,dy)；辅助点只在 2v2 方式 3/5/6 搬（不看点数，BV 只判 2v2 方式），其余为 0；
//       20261006 ZJH 例外（D-120【修】）：每侧 4 点且 4v4 方式 8–11 时 aux2（圆心）一起转、一起平移；
//     2 混合：旋转同 0，平移同 1；
//     3/4 对角（BAT:32788-33005）：尺寸任一 ≤ 0、模式不是 0/1、点数不是 2、2v2 方式 3/4/5/6 → InvalidArgument（对位报 −7）；
//       θ_rot = θ_diag（diagonalAngleOffsetDeg，不折叠 K-04）+ D（D = 当前组 + 基础的角，D 取反开关作用），
//       中心 c = (P0+P1)/2，P' = c + R(θ_rot)(P − c)；方向参考点 Q：类型 3 = 原 P，类型 4 = c + R(D)(P − c)；
//       γ = SN90(∠ 对象对角线)（AngleDiagonalCalculate），β = SN90(∠(Q0→Q1)) − γ；
//       (dx,dy) = 当前组 + 基础的 XY 经取反、对调，开 bOffsetXYEnable 时再加 ((L2−L1−F1)−F1)/2、((W2−W1−F2)−F2)/2；
//       P'' = P' + R(β)(dx,dy)；输出只有主点（辅助点为 0，BV 新建点只写 XY）；
//     其它值 → InvalidArgument（BV 返回 FALSE，对位报 −7）。
//   内部基准对位（BAT:34275-34300）：不看 eCoord，基准补偿 X/Y/D 任一非 0 才做，一律按 Mark 坐标系、用基准补偿量。
//   做了补偿的点角度一律清零（K-05）。
// 参数: vecObject - 对象点（至少 alignPairCount 个）；layout - 形态；solve - 各 NvsN 方式（补偿用位姿用）；param - 补偿参数；
//       pvecOut - 输出（alignPairCount 个点）；pbApplied - 可空，输出是否真的做了补偿
// 返回: Ok；InvalidArgument；Singular（Mark 坐标系平移时位姿求不出，【修】）
AlignStatus applyOffsetCompensation(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, const AlignSolveParam& solve,
                                    const OffsetCompensationParam& param, std::vector<CoordPos>* pvecOut, bool* pbApplied = nullptr);

// 20261005 ZJH P1 重载：等价于 solve 只设 e2v2 的完整重载
AlignStatus applyOffsetCompensation(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, Align2v2Mode e2v2,
                                    const OffsetCompensationParam& param, std::vector<CoordPos>* pvecOut,
                                    bool* pbApplied = nullptr);

// 20261006 ZJH 对角补偿（类型 3/4）的配置校验：只有 2v2 有定义——3v3（不分离 N=3 / 分离 N=6）按 X-03 拒绝，1v1 / 4v4 / 5v5
// BV 输出零点（D-106）同样拒绝 → InvalidArgument；类型 3/4 + 2v2 → Ok（尺寸、模式、2v2 方式 3–6 在补偿时才校验，与 BV 一样
// 只在真要补偿时报错）；类型 0/1/2 → Ok；其它值 → InvalidArgument
AlignStatus validateOffsetCoordConfig(OffsetCoordType eCoord, const AlignLayout& layout);

// ---------------------------------------------------------------------------
// 20261005 ZJH 对角补偿的夹角（AB:285-385；S-NUM-03 / K-04；类型 3/4 的补偿本身在 applyOffsetCompensation，P2-1）
// ---------------------------------------------------------------------------

// 20261005 ZJH 对象对角线到目标对角线的有向夹角（AngleOffsetCalculate）：模式 0 对角线 (−L/2,−W/2)→(L/2,W/2)，模式 1
// (L/2,−W/2)→(−L/2,W/2)；sfAngleLine2Line 之后的 SignedNormMod180() 返回值被 BV 丢弃（K-04），本函数同样**不折叠**。
// 返回: Ok；InvalidArgument（输出空、模式不是 0/1、任一尺寸 ≤ 0）
AlignStatus diagonalAngleOffsetDeg(double dObjectL1, double dObjectW1, double dTargetL2, double dTargetW2, int nPosMode,
                                   double* pdOut);

// ---------------------------------------------------------------------------
// 20261005 ZJH 目标补偿 AlnTargetOffsetX/Y（S-OFS-06；03 §1.7）
// ---------------------------------------------------------------------------

// 20261005 ZJH 对位计算内部的目标补偿（02 §2.6.5「功能应用3」，Case1 BAT:33778-33787、Case2 同式）：
//   bEnable（m_bCheckAlnTargetOffsetEnable）∧ 非内部基准 ∧ (dx ≠ 0 ∨ dy ≠ 0，精确比较) 时，
//   全部目标点（主点与 4 个辅助点）平移 −(dx, dy)，角度不动；否则原样。
// 这一步让求解对准「目标 − 补偿」；流程层再把补偿按下面两个函数加回输出量（FACO 等）或末步多走一次（FAAL 不发 PLC）
std::vector<CoordPos> applyTargetOffsetToTargets(const std::vector<CoordPos>& vecTarget, bool bEnable, bool bInnerAlignBench,
                                                 double dOffsetX, double dOffsetY);

// 20261005 ZJH 目标补偿叠到偏差量上的口径（K-22）
enum class TargetOffsetSign : int {
    AxisSigned = 0,  // 20261005 ZJH FACO / FALG 正常分支：X、Y 各按平台轴方向取反（不做 XDPY 翻 Y），用于 P、C、O
    Direct = 1,      // 20261005 ZJH FAAL / FAAC / FMCO / FGLU / 拍完即对位、FAAL 一次对位与超限判定、FACO 超限分支（K-21）：直接相加
};

// 20261005 ZJH 偏差量（P / C / O）叠加目标补偿：XY 按口径加，角度不动
Pose addTargetOffsetToDelta(const Pose& poseDelta, double dOffsetX, double dOffsetY, TargetOffsetSign eSign, const AxisSign& sign);

// 20261005 ZJH 绝对目标位叠加目标补偿（AddLastTargetOffsetForAln）：X、Y 按轴方向取反，XDPY / XDPY1 再翻 Y，角度不动
Axis3 addTargetOffsetToAbsolute(const Axis3& axisAbs, double dOffsetX, double dOffsetY, const AxisSign& sign, PlatformType eType);

}  // namespace quartz::align
