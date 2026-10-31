#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 3 条）：P 参数解码（S-REG-05、S-REG-06、S-REG-07、03-AC-08/10/11、05-AC-10/11）。
//
// 规格：03 §1.3（1 起编号、PLC 写 0 变 −1、拍完即对位、对位族复用字段）、§1.4（位置码）、§1.5（候补起始规则 S）；05 §5.2–5.3。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）分发器 1436-5565（P−1 与例外）、1852-1867（拍完即对位）、1955-1958（多目标钳位）、
//     3113-3209 / 3310-3435 / 3569-3736（对位族复用字段）、14160-14337（FTGT 位置码）。
// 要点：
//   · 位置号、模板号、补偿号、标定号、扩展号、品种号几乎都按「P−1」用；**PLC 填 0 得 −1，原样往下游传，绝不改成 0**；
//   · 不减 1 的只有规格列出的例外（类型、角度号、数量、开关与模式、FCHK 的 P1）；
//   · 钳位只有规格列出的几处（多目标号、FDRP/FDRS/FGTH 扩展号、FVPC 模式、FGLU P2/P3、FMCO 数量）；
//   · 位置码 = P1−1，按 03 §1.4 表展开成位置集合；不支持的码返回错误（BV 多数**不回复**，由引擎按「设计内不回复」处理）。
// 本文件是纯函数，不做通信、不持有状态（多目标号的「沿用上一次」由调用方传入上一次的值）。
// ============================================================================
#include "BvCommandTable.h"   // BvCmd
#include <array>              // std::array：P1..P5
#include <vector>             // std::vector：位置集合

namespace quartz::align {

// 20261005 ZJH 多目标槽数（BV MUTITARGETMAXNUM=8）：多目标号越出 [0,8) 归 0
inline constexpr int kBvMultiTargetMax = 8;
// 20261005 ZJH 候补模板数（OBJECTCANDIDATENUM = TARGETCANDIDATENUM = 5）
inline constexpr int kBvCandidateNum = 5;
// 20261005 ZJH 位置码里的掩码起点：码 ≥ 256（即 P1 ≥ 257）按位选位置，m = 码 − 255
inline constexpr int kBvPositionMaskBase = 256;

// 20261005 ZJH 一个 P 槽的解码方式（只决定「减不减 1、怎么展开」；取值的业务含义由引擎解释）
enum class BvParamKind {
    Unused,             // 20261005 ZJH 该槽不用（PLC 填 0；合帧带轴的指令 P3..P5 位置在寄存器协议下也不用）
    Index,              // 20261005 ZJH 1 起编号：下游用 P−1，P=0 原样得 −1（S-REG-05）
    Raw,                // 20261005 ZJH 不减 1 的例外：原值（类型、角度号、数量、开关与模式、FCHK 的 P1）
    PositionCode,       // 20261005 ZJH 位置码：P−1 再按 03 §1.4 展开（bvDecodePositionCode）
    CandidateStart,     // 20261005 ZJH 起始候补：P−1 再按规则 S（bvDecodeCandidateStart）
    AlignAfterSearch,   // 20261005 ZJH 拍完即对位码 v：原值，按 05 §5.3 解（bvDecodeAlignAfterSearch）
    Special             // 20261005 ZJH 有独立编码（FTOC、FCBP、FALP 的 P2、FGLU、产品管理…），P1 不展开，到对应期次再定
};

// 20261005 ZJH 查 eCmd 的第 nSlot 个参数（1..5）怎么解。表外指令或槽号越界返回 Unused
BvParamKind bvParamKind(BvCmd eCmd, int nSlot);

// 20261005 ZJH 1 起编号的下标：P−1（P=0 → −1，绝不钳到 0）
inline int bvParamIndex(int nRaw) { return nRaw - 1; }

// 20261005 ZJH 钳位例外（S-REG-05，逐条对应规格）
int bvClampMultiTarget(int nIndex);             // 20261005 ZJH 多目标号越出 [0,8) → 0（VA.cpp:1955-1958）
int bvClampExtension(int nIndex, int nMaxNum);  // 20261005 ZJH FDRP / FDRS / FGTH 扩展号越出 [0, MaxNum] → 0
int bvClampFvpcMode(int nMode);                 // 20261005 ZJH FVPC 模式越出 0..4 → 0
int bvFgluP2(int nRaw);                         // 20261005 ZJH FGLU 的 P2 ≤ 0 → 1
int bvFgluP3(int nRaw);                         // 20261005 ZJH FGLU 的 P3 ∉ 1..5 → 3
int bvFmcoCount(int nRaw);                      // 20261005 ZJH FMCO 的 P1 < 1 → 取绝对值

// 20261005 ZJH 起始候补（03 §1.5 规则 S）：P−1 ∈ [0,5) 取它本身；P−1 == 9（PLC 发 10）取该位置上次成功的模板；其余取 0
struct BvCandidateStart {
    bool bUseLastSuccess = false;   // 20261005 ZJH 用上次成功的模板号（引擎按位置查 m_vnXxxSearchSuccessPatIndex）
    int nIndex = 0;                 // 20261005 ZJH 起始候补下标（bUseLastSuccess 时无意义）
};
BvCandidateStart bvDecodeCandidateStart(int nRaw);  // 20261031 ZJH 按规则 S 解出起始候补

// 20261005 ZJH 拍完即对位（05 §5.3、03 §1.3.4、S-REG-07）
enum class BvAlignAfterSearchType {
    None,       // 20261005 ZJH 不对位，只回 R（v = 0、100、负数，或选项 EnableAlignAfterSearch 关）
    Absolute,   // 20261005 ZJH 1 ≤ v ≤ 99：补偿号 v−1，回绝对目标轴位（GetAlignPlatformMovementResults）
    Relative    // 20261005 ZJH v > 100：补偿号 v−101，回相对偏差（GetAlignPlatformPosOffset）
};
// 20261031 ZJH 拍完即对位的解码结果
struct BvAlignAfterSearch {
    BvAlignAfterSearchType eType = BvAlignAfterSearchType::None;   // 20261005 ZJH 对位方式（BV m_nAlignType 1 / 2 / −1）
    int nOffsetIndex = -1;                                         // 20261005 ZJH 补偿号（None 时 −1）
};
// 20261005 ZJH v = FTGT/FOBJ 的 P4、FTGC/FOBC 的 P5；bEnabled = 平台选项 EnableAlignAfterSearch。
// 注：BV 执行体随后的实参错位（X-23：用零补偿、扩展号 = 补偿号）是引擎的事（QU-05 开关），这里只给规格意义上的解码
BvAlignAfterSearch bvDecodeAlignAfterSearch(int v, bool bEnabled);

// 20261005 ZJH 位置码展开的选项
struct BvPositionOptions {
    int nPositionNum = 2;              // 20261005 ZJH 工位位置数 N
    int nTargetVirtualMode = -1;       // 20261005 ZJH 目标 2VS4 虚拟模式 0..3（系统与产品都开时才填）；−1 = 不启用
    int nObjectVirtualMode = -1;       // 20261005 ZJH 对象 2VS4 虚拟模式 0..3；−1 = 不启用
    bool bDispensingPlatform = false;  // 20261005 ZJH 点胶平台：FTGC 码 11 取前半
    int nFspeType = 0;                 // 20261005 ZJH FSPE 的类型（P1）：码 19 时 0 取后半、1 取前半
    bool bFafoTargetStep = true;       // 20261005 ZJH FAFO 码 11：目标步取后半、对象步取前半
};

// 20261005 ZJH 展开结果
struct BvPositionSet {
    std::vector<int> vecPos;     // 20261005 ZJH 位置下标（按 BV 生成顺序）；可能为空（如 N=2 时码 19 的 N/4=0 个）
    int nDistanceIndex = 0;      // 20261005 ZJH 码 19 / 20 时置的距离检查索引（FTGT 置目标侧、FOBJ 置对象侧；20261006 ZJH P2-2b 评审 m7：FTGC / FOBC 不置）；0 = 不置
};

// 20261005 ZJH 展开失败的原因
enum class BvPositionError {
    Ok,               // 20261005 ZJH 成功
    NotSupported,     // 20261005 ZJH 该指令不支持这个码（eCmdParamIsError；BV 多数不回复）
    BadVirtualMode    // 20261005 ZJH 码 11 遇到非法的虚拟模式值（BV return FALSE 且不回复）
};

// 20261005 ZJH 位置码展开（03 §1.4 表）：nP1 = PLC 发的原值（码 = P1−1）。
// 注意：单个位置的码（0–3、9/10、14–17）BV 不在这里核对是否 < N（下游搜索时才失败），本函数同样原样给出
BvPositionError bvDecodePositionCode(BvCmd eCmd, int nP1, const BvPositionOptions& opts, BvPositionSet* pOut);

// 20261005 ZJH 对位族的复用字段（03 §1.3.5；VA.cpp 3113-3209 FACO、3310-3435 FAAL、3569-3736 FAAC）
struct BvAlignFamilyOptions {
    bool bMultiTarget = false;          // 20261005 ZJH 系统选项 m_bEnableMutiTarget
    bool bMultiCalibExtension = false;  // 20261005 ZJH 平台 m_bEnableMultiCalibExtension（多扩展）
    bool bAlignExProduct = false;       // 20261005 ZJH 平台选项 m_bAlignExProduct（FAAL/FVAL/FAAC/FXYA 取扩展号还要它）
    int nPrevMultiTargetIndex = 0;      // 20261005 ZJH 上一次的多目标号（多目标关时 BV 不改这个成员，沿用旧值）
};
// 20261031 ZJH 对位族指令解出来的各个号
struct BvAlignFamilyParams {
    int nOffsetIndex = 0;            // 20261005 ZJH 对位补偿号 = P1−1（−1 = 只用基础补偿）
    int nBenchOffsetIndex = 0;       // 20261005 ZJH 下料补偿号（FACO/FALG/FAAL 缺省 0；FAAC/FXYA 缺省 −1）
    int nMultiTargetIndex = 0;       // 20261005 ZJH 多目标号（已按 [0,8) 钳位）
    int nExProductIndex = 0;         // 20261005 ZJH 扩展号（缺省 0）
    int nTarFixOffsetIndex = 0;      // 20261005 ZJH 目标固定补偿号（缺省 0）
    int nStartCandidate = 0;         // 20261005 ZJH 起始候补 = P2−1（只有 FAAC / FXYA 有；规则 S 由执行体再套）
    bool bBenchAndTarFixUsed = true;  // 20261005 ZJH FXYA 把下料补偿号与目标固定补偿号丢弃（03 §2.20）
};
// 20261005 ZJH eCmd ∈ {FACO, FALG, FAAL, FVAL, FAAC, FXYA}；其它指令返回 false
bool bvDecodeAlignFamily(BvCmd eCmd, const std::array<int, 5>& anP, const BvAlignFamilyOptions& opts, BvAlignFamilyParams* pOut);

}  // namespace quartz::align
