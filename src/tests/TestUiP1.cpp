// 20261022 ZJH 界面 P1（审核 docs/界面审核-2026-10-22.md）：能离开 QApplication 测的那部分——
// 样式表与字体（P1-a）、样式表选择器写法的源码扫描。界面控件本身（顶栏、右栏页签……）进程里起不了 QWidget，靠实机截图验收
#include <doctest/doctest.h>

#include "LayoutSet.h"     // 20261022 ZJH q3InspectionFactoryLayout（P1 之前的检测出厂）
#include "ScreenLayout.h"  // 20261022 ZJH PanelId、出厂布局
#include "Theme.h"
#include "UiCatalog.h"     // 20261022 ZJH uiDefaultProps
#include "UiDoc.h"         // 20261022 ZJH 画面文档、uiSideTabsPages、adaptUiDocToSolution

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

using namespace quartz::ui;

namespace {

// 20261022 ZJH 仓库里 src/09界面 的绝对路径（recipes 的上一级就是仓库根）
QString uiSourceDir() {
    return QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES) + QStringLiteral("/../src/09界面")).absolutePath();
}

// 20261022 ZJH 取样式表里某个选择器后面那一段 { … } 的内容（找不到返回空）
QString ruleBody(const QString& strQss, const QString& strSelector) {
    const qsizetype nSel = strQss.indexOf(strSelector + QStringLiteral(" {"));   // 20261022 ZJH 选择器 + 空格 + 左花括号（buildStyleSheet 的统一写法）
    if (nSel < 0) return {};                                                     // 20261022 ZJH 没有这条规则
    const qsizetype nOpen = strQss.indexOf(QLatin1Char('{'), nSel);              // 20261022 ZJH 规则体开头
    const qsizetype nClose = strQss.indexOf(QLatin1Char('}'), nOpen);            // 20261022 ZJH 规则体结尾（规则体里没有嵌套花括号）
    return strQss.mid(nOpen + 1, nClose - nOpen - 1);                            // 20261022 ZJH 只要花括号之间
}

}  // namespace

// 20261022 ZJH 审核 V1：样式表里的字号会压过控件自己 setFont 的字号——基底规则一写 font-size，全程序的大数、标题、
// 设计器「字号」属性都被打回正文字号。基底规则只许管底色与文字色，正文字体走应用字体
TEST_CASE("UIP1-theme-font: the base QWidget rule carries no font, the app font carries family and size") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {   // 20261022 ZJH 深浅两套都查
        const QString strQss = Theme::buildStyleSheet(t);
        const QString strBase = ruleBody(strQss, QStringLiteral("QWidget"));
        REQUIRE_FALSE(strBase.isEmpty());                                     // 20261022 ZJH 基底规则还在（文字色）
        // 20261028 ZJH P3-a（审核 V5）：页面底色从基底规则挪到窗口级（QMainWindow, QDialog），基底只剩文字色——见 TestTheme「P3-a 样式表」
        CHECK(ruleBody(strQss, QStringLiteral("QMainWindow, QDialog")).contains(QStringLiteral("background-color")));
        CHECK_FALSE(strBase.contains(QStringLiteral("font-size")));           // 20261022 ZJH 不写字号
        CHECK_FALSE(strBase.contains(QStringLiteral("font-family")));         // 20261022 ZJH 不写字族
        const QFont f = Theme::appFont(t);
        CHECK(f.pointSize() == t.nFontPt);                                    // 20261022 ZJH 正文字号来自令牌
        CHECK(f.family() == t.strFontFamily);                                 // 20261022 ZJH 字族来自令牌
    }
}

namespace {

// 20261022 ZJH 视图里有没有某种控件
bool viewHas(const UiView& v, const char* szKind) {
    for (const UiWidget& w : v.vecWidgets) {
        if (w.strKind == QLatin1String(szKind)) return true;   // 20261022 ZJH 有
    }
    return false;   // 20261022 ZJH 没有
}

}  // namespace

// 20261022 ZJH 审核 C-7 / C-6（P1-b）：出厂操作员画面原来报警与历史都不上屏——右栏下改成页签（模板 / 历史 / 报警），判定块与检查项不动
TEST_CASE("UIP1-factory-side-tabs: the inspection factory puts a side-tab panel where the template status was; assembly does not") {
    const UiDoc doc;   // 20261022 ZJH 缺省 = 检测出厂
    REQUIRE(doc.vecViews.size() >= 2);
    for (const UiView& v : doc.vecViews) {   // 20261022 ZJH 操作员 / 工程师两个视图都换了
        CHECK(viewHas(v, PanelId::kSideTabs));
        CHECK_FALSE(viewHas(v, PanelId::kTplStatus));   // 20261022 ZJH 模板状态不再单独摆（进页签第一页）
        CHECK(viewHas(v, PanelId::kVerdict));           // 20261022 ZJH 判定块照旧
        CHECK(viewHas(v, PanelId::kChecks));            // 20261022 ZJH 检查项照旧
        // 20261109 ZJH CPK 统计 P1：过程能力表出厂不单独摆，进页签最后一页
        CHECK(uiSideTabsPages(v) == QStringList{QLatin1String(PanelId::kTplStatus), QLatin1String(PanelId::kHistory), QLatin1String(PanelId::kAlarm), QLatin1String(PanelId::kCpk)});
        CHECK_FALSE(viewHas(v, PanelId::kCpk));   // 20261109 ZJH 出厂视图里没单独摆它
    }
    // 20261022 ZJH 页签占的就是原来模板状态那一格（右栏下，3 列 × 2 行）
    const ScreenLayout q3 = q3InspectionFactoryLayout();
    const ScreenLayout now = ScreenLayout::defaultLayout();
    const PanelPlacement* pOld = q3.find(QLatin1String(PanelId::kTplStatus));
    const PanelPlacement* pNew = now.find(QLatin1String(PanelId::kSideTabs));
    REQUIRE(pOld);
    REQUIRE(pNew);
    CHECK(pOld->bVisible);
    CHECK(pNew->bVisible);
    CHECK((pOld->nCol == pNew->nCol && pOld->nRow == pNew->nRow && pOld->nColSpan == pNew->nColSpan && pOld->nRowSpan == pNew->nRowSpan));
    // 20261022 ZJH 装配出厂：装配看板占满右栏，没有页签
    // 20261102 ZJH 第 1 刀 A9：改了——装配出厂也有右栏页签（看板让出下 2 行），检查项没单独摆，也收进页签
    const UiDoc docAsm = UiDoc::factoryDoc(true);
    for (const UiView& v : docAsm.vecViews) {
        CHECK(viewHas(v, PanelId::kSideTabs));
        CHECK(viewHas(v, PanelId::kAsmBoard));
        CHECK_FALSE(viewHas(v, PanelId::kChecks));
        // 20261109 ZJH CPK 统计 P1：过程能力表排在检查项后面（最后一页）
        CHECK(uiSideTabsPages(v) == QStringList{QLatin1String(PanelId::kTplStatus), QLatin1String(PanelId::kHistory), QLatin1String(PanelId::kAlarm),
                                                QLatin1String(PanelId::kChecks), QLatin1String(PanelId::kCpk)});
    }
}

// 20261022 ZJH 页签只收这个视图没单独摆的那几块（一块内建面板同一时刻只在一处）
TEST_CASE("UIP1-side-tab-pages: panels placed on their own stay out of the side tabs, in a fixed order") {
    UiView v;   // 20261022 ZJH 一个视图：右栏页签 + 单独摆的报警
    v.vecWidgets << UiWidget{QLatin1String(PanelId::kSideTabs), QLatin1String(PanelId::kSideTabs), QRect(900, 600, 300, 200), {}}
                 << UiWidget{QLatin1String(PanelId::kAlarm), QLatin1String(PanelId::kAlarm), QRect(0, 600, 300, 200), {}};
    // 20261102 ZJH 第 1 刀 A9：检查项也是候选（排最后）——这个视图没单独摆它，也收进来
    // 20261109 ZJH CPK 统计 P1：过程能力表也是候选（排最后）
    CHECK(uiSideTabsPages(v) == QStringList{QLatin1String(PanelId::kTplStatus), QLatin1String(PanelId::kHistory), QLatin1String(PanelId::kChecks), QLatin1String(PanelId::kCpk)});
    v.vecWidgets << UiWidget{QLatin1String(PanelId::kTplStatus), QLatin1String(PanelId::kTplStatus), QRect(300, 600, 300, 200), {}}
                 << UiWidget{QLatin1String(PanelId::kHistory), QLatin1String(PanelId::kHistory), QRect(600, 600, 300, 200), {}}
                 << UiWidget{QLatin1String(PanelId::kChecks), QLatin1String(PanelId::kChecks), QRect(900, 0, 300, 400), {}};
    CHECK(uiSideTabsPages(v) == QStringList{QLatin1String(PanelId::kCpk)});   // 20261109 ZJH 四块单独摆了：页签只剩没单独摆的 CPK
    v.vecWidgets << UiWidget{QLatin1String(PanelId::kCpk), QLatin1String(PanelId::kCpk), QRect(0, 0, 400, 300), {}};
    CHECK(uiSideTabsPages(v).isEmpty());   // 20261022 ZJH 五块都单独摆了：页签一页都没有（20261109 ZJH 加 CPK）
}

// 20261022 ZJH 升级：P1 之前没动过「界面」的现场（存下来的是旧出厂：单独一块模板状态）自动换成带页签的出厂；人改过的原样
TEST_CASE("UIP1-migrate-untouched-factory: an untouched pre-P1 factory view becomes the new factory, an edited one is left alone") {
    UiDoc doc;   // 20261022 ZJH 造一份「升级前」的文档：两个视图都是旧出厂
    const UiView vOld = uiViewFromLegacy(q3InspectionFactoryLayout(), QStringLiteral("view1"), QStringLiteral("操作员画面"));
    doc.vecViews[0].vecWidgets = vOld.vecWidgets;
    doc.vecViews[1].vecWidgets = vOld.vecWidgets;
    UiWidget wLabel;   // 20261022 ZJH 第二个视图被人加了一个标签：算改过
    wLabel.strId = QStringLiteral("label#1");
    wLabel.strKind = QStringLiteral("label");
    wLabel.rc = QRect(10, 10, 100, 30);
    wLabel.mapProps = uiDefaultProps(QStringLiteral("label"));
    doc.vecViews[1].vecWidgets << wLabel;
    REQUIRE_FALSE(viewHas(doc.vecViews[0], PanelId::kSideTabs));
    const UiDoc out = adaptUiDocToSolution(doc, false);   // 20261022 ZJH 检测方案
    CHECK(viewHas(out.vecViews[0], PanelId::kSideTabs));            // 20261022 ZJH 没动过的：换成新出厂
    CHECK_FALSE(viewHas(out.vecViews[0], PanelId::kTplStatus));
    // 20261104 ZJH P4：存过的老布局左栏照旧——换成的是带左栏的那一代检测出厂（不是没有左栏的新出厂）
    CHECK(out.vecViews[0].vecWidgets == uiViewFromLegacy(ScreenLayout::railFactoryLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets);
    CHECK(out.vecViews[1].vecWidgets == doc.vecViews[1].vecWidgets);   // 20261022 ZJH 改过的：原样
    const UiDoc outAsm = adaptUiDocToSolution(doc, true);   // 20261022 ZJH 装配方案：没动过的换成装配出厂
    CHECK(viewHas(outAsm.vecViews[0], PanelId::kAsmBoard));
    CHECK(viewHas(outAsm.vecViews[0], PanelId::kSideTabs));   // 20261102 ZJH 第 1 刀 A9：装配出厂也带页签了（原来没有）
}

// 20261022 ZJH 审核 V8（P1-e）：样式表里的红 / 琥珀取主题令牌——通讯页校验框原来写死 Bootstrap 的 #d9534f / #d29922；
// 顺带兜住「加了占位没补 .arg」（生成出来的样式表里不许残留 %n）
TEST_CASE("UIP1-theme-status-colors: the stylesheet takes its red and amber from the tokens and leaves no placeholder behind") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {   // 20261022 ZJH 深浅两套都查
        const QString strQss = Theme::buildStyleSheet(t);
        CHECK_FALSE(strQss.contains(QStringLiteral("#d9534f"), Qt::CaseInsensitive));   // 20261022 ZJH 写死的红没了
        CHECK_FALSE(strQss.contains(QStringLiteral("#d29922"), Qt::CaseInsensitive));   // 20261022 ZJH 写死的琥珀没了
        CHECK(ruleBody(strQss, QStringLiteral("QCheckBox[commLevel=\"error\"]::indicator")).contains(t.colorNgText.name()));       // 20261022 ZJH 错误框 = NG 文字色
        CHECK(ruleBody(strQss, QStringLiteral("QCheckBox[commLevel=\"warning\"]::indicator")).contains(t.colorWarnText.name()));   // 20261022 ZJH 警告框 = 警示文字色
        CHECK_FALSE(QRegularExpression(QStringLiteral("%\\d")).match(strQss).hasMatch());   // 20261022 ZJH 没有残留的 %n
    }
    // 20261022 ZJH 选中改蓝：不再与警示的琥珀撞色（原来两者对比 1.04）
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CHECK(t.colorSelected != t.colorWarnText);
        CHECK(t.colorSelected.blue() > t.colorSelected.red());   // 20261022 ZJH 蓝色系
    }
}

// 20261022 ZJH 审核 V2：样式表的类型选择器按**带命名空间**的类名匹配（quartz::ui::NumericPanel，写作 quartz--ui--NumericPanel），
// 裸类名「NumericPanel { … }」永远不命中——数值控件的底板因此从没画出来过。扫界面源码里的字符串字面量，
// 凡是带花括号（像样式表规则）的，不许拿本仓库界面类的裸类名当选择器；要选中自己用对象名（#xxx）
TEST_CASE("UIP1-qss-selectors: stylesheet rules never use a bare class name of our own namespaced widgets") {
    const QString strDir = uiSourceDir();
    REQUIRE(QDir(strDir).exists());
    // 20261022 ZJH ① 收集界面头文件里声明的类名（这些都在 quartz::ui 等命名空间里）
    QSet<QString> setClasses;
    const QRegularExpression reClass(QStringLiteral(R"re(\bclass\s+(?:QUARTZ_\w+\s+)?(\w+)\s*(?:final\s*)?:\s*public\b)re"));
    QDirIterator itH(strDir, {QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);
    while (itH.hasNext()) {
        QFile f(itH.next());
        if (!f.open(QIODevice::ReadOnly)) continue;   // 20261022 ZJH 读不了的跳过（不会发生）
        const QString strSrc = QString::fromUtf8(f.readAll());
        for (auto m = reClass.globalMatch(strSrc); m.hasNext();) setClasses.insert(m.next().captured(1));
    }
    REQUIRE(setClasses.contains(QStringLiteral("NumericPanel")));   // 20261022 ZJH 扫到了（路径与正则都对）
    // 20261022 ZJH ② 扫源码里的普通字符串字面量：带「{」的当样式表规则，看有没有「裸类名 + { / : / # / . / [ / ,」
    const QRegularExpression reLiteral(QStringLiteral(R"re("((?:[^"\\\n]|\\.)*)")re"));
    QStringList lstBad;   // 20261022 ZJH 违规处：文件:行 文字
    QDirIterator itC(strDir, {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);
    while (itC.hasNext()) {
        const QString strPath = itC.next();
        QFile f(strPath);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QStringList lstLines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        for (int i = 0; i < lstLines.size(); ++i) {   // 20261022 ZJH 逐行（样式表规则的选择器与左花括号在同一个字面量里）
            for (auto m = reLiteral.globalMatch(lstLines[i]); m.hasNext();) {
                const QString strLit = m.next().captured(1);
                if (!strLit.contains(QLatin1Char('{'))) continue;   // 20261022 ZJH 不像样式表规则
                for (const QString& strClass : setClasses) {
                    const QRegularExpression reSel(QStringLiteral(R"re((?<![\w\-#.])%1\s*[{:#.\[,])re").arg(strClass));
                    if (reSel.match(strLit).hasMatch()) lstBad << QStringLiteral("%1:%2 %3").arg(QFileInfo(strPath).fileName()).arg(i + 1).arg(strLit);
                }
            }
        }
    }
    INFO(lstBad.join(QStringLiteral("\n")).toStdString());
    CHECK(lstBad.isEmpty());
}

// 20261102 ZJH 第 1 刀 A9：升级——11-02 之前没动过「界面」的装配现场（存下来的是看板占满右栏、没有页签的旧装配出厂）自动换成新装配出厂；
// 检测方案照旧换成检测出厂；人改过的原样
TEST_CASE("Cut 1 A9 adapt: an untouched pre-11-02 assembly factory view is upgraded to the new one with side tabs") {
    UiDoc oldAsm = UiDoc::factoryDoc(true);   // 20261102 ZJH 先拿新的装配出厂，再把视图换成旧样子
    for (UiView& v : oldAsm.vecViews) v.vecWidgets = uiViewFromLegacy(p1AssemblyFactoryLayout(), v.strId, v.strName).vecWidgets;
    REQUIRE_FALSE(viewHas(oldAsm.vecViews.at(0), PanelId::kSideTabs));   // 20261102 ZJH 旧样子：没有页签
    const UiDoc up = adaptUiDocToSolution(oldAsm, true);
    CHECK(viewHas(up.vecViews.at(0), PanelId::kSideTabs));                 // 20261102 ZJH 换成新装配出厂
    CHECK(up.vecViews.at(0).vecWidgets == UiDoc::factoryDoc(true).vecViews.at(0).vecWidgets);
    const UiDoc toInsp = adaptUiDocToSolution(oldAsm, false);             // 20261102 ZJH 方案里装配工位没了：换成检测出厂
    // 20261104 ZJH P4：存过的老布局属于带左栏那一代——换成带左栏的检测出厂（左栏照旧），不是没有左栏的新出厂
    CHECK(toInsp.vecViews.at(0).vecWidgets == uiViewFromLegacy(ScreenLayout::railFactoryLayout(), QStringLiteral("t"), QStringLiteral("t")).vecWidgets);
}
