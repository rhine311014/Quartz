#pragma once
// 20260914 ZJH M1-T7c（总体计划「FlowListView 向导视图」）：编辑器左栏下半的流程列表——按拓扑序一行一个节点：
// 序号 / 色点 + 名 / 结果 / 耗时。与画布**双向同步选中**：点列表 → 画布选中那张卡片；画布选中 → 列表跟着高亮。
// 右键：运行到此 / 上移 / 下移 / 重命名 / 删除——本类只发信号，动作全由宿主转给画布（画布是唯一改模型的地方，
// 上移/下移在直线段里改边，见 FlowReorder）。行内容由 FlowListRows（纯函数）算好喂进来，本类只摆与转发
#include "FlowListRows.h"

#include <QString>
#include <QVector>
#include <QWidget>

class QTableWidget;  // 20261031 ZJH 前置声明：只用指针，免得头文件拖进整个表格控件
class QLabel;        // 20261031 ZJH 前置声明：底部提示行

namespace quartz::ui {

class EmptyState;   // 20261028 ZJH P3-g：空状态

// 20261031 ZJH 流程清单部件：只摆行与发信号，改模型的事由接信号的宿主去做
class FlowListView : public QWidget {
    Q_OBJECT
public:
    explicit FlowListView(QWidget* pParent = nullptr);  // 20261031 ZJH 建表格、空状态与底部提示行，并接好选中 / 双击 / 换主题

    // 20260914 ZJH 全量刷新。尽量保住当前选中（按名字找回来）
    void setRows(const QVector<FlowListRow>& vecRows);
    // 20260914 ZJH 画布选中变化 → 列表跟着高亮（不回发 nodeSelected，免得两边互相触发）。空串 = 清选中
    void setCurrentNode(const QString& strNode);
    QString currentNode() const;  // 20261031 ZJH 当前选中行的节点名，没有选中返回空串
    // 20260925 ZJH A6：底部常驻一行——本地试跑的整条合计（对应阿丘流程栏底部的「流程总耗时」）。
    // 空串 = 不显示。流程为空时底部照旧显示「还没有节点…」，这一行让位
    // （20261028 ZJH P3-g：流程为空时表格位整个换成空状态「还没有节点」，不再是底部一行字）
    void setFooter(const QString& strText, ResultTone tone);
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」）：宿主（工具流程区）接管——顶上「流程」与底部合计让给宿主
    // （它有「工具流程」标题条与缩放条里的合计），空状态改说「在下面的工具库加」；false = 独立编辑器左栏的老样子
    void setHosted(bool bHosted);
    bool hosted() const { return m_bHosted; }                 // 20261104 ZJH 用例看
    int rowCount() const { return static_cast<int>(m_vecRows.size()); }   // 20261104 ZJH 用例：几行（= 工具数）
    FlowListRow row(int nRow) const;                          // 20261104 ZJH 用例：某一行的数据（越界 = 空行）
    bool clickRow(int nRow);                                  // 20261104 ZJH 用例口：与鼠标点一行同一条路（选中这一行 + rowClicked）；越界 = 假
    bool doubleClickRow(int nRow);                            // 20261104 ZJH 用例口：与鼠标双击一行同一条路；越界 = 假
    QTableWidget* table() const { return m_pTable; }          // 20261104 ZJH 用例：表本体（真鼠标事件发给它的视口）
    int dropIndicatorRow() const { return m_nDropRow; }       // 20261104 ZJH 用例：拖动中插入线画在哪一行下面（-1 = 没在拖）

signals:
    void nodeSelected(const QString& strNode);     // 用户在列表里点了一行（空串 = 取消选中）
    // 20261104 ZJH S2：鼠标点了一行（点已选中的那行也发；选中变化走 nodeSelected）——宿主当成「在工具流程上点了它」（停在步骤页上时换回工作区）
    void rowClicked(const QString& strNode);
    // 20261104 ZJH S2：双击一行 = 画布上双击这个工具（编辑器选中它、没建过模的模板类直接进框选）；原来双击是只运行本节点，那件事留在右键
    //（20261104 ZJH P1 评审第 9 条：只在宿主接管 setHosted(true) 时这样；独立编辑器左栏双击照旧发 runOnlyNodeRequested）
    void nodeActivated(const QString& strNode);
    // 20261104 ZJH S2：从工具库拖来一个工具落在清单上——插到落点那一行的工具后面（落在空白 / 清单空着 = 插到最后；同工具流程画布上的拖放）
    void toolDropped(const QString& strType, const QString& strAnchor);
    void runToNodeRequested(const QString& strNode);     // 20261031 ZJH 右键「运行到此」：从头跑到这个节点为止
    void runOnlyNodeRequested(const QString& strNode);   // 20260918 ZJH 用户 09-18「单个节点运行」：与画布卡片上的运行键同一语义
    void moveUpRequested(const QString& strNode);        // 20261031 ZJH 右键「上移」：请宿主与前一个节点换位
    void moveDownRequested(const QString& strNode);      // 20261031 ZJH 右键「下移」：请宿主与后一个节点换位
    void renameRequested(const QString& strNode);        // 20261031 ZJH 右键「重命名」：请宿主弹改名
    void deleteRequested(const QString& strNode);        // 20261031 ZJH 右键「删除」：请宿主删掉这个节点
    // 20260925 ZJH A4：右键「停用/启用本节点」。bEnable = 要设成的值。宿主转给 FlowCanvas::setNodeEnabledInteractive
    void enableToggleRequested(const QString& strNode, bool bEnable);

protected:
    void contextMenuEvent(QContextMenuEvent* pEvent) override;  // 20261031 ZJH 在行上右键弹出动作菜单，空白处不弹
    // 20261104 ZJH S2：工具库拖来的工具——表格视口上的拖放走事件过滤（落点认行），清单空着（空状态）时落在本部件上走下面三个（插到最后）
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;
    void dragEnterEvent(QDragEnterEvent* pEvent) override;
    void dragMoveEvent(QDragMoveEvent* pEvent) override;
    void dropEvent(QDropEvent* pEvent) override;

private:
    QString nodeAtRow(int nRow) const;  // 20261031 ZJH 行号换节点名，越界返回空串
    void    repaintTheme();  // 20261031 ZJH 主题换了：整表按新令牌重摆
    void    applyFooter();   // 20260925 ZJH A6：按 m_vecRows / m_strFooter 摆底部那一行

    void    applyRowHeights();   // 20261104 ZJH S2：按每行要画的东西（有没有上方那一行）定行高
    QTableWidget*        m_pTable = nullptr;   // 20261031 ZJH 节点列表表格（序 / 节点 / 结果 / 耗时四列）；20261104 ZJH S2：改成一列、每行由代理画成一张小卡片
    QLabel*              m_pTitle = nullptr;   // 20261104 ZJH S2：顶上「流程」标题（宿主接管时藏）
    QLabel*              m_pHint = nullptr;    // 20261031 ZJH 底部那一行：本地试跑的整条合计
    bool                 m_bHosted = false;    // 20261104 ZJH S2：宿主（工具流程区）接管着
    int                  m_nDropRow = -1;      // 20261104 ZJH S2：拖动中插入线画在哪一行下面（-1 = 没在拖；代理按它画）
    EmptyState*          m_pEmpty = nullptr;   // 20261028 ZJH P3-g：流程里没有节点时代替表格
    QVector<FlowListRow> m_vecRows;            // 20261031 ZJH 当前摆着的行，行号与它的下标一一对应
    QString              m_strFooter;                       // 20260925 ZJH A6：底部那一行（setRows 重摆时要还原它）
    ResultTone           m_footerTone = ResultTone::Dim;    // 20260925 ZJH A6：那一行的字色档位（换主题时重新取色）
    bool                 m_bSettingCurrent = false;   // setCurrentNode 期间挡住 itemSelectionChanged 的回发
};

}
