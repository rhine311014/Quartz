// 20260903 ZJH 模拟相机走真线程、真池、真 HImage：帧率、归池、池空丢帧、队列丢最旧与帧龄、HALCON 自检
#include <doctest/doctest.h>
#include "FrameBuilder.h"
#include "FrameQueue.h"
#include "HalconEngine.h"
#include "SimCamera.h"
#include <QDir>
#include <QMutex>
#include <QThread>
#include <QUuid>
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

namespace {
// 20260903 ZJH 回放用例的临时图目录：三张 64×48 灰度 PNG（名字故意 1/2/10，考自然序）+ 一张 32×32（尺寸不符要跳过）
struct FolderGuard { QString strDir; ~FolderGuard() { QDir(strDir).removeRecursively(); } };
QString makeImageFolder() {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_simfolder_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const int nGray[3] = {50, 100, 150};
    const char* szName[3] = {"img_1.png", "img_2.png", "img_10.png"};
    for (int i = 0; i < 3; ++i) {
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        img = img.ScaleImage(0.0, static_cast<double>(nGray[i]));   // 常量图：0 * 0 + gray
        img.WriteImage("png", 0, (strDir + QLatin1Char('/') + QLatin1String(szName[i])).toStdString().c_str());
    }
    HalconCpp::HImage bad;
    bad.GenImageConst("byte", 32, 32);
    // 20260903 ZJH 命名 img_bad 而非 bad_5：自然序按字符比较，'b' < 'i'，若叫 bad_5.png 会排在 img_1 前面，
    // 变成 m_lstFiles.first()、把回放尺寸定成 32×32，img_1/2/10 反倒成了「尺寸不符」——起名 img_ 前缀且首字符是字母（非数字），
    // 保证在 img_1/img_2/img_10 之后（QCollator：同前缀下数字段先于字母段），不动摇 open() 用第一张图定图幅的设计
    bad.WriteImage("png", 0, (strDir + QStringLiteral("/img_bad.png")).toStdString().c_str());
    return strDir;
}
// 20260904 ZJH Folder 特征与池守卫用例要的目录：两张同尺寸的常量灰度图，尺寸与灰度由参数给，
// 灰度就是这个目录的「指纹」——回调里读左上角像素即可断定帧来自哪个目录
QString makeUniformFolder(int nWidth, int nHeight, int nGray) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_simfolder2_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    for (int i = 1; i <= 2; ++i) {
        HalconCpp::HImage img;
        img.GenImageConst("byte", nWidth, nHeight);
        img = img.ScaleImage(0.0, static_cast<double>(nGray));
        img.WriteImage("png", 0, (strDir + QStringLiteral("/img_%1.png").arg(i)).toStdString().c_str());
    }
    return strDir;
}
struct Seen { QMutex mutex; std::vector<std::pair<quint64, int>> vec; };   // (件号, 左上角灰度)
ICamera::FrameHandler collectInto(Seen& seen, SimCamera& cam) {
    return [&seen, &cam](const RawFrame& raw) {
        { QMutexLocker l(&seen.mutex); seen.vec.push_back({raw.nPartNo, static_cast<int>(raw.pBlock->pData[0])}); }
        cam.pool()->release(raw.pBlock);   // 20260903 ZJH 不建 Frame，直接归还
    };
}
size_t seenCount(Seen& s) { QMutexLocker l(&s.mutex); return s.vec.size(); }
}

TEST_CASE("SimCamera: 文件夹回放——自然序、件号递增、尺寸不符跳过、循环/停流、软触发逐张") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeImageFolder();
    FolderGuard guard{strDir};
    SimCameraConfig cfg;
    cfg.strName = "SimF"; cfg.dFps = 100.0; cfg.nPoolBlocks = 4;
    cfg.strFolder = strDir;                                           // 20260903 ZJH 尺寸由第一张图决定，cfg 的 640×480 会被覆盖
    SimCamera cam(cfg);
    QString strErr;
    REQUIRE(cam.open("SimF", &strErr));
    CHECK(cam.fileCount() == 4);                                       // 扫描收了 4 个文件，尺寸不符的在产帧时跳过
    Seen seen;
    REQUIRE(cam.startGrab(collectInto(seen, cam), &strErr));
    for (int i = 0; i < 100 && seenCount(seen) < 7; ++i) QThread::msleep(10);
    cam.stopGrab();
    REQUIRE(seenCount(seen) >= 7);
    {
        QMutexLocker l(&seen.mutex);
        // 20260903 ZJH 顺序 1,2,10 → 灰度 50,100,150，img_bad 被跳过，然后循环
        CHECK(seen.vec[0].second == 50);
        CHECK(seen.vec[1].second == 100);
        CHECK(seen.vec[2].second == 150);
        CHECK(seen.vec[3].second == 50);
        for (size_t i = 0; i < seen.vec.size(); ++i) CHECK(seen.vec[i].first == i + 1);   // 件号 1 起单调，跨循环不回绕
    }
    // 20260903 ZJH 不循环：放完就不再产帧（线程照常喂狗），folderDone 为真
    REQUIRE(cam.setFeature("Loop", false, &strErr));
    REQUIRE(cam.setFeature("StartIndex", 0, &strErr));
    Seen once;
    REQUIRE(cam.startGrab(collectInto(once, cam), &strErr));
    for (int i = 0; i < 60; ++i) QThread::msleep(10);
    cam.stopGrab();
    CHECK(seenCount(once) == 3);
    CHECK(cam.folderDone());
    // 20260903 ZJH 软触发：每触发出下一张
    REQUIRE(cam.setFeature("Loop", true, &strErr));
    REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    Seen trig;
    REQUIRE(cam.startGrab(collectInto(trig, cam), &strErr));
    QThread::msleep(50);
    CHECK(seenCount(trig) == 0);
    REQUIRE(cam.softTrigger());
    for (int i = 0; i < 50 && seenCount(trig) < 1; ++i) QThread::msleep(10);
    REQUIRE(cam.softTrigger());
    for (int i = 0; i < 50 && seenCount(trig) < 2; ++i) QThread::msleep(10);
    cam.stopGrab();
    REQUIRE(seenCount(trig) == 2);
    { QMutexLocker l(&trig.mutex); CHECK(trig.vec[0].second == 50); CHECK(trig.vec[1].second == 100); }
    // 20260903 ZJH 空目录 / 不存在的目录：open 失败并报路径
    SimCameraConfig bad = cfg; bad.strName = "SimG"; bad.strFolder = strDir + QStringLiteral("/nope");
    SimCamera camBad(bad);
    CHECK_FALSE(camBad.open("SimG", &strErr));
    CHECK(strErr.contains("nope"));
}

// 20260904 ZJH 验收记录 Task 3 遗留 ④「Folder 特征无直接用例」与终审 C2 的池守卫必须一起写：
// 正是「换目录没有用例」这块缺口掩盖了 C2 —— close() 之后换成更大图幅的目录再 open()，池块还是旧尺寸，
// produceFromFolder 会往 64×48 的块里 memcpy 128×96，是越界写堆（UB、不抛不崩在当场），不是可恢复的错误。
// 本用例把三条都钉住：换同图幅目录要真的换、坏路径要当场拒绝并报路径、换大图幅要被守卫拦在 memcpy 之前
TEST_CASE("SimCamera: Folder 特征换目录生效、坏路径拒绝、换大图幅被池守卫拦下") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strA = makeUniformFolder(64, 48, 60);
    const QString strB = makeUniformFolder(64, 48, 180);
    const QString strBig = makeUniformFolder(128, 96, 200);
    FolderGuard guardA{strA}, guardB{strB}, guardBig{strBig};
    SimCameraConfig cfg;
    cfg.strName = "SimH"; cfg.dFps = 100.0; cfg.nPoolBlocks = 4;
    cfg.strFolder = strA;                                              // 20260904 ZJH 图幅由 A 的第一张图定成 64×48，池按它 init
    SimCamera cam(cfg);
    QString strErr;
    REQUIRE(cam.open("SimH", &strErr));
    Seen seenA;
    REQUIRE(cam.startGrab(collectInto(seenA, cam), &strErr));
    for (int i = 0; i < 100 && seenCount(seenA) < 2; ++i) QThread::msleep(10);
    cam.stopGrab();
    REQUIRE(seenCount(seenA) >= 2);
    { QMutexLocker l(&seenA.mutex); CHECK(seenA.vec[0].second == 60); }   // 帧来自 A 目录（灰度即指纹）
    // 20260904 ZJH 换到**同图幅**的另一个目录：停流状态下允许，帧立刻改从新目录出
    REQUIRE(cam.setFeature("Folder", strB, &strErr));
    QVariant varOut;
    REQUIRE(cam.getFeature("Folder", &varOut, &strErr));
    CHECK(varOut.toString() == strB);                                    // 写进去读得回来
    Seen seenB;
    REQUIRE(cam.startGrab(collectInto(seenB, cam), &strErr));
    for (int i = 0; i < 100 && seenCount(seenB) < 2; ++i) QThread::msleep(10);
    cam.stopGrab();
    REQUIRE(seenCount(seenB) >= 2);
    { QMutexLocker l(&seenB.mutex); CHECK(seenB.vec[0].second == 180); }  // 换目录真的生效，不是还在放 A
    // 20260904 ZJH 不存在的目录：setFeature 当场拒绝，报文点名路径（现场靠它判断是打错了还是盘没挂上）
    strErr.clear();
    CHECK_FALSE(cam.setFeature("Folder", strA + QStringLiteral("/nope"), &strErr));
    CHECK(strErr.contains("nope"));
    // 20260904 ZJH 终审 C2：换成更大图幅的目录，扫目录这一步没问题（文件是好的），但 open() 必须被池守卫拦下。
    // 拦不住的后果不是打不开相机，而是下一帧就把 12288 字节写进 3072 字节的块里
    strErr.clear();
    cam.close();
    REQUIRE(cam.setFeature("Folder", strBig, &strErr));
    CHECK_FALSE(cam.open("SimH", &strErr));
    CHECK(strErr.contains("池块"));
    CHECK(strErr.contains("128"));                                       // 报文里两个尺寸都要有：块多大、新图幅多大
    CHECK(strErr.contains("96"));
    CHECK(cam.poolStats().nUsed == 0);                                   // 拒绝路径不借块也不漏块
}
