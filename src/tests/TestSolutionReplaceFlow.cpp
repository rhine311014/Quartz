// 20260907 ZJH 方案拓扑替换：校验通过才替换并置脏、发 flowChanged；无效流程拒绝且原方案不变；未知工位拒绝
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
using namespace quartz::vision;
namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
Flow twoNodeFlow() {
    Flow f;
    FlowNode a; a.strName = QStringLiteral("模板"); a.strType = QStringLiteral("Template");
    FlowNode b; b.strName = QStringLiteral("模板 2"); b.strType = QStringLiteral("Template");
    f.nodes = {a, b};
    f.edges = {{QStringLiteral("模板"), QStringLiteral("模板 2")}};
    return f;
}
}
TEST_CASE("Solution::replaceFlow: 有效流程替换、置脏、回调带工位名") {
    Solution s = Solution::makeDefault();
    QStringList lstNotified;
    s.setFlowChanged([&lstNotified](const QString& strStation) { lstNotified << strStation; });
    QString strErr;
    REQUIRE(s.replaceFlow(QStringLiteral("工位1"), twoNodeFlow(), registry(), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(s.isDirty());
    REQUIRE(lstNotified.size() == 1);
    CHECK(lstNotified[0] == QStringLiteral("工位1"));
    REQUIRE(s.station(QStringLiteral("工位1")));
    CHECK(s.station(QStringLiteral("工位1"))->flow.nodes.size() == 2);
    CHECK(s.station(QStringLiteral("工位1"))->flow.edges.size() == 1);
}
TEST_CASE("Solution::replaceFlow: 成环/未登记类型/未知工位都拒绝且原方案不变") {
    Solution s = Solution::makeDefault();
    const qsizetype nBefore = s.station(QStringLiteral("工位1"))->flow.nodes.size();   // 20260929 ZJH 被拒前的节点数
    int nCalls = 0;
    s.setFlowChanged([&nCalls](const QString&) { ++nCalls; });
    Flow cyc = twoNodeFlow();
    cyc.edges.push_back({QStringLiteral("模板 2"), QStringLiteral("模板")});
    QString strErr;
    CHECK_FALSE(s.replaceFlow(QStringLiteral("工位1"), cyc, registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("环")));
    Flow bad = twoNodeFlow();
    bad.nodes[0].strType = QStringLiteral("NoSuchTool");
    CHECK_FALSE(s.replaceFlow(QStringLiteral("工位1"), bad, registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("未登记")));
    CHECK_FALSE(s.replaceFlow(QStringLiteral("不存在"), twoNodeFlow(), registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位")));
    CHECK(s.station(QStringLiteral("工位1"))->flow.nodes.size() == nBefore);
    CHECK_FALSE(s.isDirty());
    CHECK(nCalls == 0);
}
