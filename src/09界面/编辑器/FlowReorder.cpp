// 20260914 ZJH M1-T7c：直线段里换位的边计划（见 FlowReorder.h 头注）
#include "FlowReorder.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
QStringList successors(const vision::Flow& flow, const QString& strName) {
    QStringList lst;
    for (const vision::FlowEdge& e : flow.edges) if (e.strFrom == strName) lst << e.strTo;   // 按 edges 出现顺序
    return lst;
}
// 20261011 ZJH Q2d 评审 B-C1：from → to 那条边的原样（带分支标记）；没有就只有两端
vision::FlowEdge edgeOf(const vision::Flow& flow, const QString& strFrom, const QString& strTo) {
    for (const vision::FlowEdge& e : flow.edges) {
        if (e.strFrom == strFrom && e.strTo == strTo) return e;
    }
    return vision::FlowEdge{strFrom, strTo};
}
}   // namespace

bool planSwapInChain(const vision::Flow& flow, const QString& strName, bool bUp, ReorderPlan* pPlan, QString* pErr) {
    if (!flow.node(strName)) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "节点「%1」不在流程里").arg(strName); return false; }
    // 20260914 ZJH 统一成"上游 A → 下游 B 换位"：上移时 B = strName、A = 它的唯一前驱；下移时 A = strName、B = 它的唯一后继
    QString strA, strB;
    if (bUp) {
        const QStringList lstPred = flow.predecessors(strName);
        if (lstPred.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」已经是第一个").arg(strName); return false; }
        if (lstPred.size() > 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」有 %2 个前驱（汇合处），上移没有唯一含义").arg(strName).arg(lstPred.size()); return false; }
        strA = lstPred.first(); strB = strName;
    } else {
        const QStringList lstSucc = successors(flow, strName);
        if (lstSucc.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」已经是最后一个").arg(strName); return false; }
        if (lstSucc.size() > 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」有 %2 个后继（分叉处），下移没有唯一含义").arg(strName).arg(lstSucc.size()); return false; }
        strA = strName; strB = lstSucc.first();
    }
    // 20260927 ZJH ④ 条件跳过：换位的两个节点是条件一律拒绝——条件管的是「连在它后面的」，换位会悄悄改变哪些节点归它管
    // 20261011 ZJH Q2d 评审 B-C1：条件作为 A 的前驱时可以换——P → A 的分支标记（条件支 / 默认支）原样换到 P → B 上（下面的边计划）
    //（把一个测量节点换到条件前面，它就不再随分支跳过）。要改分支的范围，到画布上改连线，那里看得见
    for (const QString& strX : {strA, strB}) {
        const vision::FlowNode* pX = flow.node(strX);
        if (pX && pX->strType == QLatin1String("Condition")) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」是条件节点：换位会改变哪些节点归它管——请到画布上改连线").arg(strX);
            return false;
        }
    }
    // 20260914 ZJH 被越过的那个节点在链上必须"只有这一条边"：上移时 A 只能有 B 一个后继；下移时 B 只能有 A 一个前驱
    if (bUp) {
        const QStringList lstSuccA = successors(flow, strA);
        if (lstSuccA.size() != 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "前驱「%1」有 %2 个后继（分叉处），不能越过它").arg(strA).arg(lstSuccA.size()); return false; }
    } else {
        const QStringList lstPredB = flow.predecessors(strB);
        if (lstPredB.size() != 1) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "后继「%1」有 %2 个前驱（汇合处），不能越过它").arg(strB).arg(lstPredB.size()); return false; }
    }
    ReorderPlan plan;
    plan.strOther = bUp ? strA : strB;
    const QStringList lstIn = flow.predecessors(strA);    // P* → A
    const QStringList lstOut = successors(flow, strB);    // B → S*
    // 20261011 ZJH Q2d 评审 B-C1：删的边带原样（分支标记一起）——撤销放回的就是它。原来只有两端：默认支撤销回来成了条件支
    for (const QString& p : lstIn) plan.vecRemove.push_back(edgeOf(flow, p, strA));
    plan.vecRemove.push_back(edgeOf(flow, strA, strB));
    for (const QString& s : lstOut) plan.vecRemove.push_back(edgeOf(flow, strB, s));
    // 20260927 ZJH P4-R4：换位牵扯到的连线里有重复的——拒绝并点名。只有手写 / 外部导入的配方会有（Flow::fromJson / validate 不去重，
    // 编辑器自己的连线拒收重复）。原位换边遇到重复边怎么做都不对：第二条的新边已在，判作废会留下旧边（多一根线、还可能成了首前驱），
    // 只删不换则撤销时重复边回不全、再重做 / 撤销会把旧边追加到末尾、改掉首前驱。让用户先删掉多余的那根，干净
    for (qsizetype i = 0; i < plan.vecRemove.size(); ++i) {
        for (qsizetype j = 0; j < i; ++j) {
            if (plan.vecRemove[i].strFrom != plan.vecRemove[j].strFrom || plan.vecRemove[i].strTo != plan.vecRemove[j].strTo) continue;
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowReorder", "「%1」→「%2」有两根重复的连线，先删掉多余的一根再调顺序").arg(plan.vecRemove[i].strFrom, plan.vecRemove[i].strTo);
            return false;
        }
    }
    for (const QString& p : lstIn) {   // P* → B：继承 P* → A 的分支标记（原来裸边重建，默认支静默变成条件支——语义反过来）
        vision::FlowEdge e{p, strB};
        e.strBranch = edgeOf(flow, p, strA).strBranch;
        plan.vecAdd.push_back(e);
    }
    plan.vecAdd.push_back({strB, strA});                                // B → A
    for (const QString& s : lstOut) plan.vecAdd.push_back({strA, s});  // A → S*
    if (pPlan) *pPlan = plan;
    return true;
}

}
