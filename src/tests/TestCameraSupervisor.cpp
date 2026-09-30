// 20260905 ZJH S2-b Task 2：相机掉线监视与自动重连（S2 设计 §5.4）。全部用假回调，不碰真相机/真插件，
// 状态机与退避表在毫秒级跑完；第 3 条例外——真起一条 WorkerHost 线程验证看门狗登记/注销。
// 20260905 ZJH S2-b Task 6 收尾追加第 4 条例外：文件末尾的整链集成用例——真 SolutionAssembler + 真
// PluginCamera（Fake 插件）+ 真监视线程（500 ms 巡检），验证 T1-T5 落地的重连链能通过装配器真正跑通
// （集成验证，不是新功能，见 task-6-brief.md）
#include "CameraSupervisor.h"
#include "Clock.h"
#include "HalconEngine.h"        // 20260905 ZJH Task 6：buildFrame 内部构 HImage 需要 HALCON 运行时先初始化
#include "PluginCamera.h"        // 20260905 ZJH Task 6：dynamic_cast 到具体类型才能调 setFeature("Disconnect"/"Reconnect")
#include "PluginHost.h"          // 20260905 ZJH Task 6：装配器需要一个加载过工具插件的 ToolRegistry
#include "SolutionAssembler.h"   // 20260905 ZJH Task 6：整链集成用例的被测对象
#include "Watchdog.h"
#include <doctest/doctest.h>
#include <atomic>
#include <QCoreApplication>      // 20260905 ZJH Task 6：applicationDirPath() 找插件目录
#include <QElapsedTimer>         // 20260905 ZJH Task 6：上限轮询计时
#include <QJsonDocument>         // 20260905 ZJH Task 6：makeStation() 用 JSON 走一遍 fromJson
#include <QMutex>                // 20260905 ZJH Task 6：护 vecStates（状态回调在监视线程上跑）
#include <QThread>               // 20260905 ZJH Task 6：QThread::msleep 轮询步长

using namespace quartz::vision;
using quartz::foundation::nowUs;
using quartz::app::SolutionAssembler;   // 20260905 ZJH Task 6

TEST_CASE("退避表") {
    CHECK(CameraSupervisor::backoffMs(1) == 1000);
    CHECK(CameraSupervisor::backoffMs(2) == 2000);
    CHECK(CameraSupervisor::backoffMs(3) == 4000);
    CHECK(CameraSupervisor::backoffMs(4) == 8000);
    CHECK(CameraSupervisor::backoffMs(5) == 10000);
    CHECK(CameraSupervisor::backoffMs(40) == 10000);
}

TEST_CASE("isConnected 为假 → Reconnecting → 退避后重试 → 成功回 Connected 并计数") {
    std::atomic<bool> bConnected{true};
    std::atomic<int>  nRestarts{0};
    std::atomic<bool> bRestartOk{false};
    CameraSupervisor sup;
    SupervisedCamera cam;
    cam.strName = QStringLiteral("Cam1");
    cam.fnIsConnected = [&] { return bConnected.load(); };
    cam.fnLastFrameUs = [] { return nowUs(); };
    cam.nSilenceLimitUs = 0;
    cam.fnRestart = [&](QString*) { ++nRestarts; if (bRestartOk.load()) { bConnected = true; return true; } return false; };
    sup.add(cam);
    QVector<CameraLink> vecStates;
    sup.setStateCallback([&](const QString&, CameraLink s, int, int, const QString&) { vecStates.push_back(s); });

    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Connected);
    bConnected = false;
    sup.checkNow();                                          // 判掉线：进 Reconnecting，第 1 次重试要等 1 s
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Reconnecting);
    CHECK(nRestarts.load() == 0);                            // 退避未到，不该立刻重启
    sup.checkNow();
    CHECK(nRestarts.load() == 0);
    // 20260905 ZJH 用例不真等 1 秒：CameraSupervisor 暴露一个测试钩子把「下次重试时刻」拨到过去
    sup.forceDueForTests(QStringLiteral("Cam1"));
    sup.checkNow();                                          // 第 1 次重试，失败
    CHECK(nRestarts.load() == 1);
    CHECK(sup.attemptsOf(QStringLiteral("Cam1")) == 1);
    sup.forceDueForTests(QStringLiteral("Cam1"));
    bRestartOk = true;
    sup.checkNow();                                          // 第 2 次重试，成功
    CHECK(nRestarts.load() == 2);
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Connected);
    CHECK(sup.attemptsOf(QStringLiteral("Cam1")) == 0);
    CHECK(sup.reconnectsOf(QStringLiteral("Cam1")) == 1);
    REQUIRE(vecStates.size() >= 2);
    CHECK(vecStates.front() == CameraLink::Reconnecting);
    CHECK(vecStates.back() == CameraLink::Connected);
}

TEST_CASE("连续模式：超过静默上限判掉线；触发模式（上限 0）永不按无帧判") {
    std::atomic<qint64> nLast{nowUs()};
    CameraSupervisor sup;
    SupervisedCamera cont; cont.strName = QStringLiteral("C"); cont.fnIsConnected = [] { return true; };
    cont.fnLastFrameUs = [&] { return nLast.load(); }; cont.nSilenceLimitUs = 3000 * 1000; cont.fnRestart = [](QString*) { return true; };
    SupervisedCamera trig = cont; trig.strName = QStringLiteral("T"); trig.nSilenceLimitUs = 0;
    sup.add(cont); sup.add(trig);
    // 20260905 ZJH 评审修复轮 1（I1）：add() 现在会把 nStartedGrabUs 自动播种成"刚才 add() 的那一刻"，
    // 如果不把它拨到更早的过去，下面 nRef=max(fnLastFrameUs(),nStartedGrabUs) 会被这个新播种的"现在"盖过
    // 稍后调低的 nLast（now-5s < 刚播种的 now()，max 取后者），5 秒没帧就测不出来——拨到 now-10s，
    // 让它比等下要设置的 nLast(now-5s) 更早，判据才能按 fnLastFrameUs() 的真实值算
    sup.seedStartedGrabForTests(QStringLiteral("C"), nowUs() - 10'000'000);
    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("C")) == CameraLink::Connected);
    nLast = nowUs() - 5000 * 1000;                           // 5 秒没帧
    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("C")) == CameraLink::Reconnecting);
    CHECK(sup.stateOf(QStringLiteral("T")) == CameraLink::Connected);
}

TEST_CASE("监视线程起停，看门狗登记 camsup") {
    CameraSupervisor sup;
    REQUIRE(sup.start(100));
    // 20260905 ZJH 不能用 stateOf()：它对未登记的名字也返回 Ok（Watchdog.h 注释），断言会空过；查快照里有没有这个名字
    bool bFound = false;
    for (const auto& w : quartz::foundation::Watchdog::instance().snapshot()) if (w.strName == QStringLiteral("camsup")) bFound = true;
    CHECK(bFound);
    sup.stop();
    bFound = false;
    for (const auto& w : quartz::foundation::Watchdog::instance().snapshot()) if (w.strName == QStringLiteral("camsup")) bFound = true;
    CHECK_FALSE(bFound);
}

namespace {
// 20260905 ZJH Task 6：与 TestSolutionAssembler.cpp 同款帮手，各测试 .cpp 的匿名命名空间互不可见（内部链接），
// 只能各留一份；工具插件按进程只加载一次
ToolRegistry& templateRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20260905 ZJH 与 TestSolutionAssembler.cpp::makeStation() 同款：一台相机、一个模板节点，JSON 走一遍 fromJson
// 让队列/触发的默认值与真方案一致；本文件只需要 Continuous 模式，不像原版那样接收 mode 参数
StationDef makeStation(const QString& strStation, const QString& strCamera) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位", "cameras": ["Cam"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strStation;
    def.lstCameras = QStringList{strCamera};
    def.trigger = TriggerMode::Continuous;
    return def;
}

// 20260905 ZJH 上限轮询而不是固定 sleep（同 TestSolutionAssembler.cpp::waitCount 的既有手法）：按 50 ms 步长
// 查 fn()，到 true 或超时为止；循环退出后再查一次兜底，避免最后一段 sleep 之后没有再验证一次就误判超时
bool waitUntilTrue(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(50);
    }
    return fn();
}
}  // namespace

// 20260905 ZJH S2-b Task 6：整链集成用例（brief Step 1 第二部分）——不是新功能，是验证 T1-T5 落地的重连链真的
// 能通过 SolutionAssembler 接到一台真实 PluginCamera（Fake 品牌插件）上跑通。用真实的巡检线程（500 ms 间隔，
// attachSupervisor() 里 m_pSupervisor->start() 的缺省值），不调 checkNow()——CameraSupervisor.h 类注释明文：
// start() 之后再调 checkNow() 会与巡检线程并发访问同一批状态，是 UB；只能像界面/soak 循环一样轮询
// collectStats() 等状态翻转
TEST_CASE("整链集成：Fake 相机 Disconnect 被监视器判掉线，Reconnect 后自动重连成功且帧继续增长") {
    REQUIRE(HalconEngine::init(nullptr));

    CameraPluginHost camHost;
    REQUIRE(camHost.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")) >= 1);
    REQUIRE(camHost.brands().contains(QStringLiteral("Fake")));

    SolutionAssembler assembler(templateRegistry(), &camHost);
    Solution solution = Solution::makeEmpty(QStringLiteral("重连集成方案"));
    // 20260905 ZJH S2-b 终审修复波（I3）：原来 features{Width:64,Height:48} 与 FakeCamera.cpp 的默认值
    // （nWidth=64,nHeight=48）完全相同——close()/open() 重连即使根本没有重放 spec.mapFeatures，插件那两个
    // 字段的值也不会变，回读永远等于方案值，测不出"重连后 feature 被重放"这件事本身。改成 96×72（与假相机
    // 默认值不同），下面 close→open 之后 getFeature 回读必须仍是 96/72 才能证明 PluginCamera::open() 步骤③
    // 确实重新下发了一遍 spec.mapFeatures，不是插件"恰好没变过"。AcquisitionFrameRate:30 同理用于验证下面的
    // 断开期间扰动分支——poolBlocks 不变（未在这台相机的 features 里配，走 CameraSpec 默认；块大小由
    // FakeCamera::fakePayloadSize() 按 Width×Height 现算，不受 poolBlocks 影响）
    QJsonObject featJson;
    featJson.insert(QStringLiteral("Width"), 96);
    featJson.insert(QStringLiteral("Height"), 72);
    featJson.insert(QStringLiteral("AcquisitionFrameRate"), 30);
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    camJson.insert(QStringLiteral("features"), featJson);
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    solution.stations.push_back(makeStation(QStringLiteral("工位1"), QStringLiteral("Cam1")));

    SimCameraConfig camTemplate;   // 20260905 ZJH 这条相机走插件分支，camTemplate 用不到，给默认值只是满足 build() 的签名（同 TestSolutionAssembler.cpp 池块数用例）
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());

    // 20260905 ZJH 用状态回调收全程序列，收尾断言首个是断开、末个是恢复（brief 明文）；回调在监视线程上跑，
    // 与本函数（调 collectStats()/最终读 vecStates）不是同一条线程，读写都要过锁
    QMutex mutexStates;
    QVector<CameraLink> vecStates;
    assembler.setCameraLinkCallback([&](const QString&, CameraLink state, int, int, const QString&) {
        QMutexLocker lock(&mutexStates);
        vecStates.push_back(state);
    });

    REQUIRE(assembler.startAll(&strErr));

    // 20260906 ZJH 修复轮 2（M8）：起流后先等到 nFrames >= 3——方案 features 已下发 AcquisitionFrameRate:30
    // （终审 I3 改的那份，见上面 featJson），open() 步骤③会把它下发给假相机，实际按 30 fps 出帧，正常几十
    // 毫秒内就能等到；3 s 上限只是防慢机器，不是预期耗时
    REQUIRE(waitUntilTrue([&] {
        const RuntimeStats st = assembler.collectStats();
        return !st.cameras.isEmpty() && st.cameras[0].nFrames >= 3;
    }, 3000));

    ICamera* pCamRaw = assembler.camera(QStringLiteral("Cam1"));
    REQUIRE(pCamRaw != nullptr);
    PluginCamera* pPlugin = dynamic_cast<PluginCamera*>(pCamRaw);
    REQUIRE(pPlugin != nullptr);

    // 20260905 ZJH FakeCamera.cpp::fakeSetFeature："Disconnect"="1" 让 bConnected 立刻变假、定时器线程立刻
    // 停止产帧（isConnected() 与 checkOne() 判据都直接读这个标志，不用等静默上限）
    QString strFeatErr;
    REQUIRE(pPlugin->setFeature(QStringLiteral("Disconnect"), QStringLiteral("1"), &strFeatErr));

    // 20260905 ZJH isConnected() 已经立刻变假，监视器最多 500 ms 一次巡检就该判掉线；3 s 上限留够余量
    REQUIRE(waitUntilTrue([&] {
        const RuntimeStats st = assembler.collectStats();
        return !st.cameras.isEmpty() && st.cameras[0].strState == QStringLiteral("Reconnecting");
    }, 3000));

    // 20260905 ZJH S2-b 终审修复波（I3）：断开期间扰动 AcquisitionFrameRate——改成与方案值（30）不同的 5，
    // 验证下面重连成功后这个特征被 PluginCamera::open() 步骤③重新下发覆盖回方案值，而不是停留在这次扰动值。
    // fakeSetFeature 不检查 bConnected（设置永远成功，只有产帧/softTrigger 才看连接状态），此刻相机已经
    // Reconnecting，调用不会因为"未连接"被拒绝
    QString strPerturbErr;
    REQUIRE(pPlugin->setFeature(QStringLiteral("AcquisitionFrameRate"), QStringLiteral("5"), &strPerturbErr));

    // 20260905 ZJH Reconnect="1" 让假插件立刻 bConnected=true（brief 称"双保险"：真正的恢复由监视器退避到点后
    // 自动调 fnRestart→restartCamera()→close/open 驱动，fakeOpen() 也会把 bConnected 置真，即使不手动调这行
    // 也会恢复；这一步只是加速+顺带覆盖 setFeature("Reconnect",...) 分支）
    REQUIRE(pPlugin->setFeature(QStringLiteral("Reconnect"), QStringLiteral("1"), &strFeatErr));

    // 20260905 ZJH CameraSupervisor::checkOne() 在 Reconnecting 状态下只认退避时钟（见 .cpp 类注释：不会因为
    // isConnected() 提前翻真就跳过重启直接判 Connected），首次退避 1 s + 巡检间隔 500 ms + 重启耗时；12 s 上限
    // 留够余量。S2-b 终审修复波 C1 之后 collectStats() 的 strState 已经不再现查 isConnected()，只读监视器落盘的
    // rt.strState（见 SolutionAssembler.cpp collectStats() 实现），strState=="Connected" 因而不会再提前出现；
    // 这里仍然同时看 nReconnects>=1，是为了确认这次翻转确实来自一次真正走完的 fnRestart（而不是"从来没断过"
    // 这种平凡情形——初始 Connected 时 nReconnects 恒为 0，二者合取排除了这种误判）
    quint64 nFramesAtRecover = 0;
    REQUIRE(waitUntilTrue([&] {
        const RuntimeStats st = assembler.collectStats();
        if (!st.cameras.isEmpty() && st.cameras[0].strState == QStringLiteral("Connected") && st.cameras[0].nReconnects >= 1) {
            nFramesAtRecover = st.cameras[0].nFrames;
            return true;
        }
        return false;
    }, 12000));

    // 20260905 ZJH S2-b 终审修复波（I3）：重连后 feature 被重放——close()/open() 重开这台相机时，PluginCamera::
    // open() 步骤③会按 m_spec.mapFeatures（build() 时存的方案原值，重连不改这份 spec）逐条重新下发一遍。
    // Width/Height 用与假相机默认（64×48）不同的方案值 96/72 回读，证明确实是"重放"而不是插件"恰好没变过"；
    // AcquisitionFrameRate 在断开期间被扰动成 5（上面那次 setFeature），这里回读必须是方案值 30，证明重连的
    // close/open 把扰动值覆盖回去了，不是"重连忘了管它，扰动值一直留到现在"
    QVariant vWidth, vHeight, vFps;
    QString strGetErr;
    REQUIRE(pPlugin->getFeature(QStringLiteral("Width"), &vWidth, &strGetErr));
    CHECK(vWidth.toString() == QStringLiteral("96"));
    REQUIRE(pPlugin->getFeature(QStringLiteral("Height"), &vHeight, &strGetErr));
    CHECK(vHeight.toString() == QStringLiteral("72"));
    REQUIRE(pPlugin->getFeature(QStringLiteral("AcquisitionFrameRate"), &vFps, &strGetErr));
    CHECK(vFps.toString() == QStringLiteral("30"));

    // 20260905 ZJH 断言帧继续增长：恢复那一刻的帧数存了快照，再等半秒后应该比快照更多——证明 AcquisitionWorker
    // 真的在新一轮 startGrab 后继续产帧，不是状态翻对了但帧其实没动
    QThread::msleep(500);
    // 20260905 ZJH T6 评审 minor：与前面三处 waitUntilTrue lambda 里的 !st.cameras.isEmpty() 守卫保持一致——
    // 这里直接 .cameras[0] 之前先 REQUIRE 非空，避免万一队列结构在这一刻反常清空时的越界访问
    const RuntimeStats stLater = assembler.collectStats();
    REQUIRE_FALSE(stLater.cameras.isEmpty());
    const quint64 nFramesLater = stLater.cameras[0].nFrames;
    CHECK(nFramesLater > nFramesAtRecover);

    assembler.stopAll();

    REQUIRE(vecStates.size() >= 2);
    CHECK(vecStates.front() == CameraLink::Reconnecting);
    CHECK(vecStates.back() == CameraLink::Connected);
}

// 20260929 ZJH M9 C5：变异「最近出帧不走接口」活下来照出的缺口——上面那条靠 Disconnect 让连接状态转假，整链上从没考过
// 「连着但不出帧」的静默判据（装配层把相机的最近出帧时刻接给监视器的那根线）。直接对插件写 TriggerMode=On：假相机仍连着、
// 定时器停产帧；连续工位的静默上限 max(3 帧周期, 3 s) = 3 s，过了该判掉线并重启，重启按工位把触发改回连续、帧恢复
TEST_CASE("整链集成：连着但不出帧超过静默上限被判掉线，重启后帧恢复") {
    REQUIRE(HalconEngine::init(nullptr));
    CameraPluginHost camHost;
    REQUIRE(camHost.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")) >= 1);
    REQUIRE(camHost.brands().contains(QStringLiteral("Fake")));
    SolutionAssembler assembler(templateRegistry(), &camHost);
    Solution solution = Solution::makeEmpty(QStringLiteral("静默判据集成方案"));
    QJsonObject featJson;
    featJson.insert(QStringLiteral("AcquisitionFrameRate"), 30);
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    camJson.insert(QStringLiteral("features"), featJson);
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    solution.stations.push_back(makeStation(QStringLiteral("工位1"), QStringLiteral("Cam1")));
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    REQUIRE(assembler.startAll(&strErr));
    REQUIRE(waitUntilTrue([&] {
        const RuntimeStats st = assembler.collectStats();
        return !st.cameras.isEmpty() && st.cameras[0].nFrames >= 3;
    }, 3000));
    PluginCamera* pPlugin = dynamic_cast<PluginCamera*>(assembler.camera(QStringLiteral("Cam1")));
    REQUIRE(pPlugin != nullptr);
    REQUIRE(pPlugin->setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr));   // 连着、不出帧
    CHECK(pPlugin->isConnected());
    // 静默 3 s + 巡检 500 ms 判掉线；首次退避 1 s + 重启；12 s 上限留余量
    REQUIRE(waitUntilTrue([&] {
        const RuntimeStats st = assembler.collectStats();
        return !st.cameras.isEmpty() && st.cameras[0].nReconnects >= 1 && st.cameras[0].strState == QStringLiteral("Connected");
    }, 12000));
    const quint64 nAt = assembler.collectStats().cameras[0].nFrames;
    CHECK(waitUntilTrue([&] { return assembler.collectStats().cameras[0].nFrames >= nAt + 3; }, 3000));   // 重启按工位把触发改回连续
    assembler.stopAll();
}
