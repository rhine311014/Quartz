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
    QColor colorFill;     // 框里的底
    QColor colorBorder;   // 框
    QColor colorMark;     // 勾 / 点 / 横杠
};

// 20261028 ZJH 勾上（或半勾）用强调色实心 + 白勾；没勾用凹陷底 + 边框；悬停描边换强调色；禁用全换禁用字色那一档
IndicatorColors indicatorColorsFor(const ThemeTokens& t, bool bOn, bool bEnabled, bool bHover);

class QuartzStyle : public QProxyStyle {
public:
    QuartzStyle();   // 20261028 ZJH 底层用平台缺省样式（QProxyStyle 不给基础样式时自己按平台挑）

    void drawPrimitive(PrimitiveElement pe, const QStyleOption* pOpt, QPainter* pPainter, const QWidget* pWidget = nullptr) const override;

    // 20261028 ZJH 装到应用上（只装一次；没有 QApplication 的测试进程什么都不做）。Theme::apply 在设样式表之前调
    static void installOnApplication();
};

}
