#pragma once
// 20260913 ZJH H2 P1：SPC 的**纯算术**层（设计 §7）。这里没有 Qt 部件、没有 HALCON、没有任何状态，
// 于是每一条公式都能在单元用例里用手算值钉住——SPC 里最容易错的恰恰是常数与口径，
// 而这两样都照不出"自洽往返"式的判据（算错的常数往返依然自洽）。
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260913 ZJH n=2 的标准 SPC 常数（设计 §7 的常数表）。写成具名常量而不是散落的字面量：
// 评审只要核对这三行就够，不必在实现里逐处找
constexpr double kSpcD2 = 1.128;     // 移动极差 → σ 的换算：σ̂ = MR̄/d₂
constexpr double kSpcA2I = 2.660;    // I 图限线系数 = 3/d₂
constexpr double kSpcD4 = 3.267;     // MR 图 UCL 系数（n=2 时 D₃=0，LCL 恒为 0）

// 20260913 ZJH 一条 I-MR 图的中心线与限线。bValid 为假表示点数不足，界面据此显示「基线中 N/M」
struct SpcLimits {
    bool   bValid = false;
    double dCenter = 0.0;        // X̄
    double dMrBar = 0.0;         // MR̄
    double dSigmaWithin = 0.0;   // σ̂ = MR̄/d₂；全同值时为 0（合法，不是错误）
    double dUclI = 0.0;
    double dLclI = 0.0;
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
// 每个指标各带一个 bHasXxx：σ=0、规格单边或两侧都不限时**不显示**，而不是给 0 或无穷大
struct SpcCapability {
    bool   bHasCp = false;   double dCp = 0.0;
    bool   bHasCpk = false;  double dCpk = 0.0;
    bool   bHasPp = false;   double dPp = 0.0;
    bool   bHasPpk = false;  double dPpk = 0.0;
    bool   bOneSided = false;          // 只有一侧规格限，Cpk/Ppk 是单边值
    double dMean = 0.0;
    double dSigmaOverall = 0.0;        // 样本标准差，n−1 分母
};

SpcCapability computeCapability(const QVector<double>& vecValues, const SpcLimits& limits,
                                double dLsl, double dUsl);

}
