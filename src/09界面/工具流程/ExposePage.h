#pragma once
// ============================================================================
// 20261015 ZJH Q13c-T4「配方参数和结果」页（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R8，照 MERLIC「MVApp 参数和结果」面板）：
// 挂在工具流程面板的页签上（同「图像源」页）。上沿「添加 ▾」「删除」与一行说明；下面两张表——配方参数、配方结果，
// 列 = 类型 | 位号 | 名字 | 引用（工位 · 节点 · 显示名）| 值 | 说明。本工位的行在格里直接改名字、改位号、改类型（类型格是下拉，只列能改成的）；
// 别的工位的行只读（撤销栈跟着编辑器开着的工位走）。核对出问题的行标红、说明列写原因。本部件不写任何东西：只发信号，编辑器经守卫写进方案（一步可撤销）
// ============================================================================
#include "ExposePageRows.h"

#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;  // 20261015 ZJH 前置声明：说明行
class QMenu;  // 20261015 ZJH 前置声明：「添加 ▾」的菜单
class QShowEvent;  // 20261015 ZJH 前置声明：showEvent 的参数
class QTableWidget;  // 20261015 ZJH 前置声明：两张表
class QTableWidgetItem;  // 20261015 ZJH 前置声明：表格的格
class QToolButton;  // 20261015 ZJH 前置声明：添加 / 删除按钮

namespace quartz::ui {  // 20261015 ZJH 界面层命名空间

// 20261015 ZJH 「配方参数和结果」页：只显示与发信号，不直接写方案
class ExposePage : public QWidget {
    Q_OBJECT  // 20261015 ZJH 要发信号、要 tr
public:
    explicit ExposePage(QWidget* pParent = nullptr);  // 20261015 ZJH 构造：按钮条、说明行、两张表

    // 20261015 ZJH 换内容（编辑、撤销、换工位、改参之后）：模型没变不重建（开着的单元格编辑不被打断）
    void setModel(const ExposePageModel& model);
    // 20261015 ZJH 只换某工位结果行的值与说明——产线记录流 100 ms 一条：就地改两列，不重建、不发信号；按节点 + 引用认项
    void updateValues(const QString& strStation, const QVector<vision::ExposedValue>& vecValues);
    const ExposePageModel& model() const { return m_model; }  // 20261015 ZJH 此刻的模型（用例读）

    // ---- 20261015 ZJH 用例口（与用户在表里改 / 点按钮同一条路）----
    enum Column { ColType = 0, ColSlot, ColName, ColRef, ColValue, ColNote, ColCount };   // 20261015 ZJH 列
    int rowOf(bool bParam, const QString& strName) const;                 // 20261015 ZJH 按名字找行（没有 = -1）
    QString cellText(bool bParam, int nRow, int nCol) const;              // 20261015 ZJH 某格的字（越界 = 空）
    QString cellTip(bool bParam, int nRow, int nCol) const;               // 20261015 ZJH 某格的悬停提示（越界 = 空）
    bool cellEditable(bool bParam, int nRow, int nCol) const;             // 20261015 ZJH 某格能不能在表里改
    bool editName(bool bParam, int nRow, const QString& strName);         // 20261015 ZJH 名字格里输入并提交（不能改 = 假）
    bool editSlot(bool bParam, int nRow, const QString& strSlot);         // 20261015 ZJH 位号格里输入并提交（不能改 = 假）
    bool editType(bool bParam, int nRow, const QString& strType);         // 20261015 ZJH Q13c 评审 B-I2：类型下拉里选一个并提交（不能改 / 不在可选里 = 假）
    // 20261015 ZJH Q13c 评审 B-I5 / B-I6：像用户那样改格子文字——经 itemChanged、排到下一拍再提交（调用方要泵事件）；不能改 = 假
    bool typeIntoCell(bool bParam, int nRow, int nCol, const QString& strText);
    bool removeRowAt(bool bParam, int nRow);                              // 20261015 ZJH 选中这一行、点「删除」（不能改 = 假）
    bool addCand(int nIndex);                                             // 20261015 ZJH 「添加」菜单里选第 nIndex 个候选（越界 = 假）
    QString hintText() const;                                             // 20261015 ZJH 上沿那行说明
    int rebuildCount() const { return m_nRebuilds; }                      // 20261015 ZJH 整表重建过几次

signals:
    // 20261015 ZJH strNode = 方案里的节点名；bParam = 参数 / 结果；strRef = 参数键 / 字段名；nItem = 节点内序号（Q13c 评审 A-M5：同一引用开放两次也认得出）
    void renameRequested(const QString& strNode, bool bParam, const QString& strRef, int nItem, const QString& strName);  // 20261015 ZJH 改名
    void slotRequested(const QString& strNode, bool bParam, const QString& strRef, int nItem, int nSlot);                 // 20261015 ZJH 改位号
    void typeRequested(const QString& strNode, bool bParam, const QString& strRef, int nItem, const QString& strType);    // 20261015 ZJH 改类型（Q13c 评审 B-I2）
    void removeRequested(const QString& strNode, bool bParam, const QString& strRef, int nItem);                          // 20261015 ZJH 删除（取消开放）
    void addRequested(const QString& strNode, bool bParam, const QString& strRef);                                        // 20261015 ZJH 添加（开放）
    void shown();   // 20261015 ZJH Q13c 评审 A-I2：页面露出来——编辑器按此刻的方案重出一遍（节点设置窗口这类别处改的参数值跟上）

protected:
    void showEvent(QShowEvent* pEvent) override;   // 20261015 ZJH 露出来时发 shown

private:
    // 20261015 ZJH Q13c 评审 A-Q2 / B-Q2：一行的身份——排到下一拍的提交按它找行（中间表若被重灌、重排，按行号会落到别的行上）
    struct RowId {
        bool    bParam = true;   // 20261015 ZJH 哪张表
        QString strStation;      // 20261015 ZJH 工位
        QString strNode;         // 20261015 ZJH 节点
        QString strRef;          // 20261015 ZJH 引用
        int     nItem = -1;      // 20261015 ZJH 节点内序号
    };
    RowId idOf(bool bParam, int nRow) const;                                  // 20261015 ZJH 某行的身份（越界 = 空身份）
    int rowById(const RowId& id) const;                                       // 20261015 ZJH 按身份找行（没有 = -1）
    void rebuild();                                                           // 20261015 ZJH 按模型重灌两张表、说明、按钮
    void fillTable(QTableWidget* pTable, const QVector<ExposeRow>& vecRows);  // 20261015 ZJH 灌一张表
    void onItemChanged(bool bParam, QTableWidgetItem* pItem);                 // 20261015 ZJH 用户在格里改完：排到下一拍再提交（避开表在自己的信号里被重灌）
    void commitEdit(const RowId& id, int nCol, const QString& strText);       // 20261015 ZJH 提交一格（发信号）；编辑器拒了的格按模型改回来
    void syncCellsFromModel();                                                // 20261015 ZJH 名字 / 位号 / 类型格按模型改回来（不发信号）
    void fillAddMenu();                                                       // 20261015 ZJH 「添加 ▾」的菜单（每次弹出前按候选重填）
    void onRemove();                                                          // 20261015 ZJH 「删除」
    void setHint(const QString& strText, bool bError);                        // 20261015 ZJH 说明行
    QString defaultHint() const;                                              // 20261015 ZJH 没出错时的说明（数量、问题数、读不了的、怎么开放）
    QTableWidget* tableOf(bool bParam) const { return bParam ? m_pParams : m_pResults; }   // 20261015 ZJH 哪张表
    const QVector<ExposeRow>& rowsOf(bool bParam) const { return bParam ? m_model.vecParams : m_model.vecResults; }   // 20261015 ZJH 哪张表的行

    ExposePageModel m_model;                 // 20261015 ZJH 此刻的模型
    QTableWidget*   m_pParams = nullptr;     // 20261015 ZJH 配方参数表
    QTableWidget*   m_pResults = nullptr;    // 20261015 ZJH 配方结果表
    QToolButton*    m_pBtnAdd = nullptr;     // 20261015 ZJH 「添加 ▾」（点了即弹菜单）
    QMenu*          m_pAddMenu = nullptr;    // 20261015 ZJH 「添加」的菜单（弹出前重填）
    QToolButton*    m_pBtnRemove = nullptr;  // 20261015 ZJH 「删除」
    QLabel*         m_pHint = nullptr;       // 20261015 ZJH 说明行
    bool            m_bFilling = false;      // 20261015 ZJH 正在灌表 / 程序改格（不当作用户编辑）
    int             m_nRebuilds = 0;         // 20261015 ZJH 整表重建次数（用例看）
    friend class ExposeTypeDelegate;         // 20261015 ZJH 类型格的下拉要读那一行能改成的类型
};

}  // namespace quartz::ui
