// 20261011 ZJH Q2d：群组——见头文件
#include "FlowGroups.h"

#include "Flow.h"
#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

namespace quartz::vision {

namespace {

// 20261011 ZJH 整份群组的 JSON（setFlowGroups 与 sanitizeGroups 比对共用一个写法）
QJsonArray groupsJson(const QVector<FlowGroup>& vecGroups) {
    QJsonArray arr;   // 每个群组一个对象
    for (const FlowGroup& g : vecGroups) {
        QJsonObject o = g.objRaw;   // 20261029 ZJH 全仓审核 A2-15：以读进来时的原文为底（本版本不认识的键原样保留），再盖上认得的两个键
        o.insert(QStringLiteral("name"), g.strName);
        o.insert(QStringLiteral("members"), QJsonArray::fromStringList(g.lstMembers));
        arr.push_back(o);
    }
    return arr;
}

// 20261011 ZJH Q2d-T10：已有群组当一个点（成员 → 群组名）之后的边——组内的边去掉、组外连成员的边改连群组。
// 凸要按收起后的样子算：两个各自凸的群组收起来也可能互为上下游（A → B、C → D，组 {A, D} 再组 {B, C}），那样排不出上下
QVector<FlowEdge> contractedEdges(const Flow& flow, QHash<QString, QString>* pMemberToGroup) {
    QHash<QString, QString> mapMember;   // 成员 → 群组名（一个节点只认第一个群组）
    for (const FlowGroup& g : flowGroups(flow)) {
        for (const QString& m : g.lstMembers) {
            if (!mapMember.contains(m)) mapMember.insert(m, g.strName);
        }
    }
    QVector<FlowEdge> vec;   // 收起后的边
    for (const FlowEdge& e : flow.edges) {
        FlowEdge c = e;
        c.strFrom = mapMember.value(e.strFrom, e.strFrom);
        c.strTo = mapMember.value(e.strTo, e.strTo);
        if (c.strFrom == c.strTo) continue;   // 20261011 ZJH 组内的边
        vec.push_back(c);
    }
    if (pMemberToGroup) *pMemberToGroup = mapMember;
    return vec;
}

// 20261011 ZJH 从 seeds 沿边（bDown 真 = 往下游，假 = 往上游）能走到的全部节点（不含 seeds 自己，除非绕回来——有向无环图里绕不回来）
QSet<QString> reachFrom(const QVector<FlowEdge>& vecEdges, const QSet<QString>& seeds, bool bDown) {
    QSet<QString> setSeen;            // 走到过的
    QStringList lstTodo(seeds.cbegin(), seeds.cend());   // 待展开
    while (!lstTodo.isEmpty()) {
        const QString strCur = lstTodo.takeLast();
        for (const FlowEdge& e : vecEdges) {
            const QString& strFrom = bDown ? e.strFrom : e.strTo;   // 沿这个方向的起点
            const QString& strTo = bDown ? e.strTo : e.strFrom;     // 终点
            if (strFrom != strCur || setSeen.contains(strTo)) continue;
            setSeen.insert(strTo);
            lstTodo << strTo;
        }
    }
    return setSeen;
}

}   // namespace

QVector<FlowGroup> flowGroups(const Flow& flow) {
    QVector<FlowGroup> vec;   // 读出来的群组
    for (const QJsonValue& v : flow.extra.value(QLatin1String(kGroupsKey)).toArray()) {
        const QJsonObject o = v.toObject();
        FlowGroup g;
        g.strName = o.value(QStringLiteral("name")).toString().trimmed();
        for (const QJsonValue& m : o.value(QStringLiteral("members")).toArray()) {
            const QString strMember = m.toString().trimmed();
            if (!strMember.isEmpty()) g.lstMembers << strMember;
        }
        if (g.strName.isEmpty()) continue;   // 20261011 ZJH 没名字的坏条目：跳过（sanitizeGroups 会把它清掉）
        g.objRaw = o;   // 20261029 ZJH 全仓审核 A2-15：原文留着，整份重写时不认识的键不丢
        vec.push_back(g);
    }
    return vec;
}

void setFlowGroups(Flow& flow, const QVector<FlowGroup>& vecGroups) {
    if (vecGroups.isEmpty()) {
        flow.extra.remove(QLatin1String(kGroupsKey));   // 20261011 ZJH 没有群组：删键（没有群组的流程逐字节不变）
        return;
    }
    flow.extra.insert(QLatin1String(kGroupsKey), groupsJson(vecGroups));
}

QString groupOf(const Flow& flow, const QString& strNode) {
    for (const FlowGroup& g : flowGroups(flow)) {
        if (g.lstMembers.contains(strNode)) return g.strName;   // 20261011 ZJH 一个节点最多在一个群组里：第一个就是
    }
    return QString();
}

bool canGroup(const Flow& flow, const QStringList& lstNodes, QString* pWhy) {
    QStringList lst;   // 20261011 ZJH 去重后的选中
    for (const QString& n : lstNodes) {
        if (!lst.contains(n)) lst << n;
    }
    if (lst.size() < 2) {
        if (pWhy) *pWhy = QCoreApplication::translate("FlowGroups", "至少选两个工具才能组合");
        return false;
    }
    for (const QString& n : lst) {
        if (!flow.node(n)) {
            if (pWhy) *pWhy = QCoreApplication::translate("FlowGroups", "「%1」不在这个流程里").arg(n);
            return false;
        }
        const QString strGroup = groupOf(flow, n);
        if (!strGroup.isEmpty()) {
            if (pWhy) *pWhy = QCoreApplication::translate("FlowGroups", "「%1」已在群组「%2」里：群组不能套群组，要改先取消组合").arg(n, strGroup);
            return false;
        }
    }
    // 20261011 ZJH 凸：组外节点不能既从成员走得到、又走得到成员——那样收成一个点以后它既在组前又在组后，排不出上下。
    // Q2d-T10：按已有群组收起后的图算（已有群组当一个点；选中的都不在群组里，见上）
    QHash<QString, QString> mapMember;   // 成员 → 群组名
    const QVector<FlowEdge> vecEdges = contractedEdges(flow, &mapMember);
    const QSet<QString> setMembers(lst.cbegin(), lst.cend());
    const QSet<QString> setDown = reachFrom(vecEdges, setMembers, true);   // 成员往下能到的
    const QSet<QString> setUp = reachFrom(vecEdges, setMembers, false);    // 能到成员的
    for (const FlowNode& node : flow.nodes) {   // 20261011 ZJH 按流程顺序找第一个夹在中间的（报原因稳定）
        const QString strShown = mapMember.value(node.strName, node.strName);   // 20261011 ZJH 收起后的名字（群组成员 = 群组名）
        if (setMembers.contains(strShown) || !setDown.contains(strShown) || !setUp.contains(strShown)) continue;
        if (pWhy) {
            *pWhy = QCoreApplication::translate("FlowGroups", "「%1」夹在要组合的工具中间（它的上游和下游都有选中的工具）：组合后排不出上下——把它也选上，或先调整顺序")
                        .arg(strShown);
        }
        return false;
    }
    return true;
}

QString nextGroupName(const Flow& flow) {
    const QString strBase = QCoreApplication::translate("FlowGroups", "组合");   // 20261011 ZJH MERLIC 的缺省名
    QSet<QString> setTaken;   // 20261011 ZJH 已占的名字：节点名 + 群组名（工具流程按名字认方框）
    for (const FlowNode& n : flow.nodes) setTaken.insert(n.strName);
    for (const FlowGroup& g : flowGroups(flow)) setTaken.insert(g.strName);
    if (!setTaken.contains(strBase)) return strBase;
    for (int i = 2;; ++i) {
        const QString strName = strBase + QString::number(i);   // 「组合2」「组合3」…
        if (!setTaken.contains(strName)) return strName;
    }
}

bool sanitizeGroups(Flow& flow) {
    QSet<QString> setNodeNames;   // 20261011 ZJH 节点名（群组名不能撞）
    for (const FlowNode& n : flow.nodes) setNodeNames.insert(n.strName);
    QSet<QString> setUsed;        // 20261011 ZJH 已进了前面某个群组的节点
    QSet<QString> setGroupNames;  // 20261011 ZJH 前面群组的名字
    QVector<FlowGroup> vecOut;    // 修好的
    for (const FlowGroup& g : flowGroups(flow)) {
        FlowGroup h;
        h.strName = g.strName;
        h.objRaw = g.objRaw;   // 20261029 ZJH 全仓审核 A2-15：修整只动成员，原文跟着走（不认识的键不算坏，也不丢）
        for (const QString& m : g.lstMembers) {
            if (!flow.node(m) || setUsed.contains(m) || h.lstMembers.contains(m)) continue;   // 20261011 ZJH 不在 / 已在别的组 / 重复：去掉
            h.lstMembers << m;
        }
        // 20261011 ZJH 剩不到两个、名字撞节点或前面的群组：解散
        if (h.lstMembers.size() < 2 || setNodeNames.contains(h.strName) || setGroupNames.contains(h.strName)) continue;
        for (const QString& m : h.lstMembers) setUsed.insert(m);
        setGroupNames.insert(h.strName);
        vecOut.push_back(h);
    }
    const QJsonValue vBefore = flow.extra.value(QLatin1String(kGroupsKey));   // 20261011 ZJH 原样（含 flowGroups 跳过的坏条目）
    const QJsonValue vAfter = vecOut.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(groupsJson(vecOut));
    if (vBefore == vAfter) return false;   // 20261011 ZJH 本来就好的：不动
    setFlowGroups(flow, vecOut);
    return true;
}

void renameInGroups(Flow& flow, const QString& strOld, const QString& strNew) {
    QVector<FlowGroup> vec = flowGroups(flow);
    bool bChanged = false;   // 20261011 ZJH 有没有成员叫旧名
    for (FlowGroup& g : vec) {
        for (QString& m : g.lstMembers) {
            if (m != strOld) continue;
            m = strNew;
            bChanged = true;
        }
    }
    if (bChanged) setFlowGroups(flow, vec);
}

void removeFromGroups(Flow& flow, const QString& strNode) {
    QVector<FlowGroup> vec = flowGroups(flow);
    bool bChanged = false;   // 20261011 ZJH 有没有群组含它
    for (qsizetype i = vec.size() - 1; i >= 0; --i) {
        if (vec[i].lstMembers.removeAll(strNode) == 0) continue;
        bChanged = true;
        if (vec[i].lstMembers.size() < 2) vec.removeAt(i);   // 20261011 ZJH 剩不到两个：解散
    }
    if (bChanged) setFlowGroups(flow, vec);
}

QString groupTailMember(const Flow& flow, const QStringList& lstMembers) {
    if (lstMembers.isEmpty()) return QString();   // 20261029 ZJH 不是群组：没有锚点
    QString strErr;   // 20261029 ZJH 成环时的说明（不用）
    const QStringList lstTopo = Flow::topoOrder(flow, &strErr);   // 20261029 ZJH 拓扑序
    for (auto it = lstTopo.crbegin(); it != lstTopo.crend(); ++it) {   // 20261029 ZJH 从下游往上找
        if (lstMembers.contains(*it)) return *it;   // 20261029 ZJH 第一个碰到的成员：没有别的成员在它下游
    }
    return lstMembers.last();   // 20261029 ZJH 拓扑序排不出（成环）/ 成员不在流程里：按组合时的顺序取最后一个
}

QString insertAnchorFor(const Flow& flow, const QString& strNode) {
    if (strNode.isEmpty()) return strNode;   // 20261029 ZJH 没选中：原样（调用方按「插到最后」处理）
    for (const FlowGroup& g : flowGroups(flow)) {   // 20261029 ZJH 它在哪个群组里
        if (g.lstMembers.contains(strNode)) return groupTailMember(flow, g.lstMembers);   // 20261029 ZJH 在群组里：插到整个群组之后
    }
    return strNode;   // 20261029 ZJH 不在群组里：就是它
}

}   // namespace quartz::vision
