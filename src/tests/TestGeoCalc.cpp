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
    // 20260905 ZJH Minor：非 intersect 的度量路径下 row/col 恒 NaN——之前只靠代码结构隐性保证，没有断言守
    CHECK(std::isnan(table.scalar("几何.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何.col")[0].toDouble()));
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("几何.items"));
    REQUIRE(items.size() == 1);
    // 20260906 ZJH Important 1（Ruling 38）：正常用例必须仍然产出叠加——防止下面「坏线」用例守的 NaN 守卫
    // 被写成「全跳过」（一个恒为空的 overlay 也能让坏线用例的 finite 遍历空转过关，必须在正常路径反向钉死）
    CHECK(overlaysFromList(table.scalar("几何.overlay")).size() >= 1);
    // 20260904 ZJH 圆心到线距离：|50 - 20| = 30，验证 kindA=circle 确实多读了 radius
    ps.set("kindA", QStringLiteral("circle")); ps.set("kindB", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("找圆"));
    ps.set("measure", QStringLiteral("concentric"));
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(0.0).scale(1.0));   // 自己跟自己同心
    CHECK(std::isnan(table.scalar("几何.row")[0].toDouble()));   // 20260905 ZJH Minor：concentric 路径 row/col 恒 NaN
    CHECK(std::isnan(table.scalar("几何.col")[0].toDouble()));
    // 20260904 ZJH 水平线与 45° 斜线的夹角正好 45°
    ps.set("nodeA", QStringLiteral("拟合线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("斜线"));   ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("angle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(45.0).epsilon(1e-6));
    CHECK(std::isnan(table.scalar("几何.row")[0].toDouble()));   // 20260905 ZJH Minor：angle 路径 row/col 恒 NaN
    CHECK(std::isnan(table.scalar("几何.col")[0].toDouble()));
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
    // 20260906 ZJH Important 1（Ruling 38）RED→GREEN：坏线（四端点 NaN）的叠加不能带 NaN 坐标出去——
    // HALCON 的 DispCircle(NaN) 在 26.05 实测会抛 #3510，运行画面 redraw 的顶层 catch 接住了异常，
    // 但 FlushBuffer 在其后，该帧就不上屏——NG 帧冻在上一帧是现场最难查的表现。遍历本轮全部叠加项，
    // Polyline 的 pts 每个点、Circle 的 dRow/dCol/dRadius 都必须是有限值（本用例 a=拟合线有效、
    // b=坏线全 NaN，预期 overlay 里只剩 a 的线本体一项，b 的元素本体与连接线段/弧线全部被守卫跳过）
    for (const OverlayItem& ovIt : overlaysFromList(table.scalar("几何.overlay"))) {
        for (const QPointF& pt : ovIt.pts) { CHECK(std::isfinite(pt.x())); CHECK(std::isfinite(pt.y())); }
        if (ovIt.kind == OverlayKind::Circle) { CHECK(std::isfinite(ovIt.dRow)); CHECK(std::isfinite(ovIt.dCol)); CHECK(std::isfinite(ovIt.dRadius)); }
    }
    // 20260905 ZJH 评审 Important 1（Ruling 22）：NaN 线 + intersect——nodeA=拟合线（有效）、
    // nodeB=坏线（四端点 NaN，上一步刚用过）。修复前：平行判据 `abs(dCross)<1e-9` 对 NaN 恒假，
    // 落进"非平行"分支解出 NaN 的 row/col，但 dValue 被无条件设成 0.0，inRange(0,...) 为真，ok 被错判 true。
    // 修复后：判据改 fail-closed，NaN 落回"无解"分支，row/col/value 全 NaN，ok=false
    ps.set("measure", QStringLiteral("intersect"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("几何.value")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何.col")[0].toDouble()));
    CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
    // 20260905 ZJH 评审 Important 2（Ruling 23）+ Ruling 26：intersect 的判定要与 valueMin/valueMax 解耦。
    // nodeA=拟合线、nodeB=斜线（有效两线，交于 (150,150)，早前的用例已验证过这个交点），
    // 但 valueMin 改成 1.0——修复前 dValue 恒为 0.0，inRange(0,1.0,1e9) 为假，ok 被错判 false，
    // 即"用户随手设个下限，intersect 就永远 NG"。修复后：ok 只看是否求到交点，与 valueMin/valueMax
    // 完全无关，求到交点仍应 ok=true；value 按 Ruling 26 是「交点个数」，求到交点=1.0（不是 NaN——
    // CheckItemRows 的 NaN 强制标红不变量要求成功时不能是 NaN，见 GeoCalcTool.cpp 里的注释）
    ps.set("nodeB", QStringLiteral("斜线")); ps.set("valueMin", 1.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(1.0).epsilon(1e-9));
    CHECK(table.scalar("几何.row")[0].toDouble() == doctest::Approx(150.0).epsilon(1e-6));
    CHECK(table.scalar("几何.col")[0].toDouble() == doctest::Approx(150.0).epsilon(1e-6));
    CHECK(table.scalar("几何.ok")[0].toBool());
    ps.set("valueMin", -1e9);   // 20260905 ZJH 复位哨兵，不影响后面几条用例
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
    // 20260906 ZJH Minor 4：上游字段类型检查——「假节点.row」故意塞一个非数值字符串，模拟接线错误
    // （现场把文本框、字符串比对结果误连到几何运算的数值输入口）。nodeB/kindB/measure 沿用上一条用例的
    // 残留状态不影响结果：readElem(a) 在 run() 里排第一位，遇到类型错误立即返回 BadInput，不会继续往下走
    table.setScalar(QStringLiteral("假节点"), QStringLiteral("row"), {QStringLiteral("abc")});
    ps.set("nodeA", QStringLiteral("假节点")); ps.set("kindA", QStringLiteral("point"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK(ctx.strError.contains("不是数值"));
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
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));   // 20260905 ZJH Minor：signed 路径 row/col 恒 NaN
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH 换到线另一侧的点 (200,100)：signedDistToLine 的叉积符号翻转，手算 = -50
    ps.set("nodeA", QStringLiteral("点B"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(-50.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260906 ZJH Minor 3（Ruling 40）：signed 对 circle A 减半径——到圆周的带符号距离，不再是只用圆心。
    // 圆A(100,100,r=20) 相对水平线：圆心带符号垂距与点A同一手算 = +50（同一个圆心位置），沿正号方向退
    // 半径 20，value = 50 - 20 = 30，正是 brief 给定的验收值
    ps.set("nodeA", QStringLiteral("圆A")); ps.set("kindA", QStringLiteral("circle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(30.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260906 ZJH 对调到负侧：新建圆F(200,100,r=20)，圆心带符号垂距与点B同一手算 = -50，沿负号方向退
    // 半径，value = -50 - (-1)*20 = -30，同样是 brief 给定的验收值
    putCircle(table, "圆F", 200.0, 100.0, 20.0);
    ps.set("nodeA", QStringLiteral("圆F"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(-30.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH intersect 成功时的 value 字段：评审 Important 2（Ruling 23）撤销了此前 Ruling 19 的
    // value=0.0 权宜，中途一度定为恒 NaN；评审 Ruling 26 又修正了这一半——检查项表格式化层（现为
    // CheckItemRows.cpp）的 `row.strVerdict = (ci.bOk && !bMissing) ? "OK" : "NG"`（bMissing = std::isnan(ci.dValue)）
    // 是有意的 NaN 强制标红不变量，dValue 恒 NaN 会让成功的交点在
    // 面板上显示"不合格"跟 ok=true 自相矛盾。最终版本：value = 交点个数，求到交点 = 1.0（line×line
    // 只有 0/1 个交点），平行/NaN 输入时仍是 NaN；ok 依然只看是否求到交点，不经过 inRange，
    // valueMin/valueMax 对 intersect 依然完全不参与判定（见 TC1 里 valueMin=1.0 仍能 ok=true 的那条用例）
    ps.set("nodeA", QStringLiteral("水平线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("斜线"));   ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("intersect"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(1.0).epsilon(1e-9));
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
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));   // 20260905 ZJH Minor：distance 路径 row/col 恒 NaN
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH A/B 顺序对调（kindA=line, kindB=circle）应给出相同结果——公式对调用顺序对称
    ps.set("nodeA", QStringLiteral("水平线")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("圆A"));   ps.set("kindB", QStringLiteral("circle"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(30.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH 点-线与圆-线合并成同一条公式后，退化情形（kind=point，半径 0）不能被改坏：
    // 点A(100,100) 到水平线的垂距仍是 50（与 brief 给定用例的第一条断言一致）
    ps.set("nodeA", QStringLiteral("点A")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("水平线")); ps.set("kindB", QStringLiteral("line"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(50.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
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
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH distance 圆圆：心距 hypot(0,100)=100，两半径 20+15，手算 |100-20-15| = 65
    // （评审 Ruling 24 之后这条公式不再取外层 abs，但两圆分离时结果本来就是正的，数值不受影响，
    // 这条断言原样保留，用来证明"既有用例值不受影响"）
    ps.set("nodeA", QStringLiteral("圆A")); ps.set("kindA", QStringLiteral("circle"));
    ps.set("nodeB", QStringLiteral("圆B")); ps.set("kindB", QStringLiteral("circle"));
    ps.set("measure", QStringLiteral("distance"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(65.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH 评审 Important 3（Ruling 24）：重叠圆——圆C(100,100,r=20)、圆D(100,130,r=15)，
    // 心距 hypot(0,30)=30，两半径和 35 > 心距，两圆重叠。修复前 distance = |30-20-15| = |-5| = +5（假合格：
    // 把重叠 5 的孔显示成间隙 +5）；修复后不取外层 abs，distance = 30-20-15 = -5（精确值，如实表示重叠量）
    putCircle(table, "圆C", 100.0, 100.0, 20.0);
    putCircle(table, "圆D", 100.0, 130.0, 15.0);
    ps.set("nodeA", QStringLiteral("圆C")); ps.set("kindA", QStringLiteral("circle"));
    ps.set("nodeB", QStringLiteral("圆D")); ps.set("kindB", QStringLiteral("circle"));
    ps.set("measure", QStringLiteral("distance"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(-5.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
    // 20260905 ZJH 评审 Important 3（Ruling 24）：点在圆内——点A(100,100) 到圆E(105,100,r=20) 的心距
    // hypot(5,0)=5，点视为半径 0 的圆，distance = 5-0-20 = -15（点在圆内部 15 深）。
    // 修复前 abs(5-20)=15（正号，读起来像"点在圆外 15 远"，实际是在圆内，符号信息被 abs 吃掉了）
    putCircle(table, "圆E", 105.0, 100.0, 20.0);
    ps.set("nodeA", QStringLiteral("点A")); ps.set("kindA", QStringLiteral("circle"));
    ps.set("nodeB", QStringLiteral("圆E")); ps.set("kindB", QStringLiteral("circle"));
    ps.set("measure", QStringLiteral("distance"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何2.value")[0].toDouble() == doctest::Approx(-15.0).epsilon(1e-9));
    CHECK(std::isnan(table.scalar("几何2.row")[0].toDouble()));
    CHECK(std::isnan(table.scalar("几何2.col")[0].toDouble()));
}
