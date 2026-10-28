#include "SoakVerdict.h"
#include <doctest/doctest.h>

using namespace quartz::app;

static QVector<SoakSample> healthy(int n) {
    QVector<SoakSample> v;
    for (int i = 0; i < n; ++i) {
        SoakSample s; s.nTsMs = i * 10000; s.nFrames = 90ull * (i + 1); s.nLostPacket = 0; s.nPoolFailed = 0; s.nPoolPeak = 3;
        s.nQueueDropped = 2ull * (i + 1); s.nQueueExpired = 0; s.nQueuePeak = 2; s.nMaxAgeUs = 120000; s.nRssBytes = 200000000ull + i * 1000; s.nWatchdogAlarms = 0; s.nCrashDirs = 0;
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

// 20260905 ZJH S2-b 终审修复波（I5）：判据④新分支——nMaxAgeUs 全程正常（沿用 healthy() 的 120000，远低于
// 500000 上限），但过期帧持续累积。60 条样本，nQueueExpired = 5*(i+1)（与既有 nQueueDropped = 2*(i+1)
// 同款累计写法）：末样本减首样本的增量 = 5*59 = 295，总帧数 = 90*60 = 5400，295/5400 ≈ 5.46%，远超
// 0.1% 阈值——过期帧占比这一半必须能独立把判据④判失败，不依赖帧龄峰值同时越界
TEST_CASE("过期帧占比超千分之一判失败") {
    auto v = healthy(60);
    for (int i = 0; i < 60; ++i) v[i].nQueueExpired = 5ull * (i + 1);
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);
    // 20260906 ZJH 修复轮 2（M5）：只断言 bPass 为假还不够精确——万一以后有人不小心把这条用例的失败原因
    // 从"过期帧占比"改错成别的判据，CHECK_FALSE(r.bPass) 照样能过，测不出回归。钉死失败原因文案里含"过期"
    // 两个字（实际文案见 SoakVerdict.cpp 的 "过期帧占比 %1%（增量 %2 / 总帧 %3）达到或超过 0.1% 阈值"）
    CHECK(r.lstFailures.join(' ').contains("过期"));
}

// 20261021 ZJH HC13-P4（设计 R4-1）：判据⑤看私有提交——工作集被系统回收回落时，私有提交还在涨，原来会判过（看的是工作集）
TEST_CASE("HC13-soak-private-bytes: criterion 5 follows private bytes when they are sampled") {
    auto v = healthy(60);
    for (int i = 0; i < 60; ++i) {
        v[i].nRssBytes = 200000000ull - i * 100000ull;                       // 20261021 ZJH 工作集一路回落（系统在回收）
        v[i].nPrivateBytes = 300000000ull + (i >= 30 ? (i - 30) * 1000000ull : 0);   // 20261021 ZJH 私有提交第 5 分钟后涨了 +10%
    }
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);                                                     // 20261021 ZJH 看私有提交：判泄漏
    CHECK(r.lstFailures.join(' ').contains(QStringLiteral("私有提交")));
    CHECK(r.strSummary.contains(QStringLiteral("私有提交")));
    auto w = healthy(60);                                                     // 20261021 ZJH 没采私有提交（老采样）：退回工作集，健康序列照样过
    const SoakVerdict r2 = soakVerdict(w, 500000);
    CHECK(r2.bPass);
    CHECK(r2.strSummary.contains(QStringLiteral("工作集")));
}

// 20261021 ZJH HC13-P4：判据②把采集队列满丢的（SPSC）也算进去——池从没借空、但采集队列一直满着丢帧，原来判过
TEST_CASE("HC13-soak-spsc-counted: criterion 2 counts lock-free queue drops as acquisition losses") {
    auto v = healthy(60);
    v.last().nSpscDropped = 50;                                               // 20261021 ZJH 50 / 5400 ≈ 0.9%
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);
    CHECK(r.lstFailures.join(' ').contains(QStringLiteral("采集队列满")));
    CHECK(soakVerdict(healthy(60), 500000).bPass);                            // 20261021 ZJH 没丢：照过
}
