#include "AsmEwma.h"

#include "AlignOutput.h"   // 20261012 ZJH align::productOffsetOutput（原始产品偏差 → 输出版）
#include "Audit.h"         // 20261012 ZJH Q7-T4 foundation::Audit：归零记审计
#include "Logger.h"        // 20261012 ZJH Q7 评审 B-Q2：自动归零的审计写明「系统（…）」

#include <QCoreApplication>
#include <algorithm>
#include <cmath>

namespace quartz::assembly {

namespace {

// 20261012 ZJH 截到 [−dMax, dMax]；截了置 *pbClamped
double clampAbs(double dValue, double dMax, bool* pbClamped) {
    if (dValue > dMax) {   // 20261012 ZJH 超上限
        *pbClamped = true;  // 20261012 ZJH 记下截了
        return dMax;       // 20261012 ZJH 返回上限
    }
    if (dValue < -dMax) {  // 20261012 ZJH 超下限
        *pbClamped = true;  // 20261012 ZJH 记下截了
        return -dMax;      // 20261012 ZJH 返回下限
    }
    return dValue;         // 20261012 ZJH 返回原值：没截
}

// 20261012 ZJH 位姿的一句话（mm 3 位以上、° 4 位）
QString poseText(const align::Pose& p) {
    return QStringLiteral("(%1, %2, %3°)").arg(p.dX, 0, 'f', 4).arg(p.dY, 0, 'f', 4).arg(p.dDeg, 0, 'f', 4);   // i18n: skip（数值拼接）
}

}   // namespace

// 20261031 ZJH EWMA 状态是不是全空（从没学过、也没归零过）
bool AsmEwmaState::isEmpty() const {
    // 20261012 ZJH 全零才算空：B、件数、最近一次 E、更新时刻、标定指纹、瞄准令牌、归零说明都没有
    return poseBias.dX == 0.0 && poseBias.dY == 0.0 && poseBias.dDeg == 0.0 && nUpdates == 0 && !bHasLast && nUpdatedMs == 0 && strCalibKey.isEmpty()
           && !bAimValid && poseAimBias.dX == 0.0 && poseAimBias.dY == 0.0 && poseAimBias.dDeg == 0.0 && nResetKind == 0 && nResetMs == 0;
}

// 20261031 ZJH 核 EWMA 设置：λ 在 (0, 1]，合理范围与两种限幅都是正数
bool asmEwmaSettingsValid(const AsmEwmaSettings& set, QString* pWhy) {
    // 20261012 ZJH λ 在 (0, 1]：0 不更新；1 < λ < 2 过冲（来回摆着收敛）、λ ≥ 2 发散——这里封顶 1
    if (!std::isfinite(set.dLambda) || set.dLambda <= 0.0 || set.dLambda > 1.0) {
        // 20261031 ZJH 说清 λ 现在是多少
        if (pWhy) *pWhy = QCoreApplication::translate("AsmEwma", "EWMA 的 λ 要在 0 到 1 之间（现在 %1）").arg(set.dLambda);
        return false;   // 20261012 ZJH 返回不合法：λ
    }
    // 20261012 ZJH 合理范围与两种限幅都要是正数（0 = 一件都进不了 / B 永远是 0，等于没开却显示开着）
    const double arrPos[6] = {set.dRangeMm, set.dRangeDeg, set.dStepMm, set.dStepDeg, set.dMaxMm, set.dMaxDeg};
    for (double d : arrPos) {  // 20261031 ZJH 六个范围 / 限幅逐个核
        if (!std::isfinite(d) || d <= 0.0) {  // 20261031 ZJH 有一个不是正的有限数就不合法
            // 20261031 ZJH 原因只说总的，不点名哪一项
            if (pWhy) *pWhy = QCoreApplication::translate("AsmEwma", "EWMA 的合理范围与限幅都要大于 0");
            return false;   // 20261012 ZJH 返回不合法：范围 / 限幅
        }
    }
    return true;   // 20261012 ZJH 返回合法
}

// 20261031 ZJH 走一步 EWMA：核设置与残差，按 λ 算增量并两级限幅，交回新状态与结论
AsmEwmaStep asmEwmaUpdate(const AsmEwmaState& s, const align::Pose& poseE, const AsmEwmaSettings& set, qint64 nNowMs) {
    AsmEwmaStep r;   // 20261012 ZJH 结论：缺省「没进」、状态原样
    r.state = s;     // 20261012 ZJH 从原状态起改
    // 20261012 ZJH 先记下这一件的 E（进没进都记：检查器与追踪看得到最近一次）
    const bool bFinite = std::isfinite(poseE.dX) && std::isfinite(poseE.dY) && std::isfinite(poseE.dDeg);   // 20261012 ZJH 三个都是有限数
    if (bFinite) {                   // 20261031 ZJH 残差是有限数才记成最近一次
        r.state.bHasLast = true;     // 20261012 ZJH 有过一次 E
        r.state.poseLastE = poseE;   // 20261012 ZJH 记下（非有限数不记：JSON 也存不下）
    }
    if (!set.bOn) {   // 20261012 ZJH 没开：不更新
        r.strWhy = QCoreApplication::translate("AsmEwma", "EWMA 偏置没开");   // 20261012 ZJH 原因
        return r;     // 20261012 ZJH 返回：没开
    }
    QString strBad;   // 20261012 ZJH 设置不合法的原因
    if (!asmEwmaSettingsValid(set, &strBad)) {   // 20261012 ZJH 设置坏了：当没开，说原因
        r.strWhy = strBad;   // 20261012 ZJH 原因
        return r;     // 20261012 ZJH 返回：设置不合法
    }
    if (!bFinite) {   // 20261012 ZJH 残差不是有限数：不进
        // 20261031 ZJH 原因：残差不是有限数
        r.strWhy = QCoreApplication::translate("AsmEwma", "复检残差不是有限数，这一件不进滤波");
        return r;     // 20261012 ZJH 返回：非有限数
    }
    // 20261012 ZJH 合理范围：任一轴超出这一件不进（多半是没放好 / 认错了，不是系统偏差）
    if (std::fabs(poseE.dX) > set.dRangeMm || std::fabs(poseE.dY) > set.dRangeMm || std::fabs(poseE.dDeg) > set.dRangeDeg) {
        // 20261031 ZJH 原因：残差超合理范围，带上残差与范围
        r.strWhy = QCoreApplication::translate("AsmEwma", "残差 %1 超出合理范围（±%2 mm / ±%3°），这一件不进滤波")
                       .arg(poseText(poseE)).arg(set.dRangeMm, 0, 'g', 4).arg(set.dRangeDeg, 0, 'g', 4);
        return r;     // 20261012 ZJH 返回：超出合理范围
    }
    // 20261012 ZJH 增量 λ·E，逐轴截到单次限幅
    bool bStepClamped = false;   // 20261012 ZJH 单次限幅截了
    // 20261031 ZJH 三轴各自乘 λ，按单次限幅截（mm 与度分开）
    const align::Pose poseDelta{clampAbs(set.dLambda * poseE.dX, set.dStepMm, &bStepClamped),
                                clampAbs(set.dLambda * poseE.dY, set.dStepMm, &bStepClamped),
                                clampAbs(set.dLambda * poseE.dDeg, set.dStepDeg, &bStepClamped)};
    // 20261012 ZJH B 加上增量，逐轴截到总量限幅
    bool bMaxClamped = false;    // 20261012 ZJH 总量限幅截了
    // 20261031 ZJH 旧 B 加增量，三轴各自按总量限幅截
    const align::Pose poseNew{clampAbs(s.poseBias.dX + poseDelta.dX, set.dMaxMm, &bMaxClamped),
                              clampAbs(s.poseBias.dY + poseDelta.dY, set.dMaxMm, &bMaxClamped),
                              clampAbs(s.poseBias.dDeg + poseDelta.dDeg, set.dMaxDeg, &bMaxClamped)};
    r.state.poseBias = poseNew;          // 20261012 ZJH 新的 B
    r.state.nUpdates = s.nUpdates + 1;   // 20261012 ZJH 进过滤波的件数
    r.state.nUpdatedMs = nNowMs;         // 20261012 ZJH 更新时刻
    r.bUsed = true;                      // 20261012 ZJH 进了
    r.bClamped = bStepClamped || bMaxClamped;   // 20261012 ZJH 截了（单次或总量）
    if (bStepClamped && bMaxClamped) {          // 20261031 ZJH 两种限幅都截了：都说
        // 20261031 ZJH 原因：单次与总量都截了，带上两种限幅
        r.strWhy = QCoreApplication::translate("AsmEwma", "单次更新与总量都截了（单次 ±%1 mm / ±%2°、总量 ±%3 mm / ±%4°）")
                       .arg(set.dStepMm, 0, 'g', 4).arg(set.dStepDeg, 0, 'g', 4).arg(set.dMaxMm, 0, 'g', 4).arg(set.dMaxDeg, 0, 'g', 4);
    } else if (bStepClamped) {                  // 20261031 ZJH 只截了单次增量
        // 20261031 ZJH 原因：单次截了
        r.strWhy = QCoreApplication::translate("AsmEwma", "单次更新截到 ±%1 mm / ±%2°").arg(set.dStepMm, 0, 'g', 4).arg(set.dStepDeg, 0, 'g', 4);
    } else if (bMaxClamped) {  // 20261031 ZJH 只截了总量
        // 20261031 ZJH 原因：总量截了
        r.strWhy = QCoreApplication::translate("AsmEwma", "偏置截到总量限幅 ±%1 mm / ±%2°").arg(set.dMaxMm, 0, 'g', 4).arg(set.dMaxDeg, 0, 'g', 4);
    }
    return r;   // 20261012 ZJH 返回：进了滤波
}

// 20261031 ZJH 由求解的原始产品偏差换出复检残差 E（取反）
align::Pose asmEwmaEOfRaw(const align::Pose& poseProductRaw) {
    // 20261012 ZJH P_raw = 目标 − 对象（求解的原始产品偏差）；实际 − 理想 = 对象 − 目标 = −P_raw
    return align::Pose{-poseProductRaw.dX, -poseProductRaw.dY, -poseProductRaw.dDeg};   // 20261012 ZJH 返回 E
}

// 20261031 ZJH 把偏置 B 换成与复检散点同口径的残差，画图对照用
align::Pose asmEwmaBiasAsResidual(const align::Pose& poseBias, const align::PlatformParam& plat) {
    // 20261012 ZJH 不补偿时复检读到的 E ≈ B，即原始产品偏差 ≈ −B；再按输出版口径换（×轴向、XDPY 翻 Y）
    return align::productOffsetOutput(align::Pose{-poseBias.dX, -poseBias.dY, -poseBias.dDeg}, plat);   // 20261012 ZJH 返回与散点同口径的 B
}

// 20261031 ZJH 把 B 按总量限幅截一遍（读进来的旧值也不超限）
align::Pose asmEwmaClampBias(const align::Pose& poseBias, const AsmEwmaSettings& set) {
    bool bClamped = false;   // 20261012 ZJH 截没截（这里不报）
    // 20261012 ZJH 逐轴截到总量限幅（X / Y 用 mm、角度用 °）；限幅不是正数时设置不合法，调用方根本不施加
    return align::Pose{clampAbs(poseBias.dX, std::fabs(set.dMaxMm), &bClamped), clampAbs(poseBias.dY, std::fabs(set.dMaxMm), &bClamped),
                       clampAbs(poseBias.dDeg, std::fabs(set.dMaxDeg), &bClamped)};   // 20261012 ZJH 返回截过的 B
}

// 20261031 ZJH 归零后的状态：数据全清，只留原因与时刻
AsmEwmaState asmEwmaResetState(AsmEwmaReset eKind, qint64 nNowMs) {
    AsmEwmaState s;                              // 20261012 ZJH 整段清空
    s.nResetKind = static_cast<int>(eKind);      // 20261012 ZJH 只留归零原因
    s.nResetMs = nNowMs;                         // 20261012 ZJH 与时刻
    return s;                                    // 20261012 ZJH 返回归零后的状态
}

// 20261031 ZJH 学到过东西没有：进过件或 B 不是零
bool asmEwmaLearned(const AsmEwmaState& s) {
    // 20261012 ZJH 件数大于零或 B 不是零
    return s.nUpdates > 0 || s.poseBias.dX != 0.0 || s.poseBias.dY != 0.0 || s.poseBias.dDeg != 0.0;
}

// 20261031 ZJH 偏置的一句话写法
QString asmEwmaBiasText(const align::Pose& poseBias) {
    return poseText(poseBias);   // 20261012 ZJH 同子步备注的写法
}

// 20261031 ZJH 记一条 EWMA 归零的审计：手动记在当前用户头上，自动写明是系统
void asmEwmaAuditReset(const QString& strStation, const QString& strProduct, const AsmEwmaState& old, const QString& strTo,
                       const QString& strActor) {
    const QString strWhat = QStringLiteral("EWMA 偏置 %1/%2").arg(strStation, strProduct);                 // i18n: skip（审计）
    const QString strFrom = QStringLiteral("B = %1，%2 件").arg(poseText(old.poseBias)).arg(old.nUpdates);   // i18n: skip（审计）
    if (strActor.isEmpty()) {  // 20261031 ZJH 没给操作者：手动归零
        foundation::Audit::record(strWhat, strFrom, strTo);   // 20261012 ZJH 手动：记在当前登录的人头上
    } else {                   // 20261031 ZJH 给了操作者：自动归零
        foundation::Logger::instance().audit(strActor, strWhat, strFrom, strTo);   // 20261012 ZJH 自动：写明「系统（…）」，不动全局当前用户
    }
}

}   // namespace quartz::assembly
