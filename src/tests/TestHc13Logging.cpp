// 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-4）：日志级别可配、日志按天滚、归档保留。
// 按天滚用直接构造的 RotatingFileSink + 手写时刻的日志条目测（不碰进程唯一的 Logger、不等到半夜）
#include <doctest/doctest.h>

#include "CommandLine.h"
#include "Logger.h"

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace quartz::foundation;

namespace {

// 20261021 ZJH 某一天某时某分的时刻（本地）
qint64 msAt(const QDate& d, int nHour, int nMinute) { return QDateTime(d, QTime(nHour, nMinute)).toMSecsSinceEpoch(); }

// 20261021 ZJH 一条日志
LogEntry entryAt(qint64 nTsMs, const QString& strText) {
    LogEntry e;
    e.nTsMs = nTsMs;
    e.level = LogLevel::Info;
    e.strModule = QStringLiteral("t");
    e.strThread = QStringLiteral("main");
    e.strText = strText;
    return e;
}

// 20261021 ZJH 读文件全部文字
QString readText(const QString& strPath) {
    QFile f(strPath);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// 20261021 ZJH 建一个空文件（归档保留的夹具）
void touch(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("x\n");
}

}   // namespace

TEST_CASE("HC13-log-level-arg: --log-level beats QUARTZ_LOG_LEVEL beats Info; unknown text is rejected on the command line") {
    LogLevel e = LogLevel::Info;
    CHECK(quartz::app::logLevelFromText(QStringLiteral("DEBUG"), &e));
    CHECK(e == LogLevel::Debug);
    CHECK(quartz::app::logLevelFromText(QStringLiteral(" warning "), &e));
    CHECK(e == LogLevel::Warn);
    CHECK_FALSE(quartz::app::logLevelFromText(QStringLiteral("loud"), &e));
    QString strFrom;
    CHECK(quartz::app::resolveLogLevel(QStringLiteral("trace"), QStringLiteral("error"), &strFrom) == LogLevel::Trace);
    CHECK(strFrom == QStringLiteral("--log-level"));
    CHECK(quartz::app::resolveLogLevel(QString(), QStringLiteral("error"), &strFrom) == LogLevel::Error);
    CHECK(strFrom == QStringLiteral("QUARTZ_LOG_LEVEL"));
    CHECK(quartz::app::resolveLogLevel(QString(), QStringLiteral("loud"), &strFrom) == LogLevel::Info);   // 20261021 ZJH 环境变量认不出：当没设
    const quartz::app::CommandLineOptions ok = quartz::app::parseCommandLine({QStringLiteral("quartz"), QStringLiteral("--log-level"), QStringLiteral("Debug")});
    CHECK(ok.bValid);
    CHECK(ok.strLogLevel == QStringLiteral("debug"));
    const quartz::app::CommandLineOptions bad = quartz::app::parseCommandLine({QStringLiteral("quartz"), QStringLiteral("--log-level"), QStringLiteral("loud")});
    CHECK_FALSE(bad.bValid);                                                    // 20261021 ZJH 命令行拼错：按用法错退出（不悄悄退回 Info）
    CHECK(bad.strError.contains(QStringLiteral("--log-level")));
}

TEST_CASE("HC13-log-daily-rollover: crossing midnight archives the day's files under its date and keeps quartz.log current") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QDate dYesterday = QDate::currentDate().addDays(-1);   // 20261021 ZJH 「昨天」
    const QDate dToday = QDate::currentDate();
    {
        RotatingFileSink sink(dir.path(), QStringLiteral("q"), 60, 3, 30, 200);   // 20261021 ZJH 60 字节就按大小滚（造当天的 q.1.log）
        for (int i = 0; i < 4; ++i) {
            const LogEntry e = entryAt(msAt(dYesterday, 23, 50 + i), QStringLiteral("yesterday-%1").arg(i));
            sink.write(e, formatLogLine(e));
        }
        CHECK(QFile::exists(dir.filePath(QStringLiteral("q.1.log"))));   // 20261021 ZJH 当天已经按大小滚过
        const LogEntry eToday = entryAt(msAt(dToday, 0, 1), QStringLiteral("today-0"));   // 20261021 ZJH 过了零点的第一行
        sink.write(eToday, formatLogLine(eToday));
        sink.flush();
    }
    const QString strDay = dYesterday.toString(QStringLiteral("yyyy-MM-dd"));
    const QString strArchive = dir.filePath(QStringLiteral("q.%1.log").arg(strDay));
    REQUIRE(QFile::exists(strArchive));                                          // 20261021 ZJH 昨天的当前文件归档成带日期的
    CHECK(QFile::exists(dir.filePath(QStringLiteral("q.%1.1.log").arg(strDay))));   // 20261021 ZJH 昨天按大小滚出来的也一起归档
    CHECK_FALSE(QFile::exists(dir.filePath(QStringLiteral("q.1.log"))));         // 20261021 ZJH 大小滚动的号从今天重新起
    // 20261021 ZJH 昨天最后几行在昨天的归档里（60 字节一行就按大小滚：行落在 q.<日期>.log 还是 .1 / .2 取决于滚了几次，合起来看）
    QString strDayAll;   // 20261021 ZJH 昨天全部归档的内容
    for (const QString& strName : QDir(dir.path()).entryList({QStringLiteral("q.%1*.log").arg(strDay)}, QDir::Files)) strDayAll += readText(dir.filePath(strName));
    CHECK(strDayAll.contains(QStringLiteral("yesterday-3")));
    CHECK(strDayAll.contains(QStringLiteral("yesterday-2")));
    const QString strCurrent = readText(dir.filePath(QStringLiteral("q.log")));
    CHECK(strCurrent.contains(QStringLiteral("today-0")));                       // 20261021 ZJH 今天的在 q.log
    CHECK_FALSE(strCurrent.contains(QStringLiteral("yesterday")));
}

TEST_CASE("HC13-log-restart-next-day: a quartz.log left from yesterday is archived on the first line written today") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QDate dYesterday = QDate::currentDate().addDays(-1);
    const QString strCurrent = dir.filePath(QStringLiteral("q.log"));
    {
        QFile f(strCurrent);                                                      // 20261021 ZJH 昨天停机时留下的 q.log
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("left-over\n");
        f.close();
        REQUIRE(f.open(QIODevice::ReadWrite));
        REQUIRE(f.setFileTime(QDateTime(dYesterday, QTime(18, 0)), QFileDevice::FileModificationTime));   // 20261021 ZJH 修改时刻 = 昨天
    }
    {
        RotatingFileSink sink(dir.path(), QStringLiteral("q"), 1 << 20, 3, 30, 200);
        const LogEntry e = entryAt(QDateTime::currentMSecsSinceEpoch(), QStringLiteral("today-first"));
        sink.write(e, formatLogLine(e));
        sink.flush();
    }
    CHECK(readText(dir.filePath(QStringLiteral("q.%1.log").arg(dYesterday.toString(QStringLiteral("yyyy-MM-dd"))))).contains(QStringLiteral("left-over")));
    CHECK(readText(strCurrent).contains(QStringLiteral("today-first")));
    CHECK_FALSE(readText(strCurrent).contains(QStringLiteral("left-over")));
}

TEST_CASE("HC13-log-retention: dated archives past the retention window or over the count cap are removed; size-rotated files are left alone") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QDate dToday = QDate::currentDate();
    const auto archive = [&dir](const QDate& d, const QString& strTail) { return dir.filePath(QStringLiteral("q.%1%2.log").arg(d.toString(QStringLiteral("yyyy-MM-dd")), strTail)); };
    touch(archive(dToday.addDays(-40), QString()));        // 20261021 ZJH 40 天前：删
    touch(archive(dToday.addDays(-40), QStringLiteral(".2")));   // 20261021 ZJH 40 天前大小滚动的归档：删
    touch(archive(dToday.addDays(-5), QString()));         // 20261021 ZJH 5 天前：留
    touch(archive(dToday.addDays(-4), QStringLiteral("-2")));    // 20261021 ZJH 同一天第二次归档（带序号）：留
    touch(dir.filePath(QStringLiteral("q.3.log")));        // 20261021 ZJH 大小滚动的当前档：不归它管
    touch(dir.filePath(QStringLiteral("other.2026-01-01.log")));   // 20261021 ZJH 别人的文件：不碰
    { RotatingFileSink sink(dir.path(), QStringLiteral("q"), 1 << 20, 3, 30, 200); }   // 20261021 ZJH 起来就删一遍
    CHECK_FALSE(QFile::exists(archive(dToday.addDays(-40), QString())));
    CHECK_FALSE(QFile::exists(archive(dToday.addDays(-40), QStringLiteral(".2"))));
    CHECK(QFile::exists(archive(dToday.addDays(-5), QString())));
    CHECK(QFile::exists(archive(dToday.addDays(-4), QStringLiteral("-2"))));
    CHECK(QFile::exists(dir.filePath(QStringLiteral("q.3.log"))));
    CHECK(QFile::exists(dir.filePath(QStringLiteral("other.2026-01-01.log"))));
    SUBCASE("count cap keeps the newest") {
        for (int i = 1; i <= 3; ++i) touch(archive(dToday.addDays(-i), QString()));   // 20261021 ZJH 再来三份：共 5 份
        { RotatingFileSink sink(dir.path(), QStringLiteral("q"), 1 << 20, 3, 30, 3); }   // 20261021 ZJH 上限 3
        CHECK_FALSE(QFile::exists(archive(dToday.addDays(-5), QString())));   // 20261021 ZJH 最旧的两份删了
        CHECK_FALSE(QFile::exists(archive(dToday.addDays(-4), QStringLiteral("-2"))));
        CHECK(QFile::exists(archive(dToday.addDays(-1), QString())));
    }
    SUBCASE("retention 0 keeps the old size-only behaviour") {
        touch(archive(dToday.addDays(-400), QString()));
        { RotatingFileSink sink(dir.path(), QStringLiteral("q"), 1 << 20, 3, 0, 200); }   // 20261021 ZJH 不按天：不删任何东西
        CHECK(QFile::exists(archive(dToday.addDays(-400), QString())));
    }
}
