#include <doctest/doctest.h>
#include "CrashGuard.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QUuid>

using namespace quartz::foundation;

namespace {
QString makeTempDir(const QString& strTag) {
    const QString s = QDir::tempPath() + "/quartz_crash_" + strTag + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(s);
    return s;
}
// 20260902 ZJH REQUIRE 失败会直接跳出用例，靠最后一行 removeRecursively 清理就会漏；用析构兜底
struct TempDirGuard {
    QString strDir;
    ~TempDirGuard() { QDir(strDir).removeRecursively(); }
};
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
    REQUIRE(proc.waitForFinished(20000));   // 20260902 ZJH 写 dump 可能要几秒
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
    TempDirGuard guard{strDir};   // 20260902 ZJH 析构兜底清理，REQUIRE 中途失败也不留目录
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
    CrashGuard::configure(cfg);                       // 20260902 ZJH 进程内只配置不装钩子：装了会跟测试框架的异常处理打架
    const QString strPath = CrashGuard::writeLastWords("manual test");
    REQUIRE_FALSE(strPath.isEmpty());
    const QString all = readAll(strPath);
    CHECK(all.contains("reason: manual test"));
    CHECK(all.contains("context: recipe=lineA v7"));
    CHECK(all.contains("acq period=50ms"));
    CHECK(all.contains("line249\n"));
    CHECK(all.contains("line50\n"));
    CHECK_FALSE(all.contains("line49\n"));            // 20260902 ZJH 只留最后 200 行
    Logger::instance().resetForTests();
    Watchdog::instance().resetForTests();
}

TEST_CASE("CrashGuard: 子进程访问违例产生 minidump 与遗言") {
    const QString strDir = makeTempDir("av");
    TempDirGuard guard{strDir};   // 20260902 ZJH 析构兜底清理，REQUIRE 中途失败也不留目录
    const int nExit = runCrashChild(strDir, "av");
    CHECK(nExit != 99);
    const QStringList dumps = findFiles(strDir, ".dmp");
    REQUIRE(dumps.size() == 1);   // 20260902 ZJH 必须 REQUIRE 不能 CHECK：列表为空时下一行的 first() 在 QList 里直接 Q_ASSERT abort，失败报告就看不到了
    CHECK(QFileInfo(dumps.first()).size() > 0);   // 20260902 ZJH 只查存在等于没查：MiniDumpWriteDump 失败也会留下文件名
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    const QString all = readAll(words[0]);
    CHECK(all.contains("unhandled exception 0xc0000005"));
    CHECK(all.contains("context: recipe=demo v1"));
}

TEST_CASE("CrashGuard: 子进程 std::terminate 产生 minidump 与遗言") {
    const QString strDir = makeTempDir("terminate");
    TempDirGuard guard{strDir};   // 20260902 ZJH 析构兜底清理，REQUIRE 中途失败也不留目录
    const int nExit = runCrashChild(strDir, "terminate");
    CHECK(nExit == 3);
    const QStringList dumps = findFiles(strDir, ".dmp");
    REQUIRE(dumps.size() == 1);   // 20260902 ZJH 必须 REQUIRE 不能 CHECK：列表为空时下一行的 first() 在 QList 里直接 Q_ASSERT abort，失败报告就看不到了
    CHECK(QFileInfo(dumps.first()).size() > 0);   // 20260902 ZJH 只查存在等于没查：MiniDumpWriteDump 失败也会留下文件名
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    CHECK(readAll(words[0]).contains("reason: std::terminate"));
}

TEST_CASE("CrashGuard: 工作线程逃逸异常也产生 minidump 与遗言") {
    // 20260902 ZJH 终审 C1 的回归：前两个用例都在主线程崩，覆盖不到「工位线程里异常逃逸」这条产线最常见的路。
    // MSVC 的 set_terminate 是每线程的，工作线程若不自己装处理器，这里会是 0xC0000409，一个文件都不会留下
    const QString strDir = makeTempDir("threadthrow");
    TempDirGuard guard{strDir};
    const int nExit = runCrashChild(strDir, "thread-throw");
    CHECK(nExit == 3);   // 20260902 ZJH 与 terminate 模式同一个出口：处理器末尾的 _exit(3)；99 表示等了 5 秒没崩成
    const QStringList dumps = findFiles(strDir, ".dmp");
    REQUIRE(dumps.size() == 1);
    CHECK(QFileInfo(dumps.first()).size() > 0);
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    const QString all = readAll(words[0]);
    CHECK(all.contains("reason: std::terminate"));
    CHECK(all.contains("thread-throw"));   // 20260902 ZJH 异常的 what() 要出现在遗言里，才知道是哪条业务路径炸的
}
