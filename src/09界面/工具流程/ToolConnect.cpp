// 20261011 ZJH Q2b-T2 工具工作区的连接逻辑（见头文件）
#include "ToolConnect.h"
#include "CheckItem.h"          // abi::kFieldOk：点名列表只列出「通过」的工具
#include "FixtureRef.h"         // 20261101 ZJH F2：位置修正的类型名
#include "FlowGroups.h"         // 20261029 ZJH 审核 A8-3：insertAnchorFor（选中的在群组里 → 插到群组之后）
#include "ImageBinding.h"       // nodeTakesImageInput / imageKeyForUpstream：插入时自动连图
#include "ToolFlowGeometry.h"   // toolEdgeKind：断开后边的去留

#include <QHash>
#include <QMetaType>   // 20261101 ZJH F2：输出字段的类型（标量数值才算）
#include <QQueue>
#include <QSet>

namespace quartz::ui {

namespace {

// 20261011 ZJH 拓扑序；成环 / 重名时退回存放顺序（候选列表照样能出，只是不按执行先后）
QStringList orderOf(const vision::Flow& flow) {
    QString strErr;   // 20261011 ZJH 成环说明（不用）
    QStringList lst = vision::Flow::topoOrder(flow, &strErr);  // 20261031 ZJH 按执行先后排，成环时拿到的不全
    if (lst.size() == flow.nodes.size()) return lst;           // 20261031 ZJH 个数对得上：拓扑序完整，直接用
    lst.clear();  // 20261031 ZJH 不完整：丢掉，改按存放顺序
    for (const vision::FlowNode& n : flow.nodes) lst << n.strName;  // 20261031 ZJH 按流程里存放的顺序逐个收
    return lst;   // 20261011 ZJH 存放顺序
}

// 20261011 ZJH 沿边往一个方向走能到的全部节点（不含自己）：bDown 真 = 下游，假 = 上游
QSet<QString> reachOf(const vision::Flow& flow, const QString& strNode, bool bDown) {
    QHash<QString, QStringList> mapAdj;   // 20261011 ZJH 邻接表
    for (const vision::FlowEdge& e : flow.edges) {  // 20261031 ZJH 逐条边建邻接表
        if (bDown) mapAdj[e.strFrom] << e.strTo;    // 20261031 ZJH 往下游走：源指向目标
        else mapAdj[e.strTo] << e.strFrom;          // 20261031 ZJH 往上游走：目标指向源
    }
    QSet<QString> setSeen;   // 20261011 ZJH 已到
    QQueue<QString> queue;   // 20261031 ZJH 广度优先的待走队列
    queue.enqueue(strNode);  // 20261031 ZJH 从自己出发
    // 20261031 ZJH 广度优先：队列空了就走完了
    while (!queue.isEmpty()) {
        const QString strCur = queue.dequeue();  // 20261031 ZJH 取出下一个要展开的节点
        for (const QString& strNext : mapAdj.value(strCur)) {                // 20261031 ZJH 它的每个邻居
            if (strNext == strNode || setSeen.contains(strNext)) continue;   // 20261011 ZJH 自己不算；环上不绕圈
            setSeen.insert(strNext);             // 20261031 ZJH 记为已到
            queue.enqueue(strNext);              // 20261031 ZJH 再从它往外走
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
    // 20261031 ZJH 按分号切开逐项看
    for (const QString& s : strValue.split(QLatin1Char(';'))) {
        const QString t = s.trimmed();  // 20261031 ZJH 去掉两头空白
        if (!t.isEmpty()) lst << t;     // 20261031 ZJH 空项不要
    }
    return lst;  // 20261031 ZJH 返回各项名字
}

// 20261011 ZJH 「节点.字段」里的节点名（没有点号 = 整个值）
QString nodeOfRef(const QString& strValue) {
    const QString t = strValue.trimmed();  // 20261031 ZJH 去掉两头空白
    const qsizetype nDot = t.indexOf(QLatin1Char('.'));  // 20261031 ZJH 第一个点号的位置
    return nDot < 0 ? t : t.left(nDot);                  // 20261031 ZJH 没有点号就是整个值，否则取点号前面
}

}  // namespace

// 20261031 ZJH 出插入计划：新工具接在谁后面、吃图时自动读哪张图
ToolInsertPlan planToolInsert(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strType, const QString& strSelected) {
    ToolInsertPlan plan;                                          // 20261011 ZJH 结果
    plan.bTakesImage = nodeTakesImageInput(registry, strType);    // 20261011 ZJH 新工具吃不吃图
    if (flow.nodes.isEmpty()) return plan;                        // 20261011 ZJH 空流程：孤立节点
    // 20261031 ZJH 选中的工具在流程里
    if (flow.node(strSelected)) {
        // 20261029 ZJH 审核 A8-3：选中的在群组里 → 接在整个群组之后（拓扑序最后一个成员，与工具流程右键 / 拖放 anchorOf 同一个函数）。
        // 原来直接接在选中的成员下面：点群组框时画布选的是「最后一个有图的成员」，10-29 起插入会接管锚点的后继，新工具就夹进两个成员之间、群组收不起来
        plan.strAnchor = vision::insertAnchorFor(flow, strSelected);   // 20261011 ZJH 接在选中的工具下面
    } else {  // 20261031 ZJH 没选中，或选中的已不在流程里
        const QStringList lst = orderOf(flow);                    // 20261011 ZJH 没选中：接在最后一个
        plan.strAnchor = lst.isEmpty() ? QString() : lst.last();  // 20261031 ZJH 取拓扑序最后一个
    }
    // 20261011 ZJH 吃图：从锚点往上游找最近的出图节点（锚点自己出图就是它）
    if (plan.bTakesImage && !plan.strAnchor.isEmpty()) plan.strImageKey = imageKeyForUpstream(flow, registry, plan.strAnchor);
    return plan;   // 20261011 ZJH 返回
}

// 20261031 ZJH 一个工具在工作区上的参数连接器：能连的引用槽，且此刻面板上露着
QVector<ParamConnector> paramConnectors(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode) {
    QVector<ParamConnector> vec;                         // 20261011 ZJH 结果
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261011 ZJH 这个工具
    if (!pNode) return vec;                              // 20261011 ZJH 不在流程里
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);  // 20261031 ZJH 这个算子的参数规格
    abi::ParamSet filled = pNode->params;                // 20261011 ZJH 按规格补缺省（有效值口径，同体检）
    // 20261031 ZJH 规格里有、节点上没存的键补成缺省值
    for (const abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);        // 20261031 ZJH 没存才补，存了的保留原值
    }
    // 20261011 ZJH 体检说「没连上 / 连的东西不在」的键：页签标黄
    QSet<QString> setUnset;  // 20261031 ZJH 要标黄的参数键
    // 20261031 ZJH 逐条看这个工具的引用体检结果
    for (const vision::RefIssue& issue : vision::checkNodeRefs(flow, registry, strNode)) {
        if (issue.strNode != strNode) continue;  // 20261031 ZJH 只管这个工具自己的问题
        // 20261031 ZJH 没填、连的节点不在、还是占位缺省、字段不在，都算没连上
        if (issue.code == vision::RefIssueCode::RequiredEmpty || issue.code == vision::RefIssueCode::NodeMissing
            || issue.code == vision::RefIssueCode::DefaultPlaceholder || issue.code == vision::RefIssueCode::FieldMissing) {
            setUnset.insert(issue.strKey);       // 20261031 ZJH 记下这个键
        }
    }
    // 20261031 ZJH 按本类型登记的引用槽逐个看
    for (const vision::NodeRefSlot& slot : vision::refSlotsFor(pNode->strType)) {
        if (!connectableFormat(slot.format)) continue;   // 20261011 ZJH 整表类不进页签
        const abi::ParamSpec* pSpec = nullptr;           // 20261011 ZJH 这个算子有没有这个键
        for (const abi::ParamSpec& s : vecSpecs) {       // 20261031 ZJH 在规格里找同名的键
            if (s.strKey == slot.strKey) { pSpec = &s; break; }            // 20261031 ZJH 找到就记下并停
        }
        if (!pSpec) continue;                                              // 20261011 ZJH 不吃图的算子没有 imageFrom
        if (!vision::refSlotActive(*pSpec, vecSpecs, filled)) continue;    // 20261011 ZJH 这个模式下面板藏着、运行期也不读
        ParamConnector c;  // 20261031 ZJH 一个连接器
        c.strKey = slot.strKey;  // 20261031 ZJH 参数键
        c.strLabel = pSpec->strLabel;  // 20261031 ZJH 显示名取规格里的
        c.format = slot.format;        // 20261031 ZJH 引用格式取槽登记的
        c.need = vision::refNeedOf(pNode->strType, slot.strKey, pNode->params, &registry);  // 20261031 ZJH 这个参数要什么（按当前参数现算）
        c.bImage = c.need == vision::RefNeed::Image;  // 20261031 ZJH 要的是图：页签画图标
        c.strValue = vision::effectiveRefValue(pNode->strType, filled, slot.strKey, &registry);  // 20261031 ZJH 此刻的有效值（缺省也算）
        c.bUnset = setUnset.contains(slot.strKey);    // 20261031 ZJH 体检说没连上就标黄
        vec.push_back(c);  // 20261031 ZJH 收下
    }
    return vec;   // 20261011 ZJH 按槽的登记顺序
}

// 20261031 ZJH 参数侧「连接自…」的候选：不成环的工具里接得住这个参数的结果
QVector<FieldCand> paramSources(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const QString& strKey) {
    const vision::FlowNode* pNode = flow.node(strNode);   // 20261011 ZJH 这个工具
    if (!pNode) return {};  // 20261031 ZJH 不在流程里：没有候选
    const vision::RefNeed need = vision::refNeedOf(pNode->strType, strKey, pNode->params, &registry);   // 20261011 ZJH 这个参数要什么
    const QSet<QString> setDown = reachOf(flow, strNode, true);   // 20261011 ZJH 下游（连上会成环）
    QStringList lstSrc;                                           // 20261011 ZJH 候选工具（拓扑序）
    for (const QString& n : orderOf(flow)) {                      // 20261031 ZJH 按拓扑序逐个看
        if (n != strNode && !setDown.contains(n)) lstSrc << n;    // 20261031 ZJH 除自己和自己的下游，都能当源
    }
    QVector<FieldCand> vec;   // 20261011 ZJH 结果
    // 20261031 ZJH 整节点引用
    if (need == vision::RefNeed::Node) {
        // 20261011 ZJH 整节点引用：只列工具（读哪些字段写死在算子里）
        for (const QString& n : lstSrc) {
            FieldCand c;  // 20261031 ZJH 一个候选
            c.strNode = n;  // 20261031 ZJH 源工具
            c.strDisplay = n;  // 20261031 ZJH 显示就写工具名
            vec.push_back(c);  // 20261031 ZJH 收下
        }
        return vec;            // 20261031 ZJH 返回工具列表
    }
    // 20261031 ZJH 点名列表
    if (need == vision::RefNeed::Ok) {
        // 20261011 ZJH 点名列表：只列出「通过」的工具，字段写 ok（写进参数的是工具名）
        for (const QString& n : lstSrc) {
            const vision::FlowNode* p = flow.node(n);  // 20261031 ZJH 候选工具
            if (!p) continue;  // 20261031 ZJH 找不到就跳过
            // 20261031 ZJH 看它声明的结果字段
            for (const abi::FieldDesc& fd : registry.outputFields(p->strType)) {
                if (fd.strName != QLatin1String(abi::kFieldOk)) continue;  // 20261031 ZJH 只要「通过」那一个
                FieldCand c;   // 20261031 ZJH 一个候选
                c.strNode = n;  // 20261031 ZJH 源工具
                c.strField = fd.strName;  // 20261031 ZJH 字段名
                c.strDisplay = fd.strDisplay;  // 20261031 ZJH 字段显示名
                c.nType = fd.nType;            // 20261031 ZJH 字段类型
                c.bNumeric = true;             // 20261031 ZJH 「通过」按数值算
                vec.push_back(c);              // 20261031 ZJH 收下
            }
        }
        return vec;  // 20261031 ZJH 返回点名候选
    }
    return fieldCandidatesFrom(flow, registry, strNode, need, lstSrc);   // 20261011 ZJH 其余：与「选…」同一判据，只是候选工具多了不在下游的并行支路
}

// 20261031 ZJH 结果侧「连接至…」的候选：不成环的工具里能接这个结果的参数
QVector<ResultTarget> resultTargets(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, const QString& strField) {
    QVector<ResultTarget> vec;                           // 20261011 ZJH 结果
    const vision::FlowNode* pNode = flow.node(strNode);  // 20261011 ZJH 结果的主人
    if (!pNode) return vec;  // 20261031 ZJH 不在流程里：没有候选
    abi::FieldDesc fd;                                   // 20261011 ZJH 这个结果的声明
    bool bFound = false;     // 20261031 ZJH 找到这个字段没有
    // 20261031 ZJH 在这个工具声明的结果里找这个字段
    for (const abi::FieldDesc& f : registry.outputFields(pNode->strType)) {
        if (f.strName == strField) { fd = f; bFound = true; break; }  // 20261031 ZJH 找到就记下声明并停
    }
    if (!bFound) return vec;                             // 20261011 ZJH 没有这个字段
    const QSet<QString> setUp = reachOf(flow, strNode, false);   // 20261011 ZJH 上游（连上会成环）
    // 20261031 ZJH 按拓扑序逐个看别的工具
    for (const QString& n : orderOf(flow)) {
        if (n == strNode || setUp.contains(n)) continue;                 // 20261031 ZJH 自己和自己的上游跳过
        for (const ParamConnector& c : paramConnectors(flow, registry, n)) {  // 20261031 ZJH 它此刻露着的每个参数连接器
            if (c.format == vision::NodeRefFormat::BareName) continue;   // 20261011 ZJH 整节点引用不吃某个字段
            // 20261031 ZJH 点名列表只接「通过」，其余按字段类型判接不接得住
            const bool bFits = c.need == vision::RefNeed::Ok ? strField == QLatin1String(abi::kFieldOk) : vision::fieldFits(fd, c.need);
            if (!bFits) continue;  // 20261031 ZJH 接不住跳过
            vec.push_back(ResultTarget{n, c.strKey, c.strLabel, c.format});  // 20261031 ZJH 收下这个目标参数
        }
    }
    return vec;   // 20261011 ZJH 按拓扑序、槽的登记顺序
}

// 20261031 ZJH 触发器「+」的候选：不成环、还没直接连着的工具
QStringList triggerSources(const vision::Flow& flow, const QString& strNode) {
    if (!flow.node(strNode)) return {};                           // 20261011 ZJH 不在流程里
    const QSet<QString> setDown = reachOf(flow, strNode, true);   // 20261011 ZJH 下游（连上会成环）
    const QStringList lstPred = flow.predecessors(strNode);       // 20261011 ZJH 已直接连着的
    QStringList lst;                                              // 20261011 ZJH 结果（拓扑序）
    for (const QString& n : orderOf(flow)) {                      // 20261031 ZJH 按拓扑序逐个看
        if (n == strNode || setDown.contains(n) || lstPred.contains(n)) continue;  // 20261031 ZJH 自己、下游、已直连的跳过
        const vision::FlowNode* p = flow.node(n);                      // 20261031 ZJH 候选工具
        if (p && p->strType == QLatin1String("Condition")) continue;   // i18n: skip（类型名）20261011 ZJH Q2b 评审 I4：从条件连出去是门，不是触发
        lst << n;  // 20261031 ZJH 收下
    }
    return lst;    // 20261031 ZJH 返回候选
}

// 20261031 ZJH 条件某一支能连到谁：不成环、还没在这一支上直连的工具
QStringList gateTargets(const vision::Flow& flow, const QString& strGate, bool bElse) {
    const vision::FlowNode* pGate = flow.node(strGate);                                  // 20261011 ZJH 条件节点
    if (!pGate || pGate->strType != QLatin1String("Condition")) return {};               // i18n: skip（类型名）不是条件：没有两支
    const QSet<QString> setUp = flow.ancestorsOf(strGate);                               // 20261011 ZJH 上游：连上会成环
    QStringList lst;                                                                      // 20261011 ZJH 结果（拓扑序）
    for (const QString& n : orderOf(flow)) {  // 20261031 ZJH 按拓扑序逐个看
        if (n == strGate || setUp.contains(n)) continue;  // 20261031 ZJH 自己和上游跳过
        bool bSameBranch = false;   // 20261011 ZJH 已经在这一支上直连
        // 20261031 ZJH 逐条边看这个工具是不是已在这一支上直连
        for (const vision::FlowEdge& e : flow.edges) {
            if (e.strFrom == strGate && e.strTo == n && e.isElse() == bElse) { bSameBranch = true; break; }  // 20261031 ZJH 同一支已直连：记下并停
        }
        if (!bSameBranch) lst << n;  // 20261031 ZJH 不在这一支上就列为候选
    }
    return lst;   // 20261011 ZJH 返回候选
}

// 20261031 ZJH 连上之后参数的新值：按引用格式写源或「源.字段」
QString refValueAfterConnect(vision::NodeRefFormat format, const QString& strOld, const QString& strSrc, const QString& strField) {
    switch (format) {  // 20261031 ZJH 按引用格式分
    case vision::NodeRefFormat::BareName:  // 20261031 ZJH 整节点引用
        return strSrc;                                                     // 20261011 ZJH 整节点：写源
    case vision::NodeRefFormat::NameList: {  // 20261031 ZJH 点名列表
        QStringList lst = nameItems(strOld);                               // 20261011 ZJH 点名列表：追加，已有不重复
        if (!lst.contains(strSrc)) lst << strSrc;  // 20261031 ZJH 还没列就追加
        return lst.join(QLatin1Char(';'));         // 20261031 ZJH 用分号拼回去
    }
    default:  // 20261031 ZJH 其余：单字段或输入图
        return strSrc + QLatin1Char('.') + strField;                      // 20261011 ZJH 单字段 / 输入图：写「源.字段」
    }
}

// 20261031 ZJH 断开之后参数的新值：点名列表去掉这一项，单值引用读这个源就清空
QString refValueAfterDisconnect(vision::NodeRefFormat format, const QString& strOld, const QString& strSrc) {
    if (format == vision::NodeRefFormat::NameList) {  // 20261031 ZJH 点名列表
        QStringList lst = nameItems(strOld);   // 20261011 ZJH 点名列表：只去掉这一项
        lst.removeAll(strSrc);                 // 20261031 ZJH 去掉这个源
        return lst.join(QLatin1Char(';'));     // 20261031 ZJH 用分号拼回去
    }
    return nodeOfRef(strOld) == strSrc ? QString() : strOld;   // 20261011 ZJH 读这个源的清空；不读它的原样
}

// 20261031 ZJH 断开之后这条边要不要一起删（只为数据引用连的边才删）
bool edgeDropsAfterDisconnect(const vision::Flow& flowBefore, const vision::Flow& flowAfter, const vision::ToolRegistry* pRegistry,
                              const QString& strSrc, const QString& strNode) {
    bool bHas = false;   // 20261011 ZJH 断开后这条边还在不在
    // 20261031 ZJH 在断开后的流程里找这条边
    for (const vision::FlowEdge& e : flowAfter.edges) {
        if (e.strFrom == strSrc && e.strTo == strNode) { bHas = true; break; }  // 20261031 ZJH 找到就记下并停
    }
    if (!bHas) return false;   // 20261011 ZJH 本来就没有：不删
    // 20261011 ZJH 断开前是数据、断开后成了触发：这条边只是为这次断开的引用连的，一起删
    return toolEdgeKind(flowBefore, pRegistry, strSrc, strNode) == ToolEdgeKind::Data
        && toolEdgeKind(flowAfter, pRegistry, strSrc, strNode) == ToolEdgeKind::Trigger;
}

// 20261031 ZJH 群组成员的参数「连接自…」候选：只列组外、且不在群组下游的
QVector<FieldCand> groupParamSources(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstMembers,
                                     const QString& strMember, const QString& strKey) {
    const QSet<QString> setMembers(lstMembers.cbegin(), lstMembers.cend());  // 20261031 ZJH 群组成员集合
    QSet<QString> setDown;   // 20261011 ZJH 群组的下游：接了它就夹在成员中间（群组收不起来）
    for (const QString& m : lstMembers) setDown.unite(reachOf(flow, m, true));         // 20261031 ZJH 合并每个成员的下游
    QVector<FieldCand> vec;   // 20261011 ZJH 结果（顺序同 paramSources）
    // 20261031 ZJH 在单个成员的候选里筛
    for (const FieldCand& c : paramSources(flow, registry, strMember, strKey)) {
        if (setMembers.contains(c.strNode) || setDown.contains(c.strNode)) continue;   // 20261011 ZJH 组内的、群组下游的不列
        vec.push_back(c);     // 20261031 ZJH 收下
    }
    return vec;               // 20261031 ZJH 返回筛过的候选
}

namespace {
// 20261101 ZJH F2：一个输出字段是不是「标量数值」（Double / Int；列表、图、矩阵都不算）
bool scalarNumeric(const abi::FieldDesc& fd) {
    return fd.nType == QMetaType::Double || fd.nType == QMetaType::Int;   // 20261101 ZJH 位置修正按数值读，只认这两种
}
// 20261101 ZJH F2：单位是不是「度」（插件里两种写法都有：形状匹配写 °、拟合直线写 deg）
bool degreeUnit(const QString& strUnit) {
    const QString t = strUnit.trimmed();   // 20261101 ZJH 去掉两头空白
    return t == QStringLiteral("°") || t.compare(QStringLiteral("deg"), Qt::CaseInsensitive) == 0;   // 20261101 ZJH 两种写法都认
}
// 20261101 ZJH F2：节点参数的有效值（没写取缺省；位置修正的几个来源键缺省都已知，不必问规格）
QString fixtureParam(const vision::FlowNode& node, const char* szKey, const QString& strDefault) {
    return node.params.value(QString::fromLatin1(szKey), strDefault).toString().trimmed();   // 20261101 ZJH 去掉两头空白（手填的名字可能带空格）
}
}   // namespace

// 20261101 ZJH F2：这个类型能不能当「点」用——声明了标量数值字段 row 与 col
bool nodeOutputsPoint(const vision::ToolRegistry& registry, const QString& strType) {
    if (!registry.has(strType)) return false;   // 20261101 ZJH 注册表里没有（插件没装）：不算
    bool bRow = false;   // 20261101 ZJH 有没有 row
    bool bCol = false;   // 20261101 ZJH 有没有 col
    // 20261101 ZJH 逐个看声明的输出字段
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {
        if (!scalarNumeric(fd)) continue;                          // 20261101 ZJH 不是标量数值：跳过（rows / cols 是列表）
        if (fd.strName == QLatin1String("row")) bRow = true;       // 20261101 ZJH 有 row
        if (fd.strName == QLatin1String("col")) bCol = true;       // 20261101 ZJH 有 col
    }
    return bRow && bCol;   // 20261101 ZJH 两个都有才算点
}

// 20261101 ZJH F2：这个类型给角度用哪个字段——声明顺序里第一个单位是度的标量数值字段
QString angleFieldOf(const vision::ToolRegistry& registry, const QString& strType) {
    if (!registry.has(strType)) return QString();   // 20261101 ZJH 注册表里没有：没有
    // 20261101 ZJH 逐个看声明的输出字段
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {
        if (scalarNumeric(fd) && degreeUnit(fd.strUnit)) return fd.strName;   // 20261101 ZJH 第一个以度为单位的标量
    }
    return QString();   // 20261101 ZJH 一个都没有：不给角度
}

// 20261101 ZJH F2：位置修正自动接来源要写的参数（见头文件）
abi::ParamSet fixtureAutoSource(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFixture, const QString& strStart, bool bNewNode) {
    abi::ParamSet ps;                                        // 20261101 ZJH 要写的键值
    const vision::FlowNode* pFix = flow.node(strFixture);    // 20261101 ZJH 位置修正节点
    if (!pFix || pFix->strType != QLatin1String(abi::kFixtureType)) return ps;   // 20261101 ZJH 不在 / 不是位置修正：不写
    if (!fixtureParam(*pFix, "nodeA", QString()).isEmpty()) return ps;           // 20261101 ZJH 已经选了位置来源：人家选过的不碰
    // 20261101 ZJH 起点：给了就从它开始（插入时 = 锚点），没给从它的首前驱开始
    QString strCur = strStart;
    if (strCur.isEmpty() || strCur == strFixture) {           // 20261101 ZJH 没给起点（或给的是它自己）
        const QStringList lstPred = flow.predecessors(strFixture);   // 20261101 ZJH 它的前驱
        strCur = lstPred.isEmpty() ? QString() : lstPred.first();    // 20261101 ZJH 首前驱（基准与连图都沿它）
    }
    QString strSrc;          // 20261101 ZJH 找到的来源
    QSet<QString> setSeen;   // 20261101 ZJH 环保护（正在编辑的草稿可能成环，界面线程不能转死）
    // 20261101 ZJH 沿首前驱往上找最近一个能出点的启用节点
    while (!strCur.isEmpty() && !setSeen.contains(strCur)) {
        setSeen.insert(strCur);                              // 20261101 ZJH 记为已走过
        const vision::FlowNode* p = flow.node(strCur);       // 20261101 ZJH 这一级
        if (!p) break;                                       // 20261101 ZJH 断链（不会发生）：停
        // 20261101 ZJH 启用且能出点：就是它（停用的只接力、这一轮不写 row / col）
        if (p->bEnabled && strCur != strFixture && nodeOutputsPoint(registry, p->strType)) {
            strSrc = strCur;   // 20261101 ZJH 记下
            break;             // 20261101 ZJH 最近的那个
        }
        const QStringList lstPred = flow.predecessors(strCur);       // 20261101 ZJH 再往上一级
        strCur = lstPred.isEmpty() ? QString() : lstPred.first();    // 20261101 ZJH 取首前驱，到根时为空
    }
    if (strSrc.isEmpty()) return ps;   // 20261101 ZJH 一路没有能出点的：不写（工具面板黄标，现场在下拉里选）
    ps.set(QStringLiteral("nodeA"), strSrc);   // 20261101 ZJH 位置来源 = 它
    const QString strAngle = angleFieldOf(registry, flow.node(strSrc)->strType);   // 20261101 ZJH 它给不给角度
    if (strAngle.isEmpty()) return ps;   // 20261101 ZJH 不给角度（找圆）：只接位置，来源照旧（单点只跟平移）
    const QString strKind = fixtureParam(*pFix, "sourceKind", QStringLiteral("point"));   // 20261101 ZJH 此刻的基准来源
    const bool bNodeBEmpty = fixtureParam(*pFix, "nodeB", QString()).isEmpty();          // 20261101 ZJH 角度来源空着
    // 20261101 ZJH 新插进来的：带角度的来源（匹配）直接用「点 + 角度」——缺省的「单点（不校正旋转）」在匹配后面等于把旋转扔了（用户 11-01 现场）
    if (bNewNode && strKind == QLatin1String("point")) {
        ps.set(QStringLiteral("sourceKind"), QStringLiteral("pointAngle"));   // 20261101 ZJH 点 + 角度
        ps.set(QStringLiteral("nodeB"), strSrc);                              // 20261101 ZJH 角度也取它
        ps.set(QStringLiteral("angleField"), strAngle);                       // 20261101 ZJH 取它的那个角度字段
        return ps;                                                            // 20261101 ZJH 交回
    }
    // 20261101 ZJH 已有节点：不改人家选过的基准来源；只在已是「点 + 角度」、角度来源空着时补上
    if (strKind == QLatin1String("pointAngle") && bNodeBEmpty) {
        ps.set(QStringLiteral("nodeB"), strSrc);          // 20261101 ZJH 角度来源 = 它
        ps.set(QStringLiteral("angleField"), strAngle);   // 20261101 ZJH 角度字段跟着它
    }
    return ps;   // 20261101 ZJH 交回
}

// 20261101 ZJH F2：位置修正来源下拉的候选（见头文件）
QStringList fixtureSourceCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFixture, const QString& strKey) {
    const vision::FlowNode* pFix = flow.node(strFixture);   // 20261101 ZJH 位置修正节点
    if (!pFix || pFix->strType != QLatin1String(abi::kFixtureType)) return {};   // 20261101 ZJH 不在 / 不是位置修正：没有候选
    const bool bKeyA = strKey == QLatin1String("nodeA");     // 20261101 ZJH 位置来源
    const bool bKeyB = strKey == QLatin1String("nodeB");     // 20261101 ZJH 角度 / 第二点来源
    if (!bKeyA && !bKeyB) return {};                         // 20261101 ZJH 别的键：没有
    const QString strKind = fixtureParam(*pFix, "sourceKind", QStringLiteral("point"));   // 20261101 ZJH 此刻的基准来源
    if (bKeyB && strKind == QLatin1String("point")) return {};   // 20261101 ZJH 单点不用 B
    const bool bWantAngle = bKeyB && strKind == QLatin1String("pointAngle");   // 20261101 ZJH 角度来源要给角度的；其余要能出点的
    const QSet<QString> setUp = flow.ancestorsOf(strFixture);   // 20261101 ZJH 上游（选它们不会成环，也不用加边）
    QStringList lst;   // 20261101 ZJH 结果（拓扑序）
    // 20261101 ZJH 按执行先后逐个看
    for (const QString& n : orderOf(flow)) {
        if (!setUp.contains(n)) continue;                    // 20261101 ZJH 不是上游：不列（下游会成环、旁支这一轮不一定先跑）
        const vision::FlowNode* p = flow.node(n);            // 20261101 ZJH 候选节点
        if (!p || !p->bEnabled) continue;                    // 20261101 ZJH 停用的这一轮不写结果：不列
        // 20261101 ZJH 按要什么判
        const bool bFits = bWantAngle ? !angleFieldOf(registry, p->strType).isEmpty() : nodeOutputsPoint(registry, p->strType);
        if (bFits) lst << n;                                 // 20261101 ZJH 收下
    }
    return lst;   // 20261101 ZJH 交回
}

// 20261031 ZJH 群组成员的结果「连接至…」候选：只列组外、且不在群组上游的
QVector<ResultTarget> groupResultTargets(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstMembers,
                                         const QString& strMember, const QString& strField) {
    const QSet<QString> setMembers(lstMembers.cbegin(), lstMembers.cend());  // 20261031 ZJH 群组成员集合
    QSet<QString> setUp;   // 20261011 ZJH 群组的上游：让它读成员的结果就夹在成员中间
    for (const QString& m : lstMembers) setUp.unite(reachOf(flow, m, false));        // 20261031 ZJH 合并每个成员的上游
    QVector<ResultTarget> vec;   // 20261011 ZJH 结果（顺序同 resultTargets）
    // 20261031 ZJH 在单个成员的候选里筛
    for (const ResultTarget& t : resultTargets(flow, registry, strMember, strField)) {
        if (setMembers.contains(t.strNode) || setUp.contains(t.strNode)) continue;   // 20261011 ZJH 组内的、群组上游的不列
        vec.push_back(t);        // 20261031 ZJH 收下
    }
    return vec;                  // 20261031 ZJH 返回筛过的候选
}

}  // namespace quartz::ui
