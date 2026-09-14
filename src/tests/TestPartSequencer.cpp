// 20260914 ZJH HC9-T1：硬触发从机的件号发号器（架构文档 §8.6）。
//
// 压舱的是 ①：**没对齐过就发 0**。硬触发的工位是相机自己被 Line0 打出来的，主机发不了
// 触发，于是那些帧上的件号只能由从机自己给。给之前必须先与主机对齐——
// 瞎猜一个起点的话，猜出来的号与主机对不上，而件号汇总会把「对不上的号」当成另一件，
// 结果是全线判定全是「缺席」，那比干脆说「未知」难查得多。
#include <doctest/doctest.h>
#include "PartSequencer.h"
#include <QThread>
#include <QVector>
#include <atomic>
#include <set>

using namespace quartz::link;

TEST_CASE("发号器 ①: 没对齐过就发 0（未知），不瞎猜起点") {
    PartSequencer seq;
    CHECK_FALSE(seq.hasBase());
    CHECK(seq.next() == 0u);
    CHECK(seq.next() == 0u);
    CHECK(seq.issuedCount() == 0u);       // 0 不算发出去过一个号
    CHECK(seq.lastIssued() == 0u);
}

TEST_CASE("发号器 ②: 对齐之后从基准开始连号") {
    PartSequencer seq;
    seq.setBase(100);
    CHECK(seq.hasBase());
    CHECK(seq.next() == 100u);
    CHECK(seq.next() == 101u);
    CHECK(seq.next() == 102u);
    CHECK(seq.lastIssued() == 102u);
    CHECK(seq.issuedCount() == 3u);
}

TEST_CASE("发号器 ③: 重新对齐会覆盖当前进度") {
    // 20260914 ZJH 复位的语义就是「从现在起重新数」。不覆盖的话，复位之后从机还在用
    // 旧的号往下走，而主机以为它已经跟上了——那正是复位要解决的问题本身
    PartSequencer seq;
    seq.setBase(100);
    seq.next(); seq.next();
    seq.setBase(500);
    CHECK(seq.next() == 500u);
    CHECK(seq.issuedCount() == 1u);       // 计数跟着基准一起归零
}

TEST_CASE("发号器 ④: 传 0 是撤销对齐") {
    PartSequencer seq;
    seq.setBase(7);
    CHECK(seq.next() == 7u);
    seq.setBase(0);
    CHECK_FALSE(seq.hasBase());
    CHECK(seq.next() == 0u);
}

TEST_CASE("发号器 ⑤: 并发取号不重不漏") {
    // 20260914 ZJH next() 在相机回调线程上调、setBase() 在链路线程上调，所以它带锁。
    // 一台相机喂多个工位时扇出是同一帧、只取一次号，但多相机场景下多条采集线程会同时取——
    // 重号的话两件会被汇总成一件，漏号的话中间那件永远凑不齐
    PartSequencer seq;
    seq.setBase(1);
    constexpr int kThreads = 4, kPerThread = 500;
    QVector<QVector<quint64>> vecGot(kThreads);
    QVector<QThread*> vecThreads;
    std::atomic<int> nReady{0};
    for (int t = 0; t < kThreads; ++t) {
        QThread* pT = QThread::create([&seq, &vecGot, &nReady, t] {
            ++nReady;
            while (nReady.load() < kThreads) {}          // 尽量让四条线程同时开抢
            for (int i = 0; i < kPerThread; ++i) vecGot[t].push_back(seq.next());
        });
        vecThreads.push_back(pT);
        pT->start();
    }
    for (QThread* pT : vecThreads) { pT->wait(); delete pT; }

    std::set<quint64> setAll;
    for (const QVector<quint64>& v : vecGot) for (quint64 n : v) setAll.insert(n);
    CHECK(setAll.size() == static_cast<size_t>(kThreads * kPerThread));   // 不重
    CHECK(*setAll.begin() == 1u);                                          // 从基准起
    CHECK(*setAll.rbegin() == static_cast<quint64>(kThreads * kPerThread));   // 连续，不漏
    CHECK(seq.issuedCount() == static_cast<quint64>(kThreads * kPerThread));
}
