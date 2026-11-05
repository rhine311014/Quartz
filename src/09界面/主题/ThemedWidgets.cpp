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
    // 20261028 ZJH 按令牌取这一档语气的颜色、按控件的缩放比渲染（没给控件按 1 倍）
    const QImage img = iconImage(strIcon, iconToneColor(Theme::instance().tokens(), tone), nSide, pWidget ? pWidget->devicePixelRatioF() : 1.0);
    return img.isNull() ? QPixmap() : QPixmap::fromImage(img);   // 20261028 ZJH fromImage 保留缩放比
}

}  // 20261028 ZJH namespace

// ============================================================================
// 20261028 ZJH InlineBanner
// ============================================================================

// 20261028 ZJH 行内横幅构造：左图标 + 一行字 + 右动作按钮横排；初始是空字的提示档（= 藏起）
InlineBanner::InlineBanner(QWidget* pParent) : QFrame(pParent) {
    setObjectName(QStringLiteral("inlineBanner"));          // 20261028 ZJH 样式表 QFrame#inlineBanner[level="…"] 给底与左色条
    setAttribute(Qt::WA_StyledBackground, true);            // 20261028 ZJH 让样式表的底色真的画出来
    auto* pLayout = new QHBoxLayout(this);                  // 20261028 ZJH 横排：图标、字、按钮
    pLayout->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace2, uiTokens().nSpace2, uiTokens().nSpace2);   // 20261028 ZJH 左边让出色条（P3-i：取刻度令牌，原 10 / 6 / 8 / 6）
    pLayout->setSpacing(uiTokens().nSpace2);                // 20261028 ZJH P3-i：图标、字、按钮之间 8 px（刻度令牌）
    m_pIcon = new QLabel(this);                             // 20261028 ZJH 左侧图标
    m_pIcon->setFixedSize(16, 16);                          // 20261028 ZJH 图标固定 16 px 见方
    m_pText = new QLabel(this);                             // 20261028 ZJH 横幅的那一行字
    m_pText->setWordWrap(true);                             // 20261028 ZJH 长句换行，不撑宽父控件
    m_pText->setTextFormat(Qt::PlainText);                  // 20261028 ZJH 文字里可能有设备返回的原始串，不解析富文本
    m_pAction = new QPushButton(this);                      // 20261028 ZJH 右侧动作按钮
    m_pAction->hide();                                      // 20261028 ZJH 缺省没有动作
    // 20261028 ZJH 点动作按钮：有回调才调（回调由 setAction 设）
    connect(m_pAction, &QPushButton::clicked, this, [this] { if (m_fnAction) m_fnAction(); });
    pLayout->addWidget(m_pIcon, 0, Qt::AlignTop);           // 20261028 ZJH 图标贴顶（字折成多行时对齐第一行）
    pLayout->addWidget(m_pText, 1);                         // 20261028 ZJH 字吃掉余宽
    pLayout->addWidget(m_pAction, 0, Qt::AlignVCenter);                              // 20261028 ZJH 按钮竖直居中
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshLook(); });   // 20261028 ZJH 切主题换图标色
    setMessage(Level::Info, QString());                     // 20261028 ZJH 初始：提示档、空字（= 藏起）
}

// 20261028 ZJH 级别 → 样式表属性值（纯函数，用例也调）
QString InlineBanner::levelName(Level level) {
    switch (level) {                 // 20261028 ZJH 按级别分派
    case Level::Info: return QStringLiteral("info");        // 20261028 ZJH 提示档
    case Level::Warn: return QStringLiteral("warn");        // 20261028 ZJH 警示档
    case Level::Error: return QStringLiteral("error");      // 20261028 ZJH 出错档
    }
    return QStringLiteral("info");   // 20261028 ZJH 堵 C4715
}

// 20261028 ZJH 设级别与文字：换属性后重套样式表、换图标；空字藏起整条
void InlineBanner::setMessage(Level level, const QString& strText) {
    m_level = level;                          // 20261028 ZJH 记下级别（level() 交回、refreshLook 按它挑图标）
    m_pText->setText(strText);                // 20261028 ZJH 换字
    setProperty("level", levelName(level));   // 20261028 ZJH 属性选择器换底色与色条
    style()->unpolish(this);                  // 20261028 ZJH 先卸掉旧样式（属性变了样式表不会自己重算）
    style()->polish(this);                    // 20261028 ZJH 按新属性重新套样式表（换底色与色条）
    refreshLook();                            // 20261028 ZJH 按新级别换图标与图标色
    setVisible(!strText.isEmpty());           // 20261028 ZJH 没话说就藏起（不留一条空横幅）
}

// 20261028 ZJH 设右侧动作按钮：文字 + 回调；空字藏起按钮
void InlineBanner::setAction(const QString& strText, std::function<void()> fnAction) {
    m_fnAction = std::move(fnAction);         // 20261028 ZJH 记下回调（点按钮时调）
    m_pAction->setText(strText);              // 20261028 ZJH 按钮字
    m_pAction->setVisible(!strText.isEmpty());   // 20261028 ZJH 有字才露按钮
}

QString InlineBanner::text() const { return m_pText->text(); }   // 20261028 ZJH 交回当前那一行字（用例读）

// 20261028 ZJH 按级别与当前主题摆图标：出错 = 叉圈（NG 色）、警示 = 三角（警示色）、提示 = ⓘ（强调色）
void InlineBanner::refreshLook() {
    // 20261028 ZJH 图标名：出错 = 叉圈、警示 = 三角、提示 = ⓘ
    const char* szIcon = m_level == Level::Error ? icons::kError : (m_level == Level::Warn ? icons::kAlarm : icons::kInfo);
    // 20261028 ZJH 着色语气：出错 = NG 色、警示 = 警示色、提示 = 强调色
    const IconTone tone = m_level == Level::Error ? IconTone::Ng : (m_level == Level::Warn ? IconTone::Warn : IconTone::Accent);
    m_pIcon->setPixmap(tintedPixmap(QString::fromLatin1(szIcon), tone, 16, this));   // 20261028 ZJH 16 px 着色位图摆进图标标签
}

// ============================================================================
// 20261028 ZJH EmptyState
// ============================================================================

// 20261028 ZJH 空状态构造：图标 / 标题 / 说明 / 主按钮竖排，上下弹簧把整组顶在中间
EmptyState::EmptyState(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("emptyState"));                       // 20261028 ZJH 对象名（样式表、用例按它找）
    auto* pLayout = new QVBoxLayout(this);                             // 20261028 ZJH 竖排
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace4));   // 20261028 ZJH P3-i：四周 16 px（刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace2);                            // 20261028 ZJH P3-i：图标、标题、说明、按钮之间 8 px（原 6，取刻度令牌）
    pLayout->addStretch(1);                                     // 20261028 ZJH 上下弹簧：居中
    m_pIcon = new QLabel(this);   // 20261028 ZJH 线性图标
    m_pIcon->setAlignment(Qt::AlignCenter);                    // 20261028 ZJH 图标水平居中
    m_pTitle = new QLabel(this);  // 20261028 ZJH 一句标题
    m_pTitle->setObjectName(QStringLiteral("emptyTitle"));     // 20261028 ZJH 样式表给正文色
    m_pTitle->setAlignment(Qt::AlignCenter);                   // 20261028 ZJH 标题居中
    m_pTitle->setWordWrap(true);  // 20261028 ZJH 标题长了折行
    m_pTitle->setFont(Theme::fontFor(Theme::instance().tokens(), FontRole::Subtitle));   // 20261028 ZJH 11pt 粗
    m_pDesc = new QLabel(this);   // 20261028 ZJH 一行说明
    m_pDesc->setObjectName(QStringLiteral("emptyDesc"));       // 20261028 ZJH 样式表给次要色
    m_pDesc->setAlignment(Qt::AlignCenter);                    // 20261028 ZJH 说明居中
    m_pDesc->setWordWrap(true);   // 20261028 ZJH 说明长了折行
    m_pDesc->setFont(Theme::fontFor(Theme::instance().tokens(), FontRole::Caption));     // 20261028 ZJH 9pt
    m_pAction = new QPushButton(this);                         // 20261028 ZJH 主按钮
    m_pAction->setProperty("primary", true);                   // 20261028 ZJH 主按钮
    m_pAction->hide();            // 20261028 ZJH 缺省没有主按钮
    // 20261028 ZJH 点主按钮：有回调才调（回调由 setAction 设）
    connect(m_pAction, &QPushButton::clicked, this, [this] { if (m_fnAction) m_fnAction(); });
    pLayout->addWidget(m_pIcon);  // 20261028 ZJH 依次摆：图标
    pLayout->addWidget(m_pTitle);                              // 20261028 ZJH 标题
    pLayout->addWidget(m_pDesc);  // 20261028 ZJH 说明
    pLayout->addWidget(m_pAction, 0, Qt::AlignHCenter);        // 20261028 ZJH 主按钮水平居中（不拉满宽）
    pLayout->addStretch(1);       // 20261028 ZJH 下弹簧（与上弹簧一起把整组居中）
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshIcon(); });   // 20261028 ZJH 切主题重画图标色
}

// 20261028 ZJH 换内容：图标名、标题、说明（说明空就藏起那一行）
void EmptyState::setContent(const QString& strIcon, const QString& strTitle, const QString& strDesc) {
    m_strIcon = strIcon;          // 20261028 ZJH 记下图标名（切主题时按它重画）
    m_pTitle->setText(strTitle);  // 20261028 ZJH 标题字
    m_pDesc->setText(strDesc);    // 20261028 ZJH 说明字
    m_pDesc->setVisible(!strDesc.isEmpty());   // 20261028 ZJH 有说明才露
    refreshIcon();                             // 20261028 ZJH 按新图标名重画
}

// 20261028 ZJH 设主按钮：文字 + 回调；空字藏起按钮
void EmptyState::setAction(const QString& strText, std::function<void()> fnAction) {
    m_fnAction = std::move(fnAction);          // 20261028 ZJH 记下回调（点按钮时调）
    m_pAction->setText(strText);               // 20261028 ZJH 按钮字
    m_pAction->setVisible(!strText.isEmpty());   // 20261028 ZJH 有字才露按钮
}

QString EmptyState::title() const { return m_pTitle->text(); }   // 20261028 ZJH 交回当前标题（用例读）
QString EmptyState::description() const { return m_pDesc->text(); }   // 20261028 ZJH 交回当前说明（用例读）

// 20261028 ZJH 按当前主题与缩放比重画图标（没给图标名就清空）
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
// 20261028 ZJH InfoTip
// ============================================================================

// 20261028 ZJH ⓘ 构造：16 px 见方的标签，悬停 / 点按出说明；切主题重画图标
InfoTip::InfoTip(const QString& strTip, QWidget* pParent) : QLabel(pParent) {
    setObjectName(QStringLiteral("infoTip"));                // 20261028 ZJH 对象名（样式表、用例按它找）
    setFixedSize(16, 16);   // 20261028 ZJH 固定 16 px 见方（图标 14 px）
    setCursor(Qt::WhatsThisCursor);                          // 20261028 ZJH 一看就知道「这里有说明」
    setTip(strTip);         // 20261028 ZJH 设说明（空 = 藏起）
    refreshIcon();          // 20261028 ZJH 画 ⓘ 图标
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshIcon(); });   // 20261028 ZJH 切主题重画图标色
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

// 20261028 ZJH 设说明：记下原文、悬停框用限宽折行版、读屏读原文；没说明就藏起
void InfoTip::setTip(const QString& strTip) {
    m_strTip = strTip;                                       // 20261028 ZJH P3-h 评审 1：记下原文（tip() 交回它）
    setToolTip(wrappedTipText(strTip));                      // 20261028 ZJH 悬停出说明（长句限宽折行）
    setAccessibleDescription(strTip);                        // 20261028 ZJH 读屏也读得到（原文，不带表格标签）
    setVisible(!strTip.isEmpty());                           // 20261028 ZJH 没说明就不摆
}

// 20261028 ZJH 点按 ⓘ：在点按处马上出说明（不等悬停）
void InfoTip::mousePressEvent(QMouseEvent* pEvent) {
    QToolTip::showText(pEvent->globalPosition().toPoint(), toolTip(), this);   // 20261028 ZJH 点按马上出（触摸屏、悬停慢的人）
    QLabel::mousePressEvent(pEvent);                         // 20261028 ZJH 交回基类照常处理
}

// 20261028 ZJH 按当前主题与缩放比重画 ⓘ 图标
void InfoTip::refreshIcon() {
    setPixmap(tintedPixmap(QString::fromLatin1(icons::kInfo), IconTone::Dim, 14, this));   // 20261028 ZJH 14 px、次要字色（不抢眼）
}

// ============================================================================
// 20261028 ZJH RegionHeader
// ============================================================================

// 20261028 ZJH 区块标题条构造：固定 28 px 高，左图标 + 粗字标题 + 弹簧；右侧挂件由 addTrailing 往后接
RegionHeader::RegionHeader(const QString& strIcon, const QString& strTitle, QWidget* pParent) : QFrame(pParent), m_strIcon(strIcon) {
    setObjectName(QStringLiteral("regionHeader"));           // 20261028 ZJH 样式表 QFrame#regionHeader：凸起底 + 下边线
    setAttribute(Qt::WA_StyledBackground, true);                  // 20261028 ZJH 让样式表的凸起底与下边线真的画出来
    setFixedHeight(Theme::instance().tokens().nRegionHeaderPx);   // 20261028 ZJH 28 px
    m_pLayout = new QHBoxLayout(this);                            // 20261028 ZJH 横排（存成员：addTrailing 往后接）
    m_pLayout->setContentsMargins(uiTokens().nSpace3, 0, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：左 12、右 8，上下不留（固定 28 高；原 10 / 6，取刻度令牌）
    m_pLayout->setSpacing(uiTokens().nSpace2);                                     // 20261028 ZJH P3-i：图标、标题、挂件之间 8 px（原 6，同原型 gap 8）
    m_pIcon = new QLabel(this);                              // 20261028 ZJH 左侧图标
    m_pIcon->setFixedSize(16, 16);                           // 20261028 ZJH 图标固定 16 px 见方
    m_pTitle = new QLabel(strTitle, this);                   // 20261028 ZJH 标题字
    m_pTitle->setObjectName(QStringLiteral("regionTitle"));                 // 20261028 ZJH 对象名（样式表给字色）
    QFont f = Theme::fontFor(Theme::instance().tokens(), FontRole::Body);   // 20261028 ZJH 正文字号加粗（标题条矮，11pt 显挤）
    f.setBold(true);   // 20261028 ZJH 加粗
    m_pTitle->setFont(f);   // 20261028 ZJH 套上标题字体
    m_pLayout->addWidget(m_pIcon);                           // 20261028 ZJH 依次摆：图标
    m_pLayout->addWidget(m_pTitle);                          // 20261028 ZJH 标题
    m_pLayout->addStretch(1);   // 20261028 ZJH 弹簧（挂件排在它之后、靠右）
    m_pIcon->setVisible(!strIcon.isEmpty());                 // 20261028 ZJH 没给图标名就不占图标位
    refreshIcon();              // 20261028 ZJH 画图标
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshIcon(); });   // 20261028 ZJH 切主题重画图标色
}

void RegionHeader::setTitle(const QString& strTitle) { m_pTitle->setText(strTitle); }   // 20261028 ZJH 换标题字
QString RegionHeader::title() const { return m_pTitle->text(); }                        // 20261028 ZJH 交回当前标题字（用例读）

// 20261028 ZJH 右侧挂件（按钮 / ⓘ）：换父到标题条，依次排在弹簧之后
void RegionHeader::addTrailing(QWidget* pWidget) {
    if (!pWidget) return;   // 20261028 ZJH 防御：空指针不挂
    pWidget->setParent(this);   // 20261028 ZJH 换父到标题条（随标题条一起销毁）
    m_pLayout->addWidget(pWidget, 0, Qt::AlignVCenter);   // 20261028 ZJH 竖直居中接到末尾
}

// 20261104 ZJH P2b：标题字后面紧跟着插（工具页标题条上「← 接在「X」后面」那一句）：换父到标题条，排在标题与弹簧之间
void RegionHeader::insertAfterTitle(QWidget* pWidget, int nStretch) {
    if (!pWidget) return;   // 20261104 ZJH 防御：空指针不插
    pWidget->setParent(this);   // 20261104 ZJH 换父到标题条（随标题条一起销毁）
    m_pLayout->insertWidget(m_pLayout->indexOf(m_pTitle) + 1, pWidget, nStretch, Qt::AlignVCenter);   // 20261104 ZJH 紧跟在标题字后面、竖直居中
}

// 20261028 ZJH 按当前主题与缩放比重画图标
void RegionHeader::refreshIcon() {
    if (!m_strIcon.isEmpty()) m_pIcon->setPixmap(tintedPixmap(m_strIcon, IconTone::Dim, 16, this));   // 20261028 ZJH 有图标名才画：16 px、次要字色
}

}
