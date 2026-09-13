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

}
