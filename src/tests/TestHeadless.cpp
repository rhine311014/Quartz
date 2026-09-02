// 20260903 ZJH 无头模式走真进程：起崩溃守卫、日志、看门狗、HALCON、插件、模拟相机，消费 20 帧退出 0
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QUuid>

static QString quartzExe() { return QCoreApplication::applicationDirPath() + QStringLiteral("/quartz.exe"); }

TEST_CASE("Headless: 空插件目录跑 20 帧退出 0 并打印统计") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = QDir::tempPath() + QStringLiteral("/quartz_headless_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strRoot));
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments({"--headless", "--frames", "20", "--fps", "100", "--width", "64", "--height", "48", "--root", strRoot});
    proc.start();
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(20000));
    const QString strOut = QString::fromUtf8(proc.readAllStandardOutput());
    INFO(strOut.toStdString());
    CHECK(proc.exitStatus() == QProcess::NormalExit);
    CHECK(proc.exitCode() == 0);
    CHECK(strOut.contains("halcon=26.5"));
    CHECK(strOut.contains("plugins: loaded=0 skipped=0"));   // 20260903 ZJH 临时根下没有 plugins/tools
    CHECK(strOut.contains("frames=20"));
    CHECK(strOut.contains("result=ok"));
    CHECK(QFile::exists(strRoot + QStringLiteral("/logs/quartz.log")));   // 日志落在 --root 下
    QDir(strRoot).removeRecursively();
}

TEST_CASE("Headless: 参数非法退出码 1 并给原因") {
    REQUIRE(QFile::exists(quartzExe()));
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments({"--headless", "--fps", "0"});
    proc.start();
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(10000));
    const QString strOut = QString::fromUtf8(proc.readAllStandardOutput());
    CHECK(proc.exitCode() == 1);
    CHECK(strOut.contains("usage error"));
    CHECK(strOut.contains("--fps"));
}
