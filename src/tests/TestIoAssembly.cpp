// 20260929 ZJH M9 C6b（设计 §1「C6 细化」，先红后绿）：塔灯（三色 + 蜂鸣，报警压过运行 / 停机）；装配层接 IO——
// IO 输入沿触发工位、每条记录按 OK / NG 打结果脉冲、塔灯跟着运行 / 停机 / 报警走、配错的 IO 在装配期就拒
#include "AssemblyDef.h"     // 20261029 ZJH 审核 A6-6：方案里挂一个带数字 I/O 的装配工位（占用口径）
#include "CameraPluginHost.h"
#include "DeviceIoHooks.h"   // 20260929 ZJH M9 C6d：设备窗口 IO 页的钩子
#include "HalconEngine.h"
#include "IoDevice.h"
#include "IoPluginHost.h"
#include "PluginCamera.h"
#include "PluginHost.h"
#include "SolutionAssembler.h"
#include "AssemblerPositionPort.h"   // 20261013 ZJH Q10a-T4 位置端口按同步线打脉冲
#include "CaptureBenchRig.h"         // 20261014 ZJH Q12a-T1 基准方案构造与统计（共用头）
#include <atomic>                    // 20261013 ZJH Q10a-T4 假线计数
#include "TowerLight.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <algorithm>   // 20261013 ZJH Q10a-T5 std::sort / std::min / std::max
#include <cmath>       // 20261013 ZJH Q10a-T5 std::ceil（P99 下标）
#include <cstdio>      // 20261013 ZJH Q10a-T5 std::printf（基准表）
#include <limits>      // 20261013 ZJH Q10a-T5 std::numeric_limits
#include "Clock.h"     // 20261013 ZJH Q10a-T5 foundation::nowUs
#include <functional>
#include <vector>

using namespace quartz::vision;
using quartz::app::SolutionAssembler;

namespace {
IoPluginHost& ioHost() {
    static IoPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io")); s_bLoaded = true; }
    return s_host;
}
CameraPluginHost& camHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}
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
bool waitUntil(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < nMs) { if (fn()) return true; QThread::msleep(10); }
    return fn();
}
bool outOn(IoDevice* pDev, int nLine) {
    bool bOn = false;
    QString strErr;
    return pDev && pDev->readOutput(nLine, &bOn, &strErr) && bOn;
}
struct Records {
    QMutex            mutex;
    std::vector<bool> vecOk;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) { QMutexLocker l(&mutex); vecOk.push_back(r.bOk); };
    }
    size_t count() { QMutexLocker l(&mutex); return vecOk.size(); }
    bool okAt(size_t i) { QMutexLocker l(&mutex); return i < vecOk.size() && vecOk[i]; }
};
// 20260929 ZJH 方案：一台假相机 Cam1、一台假 IO「IO1」；工位1 由 IO1 输入 0 的上升沿触发，结果打 IO1 输出 3（OK）/ 4（NG）；
// 塔灯接 IO1 输出 5 绿 / 6 黄 / 7 红。改动某一项的用例在拿到之后再改
Solution ioSolution() {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "IO 整链",
        "cameras": {"Cam1": {"brand": "Fake", "poolBlocks": 6}},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}},
               "tower": {"device": "IO1", "green": 5, "yellow": 6, "red": 7}},
        "stations": [{"name": "工位1", "cameras": ["Cam1"],
                      "trigger": {"mode": "Io", "timeoutMs": 1000, "ioDevice": "IO1", "ioLine": 0, "ioEdge": "RisingEdge"},
                      "outputs": {"device": "IO1", "okLine": 3, "ngLine": 4, "pulseMs": 400},
                      "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})").object(), &strErr),
        strErr.toStdString());
    return sol;
}
}

TEST_CASE("M9 C6b 塔灯配置：空段 = 没配；配了设备一路都没接、线号小于 -1、没写设备都拒绝并说明") {
    TowerLightConfig cfg;
    QString strErr;
    REQUIRE(TowerLightConfig::fromJson(QJsonObject(), &cfg, &strErr));
    CHECK(cfg.strDevice.isEmpty());
    QJsonObject o;
    o.insert(QStringLiteral("device"), QStringLiteral("IO1"));
    CHECK_FALSE(TowerLightConfig::fromJson(o, &cfg, &strErr));   // 一路都没接
    o.insert(QStringLiteral("green"), -2);
    CHECK_FALSE(TowerLightConfig::fromJson(o, &cfg, &strErr));
    o.insert(QStringLiteral("green"), 5);
    REQUIRE_MESSAGE(TowerLightConfig::fromJson(o, &cfg, &strErr), strErr.toStdString());
    CHECK(cfg.nGreen == 5);
    CHECK(cfg.nRed == -1);
    QJsonObject noDev;
    noDev.insert(QStringLiteral("green"), 5);
    CHECK_FALSE(TowerLightConfig::fromJson(noDev, &cfg, &strErr));
}

TEST_CASE("M9 C6b 塔灯：停机黄、运行绿、报警红加蜂鸣且压过运行；多个报警来源全撤才回去；写不进只记下不崩") {
    IoDevice dev(ioHost().vtableOf(QStringLiteral("Fake")), QStringLiteral("IO1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    TowerLightConfig cfg;
    cfg.strDevice = QStringLiteral("IO1");
    cfg.nGreen = 5; cfg.nYellow = 6; cfg.nRed = 7; cfg.nBuzzer = 2;
    TowerLight tower(&dev, cfg);
    CHECK(tower.state() == TowerLight::State::Idle);
    CHECK(outOn(&dev, 6));
    CHECK_FALSE(outOn(&dev, 5));
    tower.setRunning(true);
    CHECK(tower.state() == TowerLight::State::Running);
    CHECK(outOn(&dev, 5));
    CHECK_FALSE(outOn(&dev, 6));
    CHECK_FALSE(outOn(&dev, 7));
    tower.setAlarm(QStringLiteral("camera:Cam1"), true);
    tower.setAlarm(QStringLiteral("alarm"), true);
    CHECK(tower.state() == TowerLight::State::Alarm);
    CHECK(outOn(&dev, 7));
    CHECK(outOn(&dev, 2));
    CHECK_FALSE(outOn(&dev, 5));
    tower.setAlarm(QStringLiteral("camera:Cam1"), false);
    CHECK(tower.state() == TowerLight::State::Alarm);   // 还有一个来源在
    tower.setAlarm(QStringLiteral("alarm"), false);
    CHECK(tower.state() == TowerLight::State::Running);
    CHECK(outOn(&dev, 5));
    CHECK_FALSE(outOn(&dev, 7));
    CHECK_FALSE(outOn(&dev, 2));
    CHECK(tower.lastError().isEmpty());
    TowerLightConfig bad = cfg;
    bad.nGreen = 20;   // 假设备只有 8 路输出
    TowerLight towerBad(&dev, bad);
    towerBad.setRunning(true);
    CHECK_FALSE(towerBad.lastError().isEmpty());
    dev.close();
}

TEST_CASE("M9 C6b 装配层接 IO：输入沿触发工位（沿不对不触发）、OK / NG 各打各的结果脉冲、塔灯随起停变") {
    REQUIRE(HalconEngine::init(nullptr));
    Records rec;   // 回调写入目标声明在装配器之前
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    Solution sol = ioSolution();
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    IoDevice* pIo = assembler.ioDevice(QStringLiteral("IO1"));
    REQUIRE(pIo != nullptr);
    CHECK(outOn(pIo, 6));                  // 装配好、没起：停机黄
    CHECK_FALSE(outOn(pIo, 5));
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK(outOn(pIo, 5));                  // 运行绿
    CHECK_FALSE(outOn(pIo, 6));
    REQUIRE(pIo->writeOutput(0, true, &strErr));    // 回环：输入 0 上升沿 → 工位1 触发一次
    REQUIRE(waitUntil([&] { return rec.count() >= 1; }, 3000));
    CHECK(rec.okAt(0));
    CHECK(waitUntil([&] { return outOn(pIo, 3); }, 300));   // OK 脉冲（400 ms 宽）
    CHECK_FALSE(outOn(pIo, 4));
    REQUIRE(pIo->writeOutput(0, false, &strErr));   // 下降沿：这个工位只认上升沿
    QThread::msleep(400);
    CHECK(rec.count() == 1);
    QThread::msleep(300);                           // 等 OK 脉冲落下
    CHECK_FALSE(outOn(pIo, 3));
    StationRunner* pRunner = assembler.runner(QStringLiteral("工位1"));
    REQUIRE(pRunner != nullptr);
    REQUIRE(pRunner->setParam(QStringLiteral("模板"), QStringLiteral("simulateFail"), true, &strErr));
    REQUIRE(pIo->writeOutput(0, true, &strErr));
    REQUIRE(waitUntil([&] { return rec.count() >= 2; }, 3000));
    CHECK_FALSE(rec.okAt(1));
    CHECK(waitUntil([&] { return outOn(pIo, 4); }, 300));   // NG 脉冲
    CHECK_FALSE(outOn(pIo, 3));
    assembler.stopAll();
    CHECK(outOn(pIo, 6));                  // 停机黄
    CHECK_FALSE(outOn(pIo, 5));
}

TEST_CASE("M9 C6b 塔灯报警：相机掉线变红、重连回绿；组合根转来的报警同样压过运行") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    Solution sol = ioSolution();
    sol.stations[0].trigger = TriggerMode::Continuous;   // 连续工位：掉线判据走得最快（isConnected 转假就判）
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    IoDevice* pIo = assembler.ioDevice(QStringLiteral("IO1"));
    REQUIRE(pIo != nullptr);
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK(outOn(pIo, 5));
    assembler.setTowerAlarm(QStringLiteral("alarm"), true);
    CHECK(outOn(pIo, 7));
    CHECK_FALSE(outOn(pIo, 5));
    assembler.setTowerAlarm(QStringLiteral("alarm"), false);
    CHECK(outOn(pIo, 5));
    auto* pCam = dynamic_cast<PluginCamera*>(assembler.camera(QStringLiteral("Cam1")));
    REQUIRE(pCam != nullptr);
    REQUIRE(pCam->setFeature(QStringLiteral("Disconnect"), QStringLiteral("1"), &strErr));
    CHECK(waitUntil([&] { return outOn(pIo, 7); }, 4000));     // 监视器判掉线 → 红
    REQUIRE(pCam->setFeature(QStringLiteral("Reconnect"), QStringLiteral("1"), &strErr));
    CHECK(waitUntil([&] { return outOn(pIo, 5) && !outOn(pIo, 7); }, 12000));   // 重连成功 → 回绿
    assembler.stopAll();
    // 外部报警还在的时候重装配（换型、设备窗口重建）：新建的塔灯一上来就要是红的，不能等下一次报警变化
    assembler.setTowerAlarm(QStringLiteral("alarm"), true);
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    IoDevice* pIo2 = assembler.ioDevice(QStringLiteral("IO1"));
    REQUIRE(pIo2 != nullptr);
    CHECK(outOn(pIo2, 7));
    CHECK_FALSE(outOn(pIo2, 6));
    assembler.setTowerAlarm(QStringLiteral("alarm"), false);
    CHECK(outOn(pIo2, 6));   // 撤了：停机黄
}

TEST_CASE("M9 C6b 装配期拒绝配错的 IO：没 IO 插件宿主、设备不在方案里、输入 / 输出线号超出路数、塔灯线号超出，都点名") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    QString strErr;
    {
        SolutionAssembler assembler(registry(), &camHost());   // 没给 IO 宿主
        Solution sol = ioSolution();
        CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
        CHECK(strErr.contains(QStringLiteral("IO 插件")));
    }
    auto expectFail = [&](const std::function<void(Solution&)>& fnEdit, const char* szNeedle) {
        SolutionAssembler assembler(registry(), &camHost());
        assembler.setIoHost(&ioHost());
        Solution sol = ioSolution();
        fnEdit(sol);
        strErr.clear();
        CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
        INFO(strErr.toStdString());
        CHECK(strErr.contains(QString::fromUtf8(szNeedle)));
    };
    expectFail([](Solution& s) { s.stations[0].strIoDevice = QStringLiteral("IO9"); }, "IO9");
    expectFail([](Solution& s) { s.stations[0].nIoLine = 99; }, "99");
    expectFail([](Solution& s) { s.stations[0].nOkLine = 88; }, "88");
    expectFail([](Solution& s) { s.stations[0].strOutputDevice = QStringLiteral("IO8"); }, "IO8");
    expectFail([](Solution& s) {
        QJsonObject tower = s.io.value(QStringLiteral("tower")).toObject();
        tower.insert(QStringLiteral("red"), 77);
        s.io.insert(QStringLiteral("tower"), tower);
    }, "77");
}

TEST_CASE("M9 C6d 设备窗口 IO 钩子：读设备此刻的样子（路数、输入、输出、光源、连接）、手动写输出与设光源落到真设备；没装配的设备说清") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(ioSolution(), camTemplate, &strErr), strErr.toStdString());
    quartz::ui::DeviceHooks hooks;
    quartz::app::installIoHooks(&hooks, &assembler);
    REQUIRE(hooks.fnIoSnapshot);
    REQUIRE(hooks.fnIoWrite);
    REQUIRE(hooks.fnIoLight);
    quartz::ui::IoSnapshot snap;
    REQUIRE_MESSAGE(hooks.fnIoSnapshot(QStringLiteral("IO1"), &snap, &strErr), strErr.toStdString());
    CHECK(snap.strBrand == QStringLiteral("Fake"));
    CHECK(snap.bConnected);
    REQUIRE(snap.vecInputs.size() == 8);
    REQUIRE(snap.vecOutputs.size() == 8);
    REQUIRE(snap.vecLights.size() == 4);
    CHECK(snap.vecOutputs[6]);                                              // 塔灯：装配完停机亮黄（输出 6）
    CHECK_FALSE(snap.vecOutputs[2]);
    REQUIRE_MESSAGE(hooks.fnIoWrite(QStringLiteral("IO1"), 2, true, &strErr), strErr.toStdString());
    CHECK(outOn(assembler.ioDevice(QStringLiteral("IO1")), 2));            // 落到真设备
    CHECK(waitUntil([&] {                                                    // 假设备把输出回环到同号输入：快照里输入 2 也亮
        quartz::ui::IoSnapshot s;
        return hooks.fnIoSnapshot(QStringLiteral("IO1"), &s, nullptr) && s.vecOutputs.value(2) && s.vecInputs.value(2);
    }, 2000));
    REQUIRE_MESSAGE(hooks.fnIoLight(QStringLiteral("IO1"), 1, 640, &strErr), strErr.toStdString());
    REQUIRE(hooks.fnIoSnapshot(QStringLiteral("IO1"), &snap, &strErr));
    REQUIRE(snap.vecLights.size() == 4);
    CHECK(snap.vecLights[1] == 640);
    strErr.clear();
    CHECK_FALSE(hooks.fnIoWrite(QStringLiteral("IO1"), 99, true, &strErr));   // 线号越界：设备拒、说清
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(hooks.fnIoSnapshot(QStringLiteral("IO9"), &snap, &strErr));   // 装配层里没有这台
    CHECK(strErr.contains(QStringLiteral("没有")));
    strErr.clear();
    CHECK_FALSE(hooks.fnIoWrite(QStringLiteral("IO9"), 0, true, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(hooks.fnIoLight(QStringLiteral("IO9"), 0, 1, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    assembler.stopAll();
}

// 20261029 ZJH 审核 A6-6：设备窗口 IO 页手动写输出原来只核设备在不在——调机态不停线，工程师点到某个工位的 OK / NG 线、塔灯线、装配数字 I/O 的握手线，
// 20261029 ZJH PLC 就收到一个假结果 / 假应答。现在产线在跑（装配器起着）时，被占用的线（口径同装配期 asmCheckIoLineClaims）拒并点名；没占用的照写；停线后照常写
TEST_CASE("Audit A6-6 设备窗口 IO 钩子：产线在跑时手动写被占用的输出线（工位 OK / NG、塔灯、装配握手线）拒并点名、线不动；没占用的线照写；停线后照常写") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    SimCameraConfig camTemplate;   // 20261029 ZJH 模拟相机模板
    QString strErr;                // 20261029 ZJH 失败原因
    Solution sol = ioSolution();   // 20261029 ZJH 工位1：OK 线 3、NG 线 4；塔灯 绿 5 / 黄 6 / 红 7
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    // 20261029 ZJH 方案里再挂一个装配工位的数字 I/O：「忙」握手线 = IO1 输出 1（钩子按方案查占用，这个工位不进装配器也照样算）
    StationDef stAsm;              // 20261029 ZJH 只为占用口径存在的装配工位
    stAsm.strName = QStringLiteral("装配1");
    quartz::assembly::AssemblyDef asmDef;   // 20261029 ZJH 缺省定义 + 数字 I/O
    asmDef.io.bEnabled = true;
    asmDef.io.strDevice = QStringLiteral("IO1");
    asmDef.io.nBusy = 1;
    quartz::assembly::storeAssemblyDef(&stAsm, asmDef);   // 20261029 ZJH 写进 extra：成为装配工位
    sol.stations.push_back(stAsm);
    quartz::ui::DeviceHooks hooks;
    quartz::app::installIoHooks(&hooks, &assembler, &sol);   // 20261029 ZJH 被测：带上方案
    REQUIRE(hooks.fnIoWrite);
    IoDevice* pIo = assembler.ioDevice(QStringLiteral("IO1"));
    REQUIRE(pIo != nullptr);
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());   // 20261029 ZJH 产线在跑
    // 20261029 ZJH 这段测：工位 OK 线、装配「忙」线、塔灯黄线——拒、点名占用方、线不动
    CHECK_FALSE(hooks.fnIoWrite(QStringLiteral("IO1"), 3, true, &strErr));
    INFO("refusal: " << strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("工位1")));   // 20261029 ZJH 点名「工位「工位1」的 OK 输出」
    CHECK(strErr.contains(QStringLiteral("OK")));
    CHECK_FALSE(outOn(pIo, 3));                          // 20261029 ZJH 没写进去
    CHECK_FALSE(hooks.fnIoWrite(QStringLiteral("IO1"), 1, true, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配1")));     // 20261029 ZJH 点名装配工位的握手线
    CHECK_FALSE(outOn(pIo, 1));
    const bool bYellow = outOn(pIo, 6);                  // 20261029 ZJH 塔灯黄线此刻的状态（运行中应灭）
    CHECK_FALSE(hooks.fnIoWrite(QStringLiteral("IO1"), 6, !bYellow, &strErr));
    CHECK(strErr.contains(QStringLiteral("塔灯")));
    CHECK(outOn(pIo, 6) == bYellow);                     // 20261029 ZJH 没动
    // 20261029 ZJH 这段测：没被占用的线照写（输出 2）
    REQUIRE_MESSAGE(hooks.fnIoWrite(QStringLiteral("IO1"), 2, true, &strErr), strErr.toStdString());
    CHECK(outOn(pIo, 2));
    REQUIRE_MESSAGE(hooks.fnIoWrite(QStringLiteral("IO1"), 2, false, &strErr), strErr.toStdString());
    // 20261029 ZJH 这段测：停线后被占用的线也照常写（调试接线）
    assembler.stopAll();
    REQUIRE_MESSAGE(hooks.fnIoWrite(QStringLiteral("IO1"), 3, true, &strErr), strErr.toStdString());
    CHECK(outOn(pIo, 3));
    REQUIRE_MESSAGE(hooks.fnIoWrite(QStringLiteral("IO1"), 3, false, &strErr), strErr.toStdString());
}

namespace {
// 20261013 ZJH Q10a-T4：nCams 台假相机（小图、SimFrameDelayUs 20 ms）各喂一个硬触发同步工位，同步线 = IO1 输出 nLine、脉宽 nPulseMs
Solution hwSyncSolution(int nCams, int nLine, int nPulseMs) {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "硬触发同步", "cameras": {},
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}}, "stations": []})").object(), &strErr), strErr.toStdString());
    for (int k = 1; k <= nCams; ++k) {
        QJsonObject cam;
        cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
        cam.insert(QStringLiteral("poolBlocks"), 6);
        QJsonObject feats;
        feats.insert(QStringLiteral("Width"), QStringLiteral("64"));
        feats.insert(QStringLiteral("Height"), QStringLiteral("48"));
        feats.insert(QStringLiteral("SimFrameDelayUs"), QStringLiteral("20000"));
        cam.insert(QStringLiteral("features"), feats);
        sol.cameras.insert(QStringLiteral("Cam%1").arg(k), cam);
        StationDef st;
        REQUIRE_MESSAGE(st.fromJson(QJsonDocument::fromJson(R"({"name": "x", "cameras": ["Cam1"],
            "trigger": {"mode": "HardwareSync", "timeoutMs": 1000, "syncDevice": "IO1", "syncLine": 1, "syncPulseMs": 5},
            "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}})").object(), &strErr), strErr.toStdString());
        st.strName = QStringLiteral("位置%1").arg(k);
        st.lstCameras = QStringList{QStringLiteral("Cam%1").arg(k)};
        st.nSyncLine = nLine;
        st.nSyncPulseMs = nPulseMs;
        sol.stations.push_back(st);
    }
    return sol;
}
}   // namespace

// 20261013 ZJH Q10a-T4（设计 §2、裁定 Q10a-R2 / R3）：硬触发同步工位——相机按硬触发配（触发源 = 相机的触发线）；工位的手动触发 = 在同步线上打脉冲；
// 软触发它拒；装配期核同步线（设备不在、线号超出路数都点名）
TEST_CASE("Q10a-T4 hardware-sync stations: the camera is set up like hardware trigger, a manual trigger pulses the sync line, soft triggers are refused, the sync line is checked at assembly") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const Solution sol = hwSyncSolution(1, 2, 300);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    QVariant v;
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("TriggerMode"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("On"));
    REQUIRE(assembler.cameraFeature(QStringLiteral("Cam1"), QStringLiteral("TriggerSource"), &v, &strErr));
    CHECK(v.toString() == QStringLiteral("Line0"));   // 20261013 ZJH 相机的触发线（缺省 Line0）
    IoDevice* pIo = assembler.ioDevice(QStringLiteral("IO1"));
    REQUIRE(pIo != nullptr);
    CHECK_FALSE(outOn(pIo, 2));
    StationRunner* pRunner = assembler.runner(QStringLiteral("位置1"));
    REQUIRE(pRunner != nullptr);
    REQUIRE(pRunner->softTrigger());                      // 20261013 ZJH 手动触发一次：打同步脉冲（300 ms 宽）
    CHECK(waitUntil([&] { return outOn(pIo, 2); }, 300));
    CHECK(waitUntil([&] { return !outOn(pIo, 2); }, 2000));
    CHECK_FALSE(assembler.triggerCamera(QStringLiteral("Cam1"), 1000, &strErr));
    CHECK(strErr.contains(QStringLiteral("硬触发同步")));
    assembler.stopAll();
    // 20261013 ZJH 装配期：线号超出 IO1 的输出路数
    Solution solBadLine = hwSyncSolution(1, 999, 5);
    SolutionAssembler asm2(registry(), &camHost());
    asm2.setIoHost(&ioHost());
    CHECK_FALSE(asm2.build(solBadLine, SimCameraConfig(), &strErr));
    CHECK(strErr.contains(QStringLiteral("输出路数")));
    // 20261013 ZJH 方案层面：设备不在方案的 IO 设备里
    Solution solBadDev = hwSyncSolution(1, 1, 5);
    solBadDev.stations[0].strSyncDevice = QStringLiteral("IO9");
    CHECK(solBadDev.bindingProblem().contains(QStringLiteral("IO9")));
}

// 20261013 ZJH Q10a-T4：位置端口遇到硬触发同步的组——全部上膛之后每根同步线只打一个脉冲（假线：给线上的假相机各戳一下），
// 结果的被戳时刻都是打脉冲那一刻、出帧时延 ≥ 假相机的曝光传输；脉冲打不出去时这根线上的位置全按没在采集报、点名设备与线号
TEST_CASE("Q10a-T4 position port fires a hardware-sync line with one pulse for all its cameras; a failing pulse fails the line's positions") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const Solution sol = hwSyncSolution(3, 1, 5);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    std::atomic<int> nPulses{0};       // 20261013 ZJH 假线被打了几次
    std::atomic<bool> bFailPulse{false};
    assembler.setSyncPulseFn([&](const QString& strDev, int nLine, int, QString* pErr) {
        if (bFailPulse.load()) {
            if (pErr) *pErr = QStringLiteral("假线断了");
            return false;
        }
        if (strDev != QStringLiteral("IO1") || nLine != 1) return false;
        nPulses.fetch_add(1);
        for (int k = 1; k <= 3; ++k) assembler.camera(QStringLiteral("Cam%1").arg(k))->softTrigger();   // 20261013 ZJH 线上三台相机同一刻
        return true;
    });
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    QVector<quartz::align::PosRequest> vecReq;
    for (int k = 0; k < 3; ++k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        vecReq << req;
    }
    const std::atomic<bool> bStop{false};
    QVector<quartz::align::PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strErr), strErr.toStdString());
    REQUIRE(vecRes.size() == 3);
    CHECK(nPulses.load() == 1);   // 20261013 ZJH 一根线一个脉冲
    for (const quartz::align::PosResult& r : vecRes) {
        CHECK(r.eSnap == quartz::align::PosSnapStatus::Ok);
        CHECK(r.nTrigUs == vecRes.first().nTrigUs);   // 20261013 ZJH 都是打脉冲那一刻
        CHECK(r.nTrigUs > 0);
        CHECK(r.nFrameTsUs - r.nTrigUs >= 15000);
    }
    bFailPulse.store(true);
    vecRes.clear();
    CHECK_FALSE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strErr));
    REQUIRE(vecRes.size() == 3);
    for (const quartz::align::PosResult& r : vecRes) {
        CHECK(r.eSnap == quartz::align::PosSnapStatus::NotReady);
        CHECK(r.strErr.contains(QStringLiteral("IO1")));
        CHECK(r.strErr.contains(QStringLiteral("假线断了")));
    }
    port.close();
    assembler.setSyncPulseFn({});
    assembler.stopAll();
}

// 20261014 ZJH Q12a-T1：基准的方案构造与统计挪进共用头 CaptureBenchRig.h（Q12a 的延迟基准与探针用例共用，口径一致）
using quartz::testrig::BenchStat;
using quartz::testrig::benchStatOf;
using quartz::testrig::benchSolution;

// 20261013 ZJH Q10a-T5（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R6）：满载基准。只在手动 --no-skip 时跑，
// 结论只在 Release 下作数：cmake --build --preset release（全目标：假相机插件也要同一份 Release），然后
// build/Release/quartz_tests.exe -tc="Q10a-T5*" --no-skip（环境变量 QZ_BENCH_SHOTS 改每种的拍数，缺省 40；QZ_BENCH_FRAME 改帧尺寸「宽x高」，缺省 2448x2048；
// QZ_BENCH_DELAY_US 改曝光 + 传输延时，缺省 20000）。
// 报整拍耗时、最慢出帧、偏差、尾巴（最后一帧到主机 → 一拍返回）的均值 / P99，以及块池借不到、丢帧（满载不许有）
TEST_CASE("Q10a-T5 capture bench: N fake cameras through the real acquisition path, serial / parallel / hardware sync" * doctest::skip()) {
    REQUIRE(HalconEngine::init(nullptr));
    const int nShots = qEnvironmentVariableIsSet("QZ_BENCH_SHOTS") ? qEnvironmentVariableIntValue("QZ_BENCH_SHOTS") : 40;
    int nW = 2448;   // 20261013 ZJH 帧宽（缺省 500 万像素）
    int nH = 2048;   // 20261013 ZJH 帧高
    // 20261013 ZJH QZ_BENCH_FRAME=宽x高：换帧尺寸看尾巴随不随帧大小涨（判是不是内存搬运）
    const QStringList lstFrame = qEnvironmentVariable("QZ_BENCH_FRAME").split(QLatin1Char('x'));
    if (lstFrame.size() == 2 && lstFrame.at(0).toInt() > 0 && lstFrame.at(1).toInt() > 0) {
        nW = lstFrame.at(0).toInt();
        nH = lstFrame.at(1).toInt();
    }
    // 20261013 ZJH QZ_BENCH_DELAY_US：曝光 + 传输延时（快相机只有几毫秒：看工位 / 采集线程的唤醒延迟有没有露出来）
    const int nDelayUs = qEnvironmentVariableIsSet("QZ_BENCH_DELAY_US") ? std::max(1, qEnvironmentVariableIntValue("QZ_BENCH_DELAY_US")) : 20000;
    std::printf("frame %dx%d, delay %d us, %d shots per row\n", nW, nH, nDelayUs, nShots);
    std::printf("cams | mode     | shot mean / p99 ms | slowest frame mean / p99 ms | skew mean / p99 ms | tail mean / p99 ms | pool starved | spsc dropped\n");
    for (int nCams : {1, 4, 8, 16}) {
        for (int nMode = 0; nMode < 3; ++nMode) {   // 20261013 ZJH 0 串行戳、1 并行戳、2 硬触发同步（假线）
            SolutionAssembler assembler(registry(), &camHost());
            assembler.setIoHost(&ioHost());
            const Solution sol = benchSolution(nCams, nMode == 2, nW, nH, nDelayUs);
            QString strErr;
            REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
            REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
            if (nMode == 2) {   // 20261013 ZJH 假线：一个脉冲给线上全部假相机各戳一下（触发调用记 0，逐台入队只要微秒级，近似同一刻）
                assembler.setSyncPulseFn([&assembler, nCams](const QString&, int, int, QString*) {
                    for (int k = 1; k <= nCams; ++k) assembler.camera(QStringLiteral("Cam%1").arg(k))->softTrigger();
                    return true;
                });
            }
            quartz::app::AlignPortOptions opts;
            opts.bSerialTrigger = nMode == 0;
            quartz::app::AssemblerPositionPort port(opts);
            port.open(&assembler);
            QVector<quartz::align::PosRequest> vecReq;
            for (int k = 0; k < nCams; ++k) {
                quartz::align::PosRequest req;
                req.nPosition = k;
                req.strStation = QStringLiteral("位置%1").arg(k + 1);
                req.strMarkNode = QStringLiteral("模板");
                vecReq << req;
            }
            const std::atomic<bool> bStop{false};
            std::vector<qint64> vecShot, vecSlow, vecSkew, vecTail;   // 20261013 ZJH 整拍、最慢出帧、偏差、尾巴（微秒）
            for (int s = 0; s < nShots + 3; ++s) {
                QVector<quartz::align::PosResult> vecRes;
                const qint64 nT0 = quartz::foundation::nowUs();
                const bool bOk = port.snapAndSearch(vecReq, &vecRes, bStop, 5000, &strErr);
                const qint64 nShotUs = quartz::foundation::nowUs() - nT0;
                REQUIRE_MESSAGE(bOk, strErr.toStdString());
                if (s < 3) continue;   // 20261013 ZJH 前 3 拍预热（线程池建线程、块池第一次借）
                qint64 nSlow = 0;
                qint64 nFirst = std::numeric_limits<qint64>::max();
                qint64 nLast = 0;
                for (const quartz::align::PosResult& r : vecRes) {
                    nSlow = std::max(nSlow, r.nFrameTsUs - r.nTrigUs);
                    nFirst = std::min(nFirst, r.nFrameTsUs);
                    nLast = std::max(nLast, r.nFrameTsUs);
                }
                vecShot.push_back(nShotUs);
                vecSlow.push_back(nSlow);
                vecSkew.push_back(nLast - nFirst);
                vecTail.push_back(nT0 + nShotUs - nLast);   // 20261013 ZJH 最后一帧到主机之后还花了多久（工位跑流程、端口收结果）
            }
            quint64 nStarved = 0;
            quint64 nDropped = 0;
            for (int k = 1; k <= nCams; ++k) {
                quartz::vision::CameraRunCounters rc;
                if (assembler.camera(QStringLiteral("Cam%1").arg(k))->runCounters(&rc)) {
                    nStarved += rc.nPoolStarved;
                    nDropped += rc.nSpscDropped;
                }
            }
            const BenchStat sShot = benchStatOf(vecShot);
            const BenchStat sSlow = benchStatOf(vecSlow);
            const BenchStat sSkew = benchStatOf(vecSkew);
            const BenchStat sTail = benchStatOf(vecTail);
            const char* szMode = nMode == 0 ? "serial  " : (nMode == 1 ? "parallel" : "hw sync ");
            std::printf("%4d | %s | %7.2f / %7.2f    | %7.2f / %7.2f             | %6.2f / %6.2f    | %6.2f / %6.2f    | %12llu | %12llu\n", nCams, szMode,
                        sShot.dMeanMs, sShot.dP99Ms, sSlow.dMeanMs, sSlow.dP99Ms, sSkew.dMeanMs, sSkew.dP99Ms, sTail.dMeanMs, sTail.dP99Ms,
                        static_cast<unsigned long long>(nStarved), static_cast<unsigned long long>(nDropped));
            std::fflush(stdout);
            CHECK(nStarved == 0u);   // 20261013 ZJH 满载不许借不到块
            CHECK(nDropped == 0u);
            port.close();
            assembler.setSyncPulseFn({});
            assembler.stopAll();
        }
    }
}

// 20261014 ZJH Q10a 评审 A-S1：同一根同步线上一个脉冲还没回到低电平（起点 + 脉宽 + 低电平间隔）就不再打——再置位没有上升沿，相机不出帧；
// 报还要等多久；等够了照打，并记下这一次的起点（真的假 IO 插件，不用假线）
TEST_CASE("Q10a review sync line re-arm: a second pulse inside the pulse width is refused with the wait, then accepted once the line is low again") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const Solution sol = hwSyncSolution(1, 1, 60);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    qint64 nWaitUs = 0;
    qint64 nPulseUs = 0;
    REQUIRE_MESSAGE(assembler.pulseSyncLineTimed(QStringLiteral("IO1"), 1, 60, &strErr, &nWaitUs, &nPulseUs), strErr.toStdString());
    CHECK(nPulseUs > 0);
    CHECK(assembler.syncLineLastPulseUs(QStringLiteral("IO1"), 1) == nPulseUs);
    qint64 nPulse2Us = 0;
    CHECK_FALSE(assembler.pulseSyncLineTimed(QStringLiteral("IO1"), 1, 60, &strErr, &nWaitUs, &nPulse2Us));   // 20261014 ZJH 还在高电平
    CHECK(nWaitUs > 40000);
    CHECK(nWaitUs <= 60000 + SolutionAssembler::kSyncLowGapUs);
    CHECK(strErr.contains(QStringLiteral("还没回到低电平")));
    CHECK(assembler.syncLineLastPulseUs(QStringLiteral("IO1"), 1) == nPulseUs);   // 20261014 ZJH 没打：起点不变
    qint64 nWaitOtherUs = 0;   // 20261014 ZJH 另一根线的（不能覆盖上面那根线还要等的时间）
    CHECK(assembler.pulseSyncLineTimed(QStringLiteral("IO1"), 2, 60, &strErr, &nWaitOtherUs, &nPulse2Us));   // 20261014 ZJH 别的线不受影响
    QThread::msleep(static_cast<unsigned long>(nWaitUs / 1000 + 3));
    REQUIRE_MESSAGE(assembler.pulseSyncLineTimed(QStringLiteral("IO1"), 1, 60, &strErr, &nWaitUs, &nPulse2Us), strErr.toStdString());
    CHECK(nPulse2Us - nPulseUs >= 60000 + SolutionAssembler::kSyncLowGapUs);
    assembler.stopAll();
}

// 20261014 ZJH Q10a 评审 A-S1：位置端口背靠背拍两拍——第二拍等同步线复位才打（两次脉冲间隔 ≥ 脉宽 + 低电平间隔），两拍都拿到帧
TEST_CASE("Q10a review position port waits for the sync line to go low before the next pulse") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const Solution sol = hwSyncSolution(2, 1, 80);   // 20261014 ZJH 脉宽 80 ms：比曝光传输（20 ms）长
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    QMutex mtx;
    QVector<qint64> vecPulseUs;   // 20261014 ZJH 假线被打的时刻
    assembler.setSyncPulseFn([&](const QString&, int, int, QString*) {
        { QMutexLocker lk(&mtx); vecPulseUs << quartz::foundation::nowUs(); }
        for (int k = 1; k <= 2; ++k) assembler.camera(QStringLiteral("Cam%1").arg(k))->softTrigger();
        return true;
    });
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    QVector<quartz::align::PosRequest> vecReq;
    for (int k = 0; k < 2; ++k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        vecReq << req;
    }
    const std::atomic<bool> bStop{false};
    for (int s = 0; s < 2; ++s) {
        QVector<quartz::align::PosResult> vecRes;
        REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strErr), strErr.toStdString());
        for (const quartz::align::PosResult& r : vecRes) CHECK(r.eSnap == quartz::align::PosSnapStatus::Ok);
    }
    {
        QMutexLocker lk(&mtx);
        REQUIRE(vecPulseUs.size() == 2);
        CHECK(vecPulseUs.at(1) - vecPulseUs.at(0) >= 80000 + SolutionAssembler::kSyncLowGapUs);
    }
    port.close();
    assembler.setSyncPulseFn({});
    assembler.stopAll();
}

// 20261014 ZJH Q10a 评审 A-I3：一根同步线上的脉冲让线上全部相机曝光——上一拍只要了位置 1（快相机），位置 2（慢相机）那一帧还在路上；
// 紧接着这一拍要位置 2：上膛之前先等那一帧到齐（不然它在上膛之后才到、被当成这一拍的帧），这一拍拿到的是它自己那个脉冲的帧（出帧时延 ≈ 慢相机的曝光传输）
TEST_CASE("Q10a review hardware sync settles the previous pulse's frames before arming: the slow camera's late frame is not taken as this shot's") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    Solution sol = hwSyncSolution(2, 1, 5);
    QJsonObject cam1 = sol.cameras.value(QStringLiteral("Cam1")).toObject();
    QJsonObject f1 = cam1.value(QStringLiteral("features")).toObject();
    f1.insert(QStringLiteral("SimFrameDelayUs"), QStringLiteral("30000"));   // 20261014 ZJH 快相机 30 ms
    cam1.insert(QStringLiteral("features"), f1);
    sol.cameras.insert(QStringLiteral("Cam1"), cam1);
    QJsonObject cam2 = sol.cameras.value(QStringLiteral("Cam2")).toObject();
    QJsonObject f2 = cam2.value(QStringLiteral("features")).toObject();
    f2.insert(QStringLiteral("SimFrameDelayUs"), QStringLiteral("80000"));   // 20261014 ZJH 慢相机 80 ms
    cam2.insert(QStringLiteral("features"), f2);
    sol.cameras.insert(QStringLiteral("Cam2"), cam2);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    assembler.setSyncPulseFn([&](const QString&, int, int, QString*) {
        for (int k = 1; k <= 2; ++k) assembler.camera(QStringLiteral("Cam%1").arg(k))->softTrigger();   // 20261014 ZJH 线上两台同一刻曝光
        return true;
    });
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    auto reqOf = [](int k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        return req;
    };
    const std::atomic<bool> bStop{false};
    QVector<quartz::align::PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch({reqOf(0)}, &vecRes, bStop, 3000, &strErr), strErr.toStdString());   // 20261014 ZJH 只要位置 1
    vecRes.clear();
    REQUIRE_MESSAGE(port.snapAndSearch({reqOf(1)}, &vecRes, bStop, 3000, &strErr), strErr.toStdString());   // 20261014 ZJH 紧接着要位置 2
    REQUIRE(vecRes.size() == 1);
    const qint64 nLatencyUs = vecRes.first().nFrameTsUs - vecRes.first().nTrigUs;
    INFO("latency us = " << nLatencyUs);
    CHECK(nLatencyUs >= 70000);   // 20261014 ZJH 它自己那个脉冲的帧（≈ 80 ms）；收了上一拍的旧帧只有 ≈ 50 ms
    port.close();
    assembler.setSyncPulseFn({});
    assembler.stopAll();
}

// 20261014 ZJH Q10a 评审 A-I2：硬触发同步的一拍在控制锁里逐台预检——预览中的相机当场按原因报（不打它、不等满超时），线上别的相机照打
TEST_CASE("Q10a review fireSyncLine prechecks each camera under the control lock: a previewing camera is refused, the rest are pulsed") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const Solution sol = hwSyncSolution(2, 1, 5);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    std::atomic<int> nPulses{0};
    assembler.setSyncPulseFn([&](const QString&, int, int, QString*) {
        nPulses.fetch_add(1);
        return true;
    });
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), [](const quartz::abi::FramePtr&) {}, &strErr), strErr.toStdString());
    QVector<SolutionAssembler::CameraFireResult> vecFire;
    qint64 nWaitUs = 0;
    bool bBusy = false;
    REQUIRE(assembler.fireSyncLine(QStringLiteral("IO1"), 1, 5, {QStringLiteral("Cam1"), QStringLiteral("Cam2")}, 200, &vecFire, &nWaitUs, &bBusy));
    REQUIRE(vecFire.size() == 2);
    CHECK_FALSE(vecFire.at(0).bOk);
    CHECK(vecFire.at(0).strErr.contains(QStringLiteral("预览")));
    CHECK(vecFire.at(1).bOk);
    CHECK(vecFire.at(1).nTrigUs > 0);
    CHECK(nPulses.load() == 1);
    REQUIRE(assembler.endPreview(QStringLiteral("Cam1"), &strErr));
    assembler.setSyncPulseFn({});
    assembler.stopAll();
}

// 20261014 ZJH Q10a 评审 B-I5：戳出去了、等帧超时的位置也带被戳时刻（拍照工步据此记「没出帧」子步；原来只在拿到帧时带，戳了没出帧看不见）
TEST_CASE("Q10a review a triggered position that times out still reports its trigger time") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(registry(), &camHost());
    assembler.setIoHost(&ioHost());
    const Solution sol = hwSyncSolution(2, 1, 5);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    assembler.setSyncPulseFn([&](const QString&, int, int, QString*) {
        assembler.camera(QStringLiteral("Cam1"))->softTrigger();   // 20261014 ZJH 只有 1 号出帧（2 号的线断了）
        return true;
    });
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    QVector<quartz::align::PosRequest> vecReq;
    for (int k = 0; k < 2; ++k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        vecReq << req;
    }
    const std::atomic<bool> bStop{false};
    QVector<quartz::align::PosResult> vecRes;
    CHECK_FALSE(port.snapAndSearch(vecReq, &vecRes, bStop, 300, &strErr));
    REQUIRE(vecRes.size() == 2);
    CHECK(vecRes.at(0).eSnap == quartz::align::PosSnapStatus::Ok);
    CHECK(vecRes.at(1).eSnap == quartz::align::PosSnapStatus::Timeout);
    CHECK(vecRes.at(1).nTrigUs > 0);
    CHECK(vecRes.at(1).nTrigUs == vecRes.at(0).nTrigUs);   // 20261014 ZJH 同一个脉冲
    port.close();
    assembler.setSyncPulseFn({});
    assembler.stopAll();
}
