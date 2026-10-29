// 20261011 ZJH Q2d-T9：群组（MERLIC「组合 / 取消组合」）——数据规则与草稿编辑（设计 docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md §4）。
//
// 群组只是显示与编辑的单位：放在 Flow.extra["groups"]，引擎、体检、主从指纹、试跑拓扑一概不看。要钉住的是：
//   · 凸性——组里任意两个工具之间的路不能经过组外工具（MERLIC「组合会丢连接就不让组」在有向无环图上的说法），否则收起来排不出上下；
//   · 不套组、成员存在、名字不与节点 / 别的群组撞；
//   · 改名 / 删节点时成员名跟着走（删到剩一个就解散），撤销回来群组也回来；
//   · 只改群组不算结构变（不停线重建），草稿同步走版面那条路（replaceLayout 把群组一并抄过去）。
#include <doctest/doctest.h>

#include "FlowCanvasModel.h"
#include "FlowCommands.h"
#include "FlowGroups.h"
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonArray>    // 20261029 ZJH 全仓审核 A2-15：手写群组项
#include <QJsonObject>   // 20261029 ZJH 全仓审核 A2-15：手写群组项
#include <QUndoStack>

using namespace quartz::vision;
using quartz::ui::FlowCanvasModel;

namespace {

ToolRegistry& groupReg() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
FlowNode gmk(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}
// 20261011 ZJH 源 → A → B → C → 判定；源 → X、源 → Y（X、Y 并排）
Flow groupFlow() {
    Flow f;
    f.nodes << gmk(QStringLiteral("源"), QStringLiteral("ImageSource")) << gmk(QStringLiteral("A"), QStringLiteral("Caliper"))
            << gmk(QStringLiteral("B"), QStringLiteral("Caliper")) << gmk(QStringLiteral("C"), QStringLiteral("Caliper"))
            << gmk(QStringLiteral("判定"), QStringLiteral("Judge")) << gmk(QStringLiteral("X"), QStringLiteral("Blob"))
            << gmk(QStringLiteral("Y"), QStringLiteral("Blob"));
    const auto fnLink = [&f](const char* a, const char* b) { f.edges << FlowEdge{QString::fromUtf8(a), QString::fromUtf8(b)}; };
    fnLink("源", "A");
    fnLink("A", "B");
    fnLink("B", "C");
    fnLink("C", "判定");
    fnLink("源", "X");
    fnLink("源", "Y");
    return f;
}
QStringList membersOf(const Flow& f, const QString& strGroup) {
    for (const FlowGroup& g : flowGroups(f)) {
        if (g.strName == strGroup) return g.lstMembers;
    }
    return {};
}

}   // namespace

TEST_CASE("Q2d-T9 能不能组：至少两个、都在、没进别的组；凸——两个成员之间的路不经过组外工具") {
    Flow f = groupFlow();
    QString strWhy;
    CHECK(canGroup(f, {QStringLiteral("A"), QStringLiteral("B")}, &strWhy));
    CHECK(canGroup(f, {QStringLiteral("X"), QStringLiteral("Y")}, &strWhy));   // 20261011 ZJH 并排的两个：之间没有路，可以组
    CHECK_FALSE(canGroup(f, {QStringLiteral("A")}, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK_FALSE(canGroup(f, {QStringLiteral("A"), QStringLiteral("没有")}, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("没有")));
    CHECK_FALSE(canGroup(f, {QStringLiteral("A"), QStringLiteral("C")}, &strWhy));   // 20261011 ZJH B 夹在中间（MERLIC 的 T2、T4 夹着 T3）
    CHECK(strWhy.contains(QStringLiteral("B")));
    CHECK(canGroup(f, {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}, &strWhy));   // 20261011 ZJH 把 B 也选上就行
    setFlowGroups(f, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("A"), QStringLiteral("B")}}});
    CHECK_FALSE(canGroup(f, {QStringLiteral("B"), QStringLiteral("C")}, &strWhy));   // 20261011 ZJH B 已在组里：不套组
    CHECK(strWhy.contains(QStringLiteral("组合")));
}

TEST_CASE("Q2d-T9 群组的读写：放在流程的 extra 里、往返不丢；名字不撞节点与别的群组；读入时修掉坏的") {
    Flow f = groupFlow();
    CHECK(nextGroupName(f) == QStringLiteral("组合"));
    setFlowGroups(f, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("X"), QStringLiteral("Y")}}});
    CHECK(f.extra.contains(QStringLiteral("groups")));
    CHECK(nextGroupName(f) == QStringLiteral("组合2"));
    Flow g;
    QString strErr;
    REQUIRE(g.fromJson(f.toJson(), &strErr));
    REQUIRE(flowGroups(g).size() == 1);
    CHECK(flowGroups(g).at(0).lstMembers == QStringList{QStringLiteral("X"), QStringLiteral("Y")});
    CHECK(groupOf(g, QStringLiteral("Y")) == QStringLiteral("组合"));
    CHECK(groupOf(g, QStringLiteral("A")).isEmpty());
    setFlowGroups(g, {});
    CHECK_FALSE(g.extra.contains(QStringLiteral("groups")));   // 20261011 ZJH 没有群组：不写键（老方案逐字节不变）
    // 20261011 ZJH 坏的：成员不在、剩一个、一个节点在两个组里
    setFlowGroups(f, {FlowGroup{QStringLiteral("甲"), {QStringLiteral("X"), QStringLiteral("没有")}},
                      FlowGroup{QStringLiteral("乙"), {QStringLiteral("A"), QStringLiteral("B")}},
                      FlowGroup{QStringLiteral("丙"), {QStringLiteral("B"), QStringLiteral("C")}}});
    CHECK(sanitizeGroups(f));
    const QVector<FlowGroup> vec = flowGroups(f);
    REQUIRE(vec.size() == 1);   // 20261011 ZJH 甲剩一个解散；丙的 B 已在乙里，剩 C 一个解散
    CHECK(vec.at(0).strName == QStringLiteral("乙"));
    CHECK_FALSE(sanitizeGroups(f));   // 20261011 ZJH 修好了：再修不变
}

TEST_CASE("Q2d-T9 成员名跟着节点走：改名换名、删节点去掉、剩一个解散") {
    Flow f = groupFlow();
    setFlowGroups(f, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}}});
    renameInGroups(f, QStringLiteral("B"), QStringLiteral("B2"));
    CHECK(membersOf(f, QStringLiteral("组合")) == QStringList{QStringLiteral("A"), QStringLiteral("B2"), QStringLiteral("C")});
    removeFromGroups(f, QStringLiteral("A"));
    CHECK(membersOf(f, QStringLiteral("组合")) == QStringList{QStringLiteral("B2"), QStringLiteral("C")});
    removeFromGroups(f, QStringLiteral("C"));
    CHECK(flowGroups(f).isEmpty());   // 20261011 ZJH 剩一个：解散
}

TEST_CASE("Q2d-T9 草稿：只改群组不算结构变；组合 / 取消一步可撤销；删节点撤销回来群组也回来；改名跟着走") {
    FlowCanvasModel m;
    m.load(groupFlow(), groupReg());
    m.pushCommand(new quartz::ui::SetGroupsCommand(m, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("X"), QStringLiteral("Y")}}},
                                                   QStringLiteral("组合")));
    CHECK(m.dirty());
    CHECK_FALSE(m.structureDirty());   // 20261011 ZJH 只改群组：不停线重建
    CHECK(groupOf(m.flow(), QStringLiteral("X")) == QStringLiteral("组合"));
    m.undoStack()->undo();
    CHECK(groupOf(m.flow(), QStringLiteral("X")).isEmpty());
    m.undoStack()->redo();
    CHECK(groupOf(m.flow(), QStringLiteral("X")) == QStringLiteral("组合"));
    m.pushCommand(new quartz::ui::RemoveNodeCommand(m, QStringLiteral("X")));   // 20261011 ZJH 删 X：组剩 Y 一个，解散
    CHECK(flowGroups(m.flow()).isEmpty());
    m.undoStack()->undo();
    CHECK(groupOf(m.flow(), QStringLiteral("X")) == QStringLiteral("组合"));   // 20261011 ZJH 撤销：节点与群组都回来
    CHECK(groupOf(m.flow(), QStringLiteral("Y")) == QStringLiteral("组合"));
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("Y"), QStringLiteral("Y2"), &strErr));
    CHECK(groupOf(m.flow(), QStringLiteral("Y2")) == QStringLiteral("组合"));
    CHECK_FALSE(m.renameNode(QStringLiteral("Y2"), QStringLiteral("组合"), &strErr));   // 20261011 ZJH 节点名不能撞群组名
}

TEST_CASE("Q2d-T9 方案：版面同步把群组一并抄过去（不走 replaceFlow、不重建）") {
    Solution sol;
    StationDef st;
    st.strName = QStringLiteral("工位1");
    st.flow = groupFlow();
    sol.stations.push_back(st);
    Flow draft = st.flow;
    setFlowGroups(draft, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("X"), QStringLiteral("Y")}}});
    QString strErr;
    REQUIRE(sol.replaceLayout(QStringLiteral("工位1"), draft, &strErr));
    CHECK(groupOf(sol.station(QStringLiteral("工位1"))->flow, QStringLiteral("X")) == QStringLiteral("组合"));
    CHECK(sol.isDirty());
}

TEST_CASE("Q2d-T10 凸按收起后的样子算：已有群组当一个点——两个各自凸的群组不能互为上下游（收起来成环）") {
    // 20261011 ZJH A → B、C → D，再无别的边：{A, D} 凸、{B, C} 单看也凸；可两组都收起来就是 G1 → G2（A → B）且 G2 → G1（C → D）
    Flow f;
    f.nodes << gmk(QStringLiteral("A"), QStringLiteral("Caliper")) << gmk(QStringLiteral("B"), QStringLiteral("Caliper"))
            << gmk(QStringLiteral("C"), QStringLiteral("Caliper")) << gmk(QStringLiteral("D"), QStringLiteral("Caliper"));
    f.edges << FlowEdge{QStringLiteral("A"), QStringLiteral("B")} << FlowEdge{QStringLiteral("C"), QStringLiteral("D")};
    REQUIRE(canGroup(f, {QStringLiteral("A"), QStringLiteral("D")}, nullptr));
    setFlowGroups(f, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("A"), QStringLiteral("D")}}});
    QString strWhy;
    CHECK_FALSE(canGroup(f, {QStringLiteral("B"), QStringLiteral("C")}, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("组合")));   // 20261011 ZJH 点名夹在中间的是那个群组
    // 20261011 ZJH 不相干的两个照样能组（收起后不成环）
    Flow g;
    g.nodes = f.nodes;
    g.edges << FlowEdge{QStringLiteral("A"), QStringLiteral("B")} << FlowEdge{QStringLiteral("B"), QStringLiteral("C")};
    setFlowGroups(g, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("A"), QStringLiteral("B")}}});
    CHECK(canGroup(g, {QStringLiteral("C"), QStringLiteral("D")}, nullptr));
}

// 20261029 ZJH 全仓审核 A2-15：群组项里本版本不认识的键（新版本按 ADR 0010 加的显示用键）在整份重写时原样保留——
// 读入时的修整（sanitizeGroups）、节点改名、删节点都会重写群组，原来只写回 name / members，其余键被抹掉
TEST_CASE("A2-15 groups keep the keys this version does not know when they are rewritten (sanitize, rename a member, remove a member)") {
    Flow f = groupFlow();   // 20261029 ZJH 源 → A → B → C → 判定
    QJsonObject oGroup;     // 20261029 ZJH 一个群组项：认得的 name / members，外加一个新版本的键
    oGroup.insert(QStringLiteral("name"), QStringLiteral("组合"));   // 20261029 ZJH 群组名
    oGroup.insert(QStringLiteral("members"), QJsonArray{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")});   // 20261029 ZJH 成员 A、B、C
    oGroup.insert(QStringLiteral("color"), QStringLiteral("#ff8800"));   // 20261029 ZJH 本版本不认识的键
    f.extra.insert(QLatin1String(kGroupsKey), QJsonArray{oGroup});   // 20261029 ZJH 群组写进流程的 extra（像从文件读进来的那样）
    CHECK_FALSE(sanitizeGroups(f));   // 20261029 ZJH 本来就好的：多一个不认识的键不算坏，不重写（修复前当成「改了」并把键抹掉）
    renameInGroups(f, QStringLiteral("B"), QStringLiteral("B2"));   // 20261029 ZJH 节点改名：成员跟着改
    removeFromGroups(f, QStringLiteral("A"));                         // 20261029 ZJH 删节点：从成员里去掉（还剩两个，不解散）
    const QJsonObject oAfter = f.extra.value(QLatin1String(kGroupsKey)).toArray().at(0).toObject();   // 20261029 ZJH 重写之后的那一项
    CHECK(oAfter.value(QStringLiteral("color")).toString() == QStringLiteral("#ff8800"));   // 20261029 ZJH 不认识的键还在
    CHECK(membersOf(f, QStringLiteral("组合")) == QStringList{QStringLiteral("B2"), QStringLiteral("C")});   // 20261029 ZJH 认得的照常改
}
