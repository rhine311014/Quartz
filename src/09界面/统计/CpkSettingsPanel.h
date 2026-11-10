#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「CPK 设置」）：统计项清单 + 本配方规格同一张表。
// P1 就近挂在调机态检测工位「判定」步骤页的上下限总表下面（可折叠的一块，缺省收起；不新开窗口）；P3 搬进独立统计页。
//   · 一个工位一张表：统计项 | 单位 | LSL | USL | 门槛 | 删除。LSL / USL 空着 = 不限，门槛空着 = 1.33；
//   · 添加：下拉里挑这个工位见过的检查项（宿主给：记录库与运行时见过的 + 最近一次的），点「添加」；
//   · 改了就生效、不要应用按钮：每一步都经宿主的提交函数（宿主管权限、撤销登记、置脏、通知页签重算）。
//     统计项写方案（工位 extra）、规格写当前配方（方案 extra，存盘时写回配方文件）；删一条统计项连同本配方里它的规格一起删（一步撤销）。
// 本类不认识撤销栈与运行窗口；没接提交函数时直接写方案（用例单测本类用）
// 20261109 ZJH P2：候选三类（检查项 / 工具字段 / 对位结果），加进来的统计项照候选的种类；工具字段记下加进来的时刻、提示行说「从 HH:MM 起有数据」。
// 对位工位挂在调机六步页「④ 闭环试对」页底（AsmWizardPage::setLoopFootBlock），与检测工位那一块是同一个类的两个实例
// ============================================================================
#include "CpkStats.h"   // 20261109 ZJH 见过的检查项（CpkSeenItem）

#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QComboBox;          // 20261109 ZJH 前向声明：添加的下拉
class QLabel;             // 20261109 ZJH 前向声明：标题与提示行
class QPushButton;        // 20261109 ZJH 前向声明：「添加」
class QTableWidget;       // 20261109 ZJH 前向声明：表
class QTableWidgetItem;   // 20261109 ZJH 前向声明：表格的格子
class QToolButton;        // 20261109 ZJH 前向声明：折叠钮

namespace quartz::vision {
class Solution;   // 20261109 ZJH 前向声明：方案（读写统计项与规格）
}

namespace quartz::ui {

// 20261109 ZJH CPK 设置（一个工位的统计项 + 本配方规格）
class CpkSettingsPanel : public QWidget {
    Q_OBJECT
public:
    enum class Column { Item, Unit, Lsl, Usl, Target, Remove };   // 20261109 ZJH 表的列
    using WriteFn = std::function<bool(QString* pWhy)>;   // 20261109 ZJH 一步改动（写方案；交回假 = 没写、原因进 *pWhy）
    // 20261109 ZJH 宿主的提交：权限 / 撤销登记 / 通知都在这里；strText = 这一步的名字（撤销栈里显示），strMergeKey = 合并键（空 = 不合并）
    using CommitFn = std::function<bool(const QString& strText, const QString& strMergeKey, const WriteFn& fnWrite, QString* pWhy)>;
    // 20261109 ZJH 这个工位可加的取值（P1 见过的检查项；P2 起还有工具的数值输出、对位工位的对位结果——种类在 CpkSeenItem::eKind）
    using CandidatesFn = std::function<QVector<CpkSeenItem>(const QString& strStation)>;

    explicit CpkSettingsPanel(vision::Solution& sol, QWidget* pParent = nullptr);   // 20261109 ZJH 建标题行、表、提示行（缺省收起）

    void setCommitFn(CommitFn fn) { m_fnCommit = std::move(fn); }              // 20261109 ZJH 接上宿主的提交
    void setCandidatesFn(CandidatesFn fn) { m_fnCandidates = std::move(fn); }  // 20261109 ZJH 接上候选来源
    void setStation(const QString& strStation);    // 20261109 ZJH 换工位（同一个不重填）
    QString station() const { return m_strStation; }   // 20261109 ZJH 此刻的工位
    void setReadOnly(bool bReadOnly, const QString& strWhy);   // 20261109 ZJH 只读（没有改参数权限）：表不可改、添加 / 删除灰掉，原因写在提示行
    bool readOnly() const { return m_bReadOnly; }  // 20261109 ZJH 此刻只读没有
    void refresh();                                // 20261109 ZJH 按方案重填表与候选（换配方之后、改完之后；一律重填）
    void syncFromSolution();                       // 20261109 ZJH 方案可能被别处改了（撤销、改参数之后的统一通知）：这个工位的统计项 / 规格真变了才重填（不冲掉下拉里正选着的）
    void setExpanded(bool bExpanded);              // 20261109 ZJH 展开 / 收起（收起只剩标题行）
    bool expanded() const { return m_bExpanded; }  // 20261109 ZJH 此刻展开没有

    // ---- 用例口（与用户点 / 敲同一条路）----
    int rowCount() const;                                             // 20261109 ZJH 行数
    QString cellText(int nRow, Column eCol) const;                    // 20261109 ZJH 某格的字（越界 = 空）
    bool editCell(int nRow, Column eCol, const QString& strText);     // 20261109 ZJH 在格子里敲字回车（只 LSL / USL / 门槛可敲；交回写成没有）
    bool removeRow(int nRow);                                         // 20261109 ZJH 点这一行的「删除」
    QStringList candidateTexts() const;                               // 20261109 ZJH 添加下拉里的候选（显示的字）
    bool addCandidate(int nIndex);                                    // 20261109 ZJH 下拉选第 n 个、点「添加」
    QString hintText() const;                                         // 20261109 ZJH 提示行的字（没露 = 空）
    QString titleText() const;                                        // 20261109 ZJH 标题的字（「CPK 统计项（N）」）
    QToolButton* toggleButton() const { return m_pToggle; }           // 20261109 ZJH 折叠钮
    QComboBox* addCombo() const { return m_pAddCombo; }               // 20261109 ZJH 添加的下拉
    QPushButton* addButton() const { return m_pBtnAdd; }              // 20261109 ZJH 「添加」
    QTableWidget* table() const { return m_pTable; }                  // 20261109 ZJH 表

signals:
    void expandedChanged(bool bExpanded);   // 20261109 ZJH 展开 / 收起了（宿主据此重摆判定页）

private:
    void rebuildCandidates();                         // 20261109 ZJH 按候选来源重填添加下拉（已加的不列）
    bool commit(const QString& strText, const QString& strMergeKey, const WriteFn& fnWrite);   // 20261109 ZJH 经宿主（没接就直接）写一步；写不成在提示行说原因、表按方案退回
    void onItemChanged(QTableWidgetItem* pItem);      // 20261109 ZJH 格子改了（用户敲完回车 / 离开）
    void showHint(const QString& strText);            // 20261109 ZJH 提示行说一句（空 = 藏起）
    void refreshToggleIcon();                         // 20261109 ZJH 折叠钮的图标（▸ / ▾ 用图标，不用字形）

    vision::Solution& m_sol;               // 20261109 ZJH 方案（组合根那一份）
    CommitFn m_fnCommit;                   // 20261109 ZJH 宿主的提交（空 = 直接写）
    CandidatesFn m_fnCandidates;           // 20261109 ZJH 候选来源（空 = 没有候选）
    QString m_strStation;                  // 20261109 ZJH 此刻的工位
    bool m_bReadOnly = false;              // 20261109 ZJH 只读
    QString m_strReadOnlyWhy;              // 20261109 ZJH 只读的原因
    bool m_bExpanded = false;              // 20261109 ZJH 展开（缺省收起：判定页的图与上下限总表不被挤小）
    bool m_bFilling = false;               // 20261109 ZJH 正在重填表（此间格子的改动信号不当成用户改的）
    QString m_strFilledSig;                // 20261109 ZJH 上一次重填时的「工位 + 统计项 + 规格 + 只读」签名（syncFromSolution 比它）
    QString fillSignature() const;         // 20261109 ZJH 此刻方案对应的签名
    QVector<CpkSeenItem> m_vecCandidates;  // 20261109 ZJH 下拉里的候选（与下拉项平行）
    QToolButton* m_pToggle = nullptr;      // 20261109 ZJH 折叠钮
    QLabel* m_pTitle = nullptr;            // 20261109 ZJH 标题「CPK 统计项（N）」
    QComboBox* m_pAddCombo = nullptr;      // 20261109 ZJH 添加的下拉
    QPushButton* m_pBtnAdd = nullptr;      // 20261109 ZJH 「添加」
    QWidget* m_pBody = nullptr;            // 20261109 ZJH 展开时露的那一块（表 + 提示行）
    QTableWidget* m_pTable = nullptr;      // 20261109 ZJH 表
    QLabel* m_pHint = nullptr;             // 20261109 ZJH 提示行（写不成的原因、只读原因）
};

}   // namespace quartz::ui
