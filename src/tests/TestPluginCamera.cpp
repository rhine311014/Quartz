#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "Clock.h"              // 20260929 ZJH M9 C2：foundation::nowUs
#include "FrameBuilder.h"       // 20260929 ZJH M9 C2：buildFrame
#include "FrameQueue.h"         // 20260929 ZJH M9 C2：帧龄
#include "PluginCamera.h"
#include "Watchdog.h"           // 20260905 ZJH 终审修复波（I2）新用例：断言 Watchdog::instance().snapshot() 里有没有这台相机
#include <algorithm>             // 20260905 ZJH std::any_of/std::find_if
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

// 20260905 ZJH 终审修复波（I2）：触发模式下不能登记看门狗（S2 设计 §5.4：硬触发/软触发下没有帧不是故障，
// 不能用无帧判掉线），连续模式下要登记且周期不低于 3000ms（新公式 max(3×1000/fps, 3000)，fakeSpec() 没配
// dExpectedFps/AcquisitionFrameRate，故按兜底 5fps 算出 600ms，被 3000ms 地板顶到 3000）。
// fakeSpec() 固定 spec.strName="Cam1"，看门狗登记名固定是 "cam:Cam1"（PluginCamera 构造函数里缓存的
// m_strWatchdogName），本用例前面所有用到 fakeSpec() 的用例都在各自结尾 close() 过、干净注销，不会有残留
TEST_CASE("触发模式下不登记看门狗，连续模式下登记且周期不低于 3000ms") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    CHECK(cam.softTrigger());

    RawFrame raw;
    QElapsedTimer timer; timer.start();
    bool bGot = false;
    while (timer.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(5);
    REQUIRE(bGot);
    cam.pool()->release(raw.pBlock);

    {
        const QVector<quartz::foundation::Watchdog::WorkerStatus> vecSnap = quartz::foundation::Watchdog::instance().snapshot();
        const bool bFound = std::any_of(vecSnap.cbegin(), vecSnap.cend(),
            [](const quartz::foundation::Watchdog::WorkerStatus& s) { return s.strName == QStringLiteral("cam:Cam1"); });
        CHECK_FALSE(bFound);   // 触发模式：onFrame 首帧只装 CrashGuard，不登记看门狗
    }

    // 20260905 ZJH 切回连续模式：applyFeatureString 里 TriggerMode 分支会把 m_bCbWatchdogRegistered 复位，
    // 下一帧到达 onFrame() 时按新模式重新判断，应当登记
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strErr));
    QElapsedTimer timer2; timer2.start();
    bool bGot2 = false;
    while (timer2.elapsed() < 3000 && !(bGot2 = cam.popRaw(&raw))) QThread::msleep(5);
    REQUIRE(bGot2);
    cam.pool()->release(raw.pBlock);

    {
        const QVector<quartz::foundation::Watchdog::WorkerStatus> vecSnap = quartz::foundation::Watchdog::instance().snapshot();
        const auto it = std::find_if(vecSnap.cbegin(), vecSnap.cend(),
            [](const quartz::foundation::Watchdog::WorkerStatus& s) { return s.strName == QStringLiteral("cam:Cam1"); });
        REQUIRE(it != vecSnap.cend());
        CHECK(it->nPeriodMs >= 3000);
    }

    cam.stopGrab();
    cam.close();

    // 20260905 ZJH close() 之后必须已注销：不留一条指向已关闭相机的僵尸登记，否则巡检线程会对一台再也
    // 不会 beat 的相机持续计时，最终报出无意义的 Alarm
    const QVector<quartz::foundation::Watchdog::WorkerStatus> vecAfter = quartz::foundation::Watchdog::instance().snapshot();
    const bool bStillThere = std::any_of(vecAfter.cbegin(), vecAfter.cend(),
        [](const quartz::foundation::Watchdog::WorkerStatus& s) { return s.strName == QStringLiteral("cam:Cam1"); });
    CHECK_FALSE(bStillThere);
}

// 20260929 ZJH M9 C2（裁定 M9-a，先红后绿）：插件相机帧的 nTsUs 必须是主机单调时钟（回调到达那一刻），相机自己的时间戳另进 nDeviceTsUs。
// 原先 nTsUs 直接用插件交来的值——海康是 nHostTimeStamp×1000（厂商纪元），队列帧龄、500 ms 过期、长跑判据、端到端时延在真机上全都失准；
// 假相机一直用单调时钟，用例照不出来。这里让假相机改用 1970 纪元打时间戳，模拟海康
TEST_CASE("M9 C2 插件相机帧：nTsUs 是主机单调时钟、相机时间戳进 nDeviceTsUs；建帧进队列后帧龄正常") {
    CameraSpec spec = fakeSpec();
    spec.mapFeatures.insert(QStringLiteral("DeviceClock"), QStringLiteral("epoch"));   // 假相机用 1970 纪元打时间戳（像海康）
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    const qint64 nBefore = quartz::foundation::nowUs();
    REQUIRE(cam.startGrab(nullptr, &strErr));
    RawFrame raw;
    QElapsedTimer timer; timer.start();
    bool bGot = false;
    while (timer.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(5);
    const qint64 nAfter = quartz::foundation::nowUs();
    REQUIRE(bGot);
    CHECK(raw.nTsUs >= nBefore);                         // 主机单调时钟：落在取流前后两次 nowUs 之间
    CHECK(raw.nTsUs <= nAfter);
    CHECK(raw.nDeviceTsUs > 1600000000000000LL);         // 相机时间戳原样留着（1970 纪元的微秒数，2020 年以后）
    CHECK(cam.stats().nLastFrameUs >= nBefore);          // 掉线判据用的「最近一帧时刻」也是主机钟（S2-b I2 的口径，C2 起与帧同一个取值）
    CHECK(cam.stats().nLastFrameUs <= quartz::foundation::nowUs());
    // 建帧进队列：帧龄按 nTsUs 算，落在 [0, 1 s)；相机时间戳随帧带到 nDeviceTsUs
    const quartz::abi::FramePtr pFrame = buildFrame(raw, cam.pool(), QStringLiteral("Cam1"), quartz::abi::TriggerSource::Continuous, &strErr, 0);
    REQUIRE_MESSAGE(pFrame, strErr.toStdString());
    CHECK(pFrame->nDeviceTsUs == raw.nDeviceTsUs);
    std::unique_ptr<FrameQueue> pQueue = makeFrameQueue();
    REQUIRE(pQueue->push(pFrame));
    quartz::abi::FramePtr pOut;
    REQUIRE(pQueue->pop(pOut, 100));                     // 没被当成过期清掉
    CHECK(pQueue->stats().nExpired == 0u);
    CHECK(pQueue->stats().nLastAgeUs >= 0);
    CHECK(pQueue->stats().nLastAgeUs < 1000000);
    pOut.reset();                                        // 帧先放，块随 HImage 归池
    cam.stopGrab();
    cam.close();
}
