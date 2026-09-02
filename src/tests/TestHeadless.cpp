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

// 20260903 ZJH 终审 M10：原来只测了「空插件目录 loaded=0」，带插件的那条链路（扫目录 → 比指纹 → 调注册函数 →
// 类型进注册表 → 打印出来）只有人工验过。这里把模板 DLL 拷进一个临时根，让真进程自己跑一遍
TEST_CASE("Headless: 带模板插件的根目录跑通并列出算子") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strSrcDll = QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools/quartz_tool_template.dll");
    REQUIRE(QFile::exists(strSrcDll));
    const QString strRoot = QDir::tempPath() + QStringLiteral("/quartz_headless_plugin_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/plugins/tools")));
    // 20260903 ZJH 拷贝而不是软链：--root 指过去之后 Paths::pluginsTools() 就是这个目录，宿主按真文件扫
    REQUIRE(QFile::copy(strSrcDll, strRoot + QStringLiteral("/plugins/tools/quartz_tool_template.dll")));
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments({"--headless", "--frames", "10", "--fps", "100", "--root", strRoot});
    proc.start();
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(20000));
    const QString strOut = QString::fromUtf8(proc.readAllStandardOutput());
    INFO(strOut.toStdString());
    CHECK(proc.exitStatus() == QProcess::NormalExit);
    CHECK(proc.exitCode() == 0);
    CHECK(strOut.contains("plugins: loaded=1 skipped=0"));   // 20260903 ZJH 一个加载、零跳过：指纹与注册都过了
    CHECK(strOut.contains("tools: Template"));               // 20260903 ZJH 类型名真的进了注册表
    CHECK(strOut.contains("result=ok"));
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
