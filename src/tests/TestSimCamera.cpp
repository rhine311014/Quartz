// 20260903 ZJH 模拟相机走真线程、真池、真 HImage：帧率、归池、池空丢帧、队列丢最旧与帧龄、HALCON 自检
#include <doctest/doctest.h>
#include "FrameBuilder.h"
#include "FrameQueue.h"
#include "HalconEngine.h"
#include "SimCamera.h"
#include <QMutex>
#include <QThread>
#include <atomic>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

static SimCameraConfig smallCam(const QString& strName, double dFps, int nBlocks) {
    SimCameraConfig cfg;
    cfg.strName = strName; cfg.nWidth = 64; cfg.nHeight = 48; cfg.dFps = dFps; cfg.nPoolBlocks = nBlocks;
    return cfg;
}

TEST_CASE("SimCamera: 枚举、打开、连续取流按帧率产帧") {
    SimCamera cam(smallCam("SimA", 100.0, 8));
    REQUIRE(cam.enumerate().size() == 1);
    CHECK(cam.enumerate()[0].strSerial == "SimA");
    QString strErr;
    CHECK_FALSE(cam.open("Nope", &strErr));
    REQUIRE(cam.open("SimA", &strErr));
    std::atomic<int> nCount{0};
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        ++nCount;
        BlockPoolRegistry::release(raw.pBlock->pData);   // 20260903 ZJH 不构帧，直接归还
    }, &strErr));
    CHECK_FALSE(cam.startGrab([](const RawFrame&) {}, &strErr));   // 已在取流
    QThread::msleep(300);
    cam.stopGrab();
    const int nAtStop = nCount.load();
    CHECK(nAtStop >= 15);                                 // 100 fps × 0.3 s，给调度留一半余量
    CHECK(nAtStop <= 45);
    CHECK(cam.framesProduced() == static_cast<quint64>(nAtStop));
    QThread::msleep(50);
    CHECK(nCount.load() == nAtStop);                      // 停了就不再回调
    CHECK(cam.poolStats().nUsed == 0);
}

TEST_CASE("SimCamera: 帧经 FrameBuilder 变 HImage，释放后块归池") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCamera cam(smallCam("SimB", 100.0, 8));
    QString strErr;
    REQUIRE(cam.open("SimB", &strErr));
    QMutex mutex;
    std::vector<FramePtr> vecFrames;
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        QString strBuildErr;
        FramePtr p = buildFrame(raw, "SimB", TriggerSource::Continuous, &strBuildErr);
        QMutexLocker locker(&mutex);
        if (p && vecFrames.size() < 3) vecFrames.push_back(p);   // 20260903 ZJH 只留 3 帧，其余的 FramePtr 随即销毁→块归池
    }, &strErr));
    QThread::msleep(200);
    cam.stopGrab();
    REQUIRE(vecFrames.size() == 3);
    CHECK(vecFrames[0]->hoImage.Width() == 64);
    CHECK(vecFrames[0]->hoImage.Height() == 48);
    CHECK(vecFrames[0]->strCamera == "SimB");
    CHECK(vecFrames[1]->nFrameId == vecFrames[0]->nFrameId + 1);
    CHECK(vecFrames[0]->hoImage.GetGrayval(47, 0).L() >= 240);   // 最后一行接近白
    CHECK(cam.poolStats().nUsed == 3);                          // 只有留下的 3 帧占块
    vecFrames.clear();
    CHECK(cam.poolStats().nUsed == 0);                          // 释放帧即归池（clearProc）
}

TEST_CASE("SimCamera: 池空时计丢帧不阻塞") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCamera cam(smallCam("SimC", 100.0, 2));
    QString strErr;
    REQUIRE(cam.open("SimC", &strErr));
    QMutex mutex;
    std::vector<FramePtr> vecHeld;
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        FramePtr p = buildFrame(raw, "SimC", TriggerSource::Continuous, nullptr);
        QMutexLocker locker(&mutex);
        if (p) vecHeld.push_back(p);                               // 20260903 ZJH 全都扣住不放：两块用完后产帧必须失败而不是等
    }, &strErr));
    QThread::msleep(200);
    cam.stopGrab();
    CHECK(vecHeld.size() == 2);
    CHECK(cam.poolStats().nFailed >= 10);
    CHECK(cam.framesProduced() == 2);                            // 借不到块不算产出
    vecHeld.clear();
    CHECK(cam.poolStats().nUsed == 0);
}

TEST_CASE("FrameQueue: 消费慢时 DropOldest 且帧龄过期可见") {
    REQUIRE(HalconEngine::init(nullptr));
    auto pQueue = makeFrameQueue(4, 500);
    for (quint64 i = 1; i <= 10; ++i) {
        auto p = std::make_shared<Frame>();
        p->nFrameId = i; p->nTsUs = quartz::foundation::nowUs();
        p->hoImage.GenImageConst("byte", 8, 8);
        pQueue->push(p);
    }
    quartz::foundation::QueueStats st = pQueue->stats();
    CHECK(st.nPushed == 10);
    CHECK(st.nDropped == 6);
    CHECK(st.nPeak == 4);
    CHECK(pQueue->size() == 4);
    FramePtr pOut;
    REQUIRE(pQueue->pop(pOut, 10));
    CHECK(pOut->nFrameId == 7);                                  // 1..6 被丢，7 最旧
    pQueue->clear();
    auto pStale = std::make_shared<Frame>();
    pStale->nFrameId = 100; pStale->nTsUs = quartz::foundation::nowUs() - 600 * 1000;   // 600 ms 前
    auto pFresh = std::make_shared<Frame>();
    pFresh->nFrameId = 101; pFresh->nTsUs = quartz::foundation::nowUs();
    pQueue->push(pStale);
    pQueue->push(pFresh);
    REQUIRE(pQueue->pop(pOut, 10));
    CHECK(pOut->nFrameId == 101);                                // 过期的被清掉
    CHECK(pQueue->stats().nExpired >= 1);
}

TEST_CASE("HalconEngine: 初始化一次、版本串与 Hlong 8 字节") {
    QString strErr;
    REQUIRE(HalconEngine::init(&strErr));
    CHECK(strErr.isEmpty());
    CHECK(HalconEngine::init(&strErr));                          // 幂等
    CHECK(HalconEngine::isInitialized());
    CHECK(HalconEngine::versionString() == "26.5");
    CHECK(sizeof(Hlong) == 8);
    CHECK(HalconEngine::setThreadNum(2, &strErr));
}
