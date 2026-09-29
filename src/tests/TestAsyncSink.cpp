// 20260913 ZJH HC3-T1：落盘出口的通用件。五组判据各照住一条**与显示出口相反**的语义——
//   ① 绝不阻塞提交方：写函数再慢，submit 也必须立即返回（两条出口共同的铁律）；
//   ② 队列满了**拒绝最新**并如实回报 false，而不是像显示那样丢最旧
//      （落盘的每一条都是证据，丢最旧等于把「第一次出问题是什么时候」悄悄抹掉）；
//   ③ 写失败要**计数可见**，且不影响后续条目；
//   ④ 停机时在途的要**排空写完**，而不是像显示那样丢掉；
//   ⑤ 两种溢出策略的**对照**：同一批输入，RejectNewest 丢的是最晚的、DropOldest 丢的是最早的。
//   ⑥–⑧ 20260927 ZJH ① P0：三个可选钩子（线程起来 / 排空空闲 / 线程退出）——都在工作线程上、排空即提交、
//      没写过不叫空闲、钩子抛异常不带走线程、start 之后再设不收；
//   ⑨ 20260927 ZJH 评审：排空超时放弃的每一条都回报（锁外），退出钩子知道超时了，排空时的空闲钩子知道在排空；
//   ⑩ 20260927 ZJH 评审 v2（R12）：预留格只给 submitReserved 用——普通条目塞满队列后，回报类条目仍有位置。
#include "AsyncSink.h"
#include <doctest/doctest.h>
#include <QElapsedTimer>
#include <QMutex>
#include <QString>
#include <QThread>
#include <QVector>
#include <atomic>      // 20260927 ZJH ① P0：钩子用例计数
#include <stdexcept>   // 20260927 ZJH ① P0：钩子抛异常用例
#include <thread>      // 20260927 ZJH ① P0：钩子所在线程
#include <algorithm>   // 20260927 ZJH 评审：放弃回报用例排序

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

// 20260927 ZJH ① P0：三个钩子的判据。写库要靠它们在同一条线程上建连接、攒批提交、关连接——
// 线程不对，Qt 的 QSqlDatabase 会报跨线程告警甚至崩；空闲不提交，停线期间进程一崩最后一批就丢了
namespace {
struct HookLog {
    mutable QMutex                 m;
    QVector<std::thread::id>       vecIds;     // 每次钩子 / 写函数被调时所在线程
    int                            nStart = 0, nIdle = 0, nExit = 0, nWrites = 0;
    QVector<QString>               vecOrder;   // 事件顺序：start / write / idle / exit
    void note(const QString& str) {
        QMutexLocker l(&m);
        vecIds << std::this_thread::get_id();
        vecOrder << str;
        if (str == QStringLiteral("start")) ++nStart;
        else if (str == QStringLiteral("idle")) ++nIdle;
        else if (str == QStringLiteral("exit")) ++nExit;
        else ++nWrites;
    }
    int idle() const { QMutexLocker l(&m); return nIdle; }
};
}

TEST_CASE("落盘出口 ⑥: 三个钩子都在工作线程上；排空即叫空闲；退出前补提交再叫退出") {
    HookLog log;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 64;
    AsyncSink<int> sink(cfg, [&log](const int&, QString*) {
        QThread::msleep(3);
        log.note(QStringLiteral("write"));
        return true;
    });
    AsyncSink<int>::Hooks hooks;
    hooks.fnThreadStart = [&log] { log.note(QStringLiteral("start")); };
    hooks.fnIdle = [&log](bool) { log.note(QStringLiteral("idle")); };
    hooks.fnThreadExit = [&log](bool) { log.note(QStringLiteral("exit")); };
    sink.setHooks(hooks);
    REQUIRE(sink.start());

    for (int i = 0; i < 5; ++i) REQUIRE(sink.submit(i));
    // 20260927 ZJH 不 stop 也必须等到空闲钩子——这正是「停线几小时也不丢最后一批」的那条保证
    REQUIRE(waitUntil([&log] { return log.idle() >= 1; }, 5000));
    sink.stop();

    QMutexLocker l(&log.m);
    REQUIRE(log.vecOrder.size() >= 7);
    CHECK(log.nStart == 1);
    CHECK(log.nExit == 1);
    CHECK(log.nWrites == 5);
    CHECK(log.nIdle >= 1);
    CHECK(log.nIdle <= 5);                                       // 排空才叫，不是每条都叫
    CHECK(log.vecOrder.first() == QStringLiteral("start"));     // 先起
    CHECK(log.vecOrder.last() == QStringLiteral("exit"));       // 最后退
    // 20260927 ZJH 退出之前最后一件事若是写，那一批就没提交——退出钩子前一个事件必须是空闲（或空闲之后再没写过）
    const qsizetype nLastWrite = log.vecOrder.lastIndexOf(QStringLiteral("write"));   // 20260929 ZJH 最后一次写的位置
    const qsizetype nLastIdle = log.vecOrder.lastIndexOf(QStringLiteral("idle"));     // 20260929 ZJH 最后一次空闲的位置
    CHECK(nLastIdle > nLastWrite);
    // 20260927 ZJH 全部在同一条线程上，且不是提交方（本测试线程）
    const std::thread::id idWorker = log.vecIds.first();
    CHECK(idWorker != std::this_thread::get_id());
    for (const std::thread::id& id : log.vecIds) CHECK(id == idWorker);
}

TEST_CASE("落盘出口 ⑦: 一条都没写过不叫空闲；钩子抛异常不带走工作线程") {
    SUBCASE("没写过") {
        HookLog log;
        AsyncSink<int> sink(AsyncSink<int>::Config{}, [](const int&, QString*) { return true; });
        AsyncSink<int>::Hooks hooks;
        hooks.fnThreadStart = [&log] { log.note(QStringLiteral("start")); };
        hooks.fnIdle = [&log](bool) { log.note(QStringLiteral("idle")); };
        hooks.fnThreadExit = [&log](bool) { log.note(QStringLiteral("exit")); };
        sink.setHooks(hooks);
        REQUIRE(sink.start());
        QThread::msleep(30);
        sink.stop();
        QMutexLocker l(&log.m);
        CHECK(log.nStart == 1);
        CHECK(log.nIdle == 0);   // 没有要提交的就别叫——写库的空闲提交会白开一个空事务
        CHECK(log.nExit == 1);
    }
    SUBCASE("钩子抛异常") {
        Recorder rec;
        std::atomic<int> nExit{0};
        AsyncSink<int> sink(AsyncSink<int>::Config{}, [&rec](const int& n, QString*) { rec.add(n); return true; });
        AsyncSink<int>::Hooks hooks;
        hooks.fnIdle = [](bool) { throw std::runtime_error("commit failed"); };
        hooks.fnThreadExit = [&nExit](bool) { ++nExit; };
        sink.setHooks(hooks);
        REQUIRE(sink.start());
        REQUIRE(sink.submit(1));
        REQUIRE(waitUntil([&rec] { return rec.count() == 1; }, 3000));
        QThread::msleep(20);          // 让空闲钩子抛一次
        REQUIRE(sink.submit(2));      // 线程还活着才收得下、写得出
        REQUIRE(waitUntil([&rec] { return rec.count() == 2; }, 3000));
        sink.stop();
        CHECK(nExit.load() == 1);     // 空闲钩子抛过异常，退出钩子照样调到（写库在这里关连接）
    }
}

// 20260929 ZJH 规范审查 P0-8：写函数原来不包 try（同一文件的钩子却包了）——存图时 HALCON 写文件出错、写库时驱动抛异常，
// 都会逃出线程入口，std::terminate 把整个进程带走。注：这条用例在旧代码上跑不了 RED——异常一逃出去，测试进程自己就 terminate 了
TEST_CASE("落盘出口 规范审查 P0-8: 写函数抛异常按写失败计数，工作线程不死、后面的条目照写") {
    Recorder rec;
    AsyncSink<int> sink(AsyncSink<int>::Config{}, [&rec](const int& n, QString*) -> bool {
        if (n == 1) throw std::runtime_error("disk exploded");   // 第一条：写函数抛异常
        rec.add(n);
        return true;
    });
    REQUIRE(sink.start());
    REQUIRE(sink.submit(1));
    REQUIRE(sink.submit(2));
    REQUIRE(waitUntil([&rec] { return rec.count() == 1; }, 3000));   // 第二条照样写出来了：线程还活着
    sink.stop();
    const auto st = sink.stats();
    CHECK(st.nFailed == 1);    // 抛异常的那条按写失败计
    CHECK(st.nWritten == 1);
}

TEST_CASE("落盘出口 ⑧: 线程起来之后再设钩子无效（start 之前设才算）") {
    std::atomic<int> nIdle{0};
    Recorder rec;
    AsyncSink<int> sink(AsyncSink<int>::Config{}, [&rec](const int& n, QString*) { rec.add(n); return true; });
    REQUIRE(sink.start());
    AsyncSink<int>::Hooks hooks;
    hooks.fnIdle = [&nIdle](bool) { ++nIdle; };
    sink.setHooks(hooks);   // 20260927 ZJH 晚了：工作线程无锁读钩子，这时改是数据竞争，所以直接不收
    REQUIRE(sink.submit(1));
    REQUIRE(waitUntil([&rec] { return rec.count() == 1; }, 3000));
    sink.stop();
    CHECK(nIdle.load() == 0);
}

TEST_CASE("落盘出口 ⑨: 排空超时放弃的逐条回报；钩子知道在排空、知道超时了") {
    Recorder rec;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 64;
    cfg.nDrainMs = 150;   // 每条写 60 ms，排空只给 150 ms：一定放弃一批
    AsyncSink<int> sink(cfg, [&rec](const int& n, QString*) {
        QThread::msleep(60);
        rec.add(n);
        return true;
    });
    QMutex m;
    QVector<int> vecAbandoned;
    QVector<bool> vecIdleDraining;
    std::atomic<int> nExitOverdue{-1};
    std::thread::id idAbandon;
    AsyncSink<int>::Hooks hooks;
    hooks.fnIdle = [&](bool bDraining) { QMutexLocker l(&m); vecIdleDraining << bDraining; };
    hooks.fnThreadExit = [&](bool bOverdue) { nExitOverdue = bOverdue ? 1 : 0; };
    hooks.fnAbandon = [&](int& n) { QMutexLocker l(&m); vecAbandoned << n; idAbandon = std::this_thread::get_id(); };
    sink.setHooks(hooks);
    REQUIRE(sink.start());
    for (int i = 0; i < 20; ++i) REQUIRE(sink.submit(i));
    sink.stop();

    const AsyncSink<int>::Stats st = sink.stats();
    QMutexLocker l(&m);
    INFO("written=" << st.nWritten << " abandoned=" << st.nAbandoned);
    REQUIRE(st.nAbandoned > 0);
    CHECK(static_cast<quint64>(vecAbandoned.size()) == st.nAbandoned);   // 放弃几条就回报几条
    CHECK(st.nWritten + st.nAbandoned == 20);
    // 20260927 ZJH 回报的是**没写的那几条**：与写成功的集合不相交，合起来正好 0..19
    QVector<int> vecAll = rec.snapshot() + vecAbandoned;
    std::sort(vecAll.begin(), vecAll.end());
    REQUIRE(vecAll.size() == 20);
    for (int i = 0; i < 20; ++i) CHECK(vecAll[i] == i);
    CHECK(idAbandon != std::this_thread::get_id());   // 工作线程上调，不是 stop() 的调用方
    CHECK(nExitOverdue.load() == 1);                 // 退出钩子知道超时了（写库据此只做尽力而为的收尾）
    REQUIRE_FALSE(vecIdleDraining.isEmpty());
    CHECK(vecIdleDraining.last());                   // 退出前补的那次空闲知道在排空（写库据此跳过修剪）
}

TEST_CASE("落盘出口 ⑩: 预留格只给 submitReserved 用；普通提交塞满后回报仍有位置") {
    std::atomic<bool> bRelease{false};
    Recorder rec;
    AsyncSink<int>::Config cfg;
    cfg.nCapacity = 2;
    cfg.nReserve = 2;
    AsyncSink<int> sink(cfg, [&bRelease, &rec](const int& n, QString*) {
        while (!bRelease.load()) QThread::msleep(1);   // 20260927 ZJH 卡住写函数，队列才会满
        rec.add(n);
        return true;
    });
    REQUIRE(sink.start());
    REQUIRE(sink.submit(1));
    REQUIRE(waitUntil([&sink] { return sink.depth() == 0; }, 3000));   // 1 已被工作线程取走、卡在写函数里
    REQUIRE(sink.submit(2));
    REQUIRE(sink.submit(3));
    CHECK_FALSE(sink.submit(4));          // 普通格满了：拒
    CHECK(sink.submitReserved(5));        // 预留格还有两个
    CHECK(sink.submitReserved(6));
    CHECK_FALSE(sink.submitReserved(7));  // 预留格也满了照样拒（绝不阻塞）
    bRelease = true;
    sink.stop();
    CHECK(rec.snapshot() == QVector<int>({1, 2, 3, 5, 6}));
    CHECK(sink.stats().nRejected == 2);
}
