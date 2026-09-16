// 20260914 ZJH M1-T7：画布草稿的撤销/重做命令——每条命令 do/undo 往返后模型 JSON **逐字相等**（含节点下标与边下标），
// 50 步随机编辑全部撤销回到起点、全部重做回到终点，load() 清栈。
// 为什么钉"逐字相等"而不是"集合相等"：Flow::predecessors 按 edges 出现顺序给前驱，双输入算子靠它分 A/B；
// 撤销把边追加到末尾而不是放回原位，A/B 就换了位，看着一切都在、跑出来全是错的
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "FlowCommands.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QUndoStack>
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
QByteArray snap(const FlowCanvasModel& m) { return QJsonDocument(m.flow().toJson()).toJson(QJsonDocument::Compact); }
// 三节点一条链 A→B→C，外加 A→C（让 B 的删除/还原牵扯到"边下标不在末尾"）
void buildChain(FlowCanvasModel& m, QString* pA, QString* pB, QString* pC) {
    m.load(Flow{}, registry());
    *pA = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    *pB = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 100, 0);
    *pC = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 200, 0);
    QString strErr;
    REQUIRE(m.connect(*pA, *pB, &strErr));
    REQUIRE(m.connect(*pB, *pC, &strErr));
    REQUIRE(m.connect(*pA, *pC, &strErr));
    m.undoStack()->clear();
}
}   // namespace

TEST_CASE("FlowCommands: 加节点 do/undo/redo 往返，重做得到同一个名字") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QByteArray before = snap(m);
    auto* pCmd = new AddNodeCommand(m, QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 10, 20);
    m.pushCommand(pCmd);
    CHECK(pCmd->nodeName() == "形状匹配");
    REQUIRE(m.flow().node(QStringLiteral("形状匹配")));
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    REQUIRE(m.flow().node(QStringLiteral("形状匹配")));
    CHECK(m.flow().node(QStringLiteral("形状匹配"))->dPosX == doctest::Approx(10));
    // 先做后记：画布已经 addNode 过，第一次 redo 不重做（节点数不翻倍）
    const QString strApplied = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0);
    m.pushCommand(new AddNodeCommand(m, QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0, strApplied));
    CHECK(m.flow().nodes.size() == 2);
    m.undoStack()->undo();
    CHECK(m.flow().nodes.size() == 1);
    m.undoStack()->redo();
    REQUIRE(m.flow().nodes.size() == 2);
    CHECK(m.flow().nodes[1].strName == strApplied);
}

TEST_CASE("FlowCommands: 删中间节点——撤销后节点与三条边都回到原来的下标") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new RemoveNodeCommand(m, b));
    CHECK(m.flow().nodes.size() == 2);
    CHECK(m.flow().edges.size() == 1);   // 只剩 A→C
    m.undoStack()->undo();
    CHECK(snap(m) == before);            // 节点回到下标 1，A→B 回到 0、B→C 回到 1、A→C 仍在 2
    REQUIRE(m.flow().edges.size() == 3);
    CHECK(m.flow().edges[0].strTo == b);
    CHECK(m.flow().edges[1].strFrom == b);
    m.undoStack()->redo();
    CHECK(m.flow().nodes.size() == 2);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
}

TEST_CASE("FlowCommands: 连线与断线——断掉下标 0 的边，撤销后它还在下标 0") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new DisconnectCommand(m, a, b));
    REQUIRE(m.flow().edges.size() == 2);
    CHECK(m.flow().edges[0].strFrom == b);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    // 连线：正常用法与先做后记
    m.pushCommand(new DisconnectCommand(m, a, c));
    m.pushCommand(new ConnectCommand(m, a, c));
    CHECK(m.flow().edges.size() == 3);
    m.undoStack()->undo();
    CHECK(m.flow().edges.size() == 2);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    QString strErr;
    REQUIRE(m.connect(c, a, &strErr) == false);   // 成环被拒：模型一字未改
    CHECK(snap(m) == before);
}

TEST_CASE("FlowCommands: 改名往返——边的端点跟着改回来；先做后记同样成立") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new RenameNodeCommand(m, b, QStringLiteral("匹配2")));
    CHECK(m.flow().node(QStringLiteral("匹配2")));
    CHECK(m.flow().edges[0].strTo == "匹配2");
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    QString strErr;
    REQUIRE(m.renameNode(b, QStringLiteral("匹配3"), &strErr));
    m.pushCommand(new RenameNodeCommand(m, b, QStringLiteral("匹配3"), true));
    CHECK(m.flow().node(QStringLiteral("匹配3")));
    m.undoStack()->undo();
    CHECK(snap(m) == before);
}

TEST_CASE("FlowCommands: 粘贴参数往返——撤销整份赋回，新带进来的键也被清掉") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("minScore"), 0.77);
    ps.set(QStringLiteral("brandNewKey"), 42);
    m.pushCommand(new SetParamsCommand(m, b, ps));
    CHECK(m.flow().node(b)->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.77));
    CHECK(m.flow().node(b)->params.contains(QStringLiteral("brandNewKey")));
    m.undoStack()->undo();
    CHECK_FALSE(m.flow().node(b)->params.contains(QStringLiteral("brandNewKey")));
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    CHECK(m.flow().node(b)->params.contains(QStringLiteral("brandNewKey")));
}

TEST_CASE("FlowCommands: 移动与自动布局往返") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray before = snap(m);
    m.pushCommand(new MoveNodeCommand(m, b, 100, 0, 300, 50));
    CHECK(m.flow().node(b)->dPosX == doctest::Approx(300));
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.pushCommand(new AutoLayoutCommand(m));
    CHECK(snap(m) != before);   // 三个节点本来摆在一条线上，自动布局会分层
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    // 先做后记的移动：画布拖完再记
    m.moveNode(b, 500, 500);
    const QByteArray moved = snap(m);
    m.pushCommand(new MoveNodeCommand(m, b, 100, 0, 500, 500, true));
    CHECK(snap(m) == moved);
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    CHECK(snap(m) == moved);
}

TEST_CASE("FlowCommands: 50 步混合编辑全部撤销回到起点、全部重做回到终点，load 清栈") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    const QByteArray start = snap(m);
    QStringList lstAdded;
    for (int i = 0; i < 50; ++i) {
        switch (i % 5) {
        case 0: { auto* p = new AddNodeCommand(m, QStringLiteral("ShapeMatch"), QStringLiteral("匹配"), i * 10.0, 0); m.pushCommand(p); lstAdded << p->nodeName(); break; }
        case 1: m.pushCommand(new MoveNodeCommand(m, lstAdded.last(), 0, 0, i * 3.0, i * 2.0)); break;
        case 2: m.pushCommand(new ConnectCommand(m, a, lstAdded.last())); break;
        case 3: m.pushCommand(new RenameNodeCommand(m, lstAdded.last(), lstAdded.last() + QStringLiteral("x"))); lstAdded.last() += QStringLiteral("x"); break;
        case 4: m.pushCommand(new RemoveNodeCommand(m, lstAdded.last())); break;
        }
    }
    CHECK(m.undoStack()->count() == 50);
    const QByteArray end = snap(m);
    while (m.undoStack()->canUndo()) m.undoStack()->undo();
    CHECK(snap(m) == start);
    while (m.undoStack()->canRedo()) m.undoStack()->redo();
    CHECK(snap(m) == end);
    m.load(Flow{}, registry());
    CHECK_FALSE(m.undoStack()->canUndo());
    CHECK(m.undoStack()->count() == 0);
}

TEST_CASE("FlowCommands: 模型的原位还原接口——重名拒绝、越界追加") {
    FlowCanvasModel m;
    QString a, b, c;
    buildChain(m, &a, &b, &c);
    FlowNode dup; dup.strName = a; dup.strType = QStringLiteral("Judge");
    CHECK_FALSE(m.restoreNode(dup, 0, {}));   // 名字已存在：拒绝，不产生两个同名节点
    CHECK(m.flow().nodes.size() == 3);
    FlowNode extra; extra.strName = QStringLiteral("尾巴"); extra.strType = QStringLiteral("Judge");
    CHECK(m.restoreNode(extra, 99, {}));      // 下标越界：追加到末尾
    CHECK(m.flow().nodes.last().strName == "尾巴");
    CHECK_FALSE(m.restoreEdge(FlowEdge{a, b}, 0));   // 已存在的边不重复放
    CHECK(m.flow().edges.size() == 3);
    CHECK(m.restoreEdge(FlowEdge{c, QStringLiteral("尾巴")}, 99));
    CHECK(m.flow().edges.last().strTo == "尾巴");
}
