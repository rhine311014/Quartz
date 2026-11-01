// 20260914 ZJH M1-T7：画布草稿的撤销/重做命令（见 FlowCommands.h 头注）
#include "FlowCommands.h"
#include "FlowCanvasModel.h"
#include "NodeRefs.h"   // 20260926 ZJH D1-R1：撤销改名时把保留的输入图键反向换名
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：LiveExposesCommand 比较两组开放项（exposesToJson）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// ---------------------------------------------------------------- 加节点
AddNodeCommand::AddNodeCommand(FlowCanvasModel& model, const QString& strType, const QString& strDisplay, double dX, double dY,
                               const QString& strAppliedName, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strType(strType), m_strDisplay(strDisplay), m_strName(strAppliedName),
      m_dX(dX), m_dY(dY), m_bSkipFirstRedo(!strAppliedName.isEmpty()) {
    // 20261031 ZJH 撤销栈里的说法：先做后记用真实名，否则先用显示名
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "添加「%1」").arg(strAppliedName.isEmpty() ? strDisplay : strAppliedName));
}
// 20261031 ZJH 执行加节点：先做后记的第一次跳过，否则按名字加并记下真实名
void AddNodeCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }   // 先做后记：画布已经加过了
    // 第一次：按显示名去重；撤销后重做：按记下的名字加（此刻它空着，去重不会改它）
    m_strName = m_model.addNode(m_strType, m_strName.isEmpty() ? m_strDisplay : m_strName, m_dX, m_dY);
    // 20261031 ZJH 名字定了再更新撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "添加「%1」").arg(m_strName));
}
// 20261031 ZJH 撤销加节点：删掉它
void AddNodeCommand::undo() {
    m_model.removeNode(m_strName);   // 刚加的节点还没有边（连线是别的命令，会先被撤销）
}

// ---------------------------------------------------------------- 删节点
RemoveNodeCommand::RemoveNodeCommand(FlowCanvasModel& model, const QString& strName, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName) {
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "删除「%1」").arg(strName));  // 20261031 ZJH 撤销栈里的说法
}
// 20261031 ZJH 执行删节点：第一次拍节点、下标、相关边与映射，每次重拍群组与登记状态，再删
void RemoveNodeCommand::redo() {
    m_vecGroupsBefore = m_model.groups();   // 20261011 ZJH Q2d：删之前的群组（每次 redo 现拍）
    // 20261031 ZJH 还没拍过快照：只在第一次 redo 拍
    if (!m_bSnapshot) {
        // 20260914 ZJH 快照只拍一次（第一次 redo）：之后 undo/redo 交替，节点内容不会变
        const vision::Flow& flow = m_model.flow();
        m_nIndex = m_model.nodeIndex(m_strName);           // 20261031 ZJH 节点在草稿里的下标，撤销按它放回
        if (m_nIndex < 0) { setObsolete(true); return; }   // 节点不在：命令作废，栈会丢掉它
        m_node = flow.nodes[m_nIndex];                     // 20261031 ZJH 先拿草稿里的节点本体
        // 20261004 ZJH 拍**有效值**而不是草稿那份：草稿里已有节点的参数是装载时的旧值，属性面板后来改的写在方案里。
        // 改了就自动同步之后「删 → 同步（方案里删掉了）→ 撤销 → 同步（按草稿把它加回方案）」是常见路径，拍草稿那份
        // 会让撤销回来的节点丢掉面板改过的参数。有效值的解析只在 flowForApply 一处（参数 / extra 取方案、启用与坐标取草稿），
        // 不另写一份；没注入方案流程（单元测试 / 无头）时草稿就是有效值
        if (const vision::Flow* pLive = m_model.liveFlow()) {
            const vision::Flow merged = m_model.flowForApply(*pLive);   // 整份合并再取这一个节点（几十个节点，开销可忽略）
            if (const vision::FlowNode* pEff = merged.node(m_strName)) m_node = *pEff;  // 20261031 ZJH 合并结果里有它：换成有效值那份
        }
        // 20261031 ZJH 收集以它为端点的边及其下标（升序）
        for (int i = 0; i < flow.edges.size(); ++i) {
            const vision::FlowEdge& e = flow.edges[i];         // 20261031 ZJH 第 i 条边
            if (e.strFrom == m_strName || e.strTo == m_strName) m_vecEdges.push_back({e, i});  // 20261031 ZJH 以它为起点或终点：连同下标记下
        }
        m_mapLiveErased = m_model.liveMappingsOf(m_strName);   // 20260926 ZJH P3 复查 R11：removeNode 会擦掉它们
        m_nAppliedGen = m_model.appliedGen();                   // 20260926 ZJH P3 复查 R13：跨过一次应用就不再放回
        m_bSnapshot = true;  // 20261031 ZJH 快照已拍，之后不再拍
    }
    // 20260926 ZJH D1-A1：登记状态每次 redo 都重拍（撤销删除后方案侧可能改过它，再删一次时要按那一刻的状态）
    m_bImagePending = m_model.imagePending(m_strName);
    m_nImageDropSeq = m_model.imageDropSeq(m_strName);  // 20261031 ZJH 此刻被方案侧撤销登记的次数
    m_nGenAtRedo = m_model.appliedGen();                // 20261031 ZJH 此刻的应用世代
    m_model.removeNode(m_strName);                      // 20261031 ZJH 真正删掉节点（连带边、映射、登记、群组成员身份）
}
// 20261031 ZJH 撤销删节点：节点、边、群组原样放回，改名映射与输入图登记要核过世代与撤销次数才放回
void RemoveNodeCommand::undo() {
    m_model.restoreNode(m_node, m_nIndex, m_vecEdges);             // 20261031 ZJH 节点连同它的边按原下标放回
    m_model.setGroups(m_vecGroupsBefore);   // 20261011 ZJH Q2d：群组整份放回（删的时候它从成员里去掉了，剩一个的群组还解散了）
    m_model.restoreLiveMappings(m_mapLiveErased, m_nAppliedGen);   // 20260926 ZJH P3 复查 R11/R13：节点回来了，它「在方案里叫什么」也得回来（同一基线内）
    // 20260926 ZJH D1-A1：同一应用世代、删着的这段时间方案侧没改过它的输入图键，才放回画布的待应用绑定
    if (m_bImagePending && m_model.appliedGen() == m_nGenAtRedo && m_model.imageDropSeq(m_strName) == m_nImageDropSeq)
        m_model.markImagePending(m_strName);
}

// ---------------------------------------------------------------- 移节点
MoveNodeCommand::MoveNodeCommand(FlowCanvasModel& model, const QString& strName, double dFromX, double dFromY, double dToX, double dToY,
                                 bool bApplied, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_dFromX(dFromX), m_dFromY(dFromY), m_dToX(dToX), m_dToY(dToY),
      m_bSkipFirstRedo(bApplied) {
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "移动「%1」").arg(strName));  // 20261031 ZJH 撤销栈里的说法
}
// 20261031 ZJH 执行移动：先做后记的第一次跳过
void MoveNodeCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }  // 20261031 ZJH 先做后记：画布拖动时已逐像素移过
    m_model.moveNode(m_strName, m_dToX, m_dToY);                 // 20261031 ZJH 移到终点坐标
}
// 20261031 ZJH 撤销移动：挪回起点坐标
void MoveNodeCommand::undo() {
    m_model.moveNode(m_strName, m_dFromX, m_dFromY);             // 20261031 ZJH 挪回拖动前的位置
}

// ---------------------------------------------------------------- 连线
ConnectCommand::ConnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, bool bApplied, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strFrom(strFrom), m_strTo(strTo), m_bSkipFirstRedo(bApplied) {
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "连线 %1 → %2").arg(strFrom, strTo));
}
// 20261031 ZJH 执行连线：先做后记跳过，撤销时没拆的不重连，被拒就作废
void ConnectCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }  // 20261031 ZJH 先做后记：画布已经连过了
    if (m_bKept) { m_bKept = false; return; }   // 20261011 ZJH Q2b 评审 I6：上一次撤销没拆，边还在
    QString strErr;  // 20261031 ZJH 连线被拒的原因（这里不展示）
    if (!m_model.connect(m_strFrom, m_strTo, &strErr)) { setObsolete(true); return; }   // 防御：重做被拒就作废，不留一条假命令
    // 20261011 ZJH Q2d：带分支标记的连线（粘贴默认支、在条件工具上加默认支）：标记打不上就整条撤掉、作废
    if (!m_strBranch.isEmpty() && !m_model.setEdgeBranch(m_strFrom, m_strTo, m_strBranch, &strErr)) {
        m_model.disconnect(m_strFrom, m_strTo);  // 20261031 ZJH 标记打不上：撤掉刚连的边
        setObsolete(true);                       // 20261031 ZJH 作废，栈会丢掉它
    }
}
// 20261031 ZJH 撤销连线：还有人在读就不拆，否则断开
void ConnectCommand::undo() {
    // 20261011 ZJH Q2b 评审 I6：还有人在读这条边：不拆（拆了下一次同步会写进一个没有连线的引用）
    if (m_fnKeepOnUndo && m_fnKeepOnUndo()) {
        m_bKept = true;                       // 20261031 ZJH 记下没拆，重做时不用再连
        return;  // 20261031 ZJH 边保留
    }
    m_model.disconnect(m_strFrom, m_strTo);   // 刚连的边必在末尾，断掉即回到原状（下标不变）
}

// ---------------------------------------------------------------- 断线
DisconnectCommand::DisconnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strFrom(strFrom), m_strTo(strTo) {
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "断开 %1 → %2").arg(strFrom, strTo));
}
// 20261031 ZJH 执行断线：记下标与整条边再删
void DisconnectCommand::redo() {
    if (m_nIndex < 0) m_nIndex = m_model.edgeIndex(m_strFrom, m_strTo);   // 第一次记下标；之后交替时下标不变
    if (m_nIndex < 0) { setObsolete(true); return; }                      // 20261031 ZJH 没有这条边：作废
    m_edge = m_model.flow().edges.at(m_nIndex);   // 20261011 ZJH Q2d：删之前记下整条边（带分支标记）
    m_model.disconnect(m_strFrom, m_strTo);       // 20261031 ZJH 断开这条边
}
// 20261031 ZJH 撤销断线：原下标放回整条边
void DisconnectCommand::undo() {
    m_model.restoreEdge(m_edge, m_nIndex);   // 20261011 ZJH Q2d：原样放回（默认支回来还是默认支）
}

// ---------------------------------------------------------------- 群组（20261011 ZJH Q2d）
SetGroupsCommand::SetGroupsCommand(FlowCanvasModel& model, const QVector<vision::FlowGroup>& vecAfter, const QString& strText, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_vecAfter(vecAfter) {
    setText(strText);                 // 20261031 ZJH 撤销栈里的说法由调用方给
}
// 20261031 ZJH 执行换群组：先拍换之前的，再整份换上
void SetGroupsCommand::redo() {
    m_vecBefore = m_model.groups();   // 20261011 ZJH 换之前的（每次 redo 现取）
    m_model.setGroups(m_vecAfter);    // 20261031 ZJH 整份换成新群组表
}
void SetGroupsCommand::undo() { m_model.setGroups(m_vecBefore); }   // 20261011 ZJH 整份放回

// ---------------------------------------------------------------- 改分支标记（20261011 ZJH Q2d）
SetEdgeBranchCommand::SetEdgeBranchCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, const QString& strBranch, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strFrom(strFrom), m_strTo(strTo), m_strBranch(strBranch) {
    // 20261011 ZJH 撤销栈的说明文字（菜单「撤销 …」）
    setText(strBranch.isEmpty() ? QCoreApplication::translate("quartz::ui::FlowCommands", "%1 → %2 改成条件支").arg(strFrom, strTo)
                                : QCoreApplication::translate("quartz::ui::FlowCommands", "%1 → %2 改成默认支").arg(strFrom, strTo));
}
// 20261031 ZJH 执行改分支标记：先取旧标记，边不在或打不上就作废
void SetEdgeBranchCommand::redo() {
    m_bDone = false;  // 20261031 ZJH 先当没改成
    m_strOld = m_model.edgeBranch(m_strFrom, m_strTo);   // 20261011 ZJH 改之前的标记（每次 redo 现取）
    QString strErr;          // 20261031 ZJH 被拒原因（这里不展示）
    // 20261031 ZJH 边不在，或标记打不上
    if (m_model.edgeIndex(m_strFrom, m_strTo) < 0 || !m_model.setEdgeBranch(m_strFrom, m_strTo, m_strBranch, &strErr)) {
        setObsolete(true);   // 20261011 ZJH 边不在 / 打不上标记：作废，不留假命令
        return;              // 20261031 ZJH 作废，不改
    }
    m_bDone = true;          // 20261031 ZJH 改成了，撤销才还原
}
// 20261031 ZJH 撤销改分支标记：只在真改过时还原
void SetEdgeBranchCommand::undo() {
    if (m_bDone) m_model.setEdgeBranch(m_strFrom, m_strTo, m_strOld);   // 20261011 ZJH 还原成改之前的标记（下标没动过）
}

// ---------------------------------------------------------------- 原位换边（20260927 ZJH P4-R2）
ReplaceEdgeCommand::ReplaceEdgeCommand(FlowCanvasModel& model, const vision::FlowEdge& edgeOld, const vision::FlowEdge& edgeNew,
                                       QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_edgeOld(edgeOld), m_edgeNew(edgeNew) {
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "%1 → %2 换成 %3 → %4").arg(edgeOld.strFrom, edgeOld.strTo, edgeNew.strFrom, edgeNew.strTo));
}
// 20261031 ZJH 执行原位换边：在旧边的下标处删旧放新
void ReplaceEdgeCommand::redo() {
    m_nIndex = m_model.edgeIndex(m_edgeOld.strFrom, m_edgeOld.strTo);  // 20261031 ZJH 旧边此刻的下标
    // 旧边不在、或新边已经有了：一条边都不动、作废。换位计划里不会出现（FlowReorder 拒绝牵扯重复连线的换位，P4-R4），防御
    if (m_nIndex < 0 || m_model.edgeIndex(m_edgeNew.strFrom, m_edgeNew.strTo) >= 0) {
        m_nIndex = -1;  // 20261031 ZJH 记成什么都没做，撤销也不动
        setObsolete(true);  // 20261031 ZJH 作废
        return;             // 20261031 ZJH 不改边
    }
    m_edgeOld = m_model.flow().edges.at(m_nIndex);   // 20261011 ZJH Q2d 评审 B-C1：旧边按模型里的原样（带分支标记）——调用方只给两端，撤销也不丢默认支
    m_model.disconnect(m_edgeOld.strFrom, m_edgeOld.strTo);  // 20261031 ZJH 删掉旧边
    m_model.restoreEdge(m_edgeNew, m_nIndex);   // 放回同一个下标
}
// 20261031 ZJH 撤销换边：删新边，旧边放回原下标
void ReplaceEdgeCommand::undo() {
    // 20260927 ZJH P4-R4：这一次 redo 什么都没做（作废）就什么都不动。宏里的子命令作废了也不会被移出宏，
    // 宏撤销照样倒序调它的 undo——不拦的话会拿 -1 下标把旧边追加到边表末尾，改掉汇合节点的首前驱
    if (m_nIndex < 0) return;
    m_model.disconnect(m_edgeNew.strFrom, m_edgeNew.strTo);  // 20261031 ZJH 删掉新边
    m_model.restoreEdge(m_edgeOld, m_nIndex);                // 20261031 ZJH 旧边原样放回原下标
}

// ---------------------------------------------------------------- 改名
RenameNodeCommand::RenameNodeCommand(FlowCanvasModel& model, const QString& strOld, const QString& strNew, bool bApplied,
                                     const QHash<QString, abi::ParamSet>& snapBefore, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strOld(strOld), m_strNew(strNew), m_bSkipFirstRedo(bApplied), m_snapBefore(snapBefore),
      m_nGenAtRedo(model.appliedGen()) {   // 20260926 ZJH D1-R1：先做后记时第一次 redo 跳过，世代在这里就记下
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "重命名「%1」→「%2」").arg(strOld, strNew));
}
// 20261031 ZJH 执行改名：记世代，先做后记跳过，否则重拍快照再改名
void RenameNodeCommand::redo() {
    m_nGenAtRedo = m_model.appliedGen();  // 20261031 ZJH 记下这次执行时的应用世代
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }   // 先做后记：快照是调用方改名之前拍的
    // 20260926 ZJH D1-R2：每次真正执行都重拍快照——跨世代撤销后在新世代重做，下一次同世代撤销要还原的是「这次重做之前」，
    // 不是第一世代拍的那份（那份里登记节点的输入图键是装载时的旧值，会冲掉跨世代撤销写回的）
    if (!m_snapBefore.isEmpty()) m_snapBefore = m_model.paramsSnapshot();
    QString strErr;  // 20261031 ZJH 改名被拒原因（这里不展示）
    if (!m_model.renameNode(m_strOld, m_strNew, &strErr)) setObsolete(true);  // 20261031 ZJH 被拒（重名、空名、撞群组名等）就作废
}
// 20261031 ZJH 撤销改名：名字与连线改回，参数整份还原，跨世代时保留登记的输入图键
void RenameNodeCommand::undo() {
    QString strErr;  // 20261031 ZJH 改名被拒原因（这里不展示）
    // 20261031 ZJH 老调用方没给快照
    if (m_snapBefore.isEmpty()) {
        m_model.renameNode(m_strNew, m_strOld, &strErr);   // 没有快照：反向改名（连带反向改写引用）
        return;      // 20261031 ZJH 已反向改名，结束
    }
    // 20260925 ZJH B2：名字与连线改回去，参数整份还原成改名之前那一刻——"撤销"就是回到之前，不是再做一次反向改写
    m_model.renameNode(m_strNew, m_strOld, &strErr, false);
    // 20260926 ZJH D1-R1：跨过一次应用时，登记着的节点保留当前输入图键（见头文件 m_nGenAtRedo）。同一世代里按后进先出，
    // 快照就是精确的，不必也不该动（反向改写会把恰好叫新名的悬空引用改错）
    QHash<QString, QPair<QString, QVariant>> mapKeep;   // 节点名 → (类型, 当前输入图键)
    // 20261031 ZJH 跨过一次应用：先记下登记节点此刻的输入图键
    if (m_model.appliedGen() != m_nGenAtRedo) {
        // 20261031 ZJH 逐个节点看是否登记且写了输入图键
        for (const vision::FlowNode& n : m_model.flow().nodes) {
            // 20261031 ZJH 登记过且写了输入图键：记下类型与当前值
            if (m_model.imagePending(n.strName) && n.params.contains(QStringLiteral("imageFrom")))
                mapKeep.insert(n.strName, {n.strType, n.params.value(QStringLiteral("imageFrom"))});
        }
    }
    m_model.restoreParamsSnapshot(m_snapBefore);  // 20261031 ZJH 参数整份还原成改名之前
    // 20261031 ZJH 把保留的输入图键写回草稿
    for (auto it = mapKeep.constBegin(); it != mapKeep.constEnd(); ++it) {
        abi::ParamSet ps;  // 20261031 ZJH 只装一个输入图键的临时参数集
        ps.set(QStringLiteral("imageFrom"), it.value().second);  // 20261031 ZJH 放进当前输入图键
        vision::rewriteNodeRefs(it.value().first, ps, vision::NodeNameMap{{m_strNew, m_strOld}});   // 引用了被改名节点的换回旧名
        // 20261031 ZJH 换名后的输入图键写回草稿
        m_model.setDraftParam(it.key(), QStringLiteral("imageFrom"), ps.value(QStringLiteral("imageFrom")));
    }
}

// ---------------------------------------------------------------- 改参
SetParamsCommand::SetParamsCommand(FlowCanvasModel& model, const QString& strName, const abi::ParamSet& params, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_params(params) {
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "粘贴参数到「%1」").arg(strName));
}
// 20261031 ZJH 执行粘贴参数：第一次拍整份旧参数，再逐键覆盖
void SetParamsCommand::redo() {
    // 20261031 ZJH 只在第一次拍快照
    if (!m_bSnapshot) {
        const vision::FlowNode* pNode = m_model.flow().node(m_strName);  // 20261031 ZJH 目标节点
        if (!pNode) { setObsolete(true); return; }                       // 20261031 ZJH 节点不在：作废
        m_old = pNode->params;   // 整份旧参数
        m_bSnapshot = true;      // 20261031 ZJH 快照已拍
    }
    m_model.setNodeParams(m_strName, m_params);  // 20261031 ZJH 逐键覆盖进目标节点
}
// 20261031 ZJH 撤销粘贴参数：整份赋回旧参数
void SetParamsCommand::undo() {
    m_model.restoreNodeParams(m_strName, m_old);  // 20261031 ZJH 连带清掉粘贴带进来的新键
}

// ---------------------------------------------------------------- 输入图键（20260918 P1「连线即数据」）
SetImageInputCommand::SetImageInputCommand(FlowCanvasModel& model, const QString& strName, const QString& strKey,
                                           const QVariant& varEffOld, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_strKey(strKey), m_varEffOld(varEffOld) {
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "「%1」读图改为 %2").arg(strName, strKey));
}
// 20261031 ZJH 执行改输入图键：重拍改前状态，写草稿并登记待应用
void SetImageInputCommand::redo() {
    // 20260926 ZJH D1-A1：**每次** redo 都重拍「之前」（撤销 → 面板改 → 重做 → 再撤销，第二次撤销要回到重做前那一刻）
    m_varDraftBefore = m_model.draftParam(m_strName, QStringLiteral("imageFrom"));
    m_bPendingBefore = m_model.imagePending(m_strName);  // 20261031 ZJH 改前是否已登记
    m_nDropSeqAtRedo = m_model.imageDropSeq(m_strName);  // 20261031 ZJH 改前被方案侧撤销登记的次数
    m_nGenAtRedo = m_model.appliedGen();                 // 20261031 ZJH 此刻的应用世代
    m_model.setDraftParam(m_strName, QStringLiteral("imageFrom"), m_strKey);  // 20261031 ZJH 写草稿里的输入图键
    m_model.markImagePending(m_strName);   // 登记：应用 / 试跑时盖过方案值
}
// 20261031 ZJH 撤销改输入图键：同世代原样还原，跨世代按有效值判断是否写回
void SetImageInputCommand::undo() {
    // 20261031 ZJH 同一应用世代
    if (m_model.appliedGen() == m_nGenAtRedo) {
        // 20260926 ZJH 同一应用世代：原样还原草稿与登记（dirty 能回到假）。原先登记着、但这期间被方案侧撤销过的不复活
        m_model.setDraftParam(m_strName, QStringLiteral("imageFrom"), m_varDraftBefore);
        // 20261031 ZJH 改前登记着、且之后没被方案侧撤销过，登记才还归画布
        const bool bStillOwned = m_bPendingBefore && m_model.imageDropSeq(m_strName) == m_nDropSeqAtRedo;
        if (bStillOwned) m_model.markImagePending(m_strName);  // 20261031 ZJH 恢复登记
        else m_model.unmarkImagePending(m_strName);            // 20261031 ZJH 否则撤掉登记
        return;  // 20261031 ZJH 同世代还原完毕
    }
    // 20260926 ZJH 跨过一次应用：方案里已是本命令写的值、登记已清。撤销 = 一次新的画布改动，把旧有效值登记回去——
    // 但只在此刻有效值仍是本命令写的时候（应用之后面板又改过就是面板胜）；旧有效值 invalid（原先没这个键）无从表达「删键」，不动
    if (!m_varEffOld.isValid() || m_model.imageInputOf(m_strName) != m_strKey) return;
    m_model.setDraftParam(m_strName, QStringLiteral("imageFrom"), m_varEffOld);  // 20261031 ZJH 旧有效值写回草稿
    m_model.markImagePending(m_strName);  // 20261031 ZJH 登记成待应用，下次同步写进方案
}

// ---------------------------------------------------------------- 停用/启用（20260918 用户 09-18 勾选框）
SetNodeEnabledCommand::SetNodeEnabledCommand(FlowCanvasModel& model, const QString& strName, bool bEnabled, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_bEnabled(bEnabled) {
    // 20261031 ZJH 撤销栈里的说法：启用或停用
    setText(bEnabled ? QCoreApplication::translate("quartz::ui::FlowCommands", "启用「%1」").arg(strName) : QCoreApplication::translate("quartz::ui::FlowCommands", "停用「%1」").arg(strName));
}
// 20261031 ZJH 执行停用或启用：第一次拍旧值再写
void SetNodeEnabledCommand::redo() {
    // 20261031 ZJH 只在第一次拍旧值
    if (!m_bSnapshot) {
        const vision::FlowNode* pNode = m_model.flow().node(m_strName);  // 20261031 ZJH 目标节点
        if (!pNode) { setObsolete(true); return; }   // 节点已经不在了：这条命令作废，不留一条永远失败的记录
        m_bOld = pNode->bEnabled;                    // 20261031 ZJH 记下旧的启用标志
        m_bSnapshot = true;  // 20261031 ZJH 快照已拍
    }
    m_model.setNodeEnabled(m_strName, m_bEnabled);   // 20261031 ZJH 写新的启用标志
}
// 20261031 ZJH 撤销：写回旧的启用标志
void SetNodeEnabledCommand::undo() {
    m_model.setNodeEnabled(m_strName, m_bOld);       // 20261031 ZJH 恢复原启用状态
}

// ---------------------------------------------------------------- 自动布局
AutoLayoutCommand::AutoLayoutCommand(FlowCanvasModel& model, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model) {
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "自动布局"));  // 20261031 ZJH 撤销栈里的说法
}
// 20261031 ZJH 执行自动布局：第一次记全部节点坐标再排
void AutoLayoutCommand::redo() {
    // 20261031 ZJH 只在第一次记坐标
    if (!m_bSnapshot) {
        // 20261031 ZJH 逐个节点记下名字与坐标
        for (const vision::FlowNode& n : m_model.flow().nodes) m_vecBefore.push_back({n.strName, n.dPosX, n.dPosY});
        m_bSnapshot = true;  // 20261031 ZJH 快照已拍
    }
    m_model.autoLayout();    // 20261031 ZJH 按拓扑深度重排全部节点
}
// 20261031 ZJH 撤销自动布局：逐个挪回原坐标
void AutoLayoutCommand::undo() {
    for (const Pos& p : m_vecBefore) m_model.moveNode(p.strName, p.dX, p.dY);  // 20261031 ZJH 逐个节点挪回布局前位置
}

// ---------------------------------------------------------------- 粘贴参数到已应用节点（20260926 D1-A2）
LiveParamsCommand::LiveParamsCommand(const QString& strNode, const abi::ParamSet& params, ReadFn fnRead, WriteFn fnWrite, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_params(params), m_fnRead(std::move(fnRead)), m_fnWrite(std::move(fnWrite)) {
    // 20261031 ZJH 撤销栈里的说法
    setText(QCoreApplication::translate("quartz::ui::FlowCommands", "粘贴参数到「%1」").arg(strNode));
}

// 20261031 ZJH 多轮逐键写：被拒的键下一轮再试，直到全写成或一轮没进展
QStringList LiveParamsCommand::writeRounds(const QVector<QPair<QString, QVariant>>& vecItems, QStringList* pFailed) const {
    QStringList lstWritten;           // 20261031 ZJH 写成的键
    QVector<QPair<QString, QVariant>> vecLeft = vecItems;  // 20261031 ZJH 还没写成的键值对
    QHash<QString, QString> mapErr;   // 键 → 最近一次被拒的原因
    bool bProgress = true;            // 20261031 ZJH 本轮是否写成过键，先置真才进得了第一轮
    // 20260926 ZJH 一轮里全部试一遍；有键写成就再来一轮（它可能正是挡住别的键的那个跨键约束），一轮没进展就收手
    while (!vecLeft.isEmpty() && bProgress) {
        bProgress = false;            // 20261031 ZJH 本轮先当没进展
        // 20261031 ZJH 本轮逐个试写：写成的移出，被拒的留下，下标只在被拒时前进
        for (qsizetype i = 0; i < vecLeft.size();) {
            QString strErr;           // 20261031 ZJH 写函数给的被拒原因
            // 20261031 ZJH 写成了
            if (m_fnWrite(vecLeft[i].first, vecLeft[i].second, &strErr)) {
                lstWritten << vecLeft[i].first;  // 20261031 ZJH 记下写成的键
                vecLeft.remove(i);               // 20261031 ZJH 移出待写，下标不动
                bProgress = true;                // 20261031 ZJH 本轮有进展
            } else {  // 20261031 ZJH 被拒：记原因，留到下一轮
                mapErr.insert(vecLeft[i].first, strErr);  // 20261031 ZJH 覆盖成最近一次的原因
                ++i;  // 20261031 ZJH 看下一个键
            }
        }
    }
    // 20261031 ZJH 调用方要被拒清单
    if (pFailed) {
        pFailed->clear();  // 20261031 ZJH 先清空
        // 20261031 ZJH 每个没写成的键记成「键：原因」
        for (const auto& pr : vecLeft) *pFailed << QCoreApplication::translate("quartz::ui::FlowCommands", "%1：%2").arg(pr.first, mapErr.value(pr.first));
    }
    return lstWritten;     // 20261031 ZJH 返回写成的键
}

// 20261031 ZJH 执行粘贴到已应用节点：先核验，再挑出要改的键写进方案，记下写前写后的值
void LiveParamsCommand::redo() {
    // 20260926 ZJH 每次 redo 都重拍「写之前」：撤销之后面板可能又改过，重做要以那一刻为准
    m_mapBefore.clear();
    m_mapStored.clear();  // 20261031 ZJH 清掉上一轮的写后值
    // 20260927 ZJH D1-R5：先核。撤销之后在面板 / 设置窗口 / 运行画面把目标的输入图改了（直写方案，不进画布撤销栈、重做栈不清），
    // 重做就会把按原上游调的数值写进读另一张图的节点——粘贴时拦下的正是这种组合
    m_strRefused = m_fnGuard ? m_fnGuard() : QString();
    // 20261031 ZJH 被核验拦下
    if (!m_strRefused.isEmpty()) {
        m_lstWritten.clear();   // 一个键都不写：撤销也就无可还原
        m_lstFailed.clear();    // 20261031 ZJH 被拒清单也清空
        return;                 // 20261031 ZJH 不写，原因留给宿主
    }
    QVector<QPair<QString, QVariant>> vecItems;  // 20261031 ZJH 要写的键值对
    // 20261031 ZJH 逐个粘贴来的键比较方案此刻的值
    for (const QString& strKey : m_params.keys()) {
        const QVariant varNow = m_fnRead(strKey);  // 20261031 ZJH 方案里此刻的值
        // 20260926 ZJH D1-R1：值本来就是这个的键不写——否则审计一串「从 X 改成 X」、热更新白做、提示里的项数偏大
        if (varNow.isValid() && varNow == m_params.value(strKey)) continue;
        m_mapBefore.insert(strKey, varNow);        // 20261031 ZJH 记下写之前的值
        vecItems.push_back({strKey, m_params.value(strKey)});  // 20261031 ZJH 收进待写
    }
    // 20261012 ZJH Q5 评审 B-4：多键且给了整批写——一次写进去（中间态不会被工位拿去跑）；否则逐键多轮
    if (m_fnWriteBatch && vecItems.size() > 1) writeBatch(vecItems, &m_lstWritten, &m_lstFailed);
    else m_lstWritten = writeRounds(vecItems, &m_lstFailed);  // 20261031 ZJH 否则逐键多轮写
    for (const QString& strKey : m_lstWritten) m_mapStored.insert(strKey, m_fnRead(strKey));   // 钳位后的实际值
}

// 20261031 ZJH 撤销：只还原写之前有值、且此刻仍是本命令写进去的键
void LiveParamsCommand::undo() {
    QVector<QPair<QString, QVariant>> vecItems;  // 20261031 ZJH 要写回的键值对
    // 20261031 ZJH 逐个本命令写成的键
    for (const QString& strKey : m_lstWritten) {
        const QVariant varBefore = m_mapBefore.value(strKey);            // 20261031 ZJH 写之前方案里的值
        if (!varBefore.isValid()) continue;                              // 写之前方案里没有这个键：无从删，不动
        if (m_fnRead(strKey) != m_mapStored.value(strKey)) continue;     // 之后被别处改过：后写者胜，不动
        vecItems.push_back({strKey, varBefore});   // 20261031 ZJH 收进待写回
    }
    QStringList lstFailed;  // 20261031 ZJH 写回被拒的键（这里不展示）
    if (m_fnWriteBatch && vecItems.size() > 1) {   // 20261012 ZJH Q5 评审 B-4：撤销同样整批
        QStringList lstWritten;                    // 20261031 ZJH 整批写回成功的键（这里不用）
        writeBatch(vecItems, &lstWritten, &lstFailed);  // 20261031 ZJH 整批写回
        return;  // 20261031 ZJH 整批写回结束
    }
    writeRounds(vecItems, &lstFailed);   // 还原被拒（极少：规格变了）就留在原值——不能为了撤销去写一个校验不过的值
}

// 20261031 ZJH 整批写一次：全成或全不成，结果分别填进写成与被拒清单
bool LiveParamsCommand::writeBatch(const QVector<QPair<QString, QVariant>>& vecItems, QStringList* pWritten, QStringList* pFailed) const {
    QVariantMap map;   // 20261012 ZJH 要写的键 → 值
    for (const auto& pr : vecItems) map.insert(pr.first, pr.second);  // 20261031 ZJH 逐个收进映射
    QString strErr;    // 20261012 ZJH 整批被拒的原因
    pWritten->clear();  // 20261031 ZJH 先清空写成清单
    pFailed->clear();   // 20261031 ZJH 先清空被拒清单
    // 20261031 ZJH 整批写成
    if (m_fnWriteBatch(map, &strErr)) {
        for (const auto& pr : vecItems) *pWritten << pr.first;   // 20261012 ZJH 全写成
        return true;    // 20261031 ZJH 全写成
    }
    for (const auto& pr : vecItems) *pFailed << QCoreApplication::translate("quartz::ui::FlowCommands", "%1：%2").arg(pr.first, strErr);   // 20261012 ZJH 一个都没写
    return false;       // 20261031 ZJH 整批被拒
}

// ---------------------------------------------------------------- 改节点的开放标记（20261015 Q13c-T3）
// 20261015 ZJH 构造只记下要写的一组与读写函数，不碰方案（真正写在 push 时 QUndoStack 调的第一次 redo）
LiveExposesCommand::LiveExposesCommand(const QString& strText, const QVector<vision::ExposeItem>& vecAfter, ReadFn fnRead, WriteFn fnWrite, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_vecAfter(vecAfter), m_fnRead(std::move(fnRead)), m_fnWrite(std::move(fnWrite)) {  // 20261015 ZJH 读写函数移进来，宿主不必保活原对象
    setText(strText);   // 20261015 ZJH 撤销栈里的说法（宿主给：「开放结果「半径」」这类）
}

// 20261015 ZJH 重做（含 push 时的第一次）：拍下写之前的一组，再整组写新的；被拒记原因
void LiveExposesCommand::redo() {
    // 20261015 ZJH 每次 redo 都重拍「写之前」：撤销之后面板 / 别处可能又改过，重做要以那一刻为准
    m_vecBefore = m_fnRead();  // 20261015 ZJH 撤销时要写回的就是它
    m_vecStored.clear();     // 20261015 ZJH 上一轮写进去的作废
    m_strRefused.clear();    // 20261015 ZJH 上一轮的拒绝原因作废
    m_bWritten = false;      // 20261015 ZJH 写成之前都算没写
    QString strErr;          // 20261015 ZJH 写函数给的原因
    if (!m_fnWrite(m_vecAfter, &strErr)) {   // 20261015 ZJH 被拒（撞名、撞位号、节点不在……）：一个字都没写
        m_strRefused = strErr.isEmpty() ? QCoreApplication::translate("quartz::ui::FlowCommands", "开放标记没写进方案") : strErr;  // 20261015 ZJH 写函数没给原因时补一句兜底，宿主据此判被拒
        return;   // 20261015 ZJH 撤销也就无可还原
    }
    m_bWritten = true;            // 20261015 ZJH 写成了
    m_vecStored = m_fnRead();     // 20261015 ZJH 方案里实际的一组（名字去了首尾空白）：撤销时拿它判「之后有没有被别处改过」
}

// 20261015 ZJH 撤销：方案里仍是本命令写进去的那组才写回改前的一组；否则或写回被拒都留原样并记原因
void LiveExposesCommand::undo() {
    m_strUndoRefused.clear();   // 20261015 ZJH 上一次的作废
    if (!m_bWritten) {          // 20261015 ZJH redo 被拒：什么都没写，无可还原
        // 20261015 ZJH Q13c 评审 B-M4：说一句，不然宿主照常报「已撤销」，其实什么都没动
        m_strUndoRefused = QCoreApplication::translate("quartz::ui::FlowCommands", "上一次重做没写成，没有可撤回的");
        return;  // 20261015 ZJH 什么都不写，原因已记下
    }
    // 20261015 ZJH 此刻方案里的一组不是本命令写进去的那一组：之后被面板 / 别处改过，后写者胜，不动
    if (vision::exposesToJson(m_fnRead()) != vision::exposesToJson(m_vecStored)) {
        m_strUndoRefused = QCoreApplication::translate("quartz::ui::FlowCommands", "开放标记之后又被改过，保留现在的");  // 20261015 ZJH 记下没撤回的原因，宿主在提示栏说明
        return;  // 20261015 ZJH 后写者胜：不覆盖别处的改动
    }
    QString strErr;   // 20261015 ZJH 写回被拒的原因
    if (!m_fnWrite(m_vecBefore, &strErr)) m_strUndoRefused = strErr;   // 20261015 ZJH 写回被拒：留在原样（不写核对不过的一组）
}

// 20261101 ZJH P2-2：comm 段整段换（见头文件）
LiveCommCommand::LiveCommCommand(const QString& strText, const QJsonObject& before, const QJsonObject& after, ReadFn fnRead, WriteFn fnWrite, QUndoCommand* pParent)
    : QUndoCommand(strText, pParent), m_before(before), m_after(after), m_fnRead(std::move(fnRead)), m_fnWrite(std::move(fnWrite)) {}

// 20261101 ZJH 写改后：此刻还是改前那份才写（之后被别处改过的不覆盖）
void LiveCommCommand::redo() {
    if (!m_fnRead || !m_fnWrite || m_fnRead() != m_before) return;   // 20261101 ZJH 没接读写 / 已被别处改过：不动
    m_fnWrite(m_after);   // 20261101 ZJH 换成改后
}

// 20261101 ZJH 写回改前：此刻还是本命令写的那份才写
void LiveCommCommand::undo() {
    if (!m_fnRead || !m_fnWrite || m_fnRead() != m_after) return;    // 20261101 ZJH 没接读写 / 之后又被改过：后写者胜
    m_fnWrite(m_before);  // 20261101 ZJH 换回改前
}

}
