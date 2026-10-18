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
#include <doctest/doctest.h>

#include "AppMode.h"            // 生产态 / 调机态
#include "BuiltinTools.h"       // 内置流程工具（编辑器接管调机态要它）
#include "FlowEditController.h" // 编辑器（调机态盖页要接管了编辑器才摆）
#include "PluginHost.h"         // 插件注册表
#include "UiDesignCanvas.h"     // 被测：设计页工作区
#include "UiDesignerPage.h"     // 被测：设计页
#include "UiPropertyPanel.h"    // 被测：属性面板
#include "AppSettings.h"        // 设置作用域（子进程写临时目录）
#include "DesignWidgets.h"      // 被测：标签 / 矩形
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
    expect(pLib->topLevelItemCount() == 4, "library lists four categories", QString::number(pLib->topLevelItemCount()));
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
