// 20261026 ZJH P2-t3：查找期「自动」按实拍定值与告警（规则见 TemplateAuto.h）
#include "TemplateAuto.h"
#include "ModelBox.h"   // 20261109 ZJH R1：模型框两种存法（自动层数按框自己的短边）

#include <QCoreApplication>   // 依据 / 告警翻译
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {
QString num2(double d) { return QString::number(d, 'f', 2); }   // 20261026 ZJH 分数两位
QString deg1(double d) { return QString::number(d, 'f', 1); }   // 20261026 ZJH 角度一位
}   // namespace

// 20261031 ZJH 查找期键归哪个自动标志，没有自动的键交回空串
QString tplAutoFlagOf(const QString& strLiveKey) {
    if (strLiveKey == QLatin1String("minScore")) return QString::fromLatin1(kTplAutoScore);   // 20261026 ZJH 最低分数
    if (strLiveKey == QLatin1String("angleStart") || strLiveKey == QLatin1String("angleExtent")) return QString::fromLatin1(kTplAutoAngle);   // 20261026 ZJH 角度窗两行一个标志
    return QString();   // 20261026 ZJH 别的键没有自动
}

// 20261031 ZJH 按回测输入定自动的最低分数与角度范围，并写好给人看的依据
TemplateAutoValues templateAutoValues(const BacktestInputs& in) {
    TemplateAutoValues av;   // 20261026 ZJH 交回的值
    if (!in.train.bRan || !in.train.bFound) return av;   // 20261026 ZJH 训练图上都找不到：模型不成，不定
    // ---- 最低分数：最弱的真实实例 − 0.05 ----
    double dWeakest = in.train.dScore;   // 20261026 ZJH 训练图自己算一个实例
    int nReal = 0;                       // 20261026 ZJH 计入的实拍张数
    // 20261031 ZJH 逐张实拍样本找最弱的真实实例
    for (const BacktestSample& s : in.samples) {
        // 20261026 ZJH 真实实例：线上或候选在当前门限下找到过（NG 图里可能没有件：候选的低分误匹配不算）；
        // 评审 I7：候选在它上面一个实例都没有（分数 0：评估下限放宽过还是没有）不算——不然一张就把最低分数拽到托底
        if (!s.bNewRan || !(s.bNewFound || s.bOldFound) || s.dNew <= 0.0) continue;
        dWeakest = std::min(dWeakest, s.dNew);   // 20261026 ZJH 候选在它上面的分数（可能低于门限：正是要放下来的）
        ++nReal;  // 20261031 ZJH 计入一张实拍
    }
    av.bScore = true;  // 20261031 ZJH 能走到这里就定得出最低分数
    av.dMinScore = std::clamp(dWeakest - kAutoScoreMargin, kAutoScoreFloor, kAutoScoreCeil);  // 20261031 ZJH 最弱分数减余量，再钳进托底与封顶之间
    // 20261031 ZJH 依据文案：有实拍写最弱分数与张数，只有训练图就照训练图写
    av.strScoreBasis = nReal > 0 ? QCoreApplication::translate("quartz::ui::TemplateAuto", "最弱 %1（%2 张实拍 + 训练图）− %3，钳 %4–%5")
                                       .arg(num2(dWeakest)).arg(nReal).arg(num2(kAutoScoreMargin), num2(kAutoScoreFloor), num2(kAutoScoreCeil))
                                 : QCoreApplication::translate("quartz::ui::TemplateAuto", "只有训练图（%1）− %2，钳 %3–%4")
                                       .arg(num2(dWeakest), num2(kAutoScoreMargin), num2(kAutoScoreFloor), num2(kAutoScoreCeil));
    // ---- 角度：对称，半宽 = max(10°, 实拍最大 |角| + 5°) ----
    // 20261026 ZJH 训练图上的角（约 0）；20261112 ZJH P1b I1：取这张图上所有实例里最大的 |角|（autoAngleDeg）
    const double dTrainAngle = in.train.autoAngleDeg();
    double dMaxAbs = std::isfinite(dTrainAngle) ? dTrainAngle : 0.0;
    int nAngles = 0;   // 20261026 ZJH 有角度的实拍张数
    // 20261031 ZJH 逐张实拍样本找候选匹配到的最大偏转角
    for (const BacktestSample& s : in.samples) {
        if (!s.bNewRan || !s.bNewFound || !std::isfinite(s.dNewAngleDeg)) continue;   // 20261026 ZJH 候选找到了才有可信的角
        dMaxAbs = std::max(dMaxAbs, std::abs(s.dNewAngleDeg));                        // 20261031 ZJH 记绝对值最大的那个角
        ++nAngles;  // 20261031 ZJH 计入一张有角度的实拍
    }
    const double dHalf = std::min(180.0, std::max(kAutoAngleMinHalfDeg, dMaxAbs + kAutoAngleMarginDeg));   // 20261026 ZJH 半宽（至多一整圈）
    av.bAngle = true;  // 20261031 ZJH 角度范围总能定出来（没有实拍也按至少 10 度给）
    av.dAngleStart = -dHalf;  // 20261031 ZJH 对称：起始角取负半宽
    av.dAngleExtent = 2.0 * dHalf;  // 20261031 ZJH 范围 = 两倍半宽，正负两边一样宽
    // 20261031 ZJH 依据文案：有实拍写最大角与张数，只有训练图写正负半宽
    av.strAngleBasis = nAngles > 0 ? QCoreApplication::translate("quartz::ui::TemplateAuto", "实拍最大 %1°（%2 张），留 %3°，至少 ±%4°")
                                         .arg(deg1(dMaxAbs)).arg(nAngles).arg(deg1(kAutoAngleMarginDeg), deg1(kAutoAngleMinHalfDeg))
                                   : QCoreApplication::translate("quartz::ui::TemplateAuto", "只有训练图：±%1°").arg(deg1(dHalf));
    return av;   // 20261026 ZJH 交回
}

// 20261031 ZJH 按模型框短边推金字塔层数（与算子里的自动公式一致）
int autoPyramidLevels(const QVariantMap& modelRoi) {
    bool bComplete = false;                                              // 20261109 ZJH R1：两种存法有一种键齐
    const abi::ModelBox box = abi::modelBoxOf(modelRoi, &bComplete);    // 20261109 ZJH R1：老四键原样、rect2 五键按框自己的边长（同 ShapeMatchTool::pyramidLevelsFor）
    if (!bComplete) return 0;                                            // 20261026 ZJH 不是正框（20261109 ZJH R1：两种框都读不出）
    // 20261031 ZJH 框的短边长（像素，含端点所以加 1）
    const double dShort = std::min(std::abs(box.dR2 - box.dR1), std::abs(box.dC2 - box.dC1)) + 1.0;
    if (dShort < 32.0) return 3;   // 20261026 ZJH 同 ShapeMatchTool::pyramidLevelsFor：小框钳 3
    return std::max(3, std::min(6, static_cast<int>(std::floor(std::log2(dShort / 16.0)))));  // 20261031 ZJH 短边除以 16 取以 2 为底的对数，钳进 3 到 6 层
}

// 20261031 ZJH 模板页告警带的建议：只对形状匹配说，逐条检查交回要提示的话
QStringList templateWarnings(const QString& strToolType, const QVariantMap& model, const QVariantMap& live, const QJsonObject& modelJson, int nRecent) {
    QStringList lst;   // 20261026 ZJH 交回的告警
    if (strToolType != QLatin1String("ShapeMatch")) return lst;   // 20261026 ZJH 只按形状匹配的键说
    // 20261026 ZJH 单图：自动值只按训练图定
    if (nRecent <= 0)
        lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "只有训练图（没有最近的生产图）：自动的最低分数与角度只按这一张定——跑几件再训一次更准");
    // 20261026 ZJH 金字塔比自动少：手填层数小于按框推出的层数（20 MP 图上 2 层 11652 ms/帧、6 层 13.7 ms）
    const int nLevels = model.value(QStringLiteral("numLevels")).toInt();
    const int nAutoLevels = autoPyramidLevels(model.value(QStringLiteral("modelRoi")).toMap());  // 20261031 ZJH 按模型框推出的自动层数（框不对得 0）
    if (nLevels > 0 && nAutoLevels > 0 && nLevels < nAutoLevels)  // 20261031 ZJH 手填了层数且比自动的少才提示
        lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "金字塔 %1 层比自动的 %2 层少：粗搜索会慢很多——勾回「自动」").arg(nLevels).arg(nAutoLevels);
    // 20261026 ZJH 对比度偏高：手填了对比度、训出来点很少
    const qint64 nPts = modelJson.value(QStringLiteral("pointsBottom")).toInteger();
    // 20261031 ZJH 手填了对比度、训练摘要有点数且不到 100 点才提示
    if (model.value(QStringLiteral("contrast")).toInt() > 0 && modelJson.contains(QStringLiteral("pointsBottom")) && nPts < 100)
        lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "模型只有 %1 个点：对比度 %2 可能偏高——调低或勾「自动」")
                   .arg(nPts).arg(model.value(QStringLiteral("contrast")).toInt());
    // 20261026 ZJH 角度只查正方向：起始角 ≥ 0 且范围不到 ±10°（Q9：0 起、范围 5 = 只查 0°～5°）
    if (live.contains(QStringLiteral("angleStart"))) {
        const double dStart = live.value(QStringLiteral("angleStart")).toDouble();  // 20261031 ZJH 当前起始角（度）
        const double dExtent = live.value(QStringLiteral("angleExtent")).toDouble();  // 20261031 ZJH 当前角度范围（度）
        if (dStart >= 0.0 && dExtent < 2.0 * kAutoAngleMinHalfDeg)                    // 20261031 ZJH 起始角不为负、范围又不到两倍最小半宽，就是只查了正方向
            lst << QCoreApplication::translate("quartz::ui::TemplateAuto", "角度只查 %1°～%2°（正方向）：来料往负方向偏一点就找不到——勾「自动」按实拍对称留余量")
                       .arg(deg1(dStart), deg1(dStart + dExtent));
    }
    return lst;   // 20261026 ZJH 交回
}

}   // namespace quartz::ui
