// 20260905 ZJH S2-b Task 2：相机掉线监视与自动重连（S2 设计 §5.4）。全部用假回调，不碰真相机/真插件，
// 状态机与退避表在毫秒级跑完；第 3 条例外——真起一条 WorkerHost 线程验证看门狗登记/注销
#include "CameraSupervisor.h"
#include "Clock.h"
#include "Watchdog.h"
#include <doctest/doctest.h>
#include <atomic>

using namespace quartz::vision;
using quartz::foundation::nowUs;

TEST_CASE("退避表") {
    CHECK(CameraSupervisor::backoffMs(1) == 1000);
    CHECK(CameraSupervisor::backoffMs(2) == 2000);
    CHECK(CameraSupervisor::backoffMs(3) == 4000);
    CHECK(CameraSupervisor::backoffMs(4) == 8000);
    CHECK(CameraSupervisor::backoffMs(5) == 10000);
    CHECK(CameraSupervisor::backoffMs(40) == 10000);
}

TEST_CASE("isConnected 为假 → Reconnecting → 退避后重试 → 成功回 Connected 并计数") {
    std::atomic<bool> bConnected{true};
    std::atomic<int>  nRestarts{0};
    std::atomic<bool> bRestartOk{false};
    CameraSupervisor sup;
    SupervisedCamera cam;
    cam.strName = QStringLiteral("Cam1");
    cam.fnIsConnected = [&] { return bConnected.load(); };
    cam.fnLastFrameUs = [] { return nowUs(); };
    cam.nSilenceLimitUs = 0;
    cam.fnRestart = [&](QString*) { ++nRestarts; if (bRestartOk.load()) { bConnected = true; return true; } return false; };
    sup.add(cam);
    QVector<CameraLink> vecStates;
    sup.setStateCallback([&](const QString&, CameraLink s, int, int, const QString&) { vecStates.push_back(s); });

    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Connected);
    bConnected = false;
    sup.checkNow();                                          // 判掉线：进 Reconnecting，第 1 次重试要等 1 s
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Reconnecting);
    CHECK(nRestarts.load() == 0);                            // 退避未到，不该立刻重启
    sup.checkNow();
    CHECK(nRestarts.load() == 0);
    // 20260905 ZJH 用例不真等 1 秒：CameraSupervisor 暴露一个测试钩子把「下次重试时刻」拨到过去
    sup.forceDueForTests(QStringLiteral("Cam1"));
    sup.checkNow();                                          // 第 1 次重试，失败
    CHECK(nRestarts.load() == 1);
    CHECK(sup.attemptsOf(QStringLiteral("Cam1")) == 1);
    sup.forceDueForTests(QStringLiteral("Cam1"));
    bRestartOk = true;
    sup.checkNow();                                          // 第 2 次重试，成功
    CHECK(nRestarts.load() == 2);
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Connected);
    CHECK(sup.attemptsOf(QStringLiteral("Cam1")) == 0);
    CHECK(sup.reconnectsOf(QStringLiteral("Cam1")) == 1);
    REQUIRE(vecStates.size() >= 2);
    CHECK(vecStates.front() == CameraLink::Reconnecting);
    CHECK(vecStates.back() == CameraLink::Connected);
}

TEST_CASE("连续模式：超过静默上限判掉线；触发模式（上限 0）永不按无帧判") {
    std::atomic<qint64> nLast{nowUs()};
    CameraSupervisor sup;
    SupervisedCamera cont; cont.strName = QStringLiteral("C"); cont.fnIsConnected = [] { return true; };
    cont.fnLastFrameUs = [&] { return nLast.load(); }; cont.nSilenceLimitUs = 3000 * 1000; cont.fnRestart = [](QString*) { return true; };
    SupervisedCamera trig = cont; trig.strName = QStringLiteral("T"); trig.nSilenceLimitUs = 0;
    sup.add(cont); sup.add(trig);
    // 20260905 ZJH 评审修复轮 1（I1）：add() 现在会把 nStartedGrabUs 自动播种成"刚才 add() 的那一刻"，
    // 如果不把它拨到更早的过去，下面 nRef=max(fnLastFrameUs(),nStartedGrabUs) 会被这个新播种的"现在"盖过
    // 稍后调低的 nLast（now-5s < 刚播种的 now()，max 取后者），5 秒没帧就测不出来——拨到 now-10s，
    // 让它比等下要设置的 nLast(now-5s) 更早，判据才能按 fnLastFrameUs() 的真实值算
    sup.seedStartedGrabForTests(QStringLiteral("C"), nowUs() - 10'000'000);
    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("C")) == CameraLink::Connected);
    nLast = nowUs() - 5000 * 1000;                           // 5 秒没帧
    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("C")) == CameraLink::Reconnecting);
    CHECK(sup.stateOf(QStringLiteral("T")) == CameraLink::Connected);
}

TEST_CASE("监视线程起停，看门狗登记 camsup") {
    CameraSupervisor sup;
    REQUIRE(sup.start(100));
    // 20260905 ZJH 不能用 stateOf()：它对未登记的名字也返回 Ok（Watchdog.h 注释），断言会空过；查快照里有没有这个名字
    bool bFound = false;
    for (const auto& w : quartz::foundation::Watchdog::instance().snapshot()) if (w.strName == QStringLiteral("camsup")) bFound = true;
    CHECK(bFound);
    sup.stop();
    bFound = false;
    for (const auto& w : quartz::foundation::Watchdog::instance().snapshot()) if (w.strName == QStringLiteral("camsup")) bFound = true;
    CHECK_FALSE(bFound);
}
