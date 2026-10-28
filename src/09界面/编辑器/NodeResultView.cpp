#include "NodeResultView.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace quartz::ui {

NodeResultView::NodeResultView(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 4, 4)
    m_pHint = new QLabel(this);
    m_pHint->setTextFormat(Qt::PlainText);
    m_pHint->setWordWrap(true);
    pLay->addWidget(m_pHint);
    m_pTree = new QTreeWidget(this);
    m_pTree->setColumnCount(4);
    m_pTree->setHeaderLabels({tr("输出"), tr("类型"), tr("试跑值"), tr("单位")});
    m_pTree->setRootIsDecorated(false);
    m_pTree->setSelectionMode(QAbstractItemView::SingleSelection);
    // 20260925 ZJH 列宽：按内容量一次（填完之后），不开 ResizeToContents——那个每加一行重摆一次（本项目已有卡死教训）
    m_pTree->header()->setSectionResizeMode(QHeaderView::Interactive);
    pLay->addWidget(m_pTree, 1);
    showRows(QString(), {}, false);
}

void NodeResultView::showRows(const QString& strNode, const QVector<NodeResultRow>& vecRows, bool bHasRun) {
    m_pTree->clear();
    if (strNode.isEmpty()) {
        m_pHint->setText(tr("选中一个节点，这里列出它的全部输出和上一次试跑的值"));
        return;
    }
    if (vecRows.isEmpty()) {
        m_pHint->setText(tr("「%1」没有声明输出字段").arg(strNode));
        return;
    }
    // 20260925 ZJH 值为空时说清为什么：没试跑过，还是这次试跑没跑到它
    m_pHint->setText(bHasRun ? tr("「%1」的输出 · 值取自上一次本地试跑；引用时写「%1.字段名」").arg(strNode)
                             : tr("「%1」的输出 · 点「试跑一帧」或「运行到此」后显示值").arg(strNode));
    for (const NodeResultRow& r : vecRows) {
        const QString strName = r.strDisplay.isEmpty() ? r.strField : tr("%1（%2）").arg(r.strDisplay, r.strField);
        auto* pItem = new QTreeWidgetItem(m_pTree, {strName, r.strType, r.strValue, r.strUnit});
        pItem->setToolTip(0, strNode + QLatin1Char('.') + r.strField);   // 引用时写的就是这个
        pItem->setToolTip(2, r.strValueTip.isEmpty() ? r.strValue : r.strValueTip);   // 多值逐个带序号列全（20260928 ZJH ⑤a）
        if (!r.strTypeTip.isEmpty()) pItem->setToolTip(1, r.strTypeTip);               // 同轴字段同序的说明（⑤a）
    }
    for (int i = 0; i < m_pTree->columnCount(); ++i) m_pTree->resizeColumnToContents(i);   // 填完量一次
}

}
