// 20260920 ZJH 会让路的 chip 标签——缺陷机制与设计理由见 ElidedChip.h 的头注
#include "ElidedChip.h"

#include "Theme.h"   // 20261028 ZJH P3-c：图标按当前令牌取色

#include <QFontMetrics>
#include <QPainter>
#include <QResizeEvent>

namespace quartz::ui {

namespace {
// 20260920 ZJH 压到最窄时留下的那个字符。留它而不是压到 0：用户至少看得见"这里还有话没说完"，
// 配上 tooltip 就能读到全文；压到 0 的话 chip 直接消失，人会以为根本没有这条提示
const QLatin1String kEllipsis("…");
constexpr int kIconSide = 14;   // 20261028 ZJH P3-c：chip 里的图标边长（比正文行高略小）
constexpr int kIconGap = 4;     // 20261028 ZJH P3-c：图标与文字之间的空
}   // namespace

ElidedChip::ElidedChip(QWidget* pParent) : QLabel(pParent) {
    // 20260920 ZJH 文案来自配方 JSON、相机插件返回的原始串，不完全可控——一律按纯文本摆，
    // 免得里面的 '<' 被 QLabel 的 AutoText 启发式当成没写全的 HTML 标签而截断或错渲染。
    // 这条与 TopBar 里几个 chip 原本各自写的 setTextFormat 是同一条理由，集中到这里来
    setTextFormat(Qt::PlainText);
}

void ElidedChip::setChipText(const QString& strText) {
    m_strFull = strText;
    // 全文挂 tooltip：被省略之后这是唯一能读到全文的地方。
    // 空串时要把 tooltip 也清掉，否则上一条提示的全文会一直挂在一个已经空了的 chip 上
    setToolTip(strText);
    relayoutText();
    // 20260925 ZJH 全文变了 = 理想宽度（sizeHint）变了，必须让布局重问一次。
    // 不能指望 relayoutText 里的 QLabel::setText 代劳：显示出来的省略串没变时（「…」→「…」）它直接早退，
    // 不发 updateGeometry——布局就一直按旧全文的宽度摆
    updateGeometry();
}

void ElidedChip::setElideMode(Qt::TextElideMode mode) {
    if (m_elideMode == mode) return;   // 20260929 ZJH 没变不重排
    m_elideMode = mode;
    relayoutText();                    // 按新方向重新省略当前全文
}

QSize ElidedChip::minimumSizeHint() const {
    // 20260920 ZJH **这一行就是整个修复的要害**。QLabel 原本的 minimumSizeHint 宽度是整段文字的宽度，
    // 于是 QHBoxLayout 压不动它，只能把右边的控件挤出可视区（顶栏最右正是「退出」）。
    // 把宽度压到一个省略号，布局就有地方可压，按钮不再被挤出去。
    // 高度仍走基类：行高被动会让整条顶栏跟着变矮
    // 20261028 ZJH P3-c：有图标时图标那一截压不掉（压到「图标 + …」为止）
    return QSize(fontMetrics().horizontalAdvance(kEllipsis) + iconPad(), QLabel::minimumSizeHint().height());
}

void ElidedChip::setChipIcon(const QString& strIconName, IconTone tone) {
    if (m_strIconName == strIconName && m_iconTone == tone) return;   // 20261028 ZJH 没变：不重排
    m_strIconName = strIconName;
    m_iconTone = tone;
    // 20261028 ZJH 评审 P3-bcd 严重 1：图标位用 QLabel 的缩进（文字在内容区里往右挪），**不用内容边距**——QFrame 的框与样式表的底、边
    // 是按「内容区 + 边框」画的，改内容边距会把整颗胶囊右移、图标跨在胶囊左缘上；控件 polish 之后再改还会冲掉样式表的上右下内边距。
    // 缩进 -1 = 基类缺省（有边框时半个 x 宽）；sizeHint 自己算进缩进
    setIndent(m_strIconName.isEmpty() ? -1 : iconPad());
    relayoutText();
    updateGeometry();
    update();
}

int ElidedChip::iconPad() const {
    return m_strIconName.isEmpty() ? 0 : kIconSide + kIconGap;   // 20261028 ZJH 没图标不占
}

void ElidedChip::paintEvent(QPaintEvent* pEvent) {
    QLabel::paintEvent(pEvent);   // 20261028 ZJH 底、边、文字照基类
    if (m_strIconName.isEmpty()) return;                                          // 20261028 ZJH 没图标
    const QRect rcText = contentsRect();                                          // 20261028 ZJH 内容区（已去掉样式表边框 / 内边距；字从它左边再缩进 iconPad）
    const QImage img = iconImage(m_strIconName, iconToneColor(Theme::instance().tokens(), m_iconTone), kIconSide, devicePixelRatioF());
    if (img.isNull()) return;                                                     // 20261028 ZJH 名字不对：只显示文字
    QPainter p(this);
    p.drawImage(QRect(rcText.left() + 1, rcText.center().y() - kIconSide / 2 + 1, kIconSide, kIconSide), img);   // 20261028 ZJH 缩进那一截里、竖直居中
}

QSize ElidedChip::sizeHint() const {
    // 20260925 ZJH 基类按显示文字算出的宽度里含了边框/内边距（样式表的 padding、border）；
    // 把「显示文字」那一段换成「全文」那一段，其余原样保留——不自己去猜样式表加了多少
    const QSize base = QLabel::sizeHint();
    const QFontMetrics fm = fontMetrics();
    const int nExtra = fm.horizontalAdvance(m_strFull) - fm.horizontalAdvance(text());
    return QSize(base.width() + qMax(0, nExtra), base.height());   // 全文不会比显示的短；钳一下防万一
}

void ElidedChip::resizeEvent(QResizeEvent* pEvent) {
    QLabel::resizeEvent(pEvent);
    relayoutText();   // 变宽要能把省略掉的字补回来，所以每次都重算，不只在变窄时
}

void ElidedChip::relayoutText() {
    // 20260920 ZJH 宽度**必须钳非负**。本仓已有同款教训（TestNodeItemHitZone.cpp 那条注释）：
    // 算成负数时 QFontMetrics::elidedText 会退化成**空串**，控件上什么都不剩——
    // 表现是"这条提示偶尔整条消失"，比显示不全难查得多
    const int nAvail = qMax(0, width() - iconPad());   // 20261028 ZJH P3-c：图标那一截不给字用
    QLabel::setText(fontMetrics().elidedText(m_strFull, m_elideMode, nAvail));   // 20260929 ZJH 方向由 setElideMode 定，缺省截尾
}

}   // namespace quartz::ui
