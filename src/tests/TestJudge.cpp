// 20260903 ZJH 判定：上游 ok 的 AND + 四槽规则（差/比、限值、缺字段 NaN 不通过）；items 只含规则项
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadJudge(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("Judge"));
}
// 20260903 ZJH 造一张带两个上游节点的结果表：找圆 diameter=42、卡尺 value=9，各自 ok 可指定
ResultTable makeTable(bool bCircleOk, bool bCaliperOk) {
    ResultTable t;
    t.setScalar("找圆", "diameter", {42.0});
    t.setScalar("找圆", kFieldOk, {bCircleOk});
    CheckItem d; d.strName = "直径"; d.dValue = 42.0; d.bOk = bCircleOk;
    t.setScalar("找圆", kFieldItems, checkItemsToList({d}));
    t.setScalar("卡尺", "value", {9.0});
    t.setScalar("卡尺", kFieldOk, {bCaliperOk});
    t.setScalar("图像源", kFieldOk, {true});
    return t;
}
}
TEST_CASE("判定: 上游 AND、规则差值在限内通过、缺字段 NaN 不通过、useNodes 显式指定") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    CHECK(pTool->category() == "判定");
    bool bHasRule4Name = false;
    for (const ParamSpec& s : pTool->paramSpecs()) { if (s.strKey == "rule4Name") { bHasRule4Name = true; CHECK(s.tier == ParamTier::Judge); CHECK(s.strGroup == "规则4"); } }
    CHECK(bHasRule4Name);
    ParamSet ps;
    ps.set("rule1Left", "找圆.diameter"); ps.set("rule1Right", "卡尺.value"); ps.set("rule1Op", "diff");
    ps.set("rule1Min", 30.0); ps.set("rule1Max", 36.0); ps.set("rule1Name", "直径−环宽");
    ps.set("rule2Left", "找圆.diameter"); ps.set("rule2Right", "卡尺.value"); ps.set("rule2Op", "ratio"); ps.set("rule2Name", "直径/环宽");   // 不限：恒通过
    ps.set("rule3Left", "找圆.nope"); ps.set("rule3Right", "卡尺.value"); ps.set("rule3Op", "diff"); ps.set("rule3Name", "缺字段");
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table = makeTable(true, true);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);                              // 20260903 ZJH 业务结果不是故障：状态永远 Ok
    CHECK_FALSE(table.scalar("判定.ok")[0].toBool());                        // 规则 3 缺字段 → 工位不通过
    CHECK(table.scalar("判定.rule1Value")[0].toDouble() == doctest::Approx(33.0));
    CHECK(table.scalar("判定.rule2Value")[0].toDouble() == doctest::Approx(42.0 / 9.0));
    CHECK(std::isnan(table.scalar("判定.rule3Value")[0].toDouble()));
    CHECK(ctx.strError.contains("找圆.nope"));
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("判定.items"));
    REQUIRE(items.size() == 3);                                             // 只含规则项，不复制上游的「直径」
    CHECK(items[0].strName == "直径−环宽"); CHECK(items[0].bOk); CHECK(items[0].dValue == doctest::Approx(33.0));
    CHECK(items[1].bOk);
    CHECK_FALSE(items[2].bOk);
    // 20260903 ZJH 去掉规则 3：全通过
    ps.set("rule3Left", ""); ps.set("rule3Right", ""); ps.set("rule3Name", "");
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("判定.ok")[0].toBool());
    // 20260903 ZJH 上游卡尺不通过 → AND 为假；只勾找圆则不受卡尺影响
    ResultTable t2 = makeTable(true, false);
    rc.pTable = &t2;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t2.scalar("判定.ok")[0].toBool());
    ps.set("useNodes", "找圆");
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t2.scalar("判定.ok")[0].toBool());
    ps.set("useNodes", "找圆;不存在");
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t2.scalar("判定.ok")[0].toBool());                          // 点名的节点没有 ok 键：当不通过并说明
    CHECK(ctx.strError.contains("不存在"));
}
TEST_CASE("判定: 规则限值越界钳制回显，load(save()) 恒等，空槽跳过") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("rule1Min", -5e9);                                               // 越下界 → 钳到 -1e9（不限）
    QStringList fixes;
    QString strErr;
    ParamSet checked = ps;
    REQUIRE(ParamSet::validate(pTool->paramSpecs(), checked, &strErr, &fixes));
    CHECK(checked.value("rule1Min").toDouble() == doctest::Approx(-1e9));
    CHECK_FALSE(fixes.isEmpty());
    REQUIRE(pTool->applyParams(checked, &strErr));
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Judge");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    ResultTable t; t.setScalar("A", kFieldOk, {true});
    RunContext rc; rc.pTable = &t;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t.scalar("判定.ok")[0].toBool());                                  // 没有规则、上游全 ok
    CHECK(checkItemsFromList(t.scalar("判定.items")).isEmpty());
}
