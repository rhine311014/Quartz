// 20261026 ZJH P2-t2：模板页效果条的内容（规则见 TemplateEffect.h）
#include "TemplateEffect.h"

#include <QCoreApplication>   // 结论 / 信息翻译
#include <QStringList>        // 20261106 ZJH 现场简化 P1b：别处分数拼成一串
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {
// 20261102 ZJH 第 1 刀 A5：角度落不落在蓝带里（差整圈算同一个角：带 170°～190° 时全角度给的 −175° 就是 185°，在带里）
bool angleInBand(double dDeg, double dLowDeg, double dHighDeg) {
    constexpr double kEpsDeg = 0.05;   // 20261102 ZJH 边上的容差：贴着带沿的不算越界（角度读数一位小数）
    for (int k = -1; k <= 1; ++k) {    // 20261102 ZJH 原角、加一圈、减一圈三种写法各试一次
        const double d = dDeg + 360.0 * k;                                     // 20261102 ZJH 这一种写法
        if (d >= dLowDeg - kEpsDeg && d <= dHighDeg + kEpsDeg) return true;    // 20261102 ZJH 落在带里
    }
    return false;   // 20261102 ZJH 三种写法都不在带里：越界
}
}   // namespace

// 20261031 ZJH 由评估结果、查找期角度窗、线上版本和训练摘要算出效果条要画的数
TemplateEffect templateEffectOf(const EvalOutcome& eval, double dMinScore, double dAngleStartDeg, double dAngleExtentDeg, int nVersion,
                                const QJsonObject& modelJson) {
    TemplateEffect e;   // 20261026 ZJH 交回的效果
    e.dMinScore = eval.dThreshold > 0.0 ? eval.dThreshold : dMinScore;   // 20261026 ZJH 评审 I4：判定线用评估时那个门限（与图上着色、红轮廓同一个判断）
    e.bHasBand = std::isfinite(dAngleStartDeg) && std::isfinite(dAngleExtentDeg);   // 20261026 ZJH 有角度窗
    // 20261031 ZJH 有角度窗才算蓝带上下沿（范围可为负，所以两端取小的作下沿）
    if (e.bHasBand) {
        e.dBandLowDeg = std::min(dAngleStartDeg, dAngleStartDeg + dAngleExtentDeg);    // 20261026 ZJH 查找范围（angle_end = start + extent，Q9）
        e.dBandHighDeg = std::max(dAngleStartDeg, dAngleStartDeg + dAngleExtentDeg);   // 20261031 ZJH 查找范围上沿（两端取大的）
    }
    // 20261026 ZJH 信息行：版本 / 点数 / 金字塔 / 耗时（有哪项写哪项）
    QStringList lstInfo;
    // 20261031 ZJH 第一项是线上版本号，没登记过写「未登记」
    lstInfo << (nVersion > 0 ? QStringLiteral("v%1").arg(nVersion) : QCoreApplication::translate("quartz::ui::TemplateEffect", "未登记"));
    if (modelJson.contains(QStringLiteral("pointsBottom")))  // 20261031 ZJH 训练摘要带模型点数才写底层与顶层点数
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "%1 点 / 顶层 %2")
                       .arg(modelJson.value(QStringLiteral("pointsBottom")).toInteger())
                       .arg(modelJson.value(QStringLiteral("pointsTop")).toInteger());
    if (modelJson.contains(QStringLiteral("numLevels")))  // 20261031 ZJH 训练摘要带金字塔层数才写
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "金字塔 %1 层").arg(modelJson.value(QStringLiteral("numLevels")).toInt());
    // 20261111 ZJH S3 修（评审 S7③）：灰度 / 形变匹配的训练摘要（参考点方言）：模型区尺寸与参考点（refLen1 / refLen2 是半宽 / 半高）
    if (modelJson.contains(QStringLiteral("refRow")) && modelJson.contains(QStringLiteral("refCol")) && modelJson.contains(QStringLiteral("refLen1")) && modelJson.contains(QStringLiteral("refLen2")))
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "模型区 %1×%2 px · 参考点 (%3, %4)")
                       .arg(qRound(2.0 * modelJson.value(QStringLiteral("refLen1")).toDouble()))
                       .arg(qRound(2.0 * modelJson.value(QStringLiteral("refLen2")).toDouble()))
                       .arg(modelJson.value(QStringLiteral("refRow")).toDouble(), 0, 'f', 1)
                       .arg(modelJson.value(QStringLiteral("refCol")).toDouble(), 0, 'f', 1);
    if (eval.bRan && eval.nUs > 0)   // 20261026 ZJH 评审 I5：评估时下限放宽过，叫「评估」不叫「查找」（比产线那一下慢）
        lstInfo << QCoreApplication::translate("quartz::ui::TemplateEffect", "评估 %1 ms").arg(static_cast<double>(eval.nUs) / 1000.0, 0, 'f', 1);
    e.strInfo = lstInfo.join(QStringLiteral(" · "));       // 20261031 ZJH 各项用间隔点连成一行
    if (!eval.bRan && eval.strError.isEmpty()) return e;   // 20261026 ZJH 还没评估过：不画
    e.bShown = true;    // 20261031 ZJH 走到这里说明评估跑过或报过错，要画
    e.bRan = eval.bRan;  // 20261031 ZJH 跑没跑成照评估结果抄
    if (!eval.bRan) {   // 20261026 ZJH 没跑成：写原因
        // 20261031 ZJH 结论写没跑成的原因
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没跑成：%1").arg(eval.strError);
        return e;       // 20261031 ZJH 没跑成就没有分数与角度可画，交回
    }
    e.dScore = std::clamp(eval.dScore, 0.0, 1.0);  // 20261031 ZJH 分数钳进 0 到 1，分数条按它画填充比例
    e.bFound = eval.bFound;   // 20261026 ZJH 评审 I4：评估自己的结论（红色参考轮廓按同一个）
    e.bHasAngle = e.bFound && std::isfinite(eval.dAngleDeg);  // 20261031 ZJH 找到了且角度是有效数才画针
    e.dAngleDeg = e.bHasAngle ? eval.dAngleDeg : 0.0;         // 20261031 ZJH 没有针时角度归零
    // 20261102 ZJH 第 1 刀 A5：线上那一次没找到、全角度再找一次找到了而且角度在蓝带外——没找到的原因就是件转出了查找范围：
    // 针画在全角度找到的角度上（标越界，效果条画红针），结论点名角度与范围。全角度找到却在带里：越界不是原因，照旧说
    if (!e.bFound && e.bHasBand && eval.bWideRan && eval.bWideFound && std::isfinite(eval.dWideAngleDeg)
        && !angleInBand(eval.dWideAngleDeg, e.dBandLowDeg, e.dBandHighDeg)) {
        e.bHasAngle = true;                   // 20261102 ZJH 有针
        e.bAngleOutside = true;               // 20261102 ZJH 针在带外
        e.dAngleDeg = eval.dWideAngleDeg;     // 20261102 ZJH 针在这一件真实的角度上
    }
    // 20261026 ZJH 刻度半宽：盖住蓝带两端与针、留 20% 余量，至少 ±10°、至多 ±180°
    double dHalf = std::max({e.bHasBand ? std::abs(e.dBandLowDeg) : 0.0, e.bHasBand ? std::abs(e.dBandHighDeg) : 0.0, e.bHasAngle ? std::abs(e.dAngleDeg) : 0.0});
    e.dScaleHalfDeg = std::clamp(dHalf * 1.2, 10.0, 180.0);   // 20261031 ZJH 留两成余量，再钳进 10 到 180 度
    // 20261031 ZJH 结论三选一：找到 / 一个像样的都没有 / 有但分数没过判定线
    if (e.bFound) {
        // 20261031 ZJH 找到：写分数、判定线和这一件的角度
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "找到 · 分数 %1 ≥ 判定线 %2 · 角度 %3°")
                           .arg(eval.dScore, 0, 'f', 2).arg(e.dMinScore, 0, 'f', 2).arg(e.dAngleDeg, 0, 'f', 1);
    } else if (e.bAngleOutside) {   // 20261102 ZJH 第 1 刀 A5：件转出了查找范围
        // 20261102 ZJH 结论点名这件转了多少度、查找范围是几度到几度，并说改哪里
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没找到：这件转了 %1°，不在查找范围 %2°～%3°——改起始角 / 角度范围，或勾「自动」")
                           .arg(e.dAngleDeg, 0, 'f', 1).arg(e.dBandLowDeg, 0, 'f', 1).arg(e.dBandHighDeg, 0, 'f', 1);
    } else if (eval.nCount <= 0 && eval.dScore <= 0.0) {   // 20261026 ZJH 评审 I5：一个像样的实例都没有（分数 0 不是「最高 0.00」）
        // 20261031 ZJH 没有候选实例：明说图上没有像它的东西
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没找到：这张图上没有像它的东西（判定线 %1）").arg(e.dMinScore, 0, 'f', 2);
    } else {  // 20261031 ZJH 有实例但最高分没过判定线
        // 20261031 ZJH 结论写最高分与判定线，看得出差多少
        e.strVerdict = QCoreApplication::translate("quartz::ui::TemplateEffect", "没找到：最高 %1 < 判定线 %2")
                           .arg(eval.dScore, 0, 'f', 2).arg(e.dMinScore, 0, 'f', 2);
    }
    // 20261102 ZJH 第 1 刀 A5：没找到、全角度那一次还在跑——结论后面接一句，免得人以为就这样了
    if (!e.bFound && !e.bAngleOutside && eval.bWidePending)
        e.strVerdict += QCoreApplication::translate("quartz::ui::TemplateEffect", "（正在全角度再找一次…）");
    return e;   // 20261026 ZJH 交回
}

// 20261031 ZJH 把效果标成「变差也照用」：置标记、记差在哪、结论后接一句
void markEffectWorse(TemplateEffect* pE, const QString& strWorse) {
    if (!pE || strWorse.isEmpty()) return;   // 20261026 ZJH 没差
    pE->bWorse = true;                       // 20261031 ZJH 效果条据此把结论标红
    pE->strWorse = strWorse;                 // 20261031 ZJH 记下差在哪
    if (pE->bShown) pE->strVerdict += QCoreApplication::translate("quartz::ui::TemplateEffect", " · 比调之前差：%1").arg(strWorse);   // 20261026 ZJH 接在结论后
}

// 20261106 ZJH 现场简化 P1b：图上还有别处也过门限——结论后接一句提醒（点名几处与分数），效果条据 bMultiMatch 标警告色
void markEffectMulti(TemplateEffect* pE, const QVector<double>& vecScores) {
    if (!pE || vecScores.isEmpty()) return;   // 20261106 ZJH 没有别处
    pE->bMultiMatch = true;                   // 20261106 ZJH 标警告色
    QStringList lst;                          // 20261106 ZJH 各处分数（两位小数）
    for (double d : vecScores) lst << QString::number(d, 'f', 2);
    if (pE->bShown) {
        pE->strVerdict += QCoreApplication::translate("quartz::ui::TemplateEffect", " · 图上还有 %1 处也能匹配（%2）：用「搜索框」把它排除，不然会抓错")
                              .arg(vecScores.size()).arg(lst.join(QCoreApplication::translate("quartz::ui::TemplateEffect", "、")));   // 20261106 ZJH 接在结论后（分隔符也译）
    }
}

// 20261111 ZJH 用户 11-11：要找多个时结论后接「找到 N 个（查找个数 M / 全部）」（见头文件）
void markEffectFound(TemplateEffect* pE, int nFound, int nWanted) {
    if (!pE || !pE->bShown || nFound <= 0) return;   // 20261111 ZJH 没有结论 / 没找到实例：不接
    // 20261111 ZJH 查找个数的说法：0 = 全部
    const QString strWant = nWanted <= 0 ? QCoreApplication::translate("quartz::ui::TemplateEffect", "全部") : QString::number(nWanted);
    pE->strVerdict += QCoreApplication::translate("quartz::ui::TemplateEffect", " · 找到 %1 个（查找个数 %2）").arg(nFound).arg(strWant);   // 20261111 ZJH 接在结论后
}

// 20261031 ZJH 角度换成刻度上的相对位置（0 到 1）
double effectAngleFrac(const TemplateEffect& e, double dDeg) {
    const double dHalf = std::max(1e-9, e.dScaleHalfDeg);   // 20261026 ZJH 半宽
    return std::clamp((dDeg + dHalf) / (2.0 * dHalf), 0.0, 1.0);   // 20261026 ZJH −半宽 → 0、+半宽 → 1
}

}   // namespace quartz::ui
