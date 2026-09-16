// 20260914 ZJH M1-T7b：节点整体复制/粘贴——编码只带内部边、粘贴去重起名、参数整份跟着走、一步撤销全回去、坏数据不动栈
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "FlowClipboard.h"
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
}   // namespace

TEST_CASE("FlowClipboard: 编码只带两端都选中的边；不存在/重复的名字跳过") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString a = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    const QString b = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 100, 0);
    const QString c = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 200, 0);
    QString strErr;
    REQUIRE(m.connect(a, b, &strErr));
    REQUIRE(m.connect(b, c, &strErr));
    const QByteArray data = encodeFlowNodes(m.flow(), {b, c, c, QStringLiteral("不存在")});
    QVector<FlowNode> vecNodes;
    QVector<FlowEdge> vecEdges;
    REQUIRE(decodeFlowNodes(data, &vecNodes, &vecEdges, &strErr));
    REQUIRE(vecNodes.size() == 2);
    CHECK(vecNodes[0].strName == b);
    CHECK(vecNodes[0].strType == "ShapeMatch");
    CHECK(vecNodes[0].params.contains(QStringLiteral("minScore")));
    REQUIRE(vecEdges.size() == 1);   // 只有 b→c；a→b 的 a 不在选中集
    CHECK(vecEdges[0].strFrom == b);
    CHECK(encodeFlowNodes(m.flow(), {QStringLiteral("不存在")}).isEmpty());
    CHECK_FALSE(decodeFlowNodes(QByteArray("not json"), nullptr, nullptr, &strErr));
    CHECK_FALSE(decodeFlowNodes(QByteArray("{\"nodes\":[{\"type\":\"X\"}]}"), nullptr, nullptr, &strErr));   // 缺 name
}

TEST_CASE("FlowClipboard: 粘贴到同一工位——去重起名、参数跟着走、内部边重连、一步撤销全回去") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString a = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 10, 10);
    const QString b = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 200, 10);
    QString strErr;
    REQUIRE(m.connect(a, b, &strErr));
    quartz::abi::ParamSet ps = m.flow().node(a)->params;
    ps.set(QStringLiteral("minScore"), 0.61);
    REQUIRE(m.setNodeParams(a, ps));
    m.undoStack()->clear();
    const QByteArray before = snap(m);
    const QByteArray data = encodeFlowNodes(m.flow(), {a, b});
    const QStringList lstNew = pasteFlowNodes(m, data, 40, 40);
    REQUIRE(lstNew.size() == 2);
    CHECK(lstNew[0] == "形状匹配 2");
    CHECK(lstNew[1] == "判定 2");
    CHECK(m.flow().nodes.size() == 4);
    CHECK(m.flow().node(lstNew[0])->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.61));
    CHECK(m.flow().node(lstNew[0])->dPosX == doctest::Approx(50));
    REQUIRE(m.flow().edges.size() == 2);
    CHECK(m.flow().edges[1].strFrom == lstNew[0]);
    CHECK(m.flow().edges[1].strTo == lstNew[1]);
    CHECK(m.undoStack()->count() == 1);   // 整个粘贴是一步宏
    m.undoStack()->undo();
    CHECK(snap(m) == before);
    m.undoStack()->redo();
    CHECK(m.flow().nodes.size() == 4);
}

TEST_CASE("FlowClipboard: 跨工位粘贴——目标里没有同名时保留原名；坏数据栈不动") {
    FlowCanvasModel src, dst;
    src.load(Flow{}, registry());
    dst.load(Flow{}, registry());
    const QString a = src.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 5, 5);
    const QByteArray data = encodeFlowNodes(src.flow(), {a});
    const QStringList lstNew = pasteFlowNodes(dst, data, 0, 0);
    REQUIRE(lstNew.size() == 1);
    CHECK(lstNew[0] == "卡尺");
    CHECK(dst.flow().node(QStringLiteral("卡尺"))->strType == "Caliper");
    CHECK(pasteFlowNodes(dst, QByteArray("garbage"), 0, 0).isEmpty());
    CHECK(dst.undoStack()->count() == 1);
}
