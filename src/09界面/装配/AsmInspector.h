#pragma once
// ============================================================================
// 20261011 ZJH Q2a-T8 检查器（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）：
// 调机态右栏的「检查器」页（装配工位才有），显示阶段板 / 流程清单选中的主干工步——
//   抬头（第几轮、时刻、结论）→ 名称与锁定 → 实现说明 → 上次用的参数（现在改过的标出来）→ 上次输入 → 上次输出 → 附加内容
//   →「用上次输入重放」与差异（变了的行标色）→ 最近改动（审计里这个节点的参数改动，最近 10 条）。
// 参数照旧在「参数」页改（改了就生效），这里只看「上次用的」与「现在的」差在哪。
// 数据全经组合根的钩子取（胶囊 / 重放 / 参数镜像 / 审计）；上屏时每秒看一次胶囊轮次变没变，变了才重画（不闪）。各段文字由 AsmInspectorRows 出
// ============================================================================
#include "AsmInspectorRows.h"   // 各段文字
#include "AssemblyHooks.h"      // 钩子

#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;
class QTimer;

namespace quartz::ui {

class AsmInspector : public QWidget {
    Q_OBJECT
public:
    explicit AsmInspector(QWidget* pParent = nullptr);
    void setHooks(const AssemblyHooks& hooks);                                     // 组合根的钩子（为空的段如实说「没接上」）
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);  // 换装配工位（定义给附加内容的超限值）
    void setNode(const QString& strNode);                                          // 换工步（空 = 没选）
    QString node() const { return m_strNode; }
    void refresh();                                                                // 立刻重取（胶囊、参数、审计）

    // ---- 20261011 ZJH 用例（与用户点按钮同一条路）----
    bool clickReplay();                                  // 按「用上次输入重放」；按钮灰着返回假
    bool replayOk() const { return m_bReplayOk; }        // 最近一次重放成没成
    QStringList changedKeys() const { return m_lstChanged; }   // 最近一次重放与在线不同的字段
    QStringList changedParamKeys() const;                // 参数表里标出来（现在改过）的键
    int inputRowCount() const;                           // 上次输入的行数
    int outputRowCount() const;                          // 上次输出的行数
    QString headText() const;                            // 抬头全文

protected:
    void showEvent(QShowEvent* pEvent) override;   // 上屏：立刻取一次、开始定时
    void hideEvent(QHideEvent* pEvent) override;   // 下屏：停定时

private:
    void onReplay();                                                                // 按了重放
    void pollCapsule();                                                             // 定时看胶囊变没变
    void refreshParams();                                                           // 只重算参数表（重放前调：镜像可能刚改过）
    static void fillTable(QTableWidget* pTable, const QVector<AsmFieldRow>& rows);  // 填一张「键 · 值」表（变了的行标色）

    AssemblyHooks m_hooks;                 // 组合根的钩子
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
};

}  // namespace quartz::ui
