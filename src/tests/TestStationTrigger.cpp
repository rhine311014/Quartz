// 20261011 ZJH Q2d-T7：内置工具「触发工位」（设计 docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md §3）。
// 一个工位跑到它，按本件件号软触发本机另一个工位跑一轮（MERLIC「工具也能由别的工具流程触发」在 Quartz 的对应：工位 = 工具流程）。
//
// 为什么非测不可：
//   · 成环（A 触发 B、B 又触发 A）在运行时不会报错，而是两个工位你一下我一下永远跑下去——必须在改流程 / 改目标 / 装配时就拒；
//   · 试跑绝不能真触发产线工位（与 PLC 写同一条底线），只能记「本来要触发谁」；
//   · 目标没收下（没在跑、上一件没跑完、不是软触发）不排队，必须当场报失败，不能静默丢一件。
#include <doctest/doctest.h>

#include "BuiltinTools.h"
#include "CameraPluginHost.h"
#include "HalconEngine.h"
#include "LinkConfig.h"
#include "NodeRefCheck.h"   // 20261011 ZJH Q2d-T8：没填目标的体检提醒
#include "PluginCamera.h"
#include "PluginHost.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "TrialComm.h"
#include "TriggerStationTool.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QMutex>
#include <QThread>
#include <functional>
#include <vector>

using namespace quartz::vision;
using quartz::app::SolutionAssembler;

namespace {

CameraPluginHost& trigCamHost() {
    static CameraPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")); s_bLoaded = true; }
    return s_host;
}
// 20261011 ZJH 注册表：插件 + 内置的流程工具（与组合根同口径）
ToolRegistry& trigRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        QString strErr;
        REQUIRE_MESSAGE(registerBuiltinFlowTools(s_registry, &strErr), strErr.toStdString());
        s_bLoaded = true;
    }
    return s_registry;
}
bool waitFor(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (fn()) return true;
        QThread::msleep(10);
    }
    return fn();
}
// 20261011 ZJH 发布出来的记录（工位、件号、结论、节点报告）
struct TrigRecords {
    QMutex mutex;
    std::vector<RunRecord> vec;
    RecordPublisher publisher() {
        return [this](const RunRecord& r) {
            QMutexLocker l(&mutex);
            RunRecord copy = r;
            copy.pFrame.reset();   // 20261011 ZJH 不囤帧（池块还回去）
            vec.push_back(copy);
        };
    }
    bool has(const QString& strStation, quint64 nPartNo, RunRecord* pOut = nullptr) {
        QMutexLocker l(&mutex);
        for (const RunRecord& r : vec) {
            if (r.strStation == strStation && r.nPartNo == nPartNo) {
                if (pOut) *pOut = r;
                return true;
            }
        }
        return false;
    }
};
// 20261011 ZJH 两个软触发工位：工位A（模板 → 触发 → 工位B）、工位B（模板）
const char* kTwoStations = R"({"name": "触发工位",
    "cameras": {"CamA": {"brand": "Fake", "poolBlocks": 6}, "CamB": {"brand": "Fake", "poolBlocks": 6}},
    "stations": [
        {"name": "工位A", "cameras": ["CamA"], "trigger": {"mode": "Software", "timeoutMs": 2000},
         "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}},
                            {"name": "触发", "type": "TriggerStation", "params": {"target": "工位B"}}],
                  "edges": [{"from": "模板", "to": "触发"}]}},
        {"name": "工位B", "cameras": ["CamB"], "trigger": {"mode": "Software", "timeoutMs": 2000},
         "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}}]})";

Solution twoStations() {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(QByteArray(kTwoStations)).object(), &strErr), strErr.toStdString());
    return sol;
}
// 20261011 ZJH 某条记录里某个节点的报告
const NodeReport* nodeOf(const RunRecord& r, const QString& strNode) {
    for (const NodeReport& nr : r.report.nodes) {
        if (nr.strName == strNode) return &nr;
    }
    return nullptr;
}
// 20261011 ZJH 只实现三个纯虚函数的通信访问：triggerStation 用接口的缺省实现
class BareComm final : public quartz::abi::ICommAccess {
public:
    bool readWords(const QString&, int, int, QVector<quint16>*, QString*) override { return false; }
    bool writeWords(const QString&, int, const QVector<quint16>&, QString*) override { return false; }
    bool sendBytes(const QString&, const QByteArray&, QString*) override { return false; }
};

}   // namespace

TEST_CASE("Q2d-T7 触发工位：工位A 跑到它，工位B 按同一件号跑一轮") {
    REQUIRE(HalconEngine::init(nullptr));
    TrigRecords rec;   // 20261011 ZJH 回调写入目标声明在装配器之前
    SolutionAssembler assembler(trigRegistry(), &trigCamHost());
    Solution sol = twoStations();
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pA = assembler.runner(QStringLiteral("工位A"));
    REQUIRE(pA != nullptr);
    REQUIRE(waitFor([&] { return pA->softTrigger(42); }, 3000));
    RunRecord ra;
    RunRecord rb;
    CHECK(waitFor([&] { return rec.has(QStringLiteral("工位A"), 42, &ra); }, 5000));
    CHECK(waitFor([&] { return rec.has(QStringLiteral("工位B"), 42, &rb); }, 5000));   // 20261011 ZJH 同一件号
    const NodeReport* pTrig = nodeOf(ra, QStringLiteral("触发"));
    REQUIRE(pTrig != nullptr);
    CHECK_MESSAGE(pTrig->status == quartz::abi::ToolStatus::Ok, pTrig->strErr.toStdString());
    assembler.stopAll();
}

TEST_CASE("Q2d-T7 目标没收下（工位B 没在跑）：工位A 的触发节点失败，原因点名目标，不排队") {
    REQUIRE(HalconEngine::init(nullptr));
    TrigRecords rec;
    SolutionAssembler assembler(trigRegistry(), &trigCamHost());
    Solution sol = twoStations();
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pB = assembler.runner(QStringLiteral("工位B"));
    REQUIRE(pB != nullptr);
    pB->stop();   // 20261011 ZJH 目标停了：软触发不收
    StationRunner* pA = assembler.runner(QStringLiteral("工位A"));
    REQUIRE(pA != nullptr);
    REQUIRE(waitFor([&] { return pA->softTrigger(43); }, 3000));
    RunRecord ra;
    REQUIRE(waitFor([&] { return rec.has(QStringLiteral("工位A"), 43, &ra); }, 5000));
    const NodeReport* pTrig = nodeOf(ra, QStringLiteral("触发"));
    REQUIRE(pTrig != nullptr);
    CHECK(pTrig->status == quartz::abi::ToolStatus::Failed);
    CHECK(pTrig->strErr.contains(QStringLiteral("工位B")));
    CHECK_FALSE(ra.bOk);
    CHECK_FALSE(rec.has(QStringLiteral("工位B"), 43));
    assembler.stopAll();
}

TEST_CASE("Q2d-T7 方案检查：触发自己、目标不在、目标不是软触发、成环都点名；合法的放行；没填目标不算方案错误（体检提醒）") {
    Solution sol = twoStations();
    CHECK(sol.stationTriggerProblem().isEmpty());
    {
        // 20261011 ZJH Q2d-T8 裁定：刚从工具库插进来的触发工位目标是空的——算方案错误就插不进去。不触发任何工位，体检挂提醒
        Solution s = sol;
        s.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.set(QStringLiteral("target"), QString());
        CHECK(s.stationTriggerProblem().isEmpty());
        bool bWarned = false;
        for (const RefIssue& issue : checkNodeRefs(s.station(QStringLiteral("工位A"))->flow, trigRegistry())) {
            if (issue.code == RefIssueCode::TriggerTargetEmpty && issue.strNode == QStringLiteral("触发")) bWarned = issue.level == RefIssueLevel::Warning;
        }
        CHECK(bWarned);
    }
    {
        Solution s = sol;
        s.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.set(QStringLiteral("target"), QStringLiteral("工位A"));
        CHECK(s.stationTriggerProblem().contains(QStringLiteral("自己")));
    }
    {
        Solution s = sol;
        s.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.set(QStringLiteral("target"), QStringLiteral("没有这个"));
        CHECK(s.stationTriggerProblem().contains(QStringLiteral("没有这个")));
    }
    {
        Solution s = sol;
        s.station(QStringLiteral("工位B"))->trigger = TriggerMode::Continuous;
        CHECK(s.stationTriggerProblem().contains(QStringLiteral("软触发")));
    }
    {
        Solution s = sol;   // 20261011 ZJH 工位B 也放一个触发工位指回工位A：成环
        FlowNode back;
        back.strName = QStringLiteral("回触发");
        back.strType = QString::fromLatin1(kTriggerStationType);
        back.params.set(QStringLiteral("target"), QStringLiteral("工位A"));
        s.station(QStringLiteral("工位B"))->flow.nodes << back;
        const QString strProblem = s.stationTriggerProblem();
        CHECK(strProblem.contains(QStringLiteral("成环")));
        CHECK(strProblem.contains(QStringLiteral("工位A")));
        CHECK(strProblem.contains(QStringLiteral("工位B")));
    }
    {
        Solution s = sol;   // 20261011 ZJH 停用的触发工位不算（它不跑）——指着自己也不拦
        s.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.set(QStringLiteral("target"), QStringLiteral("工位A"));
        s.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->bEnabled = false;
        CHECK(s.stationTriggerProblem().isEmpty());
    }
}

TEST_CASE("Q2d-T7 改流程 / 改目标时就拒：replaceFlow 与 setParam 不让成环落进方案") {
    Solution sol = twoStations();
    Flow flowB = sol.station(QStringLiteral("工位B"))->flow;
    FlowNode back;
    back.strName = QStringLiteral("回触发");
    back.strType = QString::fromLatin1(kTriggerStationType);
    back.params.set(QStringLiteral("target"), QStringLiteral("工位A"));
    flowB.nodes << back;
    QString strErr;
    CHECK_FALSE(sol.replaceFlow(QStringLiteral("工位B"), flowB, trigRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("成环")));
    CHECK(sol.station(QStringLiteral("工位B"))->flow.nodes.size() == 1);   // 20261011 ZJH 一个字节没动
    back.params.set(QStringLiteral("target"), QStringLiteral("工位B"));        // 20261011 ZJH 先挂一个指自己的……
    back.bEnabled = false;                                                    //            停用的（不跑、不查）
    flowB = sol.station(QStringLiteral("工位B"))->flow;
    flowB.nodes << back;
    REQUIRE_MESSAGE(sol.replaceFlow(QStringLiteral("工位B"), flowB, trigRegistry(), &strErr), strErr.toStdString());
    CHECK_FALSE(sol.setParam(QStringLiteral("工位A"), QStringLiteral("触发"), QStringLiteral("target"), QStringLiteral("工位A"), trigRegistry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("自己")));
    CHECK(sol.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.value(QStringLiteral("target")).toString() == QStringLiteral("工位B"));
}

TEST_CASE("Q2d-T7 装配时就拒：方案里的触发工位成环，build 失败并点名") {
    REQUIRE(HalconEngine::init(nullptr));
    SolutionAssembler assembler(trigRegistry(), &trigCamHost());
    Solution sol = twoStations();
    FlowNode back;
    back.strName = QStringLiteral("回触发");
    back.strType = QString::fromLatin1(kTriggerStationType);
    back.params.set(QStringLiteral("target"), QStringLiteral("工位A"));
    sol.station(QStringLiteral("工位B"))->flow.nodes << back;
    SimCameraConfig camTemplate;
    QString strErr;
    CHECK_FALSE(assembler.build(sol, camTemplate, &strErr));
    CHECK(strErr.contains(QStringLiteral("成环")));
}

TEST_CASE("Q2d-T7 试跑只记录「本来要触发谁」，不真触发；接口缺省实现说不支持；主从只在主站跑") {
    quartz::ui::TrialCommAccess trial(quartz::ui::TrialCommPlan{}, QStringLiteral("工位A"));
    trial.setNode(QStringLiteral("触发"));
    QString strErr;
    CHECK(trial.triggerStation(QStringLiteral("工位B"), 7, &strErr));
    REQUIRE(trial.outputs().size() == 1);
    const quartz::ui::TrialOutput& out = trial.outputs().at(0);
    CHECK(out.kind == quartz::ui::TrialOutput::Kind::TriggerStation);
    CHECK(out.strChannel == QStringLiteral("工位B"));
    CHECK(out.nPartNo == 7u);
    CHECK_FALSE(out.bLive);
    CHECK(quartz::ui::describeTrialOutput(out).contains(QStringLiteral("工位B")));
    BareComm bare;
    CHECK_FALSE(bare.triggerStation(QStringLiteral("工位B"), 1, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(quartz::link::isMasterOnlyTool(QString::fromLatin1(kTriggerStationType)));
}

TEST_CASE("Q2d 评审 A-C1：目标正在等帧时再触发它——收不下，也不改写它正在等的那一件的件号") {
    REQUIRE(HalconEngine::init(nullptr));
    TrigRecords rec;   // 20261011 ZJH 回调写入目标声明在装配器之前
    SolutionAssembler assembler(trigRegistry(), &trigCamHost());
    Solution sol = twoStations();
    sol.station(QStringLiteral("工位B"))->nTriggerTimeoutMs = 300;   // 20261011 ZJH 等帧超时短：用超时那条记录看件号
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pB = assembler.runner(QStringLiteral("工位B"));
    REQUIRE(pB != nullptr);
    pB->setTriggerFn([] { return true; });   // 20261011 ZJH 相机不出帧：B 真在等第 41 件的帧（忙）
    REQUIRE(waitFor([&] { return pB->softTrigger(41); }, 3000));
    CHECK_FALSE(pB->softTrigger(42));          // 20261011 ZJH 忙：不收
    RunRecord rb;
    CHECK(waitFor([&] { return rec.has(QStringLiteral("工位B"), 41, &rb); }, 3000));   // 20261011 ZJH 超时那条记的还是第 41 件
    CHECK_FALSE(rec.has(QStringLiteral("工位B"), 42));                                 // 20261011 ZJH 原来：输家把件号盖成 42
    assembler.stopAll();
}

TEST_CASE("Q2d 评审 A-I1：方案原有一个触发问题时，改流程带进的新成环照样拒；只给出问题的触发节点改名不算新问题") {
    Solution sol = twoStations();
    sol.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.set(QStringLiteral("target"), QStringLiteral("没有这个"));   // 20261011 ZJH 原有问题
    FlowNode t2;   // 20261011 ZJH 工位A 再放一个合法的：触发工位B
    t2.strName = QStringLiteral("触发2");
    t2.strType = QString::fromLatin1(kTriggerStationType);
    t2.params.set(QStringLiteral("target"), QStringLiteral("工位B"));
    sol.station(QStringLiteral("工位A"))->flow.nodes << t2;
    REQUIRE(sol.stationTriggerProblem().contains(QStringLiteral("没有这个")));
    // 20261011 ZJH ① 工位B 加一个指回工位A 的：成环（新问题）——要拒，即使第一条问题还是那个原有的
    Flow flowB = sol.station(QStringLiteral("工位B"))->flow;
    FlowNode back;
    back.strName = QStringLiteral("回触发");
    back.strType = QString::fromLatin1(kTriggerStationType);
    back.params.set(QStringLiteral("target"), QStringLiteral("工位A"));
    flowB.nodes << back;
    QString strErr;
    CHECK_FALSE(sol.replaceFlow(QStringLiteral("工位B"), flowB, trigRegistry(), &strErr));
    CHECK_MESSAGE(strErr.contains(QStringLiteral("成环")), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("工位B"))->flow.nodes.size() == 1);   // 20261011 ZJH 一个字节没动
    // 20261011 ZJH ② 只给出问题的那个节点改名：问题还是同一个（目标不在），不是这次带进来的——放行
    Flow flowA = sol.station(QStringLiteral("工位A"))->flow;
    flowA.node(QStringLiteral("触发"))->strName = QStringLiteral("触发X");
    for (FlowEdge& e : flowA.edges) {
        if (e.strFrom == QStringLiteral("触发")) e.strFrom = QStringLiteral("触发X");
        if (e.strTo == QStringLiteral("触发")) e.strTo = QStringLiteral("触发X");
    }
    CHECK_MESSAGE(sol.replaceFlow(QStringLiteral("工位A"), flowA, trigRegistry(), &strErr), strErr.toStdString());
    // 20261011 ZJH ③ 改目标：改到另一个不在的工位是新问题（目标换了）——拒并点名；改成合法的目标（修好它）放行
    CHECK_FALSE(sol.setParam(QStringLiteral("工位A"), QStringLiteral("触发X"), QStringLiteral("target"), QStringLiteral("也没有"), trigRegistry(), &strErr));
    CHECK_MESSAGE(strErr.contains(QStringLiteral("也没有")), strErr.toStdString());
    CHECK_MESSAGE(sol.setParam(QStringLiteral("工位A"), QStringLiteral("触发X"), QStringLiteral("target"), QStringLiteral("工位B"), trigRegistry(), &strErr),
                  strErr.toStdString());
    CHECK(sol.stationTriggerProblem().isEmpty());   // 20261011 ZJH 修好了
}

TEST_CASE("Q2d 评审 A-I2：触发目标与本工位共用相机——方案检查点名（目标会让相机再拍一张，本工位下一件拿到陈帧）") {
    Solution sol = twoStations();
    sol.station(QStringLiteral("工位B"))->lstCameras = {QStringLiteral("CamA")};   // 20261011 ZJH B 也用 CamA
    const QString strProblem = sol.stationTriggerProblem();
    CHECK_MESSAGE(strProblem.contains(QStringLiteral("共用相机")), strProblem.toStdString());
    CHECK(strProblem.contains(QStringLiteral("CamA")));
    // 20261011 ZJH 改流程时就拒：本来不共用、改目标指到共用相机的工位
    Solution sol2 = twoStations();
    sol2.station(QStringLiteral("工位A"))->flow.node(QStringLiteral("触发"))->params.set(QStringLiteral("target"), QString());
    sol2.station(QStringLiteral("工位B"))->lstCameras = {QStringLiteral("CamA")};
    REQUIRE(sol2.stationTriggerProblem().isEmpty());
    QString strErr;
    CHECK_FALSE(sol2.setParam(QStringLiteral("工位A"), QStringLiteral("触发"), QStringLiteral("target"), QStringLiteral("工位B"), trigRegistry(), &strErr));
    CHECK_MESSAGE(strErr.contains(QStringLiteral("共用相机")), strErr.toStdString());
}

TEST_CASE("Q2d 评审 A-M6：触发工位挂在默认支上——条件放行时它不跑、不触发目标") {
    REQUIRE(HalconEngine::init(nullptr));
    TrigRecords rec;
    SolutionAssembler assembler(trigRegistry(), &trigCamHost());
    Solution sol = twoStations();
    // 20261011 ZJH 工位A：模板 → 门（总是放行）→（默认支）触发
    Flow& flowA = sol.station(QStringLiteral("工位A"))->flow;
    FlowNode gate;
    gate.strName = QStringLiteral("门");
    gate.strType = QStringLiteral("Condition");
    gate.params.set(QStringLiteral("op"), QStringLiteral("always"));
    flowA.nodes.insert(1, gate);
    flowA.edges.clear();
    flowA.edges << FlowEdge{QStringLiteral("模板"), QStringLiteral("门")} << FlowEdge{QStringLiteral("门"), QStringLiteral("触发"), QString::fromLatin1(kBranchElse)};
    SimCameraConfig camTemplate;
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), strErr.toStdString());
    assembler.setPublisher(rec.publisher());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    StationRunner* pA = assembler.runner(QStringLiteral("工位A"));
    REQUIRE(pA != nullptr);
    REQUIRE(waitFor([&] { return pA->softTrigger(45); }, 3000));
    RunRecord ra;
    REQUIRE(waitFor([&] { return rec.has(QStringLiteral("工位A"), 45, &ra); }, 5000));
    const NodeReport* pTrig = nodeOf(ra, QStringLiteral("触发"));
    REQUIRE(pTrig != nullptr);
    CHECK(pTrig->status == quartz::abi::ToolStatus::Skipped);   // 20261011 ZJH 默认支没走：不跑
    QThread::msleep(400);
    CHECK_FALSE(rec.has(QStringLiteral("工位B"), 45));          // 20261011 ZJH 目标没被触发
    assembler.stopAll();
}
