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
// 20260927 ZJH ④ 条件跳过（J2：随分支没走的节点不参与；Ruling ④-c：停用的节点保持现口径）：
// 引擎给不适用的节点写 <节点>.skipped="branch"。判定据此：点名的不适用节点不参与、规则读它的不参与、读没参与的规则值的也不参与；
// 显式配置的项全都不参与 → 判不合格（没得判就说没得判）；点名的**停用**节点（没有标记）照旧当不通过
TEST_CASE("④ 判定: 不适用的节点不参与；显式配置全不参与判不合格；停用的节点照旧当不通过") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    QString strErr;
    // ① useNodes 点名两个，其中一个不适用：只判走了的那个
    ParamSet ps;
    ps.set("useNodes", "找圆;卡尺");
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable t = makeTable(true, false);   // 卡尺 ok=false，但它这一件不适用
    t.setScalar("卡尺", kFieldSkipped, {QStringLiteral("branch")});
    RunContext rc; rc.pTable = &t;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t.scalar("判定.ok")[0].toBool());          // 卡尺不参与，找圆通过
    CHECK(ctx.strError.isEmpty());
    // ② 点名的全都不适用：没有可判的项 → 不合格，并说清
    t.setScalar("找圆", kFieldSkipped, {QStringLiteral("branch")});
    ctx.strError.clear();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t.scalar("判定.ok")[0].toBool());
    CHECK(ctx.strError.contains(QStringLiteral("没有可判的项")));
    // ③ 停用（没有标记、也没有 ok 键）的点名节点：照旧当不通过（不采纳放宽，免得停用被点名的节点绕开 J1）
    ResultTable t2 = makeTable(true, true);
    t2.setScalar("停用的", kFieldSkipped, {});      // 空列表 = 没有标记（单跑时节点真跑会把旧标记写成空）
    ps.set("useNodes", "找圆;停用的");
    REQUIRE(pTool->applyParams(ps, &strErr));
    rc.pTable = &t2;
    ctx.strError.clear();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t2.scalar("判定.ok")[0].toBool());
    CHECK(ctx.strError.contains("停用的.ok"));
    // ④ 规则一侧读不适用节点：这条不参与（不出检查项、值写空），另一条照判；读那条规则值的规则也不参与
    ParamSet ps2;
    ps2.set("rule1Left", "找圆.diameter"); ps2.set("rule1Right", "卡尺.value"); ps2.set("rule1Min", 30.0); ps2.set("rule1Max", 36.0);
    ps2.set("rule2Left", "找圆.diameter"); ps2.set("rule2Right", "找圆.diameter"); ps2.set("rule2Min", -1.0); ps2.set("rule2Max", 1.0);
    ps2.set("rule3Left", "判定.rule1Value"); ps2.set("rule3Right", "找圆.diameter"); ps2.set("rule3Min", -100.0); ps2.set("rule3Max", 100.0);
    REQUIRE(pTool->applyParams(ps2, &strErr));
    ResultTable t3 = makeTable(true, true);
    t3.setScalar("卡尺", kFieldSkipped, {QStringLiteral("branch")});
    rc.pTable = &t3;
    ctx.strError.clear();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(t3.scalar("判定.ok")[0].toBool());          // 规则 1、3 不参与，规则 2（找圆自比 = 0）通过
    CHECK(t3.scalar("判定.rule1Value").isEmpty());
    CHECK(t3.scalar("判定.rule3Value").isEmpty());
    const QVector<CheckItem> items = checkItemsFromList(t3.scalar("判定.items"));
    REQUIRE(items.size() == 1);                          // 只有规则 2 出检查项
    CHECK(items[0].bOk);
    // ⑤ 别的字段是空列表（一个斑点都没找到）照旧读成 NaN 不通过——那是真没量到，不能当不参与放过去
    ParamSet ps3;
    ps3.set("rule1Left", "斑点.area"); ps3.set("rule1Right", "找圆.diameter"); ps3.set("rule1Min", -1e6); ps3.set("rule1Max", 1e6);
    REQUIRE(pTool->applyParams(ps3, &strErr));
    ResultTable t4 = makeTable(true, true);
    t4.setScalar("斑点", "area", {});
    rc.pTable = &t4;
    ctx.strError.clear();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK_FALSE(t4.scalar("判定.ok")[0].toBool());
}

TEST_CASE("⑤a 判定: 规则读到多值字段不取第一个——判不合格、报配置错并单独点名（不混进缺字段）；一个值的列表照常") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("rule1Left", "匹配.scores"); ps.set("rule1Right", "卡尺.value"); ps.set("rule1Op", "diff");
    ps.set("rule2Left", "找圆.nope"); ps.set("rule2Right", "卡尺.value");   // 另一条缺字段：两种原因各说各的
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table = makeTable(true, true);
    table.setScalar("匹配", "scores", {0.9, 0.8, 0.7});   // 一图三件：三个值
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::ConfigError);   // 原先：静默取 0.9，只判了最好的那一个
    CHECK_FALSE(table.scalar("判定.ok")[0].toBool());
    CHECK(std::isnan(table.scalar("判定.rule1Value")[0].toDouble()));
    CHECK(ctx.strError.contains("多值字段"));
    CHECK(ctx.strError.contains("匹配.scores"));
    CHECK(ctx.strError.contains("3 个"));
    CHECK(ctx.strError.contains("缺字段"));                  // 缺字段那条照旧报
    CHECK_FALSE(ctx.strError.contains("缺字段：匹配.scores"));   // 多值不混进缺字段
    // 一个值的列表（单值即 N=1）照常判
    table.setScalar("匹配", "scores", {0.9});
    ps.set("rule2Left", ""); ps.set("rule2Right", "");
    REQUIRE(pTool->applyParams(ps, &strErr));
    ToolContext ctx2(rc); ctx2.strNode = "判定";
    CHECK(pTool->run(ctx2) == ToolStatus::Ok);
    CHECK(table.scalar("判定.rule1Value")[0].toDouble() == doctest::Approx(0.9 - 9.0));
}

TEST_CASE("⑤a 判定多值取法: 每个都在限内取最差的那个并点名第几个、取最小 / 取最大；右侧可空（拿左字段直接比）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("rule1Agg", "all"); ps.set("rule1Left", "匹配.scores"); ps.set("rule1Min", 0.7); ps.set("rule1Name", "分数");
    ps.set("rule2Agg", "min"); ps.set("rule2Left", "匹配.scores"); ps.set("rule2Min", 0.5);
    ps.set("rule3Agg", "max"); ps.set("rule3Left", "匹配.scores"); ps.set("rule3Max", 0.85);
    ps.set("rule4Left", "卡尺.value"); ps.set("rule4Min", 8.0); ps.set("rule4Max", 10.0);   // 只收单值、右侧空：拿 9 直接比
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    ResultTable table = makeTable(true, true);
    table.setScalar("匹配", "scores", {0.9, 0.62, 0.8});
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "判定";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);   // 取法合法：不是配置错
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("判定.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].dValue == doctest::Approx(0.62));   // 每个都在限内：最差的那个（第 2 个，低于下限 0.7）
    CHECK_FALSE(items[0].bOk);
    CHECK(items[1].dValue == doctest::Approx(0.62));   // 取最小
    CHECK(items[1].bOk);
    CHECK(items[2].dValue == doctest::Approx(0.9));    // 取最大，超上限 0.85
    CHECK_FALSE(items[2].bOk);
    CHECK(items[3].dValue == doctest::Approx(9.0));    // 右侧空：左值本身
    CHECK(items[3].bOk);
    CHECK(table.scalar("判定.rule1Value").size() == 1);   // 参与的聚合规则恒写一个值（不与「空列表 = 不参与」混）
    CHECK_FALSE(table.scalar("判定.ok")[0].toBool());
    CHECK(ctx.strError.contains("3 个里第 2 个"));
    CHECK(ctx.strError.contains("低于下限"));
    CHECK(ctx.strError.contains("超上限"));
    // 都在限内：最差的 = 离限最近的那个（0.75 离下限 0.7 最近）
    table.setScalar("匹配", "scores", {0.9, 0.75, 0.8});
    ToolContext ctx2(rc); ctx2.strNode = "判定";
    pTool->run(ctx2);
    CHECK(checkItemsFromList(table.scalar("判定.items"))[0].dValue == doctest::Approx(0.75));
    CHECK(checkItemsFromList(table.scalar("判定.items"))[0].bOk);
    // 两侧都不限：取最大（最大的那个不排第一，免得「取第一个」也碰巧对）
    table.setScalar("匹配", "scores", {0.75, 0.9, 0.8});
    ps.set("rule1Min", -1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ToolContext ctx3(rc); ctx3.strNode = "判定";
    pTool->run(ctx3);
    CHECK(checkItemsFromList(table.scalar("判定.items"))[0].dValue == doctest::Approx(0.9));
}

TEST_CASE("⑤a 判定多值取法: 一个值都没有 / 有一个没量到都判不合格并说清；右侧填了多值报配置错；右侧单值按运算逐个合成") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadJudge(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("rule1Agg", "all"); ps.set("rule1Left", "匹配.scores"); ps.set("rule1Min", 0.5);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    ResultTable table = makeTable(true, true);
    RunContext rc; rc.pTable = &table;
    // 空列表：「全部在限内」对空集为真——不能因此放行
    table.setScalar("匹配", "scores", {});
    ToolContext c1(rc); c1.strNode = "判定";
    pTool->run(c1);
    CHECK(std::isnan(table.scalar("判定.rule1Value")[0].toDouble()));
    CHECK_FALSE(table.scalar("判定.ok")[0].toBool());
    CHECK(c1.strError.contains("一个值都没有"));
    // 有一个没量到（NaN）：判不合格并点名第几个（最小 / 最大也一样，不跳过）
    table.setScalar("匹配", "scores", {0.9, std::numeric_limits<double>::quiet_NaN(), 0.8});
    for (const char* szAgg : {"all", "min", "max"}) {
        ps.set("rule1Agg", szAgg);
        REQUIRE(pTool->applyParams(ps, &strErr));
        ToolContext c2(rc); c2.strNode = "判定";
        pTool->run(c2);
        CHECK_MESSAGE(std::isnan(table.scalar("判定.rule1Value")[0].toDouble()), szAgg);
        CHECK_MESSAGE(c2.strError.contains("第 2 个没量到"), szAgg);
    }
    // 右侧单值：逐个与它相减再取最大（每个分数减去 0.5 的基准）
    table.setScalar("匹配", "scores", {0.9, 0.7});
    table.setScalar("基准", "v", {0.5});
    ps.set("rule1Agg", "max"); ps.set("rule1Right", "基准.v"); ps.set("rule1Op", "diff");
    REQUIRE(pTool->applyParams(ps, &strErr));
    ToolContext c3(rc); c3.strNode = "判定";
    CHECK(pTool->run(c3) == ToolStatus::Ok);
    CHECK(table.scalar("判定.rule1Value")[0].toDouble() == doctest::Approx(0.4));
    // 右侧填了多值：配置错（右侧只收一个值）
    table.setScalar("基准", "v", {0.5, 0.6});
    ToolContext c4(rc); c4.strNode = "判定";
    CHECK(pTool->run(c4) == ToolStatus::ConfigError);
    CHECK(c4.strError.contains("多值字段"));
    // 取法存盘再读回不丢（漏了 toJson 的表现是退回「只收单值」）
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("Judge");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2.value("rule1Agg").toString() == QStringLiteral("max"));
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
