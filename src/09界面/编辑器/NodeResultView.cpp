#include "NodeResultView.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：上面一行提示，下面一张字段表
NodeResultView::NodeResultView(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);  // 20261031 ZJH 竖排布局，本部件自己当容器
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 4, 4)
    m_pHint = new QLabel(this);          // 20261031 ZJH 顶部提示行
    m_pHint->setTextFormat(Qt::PlainText);  // 20261031 ZJH 按纯文本显示，节点名里的尖括号不会被当成标记
    m_pHint->setWordWrap(true);             // 20261031 ZJH 长句换行而不撑宽
    pLay->addWidget(m_pHint);               // 20261031 ZJH 提示行放最上面
    m_pTree = new QTreeWidget(this);        // 20261031 ZJH 输出字段表
    m_pTree->setColumnCount(4);             // 20261031 ZJH 四列：输出、类型、试跑值、单位
    m_pTree->setHeaderLabels({tr("输出"), tr("类型"), tr("试跑值"), tr("单位")});  // 20261031 ZJH 列标题
    m_pTree->setRootIsDecorated(false);     // 20261031 ZJH 平铺列表，不画树的展开符号
    m_pTree->setSelectionMode(QAbstractItemView::SingleSelection);        // 20261031 ZJH 一次只选一行
    // 20260925 ZJH 列宽：按内容量一次（填完之后），不开 ResizeToContents——那个每加一行重摆一次（本项目已有卡死教训）
    m_pTree->header()->setSectionResizeMode(QHeaderView::Interactive);
    pLay->addWidget(m_pTree, 1);  // 20261031 ZJH 字段表占满剩余高度
    showRows(QString(), {}, false);  // 20261031 ZJH 起始状态：没有选中节点
}

// 20261031 ZJH 换成某个节点的输出字段，提示行按有没有试跑过说明值从哪来
void NodeResultView::showRows(const QString& strNode, const QVector<NodeResultRow>& vecRows, bool bHasRun) {
    m_pTree->clear();  // 20261031 ZJH 先清掉上一个节点的行
    // 20261031 ZJH 没有选中节点
    if (strNode.isEmpty()) {
        m_pHint->setText(tr("选中一个节点，这里列出它的全部输出和上一次试跑的值"));  // 20261031 ZJH 提示怎么用
        return;        // 20261031 ZJH 没有行可摆
    }
    // 20261031 ZJH 这个节点的算子没声明输出字段
    if (vecRows.isEmpty()) {
        m_pHint->setText(tr("「%1」没有声明输出字段").arg(strNode));  // 20261031 ZJH 点名说明
        return;  // 20261031 ZJH 没有行可摆
    }
    // 20260925 ZJH 值为空时说清为什么：没试跑过，还是这次试跑没跑到它
    m_pHint->setText(bHasRun ? tr("「%1」的输出 · 值取自上一次本地试跑；引用时写「%1.字段名」").arg(strNode)
                             : tr("「%1」的输出 · 点「试跑一帧」或「运行到此」后显示值").arg(strNode));
    // 20261031 ZJH 每个输出字段摆一行
    for (const NodeResultRow& r : vecRows) {
        const QString strName = r.strDisplay.isEmpty() ? r.strField : tr("%1（%2）").arg(r.strDisplay, r.strField);  // 20261031 ZJH 有显示名就写「显示名（字段名）」，否则只写字段名
        auto* pItem = new QTreeWidgetItem(m_pTree, {strName, r.strType, r.strValue, r.strUnit});                   // 20261031 ZJH 挂到表上，表接管它的释放
        pItem->setToolTip(0, strNode + QLatin1Char('.') + r.strField);   // 引用时写的就是这个
        pItem->setToolTip(2, r.strValueTip.isEmpty() ? r.strValue : r.strValueTip);   // 多值逐个带序号列全（20260928 ZJH ⑤a）
        if (!r.strTypeTip.isEmpty()) pItem->setToolTip(1, r.strTypeTip);               // 同轴字段同序的说明（⑤a）
    }
    for (int i = 0; i < m_pTree->columnCount(); ++i) m_pTree->resizeColumnToContents(i);   // 填完量一次
}

}
