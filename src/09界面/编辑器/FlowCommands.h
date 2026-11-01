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
#include "ExposeTypes.h"  // 20261015 ZJH Q13c-T3：LiveExposesCommand 的一组开放项
#include "Flow.h"
#include "FlowGroups.h"   // 20261011 ZJH Q2d：群组命令
#include "ParamSet.h"
#include <QJsonObject>   // 20261101 ZJH P2-2：LiveCommCommand 的 comm 段

#include <QHash>   // 20260925 ZJH B2：改名命令带参数快照
#include <QPair>
#include <QStringList>
#include <QVariant>
#include <functional>   // 20260926 ZJH D1-A2：LiveParamsCommand 的读写函数
#include <QString>
#include <QUndoCommand>
#include <QVector>

namespace quartz::ui {

class FlowCanvasModel;  // 20261031 ZJH 前置声明，命令只持引用

// 20260914 ZJH 加节点。正常用法：redo 调 addNode（名字按显示名去重）。先做后记：strAppliedName 给已经加好的名字。
// 撤销后再重做时用**记下的名字**当显示名去加——那个名字此刻必然空着（刚被 undo 删掉），去重不会改它，
// 于是重做得到的还是同一个名字，后面按名字引用它的命令（连线/改参）不会失配
class AddNodeCommand : public QUndoCommand {
public:
    // 20261031 ZJH model 是要改的画布模型，strDisplay 是显示名，strAppliedName 非空表示先做后记
    AddNodeCommand(FlowCanvasModel& model, const QString& strType, const QString& strDisplay, double dX, double dY,
                   const QString& strAppliedName = QString(), QUndoCommand* pParent = nullptr);
    QString nodeName() const { return m_strName; }   // push 之后读：去重后的真实节点名
    void redo() override;  // 20261031 ZJH 执行：先做后记的第一次跳过，否则加节点
    void undo() override;  // 20261031 ZJH 撤销：删掉加的节点
private:
    FlowCanvasModel& m_model;  // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strType, m_strDisplay, m_strName;  // 20261031 ZJH 算子类型、显示名、真实节点名
    double  m_dX, m_dY;        // 20261031 ZJH 落点坐标
    bool    m_bSkipFirstRedo;  // 20261031 ZJH 先做后记时第一次 redo 跳过
};

// 20260914 ZJH 删节点：redo 先把节点本体、它在 nodes 里的下标、以它为端点的每条边及其下标全部记下，再删；
// undo 按下标原位放回。没有"先做后记"用法——快照必须在删之前拍，画布删图元前先 push 本命令即可
class RemoveNodeCommand : public QUndoCommand {
public:
    // 20261031 ZJH strName 是要删的节点名
    RemoveNodeCommand(FlowCanvasModel& model, const QString& strName, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：拍快照后删
    void undo() override;  // 20261031 ZJH 撤销：按原下标放回
private:
    QVector<vision::FlowGroup> m_vecGroupsBefore;   // 20261011 ZJH Q2d：删之前的群组（撤销整份放回）
    FlowCanvasModel& m_model;                       // 20261031 ZJH 要改的画布模型（不持有）
    QString                               m_strName;    // 20261031 ZJH 要删的节点名
    vision::FlowNode                      m_node;       // 20261031 ZJH 删之前的节点本体（有效值）
    int                                   m_nIndex = -1;     // 20261031 ZJH 节点原下标，-1 表示没拍过
    QVector<QPair<vision::FlowEdge, int>> m_vecEdges;   // 边 + 它原来在 edges 里的下标（升序）
    QHash<QString, QString>               m_mapLiveErased;   // 20260926 ZJH P3 复查 R11：删节点时被擦掉的「方案名→现名」条目，撤销时放回
    int                                   m_nAppliedGen = 0;   // 20260926 ZJH P3 复查 R13：拍照时的应用世代，放回前核对
    bool                                  m_bSnapshot = false;  // 20261031 ZJH 快照是否已拍（只拍一次）
    // 20260926 ZJH D1-A1：每次 redo 时它的输入图登记与被方案侧撤销的次数。撤销删除（同世代）时放回登记，
    // 但删着的这段时间方案侧改过它的输入图键就不放（后写者胜）
    bool                                  m_bImagePending = false;
    int                                   m_nImageDropSeq = 0;  // 20261031 ZJH 每次 redo 时被方案侧撤销登记的次数
    int                                   m_nGenAtRedo = 0;     // 20261031 ZJH 每次 redo 时的应用世代
};

// 20260914 ZJH 移节点。bApplied：画布拖动期间已经逐像素调过 moveNode，松手时记一条（一次拖动 = 一步撤销）
class MoveNodeCommand : public QUndoCommand {
public:
    // 20261031 ZJH 起点与终点坐标，bApplied 表示拖动时已经移过
    MoveNodeCommand(FlowCanvasModel& model, const QString& strName, double dFromX, double dFromY, double dToX, double dToY,
                    bool bApplied = false, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：移到终点
    void undo() override;  // 20261031 ZJH 撤销：挪回起点
private:
    FlowCanvasModel& m_model;  // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strName;         // 20261031 ZJH 被移动的节点名
    double  m_dFromX, m_dFromY, m_dToX, m_dToY;  // 20261031 ZJH 拖动前后的坐标
    bool    m_bSkipFirstRedo;                    // 20261031 ZJH 先做后记时第一次 redo 跳过
};

// 20260914 ZJH 连线。bApplied：画布已经 connect 成功（被拒时它当场提示、不会 push）。重做时若 connect 再次
// 被拒（理论上不会——撤销/重做严格倒放，但防御）就把本命令标记为过期，栈会把它扔掉而不是留一条假的
class ConnectCommand : public QUndoCommand {
public:
    // 20261031 ZJH strFrom 到 strTo 的连线，bApplied 表示画布已经连过
    ConnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, bool bApplied = false, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：连线，被拒就作废
    void undo() override;  // 20261031 ZJH 撤销：断开，还有人在读就不拆
    // 20261011 ZJH Q2b 评审 I6：撤销时问一句「这条边还有人在读吗」——还在读（连接之后别处又把参数改成读同一个源）就不拆，
    // 否则下一次同步会把一个没有连线的引用写进方案。不设 = 照旧一律拆
    void setKeepOnUndo(std::function<bool()> fn) { m_fnKeepOnUndo = std::move(fn); }
    // 20261011 ZJH Q2d：连上之后这条边的分支标记（空 = 普通边；默认支只能从条件连出）——粘贴默认支、在条件工具上加默认支用
    void setBranch(const QString& strBranch) { m_strBranch = strBranch; }
private:
    FlowCanvasModel& m_model;               // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strFrom, m_strTo;             // 20261031 ZJH 连线起点与终点
    QString m_strBranch;                    // 20261011 ZJH Q2d：分支标记
    bool    m_bSkipFirstRedo;               // 20261031 ZJH 先做后记时第一次 redo 跳过
    std::function<bool()> m_fnKeepOnUndo;   // 20261011 ZJH Q2b 评审 I6：见 setKeepOnUndo
    bool    m_bKept = false;                // 20261011 ZJH 上一次撤销没拆（重做时不用再连）
};

// 20260914 ZJH 断线：redo 记下这条边的下标再删，undo 原位放回
class DisconnectCommand : public QUndoCommand {
public:
    // 20261031 ZJH 要断开的连线起点与终点
    DisconnectCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：记下标与整条边再断
    void undo() override;  // 20261031 ZJH 撤销：原下标放回
private:
    FlowCanvasModel& m_model;  // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strFrom, m_strTo;  // 20261031 ZJH 连线起点与终点
    int     m_nIndex = -1;     // 20261031 ZJH 边原下标，-1 表示还没记
    vision::FlowEdge m_edge;   // 20261011 ZJH Q2d：删之前的整条边（带分支标记）——撤销原样放回，不能只用两个端点重建（默认支会变回条件支）
};

// 20261011 ZJH Q2d：整份换群组（组合 / 取消组合 / 改群组名），一步可撤销
class SetGroupsCommand : public QUndoCommand {
public:
    // 20261031 ZJH vecAfter 是换成的群组表，strText 是撤销栈里的说法
    SetGroupsCommand(FlowCanvasModel& model, const QVector<vision::FlowGroup>& vecAfter, const QString& strText, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：拍旧群组表再换新
    void undo() override;  // 20261031 ZJH 撤销：整份放回旧群组表
private:
    FlowCanvasModel& m_model;                 // 20261031 ZJH 要改的画布模型（不持有）
    QVector<vision::FlowGroup> m_vecAfter;    // 换成的
    QVector<vision::FlowGroup> m_vecBefore;   // 换之前的（redo 现取）
};

// 20261011 ZJH Q2d：原位改一条边的分支标记（条件支 ⇄ 默认支），一步可撤销
class SetEdgeBranchCommand : public QUndoCommand {
public:
    // 20261031 ZJH 把 strFrom 到 strTo 那条边的标记改成 strBranch，空串 = 普通边（从条件节点连出的就是条件支）
    SetEdgeBranchCommand(FlowCanvasModel& model, const QString& strFrom, const QString& strTo, const QString& strBranch, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：取旧标记再改，改不成就作废
    void undo() override;  // 20261031 ZJH 撤销：真改过才还原
private:
    FlowCanvasModel& m_model;  // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strFrom, m_strTo;  // 20261031 ZJH 这条边的起点与终点
    QString m_strBranch;      // 改成的标记
    QString m_strOld;         // 改之前的标记（redo 现取）
    bool    m_bDone = false;  // 这一次 redo 真改了（undo 才还原）
};

// 20260927 ZJH P4-R2：原位换一条边（清单上移 / 下移用）：旧边在哪个下标，新边就放在哪个下标。
// 为什么不用「断线 + 连线」：连线追加到边表末尾，换位后汇合节点的**首前驱**就变了——而首前驱不只决定连线绑定时
// 沿哪条链继承输入图，运行时位姿基准也沿首前驱链继承（换位把不相干旁支变成首前驱，下游悄悄改读旁支的图 / 位姿）
class ReplaceEdgeCommand : public QUndoCommand {
public:
    // 20261031 ZJH 用新边原位替换旧边
    ReplaceEdgeCommand(FlowCanvasModel& model, const vision::FlowEdge& edgeOld, const vision::FlowEdge& edgeNew, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：删旧边，新边放到同一下标
    void undo() override;  // 20261031 ZJH 撤销：删新边，旧边放回原下标
private:
    FlowCanvasModel&  m_model;         // 20261031 ZJH 要改的画布模型（不持有）
    vision::FlowEdge  m_edgeOld, m_edgeNew;  // 20261031 ZJH 被替换的旧边与换上的新边
    int               m_nIndex = -1;   // 旧边所在下标（每次 redo 现取；-1 = 这一次 redo 什么都没做，undo 也不动）
};

// 20260914 ZJH 改名。bApplied：画布已经 renameNode 成功（重名/空名它当场提示）
class RenameNodeCommand : public QUndoCommand {
public:
    // 20260925 ZJH B2：snapBefore = 改名**之前**全部节点的参数（改名会改写别的节点里对它的引用）。
    // 撤销时整份还原它，不做反向改写：反向改写会把原本就悬空、恰好叫新名字的引用也改成旧名
    RenameNodeCommand(FlowCanvasModel& model, const QString& strOld, const QString& strNew, bool bApplied = false,
                      const QHash<QString, abi::ParamSet>& snapBefore = {}, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：重拍快照后改名，被拒作废
    void undo() override;  // 20261031 ZJH 撤销：改回旧名并还原参数快照
private:
    FlowCanvasModel& m_model;                     // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strOld, m_strNew;                   // 20261031 ZJH 改名前后的名字
    bool    m_bSkipFirstRedo;                     // 20261031 ZJH 先做后记时第一次 redo 跳过
    QHash<QString, abi::ParamSet> m_snapBefore;   // 20260925 ZJH B2：空 = 老调用方没给，撤销退回反向改名（旧行为）
    // 20260926 ZJH D1-R1：改名那一刻的应用世代。撤销时世代变了（中间应用过），整份快照是装载时的旧草稿值，会冲掉跨世代撤销刚写回
    // 并登记的输入图键——那时登记着的节点保留当前输入图键（按改名反向换回旧名），别的照旧整份还原
    int     m_nGenAtRedo = 0;
};

// 20260914 ZJH 改参（画布「粘贴参数」）：redo 先把目标节点**整份**旧参数拍下再逐键覆盖；undo 整份赋回——
// 逐键覆盖可能带进目标原本没有的键，逐键还原就把它们留下了，整份赋回才是"回到之前"
class SetParamsCommand : public QUndoCommand {
public:
    // 20261031 ZJH strName 是目标节点，params 是要逐键覆盖进去的参数
    SetParamsCommand(FlowCanvasModel& model, const QString& strName, const abi::ParamSet& params, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：第一次拍整份旧参数，再逐键覆盖
    void undo() override;  // 20261031 ZJH 撤销：整份赋回旧参数
private:
    FlowCanvasModel& m_model;  // 20261031 ZJH 要改的画布模型（不持有）
    QString       m_strName;   // 20261031 ZJH 目标节点名
    abi::ParamSet m_params, m_old;  // 20261031 ZJH 要写的参数与写之前的整份旧参数
    bool          m_bSnapshot = false;  // 20261031 ZJH 旧参数是否已拍（只拍一次）
};

// 20260918 ZJH P1「连线即数据」：把某个节点的「输入图键」改成 strKey，可撤销。
// 连线命令会把它挂成**子命令**（QUndoCommand 的 parent 机制）——一次撤销同时收回连线与它引起的绑定，
// 用户点一次 Ctrl+Z 得到的是"回到连线之前"，而不是"线断了但参数还指着上游"这种半截状态
// 20260926 ZJH D1-A1：写草稿的同时登记「画布待应用」（见 FlowCanvasModel::markImagePending），应用 / 试跑时才盖得过方案值。
// 撤销分两种：
//   · 同一应用世代：草稿原值与登记原样还原；只是原先登记着、而这期间被方案侧撤销过（dropImagePending）的，不复活——面板后写胜
//   · 跨过一次应用（方案里已经是本命令写的值）：只在此刻有效值**仍是本命令写的**时，才把旧有效值写回草稿并登记；
//     应用之后又被面板改过就不动。旧有效值为 invalid（原先没有这个键）时不写空串，只什么都不做
// varEffOld：本命令之前的**有效值**，由调用方在宏外算好传进来——删节点宏里映射会先被兄弟命令擦掉，在 redo 里现算会拿到方案名
class SetImageInputCommand : public QUndoCommand {
public:
    // 20261031 ZJH strName 是目标节点，strKey 是新的输入图键，varEffOld 见上方说明
    SetImageInputCommand(FlowCanvasModel& model, const QString& strName, const QString& strKey,
                         const QVariant& varEffOld = QVariant(), QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：重拍改前状态，写草稿并登记
    void undo() override;  // 20261031 ZJH 撤销：按是否跨过应用分两种还原
private:
    FlowCanvasModel& m_model;          // 20261031 ZJH 要改的画布模型（不持有）
    QString  m_strName, m_strKey;      // 20261031 ZJH 目标节点名与新的输入图键
    QVariant m_varEffOld;              // 本命令之前的有效值（跨世代撤销用）
    QVariant m_varDraftBefore;         // 每次 redo 前草稿里的原值（同世代撤销用；invalid = 没有这个键）
    bool     m_bPendingBefore = false;  // 每次 redo 前是否已登记
    int      m_nDropSeqAtRedo = 0;     // 每次 redo 时它被方案侧撤销过几次
    int      m_nGenAtRedo = 0;         // 每次 redo 时的应用世代
};

// 20260918 ZJH 停用/启用一个节点（用户 09-18 的勾选框）。与 SetParamsCommand 同款的"先拍后写"：
// redo 记下旧值再写新值，undo 写回旧值。为什么要进撤销栈——勾掉一个节点会让整条流程的结果变样，
// 用户误勾之后按 Ctrl+Z 是最自然的反应，也与画布上别的动作（连线/删除/改名）一致
class SetNodeEnabledCommand : public QUndoCommand {
public:
    // 20261031 ZJH bEnabled 为真是启用、为假是停用
    SetNodeEnabledCommand(FlowCanvasModel& model, const QString& strName, bool bEnabled, QUndoCommand* pParent = nullptr);
    void redo() override;  // 20261031 ZJH 执行：第一次拍旧值再写
    void undo() override;  // 20261031 ZJH 撤销：写回旧值
private:
    FlowCanvasModel& m_model;  // 20261031 ZJH 要改的画布模型（不持有）
    QString m_strName;         // 20261031 ZJH 目标节点名
    bool    m_bEnabled;        // 20261031 ZJH 要写成的启用标志
    bool    m_bOld = true;     // 20261031 ZJH 写之前的启用标志
    bool    m_bSnapshot = false;  // 20261031 ZJH 旧值是否已拍（只拍一次）
};

// 20260914 ZJH 自动布局：redo 先记全部节点坐标再排；undo 逐个挪回
class AutoLayoutCommand : public QUndoCommand {
public:
    explicit AutoLayoutCommand(FlowCanvasModel& model, QUndoCommand* pParent = nullptr);  // 20261031 ZJH 只记模型，坐标在第一次 redo 时拍
    void redo() override;  // 20261031 ZJH 执行：第一次记坐标再自动布局
    void undo() override;  // 20261031 ZJH 撤销：逐个挪回原坐标
private:
    struct Pos { QString strName; double dX, dY; };  // 20261031 ZJH 一个节点的名字与布局前坐标
    FlowCanvasModel& m_model;                        // 20261031 ZJH 要改的画布模型（不持有）
    QVector<Pos>     m_vecBefore;                    // 20261031 ZJH 布局前全部节点的坐标
    bool             m_bSnapshot = false;            // 20261031 ZJH 坐标是否已拍（只拍一次）
};

// 20260926 ZJH D1-A2（用户 09-26 选定方案 A）：把参数粘到**已应用**的节点上——直写方案，与属性面板同一口径（逐键 setParam：
// 校验 / 钳位、热更新、审计），但进画布撤销栈。本命令不认识方案：读写都经宿主给的两个函数（宿主每次现找节点，改名之后也对）。
//   · redo：逐键写，被拒的键等别的写完再试（先写新下限可能大于还没写的旧上限，跨键约束会拒），直到一轮没有进展；
//           写成的键记下写之前的值与写之后方案里实际的值（钳位后的）
//   · undo：只还原**此刻方案值仍等于本命令写进去的**那些键——之后被面板 / 设置窗口改过的，后写者胜，不动；
//           写之前方案里没有这个键的，无从「删键」，也不动
//   · 20260927 ZJH D1-R5：redo 先问宿主给的核验函数（重做 = 再粘一次，粘贴的规则照样要过：此刻目标读的上游与复制来源相同）。
//           不过就一个键都不写、记下原因（refusedReason），撤销也就无可还原；命令留在栈里，撤销后再重做会重新核
class LiveParamsCommand : public QUndoCommand {
public:
    using ReadFn  = std::function<QVariant(const QString& strKey)>;   // 方案里此刻的值；没有这个键 → invalid
    using WriteFn = std::function<bool(const QString& strKey, const QVariant& value, QString* pErr)>;   // 经 Solution::setParam
    using GuardFn = std::function<QString()>;   // 20260927 ZJH D1-R5：此刻还能粘吗；空串 = 能，否则是不能的原因
    // 20261031 ZJH strNode 只用于撤销栈说法，读写都经宿主给的两个函数
    LiveParamsCommand(const QString& strNode, const abi::ParamSet& params, ReadFn fnRead, WriteFn fnWrite,
                      QUndoCommand* pParent = nullptr);
    void setGuard(GuardFn fnGuard) { m_fnGuard = std::move(fnGuard); }   // 20260927 ZJH D1-R5：不设 = 不核（用例、将来别的宿主）
    // 20261012 ZJH Q5 评审 B-4：多键一次写（整批校验、一个不过一个字不写、工位只热更新一次）。设了且一次要写两个键以上时 redo / undo 都走它；
    // 不设（粘贴参数、单键）照旧逐键多轮写
    using WriteBatchFn = std::function<bool(const QVariantMap& values, QString* pErr)>;
    void setBatchWrite(WriteBatchFn fn) { m_fnWriteBatch = std::move(fn); }  // 20261031 ZJH 宿主注入整批写函数，不设就逐键多轮写
    void redo() override;  // 20261031 ZJH 执行：核验后写进方案，记写前写后的值
    void undo() override;  // 20261031 ZJH 撤销：只还原仍是本命令写的那些键
    QStringList writtenKeys() const { return m_lstWritten; }    // 最近一次 redo 写成的键
    QStringList failedLines() const { return m_lstFailed; }     // 最近一次 redo 被拒的「键：原因」
    QString     refusedReason() const { return m_strRefused; }  // 20260927 ZJH D1-R5：最近一次 redo 被核验拦下的原因；空 = 没拦
private:
    // 多轮写：被拒的键下一轮再试，直到全部写成或一轮没有进展。返回写成的键，pFailed 收被拒的「键：原因」
    QStringList writeRounds(const QVector<QPair<QString, QVariant>>& vecItems, QStringList* pFailed) const;
    abi::ParamSet            m_params;      // 20261031 ZJH 要粘贴的参数
    ReadFn                   m_fnRead;      // 20261031 ZJH 读方案此刻值的函数
    WriteFn                  m_fnWrite;     // 20261031 ZJH 逐键写方案的函数
    GuardFn                  m_fnGuard;     // 20260927 ZJH D1-R5：每次 redo 先核
    WriteBatchFn             m_fnWriteBatch;   // 20261012 ZJH Q5 评审 B-4：整批写（可空）
    bool writeBatch(const QVector<QPair<QString, QVariant>>& vecItems, QStringList* pWritten, QStringList* pFailed) const;   // 20261012 ZJH 整批写一次
    QString                  m_strRefused;  // 20260927 ZJH D1-R5：最近一次 redo 被拦的原因
    QHash<QString, QVariant> m_mapBefore;   // 写之前方案里的值
    QHash<QString, QVariant> m_mapStored;   // 写之后方案里实际的值（钳位后）
    QStringList              m_lstWritten, m_lstFailed;  // 20261031 ZJH 最近一次 redo 写成的键与被拒的「键：原因」
};

// 20261015 ZJH Q13c-T3（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R8，ADR 0029 第 6 条）：改一个**已进方案**的节点的开放标记——
// 开放 / 取消开放 / 改名 / 改位号 / 删除都归成「这个节点的一组开放项整体换成新的一组」。直写方案（宿主给的写函数走 Solution::setNodeExposes：
// 核对、置脏、审计、热换运行器清单），但进画布撤销栈——画布草稿不写已有节点的附加键（应用时取方案的），所以不能当草稿命令。
// 本命令不认识方案：读写都经宿主给的两个函数（宿主每次按草稿名现找方案节点，改名之后也对）。
//   · redo：先读此刻的一组记下（撤销要写回它），再写新的一组；被拒记下原因（refusedReason），一个字都没写，撤销也就无可还原
//   · undo：只在「此刻方案里的一组仍等于本命令写进去的」时写回——之后被面板 / 别处改过的，后写者胜，不动；
//           写回被拒（撤销时那个名字 / 位号已被别的节点占了）就留在原样：不能为了撤销去写一组核对不过的
class LiveExposesCommand : public QUndoCommand {
public:
    using ReadFn  = std::function<QVector<vision::ExposeItem>()>;   // 方案里此刻这个节点的一组（节点不在 = 空组）
    using WriteFn = std::function<bool(const QVector<vision::ExposeItem>& vecItems, QString* pErr)>;   // 经 Solution::setNodeExposes
    LiveExposesCommand(const QString& strText, const QVector<vision::ExposeItem>& vecAfter, ReadFn fnRead, WriteFn fnWrite,  // 20261015 ZJH strText = 撤销栈里的说法；vecAfter = 要整组写的开放项
                       QUndoCommand* pParent = nullptr);  // 20261015 ZJH 可挂在宏命令下
    void redo() override;  // 20261015 ZJH 重拍改前一组、写新的一组；被拒记原因
    void undo() override;  // 20261015 ZJH 方案仍是本命令写的那组才写回改前一组
    QString refusedReason() const { return m_strRefused; }       // 最近一次 redo 被拒的原因；空 = 写成了
    QString undoRefusedReason() const { return m_strUndoRefused; }   // 最近一次 undo 没写回的原因；空 = 写回了或无须写回
private:
    QVector<vision::ExposeItem> m_vecAfter;    // 要写的一组
    QVector<vision::ExposeItem> m_vecBefore;   // 写之前方案里的一组（每次 redo 重拍）
    QVector<vision::ExposeItem> m_vecStored;   // 写之后方案里实际的一组（名字去了首尾空白）
    ReadFn                      m_fnRead;      // 读
    WriteFn                     m_fnWrite;     // 写
    QString                     m_strRefused;  // 最近一次 redo 被拒的原因
    QString                     m_strUndoRefused;   // 最近一次 undo 没写回的原因
    bool                        m_bWritten = false;   // 最近一次 redo 写成了（undo 才有东西可还原）
};

// 20261101 ZJH P2-2（用户 11-01 现场走查：界面上没有新建 PLC 通道的入口）：把方案的 comm 段整段换成另一份——新建 PLC 通道那一步的前一半
// （后一半是把它选进节点的 LiveParamsCommand，两条放在一个宏里：一次 Ctrl+Z 一起撤）。直写方案（宿主给的写函数：置脏、审计、让运行侧跟上），
// 进画布撤销栈（接了方案会话就是会话的栈）。
//   · redo：此刻的 comm 段还是改前那份才写改后（第一次 push 必然是）；之后被别处改过的，后写者胜，不动
//   · undo：此刻还是本命令写的那份才写回改前；否则不动
class LiveCommCommand : public QUndoCommand {
public:
    using ReadFn = std::function<QJsonObject()>;                  // 20261101 ZJH 方案此刻的 comm 段
    using WriteFn = std::function<void(const QJsonObject& comm)>;   // 20261101 ZJH 换成这一份（置脏、审计、运行侧跟上）
    // 20261101 ZJH strText = 撤销栈里的说法；before / after = 改前 / 改后的 comm 段
    LiveCommCommand(const QString& strText, const QJsonObject& before, const QJsonObject& after, ReadFn fnRead, WriteFn fnWrite, QUndoCommand* pParent = nullptr);
    void redo() override;   // 20261101 ZJH 写改后
    void undo() override;   // 20261101 ZJH 写回改前
private:
    QJsonObject m_before;   // 20261101 ZJH 改前
    QJsonObject m_after;    // 20261101 ZJH 改后
    ReadFn m_fnRead;        // 20261101 ZJH 读
    WriteFn m_fnWrite;      // 20261101 ZJH 写
};

}
