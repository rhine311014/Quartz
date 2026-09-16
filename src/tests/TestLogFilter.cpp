// 20260915 ZJH M3-T5：日志面板的行筛选——按级别标记与关键字，保持原顺序
#include <doctest/doctest.h>
#include "LogFilter.h"
using namespace quartz::ui;

TEST_CASE("LogFilter: 按级别标记筛，关键字不分大小写，顺序不变") {
    const QStringList lines = {
        QStringLiteral("2026-09-15 00:00:01.000 [INFO ] [Camera] [main] Sim1 opened"),
        QStringLiteral("2026-09-15 00:00:02.000 [WARN ] [SimCamera] [grab] skip size"),
        QStringLiteral("2026-09-15 00:00:03.000 [ERROR] [Link] [main] 从机 B 超时"),
        QStringLiteral("2026-09-15 00:00:04.000 [DEBUG] [x] [main] noise"),
        QStringLiteral("2026-09-15 00:00:05.000 [FATAL] [Guard] [main] crash"),
    };
    CHECK(filterLogLines(lines, LogLevelFilter::All).size() == 5);
    const QStringList warn = filterLogLines(lines, LogLevelFilter::WarnAndUp);
    REQUIRE(warn.size() == 3);
    CHECK(warn[0].contains("[WARN ]")); CHECK(warn[1].contains("[ERROR]")); CHECK(warn[2].contains("[FATAL]"));
    const QStringList err = filterLogLines(lines, LogLevelFilter::ErrorOnly);
    CHECK(err.size() == 2);
    CHECK(filterLogLines(lines, LogLevelFilter::All, QStringLiteral("sim1")).size() == 1);   // 不分大小写
    CHECK(filterLogLines(lines, LogLevelFilter::WarnAndUp, QStringLiteral("从机")).size() == 1);
    CHECK(filterLogLines({}, LogLevelFilter::All).isEmpty());
    CHECK(logLevelFilterName(LogLevelFilter::WarnAndUp) == "警告及以上");
}
