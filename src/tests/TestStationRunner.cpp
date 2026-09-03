// 20260903 ZJH 工位线程：连续模式取帧跑流程并发布、热更新下一轮生效、软触发一次一条与超时记录、停止与统计
#include <doctest/doctest.h>
#include "FrameBuilder.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "StationRunner.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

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

StationDef templateStation(const QString& strName, TriggerMode mode) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位1", "cameras": ["Sim1"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strName;
    def.trigger = mode;
    return def;
}

struct Collector {
    QMutex mutex;
    std::vector<RunRecord> vec;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            RunRecord copy = r;
            copy.pFrame.reset();   // 20260903 ZJH 记录持帧：测试囤记录会把相机池占空，存之前放掉帧，显示包留着
            QMutexLocker l(&mutex);
            vec.push_back(std::move(copy));
        };
    }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    // 20260903 ZJH 终审 M9：不提供 last()。停机时在途的那一帧会被协作中止（Aborted、耗时不足），最后一条记录
    // 天生不稳定，Ruling 6/8 已经把两处断言都改成读固定下标；把这个取法留在工具类里只会等着下一个用例误用
    RunRecord at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
};

bool waitCount(Collector& c, size_t n, int nMaxMs) {
    for (int i = 0; i < nMaxMs / 10; ++i) { if (c.count() >= n) return true; QThread::msleep(10); }
    return c.count() >= n;
}

struct CamFeed {   // 20260903 ZJH 把模拟相机的帧灌进工位队列
    SimCamera cam;
    explicit CamFeed(double dFps, bool bTrigger) : cam([&] { SimCameraConfig c; c.strName = "Sim1"; c.nWidth = 64; c.nHeight = 48; c.dFps = dFps; c.nPoolBlocks = 8; return c; }()) {
        QString strErr;
        REQUIRE(cam.open("Sim1", &strErr));
        if (bTrigger) REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    }
    void feed(StationRunner& runner) {
        QString strErr;
        REQUIRE(cam.startGrab([this, &runner](const RawFrame& raw) {
            FramePtr p = buildFrame(raw, cam.pool(), "Sim1", TriggerSource::Continuous, nullptr);
            if (p) runner.queue().push(std::move(p));
        }, &strErr));
    }
};

}

TEST_CASE("StationRunner: 连续模式取帧跑流程并发布记录") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位A", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    CHECK_FALSE(runner.start(&strErr));                                     // 已在跑
    CamFeed feed(100.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 10, 3000));
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    CHECK_FALSE(runner.isRunning());
    const RunRecord r0 = col.at(0), r1 = col.at(1);
    CHECK(r0.strStation == "工位A");
    CHECK(r0.bHasFrame);
    CHECK(r1.nRunSeq == r0.nRunSeq + 1);
    CHECK(r1.nFrameId > r0.nFrameId);
    CHECK(r0.report.bOk);
    REQUIRE(r0.report.nodes.size() == 1);
    CHECK(r0.report.nodes[0].strName == "模板");
    CHECK(r0.queueStats.nPushed >= 1);
    CHECK(r0.nDoneTsUs >= r0.nFrameTsUs);
    const StationStats st = runner.stats();
    CHECK(st.nRuns == col.count());
    CHECK(st.nOk == st.nRuns);
    CHECK(st.nAvgUs >= 0);
}

TEST_CASE("StationRunner: 热更新下一轮生效并回显修正，未知键拒绝") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位B", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE(runner.start(&strErr));
    QStringList fixes;
    REQUIRE(runner.setParam("模板", "delayMs", 5000, &strErr, &fixes));   // 越界：钳到 1000 并回显
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0] == "delayMs: 5000 -> 1000");
    CHECK_FALSE(runner.setParam("模板", "nope", 1, &strErr));
    CHECK(strErr.contains("没有参数"));
    CHECK_FALSE(runner.setParam("没有", "delayMs", 1, &strErr));
    REQUIRE(runner.setParam("模板", "delayMs", 30, &strErr, &fixes));     // 生效值 30 ms
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 5, 3000));
    feed.cam.stopGrab();
    runner.stop();
    // 20260903 ZJH 读第 5 条而不是最后一条：stop() 置停止标志后，在途的那一帧会被算子协作中止（Aborted，耗时不足 30 ms）
    // 并作为末条发布；waitCount 等到 5 条时这 5 条都已完整跑完，且待应用参数在首轮开跑前就已生效
    const RunRecord fifth = col.at(4);
    CHECK(fifth.bHasFrame);
    REQUIRE(fifth.report.nodes.size() == 1);
    CHECK(fifth.report.nodes[0].status == ToolStatus::Ok);
    CHECK(fifth.report.nodes[0].nUs >= 30000);                             // 新参数已生效
}

TEST_CASE("StationRunner: 软触发模式每次触发一条记录，超时发布无帧记录") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位C", TriggerMode::Software), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    CamFeed feed(100.0, true);                                              // 相机触发模式：只在软触发时产帧
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    feed.feed(runner);
    QThread::msleep(150);
    CHECK(col.count() == 0);                                                // 没触发就没有记录
    for (int i = 0; i < 3; ++i) {
        REQUIRE(runner.softTrigger());
        REQUIRE(waitCount(col, static_cast<size_t>(i + 1), 1000));
    }
    CHECK(col.count() == 3);
    CHECK(col.at(2).bHasFrame);
    runner.setTriggerFn([] { return true; });                               // 20260903 ZJH 触发「成功」但相机不给帧 → 超时
    REQUIRE(runner.softTrigger());
    CHECK_FALSE(runner.softTrigger());                                      // 等帧期间不叠加
    REQUIRE(waitCount(col, 4, 1500));
    const RunRecord t = col.at(3);
    CHECK_FALSE(t.bHasFrame);
    CHECK_FALSE(t.report.bOk);
    CHECK_FALSE(t.pFrame);
    CHECK_FALSE(t.pDisplay);
    CHECK_FALSE(t.bOk);
    CHECK(runner.stats().nTimeouts == 1);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    CHECK_FALSE(runner.softTrigger());                                      // 停了就拒绝
}

TEST_CASE("StationRunner: 非 Software 模式拒绝软触发；无效流程 start 失败；重启可行") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位D", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    CHECK_FALSE(runner.softTrigger());
    REQUIRE(runner.start(&strErr));
    CHECK_FALSE(runner.softTrigger());
    REQUIRE(runner.setParam("模板", "delayMs", 30, &strErr));                // 20260903 ZJH Ruling 8：热更新值要能扛过 stop()+start() 重启
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    const size_t nCountAtRestart = col.count();                             // 20260903 ZJH 重启前已发布的记录数：重启后第一条记录的下标
    REQUIRE(runner.start(&strErr));                                         // 20260903 ZJH 宿主一次性，但工位可重启（每次新建宿主）
    CHECK(runner.isRunning());
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, nCountAtRestart + 2, 3000));                     // 20260903 ZJH 重启后至少收到 2 条，避免只等到马上要被 stop() 打断的那条
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    // 20260903 ZJH 取重启后第一条而非最后一条（同 126 行注释的教训）：stop() 可能把在途帧协作中止成 Aborted、耗时不足 30 ms
    const RunRecord firstAfterRestart = col.at(nCountAtRestart);
    CHECK(firstAfterRestart.bHasFrame);
    REQUIRE(firstAfterRestart.report.nodes.size() == 1);
    CHECK(firstAfterRestart.report.nodes[0].status == ToolStatus::Ok);
    CHECK(firstAfterRestart.report.nodes[0].nUs >= 30000);                  // 20260903 ZJH Ruling 8：重启前设的 delayMs=30 在重启后依然生效
    StationDef bad = templateStation("工位E", TriggerMode::Continuous);
    bad.flow.nodes[0].strType = "Nope";
    StationRunner badRunner(bad, templateRegistry(), 1);
    CHECK_FALSE(badRunner.start(&strErr));
    CHECK(strErr.contains("未登记"));
    CHECK_FALSE(badRunner.isRunning());
    // 20260903 ZJH 终审 I5：心跳周期是工位级可选键。JSON 里没写就用默认 2000 ms（老方案文件语义不变），
    // 写了就要能往返；低于 100 ms 直接拒绝而不是钳位——喂狗间隔等于一轮流程耗时，比 100 ms 还短的期望周期
    // 在真实工位上一定是配错的，悄悄改成用户没写过的数字只会让「工位一直红着」变成查不出来的悬案
    StationDef beat = templateStation("工位F", TriggerMode::Continuous);
    CHECK(beat.nHeartbeatMs == 2000);
    beat.nHeartbeatMs = 4000;
    StationDef beatBack;
    REQUIRE(beatBack.fromJson(beat.toJson(), &strErr));
    CHECK(beatBack.nHeartbeatMs == 4000);
    QJsonObject oTooFast = beat.toJson();
    oTooFast.insert("heartbeatMs", 50);
    StationDef rejected;
    CHECK_FALSE(rejected.fromJson(oTooFast, &strErr));
    CHECK(strErr.contains("heartbeatMs"));
}

TEST_CASE("StationRunner: budgetMs 节拍预算超时，算子在长循环里看 deadlinePassed 返回 Timeout") {
    REQUIRE(HalconEngine::init(nullptr));
    StationDef def = templateStation("工位F", TriggerMode::Continuous);
    def.nBudgetMs = 20;                                                     // 20260903 ZJH 20 ms 预算
    def.flow.nodes[0].params.set("delayMs", 60);                            // 算子要睡 60 ms，必超
    StationRunner runner(def, templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 3, 3000));
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    const RunRecord first = col.at(0);                                      // 20260903 ZJH 读第一条，不读最后一条（Ruling 6 的教训）
    REQUIRE(first.report.nodes.size() == 1);
    CHECK(first.report.nodes[0].status == ToolStatus::Timeout);
    CHECK(first.report.nodes[0].nUs >= 15000);                              // 至少跑到了预算附近
    CHECK(first.report.nodes[0].nUs < 55000);                               // 没睡满 60 ms：在循环里提前退出
    CHECK_FALSE(first.report.bOk);
    CHECK(runner.stats().nNotOk >= 1);
    // 20260903 ZJH JSON 往返：budgetMs 写出、读回、缺省 0、负数拒绝
    QJsonObject o = def.toJson();
    CHECK(o.value("budgetMs").toInt() == 20);
    StationDef back;
    REQUIRE(back.fromJson(o, &strErr));
    CHECK(back.nBudgetMs == 20);
    o.remove("budgetMs");
    REQUIRE(back.fromJson(o, &strErr));
    CHECK(back.nBudgetMs == 0);
    o.insert("budgetMs", -5);
    CHECK_FALSE(back.fromJson(o, &strErr));
    CHECK(strErr.contains("budgetMs"));
}

TEST_CASE("StationRunner: 记录持帧与显示包——节点状态、检查项、叠加、工位结果") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位G", TriggerMode::Continuous), templateRegistry(), 1);
    // 20260903 ZJH 这里的 Collector 不放帧：专门验证 pFrame 真的到了发布方且持住像素
    struct HoldingCollector { QMutex mutex; std::vector<RunRecord> vec; size_t count() { QMutexLocker l(&mutex); return vec.size(); } } hold;
    runner.setPublisher([&hold](const RunRecord& r) { QMutexLocker l(&hold.mutex); if (hold.vec.size() < 2) hold.vec.push_back(r); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    CamFeed feed(50.0, false);
    feed.feed(runner);
    for (int i = 0; i < 300 && hold.count() < 2; ++i) QThread::msleep(10);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    REQUIRE(hold.count() == 2);
    const RunRecord rec = hold.vec[0];
    REQUIRE(rec.pFrame);
    CHECK(rec.pFrame->hoImage.Width() == 64);                      // 帧持池，相机停了像素仍在
    REQUIRE(rec.pDisplay);
    REQUIRE(rec.pDisplay->nodes.size() == 1);
    CHECK(rec.pDisplay->nodes[0].strNode == "模板");
    CHECK(rec.pDisplay->nodes[0].status == ToolStatus::Ok);
    CHECK(rec.pDisplay->nodes[0].nUs >= 0);
    REQUIRE(rec.pDisplay->items.size() == 1);                      // 模板算子写一条「耗时」检查项
    CHECK(rec.pDisplay->items[0].strNode == "模板");
    CHECK(rec.pDisplay->items[0].strName == "耗时");
    CHECK(rec.pDisplay->items[0].bOk);
    REQUIRE(rec.pDisplay->overlays.size() == 1);                   // 一条文字图元
    CHECK(rec.pDisplay->overlays[0].strNode == "模板");
    CHECK(rec.pDisplay->overlays[0].kind == quartz::abi::OverlayKind::Text);
    CHECK(rec.pDisplay->bOk);
    CHECK(rec.bOk);
    CHECK(runner.stats().nPass >= 1);
    // 20260903 ZJH 没有判定节点时工位结果 = 各节点 ok 的 AND：让模板失败，ok 变 false
    StationDef defFail = templateStation("工位H", TriggerMode::Continuous);
    defFail.flow.nodes[0].params.set("simulateFail", true);
    StationRunner runnerFail(defFail, templateRegistry(), 1);
    Collector col;
    runnerFail.setPublisher(col.publisher());
    REQUIRE(runnerFail.start(&strErr));
    CamFeed feed2(50.0, false);
    feed2.feed(runnerFail);
    REQUIRE(waitCount(col, 2, 3000));
    feed2.cam.stopGrab();
    CHECK(runnerFail.stop() == quartz::foundation::StopResult::Clean);
    const RunRecord bad = col.at(0);
    REQUIRE(bad.pDisplay);
    CHECK_FALSE(bad.bOk);
    CHECK(bad.pDisplay->nodes[0].status == ToolStatus::Failed);
    CHECK(runnerFail.stats().nPass == 0);
}
