// 20260925 ZJH B7：配方对比窗（见 RecipeDiffDialog.h 头注）
#include "RecipeDiffDialog.h"
#include "Theme.h"   // 整节点那几行用警示字色

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20260925 ZJH 档位的中文（与属性表页签的叫法一致）
QString tierText(int nRank) {
    switch (nRank) {
    case -1: return QStringLiteral("节点");
    case 0:  return QStringLiteral("判定");
    case 1:  return QStringLiteral("现场");
    case 2:  return QStringLiteral("专家");
    default: return QStringLiteral("隐藏");
    }
}
}

RecipeDiffDialog::RecipeDiffDialog(const RecipeDiffResult& diff, const QString& strTitleA, const QString& strTitleB, QWidget* pParent)
    : QDialog(pParent), m_diff(diff) {
    setWindowTitle(QStringLiteral("配方对比"));
    setSizeGripEnabled(true);   // 表宽随参数值长度变，让人自己拉
    auto* pRoot = new QVBoxLayout(this);

    // ---- 表头：比的是哪两份、流程是否相同、差几项 ----
    QStringList lstHead;
    lstHead << QStringLiteral("A：%1").arg(strTitleA) << QStringLiteral("B：%1").arg(strTitleB);
    if (diff.strFlowA != diff.strFlowB) {
        // 流程不同时先说一句：下面会有「节点只在一边」这类行，那是拓扑不同，不是谁改了参数
        lstHead << QStringLiteral("两份挂的流程不同（A：%1 / B：%2），只按同名节点逐键比较")
                       .arg(diff.strFlowA.isEmpty() ? QStringLiteral("—") : diff.strFlowA,
                            diff.strFlowB.isEmpty() ? QStringLiteral("—") : diff.strFlowB);
    }
    lstHead << (diff.nDiff == 0 ? QStringLiteral("两份的参数完全相同")
                                : QStringLiteral("相差 %1 项（其中判定参数 %2 项）").arg(diff.nDiff).arg(diff.nDiffJudge));
    auto* pHead = new QLabel(lstHead.join(QLatin1Char('\n')), this);
    pHead->setTextFormat(Qt::PlainText);   // 配方名、流程名来自文件，不当富文本解释
    pHead->setWordWrap(true);
    pRoot->addWidget(pHead);

    m_pChkSame = new QCheckBox(QStringLiteral("显示相同的参数"), this);
    connect(m_pChkSame, &QCheckBox::toggled, this, [this](bool) { refill(); });
    pRoot->addWidget(m_pChkSame);

    m_pTable = new QTableWidget(this);
    m_pTable->setColumnCount(6);
    m_pTable->setHorizontalHeaderLabels({QStringLiteral("工位"), QStringLiteral("节点"), QStringLiteral("参数"),
                                         QStringLiteral("档"), QStringLiteral("A"), QStringLiteral("B")});
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 只读（Ruling B7）
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->verticalHeader()->setVisible(false);
    // 20260925 ZJH 列宽用 Interactive、填完量一次：ResizeToContents 配逐项 setItem 是 O(n²)，
    // 200 行曾一次重摆 15 秒（记忆 qt-tablewidget-resize-to-contents-hang）
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(true);
    pRoot->addWidget(m_pTable, 1);

    // ---- 表尾：比较口径说清楚，免得用户以为模板文件没比、或路径不同就是差异 ----
    auto* pFoot = new QLabel(QStringLiteral("模板、参考图、掩模这类文件按**内容**比：另存为改了路径前缀不算差异，同名文件被重训过才算。"
                                            "没设定过的节点按缺省跑，只标一行、不逐项比。显示档与按钮不参与比较。"), this);
    pFoot->setTextFormat(Qt::MarkdownText);
    pFoot->setWordWrap(true);
    pFoot->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name()));
    pRoot->addWidget(pFoot);

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    pButtons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pRoot->addWidget(pButtons);

    refill();
    // 20260925 ZJH 初始尺寸夹在屏幕可用区以内（窗口必须装得进屏幕）
    QSize sz(960, 600);
    if (QScreen* pScreen = pParent ? pParent->screen() : screen()) sz = sz.boundedTo(pScreen->availableGeometry().size() * 9 / 10);
    resize(sz);
}

void RecipeDiffDialog::refill() {
    const bool bShowSame = m_pChkSame->isChecked();
    const QColor colorWarn = Theme::instance().tokens().colorWarnText;
    m_pTable->setUpdatesEnabled(false);   // 逐格填期间不重画
    m_pTable->setRowCount(0);
    for (const RecipeDiffRow& row : m_diff.rows) {
        if (row.kind == RecipeDiffKind::Same && !bShowSame) continue;   // 缺省只看不同
        const int nRow = m_pTable->rowCount();
        m_pTable->insertRow(nRow);
        const QStringList lstCells{row.strStation, row.strNode, row.strLabel, tierText(row.nTierRank), row.strA, row.strB};
        for (int c = 0; c < lstCells.size(); ++c) {
            auto* pItem = new QTableWidgetItem(lstCells.at(c));
            if (c == 2 && !row.strKey.isEmpty()) pItem->setToolTip(row.strKey);   // 参数中文名下面挂英文键，查配置文件时对得上
            if (row.nTierRank < 0) pItem->setForeground(colorWarn);                // 整节点的差异（拓扑 / 未设定）用警示色
            if (row.kind == RecipeDiffKind::Same) pItem->setForeground(Theme::instance().tokens().colorTextDim);   // 相同项调暗
            m_pTable->setItem(nRow, c, pItem);
        }
    }
    m_pTable->resizeColumnsToContents();   // 填完量一次
    // 20260925 ZJH 单列封顶：一条很长的值（多模板清单、长路径）不能把表撑成几屏宽；全文在格子的悬停里看不到，
    // 但拉宽那一列就能看全（Interactive）
    for (int c = 0; c < m_pTable->columnCount(); ++c) {
        if (m_pTable->columnWidth(c) > 360) m_pTable->setColumnWidth(c, 360);
    }
    m_pTable->setUpdatesEnabled(true);
}

}
