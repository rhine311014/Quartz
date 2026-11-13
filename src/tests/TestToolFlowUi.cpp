// 20261011 ZJH Q2b 检测工位 MERLIC 两栏编辑的界面用例（设计 docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md）。
// 同 TestAsmUi / TestBvTemplateUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --toolflow-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildExit 直接终止本进程收尾
// （20261026 ZJH 原来 std::_Exit，会在 DLL 卸载里偶发永久卡住，见 UiChildSupport.h）；父进程只看退出码与输出。
//
// 场景：
//   edit   Q2b-T3 编辑器的写入口：插入工具（接在锚点下、自动连图、进方案、一步撤销）、连接参数（在上游 / 要先加边）、断开（边的去留）、触发增删
//   flow   Q2b-T4 工具流程视图：列全工具、选中双向同步不回声、工具库双击插入、拖放、搜索、缩放、斜纹、Del 与撤销快捷键
//   workspace  Q2b-T5 工具工作区：没选时说一句；页签与卡片跟着选中；连接自 / 连接至 / 放置区 / 断开都写进方案；数值步进；触发增删；双击卡片切换
//   fixes  Q2b 评审修正轮：两块部件做成可见窗口，搜索选中不被刷新拽回（C1）、记录流不重建工作区 / 行内输入不被半截提交（C2）、插入后马上画出连线（I1）、
//          改接输入图进方案（I2）、条件门不当触发删 / 根上跟随基准的不加触发（I4）、断开必填被拒（I5）、撤销不拆仍在读的边（I6）、同步不进方案时一律拒写（I7）
#include <doctest/doctest.h>

#include "PreviewStripSetupView.h"   // 20261111 ZJH 多图像源复核用例：问适配器宿主交的工作图
#include "BuiltinTools.h"        // Q2d-T8：内置的触发工位
#include "FlowCanvas.h"          // 修正轮：在草稿里放一个注册表没有的类型（同步失败）
#include "FlowGroups.h"          // Q2d-T10：群组
#include "FlowCanvasModel.h"     // 草稿
#include "RecordView.h"          // 修正轮：喂一条在线记录
#include "ToolConnect.h"         // 修正轮：取候选字段
#include "FlowEditController.h"  // 被测：编辑器
#include "ImageBinding.h"        // 20261029 ZJH P3 终审修 F2：比有效输入图（effectiveImageFrom）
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
#include "HalconView.h"          // 20261012 ZJH Q5-T4：视图取样模式
#include "PreviewStrip.h"        // 20261012 ZJH Q5-T4：「取样」「调优」按钮
#include "ProfileChart.h"        // 20261102 ZJH 钉图 P4b：大图下面的幅值曲线
#include "Overlay.h"             // 20261012 ZJH Q5-T4：预览图元
#include "EditorToolBar.h"       // 20261012 ZJH Q5-T5：顶栏提示
#include "Theme.h"               // 20261012 ZJH Q5-T5：截图示意按视图同样的强调色
#include "PropertyPanel.h"       // 20261012 ZJH Q5-T6：调过的参数高亮
#include "NodeSetupController.h"  // 20261026 ZJH P2-d 评审 6：写参数钩子的缝（commitRoi）
#include "RoiBase.h"             // 20261026 ZJH P2-d 评审 6：控制器层用例的期望值（换算几何由 TestRoiBase 独立核）
#include "AppSettings.h"         // 20261012 ZJH Q5 评审：改参不自动重跑（注入的试跑结果不被真跑冲掉）
#include "BaseTransform.h"       // 20261012 ZJH Q5 评审 A-5：注入的输入基准（位姿六元组）
#include "ExposePage.h"          // 20261015 ZJH Q13c-T4：「配方参数和结果」页
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：方案里的开放项（readNodeExposes）
#include "ColorClasses.h"        // 20261021 ZJH Q16c-P2：读教出来的颜色类
#include "NodeResultView.h"      // 20261021 ZJH Q17-P2：说明栏「全部结果」
#include "UndoSession.h"         // 20261025 ZJH P2-b4a：方案会话的撤销栈
#include "SamplePanel.h"         // 20261027 ZJH A3-a3b：「样本」页
#include "FakeSisterCli.h"       // 20261027 ZJH A4：假的姊妹项目命令行
#include "TrainRunner.h"         // 20261027 ZJH A4：送去训练
#include "SampleLibrary.h"       // 20261027 ZJH A3-a3b：样本库（核盘上的图）
#include "BatchRunner.h"         // 20261027 ZJH A3-a3b：挑图用的专用批跑器
#include "SourceCameraPanel.h"   // 20261026 ZJH P2-c3：「图像源」页的相机区
#include "SideParamPanel.h"      // 20261104 ZJH P2 评审第 3、4 条：整页右栏的参数面板（场景 sidepick）
#include <QTreeWidgetItemIterator>   // 20261104 ZJH 场景 sidepick：在引用选择器的候选树里找那一项
#include "CaliperWaveChart.h"    // 20261103 ZJH 卡尺波形图（场景 pinprofile / wavelock）
#include "StationEdit.h"         // 20261103 ZJH 单工位多相机：组合根那一跳（场景 multicam 的钩子直接用它）
#include "AppMode.h"             // 20261026 ZJH P2-c3：生产态改相机不登记
#include <QStandardItemModel>   // 20261111 ZJH 场景 geoedgeoff：读下拉条目是否灰掉
#include <QComboBox>             // 20261026 ZJH P2-c3：图像源读哪台
#include <QSlider>               // 20261104 ZJH P3a：图像源卡片上的曝光 / 增益滑条
#include <QDoubleSpinBox>        // 20261026 ZJH P2-c3：曝光 / 增益
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include "RecipeDoc.h"           // 20261025 ZJH P2-b4a：assetPrefixOf（资产文件的位置）
#include <HalconCpp.h>           // 20261025 ZJH P2-b4a：造一份掩模文件

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QKeyEvent>
#include <QLineEdit>    // 20261029 ZJH 审核 P3b2：文字行内输入框（敲字回车）
#include <QDialog>      // 20261029 ZJH 审核 P3b2：盯选文件框（模态框取消）
#include <QFileDialog>  // 20261102 ZJH P4-4：认选择框是选目录还是选文件
#include <QMenu>        // 20261102 ZJH P4-3：真点值弹出的菜单
#include <QLayout>      // 20261102 ZJH 钉图 P3：量缩放条的理想 / 最小宽度（布局作废）
#include <QTimer>       // 20261029 ZJH 审核 P3b2：盯框的定时器
#include <QInputDialog>   // 20261111 ZJH 场景 calibcam：替人确认选相机的输入框
#include <QMessageBox>   // 20261111 ZJH 场景 calibmap：替人按确认框的键
#include <QJsonArray>   // 20261015 ZJH Q13c 评审：锁定参数（lockedParams）
#include <QLabel>       // 20261012 ZJH Q5 评审 B-5：页签与面板里的字色
#include <QMouseEvent>  // 20261012 ZJH Q5 评审 B-1：双击序列
#include <QPainter>   // 20261011 ZJH Q2d-T6：拼截图
#include <QPixmap>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalSpy>
#include <QSettings>
#include <QTemporaryDir>
#include <random>         // 20261027 ZJH A3：样本场景的噪声大图
#include <QTabWidget>     // 20261021 ZJH Q17-P2：说明栏
#include <QToolButton>    // 20261021 ZJH Q17-P2：说明栏收起钮
#include <QTreeWidget>    // 20261021 ZJH Q17-P2：全部结果的表
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <algorithm>   // 20261012 ZJH Q5-T5：std::clamp（合成帧）
#include <vector>      // 20261012 ZJH Q5-T5：合成帧像素

#ifdef _WIN32
#include <crtdbg.h>    // Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // SetErrorMode：崩溃不弹 WER 对话框
#endif
#include "UiChildSupport.h"   // 20261026 ZJH 子进程收尾（直接终止本进程）与父进程两段等待
#include "PlcDialogs.h"        // 20261101 ZJH P2：「新建 PLC 通道」「输出分配表」两个对话框
#include "PlcEdit.h"           // 20261101 ZJH P2：PLC 读 / 写在工具面板上的纯逻辑
#include "PlcRows.h"           // 20261101 ZJH P2-3：分配表的行模型与写法
#include "CommConfig.h"        // 20261101 ZJH P2-2：用例里的 comm 段校验 = 组合根注入的 CommConfig::fromJson
#include "TrialCommAdapter.h"  // 20261101 ZJH P2-4：试跑通信校验件（同组合根注入的那一份）
#include "PathExpand.h"        // 20261102 ZJH 钉图 P2：参考图路径按配方目录展开（resolveRecipePath）
#include "CalibWizard.h"       // 20261107 ZJH 场景 calibgrab：标定向导「从相机采一张」
#include "RunWindow.h"         // 20261111 ZJH P4 评审 T9：顶栏「标定」选相机弹窗（场景 calibpick）
#include "CalibWizardLogic.h"  // 20261107 ZJH 场景 calibgrab：相机候选（calibGrabSources）
#include "AsmCreate.h"         // 20261107 ZJH 场景 calibgrab：建一个两台相机的对位工位
#include "AsmTrunk.h"          // 20261107 ZJH 场景 calibgrab：位置工位名
#include <QListWidget>         // 20261107 ZJH 场景 calibgrab：板图缩略图条
#include <QRadioButton>        // 20261107 ZJH 场景 calibgrab：选模式
#include <QDir>                // 20261107 ZJH 场景 calibgrab：数标定图文件夹里的文件
#include <QFileInfo>           // 20261107 ZJH 场景 calibgrab：找编码板实拍图
#include <QStandardItemModel>  // 20261107 ZJH 场景 calibboards：板型下拉里「下一版支持」那一项灰着
#include <QFormLayout>         // 20261107 ZJH 场景 calibboards：格距 / 圆心距那一行的标签字
#include <QCheckBox>           // 20261107 ZJH 场景 calibboards：反色
#include <QSpinBox>            // 20261107 ZJH 场景 calibboards：列数 / 行数
#include <QJsonDocument>       // 20261108 ZJH 场景 calibrecog：写一份已有标定文件
#include <QJsonObject>         // 20261108 ZJH 场景 calibrecog：同上
#include <QPlainTextEdit>      // 20261107 ZJH 场景 calibboards：求解结果
#include "CalibBoardSynth.h"   // 20261107 ZJH 场景 calibboards：合成的对称圆点板图（AlignSim 画法）
#include "StationFrameSource.h"   // 20261111 ZJH 场景 routefirstoff：运行画面认的路（imageSourceRoutesOf）
#include "CpkQuickAdd.h"          // 20261111 ZJH 场景 routeunit：把一个值加进 CPK 统计（addToolFieldToCpk）
#include <QDateTime>              // 20261111 ZJH 场景 routeident：把图的修改时刻拨后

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

    bool setUp(const QString& strRoot, const std::function<void(qv::Solution&)>& fnExtra = {}) {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261011 ZJH 真插件
        QString strBuiltinErr;                                                                                // 20261011 ZJH Q2d-T8：内置流程工具（与组合根同口径）
        qv::registerBuiltinFlowTools(registry, &strBuiltinErr);
        qv::StationDef st;                         // 20261011 ZJH 检测工位：图像源 → 形状匹配 → 几何运算 → {卡尺, 斑点} → 判定（20261103 ZJH 中间原是位置修正，随它删掉换成同样有必填整节点引用的几何运算）
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");  // 20261011 ZJH 本机执行（编辑器只编本机工位）
        st.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
                      << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"))
                      << mk(QStringLiteral("斑点"), QStringLiteral("Blob")) << mk(QStringLiteral("判定"), QStringLiteral("Judge"));
        st.flow.nodes[2].params.set(QStringLiteral("nodeA"), QStringLiteral("形状匹配"));   // 20261011 ZJH 几何运算读形状匹配（两个元素都必填）
        st.flow.nodes[2].params.set(QStringLiteral("nodeB"), QStringLiteral("形状匹配"));   // 20261103 ZJH 第二个元素也填上（原位置修正单点只要 nodeA）
        auto fnLink = [&st](const char* a, const char* b) { st.flow.edges << qv::FlowEdge{QString::fromUtf8(a), QString::fromUtf8(b)}; };
        fnLink("图像源", "形状匹配");
        fnLink("形状匹配", "几何运算");
        fnLink("几何运算", "卡尺");
        fnLink("几何运算", "斑点");
        fnLink("卡尺", "判定");
        fnLink("斑点", "判定");
        sol.stations.push_back(st);
        if (fnExtra) fnExtra(sol);   // 20261011 ZJH Q2d-T8：场景自己加的工位 / 节点（编辑器构造之前）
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
    // 20261011 ZJH ① 插入：接在几何运算下面、自动连图、选中、进方案
    // 20261029 ZJH P3 终审修 F2 起插入缺省接进链里；本场景要一把与卡尺、斑点并排的新卡尺（④⑧ 靠它不在判定上游），走并列分支（接链见场景 splice）
    const QString strNew = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("几何运算"), &strWhy, true);
    pump(100);
    expect(!strNew.isEmpty(), "insert returns the new name", strWhy);
    std::printf("info inserted=%s\n", qPrintable(strNew));
    expect(pEd->draftModel().flow().predecessors(strNew) == QStringList{QStringLiteral("几何运算")}, "new tool hangs below the anchor");
    expect(pEd->draftModel().imageInputOf(strNew) == QStringLiteral("图像源.image"), "image auto-wired to the nearest upstream image",
           pEd->draftModel().imageInputOf(strNew));
    expect(pEd->currentNode() == strNew, "new tool selected", pEd->currentNode());
    expect(pRig->live().node(strNew) != nullptr && pRig->liveEdge(QStringLiteral("几何运算"), strNew), "insert applied into the solution");
    // 20261011 ZJH ② 一步撤销 / 重做
    pEd->undoRedo(true);
    pump(100);
    expect(pEd->draftModel().flow().node(strNew) == nullptr && pRig->live().node(strNew) == nullptr, "one undo removes the inserted tool");
    pEd->undoRedo(false);
    pump(100);
    expect(pRig->live().node(strNew) != nullptr && pRig->liveEdge(QStringLiteral("几何运算"), strNew), "redo re-inserts it");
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
    expect(!pEd->removeTrigger(QStringLiteral("几何运算"), QStringLiteral("卡尺"), &strWhy), "data edge not removable as a trigger");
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
    // 20261021 ZJH Q17-P2：跑了的框写本轮耗时（< 1 s 写毫秒、否则写秒）；没跑 / 跳过的不写
    b.nUs = 1234;
    qv::NodeBrief bSkip;
    bSkip.strNode = QStringLiteral("卡尺");
    bSkip.status = quartz::abi::ToolStatus::Skipped;
    pView->setBriefs({b, bSkip}, true);
    expect(pView->timeText(QStringLiteral("图像源")) == QStringLiteral("1.2 ms"), "box shows the run time", pView->timeText(QStringLiteral("图像源")));
    expect(pView->timeText(QStringLiteral("卡尺")).isEmpty(), "skipped box shows no time", pView->timeText(QStringLiteral("卡尺")));
    b.nUs = 2345678;
    pView->setBriefs({b}, true);
    expect(pView->timeText(QStringLiteral("图像源")) == QStringLiteral("2.35 s"), "long run time in seconds", pView->timeText(QStringLiteral("图像源")));
    // 20261026 ZJH P2-d2：没成的工具框上写原因（第一行）；成了的、跳过的、没写原因的不写
    qv::NodeBrief bFail;
    bFail.strNode = QStringLiteral("卡尺");
    bFail.status = quartz::abi::ToolStatus::Failed;
    bFail.strError = QStringLiteral("没找到边\n（阈值 30）");
    qv::NodeBrief bNg = b;
    bNg.strNode = QStringLiteral("斑点");
    bNg.bOk = false;
    bNg.strError = QStringLiteral("没套住");
    pView->setBriefs({b, bFail, bNg}, true);
    expect(pView->failNote(QStringLiteral("卡尺")) == QStringLiteral("没找到边") && pView->failNote(QStringLiteral("斑点")) == QStringLiteral("没套住"),
           "a failed or NG tool shows why on its box", pView->failNote(QStringLiteral("卡尺")));
    expect(pView->failNote(QStringLiteral("图像源")).isEmpty(), "a tool that ran fine shows no reason");
    bFail.status = quartz::abi::ToolStatus::Skipped;
    pView->setBriefs({b, bFail}, true);
    expect(pView->failNote(QStringLiteral("卡尺")).isEmpty(), "a skipped tool shows no reason");
    // 20261026 ZJH P2-d 评审 7：同状态角标的口径——输入坏 / 配置错 / 没找到 / 超时也写；被停的不写（不是它的毛病）
    qv::NodeBrief bBad = bFail;
    bBad.status = quartz::abi::ToolStatus::BadInput;
    bBad.strError = QStringLiteral("没有输入图");
    qv::NodeBrief bCfg = bNg;
    bCfg.status = quartz::abi::ToolStatus::ConfigError;
    bCfg.strError = QStringLiteral("尚未示教");
    qv::NodeBrief bMiss = bNg;
    bMiss.strNode = QStringLiteral("判定");
    bMiss.status = quartz::abi::ToolStatus::NotFound;
    bMiss.strError = QStringLiteral("没找到");
    pView->setBriefs({b, bBad, bCfg, bMiss}, true);
    expect(pView->failNote(QStringLiteral("卡尺")) == QStringLiteral("没有输入图") && pView->failNote(QStringLiteral("斑点")) == QStringLiteral("尚未示教")
           && pView->failNote(QStringLiteral("判定")) == QStringLiteral("没找到"), "bad input, config error and not found show why too", pView->failNote(QStringLiteral("斑点")));
    bBad.status = quartz::abi::ToolStatus::Timeout;
    bCfg.status = quartz::abi::ToolStatus::Aborted;
    pView->setBriefs({b, bBad, bCfg}, true);
    expect(pView->failNote(QStringLiteral("卡尺")) == QStringLiteral("没有输入图") && pView->failNote(QStringLiteral("斑点")).isEmpty(),
           "a timeout shows why, an aborted tool does not", pView->failNote(QStringLiteral("斑点")));
    pView->setBriefs({}, false);
    expect(!pView->notExecuted(QStringLiteral("卡尺")), "no hatch before any run");
    expect(pView->failNote(QStringLiteral("斑点")).isEmpty(), "no reason before any run");
    expect(pView->timeText(QStringLiteral("图像源")).isEmpty(), "no time before any run");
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
    expect(!pWs->chooseTarget(QStringLiteral("value"), QStringLiteral("几何运算"), QStringLiteral("nodeA")), "upstream tool is not a target");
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

// 20261011 ZJH 某类型第一个现场档小数参数的键（步进 / 改值用；没有 = 空）
QString firstFieldDouble(const qv::ToolRegistry& reg, const QString& strType) {
    for (const quartz::abi::ParamSpec& s : reg.paramSpecs(strType)) {
        if (s.type == quartz::abi::ParamType::Double && s.tier == quartz::abi::ParamTier::Field) return s.strKey;
    }
    return QString();
}

// 20261011 ZJH 场景 fixes（Q2b 评审修正轮）
int scenarioFixes(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolFlowView* pView = pEd->toolFlowView();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    if (!pView || !pWs) return 1;
    // 20261011 ZJH 两块部件做成可见的顶层窗口（编辑器本体藏着；隐藏时搜索条等「可见才做」的逻辑照不出来）
    QWidget* pFlowW = pEd->toolFlowWidget();
    pFlowW->setParent(nullptr);
    pFlowW->resize(420, 640);
    pFlowW->show();
    QWidget* pWsW = pEd->workspaceWidget();
    pWsW->setParent(nullptr);
    pWsW->resize(900, 640);
    pWsW->show();
    pump(100);
    QString strWhy;
    // 20261011 ZJH ── I1：插入之后视图马上画出锚点那条边，工作区马上有基准卡片
    const QString strBlob2 = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), QStringLiteral("几何运算"), &strWhy, true);   // 20261029 ZJH 并列（与卡尺、斑点并排）
    expect(!strBlob2.isEmpty(), "insert a second blob", strWhy);
    expect(pView->hasEdge(QStringLiteral("几何运算"), strBlob2), "view shows the anchor edge right after insert");
    expect(pWs->cardNodes(0).contains(QStringLiteral("几何运算")), "workspace shows the base card right after insert", pWs->cardNodes(0).join(QLatin1Char(',')));
    pump(100);
    // 20261011 ZJH ── C1：搜「斑」按 ↓ 到第二个；之后的刷新不把选中拽回第一个
    expect(pView->search(QStringLiteral("斑")), "search finds the blobs");
    pump(50);
    const QString strFirst = pView->selectedNode();   // 20261011 ZJH 第一个命中
    expect(pView->searchStep(1), "step to the second hit");
    pump(50);
    const QString strSecond = pView->selectedNode();
    std::printf("info search first=%s second=%s editor=%s count=%s\n", qPrintable(strFirst), qPrintable(strSecond), qPrintable(pEd->currentNode()),
                qPrintable(pView->searchCountText()));
    expect(!strSecond.isEmpty() && strSecond != strFirst, "stepping really moves to the second hit (not dragged back)", strFirst + QStringLiteral(" / ") + strSecond);
    expect(pView->searchCountText() == QStringLiteral("2/2"), "search count follows the step (not reset by a refresh)", pView->searchCountText());
    expect(pEd->currentNode() == strSecond, "editor follows the search hit", pEd->currentNode());
    const QString strCalKey = firstFieldDouble(pRig->registry, QStringLiteral("Caliper"));
    expect(!strCalKey.isEmpty(), "caliper has a field double");
    const qv::FlowNode* pCal0 = pRig->live().node(QStringLiteral("卡尺"));
    const double dCal0 = pCal0 ? pCal0->params.value(strCalKey).toDouble() : 0.0;
    pEd->setParamValue(QStringLiteral("卡尺"), strCalKey, dCal0 + 0.5, &strWhy);   // 20261011 ZJH 一次刷新（改参 → 工作区与工具流程重给）
    pump(100);
    expect(pView->selectedNode() == strSecond && pEd->currentNode() == strSecond && pView->searchCountText() == QStringLiteral("2/2"),
           "refresh keeps the search selection and count", pView->selectedNode() + QStringLiteral(" / ") + pEd->currentNode() + QStringLiteral(" / ") + pView->searchCountText());
    // 20261011 ZJH ── C2：选中卡尺；喂一条在线记录：工作区不重建，状态栏跟上耗时
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    const int nRebuild0 = pWs->rebuildCount();
    quartz::ui::RecordView rv;
    rv.strStation = QString::fromLatin1(kSt);
    rv.nRunSeq = 7;
    rv.bOk = true;
    auto pPack = std::make_shared<qv::DisplayPack>();
    qv::NodeBrief brief;
    brief.strNode = QStringLiteral("卡尺");
    brief.status = quartz::abi::ToolStatus::Ok;
    brief.bOk = true;
    brief.nUs = 760;
    pPack->nodes << brief;
    rv.pDisplay = pPack;
    pEd->onFlushed(QString::fromLatin1(kSt), rv, quartz::ui::StationCounters());
    pump(50);
    expect(pWs->rebuildCount() == nRebuild0, "a flushed record does not rebuild the workspace",
           QString::number(pWs->rebuildCount()) + QStringLiteral(" vs ") + QString::number(nRebuild0));
    expect(pWs->statusText().contains(QStringLiteral("0.76")), "status bar shows the record time", pWs->statusText());
    // 20261011 ZJH 行内输入：在卡尺第一个数值页签上敲「1」还没回车，别处一次刷新不许把它关掉或提交
    QString strNumTab;
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.eKind == WsTabKind::Number && strNumTab.isEmpty()) strNumTab = t.strKey;
    }
    const qv::FlowNode* pCal1 = pRig->live().node(QStringLiteral("卡尺"));
    const QVariant varBefore = pCal1 ? pCal1->params.value(strNumTab) : QVariant();
    expect(!strNumTab.isEmpty() && pWs->beginNumberEdit(strNumTab, QStringLiteral("1")), "inline edit started");
    const QString strBlobKey = firstFieldDouble(pRig->registry, QStringLiteral("Blob"));
    if (!strBlobKey.isEmpty()) {
        const qv::FlowNode* pB = pRig->live().node(QStringLiteral("斑点"));
        pEd->setParamValue(QStringLiteral("斑点"), strBlobKey, (pB ? pB->params.value(strBlobKey).toDouble() : 0.0) + 1.0, &strWhy);   // 20261011 ZJH 别处一次刷新
    }
    pump(100);
    expect(pWs->numberEditing(), "inline editor survives a refresh");
    const qv::FlowNode* pCal2 = pRig->live().node(QStringLiteral("卡尺"));
    expect(pCal2 && pCal2->params.value(strNumTab) == varBefore, "half-typed value not committed");
    pWs->cancelNumberEdit();
    pump(50);
    // 20261011 ZJH ── I2：源已在上游时改接输入图，改动进方案
    const QString strPre = pEd->insertTool(QStringLiteral("Preprocess"), QStringLiteral("预处理"), QStringLiteral("图像源"), &strWhy, true);   // 20261029 ZJH 并列（下一句才让它到卡尺上游）
    pump(100);
    expect(pEd->addTrigger(strPre, QStringLiteral("卡尺"), &strWhy), "make preprocess upstream of the caliper", strWhy);
    pump(100);
    QString strPreField;   // 20261011 ZJH 预处理出的图
    for (const FieldCand& c : paramSources(pEd->draftModel().effectiveFlow(), pRig->registry, QStringLiteral("卡尺"), QStringLiteral("imageFrom"))) {
        if (c.strNode == strPre && strPreField.isEmpty()) strPreField = c.strField;
    }
    expect(!strPreField.isEmpty(), "preprocess offers an image");
    expect(pEd->connectParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom"), strPre, strPreField, &strWhy), "re-connect the image", strWhy);
    pump(150);
    expect(pRig->liveParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom")) == strPre + QLatin1Char('.') + strPreField, "image re-connection reaches the solution",
           pRig->liveParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom")));
    // 20261011 ZJH ── I4：条件门不能当触发删；根上跟随基准的工具不能加触发（会悄悄成为它的基准来源）
    const QString strCond = pEd->insertTool(QStringLiteral("Condition"), QStringLiteral("条件"), QStringLiteral("判定"), &strWhy);
    const QString strSend = pEd->insertTool(QStringLiteral("SendResult"), QStringLiteral("发送结果"), strCond, &strWhy);
    pump(100);
    expect(!pEd->removeTrigger(strCond, strSend, &strWhy), "a condition gate is not removable as a trigger");
    expect(pRig->liveEdge(strCond, strSend), "gate edge still there");
    auto* pCanvas = qobject_cast<FlowCanvas*>(pEd->canvasWidget());
    const QString strRootCal = pCanvas ? pCanvas->addNodeAt(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QPointF(900.0, 40.0)) : QString();
    pump(100);
    expect(!strRootCal.isEmpty() && !pEd->addTrigger(QStringLiteral("形状匹配"), strRootCal, &strWhy), "trigger into a root base-follower refused");
    // 20261011 ZJH ── I5：断开必填的引用被拒、方案不动
    expect(!pEd->disconnectParam(QStringLiteral("几何运算"), QStringLiteral("nodeA"), QStringLiteral("形状匹配"), &strWhy), "disconnecting a required ref is refused");
    expect(pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("nodeA")) == QStringLiteral("形状匹配"), "required ref unchanged");
    // 20261011 ZJH ── I6c：连接之后别处把同一个键改成读同一个源的另一个字段，撤销这次连接不拆边
    QStringList lstBlobFields;
    for (const FieldCand& c : paramSources(pEd->draftModel().effectiveFlow(), pRig->registry, QStringLiteral("判定"), QStringLiteral("rule2Left"))) {
        if (c.strNode == strBlob2) lstBlobFields << c.strField;
    }
    expect(lstBlobFields.size() >= 2, "blob offers two numeric fields");
    if (lstBlobFields.size() >= 2) {
        expect(pEd->connectParam(QStringLiteral("判定"), QStringLiteral("rule2Left"), strBlob2, lstBlobFields.at(0), &strWhy), "connect judge rule2 to blob2", strWhy);
        pump(150);
        expect(pRig->liveEdge(strBlob2, QStringLiteral("判定")), "edge added for blob2");
        QString strErr;
        QStringList lstFixes;
        pRig->sol.setParam(QString::fromLatin1(kSt), QStringLiteral("判定"), QStringLiteral("rule2Left"), strBlob2 + QLatin1Char('.') + lstBlobFields.at(1), pRig->registry,
                           &strErr, &lstFixes);   // 20261011 ZJH 别处（面板）后写：仍读斑点 2
        pEd->undoRedo(true);
        pump(150);
        expect(pRig->liveEdge(strBlob2, QStringLiteral("判定")) && pRig->draftEdge(strBlob2, QStringLiteral("判定")), "undo keeps the edge while the param still reads the source");
    }
    // 20261011 ZJH ── I7 / I6a：草稿里放一个注册表没有的类型（同步一律失败）：写入口全拒、撤销栈不留重做
    if (pCanvas) pCanvas->addNodeAt(QStringLiteral("NoSuchType"), QStringLiteral("坏"), QPointF(1100.0, 40.0));
    pump(150);
    const qv::FlowNode* pCal3 = pRig->live().node(QStringLiteral("卡尺"));
    const double dCal3 = pCal3 ? pCal3->params.value(strCalKey).toDouble() : 0.0;
    expect(!pEd->setParamValue(QStringLiteral("卡尺"), strCalKey, dCal3 + 1.0, &strWhy), "value write refused while the draft cannot be synced");
    const qv::FlowNode* pCal4 = pRig->live().node(QStringLiteral("卡尺"));
    expect(pCal4 && std::abs(pCal4->params.value(strCalKey).toDouble() - dCal3) < 1e-9, "value unchanged in the solution");
    QString strPreNum;
    for (const FieldCand& c : paramSources(pEd->draftModel().effectiveFlow(), pRig->registry, QStringLiteral("判定"), QStringLiteral("rule3Left"))) {
        if (c.strNode == strPre && strPreNum.isEmpty()) strPreNum = c.strField;
    }
    if (!strPreNum.isEmpty()) {
        expect(!pEd->connectParam(QStringLiteral("判定"), QStringLiteral("rule3Left"), strPre, strPreNum, &strWhy), "connect refused while the draft cannot be synced");
        expect(!pEd->draftModel().undoStack()->canRedo(), "a refused connect leaves no redo entry");
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 branch（Q2d-T5 / T6）：条件的两支——加条件支、加默认支、改挂（一步可撤销）、断开（撤销回来仍是默认支）、拒绝不留半截
int scenarioBranch(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    QString strWhy;
    // 20261011 ZJH ① 插一个条件到形状匹配下面
    const QString strGate = pEd->insertTool(QStringLiteral("Condition"), QStringLiteral("条件"), QStringLiteral("形状匹配"), &strWhy, true);   // 20261029 ZJH 并列（条件挂在旁边，两支下面再接）
    pump(100);
    expect(!strGate.isEmpty(), "insert a condition", strWhy);
    const auto fnLiveBranch = [pRig](const QString& a, const QString& b) -> QString {   // 20261011 ZJH 方案里这条边的分支（没有边 = "<none>"）
        for (const qv::FlowEdge& e : pRig->live().edges) {
            if (e.strFrom == a && e.strTo == b) return e.strBranch;
        }
        return QStringLiteral("<none>");
    };
    // 20261011 ZJH ② 条件支：条件 → 卡尺
    expect(pEd->addBranch(strGate, QStringLiteral("卡尺"), false, &strWhy), "add a pass branch", strWhy);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("卡尺")).isEmpty(), "pass branch applied as a plain gate edge", fnLiveBranch(strGate, QStringLiteral("卡尺")));
    // 20261011 ZJH ③ 默认支：条件 → 斑点
    expect(pEd->addBranch(strGate, QStringLiteral("斑点"), true, &strWhy), "add a default branch", strWhy);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("斑点")) == QStringLiteral("else"), "default branch applied", fnLiveBranch(strGate, QStringLiteral("斑点")));
    expect(quartz::ui::toolEdgeKind(pEd->draftModel().effectiveFlow(), &pRig->registry, strGate, QStringLiteral("斑点")) == ToolEdgeKind::GateElse, "drawn kind is GateElse");
    // 20261011 ZJH ④ 卡尺改挂默认支：一步；撤销回条件支、重做回默认支
    expect(pEd->addBranch(strGate, QStringLiteral("卡尺"), true, &strWhy), "move a target to the default branch", strWhy);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("卡尺")) == QStringLiteral("else"), "re-branched in place", fnLiveBranch(strGate, QStringLiteral("卡尺")));
    pEd->undoRedo(true);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("卡尺")).isEmpty(), "one undo puts it back on the pass branch", fnLiveBranch(strGate, QStringLiteral("卡尺")));
    pEd->undoRedo(false);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("卡尺")) == QStringLiteral("else"), "redo moves it again");
    // 20261011 ZJH ⑤ 断开默认支；撤销回来仍是默认支
    expect(pEd->removeBranch(strGate, QStringLiteral("斑点"), &strWhy), "remove a default branch", strWhy);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("斑点")) == QStringLiteral("<none>"), "edge removed from the solution");
    pEd->undoRedo(true);
    pump(100);
    expect(fnLiveBranch(strGate, QStringLiteral("斑点")) == QStringLiteral("else"), "undo brings back a default branch", fnLiveBranch(strGate, QStringLiteral("斑点")));
    // 20261011 ZJH ⑥ 拒绝：连到上游（成环）、从非条件连、已经是这一支、断开非条件的边
    const qsizetype nEdges = pRig->live().edges.size();
    expect(!pEd->addBranch(strGate, QStringLiteral("图像源"), true, &strWhy) && !strWhy.isEmpty(), "upstream target refused");
    expect(!pEd->addBranch(QStringLiteral("卡尺"), QStringLiteral("判定"), true, &strWhy) && !strWhy.isEmpty(), "non-condition source refused");
    expect(!pEd->addBranch(strGate, QStringLiteral("卡尺"), true, &strWhy) && !strWhy.isEmpty(), "same branch twice refused");
    expect(!pEd->removeBranch(QStringLiteral("几何运算"), QStringLiteral("卡尺"), &strWhy) && !strWhy.isEmpty(), "non-condition edge not removable as a branch");
    expect(pRig->live().edges.size() == nEdges, "refusals change nothing");
    // 20261011 ZJH ⑦ Q2d-T6 界面：工具流程画出两支（种类分得开）；选中条件，工作区下沿有「条件 ✓」「默认 ⚡」两个页签、卡片各归各的
    ToolFlowView* pView = pEd->toolFlowView();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    pump(100);
    expect(pView->edgeKindOf(strGate, QStringLiteral("卡尺")) == static_cast<int>(ToolEdgeKind::GateElse), "flow draws the default branch",
           QString::number(pView->edgeKindOf(strGate, QStringLiteral("卡尺"))));
    expect(pView->edgeKindOf(strGate, QStringLiteral("斑点")) == static_cast<int>(ToolEdgeKind::GateElse), "flow draws the restored default branch");
    pEd->focusNode(QString::fromLatin1(kSt), strGate);
    pump(100);
    expect(pWs->elseTabVisible(), "a condition shows the default tab");
    expect(pWs->cardNodes(4).contains(QStringLiteral("卡尺")) && pWs->cardNodes(4).contains(QStringLiteral("斑点")), "default cards under the default tab",
           pWs->cardNodes(4).join(QLatin1Char(',')));
    expect(!pWs->cardNodes(3).contains(QStringLiteral("卡尺")), "pass tab does not list a default-branch target", pWs->cardNodes(3).join(QLatin1Char(',')));
    // 20261011 ZJH 评审 B-I5：默认支那一列的卡片双击也切过去（悬停提示写着「双击切到」）
    expect(pWs->activateCard(QStringLiteral("斑点")), "double-clicking a default-branch card switches to it");
    pump(100);
    expect(pEd->currentNode() == QStringLiteral("斑点"), "switched to the default-branch tool", pEd->currentNode());
    pEd->focusNode(QString::fromLatin1(kSt), strGate);   // 20261011 ZJH 回到条件（下面从它的页签菜单做）
    pump(100);
    // 20261011 ZJH ⑧ 从页签菜单：判定挂到条件支、再从默认页签断开斑点
    expect(pWs->addBranchTo(QStringLiteral("判定"), false), "add a pass branch from the tab menu");
    pump(150);
    expect(fnLiveBranch(strGate, QStringLiteral("判定")).isEmpty(), "pass branch from the menu applied", fnLiveBranch(strGate, QStringLiteral("判定")));
    expect(pWs->removeBranchTo(QStringLiteral("斑点")), "remove a default branch from the tab menu");
    pump(150);
    expect(fnLiveBranch(strGate, QStringLiteral("斑点")) == QStringLiteral("<none>"), "default branch removed via the menu");
    expect(!pWs->addBranchTo(QStringLiteral("图像源"), true), "upstream target is not offered");
    // 20261011 ZJH ⑨ 不是条件：没有默认页签
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(100);
    expect(!pWs->elseTabVisible(), "a non-condition has no default tab");
    // 20261011 ZJH 设了 QUARTZ_SHOT_DIR 就把工具流程与工作区拼一张图（文档 / 人工看效果用，用例本身不依赖）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        pEd->focusNode(QString::fromLatin1(kSt), strGate);
        pView->resize(420, 720);
        pWs->resize(980, 720);
        pView->show();
        pWs->show();
        pump(300);
        const QPixmap pmFlow = pView->grab();
        const QPixmap pmWs = pWs->grab();
        QPixmap pm(pmFlow.width() + pmWs.width(), std::max(pmFlow.height(), pmWs.height()));
        pm.fill(Qt::white);
        QPainter painter(&pm);
        painter.drawPixmap(0, 0, pmFlow);
        painter.drawPixmap(pmFlow.width(), 0, pmWs);
        painter.end();
        pm.save(strShotDir + QStringLiteral("/q2d-else-branch.png"));
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 trigger（Q2d-T8）：工位 S1 的「触发S2」触发软触发工位 S2——工具库里插得到触发工位；打开 S2，工具流程顶上写着由谁触发，点它切到 S1 那个节点
int scenarioTrigger(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    const bool bUp = pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef s2;   // 20261011 ZJH 被触发的工位：软触发、只有图像源
        s2.strName = QStringLiteral("S2");
        s2.strExecutor = QStringLiteral("local");
        s2.trigger = qv::TriggerMode::Software;
        s2.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"));
        sol.stations.push_back(s2);
        qv::StationDef* pS1 = sol.station(QString::fromLatin1(kSt));
        qv::FlowNode trig = mk(QStringLiteral("触发S2"), QStringLiteral("TriggerStation"));
        trig.params.set(QStringLiteral("target"), QStringLiteral("S2"));
        pS1->flow.nodes << trig;
        pS1->flow.edges << qv::FlowEdge{QStringLiteral("判定"), QStringLiteral("触发S2")};
    });
    expect(bUp, "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolFlowView* pView = pEd->toolFlowView();
    QString strWhy;
    // 20261011 ZJH ① S1 自己没被谁触发：顶上不写
    pump(100);
    expect(pView->incomingTriggerText().isEmpty(), "no banner on an untriggered station", pView->incomingTriggerText());
    // 20261011 ZJH ② 工具库里有触发工位：插到判定下面
    const QString strNew = pEd->insertTool(QStringLiteral("TriggerStation"), QStringLiteral("触发工位"), QStringLiteral("判定"), &strWhy);
    pump(100);
    expect(!strNew.isEmpty() && pRig->live().node(strNew) != nullptr, "trigger tool inserted from the library", strWhy);
    // 20261011 ZJH ③ 打开 S2：顶上写「由 S1 的触发S2 触发」，点它切回 S1、选中那个节点（走用户换工位那条路：宿主跟得上）
    pEd->openStation(QStringLiteral("S2"));
    pump(150);
    expect(pEd->currentStation() == QStringLiteral("S2"), "opened S2", pEd->currentStation());
    expect(pView->incomingTriggerText().contains(QStringLiteral("S1")) && pView->incomingTriggerText().contains(QStringLiteral("触发S2")),
           "banner names the triggering station and node", pView->incomingTriggerText());
    QSignalSpy spy(pEd, &FlowEditController::stationSwitched);
    expect(pView->activateIncomingTrigger(0), "click the banner");
    pump(200);
    expect(pEd->currentStation() == QString::fromLatin1(kSt), "jumped to the triggering station", pEd->currentStation());
    expect(pEd->currentNode() == QStringLiteral("触发S2"), "the trigger node is selected", pEd->currentNode());
    expect(spy.count() == 1, "the host hears the station switch", QString::number(spy.count()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 group（Q2d-T10）：Ctrl+点选两个 → Ctrl+G 收成一个群组框（进方案、不重建运行）、撤销 / 重做；不凸的拒；改群组名；
// Ctrl+U 拆开；删群组 = 删成员、一步撤销回来（群组也回来）
int scenarioGroup(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolFlowView* pView = pEd->toolFlowView();
    // 20261011 ZJH 结构同步（整份替换进方案、运行欠一次重建）的次数——只改群组走版面那条路，一次都不该有
    int nRebuilds = 0;
    QObject::connect(pEd, &FlowEditController::topologyApplied, pEd, [&nRebuilds](const QString&) { ++nRebuilds; });
    QString strWhy;
    pump(100);
    // 20261011 ZJH ① Ctrl+点选卡尺、斑点 → Ctrl+G
    expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ctrlClickNode(QStringLiteral("斑点")), "ctrl-click two tools");
    expect(pView->multiSelection().size() == 2, "two tools in the selection", pView->multiSelection().join(QLatin1Char(',')));
    expect(pView->groupSelection(), "Ctrl+G groups the selection");
    pump(200);
    const QString strGroup = qv::groupOf(pRig->live(), QStringLiteral("卡尺"));
    expect(strGroup == QStringLiteral("组合"), "group written into the solution", strGroup);
    expect(qv::groupOf(pRig->live(), QStringLiteral("斑点")) == strGroup, "both members in the group");
    expect(nRebuilds == 0, "grouping does not rebuild the runtime", QString::number(nRebuilds));
    expect(pView->shownNodes().contains(strGroup) && !pView->shownNodes().contains(QStringLiteral("卡尺")) && !pView->shownNodes().contains(QStringLiteral("斑点")),
           "the flow shows one group box", pView->shownNodes().join(QLatin1Char(',')));
    expect(pView->isGroup(strGroup), "the box is a group");
    expect(pView->hasEdge(QStringLiteral("几何运算"), strGroup) && pView->hasEdge(strGroup, QStringLiteral("判定")), "edges go to the group box");
    // 20261011 ZJH 设了 QUARTZ_SHOT_DIR 就存一张工具流程截图（刚组合完：群组框选中）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        pView->resize(420, 640);
        pView->show();
        pump(300);
        pView->grab().save(strShotDir + QStringLiteral("/q2d-group.png"));
    }
    // 20261011 ZJH 搜成员名：命中它的群组框
    expect(pView->search(QStringLiteral("斑点")) && pView->selectedNode() == strGroup, "search finds a tool inside the group", pView->selectedNode());
    // 20261011 ZJH ② 撤销 / 重做
    pEd->undoRedo(true);
    pump(200);
    expect(qv::groupOf(pRig->live(), QStringLiteral("卡尺")).isEmpty(), "undo removes the group from the solution");
    expect(pView->shownNodes().contains(QStringLiteral("卡尺")), "undo shows the tools again");
    pEd->undoRedo(false);
    pump(200);
    expect(qv::groupOf(pRig->live(), QStringLiteral("卡尺")) == strGroup, "redo groups again");
    // 20261011 ZJH ③ 不凸的选择：判定 + 形状匹配（几何运算、群组夹在中间）——拒、方案不动
    expect(pView->clickNode(QStringLiteral("判定")) && pView->ctrlClickNode(QStringLiteral("形状匹配")), "select a non-convex pair");
    expect(!pView->groupRefusal().isEmpty(), "the menu greys out grouping and says why", pView->groupRefusal());
    expect(!pView->groupSelection(), "a non-convex selection is refused");
    pump(100);
    expect(qv::flowGroups(pRig->live()).size() == 1, "refusal changes nothing");
    // 20261011 ZJH ④ 改群组名（不能撞工具名）
    expect(pEd->renameGroup(strGroup, QStringLiteral("测量"), &strWhy), "rename a group", strWhy);
    pump(200);
    expect(qv::groupOf(pRig->live(), QStringLiteral("卡尺")) == QStringLiteral("测量"), "renamed in the solution");
    expect(!pEd->renameGroup(QStringLiteral("测量"), QStringLiteral("判定"), &strWhy) && !strWhy.isEmpty(), "a group cannot take a tool's name");
    // 20261011 ZJH ⑤ 选中群组 → Ctrl+U
    expect(pView->clickNode(QStringLiteral("测量")), "click the group box");
    expect(pView->ungroupSelected(), "Ctrl+U ungroups");
    pump(200);
    expect(qv::groupOf(pRig->live(), QStringLiteral("卡尺")).isEmpty() && pView->shownNodes().contains(QStringLiteral("卡尺")), "ungrouped");
    // 20261011 ZJH ⑥ 再组上 → 删群组（删成员）→ 一步撤销：成员与群组都回来
    expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ctrlClickNode(QStringLiteral("斑点")) && pView->groupSelection(), "group again");
    pump(200);
    const QString strG2 = qv::groupOf(pRig->live(), QStringLiteral("卡尺"));
    expect(!strG2.isEmpty(), "regrouped", strG2);
    expect(pEd->deleteGroup(strG2, &strWhy), "delete a group", strWhy);
    pump(250);
    expect(pRig->live().node(QStringLiteral("卡尺")) == nullptr && pRig->live().node(QStringLiteral("斑点")) == nullptr, "members deleted");
    pEd->undoRedo(true);
    pump(250);
    expect(pRig->live().node(QStringLiteral("卡尺")) != nullptr && pRig->live().node(QStringLiteral("斑点")) != nullptr, "undo brings the members back");
    expect(qv::groupOf(pRig->live(), QStringLiteral("卡尺")) == strG2, "undo brings the group back", qv::groupOf(pRig->live(), QStringLiteral("卡尺")));
    // 20261011 ZJH 评审 B-I2：双击群组框——不清空选中（画布还选着它的成员、视图还选着群组框）
    expect(pView->doubleClickNode(strG2), "double-click the group box");
    pump(150);
    expect(!pEd->currentNode().isEmpty() && pView->selectedNode() == strG2, "double-clicking a group keeps the selection",
           pEd->currentNode() + QStringLiteral(" / ") + pView->selectedNode());
    // 20261011 ZJH 评审 B-I3：多选按 Del——选中的都删（一个宏、一步撤回）
    expect(pEd->ungroupGroup(strG2, &strWhy), "ungroup before the multi-delete", strWhy);
    pump(150);
    expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ctrlClickNode(QStringLiteral("斑点")), "select two tools again");
    expect(pView->deleteSelection(), "Del deletes the multi-selection");
    pump(250);
    expect(pRig->live().node(QStringLiteral("卡尺")) == nullptr && pRig->live().node(QStringLiteral("斑点")) == nullptr, "both selected tools deleted");
    pEd->undoRedo(true);
    pump(250);
    expect(pRig->live().node(QStringLiteral("卡尺")) != nullptr && pRig->live().node(QStringLiteral("斑点")) != nullptr, "one undo brings both back");
    // 20261011 ZJH 评审 B-I4：新工具的名字不能撞群组名（撞了，群组会被当坏条目静默解散）
    expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ctrlClickNode(QStringLiteral("斑点")) && pView->groupSelection(), "group for the name clash");
    pump(150);
    const QString strG3 = qv::groupOf(pRig->live(), QStringLiteral("卡尺"));
    expect(pEd->renameGroup(strG3, QStringLiteral("预处理"), &strWhy), "rename the group to a tool's display name", strWhy);
    pump(150);
    const QString strPre = pEd->insertTool(QStringLiteral("Preprocess"), QStringLiteral("预处理"), QStringLiteral("判定"), &strWhy);
    pump(250);
    expect(!strPre.isEmpty() && strPre != QStringLiteral("预处理"), "the new tool gets another name", strPre + QStringLiteral(" / ") + strWhy);
    expect(pView->isGroup(QStringLiteral("预处理")), "the group survives the insert");
    // 20261011 ZJH 评审 B-I1：群组被别处的编辑弄得不凸（收不起来、照原样画成员）——选中成员 Ctrl+U 照样能取消组合
    expect(pEd->ungroupGroup(QStringLiteral("预处理"), &strWhy), "ungroup before the convexity case", strWhy);
    pump(150);
    expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ctrlClickNode(QStringLiteral("判定")) && pView->groupSelection(), "group caliper + judge");
    pump(150);
    const QString strG4 = qv::groupOf(pRig->live(), QStringLiteral("卡尺"));
    expect(!strG4.isEmpty(), "grouped caliper + judge", strG4);
    expect(pEd->addTrigger(QStringLiteral("卡尺"), QStringLiteral("斑点"), &strWhy), "a trigger elsewhere makes the group non-convex", strWhy);
    pump(250);
    expect(!pView->isGroup(strG4) && pView->shownNodes().contains(QStringLiteral("卡尺")), "the broken group is drawn as its members",
           pView->shownNodes().join(QLatin1Char(',')));
    expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ungroupSelected(), "Ctrl+U on a member ungroups the broken group");
    pump(150);
    expect(qv::groupOf(pRig->live(), QStringLiteral("卡尺")).isEmpty(), "the broken group is gone", qv::groupOf(pRig->live(), QStringLiteral("卡尺")));
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 groupws（Q2d-T11）：判定先点名卡尺与斑点，再组 {斑点, 判定}；点群组框 → 工作区按群组出：
// 只露跨边界的（判定.useNodes 读组外的卡尺、斑点.imageFrom 读图像源、斑点的常用数值），名字带成员；改值写到成员；
// 改接 / 断开组外连接；组内的不是候选；不能加触发、没有「+」；状态栏不写耗时；画布选的是有图的成员
int scenarioGroupWs(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261011 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolFlowView* pView = pEd->toolFlowView();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    // 20261011 ZJH 工作区做成可见的顶层窗口（行内输入框「露着才算开着」；弧线落点要按露着的页签算）
    QWidget* pWsW = pEd->workspaceWidget();
    pWsW->setParent(nullptr);
    pWsW->resize(980, 560);
    pWsW->show();
    pump(100);
    // 20261011 ZJH ① 判定点名卡尺、斑点（普通工作区；点名列表的候选字段是 ok，写进参数的是工具名）
    expect(pView->clickNode(QStringLiteral("判定")), "select the judge");
    pump(100);
    expect(pWs->chooseSource(QStringLiteral("useNodes"), QStringLiteral("卡尺"), QStringLiteral("ok")), "judge lists the caliper");
    pump(200);
    expect(pWs->chooseSource(QStringLiteral("useNodes"), QStringLiteral("斑点"), QStringLiteral("ok")), "judge lists the blob");
    pump(200);
    const QString strUse = pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes"));
    expect(strUse.contains(QStringLiteral("卡尺")) && strUse.contains(QStringLiteral("斑点")), "both listed", strUse);
    // 20261011 ZJH ② 组 {斑点, 判定}，点群组框
    expect(pView->clickNode(QStringLiteral("斑点")) && pView->ctrlClickNode(QStringLiteral("判定")) && pView->groupSelection(), "group blob + judge");
    pump(200);
    const QString strGroup = qv::groupOf(pRig->live(), QStringLiteral("判定"));
    expect(!strGroup.isEmpty(), "grouped", strGroup);
    expect(pView->clickNode(strGroup), "click the group box");
    pump(200);
    expect(pWs->model().bGroup && pWs->model().strNode == strGroup, "the workspace shows the group", pWs->model().strNode);
    expect(pEd->currentNode() == QStringLiteral("斑点"), "the canvas selects the member that has an image", pEd->currentNode());
    // 20261011 ZJH 工作区露着时重建：每排横向滚动区要撑得下内容（新页签是排队显示的，量高度时还没露出来就量矮了、页签被裁掉）
    bool bRowsFit = true;   // 20261011 ZJH 每排都够高
    QString strRows;        // 20261011 ZJH 每排「视口高 / 内容要的高」
    for (QScrollArea* pScroll : pWs->findChildren<QScrollArea*>()) {
        if (!pScroll->property("wsHScroll").toBool() || !pScroll->widget() || pScroll->isHidden()) continue;
        const int nNeed = pScroll->widget()->sizeHint().height();
        strRows += QStringLiteral("%1/%2 ").arg(pScroll->viewport()->height()).arg(nNeed);
        if (pScroll->viewport()->height() < nNeed) bRowsFit = false;
    }
    expect(bRowsFit, "workspace rows are tall enough after a visible rebuild", strRows);
    const QStringList lstKeys = pWs->paramTabKeys();
    expect(lstKeys.contains(QStringLiteral("判定.useNodes")) && lstKeys.contains(QStringLiteral("斑点.imageFrom")), "boundary connectors exposed with tool names",
           lstKeys.join(QLatin1Char(',')));
    expect(!lstKeys.contains(QStringLiteral("useNodes")) && !lstKeys.contains(QStringLiteral("imageFrom")), "no bare keys");
    // 20261011 ZJH ③ 改值写到成员（斑点的第一个常用数值）
    QString strNum;   // 20261011 ZJH 那个数值页签的标识
    QString strNumKey;
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.eKind == WsTabKind::Number && t.strOwner == QStringLiteral("斑点") && strNum.isEmpty()) {
            strNum = t.tabId();
            strNumKey = t.strKey;
        }
    }
    expect(!strNum.isEmpty(), "the member's common numbers are exposed");
    const QString strBefore = pRig->liveParam(QStringLiteral("斑点"), strNumKey);
    expect(pWs->stepNumber(strNum, 1), "step a member's number", strNum);
    pump(250);
    expect(pRig->liveParam(QStringLiteral("斑点"), strNumKey) != strBefore, "the value is written to the member", pRig->liveParam(QStringLiteral("斑点"), strNumKey));
    // 20261011 ZJH 刚重建过（旧页签只是藏起来等 deleteLater，同名的还在）：行内输入要开在露着的那个页签上
    expect(pWs->beginNumberEdit(strNum, QStringLiteral("5")) && pWs->numberEditing(), "inline edit opens on the live tab after a rebuild");
    pWs->cancelNumberEdit();
    pump(50);
    // 20261011 ZJH ④ 改接：再点名组外的形状匹配；组内的斑点不是候选
    expect(pWs->chooseSource(QStringLiteral("判定.useNodes"), QStringLiteral("形状匹配"), QStringLiteral("ok")), "connect another outside tool");
    pump(250);
    expect(pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes")).contains(QStringLiteral("形状匹配")), "connected in the solution",
           pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes")));
    expect(!pWs->chooseSource(QStringLiteral("判定.useNodes"), QStringLiteral("斑点"), QStringLiteral("ok")), "an inside tool is not a candidate");
    // 20261011 ZJH ⑤ 断开组外的卡尺：页签还在（还读着组外的形状匹配）
    expect(pWs->chooseDisconnect(QStringLiteral("判定.useNodes"), QStringLiteral("卡尺")), "disconnect an outside connection");
    pump(250);
    expect(!pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes")).contains(QStringLiteral("卡尺")), "disconnected in the solution",
           pRig->liveParam(QStringLiteral("判定"), QStringLiteral("useNodes")));
    expect(pWs->paramTabKeys().contains(QStringLiteral("判定.useNodes")), "the tab stays");
    // 20261011 ZJH ⑥ 不能加触发、没有「+」；状态栏只写群组名（MERLIC：群组不提供处理时间）
    expect(!pWs->addTriggerFrom(QStringLiteral("卡尺")), "groups cannot add triggers");
    expect(pWs->model().lstMoreParams.isEmpty() && pWs->model().lstMoreResults.isEmpty(), "groups cannot add parameters");
    expect(pWs->statusText() == strGroup, "status shows the group name only", pWs->statusText());
    // 20261011 ZJH 评审 B-M3：群组工作区的 × 说清是删群组（连里面的工具）
    expect(pWs->deleteButtonTip().contains(QStringLiteral("群组")), "the delete button says it deletes the group", pWs->deleteButtonTip());
    // 20261011 ZJH 评审 B-M9：群组页签再多，工作区最小宽度也不涨（无边框全屏主窗不被撑宽）
    expect(pWs->minimumSizeHint().width() <= 640, "the group workspace does not demand more width", QString::number(pWs->minimumSizeHint().width()));
    // 20261011 ZJH 设了 QUARTZ_SHOT_DIR 就存一张群组工作区的截图
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        pump(400);
        pWsW->grab().save(strShotDir + QStringLiteral("/q2d-group-ws.png"));
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q5-T4 场景 touchview：视图取样模式（进 / 退、三态预览、确认态自清、与拖框互斥）与预览条「取样」「调优」按钮（不建编辑器）
int scenarioTouchView(const QString&) {
    auto* pStrip = new PreviewStrip();   // 20261012 ZJH 故意不释放（_Exit 退出）
    pStrip->setRoiBarEnabled(true);
    pStrip->resize(900, 640);
    pStrip->show();
    pump(200);
    HalconView* pView = pStrip->view();
    expect(pView != nullptr, "strip has a view");
    if (!pView) return 1;
    HalconCpp::HImage img;
    img.GenImageConst("byte", 400, 300);
    pView->beginStaticImage(img);
    pView->fitToWindow();
    pump(100);
    // 20261012 ZJH 按钮：不可用时两颗都灰、提示写原因；可用时点「取样」发开、点「调优」发一次
    pStrip->setTouchState(false, false, QStringLiteral("只有卡尺、找圆、拟合直线能取样"));
    expect(!pStrip->touchButtonEnabled() && !pStrip->tuneButtonEnabled(), "touch / tune greyed when unavailable");
    expect(pStrip->touchButtonTip().contains(QStringLiteral("卡尺")), "tip says why", pStrip->touchButtonTip());
    pStrip->setTouchState(true, false, QString());
    bool bToggled = false;
    QObject::connect(pStrip, &PreviewStrip::touchToggled, [&bToggled](bool b) { bToggled = b; });
    int nTune = 0;
    QObject::connect(pStrip, &PreviewStrip::tuneClicked, [&nTune] { ++nTune; });
    pStrip->clickTouchButton();
    expect(bToggled, "clicking the touch button asks to turn touch on");
    pStrip->clickTuneButton();
    expect(nTune == 1, "tune button emits once");
    pStrip->setTouchState(true, true, QString());
    expect(pStrip->touchButtonChecked(), "touch button pressed while touch is on");
    // 20261012 ZJH 视图取样模式
    expect(pView->beginTouch(), "view enters touch mode");
    expect(pView->touchActive(), "touch active");
    quartz::abi::OverlayItem it;
    it.kind = quartz::abi::OverlayKind::Polyline;
    it.pts = {QPointF(10.0, 10.0), QPointF(100.0, 100.0)};
    pView->setTouchPreview({it}, HalconView::TouchShade::Hover);
    expect(pView->touchPreviewCount() == 1 && pView->touchShade() == HalconView::TouchShade::Hover, "hover preview set");
    pView->setTouchPreview({it}, HalconView::TouchShade::Confirmed);
    pump(900);
    expect(pView->touchPreviewCount() == 0 && pView->touchShade() == HalconView::TouchShade::None, "confirmed preview clears itself");
    pView->setTouchPreview({it}, HalconView::TouchShade::Conflict);
    expect(pView->touchShade() == HalconView::TouchShade::Conflict, "conflict shade");
    pView->setTouchPreview({}, HalconView::TouchShade::Hover);
    expect(pView->touchShade() == HalconView::TouchShade::None, "empty preview means none");
    pView->endTouch();
    expect(!pView->touchActive(), "touch ended");
    // 20261012 ZJH 互斥：拖框开着时进不了取样；开拖框会收掉取样
    pView->beginRoiDraw(QStringLiteral("rect1"));
    expect(!pView->beginTouch(), "touch refused while drawing a box");
    pView->cancelRoiDraw();
    expect(pView->beginTouch(), "touch allowed after the box drawing ends");
    pView->beginRoiDraw(QStringLiteral("rect1"));
    expect(!pView->touchActive(), "starting a box drawing ends touch");
    pView->cancelRoiDraw();
    // 20261012 ZJH Q5 评审 B-1：取样态下双击不「适应窗口」、不再转调「按下」（原来第二次松手会按新缩放在别处再写一次，Ctrl 双击连加两把）。
    // 离屏没有 HALCON 窗口：发不出 touchClicked（换算要窗口），缩放也只有适应窗口改得动——先把预览条放大（视野不跟着变，按新宽度读出的倍率
    // 就不再是「适应」），双击后倍率不变、按下没被重新记上；退出取样后双击照旧适应窗口
    // 20261104 ZJH P5-5 改了做法：「放大预览条视野不跟着变」靠的正是这次修掉的缺陷（窗口不在时改尺寸跳过视野重算，用户 11-04「图像被压缩了」）——
    // 现在整图适配来的视野改尺寸就重新适配，放大后仍是「适应」。改成只在这一段开 HALCON 内存窗口、按「放大」按钮缩放一档（= 用户缩放过，不是适应），
    // 要测的还是同一件事：取样态下双击倍率不变、退出取样后双击照旧适应窗口
    HalconView::setBufferWindowForTest(true);   // 20261104 ZJH 下一次 paint 开内存窗口（缩放按钮要窗口）
    pStrip->resize(1300, 900);
    pView->update();
    pump(200);
    pView->zoomStep(true);                      // 20261104 ZJH 放大一档：视野不再是「适应窗口」
    pump(100);
    HalconView::setBufferWindowForTest(false);  // 20261104 ZJH 只管这一段（之后再开的窗口照旧）
    expect(pView->beginTouch(), "touch on for the double-click test");
    const double dZoom0 = pView->currentZoom();   // 20261012 ZJH 放大预览条之后、双击之前的倍率
    const QPointF ptLocal(200.0, 150.0);           // 20261012 ZJH 视图里点的位置
    const QPointF ptGlobal = pView->mapToGlobal(ptLocal);
    auto fnSend = [pView, ptLocal, ptGlobal](QEvent::Type eType) {   // 20261012 ZJH 直接发给视图（不经系统光标）
        QMouseEvent ev(eType, ptLocal, ptGlobal, Qt::LeftButton, eType == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(pView, &ev);
    };
    fnSend(QEvent::MouseButtonPress);     // 20261012 ZJH Qt 给控件的双击序列：按下 → 松开 → 双击 → 松开
    fnSend(QEvent::MouseButtonRelease);
    fnSend(QEvent::MouseButtonDblClick);
    expect(!pView->dragArmed(), "a double click in touch mode does not re-arm the press");
    expect(std::fabs(pView->currentZoom() - dZoom0) < 1e-9, "a double click in touch mode keeps the zoom",
           QString::number(pView->currentZoom()) + QStringLiteral(" / ") + QString::number(dZoom0));
    fnSend(QEvent::MouseButtonRelease);
    pView->endTouch();
    fnSend(QEvent::MouseButtonPress);
    fnSend(QEvent::MouseButtonRelease);
    fnSend(QEvent::MouseButtonDblClick);
    fnSend(QEvent::MouseButtonRelease);
    expect(std::fabs(pView->currentZoom() - dZoom0) > 1e-6, "outside touch a double click still fits the window", QString::number(pView->currentZoom()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q5 取样场景的合成帧 640 × 480：左半亮底暗条 [150, 190]，右半暗底（400 起）亮条 [480, 520]——两处边对明暗相反。
// 20261012 ZJH Q5 评审 A-4：nShift = 整幅内容往右挪几列（注入的「预处理输出」要与底图不同的一张）
constexpr int kTouchW = 640;
constexpr int kTouchH = 480;
std::vector<unsigned char> touchFrameBytes(int nShift = 0) {
    auto fnStep = [](double dX, double dX0) { return std::clamp((dX - dX0) / 2.0 + 0.5, 0.0, 1.0); };   // 20261012 ZJH 2 px 斜坡
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(kTouchW) * kTouchH);
    for (int c = 0; c < kTouchW; ++c) {
        const double dX = static_cast<double>(c - nShift);   // 20261012 ZJH Q5 评审：挪过的帧按原帧的列算
        const double dV = 220.0 - 180.0 * (fnStep(dX, 150.0) - fnStep(dX, 190.0)) - 180.0 * fnStep(dX, 400.0) + 180.0 * (fnStep(dX, 480.0) - fnStep(dX, 520.0));
        for (int r = 0; r < kTouchH; ++r) vecBuf[static_cast<std::size_t>(r) * kTouchW + c] = static_cast<unsigned char>(std::lround(std::clamp(dV, 0.0, 255.0)));
    }
    return vecBuf;
}

// 20261012 ZJH Q5 评审：合成帧做成一帧（HALCON 拷一份像素；在线记录与注入的试跑结果都用它）
std::shared_ptr<quartz::abi::Frame> touchFrame(std::vector<unsigned char> vecBuf) {
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->hoImage = HalconCpp::HImage("byte", kTouchW, kTouchH, vecBuf.data());   // 20261012 ZJH HALCON 拷一份像素
    return pFrame;   // 20261012 ZJH 交出这一帧
}

// 20261012 ZJH 把合成帧当一条在线记录喂给编辑器（预览的正常路径）
void feedTouchFrame(FlowEditController* pEd, const std::shared_ptr<quartz::abi::Frame>& pFrame) {
    quartz::ui::RecordView rv;
    rv.strStation = QString::fromLatin1(kSt);
    rv.nRunSeq = 1;
    rv.bOk = true;
    rv.bHasFrame = true;
    rv.pFrame = pFrame;
    rv.pDisplay = std::make_shared<qv::DisplayPack>();
    pEd->onFlushed(QString::fromLatin1(kSt), rv, quartz::ui::StationCounters());
}

// 20261012 ZJH 方案里某工具某键此刻实际用的值（没写取规格缺省）
QVariant effParam(const ToolUiRig* pRig, const QString& strNode, const char* szKey) {
    const QString strKey = QString::fromLatin1(szKey);
    const qv::FlowNode* p = pRig->live().node(strNode);
    if (!p) return QVariant();
    if (p->params.contains(strKey)) return p->params.value(strKey);
    for (const quartz::abi::ParamSpec& s : pRig->registry.paramSpecs(p->strType)) {
        if (s.strKey == strKey) return s.varDefault;
    }
    return QVariant();
}

// 20261012 ZJH Q5 评审：流程里的节点名（Ctrl 追加前记一份，追加后比出新工具——方案里已有几把卡尺，不能按类型认）
QStringList nodeNames(const qv::Flow& flow) {
    QStringList lst;   // 20261012 ZJH 节点名
    for (const qv::FlowNode& n : flow.nodes) lst << n.strName;
    return lst;
}

// 20261012 ZJH Q5 评审：比 lstBefore 多出来的那个节点（没有 = 空串）
QString addedNode(const qv::Flow& flow, const QStringList& lstBefore) {
    for (const qv::FlowNode& n : flow.nodes) {
        if (!lstBefore.contains(n.strName)) return n.strName;   // 20261012 ZJH 新来的
    }
    return QString();   // 20261012 ZJH 没多出来
}

// 20261012 ZJH Q5 评审 A-4 / A-5：经执行器的 finished 注入一轮试跑结果（真跑一轮要训练形状模板）。images：图键 → 图；
// bases：节点 → 它看到的输入基准（纯平移：x = 行、y = 列）。编辑器只认世代号对得上的结果——场景开头先点过一次没帧的「试跑一帧」
// 20261026 ZJH P2-d 评审 6：基准给整个仿射（带旋转）的那一份
void injectTrialResultHom(LocalFlowRunner* pRunner, const std::shared_ptr<quartz::abi::Frame>& pFrame, const QHash<QString, HalconCpp::HImage>& images,
                          const QHash<QString, HalconCpp::HHomMat2D>& bases) {
    quartz::ui::LocalRunResult r;
    r.bOk = true;
    r.view.strStation = QString::fromLatin1(kSt);
    r.view.nRunSeq = 2;
    r.view.bOk = true;
    r.view.bHasFrame = true;
    r.view.pFrame = pFrame;
    r.view.pDisplay = std::make_shared<qv::DisplayPack>();   // 20261026 ZJH 显示包不能空
    r.images = images;
    for (auto it = bases.cbegin(); it != bases.cend(); ++it) r.report.inputBases.insert(it.key(), quartz::abi::homToTuple(it.value()));   // 20261026 ZJH 参考系 → 这一帧
    emit pRunner->finished(r);
}

void injectTrialResult(LocalFlowRunner* pRunner, const std::shared_ptr<quartz::abi::Frame>& pFrame, const QHash<QString, HalconCpp::HImage>& images,
                       const QHash<QString, QPointF>& bases) {
    quartz::ui::LocalRunResult r;
    r.bOk = true;
    r.view.strStation = QString::fromLatin1(kSt);
    r.view.nRunSeq = 2;
    r.view.bOk = true;
    r.view.bHasFrame = true;
    r.view.pFrame = pFrame;
    r.view.pDisplay = std::make_shared<qv::DisplayPack>();   // 20261012 ZJH 显示包不能空（空了编辑器只说「没有可显示的结果」）
    r.images = images;
    for (auto it = bases.cbegin(); it != bases.cend(); ++it) {
        HalconCpp::HHomMat2D hom;
        hom.HomMat2dIdentity();
        hom = hom.HomMat2dTranslate(it.value().x(), it.value().y());   // 20261012 ZJH 参考系 → 这一帧：行挪 x、列挪 y
        r.report.inputBases.insert(it.key(), quartz::abi::homToTuple(hom));
    }
    emit pRunner->finished(r);
}

// 20261012 ZJH Q5 评审：方案里某工具 ROI 的中心列
double roiCol(const ToolUiRig* pRig, const QString& strNode) {
    return effParam(pRig, strNode, "measureRoi").toMap().value(QStringLiteral("col")).toDouble();
}

// 20261012 ZJH Q5-T5 场景 touch：编辑器取样会话（真编辑器；合成帧走在线记录那条路进预览，不合成鼠标、直接发视图信号）。
// Q5 评审修正：取样钉「工具真读的图 + 这一帧的基准」（A-4 / A-5 / B-2）、几个键整批写一次（B-4）、同值不推命令（B-6）、Ctrl 追加写不进就不插（B-10）
int scenarioTouch(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261012 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();   // 20261012 ZJH Q5 评审：试跑结果从它的 finished 注入
    expect(pStrip != nullptr && pBar != nullptr && pRunner != nullptr, "preview strip, tool bar and runner found");
    if (!pStrip || !pBar || !pRunner) return 1;
    HalconView* pView = pStrip->view();
    AppSettings::setAutoRunOnChange(false);   // 20261012 ZJH Q5 评审：改参不自动重跑（真跑一轮会换掉注入的试跑结果；设置写在临时目录）
    // 20261012 ZJH Q5 评审：还没帧时点一次「试跑一帧」——执行器当场报「相机来源要一帧」、什么都不跑，编辑器记下这一轮的世代号，
    // 后面注入的试跑结果才认（换工位 / 应用之类会作废它，本场景不做那些）
    {
        QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);
        emit pBar->trialRunClicked();
        for (int i = 0; i < 100 && spyRun.isEmpty(); ++i) pump(50);   // 20261012 ZJH 最多等 5 s
        expect(!spyRun.isEmpty(), "the frameless trial run comes back");
        pump(50);
    }
    // 20261012 ZJH 预览条做成可见的顶层窗口：大图要露面才有窗口尺寸与缩放（拾取半径按缩放换算）。编辑器本身不露面、这个夹具里
    // 预览条也不在工作区内；第一次显示之前换父，同运行画面收部件
    pStrip->setParent(nullptr);
    pStrip->resize(1100, 760);
    pStrip->show();
    pBar->setParent(nullptr);   // 20261012 ZJH 顶栏也露出来（提示区按实际宽度省略；截图拼在预览条上面）
    pBar->resize(1100, 44);
    pBar->show();
    pump(150);
    const std::vector<unsigned char> vecBuf = touchFrameBytes();   // 20261012 ZJH 合成帧（截图示意也画它）
    constexpr int nW = kTouchW, nH = kTouchH;
    const std::shared_ptr<quartz::abi::Frame> pFrame0 = touchFrame(vecBuf);   // 20261012 ZJH Q5 评审：注入的试跑结果也用这一帧
    feedTouchFrame(pEd, pFrame0);
    pump(150);
    expect(pView->baseImage().IsInitialized(), "the frame is on the preview");
    auto fnEff = [pRig](const QString& strNode, const char* szKey) { return effParam(pRig, strNode, szKey); };   // 20261012 ZJH 实际用的值
    QString strWhy;
    // 20261012 ZJH Q5 评审 A-5：取样用的卡尺接在图像源下（首前驱链上没有发基准的节点，没试跑也能取样）；原来那把「卡尺」接在几何运算下、跟着基准走
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("图像源"), &strWhy, true);   // 20261029 ZJH 并列（不进主链）
    pump(100);
    expect(!strCal.isEmpty() && pRig->live().node(strCal) != nullptr, "a caliper under the image source", strCal + QStringLiteral(" ") + strWhy);
    // 20261103 ZJH 新建卡尺缺省是自动找边：能取样，「调优」灰着并说原因（自动档按信噪比找边，阈值不起作用）；硬调也拒绝、不推命令
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    expect(pStrip->touchButtonEnabled() && !pStrip->tuneButtonEnabled() && pStrip->tuneButtonTip().contains(QStringLiteral("自动找边")),
           "a new auto caliper can be sampled but not tuned, and says why", pStrip->tuneButtonTip());
    {
        const int nIndexAuto = pEd->draftModel().undoStack()->index();   // 20261103 ZJH 调之前撤销栈在哪
        expect(!pEd->tuneCurrent(&strWhy) && strWhy.contains(QStringLiteral("自动找边")) && pEd->draftModel().undoStack()->index() == nIndexAuto,
               "tuning an auto caliper is refused and pushes nothing", strWhy);
    }
    // 20261103 ZJH 下面测的是阈值档 + 边对的取样（老方案的卡尺）：切过去；换了找边方法「调优」当场放开
    expect(pEd->setParamValue(strCal, QStringLiteral("method"), QStringLiteral("threshold"), &strWhy), "switch the sampled caliper to the threshold method", strWhy);
    expect(pEd->setParamValue(strCal, QStringLiteral("mode"), QStringLiteral("pairs"), &strWhy), "and to pairs", strWhy);
    pump(80);
    expect(pStrip->tuneButtonEnabled(), "a threshold caliper can be tuned again (re-evaluated on the method change)", pStrip->tuneButtonTip());
    // 20261012 ZJH ① 不支持的工具：按钮灰、说原因、开不了（20261021 ZJH Q16b：斑点能取样了，换成判定）
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(100);
    expect(!pStrip->touchButtonEnabled() && !pStrip->tuneButtonEnabled(), "touch greyed on a judge");
    expect(pStrip->touchButtonTip().contains(QStringLiteral("卡尺")), "tip says which tools", pStrip->touchButtonTip());
    expect(!pEd->setTouch(true, &strWhy) && !pEd->touchActive(), "touch refused on a judge", strWhy);
    // 20261012 ZJH ①b Q5 评审 A-5：跟着上游基准走的卡尺（接在几何运算下）没试跑过——这一帧的基准不知道，框换算不了：开不了取样、调不了，说要先试跑
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(100);
    expect(!pEd->setTouch(true, &strWhy) && !pEd->touchActive() && strWhy.contains(QStringLiteral("试跑")), "a base-following caliper needs a trial run first", strWhy);
    pStrip->clickTuneButton();
    pump(50);
    expect(pBar->hintText().contains(QStringLiteral("试跑")), "tuning a base-following caliper also asks for a trial run", pBar->hintText());
    // 20261012 ZJH ② 卡尺：开取样——视图进取样、画面冻住、按钮按下、顶栏挂说明
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    expect(pStrip->touchButtonEnabled() && pStrip->tuneButtonEnabled(), "touch available on a caliper", pStrip->touchButtonTip());
    expect(pEd->setTouch(true, &strWhy), "touch on", strWhy);
    pump(50);
    expect(pEd->touchActive() && pView->touchActive() && pStrip->frozen() && pStrip->touchButtonChecked(), "touch session is up (view, frozen, button)");
    expect(pBar->hintText().contains(QStringLiteral("Ctrl")), "hint explains the gestures", pBar->hintText());
    expect(!pView->hasDisplayOverride(), "a caliper on the image source samples on the base image (no stand-in)");
    // 20261012 ZJH ③ 悬停：暗条左边缘内侧 → 边对建议有预览、顶栏有摘要
    const QVariant varRoi0 = fnEff(strCal, "measureRoi");
    const QVariant varTr0 = fnEff(strCal, "transition");
    const QVariant varThr0 = fnEff(strCal, "threshold");
    emit pView->touchHover(240.0, 153.0);
    pump(50);
    expect(pView->touchPreviewCount() > 0 && pView->touchShade() == HalconView::TouchShade::Hover, "hover shows a preview",
           QString::number(pView->touchPreviewCount()));
    expect(pBar->hintText().contains(QStringLiteral("边对")), "hint carries the summary", pBar->hintText());
    // 20261012 ZJH ④ 单击：ROI、极性、阈值写进方案（一步命令「取样「卡尺」」），预览转绿。
    // Q5 评审 B-4：几个键整批写进方案一次（工位只热更新一次、不会拿半新半旧的参数跑一件）——批量回调 1 次、逐键回调 0 次
    auto pCounts = std::make_shared<QPair<int, int>>(0, 0);   // 20261012 ZJH first = 批量回调次数，second = 逐键回调次数
    pRig->sol.setParamsChanged([pCounts](const QString&, const QString&, const QVariantMap&) { ++pCounts->first; });
    pRig->sol.setParamChanged([pCounts](const QString&, const QString&, const QString&, const QVariant&) { ++pCounts->second; });
    emit pView->touchClicked(240.0, 153.0, false);
    pump(100);
    const QVariantMap roi1 = fnEff(strCal, "measureRoi").toMap();
    expect(std::fabs(roi1.value(QStringLiteral("col")).toDouble() - 170.0) < 1.0, "roi centred between the bar edges",
           QString::number(roi1.value(QStringLiteral("col")).toDouble()));
    expect(fnEff(strCal, "transition").toString() == QStringLiteral("negative"), "dark-between transition written", fnEff(strCal, "transition").toString());
    expect(fnEff(strCal, "threshold") != varThr0, "threshold written", fnEff(strCal, "threshold").toString());
    expect(pView->touchShade() == HalconView::TouchShade::Confirmed, "preview turns confirmed");
    expect(pEd->draftModel().undoStack()->undoText().contains(QStringLiteral("取样")), "one named undo step", pEd->draftModel().undoStack()->undoText());
    expect(pCounts->first == 1 && pCounts->second == 0, "the sample is written as one batch", QStringLiteral("%1 / %2").arg(pCounts->first).arg(pCounts->second));
    // 20261012 ZJH ⑤ 一步撤销：三样都回去；取样还开着。Q5 评审 B-4：撤销同样整批
    pEd->undoRedo(true);
    pump(100);
    expect(fnEff(strCal, "measureRoi") == varRoi0 && fnEff(strCal, "transition") == varTr0 && fnEff(strCal, "threshold") == varThr0,
           "one undo restores roi, transition and threshold");
    expect(pEd->touchActive(), "touch stays on across undo");
    expect(pCounts->first == 2 && pCounts->second == 0, "the undo is one batch too", QStringLiteral("%1 / %2").arg(pCounts->first).arg(pCounts->second));
    // 20261012 ZJH ⑥ 再写一次（Ctrl 的明暗比较要有上一次），然后 Ctrl 单击右半亮条：追加一个卡尺并写进它，中间亮 = 与上一次相反，顶栏点明
    emit pView->touchClicked(240.0, 153.0, false);
    pump(100);
    // 20261012 ZJH Q5 评审 B-6：同一处再点一下（建议与方案里的值一样）：不推命令（撤销栈不多一步）、顶栏说已是这个值
    const int nIndexSame = pEd->draftModel().undoStack()->index();
    emit pView->touchClicked(240.0, 153.0, false);
    pump(100);
    expect(pEd->draftModel().undoStack()->index() == nIndexSame, "the same sample again pushes nothing",
           QStringLiteral("%1 -> %2").arg(nIndexSame).arg(pEd->draftModel().undoStack()->index()));
    expect(pBar->hintText().contains(QStringLiteral("已是这个值")), "hint says it is already that value", pBar->hintText());
    // 20261012 ZJH 追加照抄量测设置：第一个卡尺的 σ 改成 1.5（新卡尺缺省 1.0），追加出来的要是 1.5
    expect(pEd->setParamValue(strCal, QStringLiteral("sigma"), 1.5, &strWhy), "sigma set on the first caliper", strWhy);
    pump(50);
    const qsizetype nNodes0 = pRig->live().nodes.size();
    const QStringList lstBefore = nodeNames(pRig->live());   // 20261012 ZJH Q5 评审：方案里已有两把卡尺，追加的按名单比出来
    emit pView->touchHover(240.0, 483.0);
    pump(50);
    emit pView->touchClicked(240.0, 483.0, true);
    pump(200);
    const QString strNew = addedNode(pRig->live(), lstBefore);   // 20261012 ZJH 追加出来的卡尺
    std::printf("info appended=%s hint=%s\n", qPrintable(strNew), qPrintable(pBar->hintText()));
    expect(pRig->live().nodes.size() == nNodes0 + 1 && !strNew.isEmpty(), "ctrl-click appends a caliper", strNew);
    expect(pEd->currentNode() == strNew && pEd->touchNode() == strNew && pEd->touchActive(), "touch follows the appended caliper", pEd->touchNode());
    const QVariantMap roi2 = fnEff(strNew, "measureRoi").toMap();
    expect(std::fabs(roi2.value(QStringLiteral("col")).toDouble() - 500.0) < 1.0, "the appended caliper got the sample",
           QString::number(roi2.value(QStringLiteral("col")).toDouble()));
    expect(fnEff(strNew, "transition").toString() == QStringLiteral("positive"), "light-between transition on the new one", fnEff(strNew, "transition").toString());
    expect(std::fabs(fnEff(strNew, "sigma").toDouble() - 1.5) < 1e-9, "the appended caliper copies sigma", fnEff(strNew, "sigma").toString());
    expect(fnEff(strCal, "transition").toString() == QStringLiteral("negative") && std::fabs(fnEff(strCal, "measureRoi").toMap().value(QStringLiteral("col")).toDouble() - 170.0) < 1.0,
           "the first caliper is untouched");
    expect(pBar->hintText().contains(QStringLiteral("相反")), "hint flags the flipped polarity", pBar->hintText());
    // 20261012 ZJH ⑦ 撤销两步：先撤写参（新卡尺还在、框回到缺省），再撤插入（新卡尺没了）
    pEd->undoRedo(true);
    pump(100);
    expect(pRig->live().node(strNew) != nullptr && fnEff(strNew, "measureRoi").toMap() != roi2, "first undo reverts the sample on the appended caliper");
    pEd->undoRedo(true);
    pump(100);
    expect(pRig->live().node(strNew) == nullptr && pEd->draftModel().flow().node(strNew) == nullptr, "second undo removes the appended caliper");
    // 20261012 ZJH ⑧ 连按两次重做（中间不回事件循环）：插入与写参都回来（写参那一步要找得到刚重做出来的卡尺）
    pEd->undoRedo(false);
    pEd->undoRedo(false);
    pump(100);
    expect(pRig->live().node(strNew) != nullptr && std::fabs(fnEff(strNew, "measureRoi").toMap().value(QStringLiteral("col")).toDouble() - 500.0) < 1.0,
           "two quick redos bring back the caliper and its sample", QString::number(fnEff(strNew, "measureRoi").toMap().value(QStringLiteral("col")).toDouble()));
    // 20261012 ZJH ⑧b Q5 评审 B-10：草稿里放一个装不上的节点（同步一律失败）→ Ctrl 单击不插工具（插进去也写不进建议，原来会留一把缺省框的空卡尺），
    // 取样留在原工具上、顶栏说没加；撤掉坏节点再往下
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    if (!pEd->touchActive()) expect(pEd->setTouch(true, &strWhy), "touch on for the append-failure test", strWhy);
    auto* pCanvas = qobject_cast<FlowCanvas*>(pEd->canvasWidget());
    expect(pCanvas != nullptr, "canvas found");
    if (pCanvas) {
        pCanvas->addNodeAt(QStringLiteral("NoSuchType"), QStringLiteral("坏"), QPointF(1100.0, 40.0), false);   // 20261012 ZJH 不选中：取样不收
        pump(150);
        const qsizetype nDraft1 = pEd->draftModel().flow().nodes.size();   // 20261012 ZJH 含坏节点
        emit pView->touchHover(240.0, 483.0);
        pump(50);
        emit pView->touchClicked(240.0, 483.0, true);
        pump(200);
        expect(pEd->draftModel().flow().nodes.size() == nDraft1, "a ctrl-click that cannot be written adds no tool",
               QStringLiteral("%1 -> %2").arg(nDraft1).arg(pEd->draftModel().flow().nodes.size()));
        expect(pEd->touchActive() && pEd->touchNode() == strCal, "touch stays on the caliper", pEd->touchNode());
        expect(pBar->hintText().contains(QStringLiteral("没加")), "hint says nothing was added", pBar->hintText());
        pEd->undoRedo(true);   // 20261012 ZJH 撤掉坏节点（栈顶就是它：失败的追加什么都没推）
        pump(150);
        expect(pEd->draftModel().flow().node(QStringLiteral("坏")) == nullptr, "the broken node is undone");
    }
    // 20261012 ZJH ⑨ 换到不支持的工具：取样收掉、解冻、按钮灰（20261021 ZJH Q16b：换成判定）
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(100);
    expect(!pEd->touchActive() && !pView->touchActive() && !pStrip->frozen() && !pStrip->touchButtonEnabled(), "selecting a judge ends touch and unfreezes");
    // 20261012 ZJH ⑩ Esc 收尾
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    expect(pEd->setTouch(true, &strWhy), "touch on again", strWhy);
    auto* pEsc = pStrip->findChild<QShortcut*>(QStringLiteral("touchEscShortcut"));
    expect(pEsc != nullptr && pEsc->isEnabled(), "esc armed while touching");
    if (pEsc) emit pEsc->activated();
    pump(50);
    expect(!pEd->touchActive() && !pView->touchActive() && !pStrip->frozen() && pEsc != nullptr && !pEsc->isEnabled(), "esc ends touch");
    // 20261012 ZJH ⑪ 开框选收掉取样（框选收尾后画面不留冻结）
    expect(pEd->setTouch(true, &strWhy), "touch on for the box test", strWhy);
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    expect(!pEd->touchActive() && !pView->touchActive() && pView->roiDrawing(), "starting a box drawing ends touch");
    emit pStrip->roiCancel();
    pump(100);
    expect(!pView->roiDrawing() && !pStrip->frozen(), "box cancelled, nothing left frozen");
    // 20261012 ZJH 设了 QUARTZ_SHOT_DIR 就存一张取样悬停的截图（文档 / 人工看效果用，用例本身不依赖）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        pEd->focusNode(QString::fromLatin1(kSt), strCal);
        pump(100);
        pEd->setTouch(true, &strWhy);
        emit pView->touchHover(240.0, 153.0);
        pump(400);
        // 20261012 ZJH 离屏没有 HALCON 窗口（grab 拍不到大图）：帧与取样预览按视图同样的几何（适应窗口、像素中心在整数坐标）、
        // 配色（黑衬边 + 强调色）画进大图那一格——示意图；顶栏拼在上面
        const QPixmap pmBar = pBar->grab();
        QPixmap pmStrip = pStrip->grab();
        const QRect rcView(pView->mapTo(pStrip, QPoint(0, 0)), pView->size());
        const double dK = std::min(rcView.width() / double(nW), rcView.height() / double(nH));   // 20261012 ZJH 适应窗口的倍率
        const QPointF ptO(rcView.x() + (rcView.width() - nW * dK) / 2.0, rcView.y() + (rcView.height() - nH * dK) / 2.0);
        auto fnMap = [&](const QPointF& pt) { return QPointF(ptO.x() + (pt.x() + 0.5) * dK, ptO.y() + (pt.y() + 0.5) * dK); };   // 20261012 ZJH (列, 行) → 屏幕
        QPainter painterView(&pmStrip);
        painterView.setRenderHint(QPainter::Antialiasing);
        painterView.drawImage(QRectF(ptO, QSizeF(nW * dK, nH * dK)), QImage(vecBuf.data(), nW, nH, nW, QImage::Format_Grayscale8));
        for (const bool bHalo : {true, false}) {
            painterView.setPen(QPen(bHalo ? QColor(Qt::black) : Theme::instance().tokens().colorAccent, bHalo ? 4.0 : 2.0));
            for (const quartz::abi::OverlayItem& it : pView->touchPreviewItems()) {
                if (it.kind == quartz::abi::OverlayKind::Circle) {
                    painterView.drawEllipse(fnMap(QPointF(it.dCol, it.dRow)), it.dRadius * dK, it.dRadius * dK);
                    continue;
                }
                QPolygonF poly;
                for (const QPointF& pt : it.pts) poly << fnMap(pt);
                painterView.drawPolyline(poly);
            }
        }
        painterView.end();
        QPixmap pm(std::max(pmBar.width(), pmStrip.width()), pmBar.height() + pmStrip.height());
        pm.fill(Qt::white);
        QPainter painter(&pm);
        painter.drawPixmap(0, 0, pmBar);
        painter.drawPixmap(0, pmBar.height(), pmStrip);
        painter.end();
        pm.save(strShotDir + QStringLiteral("/q5-touch.png"));
        pEd->setTouch(false, &strWhy);   // 20261012 ZJH Q5 评审：下面几段从不在取样的状态开始
        pump(50);
    }
    // 20261012 ZJH ⑫ Q5 评审 A-4：读派生图（预处理输出）的卡尺——没试跑过开不了取样（画面上的底图不是它读的那张，阈值与极性会量错），说要先试跑
    const QString strPre = pEd->insertTool(QStringLiteral("Preprocess"), QStringLiteral("预处理"), QStringLiteral("图像源"), &strWhy, true);   // 20261029 ZJH 并列（不进主链）
    pump(100);
    const QString strCalPre = strPre.isEmpty() ? QString() : pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strPre, &strWhy, true);   // 20261029 ZJH 挂在预处理下面
    pump(100);
    expect(!strPre.isEmpty() && !strCalPre.isEmpty(), "a caliper below a preprocess", strPre + QStringLiteral(" / ") + strCalPre + QStringLiteral(" ") + strWhy);
    const QString strPreKey = strPre + QStringLiteral(".image");   // 20261012 ZJH 预处理的输出图键
    expect(fnEff(strCalPre, "imageFrom").toString() == strPreKey, "the caliper reads the preprocess output", fnEff(strCalPre, "imageFrom").toString());
    // 20261103 ZJH 新建卡尺缺省是自动 + 单边：下面按边对的暗条中心验，切成阈值档 + 边对（同 ② 那把）
    expect(pEd->setParamValue(strCalPre, QStringLiteral("method"), QStringLiteral("threshold"), &strWhy)
               && pEd->setParamValue(strCalPre, QStringLiteral("mode"), QStringLiteral("pairs"), &strWhy),
           "the derived-image caliper uses threshold pairs", strWhy);
    pump(50);
    pEd->focusNode(QString::fromLatin1(kSt), strCalPre);
    pump(100);
    expect(!pEd->setTouch(true, &strWhy) && !pEd->touchActive() && strWhy.contains(QStringLiteral("试跑")), "a caliper on a derived image needs a trial run first", strWhy);
    // 20261012 ZJH ⑬ Q5 评审 A-4 / B-2：注入一轮试跑——预处理输出是整幅右挪 30 列的那张、几何运算下的「卡尺」看到的基准是右挪 100 列。
    // 读预处理输出的卡尺：取样开得了、画面换成它读的那张（替身）、建议按那张算（暗条中心在 200 列，不是底图上的 170）；
    // Ctrl 追加两把：画面不被换回底图（原来追加换了选中会把「想看哪张」清回底图），第二把仍按那张算
    const std::vector<unsigned char> vecShift = touchFrameBytes(30);   // 20261012 ZJH 「预处理输出」：暗条 [180, 220]、亮条 [510, 550]
    const std::shared_ptr<quartz::abi::Frame> pShift = touchFrame(vecShift);
    QHash<QString, HalconCpp::HImage> mapImages;   // 20261012 ZJH 这一轮各节点写出的图
    mapImages.insert(QStringLiteral("图像源.image"), pFrame0->hoImage);
    mapImages.insert(strPreKey, pShift->hoImage);
    injectTrialResult(pRunner, pFrame0, mapImages, {{QStringLiteral("卡尺"), QPointF(0.0, 100.0)}});
    pump(150);
    expect(pEd->setTouch(true, &strWhy), "touch on a caliper reading the preprocess output after a trial run", strWhy);
    pump(50);
    expect(pView->hasDisplayOverride(), "the view shows the image the caliper reads");
    emit pView->touchHover(240.0, 183.0);
    pump(50);
    emit pView->touchClicked(240.0, 183.0, false);
    pump(100);
    expect(std::fabs(roiCol(pRig, strCalPre) - 200.0) < 1.0, "the sample is taken on the image the caliper reads", QString::number(roiCol(pRig, strCalPre)));
    const QStringList lstBeforeA = nodeNames(pRig->live());
    emit pView->touchHover(240.0, 513.0);
    pump(50);
    emit pView->touchClicked(240.0, 513.0, true);
    pump(200);
    const QString strA = addedNode(pRig->live(), lstBeforeA);   // 20261012 ZJH 第一把追加
    expect(!strA.isEmpty() && std::fabs(roiCol(pRig, strA) - 530.0) < 1.0, "the first appended caliper is sampled on the read image",
           strA + QStringLiteral(" ") + QString::number(roiCol(pRig, strA)));
    expect(pEd->touchNode() == strA && pView->hasDisplayOverride(), "touch follows and the view keeps the read image", pEd->touchNode());
    const QStringList lstBeforeB = nodeNames(pRig->live());
    emit pView->touchHover(240.0, 183.0);
    pump(50);
    emit pView->touchClicked(240.0, 183.0, true);
    pump(200);
    const QString strB = addedNode(pRig->live(), lstBeforeB);   // 20261012 ZJH 第二把追加
    expect(!strB.isEmpty() && std::fabs(roiCol(pRig, strB) - 200.0) < 1.0 && fnEff(strB, "transition").toString() == QStringLiteral("negative"),
           "the second appended caliper is still sampled on the read image", strB + QStringLiteral(" ") + QString::number(roiCol(pRig, strB)));
    // 20261012 ZJH 取样开着换选到读底图的那把卡尺：图跟着换（替身撤掉），按底图取样（亮条在底图的 500 列；挪过的那张上这里没有边）
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    expect(pEd->touchActive() && pEd->touchNode() == strCal && !pView->hasDisplayOverride(), "following a caliper on the base image drops the stand-in", pEd->touchNode());
    emit pView->touchHover(240.0, 483.0);
    pump(50);
    emit pView->touchClicked(240.0, 483.0, false);
    pump(100);
    expect(std::fabs(roiCol(pRig, strCal) - 500.0) < 1.0, "and samples on the base image", QString::number(roiCol(pRig, strCal)) + QStringLiteral(" ") + pBar->hintText());
    expect(pEd->setTouch(false, &strWhy), "touch off", strWhy);
    pump(50);
    expect(!pView->hasDisplayOverride(), "ending touch drops the stand-in image");
    // 20261012 ZJH ⑭ Q5 评审 A-5：几何运算下的「卡尺」试跑过了：取样开得了（读底图，不挂替身），框按这一帧的基准换回参考系写
    // （暗条在这一帧的 170 列、基准右挪 100 列 → 写进去 70 列）；一键调优先把框换到这一帧再量（不换就量在 70 列的平场上，量不到边）
    const QString strFix = QStringLiteral("卡尺");   // 20261012 ZJH 跟着基准走的那把
    pEd->focusNode(QString::fromLatin1(kSt), strFix);
    pump(100);
    expect(pEd->setTouch(true, &strWhy), "touch on the base-following caliper after a trial run", strWhy);
    pump(50);
    expect(!pView->hasDisplayOverride(), "it reads the base image: no stand-in");
    emit pView->touchHover(240.0, 153.0);
    pump(50);
    emit pView->touchClicked(240.0, 153.0, false);
    pump(100);
    expect(std::fabs(roiCol(pRig, strFix) - 70.0) < 1.0, "the box is written back in the reference frame", QString::number(roiCol(pRig, strFix)));
    expect(pEd->setParamValue(strFix, QStringLiteral("threshold"), 250.0, &strWhy), "threshold set high on the base-following caliper", strWhy);
    pump(50);
    pStrip->clickTuneButton();
    pump(100);
    expect(fnEff(strFix, "threshold").toDouble() < 250.0, "tuning measures the box moved into this frame",
           fnEff(strFix, "threshold").toString() + QStringLiteral(" ") + pBar->hintText());
    // 20261012 ZJH ⑭b Ctrl 追加接在它后面的新卡尺不在那一轮试跑里：基准沿首前驱借（前驱自己不发基准，它看到的就是新卡尺会看到的），
    // 取样跟过去不退出，框同样换回参考系写（亮条在这一帧的 500 列 → 400 列）；再选回「卡尺」
    const QStringList lstBeforeFix = nodeNames(pRig->live());
    emit pView->touchHover(240.0, 483.0);
    pump(50);
    emit pView->touchClicked(240.0, 483.0, true);
    pump(200);
    const QString strFixNew = addedNode(pRig->live(), lstBeforeFix);   // 20261012 ZJH 追加在「卡尺」后面的那把
    expect(!strFixNew.isEmpty() && pEd->touchActive() && pEd->touchNode() == strFixNew, "touch follows the appended caliper (its base is borrowed)",
           pEd->touchNode() + QStringLiteral(" ") + pBar->hintText());
    expect(std::fabs(roiCol(pRig, strFixNew) - 400.0) < 1.0, "the appended caliper's box is in the reference frame too", QString::number(roiCol(pRig, strFixNew)));
    pEd->focusNode(QString::fromLatin1(kSt), strFix);
    pump(100);
    expect(pEd->touchActive() && pEd->touchNode() == strFix, "touch back on the base-following caliper", pEd->touchNode());
    // 20261012 ZJH ⑮ 取样开着又来一轮试跑：图与基准按新的一轮重取（这次右挪 50 列 → 同一处取样写进 120 列）；
    // 再来一轮没记这个工具的基准：取样收掉，顶栏说为什么
    QHash<QString, HalconCpp::HImage> mapBase;   // 20261012 ZJH 只有底图
    mapBase.insert(QStringLiteral("图像源.image"), pFrame0->hoImage);
    injectTrialResult(pRunner, pFrame0, mapBase, {{strFix, QPointF(0.0, 50.0)}});
    pump(150);
    expect(pEd->touchActive() && pEd->touchNode() == strFix, "touch survives a new trial run", pEd->touchNode());
    emit pView->touchHover(240.0, 153.0);
    pump(50);
    emit pView->touchClicked(240.0, 153.0, false);
    pump(100);
    expect(std::fabs(roiCol(pRig, strFix) - 120.0) < 1.0, "the new trial run's base is used", QString::number(roiCol(pRig, strFix)));
    injectTrialResult(pRunner, pFrame0, mapBase, {});
    pump(150);
    expect(!pEd->touchActive() && pBar->hintText().contains(QStringLiteral("取样已退出")), "a trial run without this tool's base ends touch and says why", pBar->hintText());
    return g_nFails == 0 ? 0 : 1;
}

// 20261026 ZJH P2-d2（设计 docs/superpowers/specs/2026-10-26-quartz-p2d-roi-base-design.md 裁定 P2d-1..5）场景 roibase：跟着上游定位走的「卡尺」（接在几何运算下）——
// 没试跑：点框拒、顶栏说先试跑；试跑了但上游没定到（坏位姿）：同样拒；注入一轮试跑（这一帧的基准右挪 100 列）：图上 300 列画的框写进去是 200 列（参考系），
// 再画一次 250 列 → 150；接在图像源下的卡尺不跟定位：画在哪写哪。
// 离屏跑的子进程里 HALCON 窗口开不出来（#5101），画完挂不上手柄——拖柄 / 改数值框 / 「完成」/「取消」/ 在图上编辑那几条走同一个写参数钩子，换算几何由 TestRoiBase 核
int scenarioRoiBase(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261026 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();   // 20261026 ZJH 试跑结果从它的 finished 注入
    expect(pStrip != nullptr && pBar != nullptr && pRunner != nullptr, "preview strip, tool bar and runner found");
    if (!pStrip || !pBar || !pRunner) return 1;
    HalconView* pView = pStrip->view();
    AppSettings::setAutoRunOnChange(false);   // 20261026 ZJH 改参不自动重跑（真跑会换掉注入的试跑结果）
    {
        QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);   // 20261026 ZJH 先点一次没帧的试跑：记下世代号，后面注入的才认
        emit pBar->trialRunClicked();
        for (int i = 0; i < 100 && spyRun.isEmpty(); ++i) pump(50);
        expect(!spyRun.isEmpty(), "the frameless trial run comes back");
        pump(50);
    }
    pStrip->setParent(nullptr);   // 20261026 ZJH 大图要露面（同取样场景）
    pStrip->resize(1100, 760);
    pStrip->show();
    pump(150);
    const std::shared_ptr<quartz::abi::Frame> pFrame0 = touchFrame(touchFrameBytes());   // 20261026 ZJH 合成帧
    feedTouchFrame(pEd, pFrame0);
    pump(150);
    const QString kCal = QStringLiteral("卡尺");   // 20261026 ZJH 接在几何运算下、跟着定位走
    const auto fnCol = [pRig](const QString& strNode) { return effParam(pRig, strNode, "measureRoi").toMap().value(QStringLiteral("col")).toDouble(); };   // 20261026 ZJH 参数里框的中心列
    const auto fnRect2 = [](double dRow, double dCol) {   // 20261026 ZJH 图上一个转框（不转、长 80 宽 20）
        return QVariantMap{{QStringLiteral("row"), dRow}, {QStringLiteral("col"), dCol}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 40.0}, {QStringLiteral("len2"), 10.0}};
    };
    const auto fnDraw = [pStrip, pView, &fnRect2](double dCol) {   // 20261026 ZJH 点「测量框」、在图上 dCol 列画一个
        emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
        pump(100);
        const bool bDrawing = pView->roiDrawing();   // 20261026 ZJH 进没进画框态
        if (bDrawing) {
            emit pView->roiDrawn(fnRect2(240.0, dCol));
            pump(200);
        }
        return bDrawing;
    };
    const double dColOrig = fnCol(kCal);   // 20261026 ZJH 原来的列
    // 20261026 ZJH ① 没试跑：点框拒、说先试跑；参数不动
    // 20261101 ZJH P1-3：没试跑点框改成自动试跑一帧、回来再框——这套方案的上游（没训练的形状匹配 → 几何运算）这一帧定不到：
    // 等那一轮回来（不等就会和下面注入的结果抢先后），照旧拒（红字、带「试跑」），参数不动
    pEd->focusNode(QString::fromLatin1(kSt), kCal);
    pump(100);
    {
        QSignalSpy spyAuto(pRunner, &LocalFlowRunner::finished);   // 20261101 ZJH 自动试跑回来没有
        const bool bDrawingAtOnce = fnDraw(300.0);                 // 20261101 ZJH 点框（没有基准：不会马上进框选）
        for (int i = 0; i < 200 && spyAuto.isEmpty(); ++i) pump(50);   // 20261101 ZJH 等自动试跑回来
        pump(150);                                                 // 20261101 ZJH 让回来之后的再框跟上
        expect(!bDrawingAtOnce && !spyAuto.isEmpty(), "a base-following caliper without a trial run runs one frame by itself", pBar->hintText());
        expect(!pView->roiDrawing() && pBar->hintIsError() && pBar->hintText().contains(QStringLiteral("试跑")),
               "the locate gave no base on that frame: still refused, saying so", pBar->hintText());
    }
    expect(std::fabs(fnCol(kCal) - dColOrig) < 1e-9, "nothing written while refused");
    // 20261026 ZJH ② 试跑了、但上游这一帧没定到（坏位姿）：同样拒
    {
        quartz::ui::LocalRunResult r;   // 20261026 ZJH 同 injectTrialResult，基准换成坏位姿（六个 NaN）
        r.bOk = true;
        r.view.strStation = QString::fromLatin1(kSt);
        r.view.nRunSeq = 2;
        r.view.bOk = true;
        r.view.bHasFrame = true;
        r.view.pFrame = pFrame0;
        r.view.pDisplay = std::make_shared<qv::DisplayPack>();
        r.images.insert(QStringLiteral("图像源.image"), pFrame0->hoImage);
        r.report.inputBases.insert(kCal, quartz::abi::nanHomTuple());
        emit pRunner->finished(r);
        pump(150);
    }
    pEd->focusNode(QString::fromLatin1(kSt), kCal);
    pump(100);
    expect(!fnDraw(300.0) && pBar->hintText().contains(QStringLiteral("试跑")), "a trial run whose locate failed this frame also refuses", pBar->hintText());
    // 20261026 ZJH ③ 注入一轮试跑：卡尺看到的基准是右挪 100 列——图上 300 列画的写进去 200 列；再画 250 列 → 150
    QHash<QString, HalconCpp::HImage> mapImages;   // 20261026 ZJH 只有底图
    mapImages.insert(QStringLiteral("图像源.image"), pFrame0->hoImage);
    injectTrialResult(pRunner, pFrame0, mapImages, {{kCal, QPointF(0.0, 100.0)}});
    pump(150);
    pEd->focusNode(QString::fromLatin1(kSt), kCal);
    pump(100);
    expect(fnDraw(300.0), "after a trial run the box can be drawn", pBar->hintText());
    expect(std::fabs(fnCol(kCal) - 200.0) < 1e-3, "the drawn box is written in the reference frame (300 − 100)", QString::number(fnCol(kCal)));
    expect(fnDraw(250.0), "draw again");
    expect(std::fabs(fnCol(kCal) - 150.0) < 1e-3, "again in the reference frame (250 − 100)", QString::number(fnCol(kCal)));
    // 20261026 ZJH ④ 接在图像源下的卡尺不跟定位：画在哪写哪
    QString strWhy;
    const QString strPlain = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("图像源"), &strWhy, true);   // 20261029 ZJH 并列（不进主链、不跟定位）
    pump(150);
    expect(!strPlain.isEmpty(), "a caliper under the image source", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strPlain);
    pump(100);
    expect(fnDraw(300.0) && std::fabs(fnCol(strPlain) - 300.0) < 1e-3, "a caliper that does not follow the locate writes the drawn box as is", QString::number(fnCol(strPlain)));
    // 20261026 ZJH ⑤ 评审 6：转过的基准（绕 (240, 300) 转 30°、再右挪 100 列）——卡尺（rect2）、斑点（rect1）、几何校正的裁剪框
    const QString strRect = pEd->insertTool(QStringLiteral("Rectify"), QStringLiteral("几何校正"), QStringLiteral("几何运算"), &strWhy);
    pump(150);
    expect(!strRect.isEmpty(), "a rectify under the locate", strWhy);
    HalconCpp::HHomMat2D hoRot;   // 20261026 ZJH 这一帧的基准
    hoRot.HomMat2dIdentity();
    hoRot = hoRot.HomMat2dRotate(30.0 * 3.14159265358979323846 / 180.0, 240.0, 300.0);
    hoRot = hoRot.HomMat2dTranslate(0.0, 100.0);
    const QString kBlob = QStringLiteral("斑点");   // 20261026 ZJH 接在几何运算下、参数是正框
    injectTrialResultHom(pRunner, pFrame0, mapImages, {{kCal, hoRot}, {kBlob, hoRot}, {strRect, hoRot}});
    pump(150);
    const auto fnRoi = [pRig](const QString& strNode, const char* szKey) { return effParam(pRig, strNode, szKey).toMap(); };   // 20261026 ZJH 参数里的框
    const auto fnRoiNear = [](const QVariantMap& a, const QVariantMap& b) {   // 20261026 ZJH 各数值键都在 1e-6 以内
        for (auto it = b.cbegin(); it != b.cend(); ++it) {
            if (!a.contains(it.key()) || std::fabs(a.value(it.key()).toDouble() - it.value().toDouble()) > 1e-6) return false;
        }
        return true;
    };
    // 20261026 ZJH ⑤a 卡尺：图上不转的转框写进去方向是 −30°（换回参考系）
    pEd->focusNode(QString::fromLatin1(kSt), kCal);
    pump(100);
    expect(fnDraw(300.0), "draw on the caliper under a rotated base", pBar->hintText());
    const QVariantMap roiCalExp = quartz::vision::roiToBase(QStringLiteral("rect2"), quartz::vision::RoiShown{QStringLiteral("rect2"), fnRect2(240.0, 300.0)}, hoRot, nullptr);
    expect(fnRoiNear(fnRoi(kCal, "measureRoi"), roiCalExp) && std::fabs(fnRoi(kCal, "measureRoi").value(QStringLiteral("phi")).toDouble() + 30.0 * 3.14159265358979323846 / 180.0) < 1e-6,
           "the caliper box comes back with the base rotation taken off", QString::number(fnRoi(kCal, "measureRoi").value(QStringLiteral("phi")).toDouble()));
    // 20261026 ZJH ⑤b 斑点：图上新画的正框在转过的基准下按盖住它的正框写（宽高都比画的大）
    pEd->focusNode(QString::fromLatin1(kSt), kBlob);
    pump(100);
    emit pStrip->roiToolClicked(QStringLiteral("roiRect1"));
    pump(100);
    expect(pView->roiDrawing(), "the blob box can be drawn", pBar->hintText());
    const QVariantMap roiDrawn{{QStringLiteral("r1"), 220.0}, {QStringLiteral("c1"), 250.0}, {QStringLiteral("r2"), 260.0}, {QStringLiteral("c2"), 350.0}};   // 20261026 ZJH 宽 100 高 40
    emit pView->roiDrawn(roiDrawn);
    pump(200);
    bool bBoxedExp = false;   // 20261026 ZJH 期望按外接写
    const QVariantMap roiBlobExp = quartz::vision::roiToBase(QStringLiteral("rect1"), quartz::vision::RoiShown{QStringLiteral("rect1"), roiDrawn}, hoRot, &bBoxedExp);
    const QVariantMap roiBlob = fnRoi(kBlob, "roiRect1");   // 20261026 ZJH 写进去的
    expect(bBoxedExp && fnRoiNear(roiBlob, roiBlobExp), "a plain box drawn under a rotated base is written as the box that covers it", QString::number(roiBlob.value(QStringLiteral("c1")).toDouble()));
    expect(roiBlob.value(QStringLiteral("c2")).toDouble() - roiBlob.value(QStringLiteral("c1")).toDouble() > 100.0 + 1.0
           && roiBlob.value(QStringLiteral("r2")).toDouble() - roiBlob.value(QStringLiteral("r1")).toDouble() > 40.0 + 1.0, "the covering box is larger than the drawn one");
    // 20261026 ZJH ⑤c 写参数钩子的缝（拖柄 / 改数字 / 「完成」都走它；离屏挂不上柄，直接从控制器提交）：这一次的换算还记着斑点的正框、图上摆的是 rect2
    auto* pSetup = pEd->findChild<NodeSetupController*>();
    auto* pProps = pEd->findChild<PropertyPanel*>();
    expect(pSetup != nullptr && pProps != nullptr, "setup controller and property panel found");
    if (!pSetup || !pProps) return 1;
    const auto fnRect2At = [](double dPhiDeg) {   // 20261026 ZJH 图上一个转框（中心 (240, 400)、半长 50、半宽 20）
        return QVariantMap{{QStringLiteral("row"), 240.0}, {QStringLiteral("col"), 400.0}, {QStringLiteral("phi"), dPhiDeg * 3.14159265358979323846 / 180.0},
                           {QStringLiteral("len1"), 50.0}, {QStringLiteral("len2"), 20.0}};
    };
    pSetup->commitRoi(QString::fromLatin1(kSt), kBlob, QStringLiteral("roiRect1"), fnRect2At(30.0));   // 20261026 ZJH 柄跟着基准、没被转
    pump(50);
    const QVariantMap roiExact = fnRoi(kBlob, "roiRect1");
    expect(std::fabs(roiExact.value(QStringLiteral("c2")).toDouble() - roiExact.value(QStringLiteral("c1")).toDouble() - 100.0) < 1e-6
           && std::fabs(roiExact.value(QStringLiteral("r2")).toDouble() - roiExact.value(QStringLiteral("r1")).toDouble() - 40.0) < 1e-6,
           "a rect2 handle along the base comes back as the exact plain box", QString::number(roiExact.value(QStringLiteral("c2")).toDouble() - roiExact.value(QStringLiteral("c1")).toDouble()));
    QSignalSpy spyCommit(pProps, &PropertyPanel::paramCommitted);   // 20261026 ZJH 写没写
    {
        QVariantMap roiAlmost = fnRect2At(30.0);   // 20261026 ZJH 同一个框、只差舍入（1e-8 像素）：来回换算的那种差
        roiAlmost.insert(QStringLiteral("row"), 240.0 + 1e-8);
        pSetup->commitRoi(QString::fromLatin1(kSt), kBlob, QStringLiteral("roiRect1"), roiAlmost);
    }
    pump(50);
    expect(spyCommit.isEmpty(), "the same box again (rounding apart) is not written again", QString::number(spyCommit.count()));
    pSetup->commitRoi(QString::fromLatin1(kSt), kBlob, QStringLiteral("roiRect1"), fnRect2At(40.0));   // 20261026 ZJH 柄被转了 10°
    pump(50);
    const QVariantMap roiTurned = fnRoi(kBlob, "roiRect1");
    expect(spyCommit.count() == 1 && roiTurned.value(QStringLiteral("c2")).toDouble() - roiTurned.value(QStringLiteral("c1")).toDouble() > 100.0 + 1.0,
           "a turned handle on a plain box is written as its covering box", QString::number(spyCommit.count()));
    pSetup->commitRoi(QString::fromLatin1(kSt), strPlain, QStringLiteral("measureRoi"), fnRect2(240.0, 333.0));   // 20261026 ZJH 别的节点：这次的换算不管它
    pump(50);
    expect(std::fabs(fnCol(strPlain) - 333.0) < 1e-9, "a box for another node is written as is", QString::number(fnCol(strPlain)));
    // 20261026 ZJH ⑤d 几何校正的裁剪框跟着带旋转的基准取外接框：点框就拒、不切方式
    pEd->focusNode(QString::fromLatin1(kSt), strRect);
    pump(100);
    emit pStrip->roiToolClicked(QStringLiteral("cropRoi"));
    pump(100);
    // 20261026 ZJH 视图的画框态是上面手发 roiDrawn 留下的（离屏没真画），不拿它判；看顶栏与参数
    expect(pBar->hintText().contains(QStringLiteral("外接框")), "the rectify crop box under a rotated base refuses to draw", pBar->hintText());
    expect(effParam(pRig, strRect, "mode").toString() == QStringLiteral("align"), "and the mode is not switched to crop", effParam(pRig, strRect, "mode").toString());
    // 20261026 ZJH ⑥ 评审次要：这一帧的基准是奇异的（全零：求不了逆）——当没定到，拒、说先试跑（不然写的时候求逆抛异常）
    injectTrialResultHom(pRunner, pFrame0, mapImages, {{kCal, quartz::abi::homFromTuple(QVariantList{0.0, 0.0, 0.0, 0.0, 0.0, 0.0})}});
    pump(150);
    pEd->focusNode(QString::fromLatin1(kSt), kCal);
    pump(100);
    const double dColBeforeSing = fnCol(kCal);   // 20261026 ZJH 拒之前的列
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    expect(pBar->hintText().contains(QStringLiteral("试跑")), "a singular base this frame refuses like a failed locate", pBar->hintText());
    if (pView->roiDrawing()) {   // 20261026 ZJH 没拒（变异下）：画一笔，写参数时求逆
        emit pView->roiDrawn(fnRect2(240.0, 300.0));
        pump(200);
    }
    expect(std::fabs(fnCol(kCal) - dColBeforeSing) < 1e-9, "nothing written under a singular base", QString::number(fnCol(kCal)));
    // 20261026 ZJH ⑦ 裁定 P2d-2：模型区在参考图坐标里、永不跟定位——接在几何运算下、指定区域搜索（这时它跟定位）的形状匹配，模型区画在哪写哪
    const QString strSm2 = pEd->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), QStringLiteral("几何运算"), &strWhy);
    pump(150);
    expect(!strSm2.isEmpty(), "a shape match under the locate", strWhy);
    expect(pEd->setParamValue(strSm2, QStringLiteral("searchMode"), QStringLiteral("roi"), &strWhy), "its search follows the locate (search in region)", strWhy);
    pump(100);
    injectTrialResult(pRunner, pFrame0, mapImages, {{strSm2, QPointF(0.0, 100.0)}});
    pump(150);
    pEd->focusNode(QString::fromLatin1(kSt), strSm2);
    pump(100);
    emit pStrip->roiToolClicked(QStringLiteral("modelRoi"));
    pump(100);
    emit pView->roiDrawn(QVariantMap{{QStringLiteral("r1"), 200.0}, {QStringLiteral("c1"), 250.0}, {QStringLiteral("r2"), 280.0}, {QStringLiteral("c2"), 350.0}});
    pump(300);
    const QVariantMap roiModel = fnRoi(strSm2, "modelRoi");   // 20261026 ZJH 写进去的模型区
    expect(std::fabs(roiModel.value(QStringLiteral("c1")).toDouble() - 250.0) < 1e-6 && std::fabs(roiModel.value(QStringLiteral("c2")).toDouble() - 350.0) < 1e-6,
           "the model region is written as drawn (reference image coordinates, never follows the locate)",
           QString::number(roiModel.value(QStringLiteral("c1")).toDouble()) + QStringLiteral(" ") + pBar->hintText());
    return g_nFails == 0 ? 0 : 1;   // 20261026 ZJH 子进程按它退出（expect 只计数）
}

// 20261012 ZJH Q5-T6 场景 tuned：调过的参数高亮（工作区页签与属性面板 3 秒、期内重建照亮、别的工具不亮、到期清）与「调优」按钮
// （偏高的阈值调下来、顶栏写改了什么、一步撤销、已合适不推命令）。
// Q5 评审 B-5：工作区页签里的字不跟着变色（全局规则原来也命中页签本体，子标签按重建时的父属性上色、到期不还原），属性面板区域行的摘要标签照旧变色
// 20261021 ZJH Q16b-P2 场景 touchq16b：斑点取样（单击写灰度 / 面积、Ctrl 单击放宽本工具不加工具、明暗相反拒绝）、匹配取样指去模板页、斑点的「调优」灰着。
// 合成帧：暗底（40）上两个大亮盘（半径 20）与一个小亮盘（半径 10）；斑点接在图像源下（不跟基准，没试跑也能取样）
std::vector<unsigned char> discFrameBytes() {
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(kTouchW) * kTouchH, 40);   // 20261021 ZJH 暗底
    struct D { double dRow, dCol, dR; };
    const D arr[] = {{120.0, 120.0, 20.0}, {120.0, 320.0, 20.0}, {300.0, 200.0, 10.0}};   // 20261021 ZJH 两大一小
    for (int r = 0; r < kTouchH; ++r) {
        for (int c = 0; c < kTouchW; ++c) {
            for (const D& d : arr) {
                if ((r - d.dRow) * (r - d.dRow) + (c - d.dCol) * (c - d.dCol) <= d.dR * d.dR) vecBuf[static_cast<std::size_t>(r) * kTouchW + c] = 200;   // 20261021 ZJH 亮盘
            }
        }
    }
    return vecBuf;
}

int scenarioTouchQ16b(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261021 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    expect(pStrip != nullptr && pBar != nullptr, "preview strip and tool bar found");
    if (!pStrip || !pBar) return 1;
    HalconView* pView = pStrip->view();
    AppSettings::setAutoRunOnChange(false);   // 20261021 ZJH 改参不自动重跑
    pStrip->setParent(nullptr);               // 20261021 ZJH 预览条露面：大图要有窗口尺寸与缩放（拾取半径按缩放换算）
    pStrip->resize(1100, 760);
    pStrip->show();
    pump(150);
    feedTouchFrame(pEd, touchFrame(discFrameBytes()));
    pump(150);
    expect(pView->baseImage().IsInitialized(), "the disc frame is on the preview");
    auto fnEff = [pRig](const QString& strNode, const char* szKey) { return effParam(pRig, strNode, szKey); };
    QString strWhy;
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), QStringLiteral("图像源"), &strWhy);
    pump(100);
    expect(!strBlob.isEmpty() && pRig->live().node(strBlob) != nullptr, "a blob under the image source", strBlob + QStringLiteral(" ") + strWhy);
    // 20261021 ZJH ① 形状匹配：取样灰着、指去模板制作页（取舍 B-b）
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("形状匹配"));
    pump(100);
    expect(!pStrip->touchButtonEnabled() && pStrip->touchButtonTip().contains(QStringLiteral("模板")), "match touch points to its template", pStrip->touchButtonTip());   // 20261103 ZJH U4：不再说「模板制作」页
    expect(!pEd->setTouch(true, &strWhy) && strWhy.contains(QStringLiteral("模板")), "match touch refused (sampled in its template)", strWhy);   // 20261103 ZJH U4：模板就地做，不再说「模板制作」页
    // 20261021 ZJH ② 斑点：取样可用、调优灰着（取舍 B-c）；点调优说没有
    pEd->focusNode(QString::fromLatin1(kSt), strBlob);
    pump(100);
    expect(pStrip->touchButtonEnabled() && !pStrip->tuneButtonEnabled(), "blob: touch available, tune greyed");
    expect(pStrip->touchButtonTip().contains(QStringLiteral("放宽")), "blob touch tip explains ctrl widens", pStrip->touchButtonTip());
    expect(!pEd->tuneCurrent(&strWhy) && strWhy.contains(QStringLiteral("一键调优")), "tuning a blob is refused", strWhy);
    expect(pEd->setTouch(true, &strWhy), "touch on the blob", strWhy);
    pump(50);
    expect(pBar->hintText().contains(QStringLiteral("放宽")), "hint explains the blob ctrl gesture", pBar->hintText());
    // 20261021 ZJH ③ 悬停大盘：预览 + 摘要；单击写进灰度区间与面积范围（一步命令），区域不动
    const QVariant varRoi0 = fnEff(strBlob, "roiRect1");
    emit pView->touchHover(120.0, 120.0);
    pump(50);
    expect(pView->touchPreviewCount() > 0 && pView->touchShade() == HalconView::TouchShade::Hover, "hover shows the part outline");
    expect(pBar->hintText().contains(QStringLiteral("亮斑")), "hint carries the summary", pBar->hintText());
    emit pView->touchClicked(120.0, 120.0, false);
    pump(100);
    const double dAreaMin1 = fnEff(strBlob, "areaMin").toDouble();
    std::printf("info blob gray=[%s, %s] area=[%s, %s]\n", qPrintable(fnEff(strBlob, "grayMin").toString()), qPrintable(fnEff(strBlob, "grayMax").toString()),
                qPrintable(fnEff(strBlob, "areaMin").toString()), qPrintable(fnEff(strBlob, "areaMax").toString()));
    expect(fnEff(strBlob, "grayMin").toDouble() > 40.0 && fnEff(strBlob, "grayMin").toDouble() < 200.0 && fnEff(strBlob, "grayMax").toDouble() == 255.0, "gray range written");
    expect(dAreaMin1 > 500.0 && dAreaMin1 < 700.0, "area min about half the big disc", QString::number(dAreaMin1));
    expect(fnEff(strBlob, "roiRect1") == varRoi0, "the blob region is untouched");
    expect(pEd->draftModel().undoStack()->undoText().contains(QStringLiteral("取样")), "one named undo step", pEd->draftModel().undoStack()->undoText());
    // 20261021 ZJH ④ Ctrl 单击小盘：放宽本工具（不加工具），面积下限降到小盘那一档
    const qsizetype nNodes0 = pRig->live().nodes.size();
    emit pView->touchHover(300.0, 200.0);
    pump(50);
    emit pView->touchClicked(300.0, 200.0, true);
    pump(150);
    expect(pRig->live().nodes.size() == nNodes0 && pEd->touchNode() == strBlob, "ctrl-click on a blob adds no tool");
    expect(fnEff(strBlob, "areaMin").toDouble() < 200.0, "area min widened to the small disc", fnEff(strBlob, "areaMin").toString());
    expect(fnEff(strBlob, "areaMax").toDouble() > 1500.0, "area max kept for the big discs", fnEff(strBlob, "areaMax").toString());
    expect(pBar->hintText().contains(QStringLiteral("放宽")), "hint says widened", pBar->hintText());
    // 20261021 ZJH ⑤ 改成暗件口径 [0, 100]，Ctrl 单击亮盘：明暗相反拒绝，参数不动
    expect(pEd->setParamValue(strBlob, QStringLiteral("grayMax"), 100.0, &strWhy) && pEd->setParamValue(strBlob, QStringLiteral("grayMin"), 0.0, &strWhy), "dark range set", strWhy);
    pump(50);
    const int nIdx = pEd->draftModel().undoStack()->index();
    emit pView->touchHover(120.0, 320.0);
    pump(50);
    emit pView->touchClicked(120.0, 320.0, true);
    pump(100);
    expect(pEd->draftModel().undoStack()->index() == nIdx && fnEff(strBlob, "grayMax").toDouble() == 100.0, "opposite polarity widen writes nothing");
    expect(pBar->hintText().contains(QStringLiteral("相反")), "hint says opposite polarity", pBar->hintText());
    // 20261021 ZJH ⑥ 换到不支持的工具（判定）：取样收掉
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(100);
    expect(!pEd->touchActive() && !pStrip->touchButtonEnabled(), "selecting the judge ends touch");
    // 20261021 ZJH ⑦ Q16b 评审 B-7d：读码 / OCR 在编辑器里——单击写框、Ctrl 追加的新工具照抄解码 / 分割口径（漏抄过 codeTypes、闭运算核）
    auto fnExample = [](const char* szRel) {   // 20261021 ZJH HALCON 例图当一帧喂给预览（640 × 480 灰度，同合成帧尺寸）
        HalconCpp::HImage img;
        img.ReadImage((QString::fromLocal8Bit(qgetenv("HALCONEXAMPLES")) + QStringLiteral("/images/") + QString::fromLatin1(szRel)).toStdString().c_str());
        auto pF = std::make_shared<quartz::abi::Frame>();
        pF->hoImage = img;
        return pF;
    };
    struct Reader {
        const char* szType;      // 20261021 ZJH 工具类型
        const char* szName;      // 20261021 ZJH 插入时的名字
        const char* szImage;     // 20261021 ZJH 例图
        double dRow, dCol;       // 20261021 ZJH 光标
        const char* szCarryKey;  // 20261021 ZJH 要被照抄的键
        QVariant varCarry;       // 20261021 ZJH 它的值
    };
    const Reader arrReaders[] = {
        {"DataCode", "二维码", "datacode/ecc200/ecc200_cpu_001.png", 280.0, 200.0, "codeTypes", QStringLiteral("QR Code,Data Matrix ECC 200")},
        {"Ocr", "OCR", "ocr/dot_print_01.png", 200.0, 60.0, "closeWidth", 7},
    };
    for (const Reader& rd : arrReaders) {
        feedTouchFrame(pEd, fnExample(rd.szImage));
        pump(150);
        const QString strTool = pEd->insertTool(QString::fromLatin1(rd.szType), QString::fromUtf8(rd.szName), QStringLiteral("图像源"), &strWhy);
        pump(100);
        expect(!strTool.isEmpty(), "reader inserted under the image source", strWhy);
        if (strTool.isEmpty()) continue;
        expect(pEd->setParamValue(strTool, QString::fromLatin1(rd.szCarryKey), rd.varCarry, &strWhy), "carry key set", strWhy);
        if (QString::fromLatin1(rd.szType) == QStringLiteral("Ocr")) expect(pEd->setParamValue(strTool, QStringLiteral("closeHeight"), 7, &strWhy), "close height set", strWhy);
        pump(50);
        pEd->focusNode(QString::fromLatin1(kSt), strTool);
        pump(100);
        expect(pStrip->touchButtonEnabled() && !pStrip->tuneButtonEnabled(), "reader: touch available, tune greyed", strTool);
        expect(pEd->setTouch(true, &strWhy), "touch on the reader", strWhy);
        pump(50);
        emit pView->touchHover(rd.dRow, rd.dCol);
        pump(50);
        emit pView->touchClicked(rd.dRow, rd.dCol, false);
        pump(100);
        const QVariantMap roi = fnEff(strTool, "roi").toMap();
        expect(roi.value(QStringLiteral("r1")).toDouble() < rd.dRow && roi.value(QStringLiteral("r2")).toDouble() > rd.dRow, "read box written around the cursor",
               QString::number(roi.value(QStringLiteral("r1")).toDouble()) + QStringLiteral("–") + QString::number(roi.value(QStringLiteral("r2")).toDouble()));
        const QStringList lstBefore = nodeNames(pRig->live());
        emit pView->touchHover(rd.dRow, rd.dCol);
        pump(50);
        emit pView->touchClicked(rd.dRow, rd.dCol, true);
        pump(200);
        const QString strNew = addedNode(pRig->live(), lstBefore);   // 20261021 ZJH 追加出来的同类工具
        expect(!strNew.isEmpty() && fnEff(strNew, rd.szCarryKey) == rd.varCarry, "ctrl-click appends a reader that copies the decoding / segmentation setting",
               strNew + QStringLiteral(" ") + fnEff(strNew, rd.szCarryKey).toString());
        expect(!fnEff(strNew, "roi").toMap().isEmpty() && fnEff(strNew, "roi") == fnEff(strTool, "roi"), "the appended reader got the same box");
        pEd->setTouch(false, &strWhy);
        pump(50);
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261021 ZJH Q16c-P2 场景 touchcolor：编辑器里教颜色——图像源关掉转灰度、颜色识别接在下面，单击教「红」、Ctrl 并进、换名字教「蓝」、一步撤销；调优灰着
std::shared_ptr<quartz::abi::Frame> colorStripeFrame() {
    std::vector<unsigned char> vecR(static_cast<std::size_t>(kTouchW) * kTouchH, 128), vecG(vecR.size(), 128), vecB(vecR.size(), 128);   // 20261021 ZJH 底色灰
    for (int r = 0; r < kTouchH; ++r) {
        for (int c = 0; c < kTouchW; ++c) {
            const std::size_t i = static_cast<std::size_t>(r) * kTouchW + static_cast<std::size_t>(c);
            if (c < 200) { vecR[i] = 220; vecG[i] = 30; vecB[i] = 30; }               // 20261021 ZJH 红
            else if (c >= 400) { vecR[i] = 40; vecG[i] = 50; vecB[i] = 210; }         // 20261021 ZJH 蓝
        }
    }
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    const HalconCpp::HImage hoR("byte", kTouchW, kTouchH, vecR.data()), hoG("byte", kTouchW, kTouchH, vecG.data()), hoB("byte", kTouchW, kTouchH, vecB.data());
    pFrame->hoImage = hoR.Compose3(hoG, hoB);
    return pFrame;
}

int scenarioTouchColor(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261021 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    expect(pStrip != nullptr && pBar != nullptr, "preview strip and tool bar found");
    if (!pStrip || !pBar) return 1;
    HalconView* pView = pStrip->view();
    AppSettings::setAutoRunOnChange(false);
    pStrip->setParent(nullptr);
    pStrip->resize(1100, 760);
    pStrip->show();
    pump(150);
    QString strWhy;
    // 20261021 ZJH 教颜色要彩图：图像源关掉转灰度（缺省开着）
    expect(pEd->setParamValue(QStringLiteral("图像源"), QStringLiteral("toGray"), false, &strWhy), "image source keeps color", strWhy);
    feedTouchFrame(pEd, colorStripeFrame());
    pump(150);
    const QString strTool = pEd->insertTool(QStringLiteral("ColorRecognize"), QStringLiteral("颜色识别"), QStringLiteral("图像源"), &strWhy);
    pump(100);
    expect(!strTool.isEmpty(), "a color tool under the image source", strWhy);
    if (strTool.isEmpty()) return 1;
    expect(pEd->setParamValue(strTool, QStringLiteral("teachName"), QStringLiteral("红"), &strWhy), "teach name set", strWhy);
    pump(50);
    pEd->focusNode(QString::fromLatin1(kSt), strTool);
    pump(100);
    expect(pStrip->touchButtonEnabled() && !pStrip->tuneButtonEnabled(), "color: touch available, tune greyed");
    expect(pEd->setTouch(true, &strWhy), "touch on the color tool", strWhy);
    pump(50);
    expect(pBar->hintText().contains(QStringLiteral("红")), "hint names the class being taught", pBar->hintText());
    auto fnClasses = [pRig, &strTool]() { return quartz::abi::parseColorClasses(effParam(pRig, strTool, "classes").toString()); };
    // 20261021 ZJH ① 单击红条：教成「红」
    emit pView->touchHover(240.0, 100.0);
    pump(50);
    emit pView->touchClicked(240.0, 100.0, false);
    pump(100);
    QVector<quartz::abi::ColorClass> vec = fnClasses();
    expect(vec.size() == 1 && vec[0].strName == QStringLiteral("红"), "red taught", QString::number(vec.size()));
    const double dCount1 = vec.isEmpty() ? 0.0 : vec[0].dCount;
    // 20261021 ZJH ② Ctrl 单击红条另一处：并进「红」（样本数涨、仍一类、不加工具）
    const qsizetype nNodes0 = pRig->live().nodes.size();
    emit pView->touchHover(100.0, 150.0);
    pump(50);
    emit pView->touchClicked(100.0, 150.0, true);
    pump(100);
    vec = fnClasses();
    expect(vec.size() == 1 && vec[0].dCount > dCount1 * 1.5 && pRig->live().nodes.size() == nNodes0, "ctrl merges into the same class",
           QString::number(vec.isEmpty() ? 0.0 : vec[0].dCount));
    // 20261021 ZJH ③ 换名字教「蓝」：两类；撤销回到一类
    expect(pEd->setParamValue(strTool, QStringLiteral("teachName"), QStringLiteral("蓝"), &strWhy), "teach name blue", strWhy);
    pump(50);
    emit pView->touchHover(240.0, 500.0);
    pump(50);
    emit pView->touchClicked(240.0, 500.0, false);
    pump(100);
    vec = fnClasses();
    expect(vec.size() == 2 && vec[1].strName == QStringLiteral("蓝"), "blue taught as a second class", QString::number(vec.size()));
    pEd->undoRedo(true);
    pump(100);
    expect(fnClasses().size() == 1, "one undo removes the blue class");
    // 20261021 ZJH ④ 停在红 / 灰交界：颜色不均，不写
    const int nIdx = pEd->draftModel().undoStack()->index();
    emit pView->touchHover(240.0, 200.0);
    pump(50);
    emit pView->touchClicked(240.0, 200.0, false);
    pump(100);
    expect(pEd->draftModel().undoStack()->index() == nIdx && pBar->hintText().contains(QStringLiteral("不均")), "mixed colors are refused", pBar->hintText());
    return g_nFails == 0 ? 0 : 1;
}

int scenarioTuned(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261012 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261012 ZJH Q5 评审 B-5：套上全局样式表（字色规则在里面；设置写在临时目录）
    const QColor colAccent = Theme::instance().tokens().colorAccent;   // 20261012 ZJH 高亮的强调色
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    auto* pProps = pEd->propsWidget()->findChild<PropertyPanel*>();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    expect(pStrip != nullptr && pBar != nullptr && pProps != nullptr && pWs != nullptr, "parts found");
    if (!pStrip || !pBar || !pProps || !pWs) return 1;
    HalconView* pView = pStrip->view();
    pStrip->setParent(nullptr);   // 20261012 ZJH 预览条露出来（同 touch 场景）
    pStrip->resize(1100, 760);
    pStrip->show();
    QWidget* pWsW = pEd->workspaceWidget();   // 20261012 ZJH Q5 评审 B-5：工作区也露出来（页签要真显示、真套样式）
    pWsW->setParent(nullptr);
    pWsW->resize(900, 640);
    pWsW->show();
    pump(150);
    feedTouchFrame(pEd, touchFrame(touchFrameBytes()));
    pump(150);
    const QString strThr = QStringLiteral("threshold");
    QString strWhy;
    // 20261012 ZJH Q5 评审 A-5：取样用的卡尺接在图像源下（几何运算下那把跟着基准走，没试跑开不了取样）
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("图像源"), &strWhy);
    pump(100);
    // 20261012 ZJH 另加一个卡尺（键与「卡尺」相同）：高亮要按节点认，换到它不能亮
    const QString strCal2 = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("图像源"), &strWhy);
    pump(100);
    expect(!strCal.isEmpty() && !strCal2.isEmpty() && strCal2 != strCal, "two calipers under the image source", strCal + QStringLiteral(" / ") + strCal2 + QStringLiteral(" ") + strWhy);
    // 20261103 ZJH 本场景测阈值页签与「调优」（阈值档的事）：新建卡尺缺省是自动找边（阈值藏着、调优灰着），两把都切成阈值档 + 边对（老方案的卡尺）
    for (const QString& strOne : {strCal, strCal2}) {
        expect(pEd->setParamValue(strOne, QStringLiteral("method"), QStringLiteral("threshold"), &strWhy)
                   && pEd->setParamValue(strOne, QStringLiteral("mode"), QStringLiteral("pairs"), &strWhy),
               "switch to threshold pairs", strOne + QStringLiteral(" ") + strWhy);
    }
    pump(80);
    // 20261012 ZJH Q5 评审 B-5：阈值页签（露着的那个；重建后旧的藏着等 deleteLater）里有没有字是强调色
    auto fnWsTextLit = [pWs, colAccent]() {
        for (QWidget* pTab : pWs->findChildren<QWidget*>(QStringLiteral("param:threshold"))) {
            if (pTab->isHidden()) continue;   // 20261012 ZJH 旧页签
            for (QLabel* pLabel : pTab->findChildren<QLabel*>()) {
                pLabel->ensurePolished();
                if (pLabel->palette().color(QPalette::WindowText).rgb() == colAccent.rgb()) return true;   // 20261012 ZJH 字被染成强调色
            }
        }
        return false;   // 20261012 ZJH 没有
    };
    // 20261012 ZJH Q5 评审 B-5：属性面板里带 tuned 的复合编辑器（区域行）的摘要标签是不是强调色
    auto fnPanelTextLit = [pProps, colAccent]() {
        for (QWidget* pEditor : pProps->findChildren<QWidget*>()) {
            if (!pEditor->property("tuned").toBool()) continue;   // 20261012 ZJH 没亮的编辑器
            for (QLabel* pLabel : pEditor->findChildren<QLabel*>()) {
                pLabel->ensurePolished();
                if (pLabel->palette().color(QPalette::WindowText).rgb() == colAccent.rgb()) return true;   // 20261012 ZJH 摘要标签是强调色
            }
        }
        return false;
    };
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    expect(pWs->paramTabKeys().contains(strThr), "threshold is a workspace tab", pWs->paramTabKeys().join(QLatin1Char(',')));
    // 20261012 ZJH ① 取样写进 → 工作区页签与面板编辑器亮
    expect(pEd->setTouch(true, &strWhy), "touch on", strWhy);
    emit pView->touchHover(240.0, 153.0);
    pump(50);
    emit pView->touchClicked(240.0, 153.0, false);
    pump(100);
    expect(pWs->tunedTabIds().contains(strThr), "workspace tab lit", pWs->tunedTabIds().join(QLatin1Char(',')));
    const QStringList lstLit = pProps->tunedKeys();
    expect(lstLit.contains(QStringLiteral("measureRoi")) && lstLit.contains(strThr) && lstLit.contains(QStringLiteral("transition")), "panel editors lit",
           lstLit.join(QLatin1Char(',')));
    expect(fnPanelTextLit(), "the panel's region summary label takes the accent colour");
    // 20261012 ZJH ② 期内重建照亮：面板重读；换到另一个卡尺（键相同）不亮、换回来又亮
    pProps->refresh();
    expect(pProps->tunedKeys().contains(strThr), "panel rebuild keeps the mark", pProps->tunedKeys().join(QLatin1Char(',')));
    pEd->focusNode(QString::fromLatin1(kSt), strCal2);
    pump(100);
    expect(pProps->tunedKeys().isEmpty() && pWs->tunedTabIds().isEmpty(), "another caliper is not lit",
           pProps->tunedKeys().join(QLatin1Char(',')) + QStringLiteral(" / ") + pWs->tunedTabIds().join(QLatin1Char(',')));
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(100);
    expect(pWs->tunedTabIds().contains(strThr) && pProps->tunedKeys().contains(strThr), "back within the window: lit again",
           pProps->tunedKeys().join(QLatin1Char(',')) + QStringLiteral(" / ") + pWs->tunedTabIds().join(QLatin1Char(',')));
    expect(!fnWsTextLit(), "a rebuilt workspace tab keeps its text colour (only the outline lights)");
    // 20261012 ZJH ③ 3 秒到期清
    pump(3300);
    expect(pWs->tunedTabIds().isEmpty() && pProps->tunedKeys().isEmpty(), "marks clear after 3 s");
    expect(!fnWsTextLit(), "no accent text left on the workspace tab after the marks clear");
    // 20261012 ZJH ④ 一键调优：阈值手调到 250（量不到边）→ 按「调优」→ 调下来、顶栏写改了什么、撤销栈一步、页签亮
    expect(pEd->setParamValue(strCal, strThr, 250.0, &strWhy), "threshold set high", strWhy);
    pump(50);
    expect(pStrip->tuneButtonEnabled(), "tune button available");
    pStrip->clickTuneButton();
    pump(100);
    const double dThr = effParam(pRig, strCal, "threshold").toDouble();
    expect(dThr < 250.0 && dThr >= 1.0, "tune lowers the threshold", QString::number(dThr));
    expect(pBar->hintText().contains(QStringLiteral("阈值")), "hint says what changed", pBar->hintText());
    expect(pEd->draftModel().undoStack()->undoText().contains(QStringLiteral("一键调优")), "one named undo step", pEd->draftModel().undoStack()->undoText());
    expect(pWs->tunedTabIds().contains(strThr), "tuned tab lit after auto tune", pWs->tunedTabIds().join(QLatin1Char(',')));
    // 20261012 ZJH ⑤ 一步撤销回到 250；重做回来之后再按 → 已是合适的值，不推命令
    pEd->undoRedo(true);
    pump(100);
    expect(std::fabs(effParam(pRig, strCal, "threshold").toDouble() - 250.0) < 1e-9, "undo restores 250", effParam(pRig, strCal, "threshold").toString());
    pEd->undoRedo(false);
    pump(100);
    const int nIndex = pEd->draftModel().undoStack()->index();
    pStrip->clickTuneButton();
    pump(100);
    expect(pEd->draftModel().undoStack()->index() == nIndex, "already fine: no new undo step");
    expect(pBar->hintText().contains(QStringLiteral("合适")), "hint says already fine", pBar->hintText());
    return g_nFails == 0 ? 0 : 1;
}

// 20261021 ZJH Q17-P1 场景 toolboard（设计 2026-10-21-quartz-q17-toolboard-design R1）：工作区页签是编辑参数的地方
int scenarioToolboard(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261021 ZJH 故意不释放（_Exit 收尾）
    // 20261021 ZJH 颜色识别接在图像源下面（下拉 / 文字 / 开关 / 区域参数都有）
    expect(pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef* pSt = sol.station(QString::fromLatin1(kSt));
        pSt->flow.nodes << mk(QStringLiteral("颜色"), QStringLiteral("ColorRecognize"));
        pSt->flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("颜色")};
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    expect(pWs != nullptr && pBar != nullptr, "workspace and tool bar found");
    if (!pWs || !pBar) return 1;
    AppSettings::setAutoRunOnChange(false);   // 20261021 ZJH 改值不触发自动重跑（没有图）
    const QString strColor = QStringLiteral("颜色");
    pEd->focusNode(QString::fromLatin1(kSt), strColor);
    pump(80);
    // 20261021 ZJH ① 缺省露出的三个可编辑页签与训练区
    const QStringList lstTabs = pWs->paramTabKeys();
    expect(lstTabs.contains(QStringLiteral("cells")) && lstTabs.contains(QStringLiteral("cellAxis")) && lstTabs.contains(QStringLiteral("teachName")),
           "basic editable tabs shown", lstTabs.join(QLatin1Char(',')));
    expect(pWs->trainingTabKeys() == QStringList{QStringLiteral("roi")}, "region in the training area", pWs->trainingTabKeys().join(QLatin1Char(',')));
    // 20261021 ZJH ② 下拉：› 换成「竖排」写进方案；选项之外的值不收；一步撤销回去
    expect(pWs->pickEnumOption(QStringLiteral("cellAxis"), QStringLiteral("rows")), "pick the enum option");   // 20261102 ZJH P4-3：两项的下拉没有 ‹ ›，改在弹出的选项里点
    pump(80);
    expect(pRig->liveParam(strColor, QStringLiteral("cellAxis")) == QStringLiteral("rows"), "enum written", pRig->liveParam(strColor, QStringLiteral("cellAxis")));
    expect(!pWs->setParam(QStringLiteral("cellAxis"), QStringLiteral("diagonal")), "value outside the options refused");
    pEd->undoRedo(true);
    pump(80);
    expect(pRig->liveParam(strColor, QStringLiteral("cellAxis")) == QStringLiteral("cols"), "enum undone", pRig->liveParam(strColor, QStringLiteral("cellAxis")));
    // 20261021 ZJH ③ 文字：输入「红」写进方案
    expect(pWs->setParam(QStringLiteral("teachName"), QStringLiteral("红")), "type a text value");
    pump(80);
    expect(pRig->liveParam(strColor, QStringLiteral("teachName")) == QStringLiteral("红"), "text written");
    expect(pWs->paramTabText(QStringLiteral("teachName")) == QStringLiteral("红"), "tab shows the new text", pWs->paramTabText(QStringLiteral("teachName")));
    // 20261021 ZJH ④ 钳位：格数输 999 → 方案里 64，顶栏说改成了多少
    expect(pWs->editNumber(QStringLiteral("cells"), 999.0), "type a number out of range");
    pump(80);
    expect(pRig->liveParam(strColor, QStringLiteral("cells")) == QStringLiteral("64"), "number clamped", pRig->liveParam(strColor, QStringLiteral("cells")));
    expect(pBar->hintText().contains(QStringLiteral("64")), "tool bar says what it became", pBar->hintText());
    // 20261021 ZJH ⑤ 「+」：开关在候选里（现场组）；加上 → 成了页签、存进方案的节点附加键
    bool bOffered = false;
    for (const WsMoreItem& it : pWs->model().vecMoreParams) bOffered = bOffered || (it.strKey == QStringLiteral("showName") && it.strTier == QStringLiteral("现场"));
    expect(bOffered, "switch offered under the field group");
    pRig->sol.clearDirty();   // 20261021 ZJH 前面改值已置脏：清掉再看加页签会不会置脏
    expect(pWs->addParamTab(QStringLiteral("showName")), "add a tab from +");
    pump(80);
    expect(pWs->paramTabKeys().contains(QStringLiteral("showName")), "switch tab shown");
    QStringList lstSavedP, lstSavedR;
    qv::readNodeWsTabs(*pRig->live().node(strColor), &lstSavedP, &lstSavedR);
    expect(lstSavedP == QStringList{QStringLiteral("showName")}, "added tab saved on the node", lstSavedP.join(QLatin1Char(',')));
    expect(pRig->sol.isDirty(), "solution marked dirty by adding a tab");
    // 20261021 ZJH ⑥ 开关：点一下关掉
    expect(pWs->setParam(QStringLiteral("showName"), false), "toggle the switch");
    pump(80);
    expect(pRig->liveParam(strColor, QStringLiteral("showName")) == QStringLiteral("false"), "switch written", pRig->liveParam(strColor, QStringLiteral("showName")));
    // 20261021 ZJH ⑦ 另一个编辑器打开同一份方案：加过的页签还在（存在方案里，不是会话）
    expect(pWs->addParamTab(QStringLiteral("minRatio")), "add a second tab");
    pump(80);
    auto pEd2 = std::make_unique<FlowEditController>(pRig->sol, pRig->registry, strRoot + QStringLiteral("/sol2.json"));
    pEd2->openStation(QString::fromLatin1(kSt));
    pump(50);
    pEd2->focusNode(QString::fromLatin1(kSt), strColor);
    pump(80);
    const QStringList lstTabs2 = pEd2->toolWorkspace()->paramTabKeys();
    expect(lstTabs2.contains(QStringLiteral("showName")) && lstTabs2.contains(QStringLiteral("minRatio")), "tabs read back by another editor", lstTabs2.join(QLatin1Char(',')));
    pEd2.release();   // 20261021 ZJH 不析构（_Exit 收尾，同主编辑器）
    // 20261021 ZJH ⑧ 收起：去掉页签、节点上也去掉；缺省露的收不了
    expect(pWs->collapseTab(QStringLiteral("showName"), true), "collapse an added tab");
    pump(80);
    expect(!pWs->paramTabKeys().contains(QStringLiteral("showName")), "collapsed tab gone");
    qv::readNodeWsTabs(*pRig->live().node(strColor), &lstSavedP, &lstSavedR);
    expect(lstSavedP == QStringList{QStringLiteral("minRatio")}, "collapsed tab removed from the node", lstSavedP.join(QLatin1Char(',')));
    expect(!pWs->collapseTab(QStringLiteral("cells"), true), "basic tab cannot be collapsed");
    // 20261021 ZJH Q17-P2 说明栏：快速信息 + 全部结果（选中工具的输出字段都列着，没跑也列）；收起后要看全部结果会先展开
    expect(pWs->sidePageTitles() == QStringList({QStringLiteral("快速信息"), QStringLiteral("全部结果")}), "side panel pages", pWs->sidePageTitles().join(QLatin1Char(',')));
    auto* pAll = pWs->findChild<NodeResultView*>(QStringLiteral("wsAllResults"));
    QTreeWidget* pAllTree = pAll ? pAll->findChild<QTreeWidget*>() : nullptr;
    expect(pAllTree != nullptr && pAllTree->topLevelItemCount() > 0, "all results lists the outputs",
           pAllTree ? QString::number(pAllTree->topLevelItemCount()) : QStringLiteral("<none>"));
    auto* pToggle = pWs->findChild<QToolButton*>(QStringLiteral("wsSideToggle"));
    auto* pSide = pWs->findChild<QTabWidget*>(QStringLiteral("wsSideTabs"));
    expect(pToggle != nullptr && pSide != nullptr, "side toggle and tabs found");
    if (pToggle && pSide) {
        pToggle->click();
        pump(30);
        expect(!pWs->sideOpen() && pSide->isHidden(), "side panel collapsed");
        pWs->showSidePage(pAll);
        pump(30);
        expect(pWs->sideOpen() && !pSide->isHidden() && pSide->currentWidget() == pAll, "showing a page opens the panel on it");
        pSide->setCurrentIndex(0);
    }
    // 20261021 ZJH Q17：多张输入图（景深融合）——右栏拿掉之后入口在输入图页签上：页签认得是多图；按顺序写进方案、一步撤销；
    // 「连接自…」那条路拒并说去哪
    {
        QString strWhyM;   // 20261021 ZJH 插入失败的原因
        const QString strEdof = pEd->insertTool(QStringLiteral("DepthOfFieldFusion"), QStringLiteral("景深融合"), QStringLiteral("图像源"), &strWhyM);
        pump(80);
        expect(!strEdof.isEmpty(), "insert a depth-of-field fusion tool", strWhyM);
        pEd->focusNode(QString::fromLatin1(kSt), strEdof);
        pump(80);
        bool bMultiTab = false;   // 20261021 ZJH 输入图页签是不是多图
        for (const WsParamTab& t : pWs->model().vecParams) bMultiTab = bMultiTab || (t.strKey == QStringLiteral("imageFrom") && t.eKind == WsTabKind::Image && t.bMultiKey);
        expect(bMultiTab, "image tab knows the tool takes several images");
        const QString strBefore = pRig->liveParam(strEdof, QStringLiteral("imageFrom"));
        expect(pWs->setMultiImages(QStringLiteral("imageFrom"), {QStringLiteral("图像源.image"), QStringLiteral("图像源.image")}), "pick the images in order");
        pump(80);
        expect(pRig->liveParam(strEdof, QStringLiteral("imageFrom")) == QStringLiteral("图像源.image,图像源.image"), "ordered images written",
               pRig->liveParam(strEdof, QStringLiteral("imageFrom")));
        pEd->undoRedo(true);
        pump(80);
        expect(pRig->liveParam(strEdof, QStringLiteral("imageFrom")) == strBefore, "one undo restores the images", pRig->liveParam(strEdof, QStringLiteral("imageFrom")));
        QString strWhyC;   // 20261021 ZJH 一项项连的拒绝原因
        expect(!pEd->connectParam(strEdof, QStringLiteral("imageFrom"), QStringLiteral("图像源"), QStringLiteral("image"), &strWhyC) && strWhyC.contains(QStringLiteral("按顺序选输入图")),
               "connect menu refuses and points to the ordered picker", strWhyC);
        expect(!pWs->setMultiImages(QStringLiteral("cells"), {}), "not a multi-image tab: refused");
    }
    // 20261021 ZJH Q17 评审 A-6：行内输入按 Esc 不提交（之后失焦也不提交）
    {
        const QString strCellsBefore = pRig->liveParam(strColor, QStringLiteral("cells"));
        pEd->focusNode(QString::fromLatin1(kSt), strColor);
        pump(80);
        expect(pWs->beginNumberEdit(QStringLiteral("cells"), QStringLiteral("7")), "open the inline editor");
        QWidget* pInline = pWs->inlineEditor();
        expect(pInline != nullptr, "inline editor found");
        if (pInline) {
            QKeyEvent evEsc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
            QCoreApplication::sendEvent(pInline, &evEsc);
        }
        pump(80);
        expect(pWs->inlineEditor() == nullptr && pRig->liveParam(strColor, QStringLiteral("cells")) == strCellsBefore, "Esc closes without writing",   // 20261021 ZJH 变异 W11：查输入框没了（numberEditing 按可见算，夹具不上屏恒假）
               pRig->liveParam(strColor, QStringLiteral("cells")));
    }
    // 20261021 ZJH Q17 评审 B-F6：只收奇数的参数：按 2 步进；偶数被拨成奇数时顶栏说「只能取奇数」（不说超出范围）
    {
        QString strWhyB;
        const QString strBin = pEd->insertTool(QStringLiteral("Binarize"), QStringLiteral("二值化"), QStringLiteral("图像源"), &strWhyB);
        pump(80);
        expect(!strBin.isEmpty(), "insert a binarize tool", strWhyB);
        pEd->focusNode(QString::fromLatin1(kSt), strBin);
        pump(80);
        expect(pWs->setParam(QStringLiteral("method"), QStringLiteral("dynamic")), "switch to dynamic threshold");
        pump(80);
        expect(pWs->paramTabKeys().contains(QStringLiteral("maskSize")), "neighbourhood size tab shown", pWs->paramTabKeys().join(QLatin1Char(',')));
        expect(pWs->tabHover(QStringLiteral("maskSize")).contains(QStringLiteral("只能取奇数")), "hover says odd only", pWs->tabHover(QStringLiteral("maskSize")));
        expect(pWs->stepParam(QStringLiteral("maskSize"), -1), "step down");
        pump(80);
        expect(pRig->liveParam(strBin, QStringLiteral("maskSize")) == QStringLiteral("13"), "15 steps down to 13", pRig->liveParam(strBin, QStringLiteral("maskSize")));
        expect(pWs->editNumber(QStringLiteral("maskSize"), 20.0), "type an even number");
        pump(80);
        expect(pBar->hintText().contains(QStringLiteral("只能取奇数")) && !pBar->hintText().contains(QStringLiteral("超出范围")), "hint names the odd rule", pBar->hintText());
    }
    // 20261021 ZJH Q17 评审 B-F3 / A-4：发送模板写进不存在的引用——引用闸拦下、挂「仍然写入」；撤销之后那颗按钮作废摘掉；写对的照写
    {
        QString strWhyS;
        const QString strSend = pEd->insertTool(QStringLiteral("SendResult"), QStringLiteral("发送结果"), QStringLiteral("卡尺"), &strWhyS);
        pump(80);
        expect(!strSend.isEmpty(), "insert a send-result tool", strWhyS);
        pEd->focusNode(QString::fromLatin1(kSt), strSend);
        pump(80);
        if (!pWs->paramTabKeys().contains(QStringLiteral("template"))) pWs->addParamTab(QStringLiteral("template"));
        pump(80);
        expect(pWs->setParam(QStringLiteral("template"), QStringLiteral("R,{没有这个.value}")), "type a template with a missing reference");
        pump(80);
        expect(pRig->liveParam(strSend, QStringLiteral("template")).isEmpty(), "reference gate kept the template", pRig->liveParam(strSend, QStringLiteral("template")));
        expect(pBar->hintActionText() == QStringLiteral("仍然写入"), "write anyway offered", pBar->hintText());
        pEd->undoRedo(true);   // 20261021 ZJH 撤销一步（撤的是插入）：之前拦下的那次不再对得上
        pump(80);
        expect(pBar->hintActionText().isEmpty(), "undo drops the stale write-anyway button");
        pEd->undoRedo(false);
        pump(80);
        pEd->focusNode(QString::fromLatin1(kSt), strSend);
        pump(80);
        if (!pWs->paramTabKeys().contains(QStringLiteral("template"))) pWs->addParamTab(QStringLiteral("template"));
        pump(80);
        expect(pWs->setParam(QStringLiteral("template"), QStringLiteral("R,{卡尺.value}")), "type a valid template");
        pump(80);
        expect(pRig->liveParam(strSend, QStringLiteral("template")) == QStringLiteral("R,{卡尺.value}"), "valid template written", pRig->liveParam(strSend, QStringLiteral("template")));
    }
    // 20261021 ZJH Q17 变异 W9 / W10：装配模式下连接口子一律拒（拿真候选试）；单图的输入图页签不收「按顺序」那一串
    {
        pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
        pump(80);
        pWs->setAssemblyMode(true);
        expect(!pWs->chooseSource(QStringLiteral("useNodes"), QStringLiteral("卡尺"), QStringLiteral("ok")), "assembly mode refuses a real connection");   // 20261021 ZJH 变异 W9：用确定在候选里的那一项
        pWs->setAssemblyMode(false);
        pump(80);
        pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
        pump(80);
        expect(!pWs->setMultiImages(QStringLiteral("imageFrom"), {QStringLiteral("图像源.image")}), "single-image input refuses an ordered list");
    }
    // 20261021 ZJH Q17 评审 B-F7：接了模板页时，训练区点模型框转模板页（同训练按钮），不在实时帧上就地框
    {
        pEd->setTemplatePageRouting(true);
        QSignalSpy spyTpl(pEd, &FlowEditController::templatePageRequested);
        pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("形状匹配"));
        pump(80);
        expect(pWs->trainingTabKeys().contains(QStringLiteral("modelRoi")), "model region in the training area", pWs->trainingTabKeys().join(QLatin1Char(',')));
        expect(pWs->pressTraining(QStringLiteral("modelRoi")), "press the model region");
        pump(80);
        expect(spyTpl.count() == 1 && spyTpl.at(0).at(2).toInt() == 0, "routed to the template page's model box", QString::number(spyTpl.count()));
        pEd->setTemplatePageRouting(false);
    }
    // 20261021 ZJH ⑨ 引用闸：几何运算断开必填的「形状匹配」被拦下，顶栏挂「仍然写入」；点了才断开
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("几何运算"));
    pump(80);
    pWs->chooseDisconnect(QStringLiteral("nodeA"), QStringLiteral("形状匹配"));
    pump(80);
    expect(pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("nodeA")) == QStringLiteral("形状匹配"), "ref gate kept the required source");
    expect(pBar->hintActionText() == QStringLiteral("仍然写入"), "tool bar offers to write anyway", pBar->hintText() + QStringLiteral(" | ") + pBar->hintActionText());
    pump(5400);   // 20261021 ZJH 变异 T1：挂着按钮的提示不 5 秒自清（人要读完再决定点不点）
    expect(pBar->hintActionText() == QStringLiteral("仍然写入") && pBar->hintText().contains(QStringLiteral("引用")), "the hint with an action stays past 5 s", pBar->hintText());   // 20261021 ZJH 变异 T1：到期清的是字，按钮另算——两样都要在
    expect(pBar->triggerHintAction(), "press write anyway");
    pump(80);
    expect(pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("nodeA")).isEmpty(), "written anyway", pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("nodeA")));
    expect(pBar->hintActionText().isEmpty(), "action gone after use");
    // 20261021 ZJH ⑩ 训练区（放最后：点了区域就进图上框选、框选期间锁着选中）：点区域 → 属性面板（承载者）对准颜色识别
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(80);
    pEd->focusNode(QString::fromLatin1(kSt), strColor);
    pump(80);
    expect(pWs->pressTraining(QStringLiteral("roi")), "press the region tab");
    pump(80);
    auto* pPanel = pEd->propsWidget()->findChild<PropertyPanel*>();
    expect(pPanel != nullptr && pPanel->node() == strColor, "property panel carries the node", pPanel ? pPanel->node() : QStringLiteral("<none>"));
    // 20261021 ZJH Q17 评审 B-F8：面板交出去（不上屏）时，它提示条上的话转到顶栏；被引用闸拦下的挂「仍然写入」
    pEd->setPanelsDetached(true);
    if (pPanel) {
        emit pPanel->hintShown(QStringLiteral("已修正：测试"), false, false);
        pump(30);
        expect(pBar->hintText().contains(QStringLiteral("已修正：测试")), "panel feedback relayed to the tool bar", pBar->hintText());
        emit pPanel->hintShown(QStringLiteral("没有写入——测试\n第二行"), true, true);
        pump(30);
        expect(pBar->hintActionText() == QStringLiteral("仍然写入") && !pBar->hintText().contains(QLatin1Char('\n')), "blocked panel commit offers write anyway on one line", pBar->hintText());
        expect(pBar->triggerHintAction(), "press it");
        pump(30);
        expect(pBar->hintText().contains(QStringLiteral("作废")), "nothing pending in the panel: says it is stale", pBar->hintText());
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261015 ZJH 场景 expose（Q13c-T3 / T4，设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R8）：
// 工作区页签右键开放 / 取消开放（直写方案、一步可撤销）、页签开放名与工具流程角标、「配方参数和结果」页（改名、加项、撞位拒、改位号、
// 非法位号、值随记录就地更新不重建）、图像结果不能开放、没有「编辑流程」权限拒
int scenarioExpose(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261015 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    ToolFlowView* pView = pEd->toolFlowView();
    ExposePage* pPage = pEd->exposePage();
    expect(pWs && pView && pPage, "editor owns the workspace, the flow view and the expose page");
    if (!pWs || !pView || !pPage) return 1;
    const QString strSt = QString::fromLatin1(kSt);   // 20261015 ZJH 工位名
    auto liveExposes = [pRig](const QString& strNode) {   // 20261015 ZJH 方案里某节点的开放项
        const qv::FlowNode* p = pRig->live().node(strNode);
        return p ? qv::readNodeExposes(*p) : QVector<qv::ExposeItem>();
    };
    expect(pPage->model().vecParams.isEmpty() && pPage->model().vecResults.isEmpty(), "page starts empty");
    // 20261015 ZJH ① 卡尺：第一个数值页签右键「设为配方参数」→ 方案里一项参数、页签带开放名、卡尺方框带角标、页面参数表一行
    pEd->focusNode(strSt, QStringLiteral("卡尺"));
    pump(50);
    QString strNumKey;   // 20261015 ZJH 第一个数值页签
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.eKind == WsTabKind::Number && strNumKey.isEmpty()) strNumKey = t.tabId();
    }
    expect(!strNumKey.isEmpty(), "caliper has a number tab", pWs->paramTabKeys().join(QLatin1Char(',')));
    expect(pWs->exposeRefusal(strNumKey, true).isEmpty(), "number tab can be exposed", pWs->exposeRefusal(strNumKey, true));
    pRig->sol.clearDirty();
    expect(pWs->exposeTab(strNumKey, true), "expose the number tab");
    pump(100);
    QVector<qv::ExposeItem> vec = liveExposes(QStringLiteral("卡尺"));
    expect(vec.size() == 1 && vec.value(0).eKind == qv::ExposeKind::Param && vec.value(0).strRef == strNumKey, "param exposed in the solution",
           QString::number(vec.size()));
    expect(pRig->sol.isDirty(), "solution dirty after exposing");
    expect(!pWs->tabExposedName(strNumKey, true).isEmpty(), "tab carries the exposed name");
    expect(!pWs->findChildren<QLabel*>(QStringLiteral("wsExposeMark")).isEmpty(), "exposed tab shows its mark");
    expect(pView->exposeMarked(QStringLiteral("卡尺")) && !pView->exposeMarked(QStringLiteral("斑点")), "caliper box marked, blob not");
    expect(pPage->model().vecParams.size() == 1 && pPage->model().vecParams.value(0).bEditable, "page lists one editable param row");
    expect(!pWs->exposeTab(strNumKey, true), "already exposed: no second expose");
    QString strWhyM;   // 20261015 ZJH 下面两条的被拒原因
    // 20261015 ZJH Q13c 变异 C02：编辑器自己也拦第二次开放，说「已经开放过了」（不交给方案核对报「开放的是同一个」那句绕的）
    expect(!pEd->exposeTool(QStringLiteral("卡尺"), strNumKey, true, &strWhyM) && strWhyM.contains(QStringLiteral("已经开放过了")), "controller refuses a second expose of the same parameter", strWhyM);
    // 20261015 ZJH Q13c 变异 C19：页面给的节点内序号对得上、引用对不上（页面落后于方案）——不猜、不改
    expect(!pEd->renameExpose(QStringLiteral("卡尺"), true, QStringLiteral("没有这个键"), QStringLiteral("乱改"), &strWhyM, 0) && strWhyM.contains(QStringLiteral("没有开放过")),
           "an item index whose reference does not match is not edited", strWhyM);
    {
        // 20261015 ZJH Q13c 评审 A-I2：在工作区改开放了的参数的值，页面的值列跟上
        double dNum = 0.0;   // 20261015 ZJH 此刻的值
        for (const WsParamTab& t : pWs->model().vecParams) if (t.tabId() == strNumKey) dNum = t.dValue;
        QString strW;        // 20261015 ZJH 原因
        expect(pEd->setParamValue(QStringLiteral("卡尺"), strNumKey, dNum + 1.0, &strW), "edit the exposed parameter", strW);
        pump(50);
        double dNow = 0.0;   // 20261015 ZJH 方案里改后的值
        for (const WsParamTab& t : pWs->model().vecParams) if (t.tabId() == strNumKey) dNow = t.dValue;
        expect(pPage->model().vecParams.value(0).strValue == QString::number(dNow, 'g', 6), "page follows a parameter edit",
               pPage->model().vecParams.value(0).strValue + QStringLiteral(" / ") + QString::number(dNow, 'g', 6));
    }
    QString strWhy;   // 20261015 ZJH 拒绝原因
    expect(!pEd->exposeTool(QStringLiteral("卡尺"), strNumKey, true, &strWhy) && !strWhy.isEmpty(), "controller refuses a second expose of the same key", strWhy);
    QString strNumLabel;   // 20261015 ZJH 数值页签的显示名（中文界面下即插件原文）
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.tabId() == strNumKey) strNumLabel = t.strLabel;
    }
    expect(liveExposes(QStringLiteral("卡尺")).value(0).strName == strNumLabel, "default name is the tab label",
           liveExposes(QStringLiteral("卡尺")).value(0).strName + QStringLiteral(" / ") + strNumLabel);
    // 20261015 ZJH ② 结果页签「量测值」右键「设为配方结果」→ 页面结果表一行、REAL 第 0 位
    expect(pWs->exposeTab(QStringLiteral("value"), false), "expose the value result");
    pump(100);
    vec = liveExposes(QStringLiteral("卡尺"));
    expect(vec.size() == 2 && vec.value(1).eType == qv::ExposeType::Real && vec.value(1).nSlot == 0, "result exposed as REAL slot 0", QString::number(vec.size()));
    QString strValueLabel;   // 20261015 ZJH 结果页签「量测值」的显示名
    for (const WsResultTab& r : pWs->model().vecResults) {
        if (r.strField == QStringLiteral("value")) strValueLabel = r.strLabel;
    }
    expect(vec.value(1).strName == strValueLabel, "default result name is the tab label", vec.value(1).strName + QStringLiteral(" / ") + strValueLabel);
    expect(!pWs->tabExposedName(QStringLiteral("value"), false).isEmpty(), "result tab carries the exposed name");   // 20261015 ZJH Q13c 评审 V38
    {
        int nMarks = 0;   // 20261015 ZJH Q13c 评审 V42：参数、结果两个页签都带小菱形（藏着等删的旧页签不算）
        for (QLabel* pL : pWs->findChildren<QLabel*>(QStringLiteral("wsExposeMark"))) nMarks += pL->isVisibleTo(pWs) ? 1 : 0;   // 20261015 ZJH 连同祖先看（旧页签整块藏着）
        expect(nMarks == 2, "both exposed tabs show their marks", QString::number(nMarks));
    }
    expect(pPage->model().vecResults.size() == 1, "page lists one result row");
    expect(pPage->cellText(false, 0, ExposePage::ColType) == QStringLiteral("REAL"), "type column", pPage->cellText(false, 0, ExposePage::ColType));
    // 20261015 ZJH ③ 一步撤销 / 重做（直写方案的命令也在画布撤销栈里）
    pEd->undoRedo(true);
    pump(100);
    expect(liveExposes(QStringLiteral("卡尺")).size() == 1 && pPage->model().vecResults.isEmpty(), "undo removes the result");
    pEd->undoRedo(false);
    pump(100);
    expect(liveExposes(QStringLiteral("卡尺")).size() == 2 && pPage->model().vecResults.size() == 1, "redo brings it back");
    // 20261015 ZJH ④ 页面格里改名 → 方案跟着改
    expect(pPage->editName(false, 0, QStringLiteral("量测值X")), "rename in the page");
    pump(100);
    expect(pPage->model().vecResults.value(0).strName == QStringLiteral("量测值X"), "renamed on the page", pPage->model().vecResults.value(0).strName);
    expect(liveExposes(QStringLiteral("卡尺")).value(1).strName == QStringLiteral("量测值X"), "renamed in the solution");
    // 20261015 ZJH ⑤ 页面「添加」斑点一个 REAL 结果 → 分到 REAL 下一个空位 1；改成 0 撞量测值X 拒、方案不动；改成 5 收
    int nCand = -1;   // 20261015 ZJH 斑点第一个缺省 REAL 的结果候选
    for (int i = 0; i < pPage->model().vecCands.size(); ++i) {
        const ExposeCand& c = pPage->model().vecCands[i];
        if (nCand >= 0 || c.eKind != qv::ExposeKind::Result || c.strNode != QStringLiteral("斑点")) continue;
        const QVector<qv::ExposeType> vt = qv::exposeTypesFor(c.eKind, QStringLiteral("Blob"), c.strRef, pRig->registry, nullptr);
        if (!vt.isEmpty() && vt.first() == qv::ExposeType::Real) nCand = i;
    }
    expect(nCand >= 0, "a REAL result candidate on the blob");
    expect(pPage->addCand(nCand), "add from the page menu");
    pump(100);
    const QVector<qv::ExposeItem> vecBlob = liveExposes(QStringLiteral("斑点"));
    expect(vecBlob.size() == 1 && vecBlob.value(0).eType == qv::ExposeType::Real && vecBlob.value(0).nSlot == 1, "blob result gets the next free REAL slot",
           QString::number(vecBlob.value(0).nSlot));
    expect(pView->exposeMarked(QStringLiteral("斑点")), "blob box marked now");
    const int nIdxBeforeClash = pEd->draftModel().undoStack()->index();   // 20261015 ZJH 撞位拒之前的撤销栈位置
    expect(!pEd->setExposeSlot(QStringLiteral("斑点"), false, vecBlob.value(0).strRef, 0, &strWhy) && !strWhy.isEmpty(), "slot clash refused", strWhy);
    expect(liveExposes(QStringLiteral("斑点")).value(0).nSlot == 1, "slot unchanged after the refusal");
    expect(pEd->draftModel().undoStack()->index() == nIdxBeforeClash && !pEd->draftModel().undoStack()->canRedo(), "a refused edit leaves no command behind",
           QString::number(pEd->draftModel().undoStack()->index() - nIdxBeforeClash));
    expect(pEd->setExposeSlot(QStringLiteral("斑点"), false, vecBlob.value(0).strRef, 5, &strWhy), "free slot accepted", strWhy);
    pump(100);
    expect(liveExposes(QStringLiteral("斑点")).value(0).nSlot == 5, "slot moved to 5");
    const int nBlobRow = pPage->rowOf(false, vecBlob.value(0).strName);
    // 20261015 ZJH Q13c 评审 B-I5：像用户那样在格里敲字（itemChanged → 排到下一拍提交），泵过事件再看
    expect(pPage->typeIntoCell(false, nBlobRow, ExposePage::ColSlot, QStringLiteral("abc")), "type into the slot cell");
    pump(50);
    expect(pPage->hintText().contains(QStringLiteral("位号要填")), "non-numeric slot refused on the page", pPage->hintText());
    expect(pPage->cellText(false, nBlobRow, ExposePage::ColSlot) == QStringLiteral("5"), "slot cell restored", pPage->cellText(false, nBlobRow, ExposePage::ColSlot));
    // 20261015 ZJH ⑥ 产线记录到 → 值列就地更新、不重建；记录里没有的那一项写「本轮没算」
    RecordView view;   // 20261015 ZJH 一条产线记录（只要开放结果的值）
    view.strStation = strSt;
    qv::ExposedValue val;
    val.strName = QStringLiteral("量测值X");
    val.strNode = QStringLiteral("卡尺");   // 20261015 ZJH Q13c 评审 B-Q4：页面按节点 + 引用认项
    val.strRef = QStringLiteral("value");
    val.eType = qv::ExposeType::Real;
    val.value = 1.5f;
    val.nFlags = qv::exposeflag::kValid | qv::exposeflag::kComputed;
    view.vecExposed = {val};
    const int nRebuilds = pPage->rebuildCount();
    pEd->onFlushed(strSt, view, StationCounters());
    pump(50);
    const int nValRow = pPage->rowOf(false, QStringLiteral("量测值X"));
    expect(pPage->cellText(false, nValRow, ExposePage::ColValue) == QStringLiteral("1.5"), "value from the record", pPage->cellText(false, nValRow, ExposePage::ColValue));
    expect(pPage->rebuildCount() == nRebuilds, "record flow does not rebuild the page", QString::number(pPage->rebuildCount() - nRebuilds));
    expect(pPage->cellText(false, pPage->rowOf(false, vecBlob.value(0).strName), ExposePage::ColNote) == QStringLiteral("本轮没算"), "missing value reads not computed");
    // 20261015 ZJH ⑥b 页面因编辑重建之后，记录的值还在（编辑器记着各工位最近一轮）；改名改成同一个名字不压命令
    const int nUndoIdx = pEd->draftModel().undoStack()->index();
    expect(pEd->renameExpose(QStringLiteral("卡尺"), false, QStringLiteral("value"), QStringLiteral("量测值X"), &strWhy), "rename to the same name is fine", strWhy);
    expect(pEd->draftModel().undoStack()->index() == nUndoIdx, "same name pushes no command");
    expect(pEd->setExposeSlot(QStringLiteral("斑点"), false, vecBlob.value(0).strRef, 6, &strWhy), "move the blob slot again", strWhy);
    pump(100);
    expect(pPage->rebuildCount() > nRebuilds, "an edit rebuilds the page");
    expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue) == QStringLiteral("1.5"), "value kept across the rebuild",
           pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue));
    // 20261015 ZJH ⑥b2 Q13c 评审 B-I4：删掉挂着开放项的斑点——顶栏点名带走了几项；撤销回来，开放项也回来（设计 §6：回到第一次删除那一刻的样子）
    {
        auto* pBarDel = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
        expect(pEd->deleteNodes({QStringLiteral("斑点")}, &strWhy), "delete the blob", strWhy);
        pump(150);
        expect(pBarDel && pBarDel->hintText().contains(QStringLiteral("带走了")), "deleting names the exposes it took", pBarDel ? pBarDel->hintText() : QString());
        expect(pRig->live().node(QStringLiteral("斑点")) == nullptr, "blob gone from the solution");
        pEd->undoRedo(true);
        pump(150);
        expect(liveExposes(QStringLiteral("斑点")).size() == 1, "undo brings the blob back with its expose", QString::number(liveExposes(QStringLiteral("斑点")).size()));
    }
    // 20261015 ZJH ⑥c 卡尺与斑点组成群组：群组框带开放标记；撤销组合
    expect(pEd->groupNodes({QStringLiteral("卡尺"), QStringLiteral("斑点")}, &strWhy), "group caliper and blob", strWhy);
    pump(100);
    QString strGroup;   // 20261015 ZJH 新群组的名字（画着的方框里不是工具的那一个）
    for (const QString& n : pView->shownNodes()) {
        if (pView->isGroup(n)) strGroup = n;
    }
    expect(!strGroup.isEmpty() && pView->exposeMarked(strGroup), "group box carries the mark", strGroup);
    pEd->undoRedo(true);
    pump(100);
    // 20261015 ZJH ⑥c2 Q13c 评审 V29：卡尺、斑点的「通过」先后开放——第二个撞了显示名，加序号；完了收回
    {
        expect(pEd->exposeTool(QStringLiteral("卡尺"), QStringLiteral("ok"), false, &strWhy), "expose caliper ok", strWhy);
        pump(50);
        expect(pEd->exposeTool(QStringLiteral("斑点"), QStringLiteral("ok"), false, &strWhy), "expose blob ok", strWhy);
        pump(50);
        QString strOk1, strOk2;   // 20261015 ZJH 两项的名字
        for (const qv::ExposeItem& it : liveExposes(QStringLiteral("卡尺"))) if (it.strRef == QStringLiteral("ok")) strOk1 = it.strName;
        for (const qv::ExposeItem& it : liveExposes(QStringLiteral("斑点"))) if (it.strRef == QStringLiteral("ok")) strOk2 = it.strName;
        expect(!strOk1.isEmpty() && strOk2 == strOk1 + QStringLiteral(" 2"), "the second same-label expose gets a number", strOk1 + QStringLiteral(" / ") + strOk2);
        expect(pEd->unexposeTool(QStringLiteral("卡尺"), QStringLiteral("ok"), false, &strWhy) && pEd->unexposeTool(QStringLiteral("斑点"), QStringLiteral("ok"), false, &strWhy),
               "unexpose both again", strWhy);
        pump(50);
        expect(!pEd->unexposeTool(QStringLiteral("卡尺"), QStringLiteral("nope"), true, &strWhy) && !strWhy.isEmpty(), "controller refuses unexposing what is not exposed", strWhy);   // 20261015 ZJH V31
    }
    // 20261015 ZJH ⑥d 别的工位的记录不碰本工位的行（同名也不碰）
    {
        RecordView other;   // 20261015 ZJH 另一个工位的一条记录，名字恰好同名
        other.strStation = QStringLiteral("S9");
        qv::ExposedValue v9 = val;
        v9.value = 9.5f;
        other.vecExposed = {v9};
        pEd->onFlushed(QStringLiteral("S9"), other, StationCounters());
        pump(50);
        expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue) == QStringLiteral("1.5"), "another station's record leaves this row alone",
               pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue));
    }
    // 20261015 ZJH ⑥e 选工具不重建页面（模型没变）
    {
        const int nRb = pPage->rebuildCount();
        pEd->focusNode(strSt, QStringLiteral("斑点"));
        pump(50);
        pEd->focusNode(strSt, QStringLiteral("卡尺"));
        pump(50);
        expect(pPage->rebuildCount() == nRb, "selecting tools does not rebuild the page", QString::number(pPage->rebuildCount() - nRb));
        // 20261015 ZJH Q13c 评审 B-I5：改一个没开放的参数（会刷页面、模型没变）也不重建
        pEd->focusNode(strSt, QStringLiteral("斑点"));
        pump(50);
        QString strBlobNum;   // 20261015 ZJH 斑点一个数值页签（没开放）
        double dVal = 0.0;
        for (const WsParamTab& t : pWs->model().vecParams) {
            if (t.eKind == WsTabKind::Number && t.strExposed.isEmpty() && strBlobNum.isEmpty()) { strBlobNum = t.strKey; dVal = t.dValue; }
        }
        expect(!strBlobNum.isEmpty(), "blob has an unexposed number tab");
        const int nRb2 = pPage->rebuildCount();
        expect(pEd->setParamValue(QStringLiteral("斑点"), strBlobNum, dVal + 1.0, &strWhy), "edit an unexposed parameter", strWhy);
        pump(50);
        expect(pPage->rebuildCount() == nRb2, "editing an unexposed parameter does not rebuild the page", QString::number(pPage->rebuildCount() - nRb2));
        pEd->focusNode(strSt, QStringLiteral("卡尺"));
        pump(50);
    }
    // 20261015 ZJH ⑥f 本地试跑：结果态下当前工位的值按试跑（卡尺.value = 2.5），产线记录不冲掉它
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    expect(pRunner != nullptr && pBar != nullptr, "runner and tool bar found");
    if (!pRunner || !pBar) return 1;
    AppSettings::setAutoRunOnChange(false);   // 20261015 ZJH 改参不自动重跑（真跑会换掉注入的试跑结果）
    {
        QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);
        emit pBar->trialRunClicked();   // 20261015 ZJH 没帧时点一次：执行器当场回、编辑器记下世代号，后面注入的结果才认
        for (int i = 0; i < 100 && spyRun.isEmpty(); ++i) pump(50);
        expect(!spyRun.isEmpty(), "the frameless trial run comes back");
        pump(50);
    }
    {
        quartz::ui::LocalRunResult lr;   // 20261015 ZJH 一轮试跑：卡尺的量测值 2.5
        lr.bOk = true;
        lr.view.strStation = strSt;
        lr.view.nRunSeq = 3;
        lr.view.bOk = true;
        lr.view.bHasFrame = true;
        lr.view.pFrame = touchFrame(touchFrameBytes());
        lr.view.pDisplay = std::make_shared<qv::DisplayPack>();
        lr.scalars.insert(QStringLiteral("卡尺.value"), QVariantList{2.5});
        emit pRunner->finished(lr);
        pump(100);
    }
    expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue) == QStringLiteral("2.5"), "local trial value shown",
           pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue));
    pEd->onFlushed(strSt, view, StationCounters());   // 20261015 ZJH 本地结果态里来一条产线记录（1.5）
    pump(50);
    expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue) == QStringLiteral("2.5"), "line record does not overwrite the trial value",
           pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue));
    // 20261015 ZJH ⑥g 重做被核对拒：开放判定的「通过」→ 撤销 → 方案里直接让斑点占了同名同位 → 重做拒、顶栏说
    expect(pEd->exposeTool(QStringLiteral("判定"), QStringLiteral("ok"), false, &strWhy), "expose the judge result", strWhy);
    pump(100);
    const qv::ExposeItem itJudge = liveExposes(QStringLiteral("判定")).value(0);   // 20261015 ZJH 刚开放的那一项
    pEd->undoRedo(true);
    pump(100);
    expect(liveExposes(QStringLiteral("判定")).isEmpty(), "undo removed the judge result");
    {
        QVector<qv::ExposeItem> vecB = liveExposes(QStringLiteral("斑点"));
        qv::ExposeItem clash = itJudge;   // 20261015 ZJH 同名同类型同位
        clash.strRef = QStringLiteral("ok");
        vecB.push_back(clash);
        expect(pRig->sol.setNodeExposes(strSt, QStringLiteral("斑点"), vecB, &pRig->registry, &strWhy), "a direct write takes the name and slot", strWhy);
    }
    pEd->undoRedo(false);
    pump(100);
    expect(liveExposes(QStringLiteral("判定")).isEmpty() && pBar->hintText().contains(QStringLiteral("没有重做")), "refused redo is explained", pBar->hintText());
    // 20261015 ZJH ⑥h 撤销没写回：开放卡尺另一个结果 → 方案里直接把它改了名 → 撤销不动、顶栏说
    {
        int nIdx = -1;   // 20261015 ZJH 卡尺一个还没开放的结果候选
        for (int i = 0; i < pPage->model().vecCands.size(); ++i) {
            const ExposeCand& c = pPage->model().vecCands[i];
            if (nIdx < 0 && c.eKind == qv::ExposeKind::Result && c.strNode == QStringLiteral("卡尺")) nIdx = i;
        }
        expect(nIdx >= 0 && pPage->addCand(nIdx), "add another caliper result");
        pump(100);
        QVector<qv::ExposeItem> vecC = liveExposes(QStringLiteral("卡尺"));
        expect(vecC.size() == 3, "caliper has three exposes now (param, value, the new one)", QString::number(vecC.size()));
        vecC.last().strName = QStringLiteral("别处改的名");
        expect(pRig->sol.setNodeExposes(strSt, QStringLiteral("卡尺"), vecC, &pRig->registry, &strWhy), "a direct rename", strWhy);
        pEd->undoRedo(true);
        pump(100);
        expect(liveExposes(QStringLiteral("卡尺")).size() == 3 && pBar->hintText().contains(QStringLiteral("没有撤回")), "refused undo is explained", pBar->hintText());
    }
    // 20261015 ZJH ⑦ 工作区取消开放卡尺的参数 → 方案里只剩结果、页面参数表空
    pEd->focusNode(strSt, QStringLiteral("卡尺"));
    pump(50);
    expect(pWs->unexposeTab(strNumKey, true), "unexpose from the tab menu");
    pump(100);
    expect(liveExposes(QStringLiteral("卡尺")).size() == 2 && pPage->model().vecParams.isEmpty(), "param unexposed, results kept");
    expect(!pWs->unexposeTab(strNumKey, true), "not exposed: no unexpose");
    // 20261015 ZJH ⑧ 图像结果不能开放（菜单项灰着、说原因）
    pEd->focusNode(strSt, QStringLiteral("图像源"));
    pump(50);
    QString strImageTab;   // 20261015 ZJH 图像源的图像结果页签
    for (const WsResultTab& r : pWs->model().vecResults) {
        if (r.bImage && strImageTab.isEmpty()) strImageTab = r.tabId();
    }
    expect(!strImageTab.isEmpty(), "image source has an image result tab");
    expect(!pWs->exposeRefusal(strImageTab, false).isEmpty() && !pWs->exposeTab(strImageTab, false), "image result cannot be exposed", pWs->exposeRefusal(strImageTab, false));
    expect(!pEd->exposeTool(QStringLiteral("图像源"), strImageTab, false, &strWhy) && !strWhy.isEmpty(), "controller refuses exposing an image", strWhy);   // 20261015 ZJH Q13c 评审 V30
    // 20261015 ZJH ⑨ 操作员没有「编辑流程」：拒，方案不动
    PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);
    expect(!pEd->exposeTool(QStringLiteral("判定"), QStringLiteral("ok"), false, &strWhy) && strWhy.contains(QStringLiteral("权限")), "operator refused", strWhy);
    expect(liveExposes(QStringLiteral("判定")).isEmpty(), "nothing written for the operator");
    {
        // 20261015 ZJH Q13c 评审 A-M8：降成操作员之后撤销一条开放命令——写函数再核权限，没写回、顶栏说
        const qsizetype nBeforeUndo = liveExposes(QStringLiteral("卡尺")).size();   // 20261015 ZJH 撤销前卡尺上的开放项数
        pEd->undoRedo(true);
        pump(100);
        auto* pBarOp = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
        expect(liveExposes(QStringLiteral("卡尺")).size() == nBeforeUndo && pBarOp && pBarOp->hintText().contains(QStringLiteral("没有撤回")),
               "operator cannot undo an expose", pBarOp ? pBarOp->hintText() : QString());
    }
    {
        // 20261015 ZJH Q13c 变异 C01：画布上排着一个结构改动时操作员点开放——先拦权限（说「权限」），不先去同步草稿（同步会因权限失败、报的是「画布上的改动没能写进方案」）
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
        expect(pEd->deleteNodes({QStringLiteral("斑点")}, &strWhy), "queue a structural draft change", strWhy);   // 20261015 ZJH 不泵事件：0 ms 同步计时器还没跑
        PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);
        expect(!pEd->exposeTool(QStringLiteral("判定"), QStringLiteral("ok"), false, &strWhy) && strWhy.contains(QStringLiteral("权限")),
               "operator refused before the pending draft is synced", strWhy);
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
        pump(150);              // 20261015 ZJH 工程师身份下草稿同步（斑点删掉）
        pEd->undoRedo(true);    // 20261015 ZJH 撤销删除：斑点回来
        pump(150);
        expect(pRig->live().node(QStringLiteral("斑点")) != nullptr, "blob restored after the draft check");
        PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);   // 20261015 ZJH 回到 ⑨ 的身份（下面接着换回工程师）
    }
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    // 20261015 ZJH ⑩ 换型（方案换过之后的强制重载）：上一个方案的最近值清掉
    pEd->reloadStationForNewSolution(strSt);
    pump(100);
    expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue).isEmpty(), "recipe reload clears the last values",
           pPage->cellText(false, pPage->rowOf(false, QStringLiteral("量测值X")), ExposePage::ColValue));
    // 20261015 ZJH ⑪ Q13c 变异 C22 / 评审 A-Q4：换成一个没有工位的方案——页面不留旧方案的可改行
    pRig->sol.stations.clear();
    pEd->reloadStationForNewSolution(QString());
    pump(50);
    expect(pPage->model().vecParams.isEmpty() && pPage->model().vecResults.isEmpty(), "a solution without stations empties the page",
           QString::number(pPage->model().vecParams.size()) + QStringLiteral(" / ") + QString::number(pPage->model().vecResults.size()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261015 ZJH 场景 expose2（Q13c 评审 B-I6 / B-I2 / B-M9 / V40 / V49–V52）：方案里另有一个本机工位 S2（两项结果撞 REAL 第 3 位，手改文件留下的），斑点锁了一个数值参数。
// 别的工位的行只读、说明列保留问题全文、它的记录不冲掉问题；锁定参数的页签不给开放；改类型（DINT → INT）；页面删除；在格里改名撞名被拒、格子改回；
// 非法位号 / 空名提示；窗口不因开放项变宽
int scenarioExpose2(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261015 ZJH 故意不释放（_Exit 收尾）
    QString strLockedKey;           // 20261015 ZJH 斑点上锁定的数值参数
    QStringList lstS2Fields;        // 20261015 ZJH S2 卡尺上两个缺省 REAL 的结果字段
    expect(pRig->setUp(strRoot, [&strLockedKey, &lstS2Fields, pRig](qv::Solution& sol) {
        for (const quartz::abi::ParamSpec& sp : pRig->registry.paramSpecs(QStringLiteral("Blob"))) {   // 20261015 ZJH 斑点第一个现场档数值参数
            const bool bNum = sp.type == quartz::abi::ParamType::Int || sp.type == quartz::abi::ParamType::Double;
            if (bNum && sp.tier == quartz::abi::ParamTier::Field && strLockedKey.isEmpty()) strLockedKey = sp.strKey;
        }
        sol.station(QString::fromLatin1(kSt))->flow.node(QStringLiteral("斑点"))->extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{strLockedKey});
        for (const quartz::abi::FieldDesc& f : pRig->registry.outputFields(QStringLiteral("Caliper"))) {   // 20261015 ZJH 卡尺两个缺省 REAL 的结果
            const QVector<qv::ExposeType> vt = qv::exposeTypesFor(qv::ExposeKind::Result, QStringLiteral("Caliper"), f.strName, pRig->registry, nullptr);
            if (!vt.isEmpty() && vt.first() == qv::ExposeType::Real && lstS2Fields.size() < 2) lstS2Fields << f.strName;
        }
        qv::StationDef s2;   // 20261015 ZJH 第二个本机工位
        s2.strName = QStringLiteral("S2");
        s2.strExecutor = QStringLiteral("local");
        s2.flow.nodes << mk(QStringLiteral("卡尺2"), QStringLiteral("Caliper"));
        QVector<qv::ExposeItem> vec;
        for (int i = 0; i < lstS2Fields.size(); ++i) {
            qv::ExposeItem it;
            it.eKind = qv::ExposeKind::Result;
            it.strRef = lstS2Fields[i];
            it.strName = i == 0 ? QStringLiteral("S2值") : QStringLiteral("S2值2");
            it.eType = qv::ExposeType::Real;
            it.nSlot = 3;   // 20261015 ZJH 两项撞同一位
            vec.push_back(it);
        }
        qv::writeNodeExposes(s2.flow.nodes[0], vec);
        sol.stations.push_back(s2);
        // 20261015 ZJH Q13c 评审 A-M1 / B-Q6：判定上只挂着一项读不了的（以后版本的 LREAL）——不画角标、页面报读不了
        sol.station(QString::fromLatin1(kSt))->flow.node(QStringLiteral("判定"))->extra.insert(QLatin1String(qv::kExposeKey),
            QJsonArray{QJsonObject{{QStringLiteral("kind"), QStringLiteral("result")}, {QStringLiteral("ref"), QStringLiteral("ok")},
                                   {QStringLiteral("name"), QStringLiteral("将来")}, {QStringLiteral("type"), QStringLiteral("LREAL")}, {QStringLiteral("slot"), 0}}});
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    ExposePage* pPage = pEd->exposePage();
    ToolFlowView* pView = pEd->toolFlowView();
    expect(pWs && pPage && pView && lstS2Fields.size() == 2 && !strLockedKey.isEmpty(), "fixtures ready", lstS2Fields.join(QLatin1Char(',')));
    if (!pWs || !pPage || !pView || lstS2Fields.size() != 2) return 1;
    const QString strSt = QString::fromLatin1(kSt);
    QString strWhy;
    const int nMinW0 = pView->minimumSizeHint().width();   // 20261015 ZJH 开放之前工具流程面板的最小宽
    pEd->refreshStationList();
    pump(50);
    pEd->focusNode(strSt, QStringLiteral("卡尺"));   // 20261015 ZJH 触发一次刷新：页面按方案出
    pump(50);
    expect(!pView->exposeMarked(QStringLiteral("判定")), "a node with only unreadable items is not marked");
    expect(pPage->hintText().contains(QStringLiteral("读不了")), "page says some items cannot be read", pPage->hintText());
    // 20261015 ZJH ① S2 的两行：只读、名字格悬停说去哪改、问题行的说明列悬停是问题全文（B-M9）
    const int nS2 = pPage->rowOf(false, QStringLiteral("S2值"));
    const int nS2b = pPage->rowOf(false, QStringLiteral("S2值2"));
    expect(nS2 >= 0 && nS2b >= 0, "other station's rows listed");
    expect(!pPage->cellEditable(false, nS2, ExposePage::ColName) && !pPage->cellEditable(false, nS2, ExposePage::ColSlot) && !pPage->cellEditable(false, nS2, ExposePage::ColType),
           "other station's cells are read-only");
    expect(pPage->cellTip(false, nS2, ExposePage::ColName).contains(QStringLiteral("S2")), "read-only tip names the station", pPage->cellTip(false, nS2, ExposePage::ColName));
    expect(pPage->cellTip(false, nS2b, ExposePage::ColNote).contains(QStringLiteral("第 3 位")), "problem tip keeps the full problem", pPage->cellTip(false, nS2b, ExposePage::ColNote));
    expect(!pPage->removeRowAt(false, nS2) && pPage->hintText().contains(QStringLiteral("那个工位")), "other station's row cannot be removed here", pPage->hintText());   // 20261015 ZJH V50
    // 20261015 ZJH ② S2 的记录：没问题的行值上来，问题行的说明列仍是问题（V52）
    {
        RecordView rec;   // 20261015 ZJH S2 的一条记录
        rec.strStation = QStringLiteral("S2");
        for (int i = 0; i < 2; ++i) {
            qv::ExposedValue v;
            v.strNode = QStringLiteral("卡尺2");
            v.strRef = lstS2Fields[i];
            v.eType = qv::ExposeType::Real;
            v.value = 2.0f + i;
            v.nFlags = qv::exposeflag::kValid | qv::exposeflag::kComputed;
            rec.vecExposed.push_back(v);
        }
        pEd->onFlushed(QStringLiteral("S2"), rec, StationCounters());
        pump(50);
        expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("S2值")), ExposePage::ColValue) == QStringLiteral("2"), "other station's value shown");
        expect(pPage->cellText(false, pPage->rowOf(false, QStringLiteral("S2值2")), ExposePage::ColNote).contains(QStringLiteral("第 3 位")), "problem text kept on a record",
               pPage->cellText(false, pPage->rowOf(false, QStringLiteral("S2值2")), ExposePage::ColNote));
    }
    // 20261015 ZJH ③ 锁定的参数：页签上「设为配方参数」灰着、说锁定（V40）
    pEd->focusNode(strSt, QStringLiteral("斑点"));
    pump(50);
    expect(pWs->exposeRefusal(strLockedKey, true).contains(QStringLiteral("锁定")), "locked parameter cannot be exposed", pWs->exposeRefusal(strLockedKey, true));
    // 20261015 ZJH ④ 改类型（B-I2）：本工位一个整数参数从「添加」开放——缺省 DINT（V28），类型下拉改成 INT；不在可选里的拒
    int nCand = -1;   // 20261015 ZJH 一个整数参数候选
    QString strCandType;
    for (int i = 0; i < pPage->model().vecCands.size(); ++i) {
        const ExposeCand& c = pPage->model().vecCands[i];
        if (nCand >= 0 || c.eKind != qv::ExposeKind::Param) continue;
        const qv::FlowNode* pN = pRig->live().node(c.strNode);
        if (!pN) continue;
        const QVector<qv::ExposeType> vt = qv::exposeTypesFor(c.eKind, pN->strType, c.strRef, pRig->registry, nullptr);
        if (vt.size() == 2) { nCand = i; strCandType = pN->strType; }
    }
    expect(nCand >= 0, "an integer parameter candidate");
    if (nCand < 0) return 1;
    const ExposeCand cand = pPage->model().vecCands[nCand];
    expect(pPage->addCand(nCand), "expose the integer parameter");
    pump(100);
    int nRow = -1;   // 20261015 ZJH 它在参数表里的行
    for (int i = 0; i < pPage->model().vecParams.size(); ++i) {
        if (pPage->model().vecParams[i].strRef == cand.strRef && pPage->model().vecParams[i].strNode == cand.strNode) nRow = i;
    }
    expect(nRow >= 0 && pPage->cellText(true, nRow, ExposePage::ColType) == QStringLiteral("DINT"), "integer parameter defaults to DINT");
    expect(pPage->cellEditable(true, nRow, ExposePage::ColType), "type cell offers a choice");
    expect(pPage->editType(true, nRow, QStringLiteral("INT")), "choose INT");
    pump(100);
    bool bInt = false;   // 20261015 ZJH 方案里成了 INT
    for (const qv::ExposeItem& it : qv::readNodeExposes(*pRig->live().node(cand.strNode))) bInt = bInt || (it.strRef == cand.strRef && it.eType == qv::ExposeType::Int);
    expect(bInt, "type changed in the solution");
    nRow = pPage->rowOf(true, pPage->model().vecParams.value(nRow).strName);
    expect(pPage->editType(true, nRow, QStringLiteral("REAL")) && pPage->hintText().contains(QStringLiteral("只能是")), "a type outside the choices is refused", pPage->hintText());
    // 20261015 ZJH ④b 改类型时原位号在新类型里被占：换成新类型的最小空位（N18）。再开放一个整数参数（DINT#0），它改 INT 时 INT#0 已被上一个占了
    {
        int nCand2 = -1;   // 20261015 ZJH 另一个整数参数候选
        for (int i = 0; i < pPage->model().vecCands.size(); ++i) {
            const ExposeCand& c = pPage->model().vecCands[i];
            if (nCand2 >= 0 || c.eKind != qv::ExposeKind::Param || (c.strNode == cand.strNode && c.strRef == cand.strRef)) continue;
            const qv::FlowNode* pN = pRig->live().node(c.strNode);
            if (pN && qv::exposeTypesFor(c.eKind, pN->strType, c.strRef, pRig->registry, nullptr).size() == 2) nCand2 = i;
        }
        expect(nCand2 >= 0, "a second integer parameter candidate");
        if (nCand2 >= 0) {
            const ExposeCand cand2 = pPage->model().vecCands[nCand2];
            expect(pPage->addCand(nCand2), "expose the second integer parameter");
            pump(100);
            int nRow2 = -1;   // 20261015 ZJH 它的行
            for (int i = 0; i < pPage->model().vecParams.size(); ++i) {
                if (pPage->model().vecParams[i].strRef == cand2.strRef && pPage->model().vecParams[i].strNode == cand2.strNode) nRow2 = i;
            }
            expect(nRow2 >= 0 && pPage->cellText(true, nRow2, ExposePage::ColType) == QStringLiteral("DINT") && pPage->cellText(true, nRow2, ExposePage::ColSlot) == QStringLiteral("0"),
                   "second integer parameter is DINT slot 0");
            expect(pPage->editType(true, nRow2, QStringLiteral("INT")), "change the second one to INT");
            pump(100);
            int nSlot2 = -1;   // 20261015 ZJH 方案里它的位号
            for (const qv::ExposeItem& it : qv::readNodeExposes(*pRig->live().node(cand2.strNode))) if (it.strRef == cand2.strRef) nSlot2 = it.nSlot;
            expect(nSlot2 == 1, "taken INT slot moved to the next free one", QString::number(nSlot2));
            nRow2 = -1;
            for (int i = 0; i < pPage->model().vecParams.size(); ++i) {
                if (pPage->model().vecParams[i].strRef == cand2.strRef && pPage->model().vecParams[i].strNode == cand2.strNode) nRow2 = i;
            }
            expect(nRow2 >= 0 && pPage->removeRowAt(true, nRow2), "remove the second one again");
            pump(100);
        }
        nRow = -1;   // 20261015 ZJH 第一项的行（表重排过）
        for (int i = 0; i < pPage->model().vecParams.size(); ++i) {
            if (pPage->model().vecParams[i].strRef == cand.strRef && pPage->model().vecParams[i].strNode == cand.strNode) nRow = i;
        }
    }
    // 20261015 ZJH ⑤ 页面删除（B-I6）：删掉这一项参数
    expect(pPage->removeRowAt(true, nRow), "remove from the page");
    pump(100);
    expect(pPage->model().vecParams.isEmpty(), "parameter row gone");
    // 20261015 ZJH ⑥ 格里改名（真实路径）：改成新名收；改成 S2 已有的名字拒、格子改回（B-I6）
    pEd->focusNode(strSt, QStringLiteral("卡尺"));
    pump(50);
    expect(pWs->exposeTab(QStringLiteral("value"), false), "expose the caliper value");
    pump(100);
    int nV = -1;   // 20261015 ZJH 它在结果表里的行
    for (int i = 0; i < pPage->model().vecResults.size(); ++i) if (pPage->model().vecResults[i].strNode == QStringLiteral("卡尺")) nV = i;
    expect(nV >= 0 && pPage->typeIntoCell(false, nV, ExposePage::ColName, QStringLiteral("量测X")), "type a new name into the cell");
    pump(100);
    nV = pPage->rowOf(false, QStringLiteral("量测X"));
    expect(nV >= 0, "renamed through the real cell path");
    expect(pPage->typeIntoCell(false, nV, ExposePage::ColName, QStringLiteral("S2值")), "type a taken name into the cell");
    pump(100);
    nV = pPage->rowOf(false, QStringLiteral("量测X"));
    expect(nV >= 0 && pPage->cellText(false, nV, ExposePage::ColName) == QStringLiteral("量测X"), "taken name refused, cell restored",
           nV >= 0 ? pPage->cellText(false, nV, ExposePage::ColName) : QStringLiteral("<row gone>"));
    // 20261015 ZJH ⑦ 非法输入提示（V49）
    expect(pPage->editSlot(false, nV, QStringLiteral("-1")) && pPage->hintText().contains(QStringLiteral("位号要填")), "negative slot hinted", pPage->hintText());
    expect(pPage->editSlot(false, nV, QStringLiteral("256")) && pPage->hintText().contains(QStringLiteral("位号要填")), "slot above 255 hinted", pPage->hintText());
    expect(pPage->editName(false, nV, QStringLiteral("   ")) && pPage->hintText().contains(QStringLiteral("名字不能为空")), "blank name hinted", pPage->hintText());
    // 20261015 ZJH ⑧ 窗口不因开放项变宽（B-I6）
    expect(pView->minimumSizeHint().width() <= nMinW0, "tool flow panel minimum width unchanged", QString::number(nMinW0) + QStringLiteral(" -> ") + QString::number(pView->minimumSizeHint().width()));
    // 20261015 ZJH ⑨ 页面露出来时按方案重出（N24 / A-I2）：开放卡尺一个数值参数，绕过编辑器直接改方案里的值，页面露出来那一刻跟上
    {
        pEd->focusNode(strSt, QStringLiteral("卡尺"));
        pump(50);
        QString strKey;   // 20261015 ZJH 卡尺第一个数值页签
        double dVal = 0.0;
        for (const WsParamTab& t : pWs->model().vecParams) if (t.eKind == WsTabKind::Number && strKey.isEmpty()) { strKey = t.tabId(); dVal = t.dValue; }
        expect(!strKey.isEmpty() && pWs->exposeTab(strKey, true), "expose a caliper number");
        pump(100);
        QStringList lstFix;   // 20261015 ZJH 钳位回显（不关心）
        expect(pRig->sol.setParam(strSt, QStringLiteral("卡尺"), strKey, dVal + 2.0, pRig->registry, &strWhy, &lstFix), "change it behind the editor's back", strWhy);
        pPage->setParent(nullptr);   // 20261015 ZJH 做成顶层窗口才收得到显示事件（离屏）
        pPage->show();
        pump(100);
        const double dNow = pRig->live().node(QStringLiteral("卡尺"))->params.value(strKey).toDouble();   // 20261015 ZJH 方案里此刻的值
        int nP = -1;
        for (int i = 0; i < pPage->model().vecParams.size(); ++i) if (pPage->model().vecParams[i].strNode == QStringLiteral("卡尺")) nP = i;
        expect(nP >= 0 && pPage->model().vecParams[nP].strValue == QString::number(dNow, 'g', 6), "page refreshes when shown",
               nP >= 0 ? pPage->model().vecParams[nP].strValue : QStringLiteral("<no row>"));
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261024 ZJH P2-a5：一个参数页签框里的小标（没有 = 空串；有 = 「scope 属性|文字|有没有悬停」）
QString scopeTagOf(ToolWorkspace* pWs, const QString& strTabId) {
    // 20261024 ZJH 重建时旧页签只是藏起来等 deleteLater（clearRow）：同名的新旧两个都在，取没藏起来的那个
    QWidget* pBox = nullptr;   // 20261024 ZJH 页签框（对象名 param:<标识>）
    for (QWidget* w : pWs->findChildren<QWidget*>(QStringLiteral("param:") + strTabId)) {
        if (w->isVisibleTo(pWs)) pBox = w;
    }
    if (!pBox) return QStringLiteral("<no tab>");
    const QList<QLabel*> lst = pBox->findChildren<QLabel*>(QStringLiteral("wsScopeTag"));
    if (lst.isEmpty()) return QString();
    const QLabel* pTag = lst.first();
    return pTag->property("scope").toString() + QLatin1Char('|') + pTag->text() + QLatin1Char('|') + (pTag->toolTip().isEmpty() ? QStringLiteral("no-tip") : QStringLiteral("tip"));
}

// 20261024 ZJH P2-a5：工作区里此刻露着的小标个数（藏着等删的旧页签不算）
int visibleScopeTags(ToolWorkspace* pWs) {
    int n = 0;   // 20261024 ZJH 个数
    for (QLabel* pTag : pWs->findChildren<QLabel*>(QStringLiteral("wsScopeTag"))) n += pTag->isVisibleTo(pWs) ? 1 : 0;
    return n;
}

// 20261024 ZJH P2-a5（设计 §1 a5，原型 v13）：参数页签的「方案 / 配方」小标——配方方案上连线标方案、数值标配方；老的单文件方案不标
int scenarioScopeTags(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261024 ZJH 故意不释放（_Exit 收尾）
    // 20261024 ZJH 当成「流程 + 配方」合成出来的方案（extra 里有 flow）
    expect(pRig->setUp(strRoot, [](qv::Solution& sol) { sol.extra.insert(QStringLiteral("flow"), QStringLiteral("线A")); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    expect(pWs != nullptr, "editor owns a workspace");
    if (!pWs) return 1;
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    expect(scopeTagOf(pWs, QStringLiteral("imageFrom")) == QStringLiteral("solution|方案|tip"), "input image tab is tagged solution", scopeTagOf(pWs, QStringLiteral("imageFrom")));
    QString strNumKey;   // 20261024 ZJH 卡尺第一个数值页签
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.eKind == WsTabKind::Number && strNumKey.isEmpty()) strNumKey = t.strKey;
    }
    expect(!strNumKey.isEmpty(), "caliper has a number tab");
    expect(scopeTagOf(pWs, strNumKey) == QStringLiteral("recipe|配方|tip"), "number tab is tagged recipe", scopeTagOf(pWs, strNumKey));
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(50);
    expect(scopeTagOf(pWs, QStringLiteral("useNodes")).startsWith(QStringLiteral("solution|")), "judge's node list is tagged solution", scopeTagOf(pWs, QStringLiteral("useNodes")));    // 20261024 ZJH 老的单文件方案（extra 里没有 flow）：不分层，一个小标都没有
    pRig->sol.extra.remove(QStringLiteral("flow"));
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    expect(scopeTagOf(pWs, QStringLiteral("imageFrom")).isEmpty(), "single-file solution: no tag on the input image", scopeTagOf(pWs, QStringLiteral("imageFrom")));
    expect(visibleScopeTags(pWs) == 0, "single-file solution: no tags at all", QString::number(visibleScopeTags(pWs)));    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261011 ZJH 父进程一侧
// ============================================================================

// 20261026 ZJH P2-c3 场景 sourcecams（设计 2026-10-26-quartz-p2c-multicam-design「c3」）：工具流程面板「图像源」页就地改相机——
// 两台假相机的工位：页上每台一行曝光 / 增益（按假相机此刻的值，不是方案值；只读参数灰着）；改曝光停手 0.3 s 交 → 假相机收到、方案写进、
// 一步撤销（撤销下发相机原来那个值、方案放回原样）、连改合一步；生产态灰着；相机拒收：方案不动、控件退回、页脚说原因；
// 设备窗口那边改了（方案变了）页上跟上；给图像源选相机写节点参数（撤销后下拉回位）；新插的图像源出现；像素当量与「去标定…」；没权限灰着
int scenarioSourceCams(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261026 ZJH 故意不释放（_Exit 收尾）
    const bool bUp = pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261026 ZJH 改成两台相机、加第二个图像源
        st.lstCameras = {QStringLiteral("CamA"), QStringLiteral("CamB")};
        qv::FlowNode nB = mk(QStringLiteral("图像源B"), QStringLiteral("ImageSource"));   // 20261026 ZJH 读 CamB 的图像源
        nB.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
        st.flow.nodes << nB;
        QJsonObject feat;   // 20261026 ZJH 方案里的相机参数（数）
        feat.insert(QStringLiteral("ExposureTime"), 8000);
        feat.insert(QStringLiteral("Gain"), 2);
        QJsonObject cam;    // 20261026 ZJH 一台假相机
        cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
        cam.insert(QStringLiteral("features"), feat);
        sol.cameras.insert(QStringLiteral("CamA"), cam);
        sol.cameras.insert(QStringLiteral("CamB"), cam);
    });
    expect(bUp, "rig set up");
    if (!bUp) return 1;
    FlowEditController* pEd = pRig->pEditor.get();   // 20261026 ZJH 被测编辑器
    // 20261026 ZJH 假相机：值表（CamB 曝光此刻 8100、方案 8000）、拒收的值、下发记录
    auto* pCamVals = new QHash<QString, QString>{{QStringLiteral("CamA/ExposureTime"), QStringLiteral("8000")}, {QStringLiteral("CamA/Gain"), QStringLiteral("2")},
                                                {QStringLiteral("CamB/ExposureTime"), QStringLiteral("8100")}, {QStringLiteral("CamB/Gain"), QStringLiteral("2")}};
    auto* pLog = new QStringList();       // 20261026 ZJH 下发记录「相机/键=值」
    auto* pCalibAsked = new QString();    // 20261026 ZJH 「去标定…」带出的工位
    auto* pCalibCamAsked = new QString(QStringLiteral("(未点)"));   // 20261111 ZJH P4：「去标定…」带出的相机（卡上指着哪台就是哪台）
    SourceCameraHooks hooks;              // 20261026 ZJH 页上的钩子（同组合根那一份的形状）
    hooks.fnFeatureInfo = [pCamVals](const QString& strCam, const QString& strKey, qv::FeatureInfo* pOut, QString*) {
        const QString k = strCam + QLatin1Char('/') + strKey;   // 20261026 ZJH 值表的键
        if (!pCamVals->contains(k)) return false;               // 20261026 ZJH 不认这个参数
        pOut->strType = QStringLiteral("float");
        pOut->strValue = pCamVals->value(k);                     // 20261026 ZJH 相机此刻
        pOut->bHasRange = true;   // 20261026 ZJH 曝光 10..1e6 µs、增益 0..48 dB（同海康常见范围）
        pOut->dMin = strKey == QStringLiteral("Gain") ? 0.0 : 10.0;
        pOut->dMax = strKey == QStringLiteral("Gain") ? 48.0 : 1000000.0;
        pOut->strAccess = k == QStringLiteral("CamB/Gain") ? QStringLiteral("ro") : QStringLiteral("rw");   // 20261026 ZJH CamB 增益此刻只读（自动增益开着）
        return true;
    };
    hooks.fnApplyLive = [pCamVals, pLog](const QString& strCam, const QString& strKey, const QString& strValue, QString* pErr) {
        if (strValue.startsWith(QStringLiteral("7777"))) {   // 20261026 ZJH 这个值假相机不收
            if (pErr) *pErr = QStringLiteral("out of range");
            return false;
        }
        pCamVals->insert(strCam + QLatin1Char('/') + strKey, strValue);         // 20261026 ZJH 相机收下
        *pLog << strCam + QLatin1Char('/') + strKey + QLatin1Char('=') + strValue;   // 20261026 ZJH 记一笔
        return true;
    };
    // 20261111 ZJH P4（每台相机各自一份标定）：CamA 标过（0.02 mm/px + 状态说明），CamB 没标
    hooks.fnMmPerPixel = [](const QString&, const QString& strCam) { return strCam == QStringLiteral("CamB") ? 0.0 : 0.02; };   // 20261026 ZJH 工位标定 0.02 mm/px
    auto* pCamBNote = new QString();   // 20261111 ZJH 评审 T5：CamB 的状态说明（后面改成「映射要重做」的原因）
    hooks.fnCalibNote = [pCamBNote](const QString&, const QString& strCam) {   // 20261111 ZJH 两层共存：状态说明（CamA 固定一句，CamB 由用例改）
        return strCam == QStringLiteral("CamB") ? *pCamBNote : QStringLiteral("映射是在没有内参时做的，没有和内参叠用；把映射重做一次就能叠用");
    };
    hooks.fnOpenCalib = [pCalibAsked, pCalibCamAsked](const QString& strSt, const QString& strCam) { *pCalibAsked = strSt; *pCalibCamAsked = strCam; };   // 20261026 ZJH 记下去标定的工位（20261111 ZJH P4：与相机）
    pEd->setSourceCameraHooks(hooks);
    auto* pSession = new UndoSession(pRig->sol);   // 20261026 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    SourceCameraPanel* pPanel = pEd->sourceCameraPanel();
    expect(pPanel != nullptr, "source camera panel");
    if (!pPanel) return 1;
    const auto fnSpin = [pPanel](const QString& strName) { return pPanel->findChild<QDoubleSpinBox*>(strName); };   // 20261026 ZJH 按名字找数值框（每次重找：页面会重摆）
    const auto fnPlan = [pRig](const QString& strCam, const QString& strKey) {   // 20261026 ZJH 方案里的值
        return pRig->sol.cameras.value(strCam).toObject().value(QStringLiteral("features")).toObject().value(strKey);
    };
    QString strWhy;   // 20261026 ZJH 撤 / 重做的原因
    // 20261104 ZJH P3a：工作区按检测排法摆（宿主接管时的样子：右栏有「图像源读」那一行）；选中图像源B——卡片上的「相机」先指着它读的 CamB
    pEd->toolWorkspace()->setFieldLayout(true);
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源B"));
    pump(100);
    auto* pCamCombo = pPanel->findChild<QComboBox*>(QStringLiteral("srcCamera"));   // 20261104 ZJH 「相机」卡的下拉
    expect(pCamCombo != nullptr && pCamCombo->count() == 2 && pCamCombo->findData(QStringLiteral("CamA")) >= 0 && pCamCombo->findData(QStringLiteral("CamB")) >= 0
               && pPanel->chosenCamera() == QStringLiteral("CamB") && pCamCombo->currentData().toString() == QStringLiteral("CamB"),
           "P3a: the camera card lists both station cameras and points at the camera the selected source reads", pPanel->chosenCamera());
    // 20261026 ZJH ① 指着的那台：值按相机此刻（不是方案值）；只读参数灰着（20261104 ZJH P3a：一次只摆一台的曝光 / 增益，下拉换台）
    QDoubleSpinBox* pExpB = fnSpin(QStringLiteral("srcExposure:CamB"));
    expect(pExpB != nullptr && fnSpin(QStringLiteral("srcExposure:CamA")) == nullptr && fnSpin(QStringLiteral("srcGain:CamB")) != nullptr, "P3a: exposure / gain of the chosen camera only");
    if (!pExpB) return 1;
    expect(std::abs(pExpB->value() - 8100.0) < 1e-6 && pExpB->isEnabled(), "exposure shows the camera value (not the solution's)", QString::number(pExpB->value()));
    QDoubleSpinBox* pGainB = fnSpin(QStringLiteral("srcGain:CamB"));
    expect(pGainB != nullptr && !pGainB->isEnabled(), "a read-only camera parameter is greyed");
    auto* pSliderGainB = pPanel->findChild<QSlider*>(QStringLiteral("srcGainSlider:CamB"));    // 20261104 ZJH P3a：增益滑条跟数值框一样灰
    auto* pSliderExpB = pPanel->findChild<QSlider*>(QStringLiteral("srcExposureSlider:CamB"));  // 20261104 ZJH P3a：曝光滑条
    expect(pSliderGainB != nullptr && !pSliderGainB->isEnabled() && pSliderExpB != nullptr && pSliderExpB->isEnabled(), "P3a: sliders follow the spins (read-only greyed)");
    // 20261104 ZJH P3a：下拉换到 CamA——摆 CamA 的；再换回 CamB；不认的相机拒
    expect(pPanel->chooseCamera(QStringLiteral("CamA")) && fnSpin(QStringLiteral("srcExposure:CamA")) != nullptr && fnSpin(QStringLiteral("srcExposure:CamB")) == nullptr
               && fnSpin(QStringLiteral("srcGain:CamA")) != nullptr && fnSpin(QStringLiteral("srcGain:CamA"))->isEnabled(),
           "P3a: switching the camera card shows CamA's exposure and gain");
    expect(pPanel->chooseCamera(QStringLiteral("CamB")) && !pPanel->chooseCamera(QStringLiteral("CamX")), "P3a: back to CamB; an unknown camera is refused");
    pExpB = fnSpin(QStringLiteral("srcExposure:CamB"));   // 20261104 ZJH 换台重摆过：重找
    if (!pExpB) return 1;
    // 20261026 ZJH P2-c2：工具流程框上第二行写读哪台相机（图像源、顺着输入图往下的工具）
    ToolFlowView* pFlowView = pEd->toolFlowView();
    expect(pFlowView != nullptr && pFlowView->cameraNote(QStringLiteral("图像源B")) == QStringLiteral("读 CamB")
               && pFlowView->cameraNote(QStringLiteral("图像源")) == QStringLiteral("读 CamA") && pFlowView->cameraNote(QStringLiteral("卡尺")) == QStringLiteral("读 CamA"),
           "tool subtitles name the camera", pFlowView ? pFlowView->cameraNote(QStringLiteral("卡尺")) : QString());   // 20261026 ZJH 评审：断言用相等（contains 会吞 CamAB）
    expect(pFlowView != nullptr && pFlowView->cameraNote(QStringLiteral("判定")).isEmpty(), "a judge has no camera note");
    // 20261026 ZJH ② 改 CamB 曝光：停手之前不下发；停手后相机收到、方案写进、一步
    const int nIdx0 = pSession->stack()->index();
    // 20261104 ZJH P3a：先拖一下滑条（对数刻度：相机给的 10..1e6 µs）——数值框跟着变、记成停手中的；再落到 5000（同一停手，合成一次下发）
    pSliderExpB = pPanel->findChild<QSlider*>(QStringLiteral("srcExposureSlider:CamB"));
    if (pSliderExpB) pSliderExpB->setValue(pSliderExpB->value() + 50);
    expect(pSliderExpB != nullptr && std::abs(pExpB->value() - 8100.0) > 1.0 && pPanel->hasPending() && pLog->isEmpty(),
           "P3a: dragging the slider moves the spin and waits for the pause", QString::number(pExpB->value()));
    pExpB->setValue(5000.0);
    pump(100);
    expect(pLog->isEmpty() && pPanel->hasPending(), "not sent before the 0.3 s pause", pLog->join(QLatin1Char(' ')));
    pump(400);
    expect(pCamVals->value(QStringLiteral("CamB/ExposureTime")) == QStringLiteral("5000"), "camera got the exposure", pLog->join(QLatin1Char(' ')));
    expect(fnPlan(QStringLiteral("CamB"), QStringLiteral("ExposureTime")).toVariant().toString() == QStringLiteral("5000"), "solution got the exposure");
    expect(pSession->stack()->index() == nIdx0 + 1 && pSession->undoText().contains(QStringLiteral("曝光")), "one undo step", pSession->undoText());
    expect(pPanel->statusText().contains(QStringLiteral("5000")), "status says it took", pPanel->statusText());
    expect(fnSpin(QStringLiteral("srcExposure:CamB")) == pExpB, "own write does not rebuild the page (arrow repeat keeps going)");
    // 20261026 ZJH 连着再改一下（1 s 内）：合成一步
    pExpB->setValue(5500.0);
    pump(450);
    expect(pSession->stack()->index() == nIdx0 + 1, "a quick second change merges into the step");
    // 20261026 ZJH ③ 撤销：相机原来那个值（8100）下发、方案放回原样（数 8000）；页面跟上
    expect(pSession->undo(&strWhy), "undo", strWhy);
    pump(150);
    expect(pCamVals->value(QStringLiteral("CamB/ExposureTime")) == QStringLiteral("8100"), "undo sent the camera's own old value", pLog->join(QLatin1Char(' ')));
    const QJsonValue jvBack = fnPlan(QStringLiteral("CamB"), QStringLiteral("ExposureTime"));
    expect(jvBack.isDouble() && jvBack.toDouble() == 8000.0, "undo put the solution value back as it was");
    QDoubleSpinBox* pExpB2 = fnSpin(QStringLiteral("srcExposure:CamB"));
    expect(pExpB2 != nullptr && std::abs(pExpB2->value() - 8100.0) < 1e-6, "the page follows the undo", pExpB2 ? QString::number(pExpB2->value()) : QString());
    expect(pSession->redo(&strWhy), "redo", strWhy);
    pump(150);
    expect(pCamVals->value(QStringLiteral("CamB/ExposureTime")) == QStringLiteral("5500"), "redo sent the new value", pLog->join(QLatin1Char(' ')));
    // 20261026 ZJH ④ 生产态：灰着（生产态的改动不进撤销、编辑区也不在屏上）
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    QDoubleSpinBox* pGainA = fnSpin(QStringLiteral("srcExposure:CamB"));   // 20261104 ZJH P3a：卡片此刻指着 CamB（平时可写的那一格）
    expect(pGainA != nullptr && !pGainA->isEnabled(), "run mode: greyed");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(1100);   // 20261026 ZJH 过了合并窗口
    // 20261026 ZJH ⑤ 相机拒收：方案不动、不登记、页脚说原因、控件退回此刻的值（20261104 ZJH P3a：先把「相机」卡换到 CamA）
    pPanel->chooseCamera(QStringLiteral("CamA"));
    QDoubleSpinBox* pExpA = fnSpin(QStringLiteral("srcExposure:CamA"));
    const int nIdx2 = pSession->stack()->index();
    if (pExpA) pExpA->setValue(7777.0);
    pump(500);
    expect(fnPlan(QStringLiteral("CamA"), QStringLiteral("ExposureTime")).toDouble() == 8000.0, "rejected: solution unchanged");
    expect(pSession->stack()->index() == nIdx2, "rejected: nothing recorded");
    expect(pPanel->statusText().contains(QStringLiteral("out of range")), "rejected: the status says why", pPanel->statusText());
    QDoubleSpinBox* pExpA2 = fnSpin(QStringLiteral("srcExposure:CamA"));
    expect(pExpA2 != nullptr && std::abs(pExpA2->value() - 8000.0) < 1e-6, "rejected: the spin goes back", pExpA2 ? QString::number(pExpA2->value()) : QString());
    // 20261026 ZJH 停手 0.3 s 之内就按撤销：撤之前先把这一下交掉、登记上——撤的就是它（相机回到 8000）
    if (pExpA2) pExpA2->setValue(6100.0);
    expect(pSession->undo(&strWhy), "undo right after an edit still pending", strWhy);
    pump(500);
    expect(pCamVals->value(QStringLiteral("CamA/ExposureTime")) == QStringLiteral("8000") && !pPanel->hasPending(), "undo took the pending edit back",
           pLog->join(QLatin1Char(' ')));
    // 20261026 ZJH ⑥ 设备窗口那边改了（相机与方案都变了）：编辑器经 refreshParams 跟上
    pCamVals->insert(QStringLiteral("CamA/ExposureTime"), QStringLiteral("9100"));
    expect(pRig->sol.setCameraFeature(QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("9100"), &strWhy), "outside write", strWhy);
    pEd->refreshParams();
    pump(100);
    QDoubleSpinBox* pExpA3 = fnSpin(QStringLiteral("srcExposure:CamA"));
    expect(pExpA3 != nullptr && std::abs(pExpA3->value() - 9100.0) < 1e-6, "the page follows a change made elsewhere", pExpA3 ? QString::number(pExpA3->value()) : QString());
    // 20261026 ZJH ⑦ 给第一个图像源选 CamB：写节点参数、可撤销，撤销后下拉回位
    // 20261104 ZJH P3a：「读哪台」挪进整页右栏的参数行「图像源读」（选中那个图像源时露）
    SideParamPanel* pSide = pEd->sideParamPanel();
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));
    pump(100);
    auto* pCombo = pSide ? qobject_cast<QComboBox*>(pSide->rowEditor(QStringLiteral("camera"))) : nullptr;
    expect(pCombo != nullptr && pCombo->currentIndex() == 0 && pSide->rowNameText(QStringLiteral("camera")) == QStringLiteral("图像源读"),
           "image source camera row in the side panel (first = empty)", pSide ? pSide->rowKeys().join(QLatin1Char(',')) : QString());
    if (pSide) pSide->editRow(QStringLiteral("camera"), QStringLiteral("CamB"));
    pump(150);
    expect(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("camera")) == QStringLiteral("CamB"), "the image source now reads CamB",
           pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("camera")));
    expect(pEd->toolFlowView()->cameraNote(QStringLiteral("卡尺")) == QStringLiteral("读 CamB"), "the caliper subtitle follows the image source",
           pEd->toolFlowView()->cameraNote(QStringLiteral("卡尺")));
    expect(pSession->undo(&strWhy), "undo the camera choice", strWhy);
    pump(150);
    expect(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("camera")).isEmpty(), "undo: back to the first camera",
           pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("camera")));
    auto* pCombo2 = pSide ? qobject_cast<QComboBox*>(pSide->rowEditor(QStringLiteral("camera"))) : nullptr;   // 20261104 ZJH P3a：右栏那一行（可能重建过：重取）
    expect(pCombo2 != nullptr && pCombo2->currentIndex() == 0, "undo: the combo is back on the first camera");
    expect(pEd->toolFlowView()->cameraNote(QStringLiteral("卡尺")) == QStringLiteral("读 CamA"), "undo: the caliper subtitle is back on CamA",
           pEd->toolFlowView()->cameraNote(QStringLiteral("卡尺")));   // 20261026 ZJH P2-c2 评审：撤销后字幕回位
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源B"));   // 20261104 ZJH P3a：选第二个图像源，右栏那一行换成它的
    pump(100);
    auto* pComboB = pSide ? qobject_cast<QComboBox*>(pSide->rowEditor(QStringLiteral("camera"))) : nullptr;
    expect(pComboB != nullptr && pComboB->currentText() == QStringLiteral("CamB"), "the second image source shows CamB", pComboB ? pComboB->currentText() : QString());
    // 20261026 ZJH ⑧ 新插一个图像源：选中它时右栏「图像源读」跟上（20261104 ZJH P3a：插入后选中的就是它）
    const QString strNewSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源C"), QString(), &strWhy);
    pump(200);
    expect(!strNewSrc.isEmpty() && pEd->currentNode() == strNewSrc && pSide && pSide->rowKeys().contains(QStringLiteral("camera")), "a new image source appears on the page",
           strWhy + QStringLiteral(" | ") + (pSide ? pSide->rowKeys().join(QLatin1Char(',')) : QString()));
    // 20261026 ZJH P2-c2：新插一把卡尺接在图像源B 下面（不动图像源，页面不重摆）——工作区刷新那一路给它写上 CamB
    const QString strNewCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺B"), QStringLiteral("图像源B"), &strWhy);
    pump(200);
    expect(!strNewCal.isEmpty() && pEd->toolFlowView()->cameraNote(strNewCal) == QStringLiteral("读 CamB"), "a new caliper under the second image source reads CamB",
           strNewCal.isEmpty() ? strWhy : pEd->toolFlowView()->cameraNote(strNewCal));
    // 20261026 ZJH ⑨ 像素当量与「去标定…」
    auto* pPx = pPanel->findChild<QLabel*>(QStringLiteral("srcPixelSize"));
    expect(pPx != nullptr && pPx->text().contains(QStringLiteral("0.02")), "pixel size from the station calibration", pPx ? pPx->text() : QString());
    expect(pPx != nullptr && pPx->text().contains(QStringLiteral("没有和内参叠用")), "the calibration status note is shown under the pixel size", pPx ? pPx->text() : QString());   // 20261111 ZJH 两层共存
    auto* pCalib = pPanel->findChild<QPushButton*>(QStringLiteral("srcCalib"));
    expect(pCalib != nullptr && pCalib->isEnabled(), "calibrate button");
    if (pCalib) pCalib->click();
    pump(50);
    expect(*pCalibAsked == QString::fromLatin1(kSt), "calibrate asks for this station", *pCalibAsked);
    // 20261111 ZJH P4：多相机工位——「像素当量」卡按卡上指着的那台相机说；去标定带这台相机
    expect(pPanel->chosenCamera() == QStringLiteral("CamA") && *pCalibCamAsked == QStringLiteral("CamA"), "P4: the card points at CamA and the calibrate click carries CamA", *pCalibCamAsked);
    expect(pPanel->chooseCamera(QStringLiteral("CamB")), "P4: switch the camera card to CamB");
    pump(100);
    auto* pPxB = pPanel->findChild<QLabel*>(QStringLiteral("srcPixelSize"));
    expect(pPxB != nullptr && pPxB->text().contains(QStringLiteral("这一路（相机 CamB）没标定")) && !pPxB->text().contains(QStringLiteral("0.02")),
           "P4: CamB's card says this route has no calibration and does not borrow CamA's 0.02", pPxB ? pPxB->text() : QString());
    expect(pPxB != nullptr && !pPxB->text().contains(QStringLiteral("没有和内参叠用")), "P4: CamA's status note is not shown on CamB's card", pPxB ? pPxB->text() : QString());
    auto* pCalibB = pPanel->findChild<QPushButton*>(QStringLiteral("srcCalib"));
    if (pCalibB) pCalibB->click();
    pump(50);
    expect(*pCalibCamAsked == QStringLiteral("CamB"), "P4: the calibrate click on CamB's card carries CamB", *pCalibCamAsked);
    expect(pPanel->chooseCamera(QStringLiteral("CamA")), "P4: back to CamA");
    pump(100);
    auto* pPxA2 = pPanel->findChild<QLabel*>(QStringLiteral("srcPixelSize"));
    expect(pPxA2 != nullptr && pPxA2->text().contains(QStringLiteral("0.02")) && pPxA2->text().contains(QStringLiteral("相机 CamA 的标定")), "P4: CamA's card shows its own calibration", pPxA2 ? pPxA2->text() : QString());
    // 20261111 ZJH P4：工具页的「未标定」提示按选中工具量的那台相机判（卡尺B 读 CamB、卡尺读 CamA = 主相机）
    {
        ToolWorkspace* pWsCam = pEd->toolWorkspace();   // 20261111 ZJH 工具面板
        expect(pWsCam != nullptr, "P4: workspace found");
        if (!pWsCam) return 1;
        pWsCam->resize(1100, 700);   // 20261111 ZJH 露面（提示在快速信息页里）
        pWsCam->show();
        pEd->focusNode(QString::fromLatin1(kSt), strNewCal);   // 20261111 ZJH 选中读 CamB 的卡尺B
        pump(150);
        expect(pWsCam->calibHintShown(), "P4: the CamB caliper shows 'uncalibrated' while CamB has no calibration");
        *pCalibCamAsked = QStringLiteral("(未点)");
        expect(pWsCam->clickCalib() && *pCalibCamAsked == QStringLiteral("CamB"), "P4: its calibrate button carries CamB", *pCalibCamAsked);
        // 20261111 ZJH 给 CamB 写上标定（同向导保存后宿主写方案那一步）：卡尺B 不再露，读 CamA 的卡尺仍露（主相机还没标）
        expect(pRig->sol.setStationCameraCalibration(QString::fromLatin1(kSt), QStringLiteral("CamB"), QStringLiteral("calib/S1.CamB.json"), &strWhy), "P4: CamB's calibration path written", strWhy);
        pEd->refreshParams();
        pump(150);
        expect(!pWsCam->calibHintShown(), "P4: once CamB is calibrated the CamB caliper no longer shows the hint");
        pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261111 ZJH 选中读 CamA 的卡尺
        pump(150);
        expect(pWsCam->calibHintShown(), "P4: the CamA caliper still shows it - CamB's calibration is not borrowed");
        *pCalibCamAsked = QStringLiteral("(未点)");
        expect(pWsCam->clickCalib() && *pCalibCamAsked == QStringLiteral("CamA"), "P4: its calibrate button carries CamA (the primary)", *pCalibCamAsked);
        // 20261111 ZJH 评审 T5：CamB 配了标定文件但读回 0 mm/px——没有说明 = 「文件没装载」；有说明（映射基于旧内参 / 内参层已清）= 「标定不可用」+ 原因，不说没装载
        SourceCameraPanel* pPanelT5 = pEd->sourceCameraPanel();
        expect(pPanelT5 != nullptr && pPanelT5->chooseCamera(QStringLiteral("CamB")), "T5: card on CamB");
        pump(100);
        auto* pPxT5 = pPanelT5 ? pPanelT5->findChild<QLabel*>(QStringLiteral("srcPixelSize")) : nullptr;
        expect(pPxT5 != nullptr && pPxT5->text().contains(QStringLiteral("没装载")), "T5: configured + 0 mm/px + no note -> 'file not loaded'", pPxT5 ? pPxT5->text() : QString());
        *pCamBNote = QStringLiteral("内参层没有了，这份映射是按它去畸变后做的，要重做");
        pEd->refreshParams();
        pump(150);
        pPanelT5 = pEd->sourceCameraPanel();
        expect(pPanelT5 != nullptr && pPanelT5->chooseCamera(QStringLiteral("CamB")), "T5: card on CamB again");
        pump(100);
        pPxT5 = pPanelT5 ? pPanelT5->findChild<QLabel*>(QStringLiteral("srcPixelSize")) : nullptr;
        expect(pPxT5 != nullptr && pPxT5->text().contains(QStringLiteral("标定不可用")) && pPxT5->text().contains(QStringLiteral("内参层没有了")) && !pPxT5->text().contains(QStringLiteral("没装载")),
               "T5: a stale / cleared-intrinsics calibration says 'unusable' with the reason, never 'not loaded'", pPxT5 ? pPxT5->text() : QString());
        pPanelT5->chooseCamera(QStringLiteral("CamA"));   // 20261111 ZJH 放回 CamA（后面的步骤按它）
        pump(100);
    }
    // 20261026 ZJH ⑩ 没权限：灰着（登录变了，下一次核签名时重摆）
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pEd->refreshParams();
    pump(100);
    QDoubleSpinBox* pExpOp = fnSpin(QStringLiteral("srcExposure:") + pPanel->chosenCamera());   // 20261104 ZJH P3a：卡片此刻指着的那台
    auto* pCalibOp = pPanel->findChild<QPushButton*>(QStringLiteral("srcCalib"));
    expect(pExpOp != nullptr && !pExpOp->isEnabled() && pCalibOp != nullptr && !pCalibOp->isEnabled(), "operator: greyed");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    // 20261026 ZJH P2-c2：工位改回一台相机（设备窗口工位表那一路：方案变了、经 refreshParams）——框上的「读哪台」收掉（页面重摆那一路）
    expect(pRig->sol.setStationCameras(QString::fromLatin1(kSt), {QStringLiteral("CamA")}, &strWhy), "back to one camera", strWhy);
    pEd->refreshParams();
    pump(100);
    expect(pEd->toolFlowView()->cameraNote(QStringLiteral("卡尺")).isEmpty(), "one camera: subtitles gone", pEd->toolFlowView()->cameraNote(QStringLiteral("卡尺")));
    if (g_nFails == 0) std::printf("PASS sourcecams\n");
    return g_nFails;
}

// 20261103 ZJH 场景 multicam（用户 11-03「我无法配置单工位 4 相机，你这个只能单工位单相机」）：单相机工位的图像源页——
// 「读哪台」单相机也列出（含方案里别的相机「加进本工位」与「新增一台相机…」）；「加一台相机」→ 工位相机表加「相机1」（相机段记成模拟相机）、
// 一步撤销 / 重做；工具库再加图像源：自成一支、自动读空着的那台；都在读了再加 → 工位加新相机、它读新的（两步撤销：先相机、再图像源）；
// 有图像源在读的相机「移除」灰着、点名；选方案里别的相机 → 加进本工位；没人读了的「移除」能点；选「新增一台相机…」→ 加一台、它读新的；生产态灰着
int scenarioMultiCam(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261103 ZJH 故意不释放（_Exit 收尾）
    const bool bUp = pRig->setUp(strRoot, [](qv::Solution& sol) {
        sol.stations[0].lstCameras = {QStringLiteral("CamA")};   // 20261103 ZJH 单相机工位
        QJsonObject cam;   // 20261103 ZJH 一台假相机
        cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
        sol.cameras.insert(QStringLiteral("CamA"), cam);
        sol.cameras.insert(QStringLiteral("CamZ"), cam);   // 20261103 ZJH 方案里有、工位没用
    });
    expect(bUp, "rig set up");
    if (!bUp) return 1;
    FlowEditController* pEd = pRig->pEditor.get();   // 20261103 ZJH 被测编辑器
    auto* pnCalls = new int(0);   // 20261103 ZJH 组合根钩子被调了几次（故意不释放）
    SourceCameraHooks hooks;      // 20261103 ZJH 只给改相机表那一个（同组合根：setStationCamerasOnLine；无头：不重装）
    hooks.fnSetStationCameras = [pRig, pnCalls](const QString& strSt, const QStringList& lstCams, const QString& strNode, const QString& strNodeCam, QString* pWhy) {
        ++*pnCalls;
        quartz::app::StationCameraEdit edit;
        edit.strStation = strSt;
        edit.lstCameras = lstCams;
        edit.strSourceNode = strNode;
        edit.strSourceCamera = strNodeCam;
        return quartz::app::setStationCamerasOnLine(&pRig->sol, edit, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    // 20261103 ZJH U5：改工位触发（同组合根：setStationTriggerOnLine；无头：不重装）
    hooks.fnSetStationTrigger = [pRig](const QString& strSt, qv::TriggerMode mode, QString* pWhy) {
        return quartz::app::setStationTriggerOnLine(&pRig->sol, strSt, mode, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    pEd->setSourceCameraHooks(hooks);
    auto* pSession = new UndoSession(pRig->sol);   // 20261103 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    SourceCameraPanel* pPanel = pEd->sourceCameraPanel();
    expect(pPanel != nullptr, "source camera panel");
    if (!pPanel) return 1;
    SideParamPanel* pSide = pEd->sideParamPanel();   // 20261104 ZJH P3a：「读哪台」在整页右栏的参数行「图像源读」
    expect(pSide != nullptr, "side param panel");
    if (!pSide) return 1;
    pEd->toolWorkspace()->setFieldLayout(true);      // 20261104 ZJH P3a：按检测排法摆（宿主接管时的样子：右栏才有那一行）
    pump(50);
    const auto fnCams = [pRig] { return pRig->sol.station(QString::fromLatin1(kSt))->lstCameras; };   // 20261103 ZJH 工位相机表
    // 20261104 ZJH P3a：某个图像源的「读哪台」下拉——先选中它（右栏跟着选中的工具），再取右栏那一行（每次重找：行会重建）
    const auto fnCombo = [pEd, pSide](const QString& strNode) {
        pEd->focusNode(QString::fromLatin1(kSt), strNode);
        pump(100);
        return qobject_cast<QComboBox*>(pSide->rowEditor(QStringLiteral("camera")));
    };
    // 20261104 ZJH P3a：右栏「图像源读」那一行此刻的取值（下拉的数据是第几项，取值看模型）
    const auto fnRowValues = [pSide] {
        for (const WsSideGroup& g : pSide->model().vecGroups) {
            for (const WsParamTab& t : g.vecRows) {
                if (t.strKey == QLatin1String("camera")) return t.lstEnumValues;
            }
        }
        return QStringList();
    };
    // 20261104 ZJH P3a：选右栏那一行的一项（同人选：activated）
    const auto fnPick = [pSide](const QString& strValue) { return pSide->editRow(QStringLiteral("camera"), strValue); };
    const auto fnButton = [pPanel](const QString& strName) { return pPanel->findChild<QPushButton*>(strName); };
    const auto fnSettle = [pEd] { pEd->refreshParams(); pump(150); };   // 20261103 ZJH 撤 / 重做后（组合根的重铺这里没有）页面跟上
    QString strWhy;
    // 20261103 ZJH ① 单相机：「读哪台」也列出，下拉里有 CamZ（加进本工位）与「新增一台相机…」；「加一台相机」能点
    QComboBox* pCombo = fnCombo(QStringLiteral("图像源"));
    expect(pCombo != nullptr && fnRowValues().contains(QStringLiteral("CamZ")) && fnRowValues().contains(SourceCameraPanel::newCameraTag()),
           "single camera: the combo is there with other cameras and a new one", fnRowValues().join(QLatin1Char(',')));
    QPushButton* pAdd = fnButton(QStringLiteral("srcCamAdd"));
    expect(pAdd != nullptr && pAdd->isEnabled(), "add camera button enabled", pAdd ? pAdd->toolTip() : QString());
    expect(fnButton(QStringLiteral("srcCamRemove:CamA")) == nullptr, "the first camera has no remove button");
    // 20261103 ZJH U5（11-02 裁定「图像源页签能换相机、改触发，与设备页写同一处、进栈」）：「触发」一行——连续 → 硬触发：方案改、一步撤销；撤销回连续、页跟上
    {
        // 20261104 ZJH P3a：「触发」改成三段按钮（原型）——只列连续 / 软触发 / 硬触发（评审 2：通信还没接上）；按下的是此刻的；不收键盘（评审 1）
        QWidget* pTrigCard = pPanel->card(QStringLiteral("trigger"));
        QList<QToolButton*> lstSegs = pTrigCard ? pTrigCard->findChildren<QToolButton*>() : QList<QToolButton*>();
        auto* pCont = pTrigCard ? pTrigCard->findChild<QToolButton*>(QStringLiteral("srcTrigger:") + QString::number(static_cast<int>(qv::TriggerMode::Continuous))) : nullptr;
        bool bNoFocus = !lstSegs.isEmpty();   // 20261104 ZJH 每一段都不收键盘
        for (QToolButton* pSeg : lstSegs) bNoFocus = bNoFocus && pSeg->focusPolicy() == Qt::NoFocus && pSeg->isEnabled();
        expect(lstSegs.size() == 3 && pCont != nullptr && pCont->isChecked() && bNoFocus
                   && pTrigCard->findChild<QToolButton*>(QStringLiteral("srcTrigger:") + QString::number(static_cast<int>(qv::TriggerMode::Comm))) == nullptr,
               "U5: the trigger card shows continuous among three choices, is editable and takes no keyboard focus", pPanel->cardTip(QStringLiteral("trigger")));
        const int nIdxT = pSession->stack()->index();   // 20261103 ZJH 改之前撤销栈在哪
        expect(pPanel->chooseTrigger(qv::TriggerMode::Hardware), "U5: click hardware");   // 20261104 ZJH 与用户点那一段同一条路
        pump(150);
        expect(pRig->sol.station(QString::fromLatin1(kSt))->trigger == qv::TriggerMode::Hardware && pSession->stack()->index() == nIdxT + 1
                   && pSession->undoText().contains(QStringLiteral("触发")),
               "U5: picking hardware writes the station trigger in one undo step", pSession->undoText());
        expect(pSession->undo(&strWhy), "U5: undo the trigger", strWhy);
        fnSettle();
        QWidget* pTrigCard2 = pPanel->card(QStringLiteral("trigger"));   // 20261103 ZJH 页重摆过：重找
        auto* pCont2 = pTrigCard2 ? pTrigCard2->findChild<QToolButton*>(QStringLiteral("srcTrigger:") + QString::number(static_cast<int>(qv::TriggerMode::Continuous))) : nullptr;
        expect(pRig->sol.station(QString::fromLatin1(kSt))->trigger == qv::TriggerMode::Continuous && pCont2 && pCont2->isChecked(),
               "U5: undo brings continuous back on the page");
    }
    pAdd = fnButton(QStringLiteral("srcCamAdd"));   // 20261103 ZJH 改触发重摆过页：前面取的那颗已删，重取
    // 20261103 ZJH ② 「加一台相机」：相机1 进表、相机段记成模拟相机、一步；页上多一行（曝光框、移除能点）
    const int nIdx0 = pSession->stack()->index();
    if (pAdd) pAdd->click();
    pump(150);
    expect(fnCams() == (QStringList{QStringLiteral("CamA"), QStringLiteral("相机1")}), "add: the station lists 相机1", fnCams().join(QLatin1Char(',')));
    expect(pRig->sol.cameras.value(QStringLiteral("相机1")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"), "add: recorded as a simulated camera");
    expect(pSession->stack()->index() == nIdx0 + 1 && pSession->undoText().contains(QStringLiteral("相机1")), "add: one undo step", pSession->undoText());
    // 20261104 ZJH P3a：「相机」卡指向刚加的那台（马上能调它的曝光）
    expect(pPanel->chosenCamera() == QStringLiteral("相机1") && pPanel->findChild<QDoubleSpinBox*>(QStringLiteral("srcExposure:相机1")) != nullptr, "add: the page has a row for it",
           pPanel->chosenCamera());
    QPushButton* pRm1 = fnButton(QStringLiteral("srcCamRemove:相机1"));
    expect(pRm1 != nullptr && pRm1->isEnabled(), "nobody reads 相机1: remove enabled");
    expect(pSession->undo(&strWhy), "undo add camera", strWhy);
    fnSettle();
    expect(fnCams() == QStringList{QStringLiteral("CamA")} && !pRig->sol.cameras.contains(QStringLiteral("相机1")), "undo: back to one camera, camera entry gone");
    expect(pSession->redo(&strWhy), "redo add camera", strWhy);
    fnSettle();
    expect(fnCams() == (QStringList{QStringLiteral("CamA"), QStringLiteral("相机1")}), "redo: 相机1 back");
    // 20261103 ZJH ③ 工具库再加一个图像源（选中卡尺时）：自成一支（不接在卡尺后面）、自动读空着的相机1
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    const QString strSrc2 = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QStringLiteral("卡尺"), &strWhy);
    pump(250);
    expect(!strSrc2.isEmpty(), "second image source inserted", strWhy);
    expect(pRig->liveParam(strSrc2, QStringLiteral("camera")) == QStringLiteral("相机1"), "it reads the free camera 相机1", pRig->liveParam(strSrc2, QStringLiteral("camera")));
    expect(pRig->live().node(strSrc2) != nullptr && pRig->live().predecessors(strSrc2).isEmpty(), "it stands alone (not chained after the caliper)");
    QPushButton* pRm1b = fnButton(QStringLiteral("srcCamRemove:相机1"));
    expect(pRm1b != nullptr && !pRm1b->isEnabled() && pRm1b->toolTip().contains(strSrc2), "相机1 is read: remove greyed and names the reader", pRm1b ? pRm1b->toolTip() : QString());
    // 20261103 ZJH ④ 再加一个：工位相机都在读 → 工位加相机2、它读相机2；两步（插入、接新相机）
    const int nIdx1 = pSession->stack()->index();
    const QString strSrc3 = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    pump(250);
    expect(!strSrc3.isEmpty() && fnCams() == (QStringList{QStringLiteral("CamA"), QStringLiteral("相机1"), QStringLiteral("相机2")}),
           "all cameras read: a third image source brings 相机2", fnCams().join(QLatin1Char(',')));
    expect(pRig->liveParam(strSrc3, QStringLiteral("camera")) == QStringLiteral("相机2"), "it reads 相机2", pRig->liveParam(strSrc3, QStringLiteral("camera")));
    expect(pSession->stack()->index() == nIdx1 + 2, "two undo steps: insert, then the new camera", QString::number(pSession->stack()->index() - nIdx1));
    expect(pSession->undo(&strWhy), "undo the new camera", strWhy);
    fnSettle();
    expect(fnCams() == (QStringList{QStringLiteral("CamA"), QStringLiteral("相机1")}) && pRig->live().node(strSrc3) != nullptr
               && pRig->liveParam(strSrc3, QStringLiteral("camera")).isEmpty(),
           "first undo: the camera goes, the image source stays on the first camera", fnCams().join(QLatin1Char(',')));
    expect(pSession->undo(&strWhy), "undo the insert", strWhy);
    fnSettle();
    expect(pRig->live().node(strSrc3) == nullptr, "second undo: the image source goes");
    // 20261103 ZJH ⑤ 第二个图像源改读 CamZ（加进本工位）：CamZ 进表、它读 CamZ；相机1 没人读了 → 移除能点 → 拿掉
    pCombo = fnCombo(strSrc2);
    expect(pCombo != nullptr && fnRowValues().contains(QStringLiteral("CamZ")), "second source combo offers CamZ", fnRowValues().join(QLatin1Char(',')));
    fnPick(QStringLiteral("CamZ"));
    pump(250);
    expect(fnCams() == (QStringList{QStringLiteral("CamA"), QStringLiteral("相机1"), QStringLiteral("CamZ")}) && pRig->liveParam(strSrc2, QStringLiteral("camera")) == QStringLiteral("CamZ"),
           "choosing CamZ adds it to the station and the source reads it", fnCams().join(QLatin1Char(',')));
    pPanel->chooseCamera(QStringLiteral("相机1"));   // 20261104 ZJH P3a：「相机」卡换到相机1（「移除」是指着的那台的）
    QPushButton* pRm1c = fnButton(QStringLiteral("srcCamRemove:相机1"));
    expect(pRm1c != nullptr && pRm1c->isEnabled(), "相机1 no longer read: remove enabled");
    if (pRm1c) pRm1c->click();
    pump(250);
    expect(fnCams() == (QStringList{QStringLiteral("CamA"), QStringLiteral("CamZ")}), "remove: 相机1 leaves the station", fnCams().join(QLatin1Char(',')));
    // 20261103 ZJH ⑥ 第一个图像源选「新增一台相机…」：工位加一台（相机段里留着相机1：新的起「相机2」）、它读新的
    const int nCallsBefore = *pnCalls;
    pCombo = fnCombo(QStringLiteral("图像源"));
    fnPick(SourceCameraPanel::newCameraTag());   // 20261104 ZJH P3a：右栏那一行选「新增一台相机…」
    pump(250);
    expect(*pnCalls == nCallsBefore + 1 && fnCams().size() == 3 && fnCams().last() == QStringLiteral("相机2"), "new camera from the combo", fnCams().join(QLatin1Char(',')));
    expect(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("camera")) == QStringLiteral("相机2"), "the first source reads the new one",
           pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("camera")));
    // 20261103 ZJH ⑦ 生产态：加 / 移除灰着，「读哪台」里不再有加进 / 新增
    AppMode::instance().setMode(AppMode::Mode::Run);
    fnSettle();
    QPushButton* pAddRun = fnButton(QStringLiteral("srcCamAdd"));
    expect(pAddRun != nullptr && !pAddRun->isEnabled() && pAddRun->toolTip().contains(QStringLiteral("调机态")), "run mode: add greyed and says why",
           pAddRun ? pAddRun->toolTip() : QString());
    QComboBox* pComboRun = fnCombo(QStringLiteral("图像源"));
    expect(pComboRun != nullptr && !fnRowValues().contains(SourceCameraPanel::newCameraTag()), "run mode: no new-camera item", fnRowValues().join(QLatin1Char(',')));
    pPanel->chooseCamera(QStringLiteral("CamZ"));   // 20261104 ZJH P3a：「相机」卡换到 CamZ
    QPushButton* pRmRun = fnButton(QStringLiteral("srcCamRemove:CamZ"));   // 20261103 ZJH 评审：生产态「移除」也灰
    expect(pRmRun != nullptr && !pRmRun->isEnabled(), "run mode: remove greyed");
    // 20261103 ZJH U5 评审 6：生产态「触发」也灰、说原因（20261104 ZJH P3a：三段都灰，卡上悬停说）
    expect(!pPanel->chooseTrigger(qv::TriggerMode::Software) && pPanel->cardTip(QStringLiteral("trigger")).contains(QStringLiteral("调机态")), "run mode: trigger greyed and says why",
           pPanel->cardTip(QStringLiteral("trigger")));
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(50);
    // 20261103 ZJH ⑧ 评审 Important：插图像源时接新相机被拒（这里让钩子拒一次，现场是产线闸 / 绑定冲突）——顶栏说清，不只写在图像源页页脚
    auto* pbRefuse = new bool(true);   // 20261103 ZJH 故意不释放
    SourceCameraHooks hooksRefuse = hooks;
    hooksRefuse.fnSetStationCameras = [pbRefuse, fnHook = hooks.fnSetStationCameras](const QString& a, const QStringList& b, const QString& c, const QString& d, QString* pWhy) {
        if (*pbRefuse) { if (pWhy) *pWhy = QStringLiteral("产线由 PLC 控制"); return false; }
        return fnHook(a, b, c, d, pWhy);
    };
    pEd->setSourceCameraHooks(hooksRefuse);
    pump(50);
    auto* pBarMc = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());   // 20261103 ZJH 顶栏
    // 20261103 ZJH 先插一个：第一台 CamA 此刻没人读——它读 CamA（第一台：参数留空，评审 Minor），不动相机表
    const QString strSrcA = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    pump(250);
    expect(!strSrcA.isEmpty() && pRig->liveParam(strSrcA, QStringLiteral("camera")).isEmpty() && fnCams().size() == 3,
           "the free first camera is read through the empty default", pRig->liveParam(strSrcA, QStringLiteral("camera")));
    // 20261103 ZJH 再插一个：都在读了，要接新相机——钩子拒
    const QString strSrc4 = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    pump(250);
    expect(!strSrc4.isEmpty() && pBarMc != nullptr && pBarMc->hintText().contains(QStringLiteral("没能给它接新相机")) && pBarMc->hintText().contains(QStringLiteral("PLC")),
           "a refused new camera on insert is said in the top bar", pBarMc ? pBarMc->hintText() : QString());
    expect(fnCams().size() == 3, "refused: the camera list did not change", fnCams().join(QLatin1Char(',')));
    // 20261103 ZJH ⑨ 评审：从机（没给改相机表的钩子）——加 / 移除灰着，悬停说在主机改
    SourceCameraHooks hooksSlave = hooks;
    hooksSlave.fnSetStationCameras = nullptr;
    pEd->setSourceCameraHooks(hooksSlave);
    pump(50);
    pPanel->chooseCamera(QStringLiteral("CamZ"));   // 20261104 ZJH P3a：「相机」卡换到 CamZ（「移除」是指着的那台的）
    QPushButton* pAddSlave = fnButton(QStringLiteral("srcCamAdd"));
    QPushButton* pRmSlave = fnButton(QStringLiteral("srcCamRemove:CamZ"));
    expect(pAddSlave != nullptr && !pAddSlave->isEnabled() && pAddSlave->toolTip().contains(QStringLiteral("主机")), "slave: add greyed, says change it on the master",
           pAddSlave ? pAddSlave->toolTip() : QString());
    expect(pRmSlave != nullptr && !pRmSlave->isEnabled(), "slave: remove greyed");
    if (g_nFails == 0) std::printf("PASS multicam\n");
    return g_nFails;
}

// 20261026 ZJH 改走共用的两段等待（见 UiChildSupport.h）
int runToolUiChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--toolflow-ui-child"), strScenario, pOut);   // 20261026 ZJH 子进程退出码或 kUiChild* 负码
}

}  // namespace

// 20261011 ZJH 子进程入口（TestMain 见到 --toolflow-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
// 20261025 ZJH P2-b4a 场景 undoinline（设计「b4 细则」）：就地框选 / 训练 / 掩模——一次会话一步；框选中按撤销先把框收掉再撤；
// 训练原地覆盖的参考图、「完成」删掉的掩模文件随撤销按字节回来；掩模会话里 Ctrl+Z 撤一笔、不动撤销栈
int scenarioUndoInline(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261025 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    expect(pStrip != nullptr, "preview strip found");
    if (!pStrip) return 1;
    HalconView* pView = pStrip->view();
    AppSettings::setAutoRunOnChange(false);   // 20261025 ZJH 改参不自动重跑
    pStrip->setParent(nullptr);               // 20261025 ZJH 大图要露面（同取样场景）
    pStrip->resize(1100, 760);
    pStrip->show();
    pump(150);
    feedTouchFrame(pEd, touchFrame(touchFrameBytes()));
    pump(150);
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    pSession->setGateFn([pEd](QString* pWhy) { return pEd->undoAllowed(pWhy); });   // 20261025 ZJH 同组合根的编辑器那一段
    int* pnRescans = new int(0);   // 20261025 ZJH 评审 9：写回后叫宿主重扫方案库的次数（模板资产不该叫；故意不释放）
    pSession->setFilesWrittenFn([pnRescans] { ++*pnRescans; });
    auto snap = [pSession] { return pSession->currentSnapshot(); };
    QString strWhy;
    QString strMsg;
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("图像源"), &strWhy);
    pump(150);
    expect(!strCal.isEmpty() && pRig->live().node(strCal) != nullptr, "a caliper", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(150);
    PropertyPanel* pPanel = qobject_cast<PropertyPanel*>(pEd->propsWidget());
    if (!pPanel && pEd->propsWidget()) pPanel = pEd->propsWidget()->findChild<PropertyPanel*>();
    expect(pPanel != nullptr, "property panel found");
    if (!pPanel) return 1;
    // 20261025 ZJH ① 选区域 → 拖出新框（松手写进）→ 调手柄停住两次（各写一次）→「完成」：一步；撤销回到画之前、重做回到最后那一下
    const QByteArray ba0 = snap();
    const int nIdx0 = pSession->stack()->index();
    const auto fnRect2 = [](double dRow, double dCol) {
        return QVariantMap{{QStringLiteral("row"), dRow}, {QStringLiteral("col"), dCol}, {QStringLiteral("phi"), 0.0},
                           {QStringLiteral("length1"), 40.0}, {QStringLiteral("length2"), 12.0}};
    };
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    expect(pView->roiDrawing(), "drawing a new box");
    emit pView->roiDrawn(fnRect2(200.0, 300.0));
    pump(150);
    if (pView->roiDrawing()) pView->cancelRoiDraw();   // 20261025 ZJH 信号是手发的：真鼠标松手时视图自己退出画框态，这里替它退
    pump(50);
    if (pView->roiEditing()) {   // 20261025 ZJH 挂上了手柄：再调两下（停住就写）
        emit pView->roiLiveChanged(fnRect2(210.0, 310.0), true);
        pump(80);
        emit pView->roiLiveChanged(fnRect2(220.0, 320.0), true);
        pump(80);
        emit pStrip->roiAccept();
        pump(150);
    }
    expect(!pView->roiEditing() && !pView->roiDrawing(), "box session over");
    expect(pSession->stack()->index() == nIdx0 + 1, "one box session is one step", QString::number(pSession->stack()->index() - nIdx0));
    expect(pSession->stationOf(pSession->stack()->command(pSession->stack()->index() - 1)) == QString::fromLatin1(kSt), "the box step remembers its station (undo goes back to it first)");
    const QByteArray ba1 = snap();
    expect(ba1 != ba0, "the box reached the solution");
    expect(pEd->undoRedoStep(true, &strMsg) && snap() == ba0, "undo: back to before the box", strMsg);
    expect(pEd->undoRedoStep(false, &strMsg) && snap() == ba1, "redo: the last value of the box", strMsg);
    // 20261025 ZJH ② 框选中（正在画框）按撤销：先把框收掉（还没画：什么都不写），再撤上一步——不被「框选中」拦下
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    expect(pView->roiDrawing(), "drawing again");
    expect(pEd->undoRedoStep(true, &strMsg), "undo while a box is being drawn is not refused", strMsg);
    pump(100);
    expect(!pView->roiDrawing() && snap() == ba0, "the box is put away and the previous step undone");
    expect(pEd->undoRedoStep(false, &strMsg) && snap() == ba1, "redo it", strMsg);
    // 20261025 ZJH ②b 变异 F5：画框态点「完成」（还没画：直接退出）——括号收了：之后面板直写照常登记成一步
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    emit pStrip->roiAccept();
    pump(100);
    const int nIdxAcc = pSession->stack()->index();
    pPanel->applyRoi(QStringLiteral("measureRoi"), fnRect2(230.0, 330.0));
    pump(100);
    expect(pSession->stack()->index() == nIdxAcc + 1, "after accepting an empty box a panel write is recorded", QString::number(pSession->stack()->index() - nIdxAcc));
    // 20261025 ZJH ②c 变异 F1：框选中（画框态）面板直写一个框、别处这时登记了一步（上下限表这类）——框的写入当场认下来：
    // 别处那一步只含它自己的改动（撤它不连框一起撤）；框选这一段因为期间栈动过，收尾不登记
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    pPanel->applyRoi(QStringLiteral("measureRoi"), fnRect2(240.0, 340.0));
    pump(80);
    const QByteArray baWithBox = snap();
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), strCal, QStringLiteral("threshold"), 44, pRig->registry, &strWhy, nullptr), "another page writes a parameter", strWhy);
    expect(pSession->recordApplied(QStringLiteral("别处改阈值")), "and records it");
    emit pStrip->roiCancel();
    pump(100);
    expect(pEd->undoRedoStep(true, &strMsg) && snap() == baWithBox, "undoing the other step keeps the box write", strMsg);
    // 20261025 ZJH ③ 就地训练：参考图原地写、refImage、训练计数——一步；撤销删掉原来没有的参考图、重做按字节回来；再训一张别的图，撤销回到第一张的字节
    const QString strShape = pEd->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), QStringLiteral("图像源"), &strWhy);
    pump(150);
    expect(!strShape.isEmpty() && pRig->live().node(strShape) != nullptr, "a shape match", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strShape);
    pump(150);
    const QString strAssetDir = quartz::foundation::Paths::recipes() + QLatin1Char('/') + quartz::vision::assetPrefixOf(pRig->sol) + QLatin1Char('/') + QString::fromLatin1(kSt);
    const QString strRef = strAssetDir + QLatin1Char('/') + strShape + QStringLiteral(".ref.png");
    const auto fnBytes = [](const QString& strPath) {
        QFile f(strPath);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    expect(!QFile::exists(strRef), "no reference image yet");
    const QByteArray baT0 = snap();
    const int nIdxT0 = pSession->stack()->index();
    emit pPanel->buttonPressed(QStringLiteral("train"));
    pump(400);
    expect(QFile::exists(strRef) && pSession->stack()->index() == nIdxT0 + 1, "training wrote the reference image and is one step", QString::number(pSession->stack()->index() - nIdxT0));
    const QByteArray baRef1 = fnBytes(strRef);
    const QByteArray baT1 = snap();
    // 20261025 ZJH 评审 3：按新图建的模型摘要（工位线程写的 <主干>.ref.model.json）——撤销写回参考图后要作废
    const QString strCache = strAssetDir + QLatin1Char('/') + strShape + QStringLiteral(".ref.model.json");
    {
        QFile f(strCache);
        if (f.open(QIODevice::WriteOnly)) f.write("{\"paramDigest\":\"new\"}");
    }
    expect(pEd->undoRedoStep(true, &strMsg) && snap() == baT0 && !QFile::exists(strRef), "undo the training: params back, the new reference image gone", strMsg);
    expect(!QFile::exists(strCache), "the model digest built from the undone image is dropped");
    expect(*pnRescans == 0, "restoring template assets does not rescan the recipe library", QString::number(*pnRescans));
    expect(pEd->undoRedoStep(false, &strMsg) && snap() == baT1 && fnBytes(strRef) == baRef1, "redo: the same bytes back", strMsg);
    feedTouchFrame(pEd, touchFrame(touchFrameBytes(40)));   // 20261025 ZJH 换一张图再训（原地覆盖同一个文件）
    pump(150);
    // 20261102 ZJH 钉图 P2：训练存的是调机图（建模的图 = 试跑的图 = 眼前的图），来了新帧调机图不变——换训练图要先「用最新一帧」把它钉上（这本身是一步）
    QToolButton* pLatest = pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261102 ZJH 「用最新一帧」
    expect(pLatest && pLatest->isEnabled(), "use latest frame is enabled once the new frame came in");
    if (pLatest) pLatest->click();                          // 20261102 ZJH 与用户点同一条路
    pump(400);                                              // 20261102 ZJH 钉上、整条跑一遍
    const QByteArray baPinned = snap();                     // 20261102 ZJH 钉了新图之后
    emit pPanel->buttonPressed(QStringLiteral("train"));
    pump(400);
    expect(fnBytes(strRef) != baRef1, "the second training overwrote the reference image");
    expect(pEd->undoRedoStep(true, &strMsg) && snap() == baPinned && fnBytes(strRef) == baRef1, "undo the second training: the first image's bytes are back", strMsg);
    pump(300);                                              // 20261102 ZJH 等撤销后的整条跑回来（不与下面的撤销抢）
    // 20261102 ZJH 钉图那一步也撤掉：图像源记下的调机图回到空（P1 撤销写回空串，方案快照里多一个空键，不按字节比）
    expect(pEd->undoRedoStep(true, &strMsg) && pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).isEmpty(),
           "undo pinning the new frame: the stored setup image is empty again", strMsg);
    pump(300);                                              // 20261102 ZJH 等撤销后的整条跑回来
    // 20261025 ZJH ④ 掩模：先放一份掩模文件；会话里 Ctrl+Z 撤一笔（不动撤销栈）；清空后「完成」= 删文件、键置空——一步；撤销按字节写回、键回来
    const QString strMaskRel = quartz::vision::assetPrefixOf(pRig->sol) + QLatin1Char('/') + QString::fromLatin1(kSt) + QLatin1Char('/') + strShape + QStringLiteral(".mask.hobj");
    const QString strMask = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strMaskRel;
    try {
        HalconCpp::HRegion hoMask;
        hoMask.GenRectangle1(20.0, 20.0, 80.0, 120.0);
        hoMask.WriteRegion(strMask.toStdString().c_str());
    } catch (...) {
        expect(false, "mask file written");
    }
    QStringList lstFixes;
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), strShape, QStringLiteral("maskFile"), strMaskRel, pRig->registry, &strWhy, &lstFixes), "mask key set", strWhy);
    pSession->acknowledge();   // 20261025 ZJH 夹具直接写的：认下来（不当成栈外写入）
    const QByteArray baMask0 = fnBytes(strMask);
    const QByteArray baM0 = snap();
    const int nIdxM0 = pSession->stack()->index();
    emit pPanel->buttonPressed(QStringLiteral("editMask"));
    pump(200);
    // 20261025 ZJH 评审 10：会话里还没画过笔：Ctrl+Z 如实说没有可撤的（不动撤销栈）
    expect(!pEd->undoRedoStep(true, &strMsg) && strMsg.contains(QStringLiteral("没有画过笔")) && pSession->stack()->index() == nIdxM0, "Ctrl+Z in the mask session goes to the session, not the stack", strMsg);
    expect(!pEd->undoRedoStep(false, &strMsg) && strMsg.contains(QStringLiteral("完成")), "redo in the mask session asks to finish first", strMsg);
    emit pStrip->regionClear();
    pump(80);
    emit pStrip->regionFinish();
    pump(400);
    expect(!QFile::exists(strMask) && pSession->stack()->index() == nIdxM0 + 1, "finishing an empty mask removed the file and is one step", QString::number(pSession->stack()->index() - nIdxM0));
    expect(pEd->undoRedoStep(true, &strMsg) && snap() == baM0 && fnBytes(strMask) == baMask0, "undo: the mask file bytes and the key are back", strMsg);
    expect(pEd->undoRedoStep(false, &strMsg) && !QFile::exists(strMask), "redo: removed again", strMsg);
    // 20261025 ZJH ⑤ 掩模会话「取消」：什么都没写、不登记；括号收了——之后面板直写照常登记成一步（括号卡住会把它们都吞掉）
    const int nIdxC0 = pSession->stack()->index();
    emit pPanel->buttonPressed(QStringLiteral("editMask"));
    pump(200);
    emit pStrip->regionCancel();
    pump(200);
    expect(pSession->stack()->index() == nIdxC0, "a cancelled mask session records nothing", QString::number(pSession->stack()->index() - nIdxC0));
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(150);
    pPanel->applyRoi(QStringLiteral("measureRoi"), fnRect2(250.0, 350.0));   // 20261025 ZJH 面板直写一个框（不经框选会话）
    pump(100);
    expect(pSession->stack()->index() == nIdxC0 + 1, "after the cancelled session a panel write is recorded again", QString::number(pSession->stack()->index() - nIdxC0));
    // 20261025 ZJH ⑤b 评审 1：框选期间清了栈（换型这类）——收尾时不登记（改前那份快照对不上了）；期间的写入已经认下来：之后的登记只撤它自己
    pEd->focusNode(QString::fromLatin1(kSt), strCal);
    pump(150);
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));
    pump(100);
    pSession->clear(QStringLiteral("换型"));
    emit pView->roiDrawn(fnRect2(260.0, 360.0));
    pump(150);
    if (pView->roiDrawing()) pView->cancelRoiDraw();
    pump(50);
    expect(pSession->stack()->count() == 0, "a box session that spans a cleared stack is not recorded", QString::number(pSession->stack()->count()));
    const QByteArray baAfterDropped = snap();
    pPanel->applyRoi(QStringLiteral("measureRoi"), fnRect2(270.0, 370.0));
    pump(100);
    expect(pSession->stack()->count() == 1 && pEd->undoRedoStep(true, &strMsg) && snap() == baAfterDropped, "a later panel write undoes only itself (the box writes were acknowledged)", strMsg);
    // 20261025 ZJH ⑥ 训练之前有一笔栈外写入（PLC 写参数这类）：开始训练时先清栈——这一步不把它吞进去
    expect(pEd->undoRedoStep(false, &strMsg) && pSession->stack()->index() == 1, "redo the panel write (the stack has an undoable step)", strMsg);   // 20261025 ZJH 变异 F14：栈里要有可撤的步，清没清才看得出
    pEd->focusNode(QString::fromLatin1(kSt), strShape);
    pump(150);
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), strCal, QStringLiteral("threshold"), 33, pRig->registry, &strWhy, &lstFixes), "an outside write", strWhy);
    emit pPanel->buttonPressed(QStringLiteral("train"));
    pump(400);
    expect(pSession->stack()->count() == 1 && pSession->undoText().contains(QStringLiteral("训练")), "the stack was cleared before the training step",
           QString::number(pSession->stack()->count()));
    return g_nFails;
}

// 20261027 ZJH A3-a3b 场景 samples（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md）。
// AI 工具**没有模型**（新配方 / 第一次用，评审 S1）：样本照样从试跑的输入图裁（不靠工具自己交出裁图）
int scenarioSamples(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261027 ZJH 故意不释放（_Exit 收尾）
    const bool bUp = pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef& st = sol.stations.first();
        st.flow.nodes << mk(QStringLiteral("分类"), QStringLiteral("DlClassify"));   // 20261027 ZJH 接在图像源下的 AI 分类，没填交付包
        st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("分类")};
    });
    expect(bUp, "rig set up");
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261027 ZJH 加样本只在调机态
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    SamplePanel* pPanel = pEd->samplePanelForTest();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    expect(pBar && pRunner && pPanel && pWs, "tool bar, runner, sample page and workspace found");
    if (!pBar || !pRunner || !pPanel || !pWs) return 1;
    AppSettings::setAutoRunOnChange(false);   // 20261027 ZJH 改参不自动重跑（注入的试跑结果不被真跑冲掉）
    auto* pSession = new UndoSession(pRig->sol);   // 20261027 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    pSession->setGateFn([pEd](QString* pWhy) { return pEd->undoAllowed(pWhy); });
    auto pRescans = std::make_shared<int>(0);   // 20261027 ZJH 评审 I1：撤 / 重做写回「配方文件」后宿主重扫方案库——样本不是配方文件，不该触发
    pSession->setFilesWrittenFn([pRescans] { ++*pRescans; });
    // 20261027 ZJH 噪声大图 700 × 500（PNG 压不小，> 256 KB：撤销走临时目录 blob 那条路）
    constexpr int kW = 700, kH = 500;
    std::vector<unsigned char> vecNoise(static_cast<std::size_t>(kW) * kH);
    std::mt19937 rng(20261027u);
    for (unsigned char& b : vecNoise) b = static_cast<unsigned char>(rng() & 0xFFu);
    const HalconCpp::HImage hoNoise("byte", kW, kH, vecNoise.data());
    const auto fnPix = [](const HalconCpp::HImage& img, int r, int c) { return static_cast<int>(img.GetGrayval(r, c).D()); };
    // 20261027 ZJH 假的生产记录：p0–p2 OK、p3 p4 NG（新到旧）；整图都是噪声帧。来源表放共享指针里，后面再追加
    QDir().mkpath(strRoot + QStringLiteral("/prod"));
    auto pProd = std::make_shared<QVector<FlowEditController::SampleSource>>();
    const auto fnAddProd = [&strRoot, &hoNoise, pProd](int k, bool bOk) {
        const QString strPath = strRoot + QStringLiteral("/prod/p%1.png").arg(k);
        hoNoise.WriteImage("png", 0, strPath.toUtf8().constData());
        pProd->push_back({strPath, bOk});
    };
    for (int k = 0; k < 5; ++k) fnAddProd(k, k < 3);
    pProd->push_back(pProd->at(1));   // 20261027 ZJH 记录库里同一张出现两次（同一批不挑两次）
    auto pLastNgOnly = std::make_shared<int>(-1);   // 20261027 ZJH 评审 I8：最近一次取生产图时的 bNgOnly（-1 = 没取过）
    auto pRunnerMade = std::make_shared<int>(0);    // 20261027 ZJH 评审 I6：批跑器建了几次（惰性）
    auto pSampleRunner = std::make_shared<BatchRunner*>(nullptr);
    pEd->setSampleSupport([pProd, pLastNgOnly](const QString&, int, bool bNgOnly, QString*) {
        *pLastNgOnly = bNgOnly ? 1 : 0;
        QVector<FlowEditController::SampleSource> out;   // 20261027 ZJH 同组合根：bNgOnly 只交 NG
        for (const FlowEditController::SampleSource& s : *pProd) {
            if (!bNgOnly || !s.bOk) out.push_back(s);
        }
        return out;
    }, [pRunnerMade, pSampleRunner, pRig] {
        if (!*pSampleRunner) {
            ++*pRunnerMade;
            *pSampleRunner = new BatchRunner(pRig->registry);   // 20261027 ZJH 故意不释放
        }
        return *pSampleRunner;
    });
    const QString strDir = sampleDirOf(quartz::foundation::Paths::recipes(), qv::assetPrefixOf(pRig->sol), QString::fromLatin1(kSt), QStringLiteral("分类"));
    const QString strIndex = strDir + QStringLiteral("/index.json");
    const auto fnBytes = [](const QString& strPath) {
        QFile f(strPath);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const auto fnLib = [&strDir] {
        SampleLibrary lib(strDir);
        lib.load(nullptr);
        return lib;
    };
    const auto fnRead = [&strDir](const QString& strRel) {
        HalconCpp::HImage img;
        img.ReadImage((strDir + QLatin1Char('/') + strRel).toUtf8().constData());
        return img;
    };
    QString strMsg;
    // 20261027 ZJH ① 选中 AI 工具：「样本」页露出来；没模型红字；计数 0；门槛写分类要两档；没试跑「当前图加为」灰；批跑器还没建
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("分类"));
    pump(150);
    expect(pWs->sidePageShown(pPanel), "the sample page shows for an AI tool");
    const SamplePanelState s0 = pPanel->state();
    expect(s0.strTitle.contains(QStringLiteral("分类")) && s0.bModelMissing && s0.strModel.contains(QStringLiteral("还没有模型")), "no model yet", s0.strModel);
    expect(s0.strCounts.contains(QStringLiteral("OK 0 · NG 0")), "counts start at zero", s0.strCounts);
    expect(s0.strGate.contains(QStringLiteral("OK ≥ 10")) && s0.strGate.contains(QStringLiteral("NG ≥ 10")), "gate for classify", s0.strGate);
    expect(!pPanel->pressAddCurrent(true) && s0.strAddWhy.contains(QStringLiteral("试跑")), "add current is greyed before a trial run", s0.strAddWhy);
    expect(s0.bCanPick && *pRunnerMade == 0, "pick from production is available, the runner is not built yet", s0.strPickWhy);
    // 20261027 ZJH ② 生产态：两组按钮都灰、说只在调机态；换回调机态又亮
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(50);
    expect(!pPanel->state().bCanPick && pPanel->state().strPickWhy.contains(QStringLiteral("调机态")) && !pPanel->pressPick(true), "greyed in production mode", pPanel->state().strPickWhy);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(50);
    expect(pPanel->state().bCanPick, "enabled again in setup mode", pPanel->state().strPickWhy);
    // 20261027 ZJH ③ 操作员登录：灰、说身份；工程师回来
    PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);
    pump(50);
    expect(!pPanel->state().bCanPick && pPanel->state().strPickWhy.contains(QStringLiteral("身份")), "greyed for an operator", pPanel->state().strPickWhy);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pump(50);
    // 20261027 ZJH ④ 试跑（没帧时点一次让编辑器记下世代号），再注入一轮：只有图像源的图（AI 工具没模型，自己什么都没出）
    const auto fnInject = [&](int nSeq, const QVariantList& base) {
        {
            QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);
            emit pBar->trialRunClicked();
            for (int i = 0; i < 100 && spyRun.isEmpty(); ++i) pump(50);
            expect(!spyRun.isEmpty(), "the frameless trial run comes back");
            pump(50);
        }
        quartz::ui::LocalRunResult r;
        r.bOk = true;
        r.view.strStation = QString::fromLatin1(kSt);
        r.view.nRunSeq = nSeq;
        r.view.bOk = true;
        r.view.bHasFrame = true;
        auto pFrame = std::make_shared<quartz::abi::Frame>();
        pFrame->hoImage = hoNoise;
        r.view.pFrame = pFrame;
        r.view.pDisplay = std::make_shared<qv::DisplayPack>();
        r.images.insert(QStringLiteral("图像源.image"), hoNoise);
        if (!base.isEmpty()) r.report.inputBases.insert(QStringLiteral("分类"), base);
        r.strSourceFile = QStringLiteral("p0.png");   // 20261027 ZJH 同真图像源：只报文件名（评审二）
        emit pRunner->finished(r);
        pump(150);
    };
    fnInject(2, {});
    expect(pPanel->state().bCanAddCurrent, "add current is enabled with the tool's input image (no model needed)", pPanel->state().strAddWhy);
    // 20261027 ZJH ⑤ 加 OK（整图）：图与输入逐像素同、索引记来源；撤销 → 索引与图都没了；重做 → 索引逐字节回来
    expect(!QFile::exists(strIndex), "no index yet");
    expect(pPanel->pressAddCurrent(true), "press add OK");
    pump(100);
    const QByteArray baIdx1 = fnBytes(strIndex);
    expect(!baIdx1.isEmpty() && fnLib().count(true) == 1 && pPanel->state().strCounts.contains(QStringLiteral("OK 1 · NG 0")), "one OK sample", pPanel->state().strCounts);
    expect(pPanel->state().strMessage.contains(QStringLiteral("加了 1 张 OK")), "message says what was added", pPanel->state().strMessage);
    expect(!fnLib().hasSource(QStringLiteral("p0.png")) && fnLib().items().value(0).strSource.isEmpty(), "a bare file name is not recorded as the source");
    const QString strFirst = fnLib().items().value(0).strFile;
    {
        const HalconCpp::HImage img = fnRead(strFirst);
        expect(img.Width().I() == kW && img.Height().I() == kH && fnPix(img, 123, 456) == fnPix(hoNoise, 123, 456), "the whole-image sample is the input image");
        expect(QFileInfo(strDir + QLatin1Char('/') + strFirst).size() > 256 * 1024, "the sample file is large (blob path)", QString::number(QFileInfo(strDir + QLatin1Char('/') + strFirst).size()));
    }
    expect(pEd->undoRedoStep(true, &strMsg), "undo the first add", strMsg);
    pump(100);
    expect(!QFile::exists(strIndex) && !QFile::exists(strDir + QLatin1Char('/') + strFirst), "undo removes the index and the image");
    expect(pPanel->state().strCounts.contains(QStringLiteral("OK 0 · NG 0")), "the page follows the undo", pPanel->state().strCounts);
    expect(pEd->undoRedoStep(false, &strMsg), "redo the first add", strMsg);
    pump(100);
    expect(fnBytes(strIndex) == baIdx1 && QFile::exists(strDir + QLatin1Char('/') + strFirst), "redo brings the index back byte for byte");
    expect(*pRescans == 0, "undo / redo of samples does not rescan the recipe library (not recipe files)", QString::number(*pRescans));
    // 20261027 ZJH ⑥ 换矩形框、带输入基准（平移 (5, 7)）：裁出来是框那么大、左上角 = 输入图 (r1 + 5, c1 + 7)；加 NG 再撤：索引回到加之前
    QString strWhy;
    QStringList lstFix;
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), QStringLiteral("分类"), QStringLiteral("region"), QStringLiteral("rect"), pRig->registry, &strWhy, &lstFix), "region rect", strWhy);
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), QStringLiteral("分类"), QStringLiteral("roi"),
                              QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 99.0}, {QStringLiteral("c2"), 139.0}},
                              pRig->registry, &strWhy, &lstFix), "a 90 x 120 box", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("分类"));
    pump(100);
    HalconCpp::HHomMat2D hoShift;
    hoShift = hoShift.HomMat2dTranslate(5.0, 7.0);
    fnInject(3, quartz::abi::homToTuple(hoShift));
    const QByteArray baIdxBeforeNg = fnBytes(strIndex);
    expect(pPanel->pressAddCurrent(false), "press add NG (box follows the base)");
    pump(100);
    expect(fnLib().count(false) == 1, "one NG sample", QString::number(fnLib().count(false)));
    {
        QString strNg;
        const SampleLibrary libNow = fnLib();   // 20261027 ZJH 先存一份：range-for 不延长 fnLib() 临时对象的寿命
        for (const SampleItem& it : libNow.items()) {
            if (!it.bOk) strNg = it.strFile;
        }
        const HalconCpp::HImage img = fnRead(strNg);
        expect(img.Width().I() == 120 && img.Height().I() == 90, "the box crop is the box size", QString::number(img.Width().I()) + QStringLiteral("x") + QString::number(img.Height().I()));
        expect(fnPix(img, 0, 0) == fnPix(hoNoise, 15, 27) && fnPix(img, 40, 60) == fnPix(hoNoise, 55, 87), "the box crop follows the input base");
    }
    expect(pEd->undoRedoStep(true, &strMsg), "undo the NG add", strMsg);
    pump(100);
    expect(fnLib().count(false) == 0 && fnBytes(strIndex) == baIdxBeforeNg, "undo puts the index back byte for byte", QString::number(fnLib().count(false)));
    // 20261027 ZJH ⑦a 图像源读文件：挑图拒（生产图喂不进去），不起批跑器
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), QStringLiteral("图像源"), QStringLiteral("source"), QStringLiteral("file"), pRig->registry, &strWhy, &lstFix), "image source reads a file", strWhy);
    expect(pPanel->pressPick(true), "press pick OK (file source)");
    pump(50);
    expect(pPanel->state().strMessage.contains(QStringLiteral("文件 / 文件夹")) && *pRunnerMade == 0 && !pEd->samplePickingForTest(), "a file image source refuses picks", pPanel->state().strMessage);
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), QStringLiteral("图像源"), QStringLiteral("source"), QStringLiteral("camera"), pRig->registry, &strWhy, &lstFix), "image source back to camera", strWhy);
    // 20261027 ZJH ⑦ 从生产里挑 OK：第一次挑才建批跑器；p0 p1 p2 逐张跑到「分类」（它没模型、配置错），照样从图像源的图裁出框那么大的样本；
    // 记录库里重复的 p1 跳过；批跑完一步撤销
    const QByteArray baIdxBeforePick = fnBytes(strIndex);
    expect(pPanel->pressPick(true), "press pick OK");
    expect(*pRunnerMade == 1 && *pSampleRunner && *pLastNgOnly == 0, "the runner is built on the first pick; OK picks do not ask for NG only");
    for (int i = 0; i < 400 && pEd->samplePickingForTest(); ++i) pump(50);
    pump(100);
    expect(!pEd->samplePickingForTest() && fnLib().count(true) == 4, "three more OK samples from production", QString::number(fnLib().count(true)) + QStringLiteral(" ") + pPanel->state().strMessage);
    expect(pPanel->state().strMessage.contains(QStringLiteral("加了 3 张 OK")) && pPanel->state().strMessage.contains(QStringLiteral("跳过 1 张")),
           "the message counts added and skipped (one repeated in the records)", pPanel->state().strMessage);
    {
        bool bAllBox = true;   // 20261027 ZJH 挑来的都按框裁
        const SampleLibrary libNow = fnLib();   // 20261027 ZJH 同上
        for (const SampleItem& it : libNow.items()) {
            if (it.strSource.endsWith(QStringLiteral("p1.png")) || it.strSource.endsWith(QStringLiteral("p2.png"))) bAllBox = bAllBox && fnRead(it.strFile).Width().I() == 120;
        }
        expect(bAllBox, "picked samples are cropped to the box without a model");
    }
    expect(pEd->undoRedoStep(true, &strMsg) && fnLib().count(true) == 1 && fnBytes(strIndex) == baIdxBeforePick, "undo the pick batch in one step", strMsg);
    expect(pEd->undoRedoStep(false, &strMsg) && fnLib().count(true) == 4, "redo the pick batch", strMsg);
    // 20261027 ZJH ⑧ 再挑 OK：都已在库里——说没有可挑的，不起批
    expect(pPanel->pressPick(true), "press pick OK again");
    pump(100);
    expect(pPanel->state().strMessage.contains(QStringLiteral("没有可挑的 OK")) && *pRunnerMade == 1, "nothing left to pick", pPanel->state().strMessage);
    // 20261027 ZJH ⑨ 挑 NG：按库里的 NG 取（bNgOnly），两张
    expect(pPanel->pressPick(false), "press pick NG");
    expect(*pLastNgOnly == 1, "NG picks ask for NG only");
    for (int i = 0; i < 400 && pEd->samplePickingForTest(); ++i) pump(50);
    pump(100);
    expect(fnLib().count(false) == 2, "two NG samples from production", QString::number(fnLib().count(false)) + QStringLiteral(" ") + pPanel->state().strMessage);
    // 20261027 ZJH ⑩ 挑图中途换了配方：这一批作废——已写的删掉、索引不动、不进撤销栈。
    // ⑩a 第一张落盘之后（进度 1）换：第二张回来时逐张核拦下、第三张不再跑；⑩b 最后一张跑完（进度 3）才换：提交时核拦下、三张都删
    fnAddProd(5, false);
    fnAddProd(6, false);
    fnAddProd(7, false);
    const QByteArray baIdxBeforeDrift = fnBytes(strIndex);
    const int nIdxBeforeDrift = pSession->stack()->index();
    const QString strRecipe = pRig->sol.strName;
    const auto fnDrift = [&](int nAt, int nDeleted, int nRanWant) {
        int nRan = 0;   // 20261027 ZJH 跑了几张
        const QMetaObject::Connection connDrift = QObject::connect(*pSampleRunner, &BatchRunner::progress, [pRig, strRecipe, nAt](int nDone, int) {
            if (nDone == nAt) pRig->sol.strName = strRecipe + QStringLiteral("_other");
        });
        const QMetaObject::Connection connItem = QObject::connect(*pSampleRunner, &BatchRunner::itemDone, [&nRan](int, const BatchItemResult&) { ++nRan; });
        expect(pPanel->pressPick(false), "press pick NG (will drift)");
        for (int i = 0; i < 400 && pEd->samplePickingForTest(); ++i) pump(50);
        pump(100);
        QObject::disconnect(connDrift);
        QObject::disconnect(connItem);
        pRig->sol.strName = strRecipe;
        expect(pPanel->state().strMessage.contains(QStringLiteral("换了配方")) && pPanel->state().strMessage.contains(QStringLiteral("已写的 %1 张删掉").arg(nDeleted)),
               "the batch is dropped after a recipe switch", pPanel->state().strMessage);
        expect(nRan == nRanWant, "images run before the batch stopped", QString::number(nRan));
        expect(fnLib().count(false) == 2 && fnBytes(strIndex) == baIdxBeforeDrift && pSession->stack()->index() == nIdxBeforeDrift, "nothing kept, no undo step");
        QDir dNg(strDir + QStringLiteral("/NG"));
        expect(dNg.entryList(QDir::Files).size() == 2, "the dropped images are deleted", QString::number(dNg.entryList(QDir::Files).size()));
    };
    fnDrift(1, 1, 2);   // 20261027 ZJH 逐张核
    fnDrift(3, 3, 3);   // 20261027 ZJH 提交时核
    // 20261027 ZJH ⑪ 停止挑图：第一张跑完就停，已存的那张照收（一步撤销），说中途停了；挑的时候不许撤；
    // 挑的时候方案外写了一个参数（PLC 这类）：撤掉挑图那一步，那个参数留着（这一步只含文件）
    expect(pPanel->pressPick(false), "press pick NG (will stop)");
    {
        QString strGate;   // 20261027 ZJH 撤销闸（会话先核栈外写入、再问闸；这里直接问闸）
        expect(!pEd->undoAllowed(&strGate) && strGate.contains(QStringLiteral("挑图")), "no undo while picking", strGate);
    }
    expect(pRig->sol.setParam(QString::fromLatin1(kSt), QStringLiteral("分类"), QStringLiteral("device"), QStringLiteral("cpu"), pRig->registry, &strWhy, &lstFix), "an outside write during the pick", strWhy);
    expect(pPanel->state().bPicking && pPanel->pressCancel(), "the stop button shows while picking");
    for (int i = 0; i < 400 && pEd->samplePickingForTest(); ++i) pump(50);
    pump(100);
    expect(fnLib().count(false) == 3 && pPanel->state().strMessage.contains(QStringLiteral("中途停了")), "one image kept after stop", QString::number(fnLib().count(false)) + QStringLiteral(" ") + pPanel->state().strMessage);
    expect(!pPanel->state().bPicking && !pPanel->pressCancel(), "the stop button hides after the batch");
    expect(pSession->stack()->count() == 1, "the outside write cleared the older steps before the pick was recorded", QString::number(pSession->stack()->count()));
    {
        const auto fnDevice = [pRig] {
            const qv::StationDef* pDef = pRig->sol.station(QString::fromLatin1(kSt));
            const qv::FlowNode* pN = pDef ? pDef->flow.node(QStringLiteral("分类")) : nullptr;
            return pN ? pN->params.value(QStringLiteral("device")).toString() : QString();
        };
        expect(pEd->undoRedoStep(true, &strMsg) && fnLib().count(false) == 2 && fnDevice() == QStringLiteral("cpu"), "undoing the pick keeps the outside write", strMsg + QStringLiteral(" ") + fnDevice());
        expect(pEd->undoRedoStep(false, &strMsg) && fnLib().count(false) == 3, "redo the stopped pick", strMsg);
    }
    // 20261027 ZJH 挑的时候换成操作员：提交前再核一次身份——这一批作废（p6、p7 还没进库）
    expect(pPanel->pressPick(false), "press pick NG (operator logs in meanwhile)");
    PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);
    for (int i = 0; i < 400 && pEd->samplePickingForTest(); ++i) pump(50);
    pump(100);
    expect(fnLib().count(false) == 3 && pPanel->state().strMessage.contains(QStringLiteral("作废")), "a batch is dropped when the user can no longer edit at commit",
           QString::number(fnLib().count(false)) + QStringLiteral(" ") + pPanel->state().strMessage);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pump(50);
    // 20261027 ZJH ⑫ 选别的工具：页藏起来
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
    pump(100);
    expect(!pWs->sidePageShown(pPanel), "the sample page hides for a non-AI tool");
    return g_nFails == 0 ? 0 : 1;
}

// 20261027 ZJH A4-a4c 场景 train（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）：「样本」页下半截「训练」——
// 样本不够灰、产线在跑灰（本机）、送去本机训练（假姊妹命令行扣着训练）→ 进度 → 训完评估一句 → 部署（模型指新包、撤销 / 重做）→
// 导入交付包、退回上一版（撤销）、种类不对拒 → 放弃（写 stop）→ 分类「送去标注」→ 操作员灰
int scenarioTrain(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261027 ZJH 故意不释放（_Exit 收尾）
    const bool bUp = pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef& st = sol.stations.first();
        st.flow.nodes << mk(QStringLiteral("异常"), QStringLiteral("DlAnomaly")) << mk(QStringLiteral("分类"), QStringLiteral("DlClassify"));
        st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("异常")} << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("分类")};
    });
    expect(bUp, "rig set up");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    AppSettings::setTrainWhere(QStringLiteral("local"));
    AppSettings::setTrainSharedRoot(QString());
    FlowEditController* pEd = pRig->pEditor.get();
    SamplePanel* pPanel = pEd->samplePanelForTest();
    expect(pPanel != nullptr, "sample page found");
    if (!pPanel) return 1;
    AppSettings::setAutoRunOnChange(false);
    auto* pSession = new UndoSession(pRig->sol);   // 20261027 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    pSession->setGateFn([pEd](QString* pWhy) { return pEd->undoAllowed(pWhy); });
    auto* pRunner = new TrainRunner(strRoot + QStringLiteral("/train/jobs"), strRoot + QStringLiteral("/train/packages"));   // 20261027 ZJH 故意不释放
    auto pCli = std::make_shared<quartz::test::FakeSisterCli>();
    pCli->bHoldTrain = true;
    pRunner->setCli(pCli);
    auto pLineRunning = std::make_shared<bool>(false);
    auto pPick = std::make_shared<QString>();   // 20261027 ZJH 「选目录」对话框交回什么
    FlowEditController::TrainSupport ts;
    ts.pRunner = pRunner;
    ts.fnLineRunning = [pLineRunning] { return *pLineRunning; };
    ts.fnLocalWorkRoot = [strRoot] { return strRoot + QStringLiteral("/train/projects"); };
    ts.fnPackageRoot = [strRoot] { return strRoot + QStringLiteral("/train/packages"); };
    ts.fnPickPath = [pPick](const QString&, bool) { return *pPick; };
    pEd->setTrainSupport(ts);
    const auto fnParam = [pRig](const QString& strNode, const QString& strKey) {
        const qv::StationDef* pDef = pRig->sol.station(QString::fromLatin1(kSt));
        const qv::FlowNode* pN = pDef ? pDef->flow.node(strNode) : nullptr;
        return pN ? pN->params.value(strKey).toString() : QString();
    };
    const auto fnFill = [pRig](const QString& strNode, int nOk, int nNg) {   // 20261027 ZJH 直接往样本库里加图
        SampleLibrary lib(sampleDirOf(quartz::foundation::Paths::recipes(), qv::assetPrefixOf(pRig->sol), QString::fromLatin1(kSt), strNode));
        lib.load(nullptr);
        HalconCpp::HImage img;
        img.GenImageConst("byte", 32, 24);
        for (int i = 0; i < nOk + nNg; ++i) {
            QString strPath, strErr;
            lib.add(img, i < nOk, QString(), &strPath, &strErr);
        }
        lib.save(nullptr);
    };
    const auto fnFocus = [pEd](const QString& strNode) {   // 20261027 ZJH 先点别的再点回来：同一个节点再点不刷新
        pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));
        pump(50);
        pEd->focusNode(QString::fromLatin1(kSt), strNode);
        pump(100);
    };
    QString strMsg;
    // 20261027 ZJH ① 异常检测、样本不够：「送去训练」灰、说门槛
    fnFocus(QStringLiteral("异常"));
    SamplePanelState s = pPanel->state();
    expect(s.bAnomaly && !s.bCanSend && s.strSendWhy.contains(QStringLiteral("OK ≥ 20")), "send is greyed below the gate", s.strSendWhy);
    expect(!s.bCanRollback && !s.bCanDeploy && !s.bCanAbandon && s.bCanImport && s.bCanSettings, "only import (and the settings) is offered at first");
    expect(!pPanel->pressDeploy() && !pPanel->pressRollback() && !pPanel->pressAbandon(), "the hidden buttons cannot be pressed");
    // 20261027 ZJH ② 样本够了：能送；产线在跑（本机训练）：灰
    fnFill(QStringLiteral("异常"), 20, 0);
    fnFocus(QStringLiteral("异常"));
    expect(pPanel->state().bCanSend, "send is enabled with enough samples", pPanel->state().strSendWhy);
    // 20261027 ZJH 选「训练机」却没配共享目录：灰、说去配；选回本机
    pPanel->chooseWhere(1);
    pump(50);
    expect(AppSettings::trainWhere() == QStringLiteral("shared") && !pPanel->state().bCanSend && pPanel->state().strSendWhy.contains(QStringLiteral("共享目录")),
           "shared training needs the shared folder", pPanel->state().strSendWhy);
    pPanel->chooseWhere(0);
    pump(50);
    expect(AppSettings::trainWhere() == QStringLiteral("local") && pPanel->state().bCanSend, "back to local", pPanel->state().strSendWhy);
    *pLineRunning = true;
    fnFocus(QStringLiteral("异常"));
    expect(!pPanel->state().bCanSend && pPanel->state().strSendWhy.contains(QStringLiteral("产线在跑")), "local training only while the line is stopped", pPanel->state().strSendWhy);
    *pLineRunning = false;
    fnFocus(QStringLiteral("异常"));
    // 20261027 ZJH ③ 送去本机训练：训练扣着——在途、拦启动、能放弃、不能再送
    expect(pPanel->pressSend(), "press send");
    quartz::test::FakeSisterCli* pFake = pCli.get();
    for (int i = 0; i < 100 && !(pFake->running() && !pFake->strJobDir.isEmpty()); ++i) pump(50);
    QString strGate;
    expect(pRunner->busy() && pRunner->blocksProduction(&strGate) && strGate.contains(QStringLiteral("本机正在训练")), "local training blocks production", strGate);
    expect(pPanel->state().bCanAbandon && !pPanel->state().bCanSend && !pPanel->state().strTrain.isEmpty(), "the page shows the job in flight", pPanel->state().strTrain);
    // 20261027 ZJH ④ 进度：作业目录里 5 / 10 轮
    quartz::test::writeJson(pFake->strJobDir + QStringLiteral("/status.json"),
                            QJsonObject{{QStringLiteral("state"), QStringLiteral("running")}, {QStringLiteral("epoch_current"), 5}, {QStringLiteral("epoch_total"), 10}});
    pRunner->pollNow();
    for (int i = 0; i < 100 && !pRunner->pollIdle(); ++i) pump(20);
    pump(50);
    expect(pPanel->state().strTrain.contains(QStringLiteral("50%")), "progress shows on the page", pPanel->state().strTrain);
    // 20261027 ZJH ⑤ 训完：评估一句、能部署
    pFake->releaseTrain();
    for (int i = 0; i < 200 && pRunner->busy(); ++i) pump(20);
    pump(50);
    s = pPanel->state();
    // 20261027 ZJH 评审 I7：只用良品训、评估里没有 NG 图——漏检照实说没法评估
    expect(s.bCanDeploy && s.strTrain.contains(QStringLiteral("漏检没法评估")) && s.strTrain.contains(QStringLiteral("误判 2")) && s.strTrain.contains(QStringLiteral("0.35")),
           "evaluation line after training", s.strTrain);
    expect(!pRunner->blocksProduction(&strGate), "production is free again");
    // 20261027 ZJH 换了配方：这一版是别的配方训的，不让部署（裁定 A4-6）
    const QString strRecipeName = pRig->sol.strName;
    pRig->sol.strName = strRecipeName + QStringLiteral("_other");
    fnFocus(QStringLiteral("异常"));
    expect(!pPanel->state().bCanDeploy && pPanel->state().strTrain.contains(QStringLiteral("换回那个配方")), "a model trained for another recipe is not deployable here", pPanel->state().strTrain);
    pRig->sol.strName = strRecipeName;
    fnFocus(QStringLiteral("异常"));
    // 20261027 ZJH ⑥ 部署：模型指进本配方 models/ 下的新包、上一版空；撤销回空、重做回来
    expect(pPanel->pressDeploy(), "press deploy");
    pump(100);
    const QString strDeployed = fnParam(QStringLiteral("异常"), QStringLiteral("modelDir"));
    expect(strDeployed.contains(QStringLiteral("/models/异常/")) && QFileInfo::exists(quartz::foundation::Paths::recipes() + QLatin1Char('/') + strDeployed + QStringLiteral("/manifest.json")),
           "deploy copies the package into the recipe and points the model at it", strDeployed);
    expect(fnParam(QStringLiteral("异常"), QStringLiteral("prevModelDir")).isEmpty() && !pPanel->state().bModelMissing && !pPanel->state().bCanDeploy, "no previous model yet; the page shows a model", pPanel->state().strModel);
    expect(pEd->undoRedoStep(true, &strMsg) && fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")).isEmpty(), "undo the deploy", strMsg);
    expect(pEd->undoRedoStep(false, &strMsg) && fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")) == strDeployed, "redo the deploy", strMsg);
    // 20261027 ZJH 评审 I8：撤销部署之后还能再部署——指回配方里那一份，不再拷一份
    expect(pEd->undoRedoStep(true, &strMsg) && fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")).isEmpty(), "undo the deploy again", strMsg);
    fnFocus(QStringLiteral("异常"));
    expect(pPanel->state().bCanDeploy && pPanel->state().strTrain.contains(QStringLiteral("没在用")), "a deployed-then-undone model can be deployed again", pPanel->state().strTrain);
    {
        QSignalSpy spyCommit(pEd, &FlowEditController::paramCommitted);   // 20261027 ZJH 评审 I1：部署走参数提交的尾巴（面板、另外两个窗口）
        expect(pPanel->pressDeploy(), "press deploy again");
        pump(100);
        expect(fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")) == strDeployed && spyCommit.count() >= 2, "redeploy points back without copying again",
               QString::number(spyCommit.count()));
        expect(!QFileInfo::exists(quartz::foundation::Paths::recipes() + QLatin1Char('/') + strDeployed + QStringLiteral("-2")), "no second copy");
    }
    // 20261027 ZJH ⑦ 导入一个交付包：模型指它、上一版 = 刚才部署的；「退回上一版」露、点了互换；撤销退回
    const QString strPkg2 = strRoot + QStringLiteral("/outside/anomaly_v2");
    quartz::test::writePackage(strPkg2, QStringLiteral("anomaly"));
    *pPick = strPkg2;
    expect(pPanel->pressImport(), "press import");
    pump(100);
    const QString strImported = fnParam(QStringLiteral("异常"), QStringLiteral("modelDir"));
    expect(strImported.endsWith(QStringLiteral("/anomaly_v2")) && fnParam(QStringLiteral("异常"), QStringLiteral("prevModelDir")) == strDeployed, "import deploys and remembers the previous", strImported);
    s = pPanel->state();
    expect(s.bCanRollback && s.strRollback.contains(QFileInfo(strDeployed).fileName()), "rollback offers the previous model", s.strRollback);
    expect(pPanel->pressRollback(), "press rollback");
    pump(100);
    expect(fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")) == strDeployed && fnParam(QStringLiteral("异常"), QStringLiteral("prevModelDir")) == strImported, "rollback swaps current and previous");
    expect(pEd->undoRedoStep(true, &strMsg) && fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")) == strImported, "undo the rollback", strMsg);
    // 20261027 ZJH ⑧ 导入种类不对的包：拒，模型不动
    const QString strPkgCls = strRoot + QStringLiteral("/outside/cls_v1");
    quartz::test::writePackage(strPkgCls, QStringLiteral("classify"));
    *pPick = strPkgCls;
    expect(pPanel->pressImport(), "press import (wrong kind)");
    pump(100);
    expect(fnParam(QStringLiteral("异常"), QStringLiteral("modelDir")) == strImported && pPanel->state().strMessage.contains(QStringLiteral("classify")), "a package of the wrong kind is refused", pPanel->state().strMessage);
    // 20261027 ZJH ⑨ 再送一单、放弃：写 stop、不再往下评估打包；姊妹进程退了之前照样拦启动
    fnFocus(QStringLiteral("异常"));
    expect(pPanel->pressSend(), "press send again");
    for (int i = 0; i < 100 && !(pFake->running() && pFake->lstCalls.last().value(0) == QStringLiteral("--train-new")); ++i) pump(50);
    const int nCalls = static_cast<int>(pFake->lstCalls.size());
    expect(pPanel->pressAbandon(), "press abandon");
    pump(50);
    expect(QFile::exists(pFake->strJobDir + QStringLiteral("/stop")) && !pRunner->busy() && pRunner->blocksProduction(&strGate), "abandon writes stop and keeps blocking until the process exits");
    pFake->releaseTrain();
    for (int i = 0; i < 100 && pFake->running(); ++i) pump(20);
    pump(50);
    expect(!pRunner->blocksProduction(&strGate) && pFake->lstCalls.size() == nCalls, "after the process exits nothing more runs and production is free");
    // 20261027 ZJH ⑩ 分类：「送去标注」——样本够了起一个标注工程（类别在姊妹项目里标）
    fnFill(QStringLiteral("分类"), 10, 10);
    fnFocus(QStringLiteral("分类"));
    s = pPanel->state();
    expect(!s.bAnomaly && s.bCanSend, "classify offers send-to-label", s.strSendWhy);
    expect(pPanel->pressSend(), "press send to label");
    for (int i = 0; i < 100 && pRunner->labelBusy(); ++i) pump(20);
    pump(50);
    expect(pFake->lstCalls.last().contains(QStringLiteral("classification")) && pPanel->state().strTrain.contains(QStringLiteral("标注工程建好了")), "a label project is created", pPanel->state().strTrain);
    // 20261027 ZJH ⑪ 操作员：送、导入都灰
    PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);
    pump(50);
    expect(!pPanel->state().bCanSend && !pPanel->state().bCanImport && !pPanel->state().bCanSettings, "greyed for an operator (settings too)", pPanel->state().strSendWhy);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pump(50);
    return g_nFails == 0 ? 0 : 1;
}

// 20261029 ZJH P3 终审修 F2（用户 10-29「新加工具只能在末尾，不能在中插入」）场景 splice：
// 台架流程 图像源 → 形状匹配 → 几何运算 → {卡尺, 斑点} → 判定
int scenarioSplice(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261029 ZJH 编辑器
    const auto draft = [pEd]() -> const qv::Flow& { return pEd->draftModel().flow(); };   // 20261029 ZJH 草稿流程
    QString strWhy;   // 20261029 ZJH 拒绝的原因
    const QString strSrc = QStringLiteral("图像源");
    const QString strShape = QStringLiteral("形状匹配");
    const QString strFix = QStringLiteral("几何运算");
    const QString strCal = QStringLiteral("卡尺");
    const QString strBlob = QStringLiteral("斑点");
    // 20261029 ZJH ① 插在一条链中间（出图的预处理）：图像源 → 预处理 → 形状匹配，原位换线（形状匹配的前驱只有它）、形状匹配改读预处理的图
    // 20261029 ZJH 形状匹配原来读的图（有效值：没写按规格缺省——跨过一次应用再撤销时命令把旧有效值显式写回，比字面会误报）
    const auto fnEffImg = [pRig, pEd](const QString& strNode) {
        const qv::FlowNode* p = pEd->draftModel().flow().node(strNode);   // 20261029 ZJH 草稿里的节点
        return p ? quartz::ui::effectiveImageFrom(pRig->registry, *p) : QString();
    };
    const QString strShapeImg0 = fnEffImg(strShape);
    const QString strPre = pEd->insertTool(QStringLiteral("Preprocess"), QStringLiteral("预处理"), strSrc, &strWhy);
    pump(150);
    expect(!strPre.isEmpty(), "preprocess inserted", strWhy);
    expect(draft().predecessors(strShape) == QStringList{strPre}, "the old successor now hangs below the new tool (in place)",
           draft().predecessors(strShape).join(QLatin1Char(',')));
    expect(draft().predecessors(strPre) == QStringList{strSrc} && !pRig->draftEdge(strSrc, strShape), "anchor -> new, the old anchor -> successor edge is gone");
    expect(pEd->draftModel().imageInputOf(strShape) == strPre + QStringLiteral(".image"), "the successor reads the new tool's output image",
           pEd->draftModel().imageInputOf(strShape));
    expect(pRig->liveEdge(strSrc, strPre) && pRig->liveEdge(strPre, strShape) && !pRig->liveEdge(strSrc, strShape), "the splice reaches the solution");
    // 20261029 ZJH ② 一步撤销全回去（线、图）；重做再来
    pEd->undoRedo(true);
    pump(150);
    expect(draft().node(strPre) == nullptr && pRig->draftEdge(strSrc, strShape) && fnEffImg(strShape) == strShapeImg0,
           "one undo restores the edge and the image input", fnEffImg(strShape) + QStringLiteral(" vs ") + strShapeImg0);
    expect(pRig->liveEdge(strSrc, strShape) && pRig->live().node(strPre) == nullptr, "undo reaches the solution");
    pEd->undoRedo(false);
    pump(150);
    expect(pRig->draftEdge(strPre, strShape) && !pRig->draftEdge(strSrc, strShape), "redo splices again");
    // 20261029 ZJH ③ 锚点分了两支：新工具（不出图的卡尺）接管两个后继；后继读的图不变
    const QString strCalImg0 = fnEffImg(strCal);   // 20261029 ZJH 卡尺原来读的图（有效值）
    const QString strCal2 = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strFix, &strWhy);
    pump(150);
    expect(!strCal2.isEmpty(), "caliper inserted below a fan-out", strWhy);
    expect(draft().predecessors(strCal) == QStringList{strCal2} && draft().predecessors(strBlob) == QStringList{strCal2},
           "the new tool takes over both successors");
    expect(!pRig->draftEdge(strFix, strCal) && !pRig->draftEdge(strFix, strBlob) && draft().predecessors(strCal2) == QStringList{strFix}, "anchor keeps only the new tool");
    expect(fnEffImg(strCal) == strCalImg0, "a tool without an output image leaves the successor's image alone", fnEffImg(strCal));
    // 20261029 ZJH ③b 汇合处原位换线：判定的前驱是 {卡尺, 斑点}，插在卡尺后面——新工具占卡尺原来的下标（首前驱定基准与连图继承，追加到末尾就换了首前驱）
    const QString strJudge = QStringLiteral("判定");
    expect(draft().predecessors(strJudge).first() == strCal, "judge's first predecessor is the caliper before the insert", draft().predecessors(strJudge).join(QLatin1Char(',')));
    const QString strMid = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strCal, &strWhy);
    pump(150);
    expect(!strMid.isEmpty() && draft().predecessors(strJudge) == QStringList{strMid, strBlob}, "the new tool takes the caliper's place among judge's predecessors",
           draft().predecessors(strJudge).join(QLatin1Char(',')));
    // 20261029 ZJH ④ 并列分支（右键「插入并列分支」那条路）：不接管
    const QString strSide = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strShape, &strWhy, true);
    pump(150);
    expect(!strSide.isEmpty() && draft().predecessors(strSide) == QStringList{strShape} && draft().predecessors(strFix) == QStringList{strShape},
           "a branch insert hangs beside the old successor", strWhy);
    // 20261029 ZJH ⑤ 条件后面：新开一支（条件的支由工作区挑，不接管）
    const QString strCond = pEd->insertTool(QStringLiteral("Condition"), QStringLiteral("条件"), QStringLiteral("判定"), &strWhy);
    const QString strSendA = pEd->insertTool(QStringLiteral("SendResult"), QStringLiteral("发送结果"), strCond, &strWhy);
    const QString strSendB = pEd->insertTool(QStringLiteral("SendResult"), QStringLiteral("发送结果"), strCond, &strWhy);
    pump(150);
    expect(!strSendB.isEmpty() && draft().predecessors(strSendA) == QStringList{strCond} && draft().predecessors(strSendB) == QStringList{strCond},
           "inserting after a condition opens another branch", strWhy);
    // 20261029 ZJH ⑥ 拖放落点：方框上 = 它；两个方框之间的空隙 = 上面那个；上方没有方框的空白 = 空（插到最后）
    ToolFlowView* pView = pEd->toolFlowView();   // 20261029 ZJH 工具流程面板
    const QRectF rcPre = pView->boxOf(strPre);     // 20261029 ZJH 预处理的方框
    const QRectF rcShape = pView->boxOf(strShape);  // 20261029 ZJH 形状匹配的方框（在它正下方）
    expect(!rcPre.isEmpty() && rcShape.top() > rcPre.bottom(), "preprocess sits above shape match");
    const QPointF ptGap(rcPre.center().x(), (rcPre.bottom() + rcShape.top()) / 2.0);   // 20261029 ZJH 两者之间的空隙
    expect(pView->insertAnchorAt(rcShape.center()) == strShape, "a drop on a box anchors on it", pView->insertAnchorAt(rcShape.center()));
    expect(pView->insertAnchorAt(ptGap) == strPre, "a drop in the gap anchors on the box above", pView->insertAnchorAt(ptGap));
    const QRectF rcSrc = pView->boxOf(strSrc);     // 20261029 ZJH 图像源（最上面那个）
    expect(pView->insertAnchorAt(QPointF(rcSrc.center().x(), rcSrc.top() - 10.0)).isEmpty(), "above the first box: no anchor (append)");
    // 20261029 ZJH 流程侧面远处的空白（上方没有方框压着）：也是插到最后
    expect(pView->insertAnchorAt(QPointF(rcShape.right() + 3000.0, rcShape.center().y())).isEmpty(), "far to the side: no anchor (append)");
    // 20261029 ZJH 拖进空隙落下：插在预处理与形状匹配之间
    pView->dropToolAt(QStringLiteral("Blob"), ptGap);
    pump(150);
    const QStringList lstPredShape = draft().predecessors(strShape);   // 20261029 ZJH 形状匹配此刻的前驱
    expect(lstPredShape.size() == 1 && lstPredShape.first() != strPre && draft().predecessors(lstPredShape.first()) == QStringList{strPre},
           "a drop in the gap lands between the two boxes", lstPredShape.join(QLatin1Char(',')));
    return g_nFails == 0 ? 0 : 1;
}

// 20261029 ZJH 审核 A8-3 场景 groupinsert：组 {卡尺, 斑点, 判定}（判定不吃图不出图）。点群组框（画布选的是有图的成员）后工具库双击插入——
// 新工具接在群组拓扑序最后一个成员（判定）之后，与右键 / 拖放落在群组框上同口径；成员之间的线不动、群组照样收成一个框
int scenarioGroupInsert(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261029 ZJH 编辑器
    ToolFlowView* pView = pEd->toolFlowView();       // 20261029 ZJH 工具流程面板
    const QString strCal = QStringLiteral("卡尺");    // 20261029 ZJH 成员 1（吃图）
    const QString strBlob = QStringLiteral("斑点");   // 20261029 ZJH 成员 2（吃图）
    const QString strJudge = QStringLiteral("判定");  // 20261029 ZJH 成员 3（不吃图不出图，拓扑序最后）
    pump(100);
    // 20261029 ZJH ① 组合三个
    expect(pView->clickNode(strCal) && pView->ctrlClickNode(strBlob) && pView->ctrlClickNode(strJudge) && pView->groupSelection(), "group caliper, blob and judge");
    pump(200);
    const QString strGroup = qv::groupOf(pRig->live(), strJudge);   // 20261029 ZJH 群组名
    expect(!strGroup.isEmpty() && pView->isGroup(strGroup), "the group collapses into one box", strGroup);
    // 20261029 ZJH ② 点群组框：画布选一个有图的成员（不是判定）
    expect(pView->clickNode(strGroup), "click the group box");
    pump(100);
    const QString strFocus = pEd->currentNode();   // 20261029 ZJH 画布此刻选中的成员
    expect(strFocus == strCal || strFocus == strBlob, "the canvas selects a member with an image", strFocus);
    // 20261029 ZJH ③ 工具库双击「斑点」：插在群组之后（判定后面），不夹进成员之间
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());   // 20261029 ZJH 工具库
    expect(pBox != nullptr && pBox->activateTool(QStringLiteral("Blob")), "double-click a library tool with the group selected");
    pump(200);
    const QString strNew = pEd->currentNode();   // 20261029 ZJH 插入后选中的就是新工具
    const qv::Flow& flow = pEd->draftModel().flow();   // 20261029 ZJH 草稿流程
    expect(!strNew.isEmpty() && strNew != strFocus && flow.predecessors(strNew) == QStringList{strJudge}, "the new tool hangs after the group's last member",
           strNew + QStringLiteral(" <- ") + flow.predecessors(strNew).join(QLatin1Char(',')));
    expect(pRig->draftEdge(strCal, strJudge) && pRig->draftEdge(strBlob, strJudge), "the members keep their edges to each other");
    expect(qv::groupOf(pRig->live(), strNew).isEmpty(), "the new tool is not a member");
    expect(pView->isGroup(strGroup), "the group still collapses into one box", pView->shownNodes().join(QLatin1Char(',')));
    expect(pView->hasEdge(strGroup, strNew), "the flow draws group box -> new tool");
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 A8-2（用户拍板：删中间工具自动接回，与插入对称）场景 unsplice：
// 台架流程 图像源 → 形状匹配 → 几何运算 → {卡尺, 斑点} → 判定
int scenarioUnsplice(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261029 ZJH 编辑器
    ToolFlowView* pView = pEd->toolFlowView();       // 20261029 ZJH 工具流程面板
    const auto draft = [pEd]() -> const qv::Flow& { return pEd->draftModel().flow(); };   // 20261029 ZJH 草稿流程
    const auto fnBranch = [](const qv::Flow& flow, const QString& a, const QString& b) -> QString {   // 20261029 ZJH 某条边的分支标记（没有边 = "<none>"）
        for (const qv::FlowEdge& e : flow.edges) {   // 20261029 ZJH 逐条找
            if (e.strFrom == a && e.strTo == b) return e.strBranch;   // 20261029 ZJH 找到
        }
        return QStringLiteral("<none>");   // 20261029 ZJH 没有这条边
    };
    QString strWhy;   // 20261029 ZJH 拒绝的原因
    const QString strSrc = QStringLiteral("图像源");
    const QString strShape = QStringLiteral("形状匹配");
    const QString strCal = QStringLiteral("卡尺");
    const QString strBlob = QStringLiteral("斑点");
    const QString strJudge = QStringLiteral("判定");
    // 20261029 ZJH ① 定位链中间插一个预处理再删掉：图像源 → 预处理 → 形状匹配 → 删预处理 → 形状匹配接回图像源（首前驱 = 图像源、读它的图）
    const QString strPre = pEd->insertTool(QStringLiteral("Preprocess"), QStringLiteral("预处理"), strSrc, &strWhy);   // 20261029 ZJH 插
    pump(150);
    expect(!strPre.isEmpty() && draft().predecessors(strShape) == QStringList{strPre}, "preprocess spliced in", strWhy);
    expect(pEd->deleteNodes({strPre}, &strWhy), "delete the preprocess", strWhy);   // 20261029 ZJH 删
    pump(200);
    expect(draft().predecessors(strShape) == QStringList{strSrc}, "the successor is reconnected to the deleted tool's predecessor",
           draft().predecessors(strShape).join(QLatin1Char(',')));
    expect(pEd->draftModel().imageInputOf(strShape) == strSrc + QStringLiteral(".image"), "the successor reads the predecessor's image",
           pEd->draftModel().imageInputOf(strShape));
    expect(pRig->liveEdge(strSrc, strShape) && pRig->live().node(strPre) == nullptr, "the reconnection reaches the solution");
    expect(pView->hasEdge(strSrc, strShape), "the flow draws the reconnected edge");
    // 20261029 ZJH ② 一步撤销完全复原（节点、两条线、输入图），没有多出一条图像源 → 形状匹配；重做再接回
    pEd->undoRedo(true);
    pump(200);
    expect(draft().node(strPre) != nullptr && draft().predecessors(strShape) == QStringList{strPre} && draft().predecessors(strPre) == QStringList{strSrc}
               && !pRig->draftEdge(strSrc, strShape),
           "one undo restores the tool and both edges", draft().predecessors(strShape).join(QLatin1Char(',')));
    expect(pEd->draftModel().imageInputOf(strShape) == strPre + QStringLiteral(".image"), "one undo restores the image input", pEd->draftModel().imageInputOf(strShape));
    expect(pRig->liveEdge(strPre, strShape) && !pRig->liveEdge(strSrc, strShape), "undo reaches the solution");
    pEd->undoRedo(false);
    pump(200);
    expect(draft().node(strPre) == nullptr && draft().predecessors(strShape) == QStringList{strSrc}, "redo deletes and reconnects again");
    // 20261029 ZJH ③ 汇合处原位接回：判定的前驱 {卡尺, 斑点}，插在卡尺后面再删——判定的首前驱回到卡尺（不是被追加到末尾）
    const QString strMid = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strCal, &strWhy);   // 20261029 ZJH 卡尺 → 新 → 判定
    pump(150);
    expect(!strMid.isEmpty() && draft().predecessors(strJudge) == (QStringList{strMid, strBlob}), "the new tool sits in the caliper's place", strWhy);
    expect(pEd->deleteNodes({strMid}, &strWhy), "delete the middle tool", strWhy);
    pump(200);
    expect(draft().predecessors(strJudge) == (QStringList{strCal, strBlob}), "the merge gets the caliper back in the same place (first predecessor keeps the base)",
           draft().predecessors(strJudge).join(QLatin1Char(',')));
    // 20261029 ZJH ④ 多前驱：判定（前驱 卡尺、斑点）后面接一个工具，删判定——它接回两个前驱，首前驱是卡尺（判定的首前驱）、斑点追加在后
    const QString strAfter = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strJudge, &strWhy);   // 20261029 ZJH 判定 → 新
    pump(150);
    expect(!strAfter.isEmpty() && draft().predecessors(strAfter) == QStringList{strJudge}, "a tool after the judge", strWhy);
    expect(pEd->deleteNodes({strJudge}, &strWhy), "delete the judge", strWhy);
    pump(200);
    expect(draft().predecessors(strAfter) == (QStringList{strCal, strBlob}), "every predecessor of the deleted tool is reconnected, the first one in place",
           draft().predecessors(strAfter).join(QLatin1Char(',')));
    pEd->undoRedo(true);   // 20261029 ZJH 撤回删判定
    pump(200);
    expect(draft().predecessors(strAfter) == QStringList{strJudge} && draft().predecessors(strJudge) == (QStringList{strCal, strBlob}),
           "undo restores the judge with its predecessors", draft().predecessors(strAfter).join(QLatin1Char(',')));
    // 20261029 ZJH ⑤ 条件默认支下挂一条链：条件 →(默认)→ 甲 → 乙，删甲——乙接回条件、仍在默认支上
    const QString strGate = pEd->insertTool(QStringLiteral("Condition"), QStringLiteral("条件"), strShape, &strWhy, true);   // 20261029 ZJH 条件挂在形状匹配旁边
    const QString strA = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strGate, &strWhy);                 // 20261029 ZJH 条件 → 甲
    pump(150);
    expect(!strGate.isEmpty() && !strA.isEmpty() && pEd->addBranch(strGate, strA, true, &strWhy), "hang a tool on the default branch", strWhy);   // 20261029 ZJH 改挂默认支
    const QString strB = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strA, &strWhy);   // 20261029 ZJH 甲 → 乙
    pump(150);
    expect(!strB.isEmpty() && draft().predecessors(strB) == QStringList{strA}, "a second tool below it", strWhy);
    expect(pEd->deleteNodes({strA}, &strWhy), "delete the tool on the default branch", strWhy);
    pump(200);
    expect(fnBranch(draft(), strGate, strB) == QLatin1String(qv::kBranchElse), "the reconnected edge keeps the default branch label", fnBranch(draft(), strGate, strB));
    expect(fnBranch(pRig->live(), strGate, strB) == QLatin1String(qv::kBranchElse), "the branch label reaches the solution", fnBranch(pRig->live(), strGate, strB));
    // 20261029 ZJH ⑥ 删条件本身：它的支不接回（照旧）——乙没有前驱，也没被接到形状匹配上
    expect(pEd->deleteNodes({strGate}, &strWhy), "delete the condition", strWhy);
    pump(200);
    expect(draft().predecessors(strB).isEmpty(), "a deleted condition's branches are not reconnected", draft().predecessors(strB).join(QLatin1Char(',')));
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 A8-1 场景 wsswitch：工作区行内输入框开着时换了工具——
// ① 敲了数没回车就换工具：输入框当场关掉（半截值不提交）、工作区马上换成新工具；之后的回车不把给旧工具的值写进新工具；
// ② 输入框里是非法文字（空）失焦——Qt 不发 editingFinished、框一直开着——再换工具，工作区照样换成新工具（不卡在旧页签上）
int scenarioWsSwitch(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261029 ZJH 编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261029 ZJH 被测：工具工作区
    if (!pWs) return g_nFails + 1;                   // 20261029 ZJH 没有工作区做不下去
    QWidget* pWsW = pEd->workspaceWidget();          // 20261029 ZJH 工作区做成可见顶层窗口（numberEditing 按可见算，不上屏恒假）
    pWsW->setParent(nullptr);
    pWsW->resize(900, 640);
    pWsW->show();
    pump(100);
    QString strWhy;   // 20261029 ZJH 拒绝原因
    const QString strCal1 = QStringLiteral("卡尺");   // 20261029 ZJH 旧工具
    // 20261029 ZJH 第二把卡尺：与第一把同类型、页签同名同键（缺陷正是「按新工具找到同名页签就写进去」）
    const QString strCal2 = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("几何运算"), &strWhy, true);
    expect(!strCal2.isEmpty() && strCal2 != strCal1, "insert a second caliper", strWhy);
    // 20261103 ZJH 新建卡尺缺省是自动找边（阈值 / σ 页签藏着）：切成与第一把相同的阈值档 + 边对，两把的页签才同名同键（本场景的前提）
    expect(pEd->setParamValue(strCal2, QStringLiteral("method"), QStringLiteral("threshold"), &strWhy)
               && pEd->setParamValue(strCal2, QStringLiteral("mode"), QStringLiteral("pairs"), &strWhy),
           "the second caliper uses the same threshold pairs as the first", strWhy);
    pump(100);
    pEd->focusNode(QString::fromLatin1(kSt), strCal1);   // 20261029 ZJH 选中第一把卡尺
    pump(80);
    expect(pWs->model().strNode == strCal1 && pWs->nameText().contains(strCal1), "the workspace shows caliper 1", pWs->nameText());
    // 20261029 ZJH 第一个数值页签：取它的键、步长、范围，造一个与两把卡尺现值都不同的新值
    QString strTab, strKey;   // 20261029 ZJH 页签标识、参数键
    double dNew = 0.0;        // 20261029 ZJH 要敲进去的值
    for (const WsParamTab& t : pWs->model().vecParams) {   // 20261029 ZJH 找第一个数值页签
        if (t.eKind != WsTabKind::Number || !strTab.isEmpty()) continue;   // 20261029 ZJH 只要第一个
        strTab = t.tabId();
        strKey = t.strKey;
        const double dStep = t.dStep > 0.0 ? t.dStep : 1.0;   // 20261029 ZJH 步长（没给按 1）
        dNew = t.dValue + dStep;                               // 20261029 ZJH 往上一步
        if (t.bHasRange && dNew > t.dMax) dNew = t.dValue - dStep;   // 20261029 ZJH 顶到上限就往下一步
    }
    expect(!strTab.isEmpty(), "caliper 1 has a numeric tab");
    if (strTab.isEmpty()) return g_nFails;   // 20261029 ZJH 没有数值页签做不下去
    const QString strBefore1 = pRig->liveParam(strCal1, strKey);   // 20261029 ZJH 两把卡尺此刻的值
    const QString strBefore2 = pRig->liveParam(strCal2, strKey);
    // ---- ① 敲了数没回车就换工具 ----
    expect(pWs->beginNumberEdit(strTab, QString::number(dNew, 'g', 12)), "open the inline editor on caliper 1 with a new value typed");
    expect(pWs->numberEditing(), "the inline editor is open");
    pEd->focusNode(QString::fromLatin1(kSt), strCal2);   // 20261029 ZJH 没回车就换到第二把卡尺（双击卡片 / 点工具流程同一条路）
    pump(80);
    expect(pWs->nameText().contains(strCal2), "switching tools while typing shows the new tool right away (not the old tabs)", pWs->nameText());
    expect(pWs->inlineEditor() == nullptr, "the inline editor of the old tool is closed on the switch", pWs->inlineEditor() ? QStringLiteral("still open") : QString());
    if (QWidget* pInline = pWs->inlineEditor()) {   // 20261029 ZJH 修好之前框还开着：照用户那样按回车，看值写到哪
        QKeyEvent evRet(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);   // 20261029 ZJH 回车
        QCoreApplication::sendEvent(pInline, &evRet);
    }
    pump(100);
    expect(pRig->liveParam(strCal2, strKey) == strBefore2, "the new tool is not written with the value typed for the old one",
           strBefore2 + QStringLiteral(" -> ") + pRig->liveParam(strCal2, strKey));
    expect(pRig->liveParam(strCal1, strKey) == strBefore1, "the old tool is not written with the half-typed value",
           strBefore1 + QStringLiteral(" -> ") + pRig->liveParam(strCal1, strKey));
    // ---- ② 非法文字失焦后换工具 ----
    pEd->focusNode(QString::fromLatin1(kSt), strCal1);   // 20261029 ZJH 回到第一把卡尺
    pump(80);
    expect(pWs->nameText().contains(strCal1) && !pWs->nameText().contains(strCal2), "back on caliper 1", pWs->nameText());
    expect(pWs->beginNumberEdit(strTab, QString()), "open the inline editor with nothing in it");
    if (QWidget* pInline = pWs->inlineEditor()) pInline->clearFocus();   // 20261029 ZJH 失焦：空串过不了校验器，Qt 不发 editingFinished
    pump(50);
    expect(pWs->numberEditing(), "an empty inline editor stays open after losing focus (precondition)");
    pEd->focusNode(QString::fromLatin1(kSt), strCal2);   // 20261029 ZJH 换到第二把卡尺
    pump(80);
    expect(pWs->nameText().contains(strCal2), "after an invalid edit lost focus, switching tools still shows the new tool", pWs->nameText());
    expect(pWs->inlineEditor() == nullptr, "the stuck inline editor is closed on the switch");
    expect(pRig->liveParam(strCal1, strKey) == strBefore1 && pRig->liveParam(strCal2, strKey) == strBefore2, "neither caliper is written",
           pRig->liveParam(strCal1, strKey) + QStringLiteral(" / ") + pRig->liveParam(strCal2, strKey));
    // ---- ③ 同一工具刷新时输入框照旧存活（C2 不回退）、回车写进开框时的那把卡尺 ----
    expect(pWs->beginNumberEdit(strTab, QString::number(dNew, 'g', 12)), "open the inline editor on caliper 2");
    const QString strBlobKey = firstFieldDouble(pRig->registry, QStringLiteral("Blob"));   // 20261029 ZJH 别处改一个参数 = 一次刷新
    if (!strBlobKey.isEmpty()) {
        const qv::FlowNode* pB = pRig->live().node(QStringLiteral("斑点"));
        pEd->setParamValue(QStringLiteral("斑点"), strBlobKey, (pB ? pB->params.value(strBlobKey).toDouble() : 0.0) + 1.0, &strWhy);
    }
    pump(100);
    expect(pWs->numberEditing(), "the inline editor survives a refresh of the same tool");
    if (QWidget* pInline = pWs->inlineEditor()) {   // 20261029 ZJH 回车交值
        QKeyEvent evRet(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(pInline, &evRet);
    }
    pump(150);
    expect(pRig->liveParam(strCal2, strKey) != strBefore2, "Enter commits to the tool the editor was opened on", pRig->liveParam(strCal2, strKey));
    expect(pRig->liveParam(strCal1, strKey) == strBefore1, "the other caliper is untouched", pRig->liveParam(strCal1, strKey));
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 P3b2 场景 wsdefer：工作区「推迟」的两处——
// ① 同一工具有推迟的重建（行内输入开着时别处改了它的参数）时再双击数值：新输入框要开在重建后露着的页签上。
//    修前 beginNumberEdit 先取页签、再 cancelNumberEdit（里面补做推迟的重建，把刚取的页签藏起来等删），新框挂在藏着的旧页签上看不见，双击像没反应；
// ② 文字页签双击后推迟一拍才开框：那一拍到来之前换了工具（同类型、同名页签）就放弃。
//    修前推迟后按「此刻的模型」找同名页签，框开到新工具上、回车把字写进新工具；
// ③ 文字页签与①同一个坑：数值输入开着、同一工具的重建被推迟时双击文字，editTextValue 也是先取页签再收旧框，新框挂在藏起来的旧页签上
int scenarioWsDefer(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    // 20261029 ZJH 两个颜色识别挂在图像源下：同类型，都有「teachName」文字页签（缺陷正是「按新工具找到同名页签」）
    expect(pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef* pSt = sol.station(QString::fromLatin1(kSt));   // 20261029 ZJH 唯一的检测工位
        pSt->flow.nodes << mk(QStringLiteral("颜色"), QStringLiteral("ColorRecognize")) << mk(QStringLiteral("颜色2"), QStringLiteral("ColorRecognize"));   // 20261029 ZJH 两个同类型工具
        pSt->flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("颜色")} << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("颜色2")};   // 20261029 ZJH 都读图像源
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261029 ZJH 编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261029 ZJH 被测：工具工作区
    if (!pWs) return g_nFails + 1;                   // 20261029 ZJH 没有工作区做不下去
    AppSettings::setAutoRunOnChange(false);          // 20261029 ZJH 改值不触发自动重跑（没有图）
    QWidget* pWsW = pEd->workspaceWidget();          // 20261029 ZJH 工作区做成可见顶层窗口（numberEditing 按可见算，不上屏恒假）
    pWsW->setParent(nullptr);
    pWsW->resize(900, 640);
    pWsW->show();
    pump(100);
    QString strWhy;   // 20261029 ZJH 拒绝原因
    // ---- ① 推迟的重建 + 再双击数值 ----
    const QString strCal = QStringLiteral("卡尺");   // 20261029 ZJH 被改的工具
    pEd->focusNode(QString::fromLatin1(kSt), strCal);   // 20261029 ZJH 选中卡尺
    pump(80);
    QString strTab, strKey;   // 20261029 ZJH 第一个数值页签的标识、参数键
    double dNew = 0.0;        // 20261029 ZJH 别处要写进去的新值
    for (const WsParamTab& t : pWs->model().vecParams) {   // 20261029 ZJH 找第一个数值页签
        if (t.eKind != WsTabKind::Number || !strTab.isEmpty()) continue;   // 20261029 ZJH 只要第一个
        strTab = t.tabId();
        strKey = t.strKey;
        const double dStep = t.dStep > 0.0 ? t.dStep : 1.0;   // 20261029 ZJH 步长（没给按 1）
        dNew = t.dValue + dStep;                               // 20261029 ZJH 往上一步
        if (t.bHasRange && dNew > t.dMax) dNew = t.dValue - dStep;   // 20261029 ZJH 顶到上限就往下一步
    }
    expect(!strTab.isEmpty(), "the caliper has a numeric tab");
    if (strTab.isEmpty()) return g_nFails;   // 20261029 ZJH 没有数值页签做不下去
    expect(pWs->beginNumberEdit(strTab, QStringLiteral("1")), "open the inline editor on the caliper");
    expect(pWs->numberEditing(), "the inline editor is open (precondition)");
    const int nRebuild0 = pWs->rebuildCount();   // 20261029 ZJH 别处改值之前的重建次数
    expect(pEd->setParamValue(strCal, strKey, dNew, &strWhy), "another place changes this caliper's value while typing", strWhy);   // 20261029 ZJH 同一工具刷新
    pump(100);
    expect(pWs->numberEditing() && pWs->rebuildCount() == nRebuild0, "the rebuild of the same tool is deferred while typing (precondition)",
           QString::number(pWs->rebuildCount()) + QStringLiteral(" vs ") + QString::number(nRebuild0));
    // 20261029 ZJH 再双击这个值（与 WsValueLabel 双击同一条路）：先收掉旧框、补做推迟的重建，再在露着的新页签上开框
    expect(pWs->beginNumberEdit(strTab, QStringLiteral("2")), "double-click the value again");
    pump(50);
    expect(pWs->numberEditing(), "the new inline editor is visible (opened on the live tab, not on the tab the deferred rebuild hides)");
    QWidget* pInlineNum = pWs->inlineEditor();   // 20261029 ZJH 新开的框
    expect(pInlineNum && pInlineNum->parentWidget() && !pInlineNum->parentWidget()->isHidden(), "the editor sits on a tab that is not hidden");
    pWs->cancelNumberEdit();   // 20261029 ZJH 收掉（不提交）
    pump(50);
    // ---- ② 文字页签双击后、推迟的那一拍之前换了工具 ----
    const QString strColor1 = QStringLiteral("颜色");    // 20261029 ZJH 双击的工具
    const QString strColor2 = QStringLiteral("颜色2");   // 20261029 ZJH 换到的工具（同名页签）
    const QString strTextKey = QStringLiteral("teachName");   // 20261029 ZJH 文字页签
    // 20261029 ZJH 双击某个露着的文字页签的值（重建后旧页签只是藏起来等删：取没藏的那个）
    auto fnDoubleClickText = [pWs, strTextKey]() -> bool {
        for (QWidget* pTab : pWs->findChildren<QWidget*>(QStringLiteral("param:") + strTextKey)) {   // 20261029 ZJH 同名页签（新旧都在）
            if (pTab->isHidden()) continue;                                                           // 20261029 ZJH 藏着的是等删的旧页签
            QLabel* pVal = pTab->findChild<QLabel*>(QStringLiteral("wsValue"));                        // 20261029 ZJH 值标签（WsValueLabel）
            if (!pVal) return false;                                                                  // 20261029 ZJH 没找到值标签
            const QPointF ptLocal(5.0, 5.0);                                                          // 20261029 ZJH 点在标签里
            QMouseEvent ev(QEvent::MouseButtonDblClick, ptLocal, pVal->mapToGlobal(ptLocal), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(pVal, &ev);   // 20261029 ZJH 直接发给标签（不经系统光标）
            return true;                              // 20261029 ZJH 双击了
        }
        return false;   // 20261029 ZJH 没有露着的这个页签
    };
    pEd->focusNode(QString::fromLatin1(kSt), strColor1);   // 20261029 ZJH 选中第一个颜色识别
    pump(80);
    const QString strBefore2 = pRig->liveParam(strColor2, strTextKey);   // 20261029 ZJH 第二个此刻的文字
    expect(fnDoubleClickText(), "double-click the text value of color 1");
    pEd->focusNode(QString::fromLatin1(kSt), strColor2);   // 20261029 ZJH 推迟的那一拍之前换到第二个（同步换模型、当场重建）
    pump(80);
    expect(pWs->model().strNode == strColor2, "the workspace now shows color 2 (precondition)", pWs->model().strNode);
    expect(pWs->inlineEditor() == nullptr, "a text edit double-clicked on the old tool is dropped once the tool changed",
           pWs->inlineEditor() ? QStringLiteral("an editor opened") : QString());
    if (auto* pLine = qobject_cast<QLineEdit*>(pWs->inlineEditor())) {   // 20261029 ZJH 修好之前框开着：照用户那样敲字回车，看写到哪
        pLine->setText(QStringLiteral("写错了"));
        QKeyEvent evRet(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);   // 20261029 ZJH 回车
        QCoreApplication::sendEvent(pLine, &evRet);
    }
    pump(100);
    expect(pRig->liveParam(strColor2, strTextKey) == strBefore2, "the new tool is not written with text typed after a double-click on the old tool",
           strBefore2 + QStringLiteral(" -> ") + pRig->liveParam(strColor2, strTextKey));
    // 20261029 ZJH 没换工具时照常：双击第二个的文字，推迟一拍后框开在露着的页签上
    expect(fnDoubleClickText(), "double-click the text value of color 2");
    pump(80);
    expect(pWs->numberEditing(), "without a switch the text editor opens after the deferred tick");
    pWs->cancelNumberEdit();   // 20261029 ZJH 收掉（不提交）
    pump(50);
    expect(pRig->liveParam(strColor2, strTextKey) == strBefore2, "cancelling writes nothing", pRig->liveParam(strColor2, strTextKey));
    // ---- ③ 文字页签与①同理：数值输入开着、同一工具的重建被推迟时双击文字，框也要开在重建后露着的页签上 ----
    expect(pWs->beginNumberEdit(QStringLiteral("cells"), QStringLiteral("7")), "open the number editor on color 2's cells");
    const int nRebuild1 = pWs->rebuildCount();   // 20261029 ZJH 别处改值之前的重建次数
    const QString strCellsNow = pRig->liveParam(strColor2, QStringLiteral("cells"));   // 20261029 ZJH 格数此刻的值
    expect(pEd->setParamValue(strColor2, QStringLiteral("cells"), strCellsNow.toDouble() + 1.0, &strWhy), "another place changes color 2's cells while typing", strWhy);
    pump(100);
    expect(pWs->numberEditing() && pWs->rebuildCount() == nRebuild1, "the rebuild of color 2 is deferred while typing (precondition)",
           QString::number(pWs->rebuildCount()) + QStringLiteral(" vs ") + QString::number(nRebuild1));
    expect(fnDoubleClickText(), "double-click the text value of color 2 while the rebuild is deferred");
    pump(80);
    expect(pWs->numberEditing(), "the text editor is visible (opened on the live tab after the deferred rebuild)");
    QWidget* pInlineText = pWs->inlineEditor();   // 20261029 ZJH 新开的文字框
    expect(pInlineText && pInlineText->parentWidget() && !pInlineText->parentWidget()->isHidden(), "the text editor sits on a tab that is not hidden");
    pWs->cancelNumberEdit();   // 20261029 ZJH 收掉（不提交）
    pump(50);
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 P3b2 场景 wspathdefer：路径页签点值后推迟一拍才弹选文件框（同文字页签的 ②）——那一拍之前换了同类型的工具就放弃。
// 修前推迟后按「此刻的模型」找同名页签，选文件框弹给新工具（选了就写进新工具）；没换工具时照常弹
int scenarioWsPathDefer(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    // 20261029 ZJH 两个差分比对挂在图像源下：同类型，都有「modelFile」路径页签
    expect(pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef* pSt = sol.station(QString::fromLatin1(kSt));   // 20261029 ZJH 唯一的检测工位
        pSt->flow.nodes << mk(QStringLiteral("差分"), QStringLiteral("VariationCompare")) << mk(QStringLiteral("差分2"), QStringLiteral("VariationCompare"));   // 20261029 ZJH 两个同类型工具
        pSt->flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("差分")} << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("差分2")};   // 20261029 ZJH 都读图像源
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261029 ZJH 编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261029 ZJH 被测：工具工作区
    if (!pWs) return g_nFails + 1;                   // 20261029 ZJH 没有工作区做不下去
    AppSettings::setAutoRunOnChange(false);          // 20261029 ZJH 改值不触发自动重跑（没有图）
    QWidget* pWsW = pEd->workspaceWidget();          // 20261029 ZJH 工作区做成可见顶层窗口（与真机一致）
    pWsW->setParent(nullptr);
    pWsW->resize(900, 640);
    pWsW->show();
    pump(100);
    const QString strDiff1 = QStringLiteral("差分");    // 20261029 ZJH 点值的工具
    const QString strDiff2 = QStringLiteral("差分2");   // 20261029 ZJH 换到的工具（同名页签）
    const QString strPathKey = QStringLiteral("modelFile");   // 20261029 ZJH 路径页签
    // 20261029 ZJH 两个工具都把路径页签露出来（缺省没露就从「+」加上）
    for (const QString& strNode : {strDiff1, strDiff2}) {
        pEd->focusNode(QString::fromLatin1(kSt), strNode);   // 20261029 ZJH 选中它
        pump(80);
        if (!pWs->paramTabKeys().contains(strPathKey)) pWs->addParamTab(strPathKey);   // 20261029 ZJH 没露就加
        pump(80);
        expect(pWs->paramTabKeys().contains(strPathKey), "the path tab is shown", strNode + QStringLiteral(": ") + pWs->paramTabKeys().join(QLatin1Char(',')));
    }
    // 20261029 ZJH 盯模态框：弹出来就记下标题并取消（选文件框是模态的，不关掉场景就卡在它的事件循环里）
    auto* pLstDialogs = new QStringList();   // 20261029 ZJH 弹过的模态框标题（故意不释放：定时器引用它）
    auto* pWatch = new QTimer();             // 20261029 ZJH 盯框的定时器（故意不释放）
    pWatch->setInterval(30);
    QObject::connect(pWatch, &QTimer::timeout, [pLstDialogs] {
        if (auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {   // 20261029 ZJH 有模态框
            pLstDialogs->append(pDlg->windowTitle());   // 20261029 ZJH 记下标题
            pDlg->reject();                             // 20261029 ZJH 取消（不选文件，不写参数）
        }
    });
    pWatch->start();
    // 20261029 ZJH 点某个露着的路径页签的值（重建后旧页签只是藏起来等删：取没藏的那个）
    auto fnClickPath = [pWs, strPathKey]() -> bool {
        for (QWidget* pTab : pWs->findChildren<QWidget*>(QStringLiteral("param:") + strPathKey)) {   // 20261029 ZJH 同名页签（新旧都在）
            if (pTab->isHidden()) continue;                                                           // 20261029 ZJH 藏着的是等删的旧页签
            auto* pVal = pTab->findChild<QToolButton*>(QStringLiteral("wsValue"));                   // 20261029 ZJH 值按钮
            if (!pVal) return false;                                                                  // 20261029 ZJH 没找到值按钮
            pVal->click();   // 20261029 ZJH 与人点同一条路（clicked → 推迟一拍弹框）
            return true;     // 20261029 ZJH 点了
        }
        return false;   // 20261029 ZJH 没有露着的这个页签
    };
    // ---- ① 点了差分的路径值、推迟的那一拍之前换到差分2：放弃，不弹框 ----
    pEd->focusNode(QString::fromLatin1(kSt), strDiff1);   // 20261029 ZJH 选中差分
    pump(80);
    pLstDialogs->clear();
    expect(fnClickPath(), "click the path value of the first tool");
    pEd->focusNode(QString::fromLatin1(kSt), strDiff2);   // 20261029 ZJH 推迟的那一拍之前换工具（同步换模型、当场重建）
    pump(500);
    expect(pWs->model().strNode == strDiff2, "the workspace now shows the second tool (precondition)", pWs->model().strNode);
    expect(pLstDialogs->isEmpty(), "a path click on the old tool is dropped once the tool changed (no file dialog for the new tool)",
           pLstDialogs->join(QLatin1Char('|')));
    // ---- ② 没换工具：推迟一拍后照常弹选文件框 ----
    pLstDialogs->clear();
    expect(fnClickPath(), "click the path value of the second tool");
    QElapsedTimer tWait;   // 20261029 ZJH 等框弹出来（最多 5 s）
    tWait.start();
    while (pLstDialogs->isEmpty() && tWait.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261029 ZJH 推事件直到记下一个框
    expect(!pLstDialogs->isEmpty(), "without a switch the file dialog opens after the deferred tick");
    expect(!pLstDialogs->isEmpty() && pLstDialogs->first().contains(QStringLiteral("模型文件")), "the dialog is for the path tab", pLstDialogs->join(QLatin1Char('|')));
    pump(100);
    expect(pRig->liveParam(strDiff2, strPathKey).isEmpty() && pRig->liveParam(strDiff1, strPathKey).isEmpty(), "a cancelled dialog writes nothing",
           pRig->liveParam(strDiff1, strPathKey) + QStringLiteral(" / ") + pRig->liveParam(strDiff2, strPathKey));
    pWatch->stop();   // 20261029 ZJH 收起盯框的定时器
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261102 ZJH P4-3 场景 enumdrop（用户 11-01 现场走查第 3 条「枚举参数看不到选项」）：工作区下拉页签原来是「‹ 值 ›」一格格切、看不出是个列表——
//   ① 选项不多于 8 个（卡尺「边极性」6 项）：不露 ‹ ›、值上带 ▾；单击值真弹出全部 6 项；在弹出的选项里点一项写进方案；
//   ② 多于 8 个（几何运算「度量」12 项）：照旧 ‹ ›（点 › 写进方案），值上也带 ▾、弹出 12 项
// ============================================================================
int scenarioEnumDrop(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（子进程收尾一把杀）
    // 20261102 ZJH 卡尺后面挂一个几何运算（度量 12 项）
    expect(pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef* pSt = sol.station(QString::fromLatin1(kSt));                          // 20261102 ZJH 唯一的检测工位
        pSt->flow.nodes << mk(QStringLiteral("几何运算"), QStringLiteral("GeoCalc"));          // 20261102 ZJH 度量 12 项
        pSt->flow.edges << qv::FlowEdge{QStringLiteral("卡尺"), QStringLiteral("几何运算")};   // 20261102 ZJH 读卡尺
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261102 ZJH 编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261102 ZJH 被测：工具工作区
    if (!pWs) return g_nFails + 1;                   // 20261102 ZJH 没有工作区做不下去
    AppSettings::setAutoRunOnChange(false);          // 20261102 ZJH 改值不触发自动重跑（没有图）
    QWidget* pWsW = pEd->workspaceWidget();          // 20261102 ZJH 工作区做成可见顶层窗口（真点值要它露着）
    pWsW->setParent(nullptr);   // 20261102 ZJH 摘下来做顶层窗口
    pWsW->resize(900, 640);   // 20261102 ZJH 够宽
    pWsW->show();   // 20261102 ZJH 露面
    pump(100);
    // 20261102 ZJH 真点一下某个页签的值，等弹出菜单出来、数它有几项、关掉（-1 = 没弹出来）
    auto fnClickCount = [pWs](const QString& strKey) -> int {
        QToolButton* pVal = nullptr;   // 20261102 ZJH 露着的那个值按钮
        for (QWidget* pTab : pWs->findChildren<QWidget*>(QStringLiteral("param:") + strKey)) {   // 20261102 ZJH 同名页签（新旧都在）
            if (pTab->isHidden()) continue;                                                        // 20261102 ZJH 藏着的是等删的旧页签
            pVal = pTab->findChild<QToolButton*>(QStringLiteral("wsValue"));                       // 20261102 ZJH 值按钮
            if (pVal) break;                                                                       // 20261102 ZJH 找到
        }
        if (!pVal) return -1;                      // 20261102 ZJH 没有这个页签
        auto pnCount = std::make_shared<int>(-1);  // 20261102 ZJH 弹出菜单的项数
        QTimer::singleShot(150, [pnCount] {        // 20261102 ZJH 菜单在 exec 里：下一段事件循环里看
            if (auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {   // 20261102 ZJH 弹出来了
                *pnCount = static_cast<int>(pMenu->actions().size());                       // 20261102 ZJH 数项
                pMenu->close();                                                             // 20261102 ZJH 关掉（不选）
            }
        });
        pVal->click();   // 20261102 ZJH 与人点同一条路（菜单 exec 到关掉为止）
        pump(50);
        return *pnCount;   // 20261102 ZJH 交回项数
    };
    // ---- ① 不多于 8 项：下拉按钮 ----
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261102 ZJH 选中卡尺
    pump(80);
    if (!pWs->paramTabKeys().contains(QStringLiteral("transition"))) pWs->addParamTab(QStringLiteral("transition"));   // 20261102 ZJH 没露就加
    pump(80);
    expect(pWs->paramTabKeys().contains(QStringLiteral("transition")), "the polarity tab is shown", pWs->paramTabKeys().join(QLatin1Char(',')));
    expect(!pWs->enumArrowsShown(QStringLiteral("transition")), "six options: no step arrows");
    expect(pWs->enumHasChevron(QStringLiteral("transition")), "six options: the value carries a drop-down mark");
    expect(pWs->enumMenuTexts(QStringLiteral("transition")).size() == 6, "the drop-down lists all six options", pWs->enumMenuTexts(QStringLiteral("transition")).join(QLatin1Char(',')));
    const int nPopup = fnClickCount(QStringLiteral("transition"));   // 20261102 ZJH 真点一下
    expect(nPopup == 6, "one click on the value pops all six options", QString::number(nPopup));
    expect(!pWs->stepParam(QStringLiteral("transition"), 1), "a drop-down has no step arrows to press");
    expect(pWs->pickEnumOption(QStringLiteral("transition"), QStringLiteral("negative")), "pick an option in the drop-down");
    pump(120);
    expect(pRig->liveParam(QStringLiteral("卡尺"), QStringLiteral("transition")) == QStringLiteral("negative"), "the picked option is written",
           pRig->liveParam(QStringLiteral("卡尺"), QStringLiteral("transition")));
    expect(pWs->enumHasChevron(QStringLiteral("transition")) && !pWs->enumArrowsShown(QStringLiteral("transition")), "still a drop-down after the rebuild");
    // ---- ② 多于 8 项：照旧 ‹ ›，值上也带 ▾ ----
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("几何运算"));   // 20261102 ZJH 选中几何运算
    pump(80);
    if (!pWs->paramTabKeys().contains(QStringLiteral("measure"))) pWs->addParamTab(QStringLiteral("measure"));   // 20261102 ZJH 没露就加
    pump(80);
    expect(pWs->enumArrowsShown(QStringLiteral("measure")), "twelve options: the step arrows stay");
    expect(pWs->enumHasChevron(QStringLiteral("measure")), "twelve options: the value carries a drop-down mark too");
    const int nPopup12 = fnClickCount(QStringLiteral("measure"));   // 20261102 ZJH 真点一下
    expect(nPopup12 == 12, "one click on the value pops the list", QString::number(nPopup12));
    expect(pWs->stepParam(QStringLiteral("measure"), 1), "step to the next option");
    pump(120);
    expect(pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("measure")) == QStringLiteral("angle"), "stepped option written",
           pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("measure")));
    return g_nFails;   // 20261102 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261102 ZJH P4-4 场景 pathfolder（用户 11-01 现场走查第 4 条「图片文件夹选成了文件」）：图像源「图像来源 = 图片文件夹」时，
// 工作区「图片路径」页签按选目录摆、点值弹的是选目录框（与属性表同一口径）；改回单张图片，点值弹选文件框
// ============================================================================
int scenarioPathFolder(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（子进程收尾一把杀）
    // 20261102 ZJH 图像源来源 = 图片文件夹
    expect(pRig->setUp(strRoot, [](qv::Solution& sol) {
        sol.station(QString::fromLatin1(kSt))->flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261102 ZJH 第一个节点就是图像源
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261102 ZJH 编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261102 ZJH 被测：工具工作区
    if (!pWs) return g_nFails + 1;                   // 20261102 ZJH 没有工作区做不下去
    AppSettings::setAutoRunOnChange(false);          // 20261102 ZJH 改值不触发自动重跑
    QWidget* pWsW = pEd->workspaceWidget();          // 20261102 ZJH 工作区做成可见顶层窗口
    pWsW->setParent(nullptr);   // 20261102 ZJH 摘下来做顶层窗口
    pWsW->resize(900, 640);   // 20261102 ZJH 够宽
    pWsW->show();   // 20261102 ZJH 露面
    pump(100);
    const QString strKey = QStringLiteral("imageFile");   // 20261102 ZJH 「图片路径」
    // 20261102 ZJH 盯模态框：弹出来就记下它选目录（dir）还是选文件（file）并取消
    auto* pLstModes = new QStringList();   // 20261102 ZJH 弹过的框（故意不释放：定时器引用它）
    auto* pWatch = new QTimer();           // 20261102 ZJH 盯框的定时器（故意不释放）
    pWatch->setInterval(30);   // 20261102 ZJH 30 ms 看一眼
    QObject::connect(pWatch, &QTimer::timeout, [pLstModes] {   // 20261102 ZJH 有框就记下种类、取消
        if (auto* pDlg = qobject_cast<QFileDialog*>(QApplication::activeModalWidget())) {   // 20261102 ZJH 有选择框
            pLstModes->append(pDlg->fileMode() == QFileDialog::Directory ? QStringLiteral("dir") : QStringLiteral("file"));   // 20261102 ZJH 记下种类
            pDlg->reject();   // 20261102 ZJH 取消（不写参数）
        }
    });
    pWatch->start();   // 20261102 ZJH 开始盯
    // 20261102 ZJH 点露着的路径页签的值、等框弹出来（最多 5 s），交回记下的种类
    auto fnClickMode = [pWs, strKey, pLstModes]() -> QString {
        pLstModes->clear();   // 20261102 ZJH 这一次的
        bool bClicked = false;   // 20261102 ZJH 点到了没有
        for (QWidget* pTab : pWs->findChildren<QWidget*>(QStringLiteral("param:") + strKey)) {   // 20261102 ZJH 同名页签（新旧都在）
            if (pTab->isHidden()) continue;                                                        // 20261102 ZJH 藏着的是等删的旧页签
            if (auto* pVal = pTab->findChild<QToolButton*>(QStringLiteral("wsValue"))) { pVal->click(); bClicked = true; break; }   // 20261102 ZJH 点值
        }
        if (!bClicked) return QStringLiteral("<no tab>");   // 20261102 ZJH 没有这个页签
        QElapsedTimer t;   // 20261102 ZJH 等框
        t.start();   // 20261102 ZJH 开始计时
        while (pLstModes->isEmpty() && t.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261102 ZJH 推事件直到记下一个框
        return pLstModes->value(0, QStringLiteral("<no dialog>"));   // 20261102 ZJH 交回种类
    };
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));   // 20261102 ZJH 选中图像源
    pump(80);
    expect(pWs->paramTabKeys().contains(strKey), "the image path tab is shown for a folder source", pWs->paramTabKeys().join(QLatin1Char(',')));
    expect(pWs->pathTabFolder(strKey), "folder source: the path tab picks a folder");
    const QString strMode1 = fnClickMode();   // 20261102 ZJH 点值
    expect(strMode1 == QStringLiteral("dir"), "folder source: clicking the value opens a folder picker", strMode1);
    expect(pWs->setParam(QStringLiteral("source"), QStringLiteral("file")), "switch to a single image");
    pump(120);
    expect(!pWs->pathTabFolder(strKey), "single image: the path tab picks a file");
    const QString strMode2 = fnClickMode();   // 20261102 ZJH 再点
    expect(strMode2 == QStringLiteral("file"), "single image: clicking the value opens a file picker", strMode2);
    pWatch->stop();   // 20261102 ZJH 收起盯框的定时器
    return g_nFails;   // 20261102 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261102 ZJH P4-8 场景 libdblclick（用户 11-01 现场走查待复核：在左下工具库里双击「卡尺」没插进流程）：选中一个节点，
// 在工具库的树上真发一串鼠标双击（按下 → 松开 → 双击 → 松开，同人手），流程多了一个卡尺、接在选中的那个下面、选中新的
// ============================================================================
int scenarioLibDblClick(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();             // 20261102 ZJH 编辑器
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());   // 20261102 ZJH 工具库
    expect(pBox != nullptr, "tool box found");
    if (!pBox) return g_nFails;                                // 20261102 ZJH 没有工具库做不下去
    pBox->setParent(nullptr);                                  // 20261102 ZJH 做成可见顶层窗口（真发鼠标要它摆出来）
    pBox->resize(300, 700);   // 20261102 ZJH 够高，卡尺那一行摆得出
    pBox->show();   // 20261102 ZJH 露面
    pump(100);
    auto* pTree = pBox->findChild<QTreeWidget*>();             // 20261102 ZJH 工具树
    expect(pTree != nullptr, "tool tree found");
    if (!pTree) return g_nFails;   // 20261102 ZJH 没有树：做不下去
    QTreeWidgetItem* pItem = nullptr;                          // 20261102 ZJH 「卡尺」那一行
    for (int i = 0; i < pTree->topLevelItemCount() && !pItem; ++i) {   // 20261102 ZJH 逐个类别
        for (int k = 0; k < pTree->topLevelItem(i)->childCount(); ++k) {   // 20261102 ZJH 类别下的工具
            if (pTree->topLevelItem(i)->child(k)->data(0, Qt::UserRole).toString() == QStringLiteral("Caliper")) { pItem = pTree->topLevelItem(i)->child(k); break; }
        }
    }
    expect(pItem != nullptr, "the caliper is in the library");
    if (!pItem) return g_nFails;   // 20261102 ZJH 没有卡尺：做不下去
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("斑点"));   // 20261102 ZJH 选中斑点（新工具接在它下面）
    pump(80);
    const int nNodes = static_cast<int>(pEd->draftModel().flow().nodes.size());   // 20261102 ZJH 插之前几个节点
    pTree->scrollToItem(pItem);                                // 20261102 ZJH 滚到它（看得见才点得到）
    pump(50);
    const QPoint pt = pTree->visualItemRect(pItem).center();   // 20261102 ZJH 这一行的中心（视口坐标）
    expect(pTree->itemAt(pt) == pItem, "the click point lands on the caliper row");
    // 20261102 ZJH Qt 给控件的双击序列：按下 → 松开 → 双击 → 松开（同人手）
    for (QEvent::Type eType : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonDblClick, QEvent::MouseButtonRelease}) {
        const bool bDown = eType == QEvent::MouseButtonPress || eType == QEvent::MouseButtonDblClick;   // 20261102 ZJH 这一下按着左键
        QMouseEvent ev(eType, QPointF(pt), QPointF(pTree->viewport()->mapToGlobal(pt)), Qt::LeftButton, bDown ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(pTree->viewport(), &ev);   // 20261102 ZJH 发给树的视口
    }
    pump(200);
    const qv::Flow& flow = pEd->draftModel().flow();           // 20261102 ZJH 草稿流程
    const QString strNew = pEd->currentNode();                 // 20261102 ZJH 插入后选中的就是新工具
    const qv::FlowNode* pNew = flow.node(strNew);              // 20261102 ZJH 新工具
    expect(static_cast<int>(flow.nodes.size()) == nNodes + 1, "a real double click adds a node", QString::number(flow.nodes.size()));
    expect(pNew && pNew->strType == QStringLiteral("Caliper") && strNew != QStringLiteral("卡尺"), "the new node is a caliper and is selected", strNew);
    expect(flow.predecessors(strNew) == QStringList{QStringLiteral("斑点")}, "it hangs below the selected tool", flow.predecessors(strNew).join(QLatin1Char(',')));
    expect(pRig->live().node(strNew) != nullptr, "it is in the solution");
    return g_nFails;   // 20261102 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261104 ZJH P1 评审第 9 条场景 listdblclick：流程清单双击两边各钉一条——独立编辑器（清单在左栏、没被宿主接管）双击一行 = 只运行本节点（原来的样子）；
// 宿主接管后（setPanelsDetached(true) → 清单 setHosted(true)）双击一行 = 画布上双击这个工具（选中它），不再只运行本节点
// ============================================================================
int scenarioListDblClick(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261104 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();             // 20261104 ZJH 编辑器（独立：没有运行画面接管）
    auto* pList = pEd->findChild<FlowListView*>();             // 20261104 ZJH 流程清单（独立编辑器左栏工具箱底下）
    expect(pList != nullptr && !pList->hosted(), "the flow list sits in the standalone editor, not hosted");
    if (!pList) return g_nFails;                               // 20261104 ZJH 没有清单做不下去
    int nRow = -1;                                             // 20261104 ZJH 斑点那一行
    for (int i = 0; i < pList->rowCount(); ++i) {
        if (pList->row(i).strName == QStringLiteral("斑点")) nRow = i;   // 20261104 ZJH 找到
    }
    expect(nRow >= 0, "the blob has a list row", QString::number(pList->rowCount()));
    QSignalSpy spyRunOnly(pList, &FlowListView::runOnlyNodeRequested);   // 20261104 ZJH 只运行本节点的请求
    QSignalSpy spyActivated(pList, &FlowListView::nodeActivated);        // 20261104 ZJH 画布双击那一路
    // 20261104 ZJH ① 独立编辑器：双击 = 只运行本节点
    expect(pList->doubleClickRow(nRow), "double-click the blob row in the standalone editor");
    pump(100);
    expect(spyRunOnly.count() == 1 && spyRunOnly.value(0).value(0).toString() == QStringLiteral("斑点") && spyActivated.count() == 0,
           "standalone editor: a double-click runs only that node (the old behaviour)",
           QStringLiteral("runOnly=%1 activated=%2").arg(spyRunOnly.count()).arg(spyActivated.count()));
    pump(1500);   // 20261104 ZJH 让那一次单跑回来（不留着在途的执行跨到下一步）
    // 20261104 ZJH ② 宿主接管：双击 = 画布上双击（选中它），不再只运行本节点
    pEd->setPanelsDetached(true);
    pump(100);
    expect(pList->hosted(), "handed out: the flow list is hosted");
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261104 ZJH 先选别的（双击要把选中换到斑点）
    pump(80);
    nRow = -1;                                                 // 20261104 ZJH 重找（交出去后行表可能重摆过）
    for (int i = 0; i < pList->rowCount(); ++i) {
        if (pList->row(i).strName == QStringLiteral("斑点")) nRow = i;   // 20261104 ZJH 找到
    }
    expect(pList->doubleClickRow(nRow), "double-click the blob row while hosted");
    pump(150);
    expect(spyActivated.count() == 1 && spyRunOnly.count() == 1 && pEd->currentNode() == QStringLiteral("斑点"),
           "hosted: a double-click goes the canvas double-click way (selects the tool), not run only",
           QStringLiteral("runOnly=%1 activated=%2 current=%3").arg(spyRunOnly.count()).arg(spyActivated.count()).arg(pEd->currentNode()));
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// 20261103 ZJH 原 F2 场景 fixtureteach / fixturelink（位置修正现场主线、换位 / 加触发自动接来源）随位置修正删掉；下面两个辅助函数别的场景还在用

HalconCpp::HImage fixturePartImage() {
    HalconCpp::HImage img;                                  // 20261101 ZJH 底图
    img.GenImageConst("byte", 200, 200);                     // 20261101 ZJH 200 × 200 全 0
    img = img.ScaleImage(0.0, 30.0);                         // 20261101 ZJH 暗底 30
    HalconCpp::HRegion rect;                                 // 20261101 ZJH 亮矩形
    rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);            // 20261101 ZJH 行 80–119、列 70–129
    HalconCpp::HRegion dot;                                  // 20261101 ZJH 亮圆
    dot.GenCircle(70.0, 140.0, 8.0);                         // 20261101 ZJH 圆心 (70, 140)、半径 8
    img = img.PaintRegion(rect, 220.0, "fill");              // 20261101 ZJH 涂矩形
    return img.PaintRegion(dot, 220.0, "fill");              // 20261101 ZJH 涂圆并交回
}

// 20261101 ZJH 报告里某节点那一条（没有 = 状态 Skipped、原因「不在报告里」）
qv::NodeReport fixtureReportOf(const quartz::ui::LocalRunResult& r, const QString& strNode) {
    for (const qv::NodeReport& nr : r.report.nodes) {        // 20261101 ZJH 逐条找
        if (nr.strName == strNode) return nr;                // 20261101 ZJH 找到
    }
    qv::NodeReport nr;                                       // 20261101 ZJH 占位
    nr.strName = strNode;                                    // 20261101 ZJH 节点名照填
    nr.status = quartz::abi::ToolStatus::Skipped;            // 20261101 ZJH 当没跑（断言会红得说得清）
    nr.strErr = QStringLiteral("不在报告里");                 // 20261101 ZJH 原因
    return nr;                                               // 20261101 ZJH 交回占位
}

// ============================================================================
// 20261101 ZJH P1-3 场景 drawtrial（用户 11-01：刚插进来的卡尺点「在图上画」被拒「先试跑一次」）：
//   图像源（单张图片）→ 轮廓匹配；① 匹配后插卡尺、不先试跑，点「在图上画」→ 不拒、自动试跑一帧、回来自动进框选；
//   ② 并列再插一个卡尺，点「在图上画」后马上换选别的节点 → 试跑回来不进框选（挂着的作废）；
//   ③ 中间插一个没训练的轮廓匹配（20261103 ZJH 原是没设基准的位置修正），试跑一帧后点卡尺「在图上画」→ 自动试跑一次（不循环），仍拒，原因点名上游「轮廓匹配 2」没出位置基准
// ============================================================================
int scenarioDrawTrial(const QString& strRoot) {
    const QString strImg = strRoot + QStringLiteral("/part.png");                // 20261101 ZJH 图像源读的图、也是匹配的参考图
    fixturePartImage().WriteImage("png", 0, strImg.toStdString().c_str());      // 20261101 ZJH 写进临时根
    const QString kSrc = QStringLiteral("图像源"), kMatch = QStringLiteral("轮廓匹配");   // 20261101 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261101 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261101 ZJH 清空
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kMatch, QStringLiteral("ShapeMatch"));   // 20261101 ZJH 两个节点
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("file"));   // 20261101 ZJH 单张图片：试跑不要相机
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strImg);                 // 20261101 ZJH 读这张图
        flow.nodes[1].params.set(QStringLiteral("refImage"), strImg);                  // 20261101 ZJH 参考图
        flow.nodes[1].params.set(QStringLiteral("modelFile"), strRoot + QStringLiteral("/model.gshm"));   // 20261101 ZJH 模型文件
        flow.nodes[1].params.set(QStringLiteral("modelRoi"), QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 160.0}});   // 20261101 ZJH 框住矩形与圆
        flow.nodes[1].params.set(QStringLiteral("trainRequest"), 1);                   // 20261101 ZJH 试跑实例化时训练
        flow.nodes[1].params.set(QStringLiteral("minScore"), 0.6);                     // 20261101 ZJH 分数下限
        flow.edges << qv::FlowEdge{kSrc, kMatch};                                      // 20261101 ZJH 图像源 → 轮廓匹配
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261101 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261101 ZJH 工具面板（「在图上画」从它发）
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261101 ZJH 顶栏（提示、试跑一帧）
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());      // 20261101 ZJH 预览条（大图）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261101 ZJH 本地试跑的执行器
    expect(pWs && pBar && pStrip && pRunner, "workspace, tool bar, preview strip and runner found");
    if (!pWs || !pBar || !pStrip || !pRunner) return 1;                    // 20261101 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261101 ZJH 改参不自动重跑：试跑只由场景与被测代码发起
    pStrip->setParent(nullptr);               // 20261101 ZJH 大图要露面（同 roibase 场景）
    pStrip->resize(1100, 760);                // 20261101 ZJH 给个像样的尺寸
    pStrip->show();                           // 20261101 ZJH 露面
    pump(150);                                // 20261101 ZJH 摆好
    HalconView* pView = pStrip->view();       // 20261101 ZJH 大图（看进没进画框态）
    int nRuns = 0;                            // 20261101 ZJH 试跑回来了几次
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [&nRuns](const quartz::ui::LocalRunResult&) { ++nRuns; });   // 20261101 ZJH 只计数
    const auto fnWaitRuns = [&nRuns](int nWant) {   // 20261101 ZJH 等试跑回来到第 nWant 次（首轮要训练 200×200 的小模型，最多等 20 s；整场限 120 s）
        for (int i = 0; i < 400 && nRuns < nWant; ++i) pump(50);   // 20261101 ZJH 推事件循环
        pump(300);                                                  // 20261101 ZJH 让回来之后的「再进框选」跟上
        return nRuns >= nWant;                                      // 20261101 ZJH 到了没有
    };
    QString strWhy;                                                                              // 20261101 ZJH 插入失败的原因
    // 20261101 ZJH ① 匹配后插卡尺，不先试跑，点「在图上画」
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), kMatch, &strWhy);
    pump(200);                                                              // 20261101 ZJH 同步进方案
    expect(!strCal.isEmpty() && pRig->live().node(strCal) != nullptr, "a caliper inserted after the match", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strCal);                       // 20261101 ZJH 选中卡尺
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    emit pWs->roiRequested(strCal, QStringLiteral("measureRoi"));           // 20261101 ZJH 与点「在图上画」同一条路
    pump(30);                                                               // 20261101 ZJH 提示写上
    expect(!pBar->hintIsError() && !pBar->hintText().contains(QStringLiteral("先试跑一次")), "draw on image without a trial run is not refused", pBar->hintText());
    expect(fnWaitRuns(1), "an automatic trial run comes back", pBar->hintText());
    expect(nRuns == 1, "exactly one automatic trial run", QString::number(nRuns));
    expect(pView->roiDrawing(), "after the automatic trial run the box draw starts by itself", pBar->hintText());
    expect(pBar->hintText().contains(QStringLiteral("在图上按住拖出")), "the hint says drag the box on the image", pBar->hintText());
    // 20261101 ZJH 收掉这次框选：点「取消」（离屏手发 roiDrawn 会把视图留在画框态——roibase 场景有同样的注，后面就判不了进没进框选）
    emit pStrip->roiCancel();
    pump(150);                                                              // 20261101 ZJH 收尾
    expect(!pView->roiDrawing(), "the box draw is cancelled", pBar->hintText());
    // 20261101 ZJH ② 并列再插一个卡尺（不进主链），点「在图上画」后马上换选轮廓匹配：试跑回来不进框选
    const QString strCal2 = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), kMatch, &strWhy, true);
    pump(200);                                                              // 20261101 ZJH 同步进方案
    expect(!strCal2.isEmpty() && pRig->live().node(strCal2) != nullptr, "a second caliper beside the first", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strCal2);                      // 20261101 ZJH 选中它
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    const int nRunsBefore2 = nRuns;                                         // 20261101 ZJH 之前回来几次
    emit pWs->roiRequested(strCal2, QStringLiteral("measureRoi"));          // 20261101 ZJH 点「在图上画」（新节点没记基准：自动试跑）
    pEd->focusNode(QString::fromLatin1(kSt), kMatch);                       // 20261101 ZJH 马上换选别的节点
    expect(fnWaitRuns(nRunsBefore2 + 1), "the automatic trial run for the second caliper comes back", pBar->hintText());
    expect(!pView->roiDrawing() && !pBar->hintText().contains(QStringLiteral("在图上按住拖出")), "after switching to another tool the pending draw is dropped", pBar->hintText());
    // 20261101 ZJH ③ 匹配下面插一个没训练的轮廓匹配（接管两个卡尺；出不了基准），先试跑一帧，再点卡尺「在图上画」
    // （20261103 ZJH 原插的是没设基准的位置修正，随它删掉换成没训练的轮廓匹配：同样是「上游定位这一帧没出基准」）
    const QString strFix = pEd->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("轮廓匹配"), kMatch, &strWhy);
    pump(200);                                                              // 20261101 ZJH 同步进方案
    expect(!strFix.isEmpty() && pRig->liveEdge(strFix, strCal), "an untrained match spliced between the match and the caliper", strWhy);
    const int nRunsBefore3 = nRuns;                                         // 20261101 ZJH 之前回来几次
    emit pBar->trialRunClicked();                                          // 20261101 ZJH 顶栏「试跑一帧」
    expect(fnWaitRuns(nRunsBefore3 + 1), "the top bar trial run comes back", pBar->hintText());
    pEd->focusNode(QString::fromLatin1(kSt), strCal);                       // 20261101 ZJH 选中卡尺
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    emit pWs->roiRequested(strCal, QStringLiteral("measureRoi"));           // 20261101 ZJH 点「在图上画」
    expect(fnWaitRuns(nRunsBefore3 + 2), "one automatic trial run for the caliper under the untrained match", pBar->hintText());
    pump(1500);                                                             // 20261101 ZJH 多等一会：不许再自己试跑
    expect(nRuns == nRunsBefore3 + 2, "only one automatic trial run, no loop", QString::number(nRuns - nRunsBefore3));
    expect(!pView->roiDrawing(), "still no base after the run: no box draw", pBar->hintText());
    expect(pBar->hintIsError() && pBar->hintText().contains(QStringLiteral("上游「%1」没出位置基准").arg(strFix)), "refused, naming the upstream tool that gave no base",
           pBar->hintText());
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261101 ZJH P1-3 后续场景 drawstale（主控 11-01）：上一轮试跑记的输入基准在流程变了之后作废——「在图上画」走自动试跑，不拿旧基准直接框。
//   图像源（单张图片）→ 轮廓匹配 → 卡尺；先试跑一帧（卡尺记下了匹配的基准）
//   ① 改了上游定位工具（轮廓匹配）的参数 → 点卡尺「在图上画」：没有当场进框选、自动试跑了一次、回来才进框选；
//   ② 匹配下面插一个没训练的轮廓匹配（卡尺改跟它；20261103 ZJH 原是没设基准的位置修正）→ 点「在图上画」：自动试跑一次，仍拒、点名上游「轮廓匹配 2」——不拿匹配那时的旧基准直接框
// ============================================================================
int scenarioDrawStale(const QString& strRoot) {
    const QString strImg = strRoot + QStringLiteral("/part.png");                // 20261101 ZJH 图像源读的图、也是匹配的参考图
    fixturePartImage().WriteImage("png", 0, strImg.toStdString().c_str());      // 20261101 ZJH 写进临时根
    const QString kSrc = QStringLiteral("图像源"), kMatch = QStringLiteral("轮廓匹配"), kCal = QStringLiteral("卡尺");   // 20261101 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261101 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261101 ZJH 清空
        // 20261101 ZJH 三个节点：图像源、轮廓匹配、卡尺（卡尺跟着匹配的定位走）
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kMatch, QStringLiteral("ShapeMatch")) << mk(kCal, QStringLiteral("Caliper"));
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("file"));   // 20261101 ZJH 单张图片：试跑不要相机
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strImg);                 // 20261101 ZJH 读这张图
        flow.nodes[1].params.set(QStringLiteral("refImage"), strImg);                  // 20261101 ZJH 参考图
        flow.nodes[1].params.set(QStringLiteral("modelFile"), strRoot + QStringLiteral("/model.gshm"));   // 20261101 ZJH 模型文件
        flow.nodes[1].params.set(QStringLiteral("modelRoi"), QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 160.0}});   // 20261101 ZJH 框住矩形与圆
        flow.nodes[1].params.set(QStringLiteral("trainRequest"), 1);                   // 20261101 ZJH 试跑实例化时训练
        flow.nodes[1].params.set(QStringLiteral("minScore"), 0.6);                     // 20261101 ZJH 分数下限
        flow.nodes[2].params.set(QStringLiteral("measureRoi"), QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 50.0}, {"len2", 5.0}});   // 20261101 ZJH 横穿亮矩形
        flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kCal};      // 20261101 ZJH 图像源 → 轮廓匹配 → 卡尺
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261101 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261101 ZJH 工具面板（「在图上画」从它发）
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261101 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());      // 20261101 ZJH 预览条（大图）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261101 ZJH 本地试跑的执行器
    expect(pWs && pBar && pStrip && pRunner, "workspace, tool bar, preview strip and runner found");
    if (!pWs || !pBar || !pStrip || !pRunner) return 1;                    // 20261101 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261101 ZJH 改参不自动重跑：试跑只由场景与被测代码发起
    pStrip->setParent(nullptr);               // 20261101 ZJH 大图要露面
    pStrip->resize(1100, 760);                // 20261101 ZJH 给个像样的尺寸
    pStrip->show();                           // 20261101 ZJH 露面
    pump(150);                                // 20261101 ZJH 摆好
    HalconView* pView = pStrip->view();       // 20261101 ZJH 大图
    int nRuns = 0;                            // 20261101 ZJH 试跑回来了几次
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [&nRuns](const quartz::ui::LocalRunResult&) { ++nRuns; });   // 20261101 ZJH 只计数
    const auto fnWaitRuns = [&nRuns](int nWant) {   // 20261101 ZJH 等试跑回来到第 nWant 次（最多 20 s）
        for (int i = 0; i < 400 && nRuns < nWant; ++i) pump(50);   // 20261101 ZJH 推事件循环
        pump(300);                                                  // 20261101 ZJH 让回来之后的「再进框选」跟上
        return nRuns >= nWant;                                      // 20261101 ZJH 到了没有
    };
    QString strWhy;   // 20261101 ZJH 写参数 / 插入失败的原因
    // 20261101 ZJH 先试跑一帧：卡尺记下匹配给的基准
    emit pBar->trialRunClicked();
    expect(fnWaitRuns(1), "the first trial run comes back", pBar->hintText());
    // 20261101 ZJH ① 改轮廓匹配（发基准的）的参数，再点卡尺「在图上画」
    expect(pEd->setParamValue(kMatch, QStringLiteral("minScore"), 0.5, &strWhy), "edit the match's min score", strWhy);
    pump(100);                                                              // 20261101 ZJH 写进方案
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                         // 20261101 ZJH 选中卡尺
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    emit pWs->roiRequested(kCal, QStringLiteral("measureRoi"));             // 20261101 ZJH 点「在图上画」
    // 20261101 ZJH 当场看（不推事件循环）：拿旧基准框是同步进框选的；自动试跑的结果是排队回来的（模型已训好时一两毫秒就回，推一下就看不出来）
    expect(!pView->roiDrawing(), "after the locate tool changed the old base is not used to draw at once", pBar->hintText());
    expect(fnWaitRuns(2), "an automatic trial run was started", QString::number(nRuns));
    expect(pView->roiDrawing(), "after it the box draw starts", pBar->hintText());
    emit pStrip->roiCancel();                                               // 20261101 ZJH 收掉这次框选
    pump(150);                                                              // 20261101 ZJH 收尾
    // 20261101 ZJH ② 匹配下面插一个没训练的轮廓匹配（接管卡尺；出不了基准），再点卡尺「在图上画」
    // （20261103 ZJH 原插的是没设基准的位置修正，随它删掉换成没训练的轮廓匹配）
    const QString strFix = pEd->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("轮廓匹配"), kMatch, &strWhy);
    pump(200);                                                              // 20261101 ZJH 同步进方案
    expect(!strFix.isEmpty() && pRig->liveEdge(strFix, kCal), "an untrained match spliced between the match and the caliper", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                         // 20261101 ZJH 选中卡尺
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    const int nRunsBefore = nRuns;                                          // 20261101 ZJH 点之前回来几次
    emit pWs->roiRequested(kCal, QStringLiteral("measureRoi"));             // 20261101 ZJH 点「在图上画」
    expect(!pView->roiDrawing(), "after an insert the old base is not used to draw at once", pBar->hintText());   // 20261101 ZJH 当场看（同上）
    expect(fnWaitRuns(nRunsBefore + 1), "an automatic trial run was started after the insert", QString::number(nRuns - nRunsBefore));
    pump(1000);                                                             // 20261101 ZJH 多等一会：只跑一次
    expect(nRuns == nRunsBefore + 1, "exactly one automatic trial run", QString::number(nRuns - nRunsBefore));
    expect(!pView->roiDrawing() && pBar->hintIsError() && pBar->hintText().contains(QStringLiteral("上游「%1」没出位置基准").arg(strFix)),
           "the fresh run shows the untrained match gives no base: refused, naming it", pBar->hintText());
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261110 ZJH 多图像源显示评审 B2 / B3 场景 multiview：两个图片文件夹来源的图像源（图像尺寸、灰度各不相同），各带一把卡尺。
//   ① 没试跑：选第 2 路的图像源 / 卡尺，画面替身 = 第 2 路文件夹里的那张（按尺寸认）；选第 1 路的没有替身
//   ② 没试跑：第 2 路卡尺开取样，取样图是第 2 路那张（不是第 1 路的）；关取样回来
//   ③ 试跑之后同样成立
// ============================================================================
int scenarioMultiView(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/mv1"), strDir2 = strRoot + QStringLiteral("/mv2");   // 20261110 ZJH 两路的图片文件夹
    QDir().mkpath(strDir1);   // 20261110 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261110 ZJH 建目录
    {
        HalconCpp::HImage img1;                                  // 20261110 ZJH 第 1 路：64×48、灰 50
        img1.GenImageConst("byte", 64, 48);                      // 20261110 ZJH 造图
        img1 = img1.ScaleImage(0.0, 50.0);                       // 20261110 ZJH 全换成 50
        img1.WriteImage("png", 0, (strDir1 + QStringLiteral("/a.png")).toStdString().c_str());   // 20261110 ZJH 落盘
        HalconCpp::HImage img2;                                  // 20261110 ZJH 第 2 路：96×72、灰 200
        img2.GenImageConst("byte", 96, 72);                      // 20261110 ZJH 造图
        img2 = img2.ScaleImage(0.0, 200.0);                      // 20261110 ZJH 全换成 200
        img2.WriteImage("png", 0, (strDir2 + QStringLiteral("/a.png")).toStdString().c_str());   // 20261110 ZJH 落盘
    }
    auto* pRig = new ToolUiRig();   // 20261110 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261110 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261110 ZJH 清空
        flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺甲"), QStringLiteral("Caliper"))
                   << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺乙"), QStringLiteral("Caliper"));   // 20261110 ZJH 两路
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261110 ZJH 第 1 路：图片文件夹
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strDir1);                      // 20261110 ZJH 指着第 1 个目录
        flow.nodes[2].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261110 ZJH 第 2 路：图片文件夹
        flow.nodes[2].params.set(QStringLiteral("imageFile"), strDir2);                      // 20261110 ZJH 指着第 2 个目录
        flow.nodes[1].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));     // 20261110 ZJH 卡尺甲读第 1 路
        flow.nodes[3].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261110 ZJH 卡尺乙读第 2 路
        flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺甲")} << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")};   // 20261110 ZJH 两条互不相干的链
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261110 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261110 ZJH 顶栏（试跑一帧）
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261110 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261110 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261110 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261110 ZJH 改参不自动重跑：试跑只由场景发起
    pStrip->setParent(nullptr);               // 20261110 ZJH 预览条做成可见顶层窗口（大图要露面）
    pStrip->resize(900, 640);                 // 20261110 ZJH 尺寸
    pStrip->show();                           // 20261110 ZJH 露面
    pump(200);                                // 20261110 ZJH 界面跟上
    HalconView* pView = pStrip->view();       // 20261110 ZJH 大图
    expect(pView != nullptr, "strip has a view");
    if (!pView) return 1;                     // 20261110 ZJH 没有大图测不下去
    // 20261110 ZJH 画面上此刻那张图的宽 x 高（没有图 = 0x0）
    auto fnShownSize = [pView]() {
        const HalconCpp::HImage img = pView->shownImage();   // 20261110 ZJH 画面上那张
        Hlong nW = 0, nH = 0;                                 // 20261110 ZJH 宽、高
        if (img.IsInitialized()) img.GetImageSize(&nW, &nH);  // 20261110 ZJH 取尺寸
        return QStringLiteral("%1x%2").arg(static_cast<qlonglong>(nW)).arg(static_cast<qlonglong>(nH));   // 20261110 ZJH 「宽x高」
    };
    const QString strSt = QString::fromLatin1(kSt);   // 20261110 ZJH 工位名
    // 20261110 ZJH ① 没试跑：第 1 路没有替身；第 2 路的图像源与卡尺画面都是第 2 路文件夹的那张
    for (const QString& strOne : {QStringLiteral("图像源"), QStringLiteral("卡尺甲")}) {
        pEd->focusNode(strSt, strOne);   // 20261110 ZJH 选第 1 路的
        pump(100);                       // 20261110 ZJH 界面跟上
        expect(!pView->hasDisplayOverride(), "route 1 node has no stand-in before a trial run", strOne);
    }
    for (const QString& strTwo : {QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")}) {
        pEd->focusNode(strSt, strTwo);   // 20261110 ZJH 选第 2 路的
        pump(100);                       // 20261110 ZJH 界面跟上
        expect(pView->hasDisplayOverride() && fnShownSize() == QStringLiteral("96x72"), "route 2 node shows the second folder's picture before a trial run", strTwo + QLatin1Char(' ') + fnShownSize());
    }
    // 20261110 ZJH ② 没试跑：第 2 路卡尺开取样，取样图是第 2 路那张
    QString strWhy;   // 20261110 ZJH 开取样的原因
    expect(pEd->setTouch(true, &strWhy), "touch on a route 2 caliper before a trial run", strWhy);
    pump(100);        // 20261110 ZJH 界面跟上
    expect(pView->hasDisplayOverride() && fnShownSize() == QStringLiteral("96x72"), "the sampling image is the second folder's picture", fnShownSize());
    expect(pEd->setTouch(false, &strWhy), "touch off", strWhy);   // 20261110 ZJH 关取样
    pump(100);        // 20261110 ZJH 界面跟上
    // 20261110 ZJH ③ 试跑一帧（真跑：两个图像源各出自己的图）之后同样成立
    QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);   // 20261110 ZJH 盯试跑回来
    emit pBar->trialRunClicked();                             // 20261110 ZJH 与用户点顶栏同一条路
    for (int i = 0; i < 400 && spyRun.isEmpty(); ++i) pump(50);   // 20261110 ZJH 最多等 20 s
    pump(200);                                                // 20261110 ZJH 回来之后界面跟上
    expect(!spyRun.isEmpty(), "the trial run comes back", pBar->hintText());
    for (const QString& strOne : {QStringLiteral("图像源"), QStringLiteral("卡尺甲")}) {
        pEd->focusNode(strSt, strOne);   // 20261110 ZJH 选第 1 路的
        pump(100);                       // 20261110 ZJH 界面跟上
        expect(!pView->hasDisplayOverride(), "route 1 node has no stand-in after a trial run", strOne);
    }
    for (const QString& strTwo : {QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")}) {
        pEd->focusNode(strSt, strTwo);   // 20261110 ZJH 选第 2 路的
        pump(100);                       // 20261110 ZJH 界面跟上
        expect(pView->hasDisplayOverride() && fnShownSize() == QStringLiteral("96x72"), "route 2 node shows the second folder's picture after a trial run", strTwo + QLatin1Char(' ') + fnShownSize());
    }
    return g_nFails == 0 ? 0 : 1;   // 20261110 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图四件事的共用小帮手
// ============================================================================

// 20261111 ZJH 写一张全是 dGray 的灰度 png（宽 × 高）
void writeGrayPng(const QString& strFile, int nW, int nH, double dGray) {
    HalconCpp::HImage img;                                    // 20261111 ZJH 造图
    img.GenImageConst("byte", nW, nH);                        // 20261111 ZJH 全 0
    img = img.ScaleImage(0.0, dGray);                         // 20261111 ZJH 全换成 dGray
    img.WriteImage("png", 0, strFile.toStdString().c_str());  // 20261111 ZJH 落盘
}

// 20261111 ZJH 写一个读不出的「图」（扩展名是 png、内容是文字）
void writeBadPng(const QString& strFile) {
    QFile f(strFile);                                          // 20261111 ZJH 目标文件
    if (f.open(QIODevice::WriteOnly)) f.write("this is not an image");   // 20261111 ZJH 写一句文字：HALCON 读它必抛
}

// 20261111 ZJH 两路流程：图像源 → 卡尺甲、图像源 2 → 卡尺乙（两路来源都是图片文件夹，路径由调用方给）
void buildTwoRouteFlow(qv::Solution& sol, const QString& strDir1, const QString& strDir2) {
    qv::Flow& flow = sol.stations[0].flow;   // 20261111 ZJH 换掉夹具缺省的流程
    flow = qv::Flow();                       // 20261111 ZJH 清空
    flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺甲"), QStringLiteral("Caliper"))
               << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺乙"), QStringLiteral("Caliper"));   // 20261111 ZJH 两路
    flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261111 ZJH 第 1 路：图片文件夹
    flow.nodes[0].params.set(QStringLiteral("imageFile"), strDir1);                      // 20261111 ZJH 指着第 1 个目录
    flow.nodes[2].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261111 ZJH 第 2 路：图片文件夹
    flow.nodes[2].params.set(QStringLiteral("imageFile"), strDir2);                      // 20261111 ZJH 指着第 2 个目录
    flow.nodes[1].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));     // 20261111 ZJH 卡尺甲读第 1 路
    flow.nodes[3].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261111 ZJH 卡尺乙读第 2 路
    flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺甲")} << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")};   // 20261111 ZJH 两条互不相干的链
}

// 20261111 ZJH 每次试跑回来记下的东西：两路图像源输出图左上角灰度（没出图 = −1）、两个图像源节点的状态与原因
struct RouteRunLog {
    QList<int> lstPix1;       // 20261111 ZJH 第 1 路图像源每次输出的左上角灰度
    QList<int> lstPix2;       // 20261111 ZJH 第 2 路图像源每次输出的左上角灰度
    QStringList lstErr1;      // 20261111 ZJH 第 1 路图像源每次的原因（空 = 没留原因）
    QStringList lstErr2;      // 20261111 ZJH 第 2 路图像源每次的原因
    QList<int> lstOk1;        // 20261111 ZJH 第 1 路图像源每次是否 Ok（1 / 0；报告里没有 = −1）
    QList<int> lstOk2;        // 20261111 ZJH 第 2 路图像源每次是否 Ok
    QStringList lstHint;      // 20261111 ZJH 每次回来时顶栏的提示
};

// 20261111 ZJH 接上执行器的 finished：把每次试跑的结果记进 log（编辑器先连的，先收到；顶栏提示此刻已是这一轮的）
void connectRouteRunLog(LocalFlowRunner* pRunner, QObject* pCtx, EditorToolBar* pBar, RouteRunLog* pLog) {
    QObject::connect(pRunner, &LocalFlowRunner::finished, pCtx, [pLog, pBar](const quartz::ui::LocalRunResult& r) {
        // 20261111 ZJH 某个图像源输出图的左上角灰度（没图记 −1）
        const auto fnPix = [&r](const QString& strKey) {
            const HalconCpp::HImage img = r.images.value(strKey);   // 20261111 ZJH 这一轮那张图
            return img.IsInitialized() ? static_cast<int>(img.GetGrayval(0, 0)[0].D()) : -1;   // 20261111 ZJH 左上角灰度
        };
        // 20261111 ZJH 报告里某节点的状态（Ok = 1、别的 = 0、没有 = −1）与原因
        const auto fnNode = [&r](const QString& strName, QString* pErr) {
            for (const qv::NodeReport& nr : r.report.nodes) {
                if (nr.strName != strName) continue;                  // 20261111 ZJH 不是它
                *pErr = nr.strErr;                                    // 20261111 ZJH 原因
                return nr.status == quartz::abi::ToolStatus::Ok ? 1 : 0;   // 20261111 ZJH 状态
            }
            return -1;   // 20261111 ZJH 报告里没有它
        };
        QString strE1, strE2;   // 20261111 ZJH 两个图像源的原因
        pLog->lstPix1 << fnPix(QStringLiteral("图像源.image"));      // 20261111 ZJH 第 1 路的图
        pLog->lstPix2 << fnPix(QStringLiteral("图像源 2.image"));    // 20261111 ZJH 第 2 路的图
        pLog->lstOk1 << fnNode(QStringLiteral("图像源"), &strE1);    // 20261111 ZJH 第 1 路的状态
        pLog->lstOk2 << fnNode(QStringLiteral("图像源 2"), &strE2);  // 20261111 ZJH 第 2 路的状态
        pLog->lstErr1 << strE1;                                      // 20261111 ZJH 第 1 路的原因
        pLog->lstErr2 << strE2;                                      // 20261111 ZJH 第 2 路的原因
        pLog->lstHint << pBar->hintText();                           // 20261111 ZJH 此刻的顶栏提示（编辑器的槽先跑过）
    });
}

// 20261111 ZJH 一直推事件循环直到 fnDone 为真（最多 20 s），再多推 150 ms 让回来之后的界面跟上
bool waitUntil(const std::function<bool()>& fnDone) {
    for (int i = 0; i < 400 && !fnDone(); ++i) pump(50);   // 20261111 ZJH 推事件循环
    pump(150);                                              // 20261111 ZJH 让回来之后的界面跟上
    return fnDone();                                        // 20261111 ZJH 到了没有
}

// 20261111 ZJH 画面上那张图的「宽x高」（没有图 = 0x0）
QString shownSizeOf(HalconView* pView) {
    const HalconCpp::HImage img = pView->shownImage();   // 20261111 ZJH 画面上那张
    Hlong nW = 0, nH = 0;                                 // 20261111 ZJH 宽、高
    if (img.IsInitialized()) img.GetImageSize(&nW, &nH);  // 20261111 ZJH 取尺寸
    return QStringLiteral("%1x%2").arg(static_cast<qlonglong>(nW)).arg(static_cast<qlonglong>(nH));   // 20261111 ZJH 「宽x高」
}

// ============================================================================
// 20261111 ZJH 场景 routepin（多图像源调机图第 1 件）：第 2 路起能在界面上换调机图。两个图片文件夹来源（尺寸与灰度各不相同）各带一把卡尺。
//   ① 选第 1 路：小签是第 1 路那张（不带路名）；选第 2 路的卡尺：小签是第 2 路那张、点名「图像源 2」，「用最新一帧」灰着
//   ② 第 2 路点「下一张」：第 2 路 setupImage 写成第二张、自动整条跑过（第 2 路图是新的、第 1 路没动）、大图是第 2 路那张；第 1 路参数不动
//   ③ 「上一张」两次（到头循环）、撤销三步一路退回、重做；选第 1 路的卡尺点「下一张」只动第 1 路
//   ④ 选第 2 路的图像源节点自己同样认；「从文件打开…」换第 2 路的
// ============================================================================
int scenarioRoutePin(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/rp1"), strDir2 = strRoot + QStringLiteral("/rp2");   // 20261111 ZJH 两路的图片文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/p1_a.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路：64×48，灰 50 / 60
    writeGrayPng(strDir1 + QStringLiteral("/p1_b.png"), 64, 48, 60.0);    // 20261111 ZJH 第 1 路第二张
    writeGrayPng(strDir2 + QStringLiteral("/p2_a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路：96×72，灰 200 / 210 / 220
    writeGrayPng(strDir2 + QStringLiteral("/p2_b.png"), 96, 72, 210.0);   // 20261111 ZJH 第 2 路第二张
    writeGrayPng(strDir2 + QStringLiteral("/p2_c.png"), 96, 72, 220.0);   // 20261111 ZJH 第 2 路第三张
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strDir1, strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条（调机图那一排）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景与被测代码发起
    pStrip->setParent(nullptr);               // 20261111 ZJH 预览条做成可见顶层窗口（大图要露面）
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    HalconView* pView = pStrip->view();       // 20261111 ZJH 大图
    expect(pView != nullptr, "strip has a view");
    if (!pView) return 1;                     // 20261111 ZJH 没有大图测不下去
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    const auto fnBtn = [pStrip](const char* szName) { return pStrip->findChild<QToolButton*>(QString::fromLatin1(szName)); };   // 20261111 ZJH 按名字找按钮
    QToolButton* pPrev = fnBtn("setupPrev");       // 20261111 ZJH 「‹ 上一张」
    QToolButton* pNext = fnBtn("setupNext");       // 20261111 ZJH 「下一张 ›」
    QToolButton* pLatest = fnBtn("setupLatest");   // 20261111 ZJH 「用最新一帧」
    expect(pPrev && pNext && pLatest, "setup bar buttons found");
    if (!pPrev || !pNext || !pLatest) return 1;    // 20261111 ZJH 没有就测不下去
    const QString strSt = QString::fromLatin1(kSt);   // 20261111 ZJH 工位名
    const auto fnChip = [pStrip]() { return pStrip->setupChipText(); };   // 20261111 ZJH 小签全文
    const auto fnLast2 = [&log]() { return log.lstPix2.isEmpty() ? -2 : log.lstPix2.last(); };   // 20261111 ZJH 第 2 路最近一次出图的灰度
    const auto fnLast1 = [&log]() { return log.lstPix1.isEmpty() ? -2 : log.lstPix1.last(); };   // 20261111 ZJH 第 1 路最近一次出图的灰度
    // 20261111 ZJH ① 选第 1 路：小签是第 1 路那张、不带路名；选第 2 路的卡尺：小签换成第 2 路那张、点名图像源 2
    pEd->focusNode(strSt, QStringLiteral("卡尺甲"));   // 20261111 ZJH 选第 1 路的卡尺
    pump(150);                                         // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("p1_a.png")) && !fnChip().contains(QStringLiteral("图像源 2")), "route 1 chip is route 1's first picture", fnChip());
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路的卡尺
    pump(150);                                         // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("p2_a.png")) && fnChip().contains(QStringLiteral("图像源 2")), "route 2 chip shows route 2's picture and names the source", fnChip());
    expect(pNext->isEnabled() && pPrev->isEnabled(), "step buttons are enabled for a folder picture on route 2");
    expect(!pLatest->isEnabled(), "use latest frame is off on route 2");
    // 20261111 ZJH ② 第 2 路「下一张」：第 2 路 setupImage 写成第二张、自动整条跑过
    pNext->click();                                                                  // 20261111 ZJH 与用户点同一条路
    expect(waitUntil([&] { return fnLast2() == 210; }), "next on route 2 runs the flow over route 2's second picture", QString::number(fnLast2()));
    expect(fnLast1() == 50, "route 1 stays on its own first picture", QString::number(fnLast1()));
    expect(fnChip().contains(QStringLiteral("p2_b.png")), "the chip says route 2's second picture", fnChip());
    expect(QFileInfo(pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage"))) == QFileInfo(strDir2 + QStringLiteral("/p2_b.png")),
           "route 2's setupImage holds the second picture", pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")));
    expect(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).isEmpty(), "route 1's setupImage is untouched", pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")));
    expect(shownSizeOf(pView) == QStringLiteral("96x72"), "the big image shows route 2's picture", shownSizeOf(pView));
    const HalconCpp::HImage imgShown = pView->shownImage();   // 20261111 ZJH 大图上那张
    expect(imgShown.IsInitialized() && static_cast<int>(imgShown.GetGrayval(0, 0)[0].D()) == 210, "the big image is the second picture (gray 210)");
    // 20261111 ZJH ③ 「上一张」两次：先回第一张，再到头循环到第三张
    pPrev->click();                                                                  // 20261111 ZJH 上一张
    expect(waitUntil([&] { return fnLast2() == 200; }), "previous goes back to route 2's first picture", QString::number(fnLast2()));
    expect(fnChip().contains(QStringLiteral("p2_a.png")), "chip is the first picture again", fnChip());
    pPrev->click();                                                                  // 20261111 ZJH 再上一张：到头循环
    expect(waitUntil([&] { return fnLast2() == 220; }), "previous wraps around to route 2's last picture", QString::number(fnLast2()));
    expect(fnChip().contains(QStringLiteral("p2_c.png")), "chip is the last picture", fnChip());
    // 20261111 ZJH 撤销三步一路退回：c → a → b → 空（缺省第一张）
    pEd->undoRedo(true);                                                             // 20261111 ZJH 撤销一步
    expect(waitUntil([&] { return fnLast2() == 200; }), "undo goes back to the first picture", QString::number(fnLast2()));
    pEd->undoRedo(true);                                                             // 20261111 ZJH 再撤销
    expect(waitUntil([&] { return fnLast2() == 210; }), "second undo goes back to the second picture", QString::number(fnLast2()));
    expect(fnChip().contains(QStringLiteral("p2_b.png")), "chip follows the undo", fnChip());
    pEd->undoRedo(true);                                                             // 20261111 ZJH 第三次撤销：回到没记过
    expect(waitUntil([&] { return fnLast2() == 200; }), "third undo goes back to the default first picture", QString::number(fnLast2()));
    expect(pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")).isEmpty(), "the parameter is empty again", pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")));
    pEd->undoRedo(false);                                                            // 20261111 ZJH 重做一步
    expect(waitUntil([&] { return fnLast2() == 210; }), "redo goes forward to the second picture", QString::number(fnLast2()));
    expect(fnChip().contains(QStringLiteral("p2_b.png")), "chip follows the redo", fnChip());
    // 20261111 ZJH ③ 选第 1 路的卡尺点「下一张」：只动第 1 路，第 2 路不动
    pEd->focusNode(strSt, QStringLiteral("卡尺甲"));   // 20261111 ZJH 选第 1 路的卡尺
    pump(150);                                         // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("p1_a.png")) && !fnChip().contains(QStringLiteral("图像源 2")), "back on route 1 the chip is route 1's again", fnChip());
    pNext->click();                                                                  // 20261111 ZJH 下一张（第 1 路）
    expect(waitUntil([&] { return fnLast1() == 60; }), "next on route 1 changes route 1's picture", QString::number(fnLast1()));
    expect(fnLast2() == 210, "route 2 stays on its second picture", QString::number(fnLast2()));
    expect(QFileInfo(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage"))) == QFileInfo(strDir1 + QStringLiteral("/p1_b.png")),
           "route 1's setupImage holds its second picture", pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")));
    // 20261111 ZJH ④ 选第 2 路的图像源节点自己：同样认；「从文件打开…」换第 2 路的
    pEd->focusNode(strSt, QStringLiteral("图像源 2"));   // 20261111 ZJH 选第 2 路的图像源
    pump(150);                                           // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("p2_b.png")) && fnChip().contains(QStringLiteral("图像源 2")), "selecting route 2's source itself shows route 2's picture", fnChip());
    pEd->setPickSetupImageFn([strDir2](const QString&) { return strDir2 + QStringLiteral("/p2_c.png"); });   // 20261111 ZJH 「从文件打开…」选第 2 路的第三张
    QString strWhy;                                      // 20261111 ZJH 换不了的原因
    expect(pEd->openSetupImageFile(&strWhy), "open file on route 2", strWhy);   // 20261111 ZJH 与点「从文件打开…」同一条路
    expect(waitUntil([&] { return fnLast2() == 220; }), "open file switches route 2 to the picked picture", QString::number(fnLast2()));
    expect(fnChip().contains(QStringLiteral("p2_c.png")), "chip says the picked picture", fnChip());
    expect(QFileInfo(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage"))) == QFileInfo(strDir1 + QStringLiteral("/p1_b.png")), "route 1 still untouched by route 2's open file");
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 routefirstbad（多图像源调机图第 2 件）：第 1 路的文件夹不存在（钉不到图）——第 2 路照样钉住自己的第一张，每次试跑都在它上面，
//   不再退回各自读盘（文件夹来源每跑一次翻一张）；第 1 路自己报它的错（节点错误、顶栏点名这一路）
// ============================================================================
int scenarioRouteFirstBad(const QString& strRoot) {
    const QString strDir2 = strRoot + QStringLiteral("/rf2");   // 20261111 ZJH 第 2 路的图片文件夹
    QDir().mkpath(strDir2);                                     // 20261111 ZJH 建目录
    writeGrayPng(strDir2 + QStringLiteral("/p2_a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路两张：灰 200 / 210
    writeGrayPng(strDir2 + QStringLiteral("/p2_b.png"), 96, 72, 210.0);   // 20261111 ZJH 第二张
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strRoot + QStringLiteral("/no_such_dir"), strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景发起
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    // 20261111 ZJH 点三次「试跑一帧」：第 2 路三次都是它自己的第一张（原来第 1 路钉不到图，第 2 路退回读盘：200 / 210 / 200 …）
    for (int i = 1; i <= 3; ++i) {
        emit pBar->trialRunClicked();                                                     // 20261111 ZJH 与用户点顶栏同一条路
        expect(waitUntil([&] { return log.lstPix2.size() >= i; }), "a trial run comes back", pBar->hintText());   // 20261111 ZJH 等它回来
    }
    expect(log.lstPix2 == QList<int>({200, 200, 200}), "route 2 stays on its pinned first picture while route 1 has no picture",
           QString::number(log.lstPix2.value(0)) + QLatin1Char(',') + QString::number(log.lstPix2.value(1)) + QLatin1Char(',') + QString::number(log.lstPix2.value(2)));
    expect(log.lstOk2.value(0) == 1, "route 2's image source runs fine", QString::number(log.lstOk2.value(0)));
    // 20261111 ZJH 第 1 路自己报错：节点没出图、不是 Ok、有原因；顶栏提示点名它
    expect(log.lstPix1.value(0) == -1 && log.lstOk1.value(0) == 0 && !log.lstErr1.value(0).isEmpty(), "route 1's image source reports its own error",
           QString::number(log.lstPix1.value(0)) + QLatin1Char(' ') + QString::number(log.lstOk1.value(0)) + QLatin1Char(' ') + log.lstErr1.value(0));
    std::printf("info hint=%s\n", qPrintable(log.lstHint.value(0)));   // 20261111 ZJH 看一眼顶栏说了什么
    expect(log.lstHint.value(0).contains(QStringLiteral("图像源：")) && log.lstHint.value(0).contains(QStringLiteral("no_such_dir")), "the top bar names the failing route and its path", log.lstHint.value(0));
    // 20261111 ZJH 选第 2 路的卡尺：小签是第 2 路第一张；选第 1 路：说没有调机图
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路
    pump(150);                                                           // 20261111 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("p2_a.png")), "route 2's chip shows its pinned picture", pStrip->setupChipText());
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺甲"));   // 20261111 ZJH 选第 1 路
    pump(150);                                                           // 20261111 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("没有调机图")), "route 1's chip says it has no setup image", pStrip->setupChipText());
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 routefolderbad（多图像源调机图第 3 件）：文件夹里按名字排第一的那张读不出——第 1 / 2 路都钉按名字排下来第一张读得出的，
//   每次试跑都在它上面（不再静默翻图）；两路一张读得出的都没有时，图像源节点自己读盘、报它自己的错，别的路不受影响
// ============================================================================
int scenarioRouteFolderBad(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/rb1"), strDir2 = strRoot + QStringLiteral("/rb2"), strDirBad = strRoot + QStringLiteral("/rb_bad");   // 20261111 ZJH 两路与全坏的文件夹
    QDir().mkpath(strDir1);     // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);     // 20261111 ZJH 建目录
    QDir().mkpath(strDirBad);   // 20261111 ZJH 建目录
    writeBadPng(strDir1 + QStringLiteral("/q1_a.png"));                    // 20261111 ZJH 第 1 路排第一的读不出
    writeGrayPng(strDir1 + QStringLiteral("/q1_b.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路排第二的是好的
    writeGrayPng(strDir1 + QStringLiteral("/q1_c.png"), 64, 48, 60.0);    // 20261111 ZJH 第三张
    writeBadPng(strDir2 + QStringLiteral("/q2_a.png"));                    // 20261111 ZJH 第 2 路排第一的读不出
    writeGrayPng(strDir2 + QStringLiteral("/q2_b.png"), 96, 72, 210.0);   // 20261111 ZJH 第 2 路排第二的是好的
    writeGrayPng(strDir2 + QStringLiteral("/q2_c.png"), 96, 72, 220.0);   // 20261111 ZJH 第三张
    writeBadPng(strDirBad + QStringLiteral("/z_a.png"));                   // 20261111 ZJH 全坏的文件夹：只有一张还读不出
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strDir1, strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景发起
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    // 20261111 ZJH 小签：第 1 路钉第二张、第 2 路也钉第二张
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺甲"));   // 20261111 ZJH 选第 1 路
    pump(150);                                                           // 20261111 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("q1_b.png")), "route 1 skips its unreadable first picture", pStrip->setupChipText());
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路
    pump(150);                                                           // 20261111 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("q2_b.png")), "route 2 skips its unreadable first picture", pStrip->setupChipText());
    // 20261111 ZJH 点三次「试跑一帧」：两路都稳在自己读得出的第一张上
    for (int i = 1; i <= 3; ++i) {
        emit pBar->trialRunClicked();                                                     // 20261111 ZJH 与用户点顶栏同一条路
        expect(waitUntil([&] { return log.lstPix2.size() >= i; }), "a trial run comes back", pBar->hintText());   // 20261111 ZJH 等它回来
    }
    expect(log.lstPix2 == QList<int>({210, 210, 210}), "route 2 runs three times on its first readable picture",
           QString::number(log.lstPix2.value(0)) + QLatin1Char(',') + QString::number(log.lstPix2.value(1)) + QLatin1Char(',') + QString::number(log.lstPix2.value(2)));
    expect(log.lstPix1 == QList<int>({50, 50, 50}), "route 1 runs three times on its first readable picture",
           QString::number(log.lstPix1.value(0)) + QLatin1Char(',') + QString::number(log.lstPix1.value(1)) + QLatin1Char(',') + QString::number(log.lstPix1.value(2)));
    // 20261111 ZJH 第 2 路的文件夹换成全坏的：一张都读不出——不进表，图像源节点自己读盘、报它自己的错；第 1 路不受影响
    QString strWhy;   // 20261111 ZJH 写参数失败的原因
    expect(pEd->setParamValue(QStringLiteral("图像源 2"), QStringLiteral("imageFile"), strDirBad, &strWhy), "point route 2 at the all-bad folder", strWhy);
    pump(150);        // 20261111 ZJH 写进方案
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路（面板与小签跟上）
    pump(150);                                                           // 20261111 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("没有调机图")), "route 2's chip says no setup image when nothing is readable", pStrip->setupChipText());
    const int nBefore = static_cast<int>(log.lstPix2.size());   // 20261111 ZJH 之前回来几次
    emit pBar->trialRunClicked();             // 20261111 ZJH 再试跑
    expect(waitUntil([&] { return log.lstPix2.size() > nBefore; }), "the run after pointing at the bad folder comes back", pBar->hintText());
    expect(log.lstPix2.last() == -1 && log.lstOk2.last() == 0 && !log.lstErr2.last().isEmpty(), "route 2's image source reports its own read error",
           QString::number(log.lstPix2.last()) + QLatin1Char(' ') + QString::number(log.lstOk2.last()) + QLatin1Char(' ') + log.lstErr2.last());
    expect(log.lstPix1.last() == 50, "route 1 is not affected", QString::number(log.lstPix1.last()));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 routeroi（多图像源调机图第 4 件）：没试跑、也没有这一路的结果图时，在第 2 路的卡尺上点「在图上画」——大图是第 2 路那张
//   （96×72，不是第 1 路的 64×48：框的坐标是按画面上那张图算的），画框期间、松手挂手柄 / 取消之后都是；试跑之后再画同样
// ============================================================================
int scenarioRouteRoi(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/ro1"), strDir2 = strRoot + QStringLiteral("/ro2");   // 20261111 ZJH 两路的图片文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/a.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路 64×48
    writeGrayPng(strDir2 + QStringLiteral("/a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路 96×72
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strDir1, strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261111 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261111 ZJH 工具面板（「在图上画」从它发）
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());      // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261111 ZJH 本地试跑的执行器
    expect(pWs && pBar && pStrip && pRunner, "workspace, tool bar, preview strip and runner found");
    if (!pWs || !pBar || !pStrip || !pRunner) return 1;                    // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景发起
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(1000, 700);                // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    HalconView* pView = pStrip->view();       // 20261111 ZJH 大图
    expect(pView != nullptr, "strip has a view");
    if (!pView) return 1;                     // 20261111 ZJH 没有大图测不下去
    const QString strSt = QString::fromLatin1(kSt);   // 20261111 ZJH 工位名
    // 20261111 ZJH 一次「在图上画」：点第 2 路卡尺乙的测量框，记下画框期间画面上的尺寸，手发一个超出第 1 路图幅的框，再取消
    const auto fnDrawOnRoute2 = [&](const char* szRound) {
        pEd->focusNode(strSt, QStringLiteral("卡尺乙"));                                       // 20261111 ZJH 选第 2 路的卡尺
        pump(150);                                                                            // 20261111 ZJH 界面跟上
        emit pWs->roiRequested(QStringLiteral("卡尺乙"), QStringLiteral("measureRoi"));        // 20261111 ZJH 与点「在图上画」同一条路
        pump(150);                                                                            // 20261111 ZJH 进画框态
        expect(pView->roiDrawing(), (std::string("box draw starts on route 2 ") + szRound).c_str(), pBar->hintText());
        expect(shownSizeOf(pView) == QStringLiteral("96x72"), (std::string("while drawing, the big image is route 2's picture ") + szRound).c_str(), shownSizeOf(pView));
        // 20261111 ZJH 手发一个超出第 1 路图幅（64 列）的框：松手就写进参数，不被第 1 路图幅裁掉
        emit pView->roiDrawn(QVariantMap{{QStringLiteral("row"), 36.0}, {QStringLiteral("col"), 85.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 8.0}, {QStringLiteral("len2"), 4.0}});
        pump(200);                                                                            // 20261111 ZJH 写进参数
        expect(std::fabs(effParam(pRig, QStringLiteral("卡尺乙"), "measureRoi").toMap().value(QStringLiteral("col")).toDouble() - 85.0) < 0.5,
               (std::string("the box beyond route 1's width is written as drawn ") + szRound).c_str(),
               QString::number(effParam(pRig, QStringLiteral("卡尺乙"), "measureRoi").toMap().value(QStringLiteral("col")).toDouble()));
        expect(shownSizeOf(pView) == QStringLiteral("96x72"), (std::string("after the box lands the big image is still route 2's picture ") + szRound).c_str(), shownSizeOf(pView));
        emit pStrip->roiCancel();                                                              // 20261111 ZJH 收掉这次框选（离屏挂不上手柄：控制器那头已经收了，这句是保险）
        pView->cancelRoiDraw();                                                                // 20261111 ZJH 离屏手发 roiDrawn 会把视图留在画框态（同 drawtrial 场景的注）：自己退出
        pump(200);                                                                            // 20261111 ZJH 收尾
        expect(!pView->roiDrawing(), (std::string("the box draw is closed ") + szRound).c_str());
        expect(shownSizeOf(pView) == QStringLiteral("96x72"), (std::string("after closing the big image is still route 2's picture ") + szRound).c_str(), shownSizeOf(pView));
    };
    // 20261111 ZJH ① 没试跑
    fnDrawOnRoute2("before a trial run");
    // 20261111 ZJH ② 试跑一帧之后再画
    QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);   // 20261111 ZJH 盯试跑回来
    emit pBar->trialRunClicked();                             // 20261111 ZJH 试跑
    for (int i = 0; i < 400 && spyRun.isEmpty(); ++i) pump(50);   // 20261111 ZJH 最多等 20 s
    pump(200);                                                // 20261111 ZJH 回来之后界面跟上
    expect(!spyRun.isEmpty(), "the trial run comes back", pBar->hintText());
    fnDrawOnRoute2("after a trial run");
    // 20261111 ZJH ③ 第 1 路的卡尺画框：画面是第 1 路那张（零变化）
    pEd->focusNode(strSt, QStringLiteral("卡尺甲"));   // 20261111 ZJH 选第 1 路
    pump(150);                                         // 20261111 ZJH 界面跟上
    emit pWs->roiRequested(QStringLiteral("卡尺甲"), QStringLiteral("measureRoi"));   // 20261111 ZJH 点「在图上画」
    pump(150);                                                                       // 20261111 ZJH 进画框态
    expect(pView->roiDrawing() && shownSizeOf(pView) == QStringLiteral("64x48"), "route 1 draws on route 1's own picture", shownSizeOf(pView));
    emit pStrip->roiCancel();                                                        // 20261111 ZJH 收掉
    pump(150);                                                                       // 20261111 ZJH 收尾
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（S1 / G1 / G5）场景 routecache：两个图片文件夹来源（第 2 路六张图）
//   ① 第 2 路连翻五张：缓存里这一路只留当前那一张（条数不随翻图涨）；
//   ② 记下的图有效时：切选第 1 / 2 路的节点、试跑都不再列文件夹目录；
//   ③ 第 2 路把 imageFile 改指到另一个文件夹：不再钉旧文件夹那张，钉新文件夹里的第一张，小签说记下的图不在当前文件夹里
// ============================================================================
int scenarioRouteCache(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/rc1"), strDir2 = strRoot + QStringLiteral("/rc2"), strDir3 = strRoot + QStringLiteral("/rc3");   // 20261111 ZJH 两路与「改指过去」的文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir3);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/c1_a.png"), 64, 48, 50.0);   // 20261111 ZJH 第 1 路一张
    for (int i = 0; i < 6; ++i) writeGrayPng(strDir2 + QStringLiteral("/c2_%1.png").arg(i), 96, 72, 100.0 + 10.0 * i);   // 20261111 ZJH 第 2 路六张：灰 100、110……150
    writeGrayPng(strDir3 + QStringLiteral("/c3_a.png"), 80, 60, 180.0);   // 20261111 ZJH 另一个文件夹：80×60，灰 180
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strDir1, strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景与被测代码发起
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    HalconView* pView = pStrip->view();       // 20261111 ZJH 大图
    expect(pView != nullptr, "strip has a view");
    if (!pView) return 1;                     // 20261111 ZJH 没有大图测不下去
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    QToolButton* pNext = pStrip->findChild<QToolButton*>(QStringLiteral("setupNext"));   // 20261111 ZJH 「下一张 ›」
    expect(pNext != nullptr, "next button found");
    if (!pNext) return 1;                                  // 20261111 ZJH 没有就测不下去
    const QString strSt = QString::fromLatin1(kSt);        // 20261111 ZJH 工位名
    const auto fnChip = [pStrip]() { return pStrip->setupChipText(); };   // 20261111 ZJH 小签全文
    const auto fnLast2 = [&log]() { return log.lstPix2.isEmpty() ? -2 : log.lstPix2.last(); };   // 20261111 ZJH 第 2 路最近一次出图的灰度
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路的卡尺
    pump(150);                                         // 20261111 ZJH 界面跟上
    // 20261111 ZJH ① S1：连翻五张，每翻一张等它在新图上跑回来
    for (int i = 1; i <= 5; ++i) {
        pNext->click();                                                                                  // 20261111 ZJH 与用户点同一条路
        expect(waitUntil([&] { return fnLast2() == 100 + 10 * i; }), "next flips route 2 to the next picture", QString::number(fnLast2()));
    }
    expect(fnChip().contains(QStringLiteral("c2_5.png")), "the chip says route 2's sixth picture", fnChip());
    // 20261111 ZJH 缓存：每一路只留当前那一张（第 1 路不走这里）。原来每翻一张就永久留一份原图帧：20 MP 彩图翻 100 张约 6 GB
    expect(pEd->secondaryPinCacheSizeForTest() <= 1, "the route pin cache keeps only the current picture per route", QString::number(pEd->secondaryPinCacheSizeForTest()));
    // 20261111 ZJH ② G5：记下的图有效——切选、试跑、再读小签都不碰文件夹目录
    const int nScans0 = pEd->secondaryDirScansForTest();   // 20261111 ZJH 此刻列过几次
    pEd->focusNode(strSt, QStringLiteral("卡尺甲"));       // 20261111 ZJH 选第 1 路
    pump(150);                                             // 20261111 ZJH 界面跟上
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));       // 20261111 ZJH 选回第 2 路
    pump(150);                                             // 20261111 ZJH 界面跟上
    const int nRuns0 = static_cast<int>(log.lstPix2.size());   // 20261111 ZJH 试跑前回来几次
    emit pBar->trialRunClicked();                          // 20261111 ZJH 试跑（要问各路钉的图）
    expect(waitUntil([&] { return log.lstPix2.size() > nRuns0; }), "the trial run comes back", pBar->hintText());
    expect(pEd->secondaryDirScansForTest() == nScans0, "a valid stored picture does not list the folder again", QString::number(pEd->secondaryDirScansForTest() - nScans0));
    // 20261111 ZJH ③ G1：第 2 路改指到另一个文件夹——旧文件夹那张不再算调机图
    QString strWhy;   // 20261111 ZJH 写参数失败的原因
    expect(pEd->setParamValue(QStringLiteral("图像源 2"), QStringLiteral("imageFile"), strDir3, &strWhy), "point route 2 at the other folder", strWhy);
    pump(200);        // 20261111 ZJH 写进方案
    pEd->focusNode(strSt, QStringLiteral("卡尺甲"));   // 20261111 ZJH 换一下选中再选回，小签重摆
    pump(100);                                         // 20261111 ZJH 界面跟上
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路
    pump(200);                                         // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("图像源 2）：c3_a.png")), "route 2 pins the new folder's first picture, not the old folder's stored one", fnChip());
    expect(fnChip().contains(QStringLiteral("不在当前图像源的文件夹")), "the chip says the stored picture is not in the current folder", fnChip());
    // 20261111 ZJH 再试跑一次：第 2 路这一轮吃的是新文件夹那张（灰 180）
    const int nRuns1 = static_cast<int>(log.lstPix2.size());   // 20261111 ZJH 试跑前回来几次
    emit pBar->trialRunClicked();                              // 20261111 ZJH 试跑
    expect(waitUntil([&] { return log.lstPix2.size() > nRuns1; }), "the run after switching folders comes back", pBar->hintText());
    expect(fnLast2() == 180, "route 2 now runs on the new folder's first picture", QString::number(fnLast2()));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 geoedgeoff：几何运算 nodeA 选了单边模式的卡尺——「取卡尺的边」下拉里第二边 / 两边中点置灰（工具工作区的菜单与右栏属性面板的下拉各一份），
//   当前值已是第二边时不被改掉；卡尺改回边对模式、重新选中几何运算后不再灰
// ============================================================================
int scenarioGeoEdgeOff(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;                                         // 20261111 ZJH 夹具缺省流程：[2] 几何运算、[3] 卡尺
        flow.nodes[3].params.set(QStringLiteral("mode"), QStringLiteral("pos"));         // 20261111 ZJH 卡尺：单边找位
        flow.nodes[2].params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺"));       // 20261111 ZJH 几何运算 A 读这把卡尺
        flow.nodes[2].params.set(QStringLiteral("edgeA"), QStringLiteral("edge2"));      // 20261111 ZJH 当前值已是第二边
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());   // 20261111 ZJH 工具工作区
    expect(pWs != nullptr, "workspace found");
    if (!pWs) return 1;                                                 // 20261111 ZJH 没有就测不下去
    const QString strSt = QString::fromLatin1(kSt);                     // 20261111 ZJH 工位名
    pEd->focusNode(strSt, QStringLiteral("几何运算"));                  // 20261111 ZJH 选中几何运算
    pump(200);                                                          // 20261111 ZJH 界面跟上
    const QString strA = QStringLiteral("edgeA");                       // 20261111 ZJH 键
    // 20261111 ZJH 工作区菜单：第一边能点、第二边与两边中点灰着
    expect(pWs->enumOptionEnabled(strA, QStringLiteral("edge1")), "workspace: first edge stays selectable");
    expect(!pWs->enumOptionEnabled(strA, QStringLiteral("edge2")), "workspace: second edge is greyed out for a single-edge caliper");
    expect(!pWs->enumOptionEnabled(strA, QStringLiteral("mid")), "workspace: midpoint is greyed out for a single-edge caliper");
    pWs->pickEnumOption(strA, QStringLiteral("mid"));                   // 20261111 ZJH 点灰项：什么都不该发生
    pump(100);                                                          // 20261111 ZJH 点了之后的下一拍
    expect(pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("edgeA")) == QStringLiteral("edge2"), "the stored value stays second edge",
           pRig->liveParam(QStringLiteral("几何运算"), QStringLiteral("edgeA")));
    // 20261111 ZJH 右栏属性面板：下拉的灰项（按键找编辑器，读条目是否可用）
    PropertyPanel* pPanel = qobject_cast<PropertyPanel*>(pEd->propsWidget());   // 20261111 ZJH 右栏参数面板
    if (!pPanel && pEd->propsWidget()) pPanel = pEd->propsWidget()->findChild<PropertyPanel*>();
    expect(pPanel != nullptr, "property panel found");
    if (!pPanel) return 1;                                              // 20261111 ZJH 没有就测不下去
    // 20261111 ZJH 找 edgeA 的下拉，返回 取值 → 能不能选（页面重摆后每次重取）
    const auto fnPanelItems = [&]() {
        QMap<QString, bool> map;                                        // 20261111 ZJH 取值 → 可选
        for (QComboBox* pCombo : pPanel->findChildren<QComboBox*>()) {  // 20261111 ZJH 逐个下拉
            if (pCombo->property("qzKey").toString() != QStringLiteral("edgeA")) continue;   // 20261111 ZJH 不是 edgeA 那个
            const auto* pItems = qobject_cast<QStandardItemModel*>(pCombo->model());         // 20261111 ZJH 条目模型
            if (!pItems) continue;                                       // 20261111 ZJH 不是标准条目模型
            for (int i = 0; i < pItems->rowCount(); ++i) map.insert(pCombo->itemData(i).toString(), pItems->item(i)->isEnabled());   // 20261111 ZJH 逐项
        }
        return map;                                                      // 20261111 ZJH 交回
    };
    QMap<QString, bool> mapItems = fnPanelItems();                       // 20261111 ZJH 此刻的各项
    expect(mapItems.size() == 3, "property panel: edgeA drop-down has three items", QString::number(mapItems.size()));
    expect(mapItems.value(QStringLiteral("edge1"), false), "property panel: first edge stays selectable");
    expect(!mapItems.value(QStringLiteral("edge2"), true), "property panel: second edge is greyed out for a single-edge caliper");
    expect(!mapItems.value(QStringLiteral("mid"), true), "property panel: midpoint is greyed out for a single-edge caliper");
    // 20261111 ZJH 卡尺改成边对模式、重新选中几何运算：不再灰
    QString strWhy;                                                      // 20261111 ZJH 写参数失败的原因
    expect(pEd->setParamValue(QStringLiteral("卡尺"), QStringLiteral("mode"), QStringLiteral("pairs"), &strWhy), "caliper to pair mode", strWhy);
    pump(200);                                                           // 20261111 ZJH 写进方案
    pEd->focusNode(strSt, QStringLiteral("卡尺"));                       // 20261111 ZJH 换一下选中
    pump(150);                                                           // 20261111 ZJH 界面跟上
    pEd->focusNode(strSt, QStringLiteral("几何运算"));                   // 20261111 ZJH 再选回来（表单重建）
    pump(200);                                                           // 20261111 ZJH 界面跟上
    expect(pWs->enumOptionEnabled(strA, QStringLiteral("edge2")) && pWs->enumOptionEnabled(strA, QStringLiteral("mid")), "workspace: nothing greyed once the caliper is in pair mode");
    mapItems = fnPanelItems();                                           // 20261111 ZJH 页面重摆后重取
    expect(mapItems.value(QStringLiteral("edge2"), false) && mapItems.value(QStringLiteral("mid"), false), "property panel: nothing greyed once the caliper is in pair mode");
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 routeclean：第 2 路起的钉图缓存里，已删 / 已改名节点的条目在下一次算各路钉图（试跑）时清掉；留着的不受影响
// ============================================================================
int scenarioRouteClean(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/cl1"), strDir2 = strRoot + QStringLiteral("/cl2"), strDir3 = strRoot + QStringLiteral("/cl3");   // 20261111 ZJH 三路的文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir3);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/a.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路
    writeGrayPng(strDir2 + QStringLiteral("/a.png"), 96, 72, 100.0);   // 20261111 ZJH 第 2 路
    writeGrayPng(strDir3 + QStringLiteral("/a.png"), 80, 60, 150.0);   // 20261111 ZJH 第 3 路
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        buildTwoRouteFlow(sol, strDir1, strDir2);                                  // 20261111 ZJH 两路
        qv::Flow& flow = sol.stations[0].flow;                                     // 20261111 ZJH 再加第 3 路
        flow.nodes << mk(QStringLiteral("图像源 3"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺丙"), QStringLiteral("Caliper"));
        flow.nodes[4].params.set(QStringLiteral("source"), QStringLiteral("folder"));       // 20261111 ZJH 第 3 路：图片文件夹
        flow.nodes[4].params.set(QStringLiteral("imageFile"), strDir3);                     // 20261111 ZJH 指着第 3 个目录
        flow.nodes[5].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 3.image"));   // 20261111 ZJH 卡尺丙读第 3 路
        flow.edges << qv::FlowEdge{QStringLiteral("图像源 3"), QStringLiteral("卡尺丙")};
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pRunner, "tool bar and runner found");
    if (!pBar || !pRunner) return 1;                                    // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景发起
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    const auto fnRun = [&]() {                             // 20261111 ZJH 试跑一次并等它回来
        const int nBefore = static_cast<int>(log.lstPix2.size());   // 20261111 ZJH 之前回来几次
        emit pBar->trialRunClicked();                      // 20261111 ZJH 与用户点顶栏同一条路
        return waitUntil([&] { return log.lstPix2.size() > nBefore; });
    };
    expect(fnRun(), "first trial run comes back", pBar->hintText());
    QStringList lstKeys = pEd->secondaryPinCacheKeysForTest();   // 20261111 ZJH 缓存里现有哪几路
    lstKeys.sort();                                              // 20261111 ZJH 排序后比
    expect(lstKeys == QStringList({QStringLiteral("图像源 2"), QStringLiteral("图像源 3")}), "both routes are cached after a run", lstKeys.join(QLatin1Char(',')));
    // 20261111 ZJH ① 删掉第 3 路图像源（连它的卡尺）：下一次试跑之后缓存里没有它
    QString strWhy;   // 20261111 ZJH 失败原因
    expect(pEd->deleteNodes({QStringLiteral("图像源 3"), QStringLiteral("卡尺丙")}, &strWhy), "delete route 3", strWhy);
    pump(200);        // 20261111 ZJH 界面跟上
    expect(fnRun(), "a trial run after the deletion comes back", pBar->hintText());
    lstKeys = pEd->secondaryPinCacheKeysForTest();   // 20261111 ZJH 再看
    expect(lstKeys == QStringList({QStringLiteral("图像源 2")}), "the deleted route's entry is dropped", lstKeys.join(QLatin1Char(',')));
    // 20261111 ZJH ② 第 2 路改名：旧名的条目不留
    QString strErr;   // 20261111 ZJH 改名失败原因
    expect(const_cast<FlowCanvasModel&>(pEd->draftModel()).renameNode(QStringLiteral("图像源 2"), QStringLiteral("图像源 乙"), &strErr), "rename route 2's image source", strErr);
    pump(200);        // 20261111 ZJH 界面跟上
    fnRun();          // 20261111 ZJH 再算一次各路钉图（回不回来都行：只看缓存）
    lstKeys = pEd->secondaryPinCacheKeysForTest();   // 20261111 ZJH 再看
    expect(!lstKeys.contains(QStringLiteral("图像源 2")), "the renamed route's old-name entry is dropped", lstKeys.join(QLatin1Char(',')));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 routedirttl：「文件夹里选中的那张」按目录签名缓存，网络盘上目录修改时刻不更新时新放进去的图认不到——
//   5 秒内再问不列目录；过 5 秒再问重列、认到新图；试跑与「下一张」这类用户显式动作不看时限、立即重列。时钟钉住，目录修改时刻每次放图后拨回原值
// ============================================================================
// 20261111 ZJH 把目录的修改时刻写回 ftOld（模拟网络盘上放了新文件、目录修改时刻不更新）
void restoreDirMtime(const QString& strDir, const FILETIME& ftOld) {
    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(strDir).utf16()), FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);   // 20261111 ZJH 打开目录（备份语义才能开目录）
    if (h == INVALID_HANDLE_VALUE) return;                                                  // 20261111 ZJH 打不开：不拨
    SetFileTime(h, nullptr, nullptr, &ftOld);                                               // 20261111 ZJH 只改修改时刻
    CloseHandle(h);                                                                         // 20261111 ZJH 关
}
// 20261111 ZJH 读目录的修改时刻
FILETIME readDirMtime(const QString& strDir) {
    FILETIME ft{};                                                                          // 20261111 ZJH 交回的时刻
    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(strDir).utf16()), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);    // 20261111 ZJH 打开目录
    if (h == INVALID_HANDLE_VALUE) return ft;                                               // 20261111 ZJH 打不开：全零
    GetFileTime(h, nullptr, nullptr, &ft);                                                  // 20261111 ZJH 读修改时刻
    CloseHandle(h);                                                                         // 20261111 ZJH 关
    return ft;                                                                              // 20261111 ZJH 交回
}

int scenarioRouteDirTtl(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/tt1"), strDir2 = strRoot + QStringLiteral("/tt2");   // 20261111 ZJH 两路的文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/m.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路一张
    writeGrayPng(strDir2 + QStringLiteral("/m.png"), 96, 72, 100.0);   // 20261111 ZJH 第 2 路：m.png 灰 100
    writeGrayPng(strDir2 + QStringLiteral("/n.png"), 96, 72, 110.0);   // 20261111 ZJH n.png 灰 110
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strDir1, strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    pStrip->setParent(nullptr);               // 20261111 ZJH 预览条露面
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    QToolButton* pNext = pStrip->findChild<QToolButton*>(QStringLiteral("setupNext"));   // 20261111 ZJH 「下一张 ›」
    expect(pNext != nullptr, "next button found");
    if (!pNext) return 1;                                  // 20261111 ZJH 没有就测不下去
    qint64 nClockMs = 1000000;                             // 20261111 ZJH 假钟（毫秒）
    pEd->setSecondaryClockFnForTest([&nClockMs] { return nClockMs; });   // 20261111 ZJH 钉住时钟
    const QString strSt = QString::fromLatin1(kSt);        // 20261111 ZJH 工位名
    const FILETIME ftDir = readDirMtime(strDir2);          // 20261111 ZJH 第 2 路目录此刻的修改时刻（之后每次放图后拨回）
    // 20261111 ZJH 在第 2 路目录放一张排最前的新图，再把目录修改时刻拨回原值（网络盘不更新目录时刻）
    const auto fnDrop = [&](const char* szName, double dGray) {
        writeGrayPng(strDir2 + QStringLiteral("/") + QString::fromLatin1(szName), 96, 72, dGray);   // 20261111 ZJH 放图
        restoreDirMtime(strDir2, ftDir);                                                           // 20261111 ZJH 拨回目录修改时刻
    };
    // 20261111 ZJH 先后选第 1 / 2 路（让第 2 路问一次钉图）
    const auto fnReselect = [&]() {
        pEd->focusNode(strSt, QStringLiteral("卡尺甲"));   // 20261111 ZJH 选第 1 路
        pump(100);                                         // 20261111 ZJH 界面跟上
        pEd->focusNode(strSt, QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路
        pump(150);                                         // 20261111 ZJH 界面跟上
    };
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));       // 20261111 ZJH 选第 2 路：第一次问，列目录
    pump(200);                                             // 20261111 ZJH 界面跟上
    const int nScans1 = pEd->secondaryDirScansForTest();   // 20261111 ZJH 此刻列过几次
    expect(nScans1 >= 1, "the first ask lists the folder", QString::number(nScans1));
    expect(pStrip->setupChipText().contains(QStringLiteral("m.png")), "route 2 pins m.png first", pStrip->setupChipText());
    // 20261111 ZJH ① 5 秒内：放了新图、目录修改时刻没变，再问不列目录、还是 m.png
    fnDrop("0_new.png", 200.0);                            // 20261111 ZJH 排最前的新图
    nClockMs += 1000;                                      // 20261111 ZJH 过 1 秒
    fnReselect();                                          // 20261111 ZJH 再问
    expect(pEd->secondaryDirScansForTest() == nScans1, "within the time limit the folder is not listed again", QString::number(pEd->secondaryDirScansForTest() - nScans1));
    expect(pStrip->setupChipText().contains(QStringLiteral("m.png")), "within the limit the chip still says m.png", pStrip->setupChipText());
    // 20261111 ZJH ② 过 5 秒：再问重列一次，认到新放进去的排最前的图
    nClockMs += 6000;                                      // 20261111 ZJH 再过 6 秒（距上次列目录 7 秒）
    fnReselect();                                          // 20261111 ZJH 再问
    expect(pEd->secondaryDirScansForTest() == nScans1 + 1, "after the time limit the folder is listed once more", QString::number(pEd->secondaryDirScansForTest() - nScans1));
    expect(pStrip->setupChipText().contains(QStringLiteral("0_new.png")), "after the limit the new first picture is pinned", pStrip->setupChipText());
    // 20261111 ZJH ③ 手动试跑：不看时限、立即重列（又放一张更靠前的图、仍在 5 秒内）
    const int nScans2 = pEd->secondaryDirScansForTest();   // 20261111 ZJH 此刻列过几次
    fnDrop("00_newer.png", 210.0);                         // 20261111 ZJH 更靠前的新图
    nClockMs += 1000;                                      // 20261111 ZJH 过 1 秒
    const int nRuns0 = static_cast<int>(log.lstPix2.size());   // 20261111 ZJH 试跑前回来几次
    emit pBar->trialRunClicked();                          // 20261111 ZJH 手动试跑
    expect(waitUntil([&] { return log.lstPix2.size() > nRuns0; }), "the trial run comes back", pBar->hintText());
    expect(pEd->secondaryDirScansForTest() == nScans2 + 1, "a manual trial run lists the folder at once", QString::number(pEd->secondaryDirScansForTest() - nScans2));
    expect(log.lstPix2.last() == 210, "the trial run runs on the newest first picture", QString::number(log.lstPix2.last()));
    // 20261111 ZJH ④ 「下一张」：不看时限、立即重列
    const int nScans3 = pEd->secondaryDirScansForTest();   // 20261111 ZJH 此刻列过几次
    fnDrop("000_x.png", 220.0);                            // 20261111 ZJH 再放一张更靠前的
    nClockMs += 1000;                                      // 20261111 ZJH 过 1 秒
    pNext->click();                                        // 20261111 ZJH 与用户点同一条路
    pump(300);                                             // 20261111 ZJH 界面跟上
    expect(pEd->secondaryDirScansForTest() == nScans3 + 1, "next picture lists the folder at once", QString::number(pEd->secondaryDirScansForTest() - nScans3));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（L4）场景 routeident：第 1 路的文件夹不存在（只有别的路各自钉了图，来历按「只有各路自己钉的」记）。
//   试跑之后第 2 路图像源的结果是新的；第 2 路文件夹里钉着的那张被替换（修改时刻变）后，结果不再算新的
// ============================================================================
int scenarioRouteIdent(const QString& strRoot) {
    const QString strDir2 = strRoot + QStringLiteral("/ri2");   // 20261111 ZJH 第 2 路的图片文件夹
    QDir().mkpath(strDir2);                                     // 20261111 ZJH 建目录
    writeGrayPng(strDir2 + QStringLiteral("/p2_a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路一张：灰 200
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { buildTwoRouteFlow(sol, strRoot + QStringLiteral("/no_such_dir"), strDir2); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景发起
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    RouteRunLog log;                                       // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);         // 20261111 ZJH 接上
    emit pBar->trialRunClicked();                          // 20261111 ZJH 试跑一帧
    expect(waitUntil([&] { return log.lstPix2.size() >= 1; }), "a trial run comes back", pBar->hintText());
    expect(log.lstPix2.value(0) == 200, "route 2 ran on its pinned picture", QString::number(log.lstPix2.value(0)));
    expect(pEd->nodeResultFreshForTest(QStringLiteral("图像源 2")), "route 2's result is fresh right after the run");
    // 20261111 ZJH 第 2 路文件夹里钉着的那张被替换（同名、内容与修改时刻都变）
    writeGrayPng(strDir2 + QStringLiteral("/p2_a.png"), 96, 72, 150.0);   // 20261111 ZJH 换成灰 150
    {
        QFile f(strDir2 + QStringLiteral("/p2_a.png"));   // 20261111 ZJH 修改时刻拨到两分钟之后（不靠文件系统时间精度）
        if (f.open(QIODevice::ReadWrite)) {
            f.setFileTime(QDateTime::currentDateTime().addSecs(120), QFileDevice::FileModificationTime);
            f.close();
        }
    }
    expect(!pEd->nodeResultFreshForTest(QStringLiteral("图像源 2")), "after the pinned picture is replaced the old result is not fresh any more");
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（G2 / L2）场景 routemask：第 2 路带一个形状匹配（两路图幅不同：64×48 与 96×72）
//   ① L2：预览条没露面（视图没开窗，挂手柄挂不上）时点「在图上编辑」：「画框不撤替身」标志不残留
//   ② G2：选第 2 路的形状匹配点「训练」：参考图存的是第 2 路那张（96×72），不是第 1 路的；
//      点「编辑掩模」：大图是这张参考图（96×72，「全图」区域按它的图幅算）；取消之后大图放回第 2 路的图
// ============================================================================
int scenarioRouteMask(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/rm1"), strDir2 = strRoot + QStringLiteral("/rm2");   // 20261111 ZJH 两路的图片文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/a.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路 64×48
    writeGrayPng(strDir2 + QStringLiteral("/a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路 96×72
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        buildTwoRouteFlow(sol, strDir1, strDir2);                               // 20261111 ZJH 两路
        qv::Flow& flow = sol.stations[0].flow;                                  // 20261111 ZJH 再往第 2 路挂一个形状匹配
        flow.nodes << mk(QStringLiteral("形状匹配乙"), QStringLiteral("ShapeMatch"));
        flow.nodes.last().params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261111 ZJH 读第 2 路
        flow.edges << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("形状匹配乙")};            // 20261111 ZJH 接在第 2 路图像源下
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    PropertyPanel* pPanel = qobject_cast<PropertyPanel*>(pEd->propsWidget());   // 20261111 ZJH 右栏参数面板
    if (!pPanel && pEd->propsWidget()) pPanel = pEd->propsWidget()->findChild<PropertyPanel*>();
    expect(pBar && pStrip && pPanel, "tool bar, preview strip and property panel found");
    if (!pBar || !pStrip || !pPanel) return 1;                          // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑：试跑只由场景发起
    HalconView* pView = pStrip->view();       // 20261111 ZJH 大图
    expect(pView != nullptr, "strip has a view");
    if (!pView) return 1;                     // 20261111 ZJH 没有大图测不下去
    const QString strSt = QString::fromLatin1(kSt);   // 20261111 ZJH 工位名
    // 20261111 ZJH ① L2：还没露面（视图没开窗）：选第 2 路的卡尺，面板请求「在图上编辑」——挂不上手柄；标志不能残留
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路的卡尺
    pump(150);                                         // 20261111 ZJH 面板跟上
    emit pPanel->roiEditRequested(QStringLiteral("measureRoi"), QStringLiteral("rect2"),
                                  QVariantMap{{QStringLiteral("row"), 36.0}, {QStringLiteral("col"), 48.0}, {QStringLiteral("phi"), 0.0}, {QStringLiteral("len1"), 8.0}, {QStringLiteral("len2"), 4.0}});
    pump(100);                                         // 20261111 ZJH 收尾
    expect(!pView->roiEditing(), "the handle could not be attached without a window");
    expect(!pView->roiKeepsOverride(), "a failed inline edit does not leave the keep-the-stand-in flag set");
    // 20261111 ZJH ② G2：露面；选第 2 路的形状匹配，点「训练」
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(1000, 700);                // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(250);                                // 20261111 ZJH 界面跟上
    pEd->focusNode(strSt, QStringLiteral("形状匹配乙"));   // 20261111 ZJH 选第 2 路的形状匹配
    pump(200);                                             // 20261111 ZJH 面板与大图跟上
    expect(shownSizeOf(pView) == QStringLiteral("96x72"), "before training the big image is route 2's picture", shownSizeOf(pView));
    emit pPanel->buttonPressed(QStringLiteral("train"));   // 20261111 ZJH 与点「训练」同一条路
    pump(600);                                             // 20261111 ZJH 存参考图
    const QString strRef = quartz::foundation::Paths::recipes() + QLatin1Char('/') + quartz::vision::assetPrefixOf(pRig->sol) + QLatin1Char('/') + strSt
                           + QStringLiteral("/形状匹配乙.ref.png");   // 20261111 ZJH 参考图的位置
    expect(QFile::exists(strRef), "training wrote the reference image", strRef);
    QString strRefSize = QStringLiteral("none");   // 20261111 ZJH 参考图的「宽x高」
    if (QFile::exists(strRef)) {
        try {
            HalconCpp::HImage imgRef;                                       // 20261111 ZJH 读参考图
            imgRef.ReadImage(strRef.toStdString().c_str());
            Hlong nW = 0, nH = 0;                                           // 20261111 ZJH 宽、高
            imgRef.GetImageSize(&nW, &nH);
            strRefSize = QStringLiteral("%1x%2").arg(static_cast<qlonglong>(nW)).arg(static_cast<qlonglong>(nH));
        } catch (...) {
        }
    }
    expect(strRefSize == QStringLiteral("96x72"), "the reference image saved for a route 2 tool is route 2's picture, not route 1's", strRefSize);
    // 20261111 ZJH 点「编辑掩模」：大图是参考图；「全图」区域按它的图幅算
    emit pPanel->buttonPressed(QStringLiteral("editMask"));   // 20261111 ZJH 进掩模会话
    pump(300);                                                // 20261111 ZJH 会话摆好
    expect(shownSizeOf(pView) == QStringLiteral("96x72"), "in the mask session the big image is route 2's reference picture", shownSizeOf(pView));
    emit pStrip->regionCancel();   // 20261111 ZJH 取消会话
    pump(300);                     // 20261111 ZJH 收尾
    expect(shownSizeOf(pView) == QStringLiteral("96x72"), "after the session the big image is route 2's picture again", shownSizeOf(pView));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图复核：场景 routeempty——第 2 路图片文件夹是空的（钉不到图）：第 2 路形状匹配点「训练」，
//   存下的参考图不能是第 1 路的图（64×48）：这一路取不到钉住的图时退回预览条当前帧的老路，不是拿第 1 路的调机图顶替
// ============================================================================
int scenarioRouteEmpty(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/re1"), strDir2 = strRoot + QStringLiteral("/re2");   // 20261111 ZJH 两路的图片文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 第 2 路建了目录但不放图
    writeGrayPng(strDir1 + QStringLiteral("/a.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路 64×48
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        buildTwoRouteFlow(sol, strDir1, strDir2);                               // 20261111 ZJH 两路
        qv::Flow& flow = sol.stations[0].flow;                                  // 20261111 ZJH 往第 2 路挂一个形状匹配
        flow.nodes << mk(QStringLiteral("形状匹配乙"), QStringLiteral("ShapeMatch"));
        flow.nodes.last().params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261111 ZJH 读第 2 路
        flow.edges << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("形状匹配乙")};            // 20261111 ZJH 接在第 2 路图像源下
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    PropertyPanel* pPanel = qobject_cast<PropertyPanel*>(pEd->propsWidget());   // 20261111 ZJH 右栏参数面板
    if (!pPanel && pEd->propsWidget()) pPanel = pEd->propsWidget()->findChild<PropertyPanel*>();
    expect(pStrip && pPanel, "preview strip and property panel found");
    if (!pStrip || !pPanel) return 1;                                   // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    pStrip->setParent(nullptr);               // 20261111 ZJH 大图露面
    pStrip->resize(1000, 700);                // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(250);                                // 20261111 ZJH 界面跟上
    const QString strSt = QString::fromLatin1(kSt);   // 20261111 ZJH 工位名
    pEd->focusNode(strSt, QStringLiteral("形状匹配乙"));   // 20261111 ZJH 选第 2 路的形状匹配
    pump(200);                                             // 20261111 ZJH 面板跟上
    // 20261111 ZJH 宿主交给训练 / 掩模的工作图：这一路钉不到图时必须是空（调用方退回老路），不能是第 1 路的 64×48
    const HalconCpp::HImage imgHost = pEd->setupViewForTest()->hostWorkingImageForTest();   // 20261111 ZJH 宿主交来的那张
    Hlong nHostW = 0, nHostH = 0;   // 20261111 ZJH 它的宽、高（空图 0×0）
    if (imgHost.IsInitialized()) imgHost.GetImageSize(&nHostW, &nHostH);
    expect(nHostW != 64 || nHostH != 48, "a route 2 tool whose route has no pinned picture is not handed route 1's picture as the working image",
           QStringLiteral("%1x%2").arg(static_cast<qlonglong>(nHostW)).arg(static_cast<qlonglong>(nHostH)));
    expect(!imgHost.IsInitialized(), "the host hands back an empty image so the caller falls back to the preview strip's current frame");
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（G3 / G4）场景 routeunit：两路图片文件夹各带一个几何运算（甲在第 1 路、乙在第 2 路）
//   ① G3（检测工位每台相机各一份标定落地后改口径）：乙（第 2 路）与甲（第 1 路）切到毫米都**不再**有「毫米值按工位标定换算、不可信」的提示——
//      毫米值按这一路自己的标定换算，没标定 / 跨相机由运行时报错说清，不在改单位的那一下吓人
//   ② G4：甲的度量值已加进 CPK 统计后再改单位：提示去 CPK 页核对规格并清旧数据（保留）；乙没加进去：不提 CPK
// ============================================================================
int scenarioRouteUnit(const QString& strRoot) {
    const QString strDir1 = strRoot + QStringLiteral("/ru1"), strDir2 = strRoot + QStringLiteral("/ru2");   // 20261111 ZJH 两路的图片文件夹
    QDir().mkpath(strDir1);   // 20261111 ZJH 建目录
    QDir().mkpath(strDir2);   // 20261111 ZJH 建目录
    writeGrayPng(strDir1 + QStringLiteral("/a.png"), 64, 48, 50.0);    // 20261111 ZJH 第 1 路
    writeGrayPng(strDir2 + QStringLiteral("/a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        buildTwoRouteFlow(sol, strDir1, strDir2);                               // 20261111 ZJH 两路
        qv::Flow& flow = sol.stations[0].flow;                                  // 20261111 ZJH 每路卡尺后面挂一个几何运算
        flow.nodes << mk(QStringLiteral("几何运算甲"), QStringLiteral("GeoCalc")) << mk(QStringLiteral("几何运算乙"), QStringLiteral("GeoCalc"));
        flow.nodes[flow.nodes.size() - 2].params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺甲"));
        flow.nodes[flow.nodes.size() - 2].params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺甲"));
        flow.nodes[flow.nodes.size() - 1].params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺乙"));
        flow.nodes[flow.nodes.size() - 1].params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺乙"));
        flow.edges << qv::FlowEdge{QStringLiteral("卡尺甲"), QStringLiteral("几何运算甲")} << qv::FlowEdge{QStringLiteral("卡尺乙"), QStringLiteral("几何运算乙")};
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    expect(pBar != nullptr, "tool bar found");
    if (!pBar) return 1;                                                // 20261111 ZJH 没有就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    QString strWhy;   // 20261111 ZJH 写参数失败的原因
    const QString strWarn = QStringLiteral("毫米值按工位标定换算");   // 20261111 ZJH 旧 G3 提示里的关键句（现在任何一路都不该再出现）
    const QString strDistrust = QStringLiteral("不可信");              // 20261111 ZJH 旧 G3 提示的另一个关键词
    const QString strCpk = QStringLiteral("已在 CPK 统计里");         // 20261111 ZJH G4 提示里的关键句
    // 20261111 ZJH ① G3：乙在第 2 路、甲在第 1 路：切毫米都没有「不可信」提示（每路各用各的标定，没标定 / 跨相机运行时报错说清）
    expect(pEd->setParamValue(QStringLiteral("几何运算乙"), QStringLiteral("unit"), QStringLiteral("mm"), &strWhy), "route 2's geo calc to mm", strWhy);
    pump(50);   // 20261111 ZJH 顶栏跟上
    expect(!pBar->hintText().contains(strWarn) && !pBar->hintText().contains(strDistrust), "mm on a route 2 tool no longer warns that the station calibration may not fit", pBar->hintText());
    expect(!pBar->hintText().contains(strCpk), "a value that is not in the CPK items does not mention CPK", pBar->hintText());
    pBar->setHint(QString(), false);   // 20261111 ZJH 先清掉上一句提示（几秒才自清），免得读到乙留下的
    expect(pEd->setParamValue(QStringLiteral("几何运算甲"), QStringLiteral("unit"), QStringLiteral("mm"), &strWhy), "route 1's geo calc to mm", strWhy);
    pump(50);   // 20261111 ZJH 顶栏跟上
    expect(!pBar->hintText().contains(strWarn) && !pBar->hintText().contains(strDistrust), "mm on a route 1 tool does not warn", pBar->hintText());
    // 20261111 ZJH ② G4：甲的度量值先加进 CPK 统计（回到像素档），再切毫米
    expect(pEd->setParamValue(QStringLiteral("几何运算甲"), QStringLiteral("unit"), QStringLiteral("px"), &strWhy), "route 1's geo calc back to px", strWhy);
    pump(50);   // 20261111 ZJH 顶栏跟上
    bool bAdded = false;   // 20261111 ZJH 这一次真加了
    expect(quartz::ui::addToolFieldToCpk(pRig->sol, pRig->registry, QString::fromLatin1(kSt), QStringLiteral("几何运算甲"),
                                         QStringLiteral("value"), QString(), &bAdded, &strWhy) && bAdded, "the value joins the CPK items", strWhy);
    expect(pEd->setParamValue(QStringLiteral("几何运算甲"), QStringLiteral("unit"), QStringLiteral("mm"), &strWhy), "route 1's geo calc to mm again", strWhy);
    pump(50);   // 20261111 ZJH 顶栏跟上
    expect(pBar->hintText().contains(strCpk), "changing the unit of a value already in the CPK items says so", pBar->hintText());
    expect(!pBar->hintText().contains(strDistrust), "the CPK hint stands alone: no calibration distrust sentence is appended to it", pBar->hintText());   // 20261111 ZJH 只剩 CPK 那一句
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（G3 反向）场景 routeunit1：单路工位（夹具缺省流程：图像源 → … → 几何运算）里把几何运算切到毫米：没有这条提示
// ============================================================================
int scenarioRouteUnit1(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    expect(pBar != nullptr, "tool bar found");
    if (!pBar) return 1;                                                // 20261111 ZJH 没有就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    QString strWhy;   // 20261111 ZJH 写参数失败的原因
    expect(pEd->setParamValue(QStringLiteral("几何运算"), QStringLiteral("unit"), QStringLiteral("mm"), &strWhy), "the geo calc to mm", strWhy);
    pump(50);   // 20261111 ZJH 顶栏跟上
    expect(!pBar->hintText().contains(QStringLiteral("毫米值按工位标定换算")), "a single-route single-camera station gets no calibration warning", pBar->hintText());
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（L1）场景 routemixed：第 1 路是相机来源（没有出图）、第 2 路是图片文件夹——
//   改参数不自动重算、顶栏也不红字报「需要一帧」（只有第 1 路是读盘来源时才把别的路算进自动重算的门槛）
// ============================================================================
int scenarioRouteMixed(const QString& strRoot) {
    const QString strDir2 = strRoot + QStringLiteral("/rx2");   // 20261111 ZJH 第 2 路的图片文件夹
    QDir().mkpath(strDir2);                                     // 20261111 ZJH 建目录
    writeGrayPng(strDir2 + QStringLiteral("/a.png"), 96, 72, 200.0);   // 20261111 ZJH 第 2 路一张
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        buildTwoRouteFlow(sol, strRoot + QStringLiteral("/unused"), strDir2);                     // 20261111 ZJH 两路
        sol.stations[0].flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 20261111 ZJH 第 1 路改成相机来源
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(true);    // 20261111 ZJH 改参自动重算开着（门槛才起作用）
    pStrip->setParent(nullptr);               // 20261111 ZJH 调机画面露着（自动重算的另一道门槛）
    pStrip->resize(900, 640);                 // 20261111 ZJH 尺寸
    pStrip->show();                           // 20261111 ZJH 露面
    pump(400);                                // 20261111 ZJH 界面跟上（露面那一下排的补算也跑完）
    int nRuns = 0;                            // 20261111 ZJH 试跑回来了几次
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [&nRuns](const quartz::ui::LocalRunResult&) { ++nRuns; });   // 20261111 ZJH 只计数
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第 2 路的卡尺
    pump(400);                                                           // 20261111 ZJH 选中触发的补算也让它跑完
    const int nBefore = nRuns;                                           // 20261111 ZJH 改参之前回来几次
    QString strWhy;   // 20261111 ZJH 写参数失败的原因
    expect(pEd->setParamValue(QStringLiteral("卡尺乙"), QStringLiteral("threshold"), 33, &strWhy), "edit route 2's caliper", strWhy);
    pump(900);        // 20261111 ZJH 去抖 300 ms + 余量
    expect(nRuns == nBefore, "no automatic run when route 1 is a camera without a frame", QString::number(nRuns - nBefore));
    expect(!pBar->hintText().contains(QStringLiteral("需要一帧")), "and no red note that a frame is needed", pBar->hintText());
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 多图像源调机图评审修正（L5）场景 routefirstoff：第一个图像源被停用——编辑器认的第一路与运行画面（imageSourceRoutesOf）认的一致：
//   启用的第 2 个图像源（图像源 2）是第一路（小签不点名路名），第 3 个（图像源 3）才是第 2 路（小签点名）
// ============================================================================
int scenarioRouteFirstOff(const QString& strRoot) {
    const QString strDirB = strRoot + QStringLiteral("/rf_b"), strDirC = strRoot + QStringLiteral("/rf_c");   // 20261111 ZJH 启用的两路的图片文件夹
    QDir().mkpath(strDirB);   // 20261111 ZJH 建目录
    QDir().mkpath(strDirC);   // 20261111 ZJH 建目录
    writeGrayPng(strDirB + QStringLiteral("/b_a.png"), 64, 48, 60.0);    // 20261111 ZJH 第一路（图像源 2）一张
    writeGrayPng(strDirC + QStringLiteral("/c_a.png"), 96, 72, 210.0);   // 20261111 ZJH 第二路（图像源 3）一张
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261111 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261111 ZJH 清空
        flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource"))
                   << mk(QStringLiteral("卡尺乙"), QStringLiteral("Caliper")) << mk(QStringLiteral("图像源 3"), QStringLiteral("ImageSource"))
                   << mk(QStringLiteral("卡尺丙"), QStringLiteral("Caliper"));   // 20261111 ZJH 第一个图像源停用、后两个各带一把卡尺
        flow.nodes[0].bEnabled = false;                                                      // 20261111 ZJH 第一个图像源停用
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261111 ZJH 停用的那个也是文件夹来源
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strRoot + QStringLiteral("/rf_unused"));
        flow.nodes[1].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261111 ZJH 图像源 2：文件夹
        flow.nodes[1].params.set(QStringLiteral("imageFile"), strDirB);
        flow.nodes[3].params.set(QStringLiteral("source"), QStringLiteral("folder"));        // 20261111 ZJH 图像源 3：文件夹
        flow.nodes[3].params.set(QStringLiteral("imageFile"), strDirC);
        flow.nodes[2].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261111 ZJH 卡尺乙读图像源 2
        flow.nodes[4].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 3.image"));   // 20261111 ZJH 卡尺丙读图像源 3
        flow.edges << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")} << qv::FlowEdge{QStringLiteral("图像源 3"), QStringLiteral("卡尺丙")};
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    expect(pStrip != nullptr, "preview strip found");
    if (!pStrip) return 1;                                              // 20261111 ZJH 没有就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    // 20261111 ZJH 运行画面认的路：启用的文件夹来源按流程顺序，第一路 = 图像源 2
    const qv::StationDef* pDef = pRig->sol.station(QString::fromLatin1(kSt));   // 20261111 ZJH 方案里的工位
    expect(pDef && qv::imageSourceRoutesOf(*pDef) == QStringList({QStringLiteral("图像源 2"), QStringLiteral("图像源 3")}), "the run screen's routes skip the disabled source",
           pDef ? qv::imageSourceRoutesOf(*pDef).join(QLatin1Char(',')) : QString());
    const QString strSt = QString::fromLatin1(kSt);   // 20261111 ZJH 工位名
    const auto fnChip = [pStrip]() { return pStrip->setupChipText(); };   // 20261111 ZJH 小签全文
    pEd->focusNode(strSt, QStringLiteral("卡尺乙"));   // 20261111 ZJH 选第一路（图像源 2）的卡尺
    pump(200);                                         // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("b_a.png")) && !fnChip().contains(QStringLiteral("图像源 2")), "the first enabled source is the editor's first route (its chip names no route)", fnChip());
    pEd->focusNode(strSt, QStringLiteral("卡尺丙"));   // 20261111 ZJH 选第二路（图像源 3）的卡尺
    pump(200);                                         // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("c_a.png")) && fnChip().contains(QStringLiteral("图像源 3")), "the next enabled source is route 2 (its chip names it)", fnChip());
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261102 ZJH 钉图 P1 场景 pinsetup（用户 11-02「还是不对每次都要运行，但是一运行图像就变了，模板之所以叫模板就是在固定的一张图上做所有工具」）：
//   图像源（图片文件夹，3 张灰度各不相同的图）→ 判定
//   ① 进工位芯片就是第一张；点三次「试跑一帧」→ 三次都在第一张上跑；点「下一张 ›」→ 调机图换成第二张、自动整条跑过；Ctrl+Z → 回第一张（又跑一遍）
//   ② 产线记录流来一条别的帧 → 调机图不变，再试跑仍在第一张上
//   ③ 换图后图像源的隐藏参数 setupImage 写了路径；重新进工位（换型重载）→ 芯片仍是那张（记进了配方）
//   ④ 「用最新一帧」：钉成调机图、资产文件写进临时 root 的配方 assets、参数是 assets/…、芯片写相机名、在它上面跑
// ============================================================================
int scenarioPinSetup(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261102 ZJH 图片文件夹
    QDir().mkpath(strDir);                                      // 20261102 ZJH 建出来
    // 20261102 ZJH 三张 64×48 的灰度图：p_01 灰 40、p_02 灰 80、p_03 灰 120
    for (int i = 1; i <= 3; ++i) {
        HalconCpp::HImage img;                                  // 20261102 ZJH 造图
        img.GenImageConst("byte", 64, 48);                      // 20261102 ZJH 全 0
        img = img.ScaleImage(0.0, 40.0 * i);                    // 20261102 ZJH 全换成 40·i
        img.WriteImage("png", 0, (strDir + QStringLiteral("/p_0%1.png").arg(i)).toStdString().c_str());   // 20261102 ZJH 落盘
    }
    const QString kSrc = QStringLiteral("图像源"), kJudge = QStringLiteral("判定");   // 20261102 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261102 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261102 ZJH 清空
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kJudge, QStringLiteral("Judge"));   // 20261102 ZJH 两个节点
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261102 ZJH 图片文件夹：原来每跑一次进一张
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strDir);                  // 20261102 ZJH 指着目录
        flow.edges << qv::FlowEdge{kSrc, kJudge};                                       // 20261102 ZJH 图像源 → 判定
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261102 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261102 ZJH 顶栏（试跑一帧、提示）
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());      // 20261102 ZJH 预览条（调机图那一排）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261102 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                            // 20261102 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261102 ZJH 改参不自动重跑：试跑只由场景与被测代码发起
    QStringList lstSources;                   // 20261102 ZJH 每次试跑的来源文件（按回来的先后）
    QList<int> lstPixels;                     // 20261102 ZJH 每次试跑图像源输出图左上角的灰度
    // 20261102 ZJH 编辑器先连的，先收到；这里只记下来源与像素
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [&lstSources, &lstPixels](const quartz::ui::LocalRunResult& r) {
        lstSources << QFileInfo(r.strSourceFile).fileName();                       // 20261102 ZJH 来源文件名
        const HalconCpp::HImage img = r.images.value(QStringLiteral("图像源.image"));   // 20261102 ZJH 图像源这一轮写出的图
        lstPixels << (img.IsInitialized() ? static_cast<int>(img.GetGrayval(0, 0)[0].D()) : -1);   // 20261102 ZJH 左上角灰度（没图记 −1）
    });
    const auto fnWaitRuns = [&lstSources](int nWant) {   // 20261102 ZJH 等试跑回来到第 nWant 次（最多 20 s）
        for (int i = 0; i < 400 && lstSources.size() < nWant; ++i) pump(50);   // 20261102 ZJH 推事件循环
        pump(150);                                                             // 20261102 ZJH 让回来之后的界面跟上
        return lstSources.size() >= nWant;                                     // 20261102 ZJH 到了没有
    };
    const auto fnBtn = [pStrip](const char* szName) { return pStrip->findChild<QToolButton*>(QString::fromLatin1(szName)); };   // 20261102 ZJH 按名字找按钮
    QToolButton* pNext = fnBtn("setupNext");       // 20261102 ZJH 「下一张 ›」
    QToolButton* pLatest = fnBtn("setupLatest");   // 20261102 ZJH 「用最新一帧」
    expect(pNext && pLatest && pStrip->setupBarShown(), "the setup image bar is shown with its buttons");
    if (!pNext || !pLatest) return 1;              // 20261102 ZJH 没有就测不下去
    // 20261102 ZJH ① 进工位：芯片就是第一张，能翻
    expect(pStrip->setupChipText().contains(QStringLiteral("p_01.png")), "on entering the station the setup image is the folder's first picture", pStrip->setupChipText());
    expect(pNext->isEnabled(), "next is enabled for a picture from a folder");
    // 20261102 ZJH 点三次「试跑一帧」：三次都在第一张上跑（原来文件夹来源每跑一次进一张）
    for (int i = 1; i <= 3; ++i) {
        emit pBar->trialRunClicked();                                         // 20261102 ZJH 与用户点顶栏同一条路
        expect(fnWaitRuns(i), "a trial run comes back", pBar->hintText());   // 20261102 ZJH 等它回来
    }
    expect(lstSources == QStringList(3, QStringLiteral("p_01.png")), "three trial runs all run on the first picture", lstSources.join(QLatin1Char(',')));
    expect(lstPixels == QList<int>{40, 40, 40}, "three trial runs all see gray 40", QString::number(lstPixels.value(1)) + QLatin1Char(',') + QString::number(lstPixels.value(2)));
    // 20261102 ZJH 点「下一张 ›」：调机图换成第二张，自动整条跑过
    pNext->click();                                                           // 20261102 ZJH 与用户点同一条路
    expect(fnWaitRuns(4), "changing the setup image runs the flow by itself", pBar->hintText());
    expect(pStrip->setupChipText().contains(QStringLiteral("p_02.png")), "the chip says the second picture", pStrip->setupChipText());
    expect(lstSources.value(3) == QStringLiteral("p_02.png") && lstPixels.value(3) == 80, "the automatic run went over the second picture", lstSources.value(3));
    expect(QFileInfo(pRig->liveParam(kSrc, QStringLiteral("setupImage"))) == QFileInfo(strDir + QStringLiteral("/p_02.png")),
           "the image source's hidden setupImage holds the second picture", pRig->liveParam(kSrc, QStringLiteral("setupImage")));
    // 20261102 ZJH Ctrl+Z：回到第一张（又跑一遍），参数回到空
    pEd->undoRedo(true);                                                      // 20261102 ZJH 与快捷键同一条路
    expect(fnWaitRuns(5), "undo of the image change runs the flow again", pBar->hintText());
    expect(pStrip->setupChipText().contains(QStringLiteral("p_01.png")), "after undo the chip is the first picture again", pStrip->setupChipText());
    expect(lstSources.value(4) == QStringLiteral("p_01.png") && lstPixels.value(4) == 40, "the run after undo went over the first picture", lstSources.value(4));
    expect(pRig->liveParam(kSrc, QStringLiteral("setupImage")).isEmpty(), "after undo the hidden parameter is back to empty", pRig->liveParam(kSrc, QStringLiteral("setupImage")));
    // 20261102 ZJH ② 产线记录流来一条别的帧（灰 250、相机 CamX）：调机图不变，再试跑仍在第一张上
    auto pOther = std::make_shared<quartz::abi::Frame>();   // 20261102 ZJH 别的帧
    pOther->hoImage.GenImageConst("byte", 64, 48);          // 20261102 ZJH 64×48
    pOther->hoImage = pOther->hoImage.ScaleImage(0.0, 250.0);   // 20261102 ZJH 灰 250
    pOther->strCamera = QStringLiteral("CamX");             // 20261102 ZJH 相机名
    pOther->nTsUs = 99;                                     // 20261102 ZJH 采集时刻
    quartz::ui::RecordView rv;                              // 20261102 ZJH 一条产线记录
    rv.strStation = QString::fromLatin1(kSt);               // 20261102 ZJH 本工位
    rv.nRunSeq = 1;                                         // 20261102 ZJH 第 1 轮
    rv.bOk = true;                                          // 20261102 ZJH OK
    rv.bHasFrame = true;                                    // 20261102 ZJH 带帧
    rv.pFrame = pOther;                                     // 20261102 ZJH 那一帧
    rv.pDisplay = std::make_shared<qv::DisplayPack>();      // 20261102 ZJH 空显示包
    pEd->onFlushed(QString::fromLatin1(kSt), rv, quartz::ui::StationCounters());   // 20261102 ZJH 记录流来一条
    pump(100);                                              // 20261102 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("p_01.png")), "a production record does not change the setup image", pStrip->setupChipText());
    emit pBar->trialRunClicked();                           // 20261102 ZJH 再试跑
    expect(fnWaitRuns(6), "the trial run after the record comes back", pBar->hintText());
    expect(lstSources.value(5) == QStringLiteral("p_01.png") && lstPixels.value(5) == 40, "the trial after a record still runs on the setup image", lstSources.value(5));
    // 20261102 ZJH ③ 换到第二张，重新进工位（换型重载）：芯片仍是第二张（记进了配方）
    pNext->click();                                         // 20261102 ZJH 下一张
    expect(fnWaitRuns(7), "the second change runs", pBar->hintText());
    pEd->reloadStationForNewSolution(QString::fromLatin1(kSt));   // 20261102 ZJH 本次调机里钉的作废，按方案里记下的重定
    pump(150);                                              // 20261102 ZJH 界面跟上
    expect(pStrip->setupChipText().contains(QStringLiteral("p_02.png")), "after reloading the station the setup image is still the stored second picture", pStrip->setupChipText());
    emit pBar->trialRunClicked();                           // 20261102 ZJH 试跑
    expect(fnWaitRuns(8), "the trial after reloading comes back", pBar->hintText());
    expect(lstSources.value(7) == QStringLiteral("p_02.png") && lstPixels.value(7) == 80, "the trial after reloading runs on the stored picture", lstSources.value(7));
    // 20261102 ZJH ④ 「用最新一帧」：记录流来过 CamX 那一帧——钉成调机图、存成配方资产、参数是 assets/…
    expect(pLatest->isEnabled(), "use latest frame is enabled once a frame came in", pLatest->toolTip());
    pLatest->click();                                       // 20261102 ZJH 与用户点同一条路
    expect(fnWaitRuns(9), "pinning the latest frame runs the flow", pBar->hintText());
    const QString strVal = pRig->liveParam(kSrc, QStringLiteral("setupImage"));   // 20261102 ZJH 写进参数的值
    expect(strVal.startsWith(QStringLiteral("assets/")), "the parameter is a recipe asset path", strVal);
    const QString strAsset = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strVal;   // 20261102 ZJH 盘上的资产
    expect(QFile::exists(strAsset) && QFileInfo(strAsset).absoluteFilePath().startsWith(QFileInfo(strRoot).absoluteFilePath(), Qt::CaseInsensitive),
           "the asset file is written under the temporary root's recipes", strAsset);
    expect(pStrip->setupChipText().contains(QStringLiteral("CamX")), "the chip names the camera", pStrip->setupChipText());
    expect(lstPixels.value(8) == 250, "the run went over the pinned frame", QString::number(lstPixels.value(8)));
    // 20261102 ZJH ⑤ 模板页那两条钩子（组合根接的就是这两个方法）：「当前帧」= 调机图（来源 Pinned、说法照芯片）；
    // 页上翻图换的是这个工位的调机图（别的工位拒、说原因）
    const quartz::ui::SetupImage si = pEd->setupImageFor(QString::fromLatin1(kSt));   // 20261102 ZJH 模板页「当前帧」
    expect(si.eOrigin == quartz::ui::SetupImageOrigin::Pinned && si.pFrame && si.strLabel.contains(QStringLiteral("CamX")),
           "the template page's current image is the station's setup image", si.strLabel);
    expect(si.bStable, "a setup image stored in the recipe is settled (the template page may live-retrain on it)");   // 20261103 ZJH U4 评审 2
    QString strWhy;   // 20261102 ZJH 拒的原因
    expect(!pEd->pinSetupImageFile(QStringLiteral("别的工位"), strDir + QStringLiteral("/p_03.png"), &strWhy) && strWhy.contains(QStringLiteral("编辑器此刻在")),
           "pinning for a station the editor is not on is refused with a reason", strWhy);
    expect(pEd->pinSetupImageFile(QString::fromLatin1(kSt), strDir + QStringLiteral("/p_03.png"), &strWhy), "the template page pins the third picture", strWhy);
    expect(fnWaitRuns(10), "pinning from the template page runs the flow", pBar->hintText());
    expect(lstSources.value(9) == QStringLiteral("p_03.png") && lstPixels.value(9) == 120, "the run went over the picture pinned from the template page", lstSources.value(9));
    expect(pStrip->setupChipText().contains(QStringLiteral("p_03.png")), "the editor's chip follows the template page", pStrip->setupChipText());
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261111 ZJH 场景 pincam2 / pincam1：「用最新一帧」存成配方资产、重新载入工位（模拟重开软件）后，主调机帧是盘上读出的、没有相机名也没有同组帧。
//   两台相机（pincam2）：第 1 路照常出图；读出的帧盖第一路相机名；第 2 路（camera=CamB）不吃主相机的像素——原来报「这一轮没有相机 CamB 的图」，
//     相机路各自的调机图之后（20261111）第一路「用最新一帧」连第 2 路也存了 CamB 的资产，重载后第 2 路吃自己的资产（100）
//   一台相机（pincam1）：行为与改前一致——第 2 路（camera 空）照吃主帧、读出的帧不盖相机名
// ============================================================================
int runPinMultiCam(const QString& strRoot, bool bTwoCams) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261111 ZJH 夹具那个检测工位，换成两个相机来源图像源
        st.lstCameras = bTwoCams ? QStringList{QStringLiteral("CamA"), QStringLiteral("CamB")} : QStringList{QStringLiteral("CamA")};   // 20261111 ZJH 相机表
        qv::Flow& flow = st.flow;               // 20261111 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                      // 20261111 ZJH 清空
        flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺甲"), QStringLiteral("Caliper"))
                   << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺乙"), QStringLiteral("Caliper"));   // 20261111 ZJH 两路
        if (bTwoCams) flow.nodes[2].params.set(QStringLiteral("camera"), QStringLiteral("CamB"));   // 20261111 ZJH 第 2 路读 CamB（单相机时留空 = 主帧）
        // 20261111 ZJH 评审②：来源键写明 camera（真方案里的图像源节点都带它）。夹具原来不写，写参数时被补成 camera，换图那一下事先算好的来源签名就对不上，
        // 点完「用最新一帧」立刻改走资产分支重读盘（读出的帧没有同组帧）——第 2 路吃不到 CamB 的像素，那是夹具造成的、不是产品行为
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("camera"));              // 20261111 ZJH 第 1 路：相机来源
        flow.nodes[2].params.set(QStringLiteral("source"), QStringLiteral("camera"));              // 20261111 ZJH 第 2 路：相机来源
        flow.nodes[1].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));     // 20261111 ZJH 卡尺甲读第 1 路
        flow.nodes[3].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261111 ZJH 卡尺乙读第 2 路
        flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺甲")} << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")};   // 20261111 ZJH 两条链
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    RouteRunLog log;                                      // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);        // 20261111 ZJH 接上
    const QString strSt = QString::fromLatin1(kSt);       // 20261111 ZJH 工位名
    // 20261111 ZJH 造一帧：灰度 nGray、相机名 strCam
    const auto fnMakeFrame = [](int nGray, const QString& strCam) {
        auto pFrame = std::make_shared<quartz::abi::Frame>();                  // 20261111 ZJH 新帧
        pFrame->hoImage.GenImageConst("byte", 64, 48);                         // 20261111 ZJH 64×48
        pFrame->hoImage = pFrame->hoImage.ScaleImage(0.0, static_cast<double>(nGray));   // 20261111 ZJH 全换成 nGray
        pFrame->strCamera = strCam;                                            // 20261111 ZJH 相机名
        pFrame->nTsUs = 99;                                                    // 20261111 ZJH 采集时刻
        return pFrame;                                                         // 20261111 ZJH 交回
    };
    // 20261111 ZJH 产线记录流来一组帧：主帧 CamA 灰 250；两台相机时同组挂 CamB 灰 100
    auto pMain = fnMakeFrame(250, QStringLiteral("CamA"));   // 20261111 ZJH 主帧
    if (bTwoCams) pMain->vecPeers.push_back(fnMakeFrame(100, QStringLiteral("CamB")));   // 20261111 ZJH 同组第二台
    quartz::ui::RecordView rv;                              // 20261111 ZJH 一条产线记录
    rv.strStation = strSt;                                  // 20261111 ZJH 本工位
    rv.nRunSeq = 1;                                         // 20261111 ZJH 第 1 轮
    rv.bOk = true;                                          // 20261111 ZJH OK
    rv.bHasFrame = true;                                    // 20261111 ZJH 带帧
    rv.pFrame = pMain;                                      // 20261111 ZJH 那一帧
    rv.pDisplay = std::make_shared<qv::DisplayPack>();      // 20261111 ZJH 空显示包
    pEd->onFlushed(strSt, rv, quartz::ui::StationCounters());   // 20261111 ZJH 记录流来一组
    pump(100);                                              // 20261111 ZJH 界面跟上
    QToolButton* pLatest = pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261111 ZJH 「用最新一帧」
    expect(pLatest && pLatest->isEnabled(), "use latest frame is enabled once a frame came in");
    if (!pLatest) return 1;                                 // 20261111 ZJH 没有就测不下去
    pLatest->click();                                       // 20261111 ZJH 与用户点同一条路：钉成调机图、存成配方资产
    expect(waitUntil([&] { return !log.lstPix1.isEmpty(); }), "pinning the latest frame runs the flow", pBar->hintText());
    expect(log.lstPix1.value(0) == 250, "before the reload route 1 sees the main camera's picture", QString::number(log.lstPix1.value(0)));
    // 20261111 ZJH 评审②：点完「用最新一帧」、重载之前钉的是内存里带同组帧的这一帧，第 2 路（camera=CamB）该吃到这一帧里 CamB 自己的像素 100
    if (bTwoCams) expect(log.lstPix2.value(0) == 100, "before the reload route 2 sees CamB's own picture of the pinned group", QString::number(log.lstPix2.value(0)));
    expect(pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).startsWith(QStringLiteral("assets/")), "the main frame is stored as a recipe asset",
           pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")));
    // 20261111 ZJH 重新载入工位（模拟重开软件）：钉的作废，按配方里记下的资产重定——读出的帧没有同组帧
    pEd->reloadStationForNewSolution(strSt);                // 20261111 ZJH 与换型重载同一条路
    pump(150);                                              // 20261111 ZJH 界面跟上
    const quartz::ui::SetupImage si = pEd->setupImageFor(strSt);   // 20261111 ZJH 此刻的调机图（模板页「当前帧」同一口径）
    expect(si.pFrame != nullptr, "after the reload the setup image is the stored asset");
    if (si.pFrame) {                                        // 20261111 ZJH 有帧才查相机名
        expect(si.pFrame->vecPeers.empty(), "the frame read from disk has no peer frames");
        // 20261111 ZJH 两台相机：盖第一路相机名（第一路没指定相机，取工位相机表第一台 CamA）；一台相机：不盖
        expect(si.pFrame->strCamera == (bTwoCams ? QStringLiteral("CamA") : QString()), "the disk frame is tagged with the first camera only on a multi-camera station", si.pFrame->strCamera);
    }
    const qsizetype nBefore = log.lstPix1.size();           // 20261111 ZJH 试跑前已回来几次
    emit pBar->trialRunClicked();                           // 20261111 ZJH 试跑
    expect(waitUntil([&] { return log.lstPix1.size() > nBefore; }), "the trial after the reload comes back", pBar->hintText());
    expect(log.lstPix1.last() == 250 && log.lstOk1.last() == 1, "route 1 still draws the stored picture", QString::number(log.lstPix1.last()));
    if (bTwoCams) {   // 20261111 ZJH 两台相机
        // 20261111 ZJH 相机路各自的调机图（本次改动）：第一路「用最新一帧」时第 2 路（相机路）也在同一组帧里挑了 CamB 的像素、存成了自己的资产，
        // 重载后第 2 路吃自己的资产（100）——不再是「这一轮没有相机 CamB 的图」（原来盘上读出的主调机帧没有同组帧，第 2 路只能报缺图）；仍不许吃主相机的 250
        expect(log.lstOk2.last() == 1 && log.lstPix2.last() == 100, "route 2 draws its own stored asset (CamB's picture), not the main camera's",
               QString::number(log.lstPix2.last()) + QLatin1Char(' ') + log.lstErr2.last());
        expect(!log.lstErr2.last().contains(QStringLiteral("没有相机")), "route 2 no longer reports a missing picture", log.lstErr2.last());
    } else {          // 20261111 ZJH 一台相机：照旧吃主帧（与改前一致）
        expect(log.lstOk2.last() == 1 && log.lstPix2.last() == 250, "single camera: route 2 still eats the main frame", QString::number(log.lstPix2.last()));
    }
    // 20261111 ZJH 「从文件打开」同一条路（pinFileAsSetup）：读出的帧同样两台相机盖第一路相机名、一台不盖
    const QString strPng = strRoot + QStringLiteral("/open_me.png");   // 20261111 ZJH 盘上的一张图
    writeGrayPng(strPng, 64, 48, 150.0);                              // 20261111 ZJH 灰 150
    QString strWhy;                                                   // 20261111 ZJH 换不了的原因
    expect(pEd->pinSetupImageFile(strSt, strPng, &strWhy), "pin a picture from disk", strWhy);
    pump(200);                                                        // 20261111 ZJH 界面跟上
    const quartz::ui::SetupImage si2 = pEd->setupImageFor(strSt);     // 20261111 ZJH 此刻的调机图
    expect(si2.pFrame != nullptr && si2.pFrame->strCamera == (bTwoCams ? QStringLiteral("CamA") : QString()),
           "a picture opened from disk is tagged with the first camera only on a multi-camera station", si2.pFrame ? si2.pFrame->strCamera : QStringLiteral("<no frame>"));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}
int scenarioPinCam2(const QString& strRoot) { return runPinMultiCam(strRoot, true); }    // 20261111 ZJH 两台相机
int scenarioPinCam1(const QString& strRoot) { return runPinMultiCam(strRoot, false); }   // 20261111 ZJH 一台相机

// ============================================================================
// 20261111 ZJH 评审修复：第一路图像源指定的相机（camera = CamB）不是工位相机表第一台（CamA）时
//   场景 pincamswap：「用最新一帧」存进资产的得是 CamB 的像素（不是主帧 CamA 的），重载后第一路出 CamB 的图（读出的帧不盖名，同老资产）
//   场景 pincamold ：「修复前存下的老资产」（像素是相机表第一台的、没相机名）+ 第一路指定 CamB → 读出的帧不盖名（盖成 CamB 就是说谎）
//   场景 pincammixed：混合工位（相机 ≥2 台、第一个启用的图像源读盘）→ 主调机帧不盖名
// ============================================================================
// 20261111 ZJH 造一帧：灰度 nGray、相机名 strCam（三个场景共用）
std::shared_ptr<quartz::abi::Frame> makeCamFrame(int nGray, const QString& strCam) {
    auto pFrame = std::make_shared<quartz::abi::Frame>();                  // 20261111 ZJH 新帧
    pFrame->hoImage.GenImageConst("byte", 64, 48);                         // 20261111 ZJH 64×48
    pFrame->hoImage = pFrame->hoImage.ScaleImage(0.0, static_cast<double>(nGray));   // 20261111 ZJH 全换成 nGray
    pFrame->strCamera = strCam;                                            // 20261111 ZJH 相机名
    pFrame->nTsUs = 99;                                                    // 20261111 ZJH 采集时刻
    return pFrame;                                                         // 20261111 ZJH 交回
}
// 20261111 ZJH 两路图像源的两相机工位：lstCameras = CamA、CamB；第一路读 strCam1、第二路读 strCam2；fnExtra 再改一改（可空）
void makeTwoCamFlow(qv::Solution& sol, const QString& strCam1, const QString& strCam2, const std::function<void(qv::Flow&)>& fnExtra = {}) {
    qv::StationDef& st = sol.stations[0];                                  // 20261111 ZJH 夹具那个检测工位
    st.lstCameras = QStringList{QStringLiteral("CamA"), QStringLiteral("CamB")};   // 20261111 ZJH 相机表：第一台 CamA 是主帧
    qv::Flow& flow = st.flow;                                              // 20261111 ZJH 换掉夹具缺省的流程
    flow = qv::Flow();                                                     // 20261111 ZJH 清空
    flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺甲"), QStringLiteral("Caliper"))
               << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺乙"), QStringLiteral("Caliper"));   // 20261111 ZJH 两路
    flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 20261111 ZJH 第 1 路：相机来源（写明键，原因见 runPinMultiCam 里那条评审②注释）
    flow.nodes[2].params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 20261111 ZJH 第 2 路：相机来源
    flow.nodes[0].params.set(QStringLiteral("camera"), strCam1);           // 20261111 ZJH 第 1 路读哪台
    flow.nodes[2].params.set(QStringLiteral("camera"), strCam2);           // 20261111 ZJH 第 2 路读哪台
    flow.nodes[1].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));     // 20261111 ZJH 卡尺甲读第 1 路
    flow.nodes[3].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261111 ZJH 卡尺乙读第 2 路
    flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺甲")} << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")};   // 20261111 ZJH 两条链
    if (fnExtra) fnExtra(flow);                                            // 20261111 ZJH 场景自己再改
}
int scenarioPinCamSwap(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    // 20261111 ZJH 第一路读 CamB、第二路读 CamA（第一路指定的不是相机表第一台）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) { makeTwoCamFlow(sol, QStringLiteral("CamB"), QStringLiteral("CamA")); }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());    // 20261111 ZJH 顶栏
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                 // 20261111 ZJH 本地试跑的执行器
    expect(pBar && pStrip && pRunner, "tool bar, preview strip and runner found");
    if (!pBar || !pStrip || !pRunner) return 1;                         // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    RouteRunLog log;                                      // 20261111 ZJH 每次试跑的记录
    connectRouteRunLog(pRunner, pEd, pBar, &log);        // 20261111 ZJH 接上
    const QString strSt = QString::fromLatin1(kSt);       // 20261111 ZJH 工位名
    // 20261111 ZJH 产线记录流来一组帧：主帧 CamA 灰 250、同组 CamB 灰 100
    auto pMain = makeCamFrame(250, QStringLiteral("CamA"));              // 20261111 ZJH 主帧
    pMain->vecPeers.push_back(makeCamFrame(100, QStringLiteral("CamB")));   // 20261111 ZJH 同组第二台
    quartz::ui::RecordView rv;                              // 20261111 ZJH 一条产线记录
    rv.strStation = strSt;                                  // 20261111 ZJH 本工位
    rv.nRunSeq = 1;                                         // 20261111 ZJH 第 1 轮
    rv.bOk = true;                                          // 20261111 ZJH OK
    rv.bHasFrame = true;                                    // 20261111 ZJH 带帧
    rv.pFrame = pMain;                                      // 20261111 ZJH 那一帧
    rv.pDisplay = std::make_shared<qv::DisplayPack>();      // 20261111 ZJH 空显示包
    pEd->onFlushed(strSt, rv, quartz::ui::StationCounters());   // 20261111 ZJH 记录流来一组
    pump(100);                                              // 20261111 ZJH 界面跟上
    QToolButton* pLatest = pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261111 ZJH 「用最新一帧」
    expect(pLatest && pLatest->isEnabled(), "use latest frame is enabled once a frame came in");
    if (!pLatest) return 1;                                 // 20261111 ZJH 没有就测不下去
    pLatest->click();                                       // 20261111 ZJH 与用户点同一条路：钉成调机图、存成配方资产
    expect(waitUntil([&] { return !log.lstPix1.isEmpty(); }), "pinning the latest frame runs the flow", pBar->hintText());
    // 20261111 ZJH 重载之前钉的是内存里带同组帧的这一帧：第一路读 CamB 吃 100，第二路读 CamA 吃 250
    expect(log.lstPix1.value(0) == 100, "before the reload route 1 (CamB) sees CamB's picture", QString::number(log.lstPix1.value(0)));
    expect(log.lstPix2.value(0) == 250, "before the reload route 2 (CamA) sees CamA's picture", QString::number(log.lstPix2.value(0)));
    // 20261111 ZJH 重新载入工位（模拟重开软件）：按配方里记下的资产重定
    pEd->reloadStationForNewSolution(strSt);                // 20261111 ZJH 与换型重载同一条路
    pump(150);                                              // 20261111 ZJH 界面跟上
    const quartz::ui::SetupImage si = pEd->setupImageFor(strSt);   // 20261111 ZJH 此刻的调机图
    expect(si.pFrame != nullptr, "after the reload the setup image is the stored asset");
    if (si.pFrame) {                                        // 20261111 ZJH 有帧才查
        // 20261111 ZJH 资产里存的是第一路那台（CamB）的像素 100，不是主帧 CamA 的 250。读出的帧不盖名：第一路指定的不是相机表第一台时
        // 新资产与「修复前存下的老资产」在盘上分不出来（都没相机名），统一不盖（见 tagSetupFrameWithFirstCamera），第一路读 CamB 靠来源不明的单帧吃它
        expect(si.pFrame->strCamera.isEmpty(), "the reloaded asset frame carries no camera name when the first route names a non-first camera", si.pFrame->strCamera);
        expect(static_cast<int>(si.pFrame->hoImage.GetGrayval(0, 0)[0].D()) == 100, "the asset holds CamB's pixels, not the main camera's",
               QString::number(si.pFrame->hoImage.GetGrayval(0, 0)[0].D()));
    }
    const qsizetype nBefore = log.lstPix1.size();           // 20261111 ZJH 试跑前已回来几次
    emit pBar->trialRunClicked();                           // 20261111 ZJH 试跑
    expect(waitUntil([&] { return log.lstPix1.size() > nBefore; }), "the trial after the reload comes back", pBar->hintText());
    expect(log.lstPix1.last() == 100 && log.lstOk1.last() == 1, "after the reload route 1 still draws CamB's picture", QString::number(log.lstPix1.last()));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}
int scenarioPinCamOld(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    // 20261111 ZJH 第一路读 CamB（不是相机表第一台）、setupImage 指着一张「修复前存下」的资产
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        makeTwoCamFlow(sol, QStringLiteral("CamB"), QStringLiteral("CamA"), [](qv::Flow& flow) {
            flow.nodes[0].params.set(QStringLiteral("setupImage"), QStringLiteral("assets/legacy/old.png"));   // 20261111 ZJH 老资产的相对路径
        });
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    const QString strSt = QString::fromLatin1(kSt);                     // 20261111 ZJH 工位名
    // 20261111 ZJH 手工放一张老资产：像素是相机表第一台（CamA）的（灰 250）、没有相机名（PNG 本来就不带）
    const QString strDir = quartz::foundation::Paths::recipes() + QStringLiteral("/assets/legacy");   // 20261111 ZJH 资产目录
    QDir().mkpath(strDir);                                              // 20261111 ZJH 建目录
    writeGrayPng(strDir + QStringLiteral("/old.png"), 64, 48, 250.0);   // 20261111 ZJH 老资产
    pEd->reloadStationForNewSolution(strSt);                            // 20261111 ZJH 钉的作废，按配方里记下的资产重定
    pump(150);                                                          // 20261111 ZJH 界面跟上
    const quartz::ui::SetupImage si = pEd->setupImageFor(strSt);        // 20261111 ZJH 此刻的调机图
    expect(si.pFrame != nullptr, "the old asset is read back");
    if (si.pFrame) {                                                    // 20261111 ZJH 有帧才查
        // 20261111 ZJH 第一路指定的不是相机表第一台：老资产里存的是相机表第一台的像素，不盖名（盖成 CamB 就是说谎），保持「来源不明」
        expect(si.pFrame->strCamera.isEmpty(), "an old asset is not tagged when the first route names a camera other than the table's first", si.pFrame->strCamera);
        expect(static_cast<int>(si.pFrame->hoImage.GetGrayval(0, 0)[0].D()) == 250, "the old asset's pixels are read as they are");
    }
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}
int scenarioPinCamMixed(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放（_Exit 收尾）
    const QString strPng = strRoot + QStringLiteral("/mixed_src.png");   // 20261111 ZJH 第一个图像源读的盘上图
    writeGrayPng(strPng, 64, 48, 180.0);                                 // 20261111 ZJH 灰 180
    // 20261111 ZJH 混合工位：相机表两台，第一个启用的图像源读盘（文件），第 2 路读 CamB
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        makeTwoCamFlow(sol, QString(), QStringLiteral("CamB"), [&strPng](qv::Flow& flow) {
            flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("file"));   // 20261111 ZJH 第一个图像源读盘
            flow.nodes[0].params.set(QStringLiteral("imageFile"), strPng);                // 20261111 ZJH 指着那张图
        });
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                      // 20261111 ZJH 被测编辑器
    const QString strSt = QString::fromLatin1(kSt);                     // 20261111 ZJH 工位名
    pump(100);                                                          // 20261111 ZJH 界面跟上
    const quartz::ui::SetupImage si = pEd->setupImageFor(strSt);        // 20261111 ZJH 此刻的调机图（读盘来源自己的图）
    expect(si.pFrame != nullptr, "the file source's own picture is the setup image");
    if (si.pFrame) {                                                    // 20261111 ZJH 有帧才查
        expect(si.pFrame->strCamera.isEmpty(), "a mixed station's main setup frame is not tagged with a camera", si.pFrame->strCamera);   // 20261111 ZJH 读盘来源没有相机表，不盖名
        expect(static_cast<int>(si.pFrame->hoImage.GetGrayval(0, 0)[0].D()) == 180, "the picture is the file's");
    }
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 相机路各自的调机图（多相机工位：第 2 路起的相机来源图像源也有自己的调机图）。五个场景共用的小帮手：
//   两台相机 CamA / CamB（图像源都显式写 source=camera；第 1 路 camera 空 = 相机表第一台、第 2 路读 CamB），每路一把卡尺。CamA 帧 64×48、CamB 帧 96×72（图幅可区分）
// ============================================================================
namespace {
// 20261111 ZJH 一帧：灰度 nGray、相机名 strCam、宽高 nW×nH、采集时刻 nTsUs
std::shared_ptr<quartz::abi::Frame> makeSizedCamFrame(int nGray, const QString& strCam, int nW, int nH, qint64 nTsUs) {
    auto pFrame = std::make_shared<quartz::abi::Frame>();                  // 20261111 ZJH 新帧
    pFrame->hoImage.GenImageConst("byte", nW, nH);                         // 20261111 ZJH 宽 × 高
    pFrame->hoImage = pFrame->hoImage.ScaleImage(0.0, static_cast<double>(nGray));   // 20261111 ZJH 全换成 nGray
    pFrame->strCamera = strCam;                                            // 20261111 ZJH 相机名
    pFrame->nTsUs = nTsUs;                                                 // 20261111 ZJH 采集时刻
    return pFrame;                                                         // 20261111 ZJH 交回
}
// 20261111 ZJH 产线记录流来一组帧：主帧 CamA（灰 nGrayA、64×48）、同组 CamB（灰 nGrayB、96×72）；bWithB 假 = 只有 CamA（这一轮没有 CamB 的图）
void feedCamGroup(FlowEditController* pEd, int nGrayA, int nGrayB, qint64 nTsUs, bool bWithB = true) {
    auto pMain = makeSizedCamFrame(nGrayA, QStringLiteral("CamA"), 64, 48, nTsUs);   // 20261111 ZJH 主帧
    if (bWithB) pMain->vecPeers.push_back(makeSizedCamFrame(nGrayB, QStringLiteral("CamB"), 96, 72, nTsUs));   // 20261111 ZJH 同组第二台
    quartz::ui::RecordView rv;                              // 20261111 ZJH 一条产线记录
    rv.strStation = QString::fromLatin1(kSt);               // 20261111 ZJH 本工位
    rv.nRunSeq = static_cast<int>(nTsUs);                   // 20261111 ZJH 轮号（随时刻变）
    rv.bOk = true;                                          // 20261111 ZJH OK
    rv.bHasFrame = true;                                    // 20261111 ZJH 带帧
    rv.pFrame = pMain;                                      // 20261111 ZJH 那一帧
    rv.pDisplay = std::make_shared<qv::DisplayPack>();      // 20261111 ZJH 空显示包
    pEd->onFlushed(QString::fromLatin1(kSt), rv, quartz::ui::StationCounters());   // 20261111 ZJH 记录流来一组
    pump(100);                                              // 20261111 ZJH 界面跟上
}
// 20261111 ZJH 一帧左上角的灰度（没帧 = −1）
int camPixelOf(const quartz::abi::FramePtr& pFrame) {
    if (!pFrame || !pFrame->hoImage.IsInitialized()) return -1;            // 20261111 ZJH 没帧 / 没像素
    return static_cast<int>(pFrame->hoImage.GetGrayval(0, 0)[0].D());      // 20261111 ZJH 读 (0,0)
}
// 20261111 ZJH 盘上一张图左上角的灰度（读不出 = −1）
int diskPixelOf(const QString& strFile) {
    try {                                                                  // 20261111 ZJH 读盘可能抛
        HalconCpp::HImage img;                                             // 20261111 ZJH 读进来
        img.ReadImage(strFile.toStdString().c_str());                      // 20261111 ZJH 读
        return static_cast<int>(img.GetGrayval(0, 0)[0].D());              // 20261111 ZJH 左上角灰度
    } catch (HalconCpp::HException&) {                                     // 20261111 ZJH 读不出
        return -1;                                                         // 20261111 ZJH 按读不出交回
    }
}
// 20261111 ZJH 场景的公共部件
struct CamRouteRig {
    ToolUiRig*    pRig = nullptr;      // 20261111 ZJH 夹具（故意不释放）
    FlowEditController* pEd = nullptr; // 20261111 ZJH 被测编辑器
    EditorToolBar* pBar = nullptr;     // 20261111 ZJH 顶栏
    PreviewStrip*  pStrip = nullptr;   // 20261111 ZJH 预览条
    LocalFlowRunner* pRunner = nullptr;   // 20261111 ZJH 本地试跑执行器
    HalconView*    pView = nullptr;    // 20261111 ZJH 大图
    RouteRunLog*   pLog = nullptr;     // 20261111 ZJH 每次试跑的记录
    QString        strSt;              // 20261111 ZJH 工位名
};
// 20261111 ZJH 建夹具：两台相机、两路相机来源（第 1 路 camera 空、第 2 路读 CamB）；预览条做成可见顶层窗口
// 20261112 ZJH 评审修复用例：fnBuild 非空时用它建方案（缺省仍是 makeTwoCamFlow 那套）
bool setUpCamRouteRig(const QString& strRoot, CamRouteRig* p, const std::function<void(qv::Solution&)>& fnBuild = {}) {
    p->pRig = new ToolUiRig();   // 20261112 ZJH 故意不释放（_Exit 收尾）
    expect(p->pRig->setUp(strRoot, [&](qv::Solution& sol) {
        if (fnBuild) fnBuild(sol);                                              // 20261112 ZJH 场景自己建
        else makeTwoCamFlow(sol, QString(), QStringLiteral("CamB"));            // 20261112 ZJH 缺省：两台相机、第 2 路读 CamB
    }), "rig set up");
    p->pEd = p->pRig->pEditor.get();                                       // 20261111 ZJH 被测编辑器
    p->pBar = qobject_cast<EditorToolBar*>(p->pEd->toolBarWidget());       // 20261111 ZJH 顶栏
    p->pStrip = qobject_cast<PreviewStrip*>(p->pEd->previewWidget());      // 20261111 ZJH 预览条
    p->pRunner = p->pEd->findChild<LocalFlowRunner*>();                    // 20261111 ZJH 本地试跑的执行器
    expect(p->pBar && p->pStrip && p->pRunner, "tool bar, preview strip and runner found");
    if (!p->pBar || !p->pStrip || !p->pRunner) return false;               // 20261111 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑
    p->pStrip->setParent(nullptr);            // 20261111 ZJH 预览条做成可见顶层窗口（大图要露面）
    p->pStrip->resize(900, 640);              // 20261111 ZJH 尺寸
    p->pStrip->show();                        // 20261111 ZJH 露面
    pump(200);                                // 20261111 ZJH 界面跟上
    p->pView = p->pStrip->view();             // 20261111 ZJH 大图
    expect(p->pView != nullptr, "strip has a view");
    if (!p->pView) return false;              // 20261111 ZJH 没有大图测不下去
    p->pLog = new RouteRunLog();              // 20261111 ZJH 每次试跑的记录（故意不释放）
    connectRouteRunLog(p->pRunner, p->pEd, p->pBar, p->pLog);   // 20261111 ZJH 接上
    p->strSt = QString::fromLatin1(kSt);      // 20261111 ZJH 工位名
    return true;                              // 20261111 ZJH 就绪
}
// 20261111 ZJH 试跑一次并等它回来
bool runCamRouteTrial(CamRouteRig& rig) {
    const qsizetype nBefore = rig.pLog->lstPix1.size();                    // 20261111 ZJH 之前回来几次
    emit rig.pBar->trialRunClicked();                                      // 20261111 ZJH 与用户点顶栏同一条路
    return waitUntil([&] { return rig.pLog->lstPix1.size() > nBefore; });  // 20261111 ZJH 等它回来
}
}   // namespace

// ============================================================================
// 20261111 ZJH 场景 camlatest（A2a）：两台相机、产线来过一组帧（CamA 250 / CamB 100）。第一路点「用最新一帧」——
//   两路各存各的资产（两个 setupImage 都是 assets/…、盘上像素各是各的相机的）、一个撤销步骤；一次撤销两个都回去、重做两个都回来；
//   之后产线又来一组别的帧、重载工位（模拟重开软件）、试跑：第 2 路出 100（吃自己的资产）、不报缺图，第 1 路出 250
// ============================================================================
int scenarioCamLatest(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261111 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261111 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261111 ZJH 编辑器
    RouteRunLog& log = *rig.pLog;                                          // 20261111 ZJH 试跑记录
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261111 ZJH 产线来一组：CamA 250 / CamB 100
    QToolButton* pLatest = rig.pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261111 ZJH 「用最新一帧」
    expect(pLatest && pLatest->isEnabled(), "use latest frame is enabled once a frame came in");
    if (!pLatest) return 1;                                                // 20261111 ZJH 没有就测不下去
    const int nIdx0 = pEd->draftModel().undoStack()->index();             // 20261111 ZJH 点之前撤销栈在哪（判步数用 index()）
    pLatest->click();                                                      // 20261111 ZJH 与用户点同一条路（没选节点 = 第一路）
    expect(waitUntil([&] { return !log.lstPix1.isEmpty(); }), "pinning the latest frame runs the flow", rig.pBar->hintText());
    const QString strV1 = rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage"));     // 20261111 ZJH 第 1 路写进参数的值
    const QString strV2 = rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage"));   // 20261111 ZJH 第 2 路写进参数的值
    expect(strV1.startsWith(QStringLiteral("assets/")) && strV2.startsWith(QStringLiteral("assets/")) && strV1 != strV2, "both routes store their own recipe asset", strV1 + QStringLiteral(" | ") + strV2);
    const QString strRecipes = quartz::foundation::Paths::recipes() + QLatin1Char('/');   // 20261111 ZJH 配方目录
    expect(diskPixelOf(strRecipes + strV1) == 250, "route 1's asset holds CamA's pixels", QString::number(diskPixelOf(strRecipes + strV1)));
    expect(diskPixelOf(strRecipes + strV2) == 100, "route 2's asset holds CamB's pixels", QString::number(diskPixelOf(strRecipes + strV2)));
    expect(pEd->draftModel().undoStack()->index() == nIdx0 + 1, "the whole thing is one undo step", QString::number(pEd->draftModel().undoStack()->index() - nIdx0));
    expect(log.lstPix1.value(0) == 250 && log.lstPix2.value(0) == 100, "the run after pinning sees each camera's own picture",
           QString::number(log.lstPix1.value(0)) + QLatin1Char(',') + QString::number(log.lstPix2.value(0)));
    // 20261111 ZJH 一次撤销：两个参数都回到空；重做：两个都回来
    pEd->undoRedo(true);                                                   // 20261111 ZJH 撤销一步
    pump(300);                                                             // 20261111 ZJH 界面跟上
    expect(rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).isEmpty() && rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")).isEmpty(),
           "one undo brings both setupImage parameters back to empty");
    expect(pEd->draftModel().undoStack()->index() == nIdx0, "the undo step count is back", QString::number(pEd->draftModel().undoStack()->index() - nIdx0));
    pEd->undoRedo(false);                                                  // 20261111 ZJH 重做
    pump(300);                                                             // 20261111 ZJH 界面跟上
    expect(rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")) == strV1 && rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")) == strV2,
           "one redo brings both back");
    // 20261111 ZJH 产线又来一组别的帧、重载工位（模拟重开软件）、试跑：第 2 路吃自己的资产
    feedCamGroup(pEd, 240, 60, 200);                                       // 20261111 ZJH 新一组：CamA 240 / CamB 60
    pEd->reloadStationForNewSolution(rig.strSt);                           // 20261111 ZJH 与换型重载同一条路：钉的作废、按配方里记下的资产重定
    pump(150);                                                             // 20261111 ZJH 界面跟上
    expect(runCamRouteTrial(rig), "the trial after the reload comes back", rig.pBar->hintText());
    expect(log.lstOk2.last() == 1 && log.lstPix2.last() == 100, "after the reload route 2 draws its own stored picture (CamB 100), not the newer group's 60",
           QString::number(log.lstPix2.last()) + QLatin1Char(' ') + log.lstErr2.last());
    expect(!log.lstErr2.last().contains(QStringLiteral("没有相机")), "route 2 does not report a missing picture", log.lstErr2.last());
    expect(log.lstOk1.last() == 1 && log.lstPix1.last() == 250, "route 1 draws its stored picture", QString::number(log.lstPix1.last()));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 camselect（A2b）：选中第 2 路（相机来源）——小签显示这一路钉的那张、点名「图像源 2」；上一张 / 下一张置灰并说「相机帧翻不了」；
//   「用最新一帧」只写第 2 路的资产（拿最新那组里 CamB 的帧）、第 1 路参数不动；「从文件打开」写第 2 路的 setupImage、读出的帧相机名 = CamB
// ============================================================================
int scenarioCamSelect(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261111 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261111 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261111 ZJH 编辑器
    RouteRunLog& log = *rig.pLog;                                          // 20261111 ZJH 试跑记录
    QToolButton* pPrev = rig.pStrip->findChild<QToolButton*>(QStringLiteral("setupPrev"));       // 20261111 ZJH 「‹ 上一张」
    QToolButton* pNext = rig.pStrip->findChild<QToolButton*>(QStringLiteral("setupNext"));       // 20261111 ZJH 「下一张 ›」
    QToolButton* pLatest = rig.pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261111 ZJH 「用最新一帧」
    expect(pPrev && pNext && pLatest, "setup bar buttons found");
    if (!pPrev || !pNext || !pLatest) return 1;                            // 20261111 ZJH 没有就测不下去
    const auto fnChip = [&]() { return rig.pStrip->setupChipText(); };     // 20261111 ZJH 小签全文
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261111 ZJH 产线来一组：CamA 250 / CamB 100
    expect(runCamRouteTrial(rig), "the first trial run comes back (pins both routes)", rig.pBar->hintText());
    expect(log.lstPix1.last() == 250 && log.lstPix2.last() == 100, "route 1 sees CamA, route 2 sees CamB", QString::number(log.lstPix1.last()) + QLatin1Char(',') + QString::number(log.lstPix2.last()));
    feedCamGroup(pEd, 240, 60, 200);                                       // 20261111 ZJH 又来一组：CamA 240 / CamB 60（钉住的不该变）
    // 20261111 ZJH ① 选第 2 路的卡尺：小签点名这一路、是 CamB 那一帧；翻图置灰并说「相机帧翻不了」
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261111 ZJH 选第 2 路的卡尺
    pump(150);                                                             // 20261111 ZJH 界面跟上
    expect(fnChip().contains(QStringLiteral("图像源 2")) && fnChip().contains(QStringLiteral("CamB")), "route 2's chip names the route and the camera", fnChip());
    expect(!pNext->isEnabled() && !pPrev->isEnabled(), "step buttons are greyed on a camera route");
    expect(pNext->toolTip().contains(QStringLiteral("翻不了")) && pPrev->toolTip().contains(QStringLiteral("翻不了")), "the grey step buttons say camera frames cannot be stepped", pNext->toolTip());
    expect(pLatest->isEnabled(), "use latest frame is on for a camera route", pLatest->toolTip());
    QString strWhy;                                                        // 20261111 ZJH 失败原因
    expect(!pEd->stepSetupImage(1, &strWhy) && strWhy.contains(QStringLiteral("翻不了")), "stepping a camera route is refused with a reason", strWhy);
    expect(rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")).isEmpty() && rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).isEmpty(), "a refused step writes nothing");
    // 20261111 ZJH ② 「用最新一帧」：只写第 2 路，存的是最新那组里 CamB 的帧（60）；第 1 路参数不动、第 1 路仍在老的那张
    const int nIdx0 = pEd->draftModel().undoStack()->index();             // 20261111 ZJH 点之前撤销栈在哪
    pLatest->click();                                                      // 20261111 ZJH 与用户点同一条路
    expect(waitUntil([&] { return !rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")).isEmpty(); }), "use latest frame on route 2 writes route 2's setupImage");
    waitUntil([&] { return log.lstPix2.last() == 60; });                   // 20261111 ZJH 等第 2 路在新图上跑出来
    const QString strV2 = rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage"));   // 20261111 ZJH 第 2 路写进参数的值
    expect(strV2.startsWith(QStringLiteral("assets/")) && diskPixelOf(quartz::foundation::Paths::recipes() + QLatin1Char('/') + strV2) == 60,
           "route 2's asset holds the latest group's CamB picture", strV2);
    expect(rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).isEmpty(), "route 1's setupImage is untouched");
    expect(pEd->draftModel().undoStack()->index() == nIdx0 + 1, "one undo step for route 2's latest frame", QString::number(pEd->draftModel().undoStack()->index() - nIdx0));
    expect(log.lstPix2.last() == 60 && log.lstPix1.last() == 250, "route 2 now runs on 60 while route 1 stays on 250", QString::number(log.lstPix2.last()) + QLatin1Char(',') + QString::number(log.lstPix1.last()));
    // 20261111 ZJH ③ 「从文件打开」：写第 2 路的 setupImage（盘上图）、读出来的帧相机名 = CamB、像素 150
    const QString strPng = strRoot + QStringLiteral("/open_b.png");       // 20261111 ZJH 盘上一张图
    writeGrayPng(strPng, 96, 72, 150.0);                                   // 20261111 ZJH 灰 150
    pEd->setPickSetupImageFn([strPng](const QString&) { return strPng; });   // 20261111 ZJH 选文件框注入：交这一张
    expect(pEd->openSetupImageFile(&strWhy), "open file on route 2", strWhy);
    expect(waitUntil([&] { return log.lstPix2.last() == 150; }), "open file switches route 2 to the picked picture", QString::number(log.lstPix2.last()));
    expect(QFileInfo(rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage"))) == QFileInfo(strPng), "route 2's setupImage holds the picked file",
           rig.pRig->liveParam(QStringLiteral("图像源 2"), QStringLiteral("setupImage")));
    expect(rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("setupImage")).isEmpty(), "route 1's setupImage is still untouched");
    const quartz::abi::FramePtr pFrameB = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamB"));   // 20261111 ZJH 第 2 路此刻钉的帧
    expect(pFrameB && pFrameB->strCamera == QStringLiteral("CamB") && camPixelOf(pFrameB) == 150, "the picture read from disk is tagged with CamB",
           pFrameB ? pFrameB->strCamera : QStringLiteral("<no frame>"));
    expect(fnChip().contains(QStringLiteral("open_b.png")) && fnChip().contains(QStringLiteral("图像源 2")), "the chip says the picked file on route 2", fnChip());
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 camview（A2c，也是 A4 的逐项断言）：没存过资产、只有产线最新帧。选中第 2 路及其下游卡尺——预览替身（大图）、取样、画 ROI 的底图都是 CamB 那一帧
//   （96×72、灰 100，不是 CamA 的 64×48）；之后产线又来新帧，钉住的那张不变
// ============================================================================
int scenarioCamView(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261111 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261111 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261111 ZJH 编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261111 ZJH 工具面板（「在图上画」从它发）
    expect(pWs != nullptr, "workspace found");
    if (!pWs) return 1;                                                    // 20261111 ZJH 没有就测不下去
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261111 ZJH 产线来一组：CamA 250（64×48）/ CamB 100（96×72）；没有试跑、没有资产
    // 20261111 ZJH ① 预览替身：选第 2 路的卡尺，大图是 CamB 那一帧
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261111 ZJH 选第 2 路的卡尺
    pump(200);                                                             // 20261111 ZJH 界面跟上
    expect(shownSizeOf(rig.pView) == QStringLiteral("96x72"), "the big image is CamB's frame (96x72)", shownSizeOf(rig.pView));
    const HalconCpp::HImage imgShown = rig.pView->shownImage();            // 20261111 ZJH 大图上那张
    expect(imgShown.IsInitialized() && static_cast<int>(imgShown.GetGrayval(0, 0)[0].D()) == 100, "the big image is gray 100 (CamB's)");
    // 20261111 ZJH ①b 训练 / 掩模的工作图（setWorkingImageFn 交给适配器的那张）：面板指着第 2 路的卡尺时是 CamB 那一帧，不是第一路的调机图
    if (PreviewStripSetupView* pSetupView = pEd->setupViewForTest()) {
        const HalconCpp::HImage imgWork = pSetupView->workingImage();   // 20261111 ZJH 宿主交的工作图
        Hlong nWorkW = 0, nWorkH = 0;                                   // 20261111 ZJH 它的宽高
        if (imgWork.IsInitialized()) imgWork.GetImageSize(&nWorkW, &nWorkH);
        expect(imgWork.IsInitialized() && nWorkW == 96 && nWorkH == 72 && static_cast<int>(imgWork.GetGrayval(0, 0)[0].D()) == 100,
               "the training / mask working image of route 2 is CamB's pinned frame", QStringLiteral("%1x%2").arg(static_cast<qlonglong>(nWorkW)).arg(static_cast<qlonglong>(nWorkH)));
    }
    // 20261111 ZJH ② 画 ROI 的底图：在第 2 路的卡尺上点「在图上画」，大图仍是 CamB 那一帧
    emit pWs->roiRequested(QStringLiteral("卡尺乙"), QStringLiteral("measureRoi"));   // 20261111 ZJH 与点「在图上画」同一条路
    pump(200);                                                             // 20261111 ZJH 进画框态
    expect(rig.pView->roiDrawing(), "box draw starts on route 2", rig.pBar->hintText());
    expect(shownSizeOf(rig.pView) == QStringLiteral("96x72"), "while drawing the big image is CamB's frame", shownSizeOf(rig.pView));
    emit rig.pStrip->roiCancel();                                          // 20261111 ZJH 收掉
    rig.pView->cancelRoiDraw();                                            // 20261111 ZJH 离屏保险：自己退出
    pump(200);                                                             // 20261111 ZJH 收尾
    // 20261111 ZJH ③ 取样：开取样后画面换成取样用的图，也是 CamB 那一帧
    QString strWhy;                                                        // 20261111 ZJH 开不了的原因
    expect(pEd->setTouch(true, &strWhy), "touch on a route 2 caliper", strWhy);
    pump(100);                                                             // 20261111 ZJH 界面跟上
    expect(shownSizeOf(rig.pView) == QStringLiteral("96x72"), "the sampling picture is CamB's frame", shownSizeOf(rig.pView));
    const HalconCpp::HImage imgTouch = rig.pView->shownImage();            // 20261111 ZJH 取样画面上那张
    expect(imgTouch.IsInitialized() && static_cast<int>(imgTouch.GetGrayval(0, 0)[0].D()) == 100, "the sampling picture is gray 100", imgTouch.IsInitialized() ? QString::number(imgTouch.GetGrayval(0, 0)[0].D()) : QStringLiteral("<none>"));
    pEd->setTouch(false, &strWhy);                                         // 20261111 ZJH 收取样
    pump(100);                                                             // 20261111 ZJH 界面跟上
    // 20261111 ZJH ④ 第 1 路的卡尺：画面是 CamA 的 64×48（零变化）
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺甲"));                   // 20261111 ZJH 选第 1 路的卡尺
    pump(200);                                                             // 20261111 ZJH 界面跟上
    expect(shownSizeOf(rig.pView) != QStringLiteral("96x72"), "route 1 does not show CamB's frame", shownSizeOf(rig.pView));
    // 20261111 ZJH ⑤ 产线又来新帧（CamB 60、80×60）：钉住的那张不变——再选第 2 路，画面、取样图、接口都还是 100
    feedCamGroup(pEd, 240, 60, 200);                                       // 20261111 ZJH 又来一组
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261111 ZJH 再选第 2 路
    pump(200);                                                             // 20261111 ZJH 界面跟上
    const HalconCpp::HImage imgAgain = rig.pView->shownImage();            // 20261111 ZJH 大图上那张
    expect(imgAgain.IsInitialized() && static_cast<int>(imgAgain.GetGrayval(0, 0)[0].D()) == 100, "after a newer group arrives the pinned CamB frame is unchanged",
           imgAgain.IsInitialized() ? QString::number(imgAgain.GetGrayval(0, 0)[0].D()) : QStringLiteral("<none>"));
    expect(rig.pStrip->setupChipText().contains(QStringLiteral("CamB")), "the chip still says CamB", rig.pStrip->setupChipText());
    // 20261111 ZJH ⑥ 试跑：第 2 路在钉住的那张上跑（100），不是新来的 60（第 1 路的主调机图这时才第一次钉：不在本场景断言范围）
    expect(runCamRouteTrial(rig), "a trial run comes back", rig.pBar->hintText());
    expect(rig.pLog->lstPix2.last() == 100 && rig.pLog->lstOk2.last() == 1, "the trial runs route 2 on its pinned frame", QString::number(rig.pLog->lstPix2.last()));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 camcache（A1 / A2d）：相机路钉的帧不被 5 秒目录重列与 forceSecondaryDirRescan 清掉；节点被删后缓存条目清掉
// ============================================================================
int scenarioCamCache(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261111 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261111 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261111 ZJH 编辑器
    qint64 nClockMs = 1000;                                                // 20261111 ZJH 假时钟（毫秒）
    pEd->setSecondaryClockFnForTest([&nClockMs]() { return nClockMs; });   // 20261111 ZJH 钉住 secondaryPin 的时钟
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261111 ZJH 产线来一组：CamA 250 / CamB 100
    expect(runCamRouteTrial(rig), "the first trial run comes back", rig.pBar->hintText());
    expect(pEd->secondaryPinCacheKeysForTest().contains(QStringLiteral("图像源 2")), "the camera route is cached after a run", pEd->secondaryPinCacheKeysForTest().join(QLatin1Char(',')));
    feedCamGroup(pEd, 240, 60, 200);                                       // 20261111 ZJH 又来一组（钉住的不该变）
    // 20261111 ZJH 用户显式动作（上一张：被拒，但先作废各路目录签名）与手动试跑（也 forceSecondaryDirRescan）：相机路钉的帧还在
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261111 ZJH 选第 2 路
    pump(150);                                                             // 20261111 ZJH 界面跟上
    QString strWhy;                                                        // 20261111 ZJH 被拒的原因
    pEd->stepSetupImage(1, &strWhy);                                       // 20261111 ZJH 上一张 / 下一张的入口：先 forceSecondaryDirRescan 再被拒
    expect(camPixelOf(pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamB"))) == 100, "after forceSecondaryDirRescan the pinned CamB frame is still there");
    // 20261111 ZJH 5 秒时限过了（时钟拨 20 s）再问：仍在
    nClockMs += 20000;                                                     // 20261111 ZJH 过 20 秒
    expect(runCamRouteTrial(rig), "a trial run after the 5 second limit comes back", rig.pBar->hintText());
    expect(camPixelOf(pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamB"))) == 100, "after the 5 second relist limit the pinned CamB frame is still there");
    expect(rig.pLog->lstPix2.last() == 100, "the trial still runs route 2 on the pinned frame", QString::number(rig.pLog->lstPix2.last()));
    // 20261111 ZJH 删掉第 2 路图像源（连它的卡尺）：下一次试跑之后缓存条目清掉
    expect(pEd->deleteNodes({QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")}, &strWhy), "delete route 2", strWhy);
    pump(200);                                                             // 20261111 ZJH 界面跟上
    runCamRouteTrial(rig);                                                 // 20261111 ZJH 再算一次各路钉图（回不回来都行：只看缓存）
    expect(!pEd->secondaryPinCacheKeysForTest().contains(QStringLiteral("图像源 2")), "the deleted camera route's cache entry is dropped", pEd->secondaryPinCacheKeysForTest().join(QLatin1Char(',')));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261111 ZJH 场景 camiface（B1 / B3 / B4）：setupFrameOfCamera——问 CamA / CamB 各返回各路钉的帧；问不存在的相机或那一路没钉 → 空；结果不随选中节点变；
//   再按标定向导取底图那一段（calibBaseFrame）核三种语义：标第一路那台相机不置回退标志；标其它相机且那一路没钉图仍置；来源不明的无名单帧仍置
// ============================================================================
int scenarioCamIface(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261111 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261111 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261111 ZJH 编辑器
    const QString strA = QStringLiteral("CamA"), strB = QStringLiteral("CamB");   // 20261111 ZJH 两台相机
    // 20261111 ZJH ① 一帧都没来：两路都没钉，问谁都是空
    expect(!pEd->setupFrameOfCamera(rig.strSt, strA) && !pEd->setupFrameOfCamera(rig.strSt, strB), "nothing is pinned before any frame came in");
    // 20261111 ZJH ② 来一组并试跑（两路各钉住）：各返回各路的帧
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261111 ZJH CamA 250 / CamB 100
    expect(runCamRouteTrial(rig), "the trial run comes back", rig.pBar->hintText());
    const quartz::abi::FramePtr pA = pEd->setupFrameOfCamera(rig.strSt, strA);   // 20261111 ZJH 第 1 路钉的帧
    const quartz::abi::FramePtr pB = pEd->setupFrameOfCamera(rig.strSt, strB);   // 20261111 ZJH 第 2 路钉的帧
    expect(pA && pA->strCamera == strA && camPixelOf(pA) == 250, "CamA gives route 1's pinned frame", pA ? QString::number(camPixelOf(pA)) : QStringLiteral("<null>"));
    expect(pB && pB->strCamera == strB && camPixelOf(pB) == 100, "CamB gives route 2's pinned frame", pB ? QString::number(camPixelOf(pB)) : QStringLiteral("<null>"));
    expect(!pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamX")), "a camera the station does not have gives null");
    expect(!pEd->setupFrameOfCamera(rig.strSt, QString()), "an empty camera name gives null");
    expect(!pEd->setupFrameOfCamera(QStringLiteral("别的工位"), strA), "an unknown station gives null");
    // 20261111 ZJH ③ 结果不随选中节点变：选第 1 路的卡尺、第 2 路的卡尺、什么都不选，同一张
    for (const char* szNode : {"卡尺甲", "卡尺乙", "图像源 2", "图像源"}) {
        pEd->focusNode(rig.strSt, QString::fromUtf8(szNode));              // 20261111 ZJH 选这个节点
        pump(150);                                                         // 20261111 ZJH 界面跟上
        expect(pEd->setupFrameOfCamera(rig.strSt, strA) == pA && pEd->setupFrameOfCamera(rig.strSt, strB) == pB, "the result does not depend on the selected node", QString::fromUtf8(szNode));
    }
    // 20261111 ZJH ④ 标定向导取底图那一段：先问接口，空才退回老办法
    const quartz::abi::FramePtr pStation = pEd->previewFrame();           // 20261111 ZJH 老办法取的那张（编辑器预览帧）
    bool bFb = true;                                                       // 20261111 ZJH 回退标志
    expect(quartz::ui::calibBaseFrame(pA, pStation, strA, &bFb) == pA && !bFb, "calibrating the first route's camera takes its pinned frame without a fallback note");
    expect(quartz::ui::calibBaseFrame(pB, pStation, strB, &bFb) == pB && !bFb, "calibrating CamB takes route 2's pinned frame without a fallback note");
    // 20261111 ZJH ⑤ 这一轮没有 CamB 的图、第 2 路也没钉过：接口空、站里的帧也挑不到 CamB——仍置回退标志（用站里的帧）
    auto pOnlyA = std::make_shared<quartz::abi::Frame>(*makeSizedCamFrame(250, strA, 64, 48, 300));   // 20261111 ZJH 只有 CamA 的一帧（无同组）
    const quartz::abi::FramePtr pOnlyAConst = pOnlyA;                      // 20261111 ZJH 只读句柄
    expect(quartz::ui::calibBaseFrame(quartz::abi::FramePtr(), pOnlyAConst, strB, &bFb) == pOnlyAConst && bFb, "no pinned frame for CamB and none in the group: fallback note stays");
    // 20261111 ZJH ⑥ 来源不明的无名单帧：仍置回退标志
    auto pNameless = std::make_shared<quartz::abi::Frame>(*makeSizedCamFrame(180, QString(), 64, 48, 301));   // 20261111 ZJH 盘上的图（没有相机名）
    const quartz::abi::FramePtr pNamelessConst = pNameless;                // 20261111 ZJH 只读句柄
    expect(quartz::ui::calibBaseFrame(quartz::abi::FramePtr(), pNamelessConst, strB, &bFb) == pNamelessConst && bFb, "a nameless frame of unknown origin keeps the fallback note");
    // 20261111 ZJH ⑦ 单相机工位（相机名空）：照旧原样、不置
    expect(quartz::ui::calibBaseFrame(pB, pNamelessConst, QString(), &bFb) == pNamelessConst && !bFb, "no camera name (single camera station): the station frame as it is, no note");
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 全过为 0
}

// ============================================================================
// 20261112 ZJH 评审修复（B1–B7）的界面场景。公共小帮手：方案建得像「新建工位」那样——图像源参数整个留空（没有 source 键）、第 2 路起只写 camera
// ============================================================================
namespace {
// 20261112 ZJH 两路图像源 + 各一把卡尺；两路都不写 source 键（Solution::setParam 里的 validate 会在第一次写参数时把它补成 camera），第 1 路不写任何参数，
// 第 2 路只在 bTwoCams 时写 camera=CamB（单相机时也不写）
void makeNoSourceKeyFlow(qv::Solution& sol, bool bTwoCams) {
    qv::StationDef& st = sol.stations[0];                                  // 20261112 ZJH 夹具那个检测工位
    st.lstCameras = bTwoCams ? QStringList{QStringLiteral("CamA"), QStringLiteral("CamB")} : QStringList{QStringLiteral("CamA")};   // 20261112 ZJH 相机表
    qv::Flow& flow = st.flow;                                              // 20261112 ZJH 换掉夹具缺省的流程
    flow = qv::Flow();                                                     // 20261112 ZJH 清空
    flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺甲"), QStringLiteral("Caliper"))
               << mk(QStringLiteral("图像源 2"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺乙"), QStringLiteral("Caliper"));   // 20261112 ZJH 两路
    if (bTwoCams) flow.nodes[2].params.set(QStringLiteral("camera"), QStringLiteral("CamB"));   // 20261112 ZJH 第 2 路读 CamB
    flow.nodes[1].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));     // 20261112 ZJH 卡尺甲读第 1 路
    flow.nodes[3].params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源 2.image"));   // 20261112 ZJH 卡尺乙读第 2 路
    flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺甲")} << qv::FlowEdge{QStringLiteral("图像源 2"), QStringLiteral("卡尺乙")};   // 20261112 ZJH 两条链
}
}   // namespace

// ============================================================================
// 20261112 ZJH 场景 sigsrc2e / sigsrc2c / sigsrc1c（评审 B1）：新建工位的图像源没有 source 键，第一次写图像源参数时 validate 把它补成 camera，
//   原来来源签名拿原样字符串（空 → camera）认为「来源变了」，去重读资产 / 重钉最新一帧——调机图悄悄换掉、内存里那组帧被资产重读顶掉。
//   sigsrc2e：两台相机、先试跑钉住最新一组（CamA 250 / CamB 100），第一次写第一路图像源参数（toGray）→ 主钉帧不换（指针 / 帧号 / 同组帧都在）；
//             再来新一组、点「用最新一帧」→ 钉的是新一组（同组帧还在、第 2 路吃到自己相机的像素 60），再写一次参数仍不换
//   sigsrc2c：两台相机、没有试跑，第一次写参数就是点「用最新一帧」本身 → 点完主钉帧是点的那一组（带同组帧、时刻是来的那组），第 2 路吃 CamB 的 100；再写参数仍不换
//   sigsrc1c：单相机工位同样流程 → 点完钉的是内存里那一帧（时刻是来的那组、没被盘上资产重读顶成「现在」），再写参数仍不换
// ============================================================================
static int runSigNoSource(const QString& strRoot, int nMode) {
    const bool bTwoCams = nMode != 2;                                      // 20261112 ZJH 是不是两台相机
    CamRouteRig rig;                                                       // 20261112 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig, [bTwoCams](qv::Solution& sol) { makeNoSourceKeyFlow(sol, bTwoCams); })) return 1;   // 20261112 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261112 ZJH 编辑器
    RouteRunLog& log = *rig.pLog;                                          // 20261112 ZJH 试跑记录
    expect(rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("source")).isEmpty(), "premise: a freshly built station has no source key on its image source",
           rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("source")));
    QString strWhy;                                                        // 20261112 ZJH 失败原因
    // 20261112 ZJH 第一路此刻钉着的帧：两台相机问接口（指针原样），单相机问 setupImageFor（交的是外壳拷贝，认元数据）
    const auto fnFirstTs = [&]() -> qint64 {
        if (bTwoCams) { const quartz::abi::FramePtr p = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA")); return p ? p->nTsUs : -1; }
        const quartz::ui::SetupImage si = pEd->setupImageFor(rig.strSt);   // 20261112 ZJH 单相机：此刻的调机图
        return si.pFrame ? si.pFrame->nTsUs : -1;                          // 20261112 ZJH 采集时刻（没图 = −1）
    };
    quartz::abi::FramePtr pA0;                                             // 20261112 ZJH 第一次写参数之前钉着的第一路帧（两台相机）
    if (nMode == 0) {                                                      // 20261112 ZJH sigsrc2e：先试跑钉住最新一组
        feedCamGroup(pEd, 250, 100, 100);                                  // 20261112 ZJH 产线来一组：CamA 250 / CamB 100，时刻 100
        expect(runCamRouteTrial(rig), "the first trial run comes back (pins both routes)", rig.pBar->hintText());
        pA0 = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA"));  // 20261112 ZJH 第一路钉的帧
        expect(pA0 && pA0->vecPeers.size() == 1 && pA0->nTsUs == 100, "route 1 is pinned to the fed group with its peer", pA0 ? QString::number(pA0->vecPeers.size()) : QStringLiteral("<null>"));
        // 20261112 ZJH 第一次写第一路图像源的参数：validate 把 source 补成 camera
        expect(pEd->setParamValue(QStringLiteral("图像源"), QStringLiteral("toGray"), false, &strWhy), "first write to the first image source", strWhy);
        pump(300);                                                         // 20261112 ZJH 善后跟上
        expect(rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("source")) == QStringLiteral("camera"), "the write filled the source key with camera",
               rig.pRig->liveParam(QStringLiteral("图像源"), QStringLiteral("source")));
        const quartz::abi::FramePtr pA1 = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA"));   // 20261112 ZJH 写之后钉着的
        expect(pA1 && pA1 == pA0, "after the first parameter write the pinned main frame is the same frame (not re-read from an asset or re-pinned)");
        expect(pA1 && pA1->vecPeers.size() == 1 && pA1->nTsUs == 100, "its peer frame is still there", pA1 ? QString::number(pA1->vecPeers.size()) : QStringLiteral("<null>"));
        feedCamGroup(pEd, 240, 60, 200);                                   // 20261112 ZJH 产线又来一组：CamA 240 / CamB 60，时刻 200
    } else {
        feedCamGroup(pEd, 250, 100, 100, bTwoCams);                        // 20261112 ZJH 产线来一组（单相机没有 CamB），时刻 100
    }
    // 20261112 ZJH 点「用最新一帧」（sigsrc2c / sigsrc1c：第一次写参数就是它；sigsrc2e：第二次）
    QToolButton* pLatest = rig.pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261112 ZJH 「用最新一帧」
    expect(pLatest && pLatest->isEnabled(), "use latest frame is enabled once a frame came in");
    if (!pLatest) return 1;                                                // 20261112 ZJH 没有就测不下去
    const qsizetype nRuns0 = log.lstPix1.size();                           // 20261112 ZJH 点之前回来几次
    pLatest->click();                                                      // 20261112 ZJH 与用户点同一条路
    expect(waitUntil([&] { return log.lstPix1.size() > nRuns0; }), "pinning the latest frame runs the flow", rig.pBar->hintText());
    const qint64 nTsNew = nMode == 0 ? 200 : 100;                          // 20261112 ZJH 点的那一组的采集时刻
    expect(fnFirstTs() == nTsNew, "after use-latest the pinned frame is the group that was clicked (not re-read from the stored asset)", QString::number(fnFirstTs()));
    if (bTwoCams) {                                                        // 20261112 ZJH 两台相机：同组帧还在、第 2 路吃自己相机的像素
        const quartz::abi::FramePtr pL = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA"));   // 20261112 ZJH 钉着的第一路帧
        expect(pL && pL->vecPeers.size() == 1 && camPixelOf(pL) == (nMode == 0 ? 240 : 250), "the pinned main frame still carries its peer frame",
               pL ? QString::number(pL->vecPeers.size()) + QLatin1Char('/') + QString::number(camPixelOf(pL)) : QStringLiteral("<null>"));
        expect(log.lstPix2.last() == (nMode == 0 ? 60 : 100) && log.lstOk2.last() == 1, "route 2 sees its own camera's pixels right away",
               QString::number(log.lstPix2.last()) + QLatin1Char(' ') + log.lstErr2.last());
        // 20261112 ZJH 再写一次参数：主钉帧仍不换（指针不变）
        expect(pEd->setParamValue(QStringLiteral("图像源"), QStringLiteral("toGray"), true, &strWhy), "another write to the first image source", strWhy);
        pump(300);                                                         // 20261112 ZJH 善后跟上
        expect(pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA")) == pL, "a later parameter write does not swap the pinned main frame");
    } else {                                                               // 20261112 ZJH 单相机
        expect(pEd->setParamValue(QStringLiteral("图像源"), QStringLiteral("toGray"), true, &strWhy), "another write to the first image source", strWhy);
        pump(300);                                                         // 20261112 ZJH 善后跟上
        expect(fnFirstTs() == nTsNew, "a later parameter write does not swap the pinned frame", QString::number(fnFirstTs()));
    }
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 全过为 0
}
int scenarioSigSrc2e(const QString& strRoot) { return runSigNoSource(strRoot, 0); }   // 20261112 ZJH 两台相机，先试跑再写参数
int scenarioSigSrc2c(const QString& strRoot) { return runSigNoSource(strRoot, 1); }   // 20261112 ZJH 两台相机，点「用最新一帧」就是第一次写参数
int scenarioSigSrc1c(const QString& strRoot) { return runSigNoSource(strRoot, 2); }   // 20261112 ZJH 单相机，同上

// ============================================================================
// 20261112 ZJH 场景 camgroup / camgroupfb（评审 B2）：相机路没有自己的资产时先从第一路钉住的那组帧里取本相机那一帧（同一组）。
//   camgroup：产线来 G1（CamA 250 / CamB 100，时刻 100）→ 第一路钉 G1 → 产线又来 G2（240 / 60）→ 选中第 2 路：钉的是 G1 里的 CamB（100，时刻 100），不是最新的 60；
//             再来 G3 并切到别的工位再切回：第 2 路仍是 G1 的 CamB（切工位清了相机路缓存，重钉时不许变成最新一帧）
//   camgroupfb：第一路钉住的那组里没有 CamB（只有 CamA）→ 第 2 路退到最新一帧里的 CamB（原行为）
// ============================================================================
int scenarioCamGroup(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261112 ZJH 公共部件
    // 20261112 ZJH 方案里另加一个工位 S2（用来切走再切回）
    if (!setUpCamRouteRig(strRoot, &rig, [](qv::Solution& sol) {
            makeTwoCamFlow(sol, QString(), QStringLiteral("CamB"));        // 20261112 ZJH 两台相机、第 2 路读 CamB
            qv::StationDef s2;                                             // 20261112 ZJH 别的工位：软触发、只有图像源
            s2.strName = QStringLiteral("S2");
            s2.strExecutor = QStringLiteral("local");
            s2.trigger = qv::TriggerMode::Software;
            s2.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource"));
            sol.stations.push_back(s2);
        })) return 1;                                                      // 20261112 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261112 ZJH 编辑器
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261112 ZJH G1：CamA 250 / CamB 100，时刻 100
    const quartz::ui::SetupImage si1 = pEd->setupImageFor(rig.strSt);      // 20261112 ZJH 第一路此刻定下来的调机图（钉住 G1；没有试跑也钉）
    expect(si1.pFrame && si1.pFrame->nTsUs == 100, "route 1 is pinned to G1", si1.pFrame ? QString::number(si1.pFrame->nTsUs) : QStringLiteral("<null>"));
    feedCamGroup(pEd, 240, 60, 200);                                       // 20261112 ZJH G2：CamA 240 / CamB 60，时刻 200（产线最新）
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261112 ZJH 选第 2 路的卡尺：这一路第一次钉图
    pump(200);                                                             // 20261112 ZJH 界面跟上
    const quartz::abi::FramePtr pB = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamB"));   // 20261112 ZJH 第 2 路钉的帧
    expect(pB && camPixelOf(pB) == 100 && pB->nTsUs == 100, "route 2 is pinned to the same group as route 1 (G1's CamB), not to the newest line frame",
           pB ? QString::number(camPixelOf(pB)) + QLatin1Char('@') + QString::number(pB->nTsUs) : QStringLiteral("<null>"));
    const quartz::abi::FramePtr pA = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA"));   // 20261112 ZJH 第 1 路钉的帧
    expect(pA && camPixelOf(pA) == 250 && pA->nTsUs == 100, "route 1 stays on G1", pA ? QString::number(camPixelOf(pA)) : QStringLiteral("<null>"));
    // 20261112 ZJH 再来一组 G3、切到别的工位再切回：相机路缓存清了，重钉时仍是 G1 的 CamB
    feedCamGroup(pEd, 230, 40, 300);                                       // 20261112 ZJH G3：CamA 230 / CamB 40，时刻 300
    pEd->openStation(QStringLiteral("S2"));                                // 20261112 ZJH 切走
    pump(150);                                                             // 20261112 ZJH 界面跟上
    expect(pEd->currentStation() == QStringLiteral("S2"), "switched to S2", pEd->currentStation());
    pEd->openStation(rig.strSt);                                           // 20261112 ZJH 切回
    pump(150);                                                             // 20261112 ZJH 界面跟上
    expect(pEd->currentStation() == rig.strSt, "switched back", pEd->currentStation());
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261112 ZJH 再选第 2 路
    pump(200);                                                             // 20261112 ZJH 界面跟上
    const quartz::abi::FramePtr pB2 = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamB"));   // 20261112 ZJH 切回之后第 2 路钉的帧
    expect(pB2 && camPixelOf(pB2) == 100 && pB2->nTsUs == 100, "after switching away and back route 2 is still G1's CamB (the picture its ROIs and samples were made on)",
           pB2 ? QString::number(camPixelOf(pB2)) + QLatin1Char('@') + QString::number(pB2->nTsUs) : QStringLiteral("<null>"));
    const quartz::abi::FramePtr pA2 = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamA"));   // 20261112 ZJH 切回之后第 1 路钉的帧
    expect(pA2 && camPixelOf(pA2) == 250, "route 1 is still G1's CamA", pA2 ? QString::number(camPixelOf(pA2)) : QStringLiteral("<null>"));
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 全过为 0
}
int scenarioCamGroupFb(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261112 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261112 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261112 ZJH 编辑器
    feedCamGroup(pEd, 250, 0, 100, false);                                 // 20261112 ZJH G1：只有 CamA（这一轮没有 CamB 的图）
    const quartz::ui::SetupImage si1 = pEd->setupImageFor(rig.strSt);      // 20261112 ZJH 第一路钉住 G1（里头没有 CamB）
    expect(si1.pFrame && si1.pFrame->nTsUs == 100 && si1.pFrame->vecPeers.empty(), "route 1 is pinned to a group that has no CamB");
    feedCamGroup(pEd, 240, 60, 200);                                       // 20261112 ZJH G2：CamA 240 / CamB 60（产线最新）
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261112 ZJH 选第 2 路的卡尺
    pump(200);                                                             // 20261112 ZJH 界面跟上
    const quartz::abi::FramePtr pB = pEd->setupFrameOfCamera(rig.strSt, QStringLiteral("CamB"));   // 20261112 ZJH 第 2 路钉的帧
    expect(pB && camPixelOf(pB) == 60 && pB->nTsUs == 200, "route 1's group has no CamB: route 2 falls back to the newest frame's CamB",
           pB ? QString::number(camPixelOf(pB)) + QLatin1Char('@') + QString::number(pB->nTsUs) : QStringLiteral("<null>"));
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 全过为 0
}

// ============================================================================
// 20261112 ZJH 场景 camlabel（评审 B5）：第一路「用最新一帧」多路一起存，整条跑回来时顶栏结论前接的那句是第一路那张的名字（相机 CamA），
//   不是最后一台相机（CamB）那张的名字
// ============================================================================
int scenarioCamLabel(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261112 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261112 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261112 ZJH 编辑器
    RouteRunLog& log = *rig.pLog;                                          // 20261112 ZJH 试跑记录
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261112 ZJH 产线来一组：CamA 250 / CamB 100
    QToolButton* pLatest = rig.pStrip->findChild<QToolButton*>(QStringLiteral("setupLatest"));   // 20261112 ZJH 「用最新一帧」
    expect(pLatest && pLatest->isEnabled(), "use latest frame is enabled once a frame came in");
    if (!pLatest) return 1;                                                // 20261112 ZJH 没有就测不下去
    pLatest->click();                                                      // 20261112 ZJH 第一路用最新一帧（两路一起存）
    expect(waitUntil([&] { return !log.lstHint.isEmpty(); }), "the run after pinning comes back", rig.pBar->hintText());
    const QString strHint = log.lstHint.isEmpty() ? QString() : log.lstHint.last();   // 20261112 ZJH 回来时顶栏的提示
    expect(strHint.contains(QStringLiteral("调机图换成「CamA ")), "the conclusion names the first route's picture (CamA)", strHint);
    expect(!strHint.contains(QStringLiteral("CamB ")), "and not the last camera route's picture", strHint);
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 全过为 0
}

// ============================================================================
// 20261112 ZJH 场景 camnopin（评审 B4）：重载后离线（没有最新帧）、第 2 路（相机路）没有资产、第一路有盘上的资产。
//   选中第 2 路及其下游卡尺：大图不显示 CamA 的图（摆空底图）、有提示；在图上画 ROI 被拒并提示；第 1 路零变化；
//   第 2 路「从文件打开」存了图之后恢复正常（大图是这一路的图、能画框）
// ============================================================================
int scenarioCamNoPin(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261112 ZJH 公共部件
    // 20261112 ZJH 第 1 路的 setupImage 指着一张资产（灰 250，64×48）；第 2 路什么都没记
    if (!setUpCamRouteRig(strRoot, &rig, [](qv::Solution& sol) {
            makeTwoCamFlow(sol, QString(), QStringLiteral("CamB"), [](qv::Flow& flow) {
                flow.nodes[0].params.set(QStringLiteral("setupImage"), QStringLiteral("assets/legacy/b4.png"));   // 20261112 ZJH 第 1 路的资产
            });
        })) return 1;                                                      // 20261112 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261112 ZJH 编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261112 ZJH 工具面板（「在图上画」从它发）
    expect(pWs != nullptr, "workspace found");
    if (!pWs) return 1;                                                    // 20261112 ZJH 没有就测不下去
    const QString strDir = quartz::foundation::Paths::recipes() + QStringLiteral("/assets/legacy");   // 20261112 ZJH 资产目录
    QDir().mkpath(strDir);                                                 // 20261112 ZJH 建目录
    writeGrayPng(strDir + QStringLiteral("/b4.png"), 64, 48, 250.0);       // 20261112 ZJH 第 1 路的资产
    pEd->reloadStationForNewSolution(rig.strSt);                           // 20261112 ZJH 重载（模拟重开软件、相机离线）：第 1 路按资产定、没有最新帧
    pump(200);                                                             // 20261112 ZJH 界面跟上
    // 20261112 ZJH 大图上此刻画着 CamA 那张（64×48、灰 250）吗
    const auto fnShowsCamA = [&]() {
        const HalconCpp::HImage img = rig.pView->shownImage();             // 20261112 ZJH 大图上那张
        return img.IsInitialized() && shownSizeOf(rig.pView) == QStringLiteral("64x48") && static_cast<int>(img.GetGrayval(0, 0)[0].D()) == 250;
    };
    // 20261112 ZJH ① 第 1 路的卡尺：大图是 CamA 的资产（零变化）
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺甲"));                   // 20261112 ZJH 选第 1 路的卡尺
    pump(200);                                                             // 20261112 ZJH 界面跟上
    expect(fnShowsCamA(), "route 1: the big image is CamA's stored asset", shownSizeOf(rig.pView));
    // 20261112 ZJH ② 第 2 路的卡尺：不显示 CamA 的图、有提示
    pEd->focusNode(rig.strSt, QStringLiteral("卡尺乙"));                   // 20261112 ZJH 选第 2 路的卡尺
    pump(200);                                                             // 20261112 ZJH 界面跟上
    expect(!fnShowsCamA(), "route 2 has no picture: the big image must not show CamA's picture", shownSizeOf(rig.pView));
    expect(rig.pBar->hintText().contains(QStringLiteral("这一路还没有图")), "the top bar says this route has no picture yet", rig.pBar->hintText());
    expect(rig.pStrip->setupChipText().contains(QStringLiteral("没有调机图")), "the chip says there is no setup image", rig.pStrip->setupChipText());
    // 20261112 ZJH ③ 在图上画 ROI：被拒、提示、没进画框态
    rig.pBar->setHint(QString(), false);                                   // 20261112 ZJH 先清掉顶栏的提示（核的是拒画那一下自己说的）
    emit pWs->roiRequested(QStringLiteral("卡尺乙"), QStringLiteral("measureRoi"));   // 20261112 ZJH 与点「在图上画」同一条路
    pump(200);                                                             // 20261112 ZJH 界面跟上
    expect(!rig.pView->roiDrawing(), "drawing a box on a route without a picture is refused");
    expect(rig.pBar->hintText().contains(QStringLiteral("这一路还没有图")), "the refusal says why", rig.pBar->hintText());
    expect(!fnShowsCamA(), "and the big image still does not show CamA's picture", shownSizeOf(rig.pView));
    // 20261112 ZJH ④ 第 2 路从文件打开存了图（灰 150，96×72）：恢复正常
    const QString strPng = strRoot + QStringLiteral("/open_b4.png");      // 20261112 ZJH 盘上一张图
    writeGrayPng(strPng, 96, 72, 150.0);                                   // 20261112 ZJH 灰 150
    pEd->setPickSetupImageFn([strPng](const QString&) { return strPng; });   // 20261112 ZJH 选文件框注入：交这一张
    QString strWhy;                                                        // 20261112 ZJH 失败原因
    expect(pEd->openSetupImageFile(&strWhy), "open file on route 2", strWhy);
    pump(400);                                                             // 20261112 ZJH 界面跟上（善后整条跑一遍）
    expect(shownSizeOf(rig.pView) == QStringLiteral("96x72"), "after a picture is stored the big image is route 2's picture", shownSizeOf(rig.pView));
    emit pWs->roiRequested(QStringLiteral("卡尺乙"), QStringLiteral("measureRoi"));   // 20261112 ZJH 再点「在图上画」
    pump(200);                                                             // 20261112 ZJH 进画框态
    expect(rig.pView->roiDrawing(), "box draw starts once route 2 has a picture", rig.pBar->hintText());
    emit rig.pStrip->roiCancel();                                          // 20261112 ZJH 收掉
    rig.pView->cancelRoiDraw();                                            // 20261112 ZJH 离屏保险：自己退出
    pump(200);                                                             // 20261112 ZJH 收尾
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 全过为 0
}

// ============================================================================
// 20261112 ZJH 场景 pinfail（评审 B7）：「用最新一帧」被挡（没有「改参数」权限）时，不许先开撤销宏再失败——失败后重做历史还在、撤销栈步数不变
// ============================================================================
int scenarioPinFail(const QString& strRoot) {
    CamRouteRig rig;                                                       // 20261112 ZJH 公共部件
    if (!setUpCamRouteRig(strRoot, &rig)) return 1;                        // 20261112 ZJH 没建成测不下去
    FlowEditController* pEd = rig.pEd;                                     // 20261112 ZJH 编辑器
    feedCamGroup(pEd, 250, 100, 100);                                      // 20261112 ZJH 产线来一组（两台相机：用最新一帧会开撤销宏）
    QString strWhy;                                                        // 20261112 ZJH 失败原因
    // 20261112 ZJH 造一个重做历史：写一个参数再撤销（栈位回到 idx0、栈里留着那一步可重做）
    const QUndoStack* pStack = pEd->draftModel().undoStack();              // 20261112 ZJH 草稿的撤销栈
    expect(pEd->setParamValue(QStringLiteral("图像源"), QStringLiteral("toGray"), false, &strWhy), "write a parameter", strWhy);
    pump(200);                                                             // 20261112 ZJH 善后跟上
    pEd->undoRedo(true);                                                   // 20261112 ZJH 撤销一步
    pump(300);                                                             // 20261112 ZJH 界面跟上
    const int nIdx0 = pStack->index();                                     // 20261112 ZJH 此刻栈位
    const int nCount0 = pStack->count();                                   // 20261112 ZJH 此刻总步数（含可重做的）
    expect(pStack->canRedo(), "premise: there is a redo history");
    // 20261112 ZJH 降成操作员（没有「改参数」权限）再点「用最新一帧」：被挡
    PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);   // 20261112 ZJH 操作员
    const bool bOk = pEd->pinLatestFrame(&strWhy);                         // 20261112 ZJH 用最新一帧
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261112 ZJH 放回工程师
    expect(!bOk && !strWhy.isEmpty(), "use latest frame is refused without the edit-params capability", strWhy);
    expect(pStack->index() == nIdx0 && pStack->count() == nCount0, "the undo stack is untouched by the refused action",
           QString::number(pStack->index()) + QLatin1Char('/') + QString::number(pStack->count()) + QStringLiteral(" vs ") + QString::number(nIdx0) + QLatin1Char('/') + QString::number(nCount0));
    expect(pStack->canRedo(), "and the redo history is still there (no macro was opened and rolled back over it)");
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 全过为 0
}

// ============================================================================
// 20261102 ZJH 钉图 P2（用户 11-02「卡尺没有像 visionpro 一样直接生效能看到抓到的边」「还是不对每次都要运行」）三个场景共用的东西
// ============================================================================
namespace {   // 20261102 ZJH 只在本文件用（场景函数在全局，这几个小帮手不外露）


// 20261102 ZJH 两张 200×200 的图写进 strDir：左边灰 30、右边灰 220，竖边在 p_01 第 100 列、p_02 第 140 列（卡尺单边找位一找一个准）
void writeEdgeImages(const QString& strDir) {
    QDir().mkpath(strDir);                                     // 20261102 ZJH 建目录
    const int arrEdge[2] = {100, 140};                         // 20261102 ZJH 两张图的竖边列
    // 20261102 ZJH 逐张造图落盘
    for (int i = 0; i < 2; ++i) {
        HalconCpp::HImage img;                                 // 20261102 ZJH 造图
        img.GenImageConst("byte", 200, 200);                   // 20261102 ZJH 全 0
        img = img.ScaleImage(0.0, 30.0);                       // 20261102 ZJH 全换成灰 30（暗区）
        HalconCpp::HRegion rgnBright;                          // 20261102 ZJH 右边的亮区
        rgnBright.GenRectangle1(0.0, static_cast<double>(arrEdge[i]), 199.0, 199.0);   // 20261102 ZJH 从竖边那一列到右边界
        img = img.PaintRegion(rgnBright, 220.0, "fill");       // 20261102 ZJH 亮区涂成灰 220
        img.WriteImage("png", 0, (strDir + QStringLiteral("/p_0%1.png").arg(i + 1)).toStdString().c_str());   // 20261102 ZJH 落盘
    }
}

// 20261102 ZJH 卡尺的量测框（rect2，phi 0 = 沿列方向量）
QVariantMap caliperRoi(double dCol, double dLen1) {
    // 20261102 ZJH 第 100 行、中心在 dCol 列、半长 dLen1、半宽 10
    return QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), dCol}, {QStringLiteral("phi"), 0.0},
                       {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), 10.0}};
}

// 20261102 ZJH 预览此刻的显示包里，某个节点有没有一条折线落在 [dColLo, dColHi] 列之间（卡尺的边标记是一条竖短线）
bool overlayHasEdge(const HalconView* pView, const QString& strNode, double dColLo, double dColHi) {
    const auto pPack = pView->displayPack();                  // 20261102 ZJH 此刻画的显示包
    if (!pPack) return false;                                 // 20261102 ZJH 没有显示包：没有边
    // 20261102 ZJH 逐个图元找
    for (const quartz::abi::OverlayItem& it : pPack->overlays) {
        if (it.strNode != strNode || it.kind != quartz::abi::OverlayKind::Polyline || it.pts.size() < 2) continue;   // 20261102 ZJH 不是这个节点的折线
        if (it.pts[0].x() >= dColLo && it.pts[0].x() <= dColHi) return true;   // 20261102 ZJH 端点列落在范围里（x 是列）
    }
    return false;   // 20261102 ZJH 没找到
}

// 20261102 ZJH 两份窗口内容有多少个像素不同（任一通道不同就算）；读不出 / 尺寸不同交回 -1
int windowDiffPixels(const HalconCpp::HImage& hoA, const HalconCpp::HImage& hoB) {
    try {                                                                  // 20261102 ZJH HALCON 调用可能抛
        if (!hoA.IsInitialized() || !hoB.IsInitialized()) return -1;      // 20261102 ZJH 有一份没读出来
        Hlong nWa = 0, nHa = 0, nWb = 0, nHb = 0;                          // 20261102 ZJH 两份的宽高
        hoA.GetImageSize(&nWa, &nHa);                                      // 20261102 ZJH 第一份
        hoB.GetImageSize(&nWb, &nHb);                                      // 20261102 ZJH 第二份
        if (nWa != nWb || nHa != nHb) return -1;                           // 20261102 ZJH 尺寸不同没法逐点比
        const HalconCpp::HImage hoDiff = hoA.AbsDiffImage(hoB, 1.0);       // 20261102 ZJH 逐点差的绝对值（各通道）
        HalconCpp::HRegion rgnAll;                                         // 20261102 ZJH 任一通道不同的点
        rgnAll.GenEmptyRegion();                                           // 20261102 ZJH 从空开始并
        const Hlong nCh = hoDiff.CountChannels()[0].L();                   // 20261102 ZJH 通道数
        // 20261102 ZJH 逐个通道把「差 ≥ 1」的点并进来
        for (Hlong i = 1; i <= nCh; ++i) rgnAll = rgnAll.Union2(hoDiff.AccessChannel(i).Threshold(1.0, 255.0));
        double dRow = 0.0, dCol = 0.0;                                     // 20261102 ZJH 重心（不用）
        return static_cast<int>(rgnAll.AreaCenter(&dRow, &dCol));          // 20261102 ZJH 面积 = 不同的像素数
    } catch (HalconCpp::HException&) {                                     // 20261102 ZJH 比不了
        return -1;                                                         // 20261102 ZJH 按读不出交回
    }
}

// 20261102 ZJH 两帧是不是同一张调机图：身份（相机名 / 帧号 / 时刻）相同——结果上屏的帧是请求帧的拷贝（像素换成图像源的输出），身份原样
bool sameFrameIdentity(const quartz::abi::FramePtr& pA, const quartz::abi::FramePtr& pB) {
    if (!pA || !pB) return false;   // 20261102 ZJH 有一边没有
    return pA->strCamera == pB->strCamera && pA->nFrameId == pB->nFrameId && pA->nTsUs == pB->nTsUs;   // 20261102 ZJH 三样都一样
}

// 20261102 ZJH 一次试跑结果里记下来的几样（按回来的先后）
struct PinRun {
    QString strRanOnly;   // 20261102 ZJH 实际只跑了哪一个（空 = 不是单跑）
    QString strSource;    // 20261102 ZJH 来源文件名
    QStringList lstRan;   // 20261102 ZJH 报告里有哪些节点
    double dEdgeCol = std::nan("");   // 20261102 ZJH 卡尺这一轮抓到的边列（没量到 / 没跑是 NaN）
};

// 20261102 ZJH 图像源（文件夹）→ 卡尺（单边找位）的夹具；bSlow 真 = 图像源后面再并一串两个模板算子（慢节点，模拟耗时先给 0）
ToolUiRig* pinLiveRig(const QString& strRoot, const QString& strDir, const QVariantMap& roiCal, bool bSlow) {
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（_Exit 收尾）
    const bool bOk = pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261102 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261102 ZJH 清空
        flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper"));   // 20261102 ZJH 两个节点
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261102 ZJH 图片文件夹（钉住第一张）
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strDir);                  // 20261102 ZJH 指着目录
        flow.nodes[1].params.set(QStringLiteral("mode"), QStringLiteral("pos"));        // 20261102 ZJH 单边找位
        flow.nodes[1].params.set(QStringLiteral("measureRoi"), roiCal);                 // 20261102 ZJH 量测框
        flow.nodes[1].params.set(QStringLiteral("threshold"), 20.0);                    // 20261102 ZJH 边幅值阈值（边幅值约 190）
        flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")};   // 20261102 ZJH 图像源 → 卡尺
        // 20261102 ZJH 慢节点：图像源 → 慢1 → 慢2（模板算子按 delayMs 睡，忙态用例靠它把一轮拖过 300 ms 的去抖）
        if (bSlow) {
            flow.nodes << mk(QStringLiteral("慢1"), QStringLiteral("Template")) << mk(QStringLiteral("慢2"), QStringLiteral("Template"));   // 20261102 ZJH 两个模板算子
            flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("慢1")} << qv::FlowEdge{QStringLiteral("慢1"), QStringLiteral("慢2")};   // 20261102 ZJH 串起来
        }
    });
    expect(bOk, "pin P2 rig set up");   // 20261102 ZJH 夹具建好了
    return pRig;                        // 20261102 ZJH 交回
}

// 20261102 ZJH 把预览条摆成可见窗口（大图要露面：自动重算只在调机画面露着时跑；内存窗口要控件铺开才开得出来）
PreviewStrip* showPinStrip(FlowEditController* pEd) {
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261102 ZJH 预览条
    if (!pStrip) return nullptr;                                        // 20261102 ZJH 没有就测不下去
    pStrip->setParent(nullptr);   // 20261102 ZJH 摘出来单独露面（同 drawtrial）
    pStrip->resize(1100, 760);    // 20261102 ZJH 给个像样的尺寸
    pStrip->show();               // 20261102 ZJH 露面
    pump(150);                    // 20261102 ZJH 摆好
    return pStrip;                // 20261102 ZJH 交回
}

// 20261102 ZJH 接上执行器的完成信号：每一轮结果按先后记进 pRuns（编辑器先连的、先收到）
void recordPinRuns(FlowEditController* pEd, LocalFlowRunner* pRunner, QVector<PinRun>* pRuns) {
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [pRuns](const quartz::ui::LocalRunResult& r) {
        PinRun run;                                                            // 20261102 ZJH 这一轮
        run.strRanOnly = r.strRanOnly;                                         // 20261102 ZJH 只跑了哪一个
        run.strSource = QFileInfo(r.strSourceFile).fileName();                 // 20261102 ZJH 来源文件名
        for (const qv::NodeReport& nr : r.report.nodes) run.lstRan << nr.strName;   // 20261102 ZJH 报告里的节点
        const QVariantList lst = r.scalars.value(QStringLiteral("卡尺.edge1Col"));  // 20261102 ZJH 卡尺抓到的边列
        if (!lst.isEmpty()) run.dEdgeCol = lst.first().toDouble();             // 20261102 ZJH 有就记下（没量到是 NaN）
        pRuns->push_back(run);                                                 // 20261102 ZJH 记下
    });
}

// 20261102 ZJH 等试跑回来到第 nWant 次（最多 20 s）；回来之后再推一会，让编辑器的收尾（补跑、上屏）跟上
bool waitPinRuns(const QVector<PinRun>& vecRuns, int nWant) {
    for (int i = 0; i < 400 && static_cast<int>(vecRuns.size()) < nWant; ++i) pump(50);   // 20261102 ZJH 推事件循环
    pump(150);                                                          // 20261102 ZJH 收尾跟上
    return static_cast<int>(vecRuns.size()) >= nWant;                   // 20261102 ZJH 到了没有
}

}   // namespace（20261102 ZJH 钉图 P2 小帮手到此）

// ============================================================================
// 20261102 ZJH 钉图 P2 场景 pinlive：改了就在调机图上当场重算，不点「试跑一帧」
//   图像源（图片文件夹两张：竖边在第 100 / 140 列）→ 卡尺（单边找位；框起先放在暗区，量不到边）
//   ⓪ 进工位不点任何按钮：整条自动跑一遍；选中已有结果的卡尺不重跑
//   ① 卡尺「在图上画」拖出一个横穿竖边的框（照现有场景手发 roiDrawn）→ 自动重算回来：叠加里有卡尺的边线，手柄仍挂着、框没被挪、
//      底图没换、窗口里手柄的线还在（内存窗口读回），调机图来源没变；点「完成」后边线留着
//   ② 不点试跑，改卡尺阈值（255 量不到 / 20 又量到）→ 自动单跑（快路径），结果跟着变，红字说哪个工具什么原因；图不变
//   ③ 系统设置「改参自动运行」关 → 改参数不自动跑
// ============================================================================
int scenarioPinLive(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261102 ZJH 图片文件夹
    writeEdgeImages(strDir);                                    // 20261102 ZJH 两张带竖边的图
    const QString kCal = QStringLiteral("卡尺");                // 20261102 ZJH 节点名
    HalconView::setBufferWindowForTest(true);                   // 20261102 ZJH 离屏开内存窗口：手柄挂得上（大图露面之前设）
    ToolUiRig* pRig = pinLiveRig(strRoot, strDir, caliperRoi(30.0, 20.0), false);   // 20261102 ZJH 框在暗区（第 10~50 列）：量不到边
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261102 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261102 ZJH 顶栏（提示）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261102 ZJH 本地试跑的执行器
    QVector<PinRun> vecRuns;                                               // 20261102 ZJH 每轮结果
    if (pRunner) recordPinRuns(pEd, pRunner, &vecRuns);                    // 20261102 ZJH 接上（露面之前就接：收着时跑没跑也要看得到）
    // 20261102 ZJH 钉图 P3（真界面走查：程序起来停在产线画面、工位那时就载入了，切进调机一片空）：调机画面收着过了去抖——进工位那一次不跑
    if (auto* pHidden = qobject_cast<PreviewStrip*>(pEd->previewWidget())) pHidden->setParent(nullptr);   // 20261102 ZJH 摘出来先不露面（= 产线画面里调机画面收着；夹具只推了 50 ms，去抖还没到点）
    pump(700);                                                             // 20261102 ZJH 过 300 ms 去抖
    expect(vecRuns.isEmpty(), "while the setup view is hidden nothing runs", QString::number(vecRuns.size()));
    PreviewStrip* pStrip = showPinStrip(pEd);                              // 20261102 ZJH 大图露面（= 切进调机）
    expect(pBar && pRunner && pStrip, "tool bar, runner and preview strip found");
    if (!pBar || !pRunner || !pStrip) return 1;                            // 20261102 ZJH 缺一样就测不下去
    HalconView* pView = pStrip->view();                                    // 20261102 ZJH 大图
    QString strWhy;                                                        // 20261102 ZJH 写参数失败的原因
    // 20261102 ZJH ⓪ 进工位、调机画面露出来：不点任何按钮，整条自动跑一遍（框在暗区：量不到边）
    expect(waitPinRuns(vecRuns, 1), "showing the setup view runs the whole flow by itself", pBar->hintText());
    // 20261102 ZJH 收起再露出（切去系统设置再回来）：结果都是这一轮的，不白跑
    pStrip->hide();                                                        // 20261102 ZJH 收起
    pump(100);                                                             // 20261102 ZJH 摆好
    pStrip->show();                                                        // 20261102 ZJH 再露出
    pump(700);                                                             // 20261102 ZJH 过去抖
    expect(vecRuns.size() == 1, "showing the view again with fresh results does not rerun", QString::number(vecRuns.size()));
    expect(vecRuns.value(0).strRanOnly.isEmpty() && vecRuns.value(0).lstRan.contains(kCal), "the entry run is a whole run",
           vecRuns.value(0).lstRan.join(QLatin1Char(',')));
    expect(std::isnan(vecRuns.value(0).dEdgeCol), "the box starts in the dark half: no edge", QString::number(vecRuns.value(0).dEdgeCol));
    expect(pStrip->setupChipText().contains(QStringLiteral("p_01.png")), "the setup image is the folder's first picture", pStrip->setupChipText());
    // 20261102 ZJH 钉图 P3（真界面走查：单跑那句长、整条那句短，左栏跟着宽窄跳，大图在手底下挪）：工具流程区的理想 / 最小宽度不随底部那句的长短变
    ToolFlowView* pFlow = pEd->toolFlowView();                                            // 20261102 ZJH 工具流程区
    QWidget* pFoot = pFlow ? pFlow->findChild<QWidget*>(QStringLiteral("tfRunFooter")) : nullptr;   // 20261102 ZJH 底部那句
    QWidget* pZoomBar = pFoot ? pFoot->parentWidget() : nullptr;                           // 20261102 ZJH 它所在的缩放条（左栏宽度由它的理想 / 最小宽度撑）
    expect(pZoomBar && pZoomBar->layout(), "the run footer and its bar are found");
    if (pZoomBar && pZoomBar->layout()) {
        // 20261102 ZJH 量缩放条的理想 / 最小宽度（先让布局作废：控件收着时改字不通知布局，缓存会骗人）
        auto fnWidths = [pZoomBar] {
            pZoomBar->layout()->invalidate();                                                       // 20261102 ZJH 作废缓存
            return QPair<int, int>(pZoomBar->sizeHint().width(), pZoomBar->minimumSizeHint().width());   // 20261102 ZJH 理想、最小
        };
        pFlow->setRunFooter(QStringLiteral("NG"), QColor(Qt::red));                       // 20261102 ZJH 短的
        const QPair<int, int> short2 = fnWidths();                                         // 20261102 ZJH 短句时
        pFlow->setRunFooter(QString(80, QChar(0x8DD1)), QColor(Qt::red));                  // 20261102 ZJH 很长的一句（80 个字）
        const QPair<int, int> long2 = fnWidths();                                          // 20261102 ZJH 长句时
        expect(long2 == short2, "the run footer's length does not change the tool flow's width",
               QStringLiteral("hint %1→%2 / min %3→%4").arg(short2.first).arg(long2.first).arg(short2.second).arg(long2.second));
        expect(pFlow->runFooterText() == QString(80, QChar(0x8DD1)), "the full footer text is still kept (hover)", pFlow->runFooterText().left(10));
    }
    // 20261102 ZJH 选中卡尺：这一轮已经有它的结果，不重跑
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                        // 20261102 ZJH 选中
    pump(700);                                                             // 20261102 ZJH 等过去抖
    expect(vecRuns.size() == 1, "selecting a tool that already has a result does not rerun", QString::number(vecRuns.size()));
    // 20261102 ZJH ① 「在图上画」：拖出一个横穿第 100 列竖边的框（第 60~160 列）
    emit pStrip->roiToolClicked(QStringLiteral("measureRoi"));            // 20261102 ZJH 与点框选条同一条路
    pump(100);                                                             // 20261102 ZJH 进画框态
    expect(pView->roiDrawing(), "drawing a new box", pBar->hintText());
    const QVariantMap roiDrawn = caliperRoi(110.0, 50.0);                  // 20261102 ZJH 拖出来的框
    emit pView->roiDrawn(roiDrawn);                                        // 20261102 ZJH 松手（离屏手发）
    pump(30);                                                              // 20261102 ZJH 写进参数、挂手柄
    if (pView->roiDrawing()) pView->cancelRoiDraw();                       // 20261102 ZJH 信号是手发的：真松手时视图自己退出画框态，这里替它退
    pump(30);                                                              // 20261102 ZJH 摆好
    expect(pView->roiEditing(), "after the box is drawn the handles are attached");
    QVariantMap roiBefore;                                                 // 20261102 ZJH 结果回来之前手柄框着哪里
    expect(pView->currentRoi(&roiBefore), "the handles can be read");
    const quartz::abi::FramePtr pBase = pView->currentFrame();             // 20261102 ZJH 结果回来之前的底图
    const HalconCpp::HImage hoNoResult = pView->dumpWindowForTest();       // 20261102 ZJH 结果回来之前窗口的样子（有手柄、没有边线）
    expect(waitPinRuns(vecRuns, 2), "drawing the box recomputes on the setup image without clicking trial", pBar->hintText());
    expect(vecRuns.value(1).dEdgeCol > 95.0 && vecRuns.value(1).dEdgeCol < 105.0, "the recompute finds the edge at column 100", QString::number(vecRuns.value(1).dEdgeCol));
    expect(overlayHasEdge(pView, kCal, 95.0, 105.0), "the caliper's edge line is on the image while the handles are still attached");
    expect(pView->roiEditing(), "the handles are still attached after the result came back");
    QVariantMap roiAfter;                                                  // 20261102 ZJH 结果回来之后手柄框着哪里
    expect(pView->currentRoi(&roiAfter) && std::abs(roiAfter.value(QStringLiteral("col")).toDouble() - roiBefore.value(QStringLiteral("col")).toDouble()) < 1e-6
               && std::abs(roiAfter.value(QStringLiteral("len1")).toDouble() - roiBefore.value(QStringLiteral("len1")).toDouble()) < 1e-6,
           "the box under the handles did not move", QString::number(roiAfter.value(QStringLiteral("col")).toDouble()));
    expect(pView->currentFrame() == pBase, "the image under the handles was not swapped");
    const HalconCpp::HImage hoWithResult = pView->dumpWindowForTest();     // 20261102 ZJH 结果回来之后窗口的样子（手柄 + 边线）
    expect(windowDiffPixels(hoNoResult, hoWithResult) > 0, "the window shows something new once the result is in (the edge line)",
           QString::number(windowDiffPixels(hoNoResult, hoWithResult)));
    expect(pStrip->setupChipText().contains(QStringLiteral("p_01.png")) && vecRuns.value(1).strSource == QStringLiteral("p_01.png"),
           "the setup image did not change", pStrip->setupChipText() + QStringLiteral(" / ") + vecRuns.value(1).strSource);
    // 20261102 ZJH 点「完成」：手柄收起，边线留着（结果就是这张图上的）
    emit pStrip->roiAccept();                                              // 20261102 ZJH 与点「完成」同一条路
    pump(200);                                                             // 20261102 ZJH 收尾
    expect(!pView->roiEditing() && !pView->roiDrawing(), "the box session is over");
    expect(overlayHasEdge(pView, kCal, 95.0, 105.0), "after finishing the box the edge line stays");
    // 20261102 ZJH 窗口内容：收起手柄之后与「结果回来、手柄挂着」那一刻不同——差的就是手柄那几条线：结果上屏那次重画没把手柄抹掉
    const HalconCpp::HImage hoAfterFinish = pView->dumpWindowForTest();    // 20261102 ZJH 收起手柄之后（只有边线）
    const int nHandlePx = windowDiffPixels(hoWithResult, hoAfterFinish);   // 20261102 ZJH 手柄那几条线占的像素
    expect(nHandlePx > 20, "redrawing the result kept the handles drawn in the window", QString::number(nHandlePx));
    // 20261102 ZJH ② 不点试跑，改阈值到 255（边幅值约 190）：自动单跑，量不到边，红字点名卡尺
    const int nBefore2 = static_cast<int>(vecRuns.size());                                   // 20261102 ZJH 之前回来几次
    expect(pEd->setParamValue(kCal, QStringLiteral("threshold"), 255.0, &strWhy), "raise the caliper threshold", strWhy);
    expect(waitPinRuns(vecRuns, nBefore2 + 1), "changing a parameter recomputes by itself", pBar->hintText());
    expect(vecRuns.value(nBefore2).strRanOnly == kCal, "the recompute runs only the caliper (fast path on the pinned image)", vecRuns.value(nBefore2).strRanOnly);
    expect(std::isnan(vecRuns.value(nBefore2).dEdgeCol), "with threshold 255 no edge is found", QString::number(vecRuns.value(nBefore2).dEdgeCol));
    expect(!overlayHasEdge(pView, kCal, 0.0, 200.0), "the edge line is gone from the image");
    expect(pBar->hintIsError() && pBar->hintText().contains(kCal) && pBar->hintText().contains(QStringLiteral("量不到边")),
           "the quiet recompute says in red which tool and why", pBar->hintText());
    expect(vecRuns.value(nBefore2).strSource == QStringLiteral("p_01.png") && sameFrameIdentity(pView->currentFrame(), pBase), "still the same setup image", vecRuns.value(nBefore2).strSource);
    // 20261102 ZJH 改回 20：又量到边，红字撤掉，也不留「运行到 / 只运行」那句忙态提示
    expect(pEd->setParamValue(kCal, QStringLiteral("threshold"), 20.0, &strWhy), "lower the caliper threshold again", strWhy);
    expect(waitPinRuns(vecRuns, nBefore2 + 2), "the second change recomputes too", pBar->hintText());
    expect(vecRuns.value(nBefore2 + 1).strRanOnly == kCal && vecRuns.value(nBefore2 + 1).dEdgeCol > 95.0, "the edge is found again on the fast path",
           QString::number(vecRuns.value(nBefore2 + 1).dEdgeCol));
    expect(overlayHasEdge(pView, kCal, 95.0, 105.0), "the edge line is back on the image");
    expect(!pBar->hintIsError() && !pBar->hintText().contains(QStringLiteral("只运行")) && !pBar->hintText().contains(QStringLiteral("运行到")),
           "a quick quiet recompute leaves no busy or red hint behind", pBar->hintText());
    // 20261102 ZJH ②b 钉图 P3（撤销也是「改了」）：撤销上一步（阈值回到 255）→ 不点试跑自动重算，量不到边；重做（回到 20）→ 又量到。
    // 只有卡尺的结果旧了：单跑它（快路径）
    const int nBeforeU = static_cast<int>(vecRuns.size());                 // 20261102 ZJH 之前回来几次
    pEd->undoRedo(true);                                                   // 20261102 ZJH 撤销（与 Ctrl+Z 同一条路）
    // 20261102 ZJH 钉图 P3（真界面走查：改的是阈值，底栏却说「已撤销：粘贴参数到「卡尺」」）：单键改参的撤销说法是「改「工具」的 参数名」
    expect(pBar->hintText().contains(QStringLiteral("改「卡尺」")) && !pBar->hintText().contains(QStringLiteral("粘贴")),
           "the undo text says which parameter of which tool was changed, not 'paste'", pBar->hintText());
    expect(waitPinRuns(vecRuns, nBeforeU + 1), "undoing a parameter change recomputes by itself", pBar->hintText());
    expect(vecRuns.value(nBeforeU).strRanOnly == kCal, "after undo only the stale caliper is rerun", vecRuns.value(nBeforeU).strRanOnly);
    expect(std::isnan(vecRuns.value(nBeforeU).dEdgeCol), "after undo the result is the old value's (255: no edge)", QString::number(vecRuns.value(nBeforeU).dEdgeCol));
    expect(!overlayHasEdge(pView, kCal, 0.0, 200.0), "after undo the edge line is gone again");
    pEd->undoRedo(false);                                                  // 20261102 ZJH 重做
    expect(waitPinRuns(vecRuns, nBeforeU + 2), "redoing recomputes by itself too", pBar->hintText());
    expect(vecRuns.value(nBeforeU + 1).dEdgeCol > 95.0 && vecRuns.value(nBeforeU + 1).dEdgeCol < 105.0, "after redo the edge is found again",
           QString::number(vecRuns.value(nBeforeU + 1).dEdgeCol));
    expect(overlayHasEdge(pView, kCal, 95.0, 105.0), "after redo the edge line is back");
    pump(700);                                                             // 20261102 ZJH 等过去抖：结果都新了，不再多跑
    expect(static_cast<int>(vecRuns.size()) == nBeforeU + 2, "nothing more runs once every result is fresh", QString::number(vecRuns.size() - nBeforeU));
    // 20261102 ZJH ③ 钉图 P4a（用户 11-02「开关保持开，调机画面放个可见开关」）：顶栏「试跑一帧」旁的「改了就跑」——
    // 露着、按下（设置开着）；点它关掉：设置跟着关、改参数不跑；再点开：设置开、关着时改的那一下补跑（按最新参数）
    auto* pAuto = pBar->findChild<QPushButton*>(QStringLiteral("tbAutoRun"));   // 20261102 ZJH 开关
    expect(pAuto && !pAuto->isHidden() && pAuto->isCheckable() && pAuto->isChecked(), "the toolbar shows an 'auto run' switch that is on");
    if (!pAuto) return 1;                                                  // 20261102 ZJH 没有就测不下去
    pAuto->click();                                                        // 20261102 ZJH 与用户点同一条路：关
    pump(50);                                                              // 20261102 ZJH 写设置
    expect(!AppSettings::autoRunOnChange() && !pAuto->isChecked(), "clicking it turns the setting off");
    const int nBefore3 = static_cast<int>(vecRuns.size());                                   // 20261102 ZJH 之前回来几次
    expect(pEd->setParamValue(kCal, QStringLiteral("threshold"), 255.0, &strWhy), "change the threshold with auto run off", strWhy);
    pump(900);                                                             // 20261102 ZJH 等过去抖
    expect(vecRuns.size() == nBefore3 && !pRunner->busy(), "with auto run off a change does not run", QString::number(vecRuns.size() - nBefore3));
    pAuto->click();                                                        // 20261102 ZJH 再点：开
    expect(AppSettings::autoRunOnChange() && pAuto->isChecked(), "clicking again turns the setting on");
    expect(waitPinRuns(vecRuns, nBefore3 + 1), "turning it on catches up the change made while it was off", QString::number(vecRuns.size() - nBefore3));
    expect(std::isnan(vecRuns.value(nBefore3).dEdgeCol), "the catch-up run used the value set while off (255: no edge)", QString::number(vecRuns.value(nBefore3).dEdgeCol));
    // 20261102 ZJH 系统设置那边关了（同一个设置）：编辑器再露面时开关跟上
    AppSettings::setAutoRunOnChange(false);                                // 20261102 ZJH 别处改了
    pStrip->hide();                                                        // 20261102 ZJH 切去系统设置
    pump(50);                                                              // 20261102 ZJH 摆好
    pStrip->show();                                                        // 20261102 ZJH 回来
    pump(100);                                                             // 20261102 ZJH 摆好
    expect(!pAuto->isChecked(), "the switch follows the system setting when the editor shows again");
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261102 ZJH 钉图 P2 场景 pinbusy：忙时合并，不丢最后一次
//   图像源（文件夹）→ 卡尺；图像源 → 慢1 → 慢2（模板算子，各睡 1 s：整条一轮约 2 s）
//   ① 手点试跑（整条、慢）跑着时连改两次卡尺阈值 → 跑完只补跑一次（单跑卡尺），结果是最后一次的参数（中间那次没跑）
//   ② 手点试跑跑着时再点一次 → 顶栏说「跑完接着跑」，跑完补跑一次整条；不多跑
// ============================================================================
int scenarioPinBusy(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261102 ZJH 图片文件夹
    writeEdgeImages(strDir);                                    // 20261102 ZJH 两张带竖边的图
    const QString kCal = QStringLiteral("卡尺");                // 20261102 ZJH 节点名
    ToolUiRig* pRig = pinLiveRig(strRoot, strDir, caliperRoi(110.0, 50.0), true);   // 20261102 ZJH 框横穿竖边；带慢节点
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261102 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261102 ZJH 顶栏（提示、试跑一帧）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261102 ZJH 本地试跑的执行器
    PreviewStrip* pStrip = showPinStrip(pEd);                              // 20261102 ZJH 大图露面
    expect(pBar && pRunner && pStrip, "tool bar, runner and preview strip found");
    if (!pBar || !pRunner || !pStrip) return 1;                            // 20261102 ZJH 缺一样就测不下去
    QVector<PinRun> vecRuns;                                               // 20261102 ZJH 每轮结果
    recordPinRuns(pEd, pRunner, &vecRuns);                                 // 20261102 ZJH 接上
    QString strWhy;                                                        // 20261102 ZJH 写参数失败的原因
    QStringList lstFix;                                                    // 20261102 ZJH 钳位说明（不用）
    // 20261102 ZJH 进工位的整条自动跑先回来（慢节点还是 0 ms）
    expect(waitPinRuns(vecRuns, 1), "the entry run comes back", pBar->hintText());
    // 20261102 ZJH 两个慢节点各睡 1 s：直写方案（不经编辑器，不触发重算）
    for (const char* szSlow : {"慢1", "慢2"}) {
        expect(pRig->sol.setParam(QString::fromLatin1(kSt), QString::fromUtf8(szSlow), QStringLiteral("delayMs"), 1000, pRig->registry, &strWhy, &lstFix),
               "slow node sleeps 1 s", strWhy);
    }
    // 20261102 ZJH ① 手点试跑（整条约 2 s），跑着时连改两次阈值（100 量得到、255 量不到）
    const int nBefore1 = static_cast<int>(vecRuns.size());                                   // 20261102 ZJH 之前回来几次
    emit pBar->trialRunClicked();                                          // 20261102 ZJH 与用户点顶栏同一条路
    expect(pRunner->busy(), "the slow trial run is running");
    expect(pEd->setParamValue(kCal, QStringLiteral("threshold"), 100.0, &strWhy), "first change while busy", strWhy);
    pump(400);                                                             // 20261102 ZJH 去抖到点时执行器还忙
    expect(pEd->setParamValue(kCal, QStringLiteral("threshold"), 255.0, &strWhy), "second change while busy", strWhy);
    pump(400);                                                             // 20261102 ZJH 又到点，还忙
    expect(pRunner->busy() && vecRuns.size() == nBefore1, "both changes came while the slow run was still going", QString::number(vecRuns.size() - nBefore1));
    expect(waitPinRuns(vecRuns, nBefore1 + 2), "after the slow run one catch-up run follows", QString::number(vecRuns.size() - nBefore1));
    pump(1500);                                                            // 20261102 ZJH 多等一会：只补一次
    expect(vecRuns.size() == nBefore1 + 2, "exactly one catch-up run, not one per change", QString::number(vecRuns.size() - nBefore1));
    expect(vecRuns.value(nBefore1 + 1).strRanOnly == kCal, "the catch-up run is the caliper alone (fast path)", vecRuns.value(nBefore1 + 1).strRanOnly);
    expect(std::isnan(vecRuns.value(nBefore1 + 1).dEdgeCol), "the catch-up run used the last value (255: no edge)", QString::number(vecRuns.value(nBefore1 + 1).dEdgeCol));
    // 20261102 ZJH ② 手点试跑跑着时再点一次：说「跑完接着跑」，跑完补跑一次整条
    const int nBefore2 = static_cast<int>(vecRuns.size());                                   // 20261102 ZJH 之前回来几次
    emit pBar->trialRunClicked();                                          // 20261102 ZJH 第一次：派工
    expect(pRunner->busy(), "the trial run is running again");
    emit pBar->trialRunClicked();                                          // 20261102 ZJH 第二次：执行器忙
    expect(pBar->hintText().contains(QStringLiteral("跑完接着跑")), "a click while busy says it runs once this one is done", pBar->hintText());
    expect(waitPinRuns(vecRuns, nBefore2 + 2), "the click while busy is not swallowed", QString::number(vecRuns.size() - nBefore2));
    pump(1500);                                                            // 20261102 ZJH 多等一会：不多跑
    expect(vecRuns.size() == nBefore2 + 2, "exactly the two clicked runs", QString::number(vecRuns.size() - nBefore2));
    expect(vecRuns.value(nBefore2 + 1).strRanOnly.isEmpty() && vecRuns.value(nBefore2 + 1).lstRan.contains(QStringLiteral("慢2")),
           "the replayed click is a whole run", vecRuns.value(nBefore2 + 1).lstRan.join(QLatin1Char(',')));
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261102 ZJH 钉图 P4b 场景 pinprofile：幅值曲线搬回调机画面（用户 11-02「我的曲线图你怎么搞没了」）
//   图像源（文件夹）→ 卡尺（框横穿竖边；方案里没勾「输出幅值曲线」）
//   ① 选中卡尺：大图正下方露出曲线（有剖面、有边候选、阈值线 = 方案阈值 20）；方案里的 outputProfile 没被写
//   20261103 ZJH 卡尺换成照 DEMO 的波形图（CaliperWaveChart）：阈值档照样拖阈值线写阈值，老的幅值曲线对卡尺收着
//   ② 拖阈值线松手到 255（手发 thresholdChanged）：写进方案、自动重算量不到边、曲线还在（量不到边时剖面照出）且线跟到 255；撤销回 20 又量到
//   ③ 选中图像源（不出曲线）：曲线收起；再选中卡尺：曲线回来，不重跑
// ============================================================================
int scenarioPinProfile(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261102 ZJH 图片文件夹
    writeEdgeImages(strDir);                                    // 20261102 ZJH 两张带竖边的图
    const QString kCal = QStringLiteral("卡尺");                // 20261102 ZJH 节点名
    ToolUiRig* pRig = pinLiveRig(strRoot, strDir, caliperRoi(110.0, 50.0), false);   // 20261102 ZJH 框横穿第 100 列竖边
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261102 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261102 ZJH 顶栏（提示）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261102 ZJH 本地试跑的执行器
    QVector<PinRun> vecRuns;                                               // 20261102 ZJH 每轮结果
    if (pRunner) recordPinRuns(pEd, pRunner, &vecRuns);                    // 20261102 ZJH 露面之前就接上
    PreviewStrip* pStrip = showPinStrip(pEd);                              // 20261102 ZJH 大图露面
    expect(pBar && pRunner && pStrip, "tool bar, runner and preview strip found");
    if (!pBar || !pRunner || !pStrip) return 1;                            // 20261102 ZJH 缺一样就测不下去
    CaliperWaveChart* pChart = pStrip->waveChart();                        // 20261103 ZJH 大图下面那张卡尺波形图
    expect(pChart != nullptr, "the preview strip has a caliper waveform chart");
    if (!pChart) return 1;                                                 // 20261102 ZJH 没有就测不下去
    QString strWhy;                                                        // 20261102 ZJH 失败原因（不用）
    expect(waitPinRuns(vecRuns, 1), "the entry run comes back", pBar->hintText());
    // 20261102 ZJH ① 选中卡尺：曲线露出来
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                        // 20261102 ZJH 选中
    pump(700);                                                             // 20261102 ZJH 过去抖（有结果就不跑）
    expect(!pChart->isHidden() && pChart->sampleCount() > 10 && pChart->peakCount() >= 1,
           "selecting the caliper shows its waveform and peaks under the image",
           QStringLiteral("%1 / %2").arg(pChart->sampleCount()).arg(pChart->peakCount()));
    expect(pStrip->profileChart()->isHidden(), "the old profile chart stays hidden for the caliper");   // 20261103 ZJH 同一位置只露一张
    expect(std::abs(pChart->gate() - 20.0) < 1e-9, "the threshold line sits at the tool's threshold", QString::number(pChart->gate()));
    expect(pRig->liveParam(kCal, QStringLiteral("outputProfile")) != QStringLiteral("true"), "the solution's 'output profile' switch is not written",
           pRig->liveParam(kCal, QStringLiteral("outputProfile")));
    // 20261102 ZJH ② 拖阈值线松手到 255：写进方案、自动重算、曲线跟着
    const int nBefore2 = static_cast<int>(vecRuns.size());                 // 20261102 ZJH 之前回来几次
    emit pChart->thresholdChanged(255.0);                                  // 20261102 ZJH 与拖红线松手同一条路
    pump(30);                                                              // 20261102 ZJH 写参数
    expect(pRig->liveParam(kCal, QStringLiteral("threshold")) == QStringLiteral("255"), "dragging the line writes the threshold",
           pRig->liveParam(kCal, QStringLiteral("threshold")));
    expect(waitPinRuns(vecRuns, nBefore2 + 1), "the drag recomputes by itself", pBar->hintText());
    expect(std::isnan(vecRuns.value(nBefore2).dEdgeCol), "with threshold 255 no edge is found", QString::number(vecRuns.value(nBefore2).dEdgeCol));
    expect(!pChart->isHidden() && pChart->sampleCount() > 10 && std::abs(pChart->gate() - 255.0) < 1e-9,
           "the chart stays (the profile is there even without an edge) with the line at 255", QString::number(pChart->gate()));
    pEd->undoRedo(true);                                                   // 20261102 ZJH 撤销那一下拖
    expect(waitPinRuns(vecRuns, nBefore2 + 2), "undoing the drag recomputes by itself", pBar->hintText());
    expect(vecRuns.value(nBefore2 + 1).dEdgeCol > 95.0 && vecRuns.value(nBefore2 + 1).dEdgeCol < 105.0, "after undo the edge is found again",
           QString::number(vecRuns.value(nBefore2 + 1).dEdgeCol));
    expect(std::abs(pChart->gate() - 20.0) < 1e-9, "the chart's line is back at 20", QString::number(pChart->gate()));
    // 20261102 ZJH ③ 选中图像源（不出曲线）：收起；回到卡尺：回来，不重跑
    const int nBefore3 = static_cast<int>(vecRuns.size());                 // 20261102 ZJH 之前回来几次
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));    // 20261102 ZJH 选中图像源
    pump(700);                                                             // 20261102 ZJH 过去抖
    expect(pChart->isHidden(), "selecting a tool without a profile hides the chart");
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                        // 20261102 ZJH 回到卡尺
    pump(700);                                                             // 20261102 ZJH 过去抖
    expect(!pChart->isHidden() && pChart->sampleCount() > 10, "back on the caliper the chart is back", QString::number(pChart->sampleCount()));
    expect(static_cast<int>(vecRuns.size()) == nBefore3, "switching tools back and forth does not rerun", QString::number(vecRuns.size() - nBefore3));
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261103 ZJH 场景 wavelock（用户 11-03 照 DEMO：波形上单击一个峰 = 锁定那条边）：
//   图像源（文件夹）→ 卡尺（框横穿第 100 列竖边；单边找位）
//   ① 换成「自动」找边：大图下面露出照 DEMO 的波形图（有区域图、能单击、边上有峰）
//   ② 单击边上那个峰：取边改「指定位置」、锁定位置 ≈ 39.5（框起点 60 列起算）、极性 +1、尺度 / 对比度 / 信噪比门槛写上；一步撤销回去
//   ③ 单击没有峰的地方：不写参数，顶栏说单击峰
// ============================================================================
int scenarioWaveLock(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261103 ZJH 图片文件夹
    writeEdgeImages(strDir);                                    // 20261103 ZJH 两张带竖边的图
    const QString kCal = QStringLiteral("卡尺");                // 20261103 ZJH 节点名
    ToolUiRig* pRig = pinLiveRig(strRoot, strDir, caliperRoi(110.0, 50.0), false);   // 20261103 ZJH 框跨列 60..160，竖边在 99.5
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261103 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261103 ZJH 顶栏（提示）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261103 ZJH 本地试跑的执行器
    QVector<PinRun> vecRuns;                                               // 20261103 ZJH 每轮结果
    if (pRunner) recordPinRuns(pEd, pRunner, &vecRuns);                    // 20261103 ZJH 露面之前就接上
    PreviewStrip* pStrip = showPinStrip(pEd);                              // 20261103 ZJH 大图露面
    expect(pBar && pRunner && pStrip, "tool bar, runner and preview strip found");
    if (!pBar || !pRunner || !pStrip) return 1;
    CaliperWaveChart* pWave = pStrip->waveChart();                         // 20261103 ZJH 波形图
    expect(pWave != nullptr, "the preview strip has a waveform chart");
    if (!pWave) return 1;
    QString strWhy;                                                        // 20261103 ZJH 失败原因
    expect(waitPinRuns(vecRuns, 1), "the entry run comes back", pBar->hintText());
    // 20261103 ZJH ① 换成自动找边
    const int nBefore1 = static_cast<int>(vecRuns.size());
    expect(pEd->setParamValue(kCal, QStringLiteral("method"), QStringLiteral("auto"), &strWhy), "switch to auto edge finding", strWhy);
    expect(waitPinRuns(vecRuns, nBefore1 + 1), "the switch recomputes by itself", pBar->hintText());
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                        // 20261103 ZJH 选中卡尺
    pump(700);                                                             // 20261103 ZJH 过去抖
    expect(!pWave->isHidden() && pWave->clickable() && pWave->peakCount() >= 1, "the auto caliper shows a clickable waveform with peaks",
           QStringLiteral("%1 / %2").arg(pWave->peakCount()).arg(pWave->sampleCount()));
    // 20261103 ZJH ② 单击边上那个峰（线上位置 39.5）
    const auto fnClick = [pWave](double dT) {   // 20261103 ZJH 在波形图上单击线上位置 dT
        const QPointF pt(pWave->xForPosition(dT), 0.5 * pWave->height());
        QMouseEvent evPress(QEvent::MouseButtonPress, pt, pWave->mapToGlobal(pt), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pWave, &evPress);
        QMouseEvent evRelease(QEvent::MouseButtonRelease, pt, pWave->mapToGlobal(pt), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(pWave, &evRelease);
    };
    const QString strSelBefore = pRig->liveParam(kCal, QStringLiteral("edgeSelect"));   // 20261103 ZJH 锁之前的取边
    const int nBefore2 = static_cast<int>(vecRuns.size());
    fnClick(39.5);
    pump(50);
    expect(pRig->liveParam(kCal, QStringLiteral("edgeSelect")) == QStringLiteral("position"), "the click sets edge select to the given position",
           pRig->liveParam(kCal, QStringLiteral("edgeSelect")) + QStringLiteral(" / ") + pBar->hintText());
    // 20261103 ZJH 锁的是那条边在参考图上的点（竖边列 99.5、框中线行 100）
    expect(std::abs(pRig->liveParam(kCal, QStringLiteral("lockCol")).toDouble() - 99.5) < 0.5 && std::abs(pRig->liveParam(kCal, QStringLiteral("lockRow")).toDouble() - 100.0) < 0.5,
           "the lock point is the edge in reference coordinates", pRig->liveParam(kCal, QStringLiteral("lockRow")) + QStringLiteral(" / ") + pRig->liveParam(kCal, QStringLiteral("lockCol")));
    expect(pRig->liveParam(kCal, QStringLiteral("lockPolarity")) == QStringLiteral("1"), "dark to bright is locked", pRig->liveParam(kCal, QStringLiteral("lockPolarity")));
    expect(pRig->liveParam(kCal, QStringLiteral("lockSigma")).toDouble() > 0.0 && pRig->liveParam(kCal, QStringLiteral("lockContrast")).toDouble() > 0.0
               && pRig->liveParam(kCal, QStringLiteral("minSnr")).toDouble() >= 4.0,
           "scale, contrast and the signal gate are written",
           QStringLiteral("%1 / %2 / %3").arg(pRig->liveParam(kCal, QStringLiteral("lockSigma")), pRig->liveParam(kCal, QStringLiteral("lockContrast")),
                                             pRig->liveParam(kCal, QStringLiteral("minSnr"))));
    expect(waitPinRuns(vecRuns, nBefore2 + 1), "the lock recomputes by itself", pBar->hintText());
    expect(vecRuns.value(nBefore2).dEdgeCol > 98.5 && vecRuns.value(nBefore2).dEdgeCol < 100.5, "the locked run measures the edge",
           QString::number(vecRuns.value(nBefore2).dEdgeCol));
    pEd->undoRedo(true);   // 20261103 ZJH 一步撤销
    pump(50);
    expect(pRig->liveParam(kCal, QStringLiteral("edgeSelect")) == strSelBefore, "one undo takes the whole lock back", pRig->liveParam(kCal, QStringLiteral("edgeSelect")));
    expect(waitPinRuns(vecRuns, nBefore2 + 2), "the undo recomputes by itself", pBar->hintText());
    pump(700);
    // 20261103 ZJH ③ 单击没有峰的地方（框起点附近是平的）：不写，顶栏说单击峰
    fnClick(5.0);
    pump(50);
    expect(pRig->liveParam(kCal, QStringLiteral("edgeSelect")) == strSelBefore, "a click away from peaks writes nothing", pRig->liveParam(kCal, QStringLiteral("edgeSelect")));
    expect(pBar->hintText().contains(QStringLiteral("峰")), "the top bar says to click a peak", pBar->hintText());
    if (g_nFails == 0) std::printf("PASS wavelock\n");
    return g_nFails;
}

// ============================================================================
// 20261104 ZJH P3c 场景 wavefield（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「卡尺」，原型卡尺页）：
//   图像源（文件夹）→ 卡尺（单边找位、阈值档；框横穿第 100 列竖边），预览条照 RunWindow 放进工作区图像位、开检测排法
//   ① 选中卡尺：波形与大图约 1:2 分高——波形 / (大图 + 波形) = 1/3 ± 0.04；工作区压到最矮时波形 ≥ 200、大图 ≥ 160；工作区最小尺寸 ≤ 1600×900
//   ② 波形顶上一行标题「卡尺 · 阈值找边 · 平滑 σ=1 · 阈值 20 · 边位置 <值> px」——值与图下读数同一个字；改阈值当场变（不等重算）、量不到写原因第一行；
//      撤销回来；改 σ 变；换自动档写「自动找边 · 信噪比门槛 4」、不写 σ 与阈值
//   ③ 图下读数：量测值、边 1 行列（单边找位没有边 2）、可选的边几条（= 波形上实心峰的个数）、位置「不跟随」（上游没有定位工具）
//   ④ 检测排法里单击峰锁边照旧：取边改「指定位置」、重算量到那条边；一步撤销
// ============================================================================
int scenarioWaveField(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261104 ZJH 图片文件夹
    writeEdgeImages(strDir);                                    // 20261104 ZJH 两张带竖边的图（p_01 竖边在第 100 列）
    const QString kCal = QStringLiteral("卡尺");                // 20261104 ZJH 节点名
    ToolUiRig* pRig = pinLiveRig(strRoot, strDir, caliperRoi(110.0, 50.0), false);   // 20261104 ZJH 框跨列 60..160
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261104 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261104 ZJH 顶栏（提示）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261104 ZJH 本地试跑的执行器
    ToolWorkspace* pWs = pEd->toolWorkspace();                             // 20261104 ZJH 工具页
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());      // 20261104 ZJH 预览条
    expect(pBar && pRunner && pWs && pStrip, "tool bar, runner, workspace and preview strip found");
    if (!pBar || !pRunner || !pWs || !pStrip) return 1;
    CaliperWaveChart* pWave = pStrip->waveChart();                         // 20261104 ZJH 波形图
    HalconView* pView = pStrip->view();                                    // 20261104 ZJH 大图
    QVector<PinRun> vecRuns;                                               // 20261104 ZJH 每轮结果
    recordPinRuns(pEd, pRunner, &vecRuns);                                 // 20261104 ZJH 露面之前就接上
    // 20261104 ZJH 同 RunWindow 检测排法：预览条放进工作区图像位（之后不换父）、开检测排法、工作区露面（自动重算只在调机画面露着时跑）
    pWs->setImageWidget(pStrip);
    pWs->setFieldLayout(true);
    pWs->resize(1100, 1300);   // 20261104 ZJH 高一点：卡片几行、读数、标题条之外图区要过 600 px，三分之一才不被波形的最小高 200 顶住
    pWs->show();
    pump(150);
    expect(pStrip->waveShare(), "the inspection layout turns the 1:2 split on");
    QString strWhy;   // 20261104 ZJH 写参数失败的原因
    expect(waitPinRuns(vecRuns, 1), "the entry run comes back", pBar->hintText());
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                        // 20261104 ZJH 选中卡尺
    pump(700);                                                             // 20261104 ZJH 过去抖（有结果就不跑）
    expect(!pWave->isHidden() && pWave->sampleCount() > 10, "the caliper's waveform shows under the image", QString::number(pWave->sampleCount()));
    // 20261104 ZJH ① 分高：波形占图区（大图 + 波形）约三分之一
    auto fnShare = [pWave, pView] { return static_cast<double>(pWave->height()) / std::max(1, pWave->height() + pView->height()); };
    std::printf("info wavefield tall: view=%d wave=%d share=%.3f\n", pView->height(), pWave->height(), fnShare());
    expect(std::abs(fnShare() - 1.0 / 3.0) <= 0.04, "the waveform takes about a third of the image area (1/3 +- 0.04)",
           QStringLiteral("%1 / %2").arg(pWave->height()).arg(pView->height()));
    pWs->resize(1100, 200);                                                // 20261104 ZJH 压到最矮（顶层部件不会小过最小尺寸）
    pump(150);
    std::printf("info wavefield short: ws=%dx%d view=%d wave=%d\n", pWs->width(), pWs->height(), pView->height(), pWave->height());
    expect(pWave->height() >= 200 && pView->height() >= 160, "at its shortest the waveform keeps 200 px and the image keeps 160 px",
           QStringLiteral("%1 / %2").arg(pWave->height()).arg(pView->height()));
    const QSize szMin = pWs->minimumSizeHint();                            // 20261104 ZJH 工作区最小尺寸（调机态中间那一格）
    expect(szMin.width() <= 1600 && szMin.height() <= 900, "the workspace minimum stays within 1600x900",
           QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
    pWs->resize(1100, 1300);                                               // 20261104 ZJH 回到高的
    pump(150);
    // 20261104 ZJH ② 标题：值与图下读数同一个字
    const auto fnReadValue = [pWs](const QString& strField) { return pWs->readoutText(strField).section(QStringLiteral(" | "), 0, 0); };   // 20261104 ZJH 读数大字
    const QString strVal = fnReadValue(QStringLiteral("value"));          // 20261104 ZJH 量到的值
    expect(strVal != QStringLiteral("—") && pWave->note() == QStringLiteral("卡尺 · 阈值找边 · 平滑 σ=1 · 阈值 20 · 边位置 %1 px").arg(strVal),
           "the title reads method, sigma, threshold and the measured value with its unit", pWave->note());
    const int nBefore1 = static_cast<int>(vecRuns.size());                // 20261104 ZJH 之前回来几次
    expect(pEd->setParamValue(kCal, QStringLiteral("threshold"), 255.0, &strWhy), "raise the threshold to 255", strWhy);
    expect(pWave->note().contains(QStringLiteral(" · 阈值 255 · ")), "the title follows the threshold at once (before the rerun)", pWave->note());
    expect(waitPinRuns(vecRuns, nBefore1 + 1), "the change recomputes by itself", pBar->hintText());
    expect(fnReadValue(QStringLiteral("value")) == QStringLiteral("—") && pWave->note().contains(QStringLiteral(" · 阈值 255 · 量不到边"))
               && !pWave->note().contains(QLatin1Char('\n')),
           "nothing measured: the title shows the first line of the reason", pWave->note());
    pEd->undoRedo(true);                                                   // 20261104 ZJH 撤销回 20
    expect(waitPinRuns(vecRuns, nBefore1 + 2), "the undo recomputes by itself", pBar->hintText());
    expect(pWave->note() == QStringLiteral("卡尺 · 阈值找边 · 平滑 σ=1 · 阈值 20 · 边位置 %1 px").arg(fnReadValue(QStringLiteral("value"))),
           "after undo the title is back", pWave->note());
    expect(pEd->setParamValue(kCal, QStringLiteral("sigma"), 2.0, &strWhy), "smooth with sigma 2", strWhy);
    expect(pWave->note().contains(QStringLiteral(" · 平滑 σ=2 · ")), "the title follows sigma", pWave->note());
    expect(waitPinRuns(vecRuns, nBefore1 + 3), "the sigma change recomputes by itself", pBar->hintText());
    expect(pEd->setParamValue(kCal, QStringLiteral("method"), QStringLiteral("auto"), &strWhy), "switch to auto edge finding", strWhy);
    expect(waitPinRuns(vecRuns, nBefore1 + 4), "the method change recomputes by itself", pBar->hintText());
    expect(pWave->note().startsWith(QStringLiteral("卡尺 · 自动找边 · 信噪比门槛 4 · 边位置 ")) && !pWave->note().contains(QStringLiteral("σ"))
               && !pWave->note().contains(QStringLiteral("阈值")),
           "auto: the title shows the signal gate instead of sigma and threshold", pWave->note());
    // 20261104 ZJH ③ 图下读数：量测值、边 1 行列（没有边 2）、可选的边几条、位置跟谁
    expect(pWs->readoutFields() == QStringList{QStringLiteral("value"), QStringLiteral("edge1Row"), QStringLiteral("edge1Col")},
           "single-edge readouts: the value and edge 1 row / column", pWs->readoutFields().join(QLatin1Char(',')));
    const double dCol = fnReadValue(QStringLiteral("edge1Col")).toDouble();   // 20261104 ZJH 边 1 列
    const double dRow = fnReadValue(QStringLiteral("edge1Row")).toDouble();   // 20261104 ZJH 边 1 行
    expect(dCol > 98.5 && dCol < 100.5 && dRow > 95.0 && dRow < 105.0 && pWs->readoutText(QStringLiteral("edge1Col")).endsWith(QStringLiteral(" px")),
           "edge 1 is read at the vertical edge with its unit", pWs->readoutText(QStringLiteral("edge1Row")) + QStringLiteral(" / ") + pWs->readoutText(QStringLiteral("edge1Col")));
    expect(pWs->readoutNoteIds() == QStringList{QStringLiteral("edges"), QStringLiteral("follow")}, "the readouts end with selectable edges and the position note",
           pWs->readoutNoteIds().join(QLatin1Char(',')));
    expect(pWave->selectablePeakCount() >= 1 && pWs->readoutNoteText(QStringLiteral("edges")) == QStringLiteral("%1 | 可选的边").arg(pWave->selectablePeakCount()),
           "selectable edges = the solid peaks on the waveform", pWs->readoutNoteText(QStringLiteral("edges")));
    expect(pWs->readoutNoteText(QStringLiteral("follow")) == QStringLiteral("不跟随 | 位置"), "no locating tool upstream: the position does not follow",
           pWs->readoutNoteText(QStringLiteral("follow")));
    // 20261104 ZJH ④ 单击峰锁边照旧（检测排法：波形在工作区里）
    const auto fnClick = [pWave](double dT) {   // 20261104 ZJH 在波形图上单击线上位置 dT
        const QPointF pt(pWave->xForPosition(dT), 0.5 * pWave->height());
        QMouseEvent evPress(QEvent::MouseButtonPress, pt, pWave->mapToGlobal(pt), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pWave, &evPress);
        QMouseEvent evRelease(QEvent::MouseButtonRelease, pt, pWave->mapToGlobal(pt), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(pWave, &evRelease);
    };
    const QString strSelBefore = pRig->liveParam(kCal, QStringLiteral("edgeSelect"));   // 20261104 ZJH 锁之前的取边
    const int nBefore4 = static_cast<int>(vecRuns.size());                // 20261104 ZJH 之前回来几次
    expect(pWave->clickable(), "the single-edge waveform is clickable");
    fnClick(39.5);                                                         // 20261104 ZJH 竖边那个峰（框起点 60 列起算）
    pump(50);
    expect(pRig->liveParam(kCal, QStringLiteral("edgeSelect")) == QStringLiteral("position"), "a click on the peak locks that edge",
           pRig->liveParam(kCal, QStringLiteral("edgeSelect")) + QStringLiteral(" / ") + pBar->hintText());
    expect(waitPinRuns(vecRuns, nBefore4 + 1), "the lock recomputes by itself", pBar->hintText());
    expect(vecRuns.value(nBefore4).dEdgeCol > 98.5 && vecRuns.value(nBefore4).dEdgeCol < 100.5, "the locked run measures that edge",
           QString::number(vecRuns.value(nBefore4).dEdgeCol));
    pEd->undoRedo(true);                                                   // 20261104 ZJH 一步撤销
    pump(50);
    expect(pRig->liveParam(kCal, QStringLiteral("edgeSelect")) == strSelBefore, "one undo takes the lock back", pRig->liveParam(kCal, QStringLiteral("edgeSelect")));
    if (g_nFails == 0) std::printf("PASS wavefield\n");
    return g_nFails;
}

// ============================================================================
// 20261104 ZJH P3c 场景 calfollow（设计 §4 P3「卡尺：图下读数……位置跟着谁走」）：夹具缺省流程（图像源 → 形状匹配 → 几何运算 → 卡尺）
//   ① 独立编辑器（旧样子）没有读数说明项
//   ② 开检测排法：卡尺读数末尾「可选的边 —」（还没试跑）、「跟随：形状匹配」（与标题条那一句同一个字）；量测模式缺省边对量宽——读数有边 2 的行列
//   ③ 卡片上换成单边找位：读数当场去掉边 2；撤销回来
//   ④ 选斑点：没有说明项（只卡尺有）；关检测排法：卡尺也没有
// ============================================================================
int scenarioCalFollow(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261104 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261104 ZJH 被测
    expect(pWs != nullptr, "editor owns a workspace");
    if (!pWs) return 1;
    const QStringList lstPos{QStringLiteral("value"), QStringLiteral("edge1Row"), QStringLiteral("edge1Col")};   // 20261104 ZJH 单边找位的读数
    const QStringList lstPairs = lstPos + QStringList{QStringLiteral("edge2Row"), QStringLiteral("edge2Col")};    // 20261104 ZJH 边对量宽的读数
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261104 ZJH 选卡尺
    pump(50);
    // 20261104 ZJH ① 旧样子：没有说明项
    expect(!pWs->fieldLayout() && pWs->readoutNoteIds().isEmpty(), "classic workspace: no readout notes", pWs->readoutNoteIds().join(QLatin1Char(',')));
    // 20261104 ZJH ② 检测排法
    pWs->setFieldLayout(true);
    pWs->resize(1100, 700);
    pWs->show();
    pump(100);
    expect(pWs->followText() == QStringLiteral("跟随：形状匹配"), "the title bar says the caliper follows the shape match", pWs->followText());
    expect(pWs->readoutNoteIds() == QStringList{QStringLiteral("edges"), QStringLiteral("follow")}, "inspection layout: the caliper's readout notes",
           pWs->readoutNoteIds().join(QLatin1Char(',')));
    expect(pWs->readoutNoteText(QStringLiteral("follow")) == pWs->followText() + QStringLiteral(" | 位置"), "the position note uses the title bar's wording",
           pWs->readoutNoteText(QStringLiteral("follow")));
    expect(pWs->readoutNoteText(QStringLiteral("edges")) == QStringLiteral("— | 可选的边"), "no trial yet: selectable edges is a dash", pWs->readoutNoteText(QStringLiteral("edges")));
    expect(pWs->readoutFields() == lstPairs && pWs->resultTabFields() == lstPairs, "pair mode (the default): readouts include edge 2", pWs->readoutFields().join(QLatin1Char(',')));
    // 20261104 ZJH ③ 卡片上换成单边找位：边 2 当场去掉；撤销回来
    expect(pWs->setParam(QStringLiteral("mode"), QStringLiteral("pos")), "switch the measure mode on its card");
    pump(200);
    expect(pWs->readoutFields() == lstPos, "single-edge mode: no edge 2 readouts", pWs->readoutFields().join(QLatin1Char(',')));
    expect(pWs->readoutNoteIds() == QStringList{QStringLiteral("edges"), QStringLiteral("follow")}, "the notes stay", pWs->readoutNoteIds().join(QLatin1Char(',')));
    pEd->undoRedo(true);
    pump(200);
    expect(pWs->readoutFields() == lstPairs, "undo brings edge 2 back", pWs->readoutFields().join(QLatin1Char(',')));
    // 20261104 ZJH ④ 斑点没有说明项；关检测排法卡尺也没有
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("斑点"));
    pump(50);
    expect(pWs->readoutNoteIds().isEmpty(), "the blob has no caliper notes", pWs->readoutNoteIds().join(QLatin1Char(',')));
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(50);
    pWs->setFieldLayout(false);
    pump(50);
    expect(pWs->readoutNoteIds().isEmpty(), "classic again: no notes", pWs->readoutNoteIds().join(QLatin1Char(',')));
    if (g_nFails == 0) std::printf("PASS calfollow\n");
    return g_nFails;
}

// ============================================================================
// 20261102 ZJH 钉图 P2 场景 pinselect：点进工具就有结果；记录流不顶掉调机画面；训练存的是调机图
//   图像源（文件夹）→ 卡尺（框横穿竖边）
//   ① 插一把新卡尺（插入即选中、还没跑过）→ 自动跑到它；再选中它（已有结果）不重跑
//   ② 「改参自动运行」关、重新进工位（不自动跑：调机图钉着、本地结果态没进）→ 产线记录流来一条别的帧（灰 250）：
//      编辑器底图、叠加、工作区状态栏一样都不变
//   ③ 接着插一个轮廓匹配、「在图上画」模型框（画区域即训练）→ 存下的参考图是调机图（左边灰 30），不是记录流那一帧（灰 250）
// ============================================================================
int scenarioPinSelect(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261102 ZJH 图片文件夹
    writeEdgeImages(strDir);                                    // 20261102 ZJH 两张带竖边的图
    const QString kCal = QStringLiteral("卡尺");                // 20261102 ZJH 节点名
    ToolUiRig* pRig = pinLiveRig(strRoot, strDir, caliperRoi(110.0, 50.0), false);   // 20261102 ZJH 框横穿竖边
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261102 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261102 ZJH 顶栏
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261102 ZJH 本地试跑的执行器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261102 ZJH 工具面板（状态栏）
    PreviewStrip* pStrip = showPinStrip(pEd);                              // 20261102 ZJH 大图露面
    expect(pBar && pRunner && pStrip && pWs, "tool bar, runner, preview strip and workspace found");
    if (!pBar || !pRunner || !pStrip || !pWs) return 1;                    // 20261102 ZJH 缺一样就测不下去
    HalconView* pView = pStrip->view();                                    // 20261102 ZJH 大图
    QVector<PinRun> vecRuns;                                               // 20261102 ZJH 每轮结果
    recordPinRuns(pEd, pRunner, &vecRuns);                                 // 20261102 ZJH 接上
    QString strWhy;                                                        // 20261102 ZJH 插入失败的原因
    expect(waitPinRuns(vecRuns, 1), "the entry run comes back", pBar->hintText());
    // 20261102 ZJH ① 并列插一把新卡尺（插入即选中、还没跑过）：自动跑到它
    const QString strCal2 = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), QStringLiteral("图像源"), &strWhy, true);
    expect(!strCal2.isEmpty() && pEd->currentNode() == strCal2, "a new caliper is inserted and selected", strWhy);
    expect(waitPinRuns(vecRuns, 2), "selecting a tool with no result runs up to it by itself", pBar->hintText());
    expect(vecRuns.value(1).lstRan.contains(strCal2), "the automatic run reached the new caliper", vecRuns.value(1).lstRan.join(QLatin1Char(',')));
    // 20261102 ZJH 换选别的再选回它：已有结果，不重跑
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));   // 20261102 ZJH 换选图像源（整条跑过，有结果）
    pump(500);                                                             // 20261102 ZJH 等过去抖
    pEd->focusNode(QString::fromLatin1(kSt), strCal2);                     // 20261102 ZJH 再选回新卡尺
    pump(700);                                                             // 20261102 ZJH 等过去抖
    expect(vecRuns.size() == 2, "selecting tools that already have results does not rerun", QString::number(vecRuns.size()));
    // 20261102 ZJH ② 关掉自动运行、重新进工位：调机图钉着，但没有本地结果态
    AppSettings::setAutoRunOnChange(false);                                // 20261102 ZJH 关掉
    pEd->reloadStationForNewSolution(QString::fromLatin1(kSt));            // 20261102 ZJH 重新进工位（不自动跑）
    pump(600);                                                             // 20261102 ZJH 等过去抖（不该跑）
    expect(vecRuns.size() == 2, "with auto run off entering the station does not run", QString::number(vecRuns.size()));
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                        // 20261102 ZJH 选中卡尺（工作区状态栏按它摆）
    pump(100);                                                             // 20261102 ZJH 跟上
    const quartz::abi::FramePtr pBase = pView->currentFrame();             // 20261102 ZJH 此刻的底图（调机图）
    const auto pPackBefore = pView->displayPack();                         // 20261102 ZJH 此刻的显示包
    const QString strStatusBefore = pWs->statusText();                     // 20261102 ZJH 此刻的状态栏
    expect(pBase != nullptr && pStrip->setupChipText().contains(QStringLiteral("p_01.png")), "the setup image is on the preview", pStrip->setupChipText());
    // 20261102 ZJH 产线记录流来一条别的帧（灰 250）与一份显示包（卡尺 7.77 ms）
    auto pOther = std::make_shared<quartz::abi::Frame>();   // 20261102 ZJH 别的帧
    pOther->hoImage.GenImageConst("byte", 200, 200);        // 20261102 ZJH 200×200
    pOther->hoImage = pOther->hoImage.ScaleImage(0.0, 250.0);   // 20261102 ZJH 灰 250
    pOther->strCamera = QStringLiteral("CamX");             // 20261102 ZJH 相机名
    pOther->nTsUs = 99;                                     // 20261102 ZJH 采集时刻
    quartz::ui::RecordView rv;                              // 20261102 ZJH 一条产线记录
    rv.strStation = QString::fromLatin1(kSt);               // 20261102 ZJH 本工位
    rv.nRunSeq = 1;                                         // 20261102 ZJH 第 1 轮
    rv.bOk = true;                                          // 20261102 ZJH OK
    rv.bHasFrame = true;                                    // 20261102 ZJH 带帧
    rv.pFrame = pOther;                                     // 20261102 ZJH 那一帧
    auto pPackRec = std::make_shared<qv::DisplayPack>();    // 20261102 ZJH 那一轮的显示包
    qv::NodeBrief brief;                                    // 20261102 ZJH 卡尺这一轮的结论
    brief.strNode = kCal;                                   // 20261102 ZJH 卡尺
    brief.status = quartz::abi::ToolStatus::Ok;             // 20261102 ZJH 跑通
    brief.bOk = true;                                       // 20261102 ZJH 合格
    brief.nUs = 7770;                                       // 20261102 ZJH 7.77 ms（状态栏会写它）
    pPackRec->nodes << brief;                               // 20261102 ZJH 收进去
    rv.pDisplay = pPackRec;                                 // 20261102 ZJH 显示包
    pEd->onFlushed(QString::fromLatin1(kSt), rv, quartz::ui::StationCounters());   // 20261102 ZJH 记录流来一条
    pump(100);                                              // 20261102 ZJH 界面跟上
    expect(pView->currentFrame() == pBase, "a production record does not swap the editor's image while a setup image is pinned");
    expect(pView->displayPack() == pPackBefore, "a production record does not swap the editor's overlays");
    expect(!pWs->statusText().contains(QStringLiteral("7.77")), "a production record does not recolor the editor's tool status", pWs->statusText() + QStringLiteral(" / ") + strStatusBefore);
    // 20261102 ZJH ③ 插一个轮廓匹配，「在图上画」模型框：画区域即训练——存下的参考图要是调机图，不是记录流那一帧
    const QString strMatch = pEd->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("轮廓匹配"), QStringLiteral("图像源"), &strWhy, true);
    pump(200);                                                             // 20261102 ZJH 同步进方案
    expect(!strMatch.isEmpty() && pRig->live().node(strMatch) != nullptr, "a shape match is inserted", strWhy);
    emit pStrip->roiToolClicked(QStringLiteral("modelRoi"));              // 20261102 ZJH 框选条点模型框
    pump(100);                                                             // 20261102 ZJH 进画框态
    expect(pView->roiDrawing(), "drawing the model box", pBar->hintText());
    emit pView->roiDrawn(QVariantMap{{QStringLiteral("r1"), 60.0}, {QStringLiteral("c1"), 60.0}, {QStringLiteral("r2"), 140.0}, {QStringLiteral("c2"), 160.0}});   // 20261102 ZJH 框住竖边
    pump(100);                                                             // 20261102 ZJH 写参考图、写模型框
    if (pView->roiDrawing()) pView->cancelRoiDraw();                       // 20261102 ZJH 手发的信号：替视图退出画框态
    emit pStrip->roiAccept();                                              // 20261102 ZJH 收掉框选
    pump(150);                                                             // 20261102 ZJH 收尾
    const QString strRef = quartz::abi::resolveRecipePath(pRig->liveParam(strMatch, QStringLiteral("refImage")));   // 20261102 ZJH 存下的参考图
    HalconCpp::HImage hoRef;                                               // 20261102 ZJH 读回来
    try { hoRef.ReadImage(strRef.toStdString().c_str()); } catch (HalconCpp::HException&) {}   // 20261102 ZJH 读不出就留着未初始化
    const int nRefDark = hoRef.IsInitialized() ? static_cast<int>(hoRef.GetGrayval(100, 10)[0].D()) : -1;   // 20261102 ZJH 暗区那一点的灰度
    expect(nRefDark == 30, "drawing a model box saves the setup image as the reference, not the production frame", QStringLiteral("%1 (%2)").arg(nRefDark).arg(strRef));
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261101 ZJH P1-4 场景 hintwrap（用户 11-01：顶栏提示被截断，只看得到半句）：编辑器顶栏放不下的提示换行显示（最多两行、全文），
// 两行还放不下才在第二行末尾省略、悬停看全文；短的照旧一行
// ============================================================================
int scenarioHintWrap(const QString&) {
    auto* pBar = new EditorToolBar();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    pBar->setEmbedded(true);            // 20261101 ZJH 同调机态（嵌进运行画面）
    pBar->resize(900, 44);              // 20261101 ZJH 一个普通宽度
    pBar->show();                       // 20261101 ZJH 露面才排版
    pump(150);                          // 20261101 ZJH 排好
    const QLabel* pHint = pBar->hintLabel();   // 20261101 ZJH 提示区
    expect(pHint != nullptr, "hint label found");
    if (!pHint) return 1;               // 20261101 ZJH 没有就测不下去
    const int nW = pHint->contentsRect().width();   // 20261101 ZJH 提示区一行能放多宽
    expect(nW > 120, "the hint has room", QString::number(nW));
    const QFontMetrics fm(pHint->font());           // 20261101 ZJH 提示区的字体
    const QString strPool = QStringLiteral("「卡尺」跟着上游的定位走：先试跑一帧取这一帧的定位，跑完就进框选，框按这一帧换算写进参数；");   // 20261101 ZJH 拿来拼长句的字
    const auto fnText = [&](double dTimes) {        // 20261101 ZJH 拼一句宽约 dTimes 行的话（逐字加，不会一下冲过头）
        QString s;                                  // 20261101 ZJH 拼出来的
        for (int i = 0; fm.horizontalAdvance(s) < static_cast<int>(nW * dTimes); ++i) s += strPool.at(i % strPool.size());   // 20261101 ZJH 逐字加
        return s;                                   // 20261101 ZJH 交回
    };
    // 20261101 ZJH ① 一行半：换成两行、全文都在
    const QString strTwo = fnText(1.5);
    pBar->setHint(strTwo, false);
    pump(50);
    const QString strShown = pHint->text();         // 20261101 ZJH 实际摆出来的字
    expect(pBar->hintText() == strTwo, "the hint keeps the full text");
    expect(strShown.contains(QLatin1Char('\n')) && QString(strShown).remove(QLatin1Char('\n')) == strTwo, "a hint too long for one line wraps onto two lines in full", strShown);
    expect(2 * fm.lineSpacing() <= pHint->contentsRect().height(), "two lines fit in the bar height",
           QString::number(fm.lineSpacing()) + QStringLiteral(" / ") + QString::number(pHint->contentsRect().height()));
    // 20261101 ZJH ② 四行那么长：两行，第二行末尾省略，悬停看全文
    const QString strLong = fnText(4.0);
    pBar->setHint(strLong, true);
    pump(50);
    const QString strShownLong = pHint->text();     // 20261101 ZJH 实际摆出来的字
    expect(strShownLong.count(QLatin1Char('\n')) == 1 && strShownLong.endsWith(QStringLiteral("…")), "beyond two lines the second line ends with an ellipsis", strShownLong);
    expect(pHint->toolTip() == strLong, "the hover shows the full text");
    // 20261101 ZJH ③ 短的：一行、不加换行
    pBar->setHint(QStringLiteral("已保存"), false);
    pump(30);
    expect(pHint->text() == QStringLiteral("已保存"), "a short hint stays on one line", pHint->text());
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261101 ZJH P2 场景（用户 11-01 现场走查「输出在界面上能配完」：卡尺后面加「PLC写」，通道要手打、没有通道不知道去哪配、
// 输出分配表是 JSON 原文、试跑只报「未指定通道名」）。方案带 comm 段：PLC1（Modbus TCP）、arm（文本协议，机械手）、kv（基恩士上位链路）
// ============================================================================

// 20261101 ZJH comm 段的校验（= 组合根注入的 CommConfig::fromJson）
bool plcCommCheck(const QJsonObject& comm, QString* pErr) {
    quartz::comm::CommConfig cfg;                                 // 20261101 ZJH 读出来的（不用）
    return quartz::comm::CommConfig::fromJson(comm, &cfg, pErr);  // 20261101 ZJH 过不过
}

// 20261101 ZJH 一条主站网口通道（tcpClient）
QJsonObject plcNetChannel(const QString& strName, const QString& strProto, const QString& strHost, int nPort) {
    return QJsonObject{{QStringLiteral("name"), strName},
                       {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), strHost}, {QStringLiteral("port"), nPort}}},
                       {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), strProto}}}};   // 20261101 ZJH 名字、传输、协议
}

// 20261101 ZJH 场景用的 comm 段：PLC1、arm（文本）、kv
QJsonObject plcSceneComm() {
    QJsonArray arr;   // 20261101 ZJH 三条
    arr << plcNetChannel(QStringLiteral("PLC1"), QStringLiteral("modbusTcp"), QStringLiteral("10.0.0.1"), 502)
        << plcNetChannel(QStringLiteral("arm"), QStringLiteral("text"), QStringLiteral("10.0.0.3"), 6000)
        << plcNetChannel(QStringLiteral("kv"), QStringLiteral("pcLink"), QStringLiteral("10.0.0.4"), 8501);
    return QJsonObject{{QStringLiteral("channels"), arr}};   // 20261101 ZJH comm 段
}

// 20261101 ZJH 方案 comm 段里的通道名（按顺序）
QStringList plcLiveChannels(const ToolUiRig* pRig) {
    QStringList lst;   // 20261101 ZJH 交回
    for (const QJsonValue& v : pRig->sol.comm.value(QStringLiteral("channels")).toArray()) lst << v.toObject().value(QStringLiteral("name")).toString();   // 20261101 ZJH 逐条
    return lst;   // 20261101 ZJH 交回
}

// 20261101 ZJH 场景 plcchannel（P2-1 / P2-2）：
//   ① 卡尺后插「PLC写」：通道格是下拉，候选只有能读写寄存器的 PLC1、kv（文本通道 arm 不列），没选写「点这里选」；
//   ② 选 kv 写进方案、一步撤销；③ PLC 读里老方案手填、方案里没有的通道照样显示并标出来；
//   ④ 下拉最后一项「新建 PLC 通道…」经钩子：缺省名字 PLC2 不撞名，建好进 comm.channels（CommConfig 读得回）、选进这个节点，一步撤销两件一起回去、重做又回来；
//      取消什么都不动；⑤ 对话框本身：协议只列能读写寄存器的、换协议换缺省端口与露的项、撞名 / 没 IP 红字点名那一项且不关框、填对了关框
int scenarioPlcChannel(const QString& strRoot) {
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺"), kRead = QStringLiteral("读PLC");   // 20261101 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261101 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261101 ZJH 清空
        // 20261101 ZJH 图像源 → 卡尺；图像源 → 读PLC（老方案手填的通道「老通道」，方案里没有）
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kCal, QStringLiteral("Caliper")) << mk(kRead, QStringLiteral("PlcRead"));
        flow.nodes[2].params.set(QStringLiteral("channel"), QStringLiteral("老通道"));
        flow.edges << qv::FlowEdge{kSrc, kCal} << qv::FlowEdge{kSrc, kRead};
        sol.comm = plcSceneComm();               // 20261101 ZJH 三条通道
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261101 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261101 ZJH 工具面板
    expect(pWs != nullptr, "workspace found");
    if (!pWs) return 1;                                                     // 20261101 ZJH 没有就测不下去
    auto* pSession = new UndoSession(pRig->sol);   // 20261101 ZJH 方案会话的撤销栈（同组合根；故意不释放）
    pEd->setUndoSession(pSession);
    pEd->setCommCheck(plcCommCheck);               // 20261101 ZJH 同组合根注入的校验
    AppSettings::setAutoRunOnChange(false);        // 20261101 ZJH 改参不自动重跑
    QString strWhy;                                // 20261101 ZJH 失败原因
    // 20261101 ZJH ① 卡尺后插 PLC写
    const QString strW = pEd->insertTool(QStringLiteral("PlcWrite"), QStringLiteral("PLC写"), kCal, &strWhy);
    pump(200);                                                              // 20261101 ZJH 同步进方案
    expect(!strW.isEmpty() && pRig->live().node(strW) != nullptr, "PLC write inserted after the caliper", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strW);                         // 20261101 ZJH 选中它
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    expect(pWs->plcChannelChoices() == QStringList({QStringLiteral("PLC1"), QStringLiteral("kv")}), "channel choices are the word-capable channels (not the text channel)",
           pWs->plcChannelChoices().join(QLatin1Char(',')));
    expect(pWs->plcChannelText() == QStringLiteral("点这里选"), "an empty channel says pick here", pWs->plcChannelText());
    // 20261101 ZJH ② 选 kv：写进方案、一步撤销；文本通道点不了
    expect(pWs->pickPlcChannel(QStringLiteral("channel"), QStringLiteral("kv")), "pick kv in the dropdown");
    pump(150);                                                              // 20261101 ZJH 写进方案
    expect(pRig->liveParam(strW, QStringLiteral("channel")) == QStringLiteral("kv"), "the pick is written into the solution", pRig->liveParam(strW, QStringLiteral("channel")));
    expect(pWs->plcChannelText() == QStringLiteral("kv"), "the tab shows kv", pWs->plcChannelText());
    expect(!pWs->pickPlcChannel(QStringLiteral("channel"), QStringLiteral("arm")), "the text channel is not offered");
    pEd->undoRedo(true);                                                    // 20261101 ZJH 撤销这一选
    pump(150);                                                              // 20261101 ZJH 写回方案
    expect(pRig->liveParam(strW, QStringLiteral("channel")).isEmpty(), "one undo clears the pick", pRig->liveParam(strW, QStringLiteral("channel")));
    // 20261101 ZJH ③ PLC 读：方案里没有的老通道照样显示、标出来
    pEd->focusNode(QString::fromLatin1(kSt), kRead);                        // 20261101 ZJH 选中 PLC 读
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    expect(pWs->plcChannelText() == QStringLiteral("老通道（方案里没有这个通道）"), "a channel missing from the solution is shown tagged", pWs->plcChannelText());
    // 20261101 ZJH ④ 新建 PLC 通道（经钩子，不真弹）
    QString strDefaultSeen;   // 20261101 ZJH 对话框拿到的缺省名字
    pEd->setPlcChannelDialogFn([&strDefaultSeen](const QJsonObject&, const QString& strDefault, PlcChannelForm* pForm) {
        strDefaultSeen = strDefault;                     // 20261101 ZJH 记下缺省名字
        pForm->strName = strDefault;                     // 20261101 ZJH 名字用缺省的
        pForm->strProtocol = QStringLiteral("modbusTcp");   // 20261101 ZJH Modbus TCP
        pForm->strHost = QStringLiteral("192.168.0.10");    // 20261101 ZJH IP
        pForm->nPort = 502;                              // 20261101 ZJH 端口
        pForm->nUnitId = 2;                              // 20261101 ZJH 站号
        return true;                                     // 20261101 ZJH 点了「新建」
    });
    pEd->focusNode(QString::fromLatin1(kSt), strW);                         // 20261101 ZJH 回到 PLC写
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    const int nIdx0 = pSession->stack()->index();                           // 20261101 ZJH 建之前的栈位置
    expect(pWs->requestNewPlcChannel(), "the dropdown's last item: new PLC channel");
    pump(200);                                                              // 20261101 ZJH 写进方案
    expect(strDefaultSeen == QStringLiteral("PLC2"), "the dialog gets a default name that does not clash", strDefaultSeen);
    expect(plcLiveChannels(pRig) == QStringList({QStringLiteral("PLC1"), QStringLiteral("arm"), QStringLiteral("kv"), QStringLiteral("PLC2")}),
           "the new channel is appended to comm.channels", plcLiveChannels(pRig).join(QLatin1Char(',')));
    QString strCheck;   // 20261101 ZJH CommConfig 的话
    expect(plcCommCheck(pRig->sol.comm, &strCheck), "the comm section still reads back through CommConfig", strCheck);
    expect(pRig->liveParam(strW, QStringLiteral("channel")) == QStringLiteral("PLC2"), "the new channel is chosen into the node", pRig->liveParam(strW, QStringLiteral("channel")));
    expect(pWs->plcChannelChoices().contains(QStringLiteral("PLC2")) && pWs->plcChannelText() == QStringLiteral("PLC2"), "the dropdown offers and shows it", pWs->plcChannelText());
    expect(pSession->stack()->index() == nIdx0 + 1, "creating the channel and choosing it is one undo step", QString::number(pSession->stack()->index() - nIdx0));
    pEd->undoRedo(true);                                                    // 20261101 ZJH 一次 Ctrl+Z
    pump(200);                                                              // 20261101 ZJH 写回方案
    expect(plcLiveChannels(pRig).size() == 3 && pRig->liveParam(strW, QStringLiteral("channel")).isEmpty(), "one undo takes both the channel and the pick back",
           plcLiveChannels(pRig).join(QLatin1Char(',')) + QStringLiteral(" / ") + pRig->liveParam(strW, QStringLiteral("channel")));
    pEd->undoRedo(false);                                                   // 20261101 ZJH 重做
    pump(200);                                                              // 20261101 ZJH 写回方案
    expect(plcLiveChannels(pRig).size() == 4 && pRig->liveParam(strW, QStringLiteral("channel")) == QStringLiteral("PLC2"), "redo brings both back",
           plcLiveChannels(pRig).join(QLatin1Char(',')));
    // 20261101 ZJH 取消：什么都不动
    pEd->setPlcChannelDialogFn([](const QJsonObject&, const QString&, PlcChannelForm*) { return false; });
    const int nIdx1 = pSession->stack()->index();                           // 20261101 ZJH 取消之前的栈位置
    pWs->requestNewPlcChannel();                                            // 20261101 ZJH 点了又取消
    pump(100);
    expect(plcLiveChannels(pRig).size() == 4 && pSession->stack()->index() == nIdx1, "cancelling the dialog changes nothing");
    // 20261101 ZJH ⑤ 对话框本身
    PlcChannelDialog dlg(pRig->sol.comm, QStringLiteral("PLC3"), plcCommCheck);   // 20261101 ZJH 不 exec
    const QStringList lstProtos = dlg.protocolTexts();                      // 20261101 ZJH 协议下拉
    expect(lstProtos.contains(QStringLiteral("Modbus TCP")) && lstProtos.contains(QStringLiteral("三菱 MC 3E")) && lstProtos.contains(QStringLiteral("Modbus RTU（串口）")),
           "the dialog lists Modbus TCP / Mitsubishi MC 3E / Modbus RTU", lstProtos.join(QLatin1Char(',')));
    expect(dlg.form().strName == QStringLiteral("PLC3") && dlg.form().nPort == 502 && dlg.fieldShown(QStringLiteral("unit")), "defaults: the given name, port 502, a unit id");
    dlg.chooseProtocol(QStringLiteral("mc3e"));                             // 20261101 ZJH 换 MC 3E
    expect(dlg.form().nPort == 5000 && !dlg.fieldShown(QStringLiteral("unit")) && dlg.fieldShown(QStringLiteral("host")), "MC 3E: its default port, no unit id",
           QString::number(dlg.form().nPort));
    dlg.chooseProtocol(QStringLiteral("modbusRtu"));                        // 20261101 ZJH 换 Modbus RTU
    expect(dlg.fieldShown(QStringLiteral("serial")) && dlg.fieldShown(QStringLiteral("baud")) && !dlg.fieldShown(QStringLiteral("host")), "a serial protocol asks for the port name and baud rate");
    PlcChannelForm fBad;                                                    // 20261101 ZJH 撞名
    fBad.strName = QStringLiteral("PLC1");
    fBad.strHost = QStringLiteral("10.0.0.9");
    dlg.setForm(fBad);
    expect(!dlg.tryAccept() && dlg.errorField() == QStringLiteral("name") && dlg.errorText().contains(QStringLiteral("名称")) && dlg.result() != QDialog::Accepted,
           "a clashing name is refused in red naming the field, the dialog stays open", dlg.errorText());
    fBad.strName = QStringLiteral("PLC3");                                  // 20261101 ZJH 没写 IP
    fBad.strHost.clear();
    dlg.setForm(fBad);
    expect(!dlg.tryAccept() && dlg.errorField() == QStringLiteral("host") && dlg.errorText().contains(QStringLiteral("IP")), "a missing IP is refused naming the field", dlg.errorText());
    fBad.strHost = QStringLiteral("10.0.0.9");                              // 20261101 ZJH 填对了
    dlg.setForm(fBad);
    expect(dlg.tryAccept() && dlg.errorText().isEmpty() && dlg.result() == QDialog::Accepted, "a good form is accepted", dlg.errorText());
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// 20261101 ZJH 场景 plcrows（P2-3）：图像源 → 卡尺 → 写PLC（起始地址 100）
//   ① 空表的格上写「点这里选要写的结果」（不露 []）；② 用例口交两行：rows 原文与算子解析的形状一致，格上写「2 项 · D100–D102」，一步撤销；
//   ③ 点格子开表格（钩子操作对话框，不真弹）：结果写「工具名.字段名」、每行占的地址、16 位不分字序；加一行（先挑字段）、改格式后面的地址跟着挪、
//      倍率 0 拒绝并说一句、改字序、上移、删除——每交一次值就写回 rows（没有「应用」），关框时方案里就是最后那张表
int scenarioPlcRows(const QString& strRoot) {
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺"), kW = QStringLiteral("写PLC");   // 20261101 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261101 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261101 ZJH 清空
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kCal, QStringLiteral("Caliper")) << mk(kW, QStringLiteral("PlcWrite"));   // 20261101 ZJH 三个节点
        flow.nodes[2].params.set(QStringLiteral("channel"), QStringLiteral("PLC1"));   // 20261101 ZJH 通道已选
        flow.nodes[2].params.set(QStringLiteral("address"), 100);                      // 20261101 ZJH 起始地址 D100
        flow.edges << qv::FlowEdge{kSrc, kCal} << qv::FlowEdge{kCal, kW};              // 20261101 ZJH 一条链
        sol.comm = plcSceneComm();               // 20261101 ZJH 三条通道
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261101 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261101 ZJH 工具面板
    expect(pWs != nullptr, "workspace found");
    if (!pWs) return 1;                                                     // 20261101 ZJH 没有就测不下去
    auto* pSession = new UndoSession(pRig->sol);   // 20261101 ZJH 方案会话的撤销栈（故意不释放）
    pEd->setUndoSession(pSession);
    AppSettings::setAutoRunOnChange(false);        // 20261101 ZJH 改参不自动重跑
    pEd->focusNode(QString::fromLatin1(kSt), kW);  // 20261101 ZJH 选中写PLC
    pump(100);                                     // 20261101 ZJH 工作区跟上
    // 20261101 ZJH ① 空表：说点这里选，不露 JSON
    expect(pWs->plcRowsText() == QStringLiteral("点这里选要写的结果"), "an empty table says pick results here (no JSON)", pWs->plcRowsText());
    // 20261101 ZJH ② 用例口交两行（与对话框交值同一条路）
    QVector<quartz::abi::PlcRowSpec> vecTwo(2);
    vecTwo[0].strKey = QStringLiteral("卡尺.value");   // 20261101 ZJH 量测值
    vecTwo[0].strFormat = QStringLiteral("s32");       // 20261101 ZJH 32 位整数
    vecTwo[0].dScale = 100.0;                          // 20261101 ZJH ×100
    vecTwo[1].strKey = QStringLiteral("卡尺.count");   // 20261101 ZJH 边对数
    vecTwo[1].strFormat = QStringLiteral("u16");       // 20261101 ZJH 16 位无符号
    expect(pWs->commitPlcRows(QStringLiteral("rows"), vecTwo), "commit two rows through the table path");
    pump(150);                                     // 20261101 ZJH 写进方案
    const QString strTwo = QStringLiteral(R"([{"format":"s32","key":"卡尺.value","scale":100,"wordOrder":"highFirst"},{"format":"u16","key":"卡尺.count","scale":1}])");
    expect(pRig->liveParam(kW, QStringLiteral("rows")) == strTwo, "rows are written in the tool's JSON shape", pRig->liveParam(kW, QStringLiteral("rows")));
    expect(pWs->plcRowsText() == QStringLiteral("2 项 · D100–D102"), "the tab shows the summary", pWs->plcRowsText());
    pEd->undoRedo(true);                           // 20261101 ZJH 撤销
    pump(150);
    expect(pWs->plcRowsText() == QStringLiteral("点这里选要写的结果"), "one undo puts the empty table back", pWs->plcRowsText());
    pEd->undoRedo(false);                          // 20261101 ZJH 重做
    pump(150);
    expect(pRig->liveParam(kW, QStringLiteral("rows")) == strTwo, "redo brings the two rows back", pRig->liveParam(kW, QStringLiteral("rows")));
    // 20261101 ZJH ③ 点格子开表格：钩子操作对话框
    int nHooked = 0;   // 20261101 ZJH 钩子被叫了几次
    pWs->setPlcRowsDialogHook([&](PlcRowsDialog& dlg) {
        ++nHooked;                                                          // 20261101 ZJH 记一次
        expect(dlg.startText().contains(QStringLiteral("D100")), "the table says where it starts", dlg.startText());
        expect(dlg.rows().size() == 2 && dlg.fieldText(0) == QStringLiteral("卡尺.量测值"), "the result column shows tool.field", dlg.fieldText(0));
        expect(dlg.addrText(0) == QStringLiteral("D100–D101") && dlg.addrText(1) == QStringLiteral("D102"), "each row shows the addresses it takes",
               dlg.addrText(0) + QStringLiteral(" / ") + dlg.addrText(1));
        expect(dlg.formatText(0) == QStringLiteral("32 位整数"), "the format is written in words", dlg.formatText(0));
        expect(dlg.orderEnabled(0) && !dlg.orderEnabled(1), "word order only for 32-bit rows");
        dlg.setPickFn([](const QString&, QString* pOut) { *pOut = QStringLiteral("卡尺.pitchMean"); return true; });   // 20261101 ZJH 挑字段 = 平均节距
        expect(dlg.addRow() && dlg.rows().size() == 3 && dlg.addrText(2) == QStringLiteral("D103–D104"), "add a row after picking a field", dlg.addrText(2));
        expect(dlg.setFormat(1, QStringLiteral("s32")) && dlg.addrText(1) == QStringLiteral("D102–D103") && dlg.addrText(2) == QStringLiteral("D104–D105"),
               "changing a format moves the following addresses", dlg.addrText(2));
        expect(!dlg.setScale(2, 0.0) && dlg.messageText().contains(QStringLiteral("倍率不能是 0")), "a zero scale is refused with a word", dlg.messageText());
        expect(dlg.setScale(2, 10.0), "scale 10");
        expect(dlg.setOrder(0, QStringLiteral("lowFirst")), "low word first on the first row");
        expect(dlg.moveRow(2, -1) && dlg.rows().at(1).strKey == QStringLiteral("卡尺.pitchMean"), "move up");
        expect(dlg.removeRow(0) && dlg.rows().size() == 2, "remove a row");
    });
    expect(pWs->openPlcRows(), "clicking the summary opens the table");
    pump(200);                                     // 20261101 ZJH 写进方案
    expect(nHooked == 1, "the table was opened once", QString::number(nHooked));
    // 20261101 ZJH 关框时方案里就是最后那张表：平均节距（32 位、×10）、边对数（32 位）
    QVector<quartz::abi::PlcRowSpec> vecEnd(2);
    vecEnd[0].strKey = QStringLiteral("卡尺.pitchMean");
    vecEnd[0].strFormat = QStringLiteral("s32");
    vecEnd[0].dScale = 10.0;
    vecEnd[1].strKey = QStringLiteral("卡尺.count");
    vecEnd[1].strFormat = QStringLiteral("s32");
    expect(pRig->liveParam(kW, QStringLiteral("rows")) == quartz::abi::plcRowsToJson(vecEnd), "every committed edit reached the solution (no apply button)",
           pRig->liveParam(kW, QStringLiteral("rows")));
    expect(pWs->plcRowsText() == QStringLiteral("2 项 · D100–D103"), "the summary follows", pWs->plcRowsText());
    pEd->undoRedo(true);                           // 20261101 ZJH 撤销最后一下（删行）
    pump(150);
    expect(pWs->plcRowsText() == QStringLiteral("3 项 · D100–D105"), "undo takes the last edit back", pWs->plcRowsText());
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// 20261101 ZJH 场景 plctrial（P2-4）：图像源（单张图片）→ {读PLC（没选通道）、读旧（方案里没有的通道）、写PLC（没选通道）}；
// 试跑一帧（注入试跑通信校验件，同组合根）：没选通道的两个报「还没选 PLC 通道：在工具面板「通道」下拉里选…」，通道不在方案里的报「不在方案里」，都指到「新建 PLC 通道…」
int scenarioPlcTrial(const QString& strRoot) {
    const QString strImg = strRoot + QStringLiteral("/part.png");            // 20261101 ZJH 图像源读的图
    fixturePartImage().WriteImage("png", 0, strImg.toStdString().c_str());   // 20261101 ZJH 写进临时根
    const QString kSrc = QStringLiteral("图像源"), kRead = QStringLiteral("读PLC"), kOld = QStringLiteral("读旧"), kW = QStringLiteral("写PLC");   // 20261101 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261101 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261101 ZJH 清空
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kRead, QStringLiteral("PlcRead")) << mk(kOld, QStringLiteral("PlcRead"))
                   << mk(kW, QStringLiteral("PlcWrite"));   // 20261101 ZJH 四个节点
        flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("file"));   // 20261101 ZJH 单张图片：试跑不要相机
        flow.nodes[0].params.set(QStringLiteral("imageFile"), strImg);                 // 20261101 ZJH 读这张图
        flow.nodes[2].params.set(QStringLiteral("channel"), QStringLiteral("老通道"));  // 20261101 ZJH 方案里没有
        flow.edges << qv::FlowEdge{kSrc, kRead} << qv::FlowEdge{kSrc, kOld} << qv::FlowEdge{kSrc, kW};   // 20261101 ZJH 都挂在图像源下
        sol.comm = plcSceneComm();               // 20261101 ZJH 三条通道
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261101 ZJH 被测编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());       // 20261101 ZJH 顶栏（试跑一帧）
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                    // 20261101 ZJH 本地试跑的执行器
    expect(pBar && pRunner, "tool bar and runner found");
    if (!pBar || !pRunner) return 1;                                        // 20261101 ZJH 缺一样就测不下去
    AppSettings::setAutoRunOnChange(false);   // 20261101 ZJH 改参不自动重跑
    // 20261101 ZJH 试跑通信同组合根：每轮按方案此刻的 comm 段造校验件；产线没在跑、不是从机
    qv::Solution* pSol = &pRig->sol;   // 20261101 ZJH 方案（夹具持有）
    pEd->setTrialComm([pSol] { return quartz::app::makeCommDryRun(pSol->comm); }, TrialLiveOpenFn(), [] { return false; }, false);
    quartz::ui::LocalRunResult last;   // 20261101 ZJH 最近一次试跑的结果
    int nRuns = 0;                     // 20261101 ZJH 试跑回来了几次
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [&last, &nRuns](const quartz::ui::LocalRunResult& r) { last = r; ++nRuns; });
    emit pBar->trialRunClicked();                                           // 20261101 ZJH 与用户点「试跑一帧」同一条路
    for (int i = 0; i < 400 && nRuns == 0; ++i) pump(50);                   // 20261101 ZJH 等回来
    expect(nRuns > 0, "the trial run comes back", last.strError);
    const QString strPick = QStringLiteral("工具面板「通道」下拉");          // 20261101 ZJH 都要指到这里
    const QString strNew = QStringLiteral("新建 PLC 通道…");                 // 20261101 ZJH 没有就建
    for (const QString& strNode : {kRead, kW}) {   // 20261101 ZJH 没选通道的两个
        const qv::NodeReport nr = fixtureReportOf(last, strNode);           // 20261101 ZJH 它那一条
        std::printf("info %s status=%d err=%s\n", qPrintable(strNode), static_cast<int>(nr.status), qPrintable(nr.strErr));   // 20261101 ZJH 打出来（红了好对照）
        expect(nr.status == quartz::abi::ToolStatus::ConfigError && nr.strErr.startsWith(QStringLiteral("还没选 PLC 通道")) && nr.strErr.contains(strPick) && nr.strErr.contains(strNew),
               "no channel chosen: the trial says where to pick one and how to create one", nr.strErr);
    }
    const qv::NodeReport nrOld = fixtureReportOf(last, kOld);              // 20261101 ZJH 通道不在方案里的那一个
    std::printf("info %s status=%d err=%s\n", qPrintable(kOld), static_cast<int>(nrOld.status), qPrintable(nrOld.strErr));   // 20261101 ZJH 打出来
    expect(nrOld.strErr.contains(QStringLiteral("通道「老通道」不在方案里")) && nrOld.strErr.contains(strPick) && nrOld.strErr.contains(strNew),
           "a channel missing from the solution: the trial says so and where to fix it", nrOld.strErr);
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// 20261101 ZJH P2 追加场景 sendchannel（主控 11-01）：卡尺后插「发送结果」——通道格是下拉，候选只有能发报文的 arm（文本）、up（ASCII），
// 没选写「点这里选」；选一个写进方案、一步撤销；下拉里没有「新建 PLC 通道…」（对话框不支持这两种协议），改成一句灰项说去哪儿配；
// 方案里一条这样的通道都没有时也只说去哪儿配
int scenarioSendChannel(const QString& strRoot) {
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺");   // 20261101 ZJH 节点名
    auto* pRig = new ToolUiRig();   // 20261101 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol) {
        qv::Flow& flow = sol.stations[0].flow;   // 20261101 ZJH 换掉夹具缺省的流程
        flow = qv::Flow();                       // 20261101 ZJH 清空
        flow.nodes << mk(kSrc, QStringLiteral("ImageSource")) << mk(kCal, QStringLiteral("Caliper"));   // 20261101 ZJH 图像源 → 卡尺
        flow.edges << qv::FlowEdge{kSrc, kCal};
        QJsonObject comm = plcSceneComm();       // 20261101 ZJH PLC1、arm（文本）、kv
        QJsonArray arr = comm.value(QStringLiteral("channels")).toArray();
        arr << plcNetChannel(QStringLiteral("up"), QStringLiteral("ascii"), QStringLiteral("10.0.0.5"), 9000);   // 20261101 ZJH 再加一条 ASCII 通道
        comm.insert(QStringLiteral("channels"), arr);
        sol.comm = comm;                         // 20261101 ZJH 四条通道
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261101 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261101 ZJH 工具面板
    expect(pWs != nullptr, "workspace found");
    if (!pWs) return 1;                                                     // 20261101 ZJH 没有就测不下去
    auto* pSession = new UndoSession(pRig->sol);   // 20261101 ZJH 方案会话的撤销栈（故意不释放）
    pEd->setUndoSession(pSession);
    pEd->setCommCheck(plcCommCheck);               // 20261101 ZJH 同组合根注入的校验
    AppSettings::setAutoRunOnChange(false);        // 20261101 ZJH 改参不自动重跑
    QString strWhy;                                // 20261101 ZJH 失败原因
    const QString strS = pEd->insertTool(QStringLiteral("SendResult"), QStringLiteral("发送结果"), kCal, &strWhy);   // 20261101 ZJH 卡尺后插发送结果
    pump(200);                                                              // 20261101 ZJH 同步进方案
    expect(!strS.isEmpty() && pRig->live().node(strS) != nullptr, "send result inserted after the caliper", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strS);                         // 20261101 ZJH 选中它
    pump(100);                                                              // 20261101 ZJH 工作区跟上
    expect(pWs->plcChannelChoices() == QStringList({QStringLiteral("arm"), QStringLiteral("up")}), "send result choices are the text / ascii channels only",
           pWs->plcChannelChoices().join(QLatin1Char(',')));
    expect(pWs->plcChannelText() == QStringLiteral("点这里选"), "an empty channel says pick here", pWs->plcChannelText());
    const QStringList lstMenu = pWs->channelMenuTexts();                    // 20261101 ZJH 点开的下拉里有哪些项
    expect(!lstMenu.contains(QStringLiteral("新建 PLC 通道…")) && !pWs->requestNewPlcChannel(), "no new PLC channel item for send result", lstMenu.join(QLatin1Char('|')));
    expect(!lstMenu.isEmpty() && lstMenu.last().contains(QStringLiteral("通信配置")), "the last item says where such channels are configured", lstMenu.join(QLatin1Char('|')));
    expect(pWs->pickPlcChannel(QStringLiteral("channel"), QStringLiteral("up")), "pick up");
    pump(150);                                                              // 20261101 ZJH 写进方案
    expect(pRig->liveParam(strS, QStringLiteral("channel")) == QStringLiteral("up"), "the pick is written into the solution", pRig->liveParam(strS, QStringLiteral("channel")));
    expect(!pWs->pickPlcChannel(QStringLiteral("channel"), QStringLiteral("PLC1")), "a register channel is not offered");
    pEd->undoRedo(true);                                                    // 20261101 ZJH 撤销这一选
    pump(150);                                                              // 20261101 ZJH 写回方案
    expect(pRig->liveParam(strS, QStringLiteral("channel")).isEmpty(), "one undo clears the pick", pRig->liveParam(strS, QStringLiteral("channel")));
    // 20261101 ZJH 方案里一条能发报文的通道都没有：只说去哪儿配
    pRig->sol.comm = plcSceneComm();   // 20261101 ZJH 换成只有 PLC1、arm、kv（arm 还在）——再去掉 arm
    {
        QJsonArray arr;   // 20261101 ZJH 只留寄存器通道
        for (const QJsonValue& v : pRig->sol.comm.value(QStringLiteral("channels")).toArray()) {
            if (v.toObject().value(QStringLiteral("name")).toString() != QStringLiteral("arm")) arr << v;   // 20261101 ZJH 去掉文本通道
        }
        pRig->sol.comm.insert(QStringLiteral("channels"), arr);
    }
    pEd->focusNode(QString::fromLatin1(kSt), kCal);                         // 20261101 ZJH 换开再选回来：工作区按新的 comm 段重摆
    pump(100);
    pEd->focusNode(QString::fromLatin1(kSt), strS);
    pump(100);
    const QStringList lstNone = pWs->channelMenuTexts();                    // 20261101 ZJH 没有候选时的下拉
    expect(pWs->plcChannelChoices().isEmpty() && lstNone.size() == 2 && lstNone.last().contains(QStringLiteral("通信配置")), "with no such channel the dropdown only says where to configure one",
           lstNone.join(QLatin1Char('|')));
    return g_nFails == 0 ? 0 : 1;   // 20261101 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261102 ZJH P3-2 场景 calibhint（用户 11-01 现场走查第 9 条「测量只给 px」）：夹具缺省流程（卡尺的结果是 px）、工位没标定——
//   ① 选中卡尺：快速信息页顶上一条「未标定：结果是像素（px）」+「去标定」，点了经编辑器走标定入口（钩子收到这个工位）；
//   ② 选中判定（没有像素结果）：不露；③ 方案里给工位写上标定文件（同组合根标定向导完成后 refreshParams）：卡尺也不露了
// ============================================================================
int scenarioCalibHint(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");   // 20261102 ZJH 夹具缺省流程：图像源 → 形状匹配 → 几何运算 → {卡尺, 斑点} → 判定
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261102 ZJH 被测编辑器
    auto* pWs = qobject_cast<ToolWorkspace*>(pEd->workspaceWidget());      // 20261102 ZJH 工具面板
    expect(pWs != nullptr, "workspace found");                              // 20261102 ZJH 工具面板在
    if (!pWs) return 1;                                                     // 20261102 ZJH 没有就测不下去
    auto* pCalibAsked = new QString();   // 20261102 ZJH 「去标定」带出的工位（故意不释放）
    SourceCameraHooks hooks;             // 20261102 ZJH 只接「去标定」（同组合根：走运行画面的标定入口）
    auto* pCalibCamAsked = new QString(QStringLiteral("(未点)"));   // 20261111 ZJH P4：「去标定」带出的相机（单相机工位 = 空）
    hooks.fnOpenCalib = [pCalibAsked, pCalibCamAsked](const QString& strSt, const QString& strCam) { *pCalibAsked = strSt; *pCalibCamAsked = strCam; };   // 20261102 ZJH 记下工位（20261111 ZJH P4：与相机）
    pEd->setSourceCameraHooks(hooks);   // 20261102 ZJH 交给编辑器
    pWs->resize(1100, 700);   // 20261102 ZJH 工具面板露面（提示在快速信息页里）
    pWs->show();              // 20261102 ZJH 露面
    pump(100);                // 20261102 ZJH 摆好
    // 20261102 ZJH ① 卡尺：结果是 px、工位没标定
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261102 ZJH 选中卡尺
    pump(100);                                                          // 20261102 ZJH 工作区跟上
    expect(pWs->calibHintShown(), "uncalibrated station: the caliper (px results) shows the hint");   // 20261102 ZJH 露提示
    // 20261102 ZJH 那句话说的是像素
    expect(pWs->calibHintText().contains(QStringLiteral("未标定")) && pWs->calibHintText().contains(QStringLiteral("px")), "the hint says the results are in pixels",
           pWs->calibHintText());
    // 20261102 ZJH 「去标定」经编辑器走标定入口、带的是这个工位
    expect(pWs->clickCalib() && *pCalibAsked == QString::fromLatin1(kSt), "the calibrate button asks for this station's calibration through the editor", *pCalibAsked);
    // 20261102 ZJH ② 判定：没有像素结果
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("判定"));   // 20261102 ZJH 选中判定
    pump(100);                                                          // 20261102 ZJH 工作区跟上
    expect(!pWs->calibHintShown() && !pWs->clickCalib(), "a judge has no pixel results: no hint");   // 20261102 ZJH 不露、点不着
    // 20261102 ZJH ③ 工位标定了：卡尺也不露
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261102 ZJH 选回卡尺
    pump(100);                                                          // 20261102 ZJH 工作区跟上
    expect(pWs->calibHintShown(), "back on the caliper: the hint again");   // 20261102 ZJH 又露
    QString strWhy;   // 20261102 ZJH 写标定路径失败的原因
    // 20261102 ZJH 方案里给工位写上标定文件（同标定向导保存后的那一步）
    expect(pRig->sol.setStationCalibration(QString::fromLatin1(kSt), QStringLiteral("calib/S1.json"), &strWhy), "station calibration written", strWhy);
    pEd->refreshParams();   // 20261102 ZJH 同组合根：标定向导写完方案后叫它
    pump(100);              // 20261102 ZJH 工作区跟上
    expect(!pWs->calibHintShown(), "calibrated station: no hint on the caliper");   // 20261102 ZJH 标定过不露
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// ============================================================================
// 20261102 ZJH 场景 stationlist：编辑器顶栏工位下拉随方案刷新。原是 TestBvTemplateUi 的 m11 / m2 两个场景——那个文件测的是 BV 模板条，
// 随 BV 删除；这两条与 BV 无关，换到本文件的检测工位夹具上照原样核：
//   ① 复审 Minor 11：下拉按内容定最小宽度（先按短名摆过一次、之后导入出长名也跟上），超长名有上限、带悬停提示，编辑区不撑出逻辑屏宽；
//   ② 评审 m2：方案换了、编辑区载着的工位没了——refreshStationList 只重填下拉，不在宿主路径上发 stationSwitched、不就地换工位
// ============================================================================
int scenarioEditorStationList(const QString& strRoot) {   // 20261102 ZJH 名字带 Editor：TestUiDesignerUi.cpp 已有全局的 scenarioStationList（左栏工位列表），同名会链接冲突
    auto* pRig = new ToolUiRig();   // 20261102 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");   // 20261102 ZJH 夹具缺省方案只有工位 S1
    FlowEditController* pEd = pRig->pEditor.get();                          // 20261102 ZJH 被测编辑器
    EditorToolBar* pTb = pEd->findChild<EditorToolBar*>();                  // 20261102 ZJH 编辑器顶栏
    QComboBox* pCombo = pTb ? pTb->findChild<QComboBox*>() : nullptr;       // 20261102 ZJH 工位下拉
    expect(pTb && pCombo, "editor top bar and station combo found");        // 20261102 ZJH 前提
    if (!pTb || !pCombo) return 1;                                          // 20261102 ZJH 没有就测不下去
    // 20261102 ZJH ① 长名：先按短名（S1）摆过一次（开机时的样子），再加一个导入出来的长名工位
    (void)pCombo->minimumSizeHint();                                        // 20261102 ZJH 按短名摆过一次
    (void)pEd->minimumSizeHint();                                           // 20261102 ZJH 编辑区也摆过一次
    const QString strLong = QStringLiteral("位置 0-目标相机-左上角工位");    // 20261102 ZJH 导入生成的那种长工位名
    qv::StationDef stLong;                                                  // 20261102 ZJH 长名工位
    stLong.strName = strLong;
    stLong.strExecutor = QStringLiteral("local");                           // 20261102 ZJH 本机执行（下拉只列本机工位）
    pRig->sol.stations.push_back(stLong);
    pEd->refreshStationList();                                              // 20261102 ZJH 导入之后宿主调
    pump(100);
    const int nNeed = pCombo->fontMetrics().horizontalAdvance(strLong);     // 20261102 ZJH 名字本身的宽
    const int nHave = std::max(pCombo->minimumWidth(), pCombo->minimumSizeHint().width());   // 20261102 ZJH 下拉至少有多宽
    std::printf("station name width %d, combo min width %d\n", nNeed, nHave);   // 20261102 ZJH 实测值进输出
    expect(nHave >= nNeed, "combo wide enough for the long station name", QString::number(nHave));   // 20261102 ZJH 原来停在名字的前几个字
    // 20261102 ZJH 超长名：下拉省略（有上限）、整个编辑区不撑出逻辑屏宽
    qv::StationDef stHuge;                                                  // 20261102 ZJH 超长名工位
    stHuge.strName = QString(200, QChar(0x5DE5));                           // 20261102 ZJH 200 个「工」
    stHuge.strExecutor = QStringLiteral("local");
    pRig->sol.stations.push_back(stHuge);
    pEd->refreshStationList();
    pump(100);
    const int nCombo = std::max(pCombo->minimumWidth(), pCombo->minimumSizeHint().width());  // 20261102 ZJH 下拉最小宽
    const int nEditor = pEd->minimumSizeHint().width();                                      // 20261102 ZJH 编辑区最小宽
    std::printf("combo min width with 200-char name %d, editor minimumSizeHint %d (screen 1707)\n", nCombo, nEditor);
    expect(nCombo < 400, "combo min width capped", QString::number(nCombo));                                 // 20261102 ZJH 有上限
    expect(nEditor < 1707, "editor min width < logical screen width 1707", QString::number(nEditor));       // 20261102 ZJH 不撑屏
    expect(pCombo->itemData(pCombo->findText(stHuge.strName), Qt::ToolTipRole).toString() == stHuge.strName, "long name has a tooltip");   // 20261102 ZJH 悬停看全名
    // 20261102 ZJH ② 方案整批换了、编辑区载着的 S1 没了：只重填下拉，不发 stationSwitched
    QSignalSpy spySwitched(pEd, &FlowEditController::stationSwitched);     // 20261102 ZJH 数 stationSwitched
    qv::StationDef stNew;                                                   // 20261102 ZJH 新方案里唯一的工位
    stNew.strName = QStringLiteral("S2");
    stNew.strExecutor = QStringLiteral("local");
    pRig->sol.stations = {stNew};                                           // 20261102 ZJH S1 没了（换型 / 导入）
    pEd->refreshStationList();                                              // 20261102 ZJH 宿主在左栏重铺之前调到这里
    pump(100);
    expect(spySwitched.count() == 0, "no stationSwitched from the host path", QString::number(spySwitched.count()));   // 20261102 ZJH 原来就地换工位并发信号
    expect(pTb->stations() == QStringList{QStringLiteral("S2")}, "dropdown refilled to S2", pTb->stations().join(QLatin1Char(',')));   // 20261102 ZJH 下拉按新方案
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 子进程按它退出（expect 只计数）
}

// 20261104 ZJH P2b 场景 fieldws（设计 2026-11-03-quartz-field-layout-design §4 P2）：工作区的检测排法开关——独立编辑器缺省旧样子（「+」、页签行、连接器页签）；
// 开了：编辑器按新出法重出模型（卡片 = 输入图卡 + 现场档全部，名字在上）、「+」藏、标题条一句、图下读数（没过标红）；「列表 / 画布」管连接部件；关了回旧样子；装配模式压过它
int scenarioFieldWs(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261104 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261104 ZJH 被测
    expect(pWs != nullptr, "editor owns a workspace");
    if (!pWs) return 1;
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));   // 20261104 ZJH 选卡尺
    pump(50);
    // 20261104 ZJH ① 独立编辑器缺省旧样子：「+」露、没有卡片行 / 读数 / 标题那一句；输入图是连接器页签；缺省露的可编辑页签至多三个
    int nEdit = 0;   // 20261104 ZJH 缺省露的可编辑页签数
    for (const WsParamTab& t : pWs->model().vecParams) nEdit += (!t.bExtra && !t.bTraining && t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) ? 1 : 0;
    expect(!pWs->fieldLayout() && pWs->addButtonsShown() && pWs->cardKeys().isEmpty() && pWs->readoutFields().isEmpty() && pWs->inputLineText().isEmpty(),
           "standalone editor: the classic workspace");
    expect(pWs->paramTabKeys().contains(QStringLiteral("imageFrom")) && nEdit <= kWsBasicParams, "classic: the input image tab and at most three value tabs",
           pWs->paramTabKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ② 开检测排法：发 fieldLayoutChanged，编辑器按新出法重出模型——卡片行 = 输入图卡 + 现场档此刻露着的全部（多于三个）
    QSignalSpy spyLayout(pWs, &ToolWorkspace::fieldLayoutChanged);   // 20261104 ZJH 排法变了的信号
    pWs->setFieldLayout(true);
    pump(50);
    expect(spyLayout.count() == 1 && pWs->fieldLayout(), "turning the inspection layout on says so once", QString::number(spyLayout.count()));
    const QStringList lstCards = pWs->cardKeys();   // 20261104 ZJH 卡片行
    QStringList lstWant;                            // 20261104 ZJH 期望：模型里不是连接器的（现场档）
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.eKind != WsTabKind::Image && t.eKind != WsTabKind::Ref) lstWant << t.strKey;   // 20261104 ZJH 卡片
    }
    std::printf("info fieldws cards=%s\n", qPrintable(lstCards.join(QLatin1Char(','))));
    expect(lstCards.value(0) == QStringLiteral("imageFrom") && lstCards.mid(1) == lstWant && lstWant.size() > kWsBasicParams + 1,
           "cards: the input image card, then every shown field-tier param", lstCards.join(QLatin1Char(',')));
    for (const char* sz : {"min", "max", "interpolation"}) {   // 20261104 ZJH 判定 / 专家档不上卡（在整页右栏）
        expect(!lstCards.contains(QString::fromLatin1(sz)), "judge / expert params are not cards", QString::fromLatin1(sz));
    }
    expect(!pWs->addButtonsShown(), "the + buttons are gone");
    expect(pWs->inputLineText() == QStringLiteral("← 接在「图像源」后面") && !pWs->inputLineWarn(), "the title line says where the input comes from", pWs->inputLineText());
    expect(pWs->imageCardText(QStringLiteral("imageFrom")).startsWith(QStringLiteral("图像源")) && !pWs->imageCardChoices(QStringLiteral("imageFrom")).isEmpty(),
           "the input image card shows its source and lists the readable images", pWs->imageCardText(QStringLiteral("imageFrom")));
    expect(pWs->readoutFields() == pWs->resultTabFields() && pWs->readoutFields().contains(QStringLiteral("value")), "readouts under the image",
           pWs->readoutFields().join(QLatin1Char(',')));
    expect(pWs->readoutText(QStringLiteral("value")).contains(QStringLiteral("px")), "a readout shows its unit", pWs->readoutText(QStringLiteral("value")));
    // 20261104 ZJH ③ 卡片名字在上、控件在下（原型 .card）
    QWidget* pCard = nullptr;   // 20261104 ZJH 「量测模式」那张卡（露着的那一个）
    for (QWidget* w : pWs->findChildren<QWidget*>(QStringLiteral("param:mode"))) {
        if (!w->isHidden()) pCard = w;
    }
    QWidget* pBody = pCard ? pCard->findChild<QWidget*>(QStringLiteral("wsTabBody")) : nullptr;   // 20261104 ZJH 卡片本体
    QLabel* pName = nullptr;    // 20261104 ZJH 名字标签（写着「量测模式」的那一个）
    if (pCard) {
        for (QLabel* l : pCard->findChildren<QLabel*>()) {
            if (l->text().contains(QStringLiteral("量测模式"))) pName = l;
        }
    }
    pRig->pEditor->workspaceWidget()->resize(1100, 700);   // 20261104 ZJH 给个尺寸让布局摆一遍（独立编辑器不上屏）
    pWs->show();
    pump(50);
    expect(pBody && pName && pName->mapTo(pCard, QPoint(0, 0)).y() < pBody->mapTo(pCard, QPoint(0, 0)).y(), "a card has its name on top");
    // 20261104 ZJH ④ 没过标红：按检查项打的（宿主 refreshWorkspace 走同一个 markWsResultNg）
    WsModel mNg = pWs->model();                                     // 20261104 ZJH 此刻的模型
    markWsResultNg(mNg, {QStringLiteral("卡尺.value")});             // 20261104 ZJH 量测值没过
    pWs->setModel(mNg, pRig->live(), &pRig->registry);              // 20261104 ZJH 交工作区
    expect(pWs->readoutNg(QStringLiteral("value")), "a failed readout is red");
    bool bOthersOk = true;   // 20261104 ZJH 别的读数不红
    for (const QString& strF : pWs->readoutFields()) {
        if (strF != QStringLiteral("value") && pWs->readoutNg(strF)) bOthersOk = false;
    }
    expect(bOthersOk, "only the failed readout is red");
    // 20261104 ZJH ⑤ 「列表 / 画布」：独立编辑器的工具流程没有清单 = 画布，连接部件露；宿主说「列表」就藏、「画布」又露
    expect(pWs->canvasMode() && pWs->wiringShown(), "no list: canvas, wiring shown");
    pWs->setCanvasMode(false);
    expect(!pWs->wiringShown(), "list view hides the wiring");
    pWs->setCanvasMode(true);
    expect(pWs->wiringShown(), "canvas view shows it again");
    // 20261104 ZJH ⑤b P2 评审第 5 条（性能）：同一工具连续两次试跑只改值——读数原地改字、卡片部件一个不换、不整块重建；
    // 卡片上改一个数只换那一张（别的卡片部件不换），也不整块重建
    {
        markWsResultNg(mNg, {});                         // 20261104 ZJH 先把④注入的标红撤掉（回到编辑器自己出的模型）
        pWs->setModel(mNg, pRig->live(), &pRig->registry);
        auto* pRunner = pEd->findChild<LocalFlowRunner*>();                   // 20261104 ZJH 本地试跑执行器
        auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());      // 20261104 ZJH 顶栏（「试跑一帧」）
        expect(pRunner != nullptr && pBar != nullptr, "runner and tool bar found");
        if (!pRunner || !pBar) return 1;
        AppSettings::setAutoRunOnChange(false);   // 20261104 ZJH 改参不自动重跑（真跑会换掉注入的试跑结果）
        QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);   // 20261104 ZJH 等没帧那一轮回来
        emit pBar->trialRunClicked();             // 20261104 ZJH 没帧时点一次：执行器当场回、编辑器记下世代号，后面注入的结果才认
        for (int i = 0; i < 100 && spyRun.isEmpty(); ++i) pump(50);
        expect(!spyRun.isEmpty(), "the frameless trial run comes back");
        pump(50);
        // 20261104 ZJH 注入一轮试跑：卡尺的量测值 dValue
        auto fnTrial = [pRunner](int nSeq, double dValue) {
            quartz::ui::LocalRunResult lr;   // 20261104 ZJH 一轮试跑
            lr.bOk = true;
            lr.view.strStation = QString::fromLatin1(kSt);
            lr.view.nRunSeq = nSeq;
            lr.view.bOk = true;
            lr.view.bHasFrame = true;
            lr.view.pFrame = touchFrame(touchFrameBytes());
            lr.view.pDisplay = std::make_shared<qv::DisplayPack>();
            lr.scalars.insert(QStringLiteral("卡尺.value"), QVariantList{dValue});
            emit pRunner->finished(lr);
            pump(100);
        };
        // 20261104 ZJH 露着的某张卡（同名的新旧两张都可能在：取没藏起来的）
        auto fnCard = [pWs](const QString& strKey) -> QWidget* {
            for (QWidget* w : pWs->findChildren<QWidget*>(QStringLiteral("param:") + strKey)) {
                if (!w->isHidden()) return w;
            }
            return nullptr;
        };
        fnTrial(3, 2.5);   // 20261104 ZJH 第一轮
        expect(pWs->readoutText(QStringLiteral("value")).startsWith(QStringLiteral("2.5 | ")), "the first trial value is on the readout", pWs->readoutText(QStringLiteral("value")));
        QWidget* pModeCard = fnCard(QStringLiteral("mode"));   // 20261104 ZJH 「量测模式」那张卡
        const int nRb = pWs->rebuildCount();                    // 20261104 ZJH 此刻的重建次数
        fnTrial(4, 3.5);   // 20261104 ZJH 第二轮：只有值变了
        expect(pWs->readoutText(QStringLiteral("value")).startsWith(QStringLiteral("3.5 | ")), "the second trial value is on the readout", pWs->readoutText(QStringLiteral("value")));
        expect(pModeCard && fnCard(QStringLiteral("mode")) == pModeCard && pWs->rebuildCount() == nRb,
               "a second trial that only changes values keeps every card widget and does not rebuild", QString::number(pWs->rebuildCount() - nRb));
        // 20261104 ZJH 卡片上改一个数（第一张没开放的数值卡点 ›）：只换那一张
        QString strNum;   // 20261104 ZJH 那张数值卡
        for (const WsParamTab& t : pWs->model().vecParams) {
            if (t.eKind == WsTabKind::Number && t.strExposed.isEmpty() && strNum.isEmpty()) strNum = t.strKey;
        }
        QWidget* pNumCard = fnCard(strNum);   // 20261104 ZJH 改之前那一张
        const QString strNumBefore = pWs->paramTabText(strNum);   // 20261104 ZJH 改之前卡上的字
        expect(!strNum.isEmpty() && pNumCard && pWs->stepNumber(strNum, 1), "step a number card", strNum);
        pump(100);
        expect(pWs->rebuildCount() == nRb && fnCard(QStringLiteral("mode")) == pModeCard && fnCard(strNum) && fnCard(strNum) != pNumCard
                   && pWs->paramTabText(strNum) != strNumBefore,
               "a card value change replaces just that card, no rebuild", strNum + QStringLiteral(": ") + strNumBefore + QStringLiteral(" -> ") + pWs->paramTabText(strNum));
        pEd->undoRedo(true);   // 20261104 ZJH 撤回去
        pump(100);
        expect(pWs->paramTabText(strNum) == strNumBefore && pWs->rebuildCount() == nRb, "undo puts the value back in place too", pWs->paramTabText(strNum));
    }
    // 20261104 ZJH ⑥ 装配模式压过检测排法：回旧样子、发一次信号；出了装配模式又按检测排法
    spyLayout.clear();
    pWs->setAssemblyMode(true);
    expect(!pWs->fieldLayout() && pWs->addButtonsShown() && pWs->cardKeys().isEmpty() && spyLayout.count() == 1, "assembly mode keeps the old look");
    pWs->setAssemblyMode(false);
    expect(pWs->fieldLayout() && !pWs->addButtonsShown() && spyLayout.count() == 2, "out of assembly mode: inspection layout again");
    // 20261104 ZJH ⑦ 关掉：回旧样子（「+」露、页签行、卡片行空）
    pWs->setFieldLayout(false);
    pump(50);
    expect(!pWs->fieldLayout() && pWs->addButtonsShown() && pWs->cardKeys().isEmpty() && pWs->readoutFields().isEmpty() && pWs->paramTabKeys().contains(QStringLiteral("imageFrom")),
           "turning it off brings the classic workspace back");
    if (g_nFails == 0) std::printf("PASS fieldws\n");
    return g_nFails;
}

// 20261104 ZJH P2 评审第 3、4 条 场景 sidepick：整页右栏的行——引用格式的文字行右键「选引用…」开工作区页签那同一个选择器，选了写进方案、一步撤销；
// 写的是摘要的行（与原值不同，如 PLC 分配表）框只读、悬停说去哪改、改不了。眼下判定 / 专家档没有引用格式的文字参数，也没有摘要行：
// 拿发送结果的「报文模板」（现场档、引用格式）造一份右栏模型摆进去，行为与将来那种行同一条路
int scenarioSidePick(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261104 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    QString strWhy;                                  // 20261104 ZJH 原因
    const QString strSend = pEd->insertTool(QStringLiteral("SendResult"), QStringLiteral("发送结果"), QStringLiteral("判定"), &strWhy);   // 20261104 ZJH 接在判定后面
    pump(100);
    expect(!strSend.isEmpty(), "insert a send result", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), strSend);
    pump(50);
    SideParamPanel* pPanel = pEd->sideParamPanel();   // 20261104 ZJH 被测
    ToolWorkspace* pWs = pEd->toolWorkspace();        // 20261104 ZJH 工作区（取报文模板那一格的模型）
    expect(pPanel && pWs && pPanel->model().bValid && pPanel->model().strNode == strSend, "the side panel shows the send result");
    if (!pPanel || !pWs) return 1;
    const WsParamTab* pTplWs = nullptr;   // 20261104 ZJH 工作区里报文模板那一格
    for (const WsParamTab& t : pWs->model().vecParams) {
        if (t.strKey == QStringLiteral("template")) pTplWs = &t;
    }
    expect(pTplWs && pTplWs->eKind == WsTabKind::Text && pTplWs->nRefFormat == static_cast<int>(qv::NodeRefFormat::Template), "the template is a reference-format text");
    if (!pTplWs) return 1;
    const WsParamTab tTpl = *pTplWs;                          // 20261104 ZJH 拷一份（工作区重给模型后指针失效）
    const QString strTplBefore = pRig->liveParam(strSend, QStringLiteral("template"));   // 20261104 ZJH 方案里此刻的模板
    // 20261104 ZJH 造右栏模型：专家组里放报文模板（引用格式）+ 一行摘要（显示「1 项 · D100–D101」、原值是 JSON）
    WsParamTab tSum;                                          // 20261104 ZJH 摘要行
    tSum.strKey = QStringLiteral("rowsSummary");
    tSum.strLabel = QStringLiteral("输出分配表");
    tSum.eKind = WsTabKind::Text;
    tSum.varValue = QString::fromUtf8(R"([{"key":"卡尺.value","format":"s32"}])");
    tSum.strValue = QString::fromUtf8("1 项 · D100–D101");
    WsSideModel m = pPanel->model();                          // 20261104 ZJH 编辑器出的那一份（发送结果的专家档）
    WsSideGroup g;                                            // 20261104 ZJH 造的一组
    g.eTier = quartz::abi::ParamTier::Expert;
    g.strTier = QStringLiteral("专家");
    g.vecRows << tTpl << tSum;
    m.vecGroups.prepend(g);
    pPanel->setModel(m, &pRig->registry);
    expect(pPanel->rowKeys().contains(QStringLiteral("template")) && pPanel->rowKeys().contains(QStringLiteral("rowsSummary")), "the made-up rows are shown",
           pPanel->rowKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ① 第 4 条：摘要行框只读、写的是摘要、悬停说去哪改；editRow 改不了
    QLineEdit* pSumEdit = pPanel->rowEditor(QStringLiteral("rowsSummary")) ? pPanel->rowEditor(QStringLiteral("rowsSummary"))->findChild<QLineEdit*>(QStringLiteral("sideText")) : nullptr;
    expect(pSumEdit && pSumEdit->isReadOnly() && pSumEdit->text() == tSum.strValue && pSumEdit->toolTip().contains(QStringLiteral("摘要")),
           "a summary row is read-only and says where to change it", pSumEdit ? pSumEdit->toolTip() : QString());
    expect(!pPanel->editRow(QStringLiteral("rowsSummary"), QStringLiteral("[]")), "a summary row cannot be edited in place");
    QLineEdit* pTplEdit = pPanel->rowEditor(QStringLiteral("template")) ? pPanel->rowEditor(QStringLiteral("template"))->findChild<QLineEdit*>(QStringLiteral("sideText")) : nullptr;
    expect(pTplEdit && pTplEdit->isReadOnly() == tTpl.bMultiLine && !pTplEdit->toolTip().contains(QStringLiteral("摘要")),
           "a row that is not a summary keeps its usual editor (read-only only when multi-line)", pTplEdit ? pTplEdit->toolTip() : QString());
    // 20261104 ZJH ② 第 3 条：引用格式的行右键有「选引用…」，别的行没有
    expect(pPanel->rowMenuTexts(QStringLiteral("template")).contains(QStringLiteral("选引用…")), "a reference row offers 选引用…",
           pPanel->rowMenuTexts(QStringLiteral("template")).join(QLatin1Char('|')));
    expect(!pPanel->rowMenuTexts(QStringLiteral("rowsSummary")).contains(QStringLiteral("选引用…")), "a plain row does not");
    // 20261104 ZJH ③ 选引用：选择器一露面就选「卡尺.value」点确定（同人点）；写进方案（模板末尾追加）、一步撤销
    auto pstrPicked = std::make_shared<QString>();   // 20261104 ZJH 选中的那一项（没弹 / 没找到 = 空）
    auto* pTimer = new QTimer();                      // 20261104 ZJH 盯框的表（处理完自删）
    auto pnLeft = std::make_shared<int>(200);         // 20261104 ZJH 最多看 200 次
    QObject::connect(pTimer, &QTimer::timeout, [pTimer, pnLeft, pstrPicked] {
        auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());   // 20261104 ZJH 此刻的模态框
        if (!pDlg && --*pnLeft > 0) return;           // 20261104 ZJH 还没来：下一拍再看
        if (pDlg) {
            if (auto* pTree = pDlg->findChild<QTreeWidget*>()) {   // 20261104 ZJH 候选树
                for (QTreeWidgetItemIterator it(pTree); *it; ++it) {
                    if ((*it)->data(0, Qt::UserRole).toString() != QStringLiteral("卡尺.value")) continue;   // 20261104 ZJH 不是它
                    pTree->setCurrentItem(*it);       // 20261104 ZJH 选中
                    *pstrPicked = QStringLiteral("卡尺.value");
                }
            }
            if (pstrPicked->isEmpty()) pDlg->reject(); // 20261104 ZJH 没找到：取消
            else pDlg->accept();                       // 20261104 ZJH 点确定
        }
        pTimer->stop();
        pTimer->deleteLater();
    });
    pTimer->start(30);
    const int nUndo0 = pEd->draftModel().undoStack()->index();   // 20261104 ZJH 撤销栈此刻的步数
    expect(pPanel->pickRef(QStringLiteral("template")), "pick a reference from the side row");
    pump(100);
    const QString strTplAfter = pRig->liveParam(strSend, QStringLiteral("template"));   // 20261104 ZJH 方案里此刻的模板
    expect(*pstrPicked == QStringLiteral("卡尺.value") && strTplAfter == strTplBefore + QStringLiteral("{卡尺.value}"),
           "the picked reference is appended to the template in the solution", strTplAfter);
    expect(pEd->draftModel().undoStack()->index() == nUndo0 + 1, "as one undo step", QString::number(pEd->draftModel().undoStack()->index() - nUndo0));
    pEd->undoRedo(true);   // 20261104 ZJH 撤一步
    pump(100);
    expect(pRig->liveParam(strSend, QStringLiteral("template")) == strTplBefore, "undo puts the template back", pRig->liveParam(strSend, QStringLiteral("template")));
    if (g_nFails == 0) std::printf("PASS sidepick\n");
    return g_nFails;
}

// 20261107 ZJH 场景 calibgrab（用户 11-07「这个内参标定不能直接相机采图做标定，alignsim 已经写好了标定板」）：标定向导第 ② 步两种板「从相机采一张」——
// 假取帧喂板图 / 空白图：每点一次进一张、存进 recipes/<工位>.calibimages（文件名不覆盖）、当场找板并在列表与图上标；能用的不足 3 张「下一步」拦下并说差几张；
// 删一张：采来的连文件删、选目录来的只去掉；选目录与采来的合并去重；产线在跑的最近一帧提示行说明、同一帧不收两次；
// 对位工位多相机时下拉列出位置表用到的相机、交给宿主的是选中那台与它的位置工位；一台藏起；没交钩子没有这一行；编码棋盘格同样
int scenarioCalibGrab(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261107 ZJH 根目录已由子进程入口设成 Paths 根（recipes 就在它下面）
    HalconView::setBufferWindowForTest(true);   // 20261107 ZJH 离屏开内存窗口（右侧图要真画得上）
    // 20261107 ZJH 读一张图（读不了交回未初始化的图，下面核）
    auto fnRead = [](const QString& strPath) {
        HalconCpp::HImage ho;   // 20261107 ZJH 读进来的图
        try { ho.ReadImage(strPath.toUtf8().constData()); } catch (HalconCpp::HException&) {}
        return ho;
    };
    const QString strExamples = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));   // 20261107 ZJH HALCON 例图目录
    QVector<HalconCpp::HImage> vecBoard;   // 20261107 ZJH 6 张畸变板图（caltab_100mm）
    for (int i = 1; i <= 6; ++i) vecBoard << fnRead(strExamples + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0')));
    bool bRead = true;   // 20261107 ZJH 6 张都读到了
    for (const HalconCpp::HImage& ho : vecBoard) if (!ho.IsInitialized()) bRead = false;
    expect(bRead, "the HALCON example board images are there", strExamples);
    if (!bRead) return g_nFails;
    const HalconCpp::HImage hoBlank = vecBoard[0].ScaleImage(0.0, 128.0);   // 20261107 ZJH 空白图（没有板）
    // 20261107 ZJH 假取帧：按队列一张张交、下一拍回（宿主那条路是异步的）；记下每次交给宿主的「相机@工位」
    struct FakeGrab {
        QVector<HalconCpp::HImage> queue;   // 20261107 ZJH 待交的帧
        bool    bFromLine = false;          // 20261107 ZJH 当成产线最近一帧交
        bool    bRepeatId = false;          // 20261107 ZJH 帧号不变（产线还没拍新的一帧）
        quint64 nFrameId = 100;             // 20261107 ZJH 帧号
        QStringList lstCalls;               // 20261107 ZJH 交给宿主的「相机@工位」
    };
    auto* pFake = new FakeGrab;   // 20261107 ZJH 故意不释放（子进程直接终止）
    auto fnFakeGrab = [pFake](const CalibGrabSource& src, std::function<void(const quartz::abi::FramePtr&, const QString&, bool)> fnDone, QString* pErr) -> bool {
        pFake->lstCalls << src.strCamera + QLatin1Char('@') + src.strStation;   // 20261107 ZJH 记下
        if (pFake->queue.isEmpty()) {                                        // 20261107 ZJH 没帧可交：当成宿主拍不了
            if (pErr) *pErr = QStringLiteral("fake camera offline");
            return false;
        }
        auto p = std::make_shared<quartz::abi::Frame>();                     // 20261107 ZJH 一帧
        p->hoImage = pFake->queue.takeFirst();                               // 20261107 ZJH 像素
        p->strCamera = src.strCamera;                                        // 20261107 ZJH 哪台相机
        p->nFrameId = pFake->bRepeatId ? pFake->nFrameId : ++pFake->nFrameId;   // 20261107 ZJH 帧号（重复 = 同一帧）
        const bool bLine = pFake->bFromLine;                                 // 20261107 ZJH 是不是产线最近一帧
        QTimer::singleShot(0, [p, fnDone, bLine] { fnDone(p, QString(), bLine); });   // 20261107 ZJH 下一拍回
        return true;
    };
    // 20261107 ZJH 换进一批待交的帧：用 swap，不用初始化列表赋值——Qt 6.10.1 的 QList 被 takeFirst 摘空过（前面留着空位）时，
    // 对不是 nothrow 构造的元素（HImage）做初始化列表赋值会断言 truncate(0)（qarraydataops.h「newSize < size」）
    auto fnFeed = [pFake](QVector<HalconCpp::HImage> vec) { pFake->queue.swap(vec); };
    CalibGrabHooks hooks;   // 20261107 ZJH 普通工位：一台相机
    hooks.vecSources = {CalibGrabSource{QStringLiteral("相机1"), QStringLiteral("工位1")}};
    hooks.fnGrab = fnFakeGrab;
    auto* pDlg = new CalibWizard(QStringLiteral("工位1"), quartz::abi::FramePtr(), QString());   // 20261107 ZJH 故意不释放
    pDlg->setGrabHooks(hooks);
    pDlg->resize(1180, 720);
    pDlg->show();
    pump(150);
    // 20261107 ZJH 按对象名找部件
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };
    auto* pHint = qobject_cast<QLabel*>(fnFind(pDlg, "calibHint"));
    auto* pTitle = qobject_cast<QLabel*>(fnFind(pDlg, "calibStepTitle"));
    auto* pCount = qobject_cast<QLabel*>(fnFind(pDlg, "calibImageCount"));
    auto* pList = qobject_cast<QListWidget*>(fnFind(pDlg, "calibShots"));
    auto* pCam = qobject_cast<QComboBox*>(fnFind(pDlg, "calibGrabCamera"));
    auto* pGrab = qobject_cast<QPushButton*>(fnFind(pDlg, "calibGrab"));
    auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
    auto* pPrev = qobject_cast<QPushButton*>(fnFind(pDlg, "calibPrev"));
    auto* pDel = qobject_cast<QPushButton*>(fnFind(pDlg, "calibShotDelete"));
    auto* pRadPlate = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModePlate"));
    auto* pBoardType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibBoardType"));   // 20261107 ZJH 板型下拉（编码棋盘格从这里选，不再是一张卡）
    auto* pType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibCamType"));
    auto* pFocus = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibFocus"));
    auto* pPix = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelUm"));
    HalconView* pView = pDlg->findChild<HalconView*>();
    const bool bWidgets = pHint && pTitle && pCount && pList && pCam && pGrab && pNext && pPrev && pDel && pRadPlate && pBoardType && pType && pFocus && pPix && pView;
    expect(bWidgets, "calib wizard widgets found by object name");
    if (!bWidgets) return g_nFails;
    // 20261107 ZJH 等宿主回帧并处理完（按钮在等帧时灰着）
    auto fnWaitGrab = [pGrab] {
        QElapsedTimer t;   // 20261107 ZJH 上限 10 s
        t.start();
        pump(30);
        while (!pGrab->isEnabled() && t.elapsed() < 10000) pump(30);
        pump(50);
    };
    // 20261107 ZJH 列表第 i 张的标记：0 未检、1 找到、2 没找到（-1 = 没这一张）
    auto fnState = [pList](int i) { return pList->item(i) ? pList->item(i)->data(Qt::UserRole + 1).toInt() : -1; };
    // 20261107 ZJH 叠加里的折线数、某色文字是否含某串
    auto fnPolys = [pView] {
        int n = 0;
        for (const quartz::abi::OverlayItem& it : pView->staticOverlays()) if (it.kind == quartz::abi::OverlayKind::Polyline) ++n;
        return n;
    };
    auto fnText = [pView](quartz::abi::OverlayColor c, const QString& s) {
        for (const quartz::abi::OverlayItem& it : pView->staticOverlays()) if (it.kind == quartz::abi::OverlayKind::Text && it.color == c && it.strText.contains(s)) return true;
        return false;
    };
    pType->setCurrentText(QStringLiteral("area_scan_polynomial"));   // 20261107 ZJH 例图配的镜头起始参数（同 TestCalibWizardLogic）
    pFocus->setValue(5.0);
    pPix->setValue(9.3);

    // 20261107 ZJH ① 标定板模式进第 ② 步：采图那一行在、一台相机下拉藏起、还没图时缩略图条不露
    pRadPlate->setChecked(true);
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 2 步")), "on the input step", pTitle->text());
    pBoardType->setCurrentIndex(pBoardType->findData(static_cast<int>(CalibBoardChoice::HalconPlate)));   // 20261108 ZJH T3：新缺省是棋盘格，例图是 HALCON 官方板（caltab_100mm）
    pump(50);
    expect(pGrab->isVisible() && pGrab->isEnabled(), "plate input step: the grab button is there");
    expect(!pCam->isVisible(), "one camera: the camera drop-down is hidden");
    expect(!pList->isVisible(), "no shots yet: the strip is hidden");

    // 20261107 ZJH ② 采三张：板、空白、板——三张进列表、三个文件在标定图文件夹、标记对
    fnFeed({vecBoard[0], hoBlank, vecBoard[1]});
    for (int i = 0; i < 3; ++i) {
        pGrab->click();
        fnWaitGrab();
    }
    const QString strDir = pDlg->calibImageDir();   // 20261107 ZJH 标定图文件夹
    expect(strDir == quartz::foundation::Paths::recipes() + QStringLiteral("/工位1.calibimages"), "the calib image folder sits next to the calib file, per station", strDir);
    const QStringList lstFiles3 = QDir(strDir).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    expect(lstFiles3.size() == 3, "three grabs, three files in the folder", lstFiles3.join(QLatin1Char(',')));
    expect(pDlg->imagePaths().size() == 3 && pList->count() == 3, "three shots in the list", pDlg->imagePaths().join(QLatin1Char(',')));
    bool bInDir = true;   // 20261107 ZJH 列表里的路径都在标定图文件夹
    for (const QString& s : pDlg->imagePaths()) if (!s.startsWith(strDir + QLatin1Char('/'))) bInDir = false;
    expect(bInDir, "the grabbed paths are in the folder", pDlg->imagePaths().join(QLatin1Char(',')));
    expect(pCount->text().startsWith(QStringLiteral("3 张")), "the count follows", pCount->text());
    expect(fnState(0) == 1 && fnState(1) == 2 && fnState(2) == 1, "the list marks found / not found / found",
           QStringLiteral("%1 %2 %3").arg(fnState(0)).arg(fnState(1)).arg(fnState(2)));
    expect(pList->item(1) && pList->item(1)->text().contains(QStringLiteral("没找到")), "the blank shot reads not found", pList->item(1) ? pList->item(1)->text() : QString());
    expect(pList->isVisible(), "with shots the strip shows under the image");
    // 20261107 ZJH 右侧显示刚采的那张（第 3 张），叠着 49 条标志点轮廓与绿字点数
    expect(pView->staticImage() && fnPolys() == 49 && fnText(quartz::abi::OverlayColor::Ok, QStringLiteral("49")), "the view shows the last grab with its marks and point count",
           QString::number(fnPolys()));

    // 20261107 ZJH ③ 能用的只有 2 张：下一步拦下、说差 1 张
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 2 步")), "short of found boards: next does not go on", pTitle->text());
    expect(pHint->text().contains(QStringLiteral("还差 1 张")), "and says how many more", pHint->text());
    // 20261107 ZJH 点空白那张：右侧换成它、一行红字写原因
    pList->setCurrentRow(1);
    pump(100);
    expect(fnPolys() == 0 && fnText(quartz::abi::OverlayColor::Ng, QStringLiteral("HALCON #")), "clicking the blank shot shows why in red");

    // 20261107 ZJH ④ 删空白那张：张数减一、采来的文件被删
    const QString strBlankFile = pDlg->imagePaths().value(1);
    pList->setCurrentRow(1);
    pDel->click();
    pump(100);
    expect(pDlg->imagePaths().size() == 2 && !pDlg->imagePaths().contains(strBlankFile), "deleting drops the shot", pDlg->imagePaths().join(QLatin1Char(',')));
    expect(!QFile::exists(strBlankFile) && QDir(strDir).entryList({QStringLiteral("*.png")}, QDir::Files).size() == 2, "and its grabbed file", strBlankFile);
    expect(pCount->text().startsWith(QStringLiteral("2 张")), "the count follows the delete", pCount->text());

    // 20261107 ZJH ⑤ 产线在跑：给的是最近一帧，提示行说明；序号接着往下排、不覆盖
    pFake->bFromLine = true;
    fnFeed({vecBoard[2]});
    pGrab->click();
    fnWaitGrab();
    expect(pDlg->imagePaths().size() == 3 && pHint->text().contains(QStringLiteral("产线在跑")), "a line frame is taken and the hint says it is the line's latest frame", pHint->text());
    const QStringList lstFiles4 = QDir(strDir).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    expect(lstFiles4.size() == 3 && lstFiles4.last().startsWith(QStringLiteral("calib_004_")), "the sequence goes on past the deleted one, nothing overwritten", lstFiles4.join(QLatin1Char(',')));
    // 20261107 ZJH 产线还没拍新的一帧（帧号没变）：不收第二次
    pFake->bRepeatId = true;
    fnFeed({vecBoard[3]});
    pGrab->click();
    fnWaitGrab();
    expect(pDlg->imagePaths().size() == 3 && pHint->text().contains(QStringLiteral("同一帧")), "the same line frame is not taken twice", pHint->text());
    pFake->bRepeatId = false;
    pFake->bFromLine = false;
    // 20261107 ZJH 当工件平面的那张已知没找到板：够 3 张也拦下、点名第几张；改回第 1 张、删掉空白那张
    auto* pRefPose = qobject_cast<QSpinBox*>(fnFind(pDlg, "calibRefPose"));
    expect(pRefPose != nullptr, "the work plane index box found by object name");
    if (pRefPose) {
        fnFeed({hoBlank});
        pGrab->click();
        fnWaitGrab();
        expect(pDlg->imagePaths().size() == 4 && fnState(3) == 2, "a fourth, blank grab", QString::number(fnState(3)));
        pRefPose->setValue(4);
        pNext->click();
        pump(100);
        expect(pTitle->text().contains(QStringLiteral("第 2 步")) && pHint->text().contains(QStringLiteral("第 4 张没找到板")),
               "a work plane image without a board is refused by name", pHint->text());
        pRefPose->setValue(1);
        pList->setCurrentRow(3);
        pDel->click();
        pump(100);
        expect(pDlg->imagePaths().size() == 3, "the blank one deleted again", pDlg->imagePaths().join(QLatin1Char(',')));
    }

    // 20261107 ZJH ⑥ 能用的够 3 张：下一步走得过去，离开输入页缩略图条藏起
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 3 步")), "three found boards: next goes on", pTitle->text() + QStringLiteral(" | ") + pHint->text());
    expect(!pList->isVisible(), "off the input step the strip hides");
    pPrev->click();
    pump(100);

    // 20261107 ZJH ⑦ 选目录：并进来（未检）、再选一次不重复；点开当场找；删选目录来的只去掉、不删用户的文件
    QTemporaryDir tmpPick;   // 20261107 ZJH 用户自己的图集目录
    vecBoard[4].WriteImage("png", 0, tmpPick.filePath(QStringLiteral("pick_a.png")).toUtf8().constData());
    vecBoard[5].WriteImage("png", 0, tmpPick.filePath(QStringLiteral("pick_b.png")).toUtf8().constData());
    QString strErr;
    expect(pDlg->addImageDirectory(tmpPick.path(), &strErr) && pDlg->imagePaths().size() == 5, "picking a folder merges its images", strErr);
    expect(fnState(3) == 0 && fnState(4) == 0, "picked images are unchecked until opened", QStringLiteral("%1 %2").arg(fnState(3)).arg(fnState(4)));
    expect(pDlg->addImageDirectory(tmpPick.path(), &strErr) && pDlg->imagePaths().size() == 5, "picking the same folder again adds nothing");
    pList->setCurrentRow(3);
    pump(150);
    expect(fnState(3) == 1, "opening a picked image finds the board on the spot", QString::number(fnState(3)));
    const QString strPicked = pDlg->imagePaths().value(4);
    pList->setCurrentRow(4);
    pDel->click();
    pump(100);
    expect(pDlg->imagePaths().size() == 4 && QFile::exists(strPicked), "removing a picked image keeps the user's file", strPicked);
    // 20261107 ZJH ⑧ 找板参数变了：标记退回未检；改回去标记回来
    pPix->setValue(9.0);
    pump(50);
    expect(fnState(0) == 0, "changing the board parameters marks the shots unchecked", QString::number(fnState(0)));
    pPix->setValue(9.3);
    pump(50);
    expect(fnState(0) == 1, "the same parameters again: the marks come back", QString::number(fnState(0)));
    // 20261107 ZJH ⑨ 宿主拍不了（交回假）：提示行说原因、按钮不卡在「在采」
    pFake->queue.clear();
    pGrab->click();
    pump(100);
    expect(pHint->text().contains(QStringLiteral("fake camera offline")) && pGrab->isEnabled(), "a refused grab says why and leaves the button usable", pHint->text());

    // 20261107 ZJH ⑩ 编码棋盘格：同一行、同一条列表；实拍板图找到（角点画成小圆）、空白图没找到
    QString strCoded;   // 20261107 ZJH 编码板实拍图（同 TestCalibWizardLogic，从 exe 目录往上找 tests_data）
    {
        QDir dir(QCoreApplication::applicationDirPath());
        for (int i = 0; i < 6 && strCoded.isEmpty(); ++i) {
            const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/calib/coded_board_01.png"));
            if (QFileInfo::exists(strTry)) strCoded = strTry;
            if (!dir.cdUp()) break;
        }
    }
    const HalconCpp::HImage hoCoded = fnRead(strCoded);
    expect(hoCoded.IsInitialized(), "the coded board image is there", strCoded);
    auto* pDlg2 = new CalibWizard(QStringLiteral("工位2"), quartz::abi::FramePtr(), QString());   // 20261107 ZJH 故意不释放
    pDlg2->setGrabHooks(hooks);
    pDlg2->resize(1180, 720);
    pDlg2->show();
    pump(150);
    auto* pRadPlate2 = qobject_cast<QRadioButton*>(fnFind(pDlg2, "calibModePlate"));   // 20261107 ZJH 「标定板」一张卡
    auto* pBoardType2 = qobject_cast<QComboBox*>(fnFind(pDlg2, "calibBoardType"));      // 20261107 ZJH 板型下拉
    auto* pPitch2 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg2, "calibCellPitch"));
    auto* pNext2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibNext"));
    auto* pGrab2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibGrab"));
    auto* pList2 = qobject_cast<QListWidget*>(fnFind(pDlg2, "calibShots"));
    HalconView* pView2 = pDlg2->findChild<HalconView*>();
    if (pRadPlate2 && pBoardType2 && pPitch2 && pNext2 && pGrab2 && pList2 && pView2 && hoCoded.IsInitialized()) {
        pRadPlate2->setChecked(true);                                                          // 20261107 ZJH 标定板
        pBoardType2->setCurrentIndex(pBoardType2->findData(static_cast<int>(CalibBoardChoice::DmChessboard)));   // 20261107 ZJH 板型选 DM 码棋盘格（原「编码棋盘格」卡）
        pPitch2->setValue(1.0);   // 20261107 ZJH 这块板是 1 mm
        pNext2->click();
        pump(100);
        expect(pGrab2->isVisible(), "coded board input step: the grab button is there too");
        fnFeed({hoCoded, hoCoded.ScaleImage(0.0, 128.0)});
        for (int i = 0; i < 2; ++i) {
            pGrab2->click();
            QElapsedTimer t;   // 20261107 ZJH 等它回（编码板检测慢一些）
            t.start();
            pump(30);
            while (!pGrab2->isEnabled() && t.elapsed() < 20000) pump(30);
            pump(50);
        }
        const int nS0 = pList2->item(0) ? pList2->item(0)->data(Qt::UserRole + 1).toInt() : -1;
        const int nS1 = pList2->item(1) ? pList2->item(1)->data(Qt::UserRole + 1).toInt() : -1;
        expect(pList2->count() == 2 && nS0 == 1 && nS1 == 2, "coded board: found / not found", QStringLiteral("%1 %2 %3").arg(pList2->count()).arg(nS0).arg(nS1));
        expect(QDir(pDlg2->calibImageDir()).entryList({QStringLiteral("*.png")}, QDir::Files).size() == 2 && pDlg2->calibImageDir().endsWith(QStringLiteral("/工位2.calibimages")),
               "coded board grabs go to their own station's folder", pDlg2->calibImageDir());
        pList2->setCurrentRow(0);
        pump(100);
        int nCircles = 0;   // 20261107 ZJH 角点小圆
        for (const quartz::abi::OverlayItem& it : pView2->staticOverlays()) if (it.kind == quartz::abi::OverlayKind::Circle) ++nCircles;
        expect(nCircles >= 4, "the coded board's corners are drawn as small circles", QString::number(nCircles));
    } else {
        expect(false, "coded board wizard widgets found");
    }

    // 20261107 ZJH ⑪ 对位工位：相机候选按位置表算，两台时下拉列出来；选第二台采，交给宿主的是第二台与它的位置工位
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("采图"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    sol.cameras.insert(QStringLiteral("相机2"), QJsonObject());
    quartz::assembly::AssemblyDef def = quartz::assembly::defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    if (def.vecPositions.size() >= 2) def.vecPositions[1].strCamera = QStringLiteral("相机2");   // 20261107 ZJH 对象1 换到相机2
    quartz::assembly::addMissingCalibPoints(&def);   // 20261107 ZJH 同新建方案框：每台相机补一个标定点（一台相机挂两个位置，下拉仍只列一次）
    quartz::assembly::AsmTableChange chg;
    expect(def.vecPositions.size() >= 2 && quartz::assembly::createAssemblyStation(&sol, QStringLiteral("对位1"), def, &chg, &strErr), "an alignment station on two cameras", strErr);
    CalibGrabHooks hooksAsm;   // 20261107 ZJH 对位工位的钩子（候选同组合根：calibGrabSources）
    hooksAsm.vecSources = calibGrabSources(sol, QStringLiteral("对位1"));
    hooksAsm.fnGrab = fnFakeGrab;
    auto* pDlg3 = new CalibWizard(QStringLiteral("对位1"), quartz::abi::FramePtr(), QString());   // 20261107 ZJH 故意不释放
    pDlg3->setGrabHooks(hooksAsm);
    pDlg3->resize(1180, 720);
    pDlg3->show();
    pump(150);
    auto* pRad3 = qobject_cast<QRadioButton*>(fnFind(pDlg3, "calibModePlate"));
    auto* pNext3 = qobject_cast<QPushButton*>(fnFind(pDlg3, "calibNext"));
    auto* pCam3 = qobject_cast<QComboBox*>(fnFind(pDlg3, "calibGrabCamera"));
    auto* pGrab3 = qobject_cast<QPushButton*>(fnFind(pDlg3, "calibGrab"));
    if (pRad3 && pNext3 && pCam3 && pGrab3) {
        pRad3->setChecked(true);
        pNext3->click();
        pump(100);
        expect(pCam3->isVisible() && pCam3->count() == 2 && pCam3->itemText(0) == QStringLiteral("相机1") && pCam3->itemText(1) == QStringLiteral("相机2"),
               "alignment station: the drop-down lists the cameras its positions use", QString::number(pCam3->count()));
        pCam3->setCurrentIndex(1);
        pFake->lstCalls.clear();
        fnFeed({vecBoard[0]});
        pGrab3->click();
        QElapsedTimer t;   // 20261107 ZJH 等它回
        t.start();
        pump(30);
        while (!pGrab3->isEnabled() && t.elapsed() < 10000) pump(30);
        pump(50);
        const QString strPosSt = quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions.value(1).strName);   // 20261107 ZJH 对象1 的位置工位
        expect(pFake->lstCalls == QStringList{QStringLiteral("相机2@") + strPosSt}, "the grab goes to the picked camera through its position station", pFake->lstCalls.join(QLatin1Char(',')));
    } else {
        expect(false, "alignment wizard widgets found");
    }

    // 20261107 ZJH ⑫ 没交钩子（旧调用）：采图那一行藏起
    auto* pDlg4 = new CalibWizard(QStringLiteral("工位9"), quartz::abi::FramePtr(), QString());   // 20261107 ZJH 故意不释放
    pDlg4->resize(1180, 720);
    pDlg4->show();
    pump(150);
    auto* pRad4 = qobject_cast<QRadioButton*>(fnFind(pDlg4, "calibModePlate"));
    auto* pNext4 = qobject_cast<QPushButton*>(fnFind(pDlg4, "calibNext"));
    auto* pGrab4 = qobject_cast<QPushButton*>(fnFind(pDlg4, "calibGrab"));
    if (pRad4 && pNext4 && pGrab4) {
        pRad4->setChecked(true);
        pNext4->click();
        pump(100);
        expect(!pGrab4->isVisible(), "no hooks: no grab row (old callers unchanged)");
    } else {
        expect(false, "hookless wizard widgets found");
    }
    return g_nFails;
}

// 20261107 ZJH 场景 calibboards（用户 11-07「要支持 AlignSim 所有的标定板，这些都是现场用到的」）：标定向导 ① 只剩一张「标定板」卡；
// ② 第一行「板型」下拉切换只露对应参数（HALCON 标准板 = 板描述文件；棋盘格 = 列数 / 行数 / 格距 / 反色 / 方向；圆点 = 再加直径比、标签换「圆心距」；
// DM 码棋盘格 = 只有格距；Halcon 风格圆点板灰着）；注入假取帧喂合成对称圆点图 → 缩略图标找到、悬停「找到 70 个圆点」、图上 70 个小圆；
// 不足 3 张拦下一步；改反色标记退回未检、改回来回来；够 3 张能下一步、当场解出标定
int scenarioCalibBoards(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261107 ZJH 根目录已由子进程入口设成 Paths 根
    HalconView::setBufferWindowForTest(true);   // 20261107 ZJH 离屏开内存窗口（右侧图要真画得上）
    // 20261107 ZJH 合成一张 AlignSim 缺省对称圆点板（10 × 7、格距 3 mm、直径比 0.5）：800×600、8 mm、板中心离镜头 16 cm，姿态 (α, β, γ)
    auto fnSynth = [](double dAlpha, double dBeta, double dGamma) {
        quartz::test::SynthCamera cam;   // 20261107 ZJH 缺省相机
        cam.dKappa = -2000.0;            // 20261107 ZJH 轻度桶形
        quartz::test::SynthPose pose;    // 20261107 ZJH 位姿
        pose.dTz = 0.16; pose.dAlpha = dAlpha; pose.dBeta = dBeta; pose.dGamma = dGamma;
        quartz::vision::CalibGridBoardSpec spec;   // 20261107 ZJH 缺省规格
        spec.dPitchMm = 3.0;
        quartz::test::SynthScene scene;  // 20261107 ZJH 轻噪声 + 屏幕边框（现场拍屏的样子）
        scene.dNoiseSigma = 1.0;
        scene.bScreenFrame = true;
        return quartz::test::renderSynthBoard(spec, cam, pose, scene, nullptr);
    };
    const HalconCpp::HImage hoBoard1 = fnSynth(5.0, -5.0, 3.0);    // 20261107 ZJH 三个姿态
    const HalconCpp::HImage hoBoard2 = fnSynth(28.0, 0.0, -4.0);
    const HalconCpp::HImage hoBoard3 = fnSynth(0.0, 28.0, 8.0);
    const HalconCpp::HImage hoBlank = hoBoard1.ScaleImage(0.0, 128.0);   // 20261107 ZJH 空白图
    // 20261107 ZJH 假取帧：按队列一张张交、下一拍回（同 calibgrab）
    auto* pQueue = new QVector<HalconCpp::HImage>;   // 20261107 ZJH 待交的帧（故意不释放，子进程直接终止）
    auto* pFrameId = new quint64(500);                // 20261107 ZJH 帧号
    CalibGrabHooks hooks;   // 20261107 ZJH 一台相机
    hooks.vecSources = {CalibGrabSource{QStringLiteral("相机1"), QStringLiteral("工位B")}};
    hooks.fnGrab = [pQueue, pFrameId](const CalibGrabSource& src, std::function<void(const quartz::abi::FramePtr&, const QString&, bool)> fnDone, QString* pErr) -> bool {
        if (pQueue->isEmpty()) { if (pErr) *pErr = QStringLiteral("fake camera offline"); return false; }   // 20261107 ZJH 没帧：拍不了
        auto p = std::make_shared<quartz::abi::Frame>();   // 20261107 ZJH 一帧
        p->hoImage = pQueue->takeFirst();                  // 20261107 ZJH 像素
        p->strCamera = src.strCamera;                      // 20261107 ZJH 哪台相机
        p->nFrameId = ++*pFrameId;                         // 20261107 ZJH 帧号
        QTimer::singleShot(0, [p, fnDone] { fnDone(p, QString(), false); });   // 20261107 ZJH 下一拍回
        return true;
    };
    auto fnFeed = [pQueue](QVector<HalconCpp::HImage> vec) { pQueue->swap(vec); };   // 20261107 ZJH 换进一批（swap，理由同 calibgrab）
    auto* pDlg = new CalibWizard(QStringLiteral("工位B"), quartz::abi::FramePtr(), QString());   // 20261107 ZJH 故意不释放
    pDlg->setGrabHooks(hooks);
    pDlg->resize(1180, 720);
    pDlg->show();
    pump(150);
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };   // 20261107 ZJH 按对象名找
    auto* pRadPlate = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModePlate"));
    auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
    auto* pTitle = qobject_cast<QLabel*>(fnFind(pDlg, "calibStepTitle"));
    auto* pHint = qobject_cast<QLabel*>(fnFind(pDlg, "calibHint"));
    auto* pType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibBoardType"));
    auto* pDescr = qobject_cast<QComboBox*>(fnFind(pDlg, "calibDescr"));   // 20261108 ZJH T3：板描述文件改成下拉（内置 22 个 + 其它文件…）
    auto* pCols = qobject_cast<QSpinBox*>(fnFind(pDlg, "calibCols"));
    auto* pRows = qobject_cast<QSpinBox*>(fnFind(pDlg, "calibRows"));
    auto* pPitch = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibCellPitch"));
    auto* pRatio = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibCircleRatio"));
    auto* pInvert = qobject_cast<QCheckBox*>(fnFind(pDlg, "calibInvert"));
    auto* pNote = qobject_cast<QLabel*>(fnFind(pDlg, "calibBoardNote"));
    auto* pCamType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibCamType"));
    auto* pFocus = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibFocus"));
    auto* pPix = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelUm"));
    auto* pGrab = qobject_cast<QPushButton*>(fnFind(pDlg, "calibGrab"));
    auto* pList = qobject_cast<QListWidget*>(fnFind(pDlg, "calibShots"));
    auto* pSolve = qobject_cast<QPushButton*>(fnFind(pDlg, "calibSolve"));
    auto* pSolveText = qobject_cast<QPlainTextEdit*>(fnFind(pDlg, "calibSolveText"));
    HalconView* pView = pDlg->findChild<HalconView*>();
    const bool bWidgets = pRadPlate && pNext && pTitle && pHint && pType && pDescr && pCols && pRows && pPitch && pRatio && pInvert && pNote && pCamType && pFocus && pPix
                          && pGrab && pList && pSolve && pSolveText && pView;
    expect(bWidgets, "calib wizard board widgets found by object name");
    if (!bWidgets) return g_nFails;
    // 20261107 ZJH ① 选模式：只剩一张「标定板」卡（编码棋盘格并进板型下拉）
    expect(fnFind(pDlg, "calibModeCoded") == nullptr, "no separate coded-board card any more");
    expect(pRadPlate->text().contains(QStringLiteral("多姿态")), "the one board card says multi-pose", pRadPlate->text());
    pCamType->setCurrentText(QStringLiteral("area_scan_division"));   // 20261107 ZJH 合成相机配的镜头起始参数
    pFocus->setValue(8.0);
    pPix->setValue(5.0);
    pRadPlate->setChecked(true);
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 2 步")), "on the input step", pTitle->text());
    // 20261107 ZJH ② 板型下拉：缺省 HALCON 标准板，只露板描述文件
    auto fnChoice = [pType] { return static_cast<CalibBoardChoice>(pType->currentData().toInt()); };   // 20261107 ZJH 当前板型
    auto fnSet = [pType](CalibBoardChoice e) { pType->setCurrentIndex(pType->findData(static_cast<int>(e))); pump(50); };   // 20261107 ZJH 选板型
    auto* pForm = qobject_cast<QFormLayout*>(pPitch->parentWidget() ? pPitch->parentWidget()->layout() : nullptr);   // 20261107 ZJH 板表单
    auto fnPitchLabel = [pForm, pPitch] {   // 20261107 ZJH 格距那一行的标签字
        auto* pLabel = pForm ? qobject_cast<QLabel*>(pForm->labelForField(pPitch)) : nullptr;
        return pLabel ? pLabel->text() : QString();
    };
    // 20261108 ZJH T3（用户 11-08 21:13）：前五项照 AlignSim「图案」下拉的顺序与字，缺省第一项棋盘格（同 AlignSim 缺省）；HALCON 官方标定板在最后、悬停说 AlignSim 里没有
    expect(pType->currentIndex() == 0 && fnChoice() == CalibBoardChoice::Chessboard, "a new wizard starts on the chessboard, the AlignSim default", pType->currentText());
    const QStringList lstAlignSim = {QStringLiteral("棋盘格"), QStringLiteral("对称圆点"), QStringLiteral("非对称圆点"), QStringLiteral("Halcon 风格圆点板"), QStringLiteral("DM 码棋盘格")};
    QStringList lstItems;   // 20261108 ZJH 下拉前五项的字
    for (int i = 0; i < 5 && i < pType->count(); ++i) lstItems << pType->itemText(i);
    expect(lstItems == lstAlignSim, "the first five board types follow AlignSim's pattern drop-down (order and words)", lstItems.join(QLatin1Char('/')));
    const int nOfficial = pType->findData(static_cast<int>(CalibBoardChoice::HalconPlate));   // 20261108 ZJH 官方板那一项
    expect(nOfficial == pType->count() - 1 && pType->itemText(nOfficial) == QStringLiteral("HALCON 官方标定板（实物板 + .descr / .cpd）")
               && pType->itemData(nOfficial, Qt::ToolTipRole).toString().contains(QStringLiteral("AlignSim 里没有")),
           "the HALCON official plate is last and its tooltip says AlignSim has no such board", nOfficial >= 0 ? pType->itemText(nOfficial) : QString());
    expect(pType->toolTip().contains(QStringLiteral("Halcon 风格圆点板 → Halcon 风格圆点板")), "the drop-down tooltip maps AlignSim's pattern names", pType->toolTip());
    fnSet(CalibBoardChoice::HalconPlate);   // 20261108 ZJH 官方板：只露板描述文件
    expect(pDescr->isVisible() && !pCols->isVisible() && !pRows->isVisible() && !pPitch->isVisible() && !pRatio->isVisible() && !pInvert->isVisible() && !pNote->isVisible(),
           "HALCON plate: only the description file row shows");
    auto* pModel = qobject_cast<QStandardItemModel*>(pType->model());   // 20261107 ZJH 下拉的模型
    const int nHc = pType->findData(static_cast<int>(CalibBoardChoice::HalconCircle));   // 20261107 ZJH Halcon 风格圆点板那一项
    // 20261107 ZJH T2：Halcon 风格圆点板接上了——不再灰着、字里也没有「下一版」
    expect(pType->count() == 6 && nHc >= 0 && pModel && pModel->item(nHc) && pModel->item(nHc)->isEnabled() && pType->itemText(nHc) == QStringLiteral("Halcon 风格圆点板"),
           "six board types; the Halcon-style dot board is selectable (T2)", QString::number(pType->count()) + QStringLiteral(" | ") + (nHc >= 0 ? pType->itemText(nHc) : QString()));
    // 20261107 ZJH 棋盘格：列数 / 行数 / 格距 / 反色 / 方向，没有直径比、没有板描述文件
    fnSet(CalibBoardChoice::Chessboard);
    expect(!pDescr->isVisible() && pCols->isVisible() && pRows->isVisible() && pPitch->isVisible() && !pRatio->isVisible() && pInvert->isVisible() && pNote->isVisible(),
           "chessboard: cols / rows / pitch / invert / direction note");
    expect(fnPitchLabel() == QStringLiteral("格距") && pNote->text().contains(QStringLiteral("左上角")), "chessboard pitch reads 格距 and the note names the top-left square",
           fnPitchLabel() + QStringLiteral(" | ") + pNote->text());
    expect(pCols->value() == 10 && pRows->value() == 7 && std::fabs(pRatio->value() - 0.5) < 1e-9 && !pInvert->isChecked(), "defaults match AlignSim (10 x 7, ratio 0.5)");
    expect(pCols->toolTip().contains(QStringLiteral("方格数")) && pCols->toolTip().contains(QStringLiteral("每行圆数")), "the cols tooltip says squares for chessboards and circles per row for dots", pCols->toolTip());
    // 20261107 ZJH 对称圆点：再加直径比，标签换「圆心距」，方向说「最靠左上」
    fnSet(CalibBoardChoice::CircleSymmetric);
    expect(pCols->isVisible() && pRows->isVisible() && pPitch->isVisible() && pRatio->isVisible() && pInvert->isVisible() && !pDescr->isVisible(), "symmetric dots: ratio shows too");
    expect(fnPitchLabel() == QStringLiteral("圆心距") && pNote->text().contains(QStringLiteral("最靠左上")), "dot pitch reads 圆心距 and the note states the top-left rule",
           fnPitchLabel() + QStringLiteral(" | ") + pNote->text());
    // 20261107 ZJH 非对称圆点：同上，方向说自带
    fnSet(CalibBoardChoice::CircleAsymmetric);
    expect(pRatio->isVisible() && pNote->text().contains(QStringLiteral("自带方向")), "asymmetric dots: the note says it carries its own direction", pNote->text());
    // 20261107 ZJH T2 Halcon 风格圆点板：列数 / 行数 / 圆心距 / 直径比 / 反色 / 方向（说定向三角），没有板描述文件（.descr 按 gen_caltab 参数自己生成）
    fnSet(CalibBoardChoice::HalconCircle);
    expect(fnChoice() == CalibBoardChoice::HalconCircle && pCols->isVisible() && pRows->isVisible() && pPitch->isVisible() && pRatio->isVisible() && pInvert->isVisible()
               && pNote->isVisible() && !pDescr->isVisible(), "Halcon-style dots: cols / rows / pitch / ratio / invert / note, no description file row");
    expect(fnPitchLabel() == QStringLiteral("圆心距") && pNote->text().contains(QStringLiteral("定向三角")), "Halcon-style pitch reads 圆心距 and the note names the orientation triangle",
           fnPitchLabel() + QStringLiteral(" | ") + pNote->text());
    // 20261107 ZJH DM 码棋盘格：只有格距（同原「编码棋盘格」）
    fnSet(CalibBoardChoice::DmChessboard);
    expect(pPitch->isVisible() && !pCols->isVisible() && !pRows->isVisible() && !pRatio->isVisible() && !pInvert->isVisible() && !pNote->isVisible() && !pDescr->isVisible(),
           "DM chessboard: only the pitch row (as the old coded board)");
    // 20261107 ZJH ③ 对称圆点、格距 3 mm：采一张板 + 一张空白——找到 / 没找到，悬停「找到 70 个圆点」，图上 70 个小圆 + 绿字
    fnSet(CalibBoardChoice::CircleSymmetric);
    pPitch->setValue(3.0);
    pump(50);
    auto fnWaitGrab = [pGrab] {   // 20261107 ZJH 等宿主回帧并处理完
        QElapsedTimer t;
        t.start();
        pump(30);
        while (!pGrab->isEnabled() && t.elapsed() < 20000) pump(30);
        pump(50);
    };
    auto fnState = [pList](int i) { return pList->item(i) ? pList->item(i)->data(Qt::UserRole + 1).toInt() : -1; };   // 20261107 ZJH 第 i 张的标记
    fnFeed({hoBoard1, hoBlank});
    for (int i = 0; i < 2; ++i) { pGrab->click(); fnWaitGrab(); }
    expect(pList->count() == 2 && fnState(0) == 1 && fnState(1) == 2, "dot board found, blank not found", QStringLiteral("%1 %2 %3").arg(pList->count()).arg(fnState(0)).arg(fnState(1)));
    expect(pList->item(0) && pList->item(0)->toolTip().contains(QStringLiteral("找到 70 个圆点")), "the thumbnail tooltip reads 70 dots found", pList->item(0) ? pList->item(0)->toolTip() : QString());
    pList->setCurrentRow(0);
    pump(100);
    int nCircles = 0;    // 20261107 ZJH 图上的小圆
    bool bText = false;  // 20261107 ZJH 绿字写着 70
    for (const quartz::abi::OverlayItem& it : pView->staticOverlays()) {
        if (it.kind == quartz::abi::OverlayKind::Circle) ++nCircles;
        if (it.kind == quartz::abi::OverlayKind::Text && it.color == quartz::abi::OverlayColor::Ok && it.strText.contains(QStringLiteral("70"))) bText = true;
    }
    expect(nCircles == 70 && bText, "the view marks the 70 dots and says so in green", QString::number(nCircles));
    // 20261107 ZJH 板型换成非对称圆点：标记退回未检；点开这张按新板型当场找——对称板排不成非对称的样子，没找到；换回对称圆点，标记回来
    fnSet(CalibBoardChoice::CircleAsymmetric);
    expect(fnState(0) == 0, "switching the board type marks the shots unchecked", QString::number(fnState(0)));
    pList->setCurrentRow(1);
    pump(50);
    pList->setCurrentRow(0);
    pump(100);
    expect(fnState(0) == 2 && pList->item(0) && pList->item(0)->toolTip().contains(QStringLiteral("非对称圆点")), "opened as an asymmetric board the symmetric shot is not found, and says the layout does not fit",
           pList->item(0) ? pList->item(0)->toolTip() : QString());
    fnSet(CalibBoardChoice::CircleSymmetric);   // 20261107 ZJH 换回对称圆点：这张最后是按非对称找的，算未检；点开按对称重找、找到
    expect(fnState(0) == 0, "back to symmetric dots: the shot last checked as asymmetric is unchecked", QString::number(fnState(0)));
    pList->setCurrentRow(1);
    pump(50);
    pList->setCurrentRow(0);
    pump(100);
    expect(fnState(0) == 1, "opened again as symmetric dots: found", QString::number(fnState(0)));
    // 20261107 ZJH ④ 只有 2 张（能用的 1 张）：下一步拦下、说至少要 3 张
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 2 步")) && pHint->text().contains(QStringLiteral("至少要 3 张")), "short of boards: next blocked, says at least 3", pHint->text());
    // 20261107 ZJH ⑤ 改反色：按新参数算未检；改回来标记回来（找板参数口径含板型参数）
    pInvert->setChecked(true);
    pump(50);
    expect(fnState(0) == 0, "toggling invert marks the shots unchecked", QString::number(fnState(0)));
    pInvert->setChecked(false);
    pump(50);
    expect(fnState(0) == 1, "back to the same parameters: the mark comes back", QString::number(fnState(0)));
    // 20261107 ZJH ⑥ 再采两个姿态：够 3 张能下一步；当场解出标定（摘要说检出 3 张）
    fnFeed({hoBoard2, hoBoard3});
    for (int i = 0; i < 2; ++i) { pGrab->click(); fnWaitGrab(); }
    expect(fnState(2) == 1 && fnState(3) == 1, "the two tilted shots are found", QStringLiteral("%1 %2").arg(fnState(2)).arg(fnState(3)));
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 3 步")), "three found boards: next goes on", pTitle->text() + QStringLiteral(" | ") + pHint->text());
    pSolve->click();
    pump(200);
    expect(pSolveText->toPlainText().contains(QStringLiteral("检出标定板：3 张")), "the solve runs on the dot board shots", pSolveText->toPlainText());
    return g_nFails;
}

// 20261107 ZJH T2 场景 calibboards2（用户 11-07「要支持 AlignSim 所有的标定板」第二段）：DM 码棋盘格（AlignSim 口径、格距 2.5 mm）与 Halcon 风格圆点板
// 都能从相机采——缩略图标找到、悬停说点数并补一句（DM：码坐标按格坐标读；Halcon 风格：find_calib_object 找到）、图上画点；
// Halcon 风格圆点板找板口径含镜头参数（find_calib_object 用起始内参），改焦距标记退回未检、改回来回来；三张 Halcon 风格板能下一步、当场解出
int scenarioCalibBoards2(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261107 ZJH 根目录已由子进程入口设成 Paths 根
    HalconView::setBufferWindowForTest(true);   // 20261107 ZJH 离屏开内存窗口（右侧图要真画得上）
    // 20261107 ZJH DM 码棋盘格合成图：16 × 12 格、格距 2.5、AlignSim 口径；1280×960、12 mm、4.8 µm（模块约 5 px）
    auto fnDm = [](double dAlpha, double dBeta) {
        quartz::test::SynthCamera cam;   // 20261107 ZJH 相机
        cam.dFocusM = 0.012; cam.dKappa = -1500.0; cam.dSx = cam.dSy = 4.8e-6; cam.dCx = 645.0; cam.dCy = 478.0; cam.nWidth = 1280; cam.nHeight = 960;
        quartz::test::SynthPose pose;    // 20261107 ZJH 位姿
        pose.dTz = 0.11; pose.dAlpha = dAlpha; pose.dBeta = dBeta; pose.dGamma = 3.0;
        quartz::test::SynthScene scene;  // 20261107 ZJH 轻噪声
        scene.dNoiseSigma = 1.0;
        return quartz::test::renderSynthDmBoard(quartz::test::SynthDmBoard(), cam, pose, scene, nullptr);
    };
    // 20261107 ZJH Halcon 风格圆点板合成图：10 × 7、圆心距 3 mm、直径比 0.5（AlignSim 画法）；800×600、8 mm、5 µm
    auto fnHc = [](double dAlpha, double dBeta, double dGamma) {
        quartz::test::SynthCamera cam;   // 20261107 ZJH 缺省相机
        cam.dKappa = -2000.0;            // 20261107 ZJH 轻度桶形
        quartz::test::SynthPose pose;    // 20261107 ZJH 位姿
        pose.dTz = 0.16; pose.dAlpha = dAlpha; pose.dBeta = dBeta; pose.dGamma = dGamma;
        quartz::vision::CalibGridBoardSpec spec;   // 20261107 ZJH 规格
        spec.eType = quartz::vision::CalibGridBoardType::HalconCircle;
        spec.dPitchMm = 3.0;
        quartz::test::SynthScene scene;  // 20261107 ZJH 轻噪声 + 屏幕边框
        scene.dNoiseSigma = 1.0;
        scene.bScreenFrame = true;
        return quartz::test::renderSynthBoard(spec, cam, pose, scene, nullptr);
    };
    const HalconCpp::HImage hoDm = fnDm(6.0, -4.0);                 // 20261107 ZJH DM 码棋盘格一张
    const HalconCpp::HImage hoBlank = hoDm.ScaleImage(0.0, 128.0);  // 20261107 ZJH 空白图
    const HalconCpp::HImage hoHc1 = fnHc(5.0, -5.0, 3.0);           // 20261107 ZJH Halcon 风格圆点板三个姿态
    const HalconCpp::HImage hoHc2 = fnHc(28.0, 0.0, -4.0);
    const HalconCpp::HImage hoHc3 = fnHc(0.0, 28.0, 183.0);         // 20261107 ZJH 第三张倒过来（三角在右下）
    auto* pQueue = new QVector<HalconCpp::HImage>;   // 20261107 ZJH 待交的帧（故意不释放，子进程直接终止）
    auto* pFrameId = new quint64(700);                // 20261107 ZJH 帧号
    CalibGrabHooks hooks;   // 20261107 ZJH 一台相机
    hooks.vecSources = {CalibGrabSource{QStringLiteral("相机1"), QStringLiteral("工位B")}};
    hooks.fnGrab = [pQueue, pFrameId](const CalibGrabSource& src, std::function<void(const quartz::abi::FramePtr&, const QString&, bool)> fnDone, QString* pErr) -> bool {
        if (pQueue->isEmpty()) { if (pErr) *pErr = QStringLiteral("fake camera offline"); return false; }   // 20261107 ZJH 没帧：拍不了
        auto pFrame = std::make_shared<quartz::abi::Frame>();   // 20261107 ZJH 一帧
        pFrame->hoImage = pQueue->takeFirst();
        pFrame->strCamera = src.strCamera;
        pFrame->nFrameId = ++*pFrameId;
        QTimer::singleShot(0, [pFrame, fnDone] { fnDone(pFrame, QString(), false); });   // 20261107 ZJH 下一拍回
        return true;
    };
    auto fnFeed = [pQueue](QVector<HalconCpp::HImage> vec) { pQueue->swap(vec); };   // 20261107 ZJH 换进一批
    auto* pDlg = new CalibWizard(QStringLiteral("工位B"), quartz::abi::FramePtr(), QString());   // 20261107 ZJH 故意不释放
    pDlg->setGrabHooks(hooks);
    pDlg->resize(1180, 720);
    pDlg->show();
    pump(150);
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };   // 20261107 ZJH 按对象名找
    auto* pRadPlate = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModePlate"));
    auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
    auto* pTitle = qobject_cast<QLabel*>(fnFind(pDlg, "calibStepTitle"));
    auto* pType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibBoardType"));
    auto* pPitch = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibCellPitch"));
    auto* pCamType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibCamType"));
    auto* pFocus = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibFocus"));
    auto* pPix = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelUm"));
    auto* pRefPose = qobject_cast<QSpinBox*>(fnFind(pDlg, "calibRefPose"));
    auto* pGrab = qobject_cast<QPushButton*>(fnFind(pDlg, "calibGrab"));
    auto* pList = qobject_cast<QListWidget*>(fnFind(pDlg, "calibShots"));
    auto* pSolve = qobject_cast<QPushButton*>(fnFind(pDlg, "calibSolve"));
    auto* pSolveText = qobject_cast<QPlainTextEdit*>(fnFind(pDlg, "calibSolveText"));
    HalconView* pView = pDlg->findChild<HalconView*>();
    const bool bWidgets = pRadPlate && pNext && pTitle && pType && pPitch && pCamType && pFocus && pPix && pRefPose && pGrab && pList && pSolve && pSolveText && pView;
    expect(bWidgets, "calib wizard widgets found by object name");
    if (!bWidgets) return g_nFails;
    pCamType->setCurrentText(QStringLiteral("area_scan_division"));   // 20261107 ZJH Halcon 风格板合成相机的镜头标称
    pFocus->setValue(8.0);
    pPix->setValue(5.0);
    pRadPlate->setChecked(true);
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 2 步")), "on the input step", pTitle->text());
    auto fnSet = [pType](CalibBoardChoice e) { pType->setCurrentIndex(pType->findData(static_cast<int>(e))); pump(50); };   // 20261107 ZJH 选板型
    auto fnWaitGrab = [pGrab] {   // 20261107 ZJH 等宿主回帧并处理完
        QElapsedTimer t;
        t.start();
        pump(30);
        while (!pGrab->isEnabled() && t.elapsed() < 30000) pump(30);
        pump(50);
    };
    auto fnState = [pList](int i) { return pList->item(i) ? pList->item(i)->data(Qt::UserRole + 1).toInt() : -1; };   // 20261107 ZJH 第 i 张的标记
    auto fnTip = [pList](int i) { return pList->item(i) ? pList->item(i)->toolTip() : QString(); };                     // 20261107 ZJH 第 i 张的悬停
    auto fnMarks = [pView](int* pnCircles, bool* pbOkText, const QString& strNum) {   // 20261107 ZJH 图上的小圆数、绿字里有没有点数
        *pnCircles = 0;
        *pbOkText = false;
        for (const quartz::abi::OverlayItem& it : pView->staticOverlays()) {
            if (it.kind == quartz::abi::OverlayKind::Circle) ++*pnCircles;
            if (it.kind == quartz::abi::OverlayKind::Text && it.color == quartz::abi::OverlayColor::Ok && it.strText.contains(strNum)) *pbOkText = true;
        }
    };
    // 20261107 ZJH ① DM 码棋盘格、格距 2.5：采一张板 + 一张空白——板找到（悬停说角点、补「格坐标」），空白没找到；图上画出角点
    fnSet(CalibBoardChoice::DmChessboard);
    pPitch->setValue(2.5);
    pump(50);
    fnFeed({hoDm, hoBlank});
    for (int i = 0; i < 2; ++i) { pGrab->click(); fnWaitGrab(); }
    expect(pList->count() == 2 && fnState(0) == 1 && fnState(1) == 2, "DM board found, blank not found", QStringLiteral("%1 %2 %3").arg(pList->count()).arg(fnState(0)).arg(fnState(1)));
    expect(fnTip(0).contains(QStringLiteral("个角点")) && fnTip(0).contains(QStringLiteral("格坐标")), "the DM thumbnail tooltip reads the corner count and says the codes are grid coordinates", fnTip(0));
    pList->setCurrentRow(0);
    pump(100);
    int nCircles = 0;    // 20261107 ZJH 图上的小圆
    bool bText = false;  // 20261107 ZJH 绿字
    fnMarks(&nCircles, &bText, QStringLiteral("个角点"));
    expect(nCircles >= 90 && bText, "the view marks the DM corners and says so in green", QString::number(nCircles));
    // 20261107 ZJH ② 换 Halcon 风格圆点板、圆心距 3：前两张按新口径算未检；采三张——都找到，悬停说 70 个圆点、补「find_calib_object」
    fnSet(CalibBoardChoice::HalconCircle);
    pPitch->setValue(3.0);
    pump(50);
    expect(fnState(0) == 0 && fnState(1) == 0, "switching to the Halcon-style board marks the DM shots unchecked", QStringLiteral("%1 %2").arg(fnState(0)).arg(fnState(1)));
    fnFeed({hoHc1, hoHc2, hoHc3});
    for (int i = 0; i < 3; ++i) { pGrab->click(); fnWaitGrab(); }
    expect(pList->count() == 5 && fnState(2) == 1 && fnState(3) == 1 && fnState(4) == 1, "the three Halcon-style shots are found",
           QStringLiteral("%1 | %2 %3 %4").arg(pList->count()).arg(fnState(2)).arg(fnState(3)).arg(fnState(4)));
    expect(fnTip(2).contains(QStringLiteral("找到 70 个圆点")) && fnTip(2).contains(QStringLiteral("find_calib_object")),
           "the Halcon-style tooltip reads 70 dots and names find_calib_object", fnTip(2));
    expect(fnTip(4).contains(QStringLiteral("找到 70 个圆点")), "the upside-down Halcon-style shot is found too", fnTip(4));
    pList->setCurrentRow(2);
    pump(100);
    fnMarks(&nCircles, &bText, QStringLiteral("70"));
    expect(nCircles == 70 && bText, "the view marks the 70 dots of the Halcon-style board and says so in green", QString::number(nCircles));
    // 20261107 ZJH ③ 找板口径含镜头参数：改焦距 → 未检；改回来 → 标记回来
    pFocus->setValue(12.0);
    pump(50);
    expect(fnState(2) == 0, "changing the focus marks the Halcon-style shots unchecked (find_calib_object starts from it)", QString::number(fnState(2)));
    pFocus->setValue(8.0);
    pump(50);
    expect(fnState(2) == 1, "back to the same focus: the mark comes back", QString::number(fnState(2)));
    // 20261107 ZJH ④ 第 3 张当工件平面（前两张是 DM 码棋盘格的图，不是这块板）；下一步、当场解出（三张 Halcon 风格板检出）
    pRefPose->setValue(3);
    pump(30);
    pNext->click();
    pump(100);
    expect(pTitle->text().contains(QStringLiteral("第 3 步")), "three found Halcon-style boards: next goes on", pTitle->text());
    pSolve->click();
    pump(200);
    expect(pSolveText->toPlainText().contains(QStringLiteral("检出标定板：3 张")), "the solve runs on the three Halcon-style shots", pSolveText->toPlainText());
    return g_nFails;
}

// 20261108 ZJH T3 场景 calibrecog（用户 11-08 21:03「还是不行」：AlignSim 的 Halcon 风格圆点板 10×7，向导板型停在 HALCON 官方板 → #8404；
// 用户拍的：认出板型后直接改好，不要按钮）：
// ① 板型停在 HALCON 官方标定板（列行先填成 8×5）：选目录载入一张 Halcon 风格板（未检）、再假取帧喂一张 → 没找到、认出 Halcon 风格 10×7 →
//    下拉变 Halcon 风格圆点板、列行 10×7、刚采的与载入的都按新板型重找成「找到 70 个」、提示行「已改好」；
// ② 先按对称圆点采到一张能用的、再喂一张 Halcon 风格 8×5 → 不改板型、提示「不是同一块板？」；
// ③ 板描述文件下拉：内置 22 个 + 「其它文件…」、缺省 caltab_100mm；打开已有标定（老 plate 标定记 caltab_30mm.descr / 无码规则板记「对称圆点 8×5」）照记的还原，不被新缺省棋盘格冲掉
int scenarioCalibRecog(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261108 ZJH 根目录已由子进程入口设成 Paths 根（recipes 就在它下面）
    HalconView::setBufferWindowForTest(true);   // 20261108 ZJH 离屏开内存窗口
    // 20261108 ZJH 合成板图：800×600、8 mm、5 µm、轻度桶形，板中心离镜头 16 cm（同 calibboards2）
    auto fnBoard = [](quartz::vision::CalibGridBoardType eType, int nCols, int nRows, double dAlpha, double dBeta) {
        quartz::test::SynthCamera cam;   // 20261108 ZJH 缺省相机
        cam.dKappa = -2000.0;            // 20261108 ZJH 轻度桶形
        quartz::test::SynthPose pose;    // 20261108 ZJH 位姿
        pose.dTz = 0.16; pose.dAlpha = dAlpha; pose.dBeta = dBeta; pose.dGamma = 3.0;
        quartz::vision::CalibGridBoardSpec spec;   // 20261108 ZJH 规格
        spec.eType = eType;
        spec.nCols = nCols;
        spec.nRows = nRows;
        spec.dPitchMm = 3.0;
        quartz::test::SynthScene scene;  // 20261108 ZJH 轻噪声 + 屏幕边框
        scene.dNoiseSigma = 1.0;
        scene.bScreenFrame = true;
        return quartz::test::renderSynthBoard(spec, cam, pose, scene, nullptr);
    };
    const HalconCpp::HImage hoHc1 = fnBoard(quartz::vision::CalibGridBoardType::HalconCircle, 10, 7, 5.0, -5.0);    // 20261108 ZJH Halcon 风格 10×7 两个姿态
    const HalconCpp::HImage hoHc2 = fnBoard(quartz::vision::CalibGridBoardType::HalconCircle, 10, 7, 26.0, 0.0);
    const HalconCpp::HImage hoSym = fnBoard(quartz::vision::CalibGridBoardType::CircleSymmetric, 10, 7, 5.0, -5.0); // 20261108 ZJH 对称圆点 10×7
    const HalconCpp::HImage hoHc85 = fnBoard(quartz::vision::CalibGridBoardType::HalconCircle, 8, 5, 5.0, -5.0);   // 20261108 ZJH Halcon 风格 8×5（另一块板）
    // 20261108 ZJH 假取帧：按队列一张张交、下一拍回（同 calibboards）
    auto* pQueue = new QVector<HalconCpp::HImage>;   // 20261108 ZJH 待交的帧（故意不释放，子进程直接终止）
    auto* pFrameId = new quint64(900);                // 20261108 ZJH 帧号
    CalibGrabHooks hooks;   // 20261108 ZJH 一台相机
    hooks.vecSources = {CalibGrabSource{QStringLiteral("相机1"), QStringLiteral("工位R")}};
    hooks.fnGrab = [pQueue, pFrameId](const CalibGrabSource& src, std::function<void(const quartz::abi::FramePtr&, const QString&, bool)> fnDone, QString* pErr) -> bool {
        if (pQueue->isEmpty()) { if (pErr) *pErr = QStringLiteral("fake camera offline"); return false; }   // 20261108 ZJH 没帧：拍不了
        auto pFrame = std::make_shared<quartz::abi::Frame>();   // 20261108 ZJH 一帧
        pFrame->hoImage = pQueue->takeFirst();
        pFrame->strCamera = src.strCamera;
        pFrame->nFrameId = ++*pFrameId;
        QTimer::singleShot(0, [pFrame, fnDone] { fnDone(pFrame, QString(), false); });   // 20261108 ZJH 下一拍回
        return true;
    };
    auto fnFeed = [pQueue](QVector<HalconCpp::HImage> vec) { pQueue->swap(vec); };   // 20261108 ZJH 换进一批（swap，理由同 calibgrab）
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };   // 20261108 ZJH 按对象名找
    // 20261108 ZJH 开一个向导、选标定板、镜头填合成相机的标称、进第 ② 步；交回向导（故意不释放）
    auto fnOpen = [&hooks](const QString& strStation, const QString& strExisting) {
        auto* pDlg = new CalibWizard(strStation, quartz::abi::FramePtr(), strExisting);
        pDlg->setGrabHooks(hooks);
        pDlg->resize(1180, 720);
        pDlg->show();
        pump(150);
        return pDlg;
    };
    // ---------------------------------------------------------------- ①
    auto* pDlg = fnOpen(QStringLiteral("工位R"), QString());
    auto* pRadPlate = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModePlate"));
    auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
    auto* pHint = qobject_cast<QLabel*>(fnFind(pDlg, "calibHint"));
    auto* pType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibBoardType"));
    auto* pDescr = qobject_cast<QComboBox*>(fnFind(pDlg, "calibDescr"));
    auto* pCols = qobject_cast<QSpinBox*>(fnFind(pDlg, "calibCols"));
    auto* pRows = qobject_cast<QSpinBox*>(fnFind(pDlg, "calibRows"));
    auto* pPitch = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibCellPitch"));
    auto* pCamType = qobject_cast<QComboBox*>(fnFind(pDlg, "calibCamType"));
    auto* pFocus = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibFocus"));
    auto* pPix = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelUm"));
    auto* pGrab = qobject_cast<QPushButton*>(fnFind(pDlg, "calibGrab"));
    auto* pList = qobject_cast<QListWidget*>(fnFind(pDlg, "calibShots"));
    const bool bWidgets = pRadPlate && pNext && pHint && pType && pDescr && pCols && pRows && pPitch && pCamType && pFocus && pPix && pGrab && pList;
    expect(bWidgets, "calib wizard widgets found by object name");
    if (!bWidgets) return g_nFails;
    // 20261108 ZJH 新开向导：缺省板型棋盘格（同 AlignSim 缺省）；板描述文件下拉 = 内置 22 个 + 「其它文件…」，缺省 caltab_100mm、字带一句人话
    expect(static_cast<CalibBoardChoice>(pType->currentData().toInt()) == CalibBoardChoice::Chessboard, "a new wizard starts on the chessboard (AlignSim default)", pType->currentText());
    expect(pDescr->count() == 23 && pDescr->itemText(22) == QStringLiteral("其它文件…") && pDescr->currentData().toString() == QStringLiteral("${APPDIR}/calib/caltab_100mm.descr")
               && pDescr->currentText().startsWith(QStringLiteral("caltab_100mm.descr（7×7 圆点")),
           "the description drop-down lists the 22 built-in files plus 'other file', defaulting to caltab_100mm", pDescr->currentText() + QStringLiteral(" | ") + QString::number(pDescr->count()));
    pCamType->setCurrentText(QStringLiteral("area_scan_division"));   // 20261108 ZJH 合成相机的镜头标称
    pFocus->setValue(8.0);
    pPix->setValue(5.0);
    pRadPlate->setChecked(true);
    pNext->click();
    pump(100);
    pCols->setValue(8);    // 20261108 ZJH 列行先填成别的：认出来要改成 10×7
    pRows->setValue(5);
    pPitch->setValue(3.0);
    pType->setCurrentIndex(pType->findData(static_cast<int>(CalibBoardChoice::HalconPlate)));   // 20261108 ZJH 板型停在 HALCON 官方标定板（用户现场的样子）
    pump(50);
    auto fnWaitGrab = [pGrab] {   // 20261108 ZJH 等宿主回帧并处理完
        QElapsedTimer t;
        t.start();
        pump(30);
        while (!pGrab->isEnabled() && t.elapsed() < 30000) pump(30);
        pump(50);
    };
    auto fnState = [pList](int i) { return pList->item(i) ? pList->item(i)->data(Qt::UserRole + 1).toInt() : -1; };   // 20261108 ZJH 第 i 张的标记
    auto fnTip = [pList](int i) { return pList->item(i) ? pList->item(i)->toolTip() : QString(); };                     // 20261108 ZJH 第 i 张的悬停
    // 20261108 ZJH 选目录载入一张（未检，不找板也不认板型）
    QTemporaryDir tmpPick;
    hoHc2.WriteImage("png", 0, tmpPick.filePath(QStringLiteral("hc_tilt.png")).toUtf8().constData());
    QString strErr;
    expect(pDlg->addImageDirectory(tmpPick.path(), &strErr) && pList->count() == 1 && fnState(0) == 0, "a picked image waits unchecked", strErr);
    // 20261108 ZJH 采一张 Halcon 风格板：按官方板没找到 → 认出 Halcon 风格 10×7 → 直接改好、全部重找
    fnFeed({hoHc1});
    pGrab->click();
    fnWaitGrab();
    const CalibBoardChoice eNow = static_cast<CalibBoardChoice>(pType->currentData().toInt());   // 20261108 ZJH 下拉此刻的板型
    expect(eNow == CalibBoardChoice::HalconCircle && pCols->value() == 10 && pRows->value() == 7, "recognised: the drop-down turns to the Halcon-style dot board, 10 x 7",
           pType->currentText() + QStringLiteral(" %1x%2").arg(pCols->value()).arg(pRows->value()));
    expect(pList->count() == 2 && fnState(1) == 1 && fnTip(1).contains(QStringLiteral("找到 70 个")), "the grabbed shot is marked found with 70 dots", fnTip(1));
    expect(fnState(0) == 1 && fnTip(0).contains(QStringLiteral("找到 70 个")), "the picked shot is found again with the new board type", fnTip(0));
    expect(pHint->text().contains(QStringLiteral("已改好")) && pHint->text().contains(QStringLiteral("Halcon 风格圆点板 10×7")) && pHint->text().contains(QStringLiteral("HALCON 官方标定板")),
           "the hint says the board was recognised and fixed", pHint->text());
    expect(pPitch->isVisible() && std::fabs(pPitch->value() - 3.0) < 1e-9 && pHint->text().contains(QStringLiteral("格距请照板上标称填")), "the pitch is kept and the hint asks for the nominal pitch", pHint->text());
    // ---------------------------------------------------------------- ②
    auto* pDlg2 = fnOpen(QStringLiteral("工位S"), QString());
    auto* pRad2 = qobject_cast<QRadioButton*>(fnFind(pDlg2, "calibModePlate"));
    auto* pNext2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibNext"));
    auto* pHint2 = qobject_cast<QLabel*>(fnFind(pDlg2, "calibHint"));
    auto* pType2 = qobject_cast<QComboBox*>(fnFind(pDlg2, "calibBoardType"));
    auto* pCols2 = qobject_cast<QSpinBox*>(fnFind(pDlg2, "calibCols"));
    auto* pPitch2 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg2, "calibCellPitch"));
    auto* pCam2 = qobject_cast<QComboBox*>(fnFind(pDlg2, "calibCamType"));
    auto* pFocus2 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg2, "calibFocus"));
    auto* pPix2 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg2, "calibPixelUm"));
    auto* pGrab2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibGrab"));
    auto* pList2 = qobject_cast<QListWidget*>(fnFind(pDlg2, "calibShots"));
    const bool bWidgets2 = pRad2 && pNext2 && pHint2 && pType2 && pCols2 && pPitch2 && pCam2 && pFocus2 && pPix2 && pGrab2 && pList2;
    expect(bWidgets2, "second wizard widgets found by object name");
    if (!bWidgets2) return g_nFails;
    pCam2->setCurrentText(QStringLiteral("area_scan_division"));
    pFocus2->setValue(8.0);
    pPix2->setValue(5.0);
    pRad2->setChecked(true);
    pNext2->click();
    pump(100);
    pType2->setCurrentIndex(pType2->findData(static_cast<int>(CalibBoardChoice::CircleSymmetric)));   // 20261108 ZJH 对称圆点 10×7、圆心距 3
    pPitch2->setValue(3.0);
    pump(50);
    auto fnWaitGrab2 = [pGrab2] {   // 20261108 ZJH 等宿主回帧并处理完
        QElapsedTimer t;
        t.start();
        pump(30);
        while (!pGrab2->isEnabled() && t.elapsed() < 30000) pump(30);
        pump(50);
    };
    auto fnState2 = [pList2](int i) { return pList2->item(i) ? pList2->item(i)->data(Qt::UserRole + 1).toInt() : -1; };
    fnFeed({hoSym, hoHc85});
    for (int i = 0; i < 2; ++i) { pGrab2->click(); fnWaitGrab2(); }
    expect(pList2->count() == 2 && fnState2(0) == 1 && fnState2(1) == 2, "the symmetric board is found, the other board is not", QStringLiteral("%1 %2").arg(fnState2(0)).arg(fnState2(1)));
    expect(static_cast<CalibBoardChoice>(pType2->currentData().toInt()) == CalibBoardChoice::CircleSymmetric && pCols2->value() == 10,
           "with a usable shot already there the board type is not changed", pType2->currentText());
    expect(pHint2->text().contains(QStringLiteral("不是同一块板")) && pHint2->text().contains(QStringLiteral("Halcon 风格圆点板 8×5")),
           "the hint asks whether this is a different board", pHint2->text());
    // ---------------------------------------------------------------- ③ 打开已有标定：照记的还原
    QString strDirErr;
    expect(quartz::foundation::Paths::ensureDir(quartz::foundation::Paths::recipes(), &strDirErr), "recipes dir", strDirErr);
    auto fnWriteCalib = [](const QString& strName, const QString& strDescr) {   // 20261108 ZJH 写一份 plate 模式的标定文件（只要 mode 与 plateDescr）
        QJsonObject p;
        p.insert(QStringLiteral("plateDescr"), strDescr);
        QJsonObject o;
        o.insert(QStringLiteral("version"), 1);
        o.insert(QStringLiteral("mode"), quartz::vision::calibModeToString(quartz::vision::CalibMode::Plate));
        o.insert(QStringLiteral("plate"), p);
        QFile f(quartz::foundation::Paths::recipes() + QLatin1Char('/') + strName);
        if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(o).toJson());
    };
    fnWriteCalib(QStringLiteral("工位P.calib.json"), QStringLiteral("caltab_30mm.descr"));            // 20261108 ZJH 老的官方板标定
    fnWriteCalib(QStringLiteral("工位Q.calib.json"), QStringLiteral("对称圆点 8×5，圆心距 2 mm"));     // 20261108 ZJH 无码规则板标定
    auto* pDlgP = fnOpen(QStringLiteral("工位P"), QStringLiteral("工位P.calib.json"));
    auto* pTypeP = qobject_cast<QComboBox*>(fnFind(pDlgP, "calibBoardType"));
    auto* pDescrP = qobject_cast<QComboBox*>(fnFind(pDlgP, "calibDescr"));
    auto* pRadP = qobject_cast<QRadioButton*>(fnFind(pDlgP, "calibModePlate"));
    expect(pTypeP && pDescrP && pRadP && pRadP->isChecked() && static_cast<CalibBoardChoice>(pTypeP->currentData().toInt()) == CalibBoardChoice::HalconPlate
               && pDescrP->currentData().toString() == QStringLiteral("${APPDIR}/calib/caltab_30mm.descr"),
           "an old plate calibration opens on the HALCON official plate with its built-in description file",
           pTypeP && pDescrP ? pTypeP->currentText() + QStringLiteral(" | ") + pDescrP->currentData().toString() : QString());
    auto* pDlgQ = fnOpen(QStringLiteral("工位Q"), QStringLiteral("工位Q.calib.json"));
    auto* pTypeQ = qobject_cast<QComboBox*>(fnFind(pDlgQ, "calibBoardType"));
    auto* pColsQ = qobject_cast<QSpinBox*>(fnFind(pDlgQ, "calibCols"));
    auto* pRowsQ = qobject_cast<QSpinBox*>(fnFind(pDlgQ, "calibRows"));
    auto* pPitchQ = qobject_cast<QDoubleSpinBox*>(fnFind(pDlgQ, "calibCellPitch"));
    expect(pTypeQ && pColsQ && pRowsQ && pPitchQ && static_cast<CalibBoardChoice>(pTypeQ->currentData().toInt()) == CalibBoardChoice::CircleSymmetric
               && pColsQ->value() == 8 && pRowsQ->value() == 5 && std::fabs(pPitchQ->value() - 2.0) < 1e-9,
           "a grid-board calibration opens on its board type, cols, rows and pitch", pTypeQ ? pTypeQ->currentText() : QString());
    return g_nFails;
}

// 20261111 ZJH 场景 calibscale（P1，用户 11-11「更新一个手动输入像素当量功能」，确认「X / Y 分开填」）：标定向导 ② 比例页的两种输入方式——
// 量已知长度（缺省，原样）/ 直接填像素当量（X、Y 分开，「X、Y 相同」勾选只填一个）；直接填走完 ② ③ ④ ⑤，写出的标定文件读回 X、Y 各是各的
int scenarioCalibScale(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261111 ZJH 根目录已由子进程入口设成 Paths 根（recipes 就在它下面）
    HalconView::setBufferWindowForTest(true);   // 20261111 ZJH 离屏开内存窗口
    QDir().mkpath(quartz::foundation::Paths::recipes());   // 20261111 ZJH 向导保存要写 recipes/<工位>.calib.json：先建目录
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };   // 20261111 ZJH 按对象名找
    auto* pDlg = new CalibWizard(QStringLiteral("工位X"), quartz::abi::FramePtr(), QString());   // 20261111 ZJH 故意不释放
    pDlg->resize(1180, 720);
    pDlg->show();
    pump(150);
    auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
    auto* pMethod = qobject_cast<QComboBox*>(fnFind(pDlg, "calibScaleMethod"));
    auto* pKnown = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibScaleKnown"));
    auto* pPixel = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibScalePixel"));
    auto* pEqX = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelEqX"));
    auto* pEqY = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelEqY"));
    auto* pSame = qobject_cast<QCheckBox*>(fnFind(pDlg, "calibPixelEqSame"));
    auto* pEqHint = qobject_cast<QLabel*>(fnFind(pDlg, "calibPixelEqHint"));
    auto* pSolve = qobject_cast<QPushButton*>(fnFind(pDlg, "calibSolve"));
    auto* pSolveText = qobject_cast<QPlainTextEdit*>(fnFind(pDlg, "calibSolveText"));
    const bool bWidgets = pNext && pMethod && pKnown && pPixel && pEqX && pEqY && pSame && pEqHint && pSolve && pSolveText;
    expect(bWidgets, "calib scale widgets found by object name");
    if (!bWidgets) return g_nFails;
    pNext->click();   // 20261111 ZJH ① → ②（缺省模式比例）
    pump(100);
    // 20261111 ZJH 缺省 = 量已知长度（原来的做法）：已知长度 / 像素长度露着，X / Y 那几行藏着
    expect(pMethod->count() == 2 && pMethod->currentIndex() == 0, "the scale page starts on 'measure a known length'", QString::number(pMethod->currentIndex()));
    expect(pKnown->isVisible() && pPixel->isVisible() && !pEqX->isVisible() && !pEqY->isVisible() && !pSame->isVisible(),
           "the measured rows show and the X / Y rows hide by default");
    // 20261111 ZJH 切到直接填：反过来；X / Y 缺省都是同一个起点值，范围下限 > 0、8 位小数
    pMethod->setCurrentIndex(1);
    pump(50);
    expect(!pKnown->isVisible() && !pPixel->isVisible() && pEqX->isVisible() && pEqY->isVisible() && pSame->isVisible() && pEqHint->isVisible(),
           "direct entry shows the X / Y rows and hides the measured rows");
    expect(pEqX->minimum() > 0.0 && pEqY->minimum() > 0.0 && pEqX->decimals() == 8 && !pSame->isChecked() && pEqY->isEnabled(),
           "X / Y are positive-only, 8 decimals, separate by default");
    // 20261111 ZJH 「X、Y 相同」：Y 灰着并跟着 X
    pSame->setChecked(true);
    pEqX->setValue(0.0003);
    pump(30);
    expect(!pEqY->isEnabled() && std::fabs(pEqY->value() - 0.0003) < 1e-12, "same-ticked: Y is greyed and follows X", QString::number(pEqY->value(), 'g', 10));
    pSame->setChecked(false);
    pump(30);
    expect(pEqY->isEnabled(), "unticking frees Y again");
    // 20261111 ZJH 分开填：X = 0.05、Y = 0.02；回显换成 µm/px
    pEqX->setValue(0.05);
    pEqY->setValue(0.02);
    pump(30);
    expect(pEqHint->text().contains(QStringLiteral("50")) && pEqHint->text().contains(QStringLiteral("20")), "the hint shows X 50 and Y 20 um/px", pEqHint->text());
    // 20261111 ZJH 走 ② → ③：开始计算，结果区写 X、Y 两个比例
    pNext->click();
    pump(100);
    pSolve->click();
    pump(100);
    expect(pSolveText->toPlainText().contains(QStringLiteral("X 0.05")) && pSolveText->toPlainText().contains(QStringLiteral("Y 0.02")),
           "the solve text shows X 0.05 and Y 0.02", pSolveText->toPlainText());
    pNext->click();   // 20261111 ③ → ④
    pump(50);
    pNext->click();   // 20261111 ④ → ⑤
    pump(50);
    pNext->click();   // 20261111 ⑤：保存并应用
    pump(100);
    auto* pHint1 = qobject_cast<QLabel*>(fnFind(pDlg, "calibHint"));   // 20261111 ZJH 提示行（失败时带上，看卡在哪一步）
    expect(pDlg->result() == QDialog::Accepted && pDlg->savedRelativePath() == QStringLiteral("工位X.calib.json"), "saving accepts the dialog and names the station's calibration file",
           pDlg->savedRelativePath() + QStringLiteral(" | ") + (pHint1 ? pHint1->text() : QString()));
    quartz::vision::CalibTable back;   // 20261111 ZJH 读回
    QString strErr;
    const bool bLoaded = back.load(pDlg->savedRelativePath(), &strErr);
    expect(bLoaded && back.scaleX() == 0.05 && back.scaleY() == 0.02, "the saved file reads back with X 0.05 / Y 0.02", strErr);
    // 20261111 ZJH 再开一个：量已知长度的老路径照旧（已知 10 mm 占 100 px → 0.1，X = Y）
    auto* pDlg2 = new CalibWizard(QStringLiteral("工位Y"), quartz::abi::FramePtr(), QString());   // 20261111 ZJH 故意不释放
    pDlg2->resize(1180, 720);
    pDlg2->show();
    pump(150);
    auto* pNext2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibNext"));
    auto* pKnown2 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg2, "calibScaleKnown"));
    auto* pPixel2 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg2, "calibScalePixel"));
    auto* pSolve2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibSolve"));
    auto* pHint2 = qobject_cast<QLabel*>(fnFind(pDlg2, "calibHint"));
    if (!(pNext2 && pKnown2 && pPixel2 && pSolve2 && pHint2)) { expect(false, "second wizard widgets found"); return g_nFails; }
    pNext2->click();
    pump(100);
    pNext2->click();   // 20261111 ZJH 像素长度还是 0：停在 ②，提示行说原因
    pump(50);
    expect(pHint2->text().contains(QStringLiteral("像素长度")), "measured path: a zero pixel length stops the next step", pHint2->text());
    pKnown2->setValue(10.0);
    pPixel2->setValue(100.0);
    pNext2->click();
    pump(100);
    pSolve2->click();
    pump(100);
    pNext2->click(); pump(50); pNext2->click(); pump(50); pNext2->click(); pump(100);
    quartz::vision::CalibTable back2;
    const bool bLoaded2 = back2.load(pDlg2->savedRelativePath(), &strErr);
    expect(bLoaded2 && back2.scaleX() == 0.1 && back2.scaleY() == 0.1, "the measured path still saves X = Y = 0.1", strErr);
    return g_nFails;
}

// 20261111 ZJH 场景 calibmap（P2，用户 11-11「内参标定和九点标定比例标定都是共存关系，不应该选了其他的就替换掉内参标定」）：
// 工位已有两层标定时，向导 ① 说清已有哪几层、这次选的模式替换哪层保留哪层；做比例只换映射层、内参层原样；
// 单独清除一层要确认（选「否」什么都不变、选「是」才写盘并关闭）；清除内参层同理
int scenarioCalibMap(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261111 ZJH 根目录已由子进程入口设成 Paths 根（recipes 就在它下面）
    HalconView::setBufferWindowForTest(true);   // 20261111 ZJH 离屏开内存窗口
    QDir().mkpath(quartz::foundation::Paths::recipes());   // 20261111 ZJH 向导保存要写 recipes/<工位>.calib.json
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };   // 20261111 ZJH 按对象名找
    // 20261111 ZJH 已有标定：内参层（合成除式畸变相机）+ 映射层（比例 X 0.05 / Y 0.02）
    quartz::vision::CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652; plate.nImageHeight = 494; plate.nPoseCount = 9;
    const QString strRel = QStringLiteral("工位M.calib.json");   // 20261111 ZJH 工位「工位M」的标定文件（calibFileFor 同名）
    auto fnWriteBoth = [&]() {
        quartz::vision::CalibTable t;
        QString strErr;
        const bool bOk = t.setPlate(plate, &strErr) && t.setScaleXY(0.05, 0.02, &strErr) && t.save(strRel, &strErr);
        expect(bOk, "write the two-layer calibration file", strErr);
    };
    auto fnReadFile = [&]() { QFile f(quartz::abi::resolveRecipePath(strRel)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };   // 20261111 ZJH 文件字节
    // 20261111 ZJH 弹出确认框时替人按一个键（弹框是模态嵌套循环：定时器在循环里跑）
    auto fnAnswerBox = [](QMessageBox::StandardButton eBtn) {
        QTimer::singleShot(300, [eBtn] {
            for (QWidget* pTop : QApplication::topLevelWidgets()) {
                auto* pBox = qobject_cast<QMessageBox*>(pTop);
                if (pBox && pBox->isVisible() && pBox->button(eBtn)) { pBox->button(eBtn)->click(); return; }
            }
        });
    };
    fnWriteBoth();
    // ---------------------------------------------------------------- ① 层说明
    auto* pDlg = new CalibWizard(QStringLiteral("工位M"), quartz::abi::FramePtr(), strRel);   // 20261111 ZJH 故意不释放
    pDlg->resize(1180, 720);
    pDlg->show();
    pump(150);
    auto* pInfo = qobject_cast<QLabel*>(fnFind(pDlg, "calibLayerInfo"));
    auto* pClearIntr = qobject_cast<QPushButton*>(fnFind(pDlg, "calibClearIntr"));
    auto* pClearMap = qobject_cast<QPushButton*>(fnFind(pDlg, "calibClearMap"));
    auto* pRadScale = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModeScale"));
    auto* pRadNPoint = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModeNPoint"));
    auto* pRadPlate = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModePlate"));
    auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
    const bool bWidgets = pInfo && pClearIntr && pClearMap && pRadScale && pRadNPoint && pRadPlate && pNext;
    expect(bWidgets, "calib layer widgets found by object name");
    if (!bWidgets) return g_nFails;
    expect(pRadScale->isChecked(), "an existing calibration opens on its mapping mode (scale)");
    const QString strInfo = pInfo->text();
    expect(strInfo.contains(QStringLiteral("内参层")) && strInfo.contains(QStringLiteral("area_scan_division")) && strInfo.contains(QStringLiteral("映射层"))
               && strInfo.contains(QStringLiteral("X 0.05")) && strInfo.contains(QStringLiteral("Y 0.02")),
           "the info lists both layers with their contents", strInfo);
    expect(strInfo.contains(QStringLiteral("替换映射层")) && strInfo.contains(QStringLiteral("保留内参层")), "scale replaces the mapping layer and keeps the intrinsics", strInfo);
    expect(pClearIntr->isEnabled() && pClearMap->isEnabled(), "both clear buttons are enabled when both layers exist");
    pRadNPoint->setChecked(true);
    pump(30);
    expect(pInfo->text().contains(QStringLiteral("九点标定")) && pInfo->text().contains(QStringLiteral("替换映射层")), "the sentence follows the chosen mode (nine-point)", pInfo->text());
    pRadPlate->setChecked(true);
    pump(30);
    expect(pInfo->text().contains(QStringLiteral("替换内参层")) && pInfo->text().contains(QStringLiteral("保留映射层")), "a calibration board replaces the intrinsics and keeps the mapping", pInfo->text());
    // ---------------------------------------------------------------- 做比例：只换映射层
    pRadScale->setChecked(true);
    pNext->click();
    pump(100);
    auto* pMethod = qobject_cast<QComboBox*>(fnFind(pDlg, "calibScaleMethod"));
    auto* pEqX = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelEqX"));
    auto* pEqY = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelEqY"));
    auto* pSolve = qobject_cast<QPushButton*>(fnFind(pDlg, "calibSolve"));
    if (!(pMethod && pEqX && pEqY && pSolve)) { expect(false, "scale page widgets found"); return g_nFails; }
    pMethod->setCurrentIndex(1);
    pEqX->setValue(0.03);
    pEqY->setValue(0.03);
    pNext->click(); pump(100);
    pSolve->click(); pump(150);
    pNext->click(); pump(50); pNext->click(); pump(50); pNext->click(); pump(100);   // 20261111 ZJH ③ → ④ → ⑤ → 保存
    expect(pDlg->result() == QDialog::Accepted, "saving accepts the dialog");
    {
        quartz::vision::CalibTable back;
        QString strErr;
        const bool bLoaded = back.load(strRel, &strErr);
        expect(bLoaded && back.hasIntrinsics() && back.plate().vecCamPar == plate.vecCamPar && back.plate().nPoseCount == 9,
               "doing the scale keeps the intrinsics layer untouched", strErr);
        expect(bLoaded && back.hasMapping() && back.scaleX() == 0.03 && back.scaleY() == 0.03, "and the mapping layer is the new 0.03", strErr);
    }
    // ---------------------------------------------------------------- 清除映射层：先答「否」什么都不变，再答「是」才清
    fnWriteBoth();
    const QByteArray baBoth2 = fnReadFile();   // 20261111 ZJH 重写后的字节（文件里有「做的时间」，每次写都不同，所以对着这份比）
    auto* pDlg2 = new CalibWizard(QStringLiteral("工位M"), quartz::abi::FramePtr(), strRel);   // 20261111 ZJH 故意不释放
    pDlg2->show();
    pump(150);
    auto* pClearMap2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibClearMap"));
    auto* pClearIntr2 = qobject_cast<QPushButton*>(fnFind(pDlg2, "calibClearIntr"));
    if (!(pClearMap2 && pClearIntr2)) { expect(false, "second wizard clear buttons found"); return g_nFails; }
    fnAnswerBox(QMessageBox::No);
    pClearMap2->click();
    pump(100);
    expect(pDlg2->result() != QDialog::Accepted && fnReadFile() == baBoth2, "answering No leaves the dialog open and the file untouched");
    fnAnswerBox(QMessageBox::Yes);
    pClearMap2->click();
    pump(100);
    expect(pDlg2->result() == QDialog::Accepted && pDlg2->savedRelativePath() == strRel, "answering Yes saves and closes", pDlg2->savedRelativePath());
    {
        quartz::vision::CalibTable back;
        QString strErr;
        const bool bLoaded = back.load(strRel, &strErr);
        expect(bLoaded && back.hasIntrinsics() && !back.hasMapping() && back.plate().vecCamPar == plate.vecCamPar, "clearing the mapping leaves only the intrinsics", strErr);
    }
    // ---------------------------------------------------------------- 清除内参层（直接调口，同按钮确认后那一步）；再开向导：没有层可清的按钮灰着
    fnWriteBoth();
    auto* pDlg3 = new CalibWizard(QStringLiteral("工位M"), quartz::abi::FramePtr(), strRel);   // 20261111 ZJH 故意不释放
    pDlg3->show();
    pump(150);
    QString strErr3;
    expect(pDlg3->clearLayer(quartz::vision::CalibLayer::Intrinsics, &strErr3) && pDlg3->result() == QDialog::Accepted, "clearing the intrinsics saves and closes", strErr3);
    {
        quartz::vision::CalibTable back;
        QString strErr;
        const bool bLoaded = back.load(strRel, &strErr);
        expect(bLoaded && !back.hasIntrinsics() && back.hasMapping() && back.scaleX() == 0.05 && back.scaleY() == 0.02, "clearing the intrinsics leaves only the mapping (X 0.05 / Y 0.02)", strErr);
    }
    // ---------------------------------------------------------------- P3：有内参层时在图上点两点量比例，像素长度按去畸变后的两点量
    fnWriteBoth();
    auto* pDlg5 = new CalibWizard(QStringLiteral("工位M"), quartz::abi::FramePtr(), strRel);   // 20261111 ZJH 故意不释放
    pDlg5->resize(1180, 720);
    pDlg5->show();
    pump(150);
    {
        auto* pNext5 = qobject_cast<QPushButton*>(fnFind(pDlg5, "calibNext"));
        auto* pPixel5 = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg5, "calibScalePixel"));
        auto* pView5 = pDlg5->findChild<HalconView*>();
        QPushButton* pPick5 = nullptr;   // 20261111 ZJH 「在图上点两点」按钮（没有对象名，按字找）
        for (QPushButton* pBtn : pDlg5->findChildren<QPushButton*>()) if (pBtn->text() == QStringLiteral("在图上点两点")) pPick5 = pBtn;
        if (!(pNext5 && pPixel5 && pView5 && pPick5)) { expect(false, "scale pick widgets found"); return g_nFails; }
        pNext5->click();
        pump(100);
        pPick5->click();
        pView5->pixelClicked(10.0, 10.0);     // 20261111 ZJH 点两点（原始像素，画面左上角附近到右边）
        pView5->pixelClicked(10.0, 600.0);
        pump(50);
        quartz::vision::CalibTable base5;     // 20261111 ZJH 已有标定（内参层 κ = −1000）
        QString strErr5;
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
        const bool bUndist = base5.load(strRel, &strErr5) && base5.undistortPixel(10.0, 10.0, &dR1, &dC1) && base5.undistortPixel(10.0, 600.0, &dR2, &dC2);
        const double dExpect = std::hypot(dR2 - dR1, dC2 - dC1);   // 20261111 ZJH 去畸变后的两点距离
        expect(bUndist && std::fabs(pPixel5->value() - dExpect) < 0.006, "the picked pixel length is measured on the undistorted points",
               QString::number(pPixel5->value(), 'f', 3) + QStringLiteral(" vs ") + QString::number(dExpect, 'f', 3));
        expect(std::fabs(dExpect - 590.0) > 0.05, "and it differs from the raw distance (the test has resolving power)", QString::number(dExpect, 'f', 3));
        // 20261111 ZJH 回到「只有映射层」的文件状态，给后面「内参层按钮灰着」那一段用
        quartz::vision::CalibTable onlyMap;
        const bool bBack = onlyMap.load(strRel, &strErr5);
        onlyMap.clearIntrinsics();
        expect(bBack && onlyMap.save(strRel, &strErr5), "reset the file to mapping-only for the next step", strErr5);
    }
    auto* pDlg4 = new CalibWizard(QStringLiteral("工位M"), quartz::abi::FramePtr(), strRel);   // 20261111 ZJH 故意不释放
    pDlg4->show();
    pump(150);
    auto* pClearIntr4 = qobject_cast<QPushButton*>(fnFind(pDlg4, "calibClearIntr"));
    auto* pClearMap4 = qobject_cast<QPushButton*>(fnFind(pDlg4, "calibClearMap"));
    auto* pInfo4 = qobject_cast<QLabel*>(fnFind(pDlg4, "calibLayerInfo"));
    expect(pClearIntr4 && pClearMap4 && !pClearIntr4->isEnabled() && pClearMap4->isEnabled(), "with only a mapping the intrinsics clear button is greyed");
    expect(pInfo4 && pInfo4->text().contains(QStringLiteral("内参层：无")), "the info says there is no intrinsics layer", pInfo4 ? pInfo4->text() : QString());
    return g_nFails;
}

// 20261111 ZJH 场景 calibcam（P4，多路检测工位每台相机各自一份标定 + 评审 T8 / T12 / T13）：
//   ① 标一台非主相机：标题与第 ① 步写明相机、存到 <工位>.<相机>.calib.json、不碰主相机那份；
//   ② 手动复制：没有可复制的相机时按钮藏着；复制确认缺省「否」、选「是」整份复制（两层）、标明「复制自」、源文件不动、复制来的那份能读回；不能从自己复制；
//   ③ 已有文件读不出（版本太新）：向导明说「读不出 / 会覆盖」、清除按钮灰着、保存先问（否 = 文件原样）；
//   ④ 清掉最后一层：文件写成空标定但交回的路径为空（宿主据此清方案引用）；
//   ⑤ 有内参层时比例页常显「按去畸变像素理解」，没有内参层不显示
int scenarioCalibCam(const QString& strRoot) {
    Q_UNUSED(strRoot);   // 20261111 ZJH 根目录已由子进程入口设成 Paths 根（recipes 就在它下面）
    HalconView::setBufferWindowForTest(true);   // 20261111 ZJH 离屏开内存窗口
    QDir().mkpath(quartz::foundation::Paths::recipes());   // 20261111 ZJH 向导保存要写 recipes/
    auto fnFind = [](QWidget* pW, const char* szName) { return pW->findChild<QWidget*>(QString::fromLatin1(szName)); };   // 20261111 ZJH 按对象名找
    // 20261111 ZJH 一份有内参层 + 映射层的标定
    quartz::vision::CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, -1000.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.nImageWidth = 652; plate.nImageHeight = 494; plate.nPoseCount = 9;
    const auto fnWriteBoth = [&](const QString& strRel) {
        quartz::vision::CalibTable t;
        QString strErr;
        const bool bOk = t.setPlate(plate, &strErr) && t.setScaleXY(0.05, 0.02, &strErr) && t.save(strRel, &strErr);
        expect(bOk, "write the two-layer calibration file", strRel + QStringLiteral(" ") + strErr);
    };
    const auto fnReadFile = [](const QString& strRel) { QFile f(quartz::abi::resolveRecipePath(strRel)); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };   // 20261111 ZJH 文件字节
    // 20261111 ZJH 替人按弹框：nDelayMs 后找可见的 QMessageBox 按 eBtn；输入框（QInputDialog）按确定
    const auto fnAnswerBox = [](QMessageBox::StandardButton eBtn, int nDelayMs) {
        QTimer::singleShot(nDelayMs, [eBtn] {
            for (QWidget* pTop : QApplication::topLevelWidgets()) {
                auto* pBox = qobject_cast<QMessageBox*>(pTop);
                if (pBox && pBox->isVisible() && pBox->button(eBtn)) { pBox->button(eBtn)->click(); return; }
            }
        });
    };
    const auto fnAcceptInput = [](int nDelayMs) {
        QTimer::singleShot(nDelayMs, [] {
            for (QWidget* pTop : QApplication::topLevelWidgets()) {
                auto* pIn = qobject_cast<QInputDialog*>(pTop);
                if (pIn && pIn->isVisible()) { pIn->accept(); return; }
            }
        });
    };
    // 20261111 ZJH 走完「直接填 X / Y → 算 → 校验 → 保存」前四步，停在第 ⑤ 步（保存由调用方点，好套确认框）
    const auto fnToSavePage = [&](CalibWizard* pDlg, double dX, double dY) {
        auto* pNext = qobject_cast<QPushButton*>(fnFind(pDlg, "calibNext"));
        auto* pMethod = qobject_cast<QComboBox*>(fnFind(pDlg, "calibScaleMethod"));
        auto* pEqX = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelEqX"));
        auto* pEqY = qobject_cast<QDoubleSpinBox*>(fnFind(pDlg, "calibPixelEqY"));
        auto* pSolve = qobject_cast<QPushButton*>(fnFind(pDlg, "calibSolve"));
        auto* pRad = qobject_cast<QRadioButton*>(fnFind(pDlg, "calibModeScale"));
        const bool bOk = pNext && pMethod && pEqX && pEqY && pSolve && pRad;
        expect(bOk, "scale flow widgets found");
        if (!bOk) return static_cast<QPushButton*>(nullptr);
        pRad->setChecked(true);
        pNext->click(); pump(100);          // ① → ②
        pMethod->setCurrentIndex(1);
        pEqX->setValue(dX);
        pEqY->setValue(dY);
        pNext->click(); pump(100);          // ② → ③
        pSolve->click(); pump(150);         // 计算
        pNext->click(); pump(50);           // ③ → ④
        pNext->click(); pump(50);           // ④ → ⑤
        return pNext;
    };

    // ---------------------------------------------------------------- ① 标一台非主相机
    auto* pDlgA = new CalibWizard(QStringLiteral("站C"), quartz::abi::FramePtr(), QString());   // 20261111 ZJH 故意不释放
    pDlgA->setCameraTarget(QStringLiteral("cam2"), QStringLiteral("站C.cam2.calib.json"));
    pDlgA->resize(1180, 720);
    pDlgA->show();
    pump(150);
    auto* pInfoA = qobject_cast<QLabel*>(fnFind(pDlgA, "calibLayerInfo"));
    expect(pDlgA->windowTitle().contains(QStringLiteral("cam2")), "P4: the window title names the camera", pDlgA->windowTitle());
    expect(pInfoA && pInfoA->text().contains(QStringLiteral("相机「cam2」")), "P4: step 1 says which camera is being calibrated", pInfoA ? pInfoA->text() : QString());
    expect(pDlgA->savedTarget() == QStringLiteral("站C.cam2.calib.json"), "P4: the target file is the camera's own", pDlgA->savedTarget());
    auto* pCopyHidden = qobject_cast<QPushButton*>(fnFind(pDlgA, "calibCopyFrom"));
    expect(pCopyHidden && !pCopyHidden->isVisible(), "P4: no other calibrated camera -> the copy button stays hidden");
    QPushButton* pSaveA = fnToSavePage(pDlgA, 0.07, 0.07);
    if (!pSaveA) return g_nFails;
    pSaveA->click();   // 20261111 ZJH ⑤ 保存
    pump(100);
    expect(pDlgA->result() == QDialog::Accepted && pDlgA->savedRelativePath() == QStringLiteral("站C.cam2.calib.json"), "P4: saving writes the camera's file", pDlgA->savedRelativePath());
    expect(QFileInfo::exists(quartz::abi::resolveRecipePath(QStringLiteral("站C.cam2.calib.json"))) && !QFileInfo::exists(quartz::abi::resolveRecipePath(QStringLiteral("站C.calib.json"))),
           "P4: the primary camera's file is not created or touched");
    {
        quartz::vision::CalibTable back;
        QString strErr;
        expect(back.load(QStringLiteral("站C.cam2.calib.json"), &strErr) && back.scaleX() == 0.07 && back.scaleY() == 0.07, "P4: the camera's file reads back with its own scale", strErr);
    }

    // ---------------------------------------------------------------- ② 手动复制
    fnWriteBoth(QStringLiteral("站C.calib.json"));            // 20261111 ZJH 主相机 cam1 已标定（两层）
    const QByteArray baMain = fnReadFile(QStringLiteral("站C.calib.json"));
    QFile::remove(quartz::abi::resolveRecipePath(QStringLiteral("站C.cam2.calib.json")));   // 20261111 ZJH cam2 回到没标定
    auto* pDlgB = new CalibWizard(QStringLiteral("站C"), quartz::abi::FramePtr(), QString());   // 20261111 ZJH 故意不释放
    pDlgB->setCameraTarget(QStringLiteral("cam2"), QStringLiteral("站C.cam2.calib.json"));
    pDlgB->setCopySources({{QStringLiteral("cam1"), QStringLiteral("站C.calib.json")}});
    pDlgB->resize(1180, 720);
    pDlgB->show();
    pump(150);
    auto* pCopy = qobject_cast<QPushButton*>(fnFind(pDlgB, "calibCopyFrom"));
    expect(pCopy && pCopy->isVisible(), "P4: another calibrated camera exists -> the copy button shows");
    if (!pCopy) return g_nFails;
    QString strErrB;
    expect(!pDlgB->copyFrom(QStringLiteral("camX"), &strErrB) && !strErrB.isEmpty(), "P4: copying from an unknown camera is refused", strErrB);
    expect(!pDlgB->copyFrom(QStringLiteral("cam2"), &strErrB), "P4: copying from itself is refused");
    // 20261111 ZJH 选了相机但确认答「否」：什么都不写
    fnAcceptInput(300);
    fnAnswerBox(QMessageBox::No, 800);
    pCopy->click();
    pump(100);
    expect(pDlgB->result() != QDialog::Accepted && !QFileInfo::exists(quartz::abi::resolveRecipePath(QStringLiteral("站C.cam2.calib.json"))), "P4: answering No to the copy confirmation writes nothing");
    // 20261111 ZJH 答「是」：整份复制、保存、关闭
    fnAcceptInput(300);
    fnAnswerBox(QMessageBox::Yes, 800);
    pCopy->click();
    pump(100);
    expect(pDlgB->result() == QDialog::Accepted && pDlgB->savedRelativePath() == QStringLiteral("站C.cam2.calib.json") && pDlgB->copiedFromCamera() == QStringLiteral("cam1"),
           "P4: answering Yes copies, saves to the camera's file and reports the source camera", pDlgB->savedRelativePath() + QStringLiteral(" | ") + pDlgB->copiedFromCamera());
    expect(fnReadFile(QStringLiteral("站C.calib.json")) == baMain, "P4: the source camera's file is untouched");
    {
        quartz::vision::CalibTable src, copy;
        QString strErr;
        const bool bOk = src.load(QStringLiteral("站C.calib.json"), &strErr) && copy.load(QStringLiteral("站C.cam2.calib.json"), &strErr);
        expect(bOk && copy.hasIntrinsics() && copy.hasMapping() && copy.plate().vecCamPar == src.plate().vecCamPar && copy.scaleX() == 0.05 && copy.scaleY() == 0.02 && !copy.mappingStale(),
               "P4: both layers were copied, and the copy is usable", strErr);
        expect(bOk && copy.copiedFromCamera() == QStringLiteral("cam1") && copy.statusNote().contains(QStringLiteral("复制自 cam1")) && src.copiedFromCamera().isEmpty(),
               "P4: the copy says 'copied from cam1'; the source does not", copy.statusNote());
    }

    // ---------------------------------------------------------------- 评审 I4：底图不是这台相机的图——向导第 ① 步明说（不拦）
    {
        auto* pDlgN = new CalibWizard(QStringLiteral("站C"), quartz::abi::FramePtr(), QString());   // 20261111 ZJH 故意不释放
        pDlgN->setCameraTarget(QStringLiteral("cam2"), QStringLiteral("站C.cam2.calib.json"));
        pDlgN->show();
        pump(100);
        auto* pInfoN = qobject_cast<QLabel*>(fnFind(pDlgN, "calibLayerInfo"));
        expect(pInfoN && !pInfoN->text().contains(QStringLiteral("底图不是")), "I4: no note while the base image is fine", pInfoN ? pInfoN->text() : QString());
        pDlgN->setBaseFrameNote(QStringLiteral("注意：底图不是相机「cam2」的图"));
        pump(50);
        expect(pInfoN && pInfoN->text().startsWith(QStringLiteral("注意：底图不是相机「cam2」的图")), "I4: the note leads the step-1 text", pInfoN ? pInfoN->text() : QString());
    }
    // ---------------------------------------------------------------- ③ 评审 T8：已有文件读不出
    {
        QFile f(quartz::abi::resolveRecipePath(QStringLiteral("站Q.calib.json")));
        expect(f.open(QIODevice::WriteOnly), "write the future-version file");
        f.write("{\"version\": 3, \"unit\": \"mm\"}");
    }
    const QByteArray baFuture = fnReadFile(QStringLiteral("站Q.calib.json"));
    auto* pDlgQ = new CalibWizard(QStringLiteral("站Q"), quartz::abi::FramePtr(), QStringLiteral("站Q.calib.json"));   // 20261111 ZJH 故意不释放
    pDlgQ->resize(1180, 720);
    pDlgQ->show();
    pump(150);
    auto* pInfoQ = qobject_cast<QLabel*>(fnFind(pDlgQ, "calibLayerInfo"));
    auto* pClrI = qobject_cast<QPushButton*>(fnFind(pDlgQ, "calibClearIntr"));
    auto* pClrM = qobject_cast<QPushButton*>(fnFind(pDlgQ, "calibClearMap"));
    expect(!pDlgQ->existingError().isEmpty() && pInfoQ && pInfoQ->text().contains(QStringLiteral("读不出")) && pInfoQ->text().contains(QStringLiteral("覆盖")) && !pInfoQ->text().contains(QStringLiteral("新建")),
           "T8: an unreadable existing file is called out (not treated as 'new')", pInfoQ ? pInfoQ->text() : QString());
    expect(pClrI && pClrM && !pClrI->isEnabled() && !pClrM->isEnabled(), "T8: the clear buttons are greyed when the existing file cannot be read");
    QPushButton* pSaveQ = fnToSavePage(pDlgQ, 0.03, 0.03);
    if (!pSaveQ) return g_nFails;
    fnAnswerBox(QMessageBox::No, 300);
    pSaveQ->click();
    pump(100);
    expect(pDlgQ->result() != QDialog::Accepted && fnReadFile(QStringLiteral("站Q.calib.json")) == baFuture, "T8: answering No to the overwrite question keeps the unreadable file as it was");
    fnAnswerBox(QMessageBox::Yes, 300);
    pSaveQ->click();
    pump(100);
    {
        quartz::vision::CalibTable back;
        QString strErr;
        expect(pDlgQ->result() == QDialog::Accepted && back.load(QStringLiteral("站Q.calib.json"), &strErr) && back.scaleX() == 0.03, "T8: answering Yes overwrites it with the new calibration", strErr);
    }

    // ---------------------------------------------------------------- ④ 评审 T12：清掉最后一层
    {
        quartz::vision::CalibTable t;
        QString strErr;
        expect(t.setScaleXY(0.05, 0.02, &strErr) && t.save(QStringLiteral("站L.calib.json"), &strErr), "write the mapping-only file", strErr);
    }
    auto* pDlgL = new CalibWizard(QStringLiteral("站L"), quartz::abi::FramePtr(), QStringLiteral("站L.calib.json"));   // 20261111 ZJH 故意不释放
    pDlgL->show();
    pump(150);
    QString strErrL;
    expect(pDlgL->clearLayer(quartz::vision::CalibLayer::Mapping, &strErrL) && pDlgL->result() == QDialog::Accepted, "T12: clearing the only layer succeeds", strErrL);
    expect(pDlgL->savedRelativePath().isEmpty(), "T12: ... and hands back an EMPTY path so the host clears the station's reference", pDlgL->savedRelativePath());
    {
        quartz::vision::CalibTable back;
        QString strErr;
        expect(back.load(QStringLiteral("站L.calib.json"), &strErr) && !back.hasIntrinsics() && !back.hasMapping(), "T12: the file on disk is an empty calibration (so the undo step sees changed bytes)", strErr);
    }
    // 20261111 ZJH 清掉两层之一（还剩一层）仍交回路径
    fnWriteBoth(QStringLiteral("站L2.calib.json"));
    auto* pDlgL2 = new CalibWizard(QStringLiteral("站L2"), quartz::abi::FramePtr(), QStringLiteral("站L2.calib.json"));   // 20261111 ZJH 故意不释放
    pDlgL2->show();
    pump(150);
    QString strErrL2;
    expect(pDlgL2->clearLayer(quartz::vision::CalibLayer::Mapping, &strErrL2) && pDlgL2->savedRelativePath() == QStringLiteral("站L2.calib.json"), "T12: clearing one of two layers keeps the reference", pDlgL2->savedRelativePath());

    // ---------------------------------------------------------------- ⑤ 评审 T13：有内参层时比例页常显「按去畸变像素理解」
    fnWriteBoth(QStringLiteral("站U.calib.json"));
    auto* pDlgU = new CalibWizard(QStringLiteral("站U"), quartz::abi::FramePtr(), QStringLiteral("站U.calib.json"));   // 20261111 ZJH 故意不释放
    pDlgU->resize(1180, 720);
    pDlgU->show();
    pump(150);
    {
        auto* pNextU = qobject_cast<QPushButton*>(fnFind(pDlgU, "calibNext"));
        auto* pMethodU = qobject_cast<QComboBox*>(fnFind(pDlgU, "calibScaleMethod"));
        auto* pHintLen = qobject_cast<QLabel*>(fnFind(pDlgU, "calibUndistHintLen"));
        auto* pHintEq = qobject_cast<QLabel*>(fnFind(pDlgU, "calibUndistHintEq"));
        if (!(pNextU && pMethodU && pHintLen && pHintEq)) { expect(false, "T13 widgets found"); return g_nFails; }
        pNextU->click(); pump(100);
        expect(pHintLen->isVisible() && !pHintEq->isVisible() && pHintLen->text().contains(QStringLiteral("去畸变")), "T13: with intrinsics, the measured-length rows carry the 'undistorted pixels' note", pHintLen->text());
        pMethodU->setCurrentIndex(1); pump(50);
        expect(!pHintLen->isVisible() && pHintEq->isVisible() && pHintEq->text().contains(QStringLiteral("去畸变")), "T13: ... and so do the direct-entry rows", pHintEq->text());
    }
    {
        quartz::vision::CalibTable t;
        QString strErr;
        expect(t.setScaleXY(0.05, 0.02, &strErr) && t.save(QStringLiteral("站V.calib.json"), &strErr), "write a mapping-only file for the no-intrinsics case", strErr);
    }
    auto* pDlgV = new CalibWizard(QStringLiteral("站V"), quartz::abi::FramePtr(), QStringLiteral("站V.calib.json"));   // 20261111 ZJH 故意不释放
    pDlgV->resize(1180, 720);
    pDlgV->show();
    pump(150);
    {
        auto* pNextV = qobject_cast<QPushButton*>(fnFind(pDlgV, "calibNext"));
        auto* pMethodV = qobject_cast<QComboBox*>(fnFind(pDlgV, "calibScaleMethod"));
        auto* pHintLenV = qobject_cast<QLabel*>(fnFind(pDlgV, "calibUndistHintLen"));
        auto* pHintEqV = qobject_cast<QLabel*>(fnFind(pDlgV, "calibUndistHintEq"));
        if (!(pNextV && pMethodV && pHintLenV && pHintEqV)) { expect(false, "T13b widgets found"); return g_nFails; }
        pNextV->click(); pump(100);
        pMethodV->setCurrentIndex(1); pump(50);
        expect(!pHintLenV->isVisible() && !pHintEqV->isVisible(), "T13: without an intrinsics layer neither note shows");
    }
    if (g_nFails == 0) std::printf("PASS calibcam\n");
    return g_nFails;
}

// 20261111 ZJH 场景 calibpick（P4 评审 T9）：运行画面顶栏「标定」——多相机检测工位没指定相机时弹窗先选（列各自已 / 未标定），选了发出的信号带那台相机、取消不发；
// 指定了相机直接发（不弹窗）；单相机工位 / 对位整站不弹窗、相机为空
int scenarioCalibPick(const QString& strRoot) {
    Q_UNUSED(strRoot);
    auto* pReg = new quartz::vision::ToolRegistry();   // 20261111 ZJH 故意不释放（子进程 _Exit 收尾）
    auto* pHost = new quartz::vision::PluginHost();
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
    auto* pSol = new quartz::vision::Solution(quartz::vision::Solution::makeEmpty(QStringLiteral("calib-pick")));
    quartz::vision::StationDef multi = quartz::vision::Solution::makeInspectionStation(QStringLiteral("多相机"), {QStringLiteral("CamA"), QStringLiteral("CamB")});
    multi.strCalibration = QStringLiteral("多相机.calib.json");   // CamA 已标定，CamB 没有
    pSol->stations.push_back(multi);
    pSol->stations.push_back(quartz::vision::Solution::makeInspectionStation(QStringLiteral("单相机"), {QStringLiteral("CamS")}));
    quartz::vision::StationDef asmDef = quartz::vision::Solution::makeInspectionStation(QStringLiteral("对位"), {QStringLiteral("CamP"), QStringLiteral("CamQ")});
    asmDef.extra.insert(QLatin1String(quartz::vision::kAssemblyKey), QJsonObject());
    pSol->stations.push_back(asmDef);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 标定权限
    AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261111 ZJH 调机态才能标定
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<quartz::vision::PluginRecord>());
    pWin->resize(1400, 900);
    pWin->show();
    pump(300);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261111 ZJH 窗口建好之后再切（建窗口时按身份 / 方案锁可能退回生产态）
    pump(100);
    expect(AppMode::instance().mode() == AppMode::Mode::Setup && PermGuard::instance().can(Capability::Calibrate), "T9 precondition: setup mode and calibrate capability",
           QString::number(static_cast<int>(AppMode::instance().mode())));
    QSignalSpy spy(pWin, &RunWindow::calibRequested);
    // 20261111 ZJH 替人操作选相机窗：nDelayMs 后找到它，nPick = 选第几项（-1 = 取消）；记下列出的项
    auto* pItems = new QStringList();   // 故意不释放
    const auto fnAnswer = [pItems](int nPick, int nDelayMs) {
        QTimer::singleShot(nDelayMs, [pItems, nPick] {
            for (QWidget* pTop : QApplication::topLevelWidgets()) {
                auto* pIn = qobject_cast<QInputDialog*>(pTop);
                if (!pIn || !pIn->isVisible()) continue;
                *pItems = pIn->comboBoxItems();
                if (nPick < 0) { pIn->reject(); return; }
                pIn->setTextValue(pIn->comboBoxItems().value(nPick));
                pIn->accept();
                return;
            }
        });
    };
    // ① 多相机、没指定相机：弹窗列出两台（带状态）；选第 2 项 → 信号带 CamB
    fnAnswer(1, 300);
    pWin->requestCalibration(QStringLiteral("多相机"));
    pump(50);
    expect(pItems->size() == 2 && pItems->value(0).contains(QStringLiteral("CamA")) && pItems->value(0).contains(QStringLiteral("已标定"))
               && pItems->value(1).contains(QStringLiteral("CamB")) && pItems->value(1).contains(QStringLiteral("未标定")),
           "T9: the picker lists each camera with its own calibration state", pItems->join(QLatin1Char('|')));
    expect(spy.count() == 1 && spy.value(0).value(0).toString() == QStringLiteral("多相机") && spy.value(0).value(1).toString() == QStringLiteral("CamB"),
           "T9: picking the second item emits the station with CamB", spy.isEmpty() ? QString() : spy.value(0).value(1).toString());
    // ② 取消：不发信号
    spy.clear();
    fnAnswer(-1, 300);
    pWin->requestCalibration(QStringLiteral("多相机"));
    pump(50);
    expect(spy.isEmpty(), "T9: cancelling the picker emits nothing");
    // ③ 指定了相机：直接发，不弹窗（有弹窗就由兜底定时器拒掉并记下）
    spy.clear();
    pItems->clear();
    fnAnswer(-1, 300);   // 兜底：若弹了窗，会被它拒掉、并把项记进 pItems
    pWin->requestCalibration(QStringLiteral("多相机"), QStringLiteral("CamA"));
    pump(500);
    expect(spy.count() == 1 && spy.value(0).value(1).toString() == QStringLiteral("CamA") && pItems->isEmpty(), "T9: an explicit camera is emitted as is, with no picker", pItems->join(QLatin1Char('|')));
    // ④ 单相机工位：不弹窗、相机为空（给了别的名字也清空）
    spy.clear();
    pItems->clear();
    fnAnswer(-1, 300);
    pWin->requestCalibration(QStringLiteral("单相机"), QStringLiteral("bogus"));
    pump(500);
    expect(spy.count() == 1 && spy.value(0).value(1).toString().isEmpty() && pItems->isEmpty(), "T9: a single-camera station never asks for a camera");
    // ⑤ 对位整站（m6）：相机再多也不弹窗、相机为空
    spy.clear();
    pItems->clear();
    fnAnswer(-1, 300);
    pWin->requestCalibration(QStringLiteral("对位"));
    pump(500);
    expect(spy.count() == 1 && spy.value(0).value(1).toString().isEmpty() && pItems->isEmpty(), "m6: an alignment station does not split calibration by camera");
    if (g_nFails == 0) std::printf("PASS calibpick\n");
    return g_nFails;
}

// 20261111 ZJH 场景 idlecam（标定 P4，用户 11-11）：图像源读盘（文件夹）时右栏「相机」行只在多相机工位露——单相机工位不露（没有「哪台」）；
// 多相机工位露（读盘图要指明是哪台相机拍的）；相机来源时照旧（单相机也露「图像源读」）
int scenarioIdleCam(const QString& strRoot) {
    auto* pRig = new ToolUiRig();   // 20261111 ZJH 故意不释放
    const bool bUp = pRig->setUp(strRoot, [](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];
        st.lstCameras = {QStringLiteral("CamA")};   // 单相机工位
        if (qv::FlowNode* pSrc = st.flow.node(QStringLiteral("图像源"))) pSrc->params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 读文件夹
        QJsonObject cam;
        cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
        sol.cameras.insert(QStringLiteral("CamA"), cam);
        sol.cameras.insert(QStringLiteral("CamB"), cam);
    });
    expect(bUp, "rig set up");
    if (!bUp) return 1;
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pSession = new UndoSession(pRig->sol);   // 故意不释放
    pEd->setUndoSession(pSession);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    SideParamPanel* pSide = pEd->sideParamPanel();
    expect(pSide != nullptr, "side param panel");
    if (!pSide) return 1;
    pEd->toolWorkspace()->setFieldLayout(true);   // 检测排法（右栏才有图像源两组）
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));
    pump(150);
    expect(!pSide->rowKeys().contains(QStringLiteral("camera")) && pSide->rowKeys().contains(QStringLiteral("fps")),
           "single-camera station + folder source: no camera row (fps is there)", pSide->rowKeys().join(QLatin1Char(',')));
    // 多相机工位：露
    QString strWhy;
    expect(pRig->sol.setStationCameras(QString::fromLatin1(kSt), {QStringLiteral("CamA"), QStringLiteral("CamB")}, &strWhy), "two cameras", strWhy);
    pEd->refreshParams();
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));
    pump(150);
    expect(pSide->rowKeys().contains(QStringLiteral("camera")), "multi-camera station + folder source: the camera row shows (say which camera took the pictures)", pSide->rowKeys().join(QLatin1Char(',')));
    // 相机来源 + 单相机：照旧露「图像源读」
    expect(pRig->sol.setStationCameras(QString::fromLatin1(kSt), {QStringLiteral("CamA")}, &strWhy), "back to one camera", strWhy);
    pRig->sol.station(QString::fromLatin1(kSt))->flow.node(QStringLiteral("图像源"))->params.set(QStringLiteral("source"), QStringLiteral("camera"));
    pEd->refreshParams();
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));
    pump(150);
    expect(pSide->rowKeys().contains(QStringLiteral("camera")), "camera source on a single-camera station: unchanged, the camera row shows", pSide->rowKeys().join(QLatin1Char(',')));
    if (g_nFails == 0) std::printf("PASS idlecam\n");
    return g_nFails;
}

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
    else if (strScenario == QStringLiteral("fixes")) nRc = scenarioFixes(strRoot);   // 20261011 ZJH Q2b 评审修正轮
    else if (strScenario == QStringLiteral("branch")) nRc = scenarioBranch(strRoot);   // 20261011 ZJH Q2d-T5 / T6 条件的两支
    else if (strScenario == QStringLiteral("trigger")) nRc = scenarioTrigger(strRoot);   // 20261011 ZJH Q2d-T8 触发工位的界面
    else if (strScenario == QStringLiteral("group")) nRc = scenarioGroup(strRoot);   // 20261011 ZJH Q2d-T10 群组在工具流程里
    else if (strScenario == QStringLiteral("groupws")) nRc = scenarioGroupWs(strRoot);   // 20261011 ZJH Q2d-T11 群组在工作区里
    else if (strScenario == QStringLiteral("touchview")) nRc = scenarioTouchView(strRoot);   // 20261012 ZJH Q5-T4 视图取样模式与按钮
    else if (strScenario == QStringLiteral("touch")) nRc = scenarioTouch(strRoot);   // 20261012 ZJH Q5-T5 编辑器取样会话
    else if (strScenario == QStringLiteral("tuned")) nRc = scenarioTuned(strRoot);   // 20261012 ZJH Q5-T6 调过的参数高亮与「调优」按钮
    else if (strScenario == QStringLiteral("touchq16b")) nRc = scenarioTouchQ16b(strRoot);   // 20261021 ZJH Q16b-P2 斑点取样、放宽、匹配指去模板页
    else if (strScenario == QStringLiteral("touchcolor")) nRc = scenarioTouchColor(strRoot);   // 20261021 ZJH Q16c-P2 编辑器里教颜色
    else if (strScenario == QStringLiteral("toolboard")) nRc = scenarioToolboard(strRoot);   // 20261021 ZJH Q17-P1 工作区页签编辑
    else if (strScenario == QStringLiteral("expose")) nRc = scenarioExpose(strRoot);   // 20261015 ZJH Q13c-T3 / T4 开放参数与结果
    else if (strScenario == QStringLiteral("expose2")) nRc = scenarioExpose2(strRoot);   // 20261015 ZJH Q13c 评审：别的工位、锁定、改类型、删除、格里改名
    else if (strScenario == QStringLiteral("scopetags")) nRc = scenarioScopeTags(strRoot);   // 20261024 ZJH P2-a5 参数页签的方案 / 配方小标
    else if (strScenario == QStringLiteral("undoinline")) nRc = scenarioUndoInline(strRoot);  // 20261025 ZJH P2-b4a 就地框选 / 训练 / 掩模进栈
    else if (strScenario == QStringLiteral("sourcecams")) nRc = scenarioSourceCams(strRoot);  // 20261026 ZJH P2-c3 图像源页就地改相机
    else if (strScenario == QStringLiteral("multicam")) nRc = scenarioMultiCam(strRoot);      // 20261103 ZJH 单工位多相机：图像源页加 / 移除相机、图像源自动配相机
    else if (strScenario == QStringLiteral("roibase")) nRc = scenarioRoiBase(strRoot);       // 20261026 ZJH P2-d2 画框按定位基准换算
    else if (strScenario == QStringLiteral("samples")) nRc = scenarioSamples(strRoot);       // 20261027 ZJH A3-a3b 样本库
    else if (strScenario == QStringLiteral("train")) nRc = scenarioTrain(strRoot);           // 20261027 ZJH A4 送去训练 / 部署 / 退回
    else if (strScenario == QStringLiteral("splice")) nRc = scenarioSplice(strRoot);         // 20261029 ZJH P3 终审修 F2 中间插入
    else if (strScenario == QStringLiteral("groupinsert")) nRc = scenarioGroupInsert(strRoot);   // 20261029 ZJH 审核 A8-3 选中群组插入
    else if (strScenario == QStringLiteral("unsplice")) nRc = scenarioUnsplice(strRoot);         // 20261029 ZJH 审核 A8-2 删中间工具接回
    else if (strScenario == QStringLiteral("wsswitch")) nRc = scenarioWsSwitch(strRoot);         // 20261029 ZJH 审核 A8-1 行内输入期间换工具
    else if (strScenario == QStringLiteral("wsdefer")) nRc = scenarioWsDefer(strRoot);           // 20261029 ZJH 审核 P3b2 推迟的重建 / 推迟的文字输入
    else if (strScenario == QStringLiteral("wspathdefer")) nRc = scenarioWsPathDefer(strRoot);   // 20261029 ZJH 审核 P3b2 推迟的选文件框
    else if (strScenario == QStringLiteral("drawtrial")) nRc = scenarioDrawTrial(strRoot);         // 20261101 ZJH P1-3 在图上画不再要求先试跑
    else if (strScenario == QStringLiteral("hintwrap")) nRc = scenarioHintWrap(strRoot);           // 20261101 ZJH P1-4 顶栏提示不截断
    else if (strScenario == QStringLiteral("drawstale")) nRc = scenarioDrawStale(strRoot);         // 20261101 ZJH P1-3 后续：流程变了旧基准作废
    else if (strScenario == QStringLiteral("plcchannel")) nRc = scenarioPlcChannel(strRoot);       // 20261101 ZJH P2-1 / P2-2 通道下拉与新建 PLC 通道
    else if (strScenario == QStringLiteral("plcrows")) nRc = scenarioPlcRows(strRoot);             // 20261101 ZJH P2-3 输出分配表摘要与表格编辑
    else if (strScenario == QStringLiteral("plctrial")) nRc = scenarioPlcTrial(strRoot);           // 20261101 ZJH P2-4 试跑报错带去处
    else if (strScenario == QStringLiteral("sendchannel")) nRc = scenarioSendChannel(strRoot);     // 20261101 ZJH P2 追加：发送结果的通道下拉
    else if (strScenario == QStringLiteral("calibhint")) nRc = scenarioCalibHint(strRoot);         // 20261102 ZJH P3-2 未标定时说清是像素、给去标定入口
    else if (strScenario == QStringLiteral("stationlist")) nRc = scenarioEditorStationList(strRoot);     // 20261102 ZJH 工位下拉随方案刷新（原 TestBvTemplateUi m2 / m11）
    else if (strScenario == QStringLiteral("enumdrop")) nRc = scenarioEnumDrop(strRoot);           // 20261102 ZJH P4-3 下拉页签：不多于 8 项摆下拉按钮
    else if (strScenario == QStringLiteral("pathfolder")) nRc = scenarioPathFolder(strRoot);       // 20261102 ZJH P4-4 图片文件夹来源选目录
    else if (strScenario == QStringLiteral("libdblclick")) nRc = scenarioLibDblClick(strRoot);     // 20261102 ZJH P4-8 工具库真双击插入
    else if (strScenario == QStringLiteral("listdblclick")) nRc = scenarioListDblClick(strRoot);   // 20261104 ZJH P1 评审第 9 条：清单双击（独立 = 只运行本节点，宿主接管 = 画布双击）
    else if (strScenario == QStringLiteral("sidepick")) nRc = scenarioSidePick(strRoot);          // 20261104 ZJH P2 评审第 3、4 条 右栏「选引用…」与摘要行只读
    else if (strScenario == QStringLiteral("fieldws")) nRc = scenarioFieldWs(strRoot);            // 20261104 ZJH P2b 工作区的检测排法开关（缺省旧样子）
    else if (strScenario == QStringLiteral("multiview")) nRc = scenarioMultiView(strRoot);   // 20261110 ZJH 多图像源：没试跑 / 试跑后画面替身与取样图都是自己那一路的
    else if (strScenario == QStringLiteral("routepin")) nRc = scenarioRoutePin(strRoot);   // 20261111 ZJH 多图像源：第 2 路起能在界面上换调机图
    else if (strScenario == QStringLiteral("routefirstbad")) nRc = scenarioRouteFirstBad(strRoot);   // 20261111 ZJH 多图像源：第 1 路钉不到图不连累其余几路
    else if (strScenario == QStringLiteral("routefolderbad")) nRc = scenarioRouteFolderBad(strRoot);   // 20261111 ZJH 多图像源：文件夹里排第一的读不出时钉第一张读得出的
    else if (strScenario == QStringLiteral("routeroi")) nRc = scenarioRouteRoi(strRoot);   // 20261111 ZJH 多图像源：画 ROI 时大图是这一路的图
    else if (strScenario == QStringLiteral("routecache")) nRc = scenarioRouteCache(strRoot);   // 20261111 ZJH 多图像源评审 S1 / G1 / G5：缓存每路一张、不重复列目录、改文件夹不钉旧图
    else if (strScenario == QStringLiteral("geoedgeoff")) nRc = scenarioGeoEdgeOff(strRoot);   // 20261111 ZJH 几何运算：单边卡尺时第二边 / 两边中点置灰
    else if (strScenario == QStringLiteral("routeclean")) nRc = scenarioRouteClean(strRoot);   // 20261111 ZJH 多图像源：已删 / 已改名节点的钉图缓存条目及时清
    else if (strScenario == QStringLiteral("routedirttl")) nRc = scenarioRouteDirTtl(strRoot);   // 20261111 ZJH 多图像源：目录修改时刻不更新时 5 秒后重列、显式动作立即重列
    else if (strScenario == QStringLiteral("routeident")) nRc = scenarioRouteIdent(strRoot);   // 20261111 ZJH 多图像源评审 L4：钉着的图被替换后结果不再算新的
    else if (strScenario == QStringLiteral("routemask")) nRc = scenarioRouteMask(strRoot);   // 20261111 ZJH 多图像源评审 G2 / L2：第 2 路训练 / 掩模用这一路的图
    else if (strScenario == QStringLiteral("routeempty")) nRc = scenarioRouteEmpty(strRoot);   // 20261111 ZJH 多图像源复核：第 2 路钉不到图时不拿第 1 路的图训练
    else if (strScenario == QStringLiteral("routeunit")) nRc = scenarioRouteUnit(strRoot);   // 20261111 ZJH 多图像源评审 G3 / G4：改单位的两条提示
    else if (strScenario == QStringLiteral("routeunit1")) nRc = scenarioRouteUnit1(strRoot);   // 20261111 ZJH 多图像源评审 G3：单路工位没有那条提示
    else if (strScenario == QStringLiteral("routemixed")) nRc = scenarioRouteMixed(strRoot);   // 20261111 ZJH 多图像源评审 L1：第 1 路相机没出图不自动重算
    else if (strScenario == QStringLiteral("routefirstoff")) nRc = scenarioRouteFirstOff(strRoot);   // 20261111 ZJH 多图像源评审 L5：第一个图像源停用时第一路的认法
    else if (strScenario == QStringLiteral("pincam2")) nRc = scenarioPinCam2(strRoot);   // 20261111 ZJH 两台相机：盘上读出的主调机帧盖第一路相机名，第 2 路不吃主相机的图
    else if (strScenario == QStringLiteral("pincam1")) nRc = scenarioPinCam1(strRoot);   // 20261111 ZJH 一台相机：与改前一致
    else if (strScenario == QStringLiteral("pincamswap")) nRc = scenarioPinCamSwap(strRoot);     // 20261111 ZJH 评审：第一路指定的不是相机表第一台，资产存第一路那台的像素
    else if (strScenario == QStringLiteral("pincamold")) nRc = scenarioPinCamOld(strRoot);       // 20261111 ZJH 评审：修复前存下的老资产不盖名
    else if (strScenario == QStringLiteral("pincammixed")) nRc = scenarioPinCamMixed(strRoot);   // 20261111 ZJH 评审：混合工位主调机帧不盖名
    else if (strScenario == QStringLiteral("camlatest")) nRc = scenarioCamLatest(strRoot);   // 20261111 ZJH 相机路各自的调机图：第一路「用最新一帧」各路各存各的、一步撤销、重载后第 2 路吃自己的
    else if (strScenario == QStringLiteral("camselect")) nRc = scenarioCamSelect(strRoot);   // 20261111 ZJH 相机路各自的调机图：选中第 2 路的小签 / 翻图置灰 / 最新一帧 / 从文件打开
    else if (strScenario == QStringLiteral("camview")) nRc = scenarioCamView(strRoot);       // 20261111 ZJH 相机路各自的调机图：预览替身 / 取样 / 画 ROI 底图是 CamB 那一帧、产线新帧不改它
    else if (strScenario == QStringLiteral("camcache")) nRc = scenarioCamCache(strRoot);     // 20261111 ZJH 相机路各自的调机图：不被目录重列清掉、节点删了条目清
    else if (strScenario == QStringLiteral("camiface")) nRc = scenarioCamIface(strRoot);     // 20261111 ZJH 这台相机所在那一路的调机图（接口）与标定向导取底图
    else if (strScenario == QStringLiteral("sigsrc2e")) nRc = scenarioSigSrc2e(strRoot);     // 20261112 ZJH 评审 B1：新建工位（没有 source 键）两台相机，先试跑再第一次写参数，调机图不被换
    else if (strScenario == QStringLiteral("sigsrc2c")) nRc = scenarioSigSrc2c(strRoot);     // 20261112 ZJH 评审 B1：同上，第一次写参数就是点「用最新一帧」
    else if (strScenario == QStringLiteral("sigsrc1c")) nRc = scenarioSigSrc1c(strRoot);     // 20261112 ZJH 评审 B1：单相机工位同样流程
    else if (strScenario == QStringLiteral("camgroup")) nRc = scenarioCamGroup(strRoot);     // 20261112 ZJH 评审 B2：相机路从第一路钉住的那组里取本相机的帧，切工位回来不变
    else if (strScenario == QStringLiteral("camgroupfb")) nRc = scenarioCamGroupFb(strRoot); // 20261112 ZJH 评审 B2：第一路那组里没有本相机的帧时退到最新一帧
    else if (strScenario == QStringLiteral("camlabel")) nRc = scenarioCamLabel(strRoot);     // 20261112 ZJH 评审 B5：多路一起存，顶栏结论是第一路那张的名字
    else if (strScenario == QStringLiteral("camnopin")) nRc = scenarioCamNoPin(strRoot);     // 20261112 ZJH 评审 B4：相机路没有图时大图不显示第一路的图、画 ROI 被拒
    else if (strScenario == QStringLiteral("pinfail")) nRc = scenarioPinFail(strRoot);       // 20261112 ZJH 评审 B7：用最新一帧被挡时撤销栈与重做历史不变
    else if (strScenario == QStringLiteral("pinsetup")) nRc = scenarioPinSetup(strRoot);          // 20261102 ZJH 钉图 P1 调机图钉住、试跑不换图、记进配方
    else if (strScenario == QStringLiteral("pinlive")) nRc = scenarioPinLive(strRoot);             // 20261102 ZJH 钉图 P2 改了当场重算、调手柄时结果上屏
    else if (strScenario == QStringLiteral("pinbusy")) nRc = scenarioPinBusy(strRoot);             // 20261102 ZJH 钉图 P2 忙时合并不丢最后一次
    else if (strScenario == QStringLiteral("pinselect")) nRc = scenarioPinSelect(strRoot);         // 20261102 ZJH 钉图 P2 点进工具就有结果、记录流不顶掉、训练存调机图
    else if (strScenario == QStringLiteral("pinprofile")) nRc = scenarioPinProfile(strRoot);       // 20261102 ZJH 钉图 P4b 幅值曲线在大图下面、拖线写阈值
    else if (strScenario == QStringLiteral("wavelock")) nRc = scenarioWaveLock(strRoot);           // 20261103 ZJH 卡尺波形图单击峰锁边
    else if (strScenario == QStringLiteral("wavefield")) nRc = scenarioWaveField(strRoot);         // 20261104 ZJH P3c 检测排法的卡尺页：1:2 分高、标题行、读数、锁边
    else if (strScenario == QStringLiteral("calfollow")) nRc = scenarioCalFollow(strRoot);         // 20261104 ZJH P3c 卡尺读数说明项（跟随谁）与按量测模式出读数
    else if (strScenario == QStringLiteral("calibgrab")) nRc = scenarioCalibGrab(strRoot);         // 20261107 ZJH 标定向导「从相机采一张」
    else if (strScenario == QStringLiteral("calibboards")) nRc = scenarioCalibBoards(strRoot);     // 20261107 ZJH 标定向导板型下拉（AlignSim 全部标定板）
    else if (strScenario == QStringLiteral("calibboards2")) nRc = scenarioCalibBoards2(strRoot);   // 20261107 ZJH T2：DM 码棋盘格 / Halcon 风格圆点板采图找板
    else if (strScenario == QStringLiteral("calibrecog")) nRc = scenarioCalibRecog(strRoot);       // 20261108 ZJH T3：没找到板时认板型、直接改好；内置板描述文件；打开已有标定还原
    else if (strScenario == QStringLiteral("calibscale")) nRc = scenarioCalibScale(strRoot);       // 20261111 ZJH P1：比例标定两种输入方式（量长度 / 手填 X、Y 像素当量）
    else if (strScenario == QStringLiteral("idlecam")) nRc = scenarioIdleCam(strRoot);               // 20261111 ZJH 读盘图像源的「相机」行只在多相机工位露
    else if (strScenario == QStringLiteral("calibpick")) nRc = scenarioCalibPick(strRoot);         // 20261111 ZJH P4 评审 T9：顶栏「标定」选相机弹窗
    else if (strScenario == QStringLiteral("calibcam")) nRc = scenarioCalibCam(strRoot);           // 20261111 ZJH P4：每台相机各自一份标定的向导（标哪台、复制、读不出、清最后一层、去畸变说明）
    else if (strScenario == QStringLiteral("calibmap")) nRc = scenarioCalibMap(strRoot);           // 20261111 ZJH P2：两层共存——向导说清层、只换自己那层、单独清除一层
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261026 ZJH 打结论行、直接终止本进程（见 UiChildSupport.h）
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

TEST_CASE("Q2b 评审修正轮：搜索选中不被刷新拽回；记录流不重建工作区、行内输入不被半截提交；插入后马上画出连线；改接输入图进方案；条件门不当触发删；断开必填被拒；撤销不拆仍在读的边；同步不进方案时一律拒写") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("fixes"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q2d-T5 编辑器：条件的两支——加条件支、加默认支、改挂一步可撤销、断开后撤销回来仍是默认支、拒绝不留半截；Q2d-T6 界面：工具流程画两支、工作区两个分支页签") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("branch"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q2d-T8 触发工位的界面：工具库插得到；被触发的工位顶上写由谁触发，点了切到那个工位那个节点（宿主跟得上）") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("trigger"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q2d-T10 群组：Ctrl+点选 → Ctrl+G 收成一摞（进方案不重建运行）、撤销重做；不凸拒；改名；Ctrl+U；删群组一步撤销回来") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("group"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q2d-T11 群组在工作区里：只露跨边界的、名字带成员；改值写到成员；改接 / 断开组外连接；组内不是候选；不能加触发与参数；不写耗时") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("groupws"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q5-T4 视图取样模式与预览条按钮：进 / 退取样、候选 / 确认 / 相反三态预览、确认态自清、与拖框互斥；「取样」「调优」不可用时灰并说原因、可用时点了发信号；评审 B-1：取样态下双击不适应窗口、不再记按下") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("touchview"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS touchview")));
}

TEST_CASE("Q5-T5 编辑器取样会话：不支持的工具灰并说原因；卡尺开取样（冻住、按钮按下）→ 悬停有预览与摘要 → 单击写进 ROI / 极性 / 阈值、一步撤销复原 → Ctrl 单击追加同类工具并写进它、明暗相反点明、撤销两步回去、连按两次重做都回来 → 换到不支持的工具 / Esc / 开框选都收尾解冻；评审修正：跟着基准走的、读派生图的没试跑开不了，试跑后框按这一帧的基准换回参考系写、调优换到这一帧再量、在它读的那张上取样且 Ctrl 追加不换回底图，又一轮试跑重取；几个键整批写一次；同值不推命令；追加写不进就不插") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("touch"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS touch")));
}

TEST_CASE("Q5-T6 调过的参数高亮与一键调优按钮：取样写进后工作区页签与属性面板编辑器亮、面板重建照亮、别的工具不亮、3 秒后清；「调优」把偏高的阈值调下来、顶栏写改了什么、一步撤销、已合适不推命令；评审 B-5：工作区页签的字不变色、属性面板区域行的摘要标签照旧变色") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("tuned"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tuned")));
}

TEST_CASE("Q16b-P2 editor touch: blob sampling writes gray and area ranges without the region, ctrl-click widens the same tool, opposite polarity is refused, matching points to the template page, tune is greyed") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("touchq16b"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS touchq16b")));
}

TEST_CASE("Q16c-P2 editor color teach: the image source keeps color, a click teaches the named class, ctrl merges into it, a new name adds a class, undo removes it, mixed colors refuse") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("touchcolor"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS touchcolor")));
}

TEST_CASE("Q17-P1 tool board: enum / text / switch tabs edit the solution with undo, clamping is reported, tabs added with + are saved on the node and read back, collapse removes them, the training area aims the property panel, the reference gate offers write anyway") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("toolboard"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS toolboard")));
}

TEST_CASE("Q13c-T3/T4 expose: tab menus expose and unexpose straight into the solution with one undo step; the tab and the tool box are marked; the page renames, adds, refuses slot clashes and bad slots, and updates values in place; images and operators are refused") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("expose"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS expose")));
}

TEST_CASE("Q13c-T3/T4 expose2: other stations' rows are read-only and keep problem text, locked parameters are refused, types change from DINT to INT, the page removes rows, cell renames go through the queued path, bad inputs are hinted, the panel does not widen") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("expose2"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS expose2")));
}

TEST_CASE("P2-a5 scope tags: on a recipe-layered solution connections are tagged solution and values recipe, with a hover; a single-file solution shows none") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("scopetags"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS scopetags")));
}

TEST_CASE("P2-b4a in-place box / train / mask undo: one session is one step, undo while drawing puts the box away first, the overwritten reference image and the removed mask file come back byte for byte, Ctrl+Z in a mask session undoes a stroke") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("undoinline"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS undoinline")));
}

TEST_CASE("P2-c3 source page cameras: exposure / gain per station camera edit live with one undo step (old value back to the camera), quick edits merge, run mode is not recorded, a rejected value leaves the solution and the spin alone, the image source camera combo writes the node with undo, pixel size and calibrate, operators see it greyed") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("sourcecams"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS sourcecams")));
}

// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」
TEST_CASE("11-03 multi-camera station from the source page: add a camera with undo, a new image source stands alone and takes the free camera or brings a new one, a read camera cannot be removed, choose another solution camera or a new one, run mode greys it") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("multicam"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS multicam")));
}

TEST_CASE("P2-d2 editor boxes follow the locate base: without a trial run, or when the locate failed this frame, a base-following caliper refuses to draw; after one a drawn box is written in the reference frame; a caliper under the image source writes as drawn") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("roibase"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("A3-a3b sample page: shows for an AI tool without a model, greyed in production mode and for operators, crops the trial input (whole / box following the base) as OK / NG with byte-exact undo / redo, picks from production lazily (NG only for NG, skipping samples already in the library), drops a batch after a recipe switch, keeps what was saved on stop, hides for other tools") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("samples"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS samples")));
}

TEST_CASE("A4-a4c train section: greyed below the gate, while the line runs (local) and without a shared folder (shared); a local job shows progress, blocks production, ends with the evaluation; deploy / import / rollback undoable; wrong kind refused; abandon writes stop; classify sends to labeling; operators greyed") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("train"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS train")));
}

// 20261029 ZJH P3 终审修 F2：插在中间接进链里（原位换线、出图的新工具让后继改读它的图、一步撤销）；分两支时接管全部后继；并列分支与条件后面不接管；拖进两个方框之间的空隙插在两者之间
TEST_CASE("P3-fix splice insert: inserting below a tool splices into the chain in place with the successor reading a new output image and one undo; a fan-out is taken over; a branch insert and a condition do not take over; a drop in the gap between two boxes lands between them") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("splice"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS splice")));
}

// 20261029 ZJH 审核 A8-3：选中群组框后工具库双击插入——锚点是群组拓扑序最后一个成员（与右键 / 拖放同口径），群组不被拆开
TEST_CASE("audit A8-3 insert with a group selected: a library double-click anchors on the group's topologically last member, so the new tool hangs after the group and the group still collapses") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("groupinsert"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS groupinsert")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 A8-2：删中间工具把后继接回它的前驱（原位、带分支标记、多前驱追加），一步撤销完全复原；条件被删时它的支不接回
TEST_CASE("audit A8-2 delete a middle tool: its successors are reconnected to its predecessors in place (first predecessor keeps the base, branch label kept, other predecessors appended), one undo restores everything, and a deleted condition's branches are not reconnected") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("unsplice"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS unsplice")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 A8-1：行内输入框开着时换了工具——框当场关、半截值不提交、工作区马上换成新工具；回车不把给旧工具的值写进新工具；非法文字失焦后换工具也不卡在旧页签
TEST_CASE("audit A8-1 inline edit then switch tool: the editor closes without committing, the workspace shows the new tool at once, Enter never writes the old tool's value into the new one, and an invalid edit that lost focus does not pin the old tabs") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("wsswitch"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS wsswitch")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 P3b2：同一工具有推迟的重建时再双击数值，新输入框开在露着的新页签上；文字页签双击后推迟的那一拍之前换了工具就放弃（不开到新工具上）
TEST_CASE("audit P3b2 workspace deferrals: a second double-click while the same tool's rebuild is deferred opens the editor on the live tab, and a text double-click is dropped when the tool changes before the deferred tick") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("wsdefer"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS wsdefer")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 P3b2：路径页签点值后推迟一拍才弹选文件框——那一拍之前换了同类型的工具就放弃（不弹给新工具），没换工具时照常弹
TEST_CASE("audit P3b2 workspace path deferral: a path click is dropped when the tool changes before the deferred tick, and still opens the file dialog when it does not") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("wspathdefer"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS wspathdefer")));   // 20261029 ZJH 结论行
}

// 20261101 ZJH P1-3（用户 11-01：刚插进来的卡尺点「在图上画」被拒）：没试跑就自动试跑一帧、回来自动进框选；换了节点作废；上游真没定到照旧拒并点名上游、只试跑一次
TEST_CASE("P1-3 draw on image without a trial run: one automatic trial run then the box draw starts; switching tools drops it; no base after the run is refused naming the upstream tool, without looping") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("drawtrial"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS drawtrial")));   // 20261101 ZJH 结论行
}

// 20261101 ZJH P1-3 后续（主控 11-01）：插入工具 / 改了上游定位工具的参数之后，上一轮试跑的输入基准作废，「在图上画」走自动试跑
TEST_CASE("P1-3 stale base: after a locate tool's parameter changes or a tool is inserted, draw on image runs a fresh trial instead of drawing with the old base") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("drawstale"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS drawstale")));   // 20261101 ZJH 结论行
}

// 20261101 ZJH P1-4（用户 11-01：顶栏提示被截断，只看得到半句）：放不下换行（最多两行、全文），两行还放不下才省略、悬停看全文
TEST_CASE("P1-4 editor top bar hint: a hint too long for one line wraps onto two lines in full; beyond two lines the second line ends with an ellipsis and the hover shows all; a short one stays on one line") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("hintwrap"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS hintwrap")));   // 20261101 ZJH 结论行
}

// 20261101 ZJH P2-1 / P2-2（用户 11-01 现场走查：PLC写的通道单击没反应、双击才能手打，没有通道时不知道去哪配，界面上没有新建 PLC 通道的入口）
TEST_CASE("P2-1/P2-2 PLC channel: the channel tab is a dropdown of word-capable channels with a missing one tagged; its last item creates a PLC channel through a dialog (default name, CommConfig check, red field error) into comm.channels and the node in one undo step") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("plcchannel"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS plcchannel")));   // 20261101 ZJH 结论行
}

// 20261101 ZJH P2-3（用户 11-01 现场走查：输出分配表是 JSON 原文，工作区显示 []，单击双击都没反应）
TEST_CASE("P2-3 PLC rows: the rows tab shows a summary instead of JSON and opens a table (result field, format, scale, word order, addresses; add / remove / move) that writes rows in the tool's shape on every committed edit with undo") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("plcrows"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS plcrows")));   // 20261101 ZJH 结论行
}

// 20261101 ZJH P2-4（用户 11-01 现场走查：试跑报「未指定通道名」、整站 NG，没说去哪里配）
TEST_CASE("P2-4 PLC trial errors: a trial run with no channel chosen or a channel missing from the solution says where to pick one and how to create one") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("plctrial"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS plctrial")));   // 20261101 ZJH 结论行
}

// 20261101 ZJH P2 追加（主控 11-01）：「发送结果」的通道也是手打文本——改成下拉（只列文本 / ASCII 通道），对话框不支持这两种协议就不给新建项、说去哪儿配
TEST_CASE("P2-5 send result channel: the channel tab is a dropdown of text / ascii channels with one undo; no new-channel item, it says where such channels are configured") {
    QString strOut;   // 20261101 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("sendchannel"), &strOut);   // 20261101 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261101 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261101 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS sendchannel")));   // 20261101 ZJH 结论行
}

// 20261102 ZJH P3-2（用户 11-01 现场走查第 9 条「测量只给 px」）：工位没标定、工具有像素结果时行内一条提示 + 去标定
TEST_CASE("P3-2 uncalibrated hint: a caliper on an uncalibrated station says its results are pixels and offers calibrate through the editor; a judge and a calibrated station show nothing") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibhint"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibhint")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH 工位下拉随方案刷新（原 TestBvTemplateUi 的 m2 / m11，BV 模板条用例随 BV 删除，这两条挪到这里）
TEST_CASE("station list: the editor's station drop-down widens for a long imported name, caps a huge one with a tooltip, and a host refresh after the loaded station is gone only refills it without stationSwitched") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("stationlist"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS stationlist")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH P4-3（用户 11-01 现场走查第 3 条）：选项不多于 8 个的下拉页签摆成带 ▾ 的下拉按钮、单击弹出全部选项；多于 8 个的照旧 ‹ › 并带 ▾
TEST_CASE("P4-3 enum drop-down: up to eight options show a drop-down button whose click pops every option; more than eight keep the step arrows and also carry the drop-down mark") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("enumdrop"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS enumdrop")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH P4-4（用户 11-01 现场走查第 4 条）：图片文件夹来源时工作区路径页签选目录（与属性表同一口径）
TEST_CASE("P4-4 path tab: with the image source set to a folder the image path tab opens a folder picker; a single image opens a file picker") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pathfolder"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pathfolder")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH 钉图 P1（用户 11-02「一运行图像就变了，模板之所以叫模板就是在固定的一张图上做所有工具」）
TEST_CASE("multi-source view: with two folder-source image sources, a node on route 2 shows and samples route 2's own picture before and after a trial run, route 1 keeps no stand-in") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("multiview"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS multiview")));
}

// 20261111 ZJH 多图像源调机图四件事
TEST_CASE("multi-source setup image: on route 2 the chip names route 2's picture, next / previous / open file change route 2's setupImage with a run and an undo step, route 1 and a single-source flow are untouched") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routepin"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routepin")));
}

TEST_CASE("multi-source setup image: when route 1 has no picture the other routes still pin their own and stay put across runs, route 1 reports its own error") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routefirstbad"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routefirstbad")));
}

TEST_CASE("multi-source setup image: an unreadable first picture in a folder is skipped for the first readable one on every route; nothing readable leaves the source to read and report by itself") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routefolderbad"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routefolderbad")));
}

TEST_CASE("multi-source setup image: drawing a box on a route 2 tool shows route 2's picture before and after a trial run, route 1 keeps its own") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routeroi"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routeroi")));
}

// 20261111 ZJH 多图像源调机图评审修正
TEST_CASE("multi-source review S1/G5/G1: flipping route 2 keeps one cached frame per route, a valid stored picture never re-lists the folder, pointing route 2 at another folder drops the old folder's picture and says why") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routecache"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routecache")));
}

TEST_CASE("GeoCalc edge drop-down: a single-edge caliper greys out second edge and midpoint in both the workspace menu and the property panel, the stored value stays, pair mode greys nothing") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("geoedgeoff"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS geoedgeoff")));
}

TEST_CASE("multi-source pin cache: entries of deleted or renamed image sources are dropped at the next trial run") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routeclean"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routeclean")));
}

TEST_CASE("multi-source pin cache: a folder whose modification time never changes is listed again after 5 seconds, explicit actions list it at once") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routedirttl"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routedirttl")));
}

TEST_CASE("multi-source review L4: when route 1 has no picture and only other routes are pinned, replacing a pinned picture makes the old result stale") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routeident"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routeident")));
}

TEST_CASE("multi-source review G2/L2: training and the mask session on a route 2 tool use route 2's picture, and a failed inline edit leaves no keep-the-stand-in flag") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routemask"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routemask")));
}

TEST_CASE("multi-source recheck: a route 2 tool whose route has no pinned picture does not train on route 1's picture") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routeempty"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routeempty")));
}

TEST_CASE("multi-source review G3/G4: switching a geo calc to mm on any route no longer warns about the station calibration, and changing the unit of a value already in the CPK items still says so") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routeunit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routeunit")));
}

TEST_CASE("multi-source review G3: a single-route single-camera station gets no calibration warning when a geo calc goes to mm") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routeunit1"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routeunit1")));
}

TEST_CASE("multi-source review L1: with route 1 a camera without a frame and route 2 a folder, editing a parameter neither auto-runs nor reports that a frame is needed") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routemixed"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routemixed")));
}

TEST_CASE("multi-source review L5: with the first image source disabled the editor's first route is the run screen's first route") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("routefirstoff"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS routefirstoff")));
}

TEST_CASE("pin multi-camera: a main setup frame read back from the recipe asset is tagged with the first camera, and route 2 (CamB) draws its own stored asset instead of eating the main camera's") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pincam2"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pincam2")));   // 20261111 ZJH 结论行
}

TEST_CASE("pin multi-camera: when the first route names a camera other than the table's first, use latest frame stores that camera's pixels and the reloaded asset is tagged with it") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pincamswap"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pincamswap")));   // 20261111 ZJH 结论行
}

TEST_CASE("pin multi-camera: an old asset (main camera's pixels, no camera name) is not tagged when the first route names another camera") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pincamold"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pincamold")));   // 20261111 ZJH 结论行
}

TEST_CASE("pin multi-camera: a mixed station (two cameras, first enabled image source reads a file) does not tag its main setup frame") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pincammixed"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pincammixed")));   // 20261111 ZJH 结论行
}

TEST_CASE("pin multi-camera: a single-camera station's frame read back from the recipe asset stays untagged and route 2 still eats the main frame") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pincam1"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pincam1")));   // 20261111 ZJH 结论行
}

TEST_CASE("camera route setup image: use latest frame on route 1 stores one asset per camera route in one undo step, and after a reload route 2 draws its own stored picture") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camlatest"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camlatest")));   // 20261111 ZJH 结论行
}

TEST_CASE("camera route setup image: selecting route 2 shows its own chip, greys the step buttons, use latest frame and open file write only route 2's setupImage") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camselect"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camselect")));   // 20261111 ZJH 结论行
}

TEST_CASE("camera route setup image: without any asset the preview stand-in, the sampling picture and the box-drawing base of route 2 are CamB's pinned frame, and newer line frames do not change it") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camview"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camview")));   // 20261111 ZJH 结论行
}

TEST_CASE("camera route setup image: the pinned frame survives forceSecondaryDirRescan and the 5 second relist limit, and the cache entry goes when the node is deleted") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camcache"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camcache")));   // 20261111 ZJH 结论行
}

TEST_CASE("camera route setup image: setupFrameOfCamera gives the pinned frame of the route a camera is on, independent of the selected node, and the calibration base frame picks it without a fallback note") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camiface"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camiface")));   // 20261111 ZJH 结论行
}

TEST_CASE("camera route review B1: on a freshly built station (no source key) the first parameter write on the image source does not swap the pinned main frame, and use latest frame afterwards pins the clicked group with its peers") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("sigsrc2e"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS sigsrc2e")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B1: on a freshly built station the first write is use latest frame itself: the pinned main frame stays the clicked group, route 2 eats its own camera at once, a later parameter write does not swap it") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("sigsrc2c"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS sigsrc2c")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B1: a single-camera station with no source key keeps the in-memory pinned frame after use latest frame and after a later parameter write") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("sigsrc1c"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS sigsrc1c")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B2: a camera route without its own asset takes its frame from the group route 1 is pinned to, and stays on it after switching station away and back") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camgroup"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camgroup")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B2: when route 1's pinned group has no frame of the camera, the camera route falls back to the newest frame") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camgroupfb"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camgroupfb")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B5: use latest frame on route 1 stores every camera route but the conclusion names route 1's picture, not the last camera's") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camlabel"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camlabel")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B4: a camera route without a picture shows a blank base with a hint instead of route 1's picture, drawing a box is refused, and everything works once a picture is stored") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("camnopin"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS camnopin")));   // 20261112 ZJH 结论行
}

TEST_CASE("camera route review B7: a refused use latest frame leaves the undo stack and the redo history untouched") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pinfail"), &strOut);   // 20261112 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261112 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261112 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pinfail")));   // 20261112 ZJH 结论行
}

TEST_CASE("pin P1 setup image: a folder source's trial runs stay on the pinned picture, next changes it and runs, undo goes back, a production record does not change it, it is stored in the recipe, use latest frame pins a camera frame as a recipe asset") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pinsetup"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pinsetup")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH P4-8（用户 11-01 现场走查待复核）：选中一个节点后在工具库里真双击「卡尺」，流程多一个卡尺、接在选中的下面
TEST_CASE("P4-8 tool library double click: a real mouse double click on the caliper row inserts a caliper below the selected tool") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("libdblclick"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS libdblclick")));   // 20261102 ZJH 结论行
}

// 20261104 ZJH P1 评审第 9 条：流程清单双击——独立编辑器照旧只运行本节点；宿主接管（工具流程区「列表」）同画布双击
TEST_CASE("S2 flow list double click: in the standalone editor a double-click runs only that node as before; once hosted by the tool flow area it goes the canvas double-click way") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("listdblclick"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS listdblclick")));   // 20261104 ZJH 结论行
}

// 20261104 ZJH P2b：工作区的检测排法开关——缺省旧样子；开了现场档全上卡、「+」藏、标题一句、读数（没过标红）、「列表 / 画布」管连接部件；装配模式压过它；关了回旧样子
TEST_CASE("P2b workspace field layout switch: the standalone editor keeps the classic look; turned on, every shown field-tier param is a card with its name on top behind an input image card, the + buttons go, the title says where the input comes from, readouts show units and turn red when failed, list / canvas toggles the wiring; assembly mode overrides it; turned off it is classic again") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("fieldws"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS fieldws")));   // 20261104 ZJH 结论行
}

// 20261104 ZJH P2 评审第 3、4 条：整页右栏引用格式的文字行右键「选引用…」开工作区那同一个选择器、写进方案一步撤销；摘要行只读、悬停说去哪改
TEST_CASE("P2 review side pick: a reference-format side row offers 选引用… with the workspace's picker and writes the pick as one undo step; a row showing a summary is read-only and says where to change it") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("sidepick"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS sidepick")));   // 20261104 ZJH 结论行
}

// 20261102 ZJH 钉图 P2（用户 11-02「卡尺没有像 visionpro 一样直接生效能看到抓到的边」「还是不对每次都要运行」）：改了就在调机图上当场重算
TEST_CASE("pin P2 live recompute: entering runs the flow, drawing a caliper box recomputes on the pinned image and shows the edge while the handles stay, a parameter change recomputes on the fast path, red only on errors, auto run off stays manual") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pinlive"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pinlive")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH 钉图 P2：忙时合并，不丢最后一次；忙时手点的试跑跑完接着跑
TEST_CASE("pin P2 busy: changes while a run is going are merged into one catch-up run with the last value; a trial click while busy runs once the current one is done") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pinbusy"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pinbusy")));   // 20261102 ZJH 结论行
}

// 20261102 ZJH 钉图 P2：点进没结果的工具自动跑到它；记录流不顶掉调机画面；画区域即训练存的是调机图
TEST_CASE("pin P2 select: selecting a tool with no result runs up to it and one with a result does not; a production record leaves the pinned editor image alone; a model box saves the setup image as reference") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pinselect"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pinselect")));   // 20261102 ZJH 结论行
}

TEST_CASE("pin P4b profile: selecting a caliper shows its amplitude profile under the image without the expert switch; dragging the threshold line writes it, recomputes and is undoable; a tool without a profile hides the chart") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("pinprofile"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS pinprofile")));   // 20261102 ZJH 结论行
}

// 20261103 ZJH 用户 11-03「这个曲线图不友好，不像 visionpro，跟你参考的 demo 也不一样」
TEST_CASE("11-03 caliper waveform chart: an auto caliper shows the DEMO-style waveform, a click on the edge peak locks that edge in one undo step, a click away from peaks says to click a peak") {
    QString strOut;
    const int nRc = runToolUiChildProcess(QStringLiteral("wavelock"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wavelock")));
}

// 20261104 ZJH P3c（设计 §4 P3「卡尺」）：检测排法的卡尺页
TEST_CASE("P3c caliper page: the waveform takes a third of the image area and keeps its minimum, the title follows method / sigma / threshold / result, readouts show the value, edge 1 and selectable edges, a peak click still locks") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("wavefield"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS wavefield")));   // 20261104 ZJH 结论行
}

// 20261104 ZJH P3c：卡尺读数末尾「位置跟随谁」、按量测模式出读数
TEST_CASE("P3c caliper readouts: the position note says which locating tool it follows in the title bar's wording, edge 2 only in pair mode, classic and other tools have no notes") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calfollow"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calfollow")));   // 20261104 ZJH 结论行
}

// 20261107 ZJH 标定向导「从相机采一张」（用户 11-07「这个内参标定不能直接相机采图做标定」）
TEST_CASE("calibgrab ui: the calib wizard grabs board images from the camera into the station's calib image folder without overwriting, finds the board on the spot and marks it, blocks next below 3 usable, deletes grabbed files but not picked ones, explains line frames, lists the alignment station's cameras") {
    QString strOut;   // 20261107 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibgrab"), &strOut);   // 20261107 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261107 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261107 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibgrab")));   // 20261107 ZJH 结论行
}

// 20261107 ZJH 标定向导板型下拉（用户 11-07「要支持 AlignSim 所有的标定板」）
TEST_CASE("calibboards2 ui: DM chessboard (AlignSim codes, 2.5 mm) and Halcon-style dot boards are grabbed, found and marked with their notes; the Halcon-style check key includes the lens; three Halcon-style shots solve") {
    QString strOut;   // 20261107 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibboards2"), &strOut);   // 20261107 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261107 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261107 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibboards2")));   // 20261107 ZJH 结论行
}

// 20261108 ZJH T3 标定向导认板型（用户 11-08 21:03「还是不行」）
TEST_CASE("calibrecog ui: on the HALCON official plate a grabbed Halcon-style 10x7 board is recognised and the board type / cols / rows are fixed with all shots re-checked; with a usable shot already there it only asks; built-in description drop-down; an existing calibration restores its board type") {
    QString strOut;   // 20261108 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibrecog"), &strOut);   // 20261108 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261108 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261108 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibrecog")));   // 20261108 ZJH 结论行
}

// 20261111 ZJH P1 标定向导比例页的手填像素当量（用户 11-11）
TEST_CASE("calibscale ui: the scale page offers measure-a-length and direct pixel-equivalent entry; direct entry takes X and Y separately (with a same-tick), solves, saves and reads back X != Y; the measured path is unchanged") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibscale"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibscale")));   // 20261111 ZJH 结论行
}

// 20261111 ZJH P2 标定向导两层共存（用户 11-11）
TEST_CASE("calibmap ui: with two layers on file the wizard lists them and says which layer the chosen mode replaces and keeps; doing the scale replaces only the mapping layer; clearing a layer asks first (No changes nothing, Yes saves and closes)") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibmap"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibmap")));   // 20261111 ZJH 结论行
}

// 20261111 ZJH 读盘图像源的「相机」行只在多相机工位露（用户 11-11）
TEST_CASE("idlecam ui: with a folder source the image source's camera row shows only on a multi-camera station; a single-camera station hides it; a camera source is unchanged") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("idlecam"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS idlecam")));   // 20261111 ZJH 结论行
}

// 20261111 ZJH P4 评审 T9：顶栏「标定」选相机弹窗
TEST_CASE("calibpick ui: the top-bar calibrate asks which camera on a multi-camera inspection station (listing each camera's state; cancel emits nothing), passes an explicit camera straight through, and never asks on a single-camera or alignment station") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibpick"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibpick")));   // 20261111 ZJH 结论行
}

// 20261111 ZJH P4 标定向导按相机（用户 11-11）+ 评审 T8 / T12 / T13
TEST_CASE("calibcam ui: the wizard calibrates one named camera into its own file without touching the primary camera's; manual copy asks first (No writes nothing) and copies both layers marked 'copied from'; an unreadable existing file is called out and guarded; clearing the last layer hands back an empty path; the undistorted-pixel note shows only with an intrinsics layer") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibcam"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibcam")));   // 20261111 ZJH 结论行
}

TEST_CASE("calibboards ui: one board card, the board-type drop-down shows only its own fields, grabbed synthetic dot boards are found with 70 dots and marked, next blocked below 3 usable, invert toggles the marks, and the dot boards solve") {
    QString strOut;   // 20261107 ZJH 子进程输出
    const int nRc = runToolUiChildProcess(QStringLiteral("calibboards"), &strOut);   // 20261107 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261107 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261107 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calibboards")));   // 20261107 ZJH 结论行
}
