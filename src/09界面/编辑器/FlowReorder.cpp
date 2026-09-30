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
    // 20260927 ZJH ④ 条件跳过：换位牵涉条件节点一律拒绝——条件管的是「连在它后面的」，换位会悄悄改变哪些节点归它管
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
    for (const QString& p : lstIn) plan.vecRemove.push_back({p, strA});
    plan.vecRemove.push_back({strA, strB});
    for (const QString& s : lstOut) plan.vecRemove.push_back({strB, s});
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
    for (const QString& p : lstIn) plan.vecAdd.push_back({p, strB});   // P* → B
    plan.vecAdd.push_back({strB, strA});                                // B → A
    for (const QString& s : lstOut) plan.vecAdd.push_back({strA, s});  // A → S*
    if (pPlan) *pPlan = plan;
    return true;
}

}
