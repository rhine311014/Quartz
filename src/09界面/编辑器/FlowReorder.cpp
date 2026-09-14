// 20260914 ZJH M1-T7c：直线段里换位的边计划（见 FlowReorder.h 头注）
#include "FlowReorder.h"

namespace quartz::ui {

namespace {
QStringList successors(const vision::Flow& flow, const QString& strName) {
    QStringList lst;
    for (const vision::FlowEdge& e : flow.edges) if (e.strFrom == strName) lst << e.strTo;   // 按 edges 出现顺序
    return lst;
}
}   // namespace

bool planSwapInChain(const vision::Flow& flow, const QString& strName, bool bUp, ReorderPlan* pPlan, QString* pErr) {
    if (!flow.node(strName)) { if (pErr) *pErr = QStringLiteral("节点「%1」不在流程里").arg(strName); return false; }
    // 20260914 ZJH 统一成"上游 A → 下游 B 换位"：上移时 B = strName、A = 它的唯一前驱；下移时 A = strName、B = 它的唯一后继
    QString strA, strB;
    if (bUp) {
        const QStringList lstPred = flow.predecessors(strName);
        if (lstPred.isEmpty()) { if (pErr) *pErr = QStringLiteral("「%1」已经是第一个").arg(strName); return false; }
        if (lstPred.size() > 1) { if (pErr) *pErr = QStringLiteral("「%1」有 %2 个前驱（汇合处），上移没有唯一含义").arg(strName).arg(lstPred.size()); return false; }
        strA = lstPred.first(); strB = strName;
    } else {
        const QStringList lstSucc = successors(flow, strName);
        if (lstSucc.isEmpty()) { if (pErr) *pErr = QStringLiteral("「%1」已经是最后一个").arg(strName); return false; }
        if (lstSucc.size() > 1) { if (pErr) *pErr = QStringLiteral("「%1」有 %2 个后继（分叉处），下移没有唯一含义").arg(strName).arg(lstSucc.size()); return false; }
        strA = strName; strB = lstSucc.first();
    }
    // 20260914 ZJH 被越过的那个节点在链上必须"只有这一条边"：上移时 A 只能有 B 一个后继；下移时 B 只能有 A 一个前驱
    if (bUp) {
        const QStringList lstSuccA = successors(flow, strA);
        if (lstSuccA.size() != 1) { if (pErr) *pErr = QStringLiteral("前驱「%1」有 %2 个后继（分叉处），不能越过它").arg(strA).arg(lstSuccA.size()); return false; }
    } else {
        const QStringList lstPredB = flow.predecessors(strB);
        if (lstPredB.size() != 1) { if (pErr) *pErr = QStringLiteral("后继「%1」有 %2 个前驱（汇合处），不能越过它").arg(strB).arg(lstPredB.size()); return false; }
    }
    ReorderPlan plan;
    plan.strOther = bUp ? strA : strB;
    const QStringList lstIn = flow.predecessors(strA);    // P* → A
    const QStringList lstOut = successors(flow, strB);    // B → S*
    for (const QString& p : lstIn) plan.vecRemove.push_back({p, strA});
    plan.vecRemove.push_back({strA, strB});
    for (const QString& s : lstOut) plan.vecRemove.push_back({strB, s});
    for (const QString& p : lstIn) plan.vecAdd.push_back({p, strB});   // P* → B
    plan.vecAdd.push_back({strB, strA});                                // B → A
    for (const QString& s : lstOut) plan.vecAdd.push_back({strA, s});  // A → S*
    if (pPlan) *pPlan = plan;
    return true;
}

}
