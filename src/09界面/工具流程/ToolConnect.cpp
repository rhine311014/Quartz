// 20261011 ZJH Q2b-T2 工具工作区的连接逻辑（见头文件）
#include "ToolConnect.h"
#include "CheckItem.h"          // abi::kFieldOk：点名列表只列出「通过」的工具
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

// 20261110 ZJH P3：锚点的并列兄弟——与锚点同一组前驱（非空）、自己没有「汇总类以外」的下游、不是条件 / 汇总类的节点，按流程存放顺序，不含锚点。
// 锚点本身是条件时不找（条件后面的那一支由工作区里挑）；前驱里有条件节点时也不找（条件两支上的节点互相不是兄弟，B4）
QStringList siblingsOf(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strAnchor) {
    QStringList lstOut;                                            // 20261110 ZJH 结果
    const vision::FlowNode* pAnchor = flow.node(strAnchor);        // 20261110 ZJH 锚点
    if (!pAnchor || pAnchor->strType == QLatin1String("Condition")) return lstOut;   // i18n: skip（类型名）没有锚点 / 锚点是条件：没有兄弟
    const QStringList lstPred = flow.predecessors(strAnchor);      // 20261110 ZJH 锚点的前驱
    if (lstPred.isEmpty()) return lstOut;                          // 20261110 ZJH 锚点是起点（没有上游）：没有「同一个上游」
    // 20261110 ZJH B4：前驱里有条件节点——同一个条件的「条件」支与「默认」支前驱集合相同，只比前驱会把两支上的节点当兄弟
    for (const QString& strPre : lstPred) {                        // 20261110 ZJH 逐个前驱看类型
        const vision::FlowNode* pPre = flow.node(strPre);          // 20261110 ZJH 这个前驱
        if (pPre && pPre->strType == QLatin1String("Condition")) return lstOut;   // i18n: skip（类型名）在条件下面：不找兄弟
    }
    const QSet<QString> setPred(lstPred.cbegin(), lstPred.cend()); // 20261110 ZJH 前驱集合（顺序不比）
    QSet<QString> setHasOut;                                       // 20261110 ZJH 有「汇总类以外」下游的节点
    for (const vision::FlowEdge& e : flow.edges) {                 // 20261110 ZJH 逐条边看
        const vision::FlowNode* pTo = flow.node(e.strTo);          // 20261110 ZJH 边的终点
        // 20261110 ZJH B5：终点是汇总类（判定 / 几何运算 / 计算）的不算下游——接过一个汇总工具的卡尺还能再被下一个汇总工具接上
        if (pTo && isSummaryTool(registry, pTo->strType)) continue;
        setHasOut.insert(e.strFrom);                               // 20261110 ZJH 其余的作过边起点才算有下游
    }
    for (const vision::FlowNode& n : flow.nodes) {                 // 20261110 ZJH 按流程存放顺序逐个看
        if (n.strName == strAnchor || setHasOut.contains(n.strName)) continue;   // 20261110 ZJH 锚点自己、已有下游的不算
        if (n.strType == QLatin1String("Condition") || isSummaryTool(registry, n.strType)) continue;   // i18n: skip（类型名）条件与汇总类自己不当被汇总的对象
        const QStringList lstP = flow.predecessors(n.strName);     // 20261110 ZJH 它的前驱
        if (QSet<QString>(lstP.cbegin(), lstP.cend()) != setPred) continue;   // 20261110 ZJH 不是同一组上游：不是兄弟
        lstOut << n.strName;                                       // 20261110 ZJH 收下
    }
    return lstOut;   // 20261110 ZJH 交回
}

// 20261110 ZJH P3：这个节点有没有「通过」输出（判定的点名列表只认有 ok 的）
bool hasOkField(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {   // 20261110 ZJH 它声明的输出
        if (fd.strName == QLatin1String(abi::kFieldOk)) return true;    // 20261110 ZJH 有「通过」
    }
    return false;   // 20261110 ZJH 没有
}

}  // namespace

// 20261110 ZJH P3：汇总类工具（见头文件）
bool isSummaryTool(const vision::ToolRegistry& registry, const QString& strType) {
    const bool bKnown = strType == QLatin1String("Judge") || strType == QLatin1String("GeoCalc") || strType == QLatin1String("Calc");   // 20261110 ZJH 三个类型
    return bKnown && !nodeTakesImageInput(registry, strType);   // 20261110 ZJH 且不吃图（吃图的不是汇总）
}

// 20261031 ZJH 出插入计划：新工具接在谁后面、吃图时自动读哪张图
ToolInsertPlan planToolInsert(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strType, const QString& strSelected) {
    ToolInsertPlan plan;                                          // 20261011 ZJH 结果
    plan.bTakesImage = nodeTakesImageInput(registry, strType);    // 20261011 ZJH 新工具吃不吃图
    if (flow.nodes.isEmpty()) return plan;                        // 20261011 ZJH 空流程：孤立节点
    // 20261103 ZJH 图像源自成一支（不接在谁后面）：它是新的一张图的起点。接在上一台相机的工具后面时，它下游的卡尺沿首前驱链
    // 会跟到上一台相机的匹配基准（baseProducerOf 遇到图像源不停）——两台相机的坐标混在一起，界面上还看不出来（用户 11-03 单工位 4 相机）
    if (strType == QLatin1String("ImageSource")) return plan;     // 20261103 ZJH 没有锚点 = 孤立节点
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
    // 20261110 ZJH P3：汇总类工具把锚点并列的兄弟也接进来，并填好引用参数缺省（用户 11-10：多个卡尺要汇到一个判定 / 几何运算里）
    if (isSummaryTool(registry, strType) && !plan.strAnchor.isEmpty()) {
        plan.lstSiblings = siblingsOf(flow, registry, plan.strAnchor);   // 20261110 ZJH 并列兄弟
        if (!plan.lstSiblings.isEmpty()) {   // 20261110 ZJH 有兄弟才动缺省（没有 = 与原来一致）
            QStringList lstAll;   // 20261110 ZJH 全部接进来的节点（锚点 + 兄弟），按流程存放顺序
            for (const vision::FlowNode& n : flow.nodes) {   // 20261110 ZJH 逐个按存放顺序挑
                if (n.strName == plan.strAnchor || plan.lstSiblings.contains(n.strName)) lstAll << n.strName;   // 20261110 ZJH 锚点或兄弟
            }
            QHash<QString, QString> mapType;   // 20261110 ZJH 节点名 → 类型
            for (const vision::FlowNode& n : flow.nodes) mapType.insert(n.strName, n.strType);   // 20261110 ZJH 记下
            QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(strType);   // 20261110 ZJH 新工具的参数规格（看「原本为空」）
            auto fnSlotEmpty = [&vecSpecs](const QString& strKey) {   // 20261110 ZJH 这个槽的缺省是不是空
                for (const abi::ParamSpec& s : vecSpecs) {            // 20261110 ZJH 找这个键
                    if (s.strKey == strKey) return s.varDefault.toString().trimmed().isEmpty();   // 20261110 ZJH 缺省空才能填
                }
                return false;   // 20261110 ZJH 没有这个键：不填
            };
            if (strType == QLatin1String("Judge") && fnSlotEmpty(QStringLiteral("useNodes"))) {   // 20261110 ZJH 判定：useNodes = 全部接进来的、有「通过」输出的节点
                QStringList lstUse;   // 20261110 ZJH 参与的节点
                for (const QString& s : lstAll) if (hasOkField(registry, mapType.value(s))) lstUse << s;   // 20261110 ZJH 只列有 ok 的
                if (!lstUse.isEmpty()) plan.psDefaults.set(QStringLiteral("useNodes"), lstUse.join(QLatin1Char(';')));   // 20261110 ZJH 分号分隔
            } else if (strType == QLatin1String("GeoCalc")) {
                // 20261110 ZJH 几何运算只用两个元素：只连锚点与被选作 nodeB 的那个（B5：连全部兄弟会让没用到的卡尺「有下游」，再插第二个几何运算就找不到兄弟）
                QString strB;   // 20261110 ZJH 候选 B
                if (fnSlotEmpty(QStringLiteral("nodeA")) && fnSlotEmpty(QStringLiteral("nodeB")) && mapType.value(plan.strAnchor) == QLatin1String("Caliper")) {   // 20261110 ZJH 槽空着、锚点读得了才挑
                    // 20261110 ZJH B6：nodeB = 锚点之后下一个类型是卡尺的兄弟（几何运算读得了卡尺的边点 / 边线）；后面没有再往前找最近的卡尺
                    const qsizetype nAt = lstAll.indexOf(plan.strAnchor);   // 20261110 ZJH 锚点在全部里的位置
                    for (qsizetype i = nAt + 1; i < lstAll.size() && strB.isEmpty(); ++i) {   // 20261110 ZJH 先往后找
                        if (mapType.value(lstAll.at(i)) == QLatin1String("Caliper")) strB = lstAll.at(i);   // 20261110 ZJH 是卡尺才收
                    }
                    for (qsizetype i = nAt - 1; i >= 0 && strB.isEmpty(); --i) {   // 20261110 ZJH 后面没有：往前找最近的
                        if (mapType.value(lstAll.at(i)) == QLatin1String("Caliper")) strB = lstAll.at(i);   // 20261110 ZJH 是卡尺才收
                    }
                }
                plan.lstSiblings.clear();   // 20261110 ZJH 先清掉：几何运算不收全部兄弟
                if (!strB.isEmpty()) {      // 20261110 ZJH 挑到了 B 才连、才填
                    plan.lstSiblings << strB;   // 20261110 ZJH 只多连 B 这一条边
                    plan.psDefaults.set(QStringLiteral("nodeA"), plan.strAnchor);   // 20261110 ZJH A = 锚点
                    plan.psDefaults.set(QStringLiteral("nodeB"), strB);             // 20261110 ZJH B = 下一个卡尺兄弟
                    // 20261110 ZJH B1：用户批准的缺省是点到点——规格里 kindB 缺省是「线」，自动填了 A / B 就要把两个类型一并写成 point
                    plan.psDefaults.set(QStringLiteral("kindA"), QStringLiteral("point"));   // 20261110 ZJH A 的类型：边点
                    plan.psDefaults.set(QStringLiteral("kindB"), QStringLiteral("point"));   // 20261110 ZJH B 的类型：边点
                }
            }
        }
    }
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
