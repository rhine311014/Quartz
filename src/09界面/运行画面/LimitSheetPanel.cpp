// 20260925 ZJH B8：判定上下限总表面板（见 LimitSheetPanel.h 头注）
#include "LimitSheetPanel.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "Theme.h"   // 越限的实测用 NG 字色、说明用次要字色
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态（20261028 ZJH P3-h：口径收进 ⓘ，InfoTip 也在这里）

#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>   // 延后重铺表格
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>

namespace quartz::ui {

namespace {
constexpr int kColItem = 0;   // 检查项（节点 · 名字 单位）
constexpr int kColMin  = 1;   // 下限（可改）
constexpr int kColSeen = 2;   // 实测（只读）
constexpr int kColMax  = 3;   // 上限（可改）

QString undoKey(const QString& strNode, const QString& strKey) { return strNode + QLatin1Char('|') + strKey; }

// 20260925 ZJH 按小数位取整：写回的数与参数表显示的一致（同改限小窗 / 判定页）
double roundTo(double d, int nDecimals) {
    if (std::abs(d) >= 1e9) return d;   // 哨兵不取整
    const double dScale = std::pow(10.0, qBound(0, nDecimals, 10));
    return std::round(d * dScale) / dScale;
}
}

LimitSheetPanel::LimitSheetPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pRoot = new QVBoxLayout(this);
    pRoot->setContentsMargins(0, 0, 0, 0);
    m_pHead = new QLabel(this);
    m_pHead->setTextFormat(Qt::PlainText);   // 工位名、节点名来自方案
    m_pHead->setWordWrap(true);
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：表头一行 = 表头字 + 右端 ⓘ（改限口径收进 ⓘ，原来是表下面一段常驻小字）
    auto* pHeadRow = new QHBoxLayout;                 // 20261028 ZJH 表头一行
    pHeadRow->addWidget(m_pHead, 1);                  // 20261028 ZJH 表头字吃满（动态：工位 + 数据来源 + 只读原因）
    // 20260925 ZJH 口径写在表下：改了就生效但不存盘、SPC 会重新计数——这两件事不说，用户会以为点了就存了、或以为 SPC 坏了
    // 20261028 ZJH P3-h：这段口径收进表头右端的 ⓘ（原字原样）
    auto* pTip = new InfoTip(tr("双击下限 / 上限直接改，改完立即生效（下一件起）；清空或写「不限」= 放开这一边。"
                                "不单独存盘：用「保存」或 Ctrl+S。改限之后，生产 SPC 这一项会重新计数。"), this);
    pHeadRow->addWidget(pTip, 0, Qt::AlignTop);       // 20261028 ZJH 贴表头第一行
    pRoot->addLayout(pHeadRow);   // 20261028 ZJH 表头一行摆在表格上面

    m_pTable = new QTableWidget(this);
    m_pTable->setColumnCount(4);
    m_pTable->setHorizontalHeaderLabels({tr("检查项"), tr("下限"), tr("实测"), tr("上限")});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectItems);
    // 20260925 ZJH 双击（或选中后再点、或按 F2）进编辑；列宽 Interactive、填完量一次（ResizeToContents 配逐项 setItem 是 O(n²)）
    m_pTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed);
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(false);
    connect(m_pTable, &QTableWidget::cellChanged, this, &LimitSheetPanel::onCellChanged);
    pRoot->addWidget(m_pTable, 1);
    // 20261028 ZJH P3-g（审核 V12）：这个工位还没有可改的判定项时，表格位摆空状态（原来只在表头写一长句、下面一张空表）
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本面板所有）
    m_pEmpty->setContent(QString::fromLatin1(icons::kListChecks), tr("还没有可改的判定项"), tr("先在「图像源 · 图集」页对图集「模拟运行」，或让流程跑一轮"));   // 20261028 ZJH 图标 + 标题 + 下一步
    m_pTable->hide();   // 20261028 ZJH P3-gi 评审 7：起始还没有行——先摆空状态（同报警面板、图集；setRows 按有没有行换），不先露一张空表
    pRoot->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    // ---- 底部一行：按图集 + 边距 + 撤回 ----
    auto* pRow = new QHBoxLayout;
    m_pBtnImageSet = new QPushButton(tr("全部按图集"), this);
    m_pBtnImageSet->setToolTip(tr("有图集统计的项，按图集里的极值 ± 边距（按极差）定上下限——新尺寸一次设完。"
                                              "先在第 ② 步对图集「模拟运行」"));
    connect(m_pBtnImageSet, &QPushButton::clicked, this, &LimitSheetPanel::onApplyImageSet);
    m_pMargin = new QDoubleSpinBox(this);
    m_pMargin->setRange(0.0, 1000.0);
    m_pMargin->setDecimals(1);
    m_pMargin->setValue(10.0);   // 与节点设置窗口判定页「按图集」同一个缺省：极值再放宽一成
    m_pMargin->setPrefix(tr("边距 "));
    m_pMargin->setSuffix(QStringLiteral(" %"));
    m_pBtnRevert = new QPushButton(this);
    connect(m_pBtnRevert, &QPushButton::clicked, this, &LimitSheetPanel::onRevert);
    pRow->addWidget(m_pBtnImageSet);
    pRow->addWidget(m_pMargin);
    pRow->addStretch(1);
    pRow->addWidget(m_pBtnRevert);
    pRoot->addLayout(pRow);

    // 20261028 ZJH P3-h：原来这里表下的口径说明（次要色，P3-e 登记成跟主题）挪到表头右端的 ⓘ
    refreshRevertButton();
}

void LimitSheetPanel::setRows(const QString& strStation, const QVector<LimitSheetRow>& vecRows, const QString& strReadOnlyNote) {
    if (strStation != m_strStation) m_mapOriginal.clear();   // 换了工位：撤回记录属于另一个工位，作废
    m_strStation = strStation;
    m_vecRows = vecRows;
    m_bReadOnly = !strReadOnlyNote.isEmpty();
    // 表头：哪个工位、多少项、有几项有图集；只读时写原因
    int nImageSet = 0;
    int nLimits = 0;   // 20261027 ZJH A1 评审次要：说明行（AI 工具自带判定）不算「判定限」
    for (const LimitSheetRow& row : m_vecRows) {
        if (row.bHasImageSet) ++nImageSet;
        if (!row.bSelfJudged) ++nLimits;
    }
    // 20261028 ZJH P3-g：没有行时表头只写工位名，「还没有可改的判定项」与下一步改由下面的空状态说
    QString strHead = m_vecRows.isEmpty()
        ? tr("工位「%1」").arg(strStation)   // 20261028 ZJH 没有行：只写工位名
        : tr("工位「%1」 · %2 项判定限，%3 项有图集统计").arg(strStation).arg(nLimits).arg(nImageSet);
    m_pEmpty->setVisible(m_vecRows.isEmpty());   // 20261028 ZJH P3-g：没有行 → 空状态代替表格
    m_pTable->setVisible(!m_vecRows.isEmpty());   // 20261028 ZJH 有行才摆表
    if (m_bReadOnly) strHead += tr("\n只读：%1").arg(strReadOnlyNote);
    m_pHead->setText(strHead);
    m_pBtnImageSet->setEnabled(!m_bReadOnly && nImageSet > 0);
    m_pMargin->setEnabled(!m_bReadOnly && nImageSet > 0);
    refill();
    refreshRevertButton();
}

void LimitSheetPanel::refill() {
    const QSignalBlocker blocker(m_pTable);   // 填表不算用户改格子
    m_bFilling = true;
    const ThemeTokens& tk = Theme::instance().tokens();
    m_pTable->setUpdatesEnabled(false);
    m_pTable->setRowCount(0);
    for (int i = 0; i < m_vecRows.size(); ++i) {
        const LimitSheetRow& row = m_vecRows.at(i);
        m_pTable->insertRow(i);
        // 检查项：「节点 · 名字（单位）」；悬停给出来源键，查配置时对得上
        // 20260930 ZJH P6g：项名与单位上屏译（行里存的是原文：去重、对图集统计、取产线值都按原文）
        QString strItem = QStringLiteral("%1 · %2").arg(row.strNode, trTool(row.strItem));
        if (!row.strUnit.isEmpty()) strItem += tr("（%1）").arg(trTool(row.strUnit));
        auto* pItem = new QTableWidgetItem(strItem);
        pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);
        pItem->setToolTip(row.bSelfJudged ? tr("这个 AI 工具的判定阈值（置信度、异常分数、各类面积……）在工具自己的参数里改")   // 20261027 ZJH A1 评审次要
                                          : tr("%1\n下限键：%2\n上限键：%3").arg(row.strSource,
                          row.keys.strMinKey.isEmpty() ? QStringLiteral("—") : row.keys.strMinKey,
                          row.keys.strMaxKey.isEmpty() ? QStringLiteral("—") : row.keys.strMaxKey));
        m_pTable->setItem(i, kColItem, pItem);
        // 下限 / 上限：没有这一边的键、或只读时不可编辑
        auto makeLimit = [&](bool bLower) {
            const bool bHasKey = !(bLower ? row.keys.strMinKey : row.keys.strMaxKey).isEmpty();
            auto* p = new QTableWidgetItem(limitCellText(bLower ? row.dMin : row.dMax, bHasKey, row.nDecimals));
            p->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            if (!bHasKey || m_bReadOnly) {
                p->setFlags(p->flags() & ~Qt::ItemIsEditable);
                p->setForeground(tk.colorTextDim);
            }
            return p;
        };
        m_pTable->setItem(i, kColMin, makeLimit(true));
        m_pTable->setItem(i, kColMax, makeLimit(false));
        // 实测：只读；越限用 NG 字色；悬停给均值与 σ
        auto* pSeen = new QTableWidgetItem(seenCellText(row));
        pSeen->setFlags(pSeen->flags() & ~Qt::ItemIsEditable);
        if (row.seen == LimitSheetRow::Seen::None) pSeen->setForeground(tk.colorTextDim);
        else if (row.bOutside) pSeen->setForeground(tk.colorNgText);
        if (row.seen != LimitSheetRow::Seen::None) {
            pSeen->setToolTip(tr("%1 %2 个样本\n最小 %3  最大 %4  均值 %5%6")
                                  .arg(row.seen == LimitSheetRow::Seen::ImageSet ? tr("图集") : tr("产线近期"))
                                  .arg(row.n)
                                  .arg(QString::number(row.dSeenMin, 'g', 6), QString::number(row.dSeenMax, 'g', 6),
                                       QString::number(row.dMean, 'g', 6),
                                       row.seen == LimitSheetRow::Seen::ImageSet ? QStringLiteral("  σ %1").arg(QString::number(row.dSigma, 'g', 4)) : QString()));
        }
        m_pTable->setItem(i, kColSeen, pSeen);
    }
    m_pTable->resizeColumnsToContents();   // 填完量一次
    for (int c = 0; c < m_pTable->columnCount(); ++c) {
        if (m_pTable->columnWidth(c) > 220) m_pTable->setColumnWidth(c, 220);   // 单列封顶：面板只占右栏一窄条
    }
    m_pTable->setUpdatesEnabled(true);
    m_bFilling = false;
}

void LimitSheetPanel::onCellChanged(int nRow, int nCol) {
    if (m_bFilling || m_bReadOnly) return;
    if (nRow < 0 || nRow >= m_vecRows.size() || (nCol != kColMin && nCol != kColMax)) return;
    const bool bLower = nCol == kColMin;
    const LimitSheetRow& row = m_vecRows.at(nRow);
    QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);
    if (!pCell) return;
    double dNew = 0.0;
    double dWritten = 0.0;   // 20260925 ZJH P3 复查 R8：真正写进方案的值（可能被规格钳过）
    QString strErr;
    if (!parseLimitCell(pCell->text(), bLower, &dNew)) {
        strErr = tr("「%1」不是数——写数，或清空 / 写「不限」放开这一边").arg(pCell->text().trimmed());
    } else {
        dNew = roundTo(dNew, row.nDecimals);
        // 与另一边一起查：下限不能大于上限（写反之后每一件都判 NG）
        const double dMinCheck = bLower ? dNew : row.dMin;
        const double dMaxCheck = bLower ? row.dMax : dNew;
        strErr = limitEditError(row.keys, dMinCheck, dMaxCheck);
        if (strErr.isEmpty() && dNew == (bLower ? row.dMin : row.dMax)) {
            // 没改（比如只是把 12.50 敲成 12.5）：不写、不记审计，把格子摆回规范写法
            QMetaObject::invokeMethod(this, [this] { refill(); }, Qt::QueuedConnection);
            return;
        }
        if (strErr.isEmpty()) writeLimit(nRow, bLower, dNew, &dWritten, &strErr);
    }
    const QString strSide = bLower ? tr("下限") : tr("上限");
    if (!strErr.isEmpty()) {
        emit hintRequested(tr("「%1」%2没改：%3").arg(trTool(row.strItem), strSide, strErr), 6000);
    } else if (dWritten != dNew) {
        // 20260925 ZJH P3 复查 R8：规格把它钳了——照实说写进去的是多少，不说用户敲的那个数
        emit hintRequested(tr("「%1」%2超出这个参数的范围，已按规格写成 %3（下一件起生效，未存盘）")
                               .arg(trTool(row.strItem), strSide, limitCellText(dWritten, true, row.nDecimals)), 8000);
    } else {
        emit hintRequested(tr("「%1」%2已改为 %3，下一件起生效（未存盘）").arg(trTool(row.strItem), strSide, limitCellText(dNew, true, row.nDecimals)), 4000);
    }
    // 成功：显示规范写法与新的越限判断；失败：格子退回原值。**延后一拍**重铺：本槽是在这个格子的 setData 里发出来的，
    // 当场 setRowCount(0) 会删掉正在提交的那个格子，从它自己的调用栈底下抽走对象
    QMetaObject::invokeMethod(this, [this] { refill(); }, Qt::QueuedConnection);
}

bool LimitSheetPanel::writeLimit(int nRow, bool bLower, double dValue, double* pWritten, QString* pErr) {
    LimitSheetRow& row = m_vecRows[nRow];
    const QString strKey = bLower ? row.keys.strMinKey : row.keys.strMaxKey;
    if (strKey.isEmpty() || !m_fnWrite) { if (pErr) *pErr = tr("这一项没有这一边的限值参数"); return false; }
    const double dOld = bLower ? row.dMin : row.dMax;
    double dActual = dValue;   // 20260925 ZJH P3 复查 R8：宿主回填真正写进去的值（规格钳位之后）
    if (!m_fnWrite(m_strStation, row.strNode, strKey, dValue, &dActual, pErr)) return false;
    if (pWritten) *pWritten = dActual;
    const QString strUndo = undoKey(row.strNode, strKey);
    if (!m_mapOriginal.contains(strUndo)) m_mapOriginal.insert(strUndo, dOld);   // 只记第一次改之前的值
    if (bLower) row.dMin = dActual; else row.dMax = dActual;
    recomputeSeen(row);   // 20260925 ZJH P3 复查 R8：超限件数按保存的逐件值重算，不再按极值估
    // 发信号放在最后：宿主收到后会（延后一拍）按方案重建整张表，本函数里对 row 的引用不能在那之后再用
    emit limitWritten(m_strStation, row.strNode, strKey);
    refreshRevertButton();
    return true;
}

void LimitSheetPanel::onApplyImageSet() {
    if (m_bReadOnly) return;
    // 20260925 ZJH 先确认再写：一次改十几项、立即生效，不能点一下就悄悄全换了
    int nCandidates = 0;
    for (const LimitSheetRow& row : m_vecRows) if (row.bHasImageSet) ++nCandidates;
    if (nCandidates == 0) return;
    QMessageBox box(QMessageBox::Question, tr("按图集定限"),
                    tr("按图集极值 ± %1%（按极差）给 %2 项定上下限，改完立即生效。").arg(m_pMargin->value()).arg(nCandidates),
                    QMessageBox::NoButton, this);
    box.setInformativeText(tr("只写有键的那一边（单边限的另一边不动）。写反或出错的项跳过并在底栏说明；「撤回本页改动」可以退回。"));
    QPushButton* pGo = box.addButton(tr("写入"), QMessageBox::AcceptRole);
    box.addButton(tr("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(pGo);
    box.exec();
    if (box.clickedButton() != pGo) return;
    // 20260925 ZJH P3 复查 R8：**确认之后按此刻的表重新算**，不用确认前记下的行号。确认框是嵌套事件循环，
    // 期间一批图集跑完就会重建整张表（行数、行序都可能变），按旧行号写会把 C 的建议值写进 D 的键、或者越界
    int nDone = 0;
    QStringList lstFail;
    for (int i = 0; i < m_vecRows.size(); ++i) {
        const LimitSheetRow row = m_vecRows.at(i);   // 拷贝：writeLimit 会改 m_vecRows[i]
        if (!row.bHasImageSet) continue;
        const LimitProposal prop = proposeLimits(row.imageSet, m_pMargin->value(), row.nDecimals);
        const double dMin = row.keys.strMinKey.isEmpty() ? row.dMin : prop.dMin;
        const double dMax = row.keys.strMaxKey.isEmpty() ? row.dMax : prop.dMax;
        QString strErr = limitEditError(row.keys, dMin, dMax);
        // 先下限后上限，第一个失败就停（只写一半会造出 min>max 这种比不改更糟的状态，与判定页同款）
        if (strErr.isEmpty() && !row.keys.strMinKey.isEmpty() && dMin != row.dMin) writeLimit(i, true, dMin, nullptr, &strErr);
        if (strErr.isEmpty() && !row.keys.strMaxKey.isEmpty() && dMax != row.dMax) writeLimit(i, false, dMax, nullptr, &strErr);
        if (strErr.isEmpty()) ++nDone;
        else lstFail << tr("%1：%2").arg(trTool(row.strItem), strErr);
    }
    refill();
    emit hintRequested(lstFail.isEmpty()
                           ? tr("已按图集给 %1 项定限，下一件起生效（未存盘）").arg(nDone)
                           : tr("按图集定限：%1 项写入，%2 项没写：%3").arg(nDone).arg(lstFail.size()).arg(lstFail.join(tr("；"))),
                       lstFail.isEmpty() ? 5000 : 12000);
}

void LimitSheetPanel::onRevert() {
    if (m_mapOriginal.isEmpty() || !m_fnWrite) return;
    int nBack = 0;
    QStringList lstFail;
    // 逐键写回第一次改之前的值；写成功的从记录里拿掉，失败的留着（再点一次还能试）
    const QHash<QString, double> mapTodo = m_mapOriginal;
    for (auto it = mapTodo.cbegin(); it != mapTodo.cend(); ++it) {
        const QString strNode = it.key().section(QLatin1Char('|'), 0, 0);
        const QString strKey = it.key().section(QLatin1Char('|'), 1);
        QString strErr;
        double dActual = it.value();
        if (!m_fnWrite(m_strStation, strNode, strKey, it.value(), &dActual, &strErr)) { lstFail << tr("%1.%2：%3").arg(strNode, strKey, strErr); continue; }
        m_mapOriginal.remove(it.key());
        ++nBack;
        for (LimitSheetRow& row : m_vecRows) {   // 表上的现值跟着退回，实测按退回后的限值重算（R8）
            if (row.strNode != strNode) continue;
            if (row.keys.strMinKey == strKey) row.dMin = dActual;
            if (row.keys.strMaxKey == strKey) row.dMax = dActual;
            recomputeSeen(row);
        }
        emit limitWritten(m_strStation, strNode, strKey);
    }
    refill();
    refreshRevertButton();
    emit hintRequested(lstFail.isEmpty() ? tr("已撤回 %1 项限值改动").arg(nBack)
                                         : tr("撤回 %1 项，%2 项没退回：%3").arg(nBack).arg(lstFail.size()).arg(lstFail.join(tr("；"))),
                       lstFail.isEmpty() ? 4000 : 10000);
}

void LimitSheetPanel::resetUndo() {
    m_mapOriginal.clear();   // 20260925 ZJH P3 复查 R8：换了配方，旧配方的原值一个都不能再写（见头文件）
    refreshRevertButton();
}

void LimitSheetPanel::refreshRevertButton() {
    m_pBtnRevert->setText(m_mapOriginal.isEmpty() ? tr("撤回本页改动")
                                                  : tr("撤回本页改动（%1）").arg(m_mapOriginal.size()));
    m_pBtnRevert->setEnabled(!m_mapOriginal.isEmpty() && !m_bReadOnly);
    m_pBtnRevert->setToolTip(tr("把这一页改过的限值退回到第一次改之前（逐键写回，审计照记）"));
}

}
