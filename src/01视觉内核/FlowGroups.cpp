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
    for (const FlowGroup& g : vecGroups) {  // 20261031 ZJH 逐个群组转成 JSON 对象
        QJsonObject o = g.objRaw;   // 20261029 ZJH 全仓审核 A2-15：以读进来时的原文为底（本版本不认识的键原样保留），再盖上认得的两个键
        o.insert(QStringLiteral("name"), g.strName);  // 20261031 ZJH 盖上群组名
        o.insert(QStringLiteral("members"), QJsonArray::fromStringList(g.lstMembers));  // 20261031 ZJH 盖上成员表
        arr.push_back(o);           // 20261031 ZJH 收进数组
    }
    return arr;                     // 20261031 ZJH 返回整份群组数组
}

// 20261011 ZJH Q2d-T10：已有群组当一个点（成员 → 群组名）之后的边——组内的边去掉、组外连成员的边改连群组。
// 凸要按收起后的样子算：两个各自凸的群组收起来也可能互为上下游（A → B、C → D，组 {A, D} 再组 {B, C}），那样排不出上下
QVector<FlowEdge> contractedEdges(const Flow& flow, QHash<QString, QString>* pMemberToGroup) {
    QHash<QString, QString> mapMember;   // 成员 → 群组名（一个节点只认第一个群组）
    for (const FlowGroup& g : flowGroups(flow)) {  // 20261031 ZJH 遍历现有群组，登记成员归属
        for (const QString& m : g.lstMembers) {    // 20261031 ZJH 逐个成员
            if (!mapMember.contains(m)) mapMember.insert(m, g.strName);  // 20261031 ZJH 先到先得：只认第一个群组
        }
    }
    QVector<FlowEdge> vec;   // 收起后的边
    for (const FlowEdge& e : flow.edges) {  // 20261031 ZJH 逐条原始连线
        FlowEdge c = e;                     // 20261031 ZJH 拷一份，改端点
        c.strFrom = mapMember.value(e.strFrom, e.strFrom);  // 20261031 ZJH 起点是群组成员就换成群组名
        c.strTo = mapMember.value(e.strTo, e.strTo);        // 20261031 ZJH 终点同理
        if (c.strFrom == c.strTo) continue;   // 20261011 ZJH 组内的边
        vec.push_back(c);                     // 20261031 ZJH 收下这条收起后的边
    }
    if (pMemberToGroup) *pMemberToGroup = mapMember;  // 20261031 ZJH 调用方要成员归属表就交回
    return vec;  // 20261031 ZJH 返回收起后的边
}

// 20261011 ZJH 从 seeds 沿边（bDown 真 = 往下游，假 = 往上游）能走到的全部节点（不含 seeds 自己，除非绕回来——有向无环图里绕不回来）
QSet<QString> reachFrom(const QVector<FlowEdge>& vecEdges, const QSet<QString>& seeds, bool bDown) {
    QSet<QString> setSeen;            // 走到过的
    QStringList lstTodo(seeds.cbegin(), seeds.cend());   // 待展开
    // 20261031 ZJH 深度优先展开，直到没有待走的点
    while (!lstTodo.isEmpty()) {
        const QString strCur = lstTodo.takeLast();                  // 20261031 ZJH 取出一个待展开的点
        for (const FlowEdge& e : vecEdges) {                        // 20261031 ZJH 扫全部边，找从它出发的
            const QString& strFrom = bDown ? e.strFrom : e.strTo;   // 沿这个方向的起点
            const QString& strTo = bDown ? e.strTo : e.strFrom;     // 终点
            if (strFrom != strCur || setSeen.contains(strTo)) continue;  // 20261031 ZJH 不是从当前点出发，或终点已走过：跳过
            setSeen.insert(strTo);  // 20261031 ZJH 记为走到过
            lstTodo << strTo;       // 20261031 ZJH 终点继续往下展开
        }
    }
    return setSeen;                 // 20261031 ZJH 返回能走到的全部节点
}

}   // namespace

// 20261031 ZJH 从流程附加段读出群组表，名字和成员去首尾空白，坏条目跳过
QVector<FlowGroup> flowGroups(const Flow& flow) {
    QVector<FlowGroup> vec;   // 读出来的群组
    for (const QJsonValue& v : flow.extra.value(QLatin1String(kGroupsKey)).toArray()) {  // 20261031 ZJH 群组键下的数组，逐项读
        const QJsonObject o = v.toObject();  // 20261031 ZJH 一项群组对象
        FlowGroup g;          // 20261031 ZJH 读出来的这个群组
        g.strName = o.value(QStringLiteral("name")).toString().trimmed();                // 20261031 ZJH 群组名，去首尾空白
        for (const QJsonValue& m : o.value(QStringLiteral("members")).toArray()) {       // 20261031 ZJH 逐个成员名
            const QString strMember = m.toString().trimmed();  // 20261031 ZJH 成员名，去首尾空白
            if (!strMember.isEmpty()) g.lstMembers << strMember;  // 20261031 ZJH 空名不收
        }
        if (g.strName.isEmpty()) continue;   // 20261011 ZJH 没名字的坏条目：跳过（sanitizeGroups 会把它清掉）
        g.objRaw = o;   // 20261029 ZJH 全仓审核 A2-15：原文留着，整份重写时不认识的键不丢
        vec.push_back(g);                    // 20261031 ZJH 收下这个群组
    }
    return vec;         // 20261031 ZJH 返回读到的群组
}

// 20261031 ZJH 把群组表整份写回流程附加段
void setFlowGroups(Flow& flow, const QVector<FlowGroup>& vecGroups) {
    if (vecGroups.isEmpty()) {  // 20261031 ZJH 一个群组都没有
        flow.extra.remove(QLatin1String(kGroupsKey));   // 20261011 ZJH 没有群组：删键（没有群组的流程逐字节不变）
        return;                 // 20261031 ZJH 删完键直接返回
    }
    flow.extra.insert(QLatin1String(kGroupsKey), groupsJson(vecGroups));  // 20261031 ZJH 整份覆盖写入
}

// 20261031 ZJH 查节点属于哪个群组
QString groupOf(const Flow& flow, const QString& strNode) {
    for (const FlowGroup& g : flowGroups(flow)) {               // 20261031 ZJH 逐个群组找
        if (g.lstMembers.contains(strNode)) return g.strName;   // 20261011 ZJH 一个节点最多在一个群组里：第一个就是
    }
    return QString();  // 20261031 ZJH 不在任何群组里：返回空串
}

// 20261031 ZJH 检查选中的这几个节点能不能组成一个新群组，不能时给原因
bool canGroup(const Flow& flow, const QStringList& lstNodes, QString* pWhy) {
    QStringList lst;   // 20261011 ZJH 去重后的选中
    for (const QString& n : lstNodes) {  // 20261031 ZJH 选中的逐个去重
        if (!lst.contains(n)) lst << n;  // 20261031 ZJH 没收过才收
    }
    if (lst.size() < 2) {                // 20261031 ZJH 去重后不到两个
        if (pWhy) *pWhy = QCoreApplication::translate("FlowGroups", "至少选两个工具才能组合");  // 20261031 ZJH 说明原因
        return false;                    // 20261031 ZJH 不能组合
    }
    for (const QString& n : lst) {       // 20261031 ZJH 逐个核选中的节点
        if (!flow.node(n)) {             // 20261031 ZJH 节点不在流程里
            if (pWhy) *pWhy = QCoreApplication::translate("FlowGroups", "「%1」不在这个流程里").arg(n);  // 20261031 ZJH 说明哪个不在
            return false;                // 20261031 ZJH 不能组合
        }
        const QString strGroup = groupOf(flow, n);  // 20261031 ZJH 这个节点已在的群组
        if (!strGroup.isEmpty()) {                  // 20261031 ZJH 已在别的群组里：不允许套组
            // 20261031 ZJH 说明它在哪个群组、怎么改
            if (pWhy) *pWhy = QCoreApplication::translate("FlowGroups", "「%1」已在群组「%2」里：群组不能套群组，要改先取消组合").arg(n, strGroup);
            return false;  // 20261031 ZJH 不能组合
        }
    }
    // 20261011 ZJH 凸：组外节点不能既从成员走得到、又走得到成员——那样收成一个点以后它既在组前又在组后，排不出上下。
    // Q2d-T10：按已有群组收起后的图算（已有群组当一个点；选中的都不在群组里，见上）
    QHash<QString, QString> mapMember;   // 成员 → 群组名
    const QVector<FlowEdge> vecEdges = contractedEdges(flow, &mapMember);  // 20261031 ZJH 已有群组收起后的边，同时拿到成员归属表
    const QSet<QString> setMembers(lst.cbegin(), lst.cend());              // 20261031 ZJH 选中节点的集合
    const QSet<QString> setDown = reachFrom(vecEdges, setMembers, true);   // 成员往下能到的
    const QSet<QString> setUp = reachFrom(vecEdges, setMembers, false);    // 能到成员的
    for (const FlowNode& node : flow.nodes) {   // 20261011 ZJH 按流程顺序找第一个夹在中间的（报原因稳定）
        const QString strShown = mapMember.value(node.strName, node.strName);   // 20261011 ZJH 收起后的名字（群组成员 = 群组名）
        if (setMembers.contains(strShown) || !setDown.contains(strShown) || !setUp.contains(strShown)) continue;  // 20261031 ZJH 是选中的本身，或不同时处在选中节点的下游与上游：不算夹在中间
        if (pWhy) {  // 20261031 ZJH 调用方要原因
            // 20261031 ZJH 说明哪个节点夹在中间、怎么改
            *pWhy = QCoreApplication::translate("FlowGroups", "「%1」夹在要组合的工具中间（它的上游和下游都有选中的工具）：组合后排不出上下——把它也选上，或先调整顺序")
                        .arg(strShown);
        }
        return false;  // 20261031 ZJH 不凸：不能组合
    }
    return true;       // 20261031 ZJH 全部检查通过：可以组合
}

// 20261031 ZJH 起一个不撞节点名和群组名的缺省群组名
QString nextGroupName(const Flow& flow) {
    const QString strBase = QCoreApplication::translate("FlowGroups", "组合");   // 20261011 ZJH MERLIC 的缺省名
    QSet<QString> setTaken;   // 20261011 ZJH 已占的名字：节点名 + 群组名（工具流程按名字认方框）
    for (const FlowNode& n : flow.nodes) setTaken.insert(n.strName);           // 20261031 ZJH 节点名都算已占
    for (const FlowGroup& g : flowGroups(flow)) setTaken.insert(g.strName);    // 20261031 ZJH 已有群组名也算已占
    if (!setTaken.contains(strBase)) return strBase;            // 20261031 ZJH 缺省名没被占：直接用
    for (int i = 2;; ++i) {  // 20261031 ZJH 依次试「组合2」「组合3」…直到不撞
        const QString strName = strBase + QString::number(i);   // 「组合2」「组合3」…
        if (!setTaken.contains(strName)) return strName;        // 20261031 ZJH 找到没被占的就用它
    }
}

// 20261031 ZJH 修整群组表：成员不在流程里的去掉、重复的只留第一个组、不够两个的解散
bool sanitizeGroups(Flow& flow) {
    QSet<QString> setNodeNames;   // 20261011 ZJH 节点名（群组名不能撞）
    for (const FlowNode& n : flow.nodes) setNodeNames.insert(n.strName);  // 20261031 ZJH 收集全部节点名
    QSet<QString> setUsed;        // 20261011 ZJH 已进了前面某个群组的节点
    QSet<QString> setGroupNames;  // 20261011 ZJH 前面群组的名字
    QVector<FlowGroup> vecOut;    // 修好的
    for (const FlowGroup& g : flowGroups(flow)) {  // 20261031 ZJH 逐个读到的群组
        FlowGroup h;           // 20261031 ZJH 修整后的群组
        h.strName = g.strName;                     // 20261031 ZJH 名字照搬
        h.objRaw = g.objRaw;   // 20261029 ZJH 全仓审核 A2-15：修整只动成员，原文跟着走（不认识的键不算坏，也不丢）
        for (const QString& m : g.lstMembers) {    // 20261031 ZJH 逐个成员核一遍
            if (!flow.node(m) || setUsed.contains(m) || h.lstMembers.contains(m)) continue;   // 20261011 ZJH 不在 / 已在别的组 / 重复：去掉
            h.lstMembers << m;                     // 20261031 ZJH 合格的成员收下
        }
        // 20261011 ZJH 剩不到两个、名字撞节点或前面的群组：解散
        if (h.lstMembers.size() < 2 || setNodeNames.contains(h.strName) || setGroupNames.contains(h.strName)) continue;
        for (const QString& m : h.lstMembers) setUsed.insert(m);  // 20261031 ZJH 这些成员登记为已占用
        setGroupNames.insert(h.strName);  // 20261031 ZJH 记下这个群组名，后面的不许撞
        vecOut.push_back(h);              // 20261031 ZJH 收下修好的群组
    }
    const QJsonValue vBefore = flow.extra.value(QLatin1String(kGroupsKey));   // 20261011 ZJH 原样（含 flowGroups 跳过的坏条目）
    const QJsonValue vAfter = vecOut.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(groupsJson(vecOut));  // 20261031 ZJH 修好后的 JSON，没有群组时为未定义值（与删键等价）
    if (vBefore == vAfter) return false;   // 20261011 ZJH 本来就好的：不动
    setFlowGroups(flow, vecOut);           // 20261031 ZJH 有改动：整份写回
    return true;  // 20261031 ZJH 改过了
}

// 20261031 ZJH 节点改名后，把群组成员里的旧名换成新名
void renameInGroups(Flow& flow, const QString& strOld, const QString& strNew) {
    QVector<FlowGroup> vec = flowGroups(flow);  // 20261031 ZJH 读出全部群组
    bool bChanged = false;   // 20261011 ZJH 有没有成员叫旧名
    for (FlowGroup& g : vec) {                  // 20261031 ZJH 逐个群组
        for (QString& m : g.lstMembers) {       // 20261031 ZJH 逐个成员，取引用以便原地改
            if (m != strOld) continue;          // 20261031 ZJH 不是旧名：跳过
            m = strNew;  // 20261031 ZJH 换成新名
            bChanged = true;                    // 20261031 ZJH 记下有改动
        }
    }
    if (bChanged) setFlowGroups(flow, vec);     // 20261031 ZJH 有改动才写回
}

// 20261031 ZJH 节点删除后，从群组成员里去掉它
void removeFromGroups(Flow& flow, const QString& strNode) {
    QVector<FlowGroup> vec = flowGroups(flow);  // 20261031 ZJH 读出全部群组
    bool bChanged = false;   // 20261011 ZJH 有没有群组含它
    for (qsizetype i = vec.size() - 1; i >= 0; --i) {        // 20261031 ZJH 倒序遍历，删群组时下标不乱
        if (vec[i].lstMembers.removeAll(strNode) == 0) continue;  // 20261031 ZJH 这个群组不含它：跳过
        bChanged = true;     // 20261031 ZJH 记下有改动
        if (vec[i].lstMembers.size() < 2) vec.removeAt(i);   // 20261011 ZJH 剩不到两个：解散
    }
    if (bChanged) setFlowGroups(flow, vec);                  // 20261031 ZJH 有改动才写回
}

// 20261031 ZJH 插到群组之后时用的锚点：群组里拓扑序最后一个成员
QString groupTailMember(const Flow& flow, const QStringList& lstMembers) {
    if (lstMembers.isEmpty()) return QString();   // 20261029 ZJH 不是群组：没有锚点
    QString strErr;   // 20261029 ZJH 成环时的说明（不用）
    const QStringList lstTopo = Flow::topoOrder(flow, &strErr);   // 20261029 ZJH 拓扑序
    for (auto it = lstTopo.crbegin(); it != lstTopo.crend(); ++it) {   // 20261029 ZJH 从下游往上找
        if (lstMembers.contains(*it)) return *it;   // 20261029 ZJH 第一个碰到的成员：没有别的成员在它下游
    }
    return lstMembers.last();   // 20261029 ZJH 拓扑序排不出（成环）/ 成员不在流程里：按组合时的顺序取最后一个
}

// 20261031 ZJH 新工具插在这个节点之后时的实际锚点：节点在群组里就换成群组尾成员
QString insertAnchorFor(const Flow& flow, const QString& strNode) {
    if (strNode.isEmpty()) return strNode;   // 20261029 ZJH 没选中：原样（调用方按「插到最后」处理）
    for (const FlowGroup& g : flowGroups(flow)) {   // 20261029 ZJH 它在哪个群组里
        if (g.lstMembers.contains(strNode)) return groupTailMember(flow, g.lstMembers);   // 20261029 ZJH 在群组里：插到整个群组之后
    }
    return strNode;   // 20261029 ZJH 不在群组里：就是它
}

}   // namespace quartz::vision
