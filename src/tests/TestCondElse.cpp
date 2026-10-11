// 20261011 ZJH Q2d-T2：条件的「默认」支——引擎语义（设计 docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md §2.2）。
// 用真「条件」插件 + 本文件的探针算子（类型 ElseProbe：text 写成输出、按 baseTx 发基准、记下看到的基准平移 seenTx、fail 返回 Failed）。
//
// 最要紧的两条：只挂在默认支上的输出节点（PLC 写）在条件**放行**时绝不能跑——旧的「输出节点汇合在所有分支之后就照跑」
// 只看支配点关没关门，门开着时默认支那一侧算不出「关」；超时的门两支都按截止收尾，不能把默认支记成「不适用」。
#include <doctest/doctest.h>
#include "FlowEngine.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonDocument>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261011 ZJH 探针（与 TestCondSkip 的 ProbeTool 同一套参数；另起类名与类型名，免得两个编译单元撞名）
class ElseProbeTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("ElseProbe"); }
    QString displayName() const override { return QStringLiteral("默认支探针"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = [] {
            ParamSpec text; text.strKey = "text"; text.strLabel = "文本"; text.tier = ParamTier::Expert; text.strGroup = "测试"; text.type = ParamType::Text; text.varDefault = QString();
            ParamSpec base; base.strKey = "baseTx"; base.strLabel = "发基准"; base.tier = ParamTier::Expert; base.strGroup = "测试"; base.type = ParamType::Double; base.varDefault = 0.0; base.varMin = -1000.0; base.varMax = 1000.0;
            ParamSpec fail; fail.strKey = "fail"; fail.strLabel = "失败"; fail.tier = ParamTier::Expert; fail.strGroup = "测试"; fail.type = ParamType::Bool; fail.varDefault = false;
            return QVector<ParamSpec>{text, base, fail};
        }();
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        FieldDesc t; t.strName = "text"; t.strDisplay = "文本"; t.nType = QMetaType::QString;
        FieldDesc s; s.strName = "seenTx"; s.strDisplay = "看到的基准"; s.nType = QMetaType::Double;
        return {t, s};
    }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_strText = checked.value("text").toString();
        m_dBaseTx = checked.value("baseTx").toDouble();
        m_bFail = checked.value("fail").toBool();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        ctx.table().setScalar(ctx.strNode, "text", {m_strText});
        ctx.table().setScalar(ctx.strNode, "seenTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        if (m_dBaseTx != 0.0) {
            HalconCpp::HHomMat2D m;
            m.HomMat2dIdentity();
            ctx.table().setFrameMat(ctx.strNode, "base", m.HomMat2dTranslate(m_dBaseTx, 0.0));
        }
        if (m_bFail) { ctx.strError = "probe fail"; return ToolStatus::Failed; }
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("text", m_strText); o.insert("baseTx", m_dBaseTx); o.insert("fail", m_bFail); }
    void load(const QJsonObject& o) override { m_strText = o.value("text").toString(); m_dBaseTx = o.value("baseTx").toDouble(); m_bFail = o.value("fail").toBool(); }
private:
    QString m_strText;
    double  m_dBaseTx = 0.0;
    bool    m_bFail = false;
};

ToolRegistry& elseReg() {
    static ToolRegistry s_reg;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        QString strErr;
        s_reg.registerTool(QStringLiteral("ElseProbe"), [] { return std::unique_ptr<ITool>(new ElseProbeTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_reg;
}
Flow elseFlowOf(const char* szJson) {
    Flow f;
    QString strErr;
    REQUIRE_MESSAGE(f.fromJson(QJsonDocument::fromJson(QByteArray(szJson)).object(), &strErr), strErr.toStdString());
    return f;
}
// 20261011 ZJH 一次整条跑：报告 + 结果表
struct ElseOutcome {
    RunReport   rep;
    ResultTable table;
    const NodeReport* node(const QString& strName) const {
        for (const NodeReport& nr : rep.nodes) if (nr.strName == strName) return &nr;
        return nullptr;
    }
    QString text(const QString& strKey) const {
        const QVariantList lst = table.scalar(strKey);
        return lst.isEmpty() ? QString() : lst.first().toString();
    }
    bool ran(const QString& strName) const {   // 20261011 ZJH 跑到了（算子被调，状态不是跳过）
        const NodeReport* p = node(strName);
        return p && p->status != ToolStatus::Skipped;
    }
};
ElseOutcome runElse(FlowInstance& inst, const QString& strOnly = QString(), const ResultTable* pSeed = nullptr, qint64 nDeadlineUs = 0) {
    ElseOutcome o;
    if (pSeed) o.table = *pSeed;
    RunContext rc;
    rc.pTable = &o.table;
    rc.nDeadlineUs = nDeadlineUs;
    o.rep = FlowEngine::run(inst, rc, QString(), strOnly);
    return o;
}
FlowInstance buildElse(const Flow& f) {
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(f, elseReg(), inst, &strErr), strErr.toStdString());
    return inst;
}
void setElseParam(FlowInstance& inst, const QString& strNode, const QString& strKey, const QVariant& v) {
    FlowNode* pNode = inst.flow.node(strNode);
    REQUIRE(pNode);
    ParamSet ps = pNode->params;
    ps.set(strKey, v);
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::applyParams(inst, strNode, ps, &strErr), strErr.toStdString());
}

// 20261011 ZJH 一个条件两支：门成立 → 甲（发 7）；门不成立 → 乙（默认支，发 9）；两支汇合到「汇合」
const char* kIfElse = R"({
    "nodes": [
        {"name":"源","type":"ElseProbe","params":{"text":"正面","baseTx":5}},
        {"name":"门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
        {"name":"甲","type":"ElseProbe","params":{"baseTx":7}},
        {"name":"乙","type":"ElseProbe","params":{"baseTx":9}},
        {"name":"汇合","type":"ElseProbe","params":{}}
    ],
    "edges": [
        {"from":"源","to":"门"},{"from":"门","to":"甲"},{"from":"门","to":"乙","branch":"else"},
        {"from":"甲","to":"汇合"},{"from":"乙","to":"汇合"}
    ]
})";

}   // namespace

TEST_CASE("Q2d-T2 默认支：条件成立——条件支跑、默认支不适用（原因说条件成立）、汇合照跑") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(kIfElse));
    const ElseOutcome o = runElse(inst);
    REQUIRE(o.node("乙"));
    CHECK(o.node("甲")->status == ToolStatus::Ok);
    CHECK(o.node("乙")->status == ToolStatus::Skipped);
    CHECK(o.node("乙")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->strErr.contains(QStringLiteral("成立")));
    CHECK(o.node("乙")->strErr.contains(QStringLiteral("默认支")));
    CHECK(o.text(QStringLiteral("乙.skipped")) == QStringLiteral("branch"));
    CHECK(o.node("汇合")->status == ToolStatus::Ok);
    CHECK(o.text(QStringLiteral("汇合.seenTx")).toDouble() == doctest::Approx(7.0));
    CHECK(o.rep.bOk);
}

TEST_CASE("Q2d-T2 默认支：条件不成立——默认支跑、条件支不适用、汇合取默认支那头的基准") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(kIfElse));
    setElseParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("反面"));
    const ElseOutcome o = runElse(inst);
    REQUIRE(o.node("乙"));
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->status == ToolStatus::Ok);
    CHECK(o.node("汇合")->status == ToolStatus::Ok);
    CHECK(o.text(QStringLiteral("汇合.seenTx")).toDouble() == doctest::Approx(9.0));
}

TEST_CASE("Q2d-T2 默认支：条件出错（没写条件源）、条件停用——都走默认支（MERLIC：出错时默认支照样激活）") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(kIfElse));
    setElseParam(inst, QStringLiteral("门"), QStringLiteral("source"), QString());   // 20261011 ZJH 没写条件源：配置错
    ElseOutcome o = runElse(inst);
    REQUIRE(o.node("门"));
    CHECK(o.node("门")->status == ToolStatus::ConfigError);
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->status == ToolStatus::Ok);
    setElseParam(inst, QStringLiteral("门"), QStringLiteral("source"), QStringLiteral("源.text"));
    inst.flow.node(QStringLiteral("门"))->bEnabled = false;   // 20261011 ZJH 停用的条件 = 关门：条件支不走、默认支走
    o = runElse(inst);
    CHECK(o.node("门")->skipReason == SkipReason::Disabled);
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->status == ToolStatus::Ok);
}

TEST_CASE("Q2d-T2 默认支：条件不适用（条件源没跑成）——两支都不适用") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(kIfElse));
    setElseParam(inst, QStringLiteral("源"), QStringLiteral("fail"), true);
    const ElseOutcome o = runElse(inst);
    REQUIRE(o.node("乙"));
    CHECK(o.node("门")->status == ToolStatus::Skipped);
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->skipReason == SkipReason::Branch);
    CHECK(o.node("汇合")->skipReason == SkipReason::Branch);
}

TEST_CASE("Q2d-T2 默认支：一开始就过了截止——两支都记超时，默认支不记成「不适用」") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(kIfElse));
    const ElseOutcome o = runElse(inst, QString(), nullptr, 1);
    REQUIRE(o.node("乙"));
    CHECK(o.node("门")->status == ToolStatus::Timeout);
    CHECK(o.node("甲")->status == ToolStatus::Timeout);
    CHECK(o.node("乙")->status == ToolStatus::Timeout);
}

TEST_CASE("Q2d-T2 只挂在默认支上的 PLC 写：条件成立时不跑，不成立时跑") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(R"({
        "nodes": [
            {"name":"源","type":"ElseProbe","params":{"text":"正面"}},
            {"name":"门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"甲","type":"ElseProbe","params":{}},
            {"name":"写默认","type":"PlcWrite","params":{}}
        ],
        "edges": [{"from":"源","to":"门"},{"from":"门","to":"甲"},{"from":"门","to":"写默认","branch":"else"}]
    })"));
    ElseOutcome o = runElse(inst);
    REQUIRE(o.node("写默认"));
    CHECK(o.node("写默认")->status == ToolStatus::Skipped);   // 20261011 ZJH 放行：默认支这一件不写
    CHECK(o.node("写默认")->skipReason == SkipReason::Branch);
    setElseParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("反面"));
    o = runElse(inst);
    CHECK(o.ran(QStringLiteral("写默认")));                    // 20261011 ZJH 不成立：跑到了（没配通信，它自己报失败）
    CHECK(o.node("写默认")->strErr.contains(QStringLiteral("未配置通信")));
}

TEST_CASE("Q2d-T2 if / else 汇合之后的 PLC 写：成立、不成立都跑") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(R"({
        "nodes": [
            {"name":"源","type":"ElseProbe","params":{"text":"正面"}},
            {"name":"门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"甲","type":"ElseProbe","params":{}},
            {"name":"乙","type":"ElseProbe","params":{}},
            {"name":"写结果","type":"PlcWrite","params":{}}
        ],
        "edges": [{"from":"源","to":"门"},{"from":"门","to":"甲"},{"from":"门","to":"乙","branch":"else"},
                  {"from":"甲","to":"写结果"},{"from":"乙","to":"写结果"}]
    })"));
    ElseOutcome o = runElse(inst);
    CHECK(o.ran(QStringLiteral("写结果")));
    setElseParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("反面"));
    o = runElse(inst);
    CHECK(o.ran(QStringLiteral("写结果")));
}

TEST_CASE("Q2d-T2 if / else 汇合之后的 PLC 写：两支都因更下游的门没走时照跑（本件结论要送得出去，同落空）") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(R"({
        "nodes": [
            {"name":"源","type":"ElseProbe","params":{"text":"反面"}},
            {"name":"门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"门2","type":"Condition","params":{"op":"equals","source":"源.text","value":"侧面","allowNone":true}},
            {"name":"甲","type":"ElseProbe","params":{}},
            {"name":"乙","type":"ElseProbe","params":{}},
            {"name":"写结果","type":"PlcWrite","params":{}}
        ],
        "edges": [{"from":"源","to":"门"},{"from":"门","to":"甲"},{"from":"门","to":"门2","branch":"else"},{"from":"门2","to":"乙"},
                  {"from":"甲","to":"写结果"},{"from":"乙","to":"写结果"}]
    })"));
    const ElseOutcome o = runElse(inst);   // 20261011 ZJH 反面：门不成立（甲不走）→ 门2 不成立（乙不走）→ 写结果的前驱全不适用
    REQUIRE(o.node("写结果"));
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->skipReason == SkipReason::Branch);
    CHECK(o.ran(QStringLiteral("写结果")));   // 20261011 ZJH 门本体关着不算支配它的「关」：它汇合在门的两支之后
}

TEST_CASE("Q2d-T2 两层：默认支后面再接条件与默认支") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(R"({
        "nodes": [
            {"name":"源","type":"ElseProbe","params":{"text":"侧面"}},
            {"name":"门1","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"门2","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面","allowNone":true}},
            {"name":"正","type":"ElseProbe","params":{}},
            {"name":"反","type":"ElseProbe","params":{}},
            {"name":"其它","type":"ElseProbe","params":{}}
        ],
        "edges": [{"from":"源","to":"门1"},{"from":"门1","to":"正"},{"from":"门1","to":"门2","branch":"else"},
                  {"from":"门2","to":"反"},{"from":"门2","to":"其它","branch":"else"}]
    })"));
    ElseOutcome o = runElse(inst);   // 20261011 ZJH 侧面：门1 不成立 → 门2 不成立 → 其它
    REQUIRE(o.node("其它"));
    CHECK(o.node("正")->skipReason == SkipReason::Branch);
    CHECK(o.node("门2")->status == ToolStatus::Ok);
    CHECK(o.node("反")->skipReason == SkipReason::Branch);
    CHECK(o.node("其它")->status == ToolStatus::Ok);
    setElseParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("正面"));
    o = runElse(inst);               // 20261011 ZJH 正面：门1 成立 → 门2 在默认支上不适用 → 反、其它都不适用
    CHECK(o.node("正")->status == ToolStatus::Ok);
    CHECK(o.node("门2")->skipReason == SkipReason::Branch);
    CHECK(o.node("反")->skipReason == SkipReason::Branch);
    CHECK(o.node("其它")->skipReason == SkipReason::Branch);
}

TEST_CASE("Q2d-T2 落空：同源条件组里有默认支就不判落空；默认支照跑") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(R"({
        "nodes": [
            {"name":"源","type":"ElseProbe","params":{"text":"侧面"}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面"}},
            {"name":"反面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面"}},
            {"name":"甲","type":"ElseProbe","params":{}},
            {"name":"乙","type":"ElseProbe","params":{}},
            {"name":"兜底","type":"ElseProbe","params":{}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"源","to":"反面门"},{"from":"正面门","to":"甲"},
                  {"from":"反面门","to":"乙"},{"from":"反面门","to":"兜底","branch":"else"}]
    })"));
    const ElseOutcome o = runElse(inst);
    REQUIRE(o.node("兜底"));
    CHECK(o.node("兜底")->status == ToolStatus::Ok);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("正面门.ok")));   // 20261011 ZJH 没补落空的不合格
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("反面门.ok")));
    CHECK(o.rep.bOk);
}

TEST_CASE("Q2d-T2 首个活前驱：直连在门的默认支上、门放行时不取门（基准取另一支）") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(R"({
        "nodes": [
            {"name":"源","type":"ElseProbe","params":{"text":"正面","baseTx":5}},
            {"name":"门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"甲","type":"ElseProbe","params":{"baseTx":7}},
            {"name":"收","type":"ElseProbe","params":{}}
        ],
        "edges": [{"from":"源","to":"门"},{"from":"门","to":"收","branch":"else"},{"from":"门","to":"甲"},{"from":"甲","to":"收"}]
    })"));
    const ElseOutcome o = runElse(inst);   // 20261011 ZJH 收的前驱按连线顺序是 [门（默认支）, 甲]；放行时门那条不活
    REQUIRE(o.node("收"));
    CHECK(o.node("收")->status == ToolStatus::Ok);
    CHECK(o.text(QStringLiteral("收.seenTx")).toDouble() == doctest::Approx(7.0));   // 原先取到门，基准是门从源继承的 5
}

TEST_CASE("Q2d-T2 单跑默认支上的节点：按上一轮整条跑的标记播种（这张图走的是另一支）") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = buildElse(elseFlowOf(kIfElse));
    const ElseOutcome full = runElse(inst);   // 20261011 ZJH 正面：乙（默认支）不适用
    REQUIRE(full.node("乙"));
    REQUIRE(full.node("乙")->skipReason == SkipReason::Branch);
    const ElseOutcome only = runElse(inst, QStringLiteral("乙"), &full.table);
    REQUIRE(only.node("乙"));
    CHECK(only.node("乙")->status == ToolStatus::Skipped);
    CHECK(only.node("乙")->skipReason == SkipReason::Branch);
}
