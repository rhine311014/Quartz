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
