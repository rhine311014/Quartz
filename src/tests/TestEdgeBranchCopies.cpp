// 20261011 ZJH Q2d-T4：默认支在「边结构的副本」里一处都不能丢——审计差异、试跑拓扑键、主从流程指纹、剪贴板、撤销命令。
// 任何一处只认 from / to，默认支就静默变回普通门边（条件成立才走），语义正好反过来，而流程照样能装、能跑：
//   · 撤销「断开默认支」回来的是条件支；粘贴出来的是条件支；
//   · 改挂默认支后试跑不重建实例（拓扑键没变），跑的还是旧语义；主从两端一个有默认支一个没有，指纹却一样，停线闸不响；
//   · 审计里看不出谁把条件支改成了默认支。
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "FlowClipboard.h"
#include "FlowCommands.h"
#include "FlowDiff.h"
#include "FlowReorder.h"   // 20261011 ZJH Q2d 评审 B-C1：换位
#include "LinkConfig.h"
#include "LocalFlowRunner.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QUndoStack>

using namespace quartz::vision;
using quartz::ui::FlowCanvasModel;

namespace {

ToolRegistry& branchReg() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}

// 20261011 ZJH 图像源 → 条件 → 甲；bElse 决定 条件 → 甲 是不是默认支
Flow gateFlow(bool bElse) {
    Flow f;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode gate; gate.strName = QStringLiteral("条件"); gate.strType = QStringLiteral("Condition");
    FlowNode a; a.strName = QStringLiteral("甲"); a.strType = QStringLiteral("Caliper");
    f.nodes = {src, gate, a};
    f.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("条件")},
               FlowEdge{QStringLiteral("条件"), QStringLiteral("甲"), bElse ? QString::fromLatin1(kBranchElse) : QString()}};
    return f;
}

// 20261011 ZJH 草稿模型里建同一个流程（条件 → 甲 是默认支）
void buildGateDraft(FlowCanvasModel& m, QString* pSrc, QString* pGate, QString* pA) {
    m.load(Flow{}, branchReg());
    *pSrc = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    *pGate = m.addNode(QStringLiteral("Condition"), QStringLiteral("条件"), 0, 100);
    *pA = m.addNode(QStringLiteral("Caliper"), QStringLiteral("甲"), 0, 200);
    QString strErr;
    REQUIRE(m.connect(*pSrc, *pGate, &strErr));
    REQUIRE(m.connect(*pGate, *pA, &strErr));
    REQUIRE(m.setEdgeBranch(*pGate, *pA, QString::fromLatin1(kBranchElse), &strErr));
    m.undoStack()->clear();
}

}   // namespace

TEST_CASE("Q2d-T4 审计差异：默认支写「（默认）」；条件支改挂默认支记一删一增") {
    const QString strText = flowAuditText(gateFlow(false), gateFlow(true), &branchReg());
    CHECK(strText.contains(QStringLiteral("连线 −条件→甲")));
    CHECK(strText.contains(QStringLiteral("连线 +条件→甲（默认）")));
    CHECK(flowAuditText(gateFlow(true), gateFlow(true), &branchReg()) == QStringLiteral("无变化"));
}

TEST_CASE("Q2d-T4 试跑拓扑键区分默认支与条件支（改挂默认支要重建实例）") {
    CHECK(quartz::ui::LocalFlowRunner::topologyKey(gateFlow(true)) != quartz::ui::LocalFlowRunner::topologyKey(gateFlow(false)));
    CHECK(quartz::ui::LocalFlowRunner::topologyKey(gateFlow(true)) == quartz::ui::LocalFlowRunner::topologyKey(gateFlow(true)));
}

TEST_CASE("Q2d-T4 主从流程指纹：默认支进指纹；空 branch 等于不写（老方案指纹不变由 ⑬ 金值钉住）") {
    const QByteArray plain = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Condition","params":{}},{"name":"b","type":"Caliper","params":{}}],
        "edges":[{"from":"a","to":"b"}]})");
    const QByteArray withElse = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Condition","params":{}},{"name":"b","type":"Caliper","params":{}}],
        "edges":[{"from":"a","to":"b","branch":"else"}]})");
    const QByteArray emptyBranch = QByteArrayLiteral(R"({
        "nodes":[{"name":"a","type":"Condition","params":{}},{"name":"b","type":"Caliper","params":{}}],
        "edges":[{"from":"a","to":"b","branch":""}]})");
    CHECK(quartz::link::flowFingerprint(withElse) != quartz::link::flowFingerprint(plain));
    CHECK(quartz::link::flowFingerprint(emptyBranch) == quartz::link::flowFingerprint(plain));
}

TEST_CASE("Q2d-T4 剪贴板：编码 / 解码带 branch；粘贴出来的还是默认支") {
    FlowCanvasModel m;
    QString strSrc, strGate, strA;
    buildGateDraft(m, &strSrc, &strGate, &strA);
    const QByteArray data = quartz::ui::encodeFlowNodes(m.flow(), {strGate, strA});
    QVector<FlowNode> vecNodes;
    QVector<FlowEdge> vecEdges;
    QString strErr;
    REQUIRE(quartz::ui::decodeFlowNodes(data, &vecNodes, &vecEdges, &strErr));
    REQUIRE(vecEdges.size() == 1);
    CHECK(vecEdges.at(0).isElse());
    const QStringList lstNew = quartz::ui::pasteFlowNodes(m, data, 300, 0);
    REQUIRE(lstNew.size() == 2);
    CHECK(m.edgeBranch(lstNew.at(0), lstNew.at(1)) == QString::fromLatin1(kBranchElse));
}

TEST_CASE("Q2d-T4 撤销「断开默认支」：回来的还是默认支（原位）") {
    FlowCanvasModel m;
    QString strSrc, strGate, strA;
    buildGateDraft(m, &strSrc, &strGate, &strA);
    m.pushCommand(new quartz::ui::DisconnectCommand(m, strGate, strA));
    CHECK(m.edgeIndex(strGate, strA) < 0);
    m.undoStack()->undo();
    CHECK(m.edgeIndex(strGate, strA) == 1);
    CHECK(m.edgeBranch(strGate, strA) == QString::fromLatin1(kBranchElse));   // 20261011 ZJH 原先回来的是条件支
}

TEST_CASE("Q2d-T4 改挂默认支 / 条件支一步可撤销；默认支只能从条件连出") {
    FlowCanvasModel m;
    QString strSrc, strGate, strA;
    buildGateDraft(m, &strSrc, &strGate, &strA);
    m.pushCommand(new quartz::ui::SetEdgeBranchCommand(m, strGate, strA, QString()));   // 20261011 ZJH 改回条件支
    CHECK(m.edgeBranch(strGate, strA).isEmpty());
    m.undoStack()->undo();
    CHECK(m.edgeBranch(strGate, strA) == QString::fromLatin1(kBranchElse));
    m.undoStack()->redo();
    CHECK(m.edgeBranch(strGate, strA).isEmpty());
    QString strErr;
    CHECK_FALSE(m.setEdgeBranch(strSrc, strGate, QString::fromLatin1(kBranchElse), &strErr));   // 20261011 ZJH 图像源不是条件
    CHECK(strErr.contains(QStringLiteral("条件")));
    CHECK(m.edgeBranch(strSrc, strGate).isEmpty());
}

TEST_CASE("Q2d 评审 B-C1：换位越过默认支的后继（画布同一套逐对换边）——换完新边是默认支，撤销回来旧边也还是默认支") {
    FlowCanvasModel m;
    QString strSrc, strGate, strA;
    buildGateDraft(m, &strSrc, &strGate, &strA);   // 20261011 ZJH 图像源 → 条件 →(默认) 甲
    QString strErr;
    const QString strB = m.addNode(QStringLiteral("Caliper"), QStringLiteral("乙"), 0, 300);
    REQUIRE(m.connect(strA, strB, &strErr));      // 20261011 ZJH 条件 →(默认) 甲 → 乙
    m.undoStack()->clear();
    quartz::ui::ReorderPlan plan;
    REQUIRE_MESSAGE(quartz::ui::planSwapInChain(m.flow(), strA, false, &plan, &strErr), strErr.toStdString());   // 20261011 ZJH 甲 下移
    REQUIRE(plan.vecRemove.size() == plan.vecAdd.size());
    m.undoStack()->beginMacro(QStringLiteral("换位"));
    for (qsizetype i = 0; i < plan.vecRemove.size(); ++i) m.pushCommand(new quartz::ui::ReplaceEdgeCommand(m, plan.vecRemove.at(i), plan.vecAdd.at(i)));
    m.undoStack()->endMacro();
    CHECK(m.edgeBranch(strGate, strB) == QString::fromLatin1(kBranchElse));   // 20261011 ZJH 原来：条件支（语义反过来）
    m.undoStack()->undo();
    CHECK(m.edgeBranch(strGate, strA) == QString::fromLatin1(kBranchElse));   // 20261011 ZJH 撤销回来还是默认支
}

TEST_CASE("Q2d 评审 B-C1：换边命令按旧边原样放回——调用方只给了两端（裸边）也不丢默认支") {
    FlowCanvasModel m;
    QString strSrc, strGate, strA;
    buildGateDraft(m, &strSrc, &strGate, &strA);   // 20261011 ZJH 条件 →(默认) 甲
    const QString strB = m.addNode(QStringLiteral("Caliper"), QStringLiteral("乙"), 0, 300);
    m.undoStack()->clear();
    m.pushCommand(new quartz::ui::ReplaceEdgeCommand(m, FlowEdge{strGate, strA}, FlowEdge{strGate, strB, QString::fromLatin1(kBranchElse)}));
    CHECK(m.edgeBranch(strGate, strB) == QString::fromLatin1(kBranchElse));
    m.undoStack()->undo();
    CHECK(m.edgeBranch(strGate, strA) == QString::fromLatin1(kBranchElse));   // 20261011 ZJH 执行时现取整条旧边
}
