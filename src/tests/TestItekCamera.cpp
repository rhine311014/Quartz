// 20261110 ZJH 埃科（I-TEK）相机插件的用例，写法同 TestHikCamera.cpp / TestOptCamera.cpp。
// 第一条不需要真相机、默认必跑：插件 DLL 能被宿主加载、函数表完整、没有相机时枚举不崩。
// 第二条需要真相机，缺省跳过，到接了埃科相机的机器上手动跑：quartz_tests -ts=itek_real --no-skip
#include "CameraAbi.h"
#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "PluginCamera.h"
#include <atomic>
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>

using namespace quartz::vision;

namespace {

// 20261110 ZJH 宿主对同一文件去重：本文件另起一个静态宿主实例不会重复登记
CameraPluginHost& itekHost() {
    static CameraPluginHost s_host;   // 20261110 ZJH 本文件自己的插件宿主
    static bool s_bLoaded = false;    // 20261110 ZJH 只装一次
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras"));   // 20261110 ZJH 从 exe 旁的插件目录装
        s_bLoaded = true;
    }
    return s_host;
}

}  // namespace

// 20261110 ZJH 没有埃科 IKapLibrary 头与库的机器上插件目标在配置期就被跳过；只有头与库、没装运行时（IKapC.dll）的开发机上插件 DLL 装不上：软跳过，不算失败
TEST_CASE("埃科插件可加载且函数表齐全，没有相机时枚举不崩") {
    const QuartzCameraVTable* pVt = itekHost().vtableOf(QStringLiteral("Itek"));
    if (!pVt) {
        // 20261110 ZJH 分清两种情况：插件根本没构建（没有 SDK 头与库），还是构建了却装不上（缺厂商运行时 DLL）。都软跳过，但把原因说清
        const bool bBuilt = QFileInfo::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras/quartz_cam_itek.dll"));
        if (bBuilt) MESSAGE("埃科 插件已构建但装不上：这台机器缺厂商运行时 DLL（见同名 .json 的 runtimeDirs），跳过");
        else        MESSAGE("未构建 埃科 插件（没有 SDK 头与库），跳过");
        return;
    }
    CHECK(pVt->nStructSize == sizeof(QuartzCameraVTable));
    CHECK(QString::fromUtf8(pVt->brand()) == QStringLiteral("Itek"));
    // 20261110 ZJH 枚举：有几台算几台，要紧的是不崩、返回值合乎约定（≥ 0 = 台数；< 0 = 缓冲不够）
    char szBuf[4096] = {};
    const int nCount = pVt->enumerate(szBuf, static_cast<int>(sizeof(szBuf)));
    CHECK(nCount >= 0);
    // 20261110 ZJH 没打开的实例：各函数按约定报失败，不崩
    void* h = pVt->create();
    REQUIRE(h != nullptr);
    CHECK(pVt->payloadSize(h) == -1);
    CHECK(pVt->isConnected(h) == 0);
    CHECK(pVt->softTrigger(h) == 0);
    char szErr[128] = {};
    CHECK(pVt->startGrab(h, szErr, static_cast<int>(sizeof(szErr))) != 0);
    CHECK(pVt->setFeature(h, "ExposureTime", "1000", szErr, static_cast<int>(sizeof(szErr))) != 0);
    char szOut[64] = {};
    CHECK(pVt->getFeature(h, "Width", szOut, static_cast<int>(sizeof(szOut))) != 0);
    pVt->stopGrab(h);   // 20261110 ZJH 没开流就停：不崩
    pVt->close(h);      // 20261110 ZJH 没打开就关：不崩
    pVt->destroy(h);
}

// 20261110 ZJH 真机（11-10 工控机：UA20MARGV-9M，序列号 740FN010）。挂 ASCII 的 test_suite 标签，用 -ts=itek_real --no-skip 跑
TEST_CASE("真机：埃科插件枚举开流" * doctest::skip() * doctest::test_suite("itek_real")) {
    const QuartzCameraVTable* pVt = itekHost().vtableOf(QStringLiteral("Itek"));
    REQUIRE(pVt != nullptr);

    CameraSpec spec;
    spec.strName = QStringLiteral("ItekCam1");
    spec.strBrand = QStringLiteral("Itek");
    spec.nPoolBlocks = 4;
    spec.mapFeatures.insert(QStringLiteral("PixelFormat"), QStringLiteral("Mono8"));
    PluginCamera cam(pVt, spec);

    const QVector<CameraInfo> vecInfo = cam.enumerate();
    REQUIRE(vecInfo.size() >= 1);
    bool bFoundModel = false;
    for (const CameraInfo& info : vecInfo)
        if (info.strModel.contains(QStringLiteral("UA"))) bFoundModel = true;
    CHECK(bFoundModel);

    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());
    // 20261110 ZJH open 不下发任何触发默认：连续取流要出画面必须显式关掉触发
    REQUIRE_MESSAGE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strErr), strErr.toStdString());
    QVariant varWidth, varHeight;   // 20261110 ZJH 相机此刻的图宽、图高
    REQUIRE_MESSAGE(cam.getFeature(QStringLiteral("Width"), &varWidth, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(cam.getFeature(QStringLiteral("Height"), &varHeight, &strErr), strErr.toStdString());
    const int nWidth = varWidth.toInt();
    const int nHeight = varHeight.toInt();
    REQUIRE(nWidth > 0);
    REQUIRE(nHeight > 0);

    std::atomic<int> nFrames{0};
    std::atomic<int> nBadSize{0};
    REQUIRE_MESSAGE(cam.startGrab([&](const RawFrame& raw) {
        if (raw.nWidth != nWidth || raw.nHeight != nHeight) nBadSize.fetch_add(1);
        if (cam.pool()) cam.pool()->release(raw.pBlock);   // 20261110 ZJH 用例扮演装配层：拿完即还
        nFrames.fetch_add(1);
    }, &strErr), strErr.toStdString());

    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 3000) QThread::msleep(20);   // 20261110 ZJH 定长等 3 秒

    const int nFinal = nFrames.load();
    const PluginCameraStats st = cam.stats();
    MESSAGE("真机冒烟：", nFinal, " 帧 / 3 s，", nWidth, "x", nHeight, "，nLostPacket=", st.nLostPacket,
            "，nPoolStarved=", st.nPoolStarved, "，nSpscDropped=", st.nSpscDropped);
    CHECK(nBadSize.load() == 0);
    CHECK(nFinal >= 5);   // 20261110 ZJH 2000 万像素走千兆网，帧率个位数

    cam.stopGrab();
    cam.close();
    REQUIRE(cam.pool() != nullptr);
    CHECK(cam.pool()->stats().nUsed == 0);   // 20261110 ZJH 池块全部还回
}
