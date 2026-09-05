#include "SoakVerdict.h"
#include <doctest/doctest.h>

using namespace quartz::app;

static QVector<SoakSample> healthy(int n) {
    QVector<SoakSample> v;
    for (int i = 0; i < n; ++i) {
        SoakSample s; s.nTsMs = i * 10000; s.nFrames = 90ull * (i + 1); s.nLostPacket = 0; s.nPoolFailed = 0; s.nPoolPeak = 3;
        s.nQueueDropped = 2ull * (i + 1); s.nQueuePeak = 2; s.nMaxAgeUs = 120000; s.nRssBytes = 200000000ull + i * 1000; s.nWatchdogAlarms = 0; s.nCrashDirs = 0;
        v.push_back(s);
    }
    return v;
}

TEST_CASE("健康序列全部通过") {
    const SoakVerdict r = soakVerdict(healthy(360), 500000);
    CHECK(r.bPass);
    CHECK(r.lstFailures.isEmpty());
    CHECK(r.strSummary.contains(QStringLiteral("帧")));
}

TEST_CASE("崩溃目录增加判失败") {
    auto v = healthy(60); v.last().nCrashDirs = 1;
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);
    CHECK(r.lstFailures.size() == 1);
}

TEST_CASE("队列丢弃加速判失败，匀速通过") {
    auto v = healthy(60);
    for (int i = 30; i < 60; ++i) v[i].nQueueDropped = v[29].nQueueDropped + 10ull * (i - 29);   // 后半段增量 300 vs 前半段 60
    CHECK_FALSE(soakVerdict(v, 500000).bPass);
    CHECK(soakVerdict(healthy(60), 500000).bPass);
}

TEST_CASE("RSS 从第 5 分钟起增长超过 5% 判失败") {
    auto v = healthy(60);                                   // 60 × 10 s = 10 分钟
    for (int i = 30; i < 60; ++i) v[i].nRssBytes = 200000000ull + (i - 30) * 1000000ull;   // 末值 +15%
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);
}

TEST_CASE("帧龄超上限与看门狗 Alarm 各判失败") {
    auto a = healthy(30); a[10].nMaxAgeUs = 600000;
    CHECK_FALSE(soakVerdict(a, 500000).bPass);
    auto b = healthy(30); b.last().nWatchdogAlarms = 1;
    CHECK_FALSE(soakVerdict(b, 500000).bPass);
}
