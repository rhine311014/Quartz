#include "CheckItemPanel.h"
#include <QBrush>
#include <QColor>
#include <QHeaderView>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cmath>

namespace quartz::ui {

CheckItemPanel::CheckItemPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20260904 ZJH 整块面板嵌进 MainWindow 底部 QDockWidget，留白交给 dock 自己的边框，这里不重复留

    // 20260904 ZJH 7 列起手行数为 0：真正的行数由 rebuild() 按过滤结果动态调整，构造时还没有数据可显示
    m_pTable = new QTableWidget(0, 7, this);
    m_pTable->setHorizontalHeaderLabels({
        QStringLiteral("名称"), QStringLiteral("来源"), QStringLiteral("实测"), QStringLiteral("下限"),
        QStringLiteral("上限"), QStringLiteral("单位"), QStringLiteral("结果")});
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20260904 ZJH 只读展示：检查项来自算子运行结果，界面不允许改
    m_pTable->horizontalHeader()->setStretchLastSection(true);      // 20260904 ZJH 最后一列（结果）拉伸吃满剩余宽度，其余列按内容宽度排布
    m_pTable->verticalHeader()->setVisible(false);                  // 20260904 ZJH 不需要行号列，省出横向空间给正文
    pLayout->addWidget(m_pTable);
}

void CheckItemPanel::setItems(const QVector<abi::CheckItem>& vecItems) {
    // 20260904 ZJH 节流器每 100 ms 推一次全量快照（不是增量）：整份存下来，rebuild() 里按当前过滤器重新筛一遍
    m_vecItems = vecItems;
    rebuild();
}

void CheckItemPanel::setNodeFilter(const QString& strNode) {
    if (m_strNodeFilter == strNode) return;   // 20260904 ZJH 没变化就不用重建；这个 setter 由选中变化触发，本身不高频，但判断成本几乎为零，顺手加上
    m_strNodeFilter = strNode;
    rebuild();
}

void CheckItemPanel::rebuild() {
    // 20260904 ZJH 先按过滤器筛出这次要显示的行：strNode 为空显示全部，否则只留匹配当前选中节点的
    QVector<abi::CheckItem> vecShown;
    for (const abi::CheckItem& item : m_vecItems) {
        if (m_strNodeFilter.isEmpty() || item.strNode == m_strNodeFilter) vecShown.push_back(item);
    }

    // 20260904 ZJH 行数变化才 setRowCount：每 100 ms 一次的刷新如果每次都整表重建（先清空再逐行 new
    // QTableWidgetItem），几十行 × 7 列的控件分配 + 视图重新布局会在主线程里白白占掉时间；行数不变时只有数字
    // 在变，复用已有的 QTableWidgetItem 指针改文字/改底色，Qt 内部只标记单元格重绘，不动表格结构
    if (m_pTable->rowCount() != vecShown.size()) {
        m_pTable->setRowCount(static_cast<int>(vecShown.size()));
    }

    // 20260904 ZJH 找/建一个单元格并改文字：setRowCount 刚扩出来的新行里单元格是空指针（Qt 不会自动创建
    // QTableWidgetItem），首次要 new 一个塞进去；行数没变时这里拿到的是上一轮已经填过的老指针，直接改文字，
    // 不重新分配——这是"别每次重建整表"落到具体单元格上的写法
    auto setCell = [this](int nRow, int nCol, const QString& strText) {
        QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);
        if (!pCell) {
            pCell = new QTableWidgetItem();
            m_pTable->setItem(nRow, nCol, pCell);
        }
        pCell->setText(strText);
    };

    for (int i = 0; i < vecShown.size(); ++i) {
        const abi::CheckItem& item = vecShown[i];
        const bool bNanValue = std::isnan(item.dValue);   // 20260904 ZJH 卡尺量不到边、找圆拟合失败时 dValue 是 NaN——量不出来本身
        // 20260904 ZJH 整行是否判失败：算子给的 bOk 之外再独立查一遍 NaN。量不到的测量值理论上算子那边 bOk 该
        // 已经是 false，但界面这层不单信一个上游算好的标记，NaN 本身就是"这一行有问题"的独立证据，两个信号
        // 交叉验证一次（防御性编程：即使上游漏判，界面也不会把量不出来的行画成合格）
        const bool bRowFail = !item.bOk || bNanValue;

        setCell(i, 0, item.strName);      // 名称
        setCell(i, 1, item.strSource);    // 来源：节点.字段
        // 20260904 ZJH 实测值：NaN 显示破折号；否则按简报要求 3 位小数
        setCell(i, 2, bNanValue ? QStringLiteral("—") : QString::number(item.dValue, 'f', 3));
        // 20260904 ZJH 下限/上限：dMin/dMax 用 ±1e9 当"不限"的哨兵值（CheckItem.h 的约定），unlimited() 命中就显示
        // 破折号，不能把 -1000000000.000 这种哨兵数字原样甩给操作员看
        setCell(i, 3, abi::CheckItem::unlimited(item.dMin) ? QStringLiteral("—") : QString::number(item.dMin, 'f', 3));
        setCell(i, 4, abi::CheckItem::unlimited(item.dMax) ? QStringLiteral("—") : QString::number(item.dMax, 'f', 3));
        setCell(i, 5, item.strUnit);      // 单位
        setCell(i, 6, bRowFail ? QStringLiteral("不合格") : QStringLiteral("合格"));   // 结果

        // 20260904 ZJH 整行底色：不合格行浅红醒目；合格行显式清成"未设置画刷"，不然上一轮判失败时涂的红色
        // 会在这一行变合格之后（同一个 QTableWidgetItem 被复用）残留下来
        const QBrush brush = bRowFail ? QBrush(QColor(255, 220, 220)) : QBrush();
        for (int nCol = 0; nCol < 7; ++nCol) m_pTable->item(i, nCol)->setBackground(brush);
    }
}

}
