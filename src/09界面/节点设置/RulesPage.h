#pragma once
// 20260929 ZJH P5e-3（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §1 P5e、裁定 P5-p / P5-q / P5-s）：
// 「规则」页——计算节点的规则表编辑器。只计算节点显示。（20261111 ZJH S5：原节点设置窗口的页，S1 搬进了主界面工作区；下面的「窗口」指宿主。）
//   表格：名称 / 表达式 / 下限 / 上限 / 级别 / 单位 / 试算值 / 试算判定；表下一行表达式编辑框 +「插入字段…」（光标处插 {节点.字段}）
//   逐行检查与计算节点同一份解析（CalcRulesTable::checkRows）：有毛病的格标红、消息行说是哪一条哪一栏，表达式语法错把光标放到出错处
//   整张表写对了才写回（裁定 P5-p：节点设置窗口是热更新进运行中方案的，写一半的表达式写回去产线这一件就是配置错 NG）
//   写回后窗口自动运行到此（只跑本节点、上游用上一轮结果）= 试算，结果回来窗口喂 setTrial（裁定 P5-q）
//   原文整段写坏 / 表格装不下的原文：只给原文编辑（裁定 P5-s）；「原文…」也可以随时切过去手改
// 分层：写回、选字段、试算的数据都经注入（同判定页 / 输出页的做法），本类不认识 Solution
#include "CalcRulesTable.h"

#include <QHash>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <QWidget>
#include <functional>

class QLabel;  // 20261031 ZJH 前向声明：标签（消息行）
class QLineEdit;  // 20261031 ZJH 前向声明：单行编辑框（选中行的表达式）
class QPlainTextEdit;  // 20261031 ZJH 前向声明：多行编辑框（原文）
class QPushButton;     // 20261031 ZJH 前向声明：按钮
class QStackedWidget;  // 20261031 ZJH 前向声明：两页叠放（表格页 / 原文页）
class QTableWidget;    // 20261031 ZJH 前向声明：规则表格

namespace quartz::ui {

// 20261031 ZJH 「规则」页（20261111 ZJH S5：原节点设置窗口的页，现在工作区用）：计算节点的规则表编辑器，整张表写对了才写回方案
class RulesPage : public QWidget {
    Q_OBJECT
public:
    // 20260929 ZJH 把规则原文写回方案（setParam("rules")）。返回成不成，失败原因写进 pErr
    using SaveFn = std::function<bool(const QString& strJson, QString* pErr)>;
    // 20260929 ZJH 弹选字段窗：返回真 = 选了，*pstrNode / *pstrField 是选中的节点与字段（窗口给候选：计算规则要的数 / 文字 / 真假或它们的列表）
    using PickFn = std::function<bool(QWidget* pParent, QString* pstrNode, QString* pstrField)>;

    explicit RulesPage(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭表格页、原文页与消息行，接好信号

    void setSaveFn(SaveFn fn) { m_fnSave = std::move(fn); }  // 20261031 ZJH 注入写回函数（把原文写进方案）
    void setPickFn(PickFn fn) { m_fnPick = std::move(fn); }  // 20261031 ZJH 注入选字段函数（「插入字段…」用）
    // 20260929 ZJH 换节点 / 方案里的规则被别处改了：窗口喂原文。没写回的改动作废（以方案为准）
    void setRules(const QString& strNode, const QString& strJson);
    // 20260929 ZJH 本地运行完：窗口喂这一轮的标量表（试算栏读本节点的检查项）；表格有没写回的改动时试算栏写「—」（那一轮跑的不是这张表）
    void setTrial(const QHash<QString, QVariantList>& mapScalars);
    // 20260929 ZJH 当前在编辑的原文（用例 / 冒烟驱动看）：表格模式下是表格转出来的，原文模式下是原文框里的
    QString currentJson() const;
    bool isRawMode() const;       // 20260929 ZJH 是不是在原文编辑
    bool hasPending() const { return m_bDirty; }   // 20260929 ZJH 有没写回的改动（有毛病没写进去）
    // 20261111 ZJH S1：只读态（主界面里没「改参数」权限 / 参数锁定 / 生产态时）——表格、按钮、编辑框都不让改，消息行说原因；窗口不调它 = 原行为
    void setReadOnly(bool bReadOnly, const QString& strWhy);
    bool isReadOnly() const { return m_bReadOnly; }   // 20261111 ZJH S1：此刻是不是只读（用例看）
    QString messageText() const;   // 20261111 ZJH S1：消息行此刻的字（用例看写回被拒的原因）
    // 20261111 ZJH S1：宿主说法——主界面里「试跑」才更新试算栏（窗口里是「运行到此」）；真 = 提示与写回消息换成试跑说法
    void setRunWordingTrial(bool bTrial) { m_bTrialWording = bTrial; }

signals:
    // 20260929 ZJH 写回成功：窗口据此自动运行到此（试算），并发 paramCommitted 让编辑器 / 运行画面刷新
    void rulesCommitted(const QString& strJson);

private:
    void rebuildTable();                        // 按 m_vecRows 重摆表格（灌表时挡住 itemChanged）
    void readRowFromTable(int nRow);            // 表格里改了一格：读回 m_vecRows[nRow]
    void checkAndCommit();                      // 逐行检查、标红；全对就写回
    void paintChecks(const QVector<RowCheck>& vecChecks);   // 有毛病的格标红、消息行说第一处
    void paintTrial();                          // 试算栏两格
    void syncExprEditor();                      // 选中行变了：表达式编辑框跟着
    void paintExprEditor();                     // 选中行的表达式有毛病时编辑框描红边（选中高亮会盖住那一格的红底）
    void onAdd();  // 20261031 ZJH 「添加」：追加一条空规则并选中
    void onRemove();  // 20261031 ZJH 「删除」：删掉选中的那条
    void onMove(int nDelta);                    // 20261031 ZJH 「上移 / 下移」：nDelta 为 -1 上移、1 下移
    void onInsertField();                       // 20261031 ZJH 「插入字段…」：选上游字段插到光标处
    void onToggleRaw();  // 20261031 ZJH 「原文… / 表格」：两种模式来回切
    void onRawCommit();                         // 原文框「写回」：原文要拆得开才写（写不进去的原文不写回，同 P5-p）
    void setMessage(const QString& strText, bool bError);  // 20261031 ZJH 写消息行，bError 为真用错误色
    QString idleHint() const;                   // 20261111 ZJH S1：没有毛病、没有写回消息时摆的那句（只读态说原因，主界面说试跑说法）
    void applyReadOnly();                       // 20261111 ZJH S1：按只读态刷新各控件的可用性

    QStackedWidget* m_pStack = nullptr;         // 表格页 / 原文页
    QTableWidget*   m_pTable = nullptr;         // 20261031 ZJH 规则表格（名称到试算判定共八列）
    QLineEdit*      m_pExprEdit = nullptr;      // 选中行的表达式（光标位置给「插入字段…」用）
    QPushButton*    m_pBtnAdd = nullptr;        // 20261031 ZJH 「添加」按钮
    QPushButton*    m_pBtnRemove = nullptr;     // 20261031 ZJH 「删除」按钮（危险语气）
    QPushButton*    m_pBtnUp = nullptr;         // 20261031 ZJH 「上移」按钮
    QPushButton*    m_pBtnDown = nullptr;       // 20261031 ZJH 「下移」按钮
    QPushButton*    m_pBtnPick = nullptr;       // 20261031 ZJH 「插入字段…」按钮
    QPushButton*    m_pBtnRaw = nullptr;        // 20261031 ZJH 「原文… / 表格」切换按钮
    QPlainTextEdit* m_pRawEdit = nullptr;       // 原文编辑
    QPushButton*    m_pBtnRawSave = nullptr;    // 20261031 ZJH 「写回原文」按钮
    QLabel*         m_pMessage = nullptr;       // 消息行：第一处毛病 / 已写回 / 原文坏在哪

    QString          m_strNode;                 // 这一页编辑的计算节点（试算栏按它取检查项）
    QVector<RuleRow> m_vecRows;                 // 表格的数据
    QVector<RowCheck> m_vecLastChecks;          // 最近一次检查的结果（换选中行时给表达式编辑框描边用）
    QHash<QString, QVariantList> m_mapTrial;    // 上一轮的标量表
    SaveFn           m_fnSave;                  // 20261031 ZJH 注入的写回函数，没注入时写回报内部错误
    PickFn           m_fnPick;                  // 20261031 ZJH 注入的选字段函数，没注入时「插入字段…」不可用
    bool             m_bLoading = false;        // 灌表时挡住 itemChanged，免得灌一半就写回
    bool             m_bDirty = false;          // 有没写回的改动
    bool             m_bReadOnly = false;       // 20261111 ZJH S1：只读态
    QString          m_strReadOnlyWhy;          // 20261111 ZJH S1：只读的原因（消息行说）
    bool             m_bTrialWording = false;   // 20261111 ZJH S1：消息用「试跑」说法（主界面）
};

}
