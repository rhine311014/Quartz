// 20260904 ZJH 几何运算：手工构造上游结果表（不吃图、不碰 HALCON），判据是精确数字。
// 点到线距离 50；两线夹角 45°；交点；平行线无交点判 NG；上游 NaN 顺传 NG；缺键 BadInput；
// 类型不匹配 BadInput；load(save()) 恒等
#include <doctest/doctest.h>
#include "CalibSet.h"
#include "CalibTable.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "RunContext.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>
#include <HalconCpp.h>
#include <cmath>
#include <limits>
#include <memory>
#include <QMap>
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

// ============================================================================
// 20260913 ZJH M6b：A-18 形位公差（平行度 / 垂直度）与 A-14 五项几何构造。
// 判据全部是手算的精确数字——本算子不吃图、不碰 HALCON，没有任何理由留容差。
// ============================================================================

// 20260913 ZJH 平行度/垂直度出的是**长度**（px）不是角度。这一条专门钉住那个选择：
// 同一个倾角，量在越长的一段上读数越大。图纸上的形位公差本来就是这个口径
//（「被测要素必须位于距离为 t 的两平行平面之间」），报角度说不清合不合格。
TEST_CASE("几何运算 A-18: 平行度与垂直度出长度，且随被测长度线性放大") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGeoCalc(registry);
    REQUIRE(pTool);
    ResultTable table;
    // 基准 B：行 100 的水平线。被测 A：从 (100,0) 起、右端抬高 6 行的一条微斜线，跨 200 列。
    // 平行度真值 = 两端到 B 的垂距之差 = |0 − (−6)| = 6（行差就是垂距，因为 B 是水平的）
    putLine(table, "基准", 100.0, 0.0, 100.0, 400.0);
    putLine(table, "被测", 100.0, 0.0, 94.0, 200.0);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("几何");
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("被测")); ps.set("kindA", QStringLiteral("line"));
    ps.set("nodeB", QStringLiteral("基准")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("parallel"));
    ps.set("valueMax", 5.0);   // 6 > 5 ⇒ 判 NG
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(6.0).epsilon(1e-9));
    CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
    // 叠加画的是「量在哪一段上」：A 的两个端点各向 B 引一条垂线，加上 A、B 本体各一笔
    CHECK(overlaysFromList(table.scalar("几何.overlay")).size() == 4);

    // **随长度线性放大**：同样的倾角（3%），被测段缩短一半，平行度就减半。
    // 这一条证明它确实是长度口径——若报的是角度，两次读数会完全相同
    putLine(table, "被测", 100.0, 0.0, 97.0, 100.0);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const double dHalfParallel = table.scalar("几何.value")[0].toDouble();   // 20261103 ZJH 先拷出来：INFO 是惰性的，下面同一张表还要重跑（含接错类型 BadInput），再有断言失败时会回头读重跑后的表（缺键就是空表取 [0]、Debug 断言弹框挂住整个进程）
    INFO("半长时平行度 " << dHalfParallel << "（全长时 6）");
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(3.0).epsilon(1e-9));

    // 垂直度：被测竖直线从 (0,50) 到 (200,58)，在 B（水平）的方向上偏了 8 列 ⇒ 垂直度 = 8
    putLine(table, "被测", 0.0, 50.0, 200.0, 58.0);
    ps.set("measure", QStringLiteral("perpendicular"));
    ps.set("valueMax", 1e9);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(8.0).epsilon(1e-9));
    // 完全垂直的那一条读 0
    putLine(table, "被测", 0.0, 50.0, 200.0, 50.0);
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(0.0).scale(1.0));

    // 类型要求：两者都必须是线，接错判 BadInput（接线错误，不是业务 NG）
    putCircle(table, "孔", 10.0, 10.0, 5.0);
    ps.set("nodeA", QStringLiteral("孔")); ps.set("kindA", QStringLiteral("point"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
}

// 20260913 ZJH 五项构造的判据都是手算坐标。另外钉住两条共同约定：
//   · 构造成功时 value=1.0（不是 NaN 也不是 0.0）——界面有「NaN 永远不能显示绿」的交叉验证不变量，
//     恒 NaN 会让构造成功的行被强制标红、与 ok=true 自相矛盾（Ruling 26 的同一条理由）；
//   · 构造出的线用 row1/col1/row2/col2 落键，**正是 readElem 读 kind=line 时期望的键名**，
//     于是下游另一个几何运算可以直接引用它。最后一个 SUBCASE 把两个几何运算串起来跑通这条链。
TEST_CASE("几何运算 A-14: 中点/两点构线/垂线/平行线/角平分线，且构造结果可被下游直接引用") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadGeoCalc(registry);
    REQUIRE(pTool);
    ResultTable table;
    putCircle(table, "孔1", 100.0, 100.0, 10.0);
    putCircle(table, "孔2", 100.0, 300.0, 10.0);
    putLine(table, "横线", 200.0, 0.0, 200.0, 400.0);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("几何");
    QString strErr;
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("孔1")); ps.set("kindA", QStringLiteral("circle"));
    ps.set("nodeB", QStringLiteral("孔2")); ps.set("kindB", QStringLiteral("circle"));

    SUBCASE("中点：两个孔心的中点") {
        ps.set("measure", QStringLiteral("midpoint"));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("几何.row")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col")[0].toDouble() == doctest::Approx(200.0).epsilon(1e-9));
        CHECK(table.scalar("几何.value")[0].toDouble() == doctest::Approx(1.0));   // 构造成功
        CHECK(table.scalar("几何.ok")[0].toBool());
        const QVector<CheckItem> items = checkItemsFromList(table.scalar("几何.items"));
        REQUIRE(items.size() == 1);
        CHECK(items[0].strName == "构造成功");
        // 上下限用哨兵：构造不看 valueMin/valueMax，界面按 unlimited() 显示「不限」
        CHECK(CheckItem::unlimited(items[0].dMin));
        CHECK(CheckItem::unlimited(items[0].dMax));
    }

    SUBCASE("两点构线：两个孔心的连线；两点重合则构造失败") {
        ps.set("measure", QStringLiteral("lineThrough"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("几何.row1")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col1")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.row2")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col2")[0].toDouble() == doctest::Approx(300.0).epsilon(1e-9));
        CHECK(table.scalar("几何.ok")[0].toBool());
        // 重合：没有方向，构造失败判 NG（状态仍 Ok——这是业务结果不是设备故障）
        putCircle(table, "孔2", 100.0, 100.0, 10.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
        CHECK(std::isnan(table.scalar("几何.row1")[0].toDouble()));
        CHECK_FALSE(ctx.strError.isEmpty());
    }

    SUBCASE("垂线与平行线：过孔心作横线的垂线/平行线，长度取横线的长度、以孔心为中心") {
        ps.set("nodeB", QStringLiteral("横线")); ps.set("kindB", QStringLiteral("line"));
        // 横线长 400，所以构造出的线段半长 200，中心在孔心 (100,100)
        ps.set("measure", QStringLiteral("paraLine"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("几何.row1")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col1")[0].toDouble() == doctest::Approx(-100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.row2")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col2")[0].toDouble() == doctest::Approx(300.0).epsilon(1e-9));

        ps.set("measure", QStringLiteral("perpLine"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        // 横线方向是 (0,1)，法向取 (−Uc, Ur) = (−1,0) ⇒ 竖直线段，列恒 100，两端行分别是 300 与 −100。
        // 20260913 ZJH 端点的**先后顺序**对一条线没有语义（线是无向的），这里按实现的实际顺序断言：
        // 起点 = 中心 − 半长×方向 = 100 −(−200) = 300，终点 = 100 + (−200) = −100。
        // 写这条时先按「小的在前」写反过，跑出来才发现——记在这里免得下一个人也想当然
        CHECK(table.scalar("几何.row1")[0].toDouble() == doctest::Approx(300.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col1")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.row2")[0].toDouble() == doctest::Approx(-100.0).epsilon(1e-9));
        CHECK(table.scalar("几何.col2")[0].toDouble() == doctest::Approx(100.0).epsilon(1e-9));
        // 不论端点顺序如何，这条线必须是竖直的（方向才是几何结论）
        CHECK(table.scalar("几何.col1")[0].toDouble() == doctest::Approx(table.scalar("几何.col2")[0].toDouble()));
        CHECK(table.scalar("几何.ok")[0].toBool());
    }

    SUBCASE("角平分线：取**锐角**那一条，且不随上游端点顺序翻转而跳到另一条") {
        // 两条线交于 (0,0)：A 沿 +列（角度 0°），B 沿行列同增（图上朝右下，角度 −45°）
        putLine(table, "线A", 0.0, 0.0, 0.0, 200.0);
        putLine(table, "线B", 0.0, 0.0, 200.0, 200.0);
        ps.set("nodeA", QStringLiteral("线A")); ps.set("kindA", QStringLiteral("line"));
        ps.set("nodeB", QStringLiteral("线B")); ps.set("kindB", QStringLiteral("line"));
        ps.set("measure", QStringLiteral("bisector"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK(table.scalar("几何.ok")[0].toBool());
        // 顶点顺带发出来
        CHECK(table.scalar("几何.row")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
        CHECK(table.scalar("几何.col")[0].toDouble() == doctest::Approx(0.0).scale(1.0));
        // 平分线方向应当是 −22.5°（0° 与 −45° 的锐角平分）。用两端点算方向角来判，
        // 与「线段有多长」无关——长度只是画出来好看，方向才是几何结论
        auto bisectorDeg = [&] {
            const double dR1 = table.scalar("几何.row1")[0].toDouble(), dC1 = table.scalar("几何.col1")[0].toDouble();
            const double dR2 = table.scalar("几何.row2")[0].toDouble(), dC2 = table.scalar("几何.col2")[0].toDouble();
            double d = std::atan2(-(dR2 - dR1), dC2 - dC1) * 57.295779513082320876798154814105;
            if (d > 90.0) d -= 180.0;
            if (d < -90.0) d += 180.0;
            return d;
        };
        INFO("平分线方向 " << bisectorDeg() << "°（应为 −22.5）");
        CHECK(bisectorDeg() == doctest::Approx(-22.5).epsilon(1e-6));

        // **稳定性**：把 B 的两个端点对调（同一条线、方向反过来）。无向直线有两个方向，
        // 若不做「先把 B 翻到与 A 同侧」那一步，平分线会跳到另一条（相差 90°）上。
        // 这一条就是那步归一化的判据
        putLine(table, "线B", 200.0, 200.0, 0.0, 0.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        INFO("端点对调后平分线方向 " << bisectorDeg() << "°（必须仍是 −22.5，不能跳到 67.5）");
        CHECK(bisectorDeg() == doctest::Approx(-22.5).epsilon(1e-6));

        // 平行的两条线没有顶点可平分 ⇒ 构造失败判 NG
        putLine(table, "线B", 50.0, 0.0, 50.0, 200.0);
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        CHECK_FALSE(table.scalar("几何.ok")[0].toBool());
        CHECK(std::isnan(table.scalar("几何.row1")[0].toDouble()));
    }

    SUBCASE("串起来：两个孔心构一条线，下游几何运算把它当 kind=line 直接引用") {
        // 第一段：孔1、孔2 构线 → 结果落在 row1/col1/row2/col2
        ps.set("measure", QStringLiteral("lineThrough"));
        REQUIRE(pTool->applyParams(ps, &strErr));
        ToolContext ctx1(rc); ctx1.strNode = QStringLiteral("构线");
        REQUIRE(pTool->run(ctx1) == ToolStatus::Ok);
        CHECK(table.scalar("构线.ok")[0].toBool());

        // 第二段：另一个几何运算实例，A=第三个孔、B=**上一段构出来的线**，求距离。
        // 孔3 在 (160, 200)、半径 5，构出的线是行 100 的水平线 ⇒ 圆到线的距离 = 60 − 5 = 55。
        // 这一条跑通就证明了「构造出的键名与 readElem 期望的一致」——键名写歪一个字这里就 BadInput
        putCircle(table, "孔3", 160.0, 200.0, 5.0);
        std::unique_ptr<ITool> pDown = registry.create(QStringLiteral("GeoCalc"));
        REQUIRE(pDown);
        ParamSet ps2;
        ps2.set("nodeA", QStringLiteral("孔3")); ps2.set("kindA", QStringLiteral("circle"));
        ps2.set("nodeB", QStringLiteral("构线")); ps2.set("kindB", QStringLiteral("line"));
        ps2.set("measure", QStringLiteral("distance"));
        REQUIRE_MESSAGE(pDown->applyParams(ps2, &strErr), strErr.toStdString());
        ToolContext ctx2(rc); ctx2.strNode = QStringLiteral("垂距");
        REQUIRE(pDown->run(ctx2) == ToolStatus::Ok);
        INFO("孔3 到「两孔连线」的距离 " << table.scalar("垂距.value")[0].toDouble() << "（应为 55 = 60 − 半径 5）");
        CHECK(table.scalar("垂距.value")[0].toDouble() == doctest::Approx(55.0).epsilon(1e-9));
    }
}

// 20261110 ZJH 卡尺接几何运算：两个并列卡尺抓到的边直接当点 / 线喂给几何运算，量贴合间距并按上下限判 OK/NG
namespace {
// 20261110 ZJH 竖条图：底 30、列 [dC0, dC1] 灰 220；沿列方向量，边在 dC0-0.5 与 dC1+0.5
HalconCpp::HImage vBarImg(double dC0, double dC1) {
    HalconCpp::HImage img; img.GenImageConst("byte", 300, 300); img = img.ScaleImage(0.0, 30.0);  // 20261110 ZJH 底图
    HalconCpp::HRegion bar; bar.GenRectangle1(0.0, dC0, 299.0, dC1);                              // 20261110 ZJH 竖条区域
    return img.PaintRegion(bar, 220.0, "fill");                                                    // 20261110 ZJH 画上亮条
}
// 20261110 ZJH 横条图：行 [dR0, dR1] 灰 220
HalconCpp::HImage hBarImg(double dR0, double dR1) {
    HalconCpp::HImage img; img.GenImageConst("byte", 300, 300); img = img.ScaleImage(0.0, 30.0);  // 20261110 ZJH 底图
    HalconCpp::HRegion bar; bar.GenRectangle1(dR0, 0.0, dR1, 299.0);                              // 20261110 ZJH 横条区域
    return img.PaintRegion(bar, 220.0, "fill");                                                    // 20261110 ZJH 画上亮条
}
// 20261110 ZJH 跑一个卡尺节点：szImage 是输入图所在节点名，量测框中心 (dRow,dCol)、角度 dPhi
void runCaliper(ToolRegistry& registry, ResultTable& table, const char* szNode, const char* szImage, double dRow, double dCol, double dPhi, const char* szMode = nullptr) {
    std::unique_ptr<ITool> pCal = registry.create(QStringLiteral("Caliper"));  // 20261110 ZJH 新建卡尺
    REQUIRE(pCal);
    ParamSet ps;  // 20261110 ZJH 卡尺参数
    ps.set("imageFrom", QStringLiteral("%1.image").arg(QString::fromUtf8(szImage)));  // 20261110 ZJH 读哪张图
    ps.set("measureRoi", QVariantMap{{"row", dRow}, {"col", dCol}, {"phi", dPhi}, {"len1", 60.0}, {"len2", 10.0}});  // 20261110 ZJH 量测框
    QString strErr;
    if (szMode) ps.set("mode", QString::fromUtf8(szMode));  // 20261111 ZJH 量测模式（pos = 单边）；不给就是缺省边对
    REQUIRE_MESSAGE(pCal->applyParams(ps, &strErr), strErr.toStdString());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QString::fromUtf8(szNode);
    REQUIRE(pCal->run(ctx) == ToolStatus::Ok);  // 20261110 ZJH 量不到也是 Ok，由结果字段表达
}
// 20261110 ZJH 配好一个几何运算并跑一次，交回它的状态；错误文本写进 pErr
ToolStatus runGeo(ToolRegistry& registry, ResultTable& table, const ParamSet& ps, QString* pErr) {
    std::unique_ptr<ITool> pGeo = registry.create(QStringLiteral("GeoCalc"));  // 20261110 ZJH 新建几何运算
    REQUIRE(pGeo);
    QString strApply;
    REQUIRE_MESSAGE(pGeo->applyParams(ps, &strApply), strApply.toStdString());
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("间距");
    const ToolStatus st = pGeo->run(ctx);  // 20261110 ZJH 跑
    *pErr = ctx.strError;                  // 20261110 ZJH 带出错误文本
    return st;
}
}
TEST_CASE("GeoCalc caliper input: point-point and point-line distance read straight from caliper edges, limits judge OK/NG") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);  // 20261110 ZJH 装插件（卡尺与几何运算同一个注册表）
    REQUIRE(pKeep);
    ResultTable table;
    // 20261110 ZJH 卡尺1 在 (100,100)：条列 80..119，边1 列 79.5、边2 列 119.5；卡尺2 在 (150,100) 读右移 5 的条：边1 列 84.5
    table.setImage("图1", "image", vBarImg(80.0, 119.0));
    table.setImage("图2", "image", vBarImg(85.0, 124.0));
    runCaliper(registry, table, "卡尺1", "图1", 100.0, 100.0, 0.0);
    runCaliper(registry, table, "卡尺2", "图2", 150.0, 100.0, 0.0);
    // 20261110 ZJH 缺省 edge1：卡尺1 边点 (100,79.5)，卡尺2 边点 (150,84.5)
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("卡尺1")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("卡尺2")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("distance"));
    ps.set("valueMin", 50.0); ps.set("valueMax", 51.0);
    QString strErr;
    // 20261110 ZJH ① 点到点 = hypot(50, 5)
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    const double dPP = table.scalar("间距.value")[0].toDouble();
    INFO("点到点 " << dPP);
    CHECK(std::abs(dPP - std::hypot(50.0, 5.0)) < 0.02);
    CHECK(table.scalar("间距.ok")[0].toBool());   // ③ 50..51 内 OK
    // 20261110 ZJH ② 点到线：卡尺1 边点到卡尺2 边1 那条竖线（列 84.5）= 5，与点点不同
    ps.set("kindB", QStringLiteral("line"));
    ps.set("valueMin", 4.9); ps.set("valueMax", 5.1);
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    const double dPL = table.scalar("间距.value")[0].toDouble();
    INFO("点到线 " << dPL);
    CHECK(std::abs(dPL - 5.0) < 0.02);
    CHECK(std::abs(dPL - dPP) > 40.0);            // 两种距离结果确实不同
    CHECK(table.scalar("间距.ok")[0].toBool());
    // 20261110 ZJH ③ 超限 NG：上限收到 4
    ps.set("valueMax", 4.0);
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("间距.ok")[0].toBool());
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 5.0) < 0.02);  // 值照出，只是判 NG
    // 20261110 ZJH 第二边与两边中点：A 取边2（列 119.5）、B 取边2（列 124.5）线 → 5；A 取中点（列 99.5）到 B 边1 线（84.5）→ 15
    ps.set("valueMin", -1e9); ps.set("valueMax", 1e9);
    ps.set("edgeA", QStringLiteral("edge2")); ps.set("edgeB", QStringLiteral("edge2"));
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 5.0) < 0.02);
    ps.set("edgeA", QStringLiteral("mid")); ps.set("edgeB", QStringLiteral("edge1"));
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 15.0) < 0.02);
}
TEST_CASE("GeoCalc caliper input: rotated caliper (phi=90deg) gives the correct edge line direction") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);  // 20261110 ZJH 装插件
    REQUIRE(pKeep);
    ResultTable table;
    // 20261110 ZJH 横条：卡尺沿行方向量（phi=90°），边是水平线；两张图的条相差 5 行
    table.setImage("图1", "image", hBarImg(80.0, 119.0));
    table.setImage("图2", "image", hBarImg(85.0, 124.0));
    const double dHalfPi = 1.5707963267948966;  // 20261110 ZJH 90°
    runCaliper(registry, table, "卡尺1", "图1", 100.0, 60.0, dHalfPi);
    runCaliper(registry, table, "卡尺2", "图2", 100.0, 200.0, dHalfPi);
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("卡尺1")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("卡尺2")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance"));
    QString strErr;
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    // 20261110 ZJH 水平线之间的垂距只看行差 5，与两个卡尺的列位置（60 / 200）无关
    INFO("旋转卡尺点到线 " << table.scalar("间距.value")[0].toDouble());
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 5.0) < 0.02);
}
TEST_CASE("GeoCalc caliper input: caliper that found no edge yields NaN, ok=false and an error text, never 0; plain row/col input unchanged") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);  // 20261110 ZJH 装插件
    REQUIRE(pKeep);
    ResultTable table;
    table.setImage("图1", "image", vBarImg(80.0, 119.0));
    HalconCpp::HImage imgBlank; imgBlank.GenImageConst("byte", 300, 300);   // 20261110 ZJH 全黑图：没有边
    table.setImage("图空", "image", imgBlank);
    runCaliper(registry, table, "卡尺1", "图1", 100.0, 100.0, 0.0);
    runCaliper(registry, table, "卡尺空", "图空", 150.0, 100.0, 0.0);
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("卡尺1")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("卡尺空")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("distance"));
    QString strErr;
    // 20261110 ZJH ⑤ 没抓到边：值是 NaN（不是 0）、判 NG、给出点名的错误
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("间距.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("间距.ok")[0].toBool());
    CHECK(strErr.contains(QStringLiteral("卡尺空")));
    // 20261110 ZJH ④ 老输入不变：row/col 点 + row1..col2 线，垂距 50
    putCircle(table, "找圆", 100.0, 100.0, 20.0);
    putLine(table, "拟合线", 150.0, 0.0, 150.0, 200.0);
    ParamSet ps2;
    ps2.set("nodeA", QStringLiteral("找圆")); ps2.set("kindA", QStringLiteral("point"));
    ps2.set("nodeB", QStringLiteral("拟合线")); ps2.set("kindB", QStringLiteral("line"));
    ps2.set("measure", QStringLiteral("distance"));
    REQUIRE(runGeo(registry, table, ps2, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 50.0) < 1e-9);
}
TEST_CASE("GeoCalc caliper input: caliper at phi=30deg gives the correct edge line direction (point-to-line distance, explicit absolute tolerance)") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);  // 20261110 ZJH 装插件
    REQUIRE(pKeep);
    ResultTable table;
    const double dPhi = 30.0 * 3.14159265358979323846 / 180.0;   // 20261110 ZJH 30°（弧度）
    const double dSin = std::sin(dPhi), dCos = std::cos(dPhi);   // 20261110 ZJH 三角值
    // 20261110 ZJH 主轴 u = (行 -sinφ, 列 cosφ)（量测方向），副轴 v = (行 cosφ, 列 sinφ)（边线方向）
    const double dShift = 7.0;                                   // 20261110 ZJH 第二张图的条沿主轴挪 7 px
    const double dSlide = 40.0;                                  // 20261110 ZJH 卡尺 2 沿边线方向再错开 40 px：方向写错时距离会明显偏离 7
    // 20261110 ZJH 两张图：转 30° 的条（沿主轴半宽 20、沿副轴半长 130），条 2 沿主轴挪 dShift
    auto fnTiltedBar = [&](double dRowC, double dColC) {
        HalconCpp::HImage img; img.GenImageConst("byte", 300, 300); img = img.ScaleImage(0.0, 30.0);   // 20261110 ZJH 底图
        HalconCpp::HRegion bar; bar.GenRectangle2(dRowC, dColC, dPhi, 20.0, 130.0);                      // 20261110 ZJH 转角条
        return img.PaintRegion(bar, 220.0, "fill");                                                       // 20261110 ZJH 画亮条
    };
    table.setImage("图1", "image", fnTiltedBar(150.0, 150.0));
    table.setImage("图2", "image", fnTiltedBar(150.0 - dSin * dShift, 150.0 + dCos * dShift));
    runCaliper(registry, table, "卡尺1", "图1", 150.0, 150.0, dPhi);                                                         // 20261110 ZJH 卡尺 1 在条 1 中心
    runCaliper(registry, table, "卡尺2", "图2", 150.0 - dSin * dShift + dCos * dSlide, 150.0 + dCos * dShift + dSin * dSlide, dPhi);   // 20261110 ZJH 卡尺 2 在条 2 中心再沿副轴错开
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("卡尺1")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("卡尺2")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance"));
    QString strErr;
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    const double dDist = table.scalar("间距.value")[0].toDouble();   // 20261110 ZJH 点到线距离
    INFO("phi=30° 点到线 " << dDist);
    // 20261110 ZJH 两条边线平行、相距 dShift；与卡尺沿边线方向错开多少无关。方向分量的符号 / 对调写错会得到约 38 而不是 7
    CHECK(std::abs(dDist - dShift) < 0.5);
}

// 20261111 ZJH 几何运算直接出毫米（参数 unit：px 缺省 / mm）。判据：先把参与运算的点（线取两端点、圆取圆心与半径）经工位标定换到世界坐标再做几何运算，
// 不是「像素距离 × 一个比例」——各向比例不同（或有畸变）时后者必错。距离比较一律用显式绝对容差
namespace {
// 20261111 ZJH 带真实畸变的标定（与 TestPixelToPhysical 同一套参数）：8 mm 镜头、7.4 µm 像元、652×494、κ=−1000
CalibTable distortedCalibForGeo() {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose   = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652;
    plate.nImageHeight = 494;
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setPlate(plate, &strErr), strErr.toStdString());
    return calib;
}
// 20261111 ZJH 各向异性九点标定：X（沿列）0.05 mm/px、Y（沿行）0.02 mm/px
CalibTable anisotropicCalibForGeo() {
    QVector<CalibPointPair> vec;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = 30.0 + i * 150.0;
            p.dCol = 40.0 + j * 150.0;
            p.dXMm = p.dCol * 0.05;
            p.dYMm = p.dRow * 0.02;
            vec.push_back(p);
        }
    }
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setNPoint(vec, false, &strErr), strErr.toStdString());
    return calib;
}
// 20261111 ZJH 配一个几何运算、挂上标定（pCalib 可空 = 工位没标定）跑一次，交回状态；错误文本写进 pErr
ToolStatus runGeoCalib(ToolRegistry& registry, ResultTable& table, const ParamSet& ps, const ICalibView* pCalib, QString* pErr, const char* szNode = "间距") {
    std::unique_ptr<ITool> pGeo = registry.create(QStringLiteral("GeoCalc"));  // 20261111 ZJH 新建几何运算
    REQUIRE(pGeo);
    QString strApply;
    REQUIRE_MESSAGE(pGeo->applyParams(ps, &strApply), strApply.toStdString());
    RunContext rc; rc.pTable = &table; rc.pCalib = pCalib;
    ToolContext ctx(rc); ctx.strNode = QString::fromUtf8(szNode);
    const ToolStatus st = pGeo->run(ctx);
    *pErr = ctx.strError;
    return st;
}
// 20261111 ZJH 点到点距离的参数集（nodeA / nodeB 各一个点，unit 可选）
ParamSet pointPointParams(const char* szUnit) {
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("点A")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("点B")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("distance"));
    if (szUnit) ps.set("unit", QString::fromUtf8(szUnit));   // 20261111 ZJH 不给 = 老配方没有这个键
    return ps;
}
}
TEST_CASE("GeoCalc unit mm: point distance maps both points through the station calibration first (distorted plate), not pixel length times a scale") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibTable calib = distortedCalibForGeo();
    ResultTable table;
    putCircle(table, "点A", 50.0, 60.0, 0.0);      // 20261111 ZJH 画面左上
    putCircle(table, "点B", 430.0, 600.0, 0.0);    // 20261111 ZJH 画面右下，畸变最大的一侧
    double dX1 = 0, dY1 = 0, dX2 = 0, dY2 = 0;
    REQUIRE(calib.pixelToWorldMm(50.0, 60.0, &dX1, &dY1));
    REQUIRE(calib.pixelToWorldMm(430.0, 600.0, &dX2, &dY2));
    const double dWant = std::hypot(dX2 - dX1, dY2 - dY1);                         // 20261111 ZJH 世界里的真距离
    const double dNaive = std::hypot(430.0 - 50.0, 600.0 - 60.0) * calib.mmPerPixel();   // 20261111 ZJH 错误做法：像素距离 × 标称比例
    INFO("exact " << dWant << " naive " << dNaive);
    REQUIRE(std::abs(dWant - dNaive) > 1e-3);   // 20261111 ZJH 夹具必须真的把两种做法分开，否则这条用例没有鉴别力
    QString strErr;
    ParamSet ps = pointPointParams("mm");
    ps.set("valueMin", dWant - 0.001); ps.set("valueMax", dWant + 0.001);   // 20261111 ZJH 上下限按毫米填
    REQUIRE(runGeoCalib(registry, table, ps, &calib, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - dWant) < 1e-9);
    CHECK(table.scalar("间距.ok")[0].toBool());   // 20261111 ZJH 毫米上下限内判 OK
    const QVector<CheckItem> items = checkItemsFromList(table.scalar("间距.items"));
    REQUIRE(items.size() == 1);
    CHECK(items[0].strUnit == "mm");              // 20261111 ZJH 检查项带单位，界面显示「mm」
    CHECK(std::abs(items[0].dValue - dWant) < 1e-9);
    ps.set("valueMax", dWant - 0.01);             // 20261111 ZJH 上限收到真值以下：毫米口径判 NG
    REQUIRE(runGeoCalib(registry, table, ps, &calib, &strErr) == ToolStatus::Ok);
    CHECK_FALSE(table.scalar("间距.ok")[0].toBool());
    // 20261111 ZJH 缺省（没有 unit 键 = 老配方）与 unit=px：仍是像素，完全不看标定
    ParamSet psOld = pointPointParams(nullptr);
    REQUIRE(runGeoCalib(registry, table, psOld, &calib, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - std::hypot(380.0, 540.0)) < 1e-9);
    CHECK(checkItemsFromList(table.scalar("间距.items"))[0].strUnit.isEmpty());   // 20261111 ZJH 像素档检查项单位照旧为空（零行为变化）
    REQUIRE(runGeoCalib(registry, table, pointPointParams("px"), nullptr, &strErr) == ToolStatus::Ok);   // 20261111 ZJH 没标定也照跑
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - std::hypot(380.0, 540.0)) < 1e-9);
}
TEST_CASE("GeoCalc unit mm: anisotropic calibration, point-to-line and point-to-circle are measured in world coordinates") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibTable calib = anisotropicCalibForGeo();   // 20261111 ZJH 沿列 0.05 mm/px、沿行 0.02 mm/px
    ResultTable table;
    putCircle(table, "点A", 100.0, 100.0, 20.0);
    putLine(table, "横线", 150.0, 0.0, 150.0, 200.0);    // 20261111 ZJH 行 150 的水平线：垂距只沿行
    putLine(table, "竖线", 0.0, 150.0, 200.0, 150.0);    // 20261111 ZJH 列 150 的竖线：垂距只沿列
    QString strErr;
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("点A")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("横线")); ps.set("kindB", QStringLiteral("line"));
    ps.set("measure", QStringLiteral("distance")); ps.set("unit", QStringLiteral("mm"));
    REQUIRE(runGeoCalib(registry, table, ps, &calib, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 1.0) < 1e-6);    // 20261111 ZJH 50 px × 0.02 = 1.0 mm
    ps.set("nodeB", QStringLiteral("竖线"));
    REQUIRE(runGeoCalib(registry, table, ps, &calib, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 2.5) < 1e-6);    // 20261111 ZJH 50 px × 0.05 = 2.5 mm
    // 20261111 ZJH 圆：半径取横竖两条对径弦的平均（同「像素转物理」圆直径档）：直径 (40×0.05 + 40×0.02)/2 = 1.4 mm，半径 0.7 mm
    putCircle(table, "孔", 100.0, 100.0, 20.0);
    putCircle(table, "远点", 100.0, 300.0, 0.0);   // 20261111 ZJH 圆心右侧 200 px = 10 mm
    ParamSet psC;
    psC.set("nodeA", QStringLiteral("孔")); psC.set("kindA", QStringLiteral("circle"));
    psC.set("nodeB", QStringLiteral("远点")); psC.set("kindB", QStringLiteral("point"));
    psC.set("measure", QStringLiteral("distance")); psC.set("unit", QStringLiteral("mm"));
    REQUIRE(runGeoCalib(registry, table, psC, &calib, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 9.3) < 1e-6);    // 20261111 ZJH 10 − 0.7
    // 20261111 ZJH 平行度（长度类）也按毫米：A 线两端到 B 线的垂距差——A 斜线 (0,0)→(100,100)，B 横线 (150,0)→(150,200)：世界里 Y 差 0.02×100=2 mm
    putLine(table, "斜线", 0.0, 0.0, 100.0, 100.0);
    ParamSet psP;
    psP.set("nodeA", QStringLiteral("斜线")); psP.set("kindA", QStringLiteral("line"));
    psP.set("nodeB", QStringLiteral("横线")); psP.set("kindB", QStringLiteral("line"));
    psP.set("measure", QStringLiteral("parallel")); psP.set("unit", QStringLiteral("mm"));
    REQUIRE(runGeoCalib(registry, table, psP, &calib, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 2.0) < 1e-6);
}
namespace {
// 20261111 ZJH 镜像（手性相反）九点标定：世界 X 与列方向相反（-0.05 mm/px）、世界 Y 沿行 0.02 mm/px
CalibTable mirroredCalibForGeo() {
    QVector<CalibPointPair> vec;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = 30.0 + i * 150.0;
            p.dCol = 40.0 + j * 150.0;
            p.dXMm = -p.dCol * 0.05;   // 20261111 ZJH 世界 X 随列增大而减小：镜像
            p.dYMm = p.dRow * 0.02;
            vec.push_back(p);
        }
    }
    CalibTable calib;
    QString strErr;
    REQUIRE_MESSAGE(calib.setNPoint(vec, false, &strErr), strErr.toStdString());
    return calib;
}
}
TEST_CASE("GeoCalc unit mm: signed distance and line-to-line distance keep the pixel sign under a mirrored calibration; the magnitude is the millimetre one") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibTable calib = mirroredCalibForGeo();
    ResultTable table;
    putCircle(table, "点A", 100.0, 100.0, 0.0);          // 20261111 ZJH 点在行 100
    putLine(table, "横线", 150.0, 0.0, 150.0, 200.0);    // 20261111 ZJH 行 150 的水平线：点到它沿行 50 px = 1.0 mm
    putLine(table, "上线", 100.0, 0.0, 100.0, 200.0);    // 20261111 ZJH 行 100 的水平线（线线距离：起点到横线）
    QString strErr;
    // 20261111 ZJH 点到线的带符号垂距：像素档与毫米档同号，幅值 1.0 mm
    ParamSet psS;
    psS.set("nodeA", QStringLiteral("点A")); psS.set("kindA", QStringLiteral("point"));
    psS.set("nodeB", QStringLiteral("横线")); psS.set("kindB", QStringLiteral("line"));
    psS.set("measure", QStringLiteral("signed"));
    psS.set("unit", QStringLiteral("px"));
    REQUIRE(runGeoCalib(registry, table, psS, &calib, &strErr) == ToolStatus::Ok);
    const double dSignedPx = table.scalar("间距.value")[0].toDouble();   // 20261111 ZJH 像素档的带符号垂距
    REQUIRE(std::abs(std::abs(dSignedPx) - 50.0) < 1e-9);
    psS.set("unit", QStringLiteral("mm"));
    REQUIRE(runGeoCalib(registry, table, psS, &calib, &strErr) == ToolStatus::Ok);
    const double dSignedMm = table.scalar("间距.value")[0].toDouble();   // 20261111 ZJH 毫米档的带符号垂距
    CHECK((dSignedPx < 0.0) == (dSignedMm < 0.0));                       // 20261111 ZJH 符号一致
    CHECK(std::abs(std::abs(dSignedMm) - 1.0) < 1e-6);                   // 20261111 ZJH 幅值取毫米：50 px × 0.02
    // 20261111 ZJH 线 × 线的距离（A 起点到 B 的垂距，不取绝对值）：同理
    ParamSet psL;
    psL.set("nodeA", QStringLiteral("上线")); psL.set("kindA", QStringLiteral("line"));
    psL.set("nodeB", QStringLiteral("横线")); psL.set("kindB", QStringLiteral("line"));
    psL.set("measure", QStringLiteral("distance"));
    psL.set("unit", QStringLiteral("px"));
    REQUIRE(runGeoCalib(registry, table, psL, &calib, &strErr) == ToolStatus::Ok);
    const double dLinePx = table.scalar("间距.value")[0].toDouble();     // 20261111 ZJH 像素档
    REQUIRE(std::abs(std::abs(dLinePx) - 50.0) < 1e-9);
    psL.set("unit", QStringLiteral("mm"));
    REQUIRE(runGeoCalib(registry, table, psL, &calib, &strErr) == ToolStatus::Ok);
    const double dLineMm = table.scalar("间距.value")[0].toDouble();     // 20261111 ZJH 毫米档
    CHECK((dLinePx < 0.0) == (dLineMm < 0.0));
    CHECK(std::abs(std::abs(dLineMm) - 1.0) < 1e-6);
}
TEST_CASE("GeoCalc unit mm: no calibration is a named config error, never a silent pixel fallback; angle and constructions do not need it") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    ResultTable table;
    putCircle(table, "点A", 100.0, 100.0, 0.0);
    putCircle(table, "点B", 100.0, 200.0, 0.0);
    QString strErr;
    // 20261111 ZJH 没有标定指针
    CHECK(runGeoCalib(registry, table, pointPointParams("mm"), nullptr, &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("工位未标定，无法按毫米输出")));
    CHECK(std::isnan(table.scalar("间距.value")[0].toDouble()));   // 20261111 ZJH 值是 NaN，不是 100 px
    CHECK_FALSE(table.scalar("间距.ok")[0].toBool());
    // 20261111 ZJH 有标定对象但没标出来（hasScale 为假）：同样报错
    const CalibTable calibEmpty;
    CHECK(runGeoCalib(registry, table, pointPointParams("mm"), &calibEmpty, &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("工位未标定，无法按毫米输出")));
    // 20261111 ZJH 角度不受 unit 影响：选 mm 但没标定，夹角照常出 45°
    putLine(table, "横线", 150.0, 0.0, 150.0, 200.0);
    putLine(table, "斜线", 0.0, 0.0, 200.0, 200.0);
    ParamSet psA;
    psA.set("nodeA", QStringLiteral("横线")); psA.set("kindA", QStringLiteral("line"));
    psA.set("nodeB", QStringLiteral("斜线")); psA.set("kindB", QStringLiteral("line"));
    psA.set("measure", QStringLiteral("angle")); psA.set("unit", QStringLiteral("mm"));
    REQUIRE(runGeoCalib(registry, table, psA, nullptr, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.value")[0].toDouble() - 45.0) < 1e-6);
    // 20261111 ZJH 构造（两点构线）输出的永远是像素点：选 mm 也不换算，行列原样
    ParamSet psL = pointPointParams("mm");
    psL.set("measure", QStringLiteral("lineThrough"));
    REQUIRE(runGeoCalib(registry, table, psL, nullptr, &strErr) == ToolStatus::Ok);
    CHECK(std::abs(table.scalar("间距.col2")[0].toDouble() - 200.0) < 1e-9);
}
TEST_CASE("GeoCalc unit mm: agrees with 'GeoCalc px points -> PixelToPhysical' on the same points (same calibration fixture)") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibTable calib = distortedCalibForGeo();
    ResultTable table;
    putCircle(table, "点A", 50.0, 60.0, 0.0);
    putCircle(table, "点B", 430.0, 600.0, 0.0);
    QString strErr;
    // 20261111 ZJH 路径一：几何运算直接出毫米
    REQUIRE(runGeoCalib(registry, table, pointPointParams("mm"), &calib, &strErr, "毫米") == ToolStatus::Ok);
    const double dDirect = table.scalar("毫米.value")[0].toDouble();
    // 20261111 ZJH 路径二：几何运算出像素线（两点构线，row1..col2），再接「像素转物理」两点档（单位 mm）
    ParamSet psL = pointPointParams(nullptr);
    psL.set("measure", QStringLiteral("lineThrough"));
    REQUIRE(runGeoCalib(registry, table, psL, &calib, &strErr, "构线") == ToolStatus::Ok);
    std::unique_ptr<ITool> pPhys = registry.create(QStringLiteral("PixelToPhysical"));
    REQUIRE(pPhys);
    ParamSet psP;
    psP.set("kind", QStringLiteral("twoPoints")); psP.set("nodeA", QStringLiteral("构线")); psP.set("unit", QStringLiteral("mm"));
    REQUIRE_MESSAGE(pPhys->applyParams(psP, &strErr), strErr.toStdString());
    RunContext rc; rc.pTable = &table; rc.pCalib = &calib;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("换算");
    REQUIRE(pPhys->run(ctx) == ToolStatus::Ok);
    const double dViaPhys = table.scalar("换算.value")[0].toDouble();
    INFO("direct " << dDirect << " via PixelToPhysical " << dViaPhys);
    CHECK(std::abs(dDirect - dViaPhys) < 1e-9);   // 20261111 ZJH 两条路径同一组点数值一致
    CHECK(dDirect > 1.0);                          // 20261111 ZJH 防止两边同时是 0 / NaN 的空对空
}
TEST_CASE("GeoCalc upstream caliper skipped by a condition: the error names the node and says it did not run, not 'missing field'") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    ResultTable table;
    putCircle(table, "点A", 100.0, 100.0, 0.0);
    // 20261111 ZJH 被条件跳过的卡尺：引擎只写了跳过标记，没有任何测量字段
    table.setScalar(QStringLiteral("点B"), QStringLiteral("skipped"), {QStringLiteral("branch")});
    QString strErr;
    CHECK(runGeoCalib(registry, table, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::BadInput);
    INFO(strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("点B")));
    CHECK(strErr.contains(QStringLiteral("这一轮没有运行")));
    CHECK(strErr.contains(QStringLiteral("条件跳过")));
    CHECK_FALSE(strErr.contains(QStringLiteral("上游缺字段")));
    // 20261111 ZJH A 侧被跳过同样点名 A
    table.setScalar(QStringLiteral("点A"), QStringLiteral("skipped"), {QStringLiteral("branch")});
    putCircle(table, "点B", 100.0, 200.0, 0.0);   // 20261111 ZJH B 恢复正常
    CHECK(runGeoCalib(registry, table, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("点A")));
    CHECK(strErr.contains(QStringLiteral("这一轮没有运行")));
    // 20261111 ZJH 真缺字段（上游跑了、写了别的字段，只是没有 row / col）仍是老文案
    ResultTable tbl2;
    putCircle(tbl2, "点A", 100.0, 100.0, 0.0);
    tbl2.setScalar(QStringLiteral("点B"), QStringLiteral("radius"), {5.0});   // 20261111 ZJH 点B 有字段、但没有 row / col
    CHECK(runGeoCalib(registry, tbl2, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("上游缺字段")));
}
TEST_CASE("GeoCalc upstream node has no field at all this round (disabled or not reached yet): the error says it did not run, skipped keeps its own text, a healthy upstream is untouched") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    QString strErr;
    // 20261111 ZJH 上游被停用：这一轮一个字段都没写（不写 skipped 标记）
    ResultTable tblOff;
    putCircle(tblOff, "点A", 100.0, 100.0, 0.0);
    CHECK(runGeoCalib(registry, tblOff, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::BadInput);
    INFO(strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("上游节点「点B」这一轮没有输出（被停用、没执行到，或它自己没跑成——看它的报错）")));  // 20261111 ZJH 评审 G2：新文字，不再单怪「被停用」
    CHECK_FALSE(strErr.contains(QStringLiteral("被停用，或还没执行到")));  // 20261111 ZJH 评审 G2：旧文字不能再出现
    CHECK_FALSE(strErr.contains(QStringLiteral("上游缺字段")));
    // 20261111 ZJH A 侧停用同样点名 A
    ResultTable tblOffA;
    putCircle(tblOffA, "点B", 100.0, 200.0, 0.0);
    CHECK(runGeoCalib(registry, tblOffA, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("上游节点「点A」这一轮没有输出（被停用、没执行到，或它自己没跑成——看它的报错）")));  // 20261111 ZJH 评审 G2：新文字，不再单怪「被停用」
    CHECK_FALSE(strErr.contains(QStringLiteral("被停用，或还没执行到")));  // 20261111 ZJH 评审 G2：旧文字不能再出现
    // 20261111 ZJH 被条件跳过仍是老文字
    ResultTable tblSkip;
    putCircle(tblSkip, "点A", 100.0, 100.0, 0.0);
    tblSkip.setScalar(QStringLiteral("点B"), QStringLiteral("skipped"), {QStringLiteral("branch")});
    CHECK(runGeoCalib(registry, tblSkip, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("被条件跳过")));
    CHECK_FALSE(strErr.contains(QStringLiteral("被停用")));
    // 20261111 ZJH 上游正常：照常算
    ResultTable tblOk;
    putCircle(tblOk, "点A", 100.0, 100.0, 0.0);
    putCircle(tblOk, "点B", 100.0, 200.0, 0.0);
    CHECK(runGeoCalib(registry, tblOk, pointPointParams(nullptr), nullptr, &strErr) == ToolStatus::Ok);
}
TEST_CASE("GeoCalc single-edge caliper: asking for the second edge or the midpoint says the caliper is in single-edge mode") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    ResultTable table;
    table.setImage("图1", "image", vBarImg(80.0, 119.0));
    table.setImage("图2", "image", vBarImg(85.0, 124.0));
    runCaliper(registry, table, "卡尺1", "图1", 100.0, 100.0, 0.0, "pos");   // 20261111 ZJH 单边模式：只有第一边
    runCaliper(registry, table, "卡尺2", "图2", 150.0, 100.0, 0.0);         // 20261111 ZJH 边对模式（对照）
    ParamSet ps;
    ps.set("nodeA", QStringLiteral("卡尺1")); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QStringLiteral("卡尺2")); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("distance"));
    QString strErr;
    // 20261111 ZJH 第一边：单边模式的唯一一条边，照常量
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(std::isfinite(table.scalar("间距.value")[0].toDouble()));
    // 20261111 ZJH 第二边：明确说是单边模式、点名卡尺，不再说成没抓到边
    ps.set("edgeA", QStringLiteral("edge2"));
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(std::isnan(table.scalar("间距.value")[0].toDouble()));
    CHECK_FALSE(table.scalar("间距.ok")[0].toBool());
    INFO(strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("卡尺1")));
    CHECK(strErr.contains(QStringLiteral("单边模式")));
    CHECK(strErr.contains(QStringLiteral("没有第二边")));
    CHECK_FALSE(strErr.contains(QStringLiteral("没抓到边")));
    // 20261111 ZJH 两边中点同样
    ps.set("edgeA", QStringLiteral("mid"));
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(strErr.contains(QStringLiteral("单边模式")));
    // 20261111 ZJH 边对模式的卡尺取第二边不受影响
    ps.set("edgeA", QStringLiteral("edge1")); ps.set("edgeB", QStringLiteral("edge2"));
    REQUIRE(runGeo(registry, table, ps, &strErr) == ToolStatus::Ok);
    CHECK(std::isfinite(table.scalar("间距.value")[0].toDouble()));
}

// ============================================================================
// 20261111 ZJH 几何运算选毫米按「这一路相机的标定」换算（检测工位每台相机各一份标定，接口 v6）。
// 取法与「像素转物理」同一条：宿主按**节点自己的名字**问标定（RunContext::pCalibs->bindingOf），CalibSet 沿节点的 nodeA / nodeB 引用追到图像源——
// 两个输入来自同一台相机就用那台的；来自不同相机、这一路没标定、读盘没指明相机、一路校正一路没有，一律在 binding.strWhy 里给出人话原因，工具原样报 ConfigError。
// 夹具照 TestCalibPerCamera：真实的 CalibSet + 真实注册表的参数规格（引用解析要它）
// ============================================================================
namespace {
// 20261111 ZJH 造一个流程节点
FlowNode geoNode(const QString& strName, const QString& strType, const QVariantMap& mapParams = {}) {
    FlowNode n;   // 20261111 ZJH 节点
    n.strName = strName;   // 20261111 ZJH 节点名
    n.strType = strType;   // 20261111 ZJH 算子类型
    for (auto it = mapParams.constBegin(); it != mapParams.constEnd(); ++it) n.params.set(it.key(), it.value());   // 20261111 ZJH 逐个参数
    return n;   // 20261111 ZJH 交回
}
// 20261111 ZJH 两台相机（cam1 主、cam2）的检测流程：每路两个卡尺 + 一个几何运算；另有跨相机的、经几何校正的、以及「几何运算出线 → 像素转物理」的对照链
Flow geoTwoCamFlow() {
    Flow f;   // 20261111 ZJH 流程
    f.nodes << geoNode(QStringLiteral("srcA"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam1"}});
    f.nodes << geoNode(QStringLiteral("srcB"), QStringLiteral("ImageSource"), {{"source", "camera"}, {"camera", "cam2"}});
    f.nodes << geoNode(QStringLiteral("calA"), QStringLiteral("Caliper"), {{"imageFrom", "srcA.image"}});
    f.nodes << geoNode(QStringLiteral("calA2"), QStringLiteral("Caliper"), {{"imageFrom", "srcA.image"}});
    f.nodes << geoNode(QStringLiteral("calB"), QStringLiteral("Caliper"), {{"imageFrom", "srcB.image"}});
    f.nodes << geoNode(QStringLiteral("calB2"), QStringLiteral("Caliper"), {{"imageFrom", "srcB.image"}});
    f.nodes << geoNode(QStringLiteral("geoA"), QStringLiteral("GeoCalc"), {{"nodeA", "calA"}, {"nodeB", "calA2"}});     // 20261111 ZJH 两个输入都在第 1 路
    f.nodes << geoNode(QStringLiteral("geoB"), QStringLiteral("GeoCalc"), {{"nodeA", "calB"}, {"nodeB", "calB2"}});     // 20261111 ZJH 两个输入都在第 2 路
    f.nodes << geoNode(QStringLiteral("geoMix"), QStringLiteral("GeoCalc"), {{"nodeA", "calA"}, {"nodeB", "calB"}});    // 20261111 ZJH 一个在第 1 路、一个在第 2 路
    f.nodes << geoNode(QStringLiteral("lineB"), QStringLiteral("GeoCalc"), {{"nodeA", "calB"}, {"nodeB", "calB2"}});    // 20261111 ZJH 对照链：第 2 路两点构线（像素档）
    f.nodes << geoNode(QStringLiteral("physB"), QStringLiteral("PixelToPhysical"), {{"nodeA", "lineB"}});               // 20261111 ZJH 对照链：再接像素转物理
    f.nodes << geoNode(QStringLiteral("rect"), QStringLiteral("Rectify"), {{"mode", "calib"}, {"imageFrom", "srcB.image"}});   // 20261111 ZJH 第 2 路按标定校正
    f.nodes << geoNode(QStringLiteral("calR"), QStringLiteral("Caliper"), {{"imageFrom", "rect.image"}});
    f.nodes << geoNode(QStringLiteral("calR2"), QStringLiteral("Caliper"), {{"imageFrom", "rect.image"}});
    f.nodes << geoNode(QStringLiteral("geoR"), QStringLiteral("GeoCalc"), {{"nodeA", "calR"}, {"nodeB", "calR2"}});     // 20261111 ZJH 量在校正图上
    return f;   // 20261111 ZJH 交回
}
// 20261111 ZJH 一份比例标定表
std::shared_ptr<const CalibTable> geoScaleTable(double dMmPerPx) {
    auto p = std::make_shared<CalibTable>();   // 20261111 ZJH 表
    QString strErr;   // 20261111 ZJH 失败原因
    REQUIRE_MESSAGE(p->setScale(dMmPerPx, &strErr), strErr.toStdString());
    return p;   // 20261111 ZJH 交回
}
// 20261111 ZJH 装一份标定集：cam1 0.01 mm/px、cam2 0.02 mm/px（bCam2 假 = cam2 没标定）；nCameras = 工位相机数
CalibSet geoCalibSet(const ToolRegistry& registry, bool bCam2 = true, int nCameras = 2) {
    QMap<QString, std::shared_ptr<const CalibTable>> mapTables;   // 20261111 ZJH 相机键 → 表（主相机键为空）
    mapTables.insert(QString(), geoScaleTable(0.01));
    if (bCam2) mapTables.insert(QStringLiteral("cam2"), geoScaleTable(0.02));
    CalibSet set;   // 20261111 ZJH 标定集
    set.assemble(geoTwoCamFlow(), QStringLiteral("cam1"), nCameras, mapTables, paramSpecsOf(registry));
    return set;   // 20261111 ZJH 交回（拷贝：表共享、来源快照共享）
}
// 20261111 ZJH 按「宿主给了按节点问标定的口子」跑一个几何运算节点（pCalib 模拟老接口里的「工位那一份」，故意给第一路的，让「按工位那一份算」暴露出来）。
// strNode = 流程里的节点名（绑定按它查）；两个输入各是一个点
ToolStatus runGeoByRoute(ToolRegistry& registry, const CalibSet& set, ResultTable& table, const QString& strNode, const char* szNodeA, const char* szNodeB,
                         const char* szUnit, QString* pErr) {
    std::unique_ptr<ITool> pGeo = registry.create(QStringLiteral("GeoCalc"));   // 20261111 ZJH 新建几何运算
    REQUIRE(pGeo);
    ParamSet ps;   // 20261111 ZJH 参数
    ps.set("nodeA", QString::fromUtf8(szNodeA)); ps.set("kindA", QStringLiteral("point"));
    ps.set("nodeB", QString::fromUtf8(szNodeB)); ps.set("kindB", QStringLiteral("point"));
    ps.set("measure", QStringLiteral("distance")); ps.set("unit", QString::fromUtf8(szUnit));
    QString strApply;   // 20261111 ZJH 应用参数的失败原因
    REQUIRE_MESSAGE(pGeo->applyParams(ps, &strApply), strApply.toStdString());
    RunContext rc; rc.pTable = &table;
    rc.pCalib = set.primary();   // 20261111 ZJH 工位那一份（主相机）
    rc.pCalibs = &set;           // 20261111 ZJH 按节点问
    ToolContext ctx(rc); ctx.strNode = strNode;
    const ToolStatus st = pGeo->run(ctx);   // 20261111 ZJH 跑
    *pErr = ctx.strError;
    return st;
}
// 20261111 ZJH 给两个上游点写结果：第一个 (0,0)、第二个 (0,100)，相距 100 px
void putTwoPoints(ResultTable& t, const char* szFirst, const char* szSecond) {
    putCircle(t, szFirst, 0.0, 0.0, 0.0);
    putCircle(t, szSecond, 0.0, 100.0, 0.0);
}
}
TEST_CASE("GeoCalc unit mm per route: both inputs on camera 2 use camera 2's calibration (0.02 mm/px), not the station's first one; same value as 'GeoCalc px line -> PixelToPhysical' on that route") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibSet set = geoCalibSet(registry);
    QString strErr;
    // 20261111 ZJH 第 2 路：100 px × 0.02 = 2.0 mm（按第 1 路的 0.01 会得 1.0 mm）
    ResultTable tB;
    putTwoPoints(tB, "calB", "calB2");
    REQUIRE_MESSAGE(runGeoByRoute(registry, set, tB, QStringLiteral("geoB"), "calB", "calB2", "mm", &strErr) == ToolStatus::Ok, strErr.toStdString());
    const double dRoute2 = tB.scalar("geoB.value")[0].toDouble();   // 20261111 ZJH 第 2 路毫米值
    CHECK(std::abs(dRoute2 - 2.0) < 1e-9);
    CHECK(checkItemsFromList(tB.scalar("geoB.items"))[0].strUnit == "mm");
    // 20261111 ZJH 第 1 路：100 px × 0.01 = 1.0 mm
    ResultTable tA;
    putTwoPoints(tA, "calA", "calA2");
    REQUIRE_MESSAGE(runGeoByRoute(registry, set, tA, QStringLiteral("geoA"), "calA", "calA2", "mm", &strErr) == ToolStatus::Ok, strErr.toStdString());
    CHECK(std::abs(tA.scalar("geoA.value")[0].toDouble() - 1.0) < 1e-9);
    // 20261111 ZJH 对照路径：同一路上几何运算出像素线（两点构线）→ 像素转物理（twoPoints，mm），同一组点数值一致
    ResultTable tC;
    putTwoPoints(tC, "calB", "calB2");
    ParamSet psL;   // 20261111 ZJH 构线参数
    psL.set("nodeA", QStringLiteral("calB")); psL.set("kindA", QStringLiteral("point"));
    psL.set("nodeB", QStringLiteral("calB2")); psL.set("kindB", QStringLiteral("point"));
    psL.set("measure", QStringLiteral("lineThrough"));
    std::unique_ptr<ITool> pLine = registry.create(QStringLiteral("GeoCalc"));
    REQUIRE(pLine);
    REQUIRE_MESSAGE(pLine->applyParams(psL, &strErr), strErr.toStdString());
    RunContext rcL; rcL.pTable = &tC; rcL.pCalib = set.primary(); rcL.pCalibs = &set;
    ToolContext ctxL(rcL); ctxL.strNode = QStringLiteral("lineB");
    REQUIRE(pLine->run(ctxL) == ToolStatus::Ok);
    std::unique_ptr<ITool> pPhys = registry.create(QStringLiteral("PixelToPhysical"));
    REQUIRE(pPhys);
    ParamSet psP;   // 20261111 ZJH 像素转物理参数
    psP.set("kind", QStringLiteral("twoPoints")); psP.set("nodeA", QStringLiteral("lineB")); psP.set("unit", QStringLiteral("mm"));
    REQUIRE_MESSAGE(pPhys->applyParams(psP, &strErr), strErr.toStdString());
    RunContext rcP; rcP.pTable = &tC; rcP.pCalib = set.primary(); rcP.pCalibs = &set;
    ToolContext ctxP(rcP); ctxP.strNode = QStringLiteral("physB");
    REQUIRE(pPhys->run(ctxP) == ToolStatus::Ok);
    const double dViaPhys = tC.scalar("physB.value")[0].toDouble();   // 20261111 ZJH 经像素转物理的毫米值
    INFO("direct " << dRoute2 << " via PixelToPhysical " << dViaPhys);
    CHECK(std::abs(dRoute2 - dViaPhys) < 1e-9);
}
TEST_CASE("GeoCalc unit mm per route: a route without calibration is a ConfigError carrying the host's reason, never the first route's calibration and never pixels; px output is unaffected") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibSet set = geoCalibSet(registry, false);   // 20261111 ZJH cam2 没标定、cam1 标了
    const QString strWhy = set.bindingOf(QStringLiteral("geoB")).strWhy;   // 20261111 ZJH 宿主给的原因
    REQUIRE_FALSE(strWhy.isEmpty());                      // 20261111 ZJH 夹具必须真的让这一路不可换算
    REQUIRE(set.bindingOf(QStringLiteral("geoB")).pCalib == nullptr);
    QString strErr;
    ResultTable tB;
    putTwoPoints(tB, "calB", "calB2");
    CHECK(runGeoByRoute(registry, set, tB, QStringLiteral("geoB"), "calB", "calB2", "mm", &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(strWhy));                                      // 20261111 ZJH 原因原样交出
    CHECK(strErr.contains(QStringLiteral("相机 cam2")));                  // 20261111 ZJH 点名是哪台相机
    CHECK(std::isnan(tB.scalar("geoB.value")[0].toDouble()));            // 20261111 ZJH 不写 1.0（借第 1 路）也不写 100（退回像素）
    CHECK_FALSE(tB.scalar("geoB.ok")[0].toBool());
    // 20261111 ZJH 像素档不看标定：同一个没标定的节点选 px 照常出 100 px
    ResultTable tP;
    putTwoPoints(tP, "calB", "calB2");
    REQUIRE(runGeoByRoute(registry, set, tP, QStringLiteral("geoB"), "calB", "calB2", "px", &strErr) == ToolStatus::Ok);
    CHECK(std::abs(tP.scalar("geoB.value")[0].toDouble() - 100.0) < 1e-9);
    // 20261111 ZJH 有标定的第 1 路不受影响
    ResultTable tA;
    putTwoPoints(tA, "calA", "calA2");
    REQUIRE(runGeoByRoute(registry, set, tA, QStringLiteral("geoA"), "calA", "calA2", "mm", &strErr) == ToolStatus::Ok);
    CHECK(std::abs(tA.scalar("geoA.value")[0].toDouble() - 1.0) < 1e-9);
}
TEST_CASE("GeoCalc unit mm per route: input A on camera 1 and input B on camera 2 (different calibrations) is a ConfigError, the two pixel frames are never mixed into one world") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibSet set = geoCalibSet(registry);
    REQUIRE(set.bindingOf(QStringLiteral("geoMix")).pCalib == nullptr);   // 20261111 ZJH 宿主对跨相机的节点不给标定（标定文件里没有「同一世界坐标系」的信息）
    QString strErr;
    ResultTable t;
    putTwoPoints(t, "calA", "calB");
    CHECK(runGeoByRoute(registry, set, t, QStringLiteral("geoMix"), "calA", "calB", "mm", &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("先各自换算成毫米再合并")));
    CHECK(strErr.contains(QStringLiteral("cam1")));
    CHECK(strErr.contains(QStringLiteral("cam2")));
    CHECK(std::isnan(t.scalar("geoMix.value")[0].toDouble()));
    // 20261111 ZJH 同一个节点选像素档照常量（跨相机的像素距离没有换算问题）
    ResultTable tP;
    putTwoPoints(tP, "calA", "calB");
    CHECK(runGeoByRoute(registry, set, tP, QStringLiteral("geoMix"), "calA", "calB", "px", &strErr) == ToolStatus::Ok);
}
TEST_CASE("GeoCalc unit mm per route: inputs measured on a calibration-rectified image convert with the rectify node's pixel size, not the camera's calibration (same rule as PixelToPhysical)") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    const CalibSet set = geoCalibSet(registry);
    REQUIRE(set.bindingOf(QStringLiteral("geoR")).strRectifyNode == QStringLiteral("rect"));
    QString strErr;
    ResultTable t;
    putTwoPoints(t, "calR", "calR2");
    t.setScalar(QStringLiteral("rect"), QStringLiteral("pixelSize"), {0.25});   // 20261111 ZJH 校正图每像素 0.25 mm（cam2 标定的名义比例 0.02，故意不同）
    t.setScalar(QStringLiteral("rect"), QStringLiteral("originRow"), {40.0});
    t.setScalar(QStringLiteral("rect"), QStringLiteral("originCol"), {60.0});
    REQUIRE_MESSAGE(runGeoByRoute(registry, set, t, QStringLiteral("geoR"), "calR", "calR2", "mm", &strErr) == ToolStatus::Ok, strErr.toStdString());
    CHECK(std::abs(t.scalar("geoR.value")[0].toDouble() - 25.0) < 1e-9);   // 20261111 ZJH 100 校正像素 × 0.25
    // 20261111 ZJH 校正节点这一轮没出校正图（像素尺寸 NaN）：ConfigError 点名校正节点，不退回原图标定
    ResultTable tBad;
    putTwoPoints(tBad, "calR", "calR2");
    tBad.setScalar(QStringLiteral("rect"), QStringLiteral("pixelSize"), {std::numeric_limits<double>::quiet_NaN()});
    CHECK(runGeoByRoute(registry, set, tBad, QStringLiteral("geoR"), "calR", "calR2", "mm", &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("rect")));
    CHECK(std::isnan(tBad.scalar("geoR.value")[0].toDouble()));
}
TEST_CASE("GeoCalc unit mm per route: single-camera station keeps the old behaviour (the only calibration, old sentence without one); a stale mapping layer says why instead of 'not calibrated'") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pKeep = loadGeoCalc(registry);
    REQUIRE(pKeep);
    QString strErr;
    // 20261111 ZJH 单相机工位（相机数 1）：所有节点都用主相机那一份——即便节点追到 cam2 的图像源
    const CalibSet single = geoCalibSet(registry, true, 1);
    ResultTable tB;
    putTwoPoints(tB, "calB", "calB2");
    REQUIRE(runGeoByRoute(registry, single, tB, QStringLiteral("geoB"), "calB", "calB2", "mm", &strErr) == ToolStatus::Ok);
    CHECK(std::abs(tB.scalar("geoB.value")[0].toDouble() - 1.0) < 1e-9);
    // 20261111 ZJH 单相机工位没标定：不说「这一路」，仍是工具自己的老句子
    QMap<QString, std::shared_ptr<const CalibTable>> mapNone;   // 20261111 ZJH 一份表都没有
    CalibSet none;
    none.assemble(geoTwoCamFlow(), QStringLiteral("cam1"), 1, mapNone, paramSpecsOf(registry));
    ResultTable tN;
    putTwoPoints(tN, "calA", "calA2");
    CHECK(runGeoByRoute(registry, none, tN, QStringLiteral("geoA"), "calA", "calA2", "mm", &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("工位未标定，无法按毫米输出")));
    // 20261111 ZJH 映射层是按旧内参去畸变后做的、内参又重做过：与「像素转物理」同一口径，说「内参变了，映射要重做」，不笼统说没标定
    CalibTable stale = distortedCalibForGeo();   // 20261111 ZJH 内参层（κ = −1000）
    REQUIRE_MESSAGE(stale.setScaleXY(0.2775, 0.2775, &strErr, true), strErr.toStdString());   // 20261111 ZJH 叠用的映射层
    CalibPlateData plate2;   // 20261111 ZJH 内参重做（κ 换了）：映射过期
    plate2.strCameraType = QStringLiteral("area_scan_division");
    plate2.vecCamPar = {0.008, -2000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate2.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate2.nImageWidth = 652;
    plate2.nImageHeight = 494;
    REQUIRE_MESSAGE(stale.setPlate(plate2, &strErr), strErr.toStdString());
    REQUIRE_FALSE(stale.unusableReason().isEmpty());   // 20261111 ZJH 夹具必须真的过期
    ResultTable tS;
    putTwoPoints(tS, "点A", "点B");
    CHECK(runGeoCalib(registry, tS, pointPointParams("mm"), &stale, &strErr) == ToolStatus::ConfigError);
    CHECK(strErr.contains(QStringLiteral("内参变了，映射要重做")));
    CHECK(std::isnan(tS.scalar("间距.value")[0].toDouble()));
}
