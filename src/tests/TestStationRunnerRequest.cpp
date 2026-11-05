// 20261005 ZJH BV 对位 P1-4A：StationRunner 按请求跑一轮（requestRun / fireTrigger / abortRequest）——
// 请求号配对、上膛清队列与陈帧丢弃、临时参数只生效一轮且与触发原子、回传指定节点的标量与 base、
// 超时回 Timeout、abort 与 stop 回 Aborted、先回复再发布。用例名以规格编号开头（10 章 S-RT / S-SNP）
#include <doctest/doctest.h>
#include "Clock.h"          // 20261005 ZJH nowUs：造帧时间戳、量等待时长
#include "FrameBuilder.h"   // 20261005 ZJH buildFrame：模拟相机的原始帧转 Frame
#include "HalconEngine.h"   // 20261005 ZJH HALCON 初始化
#include "PluginHost.h"     // 20261005 ZJH 加载 Template 算子插件
#include "SimCamera.h"      // 20261005 ZJH 软触发出帧的模拟相机
#include "StationRunner.h"  // 20261005 ZJH 被测对象
#include "ICommAccess.h"    // 20261012 ZJH Q6-T3：假通信（看诊断运行注不注入）
#include "RunContext.h"     // 20261012 ZJH Q6-T3：算子从运行上下文取通信
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <functional>
#include <string>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261005 ZJH 测试用「定位」算子：可睡（分片看停止标志）、把 dx 加进 x 并写成基准平移——用来观察临时参数到底有没有生效、
// 有没有被恢复；每次开跑把全局计数加一，用例据此确认「这一轮确实已经在跑流程了」再去取消（不靠固定 sleep 猜时机）
std::atomic<int> g_nSpyStarted{0};   // 20261005 ZJH 本算子 run() 被调用的累计次数
std::atomic<ICommAccess*> g_pLastComm{nullptr};   // 20261012 ZJH Q6-T3：最近一次 run() 看到的通信访问（诊断运行应为空）

class RequestSpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("ReqSpy"); }
    QString displayName() const override { return QStringLiteral("请求侦察"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vecSpecs = [] {
            ParamSpec dx;   // 20261005 ZJH 加到 x 上的偏移：临时参数用例的观察量
            dx.strKey = "dx"; dx.strLabel = "x 偏移"; dx.tier = ParamTier::Expert; dx.strGroup = "测试"; dx.type = ParamType::Double;
            dx.varDefault = 0.0; dx.varMin = -1000.0; dx.varMax = 1000.0;
            ParamSpec delay;   // 20261005 ZJH 模拟耗时：取消用例要它「正在跑」
            delay.strKey = "delayMs"; delay.strLabel = "睡"; delay.tier = ParamTier::Expert; delay.strGroup = "测试"; delay.type = ParamType::Int;
            delay.varDefault = 0; delay.varMin = 0; delay.varMax = 5000;
            return QVector<ParamSpec>{dx, delay};
        }();
        return s_vecSpecs;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;   // 20261005 ZJH 校验在副本上做（钳位、填缺省）
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_dDx = checked.value("dx").toDouble();
        m_nDelayMs = checked.value("delayMs").toInt();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        g_nSpyStarted.fetch_add(1);   // 20261005 ZJH 已经进到流程里了
        g_pLastComm.store(ctx.pRun ? ctx.pRun->pComm : nullptr);   // 20261012 ZJH Q6-T3：记下这一轮拿到的通信
        for (int nLeft = m_nDelayMs; nLeft > 0; nLeft -= 10) {   // 20261005 ZJH 分片睡，停止标志来了立刻退出
            if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return ToolStatus::Aborted; }
            QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
        }
        ctx.table().setScalar(ctx.strNode, "x", {10.0 + m_dDx});   // 20261005 ZJH x = 10 + dx
        ctx.table().setScalar(ctx.strNode, "y", {20.0});
        ctx.table().setScalar(ctx.strNode, "angle", {1.5});
        ctx.table().setScalar(ctx.strNode, "ok", {true});
        HalconCpp::HHomMat2D hoMat;   // 20261005 ZJH 基准：行平移 dx、列平移 3
        hoMat.HomMat2dIdentity();
        ctx.table().setFrameMat(ctx.strNode, "base", hoMat.HomMat2dTranslate(m_dDx, 3.0));
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("dx", m_dDx); o.insert("delayMs", m_nDelayMs); }
    void load(const QJsonObject& o) override { m_dDx = o.value("dx").toDouble(); m_nDelayMs = o.value("delayMs").toInt(); }
private:
    double m_dDx = 0.0;   // 20261005 ZJH 当前生效的 x 偏移
    int    m_nDelayMs = 0;   // 20261005 ZJH 当前生效的模拟耗时
};

// 20261005 ZJH 注册表：Template 来自真插件，ReqSpy 是本文件的内建算子；按进程只建一次
ToolRegistry& requestRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        QString strErr;
        s_registry.registerTool(QStringLiteral("ReqSpy"), [] { return std::unique_ptr<ITool>(new RequestSpyTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261005 ZJH 位置工位：软触发、等帧 1000 ms（BV 口径）、两个节点「模板」与「定位」
StationDef requestStation(const QString& strName, TriggerMode mode = TriggerMode::Software) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "位置", "cameras": ["Sim1"],
        "trigger": {"mode": "Software", "timeoutMs": 1000},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}},
                           {"name": "定位", "type": "ReqSpy", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strName;
    def.trigger = mode;
    return def;
}

// 20261005 ZJH 回复收集：回调在工位线程（或 abort / stop 的调用线程）上调，读写走锁；顺带盖一个全局序号，验「先回复再发布」
struct ReplyBox {
    QMutex                mutex;
    std::vector<RunReply> vec;      // 20261005 ZJH 收到的回复（放掉帧之外原样）
    std::vector<int>      vecSeq;   // 20261005 ZJH 每条回复到达时的全局序号
    std::atomic<int>*     pSeq = nullptr;
    RunReplyFn fn() {
        return [this](const RunReply& r) {
            const int nSeq = pSeq ? pSeq->fetch_add(1) : 0;   // 20261005 ZJH 先取号：与发布回调共用同一个计数器
            QMutexLocker l(&mutex);
            vec.push_back(r);
            vecSeq.push_back(nSeq);
        };
    }
    size_t   count() { QMutexLocker l(&mutex); return vec.size(); }
    RunReply at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
    int      seqAt(size_t i) { QMutexLocker l(&mutex); return vecSeq.at(i); }
};

// 20261005 ZJH 发布收集：同上，存之前放掉帧（测试囤记录别吃相机池）
struct Collector {
    QMutex                 mutex;
    std::vector<RunRecord> vec;
    std::vector<int>       vecSeq;
    std::atomic<int>*      pSeq = nullptr;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            const int nSeq = pSeq ? pSeq->fetch_add(1) : 0;
            RunRecord copy = r;
            copy.pFrame.reset();
            QMutexLocker l(&mutex);
            vec.push_back(std::move(copy));
            vecSeq.push_back(nSeq);
        };
    }
    size_t    count() { QMutexLocker l(&mutex); return vec.size(); }
    RunRecord at(size_t i) { QMutexLocker l(&mutex); return vec.at(i); }
    int       seqAt(size_t i) { QMutexLocker l(&mutex); return vecSeq.at(i); }
};

// 20261005 ZJH 上限轮询：慢机器多等一会儿，快机器不白等
bool waitFor(const std::function<bool()>& fnDone, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) { if (fnDone()) return true; QThread::msleep(5); }
    return fnDone();
}

// 20261005 ZJH 手造一帧：时间戳由用例指定（陈帧用例要「早于上膛」的帧）
FramePtr makeFrame(quint64 nId, qint64 nTsUs) {
    auto p = std::make_shared<Frame>();
    p->nFrameId = nId;
    p->nTsUs = nTsUs;
    p->strCamera = QStringLiteral("Sim1");
    p->source = TriggerSource::Software;
    p->hoImage.GenImageConst("byte", 64, 48);
    return p;
}

// 20261005 ZJH 模拟相机：触发模式下只在 softTrigger 时出一帧，帧推进工位队列（与 TestStationRunner 同款）
struct CamFeed {
    SimCamera cam;
    CamFeed() : cam([] { SimCameraConfig c; c.strName = "Sim1"; c.nWidth = 64; c.nHeight = 48; c.dFps = 100.0; c.nPoolBlocks = 8; return c; }()) {
        QString strErr;
        REQUIRE(cam.open("Sim1", &strErr));
        REQUIRE(cam.setFeature("TriggerMode", "On", &strErr));
    }
    void feed(StationRunner& runner) {
        QString strErr;
        REQUIRE(cam.startGrab([this, &runner](const RawFrame& raw) {
            FramePtr p = buildFrame(raw, cam.pool(), "Sim1", TriggerSource::Software, nullptr);
            if (p) runner.queue().push(std::move(p));
        }, &strErr));
    }
};

// 20261005 ZJH 一个最小请求：只上膛（帧由用例手推）、回传「定位」节点。等帧上限给 30 s：用例里请求只该由帧、取消或停机了结，
// 满载 CPU 时上膛到停机之间可能隔好几秒，上限短了会把「停机回 Aborted」误判成超时（要测超时的用例自己设短上限）
RunRequest armOnly(quint64 nId, const QVector<RunOverride>& vecOv = {}) {
    RunRequest req;
    req.nReqId = nId;
    req.bFire = false;
    req.nTimeoutMs = 30000;
    req.lstCaptureNodes = QStringList{QStringLiteral("定位")};
    req.vecOverrides = vecOv;
    return req;
}

double scalarOf(const RunReply& r, const char* szKey) { return r.scalars.value(QString::fromUtf8(szKey)).value(0).toDouble(); }

}

TEST_CASE("S-RT-03 按请求运行：请求号一对一配对、先回复再发布、回传指定节点的标量与 base、缺省不持帧") {
    REQUIRE(HalconEngine::init(nullptr));
    std::atomic<int> nSeq{0};   // 20261005 ZJH 回复与发布共用的序号
    ReplyBox box;
    box.pSeq = &nSeq;
    Collector col;
    col.pSeq = &nSeq;
    StationRunner runner(requestStation(QStringLiteral("位置A")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    CamFeed feed;
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });   // 20261005 ZJH bFire=true 时工位自己戳相机
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    feed.feed(runner);
    const quint64 arrIds[] = {101, 102};
    for (size_t i = 0; i < 2; ++i) {
        RunRequest req;
        req.nReqId = arrIds[i];
        req.lstCaptureNodes = QStringList{QStringLiteral("定位")};
        REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
        REQUIRE(waitFor([&] { return box.count() >= i + 1; }, 3000));
    }
    REQUIRE(waitFor([&] { return col.count() >= 2; }, 3000));
    REQUIRE(box.count() == 2);
    const RunReply r0 = box.at(0);
    const RunReply r1 = box.at(1);
    CHECK(r0.nReqId == 101);                                 // 20261005 ZJH 原样带回
    CHECK(r1.nReqId == 102);
    CHECK(r0.outcome == RunOutcome::Done);
    CHECK(r1.outcome == RunOutcome::Done);
    CHECK(r0.strErr.isEmpty());
    CHECK(r0.rec.bHasFrame);
    CHECK(r0.rec.strStation == QStringLiteral("位置A"));
    CHECK(r0.rec.nRunSeq == col.at(0).nRunSeq);              // 20261005 ZJH 回复里的记录就是随后发布的那一条
    CHECK(r1.rec.nRunSeq == col.at(1).nRunSeq);
    CHECK(r1.rec.nFrameId > r0.rec.nFrameId);                // 20261005 ZJH 第二次是新的一帧
    CHECK(r0.nArmTsUs > 0);
    CHECK(r0.rec.nFrameTsUs >= r0.nArmTsUs);                 // 20261005 ZJH 用的是上膛之后的帧
    CHECK(box.seqAt(0) < col.seqAt(0));                      // 20261005 ZJH 先回复、再发布
    CHECK(box.seqAt(1) < col.seqAt(1));
    CHECK_FALSE(r0.rec.pFrame);                              // 20261005 ZJH 缺省不持帧（不吃相机池）
    // 20261005 ZJH 回传：只有「定位」节点的键，值就是算子写的
    REQUIRE(r0.scalars.contains(QStringLiteral("定位.x")));
    CHECK(scalarOf(r0, "定位.x") == doctest::Approx(10.0));
    CHECK(scalarOf(r0, "定位.y") == doctest::Approx(20.0));
    CHECK(scalarOf(r0, "定位.angle") == doctest::Approx(1.5));
    for (auto it = r0.scalars.cbegin(); it != r0.scalars.cend(); ++it) {
        INFO(it.key().toStdString());
        CHECK(it.key().startsWith(QStringLiteral("定位.")));   // 20261005 ZJH 没要的节点（模板）一个键都不拷
    }
    REQUIRE(r0.bases.contains(QStringLiteral("定位.base")));
    const HalconCpp::HTuple hvBase = r0.bases.value(QStringLiteral("定位.base")).ConvertToTuple();
    REQUIRE(hvBase.Length() == 6);
    CHECK(hvBase[2].D() == doctest::Approx(0.0));            // 20261005 ZJH 行平移 = dx（缺省 0）
    CHECK(hvBase[5].D() == doctest::Approx(3.0));            // 20261005 ZJH 列平移 3
    // 20261005 ZJH 要帧：bKeepFrame 为真时回复里的记录持着帧
    RunRequest reqKeep;
    reqKeep.nReqId = 103;
    reqKeep.bKeepFrame = true;
    REQUIRE_MESSAGE(runner.requestRun(reqKeep, box.fn(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return box.count() >= 3; }, 3000));
    {
        const RunReply r2 = box.at(2);
        CHECK(r2.nReqId == 103);
        REQUIRE(r2.rec.pFrame);
        CHECK(r2.rec.pFrame->hoImage.Width() == 64);
        CHECK(r2.scalars.isEmpty());                         // 20261005 ZJH 没要回传节点：标量表空
        CHECK(r2.bases.isEmpty());
    }
    { QMutexLocker l(&box.mutex); box.vec.clear(); }         // 20261005 ZJH 放掉持着的帧，再停相机
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-RT-03 上膛清空队列并丢弃早于上膛时刻的陈帧，只收上膛之后到的帧") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置B")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(makeFrame(1, quartz::foundation::nowUs())));   // 20261005 ZJH 上膛之前就在队里的帧（上一轮迟到的那种）
    QThread::msleep(30);                                     // 20261005 ZJH 工位没在等帧：它不会被取走
    CHECK(runner.queue().size() == 1);
    const qint64 nBeforeArmUs = quartz::foundation::nowUs();   // 20261005 ZJH 上膛之前的时刻：拿它造陈帧
    REQUIRE_MESSAGE(runner.requestRun(armOnly(7), box.fn(), &strErr), strErr.toStdString());
    CHECK(runner.queue().size() == 0);                       // 20261005 ZJH 上膛把它清掉了
    REQUIRE(runner.queue().push(makeFrame(2, nBeforeArmUs - 1000)));   // 20261005 ZJH 上膛之后才到、但采集时刻早于上膛：陈帧
    REQUIRE(waitFor([&] { return runner.stats().nStaleDropped >= 1; }, 2000));
    QThread::msleep(100);                                    // 20261005 ZJH 再给它一点时间：陈帧绝不能被跑
    CHECK(box.count() == 0);
    CHECK(col.count() == 0);
    CHECK(runner.stats().nStaleDropped == 1);
    REQUIRE(runner.queue().push(makeFrame(3, quartz::foundation::nowUs())));   // 20261005 ZJH 上膛之后的新帧
    REQUIRE(waitFor([&] { return box.count() >= 1; }, 3000));
    const RunReply r = box.at(0);
    CHECK(r.nReqId == 7);
    CHECK(r.outcome == RunOutcome::Done);
    CHECK(r.rec.nFrameId == 3);                              // 20261005 ZJH 跑的是新帧
    REQUIRE(waitFor([&] { return col.count() >= 1; }, 2000));
    CHECK(col.count() == 1);
    CHECK(runner.stats().nStaleDropped == 1);
    // 20261005 ZJH 时间戳为 0 的帧（来源没盖时刻）判不了新旧：照收，不让请求饿死
    REQUIRE_MESSAGE(runner.requestRun(armOnly(8), box.fn(), &strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(makeFrame(4, 0)));          // 20261005 ZJH 采集时刻 0 = 来源没盖
    REQUIRE(waitFor([&] { return box.count() >= 2; }, 3000));
    CHECK(box.at(1).rec.nFrameId == 4);
    CHECK(runner.stats().nStaleDropped == 1);                // 20261005 ZJH 没被当成陈帧
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-SNP-04 临时参数只生效一轮且与触发原子：随请求在工位线程上应用、跑后按镜像恢复，不进镜像、扛不过重启") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    StationRunner runner(requestStation(QStringLiteral("位置C")), requestRegistry(), 1);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    quint64 nFrameId = 100;   // 20261005 ZJH 手推帧的帧号
    // 20261005 ZJH 上膛一次、推一帧、等回复：返回这一次的回复
    auto runOnce = [&](quint64 nId, const QVector<RunOverride>& vecOv) {
        const size_t nBefore = box.count();
        REQUIRE_MESSAGE(runner.requestRun(armOnly(nId, vecOv), box.fn(), &strErr), strErr.toStdString());
        REQUIRE(runner.queue().push(makeFrame(++nFrameId, quartz::foundation::nowUs())));
        REQUIRE(waitFor([&] { return box.count() >= nBefore + 1; }, 3000));
        return box.at(nBefore);
    };
    const RunReply r1 = runOnce(1, {{QStringLiteral("定位"), QStringLiteral("dx"), 7.0}});
    CHECK(r1.outcome == RunOutcome::Done);
    CHECK(scalarOf(r1, "定位.x") == doctest::Approx(17.0));   // 20261005 ZJH 临时值生效
    REQUIRE(r1.bases.contains(QStringLiteral("定位.base")));
    CHECK(r1.bases.value(QStringLiteral("定位.base")).ConvertToTuple()[2].D() == doctest::Approx(7.0));
    const RunReply r2 = runOnce(2, {});
    CHECK(scalarOf(r2, "定位.x") == doctest::Approx(10.0));   // 20261005 ZJH 下一轮恢复原值：只生效一轮
    // 20261005 ZJH 原子：上膛之后、帧到之前用户热改了同一个键——这一轮仍用临时值，跑完恢复成热改的值（不是上膛前的旧值）
    REQUIRE_MESSAGE(runner.requestRun(armOnly(3, {{QStringLiteral("定位"), QStringLiteral("dx"), 7.0}}), box.fn(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(runner.setParam(QStringLiteral("定位"), QStringLiteral("dx"), 3.0, &strErr), strErr.toStdString());
    QThread::msleep(80);                                     // 20261005 ZJH 让热改先被工位线程应用（等帧循环 50 ms 一醒）
    REQUIRE(runner.queue().push(makeFrame(++nFrameId, quartz::foundation::nowUs())));
    REQUIRE(waitFor([&] { return box.count() >= 3; }, 3000));
    CHECK(scalarOf(box.at(2), "定位.x") == doctest::Approx(17.0));   // 20261005 ZJH 临时值盖过热改值
    const RunReply r4 = runOnce(4, {});
    CHECK(scalarOf(r4, "定位.x") == doctest::Approx(13.0));   // 20261005 ZJH 恢复成镜像（= 热改值 3）
    // 20261005 ZJH 两个节点各一条临时参数：都只这一轮（模板睡 200 ms 与不睡差得足够远，满载 CPU 下也分得开）
    const RunReply r5 = runOnce(5, {{QStringLiteral("模板"), QStringLiteral("delayMs"), 200}, {QStringLiteral("定位"), QStringLiteral("dx"), -2.0}});
    CHECK(scalarOf(r5, "定位.x") == doctest::Approx(8.0));
    REQUIRE(r5.rec.report.nodes.size() == 2);
    bool bTemplateSlept = false;   // 20261005 ZJH 模板节点这一轮睡了 ≥200 ms
    for (const NodeReport& nr : r5.rec.report.nodes) if (nr.strName == QStringLiteral("模板")) bTemplateSlept = nr.nUs >= 200000;
    CHECK(bTemplateSlept);
    const RunReply r6 = runOnce(6, {});
    CHECK(scalarOf(r6, "定位.x") == doctest::Approx(13.0));
    for (const NodeReport& nr : r6.rec.report.nodes) if (nr.strName == QStringLiteral("模板")) CHECK(nr.nUs < 150000);   // 20261005 ZJH 模板也恢复了（不再睡 200 ms）
    // 20261005 ZJH 重启：镜像回放的是热改值，临时值不粘
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    const RunReply r7 = runOnce(7, {});
    CHECK(scalarOf(r7, "定位.x") == doctest::Approx(13.0));
    // 20261005 ZJH 预检：节点不存在 / 键不存在 / 值过不了规格，当场拒绝，不上膛、不回复
    const size_t nBefore = box.count();
    strErr.clear();
    CHECK_FALSE(runner.requestRun(armOnly(8, {{QStringLiteral("没有"), QStringLiteral("dx"), 1.0}}), box.fn(), &strErr));
    CHECK(strErr.contains(QStringLiteral("节点不存在")));
    strErr.clear();
    CHECK_FALSE(runner.requestRun(armOnly(9, {{QStringLiteral("定位"), QStringLiteral("nope"), 1.0}}), box.fn(), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有参数")));
    // 20261005 ZJH 拒绝之后等帧位没被占：马上能正常上膛
    const RunReply r10 = runOnce(10, {});
    CHECK(r10.outcome == RunOutcome::Done);
    CHECK(box.count() == nBefore + 1);
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-RT-04 请求等帧超时回 Timeout，随后照常发布一条无帧超时记录；等帧位随即放掉") {
    REQUIRE(HalconEngine::init(nullptr));
    std::atomic<int> nSeq{0};
    ReplyBox box;
    box.pSeq = &nSeq;
    Collector col;
    col.pSeq = &nSeq;
    StationDef defD = requestStation(QStringLiteral("位置D"));
    defD.nTriggerTimeoutMs = 5000;   // 20261005 ZJH 工位缺省上限拉得远远的：请求自己的 150 ms 与它分得开，满载 CPU 下也不混
    StationRunner runner(defD, requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    std::atomic<int> nFired{0};   // 20261005 ZJH 触发函数被调次数
    runner.setTriggerFn([&nFired] { nFired.fetch_add(1); return true; });   // 20261005 ZJH 触发「成功」但没有帧
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    RunRequest req;
    req.nReqId = 9;
    req.nTimeoutMs = 150;
    req.nPartNo = 42;
    QElapsedTimer t;
    t.start();
    REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
    CHECK(nFired.load() == 1);                               // 20261005 ZJH bFire 缺省为真：上膛后戳了一次
    REQUIRE(waitFor([&] { return box.count() >= 1; }, 3000));
    const qint64 nElapsedMs = t.elapsed();
    const RunReply r = box.at(0);
    CHECK(r.nReqId == 9);
    CHECK(r.outcome == RunOutcome::Timeout);
    CHECK_FALSE(r.rec.bHasFrame);
    CHECK(r.rec.nPartNo == 42);                              // 20261005 ZJH 超时记录带请求的件号
    CHECK_FALSE(r.strErr.isEmpty());
    CHECK(nElapsedMs >= 140);                                // 20261005 ZJH 等够了才判
    CHECK(nElapsedMs < 4000);                                // 20261005 ZJH 用的是请求自己的 150 ms，不是工位的 5000 ms
    REQUIRE(waitFor([&] { return col.count() >= 1; }, 2000));
    CHECK_FALSE(col.at(0).bHasFrame);
    CHECK(col.at(0).nPartNo == 42);
    CHECK(box.seqAt(0) < col.seqAt(0));                      // 20261005 ZJH 先回复、再发布
    CHECK(runner.stats().nTimeouts == 1);
    // 20261005 ZJH 超时后等帧位已放掉：再上膛照常
    REQUIRE_MESSAGE(runner.requestRun(armOnly(10), box.fn(), &strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(makeFrame(5, quartz::foundation::nowUs())));
    REQUIRE(waitFor([&] { return box.count() >= 2; }, 3000));
    CHECK(box.at(1).outcome == RunOutcome::Done);
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-RT-02 abortRequest：等帧中当场回 Aborted 且不发布；跑流程中置本轮中止、算子退出后回 Aborted；下一轮不受影响") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置E")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    // 20261005 ZJH 等帧中：当场（在本线程上）回 Aborted
    REQUIRE_MESSAGE(runner.requestRun(armOnly(1), box.fn(), &strErr), strErr.toStdString());
    runner.abortRequest(1);
    REQUIRE(box.count() == 1);                               // 20261005 ZJH 同步回复：abortRequest 返回时已经到了
    CHECK(box.at(0).nReqId == 1);
    CHECK(box.at(0).outcome == RunOutcome::Aborted);
    CHECK_FALSE(box.at(0).rec.bHasFrame);
    runner.abortRequest(1);                                  // 20261005 ZJH 已回复过：什么都不做
    runner.abortRequest(999);                                // 20261005 ZJH 不认识的号：什么都不做
    REQUIRE(runner.queue().push(makeFrame(11, quartz::foundation::nowUs())));   // 20261005 ZJH 被取消的请求的帧迟到了
    QThread::msleep(150);
    CHECK(box.count() == 1);                                 // 20261005 ZJH 恰好一次回复
    CHECK(col.count() == 0);                                 // 20261005 ZJH 等帧中被取消不发布，迟到的帧也不跑
    // 20261005 ZJH 跑流程中：等算子真进了流程再取消
    const int nStarted = g_nSpyStarted.load();
    REQUIRE_MESSAGE(runner.requestRun(armOnly(2, {{QStringLiteral("定位"), QStringLiteral("delayMs"), 3000}}), box.fn(), &strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(makeFrame(12, quartz::foundation::nowUs())));
    REQUIRE(waitFor([&] { return g_nSpyStarted.load() > nStarted; }, 3000));
    QElapsedTimer t;
    t.start();
    runner.abortRequest(2);
    REQUIRE(waitFor([&] { return box.count() >= 2; }, 3000));
    CHECK(t.elapsed() < 2500);                               // 20261005 ZJH 算子 10 ms 一看：没睡满 3 s 就退出了（留足满载余量）
    const RunReply r = box.at(1);
    CHECK(r.nReqId == 2);
    CHECK(r.outcome == RunOutcome::Aborted);
    CHECK(r.rec.bHasFrame);
    CHECK(r.rec.report.bAborted);
    REQUIRE(waitFor([&] { return col.count() >= 1; }, 2000));
    CHECK(col.at(0).report.bAborted);                        // 20261005 ZJH 跑到一半被取消的那一轮照常发布
    // 20261005 ZJH 下一轮：本轮中止标志已复位，跑得完（临时 delayMs=3000 也已恢复成 0）
    REQUIRE_MESSAGE(runner.requestRun(armOnly(3), box.fn(), &strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(makeFrame(13, quartz::foundation::nowUs())));
    REQUIRE(waitFor([&] { return box.count() >= 3; }, 3000));
    CHECK(box.at(2).outcome == RunOutcome::Done);
    CHECK_FALSE(box.at(2).rec.report.bAborted);
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-RT-02 stop 时挂起的请求回 Aborted：等帧中在 stop 的线程上回，跑一半由工位线程回，停机不被强杀") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置F")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(runner.requestRun(armOnly(1), box.fn(), &strErr), strErr.toStdString());
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    REQUIRE(box.count() == 1);                               // 20261005 ZJH stop 返回时已经回了
    CHECK(box.at(0).outcome == RunOutcome::Aborted);
    CHECK(col.count() == 0);
    CHECK_FALSE(runner.requestRun(armOnly(2), box.fn(), &strErr));   // 20261005 ZJH 停了就拒
    // 20261005 ZJH 跑一半被停
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    const int nStarted = g_nSpyStarted.load();
    REQUIRE_MESSAGE(runner.requestRun(armOnly(3, {{QStringLiteral("定位"), QStringLiteral("delayMs"), 3000}}), box.fn(), &strErr), strErr.toStdString());
    REQUIRE(runner.queue().push(makeFrame(21, quartz::foundation::nowUs())));
    REQUIRE(waitFor([&] { return g_nSpyStarted.load() > nStarted; }, 3000));
    QElapsedTimer t;
    t.start();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);   // 20261005 ZJH 本轮中止标志被 stop 置位：算子协作退出，不强杀
    CHECK(t.elapsed() < 2500);                               // 20261005 ZJH 没等满算子的 3 s（留足满载余量）
    REQUIRE(box.count() == 2);
    CHECK(box.at(1).nReqId == 3);
    CHECK(box.at(1).outcome == RunOutcome::Aborted);
    CHECK(box.at(1).rec.report.bAborted);
    // 20261005 ZJH 析构也走 stop：还在等帧的请求同样回 Aborted
    {
        ReplyBox boxLocal;
        {
            StationRunner tmp(requestStation(QStringLiteral("位置G")), requestRegistry(), 1);
            REQUIRE_MESSAGE(tmp.start(&strErr), strErr.toStdString());
            REQUIRE_MESSAGE(tmp.requestRun(armOnly(4), boxLocal.fn(), &strErr), strErr.toStdString());
        }
        REQUIRE(boxLocal.count() == 1);
        CHECK(boxLocal.at(0).outcome == RunOutcome::Aborted);
    }
}

TEST_CASE("S-RT-01 按请求运行的闸门：非软触发 / 没在跑 / 请求号 0 / 空回调拒绝；等帧中不叠加且与 softTrigger 互斥；触发失败撤回不回复；fireTrigger 只戳已上膛的") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    QString strErr;
    {
        StationRunner cont(requestStation(QStringLiteral("连续位置"), TriggerMode::Continuous), requestRegistry(), 1);
        REQUIRE_MESSAGE(cont.start(&strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(cont.requestRun(armOnly(1), box.fn(), &strErr));
        CHECK(strErr.contains(QStringLiteral("Continuous")));   // 20261005 ZJH 点名触发模式
        CHECK_FALSE(cont.fireTrigger());
        CHECK(cont.stop() == quartz::foundation::StopResult::Clean);
    }
    {
        StationDef defSteps = requestStation(QStringLiteral("多帧位置"));
        defSteps.vecCaptureSteps.push_back(CaptureStep{});   // 20261005 ZJH 配了多帧采集
        StationRunner steps(defSteps, requestRegistry(), 1);
        REQUIRE_MESSAGE(steps.start(&strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(steps.requestRun(armOnly(1), box.fn(), &strErr));
        CHECK(strErr.contains(QStringLiteral("多帧采集")));
        CHECK(steps.stop() == quartz::foundation::StopResult::Clean);
    }
    StationRunner runner(requestStation(QStringLiteral("位置H")), requestRegistry(), 1);
    strErr.clear();
    CHECK_FALSE(runner.requestRun(armOnly(1), box.fn(), &strErr));   // 20261005 ZJH 没在跑
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(runner.requestRun(armOnly(0), box.fn(), &strErr));   // 20261005 ZJH 请求号 0
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(runner.requestRun(armOnly(1), RunReplyFn{}, &strErr));   // 20261005 ZJH 空回调
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(runner.fireTrigger());                       // 20261005 ZJH 没上膛：不戳
    // 20261005 ZJH 等帧中：第二个请求与 softTrigger 都不叠加
    REQUIRE_MESSAGE(runner.requestRun(armOnly(5), box.fn(), &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(runner.requestRun(armOnly(6), box.fn(), &strErr));
    CHECK(strErr.contains(QStringLiteral("正在等")));
    CHECK_FALSE(runner.softTrigger());
    CHECK_FALSE(runner.fireTrigger());                       // 20261005 ZJH 上膛了但没装触发函数：什么都没戳
    runner.abortRequest(5);
    REQUIRE(box.count() == 1);
    // 20261005 ZJH 触发失败：撤回上膛、返回假、不回复；等帧位放掉
    runner.setTriggerFn([] { return false; });
    RunRequest reqFire;
    reqFire.nReqId = 7;
    strErr.clear();
    CHECK_FALSE(runner.requestRun(reqFire, box.fn(), &strErr));
    CHECK(strErr.contains(QStringLiteral("触发失败")));
    QThread::msleep(150);
    CHECK(box.count() == 1);                                 // 20261005 ZJH 返回假 ⇒ 不会有回复
    // 20261005 ZJH fireTrigger：只上膛的请求由它戳一次
    std::atomic<int> nFired{0};
    runner.setTriggerFn([&nFired] { nFired.fetch_add(1); return true; });
    RunRequest reqArm = armOnly(8);
    reqArm.nTimeoutMs = 100;
    REQUIRE_MESSAGE(runner.requestRun(reqArm, box.fn(), &strErr), strErr.toStdString());
    CHECK(nFired.load() == 0);                               // 20261005 ZJH bFire=false：上膛不戳
    CHECK(runner.fireTrigger());
    CHECK(nFired.load() == 1);
    REQUIRE(waitFor([&] { return box.count() >= 2; }, 3000));   // 20261005 ZJH 没有帧：超时回复
    CHECK(box.at(1).outcome == RunOutcome::Timeout);
    // 20261005 ZJH 回复之后 softTrigger 又能用了
    CHECK(runner.softTrigger());
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-RT-03 连续 60 次请求（真模拟相机软触发）逐个配对、零串号，中间穿插取消也不错位") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置I")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    CamFeed feed;
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    feed.feed(runner);
    quint64 nLastFrame = 0;     // 20261005 ZJH 上一次 Done 的帧号
    quint64 nLastRunSeq = 0;    // 20261005 ZJH 上一次 Done 的轮次号
    int nDone = 0;              // 20261005 ZJH Done 的次数
    for (quint64 i = 1; i <= 60; ++i) {
        const quint64 nId = 5000 + i;   // 20261005 ZJH 本次请求号
        const size_t nBefore = box.count();
        if (i % 10 == 0) {
            // 20261005 ZJH 每 10 次穿插一次：只上膛、当场取消
            REQUIRE_MESSAGE(runner.requestRun(armOnly(nId), box.fn(), &strErr), strErr.toStdString());
            runner.abortRequest(nId);
            REQUIRE(box.count() == nBefore + 1);
            CHECK(box.at(nBefore).nReqId == nId);
            CHECK(box.at(nBefore).outcome == RunOutcome::Aborted);
            continue;
        }
        RunRequest req;
        req.nReqId = nId;
        req.lstCaptureNodes = QStringList{QStringLiteral("定位")};
        req.nTimeoutMs = 10000;  // 20261005 ZJH 满载机器上也够
        REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
        REQUIRE(waitFor([&] { return box.count() >= nBefore + 1; }, 15000));
        const RunReply r = box.at(nBefore);
        INFO("request " << nId);
        CHECK(r.nReqId == nId);
        REQUIRE(r.outcome == RunOutcome::Done);
        CHECK(r.rec.nFrameId > nLastFrame);                  // 20261005 ZJH 每次都是新的一帧
        CHECK(r.rec.nRunSeq > nLastRunSeq);
        CHECK(r.rec.nFrameTsUs >= r.nArmTsUs);
        CHECK(scalarOf(r, "定位.x") == doctest::Approx(10.0));
        nLastFrame = r.rec.nFrameId;
        nLastRunSeq = r.rec.nRunSeq;
        ++nDone;
    }
    CHECK(nDone == 54);
    CHECK(box.count() == 60);                                // 20261005 ZJH 每个请求恰好一次回复
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    CHECK(col.count() == 54);                                // 20261005 ZJH 取消的不发布
}

TEST_CASE("S-RT-03 D-028 评审 F4 上一轮超时后才到的迟到帧：到达时刻晚于新请求的上膛时刻，照 BV「置开始标志后到达的第一帧」被新请求收下——只丢上膛前已到达的帧") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;   // 20261006 ZJH 回复收集
    StationRunner runner(requestStation(QStringLiteral("位置J")), requestRegistry(), 1);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    RunRequest req1 = armOnly(1);   // 20261006 ZJH 第一轮：等帧 100 ms 就超时
    req1.nTimeoutMs = 100;
    REQUIRE_MESSAGE(runner.requestRun(req1, box.fn(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return box.count() >= 1; }, 3000));
    CHECK(box.at(0).outcome == RunOutcome::Timeout);
    REQUIRE_MESSAGE(runner.requestRun(armOnly(2), box.fn(), &strErr), strErr.toStdString());   // 20261006 ZJH 第二轮上膛
    // 20261006 ZJH 第一轮的帧现在才到：真相机的帧时刻是「回调到达主机」那一刻，晚于第二轮的上膛时刻——判不出它属于上一轮
    REQUIRE(runner.queue().push(makeFrame(77, quartz::foundation::nowUs())));
    REQUIRE(waitFor([&] { return box.count() >= 2; }, 3000));
    const RunReply r2 = box.at(1);   // 20261006 ZJH 第二轮的回复
    CHECK(r2.nReqId == 2);
    CHECK(r2.outcome == RunOutcome::Done);
    CHECK(r2.rec.nFrameId == 77);                      // 20261006 ZJH 照 BV 收下（D-028 如实登记：PLC 可见，见差异登记表）
    CHECK(runner.stats().nStaleDropped == 0);          // 20261006 ZJH 不算陈帧
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("S-RT-02 评审 F3 requestRun 与 stop 交错：「返回真 ⇒ 恰好一次回复」——另一条线程不停上膛 / 取消，主线程反复起停 100 次，每个上膛成功的请求都回了一次") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(requestStation(QStringLiteral("位置K")), requestRegistry(), 1);
    std::atomic<int> nReplies{0};    // 20261006 ZJH 收到的回复数（回调可能在工位线程、取消线程或 stop 的线程上）
    std::atomic<int> nAccepted{0};   // 20261006 ZJH requestRun 返回真的次数
    std::atomic<bool> bQuit{false};  // 20261006 ZJH 让上膛线程收工
    std::atomic<quint64> nNextId{1};  // 20261006 ZJH 请求号
    const RunReplyFn fnCount = [&nReplies](const RunReply&) { nReplies.fetch_add(1); };   // 20261006 ZJH 只计数
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    // 20261006 ZJH 上膛线程：上膛成功就立刻取消（让等帧位空出来，下一次能再上膛），不成功就再试——专挑 stop 前后的窗口
    std::unique_ptr<QThread> pArmer(QThread::create([&] {
        while (!bQuit.load()) {
            const quint64 nId = nNextId.fetch_add(1);   // 20261006 ZJH 新号
            if (runner.requestRun(armOnly(nId), fnCount, nullptr)) {
                nAccepted.fetch_add(1);                  // 20261006 ZJH 返回真：之后必须恰好一次回复
                runner.abortRequest(nId);                // 20261006 ZJH 还在等帧就当场回 Aborted；已被 stop 收走就什么都不做
            }
        }
    }));
    pArmer->start();
    for (int i = 0; i < 100; ++i) {
        QThread::usleep(static_cast<unsigned long>(200 + (i % 7) * 150));   // 20261006 ZJH 错开 stop 的时机
        CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
        QThread::usleep(200);
        REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    }
    bQuit.store(true);
    REQUIRE(pArmer->wait(10000));
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);   // 20261006 ZJH 最后一轮挂着的请求由 stop 回 Aborted
    MESSAGE("accepted ", nAccepted.load(), " replies ", nReplies.load());
    CHECK(nAccepted.load() > 0);
    CHECK(nReplies.load() == nAccepted.load());   // 20261006 ZJH 一个不少、一个不多
}

namespace {

// 20261012 ZJH Q6-T3 假通信：什么都发不出去，只用来看算子拿没拿到它
class SpyComm : public ICommAccess {
public:
    bool readWords(const QString&, int, int, QVector<quint16>*, QString*) override { return false; }
    bool writeWords(const QString&, int, const QVector<quint16>&, QString*) override { return false; }
    bool sendBytes(const QString&, const QByteArray&, QString*) override { return false; }
};

}   // namespace

TEST_CASE("Q6-T3 诊断运行：照常跑流程并回复（标量、可留帧），但不发布、不进工位统计、不调一轮结束钩子、算子拿不到通信；之后的普通请求照旧") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置D")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    std::atomic<int> nRunDone{0};   // 20261012 ZJH 一轮结束钩子被调的次数
    runner.setRunDoneFn([&nRunDone](const RunRecord&) { nRunDone.fetch_add(1); });
    SpyComm comm;
    runner.setCommAccess(&comm);
    std::atomic<int> nNodeStart{0};   // 20261012 ZJH 评审 A-M11：节点开始钩子被调的次数（诊断运行不该调）
    runner.setNodeStartFn([&nNodeStart](quint64, const QString&) { nNodeStart.fetch_add(1); });
    CamFeed feed;
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    feed.feed(runner);
    const int nSpy0 = g_nSpyStarted.load();
    const quint64 nPart0 = runner.currentPartNo();   // 20261012 ZJH 诊断运行不改本轮件号
    RunRequest req;
    req.nReqId = 601;
    req.nPartNo = 4242;
    req.bDiagnostic = true;
    req.bKeepFrame = true;
    req.lstCaptureNodes = QStringList{QStringLiteral("定位")};
    REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return box.count() >= 1; }, 3000));
    {
        const RunReply r = box.at(0);
        CHECK(r.outcome == RunOutcome::Done);
        CHECK(scalarOf(r, "定位.x") == doctest::Approx(10.0));   // 20261012 ZJH 流程照常跑了
        CHECK(r.rec.pFrame);                                      // 20261012 ZJH 要了帧就留
    }
    CHECK(g_nSpyStarted.load() == nSpy0 + 1);
    CHECK(g_pLastComm.load() == nullptr);   // 20261012 ZJH 通信没注入
    QThread::msleep(200);                   // 20261012 ZJH 给发布一点时间（不该有）
    CHECK(col.count() == 0);
    CHECK(nRunDone.load() == 0);
    CHECK(runner.stats().nRuns == 0);
    CHECK(nNodeStart.load() == 0);                    // 20261012 ZJH 评审 A-M11
    CHECK(runner.currentPartNo() == nPart0);          // 20261012 ZJH 评审 A-M11
    // 20261012 ZJH 普通请求照旧：发布、计数、钩子、通信
    RunRequest req2;
    req2.nReqId = 602;
    req2.lstCaptureNodes = QStringList{QStringLiteral("定位")};
    REQUIRE_MESSAGE(runner.requestRun(req2, box.fn(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return col.count() >= 1; }, 3000));
    CHECK(nRunDone.load() == 1);
    CHECK(runner.stats().nRuns == 1);
    CHECK(g_pLastComm.load() == &comm);
    CHECK(nNodeStart.load() > 0);   // 20261012 ZJH 普通请求照常调节点开始钩子（对照：上面的 0 不是钩子没接上）
    { QMutexLocker l(&box.mutex); box.vec.clear(); }   // 20261012 ZJH 放掉持着的帧，再停相机
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("Q6-T3 只取帧：认领到帧就带帧回复（不要 bKeepFrame 也带），流程不跑、不发布、不进统计、不调钩子") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置G")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    std::atomic<int> nRunDone{0};
    runner.setRunDoneFn([&nRunDone](const RunRecord&) { nRunDone.fetch_add(1); });
    CamFeed feed;
    runner.setTriggerFn([&feed] { return feed.cam.softTrigger(); });
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    feed.feed(runner);
    const int nSpy0 = g_nSpyStarted.load();
    RunRequest req;
    req.nReqId = 611;
    req.bGrabOnly = true;
    req.lstCaptureNodes = QStringList{QStringLiteral("定位")};
    REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return box.count() >= 1; }, 3000));
    {
        const RunReply r = box.at(0);
        CHECK(r.outcome == RunOutcome::Done);
        REQUIRE(r.rec.pFrame);   // 20261012 ZJH 帧随回复交出来
        CHECK(r.rec.pFrame->hoImage.Width() == 64);
        CHECK(r.rec.bHasFrame);
        CHECK(r.scalars.isEmpty());   // 20261012 ZJH 没跑流程：没有标量
    }
    QThread::msleep(200);
    CHECK(g_nSpyStarted.load() == nSpy0);   // 20261012 ZJH 流程没跑
    CHECK(col.count() == 0);
    CHECK(nRunDone.load() == 0);
    CHECK(runner.stats().nRuns == 0);
    { QMutexLocker l(&box.mutex); box.vec.clear(); }
    feed.cam.stopGrab();
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

TEST_CASE("Q6-T3 诊断 / 只取帧请求等帧超时：只回 Timeout，不发布无帧记录、不计超时、不调一轮结束钩子；普通请求超时照旧发布") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    Collector col;
    StationRunner runner(requestStation(QStringLiteral("位置T")), requestRegistry(), 1);
    runner.setPublisher(col.publisher());
    std::atomic<int> nRunDone{0};
    runner.setRunDoneFn([&nRunDone](const RunRecord&) { nRunDone.fetch_add(1); });
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());   // 20261012 ZJH 不接相机：上膛之后没有帧，只能超时
    for (const bool bGrab : {false, true}) {
        RunRequest req = armOnly(bGrab ? 622 : 621);
        req.nTimeoutMs = 200;
        req.bDiagnostic = !bGrab;
        req.bGrabOnly = bGrab;
        const size_t nBefore = box.count();
        REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
        REQUIRE(waitFor([&] { return box.count() >= nBefore + 1; }, 3000));
        CHECK(box.at(nBefore).outcome == RunOutcome::Timeout);
    }
    QThread::msleep(200);
    CHECK(col.count() == 0);
    CHECK(runner.stats().nTimeouts == 0);
    CHECK(nRunDone.load() == 0);
    RunRequest reqNormal = armOnly(623);   // 20261012 ZJH 对照：普通请求超时照旧发布无帧记录、计超时
    reqNormal.nTimeoutMs = 200;
    REQUIRE_MESSAGE(runner.requestRun(reqNormal, box.fn(), &strErr), strErr.toStdString());
    REQUIRE(waitFor([&] { return col.count() >= 1; }, 3000));
    CHECK(runner.stats().nTimeouts == 1);
    CHECK(nRunDone.load() == 1);
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
}

// 20261013 ZJH Q10a-T5b（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R9）：空闲的软触发工位一上膛就醒——
// 上膛之后马上推进来的帧约 1 ms 内被认领（只取帧请求：认领即回复，回复里的完成时刻就是认领那一刻）。原来没上膛时每轮 msleep(5)，
// 上膛落在小睡中间要等它睡完（系统时钟 15.6 ms 一跳时十几毫秒）；快相机几毫秒就出帧，这段直接加进整拍
TEST_CASE("Q10a-T5b idle software station wakes at once when armed: a frame pushed right after arming is claimed within about a millisecond") {
    REQUIRE(HalconEngine::init(nullptr));
    ReplyBox box;
    StationRunner runner(requestStation(QStringLiteral("位置W")), requestRegistry(), 1);
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    QThread::msleep(50);   // 20261013 ZJH 工作线程进入空闲
    std::vector<qint64> vecUs;   // 20261013 ZJH 每次：推帧 → 认领（回复的完成时刻）
    for (int k = 0; k < 30; ++k) {
        QThread::msleep(1 + k % 4);   // 20261013 ZJH 错开空闲等待的相位
        RunRequest req = armOnly(900 + static_cast<quint64>(k));
        req.bGrabOnly = true;   // 20261013 ZJH 认领即回复（不跑流程）
        const size_t nBefore = box.count();
        REQUIRE_MESSAGE(runner.requestRun(req, box.fn(), &strErr), strErr.toStdString());
        const qint64 nPushUs = quartz::foundation::nowUs();
        REQUIRE(runner.queue().push(makeFrame(900 + static_cast<quint64>(k), nPushUs)));
        REQUIRE(waitFor([&] { return box.count() > nBefore; }, 3000));
        const RunReply r = box.at(nBefore);
        REQUIRE(r.outcome == RunOutcome::Done);
        vecUs.push_back(r.rec.nDoneTsUs - nPushUs);
    }
    { QMutexLocker l(&box.mutex); box.vec.clear(); }   // 20261013 ZJH 放掉回复里带的帧
    // 20261013 ZJH 第二段：软触发上膛（IO / 通信 / 手动触发走这条）——触发函数里推帧，量「推帧 → 第一个节点开跑」
    Collector col;
    runner.setPublisher(col.publisher());
    std::atomic<qint64> nFirstNodeUs{0};   // 20261013 ZJH 这一轮第一个节点开跑的时刻（0 = 还没开跑）
    runner.setNodeStartFn([&nFirstNodeUs](quint64, const QString&) {
        qint64 nExpected = 0;
        nFirstNodeUs.compare_exchange_strong(nExpected, quartz::foundation::nowUs());
    });
    std::atomic<qint64> nPushUs{0};        // 20261013 ZJH 触发函数推帧的时刻
    std::atomic<quint64> nFrameId{950};
    runner.setTriggerFn([&runner, &nPushUs, &nFrameId] {
        const qint64 nNow = quartz::foundation::nowUs();
        nPushUs.store(nNow);
        return runner.queue().push(makeFrame(nFrameId.fetch_add(1), nNow));
    });
    std::vector<qint64> vecSoftUs;   // 20261013 ZJH 每次：推帧 → 第一个节点开跑
    for (int k = 0; k < 30; ++k) {
        QThread::msleep(1 + k % 4);   // 20261013 ZJH 错开空闲等待的相位
        nFirstNodeUs.store(0);
        const size_t nBefore = col.count();
        REQUIRE(runner.softTrigger(0));
        REQUIRE(waitFor([&] { return col.count() > nBefore; }, 3000));   // 20261013 ZJH 这一轮跑完发布了
        REQUIRE(nFirstNodeUs.load() > 0);
        vecSoftUs.push_back(nFirstNodeUs.load() - nPushUs.load());
    }
    CHECK(runner.stop() == quartz::foundation::StopResult::Clean);
    auto meanMaxMs = [](const std::vector<qint64>& v, double* pMaxMs) {
        qint64 nSum = 0;
        qint64 nMax = 0;
        for (qint64 n : v) {
            nSum += n;
            if (n > nMax) nMax = n;
        }
        *pMaxMs = static_cast<double>(nMax) / 1000.0;
        return static_cast<double>(nSum) / static_cast<double>(v.size()) / 1000.0;
    };
    double dMaxMs = 0.0;
    const double dMeanMs = meanMaxMs(vecUs, &dMaxMs);
    double dSoftMaxMs = 0.0;
    const double dSoftMeanMs = meanMaxMs(vecSoftUs, &dSoftMaxMs);
    INFO("request: mean ms = " << dMeanMs << ", max ms = " << dMaxMs << "; soft trigger: mean ms = " << dSoftMeanMs << ", max ms = " << dSoftMaxMs);
    CHECK(dMeanMs < 1.0);
    CHECK(dSoftMeanMs < 1.0);
}
