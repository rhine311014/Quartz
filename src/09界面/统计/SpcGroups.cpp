// 20260928 ZJH ⑤b P7b：SPC 面板两级选择与各穴对比的纯逻辑（见 SpcGroups.h 头注）
#include "SpcGroups.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItem.h"   // instanceTagText：「3 号穴」全仓一处写法

#include <QStringList>

#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QVector<SpcItemGroup> spcItemGroups(const QVector<SpcKey>& vecKeys) {
    QVector<SpcItemGroup> vecGroups;
    for (const SpcKey& k : vecKeys) {
        auto it = std::find_if(vecGroups.begin(), vecGroups.end(), [&k](const SpcItemGroup& g) {
            return g.strStation == k.strStation && g.strNode == k.strNode && g.strItem == k.strItem;
        });
        if (it == vecGroups.end()) {   // 第一次见到这一项：另起一组
            vecGroups.push_back(SpcItemGroup{k.strStation, k.strNode, k.strItem, {}});
            it = vecGroups.end() - 1;
        }
        if (!it->vecCavities.contains(k.nCavity)) it->vecCavities.push_back(k.nCavity);
    }
    for (SpcItemGroup& g : vecGroups) std::sort(g.vecCavities.begin(), g.vecCavities.end());   // 穴位升序（-1 在最前）
    return vecGroups;
}

QString spcItemText(const SpcItemGroup& g) {
    QString strText = QStringLiteral("%1 · %2").arg(g.strNode, trTool(g.strItem));   // 20260930 ZJH P6g：项名上屏译（分组键仍是原文）
    if (g.isCavity()) {
        const int nCav = static_cast<int>(std::count_if(g.vecCavities.cbegin(), g.vecCavities.cend(), [](int n) { return n >= 0; }));
        strText += QCoreApplication::translate("quartz::ui::SpcGroups", "（%1 穴）").arg(nCav);
    }
    return strText;
}

QString spcCavityText(int nCavity) {
    return nCavity >= 0 ? abi::instanceTagText(nCavity, true) : QCoreApplication::translate("quartz::ui::SpcGroups", "不分穴");
}

QString spcRulesText(quint32 nRules) {
    // 20260928 ZJH 规则号写带圈数字（与 SpcMath 的规则注释、设置页同一种写法）；八条规则 = 位 0..7
    static const QStringList s_lstCircled{QStringLiteral("①"), QStringLiteral("②"), QStringLiteral("③"), QStringLiteral("④"),
                                          QStringLiteral("⑤"), QStringLiteral("⑥"), QStringLiteral("⑦"), QStringLiteral("⑧")};
    QStringList lst;
    for (int i = 0; i < s_lstCircled.size(); ++i) {
        if (nRules & (1u << i)) lst << s_lstCircled[i];
    }
    return lst.isEmpty() ? QStringLiteral("—") : lst.join(QCoreApplication::translate("quartz::ui::SpcGroups", "、"));
}

QVector<SpcCavityRow> spcCavityRows(const SpcStore& store, const SpcItemGroup& g) {
    QVector<SpcCavityRow> vecRows;
    for (int nCavity : g.vecCavities) {
        const SpcKey key{g.strStation, g.strNode, g.strItem, nCavity};
        const SpcSeries* pS = store.series(key);   // 拿到即用，不跨调用留指针
        if (!pS) continue;
        SpcCavityRow row;
        row.nCavity = nCavity;
        row.n = static_cast<int>(pS->vecPoints.size());
        QVector<double> vecVals;
        vecVals.reserve(pS->vecPoints.size());
        for (const SpcPoint& p : pS->vecPoints) vecVals.push_back(p.dValue);
        const SpcCapability cap = computeCapability(vecVals, pS->limits, pS->dLsl, pS->dUsl);
        // 20260928 ZJH 均值按缓冲里的点自己算：computeCapability 在基线冻结前整个不算（均值给 0），对比表不能写「0.000」
        double dSum = 0.0;
        for (double d : vecVals) dSum += d;
        row.dMean = vecVals.isEmpty() ? 0.0 : dSum / vecVals.size();
        row.bHasSigma = pS->bFrozen && pS->limits.bValid;
        row.dSigma = pS->limits.dSigmaWithin;
        row.bHasCpk = cap.bHasCpk;
        row.dCpk = cap.dCpk;
        row.nActiveRules = store.activeRules(key);
        row.bFlatBaseline = !pS->bFrozen && pS->bFlatBaseline;   // 20261029 ZJH 审核 P3b2：与单项面板同一判据（没冻结、且记着基线没有波动）
        vecRows.push_back(row);
    }
    // 20260928 ZJH 最差 = Cpk 最低的那一穴；有 Cpk 的不到两穴时不标（一个谈不上「最差」）
    int nWithCpk = 0;
    int nWorst = -1;
    for (int i = 0; i < vecRows.size(); ++i) {
        if (!vecRows[i].bHasCpk) continue;
        ++nWithCpk;
        if (nWorst < 0 || vecRows[i].dCpk < vecRows[nWorst].dCpk) nWorst = i;
    }
    if (nWithCpk >= 2 && nWorst >= 0) vecRows[nWorst].bWorst = true;
    return vecRows;
}

}   // namespace quartz::ui
