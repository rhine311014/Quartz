#include "Flow.h"
#include "ToolRegistry.h"
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <map>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {
// 20261031 ZJH 流程 JSON 里用到的键名
const QString kNodes  = QStringLiteral("nodes");  // 20261031 ZJH 节点数组
const QString kEdges  = QStringLiteral("edges");  // 20261031 ZJH 连线数组
const QString kName   = QStringLiteral("name");   // 20261031 ZJH 节点名
const QString kType   = QStringLiteral("type");   // 20261031 ZJH 算子类型名
const QString kParams = QStringLiteral("params");  // 20261031 ZJH 节点参数
// 20260918 ZJH 节点启用标志：**只在停用时**写这个键（见 toJson），老方案里没有它，读回来 bEnabled 保持缺省真
const QString kEnabled = QStringLiteral("enabled");
const QString kPos    = QStringLiteral("pos");     // 20261031 ZJH 画布坐标
const QString kFrom   = QStringLiteral("from");    // 20261031 ZJH 连线起点
const QString kTo     = QStringLiteral("to");      // 20261031 ZJH 连线终点
// 20261011 ZJH Q2d：边上的分支标记（只在非空时写）
const QString kBranch = QStringLiteral("branch");
// 20261011 ZJH Q2d：条件节点的算子类型名（默认支只能从它连出）
const QLatin1String kConditionTypeName("Condition");
}

// 20261031 ZJH 拼出门的出口点名：门名加 0x1f 加 pass 或 else
QString gateExitPoint(const QString& strGate, bool bElse) {
    return strGate + QChar(0x1f) + (bElse ? QStringLiteral("else") : QStringLiteral("pass"));   // 20261011 ZJH 门名 + 分隔 + 哪一支
}

// 20261031 ZJH 拆开出口点：是出口点就写出门名与哪一支并返回真，真节点名返回假
bool parseGateExitPoint(const QString& strPoint, QString* pGate, bool* pbElse) {
    const qsizetype nSep = strPoint.indexOf(QChar(0x1f));   // 20261011 ZJH 出口点带分隔符；真节点名没有
    if (nSep < 0) return false;  // 20261031 ZJH 没有分隔符：是真节点名，不是出口点
    if (pGate) *pGate = strPoint.left(nSep);                // 20261031 ZJH 分隔符前面是门名
    if (pbElse) *pbElse = strPoint.mid(nSep + 1) == QLatin1String("else");  // 20261031 ZJH 分隔符后面是 else 就是默认支
    return true;                 // 20261031 ZJH 拆开成功
}

// 20261031 ZJH 这个参数键是否被锁定不让改
bool FlowNode::paramLocked(const QString& strKey) const {
    const QJsonArray arr = extra.value(QLatin1String(kLockedParamsKey)).toArray();   // 20261010 ZJH 锁定清单（没有 = 空数组）
    for (const QJsonValue& v : arr) {  // 20261031 ZJH 逐项看锁定清单
        const QString strLocked = v.toString();                                      // 20261010 ZJH 一项
        if (strLocked == QLatin1String("*") || strLocked == strKey) return true;      // 20261010 ZJH 整个节点锁 / 这个键锁
    }
    return false;   // 20261010 ZJH 没锁
}

// 20261031 ZJH 从方案文件里的流程 JSON 读回节点与连线，结构错时返回假并给出原因
bool Flow::fromJson(const QJsonObject& o, QString* pErr) {
    nodes.clear();  // 20261031 ZJH 先清空，避免叠加上一次的内容
    edges.clear();  // 20261031 ZJH 清空连线
    extra = QJsonObject();  // 20261031 ZJH 清空保留的未知键
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {  // 20261031 ZJH 收集流程级未知键
        if (it.key() != kNodes && it.key() != kEdges) extra.insert(it.key(), it.value());   // 20260903 ZJH 未知键原样保留
    }
    const QJsonArray arrNodes = o.value(kNodes).toArray();      // 20261031 ZJH 节点数组
    for (int i = 0; i < arrNodes.size(); ++i) {                 // 20261031 ZJH 逐个读节点
        const QJsonObject on = arrNodes.at(i).toObject();       // 20261031 ZJH 第 i 个节点的 JSON
        FlowNode node;  // 20261031 ZJH 要填的节点
        node.strName = on.value(kName).toString();              // 20261031 ZJH 节点名
        node.strType = on.value(kType).toString();              // 20261031 ZJH 算子类型名
        if (node.strName.isEmpty() || node.strType.isEmpty()) {  // 20261031 ZJH 名字或类型缺了：结构错
            if (pErr) *pErr = QCoreApplication::translate("Flow", "nodes[%1]: name 与 type 必填").arg(i);  // 20261031 ZJH 报出是第几个节点
            return false;  // 20261031 ZJH 结构错，整份拒收
        }
        node.params = abi::ParamSet::fromJson(on.value(kParams).toObject());  // 20261031 ZJH 参数原样读进参数值集
        const QJsonObject pos = on.value(kPos).toObject();                    // 20261031 ZJH 画布坐标对象
        node.dPosX = pos.value(QStringLiteral("x")).toDouble(0.0);            // 20261031 ZJH 横坐标，缺省 0
        node.dPosY = pos.value(QStringLiteral("y")).toDouble(0.0);            // 20261031 ZJH 纵坐标，缺省 0
        // 20260918 ZJH 缺键（老方案）= 启用；写着 false 才是停用。toBool(true) 的显式缺省不能省——
        // 隐式缺省是 false，那会让所有老方案的节点一读进来全部变成停用，整条流程当场停摆
        node.bEnabled = on.value(kEnabled).toBool(true);
        for (auto it = on.constBegin(); it != on.constEnd(); ++it) {  // 20261031 ZJH 节点里认不得的键原样留进 extra
            if (it.key() != kName && it.key() != kType && it.key() != kParams && it.key() != kPos && it.key() != kEnabled) node.extra.insert(it.key(), it.value());  // 20261031 ZJH 已知键之外的都保留
        }
        nodes.push_back(node);  // 20261031 ZJH 读好的节点加进流程
    }
    const QJsonArray arrEdges = o.value(kEdges).toArray();  // 20261031 ZJH 连线数组
    for (int i = 0; i < arrEdges.size(); ++i) {             // 20261031 ZJH 逐条读连线
        const QJsonObject oe = arrEdges.at(i).toObject();   // 20261031 ZJH 第 i 条连线的 JSON
        FlowEdge edge{oe.value(kFrom).toString(), oe.value(kTo).toString(), oe.value(kBranch).toString()};   // 20261011 ZJH Q2d：带上分支标记（老文件没有 = 普通边）
        if (edge.strFrom.isEmpty() || edge.strTo.isEmpty()) {  // 20261031 ZJH 起点或终点缺了：结构错
            if (pErr) *pErr = QCoreApplication::translate("Flow", "edges[%1]: from 与 to 必填").arg(i);         // 20261031 ZJH 报出是第几条连线
            return false;  // 20261031 ZJH 结构错，整份拒收
        }
        edges.push_back(edge);  // 20261031 ZJH 读好的连线加进流程
    }
    return true;                // 20261031 ZJH 全部读完
}

// 20261031 ZJH 把流程写成方案文件里的 JSON，未知键原样写回
QJsonObject Flow::toJson() const {
    QJsonObject o = extra;   // 20260903 ZJH 先放未知键，再用已知键覆盖：已知键永远以内存里的为准
    QJsonArray arrNodes;     // 20261031 ZJH 节点数组
    for (const FlowNode& node : nodes) {  // 20261031 ZJH 逐个写节点
        QJsonObject on = node.extra;      // 20261031 ZJH 先放节点的未知键
        on.insert(kName, node.strName);   // 20261031 ZJH 节点名
        on.insert(kType, node.strType);   // 20261031 ZJH 算子类型名
        on.insert(kParams, node.params.toJson());  // 20261031 ZJH 参数
        QJsonObject pos;                  // 20261031 ZJH 画布坐标对象
        pos.insert(QStringLiteral("x"), node.dPosX);  // 20261031 ZJH 横坐标
        pos.insert(QStringLiteral("y"), node.dPosY);  // 20261031 ZJH 纵坐标
        on.insert(kPos, pos);             // 20261031 ZJH 写入坐标
        // 20260918 ZJH 只有停用才写这个键：启用是缺省态，写进去只会让每份老方案文件在第一次保存时
        // 多出一堆 "enabled": true 的噪声（方案文件是要进版本库、要人肉 diff 的）
        if (!node.bEnabled) on.insert(kEnabled, false);
        else on.remove(kEnabled);   // 从停用改回启用：把上一次写进去的那个 false 清掉（extra 里没有它，这里是唯一出口）
        arrNodes.push_back(on);     // 20261031 ZJH 写好的节点加进数组
    }
    QJsonArray arrEdges;            // 20261031 ZJH 连线数组
    for (const FlowEdge& edge : edges) {  // 20261031 ZJH 逐条写连线
        QJsonObject oe;                   // 20261031 ZJH 一条连线的 JSON
        oe.insert(kFrom, edge.strFrom);   // 20261031 ZJH 起点
        oe.insert(kTo, edge.strTo);       // 20261031 ZJH 终点
        if (!edge.strBranch.isEmpty()) oe.insert(kBranch, edge.strBranch);   // 20261011 ZJH Q2d：只在非空时写——老方案逐字节不变
        arrEdges.push_back(oe);           // 20261031 ZJH 写好的连线加进数组
    }
    o.insert(kNodes, arrNodes);           // 20261031 ZJH 写入节点数组
    o.insert(kEdges, arrEdges);           // 20261031 ZJH 写入连线数组
    return o;  // 20261031 ZJH 返回整份流程 JSON
}

// 20261031 ZJH 按名字找节点（只读），找不到返回空指针
const FlowNode* Flow::node(const QString& strName) const {
    for (const FlowNode& n : nodes) if (n.strName == strName) return &n;  // 20261031 ZJH 线性查找，返回节点地址
    return nullptr;  // 20261031 ZJH 找不到
}

// 20261031 ZJH 按名字找节点（可改），找不到返回空指针
FlowNode* Flow::node(const QString& strName) {
    for (FlowNode& n : nodes) if (n.strName == strName) return &n;  // 20261031 ZJH 线性查找，返回节点地址
    return nullptr;  // 20261031 ZJH 找不到
}

// 20261031 ZJH 列出某节点的直接上游，按连线出现的顺序
QStringList Flow::predecessors(const QString& strName) const {
    QStringList lst;  // 20261031 ZJH 收集结果
    for (const FlowEdge& e : edges) if (e.strTo == strName) lst << e.strFrom;  // 20261031 ZJH 终点是它的连线，起点就是上游
    return lst;       // 20261031 ZJH 返回直接上游列表
}

// 20261031 ZJH 沿连线往回走，收集某节点的全部上游（不含自己）
QSet<QString> Flow::ancestorsOf(const QString& strName) const {
    QSet<QString> setSeen;          // 已收进来的上游
    QStringList lstTodo{strName};   // 待往回走的节点
    while (!lstTodo.isEmpty()) {    // 20261031 ZJH 还有没往回走的节点就继续
        const QString strCur = lstTodo.takeLast();  // 20261031 ZJH 取出一个待走的节点
        for (const FlowEdge& e : edges) {           // 20261031 ZJH 找所有终点是它的连线
            if (e.strTo != strCur || setSeen.contains(e.strFrom) || e.strFrom == strName) continue;   // 成环时不把自己收进来
            setSeen.insert(e.strFrom);              // 20261031 ZJH 起点收为上游
            lstTodo << e.strFrom;                   // 20261031 ZJH 起点也要继续往回走
        }
    }
    return setSeen;  // 20261031 ZJH 返回全部上游
}

// 20261031 ZJH 校验流程：名字非空且唯一、类型已登记、连线端点存在、分支标记合法、无环
bool Flow::validate(const Flow& flow, const ToolRegistry* pRegistry, QString* pErr) {
    QSet<QString> setNames;  // 20261031 ZJH 已见过的节点名
    for (const FlowNode& n : flow.nodes) {  // 20261031 ZJH 逐个看节点
        if (n.strName.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Flow", "节点名不能为空"); return false; }  // 20261031 ZJH 名字为空：拒
        if (setNames.contains(n.strName)) { if (pErr) *pErr = QCoreApplication::translate("Flow", "节点名重复：%1").arg(n.strName); return false; }  // 20261031 ZJH 名字重复：拒
        setNames.insert(n.strName);         // 20261031 ZJH 记下这个名字
        if (pRegistry && !pRegistry->has(n.strType)) {  // 20261031 ZJH 给了注册表时，类型必须已登记
            if (pErr) *pErr = QCoreApplication::translate("Flow", "节点 %1 的类型 %2 未登记（插件未加载？）").arg(n.strName, n.strType);                       // 20261031 ZJH 报出节点名与没登记的类型
            return false;                   // 20261031 ZJH 类型未登记，拒
        }
    }
    for (const FlowEdge& e : flow.edges) {  // 20261031 ZJH 逐条看连线
        if (!setNames.contains(e.strFrom) || !setNames.contains(e.strTo)) {  // 20261031 ZJH 起点或终点不是已有节点
            if (pErr) *pErr = QCoreApplication::translate("Flow", "连线 %1 -> %2 引用了不存在的节点").arg(e.strFrom, e.strTo);  // 20261031 ZJH 报出这条连线
            return false;                   // 20261031 ZJH 悬空连线，拒
        }
        if (e.strFrom == e.strTo) { if (pErr) *pErr = QCoreApplication::translate("Flow", "节点 %1 自环").arg(e.strFrom); return false; }  // 20261031 ZJH 起点等于终点：自环，拒
        // 20261011 ZJH Q2d：分支标记只认空（普通边）与默认支——手改坏的文件在这里拒，不让认不出的标记被当成普通边跑
        if (!e.strBranch.isEmpty() && !e.isElse()) {
            if (pErr) *pErr = QCoreApplication::translate("Flow", "连线 %1 -> %2 的分支「%3」认不出").arg(e.strFrom, e.strTo, e.strBranch);      // 20261031 ZJH 报出认不出的分支标记
            return false;  // 20261031 ZJH 拒
        }
        // 20261011 ZJH Q2d：默认支只能从条件节点连出——别的节点没有「成立 / 不成立」可言
        if (e.isElse()) {
            const FlowNode* pFrom = flow.node(e.strFrom);   // 起点节点（上面已核过存在）
            if (!pFrom || pFrom->strType != kConditionTypeName) {  // 20261031 ZJH 起点不是条件节点
                if (pErr) *pErr = QCoreApplication::translate("Flow", "默认支只能从条件节点连出：%1 -> %2").arg(e.strFrom, e.strTo);  // 20261031 ZJH 报出这条默认支
                return false;  // 20261031 ZJH 拒
            }
        }
    }
    // 20261011 ZJH Q2d：同一对节点既是条件支又是默认支 = 两支都走，条件就白设了（编辑器不会这样连；手改的文件拒）
    QSet<QString> setElsePairs;   // 默认支的「起点 \x1f 终点」
    for (const FlowEdge& e : flow.edges) {  // 20261031 ZJH 先收集全部默认支的端点对
        if (e.isElse()) setElsePairs.insert(e.strFrom + QChar(0x1f) + e.strTo);  // 20261031 ZJH 默认支：记下起点与终点
    }
    for (const FlowEdge& e : flow.edges) {  // 20261031 ZJH 再看普通边是否与某条默认支端点相同
        if (e.isElse() || !setElsePairs.contains(e.strFrom + QChar(0x1f) + e.strTo)) continue;  // 20261031 ZJH 是默认支，或与任何默认支端点不同：放过
        if (pErr) *pErr = QCoreApplication::translate("Flow", "「%1」→「%2」既是条件支又是默认支（两支都走，条件就白设了）").arg(e.strFrom, e.strTo);  // 20261031 ZJH 报出这对节点
        return false;                       // 20261031 ZJH 拒
    }
    QString strTopoErr;                     // 20261031 ZJH 拓扑排序的错误原因
    if (topoOrder(flow, &strTopoErr).size() != flow.nodes.size()) {   // 20260903 ZJH 空流程拓扑序也是空，size 相等即无环
        if (pErr) *pErr = strTopoErr;       // 20261031 ZJH 成环：带回环上节点
        return false;                       // 20261031 ZJH 拒
    }
    return true;  // 20261031 ZJH 全部检查通过
}

// 20261031 ZJH Kahn 拓扑排序：就绪节点按名字字典序先出，成环时返回空并在 pErr 列出没排出的节点
QStringList Flow::topoOrder(const Flow& flow, QString* pErr) {
    // 20260903 ZJH std::map 按名字有序：同一层里字典序小的先出，顺序与节点在 JSON 里的书写顺序无关，稳定可复现
    std::map<QString, int> mapIndegree;
    std::map<QString, QStringList> mapSucc;  // 20261031 ZJH 每个节点的直接下游
    for (const FlowNode& n : flow.nodes) { mapIndegree[n.strName] = 0; mapSucc[n.strName] = QStringList(); }  // 20261031 ZJH 初始化：每个节点入度 0、下游为空
    for (const FlowEdge& e : flow.edges) {   // 20261031 ZJH 逐条连线累计入度与下游
        if (!mapIndegree.count(e.strFrom) || !mapIndegree.count(e.strTo)) continue;   // 悬空边由 validate 报，这里跳过
        ++mapIndegree[e.strTo];              // 20261031 ZJH 终点入度加一
        mapSucc[e.strFrom] << e.strTo;       // 20261031 ZJH 记下起点的下游
    }
    std::map<QString, int> mapReady;   // 用作有序集合
    for (const auto& [strName, nDeg] : mapIndegree) if (nDeg == 0) mapReady[strName] = 0;  // 20261031 ZJH 入度为 0 的节点先就绪
    QStringList lstOrder;              // 20261031 ZJH 排好的顺序
    while (!mapReady.empty()) {        // 20261031 ZJH 还有就绪节点就继续
        const QString strName = mapReady.begin()->first;  // 20261031 ZJH 取字典序最小的就绪节点
        mapReady.erase(mapReady.begin());                 // 20261031 ZJH 从就绪集里摘掉
        lstOrder << strName;           // 20261031 ZJH 排进结果
        for (const QString& strNext : mapSucc[strName]) {  // 20261031 ZJH 它的下游入度各减一
            if (--mapIndegree[strNext] == 0) mapReady[strNext] = 0;  // 20261031 ZJH 入度减到 0 的下游就绪
        }
    }
    if (lstOrder.size() != static_cast<qsizetype>(mapIndegree.size())) {  // 20261031 ZJH 排出的数不够：说明有环，剩下的节点卡在环上或环的下游
        QStringList lstCycle;  // 20261031 ZJH 环上节点名
        for (const auto& [strName, nDeg] : mapIndegree) if (nDeg > 0) lstCycle << strName;  // 20261031 ZJH 入度没减到 0 的都在环上（或在环的下游）
        if (pErr) *pErr = QCoreApplication::translate("Flow", "流程成环，环上节点：%1").arg(lstCycle.join(QStringLiteral(", ")));  // 20261031 ZJH 报出环上节点
        return QStringList();  // 20261031 ZJH 成环：返回空
    }
    return lstOrder;           // 20261031 ZJH 返回拓扑序
}

}
