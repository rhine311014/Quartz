// 20260903 ZJH 无头模式走真进程：空方案、指定方案（带模板算子）、损坏方案退出码 6、参数错退出码 1
#include <doctest/doctest.h>
#include "Solution.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QUuid>

using namespace quartz::vision;

namespace {
QString quartzExe() { return QCoreApplication::applicationDirPath() + QStringLiteral("/quartz.exe"); }
QString tempRoot(const char* szTag) {
    const QString s = QDir::tempPath() + QStringLiteral("/quartz_headless_") + QLatin1String(szTag) + QLatin1Char('_') + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(s));
    return s;
}
struct RootGuard { QString strDir; ~RootGuard() { QDir(strDir).removeRecursively(); } };   // 20260903 ZJH REQUIRE 失败也清理
struct Run { int nExit = -1; QString strOut; };
Run runHeadless(const QStringList& args) {
    QProcess proc;
    proc.setProgram(quartzExe());
    proc.setArguments(args);
    proc.start();
    Run r;
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(30000)) return r;
    r.nExit = proc.exitCode();
    r.strOut = QString::fromUtf8(proc.readAllStandardOutput());
    return r;
}
}

TEST_CASE("Headless: 无方案文件时跑内建空方案，stations=0 退出 0") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = tempRoot("empty");
    RootGuard guard{strRoot};
    const Run r = runHeadless({"--headless", "--frames", "5", "--fps", "100", "--root", strRoot});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains("plugins: loaded=0 skipped=0"));
    CHECK(r.strOut.contains("solution=空方案 stations=0"));
    CHECK(r.strOut.contains("records=0"));
    CHECK(r.strOut.contains("result=ok"));
    CHECK(QFile::exists(strRoot + QStringLiteral("/logs/quartz.log")));
}

TEST_CASE("Headless: 缺省方案（模板算子）跑到目标记录数并打印工位与节点统计") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = tempRoot("default");
    RootGuard guard{strRoot};
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/plugins/tools")));
    REQUIRE(QFile::copy(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools/quartz_tool_template.dll"),
                        strRoot + QStringLiteral("/plugins/tools/quartz_tool_template.dll")));
    Solution s = Solution::makeDefault();
    QString strErr;
    REQUIRE(s.save(strRoot + QStringLiteral("/recipes/default.json"), &strErr));   // 20260903 ZJH 走「缺省路径」分支
    const Run r = runHeadless({"--headless", "--frames", "10", "--fps", "100", "--width", "64", "--height", "48", "--root", strRoot});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains("plugins: loaded=1 skipped=0"));
    CHECK(r.strOut.contains("solution=示例线 stations=1"));
    CHECK(r.strOut.contains("station 工位1 trigger=Continuous nodes=1"));
    CHECK(r.strOut.contains("records=10 target=10"));
    CHECK(r.strOut.contains("station 工位1 runs="));
    CHECK(r.strOut.contains("node 工位1/模板 avgUs="));
    CHECK(r.strOut.contains("result=ok"));
}

TEST_CASE("Headless: --solution 指定空方案文件退出 0；损坏文件退出 6") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strRoot = tempRoot("solution");
    RootGuard guard{strRoot};
    Solution empty = Solution::makeEmpty("空壳");
    QString strErr;
    const QString strEmpty = strRoot + QStringLiteral("/empty.json");
    REQUIRE(empty.save(strEmpty, &strErr));
    const Run ok = runHeadless({"--headless", "--frames", "3", "--fps", "100", "--root", strRoot, "--solution", strEmpty});
    INFO(ok.strOut.toStdString());
    CHECK(ok.nExit == 0);
    CHECK(ok.strOut.contains("solution=空壳 stations=0"));
    const QString strBad = strRoot + QStringLiteral("/bad.json");
    { QFile f(strBad); REQUIRE(f.open(QIODevice::WriteOnly)); f.write("{ nope"); }
    const Run bad = runHeadless({"--headless", "--frames", "3", "--fps", "100", "--root", strRoot, "--solution", strBad});
    INFO(bad.strOut.toStdString());
    CHECK(bad.nExit == 6);
    CHECK(bad.strOut.contains("solution load failed"));
}

TEST_CASE("Headless: 参数非法退出码 1 并给原因") {
    REQUIRE(QFile::exists(quartzExe()));
    const Run r = runHeadless({"--headless", "--fps", "0"});
    CHECK(r.nExit == 1);
    CHECK(r.strOut.contains("usage error"));
    CHECK(r.strOut.contains("--fps"));
}

TEST_CASE("Headless: 缺省方案 brake_disk 回放五算子链，20 条记录全部通过") {
    REQUIRE(QFile::exists(quartzExe()));
    const QString strExamples = qEnvironmentVariable("HALCONEXAMPLES");
    if (strExamples.isEmpty() || !QDir(strExamples + QStringLiteral("/images/brake_disk")).exists()) {
        MESSAGE("skipped: HALCONEXAMPLES 未设置或没有 images/brake_disk");   // 20260903 ZJH 别的机器上没有示例图：跳过并说明，不算失败
        CHECK(true);
        return;
    }
    const QString strRoot = tempRoot("brake");
    RootGuard guard{strRoot};
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/plugins/tools")));
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/recipes")));
    const QString strBin = QCoreApplication::applicationDirPath();
    for (const char* szDll : {"quartz_tool_imagesource.dll", "quartz_tool_shapematch.dll", "quartz_tool_findcircle.dll", "quartz_tool_caliper.dll", "quartz_tool_judge.dll"}) {
        REQUIRE(QFile::copy(strBin + QStringLiteral("/plugins/tools/") + QLatin1String(szDll), strRoot + QStringLiteral("/plugins/tools/") + QLatin1String(szDll)));
    }
    // 20260921 ZJH 基准取**仓库里那份原件**，不取 exe 旁的。
    // exe 旁的 recipes/ 同时担着"种子"与"用户在界面里配好的现场版"两个角色
    // （见 cmake/QuartzSeedRecipes.cmake 的头注）——用户 09-20 在软件里给这个工位加了节点、
    // 把图像源指到自己的文件夹，本条用例的 5 算子链与 20 条记录当场全红，而代码一个字没改。
    // 一个"用户本来就该编辑的文件"不能当测试基准
    REQUIRE(QFile::copy(QStringLiteral(QUARTZ_REPO_RECIPES) + QStringLiteral("/default.json"),
                        strRoot + QStringLiteral("/recipes/default.json")));
    const Run r = runHeadless({"--headless", "--frames", "20", "--fps", "20", "--root", strRoot});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains("plugins: loaded=5 skipped=0"));
    CHECK(r.strOut.contains("solution=刹车盘示例 stations=1"));
    CHECK(r.strOut.contains("station 工位1 trigger=Continuous nodes=5"));
    CHECK(r.strOut.contains("records=20 target=20"));
    CHECK(r.strOut.contains(" pass=20 "));                          // 20260903 ZJH 判定口径：五节点链 20 张全通过
    CHECK(r.strOut.contains("node 工位1/形状匹配 avgUs="));
    CHECK(r.strOut.contains("node 工位1/判定 avgUs="));
    CHECK(r.strOut.contains("result=ok"));
    CHECK(QFile::exists(strRoot + QStringLiteral("/recipes/assets/工位1/形状匹配.gshm")));   // 20260907 ZJH 跟随 SM Task 3 模型文件后缀改为 .gshm（首次装配训练出来的模型）
}
