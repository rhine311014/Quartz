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

}   // namespace quartz::ui
