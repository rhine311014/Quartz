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

// 20260925 ZJH A3b（阿丘对照时挖出）：**粘贴一组节点，组内的引用要跟着改名**。
// 事故原貌：复制「卡尺 + 判定」粘贴，新卡尺被改名成「卡尺 2」、连线也重接了，但「判定 2」的 useNodes 里写的还是
// 「卡尺」——读的是原来那个卡尺。两个判定判同一个量，新卡尺的结果没人看，不报任何错
TEST_CASE("FlowClipboard A3b: 粘贴集内部的引用跟着改名，指向集外的照旧") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString src = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    const QString cal = m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 100, 0);
    const QString jud = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 200, 0);
    QString strErr;
    REQUIRE(m.connect(src, cal, &strErr));
    REQUIRE(m.connect(cal, jud, &strErr));
    quartz::abi::ParamSet psCal = m.flow().node(cal)->params;
    psCal.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));   // 指向粘贴集**外**的节点
    REQUIRE(m.setNodeParams(cal, psCal));
    quartz::abi::ParamSet psJud = m.flow().node(jud)->params;
    psJud.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));             // 指向粘贴集**内**的节点
    psJud.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.width"));
    REQUIRE(m.setNodeParams(jud, psJud));

    const QStringList lstNew = pasteFlowNodes(m, encodeFlowNodes(m.flow(), {cal, jud}), 40, 40);
    REQUIRE(lstNew.size() == 2);
    REQUIRE(lstNew[0] == QStringLiteral("卡尺 2"));
    const FlowNode* pJud2 = m.flow().node(lstNew[1]);
    REQUIRE(pJud2);
    CHECK(pJud2->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("卡尺 2"));       // 修复前是「卡尺」
    CHECK(pJud2->params.value(QStringLiteral("rule1Left")).toString() == QStringLiteral("卡尺 2.width"));
    // 集外的引用照旧：新卡尺仍读原来的图像源
    CHECK(m.flow().node(lstNew[0])->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
    // 原来那一组一个字不动
    CHECK(m.flow().node(jud)->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("卡尺"));
    // 仍是一步撤销
    m.undoStack()->undo();
    CHECK(m.flow().nodes.size() == 3);
}

// 20260927 ZJH ②：复制来的参数可能是稀疏的（找圆没写 imageFrom，靠缺省读「图像源.image」）。
// 粘贴「图像源 + 找圆」得到「图像源 2 + 找圆 2」时，找圆 2 原先仍读原来那台相机——现在按有效值改写
TEST_CASE("② 粘贴按有效值改写：稀疏的找圆读粘贴出来的那个图像源") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString src = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    const QString circle = m.addNode(QStringLiteral("FindCircle"), QStringLiteral("找圆"), 100, 0);
    QString strErr;
    REQUIRE(m.connect(src, circle, &strErr));
    // 做成稀疏：把 addNode 填的规格缺省 imageFrom 拿掉（随仓库发的方案就是这样）
    const quartz::abi::ParamSet psFull = m.flow().node(circle)->params;
    quartz::abi::ParamSet ps;
    for (const QString& strKey : psFull.keys()) {
        if (strKey != QLatin1String("imageFrom")) ps.set(strKey, psFull.value(strKey));
    }
    REQUIRE(m.restoreNodeParams(circle, ps));
    const QStringList lstNew = pasteFlowNodes(m, encodeFlowNodes(m.flow(), {src, circle}), 40, 40);
    REQUIRE(lstNew.size() == 2);
    const FlowNode* pNewCircle = m.flow().node(lstNew.at(1));
    REQUIRE(pNewCircle != nullptr);
    CHECK(pNewCircle->params.value(QStringLiteral("imageFrom")).toString() == lstNew.at(0) + QStringLiteral(".image"));
}
