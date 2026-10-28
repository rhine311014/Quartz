#pragma once
// 20260914 ZJH M1-T7c（总体计划「FlowListView 向导视图」）：编辑器左栏下半的流程列表——按拓扑序一行一个节点：
// 序号 / 色点 + 名 / 结果 / 耗时。与画布**双向同步选中**：点列表 → 画布选中那张卡片；画布选中 → 列表跟着高亮。
// 右键：运行到此 / 上移 / 下移 / 重命名 / 删除——本类只发信号，动作全由宿主转给画布（画布是唯一改模型的地方，
// 上移/下移在直线段里改边，见 FlowReorder）。行内容由 FlowListRows（纯函数）算好喂进来，本类只摆与转发
#include "FlowListRows.h"

#include <QString>
#include <QVector>
#include <QWidget>

class QTableWidget;
class QLabel;

namespace quartz::ui {

class EmptyState;   // 20261028 ZJH P3-g：空状态

class FlowListView : public QWidget {
    Q_OBJECT
public:
    explicit FlowListView(QWidget* pParent = nullptr);

    // 20260914 ZJH 全量刷新。尽量保住当前选中（按名字找回来）
    void setRows(const QVector<FlowListRow>& vecRows);
    // 20260914 ZJH 画布选中变化 → 列表跟着高亮（不回发 nodeSelected，免得两边互相触发）。空串 = 清选中
    void setCurrentNode(const QString& strNode);
    QString currentNode() const;
    // 20260925 ZJH A6：底部常驻一行——本地试跑的整条合计（对应阿丘流程栏底部的「流程总耗时」）。
    // 空串 = 不显示。流程为空时底部照旧显示「还没有节点…」，这一行让位
    // （20261028 ZJH P3-g：流程为空时表格位整个换成空状态「还没有节点」，不再是底部一行字）
    void setFooter(const QString& strText, ResultTone tone);

signals:
    void nodeSelected(const QString& strNode);     // 用户在列表里点了一行（空串 = 取消选中）
    void runToNodeRequested(const QString& strNode);
    void runOnlyNodeRequested(const QString& strNode);   // 20260918 ZJH 用户 09-18「单个节点运行」：与画布卡片上的运行键同一语义
    void moveUpRequested(const QString& strNode);
    void moveDownRequested(const QString& strNode);
    void renameRequested(const QString& strNode);
    void deleteRequested(const QString& strNode);
    // 20260925 ZJH A4：右键「停用/启用本节点」。bEnable = 要设成的值。宿主转给 FlowCanvas::setNodeEnabledInteractive
    void enableToggleRequested(const QString& strNode, bool bEnable);

protected:
    void contextMenuEvent(QContextMenuEvent* pEvent) override;

private:
    QString nodeAtRow(int nRow) const;
    void    repaintTheme();
    void    applyFooter();   // 20260925 ZJH A6：按 m_vecRows / m_strFooter 摆底部那一行

    QTableWidget*        m_pTable = nullptr;
    QLabel*              m_pHint = nullptr;
    EmptyState*          m_pEmpty = nullptr;   // 20261028 ZJH P3-g：流程里没有节点时代替表格
    QVector<FlowListRow> m_vecRows;
    QString              m_strFooter;                       // 20260925 ZJH A6：底部那一行（setRows 重摆时要还原它）
    ResultTone           m_footerTone = ResultTone::Dim;    // 20260925 ZJH A6：那一行的字色档位（换主题时重新取色）
    bool                 m_bSettingCurrent = false;   // setCurrentNode 期间挡住 itemSelectionChanged 的回发
};

}
