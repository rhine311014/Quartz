#pragma once
// ============================================================================
// 20261011 ZJH Q2b-T5 工具工作区（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md §4，照 MERLIC workspace_connections 与原型第 7 版）：
//   上方：前序卡片（上半蓝底写工具，下半白底写结果名）→ 蓝色弧线落到参数页签；输入触发卡片在右上，虚线落到「⚡ 触发器」
//   面板（深蓝边框）：左缘竖排名称签；上沿参数页签（图像图标 / 引用「↳ 值」/ 数值「↳ ‹ 值 ›」，名字在下，「+」加）、右上「+ ⚡ 触发器」与 × 删除；
//                    中间图像（预览条，启动时放进来一次）+ 右侧可收起的快速信息；下沿结果页签（名字在上，▼ 可拖，「+」加）、右下「默认 触发器 ⚡」/「条件 ⚡」
//   下方：后续卡片（上半白底写参数名，下半蓝底写工具）；最底下「放在此处以创建连接」放置区；右下状态栏「实例名：耗时」
// 连接在页签上右键「连接自… / 连接至… / 断开连接」从候选里选（候选来自 ToolConnect 的纯函数）。本部件不写任何东西：只发信号，编辑器经守卫执行
// ============================================================================
#include "DisplayPack.h"         // vision::NodeBrief
#include "Flow.h"
#include "ToolWorkspaceRows.h"   // WsModel

#include <QDeadlineTimer>   // 20261012 ZJH Q5-T6：高亮到期
#include <QHash>            // 20261012 ZJH Q5-T6：页签本体表
#include <QPointer>
#include <QSet>             // 20261012 ZJH Q5-T6：高亮的键
#include <QString>
#include <QStringList>
#include <QWidget>

class QFrame;
class QHBoxLayout;
class QLabel;
class QMenu;   // 20261015 ZJH Q13c-T3：addExposeActions 的参数
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace quartz::vision {
class ToolRegistry;
}

namespace quartz::ui {

class ToolWorkspace : public QWidget {
    Q_OBJECT
public:
    explicit ToolWorkspace(QWidget* pParent = nullptr);

    void setImageWidget(QWidget* pImage);   // 图像（预览条）：放进面板中间（换父一次；之后一直住在这里）
    void setModel(const WsModel& model, const vision::Flow& flowEff, const vision::ToolRegistry* pRegistry);   // 换内容（选中、拓扑、参数变了都重给）
    void setLastRun(const vision::NodeBrief* pBrief);   // 上次在这个工具上的结果（快速信息与状态栏；空 = 没跑过）
    const WsModel& model() const { return m_model; }

    // ---- 20261011 ZJH 用例（与用户在菜单里选 / 点 / 拖同一条路）----
    QStringList paramTabKeys() const;                     // 参数页签的键（顺序）
    QStringList resultTabFields() const;                  // 结果页签的字段（顺序）
    QStringList cardNodes(int nWhich) const;              // 卡片的工具：0 前序、1 后续、2 输入触发、3 输出触发
    bool tabUnset(const QString& strKey) const;           // 参数页签标黄了没有
    QString statusText() const;                           // 状态栏全文
    bool chooseSource(const QString& strKey, const QString& strSrc, const QString& strField);    // 参数页签「连接自…」里选一项（不在候选里 = 假）
    bool chooseTarget(const QString& strField, const QString& strNode, const QString& strKey);   // 结果页签「连接至…」里选一项
    bool dropResult(const QString& strField, const QString& strNode, const QString& strKey);     // 结果拖到放置区、再在弹出的候选里选一项
    bool chooseDisconnect(const QString& strKey, const QString& strSrc);                         // 参数页签「断开连接」
    bool stepNumber(const QString& strKey, int nDir);     // 数值页签点 ‹（-1）/ ›（+1）
    bool editNumber(const QString& strKey, double dValue);   // 数值页签双击输入
    bool addParamTab(const QString& strKey);              // 参数「+」里选一项
    bool addResultTab(const QString& strField);           // 结果「+」里选一项
    bool addTriggerFrom(const QString& strSrc);           // 触发器「+」里选一项
    bool removeTriggerFrom(const QString& strSrc);        // 触发器页签右键「断开」
    // 20261011 ZJH Q2d：条件工具下沿的两个分支页签（用例口，与右键菜单同一条路）
    bool elseTabVisible() const;                          // 「默认 ⚡」页签露着没有（只有条件工具有）
    bool addBranchTo(const QString& strTarget, bool bElse);   // 「条件 ✓」/「默认 ⚡」页签菜单里选一个目标（不在候选里 = 假）
    bool removeBranchTo(const QString& strTarget);        // 两个分支页签菜单里的「断开」
    bool activateCard(const QString& strNode);            // 双击卡片（不在卡片里 = 假）
    QString deleteButtonTip() const;                      // 20261011 ZJH Q2d 评审 B-M3：× 的悬停提示（群组要说清删的是群组）
    // 20261012 ZJH Q5-T6（裁定 Q5-R6）：取样 / 一键调优写过的键在页签上强调色描边 nMs 毫秒。按工具名记（群组里按成员认）；
    // 期内重建照亮、到期清。瞬时状态，不进显示模型（WsModel 的 operator== 不看它，模型没变不重建这条规矩照旧）
    void setTunedKeys(const QString& strNode, const QStringList& lstKeys, int nMs = 3000);
    QStringList tunedTabIds() const;                      // 用例读：此刻描着边的页签（tabId）
    // 20261011 ZJH Q2b 评审：重建计数与行内输入（与双击值同一条路）
    int rebuildCount() const { return m_nRebuilds; }      // 页签与卡片整排重建过几次
    bool beginNumberEdit(const QString& strKey, const QString& strText);   // 在数值页签上开行内输入框、填进 strText（不提交）
    bool numberEditing() const;                           // 行内输入框还开着
    void cancelNumberEdit();                              // 关掉行内输入框、不提交（Esc）
    // 20261015 ZJH Q13c-T3（设计 2026-10-15-quartz-q13c-interface-design R8）：开放成配方参数 / 结果（用例口，与页签右键菜单同一条路）。
    // strTabId = 页签标识（群组里是「成员.键」）；页签不在、不能开放（菜单里灰着）、已开放 / 没开放时返回假
    bool exposeTab(const QString& strTabId, bool bParam);         // 「设为配方参数 / 设为配方结果」
    bool unexposeTab(const QString& strTabId, bool bParam);       // 「取消开放」
    QString tabExposedName(const QString& strTabId, bool bParam) const;   // 页签上的开放名（没开放 / 页签不在 = 空）
    QString exposeRefusal(const QString& strTabId, bool bParam) const;    // 「设为…」灰着的原因（能开放 = 空；已开放的页签给的是「取消开放」，调用方先判，这里不管）

signals:
    void connectRequested(const QString& strNode, const QString& strKey, const QString& strSrc, const QString& strField);   // 参数接到 源.字段
    void disconnectRequested(const QString& strNode, const QString& strKey, const QString& strSrc);                         // 参数不再读这个源
    void valueEdited(const QString& strNode, const QString& strKey, double dValue);                                          // 数值改了
    void triggerAddRequested(const QString& strSrc, const QString& strNode);                                                 // 加触发连接
    void triggerRemoveRequested(const QString& strSrc, const QString& strNode);                                              // 去掉触发连接
    void branchAddRequested(const QString& strGate, const QString& strTarget, bool bElse);                                  // 20261011 ZJH Q2d：条件连一支（bElse = 默认支）
    void branchRemoveRequested(const QString& strGate, const QString& strTarget);                                           // 20261011 ZJH Q2d：断开条件的一支
    void nodeActivated(const QString& strNode);                                                                              // 双击卡片：切到那个工具
    void deleteRequested(const QString& strNode);                                                                            // × 删除工具
    void extraParamAdded(const QString& strNode, const QString& strKey);                                                     // 「+」加了一个参数页签
    void extraResultAdded(const QString& strNode, const QString& strField);                                                  // 「+」加了一个结果页签
    void undoRedoRequested(bool bUndo);                                                                                      // Ctrl+Z / Ctrl+Y
    // 20261015 ZJH Q13c-T3：页签右键开放 / 取消开放（strNode = 工具；群组里是成员；strRef = 参数键 / 结果字段）。编辑器起名、分位号、写进方案（可撤销）
    void exposeRequested(const QString& strNode, const QString& strRef, bool bParam);  // 20261015 ZJH 点了「设为配方参数 / 结果」时发；bParam = 参数还是结果
    void unexposeRequested(const QString& strNode, const QString& strRef, bool bParam);  // 20261015 ZJH 点了「取消开放」时发；参数同上

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 卡片与页签之间的弧线箭头（画在行与行之间的空隙里）

private:
    void rebuild();                                                       // 按模型重摆页签与卡片
    void clearRow(QHBoxLayout* pRow);                                     // 删掉一行里的全部部件
    QWidget* makeParamTab(const WsParamTab& t);                           // 一个参数页签
    QWidget* makeResultTab(const WsResultTab& r);                         // 一个结果页签
    QWidget* makeCard(const WsCard& c, bool bPred);                       // 一张卡片
    void showSourceMenu(const QString& strKey, const QPoint& ptGlobal);   // 参数页签右键菜单
    void showTargetMenu(const QString& strField, const QPoint& ptGlobal); // 结果页签右键菜单 / 放置区弹出
    void showTriggerInMenu(const QPoint& ptGlobal);                       // 输入触发「+」与断开
    void showTriggerOutMenu(const QPoint& ptGlobal);                      // 输出触发：连接至与断开（条件工具 = 「条件」支）
    void showBranchMenu(bool bElse, const QPoint& ptGlobal);              // 20261011 ZJH Q2d：条件工具的分支页签菜单（连到谁 / 断开）
    void showNumberMenu(const QString& strKey, const QPoint& ptGlobal);   // 20261015 ZJH Q13c-T3：数值页签右键菜单（开放 / 取消开放）
    void addExposeActions(QMenu& menu, const QString& strTabId, bool bParam);   // 20261015 ZJH Q13c-T3：往菜单里加「设为配方参数 / 结果」或「取消开放」
    bool tabTarget(const QString& strTabId, bool bParam, QString* pNode, QString* pRef) const;   // 20261015 ZJH Q13c-T3：页签 → （工具 / 成员, 键）；页签不在 = 假
    QWidget* tabWidgetFor(const QString& strKey, bool bParam) const;      // 某个页签部件（箭头端点）
    void refreshInfo();                                                   // 快速信息与状态栏

    WsModel m_model;                                     // 显示模型
    vision::Flow m_flow;                                 // 候选按它算（草稿拓扑 + 方案参数）
    const vision::ToolRegistry* m_pRegistry = nullptr;   // 注册表（不拥有）
    bool m_bHaveRun = false;                             // 有上次结果
    vision::NodeBrief m_brief;                           // 上次结果
    bool m_bInfoOpen = true;                             // 快速信息展开着

    QWidget* m_pPredRow = nullptr;          // 上方卡片行
    QHBoxLayout* m_pPredL = nullptr;        // 前序卡片（左）
    QHBoxLayout* m_pTrigInL = nullptr;      // 输入触发卡片（右）
    QFrame* m_pPanel = nullptr;             // 面板（深蓝边框）
    QWidget* m_pNameTab = nullptr;          // 左缘竖排名称签（内部类 WsVertLabel）
    QHBoxLayout* m_pParamL = nullptr;       // 参数页签行
    QToolButton* m_pBtnAddParam = nullptr;  // 参数「+」
    QWidget* m_pTrigInTab = nullptr;        // 「⚡ 触发器」
    QToolButton* m_pBtnDelete = nullptr;    // × 删除
    QWidget* m_pImageHost = nullptr;        // 图像位
    QPointer<QWidget> m_pImage;             // 放进来的图像部件（预览条）
    QLabel* m_pImageHint = nullptr;         // 没放图像时的提示
    QLabel* m_pInfo = nullptr;              // 快速信息
    QToolButton* m_pBtnInfo = nullptr;      // 快速信息 › / ‹
    QHBoxLayout* m_pResultL = nullptr;      // 结果页签行
    QToolButton* m_pBtnAddResult = nullptr; // 结果「+」
    QWidget* m_pTrigOutTab = nullptr;       // 「默认 触发器 ⚡」/「条件 ⚡」
    QHBoxLayout* m_pSuccL = nullptr;        // 后续卡片（左）
    QHBoxLayout* m_pTrigOutL = nullptr;     // 输出触发卡片（右）
    QWidget* m_pElseOutTab = nullptr;       // 20261011 ZJH Q2d：「默认 ⚡」（只有条件工具露）
    QHBoxLayout* m_pElseOutL = nullptr;     // 20261011 ZJH Q2d：默认支卡片（最右）
    QFrame* m_pDropZone = nullptr;          // 放置区
    QLabel* m_pStatus = nullptr;            // 状态栏
    QLabel* m_pEmptyHint = nullptr;         // 没选工具时的一句话
    int m_nRebuilds = 0;                    // 20261011 ZJH Q2b 评审：整排重建次数（用例看）
    QPointer<QWidget> m_pNumberEdit;        // 20261011 ZJH Q2b 评审：开着的行内输入框
    bool m_bRebuildPending = false;         // 20261011 ZJH Q2b 评审 C2：行内输入时来了新模型，等输入收尾再重建
    void finishNumberEditing();             // 20261011 ZJH Q2b 评审 C2：行内输入收尾（提交或关掉）之后补做推迟的重建
    QWidget* wrapHScroll(QWidget* pContent);   // 20261011 ZJH Q2b 评审 C3：把一排装进只横向滚动的区（最小宽度不随个数涨）
    // 20261012 ZJH Q5-T6 调过的参数高亮
    QString m_strTunedNode;                         // 高亮属于哪个工具（草稿名）
    QSet<QString> m_setTunedKeys;                   // 高亮的键
    QDeadlineTimer m_tunedDeadline;                 // 到期
    QTimer* m_pTunedTimer = nullptr;                // 到期清（单发，懒建）
    QHash<QString, QPointer<QFrame>> m_mapTabBodies;   // 本轮重建造的参数页签本体（tabId → 本体；旧的藏着等 deleteLater，不在里面）
    bool tunedNow(const WsParamTab& t) const;       // 这个页签此刻该不该亮
    void applyTunedMarks();                         // 按高亮表给页签本体贴 / 摘属性 tuned
};

}  // namespace quartz::ui
