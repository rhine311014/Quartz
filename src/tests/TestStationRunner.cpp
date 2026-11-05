// 20260903 ZJH 工位线程：连续模式取帧跑流程并发布、热更新下一轮生效、软触发一次一条与超时记录、停止与统计
#include <doctest/doctest.h>
#include "FrameBuilder.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "StationRunner.h"
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T2：开放标记写进节点
#include "CheckItemRows.h"   // 20260914 ZJH M0-T2（U-07）：验收要断言失败原因真的到得了检查项表那一层
#include "LocalRunHint.h"    // 20260914 ZJH M0-T2（U-07）：以及试跑提示行那一层
#include "Clock.h"           // 20261029 ZJH 全仓审核 A2-1/3/4：nowUs（造帧时刻、造「上膛之前」的陈帧）
#include <QCoreApplication>
#include <QElapsedTimer>     // 20261029 ZJH 全仓审核：按条件等（waitUntil）
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <atomic>            // 20261029 ZJH 全仓审核：触发函数 / 发布回调里跨线程读写的标志
#include <functional>        // 20261029 ZJH 全仓审核：waitUntil 的条件
#include <string>            // 20261029 ZJH 全仓审核：INFO 打触发模式名（const char* 会打成地址）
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
    // 20260903 ZJH 取重启后第一条而非最后一条（同「热更新下一轮生效」用例里读第 5 条那段注释的教训）：stop() 可能把在途帧协作中止成 Aborted、耗时不足 30 ms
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
    CHECK(rec.pDisplay->nodes[0].bOk);                             // 20260904 ZJH 终审 I3：节点自己的判定位，RailBar 要靠它分「NG」与「合格」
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
    CHECK_FALSE(bad.pDisplay->nodes[0].bOk);                       // 20260904 ZJH 终审 I3：状态 Failed 的节点，bOk 必须也是假
    CHECK(runnerFail.stats().nPass == 0);

    // 20260914 ZJH M0-T2（缺口存档 U-07）验收：算子写进 ctx.strError 的那句话，必须**穿过整条产线路径**
    // 到达界面。这条断言摆在这里而不是 TestDisplayPack 里，是因为那边测的是 buildDisplayPack 这一个函数，
    // 而这里跑的是真的 StationRunner——算子 → NodeReport::strErr → buildDisplayPack → NodeBrief::strError
    // 整条链一节都没跳过。U-07 这个缺口的本体正是链子中间断了一节（打包时没抄），单测单个函数抓不住它
    CHECK(bad.pDisplay->nodes[0].strError == QStringLiteral("模拟失败（simulateFail=true）"));

    // 20260914 ZJH 再往下走一格，验三处消费里可被无界面测到的两处（第三处是节点卡 tooltip，需要
    // QGuiApplication 才能构造 NodeItem，见 TestNodeItemHitZone.cpp 头注对同一处权衡的记录）。
    // 用**真跑出来的**这份 nodes 当输入，而不是手搓一个 NodeBrief——手搓的话就绕开了上面那条链
    SUBCASE("失败原因到得了检查项表与试跑提示行") {
        // ① 检查项表：失败节点接在检查项之后成一行，节点名与原因合并进第 1 列
        QVector<quartz::ui::NodeError> vecErrors;
        for (const auto& nb : bad.pDisplay->nodes) {
            if (!nb.strError.isEmpty()) vecErrors.push_back({nb.strNode, nb.strError});
        }
        REQUIRE(vecErrors.size() == 1);
        const auto rows = quartz::ui::nodeErrorRows(vecErrors, QString(), 1);
        REQUIRE(rows.size() == 1);
        CHECK(rows[0].strName.contains(QStringLiteral("模拟失败")));
        CHECK(rows[0].strVerdict == QStringLiteral("失败"));

        // ② 试跑提示行：firstAbnormalText 报的「名字：原因」用的就是同一句话。这里 report 留空，
        // 同时也再钉一次"提示行不再依赖 RunReport"（产线路径上本来就没有报告）
        const QString strBad = quartz::ui::firstAbnormalText(bad.pDisplay->nodes);
        CHECK(strBad == QStringLiteral("模板：模拟失败（simulateFail=true）"));
    }
}

// 20260904 ZJH 终审 I1 回归：有判定节点时，工位结果原来只看判定的 ok，把 bAll（故障维度）整个丢掉。
// 判定算子扫的是**它跑那一刻**结果表里的 `节点.ok` 键，所以排在判定后面的节点它一个也看不见——
// 本用例就把一个必然 Failed 的模板节点排在判定之后（靠一条边钉死拓扑序），旧实现会得出「工位合格」，
// 一个真故障被读成合格，正是 spec §2 原则 3 的红线。新口径 !bAborted && bAll && 判定ok 必须判不合格
TEST_CASE("StationRunner: 有判定节点时，判定之后的节点故障仍要让工位判不合格") {
    REQUIRE(HalconEngine::init(nullptr));
    StationDef def;
    QString strErr;
    // 20260904 ZJH 边「判定 → 后置模板」只用来钉死执行顺序（Kahn 同层按名字排序太隐晦，显式一条边一目了然）；
    // 判定的 useNodes 留空 = 扫表里所有已跑节点的 ok，它跑的时候表里只有它自己 → 判定通过。
    // 后置模板 simulateFail 必 Failed：它写过 ok=false，但判定早跑完了，看不见
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位J", "cameras": ["Sim1"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {
            "nodes": [{"name": "判定", "type": "Judge", "params": {}},
                      {"name": "后置模板", "type": "Template", "params": {"simulateFail": true}}],
            "edges": [{"from": "判定", "to": "后置模板"}]
        }
    })").object(), &strErr));
    StationRunner runner(def, templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    CamFeed feed(50.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 2, 3000));
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    const RunRecord r = col.at(0);
    REQUIRE(r.pDisplay);
    REQUIRE(r.pDisplay->nodes.size() == 2);
    CHECK(r.pDisplay->nodes[0].strNode == "判定");
    CHECK(r.pDisplay->nodes[0].status == ToolStatus::Ok);
    CHECK(r.pDisplay->nodes[0].bOk);                               // 判定自己确实判「通过」——它扫表时故障节点还没跑
    CHECK(r.pDisplay->nodes[1].strNode == "后置模板");
    CHECK(r.pDisplay->nodes[1].status == ToolStatus::Failed);
    CHECK_FALSE(r.pDisplay->nodes[1].bOk);
    CHECK_FALSE(r.bOk);                                            // 20260904 ZJH 关键断言：旧实现这里是 true
    CHECK_FALSE(r.pDisplay->bOk);
    CHECK(runner.stats().nPass == 0);                              // pass 统计走同一口径，不能把故障计成通过
}

// 20260909 ZJH 用户实测：图像源改成单张图片后，实时预览仍显示相机帧（模拟相机回放的刹车盘），算子实际吃的文件图没送到显示，
// 被误以为「运行还是用旧图」。实时记录发布的 pFrame 在文件/文件夹来源下改为算子实际看到的图（保留相机帧的元数据与
// pKeepAlive）；相机来源不变
TEST_CASE("StationRunner: 文件来源时发布的显示帧是算子看到的文件图，相机来源仍是相机帧") {
    REQUIRE(HalconEngine::init(nullptr));
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位F", "cameras": ["Sim1"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "图像源", "type": "ImageSource", "params": {"source": "file", "imageFile": "${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png"}}], "edges": []}
    })").object(), &strErr));
    StationRunner runner(def, templateRegistry(), 1);
    struct FrameProbe { QMutex m; std::vector<std::pair<int, quint64>> vec; } probe;   // (显示帧宽, 帧号)
    runner.setPublisher([&probe](const RunRecord& r) {
        int nW = r.pFrame ? static_cast<int>(r.pFrame->hoImage.Width()) : -1;
        QMutexLocker l(&probe.m);
        probe.vec.emplace_back(nW, r.nFrameId);
    });
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    CamFeed feed(100.0, false);   // 相机帧 64x48
    feed.feed(runner);
    for (int i = 0; i < 300 && [&] { QMutexLocker l(&probe.m); return probe.vec.size() < 3; }(); ++i) QThread::msleep(10);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    QMutexLocker l(&probe.m);
    REQUIRE(probe.vec.size() >= 3);
    CHECK(probe.vec[0].first > 64);   // 文件图（640 宽），不是 64 宽的相机帧
    CHECK(probe.vec[0].second >= 1);  // 元数据仍来自相机帧（帧号递增）
    // 对照：相机来源不变——用本文件既有的 Template 流程（不带图像源）之外，再起一个 camera 来源的工位
    StationDef defCam = def; defCam.strName = QStringLiteral("工位C");
    defCam.flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("camera"));
    StationRunner runnerCam(defCam, templateRegistry(), 1);
    struct FrameProbe2 { QMutex m; std::vector<int> vec; } probeCam;
    runnerCam.setPublisher([&probeCam](const RunRecord& r) { int nW = r.pFrame ? static_cast<int>(r.pFrame->hoImage.Width()) : -1; QMutexLocker l2(&probeCam.m); probeCam.vec.push_back(nW); });
    REQUIRE_MESSAGE(runnerCam.start(&strErr), strErr.toStdString());
    CamFeed feedCam(100.0, false);
    feedCam.feed(runnerCam);
    for (int i = 0; i < 300 && [&] { QMutexLocker l2(&probeCam.m); return probeCam.vec.size() < 2; }(); ++i) QThread::msleep(10);
    feedCam.cam.stopGrab();
    CHECK(runnerCam.stop() == quartz::foundation::StopResult::Clean);
    QMutexLocker l2(&probeCam.m);
    REQUIRE(probeCam.vec.size() >= 2);
    CHECK(probeCam.vec[0] == 64);
}

// 20260913 ZJH HC1-T3：工位统计要出分位数（HC1 设计 §3.1）。判据不是「字段非零」，而是
// **三个分位数彼此有序且都不超过最大值**——这一条能抓住把 p95/p99 取反、或者把分位数误写成
// 均值的实现错误；再加一条「最大值不小于最后一轮耗时」，抓 max 没更新那类错
TEST_CASE("StationRunner: 统计出 P50/P95/P99 与最大值，且彼此有序") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位P", TriggerMode::Continuous), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    CamFeed feed(200.0, false);
    feed.feed(runner);
    REQUIRE(waitCount(col, 30, 5000));   // 30 轮足够让分位数有意义
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);

    const StationStats st = runner.stats();
    REQUIRE(st.nRuns >= 30);
    CHECK(st.nP50Us > 0);
    CHECK(st.nP50Us <= st.nP95Us);
    CHECK(st.nP95Us <= st.nP99Us);
    CHECK(st.nP99Us <= st.nMaxUs);
    CHECK(st.nMaxUs >= st.nLastUs);
    // 20260913 ZJH 分位数与计数量必须来自同一段临界区（同源快照）：跑完之后再取一次，
    // 工位已经停了，两次取到的数必须逐字相同——不同就说明有人在锁外读了直方图
    const StationStats st2 = runner.stats();
    CHECK(st2.nRuns == st.nRuns);
    CHECK(st2.nP99Us == st.nP99Us);
    CHECK(st2.nMaxUs == st.nMaxUs);
}

TEST_CASE("M9 C6b IO 触发工位同软触发：没触发不取帧、触发一次一条、超时发布无帧记录") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(templateStation("工位IO", TriggerMode::Io), templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    CamFeed feed(100.0, true);                                              // 相机触发模式：只在软触发时产帧
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    feed.feed(runner);
    QThread::msleep(150);
    CHECK(col.count() == 0);                                                // 没触发就没有记录
    REQUIRE(runner.softTrigger());                                          // IO 输入沿到了：装配层就是调这一下
    REQUIRE(waitCount(col, 1, 1000));
    CHECK(col.at(0).bHasFrame);
    runner.setTriggerFn([] { return true; });                               // 触发「成功」但相机不给帧 → 超时
    REQUIRE(runner.softTrigger());
    REQUIRE(waitCount(col, 2, 1500));
    CHECK_FALSE(col.at(1).bHasFrame);
    CHECK(runner.stats().nTimeouts == 1);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

// 20261015 ZJH Q13c-T2（设计 R7）：运行器构造时从工位流程读出开放结果清单；每轮把值抄进记录；热换下一轮生效；超时记录带整份清单、标志全 0
TEST_CASE("Q13c-T2 StationRunner: exposed results are read from the flow, copied into each record, swapped live, and listed as not computed on timeouts") {
    REQUIRE(HalconEngine::init(nullptr));
    StationDef def = templateStation("工位X", TriggerMode::Software);
    ExposeItem itWidth;   // 20261015 ZJH 模板算子的输出 width（模拟相机 64 宽）
    itWidth.eKind = ExposeKind::Result;
    itWidth.strRef = QStringLiteral("width");
    itWidth.strName = QStringLiteral("宽度");
    itWidth.eType = ExposeType::DInt;
    ExposeItem itOk = itWidth;   // 20261015 ZJH 模板算子的输出 ok
    itOk.strRef = QStringLiteral("ok");
    itOk.strName = QStringLiteral("通过");
    itOk.eType = ExposeType::Bool;
    ExposeItem itParam = itWidth;   // 20261015 ZJH 开放参数不进抄值清单
    itParam.eKind = ExposeKind::Param;
    itParam.strRef = QStringLiteral("delayMs");
    itParam.strName = QStringLiteral("延时");
    ExposeItem itGhost = itWidth;   // 20261015 ZJH Q13c 变异 R07：模板算子没有的输出字段（手改文件、算子升级去掉了）——构造时也按流程筛掉
    itGhost.strRef = QStringLiteral("没有这个字段");
    itGhost.strName = QStringLiteral("幽灵");
    itGhost.nSlot = 5;
    writeNodeExposes(def.flow.nodes[0], {itWidth, itOk, itParam, itGhost});
    StationRunner runner(def, templateRegistry(), 1);
    const QVector<ExposeItem> vecList = runner.exposedResults();   // 20261015 ZJH 构造时读出：只有两项结果（参数与抄不到的不在）
    REQUIRE(vecList.size() == 2);
    CHECK(vecList[0].strName == QStringLiteral("宽度"));
    CHECK(vecList[0].strStation == QStringLiteral("工位X"));
    CHECK(vecList[0].strNode == QStringLiteral("模板"));
    Collector col;
    runner.setPublisher(col.publisher());
    CamFeed feed(100.0, true);
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    feed.feed(runner);
    REQUIRE(runner.softTrigger());
    REQUIRE(waitCount(col, 1, 1500));
    const RunRecord r0 = col.at(0);
    REQUIRE(r0.vecExposed.size() == 2);
    CHECK(r0.vecExposed[0].strName == QStringLiteral("宽度"));
    CHECK(r0.vecExposed[0].value.toInt() == 64);
    CHECK(r0.vecExposed[0].nFlags == (exposeflag::kValid | exposeflag::kComputed));
    CHECK(r0.vecExposed[1].value.toBool());
    ExposeItem itStray = itOk;          // 20261015 ZJH Q13c 评审 A-Q1：运行器流程里没有的节点（改了名、重装还没做完）——热换时筛掉
    itStray.strNode = QStringLiteral("不在");
    runner.setExposedResults({itStray});
    CHECK(runner.exposedResults().isEmpty());
    itOk.strNode = QStringLiteral("模板");   // 20261015 ZJH 从方案来的清单总带着节点
    runner.setExposedResults({itOk});   // 20261015 ZJH 热换：下一轮只抄一项
    REQUIRE(runner.softTrigger());
    REQUIRE(waitCount(col, 2, 1500));
    const RunRecord r1 = col.at(1);
    REQUIRE(r1.vecExposed.size() == 1);
    CHECK(r1.vecExposed[0].strName == QStringLiteral("通过"));
    runner.setTriggerFn([] { return true; });   // 20261015 ZJH 触发「成功」但相机不给帧 → 超时
    REQUIRE(runner.softTrigger());
    REQUIRE(waitCount(col, 3, 1500));
    const RunRecord t = col.at(2);
    CHECK_FALSE(t.bHasFrame);
    REQUIRE(t.vecExposed.size() == 1);                  // 20261015 ZJH 超时记录照样列出清单
    CHECK(t.vecExposed[0].nFlags == 0);                 // 20261015 ZJH 本轮没算
    CHECK_FALSE(t.vecExposed[0].value.isValid());
    runner.setExposedResults({});   // 20261015 ZJH 清空：不抄
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    REQUIRE(runner.softTrigger());
    REQUIRE(waitCount(col, 4, 1500));
    CHECK(col.at(3).vecExposed.isEmpty());
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

// 20261015 ZJH Q13c 评审 B-M8 / A-Q3：诊断运行也抄（只随回复，不发布）；节点没跑成时它写出的值摘掉「有效」、标 kNodeFailed
TEST_CASE("Q13c review StationRunner: a diagnostic run carries exposed values in its reply without publishing; values of a failed node are not valid") {
    REQUIRE(HalconEngine::init(nullptr));
    StationDef def = templateStation("工位Y", TriggerMode::Software);
    ExposeItem itWidth;   // 20261015 ZJH 模板算子的 width 与 ok
    itWidth.eKind = ExposeKind::Result;
    itWidth.strRef = QStringLiteral("width");
    itWidth.strName = QStringLiteral("宽度");
    itWidth.eType = ExposeType::DInt;
    ExposeItem itOk = itWidth;
    itOk.strRef = QStringLiteral("ok");
    itOk.strName = QStringLiteral("通过");
    itOk.eType = ExposeType::Bool;
    writeNodeExposes(def.flow.nodes[0], {itWidth, itOk});
    StationRunner runner(def, templateRegistry(), 1);
    Collector col;
    runner.setPublisher(col.publisher());
    CamFeed feed(100.0, true);
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    feed.feed(runner);
    QMutex mtx;                   // 20261015 ZJH 回复在工位线程上来
    std::vector<RunRecord> vecReply;
    RunRequest req;
    req.nReqId = 7;
    req.bDiagnostic = true;       // 20261015 ZJH 诊断运行：不发布
    REQUIRE_MESSAGE(runner.requestRun(req, [&](const RunReply& r) { QMutexLocker l(&mtx); vecReply.push_back(r.rec); }, &strErr), strErr.toStdString());
    for (int i = 0; i < 150; ++i) {   // 20261015 ZJH 最多等 1.5 s
        { QMutexLocker l(&mtx); if (!vecReply.empty()) break; }
        QThread::msleep(10);
    }
    {
        QMutexLocker l(&mtx);
        REQUIRE(vecReply.size() == 1);
        REQUIRE(vecReply[0].vecExposed.size() == 2);
        CHECK(vecReply[0].vecExposed[0].value.toInt() == 64);
    }
    QThread::msleep(100);
    CHECK(col.count() == 0);      // 20261015 ZJH 没发布
    // 20261015 ZJH 节点失败：ok 开跑先写了 false、随后失败——值摘掉「有效」、标 kNodeFailed；width 没写：本轮没算
    REQUIRE(runner.setParam(QStringLiteral("模板"), QStringLiteral("simulateFail"), true, &strErr));
    REQUIRE(runner.softTrigger());
    REQUIRE(waitCount(col, 1, 1500));
    const RunRecord r = col.at(0);
    REQUIRE(r.vecExposed.size() == 2);
    CHECK(r.vecExposed[0].nFlags == exposeflag::kNodeFailed);   // 20261015 ZJH 没写出来、节点又没跑成：说「没跑成」比「本轮没算」更有用
    CHECK((r.vecExposed[1].nFlags & exposeflag::kNodeFailed) != 0);
    CHECK((r.vecExposed[1].nFlags & exposeflag::kValid) == 0);
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

// 20261015 ZJH Q13d-T1（设计 R13）：会话覆盖（PLC 迭代参数的落点）——设一次只应用一次、一直生效到清掉；热更新别的键不冲掉；
// 请求的临时参数叠在上面、跑完回到会话值；重启照样带着；键不在 / 越界被钳都拒，什么都不改
TEST_CASE("Q13d-T1 StationRunner: session overrides apply once and stick through hot updates, requests and restarts; out-of-range values are refused") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261015 ZJH 模板算子要 HALCON，先初始化引擎
    StationDef def = templateStation("工位S", TriggerMode::Software);   // 20261015 ZJH 软触发的模板工位定义
    StationRunner runner(def, templateRegistry(), 1);   // 20261015 ZJH 被测工位运行器（1 个工作线程）
    Collector col;   // 20261015 ZJH 收发布出来的运行记录
    runner.setPublisher(col.publisher());   // 20261015 ZJH 每轮记录交给收集器
    CamFeed feed(100.0, true);   // 20261015 ZJH 100 fps、触发模式的模拟相机
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });   // 20261015 ZJH 工位软触发时给模拟相机发一次触发
    const QString strNode = QStringLiteral("模板");   // 20261015 ZJH 模板算子：simulateFail = 真时这一轮判 NG
    QString strErr;   // 20261015 ZJH 各调用的失败原因
    // 20261015 ZJH ① 核不过：键不在、越界（validate 会钳到 1000）都拒，什么都不改
    CHECK_FALSE(runner.setSessionOverrides({RunOverride{strNode, QStringLiteral("没有这个键"), 1}}, &strErr));
    CHECK_FALSE(runner.setSessionOverrides({RunOverride{strNode, QStringLiteral("delayMs"), 5000}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("超出范围")));
    CHECK_FALSE(runner.setSessionOverrides({RunOverride{QStringLiteral("不在"), QStringLiteral("delayMs"), 1}}, &strErr));
    CHECK(runner.sessionOverrides().isEmpty());
    // 20261015 ZJH ② 没在跑时设：start 时应用一次
    REQUIRE(runner.setSessionOverrides({RunOverride{strNode, QStringLiteral("simulateFail"), true}}, &strErr));
    REQUIRE(runner.start(&strErr));   // 20261015 ZJH 启动工位：此时应用会话覆盖
    feed.feed(runner);   // 20261015 ZJH 相机开始取流，帧灌进工位队列
    CHECK(runner.sessionApplyCountForTest() == 1);
    size_t nSeen = 0;   // 20261015 ZJH 已收到的记录条数
    const auto runOnce = [&]() -> bool {   // 20261015 ZJH 软触发一轮、等记录、交回这一轮判没判 OK
        REQUIRE(runner.softTrigger());   // 20261015 ZJH 软触发一次
        REQUIRE(waitCount(col, ++nSeen, 1500));   // 20261015 ZJH 等收集器多一条记录，最多 1.5 s
        return col.at(nSeen - 1).bOk;   // 20261015 ZJH 返回最新这一轮的判定
    };
    for (int i = 0; i < 3; ++i) CHECK_FALSE(runOnce());   // 20261015 ZJH 三轮都按覆盖值跑（NG）
    CHECK(runner.sessionApplyCountForTest() == 1);        // 20261015 ZJH 只应用了一次（不是每轮）
    // 20261015 ZJH ③ 热更新同节点别的键：覆盖还在
    REQUIRE(runner.setParam(strNode, QStringLiteral("delayMs"), 1, &strErr));   // 20261015 ZJH 运行中热改同节点的 delayMs
    CHECK_FALSE(runOnce());   // 20261015 ZJH 仍判 NG：simulateFail 覆盖没被冲掉
    // 20261015 ZJH ④ 请求的临时参数叠在会话之上：这一轮按请求（OK）；跑完回到会话值（NG），不是回到配方值
    RunRequest req;   // 20261015 ZJH 一次带临时参数的运行请求
    req.nReqId = 7;   // 20261015 ZJH 请求号（随便取，回复里对得上即可）
    req.vecOverrides = {RunOverride{strNode, QStringLiteral("simulateFail"), false}};   // 20261015 ZJH 这一轮临时关掉 simulateFail
    std::atomic<bool> bReplied{false};   // 20261015 ZJH 回复到了没有
    std::atomic<bool> bReqOk{false};     // 20261015 ZJH 那一轮判没判 OK
    // 20261015 ZJH 下请求：回复在工位线程里来，所以标志用 atomic
    REQUIRE(runner.requestRun(req, [&bReplied, &bReqOk](const RunReply& r) {
        bReqOk = r.outcome == RunOutcome::Done && r.rec.bOk;   // 20261015 ZJH 跑完了且判 OK 才算
        bReplied = true;   // 20261015 ZJH 标记已回
    }, &strErr));
    for (int i = 0; i < 150 && !bReplied.load(); ++i) QThread::msleep(10);   // 20261015 ZJH 轮询等回复，最多约 1.5 s
    // 20261015 ZJH 这段测：请求那一轮按临时参数判 OK，之后一轮回到会话值判 NG
    REQUIRE(bReplied.load());
    CHECK(bReqOk.load());
    REQUIRE(waitCount(col, ++nSeen, 1500));   // 20261015 ZJH 请求那一轮照常发布
    CHECK_FALSE(runOnce());
    // 20261015 ZJH ⑤ 重启：照样带着（start 时再应用一次）
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    REQUIRE(runner.start(&strErr));   // 20261015 ZJH 再启动
    CHECK(runner.sessionApplyCountForTest() == 2);
    CHECK_FALSE(runOnce());
    // 20261015 ZJH ⑥ 清掉：节点回到镜像值（OK）
    REQUIRE(runner.setSessionOverrides({}, &strErr));   // 20261015 ZJH 空组 = 清掉会话覆盖
    CHECK(runOnce());
    CHECK(runner.sessionOverrides().isEmpty());
    feed.cam.stopGrab();   // 20261015 ZJH 收尾：先停相机取流
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);   // 20261015 ZJH 再停工位，要求干净退出
}
// 20261015 ZJH Q13d 变异 S05 / S06：运行中才设的会话覆盖（新节点）由工位线程应用一次；运行中清掉按镜像恢复（不经重启回放那条路）
TEST_CASE("Q13d review StationRunner: overrides set while running apply to their nodes and clearing them while running restores the recipe value") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261015 ZJH 模板算子要 HALCON
    StationDef def = templateStation("工位S2", TriggerMode::Software);   // 20261015 ZJH 软触发的模板工位
    StationRunner runner(def, templateRegistry(), 1);   // 20261015 ZJH 被测
    Collector col;   // 20261015 ZJH 收记录
    runner.setPublisher(col.publisher());
    CamFeed feed(100.0, true);   // 20261015 ZJH 触发模式的模拟相机
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    const QString strNode = QStringLiteral("模板");   // 20261015 ZJH simulateFail = 真时判 NG
    QString strErr;
    REQUIRE(runner.start(&strErr));   // 20261015 ZJH 起的时候没有会话覆盖
    feed.feed(runner);
    size_t nSeen = 0;   // 20261015 ZJH 已收到几条
    const auto runOnce = [&]() -> bool {   // 20261015 ZJH 软触发一轮，交回判定
        REQUIRE(runner.softTrigger());
        REQUIRE(waitCount(col, ++nSeen, 1500));
        return col.at(nSeen - 1).bOk;
    };
    CHECK(runOnce());   // 20261015 ZJH 配方值：OK
    REQUIRE(runner.setSessionOverrides({RunOverride{strNode, QStringLiteral("simulateFail"), true}}, &strErr));   // 20261015 ZJH 运行中设
    CHECK_FALSE(runOnce());   // 20261015 ZJH S05：新会话的节点要应用（原来只按旧会话的节点应用）
    REQUIRE(runner.setSessionOverrides({}, &strErr));   // 20261015 ZJH 运行中清掉
    CHECK(runOnce());         // 20261015 ZJH S06：按镜像恢复（要记得此刻带着覆盖的是哪些节点）
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

namespace {

// 20261029 ZJH 全仓审核：按条件等（10 ms 看一次），到时限交回最后一次的结论
bool waitUntil(const std::function<bool()>& fnDone, int nMaxMs) {
    QElapsedTimer t;   // 20261029 ZJH 计时
    t.start();         // 20261029 ZJH 从现在算
    while (t.elapsed() < nMaxMs) {   // 20261029 ZJH 时限内反复看
        if (fnDone()) return true;   // 20261029 ZJH 成了
        QThread::msleep(10);         // 20261029 ZJH 让工位线程跑
    }
    return fnDone();   // 20261029 ZJH 到时限再看最后一次
}

// 20261029 ZJH 全仓审核：手造一帧（帧号、时刻由用例指定：陈帧用例要「早于上膛」的帧，按帧号认出记录跑的是哪一帧）
FramePtr auditFrame(quint64 nId, qint64 nTsUs) {
    auto p = std::make_shared<Frame>();            // 20261029 ZJH 新帧
    p->nFrameId = nId;                             // 20261029 ZJH 帧号：记录的 nFrameId 就是它
    p->nTsUs = nTsUs;                              // 20261029 ZJH 到达主机的时刻（陈帧判定看它）
    p->strCamera = QStringLiteral("Sim1");         // 20261029 ZJH 工位的相机名
    p->source = TriggerSource::Software;           // 20261029 ZJH 触发源标签
    p->hoImage.GenImageConst("byte", 64, 48);      // 20261029 ZJH 像素（模板算子要一张图）
    return p;   // 20261029 ZJH 交回
}

// 20261029 ZJH 全仓审核：在已收到的记录里找「带帧、帧号为 nFrameId」的那一条（从 nFrom 起找）；找到写进 *pOut
bool recordOfFrame(Collector& col, quint64 nFrameId, size_t nFrom, RunRecord* pOut) {
    const size_t nCount = col.count();   // 20261029 ZJH 此刻收到几条
    for (size_t i = nFrom; i < nCount; ++i) {   // 20261029 ZJH 逐条看
        const RunRecord r = col.at(i);          // 20261029 ZJH 拷一份
        if (r.bHasFrame && r.nFrameId == nFrameId) {   // 20261029 ZJH 就是这一帧跑出来的
            if (pOut) *pOut = r;   // 20261029 ZJH 交出去
            return true;           // 20261029 ZJH 找到了
        }
    }
    return false;   // 20261029 ZJH 没有
}

}   // namespace

// 20261029 ZJH 全仓审核 A2 第 1 条（严重）：普通上膛（软触发 / IO / 硬触发同步）不判陈帧——上一件超时后才到的帧留在队里，
// 下一件一上膛就把它认领了，从此每件都用上一件的图判、按本件的件号发布，永远慢一帧。
// 另造一帧「上膛之后才进队、但到达时刻早于上膛」的（相机流水线里的旧帧），它也不许被认领（计进陈帧丢弃）
TEST_CASE("Audit A2-1 StationRunner: a plain arm (software, IO, hardware sync) never claims a frame that arrived before it - a late frame of a timed-out part is not run as the next part, and every later part gets its own frame") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261029 ZJH 模板算子要 HALCON
    // 20261029 ZJH 三种「等上膛」的触发方式走同一条路，逐个跑一遍
    for (TriggerMode mode : {TriggerMode::Software, TriggerMode::Io, TriggerMode::HwSync}) {
        INFO("trigger mode = " << std::string(triggerModeName(mode)));   // 20261029 ZJH 失败时点名是哪种触发（转 std::string：const char* 会打成地址）
        StationDef def = templateStation("工位S1", mode);   // 20261029 ZJH 单相机工位
        def.nTriggerTimeoutMs = 200;                        // 20261029 ZJH 等帧超时短：第一件用超时造「迟到帧」
        StationRunner runner(def, templateRegistry(), 1);   // 20261029 ZJH 被测
        Collector col;                                      // 20261029 ZJH 收记录
        runner.setPublisher(col.publisher());               // 20261029 ZJH 接上发布
        std::atomic<bool> bGive{false};                     // 20261029 ZJH 触发时出不出帧（假 = 相机慢、这一件超时）
        std::atomic<quint64> nNextId{1000};                 // 20261029 ZJH 触发出的帧号（每件一个）
        std::atomic<qint64> nStaleTsUs{0};                  // 20261029 ZJH 非 0 = 触发时先推一帧这个时刻的陈帧（流水线里的旧帧）
        runner.setTriggerFn([&runner, &bGive, &nNextId, &nStaleTsUs] {
            const qint64 nStale = nStaleTsUs.exchange(0);   // 20261029 ZJH 只推一次
            if (nStale > 0) runner.queue().push(auditFrame(600, nStale));   // 20261029 ZJH 先进队的是上膛之前到达的旧帧
            if (bGive.load()) runner.queue().push(auditFrame(nNextId.fetch_add(1), quartz::foundation::nowUs()));   // 20261029 ZJH 这一件自己的帧
            return true;   // 20261029 ZJH 触发「成功」
        });
        QString strErr;   // 20261029 ZJH 启动失败的原因
        REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
        // 20261029 ZJH 第 1 件：相机慢，超时出一条无帧记录
        REQUIRE(runner.softTrigger(1));
        REQUIRE(waitCount(col, 1, 3000));
        CHECK_FALSE(col.at(0).bHasFrame);   // 20261029 ZJH 超时记录
        CHECK(col.at(0).nPartNo == 1);      // 20261029 ZJH 带第 1 件的号
        // 20261029 ZJH 第 1 件的帧这时才到：工位没在等，帧留在队里
        REQUIRE(runner.queue().push(auditFrame(500, quartz::foundation::nowUs())));
        QThread::msleep(2);   // 20261029 ZJH 让下一次上膛的时刻明确晚于这一帧
        // 20261029 ZJH 第 2 件：相机正常出帧——跑的必须是它自己的帧（1000），不是第 1 件迟到的那一帧（500）
        bGive.store(true);
        REQUIRE(runner.softTrigger(2));
        REQUIRE(waitCount(col, 2, 3000));
        CHECK(col.at(1).bHasFrame);
        CHECK(col.at(1).nPartNo == 2);
        CHECK(col.at(1).nFrameId == 1000);   // 20261029 ZJH 修复前：500（上一件的图）
        // 20261029 ZJH 第 3 件：不许「永远慢一帧」
        REQUIRE(runner.softTrigger(3));
        REQUIRE(waitCount(col, 3, 3000));
        CHECK(col.at(2).nPartNo == 3);
        CHECK(col.at(2).nFrameId == 1001);   // 20261029 ZJH 修复前：1000（上一件的图）
        // 20261029 ZJH 第 4 件：上膛之后先进队一帧到达时刻早于上膛的（流水线里的旧帧），再来本件的帧——旧帧按陈帧丢掉
        const quint64 nStaleBefore = runner.stats().nStaleDropped;   // 20261029 ZJH 之前的陈帧丢弃数
        nStaleTsUs.store(quartz::foundation::nowUs());               // 20261029 ZJH 旧帧的时刻 = 此刻（早于下面的上膛）
        QThread::msleep(2);                                          // 20261029 ZJH 让上膛时刻明确晚于它
        REQUIRE(runner.softTrigger(4));
        REQUIRE(waitCount(col, 4, 3000));
        CHECK(col.at(3).nPartNo == 4);
        CHECK(col.at(3).nFrameId == 1002);                           // 20261029 ZJH 跑的是本件的帧，不是那一帧旧的（600）
        CHECK(runner.stats().nStaleDropped == nStaleBefore + 1);    // 20261029 ZJH 旧帧计进陈帧丢弃
        QThread::msleep(100);   // 20261029 ZJH 不该再有记录（陈帧没被当成一件跑）
        CHECK(col.count() == 4);
        runner.setTriggerFn(StationRunner::TriggerFn());   // 20261029 ZJH 摘掉捕获了局部变量的触发函数
        CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    }
}

// 20261029 ZJH 全仓审核 A2 第 3 条（严重）：停机时队列里没跑的帧，下次 start 后不论多旧都会被跑并发布
// （新一段运行开头冒出旧件号的结果，IO 结果脉冲 / 按序剔除错位）。原注释说「超龄的由 maxAgeMs 兜底清掉」——pop 不判帧龄，兜底不存在。
// 帧龄上限放到 60 s：不让推帧时的过期清理顶替被测的行为
TEST_CASE("Audit A2-3 StationRunner: frames left in the queue at stop are dropped by the next start (counted as dropped) instead of being run and published") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261029 ZJH 模板算子要 HALCON
    StationDef def = templateStation("工位S3", TriggerMode::Continuous);   // 20261029 ZJH 连续工位：帧到即跑
    def.nQueueMaxAgeMs = 60000;                                             // 20261029 ZJH 帧龄上限放宽（见用例注释）
    def.flow.nodes[0].params.set(QStringLiteral("delayMs"), 1000);         // 20261029 ZJH 第一帧跑得慢：停机时后两帧还在队里
    StationRunner runner(def, templateRegistry(), 1);   // 20261029 ZJH 被测
    Collector col;                                      // 20261029 ZJH 收记录
    runner.setPublisher(col.publisher());               // 20261029 ZJH 接上发布
    std::atomic<int> nNodeStarts{0};                    // 20261029 ZJH 节点开跑次数（看第一帧是不是已经在跑）
    runner.setNodeStartFn([&nNodeStarts](quint64, const QString&) { nNodeStarts.fetch_add(1); });
    QString strErr;   // 20261029 ZJH 失败原因
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(auditFrame(1, quartz::foundation::nowUs())));   // 20261029 ZJH 第一帧：马上被取走、跑得慢
    REQUIRE(runner.queue().push(auditFrame(2, quartz::foundation::nowUs())));   // 20261029 ZJH 第二帧：停机时还在队里
    REQUIRE(runner.queue().push(auditFrame(3, quartz::foundation::nowUs())));   // 20261029 ZJH 第三帧：同上
    REQUIRE(waitUntil([&] { return nNodeStarts.load() >= 1; }, 3000));        // 20261029 ZJH 第一帧在跑了
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);            // 20261029 ZJH 停机：第一帧被协作中止
    CHECK(runner.queue().size() == 2);                                        // 20261029 ZJH 后两帧留在队里
    REQUIRE(runner.setParam("模板", "delayMs", 0, &strErr));                   // 20261029 ZJH 重启后跑快（没在跑：改镜像，start 回放）
    const size_t nAtRestart = col.count();                                    // 20261029 ZJH 重启前已发布几条
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());             // 20261029 ZJH 重启（复用同一个运行器，同装配器的 startAll）
    REQUIRE(runner.queue().push(auditFrame(4, quartz::foundation::nowUs())));   // 20261029 ZJH 重启后相机来的第一帧
    REQUIRE(waitUntil([&] { return recordOfFrame(col, 4, nAtRestart, nullptr); }, 3000));   // 20261029 ZJH 等它跑完发布（队列先进先出：前面若还有旧帧会先跑）
    CHECK_FALSE(recordOfFrame(col, 2, nAtRestart, nullptr));   // 20261029 ZJH 修复前：停机前留下的第二帧在重启后被跑、发布
    CHECK_FALSE(recordOfFrame(col, 3, nAtRestart, nullptr));   // 20261029 ZJH 第三帧同上
    const quartz::foundation::QueueStats qs = runner.queue().stats();   // 20261029 ZJH 队列统计
    CHECK(qs.nDropped >= 2);   // 20261029 ZJH 清掉的两帧按丢弃计
    CHECK(qs.nPushed == qs.nPopped + qs.nDropped + qs.nExpired + static_cast<quint64>(runner.queue().size()));   // 20261029 ZJH 推入 = 取出 + 丢弃 + 过期 + 在队
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

// 20261029 ZJH 全仓审核 A2 第 4 条（重要）：软触发挂的件号原来在「等帧位已放掉」之后才在 runOne 里取——这个空档里来一次触发（判忙已通过）
// 会改写它，这一帧的记录记成下一件的号、下一件的超时记录只剩 0。用 IO 工位的漏检记录把空档撑开（确定性复现）：
// 认领帧之后、跑它之前，工位线程要先发漏检记录；发布回调里马上再上膛第 43 件
TEST_CASE("Audit A2-4 StationRunner: an arm that lands after a frame is claimed but before it runs does not take over that frame's part number; the new arm keeps its own number") {
    REQUIRE(HalconEngine::init(nullptr));   // 20261029 ZJH 模板算子要 HALCON
    StationDef def = templateStation("工位件号", TriggerMode::Io);   // 20261029 ZJH IO 工位：开得了漏检记录（触发被拒）
    def.nTriggerTimeoutMs = 1000;                                     // 20261029 ZJH 第 43 件靠超时出记录
    StationRunner runner(def, templateRegistry(), 1);                 // 20261029 ZJH 被测
    runner.setMissedPartRecords(true);                                // 20261029 ZJH 打开漏检记录
    REQUIRE(runner.missedPartRecords());                              // 20261029 ZJH IO 单帧工位：开上了
    runner.setTriggerFn([] { return true; });                         // 20261029 ZJH 不出帧（帧由发布回调推）
    Collector col;                                                    // 20261029 ZJH 收记录
    const RecordPublisher fnStore = col.publisher();                  // 20261029 ZJH 存记录的那一层
    std::atomic<int> nArm43{-1};                                      // 20261029 ZJH 回调里上膛第 43 件的结果（-1 = 还没上）
    runner.setPublisher([&runner, fnStore, &nArm43](const RunRecord& r) {
        fnStore(r);   // 20261029 ZJH 先存
        if (r.bMissed && r.nPartNo == 1) {   // 20261029 ZJH 第一条漏检（工位线程一轮开头发的）：再记一条漏检、推第 42 件的帧
            runner.noteTriggerRejected(2);   // 20261029 ZJH 这一条要等认领帧之后才发（撑开空档）
            runner.queue().push(auditFrame(4200, quartz::foundation::nowUs()));   // 20261029 ZJH 第 42 件的帧（上膛之后到）
        } else if (r.bMissed && r.nPartNo == 2) {   // 20261029 ZJH 第二条漏检：认领了第 42 件的帧、还没跑
            nArm43.store(runner.armTrigger(43) ? 1 : 0);   // 20261029 ZJH 这时等帧位已放掉：第 43 件上膛成功
        }
    });
    QString strErr;   // 20261029 ZJH 启动失败的原因
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.armTrigger(42));    // 20261029 ZJH 第 42 件上膛
    runner.noteTriggerRejected(1);     // 20261029 ZJH 一条漏检：工位线程下一轮开头发（回调推帧）
    REQUIRE(waitCount(col, 4, 5000));  // 20261029 ZJH 两条漏检 + 第 42 件 + 第 43 件超时
    CHECK(nArm43.load() == 1);         // 20261029 ZJH 空档里的上膛确实成了
    RunRecord rec42;                   // 20261029 ZJH 第 42 件的帧跑出来的记录
    REQUIRE(recordOfFrame(col, 4200, 0, &rec42));
    CHECK(rec42.nPartNo == 42);        // 20261029 ZJH 修复前：43（被空档里的上膛改写）
    bool bTimeout43 = false;           // 20261029 ZJH 第 43 件的超时记录带不带自己的号
    for (size_t i = 0; i < col.count(); ++i) {   // 20261029 ZJH 找无帧、非漏检的那一条
        const RunRecord r = col.at(i);           // 20261029 ZJH 拷一份
        if (!r.bHasFrame && !r.bMissed && r.nPartNo == 43) bTimeout43 = true;   // 20261029 ZJH 修复前：这一条的件号是 0
    }
    CHECK(bTimeout43);
    runner.setPublisher(RecordPublisher());   // 20261029 ZJH 摘掉捕获了局部变量的回调
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}
