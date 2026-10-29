// 20261011 ZJH Q2b-T2 工具工作区的连接逻辑（见头文件）
#include "ToolConnect.h"
#include "CheckItem.h"          // abi::kFieldOk：点名列表只列出「通过」的工具
#include "FlowGroups.h"         // 20261029 ZJH 审核 A8-3：insertAnchorFor（选中的在群组里 → 插到群组之后）
#include "ImageBinding.h"       // nodeTakesImageInput / imageKeyForUpstream：插入时自动连图
#include "ToolFlowGeometry.h"   // toolEdgeKind：断开后边的去留

#include <QHash>
#include <QQueue>
#include <QSet>

namespace quartz::ui {

namespace {

// 20261011 ZJH 拓扑序；成环 / 重名时退回存放顺序（候选列表照样能出，只是不按执行先后）
QStringList orderOf(const vision::Flow& flow) {
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    QStringList lst = vision::Flow::topoOrder(flow, &strErr);
    if (lst.size() == flow.nodes.size()) return lst;
    lst.clear();
    for (const vision::FlowNode& n : flow.nodes) lst << n.strName;
    return lst;   // 20261011 ZJH 存放顺序
}

// 20261011 ZJH 沿边往一个方向走能到的全部节点（不含自己）：bDown 真 = 下游，假 = 上游
QSet<QString> reachOf(const vision::Flow& flow, const QString& strNode, bool bDown) {
    QHash<QString, QStringList> mapAdj;   // 20261011 ZJH 邻接表
    for (const vision::FlowEdge& e : flow.edges) {
        if (bDown) mapAdj[e.strFrom] << e.strTo;
        else mapAdj[e.strTo] << e.strFrom;
    }
    QSet<QString> setSeen;   // 20261011 ZJH 已到
    QQueue<QString> queue;
    queue.enqueue(strNode);
    while (!queue.isEmpty()) {
        const QString strCur = queue.dequeue();
        for (const QString& strNext : mapAdj.value(strCur)) {
            if (strNext == strNode || setSeen.contains(strNext)) continue;   // 20261011 ZJH 自己不算；环上不绕圈
            setSeen.insert(strNext);
            queue.enqueue(strNext);
        }
    }
    return setSeen;   // 20261011 ZJH 返回
}

// 20261011 ZJH 工作区能连的引用格式（整表类——PLC 写表、计算规则、发送模板——只在右栏面板改）
bool connectableFormat(vision::NodeRefFormat format) {
    return vision::isConnectionFormat(format);   // 20261024 ZJH P2-a5：与「连线归方案」同一判定（合成 / 抽配方用的那份），只此一处
}

// 20261011 ZJH 名字列表（分号分隔、两头空白不算、空项不要）
QStringList nameItems(const QString& strValue) {
    QStringList lst;   // 20261011 ZJH 结果
    for (const QString& s : strValue.split(QLatin1Char(';'))) {
        const QString t = s.trimmed();
        if (!t.isEmpty()) lst << t;
    }
    return lst;
}

// 20261011 ZJH 「节点.字段」里的节点名（没有点号 = 整个值）
QString nodeOfRef(const QString& strValue) {
    const QString t = strValue.trimmed();
    const qsizetype nDot = t.indexOf(QLatin1Char('.'));
    return nDot < 0 ? t : t.left(nDot);
}

}  // namespace

ToolInsertPlan planToolInsert(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strType, const QString& strSelected) {
    ToolInsertPlan plan;                                          // 20261011 ZJH 结果
    plan.bTakesImage = nodeTakesImageInput(registry, strType);    // 20261011 ZJH 新工具吃不吃图
    if (flow.nodes.isEmpty()) return plan;                        // 20261011 ZJH 空流程：孤立节点
    if (flow.node(strSelected)) {
        // 20261029 ZJH 审核 A8-3：选中的在群组里 → 接在整个群组之后（拓扑序最后一个成员，与工具流程右键 / 拖放 anchorOf 同一个函数）。
        // 原来直接接在选中的成员下面：点群组框时画布选的是「最后一个有图的成员」，10-29 起插入会接管锚点的后继，新工具就夹进两个成员之间、群组收不起来
        plan.strAnchor = vision::insertAnchorFor(flow, strSelected);   // 20261011 ZJH 接在选中的工具下面
    } else {
        const QStringList lst = orderOf(flow);                    // 20261011 ZJH 没选中：接在最后一个
        plan.strAnchor = lst.isEmpty() ? QString() : lst.last();
    }
    // 20261011 ZJH 吃图：从锚点往上游找最近的出图节点（锚点自己出图就是它）
    if (plan.bTakesImage && !plan.strAnchor.isEmpty()) plan.strImageKey = imageKeyForUpstream(flow, registry, plan.strAnchor);
    return plan;   // 20261011 ZJH 返回
}

QVector<ParamConnector> paramConnectors(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode) {
    QVector<ParamConnector> vec;                         // 20261011 ZJH 结果
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261011 ZJH 这个工具
    if (!pNode) return vec;                              // 20261011 ZJH 不在流程里
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);
    abi::ParamSet filled = pNode->params;                // 20261011 ZJH 按规格补缺省（有效值口径，同体检）
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);
    }
    // 20261011 ZJH 体检说「没连上 / 连的东西不在」的键：页签标黄
    QSet<QString> setUnset;
    for (const vision::RefIssue& issue : vision::checkNodeRefs(flow, registry, strNode)) {
        if (issue.strNode != strNode) continue;
        if (issue.code == vision::RefIssueCode::RequiredEmpty || issue.code == vision::RefIssueCode::NodeMissing
            || issue.code == vision::RefIssueCode::DefaultPlaceholder || issue.code == vision::RefIssueCode::FieldMissing) {
            setUnset.insert(issue.strKey);
        }
    }
    for (const vision::NodeRefSlot& slot : vision::refSlotsFor(pNode->strType)) {
        if (!connectableFormat(slot.format)) continue;   // 20261011 ZJH 整表类不进页签
        const abi::ParamSpec* pSpec = nullptr;           // 20261011 ZJH 这个算子有没有这个键
        for (const abi::ParamSpec& s : vecSpecs) {
            if (s.strKey == slot.strKey) { pSpec = &s; break; }
        }
        if (!pSpec) continue;                                              // 20261011 ZJH 不吃图的算子没有 imageFrom
        if (!vision::refSlotActive(*pSpec, vecSpecs, filled)) continue;    // 20261011 ZJH 这个模式下面板藏着、运行期也不读
        ParamConnector c;
        c.strKey = slot.strKey;
        c.strLabel = pSpec->strLabel;
        c.format = slot.format;
        c.need = vision::refNeedOf(pNode->strType, slot.strKey, pNode->params, &registry);
        c.bImage = c.need == vision::RefNeed::Image;
        c.strValue = vision::effectiveRefValue(pNode->strType, filled, slot.strKey, &registry);
        c.bUnset = setUnset.contains(slot.strKey);
        vec.push_back(c);
    }
    return vec;   // 20261011 ZJH 按槽的登记顺序
}

QVector<FieldCand> paramSources(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const QString& strKey) {
    const vision::FlowNode* pNode = flow.node(strNode);   // 20261011 ZJH 这个工具
    if (!pNode) return {};
    const vision::RefNeed need = vision::refNeedOf(pNode->strType, strKey, pNode->params, &registry);   // 20261011 ZJH 这个参数要什么
    const QSet<QString> setDown = reachOf(flow, strNode, true);   // 20261011 ZJH 下游（连上会成环）
    QStringList lstSrc;                                           // 20261011 ZJH 候选工具（拓扑序）
    for (const QString& n : orderOf(flow)) {
        if (n != strNode && !setDown.contains(n)) lstSrc << n;
    }
    QVector<FieldCand> vec;   // 20261011 ZJH 结果
    if (need == vision::RefNeed::Node) {
        // 20261011 ZJH 整节点引用：只列工具（读哪些字段写死在算子里）
        for (const QString& n : lstSrc) {
            FieldCand c;
            c.strNode = n;
            c.strDisplay = n;
            vec.push_back(c);
        }
        return vec;
    }
    if (need == vision::RefNeed::Ok) {
        // 20261011 ZJH 点名列表：只列出「通过」的工具，字段写 ok（写进参数的是工具名）
        for (const QString& n : lstSrc) {
            const vision::FlowNode* p = flow.node(n);
            if (!p) continue;
            for (const abi::FieldDesc& fd : registry.outputFields(p->strType)) {
                if (fd.strName != QLatin1String(abi::kFieldOk)) continue;
                FieldCand c;
                c.strNode = n;
                c.strField = fd.strName;
                c.strDisplay = fd.strDisplay;
                c.nType = fd.nType;
                c.bNumeric = true;
                vec.push_back(c);
            }
        }
        return vec;
    }
    return fieldCandidatesFrom(flow, registry, strNode, need, lstSrc);   // 20261011 ZJH 其余：与「选…」同一判据，只是候选工具多了不在下游的并行支路
}

QVector<ResultTarget> resultTargets(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const QString& strField) {
    QVector<ResultTarget> vec;                           // 20261011 ZJH 结果
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261011 ZJH 结果的主人
    if (!pNode) return vec;
    abi::FieldDesc fd;                                   // 20261011 ZJH 这个结果的声明
    bool bFound = false;
    for (const abi::FieldDesc& f : registry.outputFields(pNode->strType)) {
        if (f.strName == strField) { fd = f; bFound = true; break; }
    }
    if (!bFound) return vec;                             // 20261011 ZJH 没有这个字段
    const QSet<QString> setUp = reachOf(flow, strNode, false);   // 20261011 ZJH 上游（连上会成环）
    for (const QString& n : orderOf(flow)) {
        if (n == strNode || setUp.contains(n)) continue;
        for (const ParamConnector& c : paramConnectors(flow, registry, n)) {
            if (c.format == vision::NodeRefFormat::BareName) continue;   // 20261011 ZJH 整节点引用不吃某个字段
            const bool bFits = c.need == vision::RefNeed::Ok ? strField == QLatin1String(abi::kFieldOk) : vision::fieldFits(fd, c.need);
            if (!bFits) continue;
            vec.push_back(ResultTarget{n, c.strKey, c.strLabel, c.format});
        }
    }
    return vec;   // 20261011 ZJH 按拓扑序、槽的登记顺序
}

QStringList triggerSources(const vision::Flow& flow, const QString& strNode) {
    if (!flow.node(strNode)) return {};                           // 20261011 ZJH 不在流程里
    const QSet<QString> setDown = reachOf(flow, strNode, true);   // 20261011 ZJH 下游（连上会成环）
    const QStringList lstPred = flow.predecessors(strNode);       // 20261011 ZJH 已直接连着的
    QStringList lst;                                              // 20261011 ZJH 结果（拓扑序）
    for (const QString& n : orderOf(flow)) {
        if (n == strNode || setDown.contains(n) || lstPred.contains(n)) continue;
        const vision::FlowNode* p = flow.node(n);
        if (p && p->strType == QLatin1String("Condition")) continue;   // i18n: skip（类型名）20261011 ZJH Q2b 评审 I4：从条件连出去是门，不是触发
        lst << n;
    }
    return lst;
}

QStringList gateTargets(const vision::Flow& flow, const QString& strGate, bool bElse) {
    const vision::FlowNode* pGate = flow.node(strGate);                                  // 20261011 ZJH 条件节点
    if (!pGate || pGate->strType != QLatin1String("Condition")) return {};               // i18n: skip（类型名）不是条件：没有两支
    const QSet<QString> setUp = flow.ancestorsOf(strGate);                               // 20261011 ZJH 上游：连上会成环
    QStringList lst;                                                                      // 20261011 ZJH 结果（拓扑序）
    for (const QString& n : orderOf(flow)) {
        if (n == strGate || setUp.contains(n)) continue;
        bool bSameBranch = false;   // 20261011 ZJH 已经在这一支上直连
        for (const vision::FlowEdge& e : flow.edges) {
            if (e.strFrom == strGate && e.strTo == n && e.isElse() == bElse) { bSameBranch = true; break; }
        }
        if (!bSameBranch) lst << n;
    }
    return lst;   // 20261011 ZJH 返回候选
}

QString refValueAfterConnect(vision::NodeRefFormat format, const QString& strOld, const QString& strSrc, const QString& strField) {
    switch (format) {
    case vision::NodeRefFormat::BareName:
        return strSrc;                                                     // 20261011 ZJH 整节点：写源
    case vision::NodeRefFormat::NameList: {
        QStringList lst = nameItems(strOld);                               // 20261011 ZJH 点名列表：追加，已有不重复
        if (!lst.contains(strSrc)) lst << strSrc;
        return lst.join(QLatin1Char(';'));
    }
    default:
        return strSrc + QLatin1Char('.') + strField;                      // 20261011 ZJH 单字段 / 输入图：写「源.字段」
    }
}

QString refValueAfterDisconnect(vision::NodeRefFormat format, const QString& strOld, const QString& strSrc) {
    if (format == vision::NodeRefFormat::NameList) {
        QStringList lst = nameItems(strOld);   // 20261011 ZJH 点名列表：只去掉这一项
        lst.removeAll(strSrc);
        return lst.join(QLatin1Char(';'));
    }
    return nodeOfRef(strOld) == strSrc ? QString() : strOld;   // 20261011 ZJH 读这个源的清空；不读它的原样
}

bool edgeDropsAfterDisconnect(const vision::Flow& flowBefore, const vision::Flow& flowAfter, const vision::ToolRegistry* pRegistry,
                              const QString& strSrc, const QString& strNode) {
    bool bHas = false;   // 20261011 ZJH 断开后这条边还在不在
    for (const vision::FlowEdge& e : flowAfter.edges) {
        if (e.strFrom == strSrc && e.strTo == strNode) { bHas = true; break; }
    }
    if (!bHas) return false;   // 20261011 ZJH 本来就没有：不删
    // 20261011 ZJH 断开前是数据、断开后成了触发：这条边只是为这次断开的引用连的，一起删
    return toolEdgeKind(flowBefore, pRegistry, strSrc, strNode) == ToolEdgeKind::Data
        && toolEdgeKind(flowAfter, pRegistry, strSrc, strNode) == ToolEdgeKind::Trigger;
}

QVector<FieldCand> groupParamSources(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstMembers,
                                     const QString& strMember, const QString& strKey) {
    const QSet<QString> setMembers(lstMembers.cbegin(), lstMembers.cend());
    QSet<QString> setDown;   // 20261011 ZJH 群组的下游：接了它就夹在成员中间（群组收不起来）
    for (const QString& m : lstMembers) setDown.unite(reachOf(flow, m, true));
    QVector<FieldCand> vec;   // 20261011 ZJH 结果（顺序同 paramSources）
    for (const FieldCand& c : paramSources(flow, registry, strMember, strKey)) {
        if (setMembers.contains(c.strNode) || setDown.contains(c.strNode)) continue;   // 20261011 ZJH 组内的、群组下游的不列
        vec.push_back(c);
    }
    return vec;
}

QVector<ResultTarget> groupResultTargets(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstMembers,
                                         const QString& strMember, const QString& strField) {
    const QSet<QString> setMembers(lstMembers.cbegin(), lstMembers.cend());
    QSet<QString> setUp;   // 20261011 ZJH 群组的上游：让它读成员的结果就夹在成员中间
    for (const QString& m : lstMembers) setUp.unite(reachOf(flow, m, false));
    QVector<ResultTarget> vec;   // 20261011 ZJH 结果（顺序同 resultTargets）
    for (const ResultTarget& t : resultTargets(flow, registry, strMember, strField)) {
        if (setMembers.contains(t.strNode) || setUp.contains(t.strNode)) continue;   // 20261011 ZJH 组内的、群组上游的不列
        vec.push_back(t);
    }
    return vec;
}

}  // namespace quartz::ui
