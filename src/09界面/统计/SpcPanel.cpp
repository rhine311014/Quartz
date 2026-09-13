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

    // 20260913 ZJH 标红的点：对每个点回看它结尾的 15 点窗口是否命中规则。
    // 与 store 里判"要不要发信号"是两件事——那边只在跳变时发一次，这里**每个越界点都标**（设计 D-10）
    QSet<quint64> setBad;
    if (pS->bFrozen) {
        for (int i = 0; i < pS->vecPoints.size(); ++i) {
            const int nFrom = std::max(0, i - 14);
            QVector<double> vecWin;
            for (int k = nFrom; k <= i; ++k) vecWin.push_back(pS->vecPoints[k].dValue);
            if (!evaluateRules(vecWin, pS->limits, m_pStore->ruleMask()).isEmpty()) {
                setBad.insert(pS->vecPoints[i].nPartNo);
            }
        }
    }
    m_pChartI->setSpec(pS->dLsl, pS->dUsl);
    m_pChartI->setViolationPoints(setBad);
    m_pChartI->setData(pS->vecPoints, pS->limits, false);
    m_pChartMr->setViolationPoints({});
    m_pChartMr->setData(pS->vecPoints, pS->limits, true);

    const SpcCapability cap = computeCapability(vecVals, pS->limits, pS->dLsl, pS->dUsl);
    auto num = [](bool bHas, double d) { return bHas ? QString::number(d, 'f', 2) : QStringLiteral("—"); };
    m_pLblCap->setText(QStringLiteral("均值 %1 %2　σ %3　Cp %4　Cpk %5　Pp %6　Ppk %7")
                           .arg(QString::number(cap.dMean, 'f', 3), pS->strUnit,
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
