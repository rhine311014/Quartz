// 20260927 ZJH ④ 条件跳过：引擎语义（设计 docs/superpowers/specs/2026-09-27-quartz-conditional-skip-design.md 修订 v2）。
// 用真「条件」插件 + 一个测试探针算子：探针把参数 text 写成输出 text、按 okv 写 ok、按 baseTx 发基准，并记下自己看到的基准平移 seenTx
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "DisplayPack.h"
#include "FlowEngine.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonDocument>

using namespace quartz::vision;
using namespace quartz::abi;

namespace quartz::tests {
// 20260927 ZJH 测试探针：text（文本输出）、okv（-1 不写 ok / 0 写假 / 1 写真）、baseTx（非 0 就发一个 x 平移这么多的基准）、fail（返回 Failed）
class ProbeTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("Probe"); }
    QString displayName() const override { return QStringLiteral("探针"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vec = [] {
            ParamSpec text; text.strKey = "text"; text.strLabel = "文本"; text.tier = ParamTier::Expert; text.strGroup = "测试"; text.type = ParamType::Text; text.varDefault = QString();
            ParamSpec okv; okv.strKey = "okv"; okv.strLabel = "ok"; okv.tier = ParamTier::Expert; okv.strGroup = "测试"; okv.type = ParamType::Int; okv.varDefault = -1; okv.varMin = -1; okv.varMax = 1;
            ParamSpec base; base.strKey = "baseTx"; base.strLabel = "发基准"; base.tier = ParamTier::Expert; base.strGroup = "测试"; base.type = ParamType::Double; base.varDefault = 0.0; base.varMin = -1000.0; base.varMax = 1000.0;
            ParamSpec fail; fail.strKey = "fail"; fail.strLabel = "失败"; fail.tier = ParamTier::Expert; fail.strGroup = "测试"; fail.type = ParamType::Bool; fail.varDefault = false;
            return QVector<ParamSpec>{text, okv, base, fail};
        }();
        return s_vec;
    }
    QVector<FieldDesc> outputFields() const override {
        FieldDesc t; t.strName = "text"; t.strDisplay = "文本"; t.nType = QMetaType::QString;
        FieldDesc o; o.strName = "ok"; o.strDisplay = "通过"; o.nType = QMetaType::Bool;
        FieldDesc s; s.strName = "seenTx"; s.strDisplay = "看到的基准"; s.nType = QMetaType::Double;
        return {t, o, s};
    }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_strText = checked.value("text").toString();
        m_nOk = checked.value("okv").toInt();
        m_dBaseTx = checked.value("baseTx").toDouble();
        m_bFail = checked.value("fail").toBool();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        ctx.table().setScalar(ctx.strNode, "text", {m_strText});
        ctx.table().setScalar(ctx.strNode, "seenTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        if (m_nOk >= 0) ctx.table().setScalar(ctx.strNode, "ok", {m_nOk == 1});
        if (m_dBaseTx != 0.0) {
            HalconCpp::HHomMat2D m;
            m.HomMat2dIdentity();
            ctx.table().setFrameMat(ctx.strNode, "base", m.HomMat2dTranslate(m_dBaseTx, 0.0));
        }
        if (m_bFail) { ctx.strError = "probe fail"; return ToolStatus::Failed; }
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("text", m_strText); o.insert("okv", m_nOk); o.insert("baseTx", m_dBaseTx); o.insert("fail", m_bFail); }
    void load(const QJsonObject& o) override { m_strText = o.value("text").toString(); m_nOk = o.value("okv").toInt(-1); m_dBaseTx = o.value("baseTx").toDouble(); m_bFail = o.value("fail").toBool(); }
private:
    QString m_strText;
    int     m_nOk = -1;
    double  m_dBaseTx = 0.0;
    bool    m_bFail = false;
};
}   // namespace quartz::tests

namespace {
ToolRegistry& reg() {
    static ToolRegistry s_reg;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        QString strErr;
        s_reg.registerTool(QStringLiteral("Probe"), [] { return std::unique_ptr<ITool>(new quartz::tests::ProbeTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_reg;
}
Flow flowOf(const char* szJson) {
    Flow f;
    QString strErr;
    REQUIRE_MESSAGE(f.fromJson(QJsonDocument::fromJson(QByteArray(szJson)).object(), &strErr), strErr.toStdString());
    return f;
}
// 20260927 ZJH 一次整条跑的结果：报告 + 结果表 + 显示包（判定名单按类型收，与 StationRunner 同口径）
struct Outcome {
    RunReport   rep;
    ResultTable table;
    DisplayPack pack;
    const NodeReport* node(const QString& strName) const {
        for (const NodeReport& nr : rep.nodes) if (nr.strName == strName) return &nr;
        return nullptr;
    }
    QString text(const QString& strKey) const {
        const QVariantList lst = table.scalar(strKey);
        return lst.isEmpty() ? QString() : lst.first().toString();
    }
};
Outcome runFlow(FlowInstance& inst, const QString& strStopAfter = QString(), const QString& strOnly = QString(), const ResultTable* pSeed = nullptr) {
    Outcome o;
    if (pSeed) o.table = *pSeed;
    RunContext rc;
    rc.pTable = &o.table;
    o.rep = FlowEngine::run(inst, rc, strStopAfter, strOnly);
    QStringList lstJudge;
    for (const auto& kv : inst.tools) if (kv.second && kv.second->typeName() == QStringLiteral("Judge")) lstJudge << kv.first;
    o.pack = buildDisplayPack(o.rep, o.table, lstJudge);
    return o;
}
FlowInstance build(const Flow& f) {
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(f, reg(), inst, &strErr), strErr.toStdString());
    return inst;
}
void setParam(FlowInstance& inst, const QString& strNode, const QString& strKey, const QVariant& v) {
    FlowNode* pNode = inst.flow.node(strNode);
    REQUIRE(pNode);
    ParamSet ps = pNode->params;
    ps.set(strKey, v);
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::applyParams(inst, strNode, ps, &strErr), strErr.toStdString());
}

// 20260927 ZJH 两支：按「源.text」分正面 / 反面，各带一个探针，再汇合到一个探针
const char* kTwoBranches = R"({
    "nodes": [
        {"name":"源","type":"Probe","params":{"text":"正面","baseTx":5}},
        {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
        {"name":"反面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面","allowNone":true}},
        {"name":"甲","type":"Probe","params":{"baseTx":7}},
        {"name":"乙","type":"Probe","params":{"baseTx":9}},
        {"name":"汇合","type":"Probe","params":{}}
    ],
    "edges": [
        {"from":"源","to":"正面门"},{"from":"源","to":"反面门"},
        {"from":"正面门","to":"甲"},{"from":"反面门","to":"乙"},
        {"from":"甲","to":"汇合"},{"from":"乙","to":"汇合"}
    ]
})";
}   // namespace

TEST_CASE("④ 引擎: 放行的支照跑；不放行的整支不适用——记 Skipped（Branch）、写 branch 标记、原因带读到的值、不算失败") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    const Outcome o = runFlow(inst);
    REQUIRE(o.node("甲"));
    REQUIRE(o.node("乙"));
    CHECK(o.node("甲")->status == ToolStatus::Ok);
    CHECK(o.node("乙")->status == ToolStatus::Skipped);
    CHECK(o.node("乙")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->strErr.contains(QStringLiteral("反面门")));
    CHECK(o.node("乙")->strErr.contains(QStringLiteral("读到「正面」")));
    CHECK(o.text(QStringLiteral("乙.skipped")) == QStringLiteral("branch"));
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("甲.skipped")));
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("乙.text")));   // 乙的算子一次都没被调
    CHECK(o.node("汇合")->status == ToolStatus::Ok);             // OR 汇合：甲走了就跑
    CHECK(o.rep.bOk);                                            // 不适用不算失败
    CHECK(o.pack.bOk);
    // 显示包：条件节点带放行结论与读到的值；不适用的简报带原因
    for (const NodeBrief& b : o.pack.nodes) {
        if (b.strNode == QStringLiteral("正面门")) { CHECK(b.nGate == 1); CHECK(b.strGateValue == QStringLiteral("正面")); }
        if (b.strNode == QStringLiteral("反面门")) CHECK(b.nGate == 2);
        if (b.strNode == QStringLiteral("乙")) { CHECK(b.skipReason == SkipReason::Branch); CHECK(b.bOk); }
    }
}

TEST_CASE("④ 引擎: 两支都不放行时汇合节点也不适用；停用的条件 = 关门（整支不适用）") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("侧面"));
    Outcome o = runFlow(inst);
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("乙")->skipReason == SkipReason::Branch);
    CHECK(o.node("汇合")->status == ToolStatus::Skipped);
    CHECK(o.node("汇合")->skipReason == SkipReason::Branch);
    // 停用「正面门」：源是正面，也不走甲那一支（产品评审：勾掉门本意是不测这一支，不是每件都测）
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("正面"));
    inst.flow.node(QStringLiteral("正面门"))->bEnabled = false;
    o = runFlow(inst);
    CHECK(o.node("正面门")->skipReason == SkipReason::Disabled);
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("甲")->strErr.contains(QStringLiteral("已停用")));
}

TEST_CASE("④ 引擎: 条件源没跑成 / 被停用——条件不跑、不出红行、它那一支不适用") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    setParam(inst, QStringLiteral("源"), QStringLiteral("fail"), true);
    Outcome o = runFlow(inst);
    CHECK(o.node("源")->status == ToolStatus::Failed);
    CHECK(o.node("正面门")->status == ToolStatus::Skipped);
    CHECK(o.node("正面门")->skipReason == SkipReason::Branch);
    CHECK(o.node("正面门")->strErr.contains(QStringLiteral("没跑成")));
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("正面门.branch")));   // 条件没被调
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK_FALSE(o.pack.bOk);                                            // 源失败本身就 NG
    for (const NodeBrief& b : o.pack.nodes) {
        if (b.strNode == QStringLiteral("正面门")) CHECK(b.bOk);         // 条件自己不出红（根因在源节点）
    }
    setParam(inst, QStringLiteral("源"), QStringLiteral("fail"), false);
    inst.flow.node(QStringLiteral("源"))->bEnabled = false;
    o = runFlow(inst);
    CHECK(o.node("正面门")->status == ToolStatus::Skipped);
    CHECK(o.node("正面门")->strErr.contains(QStringLiteral("没运行")));
}

TEST_CASE("④ 引擎: 基准取第一个走了的前驱——首前驱没走时不经死链拿门前的基准") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    Outcome o = runFlow(inst);   // 正面：汇合的首前驱是甲（发 7）
    CHECK(o.text(QStringLiteral("汇合.seenTx")).toDouble() == doctest::Approx(7.0));
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("反面"));
    o = runFlow(inst);           // 反面：甲不适用，基准取乙（发 9），不是经甲继承来的源的 5
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.text(QStringLiteral("汇合.seenTx")).toDouble() == doctest::Approx(9.0));
}

TEST_CASE("④ 引擎: 汇合读分支数据报配置错（说清真因）；改参后引用表重算，不再误报") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = flowOf(R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"反面"}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"甲","type":"Probe","params":{}},
            {"name":"读者","type":"Preprocess","params":{"imageFrom":"甲.image"}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"正面门","to":"甲"},{"from":"甲","to":"读者"},{"from":"源","to":"读者"}]
    })");
    FlowInstance inst = build(f);
    Outcome o = runFlow(inst);
    REQUIRE(o.node("读者"));
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("读者")->status == ToolStatus::ConfigError);
    CHECK(o.node("读者")->strErr.contains(QStringLiteral("汇合之后")));
    CHECK(o.node("读者")->strErr.contains(QStringLiteral("「甲」")));
    CHECK_FALSE(o.rep.bOk);
    // 按报错把输入图改回源：热改参数（applyParams）之后引用表重算，不再报汇合（源不出图，算子自己会报没有输入图，那是实话）
    setParam(inst, QStringLiteral("读者"), QStringLiteral("imageFrom"), QStringLiteral("源.image"));
    o = runFlow(inst);
    CHECK_FALSE(o.node("读者")->strErr.contains(QStringLiteral("汇合")));
}

TEST_CASE("④ 引擎 J3: 计入的判定一个都没真跑 → 在最后一个不适用的判定上判不合格；此前已有 NG 时不补") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = flowOf(R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"侧面"}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"反面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面","allowNone":true}},
            {"name":"判甲","type":"Judge","params":{}},
            {"name":"判乙","type":"Judge","params":{}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"源","to":"反面门"},{"from":"正面门","to":"判甲"},{"from":"反面门","to":"判乙"}]
    })");
    FlowInstance inst = build(f);
    Outcome o = runFlow(inst);   // 侧面：两个判定都不适用（勾了落空也算合格，不补落空），J3 补一条
    int nJ3 = 0;
    for (const QString& strJ : {QStringLiteral("判甲"), QStringLiteral("判乙")}) {
        CHECK(o.node(strJ)->skipReason == SkipReason::Branch);
        if (o.table.hasScalar(strJ + QStringLiteral(".ok"))) {
            CHECK_FALSE(o.table.scalar(strJ + QStringLiteral(".ok")).first().toBool());
            CHECK(o.node(strJ)->strErr.contains(QStringLiteral("一个判定都没参与")));
            ++nJ3;
        }
    }
    CHECK(nJ3 == 1);             // 只补一条（最后一个不适用的判定）
    CHECK_FALSE(o.pack.bOk);
    // 正面：判甲真跑（没配参与项，老写法照旧通过），不补
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("正面"));
    o = runFlow(inst);
    CHECK(o.node("判甲")->status == ToolStatus::Ok);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("判乙.ok")));
    CHECK(o.pack.bOk);
    // 侧面但源自己判了不合格：此前已有 NG，J3 不再补（一个根因不出两行红）
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("侧面"));
    setParam(inst, QStringLiteral("源"), QStringLiteral("okv"), 0);
    o = runFlow(inst);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("判甲.ok")));
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("判乙.ok")));
    CHECK_FALSE(o.pack.bOk);
}

TEST_CASE("④ 引擎 落空: 同源条件都按值没放行 → 最后求值的条件判不合格；有一个放行 / 全勾了放过 / 此前已 NG 都不补") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    setParam(inst, QStringLiteral("正面门"), QStringLiteral("allowNone"), false);
    setParam(inst, QStringLiteral("反面门"), QStringLiteral("allowNone"), false);
    Outcome o = runFlow(inst);   // 正面：有一个放行，不补
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("正面门.ok")));
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("反面门.ok")));
    CHECK(o.pack.bOk);
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("侧面"));
    o = runFlow(inst);           // 侧面：落空
    int nFall = 0;
    for (const QString& strG : {QStringLiteral("正面门"), QStringLiteral("反面门")}) {
        if (!o.table.hasScalar(strG + QStringLiteral(".ok"))) continue;
        CHECK_FALSE(o.table.scalar(strG + QStringLiteral(".ok")).first().toBool());
        CHECK(o.node(strG)->strErr.contains(QStringLiteral("落空")));
        CHECK(o.node(strG)->strErr.contains(QStringLiteral("侧面")));
        ++nFall;
    }
    CHECK(nFall == 1);
    CHECK_FALSE(o.pack.bOk);
    // 只勾一个放过：不是全组都勾，照样落空
    setParam(inst, QStringLiteral("正面门"), QStringLiteral("allowNone"), true);
    o = runFlow(inst);
    CHECK_FALSE(o.pack.bOk);
    // 全组都勾了放过：不补（可选加测的用法）
    setParam(inst, QStringLiteral("反面门"), QStringLiteral("allowNone"), true);
    o = runFlow(inst);
    CHECK(o.pack.bOk);
    // 此前已有 NG（源判了不合格）：不补
    setParam(inst, QStringLiteral("正面门"), QStringLiteral("allowNone"), false);
    setParam(inst, QStringLiteral("反面门"), QStringLiteral("allowNone"), false);
    setParam(inst, QStringLiteral("源"), QStringLiteral("okv"), 0);
    o = runFlow(inst);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("正面门.ok")));
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("反面门.ok")));
}

TEST_CASE("④ 引擎: 单跑与运行到此不强制执行——目标这一件不适用就记「不适用」并提示换图；单跑沿用上一轮结论算基准") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("反面"));
    const Outcome full = runFlow(inst);   // 整条跑：甲不适用，表里留下标记
    CHECK(full.node("甲")->skipReason == SkipReason::Branch);
    // 运行到此（目标在没走的支里）：不强制执行
    const Outcome toA = runFlow(inst, QStringLiteral("甲"));
    CHECK(toA.node("甲")->skipReason == SkipReason::Branch);
    CHECK(toA.rep.nodes.last().strName == QStringLiteral("甲"));   // 到目标收尾
    // 单跑甲（沿用上一轮的表）：照上一轮结论记不适用、提示换图，算子不被调
    const Outcome onlyA = runFlow(inst, QString(), QStringLiteral("甲"), &full.table);
    REQUIRE(onlyA.node("甲"));
    CHECK(onlyA.node("甲")->skipReason == SkipReason::Branch);
    CHECK(onlyA.node("甲")->strErr.contains(QStringLiteral("换一张")));
    CHECK_FALSE(onlyA.table.hasScalar(QStringLiteral("甲.text")));
    // 单跑汇合（走了的节点）：首前驱甲上一轮不适用——基准取乙，与整条跑一致（TestFlowEngine A3a 的不变式）
    const Outcome onlyJoin = runFlow(inst, QString(), QStringLiteral("汇合"), &full.table);
    REQUIRE(onlyJoin.node("汇合"));
    CHECK(onlyJoin.node("汇合")->status == ToolStatus::Ok);
    CHECK(onlyJoin.text(QStringLiteral("汇合.seenTx")).toDouble() == doctest::Approx(full.text(QStringLiteral("汇合.seenTx")).toDouble()));
    CHECK(full.text(QStringLiteral("汇合.seenTx")).toDouble() == doctest::Approx(9.0));
}

// ---- 20260928 ZJH ④ 终审复查 R1（bceaade..b35c727 的终审，逐条核过代码）----

TEST_CASE("④ 复查 R1: 停用的条件不进落空分组——不适用支里的停用门、停用的孤门都不补落空；同组有真跑且按值关门的照样落空") {
    REQUIRE(HalconEngine::init(nullptr));
    // 外层按型号分两支；A 支里再按正反面分（反面门停用）。B 型件：A 支整支不适用，停用的反面门不能算「求过值、关门」
    Flow f = flowOf(R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"B"}},
            {"name":"型号A门","type":"Condition","params":{"op":"equals","source":"源.text","value":"A","allowNone":true}},
            {"name":"型号B门","type":"Condition","params":{"op":"equals","source":"源.text","value":"B","allowNone":true}},
            {"name":"定位","type":"Probe","params":{"text":"正面"}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"定位.text","value":"正面"}},
            {"name":"反面门","type":"Condition","params":{"op":"equals","source":"定位.text","value":"反面"}},
            {"name":"乙","type":"Probe","params":{"okv":1}}
        ],
        "edges": [{"from":"源","to":"型号A门"},{"from":"源","to":"型号B门"},{"from":"型号A门","to":"定位"},
                  {"from":"定位","to":"正面门"},{"from":"定位","to":"反面门"},{"from":"型号B门","to":"乙"}]
    })");
    f.node(QStringLiteral("反面门"))->bEnabled = false;
    FlowInstance inst = build(f);
    Outcome o = runFlow(inst);
    CHECK(o.node("正面门")->skipReason == SkipReason::Branch);
    CHECK(o.node("反面门")->skipReason == SkipReason::Disabled);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("反面门.ok")));   // 原先：停用的反面门算「求过值、关门」，每个 B 件补落空
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("正面门.ok")));
    CHECK(o.pack.bOk);
    // A 型件、定位读到「侧面」：正面门真跑、按值关门，反面门停用——照样落空，写在真跑的正面门上
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("A"));
    setParam(inst, QStringLiteral("定位"), QStringLiteral("text"), QStringLiteral("侧面"));
    o = runFlow(inst);
    REQUIRE(o.table.hasScalar(QStringLiteral("正面门.ok")));
    CHECK_FALSE(o.table.scalar(QStringLiteral("正面门.ok")).first().toBool());
    CHECK(o.node("正面门")->status == ToolStatus::Ok);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("反面门.ok")));
    CHECK_FALSE(o.pack.bOk);
    // 停用门的「落空也算合格」不算数：唯一真跑的组员（正面门）勾了放过就不补落空——停用的反面门没勾也一样（它不在组里）
    setParam(inst, QStringLiteral("正面门"), QStringLiteral("allowNone"), true);
    o = runFlow(inst);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("正面门.ok")));
    CHECK(o.pack.bOk);
    // 停用的孤门：它那一支不跑（画布提示「那一支不跑」），不因为「关门」每件补落空
    Flow g = flowOf(R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"X"}},
            {"name":"加测门","type":"Condition","params":{"op":"equals","source":"源.text","value":"X"}},
            {"name":"加测","type":"Probe","params":{"okv":1}},
            {"name":"主测","type":"Probe","params":{"okv":1}}
        ],
        "edges": [{"from":"源","to":"加测门"},{"from":"加测门","to":"加测"},{"from":"源","to":"主测"}]
    })");
    g.node(QStringLiteral("加测门"))->bEnabled = false;
    FlowInstance inst2 = build(g);
    o = runFlow(inst2);
    CHECK(o.node("加测")->skipReason == SkipReason::Branch);
    CHECK_FALSE(o.table.hasScalar(QStringLiteral("加测门.ok")));
    CHECK(o.pack.bOk);
}

TEST_CASE("④ 复查 R1: 关着的门不算走了的前驱——门直连汇合时，基准取真正走了的那一支（两种连线顺序都对）") {
    REQUIRE(HalconEngine::init(nullptr));
    // 反面件：反面门 → 定位（发 7）→ 卡尺；正面门（关着）直连卡尺。原先连线顺序是 [正面门, 定位] 时基准取关着的门继承来的源的 5
    const char* kGateFirst = R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"反面","baseTx":5}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"反面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面","allowNone":true}},
            {"name":"定位","type":"Probe","params":{"baseTx":7}},
            {"name":"卡尺","type":"Probe","params":{}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"源","to":"反面门"},{"from":"反面门","to":"定位"},
                  {"from":"正面门","to":"卡尺"},{"from":"定位","to":"卡尺"}]
    })";
    const char* kLiveFirst = R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"反面","baseTx":5}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"反面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面","allowNone":true}},
            {"name":"定位","type":"Probe","params":{"baseTx":7}},
            {"name":"卡尺","type":"Probe","params":{}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"源","to":"反面门"},{"from":"反面门","to":"定位"},
                  {"from":"定位","to":"卡尺"},{"from":"正面门","to":"卡尺"}]
    })";
    for (const char* szFlow : {kGateFirst, kLiveFirst}) {
        FlowInstance inst = build(flowOf(szFlow));
        const Outcome o = runFlow(inst);
        REQUIRE(o.node("卡尺"));
        CHECK(o.node("卡尺")->status == ToolStatus::Ok);
        CHECK(o.text(QStringLiteral("卡尺.seenTx")).toDouble() == doctest::Approx(7.0));
    }
}

TEST_CASE("④ 复查 R1: 单跑条件时清掉上一轮落空写的不合格——改完比较值当场转中性") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    setParam(inst, QStringLiteral("正面门"), QStringLiteral("allowNone"), false);
    setParam(inst, QStringLiteral("反面门"), QStringLiteral("allowNone"), false);
    setParam(inst, QStringLiteral("源"), QStringLiteral("text"), QStringLiteral("侧面"));
    const Outcome full = runFlow(inst);   // 落空：最后求值的那个门写了 ok=false
    QString strFell;
    for (const QString& strG : {QStringLiteral("正面门"), QStringLiteral("反面门")}) {
        if (full.table.hasScalar(strG + QStringLiteral(".ok"))) strFell = strG;
    }
    REQUIRE_FALSE(strFell.isEmpty());
    setParam(inst, strFell, QStringLiteral("value"), QStringLiteral("侧面"));   // 比较值改对：这个门放行了
    const Outcome only = runFlow(inst, QString(), strFell, &full.table);
    REQUIRE(only.node(strFell));
    CHECK(only.node(strFell)->status == ToolStatus::Ok);
    bool bSeen = false;
    for (const NodeBrief& b : only.pack.nodes) {
        if (b.strNode != strFell) continue;
        bSeen = true;
        CHECK(b.nGate == 1);
        CHECK(b.bOk);   // 原先：上一轮落空写的 ok=false 留在表里，卡片仍是红的「落空」
    }
    CHECK(bSeen);
}

TEST_CASE("④ 复查 R1: 截止已过时条件记超时、它那一支也记超时——不把超时说成「不适用」") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst = build(flowOf(kTwoBranches));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.nDeadlineUs = 1;   // 一开始就过了截止：每个节点都该记超时
    const RunReport rep = FlowEngine::run(inst, rc, QString(), QString());
    REQUIRE(rep.nodes.size() == 6);
    for (const NodeReport& nr : rep.nodes) {
        CHECK_MESSAGE(nr.status == ToolStatus::Timeout, nr.strName.toStdString());   // 原先：条件与两支记 Skipped（不适用）
    }
    for (const QString& strKey : table.scalarKeys()) CHECK_FALSE(strKey.endsWith(QStringLiteral(".skipped")));
}

TEST_CASE("④ 复查 R1: 落空时汇合在所有分支之后的 PLC 写照样跑（NG 要送得出去）；归关着的门管的 PLC 写不跑") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = flowOf(R"({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"侧面"}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面"}},
            {"name":"反面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"反面"}},
            {"name":"甲","type":"Probe","params":{}},
            {"name":"乙","type":"Probe","params":{}},
            {"name":"写结果","type":"PlcWrite","params":{}},
            {"name":"写正面","type":"PlcWrite","params":{}},
            {"name":"汇合","type":"Probe","params":{}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"源","to":"反面门"},{"from":"正面门","to":"甲"},{"from":"反面门","to":"乙"},
                  {"from":"甲","to":"写结果"},{"from":"乙","to":"写结果"},{"from":"甲","to":"写正面"},
                  {"from":"甲","to":"汇合"},{"from":"乙","to":"汇合"}]
    })");
    FlowInstance inst = build(f);
    const Outcome o = runFlow(inst);
    REQUIRE(o.node("写结果"));
    // 写结果被调了（这里没配通信，它自己报失败——说明跑到了它；产线上它会把 NG 写出去）
    CHECK(o.node("写结果")->status != ToolStatus::Skipped);
    CHECK(o.node("写结果")->strErr.contains(QStringLiteral("未配置通信")));
    CHECK(o.node("写正面")->status == ToolStatus::Skipped);   // 归关着的正面门管：分支里的输出，这一件不写
    CHECK(o.node("写正面")->skipReason == SkipReason::Branch);
    CHECK(o.node("汇合")->skipReason == SkipReason::Branch);  // 普通节点不变：前驱全不适用就不适用
    CHECK_FALSE(o.pack.bOk);
}

TEST_CASE("P5c 引擎: 计算节点在汇合之后读分支里的节点——不报汇合配置错，读不适用节点的那条规则按不适用处理") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = flowOf(R"js({
        "nodes": [
            {"name":"源","type":"Probe","params":{"text":"反面"}},
            {"name":"正面门","type":"Condition","params":{"op":"equals","source":"源.text","value":"正面","allowNone":true}},
            {"name":"甲","type":"Probe","params":{"text":"x"}},
            {"name":"计算","type":"Calc","params":{"rules":"[{\"name\":\"甲支\",\"expr\":\"{甲.text} == 'x'\"},{\"name\":\"源\",\"expr\":\"{源.text} == '反面'\"}]"}}
        ],
        "edges": [{"from":"源","to":"正面门"},{"from":"正面门","to":"甲"},{"from":"甲","to":"计算"},{"from":"源","to":"计算"}]
    })js");
    FlowInstance inst = build(f);
    Outcome o = runFlow(inst);
    REQUIRE(o.node("计算"));
    CHECK(o.node("甲")->skipReason == SkipReason::Branch);
    CHECK(o.node("计算")->status == ToolStatus::Ok);
    CHECK_FALSE(o.node("计算")->strErr.contains(QStringLiteral("汇合")));
    const QVector<CheckItem> vecItems = checkItemsFromList(o.table.scalar(QStringLiteral("计算.items")));
    REQUIRE(vecItems.size() == 1);                                       // 甲支那条不适用，只剩一条
    CHECK(vecItems[0].strName == QStringLiteral("源"));
    CHECK(o.table.scalar(QStringLiteral("计算.ok")).value(0).toBool());
}
