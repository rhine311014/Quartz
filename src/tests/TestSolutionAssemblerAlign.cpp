// 20261005 ZJH BV 对位 P1-4A：装配层给对位引擎的三样——setCameraFeatureTransient（控制锁内直写、不进重连回放副本）、
// triggerCamera（控制锁内软触发：共用相机一帧多站、与重连串行）、拆工位钩子（stopAll / build 拆工位之前调；20261102 ZJH 引擎删后测 setExtraTeardownHook）。
// 用例名以规格编号开头（10 章 S-RT）
#include "AsmMarkChain.h"   // 20261109 ZJH 对位 Mark 工具链：取数节点的固定名与类型
#include <doctest/doctest.h>
#include "CameraPluginHost.h"   // 20261005 ZJH 假插件相机（Fake 品牌）
#include "HalconEngine.h"
#include "PluginHost.h"         // 20261005 ZJH Template 算子插件
#include "SimCamera.h"          // 20261005 ZJH 共用相机用例数出帧数
#include "SolutionAssembler.h"  // 20261005 ZJH 被测对象
#include "AssemblerPositionPort.h"   // 20261013 ZJH Q10a-T3 位置端口的并行 / 串行戳
#include "AcqSequenceRunner.h"       // 20261014 ZJH Q10c-T2 采集序列执行器与产线设备访问
#include "Clock.h"                   // 20261014 ZJH Q10c-T2 foundation::nowUs
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <algorithm>   // 20261013 ZJH Q10a-T2：std::min / std::max
#include <atomic>
#include <functional>
#include <limits>      // 20261013 ZJH Q10a-T2：std::numeric_limits
#include <memory>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using quartz::app::SolutionAssembler;

namespace {

// 20261005 ZJH 与 TestSolutionAssembler.cpp 同款的助手（各测试文件的匿名命名空间互不可见，只能各留一份）
ToolRegistry& alignRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

CameraPluginHost& alignCamHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}

// 20261005 ZJH 一个最小位置工位：一台相机、一个模板节点
StationDef alignStation(const QString& strStation, const QString& strCamera, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位", "cameras": ["Cam"],
        "trigger": {"mode": "Software", "timeoutMs": 1000},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strStation;
    def.lstCameras = QStringList{strCamera};
    def.trigger = mode;
    return def;
}

// 20261005 ZJH 假相机 Cam1（方案里 Gain=1）喂一个工位
Solution fakeCamSolution(TriggerMode mode) {
    Solution solution = Solution::makeEmpty(QStringLiteral("P1-4A"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    camJson.insert(QStringLiteral("poolBlocks"), 8);
    QJsonObject feats;
    feats.insert(QStringLiteral("Gain"), QStringLiteral("1"));
    camJson.insert(QStringLiteral("features"), feats);
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    solution.stations.push_back(alignStation(QStringLiteral("位置1"), QStringLiteral("Cam1"), mode));
    return solution;
}

// 20261005 ZJH 模拟相机的帧尺寸与帧率（共用相机用例）
SimCameraConfig smallSimTemplate() {
    SimCameraConfig cfg;
    cfg.nWidth = 64;
    cfg.nHeight = 48;
    cfg.dFps = 50.0;
    cfg.nPoolBlocks = 16;
    return cfg;
}

// 20261005 ZJH 回复收集（回调在工位线程或 abort / stop 的调用线程上调，读写走锁）
struct ReplyBox {
    QMutex                mutex;
    std::vector<RunReply> vec;
    RunReplyFn fn() {
        return [this](const RunReply& r) { QMutexLocker l(&mutex); vec.push_back(r); };
    }
    size_t   count() { QMutexLocker l(&mutex); return vec.size(); }
    RunReply at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
};

bool waitFor(const std::function<bool()>& fnDone, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) { if (fnDone()) return true; QThread::msleep(5); }
    return fnDone();
}

// 20261005 ZJH 只上膛的请求（由 triggerCamera 统一戳相机）。等帧上限给 30 s：用例里请求只该由帧、取消或停机了结，
// 满载 CPU 时一次 stopAll 走到工位可能超过 3 s（满载连跑实测撞到过），上限短了会把「停机回 Aborted」误判成超时
RunRequest armOnly(quint64 nId) {
    RunRequest req;
    req.nReqId = nId;
    req.bFire = false;
    req.nTimeoutMs = 30000;
    return req;
}

// 20261013 ZJH Q10a-T2：nCams 台假相机 Cam1..CamN（小图，SimTriggerCallUs = 触发调用阻塞多久），各喂一个软触发的位置工位「位置k」；
// eModeLast = 最后一个工位的触发模式（用例造一台不接受软触发的相机）
Solution multiFakeSolution(int nCams, const QString& strCallUs, TriggerMode eModeLast = TriggerMode::Software, const QString& strDelayUs = QStringLiteral("0")) {
    Solution solution = Solution::makeEmpty(QStringLiteral("Q10a"));
    for (int k = 1; k <= nCams; ++k) {
        QJsonObject camJson;
        camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
        camJson.insert(QStringLiteral("poolBlocks"), 8);
        QJsonObject feats;
        feats.insert(QStringLiteral("Width"), QStringLiteral("64"));
        feats.insert(QStringLiteral("Height"), QStringLiteral("48"));
        feats.insert(QStringLiteral("SimTriggerCallUs"), strCallUs);
        feats.insert(QStringLiteral("SimFrameDelayUs"), strDelayUs);   // 20261013 ZJH Q10a-T3 曝光 + 传输
        camJson.insert(QStringLiteral("features"), feats);
        solution.cameras.insert(QStringLiteral("Cam%1").arg(k), camJson);
        solution.stations.push_back(alignStation(QStringLiteral("位置%1").arg(k), QStringLiteral("Cam%1").arg(k),
                                                 k == nCams ? eModeLast : TriggerMode::Software));
    }
    return solution;
}

double featureOf(SolutionAssembler& assembler, const char* szKey) {
    QVariant v;
    QString strErr;
    REQUIRE_MESSAGE(assembler.cameraFeature(QStringLiteral("Cam1"), QString::fromUtf8(szKey), &v, &strErr), strErr.toStdString());
    return v.toDouble();
}

}

TEST_CASE("S-RT-05 setCameraFeatureTransient：控制锁内直写、不进重连回放副本（重连回到方案值或在线改过的值）；触发键 / 结构键 / 没有的相机拒绝") {
    REQUIRE(HalconEngine::init(nullptr));
    REQUIRE(alignCamHost().brands().contains(QStringLiteral("Fake")));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    Solution solution = fakeCamSolution(TriggerMode::Software);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.setCameraFeatureTransient(QStringLiteral("Cam1"), QStringLiteral("Gain"), QStringLiteral("9"), &strErr), strErr.toStdString());
    CHECK(featureOf(assembler, "Gain") == doctest::Approx(9.0));      // 20261005 ZJH 直写进了相机
    REQUIRE_MESSAGE(assembler.restartCamera(QStringLiteral("Cam1"), &strErr), strErr.toStdString());   // 20261005 ZJH 断线重连：照副本重放
    CHECK(featureOf(assembler, "Gain") == doctest::Approx(1.0));      // 20261005 ZJH 临时值不重放：回到方案值
    // 20261005 ZJH 对照：在线改参（setCameraFeature）进副本，重连后保留；之后再临时改，重连回到在线改过的值
    REQUIRE_MESSAGE(assembler.setCameraFeature(QStringLiteral("Cam1"), QStringLiteral("Gain"), QStringLiteral("7"), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.setCameraFeatureTransient(QStringLiteral("Cam1"), QStringLiteral("Gain"), QStringLiteral("9"), &strErr), strErr.toStdString());
    CHECK(featureOf(assembler, "Gain") == doctest::Approx(9.0));
    REQUIRE_MESSAGE(assembler.restartCamera(QStringLiteral("Cam1"), &strErr), strErr.toStdString());
    CHECK(featureOf(assembler, "Gain") == doctest::Approx(7.0));
    // 20261005 ZJH 曝光同理（按候补模板切曝光的主用途）
    REQUIRE_MESSAGE(assembler.setCameraFeatureTransient(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), QStringLiteral("1234"), &strErr), strErr.toStdString());
    CHECK(featureOf(assembler, "ExposureTime") == doctest::Approx(1234.0));
    // 20261005 ZJH 负的锁等待按 0 处理：没人争锁时照样成功
    CHECK(assembler.setCameraFeatureTransient(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), QStringLiteral("2000"), &strErr, -5));
    // 20261005 ZJH 拒绝：触发键、结构键、没有的相机
    strErr.clear();
    CHECK_FALSE(assembler.setCameraFeatureTransient(QStringLiteral("Cam1"), QStringLiteral("TriggerMode"), QStringLiteral("Off"), &strErr));
    CHECK(strErr.contains(QStringLiteral("触发")));
    strErr.clear();
    CHECK_FALSE(assembler.setCameraFeatureTransient(QStringLiteral("Cam1"), QStringLiteral("Width"), QStringLiteral("128"), &strErr));
    CHECK(strErr.contains(QStringLiteral("结构参数")));
    strErr.clear();
    CHECK_FALSE(assembler.setCameraFeatureTransient(QStringLiteral("NoCam"), QStringLiteral("Gain"), QStringLiteral("1"), &strErr));
    CHECK(strErr.contains(QStringLiteral("NoCam")));
    assembler.stopAll();
}

TEST_CASE("S-RT-09 triggerCamera：共用相机戳一次，两个位置工位各自上膛、拿到同一帧") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;   // 20261005 ZJH 声明在装配器之前：装配器先死（析构里 stop 可能回 Aborted），回调不会写进已析构的对象
    SolutionAssembler assembler(alignRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("共用相机"));
    solution.stations.push_back(alignStation(QStringLiteral("位置1"), QStringLiteral("CamS"), TriggerMode::Software));
    solution.stations.push_back(alignStation(QStringLiteral("位置2"), QStringLiteral("CamS"), TriggerMode::Software));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pR1 = assembler.runner(QStringLiteral("位置1"));
    StationRunner* pR2 = assembler.runner(QStringLiteral("位置2"));
    REQUIRE(pR1);
    REQUIRE(pR2);
    auto* pSim = dynamic_cast<SimCamera*>(assembler.camera(QStringLiteral("CamS")));
    REQUIRE(pSim);
    for (int nRound = 0; nRound < 3; ++nRound) {
        const size_t nBefore = box.count();
        const quint64 nProduced = pSim->framesProduced();   // 20261005 ZJH 触发前相机出过的帧数
        REQUIRE_MESSAGE(pR1->requestRun(armOnly(100 + 2 * nRound), box.fn(), &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pR2->requestRun(armOnly(101 + 2 * nRound), box.fn(), &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(assembler.triggerCamera(QStringLiteral("CamS"), 1000, &strErr), strErr.toStdString());
        REQUIRE(waitFor([&] { return box.count() >= nBefore + 2; }, 5000));
        const RunReply a = box.at(nBefore);
        const RunReply b = box.at(nBefore + 1);
        CHECK(a.outcome == RunOutcome::Done);
        CHECK(b.outcome == RunOutcome::Done);
        CHECK(a.rec.nFrameId == b.rec.nFrameId);             // 20261005 ZJH 同一帧
        CHECK(a.rec.strStation != b.rec.strStation);         // 20261005 ZJH 两个工位各回一次
        CHECK(pSim->framesProduced() == nProduced + 1);      // 20261005 ZJH 相机只出了一帧
    }
    assembler.stopAll();
}

TEST_CASE("S-RT-09 triggerCamera 的拒绝：没有的相机、正在预览的相机、产线没起（相机没取流）、连续工位的相机") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    Solution solution = fakeCamSolution(TriggerMode::Software);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(assembler.triggerCamera(QStringLiteral("Cam1"), 1000, &strErr));   // 20261005 ZJH 产线没起：相机没取流
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK_MESSAGE(assembler.triggerCamera(QStringLiteral("Cam1"), 1000, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(assembler.triggerCamera(QStringLiteral("NoCam"), 1000, &strErr));
    CHECK(strErr.contains(QStringLiteral("NoCam")));
    REQUIRE_MESSAGE(assembler.beginPreview(QStringLiteral("Cam1"), [](const FramePtr&) {}, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(assembler.triggerCamera(QStringLiteral("Cam1"), 1000, &strErr));   // 20261005 ZJH 预览把检测取流摘了
    CHECK(strErr.contains(QStringLiteral("预览")));
    REQUIRE_MESSAGE(assembler.endPreview(QStringLiteral("Cam1"), &strErr), strErr.toStdString());
    CHECK_MESSAGE(assembler.triggerCamera(QStringLiteral("Cam1"), 1000, &strErr), strErr.toStdString());   // 20261005 ZJH 退预览、接回检测后照常
    assembler.stopAll();
    // 20261005 ZJH 连续工位的相机：不接受软触发
    SolutionAssembler assembler2(alignRegistry());
    Solution solution2 = Solution::makeEmpty(QStringLiteral("连续"));
    solution2.stations.push_back(alignStation(QStringLiteral("连续位置"), QStringLiteral("CamC"), TriggerMode::Continuous));
    REQUIRE_MESSAGE(assembler2.build(solution2, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler2.startAll(&strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(assembler2.triggerCamera(QStringLiteral("CamC"), 1000, &strErr));
    CHECK(strErr.contains(QStringLiteral("Continuous")));
    assembler2.stopAll();
}

TEST_CASE("S-RT-09 triggerCamera 与断线重连串行：两条线程并发触发与重连，不崩、不死锁、每次都有确定结果，之后照常出帧") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    Solution solution = fakeCamSolution(TriggerMode::Software);
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    std::atomic<int> nOk{0}, nFail{0};   // 20261005 ZJH 触发成功 / 失败的次数（失败 = 正撞上重连的空当，相机没在取流）
    std::unique_ptr<QThread> pTrigger(QThread::create([&] {
        for (int i = 0; i < 200; ++i) {
            QString strTrigErr;
            if (assembler.triggerCamera(QStringLiteral("Cam1"), 2000, &strTrigErr)) nOk.fetch_add(1);
            else nFail.fetch_add(1);
            QThread::usleep(200);
        }
    }));
    pTrigger->start();
    for (int i = 0; i < 10; ++i) {   // 20261005 ZJH 主线程同时反复重连（持同一把控制锁：close → open → 起流）
        QString strRestartErr;
        CHECK_MESSAGE(assembler.restartCamera(QStringLiteral("Cam1"), &strRestartErr), strRestartErr.toStdString());
        QThread::msleep(3);
    }
    REQUIRE(pTrigger->wait(30000));                          // 20261005 ZJH 不死锁：有限时间内跑完
    CHECK(nOk.load() + nFail.load() == 200);                 // 20261005 ZJH 每次都有确定结果
    CHECK(nOk.load() > 0);
    // 20261005 ZJH 之后照常：上膛、戳一次、拿到回复
    StationRunner* pRunner = assembler.runner(QStringLiteral("位置1"));
    REQUIRE(pRunner);
    REQUIRE(waitFor([&] { return pRunner->requestRun(armOnly(1), box.fn(), &strErr); }, 3000));   // 20261005 ZJH 并发期间被触发的那件可能还在等帧：等它跑完再上膛
    REQUIRE_MESSAGE(assembler.triggerCamera(QStringLiteral("Cam1"), 1000, &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return box.count() >= 1; }, 5000));
    CHECK(box.at(0).outcome == RunOutcome::Done);
    assembler.stopAll();
}

// 20261102 ZJH 第 3 刀 P3：BV 对位引擎专用的 setBeforeTeardownHook 删了，同一套契约改测按键挂的 setExtraTeardownHook（装配工位与位置端口用它）
TEST_CASE("S-RT-02 拆工位钩子：stopAll 与 build 开头、拆工位之前调用；钩子里中止挂起请求回 Aborted；钩子里重入 stopAll 被跳过") {
    REQUIRE(HalconEngine::init(nullptr));
    // 20261005 ZJH 钩子观察到的现场（声明在装配器之前：装配器析构时还会调 stopAll）
    struct HookProbe {
        int         nCalls = 0;           // 20261005 ZJH 钩子被调次数
        QStringList lstStations;          // 20261005 ZJH 钩子被调时装配器手里的工位
        bool        bRunning = false;     // 20261005 ZJH 钩子被调时位置1 还在不在跑
        quint64     nAbortId = 0;         // 20261005 ZJH 钩子里要取消的请求号
    } probe;
    ReplyBox box;
    SolutionAssembler assembler(alignRegistry());
    assembler.setExtraTeardownHook(QStringLiteral("probe"), [&] {
        ++probe.nCalls;
        probe.lstStations = assembler.stationNames();
        StationRunner* pRunner = assembler.runner(QStringLiteral("位置1"));
        probe.bRunning = pRunner && pRunner->isRunning();
        if (pRunner && probe.nAbortId != 0) pRunner->abortRequest(probe.nAbortId);   // 20261005 ZJH 位置端口的做法：拆之前先中止
    });
    Solution solution = Solution::makeEmpty(QStringLiteral("钩子"));
    solution.stations.push_back(alignStation(QStringLiteral("位置1"), QStringLiteral("CamS"), TriggerMode::Software));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    CHECK(probe.nCalls == 1);                                // 20261005 ZJH 第一次 build 也调（这时还没有工位）
    CHECK(probe.lstStations.isEmpty());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pRunner = assembler.runner(QStringLiteral("位置1"));
    REQUIRE(pRunner);
    REQUIRE_MESSAGE(pRunner->requestRun(armOnly(77), box.fn(), &strErr), strErr.toStdString());
    probe.nAbortId = 77;
    strErr.clear();
    CHECK_FALSE(assembler.build(solution, smallSimTemplate(), &strErr));   // 20261005 ZJH 在跑时 build 早退：不拆、不调钩子
    CHECK(probe.nCalls == 1);
    assembler.stopAll();
    CHECK(probe.nCalls == 2);
    CHECK(probe.bRunning);                                   // 20261005 ZJH 钩子在停工位之前被调
    CHECK(probe.lstStations == QStringList{QStringLiteral("位置1")});
    REQUIRE(box.count() == 1);
    CHECK(box.at(0).nReqId == 77);
    CHECK(box.at(0).outcome == RunOutcome::Aborted);
    CHECK(box.at(0).strErr.contains(QStringLiteral("取消")));   // 20261005 ZJH 是钩子里的 abortRequest 回的，不是停机兜底回的
    probe.nAbortId = 0;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    CHECK(probe.nCalls == 3);
    CHECK(probe.lstStations == QStringList{QStringLiteral("位置1")});   // 20261005 ZJH build 的钩子在清容器之前：旧工位还在
    CHECK_FALSE(probe.bRunning);                             // 20261005 ZJH 停过了
    // 20261005 ZJH 钩子里重入 stopAll：跳过重入那一次钩子，不无限递归
    int nReentrant = 0;   // 20261005 ZJH 重入钩子被调次数
    assembler.setExtraTeardownHook(QStringLiteral("probe"), [&] { ++nReentrant; assembler.stopAll(); });
    assembler.stopAll();
    CHECK(nReentrant == 1);
    // 20261005 ZJH 停机兜底：钩子没取消的请求，stop 也会回 Aborted
    assembler.setExtraTeardownHook(QStringLiteral("probe"), {});   // 20261005 ZJH 摘掉（析构还会调 stopAll）
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pRunner2 = assembler.runner(QStringLiteral("位置1"));
    REQUIRE(pRunner2);
    REQUIRE_MESSAGE(pRunner2->requestRun(armOnly(78), box.fn(), &strErr), strErr.toStdString());
    assembler.stopAll();
    REQUIRE(box.count() == 2);
    CHECK(box.at(1).nReqId == 78);
    CHECK(box.at(1).outcome == RunOutcome::Aborted);
}

// 20261013 ZJH Q10a-T2（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §1、裁定 Q10a-R1）：一拍 8 台相机一起戳。
// 每台的触发调用阻塞 20 ms（模拟 GigE 软触发一次往返）：逐台串行戳，第 8 台要等 ≥ 140 ms 才被戳到、整个调用 ≥ 160 ms；
// 并行时 8 台的戳前时刻散布不到一次调用、整个调用远小于 160 ms；8 个工位都拿到帧
TEST_CASE("Q10a-T2 triggerCameras fires the cameras of one shot together: 8 fake cameras with a 20 ms trigger call spread less than one call") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution solution = multiFakeSolution(8, QStringLiteral("20000"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    QStringList lstCams;                              // 20261013 ZJH 这一拍的相机
    std::vector<std::unique_ptr<ReplyBox>> vecBox;    // 20261013 ZJH 各工位的回复
    for (int k = 1; k <= 8; ++k) {
        lstCams << QStringLiteral("Cam%1").arg(k);
        vecBox.push_back(std::make_unique<ReplyBox>());
        StationRunner* pRunner = assembler.runner(QStringLiteral("位置%1").arg(k));
        REQUIRE(pRunner);
        REQUIRE_MESSAGE(pRunner->requestRun(armOnly(100 + k), vecBox.back()->fn(), &strErr), strErr.toStdString());
    }
    QVector<SolutionAssembler::CameraFireResult> vecRes;
    bool bBusy = true;
    QElapsedTimer t;
    t.start();
    REQUIRE(assembler.triggerCameras(lstCams, 1000, &vecRes, &bBusy));
    const qint64 nCallMs = t.elapsed();   // 20261013 ZJH 整个调用
    CHECK_FALSE(bBusy);
    REQUIRE(vecRes.size() == 8);
    qint64 nMin = std::numeric_limits<qint64>::max();   // 20261013 ZJH 最早的戳前时刻
    qint64 nMax = 0;                                     // 20261013 ZJH 最晚的
    for (int k = 0; k < 8; ++k) {
        INFO("camera " << k + 1 << ": " << vecRes[k].strErr.toStdString());
        CHECK(vecRes[k].strCamera == lstCams.at(k));
        CHECK(vecRes[k].bOk);
        CHECK(vecRes[k].nTrigUs > 0);
        nMin = std::min(nMin, vecRes[k].nTrigUs);
        nMax = std::max(nMax, vecRes[k].nTrigUs);
    }
    INFO("spread us = " << nMax - nMin << ", call ms = " << nCallMs);
    CHECK(nMax - nMin < 20000);   // 20261013 ZJH 散布不到一次触发调用（串行 ≥ 140 ms）
    CHECK(nCallMs < 100);         // 20261013 ZJH 串行 ≥ 160 ms
    for (int k = 0; k < 8; ++k) {
        REQUIRE(waitFor([&] { return vecBox[static_cast<std::size_t>(k)]->count() >= 1; }, 5000));
        CHECK(vecBox[static_cast<std::size_t>(k)]->at(0).outcome == RunOutcome::Done);
    }
    assembler.stopAll();
}

// 20261013 ZJH Q10a-T2：预检不过的相机单独失败、说原因，别的照戳——方案里没有的相机、工位不是等触发模式（连续）的相机
TEST_CASE("Q10a-T2 triggerCameras: a camera failing the precheck fails alone with its reason, the others still fire") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution solution = multiFakeSolution(3, QStringLiteral("0"), TriggerMode::Continuous);   // 20261013 ZJH Cam3 的工位是连续模式
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    ReplyBox box1, box2;
    REQUIRE_MESSAGE(assembler.runner(QStringLiteral("位置1"))->requestRun(armOnly(201), box1.fn(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.runner(QStringLiteral("位置2"))->requestRun(armOnly(202), box2.fn(), &strErr), strErr.toStdString());
    QVector<SolutionAssembler::CameraFireResult> vecRes;
    REQUIRE(assembler.triggerCameras({QStringLiteral("Cam1"), QStringLiteral("CamX"), QStringLiteral("Cam2"), QStringLiteral("Cam3")}, 1000, &vecRes));
    REQUIRE(vecRes.size() == 4);
    CHECK(vecRes[0].bOk);
    CHECK_FALSE(vecRes[1].bOk);
    CHECK(vecRes[1].strErr.contains(QStringLiteral("不存在")));
    CHECK(vecRes[1].nTrigUs == 0);
    CHECK(vecRes[2].bOk);
    CHECK_FALSE(vecRes[3].bOk);
    CHECK(vecRes[3].strErr.contains(QStringLiteral("不接受软触发")));
    REQUIRE(waitFor([&] { return box1.count() >= 1 && box2.count() >= 1; }, 5000));
    CHECK(box1.at(0).outcome == RunOutcome::Done);
    CHECK(box2.at(0).outcome == RunOutcome::Done);
    assembler.stopAll();
}

// 20261013 ZJH Q10a-T3（设计 §1、§3）：位置端口一拍的相机一次并行戳，每个位置的结果带「相机被戳的时刻」；出帧时延 = 帧时刻 − 被戳 ≈ 触发调用 + 曝光传输。
// 串行选项（只给基准程序比对改前改后）下逐台戳：被戳时刻的散布 ≥ 3 次触发调用（4 台）
TEST_CASE("Q10a-T3 position port: one shot fires its cameras in parallel and each result carries when its camera was fired; the serial option spreads the triggers") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution solution = multiFakeSolution(4, QStringLiteral("20000"), TriggerMode::Software, QStringLiteral("30000"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    QVector<quartz::align::PosRequest> vecReq;
    for (int k = 0; k < 4; ++k) {
        quartz::align::PosRequest req;
        req.nPosition = k;
        req.strStation = QStringLiteral("位置%1").arg(k + 1);
        req.strMarkNode = QStringLiteral("模板");
        vecReq << req;
    }
    const std::atomic<bool> bStop{false};
    // 20261013 ZJH 一拍：被戳时刻散布 < 一次触发调用；每个位置的出帧时延 ≈ 20 + 30 ms
    auto fnShot = [&](qint64* pSpread) {
        QVector<quartz::align::PosResult> vecRes;
        QString strShotErr;
        REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 3000, &strShotErr), strShotErr.toStdString());
        REQUIRE(vecRes.size() == 4);
        qint64 nMin = std::numeric_limits<qint64>::max();
        qint64 nMax = 0;
        for (const quartz::align::PosResult& r : vecRes) {
            CHECK(r.eSnap == quartz::align::PosSnapStatus::Ok);
            CHECK(r.nTrigUs > 0);
            const qint64 nLat = r.nFrameTsUs - r.nTrigUs;   // 20261013 ZJH 出帧时延
            INFO("latency us = " << nLat);
            CHECK(nLat >= 45000);
            CHECK(nLat < 2000000);
            nMin = std::min(nMin, r.nTrigUs);
            nMax = std::max(nMax, r.nTrigUs);
        }
        *pSpread = nMax - nMin;
    };
    qint64 nSpread = 0;
    fnShot(&nSpread);
    INFO("parallel spread us = " << nSpread);
    CHECK(nSpread < 20000);
    quartz::app::AlignPortOptions opts = port.options();
    opts.bSerialTrigger = true;
    port.setOptions(opts);
    fnShot(&nSpread);
    INFO("serial spread us = " << nSpread);
    CHECK(nSpread >= 59000);
    port.close();
    assembler.stopAll();
}

// 20261109 ZJH 对位 Mark 工具链（变异补漏 R2）：位置工位里有「Mark 取数」时端口读它——请求带着给定位节点用的角度键（找顶点的 dir）
// 也不能拿去读取数节点（取数只出 angle，已是对位口径）。取数这里按坐标取「模板.width」（64）、角度取它（取反成 -64）：只为拿到非零的数
TEST_CASE("Mark 工具链 position port: with a Mark 取数 node the port reads its x / y / angle, ignoring the request's locator angle key (dir)") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    Solution solution = multiFakeSolution(1, QStringLiteral("0"));
    {
        StationDef& st = solution.stations[0];
        FlowNode pick;
        pick.strName = quartz::assembly::kMarkPickNode;
        pick.strType = quartz::assembly::kMarkPickType;
        pick.params.set(QStringLiteral("xFrom"), QStringLiteral("模板.width"));
        pick.params.set(QStringLiteral("yFrom"), QStringLiteral("模板.width"));
        pick.params.set(QStringLiteral("angleFrom"), QStringLiteral("模板.width"));
        st.flow.nodes << pick;
        st.flow.edges << FlowEdge{QStringLiteral("模板"), quartz::assembly::kMarkPickNode};
    }
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    quartz::align::PosRequest req;
    req.nPosition = 0;
    req.strStation = QStringLiteral("位置1");
    req.strMarkNode = QStringLiteral("模板");
    req.strAngleKey = QStringLiteral("dir");   // 20261109 ZJH 定位方式是找顶点时 AsmStepCore 会带上
    const std::atomic<bool> bStop{false};
    QVector<quartz::align::PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch(QVector<quartz::align::PosRequest>{req}, &vecRes, bStop, 3000, &strErr), strErr.toStdString());
    REQUIRE(vecRes.size() == 1);
    INFO(vecRes[0].strErr.toStdString());
    CHECK(vecRes[0].bOk);
    CHECK(vecRes[0].dX == doctest::Approx(64.0));
    CHECK(vecRes[0].dAngleDeg == doctest::Approx(-64.0));   // 20261109 ZJH 读的是取数的 angle（不是 dir、不再取反）
    port.close();
    assembler.stopAll();
}

// 20261102 ZJH 删 BV 后图幅缓存由位置端口 open 清（原来 BV 对位接线的 resetBaselines 清，删了之后没人清）：
// 拍过一帧（64 × 48 进缓存）→ 关门 → 相机按 128 × 96 重建 → 开门，imageSize 不能再报上一轮缓存的 64 × 48（标定拿它算会静默偏掉）
TEST_CASE("K3 position port: reopening after a reassembly forgets the cached image size, so a camera rebuilt at another size is asked again") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    Solution solution = multiFakeSolution(1, QStringLiteral("0"));   // 20261102 ZJH 一台假相机 Cam1（64 × 48）喂「位置1」
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    quartz::app::AssemblerPositionPort port;
    port.open(&assembler);
    quartz::align::PosRequest req;   // 20261102 ZJH 拍一帧的请求
    req.nPosition = 0;
    req.strStation = QStringLiteral("位置1");
    req.strMarkNode = QStringLiteral("模板");
    const std::atomic<bool> bStop{false};
    QVector<quartz::align::PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch(QVector<quartz::align::PosRequest>{req}, &vecRes, bStop, 3000, &strErr), strErr.toStdString());   // 20261102 ZJH 拍过：图幅进缓存
    REQUIRE(vecRes.size() == 1);
    REQUIRE(vecRes[0].eSnap == quartz::align::PosSnapStatus::Ok);
    int nW = 0;   // 20261102 ZJH 图宽
    int nH = 0;   // 20261102 ZJH 图高
    REQUIRE_MESSAGE(port.imageSize(QStringLiteral("位置1"), &nW, &nH, bStop, &strErr), strErr.toStdString());
    CHECK(nW == 64);
    CHECK(nH == 48);
    // 20261102 ZJH 重装（同组合根：拆工位钩子里关门 → 装配 → 开门），相机宽高改成 128 × 96（结构参数，相机整个重建）
    port.close();
    assembler.stopAll();
    QJsonObject cam = solution.cameras.value(QStringLiteral("Cam1")).toObject();
    QJsonObject feats = cam.value(QStringLiteral("features")).toObject();
    feats.insert(QStringLiteral("Width"), QStringLiteral("128"));
    feats.insert(QStringLiteral("Height"), QStringLiteral("96"));
    cam.insert(QStringLiteral("features"), feats);
    solution.cameras.insert(QStringLiteral("Cam1"), cam);
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    port.open(&assembler);
    nW = 0;
    nH = 0;
    REQUIRE_MESSAGE(port.imageSize(QStringLiteral("位置1"), &nW, &nH, bStop, &strErr), strErr.toStdString());   // 20261102 ZJH 新一轮还没拍：问相机
    CHECK(nW == 128);   // 20261102 ZJH 不是上一轮缓存的 64
    CHECK(nH == 96);
    port.close();
    assembler.stopAll();
}

// 20261013 ZJH Q10a-T2：并行戳与断线重连串行（同一把控制锁）：两条线程并发，不崩、不死锁、每次都有确定结果（拿到锁 = 逐台给结果；拿不到 = 锁忙），之后照常出帧
TEST_CASE("Q10a-T2 triggerCameras and reconnects run serially on the control lock: no crash, no deadlock, every call has a definite result") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution solution = multiFakeSolution(3, QStringLiteral("0"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    const QStringList lstCams{QStringLiteral("Cam1"), QStringLiteral("Cam2"), QStringLiteral("Cam3")};
    std::atomic<int> nCalls{0}, nBusy{0};   // 20261013 ZJH 拿到锁的次数 / 锁忙的次数
    std::unique_ptr<QThread> pTrigger(QThread::create([&] {
        for (int i = 0; i < 200; ++i) {
            QVector<SolutionAssembler::CameraFireResult> vecRes;
            bool bBusy = false;
            if (assembler.triggerCameras(lstCams, 20, &vecRes, &bBusy)) {
                if (vecRes.size() == 3) nCalls.fetch_add(1);
            } else if (bBusy) {
                nBusy.fetch_add(1);
            }
            QThread::usleep(200);
        }
    }));
    pTrigger->start();
    for (int i = 0; i < 10; ++i) {   // 20261013 ZJH 主线程同时反复重连 Cam2（持同一把控制锁）
        QString strRestartErr;
        CHECK_MESSAGE(assembler.restartCamera(QStringLiteral("Cam2"), &strRestartErr), strRestartErr.toStdString());
        QThread::msleep(3);
    }
    REQUIRE(pTrigger->wait(30000));                // 20261013 ZJH 不死锁
    CHECK(nCalls.load() + nBusy.load() == 200);    // 20261013 ZJH 每次都有确定结果
    CHECK(nCalls.load() > 0);
    // 20261013 ZJH 之后照常：三个工位上膛、一起戳、都拿到帧
    std::vector<std::unique_ptr<ReplyBox>> vecBox;
    for (int k = 1; k <= 3; ++k) {
        vecBox.push_back(std::make_unique<ReplyBox>());
        StationRunner* pRunner = assembler.runner(QStringLiteral("位置%1").arg(k));
        REQUIRE(pRunner);
        ReplyBox* pBox = vecBox.back().get();
        REQUIRE(waitFor([&] { return pRunner->requestRun(armOnly(300 + k), pBox->fn(), &strErr); }, 3000));
    }
    QVector<SolutionAssembler::CameraFireResult> vecRes;
    REQUIRE(assembler.triggerCameras(lstCams, 1000, &vecRes));
    for (const auto& r : vecRes) CHECK_MESSAGE(r.bOk, r.strErr.toStdString());
    for (auto& pBox : vecBox) {
        ReplyBox* pB = pBox.get();
        REQUIRE(waitFor([pB] { return pB->count() >= 1; }, 5000));
        CHECK(pB->at(pB->count() - 1).outcome == RunOutcome::Done);
    }
    assembler.stopAll();
}

// 20261014 ZJH Q10a 评审 A-I4：一拍的相机比触发线程上限（32）多时不挂死——上限先调到台数，全部戳到、回来
TEST_CASE("Q10a review triggerCameras with more cameras than the trigger thread limit fires them all") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution sol = multiFakeSolution(34, QStringLiteral("0"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    QStringList lstCams;
    for (int k = 1; k <= 34; ++k) lstCams << QStringLiteral("Cam%1").arg(k);
    QVector<SolutionAssembler::CameraFireResult> vecFire;
    REQUIRE(assembler.triggerCameras(lstCams, 1000, &vecFire));
    REQUIRE(vecFire.size() == 34);
    int nOk = 0;
    for (const SolutionAssembler::CameraFireResult& f : vecFire) nOk += f.bOk ? 1 : 0;
    CHECK(nOk == 34);
    assembler.stopAll();
}

// 20261014 ZJH Q10c-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §4、裁定 Q10c-R8）：帧到达通知与产线设备访问。
// 一台假相机戳后 30 ms 出帧：等「帧时刻 ≥ 戳前时刻」拿到这一帧、时延 ≥ 25 ms、最近帧时刻就是它；比它还新的帧不来就超时（陈帧不算）；
// 停止标志立刻放开等帧；在线写曝光读得回、结构参数拒；没有的 IO 设备点名
TEST_CASE("Q10c-T2 frame arrival board and the production device access on a fake camera") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution solution = multiFakeSolution(1, QStringLiteral("0"), TriggerMode::Software, QStringLiteral("30000"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK(assembler.cameraLastFrameUs(QStringLiteral("Cam1")) == 0);           // 20261014 ZJH 还没来过帧
    quartz::app::AssemblerAcqDevices dev(&assembler, 1000);                    // 20261014 ZJH 被测
    std::atomic<bool> bStop{false};                                            // 20261014 ZJH 不停
    qint64 nTrigUs = 0;                                                        // 20261014 ZJH 戳前时刻
    REQUIRE_MESSAGE(dev.trigger(QStringLiteral("Cam1"), bStop, &nTrigUs, &strErr), strErr.toStdString());
    CHECK(nTrigUs > 0);
    qint64 nFrameUs = 0;                                                       // 20261014 ZJH 帧时刻
    REQUIRE_MESSAGE(dev.waitFrame(QStringLiteral("Cam1"), nTrigUs, 2000, bStop, &nFrameUs, &strErr), strErr.toStdString());
    CHECK(nFrameUs - nTrigUs >= 25000);                                        // 20261014 ZJH 戳后 30 ms 才出帧
    CHECK(assembler.cameraLastFrameUs(QStringLiteral("Cam1")) == nFrameUs);
    qint64 nNext = 0;                                                          // 20261014 ZJH 没再戳：比这一帧新的不会来
    CHECK_FALSE(dev.waitFrame(QStringLiteral("Cam1"), nFrameUs + 1, 100, bStop, &nNext, &strErr));
    CHECK(strErr.contains(QStringLiteral("100")));
    REQUIRE_MESSAGE(dev.writeParam(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), QStringLiteral("800"), bStop, &strErr), strErr.toStdString());
    QString strVal;                                                            // 20261014 ZJH 读回
    REQUIRE_MESSAGE(dev.readParam(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), &strVal, bStop, &strErr), strErr.toStdString());
    CHECK(strVal == QStringLiteral("800"));
    CHECK_FALSE(dev.writeParam(QStringLiteral("Cam1"), QStringLiteral("PixelFormat"), QStringLiteral("Mono8"), bStop, &strErr));   // 20261014 ZJH 结构参数拒
    int nLevel = 0;                                                            // 20261014 ZJH 亮度
    CHECK_FALSE(dev.readLight(QStringLiteral("IO9"), 0, &nLevel, &strErr));
    CHECK(strErr.contains(QStringLiteral("IO9")));
    bStop.store(true);                                                         // 20261014 ZJH 停止标志立刻放开等帧
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(dev.waitFrame(QStringLiteral("Cam1"), quartz::foundation::nowUs() + 1000000000LL, 5000, bStop, &nNext, &strErr));
    CHECK(t.elapsed() < 500);
    assembler.stopAll();
}

// 20261014 ZJH Q10c-T2：执行器跑在两台假相机上——Cam1 先改曝光再等屏障、Cam2 到屏障后拍；两张都到、帧时刻不早于各自的戳前时刻，
// 收尾 Cam1 的曝光回到原值（逆序回滚走在线改参，不进重连回放副本）
TEST_CASE("Q10c-T2 the sequence runner drives two fake cameras through the assembler and rolls the exposure back") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(alignRegistry(), &alignCamHost());
    const Solution solution = multiFakeSolution(2, QStringLiteral("0"), TriggerMode::Software, QStringLiteral("10000"));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, smallSimTemplate(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    const double dExpBefore = featureOf(assembler, "ExposureTime");            // 20261014 ZJH 原曝光
    AcqSequence seq;                                                           // 20261014 ZJH 序列
    REQUIRE_MESSAGE(acqSequenceFromJson(QStringLiteral("两相机"), QJsonDocument::fromJson(R"({"Lanes": [
        {"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
            {"Type": "SetParameter", "Attributes": {"ParameterName": "ExposureTime", "ParameterValue": 777}},
            {"Type": "Barrier", "Attributes": {"BarrierName": "Go"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]},
        {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [
            {"Type": "Barrier", "Attributes": {"BarrierName": "Go"}},
            {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})").object(), &seq, &strErr), strErr.toStdString());
    quartz::app::AssemblerAcqDevices dev(&assembler, 1000);                    // 20261014 ZJH 产线设备访问
    quartz::app::AcqSequenceRunner runner(&dev);                               // 20261014 ZJH 被测
    quartz::app::AcqRunInput in;                                               // 20261014 ZJH 输入
    in.seq = seq;
    in.nImageTimeoutMs = 2000;
    double dExpDuring = 0.0;                                                   // 20261014 ZJH A 戳之前 Cam1 的曝光
    in.fnBeforeAcquire = [&](const QString& strCam, const QString&, QString*) {   // 20261014 ZJH 戳之前读一下曝光（序列写的值应已生效）
        if (strCam == QStringLiteral("Cam1")) dExpDuring = featureOf(assembler, "ExposureTime");
        return true;
    };
    std::atomic<bool> bStop{false};                                            // 20261014 ZJH 不停
    const quartz::app::AcqRunResult res = runner.run(in, bStop);
    INFO(res.strErr.toStdString());
    REQUIRE(res.bOk);
    REQUIRE(res.vecImages.size() == 2);
    for (const quartz::app::AcqImageResult& img : res.vecImages) {
        CHECK(img.bOk);
        CHECK(img.nFrameUs >= img.nTrigUs);                                    // 20261014 ZJH 帧不早于戳前时刻
    }
    CHECK(dExpDuring == 777.0);                                              // 20261014 ZJH 拍的时候是序列的值（Approx 的 epsilon(0) 用严格小于，相等也判假，别用）
    CHECK(featureOf(assembler, "ExposureTime") == dExpBefore);              // 20261014 ZJH 收尾回到原值
    CHECK(res.lstRollbackErrs.isEmpty());
    assembler.stopAll();
}
