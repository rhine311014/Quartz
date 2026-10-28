#include "QuartzStyle.h"
#include "IconNames.h"
#include "Icons.h"
#include "Theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>

namespace quartz::ui {

IndicatorColors indicatorColorsFor(const ThemeTokens& t, bool bOn, bool bEnabled, bool bHover) {
    IndicatorColors c;
    if (!bEnabled) {                                                      // 20261028 ZJH 禁用：一律禁用字那一档，勾上与否只看勾
        c.colorFill = bOn ? t.colorTextFaint : t.colorSunken;
        c.colorBorder = t.colorTextFaint;
        c.colorMark = bOn ? t.colorSunken : t.colorTextFaint;
        return c;
    }
    if (bOn) {                                                            // 20261028 ZJH 勾上：强调色实心 + 彩底白勾
        c.colorFill = t.colorAccent;
        c.colorBorder = t.colorAccent;
        c.colorMark = t.colorOnAccent;
        return c;
    }
    c.colorFill = t.colorSunken;                                          // 20261028 ZJH 没勾：凹陷底（同输入框）
    c.colorBorder = bHover ? t.colorAccent : t.colorBorder;               // 20261028 ZJH 悬停描边换强调色（能点）
    c.colorMark = t.colorText;                                            // 20261028 ZJH 没勾不画勾（占位）
    return c;
}

QuartzStyle::QuartzStyle() : QProxyStyle() {}

void QuartzStyle::drawPrimitive(PrimitiveElement pe, const QStyleOption* pOpt, QPainter* pPainter, const QWidget* pWidget) const {
    if (!pOpt || !pPainter) {                                             // 20261028 ZJH 参数不全：交给底层
        QProxyStyle::drawPrimitive(pe, pOpt, pPainter, pWidget);
        return;
    }
    const ThemeTokens& t = Theme::instance().tokens();                    // 20261028 ZJH 画的这一刻的主题
    const bool bEnabled = pOpt->state & State_Enabled;
    const bool bHover = pOpt->state & State_MouseOver;
    switch (pe) {
    case PE_IndicatorCheckBox:
    case PE_IndicatorItemViewItemCheck: {                                 // 20261028 ZJH 勾选框 + 表格 / 树里的勾选格
        const bool bOn = pOpt->state & State_On;
        const bool bPartial = pOpt->state & State_NoChange;               // 20261028 ZJH 半勾（三态）
        const IndicatorColors c = indicatorColorsFor(t, bOn || bPartial, bEnabled, bHover);
        const int nSide = qMin(qMin(pOpt->rect.width(), pOpt->rect.height()), 16);   // 20261028 ZJH 最大 16，居中
        const QRectF rc(pOpt->rect.x() + (pOpt->rect.width() - nSide) / 2.0 + 0.5, pOpt->rect.y() + (pOpt->rect.height() - nSide) / 2.0 + 0.5, nSide - 1, nSide - 1);
        pPainter->save();
        pPainter->setRenderHint(QPainter::Antialiasing, true);
        pPainter->setPen(QPen(c.colorBorder, 1));
        pPainter->setBrush(c.colorFill);
        pPainter->drawRoundedRect(rc, t.nRadiusSm, t.nRadiusSm);          // 20261028 ZJH 小圆角方框（P3-i：圆角取令牌「小」档，原 3）
        if (bOn || bPartial) {
            QPen penMark(c.colorMark, qMax(1.6, nSide / 8.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
            pPainter->setPen(penMark);
            pPainter->setBrush(Qt::NoBrush);
            if (bPartial && !bOn) {                                       // 20261028 ZJH 半勾：一道横杠
                pPainter->drawLine(QPointF(rc.left() + nSide * 0.28, rc.center().y()), QPointF(rc.right() - nSide * 0.28, rc.center().y()));
            } else {                                                      // 20261028 ZJH 勾
                QPainterPath path;
                path.moveTo(rc.left() + nSide * 0.24, rc.top() + nSide * 0.52);
                path.lineTo(rc.left() + nSide * 0.43, rc.top() + nSide * 0.70);
                path.lineTo(rc.left() + nSide * 0.76, rc.top() + nSide * 0.32);
                pPainter->drawPath(path);
            }
        }
        pPainter->restore();
        return;
    }
    case PE_IndicatorRadioButton: {                                       // 20261028 ZJH 单选框：圆框 + 强调色圆点
        const bool bOn = pOpt->state & State_On;
        IndicatorColors c = indicatorColorsFor(t, false, bEnabled, bHover);   // 20261028 ZJH 单选勾上也是凹陷底（点是强调色），不整块实心
        if (bOn && bEnabled) c.colorBorder = t.colorAccent;
        const int nSide = qMin(qMin(pOpt->rect.width(), pOpt->rect.height()), 16);
        const QRectF rc(pOpt->rect.x() + (pOpt->rect.width() - nSide) / 2.0 + 0.5, pOpt->rect.y() + (pOpt->rect.height() - nSide) / 2.0 + 0.5, nSide - 1, nSide - 1);
        pPainter->save();
        pPainter->setRenderHint(QPainter::Antialiasing, true);
        pPainter->setPen(QPen(c.colorBorder, 1));
        pPainter->setBrush(c.colorFill);
        pPainter->drawEllipse(rc);
        if (bOn) {
            pPainter->setPen(Qt::NoPen);
            pPainter->setBrush(bEnabled ? t.colorAccent : t.colorTextFaint);
            const qreal dDot = nSide * 0.5;                               // 20261028 ZJH 圆点直径 = 框的一半
            pPainter->drawEllipse(QRectF(rc.center().x() - dDot / 2, rc.center().y() - dDot / 2, dDot, dDot));
        }
        pPainter->restore();
        return;
    }
    case PE_IndicatorBranch: {                                            // 20261028 ZJH 树的展开箭头（只画有子项的那一格；连线不画）
        if (!(pOpt->state & State_Children)) return;                      // 20261028 ZJH 没有子项：什么都不画（不要原生的虚线与 +/-）
        const bool bOpen = pOpt->state & State_Open;
        const int nSide = 12;
        const QColor colorArrow = (pOpt->state & State_Selected) ? t.colorOnAccent : t.colorTextDim;   // 20261028 ZJH 评审：选中行是主色底，箭头跟着变白
        const QImage img = iconImage(QString::fromLatin1(bOpen ? icons::kChevronDown : icons::kChevronRight), colorArrow, nSide,
                                     pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0);
        if (!img.isNull())
            pPainter->drawImage(QRect(pOpt->rect.center().x() - nSide / 2, pOpt->rect.center().y() - nSide / 2, nSide, nSide), img);
        return;
    }
    case PE_IndicatorArrowDown:
    case PE_IndicatorArrowUp:
    case PE_IndicatorArrowLeft:
    case PE_IndicatorArrowRight:
    case PE_IndicatorSpinUp:
    case PE_IndicatorSpinDown: {                                          // 20261028 ZJH 下拉、数值框、滚动条之外的箭头：同一套线性箭头
        const char* szIcon = icons::kChevronDown;
        if (pe == PE_IndicatorArrowUp || pe == PE_IndicatorSpinUp) szIcon = icons::kChevronUp;
        else if (pe == PE_IndicatorArrowLeft) szIcon = icons::kChevronLeft;
        else if (pe == PE_IndicatorArrowRight) szIcon = icons::kChevronRight;
        const int nSide = qBound(10, qMin(pOpt->rect.width(), pOpt->rect.height()), 14);   // 20261028 ZJH 跟着给的格子大小，10–14（评审：8 px 时线宽只剩 0.67 px 发虚）
        const QImage img = iconImage(QString::fromLatin1(szIcon), bEnabled ? t.colorTextDim : t.colorTextFaint, nSide,
                                     pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0);
        if (!img.isNull())
            pPainter->drawImage(QRect(pOpt->rect.center().x() - nSide / 2, pOpt->rect.center().y() - nSide / 2, nSide, nSide), img);
        return;
    }
    default:
        break;
    }
    QProxyStyle::drawPrimitive(pe, pOpt, pPainter, pWidget);              // 20261028 ZJH 其余一律原样
}

void QuartzStyle::installOnApplication() {
    static bool s_bInstalled = false;                                     // 20261028 ZJH 只装一次（apply 每次切主题都会来）
    if (s_bInstalled) return;
    auto* pApp = qobject_cast<QApplication*>(QCoreApplication::instance());
    if (!pApp) return;                                                    // 20261028 ZJH 测试进程只有 QCoreApplication：不装
    QApplication::setStyle(new QuartzStyle());                            // 20261028 ZJH 应用接管所有权；会重置调色板，所以要在 Theme::apply 设调色板之前
    s_bInstalled = true;
}

}
