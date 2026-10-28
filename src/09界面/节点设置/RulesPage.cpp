#include "RulesPage.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "Theme.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>   // std::min
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260929 ZJH 表头（与 CalcRulesTable.h 的 RuleColumn 同序）
// 20260930 ZJH P6c：按值返回、每次现译——函数内的 static 会把第一次调用时的语言钉住
QStringList headerTexts() {
    return {QCoreApplication::translate("quartz::ui::RulesPage", "名称"), QCoreApplication::translate("quartz::ui::RulesPage", "表达式"), QCoreApplication::translate("quartz::ui::RulesPage", "下限"), QCoreApplication::translate("quartz::ui::RulesPage", "上限"),
            QCoreApplication::translate("quartz::ui::RulesPage", "级别"), QCoreApplication::translate("quartz::ui::RulesPage", "单位"), QCoreApplication::translate("quartz::ui::RulesPage", "试算值"), QCoreApplication::translate("quartz::ui::RulesPage", "判定")};
}
// 20260929 ZJH 页面的缺省说明（没有毛病、没有写回消息时摆这一句）
QString defaultHint() {
    return QCoreApplication::translate("quartz::ui::RulesPage", "每条规则算一个值：结果是数按上下限判（空 = 不限），是真假按真判。引用上游写 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总。"
                          "级别「提示」越限只提示、不判 NG。整张表写对了才写进方案；运行到此之后试算栏给出每条的值与判定。");
}
}   // namespace

RulesPage::RulesPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);

    // 顶上一行：「原文…」两种模式都看得到（表格 ↔ 原文来回切）
    auto* pTop = new QHBoxLayout();
    pTop->addStretch(1);
    m_pBtnRaw = new QPushButton(tr("原文…"), this);
    m_pBtnRaw->setToolTip(tr("直接看 / 改规则的 JSON 原文"));
    pTop->addWidget(m_pBtnRaw);
    pLayout->addLayout(pTop);

    m_pStack = new QStackedWidget(this);
    pLayout->addWidget(m_pStack, 1);

    // ---- 表格页 ----
    auto* pTablePage = new QWidget(m_pStack);
    auto* pTableLay = new QVBoxLayout(pTablePage);
    pTableLay->setContentsMargins(0, 0, 0, 0);
    m_pTable = new QTableWidget(0, kRuleColCount, pTablePage);
    m_pTable->setHorizontalHeaderLabels(headerTexts());
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->verticalHeader()->setVisible(false);
    // 20260929 ZJH 列宽用 Interactive + 表达式那一列拉伸：不用 ResizeToContents（逐项重摆是 O(n²)，见 memory「QTableWidget 自动列宽」）
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setSectionResizeMode(kRuleColExpr, QHeaderView::Stretch);
    m_pTable->setColumnWidth(kRuleColName, 90);
    m_pTable->setColumnWidth(kRuleColMin, 64);
    m_pTable->setColumnWidth(kRuleColMax, 64);
    m_pTable->setColumnWidth(kRuleColLevel, 70);
    m_pTable->setColumnWidth(kRuleColUnit, 50);
    m_pTable->setColumnWidth(kRuleColValue, 84);
    m_pTable->setColumnWidth(kRuleColVerdict, 56);
    pTableLay->addWidget(m_pTable, 1);

    auto* pRowBtns = new QHBoxLayout();
    m_pBtnAdd = new QPushButton(tr("添加"), pTablePage);
    m_pBtnRemove = new QPushButton(tr("删除"), pTablePage);
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删规则不可轻点——红描边红字（悬停红底白字）
    m_pBtnUp = new QPushButton(tr("上移"), pTablePage);
    m_pBtnDown = new QPushButton(tr("下移"), pTablePage);
    for (QPushButton* p : {m_pBtnAdd, m_pBtnRemove, m_pBtnUp, m_pBtnDown}) pRowBtns->addWidget(p);
    pRowBtns->addStretch(1);
    pTableLay->addLayout(pRowBtns);

    // 选中行的表达式：单独一个编辑框——光标位置给「插入字段…」用（表格里的就地编辑框点完按钮就没了）
    auto* pExprRow = new QHBoxLayout();
    pExprRow->addWidget(new QLabel(tr("表达式"), pTablePage));
    m_pExprEdit = new QLineEdit(pTablePage);
    m_pExprEdit->setPlaceholderText(tr("选中一行，在这里写表达式，如 abs({卡尺1.x} - {卡尺2.x})"));
    pExprRow->addWidget(m_pExprEdit, 1);
    m_pBtnPick = new QPushButton(tr("插入字段…"), pTablePage);
    m_pBtnPick->setToolTip(tr("从上游节点的输出里选一个，插到光标处"));
    pExprRow->addWidget(m_pBtnPick);
    pTableLay->addLayout(pExprRow);
    m_pStack->addWidget(pTablePage);

    // ---- 原文页 ----
    auto* pRawPage = new QWidget(m_pStack);
    auto* pRawLay = new QVBoxLayout(pRawPage);
    pRawLay->setContentsMargins(0, 0, 0, 0);
    m_pRawEdit = new QPlainTextEdit(pRawPage);
    m_pRawEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
    pRawLay->addWidget(m_pRawEdit, 1);
    auto* pRawBtns = new QHBoxLayout();
    m_pBtnRawSave = new QPushButton(tr("写回原文"), pRawPage);
    m_pBtnRawSave->setToolTip(tr("原文拆得开、每条都写对了才写进方案"));
    pRawBtns->addWidget(m_pBtnRawSave);
    pRawBtns->addStretch(1);
    pRawLay->addLayout(pRawBtns);
    m_pStack->addWidget(pRawPage);

    m_pMessage = new QLabel(defaultHint(), this);
    m_pMessage->setWordWrap(true);
    m_pMessage->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pMessage);

    connect(m_pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) {
        if (m_bLoading || !pItem) return;
        readRowFromTable(pItem->row());
        if (pItem->column() == kRuleColExpr) syncExprEditor();   // 表格里就地改了表达式：下面的编辑框跟上
        checkAndCommit();
    });
    connect(m_pTable, &QTableWidget::currentCellChanged, this, [this](int, int, int, int) { syncExprEditor(); });
    // 边输边检查（不写回、不挪光标）：只把这一行的表达式换成正在输的再查一遍
    connect(m_pExprEdit, &QLineEdit::textEdited, this, [this](const QString& strText) {
        const int nRow = m_pTable->currentRow();
        if (nRow < 0 || nRow >= m_vecRows.size()) return;
        QVector<RuleRow> vecTry = m_vecRows;
        vecTry[nRow].strExpr = strText;
        paintChecks(checkRows(vecTry));
    });
    connect(m_pExprEdit, &QLineEdit::editingFinished, this, [this] {
        const int nRow = m_pTable->currentRow();
        if (nRow < 0 || nRow >= m_vecRows.size() || m_vecRows[nRow].strExpr == m_pExprEdit->text()) return;   // 没变：不重复写
        m_vecRows[nRow].strExpr = m_pExprEdit->text();
        m_bLoading = true;   // 表格那一格跟上，不触发 itemChanged
        if (QTableWidgetItem* pCell = m_pTable->item(nRow, kRuleColExpr)) pCell->setText(m_pExprEdit->text());
        m_bLoading = false;
        checkAndCommit();
    });
    connect(m_pBtnAdd, &QPushButton::clicked, this, &RulesPage::onAdd);
    connect(m_pBtnRemove, &QPushButton::clicked, this, &RulesPage::onRemove);
    connect(m_pBtnUp, &QPushButton::clicked, this, [this] { onMove(-1); });
    connect(m_pBtnDown, &QPushButton::clicked, this, [this] { onMove(1); });
    connect(m_pBtnPick, &QPushButton::clicked, this, &RulesPage::onInsertField);
    connect(m_pBtnRaw, &QPushButton::clicked, this, &RulesPage::onToggleRaw);
    connect(m_pBtnRawSave, &QPushButton::clicked, this, &RulesPage::onRawCommit);
    connect(&Theme::instance(), &Theme::changed, this, [this] {   // 换主题：标红与试算的颜色跟着换
        paintChecks(checkRows(m_vecRows));
        paintTrial();
    });
}

void RulesPage::setRules(const QString& strNode, const QString& strJson) {
    const bool bSameNode = strNode == m_strNode;
    m_strNode = strNode;
    QVector<RuleRow> vecRows;
    QString strErr;
    if (!rowsFromJson(strJson, &vecRows, &strErr)) {   // 表格装不下：只给原文编辑（裁定 P5-s）
        m_vecRows.clear();
        m_bDirty = false;
        m_pRawEdit->setPlainText(strJson);
        m_pStack->setCurrentIndex(1);
        m_pBtnRaw->setText(tr("表格"));
        setMessage(tr("%1。先在原文里改好（写回原文），表格才打得开").arg(strErr), true);
        return;
    }
    // 同一个节点、方案里的原文就是这张表写回去的那份：不重摆（重摆会丢掉选中行与编辑框的光标）
    if (bSameNode && !m_bDirty && m_pStack->currentIndex() == 0 && rowsToJson(vecRows) == rowsToJson(m_vecRows)) return;
    m_vecRows = vecRows;
    m_bDirty = false;
    m_pStack->setCurrentIndex(0);
    m_pBtnRaw->setText(tr("原文…"));
    rebuildTable();
    const QVector<RowCheck> vecChecks = checkRows(m_vecRows);
    paintChecks(vecChecks);   // 方案里现有的毛病照样标出来（不写回——原文就是方案里的）
    if (allRowsOk(vecChecks)) setMessage(defaultHint(), false);
    paintTrial();
    if (!m_vecRows.isEmpty() && m_pTable->currentRow() < 0) m_pTable->setCurrentCell(0, kRuleColName);
    syncExprEditor();
}

void RulesPage::setTrial(const QHash<QString, QVariantList>& mapScalars) {
    m_mapTrial = mapScalars;
    paintTrial();
}

QString RulesPage::currentJson() const {
    return isRawMode() ? m_pRawEdit->toPlainText() : rowsToJson(m_vecRows);
}

bool RulesPage::isRawMode() const {
    return m_pStack->currentIndex() == 1;
}

void RulesPage::rebuildTable() {
    m_bLoading = true;   // 灌表时 setItem 会触发 itemChanged，不能拿灌了一半的表去写回
    m_pTable->setRowCount(static_cast<int>(m_vecRows.size()));
    for (int r = 0; r < m_vecRows.size(); ++r) {
        const RuleRow& row = m_vecRows[r];
        const auto setText = [this, r](int nCol, const QString& strText, bool bEditable) {
            auto* pCell = new QTableWidgetItem(strText);
            if (!bEditable) pCell->setFlags(pCell->flags() & ~Qt::ItemIsEditable);
            m_pTable->setItem(r, nCol, pCell);
        };
        setText(kRuleColName, row.strName, true);
        setText(kRuleColExpr, row.strExpr, true);
        setText(kRuleColMin, row.strMin, true);
        setText(kRuleColMax, row.strMax, true);
        setText(kRuleColLevel, QString(), false);   // 底下垫一格（标红用）；上面盖下拉
        setText(kRuleColUnit, row.strUnit, true);
        setText(kRuleColValue, QStringLiteral("—"), false);
        setText(kRuleColVerdict, QStringLiteral("—"), false);
        auto* pLevel = new QComboBox(m_pTable);
        pLevel->addItems({QStringLiteral("NG"), tr("提示")});
        pLevel->setCurrentIndex(row.bWarn ? 1 : 0);
        pLevel->setToolTip(tr("NG：越限判不合格；提示：越限只提示、不判 NG"));
        connect(pLevel, &QComboBox::currentIndexChanged, this, [this, r](int nIndex) {
            if (m_bLoading || r >= m_vecRows.size()) return;
            m_vecRows[r].bWarn = nIndex == 1;
            checkAndCommit();
        });
        m_pTable->setCellWidget(r, kRuleColLevel, pLevel);
    }
    m_bLoading = false;
}

void RulesPage::readRowFromTable(int nRow) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return;
    const auto textOf = [this, nRow](int nCol) {
        const QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);
        return pCell ? pCell->text() : QString();
    };
    RuleRow& row = m_vecRows[nRow];
    row.strName = textOf(kRuleColName);
    row.strExpr = textOf(kRuleColExpr);
    row.strMin = textOf(kRuleColMin);
    row.strMax = textOf(kRuleColMax);
    row.strUnit = textOf(kRuleColUnit);
}

void RulesPage::checkAndCommit() {
    const QVector<RowCheck> vecChecks = checkRows(m_vecRows);
    paintChecks(vecChecks);
    const int nRow = m_pTable->currentRow();
    if (!allRowsOk(vecChecks)) {   // 有一行没写对：整张表先不写回（裁定 P5-p），产线继续用上一份
        m_bDirty = true;
        if (nRow >= 0 && nRow < vecChecks.size() && vecChecks[nRow].nExprPos >= 0) m_pExprEdit->setCursorPosition(vecChecks[nRow].nExprPos);   // 光标放到出错处
        paintTrial();
        return;
    }
    const QString strJson = rowsToJson(m_vecRows);
    if (!m_fnSave) {
        m_bDirty = true;
        setMessage(tr("没接上写回（内部错误）"), true);
        return;
    }
    QString strErr;
    if (!m_fnSave(strJson, &strErr)) {
        m_bDirty = true;
        setMessage(tr("没写进方案：%1").arg(strErr), true);
        paintTrial();
        return;
    }
    m_bDirty = false;
    // 不说「正在试算」：设置里关了「改参后自动运行到此」时不会跑，这句要两种情况都对
    setMessage(tr("已写进方案（%1 条规则）；运行到此之后试算栏更新").arg(m_vecRows.size()), false);
    paintTrial();
    emit rulesCommitted(strJson);
}

void RulesPage::paintChecks(const QVector<RowCheck>& vecChecks) {
    const ThemeTokens& t = Theme::instance().tokens();
    QColor colorBad = t.colorNg;
    colorBad.setAlpha(t.kind == ThemeKind::Dark ? 90 : 60);   // 同检查项表的淡化口径
    m_bLoading = true;   // 改底色 / 提示也会触发 itemChanged
    int nFirstBad = -1;
    for (int r = 0; r < m_pTable->rowCount() && r < vecChecks.size(); ++r) {
        for (int c = kRuleColName; c <= kRuleColUnit; ++c) {
            QTableWidgetItem* pCell = m_pTable->item(r, c);
            if (!pCell) continue;
            const bool bBad = vecChecks[r].vecColumns.contains(c);
            pCell->setBackground(bBad ? QBrush(colorBad) : QBrush());
            pCell->setToolTip(bBad ? vecChecks[r].strText : QString());
        }
        if (nFirstBad < 0 && !vecChecks[r].ok()) nFirstBad = r;
    }
    m_bLoading = false;
    m_vecLastChecks = vecChecks;
    paintExprEditor();   // 选中行的高亮盖住那一格的红底：表达式编辑框跟着描红边
    if (nFirstBad >= 0) {
        int nBad = 0;
        for (const RowCheck& c : vecChecks) nBad += c.ok() ? 0 : 1;
        setMessage(tr("有 %1 条规则没写对，改好了才写进方案（产线仍用上一份）：%2").arg(nBad).arg(vecChecks[nFirstBad].strText), true);
    }
}

void RulesPage::paintExprEditor() {
    const int nRow = m_pTable->currentRow();
    const bool bBad = nRow >= 0 && nRow < m_vecLastChecks.size() && m_vecLastChecks[nRow].vecColumns.contains(kRuleColExpr);
    // 只描边框（其余照主题样式表）；没毛病时清掉本控件自己的样式，回到主题
    m_pExprEdit->setStyleSheet(bBad ? QStringLiteral("QLineEdit { border: 1px solid %1; }").arg(Theme::instance().tokens().colorNgText.name()) : QString());
    m_pExprEdit->setToolTip(bBad ? m_vecLastChecks[nRow].strText : QString());
}

void RulesPage::paintTrial() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 表格有没写回的改动时，上一轮跑的不是这张表：试算栏写「—」
    const QVector<RuleTrialCell> vecCells = m_bDirty ? QVector<RuleTrialCell>(m_vecRows.size()) : trialCells(m_vecRows, m_strNode, m_mapTrial);
    m_bLoading = true;
    for (int r = 0; r < m_pTable->rowCount() && r < vecCells.size(); ++r) {
        const RuleTrialCell& cell = vecCells[r];
        QColor color = t.colorTextDim;
        if (cell.nTone == 1) color = t.colorOkText;
        else if (cell.nTone == 2) color = t.colorNgText;
        else if (cell.nTone == 3) color = t.colorWarnText;
        for (int c : {static_cast<int>(kRuleColValue), static_cast<int>(kRuleColVerdict)}) {
            QTableWidgetItem* pCell = m_pTable->item(r, c);
            if (!pCell) continue;
            const QString strText = c == kRuleColValue ? cell.strValue : cell.strVerdict;
            pCell->setText(strText.isEmpty() ? QStringLiteral("—") : strText);
            pCell->setForeground(QBrush(c == kRuleColVerdict ? color : t.colorText));
            pCell->setToolTip(cell.strTip);
        }
    }
    m_bLoading = false;
}

void RulesPage::syncExprEditor() {
    const int nRow = m_pTable->currentRow();
    const bool bHasRow = nRow >= 0 && nRow < m_vecRows.size();
    m_pExprEdit->setEnabled(bHasRow);
    m_pBtnPick->setEnabled(bHasRow && m_fnPick != nullptr);
    m_pBtnRemove->setEnabled(bHasRow);
    m_pBtnUp->setEnabled(bHasRow && nRow > 0);
    m_pBtnDown->setEnabled(bHasRow && nRow + 1 < m_vecRows.size());
    m_pExprEdit->setText(bHasRow ? m_vecRows[nRow].strExpr : QString());
    paintExprEditor();   // 换了选中行：红边跟着这一行
}

void RulesPage::onAdd() {
    m_vecRows.push_back(RuleRow{});
    rebuildTable();
    const int nRow = static_cast<int>(m_vecRows.size()) - 1;
    m_pTable->setCurrentCell(nRow, kRuleColName);
    syncExprEditor();
    checkAndCommit();   // 空行缺名字、缺表达式：标红、不写回，消息行说要填什么
    m_pTable->editItem(m_pTable->item(nRow, kRuleColName));   // 直接开始写名字
}

void RulesPage::onRemove() {
    const int nRow = m_pTable->currentRow();
    if (nRow < 0 || nRow >= m_vecRows.size()) return;
    m_vecRows.removeAt(nRow);
    rebuildTable();
    if (!m_vecRows.isEmpty()) m_pTable->setCurrentCell(std::min(nRow, static_cast<int>(m_vecRows.size()) - 1), kRuleColName);
    syncExprEditor();
    checkAndCommit();
}

void RulesPage::onMove(int nDelta) {
    const int nRow = m_pTable->currentRow();
    const int nTo = nRow + nDelta;
    if (nRow < 0 || nRow >= m_vecRows.size() || nTo < 0 || nTo >= m_vecRows.size()) return;
    m_vecRows.swapItemsAt(nRow, nTo);   // 顺序决定 value1 … value8 的槽位：挪了之后引用槽位的下游要跟着看（消息行不另说，体检会指出）
    rebuildTable();
    m_pTable->setCurrentCell(nTo, kRuleColName);
    syncExprEditor();
    checkAndCommit();
}

void RulesPage::onInsertField() {
    const int nRow = m_pTable->currentRow();
    if (nRow < 0 || nRow >= m_vecRows.size() || !m_fnPick) return;
    QString strNode, strField;
    if (!m_fnPick(this, &strNode, &strField)) return;   // 取消
    const int nCursor = m_pExprEdit->cursorPosition();
    int nNewCursor = 0;
    const QString strText = insertReference(m_pExprEdit->text(), nCursor, strNode, strField, &nNewCursor);
    m_pExprEdit->setText(strText);
    m_pExprEdit->setCursorPosition(nNewCursor);
    m_pExprEdit->setFocus();
    m_vecRows[nRow].strExpr = strText;
    m_bLoading = true;
    if (QTableWidgetItem* pCell = m_pTable->item(nRow, kRuleColExpr)) pCell->setText(strText);
    m_bLoading = false;
    checkAndCommit();
}

void RulesPage::onToggleRaw() {
    if (!isRawMode()) {   // 表格 → 原文：当前的表（含没写回的改动）
        m_pRawEdit->setPlainText(rowsToJson(m_vecRows));
        m_pStack->setCurrentIndex(1);
        m_pBtnRaw->setText(tr("表格"));
        setMessage(tr("原文模式：改完点「写回原文」；切回表格前原文要拆得开"), false);
        return;
    }
    QVector<RuleRow> vecRows;   // 原文 → 表格：拆得开才切
    QString strErr;
    if (!rowsFromJson(m_pRawEdit->toPlainText(), &vecRows, &strErr)) {
        setMessage(tr("%1，还不能切回表格").arg(strErr), true);
        return;
    }
    const bool bChanged = rowsToJson(vecRows) != rowsToJson(m_vecRows);
    m_vecRows = vecRows;
    m_pStack->setCurrentIndex(0);
    m_pBtnRaw->setText(tr("原文…"));
    rebuildTable();
    if (!m_vecRows.isEmpty()) m_pTable->setCurrentCell(0, kRuleColName);
    syncExprEditor();
    if (bChanged) {
        checkAndCommit();   // 原文里改过：按表格的规矩检查、写回
    } else {
        paintChecks(checkRows(m_vecRows));
        paintTrial();
    }
}

void RulesPage::onRawCommit() {
    QVector<RuleRow> vecRows;
    QString strErr;
    if (!rowsFromJson(m_pRawEdit->toPlainText(), &vecRows, &strErr)) {   // 拆不开的原文不写回（同裁定 P5-p）
        setMessage(tr("%1，没写回").arg(strErr), true);
        return;
    }
    const QVector<RowCheck> vecChecks = checkRows(vecRows);
    for (const RowCheck& c : vecChecks) {
        if (c.ok()) continue;
        setMessage(tr("没写回：%1").arg(c.strText), true);   // 有一条没写对：同表格，整段不写
        return;
    }
    m_vecRows = vecRows;
    rebuildTable();     // 表格的数据跟上（切回表格时就是这一份）
    checkAndCommit();   // 走同一条写回
}

void RulesPage::setMessage(const QString& strText, bool bError) {
    const ThemeTokens& t = Theme::instance().tokens();
    m_pMessage->setText(strText);
    m_pMessage->setStyleSheet(QStringLiteral("color: %1;").arg((bError ? t.colorNgText : t.colorTextDim).name()));
}

}
