// 20260927 ZJH ④（用户 09-27「跳过状态必须纳入审计」）：应用流程的逐项差异。
// 原先 replaceFlow 只审计「N 节点 / M 边」，停用 / 启用、带参新增的条件节点、改名同步改写的引用都看不出来
#include <doctest/doctest.h>
#include "FlowDiff.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
using namespace quartz::vision;
namespace {
ToolRegistry& reg() {
    static ToolRegistry s;
    static bool b = false;
    if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s); b = true; }
    return s;
}
// 20260927 ZJH 图像源 → 卡尺 → 判定 的小流程
Flow base() {
    Flow f;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    FlowNode jd;  jd.strName = QStringLiteral("判定");  jd.strType = QStringLiteral("Judge");
    f.nodes = {src, cal, jd};
    f.edges = {{QStringLiteral("图像源"), QStringLiteral("卡尺")}, {QStringLiteral("卡尺"), QStringLiteral("判定")}};
    return f;
}
}   // namespace

TEST_CASE("④ 流程审计差异：没变写「无变化」；缺省值写成显式键不算改动") {
    const Flow a = base();
    CHECK(flowAuditText(a, a, &reg()) == QStringLiteral("无变化"));
    // 缺省值变成显式键（改名同步 / 画布新建都会这么写）：有效值没变，不许刷出假条目
    Flow b = a;
    const QVector<quartz::abi::ParamSpec> specs = reg().paramSpecs(QStringLiteral("Caliper"));
    REQUIRE_FALSE(specs.isEmpty());
    b.node(QStringLiteral("卡尺"))->params.set(specs.first().strKey, specs.first().varDefault);
    CHECK(flowAuditText(a, b, &reg()) == QStringLiteral("无变化"));
}

TEST_CASE("④ 流程审计差异：停用 / 启用、新增带类型、删除、改参带值、连线增删与顺序") {
    const Flow a = base();
    Flow b = a;
    b.node(QStringLiteral("卡尺"))->bEnabled = false;                                    // 停用
    FlowNode extra; extra.strName = QStringLiteral("条件1"); extra.strType = QStringLiteral("Judge");
    b.nodes.push_back(extra);                                                            // 新增（带类型）
    b.edges.push_back({QStringLiteral("图像源"), QStringLiteral("条件1")});              // 连线 +
    b.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));   // 改参（带值）
    const QString s = flowAuditText(a, b, &reg());
    CHECK(s.contains(QStringLiteral("停用「卡尺」")));
    CHECK(s.contains(QStringLiteral("新增「条件1」（Judge）")));
    CHECK(s.contains(QStringLiteral("连线 +图像源→条件1")));
    CHECK(s.contains(QStringLiteral("「判定」改参 useNodes （空）→卡尺")));
    // 反过来：启用、删除、连线 −
    const QString r = flowAuditText(b, a, &reg());
    CHECK(r.contains(QStringLiteral("启用「卡尺」")));
    CHECK(r.contains(QStringLiteral("删除「条件1」")));
    CHECK(r.contains(QStringLiteral("连线 −图像源→条件1")));
    // 20260928 ZJH ④ 复查 R1（终审 #8）：新增的节点若一加进来就是停用的，审计要写明——否则事后看不出它从没跑过
    Flow withOff = a;
    FlowNode off; off.strName = QStringLiteral("备用"); off.strType = QStringLiteral("Judge"); off.bEnabled = false;
    withOff.nodes.push_back(off);
    CHECK(flowAuditText(a, withOff, &reg()).contains(QStringLiteral("新增「备用」（Judge，停用）")));
    // 同一批边、顺序不同：首前驱可能变了，单独记一条
    Flow c = a;
    std::swap(c.edges[0], c.edges[1]);
    CHECK(flowAuditText(a, c, &reg()) == QStringLiteral("连线顺序调整"));
}

TEST_CASE("④ 流程审计差异：条目太多只列前 20 项并报剩余个数；长值截断") {
    Flow a;
    Flow b;
    for (int i = 0; i < 25; ++i) {
        FlowNode n; n.strName = QStringLiteral("节点%1").arg(i); n.strType = QStringLiteral("Caliper");
        b.nodes.push_back(n);
    }
    const QString s = flowAuditText(a, b, &reg());
    CHECK(s.contains(QStringLiteral("…等 5 项")));
    CHECK(s.count(QStringLiteral("新增「")) == 20);
    // 长值截断：一段 60 字的值只显示 40 字（含省略号）
    Flow c = base();
    Flow d = c;
    d.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QString(60, QLatin1Char('x')));
    const QString t = flowAuditText(c, d, &reg());
    CHECK(t.contains(QString(39, QLatin1Char('x')) + QStringLiteral("…")));
    CHECK_FALSE(t.contains(QString(40, QLatin1Char('x'))));
}
