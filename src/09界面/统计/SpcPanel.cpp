// 20260913 ZJH H2 P2：SPC 页签实现。见 SpcPanel.h 头注说明为什么是"拉"不是"推"。
#include "SpcPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "SpcChart.h"
#include "SpcStore.h"
#include "Theme.h"
#include <QComboBox>
#include <QHeaderView>      // 20260928 ZJH ⑤b P7b：各穴对比表的列宽（按比例铺满，不量内容）
#include <QSignalBlocker>
#include <QTableWidget>
#include <climits>          // 20260928 ZJH ⑤b P7b：INT_MIN（还没选过穴位）
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>
#include <algorithm>   // 20260913 ZJH std::max（标红回看窗口的起点）
#include "Clock.h"     // 20260913 ZJH foundation::nowUs()，判「已停更」用
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {
namespace {
// 20260928 ZJH ⑤b P7b：各穴对比表的六列
// 20260930 ZJH P6e：按值返回、每次现译——函数内的 static 会把第一次调用时的语言钉住
QStringList compareHeaders() {
    return {QCoreApplication::translate("quartz::ui::SpcPanel", "穴位"), QStringLiteral("n"), QCoreApplication::translate("quartz::ui::SpcPanel", "均值"),
            QStringLiteral("σ"), QStringLiteral("Cpk"), QCoreApplication::translate("quartz::ui::SpcPanel", "判异")};
}
}   // namespace

SpcPanel::SpcPanel(SpcStore* pStore, QWidget* pParent) : QWidget(pParent), m_pStore(pStore) {
    m_pCombo = new QComboBox;
    m_pBtnRebase = new QPushButton(tr("重算基线"));
    m_pBtnRebase->setToolTip(tr("用最近的点重新算控制限。换型、换批、改过判定上下限之后用"));
    m_pBtnPopout = new QPushButton(tr("弹出"));
    QHBoxLayout* pTop = new QHBoxLayout;
    pTop->setContentsMargins(0, 0, 0, 0);
    pTop->addWidget(m_pCombo, 1);
    // 20260928 ZJH ⑤b P7b（R13）：第二级「穴位」——固定穴位模式每穴一条序列，选哪个穴看哪条；不分穴的项藏起来
    m_pCavityCombo = new QComboBox;
    m_pCavityCombo->setToolTip(tr("固定穴位：每个穴单独一条序列（各穴的工艺不一样，并在一起看不出是哪个穴在漂）"));
    m_pCavityCombo->hide();
    pTop->addWidget(m_pCavityCombo);
    pTop->addWidget(m_pBtnRebase);
    pTop->addWidget(m_pBtnPopout);

    m_pChartI = new SpcChart;
    m_pChartMr = new SpcChart;
    m_pLblCap = new QLabel;
    m_pLblCap->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 现场要抄数
    m_pLblCap->setWordWrap(true);
    m_pLblState = new QLabel;
    // 20260928 ZJH ⑤b P7b：各穴对比小表。列宽按比例铺满（不量内容，见记忆「QTableWidget 自动列宽的 O(n²) 卡死」）；
    // 不给选中（选中行不认前景色，最差那一行的红会被选中色盖掉）；点一行 = 第二级切到那一穴
    m_pCompare = new QTableWidget(0, static_cast<int>(compareHeaders().size()));
    m_pCompare->setHorizontalHeaderLabels(compareHeaders());
    m_pCompare->verticalHeader()->setVisible(false);
    m_pCompare->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_pCompare->setSelectionMode(QAbstractItemView::NoSelection);
    m_pCompare->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pCompare->setToolTip(tr("各穴对比：Cpk 最低的那一穴标红；判异列是眼下成立的规则。点一行看那一穴的控制图"));
    m_pCompare->hide();

    QVBoxLayout* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pLay->addLayout(pTop);
    pLay->addWidget(m_pChartI, 3);
    pLay->addWidget(m_pChartMr, 2);
    pLay->addWidget(m_pLblCap);
    pLay->addWidget(m_pLblState);
    pLay->addWidget(m_pCompare, 2);   // 20260928 ZJH ⑤b P7b

    connect(m_pBtnPopout, &QPushButton::clicked, this, &SpcPanel::popoutRequested);
    connect(m_pBtnRebase, &QPushButton::clicked, this, [this] {
        SpcKey key;   // 20260928 ZJH ⑤b P7b：重算的是当前看的那一条（分穴时是那一穴）
        if (!m_pStore || !currentKey(&key)) return;
        m_pStore->recomputeBaseline(key);
        refresh();
    });
    connect(m_pCombo, &QComboBox::currentIndexChanged, this, [this](int) {
        rebuildCavityList();   // 20260928 ZJH ⑤b P7b：换了检查项，第二级跟着换
        refresh();
    });
    connect(m_pCavityCombo, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
    connect(m_pCompare, &QTableWidget::cellClicked, this, [this](int nRow, int) {
        // 20260928 ZJH ⑤b P7b：点对比表的一行 = 看那一穴（行的第一格记着穴位号）
        const QTableWidgetItem* pItem = m_pCompare->item(nRow, 0);
        if (!pItem) return;
        const int nIdx = m_pCavityCombo->findData(pItem->data(Qt::UserRole));
        if (nIdx >= 0) m_pCavityCombo->setCurrentIndex(nIdx);
    });
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { refresh(); });

    // 20260913 ZJH 100 ms 跟着节流器的节奏拉一次
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &SpcPanel::refresh);
    m_timer.start();
}

void SpcPanel::rebuildItemList() {
    if (!m_pStore) return;
    const QVector<SpcKey> vecKeys = m_pStore->keys();
    // 20260913 ZJH 只在序列集合变了时重建。每次 refresh 都重建的话，用户刚选的项会被立刻重置回第一项
    if (vecKeys.size() == m_nKeyCount) return;
    // 20260928 ZJH ⑤b P7b（R13）：第一级按「工位 · 节点 · 项」分组。按组的身份复选，不按字——组名带穴数，来了新穴字就变了
    const int nOld = m_pCombo->currentIndex();
    const bool bHadSel = nOld >= 0 && nOld < m_vecGroups.size();
    const SpcItemGroup oldSel = bHadSel ? m_vecGroups[nOld] : SpcItemGroup{};
    m_vecGroups = spcItemGroups(vecKeys);
    int nIdx = 0;
    for (int i = 0; bHadSel && i < m_vecGroups.size(); ++i) {
        const SpcItemGroup& g = m_vecGroups[i];
        if (g.strStation == oldSel.strStation && g.strNode == oldSel.strNode && g.strItem == oldSel.strItem) { nIdx = i; break; }
    }
    {
        const QSignalBlocker blocker(m_pCombo);
        m_pCombo->clear();
        for (const SpcItemGroup& g : m_vecGroups) m_pCombo->addItem(spcItemText(g));
        m_pCombo->setCurrentIndex(m_vecGroups.isEmpty() ? -1 : nIdx);
    }
    rebuildCavityList();   // 这一项可能刚多了一个穴
    m_nKeyCount = static_cast<int>(vecKeys.size());
}

void SpcPanel::rebuildCavityList() {
    const int nGroup = m_pCombo->currentIndex();
    const bool bValid = nGroup >= 0 && nGroup < m_vecGroups.size();
    const QVector<int> vecCav = bValid ? m_vecGroups[nGroup].vecCavities : QVector<int>{};
    const QVariant varKeep = m_pCavityCombo->currentData();   // 正看的穴位号（没选过为空）
    const QSignalBlocker blocker(m_pCavityCombo);
    m_pCavityCombo->clear();
    for (int nCavity : vecCav) m_pCavityCombo->addItem(spcCavityText(nCavity), nCavity);
    int nIdx = varKeep.isValid() ? m_pCavityCombo->findData(varKeep) : -1;
    if (nIdx < 0) {
        // 缺省看第一个真正的穴（同一项换过模式时跳过「不分穴」那条）
        for (int i = 0; i < vecCav.size(); ++i) {
            if (vecCav[i] >= 0) { nIdx = i; break; }
        }
    }
    m_pCavityCombo->setCurrentIndex(vecCav.isEmpty() ? -1 : std::max(nIdx, 0));
    m_pCavityCombo->setVisible(bValid && m_vecGroups[nGroup].isCavity());
}

bool SpcPanel::currentKey(SpcKey* pKey) const {
    const int nGroup = m_pCombo->currentIndex();
    if (nGroup < 0 || nGroup >= m_vecGroups.size()) return false;
    const SpcItemGroup& g = m_vecGroups[nGroup];
    int nCavity = g.vecCavities.isEmpty() ? -1 : g.vecCavities.first();   // 不分穴的项就这一条
    if (m_pCavityCombo->currentIndex() >= 0) nCavity = m_pCavityCombo->currentData().toInt();
    *pKey = SpcKey{g.strStation, g.strNode, g.strItem, nCavity};
    return true;
}

void SpcPanel::refreshCompare() {
    const int nGroup = m_pCombo->currentIndex();
    if (!m_pStore || nGroup < 0 || nGroup >= m_vecGroups.size() || !m_vecGroups[nGroup].isCavity()) {
        m_pCompare->hide();
        return;
    }
    const QVector<SpcCavityRow> vecRows = spcCavityRows(*m_pStore, m_vecGroups[nGroup]);
    if (m_pCompare->rowCount() != vecRows.size()) m_pCompare->setRowCount(static_cast<int>(vecRows.size()));
    const ThemeTokens& t = Theme::instance().tokens();
    auto num = [](bool bHas, double d, int nDec) { return bHas ? QString::number(d, 'f', nDec) : QStringLiteral("—"); };
    for (int i = 0; i < vecRows.size(); ++i) {
        const SpcCavityRow& r = vecRows[i];
        // 20261029 ZJH 审核 P3b2：基线全同值（不冻结、接着攒）的那一穴，判异列写明「暂不判异」（同单项面板 A7-3 的说法）——
        // 原来写「—」，与「判过了、没有规则成立」分不出来，现场会以为这一穴稳
        const QString strRules = r.bFlatBaseline ? tr("基线没有波动，暂不判异") : spcRulesText(r.nActiveRules);   // 20261029 ZJH 判异列的字
        const QStringList lstCells{spcCavityText(r.nCavity), QString::number(r.n), num(r.n > 0, r.dMean, 3),
                                   num(r.bHasSigma, r.dSigma, 3), num(r.bHasCpk, r.dCpk, 2), strRules};
        for (int c = 0; c < lstCells.size(); ++c) {
            QTableWidgetItem* pItem = m_pCompare->item(i, c);
            if (!pItem) {   // 行数变了才新建格子；其余每 100 ms 只改字，不重建
                pItem = new QTableWidgetItem;
                m_pCompare->setItem(i, c, pItem);
            }
            if (pItem->text() != lstCells[c]) pItem->setText(lstCells[c]);
            // 最差的那一穴整行标红；判异列有规则成立时也标红
            const bool bRed = r.bWorst || (c == 5 && r.nActiveRules != 0);
            pItem->setForeground(bRed ? QBrush(t.colorNgText) : QBrush(t.colorText));
            // 20261029 ZJH 审核 P3b2：判异列窄、长字会被省略——全同值那一穴悬停看全文（别的格不设，悬停仍是整张表的说明）
            if (c == 5) pItem->setToolTip(r.bFlatBaseline ? strRules : QString());
        }
        m_pCompare->item(i, 0)->setData(Qt::UserRole, r.nCavity);   // 点这一行切过去用
    }
    m_pCompare->show();
}

void SpcPanel::refresh() {
    // 20260913 ZJH 修复项 3-1：页签没显示时（主窗口切到「判定/统计/参数」别的页签，
    // 或弹出窗被最小化/整个被其它窗口遮住到 isVisible() 判假的程度）没有人看这张图，
    // 10 Hz 定时器照跑只是白白占 UI 线程；等页签/窗口重新可见，下一次 tick 自然把缺的一段补上
    if (!isVisible()) return;
    if (!m_pStore) return;
    rebuildItemList();
    SpcKey key;   // 20260928 ZJH ⑤b P7b：第一级的组 + 第二级的穴位 = 这条序列
    if (!currentKey(&key)) {
        m_pLblState->setText(tr("暂无检查项数据"));
        m_pCompare->hide();
        return;
    }
    const SpcSeries* pS = m_pStore->series(key);
    if (!pS) return;

    QVector<double> vecVals;
    vecVals.reserve(pS->vecPoints.size());
    for (const SpcPoint& p : pS->vecPoints) vecVals.push_back(p.dValue);

    // 20260913 ZJH Critical 修复：标红集合增量维护改用「全局序号」判断扫描范围，不再用 nPartNo——
    // 见头文件成员注释：nPartNo 真相机恒为 0，按件号回溯的旧写法在真机上会让标红永久停摆。
    // nTotalAppended 是"本序列历来追加过多少个点"的单调计数，缓冲里下标 i 的点对应的全局序号
    // 是 nBase + i（nBase = 下标 0 那个点的全局序号），与取图来源无关、永远唯一
    const quint64 nTotal = pS->nTotalAppended;
    const int nSize = static_cast<int>(pS->vecPoints.size());
    const quint64 nBase = nTotal - static_cast<quint64>(nSize);   // 下标 0 的点的全局序号

    // 20260913 ZJH 什么时候必须整段重扫：① 换了检查项；② 序列被重置（nTotalAppended 倒退，
    // 对应规格限变化把序列清空重来，见 SpcStore::appendPoint 的重置分支）；③ 限线变了
    // （基线刚冻结，或点了「重算基线」）——哪些点算违规是相对限线判的，限线一变必须重判。
    // 其余情况只扫"上次扫到之后"新追加的点，增量代价与新点数成正比，与缓冲深度无关
    const bool bKeyChanged = !(key == m_keyViolationScan);
    const bool bLimitsChanged =
        pS->limits.bValid != m_limitsViolationScan.bValid ||
        pS->limits.dCenter != m_limitsViolationScan.dCenter ||
        pS->limits.dSigmaWithin != m_limitsViolationScan.dSigmaWithin ||
        pS->limits.dUclI != m_limitsViolationScan.dUclI ||
        pS->limits.dLclI != m_limitsViolationScan.dLclI;
    if (!m_bScanValid || bKeyChanged || nTotal < m_nScannedSeq || bLimitsChanged) {
        m_setViolationSeq.clear();
        m_nScannedSeq = nBase;
        m_bScanValid = true;
    }
    // 20260913 ZJH 没整段重扫时，若缓冲把"上次扫到的序号"对应的点环形淘汰掉了，
    // m_nScannedSeq 会落在 nBase 之前——从缓冲现存最旧的点（nBase）接着扫，不必往前补（补不到了）
    if (m_nScannedSeq < nBase) m_nScannedSeq = nBase;
    m_keyViolationScan = key;
    m_limitsViolationScan = pS->limits;

    // 20260913 ZJH 标红的点：对每个点回看它结尾的 15 点窗口是否命中规则。
    // 与 store 里判"要不要发信号"是两件事——那边只在跳变时发一次，这里**每个越界点都标**（设计 D-10）。
    // bFrozen 为假时 limits.bValid 也为假，evaluateRules 本身会返回空，这里额外判 bFrozen
    // 只是省掉基线期每 tick 的空转——同时刻意不把基线期已追加的点纳入 m_nScannedSeq 之外的扫描，
    // 冻结瞬间的限线变化已经走上面的 bLimitsChanged 整段重扫分支处理
    if (pS->bFrozen) {
        for (quint64 nSeq = m_nScannedSeq; nSeq < nTotal; ++nSeq) {
            const int i = static_cast<int>(nSeq - nBase);
            const int nFrom = std::max(0, i - 14);
            QVector<double> vecWin;
            for (int k = nFrom; k <= i; ++k) vecWin.push_back(pS->vecPoints[k].dValue);
            if (!evaluateRules(vecWin, pS->limits, m_pStore->ruleMask()).isEmpty()) {
                m_setViolationSeq.insert(nSeq);
            }
        }
    }
    m_nScannedSeq = nTotal;

    // 20260913 ZJH 附带问题 2 的修复：裁掉已经被环形淘汰出缓冲的序号，否则这个集合只增不减，
    // 7×24 下无界增长，正是这套增量扫描原本想省掉的那种常驻开销
    for (auto it = m_setViolationSeq.begin(); it != m_setViolationSeq.end(); ) {
        if (*it < nBase) it = m_setViolationSeq.erase(it);
        else ++it;
    }

    // 20260913 ZJH 交给图表的是**当前缓冲里的下标**——SpcChart::setViolationPoints 现在按下标判断，
    // 不用件号（真相机恒为 0，见头文件成员注释）
    QSet<int> setBadIdx;
    for (quint64 nSeq : m_setViolationSeq) setBadIdx.insert(static_cast<int>(nSeq - nBase));

    m_pChartI->setSpec(pS->dLsl, pS->dUsl);
    m_pChartI->setViolationPoints(setBadIdx);
    m_pChartI->setData(pS->vecPoints, pS->limits, false);
    m_pChartMr->setViolationPoints({});
    m_pChartMr->setData(pS->vecPoints, pS->limits, true);

    const SpcCapability cap = computeCapability(vecVals, pS->limits, pS->dLsl, pS->dUsl);
    auto num = [](bool bHas, double d) { return bHas ? QString::number(d, 'f', 2) : QStringLiteral("—"); };
    // 20260913 ZJH 修复项 1：「均值」后面必须接当前整体均值（cap.dMeanOverall），不是冻结的基线
    // 中心——过程漂到规格外时界面若仍显示基线均值，会被操作员读成"现在的平均值"，是误导。
    // 另加一个「中心」数字同时显示基线中心线（cap.dMean），两者差得远本身就是过程偏心/不稳的信号
    // 20260928 ZJH ⑤b P7b 顺带：基线冻结前 computeCapability 整个不算（均值、中心、σ 都给 0），原来这时写「均值 0.000　中心 0.000」——
    // 均值按缓冲里的点自己算，中心与 σ 没有就写「—」（与各穴对比表同一口径）
    double dSumNow = 0.0;
    for (double d : vecVals) dSumNow += d;
    const double dMeanNow = vecVals.isEmpty() ? 0.0 : dSumNow / vecVals.size();
    const bool bLimits = pS->limits.bValid;
    m_pLblCap->setText(tr("均值 %1 %2　中心 %3　σ %4　Cp %5　Cpk %6　Pp %7　Ppk %8")
                           .arg(QString::number(bLimits ? cap.dMeanOverall : dMeanNow, 'f', 3), trTool(pS->strUnit),
                                bLimits ? QString::number(cap.dMean, 'f', 3) : QStringLiteral("—"),
                                bLimits ? QString::number(pS->limits.dSigmaWithin, 'f', 3) : QStringLiteral("—"),
                                num(cap.bHasCp, cap.dCp), num(cap.bHasCpk, cap.dCpk),
                                num(cap.bHasPp, cap.dPp), num(cap.bHasPpk, cap.dPpk)));

    // 20260928 ZJH ⑤b P7b（R12）：基线按「点」数——逐个检测一件有 N 个样本，写「件」就错了
    QString strState = pS->bFrozen
        ? tr("n %1　基线 %2 点（已冻结）").arg(pS->vecPoints.size()).arg(m_pStore->baseline())
        : tr("基线中 %1/%2").arg(pS->vecPoints.size()).arg(m_pStore->baseline());
    // 20261029 ZJH 审核 A7-3（用户拍板）：点数够了但全同值（σ̂ = 0）——不冻结、接着攒，这期间写明不判异（免得人以为图上没红点就是稳）
    if (!pS->bFrozen && pS->bFlatBaseline) strState = tr("n %1　基线没有波动，暂不判异").arg(pS->vecPoints.size());   // 20261029 ZJH 换掉「基线中 N/M」（点数早够了，不是还在攒）
    if (cap.bOneSided) strState += tr("　规格单边");
    if (pS->nInvalid > 0) strState += tr("　无效点 %1").arg(pS->nInvalid);
    // 20260913 ZJH 设计 §9 的「工位/节点被删 → 下拉里标注已停更」：不另存状态，
    // 直接看最后一点的时间戳。5 秒没有新点就认为这条序列不再更新（产线最慢的节拍也远快于 5 秒）
    if (!pS->vecPoints.isEmpty()) {
        const qint64 nAgeUs = foundation::nowUs() - pS->vecPoints.last().nTsUs;
        if (nAgeUs > 5'000'000) strState += tr("　已停更 %1 s").arg(nAgeUs / 1'000'000);
    }
    m_pLblState->setText(strState);
    refreshCompare();   // 20260928 ZJH ⑤b P7b：各穴对比跟着同一拍刷
}

}
