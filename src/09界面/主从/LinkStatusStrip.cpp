#include "LinkStatusStrip.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "LinkStatusText.h"
#include "Theme.h"
#include "ThemedWidgets.h"   // 20261028 ZJH P3-e：件号错位横幅用统一的行内横幅

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

namespace quartz::ui {

// 20261031 ZJH 构造：从左到右摆标题、链路 chip 排、漏件、全线判定、弹簧、横幅、复位按钮
LinkStatusStrip::LinkStatusStrip(QWidget* pParent) : QWidget(pParent) {
    setFixedHeight(30);   // 20260914 ZJH 与底栏（32）同一家族的横栏，略矮一点表示它是从属的一条
    auto* pLayout = new QHBoxLayout(this);     // 20261031 ZJH 整条横栏的水平布局
    pLayout->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 与 TopBar/StatusFooter 同一套边距，视觉上才像一家（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 0, 12, 0)）
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)

    auto* pTitle = new QLabel(tr("主从"), this);                       // 20261031 ZJH 左端固定的「主从」标签
    pTitle->setObjectName(QStringLiteral("chip"));                   // 20261031 ZJH 挂 chip 对象名，吃全局样式表的 chip 外观
    pLayout->addWidget(pTitle, 0, Qt::AlignVCenter);                 // 20261031 ZJH 排在最左、竖直居中

    // 20260914 ZJH 链路 chip 单独放一个子布局：链路数量运行期才知道（每台从机一个），
    // 往子布局里追加不会打乱后面漏件/横幅/按钮的位置
    m_pLinksLayout = new QHBoxLayout();
    m_pLinksLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 子布局本身不留边，边距由外层布局给
    m_pLinksLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)
    pLayout->addLayout(m_pLinksLayout);               // 20261031 ZJH 链路 chip 排挂进横栏

    m_pMissedChip = new QLabel(this);   // 20261031 ZJH 漏件 chip，字在 setMissed 里填
    m_pMissedChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 同样吃 chip 外观
    m_pMissedChip->setVisible(false);   // 为 0 不占地方（LinkStatusText::missedPartsText 的约定）
    pLayout->addWidget(m_pMissedChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 排在链路 chip 之后

    // 20260914 ZJH 全线判定 chip（架构线文档 §3 Q2）。与单工位判定块**分开两块**——操作员要同时看到
    // "这个工位 OK"与"全线 NG"，共用一块靠切换等于把两个不同的问题挤在一个位置上。
    // 第一件判定到达前不显示：没有件号来源（开发机上没有 PLC）时它永远不会出现，也就不占地方
    m_pVerdictChip = new QLabel(this);
    m_pVerdictChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 吃 chip 外观
    m_pVerdictChip->setTextFormat(Qt::PlainText);           // 20261031 ZJH 纯文字显示，不解析富文本
    m_pVerdictChip->setVisible(false);                      // 20261031 ZJH 第一件判定到达前不显示
    pLayout->addWidget(m_pVerdictChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 排在漏件 chip 之后

    pLayout->addStretch(1);  // 20261031 ZJH 弹簧把横幅与按钮推到右端

    // 20260914 ZJH 件号错位横幅。**不挂 #chip**——它不是一个"稳定的仪表读数"，是一条要人来处理的告警，
    // 配色在 applyTheme 里手算（红底白字），要比其余 chip 醒目一档
    // 20261028 ZJH P3-e（设计 §5）：手算的红底白字 QLabel 换成出错级的行内横幅（淡红底 + 左 3 px 红条 + 出错图标），与全软件的出错提示一个样；
    // 颜色归全局样式表按令牌给，切主题不用手动重上色。横幅的字本来就是纯文字（PlainText，工位名来自方案 JSON 不解析）；没字自己藏起
    m_pBanner = new InlineBanner(this);
    m_pBanner->layout()->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261028 ZJH 横栏只有 30 高：上下边距收到最小一档 4（左边仍让出色条）（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(10, 2, 8, 2)）
    pLayout->addWidget(m_pBanner, 0, Qt::AlignVCenter);  // 20261031 ZJH 横幅排在弹簧右边

    // 20260914 ZJH 「复位对齐」：只在有错位时可点。架构线故意不自动对齐（自动修会把故障悄悄抹平），
    // 不点它失准状态永远清不掉——所以它必须在，且必须在横幅旁边，让"看到问题"和"处理问题"在同一处
    m_pBtnRealign = new QPushButton(tr("复位对齐"), this);
    m_pBtnRealign->setEnabled(false);  // 20261031 ZJH 缺省没有错位，按钮先禁用
    m_pBtnRealign->setToolTip(tr("让错位工位的件号从「当前件 + 1」重新开始。\n之前那一段的数据仍然可疑，请按件号回溯"));  // 20261031 ZJH 悬停说明点了会怎样、之前的数据仍要回溯
    connect(m_pBtnRealign, &QPushButton::clicked, this, &LinkStatusStrip::realignClicked);  // 20261031 ZJH 点击只转发成本类的信号，由调用方去复位
    pLayout->addWidget(m_pBtnRealign, 0, Qt::AlignVCenter);  // 20261031 ZJH 按钮紧挨横幅摆

    // 20260914 ZJH Connecting 闪：500 ms 翻一次。只有"正在重试"的 chip 参与（LinkStatusStyle::bBlink），
    // 其余稳定态不动——闪只是为了表达"它在动"，稳定态闪起来会让人以为界面坏了
    m_pBlinkTimer = new QTimer(this);
    m_pBlinkTimer->setInterval(500);  // 20261031 ZJH 半秒翻一次明暗
    // 20261031 ZJH 每拍翻转明暗再重上一遍色
    connect(m_pBlinkTimer, &QTimer::timeout, this, [this] {
        m_bBlinkOn = !m_bBlinkOn;     // 20261031 ZJH 翻转明暗拍子
        applyTheme();                 // 20261031 ZJH 按新拍子重上色
    });

    // 20260914 ZJH chip 与横幅的颜色都是手算的（按档位从令牌取），切主题时必须主动重上色——
    // 这是 M0 在 PropertyPanel 上修过的那一类缺口，新写的自绘件不许再犯
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyTheme(); });

    setVisible(false);   // 缺省隐藏：主从没配的机器上不占地方，setActive(true) 才出现
}

// 20261031 ZJH 主从有没有配：没配整条隐藏并停掉闪烁
void LinkStatusStrip::setActive(bool bActive) {
    setVisible(bActive);  // 20261031 ZJH 配了才显示
    if (!bActive) m_pBlinkTimer->stop();  // 20261031 ZJH 隐藏时闪烁定时器没必要再跑
}

// 20261031 ZJH 某条链路的档位变了：记下档位、按需开停闪烁、重上色
void LinkStatusStrip::setLinkState(const QString& strLink, link::SessionState state) {
    // 20260914 ZJH 第一条链路状态到达即显示整条横栏：这是"主从有没有配"最可靠的判据——
    // 有链路在报状态，就一定配了主从；单机上永远不会有链路报状态，横栏就永远不占地方
    if (!isVisible()) setVisible(true);
    chipFor(strLink);   // 20261018 ZJH Q13f-T5：建 chip 挪进 chipFor（setSlaveLine 也要它）
    m_mapLinkStates.insert(strLink, state);  // 20261031 ZJH 记下这条链路的最新档位
    // 20260914 ZJH 有任何一条在重试就开闪；一条都没有就停——定时器空转是浪费，且 applyTheme 每 500 ms
    // 重设一遍样式表在链路多时不便宜
    bool bAnyBlink = false;
    for (auto it = m_mapLinkStates.cbegin(); it != m_mapLinkStates.cend(); ++it) {  // 20261031 ZJH 扫一遍所有链路，看有没有在重试的
        if (it.value() == link::SessionState::Connecting) { bAnyBlink = true; break; }  // 20261031 ZJH 碰到一条重试中的就够了
    }
    if (bAnyBlink && !m_pBlinkTimer->isActive()) m_pBlinkTimer->start();                // 20261031 ZJH 有重试中的且定时器没开：开闪
    if (!bAnyBlink && m_pBlinkTimer->isActive()) { m_pBlinkTimer->stop(); m_bBlinkOn = true; }  // 20261031 ZJH 没有重试中的了：停闪并回到亮态，免得停在暗字上
    applyTheme();  // 20261031 ZJH 按新档位重上色
}

// 20261018 ZJH Q13f-T5：这条链路的 chip（没有就建）
QLabel* LinkStatusStrip::chipFor(const QString& strLink) {
    QLabel* pChip = m_mapLinkChips.value(strLink, nullptr);   // 20261018 ZJH 已有的
    if (!pChip) {  // 20261019 ZJH 还没有：建一个
        // 20260914 ZJH 第一次见到这条链路：建 chip。链路名在方案里定，运行期才知道有几条
        pChip = new QLabel(this);
        pChip->setObjectName(QStringLiteral("chip"));  // 20261019 ZJH 样式表按名字认
        pChip->setTextFormat(Qt::PlainText);   // 链路名来自方案 JSON（可能是主机名），锁死不解析
        m_pLinksLayout->addWidget(pChip, 0, Qt::AlignVCenter);  // 20261019 ZJH 排进链路那一排、竖直居中
        m_mapLinkChips.insert(strLink, pChip);  // 20261019 ZJH 记下（按链路名找）
    }
    return pChip;   // 20261018 ZJH 交回
}

// 20261018 ZJH Q13f-T5：那头从机的产线状态（见头文件）
void LinkStatusStrip::setSlaveLine(const QString& strLink, bool bKnown, int nBits, const QString& strError) {
    if (!isVisible()) setVisible(true);   // 20261018 ZJH 同 setLinkState：有链路在报就一定配了主从
    chipFor(strLink);                     // 20261018 ZJH 先有 chip
    m_mapSlaveLines.insert(strLink, SlaveLineView{bKnown, static_cast<quint16>(nBits), strError});   // 20261018 ZJH 记下
    applyTheme();                         // 20261018 ZJH 刷字、色、tooltip
}

// 20261031 ZJH 某工位件号错位或复位恢复：更新错位集合与原因，再刷横幅和配色
void LinkStatusStrip::setPartAligned(const QString& strStation, bool bAligned, const QString& strWhy) {
    if (bAligned) {  // 20261031 ZJH 恢复对齐的分支
        // 20260914 ZJH 恢复：从集合里摘掉。集合空了横幅才熄——两个工位同时错位、只复位了一个时，
        // 横幅要留着并改成剩下那一个的原因，不能一个恢复就整条熄灭
        m_setMisaligned.remove(strStation);
        m_mapWhy.remove(strStation);  // 20261031 ZJH 原因也一起清掉
    } else {  // 20261031 ZJH 新出现错位的分支
        m_setMisaligned.insert(strStation);  // 20261031 ZJH 记进错位集合
        m_mapWhy.insert(strStation, strWhy);  // 20261031 ZJH 记下原因，横幅要显示
    }
    refreshBanner();  // 20261031 ZJH 按集合刷横幅与按钮
    applyTheme();     // 20261031 ZJH 状态变了重上一遍色
}

// 20261031 ZJH 漏件累计变了：刷漏件 chip 的字与显隐
void LinkStatusStrip::setMissed(quint64 nMissed) {
    const QString strText = missedPartsText(nMissed);  // 20261031 ZJH 为 0 时得到空串
    m_pMissedChip->setText(strText);                 // 20261031 ZJH 字写进漏件 chip
    m_pMissedChip->setVisible(!strText.isEmpty());   // 为 0 不占地方
}

// 20261031 ZJH 全线判定到了一件：刷 chip 字、明细 tooltip 与 OK/NG 配色
void LinkStatusStrip::setLineVerdict(const link::PartVerdict& verdict) {
    if (!isVisible()) setVisible(true);   // 有全线判定就一定配了主从，同 setLinkState 的判据
    const LineVerdictText t = lineVerdictText(verdict);  // 20261031 ZJH 按判定算出 chip 字、明细与 OK 与否
    m_pVerdictChip->setText(t.strChip);                  // 20261031 ZJH chip 上的短句
    m_pVerdictChip->setToolTip(t.strTip);                // 20261031 ZJH tooltip 里是这一件的明细
    m_pVerdictChip->setVisible(true);                    // 20261031 ZJH 有判定了才露面
    m_bVerdictOk = t.bOk;  // 20261031 ZJH 记下 OK 与否，applyTheme 按它选字色
    applyTheme();          // 20261031 ZJH 按新判定重上色
}

// 20261031 ZJH 按错位集合刷横幅：没错位就藏起并禁用按钮，有错位显示第一条并说明共几个
void LinkStatusStrip::refreshBanner() {
    if (m_setMisaligned.isEmpty()) {  // 20261031 ZJH 没有任何错位的工位
        m_pBanner->setMessage(InlineBanner::Level::Error, QString());   // 20261028 ZJH P3-e：空字 = 横幅藏起
        m_pBtnRealign->setEnabled(false);  // 20261031 ZJH 没错位时复位按钮不可点
        return;                       // 20261031 ZJH 横幅已藏，直接返回
    }
    // 20260914 ZJH 多个工位错位时横幅只显示一条（横栏放不下多条），但**要说清一共几个**——
    // 操作员复位一次是全部一起复位的（realignParts 不分工位），他得知道这一下会动到几个工位
    const QString strFirst = *m_setMisaligned.cbegin();
    QString strText = partMisalignedText(strFirst, m_mapWhy.value(strFirst));  // 20261031 ZJH 第一个错位工位的那句话
    if (m_setMisaligned.size() > 1) {  // 20261031 ZJH 不止一个工位错位时
        strText = tr("【%1 个工位件号错位】").arg(m_setMisaligned.size()) + strText;    // 20261031 ZJH 句首补上一共几个工位错位
    }
    m_pBanner->setMessage(InlineBanner::Level::Error, strText);   // 20261028 ZJH P3-e：出错级横幅（有字即显示）
    m_pBtnRealign->setEnabled(true);  // 20261031 ZJH 有错位才允许点复位
}

// 20261031 ZJH 按当前档位、从机产线状态与主题令牌，给所有 chip 重刷文字、tooltip 与字色
void LinkStatusStrip::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    for (auto it = m_mapLinkChips.cbegin(); it != m_mapLinkChips.cend(); ++it) {  // 20261031 ZJH 逐条链路 chip 处理
        const link::SessionState state = m_mapLinkStates.value(it.key(), link::SessionState::Offline);  // 20261031 ZJH 这条链路的档位，没报过按离线
        const LinkStatusStyle style = linkStatusStyle(state, t);    // 20261031 ZJH 这一档的字、色、说明与是否闪
        const SlaveLineView sl = m_mapSlaveLines.value(it.key());   // 20261018 ZJH Q13f-T5：那头从机的产线状态（没报过 = 不知道）
        const QString strLine = slaveLineText(state, sl.bKnown, sl.nBits);   // 20261018 ZJH 在线时接在后面的那一截（不在线 = 空）
        // 20261018 ZJH 字：链路状态（+ 从机产线状态）
        it.value()->setText(strLine.isEmpty() ? linkChipText(it.key(), state) : QStringLiteral("%1 · %2").arg(linkChipText(it.key(), state), strLine));
        // 20261018 ZJH tooltip：链路这一档在发生什么（+ 从机产线状态与出错原因）
        QString strTip = style.strTip;
        if (!strLine.isEmpty()) {  // 20261019 ZJH 在线才有从机产线那一截
            strTip += QLatin1Char('\n') + tr("从机产线：%1").arg(strLine);                       // 20261018 ZJH 从机产线状态
            if (!sl.strError.isEmpty()) strTip += QLatin1Char('\n') + tr("原因：%1").arg(sl.strError);   // 20261018 ZJH 出错原因
        }
        it.value()->setToolTip(strTip);  // 20261019 ZJH 上 tooltip
        // 20260914 ZJH 闪 = 文字在"档位色"与"暗文字色"之间来回。不闪的档位恒用档位色。
        // 用样式表而不是 QPalette：#chip 的底色/圆角由全局 QSS 给，这里只叠一层 color，不覆盖其它。
        // 20261018 ZJH Q13f-T5：从机出错 / 停机——字用 NG 色（要人去看那台从机）
        const QColor color = slaveLineAlarming(state, sl.bKnown, sl.nBits) ? t.colorNgText
                                                                          : ((style.bBlink && !m_bBlinkOn) ? t.colorTextDim : style.color);  // 20261019 ZJH 不报警：照链路档位的色（闪烁档按拍子明暗）
        it.value()->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));  // 20261031 ZJH 只叠一层字色，底色圆角仍归全局样式表
    }
    // 20260914 ZJH 全线判定 chip：OK 绿字 / NG 红字。只上字色不上底色——它和链路 chip 并排，
    // 一个带底色的会把整条横栏的视觉重心拽过去，而真正该抢眼的是旁边那条件号错位横幅
    if (m_pVerdictChip->isVisible()) {
        m_pVerdictChip->setStyleSheet(QStringLiteral("color: %1;").arg((m_bVerdictOk ? t.colorOkText : t.colorNgText).name()));  // 20261031 ZJH OK 用合格字色，NG 用不合格字色
    }
    // 20261028 ZJH P3-e：件号错位横幅换成行内横幅后颜色归全局样式表（按 level 属性），这里不再手上色（原红底 + colorOnAccent 字）
}

}
