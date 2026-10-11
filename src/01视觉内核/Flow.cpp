#include "Flow.h"
#include "ToolRegistry.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <map>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {
const QString kNodes  = QStringLiteral("nodes");
const QString kEdges  = QStringLiteral("edges");
const QString kName   = QStringLiteral("name");
const QString kType   = QStringLiteral("type");
const QString kParams = QStringLiteral("params");
// 20260918 ZJH 节点启用标志：**只在停用时**写这个键（见 toJson），老方案里没有它，读回来 bEnabled 保持缺省真
const QString kEnabled = QStringLiteral("enabled");
const QString kPos    = QStringLiteral("pos");
const QString kFrom   = QStringLiteral("from");
const QString kTo     = QStringLiteral("to");
// 20261011 ZJH Q2d：边上的分支标记（只在非空时写）
const QString kBranch = QStringLiteral("branch");
// 20261011 ZJH Q2d：条件节点的算子类型名（默认支只能从它连出）
const QLatin1String kConditionTypeName("Condition");
}

QString gateExitPoint(const QString& strGate, bool bElse) {
    return strGate + QChar(0x1f) + (bElse ? QStringLiteral("else") : QStringLiteral("pass"));   // 20261011 ZJH 门名 + 分隔 + 哪一支
}

bool parseGateExitPoint(const QString& strPoint, QString* pGate, bool* pbElse) {
    const qsizetype nSep = strPoint.indexOf(QChar(0x1f));   // 20261011 ZJH 出口点带分隔符；真节点名没有
    if (nSep < 0) return false;
    if (pGate) *pGate = strPoint.left(nSep);
    if (pbElse) *pbElse = strPoint.mid(nSep + 1) == QLatin1String("else");
    return true;
}

bool FlowNode::paramLocked(const QString& strKey) const {
    const QJsonArray arr = extra.value(QLatin1String(kLockedParamsKey)).toArray();   // 20261010 ZJH 锁定清单（没有 = 空数组）
    for (const QJsonValue& v : arr) {
        const QString strLocked = v.toString();                                      // 20261010 ZJH 一项
        if (strLocked == QLatin1String("*") || strLocked == strKey) return true;      // 20261010 ZJH 整个节点锁 / 这个键锁
    }
    return false;   // 20261010 ZJH 没锁
}

bool Flow::fromJson(const QJsonObject& o, QString* pErr) {
    nodes.clear();
    edges.clear();
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (it.key() != kNodes && it.key() != kEdges) extra.insert(it.key(), it.value());   // 20260903 ZJH 未知键原样保留
    }
    const QJsonArray arrNodes = o.value(kNodes).toArray();
    for (int i = 0; i < arrNodes.size(); ++i) {
        const QJsonObject on = arrNodes.at(i).toObject();
        FlowNode node;
        node.strName = on.value(kName).toString();
        node.strType = on.value(kType).toString();
        if (node.strName.isEmpty() || node.strType.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("Flow", "nodes[%1]: name 与 type 必填").arg(i);
            return false;
        }
        node.params = abi::ParamSet::fromJson(on.value(kParams).toObject());
        const QJsonObject pos = on.value(kPos).toObject();
        node.dPosX = pos.value(QStringLiteral("x")).toDouble(0.0);
        node.dPosY = pos.value(QStringLiteral("y")).toDouble(0.0);
        // 20260918 ZJH 缺键（老方案）= 启用；写着 false 才是停用。toBool(true) 的显式缺省不能省——
        // 隐式缺省是 false，那会让所有老方案的节点一读进来全部变成停用，整条流程当场停摆
        node.bEnabled = on.value(kEnabled).toBool(true);
        for (auto it = on.constBegin(); it != on.constEnd(); ++it) {
            if (it.key() != kName && it.key() != kType && it.key() != kParams && it.key() != kPos && it.key() != kEnabled) node.extra.insert(it.key(), it.value());
        }
        nodes.push_back(node);
    }
    const QJsonArray arrEdges = o.value(kEdges).toArray();
    for (int i = 0; i < arrEdges.size(); ++i) {
        const QJsonObject oe = arrEdges.at(i).toObject();
        FlowEdge edge{oe.value(kFrom).toString(), oe.value(kTo).toString(), oe.value(kBranch).toString()};   // 20261011 ZJH Q2d：带上分支标记（老文件没有 = 普通边）
        if (edge.strFrom.isEmpty() || edge.strTo.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("Flow", "edges[%1]: from 与 to 必填").arg(i);
            return false;
        }
        edges.push_back(edge);
    }
    return true;
}

QJsonObject Flow::toJson() const {
    QJsonObject o = extra;   // 20260903 ZJH 先放未知键，再用已知键覆盖：已知键永远以内存里的为准
    QJsonArray arrNodes;
    for (const FlowNode& node : nodes) {
        QJsonObject on = node.extra;
        on.insert(kName, node.strName);
        on.insert(kType, node.strType);
        on.insert(kParams, node.params.toJson());
        QJsonObject pos;
        pos.insert(QStringLiteral("x"), node.dPosX);
        pos.insert(QStringLiteral("y"), node.dPosY);
        on.insert(kPos, pos);
        // 20260918 ZJH 只有停用才写这个键：启用是缺省态，写进去只会让每份老方案文件在第一次保存时
        // 多出一堆 "enabled": true 的噪声（方案文件是要进版本库、要人肉 diff 的）
        if (!node.bEnabled) on.insert(kEnabled, false);
        else on.remove(kEnabled);   // 从停用改回启用：把上一次写进去的那个 false 清掉（extra 里没有它，这里是唯一出口）
        arrNodes.push_back(on);
    }
    QJsonArray arrEdges;
    for (const FlowEdge& edge : edges) {
        QJsonObject oe;
        oe.insert(kFrom, edge.strFrom);
        oe.insert(kTo, edge.strTo);
        if (!edge.strBranch.isEmpty()) oe.insert(kBranch, edge.strBranch);   // 20261011 ZJH Q2d：只在非空时写——老方案逐字节不变
        arrEdges.push_back(oe);
    }
    o.insert(kNodes, arrNodes);
    o.insert(kEdges, arrEdges);
    return o;
}

const FlowNode* Flow::node(const QString& strName) const {
    for (const FlowNode& n : nodes) if (n.strName == strName) return &n;
    return nullptr;
}

FlowNode* Flow::node(const QString& strName) {
    for (FlowNode& n : nodes) if (n.strName == strName) return &n;
    return nullptr;
}

QStringList Flow::predecessors(const QString& strName) const {
    QStringList lst;
    for (const FlowEdge& e : edges) if (e.strTo == strName) lst << e.strFrom;
    return lst;
}

QSet<QString> Flow::ancestorsOf(const QString& strName) const {
    QSet<QString> setSeen;          // 已收进来的上游
    QStringList lstTodo{strName};   // 待往回走的节点
    while (!lstTodo.isEmpty()) {
        const QString strCur = lstTodo.takeLast();
        for (const FlowEdge& e : edges) {
            if (e.strTo != strCur || setSeen.contains(e.strFrom) || e.strFrom == strName) continue;   // 成环时不把自己收进来
            setSeen.insert(e.strFrom);
            lstTodo << e.strFrom;
        }
    }
    return setSeen;
}

bool Flow::validate(const Flow& flow, const ToolRegistry* pRegistry, QString* pErr) {
    QSet<QString> setNames;
    for (const FlowNode& n : flow.nodes) {
        if (n.strName.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Flow", "节点名不能为空"); return false; }
        if (setNames.contains(n.strName)) { if (pErr) *pErr = QCoreApplication::translate("Flow", "节点名重复：%1").arg(n.strName); return false; }
        setNames.insert(n.strName);
        if (pRegistry && !pRegistry->has(n.strType)) {
            if (pErr) *pErr = QCoreApplication::translate("Flow", "节点 %1 的类型 %2 未登记（插件未加载？）").arg(n.strName, n.strType);
            return false;
        }
    }
    for (const FlowEdge& e : flow.edges) {
        if (!setNames.contains(e.strFrom) || !setNames.contains(e.strTo)) {
            if (pErr) *pErr = QCoreApplication::translate("Flow", "连线 %1 -> %2 引用了不存在的节点").arg(e.strFrom, e.strTo);
            return false;
        }
        if (e.strFrom == e.strTo) { if (pErr) *pErr = QCoreApplication::translate("Flow", "节点 %1 自环").arg(e.strFrom); return false; }
        // 20261011 ZJH Q2d：分支标记只认空（普通边）与默认支——手改坏的文件在这里拒，不让认不出的标记被当成普通边跑
        if (!e.strBranch.isEmpty() && !e.isElse()) {
            if (pErr) *pErr = QCoreApplication::translate("Flow", "连线 %1 -> %2 的分支「%3」认不出").arg(e.strFrom, e.strTo, e.strBranch);
            return false;
        }
        // 20261011 ZJH Q2d：默认支只能从条件节点连出——别的节点没有「成立 / 不成立」可言
        if (e.isElse()) {
            const FlowNode* pFrom = flow.node(e.strFrom);   // 起点节点（上面已核过存在）
            if (!pFrom || pFrom->strType != kConditionTypeName) {
                if (pErr) *pErr = QCoreApplication::translate("Flow", "默认支只能从条件节点连出：%1 -> %2").arg(e.strFrom, e.strTo);
                return false;
            }
        }
    }
    // 20261011 ZJH Q2d：同一对节点既是条件支又是默认支 = 两支都走，条件就白设了（编辑器不会这样连；手改的文件拒）
    QSet<QString> setElsePairs;   // 默认支的「起点 \x1f 终点」
    for (const FlowEdge& e : flow.edges) {
        if (e.isElse()) setElsePairs.insert(e.strFrom + QChar(0x1f) + e.strTo);
    }
    for (const FlowEdge& e : flow.edges) {
        if (e.isElse() || !setElsePairs.contains(e.strFrom + QChar(0x1f) + e.strTo)) continue;
        if (pErr) *pErr = QCoreApplication::translate("Flow", "「%1」→「%2」既是条件支又是默认支（两支都走，条件就白设了）").arg(e.strFrom, e.strTo);
        return false;
    }
    QString strTopoErr;
    if (topoOrder(flow, &strTopoErr).size() != flow.nodes.size()) {   // 20260903 ZJH 空流程拓扑序也是空，size 相等即无环
        if (pErr) *pErr = strTopoErr;
        return false;
    }
    return true;
}

QStringList Flow::topoOrder(const Flow& flow, QString* pErr) {
    // 20260903 ZJH std::map 按名字有序：同一层里字典序小的先出，顺序与节点在 JSON 里的书写顺序无关，稳定可复现
    std::map<QString, int> mapIndegree;
    std::map<QString, QStringList> mapSucc;
    for (const FlowNode& n : flow.nodes) { mapIndegree[n.strName] = 0; mapSucc[n.strName] = QStringList(); }
    for (const FlowEdge& e : flow.edges) {
        if (!mapIndegree.count(e.strFrom) || !mapIndegree.count(e.strTo)) continue;   // 悬空边由 validate 报，这里跳过
        ++mapIndegree[e.strTo];
        mapSucc[e.strFrom] << e.strTo;
    }
    std::map<QString, int> mapReady;   // 用作有序集合
    for (const auto& [strName, nDeg] : mapIndegree) if (nDeg == 0) mapReady[strName] = 0;
    QStringList lstOrder;
    while (!mapReady.empty()) {
        const QString strName = mapReady.begin()->first;
        mapReady.erase(mapReady.begin());
        lstOrder << strName;
        for (const QString& strNext : mapSucc[strName]) {
            if (--mapIndegree[strNext] == 0) mapReady[strNext] = 0;
        }
    }
    if (lstOrder.size() != static_cast<qsizetype>(mapIndegree.size())) {
        QStringList lstCycle;
        for (const auto& [strName, nDeg] : mapIndegree) if (nDeg > 0) lstCycle << strName;
        if (pErr) *pErr = QCoreApplication::translate("Flow", "流程成环，环上节点：%1").arg(lstCycle.join(QStringLiteral(", ")));
        return QStringList();
    }
    return lstOrder;
}

}
