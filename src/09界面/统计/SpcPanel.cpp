// 20260913 ZJH H2 P2：SPC 页签实现。见 SpcPanel.h 头注说明为什么是"拉"不是"推"。
#include "SpcPanel.h"
#include "SpcChart.h"
#include "SpcStore.h"
#include "Theme.h"
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>
#include <algorithm>   // 20260913 ZJH std::max（标红回看窗口的起点）
#include "Clock.h"     // 20260913 ZJH foundation::nowUs()，判「已停更」用

namespace quartz::ui {
namespace {
// 20260913 ZJH 下拉里显示「节点 · 检查项」：同名检查项在不同节点上会重复，只显示名字用户分不出
QString keyText(const SpcKey& key) { return QStringLiteral("%1 · %2").arg(key.strNode, key.strItem); }
}   // namespace

SpcPanel::SpcPanel(SpcStore* pStore, QWidget* pParent) : QWidget(pParent), m_pStore(pStore) {
    m_pCombo = new QComboBox;
    m_pBtnRebase = new QPushButton(QStringLiteral("重算基线"));
    m_pBtnRebase->setToolTip(QStringLiteral("用最近的点重新算控制限。换型、换批、改过判定上下限之后用"));
    m_pBtnPopout = new QPushButton(QStringLiteral("弹出"));
    QHBoxLayout* pTop = new QHBoxLayout;
    pTop->setContentsMargins(0, 0, 0, 0);
    pTop->addWidget(m_pCombo, 1);
    pTop->addWidget(m_pBtnRebase);
    pTop->addWidget(m_pBtnPopout);

    m_pChartI = new SpcChart;
    m_pChartMr = new SpcChart;
    m_pLblCap = new QLabel;
    m_pLblCap->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 现场要抄数
    m_pLblCap->setWordWrap(true);
    m_pLblState = new QLabel;

    QVBoxLayout* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(6, 6, 6, 6);
    pLay->setSpacing(4);
    pLay->addLayout(pTop);
    pLay->addWidget(m_pChartI, 3);
    pLay->addWidget(m_pChartMr, 2);
    pLay->addWidget(m_pLblCap);
    pLay->addWidget(m_pLblState);

    connect(m_pBtnPopout, &QPushButton::clicked, this, &SpcPanel::popoutRequested);
    connect(m_pBtnRebase, &QPushButton::clicked, this, [this] {
        if (!m_pStore || m_pCombo->currentIndex() < 0) return;
        m_pStore->recomputeBaseline(m_pStore->keys().value(m_pCombo->currentIndex()));
        refresh();
    });
    connect(m_pCombo, &QComboBox::currentIndexChanged, this, [this](int) { refresh(); });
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
    const QString strKeep = m_pCombo->currentText();
    m_pCombo->blockSignals(true);
    m_pCombo->clear();
    for (const SpcKey& k : vecKeys) m_pCombo->addItem(keyText(k));
    const int nIdx = m_pCombo->findText(strKeep);
    m_pCombo->setCurrentIndex(nIdx >= 0 ? nIdx : 0);
    m_pCombo->blockSignals(false);
    m_nKeyCount = static_cast<int>(vecKeys.size());
}

void SpcPanel::refresh() {
    // 20260913 ZJH 修复项 3-1：页签没显示时（主窗口切到「判定/统计/参数」别的页签，
    // 或弹出窗被最小化/整个被其它窗口遮住到 isVisible() 判假的程度）没有人看这张图，
    // 10 Hz 定时器照跑只是白白占 UI 线程；等页签/窗口重新可见，下一次 tick 自然把缺的一段补上
    if (!isVisible()) return;
    if (!m_pStore) return;
    rebuildItemList();
    const QVector<SpcKey> vecKeys = m_pStore->keys();
    const int nIdx = m_pCombo->currentIndex();
    if (nIdx < 0 || nIdx >= vecKeys.size()) {
        m_pLblState->setText(QStringLiteral("暂无检查项数据"));
        return;
    }
    const SpcKey key = vecKeys.at(nIdx);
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
    m_pLblCap->setText(QStringLiteral("均值 %1 %2　中心 %3　σ %4　Cp %5　Cpk %6　Pp %7　Ppk %8")
                           .arg(QString::number(cap.dMeanOverall, 'f', 3), pS->strUnit,
                                QString::number(cap.dMean, 'f', 3),
                                QString::number(pS->limits.dSigmaWithin, 'f', 3),
                                num(cap.bHasCp, cap.dCp), num(cap.bHasCpk, cap.dCpk),
                                num(cap.bHasPp, cap.dPp), num(cap.bHasPpk, cap.dPpk)));

    QString strState = pS->bFrozen
        ? QStringLiteral("n %1　基线 %2 件（已冻结）").arg(pS->vecPoints.size()).arg(m_pStore->baseline())
        : QStringLiteral("基线中 %1/%2").arg(pS->vecPoints.size()).arg(m_pStore->baseline());
    if (cap.bOneSided) strState += QStringLiteral("　规格单边");
    if (pS->nInvalid > 0) strState += QStringLiteral("　无效点 %1").arg(pS->nInvalid);
    // 20260913 ZJH 设计 §9 的「工位/节点被删 → 下拉里标注已停更」：不另存状态，
    // 直接看最后一点的时间戳。5 秒没有新点就认为这条序列不再更新（产线最慢的节拍也远快于 5 秒）
    if (!pS->vecPoints.isEmpty()) {
        const qint64 nAgeUs = foundation::nowUs() - pS->vecPoints.last().nTsUs;
        if (nAgeUs > 5'000'000) strState += QStringLiteral("　已停更 %1 s").arg(nAgeUs / 1'000'000);
    }
    m_pLblState->setText(strState);
}

}
