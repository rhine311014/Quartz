// 20261026 ZJH P2-t3：查找期「自动」按实拍定值与告警（规则见 TemplateAuto.h）
#include "TemplateAuto.h"

#include <QCoreApplication>   // 依据 / 告警翻译
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {
QString num2(double d) { return QString::number(d, 'f', 2); }   // 20261026 ZJH 分数两位
QString deg1(double d) { return QString::number(d, 'f', 1); }   // 20261026 ZJH 角度一位
}   // namespace

QString tplAutoFlagOf(const QString& strLiveKey) {
    if (strLiveKey == QLatin1String("minScore")) return QString::fromLatin1(kTplAutoScore);   // 20261026 ZJH 最低分数
    if (strLiveKey == QLatin1String("angleStart") || strLiveKey == QLatin1String("angleExtent")) return QString::fromLatin1(kTplAutoAngle);   // 20261026 ZJH 角度窗两行一个标志
    return QString();   // 20261026 ZJH 别的键没有自动
}

TemplateAutoValues templateAutoValues(const BacktestInputs& in) {
    TemplateAutoValues av;   // 20261026 ZJH 交回的值
    if (!in.train.bRan || !in.train.bFound) return av;   // 20261026 ZJH 训练图上都找不到：模型不成，不定
    // ---- 最低分数：最弱的真实实例 − 0.05 ----
    double dWeakest = in.train.dScore;   // 20261026 ZJH 训练图自己算一个实例
    int nReal = 0;                       // 20261026 ZJH 计入的实拍张数
    for (const BacktestSample& s : in.samples) {
        // 20261026 ZJH 真实实例：线上或候选在当前门限下找到过（NG 图里可能没有件：候选的低分误匹配不算）；
        // 评审 I7：候选在它上面一个实例都没有（分数 0：评估下限放宽过还是没有）不算——不然一张就把最低分数拽到托底
        if (!s.bNewRan || !(s.bNewFound || s.bOldFound) || s.dNew <= 0.0) continue;
        dWeakest = std::min(dWeakest, s.dNew);   // 20261026 ZJH 候选在它上面的分数（可能低于门限：正是要放下来的）
        ++nReal;
    }
    av.bScore = true;
    av.dMinScore = std::clamp(dWeakest - kAutoScoreMargin, kAutoScoreFloor, kAutoScoreCeil);
    av.strScoreBasis = nReal > 0 ? QCoreApplication::translate("quartz::ui::TemplateAuto", "最弱 %1（%2 张实拍 + 训练图）− %3，钳 %4–%5")
                                       .arg(num2(dWeakest)).arg(nReal).arg(num2(kAutoScoreMargin), num2(kAutoScoreFloor), num2(kAutoScoreCeil))
                                 : QCoreApplication::translate("quartz::ui::TemplateAuto", "只有训练图（%1）− %2，钳 %3–%4")
                                       .arg(num2(dWeakest), num2(kAutoScoreMargin), num2(kAutoScoreFloor), num2(kAutoScoreCeil));
    // ---- 角度：对称，半宽 = max(10°, 实拍最大 |角| + 5°) ----
    double dMaxAbs = std::isfinite(in.train.dAngleDeg) ? std::abs(in.train.dAngleDeg) : 0.0;   // 20261026 ZJH 训练图上的角（约 0）
    int nAngles = 0;   // 20261026 ZJH 有角度的实拍张数
    for (const BacktestSample& s : in.samples) {
        if (!s.bNewRan || !s.bNewFound || !std::isfinite(s.dNewAngleDeg)) continue;   // 20261026 ZJH 候选找到了才有可信的角
        dMaxAbs = std::max(dMaxAbs, std::abs(s.dNewAngleDeg));
        ++nAngles;
    }
    const double dHalf = std::min(180.0, std::max(kAutoAngleMinHalfDeg, dMaxAbs + kAutoAngleMarginDeg));   // 20261026 ZJH 半宽（至多一整圈）
    av.bAngle = true;
    av.dAngleStart = -dHalf;
    av.dAngleExtent = 2.0 * dHalf;
    av.strAngleBasis = nAngles > 0 ? QCoreApplication::translate("quartz::ui::TemplateAuto", "实拍最大 %1°（%2 张），留 %3°，至少 ±%4°")
                                         .arg(deg1(dMaxAbs)).arg(nAngles).arg(deg1(kAutoAngleMarginDeg), deg1(kAutoAngleMinHalfDeg))
                                   : QCoreApplication::translate("quartz::ui::TemplateAuto", "只有训练图：±%1°").arg(deg1(dHalf));
    return av;   // 20261026 ZJH 交回
}

int autoPyramidLevels(const QVariantMap& modelRoi) {
    if (!modelRoi.contains(QStringLiteral("r1")) || !modelRoi.contains(QStringLiteral("c2"))) return 0;   // 20261026 ZJH 不是正框
    const double dShort = std::min(std::abs(modelRoi.value(QStringLiteral("r2")).toDouble() - modelRoi.value(QStringLiteral("r1")).toDouble()),
                                   std::abs(modelRoi.value(QStringLiteral("c2")).toDouble() - modelRoi.value(QStringLiteral("c1")).toDouble())) + 1.0;
    if (dShort < 32.0) return 3;   // 20261026 ZJH 同 ShapeMatchTool::pyramidLevelsFor：小框钳 3
    return std::max(3, std::min(6, static_cast<int>(std::floor(std::log2(dShort / 16.0)))));
}

QStringList templateWarnings(const QString& strToolType, const QVariantMap& model, const QVariantMap& live, const QJsonObject& modelJson, int nRecent) {
    QStringList lst;   // 20261026 ZJH 交回的告警
    if (strToolType != QLatin1String("ShapeMatch")) return lst;   // 20261026 ZJH 只按形状匹配的键说
    // 20261026 ZJH 单图：自动值只按训练图定
    if (nRecent <= 0)
        lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "只有训练图（没有最近的生产图）：自动的最低分数与角度只按这一张定——跑几件再训一次更准");
    // 20261026 ZJH 金字塔比自动少：手填层数小于按框推出的层数（20 MP 图上 2 层 11652 ms/帧、6 层 13.7 ms）
    const int nLevels = model.value(QStringLiteral("numLevels")).toInt();
    const int nAutoLevels = autoPyramidLevels(model.value(QStringLiteral("modelRoi")).toMap());
    if (nLevels > 0 && nAutoLevels > 0 && nLevels < nAutoLevels)
        lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "金字塔 %1 层比自动的 %2 层少：粗搜索会慢很多——勾回「自动」").arg(nLevels).arg(nAutoLevels);
    // 20261026 ZJH 对比度偏高：手填了对比度、训出来点很少
    const qint64 nPts = modelJson.value(QStringLiteral("pointsBottom")).toInteger();
    if (model.value(QStringLiteral("contrast")).toInt() > 0 && modelJson.contains(QStringLiteral("pointsBottom")) && nPts < 100)
        lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "模型只有 %1 个点：对比度 %2 可能偏高——调低或勾「自动」")
                   .arg(nPts).arg(model.value(QStringLiteral("contrast")).toInt());
    // 20261026 ZJH 角度只查正方向：起始角 ≥ 0 且范围不到 ±10°（Q9：0 起、范围 5 = 只查 0°～5°）
    if (live.contains(QStringLiteral("angleStart"))) {
        const double dStart = live.value(QStringLiteral("angleStart")).toDouble();
        const double dExtent = live.value(QStringLiteral("angleExtent")).toDouble();
        if (dStart >= 0.0 && dExtent < 2.0 * kAutoAngleMinHalfDeg)
            lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "角度只查 %1°～%2°（正方向）：来料往负方向偏一点就找不到——勾「自动」按实拍对称留余量")
                       .arg(deg1(dStart), deg1(dStart + dExtent));
    }
    return lst;   // 20261026 ZJH 交回
}

}   // namespace quartz::ui
