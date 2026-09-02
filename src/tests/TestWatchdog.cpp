#include <doctest/doctest.h>
#include "Watchdog.h"
#include <QMutex>
#include <QThread>
#include <QVector>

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
    dog.registerWorker("proc", 10);
    QThread::msleep(45);            // 20260902 ZJH > 30 ms
    dog.checkNow();
    CHECK(dog.stateOf("proc") == Watchdog::State::Warn);
    QThread::msleep(80);            // 20260902 ZJH 累计 > 100 ms
    dog.checkNow();
    CHECK(dog.stateOf("proc") == Watchdog::State::Alarm);
    dog.checkNow();                 // 20260902 ZJH 再巡检不会降回 Warn
    CHECK(dog.stateOf("proc") == Watchdog::State::Alarm);
}

TEST_CASE("Watchdog: 恢复心跳回到 Ok，每次状态变化都回调") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    Recorder rec;
    dog.setCallback([&rec](const QString& n, Watchdog::State s, qint64 ms) { rec.on(n, s, ms); });
    dog.registerWorker("ui", 10);
    QThread::msleep(45);  dog.checkNow();
    QThread::msleep(80);  dog.checkNow();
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
    dog.registerWorker("a", 10);
    dog.registerWorker("b", 10);
    dog.unregisterWorker("a");
    QVector<Watchdog::WorkerStatus> v = dog.snapshot();
    REQUIRE(v.size() == 1);
    CHECK(v[0].strName == "b");
    QThread::msleep(45); dog.checkNow();
    CHECK(dog.stateOf("b") == Watchdog::State::Warn);
    dog.registerWorker("b", 20);    // 20260902 ZJH 重新登记：周期 20，状态复位
    v = dog.snapshot();
    REQUIRE(v.size() == 1);
    CHECK(v[0].nPeriodMs == 20);
    CHECK(v[0].state == Watchdog::State::Ok);
    CHECK(QString(Watchdog::stateName(Watchdog::State::Alarm)) == "Alarm");
}
