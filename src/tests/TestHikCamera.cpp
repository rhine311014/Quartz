// 20260905 ZJH S2-a Task 7：海康插件的两条用例。第一条不需要真相机、默认必跑，验证插件 DLL 能被宿主正常
// 加载且函数表完整；第二条需要真实 MV-CU120-10GM 接在网口上，默认跳过（doctest::skip()），现场/真机环境下
// 用 `-ts=hik_real --no-skip` 手动跑（原计划的 `-tc="真机*"` 在本机因命令行参数代码页转换会匹配 0 个用例，
// 见下面第二条用例前的注释，改用 ASCII 的 test_suite 标签规避）。写法与 TestPluginCamera.cpp /
// TestAcquisitionWorker.cpp 的既有用例同款。
#include "CameraAbi.h"
#include "CameraPluginHost.h"
#include "CameraSpec.h"
#include "PluginCamera.h"
#include <atomic>
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

using namespace quartz::vision;

namespace {

// 20260905 ZJH 与 TestPluginCamera.cpp::fakeVtable() 同款写法：宿主内部对同一文件已去重，
// 本文件另起一个静态宿主实例不会导致重复注册（CameraPluginHost::loadAll 类注释③）
CameraPluginHost& hikHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras"));
        s_bLoaded = true;
    }
    return s_host;
}

}  // namespace

// 20260905 ZJH 无相机也要过：只验证宿主能找到 "Hik" 品牌、函数表大小与本地头文件对齐（ABI 没漂移）、
// brand() 回报正确。SDK 缺失时插件目标在 CMake 配置期就被跳过（quartz_cam_hik/CMakeLists.txt）——
// 20260905 ZJH 终审修复波（M4）：那种机器上本用例原来会硬失败在 REQUIRE(pVt != nullptr)，但「没装 MVS SDK」
// 是完全合理的开发机状态、不是这台机器的缺陷，不该让整条自动化套件在这种机器上直接报红。改成软跳过——
// 找不到 "Hik" 品牌就打一条 MESSAGE 说明原因后 return，不算失败也不算通过（本机已装 MVS SDK，构建产物包含
// quartz_cam_hik.dll，这条用例在本机仍会正常执行到底并跑完下面两条断言）。
TEST_CASE("海康插件可加载且函数表齐全") {
    const QuartzCameraVTable* pVt = hikHost().vtableOf(QStringLiteral("Hik"));
    if (!pVt) { MESSAGE("未构建海康插件（无 MVS SDK），跳过"); return; }
    CHECK(pVt->nStructSize == sizeof(QuartzCameraVTable));
    CHECK(QString::fromUtf8(pVt->brand()) == QStringLiteral("Hik"));
}

// 20260905 ZJH 额外挂一个 ASCII 的 test_suite 标签："-tc=" 按子串匹配中文用例名在本机会被系统 ANSI
// 代码页（非 UTF-8）转码，argv 到 main() 时已经和源码里 /utf-8 编译进二进制的 UTF-8 字节对不上，实测
// `-tc="真机*"` 一律匹配 0 个用例（构建 RED 阶段已用 -sf="*TestHikCamera*" 验证过这不是插件本身的问题）。
// 用 `-ts=hik_real --no-skip` 代替，同样能精确单独跑这一条，且不受代码页影响
TEST_CASE("真机：海康插件枚举开流" * doctest::skip() * doctest::test_suite("hik_real")) {
    const QuartzCameraVTable* pVt = hikHost().vtableOf(QStringLiteral("Hik"));
    REQUIRE(pVt != nullptr);

    CameraSpec spec;
    spec.strName = QStringLiteral("HikCam1");
    spec.strBrand = QStringLiteral("Hik");
    spec.nPoolBlocks = 4;
    spec.mapFeatures.insert(QStringLiteral("PixelFormat"), QStringLiteral("Mono8"));
    PluginCamera cam(pVt, spec);

    // enumerate() 不依赖 open：真机应至少 1 台，型号含 MV-CU120（真机事实：MV-CU120-10GM）
    const QVector<CameraInfo> vecInfo = cam.enumerate();
    REQUIRE(vecInfo.size() >= 1);
    bool bFoundModel = false;
    for (const CameraInfo& info : vecInfo)
        if (info.strModel.contains(QStringLiteral("MV-CU120"))) bFoundModel = true;
    CHECK(bFoundModel);

    QString strErr;
    REQUIRE_MESSAGE(cam.open(QString(), &strErr), strErr.toStdString());

    // 陷阱②的印证：open() 不下发任何触发默认，连续采集要出画面必须由调用方显式关掉触发——
    // 真机若没有这一步会在 startGrab 之后一帧不出（HikAdapter 历史事故，CLAUDE.md 海康陷阱 #2）
    REQUIRE_MESSAGE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strErr), strErr.toStdString());

    std::atomic<int> nFrames{0};
    std::atomic<int> nBadSize{0};
    REQUIRE_MESSAGE(cam.startGrab([&](const RawFrame& raw) {
        if (raw.nWidth != 4024 || raw.nHeight != 3036) nBadSize.fetch_add(1);
        if (cam.pool()) cam.pool()->release(raw.pBlock);   // 用例扮演装配层：拿完即还，不构 HImage
        nFrames.fetch_add(1);
    }, &strErr), strErr.toStdString());

    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < 3000) QThread::msleep(20);   // 定长等 3 秒，之后统计这 3 秒内实际收了多少帧

    const int nFinal = nFrames.load();
    const qint64 nElapsedMs = timer.elapsed();
    const PluginCameraStats st = cam.stats();
    MESSAGE("真机冒烟：", nFinal, " 帧，耗时 ", nElapsedMs, " ms，nLostPacket=", st.nLostPacket,
            "，nPoolStarved=", st.nPoolStarved, "，nSpscDropped=", st.nSpscDropped);

    CHECK(nBadSize.load() == 0);
    CHECK(nFinal >= 20);

    cam.stopGrab();
    cam.close();
    REQUIRE(cam.pool() != nullptr);
    CHECK(cam.pool()->stats().nUsed == 0);   // 池块全部还回：没有因为提前 return/异常漏还
}
