// 20260903 ZJH 引擎：实例化、串行报告、基准坐标系传递、失败不中断、停止短路、截止超时、热更新
#include <doctest/doctest.h>
#include "FlowEngine.h"
#include "HalconEngine.h"
#include "LogThrottle.h"
#include <QJsonDocument>
#include <QThread>
#include <atomic>

using namespace quartz::vision;
using namespace quartz::abi;

namespace quartz::tests {

// 20260903 ZJH 内建测试算子：可睡、可失败、可为下游发基准坐标系；把自己看到的基准 x 平移与节点序号写进结果表
class SpyTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("Spy"); }
    QString displayName() const override { return QStringLiteral("侦察"); }
    QString category() const override { return QStringLiteral("输出"); }
    const QVector<ParamSpec>& paramSpecs() const override {
        static const QVector<ParamSpec> s_vecSpecs = [] {
            ParamSpec delay; delay.strKey = "delayMs"; delay.strLabel = "睡"; delay.tier = ParamTier::Expert; delay.strGroup = "测试"; delay.type = ParamType::Int; delay.varDefault = 0; delay.varMin = 0; delay.varMax = 1000;
            ParamSpec fail;  fail.strKey = "fail";     fail.strLabel = "失败"; fail.tier = ParamTier::Expert; fail.strGroup = "测试"; fail.type = ParamType::Bool; fail.varDefault = false;
            ParamSpec base;  base.strKey = "emitBase"; base.strLabel = "发基准"; base.tier = ParamTier::Expert; base.strGroup = "测试"; base.type = ParamType::Bool; base.varDefault = false;
            return QVector<ParamSpec>{delay, fail, base};
        }();
        return s_vecSpecs;
    }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet& params, QString* pErr) override {
        ParamSet checked = params;
        if (!ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_nDelayMs = checked.value("delayMs").toInt();
        m_bFail = checked.value("fail").toBool();
        m_bEmitBase = checked.value("emitBase").toBool();
        return true;
    }
    ToolStatus run(ToolContext& ctx) override {
        for (int nLeft = m_nDelayMs; nLeft > 0; nLeft -= 10) {
            if (ctx.stopRequested()) return ToolStatus::Aborted;
            QThread::msleep(static_cast<unsigned long>(nLeft < 10 ? nLeft : 10));
        }
        ctx.table().setScalar(ctx.strNode, "index", {ctx.nNodeIndex});
        ctx.table().setScalar(ctx.strNode, "baseTx", {ctx.hoBase.ConvertToTuple()[2].D()});
        if (m_bEmitBase) {
            HalconCpp::HHomMat2D hoMat;
            hoMat.HomMat2dIdentity();
            ctx.table().setFrameMat(ctx.strNode, "base", hoMat.HomMat2dTranslate(5.0, 7.0));
        }
        if (m_bFail) { ctx.strError = "spy fail"; return ToolStatus::Failed; }
        return ToolStatus::Ok;
    }
    void save(QJsonObject& o) const override { o.insert("delayMs", m_nDelayMs); o.insert("fail", m_bFail); o.insert("emitBase", m_bEmitBase); }
    void load(const QJsonObject& o) override { m_nDelayMs = o.value("delayMs").toInt(); m_bFail = o.value("fail").toBool(); m_bEmitBase = o.value("emitBase").toBool(); }
private:
    int  m_nDelayMs = 0;
    bool m_bFail = false;
    bool m_bEmitBase = false;
};

}

static ToolRegistry& spyRegistry() {
    static ToolRegistry s_registry;
    if (!s_registry.has("Spy")) {
        QString strErr;
        s_registry.registerTool("Spy", [] { return std::unique_ptr<ITool>(new quartz::tests::SpyTool); }, &strErr);
    }
    return s_registry;
}

static Flow chain(const char* szJson) {
    Flow f;
    QString strErr;
    REQUIRE_MESSAGE(f.fromJson(QJsonDocument::fromJson(QByteArray(szJson)).object(), &strErr), strErr.toStdString());
    return f;
}

static const char* kChain = R"({
    "nodes": [{"name":"a","type":"Spy","params":{}},{"name":"b","type":"Spy","params":{}},{"name":"c","type":"Spy","params":{}}],
    "edges": [{"from":"a","to":"b"},{"from":"b","to":"c"}]
})";

TEST_CASE("FlowEngine: 实例化与串行运行，报告含每节点状态、耗时与序号") {
    REQUIRE(HalconEngine::init(nullptr));
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(chain(kChain), spyRegistry(), inst, &strErr), strErr.toStdString());
    CHECK(inst.order == QStringList{"a", "b", "c"});
    CHECK(inst.tools.size() == 3);
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.strStation = "工位1";
    rc.nRunSeq = 7;
    const RunReport rep = FlowEngine::run(inst, rc);
    CHECK(rep.bOk);
    CHECK_FALSE(rep.bAborted);
    REQUIRE(rep.nodes.size() == 3);
    CHECK(rep.nodes[1].strName == "b");
    CHECK(rep.nodes[1].status == ToolStatus::Ok);
    CHECK(rep.nodes[1].nUs >= 0);
    CHECK(rep.nTotalUs >= rep.nodes[0].nUs);
    CHECK(table.scalar("b.index")[0].toInt() == 1);
    CHECK(table.scalar("c.index")[0].toInt() == 2);
}

TEST_CASE("FlowEngine: 基准坐标系取自第一个前驱的 base，否则单位阵") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);
    f.node("a")->params.set("emitBase", true);
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    REQUIRE(FlowEngine::run(inst, rc).bOk);
    CHECK(table.scalar("a.baseTx")[0].toDouble() == doctest::Approx(0.0));   // 没有前驱：单位阵
    CHECK(table.scalar("b.baseTx")[0].toDouble() == doctest::Approx(5.0));   // a 发了 base
    CHECK(table.scalar("c.baseTx")[0].toDouble() == doctest::Approx(0.0));   // b 没发：回到单位阵，不继承
}

TEST_CASE("FlowEngine: 失败不中断后续；停止短路记 Aborted；截止已过记 Timeout") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow f = chain(kChain);
    f.node("b")->params.set("fail", true);
    FlowInstance inst;
    QString strErr;
    REQUIRE(FlowEngine::instantiate(f, spyRegistry(), inst, &strErr));
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);
        REQUIRE(rep.nodes.size() == 3);
        CHECK(rep.nodes[1].status == ToolStatus::Failed);
        CHECK(rep.nodes[1].strErr == "spy fail");
        CHECK(table.hasScalar("c.index"));                                    // 20260903 ZJH b 失败了 c 照跑
    }
    {
        ResultTable table;
        std::atomic_bool bStop{true};
        RunContext rc;
        rc.pTable = &table;
        rc.pStop = &bStop;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK(rep.bAborted);
        CHECK_FALSE(rep.bOk);
        REQUIRE(rep.nodes.size() == 1);
        CHECK(rep.nodes[0].status == ToolStatus::Aborted);
        CHECK_FALSE(table.hasScalar("a.index"));                              // 一个节点都没跑
    }
    {
        ResultTable table;
        RunContext rc;
        rc.pTable = &table;
        rc.nDeadlineUs = quartz::foundation::nowUs() - 1;
        const RunReport rep = FlowEngine::run(inst, rc);
        CHECK_FALSE(rep.bOk);
        CHECK_FALSE(rep.bAborted);
        REQUIRE(rep.nodes.size() == 3);
        for (const NodeReport& nr : rep.nodes) CHECK(nr.status == ToolStatus::Timeout);
    }
}

TEST_CASE("FlowEngine: instantiate 拒绝未登记类型；applyParams 热更新生效并回显修正") {
    REQUIRE(HalconEngine::init(nullptr));
    Flow bad = chain(kChain);
    bad.node("a")->strType = "Nope";
    FlowInstance instBad;
    QString strErr;
    CHECK_FALSE(FlowEngine::instantiate(bad, spyRegistry(), instBad, &strErr));
    CHECK(strErr.contains("未登记"));
    FlowInstance inst;
    REQUIRE(FlowEngine::instantiate(chain(kChain), spyRegistry(), inst, &strErr));
    ParamSet ps;
    ps.set("delayMs", 5000);                                                  // 越界，钳到 1000
    QStringList fixes;
    REQUIRE(FlowEngine::applyParams(inst, "a", ps, &strErr, &fixes));
    REQUIRE(fixes.size() == 1);
    CHECK(fixes[0].contains("delayMs"));
    CHECK(inst.flow.node("a")->params.value("delayMs").toInt() == 1000);       // 快照记的是生效值
    CHECK_FALSE(FlowEngine::applyParams(inst, "没有", ps, &strErr));
    ps.set("delayMs", 30);
    REQUIRE(FlowEngine::applyParams(inst, "a", ps, &strErr));
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc);
    CHECK(rep.bOk);
    CHECK(rep.nodes[0].nUs >= 30000);                                          // 20260903 ZJH 新参数下一轮生效
}

TEST_CASE("LogThrottle: 同键同状态窗口内只放行一条，状态变化立即放行，恢复 Ok 报一次并带略过计数") {
    quartz::vision::LogThrottle th(5'000'000);   // 5 s 窗口
    int nSup = -1;
    CHECK(th.shouldLog("卡尺", 4, 1'000'000, &nSup));        // 第一条 Failed：放行
    CHECK(nSup == 0);
    CHECK_FALSE(th.shouldLog("卡尺", 4, 2'000'000, &nSup));  // 1 s 后同状态：压住
    CHECK_FALSE(th.shouldLog("卡尺", 4, 3'000'000, &nSup));
    CHECK(th.shouldLog("卡尺", 2, 3'500'000, &nSup));        // 状态变了（BadInput）：立即放行，带上略过的 2 条
    CHECK(nSup == 2);
    CHECK_FALSE(th.shouldLog("卡尺", 2, 4'000'000, &nSup));
    CHECK(th.shouldLog("卡尺", 2, 9'000'000, &nSup));        // 窗口到期：放行，略过 1 条
    CHECK(nSup == 1);
    CHECK(th.shouldLog("找圆", 4, 9'000'000, &nSup));        // 不同键互不影响
    CHECK(nSup == 0);
    CHECK_FALSE(th.shouldLog("卡尺", 2, 9'500'000, &nSup));
    CHECK(th.noteOk("卡尺", &nSup));                         // 恢复 Ok：报一次，期间略过 1 条
    CHECK(nSup == 1);
    CHECK_FALSE(th.noteOk("卡尺", &nSup));                   // 一直 Ok：不报
    CHECK_FALSE(th.noteOk("从没坏过", &nSup));
    CHECK(th.shouldLog("卡尺", 4, 9'600'000, &nSup));        // 恢复后再坏：立即放行（窗口从头算）
    CHECK(nSup == 0);
}
