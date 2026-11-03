#include "RetiredTools.h"
#include "FlowGroups.h"     // 20261103 ZJH 摘掉的节点从群组成员里去掉
#include "NodeRefs.h"       // 20261103 ZJH 下游改跟谁（baseProducerOf）、谁引用了它（referencedNodes）
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>   // 20261103 ZJH 提醒是界面文字（QCoreApplication::translate）
#include <QSet>

namespace quartz::vision {
namespace {

// 20261103 ZJH 摘掉一个位置修正节点 strFix：它的出边改从它的首前驱出发（放在原来那条边的位置），入边丢掉，节点删掉、群组成员去掉。
// 首前驱已经连着某个后继时不重复加边；那条已有的边若排在后面，挪到被替换的位置——后继的首前驱先后不变，基准接力跟着不变。
// 没有前驱（它在根上）：出边直接丢掉，后继少一个前驱。返回它原来的后继（按边的顺序）
QStringList spliceOut(Flow& flow, const QString& strFix) {
    const QStringList lstPred = flow.predecessors(strFix);                   // 20261103 ZJH 它的前驱（按边的顺序）
    const QString strFirst = lstPred.isEmpty() ? QString() : lstPred.first();   // 20261103 ZJH 首前驱（基准就是从它那儿接力下来的）
    // 20261103 ZJH 首前驱进它的那条边的分支标记：首前驱是条件节点、它挂在「默认」支上时，接过来的后继也要挂在同一支上（不然换到了「条件」支）
    QString strInBranch;
    for (const FlowEdge& e : flow.edges) {
        if (e.strFrom == strFirst && e.strTo == strFix) { strInBranch = e.strBranch; break; }   // 20261103 ZJH 第一条就是
    }
    QStringList lstSucc;              // 20261103 ZJH 它原来的后继
    QVector<FlowEdge> vecNew;         // 20261103 ZJH 改写后的边
    QSet<QString> setPlaced;          // 20261103 ZJH 已经放进去的「首前驱 → 后继」（后面再遇到原有的同一条就跳过）
    // 20261103 ZJH 先记下首前驱原来就连着哪些后继：替换时这条要挪到被替换的位置，原位置的那条跳过
    QSet<QString> setFirstHas;
    for (const FlowEdge& e : flow.edges) {
        if (e.strFrom == strFirst && !strFirst.isEmpty()) setFirstHas.insert(e.strTo);   // 20261103 ZJH 首前驱原有的出边终点
    }
    // 20261103 ZJH 逐条按原顺序改写
    for (const FlowEdge& e : flow.edges) {
        if (e.strTo == strFix) continue;   // 20261103 ZJH 进它的边：丢掉
        if (e.strFrom == strFix) {         // 20261103 ZJH 从它出去的边
            if (!lstSucc.contains(e.strTo)) lstSucc << e.strTo;   // 20261103 ZJH 记下后继
            if (strFirst.isEmpty()) continue;                     // 20261103 ZJH 它在根上：没有可接的，丢掉
            if (setPlaced.contains(e.strTo)) continue;            // 20261103 ZJH 首前驱 → 这个后继已经放过（首前驱的那条排在前面）
            // 20261103 ZJH 首前驱原来就连着这个后继、且那条排在前面：那条已经放进去了（setPlaced 里有），上一句已跳过
            FlowEdge eNew = e;           // 20261103 ZJH 改成从首前驱出发
            eNew.strFrom = strFirst;
            eNew.strBranch = strInBranch;   // 20261103 ZJH 分支标记取首前驱进它那条的（它自己不是条件节点，出边没有分支）
            vecNew << eNew;
            setPlaced.insert(e.strTo);   // 20261103 ZJH 记下：后面原有的同一条跳过
            continue;
        }
        // 20261103 ZJH 首前驱原有的出边：已经由替换放过的跳过（挪到了替换的位置）；没放过的照放，并记下（后面的替换就不再加）
        if (e.strFrom == strFirst && !strFirst.isEmpty() && setFirstHas.contains(e.strTo)) {
            if (setPlaced.contains(e.strTo)) continue;   // 20261103 ZJH 已由替换放过：跳过原位置这条
            setPlaced.insert(e.strTo);                   // 20261103 ZJH 它排在替换之前：留它，替换时不再加
        }
        vecNew << e;   // 20261103 ZJH 与它无关的边照放
    }
    flow.edges = vecNew;   // 20261103 ZJH 换上改写后的边
    // 20261103 ZJH 删节点
    for (int i = 0; i < flow.nodes.size(); ++i) {
        if (flow.nodes.at(i).strName == strFix) { flow.nodes.removeAt(i); break; }   // 20261103 ZJH 名字唯一，删第一个就够
    }
    removeFromGroups(flow, strFix);   // 20261103 ZJH 群组成员里去掉（剩不到 2 个的群组解散）
    return lstSucc;                   // 20261103 ZJH 交回原来的后继
}

}   // namespace

// 20261103 ZJH 摘掉一条流程里的全部位置修正（见头文件）
QStringList retireFixtureNodes(Flow& flow, const QString& strStation, const ToolRegistry* pRegistry) {
    QStringList lstNotes;   // 20261103 ZJH 交回的提醒
    QStringList lstFix;     // 20261103 ZJH 要摘的节点（先收齐再摘：边摘边遍历 nodes 会跳项）
    for (const FlowNode& n : flow.nodes) {
        if (n.strType == QLatin1String(kRetiredFixtureType)) lstFix << n.strName;   // 20261103 ZJH 位置修正
    }
    // 20261103 ZJH 逐个摘（两个位置修正串着时，第二个的首前驱在摘第一个时已改成第一个的首前驱）
    for (const QString& strFix : lstFix) {
        // 20261103 ZJH 谁引用了它的输出（判定读 shift、几何运算读 curRow……）：摘之前查，摘了以后它不在流程里就查不准了
        QStringList lstReaders;
        if (pRegistry) {
            for (const FlowNode& n : flow.nodes) {
                if (n.strName == strFix) continue;   // 20261103 ZJH 自己不算
                // 20261103 ZJH 按这个节点的规格算它此刻引用的节点（有效值、只算用着的槽）
                if (referencedNodes(n.strType, n.params, pRegistry->paramSpecs(n.strType)).contains(strFix)) lstReaders << n.strName;
            }
        }
        const QStringList lstSucc = spliceOut(flow, strFix);   // 20261103 ZJH 摘掉并接上前后
        // 20261103 ZJH 下游现在跟谁的基准走：第一个后继沿首前驱往上的第一个提供者（注册表空 / 没有后继 = 不点名）
        const QString strProducer = (pRegistry && !lstSucc.isEmpty()) ? baseProducerOf(flow, *pRegistry, lstSucc.first()) : QString();
        QString strNote;   // 20261103 ZJH 这一个节点的提醒
        if (lstSucc.isEmpty()) {   // 20261103 ZJH 它后面没有工具
            strNote = QCoreApplication::translate("RetiredTools", "工位「%1」：「%2」已摘掉（位置修正已退役），它后面没有工具，不影响别的").arg(strStation, strFix);
        } else if (!strProducer.isEmpty()) {   // 20261103 ZJH 上游有匹配：下游改跟它
            strNote = QCoreApplication::translate("RetiredTools", "工位「%1」：「%2」已摘掉（位置修正已退役，匹配后面的工具直接跟粗定位走），前后已接上，下游改跟「%3」的位置走；"
                                                                  "进调机看一眼下游的框还在不在件上").arg(strStation, strFix, strProducer);
        } else if (pRegistry) {   // 20261103 ZJH 上游没有发基准的：下游按图像坐标量
            strNote = QCoreApplication::translate("RetiredTools", "工位「%1」：「%2」已摘掉（位置修正已退役），前后已接上；它上游没有匹配，下游工具现在按图像坐标量——"
                                                                  "要跟着件走，在前面加一个轮廓匹配").arg(strStation, strFix);
        } else {   // 20261103 ZJH 没有注册表：不点名
            strNote = QCoreApplication::translate("RetiredTools", "工位「%1」：「%2」已摘掉（位置修正已退役），前后已接上，下游改跟上游匹配的位置走").arg(strStation, strFix);
        }
        // 20261103 ZJH 有节点读它的输出：点名，那些引用已失效
        if (!lstReaders.isEmpty()) {
            strNote += QCoreApplication::translate("RetiredTools", "；「%1」读了它的输出，引用已失效，要改").arg(lstReaders.join(QStringLiteral("」「")));   // i18n: skip（只是把几个名字串起来的引号）
        }
        lstNotes << strNote;   // 20261103 ZJH 收进提醒
    }
    return lstNotes;   // 20261103 ZJH 交回
}

// 20261103 ZJH 整份方案逐个工位做一遍（见头文件）
QStringList retireToolNodes(Solution* pSol, const ToolRegistry* pRegistry) {
    QStringList lstNotes;           // 20261103 ZJH 全部提醒
    if (!pSol) return lstNotes;     // 20261103 ZJH 没有方案：没事做
    for (StationDef& st : pSol->stations) lstNotes << retireFixtureNodes(st.flow, st.strName, pRegistry);   // 20261103 ZJH 逐个工位
    if (!lstNotes.isEmpty()) pSol->markDirty();   // 20261103 ZJH 摘了：置脏，下次存盘写下去（之后再读就没有了）
    return lstNotes;                // 20261103 ZJH 交回
}

}   // namespace quartz::vision
