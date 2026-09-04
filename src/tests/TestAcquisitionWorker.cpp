#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "PluginCamera.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>
#include <atomic>

using namespace quartz::vision;

// 20260904 ZJH 与 TestPluginCamera 同款取表方式；两个用例文件各自持一个宿主没问题，
// 宿主内部对同一个文件有去重，重复 loadAll 只会命中缓存
static const QuartzCameraVTable* fakeVtableAcq() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host.vtableOf(QStringLiteral("Fake"));
}

TEST_CASE("采集线程把帧交给处理器，块在处理器返回后仍属于池") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));

    std::atomic<int> nSeen{0};
    std::atomic<bool> bOwned{true};
    REQUIRE(cam.startGrab([&cam, &nSeen, &bOwned](const RawFrame& raw) {
        if (!raw.pBlock || !cam.pool()->owns(raw.pBlock->pData)) bOwned.store(false);
        cam.pool()->release(raw.pBlock);        // 用例扮演装配层：拿完即还
        nSeen.fetch_add(1);
    }, &strErr));

    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 3000 && nSeen.load() < 5) QThread::msleep(10);
    cam.stopGrab();
    CHECK(nSeen.load() >= 5);
    CHECK(bOwned.load());
    cam.close();
}

TEST_CASE("停止取流后处理器不再被调用") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam2");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    std::atomic<int> nSeen{0};
    REQUIRE(cam.startGrab([&cam, &nSeen](const RawFrame& raw) { cam.pool()->release(raw.pBlock); nSeen.fetch_add(1); }, &strErr));
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 2000 && nSeen.load() < 2) QThread::msleep(10);
    REQUIRE(nSeen.load() >= 2);
    cam.stopGrab();
    const int nAfterStop = nSeen.load();
    QThread::msleep(300);
    // 20260904 ZJH 停了还在调处理器，就意味着装配层 stopAll 之后工位队列还会进帧，那是关不掉的产线
    CHECK(nSeen.load() == nAfterStop);
    cam.close();
}

TEST_CASE("关闭时 SPSC 里的残留块全部归还，池回到满员") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam3");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 8;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));    // 没有处理器：帧只会堆在 SPSC 里
    QThread::msleep(300);
    cam.stopGrab();
    cam.close();
    // 20260904 ZJH close 必须把残留块还干净，否则第二次 open 会因为池里没有空闲块而一帧都出不来
    const quartz::foundation::BlockPoolStats st = cam.pool() ? cam.pool()->stats() : quartz::foundation::BlockPoolStats{};
    CHECK(st.nUsed == 0);
}
