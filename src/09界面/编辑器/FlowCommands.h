#pragma once
// 20260914 ZJH M1-T7（编辑器工程化）：画布草稿的撤销/重做命令层。每条命令包一个 FlowCanvasModel 的写动作，
// redo 做、undo 精确还原——**还原到原来的下标**（节点在 nodes 里的位置、边在 edges 里的位置），不是"再追加一份"：
// Flow::predecessors 按 edges 出现顺序给前驱，几何运算之类的双输入算子靠这个顺序分 A/B，追加到末尾就把 A/B 换了位。
//
// 两种用法：
//   ① 正常：new 出来 pushCommand，QUndoStack::push 会立刻调 redo() 执行；
//   ② 先做后记（bApplied=true 的构造）：画布已经自己调过模型（连线/改名/加节点这些"成不成要试了才知道"的动作，
//      被拒时要立刻给用户一句话，不适合埋在 redo 里），成功后再把结果记进命令，第一次 redo() 跳过不重做。
//      两种用法的 undo/redo 之后完全一致，TestFlowCommands.cpp 对两种都有往返用例。
//
// 命令只碰模型，不碰场景图元：撤销/重做之后由宿主整体 rebuildScene()（自动布局早就是这么走的），少一条平行代码就
// 少一处会走样的地方。命令对象归 QUndoStack 所有，画布 push 之后只在同一语句里读一次结果（如新节点名）
#include "Flow.h"
#include "ParamSet.h"

#include <QHash>   // 20260925 ZJH B2：改名命令带参数快照
#include <QPair>
#include <QString>
#include <QUndoCommand>
#include <QVector>

namespace quartz::ui {

class FlowCanvasModel;

// 20260914 ZJH 加节点。正常用法：redo 调 addNode（名字按显示名去重）。先做后记：strAppliedName 给已经加好的名字。
// 撤销后再重做时用**记下的名字**当显示名去加——那个名字此刻必然空着（刚被 undo 删掉），去重不会改它，
// 于是重做得到的还是同一个名字，后面按名字引用它的命令（连线/改参）不会失配
class AddNodeCommand : public QUndoCommand {
public:
    AddNodeCommand(FlowCanvasModel& model, const QString& strType, const QString& strDisplay, double dX, double dY,
                   const QString& strAppliedName = QString(), QUndoCommand* pParent = nullptr);
    QString nodeName() const { return m_strName; }   // push 之后读：去重后的真实节点名
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strType, m_strDisplay, m_strName;
    double  m_dX, m_dY;
    bool    m_bSkipFirstRedo;
};

// 20260914 ZJH 删节点：redo 先把节点本体、它在 nodes 里的下标、以它为端点的每条边及其下标全部记下，再删；
// undo 按下标原位放回。没有"先做后记"用法——快照必须在删之前拍，画布删图元前先 push 本命令即可
class RemoveNodeCommand : public QUndoCommand {
public:
    RemoveNodeCommand(FlowCanvasModel& model, const QString& strName, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString                               m_strName;
    vision::FlowNode                      m_node;
    int                                   m_nIndex = -1;
    QVector<QPair<vision::FlowEdge, int>> m_vecEdges;   // 边 + 它原来在 edges 里的下标（升序）
    QHash<QString, QString>               m_mapLiveErased;   // 20260926 ZJH P3 复查 R11：删节点时被擦掉的「方案名→现名」条目，撤销时放回
    int                                   m_nAppliedGen = 0;   // 20260926 ZJH P3 复查 R13：拍照时的应用世代，放回前核对
    bool                                  m_bSnapshot = false;
};

// 20260914 ZJH 移节点。bApplied：画布拖动期间已经逐像素调过 moveNode，松手时记一条（一次拖动 = 一步撤销）
class MoveNodeCommand : public QUndoCommand {
public:
    MoveNodeCommand(FlowCanvasModel& model, const QString& strName, double dFromX, double dFromY, double dToX, double dToY,
                    bool bApplied = false, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strName;
    double  m_dFromX, m_dFromY, m_dToX, m_dToY;
    bool    m_bSkipFirstRedo;
};

// 20260914 ZJH 连线。bApplied：画布已经 connect 成功（被拒时它当场提示、不会 push）。重做时若 connect 再次
// 被拒（理论上不会——撤销/重做严格倒放，但防御）就把本命令标记为过期，栈会把它扔掉而不是留一条假的
class ConnectCommand : public QUndoCommand {
public:
    ConnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, bool bApplied = false, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strFrom, m_strTo;
    bool    m_bSkipFirstRedo;
};

// 20260914 ZJH 断线：redo 记下这条边的下标再删，undo 原位放回
class DisconnectCommand : public QUndoCommand {
public:
    DisconnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strFrom, m_strTo;
    int     m_nIndex = -1;
};

// 20260914 ZJH 改名。bApplied：画布已经 renameNode 成功（重名/空名它当场提示）
class RenameNodeCommand : public QUndoCommand {
public:
    // 20260925 ZJH B2：snapBefore = 改名**之前**全部节点的参数（改名会改写别的节点里对它的引用）。
    // 撤销时整份还原它，不做反向改写：反向改写会把原本就悬空、恰好叫新名字的引用也改成旧名
    RenameNodeCommand(FlowCanvasModel& model, const QString& strOld, const QString& strNew, bool bApplied = false,
                      const QHash<QString, abi::ParamSet>& snapBefore = {}, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strOld, m_strNew;
    bool    m_bSkipFirstRedo;
    QHash<QString, abi::ParamSet> m_snapBefore;   // 20260925 ZJH B2：空 = 老调用方没给，撤销退回反向改名（旧行为）
};

// 20260914 ZJH 改参（画布「粘贴参数」）：redo 先把目标节点**整份**旧参数拍下再逐键覆盖；undo 整份赋回——
// 逐键覆盖可能带进目标原本没有的键，逐键还原就把它们留下了，整份赋回才是"回到之前"
class SetParamsCommand : public QUndoCommand {
public:
    SetParamsCommand(FlowCanvasModel& model, const QString& strName, const abi::ParamSet& params, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString       m_strName;
    abi::ParamSet m_params, m_old;
    bool          m_bSnapshot = false;
};

// 20260918 ZJH P1「连线即数据」：把某个节点的「输入图键」改成 strKey，可撤销。
// 连线命令会把它挂成**子命令**（QUndoCommand 的 parent 机制）——一次撤销同时收回连线与它引起的绑定，
// 用户点一次 Ctrl+Z 得到的是"回到连线之前"，而不是"线断了但参数还指着上游"这种半截状态
class SetImageInputCommand : public QUndoCommand {
public:
    SetImageInputCommand(FlowCanvasModel& model, const QString& strName, const QString& strKey, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strName, m_strKey, m_strOld;
    bool    m_bSnapshot = false;
};

// 20260918 ZJH 停用/启用一个节点（用户 09-18 的勾选框）。与 SetParamsCommand 同款的"先拍后写"：
// redo 记下旧值再写新值，undo 写回旧值。为什么要进撤销栈——勾掉一个节点会让整条流程的结果变样，
// 用户误勾之后按 Ctrl+Z 是最自然的反应，也与画布上别的动作（连线/删除/改名）一致
class SetNodeEnabledCommand : public QUndoCommand {
public:
    SetNodeEnabledCommand(FlowCanvasModel& model, const QString& strName, bool bEnabled, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    FlowCanvasModel& m_model;
    QString m_strName;
    bool    m_bEnabled;
    bool    m_bOld = true;
    bool    m_bSnapshot = false;
};

// 20260914 ZJH 自动布局：redo 先记全部节点坐标再排；undo 逐个挪回
class AutoLayoutCommand : public QUndoCommand {
public:
    explicit AutoLayoutCommand(FlowCanvasModel& model, QUndoCommand* pParent = nullptr);
    void redo() override;
    void undo() override;
private:
    struct Pos { QString strName; double dX, dY; };
    FlowCanvasModel& m_model;
    QVector<Pos>     m_vecBefore;
    bool             m_bSnapshot = false;
};

}
