#include "QuartzStyle.h"
#include "IconNames.h"
#include "Icons.h"
#include "Theme.h"

#include <QAbstractSpinBox>   // 20261028 ZJH P3-z：数值框收悬停事件（polish）
#include <QApplication>
#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>

namespace quartz::ui {

// 20261028 ZJH 勾选框 / 单选框一个状态的三种颜色（规则见头文件）：按禁用、勾上、没勾的次序判
IndicatorColors indicatorColorsFor(const ThemeTokens& t, bool bOn, bool bEnabled, bool bHover) {
    IndicatorColors c;   // 20261028 ZJH 输出
    if (!bEnabled) {                                                      // 20261028 ZJH 禁用：一律禁用字那一档，勾上与否只看勾
        c.colorFill = bOn ? t.colorTextFaint : t.colorSunken;             // 20261028 ZJH 勾上：禁用字色实心；没勾：凹陷底
        c.colorBorder = t.colorTextFaint;   // 20261028 ZJH 框取禁用字色
        c.colorMark = bOn ? t.colorSunken : t.colorTextFaint;             // 20261028 ZJH 勾上：凹陷色的勾（反白）；没勾：禁用字色（不画勾，占位）
        return c;                           // 20261028 ZJH 交回禁用那一档
    }
    if (bOn) {                                                            // 20261028 ZJH 勾上：强调色实心 + 彩底白勾
        c.colorFill = t.colorAccent;        // 20261028 ZJH 强调色实心底
        c.colorBorder = t.colorAccent;      // 20261028 ZJH 框同强调色
        c.colorMark = t.colorOnAccent;      // 20261028 ZJH 彩底白勾
        return c;                           // 20261028 ZJH 交回勾上那一档
    }
    c.colorFill = t.colorSunken;                                          // 20261028 ZJH 没勾：凹陷底（同输入框）
    c.colorBorder = bHover ? t.colorAccent : t.colorBorder;               // 20261028 ZJH 悬停描边换强调色（能点）
    c.colorMark = t.colorText;                                            // 20261028 ZJH 没勾不画勾（占位）
    return c;             // 20261028 ZJH 交回没勾那一档
}

// 20261028 ZJH 数值框上 / 下钮一个状态的两种颜色（规则见头文件）：按禁用、按下、悬停、平时的次序判
SpinButtonColors spinButtonColorsFor(const ThemeTokens& t, const QColor& colorBoxBg, bool bEnabled, bool bHover, bool bPressed) {
    SpinButtonColors c;   // 20261028 ZJH 输出
    if (!bEnabled) {                                                      // 20261028 ZJH 禁用 / 到了上下限：不起底，箭头取禁用字色
        c.colorFill = colorBoxBg;          // 20261028 ZJH 底同数值框
        c.colorArrow = t.colorTextFaint;   // 20261028 ZJH 禁用字色箭头
        return c;                                                         // 20261028 ZJH 交回禁用那一档
    }
    if (bPressed) {                                                       // 20261028 ZJH 按下：主色底（同 QToolButton:pressed）+ 彩底白箭头
        c.colorFill = t.colorPrimary;      // 20261028 ZJH 主色底
        c.colorArrow = t.colorOnAccent;    // 20261028 ZJH 彩底白箭头
        return c;                                                         // 20261028 ZJH 交回按下那一档
    }
    if (bHover) {                                                         // 20261028 ZJH 悬停：凸起底（同 QToolButton:hover）+ 正文色箭头
        c.colorFill = t.colorRaised;       // 20261028 ZJH 凸起底
        c.colorArrow = t.colorText;        // 20261028 ZJH 正文色箭头
        return c;                                                         // 20261028 ZJH 交回悬停那一档
    }
    c.colorFill = colorBoxBg;                                             // 20261028 ZJH 平时：与数值框同底（钮不单独起块）
    c.colorArrow = t.colorTextDim;                                        // 20261028 ZJH 次要色箭头（同下拉箭头）
    return c;                                                             // 20261028 ZJH 交回平时那一档
}

QuartzStyle::QuartzStyle() : QProxyStyle() {}                             // 20261028 ZJH 只转调基类构造（不给基础样式：按平台缺省挑）

// 20261028 ZJH 控件 polish：底层照常，数值框额外收悬停事件
void QuartzStyle::polish(QWidget* pWidget) {
    QProxyStyle::polish(pWidget);                                         // 20261028 ZJH 底层样式先照常 polish
    if (qobject_cast<QAbstractSpinBox*>(pWidget)) pWidget->setAttribute(Qt::WA_Hover, true);   // 20261028 ZJH 数值框收悬停事件（上 / 下钮的悬停底色）
}

// 20261028 ZJH 数值框上 / 下钮整颗画（底 + 箭头）；画了返回真，认不出返回假（调用方照旧只画箭头）
bool QuartzStyle::drawSpinButton(PrimitiveElement pe, const QStyleOption* pOpt, QPainter* pPainter, const QWidget* pWidget) const {
    // 20261028 ZJH P3-z（设计 §4「样式表补 QSpinBox 上下钮」）：为什么画在这里而不是样式表——样式表一旦写了 ::up-button / ::down-button 的底色，
    // QStyleSheetStyle 画钮时就改画 ::up-arrow / ::down-arrow 规则（没有 image 就什么都不画），不再回头调本代理画箭头（Qt 6.10
    // qstylesheetstyle.cpp CC_SpinBox 那一段），箭头整个丢掉。没写子控件规则时它走 QWindowsStyle 那一路：先画 Win95 式的立体钮，
    // 再经 drawPrimitive(PE_IndicatorSpinUp / Down) 要箭头——就在这一步把整颗钮重画一遍（盖掉立体边）、按状态起底，箭头照旧是本代理画的
    const auto* pSpin = qstyleoption_cast<const QStyleOptionSpinBox*>(pOpt);   // 20261028 ZJH 只认数值框的调用
    if (!pSpin || !pWidget) return false;                                  // 20261028 ZJH 认不出：交回去只画箭头
    const SubControl sc = (pe == PE_IndicatorSpinUp) ? SC_SpinBoxUp : SC_SpinBoxDown;   // 20261028 ZJH 哪一颗
    // 20261028 ZJH 传进来的格子是钮往里缩过的（箭头那一块）；按整个控件重算一次钮的完整矩形（与 QStyleSheetStyle 画立体钮时同一个口径）
    QStyleOptionSpinBox optWhole(*pSpin);                                  // 20261028 ZJH 拷一份选项
    optWhole.rect = pWidget->rect();                                       // 20261028 ZJH 整个控件
    const QRect rcButton = pWidget->style()->subControlRect(CC_SpinBox, &optWhole, sc, pWidget);   // 20261028 ZJH 整颗钮
    if (!rcButton.isValid() || !rcButton.contains(pOpt->rect)) return false;   // 20261028 ZJH 对不上（别的调用口径）：不冒险盖底，只画箭头
    const ThemeTokens& t = Theme::instance().tokens();                     // 20261028 ZJH 画的这一刻的主题
    const QColor colorBox = pOpt->palette.color(QPalette::Base);           // 20261028 ZJH 数值框的底（样式表把 background-color 配进了 Base）
    const bool bEnabled = pOpt->state & State_Enabled;                     // 20261028 ZJH 这一颗能不能按（到了上 / 下限那颗也是假）
    const bool bActive = pSpin->activeSubControls == sc;                   // 20261028 ZJH 鼠标在这一颗上
    const bool bPressed = bEnabled && (pOpt->state & State_Sunken);        // 20261028 ZJH 按着这一颗（QWindowsStyle 只给被按的那颗置 Sunken）
    const bool bHover = bEnabled && bActive && (pOpt->state & State_MouseOver);   // 20261028 ZJH 悬停在这一颗上
    const SpinButtonColors c = spinButtonColorsFor(t, colorBox, bEnabled, bHover, bPressed);   // 20261028 ZJH 这一态的两种颜色
    pPainter->save();   // 20261028 ZJH 画家状态先存（下面改画笔 / 抗锯齿）
    pPainter->fillRect(rcButton, colorBox);                                // 20261028 ZJH 先用数值框底盖掉立体边
    if (c.colorFill != colorBox) {                                         // 20261028 ZJH 悬停 / 按下：起一块小圆角底
        pPainter->setRenderHint(QPainter::Antialiasing, true);   // 20261028 ZJH 圆角抗锯齿
        pPainter->setPen(Qt::NoPen);                             // 20261028 ZJH 不描边
        pPainter->setBrush(c.colorFill);                         // 20261028 ZJH 这一态的底色
        pPainter->drawRoundedRect(QRectF(rcButton).adjusted(1, 1, -1, -1), t.nRadiusSm / 2.0, t.nRadiusSm / 2.0);   // 20261028 ZJH 四周留 1 px，圆角取「小」档的一半（钮只有十几 px）
    }
    const int nSide = qBound(10, qMin(pOpt->rect.width(), pOpt->rect.height()), 14);   // 20261028 ZJH 箭头大小同原来（跟着给的格子，10–14）
    const QImage img = iconImage(QString::fromLatin1(sc == SC_SpinBoxUp ? icons::kChevronUp : icons::kChevronDown), c.colorArrow, nSide,
                                 pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0);   // 20261028 ZJH 着好色的线性箭头
    if (!img.isNull())   // 20261028 ZJH 名字不对就不画箭头
        pPainter->drawImage(QRect(rcButton.center().x() - nSide / 2 + 1, rcButton.center().y() - nSide / 2 + 1, nSide, nSide), img);   // 20261028 ZJH 整颗钮正中
    pPainter->restore();   // 20261028 ZJH 还原画家状态
    return true;                                                           // 20261028 ZJH 整颗画完
}

// 20261028 ZJH 原生指示器按令牌画：勾选框 / 勾选格、单选框、树展开箭头、各处小箭头；其余交给底层
void QuartzStyle::drawPrimitive(PrimitiveElement pe, const QStyleOption* pOpt, QPainter* pPainter, const QWidget* pWidget) const {
    if (!pOpt || !pPainter) {                                             // 20261028 ZJH 参数不全：交给底层
        QProxyStyle::drawPrimitive(pe, pOpt, pPainter, pWidget);          // 20261028 ZJH 交底层原样画
        return;   // 20261028 ZJH 画完收工
    }
    // 20261028 ZJH P3-z：数值框上 / 下钮整颗画（底 + 箭头）；认不出的调用落到下面 switch 里只画箭头
    if ((pe == PE_IndicatorSpinUp || pe == PE_IndicatorSpinDown) && drawSpinButton(pe, pOpt, pPainter, pWidget)) return;
    const ThemeTokens& t = Theme::instance().tokens();                    // 20261028 ZJH 画的这一刻的主题
    const bool bEnabled = pOpt->state & State_Enabled;                    // 20261028 ZJH 能不能点（禁用换禁用字色那一档）
    const bool bHover = pOpt->state & State_MouseOver;                    // 20261028 ZJH 鼠标在上面（悬停描边换强调色）
    switch (pe) {   // 20261028 ZJH 按要画的部件分派
    case PE_IndicatorCheckBox:   // 20261028 ZJH 勾选框（与下一行的勾选格同一画法）
    case PE_IndicatorItemViewItemCheck: {                                 // 20261028 ZJH 勾选框 + 表格 / 树里的勾选格
        const bool bOn = pOpt->state & State_On;                          // 20261028 ZJH 勾上
        const bool bPartial = pOpt->state & State_NoChange;               // 20261028 ZJH 半勾（三态）
        const IndicatorColors c = indicatorColorsFor(t, bOn || bPartial, bEnabled, bHover);   // 20261028 ZJH 这一态的三种颜色（半勾按勾上配色）
        const int nSide = qMin(qMin(pOpt->rect.width(), pOpt->rect.height()), 16);   // 20261028 ZJH 最大 16，居中
        // 20261028 ZJH 方框：在格子里居中，坐标挪半像素让 1 px 边线落在像素正中
        const QRectF rc(pOpt->rect.x() + (pOpt->rect.width() - nSide) / 2.0 + 0.5, pOpt->rect.y() + (pOpt->rect.height() - nSide) / 2.0 + 0.5, nSide - 1, nSide - 1);
        pPainter->save();   // 20261028 ZJH 画家状态先存（下面改画笔 / 抗锯齿）
        pPainter->setRenderHint(QPainter::Antialiasing, true);            // 20261028 ZJH 圆角抗锯齿
        pPainter->setPen(QPen(c.colorBorder, 1));                         // 20261028 ZJH 1 px 边框
        pPainter->setBrush(c.colorFill);   // 20261028 ZJH 框里的底
        pPainter->drawRoundedRect(rc, t.nRadiusSm, t.nRadiusSm);          // 20261028 ZJH 小圆角方框（P3-i：圆角取令牌「小」档，原 3）
        if (bOn || bPartial) {             // 20261028 ZJH 勾上或半勾才画记号
            QPen penMark(c.colorMark, qMax(1.6, nSide / 8.0), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);   // 20261028 ZJH 记号笔：线宽随框大小（至少 1.6），圆头圆角
            pPainter->setPen(penMark);     // 20261028 ZJH 换记号笔
            pPainter->setBrush(Qt::NoBrush);                              // 20261028 ZJH 记号不填充
            if (bPartial && !bOn) {                                       // 20261028 ZJH 半勾：一道横杠
                // 20261028 ZJH 横杠：左右各让 28%，竖直居中
                pPainter->drawLine(QPointF(rc.left() + nSide * 0.28, rc.center().y()), QPointF(rc.right() - nSide * 0.28, rc.center().y()));
            } else {                                                      // 20261028 ZJH 勾
                QPainterPath path;         // 20261028 ZJH 勾的三点折线
                path.moveTo(rc.left() + nSide * 0.24, rc.top() + nSide * 0.52);   // 20261028 ZJH 起笔：左中偏下
                path.lineTo(rc.left() + nSide * 0.43, rc.top() + nSide * 0.70);   // 20261028 ZJH 拐点：底部偏左
                path.lineTo(rc.left() + nSide * 0.76, rc.top() + nSide * 0.32);   // 20261028 ZJH 收笔：右上
                pPainter->drawPath(path);  // 20261028 ZJH 画勾
            }
        }
        pPainter->restore();               // 20261028 ZJH 还原画家状态
        return;                            // 20261028 ZJH 画完收工
    }
    case PE_IndicatorRadioButton: {                                       // 20261028 ZJH 单选框：圆框 + 强调色圆点
        const bool bOn = pOpt->state & State_On;                              // 20261028 ZJH 选中
        IndicatorColors c = indicatorColorsFor(t, false, bEnabled, bHover);   // 20261028 ZJH 单选勾上也是凹陷底（点是强调色），不整块实心
        if (bOn && bEnabled) c.colorBorder = t.colorAccent;                   // 20261028 ZJH 选中且可点：描边换强调色
        const int nSide = qMin(qMin(pOpt->rect.width(), pOpt->rect.height()), 16);   // 20261028 ZJH 最大 16，居中
        // 20261028 ZJH 圆框：在格子里居中，坐标挪半像素让 1 px 边线落在像素正中
        const QRectF rc(pOpt->rect.x() + (pOpt->rect.width() - nSide) / 2.0 + 0.5, pOpt->rect.y() + (pOpt->rect.height() - nSide) / 2.0 + 0.5, nSide - 1, nSide - 1);
        pPainter->save();   // 20261028 ZJH 画家状态先存（下面改画笔 / 抗锯齿）
        pPainter->setRenderHint(QPainter::Antialiasing, true);                       // 20261028 ZJH 圆边抗锯齿
        pPainter->setPen(QPen(c.colorBorder, 1));                             // 20261028 ZJH 1 px 边框
        pPainter->setBrush(c.colorFill);   // 20261028 ZJH 框里的底
        pPainter->drawEllipse(rc);         // 20261028 ZJH 画圆框
        if (bOn) {                         // 20261028 ZJH 选中才画圆点
            pPainter->setPen(Qt::NoPen);   // 20261028 ZJH 圆点不描边
            pPainter->setBrush(bEnabled ? t.colorAccent : t.colorTextFaint);  // 20261028 ZJH 圆点色：可点 = 强调色，禁用 = 禁用字色
            const qreal dDot = nSide * 0.5;                               // 20261028 ZJH 圆点直径 = 框的一半
            pPainter->drawEllipse(QRectF(rc.center().x() - dDot / 2, rc.center().y() - dDot / 2, dDot, dDot));   // 20261028 ZJH 圆点在框正中
        }
        pPainter->restore();               // 20261028 ZJH 还原画家状态
        return;                            // 20261028 ZJH 画完收工
    }
    case PE_IndicatorBranch: {                                            // 20261028 ZJH 树的展开箭头（只画有子项的那一格；连线不画）
        if (!(pOpt->state & State_Children)) return;                      // 20261028 ZJH 没有子项：什么都不画（不要原生的虚线与 +/-）
        const bool bOpen = pOpt->state & State_Open;                      // 20261028 ZJH 展开着：向下箭头；收着：向右箭头
        const int nSide = 12;              // 20261028 ZJH 树箭头固定 12 px
        const QColor colorArrow = (pOpt->state & State_Selected) ? t.colorOnAccent : t.colorTextDim;   // 20261028 ZJH 评审：选中行是主色底，箭头跟着变白
        // 20261028 ZJH 着好色的线性箭头（按画布缩放比渲染，不糊）
        const QImage img = iconImage(QString::fromLatin1(bOpen ? icons::kChevronDown : icons::kChevronRight), colorArrow, nSide,
                                     pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0);
        if (!img.isNull())                 // 20261028 ZJH 名字对得上才画：箭头在格子正中
            pPainter->drawImage(QRect(pOpt->rect.center().x() - nSide / 2, pOpt->rect.center().y() - nSide / 2, nSide, nSide), img);
        return;                            // 20261028 ZJH 画完收工
    }
    case PE_IndicatorArrowDown:            // 20261028 ZJH 下拉箭头
    case PE_IndicatorArrowUp:              // 20261028 ZJH 向上箭头
    case PE_IndicatorArrowLeft:            // 20261028 ZJH 向左箭头
    case PE_IndicatorArrowRight:           // 20261028 ZJH 向右箭头
    case PE_IndicatorSpinUp:               // 20261028 ZJH 数值框上钮（drawSpinButton 认不出时落到这里只画箭头）
    case PE_IndicatorSpinDown: {                                          // 20261028 ZJH 下拉、数值框、滚动条之外的箭头：同一套线性箭头
        const char* szIcon = icons::kChevronDown;                         // 20261028 ZJH 缺省向下
        if (pe == PE_IndicatorArrowUp || pe == PE_IndicatorSpinUp) szIcon = icons::kChevronUp;   // 20261028 ZJH 向上的两种
        else if (pe == PE_IndicatorArrowLeft) szIcon = icons::kChevronLeft;                      // 20261028 ZJH 向左
        else if (pe == PE_IndicatorArrowRight) szIcon = icons::kChevronRight;              // 20261028 ZJH 向右
        const int nSide = qBound(10, qMin(pOpt->rect.width(), pOpt->rect.height()), 14);   // 20261028 ZJH 跟着给的格子大小，10–14（评审：8 px 时线宽只剩 0.67 px 发虚）
        // 20261028 ZJH 次要字色的线性箭头（禁用换禁用字色），按画布缩放比渲染
        const QImage img = iconImage(QString::fromLatin1(szIcon), bEnabled ? t.colorTextDim : t.colorTextFaint, nSide,
                                     pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0);
        if (!img.isNull())   // 20261028 ZJH 名字对得上才画：箭头在格子正中
            pPainter->drawImage(QRect(pOpt->rect.center().x() - nSide / 2, pOpt->rect.center().y() - nSide / 2, nSide, nSide), img);
        return;              // 20261028 ZJH 画完收工
    }
    default:                 // 20261028 ZJH 其余部件
        break;               // 20261028 ZJH 落到下面交底层
    }
    QProxyStyle::drawPrimitive(pe, pOpt, pPainter, pWidget);              // 20261028 ZJH 其余一律原样
}

// 20261028 ZJH 把代理样式装到应用上（只装一次）
void QuartzStyle::installOnApplication() {
    static bool s_bInstalled = false;                                     // 20261028 ZJH 只装一次（apply 每次切主题都会来）
    if (s_bInstalled) return;   // 20261028 ZJH 装过了：不再装
    auto* pApp = qobject_cast<QApplication*>(QCoreApplication::instance());   // 20261028 ZJH 拿 GUI 应用对象（测试进程里是空）
    if (!pApp) return;                                                    // 20261028 ZJH 测试进程只有 QCoreApplication：不装
    QApplication::setStyle(new QuartzStyle());                            // 20261028 ZJH 应用接管所有权；会重置调色板，所以要在 Theme::apply 设调色板之前
    s_bInstalled = true;        // 20261028 ZJH 记下已装
}

}
