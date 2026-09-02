#include <doctest/doctest.h>
#include "CrashGuard.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QUuid>

using namespace quartz::foundation;

namespace {
QString makeTempDir(const QString& strTag) {
    const QString s = QDir::tempPath() + "/quartz_crash_" + strTag + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(s);
    return s;
}
QStringList findFiles(const QString& strDir, const QString& strSuffix) {
    QStringList lst;
    QDirIterator it(strDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { const QString p = it.next(); if (p.endsWith(strSuffix)) lst.append(p); }
    return lst;
}
// 20260902 ZJH 用自己这个 exe 起子进程，让它真的崩；父进程只看目录里有没有东西
int runCrashChild(const QString& strDir, const QString& strMode) {
    QProcess proc;
    proc.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--crash-child"), strDir, strMode});
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(20000));   // 写 dump 可能要几秒
    return proc.exitCode();
}
QString readAll(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly | QIODevice::Text));
    return QString::fromUtf8(f.readAll());
}
}

TEST_CASE("CrashGuard: 遗言文件含原因、上下文、看门狗快照与最后 200 行日志") {
    const QString strDir = makeTempDir("lastwords");
    Logger::instance().resetForTests();
    LoggerConfig c; c.strDir = strDir + "/logs"; c.nRingCapacity = 300;
    REQUIRE(Logger::instance().start(c));
    for (int i = 0; i < 250; ++i) QZ_LOGI("CG", QString("line%1").arg(i));
    REQUIRE(Logger::instance().flush());
    Watchdog::instance().resetForTests();
    Watchdog::instance().registerWorker("acq", 50);
    CrashGuardConfig cfg;
    cfg.strCrashDir = strDir + "/crash";
    cfg.contextProvider = [] { return QStringLiteral("recipe=lineA v7"); };
    CrashGuard::configure(cfg);                       // 进程内只配置不装钩子：装了会跟测试框架的异常处理打架
    const QString strPath = CrashGuard::writeLastWords("manual test");
    REQUIRE_FALSE(strPath.isEmpty());
    const QString all = readAll(strPath);
    CHECK(all.contains("reason: manual test"));
    CHECK(all.contains("context: recipe=lineA v7"));
    CHECK(all.contains("acq period=50ms"));
    CHECK(all.contains("line249\n"));
    CHECK(all.contains("line50\n"));
    CHECK_FALSE(all.contains("line49\n"));            // 只留最后 200 行
    Logger::instance().resetForTests();
    Watchdog::instance().resetForTests();
    QDir(strDir).removeRecursively();
}

TEST_CASE("CrashGuard: 子进程访问违例产生 minidump 与遗言") {
    const QString strDir = makeTempDir("av");
    const int nExit = runCrashChild(strDir, "av");
    CHECK(nExit != 99);
    CHECK(findFiles(strDir, ".dmp").size() == 1);
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    const QString all = readAll(words[0]);
    CHECK(all.contains("unhandled exception 0xc0000005"));
    CHECK(all.contains("context: recipe=demo v1"));
    QDir(strDir).removeRecursively();
}

TEST_CASE("CrashGuard: 子进程 std::terminate 产生 minidump 与遗言") {
    const QString strDir = makeTempDir("terminate");
    const int nExit = runCrashChild(strDir, "terminate");
    CHECK(nExit == 3);
    CHECK(findFiles(strDir, ".dmp").size() == 1);
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    CHECK(readAll(words[0]).contains("reason: std::terminate"));
    QDir(strDir).removeRecursively();
}
