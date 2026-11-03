#pragma once
// ============================================================================
// 20261011 ZJH Q2a-T8 检查器（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）：
// 调机态右栏的「检查器」页（装配工位才有），显示阶段板 / 流程清单选中的主干工步——
//   抬头（第几轮、时刻、结论）→ 名称与锁定 → 实现说明 → 上次用的参数（现在改过的标出来）→ 上次输入 → 上次输出 → 附加内容
//   →「用上次输入重放」与差异（变了的行标色）→ 最近改动（审计里这个节点的参数改动，最近 10 条）。
// 参数照旧在「参数」页改（改了就生效），这里只看「上次用的」与「现在的」差在哪。
// 20261011 ZJH Q2a 评审 I3：选中「补偿」时多一张补偿量表（基础 / 目标 / 25 组，当前品种），改一格就经 fnSetOffset 写进引擎变量、落盘、记审计。
// 20261013 ZJH Q9c-T6 选中「拾取求解」时多一张示教槽表（槽、示教时刻、抓取位姿、料坐标系，当前品种）：选一槽「清这一槽」，点两下确认、经 fnClearPickSlot 清。
// 数据全经组合根的钩子取（胶囊 / 重放 / 参数镜像 / 审计）；上屏时每秒看一次胶囊轮次变没变，变了才重画（不闪）。各段文字由 AsmInspectorRows 出
// ============================================================================
#include "AsmInspectorRows.h"   // 各段文字
#include "AssemblyHooks.h"      // 钩子

#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;  // 20261031 ZJH 抬头、名称、说明等文字段
class QPushButton;  // 20261031 ZJH 重放、清零、清这一槽按钮
class QTableWidget;  // 20261031 ZJH 参数 / 输入 / 输出 / 补偿量 / 示教槽各表
class QTableWidgetItem;  // 20261031 ZJH 补偿量表的一格（用户改格子时带进来）
class QTimer;            // 20261031 ZJH 每秒看胶囊与「再点一次」的倒计时

namespace quartz::vision {
class ToolRegistry;   // 20261021 ZJH Q17-P4：键名换中文（只用指针）
}

namespace quartz::ui {

class AsmRefPanel;   // 20261102 ZJH 第 2 刀 P1：基准面板（只用指针）

// 20261031 ZJH 检查器页：看装配主干工步上次用的参数、输入输出与重放差异
class AsmInspector : public QWidget {
    Q_OBJECT
public:
    explicit AsmInspector(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭好各段控件、接按钮与定时器
    void setHooks(const AssemblyHooks& hooks);                                     // 组合根的钩子（为空的段如实说「没接上」）
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);  // 换装配工位（定义给附加内容的超限值）
    void setNode(const QString& strNode);                                          // 换工步（空 = 没选）
    void setRegistry(const vision::ToolRegistry* pRegistry);                       // 20261021 ZJH Q17-P4：参数 / 输出的显示名、单位、枚举文字从这里查（不给 = 原键）
    QStringList shownKeys(int nTable) const;                                       // 20261021 ZJH Q17-P4 用例：一张表第 0 列的字（0 参数 / 1 输入 / 2 输出）
    QString node() const { return m_strNode; }  // 20261031 ZJH 当前工步名（空 = 没选）
    void refresh();                                                                // 立刻重取（胶囊、参数、审计）

    // ---- 20261011 ZJH 用例（与用户点按钮同一条路）----
    bool clickReplay();                                  // 按「用上次输入重放」；按钮灰着返回假
    bool replayOk() const { return m_bReplayOk; }        // 最近一次重放成没成
    QString replayNoteText() const;                      // 20261012 ZJH Q7 评审 B-M8：重放结论那一句
    QStringList changedKeys() const { return m_lstChanged; }   // 最近一次重放与在线不同的字段
    QStringList changedParamKeys() const;                // 参数表里标出来（现在改过）的键
    int inputRowCount() const;                           // 上次输入的行数
    int outputRowCount() const;                          // 上次输出的行数
    QString headText() const;                            // 抬头全文
    // 20261011 ZJH Q2a 评审 I3：补偿节点页的补偿量表（行 0 基础补偿、1 目标补偿、2 起组 0–24；列 0 X / 1 Y / 2 D）
    int offsetRowCount() const;                          // 补偿量表的行数（不是补偿节点 = 0）
    bool setOffsetCell(int nRow, int nCol, double dValue);   // 改一格（与用户在格子里敲数同一条路）；格子不可改返回假
    // 20261012 ZJH Q7-T5 补偿节点页的 EWMA 偏置
    QString biasText() const;                            // 那一行（不是补偿节点 = 空）
    // 按「清零」一下（与用户点按钮同一条路）：第一下只是「上膛」（返回假、结论写「再点一次」），3 秒内第二下才清；不是补偿节点 / 灰着返回假
    bool clickClearBias();
    QString biasNoteText() const;                        // 20261012 ZJH Q7 评审 B-T2：EWMA 段下面的结论（不是补偿节点 = 空）
    QString clearBiasTip() const;                        // 20261012 ZJH Q7 评审 B-T6：清零按钮的悬停说明（灰着时带原因）
    bool openOffsetEditor(int nRow, int nCol);           // 20261012 ZJH Q7 评审 B-T1：在补偿量表的一格上打开编辑器（模拟正在敲数）
    // 20261013 ZJH Q9c-T6 拾取求解页的示教槽表
    int pickSlotRowCount() const;                        // 行数（不是拾取求解节点 = 0）
    QString pickSlotCell(int nRow, int nCol) const;      // 一格的字（列 0 槽 / 1 示教时刻 / 2 抓取位姿 / 3 料坐标系）
    bool selectPickSlot(int nRow);                       // 选中一行（与用户点同一条路）；越界 / 藏着返回假
    // 按「清这一槽」一下：第一下只是上膛（返回假、结论写「再点一次」），3 秒内第二下才清；藏着 / 灰着返回假
    bool clickClearPickSlot();
    bool clearPickSlotEnabled() const;                   // 「清这一槽」能不能按
    QString clearPickSlotTip() const;                    // 「清这一槽」的悬停说明（灰着时带原因）
    QString pickSlotNoteText() const;                    // 表下的结论（不是拾取求解节点 = 空）
    // 20261102 ZJH 第 2 刀 P1（A8）：「拍照定位·对象」页的基准段（目标+对象位置才有）
    AsmRefPanel* refPanel() const { return m_pRefPanel; }   // 基准面板（用例按面板的口子点、敲）
    bool refShown() const;                               // 基准段露着
    QString refNoteText() const;                         // 基准段下面最近一次设基准的结论

protected:
    void showEvent(QShowEvent* pEvent) override;   // 上屏：立刻取一次、开始定时
    void hideEvent(QHideEvent* pEvent) override;   // 下屏：停定时

private:
    void onReplay();                                                                // 按了重放
    void pollCapsule();                                                             // 定时看胶囊变没变
    void refreshParams();                                                           // 只重算参数表（重放前调：镜像可能刚改过）
    static void fillTable(QTableWidget* pTable, const QVector<AsmFieldRow>& rows);  // 填一张「键 · 值」表（变了的行标色）
    // 20261011 ZJH Q2a 评审 I3：补偿量表
    void refreshOffsets();                          // 按引擎变量快照重填（只在补偿节点页上屏；格子正在编辑时不填，不冲掉正在敲的数；同值不重画）
    void onOffsetEdited(QTableWidgetItem* pItem);   // 用户改了一格：经钩子写引擎变量；成没成都按引擎现值重填，说明写在表下
    static QString offsetRowName(int nRow);         // 补偿量表第 nRow 行的名称（基础补偿 / 目标补偿 / 组 n）
    // 20261012 ZJH Q7-T5 EWMA 偏置
    void refreshBias();                             // 按引擎变量快照与开关重写那一行、清零按钮亮不亮（只在补偿节点页上屏）
    void onClearBias();                             // 按了清零：第一下上膛、3 秒内第二下经钩子归零、落盘、记审计，结论写在下面
    void disarmClearBias();                         // 20261012 ZJH Q7 评审 B-I4：退出「再点一次」的状态（按钮文字复原）
    // 20261013 ZJH Q9c-T6 示教槽表
    void refreshPickSlots();                        // 按引擎变量快照重填（只在拾取求解页上屏；同值不重画、选中行留着）与「清这一槽」亮不亮
    // 20261013 ZJH Q9c 评审 B-S1：只摆「清这一槽」的亮灭与悬停，不动表——选中变化可能正发在 setRowCount 删行的半路上
    void updateClearSlotButton(const AsmStatusView& st);
    int selectedPickRow() const;                    // 选中的行（没选 = −1；只有一行时就是它）
    void onClearPickSlot();                         // 按了「清这一槽」：第一下上膛、3 秒内第二下经钩子清
    void disarmClearPickSlot();                     // 退出「再点一次」的状态（按钮文字复原）
    // 20261102 ZJH 第 2 刀 P1（A8）：基准段
    void refreshRefs();                             // 选中「拍照定位·对象」且有目标+对象位置才露；忙时灰着；字跟引擎变量

    AssemblyHooks m_hooks;                 // 组合根的钩子
    const vision::ToolRegistry* m_pRegistry = nullptr;   // 20261021 ZJH Q17-P4：注册表（不拥有；空 = 键名不换）
    void labelRows(QVector<AsmFieldRow>* pRows, int nTable) const;   // 20261021 ZJH Q17-P4：按此刻胶囊的工具类型贴显示名（0 参数 / 1 输入 / 2 输出）
    QString m_strStation;                  // 当前装配工位
    assembly::AssemblyDef m_def;           // 它的定义
    QString m_strNode;                     // 当前工步
    bool m_bHave = false;                  // 有胶囊
    assembly::AsmCapsule m_cap;            // 最近一次取到的胶囊
    quint64 m_nShownSeq = 0;               // 画着的胶囊轮次
    qint64 m_nShownTs = 0;                 // 画着的胶囊时刻
    bool m_bReplayOk = false;              // 最近一次重放成了
    QStringList m_lstChanged;              // 最近一次重放的差异键
    QVector<AsmFieldRow> m_vecParamRows;   // 参数表的行（用例读）

    QLabel* m_pHead = nullptr;             // 抬头（轮次、时刻、结论）
    QLabel* m_pTitle = nullptr;            // 名称与锁定
    QLabel* m_pTitleLock = nullptr;        // 20261028 ZJH P3-b：名称前的锁图标（主干工步才露；原字前的 🔒）
    QLabel* m_pDesc = nullptr;             // 实现说明
    QTableWidget* m_pParams = nullptr;     // 上次用的参数
    QTableWidget* m_pInputs = nullptr;     // 上次输入
    QTableWidget* m_pOutputs = nullptr;    // 上次输出
    QLabel* m_pExtra = nullptr;            // 附加内容
    QPushButton* m_pBtnReplay = nullptr;   // 用上次输入重放
    QLabel* m_pReplayNote = nullptr;       // 重放结论 / 不能重放的原因
    QTableWidget* m_pReplay = nullptr;     // 重放的新输出（变了的行标色）
    QLabel* m_pAudit = nullptr;            // 最近改动
    QTimer* m_pPoll = nullptr;             // 上屏时每秒看一次胶囊
    QLabel* m_pOffsetHead = nullptr;       // 补偿量段的标题（只在补偿节点页上屏）
    QTableWidget* m_pOffsets = nullptr;    // 补偿量表（行 0 基础、1 目标、2 起组 0–24；列 0 名称、1–3 X / Y / D）
    QLabel* m_pOffsetNote = nullptr;       // 最近一次改格子的结论 / 改不了的原因
    bool m_bFillingOffsets = false;        // 正在由程序填格子（itemChanged 不当用户改动）
    bool m_bLastOffsetOk = false;          // 最近一次改格子成没成（用例读）
    bool m_bOffsetsSized = false;          // 名称列宽量过了（只量一次）
    bool m_bOffsetBlockedNote = false;     // 表下现在写的是「改不了」的原因（改得了之后要清掉）
    QString m_strOffsetOwner;            // 20261029 ZJH 审核 A3-2：表上这份补偿量是哪个品种的（20261102 ZJH 第 2 刀：是哪份引擎变量的 owner——改格子时交给运行时核，换过配方就拒）
    QLabel* m_pBiasHead = nullptr;         // 20261012 ZJH Q7-T5 EWMA 偏置段的标题（只在补偿节点页上屏）
    QLabel* m_pBiasText = nullptr;         // 20261012 ZJH Q7-T5 EWMA 偏置一行（开没开、B 与件数）
    QPushButton* m_pBtnClearBias = nullptr;   // 20261012 ZJH Q7-T5 清零
    QLabel* m_pBiasNote = nullptr;         // 20261012 ZJH Q7-T5 最近一次清零的结论
    bool m_bLastClearOk = false;           // 20261012 ZJH Q7-T5 最近一次清零成没成（用例读）
    bool m_bClearArmed = false;            // 20261012 ZJH Q7 评审 B-I4：按过一下、等第二下（3 秒）
    QTimer* m_pClearArm = nullptr;         // 20261012 ZJH Q7 评审 B-I4：「再点一次」的倒计时
    QString m_strBiasNoteOwner;          // 20261012 ZJH Q7 评审 B-M5：结论是哪个品种的（20261102 ZJH 第 2 刀：哪份引擎变量的 owner，换了清掉；空 = 结论不属于哪份）
    QLabel* m_pPickHead = nullptr;         // 20261013 ZJH Q9c-T6 示教槽段的标题（只在拾取求解页上屏）
    QTableWidget* m_pPickSlots = nullptr;  // 20261013 ZJH Q9c-T6 示教槽表（列：槽、示教时刻、抓取位姿、料坐标系）
    QPushButton* m_pBtnClearSlot = nullptr;   // 20261013 ZJH Q9c-T6 清这一槽
    QLabel* m_pPickNote = nullptr;         // 20261013 ZJH Q9c-T6 最近一次清槽的结论 / 「再点一次」
    QTimer* m_pSlotArm = nullptr;          // 20261013 ZJH Q9c-T6 「再点一次」的倒计时（3 秒）
    QVector<AsmPickSlotRow> m_vecPickRows;  // 20261013 ZJH Q9c-T6 表上这一份（选中行是不是示教过）
    int m_nArmedSlot = -1;                 // 20261013 ZJH Q9c-T6 上膛的槽（−1 = 没上膛）
    bool m_bLastClearSlotOk = false;       // 20261013 ZJH Q9c-T6 最近一次清槽成没成（用例读）
    bool m_bPickSized = false;             // 20261013 ZJH Q9c-T6 列宽量过了（只量一次）
    QString m_strSlotNoteOwner;          // 20261013 ZJH Q9c-T6 结论是哪个品种的（20261102 ZJH 第 2 刀：哪份引擎变量的 owner，换了清掉；空 = 结论不属于哪份）
    QLabel* m_pRefHead = nullptr;          // 20261102 ZJH 第 2 刀 P1：基准段的标题（只在「拍照定位·对象」页、有目标+对象位置时上屏）
    AsmRefPanel* m_pRefPanel = nullptr;    // 20261102 ZJH 基准面板（与向导第 4 步共用）
    QLabel* m_pRefNote = nullptr;          // 20261102 ZJH 最近一次设基准的结论
};

}  // namespace quartz::ui
