#include "Theme.h"
#include <doctest/doctest.h>
#include <QSettings>
#include <QTemporaryDir>

using namespace quartz::ui;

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
        CHECK(t->nVerdictFontPt >= 72);   // 架构 §10：判定块字号下限
    }
    CHECK(d.colorBg != l.colorBg);
    CHECK(d.colorText != l.colorText);
    CHECK(d.colorPrimary == l.colorPrimary);   // 主色两套同值（设计 §4）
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
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());
    Theme::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("ThemeTest"));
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
