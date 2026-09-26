// 20260914 ZJH M1-T7：画布草稿的撤销/重做命令（见 FlowCommands.h 头注）
#include "FlowCommands.h"
#include "FlowCanvasModel.h"

namespace quartz::ui {

// ---------------------------------------------------------------- 加节点
AddNodeCommand::AddNodeCommand(FlowCanvasModel& model, const QString& strType, const QString& strDisplay, double dX, double dY,
                               const QString& strAppliedName, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strType(strType), m_strDisplay(strDisplay), m_strName(strAppliedName),
      m_dX(dX), m_dY(dY), m_bSkipFirstRedo(!strAppliedName.isEmpty()) {
    setText(QStringLiteral("添加「%1」").arg(strAppliedName.isEmpty() ? strDisplay : strAppliedName));
}
void AddNodeCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }   // 先做后记：画布已经加过了
    // 第一次：按显示名去重；撤销后重做：按记下的名字加（此刻它空着，去重不会改它）
    m_strName = m_model.addNode(m_strType, m_strName.isEmpty() ? m_strDisplay : m_strName, m_dX, m_dY);
    setText(QStringLiteral("添加「%1」").arg(m_strName));
}
void AddNodeCommand::undo() {
    m_model.removeNode(m_strName);   // 刚加的节点还没有边（连线是别的命令，会先被撤销）
}

// ---------------------------------------------------------------- 删节点
RemoveNodeCommand::RemoveNodeCommand(FlowCanvasModel& model, const QString& strName, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName) {
    setText(QStringLiteral("删除「%1」").arg(strName));
}
void RemoveNodeCommand::redo() {
    if (!m_bSnapshot) {
        // 20260914 ZJH 快照只拍一次（第一次 redo）：之后 undo/redo 交替，节点内容不会变
        const vision::Flow& flow = m_model.flow();
        m_nIndex = m_model.nodeIndex(m_strName);
        if (m_nIndex < 0) { setObsolete(true); return; }   // 节点不在：命令作废，栈会丢掉它
        m_node = flow.nodes[m_nIndex];
        for (int i = 0; i < flow.edges.size(); ++i) {
            const vision::FlowEdge& e = flow.edges[i];
            if (e.strFrom == m_strName || e.strTo == m_strName) m_vecEdges.push_back({e, i});
        }
        m_mapLiveErased = m_model.liveMappingsOf(m_strName);   // 20260926 ZJH P3 复查 R11：removeNode 会擦掉它们
        m_nAppliedGen = m_model.appliedGen();                   // 20260926 ZJH P3 复查 R13：跨过一次应用就不再放回
        m_bSnapshot = true;
    }
    m_model.removeNode(m_strName);
}
void RemoveNodeCommand::undo() {
    m_model.restoreNode(m_node, m_nIndex, m_vecEdges);
    m_model.restoreLiveMappings(m_mapLiveErased, m_nAppliedGen);   // 20260926 ZJH P3 复查 R11/R13：节点回来了，它「在方案里叫什么」也得回来（同一基线内）
}

// ---------------------------------------------------------------- 移节点
MoveNodeCommand::MoveNodeCommand(FlowCanvasModel& model, const QString& strName, double dFromX, double dFromY, double dToX, double dToY,
                                 bool bApplied, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_dFromX(dFromX), m_dFromY(dFromY), m_dToX(dToX), m_dToY(dToY),
      m_bSkipFirstRedo(bApplied) {
    setText(QStringLiteral("移动「%1」").arg(strName));
}
void MoveNodeCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }
    m_model.moveNode(m_strName, m_dToX, m_dToY);
}
void MoveNodeCommand::undo() {
    m_model.moveNode(m_strName, m_dFromX, m_dFromY);
}

// ---------------------------------------------------------------- 连线
ConnectCommand::ConnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, bool bApplied, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strFrom(strFrom), m_strTo(strTo), m_bSkipFirstRedo(bApplied) {
    setText(QStringLiteral("连线 %1 → %2").arg(strFrom, strTo));
}
void ConnectCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }
    QString strErr;
    if (!m_model.connect(m_strFrom, m_strTo, &strErr)) setObsolete(true);   // 防御：重做被拒就作废，不留一条假命令
}
void ConnectCommand::undo() {
    m_model.disconnect(m_strFrom, m_strTo);   // 刚连的边必在末尾，断掉即回到原状（下标不变）
}

// ---------------------------------------------------------------- 断线
DisconnectCommand::DisconnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strFrom(strFrom), m_strTo(strTo) {
    setText(QStringLiteral("断开 %1 → %2").arg(strFrom, strTo));
}
void DisconnectCommand::redo() {
    if (m_nIndex < 0) m_nIndex = m_model.edgeIndex(m_strFrom, m_strTo);   // 第一次记下标；之后交替时下标不变
    if (m_nIndex < 0) { setObsolete(true); return; }
    m_model.disconnect(m_strFrom, m_strTo);
}
void DisconnectCommand::undo() {
    m_model.restoreEdge(vision::FlowEdge{m_strFrom, m_strTo}, m_nIndex);
}

// ---------------------------------------------------------------- 改名
RenameNodeCommand::RenameNodeCommand(FlowCanvasModel& model, const QString& strOld, const QString& strNew, bool bApplied,
                                     const QHash<QString, abi::ParamSet>& snapBefore, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strOld(strOld), m_strNew(strNew), m_bSkipFirstRedo(bApplied), m_snapBefore(snapBefore) {
    setText(QStringLiteral("重命名「%1」→「%2」").arg(strOld, strNew));
}
void RenameNodeCommand::redo() {
    if (m_bSkipFirstRedo) { m_bSkipFirstRedo = false; return; }
    QString strErr;
    if (!m_model.renameNode(m_strOld, m_strNew, &strErr)) setObsolete(true);
}
void RenameNodeCommand::undo() {
    QString strErr;
    if (m_snapBefore.isEmpty()) {
        m_model.renameNode(m_strNew, m_strOld, &strErr);   // 没有快照：反向改名（连带反向改写引用）
        return;
    }
    // 20260925 ZJH B2：名字与连线改回去，参数整份还原成改名之前那一刻——"撤销"就是回到之前，不是再做一次反向改写
    m_model.renameNode(m_strNew, m_strOld, &strErr, false);
    m_model.restoreParamsSnapshot(m_snapBefore);
}

// ---------------------------------------------------------------- 改参
SetParamsCommand::SetParamsCommand(FlowCanvasModel& model, const QString& strName, const abi::ParamSet& params, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_params(params) {
    setText(QStringLiteral("粘贴参数到「%1」").arg(strName));
}
void SetParamsCommand::redo() {
    if (!m_bSnapshot) {
        const vision::FlowNode* pNode = m_model.flow().node(m_strName);
        if (!pNode) { setObsolete(true); return; }
        m_old = pNode->params;   // 整份旧参数
        m_bSnapshot = true;
    }
    m_model.setNodeParams(m_strName, m_params);
}
void SetParamsCommand::undo() {
    m_model.restoreNodeParams(m_strName, m_old);
}

// ---------------------------------------------------------------- 输入图键（20260918 P1「连线即数据」）
SetImageInputCommand::SetImageInputCommand(FlowCanvasModel& model, const QString& strName, const QString& strKey, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_strKey(strKey) {
    setText(QStringLiteral("「%1」读图改为 %2").arg(strName, strKey));
}
void SetImageInputCommand::redo() {
    if (!m_bSnapshot) {
        m_strOld = m_model.imageInputOf(m_strName);   // 旧值可能是空串（老方案没这个键），照样要记
        m_bSnapshot = true;
    }
    m_model.setImageInput(m_strName, m_strKey);
}
void SetImageInputCommand::undo() {
    m_model.setImageInput(m_strName, m_strOld);
}

// ---------------------------------------------------------------- 停用/启用（20260918 用户 09-18 勾选框）
SetNodeEnabledCommand::SetNodeEnabledCommand(FlowCanvasModel& model, const QString& strName, bool bEnabled, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model), m_strName(strName), m_bEnabled(bEnabled) {
    setText(bEnabled ? QStringLiteral("启用「%1」").arg(strName) : QStringLiteral("停用「%1」").arg(strName));
}
void SetNodeEnabledCommand::redo() {
    if (!m_bSnapshot) {
        const vision::FlowNode* pNode = m_model.flow().node(m_strName);
        if (!pNode) { setObsolete(true); return; }   // 节点已经不在了：这条命令作废，不留一条永远失败的记录
        m_bOld = pNode->bEnabled;
        m_bSnapshot = true;
    }
    m_model.setNodeEnabled(m_strName, m_bEnabled);
}
void SetNodeEnabledCommand::undo() {
    m_model.setNodeEnabled(m_strName, m_bOld);
}

// ---------------------------------------------------------------- 自动布局
AutoLayoutCommand::AutoLayoutCommand(FlowCanvasModel& model, QUndoCommand* pParent)
    : QUndoCommand(pParent), m_model(model) {
    setText(QStringLiteral("自动布局"));
}
void AutoLayoutCommand::redo() {
    if (!m_bSnapshot) {
        for (const vision::FlowNode& n : m_model.flow().nodes) m_vecBefore.push_back({n.strName, n.dPosX, n.dPosY});
        m_bSnapshot = true;
    }
    m_model.autoLayout();
}
void AutoLayoutCommand::undo() {
    for (const Pos& p : m_vecBefore) m_model.moveNode(p.strName, p.dX, p.dY);
}

}
