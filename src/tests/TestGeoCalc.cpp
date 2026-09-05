// 20260904 ZJH 几何运算：手工构造上游结果表（不吃图、不碰 HALCON），判据是精确数字。
// 点到线距离 50；两线夹角 45°；交点；平行线无交点判 NG；上游 NaN 顺传 NG；缺键 BadInput；
// 类型不匹配 BadInput；load(save()) 恒等
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
#include <limits>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadGeoCalc(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("GeoCalc"));
}
// 20260904 ZJH 上游「找圆」：圆心 (100,100) 半径 20。既能当点用（读 row/col），也能当圆用（再读 radius）
void putCircle(ResultTable& t, const char* szNode, double dRow, double dCol, double dRadius) {
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("row"), {dRow});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("col"), {dCol});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("radius"), {dRadius});
}
// 20260904 ZJH 上游「拟合直线」：两端点
void putLine(ResultTable& t, const char* szNode, double dR1, double dC1, double dR2, double dC2) {
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("row1"), {dR1});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("col1"), {dC1});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("row2"), {dR2});
    t.setScalar(QString::fromUtf8(szNode), QStringLiteral("col2"), {dC2});
}
}
TEST_CASE("几何运算: 点线距离/夹角/交点、平行无解判 NG、上游 NaN 顺传、缺键与类型不匹配 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGeoCalc(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "GeoCalc");
    CHECK(pTool->category() == "测量");
    ResultTable table;
    putCircle(table, "找圆", 100.0, 100.0, 20.0);
    putLine(table, "拟合线", 150.0, 0.0, 150.0, 200.0);        // 行 150 的水平线
    putLine(table, "斜线", 0.0, 0.0, 200.0, 200.0);            // 45° 斜线
    putLine(table, "平行线", 170.0, 0.0, 170.0, 200.0);        // 与「拟合线」平行
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "几何";
    ParamSet ps;
    // 20260904 ZJH 点(100,100) 到行 150 水平线的垂距正好 50，无浮点余量问题
    ps.set("nodeA", QStringLiteral("找圆")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("拟合线")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance"));
    ps.set("valueMin", 49.0); ps.set("valueMax", 51.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(50.0).epsilon(1e-9));
    CHECK(table.scalar("几何.ok")[0].toBool());
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("几何.items"));
    REQUIRE(items.size() == 1);
    // 20260904 ZJH 圆心到线距离：|50 - 20| = 30，验证 kindA=circle 确实多读了 radius
    ps.set("kindA", QStringLiteral("circle")); ps.set("kindB", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("找圆"));
    ps.set("measure", QStringLiteral("concentric"));
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(0.0).scale(1.0));   // 自己跟自己同心
    // 20260904 ZJH 水平线与 45° 斜线的夹角正好 45°
    ps.set("nodeA", QStringLiteral("拟合线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("斜线"));   ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(45.0).epsilon(1e-6));
    // 20260904 ZJH 交点：行 150 水平线与 45° 斜线交于 (150,150)
    ps.set("measure", QStringLiteral("intersect"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.row")[0].toDouble() == doctest::Approx(150.0).epsilon(1e-6));
    CHECK(table.scalar("几何.col")[0].toDouble() == doctest::Approx(150.0).epsilon(1e-6));
    // 20260904 ZJH 平行线求交点：几何无解 → NaN + 不通过，但状态仍是 Ok（业务 NG 不是故障）
    ps.set("nodeB", QStringLiteral("平行线"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("几何.row")[0].toDouble()));
    CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
    // 20260904 ZJH 上游本轮拟合失败（键在、值是 NaN）：NG 顺着传下来，不升级成 BadInput
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    putLine(table, "坏线", dNaN, dNaN, dNaN, dNaN);
    ps.set("nodeB", QStringLiteral("坏线")); ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("几何.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
    // 20260904 ZJH 节点名写错：键不存在 → BadInput，strError 指名缺哪个键
    ps.set("nodeB", QStringLiteral("不存在的节点"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains("不存在的节点"));
    // 20260904 ZJH 类型不匹配：夹角要求两条线，给了点 → BadInput
    ps.set("nodeB", QStringLiteral("找圆")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("GeoCalc");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
}
// 20260905 ZJH 补充覆盖：上面那条用例逐字照抄自 brief，不再改动；这里单独一条用例补齐它没顾上的角落——
// signed 的正负号、value 字段在 intersect 度量下的两种取值（成功=0.0/平行=NaN）、平行时 col 也要是 NaN
// （不只 row）、distance 的线线/圆圆/圆线三种数值组合（圆线含 A/B 顺序对调与退化到点-线的回归）、
// 以及 concentric/signed 两处未覆盖的类型不匹配。全部是解析算出的精确值，没有一处抄运行结果当阈值。
// 20260905 ZJH 评审裁定补充：原 distance 度量表漏列了「圆-线」（不是有意排除，孔到边距离是产线常见量），
// 公式补为 |点线垂距(圆心,线)| − r，可为负表示线穿过圆；点视为半径 0 的圆天然退化成"点线：垂距的绝对值"，
// 实现里点-线与圆-线合并成同一条公式（GeoCalcTool.cpp 的 distance 分支），不再对圆-线判 BadInput
TEST_CASE("几何运算: 补充覆盖——signed 正负号、intersect 的 value 字段、distance 线线/圆圆/圆线、concentric/signed 类型不匹配") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGeoCalc(registry);
    REQUIRE(pTool);
    ResultTable table;
    putCircle(table, "点A", 100.0, 100.0, 0.0);    // 20260905 ZJH 半径 0 的圆当纯点用，见「点视为半径0的圆」约定
    putCircle(table, "点B", 200.0, 100.0, 0.0);    // 水平线另一侧的点，验证 signed 的符号会翻
    putCircle(table, "圆A", 100.0, 100.0, 20.0);
    putCircle(table, "圆B", 100.0, 200.0, 15.0);
    putLine(table, "水平线", 150.0, 0.0, 150.0, 200.0);
    putLine(table, "斜线", 0.0, 0.0, 200.0, 200.0);
    putLine(table, "平行线", 170.0, 0.0, 170.0, 200.0);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "几何2";
    ParamSet ps;
    QString strErr;
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    // 20260905 ZJH signed：点(100,100) 相对水平线(150,0)-(150,200) 的带符号垂距 = +50（手算同「垂距的绝对值」
    // 那条用例，这里不取绝对值，验证符号位）
    ps.set("nodeA", QStringLiteral("点A")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("水平线")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("signed"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(50.0).epsilon(1e-9));
    // 20260905 ZJH 换到线另一侧的点 (200,100)：signedDistToLine 的叉积符号翻转，手算 = -50
    ps.set("nodeA", QStringLiteral("点B"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(-50.0).epsilon(1e-9));
    // 20260905 ZJH intersect 成功时的 value 字段：brief 度量表没定义这个取值，本实现选 0.0（见 GeoCalcTool.cpp
    // 里的注释：留 NaN 会让 inRange(dValue,...) 恒为假，交点求到了却永远判 NG，与直觉矛盾）
    ps.set("nodeA", QStringLiteral("水平线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("斜线"));   ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("intersect"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(0.0).epsilon(1e-9));
    CHECK(table.scalar("几何2.ok")[0].toBool());
    // 20260905 ZJH 平行线求交点：value 与 col 也要是 NaN，不只 row——三个数值输出字段全部顺带核对到
    ps.set("nodeB", QStringLiteral("平行线"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("几何2.value")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    CHECK_FALSE(table.scalar("几何2.ok")[0].toBool());
    // 20260905 ZJH distance 的圆-线组合：评审裁定原度量表漏列了这一条（不是有意排除），公式补为
    // |点线垂距(圆心,线)| − r。圆A(100,100,r=20) 到水平线(150,0)-(150,200) 的垂距是 50，
    // 减半径 20，手算精确值 = 30
    ps.set("nodeA", QStringLiteral("圆A")); ps.set("kindA", QStringLiteral("circle"));
    ps.set("nodeB", QStringLiteral("水平线")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(30.0).epsilon(1e-9));
    // 20260905 ZJH A/B 顺序对调（kindA=line, kindB=circle）应给出相同结果——公式对调用顺序对称
    ps.set("nodeA", QStringLiteral("水平线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("圆A"));   ps.set("kindB", QStringLiteral("circle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(30.0).epsilon(1e-9));
    // 20260905 ZJH 点-线与圆-线合并成同一条公式后，退化情形（kind=point，半径 0）不能被改坏：
    // 点A(100,100) 到水平线的垂距仍是 50（与 brief 给定用例的第一条断言一致）
    ps.set("nodeA", QStringLiteral("点A")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("水平线")); ps.set("kindB", QStringLiteral("line"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(50.0).epsilon(1e-9));
    // 20260905 ZJH concentric：一方是线 → BadInput（区别于原用例里 angle 的点-线不匹配，这里换一个度量）
    ps.set("measure", QStringLiteral("concentric"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    // 20260905 ZJH signed：B 不是线 → BadInput
    ps.set("nodeB", QStringLiteral("点A")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("signed"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    // 20260905 ZJH distance 线线：A(水平线) 起点 (150,0) 到 B(斜线) 的垂距，手算 = -30000/(200√2) = -150/√2
    ps.set("nodeA", QStringLiteral("水平线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("斜线"));   ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(-150.0 / std::sqrt(2.0)).epsilon(1e-9));
    // 20260905 ZJH distance 圆圆：心距 hypot(0,100)=100，两半径 20+15，手算 |100-20-15| = 65
    ps.set("nodeA", QStringLiteral("圆A")); ps.set("kindA", QStringLiteral("circle"));
    ps.set("nodeB", QStringLiteral("圆B")); ps.set("kindB", QStringLiteral("circle"));
    ps.set("measure", QStringLiteral("distance"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(65.0).epsilon(1e-9));
}
