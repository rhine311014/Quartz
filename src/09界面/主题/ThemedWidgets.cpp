#include "ThemedWidgets.h"
#include "IconNames.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QToolTip>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

// 20261028 ZJH 一张着色图标的位图（按控件的缩放比）
QPixmap tintedPixmap(const QString& strIcon, IconTone tone, int nSide, const QWidget* pWidget) {
    const QImage img = iconImage(strIcon, iconToneColor(Theme::instance().tokens(), tone), nSide, pWidget ? pWidget->devicePixelRatioF() : 1.0);
    return img.isNull() ? QPixmap() : QPixmap::fromImage(img);   // 20261028 ZJH fromImage 保留缩放比
}

}  // namespace

// ============================================================================
// InlineBanner
// ============================================================================

InlineBanner::InlineBanner(QWidget* pParent) : QFrame(pParent) {
    setObjectName(QStringLiteral("inlineBanner"));          // 20261028 ZJH 样式表 QFrame#inlineBanner[level="…"] 给底与左色条
    setAttribute(Qt::WA_StyledBackground, true);            // 20261028 ZJH 让样式表的底色真的画出来
    auto* pLayout = new QHBoxLayout(this);
    pLayout->setContentsMargins(10, 6, 8, 6);               // 20261028 ZJH 左边让出色条
    pLayout->setSpacing(8);
    m_pIcon = new QLabel(this);
    m_pIcon->setFixedSize(16, 16);
    m_pText = new QLabel(this);
    m_pText->setWordWrap(true);                             // 20261028 ZJH 长句换行，不撑宽父控件
    m_pText->setTextFormat(Qt::PlainText);                  // 20261028 ZJH 文字里可能有设备返回的原始串，不解析富文本
    m_pAction = new QPushButton(this);
    m_pAction->hide();                                      // 20261028 ZJH 缺省没有动作
    connect(m_pAction, &QPushButton::clicked, this, [this] { if (m_fnAction) m_fnAction(); });
    pLayout->addWidget(m_pIcon, 0, Qt::AlignTop);
    pLayout->addWidget(m_pText, 1);
    pLayout->addWidget(m_pAction, 0, Qt::AlignVCenter);
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshLook(); });   // 20261028 ZJH 切主题换图标色
    setMessage(Level::Info, QString());
}

QString InlineBanner::levelName(Level level) {
    switch (level) {
    case Level::Info: return QStringLiteral("info");
    case Level::Warn: return QStringLiteral("warn");
    case Level::Error: return QStringLiteral("error");
    }
    return QStringLiteral("info");   // 20261028 ZJH 堵 C4715
}

void InlineBanner::setMessage(Level level, const QString& strText) {
    m_level = level;
    m_pText->setText(strText);
    setProperty("level", levelName(level));   // 20261028 ZJH 属性选择器换底色与色条
    style()->unpolish(this);
    style()->polish(this);
    refreshLook();
    setVisible(!strText.isEmpty());           // 20261028 ZJH 没话说就藏起（不留一条空横幅）
}

void InlineBanner::setAction(const QString& strText, std::function<void()> fnAction) {
    m_fnAction = std::move(fnAction);
    m_pAction->setText(strText);
    m_pAction->setVisible(!strText.isEmpty());
}

QString InlineBanner::text() const { return m_pText->text(); }

void InlineBanner::refreshLook() {
    const char* szIcon = m_level == Level::Error ? icons::kError : (m_level == Level::Warn ? icons::kAlarm : icons::kInfo);
    const IconTone tone = m_level == Level::Error ? IconTone::Ng : (m_level == Level::Warn ? IconTone::Warn : IconTone::Accent);
    m_pIcon->setPixmap(tintedPixmap(QString::fromLatin1(szIcon), tone, 16, this));
}

// ============================================================================
// EmptyState
// ============================================================================

EmptyState::EmptyState(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("emptyState"));
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(16, 16, 16, 16);
    pLayout->setSpacing(6);
    pLayout->addStretch(1);                                     // 20261028 ZJH 上下弹簧：居中
    m_pIcon = new QLabel(this);
    m_pIcon->setAlignment(Qt::AlignCenter);
    m_pTitle = new QLabel(this);
    m_pTitle->setObjectName(QStringLiteral("emptyTitle"));     // 20261028 ZJH 样式表给正文色
    m_pTitle->setAlignment(Qt::AlignCenter);
    m_pTitle->setWordWrap(true);
    m_pTitle->setFont(Theme::fontFor(Theme::instance().tokens(), FontRole::Subtitle));   // 20261028 ZJH 11pt 粗
    m_pDesc = new QLabel(this);
    m_pDesc->setObjectName(QStringLiteral("emptyDesc"));       // 20261028 ZJH 样式表给次要色
    m_pDesc->setAlignment(Qt::AlignCenter);
    m_pDesc->setWordWrap(true);
    m_pDesc->setFont(Theme::fontFor(Theme::instance().tokens(), FontRole::Caption));     // 20261028 ZJH 9pt
    m_pAction = new QPushButton(this);
    m_pAction->setProperty("primary", true);                   // 20261028 ZJH 主按钮
    m_pAction->hide();
    connect(m_pAction, &QPushButton::clicked, this, [this] { if (m_fnAction) m_fnAction(); });
    pLayout->addWidget(m_pIcon);
    pLayout->addWidget(m_pTitle);
    pLayout->addWidget(m_pDesc);
    pLayout->addWidget(m_pAction, 0, Qt::AlignHCenter);
    pLayout->addStretch(1);
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshIcon(); });
}

void EmptyState::setContent(const QString& strIcon, const QString& strTitle, const QString& strDesc) {
    m_strIcon = strIcon;
    m_pTitle->setText(strTitle);
    m_pDesc->setText(strDesc);
    m_pDesc->setVisible(!strDesc.isEmpty());
    refreshIcon();
}

void EmptyState::setAction(const QString& strText, std::function<void()> fnAction) {
    m_fnAction = std::move(fnAction);
    m_pAction->setText(strText);
    m_pAction->setVisible(!strText.isEmpty());
}

QString EmptyState::title() const { return m_pTitle->text(); }
QString EmptyState::description() const { return m_pDesc->text(); }

void EmptyState::refreshIcon() {
    m_pIcon->setPixmap(m_strIcon.isEmpty() ? QPixmap() : tintedPixmap(m_strIcon, IconTone::Faint, 44, this));   // 20261028 ZJH 44 px、禁用字色（不抢眼）
}

// ============================================================================
// InfoTip
// ============================================================================

InfoTip::InfoTip(const QString& strTip, QWidget* pParent) : QLabel(pParent) {
    setObjectName(QStringLiteral("infoTip"));
    setFixedSize(16, 16);
    setCursor(Qt::WhatsThisCursor);                          // 20261028 ZJH 一看就知道「这里有说明」
    setTip(strTip);
    refreshIcon();
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshIcon(); });
}

void InfoTip::setTip(const QString& strTip) {
    setToolTip(strTip);                                      // 20261028 ZJH 悬停出说明
    setAccessibleDescription(strTip);                        // 20261028 ZJH 读屏也读得到
    setVisible(!strTip.isEmpty());                           // 20261028 ZJH 没说明就不摆
}

void InfoTip::mousePressEvent(QMouseEvent* pEvent) {
    QToolTip::showText(pEvent->globalPosition().toPoint(), toolTip(), this);   // 20261028 ZJH 点按马上出（触摸屏、悬停慢的人）
    QLabel::mousePressEvent(pEvent);
}

void InfoTip::refreshIcon() {
    setPixmap(tintedPixmap(QString::fromLatin1(icons::kInfo), IconTone::Dim, 14, this));
}

// ============================================================================
// RegionHeader
// ============================================================================

RegionHeader::RegionHeader(const QString& strIcon, const QString& strTitle, QWidget* pParent) : QFrame(pParent), m_strIcon(strIcon) {
    setObjectName(QStringLiteral("regionHeader"));           // 20261028 ZJH 样式表 QFrame#regionHeader：凸起底 + 下边线
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(Theme::instance().tokens().nRegionHeaderPx);   // 20261028 ZJH 28 px
    m_pLayout = new QHBoxLayout(this);
    m_pLayout->setContentsMargins(10, 0, 6, 0);
    m_pLayout->setSpacing(6);
    m_pIcon = new QLabel(this);
    m_pIcon->setFixedSize(16, 16);
    m_pTitle = new QLabel(strTitle, this);
    m_pTitle->setObjectName(QStringLiteral("regionTitle"));
    QFont f = Theme::fontFor(Theme::instance().tokens(), FontRole::Body);   // 20261028 ZJH 正文字号加粗（标题条矮，11pt 显挤）
    f.setBold(true);
    m_pTitle->setFont(f);
    m_pLayout->addWidget(m_pIcon);
    m_pLayout->addWidget(m_pTitle);
    m_pLayout->addStretch(1);
    m_pIcon->setVisible(!strIcon.isEmpty());
    refreshIcon();
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshIcon(); });
}

void RegionHeader::setTitle(const QString& strTitle) { m_pTitle->setText(strTitle); }
QString RegionHeader::title() const { return m_pTitle->text(); }

void RegionHeader::addTrailing(QWidget* pWidget) {
    if (!pWidget) return;
    pWidget->setParent(this);
    m_pLayout->addWidget(pWidget, 0, Qt::AlignVCenter);
}

void RegionHeader::refreshIcon() {
    if (!m_strIcon.isEmpty()) m_pIcon->setPixmap(tintedPixmap(m_strIcon, IconTone::Dim, 16, this));
}

}
