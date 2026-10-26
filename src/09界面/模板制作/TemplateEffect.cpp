// 20261026 ZJH P2-t2：模板页效果条的内容（规则见 TemplateEffect.h）
#include "TemplateEffect.h"

#include <QCoreApplication>   // 结论 / 信息翻译
#include <algorithm>
#include <cmath>

namespace quartz::ui {

TemplateEffect templateEffectOf(const EvalOutcome& eval, double dMinScore, double dAngleStartDeg, double dAngleExtentDeg, int nVersion,
                                const QJsonObject& modelJson) {
    TemplateEffect e;   // 20261026 ZJH 交回的效果
    e.dMinScore = eval.dThreshold > 0.0 ? eval.dThreshold : dMinScore;   // 20261026 ZJH 评审 I4：判定线用评估时那个门限（与图上着色、红轮廓同一个判断）
    e.bHasBand = std::isfinite(dAngleStartDeg) && std::isfinite(dAngleExtentDeg);   // 20261026 ZJH 有角度窗
    if (e.bHasBand) {
        e.dBandLowDeg = std::min(dAngleStartDeg, dAngleStartDeg + dAngleExtentDeg);    // 20261026 ZJH 查找范围（angle_end = start + extent，Q9）
        e.dBandHighDeg = std::max(dAngleStartDeg, dAngleStartDeg + dAngleExtentDeg);
    }
    // 20261026 ZJH 信息行：版本 / 点数 / 金字塔 / 耗时（有哪项写哪项）
    QStringList lstInfo;
    lstInfo << (nVersion > 0 ? QStringLiteral("v%1").arg(nVersion) : QCoreApplication::translate("quartz::ui::TemplateEffect", "未登记"));
    if (modelJson.contains(QStringLiteral("pointsBottom")))
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "%1 点 / 顶层 %2")
                       .arg(modelJson.value(QStringLiteral("pointsBottom")).toInteger())
                       .arg(modelJson.value(QStringLiteral("pointsTop")).toInteger());
    if (modelJson.contains(QStringLiteral("numLevels")))
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "金字塔 %1 层").arg(modelJson.value(QStringLiteral("numLevels")).toInt());
    if (eval.bRan && eval.nUs > 0)   // 20261026 ZJH 评审 I5：评估时下限放宽过，叫「评估」不叫「查找」（比产线那一下慢）
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "评估 %1 ms").arg(static_cast<double>(eval.nUs) / 1000.0, 0, 'f', 1);
    e.strInfo = lstInfo.join(QStringLiteral(" · "));
    if (!eval.bRan && eval.strError.isEmpty()) return e;   // 20261026 ZJH 还没评估过：不画
    e.bShown = true;
    e.bRan = eval.bRan;
    if (!eval.bRan) {   // 20261026 ZJH 没跑成：写原因
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没跑成：%1").arg(eval.strError);
        return e;
    }
    e.dScore = std::clamp(eval.dScore, 0.0, 1.0);
    e.bFound = eval.bFound;   // 20261026 ZJH 评审 I4：评估自己的结论（红色参考轮廓按同一个）
    e.bHasAngle = e.bFound && std::isfinite(eval.dAngleDeg);
    e.dAngleDeg = e.bHasAngle ? eval.dAngleDeg : 0.0;
    // 20261026 ZJH 刻度半宽：盖住蓝带两端与针、留 20% 余量，至少 ±10°、至多 ±180°
    double dHalf = std::max({e.bHasBand ? std::abs(e.dBandLowDeg) : 0.0, e.bHasBand ? std::abs(e.dBandHighDeg) : 0.0, e.bHasAngle ? std::abs(e.dAngleDeg) : 0.0});
    e.dScaleHalfDeg = std::clamp(dHalf * 1.2, 10.0, 180.0);
    if (e.bFound) {
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "找到 · 分数 %1 ≥ 判定线 %2 · 角度 %3°")
                           .arg(eval.dScore, 0, 'f', 2).arg(e.dMinScore, 0, 'f', 2).arg(e.dAngleDeg, 0, 'f', 1);
    } else if (eval.nCount <= 0 && eval.dScore <= 0.0) {   // 20261026 ZJH 评审 I5：一个像样的实例都没有（分数 0 不是「最高 0.00」）
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没找到：这张图上没有像它的东西（判定线 %1）").arg(e.dMinScore, 0, 'f', 2);
    } else {
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没找到：最高 %1 < 判定线 %2")
                           .arg(eval.dScore, 0, 'f', 2).arg(e.dMinScore, 0, 'f', 2);
    }
    return e;   // 20261026 ZJH 交回
}

void markEffectWorse(TemplateEffect* pE, const QString& strWorse) {
    if (!pE || strWorse.isEmpty()) return;   // 20261026 ZJH 没差
    pE->bWorse = true;
    pE->strWorse = strWorse;
    if (pE->bShown) pE->strVerdict += QCoreApplication::translate("quartz::ui::TemplateEffect", " · 比调之前差：%1").arg(strWorse);   // 20261026 ZJH 接在结论后
}

double effectAngleFrac(const TemplateEffect& e, double dDeg) {
    const double dHalf = std::max(1e-9, e.dScaleHalfDeg);   // 20261026 ZJH 半宽
    return std::clamp((dDeg + dHalf) / (2.0 * dHalf), 0.0, 1.0);   // 20261026 ZJH −半宽 → 0、+半宽 → 1
}

}   // namespace quartz::ui
