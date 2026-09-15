// 20260915 ZJH M8-T4（U-08 版本上屏）：顶栏 chip 与关于框文案；collectAboutInfo 至少把版本与哈希取到（哈希来自 configure 生成的 BuildInfo.h）
#include <doctest/doctest.h>

#include "AboutInfo.h"

#include <QStringList>

using namespace quartz::ui;

TEST_CASE("AboutInfo: chip 是「v版本 · 哈希」，正文六行各带自己的字段") {
    AboutInfo info;
    info.strVersion = QStringLiteral("0.1");
    info.strGitHash = QStringLiteral("abc1234");
    info.strBuildDate = QStringLiteral("2026-09-15 22:30");
    info.strQt = QStringLiteral("6.10.1");
    info.strHalcon = QStringLiteral("26.05");
    info.strLicense = QStringLiteral("未启用");
    info.strRoot = QStringLiteral("E:/Quartz/build/Debug");
    CHECK(versionChipText(info) == QStringLiteral("v0.1 · abc1234"));
    const QString strText = aboutText(info);
    const QStringList lst = strText.split(QLatin1Char('\n'));
    REQUIRE(lst.size() == 6);
    CHECK(lst[0].contains(QStringLiteral("v0.1")));
    CHECK(lst[1].contains(QStringLiteral("abc1234")));
    CHECK(lst[1].contains(QStringLiteral("2026-09-15 22:30")));
    CHECK(lst[2].contains(QStringLiteral("6.10.1")));
    CHECK(lst[3].contains(QStringLiteral("26.05")));
    CHECK(lst[4].contains(QStringLiteral("未启用")));
    CHECK(lst[5].contains(QStringLiteral("E:/Quartz/build/Debug")));
}

TEST_CASE("AboutInfo: collectAboutInfo 取到版本、哈希、Qt；HALCON 取不到也不抛") {
    const AboutInfo info = collectAboutInfo();
    CHECK(info.strVersion == QStringLiteral("0.1"));
    CHECK_FALSE(info.strGitHash.isEmpty());
    CHECK_FALSE(info.strBuildDate.isEmpty());
    CHECK(info.strQt.startsWith(QStringLiteral("6.")));
    CHECK_FALSE(info.strHalcon.isEmpty());
    CHECK_FALSE(info.strLicense.isEmpty());
}
