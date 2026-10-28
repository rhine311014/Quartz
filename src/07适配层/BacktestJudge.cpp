// 20261011 ZJH Q2c-T7：回测判据。为什么是「不退步」而不是「全部过线」见 BacktestJudge.h
#include "BacktestJudge.h"

#include <QCoreApplication>   // 文字翻译
#include <QFileInfo>
#include <QJsonArray>
#include <algorithm>   // std::min / std::max
#include <cmath>       // std::abs / std::lround

namespace quartz::ui {

namespace {
constexpr double kMinBoxSide = 24.0;      // 20261011 ZJH 模型框短边下限（像素）：再小 HALCON 金字塔顶层剩不下几个点
constexpr double kMaskCoverRatio = 0.9;   // 20261011 ZJH 掩模盖掉模型框九成以上 = 几乎盖满
constexpr int kNameShown = 3;             // 20261011 ZJH 退步只点名前几张

QString num2(double d) { return QString::number(d, 'f', 2); }   // 20261011 ZJH 分数两位小数
}   // namespace

QJsonObject BacktestResult::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("pass"), bPass);
    if (bStopped) o.insert(QStringLiteral("stopped"), true);
    if (!strReason.isEmpty()) o.insert(QStringLiteral("reason"), strReason);
    o.insert(QStringLiteral("summary"), strSummary);
    o.insert(QStringLiteral("n"), nSamples);
    o.insert(QStringLiteral("skipped"), nSkipped);
    o.insert(QStringLiteral("newFound"), nNewFound);
    o.insert(QStringLiteral("oldFound"), nOldFound);
    o.insert(QStringLiteral("min"), dMin);
    o.insert(QStringLiteral("mean"), dMean);
    o.insert(QStringLiteral("train"), dTrainScore);
    if (!lstRegressed.isEmpty()) o.insert(QStringLiteral("regressed"), QJsonArray::fromStringList(lstRegressed));
    if (bWorse) {   // 20261026 ZJH P2-t3：变差另记（调机态照用时右栏与效果条标红）
        o.insert(QStringLiteral("worse"), true);
        o.insert(QStringLiteral("worseText"), strWorse);
    }
    return o;
}

QString explainTrainFailure(const QVariantMap& roi, bool bHasMask, const HalconCpp::HRegion& hoMask, const QString& strWhat) {
    const bool bRect = roi.contains(QStringLiteral("r1")) && roi.contains(QStringLiteral("c1")) && roi.contains(QStringLiteral("r2"))
                       && roi.contains(QStringLiteral("c2"));
    if (bRect) {
        const double r1 = roi.value(QStringLiteral("r1")).toDouble(), c1 = roi.value(QStringLiteral("c1")).toDouble();
        const double r2 = roi.value(QStringLiteral("r2")).toDouble(), c2 = roi.value(QStringLiteral("c2")).toDouble();
        const double dShort = std::min(std::abs(r2 - r1), std::abs(c2 - c1)) + 1.0;   // 20261011 ZJH 短边（含端点）
        if (dShort < kMinBoxSide) {
            return QCoreApplication::translate("quartz::ui::BacktestJudge", "模型框太小（短边 %1 px，至少 %2 px）")
                .arg(static_cast<int>(dShort))
                .arg(static_cast<int>(kMinBoxSide));
        }
        if (bHasMask && hoMask.IsInitialized()) {
            try {
                // 20261011 ZJH 区域按整数像素：中心取整后再问（Hlong 重载会静默截断 double 实参，这里写明取整）
                const Hlong nRc = static_cast<Hlong>(std::lround((r1 + r2) / 2.0));
                const Hlong nCc = static_cast<Hlong>(std::lround((c1 + c2) / 2.0));
                if (hoMask.TestRegionPoint(nRc, nCc)) return QCoreApplication::translate("quartz::ui::BacktestJudge", "掩模盖住了模板中心");
                HalconCpp::HRegion box;
                box.GenRectangle1(std::min(r1, r2), std::min(c1, c2), std::max(r1, r2), std::max(c1, c2));
                double dR = 0.0, dC = 0.0;
                const double dBox = static_cast<double>(box.AreaCenter(&dR, &dC));
                const double dCover = static_cast<double>(box.Intersection(hoMask).AreaCenter(&dR, &dC));
                if (dBox > 0.0 && dCover / dBox >= kMaskCoverRatio) {
                    return QCoreApplication::translate("quartz::ui::BacktestJudge", "掩模几乎盖满了模型框（盖掉 %1%）").arg(static_cast<int>(dCover * 100.0 / dBox));
                }
            } catch (HalconCpp::HException&) {
                // 20261011 ZJH 区域坏了：不靠它解释，落到最后一句
            }
        }
    }
    return QCoreApplication::translate("quartz::ui::BacktestJudge", "训练图上都找不到它自己——模型框可能没框住%1，或框里的边缘太弱").arg(strWhat);
}

namespace {
// 20261011 ZJH 判据本体（样本来历的话由外层 judgeBacktest 接上）
BacktestResult judgeCore(const BacktestInputs& in) {
    BacktestResult r;
    r.dTrainScore = in.train.dScore;
    if (in.bStopped) {   // 20261011 ZJH 停止：不生效
        r.bStopped = true;
        r.strReason = QCoreApplication::translate("quartz::ui::BacktestJudge", "回测被停止，没有生效");
        r.strSummary = r.strReason;
        return r;
    }
    if (!in.train.bRan) {   // 20261011 ZJH 训练 / 跑训练图出错：原样带上算子的话
        r.strReason = in.train.strError.isEmpty() ? QCoreApplication::translate("quartz::ui::BacktestJudge", "训练失败")
                                                  : QCoreApplication::translate("quartz::ui::BacktestJudge", "训练失败：%1").arg(in.train.strError);
        r.strSummary = r.strReason;
        return r;
    }
    if (!in.train.bFound) {   // 20261011 ZJH 训练图上都找不到
        r.strReason = explainTrainFailure(in.roi, in.bHasMask, in.hoMask, in.strWhat);
        r.strSummary = QCoreApplication::translate("quartz::ui::BacktestJudge", "训练图上分数 %1 < 门限 %2：%3")
                           .arg(num2(in.train.dScore), num2(in.dThreshold), r.strReason);
        return r;
    }
    r.bApplicable = true;       // 20261026 ZJH P2-t3：训练图上找得到：模型成立（调机态变差也照用）
    double dSum = 0.0;          // 20261011 ZJH 候选找到的分数和
    double dMin = 0.0;          // 20261011 ZJH 候选找到的最低分
    double dWorstRegress = 1.0; // 20261011 ZJH 退步样本里候选的最高分（原因里给「最低 x」用：退步的分数都 < 门限）
    int nBoth = 0;              // 20261026 ZJH P2-t3：线上找到、候选跑成的张数（比最低分用同一批）
    for (const BacktestSample& s : in.samples) {
        // 20261011 ZJH 计不计入：有线上版本时以线上那一批跑成为准；首次训练以候选跑成为准；其余（读不了的图）跳过
        const bool bCounted = in.bHasOnline ? s.bOldRan : s.bNewRan;
        if (!bCounted) {
            ++r.nSkipped;
            continue;
        }
        ++r.nSamples;
        const bool bNewFound = s.bNewRan && s.bNewFound;
        if (s.bOldFound) ++r.nOldFound;
        if (bNewFound) {
            ++r.nNewFound;
            dSum += s.dNew;
            dMin = r.nNewFound == 1 ? s.dNew : std::min(dMin, s.dNew);
        }
        if (in.bHasOnline && s.bOldFound && !bNewFound) {   // 20261011 ZJH 退步：旧的找得到、新的找不到（含候选在这张图上出错）
            r.lstRegressed << QFileInfo(s.strPath).fileName();
            dWorstRegress = r.lstRegressed.size() == 1 ? s.dNew : std::max(dWorstRegress, s.dNew);
        }
        if (in.bHasOnline && s.bOldFound && s.bNewRan) {   // 20261026 ZJH P2-t3：同一批（线上找到的）上两边的最低分
            ++nBoth;
            r.dOldMin = nBoth == 1 ? s.dOld : std::min(r.dOldMin, s.dOld);
            r.dNewMinOnOld = nBoth == 1 ? s.dNew : std::min(r.dNewMinOnOld, s.dNew);
        }
    }
    // 20261026 ZJH P2-t3（裁定 P2t-5）：最低分掉超过 0.1 也算变差（只在有同一批可比时）
    const bool bDrop = nBoth > 0 && r.dOldMin - r.dNewMinOnOld > kBacktestMinDrop + 1e-9;
    r.dMin = r.nNewFound > 0 ? dMin : in.train.dScore;
    r.dMean = r.nNewFound > 0 ? dSum / r.nNewFound : in.train.dScore;
    if (!r.lstRegressed.isEmpty()) {
        QStringList lstShown = r.lstRegressed.mid(0, kNameShown);
        QString strNames = lstShown.join(QCoreApplication::translate("quartz::ui::BacktestJudge", "、"));   // 20261011 ZJH 列名字的分隔（英文是逗号）
        if (r.lstRegressed.size() > kNameShown) strNames += QCoreApplication::translate("quartz::ui::BacktestJudge", " 等");
        r.strReason = QCoreApplication::translate("quartz::ui::BacktestJudge", "有 %1 张旧版本找得到、新版本找不到（新版本最高只有 %2 < 门限 %3）：%4")
                          .arg(r.lstRegressed.size())
                          .arg(num2(dWorstRegress), num2(in.dThreshold), strNames);
        r.strSummary = r.strReason;
        r.bWorse = true;   // 20261026 ZJH P2-t3：退步是变差的一种
        r.strWorse = QCoreApplication::translate("quartz::ui::BacktestJudge", "按之前的最低分数回测少找到 %1 张（新版本 %2 张，旧版本 %3 张）")
                         .arg(r.lstRegressed.size()).arg(r.nNewFound).arg(r.nOldFound);
        return r;
    }
    if (bDrop) {   // 20261026 ZJH P2-t3：没少找到、但最低分掉得多
        r.bWorse = true;
        r.strWorse = QCoreApplication::translate("quartz::ui::BacktestJudge", "最低分从 %1 掉到 %2（掉 %3 > %4）")
                         .arg(num2(r.dOldMin), num2(r.dNewMinOnOld), num2(r.dOldMin - r.dNewMinOnOld), num2(kBacktestMinDrop));
        r.strReason = r.strWorse;
        r.strSummary = QCoreApplication::translate("quartz::ui::BacktestJudge", "回测 %1 张：新版本找到 %2 张，旧版本 %3 张；%4")
                           .arg(r.nSamples).arg(r.nNewFound).arg(r.nOldFound).arg(r.strWorse);
        return r;
    }
    r.bPass = true;
    QString strSkip;   // 20261011 ZJH 跳过的样本如实说
    if (r.nSkipped > 0) strSkip = QCoreApplication::translate("quartz::ui::BacktestJudge", "（%1 张读不了 / 跑不成，没计入）").arg(r.nSkipped);
    if (r.nSamples == 0) {
        r.strSummary = in.samples.isEmpty()
                           ? QCoreApplication::translate("quartz::ui::BacktestJudge", "没有可回测的生产图，只核了训练图（分数 %1）").arg(num2(in.train.dScore))
                           : QCoreApplication::translate("quartz::ui::BacktestJudge", "最近的生产图都读不了 / 跑不成，只核了训练图（分数 %1）").arg(num2(in.train.dScore));
    } else if (!in.bHasOnline) {
        r.strSummary = QCoreApplication::translate("quartz::ui::BacktestJudge", "首次训练：最近 %1 张里找到 %2 张（最低分 %3，平均 %4）")
                           .arg(r.nSamples)
                           .arg(r.nNewFound)
                           .arg(num2(r.dMin), num2(r.dMean))
                       + strSkip;
    } else {
        r.strSummary = QCoreApplication::translate("quartz::ui::BacktestJudge", "回测 %1 张：新版本找到 %2 张，旧版本 %3 张，没有退步（最低分 %4，平均 %5）")
                           .arg(r.nSamples)
                           .arg(r.nNewFound)
                           .arg(r.nOldFound)
                           .arg(num2(r.dMin), num2(r.dMean))
                       + strSkip;
    }
    return r;
}
}   // namespace

BacktestResult judgeBacktest(const BacktestInputs& in) {
    BacktestResult r = judgeCore(in);
    // 20261011 ZJH Q2c 评审 F13：样本的来历照写进说明（记录库没开 / 打不开、有几张回放图）——「没有可回测的生产图」要让人知道为什么
    if (!r.bStopped && !in.strSampleNote.isEmpty()) {
        r.strSummary += QCoreApplication::translate("quartz::ui::BacktestJudge", "；%1").arg(in.strSampleNote);
        if (!r.bPass) r.strReason += QCoreApplication::translate("quartz::ui::BacktestJudge", "；%1").arg(in.strSampleNote);
    }
    return r;
}

}   // namespace quartz::ui
