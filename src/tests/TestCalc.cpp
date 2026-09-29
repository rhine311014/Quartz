// 20260929 ZJH P5b（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §3，先红后绿）：「计算」节点——
// 规则求值判上下限、真假规则、Warn 级不进 ok、不适用不出检查项、数据问题判 NG / 规则写错报配置错（应用参数不拒绝）、
// value1 … value8 固定槽、配了规则却一条都没参与判 NG、存盘读回恒等
#include <doctest/doctest.h>
#include "CalcRules.h"   // 20260929 ZJH P5e-1：规则解析（公共目录）
#include "CheckItem.h"
#include "ITool.h"
#include "ParamSet.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolContext.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
ToolRegistry& reg() {
    static ToolRegistry s;
    static bool b = false;
    if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s); b = true; }
    return s;
}
// 20260929 ZJH 建一个计算节点、套上规则（经规格校验，与引擎 instantiate 同一条路）；应用参数不因规则内容拒绝
std::unique_ptr<ITool> makeCalc(const char* szRules) {
    auto p = reg().create(QStringLiteral("Calc"));
    REQUIRE(p);
    ParamSet ps;
    ps.set(QStringLiteral("rules"), QString::fromUtf8(szRules));
    QString strErr;
    REQUIRE(ParamSet::validate(p->paramSpecs(), ps, &strErr));
    REQUIRE_MESSAGE(p->applyParams(ps, &strErr), strErr.toStdString());
    return p;
}
// 20260929 ZJH 上游的结果表：卡尺1.x=3、卡尺2.x=13、找圆.ok=true、斑点.面积={10,20,30}、读码.文字="AB"；分支B 这一件不适用
ResultTable upstream() {
    ResultTable t;
    t.setScalar(QStringLiteral("卡尺1"), QStringLiteral("x"), {3.0});
    t.setScalar(QStringLiteral("卡尺2"), QStringLiteral("x"), {13.0});
    t.setScalar(QStringLiteral("找圆"), QStringLiteral("ok"), {true});
    t.setScalar(QStringLiteral("斑点"), QStringLiteral("面积"), {10.0, 20.0, 30.0});
    t.setScalar(QStringLiteral("读码"), QStringLiteral("文字"), {QStringLiteral("AB")});
    t.setScalar(QStringLiteral("分支B"), QLatin1String(kFieldSkipped), {QLatin1String(kSkipBranch)});
    return t;
}
struct Run {
    ToolStatus         st = ToolStatus::Ok;
    bool               bOk = false;
    QString            strErr;
    QVector<CheckItem> vecItems;
    QVariantList       lstValues;
};
Run runCalc(ITool& tool, ResultTable& table) {
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("计算");
    Run r;
    r.st = tool.run(ctx);
    r.strErr = ctx.strError;
    const QVariantList lstOk = table.scalar(QStringLiteral("计算.ok"));
    r.bOk = !lstOk.isEmpty() && lstOk.first().toBool();
    r.vecItems = checkItemsFromList(table.scalar(QStringLiteral("计算.items")));
    r.lstValues = table.scalar(QStringLiteral("计算.values"));
    return r;
}
double slot(const ResultTable& t, int k) {
    const QVariantList lst = t.scalar(QStringLiteral("计算.value%1").arg(k));
    return lst.isEmpty() ? -12345.0 : lst.first().toDouble();
}
}   // namespace

TEST_CASE("P5b 计算节点：类型与规格、输出字段（ok / values / value1…value8 / items）") {
    auto p = reg().create(QStringLiteral("Calc"));
    REQUIRE(p);
    CHECK(p->displayName() == QStringLiteral("计算"));
    REQUIRE(p->paramSpecs().size() == 1);
    CHECK(p->paramSpecs()[0].strKey == QStringLiteral("rules"));
    CHECK(p->paramSpecs()[0].varDefault.toString() == QStringLiteral("[]"));
    QStringList lstNames;
    for (const FieldDesc& f : p->outputFields()) lstNames << f.strName;
    CHECK(lstNames.contains(QStringLiteral("ok")));
    CHECK(lstNames.contains(QStringLiteral("items")));
    CHECK(lstNames.contains(QStringLiteral("values")));
    CHECK(lstNames.contains(QStringLiteral("value1")));
    CHECK(lstNames.contains(QStringLiteral("value8")));
    CHECK_FALSE(lstNames.contains(QStringLiteral("value9")));
}

TEST_CASE("P5b 计算节点：数按上下限判、真假按真判；检查项名 / 值 / 上下限 / 来源槽；values 按规则序；存盘读回恒等") {
    auto p = makeCalc(R"js([{"name": "间距", "expr": "abs({卡尺1.x} - {卡尺2.x})", "min": 9.9, "max": 10.1, "unit": "mm"},
                          {"name": "圆在", "expr": "{找圆.ok} && count({斑点.面积}) == 3"}])js");
    ResultTable t = upstream();
    const Run r = runCalc(*p, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK(r.bOk);
    CHECK(r.strErr.isEmpty());
    REQUIRE(r.vecItems.size() == 2);
    CHECK(r.vecItems[0].strName == QStringLiteral("间距"));
    CHECK(r.vecItems[0].dValue == doctest::Approx(10.0));
    CHECK(r.vecItems[0].dMin == doctest::Approx(9.9));
    CHECK(r.vecItems[0].dMax == doctest::Approx(10.1));
    CHECK(r.vecItems[0].strUnit == QStringLiteral("mm"));
    CHECK(r.vecItems[0].strSource == QStringLiteral("计算.value1"));
    CHECK(r.vecItems[0].bOk);
    CHECK(r.vecItems[1].dValue == doctest::Approx(1.0));   // 真 = 1
    CHECK(r.vecItems[1].bOk);
    REQUIRE(r.lstValues.size() == 2);
    CHECK(r.lstValues[0].toDouble() == doctest::Approx(10.0));
    CHECK(slot(t, 1) == doctest::Approx(10.0));
    CHECK(slot(t, 2) == doctest::Approx(1.0));
    QJsonObject o;
    p->save(o);
    auto p2 = reg().create(QStringLiteral("Calc"));
    REQUIRE(p2);
    p2->load(o);
    QJsonObject o2;
    p2->save(o2);
    CHECK(o2 == o);
    ResultTable t2 = upstream();
    CHECK(runCalc(*p2, t2).bOk);   // 读回来照样能跑
}

TEST_CASE("P5b 计算节点：越限判 NG、Warn 级越限只提示不进 ok、真假为假判 NG") {
    auto p = makeCalc(R"js([{"name": "间距", "expr": "{卡尺2.x} - {卡尺1.x}", "min": 0, "max": 5},
                          {"name": "提示项", "expr": "{卡尺1.x}", "max": 1, "level": "Warn"}])js");
    ResultTable t = upstream();
    const Run r = runCalc(*p, t);
    CHECK(r.st == ToolStatus::Ok);                  // 不通过是业务结果，不是故障
    CHECK_FALSE(r.bOk);
    REQUIRE(r.vecItems.size() == 2);
    CHECK_FALSE(r.vecItems[0].bOk);
    CHECK(r.vecItems[1].bOk);                       // Warn：越限也不算不合格
    CHECK(r.vecItems[1].bWarn);                     // 20260929 ZJH P5d：提示改由标志表达（原先靠说明里的「提示」二字）
    auto pWarnOnly = makeCalc(R"js([{"name": "提示项", "expr": "{卡尺1.x}", "max": 1, "level": "Warn"}])js");
    ResultTable t2 = upstream();
    CHECK(runCalc(*pWarnOnly, t2).bOk);             // 只有 Warn 越限：节点照样通过
    auto pFalse = makeCalc(R"js([{"name": "有字", "expr": "contains({读码.文字}, 'X')"}])js");
    ResultTable t3 = upstream();
    const Run rf = runCalc(*pFalse, t3);
    CHECK_FALSE(rf.bOk);
    REQUIRE(rf.vecItems.size() == 1);
    CHECK(rf.vecItems[0].dValue == doctest::Approx(0.0));
}

TEST_CASE("P5b 计算节点：引用落在分支没走到的节点上——那条不适用（不出检查项、不判 NG、值记 NaN、槽留空）；全都不适用判 NG 并说清") {
    auto p = makeCalc(R"js([{"name": "B 支", "expr": "{分支B.x} > 1"}, {"name": "间距", "expr": "{卡尺2.x} - {卡尺1.x}", "max": 20}])js");
    ResultTable t = upstream();
    const Run r = runCalc(*p, t);
    CHECK(r.bOk);
    REQUIRE(r.vecItems.size() == 1);
    CHECK(r.vecItems[0].strName == QStringLiteral("间距"));
    CHECK(r.vecItems[0].strSource == QStringLiteral("计算.value2"));
    REQUIRE(r.lstValues.size() == 2);
    CHECK(std::isnan(r.lstValues[0].toDouble()));
    CHECK(t.scalar(QStringLiteral("计算.value1")).isEmpty());
    auto pAll = makeCalc(R"js([{"name": "B 支", "expr": "{分支B.x} > 1"}])js");
    ResultTable t2 = upstream();
    const Run r2 = runCalc(*pAll, t2);
    CHECK_FALSE(r2.bOk);
    CHECK(r2.strErr.contains(QStringLiteral("不适用")));
}

TEST_CASE("P5b 计算节点：数据问题（除以 0、上游缺字段）判 NG 并说明、状态照常；类型不对 / 多值进标量 / 结果是文字报配置错") {
    auto pData = makeCalc(R"js([{"name": "比值", "expr": "{卡尺1.x} / ({卡尺2.x} - 13)"}, {"name": "缺的", "expr": "{不存在.x} > 0"}])js");
    ResultTable t = upstream();
    const Run r = runCalc(*pData, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK_FALSE(r.bOk);
    REQUIRE(r.vecItems.size() == 2);
    CHECK_FALSE(r.vecItems[0].bOk);
    CHECK(std::isnan(r.vecItems[0].dValue));
    CHECK(r.strErr.contains(QStringLiteral("比值")));
    CHECK(r.strErr.contains(QStringLiteral("除数为 0")));
    CHECK(r.strErr.contains(QStringLiteral("不存在.x")));
    for (const char* sz : {R"js([{"name": "类型", "expr": "{卡尺1.x} + {找圆.ok}"}])js", R"js([{"name": "多值", "expr": "{斑点.面积} > 5"}])js",
                           R"js([{"name": "文字", "expr": "{读码.文字}"}])js"}) {
        const std::string strRules = sz;
        INFO("规则: " << strRules);
        auto pCfg = makeCalc(sz);
        ResultTable t2 = upstream();
        const Run rc = runCalc(*pCfg, t2);
        CHECK(rc.st == ToolStatus::ConfigError);
        CHECK_FALSE(rc.bOk);
        CHECK_FALSE(rc.strErr.isEmpty());
    }
}

TEST_CASE("P5b 计算节点：规则写错——应用参数不拒绝（工位照样起得来），运行报配置错并指到第几条、第几列；写错的那条之外照跑") {
    auto pBadJson = makeCalc("[{\"name\": ");                                 // 整段不是 JSON
    ResultTable t = upstream();
    const Run r = runCalc(*pBadJson, t);
    CHECK(r.st == ToolStatus::ConfigError);
    CHECK_FALSE(r.bOk);
    CHECK(r.strErr.contains(QStringLiteral("不是合法的 JSON")));
    auto pNotArray = makeCalc(R"js({"name": "x"})js");
    ResultTable t1 = upstream();
    CHECK(runCalc(*pNotArray, t1).strErr.contains(QStringLiteral("数组")));
    auto pMixed = makeCalc(R"js([{"name": "坏的", "expr": "1 +"}, {"name": "好的", "expr": "{卡尺1.x}", "max": 5},
                               {"expr": "1"}, {"name": "好的", "expr": "2"}, {"name": "级别", "expr": "1", "level": "Error"},
                               {"name": "限", "expr": "1", "min": 5, "max": 1}, {"name": "文字限", "expr": "1", "min": "0"}])js");
    ResultTable t2 = upstream();
    const Run rm = runCalc(*pMixed, t2);
    CHECK(rm.st == ToolStatus::ConfigError);
    CHECK_FALSE(rm.bOk);
    CHECK(rm.strErr.contains(QStringLiteral("第 1 条规则「坏的」")));
    CHECK(rm.strErr.contains(QStringLiteral("第 1 行第 4 列")));                // 表达式的语法错带行列
    CHECK(rm.strErr.contains(QStringLiteral("第 3 条规则")));
    CHECK(rm.strErr.contains(QStringLiteral("缺名字")));
    CHECK(rm.strErr.contains(QStringLiteral("重复")));
    CHECK(rm.strErr.contains(QStringLiteral("NG / Warn")));
    CHECK(rm.strErr.contains(QStringLiteral("大于上限")));
    CHECK(rm.strErr.contains(QStringLiteral("要是数")));
    REQUIRE(rm.vecItems.size() == 7);
    CHECK(rm.vecItems[1].bOk);                                                // 好的那条照跑
    CHECK(rm.vecItems[1].dValue == doctest::Approx(3.0));
}

TEST_CASE("P5b 计算节点：没配规则通过；第 9 条起只进 values 不进固定槽（来源指 values）") {
    auto pEmpty = makeCalc("[]");
    ResultTable t = upstream();
    const Run r = runCalc(*pEmpty, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK(r.bOk);
    CHECK(r.vecItems.isEmpty());
    QString strRules = QStringLiteral("[");
    for (int i = 1; i <= 9; ++i) strRules += QStringLiteral("%1{\"name\": \"r%2\", \"expr\": \"%2\"}").arg(i > 1 ? QStringLiteral(",") : QString()).arg(i);
    strRules += QStringLiteral("]");
    auto p9 = makeCalc(strRules.toUtf8().constData());
    ResultTable t2 = upstream();
    const Run r9 = runCalc(*p9, t2);
    CHECK(r9.bOk);
    REQUIRE(r9.lstValues.size() == 9);
    CHECK(r9.lstValues[8].toDouble() == doctest::Approx(9.0));
    CHECK(slot(t2, 8) == doctest::Approx(8.0));
    CHECK_FALSE(t2.hasScalar(QStringLiteral("计算.value9")));                 // 没声明的槽不写
    REQUIRE(r9.vecItems.size() == 9);
    CHECK(r9.vecItems[8].strSource == QStringLiteral("计算.values"));
}

TEST_CASE("P5b 计算节点：先写保守值——上一轮通过、这一轮规则整段写坏，表里不留上一轮的通过与值") {
    auto p = makeCalc(R"js([{"name": "间距", "expr": "{卡尺2.x} - {卡尺1.x}"}])js");
    ResultTable t = upstream();
    REQUIRE(runCalc(*p, t).bOk);
    REQUIRE(slot(t, 1) == doctest::Approx(10.0));
    auto pBad = makeCalc("oops");
    const Run r = runCalc(*pBad, t);                                          // 同一张表再跑
    CHECK_FALSE(r.bOk);
    CHECK(t.scalar(QStringLiteral("计算.value1")).isEmpty());
    CHECK(r.lstValues.isEmpty());
}

// 20260929 ZJH P5d（设计 §1 P5d、裁定 P5-l / P5-m）：提示标志的往返；计算节点的提示级——越限 / 算不出标提示、检查项仍合格，
// 越限不另写说明、算不出说明写原因，提示的原因不进节点原因；限内与 NG 级不标提示；规则写错不分级别（判不合格、进节点原因、报配置错）
TEST_CASE("P5d 检查项：提示标志往返；不提示时不写 warn 键（老插件写出的项、合格 / 不合格的项与今天逐字同）") {
    CHECK(QLatin1String(kItemWarn) == QLatin1String("warn"));
    CheckItem it;
    it.strName = QStringLiteral("偏移");
    it.bOk = true;
    CHECK_FALSE(it.toVariant().contains(QLatin1String(kItemWarn)));
    CHECK_FALSE(CheckItem::fromVariant(it.toVariant()).bWarn);
    it.bWarn = true;
    const QVariantMap m = it.toVariant();
    CHECK(m.value(QLatin1String(kItemWarn)).toBool());
    const CheckItem back = CheckItem::fromVariant(m);
    CHECK(back.bWarn);
    CHECK(back.bOk);
}

TEST_CASE("P5d 计算节点：提示级越限 / 算不出——检查项合格且标提示，越限不写说明、算不出说明写原因，提示的原因不进节点原因；限内与 NG 级不标提示；写错的规则不分级别") {
    auto p = makeCalc(R"js([{"name": "间距", "expr": "{卡尺2.x} - {卡尺1.x}", "min": 0, "max": 5},
                          {"name": "越限", "expr": "{卡尺1.x}", "max": 1, "level": "Warn"},
                          {"name": "限内", "expr": "{卡尺1.x}", "max": 10, "level": "Warn"},
                          {"name": "算不出", "expr": "{卡尺1.x} / ({卡尺2.x} - 13)", "level": "Warn"}])js");
    ResultTable t = upstream();
    const Run r = runCalc(*p, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK_FALSE(r.bOk);                                   // NG 级「间距」10 > 5
    REQUIRE(r.vecItems.size() == 4);
    CHECK_FALSE(r.vecItems[0].bOk);
    CHECK_FALSE(r.vecItems[0].bWarn);                     // NG 级：不合格就是不合格，不标提示
    CHECK(r.vecItems[1].bOk);
    CHECK(r.vecItems[1].bWarn);                           // 越限的提示
    CHECK(r.vecItems[1].strNote.isEmpty());               // 越限一目了然（值与范围都在），不另写说明
    CHECK(r.vecItems[2].bOk);
    CHECK_FALSE(r.vecItems[2].bWarn);                     // 限内：不提示
    CHECK(r.vecItems[3].bOk);
    CHECK(r.vecItems[3].bWarn);                           // 算不出也只提示
    CHECK(std::isnan(r.vecItems[3].dValue));
    CHECK(r.vecItems[3].strNote.contains(QStringLiteral("除数为 0")));
    CHECK_FALSE(r.strErr.contains(QStringLiteral("除数为 0")));   // 提示的原因挂在它自己的检查项上，不进节点原因
    // 只有提示：节点通过、节点原因为空（运行画面不多出一行「说明」）
    auto pWarnOnly = makeCalc(R"js([{"name": "算不出", "expr": "{卡尺1.x} / ({卡尺2.x} - 13)", "level": "Warn"}])js");
    ResultTable t2 = upstream();
    const Run r2 = runCalc(*pWarnOnly, t2);
    CHECK(r2.st == ToolStatus::Ok);
    CHECK(r2.bOk);
    CHECK(r2.strErr.isEmpty());
    // 提示级的规则写错（类型不对 / 语法错）：不分级别——判不合格、不标提示、进节点原因、报配置错
    for (const char* sz : {R"js([{"name": "类型", "expr": "{卡尺1.x} + {找圆.ok}", "level": "Warn"}])js",
                           R"js([{"name": "语法", "expr": "{卡尺1.x} +", "level": "Warn"}])js"}) {
        const std::string strRules = sz;
        INFO("规则: " << strRules);
        auto pCfg = makeCalc(sz);
        ResultTable t3 = upstream();
        const Run r3 = runCalc(*pCfg, t3);
        CHECK(r3.st == ToolStatus::ConfigError);
        CHECK_FALSE(r3.bOk);
        REQUIRE(r3.vecItems.size() == 1);
        CHECK_FALSE(r3.vecItems[0].bOk);
        CHECK_FALSE(r3.vecItems[0].bWarn);
        CHECK_FALSE(r3.strErr.isEmpty());
    }
}

// 20260929 ZJH P5e-1（设计 §1 P5e、裁定 P5-r）：规则解析搬进公共目录后，每处毛病另记一份结构化的（在哪一栏、表达式第几行第几列）——
// 规则表编辑器据此标红那一格、把光标放到出错处；连成一句的原因与 P5b 逐字相同
TEST_CASE("P5e 规则解析：每处毛病另记一份结构化的——在哪一栏、表达式第几行第几列；连成一句的原因与 P5b 逐字相同") {
    QVector<quartz::calc::CalcRule> vec;
    QString strErr;
    REQUIRE(quartz::calc::parseRules(QString::fromUtf8(R"js([{"name": "甲", "expr": "{卡尺1.x} > 1"},
        {"expr": "1 +\n  * 2"},
        {"name": "甲", "expr": "1", "level": "warn", "min": "a", "max": 1},
        {"name": "乙", "expr": "1", "min": 5, "max": 1},
        3])js"), &vec, &strErr));
    REQUIRE(vec.size() == 5);
    CHECK(vec[0].vecIssues.isEmpty());
    CHECK(vec[0].pProg);
    REQUIRE(vec[1].vecIssues.size() == 2);                   // 缺名字 + 表达式语法错
    CHECK(vec[1].vecIssues[0].field == quartz::calc::RuleField::Name);
    CHECK(vec[1].vecIssues[1].field == quartz::calc::RuleField::Expr);
    CHECK(vec[1].vecIssues[1].nLine == 2);
    CHECK(vec[1].vecIssues[1].nCol == 3);
    CHECK(vec[1].strError.contains(QStringLiteral("第 2 行第 3 列")));
    CHECK_FALSE(vec[1].pProg);                               // 写错的这条不跑
    REQUIRE(vec[2].vecIssues.size() == 3);                   // 名字重复、级别拼错、下限不是数
    CHECK(vec[2].vecIssues[0].field == quartz::calc::RuleField::Name);
    CHECK(vec[2].vecIssues[1].field == quartz::calc::RuleField::Level);
    CHECK(vec[2].vecIssues[2].field == quartz::calc::RuleField::Min);
    CHECK(vec[2].strError == QStringLiteral("第 3 条规则「甲」：名字「甲」与前面的重复；级别只认 NG / Warn（写的是「warn」）；下限（min）要是数"));
    REQUIRE(vec[3].vecIssues.size() == 1);
    CHECK(vec[3].vecIssues[0].field == quartz::calc::RuleField::Min);   // 下限大于上限：标在下限那一栏
    CHECK(vec[3].vecIssues[0].nLine == 0);
    REQUIRE(vec[4].vecIssues.size() == 1);
    CHECK(vec[4].vecIssues[0].field == quartz::calc::RuleField::Whole);
    CHECK(vec[4].strError == QStringLiteral("第 5 条规则要写成 {\"name\": …, \"expr\": …}"));
    CHECK_FALSE(quartz::calc::parseRules(QStringLiteral("{\"name\": 1}"), &vec, &strErr));   // 不是数组：整段错
    CHECK(strErr.contains(QStringLiteral("JSON 数组")));
}
