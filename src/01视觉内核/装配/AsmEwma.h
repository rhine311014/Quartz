#pragma once
// ============================================================================
// 20261012 ZJH Q7 贴后复检闭环——EWMA 偏置（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md；《机器视觉探索》§2.3）。
// 20261012 ZJH 纯逻辑：滤波更新、保护（合理范围、单次 / 总量限幅）、口径换算。不碰引擎变量、不碰线程。
//
// 20261012 ZJH 口径（全部在平台坐标系、BV 标准方向：X 右、Y 下、D 顺时针为正；mm / °）：
//   · E = 实际 − 理想 = −P_raw（对位求解的原始产品偏差 P_raw = 目标 − 对象），由复检在**不含 B** 的理想位置上算；
//   · B_k = B_{k−1} + λ·E_k（增量写法，裁定 Q7-R1）。瞄准 理想 − B_{k−1}、实际落在瞄准 + d 时 E_k = d − B_{k−1}，B → d；
//     原稿的 (1−λ)B + λE 配这个 E 只收敛到 d / 2；复检若不剔 B，E 恒等于 d、B 线性发散——两者缺一都不对；
//   · 施加：目标整体做「−B」（补偿第⑥步），对象最后落在「理想 − B」。
// 20261012 ZJH Q7 评审 A-I1：一次瞄准（「计算」或闭环对位成了）只给一次复检进滤波——瞄准时记「令牌」（这一次扣的 B），
// 复检用掉它；全流程里的复检紧跟着闭环（贴合之前），缺省不进。否则同一件进两次，B 收敛到 d / 2
// ============================================================================
#include "AlignTypes.h"   // 20261012 ZJH align::Pose、PlatformParam

#include <QString>

namespace quartz::assembly {

// 20261012 ZJH 设置（补偿节点参数「EWMA 偏置」一组；改了就生效）
struct AsmEwmaSettings {
    bool bOn = false;            // 20261012 ZJH 开关（缺省关，裁定 Q7-R4）
    double dLambda = 0.2;        // 20261012 ZJH λ（0 < λ ≤ 1；推荐 0.15–0.25）
    double dRangeMm = 0.5;       // 20261012 ZJH 合理范围：E 的 X / Y 绝对值超过它这一件不进滤波（mm）
    double dRangeDeg = 0.5;      // 20261012 ZJH 合理范围：E 的角度（°）
    double dStepMm = 0.02;       // 20261012 ZJH 单次限幅：B 一次最多变多少（X / Y，mm）
    double dStepDeg = 0.02;      // 20261012 ZJH 单次限幅：角度（°）
    double dMaxMm = 0.1;         // 20261012 ZJH 总量限幅：|B| 的 X / Y 最多多少（mm）
    double dMaxDeg = 0.1;        // 20261012 ZJH 总量限幅：角度（°）
    bool bFullRecheck = false;   // 20261012 ZJH Q7 评审 A-I1：全流程里的复检也进滤波（缺省关：那一拍在贴合之前）
};

// 20261012 ZJH Q7 评审 A-M7：最近一次归零的原因（存进状态，检查器 / 看板据此说「上次归零：…」）
enum class AsmEwmaReset : int {
    None = 0,           // 20261012 ZJH 没归零过
    Manual = 1,         // 20261012 ZJH 手动清零（检查器）
    Recalibrated = 2,   // 20261012 ZJH 重新标定（存标定那一步）
    CalibChanged = 3,   // 20261012 ZJH 读入时发现标定或拍照位置换了
};

// 20261012 ZJH 状态（引擎变量里按工位 × 品种存，落盘）
struct AsmEwmaState {
    align::Pose poseBias;        // 20261012 ZJH B：当前估计的系统偏差（E 的口径）
    int nUpdates = 0;            // 20261012 ZJH 进过滤波的件数（清零时归 0）
    bool bHasLast = false;       // 20261012 ZJH 有过一次复检的 E（进没进滤波都记）
    align::Pose poseLastE;       // 20261012 ZJH 最近一次复检的 E
    qint64 nUpdatedMs = 0;       // 20261012 ZJH 最近一次更新 B 的时刻（墙钟毫秒；0 = 没更新过）
    // 20261012 ZJH Q7 评审 A-I3：B 学的时候那份标定的指纹（各拍照位置的点号 / 用途 / 相机 + 标定数值与时刻的哈希）；
    // 读入品种时与现在的指纹比，不同就作废（裁定 Q7-R6；只比是不是同一份，不比先后）
    QString strCalibKey;
    // 20261012 ZJH Q7 评审 A-I1：瞄准令牌——最近一次「计算 / 闭环对位」成了、还没被复检用过；poseAimBias 是那一次扣的 B（更新从它起算）
    bool bAimValid = false;
    align::Pose poseAimBias;
    int nResetKind = 0;          // 20261012 ZJH Q7 评审 A-M7：最近一次归零的原因（AsmEwmaReset）
    qint64 nResetMs = 0;         // 20261012 ZJH 最近一次归零的时刻（墙钟毫秒）
    // 20261012 ZJH 全零（文件里不写这一段：关着的工位文件逐字节不变，裁定 Q7-R4）
    bool isEmpty() const;
};

// 20261012 ZJH 一次更新的结论
struct AsmEwmaStep {
    AsmEwmaState state;          // 20261012 ZJH 更新后的状态（没进滤波时只改「最近一次 E」）
    bool bUsed = false;          // 20261012 ZJH 这一件进了滤波
    bool bClamped = false;       // 20261012 ZJH 截了（单次或总量）
    QString strWhy;              // 20261012 ZJH 没进的原因 / 截了哪条（已翻译；进了且没截时空）
};

// 20261012 ZJH 设置的校验：λ 在 (0, 1]、合理范围与两种限幅都要是正数。不合法返回假并说原因
bool asmEwmaSettingsValid(const AsmEwmaSettings& set, QString* pWhy);

// 20261012 ZJH Q7 评审 A-I2：施加前把 B 逐轴截到当前的总量限幅（限幅改小当场生效；读盘读来的超大 B 也截住）
align::Pose asmEwmaClampBias(const align::Pose& poseBias, const AsmEwmaSettings& set);

// 20261012 ZJH Q7 评审 A-M7：归零后的状态——整段清空，只留「最近一次归零」的原因与时刻
AsmEwmaState asmEwmaResetState(AsmEwmaReset eKind, qint64 nNowMs);

// 20261012 ZJH 更新一次：B_k = B_{k−1} + λ·E_k。非有限数、任一轴超出合理范围不进（只记「最近一次 E」）；
// 增量逐轴截到单次限幅、结果逐轴截到总量限幅（截了在 strWhy 里说）。设置不合法当没开（不进、说原因）
AsmEwmaStep asmEwmaUpdate(const AsmEwmaState& s, const align::Pose& poseE, const AsmEwmaSettings& set, qint64 nNowMs);

// 20261012 ZJH 原始产品偏差（P_raw = 目标 − 对象）→ E（实际 − 理想）
align::Pose asmEwmaEOfRaw(const align::Pose& poseProductRaw);

// 20261012 ZJH B 换成复检对外残差的口径（输出版 P_out：×轴向、XDPY 翻 Y）——不补偿时复检会读到的残差。
// A 面散点上与残差点同口径地画 B 用
align::Pose asmEwmaBiasAsResidual(const align::Pose& poseBias, const align::PlatformParam& plat);

// 20261012 ZJH Q7-T4 B 学过没有：件数大于零或 B 不是零（只记了「最近一次 E」的不算——B 还是零，标定换了也没什么可作废）
bool asmEwmaLearned(const AsmEwmaState& s);

// 20261012 ZJH Q7-T4 B 的数字「(x, y, d°)」（4 位小数，不含文字；审计、告警、子步共用）
QString asmEwmaBiasText(const align::Pose& poseBias);

// 20261012 ZJH Q7-T4 归零记一条审计（照旧中文）：「EWMA 偏置 <工位>/<品种>」从「B = …，n 件」到 strTo。
// 20261012 ZJH Q7 评审 B-Q2：strActor 空 = 记在当前登录的人头上（手动清零）；自动归零给「系统（…）」
void asmEwmaAuditReset(const QString& strStation, const QString& strProduct, const AsmEwmaState& old, const QString& strTo,
                       const QString& strActor = QString());

}   // namespace quartz::assembly
