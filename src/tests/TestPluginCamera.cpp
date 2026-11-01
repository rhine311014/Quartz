#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "Clock.h"              // 20260929 ZJH M9 C2：foundation::nowUs
#include "FrameBuilder.h"       // 20260929 ZJH M9 C2：buildFrame
#include "FrameQueue.h"         // 20260929 ZJH M9 C2：帧龄
#include "PluginCamera.h"
#include "SimCamera.h"            // 20260929 ZJH M9 C5：模拟相机不提供运行计数
#include "Watchdog.h"           // 20260905 ZJH 终审修复波（I2）新用例：断言 Watchdog::instance().snapshot() 里有没有这台相机
#include <algorithm>             // 20260905 ZJH std::any_of/std::find_if
#include <cstring>               // 20260929 ZJH M9 C3：std::memset
#include <string>                // 20260929 ZJH M9 C3：INFO 用 std::string（const char* 会打成地址）
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>   // 20261102 ZJH P4-7：核插件文件落在哪个目录
#include <QThread>
#ifndef NOMINMAX
#define NOMINMAX              // 20261014 ZJH Q12a-T2：别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>          // 20261014 ZJH Q12a-T2：QueryThreadCycleTime（量调用线程有没有自旋）

using namespace quartz::vision;

// 20260929 ZJH M9 C3：全文件共用一个宿主——同一目录只加载一次（宿主约束③），1.0 变体 Fake10 也从这里取
static CameraPluginHost& camHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras"));            // 20261102 ZJH 程序目录：演示用的假相机
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/cameras"));   // 20261102 ZJH P4-7：只给用例用的 1.0 变体 Fake10（不进程序目录）
        s_bLoaded = true;
    }
    return s_host;
}

static const QuartzCameraVTable* fakeVtable() {
    return camHost().vtableOf(QStringLiteral("Fake"));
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

// ======================= 20260929 ZJH M9 C3：相机接口 1.1 与像素格式（先红后绿） =======================
namespace {
// 20260929 ZJH 手工造一帧：从池里借块、按格式填像素（不经插件，单验建帧的格式逻辑）。
// Mono16 填 (行×宽+列) % 4096（12 位数据）；RGB 平面三个平面各填常数 10 / 20 / 30
RawFrame rawOf(const std::shared_ptr<quartz::foundation::ByteBlockPool>& pPool, PixelFormat eFmt, int nW, int nH) {
    RawFrame raw;
    raw.pBlock = pPool->acquire();
    REQUIRE(raw.pBlock != nullptr);
    raw.nWidth = nW;
    raw.nHeight = nH;
    raw.ePixel = eFmt;
    raw.nChannels = eFmt == PixelFormat::Rgb8Planar ? 3 : 1;
    raw.nValidBits = eFmt == PixelFormat::Mono16 ? 12 : 8;
    if (eFmt == PixelFormat::Mono16) {
        auto* p16 = reinterpret_cast<quint16*>(raw.pBlock->pData);
        for (int r = 0; r < nH; ++r)
            for (int c = 0; c < nW; ++c) p16[r * nW + c] = static_cast<quint16>((r * nW + c) % 4096);
    } else if (eFmt == PixelFormat::Rgb8Planar) {
        const size_t nPlane = static_cast<size_t>(nW) * static_cast<size_t>(nH);
        std::memset(raw.pBlock->pData, 10, nPlane);
        std::memset(raw.pBlock->pData + nPlane, 20, nPlane);
        std::memset(raw.pBlock->pData + 2 * nPlane, 30, nPlane);
    }
    return raw;
}
std::shared_ptr<quartz::foundation::ByteBlockPool> poolOf(size_t nBytes, int nBlocks) {
    auto pPool = std::make_shared<quartz::foundation::ByteBlockPool>();
    QString strErr;
    REQUIRE_MESSAGE(pPool->init(nBytes, nBlocks, &strErr), strErr.toStdString());
    BlockPoolRegistry::add(pPool);   // HALCON 的释放回调靠登记表反查
    return pPool;
}
QString typeOf(const HalconCpp::HImage& img) { return QString::fromUtf8(img.GetImageType().S().Text()); }
}

TEST_CASE("M9 C3 插件宿主：函数表 ≥ 1.0 大小就认（新函数用前判空），比 1.0 小或比宿主大都拒") {
    CHECK(CameraPluginHost::vtableSizeOk(static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V10)));
    CHECK(CameraPluginHost::vtableSizeOk(static_cast<unsigned int>(sizeof(QuartzCameraVTable))));
    CHECK_FALSE(CameraPluginHost::vtableSizeOk(static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V10 - sizeof(void*))));
    CHECK_FALSE(CameraPluginHost::vtableSizeOk(static_cast<unsigned int>(sizeof(QuartzCameraVTable) + sizeof(void*))));
}

TEST_CASE("M9 C3 1.1 宿主照常加载按 1.0 头编译的插件：帧按 Mono8 读、不碰帧尾字段；没有参数描述") {
    const QuartzCameraVTable* pVt10 = camHost().vtableOf(QStringLiteral("Fake10"));
    REQUIRE(pVt10 != nullptr);
    CHECK(pVt10->nStructSize == static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V10));
    CameraSpec spec = fakeSpec();
    spec.strBrand = QStringLiteral("Fake10");
    PluginCamera cam(pVt10, spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.startGrab(nullptr, &strErr));
    RawFrame raw;
    QElapsedTimer timer; timer.start();
    bool bGot = false;
    while (timer.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(5);
    REQUIRE(bGot);
    CHECK(raw.ePixel == PixelFormat::Mono8);   // Fake10 的帧尾两字段故意填垃圾：宿主读了就会变成 Unknown
    CHECK(raw.nValidBits == 8);
    const quartz::abi::FramePtr pFrame = buildFrame(raw, cam.pool(), QStringLiteral("Cam1"), quartz::abi::TriggerSource::Continuous, &strErr, 0);
    REQUIRE_MESSAGE(pFrame, strErr.toStdString());
    CHECK(typeOf(pFrame->hoImage) == QStringLiteral("byte"));
    FeatureInfo fi;
    CHECK_FALSE(cam.featureInfo(QStringLiteral("Width"), &fi, &strErr));   // 1.0 函数表里没有 getFeatureInfo
    CHECK_FALSE(strErr.isEmpty());
    cam.stopGrab();
    cam.close();
}

TEST_CASE("M9 C3 建帧：Mono16 建成 uint2 图且像素原值；RGB 平面建成三通道图；格式与通道数对不上拒绝") {
    auto pPool = poolOf(64 * 48 * 3, 4);
    QString strErr;
    const quartz::abi::FramePtr p16 = buildFrame(rawOf(pPool, PixelFormat::Mono16, 64, 48), pPool, QStringLiteral("Cam1"),
                                                 quartz::abi::TriggerSource::Continuous, &strErr, 0);
    REQUIRE_MESSAGE(p16, strErr.toStdString());
    CHECK(typeOf(p16->hoImage) == QStringLiteral("uint2"));
    CHECK(p16->hoImage.GetGrayval(1, 2).D() == doctest::Approx((1 * 64 + 2) % 4096));
    CHECK(p16->hoImage.GetGrayval(47, 63).D() == doctest::Approx((47 * 64 + 63) % 4096));
    const quartz::abi::FramePtr pRgb = buildFrame(rawOf(pPool, PixelFormat::Rgb8Planar, 64, 48), pPool, QStringLiteral("Cam1"),
                                                  quartz::abi::TriggerSource::Continuous, &strErr, 0);
    REQUIRE_MESSAGE(pRgb, strErr.toStdString());
    CHECK(pRgb->hoImage.CountChannels() == 3);
    CHECK(typeOf(pRgb->hoImage) == QStringLiteral("byte"));
    CHECK(pRgb->hoImage.AccessChannel(1).GetGrayval(0, 0).D() == doctest::Approx(10.0));
    CHECK(pRgb->hoImage.AccessChannel(2).GetGrayval(5, 5).D() == doctest::Approx(20.0));
    CHECK(pRgb->hoImage.AccessChannel(3).GetGrayval(47, 63).D() == doctest::Approx(30.0));
    RawFrame bad = rawOf(pPool, PixelFormat::Mono16, 64, 48);
    bad.nChannels = 3;                                                  // 单通道格式却说三通道
    const int nUsedBefore = pPool->stats().nUsed;
    CHECK_FALSE(buildFrame(bad, pPool, QStringLiteral("Cam1"), quartz::abi::TriggerSource::Continuous, &strErr, 0));
    CHECK(pPool->stats().nUsed == nUsedBefore - 1);                     // 拒绝时块当场归还
}

TEST_CASE("M9 C3 RGB 平面帧：三个通道的引用都放掉块才归还——单独留住一个通道也保住块") {
    auto pPool = poolOf(32 * 16 * 3, 2);
    QString strErr;
    quartz::abi::FramePtr pRgb = buildFrame(rawOf(pPool, PixelFormat::Rgb8Planar, 32, 16), pPool, QStringLiteral("Cam1"),
                                            quartz::abi::TriggerSource::Continuous, &strErr, 0);
    REQUIRE_MESSAGE(pRgb, strErr.toStdString());
    CHECK(pPool->stats().nUsed == 1);
    HalconCpp::HImage hoGreen = pRgb->hoImage.AccessChannel(2);   // 单独留住绿色通道
    pRgb.reset();                                                 // 帧放掉：红、蓝两个通道随之释放
    CHECK(pPool->stats().nUsed == 1);                             // 绿色通道还在用：块不能还
    CHECK(hoGreen.GetGrayval(3, 3).D() == doctest::Approx(20.0));  // 且像素还是对的（没被下一帧覆盖）
    hoGreen.Clear();
    CHECK(pPool->stats().nUsed == 0);                             // 三个通道都放掉：块归还
}

TEST_CASE("M9 C3 假相机 PixelFormat=Mono16 / RGB8：插件帧带格式，宿主建成 uint2 / 三通道") {
    for (const char* szFmt : {"Mono16", "RGB8"}) {
        INFO(std::string(szFmt));
        CameraSpec spec = fakeSpec();
        spec.mapFeatures.insert(QStringLiteral("PixelFormat"), QString::fromLatin1(szFmt));
        PluginCamera cam(fakeVtable(), spec);
        QString strErr;
        REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
        const bool bRgb = std::string(szFmt) == "RGB8";
        CHECK(cam.pool()->stats().nBlockBytes >= (bRgb ? 64u * 48u * 3u : 64u * 48u * 2u));   // 池块按格式装得下
        REQUIRE(cam.startGrab(nullptr, &strErr));
        RawFrame raw;
        QElapsedTimer timer; timer.start();
        bool bGot = false;
        while (timer.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(5);
        REQUIRE(bGot);
        CHECK(raw.ePixel == (bRgb ? PixelFormat::Rgb8Planar : PixelFormat::Mono16));
        CHECK(raw.nChannels == (bRgb ? 3 : 1));
        CHECK(raw.nValidBits == (bRgb ? 8 : 12));
        const quartz::abi::FramePtr pFrame = buildFrame(raw, cam.pool(), QStringLiteral("Cam1"), quartz::abi::TriggerSource::Continuous, &strErr, 0);
        REQUIRE_MESSAGE(pFrame, strErr.toStdString());
        CHECK(typeOf(pFrame->hoImage) == (bRgb ? QStringLiteral("byte") : QStringLiteral("uint2")));
        CHECK(pFrame->hoImage.CountChannels() == (bRgb ? 3 : 1));
        cam.stopGrab();
        cam.close();
    }
}

TEST_CASE("M9 C3 参数描述（1.1 插件）：整数范围与步长、枚举项、当前值、读写；没有的参数报错") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    FeatureInfo fi;
    REQUIRE_MESSAGE(cam.featureInfo(QStringLiteral("Width"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strType == QStringLiteral("int"));
    CHECK(fi.bHasRange);
    CHECK(fi.dMin == doctest::Approx(16.0));
    CHECK(fi.dMax == doctest::Approx(4096.0));
    CHECK(fi.dInc == doctest::Approx(16.0));
    CHECK(fi.strValue == QStringLiteral("64"));
    CHECK(fi.strAccess == QStringLiteral("rw"));
    REQUIRE_MESSAGE(cam.featureInfo(QStringLiteral("PixelFormat"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strType == QStringLiteral("enum"));
    CHECK(fi.lstEntries == QStringList{QStringLiteral("Mono8"), QStringLiteral("Mono16"), QStringLiteral("RGB8")});
    CHECK(fi.strValue == QStringLiteral("Mono8"));
    REQUIRE_MESSAGE(cam.featureInfo(QStringLiteral("ExposureTime"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strType == QStringLiteral("float"));
    CHECK(fi.dMax > fi.dMin);
    strErr.clear();
    CHECK_FALSE(cam.featureInfo(QStringLiteral("NoSuchFeature"), &fi, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    cam.close();
}

// ======================= 20260929 ZJH M9 C4：下发顺序与配置副本（先红后绿） =======================
TEST_CASE("M9 C4 打开时按 ROI 约束的顺序下发：小宽度配大偏移照样生效（字母序会先写偏移、那时宽还是缺省值，被拒）") {
    CameraSpec spec = fakeSpec();                                            // Width 64、Height 48
    spec.mapFeatures.insert(QStringLiteral("Width"), QStringLiteral("48"));
    spec.mapFeatures.insert(QStringLiteral("OffsetX"), QStringLiteral("4040"));   // 4040 + 48 ≤ 4096 合法；先写偏移时 4040 + 64 > 4096
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("OffsetX"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("4040"));
    REQUIRE(cam.getFeature(QStringLiteral("Width"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("48"));
    cam.close();
}

TEST_CASE("M9 C4 在线改参记进相机自己的配置副本：关了再开（断线重连的路径）按新值重放，不回退成方案原值") {
    CameraSpec spec = fakeSpec();
    spec.mapFeatures.insert(QStringLiteral("Gain"), QStringLiteral("1"));
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.setFeature(QStringLiteral("Gain"), 5.0, &strErr));
    cam.rememberFeature(QStringLiteral("Gain"), QStringLiteral("5"));
    cam.close();
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("Gain"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(5.0));
    cam.close();
}

TEST_CASE("M9 C4 打开相机重放配置时跳过触发延时（归工位触发配置，由装配层在触发打开之后下发）") {
    CameraSpec spec = fakeSpec();
    spec.mapFeatures.insert(QStringLiteral("TriggerDelay"), QStringLiteral("999"));
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("TriggerDelay"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(0.0));   // 没被写进去
    cam.close();
}

TEST_CASE("M9 C5 运行计数上提到接口：插件相机的 runCounters 与 stats 一致、连着；模拟相机不提供计数、恒连着") {
    PluginCamera cam(fakeVtable(), fakeSpec());
    QString strErr;
    REQUIRE(cam.open(QString(), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    RawFrame raw;
    QElapsedTimer timer; timer.start();
    int nGot = 0;
    while (timer.elapsed() < 3000 && nGot < 2) {
        if (cam.popRaw(&raw)) { cam.pool()->release(raw.pBlock); ++nGot; } else QThread::msleep(5);
    }
    cam.stopGrab();
    REQUIRE(nGot == 2);
    const ICamera& iface = cam;   // 走接口，不走 PluginCamera 自己的 stats()
    CameraRunCounters rc;
    REQUIRE(iface.runCounters(&rc));
    const PluginCameraStats st = cam.stats();
    CHECK(rc.nFrames == st.nFrames);
    CHECK(rc.nFrames >= 2u);
    CHECK(rc.nLostPacket == st.nLostPacket);
    CHECK(rc.nPoolStarved == st.nPoolStarved);
    CHECK(rc.nSpscDropped == st.nSpscDropped);
    CHECK(rc.nLastFrameUs == st.nLastFrameUs);
    CHECK(iface.isConnected());
    cam.close();
    CHECK_FALSE(iface.isConnected());
    SimCameraConfig cfg;
    SimCamera sim(cfg);
    const ICamera& simIface = sim;
    CHECK_FALSE(simIface.runCounters(&rc));
    CHECK(simIface.isConnected());
}

// 20261013 ZJH Q10a-T1（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R5）：假相机的时间模型——
// SimTriggerCallUs = 软触发调用本身阻塞多久（模拟 GigE 软触发一次往返），帧照旧在调用线程上同步产出
TEST_CASE("Q10a-T1 fake camera: SimTriggerCallUs blocks the softTrigger call itself and the frame is still produced synchronously") {
    CameraSpec spec = fakeSpec();
    spec.mapFeatures.insert(QStringLiteral("SimTriggerCallUs"), QStringLiteral("30000"));
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("SimTriggerCallUs"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("30000"));
    QElapsedTimer t;
    t.start();
    REQUIRE(cam.softTrigger());
    const qint64 nCallMs = t.elapsed();   // 20261013 ZJH 触发调用耗时
    CHECK(nCallMs >= 29);
    RawFrame raw;
    CHECK(cam.popRaw(&raw));              // 20261013 ZJH 同步产帧：调用返回时帧已在 SPSC
    if (raw.pBlock) cam.pool()->release(raw.pBlock);
    cam.stopGrab();
    cam.close();
}

// 20261013 ZJH Q10a-T1：SimFrameDelayUs > 0 时软触发只登记、马上返回，帧在延时之后由插件的产帧线程产出（模拟曝光 + 传输）；
// 取流时不许改它（改了会出现两个生产者）；停取流时没产的作废（不产帧、块不漏）
TEST_CASE("Q10a-T1 fake camera: SimFrameDelayUs returns at once and delivers the frame after the delay; stopping the grab drops what is pending") {
    CameraSpec spec = fakeSpec(4);
    spec.mapFeatures.insert(QStringLiteral("SimFrameDelayUs"), QStringLiteral("60000"));
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    CHECK_FALSE(cam.setFeature(QStringLiteral("SimFrameDelayUs"), QStringLiteral("0"), &strErr));   // 20261013 ZJH 取流时拒
    const qint64 nTrigUs = quartz::foundation::nowUs();
    QElapsedTimer t;
    t.start();
    REQUIRE(cam.softTrigger());
    CHECK(t.elapsed() < 20);              // 20261013 ZJH 立刻返回
    RawFrame raw;
    CHECK_FALSE(cam.popRaw(&raw));        // 20261013 ZJH 帧还没到
    bool bGot = false;
    while (t.elapsed() < 3000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(2);
    REQUIRE(bGot);
    const qint64 nLatencyUs = raw.nTsUs - nTrigUs;   // 20261013 ZJH 触发 → 帧到达主机
    INFO("latency us = " << nLatencyUs);
    CHECK(nLatencyUs >= 55000);
    CHECK(nLatencyUs < 1000000);
    cam.pool()->release(raw.pBlock);
    // 20261013 ZJH 再戳一下就停取流：登记的那一笔作废——再起取流也不会冒出这一帧
    REQUIRE(cam.softTrigger());
    cam.stopGrab();
    QThread::msleep(150);
    CHECK_FALSE(cam.popRaw(&raw));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    QThread::msleep(150);
    CHECK_FALSE(cam.popRaw(&raw));        // 20261013 ZJH 停取流前登记的那一笔不会在重起之后补出来
    cam.stopGrab();
    const quartz::foundation::BlockPoolStats st = cam.pool()->stats();
    CHECK(st.nFree == st.nTotal);         // 20261013 ZJH 块一块不漏
    cam.close();
}

// 20261014 ZJH Q10a 评审 A-M16：假相机的两个时间模型参数也有描述（设备窗口的参数表要列得出来）
TEST_CASE("Q10a review fake camera: SimTriggerCallUs and SimFrameDelayUs have feature info") {
    CameraSpec spec = fakeSpec(4);
    spec.mapFeatures.insert(QStringLiteral("SimFrameDelayUs"), QStringLiteral("1500"));
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    FeatureInfo fi;
    REQUIRE_MESSAGE(cam.featureInfo(QStringLiteral("SimFrameDelayUs"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strType == QStringLiteral("int"));
    CHECK(fi.strValue == QStringLiteral("1500"));
    REQUIRE_MESSAGE(cam.featureInfo(QStringLiteral("SimTriggerCallUs"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strValue == QStringLiteral("0"));
    cam.close();
}

// 20261014 ZJH Q12a-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §3，裁定 Q12a-R4）：SimWaitMode——
// timer 模式用高精度可等待计时器等触发调用（整段）、不占调用线程的核；spin 模式（缺省）照旧自旋。量调用线程的 CPU 周期（QueryThreadCycleTime：
// GetThreadTimes 按 15.6 ms 一跳计，量不出 1 ms 的自旋）。每种模式戳 5 下，触发调用各 1 ms（1 ms 在 spin 模式下整段自旋）
TEST_CASE("Q12a-T2 fake camera: SimWaitMode=timer waits out the trigger call without burning the calling thread, spin burns it") {
    for (const QString& strMode : {QStringLiteral("spin"), QStringLiteral("timer")}) {
        INFO("mode " << strMode.toStdString());
        CameraSpec spec = fakeSpec(8);
        spec.mapFeatures.insert(QStringLiteral("SimTriggerCallUs"), QStringLiteral("1000"));
        spec.mapFeatures.insert(QStringLiteral("SimWaitMode"), strMode);
        PluginCamera cam(fakeVtable(), spec);
        QString strErr;
        REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
        REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
        REQUIRE(cam.startGrab(nullptr, &strErr));
        QVariant v;
        REQUIRE(cam.getFeature(QStringLiteral("SimWaitMode"), &v, &strErr));
        CHECK(v.toString() == strMode);   // 20261014 ZJH 读回
        REQUIRE(cam.softTrigger());       // 20261014 ZJH 预热一下（timer 模式第一次要建本线程的计时器）
        RawFrame raw;
        if (cam.popRaw(&raw) && raw.pBlock) cam.pool()->release(raw.pBlock);
        ULONG64 nCycles0 = 0;   // 20261014 ZJH 调用线程起始周期
        REQUIRE(QueryThreadCycleTime(GetCurrentThread(), &nCycles0));
        const qint64 nT0 = quartz::foundation::nowUs();
        for (int i = 0; i < 5; ++i) {   // 20261014 ZJH 戳 5 下，帧同步产出、取走还块
            REQUIRE(cam.softTrigger());
            if (cam.popRaw(&raw) && raw.pBlock) cam.pool()->release(raw.pBlock);
        }
        const qint64 nWallUs = quartz::foundation::nowUs() - nT0;   // 20261014 ZJH 墙钟
        ULONG64 nCycles1 = 0;
        REQUIRE(QueryThreadCycleTime(GetCurrentThread(), &nCycles1));
        const double dMegaCycles = static_cast<double>(nCycles1 - nCycles0) / 1.0e6;   // 20261014 ZJH 调用线程花掉的周期（百万）
        INFO("wall us " << nWallUs << ", mega cycles " << dMegaCycles);
        CHECK(nWallUs >= 5000);   // 20261014 ZJH 两种模式都要等够（每下 ≥ 1 ms）
        if (strMode == QStringLiteral("spin")) {
            CHECK(dMegaCycles > 2.0);    // 20261014 ZJH 5 ms 自旋：按最低 1 GHz 算也有 5 M 周期
        } else {
            CHECK(dMegaCycles < 1.5);    // 20261014 ZJH 等的时候不占核（只剩系统调用与产 64×48 小帧）
            CHECK(nWallUs < 5 * 4000);   // 20261014 ZJH 计时器精度：每下 < 4 ms
        }
        cam.stopGrab();
        cam.close();
    }
}

// 20261014 ZJH Q12a-T2：timer 模式的延时产帧照样按时到（触发 → 帧到主机 ≥ 延时、不晚太多）；只认 spin / timer；参数有描述
TEST_CASE("Q12a-T2 fake camera: SimWaitMode=timer delivers delayed frames on time, rejects unknown modes and has feature info") {
    {
        // 20261014 ZJH Q12a 评审 B 变异 12：没设等待方式的相机是 spin（Q10a 满载基准的口径靠它不变）
        PluginCamera camDefault(fakeVtable(), fakeSpec(4));
        QString strDefErr;
        REQUIRE_MESSAGE(camDefault.open(QString(), &strDefErr), strDefErr.toStdString());
        QVariant vDefault;
        REQUIRE(camDefault.getFeature(QStringLiteral("SimWaitMode"), &vDefault, &strDefErr));
        CHECK(vDefault.toString() == QStringLiteral("spin"));
        camDefault.close();
    }
    CameraSpec spec = fakeSpec(8);
    spec.mapFeatures.insert(QStringLiteral("SimFrameDelayUs"), QStringLiteral("20000"));
    spec.mapFeatures.insert(QStringLiteral("SimWaitMode"), QStringLiteral("timer"));
    PluginCamera cam(fakeVtable(), spec);
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    CHECK_FALSE(cam.setFeature(QStringLiteral("SimWaitMode"), QStringLiteral("busy"), &strErr));   // 20261014 ZJH 只认 spin / timer
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("SimWaitMode"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("timer"));   // 20261014 ZJH 拒了不改
    FeatureInfo fi;
    REQUIRE_MESSAGE(cam.featureInfo(QStringLiteral("SimWaitMode"), &fi, &strErr), strErr.toStdString());
    CHECK(fi.strType == QStringLiteral("enum"));
    CHECK(fi.strValue == QStringLiteral("timer"));
    CHECK(fi.lstEntries == QStringList{QStringLiteral("spin"), QStringLiteral("timer")});
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    REQUIRE(cam.startGrab(nullptr, &strErr));
    for (int i = 0; i < 3; ++i) {   // 20261014 ZJH 三拍
        const qint64 nTrigUs = quartz::foundation::nowUs();   // 20261014 ZJH 戳的时刻
        REQUIRE(cam.softTrigger());
        RawFrame raw;
        QElapsedTimer t;
        t.start();
        bool bGot = false;   // 20261014 ZJH 取到没有
        while (t.elapsed() < 2000 && !(bGot = cam.popRaw(&raw))) QThread::msleep(1);
        REQUIRE(bGot);
        const qint64 nLatencyUs = raw.nTsUs - nTrigUs;   // 20261014 ZJH 触发 → 帧到主机
        INFO("shot " << i << " latency us " << nLatencyUs);
        CHECK(nLatencyUs >= 20000);   // 20261014 ZJH 不早于延时
        CHECK(nLatencyUs < 40000);    // 20261014 ZJH 不晚太多（粗等走条件变量、末段走高精度计时器）
        cam.pool()->release(raw.pBlock);
    }
    cam.stopGrab();
    cam.close();
}

// 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条）：按 1.0 口径编的 Fake10 只给用例用，落 testroot/plugins/cameras；程序目录只留演示用的假相机
TEST_CASE("P4-7 the test-only camera variant Fake10 lives under testroot, not in the program's plugins/cameras; the demo fake stays") {
    const QString strApp = QCoreApplication::applicationDirPath();   // 20261102 ZJH exe 目录
    CHECK_FALSE(QFileInfo::exists(strApp + QStringLiteral("/plugins/cameras/quartz_cam_fake10.dll")));      // 20261102 ZJH 程序目录里没有
    CHECK(QFileInfo::exists(strApp + QStringLiteral("/testroot/plugins/cameras/quartz_cam_fake10.dll")));   // 20261102 ZJH 在用例目录
    CHECK(QFileInfo::exists(strApp + QStringLiteral("/testroot/plugins/cameras/quartz_cam_fake10.json")));  // 20261102 ZJH 清单跟着 DLL 走
    CHECK(QFileInfo::exists(strApp + QStringLiteral("/plugins/cameras/quartz_cam_fake.dll")));              // 20261102 ZJH 演示用的照旧在程序目录
}
