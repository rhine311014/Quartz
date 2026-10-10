// 20261011 ZJH Q2b 检测工位 MERLIC 两栏编辑的界面用例（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md）。
// 同 TestAsmUi / TestBvTemplateUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --toolflow-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、std::_Exit 收尾；父进程只看退出码与输出。
//
// 场景：
//   edit   Q2b-T3 编辑器的写入口：插入工具（接在锚点下、自动连图、进方案、一步撤销）、连接参数（在上游 / 要先加边）、断开（边的去留）、触发增删
//   flow   Q2b-T4 工具流程视图：列全工具、选中双向同步不回声、工具库双击插入、拖放、搜索、缩放、斜纹、Del 与撤销快捷键
//   workspace  Q2b-T5 工具工作区：没选时说一句；页签与卡片跟着选中；连接自 / 连接至 / 放置区 / 断开都写进方案；数值步进；触发增删；双击卡片切换
#include <doctest/doctest.h>

#include "FlowCanvasModel.h"     // 草稿
#include "FlowEditController.h"  // 被测：编辑器
#include "Logger.h"              // 子进程日志写临时目录
#include "Paths.h"               // 子进程根目录
#include "PermGuard.h"           // 工程师登录
#include "PluginHost.h"          // 插件注册表
#include "Solution.h"            // 内存方案
#include "EditorKeys.h"          // 撤销快捷键（找视图上的 QShortcut）
#include "ToolBox.h"             // 工具库（双击插入）
#include "ToolFlowGeometry.h"    // 连线分类
#include "ToolFlowView.h"        // 被测：工具流程视图
#include "ToolWorkspace.h"       // 被测：工具工作区
#include "ToolRegistry.h"        // 注册表

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QKeyEvent>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalSpy>
#include <QSettings>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

#ifdef _WIN32
#include <crtdbg.h>    // Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // SetErrorMode：崩溃不弹 WER 对话框
#endif

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

// ============================================================================
// 20261011 ZJH 子进程一侧
// ============================================================================

constexpr const char* kSt = "S1";   // 20261011 ZJH 工位名（ASCII：命令行与日志里好认）
int g_nFails = 0;                   // 20261011 ZJH 本场景失败条数

// 20261011 ZJH 断言：不过就打一行 FAIL 并计数（不中断场景，后面的照样跑）
void expect(bool bOk, const char* szWhat, const QString& strDetail = QString()) {
    if (bOk) return;
    ++g_nFails;
    std::printf("FAIL %s %s\n", szWhat, qPrintable(strDetail));
    std::fflush(stdout);
}

// 20261011 ZJH 处理事件若干毫秒（0 ms 同步计时器、排队的信号）
void pump(int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
}

// 20261011 ZJH 节点
qv::FlowNode mk(const QString& strName, const QString& strType) {
    qv::FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

// 20261011 ZJH 子进程的被测环境：注册表、方案（一个检测工位）、编辑器
struct ToolUiRig {
    qv::ToolRegistry registry;                     // 20261011 ZJH 插件注册表
    qv::Solution sol;                              // 20261011 ZJH 内存方案
    std::unique_ptr<FlowEditController> pEditor;   // 20261011 ZJH 编辑器（堆上：_Exit 前不析构）

    bool setUp(const QString& strRoot) {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261011 ZJH 真插件
        qv::StationDef st;                         // 20261011 ZJH 检测工位：图像源 → 形状匹配 → 位置修正 → {卡尺, 斑点} → 判定
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");  // 20261011 ZJH 本机执行（编辑器只编本机工位）
        st.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
                      << mk(QStringLiteral("位置修正"), QStringLiteral("Fixture")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
                      << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
        st.flow.nodes[2].params.set(QStringLiteral("nodeA"), QStringLiteral("形状匹配"));   // 20261011 ZJH 位置修正读形状匹配
        auto fnLink = [&st](const char* a, const char* b) { st.flow.edges << qv::FlowEdge{QString::fromUtf8(a), QString::fromUtf8(b)}; };
        fnLink("图像源", "形状匹配");
        fnLink("形状匹配", "位置修正");
        fnLink("位置修正", "卡尺");
        fnLink("位置修正", "斑点");
        fnLink("卡尺", "判定");
        fnLink("斑点", "判定");
        sol.stations.push_back(st);
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261011 ZJH 工程师（改结构、改参数）
        pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));
        pEditor->openStation(QString::fromLatin1(kSt));
        pump(50);
        return pEditor->currentStation() == QString::fromLatin1(kSt);
    }
    // 20261011 ZJH 方案里的流程
    const qv::Flow& live() const { return sol.station(QString::fromLatin1(kSt))->flow; }
    // 20261011 ZJH 方案里某节点某参数（没写 = 空）
    QString liveParam(const QString& strNode, const QString& strKey) const {
        const qv::FlowNode* p = live().node(strNode);
        return p ? p->params.value(strKey).toString() : QStringLiteral("<no node>");
    }
    // 20261011 ZJH 方案里有没有这条边
    bool liveEdge(const QString& a, const QString& b) const {
        for (const qv::FlowEdge& e : live().edges) {
            if (e.strFrom == a && e.strTo == b) return true;
        }
        return false;
    }
    // 20261011 ZJH 草稿里有没有这条边
    bool draftEdge(const QString& a, const QString& b) const { return pEditor->draftModel().edgeIndex(a, b) >= 0; }
};

// 20261011 ZJH 场景 edit（Q2b-T3）
int scenarioEdit(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    QString strWhy;
    // 20261011 ZJH ① 插入：接在位置修正下面、自动连图、选中、进方案
    const QString strNew = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("位置修正"), &strWhy);
    pump(100);
    expect(!strNew.isEmpty(), "insert returns the new name", strWhy);
    std::printf("info inserted=%s\n", qPrintable(strNew));
    expect(pEd->draftModel().flow().predecessors(strNew) == QStringList{QStringLiteral("位置修正")}, "new tool hangs below the anchor");
    expect(pEd->draftModel().imageInputOf(strNew) == QStringLiteral("图像源.image"), "image auto-wired to the nearest upstream image",
           pEd->draftModel().imageInputOf(strNew));
    expect(pEd->currentNode() == strNew, "new tool selected", pEd->currentNode());
    expect(pRig->live().node(strNew) != nullptr && pRig->liveEdge(QStringLiteral("位置修正"), strNew), "insert applied into the solution");
    // 20261011 ZJH ② 一步撤销 / 重做
    pEd->undoRedo(true);
    pump(100);
    expect(pEd->draftModel().flow().node(strNew) == nullptr && pRig->live().node(strNew) == nullptr, "one undo removes the inserted tool");
    pEd->undoRedo(false);
    pump(100);
    expect(pRig->live().node(strNew) != nullptr && pRig->liveEdge(QStringLiteral("位置修正"), strNew), "redo re-inserts it");
    // 20261011 ZJH ③ 连接：判定的规则 1 ← 卡尺.value（卡尺已在上游：不加边）
    const qsizetype nEdges0 = pRig->live().edges.size();
    expect(pEd->connectParam(QStringLiteral("判定"), QStringLiteral("rule1Left"), QStringLiteral("卡尺"), QStringLiteral("value"), &strWhy), "connect upstream field", strWhy);
    pump(100);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule1Left")) == QStringLiteral("卡尺.value"), "param written to the solution",
           pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule1Left")));
    expect(pRig->live().edges.size() == nEdges0, "no edge added for an upstream source");
    // 20261011 ZJH ④ 连接：判定的规则 2 ← 新卡尺.value（新卡尺不在判定上游：先加边再写参数），一步撤销两样都回去
    expect(pEd->connectParam(QStringLiteral("判定"), QStringLiteral("rule2Left"), strNew, QStringLiteral("value"), &strWhy), "connect a parallel tool", strWhy);
    pump(100);
    expect(pRig->liveEdge(strNew, QStringLiteral("判定")) && pRig->draftEdge(strNew, QStringLiteral("判定")), "edge added for a non-upstream source");
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")) == strNew + QStringLiteral(".value"), "param written after the edge");
    expect(pEd->draftModel().flow().predecessors(QStringLiteral("判定")).first() == QStringLiteral("卡尺"), "first predecessor unchanged (edge appended)");
    pEd->undoRedo(true);
    pump(100);
    expect(!pRig->liveEdge(strNew, QStringLiteral("判定")) && !pRig->draftEdge(strNew, QStringLiteral("判定")), "one undo removes the edge");
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")) != strNew + QStringLiteral(".value"), "one undo restores the param",
           pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")));
    pEd->undoRedo(false);
    pump(100);
    expect(pRig->liveEdge(strNew, QStringLiteral("判定")) && pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")) == strNew + QStringLiteral(".value"),
           "redo restores edge and param");
    // 20261011 ZJH ⑤ 断开规则 2：这条边只为它连的 → 一起删
    expect(pEd->disconnectParam(QStringLiteral("判定"), QStringLiteral("rule2Left"), strNew, &strWhy), "disconnect the parallel tool", strWhy);
    pump(100);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")).isEmpty(), "param cleared");
    expect(!pRig->liveEdge(strNew, QStringLiteral("判定")) && !pRig->draftEdge(strNew, QStringLiteral("判定")), "edge dropped with the data");
    // 20261011 ZJH ⑥ 断开规则 1 的卡尺：判定点名里还有卡尺 → 边留
    expect(pEd->connectParam(QStringLiteral("判定"), QStringLiteral("useNodes"), QStringLiteral("卡尺"), QStringLiteral("ok"), &strWhy), "connect useNodes", strWhy);
    pump(100);
    expect(pEd->disconnectParam(QStringLiteral("判定"), QStringLiteral("rule1Left"), QStringLiteral("卡尺"), &strWhy), "disconnect rule1", strWhy);
    pump(100);
    expect(pRig->liveEdge(QStringLiteral("卡尺"), QStringLiteral("判定")), "edge kept while another param still reads it");
    // 20261011 ZJH ⑦ 输入图不给断开
    expect(!pEd->disconnectParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom"), QStringLiteral("图像源"), &strWhy) && !strWhy.isEmpty(), "image input cannot be disconnected");
    // 20261011 ZJH ⑧ 触发：斑点 → 新卡尺（并行支路，只定先后）；带数据的边不许当触发删
    expect(pEd->addTrigger(QStringLiteral("斑点"), strNew, &strWhy), "add trigger", strWhy);
    pump(100);
    expect(pRig->liveEdge(QStringLiteral("斑点"), strNew), "trigger edge applied");
    expect(quartz::ui::toolEdgeKind(pEd->draftModel().effectiveFlow(), &pRig->registry, QStringLiteral("斑点"), strNew) == ToolEdgeKind::Trigger, "trigger edge is a trigger");
    expect(!pEd->addTrigger(QStringLiteral("斑点"), strNew, &strWhy), "duplicate trigger refused");
    expect(!pEd->removeTrigger(QStringLiteral("位置修正"), QStringLiteral("卡尺"), &strWhy), "data edge not removable as a trigger");
    expect(pEd->removeTrigger(QStringLiteral("斑点"), strNew, &strWhy), "remove trigger", strWhy);
    pump(100);
    expect(!pRig->liveEdge(QStringLiteral("斑点"), strNew), "trigger edge removed from the solution");
    // 20261011 ZJH ⑨ 拒绝不留半截：没装的工具、成环的触发
    const qsizetype nNodes = pRig->live().nodes.size();
    expect(pEd->insertTool(QStringLiteral("NoSuchTool"), QStringLiteral("没有"), QString(), &strWhy).isEmpty() && pRig->live().nodes.size() == nNodes, "unknown tool refused, nothing changed");
    expect(!pEd->addTrigger(QStringLiteral("判定"), QStringLiteral("卡尺"), &strWhy), "cycle-making trigger refused");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 flow（Q2b-T4）
int scenarioFlow(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolFlowView* pView = pEd->toolFlowView();
    expect(pView != nullptr, "editor owns a tool flow view");
    if (!pView) return 1;
    // 20261011 ZJH ① 列全工具，顺序 = 排布
    const ToolFlowLayout lay = toolFlowLayout(pEd->draftModel().effectiveFlow());
    expect(pView->shownNodes() == lay.lstOrder && pView->shownNodes().size() == 6, "view shows every tool in layout order", pView->shownNodes().join(QLatin1Char(',')));
    // 20261011 ZJH ② 点视图 → 编辑器选中跟上；编辑器选中 → 视图跟上且不回发
    expect(pView->clickNode(QStringLiteral("卡尺")), "click a tool");
    pump(50);
    expect(pEd->currentNode() == QStringLiteral("卡尺"), "editor selection follows the view", pEd->currentNode());
    QSignalSpy spy(pView, &ToolFlowView::nodeClicked);
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("斑点"));
    pump(50);
    expect(pView->selectedNode() == QStringLiteral("斑点"), "view follows the editor selection", pView->selectedNode());
    expect(spy.count() == 0, "programmatic selection does not echo back");
    // 20261011 ZJH ③ 工具库双击：插到选中的斑点下方、自动连图、视图里看得到、选中新的
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());
    expect(pBox != nullptr && pBox->activateTool(QStringLiteral("Blob")), "double-click a library tool");
    pump(100);
    const QString strNew1 = pEd->currentNode();
    std::printf("info lib-insert=%s\n", qPrintable(strNew1));
    expect(pEd->draftModel().flow().predecessors(strNew1) == QStringList{QStringLiteral("斑点")}, "library tool inserted below the selected tool");
    expect(pView->shownNodes().contains(strNew1) && pView->selectedNode() == strNew1, "view shows and selects the inserted tool");
    // 20261011 ZJH ④ 拖放：落在形状匹配上 = 插到它下方；落在空白 = 插到最后
    pView->dropTool(QStringLiteral("Caliper"), QStringLiteral("形状匹配"));
    pump(100);
    const QString strNew2 = pEd->currentNode();
    expect(pEd->draftModel().flow().predecessors(strNew2) == QStringList{QStringLiteral("形状匹配")}, "drop on a tool inserts below it", strNew2);
    QString strErr;
    const QStringList lstTopo = qv::Flow::topoOrder(pEd->draftModel().flow(), &strErr);
    pView->dropTool(QStringLiteral("Caliper"), QString());
    pump(100);
    const QString strNew3 = pEd->currentNode();
    expect(!lstTopo.isEmpty() && pEd->draftModel().flow().predecessors(strNew3) == QStringList{lstTopo.last()}, "drop on empty space appends after the last tool");
    // 20261011 ZJH ⑤ 搜索：「斑」命中斑点与新斑点；选第一个；↓ 到第二个；计数「n/m」
    expect(pView->search(QStringLiteral("斑")), "search finds tools");
    std::printf("info search=%s sel=%s\n", qPrintable(pView->searchCountText()), qPrintable(pView->selectedNode()));
    expect(pView->searchCountText().startsWith(QStringLiteral("1/")), "search count shows the first hit", pView->searchCountText());
    const QString strHit1 = pView->selectedNode();
    expect(pView->searchStep(1) && pView->selectedNode() != strHit1, "search step moves to the next hit");
    pump(50);
    expect(pEd->currentNode() == pView->selectedNode(), "search selection drives the editor selection");
    // 20261011 ZJH ⑥ 缩放：设置、钳位、1:1
    pView->setZoom(1.5);
    expect(std::abs(pView->zoom() - 1.5) < 1e-9, "zoom 150%");
    pView->setZoom(9.0);
    expect(std::abs(pView->zoom() - 2.0) < 1e-9, "zoom clamps to 200%");
    pView->resetZoom();
    expect(std::abs(pView->zoom() - 1.0) < 1e-9, "1:1 resets the zoom");
    // 20261011 ZJH ⑦ 斜纹：跑过之后没结果的打、有结果的不打；没跑过一律不打
    qv::NodeBrief b;
    b.strNode = QStringLiteral("图像源");
    b.status = quartz::abi::ToolStatus::Ok;
    b.bOk = true;
    pView->setBriefs({b}, true);
    expect(pView->notExecuted(QStringLiteral("卡尺")) && !pView->notExecuted(QStringLiteral("图像源")), "hatch tools that did not run");
    pView->setBriefs({}, false);
    expect(!pView->notExecuted(QStringLiteral("卡尺")), "no hatch before any run");
    // 20261011 ZJH ⑧ Del 键删除选中的工具（走编辑器带锁的删除），撤销快捷键挂在视图上
    expect(pView->clickNode(strNew3), "select the appended tool");
    pump(50);
    QScrollArea* pScroll = pView->findChild<QScrollArea*>();
    QWidget* pCanvas = pScroll ? pScroll->widget() : nullptr;
    expect(pCanvas != nullptr, "view has a canvas");
    if (pCanvas) {
        QKeyEvent ev(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
        QCoreApplication::sendEvent(pCanvas, &ev);
    }
    pump(100);
    expect(pEd->draftModel().flow().node(strNew3) == nullptr, "Del removes the selected tool");
    QShortcut* pUndo = nullptr;
    for (QShortcut* pSc : pView->findChildren<QShortcut*>()) {
        if (pSc->key() == quartz::ui::keys::undo()) pUndo = pSc;
    }
    expect(pUndo != nullptr, "undo shortcut lives on the view");
    if (pUndo) emit pUndo->activated();
    pump(100);
    expect(pEd->draftModel().flow().node(strNew3) != nullptr, "undo shortcut on the view restores it");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 workspace（Q2b-T5）
int scenarioWorkspace(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    expect(pWs != nullptr, "editor owns a workspace");
    if (!pWs) return 1;
    // 20261011 ZJH ① 没选工具：模型无效（工作区说一句怎么开始）
    expect(!pWs->model().bValid, "nothing selected: empty workspace");
    // 20261011 ZJH ② 选判定：参数页签里有点名与规则；在「连接自…」里选卡尺的「通过」→ 方案里 useNodes = 卡尺，前序卡片出现卡尺
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(50);
    expect(pWs->model().bValid && pWs->model().strNode == QStringLiteral("判定"), "workspace follows the selection");
    expect(pWs->paramTabKeys().contains(QStringLiteral("useNodes")) && pWs->paramTabKeys().contains(QStringLiteral("rule1Left")), "judge tabs listed",
           pWs->paramTabKeys().join(QLatin1Char(',')));
    expect(pWs->chooseSource(QStringLiteral("useNodes"), QStringLiteral("卡尺"), QStringLiteral("ok")), "choose a source from the menu");
    pump(100);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes")) == QStringLiteral("卡尺"), "useNodes written",
           pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes")));
    expect(pWs->cardNodes(0).contains(QStringLiteral("卡尺")), "pred card for the new source", pWs->cardNodes(0).join(QLatin1Char(',')));
    expect(!pWs->chooseSource(QStringLiteral("useNodes"), QStringLiteral("判定"), QStringLiteral("ok")), "self is not a candidate");
    // 20261011 ZJH ③ 选卡尺：结果页签里有量测值；「连接至…」判定的规则 1 → 方案里 rule1Left = 卡尺.value，后续卡片出现判定
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    expect(pWs->resultTabFields().contains(QStringLiteral("value")), "caliper result tabs listed", pWs->resultTabFields().join(QLatin1Char(',')));
    expect(pWs->chooseTarget(QStringLiteral("value"), QStringLiteral("判定"), QStringLiteral("rule1Left")), "choose a target from the menu");
    pump(100);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule1Left")) == QStringLiteral("卡尺.value"), "rule1Left written");
    expect(pWs->cardNodes(1).contains(QStringLiteral("判定")), "succ card for the reader");
    expect(!pWs->chooseTarget(QStringLiteral("value"), QStringLiteral("位置修正"), QStringLiteral("nodeA")), "upstream tool is not a target");
    // 20261011 ZJH ④ 放置区：拖量测值进来再选判定的规则 2
    expect(pWs->dropResult(QStringLiteral("value"), QStringLiteral("判定"), QStringLiteral("rule2Left")), "drop a result on the drop zone");
    pump(100);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")) == QStringLiteral("卡尺.value"), "rule2Left written by drop");
    // 20261011 ZJH ⑤ 断开：在判定的规则 2 上断开卡尺
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(50);
    expect(pWs->chooseDisconnect(QStringLiteral("rule2Left"), QStringLiteral("卡尺")), "disconnect from the menu");
    pump(100);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("rule2Left")).isEmpty(), "rule2Left cleared");
    expect(pRig->liveEdge(QStringLiteral("卡尺"), QStringLiteral("判定")), "edge kept: other params still read the caliper");
    // 20261011 ZJH ⑥ 数值步进：卡尺第一个数值页签点 ›，方案里的值按步长涨（或钳到上限）
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    QString strNumKey;
    double dBefore = 0.0, dStep = 0.0, dMax = 0.0;
    bool bRange = false;
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.eKind == WsTabKind::Number && strNumKey.isEmpty()) {
            strNumKey = t.strKey;
            dBefore = t.dValue;
            dStep = t.dStep;
            bRange = t.bHasRange;
            dMax = t.dMax;
        }
    }
    expect(!strNumKey.isEmpty(), "caliper has a number tab");
    if (!strNumKey.isEmpty()) {
        expect(pWs->stepNumber(strNumKey, 1), "step a number up");
        pump(100);
        const qv::FlowNode* pCal = pRig->live().node(QStringLiteral("卡尺"));
        const double dAfter = pCal ? pCal->params.value(strNumKey).toDouble() : -1e9;
        const double dWant = bRange ? std::min(dBefore + dStep, dMax) : dBefore + dStep;
        std::printf("info number %s %.4f -> %.4f (want %.4f)\n", qPrintable(strNumKey), dBefore, dAfter, dWant);
        expect(std::abs(dAfter - dWant) < 1e-6, "number written to the solution");
        // 20261011 ZJH 一步撤销回去
        pEd->undoRedo(true);
        pump(100);
        const double dUndone = pRig->live().node(QStringLiteral("卡尺"))->params.value(strNumKey).toDouble();
        expect(std::abs(dUndone - dBefore) < 1e-6, "one undo restores the number");
    }
    // 20261011 ZJH ⑦ 触发器：斑点加一条「等形状匹配跑完」，再断开
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("斑点"));
    pump(50);
    expect(pWs->addTriggerFrom(QStringLiteral("形状匹配")), "add a trigger from the menu");
    pump(100);
    expect(pRig->liveEdge(QStringLiteral("形状匹配"), QStringLiteral("斑点")) && pWs->cardNodes(2).contains(QStringLiteral("形状匹配")), "trigger edge and card");
    expect(pWs->removeTriggerFrom(QStringLiteral("形状匹配")), "remove the trigger from the menu");
    pump(100);
    expect(!pRig->liveEdge(QStringLiteral("形状匹配"), QStringLiteral("斑点")), "trigger edge removed");
    // 20261011 ZJH ⑧ 双击卡片切到那个工具
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(50);
    expect(pWs->activateCard(QStringLiteral("卡尺")), "double-click a card");
    pump(50);
    expect(pEd->currentNode() == QStringLiteral("卡尺"), "card activation selects that tool", pEd->currentNode());
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261011 ZJH 父进程一侧
// ============================================================================

int runToolUiChildProcess(const QString& strScenario, QString* pOut) {
    QTemporaryDir root;
    if (!root.isValid()) return -100;
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    env.insert(QStringLiteral("QT_QPA_FONTDIR"), QStringLiteral("C:/Windows/Fonts"));   // 20261011 ZJH offscreen 要它才有中文字形
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--toolflow-ui-child"), strScenario, root.path()});
    if (!proc.waitForStarted(10000)) return -101;
    if (!proc.waitForFinished(120000)) {
        proc.kill();
        proc.waitForFinished(5000);
        *pOut = QString::fromLocal8Bit(proc.readAll()) + QStringLiteral("\n<timeout>");
        return -102;
    }
    *pOut = QString::fromLocal8Bit(proc.readAll());
    if (proc.exitStatus() != QProcess::NormalExit) return -103;
    return proc.exitCode();
}

}  // namespace

// 20261011 ZJH 子进程入口（TestMain 见到 --toolflow-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runToolFlowUiChild(int argc, char** argv) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    if (argc < 4) return 90;
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzToolUiChildTest"));   // 20261011 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzToolUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);
    const QString strRoot = QString::fromLocal8Bit(argv[3]);
    QSettings::setDefaultFormat(QSettings::IniFormat);                                 // 20261011 ZJH 设置一律写临时目录（不碰用户注册表）
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    quartz::foundation::Paths::setRoot(strRoot);                                       // 20261011 ZJH 日志 / 审计落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;
    if (strScenario == QStringLiteral("edit")) nRc = scenarioEdit(strRoot);
    else if (strScenario == QStringLiteral("flow")) nRc = scenarioFlow(strRoot);   // 20261011 ZJH Q2b-T4
    else if (strScenario == QStringLiteral("workspace")) nRc = scenarioWorkspace(strRoot);   // 20261011 ZJH Q2b-T5
    else std::printf("FAIL unknown scenario\n");
    std::printf("%s %s\n", nRc == 0 ? "PASS" : "FAIL", argv[2]);
    std::fflush(stdout);
    std::_Exit(nRc);
}

TEST_CASE("Q2b-T3 编辑器写入口：插入接在锚点下并自动连图、一步撤销；连接参数先拓扑后参数、一步撤销；断开只删不再带数据的边；触发增删；拒绝不留半截") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("edit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q2b-T4 工具流程视图：列全工具、选中双向同步不回声；工具库双击插到选中工具下方；拖放到工具上 / 空白；搜索与计数；缩放与 1:1；斜纹；Del 删除、撤销快捷键在视图上") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("flow"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q2b-T5 工具工作区：没选时为空；页签与卡片跟着选中；连接自 / 连接至 / 放置区 / 断开都写进方案；数值步进可撤销；触发增删；双击卡片切换") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("workspace"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}
