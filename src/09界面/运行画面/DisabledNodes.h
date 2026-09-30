#pragma once
// 20260925 ZJH A5b（阿丘对照 + 规格 #14「停用节点在生产态看得出来」）：
// 从调机态回到生产态时，**只提醒本次调机新停用的节点**。
//
// 为什么只看增量：用户的方案常年停着 7 个节点。每次回生产态都把这 7 个念一遍，第三次起就没人看了——
// 那等于没提醒。真正要防的是"调机时顺手勾掉一个试试、忘了勾回来就开线"，这个节点在生产中就**不检查**了，
// 而界面上没有任何东西会主动告诉你。
//
// 纯函数、只认 Solution：能在测试进程里真跑（挂提醒的 RunWindow 是 QWidget，测不到）
#include "Solution.h"

#include <QSet>
#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260925 ZJH 方案里所有停用的节点，每项「工位 · 节点」（多工位时要分得清是哪个工位的）
inline QStringList disabledNodesOf(const vision::Solution& solution) {
    QStringList lst;
    for (const vision::StationDef& st : solution.stations) {
        for (const vision::FlowNode& n : st.flow.nodes) {
            if (!n.bEnabled) lst << QStringLiteral("%1 · %2").arg(st.strName, n.strName);
        }
    }
    return lst;
}

// 20260925 ZJH after 里有、before 里没有的——也就是这次新停用的。顺序按 after（流程顺序），便于阅读。
// 反方向（这次重新启用的）不算：那是好事，不是要防的事
inline QStringList newlyDisabled(const QStringList& lstBefore, const QStringList& lstAfter) {
    const QSet<QString> setBefore(lstBefore.cbegin(), lstBefore.cend());
    QStringList lstNew;
    for (const QString& s : lstAfter) if (!setBefore.contains(s)) lstNew << s;
    return lstNew;
}

// 20260925 ZJH P1 复查 R5：**底栏提示里的名单只念前几个**。底栏一行字，停用了 12 个节点就念 12 个，
// 字比屏宽——而那种局面恰恰最需要被看见（一次停了一大片）。念前 nShow 个再报总数，
// 全名单在别处看得到（流程清单整行置灰、画布卡片蒙灰；缺省参数的节点画布上有琥珀三角）。
// 例：{"A","B","C","D"}, 2 → "A、B 等 4 个"；不超过 nShow 个就全念："A、B"
inline QStringList::size_type briefNamesCap() { return 2; }
inline QString briefNames(const QStringList& lst, QStringList::size_type nShow = briefNamesCap()) {
    if (lst.size() <= nShow) return lst.join(QCoreApplication::translate("quartz::ui::DisabledNodes", "、"));   // 不多：全念
    return QCoreApplication::translate("quartz::ui::DisabledNodes", "%1 等 %2 个").arg(lst.mid(0, nShow).join(QCoreApplication::translate("quartz::ui::DisabledNodes", "、"))).arg(lst.size());
}

}   // namespace quartz::ui
