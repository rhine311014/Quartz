// 20260914 ZJH M1-T7c：直线段里换位的边计划（见 FlowReorder.h 头注）
#include "FlowReorder.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20261031 ZJH 节点的全部后继，按连线出现的顺序
QStringList successors(const vision::Flow& flow, const QString& strName) {
    QStringList lst;  // 20261031 ZJH 收集到的后继名
    for (const vision::FlowEdge& e : flow.edges) if (e.strFrom == strName) lst << e.strTo;   // 按 edges 出现顺序
    return lst;       // 20261031 ZJH 返回后继列表，可能为空
}
// 20261011 ZJH Q2d 评审 B-C1：from → to 那条边的原样（带分支标记）；没有就只有两端
vision::FlowEdge edgeOf(const vision::Flow& flow, const QString& strFrom, const QString& strTo) {
    for (const vision::FlowEdge& e : flow.edges) {  // 20261031 ZJH 逐条连线找这一对端点
        if (e.strFrom == strFrom && e.strTo == strTo) return e;  // 20261031 ZJH 找到就原样返回，分支标记一起带回
    }
    return vision::FlowEdge{strFrom, strTo};                     // 20261031 ZJH 没有这条线：只填两端，分支标记为空
}
}   // namespace

// 20261031 ZJH 算出把节点上移或下移一位要删哪些线、加哪些线，做不到时给原因
bool planSwapInChain(const vision::Flow& flow, const QString& strName, bool bUp, ReorderPlan* pPlan, QString* pErr) {
    // 20261031 ZJH 节点不在流程里
    if (!flow.node(strName)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "节点「%1」不在流程里").arg(strName); return false; }
    // 20260914 ZJH 统一成"上游 A → 下游 B 换位"：上移时 B = strName、A = 它的唯一前驱；下移时 A = strName、B = 它的唯一后继
    QString strA, strB;
    // 20261031 ZJH 上移：与唯一前驱换位
    if (bUp) {
        const QStringList lstPred = flow.predecessors(strName);  // 20261031 ZJH 本节点的全部前驱
        // 20261031 ZJH 没有前驱：已经排第一
        if (lstPred.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」已经是第一个").arg(strName); return false; }
        // 20261031 ZJH 前驱不止一个（汇合处）：上移没有唯一含义
        if (lstPred.size() > 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」有 %2 个前驱（汇合处），上移没有唯一含义").arg(strName).arg(lstPred.size()); return false; }
        strA = lstPred.first(); strB = strName;                  // 20261031 ZJH 前驱作 A，自己作 B
    } else {  // 20261031 ZJH 下移：与唯一后继换位
        const QStringList lstSucc = successors(flow, strName);   // 20261031 ZJH 本节点的全部后继
        // 20261031 ZJH 没有后继：已经排最后
        if (lstSucc.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」已经是最后一个").arg(strName); return false; }
        // 20261031 ZJH 后继不止一个（分叉处）：下移没有唯一含义
        if (lstSucc.size() > 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」有 %2 个后继（分叉处），下移没有唯一含义").arg(strName).arg(lstSucc.size()); return false; }
        strA = strName; strB = lstSucc.first();                  // 20261031 ZJH 自己作 A，后继作 B
    }
    // 20260927 ZJH ④ 条件跳过：换位的两个节点是条件一律拒绝——条件管的是「连在它后面的」，换位会悄悄改变哪些节点归它管
    // 20261011 ZJH Q2d 评审 B-C1：条件作为 A 的前驱时可以换——P → A 的分支标记（条件支 / 默认支）原样换到 P → B 上（下面的边计划）
    //（把一个测量节点换到条件前面，它就不再随分支跳过）。要改分支的范围，到画布上改连线，那里看得见
    for (const QString& strX : {strA, strB}) {
        const vision::FlowNode* pX = flow.node(strX);  // 20261031 ZJH 换位的两端逐个查类型
        if (pX && pX->strType == QLatin1String("Condition")) {  // 20261031 ZJH 其中一个是条件节点：拒绝
            // 20261031 ZJH 告诉用户改用画布连线
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」是条件节点：换位会改变哪些节点归它管——请到画布上改连线").arg(strX);
            return false;  // 20261031 ZJH 拒绝换位
        }
    }
    // 20260914 ZJH 被越过的那个节点在链上必须"只有这一条边"：上移时 A 只能有 B 一个后继；下移时 B 只能有 A 一个前驱
    if (bUp) {
        const QStringList lstSuccA = successors(flow, strA);  // 20261031 ZJH 上移：A 的后继必须只有 B 一个
        // 20261031 ZJH A 是分叉处：越不过去
        if (lstSuccA.size() != 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "前驱「%1」有 %2 个后继（分叉处），不能越过它").arg(strA).arg(lstSuccA.size()); return false; }
    } else {  // 20261031 ZJH 下移：B 的前驱必须只有 A 一个
        const QStringList lstPredB = flow.predecessors(strB);  // 20261031 ZJH B 的全部前驱
        // 20261031 ZJH B 是汇合处：越不过去
        if (lstPredB.size() != 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "后继「%1」有 %2 个前驱（汇合处），不能越过它").arg(strB).arg(lstPredB.size()); return false; }
    }
    ReorderPlan plan;  // 20261031 ZJH 要交出去的边计划
    plan.strOther = bUp ? strA : strB;                    // 20261031 ZJH 另一个参与换位的节点，画布拿它对调两张卡片的位置并写提示
    const QStringList lstIn = flow.predecessors(strA);    // P* → A
    const QStringList lstOut = successors(flow, strB);    // B → S*
    // 20261011 ZJH Q2d 评审 B-C1：删的边带原样（分支标记一起）——撤销放回的就是它。原来只有两端：默认支撤销回来成了条件支
    for (const QString& p : lstIn) plan.vecRemove.push_back(edgeOf(flow, p, strA));
    plan.vecRemove.push_back(edgeOf(flow, strA, strB));   // 20261031 ZJH A 到 B 那条线也要删，换成 B 到 A
    for (const QString& s : lstOut) plan.vecRemove.push_back(edgeOf(flow, strB, s));  // 20261031 ZJH B 的出边全删，换成从 A 出
    // 20260927 ZJH P4-R4：换位牵扯到的连线里有重复的——拒绝并点名。只有手写 / 外部导入的配方会有（Flow::fromJson / validate 不去重，
    // 编辑器自己的连线拒收重复）。原位换边遇到重复边怎么做都不对：第二条的新边已在，判作废会留下旧边（多一根线、还可能成了首前驱），
    // 只删不换则撤销时重复边回不全、再重做 / 撤销会把旧边追加到末尾、改掉首前驱。让用户先删掉多余的那根，干净
    for (qsizetype i = 0; i < plan.vecRemove.size(); ++i) {
        // 20261031 ZJH 与前面已收的边逐条比两端，找重复
        for (qsizetype j = 0; j < i; ++j) {
            if (plan.vecRemove[i].strFrom != plan.vecRemove[j].strFrom || plan.vecRemove[i].strTo != plan.vecRemove[j].strTo) continue;  // 20261031 ZJH 两端不同就不是重复
            // 20261031 ZJH 点名重复的那一对，让用户先删多余的一根
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」→「%2」有两根重复的连线，先删掉多余的一根再调顺序").arg(plan.vecRemove[i].strFrom, plan.vecRemove[i].strTo);
            return false;              // 20261031 ZJH 拒绝换位
        }
    }
    for (const QString& p : lstIn) {   // P* → B：继承 P* → A 的分支标记（原来裸边重建，默认支静默变成条件支——语义反过来）
        vision::FlowEdge e{p, strB};   // 20261031 ZJH 新边 P 到 B
        e.strBranch = edgeOf(flow, p, strA).strBranch;                  // 20261031 ZJH 分支标记照抄原来 P 到 A 那条
        plan.vecAdd.push_back(e);      // 20261031 ZJH 收进要加的边
    }
    plan.vecAdd.push_back({strB, strA});                                // B → A
    for (const QString& s : lstOut) plan.vecAdd.push_back({strA, s});  // A → S*
    if (pPlan) *pPlan = plan;  // 20261031 ZJH 调用方要计划才交出去
    return true;               // 20261031 ZJH 计划可行
}

}
