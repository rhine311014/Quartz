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

// 20260904 ZJH Task 5 评审 C1 回归用例：处理器吞吐远低于相机帧率（假相机 50 fps=20ms/帧，处理器 500ms/帧）时，
// stopGrab() 必须能干净停下——不加 stopRequested() 守卫的排空循环会一直不返回 exec()，
// WorkerHost::stop() 排队的 onStopping/quit 派发不到，3 秒后被 TerminateThread 强杀。
// 参数推算（控制端裁定）：池 8 块，600ms 预跑让队列堆满（8 块很快占满，之后开始 nPoolStarved），
// 之后 stopGrab() 还要排剩下的约 7 帧 × 500ms ≈ 3.5s > 3000ms 超时——修前必被强杀，耗时 >= 3000ms；
// 修后：当次 handler 调用返回（<=500ms）后循环见 stopRequested() 立即退出，WorkerHost::stop() 走 Clean，
// 剩余帧交给 stopGrab() 第③步排空（不经过慢 handler，纯指针操作，很快）
TEST_CASE("过载时 stopGrab 仍能干净停下") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam4");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 8;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab([&cam](const RawFrame& raw) {
        QThread::msleep(500);              // 20260904 ZJH 处理器故意远慢于相机产帧节奏，逼队列持续堆积
        cam.pool()->release(raw.pBlock);
    }, &strErr));
    QThread::msleep(600);                  // 20260904 ZJH 让队列先堆起来：8 块池很快占满，之后相机侧持续 nPoolStarved
    QElapsedTimer timer; timer.start();
    cam.stopGrab();
    const qint64 nElapsedMs = timer.elapsed();
    CHECK(nElapsedMs < 2000);              // 20260904 ZJH 修前会撞 3000ms 超时被 Terminated；修后当次 handler 返回就退出，远小于 2000ms
    cam.close();
    const quartz::foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nUsed == 0);                  // 20260904 ZJH 强杀也好、干净退出也好，stopGrab 第③步/close 兜底都要把残留块还干净
}

// 20260904 ZJH 覆盖加固①（一次性闩锁在 stopGrab 复位）：第一次会话的厂商回调线程装过 CrashGuard/看门狗之后，
// stopGrab 必须把闩锁复位，第二次 startGrab 时假插件新起的产帧线程才能重新装上——这条用例从行为上验证
// 「复位生效」：如果闩锁没复位，第二会话的假插件线程调 onFrame 时 compare_exchange_strong 会因为闩锁已经是
// true 而直接走 beat 分支（不装 CrashGuard），本身不会让这条用例失败，但至少要先确认「第二会话照常出帧」——
// 采集线程/SPSC/池对象都是同一批，重开一次不出帧本身就是更严重的回归
TEST_CASE("停止取流后再次取流，第二会话照常出帧") {
    CameraSpec spec;
    spec.strName = QStringLiteral("Cam5");
    spec.strBrand = QStringLiteral("Fake");
    spec.nPoolBlocks = 6;
    PluginCamera cam(fakeVtableAcq(), spec);
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));

    std::atomic<int> nSeen1{0};
    REQUIRE(cam.startGrab([&cam, &nSeen1](const RawFrame& raw) {
        cam.pool()->release(raw.pBlock);
        nSeen1.fetch_add(1);
    }, &strErr));
    QElapsedTimer timer1; timer1.start();
    while (timer1.elapsed() < 3000 && nSeen1.load() < 2) QThread::msleep(10);
    CHECK(nSeen1.load() >= 2);
    cam.stopGrab();

    std::atomic<int> nSeen2{0};
    REQUIRE(cam.startGrab([&cam, &nSeen2](const RawFrame& raw) {
        cam.pool()->release(raw.pBlock);
        nSeen2.fetch_add(1);
    }, &strErr));
    QElapsedTimer timer2; timer2.start();
    while (timer2.elapsed() < 3000 && nSeen2.load() < 2) QThread::msleep(10);
    CHECK(nSeen2.load() >= 2);
    cam.stopGrab();

    cam.close();
    const quartz::foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nUsed == 0);
}
