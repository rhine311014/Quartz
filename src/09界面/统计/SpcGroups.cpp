// 20260928 ZJH ⑤b P7b：SPC 面板两级选择与各穴对比的纯逻辑（见 SpcGroups.h 头注）
#include "SpcGroups.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItem.h"   // instanceTagText：「3 号穴」全仓一处写法

#include <QStringList>

#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 把全部序列键按「工位 · 节点 · 项」分组，组内收集穴位号
QVector<SpcItemGroup> spcItemGroups(const QVector<SpcKey>& vecKeys) {
    QVector<SpcItemGroup> vecGroups;  // 20261031 ZJH 分好的组，按第一次出现的顺序
    // 20261031 ZJH 逐个序列键归组
    for (const SpcKey& k : vecKeys) {
        // 20261031 ZJH 在已有组里找同工位、同节点、同项名的那一组
        auto it = std::find_if(vecGroups.begin(), vecGroups.end(), [&k](const SpcItemGroup& g) {
            // 20261031 ZJH 三段都相同才算同一项，穴位号不参与比较
            return g.strStation == k.strStation && g.strNode == k.strNode && g.strItem == k.strItem;
        });
        if (it == vecGroups.end()) {   // 第一次见到这一项：另起一组
            vecGroups.push_back(SpcItemGroup{k.strStation, k.strNode, k.strItem, {}});  // 20261031 ZJH 新组穴位表先空着，紧接着补进这一条的穴位
            it = vecGroups.end() - 1;  // 20261031 ZJH 迭代器指向刚加的那一组
        }
        if (!it->vecCavities.contains(k.nCavity)) it->vecCavities.push_back(k.nCavity);        // 20261031 ZJH 同一穴位只记一次
    }
    for (SpcItemGroup& g : vecGroups) std::sort(g.vecCavities.begin(), g.vecCavities.end());   // 穴位升序（-1 在最前）
    return vecGroups;  // 20261031 ZJH 返回分好的组
}

// 20261031 ZJH 第一级下拉的字：节点 · 项，分穴的再加穴数
QString spcItemText(const SpcItemGroup& g) {
    QString strText = QStringLiteral("%1 · %2").arg(g.strNode, trTool(g.strItem));   // 20260930 ZJH P6g：项名上屏译（分组键仍是原文）
    if (g.isCavity()) {  // 20261031 ZJH 这一项有分穴的序列时补「（N 穴）」
        // 20261031 ZJH 只数穴位号不小于 0 的，不分穴那条不算
        const int nCav = static_cast<int>(std::count_if(g.vecCavities.cbegin(), g.vecCavities.cend(), [](int n) { return n >= 0; }));
        strText += QCoreApplication::translate("quartz::ui::SpcGroups", "（%1 穴）").arg(nCav);  // 20261031 ZJH 后缀写穴数
    }
    return strText;  // 20261031 ZJH 返回下拉显示的字
}

// 20261031 ZJH 第二级下拉的字：穴位号写成「3 号穴」，-1 写「不分穴」
QString spcCavityText(int nCavity) {
    // 20261031 ZJH 穴位号不小于 0 走全仓统一写法，否则写不分穴
    return nCavity >= 0 ? abi::instanceTagText(nCavity, true) : QCoreApplication::translate("quartz::ui::SpcGroups", "不分穴");
}

// 20261031 ZJH 规则位掩码写成带圈数字，用顿号连接
QString spcRulesText(quint32 nRules) {
    // 20260928 ZJH 规则号写带圈数字（与 SpcMath 的规则注释、设置页同一种写法）；八条规则 = 位 0..7
    static const QStringList s_lstCircled{QStringLiteral("①"), QStringLiteral("②"), QStringLiteral("③"), QStringLiteral("④"),
                                          QStringLiteral("⑤"), QStringLiteral("⑥"), QStringLiteral("⑦"), QStringLiteral("⑧")};
    QStringList lst;  // 20261031 ZJH 命中的规则对应的带圈数字
    for (int i = 0; i < s_lstCircled.size(); ++i) {  // 20261031 ZJH 逐位看 8 条规则
        if (nRules & (1u << i)) lst << s_lstCircled[i];  // 20261031 ZJH 该位为 1 就收这条规则的编号
    }
    // 20261031 ZJH 一条都没有时写破折号，否则用顿号连起来
    return lst.isEmpty() ? QStringLiteral("—") : lst.join(QCoreApplication::translate("quartz::ui::SpcGroups", "、"));
}

// 20261031 ZJH 算各穴对比表：每条能取到的序列一行，再标出 Cpk 最低的那一穴
QVector<SpcCavityRow> spcCavityRows(const SpcStore& store, const SpcItemGroup& g) {
    QVector<SpcCavityRow> vecRows;                 // 20261031 ZJH 表的各行
    // 20261031 ZJH 按穴位号顺序逐条序列取数
    for (int nCavity : g.vecCavities) {
        const SpcKey key{g.strStation, g.strNode, g.strItem, nCavity};  // 20261031 ZJH 这一穴对应的序列键
        const SpcSeries* pS = store.series(key);   // 拿到即用，不跨调用留指针
        if (!pS) continue;  // 20261031 ZJH 取不到这条序列就跳过
        SpcCavityRow row;   // 20261031 ZJH 这一行
        row.nCavity = nCavity;                     // 20261031 ZJH 穴位号
        row.n = static_cast<int>(pS->vecPoints.size());  // 20261031 ZJH 缓冲里的点数
        QVector<double> vecVals;                   // 20261031 ZJH 缓冲里各点的数值
        vecVals.reserve(pS->vecPoints.size());     // 20261031 ZJH 预留空间，与点数相同
        for (const SpcPoint& p : pS->vecPoints) vecVals.push_back(p.dValue);  // 20261031 ZJH 抽出各点的数值
        const SpcCapability cap = computeCapability(vecVals, pS->limits, pS->dLsl, pS->dUsl);  // 20261031 ZJH 用这条序列的限线和规格算能力指标
        // 20260928 ZJH 均值按缓冲里的点自己算：computeCapability 在基线冻结前整个不算（均值给 0），对比表不能写「0.000」
        double dSum = 0.0;
        for (double d : vecVals) dSum += d;  // 20261031 ZJH 累加各点数值
        row.dMean = vecVals.isEmpty() ? 0.0 : dSum / vecVals.size();  // 20261031 ZJH 没有点时均值记 0，否则取平均
        row.bHasSigma = pS->bFrozen && pS->limits.bValid;             // 20261031 ZJH 基线冻结且限线有效才显示 σ
        row.dSigma = pS->limits.dSigmaWithin;  // 20261031 ZJH 组内 σ̂ 取自限线
        row.bHasCpk = cap.bHasCpk;             // 20261031 ZJH 能否显示 Cpk
        row.dCpk = cap.dCpk;                   // 20261031 ZJH Cpk 值
        row.nActiveRules = store.activeRules(key);               // 20261031 ZJH 这条序列眼下成立着的判异规则
        row.bFlatBaseline = !pS->bFrozen && pS->bFlatBaseline;   // 20261029 ZJH 审核 P3b2：与单项面板同一判据（没冻结、且记着基线没有波动）
        vecRows.push_back(row);                // 20261031 ZJH 收进表里
    }
    // 20260928 ZJH 最差 = Cpk 最低的那一穴；有 Cpk 的不到两穴时不标（一个谈不上「最差」）
    int nWithCpk = 0;
    int nWorst = -1;  // 20261031 ZJH Cpk 最低那一行的下标，-1 表示还没有
    // 20261031 ZJH 逐行找有 Cpk 的行里最低的那一行
    for (int i = 0; i < vecRows.size(); ++i) {
        if (!vecRows[i].bHasCpk) continue;  // 20261031 ZJH 没有 Cpk 的行不参与比较
        ++nWithCpk;   // 20261031 ZJH 有 Cpk 的行数加一
        if (nWorst < 0 || vecRows[i].dCpk < vecRows[nWorst].dCpk) nWorst = i;  // 20261031 ZJH 第一行或更低时换成这一行
    }
    if (nWithCpk >= 2 && nWorst >= 0) vecRows[nWorst].bWorst = true;           // 20261031 ZJH 有 Cpk 的行不少于两行才标最差
    return vecRows;  // 20261031 ZJH 返回各穴对比表
}

}   // namespace quartz::ui
