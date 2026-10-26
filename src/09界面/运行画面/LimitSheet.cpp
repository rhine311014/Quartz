#include "LimitSheet.h"
#include "ToolCatalog.h"   // 20261027 ZJH A1-a1c：认 AI 类节点

#include <QSet>

#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260925 ZJH 数字按小数位写，去掉无意义的尾零（「12.50」写成「12.5」，整数不带小数点）
QString numberText(double d, int nDecimals) {
    QString s = QString::number(d, 'f', qBound(0, nDecimals, 10));
    if (s.contains(QLatin1Char('.'))) {
        while (s.endsWith(QLatin1Char('0'))) s.chop(1);
        if (s.endsWith(QLatin1Char('.'))) s.chop(1);
    }
    return s;
}

// 20260925 ZJH 一项的节点名：打包时填的 strNode 优先；没填（老算子 / 回放）就从「节点.字段」里取点号前那段（与改限小窗同一口径）
QString nodeOf(const QString& strNode, const QString& strSource) {
    return strNode.isEmpty() ? strSource.section(QLatin1Char('.'), 0, -2) : strNode;
}

// 20260925 ZJH 从检查项起一行：找判定档的键、读方案里的现值。找不到键返回假（不列）
bool makeRow(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNodeIn,
             const QString& strItem, const QString& strSource, const QString& strUnit, LimitSheetRow* pRow) {
    const QString strNode = nodeOf(strNodeIn, strSource);
    const vision::FlowNode* pNode = flow.node(strNode);
    if (!pNode) return false;   // 流程里已经没有这个节点了（记录是改流程之前的）
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);
    const LimitKeys keys = limitKeysFor(vecSpecs, fieldOfSource(strSource));
    if (!keys.found()) return false;   // 不是判定参数（只能在流程里改），这张表不列
    LimitSheetRow row;
    row.strNode = strNode;
    row.strItem = strItem;
    row.strSource = strSource;
    row.strUnit = strUnit;
    row.keys = keys;
    for (const abi::ParamSpec& spec : vecSpecs) {
        // 现值：方案里写了用写的，没写按规格缺省（参数可以是稀疏的）；小数位跟规格
        if (spec.strKey == keys.strMinKey) {
            row.dMin = pNode->params.value(spec.strKey, spec.varDefault).toDouble();
            row.nDecimals = spec.nDecimals;
        } else if (spec.strKey == keys.strMaxKey) {
            row.dMax = pNode->params.value(spec.strKey, spec.varDefault).toDouble();
            row.nDecimals = spec.nDecimals;
        }
    }
    *pRow = row;
    return true;
}

// 20261027 ZJH A1-a1c：这个节点是不是「判定在工具里」的 AI 工具（阈值是工具参数，这张表不套上下限）：深度学习三个；
// OCR 只在深度引擎下算（评审重要 2：传统字体的字符数 / 置信度照旧在表里改、按图集定限）
bool isAiNode(const vision::Flow& flow, const QString& strNode) {
    const vision::FlowNode* pNode = flow.node(strNode);
    if (!pNode || ToolCatalog::info(pNode->strType).category != ToolCategory::Ai) return false;
    if (pNode->strType == QLatin1String("Ocr")) return pNode->params.value(QStringLiteral("engine")).toString() == QLatin1String("deep");
    return true;
}

// 20261027 ZJH A1-a1c：AI 节点的那一行说明
LimitSheetRow selfJudgedRow(const QString& strNode) {
    LimitSheetRow row;
    row.strNode = strNode;
    row.strItem = QCoreApplication::translate("quartz::ui::LimitSheet", "自带判定（阈值在工具里）");
    row.bSelfJudged = true;
    return row;
}

// 20260925 ZJH 实测极值是否越出当前限值（不限的一边不算）
bool outside(double dSeenMin, double dSeenMax, double dMin, double dMax) {
    if (!abi::CheckItem::unlimited(dMin) && dSeenMin < dMin) return true;
    if (!abi::CheckItem::unlimited(dMax) && dSeenMax > dMax) return true;
    return false;
}

}   // namespace

QVector<LimitSheetRow> buildLimitSheet(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                       const QVector<abi::CheckItem>& vecLatest, const QVector<ItemStats>& vecImageSet,
                                       const LineValuesFn& fnLineValues) {
    QVector<LimitSheetRow> vecRows;
    QSet<QString> setSeen;   // 「节点|来源|名称」：同一项只出一行（最近一条记录与图集里都有它）
    // 20260928 ZJH ⑤b P3d：键加名称（R12）——逐个检测的 N 条同名同源照样并成一行；读码的「码文比对」「码文正则」来源同为 .text，只按来源会并错
    auto keyOf = [](const QString& strNode, const QString& strSource, const QString& strItem) {
        return strNode + QLatin1Char('|') + strSource + QLatin1Char('|') + strItem;
    };
    QSet<QString> setAiNodes;   // 20261027 ZJH A1-a1c：已出过说明行的 AI 节点
    // 20261027 ZJH A1-a1c：AI 节点的项一律不列，节点第一次出现的地方放一行说明（不管有没有判定档的键：「类别」这种找不到键的项也算）
    auto fnAi = [&](const QString& strNodeIn, const QString& strSource) {
        const QString strNode = nodeOf(strNodeIn, strSource);
        if (!isAiNode(flow, strNode)) return false;
        if (!setAiNodes.contains(strNode)) {
            setAiNodes.insert(strNode);
            vecRows.push_back(selfJudgedRow(strNode));
        }
        return true;
    };
    // 20260925 ZJH ① 最近一条记录里的检查项（顺序就是它们在记录里的顺序，大致是流程顺序）
    for (const abi::CheckItem& ci : vecLatest) {
        if (fnAi(ci.strNode, ci.strSource)) continue;   // 20261027 ZJH A1-a1c
        LimitSheetRow row;
        if (!makeRow(flow, registry, ci.strNode, ci.strName, ci.strSource, ci.strUnit, &row)) continue;
        if (setSeen.contains(keyOf(row.strNode, row.strSource, row.strItem))) continue;
        setSeen.insert(keyOf(row.strNode, row.strSource, row.strItem));
        row.bPerInstance = ci.nInstance >= 0;   // 20260928 ZJH ⑤b P3d：逐个检测的项
        vecRows.push_back(row);
    }
    // 20260925 ZJH ② 图集里出现过、最近一条记录里没有的项（比如产线还没跑、只对图集模拟运行过）
    for (const ItemStats& st : vecImageSet) {
        if (fnAi(st.strNode, st.strSource)) continue;   // 20261027 ZJH A1-a1c
        LimitSheetRow row;
        if (!makeRow(flow, registry, st.strNode, st.strName, st.strSource, st.strUnit, &row)) continue;
        if (setSeen.contains(keyOf(row.strNode, row.strSource, row.strItem))) continue;
        setSeen.insert(keyOf(row.strNode, row.strSource, row.strItem));
        vecRows.push_back(row);   // 20260928 ZJH ⑤b P3d：是不是逐个的由下面 ③ 配图集时一并定（图集统计的项至少有一个样本，必配得上）
    }
    // 20260925 ZJH ③ 给每行配实测：图集优先，没有才用产线近期（逐件值留在行里，改限后重算要用）
    for (LimitSheetRow& row : vecRows) {
        if (row.bSelfJudged) continue;   // 20261027 ZJH A1-a1c 说明行不配实测
        for (const ItemStats& st : vecImageSet) {
            if (nodeOf(st.strNode, st.strSource) != row.strNode || st.strSource != row.strSource || st.strName != row.strItem || st.n <= 0) continue;
            row.bHasImageSet = true;
            row.imageSet = st;
            if (st.bPerInstance) row.bPerInstance = true;   // 20260928 ZJH ⑤b P3d：图集里是逐个的也算
            break;
        }
        if (!row.bHasImageSet && fnLineValues) {
            const LineValues lv = fnLineValues(row.strNode, row.strItem);
            row.vecLine = lv.vecValues;
            row.vecLineRecords = lv.vecRecords;   // 20260928 ZJH ⑤b P7c：数件用
            row.nCavities = lv.nCavities;
        }
        recomputeSeen(row);
    }
    return vecRows;
}

void recomputeSeen(LimitSheetRow& row) {
    if (row.bHasImageSet) {
        // 图集：只有汇总（极值 / 均值 / σ），越限按极值判
        row.seen = LimitSheetRow::Seen::ImageSet;
        row.n = row.imageSet.n;
        row.dSeenMin = row.imageSet.dMin;
        row.dSeenMax = row.imageSet.dMax;
        row.dMean = row.imageSet.dMean;
        row.dSigma = row.imageSet.dSigma;
        row.nNg = -1;
        row.bOutside = outside(row.dSeenMin, row.dSeenMax, row.dMin, row.dMax);
        return;
    }
    // 20260928 ZJH ⑤b P7c：逐个检测的项才数件（记录号只在这时给）
    const LimitImpact impact = limitImpact(row.vecLine, row.dMin, row.dMax, row.bPerInstance ? row.vecLineRecords : QVector<quint64>{});   // 与运行时判定同一个 inRange
    if (impact.n <= 0) {   // 一个有效值都没有：「未运行」
        row.seen = LimitSheetRow::Seen::None;
        row.n = 0;
        row.nNg = -1;
        row.bOutside = false;
        return;
    }
    row.seen = LimitSheetRow::Seen::Line;
    row.n = impact.n;
    row.dSeenMin = impact.dMin;
    row.dSeenMax = impact.dMax;
    row.dMean = impact.dMean;
    row.nNg = impact.nNg;
    row.bOutside = impact.nNg > 0;
    row.nRecords = impact.nRecords;       // 20260928 ZJH ⑤b P7c
    row.nNgRecords = impact.nNgRecords;
}

QString limitCellText(double dValue, bool bHasKey, int nDecimals) {
    if (!bHasKey) return QStringLiteral("—");                                  // 这一项没有这一边的限（单边限）
    if (abi::CheckItem::unlimited(dValue)) return QCoreApplication::translate("quartz::ui::LimitSheet", "不限");      // 有键、值是哨兵
    return numberText(dValue, nDecimals);
}

bool parseLimitCell(const QString& strText, bool bLower, double* pOut) {
    const QString s = strText.trimmed();
    // 20260930 ZJH P6b：格子里显示的是当前界面语言的「不限」——两种写法都认（中文原文照认；英文不分大小写）
    const QString strUnlimited = QCoreApplication::translate("quartz::ui::LimitSheet", "不限");
    if (s.isEmpty() || s == QStringLiteral("不限") || s.compare(strUnlimited, Qt::CaseInsensitive) == 0) {   // 清空或写「不限」= 放开这一边（i18n: skip）
        *pOut = bLower ? -1e9 : 1e9;
        return true;
    }
    bool bOk = false;
    const double d = s.toDouble(&bOk);
    if (!bOk || !std::isfinite(d)) return false;   // 字母、「—」、NaN、inf 都不收
    *pOut = d;
    return true;
}

QString seenCellText(const LimitSheetRow& row) {
    if (row.bSelfJudged) return QStringLiteral("—");   // 20261027 ZJH A1-a1c 说明行：不是「未运行」
    const QString strRange = QStringLiteral("%1~%2").arg(numberText(row.dSeenMin, row.nDecimals), numberText(row.dSeenMax, row.nDecimals));
    // 20260928 ZJH ⑤b P3d（R12）：逐个检测的项一件 N 个样本——图集写「20 张 · 测量 120 次」，产线写「次」不写「件」
    const QString strWord = row.bPerInstance ? QCoreApplication::translate("quartz::ui::LimitSheet", "次") : QCoreApplication::translate("quartz::ui::LimitSheet", "件");
    switch (row.seen) {
    case LimitSheetRow::Seen::ImageSet:
        if (row.bPerInstance) {
            return QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 图集 %2 张 · 测量 %3 次%4").arg(strRange).arg(row.imageSet.nImages).arg(row.n)
                .arg(row.bOutside ? QCoreApplication::translate("quartz::ui::LimitSheet", "，越限") : QString());
        }
        return QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 图集 %2 张%3").arg(strRange).arg(row.n).arg(row.bOutside ? QCoreApplication::translate("quartz::ui::LimitSheet", "，越限") : QString());
    case LimitSheetRow::Seen::Line: {
        // 20260928 ZJH ⑤b P7c（R12 / R13）：括号里补件数（逐个的项）与几个穴位合计；超限补涉及几件
        QStringList lstParts;
        if (row.bPerInstance && row.nRecords > 0) lstParts << QCoreApplication::translate("quartz::ui::LimitSheet", "%1 件").arg(row.nRecords);
        if (row.nCavities > 1) lstParts << QCoreApplication::translate("quartz::ui::LimitSheet", "%1 个穴位合计").arg(row.nCavities);
        QString strNg;
        if (row.nNg > 0) {
            strNg = QCoreApplication::translate("quartz::ui::LimitSheet", "，%1 %2超限").arg(row.nNg).arg(strWord);
            if (row.bPerInstance && row.nNgRecords > 0) strNg += QCoreApplication::translate("quartz::ui::LimitSheet", "（涉及 %1 件）").arg(row.nNgRecords);
        }
        return QCoreApplication::translate("quartz::ui::LimitSheet", "%1 · 产线近 %2 %3%4%5").arg(strRange).arg(row.n).arg(strWord)
            .arg(lstParts.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::LimitSheet", "（%1）").arg(lstParts.join(QStringLiteral(" · "))), strNg);
    }
    default:
        return QCoreApplication::translate("quartz::ui::LimitSheet", "未运行");
    }
}

}
