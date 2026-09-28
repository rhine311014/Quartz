// 20260908 ZJH U1-d：显示包打包从 StationRunner::runOne 抽成公开函数，三道闸门逐条验证
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "DisplayPack.h"
#include "FlowEngine.h"
#include "ResultTable.h"
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
// 20260908 ZJH 造一条状态 Ok 的节点报告：strName 由调用方指定，其余取常见的「跑成功」默认值
NodeReport ok(const QString& n) { NodeReport r; r.strName = n; r.status = ToolStatus::Ok; r.nUs = 5; return r; }
}
TEST_CASE("buildDisplayPack: 全 Ok 无判定节点 → bOk；节点 ok 键假 → 不合格；判定节点 NG → 不合格；中止 → 不合格") {
    ResultTable table;
    table.setScalar(QStringLiteral("A"), QLatin1String(kFieldOk), {true});
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    RunReport rep; rep.nodes = {ok(QStringLiteral("A")), ok(QStringLiteral("B"))}; rep.bOk = true;
    DisplayPack p = buildDisplayPack(rep, table, {});
    CHECK(p.bOk);
    REQUIRE(p.nodes.size() == 2);
    CHECK(p.nodes[0].strNode == QStringLiteral("A")); CHECK(p.nodes[0].bOk); CHECK(p.nodes[0].nUs == 5);
    // 节点写了 ok=false：故障维度
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {false});
    CHECK_FALSE(buildDisplayPack(rep, table, {}).bOk);
    // 判定节点 NG：判据维度（B 是判定）
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    table.setScalar(QStringLiteral("A"), QLatin1String(kFieldOk), {true});
    CHECK(buildDisplayPack(rep, table, {QStringLiteral("B")}).bOk);
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {false});
    CHECK_FALSE(buildDisplayPack(rep, table, {QStringLiteral("B")}).bOk);
    // 中止
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    rep.bAborted = true;
    CHECK_FALSE(buildDisplayPack(rep, table, {}).bOk);
    // 没写 ok 键的节点按状态算；status 非 Ok 即不合格
    RunReport rep2; NodeReport bad = ok(QStringLiteral("C")); bad.status = ToolStatus::Failed; rep2.nodes = {bad};
    CHECK_FALSE(buildDisplayPack(rep2, table, {}).bOk);
    CHECK_FALSE(buildDisplayPack(rep2, table, {}).nodes[0].bOk);
}

// 20260914 ZJH M0-T2（缺口存档 U-07）：节点的失败原因要送到界面。
// 这条链的前半段本来就通——FlowEngine.cpp 已经把算子的 ctx.strError 存进 NodeReport::strErr——
// 但打包给界面时没抄过去，于是现场看到的永远只有一个红点，没有一句「为什么」。
// 本用例钉住这一跳：**打包必须把 strErr 原样带上**，谁把这一行删了都会在这里失败。
TEST_CASE("buildDisplayPack: 节点失败原因原样送进 NodeBrief") {
    ResultTable table;
    RunReport rep;
    NodeReport bad = ok(QStringLiteral("找圆"));
    bad.status = ToolStatus::Failed;
    bad.strErr = QStringLiteral("HALCON 异常：#3510 圆心落在图像外");
    NodeReport good = ok(QStringLiteral("卡尺"));   // 20260914 ZJH 成功的节点：错误串必须是空的，不许留上一轮的
    rep.nodes = {bad, good};

    const DisplayPack p = buildDisplayPack(rep, table, {});
    REQUIRE(p.nodes.size() == 2);
    CHECK(p.nodes[0].strError == QStringLiteral("HALCON 异常：#3510 圆心落在图像外"));
    CHECK(p.nodes[1].strError.isEmpty());
    // 20260914 ZJH 顺带钉住：错误串与既有的状态/合格位是**各自独立**的三件事，
    // 不能有人把"有错误串"与"status 非 Ok"合并成一个判据——算子完全可以在 Ok 的同时留一句提示
    CHECK(p.nodes[0].status == ToolStatus::Failed);
    CHECK_FALSE(p.nodes[0].bOk);
}

// 20260927 ZJH ④：跳过原因原样进简报（界面按它措辞）。buildDisplayPack 原先用位置初始化，尾部新字段漏传照样编得过、
// 只会静默停在 None——本用例钉住「按字段名赋值」这一跳
TEST_CASE("④ buildDisplayPack: 跳过原因原样送进简报；普通停用算通过，停用的判定（引擎写了 ok=false）判不合格") {
    ResultTable table;
    RunReport rep;
    NodeReport off = ok(QStringLiteral("卡尺")); off.status = ToolStatus::Skipped; off.nUs = 0; off.skipReason = SkipReason::Disabled;
    NodeReport other = ok(QStringLiteral("找圆")); other.status = ToolStatus::Skipped; other.nUs = 0; other.skipReason = SkipReason::OnlyOther;
    NodeReport ran = ok(QStringLiteral("匹配"));
    rep.nodes = {off, other, ran};
    const DisplayPack p = buildDisplayPack(rep, table, {});
    REQUIRE(p.nodes.size() == 3);
    CHECK(p.nodes[0].skipReason == SkipReason::Disabled);
    CHECK(p.nodes[1].skipReason == SkipReason::OnlyOther);
    CHECK(p.nodes[2].skipReason == SkipReason::None);
    CHECK(p.nodes[0].bOk);   // 普通停用：用户的处置，算通过（09-18 口径不变）
    CHECK(p.bOk);

    // J1：停用的判定——引擎在跳过出口写了 判定.ok=false，显示包照常读表，判不合格（口径只在引擎一处定）
    RunReport rep2;
    NodeReport judgeOff = ok(QStringLiteral("判定")); judgeOff.status = ToolStatus::Skipped; judgeOff.skipReason = SkipReason::Disabled;
    judgeOff.strErr = QStringLiteral("判定已停用——停用判定时工位每件判不合格");
    rep2.nodes = {ran, judgeOff};
    table.setScalar(QStringLiteral("判定"), QLatin1String(kFieldOk), {false});
    const DisplayPack p2 = buildDisplayPack(rep2, table, {QStringLiteral("判定")});
    CHECK_FALSE(p2.bOk);
    REQUIRE(p2.nodes.size() == 2);
    CHECK_FALSE(p2.nodes[1].bOk);
    CHECK(p2.nodes[1].strError.contains(QStringLiteral("判定已停用")));
}
