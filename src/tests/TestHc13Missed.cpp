// 20261021 ZJH HC13-P3（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R3-1…R3-3）：丢帧升级为漏检记录与报警。
// 压舱的几条：硬触发工位丢一帧 = 一件没检，要出一条按件序排好的 NG 记录（件号是被丢那一帧的）；别的触发方式不出（它们每次都在等帧，丢了有超时记录）；
// 漏检报警去重、且不进连续 NG（那是质量规则）；相机采集侧丢帧按增量报
#include <doctest/doctest.h>

#include "AlarmCenter.h"
#include "BoundedQueue.h"
#include "Clock.h"
#include "DisplayThrottle.h"
#include "HalconEngine.h"
#include "LineResults.h"
#include "PluginHost.h"
#include "StationRunner.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutex>
#include <QThread>

#include <functional>
#include <utility>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261021 ZJH 慢算子：每轮整睡 kSlowMs（让队列来得及满）
constexpr int kSlowMs = 150;   // 20261021 ZJH 每轮睡多久
class Hc13SlowTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("Hc13Slow"); }
    QString displayName() const override { return QStringLiteral("HC13 慢"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<ParamSpec>& paramSpecs() const override { static const QVector<ParamSpec> s_vec; return s_vec; }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext& ctx) override {
        QThread::msleep(kSlowMs);   // 20261021 ZJH 整睡
        ctx.table().setScalar(ctx.strNode, QStringLiteral("ok"), {true});
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261021 ZJH 注册表：插件 + 本文件的慢算子
ToolRegistry& hc13MissRegistry() {
    static ToolRegistry s_registry;   // 20261021 ZJH 进程内一份
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        QString strErr;
        s_registry.registerTool(QStringLiteral("Hc13Slow"), [] { return std::unique_ptr<ITool>(new Hc13SlowTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261021 ZJH 一个工位：触发方式、队列容量、帧龄上限可选，一个慢节点
StationDef missStation(TriggerMode mode, int nCapacity, int nMaxAgeMs) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "硬触发工位", "cameras": ["Sim1"],
        "trigger": {"mode": "Continuous", "timeoutMs": 2000},
        "queue": {"capacity": 1, "policy": "DropOldest", "maxAgeMs": 5000},
        "flow": {"nodes": [{"name": "慢", "type": "Hc13Slow", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.trigger = mode;
    def.nQueueCapacity = nCapacity;
    def.nQueueMaxAgeMs = nMaxAgeMs;
    return def;
}

// 20261021 ZJH 手造一帧（硬触发：件号打在帧上）
FramePtr missFrame(quint64 nPart) {
    auto p = std::make_shared<Frame>();
    p->nFrameId = nPart;                       // 20261021 ZJH 帧号与件号同值，好对
    p->nPartNo = nPart;
    p->nTsUs = quartz::foundation::nowUs();
    p->strCamera = QStringLiteral("Sim1");
    p->source = TriggerSource::Hardware;
    p->hoImage.GenImageConst("byte", 32, 24);
    return p;
}

// 20261021 ZJH 收记录（工位线程上调，锁护）
struct MissCollector {
    QMutex mutex;
    std::vector<RunRecord> vec;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            RunRecord copy = r;
            copy.pFrame.reset();   // 20261021 ZJH 不囤帧
            QMutexLocker l(&mutex);
            vec.push_back(std::move(copy));
        };
    }
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    std::vector<RunRecord> all() { QMutexLocker l(&mutex); return vec; }
};

bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn() && t.elapsed() < nMaxMs) QThread::msleep(5);
    return fn();
}

}   // namespace

TEST_CASE("HC13-queue-discard-observer: dropped and expired items are reported outside the lock, in order") {
    using quartz::foundation::BoundedQueue;
    using quartz::foundation::DropPolicy;
    std::vector<std::pair<int, bool>> vecSeen;   // 20261021 ZJH (项, 过期)
    SUBCASE("drop oldest") {
        BoundedQueue<int> q(2, DropPolicy::DropOldest, 0, nullptr);
        q.setDiscardObserver([&vecSeen](const int& n, bool bExp) { vecSeen.push_back({n, bExp}); });
        for (int i = 1; i <= 4; ++i) REQUIRE(q.push(i));
        REQUIRE(vecSeen.size() == 2);
        CHECK(vecSeen[0] == std::make_pair(1, false));   // 20261021 ZJH 最旧的先被挤掉
        CHECK(vecSeen[1] == std::make_pair(2, false));
        CHECK(q.stats().nDropped == 2);                   // 20261021 ZJH 计数照旧
        q.setDiscardObserver(nullptr);                    // 20261021 ZJH 摘掉
        REQUIRE(q.push(5));
        CHECK(vecSeen.size() == 2);                       // 20261021 ZJH 不再报
        CHECK(q.stats().nDropped == 3);
    }
    SUBCASE("expired") {
        BoundedQueue<qint64> q(4, DropPolicy::DropOldest, 1000, [](const qint64& nTs) { return quartz::foundation::nowUs() - nTs; });
        std::vector<std::pair<qint64, bool>> vecExp;   // 20261021 ZJH 过期报告
        q.setDiscardObserver([&vecExp](const qint64& n, bool bExp) { vecExp.push_back({n, bExp}); });
        const qint64 nOld = quartz::foundation::nowUs() - 5000;   // 20261021 ZJH 5 ms 前的（上限 1 ms）
        REQUIRE(q.push(nOld));
        REQUIRE(q.push(quartz::foundation::nowUs()));   // 20261021 ZJH 推新的时清掉过期的
        REQUIRE(vecExp.size() == 1);
        CHECK(vecExp[0].first == nOld);
        CHECK(vecExp[0].second);                         // 20261021 ZJH 标的是过期
    }
    SUBCASE("drop newest does not report the rejected item") {
        BoundedQueue<int> q(1, DropPolicy::DropNewest, 0, nullptr);
        q.setDiscardObserver([&vecSeen](const int& n, bool bExp) { vecSeen.push_back({n, bExp}); });
        REQUIRE(q.push(1));
        CHECK_FALSE(q.push(2));                           // 20261021 ZJH 新的被拒：它从没进过队列
        CHECK(vecSeen.empty());
    }
}

TEST_CASE("HC13-missed-record-on-drop: a hardware-trigger station turns every dropped frame into an NG record in part order") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(missStation(TriggerMode::Hardware, 1, 5000), hc13MissRegistry());   // 20261021 ZJH 队列只容 1 帧
    MissCollector col;
    runner.setPublisher(col.publisher());
    runner.setMissedPartRecords(true);
    CHECK(runner.missedPartRecords());               // 20261021 ZJH 硬触发：开得了
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(missFrame(1)));      // 20261021 ZJH 第 1 件：工位取走、整睡 150 ms
    REQUIRE(waitFor([&runner] { return runner.queue().size() == 0; }, 2000));
    REQUIRE(runner.queue().push(missFrame(2)));      // 20261021 ZJH 第 2 件：排着
    REQUIRE(runner.queue().push(missFrame(3)));      // 20261021 ZJH 第 3 件：挤掉第 2 件
    REQUIRE(runner.queue().push(missFrame(4)));      // 20261021 ZJH 第 4 件：挤掉第 3 件
    REQUIRE(waitFor([&col] { return col.count() >= 4; }, 3000));   // 20261021 ZJH 1 正常 + 2、3 漏检 + 4 正常
    runner.stop();
    const std::vector<RunRecord> vec = col.all();
    REQUIRE(vec.size() == 4);
    CHECK(vec[0].nPartNo == 1);
    CHECK(vec[0].bHasFrame);
    CHECK_FALSE(vec[0].bMissed);
    CHECK(vec[1].nPartNo == 2);                       // 20261021 ZJH 件序：第 2 件的漏检排在第 1 件之后、第 4 件之前
    CHECK(vec[1].bMissed);
    CHECK_FALSE(vec[1].bHasFrame);
    CHECK_FALSE(vec[1].bOk);                          // 20261021 ZJH 按 NG
    CHECK(vec[1].source == TriggerSource::Hardware);
    CHECK(vec[2].nPartNo == 3);
    CHECK(vec[2].bMissed);
    CHECK(vec[3].nPartNo == 4);
    CHECK_FALSE(vec[3].bMissed);
    CHECK(vec[1].nRunSeq < vec[2].nRunSeq);           // 20261021 ZJH 轮次号照序
    CHECK(vec[2].nRunSeq < vec[3].nRunSeq);
    CHECK(runner.stats().nMissed == 2);               // 20261021 ZJH 计数
}

// 20261021 ZJH 评审 B-S1：停线前被丢、工作线程还没来得及发的漏检在 stop 里补发；下一段运行不再冒出旧件号
TEST_CASE("HC13-missed-flushed-at-stop: misses pending at stop are published by stop, and the next run never replays them") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(missStation(TriggerMode::Hardware, 1, 5000), hc13MissRegistry());
    MissCollector col;
    runner.setPublisher(col.publisher());
    runner.setMissedPartRecords(true);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(missFrame(1)));      // 20261021 ZJH 第 1 件：取走、整睡 150 ms
    REQUIRE(waitFor([&runner] { return runner.queue().size() == 0; }, 2000));
    REQUIRE(runner.queue().push(missFrame(2)));      // 20261021 ZJH 第 2 件排着
    REQUIRE(runner.queue().push(missFrame(3)));      // 20261021 ZJH 第 3 件挤掉第 2 件（第 1 件还在跑）
    runner.stop();                                    // 20261021 ZJH 立刻停：工作线程跑完第 1 件就退出，来不及发第 2 件的漏检
    std::vector<RunRecord> vec = col.all();
    bool bMissed2 = false;                            // 20261021 ZJH 第 2 件的漏检在 stop 返回之前发出了
    for (const RunRecord& r : vec) bMissed2 = bMissed2 || (r.bMissed && r.nPartNo == 2);
    CHECK(bMissed2);
    const size_t nAfterStop = vec.size();
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());   // 20261021 ZJH 再起（不重装：同一个运行器）
    // 20261021 ZJH 停机时还排在队里的第 3 件按终审 M7 的既定口径重启后照常跑（不是漏检）。等它被取走再推第 10 件——
    // 否则第 10 件可能把还没取走的第 3 件挤掉，那是新一段运行里真实发生的丢帧（同样出漏检），与「重放旧漏检」分不开
    // 20261029 ZJH 全仓审核 A2-3：口径改了——start 先清掉停机时留在队里的帧（按丢弃计、不出漏检记录：同 HC13-P2「停机时没跑的帧不处理」），
    // 第 3 件不再在新一段运行里跑（旧件号的结果不再冒到新作业开头）；下面的等待照样成立（队列一开始就是空的）
    REQUIRE(waitFor([&runner] { return runner.queue().size() == 0; }, 2000));
    REQUIRE(runner.queue().push(missFrame(10)));
    REQUIRE(waitFor([&col] {
        for (const RunRecord& r : col.all()) if (r.nPartNo == 10) return true;   // 20261021 ZJH 第 10 件出了记录
        return false;
    }, 3000));
    runner.stop();
    vec = col.all();
    int nMissed2 = 0;                                 // 20261021 ZJH 第 2 件的漏检一共几条（stop 补发一次，之后不再出）
    for (const RunRecord& r : vec) nMissed2 += (r.bMissed && r.nPartNo == 2) ? 1 : 0;
    CHECK(nMissed2 == 1);
    for (size_t i = nAfterStop; i < vec.size(); ++i) CHECK_FALSE(vec[i].bMissed);   // 20261021 ZJH 新一段运行：第 3 件、第 10 件都照常跑，没有漏检
}

TEST_CASE("HC13-missed-on-expire: a frame that ages out in the queue is also a missed part") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(missStation(TriggerMode::Hardware, 4, 50), hc13MissRegistry());   // 20261021 ZJH 帧龄上限 50 ms
    MissCollector col;
    runner.setPublisher(col.publisher());
    runner.setMissedPartRecords(true);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(missFrame(1)));      // 20261021 ZJH 第 1 件：取走、整睡 150 ms
    REQUIRE(waitFor([&runner] { return runner.queue().size() == 0; }, 2000));
    REQUIRE(runner.queue().push(missFrame(2)));      // 20261021 ZJH 第 2 件：排着、慢慢变老
    QThread::msleep(90);                              // 20261021 ZJH 过了 50 ms 上限（第 1 件还在跑）
    REQUIRE(runner.queue().push(missFrame(3)));      // 20261021 ZJH 推第 3 件时清掉过期的第 2 件
    REQUIRE(waitFor([&col] { return col.count() >= 3; }, 3000));
    runner.stop();
    const std::vector<RunRecord> vec = col.all();
    REQUIRE(vec.size() >= 3);
    CHECK(vec[1].nPartNo == 2);
    CHECK(vec[1].bMissed);
    CHECK(vec[2].nPartNo == 3);
    CHECK_FALSE(vec[2].bMissed);
}

TEST_CASE("HC13-missed-off-for-other-triggers: continuous and software stations never produce missed records") {
    REQUIRE(HalconEngine::init(nullptr));
    for (const TriggerMode mode : {TriggerMode::Continuous, TriggerMode::Software}) {
        StationRunner runner(missStation(mode, 1, 5000), hc13MissRegistry());
        runner.setMissedPartRecords(true);
        CHECK_FALSE(runner.missedPartRecords());      // 20261021 ZJH 不是硬触发 / IO 触发：当假
    }
    StationRunner runner(missStation(TriggerMode::Continuous, 1, 5000), hc13MissRegistry());   // 20261021 ZJH 连续采集：丢帧是正常背压
    MissCollector col;
    runner.setPublisher(col.publisher());
    runner.setMissedPartRecords(true);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(missFrame(1)));
    REQUIRE(waitFor([&runner] { return runner.queue().size() == 0; }, 2000));
    for (quint64 n = 2; n <= 5; ++n) runner.queue().push(missFrame(n));   // 20261021 ZJH 挤掉 3 帧
    REQUIRE(waitFor([&col] { return col.count() >= 2; }, 3000));
    QThread::msleep(kSlowMs + 50);
    runner.stop();
    for (const RunRecord& r : col.all()) CHECK_FALSE(r.bMissed);   // 20261021 ZJH 一条漏检都没有
    CHECK(runner.queue().stats().nDropped >= 3);                    // 20261021 ZJH 丢帧照旧计数
    CHECK(runner.stats().nMissed == 0);
}

// 20261021 ZJH 评审 B-I4：IO 触发工位的「丢」在触发被拒——记一条原因「触发被拒」的漏检，件号是那一下挂的；硬触发工位不收这一种
TEST_CASE("HC13-missed-io-trigger-rejected: a rejected IO trigger becomes a missed record with its own reason") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(missStation(TriggerMode::Io, 1, 5000), hc13MissRegistry());
    MissCollector col;
    runner.setPublisher(col.publisher());
    runner.setMissedPartRecords(true);
    CHECK(runner.missedPartRecords());               // 20261021 ZJH IO 触发：开得了
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    runner.noteTriggerRejected(7);                   // 20261021 ZJH 一下被拒（装配器的 IO 沿处理里 softTrigger 回假时调）
    REQUIRE(waitFor([&col] { return col.count() >= 1; }, 2000));
    runner.stop();
    const std::vector<RunRecord> vec = col.all();
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].bMissed);
    CHECK(vec[0].nMissedKind == 2);                  // 20261021 ZJH 原因：触发被拒
    CHECK(vec[0].nPartNo == 7);
    CHECK_FALSE(vec[0].bOk);
    StationRunner hw(missStation(TriggerMode::Hardware, 1, 5000), hc13MissRegistry());   // 20261021 ZJH 硬触发工位不收「触发被拒」
    MissCollector colHw;
    hw.setPublisher(colHw.publisher());
    hw.setMissedPartRecords(true);
    REQUIRE_MESSAGE(hw.start(&strErr), strErr.toStdString());
    hw.noteTriggerRejected(8);
    QThread::msleep(100);
    hw.stop();
    CHECK(colHw.count() == 0);
}

// 20261021 ZJH 评审 B-I2：结果区（PLC / MQTT / OPC UA 拿的那一份）对漏检给判定 NG——状态照旧「失败」（这一件确实没跑），软触发超时那种照旧「未知」
TEST_CASE("HC13-missed-result-judge: the result hub reports a missed record as NG, a plain timeout stays unknown") {
    struct Inbox : LineResultInbox {
        std::vector<LineResultRecord> vec;   // 20261021 ZJH 收到的结果（同一条线程上投，不加锁）
        void deliver(const LineResultRecord& rec) override { vec.push_back(rec); }
    };
    LineResultHub hub;
    auto pInbox = std::make_shared<Inbox>();
    hub.addInbox(pInbox);
    hub.beginContinuous(1, 3, {QStringLiteral("硬触发工位")});
    RunRecord missed;                                  // 20261021 ZJH 一条漏检
    missed.strStation = QStringLiteral("硬触发工位");
    missed.bMissed = true;
    missed.nMissedKind = 1;
    hub.onRecord(missed);
    RunRecord timeout;                                 // 20261021 ZJH 一条软触发超时（同样无帧）
    timeout.strStation = QStringLiteral("硬触发工位");
    hub.onRecord(timeout);
    REQUIRE(pInbox->vec.size() == 2);
    CHECK(pInbox->vec[0].eState == LineResultState::Failed);
    CHECK(pInbox->vec[0].nJudge == linejudge::kNg);    // 20261021 ZJH 漏检：NG（PLC 按判定剔件）
    CHECK(pInbox->vec[1].nJudge == linejudge::kUnknown);   // 20261021 ZJH 超时：照旧未知
    hub.endJob();
}

TEST_CASE("HC13-alarm-missed: missed records raise one de-duplicated error and stay out of the NG streak") {
    quartz::ui::AlarmCenter center;
    quartz::ui::AlarmRules rules;
    rules.nNgStreak = 3;                              // 20261021 ZJH 连续 3 件 NG 报
    rules.nYieldWindow = 0;                           // 20261021 ZJH 不看良率
    center.setRules(rules);
    quartz::ui::RecordView missed;                   // 20261021 ZJH 一条漏检
    missed.strStation = QStringLiteral("工位1");
    missed.bMissed = true;
    for (int i = 0; i < 3; ++i) center.onRecord(missed);   // 20261021 ZJH 连漏三件
    QVector<quartz::ui::AlarmRecord> vec = center.records();
    REQUIRE(vec.size() == 1);                         // 20261021 ZJH 去重：一条
    CHECK(vec[0].level == quartz::ui::AlarmLevel::Error);
    CHECK(vec[0].nRepeat == 3);
    CHECK(vec[0].strText.contains(QStringLiteral("漏检")));
    quartz::ui::RecordView ng;                        // 20261021 ZJH 真 NG
    ng.strStation = QStringLiteral("工位1");
    ng.bHasFrame = true;
    ng.bOk = false;
    center.onRecord(ng);
    center.onRecord(ng);
    CHECK(center.records().size() == 1);              // 20261021 ZJH 漏检没算进连续 NG：两件真 NG 还不够 3
    center.onRecord(ng);
    CHECK(center.records().size() == 2);              // 20261021 ZJH 第三件真 NG 才报
}

TEST_CASE("HC13-camera-loss-alarm: acquisition-side losses are reported per increment, de-duplicated") {
    quartz::ui::AlarmCenter center;
    center.onCameraLoss(QStringLiteral("Cam1"), 0);   // 20261021 ZJH 没增量：不报
    CHECK(center.records().isEmpty());
    center.onCameraLoss(QStringLiteral("Cam1"), 5);
    center.onCameraLoss(QStringLiteral("Cam1"), 2);
    const QVector<quartz::ui::AlarmRecord> vec = center.records();
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].level == quartz::ui::AlarmLevel::Error);
    CHECK(vec[0].nRepeat == 2);
    CHECK(vec[0].strSource.contains(QStringLiteral("Cam1")));
}

TEST_CASE("HC13-display-throttle-missed: a missed record counts as NG and as missed, not as a timeout") {
    quartz::ui::DisplayThrottle throttle(10);
    quartz::ui::StationCounters last;                 // 20261021 ZJH 刷出来的计数
    QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed,
                     [&last](const QString&, const quartz::ui::RecordView&, const quartz::ui::StationCounters& c) { last = c; });
    quartz::ui::RecordView missed;
    missed.strStation = QStringLiteral("工位1");
    missed.bMissed = true;
    throttle.onRecord(missed);
    throttle.flushNow();
    CHECK(last.nRuns == 1);
    CHECK(last.nNotOk == 1);
    CHECK(last.nMissed == 1);
    CHECK(last.nTimeouts == 0);
}
