#include <doctest/doctest.h>
#include "Watchdog.h"
#include <QMutex>
#include <QThread>
#include <QVector>
#include <thread>

using namespace quartz::foundation;

namespace {
struct DogFixture {
    DogFixture()  { Watchdog::instance().resetForTests(); }
    ~DogFixture() { Watchdog::instance().resetForTests(); }
};
struct Recorder {   // 20260902 ZJH 回调在监视线程里来，记录要加锁
    void on(const QString& strName, Watchdog::State state, qint64) { QMutexLocker l(&mutex); names.append(strName); states.append(state); }
    QMutex mutex; QStringList names; QVector<Watchdog::State> states;
};
}

TEST_CASE("Watchdog: 按时心跳保持 Ok；未登记的 beat 被忽略") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("acq", 10);
    for (int i = 0; i < 5; ++i) { QThread::msleep(5); dog.beat("acq"); dog.checkNow(); }
    CHECK(dog.stateOf("acq") == Watchdog::State::Ok);
    dog.beat("nobody");
    CHECK(dog.snapshot().size() == 1);
    CHECK(dog.stateOf("nobody") == Watchdog::State::Ok);
}

TEST_CASE("Watchdog: 沉默超过 3 倍周期 Warn，超过 10 倍 Alarm，只升不降") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    // 20260902 ZJH 周期 100 ms（终审 M2）：原来 10 ms 周期配 msleep(45)，离 Warn 下界只有 15 ms 余量，
    // 重载机器上 msleep(45) 冲到 100 ms 以上就直接 Alarm，两条断言一起挂。放大十倍后余量 150 / 250 ms，代价约 1.2 s
    dog.registerWorker("proc", 100);
    QThread::msleep(450);           // 20260902 ZJH > 300 ms（3 倍），且离 1000 ms（10 倍）还差得远
    dog.checkNow();
    CHECK(dog.stateOf("proc") == Watchdog::State::Warn);
    QThread::msleep(800);           // 20260902 ZJH 累计 > 1000 ms
    dog.checkNow();
    CHECK(dog.stateOf("proc") == Watchdog::State::Alarm);
    dog.checkNow();                 // 20260902 ZJH 再巡检不会降回 Warn
    CHECK(dog.stateOf("proc") == Watchdog::State::Alarm);
}

TEST_CASE("Watchdog: 恢复心跳回到 Ok，每次状态变化都回调") {
    // 20260902 ZJH rec 必须声明在 fx 之前（终审 M8）：析构是逆序的，rec 先析构的话，
    // 回调里捕获的 &rec 在 fx 的 resetForTests() 清掉回调之前就已经悬空。本用例没起巡检线程所以侥幸安全，
    // 但这个写法一旦被复制到起了巡检线程的用例里就是 UAF
    Recorder rec;
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.setCallback([&rec](const QString& n, Watchdog::State s, qint64 ms) { rec.on(n, s, ms); });
    dog.registerWorker("ui", 100);   // 20260902 ZJH 周期与余量同上一个用例（终审 M2）
    QThread::msleep(450);  dog.checkNow();
    QThread::msleep(800);  dog.checkNow();
    dog.beat("ui");
    CHECK(dog.stateOf("ui") == Watchdog::State::Ok);
    QMutexLocker l(&rec.mutex);
    REQUIRE(rec.states.size() == 3);
    CHECK(rec.states[0] == Watchdog::State::Warn);
    CHECK(rec.states[1] == Watchdog::State::Alarm);
    CHECK(rec.states[2] == Watchdog::State::Ok);
    CHECK(rec.names[2] == "ui");
}

TEST_CASE("Watchdog: 监视线程自动巡检") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("cam", 10);
    REQUIRE(dog.start(5));
    CHECK(dog.isRunning());
    CHECK_FALSE(dog.start(5));      // 20260902 ZJH 重复 start 返回 false
    QThread::msleep(200);
    CHECK(dog.stateOf("cam") == Watchdog::State::Alarm);
    dog.stop();
    CHECK_FALSE(dog.isRunning());
}

TEST_CASE("Watchdog: 注销后不再出现；重复登记覆盖周期并复位") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("a", 100);
    dog.registerWorker("b", 100);   // 20260902 ZJH 周期与余量同前（终审 M2）：45 ms 那版余量只有 15 ms
    dog.unregisterWorker("a");
    QVector<Watchdog::WorkerStatus> v = dog.snapshot();
    REQUIRE(v.size() == 1);
    CHECK(v[0].strName == "b");
    QThread::msleep(450); dog.checkNow();
    CHECK(dog.stateOf("b") == Watchdog::State::Warn);
    dog.registerWorker("b", 20);    // 20260902 ZJH 重新登记：周期 20，状态复位
    v = dog.snapshot();
    REQUIRE(v.size() == 1);
    CHECK(v[0].nPeriodMs == 20);
    CHECK(v[0].state == Watchdog::State::Ok);
    CHECK(QString(Watchdog::stateName(Watchdog::State::Alarm)) == "Alarm");
}

// 20261106 ZJH 现场简化 P4（AlignSim 实测：标定走位时工位线程 6 s 没心跳，看门狗误报）：工作线程登记了自己的名字，长等待里 beatCurrentThread 就喂到它；
// 没登记名字的线程喂了不算；名字按线程各记各的
TEST_CASE("FieldSimplify P4 watchdog: a worker thread that named itself is fed by beatCurrentThread during a long wait; an unnamed thread feeds nothing") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("fs-p4-station", 100);
    QThread::msleep(450);   // 20261106 ZJH 沉默 > 3 倍周期
    dog.checkNow();
    REQUIRE(dog.stateOf("fs-p4-station") == Watchdog::State::Warn);
    // 20261106 ZJH 没登记名字的线程：喂了不算
    std::thread thAnon([] { Watchdog::instance().beatCurrentThread(); });
    thAnon.join();
    dog.checkNow();
    CHECK(dog.stateOf("fs-p4-station") == Watchdog::State::Warn);
    // 20261106 ZJH 登记了名字的线程：喂到它；名字只在那条线程上
    QString strSeen;
    std::thread thNamed([&strSeen] {
        Watchdog::setCurrentThreadWorker(QStringLiteral("fs-p4-station"));
        strSeen = Watchdog::currentThreadWorker();
        Watchdog::instance().beatCurrentThread();
    });
    thNamed.join();
    dog.checkNow();
    CHECK(strSeen == QStringLiteral("fs-p4-station"));
    CHECK(dog.stateOf("fs-p4-station") == Watchdog::State::Ok);
    CHECK(Watchdog::currentThreadWorker().isEmpty());   // 20261106 ZJH 主线程没登记
}
