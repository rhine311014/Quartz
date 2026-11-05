// 20260927 ZJH ④ 条件跳过：「条件」算子本体（只写 branch / sourceText；谁跑谁不跑由引擎定，见 TestCondSkip）
#include <doctest/doctest.h>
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
#include <limits>   // 20261029 ZJH A5-9：NaN / Inf 条件源
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
ToolRegistry& reg() {
    static ToolRegistry s;
    static bool b = false;
    if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s); b = true; }
    return s;
}
// 20260927 ZJH 建一个条件、套上参数（经规格校验，与引擎 instantiate 同一条路）
std::unique_ptr<ITool> makeGate(const QVariantMap& mapParams) {
    auto p = reg().create(QStringLiteral("Condition"));
    REQUIRE(p);
    ParamSet ps;
    for (auto it = mapParams.cbegin(); it != mapParams.cend(); ++it) ps.set(it.key(), it.value());
    QString strErr;
    REQUIRE(ParamSet::validate(p->paramSpecs(), ps, &strErr));
    REQUIRE_MESSAGE(p->applyParams(ps, &strErr), strErr.toStdString());
    return p;
}
// 20260927 ZJH 跑一次，返回状态；放行结论与读到的值从表里取
struct Run {
    ToolStatus st = ToolStatus::Ok;
    bool       bBranch = false;
    QString    strText;
    QString    strErr;
};
Run runGate(ITool& tool, ResultTable& table) {
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("条件");
    Run r;
    r.st = tool.run(ctx);
    r.strErr = ctx.strError;
    const QVariantList lstB = table.scalar(QStringLiteral("条件.branch"));
    r.bBranch = !lstB.isEmpty() && lstB.first().toBool();
    const QVariantList lstT = table.scalar(QStringLiteral("条件.sourceText"));
    r.strText = lstT.isEmpty() ? QString() : lstT.first().toString();
    return r;
}
}   // namespace

TEST_CASE("④ 条件：缺省「总是执行」放行（配方分层补缺省时不能悄悄关掉分支）；规格与输出字段") {
    auto p = reg().create(QStringLiteral("Condition"));
    REQUIRE(p);
    bool bOpSeen = false;
    for (const ParamSpec& s : p->paramSpecs()) {
        if (s.strKey == QStringLiteral("op")) { bOpSeen = true; CHECK(s.varDefault.toString() == QStringLiteral("always")); }
        if (s.strKey == QStringLiteral("source")) CHECK(s.strDependKey == QStringLiteral("op"));   // 「总是执行」时藏起来
    }
    CHECK(bOpSeen);
    QStringList lstOut;
    for (const FieldDesc& fd : p->outputFields()) lstOut << fd.strName;
    CHECK(lstOut.contains(QLatin1String(kFieldBranch)));
    CHECK_FALSE(lstOut.contains(QLatin1String(kFieldOk)));   // 不写 ok：它不是检查项
    auto gate = makeGate({});
    ResultTable t;
    const Run r = runGate(*gate, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK(r.bBranch);
}

TEST_CASE("④ 条件：等于 / 不等于——文字区分大小写，两边是数按数比；空文本静默不放行") {
    ResultTable t;
    t.setScalar(QStringLiteral("匹配"), QStringLiteral("templateName"), {QStringLiteral("正面")});
    auto eq = makeGate({{QStringLiteral("op"), QStringLiteral("equals")}, {QStringLiteral("source"), QStringLiteral("匹配.templateName")},
                        {QStringLiteral("value"), QStringLiteral("正面")}});
    Run r = runGate(*eq, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK(r.bBranch);
    CHECK(r.strText == QStringLiteral("正面"));
    auto ne = makeGate({{QStringLiteral("op"), QStringLiteral("notEquals")}, {QStringLiteral("source"), QStringLiteral("匹配.templateName")},
                        {QStringLiteral("value"), QStringLiteral("正面")}});
    CHECK_FALSE(runGate(*ne, t).bBranch);
    // 没找到时模板名是空串：「不等于 正面」也不能放行（否则在单位基准上量出一片红）
    t.setScalar(QStringLiteral("匹配"), QStringLiteral("templateName"), {QString()});
    r = runGate(*ne, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK_FALSE(r.bBranch);
    // 数：3 与 3.0 相等；文字「3」也按数比
    t.setScalar(QStringLiteral("PLC读"), QStringLiteral("values"), {7.0, 3.0});
    auto num = makeGate({{QStringLiteral("op"), QStringLiteral("equals")}, {QStringLiteral("source"), QStringLiteral("PLC读.values")},
                         {QStringLiteral("value"), QStringLiteral("3.0")}, {QStringLiteral("index"), 2}});   // 第 2 个值
    r = runGate(*num, t);
    CHECK(r.bBranch);
    CHECK(r.strText == QStringLiteral("3"));
    // 取不到第 N 个：配置错，不放行
    auto outOfRange = makeGate({{QStringLiteral("op"), QStringLiteral("equals")}, {QStringLiteral("source"), QStringLiteral("PLC读.values")},
                         {QStringLiteral("value"), QStringLiteral("3")}, {QStringLiteral("index"), 5}});
    r = runGate(*outOfRange, t);
    CHECK(r.st == ToolStatus::ConfigError);
    CHECK_FALSE(r.bBranch);
    // 比较值没填：「不等于（空）」会悄悄每件放行，报配置错
    auto blank = makeGate({{QStringLiteral("op"), QStringLiteral("notEquals")}, {QStringLiteral("source"), QStringLiteral("PLC读.values")}});
    r = runGate(*blank, t);
    CHECK(r.st == ToolStatus::ConfigError);
    CHECK_FALSE(r.bBranch);
}

TEST_CASE("④ 条件：为真 / 为假——Bool、数、true/false/1/0；别的文字报配置错") {
    ResultTable t;
    t.setScalar(QStringLiteral("匹配"), QStringLiteral("found"), {true});
    auto yes = makeGate({{QStringLiteral("op"), QStringLiteral("isTrue")}, {QStringLiteral("source"), QStringLiteral("匹配.found")}});
    auto no = makeGate({{QStringLiteral("op"), QStringLiteral("isFalse")}, {QStringLiteral("source"), QStringLiteral("匹配.found")}});
    CHECK(runGate(*yes, t).bBranch);
    CHECK_FALSE(runGate(*no, t).bBranch);
    t.setScalar(QStringLiteral("匹配"), QStringLiteral("found"), {0});
    CHECK_FALSE(runGate(*yes, t).bBranch);
    CHECK(runGate(*no, t).bBranch);
    t.setScalar(QStringLiteral("匹配"), QStringLiteral("found"), {QStringLiteral("TRUE")});
    CHECK(runGate(*yes, t).bBranch);
    t.setScalar(QStringLiteral("匹配"), QStringLiteral("found"), {QStringLiteral("正面")});   // 模板名当真假：读不出
    const Run r = runGate(*yes, t);
    CHECK(r.st == ToolStatus::ConfigError);
    CHECK(r.strErr.contains(QStringLiteral("等于")));
    CHECK_FALSE(r.bBranch);
}

TEST_CASE("④ 条件：没选条件源、字段不存在 → 配置错且不放行；多值字段一个值都没有 → 静默不放行") {
    ResultTable t;
    auto none = makeGate({{QStringLiteral("op"), QStringLiteral("isTrue")}});
    Run r = runGate(*none, t);
    CHECK(r.st == ToolStatus::ConfigError);
    CHECK_FALSE(r.bBranch);
    auto missing = makeGate({{QStringLiteral("op"), QStringLiteral("isTrue")}, {QStringLiteral("source"), QStringLiteral("匹配.nope")}});
    r = runGate(*missing, t);
    CHECK(r.st == ToolStatus::ConfigError);
    CHECK(r.strErr.contains(QStringLiteral("匹配.nope")));
    t.setScalar(QStringLiteral("斑点"), QStringLiteral("area"), {});
    auto empty = makeGate({{QStringLiteral("op"), QStringLiteral("isTrue")}, {QStringLiteral("source"), QStringLiteral("斑点.area")}});
    r = runGate(*empty, t);
    CHECK(r.st == ToolStatus::Ok);
    CHECK_FALSE(r.bBranch);
    // 上一轮放行留在表里的 branch 不许残留：先写保守值再判
    t.setScalar(QStringLiteral("条件"), QStringLiteral("branch"), {true});
    r = runGate(*none, t);
    CHECK_FALSE(r.bBranch);
}

TEST_CASE("④ 条件：参数存盘往返（specs / fromSet / toJson 三处同时改，漏 toJson 一存盘就退回缺省）") {
    auto gate = makeGate({{QStringLiteral("op"), QStringLiteral("notEquals")}, {QStringLiteral("source"), QStringLiteral("  匹配.templateName ")},
                          {QStringLiteral("value"), QStringLiteral("反面")}, {QStringLiteral("index"), 3}, {QStringLiteral("allowNone"), true}});
    QJsonObject o;
    gate->save(o);
    CHECK(o.value(QStringLiteral("op")).toString() == QStringLiteral("notEquals"));
    CHECK(o.value(QStringLiteral("source")).toString() == QStringLiteral("匹配.templateName"));   // 去首尾空白
    CHECK(o.value(QStringLiteral("value")).toString() == QStringLiteral("反面"));
    CHECK(o.value(QStringLiteral("index")).toInt() == 3);
    CHECK(o.value(QStringLiteral("allowNone")).toBool());
    auto other = reg().create(QStringLiteral("Condition"));
    REQUIRE(other);
    other->load(o);
    QJsonObject o2;
    other->save(o2);
    CHECK(o2 == o);
    // 规格里每个键都进了存盘（遍历规格，新加参数漏了 toJson 这里就红）
    for (const ParamSpec& s : gate->paramSpecs()) CHECK_MESSAGE(o.contains(s.strKey), s.strKey.toStdString());
}

// 20261029 ZJH 全仓审核 A5 第 9 条（先红后绿）：数值型条件源这一件没量到（NaN，例如「斑点.areaMax」「找圆.diameter」）时，
// v.toString() 是 "nan" 不是空串，绕过了「空文本静默不放行」；truthOf 里 NaN != 0 为真 ⇒「为真时执行」放行，
// 「不等于 X」时 |NaN − X| <= … 为假 ⇒ 判不相等 ⇒ 放行。NaN / Inf 与模板名空串是同一类「没量到」，应同等静默不放行
TEST_CASE("④ 条件 A5-9: 数值型条件源是 NaN / ±Inf（这一件没量到）——与空文本同等，四档都静默不放行") {
    ResultTable t;                                                             // 20261029 ZJH 结果表
    // 20261029 ZJH 四档各建一个：为真 / 为假 / 等于 100 / 不等于 100，条件源都是「斑点.areaMax」
    auto yes = makeGate({{QStringLiteral("op"), QStringLiteral("isTrue")}, {QStringLiteral("source"), QStringLiteral("斑点.areaMax")}});
    auto no = makeGate({{QStringLiteral("op"), QStringLiteral("isFalse")}, {QStringLiteral("source"), QStringLiteral("斑点.areaMax")}});
    auto eq = makeGate({{QStringLiteral("op"), QStringLiteral("equals")}, {QStringLiteral("source"), QStringLiteral("斑点.areaMax")},
                        {QStringLiteral("value"), QStringLiteral("100")}});
    auto ne = makeGate({{QStringLiteral("op"), QStringLiteral("notEquals")}, {QStringLiteral("source"), QStringLiteral("斑点.areaMax")},
                        {QStringLiteral("value"), QStringLiteral("100")}});
    // 20261029 ZJH 分辨力自证：有限值时「为真」「不等于 100」确实会放行——否则下面的「不放行」对缺陷没有分辨力
    t.setScalar(QStringLiteral("斑点"), QStringLiteral("areaMax"), {5.0});
    CHECK(runGate(*yes, t).bBranch);                                           // 20261029 ZJH 5 非 0 ⇒ 为真
    CHECK(runGate(*ne, t).bBranch);                                            // 20261029 ZJH 5 ≠ 100
    // 20261029 ZJH 关键判据：NaN、+Inf、−Inf 三种「没量到」，四档全部 Ok 且不放行
    const double dNaN = std::numeric_limits<double>::quiet_NaN();             // 20261029 ZJH 没量到
    const double dInf = std::numeric_limits<double>::infinity();               // 20261029 ZJH 除零之类的溢出
    for (const double dBad : {dNaN, dInf, -dInf}) {
        CAPTURE(dBad);
        t.setScalar(QStringLiteral("斑点"), QStringLiteral("areaMax"), {dBad});   // 20261029 ZJH 这一件的值
        for (auto* pGate : {yes.get(), no.get(), eq.get(), ne.get()}) {
            const Run r = runGate(*pGate, t);                                  // 20261029 ZJH 跑一次
            CHECK(r.st == ToolStatus::Ok);                                     // 20261029 ZJH 不是配置错：这一件没量到是业务情形
            CHECK_FALSE(r.bBranch);                                            // 20261029 ZJH 不放行（修前「为真」「不等于」放行）
        }
    }
    // 20261029 ZJH 多值字段取第 2 个值时同样认（NaN 落在第 2 个）
    auto ne2 = makeGate({{QStringLiteral("op"), QStringLiteral("notEquals")}, {QStringLiteral("source"), QStringLiteral("斑点.areaMax")},
                         {QStringLiteral("value"), QStringLiteral("100")}, {QStringLiteral("index"), 2}});
    t.setScalar(QStringLiteral("斑点"), QStringLiteral("areaMax"), {5.0, dNaN});
    CHECK_FALSE(runGate(*ne2, t).bBranch);                                     // 20261029 ZJH 第 2 个没量到：不放行
}
