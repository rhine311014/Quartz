#include "JudgePage.h"

#include "CheckItemRows.h"   // 20260914 ZJH formatRange：上下限的显示与运行画面检查项表同一套写法
#include "JudgeMath.h"
#include "Theme.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cmath>   // std::isnan

namespace quartz::ui {

namespace {
constexpr int kColName = 0, kColValue = 1, kColMin = 2, kColMax = 3, kColVerdict = 4, kColTol = 5;
}

JudgePage::JudgePage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);

    m_pTable = new QTableWidget(0, 6, this);
    m_pTable->setHorizontalHeaderLabels({QStringLiteral("检查项"), QStringLiteral("当前值"), QStringLiteral("下限"),
                                         QStringLiteral("上限"), QStringLiteral("判定"), QStringLiteral("公差")});
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 上下限不在表格里直接编：走「±」，或去设定页
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);      // 同 CheckItemTable：选中高亮会盖掉行底色
    m_pTable->setFocusPolicy(Qt::NoFocus);
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->verticalHeader()->setDefaultSectionSize(28);
    QHeaderView* pHeader = m_pTable->horizontalHeader();
    pHeader->setStretchLastSection(false);
    pHeader->setSectionResizeMode(kColName, QHeaderView::Stretch);
    for (int c : {kColValue, kColMin, kColMax, kColVerdict, kColTol}) pHeader->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    pLayout->addWidget(m_pTable, 1);

    m_pHint = new QLabel(QStringLiteral("按「±」按当前值定公差；上下限也可在「设定」页手填"), this);
    m_pHint->setWordWrap(true);
    m_pHint->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pHint);

    // 20260914 ZJH 行底色手算（与 CheckItemTable 同款），切主题要重上色
    connect(&Theme::instance(), &Theme::changed, this, [this] { rebuild(); });
}

void JudgePage::setSpecs(const QVector<abi::ParamSpec>& vecSpecs) {
    m_vecSpecs = vecSpecs;
    rebuild();
}

void JudgePage::setItems(const QVector<abi::CheckItem>& vecItems) {
    m_vecItems = vecItems;
    rebuild();
}

void JudgePage::rebuild() {
    const ThemeTokens& t = Theme::instance().tokens();
    const int nAlpha = (t.kind == ThemeKind::Dark) ? 90 : 60;   // 同 CheckItemTable 的淡化口径
    QColor colorNgBg = t.colorNg;      colorNgBg.setAlpha(nAlpha);
    QColor colorMissBg = t.colorMissing; colorMissBg.setAlpha(nAlpha);

    m_pTable->setRowCount(static_cast<int>(m_vecItems.size()));
    for (int i = 0; i < m_vecItems.size(); ++i) {
        const abi::CheckItem& ci = m_vecItems[i];
        const bool bMissing = std::isnan(ci.dValue);
        const LimitKeys keys = limitKeysFor(m_vecSpecs, fieldOfSource(ci.strSource));
        QBrush brushBg;
        if (bMissing) brushBg = QBrush(colorMissBg);
        else if (!ci.bOk) brushBg = QBrush(colorNgBg);

        auto setCell = [this, &t, &brushBg](int nRow, int nCol, const QString& strText) {
            auto* pCell = new QTableWidgetItem(strText);
            pCell->setBackground(brushBg);
            pCell->setForeground(QBrush(t.colorText));
            m_pTable->setItem(nRow, nCol, pCell);
        };
        setCell(i, kColName, ci.strName);
        setCell(i, kColValue, bMissing ? QStringLiteral("—")
                                       : QString::number(ci.dValue, 'g', 6) + (ci.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + ci.strUnit));
        // 20260914 ZJH 单边限：没有那一边的键就显示「—」而不是 ±1e9 那个哨兵数
        setCell(i, kColMin, abi::CheckItem::unlimited(ci.dMin) ? QStringLiteral("—") : QString::number(ci.dMin, 'g', 6));
        setCell(i, kColMax, abi::CheckItem::unlimited(ci.dMax) ? QStringLiteral("—") : QString::number(ci.dMax, 'g', 6));
        setCell(i, kColVerdict, (ci.bOk && !bMissing) ? QStringLiteral("OK") : QStringLiteral("NG"));
        m_pTable->item(i, kColVerdict)->setTextAlignment(Qt::AlignCenter);

        // 20260914 ZJH 「±」按钮：这一项找得到判定限的键才给；找不到（比如「个数」这种只有 countMin/Max
        // 而 source 叫 count 的会找到，真找不到的是算子没声明 Judge 档）就不给按钮、只显示只读
        auto* pBtn = new QPushButton(QStringLiteral("±"), m_pTable);
        pBtn->setEnabled(keys.found() && !bMissing && m_fnSetParam != nullptr);
        pBtn->setToolTip(keys.found() ? QStringLiteral("按当前值 ± 公差生成上下限")
                                      : QStringLiteral("这一项没有可改的判定限参数"));
        connect(pBtn, &QPushButton::clicked, this, [this, i] { onTolerance(i); });
        m_pTable->setCellWidget(i, kColTol, pBtn);
    }
}

void JudgePage::onTolerance(int nRow) {
    if (nRow < 0 || nRow >= m_vecItems.size() || !m_fnSetParam) return;
    const abi::CheckItem ci = m_vecItems[nRow];
    const LimitKeys keys = limitKeysFor(m_vecSpecs, fieldOfSource(ci.strSource));
    if (!keys.found()) return;

    // 20260914 ZJH 弹一个小窗：公差数值 + 绝对/百分比。用自建对话框而不是 QInputDialog：
    // 后者给不了那个二选一，而"2 是 2 px 还是 2%"正是最容易填错的地方
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("定公差：%1").arg(ci.strName));
    auto* pRoot = new QVBoxLayout(&dlg);
    pRoot->addWidget(new QLabel(QStringLiteral("当前值 %1%2").arg(QString::number(ci.dValue, 'g', 6), ci.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + ci.strUnit), &dlg));
    auto* pSpin = new QDoubleSpinBox(&dlg);
    pSpin->setRange(0.0, 1e9);
    pSpin->setDecimals(3);
    pSpin->setValue(2.0);
    pSpin->setPrefix(QStringLiteral("± "));
    pRoot->addWidget(pSpin);
    auto* pAbs = new QRadioButton(QStringLiteral("绝对值（%1）").arg(ci.strUnit.isEmpty() ? QStringLiteral("同当前值单位") : ci.strUnit), &dlg);
    auto* pPct = new QRadioButton(QStringLiteral("百分比（%）"), &dlg);
    pPct->setChecked(true);   // 缺省百分比：现场定公差多按比例，且与当前值量级无关不容易填错量级
    pRoot->addWidget(pAbs);
    pRoot->addWidget(pPct);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("写入"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    pRoot->addWidget(pButtons);
    if (dlg.exec() != QDialog::Accepted) return;

    // 20260914 ZJH 小数位取自参数规格（两个键里任一个），没有就 2——写回的数要与参数表显示的一致
    int nDecimals = 2;
    for (const abi::ParamSpec& s : m_vecSpecs) {
        if (s.strKey == keys.strMinKey || s.strKey == keys.strMaxKey) { nDecimals = s.nDecimals; break; }
    }
    const ToleranceRange r = toleranceRange(ci.dValue, pSpin->value(), pPct->isChecked(), nDecimals);

    // 20260914 ZJH 两个键各写各的，单边限只写有的那一边。第一个写失败就停，不写第二个——
    // 只写进一半会造出 min>max 或者"上限改了下限没改"这种比不改更糟的状态
    QString strErr;
    if (!keys.strMinKey.isEmpty() && !m_fnSetParam(keys.strMinKey, r.dMin, &strErr)) {
        m_pHint->setText(QStringLiteral("下限没写进去：%1").arg(strErr));
        return;
    }
    if (!keys.strMaxKey.isEmpty() && !m_fnSetParam(keys.strMaxKey, r.dMax, &strErr)) {
        m_pHint->setText(QStringLiteral("上限没写进去：%1").arg(strErr));
        return;
    }
    m_pHint->setText(QStringLiteral("「%1」已写入 %2").arg(ci.strName, formatRange(
        keys.strMinKey.isEmpty() ? -1e9 : r.dMin, keys.strMaxKey.isEmpty() ? 1e9 : r.dMax, ci.strUnit)));
    emit limitChanged(keys.strMaxKey.isEmpty() ? keys.strMinKey : keys.strMaxKey);
}

}
