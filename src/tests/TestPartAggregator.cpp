// 20260913 ZJH HC6-T1：件号汇总。七组判据各照住一个设计选择——
//   ① 凑齐就出判定，不必等超时；
//   ② 缺席工位按策略判，**缺省「没被证明合格 = 不合格」**（架构文档 §16-4 的待裁定项）；
//   ③ 另一档策略只看已到的工位，两档要能拉开；
//   ④ 判定发出后迟到的记录**不崩、不重发、不静默丢**；
//   ⑤ 待汇总表有上界，满了淘汰最旧的**并出判定**（不是无声丢掉）；
//   ⑥ 件号 0（未知）不进汇总，单独计数；
//   ⑦ 多线程并发喂同一件的不同工位，判定**恰好出一次**。
// 超时全部靠 tick() 喂时间，用例是确定性的——不睡一秒。
#include "PartAggregator.h"
#include <doctest/doctest.h>
#include <QMutex>
#include <QThread>
#include <QVector>
#include <atomic>

using namespace quartz::link;
using namespace quartz::vision;

namespace {

RunRecord recOf(const QString& strStation, quint64 nPartNo, bool bOk, qint64 nDoneUs = 0) {
    RunRecord r;
    r.strStation = strStation;
    r.nPartNo = nPartNo;
    r.bOk = bOk;
    r.nDoneTsUs = nDoneUs;
    return r;
}

// 收判定，线程安全（用例 ⑦ 要并发喂）
struct Sink {
    mutable QMutex m;
    QVector<PartVerdict> vec;
    PartAggregator::VerdictFn fn() {
        return [this](const PartVerdict& v) { QMutexLocker l(&m); vec.push_back(v); };
    }
    int count() const { QMutexLocker l(&m); return static_cast<int>(vec.size()); }
    PartVerdict at(int i) const { QMutexLocker l(&m); return vec.at(i); }
};

PartAggregator::Config cfgOf(const QStringList& lst, int nTimeoutMs = 2000) {
    PartAggregator::Config c;
    c.lstStations = lst;
    c.nTimeoutMs = nTimeoutMs;
    return c;
}

}

TEST_CASE("件号汇总 ①: 三工位凑齐即出判定，不必等超时") {
    Sink sink;
    PartAggregator agg(cfgOf({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));
    agg.setVerdictSink(sink.fn());

    agg.submit(recOf(QStringLiteral("A"), 100, true, 1000));
    CHECK(sink.count() == 0);                       // 还没齐
    agg.submit(recOf(QStringLiteral("B"), 100, true, 3000));
    CHECK(sink.count() == 0);
    agg.submit(recOf(QStringLiteral("C"), 100, true, 6000));
    REQUIRE(sink.count() == 1);                     // 第三条一到就出，不等 tick

    const PartVerdict v = sink.at(0);
    CHECK(v.nPartKey == 100);
    CHECK(v.bOk);
    CHECK_FALSE(v.bTimedOut);
    CHECK(v.lstMissing.isEmpty());
    CHECK(v.lstNotOk.isEmpty());
    CHECK(v.nReported == 3);
    CHECK(v.nExpected == 3);
    CHECK(v.nSpanUs == 5000);                       // 6000 − 1000，第一条到出判定的跨度
    CHECK(agg.pendingCount() == 0);                 // 结算完不占地方
    CHECK(agg.stats().nComplete == 1);

    // 有一个工位判不合格 ⇒ 全线不合格，且点名是谁
    agg.submit(recOf(QStringLiteral("A"), 101, true, 0));
    agg.submit(recOf(QStringLiteral("B"), 101, false, 0));
    agg.submit(recOf(QStringLiteral("C"), 101, true, 0));
    REQUIRE(sink.count() == 2);
    const PartVerdict v2 = sink.at(1);
    CHECK_FALSE(v2.bOk);
    REQUIRE(v2.lstNotOk.size() == 1);
    CHECK(v2.lstNotOk.first() == QStringLiteral("B"));
}

TEST_CASE("件号汇总 ②: 缺席工位超时出判定，缺省判不合格并点名") {
    // 20260913 ZJH 架构文档 §16-4 的待裁定项，本设计缺省 MissingIsNg：
    // 一个工件某个工位没有给出结论，就不能说它是好的——放行等于让未经检测的件流到下一道
    Sink sink;
    PartAggregator agg(cfgOf({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}, 2000));
    agg.setVerdictSink(sink.fn());

    agg.submit(recOf(QStringLiteral("A"), 200, true, 0));
    agg.submit(recOf(QStringLiteral("C"), 200, true, 1000));
    agg.tick(1'999'000);                            // 差一点点，还不到 2000 ms
    CHECK(sink.count() == 0);
    agg.tick(2'000'000);                            // 正好到点
    REQUIRE(sink.count() == 1);

    const PartVerdict v = sink.at(0);
    CHECK(v.bTimedOut);
    CHECK_FALSE(v.bOk);                             // 缺席即不合格
    REQUIRE(v.lstMissing.size() == 1);
    CHECK(v.lstMissing.first() == QStringLiteral("B"));
    CHECK(v.lstNotOk.isEmpty());                    // B 不是「判坏了」，是「没到」——两回事
    CHECK(v.nReported == 2);
    CHECK(v.nExpected == 3);
    CHECK(agg.stats().nTimedOut == 1);
    CHECK(agg.pendingCount() == 0);
}

TEST_CASE("件号汇总 ③: 另一档策略只看已到的工位") {
    PartAggregator::Config cfg = cfgOf({QStringLiteral("A"), QStringLiteral("B")}, 1000);
    cfg.missing = MissingPolicy::MissingIsIgnored;
    Sink sink;
    PartAggregator agg(cfg);
    agg.setVerdictSink(sink.fn());

    agg.submit(recOf(QStringLiteral("A"), 300, true, 0));
    agg.tick(1'000'000);
    REQUIRE(sink.count() == 1);
    const PartVerdict v = sink.at(0);
    CHECK(v.bOk);                                   // 同样的输入，缺省策略下会是 false
    CHECK(v.bTimedOut);
    REQUIRE(v.lstMissing.size() == 1);              // 仍然点名谁没到，只是不因此判坏
    CHECK(v.lstMissing.first() == QStringLiteral("B"));
}

TEST_CASE("件号汇总 ④: 判定发出后迟到的记录不崩、不重发、计数可见") {
    // 20260913 ZJH 某工位偶发卡顿是现场常态：判定已经发过了，那条记录才到
    Sink sink;
    PartAggregator agg(cfgOf({QStringLiteral("A"), QStringLiteral("B")}, 1000));
    agg.setVerdictSink(sink.fn());

    agg.submit(recOf(QStringLiteral("A"), 400, true, 0));
    agg.tick(1'000'000);                            // 超时出判定（B 缺席）
    REQUIRE(sink.count() == 1);

    agg.submit(recOf(QStringLiteral("B"), 400, true, 1'200'000));   // B 迟到
    CHECK(sink.count() == 1);                       // **不重发**
    CHECK(agg.stats().nLate == 1);                  // 但计数看得见
    CHECK(agg.pendingCount() == 0);                 // 也没把它当成新的一件留在表里
}

TEST_CASE("件号汇总 ⑤: 待汇总表有上界，满了淘汰最旧的并出判定") {
    PartAggregator::Config cfg = cfgOf({QStringLiteral("A"), QStringLiteral("B")}, 100000);
    cfg.nMaxPending = 4;
    Sink sink;
    PartAggregator agg(cfg);
    agg.setVerdictSink(sink.fn());

    // 只喂 A，件件都凑不齐——这正是「某工位卡死」的样子
    for (int i = 1; i <= 10; ++i) {
        agg.submit(recOf(QStringLiteral("A"), static_cast<quint64>(i), true, i * 1000));
    }
    // 20260913 ZJH 有上界：不管灌多少，待汇总数不许超过配置值
    CHECK(agg.pendingCount() <= cfg.nMaxPending);
    // 被淘汰的件**出过判定**（超时路径），不是无声丢掉
    CHECK(agg.stats().nEvicted > 0);
    CHECK(sink.count() == static_cast<int>(agg.stats().nEvicted));
    // 淘汰的是**最旧**的：第一条判定必然是件号 1
    REQUIRE(sink.count() >= 1);
    CHECK(sink.at(0).nPartKey == 1);
    CHECK(sink.at(0).bTimedOut);
    CHECK_FALSE(sink.at(0).bOk);                    // 缺 B，缺省策略判不合格
}

TEST_CASE("件号汇总 ⑥: 件号 0（未知）不进汇总，单独计数") {
    // 20260913 ZJH abi::Frame 的约定是 0 表示未知。这种记录无从判断哪几条属于同一件；
    // 现场看到这个数在涨说明件号源没配——该被看见的配置问题，不该被悄悄吞掉
    Sink sink;
    PartAggregator agg(cfgOf({QStringLiteral("A")}));
    agg.setVerdictSink(sink.fn());

    agg.submit(recOf(QStringLiteral("A"), 0, true, 0));
    agg.submit(recOf(QStringLiteral("A"), 0, false, 0));
    CHECK(sink.count() == 0);
    CHECK(agg.stats().nNoPartNo == 2);
    CHECK(agg.stats().nParts == 0);
    CHECK(agg.pendingCount() == 0);
}

TEST_CASE("件号汇总 ⑦: 并发喂同一件的不同工位，判定恰好出一次") {
    // 20260913 ZJH 各工位线程会并发 submit 同一件。判定多出一次 = PLC 收到两个互相矛盾的信号；
    // 少出一次 = 那一件永远没有结论。两种都不可接受
    const int nStations = 8;
    QStringList lst;
    for (int i = 0; i < nStations; ++i) lst << QStringLiteral("S%1").arg(i);
    Sink sink;
    PartAggregator agg(cfgOf(lst));
    agg.setVerdictSink(sink.fn());

    std::atomic<int> nReady{0};
    QVector<QThread*> vecT;
    for (int i = 0; i < nStations; ++i) {
        QThread* p = QThread::create([&agg, &nReady, i, nStations] {
            ++nReady;
            while (nReady.load() < nStations) QThread::yieldCurrentThread();   // 尽量同时开跑
            for (quint64 nPart = 1; nPart <= 50; ++nPart) {
                agg.submit(recOf(QStringLiteral("S%1").arg(i), nPart, true, static_cast<qint64>(nPart) * 1000));
            }
        });
        vecT.push_back(p);
        p->start();
    }
    for (QThread* p : vecT) { p->wait(); delete p; }

    // 50 件、每件 8 个工位全到 ⇒ 恰好 50 条判定，一条不多一条不少
    CHECK(sink.count() == 50);
    CHECK(agg.stats().nComplete == 50);
    CHECK(agg.stats().nLate == 0);
    CHECK(agg.pendingCount() == 0);
}
