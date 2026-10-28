#include "ThemedWidgets.h"
#include "IconNames.h"
#include "Theme.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌

#include <QFontMetrics>   // 20261028 ZJH P3-g：paintEmptyState 量字高
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>       // 20261028 ZJH P3-g：paintEmptyState
#include <QPushButton>
#include <QRegularExpression>   // 20261028 ZJH P3-h 评审 1：量提示宽时去掉标签
#include <QStyle>
#include <QTextDocument>        // 20261028 ZJH P3-h 评审 1：Qt::mightBeRichText
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>   // 20261028 ZJH P3-g：std::clamp / std::max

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
    pLayout->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace2, uiTokens().nSpace2, uiTokens().nSpace2);   // 20261028 ZJH 左边让出色条（P3-i：取刻度令牌，原 10 / 6 / 8 / 6）
    pLayout->setSpacing(uiTokens().nSpace2);                // 20261028 ZJH P3-i：图标、字、按钮之间 8 px（刻度令牌）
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
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace4));   // 20261028 ZJH P3-i：四周 16 px（刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace2);                            // 20261028 ZJH P3-i：图标、标题、说明、按钮之间 8 px（原 6，取刻度令牌）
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

// 20261028 ZJH P3-g 自绘控件里的空状态（见头文件）：图标 + 标题 + 说明三行作为一组在 rc 里竖直居中
void paintEmptyState(QPainter& painter, const QRect& rc, const QString& strIcon, const QString& strTitle, const QString& strDesc, qreal dDpr) {   // 20261028 ZJH P3-g：参数见头文件
    const ThemeTokens& t = Theme::instance().tokens();                  // 20261028 ZJH 颜色、字号、间隔都取当前令牌（切主题后下一次重画就是新色）
    const QFont fTitle = Theme::fontFor(t, FontRole::Subtitle);         // 20261028 ZJH 标题：小标题字号（11 pt 粗）
    const QFont fDesc = Theme::fontFor(t, FontRole::Caption);           // 20261028 ZJH 说明：辅助字号（9 pt）
    const int nGap = t.nSpace2;                                         // 20261028 ZJH 行与行之间 8 px（同 EmptyState 部件）
    const int nTitleH = QFontMetrics(fTitle).height();                  // 20261028 ZJH 标题行高
    const int nDescH = strDesc.isEmpty() ? 0 : QFontMetrics(fDesc).height() * 2;   // 20261028 ZJH 说明最多折两行；没有说明 = 不占高
    // 20261028 ZJH 图标边长：rc 越矮越小，夹在 24–44 px（同部件的 44 px 上限）；矮到连 24 px 都放不下就不画图标
    const int nTextH = nTitleH + (nDescH > 0 ? nGap + nDescH : 0);       // 20261028 ZJH 字占的总高
    int nIcon = std::clamp(rc.height() - nTextH - nGap - 2 * t.nSpace2, 0, 44);   // 20261028 ZJH 扣掉字、间隔与上下留白后剩的高
    if (strIcon.isEmpty() || nIcon < 24) nIcon = 0;                     // 20261028 ZJH 没给图标或放不下：只写字
    const int nTotal = (nIcon > 0 ? nIcon + nGap : 0) + nTextH;         // 20261028 ZJH 整组的高
    int nY = rc.top() + std::max(0, (rc.height() - nTotal) / 2);        // 20261028 ZJH 整组竖直居中（矮了贴顶）
    painter.save();                                                     // 20261028 ZJH 不改调用方的画笔、字体
    if (nIcon > 0) {   // 20261028 ZJH 放得下图标才画
        const QImage img = iconImage(strIcon, iconToneColor(t, IconTone::Faint), nIcon, dDpr);   // 20261028 ZJH 禁用字色的线性图标（同部件，不抢眼）
        if (!img.isNull()) painter.drawImage(QRect(rc.center().x() - nIcon / 2, nY, nIcon, nIcon), img);   // 20261028 ZJH 水平居中
        nY += nIcon + nGap;                                             // 20261028 ZJH 往下让出图标与间隔
    }
    painter.setFont(fTitle);   // 20261028 ZJH 标题字体
    painter.setPen(t.colorText);                                        // 20261028 ZJH 标题正文色
    painter.drawText(QRect(rc.left(), nY, rc.width(), nTitleH), Qt::AlignCenter, strTitle);   // 20261028 ZJH 标题一行居中
    if (nDescH > 0) {                                                   // 20261028 ZJH 有说明才写
        nY += nTitleH + nGap;                                           // 20261028 ZJH 往下让出标题与间隔
        painter.setFont(fDesc);   // 20261028 ZJH 说明字体
        painter.setPen(t.colorTextDim);                                 // 20261028 ZJH 说明次要字色
        const int nPad = t.nSpace4;                                     // 20261028 ZJH 左右各留 16 px 再折行
        painter.drawText(QRect(rc.left() + nPad, nY, std::max(0, rc.width() - 2 * nPad), nDescH), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, strDesc);   // 20261028 ZJH 说明居中、最多折两行
    }
    painter.restore();                                                  // 20261028 ZJH 还原调用方的画笔、字体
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

// 20261028 ZJH P3-h 评审 1：悬停框里的说明文字（见头文件）
QString wrappedTipText(const QString& strTip, int nMaxWidthPx) {
    const bool bRich = Qt::mightBeRichText(strTip);   // 20261028 ZJH 本来就是富文本（如带 <b>）：不转义
    static const QRegularExpression s_reTag(QStringLiteral("<[^>]*>"));   // 20261028 ZJH 标签（量宽时去掉）
    const QString strPlain = bRich ? QString(strTip).remove(s_reTag) : strTip;   // 20261028 ZJH 量宽用的纯字
    if (QFontMetrics(QToolTip::font()).horizontalAdvance(strPlain) <= nMaxWidthPx) return strTip;   // 20261028 ZJH 一行放得下：原样（短句不撑成 320 宽）
    // 20261028 ZJH 纯文本里的 < & 要转义（「<数据根>」这类字不能被当成标签），换行转成 <br>
    const QString strBody = bRich ? strTip : strTip.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    // 20261028 ZJH 固定宽的单格表格：提示框按富文本折行、宽度就是这么宽（拼接而不用 arg：说明里可能带 %）
    return QStringLiteral("<table width=\"") + QString::number(nMaxWidthPx) + QStringLiteral("\"><tr><td>") + strBody + QStringLiteral("</td></tr></table>");
}

void InfoTip::setTip(const QString& strTip) {
    m_strTip = strTip;                                       // 20261028 ZJH P3-h 评审 1：记下原文（tip() 交回它）
    setToolTip(wrappedTipText(strTip));                      // 20261028 ZJH 悬停出说明（长句限宽折行）
    setAccessibleDescription(strTip);                        // 20261028 ZJH 读屏也读得到（原文，不带表格标签）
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
    m_pLayout->setContentsMargins(uiTokens().nSpace3, 0, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：左 12、右 8，上下不留（固定 28 高；原 10 / 6，取刻度令牌）
    m_pLayout->setSpacing(uiTokens().nSpace2);                                     // 20261028 ZJH P3-i：图标、标题、挂件之间 8 px（原 6，同原型 gap 8）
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
