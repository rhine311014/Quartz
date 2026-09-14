// 20260913 ZJH HC3-T1：落盘出口的通用件。五组判据各照住一条**与显示出口相反**的语义——
//   ① 绝不阻塞提交方：写函数再慢，submit 也必须立即返回（两条出口共同的铁律）；
//   ② 队列满了**拒绝最新**并如实回报 false，而不是像显示那样丢最旧
//      （落盘的每一条都是证据，丢最旧等于把「第一次出问题是什么时候」悄悄抹掉）；
//   ③ 写失败要**计数可见**，且不影响后续条目；
//   ④ 停机时在途的要**排空写完**，而不是像显示那样丢掉；
//   ⑤ 两种溢出策略的**对照**：同一批输入，RejectNewest 丢的是最晚的、DropOldest 丢的是最早的。
#include "AsyncSink.h"
#include <doctest/doctest.h>
#include <QElapsedTimer>
#include <QMutex>
#include <QString>
#include <QThread>
#include <QVector>

using namespace quartz::foundation;

namespace {

// 20260913 ZJH 收集写下来的条目，供各用例断言「到底哪几条落了盘」
struct Recorder {
    mutable QMutex m;
    QVector<int>   vec;
    void add(int n) { QMutexLocker l(&m); vec.push_back(n); }
    QVector<int> snapshot() const { QMutexLocker l(&m); return vec; }
    int count() const { QMutexLocker l(&m); return static_cast<int>(vec.size()); }
};

// 20260913 ZJH 等条件成立或超时。写盘是另一条线程，断言前必须等它跑到
bool waitUntil(const std::function<bool()>& pred, int nTimeoutMs) {
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < nTimeoutMs) QThread::msleep(2);
    return pred();
}

}

TEST_CASE("落盘出口 ①: 写函数再慢也绝不阻塞提交方") {
    Recorder rec;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 4;
    AsyncSink<int> sink(cfg, [&rec](const int& n, QString*) {
        QThread::msleep(40);   // 模拟慢磁盘
        rec.add(n);
        return true;
    });
    REQUIRE(sink.start());

    // 20260913 ZJH 灌 30 条，队列只有 4 格、每条要写 40 ms。若 submit 会阻塞（哪怕只阻塞到有空位），
    // 这里至少要花 30×40=1200 ms。判据给 200 ms，抓的是「实现里偷偷用了 Block 策略」这类错
    QElapsedTimer t;
    t.start();
    int nAccepted = 0;
    for (int i = 0; i < 30; ++i) if (sink.submit(i)) ++nAccepted;
    const qint64 nSubmitMs = t.elapsed();

    INFO("30 次 submit 共耗时 " << nSubmitMs << " ms，收下 " << nAccepted << " 条");
    CHECK(nSubmitMs < 200);
    CHECK(nAccepted > 0);
    CHECK(nAccepted < 30);   // 队列只有 4 格，不可能全收下
    sink.stop();
}

TEST_CASE("落盘出口 ②: 队列满时拒绝最新，如实回报 false 并计数") {
    Recorder rec;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 2;
    cfg.overflow = SinkOverflow::RejectNewest;
    // 20260913 ZJH 用一个"卡住不写"的写函数，保证队列一定会满
    std::atomic<bool> bHold{true};
    AsyncSink<int> sink(cfg, [&rec, &bHold](const int& n, QString*) {
        while (bHold.load()) QThread::msleep(2);
        rec.add(n);
        return true;
    });
    REQUIRE(sink.start());

    // 第 1 条会被工作线程立刻取走并卡在写函数里；之后 2 条填满队列；再往后全被拒
    QVector<bool> vecOk;
    for (int i = 0; i < 8; ++i) vecOk.push_back(sink.submit(i));
    // 20260913 ZJH 至少最后一条必须是 false——这正是「调用方能知道这条证据没保住」的唯一途径
    CHECK_FALSE(vecOk.last());
    const AsyncSink<int>::Stats st1 = sink.stats();
    CHECK(st1.nSubmitted == 8);
    CHECK(st1.nRejected > 0);
    CHECK(st1.nDropped == 0);   // RejectNewest 策略下恒为 0——**没有**悄悄丢旧的

    bHold.store(false);
    sink.stop();
    // 收下的那几条都写下去了；被拒的那几条**确实没有**写下去
    const AsyncSink<int>::Stats st2 = sink.stats();
    CHECK(st2.nWritten + st2.nRejected == st2.nSubmitted);
    // 落盘的一定是**最早**的那几条（拒绝最新的语义）
    const QVector<int> vecWritten = rec.snapshot();
    REQUIRE(vecWritten.size() >= 1);
    CHECK(vecWritten.first() == 0);
}

TEST_CASE("落盘出口 ③: 写失败计数可见，且不影响后续条目") {
    Recorder rec;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 16;
    AsyncSink<int> sink(cfg, [&rec](const int& n, QString* pErr) {
        if (n % 3 == 0) {   // 每第三条写失败（模拟某几张图格式不支持 / 路径非法）
            if (pErr) *pErr = QStringLiteral("模拟写失败 %1").arg(n);
            return false;
        }
        rec.add(n);
        return true;
    });
    REQUIRE(sink.start());
    for (int i = 0; i < 9; ++i) REQUIRE(sink.submit(i));
    REQUIRE(waitUntil([&] { return sink.stats().nWritten + sink.stats().nFailed >= 9; }, 5000));
    sink.stop();

    const AsyncSink<int>::Stats st = sink.stats();
    CHECK(st.nFailed == 3);     // 0/3/6
    CHECK(st.nWritten == 6);
    // 20260913 ZJH 失败**不能**中断后面的条目——一张图存不下不该让这一整班的图都丢了
    CHECK(rec.count() == 6);
    CHECK(rec.snapshot().contains(8));
}

TEST_CASE("落盘出口 ④: 停机时在途的条目要排空写完，不是丢掉") {
    // 20260913 ZJH 这一条与显示出口**正好相反**（那边停机时清空待办，因为每条都钉着池块且画面已过时）。
    // 落盘停机前最后那几件的证据不该消失——与 BoundedQueue::stop() 「pop 取完剩余项」同一条既有取舍
    Recorder rec;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 64;
    AsyncSink<int> sink(cfg, [&rec](const int& n, QString*) {
        QThread::msleep(5);   // 慢到足以让停机时队列里一定还有货
        rec.add(n);
        return true;
    });
    REQUIRE(sink.start());
    const int nTotal = 20;
    for (int i = 0; i < nTotal; ++i) REQUIRE(sink.submit(i));
    // 立刻停——此刻队列里必然还有一大半没写
    sink.stop();

    const AsyncSink<int>::Stats st = sink.stats();
    INFO("submitted=" << st.nSubmitted << " written=" << st.nWritten << " abandoned=" << st.nAbandoned);
    CHECK(st.nSubmitted == static_cast<quint64>(nTotal));
    CHECK(st.nWritten == static_cast<quint64>(nTotal));   // 一条都不能少
    CHECK(st.nAbandoned == 0);
    CHECK(rec.count() == nTotal);
}

TEST_CASE("落盘出口 ⑤: 两种溢出策略的对照——丢最晚的 vs 丢最早的") {
    // 20260913 ZJH 这一条钉的是「两条出口语义相反」这件事本身。同一批输入、同一个容量，
    // 只换策略，落下来的应当是**两端**：RejectNewest 保住最早的，DropOldest 保住最晚的
    const int nCap = 3, nTotal = 12;

    auto runWith = [&](SinkOverflow policy) {
        Recorder rec;
        std::atomic<bool> bHold{true};
        AsyncSink<int>::Config cfg;
        cfg.nCapacity = nCap;
        cfg.overflow = policy;
        AsyncSink<int> sink(cfg, [&rec, &bHold](const int& n, QString*) {
            while (bHold.load()) QThread::msleep(2);
            rec.add(n);
            return true;
        });
        REQUIRE(sink.start());
        // 20260913 ZJH 先递第 0 条并等工作线程把它**取走**（队列深度回到 0、它卡在写函数里），
        // 之后灌进去的才会真正堆在队列里。原先写成「等 nSubmitted>=1」是错的——
        // 那个计数只在 submit 时才涨，而这里还没提交过任何东西，必然等到超时
        REQUIRE(sink.submit(0));
        REQUIRE(waitUntil([&] { return sink.depth() == 0; }, 2000));
        for (int i = 1; i < nTotal; ++i) sink.submit(i);
        bHold.store(false);
        sink.stop();
        return rec.snapshot();
    };

    const QVector<int> vecReject = runWith(SinkOverflow::RejectNewest);
    const QVector<int> vecDrop   = runWith(SinkOverflow::DropOldest);
    INFO("RejectNewest 落盘: " << vecReject.size() << " 条，首 " << (vecReject.isEmpty() ? -1 : vecReject.first())
         << "；DropOldest 落盘: " << vecDrop.size() << " 条，末 " << (vecDrop.isEmpty() ? -1 : vecDrop.last()));
    REQUIRE_FALSE(vecReject.isEmpty());
    REQUIRE_FALSE(vecDrop.isEmpty());
    // 拒绝最新：保住的是**最早**那几条
    CHECK(vecReject.first() == 0);
    CHECK(vecReject.last() < nTotal - 1);
    // 丢最旧：保住的是**最晚**那几条
    CHECK(vecDrop.last() == nTotal - 1);
}
