// 20260929 ZJH M9 C6c（设计 §1「C6 细化」C6c，先红后绿）：多帧采集——拼帧组（同尺寸单通道拼 N 通道、拷一份不钉池块）；
// 工位线程按步编排（钩子改参设光源 → 软触发 → 收帧，收齐跑一轮；配不上 / 没帧记超时；停机不挂）；装配层整链（曝光阶梯亮度递增、光源按步设、步间改参不记副本）
#include "ByteBlockPool.h"
#include "CameraPluginHost.h"
#include "Clock.h"
#include "FrameBuilder.h"
#include "HalconEngine.h"
#include "IoPluginHost.h"
#include "PluginCamera.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "SolutionAssembler.h"
#include "StationRunner.h"
#include <HalconCpp.h>
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <cstring>
#include <functional>
#include <vector>

using namespace quartz::vision;
using quartz::app::SolutionAssembler;

namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}
CameraPluginHost& camHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}
IoPluginHost& ioHost() {
    static IoPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io")); s_bLoaded = true; }
    return s_host;
}
bool waitUntil(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < nMs) { if (fn()) return true; QThread::msleep(10); }
    return fn();
}
// 20260929 ZJH 常量灰度帧（HALCON 自有内存，不走池）。返回可改的帧（FramePtr 指向 const），用例还要改图 / 改时刻；交给队列、向量时自动转成 FramePtr
std::shared_ptr<quartz::abi::Frame> constFrame(int nW, int nH, double dValue, quint64 nId, const char* szType = "byte") {
    auto p = std::make_shared<quartz::abi::Frame>();
    p->hoImage.GenImageConst(szType, nW, nH);
    p->hoImage = p->hoImage.ScaleImage(0.0, dValue);
    p->nFrameId = nId;
    p->nTsUs = static_cast<qint64>(nId) * 1000;
    p->strCamera = QStringLiteral("Cam1");
    return p;
}
// 20260929 ZJH 收到的记录：有没有帧、帧组有几帧几通道、各通道左上角灰度、组帧身份（取第一帧的帧号）
struct GroupSeen { bool bHasFrame = false; bool bOk = false; int nGroup = 0; int nChannels = 0; quint64 nFrameId = 0; std::vector<int> vecValues; };
struct GroupRecords {
    QMutex                 mutex;
    std::vector<GroupSeen> vec;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            GroupSeen s;
            s.bHasFrame = r.bHasFrame;
            s.bOk = r.bOk;
            if (r.pFrame) {
                s.nGroup = r.pFrame->nGroupFrames;
                s.nFrameId = r.pFrame->nFrameId;
                s.nChannels = static_cast<int>(r.pFrame->hoImage.CountChannels().L());
                for (int c = 1; c <= s.nChannels; ++c) s.vecValues.push_back(static_cast<int>(r.pFrame->hoImage.AccessChannel(c).GetGrayval(0, 0).D()));
            }
            QMutexLocker l(&mutex);
            vec.push_back(s);
        };
    }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    GroupSeen at(size_t i) { QMutexLocker l(&mutex); return i < vec.size() ? vec[i] : GroupSeen{}; }
};
StationDef captureStation(int nSteps, int nTimeoutMs) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({"name": "采集", "cameras": ["Sim1"], "trigger": {"mode": "Software", "timeoutMs": 300},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}})").object(), &strErr));
    def.nTriggerTimeoutMs = nTimeoutMs;
    def.vecCaptureSteps.resize(nSteps);
    return def;
}
}

TEST_CASE("M9 C6c 拼帧组：同尺寸单通道拼成 N 通道、身份取第一帧、拷一份不钉池块；尺寸 / 通道 / 类型不一拒绝并说明") {
    REQUIRE(HalconEngine::init(nullptr));
    std::vector<quartz::abi::FramePtr> vec{constFrame(32, 24, 10, 7), constFrame(32, 24, 20, 8), constFrame(32, 24, 30, 9)};
    QString strErr;
    const quartz::abi::FramePtr pGroup = buildFrameGroup(vec, &strErr);
    REQUIRE_MESSAGE(pGroup != nullptr, strErr.toStdString());
    CHECK(pGroup->nGroupFrames == 3);
    CHECK(pGroup->hoImage.CountChannels().L() == 3);
    CHECK(static_cast<int>(pGroup->hoImage.AccessChannel(2).GetGrayval(0, 0).D()) == 20);
    CHECK(pGroup->nFrameId == 7u);
    CHECK(pGroup->nTsUs == 7000);
    CHECK(pGroup->strCamera == QStringLiteral("Cam1"));
    // 池块帧：拼完放掉原帧，池块立刻全回池（组帧是拷出来的）
    auto pPool = std::make_shared<quartz::foundation::ByteBlockPool>();
    REQUIRE(pPool->init(32 * 24, 3, &strErr));
    BlockPoolRegistry::add(pPool);
    std::vector<quartz::abi::FramePtr> vecPool;
    for (int i = 0; i < 3; ++i) {
        RawFrame raw;
        raw.pBlock = pPool->acquire();
        REQUIRE(raw.pBlock != nullptr);
        std::memset(raw.pBlock->pData, 40 + i, 32 * 24);
        raw.nWidth = 32; raw.nHeight = 24; raw.nChannels = 1; raw.nFrameId = static_cast<quint64>(i + 1);
        quartz::abi::FramePtr p = buildFrame(raw, pPool, QStringLiteral("Cam1"), quartz::abi::TriggerSource::Software, &strErr);
        REQUIRE_MESSAGE(p != nullptr, strErr.toStdString());
        vecPool.push_back(p);
    }
    CHECK(pPool->stats().nFree == 0);
    const quartz::abi::FramePtr pGroup2 = buildFrameGroup(vecPool, &strErr);
    REQUIRE_MESSAGE(pGroup2 != nullptr, strErr.toStdString());
    vecPool.clear();
    CHECK(pPool->stats().nFree == 3);                                                   // 组帧还活着，池块已全回
    CHECK(static_cast<int>(pGroup2->hoImage.AccessChannel(3).GetGrayval(0, 0).D()) == 42);   // 像素确实拷过来了
    std::vector<quartz::abi::FramePtr> vecBad{constFrame(32, 24, 10, 1), constFrame(64, 24, 20, 2)};
    CHECK(buildFrameGroup(vecBad, &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("不一样")));   // 点名哪一帧、差在哪（HALCON 自己也会拒，但报文不说清是多帧采集的哪一步）
    auto pRgb = constFrame(32, 24, 10, 3);
    pRgb->hoImage = pRgb->hoImage.Compose3(pRgb->hoImage, pRgb->hoImage);
    std::vector<quartz::abi::FramePtr> vecRgb{constFrame(32, 24, 10, 1), pRgb};
    CHECK(buildFrameGroup(vecRgb, &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("单通道")));
    std::vector<quartz::abi::FramePtr> vecType{constFrame(32, 24, 10, 1), constFrame(32, 24, 10, 2, "uint2")};
    CHECK(buildFrameGroup(vecType, &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("不一样")));
    CHECK(buildFrameGroup({}, &strErr) == nullptr);
    CHECK(strErr.contains(QStringLiteral("一帧都没有")));
}

TEST_CASE("M9 C6c 工位多帧采集：一次触发按步调钩子、每步软触发收一帧、拼成一组跑一轮；钩子失败 / 某步没帧记超时；停机不挂") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig cfg;
    cfg.strName = QStringLiteral("Sim1");
    cfg.nWidth = 64; cfg.nHeight = 48; cfg.dFps = 100.0; cfg.nPoolBlocks = 8;
    SimCamera cam(cfg);
    QString strErr;
    REQUIRE(cam.open(QStringLiteral("Sim1"), &strErr));
    REQUIRE(cam.setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));
    GroupRecords rec;
    QMutex mtxSteps;
    std::vector<int> vecSteps;
    std::atomic<int> nFailAt{-1};
    std::atomic<int> nTrig{0};   // 回调写入目标声明在工位之前（工位析构时线程可能还在调触发函数）
    StationRunner runner(captureStation(3, 500), registry(), 1);
    runner.setPublisher(rec.publisher());
    runner.setTriggerFn([&cam] { return cam.softTrigger(); });
    runner.setCaptureStepFn([&](int nStep, QString* pErr) {
        { QMutexLocker l(&mtxSteps); vecSteps.push_back(nStep); }
        if (nStep == nFailAt.load()) { if (pErr) *pErr = QStringLiteral("第 %1 步配不上").arg(nStep); return false; }
        return true;
    });
    REQUIRE(cam.startGrab([&cam, &runner](const RawFrame& raw) {
        QString e;
        quartz::abi::FramePtr p = buildFrame(raw, cam.pool(), QStringLiteral("Sim1"), quartz::abi::TriggerSource::Software, &e);
        if (p) runner.queue().push(p); else cam.pool()->release(raw.pBlock);
    }, &strErr));
    // 半路 REQUIRE 失败时也要先停相机的出帧线程：它往 runner 的队列里推，工位先析构就是野指针
    struct GrabStop { SimCamera& cam; ~GrabStop() { cam.stopGrab(); } } grabStop{cam};
    REQUIRE(runner.start(&strErr));
    QThread::msleep(100);
    CHECK(rec.count() == 0);                                   // 没触发不跑
    // 上一组超时后才晚到的一帧还躺在队列里（新鲜、不会按帧龄过期）：这一组开拍前要清掉，不能当成第一帧
    auto pStale = constFrame(64, 48, 99, 999);
    pStale->nTsUs = quartz::foundation::nowUs();
    REQUIRE(runner.queue().push(pStale));
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&] { return rec.count() >= 1; }, 3000));
    const GroupSeen g = rec.at(0);
    CHECK(g.bHasFrame);
    CHECK(g.nGroup == 3);
    CHECK(g.nChannels == 3);
    CHECK(g.nFrameId != 999u);
    { QMutexLocker l(&mtxSteps); CHECK(vecSteps == std::vector<int>{0, 1, 2}); vecSteps.clear(); }
    nFailAt.store(1);                                          // 第 2 步配不上 → 整组记超时
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&] { return rec.count() >= 2; }, 3000));
    CHECK_FALSE(rec.at(1).bHasFrame);
    { QMutexLocker l(&mtxSteps); CHECK(vecSteps == std::vector<int>{0, 1}); vecSteps.clear(); }
    nFailAt.store(-1);
    runner.setTriggerFn([&nTrig] { ++nTrig; return true; });   // 触发「成功」但相机不给帧：第一步就等不到 → 整组记超时，后面的步不再走
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&] { return rec.count() >= 3; }, 3000));
    CHECK_FALSE(rec.at(2).bHasFrame);
    CHECK(nTrig.load() == 1);
    { QMutexLocker l(&mtxSteps); CHECK(vecSteps == std::vector<int>{0}); vecSteps.clear(); }
    nTrig.store(0);
    // 触发发不出去（相机拒了 / 正被停下或重连）：照「这一步没等到帧」处理——等满这一步的超时才记整组超时，后面的步不再走
    runner.setTriggerFn([&nTrig] { ++nTrig; return false; });
    QElapsedTimer tFail; tFail.start();
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&] { return rec.count() >= 4; }, 3000));
    CHECK(tFail.elapsed() >= 400);                             // 每步超时是 500 ms：等满了才记
    CHECK_FALSE(rec.at(3).bHasFrame);
    CHECK(nTrig.load() == 1);
    { QMutexLocker l(&mtxSteps); vecSteps.clear(); }
    CHECK(runner.stats().nTimeouts == 3);
    // 停机途中：装配层先停相机、后停工位——这中间某一步的触发被已停的相机拒掉。不能当场记超时（会平白给 PLC 打一个 NG 脉冲），
    // 停机信号一到这一组就作废：不挂、不发记录
    nTrig.store(0);
    const size_t nBeforeStop = rec.count();
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&] { return nTrig.load() >= 1; }, 1000));
    QThread::msleep(20);
    QElapsedTimer t; t.start();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    CHECK(t.elapsed() < 1500);
    CHECK(rec.count() == nBeforeStop);                         // 作废的这一组不发记录
    cam.stopGrab();
    cam.close();
}

TEST_CASE("M9 C6c 装配层多帧采集整链：曝光阶梯三帧亮度递增、光源按步设、步间改参不记副本（重启回到方案值）；配错的采集装配期拒") {
    REQUIRE(HalconEngine::init(nullptr));
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "采集整链",
        "cameras": {"Cam1": {"brand": "Fake", "features": {"ExposureBrightness": "1", "ExposureTime": 3000}}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}},
        "stations": [{"name": "工位1", "cameras": ["Cam1"], "trigger": {"mode": "Software", "timeoutMs": 1000},
                      "capture": {"steps": [{"features": {"ExposureTime": 2000}, "lights": {"IO1:0": 100}},
                                            {"features": {"ExposureTime": 5000}, "lights": {"IO1:0": 500}},
                                            {"features": {"ExposureTime": 10000}, "lights": {"IO1:0": 1000}}]},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr),
        strErr.toStdString());
    REQUIRE(sol.stations.size() == 1);
    REQUIRE(sol.stations[0].vecCaptureSteps.size() == 3);   // 先判长度：后面的配错用例按下标改步骤（Debug 版 Qt 越界弹框挂住）
    GroupRecords rec;   // 回调写入目标声明在装配器之前
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    SimCameraConfig camTemplate;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pRunner = assembler.runner(QStringLiteral("工位1"));
    REQUIRE(pRunner != nullptr);
    REQUIRE(pRunner->softTrigger());
    REQUIRE(waitUntil([&] { return rec.count() >= 1; }, 5000));
    const GroupSeen g = rec.at(0);
    REQUIRE(g.bHasFrame);
    REQUIRE(g.nGroup == 3);
    REQUIRE(g.vecValues.size() == 3u);
    CHECK(g.vecValues[0] == 20);   // 50 × 2000 / 5000
    CHECK(g.vecValues[1] == 50);
    CHECK(g.vecValues[2] == 100);
    int nLevel = -1;
    REQUIRE(assembler.ioDevice(QStringLiteral("IO1"))->getLight(0, &nLevel, &strErr));
    CHECK(nLevel == 1000);         // 最后一步的光源
    QVariant v;
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(10000.0));   // 相机现在停在最后一步
    REQUIRE_MESSAGE(assembler.restartCamera(QStringLiteral("Cam1"), &strErr), strErr.toStdString());
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), &v, &strErr));
    CHECK(v.toDouble() == doctest::Approx(3000.0));    // 重连照方案值重放：步间改参没记进副本
    assembler.stopAll();
    auto expectFail = [&](const std::function<void(Solution&)>& fnEdit, const char* szNeedle) {
        SolutionAssembler a2(registry(), &camHost());
        a2.setIoHost(&ioHost());
        Solution s2 = sol;
        fnEdit(s2);
        strErr.clear();
        CHECK_FALSE(a2.build(s2, camTemplate, &strErr));
        INFO(strErr.toStdString());
        CHECK(strErr.contains(QString::fromUtf8(szNeedle)));
    };
    expectFail([](Solution& s) { s.stations[0].trigger = TriggerMode::Continuous; }, "多帧采集");
    expectFail([](Solution& s) { s.stations[0].vecCaptureSteps[0].mapLights.insert(QStringLiteral("IO1:9"), 5); }, "9");     // 假 IO 只有 4 路光源
    expectFail([](Solution& s) { s.stations[0].vecCaptureSteps[0].mapLights.insert(QStringLiteral("L9:0"), 5); }, "L9");     // 光源设备没装配
    expectFail([](Solution& s) {
        StationDef other = s.stations[0];
        other.strName = QStringLiteral("工位2");
        other.vecCaptureSteps.clear();
        s.stations.push_back(other);                   // 工位2 也用 Cam1（同是软触发）
    }, "工位");
}

TEST_CASE("M9 C6c 装配层多帧采集的池块：收齐前在手的帧同时加进池块与帧账——显式 poolBlocks 的边界上一块不差；仿真相机同一条路") {
    REQUIRE(HalconEngine::init(nullptr));
    auto makeSol = [](const char* szCamJson) {
        Solution sol;
        QString strErr;
        const QByteArray json = QByteArray(R"({"name": "池块", "cameras": {"Cam1": )") + szCamJson + R"(},
            "stations": [{"name": "工位1", "cameras": ["Cam1"], "trigger": {"mode": "Software", "timeoutMs": 1000},
                          "capture": {"steps": [{}, {}, {}]},
                          "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})";
        REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(json).object(), &strErr), strErr.toStdString());
        return sol;
    };
    SimCameraConfig camTemplate;
    QString strErr;
    // 显示出口开着时：硬需求 = 队列 4 + 正在跑 1 + 出口 2 + 采集收齐前在手 2 = 9；池块 = 显式 + 3 + 采集 2
    // （20261111 ZJH S5 撤窗：池块公式常数项 4 → 3，节点设置窗口那一块没了，边界随之从 poolBlocks 3 挪到 4）
    {
        SolutionAssembler a(registry(), &camHost());
        a.setDisplayOutlet(true);
        CHECK_MESSAGE(a.build(makeSol(R"({"brand": "Fake", "poolBlocks": 4})"), camTemplate, &strErr), strErr.toStdString());   // 4 + 3 + 2 = 9：刚好够
    }
    {
        SolutionAssembler a(registry(), &camHost());
        a.setDisplayOutlet(true);
        CHECK_FALSE(a.build(makeSol(R"({"brand": "Fake", "poolBlocks": 3})"), camTemplate, &strErr));   // 3 + 3 + 2 = 8 < 9：差一块
        CHECK(strErr.contains(QStringLiteral("多帧采集")));                                             // 帧账报告点名是谁占的
    }
    {
        SolutionAssembler a(registry(), &camHost());
        a.setDisplayOutlet(true);
        CHECK_MESSAGE(a.build(makeSol(R"({"brand": "Sim", "poolBlocks": 4, "width": 64, "height": 48})"), camTemplate, &strErr), strErr.toStdString());
    }
    // 仿真相机整链：一次触发拍一组三帧
    GroupRecords rec;   // 回调写入目标声明在装配器之前
    SolutionAssembler assembler(registry(), &camHost());
    REQUIRE_MESSAGE(assembler.build(makeSol(R"({"brand": "Sim", "width": 64, "height": 48})"), camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pRunner = assembler.runner(QStringLiteral("工位1"));
    REQUIRE(pRunner != nullptr);
    REQUIRE(pRunner->softTrigger());
    REQUIRE(waitUntil([&] { return rec.count() >= 1; }, 5000));
    CHECK(rec.at(0).bHasFrame);
    CHECK(rec.at(0).nGroup == 3);
    assembler.stopAll();
}
