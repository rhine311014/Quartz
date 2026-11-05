// 20260920 ZJH 会让路的 chip 标签——缺陷机制与设计理由见 ElidedChip.h 的头注
#include "ElidedChip.h"

#include "Theme.h"   // 20261028 ZJH P3-c：图标按当前令牌取色

#include <QFontMetrics>
#include <QPainter>
#include <QResizeEvent>
#include <QTextLayout>   // 20261101 ZJH P1-4：两行模式按词界 / 中文按字找折行点
#include <QTextOption>   // 20261101 ZJH P1-4：折行方式

namespace quartz::ui {

namespace {
// 20260920 ZJH 压到最窄时留下的那个字符。留它而不是压到 0：用户至少看得见"这里还有话没说完"，
// 配上 tooltip 就能读到全文；压到 0 的话 chip 直接消失，人会以为根本没有这条提示
const QLatin1String kEllipsis("…");
constexpr int kIconSide = 14;   // 20261028 ZJH P3-c：chip 里的图标边长（比正文行高略小）
constexpr int kIconGap = 4;     // 20261028 ZJH P3-c：图标与文字之间的空
constexpr int kTrailSide = 12;  // 20261028 ZJH P3-z：右边图标（下拉箭头）边长——比左边的状态图标小一档，读作附属记号
}   // namespace

// 20261031 ZJH 建 chip：文字一律按纯文本摆
ElidedChip::ElidedChip(QWidget* pParent) : QLabel(pParent) {
    // 20260920 ZJH 文案来自配方 JSON、相机插件返回的原始串，不完全可控——一律按纯文本摆，
    // 免得里面的 '<' 被 QLabel 的 AutoText 启发式当成没写全的 HTML 标签而截断或错渲染。
    // 这条与 TopBar 里几个 chip 原本各自写的 setTextFormat 是同一条理由，集中到这里来
    setTextFormat(Qt::PlainText);
}

// 20261031 ZJH 设全文：记下全文、挂悬停、按当前宽度省略，再让布局重问理想宽度
void ElidedChip::setChipText(const QString& strText) {
    m_strFull = strText;  // 20261031 ZJH 记住全文，省略之后还能找回
    // 全文挂 tooltip：被省略之后这是唯一能读到全文的地方。
    // 空串时要把 tooltip 也清掉，否则上一条提示的全文会一直挂在一个已经空了的 chip 上
    setToolTip(strText);
    relayoutText();  // 20261031 ZJH 按当前宽度重新省略
    // 20260925 ZJH 全文变了 = 理想宽度（sizeHint）变了，必须让布局重问一次。
    // 不能指望 relayoutText 里的 QLabel::setText 代劳：显示出来的省略串没变时（「…」→「…」）它直接早退，
    // 不发 updateGeometry——布局就一直按旧全文的宽度摆
    updateGeometry();
}

// 20261031 ZJH 换省略方向，没变就不动
void ElidedChip::setElideMode(Qt::TextElideMode mode) {
    if (m_elideMode == mode) return;   // 20260929 ZJH 没变不重排
    m_elideMode = mode;                // 20261031 ZJH 记下新方向
    relayoutText();                    // 按新方向重新省略当前全文
}

// 20261101 ZJH P1-4：最多摆几行（钳到 1–2：再多的行数顶栏放不下，也没有调用方要）；没变不重排
void ElidedChip::setMaxLines(int nLines) {
    const int nClamped = qBound(1, nLines, 2);   // 20261101 ZJH 只认一行或两行
    if (m_nMaxLines == nClamped) return;         // 20261101 ZJH 没变：不重排
    m_nMaxLines = nClamped;                      // 20261101 ZJH 记下
    relayoutText();                              // 20261101 ZJH 按新行数重摆当前全文
    updateGeometry();                            // 20261101 ZJH 行数变了高度提示跟着变：让布局重问
}

// 20261101 ZJH P1-4：全文折成至多两行——第一行按词界（中文按字）放到 nAvail 宽，剩下的放第二行，第二行放不下才截尾省略
QString ElidedChip::twoLineText(int nAvail) const {
    QTextLayout layout(m_strFull, font());       // 20261101 ZJH 用控件的字体排版
    QTextOption opt;                             // 20261101 ZJH 折行方式
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);   // 20261101 ZJH 能按词界就按词界，长串（路径）不得已按字
    layout.setTextOption(opt);                   // 20261101 ZJH 交给排版
    layout.beginLayout();                        // 20261101 ZJH 开始排
    QTextLine line = layout.createLine();        // 20261101 ZJH 第一行
    int nFirstLen = 0;                           // 20261101 ZJH 第一行放下了几个字符
    if (line.isValid()) {                        // 20261101 ZJH 有字可排
        line.setLineWidth(nAvail);               // 20261101 ZJH 一行就这么宽
        nFirstLen = line.textLength();           // 20261101 ZJH 第一行放下的长度（含行尾空白）
    }
    layout.endLayout();                          // 20261101 ZJH 收尾
    // 20261101 ZJH 一个字都放不下（宽度太窄）或第一行就放完了：退回单行省略
    if (nFirstLen <= 0 || nFirstLen >= m_strFull.size()) return fontMetrics().elidedText(m_strFull, m_elideMode, nAvail);
    const QString strFirst = m_strFull.left(nFirstLen);   // 20261101 ZJH 第一行原样
    const QString strRest = m_strFull.mid(nFirstLen);     // 20261101 ZJH 剩下的
    // 20261101 ZJH 第二行：放得下就整段，放不下截尾加省略号（全文在悬停提示里）
    return strFirst + QLatin1Char('\n') + fontMetrics().elidedText(strRest, Qt::ElideRight, nAvail);
}

// 20261031 ZJH 最小宽度压到一个省略号，让布局能把 chip 压窄
QSize ElidedChip::minimumSizeHint() const {
    // 20260920 ZJH **这一行就是整个修复的要害**。QLabel 原本的 minimumSizeHint 宽度是整段文字的宽度，
    // 于是 QHBoxLayout 压不动它，只能把右边的控件挤出可视区（顶栏最右正是「退出」）。
    // 把宽度压到一个省略号，布局就有地方可压，按钮不再被挤出去。
    // 高度仍走基类：行高被动会让整条顶栏跟着变矮
    // 20261028 ZJH P3-c：有图标时图标那一截压不掉（压到「图标 + …」为止）
    // 20261028 ZJH P3-z：右边图标那一截同样压不掉（压到「图标 + … + 右边图标」为止）
    // 20261028 ZJH P3-z1 评审重要 1：再加上样式表边框 / 内边距（原来没算，最窄时右边图标与「…」、左图标互压）；左边那截按真实缩进算
    return QSize(chromeWidthPx() + textIndentPx() + fontMetrics().horizontalAdvance(kEllipsis) + trailPad(), QLabel::minimumSizeHint().height());
}

// 20261028 ZJH P3-z1 评审重要 1：字的左缩进——同 QLabel 的算法：缩进 ≥ 0 照用（有左图标时就是 iconPad）；−1 且有边框时是半个 x 宽减 margin，否则 0
int ElidedChip::textIndentPx() const {
    if (indent() >= 0) return indent();   // 20261028 ZJH 显式缩进（左图标位）
    return frameWidth() > 0 ? qMax(0, fontMetrics().horizontalAdvance(QLatin1Char('x')) / 2 - margin()) : 0;   // 20261028 ZJH 缺省缩进
}

// 20261028 ZJH P3-z1 评审重要 1：字用不到的左右合计——控件宽减内容区宽（样式表的边框、内边距都在这里）再加两边 margin
int ElidedChip::chromeWidthPx() const {
    return rect().width() - contentsRect().width() + 2 * margin();   // 20261028 ZJH 与控件此刻多宽无关（边框、内边距是定值）
}

// 20261028 ZJH 文字右边挂图标（规则见头文件）；没变不重排
void ElidedChip::setChipTrailingIcon(const QString& strIconName, IconTone tone) {
    if (m_strTrailIconName == strIconName && m_trailTone == tone) return;   // 20261028 ZJH 没变：不重排
    m_strTrailIconName = strIconName;   // 20261028 ZJH 记下右边图标名
    m_trailTone = tone;                 // 20261028 ZJH 记下语气
    relayoutText();                     // 20261028 ZJH 字可用的宽度变了：重新省略
    updateGeometry();                   // 20261028 ZJH 理想 / 最小宽度变了：让布局重问
    update();                           // 20261028 ZJH 重画
}

// 20261028 ZJH 右边图标占的宽度（含与文字之间的空）
int ElidedChip::trailPad() const {
    return m_strTrailIconName.isEmpty() ? 0 : kIconGap + kTrailSide;   // 20261028 ZJH 没图标不占；有就是「空 + 图标」
}

// 20261028 ZJH 文字左边挂图标（规则见头文件）；没变不重排
void ElidedChip::setChipIcon(const QString& strIconName, IconTone tone) {
    if (m_strIconName == strIconName && m_iconTone == tone) return;   // 20261028 ZJH 没变：不重排
    m_strIconName = strIconName;   // 20261028 ZJH 记下左边图标名
    m_iconTone = tone;             // 20261028 ZJH 记下语气
    // 20261028 ZJH 评审 P3-bcd 严重 1：图标位用 QLabel 的缩进（文字在内容区里往右挪），**不用内容边距**——QFrame 的框与样式表的底、边
    // 是按「内容区 + 边框」画的，改内容边距会把整颗胶囊右移、图标跨在胶囊左缘上；控件 polish 之后再改还会冲掉样式表的上右下内边距。
    // 缩进 -1 = 基类缺省（有边框时半个 x 宽）；sizeHint 自己算进缩进
    setIndent(m_strIconName.isEmpty() ? -1 : iconPad());
    relayoutText();                // 20261028 ZJH 字可用的宽度变了：重新省略
    updateGeometry();              // 20261028 ZJH 理想 / 最小宽度变了：让布局重问
    update();                      // 20261028 ZJH 重画
}

// 20261028 ZJH 左边图标占的缩进（图标 + 空；没图标 0）
int ElidedChip::iconPad() const {
    return m_strIconName.isEmpty() ? 0 : kIconSide + kIconGap;   // 20261028 ZJH 没图标不占
}

// 20261028 ZJH 文字照基类画，再在缩进里画左图标、紧跟文字画右图标
void ElidedChip::paintEvent(QPaintEvent* pEvent) {
    QLabel::paintEvent(pEvent);   // 20261028 ZJH 底、边、文字照基类
    const QRect rcText = contentsRect();                                          // 20261028 ZJH 内容区（已去掉样式表边框 / 内边距；字从它左边再缩进 iconPad）
    if (!m_strIconName.isEmpty()) {                                               // 20261028 ZJH P3-z：左边图标（原来没有就直接返回，现在还要看右边那个）
        // 20261028 ZJH 按当前令牌取色、按屏幕缩放比渲染左图标
        const QImage img = iconImage(m_strIconName, iconToneColor(Theme::instance().tokens(), m_iconTone), kIconSide, devicePixelRatioF());
        if (!img.isNull()) {                                                      // 20261028 ZJH 名字不对：只显示文字
            QPainter p(this);     // 20261028 ZJH 画在本控件上
            p.drawImage(QRect(rcText.left() + 1, rcText.center().y() - kIconSide / 2 + 1, kIconSide, kIconSide), img);   // 20261028 ZJH 缩进那一截里、竖直居中
        }
    }
    if (m_strTrailIconName.isEmpty()) return;                                     // 20261028 ZJH P3-z：没有右边图标
    // 20261028 ZJH 按当前令牌取色、按屏幕缩放比渲染右图标
    const QImage imgTrail = iconImage(m_strTrailIconName, iconToneColor(Theme::instance().tokens(), m_trailTone), kTrailSide, devicePixelRatioF());
    if (imgTrail.isNull()) return;                                                // 20261028 ZJH 名字不对：不画
    // 20261028 ZJH 字从哪开始：同 QLabel 的算法——内容区左缘 + margin + 缩进（P3-z1 评审：缩进算法收进 textIndentPx，与量宽同一个口径）
    const int nTextLeft = rcText.left() + margin() + textIndentPx();             // 20261028 ZJH 文字左缘
    const int nRightMost = rcText.right() + 1 - kTrailSide;                       // 20261028 ZJH 最靠右能放到哪（贴内容区右缘）
    // 20261028 ZJH 左对齐：紧跟显示出来的（可能已省略的）文字后面；别的对齐方式：贴右缘
    const int nX = (alignment() & Qt::AlignLeft) ? qMin(nTextLeft + fontMetrics().horizontalAdvance(text()) + kIconGap, nRightMost) : nRightMost;
    QPainter p(this);   // 20261028 ZJH 画在本控件上
    p.drawImage(QRect(nX, rcText.center().y() - kTrailSide / 2 + 1, kTrailSide, kTrailSide), imgTrail);   // 20261028 ZJH 竖直居中
}

// 20261031 ZJH 理想宽度按全文算，高度照基类
QSize ElidedChip::sizeHint() const {
    // 20260925 ZJH 基类按显示文字算出的宽度里含了边框/内边距（样式表的 padding、border）；
    // 把「显示文字」那一段换成「全文」那一段，其余原样保留——不自己去猜样式表加了多少
    const QSize base = QLabel::sizeHint();
    const QFontMetrics fm = fontMetrics();  // 20261031 ZJH 当前字体的度量
    // 20261101 ZJH P1-4：两行模式下显示的是两行，基类的宽度是较宽那一行——按最宽那一行扣（单行时就是整段显示文字）
    int nShownWidth = 0;   // 20261101 ZJH 显示文字最宽那一行的宽度
    for (const QString& strLine : text().split(QLatin1Char('\n'))) nShownWidth = qMax(nShownWidth, fm.horizontalAdvance(strLine));   // 20261101 ZJH 逐行量
    const int nExtra = fm.horizontalAdvance(m_strFull) - nShownWidth;  // 20261031 ZJH 全文比显示文字多出的那一截宽度
    // 全文不会比显示的短；钳一下防万一（20261028 ZJH P3-z：再加上右边图标那一截——基类不知道它）
    return QSize(base.width() + qMax(0, nExtra) + trailPad(), base.height());
}

// 20261031 ZJH 尺寸变了：先走基类，再按新宽度重新省略
void ElidedChip::resizeEvent(QResizeEvent* pEvent) {
    QLabel::resizeEvent(pEvent);  // 20261031 ZJH 基类的尺寸处理
    relayoutText();   // 变宽要能把省略掉的字补回来，所以每次都重算，不只在变窄时
}

// 20261031 ZJH 按内容区可用宽度把全文省略后交给基类显示
void ElidedChip::relayoutText() {
    // 20260920 ZJH 宽度**必须钳非负**。本仓已有同款教训（TestNodeItemHitZone.cpp 那条注释）：
    // 算成负数时 QFontMetrics::elidedText 会退化成**空串**，控件上什么都不剩——
    // 表现是"这条提示偶尔整条消失"，比显示不全难查得多
    // 20261028 ZJH P3-c：图标那一截不给字用（20261028 ZJH P3-z：右边图标那一截也不给）。
    // 20261028 ZJH P3-z1 评审重要 1：原来按 width() 量，没扣样式表的边框 / 内边距（胶囊左右各约 9 px）——字省略得晚了一截，
    // 被基类在内容区右缘裁掉，加了右边图标后更压在字尾上；改按内容区量、左边按真实缩进扣
    const int nAvail = qMax(0, width() - chromeWidthPx() - textIndentPx() - trailPad());
    // 20261101 ZJH P1-4：两行模式且一行放不下：折成两行（全文都在，两行还放不下才省略）；否则照旧单行省略
    if (m_nMaxLines >= 2 && nAvail > 0 && fontMetrics().horizontalAdvance(m_strFull) > nAvail) {
        QLabel::setText(twoLineText(nAvail));   // 20261101 ZJH 折成两行
        return;                                 // 20261101 ZJH 摆好了
    }
    QLabel::setText(fontMetrics().elidedText(m_strFull, m_elideMode, nAvail));   // 20260929 ZJH 方向由 setElideMode 定，缺省截尾
}

}   // namespace quartz::ui
