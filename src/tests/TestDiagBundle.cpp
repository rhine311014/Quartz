// 20260916 ZJH M8-T5（O-15 诊断包）：挑文件的规则（最近 N 份日志 + 审计 + 崩溃目录全收 + 方案与旁边的布局/标定 + 用户表；
// 缺哪样不算错）、目录名、环境文本、落盘（前缀目录名不互相盖，env.txt / files.txt 都在）
#include <doctest/doctest.h>

#include "DiagBundle.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

using namespace quartz::ui;

static void touch(const QString& strPath, const QByteArray& data = "x") {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(data);
}

TEST_CASE("DiagBundle: 挑文件——最近 N 份日志 + audit、崩溃目录递归、方案与旁边文件、用户表；缺的不算错") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir root(tmp.path());
    // 20260916 ZJH 三份 .log 的修改时间要分得开，且 quartz.log 最新——audit.log 也是 .log，若它最新，N=1 取到的就是它（第一版用例正是这么栽的）
    touch(root.filePath(QStringLiteral("logs/old.log")));
    QThread::msleep(30);
    touch(root.filePath(QStringLiteral("logs/audit.log")));
    QThread::msleep(30);
    touch(root.filePath(QStringLiteral("logs/quartz.log")));
    touch(root.filePath(QStringLiteral("logs/notes.txt")));            // 不是 .log，不带
    touch(root.filePath(QStringLiteral("crash/20260915/a.dmp")));
    touch(root.filePath(QStringLiteral("crash/20260915/lastwords.txt")));
    touch(root.filePath(QStringLiteral("recipes/t1.json")));
    touch(root.filePath(QStringLiteral("recipes/t1.layout.json")));
    touch(root.filePath(QStringLiteral("recipes/工位1.calib.json")));
    touch(root.filePath(QStringLiteral("recipes/other.json")));        // 别的方案不带
    touch(root.filePath(QStringLiteral("config/users.json")));

    DiagSources src;
    src.strLogsDir = root.filePath(QStringLiteral("logs"));
    src.strCrashDir = root.filePath(QStringLiteral("crash"));
    src.strRecipePath = root.filePath(QStringLiteral("recipes/t1.json"));
    src.strConfigDir = root.filePath(QStringLiteral("config"));
    src.nMaxLogs = 1;   // 只要最近一份 .log——audit 单独保证带上
    const QStringList lst = collectDiagFiles(src);
    auto has = [&lst](const QString& strTail) { for (const QString& s : lst) if (s.endsWith(strTail)) return true; return false; };
    CHECK(has(QStringLiteral("logs/quartz.log")));
    CHECK(has(QStringLiteral("logs/audit.log")));
    CHECK_FALSE(has(QStringLiteral("logs/old.log")));
    CHECK_FALSE(has(QStringLiteral("notes.txt")));
    CHECK(has(QStringLiteral("a.dmp")));
    CHECK(has(QStringLiteral("lastwords.txt")));
    CHECK(has(QStringLiteral("recipes/t1.json")));
    CHECK(has(QStringLiteral("t1.layout.json")));
    CHECK(has(QStringLiteral("工位1.calib.json")));
    CHECK_FALSE(has(QStringLiteral("other.json")));
    CHECK(has(QStringLiteral("config/users.json")));

    DiagSources none;
    none.strLogsDir = root.filePath(QStringLiteral("nope"));
    none.strCrashDir = root.filePath(QStringLiteral("nope2"));
    none.strRecipePath = QString();
    none.strConfigDir = root.filePath(QStringLiteral("nope3"));
    CHECK(collectDiagFiles(none).isEmpty());
}

TEST_CASE("DiagBundle: 目录名与环境文本") {
    CHECK(diagDirName(QDateTime(QDate(2026, 9, 16), QTime(0, 40))) == QStringLiteral("diag-20260916-0040"));
    const QString strEnv = diagEnvText(QStringLiteral("Quartz 工业视觉  v0.1\n构建：abc"));
    CHECK(strEnv.contains(QStringLiteral("v0.1")));
    CHECK(strEnv.contains(QStringLiteral("操作系统：")));
    CHECK(strEnv.contains(QStringLiteral("CPU 架构：")));
    CHECK(strEnv.contains(QStringLiteral("导出时间：")));
}

TEST_CASE("DiagBundle: 落盘——前缀目录名不互相盖，env.txt 与 files.txt 都在，拷不动的记进清单不中断") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir root(tmp.path());
    touch(root.filePath(QStringLiteral("a/users.json")), "A");
    touch(root.filePath(QStringLiteral("b/users.json")), "B");
    const QString strOut = root.filePath(QStringLiteral("out/diag-x"));
    QString strErr;
    REQUIRE(writeDiagBundle(strOut, {root.filePath(QStringLiteral("a/users.json")), root.filePath(QStringLiteral("b/users.json")),
                                     root.filePath(QStringLiteral("missing/none.log"))},
                            QStringLiteral("env"), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(QFile::exists(QDir(strOut).filePath(QStringLiteral("a_users.json"))));
    CHECK(QFile::exists(QDir(strOut).filePath(QStringLiteral("b_users.json"))));
    CHECK(QFile::exists(QDir(strOut).filePath(QStringLiteral("env.txt"))));
    QFile fileList(QDir(strOut).filePath(QStringLiteral("files.txt")));
    REQUIRE(fileList.open(QIODevice::ReadOnly));
    const QString strList = QString::fromUtf8(fileList.readAll());
    CHECK(strList.contains(QStringLiteral("未能拷贝")));
    CHECK(strList.contains(QStringLiteral("none.log")));
}
