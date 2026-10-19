// 20261019 ZJH Q14a 操作员界面设计器的界面用例（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md）。
// 同 TestAsmUi / TestToolFlowUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --uidesign-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、std::_Exit 收尾；父进程只看退出码与输出。
//
// 场景：
//   runplace  T3 生产态自由摆放：按登录角色挑运行视图；几何 = 设计矩形按比例映射；Z 顺序 = 先后；中央区改尺寸重算；
//             换运行视图不重建实例（同一个部件）；换文档整批重建；认不出的种类跳过；窗口实宽不变且不超过 1600 × 900
//   designer  T4 设计页：调机态打开成第 4 号子页、盖满中央区；控件库按类目、本视图已有的内建面板灰掉；双击插入 → 预览是真控件、属性面板改文字即生效；
//             停手 0.5 s 存盘；改宽守最小尺寸；撤销；方向键（接住快捷键覆盖）；鼠标拖动吸网格、拖手柄改大小、拉框多选；右键菜单可点项；
//             加视图、就地改名、主视图不能关；遮挡提示；「完成」→ 回工作台、收尾存盘、运行画面换成新文档、生产态按它摆；窗口实宽不变
//   designer2 T4 设计页的去留：回生产态先把改动交给运行画面、页面与撤销历史留着；再点「界面」不重开；换型（closeUiDesigner）存完关；
//             换成操作员（没有改界面权限）自动存完关
//   runplace2 评审修正：两个视图里同号的实例是两个部件（B-2）、按钮 / 灯 / 图像显示实例（B-13）、藏着的图像不白喂、上屏补喂（A-M12）、
//             种类表最小尺寸不小于部件下限（A-5）、生产态调 openUiDesigner 不开（B-12）、调机态改尺寸不被自由摆放改位置（B-10）
//   designer3 评审修正：页签就地改名（打了字再双击 / 关页先交、不闪退，A-S1）、没回车的输入交给原来的视图（A-I3）、被拒的值换回（A-M9）、
//             快捷键覆盖真的接住（B-5）、工作区交互（抖动点击、整群拖按抓的那个吸、Ctrl 拉框、右键先选中、守最小尺寸、拖放插入，B-20）、
//             推迟重建（B-4）、属性编辑器各分支（B-21）、多选对齐按钮（A-1）、复制后粘贴可点（A-3）、状态行选中说明（A-2）、
//             主视图页签不漏关闭叉（A-M2）、网格开关（B-22）、存不到要说并重试（A-7）、关页关掉开着的右键菜单（A-I1）、关窗先存（B-8）
//   system    Q14b 产线控制控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md）：没给运行时全灰；
//             执行控制启停 / 单次、按钮启停跟着变字（填了标题的不变）、执行状态两套配色、受控时灰、拨接管开关接管 / 交还（操作员拨不动）、
//             出错时连续那颗是复位、忙时全灰、确认报警按钮、设计页预览是真控件、属性重配（不显示单次、自定义字）；
//             评审补：点了排在事件循环里（点完当场还没执行）、悬停全等、交还撞车不说「已交还」、预览跟着属性重配
//   syswidgets Q14b 评审补（控件本身，不接运行画面）：横排单次在左 / 竖排单次在上、50 × 20 也按得中、背景；按下松开的判据（滑到另一颗、
//             按住期间变灰或换命令、灰着按下、双击只算一次、按住时藏起来）；悬停提示事件；取像素核图标随命令、灰掉、按下压暗；
//             字块（没有运行时只画破折号、出错 / 忙不用自定义字、三套字色、清空底色回落主题、字体与对齐）；开关（句柄位置与颜色、拨的判据、
//             高大于宽不出轨道）；认不出的动作永远灰、按钮不抢焦点；报警面板两条确认路
#include <doctest/doctest.h>

#include "AppMode.h"            // 生产态 / 调机态
#include "BuiltinTools.h"       // 内置流程工具（编辑器接管调机态要它）
#include "FlowEditController.h" // 编辑器（调机态盖页要接管了编辑器才摆）
#include "PluginHost.h"         // 插件注册表
#include "UiDesignCanvas.h"     // 被测：设计页工作区
#include "UiDesignerPage.h"     // 被测：设计页
#include "UiPropertyPanel.h"    // 被测：属性面板
#include "AppSettings.h"        // 设置作用域（子进程写临时目录）
#include "Audit.h"              // 20261019 ZJH Q14b：审计执行者（接管人记在它头上）
#include "DesignWidgets.h"      // 被测：标签 / 矩形
#include "LineResults.h"        // 20261019 ZJH Q14b：结果汇集器（单次运行收尾）
#include "LineRuntime.h"        // 20261019 ZJH Q14b：产线运行时（场景 system）
#include "SystemWidgets.h"      // 20261019 ZJH Q14b 被测：执行控制 / 执行状态 / 接管开关
#include "UiEditSession.h"      // 20261019 ZJH Q14b：设计页预览（工作区 + 会话）
#include "BoundWidgets.h"       // 被测：数值
#include "Logger.h"             // 子进程日志写临时目录
#include "Paths.h"              // 子进程根目录
#include "PermGuard.h"          // 登录 / 注销（换运行视图）
#include "RailBar.h"            // 内建面板：工位节点栏
#include "RunWindow.h"          // 被测：运行画面
#include "StationTile.h"        // 被测：图像显示实例（件号核喂没喂到）
#include "StatusFooter.h"       // 底栏提示（设计页存不到时也说）
#include "Solution.h"           // 内存方案
#include "StationGrid.h"        // 内建面板：工位画面
#include "StatsPanel.h"         // 内建面板：统计
#include "Theme.h"              // 主题设置作用域
#include "ToolRegistry.h"       // 注册表
#include "UiCatalog.h"          // 缺省属性（uiDefaultProps）
#include "UiDoc.h"              // 画面文档
#include "UiGeometry.h"         // 映射（核几何）
#include "VerdictBlock.h"       // 内建面板：判定块

#include <HalconCpp.h>           // 造一帧（喂图像显示）
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTabBar>
#include <QTreeWidget>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QHelpEvent>          // 20261019 ZJH Q14b 评审补：合成悬停提示事件
#include <QTableWidget>        // 20261019 ZJH Q14b 评审补：报警面板的确认格
#include <QToolTip>            // 20261019 ZJH Q14b 评审补：核悬停提示的字
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTemporaryDir>
#include <QShortcut>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <cmath>
#include <cstdio>
#include <string>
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
// 20261019 ZJH 子进程一侧
// ============================================================================

int g_nFails = 0;   // 20261019 ZJH 本场景失败条数

// 20261019 ZJH 断言：不过就打一行 FAIL 并计数（不中断场景，后面的照样跑）
void expect(bool bOk, const char* szWhat, const QString& strDetail = QString()) {
    std::printf("%s %s %s\n", bOk ? "ok  " : "FAIL", szWhat, bOk ? "" : qPrintable(strDetail));
    std::fflush(stdout);
    if (!bOk) ++g_nFails;
}

// 20261019 ZJH 推事件循环（含 deleteLater）
void pump(int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

// 20261019 ZJH 矩形写成字（不过时打出来）
QString rectText(const QRect& rc) {
    return QStringLiteral("(%1,%2 %3x%4)").arg(rc.x()).arg(rc.y()).arg(rc.width()).arg(rc.height());
}

// 20261019 ZJH 台架：两个本机检测工位的内存方案 + 运行画面（不接编辑器：生产态用例用不着）
struct DesignUiRig {
    qv::ToolRegistry registry;                                                  // 20261019 ZJH 空注册表（工位流程是空的）
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("ui-design"));   // 20261019 ZJH 内存方案
    std::unique_ptr<RunWindow> pWin;                                            // 20261019 ZJH 运行画面（堆上：_Exit 前不析构）
    std::unique_ptr<FlowEditController> pEditor;                               // 20261019 ZJH T4：编辑器（调机态盖页要接管了编辑器才摆）

    bool setUp(bool bEditor = false, const QString& strRoot = QString()) {
        for (const char* sz : {"S1", "S2"}) {   // 20261019 ZJH 两个本机工位（名字 ASCII：日志里好认）
            qv::StationDef st;
            st.strName = QString::fromLatin1(sz);
            st.strExecutor = QStringLiteral("local");
            st.trigger = qv::TriggerMode::Software;
            sol.stations.push_back(st);
        }
        if (bEditor) {   // 20261019 ZJH 与组合根同口径：真插件 + 内置流程工具
            qv::PluginHost host;
            host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
            QString strErr;
            qv::registerBuiltinFlowTools(registry, &strErr);
        }
        pWin = std::make_unique<RunWindow>(sol, registry, QVector<qv::PluginRecord>());
        if (bEditor) {
            pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));
            pWin->setFlowEditor(pEditor.get());
        }
        pWin->resize(1600, 900);
        pWin->show();
        pump(150);
        AppMode::instance().setMode(AppMode::Mode::Run);   // 20261019 ZJH 生产态（设置已指到临时目录，落盘不碰用户的）
        pump(100);
        return pWin->panelHost() != nullptr;
    }
    // 20261019 ZJH 中央区上的映射几何（与 FreePlacer 同一个函数）
    QRect mapped(const QRect& rcDesign, const QSize& szDesign = QSize(1200, 800)) const {
        return uiMapRect(rcDesign, szDesign, pWin->panelHost()->size());
    }
};

// 20261019 ZJH 两个视图的文档：view1（操作员）= 工位画面 + 判定块 + 矩形底框 + 叠在上面的标签 + 数值；view2（工程师、管理员）= 工位栏 + 统计
UiDoc twoViewDoc() {
    UiDoc doc;
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("操作员画面");
    QVariantMap mapLabel = uiDefaultProps(QStringLiteral("label"));
    mapLabel.insert(QStringLiteral("text"), QStringLiteral("一号线"));
    QVariantMap mapNum = uiDefaultProps(QStringLiteral("numeric"));
    mapNum.insert(QStringLiteral("station"), QStringLiteral("S1"));
    mapNum.insert(QStringLiteral("source"), QStringLiteral("找圆.diameter"));
    v1.vecWidgets << UiWidget{QStringLiteral("image"), QStringLiteral("image"), QRect(0, 0, 800, 800), {}}
                  << UiWidget{QStringLiteral("verdict"), QStringLiteral("verdict"), QRect(800, 0, 400, 200), {}}
                  << UiWidget{QStringLiteral("rect#1"), QStringLiteral("rect"), QRect(800, 200, 400, 600), uiDefaultProps(QStringLiteral("rect"))}
                  << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(820, 220, 200, 40), mapLabel}
                  << UiWidget{QStringLiteral("numeric#1"), QStringLiteral("numeric"), QRect(820, 300, 300, 200), mapNum}
                  << UiWidget{QStringLiteral("gauge#1"), QStringLiteral("gauge"), QRect(0, 0, 50, 50), {}};   // 20261019 ZJH 认不出的种类：跳过
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("工程师画面");
    v2.vecWidgets << UiWidget{QStringLiteral("rail"), QStringLiteral("rail"), QRect(0, 0, 300, 800), {}}
                  << UiWidget{QStringLiteral("stats"), QStringLiteral("stats"), QRect(300, 0, 900, 800), {}};
    doc.vecViews = {v1, v2};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view2"), QStringLiteral("view2")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 中央区里某个部件在孩子表里排第几（raise 会把它挪到末尾：排得越后越在上面）
int stackIndex(QWidget* pHost, QWidget* w) {
    return static_cast<int>(pHost->children().indexOf(w));
}

// 20261019 ZJH 场景 runplace（T3）
int scenarioRunPlace() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 工程师：看 view2
    pump(150);
    pWin->setUiDoc(twoViewDoc());
    pump(200);
    expect(pWin->runViewId() == QStringLiteral("view2"), "engineer sees the engineer run view", pWin->runViewId());
    auto* pRail = pWin->findChild<RailBar*>();
    auto* pStats = pWin->findChild<StatsPanel*>();
    auto* pVerdict = pWin->findChild<VerdictBlock*>();
    auto* pGrid = pWin->findChild<StationGrid*>();
    expect(pRail && pStats && pVerdict && pGrid, "built-in panels exist");
    if (!pRail || !pStats || !pVerdict || !pGrid) return 1;
    expect(pRail->isVisible() && pRail->geometry() == pRig->mapped(QRect(0, 0, 300, 800)), "rail is placed by the mapped design rect",
           rectText(pRail->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()));
    expect(pStats->isVisible() && pStats->geometry() == pRig->mapped(QRect(300, 0, 900, 800)), "stats is placed by the mapped design rect", rectText(pStats->geometry()));
    expect(pRail->parentWidget() == pHost && pStats->parentWidget() == pHost, "built-in panels stay children of the panel host");
    expect(!pVerdict->isVisible() && !pGrid->isVisible(), "panels not in the run view are hidden");
    expect(pWin->findChildren<LabelWidget*>().isEmpty(), "instances of the other view are not built yet");

    PermGuard::instance().logout();   // 20261019 ZJH 注销：操作员 → view1
    pump(200);
    expect(pWin->runViewId() == QStringLiteral("view1"), "operator sees the operator run view", pWin->runViewId());
    expect(pGrid->isVisible() && pGrid->geometry() == pRig->mapped(QRect(0, 0, 800, 800)), "image grid placed", rectText(pGrid->geometry()));
    expect(pVerdict->isVisible() && pVerdict->geometry() == pRig->mapped(QRect(800, 0, 400, 200)), "verdict placed", rectText(pVerdict->geometry()));
    expect(!pRail->isVisible() && !pStats->isVisible(), "the engineer view's panels are hidden");
    const QList<LabelWidget*> lstLabels = pWin->findChildren<LabelWidget*>();
    const QList<RectWidget*> lstRects = pWin->findChildren<RectWidget*>();
    const QList<NumericPanel*> lstNums = pWin->findChildren<NumericPanel*>();
    expect(lstLabels.size() == 1 && lstRects.size() == 1 && lstNums.size() == 1, "one label, one rectangle, one numeric built");
    if (lstLabels.size() != 1 || lstRects.size() != 1 || lstNums.size() != 1) return 1;
    QPointer<LabelWidget> pLabel = lstLabels.first();
    RectWidget* pRect = lstRects.first();
    NumericPanel* pNum = lstNums.first();
    expect(pLabel->parentWidget() == pHost && pRect->parentWidget() == pHost && pNum->parentWidget() == pHost, "instances are children of the panel host");
    expect(pLabel->text() == QStringLiteral("一号线"), "label text from props", pLabel->text());
    expect(pNum->station() == QStringLiteral("S1"), "numeric bound from props", pNum->station());
    expect(pLabel->geometry() == pRig->mapped(QRect(820, 220, 200, 40)), "label placed", rectText(pLabel->geometry()));
    expect(stackIndex(pHost, pVerdict) < stackIndex(pHost, pRect) && stackIndex(pHost, pRect) < stackIndex(pHost, pLabel)
               && stackIndex(pHost, pLabel) < stackIndex(pHost, pNum),
           "z order follows the widget order (later on top)");

    pWin->resize(1400, 800);   // 20261019 ZJH 中央区变小：按比例重算
    pump(250);
    expect(pLabel->geometry() == pRig->mapped(QRect(820, 220, 200, 40)), "label re-placed after the host resized", rectText(pLabel->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()));
    expect(pGrid->geometry() == pRig->mapped(QRect(0, 0, 800, 800)), "grid re-placed after the host resized", rectText(pGrid->geometry()));
    pWin->resize(1600, 900);
    pump(250);
    expect(pWin->width() == 1600 && pWin->height() <= 900, "window keeps its width and stays within 1600 x 900",
           QStringLiteral("%1 x %2").arg(pWin->width()).arg(pWin->height()));

    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 换回工程师：实例藏起、不删
    pump(200);
    expect(pLabel && !pLabel->isVisible(), "the operator view's label is hidden but kept");
    PermGuard::instance().logout();
    pump(200);
    expect(pLabel && pLabel->isVisible() && pWin->findChildren<LabelWidget*>().size() == 1, "switching back reuses the same label widget");

    pWin->setUiDoc(twoViewDoc());   // 20261019 ZJH 换文档：实例整批重建
    pump(200);
    expect(!pLabel, "a new document drops the old instance");
    expect(pWin->findChildren<LabelWidget*>().size() == 1, "and builds a fresh one");
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 开发时看样子用：设了环境变量 QUARTZ_UIDESIGN_SHOT（目录）就把窗口抓成 <目录>/<名字>.png；不设什么都不做（正式跑用例不截）
void devShot(QWidget* w, const char* szName) {
    const QString strDir = qEnvironmentVariable("QUARTZ_UIDESIGN_SHOT");
    if (strDir.isEmpty()) return;
    w->grab().save(strDir + QLatin1Char('/') + QLatin1String(szName) + QStringLiteral(".png"));
}

// 20261019 ZJH 存盘回调收到的（停手存盘、收尾存盘）
struct SaveLog {
    QVector<UiDoc> vecDocs;    // 20261019 ZJH 每次存的文档
    QVector<bool>  vecFinal;   // 20261019 ZJH 每次是不是收尾那一次
    QString        strFail;    // 20261019 ZJH 非空 = 这一次存不到（原因），不记进上面两张表
    int            nFailed = 0;   // 20261019 ZJH 存不到了几次
};

// 20261019 ZJH 打开设计页的上下文（检测出厂文档、两个工位、存盘记进 pLog）
UiDesignContext designContext(RunWindow* pWin, SaveLog* pLog) {
    UiDesignContext ctx;
    ctx.doc = pWin->uiDoc();
    ctx.lstStations = {QStringLiteral("S1"), QStringLiteral("S2")};
    ctx.mapSources.insert(QStringLiteral("S1"), {QStringLiteral("找圆.diameter")});
    ctx.fnSave = [pLog](const UiDoc& doc, bool bFinal) {
        if (!pLog->strFail.isEmpty()) {   // 20261019 ZJH 注入失败
            ++pLog->nFailed;
            return pLog->strFail;
        }
        pLog->vecDocs << doc;
        pLog->vecFinal << bFinal;
        return QString();   // 20261019 ZJH 存好了
    };
    return ctx;   // 20261019 ZJH 返回上下文
}

// 20261019 ZJH 控件库里某种类的那一行
QTreeWidgetItem* libraryItem(QTreeWidget* pTree, const QString& strKind) {
    for (int c = 0; c < pTree->topLevelItemCount(); ++c) {
        QTreeWidgetItem* pCat = pTree->topLevelItem(c);
        for (int i = 0; i < pCat->childCount(); ++i) {
            if (pCat->child(i)->data(0, Qt::UserRole).toString() == strKind) return pCat->child(i);
        }
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 在工作区上按 / 拖 / 放（真鼠标事件：与用户拖动同一条路）
void mouseDrag(QWidget* w, const QPoint& ptFrom, const QPoint& ptTo, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(ptFrom), w->mapToGlobal(QPointF(ptFrom)), Qt::LeftButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &press);
    const QPoint ptMid = (ptFrom + ptTo) / 2;   // 20261019 ZJH 中途一下（超过拖动距离）
    QMouseEvent move1(QEvent::MouseMove, QPointF(ptMid), w->mapToGlobal(QPointF(ptMid)), Qt::NoButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &move1);
    QMouseEvent move2(QEvent::MouseMove, QPointF(ptTo), w->mapToGlobal(QPointF(ptTo)), Qt::NoButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &move2);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(ptTo), w->mapToGlobal(QPointF(ptTo)), Qt::LeftButton, Qt::NoButton, eMods);
    QApplication::sendEvent(w, &release);
}

// 20261019 ZJH 按一个键（直送部件：与有焦点时的按键同一个处理函数）
void sendKey(QWidget* w, int nKey, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    QKeyEvent press(QEvent::KeyPress, nKey, eMods);
    QApplication::sendEvent(w, &press);
}

// 20261019 ZJH 设计页里当前视图某控件的设计矩形
QRect designRect(UiDesignerPage* pPage, const char* szId) {
    const UiWidget* w = pPage->session() ? pPage->session()->currentView().find(QLatin1String(szId)) : nullptr;
    return w ? w->rc : QRect();
}

// 20261019 ZJH 场景 designer（T4）
int scenarioDesigner(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261019 ZJH 调机态
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return 1;
    expect(pWin->setupPage() == 4, "designer is setup page 4", QString::number(pWin->setupPage()));
    expect(pPage->isVisible() && pPage->parentWidget() == pWin->panelHost(), "designer covers the panel host in place (not a dialog)");
    expect(pPage->width() >= pWin->panelHost()->width() - 8, "designer spans the panel host", QStringLiteral("%1 / %2").arg(pPage->width()).arg(pWin->panelHost()->width()));
    expect(pWin->width() == 1600, "window keeps its width with the designer open", QString::number(pWin->width()));

    QTreeWidget* pLib = pPage->library();
    // 20261019 ZJH Q14b：五类（系统 / 运行面板 / 数据可视化 / 交互 / 样式），系统排第一（同 MERLIC）
    expect(pLib->topLevelItemCount() == 5, "library lists five categories", QString::number(pLib->topLevelItemCount()));
    expect(pLib->topLevelItemCount() > 0 && pLib->topLevelItem(0)->text(0) == QStringLiteral("系统"), "the system category comes first",
           pLib->topLevelItemCount() > 0 ? pLib->topLevelItem(0)->text(0) : QString());
    expect(libraryItem(pLib, QStringLiteral("runControl")) && libraryItem(pLib, QStringLiteral("lineState")) && libraryItem(pLib, QStringLiteral("takeOver")),
           "the library offers run control, line state and take-over");
    QTreeWidgetItem* pItVerdict = libraryItem(pLib, QStringLiteral("verdict"));
    QTreeWidgetItem* pItStats = libraryItem(pLib, QStringLiteral("stats"));
    expect(pItVerdict && !(pItVerdict->flags() & Qt::ItemIsEnabled), "a built-in already in the view is greyed out");
    expect(pItStats && (pItStats->flags() & Qt::ItemIsEnabled), "a built-in not in the view can be inserted");

    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261019 ZJH 双击：插到左上角
    pump(100);
    UiDesignCanvas* pCanvas = pPage->canvas();
    auto* pPrev = qobject_cast<LabelWidget*>(pCanvas->previewOf(QStringLiteral("label#1")));
    expect(pPrev != nullptr, "the preview of a label is a real LabelWidget");
    expect(designRect(pPage, "label#1") == QRect(0, 0, 160, 40), "inserted at the top-left with the default size", rectText(designRect(pPage, "label#1")));
    if (pPrev) expect(pPrev->geometry() == pCanvas->toScreen(QRect(0, 0, 160, 40)), "preview placed by the canvas scale", rectText(pPrev->geometry()));
    expect(pPage->session()->selection() == QStringList{QStringLiteral("label#1")}, "the new widget is selected");
    auto* pText = qobject_cast<QLineEdit*>(pPage->properties()->editorFor(QStringLiteral("prop:text")));
    expect(pText && pText->text() == QStringLiteral("标签"), "the property panel shows the label text", pText ? pText->text() : QStringLiteral("<no editor>"));
    if (!pText) return 1;
    pText->setText(QStringLiteral("一号线"));
    emit pText->editingFinished();   // 20261019 ZJH 同用户打完字回车
    pump(50);
    expect(pPage->session()->currentView().find(QStringLiteral("label#1"))->mapProps.value(QStringLiteral("text")).toString() == QStringLiteral("一号线"),
           "editing the property changes the document right away");
    if (pPrev) expect(pPrev->text() == QStringLiteral("一号线"), "the preview follows", pPrev->text());
    expect(pLog->vecDocs.isEmpty(), "nothing saved while still editing");
    pump(800);   // 20261019 ZJH 停手 0.5 s：存
    expect(pLog->vecDocs.size() == 1 && !pLog->vecFinal.value(0, true), "saved once after a 0.5 s pause", QString::number(pLog->vecDocs.size()));

    auto* pW = qobject_cast<QSpinBox*>(pPage->properties()->editorFor(QStringLiteral("geom:w")));
    expect(pW != nullptr, "width editor exists");
    if (!pW) return 1;
    pW->setValue(5);   // 20261019 ZJH 标签最小宽 16
    pump(50);
    expect(designRect(pPage, "label#1").width() == 16, "width is clamped to the minimum", rectText(designRect(pPage, "label#1")));
    expect(pW->value() == 16, "the editor shows the clamped value", QString::number(pW->value()));
    pPage->undo();
    pump(50);
    expect(designRect(pPage, "label#1").width() == 160, "undo restores the width", rectText(designRect(pPage, "label#1")));

    pCanvas->setFocus();
    QKeyEvent ov(QEvent::ShortcutOverride, Qt::Key_Right, Qt::NoModifier);   // 20261019 ZJH 窗口的「→ 下一帧」快捷键不抢：工作区接住覆盖
    QApplication::sendEvent(pCanvas, &ov);
    expect(ov.isAccepted(), "the canvas accepts the shortcut override for arrow keys");
    sendKey(pCanvas, Qt::Key_Right);
    pump(30);
    expect(designRect(pPage, "label#1").topLeft() == QPoint(1, 0), "right arrow nudges by one pixel", rectText(designRect(pPage, "label#1")));
    sendKey(pCanvas, Qt::Key_Down, Qt::ShiftModifier);
    pump(30);
    expect(designRect(pPage, "label#1").topLeft() == QPoint(1, 10), "shift + down nudges by one grid step", rectText(designRect(pPage, "label#1")));

    // 20261019 ZJH 鼠标拖动（吸网格）：从标签中间往右下拖
    const double dS = pCanvas->scale();
    const QRect rcScr = pCanvas->toScreen(designRect(pPage, "label#1"));
    mouseDrag(pCanvas, rcScr.center(), rcScr.center() + QPoint(qRound(57 * dS), qRound(33 * dS)));
    pump(50);
    const QRect rcMoved = designRect(pPage, "label#1");
    expect(rcMoved.x() % 10 == 0 && rcMoved.y() % 10 == 0 && rcMoved.x() >= 50 && rcMoved.y() >= 40, "a mouse drag moves the widget and snaps it to the grid", rectText(rcMoved));
    expect(rcMoved.size() == QSize(160, 40), "moving keeps the size", rectText(rcMoved));
    // 20261019 ZJH 拖右下角手柄改大小
    const QRect rcScr2 = pCanvas->toScreen(rcMoved);
    const QPoint ptHandle = rcScr2.topLeft() + QPoint(rcScr2.width(), rcScr2.height());
    mouseDrag(pCanvas, ptHandle, ptHandle + QPoint(qRound(44 * dS), qRound(26 * dS)));
    pump(50);
    const QRect rcResized = designRect(pPage, "label#1");
    expect(rcResized.topLeft() == rcMoved.topLeft() && rcResized.width() > 160 && (rcResized.x() + rcResized.width()) % 10 == 0, "dragging the corner handle resizes it on the grid", rectText(rcResized));
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    QMenu* pMenu = pCanvas->buildContextMenu(pPage);
    int nEnabled = 0;   // 20261019 ZJH 一个选中：剪切 / 复制 / 删除 / 四个层次可点，粘贴不可（没复制过），对齐不可
    QMenu* pAlignSub = nullptr;
    for (QAction* pAct : pMenu->actions()) {
        if (pAct->menu()) pAlignSub = pAct->menu();
        else if (!pAct->isSeparator() && pAct->isEnabled()) ++nEnabled;
    }
    expect(nEnabled == 7, "context menu: seven actions enabled for one selection", QString::number(nEnabled));
    expect(pAlignSub && !pAlignSub->isEnabled(), "context menu: align needs two");
    pMenu->deleteLater();

    pPage->addView();
    pump(100);
    QTabBar* pTabs = pPage->viewTabs();
    expect(pTabs->count() == 3 && pTabs->currentIndex() == 2, "a new view tab is added and current", QString::number(pTabs->count()));
    QTreeWidgetItem* pItVerdict2 = libraryItem(pLib, QStringLiteral("verdict"));
    expect(pItVerdict2 && (pItVerdict2->flags() & Qt::ItemIsEnabled), "in the empty view every built-in can be inserted");
    pPage->beginRenameView(2);
    QLineEdit* pRename = pPage->renameEditor();
    expect(pRename != nullptr, "renaming opens an inline editor on the tab");
    if (pRename) {
        pRename->setText(QStringLiteral("检查"));
        emit pRename->editingFinished();
        pump(50);
    }
    expect(pTabs->tabText(2) == QStringLiteral("检查"), "the tab is renamed in place", pTabs->tabText(2));
    // 20261019 ZJH 拉框（出厂视图被面板铺满、没有空白处，在这个空视图里拉）：插两个标签，从右下空白处往回框住它们
    pPage->insertFromLibrary(QStringLiteral("label"));
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(50);
    pPage->session()->clearSelection();
    mouseDrag(pCanvas, pCanvas->toScreen(QRect(600, 400, 1, 1)).topLeft(), pCanvas->toScreen(QRect(50, 20, 1, 1)).topLeft());
    pump(50);
    expect(pPage->session()->selection() == QStringList({QStringLiteral("label#1"), QStringLiteral("label#2")}), "a rubber band from empty space selects what it touches",
           pPage->session()->selection().join(QLatin1Char(',')));
    expect(pPage->session()->currentView().find(QStringLiteral("label#1"))->rc.topLeft() == QPoint(0, 0), "the band does not move anything");
    emit pTabs->tabCloseRequested(0);   // 20261019 ZJH 主视图不能关
    pump(30);
    expect(pTabs->count() == 3 && pPage->statusText().contains(QStringLiteral("主视图不能删")), "the main view cannot be closed", pPage->statusText());
    pTabs->setCurrentIndex(0);
    pump(50);
    expect(pPage->session()->currentViewIndex() == 0, "clicking a tab switches the view");

    // 20261019 ZJH 遮挡提示：插一个矩形挪到判定块上
    pPage->insertFromLibrary(QStringLiteral("rect"));
    pump(80);
    auto* pX = qobject_cast<QSpinBox*>(pPage->properties()->editorFor(QStringLiteral("geom:x")));
    auto* pY = qobject_cast<QSpinBox*>(pPage->properties()->editorFor(QStringLiteral("geom:y")));
    expect(pX && pY, "rect geometry editors exist");
    if (pX && pY) {
        pX->setValue(910);
        pY->setValue(10);
        pump(50);
    }
    expect(pPage->statusText().contains(QStringLiteral("「判定块」被上面的控件压住了")), "covering the verdict block is pointed out", pPage->statusText());
    devShot(pWin, "designer_view1");   // 20261019 ZJH 开发看样子：设计页（主视图 + 选中的矩形 + 遮挡提示）

    const int nSavesBefore = static_cast<int>(pLog->vecDocs.size());
    QPushButton* pFinish = nullptr;
    for (QPushButton* p : pPage->findChildren<QPushButton*>()) if (p->text() == QStringLiteral("完成")) pFinish = p;
    expect(pFinish != nullptr, "finish button exists");
    if (pFinish) pFinish->click();
    pump(200);
    expect(pWin->setupPage() == 0, "finish returns to the workbench", QString::number(pWin->setupPage()));
    expect(!pPage->isOpen() && !pPage->isVisible(), "the designer session is closed and the page hidden");
    expect(pLog->vecDocs.size() == nSavesBefore + 1 && pLog->vecFinal.last(), "finish saves the pending edits as the final save",
           QStringLiteral("%1 -> %2").arg(nSavesBefore).arg(pLog->vecDocs.size()));
    const UiView* pView1 = pWin->uiDoc().view(QStringLiteral("view1"));
    expect(pView1 && pView1->find(QStringLiteral("label#1")) && pView1->find(QStringLiteral("rect#1")), "the run window now holds the designed document");
    expect(pWin->uiDoc() == pLog->vecDocs.last(), "the run window holds exactly what was saved");
    expect(pWin->width() == 1600 && pWin->height() <= 900, "window keeps its width", QStringLiteral("%1 x %2").arg(pWin->width()).arg(pWin->height()));

    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261019 ZJH 生产态：操作员看 view1（有那个标签）
    PermGuard::instance().logout();
    pump(250);
    bool bShown = false;
    for (LabelWidget* p : pWin->findChildren<LabelWidget*>()) {
        if (p->parentWidget() == pWin->panelHost() && p->isVisible() && p->text() == QStringLiteral("一号线")) bShown = true;
    }
    expect(bShown, "production shows the designed label");
    devShot(pWin, "designer_production");   // 20261019 ZJH 开发看样子：生产态按设计摆
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 场景 designer2（T4）：设计页的去留
int scenarioDesigner2(const QString& strRoot) {
    auto* pRig = new DesignUiRig();
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(150);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage) return 1;
    // 20261019 ZJH 背景色经取色框选「和现在一样的颜色」：没改，不能报「颜色要写成 #rrggbb」（自查：曾在会话改完之后读改之前拿的视图引用）
    pPage->session()->clearSelection();
    pPage->properties()->rebuildNow();
    QToolButton* pPick = nullptr;
    if (QWidget* pBgEd = pPage->properties()->editorFor(QStringLiteral("view:bg"))) {
        for (QToolButton* p : pBgEd->findChildren<QToolButton*>()) if (p->text() == QStringLiteral("…")) pPick = p;
    }
    expect(pPick != nullptr, "the view background editor has a pick button");
    const auto pickColor = [&](const QString& strColor) {   // 20261019 ZJH 点「…」，取色框里选这个颜色再确定
        QTimer::singleShot(80, [strColor] {
            if (auto* pDlg = qobject_cast<QColorDialog*>(QApplication::activeModalWidget())) {
                pDlg->setCurrentColor(QColor(strColor));
                pDlg->accept();
            }
        });
        if (pPick) pPick->click();
        pump(80);
    };
    pickColor(QStringLiteral("#1e88e5"));
    expect(pPage->session()->currentView().strBg == QStringLiteral("#1e88e5"), "picking a colour sets the view background", pPage->session()->currentView().strBg);
    pickColor(QStringLiteral("#1e88e5"));   // 20261019 ZJH 再选同一个：不改、不报格式不对
    expect(!pPage->statusText().contains(QStringLiteral("#rrggbb")), "picking the same colour again is not reported as a bad format", pPage->statusText());
    pPage->flushSave(false);   // 20261019 ZJH 取色那一处先存掉、记录清零：下面的存盘次数从这里数（不受停手存盘的计时影响）
    pLog->vecDocs.clear();
    pLog->vecFinal.clear();
    pPage->insertFromLibrary(QStringLiteral("rect"));   // 20261019 ZJH 改一处（插进当前视图；视图编号下面现取）
    pump(50);
    const QString strView = pPage->session()->currentView().strId;
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261019 ZJH 回生产态：改动先交给运行画面，页面留着
    pump(200);
    const UiView* pV = pWin->uiDoc().view(strView);
    expect(pV && pV->find(QStringLiteral("rect#1")), "leaving setup hands the edits to the run window");
    expect(pLog->vecDocs.size() == 1 && !pLog->vecFinal.last(), "and saves them (not final)", QString::number(pLog->vecDocs.size()));
    expect(pPage->isOpen() && pWin->setupPage() == 4, "the designer stays open on page 4 across production");
    expect(!pPage->isVisible(), "but the page itself is hidden in production (B-9)");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(200);
    expect(pPage->isVisible() && pPage->session() && pPage->session()->canUndo(), "back in setup the designer is still there with its undo history");
    UiDesignContext ctxAgain = designContext(pWin, pLog);
    ctxAgain.doc = UiDoc::factoryDoc(true);   // 20261019 ZJH 再点「界面」：不重开（不拿新上下文的文档）
    pWin->openUiDesigner(ctxAgain);
    pump(80);
    expect(pPage->session()->currentView().find(QStringLiteral("rect#1")), "opening again keeps the running session");
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(30);
    pPage->session()->selectAll();   // 20261019 ZJH 右键菜单建好、还开着（菜单 exec 期间 PLC 远程换型会走到下面的关闭）
    QMenu* pMenuOpen = pPage->canvas()->buildContextMenu(pPage);
    pWin->closeUiDesigner();   // 20261019 ZJH 换型时组合根这样关：存完再关
    pump(100);
    expect(!pPage->isOpen() && pWin->setupPage() == 0, "closeUiDesigner closes the page and returns to the workbench");
    expect(pLog->vecDocs.size() == 2 && pLog->vecFinal.last(), "and saves the pending edit as the final save", QString::number(pLog->vecDocs.size()));
    const UiDoc docClosed = pWin->uiDoc();
    int nTriggered = 0;   // 20261019 ZJH 会话已丢，再点菜单里每一项（含对齐子菜单）：不碰已丢的会话、什么也不改
    for (QAction* pAct : pMenuOpen->actions()) {
        if (pAct->menu()) {
            for (QAction* pSub : pAct->menu()->actions()) { pSub->trigger(); ++nTriggered; }
        } else if (!pAct->isSeparator()) {
            pAct->trigger();
            ++nTriggered;
        }
    }
    pump(50);
    expect(nTriggered == 14, "every context menu action was clicked after the session closed", QString::number(nTriggered));
    expect(pLog->vecDocs.size() == 2 && pWin->uiDoc() == docClosed && !pPage->isOpen(), "clicking a stale menu changes and saves nothing");
    pMenuOpen->deleteLater();
    // 20261019 ZJH 评审 B-7：换成管理员（也能改界面）不关设计页、撤销历史还在
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(100);
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(30);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Admin);
    pump(200);
    expect(pPage->isOpen() && pPage->session() && pPage->session()->canUndo(), "switching to an admin (who may edit layouts) keeps the designer and its history");
    // 20261019 ZJH 评审 B-3：换型重读——先存到打开时的方案旁边、关页，再读新方案的画面
    const int nBeforeReload = static_cast<int>(pLog->vecDocs.size());
    int nSavesAtLoad = -1;   // 20261019 ZJH 读新画面那一刻已经存了几次
    const UiDoc docNew = twoViewDoc();
    pWin->reloadUiDoc([&] {
        nSavesAtLoad = static_cast<int>(pLog->vecDocs.size());
        return docNew;
    });
    pump(100);
    expect(nSavesAtLoad == nBeforeReload + 1 && pLog->vecFinal.last(), "a recipe change saves the open designer before reading the new screens",
           QStringLiteral("%1 -> %2").arg(nBeforeReload).arg(nSavesAtLoad));
    expect(!pPage->isOpen() && pWin->uiDoc() == docNew, "and then shows the new document");
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(100);
    pPage->insertFromLibrary(QStringLiteral("rect"));
    pump(30);
    const int nBeforeLogout = static_cast<int>(pLog->vecDocs.size());
    PermGuard::instance().logout();   // 20261019 ZJH 换成操作员（没有改界面权限）：存完关
    pump(250);
    expect(!pPage->isOpen(), "logging out closes the designer");
    expect(pLog->vecDocs.size() == nBeforeLogout + 1 && pLog->vecFinal.last(), "after saving the pending edit", QString::number(pLog->vecDocs.size()));
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "the operator is back in production");
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 评审修正用的文档：view1（操作员）= 标签「一号线」+ 图像显示 S1 + 按钮 + 灯 + 判定块（放左下：调机态网格把它放右上）；
// view2（工程师、管理员）= 同号的标签「二号线」+ 同号的图像显示 S1
UiDoc instanceDoc() {
    UiDoc doc;
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("操作员画面");
    QVariantMap mapL1 = uiDefaultProps(QStringLiteral("label"));
    mapL1.insert(QStringLiteral("text"), QStringLiteral("一号线"));
    QVariantMap mapImg = uiDefaultProps(QStringLiteral("view"));
    mapImg.insert(QStringLiteral("station"), QStringLiteral("S1"));
    QVariantMap mapBtn = uiDefaultProps(QStringLiteral("button"));
    mapBtn.insert(QStringLiteral("action"), QStringLiteral("ackAlarms"));
    QVariantMap mapInd = uiDefaultProps(QStringLiteral("indicator"));
    mapInd.insert(QStringLiteral("station"), QStringLiteral("S1"));
    v1.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 300, 60), mapL1}
                  << UiWidget{QStringLiteral("view#1"), QStringLiteral("view"), QRect(0, 100, 400, 300), mapImg}
                  << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(500, 0, 200, 80), mapBtn}
                  << UiWidget{QStringLiteral("indicator#1"), QStringLiteral("indicator"), QRect(500, 100, 200, 200), mapInd}
                  << UiWidget{QStringLiteral("verdict"), QStringLiteral("verdict"), QRect(0, 600, 300, 200), {}};
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("工程师画面");
    QVariantMap mapL2 = mapL1;
    mapL2.insert(QStringLiteral("text"), QStringLiteral("二号线"));
    v2.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 300, 60), mapL2}
                  << UiWidget{QStringLiteral("view#1"), QStringLiteral("view"), QRect(0, 100, 400, 300), mapImg};
    doc.vecViews = {v1, v2};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view2"), QStringLiteral("view2")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 中央区上此刻看得见的某类部件
template <class W>
QList<W*> visibleOn(RunWindow* pWin) {
    QList<W*> lst;
    for (W* p : pWin->findChildren<W*>()) {
        if (p->parentWidget() == pWin->panelHost() && p->isVisible()) lst << p;
    }
    return lst;   // 20261019 ZJH 返回看得见的
}

// 20261019 ZJH 给工位喂一件（件号 nPartNo，走节流器交来的同一条路）
void feedPart(RunWindow* pWin, const char* szStation, quint64 nPartNo) {
    RecordView rv;
    rv.strStation = QString::fromLatin1(szStation);
    rv.bHasFrame = true;
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->nTsUs = static_cast<qint64>(nPartNo) * 1000;
    pFrame->nPartNo = nPartNo;
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    rv.pFrame = pFrame;
    pWin->onFlushed(rv.strStation, rv, StationCounters());
}

// 20261019 ZJH 场景 runplace2（评审修正）
int scenarioRunPlace2() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    // 20261019 ZJH 评审 A-5：种类表的最小尺寸不小于部件自己钉死的下限（否则 setGeometry 被撑开、压到邻居）
    for (const UiKindSpec& k : uiKinds()) {
        QWidget* w = nullptr;           // 20261019 ZJH 这一种的运行时部件
        std::unique_ptr<QWidget> pOwn;  // 20261019 ZJH 现建的实例
        if (k.bSingleton) {
            w = pWin->panelWidgetOf(k.strKind);
            if (!w) continue;   // 20261019 ZJH 台架里没建的内建面板（只在别的方案类型里有）：跳过
        } else {
            if (k.strKind == QLatin1String("numeric")) pOwn.reset(new NumericPanel());
            else if (k.strKind == QLatin1String("indicator")) pOwn.reset(new IndicatorPanel());
            else if (k.strKind == QLatin1String("button")) pOwn.reset(new ButtonPanel());
            else if (k.strKind == QLatin1String("view")) pOwn.reset(new StationTile(QStringLiteral("S1")));
            else if (k.strKind == QLatin1String("label")) pOwn.reset(new LabelWidget());
            else if (k.strKind == QLatin1String("rect")) pOwn.reset(new RectWidget());
            else if (k.strKind == QLatin1String("runControl")) pOwn.reset(new RunControlWidget());   // 20261019 ZJH Q14b
            else if (k.strKind == QLatin1String("lineState")) pOwn.reset(new LineStateWidget());     // 20261019 ZJH Q14b
            else if (k.strKind == QLatin1String("takeOver")) pOwn.reset(new TakeOverWidget());       // 20261019 ZJH Q14b
            w = pOwn.get();
        }
        const std::string strWhat = "kind minimum covers the widget's own minimum: " + k.strKind.toStdString();
        expect(w && w->minimumSize().width() <= k.szMin.width() && w->minimumSize().height() <= k.szMin.height(), strWhat.c_str(),
               w ? QStringLiteral("%1 x %2 > %3 x %4").arg(w->minimumSize().width()).arg(w->minimumSize().height()).arg(k.szMin.width()).arg(k.szMin.height())
                 : QStringLiteral("no widget"));
    }
    // 20261019 ZJH 评审 B-23：标签 / 矩形按属性画（取像素核填充、边框、背景）
    {
        RectWidget rect;
        QVariantMap mapRect = uiDefaultProps(QStringLiteral("rect"));
        mapRect.insert(QStringLiteral("fill"), QStringLiteral("#ff0000"));
        mapRect.insert(QStringLiteral("border"), QStringLiteral("#00ff00"));
        mapRect.insert(QStringLiteral("borderPx"), 4);
        mapRect.insert(QStringLiteral("radiusPx"), 0);
        rect.configure(mapRect);
        rect.resize(100, 60);
        const QImage img = rect.grab().toImage();
        expect(img.pixelColor(50, 30) == QColor(QStringLiteral("#ff0000")) && img.pixelColor(1, 30) == QColor(QStringLiteral("#00ff00")),
               "the rectangle paints its fill and border colours", img.pixelColor(50, 30).name() + QLatin1Char(' ') + img.pixelColor(1, 30).name());
        LabelWidget lbl;
        QVariantMap mapLbl = uiDefaultProps(QStringLiteral("label"));
        mapLbl.insert(QStringLiteral("text"), QString());
        mapLbl.insert(QStringLiteral("background"), QStringLiteral("#0000ff"));
        lbl.configure(mapLbl);
        lbl.resize(100, 40);
        const QImage imgL = lbl.grab().toImage();
        expect(imgL.pixelColor(5, 5) == QColor(QStringLiteral("#0000ff")), "the label paints its background colour", imgL.pixelColor(5, 5).name());
    }
    // 20261019 ZJH 评审 B-6：没被人改过的出厂随方案类型换（检测方案收到装配出厂 → 检测出厂）
    pWin->setUiDoc(UiDoc::factoryDoc(true));
    pump(50);
    expect(pWin->uiDoc() == UiDoc::factoryDoc(false), "an untouched assembly factory document follows the inspection solution");
    // 20261019 ZJH 评审 B-12：生产态调 openUiDesigner 不开（工程师也不开——操作员先被权限那道闸挡掉，照不出态那道闸；变异 R11）
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 工程师：view2
    pump(150);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(50);
    expect(!pWin->uiDesigner() || !pWin->uiDesigner()->isOpen(), "openUiDesigner does nothing in production, even for an engineer");
    pWin->setUiDoc(instanceDoc());
    pump(200);
    // 20261019 ZJH 评审 B-2：两个视图里同号的 label#1 是两个部件，各显示各的
    QList<LabelWidget*> lstLbl = visibleOn<LabelWidget>(pWin);
    expect(lstLbl.size() == 1 && lstLbl.first()->text() == QStringLiteral("二号线"), "the engineer sees view2's label#1",
           lstLbl.isEmpty() ? QString() : lstLbl.first()->text());
    QPointer<LabelWidget> pLbl2 = lstLbl.isEmpty() ? nullptr : lstLbl.first();
    QList<StationTile*> lstTile = visibleOn<StationTile>(pWin);
    expect(lstTile.size() == 1 && lstTile.first()->station() == QStringLiteral("S1"), "view2's image display is bound to S1");
    QPointer<StationTile> pTile2 = lstTile.isEmpty() ? nullptr : lstTile.first();
    feedPart(pWin, "S1", 7);
    pump(100);
    expect(pTile2 && pTile2->partNoText() == QStringLiteral("7"), "the visible image display is fed", pTile2 ? pTile2->partNoText() : QString());
    PermGuard::instance().logout();   // 20261019 ZJH 操作员：view1
    pump(200);
    lstLbl = visibleOn<LabelWidget>(pWin);
    expect(lstLbl.size() == 1 && lstLbl.first()->text() == QStringLiteral("一号线") && lstLbl.first() != pLbl2.data(), "the operator sees view1's own label#1, a different widget",
           lstLbl.isEmpty() ? QString() : lstLbl.first()->text());
    {
        auto* pVerdictZ = pWin->findChild<VerdictBlock*>();   // 20261019 ZJH view1 里判定块排在最后：要在实例上面（它是开机就建的，不 raise 就在最下面；变异 R01）
        expect(pVerdictZ && !lstLbl.isEmpty() && stackIndex(pHost, pVerdictZ) > stackIndex(pHost, lstLbl.first()), "a built-in later in the list is raised above earlier instances");
    }
    lstTile = visibleOn<StationTile>(pWin);
    QPointer<StationTile> pTile1 = lstTile.isEmpty() ? nullptr : lstTile.first();
    expect(pTile1 && pTile1 != pTile2.data(), "view1 has its own image display");
    expect(pTile1 && pTile1->partNoText() == QStringLiteral("7"), "a newly shown image display gets the latest part (A-M12)", pTile1 ? pTile1->partNoText() : QString());
    feedPart(pWin, "S1", 8);
    pump(100);
    expect(pTile1 && pTile1->partNoText() == QStringLiteral("8"), "the visible one follows", pTile1 ? pTile1->partNoText() : QString());
    expect(pTile2 && pTile2->partNoText() == QStringLiteral("7"), "the hidden one in view2 is not fed (A-M12)", pTile2 ? pTile2->partNoText() : QString());
    // 20261019 ZJH 评审 B-13：按钮、灯、图像显示的实例都以中央区为父
    const QList<ButtonPanel*> lstBtn = visibleOn<ButtonPanel>(pWin);
    const QList<IndicatorPanel*> lstInd = visibleOn<IndicatorPanel>(pWin);
    expect(lstBtn.size() == 1 && lstInd.size() == 1 && pTile1 && pTile1->parentWidget() == pHost, "button, indicator and image display instances live on the panel host");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 换回 view2：补喂最近一件
    pump(200);
    expect(pTile2 && pTile2->partNoText() == QStringLiteral("8"), "switching back feeds the latest part to the shown image display", pTile2 ? pTile2->partNoText() : QString());
    // 20261019 ZJH 评审 A-M11：方案重铺（BV 导入等走 reloadStations）之后实例一律重建，新的那个也补喂最近一件
    pWin->reloadStations();
    pump(200);
    expect(!pTile2, "reloading the stations rebuilds the instances");
    lstTile = visibleOn<StationTile>(pWin);
    expect(lstTile.size() == 1, "and shows a fresh image display", QString::number(lstTile.size()));
    feedPart(pWin, "S1", 9);   // 20261019 ZJH 重铺清了各工位最近一件（旧方案的）：新实例接下一件
    pump(100);
    expect(lstTile.size() == 1 && lstTile.first()->partNoText() == QStringLiteral("9"), "the fresh image display is fed the next part",
           lstTile.isEmpty() ? QString() : lstTile.first()->partNoText());
    // 20261019 ZJH 评审 B-10：调机态里自由摆放放手——改窗口尺寸，判定块照调机网格摆（右上），不被拉回生产态的左下
    PermGuard::instance().logout();
    pump(150);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pWin->setUiDoc([] { UiDoc d = instanceDoc(); d.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")}; return d; }());   // 20261019 ZJH 工程师也看 view1（判定块在里面）
    pump(150);
    auto* pVerdict = pWin->findChild<VerdictBlock*>();
    expect(pVerdict && pVerdict->isVisible() && pVerdict->geometry().x() < pHost->width() / 2, "production places the verdict bottom-left");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(200);
    pWin->resize(1500, 850);
    pump(250);
    expect(pVerdict && pVerdict->geometry().x() > pHost->width() / 2, "in setup a resize leaves the verdict where the setup grid puts it",
           pVerdict ? rectText(pVerdict->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()) : QString());
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 工具条上按字找按钮
QToolButton* toolButton(QWidget* pRoot, const QString& strText) {
    for (QToolButton* p : pRoot->findChildren<QToolButton*>()) if (p->text() == strText) return p;
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 往部件里打字（真按键，带字）
void typeText(QWidget* w, const QString& strText) {
    for (const QChar c : strText) {
        int nKey = Qt::Key_unknown;   // 20261019 ZJH 数字 / 字母给真键码（数值框按键码认），别的字只带文字
        if (c.unicode() >= '0' && c.unicode() <= '9') nKey = Qt::Key_0 + (c.unicode() - '0');
        else if (c.unicode() < 128 && c.isLetter()) nKey = Qt::Key_A + (c.toUpper().unicode() - 'A');
        QKeyEvent ev(QEvent::KeyPress, nKey, Qt::NoModifier, QString(c));
        QApplication::sendEvent(w, &ev);
    }
}

// 20261019 ZJH 在工作区某个设计点按一下（左 / 右键，可带 Ctrl）
void clickAt(UiDesignCanvas* pCanvas, const QPoint& ptDesign, Qt::MouseButton eBtn = Qt::LeftButton, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    const QPoint pt = pCanvas->toScreen(QRect(ptDesign, QSize(1, 1))).topLeft();
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), pCanvas->mapToGlobal(QPointF(pt)), eBtn, eBtn, eMods);
    QApplication::sendEvent(pCanvas, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pt), pCanvas->mapToGlobal(QPointF(pt)), eBtn, Qt::NoButton, eMods);
    QApplication::sendEvent(pCanvas, &release);
}

// 20261019 ZJH 场景 designer3（评审修正）
int scenarioDesigner3(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return 1;
    UiDesignCanvas* pCanvas = pPage->canvas();
    UiPropertyPanel* pProps = pPage->properties();
    QTabBar* pTabs = pPage->viewTabs();
    pWin->activateWindow();   // 20261019 ZJH 下面几条要真焦点（offscreen 下激活窗口才有 focusWidget）
    pump(100);

    // ---- 评审 A-M2 / B-22：主视图页签没有关闭叉、别的有；重建几次不漏藏着的叉
    const auto eSide = static_cast<QTabBar::ButtonPosition>(pTabs->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, pTabs));
    expect(pTabs->tabButton(0, eSide) == nullptr && pTabs->tabButton(1, eSide) != nullptr, "the main view tab has no close button, the others do");
    for (int i = 0; i < 3; ++i) {   // 20261019 ZJH 每次增删都整排重建页签
        pPage->addView();
        pump(30);
        pPage->undo();
        pump(30);
    }
    pump(100);   // 20261019 ZJH deleteLater 落地
    int nCloseBtns = 0;   // 20261019 ZJH 关闭叉（滚动箭头是 QToolButton，不算）
    for (QAbstractButton* b : pTabs->findChildren<QAbstractButton*>(Qt::FindDirectChildrenOnly)) if (!qobject_cast<QToolButton*>(b)) ++nCloseBtns;
    expect(nCloseBtns == pTabs->count() - 1, "tab rebuilds do not leak hidden close buttons", QStringLiteral("%1 for %2 tabs").arg(nCloseBtns).arg(pTabs->count()));

    // ---- 评审 A-S1：改名框里打了字、没回车，直接再双击另一个页签：先交、不闪退；关页时同样先交再存
    pPage->beginRenameView(0);
    pump(30);
    QPointer<QLineEdit> pRen = pPage->renameEditor();
    expect(pRen && QApplication::focusWidget() == pRen.data(), "the rename box has the keyboard focus");
    if (pRen) typeText(pRen, QStringLiteral("甲"));
    pump(20);
    pPage->beginRenameView(1);   // 20261019 ZJH 原来在这里闪退（hide 时同步交名把指针置空，随后对空指针 deleteLater）
    pump(50);
    expect(pPage->doc().vecViews.at(0).strName == QStringLiteral("甲"), "the typed name is committed when another rename starts", pPage->doc().vecViews.at(0).strName);
    expect(!pRen, "the old rename box is gone");
    QPointer<QLineEdit> pRen2 = pPage->renameEditor();
    expect(pRen2 != nullptr, "a new rename box opens on the other tab");
    if (pRen2) {
        pRen2->setFocus();
        pump(20);
        typeText(pRen2, QStringLiteral("乙"));
    }
    pump(20);
    const int nBeforeClose = static_cast<int>(pLog->vecDocs.size());
    pWin->closeUiDesigner();   // 20261019 ZJH 关页：改名框里打了字也先交再存
    pump(50);
    expect(pLog->vecDocs.size() == nBeforeClose + 1 && pLog->vecDocs.last().vecViews.at(1).strName == QStringLiteral("乙"), "closing commits the open rename before the final save",
           QStringLiteral("%1 -> %2 ").arg(nBeforeClose).arg(pLog->vecDocs.size()) + (pLog->vecDocs.isEmpty() ? QString() : pLog->vecDocs.last().vecViews.at(1).strName));
    expect(pWin->uiDoc().vecViews.at(1).strName == QStringLiteral("乙"), "and the run window gets the renamed document", pWin->uiDoc().vecViews.at(1).strName);
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(150);
    pWin->activateWindow();
    pump(50);

    // ---- 评审 A-I3：工作区宽里打了 1600 没回车，点另一个页签——值交给原来的视图；换目标之后迟到的交值丢掉
    pPage->session()->clearSelection();
    pProps->rebuildNow();
    auto* pW = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:w")));
    expect(pW != nullptr, "the view width editor exists");
    if (pW) {
        pW->setFocus();
        pump(20);
        expect(QApplication::focusWidget() == pW, "the width editor has the focus");
        sendKey(pW, Qt::Key_A, Qt::ControlModifier);   // 20261019 ZJH 全选
        typeText(pW, QStringLiteral("1600"));
        pump(20);
        expect(pPage->doc().vecViews.at(0).sz.width() == 1200, "typing without Enter does not apply yet");
        pTabs->setCurrentIndex(1);   // 20261019 ZJH 点另一个页签（页签不抢焦点）
        pump(80);
        expect(pPage->doc().vecViews.at(0).sz.width() == 1600 && pPage->doc().vecViews.at(1).sz.width() == 1200, "the pending width goes to the view it was typed for",
               QStringLiteral("%1 / %2").arg(pPage->doc().vecViews.at(0).sz.width()).arg(pPage->doc().vecViews.at(1).sz.width()));
    }
    auto* pW2 = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:w")));
    if (pW2) {   // 20261019 ZJH 第二个视图的宽里打 999 没回车，绕过设计页直接换视图：重建时拆掉的编辑器交出来的值丢掉
        pW2->setFocus();
        pump(20);
        sendKey(pW2, Qt::Key_A, Qt::ControlModifier);
        typeText(pW2, QStringLiteral("999"));
        pPage->session()->setCurrentView(0);
        pProps->syncFromSession();
        pump(80);
        expect(pPage->doc().vecViews.at(0).sz.width() == 1600 && pPage->doc().vecViews.at(1).sz.width() == 1200, "a late commit from a torn-down editor is dropped",
               QStringLiteral("%1 / %2").arg(pPage->doc().vecViews.at(0).sz.width()).arg(pPage->doc().vecViews.at(1).sz.width()));
        pTabs->setCurrentIndex(0);
        pump(50);
    }

    // ---- 评审 A-M9 / B-21：重名被拒——框里换回原名（有焦点也换）；打着字时别处改动不冲掉框里的字
    pPage->session()->clearSelection();
    pProps->rebuildNow();
    auto* pName = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("view:name")));
    const QString strName0 = pPage->doc().vecViews.at(0).strName;
    const QString strName1 = pPage->doc().vecViews.at(1).strName;
    if (pName) {
        pName->setFocus();
        pump(20);
        pName->setText(strName1);   // 20261019 ZJH 与另一个视图重名
        emit pName->editingFinished();
        pump(30);
    }
    expect(pPage->statusText().contains(QStringLiteral("已经有叫")), "a duplicate view name is refused and explained", pPage->statusText());
    expect(pName && pName->text() == strName0, "the refused name is replaced by the current one even while the editor has the focus", pName ? pName->text() : QString());
    if (pName) {
        pName->setFocus();
        pump(20);
        pName->setText(QStringLiteral("打到一半"));
        pPage->setGridShown(!pPage->doc().grid.bShow);   // 20261019 ZJH 别处改了一处：属性面板刷值
        pump(30);
        expect(pName->text() == QStringLiteral("打到一半"), "refreshing values does not overwrite text being typed", pName->text());
        pName->setText(strName0);   // 20261019 ZJH 收拾：改回原名再放焦点（不交）
        pName->clearFocus();
        pump(30);
    }

    // ---- 工作区交互都在一个空视图里做（出厂视图被面板铺满，没有空白处）
    pPage->addView();
    pump(50);
    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261019 ZJH label#1 (0, 0, 160, 40)
    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261019 ZJH label#2 (0, 0) → 挪到 (205, 67)
    pump(30);
    pPage->session()->commitGeometry({{QStringLiteral("label#2"), QRect(205, 67, 160, 40)}});
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    pCanvas->syncFromSession();
    pump(30);

    // ---- 评审 B-5：快捷键覆盖——发之前先 ignore（同 QShortcutMap），方向键 / Del / 编辑快捷键接住，别的键不接
    struct OvCase { int nKey; Qt::KeyboardModifiers eMods; bool bWant; const char* szWhat; };
    const OvCase arrOv[] = {{Qt::Key_Right, Qt::NoModifier, true, "shortcut override: right"}, {Qt::Key_Delete, Qt::NoModifier, true, "shortcut override: delete"},
                            {Qt::Key_Z, Qt::ControlModifier, true, "shortcut override: ctrl+z"}, {Qt::Key_C, Qt::ControlModifier, true, "shortcut override: ctrl+c"},
                            {Qt::Key_F, Qt::NoModifier, false, "shortcut override: f is not taken"}};
    for (const OvCase& c : arrOv) {
        QKeyEvent ov(QEvent::ShortcutOverride, c.nKey, c.eMods);
        ov.ignore();
        QApplication::sendEvent(pCanvas, &ov);
        expect(ov.isAccepted() == c.bWant, c.szWhat);
    }
    int nShortcutHits = 0;   // 20261019 ZJH 窗口上一个「→」快捷键（同「下一帧」）
    auto* pSc = new QShortcut(QKeySequence(Qt::Key_Right), pWin);
    pSc->setContext(Qt::WindowShortcut);
    QObject::connect(pSc, &QShortcut::activated, [&nShortcutHits] { ++nShortcutHits; });
    pCanvas->setFocus();
    pump(30);
    expect(QApplication::focusWidget() == pCanvas, "the canvas has the focus");
    {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);   // 20261019 ZJH 非自发按键：Qt 先发快捷键覆盖，接住了才当普通按键送
        QApplication::sendEvent(pCanvas, &press);
    }
    pump(30);
    expect(nShortcutHits == 0, "the window shortcut for the right arrow does not fire while the canvas has the focus", QString::number(nShortcutHits));
    expect(designRect(pPage, "label#1") == QRect(1, 0, 160, 40), "the right arrow nudges the selected widget by one pixel", rectText(designRect(pPage, "label#1")));
    delete pSc;
    // ---- 评审 A-2：状态行说选中了谁、在哪
    expect(pPage->statusText().contains(QStringLiteral("选中「标签")) && pPage->statusText().contains(QStringLiteral("X 1")), "the status line describes the selection", pPage->statusText());
    // ---- 评审 A-3：键盘复制之后「粘贴」可点
    QToolButton* pBtnPaste = toolButton(pPage, QStringLiteral("粘贴"));
    expect(pBtnPaste && !pBtnPaste->isEnabled(), "paste is greyed out before anything was copied");
    sendKey(pCanvas, Qt::Key_C, Qt::ControlModifier);
    pump(30);
    expect(pBtnPaste && pBtnPaste->isEnabled(), "copying with Ctrl+C enables paste on the toolbar");

    // ---- 评审 B-20：带 1 px 抖动的点击不挪、不留撤销步
    pPage->session()->commitGeometry({{QStringLiteral("label#1"), QRect(0, 0, 160, 40)}});
    pCanvas->syncFromSession();
    UiGrid gJitter = pPage->session()->doc().grid;   // 20261019 ZJH 关掉吸附（吸网格会把小挪动吃掉，没有拖动阈值也照不出；变异 U05）
    gJitter.bSnap = false;
    pPage->session()->setGrid(gJitter);
    const UiDoc docBeforeClick = pPage->doc();
    const int nChangesBefore = pPage->session()->changeCount();
    {
        const QPoint pt = pCanvas->toScreen(QRect(0, 0, 160, 40)).center();
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), pCanvas->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &press);
        const QPoint ptJ = pt + QPoint(3, 0);   // 20261019 ZJH 3 px：比拖动距离小
        QMouseEvent move(QEvent::MouseMove, QPointF(ptJ), pCanvas->mapToGlobal(QPointF(ptJ)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(ptJ), pCanvas->mapToGlobal(QPointF(ptJ)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &release);
    }
    pump(30);
    expect(pPage->doc() == docBeforeClick && pPage->session()->changeCount() == nChangesBefore, "a click with a few pixels of jitter moves nothing (snapping off)");
    gJitter.bSnap = true;   // 20261019 ZJH 吸附打开回来（下面整群拖要吸网格）
    pPage->session()->setGrid(gJitter);
    // ---- Ctrl 点第二个、按住第一个拖：以抓的那个吸网格（不是主控件）
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    clickAt(pCanvas, QPoint(285, 87), Qt::LeftButton, Qt::ControlModifier);   // 20261019 ZJH Ctrl 点 label#2：加进选中（成为主控件）
    pump(20);
    expect(pPage->session()->selection() == QStringList({QStringLiteral("label#1"), QStringLiteral("label#2")}), "ctrl-click adds to the selection",
           pPage->session()->selection().join(QLatin1Char(',')));
    {
        const double dS = pCanvas->scale();
        const QPoint ptA = pCanvas->toScreen(QRect(0, 0, 160, 40)).center();
        mouseDrag(pCanvas, ptA, ptA + QPoint(qRound(57 * dS), qRound(33 * dS)));
    }
    pump(30);
    expect(designRect(pPage, "label#1").topLeft() == QPoint(60, 30), "a group drag snaps the widget under the mouse, not the primary", rectText(designRect(pPage, "label#1")));
    expect(designRect(pPage, "label#2").topLeft() == QPoint(265, 97), "the other one keeps its offset", rectText(designRect(pPage, "label#2")));
    // ---- Ctrl 拉框：加进已有的选中
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    mouseDrag(pCanvas, pCanvas->toScreen(QRect(800, 500, 1, 1)).topLeft(), pCanvas->toScreen(QRect(250, 90, 1, 1)).topLeft(), Qt::ControlModifier);
    pump(30);
    expect(pPage->session()->isSelected(QStringLiteral("label#1")) && pPage->session()->isSelected(QStringLiteral("label#2")), "a ctrl rubber band adds to the selection",
           pPage->session()->selection().join(QLatin1Char(',')));
    // ---- 右键先选中点到的那个
    pPage->session()->selectOnly({QStringLiteral("label#2")});
    clickAt(pCanvas, QPoint(80, 40), Qt::RightButton);
    pump(20);
    expect(pPage->session()->selection() == QStringList{QStringLiteral("label#1")}, "a right click selects the widget under the mouse", pPage->session()->selection().join(QLatin1Char(',')));
    {
        const auto idShown = [pProps](const QString& strId) {   // 20261019 ZJH 属性面板「编号」那一行此刻写的是不是它
            for (QLabel* l : pProps->tree()->findChildren<QLabel*>()) if (l->isVisible() && l->text() == strId) return true;
            return false;
        };
        pump(30);
        expect(idShown(QStringLiteral("label#1")), "the property panel shows the selected id");
        clickAt(pCanvas, QPoint(345, 117));   // 20261019 ZJH 换选同种类的 label#2（变异 U14：结构键不含选中就不重建、编号停在旧的）
        pump(30);
        expect(idShown(QStringLiteral("label#2")) && !idShown(QStringLiteral("label#1")), "selecting another widget of the same kind shows its id");
        clickAt(pCanvas, QPoint(80, 40));   // 20261019 ZJH 选回 label#1（下面拖它的手柄）
        pump(30);
    }
    // ---- 左上手柄往里拖过头：守最小尺寸（标签 16 × 12）
    {
        const QRect rcScr = pCanvas->toScreen(designRect(pPage, "label#1"));
        const double dS = pCanvas->scale();
        mouseDrag(pCanvas, rcScr.topLeft(), rcScr.topLeft() + QPoint(qRound(500 * dS), qRound(500 * dS)));
    }
    pump(30);
    expect(designRect(pPage, "label#1").size() == QSize(16, 12), "dragging the top-left handle past the other side keeps the minimum size", rectText(designRect(pPage, "label#1")));
    pPage->undo();   // 20261019 ZJH 收拾：改回 160 × 40
    pump(30);
    // ---- 从控件库拖进来：落点吸网格
    {
        auto* pMime = new QMimeData;
        pMime->setData(QLatin1String(kUiKindMime), QByteArray("rect"));
        const QPoint ptDrop = pCanvas->toScreen(QRect(433, 217, 1, 1)).topLeft();
        QDragEnterEvent enter(ptDrop, Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &enter);
        QDragMoveEvent move(ptDrop, Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &move);
        QDropEvent drop(QPointF(ptDrop), Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &drop);
        delete pMime;
    }
    pump(50);
    expect(designRect(pPage, "rect#1").topLeft() == QPoint(430, 220), "dropping a library item inserts it at the snapped drop point", rectText(designRect(pPage, "rect#1")));
    {
        const QPoint ptC = pCanvas->workspaceRect().center();
        const QPoint ptW = pCanvas->rect().center();
        expect(std::abs(ptC.x() - ptW.x()) <= 1 && std::abs(ptC.y() - ptW.y()) <= 1, "the workspace is centred in the canvas",
               QStringLiteral("(%1,%2) vs (%3,%4)").arg(ptC.x()).arg(ptC.y()).arg(ptW.x()).arg(ptW.y()));
    }

    // ---- 评审 A-1：多选时属性面板有一排对齐按钮
    pPage->session()->setWidgetRect(QStringLiteral("label#2"), QRect(265, 97, 100, 40));   // 20261019 ZJH 改窄：左对齐与右对齐才分得开（变异 U16）
    pPage->session()->selectOnly({QStringLiteral("label#2"), QStringLiteral("label#1")});   // 20261019 ZJH 主控件 label#1（x 60）
    pProps->rebuildNow();
    QToolButton* pAlignLeft = pProps->tree()->findChild<QToolButton*>(QStringLiteral("align%1").arg(static_cast<int>(UiAlign::Left)));
    expect(pAlignLeft != nullptr, "multiple selection shows the align buttons");
    if (pAlignLeft) pAlignLeft->click();
    pump(30);
    expect(designRect(pPage, "label#2").x() == designRect(pPage, "label#1").x(), "the left align button aligns to the primary", rectText(designRect(pPage, "label#2")));

    // ---- 评审 B-4：改工作区宽 = 结构变了，重建推迟一拍（不在数值框自己的信号里删它）
    pPage->session()->clearSelection();
    pProps->rebuildNow();
    QPointer<QSpinBox> pVw = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:w")));
    expect(!pVw.isNull(), "the view width editor exists in the new view");
    if (pVw) {
        pVw->setValue(1300);
        expect(pVw && pProps->editorFor(QStringLiteral("view:w")) == pVw.data(), "changing the width keeps its editor until the next turn");
        pump(50);
        expect(pProps->editorFor(QStringLiteral("view:w")) != nullptr && pProps->editorFor(QStringLiteral("view:w")) != pVw.data(), "and rebuilds it one turn later");
        expect(pPage->session()->currentView().sz.width() == 1300, "the view width changed", QString::number(pPage->session()->currentView().sz.width()));
    }

    // ---- 评审 B-21：属性编辑器各分支
    pProps->rebuildNow();
    if (QWidget* pBg = pProps->editorFor(QStringLiteral("view:bg"))) {   // 20261019 ZJH 背景色
        if (QLineEdit* pE = pBg->findChild<QLineEdit*>(QStringLiteral("colorEdit"))) {
            pE->setText(QStringLiteral("#112233"));
            emit pE->editingFinished();
        }
    }
    pump(30);
    expect(pPage->session()->currentView().strBg == QStringLiteral("#112233"), "the background colour editor sets the view background", pPage->session()->currentView().strBg);
    if (QWidget* pBg = pProps->editorFor(QStringLiteral("view:bg"))) {   // 20261019 ZJH 写错的背景色：拒并说怎么写
        if (QLineEdit* pE = pBg->findChild<QLineEdit*>(QStringLiteral("colorEdit"))) {
            pE->setText(QStringLiteral("blue"));
            emit pE->editingFinished();
        }
    }
    pump(30);
    expect(pPage->session()->currentView().strBg == QStringLiteral("#112233") && pPage->statusText().contains(QStringLiteral("#rrggbb")), "a wrong background colour is refused with the reason",
           pPage->statusText());
    if (auto* pRun = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("run:operator")))) {   // 20261019 ZJH 操作员的运行视图换成这个视图
        pRun->setCurrentIndex(pRun->findData(pPage->session()->currentView().strId));
    }
    pump(30);
    expect(pPage->doc().runViewId(Role::Operator) == pPage->session()->currentView().strId, "the run view combo sets the operator's run view", pPage->doc().runViewId(Role::Operator));
    pPage->session()->selectOnly({QStringLiteral("rect#1")});
    pProps->rebuildNow();
    if (auto* pH = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("geom:h")))) pH->setValue(150);
    pump(30);
    expect(designRect(pPage, "rect#1").height() == 150 && designRect(pPage, "rect#1").width() == 200, "the height editor changes the height only", rectText(designRect(pPage, "rect#1")));
    if (auto* pZ = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("geom:z")))) pZ->setValue(0);
    pump(30);
    expect(pPage->session()->currentView().indexOf(QStringLiteral("rect#1")) == 0, "the z editor moves it to the bottom");
    QLineEdit* pFillEdit = nullptr;
    if (QWidget* pFill = pProps->editorFor(QStringLiteral("prop:fill"))) pFillEdit = pFill->findChild<QLineEdit*>(QStringLiteral("colorEdit"));
    if (pFillEdit) {
        pFillEdit->setText(QStringLiteral("#445566"));
        emit pFillEdit->editingFinished();
    }
    pump(30);
    const auto fillOf = [pPage] { const UiWidget* w = pPage->session()->currentView().find(QStringLiteral("rect#1")); return w ? w->mapProps.value(QStringLiteral("fill")).toString() : QString(); };
    expect(fillOf() == QStringLiteral("#445566"), "the fill colour editor sets the fill", fillOf());
    if (pFillEdit) {   // 20261019 ZJH 评审 A-4 / A-M9：写错的颜色拒、说怎么写；框里换回原来的颜色（有焦点也换）
        pFillEdit->setFocus();
        pump(20);
        pFillEdit->setText(QStringLiteral("red"));
        emit pFillEdit->editingFinished();
    }
    pump(30);
    expect(fillOf() == QStringLiteral("#445566") && pPage->statusText().contains(QStringLiteral("#rrggbb")), "a wrong fill colour is refused with the reason", pPage->statusText());
    expect(pFillEdit && pFillEdit->text() == QStringLiteral("#445566"), "and the editor shows the colour in force again", pFillEdit ? pFillEdit->text() : QString());
    if (pFillEdit) pFillEdit->clearFocus();
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    pProps->rebuildNow();
    if (auto* pBold = qobject_cast<QCheckBox*>(pProps->editorFor(QStringLiteral("prop:bold")))) pBold->setChecked(!pBold->isChecked());
    pump(30);
    if (auto* pAl = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:align")))) pAl->setCurrentIndex(pAl->findData(QStringLiteral("right")));
    pump(30);
    {
        const UiWidget* w = pPage->session()->currentView().find(QStringLiteral("label#1"));
        expect(w && w->mapProps.value(QStringLiteral("bold")).toBool() && w->mapProps.value(QStringLiteral("align")).toString() == QStringLiteral("right"),
               "the bold check box and the align combo set the label props");
    }
    pPage->insertFromLibrary(QStringLiteral("indicator"));   // 20261019 ZJH 灯：先绑 S1 的一个结果键，再选「整个工位的判定」
    pump(30);
    pPage->session()->setProp(QStringLiteral("indicator#1"), QStringLiteral("station"), QStringLiteral("S1"));
    pPage->session()->setProp(QStringLiteral("indicator#1"), QStringLiteral("source"), QStringLiteral("找圆.diameter"));
    pProps->rebuildNow();
    if (auto* pSrc = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:source")))) {
        expect(pSrc->count() >= 2 && pSrc->itemData(0).toString().isEmpty(), "the indicator source list starts with the whole-station verdict");
        emit pSrc->activated(0);
    }
    pump(30);
    {
        const UiWidget* w = pPage->session()->currentView().find(QStringLiteral("indicator#1"));
        expect(w && w->mapProps.value(QStringLiteral("source")).toString().isEmpty(), "picking the whole-station verdict clears the source key");
    }

    // ---- 评审 B-22：网格三件改到会话里
    QCheckBox* pChkGrid = nullptr;
    QCheckBox* pChkSnap = nullptr;
    for (QCheckBox* c : pPage->findChildren<QCheckBox*>()) {
        if (c->text() == QStringLiteral("显示网格")) pChkGrid = c;
        if (c->text() == QStringLiteral("吸附网格")) pChkSnap = c;
    }
    QSpinBox* pSpinGrid = nullptr;
    for (QSpinBox* s : pPage->findChildren<QSpinBox*>()) if (s->suffix() == QStringLiteral(" px")) pSpinGrid = s;
    expect(pChkGrid && pChkSnap && pSpinGrid, "grid controls exist");
    if (pChkGrid && pChkSnap && pSpinGrid) {
        const UiGrid g0 = pPage->doc().grid;
        pChkSnap->click();
        pump(20);
        expect(pPage->doc().grid.bSnap == !g0.bSnap && pPage->doc().grid.bShow == g0.bShow, "the snap check box toggles snapping only");
        pChkGrid->click();
        pump(20);
        expect(pPage->doc().grid.bShow == !g0.bShow, "the show check box toggles the grid display");
        pSpinGrid->setValue(20);
        pump(20);
        expect(pPage->doc().grid.nSize == 20, "the grid size spin box sets the size", QString::number(pPage->doc().grid.nSize));
    }
    QToolButton* pBtnUndo = toolButton(pPage, QStringLiteral("撤销"));
    expect(pBtnUndo && pBtnUndo->isEnabled(), "undo is enabled after edits");

    // ---- 评审 A-7：存不到要说、不记成已存；下一次重试成功
    pLog->strFail = QStringLiteral("磁盘满");
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(800);   // 20261019 ZJH 停手 0.5 s 存
    expect(pLog->nFailed >= 1 && pPage->statusText().contains(QStringLiteral("界面布局没存上：磁盘满")), "a failed save is reported on the status line", pPage->statusText());
    expect(pPage->savedChangeCount() != pPage->session()->changeCount(), "and is not counted as saved");
    {
        auto* pFooter = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 评审 A-M13：底栏也说（关页那一次状态行马上看不见）
        expect(pFooter && pFooter->hintText().contains(QStringLiteral("界面布局没存上")), "the footer says so too", pFooter ? pFooter->hintText() : QString());
    }
    pLog->strFail.clear();
    const int nSavedBefore = static_cast<int>(pLog->vecDocs.size());
    pPage->flushSave(false);
    expect(pLog->vecDocs.size() == nSavedBefore + 1 && pPage->savedChangeCount() == pPage->session()->changeCount(), "the next save retries and succeeds");

    // ---- 回生产态之前先交掉没回车的字：交给运行画面的那份要有它（页面藏起来时编辑框才失焦交值，那时文档已经拷走）
    {
        const QString strViewNow = pPage->session()->currentView().strId;   // 20261019 ZJH 这个视图里有 label#1
        pPage->session()->selectOnly({QStringLiteral("label#1")});
        pProps->rebuildNow();
        if (auto* pText = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("prop:text")))) {
            pText->setFocus();
            pump(20);
            pText->setText(QStringLiteral("生产前"));   // 20261019 ZJH 打了没回车
        }
        AppMode::instance().setMode(AppMode::Mode::Run);
        pump(150);
        const UiView* pV = pWin->uiDoc().view(strViewNow);
        const UiWidget* pLblW = pV ? pV->find(QStringLiteral("label#1")) : nullptr;
        expect(pLblW && pLblW->mapProps.value(QStringLiteral("text")).toString() == QStringLiteral("生产前"), "switching to production commits text being typed before handing the document over",
               pLblW ? pLblW->mapProps.value(QStringLiteral("text")).toString() : QString());
        AppMode::instance().setMode(AppMode::Mode::Setup);
        pump(200);
    }
    // ---- 评审 A-I1：右键菜单开着时设计页被关（菜单 exec 期间闲置降权 / 换型），菜单跟着关
    QMenu* pMenu = pCanvas->buildContextMenu(pPage);
    pMenu->popup(pCanvas->mapToGlobal(QPoint(20, 20)));
    pump(50);
    expect(pMenu->isVisible(), "the context menu is open");
    pWin->closeUiDesigner();
    pump(50);
    expect(!pMenu->isVisible(), "closing the designer closes an open context menu");
    pMenu->deleteLater();

    // ---- 评审 B-8：关窗之前把停手还没到 0.5 s 的改动存完
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(150);
    pPage->insertFromLibrary(QStringLiteral("rect"));
    pump(30);
    const int nBeforeWinClose = static_cast<int>(pLog->vecDocs.size());
    pWin->close();
    pump(100);
    expect(pLog->vecDocs.size() == nBeforeWinClose + 1 && pLog->vecFinal.last(), "closing the window saves the pending edit as the final save",
           QStringLiteral("%1 -> %2").arg(nBeforeWinClose).arg(pLog->vecDocs.size()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 父进程一侧：起子进程跑一个场景
int runDesignUiChildProcess(const QString& strScenario, QString* pOut) {
    QTemporaryDir root;
    if (!root.isValid()) return -100;
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    env.insert(QStringLiteral("QT_QPA_FONTDIR"), QStringLiteral("C:/Windows/Fonts"));   // 20261019 ZJH offscreen 要它才有中文字形
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--uidesign-ui-child"), strScenario, root.path()});
    if (!proc.waitForStarted(10000)) return -101;
    if (!proc.waitForFinished(120000)) {
        proc.kill();
        proc.waitForFinished(5000);
        *pOut = QString::fromLocal8Bit(proc.readAll()) + QStringLiteral("\n<timeout>");
        return -102;
    }
    *pOut = QString::fromLocal8Bit(proc.readAll());
    const QString strDump = qEnvironmentVariable("QUARTZ_UIDESIGN_DUMP");   // 20261019 ZJH 开发查因用：设了目录就把子进程输出整份落盘（不设什么都不做）
    if (!strDump.isEmpty()) {
        QFile fDump(strDump + QLatin1Char('/') + strScenario + QStringLiteral(".txt"));
        if (fDump.open(QIODevice::WriteOnly)) fDump.write(pOut->toUtf8() + QByteArray("\nexit ") + QByteArray::number(proc.exitCode()));
    }
    if (proc.exitStatus() != QProcess::NormalExit) return -103;
    return proc.exitCode();
}


// ============================================================================
// 20261019 ZJH Q14b 场景 system：产线控制控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md R2–R9）
// ============================================================================

// 20261019 ZJH 假产线（同 TestAsmUi 场景 linectl 的造法）：起停只改「在跑」；单次运行总成功；strBusy 非空 = 有装配动作在跑（优雅停止要等它）
struct SystemLineFake {
    bool    bStarted = false;   // 20261019 ZJH 装配器在跑
    bool    bStartOk = true;    // 20261019 ZJH 起不起得来
    QString strBusy;            // 20261019 ZJH 非空 = 有动作在跑

    qv::LineSteps steps() {
        qv::LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };   // 20261019 ZJH 装配总成功（装之前总是停着的）
        s.fnStart = [this](bool, QString* pErr) {   // 20261019 ZJH 起：可设失败
            if (!bStartOk) {
                if (pErr) *pErr = QStringLiteral("camera X failed");
                return false;
            }
            bStarted = true;
            return true;
        };
        s.fnStop = [this] { bStarted = false; };       // 20261019 ZJH 停
        s.fnRelease = [this] { bStarted = false; };    // 20261019 ZJH 拆
        s.fnStarted = [this] { return bStarted; };     // 20261019 ZJH 在不在跑
        s.fnHasStations = [] { return true; };         // 20261019 ZJH 有工位
        s.fnBusyAction = [this] { return strBusy; };   // 20261019 ZJH 有没有动作在跑
        s.fnQuiesce = [] {};
        s.fnJobStations = [] { return QStringList{QStringLiteral("S1")}; };   // 20261019 ZJH 参与单次运行的工位只有 S1
        s.fnSingleStart = [this](const QStringList&, QString*) { bStarted = true; return true; };   // 20261019 ZJH 单次运行起：总成功
        s.fnSingleStop = [this] { bStarted = false; };   // 20261019 ZJH 单次运行停
        return s;
    }
};

// 20261019 ZJH 在部件上一点合成一次左键单击（按下 + 松开同一点：与用户点它同一条路）
void tapAt(QWidget* w, const QPoint& pt) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &release);
}

// 20261019 ZJH 过 nMs 毫秒点掉此刻弹着的模态框里字为 strButton 的按钮（同 TestAsmUi 的做法）
void answerModalLater(const QString& strButton, int nMs = 150) {
    QTimer::singleShot(nMs, [strButton] {
        QWidget* pModal = QApplication::activeModalWidget();   // 20261019 ZJH 此刻的模态框
        if (!pModal) {
            std::printf("info no modal to answer (%s)\n", qPrintable(strButton));
            return;
        }
        for (QAbstractButton* pBtn : pModal->findChildren<QAbstractButton*>()) {
            if (pBtn->text() == strButton) {
                pBtn->click();
                return;
            }
        }
        std::printf("info modal has no button %s\n", qPrintable(strButton));
    });
}

// 20261019 ZJH 过 nMs 毫秒在此刻弹着的菜单里选文字含 strText 的那一项（设为当前项、按回车：QMenu::exec 交回它；同 TestAsmUi 的做法）
void choosePopupLater(const QString& strText, int nMs = 150) {
    QTimer::singleShot(nMs, [strText] {
        auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());   // 20261019 ZJH 此刻的弹出菜单
        if (!pMenu) {
            std::printf("info no popup menu to choose from (%s)\n", qPrintable(strText));
            return;
        }
        for (QAction* pAct : pMenu->actions()) {   // 20261019 ZJH 逐项找
            if (!pAct->text().contains(strText)) continue;
            pMenu->setActiveAction(pAct);   // 20261019 ZJH 当前项
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);   // 20261019 ZJH 回车 = 选它
            QApplication::sendEvent(pMenu, &ev);
            return;
        }
        std::printf("info popup menu has no %s\n", qPrintable(strText));
        pMenu->close();   // 20261019 ZJH 没有这一项：关掉菜单（不卡住场景）
    });
}

// 20261019 ZJH 系统控件的文档：一个视图（三种角色都看它）= 执行控制 / 执行状态 / 接管 + 四颗按钮（启停没标题、启停有标题、金标巡检、确认报警）。
// bCustom：执行控制竖排、不显示单次；执行状态自定义两套字
UiDoc systemDoc(bool bCustom = false) {
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("sys");
    v.strName = QStringLiteral("产线控制");
    QVariantMap mapRun = uiDefaultProps(QStringLiteral("runControl"));
    QVariantMap mapState = uiDefaultProps(QStringLiteral("lineState"));
    if (bCustom) {
        mapRun.insert(QStringLiteral("layout"), QStringLiteral("vertical"));
        mapRun.insert(QStringLiteral("showSingle"), false);
        mapState.insert(QStringLiteral("textRunning"), QStringLiteral("生产中"));
        mapState.insert(QStringLiteral("textStopped"), QStringLiteral("待机"));
    }
    QVariantMap mapToggle = uiDefaultProps(QStringLiteral("button"));   // 20261019 ZJH 缺省动作 = 启停、没标题
    QVariantMap mapToggleLabeled = mapToggle;
    mapToggleLabeled.insert(QStringLiteral("label"), QStringLiteral("开关"));
    QVariantMap mapPatrol = uiDefaultProps(QStringLiteral("button"));
    mapPatrol.insert(QStringLiteral("action"), QStringLiteral("goldenPatrol"));
    QVariantMap mapAck = uiDefaultProps(QStringLiteral("button"));
    mapAck.insert(QStringLiteral("action"), QStringLiteral("ackAlarms"));
    v.vecWidgets << UiWidget{QStringLiteral("runControl#1"), QStringLiteral("runControl"), QRect(0, 0, 360, 160), mapRun}
                  << UiWidget{QStringLiteral("lineState#1"), QStringLiteral("lineState"), QRect(400, 0, 360, 110), mapState}
                  << UiWidget{QStringLiteral("takeOver#1"), QStringLiteral("takeOver"), QRect(800, 0, 160, 80), uiDefaultProps(QStringLiteral("takeOver"))}
                  << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(0, 300, 280, 100), mapToggle}
                  << UiWidget{QStringLiteral("button#2"), QStringLiteral("button"), QRect(300, 300, 280, 100), mapToggleLabeled}
                  << UiWidget{QStringLiteral("button#3"), QStringLiteral("button"), QRect(600, 300, 280, 100), mapPatrol}
                  << UiWidget{QStringLiteral("button#4"), QStringLiteral("button"), QRect(900, 300, 280, 100), mapAck};
    doc.vecViews = {v};
    doc.arrRunViews = {QStringLiteral("sys"), QStringLiteral("sys"), QStringLiteral("sys")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 按动作与有没有标题找按钮（视图里每种只摆一颗）
ButtonPanel* findButton(RunWindow* pWin, const char* szAction, bool bLabeled) {
    for (ButtonPanel* p : pWin->findChildren<ButtonPanel*>()) {
        if (p->actionKey() != QLatin1String(szAction)) continue;   // 20261019 ZJH 动作不对
        const bool bHasLabel = p->text() == QStringLiteral("开关");   // 20261019 ZJH 有标题的那颗写着「开关」
        if (bHasLabel == bLabeled) return p;
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 点按钮里那颗真 QPushButton（与用户点它同一条路；按钮经排队连接进运行画面，点完要转事件循环）
void clickButton(ButtonPanel* p) {
    if (QPushButton* pBtn = p ? p->findChild<QPushButton*>() : nullptr) pBtn->click();
}

// 20261019 ZJH 场景 system（Q14b）
int scenarioSystem() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261019 ZJH 工程师：能接管
    quartz::foundation::Audit::setUser(QStringLiteral("eng"));   // 20261019 ZJH 换人时组合根设审计执行者（接管人记在它头上）；子进程里自己设
    pump(150);
    // ---- ① 没给运行时：全灰、说清楚 ----
    pWin->setUiDoc(systemDoc());
    pump(200);
    QPointer<RunControlWidget> pRun = pWin->findChild<RunControlWidget*>();
    QPointer<LineStateWidget> pState = pWin->findChild<LineStateWidget*>();
    QPointer<TakeOverWidget> pTake = pWin->findChild<TakeOverWidget*>();
    ButtonPanel* pToggle = findButton(pWin, "toggleRun", false);
    ButtonPanel* pToggleLabeled = findButton(pWin, "toggleRun", true);
    ButtonPanel* pPatrol = findButton(pWin, "goldenPatrol", false);
    ButtonPanel* pAck = findButton(pWin, "ackAlarms", false);
    expect(pRun && pState && pTake && pToggle && pToggleLabeled && pPatrol && pAck, "system widgets and the four buttons are built");
    if (!pRun || !pState || !pTake || !pToggle || !pToggleLabeled || !pPatrol || !pAck) return 1;
    expect(pRun->isVisible() && pState->isVisible() && pTake->isVisible(), "system widgets are on screen");
    expect(pRun->geometry() == pRig->mapped(QRect(0, 0, 360, 160)), "the run control is placed by its design rect", rectText(pRun->geometry()));
    const QString strNoLine = QStringLiteral("没有产线运行时");
    expect(!pRun->runEnabled() && !pRun->singleEnabled() && pRun->tipAt(pRun->runRect().center()) == strNoLine,
           "without a runtime the run control is grey and says why", pRun->tipAt(pRun->runRect().center()));
    expect(pState->shownText() == QStringLiteral("—") && pState->toolTip() == strNoLine, "without a runtime the state block shows a dash", pState->shownText());
    expect(!pTake->switchEnabled() && pTake->toolTip() == strNoLine, "without a runtime the switch is grey");
    expect(!pToggle->buttonEnabled() && pToggle->tip() == strNoLine, "without a runtime the start/stop button is grey", pToggle->tip());
    expect(pAck->buttonEnabled(), "the ack button does not need the line");

    // ---- ② 接上运行时（不受控、就绪）----
    auto* pFake = new SystemLineFake;   // 20261019 ZJH 假产线（不释放）
    auto* pRt = new qv::LineRuntime;    // 20261019 ZJH 产线运行时（不释放）
    pRt->setSteps(pFake->steps());
    auto* pHub = new qv::LineResultHub;   // 20261019 ZJH 结果汇集器（单次运行收尾要它；不释放）
    pRt->setResultHub(pHub);
    auto* pAudit = new QStringList;   // 20261019 ZJH 记下的审计（「做了什么 -> 到」，不释放）
    pRt->setAuditFn([pAudit](const QString&, const QString& w, const QString&, const QString& t) { pAudit->append(w + QStringLiteral(" -> ") + t); });
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pWin->setLineRuntime(pRt);
    pump(150);
    expect(pRun->runCommand() == qv::LineCommand::StartContinuous && pRun->runEnabled() && pRun->singleEnabled(), "ready: start and run-once are enabled");
    expect(pRun->tipAt(pRun->runRect().center()) == QStringLiteral("启动产线"), "ready: the run button tip is the top bar's", pRun->tipAt(pRun->runRect().center()));
    expect(pRun->tipAt(QPoint(1, 1)).isEmpty(), "no tip outside the two buttons");
    expect(pState->shownText() == QStringLiteral("就绪") && pState->shownBackground() == QColor(QStringLiteral("#7f7f7f")),
           "ready: the state block uses the stopped look", pState->shownText() + QLatin1Char(' ') + pState->shownBackground().name());
    expect(!pTake->switchEnabled() && !pTake->isOn() && pTake->toolTip().contains(QStringLiteral("不用接管")), "uncontrolled: the switch is grey and says no takeover is needed");
    expect(pToggle->text() == QStringLiteral("启动") && pToggle->buttonEnabled(), "ready: the unlabeled start/stop button says start", pToggle->text());
    expect(pToggleLabeled->text() == QStringLiteral("开关") && pToggleLabeled->buttonEnabled(), "a labeled start/stop button keeps its label", pToggleLabeled->text());
    expect(!pPatrol->buttonEnabled() && pPatrol->tip().contains(QStringLiteral("没接上精度体检")), "no precision page: the patrol button is grey and says why", pPatrol->tip());
    expect(pPatrol->text() == QStringLiteral("金标巡检"), "a grey patrol button keeps its title (no text to change to)", pPatrol->text());   // 20261019 ZJH 变异表 M15
    // 20261019 ZJH 评审 B-T9：就绪时单次那颗的悬停全等（三条不能按的分支也都带「运行一次」几个字）
    expect(pRun->tipAt(pRun->singleRect().center()) == QStringLiteral("运行一次：参与工位各出一条结果，做完回到就绪"), "ready: the run-once tip is exact",
           pRun->tipAt(pRun->singleRect().center()));
    devShot(pWin, "sys_ready");   // 20261019 ZJH 开发看样子：就绪

    // ---- ③ 执行控制「连续」：启动 → 运行中 ----
    tapAt(pRun, pRun->runRect().center());
    // 20261019 ZJH 评审 B-T2：点了排在事件循环里——点完当场还没执行（控件自己的鼠标处理先返回；直连时这里已经在跑了）
    expect(pRt->state() == qv::LineState::Ready, "the click is queued: nothing has run before the event loop turns", qv::lineStateName(pRt->state()));
    pump(200);
    expect(pRt->state() == qv::LineState::Running, "the run control starts the line", qv::lineStateName(pRt->state()));
    expect(pRun->runCommand() == qv::LineCommand::Stop && pRun->runEnabled() && !pRun->singleEnabled(), "running: the run button stops and run-once is grey");
    expect(pState->shownText() == QStringLiteral("运行中") && pState->shownBackground() == QColor(QStringLiteral("#008000")),
           "running: the state block uses the running look", pState->shownText());
    expect(pToggle->text() == QStringLiteral("停止") && pToggleLabeled->text() == QStringLiteral("开关"),
           "running: the unlabeled button says stop, the labeled one keeps its label", pToggle->text());
    devShot(pWin, "sys_running");   // 20261019 ZJH 开发看样子：运行中
    // ---- ④ 再点：停止；绑定按钮启停同一条路 ----
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "the run control stops the line", qv::lineStateName(pRt->state()));
    tapAt(pRun, QPoint(1, 1));   // 20261019 ZJH 点在两颗按钮外面：什么都不做
    pump(150);
    expect(pRt->state() == qv::LineState::Ready, "a click outside the buttons does nothing");
    clickButton(pToggle);
    expect(pRt->state() == qv::LineState::Ready, "the bound button is queued too: nothing has run yet");   // 20261019 ZJH 评审 B-T2
    pump(200);
    expect(pRt->state() == qv::LineState::Running, "the bound start/stop button starts the line");
    clickButton(pToggleLabeled);
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "the labeled start/stop button stops it");
    // ---- ④b 点了之后、排队那一拍之前产线已经起了（评审 A-I1）：「连续」那颗点的时候画的是「启动」，此刻按下去是「停止」——不执行、底栏说一句 ----
    {
        tapAt(pRun, pRun->runRect().center());   // 20261019 ZJH 看到的是「启动」（排队）
        pRt->submit(qv::LineCommand::StartContinuous, qv::LineCaller{qv::LineSource::Ui, QString()}, qv::LineArgs{}, [](const qv::LineResult&) {});   // 20261019 ZJH 别处先起了线
        expect(pRt->state() == qv::LineState::Running, "the line was started elsewhere before the queued click ran");
        pump(200);
        auto* pFooterRace = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
        expect(pRt->state() == qv::LineState::Running, "the queued click does not stop a line it saw as stopped", qv::lineStateName(pRt->state()));
        expect(pFooterRace && pFooterRace->hintText().contains(QStringLiteral("刚变了")), "the footer says the state just changed",
               pFooterRace ? pFooterRace->hintText() : QString());
        tapAt(pRun, pRun->runRect().center());   // 20261019 ZJH 这回看到的是「停止」
        pump(200);
        expect(pRt->state() == qv::LineState::Ready, "a fresh click stops it");
    }

    // ---- ⑤ 单次运行 ----
    tapAt(pRun, pRun->singleRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::SingleExecution, "run-once enters single execution", qv::lineStateName(pRt->state()));
    expect(pState->shownText() == QStringLiteral("单次运行") && pState->shownBackground() == QColor(QStringLiteral("#008000")),
           "a single job uses the running look", pState->shownText());
    expect(!pRun->singleEnabled() && pRun->runCommand() == qv::LineCommand::Stop, "during the job run-once is grey and the run button stops");
    tapAt(pRun, pRun->singleRect().center());   // 20261019 ZJH 灰的那颗点了不算
    pump(150);
    expect(pRt->state() == qv::LineState::SingleExecution, "a grey run-once button does nothing");
    qv::RunRecord rec;   // 20261019 ZJH 参与工位出记录 → 汇集器说齐了
    rec.strStation = QStringLiteral("S1");
    rec.bHasFrame = true;
    rec.bOk = true;
    pHub->onRecord(rec);
    pump(300);
    expect(pRt->state() == qv::LineState::Ready, "the job finished: back to ready", qv::lineStateName(pRt->state()));
    expect(pRun->singleEnabled() && pState->shownText() == QStringLiteral("就绪"), "after the job the run control and the block are back to ready");

    // ---- ⑥ 受 PLC 控制：灰；拨开关接管 → 能控制；拨回交还 ----
    pRt->setRemoteControlled(true);
    pump(150);
    expect(!pRun->runEnabled() && !pRun->singleEnabled(), "remote: the run control is grey");
    // 20261019 ZJH 评审 B-T9：全等（连续那颗的悬停也带「PLC」）
    expect(pRun->tipAt(pRun->singleRect().center()) == QStringLiteral("产线由 PLC 控制：接管后才能在本机运行一次"), "remote: the run-once tip names the controller",
           pRun->tipAt(pRun->singleRect().center()));
    expect(pState->shownText() == QStringLiteral("就绪") && pState->toolTip().contains(QStringLiteral("PLC")),
           "remote: the block shows only the state, the tooltip names the controller", pState->shownText());
    expect(pTake->switchEnabled() && !pTake->isOn() && pTake->trackColor() == QColor(QStringLiteral("#3c3c3c")), "remote: the switch can be flipped and is off");
    expect(!pToggle->buttonEnabled(), "remote: the start/stop button is grey");
    tapAt(pRun, pRun->runRect().center());   // 20261019 ZJH 灰的连续那颗点了不算
    pump(150);
    expect(pRt->state() == qv::LineState::Ready, "a grey run button does nothing");
    tapAt(pTake, pTake->trackRect().center());
    pump(200);
    expect(pRt->takenOver(), "flipping the switch takes the line over");
    expect(pTake->isOn() && pTake->trackColor() == QColor(QStringLiteral("#78cc00")), "taken over: the switch is on", pTake->trackColor().name());
    expect(pTake->toolTip().contains(QStringLiteral("eng")), "taken over: the tooltip names who took over", pTake->toolTip());
    expect(pRun->runEnabled() && pRun->singleEnabled() && pToggle->buttonEnabled(), "taken over: the run control and the button are enabled again");
    devShot(pWin, "sys_taken");   // 20261019 ZJH 开发看样子：接管
    expect(pAudit->join(QLatin1Char('|')).contains(QStringLiteral("接管产线")), "the takeover is audited", pAudit->join(QLatin1Char('|')));
    tapAt(pTake, pTake->trackRect().center());
    pump(200);
    expect(!pRt->takenOver() && !pTake->isOn(), "flipping back releases the line");
    expect(pAudit->join(QLatin1Char('|')).contains(QStringLiteral("交还控制")), "the release is audited");
    // ---- ⑥b 运行态菜单的「接管产线 / 交还」与开关是同一条路：菜单接管、开关跟着开；菜单交还、开关跟着关 ----
    if (auto* pBar = pWin->findChild<TopBar*>()) {
        choosePopupLater(QStringLiteral("接管产线"));
        emit pBar->runChipClicked();
        pump(300);
        expect(pRt->takenOver() && pTake->isOn(), "the chip menu takes over and the switch follows");
        choosePopupLater(QStringLiteral("交还"));
        emit pBar->runChipClicked();
        pump(300);
        expect(!pRt->takenOver() && !pTake->isOn(), "the chip menu returns control and the switch follows");
    } else {
        expect(false, "top bar exists");
    }
    // ---- ⑥b2 拨开关想接管、排队那一拍之前已经接管了（评审 B-D9）：什么都不做、不再说一遍「已接管」----
    {
        auto* pFooterTake = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
        if (pFooterTake) pFooterTake->showHint(QStringLiteral("marker"), 0);   // 20261019 ZJH 先打一个记号
        tapAt(pTake, pTake->trackRect().center());   // 20261019 ZJH 想接管（排队）
        QString strWhy;   // 20261019 ZJH 排队那一拍执行之前，别处已经接管了
        expect(pRt->takeOver(QStringLiteral("eng"), qv::TakeOverOrigin::Manual, &strWhy), "taken over elsewhere before the queued flip ran", strWhy);
        pump(200);
        expect(pRt->takenOver() && pTake->isOn(), "still taken over");
        expect(pFooterTake && pFooterTake->hintText() == QStringLiteral("marker"), "a queued take-over of a line already taken over says nothing",
               pFooterTake ? pFooterTake->hintText() : QString());
        pRt->release(qv::ReleaseReason::Manual);   // 20261019 ZJH 收回（下一段从没接管开始）
        pump(100);
    }
    // ---- ⑥c 拨开关与状态变化撞车（评审 B-T10）：「想交还」排在事件循环里时产线已经交还了——什么都不做、不说「已交还」----
    {
        QString strWhy;   // 20261019 ZJH 先接管回来
        expect(pRt->takeOver(QStringLiteral("eng"), qv::TakeOverOrigin::Manual, &strWhy) && pTake && pTake->isOn(), "taken over again for the race", strWhy);
        pump(100);
        auto* pFooterRace = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
        if (pFooterRace) pFooterRace->showHint(QStringLiteral("marker"), 0);   // 20261019 ZJH 先打一个记号
        tapAt(pTake, pTake->trackRect().center());   // 20261019 ZJH 想交还（排队）
        pRt->release(qv::ReleaseReason::Manual);      // 20261019 ZJH 排队那一拍执行之前，产线已经交还了
        pump(200);
        expect(!pRt->takenOver(), "released");
        expect(pFooterRace && pFooterRace->hintText() == QStringLiteral("marker"), "a queued release after the line was already released says nothing",
               pFooterRace ? pFooterRace->hintText() : QString());
    }
    // ---- ⑦ 操作员没有接管能力：拨不动（没有提权函数时 require 直接拒），底栏说要谁 ----
    PermGuard::instance().logout();
    pump(200);
    expect(pTake && pTake->switchEnabled(), "the operator sees the same switch (flipping asks for a login)");
    tapAt(pTake, pTake->trackRect().center());
    pump(200);
    expect(!pRt->takenOver() && !pTake->isOn(), "an operator cannot take over: the switch stays off");
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("工程师或管理员")), "the footer says who may take over", pFooter ? pFooter->hintText() : QString());
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(200);
    pRt->setRemoteControlled(false);
    pump(150);

    // ---- ⑧ 出错：连续那颗是复位、字块用主题 NG 色 ----
    pFake->bStartOk = false;
    answerModalLater(QStringLiteral("OK"), 300);   // 20261019 ZJH 启动失败弹的警告框（标准按钮 OK）
    tapAt(pRun, pRun->runRect().center());
    pump(700);
    expect(pRt->state() == qv::LineState::Error, "a failing start enters error", qv::lineStateName(pRt->state()));
    expect(pRun->runCommand() == qv::LineCommand::Reset && pRun->runEnabled(), "error: the run button resets");
    expect(pState->shownText() == QStringLiteral("出错") && pState->shownBackground() == Theme::instance().tokens().colorNg,
           "error: the state block uses the theme NG colour", pState->shownText() + QLatin1Char(' ') + pState->shownBackground().name());
    expect(pState->toolTip().contains(QStringLiteral("camera X failed")), "error: the reason is in the tooltip", pState->toolTip());
    expect(pToggle->text() == QStringLiteral("复位"), "error: the start/stop button says reset", pToggle->text());
    devShot(pWin, "sys_error");   // 20261019 ZJH 开发看样子：出错
    pFake->bStartOk = true;
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "reset from the run control brings the line back to ready", qv::lineStateName(pRt->state()));
    // ---- ⑧b 卸载配方（Q14b 变异 R24：系统控件的事实里要带「已卸载」）：字块写「未装配（已卸载）」，复位装回来 ----
    pRt->submit(qv::LineCommand::UnprepareRecipe, qv::LineCaller{qv::LineSource::Ui, QString()}, qv::LineArgs{}, [](const qv::LineResult&) {});
    pump(150);
    expect(pRt->unprepared() && pState->shownText() == QStringLiteral("未装配（已卸载）"), "unprepared: the state block says the recipe was unloaded", pState->shownText());
    pRt->submit(qv::LineCommand::Reset, qv::LineCaller{qv::LineSource::Ui, QString()}, qv::LineArgs{}, [](const qv::LineResult&) {});
    pump(200);
    expect(pRt->state() == qv::LineState::Ready && !pRt->unprepared(), "a reset assembles again", qv::lineStateName(pRt->state()));

    // ---- ⑨ 忙（优雅停止在等装配动作）：全灰、字块用主题警示色 ----
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Running, "started again");
    pFake->strBusy = QStringLiteral("取料");
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->busy(), "the graceful stop waits for the action");
    expect(!pRun->runEnabled() && !pRun->singleEnabled() && !pToggle->buttonEnabled(), "busy: the run control and the button are grey");
    expect(pState->shownBackground() == Theme::instance().tokens().colorWarnFill && pState->shownTextColor() == Theme::instance().tokens().colorOnWarn,
           "busy: the state block uses the warning colours", pState->shownText());
    devShot(pWin, "sys_busy");   // 20261019 ZJH 开发看样子：忙
    pFake->strBusy.clear();
    const bool bStopped = [pRt] {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 3000 && (pRt->busy() || pRt->state() != qv::LineState::Ready)) pump(50);
        return !pRt->busy() && pRt->state() == qv::LineState::Ready;
    }();
    expect(bStopped, "the stop completes once the action is done");
    expect(pRun->runEnabled() && pRun->runCommand() == qv::LineCommand::StartContinuous, "after the stop the run control can start again");

    // ---- ⑩ 确认报警按钮 ----
    auto* pAlarms = new AlarmCenter;   // 20261019 ZJH 报警台账（不释放）
    pWin->setAlarmCenter(pAlarms);
    pAlarms->raise(AlarmLevel::Warn, QStringLiteral("S1"), QStringLiteral("a"));
    pAlarms->raise(AlarmLevel::Error, QStringLiteral("S2"), QStringLiteral("b"));
    clickButton(pAck);
    pump(150);
    expect(pAlarms->activeCount() == 0, "the ack button acknowledges all alarms", QString::number(pAlarms->activeCount()));
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("已确认 2 条报警")), "the footer says how many", pFooter ? pFooter->hintText() : QString());

    // ---- ⑪ 属性重配：竖排、不显示单次；执行状态自定义两套字 ----
    pWin->setUiDoc(systemDoc(true));
    pump(200);
    pRun = pWin->findChild<RunControlWidget*>();
    pState = pWin->findChild<LineStateWidget*>();
    expect(pRun && pState, "the custom document rebuilds the widgets");
    if (!pRun || !pState) return 1;
    expect(!pRun->singleShown() && pRun->singleRect().isEmpty(), "showSingle off hides the run-once button");
    devShot(pWin, "sys_custom");   // 20261019 ZJH 开发看样子：竖排、不显示单次、自定义字
    expect(pState->shownText() == QStringLiteral("待机"), "the stopped look uses its own text", pState->shownText());
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Running && pState->shownText() == QStringLiteral("生产中"), "the running look uses its own text", pState->shownText());
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "stopped again");

    // ---- ⑫ 设计页预览：三种都是真控件、画示意状态（就绪、能启动、能单次、可拨的关）、不收鼠标；
    //      评审 B-T8：用自定义的那份——预览按属性配（不显示单次、停止那套的字），会话里改了属性预览跟着变 ----
    {
        UiEditSession session(systemDoc(true));   // 20261019 ZJH 编辑会话（只给预览用）
        auto* pCanvas = new UiDesignCanvas;   // 20261019 ZJH 顶层工作区
        pCanvas->resize(1200, 800);
        pCanvas->setSession(&session);
        pCanvas->show();
        pump(200);
        auto* pPrevRun = qobject_cast<RunControlWidget*>(pCanvas->previewOf(QStringLiteral("runControl#1")));
        auto* pPrevState = qobject_cast<LineStateWidget*>(pCanvas->previewOf(QStringLiteral("lineState#1")));
        auto* pPrevTake = qobject_cast<TakeOverWidget*>(pCanvas->previewOf(QStringLiteral("takeOver#1")));
        expect(pPrevRun && pPrevState && pPrevTake, "the designer previews the three kinds with the real widgets");
        if (pPrevRun && pPrevState && pPrevTake) {
            expect(pPrevRun->runCommand() == qv::LineCommand::StartContinuous && pPrevRun->runEnabled() && pPrevRun->singleEnabled(), "preview: a ready line");
            expect(!pPrevRun->singleShown(), "preview: configured from the props (run-once hidden)");
            expect(pPrevState->shownText() == QStringLiteral("待机"), "preview: the stopped look with its own text", pPrevState->shownText());
            expect(!pPrevTake->isOn() && pPrevTake->switchEnabled(), "preview: a switch that could be flipped");
            expect(pPrevRun->testAttribute(Qt::WA_TransparentForMouseEvents) && pPrevTake->testAttribute(Qt::WA_TransparentForMouseEvents), "previews do not take the mouse");
            QString strWhy;   // 20261019 ZJH 会话里改属性：未接管时底色
            expect(session.setProp(QStringLiteral("takeOver#1"), QStringLiteral("bgOff"), QStringLiteral("#00ff00"), &strWhy), "set the off colour", strWhy);
            pCanvas->syncFromSession();   // 20261019 ZJH 工作区不自己接会话：设计页每次改完调它（UiDesignerPage），这里照做
            pump(150);
            auto* pPrevTake2 = qobject_cast<TakeOverWidget*>(pCanvas->previewOf(QStringLiteral("takeOver#1")));   // 20261019 ZJH 重建了就取新的
            expect(pPrevTake2 && pPrevTake2->trackColor() == QColor(QStringLiteral("#00ff00")), "the preview follows the edited prop",
                   pPrevTake2 ? pPrevTake2->trackColor().name() : QString());
        }
        pCanvas->setSession(nullptr);   // 20261019 ZJH 会话先于工作区析构：先摘
        delete pCanvas;
    }
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261019 ZJH Q14b 评审补 场景 syswidgets：控件本身（不接运行画面）
// ============================================================================

// 20261019 ZJH 在部件上一点合成一次按下 / 松开 / 双击（分开发：造「按下之后状态变了再松开」的时序）
void mouseAt(QWidget* w, QEvent::Type eType, const QPoint& pt) {
    const Qt::MouseButtons eButtons = eType == QEvent::MouseButtonRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);   // 20261019 ZJH 松开时没有按着的键
    QMouseEvent ev(eType, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, eButtons, Qt::NoModifier);
    QApplication::sendEvent(w, &ev);
}

// 20261019 ZJH 两个颜色是否近似（抗锯齿、透明度合成之后取像素）
bool nearColor(const QColor& a, const QColor& b, int nTol) {
    return std::abs(a.red() - b.red()) <= nTol && std::abs(a.green() - b.green()) <= nTol && std::abs(a.blue() - b.blue()) <= nTol;
}

// 20261019 ZJH 部件某一点此刻画出来的颜色（grab 整个部件再取像素；按设备像素比换算）
QColor pixelAt(QWidget* w, const QPoint& pt) {
    const QImage img = w->grab().toImage();
    const qreal dDpr = img.devicePixelRatio();
    return img.pixelColor(QPoint(qRound(pt.x() * dDpr), qRound(pt.y() * dDpr)));
}

// 20261019 ZJH 场景 syswidgets（Q14b 评审补）
int scenarioSysWidgets() {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    const LineWidgetState stReady = lineWidgetStatePreview();   // 20261019 ZJH 就绪、能启动、能单次、可拨的关
    // ---- 执行控制：布局（B-T4）、小尺寸（A-M4）、背景（B-T6）----
    RunControlWidget run;
    run.resize(200, 80);
    run.configure(uiDefaultProps(QStringLiteral("runControl")));
    run.setLineState(stReady);
    run.show();
    pump(50);
    const QPoint ptSingle = run.singleRect().center();
    const QPoint ptRun = run.runRect().center();
    expect(ptSingle.x() < ptRun.x() && std::abs(ptSingle.y() - ptRun.y()) <= 1, "horizontal: run-once on the left of run",
           rectText(run.singleRect()) + QLatin1Char(' ') + rectText(run.runRect()));
    QVariantMap mapV = uiDefaultProps(QStringLiteral("runControl"));
    mapV.insert(QStringLiteral("layout"), QStringLiteral("vertical"));
    RunControlWidget runV;
    runV.resize(80, 200);
    runV.configure(mapV);
    expect(runV.singleRect().center().y() < runV.runRect().center().y() && std::abs(runV.singleRect().center().x() - runV.runRect().center().x()) <= 1,
           "vertical: run-once above run", rectText(runV.singleRect()) + QLatin1Char(' ') + rectText(runV.runRect()));
    RunControlWidget runSmall;
    runSmall.resize(50, 20);
    runSmall.configure(uiDefaultProps(QStringLiteral("runControl")));
    expect(runSmall.singleRect().width() >= 12 && runSmall.runRect().width() >= 12, "50 x 20: both circles are big enough to hit",
           rectText(runSmall.singleRect()) + QLatin1Char(' ') + rectText(runSmall.runRect()));
    expect(run.shownBackground() == t.colorPanel, "an empty background follows the theme panel colour", run.shownBackground().name());
    QVariantMap mapBg = uiDefaultProps(QStringLiteral("runControl"));
    mapBg.insert(QStringLiteral("background"), QStringLiteral("#123456"));
    runSmall.configure(mapBg);
    expect(runSmall.shownBackground() == QColor(QStringLiteral("#123456")), "a configured background is used", runSmall.shownBackground().name());

    // ---- 按下 / 松开 / 双击（B-T5、A-I1、A-I2、A-M4）----
    int nRun = 0;      // 20261019 ZJH 连续那颗发了几次
    int nSingle = 0;   // 20261019 ZJH 单次那颗发了几次
    int nSeen = -1;    // 20261019 ZJH 最近一次带出来的命令
    QObject::connect(&run, &RunControlWidget::runClicked, [&nRun, &nSeen](int nCmd) { ++nRun; nSeen = nCmd; });
    QObject::connect(&run, &RunControlWidget::singleClicked, [&nSingle] { ++nSingle; });
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1 && nSeen == static_cast<int>(qv::LineCommand::StartContinuous), "a click on run emits once with the command it showed", QString::number(nSeen));
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nRun == 1 && nSingle == 0, "pressing one button and releasing on the other does nothing");
    mouseAt(&run, QEvent::MouseButtonPress, ptSingle);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nSingle == 1, "a click on run-once emits once");
    LineWidgetState stStop = stReady;   // 20261019 ZJH 在跑：连续那颗是停止
    stStop.eRunCmd = qv::LineCommand::Stop;
    stStop.strRunText = QStringLiteral("停止");
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    run.setLineState(stStop);   // 20261019 ZJH 评审 A-I1：按住期间命令换了
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1, "the command changed while pressed: releasing does nothing");
    LineWidgetState stGrey = stReady;   // 20261019 ZJH 连续那颗灰
    stGrey.bRunEnabled = false;
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    run.setLineState(stGrey);    // 20261019 ZJH 按住期间变灰
    run.setLineState(stReady);   // 20261019 ZJH 松开前又可按（同一条命令）
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1, "greyed while pressed cancels the press even if it is enabled again before release");
    run.setLineState(stGrey);
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);   // 20261019 ZJH 灰着按下
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1, "pressed while grey: enabling before release does not make it a click");
    LineWidgetState stSingleGrey = stReady;   // 20261019 ZJH Q14b 变异 W05：单次那颗灰着按下、松开前变可按——同样不算
    stSingleGrey.bSingleEnabled = false;
    run.setLineState(stSingleGrey);
    mouseAt(&run, QEvent::MouseButtonPress, ptSingle);
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nSingle == 1, "run-once pressed while grey: enabling before release does not make it a click", QString::number(nSingle));
    LineWidgetState stNoSingle = stReady;   // 20261019 ZJH 单次那颗灰
    stNoSingle.bSingleEnabled = false;
    mouseAt(&run, QEvent::MouseButtonPress, ptSingle);
    run.setLineState(stNoSingle);
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nSingle == 1, "run-once greyed while pressed: nothing");
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);         // 20261019 ZJH 评审 A-I2：双击 = 按下、松开、双击、松开
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    mouseAt(&run, QEvent::MouseButtonDblClick, ptRun);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 2, "a double click counts as one click", QString::number(nRun));
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);         // 20261019 ZJH 评审 A-M4：按住时被藏起来
    run.hide();
    run.show();
    pump(30);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 2, "hidden while pressed: the press is dropped");

    // ---- 悬停提示事件（变异表 M30）----
    {
        QHelpEvent ev(QEvent::ToolTip, ptSingle, run.mapToGlobal(ptSingle));   // 20261019 ZJH 停在单次那颗上
        QApplication::sendEvent(&run, &ev);
        pump(30);
        expect(QToolTip::text() == stReady.strSingleTip, "hovering run-once shows its own tip", QToolTip::text());
        QHelpEvent evRun(QEvent::ToolTip, ptRun, run.mapToGlobal(ptRun));      // 20261019 ZJH 停在连续那颗上
        QApplication::sendEvent(&run, &evRun);
        pump(30);
        expect(QToolTip::text() == stReady.strRunTip, "hovering run shows the top bar's tip", QToolTip::text());
        QHelpEvent evOut(QEvent::ToolTip, QPoint(1, 1), run.mapToGlobal(QPoint(1, 1)));   // 20261019 ZJH 两颗外面
        QApplication::sendEvent(&run, &evOut);
        pump(500);   // 20261019 ZJH QToolTip::hideText 过约 300 ms 才真正收起
        expect(!QToolTip::isVisible() || QToolTip::text().isEmpty(), "hovering outside the buttons hides the tip", QToolTip::text());
    }

    // ---- 画法：图标随命令、灰掉、按下压暗（B-T6 取像素）----
    run.setLineState(stReady);
    pump(20);
    expect(nearColor(pixelAt(&run, ptRun), t.colorOnAccent, 40), "start: the centre of the run button is the white play icon", pixelAt(&run, ptRun).name());
    LineWidgetState stReset = stReady;   // 20261019 ZJH 复位：只画一圈箭头，中心是按钮色
    stReset.eRunCmd = qv::LineCommand::Reset;
    run.setLineState(stReset);
    pump(20);
    expect(nearColor(pixelAt(&run, ptRun), t.colorPrimary, 12), "reset: the centre is the button colour (only the ring is drawn)", pixelAt(&run, ptRun).name());
    run.setLineState(stStop);
    pump(20);
    expect(nearColor(pixelAt(&run, ptRun), t.colorOnAccent, 40), "stop: the centre is the white square", pixelAt(&run, ptRun).name());
    LineWidgetState stStopGrey = stStop;   // 20261019 ZJH 灰掉：降透明度
    stStopGrey.bRunEnabled = false;
    run.setLineState(stStopGrey);
    pump(20);
    expect(!nearColor(pixelAt(&run, ptRun), t.colorOnAccent, 40), "grey: the icon is faded", pixelAt(&run, ptRun).name());
    run.setLineState(stReady);
    const QPoint ptRing = ptRun + QPoint(qRound(run.runRect().width() * 0.42), 0);   // 20261019 ZJH 圆里、图标外的一点（启动图标的环在 0.33 直径处）
    pump(20);
    expect(nearColor(pixelAt(&run, ptRing), t.colorPrimary, 12), "idle: the button colour", pixelAt(&run, ptRing).name());
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);   // 20261019 ZJH 按住
    pump(20);
    expect(nearColor(pixelAt(&run, ptRing), t.colorPrimary.darker(130), 12), "pressed: the button is darker", pixelAt(&run, ptRing).name());
    mouseAt(&run, QEvent::MouseButtonRelease, QPoint(1, 1));   // 20261019 ZJH 松在外面（不算点）
    pump(20);
    expect(nearColor(pixelAt(&run, ptRing), t.colorPrimary, 12) && nRun == 2, "released outside: back to the button colour, no click", pixelAt(&run, ptRing).name());

    // ---- 执行状态字块（B-T6 / B-T7）----
    LineStateWidget blk;
    blk.resize(180, 55);
    QVariantMap mapS = uiDefaultProps(QStringLiteral("lineState"));
    mapS.insert(QStringLiteral("textStopped"), QStringLiteral("待机"));
    mapS.insert(QStringLiteral("textRunning"), QStringLiteral("生产中"));
    blk.configure(mapS);
    blk.setLineState(lineWidgetStateWithoutLine());
    expect(blk.shownText() == QStringLiteral("—"), "no runtime: a dash even with a custom stopped text", blk.shownText());
    LineViewInput in;
    in.eState = qv::LineState::Error;
    in.strLastError = QStringLiteral("x");
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("出错") && blk.shownTextColor() == t.colorOnAccent, "error: the state text in white, custom texts not used", blk.shownText());
    in.eState = qv::LineState::Running;
    in.bBusy = true;
    in.strBusyLabel = QStringLiteral("停止中");
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("停止中"), "busy: the busy label, custom texts not used", blk.shownText());
    in.bBusy = false;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("生产中") && blk.shownTextColor() == t.colorOnAccent && blk.shownBackground() == QColor(QStringLiteral("#008000")),
           "running: its own text, white on the running colour", blk.shownText());
    in.eState = qv::LineState::Ready;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("待机") && blk.shownTextColor() == t.colorOnAccent && blk.shownBackground() == QColor(QStringLiteral("#7f7f7f")),
           "stopped: its own text, white on the stopped colour", blk.shownText());
    QVariantMap mapClr = mapS;   // 20261019 ZJH 清空两套底色：运行回落主题 OK 色、停止回落面板色 + 主题字色（T1-b）
    mapClr.insert(QStringLiteral("bgRunning"), QString());
    mapClr.insert(QStringLiteral("bgStopped"), QString());
    blk.configure(mapClr);
    expect(blk.shownBackground() == t.colorPanel && blk.shownTextColor() == t.colorText, "cleared stopped colour: panel background, theme text colour",
           blk.shownBackground().name() + QLatin1Char(' ') + blk.shownTextColor().name());
    in.eState = qv::LineState::Running;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownBackground() == t.colorOk && blk.shownTextColor() == t.colorOnAccent, "cleared running colour: the theme OK colour", blk.shownBackground().name());
    mapClr.insert(QStringLiteral("color"), QStringLiteral("#ff0000"));   // 20261019 ZJH 配了字色：运行 / 停止两套用它，出错不用
    blk.configure(mapClr);
    expect(blk.shownTextColor() == QColor(QStringLiteral("#ff0000")), "running: the configured text colour");
    in.eState = qv::LineState::Ready;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownTextColor() == QColor(QStringLiteral("#ff0000")), "stopped: the configured text colour");
    in.eState = qv::LineState::Halted;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownTextColor() == t.colorOnAccent && blk.shownBackground() == t.colorNg, "halted: NG background, white text (the configured colour is not used)");
    expect(blk.shownFont().pointSize() == 20 && !blk.shownFont().bold() && blk.shownFont().family() == t.strFontFamily, "default font: theme family, 20 pt, not bold",
           blk.shownFont().family());
    expect(blk.shownAlignment() == (Qt::AlignHCenter | Qt::AlignVCenter), "default alignment: centred");
    QVariantMap mapF = mapS;
    mapF.insert(QStringLiteral("fontPt"), 30);
    mapF.insert(QStringLiteral("bold"), true);
    mapF.insert(QStringLiteral("align"), QStringLiteral("left"));
    mapF.insert(QStringLiteral("valign"), QStringLiteral("bottom"));
    blk.configure(mapF);
    expect(blk.shownFont().pointSize() == 30 && blk.shownFont().bold(), "configured font size and bold");
    expect(blk.shownAlignment() == (Qt::AlignLeft | Qt::AlignBottom), "configured alignment: left, bottom");
    mapF.insert(QStringLiteral("align"), QStringLiteral("right"));
    mapF.insert(QStringLiteral("valign"), QStringLiteral("top"));
    blk.configure(mapF);
    expect(blk.shownAlignment() == (Qt::AlignRight | Qt::AlignTop), "configured alignment: right, top");

    // ---- 接管开关（B-T5 / B-T6 / A-I1 / A-I2 / A-M4）----
    TakeOverWidget sw;
    sw.resize(80, 40);
    sw.configure(uiDefaultProps(QStringLiteral("takeOver")));
    sw.show();
    LineViewInput inR;   // 20261019 ZJH 受控没接管：可拨的关
    inR.eState = qv::LineState::Ready;
    inR.bRemote = true;
    const LineWidgetState stOff = lineWidgetStateOf(inR);
    inR.bTakenOver = true;   // 20261019 ZJH 已接管：开
    inR.strTakenBy = QStringLiteral("eng");
    const LineWidgetState stOn = lineWidgetStateOf(inR);
    LineViewInput inFree;   // 20261019 ZJH 不受控：灰
    inFree.eState = qv::LineState::Ready;
    const LineWidgetState stFree = lineWidgetStateOf(inFree);
    sw.setLineState(stOff);
    expect(sw.handleRect().center().x() < QRectF(sw.trackRect()).center().x(), "off: the handle is on the left");
    expect(sw.trackColor() == QColor(QStringLiteral("#3c3c3c")) && sw.handleColor() == QColor(QStringLiteral("#ffffff")), "off: the default colours");
    sw.setLineState(stOn);
    expect(sw.handleRect().center().x() > QRectF(sw.trackRect()).center().x(), "on: the handle is on the right");
    expect(sw.trackColor() == QColor(QStringLiteral("#78cc00")), "on: the default on colour");
    QVariantMap mapC = uiDefaultProps(QStringLiteral("takeOver"));   // 20261019 ZJH 清空两种底色、句柄配绿
    mapC.insert(QStringLiteral("bgOn"), QString());
    mapC.insert(QStringLiteral("bgOff"), QString());
    mapC.insert(QStringLiteral("handle"), QStringLiteral("#00ff00"));
    sw.configure(mapC);
    expect(sw.trackColor() == t.colorOk && sw.handleColor() == QColor(QStringLiteral("#00ff00")), "cleared on colour follows the theme; configured handle colour");
    sw.setLineState(stOff);
    expect(sw.trackColor() == t.colorTextDim, "cleared off colour follows the theme");
    mapC.insert(QStringLiteral("handle"), QString());
    sw.configure(mapC);
    expect(sw.handleColor() == t.colorOnAccent, "cleared handle colour follows the theme");
    int nWant = 0;           // 20261019 ZJH 发了几次「想要的开合」
    bool bLastWant = false;  // 20261019 ZJH 最近一次想要的
    QObject::connect(&sw, &TakeOverWidget::toggleRequested, [&nWant, &bLastWant](bool b) { ++nWant; bLastWant = b; });
    const QPoint ptT = sw.trackRect().center();
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1 && bLastWant, "flipping an off switch asks to take over");
    sw.setLineState(stFree);
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "a grey switch does nothing");
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, QPoint(0, 0));   // 20261019 ZJH 松在轨道外（轨道四周留 2 px）
    expect(nWant == 1, "releasing outside the track does nothing");
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    sw.setLineState(stFree);   // 20261019 ZJH 评审 A-I1：按住期间变得不可拨
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "greyed while pressed: nothing");
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    sw.setLineState(stOn);     // 20261019 ZJH 评审 A-I1：按住期间开合变了
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "flipped by someone else while pressed: nothing");
    sw.setLineState(stFree);   // 20261019 ZJH Q14b 变异 W20：灰着按下、松开前变得可拨——不算
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "pressed while grey: becoming flippable before release does nothing", QString::number(nWant));
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);    // 20261019 ZJH 评审 A-I2：双击只算一次
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    mouseAt(&sw, QEvent::MouseButtonDblClick, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 2, "a double click flips once", QString::number(nWant));
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);    // 20261019 ZJH 评审 A-M4：按住时被藏起来
    sw.hide();
    sw.show();
    pump(30);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 2, "hidden while pressed: the press is dropped");
    TakeOverWidget swTall;   // 20261019 ZJH 评审 A-M4：高大于宽——句柄不出轨道、开关两个位置不重叠
    swTall.resize(40, 80);
    swTall.setLineState(stOff);
    const QRectF rcHandleOff = swTall.handleRect();
    swTall.setLineState(stOn);
    const QRectF rcHandleOn = swTall.handleRect();
    const QRectF rcTrackTall(swTall.trackRect());
    expect(rcTrackTall.contains(rcHandleOff) && rcTrackTall.contains(rcHandleOn) && !rcHandleOff.intersects(rcHandleOn), "a tall switch keeps the handle inside the track");

    // ---- 绑定按钮：认不出的动作永远灰（变异表 M16）、不抢焦点（A-M2）----
    ButtonPanel btn;
    btn.configure({{QStringLiteral("action"), QStringLiteral("explode")}});
    btn.setActionState(ActionButtonState{true, QStringLiteral("X"), QStringLiteral("tip"), false});
    expect(!btn.buttonEnabled(), "an unknown action stays grey even when told it may be pressed");
    QPushButton* pInner = btn.findChild<QPushButton*>();
    expect(pInner && pInner->focusPolicy() == Qt::NoFocus, "bound buttons do not take focus");

    // ---- 报警面板两条确认路（B-T11）----
    {
        AlarmCenter center;   // 20261019 ZJH 报警台账
        AlarmPanel panel;
        panel.setCenter(&center);
        panel.resize(700, 300);
        panel.show();
        center.raise(AlarmLevel::Warn, QStringLiteral("S1"), QStringLiteral("a"));
        center.raise(AlarmLevel::Error, QStringLiteral("S2"), QStringLiteral("b"));
        pump(350);
        QPushButton* pAll = nullptr;   // 20261019 ZJH 「确认全部」
        for (QPushButton* p : panel.findChildren<QPushButton*>()) if (p->text().contains(QStringLiteral("确认"))) pAll = p;
        expect(pAll != nullptr, "the panel has an ack-all button");
        if (pAll) pAll->click();
        pump(350);
        expect(center.activeCount() == 0, "ack all acknowledges every alarm", QString::number(center.activeCount()));
        center.raise(AlarmLevel::Warn, QStringLiteral("S3"), QStringLiteral("c"));
        center.raise(AlarmLevel::Warn, QStringLiteral("S4"), QStringLiteral("d"));
        pump(350);
        auto* pTable = panel.findChild<QTableWidget*>();
        const auto findRow = [pTable](bool bAcked) {   // 20261019 ZJH 找一行：没确认的（格子写「确认」）/ 已确认的（「已确认 …」）
            if (!pTable) return -1;
            for (int r = 0; r < pTable->rowCount(); ++r) {
                const QTableWidgetItem* pCell = pTable->item(r, 4);
                if (!pCell) continue;
                if (!bAcked && pCell->text() == QStringLiteral("确认")) return r;
                if (bAcked && pCell->text().startsWith(QStringLiteral("已确认"))) return r;
            }
            return -1;
        };
        const int nRowOpen = findRow(false);
        expect(pTable && nRowOpen >= 0, "an open alarm row is listed");
        if (pTable && nRowOpen >= 0) emit pTable->cellClicked(nRowOpen, 4);
        pump(350);
        expect(center.activeCount() == 1, "clicking a row's ack cell acknowledges that alarm", QString::number(center.activeCount()));
        const int nRowDone = findRow(true);
        expect(nRowDone >= 0, "an acknowledged row is listed");
        if (pTable && nRowDone >= 0) emit pTable->cellClicked(nRowDone, 4);
        pump(150);
        expect(center.activeCount() == 1, "clicking an acknowledged row changes nothing", QString::number(center.activeCount()));
    }
    return g_nFails == 0 ? 0 : 1;
}

}  // namespace

// 20261019 ZJH 子进程入口（TestMain 见到 --uidesign-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runUiDesignUiChild(int argc, char** argv) {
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzUiDesignChildTest"));   // 20261019 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzUiDesignChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);
    const QString strRoot = QString::fromLocal8Bit(argv[3]);
    // 20261019 ZJH 设置一律写临时目录：运行窗口构造时读启动态、场景里切态会落盘（AppMode::setMode → app/mode），不隔离就读写用户真实的注册表
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    AppSettings::setSettingsScope(QStringLiteral("QuartzUiDesignChildTest"), QStringLiteral("QuartzUiDesignChildTest"));
    Theme::setSettingsScope(QStringLiteral("QuartzUiDesignChildTest"), QStringLiteral("QuartzUiDesignChildTest"));
    quartz::foundation::Paths::setRoot(strRoot);   // 20261019 ZJH 日志 / 审计落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;
    if (strScenario == QStringLiteral("runplace")) nRc = scenarioRunPlace();   // 20261019 ZJH Q14a-T3
    else if (strScenario == QStringLiteral("designer")) nRc = scenarioDesigner(strRoot);     // 20261019 ZJH Q14a-T4
    else if (strScenario == QStringLiteral("designer2")) nRc = scenarioDesigner2(strRoot);   // 20261019 ZJH Q14a-T4
    else if (strScenario == QStringLiteral("runplace2")) nRc = scenarioRunPlace2();          // 20261019 ZJH Q14a 评审修正
    else if (strScenario == QStringLiteral("designer3")) nRc = scenarioDesigner3(strRoot);   // 20261019 ZJH Q14a 评审修正
    else if (strScenario == QStringLiteral("system")) nRc = scenarioSystem();                // 20261019 ZJH Q14b
    else if (strScenario == QStringLiteral("syswidgets")) nRc = scenarioSysWidgets();        // 20261019 ZJH Q14b 评审补
    else std::printf("FAIL unknown scenario\n");
    std::printf("%s %s\n", nRc == 0 ? "PASS" : "FAIL", argv[2]);
    std::fflush(stdout);
    std::_Exit(nRc);
}

TEST_CASE("Q14a-T3 runplace: production picks the role's run view, places panels by mapped design rects with the widget order as z order, re-places on resize, reuses instances across views, rebuilds them for a new document, skips unknown kinds, keeps the window width") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("runplace"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a-T4 designer: opens in place as setup page 4, library greys built-ins already in the view, inserts real previews, edits apply at once, saves after a pause, clamps, undoes, nudges, drags, resizes, band-selects, adds and renames views, warns about cover, finish hands the document to the run window") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("designer"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a-T4 designer2: production preview keeps the page and its history, reopening keeps the session, closing and logging out save before closing") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("designer2"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a review runplace2: same-numbered instances in two views are two widgets, hidden image displays are not fed and catch up when shown, kind minimums cover widget minimums") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("runplace2"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a review designer3: renaming, pending input, refused values, shortcut override, canvas gestures, property editors, align buttons, save failures, open menus and window close") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("designer3"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14b system: run control, line state and take-over follow the line runtime; bound buttons follow it too; previews are the real widgets") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("system"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14b syswidgets: layout, press and release rules, double click, hover, pixels, state block branches, switch handle and rules, unknown actions, alarm panel acks") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("syswidgets"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}
