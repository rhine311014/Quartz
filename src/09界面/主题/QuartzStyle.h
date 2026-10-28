#pragma once
// 20261028 ZJH P3-d 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §4，审核 V11）：原生控件补主题。
//
// 勾选框 / 单选框的指示器、表格里的勾选格、树的展开箭头、下拉与数值框的箭头——这几样样式表没写规则，原来走 Windows 原生画法
// （系统强调色、浅色方框），暗色主题下像贴上去的。样式表又不能给它们着色（要图片文件，而且一旦写了 ::indicator 规则，整个指示器
// 就归样式表画、深浅两套要两份图）。所以用一个代理样式按令牌自己画：样式表管得到的照旧归样式表，管不到的落到这里。
// 颜色在画的那一刻从 Theme::instance().tokens() 取，切主题不用重装样式。
#include "ThemeTokens.h"

#include <QColor>
#include <QProxyStyle>

namespace quartz::ui {

// 20261028 ZJH 勾选框 / 单选框一个状态的三种颜色（纯函数，测试直接调）
struct IndicatorColors {
    QColor colorFill;     // 20261028 ZJH 框里的底
    QColor colorBorder;   // 20261028 ZJH 框
    QColor colorMark;     // 20261028 ZJH 勾 / 点 / 横杠
};

// 20261028 ZJH 勾上（或半勾）用强调色实心 + 白勾；没勾用凹陷底 + 边框；悬停描边换强调色；禁用全换禁用字色那一档
IndicatorColors indicatorColorsFor(const ThemeTokens& t, bool bOn, bool bEnabled, bool bHover);

// 20261028 ZJH P3-z（设计 §4「样式表补 … QSpinBox 上下钮」）：数值框上 / 下钮一个状态的两种颜色（纯函数，测试直接调）
struct SpinButtonColors {
    QColor colorFill;    // 20261028 ZJH 钮的底（平时 = 数值框自己的底，看不出钮的边界；悬停凸起；按下主色）
    QColor colorArrow;   // 20261028 ZJH 钮上的箭头
};

// 20261028 ZJH 平时：数值框底 + 次要色箭头；悬停：凸起底 + 正文色箭头；按下：主色底 + 彩底白箭头；禁用（含到了上 / 下限那一颗）：数值框底 + 禁用字色箭头
SpinButtonColors spinButtonColorsFor(const ThemeTokens& t, const QColor& colorBoxBg, bool bEnabled, bool bHover, bool bPressed);

// 20261028 ZJH 代理样式：样式表管不到的原生指示器按令牌自己画（缘由见文件头）
class QuartzStyle : public QProxyStyle {
public:
    QuartzStyle();   // 20261028 ZJH 底层用平台缺省样式（QProxyStyle 不给基础样式时自己按平台挑）

    void drawPrimitive(PrimitiveElement pe, const QStyleOption* pOpt, QPainter* pPainter, const QWidget* pWidget = nullptr) const override;   // 20261028 ZJH 原生指示器按令牌画（勾选框 / 单选框 / 树箭头 / 小箭头），其余交底层
    // 20261028 ZJH P3-z：数值框一律收悬停事件（上 / 下钮的悬停底色要靠它重画；底层样式多半已开，这里兜底）
    void polish(QWidget* pWidget) override;
    using QProxyStyle::polish;   // 20261028 ZJH 其余几个 polish 重载照旧（不被上面那个藏掉）

    // 20261028 ZJH 装到应用上（只装一次；没有 QApplication 的测试进程什么都不做）。Theme::apply 在设样式表之前调
    static void installOnApplication();

private:
    // 20261028 ZJH P3-z：数值框上 / 下钮整颗画（底 + 箭头）。只认带 QStyleOptionSpinBox 与控件的调用；认不出返回假，由调用方照旧只画箭头
    bool drawSpinButton(PrimitiveElement pe, const QStyleOption* pOpt, QPainter* pPainter, const QWidget* pWidget) const;
};

}
