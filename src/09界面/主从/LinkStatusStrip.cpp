#include "LinkStatusStrip.h"

#include "LinkStatusText.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

namespace quartz::ui {

LinkStatusStrip::LinkStatusStrip(QWidget* pParent) : QWidget(pParent) {
    setFixedHeight(30);   // 20260914 ZJH 与底栏（32）同一家族的横栏，略矮一点表示它是从属的一条
    auto* pLayout = new QHBoxLayout(this);
    pLayout->setContentsMargins(12, 0, 12, 0);   // 与 TopBar/StatusFooter 同一套边距，视觉上才像一家
    pLayout->setSpacing(8);

    auto* pTitle = new QLabel(QStringLiteral("主从"), this);
    pTitle->setObjectName(QStringLiteral("chip"));
    pLayout->addWidget(pTitle, 0, Qt::AlignVCenter);

    // 20260914 ZJH 链路 chip 单独放一个子布局：链路数量运行期才知道（每台从机一个），
    // 往子布局里追加不会打乱后面漏件/横幅/按钮的位置
    m_pLinksLayout = new QHBoxLayout();
    m_pLinksLayout->setContentsMargins(0, 0, 0, 0);
    m_pLinksLayout->setSpacing(8);
    pLayout->addLayout(m_pLinksLayout);

    m_pMissedChip = new QLabel(this);
    m_pMissedChip->setObjectName(QStringLiteral("chip"));
    m_pMissedChip->setVisible(false);   // 为 0 不占地方（LinkStatusText::missedPartsText 的约定）
    pLayout->addWidget(m_pMissedChip, 0, Qt::AlignVCenter);

    // 20260914 ZJH 全线判定 chip（架构线文档 §3 Q2）。与单工位判定块**分开两块**——操作员要同时看到
    // "这个工位 OK"与"全线 NG"，共用一块靠切换等于把两个不同的问题挤在一个位置上。
    // 第一件判定到达前不显示：没有件号来源（开发机上没有 PLC）时它永远不会出现，也就不占地方
    m_pVerdictChip = new QLabel(this);
    m_pVerdictChip->setObjectName(QStringLiteral("chip"));
    m_pVerdictChip->setTextFormat(Qt::PlainText);
    m_pVerdictChip->setVisible(false);
    pLayout->addWidget(m_pVerdictChip, 0, Qt::AlignVCenter);

    pLayout->addStretch(1);

    // 20260914 ZJH 件号错位横幅。**不挂 #chip**——它不是一个"稳定的仪表读数"，是一条要人来处理的告警，
    // 配色在 applyTheme 里手算（红底白字），要比其余 chip 醒目一档
    m_pBanner = new QLabel(this);
    m_pBanner->setTextFormat(Qt::PlainText);   // 文案里带工位名（来自方案 JSON），锁死不解析
    m_pBanner->setVisible(false);
    pLayout->addWidget(m_pBanner, 0, Qt::AlignVCenter);

    // 20260914 ZJH 「复位对齐」：只在有错位时可点。架构线故意不自动对齐（自动修会把故障悄悄抹平），
    // 不点它失准状态永远清不掉——所以它必须在，且必须在横幅旁边，让"看到问题"和"处理问题"在同一处
    m_pBtnRealign = new QPushButton(QStringLiteral("复位对齐"), this);
    m_pBtnRealign->setEnabled(false);
    m_pBtnRealign->setToolTip(QStringLiteral("让错位工位的件号从「当前件 + 1」重新开始。\n之前那一段的数据仍然可疑，请按件号回溯"));
    connect(m_pBtnRealign, &QPushButton::clicked, this, &LinkStatusStrip::realignClicked);
    pLayout->addWidget(m_pBtnRealign, 0, Qt::AlignVCenter);

    // 20260914 ZJH Connecting 闪：500 ms 翻一次。只有"正在重试"的 chip 参与（LinkStatusStyle::bBlink），
    // 其余稳定态不动——闪只是为了表达"它在动"，稳定态闪起来会让人以为界面坏了
    m_pBlinkTimer = new QTimer(this);
    m_pBlinkTimer->setInterval(500);
    connect(m_pBlinkTimer, &QTimer::timeout, this, [this] {
        m_bBlinkOn = !m_bBlinkOn;
        applyTheme();
    });

    // 20260914 ZJH chip 与横幅的颜色都是手算的（按档位从令牌取），切主题时必须主动重上色——
    // 这是 M0 在 PropertyPanel 上修过的那一类缺口，新写的自绘件不许再犯
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyTheme(); });

    setVisible(false);   // 缺省隐藏：主从没配的机器上不占地方，setActive(true) 才出现
}

void LinkStatusStrip::setActive(bool bActive) {
    setVisible(bActive);
    if (!bActive) m_pBlinkTimer->stop();
}

void LinkStatusStrip::setLinkState(const QString& strLink, link::SessionState state) {
    // 20260914 ZJH 第一条链路状态到达即显示整条横栏：这是"主从有没有配"最可靠的判据——
    // 有链路在报状态，就一定配了主从；单机上永远不会有链路报状态，横栏就永远不占地方
    if (!isVisible()) setVisible(true);
    QLabel* pChip = m_mapLinkChips.value(strLink, nullptr);
    if (!pChip) {
        // 20260914 ZJH 第一次见到这条链路：建 chip。链路名在方案里定，运行期才知道有几条
        pChip = new QLabel(this);
        pChip->setObjectName(QStringLiteral("chip"));
        pChip->setTextFormat(Qt::PlainText);   // 链路名来自方案 JSON（可能是主机名），锁死不解析
        m_pLinksLayout->addWidget(pChip, 0, Qt::AlignVCenter);
        m_mapLinkChips.insert(strLink, pChip);
    }
    m_mapLinkStates.insert(strLink, state);
    // 20260914 ZJH 有任何一条在重试就开闪；一条都没有就停——定时器空转是浪费，且 applyTheme 每 500 ms
    // 重设一遍样式表在链路多时不便宜
    bool bAnyBlink = false;
    for (auto it = m_mapLinkStates.cbegin(); it != m_mapLinkStates.cend(); ++it) {
        if (it.value() == link::SessionState::Connecting) { bAnyBlink = true; break; }
    }
    if (bAnyBlink && !m_pBlinkTimer->isActive()) m_pBlinkTimer->start();
    if (!bAnyBlink && m_pBlinkTimer->isActive()) { m_pBlinkTimer->stop(); m_bBlinkOn = true; }
    applyTheme();
}

void LinkStatusStrip::setPartAligned(const QString& strStation, bool bAligned, const QString& strWhy) {
    if (bAligned) {
        // 20260914 ZJH 恢复：从集合里摘掉。集合空了横幅才熄——两个工位同时错位、只复位了一个时，
        // 横幅要留着并改成剩下那一个的原因，不能一个恢复就整条熄灭
        m_setMisaligned.remove(strStation);
        m_mapWhy.remove(strStation);
    } else {
        m_setMisaligned.insert(strStation);
        m_mapWhy.insert(strStation, strWhy);
    }
    refreshBanner();
    applyTheme();
}

void LinkStatusStrip::setMissed(quint64 nMissed) {
    const QString strText = missedPartsText(nMissed);
    m_pMissedChip->setText(strText);
    m_pMissedChip->setVisible(!strText.isEmpty());   // 为 0 不占地方
}

void LinkStatusStrip::setLineVerdict(const link::PartVerdict& verdict) {
    if (!isVisible()) setVisible(true);   // 有全线判定就一定配了主从，同 setLinkState 的判据
    const LineVerdictText t = lineVerdictText(verdict);
    m_pVerdictChip->setText(t.strChip);
    m_pVerdictChip->setToolTip(t.strTip);
    m_pVerdictChip->setVisible(true);
    m_bVerdictOk = t.bOk;
    applyTheme();
}

void LinkStatusStrip::refreshBanner() {
    if (m_setMisaligned.isEmpty()) {
        m_pBanner->setVisible(false);
        m_pBtnRealign->setEnabled(false);
        return;
    }
    // 20260914 ZJH 多个工位错位时横幅只显示一条（横栏放不下多条），但**要说清一共几个**——
    // 操作员复位一次是全部一起复位的（realignParts 不分工位），他得知道这一下会动到几个工位
    const QString strFirst = *m_setMisaligned.cbegin();
    QString strText = partMisalignedText(strFirst, m_mapWhy.value(strFirst));
    if (m_setMisaligned.size() > 1) {
        strText = QStringLiteral("【%1 个工位件号错位】").arg(m_setMisaligned.size()) + strText;
    }
    m_pBanner->setText(strText);
    m_pBanner->setVisible(true);
    m_pBtnRealign->setEnabled(true);
}

void LinkStatusStrip::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();
    for (auto it = m_mapLinkChips.cbegin(); it != m_mapLinkChips.cend(); ++it) {
        const link::SessionState state = m_mapLinkStates.value(it.key(), link::SessionState::Offline);
        const LinkStatusStyle style = linkStatusStyle(state, t);
        it.value()->setText(linkChipText(it.key(), state));
        it.value()->setToolTip(style.strTip);
        // 20260914 ZJH 闪 = 文字在"档位色"与"暗文字色"之间来回。不闪的档位恒用档位色。
        // 用样式表而不是 QPalette：#chip 的底色/圆角由全局 QSS 给，这里只叠一层 color，不覆盖其它
        const QColor color = (style.bBlink && !m_bBlinkOn) ? t.colorTextDim : style.color;
        it.value()->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));
    }
    // 20260914 ZJH 全线判定 chip：OK 绿字 / NG 红字。只上字色不上底色——它和链路 chip 并排，
    // 一个带底色的会把整条横栏的视觉重心拽过去，而真正该抢眼的是旁边那条件号错位横幅
    if (m_pVerdictChip->isVisible()) {
        m_pVerdictChip->setStyleSheet(QStringLiteral("color: %1;").arg((m_bVerdictOk ? t.colorOkText : t.colorNgText).name()));
    }
    // 20260914 ZJH 横幅：红底 + 彩底上的文字色（colorOnAccent 存在的理由正是"压在饱和色块上仍可读"）
    m_pBanner->setStyleSheet(QStringLiteral("background: %1; color: %2; padding: 2px 8px; border-radius: %3px;")
                                 .arg(t.colorNg.name(), t.colorOnAccent.name(), QString::number(t.nRadiusPx)));
}

}
