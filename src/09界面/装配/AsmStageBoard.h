#pragma once
// ============================================================================
// 20261010 ZJH Q1-13 阶段板（设计 §6）：装配工位在调机态时，编辑器的图像那一格换成它（画布那一格换成工步追踪面板）。
//
// 上面一条动作条：拍目标 / 拍对象 / 计算 / 复检 / 全流程 / 标定（20261011 ZJH Q2a-T5）手动按钮、机器人（20261012 ZJH Q9a 有机械手链路才亮）、当前品种、忙 / 空闲、最近结果；
// 20261013 ZJH Q9c-T6 有拾取段时下面多一行：记抓取位 / 拾取示教 / 拾取 + 抓取位一句话（动作条已满，另起一行：只加高度、不撑宽）；
// 动作条下面一行提示、一行装配告警（20261011 ZJH Q2a-T8，Q1 M2：有才显示）；
// 下面头节点「动作」一张卡片，再下面各列阶段（四个贴装阶段 + 标定）：列里是主干工步卡片（锁定标记、本轮状态与耗时、逐行细节；
// 20261011 ZJH Q2a-T8 本轮开跑到哪逐段亮起），
// 门不画成卡片、画成列内的段标题；没有工步的列（来料预检）只摆卡槽占位（Q2）。
// 点卡片 = 选中节点：发 nodeActivated，宿主让编辑器选中它，右栏属性面板照旧改参数（改了就生效）。
// 数据：上屏时每 200 ms 经钩子取一次状态；追踪的改动计数变了才取追踪，同一份快照也喂给工步追踪面板（两处说法一致）。
// 运行时文字一律放进会让路的部件（ElidedChip、折行标签放在滚动区里），不把无边框全屏窗口撑出屏幕。
// ============================================================================
#include "AsmBoardRows.h"   // 卡片 / 门 / 最近结果的文字

#include <QHash>        // 节点名 → 卡片
#include <QStringList>  // 卡片与门的名单
#include <QVector>      // 追踪快照
#include <QWidget>      // 阶段板
#include <functional>   // 20261011 ZJH Q2a-T11 取记录简报的函数

class QComboBox;        // 20261031 ZJH 品种下拉
class QLabel;           // 20261031 ZJH 状态、门段标题等文字
class QPushButton;      // 20261031 ZJH 动作按钮、「＋」等
class QScrollArea;      // 20261031 ZJH 头节点与各列阶段放在滚动区里
class QStackedWidget;   // 20261012 ZJH Q8 工步页 | 机台页
class QToolButton;      // 20261012 ZJH Q8 切页按钮
class QTimer;        // 20261031 ZJH 提示自清、状态轮询、「摘」待确认的计时器
class QVBoxLayout;   // 20261011 ZJH Q2a-T11 卡槽区摆进列的竖排里

namespace quartz::ui {

class AsmCardFrame;       // 卡片（cpp 里定义）
class AsmSlotCard;        // 20261011 ZJH Q2a-T11 卡槽卡片（cpp 里定义）
class AsmSlotEditor;      // 20261011 ZJH Q2a-T11 挂卡槽的就地编辑行（cpp 里定义）
class AsmPositionTable;   // 拍照位置表（Q1-14，摆在滚动区下面）
class AsmTracePanel;      // 工步追踪面板
class AsmMachinePanel;    // 20261012 ZJH Q8 机台页
class ElidedChip;      // 会让路的 chip

// 20261031 ZJH 阶段板：装配工位调机态的动作条、各阶段工步卡片与卡槽区
class AsmStageBoard : public QWidget {
    Q_OBJECT
public:
    explicit AsmStageBoard(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭动作条、提示行、滚动区、机台页与位置表
    // 20261010 ZJH 组合根的钩子（为空的功能如实说「没接上」）
    void setHooks(AssemblyHooks hooks);
    // 20261010 ZJH 喂追踪的面板（不拥有；空 = 不喂）
    void setTracePanel(AsmTracePanel* pPanel);
    // 20261010 ZJH 换工位 / 定义：重排卡片，清掉上一个工位的追踪与选中
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);
    QString station() const { return m_strStation; }  // 20261031 ZJH 当前装配工位名
    // 20261010 ZJH 高亮卡片（编辑器的选中变了时宿主调；空 = 不高亮）
    void setSelectedNode(const QString& strNode);
    QString selectedNode() const { return m_strSelected; }  // 20261031 ZJH 当前高亮的节点名（空 = 没有）
    // 20261010 ZJH 立刻取一次状态（上屏时每 200 ms 自己取）
    void refreshNow();
    // 20261010 ZJH Q1-14：拍照位置表的相机候选（方案 cameras 段的名字；宿主在换工位时给）
    void setCameraNames(const QStringList& lstCameras);
    AsmPositionTable* positionTable() const { return m_pTable; }   // 20261010 ZJH 拍照位置表（用例与截图核对）
    void flushPendingTable();   // 20261025 ZJH P2-b5a：拍照位置表还在停手里——当场生效（撤销之前叫：撤的就是它）
    // 20261011 ZJH Q2e-T6：拍照位置表露不露（向导第 2 步那块阶段板藏起它：位置表在第 1 步改，两处改同一张表会打架）
    void setPositionTableVisible(bool bVisible);
    // 20261012 ZJH Q8「工步 | 机台」切页（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.6；
    // 提示行右端两个按钮，动作条已满）。bAvailable 假 = 藏掉切换、留在工步页（向导里那块阶段板）
    void setMachinePageAvailable(bool bAvailable);
    bool showMachinePage(bool bMachine);                          // 20261012 ZJH 切页（与点按钮同一条路）；机台页不可用时切不过去返回假
    bool machinePageShown() const;                                // 20261012 ZJH 现在是不是机台页
    bool machinePageAvailable() const { return m_bMachineAvailable; }   // 20261012 ZJH 机台页可用（用例）
    AsmMachinePanel* machinePanel() const { return m_pMachine; }  // 20261012 ZJH 机台页（用例）
    // 20261012 ZJH Q8 评审 B-I4：用例点真按钮（对按钮的连接与藏起有判别力）
    QToolButton* cardsTabButton() const { return m_pTabCards; }     // 20261012 ZJH 「工步」
    QToolButton* machineTabButton() const { return m_pTabMachine; }  // 20261012 ZJH 「机台」
    QPushButton* robotButton() const { return m_pBtnRobot; }        // 20261012 ZJH Q9a-T4 「机器人」
    // 20261013 ZJH Q9c-T6 拾取行
    bool pickRowShown() const;                                      // 拾取行露着（有拾取段）
    bool clickRecordGrip();                                         // 按「记抓取位」（与用户点同一条路）；灰着 / 藏着返回假，否则交回记没记成
    bool recordGripEnabled() const;                                 // 「记抓取位」能不能按
    QString recordGripTip() const;                                  // 「记抓取位」的悬停说明（灰着时带原因）
    QString gripText() const;                                       // 抓取位一句话
    QString headNoteText() const;                                   // 头节点旁的主干说明（带模板名）

    // ---- 20261010 ZJH 用例与截图夹具（与用户点控件同一条路）----
    bool clickCard(const QString& strNode);                      // 点一张卡片；没有这张卡片返回假
    bool clickAction(assembly::AsmAction eAction);              // 按一个动作按钮；按钮灰着 / 没有返回假
    bool actionEnabled(assembly::AsmAction eAction) const;      // 动作按钮此刻能不能按
    QString actionTip(assembly::AsmAction eAction) const;       // 20261011 ZJH Q2e-T2 动作按钮的悬停提示（灰着时说原因）
    QStringList cardNodes() const;                               // 卡片的节点名（头节点在前，之后按列、按执行顺序）
    QStringList gateTitles() const;                              // 门段标题的全文
    QString cardStatus(const QString& strNode) const;            // 卡片上的状态词
    QStringList cardLines(const QString& strNode) const;         // 卡片上的逐行细节
    QString lastText() const;                                    // 动作条「最近结果」的全文
    QString hintText() const;                                    // 动作条下面那一行提示的全文
    QString warningText() const;                                 // 20261011 ZJH Q2a-T8 装配告警行的全文（Q1 M2）
    bool pressCard(const QString& strNode);                      // 20261011 ZJH Q2a-T8 对卡片发一次真鼠标左键按下（Q1 M8：激活排队）；没有这张卡片返回假

    // ---- 20261011 ZJH Q2a-T11 卡槽区（设计 §6）：阶段 1 / 4 两列下面各有一块——卡槽卡片 + 「＋」挂卡槽（就地一行：工具 / 位置 / 挂法 / 挂上）----
    // 20261011 ZJH 卡槽卡片的状态取「挂载处工位最近一条记录里这个节点」的简报：运行画面手上有各工位最近一条（宿主给这个函数）
    using BriefFn = std::function<bool(const QString& strStation, const QString& strNode, vision::NodeBrief* pOut)>;
    void setBriefFn(BriefFn fn);  // 20261031 ZJH 宿主给取记录简报的函数（卡槽卡片的状态由它来）
    // 20261011 ZJH 挂卡槽能选的工具只列注册表里真有的（插件没装上的工具挂上去，整个方案就装不起来）；空 = 不筛（宿主没给）
    void setAvailableTools(const QStringList& lstTypes);
    bool canAddSlot(int nStage) const;                           // 这一列有没有「＋」（只阶段 1 / 4）
    // 按「＋」→ 选工具（位置空 = 缺省位置、nMode < 0 = 缺省挂法）→ 按「挂上」；改动排队经组合根生效。没有「＋」/ 工具不在目录里返回假
    bool addSlot(int nStage, const QString& strToolType, const QString& strPosition = QString(), int nMode = -1);
    QStringList slotCards(int nStage) const;                     // 这一列的卡槽卡片（卡槽表顺序）
    QString slotCardText(const QString& strSlot) const;          // 卡槽卡片的全文（标题、位置与挂法、状态、原因）
    QString slotCardStatus(const QString& strSlot) const;        // 卡槽卡片的状态词
    bool toggleSlotMode(const QString& strSlot);                 // 按卡片上的「改挂法」（影响回复 ⇄ 只记录）
    bool pressSlotRemove(const QString& strSlot);                // 按一下卡片上的「摘」（第一下待确认、3 秒内再按才摘）
    bool slotRemoveArmed(const QString& strSlot) const;          // 「摘」正待确认
    bool removeSlot(const QString& strSlot);                     // 连按两下「摘」

signals:
    // 20261010 ZJH 用户点了一张卡片：宿主让编辑器选中这个节点（属性面板随之显示它）
    void nodeActivated(const QString& strStation, const QString& strNode);

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261010 ZJH 上屏：立刻取一次并开始定时
    void hideEvent(QHideEvent* pEvent) override;   // 20261010 ZJH 下屏：停定时

private:
    void rebuildColumns();                         // 20261010 ZJH 按定义重建四列与卡片
    void applyStatus(const AsmStatusView& v);      // 20261010 ZJH 摆一次状态（动作条 + 卡片）
    void refreshCards();                           // 20261010 ZJH 按最近的状态与追踪重写卡片
    void onAction(assembly::AsmAction eAction);    // 20261010 ZJH 按了动作按钮
    void onRecordGrip();                           // 20261013 ZJH Q9c-T6 按了「记抓取位」
    void onProductActivated(int nIndex);           // 20261010 ZJH 用户在品种下拉里选了一项
    void onCardClicked(const QString& strNode);    // 20261010 ZJH 点了卡片
    void setHint(const QString& strText, bool bError);   // 20261010 ZJH 动作条下面一行提示（5 秒后清）
    // 20261011 ZJH Q2a-T11 卡槽区
    void buildSlotArea(int nStage, QWidget* pCol, QVBoxLayout* pColV);   // 在一列里摆卡槽卡片与「＋」
    void refreshSlotCards();                       // 按最近的记录简报重写卡槽卡片的状态
    void requestSlots(const QVector<assembly::AsmSlot>& vecSlots, const QString& strOkHint);   // 排队经组合根改卡槽表（卡片 / 编辑行可能在重排里被删，不在它们的回调里直接改）
    void applySlots(const QVector<assembly::AsmSlot>& vecSlots, const QString& strOkHint);     // 真去改（排队之后调）
    void onSlotRemovePressed(const QString& strSlot);   // 按了「摘」：第一下待确认，3 秒内再按才摘
    void onSlotModeToggled(const QString& strSlot);     // 按了「改挂法」
    void onSlotAddConfirmed(int nStage);                // 编辑行按了「挂上」

    AssemblyHooks m_hooks;                         // 20261010 ZJH 组合根的钩子
    AsmTracePanel* m_pTrace = nullptr;             // 20261010 ZJH 追踪面板（不拥有）
    QString m_strStation;                          // 20261010 ZJH 当前装配工位
    assembly::AssemblyDef m_def;                   // 20261010 ZJH 它的定义（排卡片用）
    QString m_strSelected;                         // 20261010 ZJH 高亮的节点
    AsmStatusView m_view;                          // 20261010 ZJH 最近一次取到的状态
    QVector<assembly::AsmTraceEntry> m_vecTrace;   // 20261010 ZJH 最近一次取到的追踪
    quint64 m_nTraceRev = ~0ULL;                   // 20261010 ZJH 已取的追踪改动计数（初值不可能等于真值：第一次必取）

    QHash<int, QPushButton*> m_mapAction;          // 20261010 ZJH 动作（1–5）→ 按钮
    QPushButton* m_pBtnRobot = nullptr;            // 20261010 ZJH 机器人：20261012 ZJH Q9a-T4 有机械手链路时可点（悬停 / 点按说链路与最近一次请求）
    QWidget* m_pPickRow = nullptr;                 // 20261013 ZJH Q9c-T6 拾取行（拾取示教 / 拾取两个动作按钮也在 m_mapAction 里）
    QPushButton* m_pBtnGrip = nullptr;             // 20261013 ZJH Q9c-T6 记抓取位
    ElidedChip* m_pGripChip = nullptr;             // 20261013 ZJH Q9c-T6 抓取位一句话（会让路）
    bool m_bLastGripOk = false;                    // 20261013 ZJH Q9c-T6 最近一次记抓取位成没成（用例读）
    QLabel* m_pHeadNote = nullptr;                 // 20261013 ZJH Q9c-T6 头节点旁的主干说明（随滚动区内容重建；指针只在两次重建之间有效；20261028 ZJH P3-h：是 ⓘ，说明在 toolTip 里）
    QComboBox* m_pProduct = nullptr;               // 20261010 ZJH 品种下拉
    QLabel* m_pState = nullptr;                    // 20261010 ZJH 忙 / 空闲 / 没装配
    ElidedChip* m_pLast = nullptr;                 // 20261010 ZJH 最近结果
    ElidedChip* m_pHint = nullptr;                 // 20261010 ZJH 提示行
    ElidedChip* m_pWarn = nullptr;                 // 20261011 ZJH Q2a-T8 装配告警行（Q1 M2：读坏的引擎变量 / 标定、旧标定迁移等；没有就藏起来）
    QTimer* m_pHintTimer = nullptr;                // 20261010 ZJH 提示 5 秒自清
    QTimer* m_pPoll = nullptr;                     // 20261010 ZJH 上屏时 200 ms 取一次状态
    QScrollArea* m_pScroll = nullptr;              // 20261010 ZJH 头节点 + 四列都放在这个滚动区里（窄了出滚动条，不撑窗口）
    QStackedWidget* m_pStack = nullptr;            // 20261012 ZJH Q8 叠页：滚动区（工步）| 机台页
    AsmMachinePanel* m_pMachine = nullptr;         // 20261012 ZJH Q8 机台页
    QToolButton* m_pTabCards = nullptr;            // 20261012 ZJH Q8 「工步」
    QToolButton* m_pTabMachine = nullptr;          // 20261012 ZJH Q8 「机台」
    bool m_bMachineAvailable = true;               // 20261012 ZJH Q8 机台页可用（向导里那块关掉）
    // 20261010 ZJH Q1-14：拍照位置表。摆在滚动区**外面**——滚动区的内容每次换定义整块重建（setWidget 删旧的），
    // 表若在里面，它自己的应用回调还在栈上时就被删了（释放后使用）
    AsmPositionTable* m_pTable = nullptr;
    QHash<QString, AsmCardFrame*> m_mapCards;      // 20261010 ZJH 节点名 → 卡片
    QStringList m_lstCardOrder;                    // 20261010 ZJH 卡片顺序（cardNodes 用）
    QList<QLabel*> m_lstGates;                     // 20261010 ZJH 门段标题
    bool m_bFillingProducts = false;               // 20261010 ZJH 程序化填品种下拉（不当成用户选择）
    // 20261011 ZJH Q2a-T11 卡槽区（随滚动区内容一起重建；指针只在两次重建之间有效）
    BriefFn m_fnBrief;                             // 20261011 ZJH 取挂载处工位最近一条记录里某节点的简报
    QStringList m_lstAvailableTools;               // 20261011 ZJH 注册表里有的工具类型（空 = 不筛）
    QHash<QString, AsmSlotCard*> m_mapSlotCards;   // 20261011 ZJH 卡槽名 → 卡片
    QHash<int, QPushButton*> m_mapSlotAdd;         // 20261011 ZJH 阶段 → 「＋」
    QHash<int, AsmSlotEditor*> m_mapSlotEditor;    // 20261011 ZJH 阶段 → 就地编辑行
    QString m_strArmedSlot;                        // 20261011 ZJH 「摘」正待确认的卡槽（空 = 没有）
    QTimer* m_pSlotArm = nullptr;                  // 20261011 ZJH 待确认 3 秒自清
};

}  // namespace quartz::ui
