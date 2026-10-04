// 20260925 ZJH A5a：**主题配色的对比度底线**（WCAG 2.x 相对亮度公式，只用 QColor，不建部件）。
//
// 为什么要一份用例：状态色原先只有一套（colorOk / colorNg / colorMissing），本是给「白字压在上面」设计的填充色，
// 却被二十多处拿去当面板上的文字与细线——实算深色主题下 NG 红字压在面板上只有 2.08:1、OK 2.93:1，
// 正文要求 4.5:1。StatsPanel 那一处早就发现了、打了个 lighter(170) 的局部补丁，但其余调用点没人跟着改。
// 一条注释拦不住下一个人，一条会变红的用例可以：以后谁改配色，这里立刻告诉他哪一对不够
#include <doctest/doctest.h>

#include "ThemeTokens.h"

#include <QColor>
#include <QString>
#include <cmath>

using namespace quartz::ui;

namespace {

// 20260925 ZJH WCAG 2.x：sRGB 分量线性化，再按 0.2126 / 0.7152 / 0.0722 加权
double channelLinear(double c) {
    return (c <= 0.03928) ? (c / 12.92) : std::pow((c + 0.055) / 1.055, 2.4);
}
double relativeLuminance(const QColor& color) {
    return 0.2126 * channelLinear(color.redF()) + 0.7152 * channelLinear(color.greenF())
         + 0.0722 * channelLinear(color.blueF());
}
// 亮的那个做分子；结果在 1 ~ 21 之间
double contrast(const QColor& a, const QColor& b) {
    const double la = relativeLuminance(a), lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

void checkPair(const char* szWhat, const QColor& fg, const QColor& bg, double dMin) {
    const double d = contrast(fg, bg);
    CAPTURE(szWhat);
    CAPTURE(fg.name().toStdString());
    CAPTURE(bg.name().toStdString());
    CAPTURE(d);
    CHECK(d >= dMin);
}

void checkTheme(const ThemeTokens& t) {
    // ① 面板/底色上的状态文字与细线：正文 4.5
    for (const QColor* pBg : {&t.colorBg, &t.colorPanel}) {
        checkPair("OK 文字色", t.colorOkText, *pBg, 4.5);
        checkPair("NG 文字色", t.colorNgText, *pBg, 4.5);
        checkPair("警示文字色", t.colorWarnText, *pBg, 4.5);
    }
    // ② 彩底白字：判定块、工位小胶囊、主按钮。**不按大字放宽**——工位小胶囊的字很小
    checkPair("白字压主色", t.colorOnAccent, t.colorPrimary, 4.5);
    checkPair("白字压 OK 填充", t.colorOnAccent, t.colorOk, 4.5);
    checkPair("白字压 NG 填充", t.colorOnAccent, t.colorNg, 4.5);
    checkPair("深字压琥珀按钮", t.colorOnWarn, t.colorWarnFill, 4.5);   // 20260925 ZJH B4：预览停检的琥珀按钮
    // ③ 正文字色：要比底线宽裕得多，长时间盯屏的是它
    checkPair("正文压面板", t.colorText, t.colorPanel, 7.0);
    // ④ 次要文字：说明、耗时、「未跑」——也要能读
    checkPair("次要文字压面板", t.colorTextDim, t.colorPanel, 4.5);
}

}   // namespace

TEST_CASE("主题对比度 A5a: 公式自检——黑白是 21，同色是 1") {
    // 20260925 ZJH 先钉住公式本身：公式写错了，下面每一条都是在拿错尺子量
    CHECK(contrast(QColor(Qt::black), QColor(Qt::white)) == doctest::Approx(21.0).epsilon(0.001));
    CHECK(contrast(QColor(Qt::white), QColor(Qt::white)) == doctest::Approx(1.0));
    // 与出事时实算的那个数对得上：深色主题的 NG 填充色压在面板上 ≈ 2.08
    CHECK(contrast(QColor(QStringLiteral("#A11F2B")), QColor(QStringLiteral("#1C2230"))) == doctest::Approx(2.08).epsilon(0.02));
}

TEST_CASE("主题对比度 A5a: 深色主题每一对都过底线") {
    checkTheme(darkTokens());
}

TEST_CASE("主题对比度 A5a: 浅色主题每一对都过底线") {
    checkTheme(lightTokens());
}

// 20261004 ZJH 用户 10-04「主题是白色的时候画布也要变成白色」：画布底色跟主题走（浅色主题是浅底、深色主题是深底），
// 网点与卡片描边在画布上看得见，卡片描边与卡片本身也分得开（浅色画布上的白卡片全靠它）
TEST_CASE("10-04 画布跟主题: 浅色是浅底、深色是深底；网点 / 卡片描边看得见") {
    const ThemeTokens light = lightTokens();
    const ThemeTokens dark = darkTokens();
    CHECK(relativeLuminance(light.colorCanvasBg) > 0.7);   // 浅色主题：浅底（原来借图像区底色 #2A2F3A，≈0.03）
    CHECK(relativeLuminance(dark.colorCanvasBg) < 0.05);   // 深色主题：仍是深底
    for (const ThemeTokens* pT : {&light, &dark}) {
        CAPTURE(themeKindName(pT->kind));
        checkPair("网点 / 描边压画布", pT->colorCanvasLine, pT->colorCanvasBg, 1.4);
        checkPair("卡片描边对卡片", pT->colorCanvasLine, pT->colorPanel, 1.2);
    }
}
