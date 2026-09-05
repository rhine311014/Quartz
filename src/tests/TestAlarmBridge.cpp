#include "AlarmBridge.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QThread>

using namespace quartz;

TEST_CASE("告警桥把工作线程的回调投递到主线程") {
    ui::AlarmBridge bridge;
    QSignalSpy spyWd(&bridge, &ui::AlarmBridge::watchdogAlarm);
    QSignalSpy spyCam(&bridge, &ui::AlarmBridge::cameraLinkChanged);
    QThread* pThread = QThread::create([&bridge] {
        bridge.postWatchdog(QStringLiteral("cam:Cam1"), foundation::Watchdog::State::Alarm, 12345);
        bridge.postCameraLink(QStringLiteral("Cam1"), vision::CameraLink::Reconnecting, 2, 0, QStringLiteral("isConnected=false"));
    });
    pThread->start(); pThread->wait();
    QElapsedTimer t; t.start();
    while (t.elapsed() < 1000 && (spyWd.isEmpty() || spyCam.isEmpty())) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE(spyWd.size() == 1);
    CHECK(spyWd[0][0].toString() == QStringLiteral("cam:Cam1"));
    CHECK(spyWd[0][1].toInt() == static_cast<int>(foundation::Watchdog::State::Alarm));
    REQUIRE(spyCam.size() == 1);
    CHECK(spyCam[0][1].toBool() == false);
    CHECK(spyCam[0][2].toInt() == 2);
    delete pThread;
}

TEST_CASE("软触发超时的 Warn 日志被节流：连续 20 次超时不超过 2 条日志") {
    // 20260905 ZJH 直接测 LogThrottle 的用法与 StationRunner::publishTimeout 相同的键与窗口（1 s）；
    // 真正的 StationRunner 超时链已有 TestStationRunner 覆盖，这里只证明节流参数
    vision::LogThrottle throttle(1000 * 1000);   // 20260905 ZJH explicit LogThrottle(qint64 nWindowUs)，缺省 5 s，这里用 1 s 窗口
    int nLogged = 0, nSuppressed = 0;
    const qint64 nBase = 1000000;
    for (int i = 0; i < 20; ++i) {
        int nSup = 0;
        if (throttle.shouldLog(QStringLiteral("timeout:工位1"), 1, nBase + i * 10000, &nSup)) ++nLogged;
        nSuppressed = nSup;
    }
    CHECK(nLogged <= 2);
    CHECK(nSuppressed >= 18);
}
