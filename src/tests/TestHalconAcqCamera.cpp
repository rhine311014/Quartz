// 20260929 ZJH M9 C5（设计 §1「C5 细化」，先红后绿）：通用 GenICam 相机走 HALCON 文件接口的全链用例——不要硬件。
// 顺序敏感的用例用序列文件（.seq，一行一个图名）定死顺序：文件接口读目录的顺序文档没写，不押它。
// 真机（GenICamTL 装好后）用例在测试套件 genicam_real 下、缺省跳过：quartz_tests -ts=genicam_real --no-skip 单独跑
#include "Clock.h"
#include "FrameBuilder.h"
#include "HalconAcqCamera.h"
#include "HalconEngine.h"
#include <HalconCpp.h>
#include <doctest/doctest.h>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QMutex>
#include <QThread>
#include <QUuid>
#include <cstring>
#include <string>
#include <vector>

using namespace quartz::vision;

namespace {
// 20260929 ZJH 临时目录：用例结束整个删掉
struct DirGuard { QString strDir; ~DirGuard() { if (!strDir.isEmpty()) QDir(strDir).removeRecursively(); } };
QString makeDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_acq_%1_").arg(QLatin1String(szTag)) + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    return strDir;
}
// 20260929 ZJH 常量灰度图（byte / uint2），值就是这张图的「指纹」
void writeGray(const QString& strPath, const char* szType, int nW, int nH, double dValue) {
    HalconCpp::HImage img;
    img.GenImageConst(szType, nW, nH);
    img = img.ScaleImage(0.0, dValue);   // 常量图：0 × 像素 + 值
    img.WriteImage("png", 0, strPath.toUtf8().constData());
}
// 20260929 ZJH 常量彩色图：R / G / B 三个平面各一个值
void writeRgb(const QString& strPath, int nW, int nH, int nR, int nG, int nB) {
    HalconCpp::HImage r, g, b;
    r.GenImageConst("byte", nW, nH);
    g.GenImageConst("byte", nW, nH);
    b.GenImageConst("byte", nW, nH);
    r = r.ScaleImage(0.0, nR);
    g = g.ScaleImage(0.0, nG);
    b = b.ScaleImage(0.0, nB);
    r.Compose3(g, b).WriteImage("png", 0, strPath.toUtf8().constData());
}
// 20260929 ZJH 序列文件：一行一个图的绝对路径（UTF-8），文件接口按行序循环放
QString writeSeq(const QString& strDir, const QStringList& lstFiles) {
    const QString strSeq = strDir + QStringLiteral("/list.seq");
    QFile f(strSeq);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    for (const QString& strFile : lstFiles) f.write((strFile + QStringLiteral("\n")).toUtf8());
    f.close();
    return strSeq;
}
CameraSpec fileSpec(const QString& strCameraType, double dFps = 50.0, int nPoolBlocks = 4) {
    CameraSpec spec;
    spec.strName = QStringLiteral("G1");
    spec.strBrand = QStringLiteral("GenICam");
    spec.strInterface = QStringLiteral("File");
    spec.strCameraType = strCameraType;
    spec.dFps = dFps;
    spec.nPoolBlocks = nPoolBlocks;
    return spec;
}
// 20260929 ZJH 收到的一帧：元数据 + 左上角像素（RGB 取三个平面各自的第一个）
struct Seen {
    PixelFormat ePixel = PixelFormat::Unknown;
    int     nW = 0, nH = 0, nCh = 0, nBits = 0;
    quint64 nFrameId = 0;
    qint64  nTsUs = 0;
    int     v0 = -1, v1 = -1, v2 = -1;
};
struct Got {
    QMutex            mutex;
    std::vector<Seen> vec;
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    Seen at(size_t i) { QMutexLocker l(&mutex); return i < vec.size() ? vec[i] : Seen{}; }
};
ICamera::FrameHandler collect(Got& got, HalconAcqCamera& cam) {
    return [&got, &cam](const RawFrame& raw) {
        Seen s;
        s.ePixel = raw.ePixel; s.nW = raw.nWidth; s.nH = raw.nHeight; s.nCh = raw.nChannels; s.nBits = raw.nValidBits;
        s.nFrameId = raw.nFrameId; s.nTsUs = raw.nTsUs;
        const size_t nPlane = static_cast<size_t>(raw.nWidth) * static_cast<size_t>(raw.nHeight);
        if (raw.ePixel == PixelFormat::Mono16) {
            quint16 u = 0;
            std::memcpy(&u, raw.pBlock->pData, sizeof(u));
            s.v0 = u;
        } else {
            s.v0 = raw.pBlock->pData[0];
            if (raw.ePixel == PixelFormat::Rgb8Planar) { s.v1 = raw.pBlock->pData[nPlane]; s.v2 = raw.pBlock->pData[2 * nPlane]; }
        }
        { QMutexLocker l(&got.mutex); got.vec.push_back(s); }
        cam.pool()->release(raw.pBlock);   // 不建帧，直接归还
    };
}
bool waitCount(Got& got, size_t nWant, int nMs) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < nMs) { if (got.count() >= nWant) return true; QThread::msleep(5); }
    return got.count() >= nWant;
}
}

TEST_CASE("M9 C5 采集接口在不在：文件接口随 HALCON 装着；不存在的接口报没装、打不开、不留半开状态") {
    CHECK(HalconAcqCamera::interfaceInstalled(QStringLiteral("File")));
    QString strWhere;
    CHECK_FALSE(HalconAcqCamera::interfaceInstalled(QStringLiteral("NoSuchIface"), &strWhere));
    CHECK_FALSE(strWhere.isEmpty());   // 说清去哪找过
    CameraSpec spec = fileSpec(QStringLiteral("default"));
    spec.strInterface = QStringLiteral("NoSuchIface");
    HalconAcqCamera cam(spec);
    QString strErr;
    CHECK_FALSE(cam.open(QString(), &strErr));
    CHECK(strErr.contains(QStringLiteral("没装")));
    CHECK(cam.pool() == nullptr);
    CHECK_FALSE(cam.isConnected());
}

TEST_CASE("M9 C5 文件接口路径不存在：打开失败并带 HALCON 的说明，不留半开状态") {
    REQUIRE(HalconEngine::init(nullptr));
    HalconAcqCamera cam(fileSpec(QDir::tempPath() + QStringLiteral("/quartz_acq_missing_") + QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QString strErr;
    CHECK_FALSE(cam.open(QString(), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(cam.pool() == nullptr);
    CHECK_FALSE(cam.isConnected());
}

TEST_CASE("M9 C5 文件接口 8 位：按帧率连续取、第一张不被探图吃掉、逐值核对、帧号与时刻、运行计数") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeDir("mono8");
    DirGuard guard{strDir};
    QStringList lst;
    for (int i = 0; i < 3; ++i) {
        const QString strFile = strDir + QStringLiteral("/img%1.png").arg(i);
        writeGray(strFile, "byte", 64, 48, 10.0 * (i + 1));   // 10 / 20 / 30
        lst << strFile;
    }
    HalconAcqCamera cam(fileSpec(writeSeq(strDir, lst), 50.0, 4));
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.pool() != nullptr);
    CHECK(cam.pool()->stats().nTotal == 4);
    CHECK(cam.pool()->stats().nBlockBytes >= 64u * 48u);
    CHECK(cam.isConnected());
    Got got;
    const qint64 nT0 = quartz::foundation::nowUs();
    REQUIRE_MESSAGE(cam.startGrab(collect(got, cam), &strErr), strErr.toStdString());
    CHECK(waitCount(got, 4, 3000));
    cam.stopGrab();
    REQUIRE(got.count() >= 4);
    CHECK(got.at(0).v0 == 10);   // 探图没吃掉第一张（探完关了重开）
    CHECK(got.at(1).v0 == 20);
    CHECK(got.at(2).v0 == 30);
    CHECK(got.at(3).v0 == 10);   // 序列放完从头循环
    for (size_t i = 0; i < 4; ++i) {
        const Seen s = got.at(i);
        CHECK(s.ePixel == PixelFormat::Mono8);
        CHECK(s.nW == 64);
        CHECK(s.nH == 48);
        CHECK(s.nCh == 1);
        CHECK(s.nBits == 8);
        CHECK(s.nFrameId == i + 1);
        CHECK(s.nTsUs >= nT0);   // 主机单调时钟
    }
    // 按 50 fps 定节拍（名义 20 ms 一帧），不许读盘空转：三个间隔平均不短于 12 ms
    CHECK(got.at(3).nTsUs - got.at(0).nTsUs >= 3 * 12000);
    CameraRunCounters rc;
    REQUIRE(cam.runCounters(&rc));
    CHECK(rc.nFrames >= 4u);
    CHECK(rc.nLastFrameUs >= nT0);
    cam.close();
    CHECK_FALSE(cam.isConnected());
}

TEST_CASE("M9 C5 文件接口 16 位与彩色：uint2 → Mono16（有效位 16），三通道 → RGB 平面（R、G、B 依次），建帧后 HALCON 图对得上") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeDir("fmt");
    DirGuard guard{strDir};
    SUBCASE("16 位") {
        const QString strFile = strDir + QStringLiteral("/u16.png");
        writeGray(strFile, "uint2", 32, 24, 1000.0);
        HalconAcqCamera cam(fileSpec(strFile));
        QString strErr;
        REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
        CHECK(cam.pool()->stats().nBlockBytes >= 32u * 24u * 2u);
        Got got;
        REQUIRE(cam.startGrab(collect(got, cam), &strErr));
        CHECK(waitCount(got, 1, 3000));
        cam.stopGrab();
        REQUIRE(got.count() >= 1);
        CHECK(got.at(0).ePixel == PixelFormat::Mono16);
        CHECK(got.at(0).nBits == 16);
        CHECK(got.at(0).v0 == 1000);
        cam.close();
    }
    SUBCASE("彩色") {
        const QString strFile = strDir + QStringLiteral("/rgb.png");
        writeRgb(strFile, 32, 24, 10, 20, 30);
        HalconAcqCamera cam(fileSpec(strFile));
        QString strErr;
        REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
        CHECK(cam.pool()->stats().nBlockBytes >= 32u * 24u * 3u);
        Got got;
        REQUIRE(cam.startGrab(collect(got, cam), &strErr));
        CHECK(waitCount(got, 1, 3000));
        cam.stopGrab();
        REQUIRE(got.count() >= 1);
        CHECK(got.at(0).ePixel == PixelFormat::Rgb8Planar);
        CHECK(got.at(0).nCh == 3);
        CHECK(got.at(0).v0 == 10);
        CHECK(got.at(0).v1 == 20);
        CHECK(got.at(0).v2 == 30);
        // 再取一帧、这回建成 HALCON 帧：走的是与装配层同一个 buildFrame（C3 的平面 RGB 路径）
        std::vector<quartz::abi::FramePtr> vecFrames;
        QMutex mtx;
        REQUIRE(cam.startGrab([&](const RawFrame& raw) {
            QString strE;
            quartz::abi::FramePtr p = buildFrame(raw, cam.pool(), QStringLiteral("G1"), quartz::abi::TriggerSource::Continuous, &strE);
            if (!p) { cam.pool()->release(raw.pBlock); return; }
            QMutexLocker l(&mtx);
            vecFrames.push_back(p);
        }, &strErr));
        QElapsedTimer t; t.start();
        while (t.elapsed() < 3000) { { QMutexLocker l(&mtx); if (!vecFrames.empty()) break; } QThread::msleep(5); }
        cam.stopGrab();
        QMutexLocker l(&mtx);
        REQUIRE_FALSE(vecFrames.empty());
        CHECK(vecFrames.front()->hoImage.CountChannels().L() == 3);
        HalconCpp::HImage g = vecFrames.front()->hoImage.AccessChannel(2);
        CHECK(static_cast<int>(g.GetGrayval(0, 0).D()) == 20);
        vecFrames.clear();
        cam.close();
    }
}

TEST_CASE("M9 C5 文件接口模拟软触发：触发模式下不触发不出帧、触发几次出几帧；未取流时软触发为假；回到连续照常出帧") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeDir("trig");
    DirGuard guard{strDir};
    const QString strFile = strDir + QStringLiteral("/a.png");
    writeGray(strFile, "byte", 32, 24, 50.0);
    HalconAcqCamera cam(fileSpec(strFile, 100.0));
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(cam.setFeature(QStringLiteral("TriggerSource"), QStringLiteral("Software"), &strErr), strErr.toStdString());
    CHECK_FALSE(cam.softTrigger());   // 没在取流
    Got got;
    REQUIRE(cam.startGrab(collect(got, cam), &strErr));
    QThread::msleep(200);
    CHECK(got.count() == 0);          // 不触发不出帧
    CHECK(cam.softTrigger());
    CHECK(cam.softTrigger());
    CHECK(cam.softTrigger());
    CHECK(waitCount(got, 3, 2000));
    QThread::msleep(150);
    CHECK(got.count() == 3);          // 触发几次出几帧
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("TriggerMode"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("On"));
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strErr));
    CHECK(waitCount(got, 6, 2000));   // 回到连续：照帧率出
    cam.stopGrab();
    cam.close();
}

TEST_CASE("M9 C5 尺寸超块的帧丢弃并计数，其余照常出") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeDir("big");
    DirGuard guard{strDir};
    const QString strSmall = strDir + QStringLiteral("/small.png");
    const QString strBig = strDir + QStringLiteral("/big.png");
    writeGray(strSmall, "byte", 64, 48, 10.0);
    writeGray(strBig, "byte", 128, 96, 20.0);
    HalconAcqCamera cam(fileSpec(writeSeq(strDir, {strSmall, strBig}), 100.0));   // 池按第一张（小图）定
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    Got got;
    REQUIRE(cam.startGrab(collect(got, cam), &strErr));
    CHECK(waitCount(got, 3, 3000));
    cam.stopGrab();
    REQUIRE(got.count() >= 3);
    for (size_t i = 0; i < got.count(); ++i) {
        CHECK(got.at(i).v0 == 10);
        CHECK(got.at(i).nW == 64);
    }
    CHECK(cam.framesRejected() >= 1u);
    cam.close();
}

TEST_CASE("M9 C5 取流中直接关相机不挂；关后再开照常出帧、池不换") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeDir("reopen");
    DirGuard guard{strDir};
    const QString strFile = strDir + QStringLiteral("/a.png");
    writeGray(strFile, "byte", 32, 24, 70.0);
    HalconAcqCamera cam(fileSpec(strFile, 100.0));
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    Got got;
    REQUIRE(cam.startGrab(collect(got, cam), &strErr));
    CHECK(waitCount(got, 2, 2000));
    QElapsedTimer t; t.start();
    cam.close();                                   // 不先 stopGrab
    CHECK(t.elapsed() < 2000);
    CHECK_FALSE(cam.isConnected());
    const auto pPool = cam.pool();
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    CHECK(cam.pool() == pPool);
    const size_t nBefore = got.count();
    REQUIRE(cam.startGrab(collect(got, cam), &strErr));
    CHECK(waitCount(got, nBefore + 2, 2000));
    cam.stopGrab();
    cam.close();
}

TEST_CASE("M9 C5 参数：文件接口不认识的参数写入失败并说明；型号是接口名；帧率可在线改、记进副本后重开还在；模拟键有参数描述") {
    REQUIRE(HalconEngine::init(nullptr));
    const QString strDir = makeDir("param");
    DirGuard guard{strDir};
    const QString strFile = strDir + QStringLiteral("/a.png");
    writeGray(strFile, "byte", 32, 24, 90.0);
    HalconAcqCamera cam(fileSpec(strFile, 50.0));
    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    CHECK_FALSE(cam.setFeature(QStringLiteral("ExposureTime"), 1000, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    QVariant v;
    REQUIRE(cam.getFeature(QStringLiteral("Model"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("File"));
    REQUIRE(cam.setFeature(QStringLiteral("AcquisitionFrameRate"), 20, &strErr));
    REQUIRE(cam.getFeature(QStringLiteral("AcquisitionFrameRate"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(20.0));
    cam.rememberFeature(QStringLiteral("AcquisitionFrameRate"), QStringLiteral("20"));
    cam.close();
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    REQUIRE(cam.getFeature(QStringLiteral("AcquisitionFrameRate"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(20.0));   // 重开照副本重放，不回到 50
    {
        // 副本里没有的键：在线改了不记，重开要回到「新接上的设备」——方案帧率、连续（副本是唯一来源，同真相机断电重连后靠重放补回）
        HalconAcqCamera cam2(fileSpec(strFile, 50.0));
        REQUIRE_MESSAGE(cam2.open(QString(), &strErr), strErr.toStdString());
        REQUIRE(cam2.setFeature(QStringLiteral("AcquisitionFrameRate"), 33, &strErr));
        REQUIRE(cam2.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
        cam2.close();
        REQUIRE_MESSAGE(cam2.open(QString(), &strErr), strErr.toStdString());
        REQUIRE(cam2.getFeature(QStringLiteral("AcquisitionFrameRate"), &v, &strErr));
        CHECK(v.toDouble() == doctest::Approx(50.0));
        REQUIRE(cam2.getFeature(QStringLiteral("TriggerMode"), &v, &strErr));
        CHECK(v.toString() == QStringLiteral("Off"));
        cam2.close();
    }
    FeatureInfo fi;
    CHECK_FALSE(cam.featureInfo(QStringLiteral("ExposureTime"), &fi, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE(cam.featureInfo(QStringLiteral("TriggerMode"), &fi, &strErr));
    CHECK(fi.strType == QStringLiteral("enum"));
    CHECK(fi.lstEntries.contains(QStringLiteral("On")));
    CHECK(fi.strValue == QStringLiteral("Off"));
    REQUIRE(cam.featureInfo(QStringLiteral("AcquisitionFrameRate"), &fi, &strErr));
    CHECK(fi.strType == QStringLiteral("float"));
    CHECK(fi.bHasRange);
    CHECK(fi.strValue.toDouble() == doctest::Approx(20.0));
    cam.close();
}

// 20260929 ZJH 真机：GenICamTL 接口装好、相机在网段内时单独跑（quartz_tests -ts=genicam_real --no-skip）
TEST_SUITE("genicam_real" * doctest::skip()) {
    TEST_CASE("M9 C5 真机 GenICamTL：枚举到设备、打开、取到帧") {
        REQUIRE(HalconEngine::init(nullptr));
        REQUIRE(HalconAcqCamera::interfaceInstalled(QStringLiteral("GenICamTL")));
        CameraSpec spec;
        spec.strName = QStringLiteral("G1");
        spec.strBrand = QStringLiteral("GenICam");
        spec.nPoolBlocks = 4;
        HalconAcqCamera probe(spec);
        const QVector<CameraInfo> vec = probe.enumerate();
        REQUIRE_FALSE(vec.isEmpty());
        HalconAcqCamera cam(spec);
        QString strErr;
        REQUIRE_MESSAGE(cam.open(vec.front().strSerial, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strErr), strErr.toStdString());
        Got got;
        REQUIRE_MESSAGE(cam.startGrab(collect(got, cam), &strErr), strErr.toStdString());
        CHECK(waitCount(got, 3, 5000));
        cam.stopGrab();
        REQUIRE(got.count() >= 1);
        CHECK(got.at(0).nW > 0);
        cam.close();
    }
}
