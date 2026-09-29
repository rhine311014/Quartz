// 20260929 ZJH P6a（设计 docs/superpowers/specs/2026-09-29-quartz-p6-i18n-sdk-design.md §1 P6a、裁定 P6-a / P6-b / P6-h / P6-i，先红后绿）：界面语言——
// 语言设置缺省中文、往返、认不出的回落中文；中文不装译文（翻译调用原样返回中文，现有用例一处不动）；英文装上后界面字是英文、卸掉回中文；
// 译文文件里没有没译完的条目
#include <doctest/doctest.h>
#include "AppSettings.h"
#include "I18n.h"
#include "LimitSheet.h"   // 20260930 ZJH P6b：改限格子的「不限」既是显示也是输入
#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QXmlStreamReader>

using namespace quartz::ui;

namespace {
// 20260929 ZJH 同 TestAppSettings：QSettings::setPath 登记的自定义路径是进程级、无法撤销，目录必须活到进程退出
QTemporaryDir s_tmpI18nSettings;
}   // namespace

TEST_CASE("P6a 语言设置：缺省中文、往返；认得的代码与名字；认不出的回落中文") {
    REQUIRE(s_tmpI18nSettings.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpI18nSettings.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    AppSettings::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("I18nCase"));
    CHECK(AppSettings::language() == QStringLiteral("zh"));   // 缺键 → 中文
    AppSettings::setLanguage(QStringLiteral("en"));
    CHECK(AppSettings::language() == QStringLiteral("en"));
    AppSettings::setLanguage(QStringLiteral("zh"));
    CHECK(AppSettings::language() == QStringLiteral("zh"));
    CHECK(i18n::languageCodes() == QStringList{QStringLiteral("zh"), QStringLiteral("en")});
    CHECK(i18n::languageName(QStringLiteral("zh")) == QStringLiteral("中文"));
    CHECK(i18n::languageName(QStringLiteral("en")) == QStringLiteral("English"));
    CHECK(i18n::normalized(QStringLiteral("en")) == QStringLiteral("en"));
    CHECK(i18n::normalized(QStringLiteral("fr")) == QStringLiteral("zh"));   // 认不出 → 缺省
    CHECK(i18n::normalized(QString()) == QStringLiteral("zh"));
}

TEST_CASE("P6a 装译文：中文不装（翻译调用原样返回中文）；英文装上后界面字是英文；卸掉回中文") {
    QString strErr;
    REQUIRE(i18n::install(QStringLiteral("zh"), &strErr));
    CHECK(i18n::current() == QStringLiteral("zh"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "界面语言") == QStringLiteral("界面语言"));
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(i18n::current() == QStringLiteral("en"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "界面语言") == QStringLiteral("Language"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "系统设置") == QStringLiteral("System Settings"));
    i18n::reset();   // 翻译器是进程级的：卸掉，后面的用例看到的还是中文
    CHECK(i18n::current() == QStringLiteral("zh"));
    CHECK(QCoreApplication::translate("quartz::ui::SettingsDialog", "界面语言") == QStringLiteral("界面语言"));
    // 认不出的代码按中文装（不装任何译文）
    REQUIRE(i18n::install(QStringLiteral("fr"), &strErr));
    CHECK(i18n::current() == QStringLiteral("zh"));
}

TEST_CASE("P6a 译文完整：quartz_en.ts 里每一条都有译文（没有「未完成」、没有空译文）") {
    QFile f(QStringLiteral(QUARTZ_REPO_I18N) + QStringLiteral("/quartz_en.ts"));
    REQUIRE(f.open(QIODevice::ReadOnly));
    QXmlStreamReader xml(&f);
    int nMessages = 0;
    QStringList lstUnfinished;   // 没译完的（上下文 / 原文）
    QString strContext;
    QString strSource;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) continue;
        if (xml.name() == QLatin1String("name")) {
            strContext = xml.readElementText();
        } else if (xml.name() == QLatin1String("source")) {
            strSource = xml.readElementText();
            ++nMessages;
        } else if (xml.name() == QLatin1String("translation")) {
            const bool bUnfinished = xml.attributes().value(QLatin1String("type")) == QLatin1String("unfinished");
            const QString strText = xml.readElementText();
            if (bUnfinished || strText.trimmed().isEmpty()) lstUnfinished << strContext + QStringLiteral(" / ") + strSource;
        }
    }
    REQUIRE_FALSE(xml.hasError());
    CHECK(nMessages > 0);
    CHECK_MESSAGE(lstUnfinished.isEmpty(), lstUnfinished.join(QStringLiteral("；")).toStdString());
}

// 20260930 ZJH P6b（设计 §3 第 1 条）：改限格子里的「不限」是显示也是输入——英文界面显示 Unlimited，
// 用户照着敲回来（大小写随意）要认；中文原文「不限」在英文界面下也照认；卸掉译文回中文
TEST_CASE("P6b 改限格子的不限：英文界面显示 Unlimited，Unlimited / unlimited / 中文原文都认成放开这一边") {
    QString strErr;
    REQUIRE_MESSAGE(i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CHECK(limitCellText(1e9, true, 2) == QStringLiteral("Unlimited"));   // 有键、值是哨兵
    double d = 0.0;   // 解析出的值
    CHECK(parseLimitCell(QStringLiteral("Unlimited"), false, &d));
    CHECK(d == 1e9);   // 上限放开
    d = 0.0;
    CHECK(parseLimitCell(QStringLiteral(" unlimited "), true, &d));
    CHECK(d == -1e9);  // 下限放开（前后空白、大小写不论）
    d = 0.0;
    CHECK(parseLimitCell(QStringLiteral("不限"), true, &d));
    CHECK(d == -1e9);  // 中文原文在英文界面下照认
    CHECK_FALSE(parseLimitCell(QStringLiteral("Unlimitedx"), true, &d));   // 多一个字就不是
    i18n::reset();     // 翻译器是进程级的：卸掉，后面的用例看到的还是中文
    CHECK(limitCellText(1e9, true, 2) == QStringLiteral("不限"));
}
