#include "Theme.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-a：buttonToneName（语气 → 样式表属性值）
#include "QuartzStyle.h"  // 20261028 ZJH P3-d：indicatorColorsFor
#include "ThemedWidgets.h"   // 20261028 ZJH P3 部件：InlineBanner::levelName
#include "UiMetrics.h"       // 20261028 ZJH P3-z：readingFontFamilyCss
#include <doctest/doctest.h>
#include <QSettings>
#include <QTemporaryDir>

using namespace quartz::ui;

namespace {
// 20260907 ZJH T5 终审 m6（D9）：提到文件级 static——局部 QTemporaryDir 在 TEST_CASE 函数体结束时就会把目录
// 从磁盘删掉，但下面 QSettings::setPath(IniFormat, UserScope, ...) 登记的自定义路径是进程级、按 (format,scope)
// 二元组生效、与 org/app 无关，且 Qt 没有提供"取消登记"的 API——只要还有任何测试之后显式用 IniFormat 构造
// QSettings，就会被指向这个已经从磁盘删掉的目录。文件级 static 让目录活到整个测试进程退出，彻底消掉"全局
// path 指向已析构临时目录"这个隐患；本文件测试用例末尾另外把 setDefaultFormat/setSettingsScope 都还原成
// 生产值，两条防线不重复但互补（一条管"路径还有效"，一条管"默认值不再指向它"）
static QTemporaryDir s_tmpThemeDir;
}   // namespace

TEST_CASE("两套令牌完整且互不相同") {
    const ThemeTokens d = darkTokens();
    const ThemeTokens l = lightTokens();
    CHECK(d.kind == ThemeKind::Dark);
    CHECK(l.kind == ThemeKind::Light);
    for (const ThemeTokens* t : {&d, &l}) {
        CHECK(t->colorBg.isValid()); CHECK(t->colorPanel.isValid()); CHECK(t->colorBorder.isValid());
        CHECK(t->colorText.isValid()); CHECK(t->colorTextDim.isValid());
        CHECK(t->colorPrimary.isValid()); CHECK(t->colorAccent.isValid());
        CHECK(t->colorOk.isValid()); CHECK(t->colorNg.isValid()); CHECK(t->colorMissing.isValid()); CHECK(t->colorSelected.isValid());
        CHECK(t->colorNodeAcquire.isValid()); CHECK(t->colorNodeLocate.isValid()); CHECK(t->colorNodeMeasure.isValid());
        CHECK(t->colorNodeCode.isValid()); CHECK(t->colorNodeJudge.isValid()); CHECK(t->colorNodeOther.isValid());
        // 20261004 ZJH 图像区底色 / 图边描边 / 端口描边 / 画布两令牌也要有值（图边描边深色主题是透明，透明也算有值）
        CHECK(t->colorImageBg.isValid()); CHECK(t->colorImageEdge.isValid()); CHECK(t->colorPortStroke.isValid());
        CHECK(t->colorCanvasBg.isValid()); CHECK(t->colorCanvasLine.isValid());
        CHECK(t->nVerdictFontPt >= 72);   // 架构 §10：判定块字号下限
    }
    CHECK(d.colorBg != l.colorBg);
    CHECK(d.colorText != l.colorText);
    CHECK(d.colorPrimary == l.colorPrimary);   // 主色两套同值（设计 §4）
    // 20260907 ZJH U1-b Task 2：colorOnAccent（彩底之上的文字色）两套都是纯白，收拢 QTabBar/表格选中行与
    // VerdictBlock/RailBar 告警行原来各自写的 Qt::white 字面量
    CHECK(darkTokens().colorOnAccent.isValid()); CHECK(lightTokens().colorOnAccent == QColor(QStringLiteral("#FFFFFF")));
    // 20260906 ZJH 深色底必须真的暗、浅色底必须真的亮：靠亮度而不是靠名字
    CHECK(d.colorBg.lightness() < 80);
    CHECK(l.colorBg.lightness() > 200);
}

TEST_CASE("QSS 生成包含全部关键颜色且深浅不同") {
    const QString strDark = Theme::buildStyleSheet(darkTokens());
    const QString strLight = Theme::buildStyleSheet(lightTokens());
    CHECK(strDark.size() > 500);
    CHECK(strDark != strLight);
    for (const QColor& c : {darkTokens().colorBg, darkTokens().colorPanel, darkTokens().colorPrimary, darkTokens().colorAccent, darkTokens().colorText})
        CHECK(strDark.contains(c.name(), Qt::CaseInsensitive));
    CHECK(strDark.contains(QStringLiteral("QTabWidget")));
    CHECK(strDark.contains(QStringLiteral("QPushButton")));
    CHECK(strDark.contains(QStringLiteral("QTableWidget")));
    CHECK(strDark.contains(QStringLiteral("QTreeWidget")));
    // 20260907 ZJH 终审 Ruling 23：交替行底色必须真的出现在 QSS 里。只设 QPalette::AlternateBase 不够——
    // 被样式表接管 background-color 的表不会回落到调色板，浅色主题下隔行底色会变近黑、文字读不出来。
    // 钉住这条属性存在，防止以后重排 QSS 段落时把它整行删掉又没人发现（回归只在肉眼截图上才看得见）
    CHECK(strDark.contains(QStringLiteral("alternate-background-color")));
}

TEST_CASE("主题名往返与非法名") {
    ThemeKind k = ThemeKind::Dark;
    CHECK(themeKindFromName(QStringLiteral("light"), &k)); CHECK(k == ThemeKind::Light);
    CHECK(themeKindFromName(QStringLiteral("DARK"), &k));  CHECK(k == ThemeKind::Dark);
    CHECK_FALSE(themeKindFromName(QStringLiteral("blue"), &k));
    CHECK(QString::fromLatin1(themeKindName(ThemeKind::Light)) == QStringLiteral("light"));
}

TEST_CASE("apply 与 toggle 记进设置，applyFromSettings 读回") {
    // 20260906 ZJH 换到临时作用域：测试绝不能改用户的 Quartz/Quartz 设置
    // 20260907 ZJH T5 终审 m6（D9）：QTemporaryDir 改用文件级 static s_tmpThemeDir（声明处注释）
    QSettings::setDefaultFormat(QSettings::IniFormat);
    REQUIRE(s_tmpThemeDir.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpThemeDir.path());
    Theme::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("ThemeTest"));
    // 20260907 ZJH 终审修复波轮 2（简报项 8）：原来的手动还原两行只在函数正常走到末尾时才执行——中间任何一条
    // REQUIRE/CHECK 失败（doctest 用异常展开当前用例）都会跳过它们，让进程级 QSettings 默认格式/Theme 作用域
    // 卡在本用例的测试专用值上，污染同进程后面的测试。改成局部 RAII 守卫：不论函数体正常走完还是异常提前
    // 展开，析构都会跑，风险方向不变（仍不是"写坏开发机真实设置"，那个方向由 s_tmpThemeDir 的路径隔离挡住了；
    // 而是"后面的测试以为自己在测生产作用域，其实测的是一个没清理过的残留作用域"），但覆盖的路径更全
    struct SettingsRestore {
        ~SettingsRestore() {
            QSettings::setDefaultFormat(QSettings::NativeFormat);
            Theme::setSettingsScope(QStringLiteral("Quartz"), QStringLiteral("Quartz"));
        }
    } guard;
    Theme& theme = Theme::instance();
    theme.apply(ThemeKind::Light);
    CHECK(theme.current() == ThemeKind::Light);
    theme.toggle();
    CHECK(theme.current() == ThemeKind::Dark);
    theme.apply(ThemeKind::Light);
    theme.applyFromSettings();                 // 上一次 apply 记的是 light
    CHECK(theme.current() == ThemeKind::Light);
    theme.apply(ThemeKind::Dark);              // 收尾恢复缺省，别影响同进程后续用例
}

// 20261020 ZJH Q15b 评审 B-M11：通讯页参数的单项校验着色——编辑框红 / 琥珀边框、勾选框落在 ::indicator（没有文字，字色不起作用）；两套主题都有
TEST_CASE("Q15b review theme: comm parameter levels colour the editors' borders and the checkbox indicator in both themes") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        const QString strQss = Theme::buildStyleSheet(t);
        CHECK(strQss.contains(QStringLiteral("QLineEdit[commLevel=\"error\"]")));
        CHECK(strQss.contains(QStringLiteral("QSpinBox[commLevel=\"warning\"]")));
        CHECK(strQss.contains(QStringLiteral("QComboBox[commLevel=\"error\"]")));
        CHECK(strQss.contains(QStringLiteral("QCheckBox[commLevel=\"error\"]::indicator")));
        CHECK(strQss.contains(QStringLiteral("QCheckBox[commLevel=\"warning\"]::indicator")));
        // 20261022 ZJH 界面 P1-e：红 / 琥珀框改取主题令牌（原来写死 #d9534f / #d29922，见 TestUiP1.cpp 的 UIP1-theme-status-colors）
        CHECK(strQss.contains(QStringLiteral("solid %1;").arg(t.colorNgText.name())));
        CHECK(strQss.contains(QStringLiteral("solid %1;").arg(t.colorWarnText.name())));
    }
}

// ============================================================================
// 20261028 ZJH P3-a 令牌底座（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §1）
// ============================================================================

namespace {

// 20261028 ZJH 取样式表里「选择器 + 空格 + {」后面那一段规则体（找不到返回空），同 TestUiP1 的写法
QString p3RuleBody(const QString& strQss, const QString& strSelector) {
    // 20261028 ZJH 统一写法：选择器后一个空格再左花括号；而且要是**整条选择器**——前一个字符是串首或上一条的右花括号
    // （「QLabel, …, QGroupBox {」里也有「QGroupBox {」，不这么判会认错规则）
    qsizetype nSel = strQss.indexOf(strSelector + QStringLiteral(" {"));
    while (nSel > 0 && strQss.at(nSel - 1) != QLatin1Char('}')) nSel = strQss.indexOf(strSelector + QStringLiteral(" {"), nSel + 1);
    if (nSel < 0) return {};                                                     // 20261028 ZJH 没有这条规则
    const qsizetype nOpen = strQss.indexOf(QLatin1Char('{'), nSel);              // 20261028 ZJH 规则体开头
    const qsizetype nClose = strQss.indexOf(QLatin1Char('}'), nOpen);            // 20261028 ZJH 规则体结尾（规则体里没有嵌套）
    return strQss.mid(nOpen + 1, nClose - nOpen - 1);                            // 20261028 ZJH 只要花括号之间
}

// 20261028 ZJH 相对亮度（只比大小用，不必是 WCAG 精确值）
double p3Luma(const QColor& c) { return 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF(); }

}   // namespace

TEST_CASE("P3-a 令牌: 四层底色、禁用字、横幅、叠加、刻度两套齐全且叠加色两套同值") {
    const ThemeTokens d = darkTokens();
    const ThemeTokens l = lightTokens();
    for (const ThemeTokens* t : {&d, &l}) {
        CAPTURE(themeKindName(t->kind));
        // 20261028 ZJH 新颜色令牌都要有值
        for (const QColor* p : {&t->colorRaised, &t->colorSunken, &t->colorTextFaint,
                                &t->colorBannerInfoBg, &t->colorBannerWarnBg, &t->colorBannerErrorBg,
                                &t->colorOverlayOk, &t->colorOverlayNg, &t->colorOverlayInfo, &t->colorOverlayWarn,
                                &t->colorOverlayEdit, &t->colorOverlayHalo})
            CHECK(p->isValid());
        // 20261028 ZJH 刻度：圆角三档递增；间距 4 / 8 / 12 / 16 / 24；区块缝 = 第二档；标题条 28
        CHECK(t->nRadiusSm < t->nRadiusPx);
        CHECK(t->nRadiusPx < t->nRadiusLg);
        CHECK(t->nSpace1 == 4); CHECK(t->nSpace2 == 8); CHECK(t->nSpace3 == 12); CHECK(t->nSpace4 == 16); CHECK(t->nSpace5 == 24);
        CHECK(t->nRegionGapPx == t->nSpace2);
        CHECK(t->nRegionHeaderPx == 28);
        // 20261028 ZJH 字号五档：辅助 9 / 正文 10 / 小标题 11 / 标题 14 / 大数 28
        CHECK(t->nCaptionPt == 9); CHECK(t->nFontPt == 10); CHECK(t->nSubtitlePt == 11); CHECK(t->nTitleFontPt == 14); CHECK(t->nBigNumberPt == 28);
    }
    // 20261028 ZJH 深色：页面最深 < 凹陷 < 面板 < 凸起（输入框比面板深、按钮比面板亮）
    CHECK(p3Luma(d.colorBg) < p3Luma(d.colorSunken));
    CHECK(p3Luma(d.colorSunken) < p3Luma(d.colorPanel));
    CHECK(p3Luma(d.colorPanel) < p3Luma(d.colorRaised));
    // 20261028 ZJH 浅色：页面最深 < 凸起 < 凹陷 < 白面板（浅色里输入框靠描边与内阴影分，底比按钮亮）
    CHECK(p3Luma(l.colorBg) < p3Luma(l.colorRaised));
    CHECK(p3Luma(l.colorRaised) < p3Luma(l.colorSunken));
    CHECK(p3Luma(l.colorSunken) < p3Luma(l.colorPanel));
    // 20261028 ZJH 叠加色画在图像上：图是灰度、与界面深浅无关，两套同值；衬边是纯黑
    CHECK(d.colorOverlayOk == l.colorOverlayOk);
    CHECK(d.colorOverlayNg == l.colorOverlayNg);
    CHECK(d.colorOverlayInfo == l.colorOverlayInfo);
    CHECK(d.colorOverlayWarn == l.colorOverlayWarn);
    CHECK(d.colorOverlayEdit == l.colorOverlayEdit);
    CHECK(d.colorOverlayHalo == QColor(Qt::black));
    CHECK(l.colorOverlayHalo == QColor(Qt::black));
}

TEST_CASE("P3-a 样式表: 底色只给窗口级，标签类透明，按钮凸起、输入凹陷、表头凸起、页签下划线") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        const QString strQss = Theme::buildStyleSheet(t);
        // 20261028 ZJH 审核 V5：基底规则只给文字色，不再让每个 QLabel / QFrame 画一块页面底色
        const QString strBase = p3RuleBody(strQss, QStringLiteral("QWidget"));
        REQUIRE_FALSE(strBase.isEmpty());
        CHECK_FALSE(strBase.contains(QStringLiteral("background")));
        CHECK(strBase.contains(t.colorText.name()));
        // 20261028 ZJH 页面底色只给窗口级
        CHECK(p3RuleBody(strQss, QStringLiteral("QMainWindow, QDialog")).contains(t.colorBg.name()));
        // 20261028 ZJH 标签类显式透明（压在彩色容器上不再出深色字块）
        CHECK(p3RuleBody(strQss, QStringLiteral("QLabel, QCheckBox, QRadioButton, QGroupBox")).contains(QStringLiteral("transparent")));
        // 20261028 ZJH 按钮凸起、输入凹陷、表头凸起
        CHECK(p3RuleBody(strQss, QStringLiteral("QPushButton")).contains(t.colorRaised.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox")).contains(t.colorSunken.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QHeaderView::section")).contains(t.colorRaised.name()));
        // 20261028 ZJH 页签选中：下沿强调色（原型 A），不再整块主色
        const QString strSel = p3RuleBody(strQss, QStringLiteral("QTabBar::tab:selected"));
        CHECK(strSel.contains(QStringLiteral("border-bottom")));
        CHECK(strSel.contains(t.colorAccent.name()));
        CHECK_FALSE(strSel.contains(t.colorPrimary.name()));
        // 20261028 ZJH 禁用字取更暗一档的令牌（原来与次要说明字同色，禁用键和旁边的说明一样亮）
        CHECK(p3RuleBody(strQss, QStringLiteral("QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled")).contains(t.colorTextFaint.name()));
        // 20261028 ZJH 评审：按钮禁用规则体也钉住（第 9 个实参改回次要字色时这里红——代码注释里警告的那个错位坑）
        const qsizetype nBtnDis = strQss.indexOf(QStringLiteral("QPushButton:disabled, QPushButton[primary=\"true\"]:disabled"));
        REQUIRE(nBtnDis >= 0);
        const QString strBtnDis = strQss.mid(strQss.indexOf(QLatin1Char('{'), nBtnDis), 120);
        CHECK(strBtnDis.contains(QStringLiteral("color: %1;").arg(t.colorTextFaint.name())));
        // 20261028 ZJH 评审：隔行底色取专用令牌（改回页面色时隔行条纹反过来、比面板还深）
        CHECK(p3RuleBody(strQss, QStringLiteral("QTableWidget, QTreeWidget, QListWidget")).contains(QStringLiteral("alternate-background-color: %1;").arg(t.colorRowAlt.name())));
        // 20261028 ZJH 评审：未选中页签也留 2 px 透明下沿——删了它选中页签比别的高 2 px，页签条跳
        CHECK(p3RuleBody(strQss, QStringLiteral("QTabBar::tab")).contains(QStringLiteral("border-bottom: 2px solid transparent")));
        // 20261028 ZJH 评审：滚动区视口与内容页透明（不在面板里挖页面色的深坑）
        CHECK(p3RuleBody(strQss, QStringLiteral("QScrollArea > QWidget#qt_scrollarea_viewport, QScrollArea > QWidget > QWidget")).contains(QStringLiteral("transparent")));
    }
}

TEST_CASE("P3-a 按钮语气: 危险 / 启动 / 停止三档有规则，禁用态排在全部语气之后") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        const QString strQss = Theme::buildStyleSheet(t);
        const QString strDanger = p3RuleBody(strQss, QStringLiteral("QPushButton[tone=\"danger\"]"));
        const QString strGo = p3RuleBody(strQss, QStringLiteral("QPushButton[tone=\"go\"]"));
        const QString strStop = p3RuleBody(strQss, QStringLiteral("QPushButton[tone=\"stop\"]"));
        CAPTURE(strDanger.toStdString());   // 20261028 ZJH 红了能直接看到规则体
        CAPTURE(strGo.toStdString());
        CHECK(strDanger.contains(t.colorNgText.name()));   // 20261028 ZJH 危险：红描边红字
        CHECK(strGo.contains(t.colorOk.name()));           // 20261028 ZJH 启动：OK 绿实心
        CHECK(strStop.contains(t.colorNg.name()));         // 20261028 ZJH 停止：NG 红实心
        CHECK(strQss.contains(QStringLiteral("QPushButton[tone=\"danger\"]:hover {")));   // 20261028 ZJH 危险悬停变红底白字
        // 20261028 ZJH 禁用态规则在全部语气之后（特异度相同，后写的赢——同 B4 那条的理由）
        const qsizetype nDisabled = strQss.indexOf(QStringLiteral("QPushButton[tone=\"danger\"]:disabled"));
        REQUIRE(nDisabled >= 0);
        for (const char* sz : {"QPushButton[tone=\"danger\"] {", "QPushButton[tone=\"danger\"]:hover {", "QPushButton[tone=\"go\"] {", "QPushButton[tone=\"stop\"] {"})
            CHECK(nDisabled > strQss.indexOf(QString::fromUtf8(sz)));
        CHECK(strQss.contains(QStringLiteral("QPushButton[tone=\"go\"]:disabled")));
        CHECK(strQss.contains(QStringLiteral("QPushButton[tone=\"stop\"]:disabled")));
        // 20261028 ZJH 评审：对话框里语气压过缺省键的主色（对话框规则在缺省键规则之后），且禁用态仍在它们之后
        const qsizetype nDefault = strQss.indexOf(QStringLiteral("QDialog QPushButton:default {"));
        const qsizetype nDlgDanger = strQss.indexOf(QStringLiteral("QDialog QPushButton[tone=\"danger\"] {"));
        REQUIRE(nDefault >= 0);
        REQUIRE(nDlgDanger >= 0);
        CHECK(nDlgDanger > nDefault);
        CHECK(nDisabled > nDlgDanger);
        CHECK(p3RuleBody(strQss, QStringLiteral("QDialog QPushButton[tone=\"danger\"]")).contains(t.colorNgText.name()));
        // 20261028 ZJH P3-e：工具条上的「删除」（QToolButton）也有危险语气——平时 NG 字色、悬停 NG 底，禁用回灰字
        CHECK(p3RuleBody(strQss, QStringLiteral("QToolButton[tone=\"danger\"]")).contains(t.colorNgText.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QToolButton[tone=\"danger\"]:hover")).contains(t.colorNg.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QToolButton[tone=\"danger\"]:disabled")).contains(t.colorTextFaint.name()));
        // 20261028 ZJH 评审：语气按钮按下有反馈（文字下沉）
        CHECK(strQss.contains(QStringLiteral("QPushButton[tone=\"go\"]:pressed")));
    }
    // 20261028 ZJH 语气 → 属性值（setButtonTone 在测试进程里建不了按钮，名字表单独钉）
    CHECK(buttonToneName(ButtonTone::Normal).isEmpty());
    CHECK(buttonToneName(ButtonTone::Warn) == QStringLiteral("warn"));
    CHECK(buttonToneName(ButtonTone::Danger) == QStringLiteral("danger"));
    CHECK(buttonToneName(ButtonTone::Go) == QStringLiteral("go"));
    CHECK(buttonToneName(ButtonTone::Stop) == QStringLiteral("stop"));
    CHECK(buttonToneName(ButtonTone::Primary).isEmpty());   // 20261028 ZJH 主色走 primary 属性，不占 tone
}

TEST_CASE("P3-a 字号角色: 五档取令牌，字族都是正文字族") {
    const ThemeTokens t = darkTokens();
    CHECK(Theme::fontFor(t, FontRole::Caption).pointSize() == t.nCaptionPt);
    CHECK(Theme::fontFor(t, FontRole::Body).pointSize() == t.nFontPt);
    CHECK(Theme::fontFor(t, FontRole::Subtitle).pointSize() == t.nSubtitlePt);
    CHECK(Theme::fontFor(t, FontRole::Subtitle).bold());          // 20261028 ZJH 小标题加粗
    CHECK(Theme::fontFor(t, FontRole::Title).pointSize() == t.nTitleFontPt);
    CHECK(Theme::fontFor(t, FontRole::Title).bold());
    CHECK(Theme::fontFor(t, FontRole::BigNumber).pointSize() == t.nBigNumberPt);
    CHECK_FALSE(Theme::fontFor(t, FontRole::Body).bold());
    for (FontRole r : {FontRole::Caption, FontRole::Body, FontRole::Subtitle, FontRole::Title, FontRole::BigNumber})
        CHECK(Theme::fontFor(t, r).family() == t.strFontFamily);
}

// 20261028 ZJH P3-z（设计 §6「读数字体 Consolas, 'Microsoft YaHei UI'」，P3-z1 评审次要 2）：读数字族西文等宽在前、正文字族兜底中文，不再回退到 Courier
TEST_CASE("P3-z reading font: Consolas first, the body font family as the CJK fallback, no Courier") {
    const QString strCss = readingFontFamilyCss();   // 20261028 ZJH 当前主题下的 font-family 值
    CHECK(strCss.startsWith(QStringLiteral("Consolas")));                                  // 20261028 ZJH 西文等宽在前
    CHECK(strCss.contains(Theme::instance().tokens().strFontFamily));                      // 20261028 ZJH 中文走正文字族
    CHECK_FALSE(strCss.contains(QStringLiteral("Courier")));                               // 20261028 ZJH 旧的 Courier 兜底去掉了
}

// 20261028 ZJH P3-d（审核 V11）：原来走 Windows 原生画法的几样补上样式表规则；勾选框 / 单选框指示器不许写 ::indicator 规则
// （写了就归样式表画、绕过代理样式 QuartzStyle——只有通讯页那两条按校验级别描边的例外，Q15b 用例钉着）
TEST_CASE("P3-d 样式表: 多行文本凹陷、分组框、滑条、进度条有规则；勾选框指示器只剩通讯页那两条") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        const QString strQss = Theme::buildStyleSheet(t);
        CHECK(p3RuleBody(strQss, QStringLiteral("QPlainTextEdit, QTextEdit")).contains(t.colorSunken.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QGroupBox")).contains(t.colorBorder.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QGroupBox::title")).contains(QStringLiteral("subcontrol-origin: margin")));
        CHECK(p3RuleBody(strQss, QStringLiteral("QSlider::sub-page:horizontal")).contains(t.colorAccent.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QSlider::handle:horizontal")).contains(t.colorAccent.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QProgressBar::chunk")).contains(t.colorAccent.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QProgressBar")).contains(t.colorSunken.name()));
        // 20261028 ZJH ::indicator 规则只有通讯页按校验级别的两条
        CHECK(strQss.count(QStringLiteral("::indicator")) == 2);
    }
}

TEST_CASE("P3-d 代理样式: 指示器颜色——勾上强调色实心白勾、没勾凹陷底、悬停强调描边、禁用全取禁用字") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        const IndicatorColors on = indicatorColorsFor(t, true, true, false);
        CHECK(on.colorFill == t.colorAccent);
        CHECK(on.colorMark == t.colorOnAccent);
        const IndicatorColors off = indicatorColorsFor(t, false, true, false);
        CHECK(off.colorFill == t.colorSunken);
        CHECK(off.colorBorder == t.colorBorder);
        CHECK(indicatorColorsFor(t, false, true, true).colorBorder == t.colorAccent);   // 20261028 ZJH 悬停：能点
        const IndicatorColors dis = indicatorColorsFor(t, true, false, false);
        CHECK(dis.colorBorder == t.colorTextFaint);
        CHECK(dis.colorFill == t.colorTextFaint);
        CHECK(indicatorColorsFor(t, false, false, false).colorFill == t.colorSunken);
    }
}

// 20261028 ZJH P3-z（设计 §4「QSpinBox 上下钮」）：钮的底与箭头——平时与框同底、次要色箭头；悬停凸起；按下主色白箭头；禁用不起底、禁用字色箭头。
// 样式表里不写 ::up-button / ::down-button（写了会丢掉代理样式画的箭头，见 Theme.cpp 那条注释），这条也钉住
TEST_CASE("P3-z spin buttons: colours per state, and the style sheet has no up / down button rules") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        const QColor colorBox = t.colorSunken;   // 20261028 ZJH 数值框的底（样式表给的凹陷底）
        const SpinButtonColors normal = spinButtonColorsFor(t, colorBox, true, false, false);   // 20261028 ZJH 平时
        CHECK(normal.colorFill == colorBox);
        CHECK(normal.colorArrow == t.colorTextDim);
        const SpinButtonColors hover = spinButtonColorsFor(t, colorBox, true, true, false);    // 20261028 ZJH 悬停
        CHECK(hover.colorFill == t.colorRaised);
        CHECK(hover.colorArrow == t.colorText);
        const SpinButtonColors pressed = spinButtonColorsFor(t, colorBox, true, true, true);   // 20261028 ZJH 按下（悬停着按）
        CHECK(pressed.colorFill == t.colorPrimary);
        CHECK(pressed.colorArrow == t.colorOnAccent);
        const SpinButtonColors dis = spinButtonColorsFor(t, colorBox, false, true, true);      // 20261028 ZJH 禁用：悬停 / 按下都不算
        CHECK(dis.colorFill == colorBox);
        CHECK(dis.colorArrow == t.colorTextFaint);
        const QString strQss = Theme::buildStyleSheet(t);   // 20261028 ZJH 样式表
        CHECK_FALSE(strQss.contains(QStringLiteral("::up-button")));
        CHECK_FALSE(strQss.contains(QStringLiteral("::down-button")));
        CHECK_FALSE(strQss.contains(QStringLiteral("::up-arrow")));
    }
}

// 20261028 ZJH P3-e / g / h / i 部件：横幅三档各取各的淡底与色条；区块标题条凸起底 + 下边线
TEST_CASE("P3 部件样式表: 横幅三档、空状态字色、区块标题条") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        const QString strQss = Theme::buildStyleSheet(t);
        const QString strInfo = p3RuleBody(strQss, QStringLiteral("QFrame#inlineBanner"));
        CHECK(strInfo.contains(t.colorBannerInfoBg.name()));
        CHECK(strInfo.contains(t.colorAccent.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QFrame#inlineBanner[level=\"warn\"]")).contains(t.colorBannerWarnBg.name()));
        const QString strErr = p3RuleBody(strQss, QStringLiteral("QFrame#inlineBanner[level=\"error\"]"));
        CHECK(strErr.contains(t.colorBannerErrorBg.name()));
        CHECK(strErr.contains(t.colorNgText.name()));
        CHECK(p3RuleBody(strQss, QStringLiteral("QLabel#emptyDesc")).contains(t.colorTextDim.name()));
        const QString strHead = p3RuleBody(strQss, QStringLiteral("QFrame#regionHeader"));
        CHECK(strHead.contains(t.colorRaised.name()));
        CHECK(strHead.contains(QStringLiteral("border-bottom: 1px solid %1").arg(t.colorBorder.name())));
    }
    CHECK(InlineBanner::levelName(InlineBanner::Level::Info) == QStringLiteral("info"));
    CHECK(InlineBanner::levelName(InlineBanner::Level::Warn) == QStringLiteral("warn"));
    CHECK(InlineBanner::levelName(InlineBanner::Level::Error) == QStringLiteral("error"));
}

// 20260925 ZJH B4：**禁用态的规则必须排在主色 / 琥珀规则之后**。原先它排在前面、特异度相同，后写的主色规则赢——
// 禁用的主按钮照样蓝底白字，看着能点。这条钉住顺序，免得哪天有人把规则挪回去
TEST_CASE("B4 按钮样式: 禁用态排在主色与琥珀之后，新令牌有效") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CHECK(t.colorWarnFill.isValid());
        CHECK(t.colorOnWarn.isValid());
        const QString strQss = Theme::buildStyleSheet(t);
        const qsizetype nPrimary  = strQss.indexOf(QStringLiteral("QPushButton[primary=\"true\"] {"));
        const qsizetype nWarn     = strQss.indexOf(QStringLiteral("QPushButton[tone=\"warn\"] {"));
        const qsizetype nDisabled = strQss.indexOf(QStringLiteral("QPushButton[primary=\"true\"]:disabled"));
        REQUIRE(nPrimary >= 0);
        REQUIRE(nWarn >= 0);
        REQUIRE(nDisabled >= 0);
        CHECK(nDisabled > nPrimary);
        CHECK(nDisabled > nWarn);
        CHECK(strQss.contains(QStringLiteral("QDialog QPushButton:default {")));
        CHECK(strQss.contains(t.colorWarnFill.name()));
    }
}

