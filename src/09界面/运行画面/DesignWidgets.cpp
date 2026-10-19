// 20261019 ZJH Q14a：见 DesignWidgets.h 头注
#include "DesignWidgets.h"
#include "Theme.h"   // 20261019 ZJH 空颜色跟主题；主题切换时重画

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>   // 20261019 ZJH std::max

namespace quartz::ui {

namespace {

// 20261019 ZJH 属性里的颜色：合法的 #rrggbb 用它，空或认不出用缺省（属性已按 UiCatalog 收拾过，这里只兜底）
QColor colorOr(const QString& str, const QColor& def) {
    const QColor c(str);                          // 20261019 ZJH 空串构造出无效色
    return (!str.isEmpty() && c.isValid()) ? c : def;   // 20261019 ZJH 返回要用的颜色
}

}   // namespace

// ============================================================================ 标签

// 20261019 ZJH 标签：接主题
LabelWidget::LabelWidget(QWidget* pParent) : QWidget(pParent) {
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 文字色跟主题时，换主题要重画
}

// 20261019 ZJH 标签按属性重配
void LabelWidget::configure(const QVariantMap& mapProps) {
    m_strText = mapProps.value(QStringLiteral("text")).toString();         // 20261019 ZJH 文字
    m_nFontPt = std::max(1, mapProps.value(QStringLiteral("fontPt"), 12).toInt());   // 20261019 ZJH 字号（至少 1，防 0 号字体告警）
    m_bBold = mapProps.value(QStringLiteral("bold")).toBool();             // 20261019 ZJH 加粗
    m_strColor = mapProps.value(QStringLiteral("color")).toString();       // 20261019 ZJH 文字色
    m_strBg = mapProps.value(QStringLiteral("background")).toString();     // 20261019 ZJH 背景色
    const QString strAlign = mapProps.value(QStringLiteral("align")).toString();   // 20261019 ZJH 对齐
    if (strAlign == QLatin1String("center")) m_align = Qt::AlignHCenter | Qt::AlignVCenter;      // 20261019 ZJH 居中
    else if (strAlign == QLatin1String("right")) m_align = Qt::AlignRight | Qt::AlignVCenter;    // 20261019 ZJH 靠右
    else m_align = Qt::AlignLeft | Qt::AlignVCenter;                                             // 20261019 ZJH 靠左（缺省）
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString().trimmed();   // 20261019 ZJH Q14c：连的开放项
    m_nDecimals = qBound(0, mapProps.value(QStringLiteral("decimals"), 3).toInt(), 8);   // 20261019 ZJH Q14c：小数位数
    if (!m_strExpose.isEmpty()) m_strText = QStringLiteral("〈%1〉").arg(m_strExpose);   // 20261019 ZJH Q14c：连了——值来之前（与设计页预览）显示「〈名字〉」   // i18n: skip（符号，不是给人看的字）
    setToolTip(m_strText);   // 20261019 ZJH 省略了也看得到全文
    update();                // 20261019 ZJH 重画
}

// 20261019 ZJH Q14c：连了开放项时由运行画面交文字（值）与悬停（来源 / 为什么没有值）
void LabelWidget::setExposeText(const QString& strText, const QString& strTip) {
    if (strText == m_strText && strTip == toolTip()) return;   // 20261019 ZJH 没变：不重画（每件都会交）
    m_strText = strText;   // 20261019 ZJH 换字
    setToolTip(strTip);    // 20261019 ZJH 换悬停
    update();              // 20261019 ZJH 重画
}

// 20261019 ZJH 标签：背景 + 按宽省略的文字
void LabelWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);   // 20261019 ZJH 在本部件上画
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    if (!m_strBg.isEmpty()) painter.fillRect(rect(), colorOr(m_strBg, t.colorPanel));   // 20261019 ZJH 有背景色才填（空 = 透明）
    QFont font(t.strFontFamily, m_nFontPt);   // 20261019 ZJH 主题字体 + 自己的字号
    font.setBold(m_bBold);   // 20261019 ZJH 加粗
    painter.setFont(font);   // 20261019 ZJH 用这个字体画
    painter.setPen(colorOr(m_strColor, t.colorText));   // 20261019 ZJH 文字色（空 = 主题文字色）
    const QRect rcText = rect().adjusted(4, 0, -4, 0);   // 20261019 ZJH 左右留 4 px，不贴边
    // 20261019 ZJH 按宽省略（控件可能被缩得很窄；不省略的字会画出控件、压到邻居上）
    const QString strShown = QFontMetrics(font).elidedText(m_strText, Qt::ElideRight, std::max(0, rcText.width()));
    painter.drawText(rcText, static_cast<int>(m_align), strShown);   // 20261019 ZJH 按对齐画（竖直一律居中）
}

// ============================================================================ 矩形

// 20261019 ZJH 矩形：接主题
RectWidget::RectWidget(QWidget* pParent) : QWidget(pParent) {
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 颜色跟主题时，换主题要重画
}

// 20261019 ZJH 矩形按属性重配
void RectWidget::configure(const QVariantMap& mapProps) {
    m_strFill = mapProps.value(QStringLiteral("fill")).toString();                                  // 20261019 ZJH 填充色
    m_strBorder = mapProps.value(QStringLiteral("border")).toString();                              // 20261019 ZJH 边框色
    m_nBorderPx = std::max(0, mapProps.value(QStringLiteral("borderPx"), 1).toInt());               // 20261019 ZJH 边框宽（不许负）
    m_nRadiusPx = std::max(0, mapProps.value(QStringLiteral("radiusPx"), 6).toInt());               // 20261019 ZJH 圆角（不许负）
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 矩形：圆角填充 + 边框
void RectWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);   // 20261019 ZJH 在本部件上画
    painter.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 圆角要抗锯齿
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    const double dHalf = m_nBorderPx / 2.0;                // 20261019 ZJH 边框画在线中心：往里缩半个线宽，整条边框都在控件里
    const QRectF rc = QRectF(rect()).adjusted(dHalf, dHalf, -dHalf, -dHalf);   // 20261019 ZJH 往里缩半个线宽
    QPainterPath path;   // 20261019 ZJH 圆角矩形的路径
    path.addRoundedRect(rc, m_nRadiusPx, m_nRadiusPx);   // 20261019 ZJH 按圆角加矩形
    painter.fillPath(path, colorOr(m_strFill, t.colorPanel));   // 20261019 ZJH 填充（空 = 主题面板色）
    if (m_nBorderPx > 0) {   // 20261019 ZJH 有边框才画
        painter.setPen(QPen(colorOr(m_strBorder, t.colorBorder), m_nBorderPx));   // 20261019 ZJH 边框色（空 = 主题边框色）与线宽
        painter.drawPath(path);   // 20261019 ZJH 描边
    }
}

}
