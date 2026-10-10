// 20261010 ZJH Q1-4 运行器的两个钩子与装配工位的节拍帧源（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.8、裁定 Q1-a / Q1-i）。
//
// 压舱的四条：
//   ① 节点开始钩子：真跑的节点才报、按执行顺序、带本轮轮次号（工步追踪据此算开始偏移）；一轮结束钩子在发布之前、超时记录也报；
//   ② 装配工位（工位 extra 有 assembly 段）的帧源是节拍器 Tick：不开相机，软触发 / requestRun 一次跑一轮；
//   ③ 节拍帧不打件号、标签是「装配节拍」——件号要用 PLC 命令里带来的那个（请求的件号），不能被帧号顶掉；
//   ④ 没有像素的帧（装配工位的节拍帧）判 NG 也不存图、行照写（不拿一张未初始化的图去写盘）。
#include <doctest/doctest.h>
#include "FrameClock.h"          // 被测：节拍器（装配工位的帧源）
#include "PersistService.h"      // 被测：落盘出口对无像素帧的处理
#include "PluginHost.h"          // 加载插件（与内建侦察算子同一张注册表）
#include "SolutionAssembler.h"   // 被测：装配工位走 Tick 分支
#include "StationFrameSource.h"  // 被测：frameSourceOf
#include "StationRunner.h"       // 被测：两个钩子
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <atomic>
#include <functional>
#include <string>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using quartz::app::SolutionAssembler;

namespace {

// 20261010 ZJH 侦察算子：x = 10 + dx，ok = 真（用来看临时参数、看节点有没有跑）
class HookSpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("HookSpy"); }
    QString displayName() const override { return QStringLiteral("钩子侦察"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = [] {
            ParamSpec dx;   // 20261010 ZJH 加到 x 上的偏移
            dx.strKey = "dx"; dx.strLabel = "x 偏移"; dx.tier = ParamTier::Expert; dx.strGroup = "测试"; dx.type = ParamType::Double;
            dx.varDefault = 0.0; dx.varMin = -1000.0; dx.varMax = 1000.0;
            return QVector<ParamSpec>{dx};
        }();
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;   // 20261010 ZJH 副本上校验
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_dDx = checked.value("dx").toDouble();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        ctx.table().setScalar(ctx.strNode, "x", {10.0 + m_dDx});   // 20261010 ZJH 观察量
        ctx.table().setScalar(ctx.strNode, "ok", {true});
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("dx", m_dDx); }
    void load(const QJsonObject& o) override { m_dDx = o.value("dx").toDouble(); }
private:
    double m_dDx = 0.0;   // 20261010 ZJH 当前生效的偏移
};

// 20261010 ZJH 注册表：插件 + 本文件的侦察算子，进程内只建一次
ToolRegistry& hookRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        QString strErr;
        s_registry.registerTool(QStringLiteral("HookSpy"), [] { return std::unique_ptr<ITool>(new HookSpyTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261010 ZJH 一个不带相机的软触发工位：甲 → 乙（停用）→ 丙
StationDef hookStation(const QString& strName) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "钩子", "cameras": [],
        "trigger": {"mode": "Software", "timeoutMs": 1000},
        "flow": {"nodes": [{"name": "甲", "type": "HookSpy", "params": {}},
                           {"name": "乙", "type": "HookSpy", "params": {}, "enabled": false},
                           {"name": "丙", "type": "HookSpy", "params": {}}],
                 "edges": [{"from": "甲", "to": "乙"}, {"from": "乙", "to": "丙"}]}
    })").object(), &strErr));
    def.strName = strName;
    return def;
}

// 20261010 ZJH 等条件成立（最多 nMaxMs）
bool waitUntil(const std::function<bool()>& fn, int nMaxMs = 5000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(5);
    }
    return fn();
}

// 20261010 ZJH 钩子与发布的收集（回调在工位线程上调，读写走锁）
struct HookLog {
    QMutex                                      mutex;
    std::vector<std::pair<quint64, QString>>    vecStarts;   // 20261010 ZJH （轮次, 节点）
    std::vector<quint64>                        vecDone;     // 20261010 ZJH 一轮结束钩子收到的轮次
    std::vector<bool>                           vecDoneHasFrame;
    std::vector<quint64>                        vecPub;      // 20261010 ZJH 发布收到的轮次
    std::vector<int>                            vecDoneOrder, vecPubOrder;   // 20261010 ZJH 到达序号（验「先钩子后发布」）
    std::atomic<int>                            nOrder{0};
    size_t pubCount() { QMutexLocker l(&mutex); return vecPub.size(); }
    size_t doneCount() { QMutexLocker l(&mutex); return vecDone.size(); }
};

// 20261010 ZJH 方案：一个装配工位（extra 有 assembly 段，流程同 hookStation）
Solution hookSolution(TriggerMode mode = TriggerMode::Software) {
    Solution sol = Solution::makeEmpty(QStringLiteral("钩子方案"));
    StationDef st = hookStation(QStringLiteral("装配甲"));
    st.trigger = mode;
    st.extra.insert(QStringLiteral("assembly"), QJsonObject());   // 20261010 ZJH 装配段（内容由装配库解释，这里只要它在）
    sol.stations.push_back(st);
    return sol;
}

}   // namespace

TEST_CASE("Q1-4 运行器钩子: 节点开始只报真跑的节点、按顺序、带本轮轮次号；一轮结束在发布之前") {
    HookLog log;
    StationDef def = hookStation(QStringLiteral("钩子1"));
    StationRunner runner(def, hookRegistry());
    FrameClock clock(def.strName, 10.0, TriggerSource::Software);
    QString strErr;
    REQUIRE(clock.start([&runner](const FramePtr& p) { runner.queue().push(p); }, false, &strErr));
    runner.setTriggerFn([&clock] { return clock.tick(); });
    runner.setNodeStartFn([&log](quint64 nSeq, const QString& strNode) {
        QMutexLocker l(&log.mutex);
        log.vecStarts.emplace_back(nSeq, strNode);
    });
    runner.setRunDoneFn([&log](const RunRecord& rec) {
        const int n = log.nOrder.fetch_add(1);
        QMutexLocker l(&log.mutex);
        log.vecDone.push_back(rec.nRunSeq);
        log.vecDoneHasFrame.push_back(rec.bHasFrame);
        log.vecDoneOrder.push_back(n);
    });
    runner.setPublisher([&log](const RunRecord& rec) {
        const int n = log.nOrder.fetch_add(1);
        QMutexLocker l(&log.mutex);
        log.vecPub.push_back(rec.nRunSeq);
        log.vecPubOrder.push_back(n);
    });
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&log] { return log.pubCount() == 1; }));
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&log] { return log.pubCount() == 2; }));
    runner.stop();
    clock.stop();
    QMutexLocker l(&log.mutex);
    REQUIRE(log.vecStarts.size() == 4);   // 20261010 ZJH 每轮甲、丙两个（乙停用不报）
    const quint64 s1 = log.vecStarts.at(0).first;
    CHECK(log.vecStarts.at(0).second == QStringLiteral("甲"));
    CHECK(log.vecStarts.at(1) == std::make_pair(s1, QStringLiteral("丙")));
    CHECK(log.vecStarts.at(2) == std::make_pair(s1 + 1, QStringLiteral("甲")));
    CHECK(log.vecStarts.at(3) == std::make_pair(s1 + 1, QStringLiteral("丙")));
    REQUIRE(log.vecDone.size() == 2);
    CHECK(log.vecDone.at(0) == s1);
    CHECK(log.vecDone.at(1) == s1 + 1);
    REQUIRE(log.vecPub.size() == 2);
    CHECK(log.vecDoneOrder.at(0) < log.vecPubOrder.at(0));   // 20261010 ZJH 先钩子、后发布
    CHECK(log.vecDoneOrder.at(1) < log.vecPubOrder.at(1));
}

TEST_CASE("Q1-4 运行器钩子: 软触发超时的无帧记录也报一轮结束") {
    HookLog log;
    StationDef def = hookStation(QStringLiteral("钩子2"));
    def.nTriggerTimeoutMs = 100;   // 20261010 ZJH 100 ms 等不到帧就超时
    StationRunner runner(def, hookRegistry());
    runner.setTriggerFn([] { return true; });   // 20261010 ZJH 触发「成功」但永远不出帧
    runner.setRunDoneFn([&log](const RunRecord& rec) {
        QMutexLocker l(&log.mutex);
        log.vecDone.push_back(rec.nRunSeq);
        log.vecDoneHasFrame.push_back(rec.bHasFrame);
    });
    QString strErr;
    REQUIRE(runner.start(&strErr));
    REQUIRE(runner.softTrigger());
    REQUIRE(waitUntil([&log] { return log.doneCount() == 1; }));
    runner.stop();
    QMutexLocker l(&log.mutex);
    CHECK_FALSE(log.vecDoneHasFrame.at(0));
}

TEST_CASE("Q1-4 帧源: 装配工位是节拍 Tick；图像源读文件的仍是 File；其余是相机") {
    StationDef asmDef = hookStation(QStringLiteral("装配甲"));
    asmDef.extra.insert(QStringLiteral("assembly"), QJsonObject());
    CHECK(frameSourceOf(asmDef).kind == FrameSourceKind::Tick);
    StationDef plain = hookStation(QStringLiteral("普通"));
    CHECK(frameSourceOf(plain).kind == FrameSourceKind::Camera);
    StationDef fileDef = hookStation(QStringLiteral("文件"));
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("file"));
    fileDef.flow.nodes.prepend(src);
    CHECK(frameSourceOf(fileDef).kind == FrameSourceKind::File);
}

TEST_CASE("Q1-4 装配工位经装配器跑起来：requestRun 一次跑一轮、临时参数生效、件号用请求的、帧标签是装配节拍") {
    const Solution sol = hookSolution();
    SolutionAssembler sa(hookRegistry());
    QString strErr;
    REQUIRE_MESSAGE(sa.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sa.startAll(&strErr), strErr.toStdString());
    StationRunner* pRunner = sa.runner(QStringLiteral("装配甲"));
    REQUIRE(pRunner != nullptr);
    QMutex mutex;
    std::vector<RunReply> vecReply;
    RunRequest req;
    req.nReqId = 7;
    req.nPartNo = 42;
    req.vecOverrides = {RunOverride{QStringLiteral("甲"), QStringLiteral("dx"), 5.0}};
    req.lstCaptureNodes = {QStringLiteral("甲")};
    req.nTimeoutMs = 1000;
    req.bFire = true;
    req.bKeepFrame = true;
    REQUIRE_MESSAGE(pRunner->requestRun(req, [&](const RunReply& r) { QMutexLocker l(&mutex); vecReply.push_back(r); }, &strErr),
                    strErr.toStdString());
    REQUIRE(waitUntil([&] { QMutexLocker l(&mutex); return vecReply.size() == 1; }));
    sa.stopAll();
    QMutexLocker l(&mutex);
    const RunReply& r = vecReply.at(0);
    CHECK(r.outcome == RunOutcome::Done);
    REQUIRE(r.scalars.contains(QStringLiteral("甲.x")));
    CHECK(r.scalars.value(QStringLiteral("甲.x")).value(0).toDouble() == doctest::Approx(15.0));
    CHECK(r.rec.nPartNo == 42);   // 20261010 ZJH 请求的件号（节拍帧不打号）
    // 20261010 ZJH 节拍帧没有像素：记录里的显示帧按既有契约交空（displayFrameFor：「这一轮没有图可显示」），界面不会拿空图去画
    CHECK(r.rec.pFrame == nullptr);
    CHECK(r.rec.bHasFrame);
}

TEST_CASE("Q1-4 节拍器: 装配节拍的帧标签是「装配节拍」、件号 0；缺省仍是文件回放、件号 = 帧号") {
    FramePtr pGot;   // 20261010 ZJH 推出来的帧
    FrameClock tick(QStringLiteral("装配甲"), 10.0, TriggerSource::Software);
    tick.setAssemblyTick(true);
    QString strErr;
    REQUIRE(tick.start([&pGot](const FramePtr& p) { pGot = p; }, false, &strErr));
    REQUIRE(tick.tick());
    tick.stop();
    REQUIRE(pGot != nullptr);
    CHECK(pGot->strCamera == QStringLiteral("装配节拍"));
    CHECK(pGot->nPartNo == 0);
    FrameClock file(QStringLiteral("文件工位"), 10.0, TriggerSource::Software);
    REQUIRE(file.start([&pGot](const FramePtr& p) { pGot = p; }, false, &strErr));
    REQUIRE(file.tick());
    file.stop();
    CHECK(pGot->strCamera == QStringLiteral("文件回放"));
    CHECK(pGot->nPartNo == pGot->nFrameId);
}

TEST_CASE("Q1-4 装配工位只能软触发或 IO 触发：连续触发装配期点名拒绝") {
    const Solution sol = hookSolution(TriggerMode::Continuous);
    SolutionAssembler sa(hookRegistry());
    QString strErr;
    CHECK_FALSE(sa.build(sol, SimCameraConfig(), &strErr));
    CHECK(strErr.contains(QStringLiteral("装配甲")));
}

TEST_CASE("Q1-4 落盘出口: 没有像素的帧判 NG 也不存图、行照写，不出错") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig cfg;
    cfg.images.mode = ImageSaveMode::NgOnly;   // 20261010 ZJH NG 存图
    cfg.disk.dMaxGB = 0;
    cfg.disk.dMinFreeGB = 0;
    quartz::app::PersistService ps(cfg, true, tmp.path());
    REQUIRE(ps.start());
    ps.beginAssembly(QStringLiteral("方案"));
    ps.noteStation(QStringLiteral("装配甲"), false, {QStringLiteral("Cam1")});   // 20261010 ZJH 按相机来源记，才会走到存图判定
    ps.noteCamera(QStringLiteral("Cam1"), false);
    RunRecord rec;
    rec.strStation = QStringLiteral("装配甲");
    rec.nRunSeq = 1;
    rec.bOk = false;              // 20261010 ZJH NG
    rec.bHasFrame = true;
    rec.nWallMs = QDateTime::currentMSecsSinceEpoch();
    rec.pFrame = std::make_shared<Frame>();   // 20261010 ZJH 节拍帧：hoImage 没初始化
    rec.pDisplay = std::make_shared<DisplayPack>();
    ps.onRecord(rec);
    REQUIRE(waitUntil([&ps] { return ps.status().nRowsSubmitted == 1; }));
    ps.stop();
    const PersistStatus st = ps.status();
    CHECK(st.nImagesQueued == 0);
    CHECK(st.nImagesFailed == 0);
}
