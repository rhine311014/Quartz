// 20261103 ZJH 退役算子的装载期迁移（用户 11-03 拍板「位置修正整个删掉」）：老方案里的位置修正摘掉、前后接上、提醒点名下游跟谁、谁的引用失效
#include <doctest/doctest.h>
#include "FlowGroups.h"
#include "NodeRefs.h"   // 20261103 ZJH baseProducerOf：下游现在跟谁的基准
#include "PluginHost.h"
#include "RecipeDoc.h"
#include "RetiredTools.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
using namespace quartz::vision;
namespace {
// 20261103 ZJH 装全部插件的注册表（进程内只装一次）
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
// 20261103 ZJH 往流程里加一个节点
void addNode(Flow& flow, const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    flow.nodes.push_back(n);
}
// 20261103 ZJH 加一条边（可带分支标记）
void addEdge(Flow& flow, const QString& strFrom, const QString& strTo, const QString& strBranch = QString()) { flow.edges.push_back(FlowEdge{strFrom, strTo, strBranch}); }
// 20261103 ZJH 用户截图那条：图像源 → 轮廓匹配 → 位置修正 → 卡尺 / 卡尺 2
Flow userFlow() {
    Flow flow;
    addNode(flow, QStringLiteral("图像源"), QStringLiteral("ImageSource"));
    addNode(flow, QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch"));
    addNode(flow, QStringLiteral("位置修正"), QStringLiteral("Fixture"));
    addNode(flow, QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    addNode(flow, QStringLiteral("卡尺 2"), QStringLiteral("Caliper"));
    addEdge(flow, QStringLiteral("图像源"), QStringLiteral("轮廓匹配"));
    addEdge(flow, QStringLiteral("轮廓匹配"), QStringLiteral("位置修正"));
    addEdge(flow, QStringLiteral("位置修正"), QStringLiteral("卡尺"));
    addEdge(flow, QStringLiteral("位置修正"), QStringLiteral("卡尺 2"));
    return flow;
}
}   // namespace

TEST_CASE("退役 11-03: 位置修正摘掉、后继接到它的首前驱上，下游改跟轮廓匹配，提醒点名") {
    Flow flow = userFlow();
    const QStringList lstNotes = retireFixtureNodes(flow, QStringLiteral("工位1"), &registry());
    CHECK(flow.node(QStringLiteral("位置修正")) == nullptr);                                   // ① 节点没了
    CHECK(flow.predecessors(QStringLiteral("卡尺")) == QStringList{QStringLiteral("轮廓匹配")});    // ② 后继接到首前驱上
    CHECK(flow.predecessors(QStringLiteral("卡尺 2")) == QStringList{QStringLiteral("轮廓匹配")});
    CHECK(flow.edges.size() == 3);                                                              // ③ 没有多余的边
    CHECK(baseProducerOf(flow, registry(), QStringLiteral("卡尺")) == QStringLiteral("轮廓匹配"));   // ④ 下游跟轮廓匹配的基准
    REQUIRE(lstNotes.size() == 1);
    INFO(lstNotes.first().toStdString());
    CHECK(lstNotes.first().contains(QStringLiteral("工位1")));
    CHECK(lstNotes.first().contains(QStringLiteral("「位置修正」")));
    CHECK(lstNotes.first().contains(QStringLiteral("「轮廓匹配」")));                              // ⑤ 点名下游跟谁
    // ⑥ 再做一遍：没有位置修正了，流程一个字不动、没有提醒
    const QVector<FlowEdge> vecBefore = flow.edges;
    CHECK(retireFixtureNodes(flow, QStringLiteral("工位1"), &registry()).isEmpty());
    CHECK(flow.edges.size() == vecBefore.size());
}

TEST_CASE("退役 11-03: 后继的首前驱先后不变——首前驱原来也连着它时不重复加边、挪到原位置") {
    // 20261103 ZJH 卡尺的前驱原来是 [位置修正, 斑点, 轮廓匹配]：位置修正排第一（基准从它来）。摘掉后应是 [轮廓匹配, 斑点]——
    // 轮廓匹配接替位置修正排第一（基准接力不变），原来排在后面的「轮廓匹配 → 卡尺」那条不再重复出现
    Flow flow;
    addNode(flow, QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch"));
    addNode(flow, QStringLiteral("位置修正"), QStringLiteral("Fixture"));
    addNode(flow, QStringLiteral("斑点"), QStringLiteral("Blob"));
    addNode(flow, QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    addEdge(flow, QStringLiteral("轮廓匹配"), QStringLiteral("位置修正"));
    addEdge(flow, QStringLiteral("位置修正"), QStringLiteral("卡尺"));
    addEdge(flow, QStringLiteral("斑点"), QStringLiteral("卡尺"));
    addEdge(flow, QStringLiteral("轮廓匹配"), QStringLiteral("卡尺"));
    retireFixtureNodes(flow, QStringLiteral("工位1"), &registry());
    CHECK(flow.predecessors(QStringLiteral("卡尺")) == QStringList{QStringLiteral("轮廓匹配"), QStringLiteral("斑点")});
    // 20261103 ZJH 反过来：首前驱那条排在前面——留它，替换不再加
    Flow flow2;
    addNode(flow2, QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch"));
    addNode(flow2, QStringLiteral("位置修正"), QStringLiteral("Fixture"));
    addNode(flow2, QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    addEdge(flow2, QStringLiteral("轮廓匹配"), QStringLiteral("卡尺"));
    addEdge(flow2, QStringLiteral("轮廓匹配"), QStringLiteral("位置修正"));
    addEdge(flow2, QStringLiteral("位置修正"), QStringLiteral("卡尺"));
    retireFixtureNodes(flow2, QStringLiteral("工位1"), &registry());
    CHECK(flow2.predecessors(QStringLiteral("卡尺")) == QStringList{QStringLiteral("轮廓匹配")});
    CHECK(flow2.edges.size() == 1);
}

TEST_CASE("退役 11-03: 挂在条件「默认」支上的位置修正——接过来的后继仍挂在默认支上；串着的两个都摘、群组成员去掉") {
    Flow flow;
    addNode(flow, QStringLiteral("条件"), QStringLiteral("Condition"));
    addNode(flow, QStringLiteral("位置修正"), QStringLiteral("Fixture"));
    addNode(flow, QStringLiteral("位置修正 2"), QStringLiteral("Fixture"));
    addNode(flow, QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    addNode(flow, QStringLiteral("斑点"), QStringLiteral("Blob"));
    addEdge(flow, QStringLiteral("条件"), QStringLiteral("位置修正"), QString::fromLatin1(kBranchElse));
    addEdge(flow, QStringLiteral("位置修正"), QStringLiteral("位置修正 2"));
    addEdge(flow, QStringLiteral("位置修正 2"), QStringLiteral("卡尺"));
    addEdge(flow, QStringLiteral("卡尺"), QStringLiteral("斑点"));
    setFlowGroups(flow, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("位置修正 2"), QStringLiteral("卡尺"), QStringLiteral("斑点")}, QJsonObject()}});
    const QStringList lstNotes = retireFixtureNodes(flow, QStringLiteral("工位1"), &registry());
    CHECK(lstNotes.size() == 2);
    REQUIRE(flow.edges.size() == 2);
    CHECK(flow.edges.at(0).strFrom == QStringLiteral("条件"));
    CHECK(flow.edges.at(0).strTo == QStringLiteral("卡尺"));
    CHECK(flow.edges.at(0).strBranch == QString::fromLatin1(kBranchElse));   // ① 仍在默认支
    const QVector<FlowGroup> vecGroups = flowGroups(flow);
    REQUIRE(vecGroups.size() == 1);
    CHECK(vecGroups.first().lstMembers == QStringList{QStringLiteral("卡尺"), QStringLiteral("斑点")});   // ② 群组成员去掉了它
}

TEST_CASE("退役 11-03: 读了位置修正输出的节点点名；上游没有匹配时说按图像坐标量；后面没有工具时说不影响") {
    // 20261103 ZJH 几何运算的元素 A 读位置修正：引用失效要点名
    Flow flow;
    addNode(flow, QStringLiteral("找圆"), QStringLiteral("FindCircle"));
    addNode(flow, QStringLiteral("位置修正"), QStringLiteral("Fixture"));
    addNode(flow, QStringLiteral("卡尺"), QStringLiteral("Caliper"));
    addNode(flow, QStringLiteral("几何运算"), QStringLiteral("GeoCalc"));
    flow.nodes.last().params.set(QStringLiteral("nodeA"), QStringLiteral("位置修正"));
    addEdge(flow, QStringLiteral("找圆"), QStringLiteral("位置修正"));
    addEdge(flow, QStringLiteral("位置修正"), QStringLiteral("卡尺"));
    addEdge(flow, QStringLiteral("位置修正"), QStringLiteral("几何运算"));
    const QStringList lstNotes = retireFixtureNodes(flow, QStringLiteral("工位1"), &registry());
    REQUIRE(lstNotes.size() == 1);
    INFO(lstNotes.first().toStdString());
    CHECK(lstNotes.first().contains(QStringLiteral("「几何运算」")));     // ① 点名读它输出的
    CHECK(lstNotes.first().contains(QStringLiteral("图像坐标")));       // ② 找圆不发基准：下游按图像坐标量
    // 20261103 ZJH 后面没有工具
    Flow flowTail;
    addNode(flowTail, QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch"));
    addNode(flowTail, QStringLiteral("位置修正"), QStringLiteral("Fixture"));
    addEdge(flowTail, QStringLiteral("轮廓匹配"), QStringLiteral("位置修正"));
    const QStringList lstTail = retireFixtureNodes(flowTail, QStringLiteral("工位1"), &registry());
    REQUIRE(lstTail.size() == 1);
    CHECK(lstTail.first().contains(QStringLiteral("不影响")));
    CHECK(flowTail.edges.isEmpty());
}

TEST_CASE("退役 11-03: 整份方案——摘了才置脏；装载入口交出提醒，读出来的方案里没有位置修正") {
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    StationDef st = Solution::makeInspectionStation(QStringLiteral("工位1"), {});
    st.flow = userFlow();
    sol.stations.push_back(st);
    sol.clearDirty();
    CHECK(retireToolNodes(&sol, &registry()).size() == 1);
    CHECK(sol.isDirty());   // ① 摘了：置脏
    Solution solClean = Solution::makeEmpty(QStringLiteral("新方案"));
    solClean.clearDirty();
    CHECK(retireToolNodes(&solClean, &registry()).isEmpty());
    CHECK_FALSE(solClean.isDirty());   // ② 没摘：不置脏
    // 20261103 ZJH 装载入口：老的整份方案写到临时文件再读
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_retired_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir));
    const QString strPath = strDir + QStringLiteral("/old.json");
    {
        Solution solFile = Solution::makeEmpty(QStringLiteral("老方案"));
        StationDef stFile = Solution::makeInspectionStation(QStringLiteral("工位1"), {});
        stFile.flow = userFlow();
        solFile.stations.push_back(stFile);
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(solFile.toJson()).toJson());
    }
    Solution solLoaded;
    QString strErr;
    QStringList lstWarn, lstRetired;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strDir + QStringLiteral("/flows"), registry(), &solLoaded, &strErr, &lstWarn, nullptr, nullptr, &lstRetired), strErr.toStdString());
    REQUIRE(solLoaded.stations.size() == 1);
    CHECK(solLoaded.stations.first().flow.node(QStringLiteral("位置修正")) == nullptr);   // ③ 读出来就没有
    CHECK(lstRetired.size() == 1);                                                       // ④ 提醒交给调用方
    CHECK(solLoaded.isDirty());                                                          // ⑤ 置脏：下次存盘写下去
    QDir(strDir).removeRecursively();
}
