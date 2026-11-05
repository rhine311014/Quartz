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

// 20261029 ZJH 审核 S4：到达时刻不再挂在记录上（nDoneTsUs 是出记录那台机自己的时钟），改由 submit 的第二个参数按主机时钟给
RunRecord recOf(const QString& strStation, quint64 nPartNo, bool bOk) {
    RunRecord r;
    r.strStation = strStation;
    r.nPartNo = nPartNo;
    r.bOk = bOk;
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

    agg.submit(recOf(QStringLiteral("A"), 100, true), 1000);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    CHECK(sink.count() == 0);                       // 还没齐
    agg.submit(recOf(QStringLiteral("B"), 100, true), 3000);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    CHECK(sink.count() == 0);
    agg.submit(recOf(QStringLiteral("C"), 100, true), 6000);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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
    agg.submit(recOf(QStringLiteral("A"), 101, true), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    agg.submit(recOf(QStringLiteral("B"), 101, false), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    agg.submit(recOf(QStringLiteral("C"), 101, true), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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

    agg.submit(recOf(QStringLiteral("A"), 200, true), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    agg.submit(recOf(QStringLiteral("C"), 200, true), 1000);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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

    agg.submit(recOf(QStringLiteral("A"), 300, true), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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

    agg.submit(recOf(QStringLiteral("A"), 400, true), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    agg.tick(1'000'000);                            // 超时出判定（B 缺席）
    REQUIRE(sink.count() == 1);

    agg.submit(recOf(QStringLiteral("B"), 400, true), 1'200'000);   // B 迟到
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
        agg.submit(recOf(QStringLiteral("A"), static_cast<quint64>(i), true), i * 1000);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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

    agg.submit(recOf(QStringLiteral("A"), 0, true), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
    agg.submit(recOf(QStringLiteral("A"), 0, false), 0);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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
                agg.submit(recOf(QStringLiteral("S%1").arg(i), nPart, true), static_cast<qint64>(nPart) * 1000);   // 20261029 ZJH 第二个参数：主机时钟上的到达时刻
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

TEST_CASE("审核 S4 件号汇总 ⑧: 超时与跨度只按交进来的到达时刻算，记录自带的完成时刻（可能是从机时钟）一概不看") {
    // 20261029 ZJH 远程记录的 nDoneTsUs 是从机自己的单调时钟，与主机差一个任意的开机时差。
    // 这里把它写成离到达时刻一小时远的两个极端（远早于 / 远晚于），超时与跨度必须照样按到达时刻算
    Sink sink;                                                                          // 20261029 ZJH 收判定
    PartAggregator agg(cfgOf({QStringLiteral("A"), QStringLiteral("B")}, 2000));        // 20261029 ZJH 两工位、2 s 窗口
    agg.setVerdictSink(sink.fn());                                                      // 20261029 ZJH 接判定
    constexpr qint64 kHourUs = 3600LL * 1000 * 1000;                                    // 20261029 ZJH 一小时（微秒）

    RunRecord recBehind = recOf(QStringLiteral("A"), 800, true);                        // 20261029 ZJH 件 800：从机时钟远早于主机
    recBehind.nDoneTsUs = 10'000'000 - kHourUs;                                         // 20261029 ZJH 从机时钟上的完成时刻
    agg.submit(recBehind, 10'000'000);                                                  // 20261029 ZJH 主机时钟 10 s 时到达
    RunRecord recAhead = recOf(QStringLiteral("A"), 801, true);                         // 20261029 ZJH 件 801：从机时钟远晚于主机
    recAhead.nDoneTsUs = 10'500'000 + kHourUs;                                          // 20261029 ZJH 从机时钟上的完成时刻
    agg.submit(recAhead, 10'500'000);                                                   // 20261029 ZJH 主机时钟 10.5 s 时到达

    agg.tick(11'999'999);                                                               // 20261029 ZJH 件 800 到达后差 1 µs 满窗口
    CHECK(sink.count() == 0);                                                           // 20261029 ZJH 谁都还没超时（原实现：件 800 当场超时）
    agg.tick(12'000'000);                                                               // 20261029 ZJH 件 800 正好满窗口
    REQUIRE(sink.count() == 1);                                                         // 20261029 ZJH 只有件 800 超时
    CHECK(sink.at(0).nPartKey == 800);
    CHECK(sink.at(0).bTimedOut);
    CHECK(sink.at(0).nSpanUs == 2'000'000);                                             // 20261029 ZJH 跨度两端都是主机时钟
    agg.tick(12'500'000);                                                               // 20261029 ZJH 件 801 正好满窗口（原实现：永不超时）
    REQUIRE(sink.count() == 2);
    CHECK(sink.at(1).nPartKey == 801);
    CHECK(sink.at(1).bTimedOut);
    CHECK(sink.at(1).nSpanUs == 2'000'000);

    // 20261029 ZJH 凑齐路径的跨度同样按到达时刻：A 在 20 s、B 在 20.3 s 到，完成时刻随便写
    RunRecord recA = recOf(QStringLiteral("A"), 802, true);                             // 20261029 ZJH 件 802 的 A 站
    recA.nDoneTsUs = 123;                                                               // 20261029 ZJH 与主机毫不相干的时刻
    agg.submit(recA, 20'000'000);                                                       // 20261029 ZJH 主机时钟 20 s 到达
    RunRecord recB = recOf(QStringLiteral("B"), 802, true);                             // 20261029 ZJH 件 802 的 B 站
    recB.nDoneTsUs = 99 * kHourUs;                                                      // 20261029 ZJH 同上
    agg.submit(recB, 20'300'000);                                                       // 20261029 ZJH 主机时钟 20.3 s 到达：凑齐
    REQUIRE(sink.count() == 3);
    CHECK_FALSE(sink.at(2).bTimedOut);
    CHECK(sink.at(2).nSpanUs == 300'000);                                               // 20261029 ZJH 300 ms，与完成时刻无关
}
