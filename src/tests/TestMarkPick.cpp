// 20261109 ZJH 对位 Mark 工具链（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md §3.2）：「Mark 取数」节点——
// 手工构造上游结果表（不吃图），判据是精确数字：按点取 row / col（卡尺取边对中点、线取两端中点）、按坐标 X / Y 各取一个字段、
// 角度四种来源（不要 / 匹配角度取反 / 顶点朝向不取反 / 两点连线）、取不到点名是哪个工具、上游没找到不拿残留值、load(save()) 恒等
#include <doctest/doctest.h>
#include "NodeRefs.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <cmath>
#include <limits>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20261109 ZJH 从插件目录装出取数工具
std::unique_ptr<ITool> loadMarkPick(ToolRegistry& registry) {
    PluginHost host;   // 20261109 ZJH 插件宿主
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("MarkPick"));
}

// 20261109 ZJH 写一个标量（单值）
void put(ResultTable& t, const char* szNode, const char* szField, const QVariant& v) {
    t.setScalar(QString::fromUtf8(szNode), QString::fromUtf8(szField), {v});
}

// 20261109 ZJH 跑一次：参数套上、跑完交回状态
ToolStatus runWith(ITool& tool, ToolContext& ctx, const ParamSet& ps) {
    QString strErr;   // 20261109 ZJH 参数校验的原因
    REQUIRE(tool.applyParams(ps, &strErr));
    return tool.run(ctx);
}

// 20261109 ZJH 取一个输出（「取数.字段」的第一个值）
double out(const ResultTable& t, const char* szField) {
    const QVariantList lst = t.scalar(QStringLiteral("取数.") + QString::fromUtf8(szField));
    return lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble();
}

}   // namespace

TEST_CASE("Mark 取数: 按点取上游 row / col，角度来源四种（不要 = 0、匹配 / 找线 / 找矩形逆时针取反、顶点朝向原样、两点连线），出对位口径") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadMarkPick(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == QStringLiteral("MarkPick"));
    ResultTable table;
    put(table, "Mark", "row", 200.0);  put(table, "Mark", "col", 300.0);  put(table, "Mark", "angle", 10.0);  put(table, "Mark", "found", true);
    put(table, "找圆1", "row", 120.5); put(table, "找圆1", "col", 80.25); put(table, "找圆1", "ok", true);
    put(table, "找线1", "phi", 30.0);
    // 20261109 ZJH 评审重要 4：找线的两端（起点 → 终点）——逆时针 30° 的有向线；角度按端点算
    put(table, "找线1", "row1", 0.0); put(table, "找线1", "col1", 0.0); put(table, "找线1", "row2", -50.0); put(table, "找线1", "col2", 86.6025403784);
    // 20261109 ZJH 近竖直的边：phi 折进了 [-90, 90]（报 89.9），端点是往下走的（顺时针 90.1°）——按端点不整跳 180°
    put(table, "竖线", "phi", 89.9);
    put(table, "竖线", "row1", 0.0); put(table, "竖线", "col1", 0.0); put(table, "竖线", "row2", 100.0); put(table, "竖线", "col2", -0.1745);
    put(table, "Mark", "score", 0.93);
    put(table, "大角", "row", 1.0); put(table, "大角", "col", 1.0); put(table, "大角", "angle", -190.0);   // 20261109 ZJH 匹配角度范围放到 ±360 时会出这种
    put(table, "顶点1", "row", 50.0);  put(table, "顶点1", "col", 60.0);  put(table, "顶点1", "dir", 15.0);
    put(table, "孔A", "row", 100.0);   put(table, "孔A", "col", 100.0);
    put(table, "孔B", "row", 150.0);   put(table, "孔B", "col", 150.0);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("取数");

    ParamSet ps;
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("找圆1"));
    // 20261109 ZJH 不要角度：点照取、角度 0
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "x") == doctest::Approx(80.25));
    CHECK(out(table, "y") == doctest::Approx(120.5));
    CHECK(out(table, "col") == doctest::Approx(80.25));
    CHECK(out(table, "row") == doctest::Approx(120.5));
    CHECK(out(table, "angle") == doctest::Approx(0.0));
    CHECK(out(table, "score") == doctest::Approx(1.0));   // 20261109 ZJH 评审次要 9：找圆不出分数 = 1（找到了）
    CHECK(table.scalar(QStringLiteral("取数.found")).value(0).toBool());
    CHECK(table.scalar(QStringLiteral("取数.ok")).value(0).toBool());
    CHECK(overlaysFromList(table.scalar(QStringLiteral("取数.overlay"))).size() >= 2);   // 20261109 ZJH 十字（两笔）画在图上

    // 20261109 ZJH 匹配角度：HALCON 逆时针为正 → 对位库顺时针为正，取反
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("Mark.angle"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(-10.0));
    // 20261109 ZJH 拟合直线方向角（phi，逆时针）：取反
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("找线1.phi"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(-30.0));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("大角.angle"));   // 20261109 ZJH 取反是 190，折进 (-180, 180] 是 -170
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(-170.0));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("竖线.phi"));   // 20261109 ZJH 评审重要 4：不按折过的 phi（取反是 -89.9），按端点 90.1
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(90.1).epsilon(1e-3));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("找线1.phi"));
    // 20261109 ZJH 找顶点朝向（dir，已是顺时针）：原样
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("顶点1.dir"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(15.0));
    // 20261109 ZJH 分数照点的来源：点取 Mark 时是匹配分
    {
        ParamSet psScore;
        psScore.set(QStringLiteral("pointFrom"), QStringLiteral("Mark"));
        put(table, "Mark", "found", true);
        CHECK(runWith(*pTool, ctx, psScore) == ToolStatus::Ok);
        CHECK(out(table, "score") == doctest::Approx(0.93));
    }
    // 20261109 ZJH 两点连线（孔A → 孔B，行向下）：atan2(50, 50) = 45°，屏幕顺时针为正，不取反；与 angleFrom 二选一，连线优先
    ps.set(QStringLiteral("lineFrom"), QStringLiteral("孔A;孔B"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(45.0));
    // 20261109 ZJH 反过来连（B → A）：-135°，落在 (-180, 180]
    ps.set(QStringLiteral("lineFrom"), QStringLiteral("孔B;孔A"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "angle") == doctest::Approx(-135.0));
}

TEST_CASE("Mark 取数: 按坐标 X / Y 各取一个字段；卡尺取边对中点（只有边 1 取边 1）；线取两端中点") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadMarkPick(registry);
    REQUIRE(pTool);
    ResultTable table;
    put(table, "卡尺X", "edge1Row", 10.0);  put(table, "卡尺X", "edge1Col", 412.5);
    put(table, "卡尺X", "edge2Row", 30.0);  put(table, "卡尺X", "edge2Col", 437.5);
    put(table, "卡尺Y", "edge1Row", 233.0); put(table, "卡尺Y", "edge1Col", 7.0);
    put(table, "卡尺Y", "edge2Row", std::numeric_limits<double>::quiet_NaN()); put(table, "卡尺Y", "edge2Col", std::numeric_limits<double>::quiet_NaN());
    put(table, "卡尺Y", "count", 0);   // 20261109 ZJH 单边模式：边对数恒为 0（CaliperTool 只在边对模式写它），边 1 照样找到了
    put(table, "找线1", "row1", 0.0);  put(table, "找线1", "col1", 0.0);  put(table, "找线1", "row2", 40.0);  put(table, "找线1", "col2", 100.0);
    put(table, "找线1", "phi", -21.8);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("取数");

    ParamSet ps;
    // 20261109 ZJH 按坐标：X 取卡尺X 的边 1 列、Y 取卡尺Y 的边 1 行（同 VisionMaster「按坐标」）；pointFrom 写着也不用
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("找线1"));
    ps.set(QStringLiteral("xFrom"), QStringLiteral("卡尺X.edge1Col"));
    ps.set(QStringLiteral("yFrom"), QStringLiteral("卡尺Y.edge1Row"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "x") == doctest::Approx(412.5));
    CHECK(out(table, "y") == doctest::Approx(233.0));

    // 20261109 ZJH 按点取卡尺：边对中点 (20, 425)
    ps = ParamSet();
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("卡尺X"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "x") == doctest::Approx(425.0));
    CHECK(out(table, "y") == doctest::Approx(20.0));
    // 20261109 ZJH 只量到边 1（边 2 是 NaN）：取边 1
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("卡尺Y"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "x") == doctest::Approx(7.0));
    CHECK(out(table, "y") == doctest::Approx(233.0));
    // 20261109 ZJH 按点取一条线（拟合直线没有 row / col）：两端中点 (20, 50)
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("找线1"));
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::Ok);
    CHECK(out(table, "x") == doctest::Approx(50.0));
    CHECK(out(table, "y") == doctest::Approx(20.0));
}

TEST_CASE("Mark 取数: 取不到点名是哪个工具——没选来源配置错、节点不在 / 没跑输入错、没找到（found 假 / 个数 0 / 自己判 NG / NaN）失败且不拿残留值") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadMarkPick(registry);
    REQUIRE(pTool);
    ResultTable table;
    // 20261109 ZJH 匹配没找到：found 假，行列还留着上一次的数
    put(table, "Mark", "row", 200.0);  put(table, "Mark", "col", 300.0);  put(table, "Mark", "angle", 10.0);  put(table, "Mark", "found", false);
    put(table, "斑", "row", 1.0);      put(table, "斑", "col", 2.0);      put(table, "斑", "count", 0);
    put(table, "找圆1", "row", 5.0);   put(table, "找圆1", "col", 6.0);   put(table, "找圆1", "ok", false);
    put(table, "找圆2", "row", std::numeric_limits<double>::quiet_NaN()); put(table, "找圆2", "col", 3.0);
    put(table, "好圆", "row", 9.0);    put(table, "好圆", "col", 8.0);
    RunContext rc;
    rc.pTable = &table;
    ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("取数");

    ParamSet ps;
    // 20261109 ZJH 点从哪来都没选：配置错，说清要选
    CHECK(runWith(*pTool, ctx, ps) == ToolStatus::ConfigError);
    CHECK_FALSE(ctx.strError.isEmpty());
    CHECK(std::isnan(out(table, "x")));
    CHECK_FALSE(table.scalar(QStringLiteral("取数.found")).value(0).toBool());

    const auto fnFails = [&](const char* szPoint, const char* szAngle, ToolStatus eWant, const char* szNamed) {
        ParamSet p;
        p.set(QStringLiteral("pointFrom"), QString::fromUtf8(szPoint));
        if (szAngle) p.set(QStringLiteral("angleFrom"), QString::fromUtf8(szAngle));
        ctx.strError.clear();
        const ToolStatus e = runWith(*pTool, ctx, p);
        CHECK(e == eWant);
        INFO("原因：" << ctx.strError.toStdString());
        CHECK(ctx.strError.contains(QString::fromUtf8(szNamed)));   // 20261109 ZJH 点名那个工具
        CHECK(std::isnan(out(table, "x")));                          // 20261109 ZJH 不拿残留值
        CHECK_FALSE(table.scalar(QStringLiteral("取数.found")).value(0).toBool());
        CHECK_FALSE(table.scalar(QStringLiteral("取数.ok")).value(0).toBool());
    };
    fnFails("不存在", nullptr, ToolStatus::BadInput, "不存在");      // 20261109 ZJH 节点不在 / 没跑：接线错
    // 20261109 ZJH 评审次要 10：没找到是业务结果——回 NotFound（不是运行故障 Failed）
    fnFails("Mark", nullptr, ToolStatus::NotFound, "Mark");            // 20261109 ZJH 匹配没找到
    fnFails("斑", nullptr, ToolStatus::NotFound, "斑");                // 20261109 ZJH 一个斑都没有
    fnFails("找圆1", nullptr, ToolStatus::NotFound, "找圆1");          // 20261109 ZJH 自己判 NG
    fnFails("找圆2", nullptr, ToolStatus::NotFound, "找圆2");          // 20261109 ZJH 点是 NaN（没拟合出来）
    fnFails("好圆", "Mark.angle", ToolStatus::NotFound, "Mark");       // 20261109 ZJH 点好、角度来源没找到：一样失败、点名角度那个
    fnFails("好圆", "好圆.angle", ToolStatus::BadInput, "好圆");     // 20261109 ZJH 角度字段不在：接线错
}

TEST_CASE("Mark 取数: 参数往返 load(save()) 恒等；引用键都登记成连线（随方案、改名跟着改）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadMarkPick(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set(QStringLiteral("pointFrom"), QStringLiteral("交点1"));
    ps.set(QStringLiteral("xFrom"), QStringLiteral("卡尺X.edge1Col"));
    ps.set(QStringLiteral("yFrom"), QStringLiteral("卡尺Y.edge1Row"));
    ps.set(QStringLiteral("angleFrom"), QStringLiteral("找线1.phi"));
    ps.set(QStringLiteral("lineFrom"), QStringLiteral("孔A;孔B"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    std::unique_ptr<ITool> pTool2 = registry.create(QStringLiteral("MarkPick"));
    REQUIRE(pTool2);
    pTool2->load(o);
    QJsonObject o2;
    pTool2->save(o2);
    CHECK(o == o2);
    CHECK(o.value(QStringLiteral("lineFrom")).toString() == QStringLiteral("孔A;孔B"));
    // 20261109 ZJH 五个引用键都是连线键：配方合成时取方案那份（工具组合跟方案，用户 11-09 拍板）
    const QStringList lstConn = connectionKeysFor(QStringLiteral("MarkPick"));
    for (const char* szKey : {"pointFrom", "xFrom", "yFrom", "angleFrom", "lineFrom"}) {
        INFO(szKey);
        CHECK(lstConn.contains(QString::fromLatin1(szKey)));
    }
    // 20261109 ZJH 改名跟着改：「孔A」改成「左孔」
    NodeNameMap mapName;
    mapName.insert(QStringLiteral("孔A"), QStringLiteral("左孔"));
    mapName.insert(QStringLiteral("找线1"), QStringLiteral("上边"));
    ParamSet psRenamed = ps;
    rewriteNodeRefs(QStringLiteral("MarkPick"), psRenamed, mapName);
    CHECK(psRenamed.value(QStringLiteral("lineFrom")).toString() == QStringLiteral("左孔;孔B"));
    CHECK(psRenamed.value(QStringLiteral("angleFrom")).toString() == QStringLiteral("上边.phi"));
}
