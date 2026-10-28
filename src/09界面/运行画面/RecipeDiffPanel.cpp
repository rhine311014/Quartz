// 20260925 ZJH B7：配方对比（见 RecipeDiffPanel.h 头注）；20261027 ZJH P2-h1：对话框改成页里的一块
#include "RecipeDiffPanel.h"
#include "Theme.h"   // 整节点那几行用警示字色
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：比较口径收进 ⓘ（InfoTip）
#include <QRegularExpression>   // 20261028 ZJH P3-h：口径原文的 **粗体** 换成提示认得的 <b>

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
constexpr int kColPick = 0;   // 20260926 ZJH B7 后半：勾选列（没注入 PushFn 时隐藏）
constexpr int kRoleRowIndex = Qt::UserRole;   // 表行 → m_diff.rows 下标
// 20260925 ZJH 档位的中文（与属性表页签的叫法一致）。20261027 ZJH 译文上下文沿用老对话框的（译文表里已有）
QString tierText(int nRank) {
    switch (nRank) {
    case -1: return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "节点");
    case 0:  return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "判定");
    case 1:  return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "现场");
    case 2:  return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "专家");
    default: return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "隐藏");
    }
}
}

RecipeDiffPanel::RecipeDiffPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("recipeDiffPanel"));
    auto* pRoot = new QVBoxLayout(this);
    pRoot->setContentsMargins(0, 0, 0, 0);
    m_pHead = new QLabel(this);
    m_pHead->setTextFormat(Qt::PlainText);   // 配方名、流程名来自文件，不当富文本解释
    m_pHead->setWordWrap(true);
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：表头一行 = 表头字 + 右端 ⓘ（比较口径收进 ⓘ，原来是表下面一段常驻小字）
    auto* pHeadRow = new QHBoxLayout;      // 20261028 ZJH 表头一行
    pHeadRow->addWidget(m_pHead, 1);       // 20261028 ZJH 表头字吃满（动态：比的是哪两份、差几项）
    // 20261028 ZJH 口径原文（原字原样，译文照用）；原来按 Markdown 显示「**内容**」——提示不认 Markdown，把粗体换成 <b>
    QString strFoot = QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "模板、参考图、掩模这类文件按**内容**比：另存为改了路径前缀不算差异，同名文件被重训过才算。"
                                                  "没设定过的节点按缺省跑，只标一行、不逐项比。显示档与按钮不参与比较。");
    strFoot.replace(QRegularExpression(QStringLiteral("\\*\\*(.+?)\\*\\*")), QStringLiteral("<b>\\1</b>"));   // 20261028 ZJH **X** → <b>X</b>（提示按富文本显示）
    auto* pTip = new InfoTip(strFoot, this);   // 20261028 ZJH ⓘ
    pHeadRow->addWidget(pTip, 0, Qt::AlignTop);   // 20261028 ZJH 贴表头第一行
    pRoot->addLayout(pHeadRow);   // 20261028 ZJH 表头一行摆在表格上面

    m_pChkSame = new QCheckBox(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "显示相同的参数"), this);
    connect(m_pChkSame, &QCheckBox::toggled, this, [this](bool) { refill(); });
    pRoot->addWidget(m_pChkSame);

    m_pTable = new QTableWidget(this);
    m_pTable->setObjectName(QStringLiteral("recipeDiffTable"));
    m_pTable->setColumnCount(7);
    m_pTable->setHorizontalHeaderLabels({QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "写"), QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "工位"),
                                         QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "节点"), QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "参数"),
                                         QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "档"), QStringLiteral("A"), QStringLiteral("B")});
    m_pTable->setColumnHidden(kColPick, true);   // 20260926 ZJH B7 后半：setPushFn 之后才露出
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 只读（Ruling B7）
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->verticalHeader()->setVisible(false);
    // 20260925 ZJH 列宽用 Interactive、填完量一次：ResizeToContents 配逐项 setItem 是 O(n²)（记忆 qt-tablewidget-resize-to-contents-hang）
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(true);
    pRoot->addWidget(m_pTable, 1);
    // 20260926 ZJH 点勾写回 m_vecPick。重铺时 setItem 也会发 itemChanged，那时写回的正是刚从 m_vecPick 读出的值，无害
    connect(m_pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) {
        if (!pItem || pItem->column() != kColPick || !(pItem->flags() & Qt::ItemIsUserCheckable)) return;   // 只管勾选列里能勾的格
        bool bOk = false;
        const int i = pItem->data(kRoleRowIndex).toInt(&bOk);
        if (bOk && i >= 0 && i < m_vecPick.size()) m_vecPick[i] = pItem->checkState();
    });

    // ---- 表尾：比较口径说清楚，免得用户以为模板文件没比、或路径不同就是差异 ----
    // 20261028 ZJH P3-h：这段口径挪到表头右端的 ⓘ（见构造函数开头的表头一行）

    auto* pRow = new QHBoxLayout();
    m_pNote = new QLabel(this);
    m_pNote->setObjectName(QStringLiteral("recipeDiffNote"));
    m_pNote->setTextFormat(Qt::PlainText);
    m_pNote->setWordWrap(true);
    pRow->addWidget(m_pNote, 1);
    // 20260926 ZJH B7 后半：「写入其它配方…」——setPushFn 之后才露出
    m_pBtnPush = new QPushButton(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "把勾选的 A 值写入其它配方…"), this);
    m_pBtnPush->setObjectName(QStringLiteral("recipeDiffPush"));
    m_pBtnPush->setToolTip(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "把表里勾上的行、按 A（正在跑那份）的现值，写进同一流程的其它配方文件。"
                                          "不动正在跑的这份；目标配方下次换型时生效；写之前先备份"));
    m_pBtnPush->hide();
    pRow->addWidget(m_pBtnPush);
    pRoot->addLayout(pRow);
    connect(m_pBtnPush, &QPushButton::clicked, this, [this] {
        if (!m_fnPush) return;
        const QVector<PushItem> vecItems = pickedItems();
        if (vecItems.isEmpty()) {   // 20261027 ZJH P2-h1：原来弹信息框（第 3 级），改写在表下
            setNote(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "表里一行都没勾。勾上要推的参数（第一列）再点"));
            return;
        }
        setNote(QString());
        m_fnPush(vecItems);
    });
}

void RecipeDiffPanel::setDiff(const RecipeDiffResult& diff, const QString& strTitleA, const QString& strTitleB) {
    m_diff = diff;
    QStringList lstHead;
    lstHead << QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "A：%1").arg(strTitleA) << QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "B：%1").arg(strTitleB);
    if (diff.strFlowA != diff.strFlowB) {
        // 流程不同时先说一句：下面会有「节点只在一边」这类行，那是拓扑不同，不是谁改了参数
        lstHead << QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "两份挂的流程不同（A：%1 / B：%2），只按同名节点逐键比较")
                       .arg(diff.strFlowA.isEmpty() ? QStringLiteral("—") : diff.strFlowA,
                            diff.strFlowB.isEmpty() ? QStringLiteral("—") : diff.strFlowB);
    }
    lstHead << (diff.nDiff == 0 ? QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "两份的参数完全相同")
                                : QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "相差 %1 项（其中判定参数 %2 项）").arg(diff.nDiff).arg(diff.nDiffJudge));
    m_pHead->setText(lstHead.join(QLatin1Char('\n')));
    // 20260926 ZJH P3 复查 R14：勾选的初值只在换一份结果时算（能推 + 缺省该勾 + 两边不同），之后以用户点的为准
    m_vecPick.clear();
    m_vecPick.reserve(m_diff.rows.size());
    for (const RecipeDiffRow& row : m_diff.rows)
        m_vecPick.push_back(row.bPushable && row.bPushDefault && row.kind == RecipeDiffKind::Changed ? Qt::Checked : Qt::Unchecked);
    setNote(QString());
    {
        const QSignalBlocker block(m_pChkSame);   // 20261027 ZJH 评审次要项：每次换一份都从「只看不同」开始（同老对话框）
        m_pChkSame->setChecked(false);
    }
    refill();
}

void RecipeDiffPanel::setPushFn(PushFn fn) {
    m_fnPush = std::move(fn);
    const bool bOn = static_cast<bool>(m_fnPush);
    m_pTable->setColumnHidden(kColPick, !bOn);
    m_pBtnPush->setVisible(bOn);
    if (bOn) refill();   // 露出勾选列后重量一次列宽
}

void RecipeDiffPanel::setNote(const QString& strNote) {
    m_pNote->setText(strNote);
    m_pNote->setVisible(!strNote.isEmpty());
}

QVector<PushItem> RecipeDiffPanel::pickedItems() const {
    // 20260926 ZJH P3 复查 R14：只收**此刻列在表里**的勾（关着「显示相同的参数」时勾过的相同行不推）
    QVector<PushItem> vec;
    for (int r = 0; r < m_pTable->rowCount(); ++r) {
        const QTableWidgetItem* pPick = m_pTable->item(r, kColPick);
        if (!pPick || pPick->checkState() != Qt::Checked) continue;
        const int i = pPick->data(kRoleRowIndex).toInt();
        if (i < 0 || i >= m_diff.rows.size()) continue;
        const RecipeDiffRow& row = m_diff.rows.at(i);
        if (!row.bPushable || row.strKey.isEmpty()) continue;
        PushItem item;
        item.strStation = row.strStation;
        item.strNode = row.strNode;
        item.strType = row.strType;
        item.strKey = row.strKey;
        item.strLabel = row.strLabel;
        item.varValue = row.varA;
        vec.push_back(item);
    }
    return vec;
}

void RecipeDiffPanel::refill() {
    const bool bShowSame = m_pChkSame->isChecked();
    const QColor colorWarn = Theme::instance().tokens().colorWarnText;
    m_pTable->setUpdatesEnabled(false);   // 逐格填期间不重画
    m_pTable->setRowCount(0);
    for (int i = 0; i < m_diff.rows.size(); ++i) {
        const RecipeDiffRow& row = m_diff.rows.at(i);
        if (row.kind == RecipeDiffKind::Same && !bShowSame) continue;   // 缺省只看不同
        const int nRow = m_pTable->rowCount();
        m_pTable->insertRow(nRow);
        // 20260926 ZJH B7 后半：第一列勾选。能推的行给勾（缺省按 bPushDefault，且只有不同的行才缺省勾）；不能推的行说明为什么
        auto* pPick = new QTableWidgetItem();
        pPick->setData(kRoleRowIndex, i);
        if (row.bPushable) {
            pPick->setFlags((pPick->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
            pPick->setCheckState(m_vecPick.value(i, Qt::Unchecked));   // 20260926 ZJH R14：按用户上次点的，不重算缺省
            if (!row.bPushDefault) pPick->setToolTip(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "判定档或从机工位：缺省不勾，要推就勾上"));
        } else {
            pPick->setFlags(pPick->flags() & ~(Qt::ItemIsUserCheckable | Qt::ItemIsEditable));
            pPick->setText(QStringLiteral("—"));
            pPick->setToolTip(row.strKey.isEmpty() ? QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "整节点的差异，没有可推的值")
                                                   : QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "文件 / 区域 / 模板类参数不推：模板用模板包搬，区域随尺寸各配各的"));
        }
        m_pTable->setItem(nRow, kColPick, pPick);
        const QStringList lstCells{row.strStation, row.strNode, row.strLabel, tierText(row.nTierRank), row.strA, row.strB};
        for (int c = 0; c < lstCells.size(); ++c) {
            auto* pItem = new QTableWidgetItem(lstCells.at(c));
            if (c == 2 && !row.strKey.isEmpty()) pItem->setToolTip(row.strKey);   // 参数中文名下面挂英文键，查配置文件时对得上
            if (row.nTierRank < 0) pItem->setForeground(colorWarn);                // 整节点的差异（拓扑 / 未设定）用警示色
            if (row.kind == RecipeDiffKind::Same) pItem->setForeground(Theme::instance().tokens().colorTextDim);   // 相同项调暗
            m_pTable->setItem(nRow, c + 1, pItem);
        }
    }
    m_pTable->resizeColumnsToContents();   // 填完量一次
    // 20260925 ZJH 单列封顶：一条很长的值（多模板清单、长路径）不能把表撑成几屏宽
    for (int c = 0; c < m_pTable->columnCount(); ++c) {
        if (m_pTable->columnWidth(c) > 360) m_pTable->setColumnWidth(c, 360);
    }
    m_pTable->setUpdatesEnabled(true);
}

}
