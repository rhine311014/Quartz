#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：精度判定与多次对位迭代（S-ITR-01…S-ITR-06）。
//
// 规格：02 §2.9、03 §1.7 与 §2.17（FAAL）、10 §3.7（S-ITR）。源码：BAT:26366-26578（判定）、XVA:57424-58885（FAAL 循环）。
// 本文件只做纯函数决策：给定轮次 i 与本轮求解得到的偏差，告诉引擎这一轮该「动 / 拍 / 回复」以及超限判定与下发量
// 要不要带目标补偿。拍照、MMVA、等到位、回复 PLC 都由引擎（P1-4）执行。
// 另给出拍对象时「当前轴位从哪来」的决策（S-ITR-06）与 MMVA 到位后视觉记下的当前位。
//
// 判定用的偏差是求解的原始值（AlignSolve 的 poseProduct / posePlatform，未乘 s）：比较取绝对值，乘 s、翻 Y 不改变结果。
// 比较一律 |v| ≤ ε（含等号）。
//
// 已知行为（照抄）：
//   第 0 轮无论偏差多小都先动一次；第 i≥1 轮判 IsAlignFinished(i+1)；最多动 M 次、拍 M+1 次；
//   X-49【兼】M=0 时拍 1 次、动 1 次即回成功、不判精度（03-AC-29 以此为规格）；
//   XYD 判产品偏差，所以「平台还要动但产品已到位」也会结束；移动类型 XY 时产品偏差角已被求解清零（K-06）。
// ============================================================================
#include "AlignTypes.h"  // Pose、AlignPrecision、PlatformType、PrecisionType、AlignStatus
#include <vector>        // std::vector：模拟用的逐轮偏差与动作序列

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 判定（S-ITR-01、S-ITR-03）
// ---------------------------------------------------------------------------

// 20261005 ZJH IsAlignFinished 的两个结果：返回值（是否结束）与副作用 m_bIsAlignerSuccess（IsAlignSucceed）
struct AlignFinishState {
    bool bFinished = false;  // 20261005 ZJH 是否结束
    bool bSuccess = false;   // 20261005 ZJH 是否达标（结束时即「成功 / 失败」）
};

// 20261005 ZJH 结束判定 IsAlignFinished(nTimes, bMul)（BAT:26442-26562）：
//   bMul ∧ XYPD：比平台偏差 D、Y、X；XYPD / XY / X / Y：比平台偏差 X、Y（不看角）；其它（XYD、UVW…）：比产品偏差 D、Y、X。
//   nTimes ≤ M：达标 → {结束, 成功}，否则 {未结束, 失败}；nTimes > M：{结束, 是否达标}。bMul 对非 XYPD 不起作用。
AlignFinishState isAlignFinished(int nTimes, bool bMul, PlatformType eType, const Pose& poseProduct, const Pose& posePlatform,
                                 const AlignPrecision& prec);

// 20261005 ZJH 一次对位精度 IsAlignPrecisionFinished（BAT:26366-26440，FACO 的「一次对位精度」选项用）：
//   prec.eType = Product → 产品偏差 D/Y/X；Platform → 平台偏差 D/Y/X；其它值（导入的越界值）→ 恒假。不看次数
bool isAlignPrecisionFinished(const Pose& poseProduct, const Pose& posePlatform, const AlignPrecision& prec);

// 20261005 ZJH IsAlignTimeFinished（BAT:26564-26572）：nTimes > M
bool isAlignTimeFinished(int nTimes, int nMaxTimes);

// ---------------------------------------------------------------------------
// 20261005 ZJH 迭代决策（S-ITR-02、S-ITR-04、S-ITR-05；FAAL 循环 XVA:57424-58885）
// ---------------------------------------------------------------------------

// 20261005 ZJH 迭代配置
struct IterateConfig {
    AlignPrecision prec;                       // 20261005 ZJH 精度与最大次数 M（AlignMaxTime）
    PlatformType eType = PlatformType::XYD;    // 20261005 ZJH 平台类型（决定判产品偏差还是平台偏差）
    bool bMul = false;                         // 20261005 ZJH m_bTargetAngleMulAlignerXYPD（只对 XYPD 起作用）
    bool bAlignOneTime = false;                // 20261005 ZJH 系统选项「一次对位」m_bAlignOneTime（S-ITR-04）
    bool bTargetOffsetEnabled = false;         // 20261005 ZJH 产品「对位目标补偿」启用（GetEnableAlnTargetOffset）
    bool bSendTargetOffsetToPlc = false;       // 20261005 ZJH 目标补偿「发 PLC」（GetEnableAlnSendTargetOffsetToPLC，S-ITR-05）
};

// 20261005 ZJH 本轮动作
enum class IterateAction : int {
    MoveAndSnap = 0,               // 20261005 ZJH 未结束：超限判定 → 下发 A → 更新当前位 → [下一轮拍对象，或 M=0 时直接回成功]
    MoveAndReplySuccess = 1,       // 20261005 ZJH 一次对位模式：超限判定 → 下发 A → 回成功（不判精度，S-ITR-04）
    ReplySuccess = 2,              // 20261005 ZJH 结束且成功：不再动，回成功（补偿发 PLC 时先超限判定，补偿后 A 随回复写 B+72）
    ExtraMoveAndReplySuccess = 3,  // 20261005 ZJH 结束且成功 + 补偿开 + 不发 PLC：超限判定 → 下发 A+补偿（残差+补偿）→ 回成功
    ReplyFailNumOver = 4,          // 20261005 ZJH 结束但不达标（次数用尽）：不动，回失败 eMulAlignNumOver
};

// 20261005 ZJH 一轮的决策
struct IterateDecision {
    IterateAction eAction = IterateAction::MoveAndSnap;  // 20261005 ZJH 动作
    AlignFinishState finish;                 // 20261005 ZJH 本轮的结束判定（第 0 轮与一次对位模式不判，恒为缺省）
    bool bCheckOverRun = false;              // 20261005 ZJH 是否先做超限判定（判 C 显示版，失败回失败、不动）
    bool bOverRunAddsTargetOffset = false;   // 20261005 ZJH 超限判定量 = C + 原始 (dx, dy)（直接相加，不按轴向取反）
    bool bMove = false;                      // 20261005 ZJH 是否下发 MMVA
    bool bMoveAddsTargetOffset = false;      // 20261005 ZJH 下发的 A 是否叠 addTargetOffsetToAbsolute
    bool bSnapAfterMove = false;             // 20261005 ZJH 下发到位后是否进入下一轮拍照（false：下发后直接回成功）
    bool bReply = false;                     // 20261005 ZJH 本轮是否回复 PLC（MoveAndSnap 末轮的回复由 bSnapAfterMove=false 表示）
    bool bReplySuccess = false;              // 20261005 ZJH 回复的结果（成功 / 失败）
    bool bReplyWithBackupAbs = false;        // 20261005 ZJH 回复是否附带「补偿后绝对位」（写 B+72）
    int nReportTimes = 0;                    // 20261005 ZJH 过程信息里记的次数（结束时 = i，其余 = i+1）
};

// 20261005 ZJH 决定第 nRound 轮（0 起）的动作。nRound 必须在 [0, M] 内（BV 循环 for i = 0…M）。
// M < 0 时 BV 循环一轮不跑就回成功（没对位却报成功，§4.1 第 2 条），本库返回 InvalidArgument（【修】）。
// 参数: cfg - 配置；nRound - 轮次 i；poseProduct / posePlatform - 本轮求解的原始偏差；pOut - 输出
// 返回: Ok；InvalidArgument（输出空、M < 0、nRound 越界）
AlignStatus decideIterateRound(const IterateConfig& cfg, int nRound, const Pose& poseProduct, const Pose& posePlatform,
                               IterateDecision* pOut);

// 20261005 ZJH 一轮求解得到的原始偏差（模拟用）
struct IterateRoundOffsets {
    Pose poseProduct;   // 20261005 ZJH 产品偏差（原始）
    Pose posePlatform;  // 20261005 ZJH 平台偏差（原始）
};

// 20261005 ZJH 一次完整迭代的轨迹（模拟结果）
struct IterateTrace {
    int nSnaps = 0;                          // 20261005 ZJH 拍对象次数（= 进入的轮数）
    int nMoves = 0;                          // 20261005 ZJH 下发 MMVA 次数（含末步补偿那一次）
    bool bSuccess = false;                   // 20261005 ZJH 回复是否成功
    bool bFailNumOver = false;               // 20261005 ZJH 失败原因是 eMulAlignNumOver
    int nReportTimes = 0;                    // 20261005 ZJH 记录的次数
    std::vector<IterateAction> vecActions;   // 20261005 ZJH 每轮动作
};

// 20261005 ZJH 按逐轮偏差模拟整个 FAAL 循环（不含超限与通信失败——那两类由引擎在每次判定 / 下发时处理）。
// vecRounds[i] 是第 i 轮拍照后求解得到的偏差；需要的轮数超出 vecRounds 时返回 NotEnoughPoints。
// 返回: Ok；InvalidArgument（输出空、M < 0）；NotEnoughPoints
AlignStatus simulateIterate(const IterateConfig& cfg, const std::vector<IterateRoundOffsets>& vecRounds, IterateTrace* pTrace);

// ---------------------------------------------------------------------------
// 20261005 ZJH 拍对象时的当前轴位从哪来（S-ITR-06；03 §1.5 决策表、04 §5.3，FOBJ XVA:20343-20390、FOBC XVA:21859-21904）
// ---------------------------------------------------------------------------

// 20261005 ZJH 轴位来源
enum class ObjectAxisSource : int {
    LastMoveAbsolute = 0,  // 20261005 ZJH 用视觉记录的当前位 m_CurPlatformAxisPos（上一轮 MMVA 下发并到位的绝对位），不通信
    ReadPlc = 1,           // 20261005 ZJH 通信读 PLC 当前轴位（寄存器协议读 B+14，CommuciateGetPlatformAxisAbsPos）
    CachedObjectAxis = 2,  // 20261005 ZJH 复制已缓存的对象轴位 m_vpObjectPlatformAxisPos[首位置]；缓存为空由引擎判失败
    CommandParam = 3,      // 20261005 ZJH 用指令参数自带的轴位（CommParamGetPlatformAxisAbsPos）
};

// 20261005 ZJH 决策输入（都是引擎在拍对象那一刻的状态）
struct ObjectAxisSourceInput {
    bool bAskStagePosEachMove = true;     // 20261005 ZJH 平台选项 AskStagePosEachMove（结构缺省 1，S-CFG-12）
    bool bAutoAlign = false;              // 20261005 ZJH m_bAutoAlign：处于 FAAL / FAAC / FCNT 等自驱闭环（FCNT 结束后会遗留为真，03 §7 Q3）
    int nAlignTime = 0;                   // 20261005 ZJH m_nAlignTime：闭环第几次拍对象，1 起（FAAL 循环里 = i + 1，XVA:57984）
    bool bObjectPosSame = false;          // 20261005 ZJH 平台选项 m_bObjectPosSame（对象各位置共用一个拍照轴位）
    bool bCmdParamAxisPosEnable = false;  // 20261005 ZJH m_bCmdParamAxisPosEanble：本条指令自带 XYD 轴位
};

// 20261005 ZJH 按 BV 的判断顺序选轴位来源（第一条命中即返回）：
//   ① ¬AskStagePosEachMove ∧ 自驱 ∧ nAlignTime > 1 → LastMoveAbsolute（S-ITR-06 / 03-AC-33：第 2 轮起不读 PLC）；
//   ② ObjectPosSame：AskStagePosEachMove ∧ 自驱 ∧ nAlignTime > 1 → ReadPlc，否则 → CachedObjectAxis；
//   ③ 指令自带轴位：自驱 ∧ nAlignTime > 1 → ReadPlc，否则 → CommandParam；
//   ④ 其余 → ReadPlc。
// 缺省（AskStagePosEachMove=1、无 ObjectPosSame、指令不带轴位）每轮都读 B+14。联得定制协议改走 _LianDe 读法（P7，不在此）
ObjectAxisSource selectObjectAxisSource(const ObjectAxisSourceInput& in);

// 20261005 ZJH MMVA 到位后视觉记下的当前位 m_CurPlatformAxisPos（XVA:58337-58361）：
//   XYPD：X、Y 取下发的绝对位，D 取对象拍照轴位的 D（「D 角度不累加」；对象轴位由调用方按分离取 [K/2−1]、否则 [K−1]）；
//   其它平台：整组取下发的绝对位 A。
Axis3 currentAxisAfterMove(const Axis3& axisSent, const Axis3& axisObjectSnap, PlatformType eType);

}  // namespace quartz::align
