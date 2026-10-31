#pragma once
// 20260913 ZJH H2 P1：SPC 的**纯算术**层（设计 §7）。这里没有 Qt 部件、没有 HALCON、没有任何状态，
// 于是每一条公式都能在单元用例里用手算值钉住——SPC 里最容易错的恰恰是常数与口径，
// 而这两样都照不出"自洽往返"式的判据（算错的常数往返依然自洽）。
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::ui {

// 20260913 ZJH n=2 的标准 SPC 常数（设计 §7 的常数表）。写成具名常量而不是散落的字面量：
// 评审只要核对这三行就够，不必在实现里逐处找
constexpr double kSpcD2 = 1.128;     // 移动极差 → σ 的换算：σ̂ = MR̄/d₂
constexpr double kSpcA2I = 2.660;    // I 图限线系数 = 3/d₂
constexpr double kSpcD4 = 3.267;     // MR 图 UCL 系数（n=2 时 D₃=0，LCL 恒为 0）

// 20260913 ZJH 一条 I-MR 图的中心线与限线。bValid 为假表示点数不足，界面据此显示「基线中 N/M」
struct SpcLimits {
    bool   bValid = false;       // 20261031 ZJH 限线是否已算出，点数不足 2 时为假
    double dCenter = 0.0;        // X̄
    double dMrBar = 0.0;         // MR̄
    double dSigmaWithin = 0.0;   // σ̂ = MR̄/d₂；全同值时为 0（合法，不是错误）
    double dUclI = 0.0;          // 20261031 ZJH I 图上控制限 = X̄ + A2·MR̄
    double dLclI = 0.0;          // 20261031 ZJH I 图下控制限 = X̄ − A2·MR̄
    double dUclMr = 0.0;         // MR 图 LCL 恒为 0，不单独存
    int    nPoints = 0;          // 参与计算的单值点数
};

// 20260913 ZJH 从一段单值序列算 I-MR 限线。少于 2 点返回 bValid=false（一个移动极差都算不出来）
SpcLimits computeLimits(const QVector<double>& vecValues);

// 20260913 ZJH 规格限的「不限」哨兵，与 abi::CheckItem 同一口径（±1e9）。
// 不复用 CheckItem::unlimited 是为了让本文件保持零依赖（它在 abi 里，拖进来会把 abi 的头文件链带进纯算术层）
bool specUnlimited(double d);

// 20260913 ZJH 工序能力（设计 D-7）：Cp/Cpk 用**组内** σ̂（MR̄/d₂，回答"过程稳定时能力如何"），
// Pp/Ppk 用**整体**样本标准差 s（回答"这批实际做出来如何"）。两者差得远本身就是过程不稳的信号，
// 所以要摆在一起给，而不是二选一。
// 20260913 ZJH 复审修复轮 2：**均值也要分两套**，不能只分 σ 不分均值——Cp/Cpk 配**基线中心**
// （limits.dCenter，冻结时的 X̄），Pp/Ppk 配**整体均值**（本缓冲全部点自己的样本均值）。
// 此前的实现两组指标都悄悄用了基线中心，过程发生偏心（均值漂离基线）时 Ppk 会被基线中心"接住"，
// 算出来与 Cpk 同一个居中假设，白白看不出偏心——而"捕捉基线冻结之后发生的偏移"正是 Ppk 相对
// Cpk 存在的全部价值，用错均值等于把这条指标废掉。
// 每个指标各带一个 bHasXxx：σ=0、规格单边或两侧都不限时**不显示**，而不是给 0 或无穷大
struct SpcCapability {
    bool   bHasCp = false;   double dCp = 0.0;  // 20261031 ZJH Cp：组内 σ 下的潜在能力，两侧规格都有才算
    bool   bHasCpk = false;  double dCpk = 0.0;  // 20261031 ZJH Cpk：组内 σ 配基线中心的实际能力
    bool   bHasPp = false;   double dPp = 0.0;   // 20261031 ZJH Pp：整体 σ 下的潜在性能，两侧规格都有才算
    bool   bHasPpk = false;  double dPpk = 0.0;  // 20261031 ZJH Ppk：整体 σ 配整体均值的实际性能
    bool   bOneSided = false;          // 只有一侧规格限，Cpk/Ppk 是单边值
    double dMean = 0.0;                // **基线中心线**（= limits.dCenter），供 Cp/Cpk 使用
    // 20260913 ZJH **本缓冲全部点的样本均值**（不是基线中心），供 Pp/Ppk 使用。
    // 界面上「均值」一词后面必须接这个字段，不是 dMean——过程漂移时 dMean 仍停在冻结值，
    // 照旧显示会被操作员读成"现在的平均值"，是误导
    double dMeanOverall = 0.0;
    double dSigmaOverall = 0.0;        // 样本标准差，n−1 分母，离差相对 dMeanOverall 而非 dMean
};

// 20261031 ZJH 由单值序列、已冻结的限线和规格上下限算 Cp / Cpk / Pp / Ppk，规格传 ±1e9 表示该侧不限
SpcCapability computeCapability(const QVector<double>& vecValues, const SpcLimits& limits,
                                double dLsl, double dUsl);

// 20260913 ZJH 判异规则（Nelson 编号，设计 D-4）。缺省只开 ①②③⑤ 四条：
// 八条全开时误报率叠加到约每 90 点一次（单看 ① 是 1/370），几次假警之后操作员就再不看这张图了。
// 其余四条实现但默认关，留给需要的现场自己开
enum class SpcRule {
    R1Beyond3Sigma = 1,      // 1 点超 3σ
    R2NineSameSide,          // 连续 9 点在中心线同侧
    R3SixTrend,              // 连续 6 点单调升或降
    R4FourteenAlternating,   // 连续 14 点上下交替
    R5TwoOfThree,            // 连续 3 点中 2 点超同侧 2σ
    R6FourOfFive,            // 连续 5 点中 4 点超同侧 1σ
    R7FifteenInC,            // 连续 15 点全在 ±1σ 内
    R8EightOutC,             // 连续 8 点全在 ±1σ 外
};
constexpr int kSpcRuleCount = 8;  // 20261031 ZJH 判异规则总条数，与枚举 R1 到 R8 对应

// 20261031 ZJH 规则在启用掩码里的位：R1 占第 0 位，依次往上
constexpr quint32 spcRuleBit(SpcRule rule) { return 1u << (static_cast<int>(rule) - 1); }
// 20261031 ZJH 缺省启用的四条规则 ①②③⑤，其余默认关
constexpr quint32 kSpcDefaultRuleMask =
    spcRuleBit(SpcRule::R1Beyond3Sigma) | spcRuleBit(SpcRule::R2NineSameSide) |
    spcRuleBit(SpcRule::R3SixTrend) | spcRuleBit(SpcRule::R5TwoOfThree);

// 20260913 ZJH 评估**以 vecRecent 末点结尾**的窗口命中了哪些规则。
// 传"最近若干点"而不是"整个序列 + 下标"：这样函数保持纯粹、用例能精确构造边界序列，
// 而调用方（SpcStore）本来就有现成的环形缓冲可以切片。窗口不足规则所需长度时该规则自然不报。
// limits.bValid 为假（基线未冻结）时返回空——基线还没定就报警是假警
QVector<SpcRule> evaluateRules(const QVector<double>& vecRecent, const SpcLimits& limits, quint32 nEnabledMask);

// 20260913 ZJH 规则的中文短语，界面直接显示（顶栏提示要说清命中的是哪一条）
QString spcRuleName(SpcRule rule);

}
