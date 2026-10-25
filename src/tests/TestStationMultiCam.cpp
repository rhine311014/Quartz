// 20261026 ZJH P2-c1：多相机检测工位（设计 docs/superpowers/specs/2026-10-26-quartz-p2c-multicam-design.md 裁定 P2c-1..4）——
// 图像源按「相机」挑这一轮里那台的帧；工位运行器凑组（每台一帧齐了跑一轮、陈帧丢、不齐出一条无帧 NG 并点名缺哪台）；
// 装配器给多相机软触发工位一下戳全部相机。
//
// 为什么非测不可：原来两台相机的帧交错进同一个队列、各跑一遍流程，流程里每个图像源拿到的都是同一帧——
// 「上相机看正面、下相机看反面」在一个工位里根本配不出来，而且一件出两条记录、PLC 收两次结果
#include <doctest/doctest.h>

#include "CameraPluginHost.h"
#include "Clock.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "StationFrameSource.h"   // 20261026 ZJH stationTriggerCameras
#include "StationRunner.h"
#include "ToolContext.h"
#include "TouchSample.h"          // 20261026 ZJH touchSourceImageOf（评审 I2）
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <functional>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using quartz::app::SolutionAssembler;

namespace {

// 20261026 ZJH 注册表：真插件（ImageSource 在里头），按进程只建一次
ToolRegistry& mcRegistry() {
    static ToolRegistry s_registry;   // 20261026 ZJH 进程内一份
    static bool s_bLoaded = false;    // 20261026 ZJH 插件装过没有
    if (!s_bLoaded) {   // 20261026 ZJH 头一回：从 exe 旁的 plugins/tools 装
        PluginHost host;   // 20261026 ZJH 插件宿主（装完即弃，注册表留着工厂）
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;   // 20261026 ZJH 记下
    }
    return s_registry;   // 20261026 ZJH 交回
}
// 20261026 ZJH 相机插件宿主（Fake 相机在里头），按进程只装一次
CameraPluginHost& mcCamHost() {
    static CameraPluginHost s_host;   // 20261026 ZJH 进程内一份（相机插件 DLL 加载后常驻）
    static bool s_bLoaded = false;    // 20261026 ZJH 装过没有
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }   // 20261026 ZJH 头一回装
    return s_host;   // 20261026 ZJH 交回
}
// 20261026 ZJH 等条件成立（10 ms 看一次），到时限交回最后一次的结论
bool mcWaitFor(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;   // 20261026 ZJH 计时
    t.start();
    while (t.elapsed() < nMs) {   // 20261026 ZJH 时限内反复看
        if (fn()) return true;     // 20261026 ZJH 成了
        QThread::msleep(10);       // 20261026 ZJH 让工位线程跑
    }
    return fn();   // 20261026 ZJH 到时限再看最后一次
}
// 20261026 ZJH 造一帧：相机名、图幅（两台相机图幅不同，按宽认出是哪台的）、时刻（可改：交回可写的帧，用例要打件号）
std::shared_ptr<Frame> camFrame(const QString& strCam, int nW, int nH, qint64 nTsUs = 0) {
    static std::atomic<quint64> s_nId{0};   // 20261026 ZJH 帧号（全用例递增）
    auto p = std::make_shared<Frame>();     // 20261026 ZJH 新帧
    p->nFrameId = ++s_nId;                  // 20261026 ZJH 帧号
    p->strCamera = strCam;                  // 20261026 ZJH 哪台相机
    p->nTsUs = nTsUs > 0 ? nTsUs : quartz::foundation::nowUs();   // 20261026 ZJH 时刻：给了用给的（造陈帧），没给用此刻
    p->hoImage.GenImageConst("byte", nW, nH);   // 20261026 ZJH 像素（全 0，按图幅认）
    return p;   // 20261026 ZJH 交回（可写）
}
// 20261026 ZJH 发布出来的记录（放掉帧；放之前记下主帧与同组第一台的图宽——按宽认出组里是哪一帧）
struct McRecords {
    QMutex mutex;                  // 20261026 ZJH 发布在工位线程、读在用例线程
    std::vector<RunRecord> vec;    // 20261026 ZJH 收到的记录（放掉帧）
    std::vector<qlonglong> vecMainW;   // 20261026 ZJH 主帧图宽（没帧 = -1）
    std::vector<qlonglong> vecPeerW;   // 20261026 ZJH 同组第一台的图宽（没有 = -1）
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            QMutexLocker l(&mutex);
            qlonglong nMain = -1;   // 20261026 ZJH 主帧图宽
            qlonglong nPeer = -1;   // 20261026 ZJH 同组第一台图宽
            if (r.pFrame && r.pFrame->hoImage.IsInitialized()) nMain = static_cast<qlonglong>(r.pFrame->hoImage.Width());
            if (r.pFrame && !r.pFrame->vecPeers.empty() && r.pFrame->vecPeers.front()) nPeer = static_cast<qlonglong>(r.pFrame->vecPeers.front()->hoImage.Width());
            RunRecord copy = r;          // 20261026 ZJH 拷一份
            copy.pFrame.reset();         // 20261026 ZJH 不囤帧（池块还回去）
            vec.push_back(copy);         // 20261026 ZJH 收下
            vecMainW.push_back(nMain);   // 20261026 ZJH 同序记图宽
            vecPeerW.push_back(nPeer);
        };
    }
    // 20261026 ZJH 第 i 条记录主帧的图宽
    qlonglong mainW(int i) {
        QMutexLocker l(&mutex);
        return vecMainW.at(static_cast<size_t>(i));
    }
    // 20261026 ZJH 第 i 条记录同组第一台的图宽
    qlonglong peerW(int i) {
        QMutexLocker l(&mutex);
        return vecPeerW.at(static_cast<size_t>(i));
    }
    // 20261026 ZJH 收到几条
    int count() {
        QMutexLocker l(&mutex);
        return static_cast<int>(vec.size());
    }
    // 20261026 ZJH 第 i 条（拷贝）
    RunRecord at(int i) {
        QMutexLocker l(&mutex);
        return vec.at(static_cast<size_t>(i));
    }
};
// 20261026 ZJH 记录里某个节点的报告（没有 = 空）
const NodeReport* mcNode(const RunRecord& r, const QString& strNode) {
    for (const NodeReport& nr : r.report.nodes) {   // 20261026 ZJH 按拓扑序
        if (nr.strName == strNode) return &nr;     // 20261026 ZJH 就是它
    }
    return nullptr;   // 20261026 ZJH 没跑这个节点
}
// 20261026 ZJH 两台相机的工位：图像源A 读 CamA、图像源B 读 CamB
StationDef twoCamStation(TriggerMode mode, int nTimeoutMs) {
    StationDef def;    // 20261026 ZJH 工位定义
    QString strErr;    // 20261026 ZJH 解析失败的原因
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "双相机", "cameras": ["CamA", "CamB"],
        "trigger": {"mode": "Software", "timeoutMs": 300},
        "queue": {"capacity": 8, "policy": "DropOldest", "maxAgeMs": 5000},
        "flow": {"nodes": [{"name": "图像源A", "type": "ImageSource", "params": {"camera": "CamA"}},
                           {"name": "图像源B", "type": "ImageSource", "params": {"camera": "CamB"}}], "edges": []}
    })").object(), &strErr));
    def.trigger = mode;                  // 20261026 ZJH 触发方式按用例
    def.nTriggerTimeoutMs = nTimeoutMs;  // 20261026 ZJH 等帧超时按用例
    return def;   // 20261026 ZJH 交回
}
// 20261026 ZJH 回复收集（回调在工位线程或撤销的调用线程上）
struct McReplies {
    QMutex mutex;                 // 20261026 ZJH 护 vec
    std::vector<RunReply> vec;    // 20261026 ZJH 收到的回复（放掉帧）
    RunReplyFn fn() {
        return [this](const RunReply& r) {
            QMutexLocker l(&mutex);
            RunReply copy = r;          // 20261026 ZJH 拷一份
            copy.rec.pFrame.reset();    // 20261026 ZJH 不囤帧
            vec.push_back(copy);        // 20261026 ZJH 收下
        };
    }
    // 20261026 ZJH 收到几条
    int count() {
        QMutexLocker l(&mutex);
        return static_cast<int>(vec.size());
    }
    // 20261026 ZJH 第 i 条（拷贝）
    RunReply at(int i) {
        QMutexLocker l(&mutex);
        return vec.at(static_cast<size_t>(i));
    }
};

}   // namespace

TEST_CASE("P2-c1 image source camera: picks the frame of its camera from the group (empty = the main frame), a missing camera is a bad input naming it; an unnamed single frame (trial image) still works; the camera key is saved only when set") {
    REQUIRE(HalconEngine::init(nullptr));
    std::unique_ptr<ITool> pTool = mcRegistry().create(QStringLiteral("ImageSource"));
    REQUIRE(pTool);
    // 20261026 ZJH 组帧：主帧 CamA 100×80，同组 CamB 64×48
    auto pMain = std::make_shared<Frame>(*camFrame(QStringLiteral("CamA"), 100, 80));
    pMain->vecPeers.push_back(camFrame(QStringLiteral("CamB"), 64, 48));
    ResultTable table;
    RunContext rc;
    rc.frame = pMain;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("图像源");
    QString strErr;
    auto fnWidthFor = [&](const QString& strCam) -> qlonglong {
        ParamSet ps;
        ps.set(QStringLiteral("camera"), strCam);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        ctx.strError.clear();
        if (pTool->run(ctx) != ToolStatus::Ok) return -1;
        return table.scalar(QStringLiteral("图像源.width"))[0].toLongLong();
    };
    CHECK(fnWidthFor(QString()) == 100);                 // 20261026 ZJH 空 = 主帧（工位第一台）
    CHECK(fnWidthFor(QStringLiteral("CamA")) == 100);
    CHECK(fnWidthFor(QStringLiteral("CamB")) == 64);     // 20261026 ZJH 同组里那台
    CHECK(fnWidthFor(QStringLiteral("CamC")) == -1);     // 20261026 ZJH 这一轮没有它的图
    CHECK(ctx.strError.contains(QStringLiteral("CamC")));
    // 20261026 ZJH 来源不明的单帧（编辑区拿盘上图试跑：没有相机名、没有同组）：照用
    rc.frame = camFrame(QString(), 32, 24);
    CHECK(fnWidthFor(QStringLiteral("CamB")) == 32);
    // 20261026 ZJH 有名字的单帧、名字对不上：报错（配错了相机要看得见）
    rc.frame = camFrame(QStringLiteral("CamA"), 32, 24);
    CHECK(fnWidthFor(QStringLiteral("CamB")) == -1);
    // 20261026 ZJH 存盘：没设相机不写这个键（老方案逐字节不变），设了写
    ParamSet psEmpty;
    REQUIRE(pTool->applyParams(psEmpty, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK_FALSE(o.contains(QStringLiteral("camera")));
    ParamSet psB;
    psB.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    REQUIRE(pTool->applyParams(psB, &strErr));
    QJsonObject oB;
    pTool->save(oB);
    CHECK(oB.value(QStringLiteral("camera")).toString() == QStringLiteral("CamB"));
    std::unique_ptr<ITool> pOther = mcRegistry().create(QStringLiteral("ImageSource"));
    pOther->load(oB);
    QJsonObject oB2;
    pOther->save(oB2);
    CHECK(oB2 == oB);
}

TEST_CASE("P2-c1 station grouping on request: one run per trigger with both cameras' frames, each image source sees its own camera; a stale frame from before the arm is dropped; a camera that never comes times out naming it") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(twoCamStation(TriggerMode::Software, 400), mcRegistry());
    McRecords recs;
    runner.setPublisher(recs.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    McReplies replies;
    RunRequest req;
    req.nReqId = 1;
    req.bFire = false;   // 20261026 ZJH 帧由用例推
    req.lstCaptureNodes = {QStringLiteral("图像源A"), QStringLiteral("图像源B")};
    REQUIRE_MESSAGE(runner.requestRun(req, replies.fn(), &strErr), strErr.toStdString());
    runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));    // 20261026 ZJH 先到的是 B
    runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80));
    REQUIRE(mcWaitFor([&] { return replies.count() == 1; }, 3000));
    RunReply r1 = replies.at(0);
    CHECK(r1.outcome == RunOutcome::Done);
    CHECK(r1.scalars.value(QStringLiteral("图像源A.width")).value(0).toLongLong() == 100);
    CHECK(r1.scalars.value(QStringLiteral("图像源B.width")).value(0).toLongLong() == 64);
    QThread::msleep(150);
    CHECK(recs.count() == 1);   // 20261026 ZJH 一次触发一条记录（原来两台各跑一遍、出两条）
    // 20261026 ZJH 陈帧：A 的时刻早于上膛（上膛前就到了），B 新——凑不齐，到截止判超时、点名 CamA
    const qint64 nBefore = quartz::foundation::nowUs();
    QThread::msleep(5);
    req.nReqId = 2;
    REQUIRE_MESSAGE(runner.requestRun(req, replies.fn(), &strErr), strErr.toStdString());
    runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80, nBefore));
    runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));
    REQUIRE(mcWaitFor([&] { return replies.count() == 2; }, 3000));
    RunReply r2 = replies.at(1);
    CHECK(r2.outcome == RunOutcome::Timeout);
    CHECK(r2.strErr.contains(QStringLiteral("CamA")));
    CHECK_FALSE(r2.strErr.contains(QStringLiteral("CamB")));
    CHECK(runner.stats().nStaleDropped >= 1);
    // 20261026 ZJH 只来了 A：截止判超时、点名 CamB；超时记录照常发布（无帧 NG）
    req.nReqId = 3;
    REQUIRE_MESSAGE(runner.requestRun(req, replies.fn(), &strErr), strErr.toStdString());
    runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80));
    REQUIRE(mcWaitFor([&] { return replies.count() == 3; }, 3000));
    RunReply r3 = replies.at(2);
    CHECK(r3.outcome == RunOutcome::Timeout);
    CHECK(r3.strErr.contains(QStringLiteral("CamB")));
    REQUIRE(mcWaitFor([&] { return recs.count() == 3; }, 3000));
    CHECK_FALSE(recs.at(2).bHasFrame);
    // 20261026 ZJH 上一膛剩下的 A 不带进下一膛：再来一次只推 B，不该凑成一组
    req.nReqId = 4;
    REQUIRE_MESSAGE(runner.requestRun(req, replies.fn(), &strErr), strErr.toStdString());
    runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));
    REQUIRE(mcWaitFor([&] { return replies.count() == 4; }, 3000));
    CHECK(replies.at(3).outcome == RunOutcome::Timeout);
    runner.stop();
}

TEST_CASE("P2-c1 station grouping, continuous: a pair runs once, a repeated camera replaces its older frame, a frame of a foreign camera is ignored, a group that stays incomplete past max(1 s, timeout) is published as a frameless NG") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(twoCamStation(TriggerMode::Continuous, 200), mcRegistry());
    McRecords recs;
    runner.setPublisher(recs.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80));
    runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));
    REQUIRE(mcWaitFor([&] { return recs.count() == 1; }, 3000));
    RunRecord r1 = recs.at(0);
    CHECK(r1.bHasFrame);
    const NodeReport* pA = mcNode(r1, QStringLiteral("图像源A"));
    const NodeReport* pB = mcNode(r1, QStringLiteral("图像源B"));
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK_MESSAGE(pA->status == ToolStatus::Ok, pA->strErr.toStdString());
    CHECK_MESSAGE(pB->status == ToolStatus::Ok, pB->strErr.toStdString());
    // 20261026 ZJH A 来两帧、外来相机一帧、B 一帧：只跑一轮
    runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80));
    runner.queue().push(camFrame(QStringLiteral("CamX"), 10, 10));
    runner.queue().push(camFrame(QStringLiteral("CamA"), 50, 40));   // 20261026 ZJH 第二帧 A 图幅不同：组里要留的是它（最新的）
    runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));
    REQUIRE(mcWaitFor([&] { return recs.count() == 2; }, 3000));
    QThread::msleep(150);
    CHECK(recs.count() == 2);
    CHECK(recs.at(1).bHasFrame);
    CHECK(recs.mainW(1) == 50);   // 20261026 ZJH 同一台再来一帧换掉旧的
    CHECK(recs.peerW(1) == 64);   // 20261026 ZJH 同组挂的是 B
    // 20261026 ZJH 只有 A（帧上打了件号 77）：1 s 之前不出、过了出一条无帧 NG，带这一件的号
    auto pLone = camFrame(QStringLiteral("CamA"), 100, 80);
    pLone->nPartNo = 77;
    runner.queue().push(pLone);
    pLone.reset();
    QThread::msleep(400);   // 20261026 ZJH 评审 I3：离 1 s 留足余量（高负载下不误红）
    CHECK(recs.count() == 2);
    REQUIRE(mcWaitFor([&] { return recs.count() == 3; }, 3000));
    CHECK_FALSE(recs.at(2).bHasFrame);
    CHECK_FALSE(recs.at(2).bOk);
    CHECK(recs.at(2).nPartNo == 77);
    CHECK(runner.stats().nTimeouts == 1);
    runner.stop();
}

TEST_CASE("P2-c1 station grouping, edges: an aborted request leaves no frame for the next arm; a plain software trigger drops a stale frame queued before it; a two-camera hardware station records no missed parts per dropped frame; a file-source station with two cameras does not group") {
    REQUIRE(HalconEngine::init(nullptr));
    QString strErr;
    {
        // 20261026 ZJH 放弃的请求：A 到了、请求被撤；下一膛只来 B——不该和上一膛的 A 凑成一组
        StationRunner runner(twoCamStation(TriggerMode::Software, 300), mcRegistry());
        REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
        McReplies replies;
        RunRequest req;
        req.nReqId = 11;
        req.bFire = false;
        REQUIRE_MESSAGE(runner.requestRun(req, replies.fn(), &strErr), strErr.toStdString());
        runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80));
        QThread::msleep(150);   // 20261026 ZJH 工位线程把 A 放进组
        runner.abortRequest(11);
        REQUIRE(mcWaitFor([&] { return replies.count() == 1; }, 3000));
        CHECK(replies.at(0).outcome == RunOutcome::Aborted);
        req.nReqId = 12;
        REQUIRE_MESSAGE(runner.requestRun(req, replies.fn(), &strErr), strErr.toStdString());
        runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));
        REQUIRE(mcWaitFor([&] { return replies.count() == 2; }, 3000));
        CHECK(replies.at(1).outcome == RunOutcome::Timeout);
        runner.stop();
    }
    {
        // 20261026 ZJH 普通软触发：触发之前队列里就躺着一帧陈的 B（30 宽）；触发推新的 A、B——组里挂的是新 B（64 宽）
        StationRunner runner(twoCamStation(TriggerMode::Software, 1000), mcRegistry());
        McRecords recs;
        runner.setPublisher(recs.publisher());
        REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
        runner.queue().push(camFrame(QStringLiteral("CamB"), 30, 20));   // 20261026 ZJH 上膛之前到的
        QThread::msleep(5);
        runner.setTriggerFn([&runner] {
            runner.queue().push(camFrame(QStringLiteral("CamA"), 100, 80));
            runner.queue().push(camFrame(QStringLiteral("CamB"), 64, 48));
            return true;
        });
        REQUIRE(runner.softTrigger(5));
        REQUIRE(mcWaitFor([&] { return recs.count() == 1; }, 3000));
        CHECK(recs.at(0).bHasFrame);
        CHECK(recs.peerW(0) == 64);
        runner.setTriggerFn(StationRunner::TriggerFn());
        runner.stop();
    }
    {
        // 20261026 ZJH 硬触发：单相机工位开得了漏检记录，两台相机的不开（一台丢帧那一组凑不齐，出一条无帧 NG，同一件不记两次）
        StationRunner runnerTwo(twoCamStation(TriggerMode::Hardware, 300), mcRegistry());
        runnerTwo.setMissedPartRecords(true);
        CHECK_FALSE(runnerTwo.missedPartRecords());
        StationDef defOne = twoCamStation(TriggerMode::Hardware, 300);
        defOne.lstCameras = {QStringLiteral("CamA")};
        StationRunner runnerOne(defOne, mcRegistry());
        runnerOne.setMissedPartRecords(true);
        CHECK(runnerOne.missedPartRecords());
    }
    {
        // 20261026 ZJH 文件来源的工位（帧来自节拍器、相机名是「文件回放」）配了两台相机：不凑组，来一帧跑一轮
        StationDef def = twoCamStation(TriggerMode::Continuous, 300);
        for (FlowNode& n : def.flow.nodes) {
            n.params.set(QStringLiteral("source"), QStringLiteral("file"));
            n.params.set(QStringLiteral("imageFile"), QStringLiteral("C:/no/such/p2c1.png"));
        }
        StationRunner runner(def, mcRegistry());
        McRecords recs;
        runner.setPublisher(recs.publisher());
        REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
        runner.queue().push(camFrame(QStringLiteral("文件回放"), 10, 10));
        CHECK(mcWaitFor([&] { return recs.count() == 1; }, 3000));
        runner.stop();
    }
}

TEST_CASE("P2-c1 assembler: a software trigger on a two-camera station fires both cameras and gives one record where both image sources found their camera") {
    REQUIRE(HalconEngine::init(nullptr));
    McRecords recs;
    SolutionAssembler assembler(mcRegistry(), &mcCamHost());
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"name": "双相机",
        "cameras": {"CamA": {"brand": "Fake", "poolBlocks": 6}, "CamB": {"brand": "Fake", "poolBlocks": 6}},
        "stations": [{"name": "双相机", "cameras": ["CamA", "CamB"], "trigger": {"mode": "Software", "timeoutMs": 2000},
            "flow": {"nodes": [{"name": "图像源A", "type": "ImageSource", "params": {"camera": "CamA"}},
                               {"name": "图像源B", "type": "ImageSource", "params": {"camera": "CamB"}}], "edges": []}}]})").object(), &strErr),
                    strErr.toStdString());
    SimCameraConfig camTemplate;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(recs.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pRunner = assembler.runner(QStringLiteral("双相机"));
    REQUIRE(pRunner != nullptr);
    REQUIRE(mcWaitFor([&] { return pRunner->softTrigger(7); }, 3000));
    REQUIRE(mcWaitFor([&] { return recs.count() >= 1; }, 5000));
    QThread::msleep(300);
    CHECK(recs.count() == 1);   // 20261026 ZJH 一件一条
    RunRecord r = recs.at(0);
    CHECK(r.nPartNo == 7);
    CHECK(r.bHasFrame);
    const NodeReport* pA = mcNode(r, QStringLiteral("图像源A"));
    const NodeReport* pB = mcNode(r, QStringLiteral("图像源B"));
    REQUIRE(pA != nullptr);
    REQUIRE(pB != nullptr);
    CHECK_MESSAGE(pA->status == ToolStatus::Ok, pA->strErr.toStdString());
    CHECK_MESSAGE(pB->status == ToolStatus::Ok, pB->strErr.toStdString());
    assembler.stopAll();
}

TEST_CASE("P2-c1 review S2: a hardware two-camera station pairs by part — a camera repeating before the other arrived flushes the earlier part as a frameless NG, a part-number mismatch never pairs across parts, a late frame of a part already flushed is dropped") {
    REQUIRE(HalconEngine::init(nullptr));
    StationRunner runner(twoCamStation(TriggerMode::Hardware, 200), mcRegistry());
    McRecords recs;
    runner.setPublisher(recs.publisher());
    QString strErr;
    REQUIRE_MESSAGE(runner.start(&strErr), strErr.toStdString());
    // 20261026 ZJH 造一帧带件号的
    auto fnPart = [](const QString& strCam, int nW, quint64 nPart) {
        auto p = camFrame(strCam, nW, 40);
        p->nPartNo = nPart;
        return p;
    };
    // 20261026 ZJH 第 1 件 B 丢了：A1、A2、B2 → 第 1 件一条无帧 NG（缺 CamB）、第 2 件正常跑一轮
    runner.queue().push(fnPart(QStringLiteral("CamA"), 100, 1));
    runner.queue().push(fnPart(QStringLiteral("CamA"), 101, 2));
    runner.queue().push(fnPart(QStringLiteral("CamB"), 64, 2));
    REQUIRE(mcWaitFor([&] { return recs.count() == 2; }, 3000));
    CHECK_FALSE(recs.at(0).bHasFrame);
    CHECK(recs.at(0).nPartNo == 1);
    CHECK(recs.at(1).bHasFrame);
    CHECK(recs.at(1).nPartNo == 2);
    CHECK(recs.mainW(1) == 101);   // 20261026 ZJH 跑的是第 2 件那一帧 A
    // 20261026 ZJH 第 1 件的 B 晚到：已经按 NG 出过——丢掉，不再开组、不再出第二条
    runner.queue().push(fnPart(QStringLiteral("CamB"), 64, 1));
    // 20261026 ZJH 第 3 件 B 丢了、第 4 件 A 丢了：A3、B4 件号对不上——不配成一件；A3 那件按 NG 出掉，B4 等它的 A
    runner.queue().push(fnPart(QStringLiteral("CamA"), 100, 3));
    runner.queue().push(fnPart(QStringLiteral("CamB"), 64, 4));
    REQUIRE(mcWaitFor([&] { return recs.count() == 3; }, 3000));
    CHECK_FALSE(recs.at(2).bHasFrame);
    CHECK(recs.at(2).nPartNo == 3);
    runner.queue().push(fnPart(QStringLiteral("CamA"), 100, 4));
    REQUIRE(mcWaitFor([&] { return recs.count() == 4; }, 3000));
    CHECK(recs.at(3).bHasFrame);
    CHECK(recs.at(3).nPartNo == 4);
    QThread::msleep(1300);   // 20261026 ZJH 晚到的第 1 件 B 若开了组，过 1 s 会再出一条 NG
    CHECK(recs.count() == 4);
    // 20261026 ZJH 帧上没有件号：A 连来两帧（中间 B 丢了）——前一件按 NG 出掉，后一帧与随后的 B 成一件
    runner.queue().push(fnPart(QStringLiteral("CamA"), 100, 0));
    runner.queue().push(fnPart(QStringLiteral("CamA"), 102, 0));
    runner.queue().push(fnPart(QStringLiteral("CamB"), 64, 0));
    REQUIRE(mcWaitFor([&] { return recs.count() == 6; }, 3000));
    CHECK_FALSE(recs.at(4).bHasFrame);   // 20261026 ZJH 前一件
    CHECK(recs.at(5).bHasFrame);         // 20261026 ZJH 后一件
    CHECK(recs.mainW(5) == 102);         // 20261026 ZJH 用的是后来那一帧 A
    runner.stop();
}

TEST_CASE("P2-c1 review I1: the cameras a station fires per trigger — duplicates and blanks dropped, first camera kept first; a multi-frame capture station fires only its first camera; a file-source station fires none") {
    StationDef def = twoCamStation(TriggerMode::Software, 300);
    def.lstCameras = {QStringLiteral("CamB"), QString(), QStringLiteral("CamA"), QStringLiteral("CamB")};
    CHECK(stationTriggerCameras(def) == QStringList{QStringLiteral("CamB"), QStringLiteral("CamA")});
    StationDef defCap = def;
    defCap.vecCaptureSteps.resize(2);   // 20261026 ZJH 多帧采集（两步）
    CHECK(stationTriggerCameras(defCap) == QStringList{QStringLiteral("CamB")});
    StationDef defFile = def;
    for (FlowNode& n : defFile.flow.nodes) n.params.set(QStringLiteral("source"), QStringLiteral("folder"));
    CHECK(stationTriggerCameras(defFile).isEmpty());
}

TEST_CASE("P2-c1 review I2: sampling without a trial run takes the pixels of the image source's own camera from the shown frame (not the main camera's); a camera not in the frame refuses; a static picture is used as is") {
    REQUIRE(HalconEngine::init(nullptr));
    auto pMain = std::make_shared<Frame>(*camFrame(QStringLiteral("CamA"), 100, 80));
    pMain->vecPeers.push_back(camFrame(QStringLiteral("CamB"), 64, 48));
    QString strWhy;
    QVariantMap mapSrc;   // 20261026 ZJH 图像源参数（相机来源）
    mapSrc.insert(QStringLiteral("camera"), QStringLiteral("CamB"));
    HalconCpp::HImage ho = quartz::vision::touch::touchSourceImageOf(pMain.get(), pMain->hoImage, mapSrc, &strWhy);
    REQUIRE(ho.IsInitialized());
    CHECK(ho.Width() == 64);   // 20261026 ZJH 第二台的像素
    mapSrc.insert(QStringLiteral("camera"), QString());
    ho = quartz::vision::touch::touchSourceImageOf(pMain.get(), pMain->hoImage, mapSrc, &strWhy);
    REQUIRE(ho.IsInitialized());
    CHECK(ho.Width() == 100);   // 20261026 ZJH 空 = 主帧（画面底图）
    mapSrc.insert(QStringLiteral("camera"), QStringLiteral("CamC"));
    ho = quartz::vision::touch::touchSourceImageOf(pMain.get(), pMain->hoImage, mapSrc, &strWhy);
    CHECK_FALSE(ho.IsInitialized());
    CHECK(strWhy.contains(QStringLiteral("CamC")));
    HalconCpp::HImage hoStatic;   // 20261026 ZJH 静态图：没有帧可挑，照用底图
    hoStatic.GenImageConst("byte", 30, 20);
    ho = quartz::vision::touch::touchSourceImageOf(nullptr, hoStatic, mapSrc, &strWhy);
    REQUIRE(ho.IsInitialized());
    CHECK(ho.Width() == 30);
}
