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
        FramePtr p = buildFrame(raw, cam.pool(), "SimB", TriggerSource::Continuous, &strBuildErr);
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
        FramePtr p = buildFrame(raw, cam.pool(), "SimC", TriggerSource::Continuous, nullptr);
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

// 20260903 ZJH 终审 I2：块比 宽×高×通道 小时必须在交指针给 HALCON 之前拦下来。
// 拦不住的后果不是抛异常而是越界读，Windows 8 以上直接 __fastfail，既没有 dump 也没有遗言，所以这条必须有测试
TEST_CASE("FrameBuilder: 块太小拒绝并归还") {
    auto pPool = std::make_shared<quartz::foundation::ByteBlockPool>();
    QString strErr;
    REQUIRE(pPool->init(64, 2, &strErr));                        // 20260903 ZJH 每块只有 64 字节
    BlockPoolRegistry::add(pPool);                               // 20260903 ZJH abi v2：登记表只存弱引用，pPool 出作用域即自动失效，无需 remove
    quartz::foundation::ByteBlock* pBlock = pPool->acquire();
    REQUIRE(pBlock);
    CHECK(pPool->stats().nUsed == 1);
    RawFrame raw;
    // 20260903 ZJH 声称 64×48 单通道 = 3072 字节，是块的 48 倍：模拟 S2 改了分辨率而池块还是老尺寸
    raw.pBlock = pBlock; raw.nWidth = 64; raw.nHeight = 48; raw.nChannels = 1;
    raw.nFrameId = 1; raw.nTsUs = quartz::foundation::nowUs();
    QString strBuildErr;
    CHECK(buildFrame(raw, pPool, "SimGuard", TriggerSource::Continuous, &strBuildErr) == nullptr);
    CHECK(strBuildErr.contains("block too small"));
    CHECK(pPool->stats().nUsed == 0);                            // 20260903 ZJH 拒绝也要归还，否则每来一帧漏一块
}

// 20260903 ZJH 终审 I6：setFeature/getFeature/softTrigger/触发模式原本零覆盖。
// 这几条都能确定性判定——不靠时序猜，只靠「触发几次就该产几帧」
TEST_CASE("SimCamera: 特征读写与软触发") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCamera cam(smallCam("SimD", 100.0, 8));
    QString strErr;
    CHECK_FALSE(cam.setFeature("Fps", 0, &strErr));               // 帧率必须为正
    CHECK(strErr.contains("Fps"));
    strErr.clear();
    CHECK_FALSE(cam.setFeature("Nope", 1, &strErr));              // 不认识的特征要拒绝并说清是哪个
    CHECK(strErr.contains("Nope"));
    REQUIRE(cam.setFeature("ExposureTime", 1000, &strErr));
    QVariant varOut;
    REQUIRE(cam.getFeature("ExposureTime", &varOut, &strErr));
    CHECK(varOut.toInt() == 1000);                                // 20260903 ZJH 写进去读得回来
    REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    REQUIRE(cam.open("SimD", &strErr));
    std::atomic<int> nCount{0};
    REQUIRE(cam.startGrab([&](const RawFrame& raw) {
        ++nCount;
        BlockPoolRegistry::release(raw.pBlock->pData);            // 20260903 ZJH 不构帧，直接归还
    }, &strErr));
    QThread::msleep(100);
    CHECK(nCount.load() == 0);                                    // 20260903 ZJH 触发模式下定时器只喂狗，一帧都不该出
    for (int i = 0; i < 5; ++i) { CHECK(cam.softTrigger()); QThread::msleep(20); }
    // 20260903 ZJH softTrigger 是队列投递，产帧发生在工作线程；给 500 ms 上限轮询，别用固定 sleep 赌调度
    for (int i = 0; i < 50 && nCount.load() < 5; ++i) QThread::msleep(10);
    CHECK(nCount.load() == 5);                                    // 触发 5 次就是 5 帧，不多不少
    CHECK_FALSE(cam.setFeature("Fps", 10, &strErr));              // 取流中改帧率要拒绝：定时器周期已经定死了
    CHECK(strErr.contains("cannot change"));
    cam.stopGrab();
    CHECK_FALSE(cam.softTrigger());                               // 停流后触发无效，不是错误
    REQUIRE(cam.getFeature("TriggerMode", &varOut, &strErr));
    CHECK(varOut.toString() == "On");                             // 停流不改特征
    CHECK(cam.poolStats().nUsed == 0);
}

// 20260903 ZJH 终审 C1：本用例走的就是「帧比相机活得久」这条保活路径，它的正确性依赖 abi::Frame 里
// pKeepAlive 声明在 hoImage **之前**——成员逆序析构，池必须比引用它内存的 HImage 后死。谁「整理」结构体时
// 把这两行换回去，这里读到的就是已经 delete[] 掉的 arena（x86 上多半照样跑过，所以别指望本用例报错）
TEST_CASE("SimCamera: 相机先析构，帧仍持有像素（abi v2 帧持池）") {
    REQUIRE(HalconEngine::init(nullptr));
    FramePtr pHeld;
    {
        SimCamera cam(smallCam("SimD", 100.0, 4));
        QString strErr;
        REQUIRE(cam.open("SimD", &strErr));
        QMutex mutex;
        // 20260903 ZJH 终审 I7：主线程不能裸读 pHeld 等它就位——shared_ptr 是指针加控制块两个字，非原子，
        // 与相机工作线程的写并发就是数据竞争（UB）。另开一个 atomic<bool> 在锁内置位、主线程只轮询它
        std::atomic<bool> bGot{false};
        REQUIRE(cam.startGrab([&](const RawFrame& raw) {
            FramePtr p = buildFrame(raw, cam.pool(), "SimD", TriggerSource::Continuous, nullptr);
            QMutexLocker locker(&mutex);
            if (p && !pHeld) { pHeld = p; bGot.store(true); }   // 20260903 ZJH 只留第一帧，其余随即归池
        }, &strErr));
        for (int i = 0; i < 50 && !bGot.load(); ++i) QThread::msleep(10);
        cam.stopGrab();                                        // 20260903 ZJH 停流之后工作线程不再碰 pHeld，下面主线程独占，读它安全
        REQUIRE(pHeld);
        CHECK(cam.poolStats().nUsed == 1);
    }                                                          // 相机死了，池被帧持住
    CHECK(pHeld->hoImage.Width() == 64);
    CHECK(pHeld->hoImage.GetGrayval(47, 0).L() >= 240);        // 像素仍可读
    pHeld.reset();                                             // 最后一个引用放手：clearProc → 登记表里池已死或归还成功，都不能崩
    CHECK(BlockPoolRegistry::liveCount() >= 0);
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
