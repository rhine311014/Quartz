#include "Theme.h"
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

