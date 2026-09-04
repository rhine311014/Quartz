#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "PluginCamera.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

using namespace quartz::vision;

static const QuartzCameraVTable* fakeVtable() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host.vtableOf(QStringLiteral("Fake"));
}

static CameraSpec fakeSpec(int nPoolBlocks = 4) {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam1");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = nPoolBlocks;
    spec.mapFeatures.insert(QStringLiteral("Width"), QStringLiteral("64"));
    spec.mapFeatures.insert(QStringLiteral("Height"), QStringLiteral("48"));
    return spec;
}

TEST_CASE("打开后按 payloadSize 建池，未打开时池为空") {
    const QuartzCameraVTable* pVt = fakeVtable();
    REQUIRE(pVt != nullptr);
    PluginCamera cam(pVt, fakeSpec());
    CHECK(cam.pool() == nullptr);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.pool() != nullptr);
    const quartz::foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nTotal == 4);
    CHECK(st.nBlockBytes >= 64u * 48u);
    cam.close();
}

TEST_CASE("取流后帧进 SPSC，像素落在池块内") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    RawFrame raw;
    QElapsedTimer timer; timer.start();
    bool bGot = false;
    while (timer.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(5);
    REQUIRE(bGot);
    CHECK(raw.nWidth == 64);
    CHECK(raw.nHeight == 48);
    CHECK(raw.pBlock != nullptr);
    CHECK(cam.pool()->owns(raw.pBlock->pData));      // 零拷贝：像素就在池里
    cam.pool()->release(raw.pBlock);                 // 用例自己归还，免得池被耗干
    cam.stopGrab();
    cam.close();
    CHECK(cam.stats().nFrames >= 1u);
}

TEST_CASE("池被占满时计丢帧而不是崩") {
    PluginCamera cam(fakeVtable(), fakeSpec(2));     // 只给两块，产帧线程很快把它耗干
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    QThread::msleep(600);                            // 假相机 50 fps，两块池必然饿
    cam.stopGrab();
    const PluginCameraStats st = cam.stats();
    CHECK(st.nPoolStarved + st.nSpscDropped > 0u);   // 丢在哪一级都算，关键是被记了下来
    cam.close();
}

TEST_CASE("软触发在触发模式下产帧，未取流时返回假") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    CHECK_FALSE(cam.softTrigger());                  // 未取流
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    QThread::msleep(200);
    RawFrame raw;
    CHECK_FALSE(cam.popRaw(&raw));                   // 触发模式下不自由产帧
    CHECK(cam.softTrigger());
    CHECK(cam.popRaw(&raw));
    cam.pool()->release(raw.pBlock);
    cam.stopGrab();
    cam.close();
}

TEST_CASE("打开失败时给出插件的原因且不留半开状态") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    // 20260904 ZJH 先用一个已打开的实例把 FailNext 置起来，再让另一个实例去撞
    PluginCamera helper(fakeVtable(), fakeSpec());
    REQUIRE(helper.open(QString(), &strErr));
    REQUIRE(helper.setFeature(QStringLiteral("FailNext"), QStringLiteral("1"), &strErr));
    CHECK_FALSE(cam.open(QString(), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(cam.pool() == nullptr);
    helper.close();
}

TEST_CASE("连接状态可查") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    CHECK(cam.isConnected());
    REQUIRE(cam.setFeature(QStringLiteral("Disconnect"), QStringLiteral("1"), &strErr));
    CHECK_FALSE(cam.isConnected());
    cam.close();
}
