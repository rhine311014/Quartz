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
constexpr int kColName = 0, kColValue = 1, kColMin = 2, kColMax = 3, kColVerdict = 4, kColTol = 5, kColSet = 6, kColSetBtn = 7;
}

JudgePage::JudgePage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);

    m_pTable = new QTableWidget(0, 8, this);
    m_pTable->setHorizontalHeaderLabels({QStringLiteral("检查项"), QStringLiteral("当前值"), QStringLiteral("下限"),
                                         QStringLiteral("上限"), QStringLiteral("判定"), QStringLiteral("公差"),
                                         QStringLiteral("图集"), QString()});   // 20260915 ZJH M3-T3：图集统计 + 「按图集」
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 上下限不在表格里直接编：走「±」，或去设定页
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);      // 同 CheckItemTable：选中高亮会盖掉行底色
    m_pTable->setFocusPolicy(Qt::NoFocus);
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->verticalHeader()->setDefaultSectionSize(28);
    QHeaderView* pHeader = m_pTable->horizontalHeader();
    pHeader->setStretchLastSection(false);
    pHeader->setSectionResizeMode(kColName, QHeaderView::Stretch);
    // 20260915 ZJH 列宽 Interactive、rebuild 填完量一次（QTableWidget ResizeToContents 逐项 setItem 是 O(n²)，见 HistoryPanel 的教训）
    for (int c : {kColValue, kColMin, kColMax, kColVerdict, kColTol, kColSet, kColSetBtn}) pHeader->setSectionResizeMode(c, QHeaderView::Interactive);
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

void JudgePage::setImageSetStats(const QVector<ItemStats>& vecStats) {
    m_vecStats = vecStats;
    rebuild();
}

const ItemStats* JudgePage::statsFor(const abi::CheckItem& ci) const {
    for (const ItemStats& s : m_vecStats) {
        if (s.strSource == ci.strSource && (s.strNode.isEmpty() || ci.strNode.isEmpty() || s.strNode == ci.strNode)) return &s;
    }
    return nullptr;
}

void JudgePage::rebuild() {
    const ThemeTokens& t = Theme::instance().tokens();
    const int nAlpha = (t.kind == ThemeKind::Dark) ? 90 : 60;   // 同 CheckItemTable 的淡化口径
    QColor colorNgBg = t.colorNg;      colorNgBg.setAlpha(nAlpha);
    QColor colorMissBg = t.colorMissing; colorMissBg.setAlpha(nAlpha);

    m_pTable->setUpdatesEnabled(false);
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

        // 20260915 ZJH M3-T3：图集列——有这一项的统计就显示 "n=20 396~404"，并给「按图集」按钮
        const ItemStats* pStats = statsFor(ci);
        setCell(i, kColSet, pStats ? QStringLiteral("n=%1 %2~%3").arg(pStats->n).arg(QString::number(pStats->dMin, 'g', 6), QString::number(pStats->dMax, 'g', 6))
                                   : QStringLiteral("—"));
        if (pStats) m_pTable->item(i, kColSet)->setToolTip(QStringLiteral("均值 %1，σ %2").arg(QString::number(pStats->dMean, 'g', 6), QString::number(pStats->dSigma, 'g', 4)));
        auto* pSetBtn = new QPushButton(QStringLiteral("按图集"), m_pTable);
        pSetBtn->setEnabled(pStats != nullptr && keys.found() && m_fnSetParam != nullptr);
        pSetBtn->setToolTip(pStats ? QStringLiteral("按图集里这一项的极值 ± 边距 生成上下限")
                                   : QStringLiteral("先在调机态第 ② 步对图集「模拟运行」，才有统计可用"));
        connect(pSetBtn, &QPushButton::clicked, this, [this, i] { onFromImageSet(i); });
        m_pTable->setCellWidget(i, kColSetBtn, pSetBtn);
    }
    m_pTable->resizeColumnsToContents();
    m_pTable->horizontalHeader()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    m_pTable->setUpdatesEnabled(true);
}

void JudgePage::onFromImageSet(int nRow) {
    if (nRow < 0 || nRow >= m_vecItems.size() || !m_fnSetParam) return;
    const abi::CheckItem ci = m_vecItems[nRow];
    const LimitKeys keys = limitKeysFor(m_vecSpecs, fieldOfSource(ci.strSource));
    const ItemStats* pStats = statsFor(ci);
    if (!keys.found() || !pStats) return;
    const ItemStats stats = *pStats;   // 拷一份：对话框 exec 期间 m_vecStats 可能被重喂

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("按图集定限：%1").arg(ci.strName));
    auto* pRoot = new QVBoxLayout(&dlg);
    pRoot->addWidget(new QLabel(QStringLiteral("图集 %1 张：最小 %2，最大 %3，均值 %4，σ %5")
                                    .arg(stats.n).arg(QString::number(stats.dMin, 'g', 6), QString::number(stats.dMax, 'g', 6),
                                         QString::number(stats.dMean, 'g', 6), QString::number(stats.dSigma, 'g', 4)), &dlg));
    auto* pSpin = new QDoubleSpinBox(&dlg);
    pSpin->setRange(0.0, 1000.0);
    pSpin->setDecimals(1);
    pSpin->setValue(10.0);   // 缺省 10%：极值再放宽一成，图集之外的正常波动也进得来
    pSpin->setPrefix(QStringLiteral("边距 "));
    pSpin->setSuffix(QStringLiteral(" %（按极差）"));
    pRoot->addWidget(pSpin);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("写入"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    pRoot->addWidget(pButtons);
    if (dlg.exec() != QDialog::Accepted) return;

    int nDecimals = 2;
    for (const abi::ParamSpec& s : m_vecSpecs) {
        if (s.strKey == keys.strMinKey || s.strKey == keys.strMaxKey) { nDecimals = s.nDecimals; break; }
    }
    const LimitProposal lp = proposeLimits(stats, pSpin->value(), nDecimals);
    writeLimits(ci, keys, lp.dMin, lp.dMax);
}

bool JudgePage::writeLimits(const abi::CheckItem& ci, const LimitKeys& keys, double dMin, double dMax) {
    // 20260914 ZJH 两个键各写各的，单边限只写有的那一边。第一个写失败就停，不写第二个——
    // 只写进一半会造出 min>max 或者"上限改了下限没改"这种比不改更糟的状态
    QString strErr;
    if (!keys.strMinKey.isEmpty() && !m_fnSetParam(keys.strMinKey, dMin, &strErr)) {
        m_pHint->setText(QStringLiteral("下限没写进去：%1").arg(strErr));
        return false;
    }
    if (!keys.strMaxKey.isEmpty() && !m_fnSetParam(keys.strMaxKey, dMax, &strErr)) {
        m_pHint->setText(QStringLiteral("上限没写进去：%1").arg(strErr));
        return false;
    }
    m_pHint->setText(QStringLiteral("「%1」已写入 %2").arg(ci.strName, formatRange(
        keys.strMinKey.isEmpty() ? -1e9 : dMin, keys.strMaxKey.isEmpty() ? 1e9 : dMax, ci.strUnit)));
    emit limitChanged(keys.strMaxKey.isEmpty() ? keys.strMinKey : keys.strMaxKey);
    return true;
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
    writeLimits(ci, keys, r.dMin, r.dMax);   // 20260915 ZJH 与「按图集」共用同一条写回路
}

}
