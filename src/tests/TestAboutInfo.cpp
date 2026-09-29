// 20260915 ZJH M8-T4（U-08 版本上屏）：顶栏 chip 与关于框文案；collectAboutInfo 至少把版本与哈希取到（哈希来自 configure 生成的 BuildInfo.h）
#include <doctest/doctest.h>

#include "AboutInfo.h"

#include <QStringList>

using namespace quartz::ui;

// 20260929 ZJH 讲义精读 P3：正文由六行变八行——HALCON 版本之后插入「HALCON 授权」「HALCON 库」两行
TEST_CASE("AboutInfo: chip 是「v版本 · 哈希」，正文八行各带自己的字段") {
    AboutInfo info;
    info.strVersion = QStringLiteral("0.1");
    info.strGitHash = QStringLiteral("abc1234");
    info.strBuildDate = QStringLiteral("2026-09-15 22:30");
    info.strQt = QStringLiteral("6.10.1");
    info.strHalcon = QStringLiteral("26.05");
    info.strHalconLicense = QStringLiteral("development · 最高 26.05 · 永久授权");
    info.strHalconLibrary = QStringLiteral("C:/HALCON/bin/x64-win64/halconxl.dll");
    info.strLicense = QStringLiteral("未启用");
    info.strRoot = QStringLiteral("E:/Quartz/build/Debug");
    CHECK(versionChipText(info) == QStringLiteral("v0.1 · abc1234"));
    const QString strText = aboutText(info);
    const QStringList lst = strText.split(QLatin1Char('\n'));
    REQUIRE(lst.size() == 8);
    CHECK(lst[0].contains(QStringLiteral("v0.1")));
    CHECK(lst[1].contains(QStringLiteral("abc1234")));
    CHECK(lst[1].contains(QStringLiteral("2026-09-15 22:30")));
    CHECK(lst[2].contains(QStringLiteral("6.10.1")));
    CHECK(lst[3].contains(QStringLiteral("26.05")));
    CHECK(lst[4].startsWith(QStringLiteral("HALCON 授权：")));
    CHECK(lst[4].contains(QStringLiteral("永久授权")));
    CHECK(lst[5].startsWith(QStringLiteral("HALCON 库：")));
    CHECK(lst[5].contains(QStringLiteral("halconxl.dll")));
    CHECK(lst[6].contains(QStringLiteral("未启用")));
    CHECK(lst[7].contains(QStringLiteral("E:/Quartz/build/Debug")));
}

TEST_CASE("AboutInfo: collectAboutInfo 取到版本、哈希、Qt；HALCON 取不到也不抛") {
    const AboutInfo info = collectAboutInfo();
    CHECK(info.strVersion == QStringLiteral("0.1"));
    CHECK_FALSE(info.strGitHash.isEmpty());
    CHECK_FALSE(info.strBuildDate.isEmpty());
    CHECK(info.strQt.startsWith(QStringLiteral("6.")));
    CHECK_FALSE(info.strHalcon.isEmpty());
    CHECK_FALSE(info.strLicense.isEmpty());
    // 20260929 ZJH 讲义精读 P3：本机装着 HALCON 且授权有效，两条新字段都该取到真东西
    CHECK_FALSE(info.strHalconLicense.isEmpty());
    CHECK_FALSE(info.strHalconLicense.contains(QStringLiteral("授权无效")));
    CHECK(info.strHalconLibrary.contains(QStringLiteral("halcon"), Qt::CaseInsensitive));
}
