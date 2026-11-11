// 20261111 ZJH 测试侧小工具：切主题之后抓窗口像素、对当前主题令牌——「底色是不是这一套主题的面」「字和底拉不拉得开」。
// 用在界面子进程里（QApplication + offscreen）：调用前必须已经 Theme::instance().apply(...)（它装样式表与调色板；
// 子进程缺省没套全局样式表，读调色板不算证据，一律以 grab 出来的像素为准）。
// 只放 inline 函数（头文件即全部实现），不进 CMakeLists；各测试文件 #include 即用。
//
// 典型用法（见 TestAsmUi.cpp 场景 tplthemeswap / themepanels）：
//   const QImage img = quartz::test::grabWindowImage(pWin);                       // 整窗抓一次（父级画的底也算进去）
//   auto r = quartz::test::probeSurface(img, pWin, pPanel, Theme::instance().tokens());   // 这块区域的主色是不是当前主题的面
//   expect(r.bOk, "panel follows the theme", r.strDetail);
//   auto s = quartz::test::probeText(img, pWin, pLabel, Theme::instance().tokens());      // 标签：底是当前主题的面、字和底对比够
#pragma once

#include "Theme.h"   // 20261111 ZJH 主题令牌（ThemeTokens）

#include <QAbstractButton>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QLabel>
#include <QRect>
#include <QRegularExpression>
#include <QScrollArea>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <cstdlib>
#include <functional>

namespace quartz::test {

// 20261111 ZJH 抓整个顶层窗口（父级画的底、子控件都在里面）；pAny 是窗口里任意一个控件
inline QImage grabWindowImage(QWidget* pAny) {
    if (!pAny) return QImage();                  // 20261111 ZJH 没给控件：空图
    return pAny->window()->grab().toImage();     // 20261111 ZJH 整窗渲染成图（offscreen 也能渲）
}

// 20261111 ZJH 控件在它窗口里**露得出来**的那一块矩形（逻辑像素；被滚动区 / 父控件裁掉的部分不算）；看不见 / 没给 = 空矩形
inline QRect rectInWindow(QWidget* pWin, QWidget* w) {
    if (!pWin || !w || !w->isVisible()) return QRect();   // 20261111 ZJH 没有 / 藏着：不量
    const QRect rcVis = w->visibleRegion().boundingRect();   // 20261111 ZJH 没被父级裁掉的部分（控件自己的坐标）
    if (rcVis.isEmpty()) return QRect();                     // 20261111 ZJH 全被裁掉（滚出视口）：不量
    return QRect(w->mapTo(pWin, rcVis.topLeft()), rcVis.size());   // 20261111 ZJH 换到窗口坐标
}

// 20261111 ZJH 把控件滚进它所在滚动区的视口（离它最近的那个 QScrollArea；不在滚动区里就什么都不做）
inline void scrollIntoView(QWidget* w) {
    // 20261111 ZJH 往上找第一个把它装在内容里的滚动区
    for (QWidget* p = w ? w->parentWidget() : nullptr; p; p = p->parentWidget()) {
        if (auto* pScroll = qobject_cast<QScrollArea*>(p)) {   // 20261111 ZJH 找到滚动区
            if (pScroll->widget() && pScroll->widget()->isAncestorOf(w)) {   // 20261111 ZJH 它确实在这个滚动区的内容里
                pScroll->ensureWidgetVisible(w, 0, 0);   // 20261111 ZJH 滚到露出来
                return;                                  // 20261111 ZJH 只滚最近的一层
            }
        }
    }
}

// 20261111 ZJH 两色近似（每个通道差都不超过 nTol）
inline bool themeNearColor(const QColor& a, const QColor& b, int nTol) {
    // 20261111 ZJH 三通道逐个比
    return std::abs(a.red() - b.red()) <= nTol && std::abs(a.green() - b.green()) <= nTol && std::abs(a.blue() - b.blue()) <= nTol;
}

// 20261111 ZJH 亮度（ITU-R BT.601 加权，0~255）
inline int themeLuma(const QColor& c) {
    return (c.red() * 299 + c.green() * 587 + c.blue() * 114) / 1000;   // 20261111 ZJH 加权平均
}

// 20261111 ZJH 图里一块逻辑矩形的「主色」（出现最多的那个颜色 = 底色；字、边框只占少数像素）；矩形空 = 无效色
inline QColor dominantColor(const QImage& img, const QRect& rcLogical) {
    if (img.isNull() || rcLogical.isEmpty()) return QColor();   // 20261111 ZJH 没图 / 没矩形：无效色
    const qreal dDpr = img.devicePixelRatio();                  // 20261111 ZJH 设备像素比（逻辑 → 设备像素）
    // 20261111 ZJH 换成设备像素矩形、再夹进图内
    const QRect rcDev = QRect(qRound(rcLogical.x() * dDpr), qRound(rcLogical.y() * dDpr), qRound(rcLogical.width() * dDpr), qRound(rcLogical.height() * dDpr))
                            .intersected(img.rect());
    if (rcDev.isEmpty()) return QColor();   // 20261111 ZJH 夹完没了：无效色
    QHash<QRgb, int> mapCount;              // 20261111 ZJH 每种颜色出现的次数
    // 20261111 ZJH 逐行逐列数（区域最大是半个窗口，几十万像素，用例里够快）
    for (int y = rcDev.top(); y <= rcDev.bottom(); ++y) {
        for (int x = rcDev.left(); x <= rcDev.right(); ++x) ++mapCount[img.pixel(x, y) | 0xFF000000u];   // 20261111 ZJH 去掉透明度再计数
    }
    QRgb rgbBest = 0;   // 20261111 ZJH 次数最多的颜色
    int nBest = -1;     // 20261111 ZJH 它的次数
    // 20261111 ZJH 找次数最多的那个
    for (auto it = mapCount.cbegin(); it != mapCount.cend(); ++it) {
        if (it.value() > nBest) { nBest = it.value(); rgbBest = it.key(); }   // 20261111 ZJH 更多：换它
    }
    return QColor::fromRgb(rgbBest);   // 20261111 ZJH 交回主色
}

// 20261111 ZJH 颜色是不是这一套主题的一种「面」（页面底 / 面板底 / 凸起底 / 隔行底 / 凹陷底 / 图像底 / 画布底之一，容差 nTol）
inline bool isThemeSurface(const QColor& c, const quartz::ui::ThemeTokens& t, int nTol = 12) {
    if (!c.isValid()) return false;   // 20261111 ZJH 无效色：不算
    // 20261111 ZJH 与七种面逐一比（都随主题换值）
    for (const QColor& s : {t.colorBg, t.colorPanel, t.colorRaised, t.colorRowAlt, t.colorSunken, t.colorImageBg, t.colorCanvasBg}) {
        if (themeNearColor(c, s, nTol)) return true;   // 20261111 ZJH 对上一种：是
    }
    return false;   // 20261111 ZJH 一种都对不上：不是（多半是另一套主题留下的底）
}

// 20261111 ZJH 一块区域里与底色亮度差最大的那个像素的亮度差（有字就大、字和底同色系就小）
inline int maxContrast(const QImage& img, const QRect& rcLogical, const QColor& bg) {
    if (img.isNull() || rcLogical.isEmpty() || !bg.isValid()) return 0;   // 20261111 ZJH 量不了：当没对比
    const qreal dDpr = img.devicePixelRatio();   // 20261111 ZJH 设备像素比
    // 20261111 ZJH 换成设备像素矩形、夹进图内
    const QRect rcDev = QRect(qRound(rcLogical.x() * dDpr), qRound(rcLogical.y() * dDpr), qRound(rcLogical.width() * dDpr), qRound(rcLogical.height() * dDpr))
                            .intersected(img.rect());
    const int nBg = themeLuma(bg);   // 20261111 ZJH 底色亮度
    int nMax = 0;                    // 20261111 ZJH 最大亮度差
    // 20261111 ZJH 逐像素找最大差
    for (int y = rcDev.top(); y <= rcDev.bottom(); ++y) {
        for (int x = rcDev.left(); x <= rcDev.right(); ++x) nMax = std::max(nMax, std::abs(themeLuma(img.pixelColor(x, y)) - nBg));   // 20261111 ZJH 更大就记下
    }
    return nMax;   // 20261111 ZJH 交回
}

// 20261111 ZJH 一次探测的结论：过没过 + 一句实测（不过时打出来）
struct ThemeProbeResult {
    bool bOk = false;     // 20261111 ZJH 过了
    QString strDetail;    // 20261111 ZJH 实测值（主色、对比、矩形）
};

// 20261111 ZJH 控件那一块（整块矩形）的主色是不是当前主题的面；控件看不见算不过（调用方先确认它该露着）
inline ThemeProbeResult probeSurface(const QImage& img, QWidget* pWin, QWidget* w, const quartz::ui::ThemeTokens& t, int nTol = 12) {
    ThemeProbeResult r;                                // 20261111 ZJH 结论
    const QRect rc = rectInWindow(pWin, w);            // 20261111 ZJH 控件在窗口里的矩形
    const QColor c = dominantColor(img, rc);           // 20261111 ZJH 那一块的主色
    r.bOk = isThemeSurface(c, t, nTol);                // 20261111 ZJH 是当前主题的面才算过
    // 20261111 ZJH 实测：控件名、主色、矩形、当前主题的页面底 / 面板底（对照）
    r.strDetail = QStringLiteral("%1#%2 dominant=%3 rect=%4,%5 %6x%7 (bg=%8 panel=%9)")
                      .arg(w ? QString::fromLatin1(w->metaObject()->className()) : QStringLiteral("null"), w ? w->objectName() : QString(),
                           c.isValid() ? c.name() : QStringLiteral("invalid"))
                      .arg(rc.x()).arg(rc.y()).arg(rc.width()).arg(rc.height())
                      .arg(t.colorBg.name(), t.colorPanel.name());
    return r;   // 20261111 ZJH 交回
}

// 20261111 ZJH 标签 / 勾选这类带字的控件：底是当前主题的面，且字和底的亮度差至少 nMinContrast（字压在同色系底上就读不出来）
inline ThemeProbeResult probeText(const QImage& img, QWidget* pWin, QWidget* w, const quartz::ui::ThemeTokens& t, int nMinContrast = 60) {
    ThemeProbeResult r = probeSurface(img, pWin, w, t);   // 20261111 ZJH 先看底
    const QRect rc = rectInWindow(pWin, w);               // 20261111 ZJH 控件矩形
    const QColor bg = dominantColor(img, rc);             // 20261111 ZJH 底色（主色）
    const int nContrast = maxContrast(img, rc, bg);       // 20261111 ZJH 字和底最大亮度差
    r.bOk = r.bOk && nContrast >= nMinContrast;           // 20261111 ZJH 底对、字也看得清才算过
    r.strDetail += QStringLiteral(" contrast=%1").arg(nContrast);   // 20261111 ZJH 实测补上对比
    return r;   // 20261111 ZJH 交回
}

// 20261111 ZJH 一套主题的全部颜色令牌（#rrggbb 小写，比对行内样式表里烘进去的颜色用）
inline QStringList themeColorNames(const quartz::ui::ThemeTokens& t) {
    QStringList lst;   // 20261111 ZJH 交回的颜色名
    // 20261111 ZJH ThemeTokens.h 里的每一个 QColor 字段（新加令牌时这里也补上）
    for (const QColor& c : {t.colorBg, t.colorPanel, t.colorBorder, t.colorText, t.colorTextDim, t.colorPrimary, t.colorAccent, t.colorOk, t.colorNg, t.colorMissing,
                            t.colorSelected, t.colorOnAccent, t.colorNodeAcquire, t.colorNodeLocate, t.colorNodeMeasure, t.colorNodeCode, t.colorNodeJudge, t.colorNodeOther,
                            t.colorImageBg, t.colorOkText, t.colorNgText, t.colorWarnText, t.colorWarnFill, t.colorOnWarn, t.colorCanvasBg, t.colorCanvasLine, t.colorImageEdge,
                            t.colorPortStroke, t.colorScopeSolution, t.colorScopeRecipe, t.colorRaised, t.colorSunken, t.colorTextFaint, t.colorBannerInfoBg, t.colorBannerWarnBg,
                            t.colorBannerErrorBg, t.colorOverlayOk, t.colorOverlayNg, t.colorOverlayInfo, t.colorOverlayWarn, t.colorOverlayEdit, t.colorOverlayHalo, t.colorRowAlt}) {
        lst << c.name().toLower();   // 20261111 ZJH #rrggbb
    }
    return lst;   // 20261111 ZJH 交回
}

// 20261111 ZJH 控件行内样式表里烘进去的颜色有没有「只属于另一套主题」的（切主题没重设）；交回第一个这样的颜色名，没有 = 空
inline QString staleInlineColor(QWidget* w, const QStringList& lstCur, const QStringList& lstOther) {
    const QString strCss = w->styleSheet();   // 20261111 ZJH 行内样式表
    if (strCss.isEmpty()) return QString();   // 20261111 ZJH 没有：不会残留
    static const QRegularExpression s_reHex(QStringLiteral("#[0-9A-Fa-f]{6}\\b"));   // 20261111 ZJH #rrggbb
    // 20261111 ZJH 逐个颜色看：另一套有、这一套没有 = 残留
    for (auto it = s_reHex.globalMatch(strCss); it.hasNext();) {
        const QString strHex = it.next().captured(0).toLower();   // 20261111 ZJH 这一个颜色
        if (lstOther.contains(strHex) && !lstCur.contains(strHex)) return strHex;   // 20261111 ZJH 只属于另一套
    }
    return QString();   // 20261111 ZJH 都对得上
}

// 20261111 ZJH 整块面板扫一遍「残留」：pRoot 和它露着的每个子控件——行内样式表里烘着只属于另一套主题的颜色 = 残留（不看像素）；
// 露出部分至少 nMinSide × nMinSide 的各取主色：
// 主色是**另一套**主题的面、又不是当前主题的面 = 残留（切主题没跟上）；带字的 QLabel / QAbstractButton 压在当前主题的面上时，
// 字和底的亮度差至少 nMinContrast。fnSkip 返回真的控件连同子孙都不扫（图像视图、图表这类画内容的区域）。
// tOther 传另一套令牌（darkTokens() / lightTokens()）。bOk 全过；strDetail 列出每一处不过（最多 nMaxReport 条）与扫了几个
inline ThemeProbeResult scanStale(const QImage& img, QWidget* pWin, QWidget* pRoot, const quartz::ui::ThemeTokens& tCur, const quartz::ui::ThemeTokens& tOther,
                                  const std::function<bool(QWidget*)>& fnSkip = {}, int nMinSide = 6, int nMinContrast = 40, int nMaxReport = 8) {
    ThemeProbeResult r;   // 20261111 ZJH 结论
    r.bOk = true;         // 20261111 ZJH 先当全过，发现一处就翻
    int nScanned = 0;     // 20261111 ZJH 扫了几个控件
    int nBad = 0;         // 20261111 ZJH 不过几处
    if (!pRoot || !pRoot->isVisible()) {   // 20261111 ZJH 根都没露：调用方摆错了，算不过
        r.bOk = false;
        r.strDetail = QStringLiteral("root not visible");
        return r;   // 20261111 ZJH 交回
    }
    const QStringList lstCurColors = themeColorNames(tCur);       // 20261111 ZJH 这一套的全部颜色
    const QStringList lstOtherColors = themeColorNames(tOther);   // 20261111 ZJH 另一套的全部颜色
    // 20261111 ZJH 深度优先：先根后子（跳过的整枝不进）
    std::function<void(QWidget*)> fnVisit = [&](QWidget* w) {
        if (!w->isVisible() || (fnSkip && fnSkip(w))) return;   // 20261111 ZJH 藏着 / 要跳过：整枝不扫
        // 20261111 ZJH 行内样式表烘着另一套主题的颜色（字色、底色、边框都算）：不看像素也知道没跟上
        if (const QString strHex = staleInlineColor(w, lstCurColors, lstOtherColors); !strHex.isEmpty()) {
            r.bOk = false;   // 20261111 ZJH 不过
            // 20261111 ZJH 记下（最多 nMaxReport 条）
            if (++nBad <= nMaxReport)
                r.strDetail += QStringLiteral("[%1#%2 stale inline %3] ").arg(QString::fromLatin1(w->metaObject()->className()), w->objectName(), strHex);
        }
        const QRect rc = rectInWindow(pWin, w);                    // 20261111 ZJH 露出来的那一块
        if (rc.width() >= nMinSide && rc.height() >= nMinSide) {   // 20261111 ZJH 够大才扫（细线、角标不算）
            ++nScanned;                                            // 20261111 ZJH 记一个
            const QColor c = dominantColor(img, rc);               // 20261111 ZJH 主色
            const bool bCur = isThemeSurface(c, tCur, 6);          // 20261111 ZJH 是当前主题的面
            QString strWhy;                                        // 20261111 ZJH 不过的原因（空 = 过）
            if (!bCur && isThemeSurface(c, tOther, 6)) strWhy = QStringLiteral("stale surface");   // 20261111 ZJH 另一套主题的面 = 残留
            // 20261111 ZJH 带字的标签 / 按钮：压在当前主题的面上时字要看得清
            const auto* pLabel = qobject_cast<QLabel*>(w);
            const auto* pButton = qobject_cast<QAbstractButton*>(w);
            const bool bHasText = (pLabel && !pLabel->text().trimmed().isEmpty()) || (pButton && !pButton->text().trimmed().isEmpty());
            if (strWhy.isEmpty() && bCur && bHasText) {             // 20261111 ZJH 有字、底是当前主题的面
                const int nContrast = maxContrast(img, rc, c);       // 20261111 ZJH 字和底的最大亮度差
                if (nContrast < nMinContrast) strWhy = QStringLiteral("low contrast %1").arg(nContrast);   // 20261111 ZJH 字读不出来
            }
            if (!strWhy.isEmpty()) {                                // 20261111 ZJH 这一处不过
                r.bOk = false;
                // 20261111 ZJH 记下：类名#对象名、原因、主色（最多 nMaxReport 条，免得刷屏）
                if (++nBad <= nMaxReport)
                    r.strDetail += QStringLiteral("[%1#%2 %3 dominant=%4] ").arg(QString::fromLatin1(w->metaObject()->className()), w->objectName(), strWhy, c.name());
            }
        }
        // 20261111 ZJH 往下扫直接子控件
        for (QObject* pObj : w->children()) {
            if (auto* pChild = qobject_cast<QWidget*>(pObj); pChild && !pChild->isWindow()) fnVisit(pChild);   // 20261111 ZJH 子窗口（弹窗）不算这块面板
        }
    };
    fnVisit(pRoot);   // 20261111 ZJH 从根开始
    r.strDetail += QStringLiteral("scanned=%1 bad=%2").arg(nScanned).arg(nBad);   // 20261111 ZJH 汇总
    return r;   // 20261111 ZJH 交回
}

// 20261111 ZJH 诊断：从 pLeaf 往上到 pStop（含）逐层列出「谁在自己填底、调色板 Window 是什么、是不是钉住的」，二分残留用
inline QString describeThemeChain(QWidget* pLeaf, QWidget* pStop) {
    QString str;   // 20261111 ZJH 拼出来的多行
    // 20261111 ZJH 一层一层往上走，到 pStop 或顶层为止
    for (QWidget* w = pLeaf; w; w = w->parentWidget()) {
        // 20261111 ZJH 类名#对象名、自动填底、样式表画底、Window 角色被钉住没有、Window 色
        const QPalette pal = w->palette();   // 20261111 ZJH 此刻的调色板（三组都看）
        // 20261111 ZJH 类名#对象名、自动填底、样式表画底、样式表接管、调色板钉没钉（Active / Inactive 组的 Window 位）、两组的 Window 色、露没露
        str += QStringLiteral("  %1#%2 autoFill=%3 styledBg=%4 ssheet=%5 setPal=%6 winSet=%7/%8 win=%9/%10 vis=%11\n")
                   .arg(QString::fromLatin1(w->metaObject()->className()), w->objectName())
                   .arg(w->autoFillBackground() ? 1 : 0)
                   .arg(w->testAttribute(Qt::WA_StyledBackground) ? 1 : 0)
                   .arg(w->testAttribute(Qt::WA_StyleSheet) ? 1 : 0)
                   .arg(w->testAttribute(Qt::WA_SetPalette) ? 1 : 0)
                   .arg(pal.isBrushSet(QPalette::Active, QPalette::Window) ? 1 : 0)
                   .arg(pal.isBrushSet(QPalette::Inactive, QPalette::Window) ? 1 : 0)
                   .arg(pal.color(QPalette::Active, QPalette::Window).name(QColor::HexArgb))
                   .arg(pal.color(QPalette::Inactive, QPalette::Window).name(QColor::HexArgb))
                   .arg(w->isVisible() ? 1 : 0);
        if (w == pStop) break;   // 20261111 ZJH 到顶了
    }
    return str;   // 20261111 ZJH 交回
}

}  // namespace quartz::test
