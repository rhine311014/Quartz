// 20261026 ZJH P2-t2：模板页效果条（画法见 TemplateEffectBar.h）
#include "TemplateEffectBar.h"

#include "Theme.h"   // 颜色走主题令牌（深 / 浅两套）

#include <QFontMetrics>
#include <QPainter>
#include <QPaintEvent>
#include <algorithm>

namespace quartz::ui {

// 20261031 ZJH 构造：设对象名、横向撑满，先藏起来
TemplateEffectBar::TemplateEffectBar(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("tplEffectBar"));               // 20261031 ZJH 起对象名，便于按名字查找这个控件
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);   // 20261026 ZJH 横向撑满、高度按两行字
    hide();   // 20261026 ZJH 评审 M6：有东西可说才露（setEffect 里定）
}

// 20261031 ZJH 换一份效果数据，并按有没有东西可说决定显隐
void TemplateEffectBar::setEffect(const TemplateEffect& e) {
    // 20261026 ZJH 内容一样不重画（评估回来、页面刷新都会调）
    if (e.bShown == m_effect.bShown && e.bRan == m_effect.bRan && e.bFound == m_effect.bFound && e.dScore == m_effect.dScore
        && e.dMinScore == m_effect.dMinScore && e.bHasAngle == m_effect.bHasAngle && e.dAngleDeg == m_effect.dAngleDeg
        && e.dBandLowDeg == m_effect.dBandLowDeg && e.dBandHighDeg == m_effect.dBandHighDeg && e.bHasBand == m_effect.bHasBand && e.strVerdict == m_effect.strVerdict
        && e.strInfo == m_effect.strInfo && e.bWorse == m_effect.bWorse && e.bAngleOutside == m_effect.bAngleOutside   // 20261102 ZJH 第 1 刀 A5：越界针变了也要重画
        && e.bMultiMatch == m_effect.bMultiMatch)   // 20261106 ZJH 现场简化 P1b：多处匹配换色也要重画
        return;
    m_effect = e;  // 20261031 ZJH 记下新的效果数据
    setToolTip(e.strVerdict + QLatin1Char('\n') + e.strInfo);   // 20261026 ZJH 窄了画不全时悬停看全文
    setVisible(e.bShown || !e.strInfo.isEmpty());                 // 20261026 ZJH 评审 M6：没东西可说（计数器 / 交付包条目）不占两行
    update();      // 20261031 ZJH 请求重画
}

// 20261031 ZJH 建议尺寸：宽 480，高 = 两行字加边距
QSize TemplateEffectBar::sizeHint() const {
    const int nLine = fontMetrics().height();   // 20261026 ZJH 一行字高
    return QSize(480, nLine * 2 + 12);          // 20261031 ZJH 两行字加 12 px 的上下与行间边距
}

// 20261031 ZJH 最小尺寸：只要 120 宽，高同建议尺寸
QSize TemplateEffectBar::minimumSizeHint() const {
    const int nLine = fontMetrics().height();  // 20261031 ZJH 一行字高
    return QSize(120, nLine * 2 + 12);   // 20261026 ZJH 不撑宽中栏（字会被裁，悬停看全文）
}

// 20261031 ZJH 画效果条：左边两行字，右边分数条与角度刻度
void TemplateEffectBar::paintEvent(QPaintEvent*) {
    QPainter p(this);  // 20261031 ZJH 在本控件上画
    p.setRenderHint(QPainter::Antialiasing, true);    // 20261031 ZJH 开抗锯齿，圆角与斜线不起毛
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色与尺寸令牌
    const QFontMetrics fm = fontMetrics();            // 20261031 ZJH 当前字体的度量，算行高与截字用
    const int nLine = fm.height();                    // 20261026 ZJH 行高
    const int nW = width();                           // 20261026 ZJH 宽
    const int nBarW = std::clamp(nW / 3, 80, 220);    // 20261026 ZJH 右侧两条（分数条 / 角度刻度）的宽
    const int nTextW = std::max(40, nW - nBarW - 16);  // 20261026 ZJH 左侧文字区宽
    const QRect rcRow1(4, 4, nW - 8, nLine);                      // 20261026 ZJH 第一行
    const QRect rcRow2(4, 8 + nLine, nW - 8, nLine);              // 20261026 ZJH 第二行
    if (!m_effect.bShown) {   // 20261026 ZJH 还没评估过：只写信息
        p.setPen(t.colorTextDim);  // 20261031 ZJH 字用次要文字色
        // 20261031 ZJH 信息写在第一行，放不下尾部用省略号
        p.drawText(rcRow1, Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_effect.strInfo, Qt::ElideRight, nW - 8));
        return;                    // 20261031 ZJH 没评估过就只有这一行，不画条
    }
    // ---- 第一行：结论 ----
    // 20261106 ZJH 现场简化 P1b：找到了但图上还有别处也能匹配——警告色（不是绿：照这样上线会抓错）
    const QColor colVerdict = !m_effect.bRan ? t.colorWarnText
                                             : ((m_effect.bFound && !m_effect.bWorse) ? (m_effect.bMultiMatch ? t.colorWarnText : t.colorOkText) : t.colorNgText);
    p.setPen(colVerdict);  // 20261031 ZJH 按上面选好的结论色写
    // 20261031 ZJH 结论写在第一行左侧，放不下截尾
    p.drawText(QRect(rcRow1.left(), rcRow1.top(), nTextW, nLine), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_effect.strVerdict, Qt::ElideRight, nTextW));
    // ---- 第二行：信息 ----
    p.setPen(t.colorTextDim);
    // 20261031 ZJH 信息写在第二行左侧，放不下截尾
    p.drawText(QRect(rcRow2.left(), rcRow2.top(), nTextW, nLine), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(m_effect.strInfo, Qt::ElideRight, nTextW));
    if (!m_effect.bRan) return;   // 20261026 ZJH 没跑成：没有分数与角度
    const int nBarX = nW - nBarW - 4;   // 20261026 ZJH 右侧两条的左边
    // ---- 分数条：底槽 + 填充（找到绿 / 没找到红）+ 黄线（最低分数）----
    const QRectF rcScore(nBarX, rcRow1.top() + nLine * 0.25, nBarW, nLine * 0.5);
    p.setPen(Qt::NoPen);                // 20261031 ZJH 底槽不描边
    p.setBrush(t.colorPanel.darker(115));                   // 20261031 ZJH 底槽色 = 面板色压暗一些
    p.drawRoundedRect(rcScore, t.nRadiusSm, t.nRadiusSm);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 2）
    p.setBrush(m_effect.bFound ? t.colorOk : t.colorNg);    // 20261031 ZJH 填充：找到用 OK 色、没找到用 NG 色
    p.drawRoundedRect(QRectF(rcScore.left(), rcScore.top(), rcScore.width() * m_effect.dScore, rcScore.height()), t.nRadiusSm, t.nRadiusSm);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 2）
    const double dMinX = rcScore.left() + rcScore.width() * std::clamp(m_effect.dMinScore, 0.0, 1.0);   // 20261026 ZJH 黄线位置
    p.setPen(QPen(t.colorWarnFill, 2));                     // 20261031 ZJH 最低分数那道线用警告填充色，2 px 粗
    p.drawLine(QPointF(dMinX, rcScore.top() - 2), QPointF(dMinX, rcScore.bottom() + 2));                // 20261031 ZJH 竖线上下各探出 2 px，压在条上也看得见
    // ---- 角度刻度：底线 + 蓝带（查找范围）+ 0° 刻 + 针（这一件）----
    const QRectF rcAng(nBarX, rcRow2.top() + nLine * 0.25, nBarW, nLine * 0.5);
    p.setPen(QPen(t.colorTextDim, 1));  // 20261031 ZJH 刻度底线用次要文字色，1 px
    p.drawLine(QPointF(rcAng.left(), rcAng.center().y()), QPointF(rcAng.right(), rcAng.center().y()));  // 20261031 ZJH 底线横穿刻度区中间
    const double dX0 = rcAng.left() + rcAng.width() * effectAngleFrac(m_effect, 0.0);   // 20261026 ZJH 0°
    p.drawLine(QPointF(dX0, rcAng.top()), QPointF(dX0, rcAng.bottom()));                // 20261031 ZJH 0 度处画一道竖刻
    if (m_effect.bHasBand) {   // 20261102 ZJH 有角度窗才画蓝带
        const double dBandL = rcAng.left() + rcAng.width() * effectAngleFrac(m_effect, m_effect.dBandLowDeg);    // 20261026 ZJH 蓝带左沿
        const double dBandR = rcAng.left() + rcAng.width() * effectAngleFrac(m_effect, m_effect.dBandHighDeg);   // 20261026 ZJH 蓝带右沿
        QColor colBand = t.colorAccent;   // 20261026 ZJH 蓝带半透明
        colBand.setAlpha(110);            // 20261031 ZJH 不透明度 110（满值 255），不挡底线与 0 度刻
        p.setPen(Qt::NoPen);              // 20261026 ZJH 不描边
        p.setBrush(colBand);              // 20261031 ZJH 用半透明的强调色填
        p.drawRect(QRectF(dBandL, rcAng.top(), std::max(2.0, dBandR - dBandL), rcAng.height()));   // 20261026 ZJH 至少 2 px 宽（窗很窄时也看得见）
    }
    if (m_effect.bHasAngle) {   // 20261026 ZJH 针
        const double dXn = rcAng.left() + rcAng.width() * effectAngleFrac(m_effect, m_effect.dAngleDeg);  // 20261031 ZJH 针的横坐标（这一件的角度）
        // 20261102 ZJH 第 1 刀 A5：全角度再找一次才找到、落在蓝带外的针用 NG 色——一眼看出「件转出了查找范围」
        p.setPen(QPen(m_effect.bAngleOutside ? t.colorNg : t.colorText, 2));  // 20261031 ZJH 针用正文色，2 px 粗
        p.drawLine(QPointF(dXn, rcAng.top() - 3), QPointF(dXn, rcAng.bottom() + 3));                      // 20261031 ZJH 针上下各探出 3 px，比刻度长一截
    }
}

}   // namespace quartz::ui
