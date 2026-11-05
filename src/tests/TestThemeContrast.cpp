// 20260925 ZJH A5a：**主题配色的对比度底线**（WCAG 2.x 相对亮度公式，只用 QColor，不建部件）。
//
// 为什么要一份用例：状态色原先只有一套（colorOk / colorNg / colorMissing），本是给「白字压在上面」设计的填充色，
// 却被二十多处拿去当面板上的文字与细线——实算深色主题下 NG 红字压在面板上只有 2.08:1、OK 2.93:1，
// 正文要求 4.5:1。StatsPanel 那一处早就发现了、打了个 lighter(170) 的局部补丁，但其余调用点没人跟着改。
// 一条注释拦不住下一个人，一条会变红的用例可以：以后谁改配色，这里立刻告诉他哪一对不够
#include <doctest/doctest.h>

#include "ThemeTokens.h"
#include "ViewGeometry.h"   // 20261004 ZJH overlayLabelBacking：GL 叠加字的底衬色，合成到图像区底色上量对比度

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
    // ⑤ 20261024 ZJH P2-a5：参数页签的「方案 / 配方」小标（字小，按正文 4.5）
    for (const QColor* pBg : {&t.colorBg, &t.colorPanel}) {
        checkPair("小标「方案」", t.colorScopeSolution, *pBg, 4.5);
        checkPair("小标「配方」", t.colorScopeRecipe, *pBg, 4.5);
    }
    // ⑥ 20261028 ZJH P3-a（审核 V4：面板对页面 1.11、边框对面板 1.22，整屏像一块平板）：边框要看得见区块和控件的边
    checkPair("边框对面板", t.colorBorder, t.colorPanel, 1.9);
    checkPair("边框对页面", t.colorBorder, t.colorBg, 1.9);
    checkPair("边框对凹陷（输入框）", t.colorBorder, t.colorSunken, 1.9);
    checkPair("凸起对面板（按钮、表头分得出）", t.colorRaised, t.colorPanel, t.kind == ThemeKind::Dark ? 1.15 : 1.07);   // 20261028 ZJH 评审：设计写深色 ≥ 1.15
    checkPair("按钮描边对凸起（按钮的边）", t.colorBorder, t.colorRaised, 1.6);
    // ⑦ 20261028 ZJH 凸起 / 凹陷底上的字：按钮、表头、输入框里的正文与次要字
    checkPair("正文压凸起", t.colorText, t.colorRaised, 7.0);
    checkPair("次要字压凸起", t.colorTextDim, t.colorRaised, 4.5);
    checkPair("正文压凹陷", t.colorText, t.colorSunken, 7.0);
    checkPair("强调色压面板（焦点框、选中描边、数据线）", t.colorAccent, t.colorPanel, 3.0);
    // ⑧ 20261028 ZJH 禁用字：看得见（≥ 2.5），又要明显比次要字暗（≤ 3.5；原来禁用与次要说明同色 6.89）
    {
        const double d = contrast(t.colorTextFaint, t.colorPanel);
        CAPTURE(d);
        CHECK(d >= 2.5);
        CHECK(d <= 3.5);
    }
    // 20261028 ZJH 评审：禁用字 / 占位字还会落在对话框页面、按钮凸起底、输入框凹陷底上——三处都要看得见
    checkPair("禁用字压页面（对话框）", t.colorTextFaint, t.colorBg, 2.5);
    checkPair("禁用字压凸起（禁用按钮）", t.colorTextFaint, t.colorRaised, 2.5);
    checkPair("占位字压凹陷（输入框）", t.colorTextFaint, t.colorSunken, 2.5);
    // ⑨ 20261028 ZJH 横幅三档：淡底上的正文要好读；左侧色条（与图标同色）要压得住淡底
    checkPair("正文压提示横幅", t.colorText, t.colorBannerInfoBg, 7.0);
    checkPair("正文压警示横幅", t.colorText, t.colorBannerWarnBg, 7.0);
    checkPair("正文压出错横幅", t.colorText, t.colorBannerErrorBg, 7.0);
    checkPair("提示色条", t.colorAccent, t.colorBannerInfoBg, 3.0);
    checkPair("警示色条", t.colorWarnText, t.colorBannerWarnBg, 3.0);
    checkPair("出错色条", t.colorNgText, t.colorBannerErrorBg, 3.0);
}

// 20261028 ZJH P3-a（审核 V3）：叠加色画在图像上，图是灰度——暗图上靠亮色本身（≥ 4.5），中灰零件上任何单色都不够，
// 靠黑衬边（黑对中灰 5.3）。亮图上同样靠衬边
void checkOverlay(const ThemeTokens& t) {
    const QColor colorDark(QStringLiteral("#101010"));   // 暗图
    const QColor colorGrey(QStringLiteral("#808080"));   // 中灰零件
    for (const QColor* p : {&t.colorOverlayOk, &t.colorOverlayNg, &t.colorOverlayInfo, &t.colorOverlayWarn, &t.colorOverlayEdit})
        checkPair("叠加色压暗图", *p, colorDark, 4.5);
    checkPair("衬边压中灰", t.colorOverlayHalo, colorGrey, 4.5);
    checkPair("衬边压白图", t.colorOverlayHalo, QColor(Qt::white), 4.5);
    for (const QColor* p : {&t.colorOverlayOk, &t.colorOverlayNg, &t.colorOverlayInfo, &t.colorOverlayWarn, &t.colorOverlayEdit})
        checkPair("叠加色压衬边", *p, t.colorOverlayHalo, 4.5);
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
    checkOverlay(darkTokens());   // 20261028 ZJH P3-a：叠加色
}

TEST_CASE("主题对比度 A5a: 浅色主题每一对都过底线") {
    checkTheme(lightTokens());
    checkOverlay(lightTokens());   // 20261028 ZJH P3-a：叠加色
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

// 20261004 ZJH 用户 10-04「要变浅」：浅色主题下图像区（预览 / 运行画面格 / 设备预览）也是浅底，深色主题不变。
// 浅底要同时守住三件事：① 空视图与白面板、页面底色分得开（不然像一片空白）；② 叠加判定色 / 强调色压在留白带上
// 看得清（HALCON 写字没有底衬）；③ 图像外沿有一道描边，白底 / 背光图也看得出图到哪为止（深色主题不画）。
// 端口圆点描边原来借图像区底色，改成独立令牌后两套的值不变
TEST_CASE("10-04 图像区跟主题: 浅色是浅底、叠加色看得清、图边看得见；端口描边不变") {
    const ThemeTokens light = lightTokens();
    const ThemeTokens dark = darkTokens();
    // ① 浅底，但不是白：与面板 / 页面底色拉开
    CHECK(relativeLuminance(light.colorImageBg) > 0.6);
    CHECK(relativeLuminance(light.colorImageBg) < 0.85);
    CHECK(relativeLuminance(dark.colorImageBg) < 0.05);   // 深色主题仍是深底（值不变）
    checkPair("浅色图像区对面板", light.colorImageBg, light.colorPanel, 1.3);
    // 20261028 ZJH P3-a：原来还要求「图像区对页面底色 ≥ 1.2」。P3 起页面底色只露在区块之间的缝里（四层底色，页面最深），
    // 图像区一律装在区块面板里、区块有 ≥ 1.9 的边框，空视图挨着的是白面板（上一行守着）；页面底色加深后这一条换成「边框把图像区与页面分开」
    checkPair("区块边框对浅色图像区", light.colorBorder, light.colorImageBg, 1.7);
    // ② 叠加色压在浅色留白带上：20261028 ZJH P3-f 起叠加改用亮色 + 黑衬两遍画——亮色本身压浅底不够（亮绿 1.5），
    // 看得清靠的是黑衬（压浅色留白带要 ≥ 4.5），亮色对黑衬见 checkOverlay
    checkPair("叠加衬边压浅色图像区", light.colorOverlayHalo, light.colorImageBg, 4.5);
    // ③ 图边描边：浅色主题画、对留白带与白图都看得见；深色主题不画（透明）
    CHECK(light.colorImageEdge.alpha() == 255);
    checkPair("图边描边对浅色图像区", light.colorImageEdge, light.colorImageBg, 2.0);
    checkPair("图边描边对白图", light.colorImageEdge, QColor(Qt::white), 3.0);
    CHECK(dark.colorImageEdge.alpha() == 0);
    // 端口圆点描边：两套都把强调色圆点与卡片分开；值取原来借的图像区底色（画布上的端口视觉不变）
    CHECK(dark.colorPortStroke == QColor(QStringLiteral("#0B0D12")));
    CHECK(light.colorPortStroke == QColor(QStringLiteral("#2A2F3A")));
    for (const ThemeTokens* pT : {&light, &dark}) {
        CAPTURE(themeKindName(pT->kind));
        checkPair("端口描边对端口圆点", pT->colorPortStroke, pT->colorAccent, 3.0);
    }
    checkPair("浅色端口描边对白卡片", light.colorPortStroke, light.colorPanel, 3.0);
    // 20261004 ZJH 评审：上面 ② 量的是 HALCON 那条路（字直接写在底色上）。GL 引擎的叠加字垫一块半透明黑底衬
    // （overlayLabelBacking），标签落在留白带上时真正的底是「底衬合成到图像区底色上」——按 alpha 合成后再量，
    // 再加一条合成到白图上（亮区）。原来 alpha 170 合成到浅色底上判定色只剩 1.6:1，这几条会红
    const QColor colorChip = overlayLabelBacking();
    const auto compositeOver = [&colorChip](const QColor& colorUnder) {
        const double dA = colorChip.alphaF();   // 底衬不透明度
        const auto mix = [dA](int nTop, int nUnder) { return static_cast<int>(std::lround(nTop * dA + nUnder * (1.0 - dA))); };
        return QColor(mix(colorChip.red(), colorUnder.red()), mix(colorChip.green(), colorUnder.green()), mix(colorChip.blue(), colorUnder.blue()));
    };
    for (const QColor& colorUnder : {light.colorImageBg, QColor(Qt::white)}) {
        CAPTURE(colorUnder.name().toStdString());
        const QColor colorBack = compositeOver(colorUnder);   // 标签实际的底
        // 20261028 ZJH P3-f：标签字改取叠加亮色（原来是判定块填充色），压在底衬上更清楚，门槛提到 4.5
        checkPair("GL 标签 OK 字压底衬", light.colorOverlayOk, colorBack, 4.5);
        checkPair("GL 标签 NG 字压底衬", light.colorOverlayNg, colorBack, 4.5);
        checkPair("GL 标签参考字压底衬", light.colorOverlayInfo, colorBack, 4.5);
    }
}
