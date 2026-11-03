// 20261010 ZJH Q1-5 装配运行时、工步追踪与动作门控（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、§5.1、§5.8；ADR 0004）的规格用例。
//
// 压舱的三条：
//   ① 一次触发只跑本动作那几段：动作 1–6 各自对照 sectionRuns 表，没走的工步记「不适用（分支）」、不算 NG、不判落空；
//      动作 0 六个门全关；越界的动作值（7）在参数层就被拒——中枢之外没有路能把一个坏命令变成「全流程」（20261011 ZJH Q2a-T5 加动作 6 标定）；
//   ② 工步追踪：一次触发一条，节点按执行顺序、真跑的有开始偏移（单调不减）、没跑的没有；最近 50 条，满了丢最旧；
//   ③ 服务注入：工步按 RunContext::strStation 从运行时目录取本工位的服务，目录里没有这个工位 → 配置错并点名。
// 拍照 / 计算 / 闭环 / 复检这一段用同名类型的「间谍」替身（真工步在 Q1-9），本文件只看门控与追踪。
#include <doctest/doctest.h>
#include "AsmRuntime.h"       // 被测：运行时、运行时目录
#include "AsmToolsAction.h"   // 被测：动作节点
#include "AsmTrace.h"         // 被测：追踪环
#include "AsmTrunk.h"         // 主干生成（门控用真主干）
#include "Clock.h"            // nowUs
#include "FlowEngine.h"       // 直接跑主干
#include "PluginHost.h"       // 条件插件
#include <QCoreApplication>
#include <QDir>             // 20261102 ZJH 第 2 刀 P2：迁移用例建旧数据目录
#include <QFileInfo>        // 20261102 ZJH 第 2 刀 P2：迁移用例看文件在不在
#include <QJsonObject>      // 20261102 ZJH 第 2 刀 P2：写旧的按品种文件
#include <QTemporaryDir>
#include <map>
#include <memory>
#include <string>

using namespace quartz::assembly;
using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261010 ZJH 工步替身：写 ok = 真，什么都不做（门控用例只看它跑没跑）
class StepSpy : public ITool {
public:
    explicit StepSpy(QString strType) : m_strType(std::move(strType)) {}
    QString typeName() const override { return m_strType; }
    QString displayName() const override { return m_strType; }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        // 20261010 ZJH 主干给拍照工步写了 role，替身也得认这个键（否则实例化时校验不过）
        static const QVector<ParamSpec> s_vec = [] {
            ParamSpec role;
            role.strKey = "role"; role.strLabel = "用途"; role.tier = ParamTier::Hidden; role.strGroup = "测试"; role.type = ParamType::Int;
            role.varDefault = 0; role.varMin = 0; role.varMax = 1;
            return QVector<ParamSpec>{role};
        }();
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet& params, QString* pErr) override { ParamSet c = params; return ParamSet::validate(paramSpecs(), c, pErr); }
    ToolStatus run(ToolContext& ctx) override { ctx.table().setScalar(ctx.strNode, "ok", {true}); return ToolStatus::Ok; }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
private:
    QString m_strType;   // 20261010 ZJH 冒充的类型名
};

// 20261010 ZJH 注册表：插件（要条件节点）+ 真动作节点 + 工步替身（20261011 ZJH Q2a-T3 计算段五个）；按目录区分，一个目录一张表
struct EngineRig {
    std::shared_ptr<AsmRuntimeDirectory> pDir = std::make_shared<AsmRuntimeDirectory>();
    ToolRegistry registry;
    QTemporaryDir tmp;
    std::shared_ptr<AsmRuntime> pRt;
    FlowInstance inst;

    explicit EngineRig(bool bWithRuntime = true) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        QString strErr;
        auto pDirCopy = pDir;   // 20261010 ZJH 工厂持一份目录
        REQUIRE(registry.registerTool(QLatin1String(kTypeAction), [pDirCopy] { return std::unique_ptr<ITool>(new AsmActionTool(pDirCopy)); }, &strErr));
        for (const char* sz : {kTypeCapture, kTypePixelToWorld, kTypeCompensate, kTypeAlignSolve, kTypeJudge, kTypeMotionOut, kTypeLoop, kTypeRecheck,
                                kTypeCalibWalk, kTypeCalibSolve, kTypeCalibSave}) {   // 20261011 ZJH Q2a-T5 标定段三个
            const QString strType = QLatin1String(sz);
            REQUIRE(registry.registerTool(strType, [strType] { return std::unique_ptr<ITool>(new StepSpy(strType)); }, &strErr));
        }
        AssemblyDef def;   // 20261010 ZJH 运行时用的定义（门控不看位置表）
        if (bWithRuntime) {
            pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
            pDir->add(pRt);
        }
        REQUIRE_MESSAGE(FlowEngine::instantiate(generateTrunk(def, nullptr), registry, inst, &strErr), strErr.toStdString());
    }

    // 20261010 ZJH 跑一轮：动作 = nAction；节点开始喂给运行时（扮演运行器钩子），跑完拼一条记录交给 finishRun
    RunReport runAction(int nAction, quint64 nSeq, int nSource = 1) {
        ParamSet ps;
        ps.set(QStringLiteral("action"), nAction);
        ps.set(QStringLiteral("source"), nSource);
        QString strErr;
        REQUIRE_MESSAGE(FlowEngine::applyParams(inst, trunk::kAction, ps, &strErr), strErr.toStdString());
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.strStation = QStringLiteral("装配1");
        rc.nRunSeq = nSeq;
        auto pRtCopy = pRt;
        const RunReport rep = FlowEngine::run(inst, rc, QString(), QString(), [pRtCopy, nSeq](const QString& strNode) {
            if (pRtCopy) pRtCopy->noteNodeStart(nSeq, strNode);
        });
        if (pRt) {
            RunRecord rec;
            rec.strStation = rc.strStation;
            rec.nRunSeq = nSeq;
            rec.nPartNo = 1000 + nSeq;
            rec.bHasFrame = true;
            rec.report = rep;
            rec.bOk = rep.bOk;
            rec.nWallMs = 1760000000000 + static_cast<qint64>(nSeq);
            pRt->finishRun(rec);
        }
        return rep;
    }
};

// 20261010 ZJH 报告里某个节点的条目
const NodeReport* nodeOf(const RunReport& rep, const QString& strNode) {
    for (const NodeReport& nr : rep.nodes) {
        if (nr.strName == strNode) return &nr;
    }
    return nullptr;
}

}   // namespace

TEST_CASE("Q1-5 动作门控: 动作 1–6 只跑本动作那几段，其余记不适用、不算 NG、不判落空") {
    EngineRig rig;
    const QVector<AsmTrunkStep> vecSteps = trunkSteps(AssemblyDef());
    for (int a = 1; a <= 6; ++a) {
        const RunReport rep = rig.runAction(a, static_cast<quint64>(a));
        INFO("动作 ", a);
        CHECK(rep.bOk);   // 20261010 ZJH 没走的段不算失败
        for (const AsmTrunkStep& st : vecSteps) {
            if (st.bGate || st.nStage == 0) continue;   // 20261010 ZJH 门与头节点总会跑
            const NodeReport* pNr = nodeOf(rep, st.strNode);
            REQUIRE(pNr != nullptr);
            const bool bShould = st.vecActions.contains(static_cast<AsmAction>(a));
            INFO(st.strNode.toStdString(), " 应", bShould ? "跑" : "不跑", "，错误：", pNr->strErr.toStdString());
            if (bShould) {
                CHECK(pNr->status == ToolStatus::Ok);
            } else {
                CHECK(pNr->status == ToolStatus::Skipped);
                CHECK(pNr->skipReason == SkipReason::Branch);
            }
            CHECK_FALSE(pNr->strErr.contains(QStringLiteral("落空")));
        }
        // 20261010 ZJH 门自己都跑了（门总会求值）
        CHECK(nodeOf(rep, trunk::kGateRecheck)->status == ToolStatus::Ok);
    }
}

TEST_CASE("Q1-5 动作门控: 动作 0 六个门全关、工步全不适用；动作值 9 在参数层就被拒（20261013 ZJH Q9c-T3 7 / 8 是拾取）") {
    EngineRig rig;
    const RunReport rep = rig.runAction(0, 1);
    for (const QString& strStep : {trunk::kCapTarget, trunk::kCapObject, trunk::kPixelToWorld, trunk::kCompensate, trunk::kAlignSolve, trunk::kJudge, trunk::kMotionOut, trunk::kLoop, trunk::kRecheck,
                                   trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const NodeReport* pNr = nodeOf(rep, strStep);
        REQUIRE(pNr != nullptr);
        CHECK(pNr->status == ToolStatus::Skipped);
        CHECK_FALSE(pNr->strErr.contains(QStringLiteral("落空")));
    }
    ParamSet ps;
    ps.set(QStringLiteral("action"), 9);   // 20261011 ZJH Q2a-T5：6 是标定；20261013 ZJH Q9c-T3 7 / 8 是拾取示教 / 拾取，9 才越界
    QString strErr;
    CHECK_FALSE(FlowEngine::applyParams(rig.inst, trunk::kAction, ps, &strErr));
}

TEST_CASE("Q1-5 动作节点: 输出本轮动作、名字、五个段布尔；动作 0 时 ok 为假、错误码 2") {
    EngineRig rig;
    ParamSet ps;
    ps.set(QStringLiteral("action"), static_cast<int>(AsmAction::Full));
    QString strErr;
    REQUIRE(FlowEngine::applyParams(rig.inst, trunk::kAction, ps, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.strStation = QStringLiteral("装配1");
    rc.nRunSeq = 9;
    FlowEngine::run(rig.inst, rc);
    CHECK(table.scalar(QStringLiteral("动作.action")).value(0).toInt() == 5);
    CHECK(table.scalar(QStringLiteral("动作.doTarget")).value(0).toBool());
    CHECK_FALSE(table.scalar(QStringLiteral("动作.doObject")).value(0).toBool());
    CHECK(table.scalar(QStringLiteral("动作.doLoop")).value(0).toBool());
    CHECK(table.scalar(QStringLiteral("动作.doRecheck")).value(0).toBool());
    CHECK_FALSE(table.scalar(QStringLiteral("动作.doCalib")).value(0).toBool());   // 20261011 ZJH Q2a-T5 全流程不标定
    CHECK(table.scalar(QStringLiteral("动作.ok")).value(0).toBool());
    ResultTable table0;
    RunContext rc0;
    rc0.pTable = &table0;
    rc0.strStation = QStringLiteral("装配1");
    ps.set(QStringLiteral("action"), 0);
    REQUIRE(FlowEngine::applyParams(rig.inst, trunk::kAction, ps, &strErr));
    FlowEngine::run(rig.inst, rc0);
    CHECK_FALSE(table0.scalar(QStringLiteral("动作.ok")).value(0).toBool());
    CHECK(table0.scalar(QStringLiteral("动作.err")).value(0).toInt() == static_cast<int>(AsmErr::UnknownCommand));
}

TEST_CASE("Q2a-T8 卡片逐段亮起的数据源：一轮还没收尾时 liveNodes 按开跑顺序给出本轮已开跑的节点（同一微秒开跑也不乱序）；收尾后为空") {
    EngineRig rig;
    CHECK(rig.pRt->liveNodes().isEmpty());   // 20261011 ZJH 没有在跑的轮次
    rig.pRt->noteNodeStart(5, trunk::kAction);
    rig.pRt->noteNodeStart(5, trunk::kGateTarget);
    rig.pRt->noteNodeStart(5, trunk::kCapTarget);
    CHECK(rig.pRt->liveNodes() == QStringList{trunk::kAction, trunk::kGateTarget, trunk::kCapTarget});
    RunRecord rec;   // 20261011 ZJH 一轮收尾
    rec.strStation = QStringLiteral("装配1");
    rec.nRunSeq = 5;
    rec.bHasFrame = true;
    rig.pRt->finishRun(rec);
    CHECK(rig.pRt->liveNodes().isEmpty());
}

TEST_CASE("Q1-5 工步追踪: 一次触发一条——动作、来源、件号、节点按顺序，真跑的有单调开始偏移、没跑的没有") {
    EngineRig rig;
    rig.runAction(static_cast<int>(AsmAction::Full), 7, static_cast<int>(AsmSource::Plc));
    const QVector<AsmTraceEntry> vec = rig.pRt->trace().snapshot();
    REQUIRE(vec.size() == 1);
    const AsmTraceEntry& e = vec.at(0);
    CHECK(e.nRunSeq == 7);
    CHECK(e.eAction == AsmAction::Full);
    CHECK(e.eSource == AsmSource::Plc);
    CHECK(e.nPartNo == 1007);
    CHECK(e.strProduct.isEmpty());   // 20261102 ZJH 第 2 刀 P2（U1）：品种并进配方，追踪条目不再填品种
    REQUIRE(e.vecNodes.size() == 19);   // 20261011 ZJH Q2a-T3 计算段五个工步、Q2a-T5 标定段四个节点：主干 19 个
    CHECK(e.vecNodes.at(0).strNode == trunk::kAction);
    qint64 nLast = -1;   // 20261010 ZJH 上一个真跑节点的开始偏移
    for (const AsmTraceNode& n : e.vecNodes) {
        INFO(n.strNode.toStdString());
        if (n.status == ToolStatus::Skipped) {
            CHECK(n.nStartUs == -1);
        } else {
            CHECK(n.nStartUs >= 0);
            CHECK(n.nStartUs >= nLast);
            nLast = n.nStartUs;
        }
    }
    CHECK(e.vecNodes.at(0).nStartUs == 0);   // 20261010 ZJH 偏移从本轮第一个开跑的节点起算
}

TEST_CASE("Q1-5 工步追踪: 复合节点记的子步挂在它自己的节点下") {
    EngineRig rig;
    rig.pRt->noteSub(3, trunk::kLoop, AsmTraceSub{1, QStringLiteral("拍对象"), 100, 2000, true, QString()});
    rig.pRt->noteSub(3, trunk::kLoop, AsmTraceSub{1, QStringLiteral("计算"), 2100, 50, true, QString()});
    rig.runAction(static_cast<int>(AsmAction::Full), 3);
    const AsmTraceEntry e = rig.pRt->trace().snapshot().value(0);
    const AsmTraceNode* pLoop = nullptr;
    for (const AsmTraceNode& n : e.vecNodes) {
        if (n.strNode == trunk::kLoop) pLoop = &n;
    }
    REQUIRE(pLoop != nullptr);
    REQUIRE(pLoop->vecSub.size() == 2);
    CHECK(pLoop->vecSub.at(0).strStep == QStringLiteral("拍对象"));
    CHECK(pLoop->vecSub.at(1).nUs == 50);
}

TEST_CASE("Q1-5 工步追踪环: 最多 50 条，满了丢最旧；改动计数每推一条加一") {
    AsmTraceRing ring(50);
    const quint64 nRev0 = ring.revision();
    for (int i = 1; i <= 51; ++i) {
        AsmTraceEntry e;
        e.nRunSeq = static_cast<quint64>(i);
        ring.push(e);
    }
    const QVector<AsmTraceEntry> vec = ring.snapshot();
    REQUIRE(vec.size() == 50);
    CHECK(vec.first().nRunSeq == 2);    // 20261010 ZJH 最旧那条（1）被丢
    CHECK(vec.last().nRunSeq == 51);    // 20261010 ZJH 按时间先后
    CHECK(ring.revision() == nRev0 + 51);
}

TEST_CASE("Q1-5 服务注入: 运行时目录里没有这个工位 → 动作节点配置错并点名工位") {
    EngineRig rig(false);   // 20261010 ZJH 目录是空的
    const RunReport rep = rig.runAction(1, 1);
    const NodeReport* pNr = nodeOf(rep, trunk::kAction);
    REQUIRE(pNr != nullptr);
    CHECK(pNr->status == ToolStatus::ConfigError);
    CHECK(pNr->strErr.contains(QStringLiteral("装配1")));
}

TEST_CASE("k2-P2 (U1) runtime: engine vars live under the recipe's asset dir; first open copies the legacy current-product file (not moved, others named), later opens do not re-migrate, another recipe migrates too, edits with a stale owner are refused") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strData = tmp.path() + QStringLiteral("/assembly/装配1");   // 20261102 ZJH 工位数据目录（标定、旧的按品种文件）
    REQUIRE(QDir().mkpath(strData));
    AssemblyDef def;
    def.lstProducts = {QStringLiteral("A"), QStringLiteral("B")};
    def.nProduct = 1;   // 20261102 ZJH 方案里记着的当前品种是 B
    QString strErr;
    auto fnLegacy = [&](const QString& strProduct, double dX) {   // 20261102 ZJH 写一份旧的按品种文件（补偿组 0 的 X）
        AsmVarsData d;
        d.vecOffsetGroups[0].dX = dX;
        QJsonObject o;
        REQUIRE(d.toJson(&o, &strErr));
        REQUIRE(asmWriteJsonAtomic(asmLegacyProductVarsFile(strData, strProduct), o, &strErr));
    };
    fnLegacy(QStringLiteral("A"), 0.25);
    fnLegacy(QStringLiteral("B"), 0.5);
    const QString strVars = asmRecipeVarsFile(tmp.path(), QStringLiteral("assets/φ12"), QStringLiteral("装配1"));
    CHECK(strVars == tmp.path() + QStringLiteral("/assets/φ12/assembly/装配1/vars.json"));
    CHECK(asmRecipeVarsFile(tmp.path(), QString(), QStringLiteral("装配1")) == tmp.path() + QStringLiteral("/assets/assembly/装配1/vars.json"));   // 20261102 ZJH 空前缀按 assets
    AsmRuntime rt(QStringLiteral("装配1"), def, strData, strVars, QStringLiteral("assets/φ12"));
    QStringList lstWarn;
    REQUIRE(rt.open(&lstWarn));
    CHECK(rt.vars().owner() == QStringLiteral("assets/φ12"));
    CHECK(rt.vars().filePath() == strVars);
    CHECK(rt.vars().snapshot().vecOffsetGroups[0].dX == 0.5);                           // 20261102 ZJH 迁的是当前品种 B 那份
    CHECK(QFileInfo::exists(strVars));                                                  // 20261102 ZJH 复制到配方的资产目录
    CHECK(QFileInfo::exists(asmLegacyProductVarsFile(strData, QStringLiteral("B"))));   // 20261102 ZJH 复制不移动
    const QString strWarn = lstWarn.join(QLatin1Char('\n'));
    INFO(strWarn.toStdString());
    CHECK(strWarn.contains(QStringLiteral("B.vars.json")));   // 20261102 ZJH 点名从哪迁来
    CHECK(strWarn.contains(QStringLiteral("A.vars.json")));   // 20261102 ZJH 点名没迁的别的品种
    // 20261102 ZJH 改动：owner 对得上才改；对不上（界面看的是换配方之前那份）拒、不改
    CHECK(rt.setOffset(QStringLiteral("assets/φ12"), 0, 0, 0.75, &strErr));
    CHECK_FALSE(rt.setOffset(QStringLiteral("assets"), 0, 0, 1.0, &strErr));
    CHECK(strErr.contains(QStringLiteral("换过配方")));
    CHECK(rt.vars().snapshot().vecOffsetGroups[0].dX == 0.75);
    CHECK_FALSE(rt.clearBias(QStringLiteral("assets"), &strErr));
    CHECK_FALSE(rt.setReference(QStringLiteral("assets"), QStringLiteral("没有"), quartz::align::Pose{}, &strErr));
    // 20261102 ZJH 再开一次：新文件已在，不再迁（旧文件改了也不影响）
    fnLegacy(QStringLiteral("B"), 9.0);
    AsmRuntime rt2(QStringLiteral("装配1"), def, strData, strVars, QStringLiteral("assets/φ12"));
    lstWarn.clear();
    REQUIRE(rt2.open(&lstWarn));
    CHECK(rt2.vars().snapshot().vecOffsetGroups[0].dX == 0.75);
    CHECK_FALSE(lstWarn.join(QLatin1Char('\n')).contains(QStringLiteral("复制")));
    // 20261102 ZJH 同一流程的另一份配方第一次打开：也从旧的当前品种那份迁（复制不移动的意义）
    AsmRuntime rt3(QStringLiteral("装配1"), def, strData, asmRecipeVarsFile(tmp.path(), QStringLiteral("assets/φ16"), QStringLiteral("装配1")), QStringLiteral("assets/φ16"));
    lstWarn.clear();
    REQUIRE(rt3.open(&lstWarn));
    CHECK(rt3.vars().snapshot().vecOffsetGroups[0].dX == 9.0);
    // 20261102 ZJH 没有旧数据：从空起、不告警
    AsmRuntime rt4(QStringLiteral("装配2"), def, tmp.path() + QStringLiteral("/assembly/装配2"), asmRecipeVarsFile(tmp.path(), QStringLiteral("assets"), QStringLiteral("装配2")), QStringLiteral("assets"));
    lstWarn.clear();
    REQUIRE(rt4.open(&lstWarn));
    CHECK(lstWarn.isEmpty());
    CHECK(rt4.vars().snapshot().vecOffsetGroups[0].dX == 0.0);
}

TEST_CASE("Q2a-T3 运行时: 主干节点参数镜像整份换 / 一键改 / 没有给空；本轮上下文按轮次存、一轮结束清掉、最多留 8 轮") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    AsmRuntime rt(QStringLiteral("装配1"), AssemblyDef(), tmp.path() + QStringLiteral("/装配1"));
    // 20261011 ZJH ① 参数镜像
    CHECK(rt.nodeParams(trunk::kJudge).keys().isEmpty());
    ParamSet ps;
    ps.set(QStringLiteral("precX"), 0.1);
    ps.set(QStringLiteral("precY"), 0.2);
    rt.setNodeParams(trunk::kJudge, ps);
    CHECK(rt.nodeParams(trunk::kJudge).value(QStringLiteral("precY")).toDouble() == doctest::Approx(0.2));
    rt.setNodeParam(trunk::kJudge, QStringLiteral("precY"), 0.3);
    CHECK(rt.nodeParams(trunk::kJudge).value(QStringLiteral("precX")).toDouble() == doctest::Approx(0.1));   // 20261011 ZJH 一键改不动别的键
    CHECK(rt.nodeParams(trunk::kJudge).value(QStringLiteral("precY")).toDouble() == doctest::Approx(0.3));
    rt.setNodeParam(trunk::kCompensate, QStringLiteral("group"), 2);   // 20261011 ZJH 节点没有就建一份
    CHECK(rt.nodeParams(trunk::kCompensate).value(QStringLiteral("group")).toInt() == 2);
    // 20261011 ZJH ② 本轮上下文
    CHECK_FALSE(rt.round(7).bWorld);
    rt.updateRound(7, [](AsmRound& r) {
        r.bWorld = true;
        r.world.vecPoints = {1, 2};
    });
    CHECK(rt.round(7).bWorld);
    CHECK(rt.round(7).world.vecPoints.size() == 2);
    RunRecord rec;
    rec.strStation = QStringLiteral("装配1");
    rec.nRunSeq = 7;
    rt.finishRun(rec);
    CHECK_FALSE(rt.round(7).bWorld);   // 20261011 ZJH 一轮结束清掉
    for (quint64 n = 100; n < 110; ++n) rt.updateRound(n, [](AsmRound& r) { r.bSolved = true; });
    CHECK_FALSE(rt.round(100).bSolved);   // 20261011 ZJH 只留最近 8 轮：最旧的两轮被丢
    CHECK_FALSE(rt.round(101).bSolved);
    CHECK(rt.round(102).bSolved);
    CHECK(rt.round(109).bSolved);
}
