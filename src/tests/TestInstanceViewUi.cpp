// 20261111 ZJH S4b（节点设置窗口整窗退役，第四段）：逐个检测的「看第几个」搬进主界面调机图条的界面用例。
// 同 TestCalcRulesPanelUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --instview-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildFinish 直接终止本进程收尾；父进程只看退出码与输出。
// 真实 HALCON 试跑：造一张图 + 逐个检测区（假源「NccMatch」找到 3 个、区内假量测「Caliper」对第 2、3 个判不合格，见 PerInstanceFakes.h）；
// 真实编辑器（FlowEditController）与它的预览条、执行器；用例包一层记录每次派出去的试跑请求。
//
// 场景：
//   instview   区内工具选中且试跑后下拉露出（个数、缺省 = 第一个不合格的、选项文字同窗口）；区外工具不露；选第 k 个 → 预览图是第 k 个的图、请求 nOnlyInstance == k；
//              改参数自动重跑只跑选中那一个、结果回来仍看着它；「只运行本节点」同；「试跑一帧」全跑并更新选项；个数变少越界退回缺省；换工具再回来重来；换工位收起
//   instgone   （20261111 ZJH S5 评审 S2）区内工具改名 / 删除之后「看第几个」不悬空：改名后下拉收起、再试跑在新名下露出；删除后收起、不再记着「正看哪一个」
//   instplaces 检测排法 / 旧样子（工作区里预览条）下下拉都可用；对位位置工位（非装配主干）里同样可用；装配主干在编辑区不试跑（结构锁、试跑交阶段板），没有逐个试跑结果可看
#include <doctest/doctest.h>

#include "AppMode.h"             // 20261111 ZJH 调机态
#include "AppSettings.h"         // 20261111 ZJH 改了就跑开关（写临时目录）
#include "AsmCreate.h"           // 20261111 ZJH 场景 instplaces：建一个对位工位
#include "AsmTrunk.h"            // 20261111 ZJH 场景 instplaces：位置工位名
#include "BuiltinTools.h"        // 20261111 ZJH 内置流程工具（与组合根同口径）
#include "CheckItem.h"           // 20261111 ZJH instanceTagText
#include "EditorToolBar.h"       // 20261111 ZJH 顶栏：点「试跑一帧」
#include "FlowCanvas.h"          // 20261111 ZJH 场景 instgone：画布改名（renameNodeInteractive）
#include "FlowEditController.h"  // 20261111 ZJH 被测：编辑器
#include "HalconView.h"          // 20261111 ZJH 预览条里的大图视图（读显示替身）
#include "LimitSheet.h"          // 20261111 ZJH 评审 I3：用同一份检查项建总表行、核 ± 基准
#include "LocalFlowRunner.h"     // 20261111 ZJH 请求（nOnlyInstance）与执行器
#include "Logger.h"              // 20261111 ZJH 子进程日志写临时目录
#include "Paths.h"               // 20261111 ZJH 子进程根目录
#include "PerInstanceFakes.h"    // 20261111 ZJH 假源 / 假量测（逐个检测区）
#include "PermGuard.h"           // 20261111 ZJH 工程师登录
#include "PluginHost.h"          // 20261111 ZJH 插件注册表
#include "PreviewStrip.h"        // 20261111 ZJH 被测：调机图条上的「看第几个」
#include "Solution.h"            // 20261111 ZJH 内存方案
#include "Theme.h"               // 20261111 ZJH 截图要套上全局样式表
#include "ToolFlowView.h"        // 20261111 ZJH 工具流程视图：点工具
#include "ToolRegistry.h"        // 20261111 ZJH 注册表
#include "ToolWorkspace.h"       // 20261111 ZJH 工作区（预览条交给它）
#include <HalconCpp.h>            // 20261111 ZJH 造一张图落盘、读灰度

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QInputDialog>   // 20261111 ZJH 场景 instgone：改名弹框
#include <QTimer>
#include <QJsonObject>
#include <QMetaObject>
#include <QSettings>
#include <QSignalSpy>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <limits>
#include <memory>

#ifdef _WIN32
#include <crtdbg.h>    // 20261111 ZJH Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // 20261111 ZJH SetErrorMode：崩溃不弹 WER 对话框
#endif
#include "UiChildSupport.h"   // 20261111 ZJH 子进程收尾与父进程两段等待

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

constexpr const char* kSt = "S1";   // 20261111 ZJH 工位名（ASCII：命令行与日志里好认）
int g_nFails = 0;                   // 20261111 ZJH 本场景失败条数

// 20261111 ZJH 断言：不过就打一行 FAIL 并计数（不中断场景，后面的照样跑）
void expect(bool bOk, const char* szWhat, const QString& strDetail = QString()) {
    if (bOk) return;                                                      // 20261111 ZJH 过了不说话
    ++g_nFails;                                                           // 20261111 ZJH 失败数 +1
    std::printf("FAIL %s %s\n", szWhat, qPrintable(strDetail));          // 20261111 ZJH 打一行，父进程认
    std::fflush(stdout);                                                  // 20261111 ZJH 冲进管道
}

// 20261111 ZJH 处理事件若干毫秒
void pump(int nMs) {
    QElapsedTimer timer;  // 20261111 ZJH 计时
    timer.start();        // 20261111 ZJH 开始
    while (timer.elapsed() < nMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261111 ZJH 转事件循环
}

// 20261111 ZJH 等条件成立（最多 nMs 毫秒，推着事件循环）
bool until(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer timer;   // 20261111 ZJH 计时
    timer.start();         // 20261111 ZJH 开始
    while (!fn() && timer.elapsed() < nMs) pump(30);   // 20261111 ZJH 推事件循环
    return fn();           // 20261111 ZJH 最后再问一次
}

// 20261111 ZJH 造一个节点
qv::FlowNode mk(const QString& strName, const QString& strType) {
    qv::FlowNode n;          // 20261111 ZJH 新节点
    n.strName = strName;     // 20261111 ZJH 名字
    n.strType = strType;     // 20261111 ZJH 类型
    return n;                // 20261111 ZJH 交回
}

// 20261111 ZJH 在临时根写一张调机图（暗底；假算子不看内容，只要有图可钉）
QString writeImage(const QString& strRoot) {
    QDir().mkpath(strRoot);   // 20261111 ZJH 根目录不存在（对位那一套放在子目录里）HALCON 写图会抛异常：先建
    const QString strImg = strRoot + QStringLiteral("/inst.png");   // 20261111 ZJH 图像源读的图
    HalconCpp::HImage img;                                          // 20261111 ZJH 640 × 512
    img.GenImageConst("byte", 640, 512);
    img = img.ScaleImage(0.0, 40.0);
    img.WriteImage("png", 0, strImg.toStdString().c_str());
    return strImg;
}

// 20261111 ZJH 一张 4×4 小图的灰度（假量测按「第几个」画：灰度 = 第几个，1 起；没有这张图 = -1）
int grayOf(const HalconCpp::HImage& img) {
    if (!img.IsInitialized()) return -1;   // 20261111 ZJH 没有图
    return img.GetGrayval(0, 0).I();       // 20261111 ZJH 左上角灰度
}

const QString kSrc = QStringLiteral("图像源");   // 20261111 ZJH 图像源节点（区外）
const QString kMatch = QStringLiteral("源");     // 20261111 ZJH 逐个检测的源（假「NccMatch」，开了 perInstance）
const QString kMeas = QStringLiteral("卡尺");    // 20261111 ZJH 区内的量测（假「Caliper」）

// 20261111 ZJH 试跑请求的记录：每次派工记一条
struct SeenReq {
    QString strOnly;       // 20261111 ZJH 单跑哪个节点（空 = 不是单跑）
    QString strStopAfter;  // 20261111 ZJH 跑到哪个节点为止
    int     nOnlyInstance = -1;   // 20261111 ZJH 只跑第几个（-1 = 全部）
};

// 20261111 ZJH 子进程的被测环境：注册表（假源 / 假量测顶替真的）、方案、编辑器
struct InstRig {
    qv::ToolRegistry registry;                     // 20261111 ZJH 注册表
    qv::Solution sol;                              // 20261111 ZJH 内存方案
    std::unique_ptr<FlowEditController> pEditor;   // 20261111 ZJH 编辑器（堆上：收尾不析构）
    std::vector<SeenReq> vecSeen;                  // 20261111 ZJH 派出去的请求
    QString strStation;                            // 20261111 ZJH 打开的工位

    // 20261111 ZJH fnBuild 往方案里放工位（返回要打开的工位名；缺省搭检测工位 S1）
    bool setUp(const QString& strRoot, const std::function<QString(qv::Solution&, const QString&)>& fnBuild = {}) {
        qv::PluginHost host;   // 20261111 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261111 ZJH 真插件
        QString strErr;   // 20261111 ZJH 注册失败的原因
        qv::registerBuiltinFlowTools(registry, &strErr);   // 20261111 ZJH 内置流程工具
        // 20261111 ZJH 假源顶替「NccMatch」、假量测顶替「Caliper」（区按类型名认源；同 TestLocalFlowRunner 的做法）
        registry.unregisterTool(QStringLiteral("NccMatch"));
        registry.unregisterTool(QStringLiteral("Caliper"));
        expect(registry.registerTool(QStringLiteral("NccMatch"), [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tests::PiFakeSource); }, &strErr), "fake source registered", strErr);
        expect(registry.registerTool(QStringLiteral("Caliper"), [] { return std::unique_ptr<quartz::abi::ITool>(new quartz::tests::PiFakeMeasure); }, &strErr), "fake measure registered", strErr);
        const QString strImg = writeImage(strRoot);   // 20261111 ZJH 调机图
        QString strOpen = fnBuild ? fnBuild(sol, strImg) : QString();   // 20261111 ZJH 场景自己搭方案
        if (strOpen.isEmpty()) {   // 20261111 ZJH 缺省：图像源 → 源 → 卡尺
            qv::StationDef st;
            st.strName = QString::fromLatin1(kSt);
            st.strExecutor = QStringLiteral("local");   // 20261111 ZJH 本机执行
            qv::FlowNode src = mk(kSrc, QStringLiteral("ImageSource"));
            src.params.set(QStringLiteral("source"), QStringLiteral("file"));   // 20261111 ZJH 单张图片
            src.params.set(QStringLiteral("imageFile"), strImg);
            qv::FlowNode match = mk(kMatch, QStringLiteral("NccMatch"));
            match.params.set(QStringLiteral("perInstance"), true);   // 20261111 ZJH 开逐个检测
            match.params.set(QStringLiteral("n"), 3);                // 20261111 ZJH 找到 3 个
            qv::FlowNode meas = mk(kMeas, QStringLiteral("Caliper"));
            meas.params.set(QStringLiteral("maxValue"), 150.0);      // 20261111 ZJH 值 = 100·(k+1)+1：第 1 个 101 合格，第 2、3 个 201 / 301 不合格
            st.flow.nodes << src << match << meas;
            st.flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kMeas};
            sol.stations.push_back(st);
            strOpen = QString::fromLatin1(kSt);
        }
        strStation = strOpen;
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师
        AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261111 ZJH 调机态
        pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));
        pEditor->setRunRequestObserverForTest([this](const LocalRunRequest& req) {   // 20261111 ZJH 记下每次派出去的请求
            vecSeen.push_back(SeenReq{req.strOnly, req.strStopAfter, req.nOnlyInstance});
        });
        pEditor->openStation(strOpen);
        pump(50);
        return pEditor->currentStation() == strOpen;
    }
    // 20261111 ZJH 方案里某工位某节点某参数
    QVariant liveParam(const QString& strSt, const QString& strNode, const QString& strKey) const {
        const qv::StationDef* pDef = sol.station(strSt);
        const qv::FlowNode* p = pDef ? pDef->flow.node(strNode) : nullptr;
        return p ? p->params.value(strKey) : QVariant();
    }
};

// 20261111 ZJH 让预览条露出来（顶层窗口；调机画面露着才有「改了就跑」）
void showStrip(PreviewStrip* pStrip) {
    pStrip->setParent(nullptr);   // 20261111 ZJH 摘出来当顶层窗口
    pStrip->resize(900, 640);
    pStrip->show();
    pump(150);
}

// 20261111 ZJH 点一次「试跑一帧」并等这一轮回来（nBefore = 点之前已有的请求数）
bool trialAndWait(InstRig* pRig, LocalFlowRunner* pRunner) {
    auto* pBar = qobject_cast<EditorToolBar*>(pRig->pEditor->toolBarWidget());   // 20261111 ZJH 顶栏
    if (!pBar || !pRunner) return false;
    QSignalSpy spy(pRunner, &LocalFlowRunner::finished);   // 20261111 ZJH 等这一轮回来
    emit pBar->trialRunClicked();                           // 20261111 ZJH 点
    const bool bGot = until([&] { return spy.count() >= 1; }, 15000);   // 20261111 ZJH 最多等 15 s
    pump(150);   // 20261111 ZJH 让控制器把结果画完
    return bGot;
}

// 20261111 ZJH 等下一轮试跑回来（动作已发出：选下拉、改参、点只运行）
bool waitNextRun(LocalFlowRunner* pRunner, int nBefore, std::vector<SeenReq>* pSeen) {
    const bool bGot = until([&] { return static_cast<int>(pSeen->size()) > nBefore && !pRunner->busy(); }, 15000);   // 20261111 ZJH 请求发出且执行器空了
    pump(250);   // 20261111 ZJH 让控制器把结果画完
    return bGot;
}

// 20261111 ZJH 下拉里各项的文字
QStringList texts(QComboBox* pPick) {
    QStringList lst;   // 20261111 ZJH 选项
    for (int i = 0; pPick && i < pPick->count(); ++i) lst << pPick->itemText(i);   // 20261111 ZJH 逐项
    return lst;
}

// 20261111 ZJH 此刻大图上摆着的替身图灰度（假量测的小图：灰度 = 第几个；没有 = -1）。先切到「输出」
int shownGray(PreviewStrip* pStrip) {
    emit pStrip->imageViewChosen(PreviewStrip::ImageView::Output, 0);   // 20261111 ZJH 与用户点「输出」同一条路
    pump(100);
    return grayOf(pStrip->view()->displayOverrideImage());
}

// ============================================================================
// 场景 instview
// ============================================================================
int scenarioInstView(const QString& strRoot) {
    auto* pRig = new InstRig();   // 20261111 ZJH 故意不释放（收尾直接终止）
    expect(pRig->setUp(strRoot), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表（截图用）
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    expect(pStrip && pRunner && pStrip->instancePick(), "preview strip, runner and the instance drop-down found");
    if (!pStrip || !pRunner || !pStrip->instancePick()) return 1;
    QComboBox* pPick = pStrip->instancePick();   // 20261111 ZJH 「看第几个」
    AppSettings::setAutoRunOnChange(false);      // 20261111 ZJH 先关「改了就跑」：下面各步自己点
    showStrip(pStrip);
    std::vector<SeenReq>& vecSeen = pRig->vecSeen;   // 20261111 ZJH 派出去的请求

    // ---- a. 没有试跑结果：下拉不露 ----
    pEd->focusNode(QString::fromLatin1(kSt), kMeas);
    pump(100);
    expect(pPick->isHidden(), "a: before any run the drop-down is hidden");

    // ---- b. 试跑一帧：区内工具选中 → 下拉露出、个数对、缺省 = 第一个不合格的、选项文字同窗口；这一轮是整条跑 ----
    expect(trialAndWait(pRig, pRunner), "b: the trial run came back");
    expect(!vecSeen.empty() && vecSeen.back().nOnlyInstance == -1 && vecSeen.back().strOnly.isEmpty(), "b: the trial run is a full run (nOnlyInstance -1)");
    expect(!pPick->isHidden() && pPick->count() == 3, "b: the drop-down shows with 3 entries", QString::number(pPick->count()));
    expect(texts(pPick) == QStringList({QStringLiteral("看 #1"), QStringLiteral("看 #2 · NG"), QStringLiteral("看 #3 · NG")}), "b: the labels are the window's (view #k, NG marked)", texts(pPick).join(QStringLiteral("|")));
    expect(pPick->currentIndex() == 1 && pEd->instanceViewedForTest() == 1, "b: the default is the first failing one (#2)", QString::number(pPick->currentIndex()));
    expect(pEd->instanceSourceForTest() == kMatch, "b: the tool's region source is the matching tool", pEd->instanceSourceForTest());
    expect(grayOf(pEd->lastResultImageForTest(QStringLiteral("卡尺.img"))) == 2, "b: the tool's image in the result table is the viewed instance's (#2)");
    expect(shownGray(pStrip) == 2, "b: the preview shows the viewed instance's image (#2)", QString::number(shownGray(pStrip)));
    // 20261111 ZJH 截图：调机图条带「看第几个」（离屏无中文字体会显示方块，看版式）
    {
        const QString strShot = qEnvironmentVariable("QUARTZ_S4_SHOT_DIR");   // 20261111 ZJH 要截图时给目录
        if (!strShot.isEmpty()) pStrip->grab().save(strShot + QStringLiteral("/s4b_inst.png"));
    }

    // ---- c. 区外的工具不露：图像源、源本身 ----
    pEd->focusNode(QString::fromLatin1(kSt), kSrc);
    pump(100);
    expect(pPick->isHidden(), "c: the image source (outside the region): hidden");
    pEd->focusNode(QString::fromLatin1(kSt), kMatch);
    pump(100);
    expect(pPick->isHidden(), "c: the source itself (outside the region): hidden");

    // ---- d. 换回区内工具：重来，缺省看第一个不合格的；图是它的图 ----
    pEd->focusNode(QString::fromLatin1(kSt), kMeas);
    pump(100);
    expect(!pPick->isHidden() && pPick->count() == 3 && pPick->currentIndex() == 1, "d: back on the region tool: the drop-down is back, default #2", QString::number(pPick->currentIndex()));
    expect(shownGray(pStrip) == 2, "d: and shows #2's image", QString::number(shownGray(pStrip)));

    // ---- e. 选第 3 个：只跑它（nOnlyInstance == 2）、预览图是第 3 个的图、结果回来仍看着它 ----
    {
        const int nBefore = static_cast<int>(vecSeen.size());
        pPick->setCurrentIndex(2);
        emit pPick->activated(2);   // 20261111 ZJH 与用户在下拉里选第 3 个同一条路
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "e: the run for the chosen instance came back");
        expect(static_cast<int>(vecSeen.size()) == nBefore + 1 && vecSeen.back().strOnly == kMeas && vecSeen.back().nOnlyInstance == 2,
               "e: choosing #3 sends a single-tool run with nOnlyInstance == 2", vecSeen.empty() ? QString() : QString::number(vecSeen.back().nOnlyInstance));
        expect(pPick->currentIndex() == 2 && pEd->instanceViewedForTest() == 2 && pPick->count() == 3, "e: the result comes back still viewing #3", QString::number(pPick->currentIndex()));
        expect(grayOf(pEd->lastResultImageForTest(QStringLiteral("卡尺.img"))) == 3, "e: the tool's image is #3's");
        expect(shownGray(pStrip) == 3, "e: the preview shows #3's image", QString::number(shownGray(pStrip)));
        expect(texts(pPick).value(2) == QStringLiteral("看 #3 · NG"), "e: #3 is still marked NG", texts(pPick).join(QStringLiteral("|")));
    }

    // ---- f. 改参数（「改了就跑」开着）：自动重跑只跑选中的那个，结果回来仍看着它 ----
    {
        AppSettings::setAutoRunOnChange(true);   // 20261111 ZJH 打开
        pump(100);
        const int nBefore = static_cast<int>(vecSeen.size());
        QString strWhy;
        expect(pEd->setParamValue(kMeas, QStringLiteral("maxValue"), 250.0, &strWhy), "f: the param is written", strWhy);   // 20261111 ZJH 201 也合格了，只有 #3 的 301 不合格
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "f: the automatic rerun came back");
        expect(static_cast<int>(vecSeen.size()) == nBefore + 1 && vecSeen.back().strOnly == kMeas && vecSeen.back().nOnlyInstance == 2,
               "f: the automatic rerun runs only the viewed instance (nOnlyInstance == 2)", vecSeen.empty() ? QString() : QString::number(vecSeen.back().nOnlyInstance));
        expect(pPick->currentIndex() == 2 && grayOf(pEd->lastResultImageForTest(QStringLiteral("卡尺.img"))) == 3, "f: the result comes back still viewing #3");
        expect(shownGray(pStrip) == 3, "f: the preview still shows #3's image", QString::number(shownGray(pStrip)));
        AppSettings::setAutoRunOnChange(false);
    }

    // ---- g. 「只运行本节点」：同样只跑选中那一个 ----
    {
        const int nBefore = static_cast<int>(vecSeen.size());
        QMetaObject::invokeMethod(pEd, "onRunOnlyNode", Qt::DirectConnection, Q_ARG(QString, kMeas));   // 20261111 ZJH 右键「只运行本节点」同一个槽
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "g: the run-only-this-tool run came back");
        expect(static_cast<int>(vecSeen.size()) == nBefore + 1 && vecSeen.back().strOnly == kMeas && vecSeen.back().nOnlyInstance == 2, "g: run-only-this-tool also runs only #3",
               vecSeen.empty() ? QString() : QString::number(vecSeen.back().nOnlyInstance));
        expect(pPick->currentIndex() == 2, "g: still viewing #3");
    }

    // ---- h. 试跑一帧：全跑（nOnlyInstance == -1），选项按新结果更新（现在只有第 3 个不合格），用户选的第 3 个照旧看着 ----
    {
        expect(trialAndWait(pRig, pRunner), "h: the trial run came back");
        expect(vecSeen.back().nOnlyInstance == -1 && vecSeen.back().strOnly.isEmpty(), "h: the trial run is a full run again");
        expect(texts(pPick) == QStringList({QStringLiteral("看 #1"), QStringLiteral("看 #2"), QStringLiteral("看 #3 · NG")}), "h: the options follow the new result (only #3 fails now)", texts(pPick).join(QStringLiteral("|")));
        expect(pPick->currentIndex() == 2 && pEd->instanceViewedForTest() == 2, "h: the user's pick (#3) is kept", QString::number(pPick->currentIndex()));
        expect(shownGray(pStrip) == 3, "h: and its image is shown", QString::number(shownGray(pStrip)));
    }

    // ---- i. 个数变少（源改成只找 2 个）：选中的第 3 个越界，退回缺省（都合格 → 第一个）；下拉只剩 2 项 ----
    {
        AppSettings::setAutoRunOnChange(true);
        pump(100);
        const int nBefore = static_cast<int>(vecSeen.size());
        QString strWhy;
        expect(pEd->setParamValue(kMatch, QStringLiteral("n"), 2, &strWhy), "i: the source's count is changed", strWhy);
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "i: the rerun came back");
        // 20261111 ZJH S4 评审修复：不赌 pump(300)——等到下拉真的缩成 2 项（源改了，下游跟着重算的那一轮回来）
        expect(until([&] { return pPick->count() == 2 && !pRunner->busy(); }, 20000), "i: the second round (the tool after the changed source) came back with 2 options");
        pump(150);
        AppSettings::setAutoRunOnChange(false);
        expect(pPick->count() == 2, "i: the options shrink to 2", QString::number(pPick->count()));
        expect(pPick->currentIndex() >= 0 && pPick->currentIndex() < 2 && pEd->instanceViewedForTest() == pPick->currentIndex(), "i: the out-of-range pick falls back inside the range",
               QString::number(pPick->currentIndex()));
        expect(shownGray(pStrip) == pPick->currentIndex() + 1, "i: and the image is the shown instance's", QString::number(shownGray(pStrip)));
    }

    // ---- j. 亲手选第 2 个；再选别的工具又回来：状态重来（缺省，不是亲手选的那个）；同一个工具被重选不清 ----
    {
        const int nBefore = static_cast<int>(vecSeen.size());
        pPick->setCurrentIndex(1);
        emit pPick->activated(1);
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "j: the run for #2 came back");
        expect(vecSeen.back().nOnlyInstance == 1 && pPick->currentIndex() == 1, "j: picked #2", QString::number(vecSeen.back().nOnlyInstance));
        pEd->focusNode(QString::fromLatin1(kSt), kMeas);   // 20261111 ZJH 重选同一个工具
        pump(100);
        expect(pPick->currentIndex() == 1, "j: re-selecting the same tool keeps the user's pick", QString::number(pPick->currentIndex()));
        pEd->focusNode(QString::fromLatin1(kSt), kSrc);
        pump(100);
        expect(pPick->isHidden(), "j: another tool: hidden");
        pEd->focusNode(QString::fromLatin1(kSt), kMeas);
        pump(300);
        expect(!pPick->isHidden() && pPick->count() == 2 && pPick->currentIndex() == 0 && pEd->instanceViewedForTest() == 0, "j: back on it: the state starts over - the default (#1, all pass), not the user's earlier pick (#2)", QString::number(pPick->currentIndex()));
    }

    // ---- k. 换工位：下拉收起、状态清 ----
    {
        pEd->openStation(QString::fromLatin1(kSt));   // 20261111 ZJH 重载同一个工位也是「换」：本地结果态之外没有逐个的试跑结果可看
        pump(300);
        expect(pEd->currentStation() == QString::fromLatin1(kSt), "k: the station reloaded");
        expect(pPick->isHidden() && pEd->instanceViewedForTest() == -1, "k: reloading the station hides the drop-down and clears the state",
               QStringLiteral("%1 %2").arg(pPick->isHidden()).arg(pEd->instanceViewedForTest()));
    }
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 instplaces：旧样子（预览条在工作区里）与对位位置工位
// ============================================================================
int scenarioInstPlaces(const QString& strRoot) {
    // ---- ① 工作区里的预览条（检测排法 / 旧样子都把预览条交给工作区）：下拉照样可用 ----
    auto* pRig = new InstRig();
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    expect(pWs && pStrip && pRunner, "workspace, preview strip and runner found");
    if (!pWs || !pStrip || !pRunner) return 1;
    AppSettings::setAutoRunOnChange(false);
    QWidget* pWsW = pEd->workspaceWidget();   // 20261111 ZJH 工作区：摘出来当顶层窗口、露着
    pWsW->setParent(nullptr);
    pWsW->resize(1200, 640);
    pWsW->show();
    pWs->setImageWidget(pStrip);   // 20261111 ZJH 预览条交给工作区（宿主同口径）
    for (const bool bField : {true, false}) {   // 20261111 ZJH 先检测排法、再旧样子
        pWs->setFieldLayout(bField);
        pump(150);
        pEd->focusNode(QString::fromLatin1(kSt), kSrc);   // 20261111 ZJH 先选区外的工具再选区内的：第二轮不带着第一轮亲手选的那个
        pump(100);
        pEd->focusNode(QString::fromLatin1(kSt), kMeas);
        pump(100);
        expect(pStrip->isVisible(), bField ? "place 1 (inspection layout): the preview strip is on screen" : "place 2 (classic layout): the preview strip is on screen");
        expect(trialAndWait(pRig, pRunner), bField ? "place 1: the trial run came back" : "place 2: the trial run came back");
        QComboBox* pPick = pStrip->instancePick();
        expect(pPick && pPick->isVisible() && pPick->count() == 3 && pPick->currentIndex() == 1, bField ? "place 1 (inspection layout): the drop-down shows, default #2" : "place 2 (classic layout): the drop-down shows, default #2",
               pPick ? QString::number(pPick->count()) : QString());
        const int nBefore = static_cast<int>(pRig->vecSeen.size());
        if (pPick) {
            pPick->setCurrentIndex(0);
            emit pPick->activated(0);
        }
        expect(waitNextRun(pRunner, nBefore, &pRig->vecSeen), "the run for the chosen instance came back");
        expect(pRig->vecSeen.size() > static_cast<size_t>(nBefore) && pRig->vecSeen.back().nOnlyInstance == 0 && pEd->instanceViewedForTest() == 0,
               bField ? "place 1: choosing #1 sends nOnlyInstance == 0" : "place 2: choosing #1 sends nOnlyInstance == 0");
        expect(shownGray(pStrip) == 1, "the preview shows #1's image", QString::number(shownGray(pStrip)));
    }
    (void)pWsW;
    // ---- ② 对位位置工位（非装配主干）：位置工位里的流程同样能放逐个检测区、下拉同样可用 ----
    auto* pRig2 = new InstRig();   // 20261111 ZJH 第二套（装配方案）
    QString strPos;                // 20261111 ZJH 位置工位名
    expect(pRig2->setUp(strRoot + QStringLiteral("/asm"), [&](qv::Solution& sol, const QString& strImg) {
        sol = qv::Solution::makeEmpty(QStringLiteral("对位"));   // 20261111 ZJH 空方案
        sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
        sol.cameras.insert(QStringLiteral("相机2"), QJsonObject());
        quartz::assembly::AssemblyDef def = quartz::assembly::defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
        quartz::assembly::addMissingCalibPoints(&def);   // 20261111 ZJH 同新建方案框
        quartz::assembly::AsmTableChange chg;
        QString strErr;
        if (!quartz::assembly::createAssemblyStation(&sol, QStringLiteral("对位1"), def, &chg, &strErr)) { std::printf("FAIL createAssemblyStation %s\n", qPrintable(strErr)); ++g_nFails; return QString(); }
        strPos = quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions.value(0).strName);   // 20261111 ZJH 第一个位置的位置工位
        for (qv::StationDef& d : sol.stations) {
            if (d.strName != strPos) continue;   // 20261111 ZJH 只改位置工位
            qv::FlowNode src = mk(kSrc, QStringLiteral("ImageSource"));   // 20261111 ZJH 位置工位的流程换成：图像源（文件）→ 源 → 卡尺
            src.params.set(QStringLiteral("source"), QStringLiteral("file"));
            src.params.set(QStringLiteral("imageFile"), strImg);
            qv::FlowNode match = mk(kMatch, QStringLiteral("NccMatch"));
            match.params.set(QStringLiteral("perInstance"), true);
            match.params.set(QStringLiteral("n"), 3);
            qv::FlowNode meas = mk(kMeas, QStringLiteral("Caliper"));
            meas.params.set(QStringLiteral("maxValue"), 150.0);
            d.flow.nodes.clear();
            d.flow.edges.clear();
            d.flow.nodes << src << match << meas;
            d.flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kMeas};
        }
        return strPos;   // 20261111 ZJH 打开位置工位
    }), "assembly rig set up (position station)");
    if (pRig2->pEditor && pRig2->pEditor->currentStation() == strPos) {
        FlowEditController* pEd2 = pRig2->pEditor.get();
        auto* pStrip2 = qobject_cast<PreviewStrip*>(pEd2->previewWidget());
        auto* pRunner2 = pEd2->findChild<LocalFlowRunner*>();
        expect(pStrip2 && pRunner2, "alignment rig: preview strip and runner found");
        if (pStrip2 && pRunner2) {
            showStrip(pStrip2);
            pEd2->focusNode(strPos, kMeas);
            pump(100);
            expect(trialAndWait(pRig2, pRunner2), "place 3 (alignment position station): the trial run came back");
            QComboBox* pPick2 = pStrip2->instancePick();
            expect(pPick2 && !pPick2->isHidden() && pPick2->count() == 3 && pPick2->currentIndex() == 1, "place 3 (alignment position station): the drop-down shows, default #2", pPick2 ? QString::number(pPick2->count()) : QString());
            const int nBefore2 = static_cast<int>(pRig2->vecSeen.size());
            if (pPick2) {
                pPick2->setCurrentIndex(2);
                emit pPick2->activated(2);
            }
            expect(waitNextRun(pRunner2, nBefore2, &pRig2->vecSeen), "place 3: the run for the chosen instance came back");
            expect(pRig2->vecSeen.size() > static_cast<size_t>(nBefore2) && pRig2->vecSeen.back().nOnlyInstance == 2 && shownGray(pStrip2) == 3,
                   "place 3 (alignment position station): choosing #3 runs only #3 and shows its image", pRig2->vecSeen.empty() ? QString() : QString::number(pRig2->vecSeen.back().nOnlyInstance));
        }
    }
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261111 ZJH S4 评审修复 场景 instfix：同一区里两个量测工具（卡尺 / 卡尺2），覆盖评审列的竞态与状态问题——
//   I5 只留正看那一个的图；I1 忙时连选两次、后选的赢；I2 只跑第 k 个之后重选同工具不丢各个的结论；I3 只跑第 k 个的结果不当整组结论
//   （不发 trialFinished、检查项与 ± 基准仍是上一次整组的、来历记「部分」）；I4 写完限值（外部提交）排一次重算、开关关着不跑；
//   S1 翻调机图不清用户亲手选的；S9 换选中后正看的那个没图：自动补跑（开关关着不跑）；换工位（重载）下拉收起、状态清
// ============================================================================
int scenarioInstFix(const QString& strRoot) {
    auto* pRig = new InstRig();   // 20261111 ZJH 故意不释放
    const QString kMeas2 = QStringLiteral("卡尺2");   // 20261111 ZJH 区内第二个量测
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol, const QString& strImg) {
        qv::StationDef st;
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");
        qv::FlowNode src = mk(kSrc, QStringLiteral("ImageSource"));
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));
        src.params.set(QStringLiteral("imageFile"), strImg);
        qv::FlowNode match = mk(kMatch, QStringLiteral("NccMatch"));
        match.params.set(QStringLiteral("perInstance"), true);
        match.params.set(QStringLiteral("n"), 3);
        qv::FlowNode m1 = mk(kMeas, QStringLiteral("Caliper"));
        m1.params.set(QStringLiteral("maxValue"), 150.0);
        qv::FlowNode m2 = mk(kMeas2, QStringLiteral("Caliper"));
        m2.params.set(QStringLiteral("maxValue"), 150.0);
        st.flow.nodes << src << match << m1 << m2;
        st.flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kMeas} << qv::FlowEdge{kMatch, kMeas2};
        sol.stations.push_back(st);
        // 20261111 ZJH 同目录再放一张图：翻调机图要有「下一张」
        HalconCpp::HImage img2;
        img2.GenImageConst("byte", 640, 512);
        img2 = img2.ScaleImage(0.0, 60.0);
        img2.WriteImage("png", 0, (strRoot + QStringLiteral("/inst2.png")).toStdString().c_str());
        return QString::fromLatin1(kSt);
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    expect(pStrip && pRunner && pStrip->instancePick(), "strip, runner and drop-down found");
    if (!pStrip || !pRunner || !pStrip->instancePick()) return 1;
    QComboBox* pPick = pStrip->instancePick();
    std::vector<SeenReq>& vecSeen = pRig->vecSeen;
    AppSettings::setAutoRunOnChange(false);
    showStrip(pStrip);
    pEd->focusNode(QString::fromLatin1(kSt), kMeas);
    pump(100);
    expect(trialAndWait(pRig, pRunner), "the trial run came back");
    // ---- I5：只留正看那一个的图 ----
    expect(pEd->instanceViewedForTest() == 1 && pEd->instanceImageCountForTest() == 1, "I5: only the viewed instance's images are kept", QString::number(pEd->instanceImageCountForTest()));
    const QStringList lstLabels0 = texts(pPick);   // 20261111 ZJH 整组结果的选项（#2、#3 不合格）
    // ---- I1：忙时连选两次，后选的赢（补跑跑的是后选的，结果回来也看着它）----
    {
        QString strWhy;
        expect(pEd->setParamValue(kMeas, QStringLiteral("sleepMs"), 500, &strWhy), "I1: the tool is made slow", strWhy);
        const int nBefore = static_cast<int>(vecSeen.size());
        pPick->setCurrentIndex(2);
        emit pPick->activated(2);   // 20261111 ZJH 选第 3 个（在跑）
        pump(80);
        pPick->setCurrentIndex(0);
        emit pPick->activated(0);   // 20261111 ZJH 还没回来又选第 1 个（排成补跑）
        expect(until([&] { return static_cast<int>(vecSeen.size()) >= nBefore + 2 && !pRunner->busy(); }, 20000), "I1: both runs came back");
        pump(400);
        expect(static_cast<int>(vecSeen.size()) == nBefore + 2 && vecSeen[nBefore].nOnlyInstance == 2 && vecSeen[nBefore + 1].nOnlyInstance == 0, "I1: the second request is for the instance picked last (#1), not the earlier one",
               QStringLiteral("%1 %2 n=%3").arg(vecSeen.size() > static_cast<size_t>(nBefore + 1) ? vecSeen[nBefore + 1].nOnlyInstance : -9).arg(vecSeen.size() > static_cast<size_t>(nBefore) ? vecSeen[nBefore].nOnlyInstance : -9).arg(vecSeen.size() - nBefore));
        expect(pEd->instanceViewedForTest() == 0 && pPick->currentIndex() == 0, "I1: the user's last pick stays on screen when the earlier run comes back", QString::number(pPick->currentIndex()));
        expect(pEd->setParamValue(kMeas, QStringLiteral("sleepMs"), 0, &strWhy), "I1: the tool is fast again", strWhy);
    }
    // ---- I2 / I3：看 #3 只跑它：重选同工具不丢各个的结论；这一轮不当整组结论 ----
    {
        const QVector<quartz::abi::CheckItem> vecItems0 = pEd->trialCheckItems(QString::fromLatin1(kSt));   // 20261111 ZJH 只跑之前的整组检查项
        QSignalSpy spyTrial(pEd, &FlowEditController::trialFinished);   // 20261111 ZJH 只跑一个不该发「试跑完了」
        const int nBefore = static_cast<int>(vecSeen.size());
        pPick->setCurrentIndex(2);
        emit pPick->activated(2);
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "I2: the run for #3 came back");
        expect(vecSeen.back().nOnlyInstance == 2 && pPick->currentIndex() == 2, "I2: viewing #3");
        // I3：这一轮只跑了一个——不流进整组的结论
        const QVector<quartz::abi::CheckItem> vecItems1 = pEd->trialCheckItems(QString::fromLatin1(kSt));
        expect(spyTrial.count() == 0, "I3: a single-instance run does not announce a finished trial", QString::number(spyTrial.count()));
        expect(!vecItems0.isEmpty() && vecItems1.size() == vecItems0.size() && std::abs(vecItems1.first().dValue - vecItems0.first().dValue) < 1e-9,
               "I3: the station's latest check items are still the whole last run's (same count, same values)", QStringLiteral("%1 vs %2").arg(vecItems1.size()).arg(vecItems0.size()));
        // 20261111 ZJH 总表行的 ± 基准 / 个数照旧（只跑一个的结果没流进来：不会退化成「1 个值」）
        const qv::StationDef* pDef = pRig->sol.station(QString::fromLatin1(kSt));
        const QVector<LimitSheetRow> vecRows0 = buildLimitSheet(pDef->flow, pRig->registry, vecItems0, {}, {});
        const QVector<LimitSheetRow> vecRows1 = buildLimitSheet(pDef->flow, pRig->registry, vecItems1, {}, {});
        bool bSame = vecRows0.size() == vecRows1.size();
        for (int i = 0; bSame && i < vecRows0.size(); ++i) bSame = vecRows0[i].nTolCount == vecRows1[i].nTolCount && (vecRows0[i].dTolBase == vecRows1[i].dTolBase || (std::isnan(vecRows0[i].dTolBase) && std::isnan(vecRows1[i].dTolBase)));
        expect(bSame, "I3: the sheet rows' tolerance base and its count are unchanged by the single-instance run");
        // I2：重选同一个工具——各个的结论（「· NG」标记）与正看的那一个都留着，也不再跑
        const int nReq = static_cast<int>(vecSeen.size());
        pEd->focusNode(QString::fromLatin1(kSt), kMeas);
        pump(250);
        expect(texts(pPick) == lstLabels0 || texts(pPick).value(2) == QStringLiteral("看 #3 · NG"), "I2: re-selecting the same tool keeps the options", texts(pPick).join(QStringLiteral("|")));
        expect(texts(pPick).value(1) == QStringLiteral("看 #2 · NG") && pPick->currentIndex() == 2 && static_cast<int>(vecSeen.size()) == nReq, "I2: the other instances keep their NG marks, still #3, no extra run",
               texts(pPick).join(QStringLiteral("|")) + QStringLiteral(" n=") + QString::number(vecSeen.size() - nReq));
    }
    // ---- I4：写完限值（外部提交）：开关开着排一次重算、关着不跑 ----
    {
        QString strErr;
        QStringList lstFixes;
        const int nBefore = static_cast<int>(vecSeen.size());
        expect(pRig->sol.setParam(QString::fromLatin1(kSt), kMeas, QStringLiteral("maxValue"), 250.0, pRig->registry, &strErr, &lstFixes), "I4: the limit is written into the solution", strErr);
        pEd->onExternalParamCommitted(QString::fromLatin1(kSt), kMeas, QStringLiteral("maxValue"));   // 20261111 ZJH 与总表写完限值后宿主转出来的同一个槽
        pump(900);
        expect(static_cast<int>(vecSeen.size()) == nBefore, "I4: with the improve-on-change switch off nothing is rerun", QString::number(vecSeen.size() - nBefore));
        AppSettings::setAutoRunOnChange(true);
        pump(100);
        expect(pRig->sol.setParam(QString::fromLatin1(kSt), kMeas, QStringLiteral("maxValue"), 260.0, pRig->registry, &strErr, &lstFixes), "I4: the limit is written again", strErr);
        pEd->onExternalParamCommitted(QString::fromLatin1(kSt), kMeas, QStringLiteral("maxValue"));
        expect(waitNextRun(pRunner, nBefore, &vecSeen), "I4: with the switch on a rerun is queued after the limit is written");
        expect(static_cast<int>(vecSeen.size()) > nBefore && vecSeen.back().strOnly == kMeas && vecSeen.back().nOnlyInstance == 2, "I4: it reruns that tool, only the viewed instance",
               vecSeen.empty() ? QString() : QStringLiteral("%1 %2").arg(vecSeen.back().strOnly).arg(vecSeen.back().nOnlyInstance));
        AppSettings::setAutoRunOnChange(false);
    }
    // ---- S1：翻调机图不清用户亲手选的那一个（先选 #1：与缺省 #3——此刻只有第 3 个不合格——不同，才分得出「留着」还是「退回缺省」）----
    {
        {
            const int nPick = static_cast<int>(vecSeen.size());
            pPick->setCurrentIndex(0);
            emit pPick->activated(0);
            expect(waitNextRun(pRunner, nPick, &vecSeen) && pEd->instanceViewedForTest() == 0, "S1: picked #1 first");
        }
        const int nBefore = static_cast<int>(vecSeen.size());
        QString strWhy;
        AppSettings::setAutoRunOnChange(true);   // 20261111 ZJH 换图后整条跑要靠它
        expect(pEd->stepSetupImage(1, &strWhy), "S1: the setup image is flipped", strWhy);
        expect(until([&] { return static_cast<int>(vecSeen.size()) > nBefore && !pRunner->busy(); }, 20000), "S1: the rerun on the new image came back");
        pump(400);
        AppSettings::setAutoRunOnChange(false);
        expect(pEd->instanceViewedForTest() == 0 && pPick->currentIndex() == 0 && !pPick->isHidden(), "S1: flipping the setup image keeps the user's pick (#1, not the default #3)", QString::number(pEd->instanceViewedForTest()));
    }
    // ---- S9：换选中到同区的另一个工具、它的默认那一个没有图：开关开着自动只跑它补上，关着不跑 ----
    {
        // 20261111 ZJH 此刻只有「卡尺」正看的 #3 有图；卡尺2 的缺省是第一个不合格的（#2）：没图
        const int nBefore = static_cast<int>(vecSeen.size());
        pEd->focusNode(QString::fromLatin1(kSt), kMeas2);
        pump(900);
        expect(static_cast<int>(vecSeen.size()) == nBefore, "S9: with the switch off nothing is rerun to fill the missing image", QString::number(vecSeen.size() - nBefore));
        pEd->focusNode(QString::fromLatin1(kSt), kMeas);
        pump(150);
        AppSettings::setAutoRunOnChange(true);
        pump(100);
        pEd->focusNode(QString::fromLatin1(kSt), kMeas2);
        expect(until([&] { return static_cast<int>(vecSeen.size()) > nBefore && !pRunner->busy(); }, 20000), "S9: with the switch on the missing image is filled by a quiet run");
        pump(300);
        expect(static_cast<int>(vecSeen.size()) > nBefore && vecSeen.back().strOnly == kMeas2 && vecSeen.back().nOnlyInstance == pEd->instanceViewedForTest(), "S9: it is a single run of that tool for the viewed instance",
               vecSeen.empty() ? QString() : QStringLiteral("%1 %2").arg(vecSeen.back().strOnly).arg(vecSeen.back().nOnlyInstance));
        expect(pEd->instanceImageCountForTest() == 1 && grayOf(pEd->lastResultImageForTest(QStringLiteral("卡尺2.img"))) == pEd->instanceViewedForTest() + 1, "S9: and its image is now there", QString::number(pEd->instanceImageCountForTest()));
        AppSettings::setAutoRunOnChange(false);
    }
    // ---- 换工位（重载）：下拉收起、状态清 ----
    {
        pEd->openStation(QString::fromLatin1(kSt));
        pump(400);
        expect(pPick->isHidden() && pEd->instanceViewedForTest() == -1 && pEd->instanceImageCountForTest() == 0, "station switch: the drop-down is hidden and the state is cleared",
               QStringLiteral("%1 %2 %3").arg(pPick->isHidden()).arg(pEd->instanceViewedForTest()).arg(pEd->instanceImageCountForTest()));
    }
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261111 ZJH S4 评审修复 场景 instcavity：固定穴位模式（3 个穴、第 1 穴空）——选项写「看 k 号穴」、空穴标「· 空」、缺省不落在空穴上
// ============================================================================
int scenarioInstCavity(const QString& strRoot) {
    auto* pRig = new InstRig();
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol, const QString& strImg) {
        qv::StationDef st;
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");
        qv::FlowNode src = mk(kSrc, QStringLiteral("ImageSource"));
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));
        src.params.set(QStringLiteral("imageFile"), strImg);
        qv::FlowNode match = mk(kMatch, QStringLiteral("NccMatch"));
        match.params.set(QStringLiteral("perInstance"), true);
        match.params.set(QStringLiteral("cavities"), 3);     // 20261111 ZJH 固定穴位模式：3 个穴
        match.params.set(QStringLiteral("emptyMask"), 1);    // 20261111 ZJH 第 1 穴空
        qv::FlowNode meas = mk(kMeas, QStringLiteral("Caliper"));
        meas.params.set(QStringLiteral("maxValue"), 250.0);  // 20261111 ZJH 第 2 穴 201 合格、第 3 穴 301 不合格
        st.flow.nodes << src << match << meas;
        st.flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kMeas};
        sol.stations.push_back(st);
        return QString::fromLatin1(kSt);
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    if (!pStrip || !pRunner) return 1;
    QComboBox* pPick = pStrip->instancePick();
    AppSettings::setAutoRunOnChange(false);
    showStrip(pStrip);
    pEd->focusNode(QString::fromLatin1(kSt), kMeas);
    pump(100);
    expect(trialAndWait(pRig, pRunner), "the trial run came back");
    expect(texts(pPick) == QStringList({QStringLiteral("看 1 号穴 · 空"), QStringLiteral("看 2 号穴"), QStringLiteral("看 3 号穴 · NG")}), "cavity mode: labels say 'view k cavity', the empty one is marked, the failing one is NG",
           texts(pPick).join(QStringLiteral("|")));
    expect(pPick->currentIndex() == 2, "cavity mode: the default is the first failing cavity", QString::number(pPick->currentIndex()));
    // 20261111 ZJH 都合格：缺省落在第一个有料的穴（#2），不落在空穴 #1
    QString strWhy;
    expect(pEd->setParamValue(kMeas, QStringLiteral("maxValue"), 1000.0, &strWhy), "the limit is relaxed", strWhy);
    pEd->focusNode(QString::fromLatin1(kSt), kMatch);
    pump(100);
    expect(trialAndWait(pRig, pRunner), "the second trial run came back");
    pEd->focusNode(QString::fromLatin1(kSt), kMeas);
    pump(200);
    expect(pPick->currentIndex() == 1 && texts(pPick).value(0).endsWith(QStringLiteral("· 空")), "cavity mode: all pass: the default is the first filled cavity, not the empty one", QString::number(pPick->currentIndex()));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 instgone：区内工具改名 / 删除之后，「看第几个」不悬空
// ============================================================================
int scenarioInstGone(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new InstRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    if (!pStrip || !pRunner || !pStrip->instancePick()) return 1;
    QComboBox* pPick = pStrip->instancePick();   // 20261111 ZJH 「看第几个」
    AppSettings::setAutoRunOnChange(false);      // 20261111 ZJH 关「改了就跑」：下面各步自己点
    showStrip(pStrip);
    pEd->focusNode(QString::fromLatin1(kSt), kMeas);
    pump(100);
    expect(trialAndWait(pRig, pRunner), "the trial run came back");
    expect(!pPick->isHidden() && pPick->count() == 3 && pEd->instanceViewedForTest() >= 0, "before: the drop-down shows 3 entries and a viewed one", QString::number(pPick->count()));   // 20261111 ZJH 前置状态
    // ---- a. 改名：区内工具 卡尺 → 卡尺新（与 F2 / 右键「重命名」同一条路）----
    const QString strNew = QStringLiteral("卡尺新");
    auto* pCanvas = qobject_cast<FlowCanvas*>(pEd->canvasWidget());   // 20261111 ZJH 画布
    expect(pCanvas != nullptr, "canvas found");
    QTimer::singleShot(300, [strNew] {   // 20261111 ZJH 改名弹框开着时填新名、点确定
        if (auto* pInput = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) { pInput->setTextValue(strNew); pInput->accept(); }
    });
    if (pCanvas) pCanvas->renameNodeInteractive(kMeas);
    pump(300);
    expect(pRig->sol.station(QString::fromLatin1(kSt))->flow.node(strNew) != nullptr || pEd->draftModel().flow().node(strNew) != nullptr, "a: the node was renamed");
    pEd->focusNode(QString::fromLatin1(kSt), strNew);
    pump(200);
    // 20261111 ZJH 改名后下拉跟着节点走（结果键随名字迁移） → 下拉收起（不指着旧名里的实例、也不崩）；再试跑一轮后在新名下露出
    expect(!pPick->isHidden() && pPick->count() == 3, "a: after the rename the drop-down follows the node: still 3 entries (the result keys moved with the name)", QString::number(pPick->count()));
    expect(trialAndWait(pRig, pRunner), "a: the trial run after the rename came back");
    pEd->focusNode(QString::fromLatin1(kSt), strNew);
    pump(200);
    expect(!pPick->isHidden() && pPick->count() == 3, "a: after a run under the new name the drop-down shows again with 3 entries", QString::number(pPick->count()));
    // ---- b. 删除：把区内工具删掉；下拉收起、不再记着正看哪一个 ----
    QString strWhy;
    expect(pEd->deleteNodes({strNew}, &strWhy), "b: delete the tool", strWhy);
    pump(250);
    expect(pPick->isHidden(), "b: after the delete the drop-down is hidden");
    expect(pEd->instanceViewedForTest() < 0 || pEd->instanceSourceForTest().isEmpty(), "b: nothing is remembered as the viewed instance of a node that is gone",
           QStringLiteral("viewed=%1 source=%2").arg(pEd->instanceViewedForTest()).arg(pEd->instanceSourceForTest()));
    // ---- c. 删完再试跑一轮：不崩；源仍是逐个检测的源，但没有区内工具了 → 下拉不露 ----
    pEd->focusNode(QString::fromLatin1(kSt), kMatch);
    pump(100);
    expect(trialAndWait(pRig, pRunner), "c: the trial run after the delete came back");
    expect(pPick->isHidden(), "c: the source itself is outside the region and the region has no tool left: the drop-down stays hidden");
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 失败数交回
}

// ============================================================================
// 20261112 ZJH 走查修复二 项 1 场景 trialmerge：整组试跑 3 个检查项之后只跑一个节点（右键「只运行本节点」 / 写限值触发的自动重跑同一条路），
// 工位的最近试跑检查项仍是整组的 3 项：被重跑那个用新值，其余沿用整组那一次；删掉一个节点后它的那一项消失；别的工位不串
// ============================================================================
int scenarioTrialMerge(const QString& strRoot) {
    g_nFails = 0;   // 20261112 ZJH 本场景失败数清零
    auto* pRig = new InstRig();   // 20261112 ZJH 故意不释放
    const QString kMeasB = QStringLiteral("卡尺2");   // 20261112 ZJH 第二个量测
    const QString kMeasC = QStringLiteral("卡尺3");   // 20261112 ZJH 第三个量测
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol, const QString& strImg) {   // 20261112 ZJH 图像源 → 源 → 三个并列量测
        qv::StationDef st;   // 20261112 ZJH 工位
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");
        qv::FlowNode src = mk(kSrc, QStringLiteral("ImageSource"));
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));
        src.params.set(QStringLiteral("imageFile"), strImg);
        qv::FlowNode match = mk(kMatch, QStringLiteral("NccMatch"));   // 20261112 ZJH 非逐个检测：只给量测一个基准
        match.params.set(QStringLiteral("n"), 1);
        st.flow.nodes << src << match << mk(kMeas, QStringLiteral("Caliper")) << mk(kMeasB, QStringLiteral("Caliper")) << mk(kMeasC, QStringLiteral("Caliper"));
        st.flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kMeas} << qv::FlowEdge{kMatch, kMeasB} << qv::FlowEdge{kMatch, kMeasC};
        sol.stations.push_back(st);
        return QString::fromLatin1(kSt);
    }), "trialmerge: rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    if (!pStrip || !pRunner) return 1;
    AppSettings::setAutoRunOnChange(false);   // 20261112 ZJH 关「改了就跑」：下面各步自己点
    showStrip(pStrip);
    const QString strSt = QString::fromLatin1(kSt);   // 20261112 ZJH 工位名
    // 20261112 ZJH 取某节点那一项的上限（找不到 NaN）
    const auto fnMaxOf = [&](const QString& strNode) {
        for (const quartz::abi::CheckItem& ci : pEd->trialCheckItems(strSt)) if (ci.strNode == strNode) return ci.dMax;
        return std::numeric_limits<double>::quiet_NaN();
    };
    QString strRanOnlyOld = QStringLiteral("<none>");   // 20261112 ZJH 评审 I6：最近一轮结果里实际单跑了哪个节点（按结果判，不按请求）
    QObject::connect(pRunner, &LocalFlowRunner::finished, pRunner, [&strRanOnlyOld](const LocalRunResult& r) { strRanOnlyOld = r.strRanOnly; });
    expect(trialAndWait(pRig, pRunner), "trialmerge: the whole trial came back");
    expect(pEd->trialCheckItems(strSt).size() == 3, "trialmerge: the whole trial gives 3 check items", QString::number(pEd->trialCheckItems(strSt).size()));
    // ---- 只跑卡尺（先改它的上限，好认新值）：仍是 3 项，卡尺是新值，另两项沿用 ----
    QString strWhy;
    expect(pEd->setParamValue(kMeas, QStringLiteral("maxValue"), 55.0, &strWhy), "trialmerge: the caliper limit is written", strWhy);
    const int nBefore = static_cast<int>(pRig->vecSeen.size());
    QMetaObject::invokeMethod(pEd, "onRunOnlyNode", Qt::DirectConnection, Q_ARG(QString, kMeas));   // 20261112 ZJH 右键「只运行本节点」同一个槽
    expect(waitNextRun(pRunner, nBefore, &pRig->vecSeen), "trialmerge: the run-only run came back");
    expect(strRanOnlyOld == kMeas, "trialmerge: the result says it was really a single-node run (strRanOnly)", strRanOnlyOld);   // 20261112 ZJH 评审 I6：按结果判
    expect(pEd->trialCheckItems(strSt).size() == 3, "trialmerge: after a single-node run the station still has all 3 check items", QString::number(pEd->trialCheckItems(strSt).size()));
    expect(fnMaxOf(kMeas) == 55.0, "trialmerge: the re-run node's item has the new limit", QString::number(fnMaxOf(kMeas)));
    expect(fnMaxOf(kMeasB) == 1e9 && fnMaxOf(kMeasC) == 1e9, "trialmerge: the other nodes' items are kept from the whole trial");
    // ---- 再只跑一次另一个：还是 3 项 ----
    expect(pEd->setParamValue(kMeasB, QStringLiteral("maxValue"), 66.0, &strWhy), "trialmerge: the second limit is written", strWhy);
    const int nBefore2 = static_cast<int>(pRig->vecSeen.size());
    QMetaObject::invokeMethod(pEd, "onRunOnlyNode", Qt::DirectConnection, Q_ARG(QString, kMeasB));
    expect(waitNextRun(pRunner, nBefore2, &pRig->vecSeen), "trialmerge: the second run-only run came back");
    expect(pEd->trialCheckItems(strSt).size() == 3 && fnMaxOf(kMeasB) == 66.0 && fnMaxOf(kMeas) == 55.0, "trialmerge: two single-node runs in a row keep 3 items and both new limits");
    // ---- 别的工位不串（问的不是编辑器此刻的工位：没有）；换工位 / 重载作废上一份见 trialstale 场景 e ----
    expect(pEd->trialCheckItems(QStringLiteral("别的工位")).isEmpty(), "trialmerge: another station gets no items");
    // ---- 删掉一个节点：它的项消失 ----
    expect(pEd->deleteNodes({kMeasC}, &strWhy), "trialmerge: delete a tool", strWhy);
    pump(250);
    expect(pEd->trialCheckItems(strSt).size() == 2 && std::isnan(fnMaxOf(kMeasC)), "trialmerge: the deleted node's item is gone", QString::number(pEd->trialCheckItems(strSt).size()));
    // ---- 整组再跑：仍是整组（2 项）；不留旧行 ----
    expect(trialAndWait(pRig, pRunner), "trialmerge: the whole trial after the delete came back");
    expect(pEd->trialCheckItems(strSt).size() == 2, "trialmerge: a whole trial replaces everything (2 items)", QString::number(pEd->trialCheckItems(strSt).size()));
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 失败数交回
}

// ============================================================================
// 20261112 ZJH 走查修复二评审修复 场景 trialstale（评审 B1 / I1 / I2 / 建议 1 / 2 / 5）：整组试跑 4 个检查项（卡尺 → 卡尺下游；卡尺2、卡尺3 并列）之后
//   a 只跑卡尺：卡尺是新值、下游那一项（沿用的旧值，但上游改过）变缺值（NaN、不合格）、并列的两项仍是整组那次的真值；总表不缩
//   b 运行到此（不是整条跑）：行数不变；没跑到的下游缺值
//   c 单跑的节点这次没量出值（不出检查项）：它的行留着、缺值，下游也缺值
//   d 名字复用（卡尺 → 卡尺新，再把卡尺2 改叫卡尺）：新「卡尺」不带旧「卡尺」的值
//   e 换工位 / 重载之后同工位单跑不合并上一份
//   并按结果里实际跑了哪个节点（strRanOnly）判，不按请求
// ============================================================================
int scenarioTrialStale(const QString& strRoot) {
    g_nFails = 0;   // 20261112 ZJH 本场景失败数清零
    auto* pRig = new InstRig();   // 20261112 ZJH 故意不释放
    const QString kMeasB = QStringLiteral("卡尺2");      // 20261112 ZJH 并列的第二个量测
    const QString kMeasC = QStringLiteral("卡尺3");      // 20261112 ZJH 并列的第三个量测
    const QString kDown = QStringLiteral("卡尺下游");    // 20261112 ZJH 卡尺的下游量测（看卡尺发的基准）
    expect(pRig->setUp(strRoot, [&](qv::Solution& sol, const QString& strImg) {
        qv::StationDef st;   // 20261112 ZJH 工位
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");
        qv::FlowNode src = mk(kSrc, QStringLiteral("ImageSource"));
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));
        src.params.set(QStringLiteral("imageFile"), strImg);
        qv::FlowNode match = mk(kMatch, QStringLiteral("NccMatch"));
        match.params.set(QStringLiteral("n"), 1);
        qv::FlowNode m1 = mk(kMeas, QStringLiteral("Caliper"));
        m1.params.set(QStringLiteral("emitBase"), true);   // 20261112 ZJH 卡尺发基准：下游量测看到的基准随它变（值 = 基准行 + 1）
        qv::FlowNode m2 = mk(kMeasB, QStringLiteral("Caliper"));
        m2.params.set(QStringLiteral("maxValue"), 66.0);   // 20261112 ZJH 与卡尺的参数不同：名字复用那一步靠它认出新旧
        st.flow.nodes << src << match << m1 << mk(kDown, QStringLiteral("Caliper")) << m2 << mk(kMeasC, QStringLiteral("Caliper"));
        st.flow.edges << qv::FlowEdge{kSrc, kMatch} << qv::FlowEdge{kMatch, kMeas} << qv::FlowEdge{kMeas, kDown} << qv::FlowEdge{kMatch, kMeasB} << qv::FlowEdge{kMatch, kMeasC};
        sol.stations.push_back(st);
        return QString::fromLatin1(kSt);
    }), "trialstale: rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    if (!pStrip || !pRunner) return 1;
    AppSettings::setAutoRunOnChange(false);   // 20261112 ZJH 关「改了就跑」：下面各步自己点
    showStrip(pStrip);
    const QString strSt = QString::fromLatin1(kSt);   // 20261112 ZJH 工位名
    QString strRanOnly = QStringLiteral("<none>");   // 20261112 ZJH 最近一轮结果里实际单跑了哪个节点（空 = 不是单跑）
    QObject::connect(pRunner, &LocalFlowRunner::finished, pRunner, [&strRanOnly](const LocalRunResult& r) { strRanOnly = r.strRanOnly; });   // 20261112 ZJH 按结果判，不按请求
    // 20261112 ZJH 取某节点那一项（找不到交空项：dValue 记 -12345 作标记）
    const auto fnItemOf = [&](const QString& strNode) {
        for (const quartz::abi::CheckItem& ci : pEd->trialCheckItems(strSt)) if (ci.strNode == strNode) return ci;
        quartz::abi::CheckItem none; none.dValue = -12345.0; return none;
    };
    const auto fnIsMissing = [&](const QString& strNode) { const auto ci = fnItemOf(strNode); return std::isnan(ci.dValue) && !ci.bOk; };   // 20261112 ZJH 这一项是缺值（NaN、不合格）
    const auto fnIsReal = [&](const QString& strNode) { const auto ci = fnItemOf(strNode); return std::isfinite(ci.dValue) && ci.dValue != -12345.0; };   // 20261112 ZJH 这一项是真值
    const auto fnRunOnly = [&](const QString& strNode) {   // 20261112 ZJH 右键「只运行本节点」并等回来
        const int nB = static_cast<int>(pRig->vecSeen.size());
        QMetaObject::invokeMethod(pEd, "onRunOnlyNode", Qt::DirectConnection, Q_ARG(QString, strNode));
        return waitNextRun(pRunner, nB, &pRig->vecSeen);
    };
    expect(trialAndWait(pRig, pRunner), "trialstale: the whole trial came back");
    expect(pEd->trialCheckItems(strSt).size() == 4 && fnIsReal(kMeas) && fnIsReal(kDown) && fnIsReal(kMeasB) && fnIsReal(kMeasC), "trialstale: whole trial: 4 real items", QString::number(pEd->trialCheckItems(strSt).size()));
    const double dDownBefore = fnItemOf(kDown).dValue;   // 20261112 ZJH 整组那次下游的值
    // ---- a. 改卡尺的参数（上下限）后只跑卡尺 ----
    QString strWhy;
    expect(pEd->setParamValue(kMeas, QStringLiteral("maxValue"), 55.0, &strWhy), "trialstale: caliper limit written", strWhy);
    expect(fnRunOnly(kMeas), "trialstale: run-only came back");
    expect(strRanOnly == kMeas, "trialstale: the RESULT says only the caliper ran", strRanOnly);
    expect(pEd->trialCheckItems(strSt).size() == 4, "trialstale a: still 4 rows", QString::number(pEd->trialCheckItems(strSt).size()));
    expect(fnItemOf(kMeas).dMax == 55.0 && fnIsReal(kMeas), "trialstale a: the re-run node has the new real value and limit");
    expect(fnIsMissing(kDown), "trialstale a: the downstream node's old value is turned into a missing value (upstream changed)", QString::number(fnItemOf(kDown).dValue) + QStringLiteral(" (before ") + QString::number(dDownBefore) + QLatin1Char(')'));
    expect(fnIsReal(kMeasB) && fnIsReal(kMeasC), "trialstale a: the parallel nodes keep the whole trial's real values");
    // 20261112 复审建议 4：缺值不是不合格——下游节点工作区里的读数没被标红（FlowEditController 标红只认真值判 NG 的项）
    pEd->focusNode(strSt, kDown);
    pump(300);
    bool bRedReadout = false, bSawReadout = false;   // 20261112 ZJH 读数里有没有被标红的 / 有没有读数
    if (auto* pWsM = pEd->workspaceForTest()) for (const WsResultTab& r : pWsM->model().vecResults) { bSawReadout = true; bRedReadout = bRedReadout || r.bNg; }
    expect(bSawReadout && !bRedReadout, "trialstale a: the downstream node's readout is not painted red for a missing value", QStringLiteral("saw=%1 red=%2").arg(bSawReadout).arg(bRedReadout));
    expect(pEd->trialNoValueNodes(strSt).contains(kDown) && !pEd->trialNoValueNodes(strSt).contains(kMeas) && pEd->trialNoValueNodes(strSt).size() == 1, "trialstale a: the missing-value set names exactly the downstream node", QString::number(pEd->trialNoValueNodes(strSt).size()));
    // ---- b. 运行到此：行数不变，没跑到的下游缺值 ----
    expect(fnRunOnly(kDown), "trialstale: run only the downstream node to make it real again");
    expect(fnIsReal(kDown), "trialstale: a single run of the downstream node makes its item real", QString::number(fnItemOf(kDown).dValue));
    const int nBeforeTo = static_cast<int>(pRig->vecSeen.size());
    QMetaObject::invokeMethod(pEd, "onRunToNode", Qt::DirectConnection, Q_ARG(QString, kMeas));   // 20261112 ZJH 右键「运行到此」
    expect(waitNextRun(pRunner, nBeforeTo, &pRig->vecSeen), "trialstale: run-to-here came back");
    expect(strRanOnly.isEmpty() && pRig->vecSeen.back().strStopAfter == kMeas, "trialstale b: it was a run-to-here, not a single run", strRanOnly + QStringLiteral("|") + pRig->vecSeen.back().strStopAfter);
    expect(pEd->trialCheckItems(strSt).size() == 4, "trialstale b: run-to-here does not shrink the table", QString::number(pEd->trialCheckItems(strSt).size()));
    expect(fnIsReal(kMeas) && fnIsMissing(kDown), "trialstale b: the node that was run is real, the one beyond the stop is missing");
    // ---- c. 单跑的节点这次没量出值：行留着 ----
    expect(trialAndWait(pRig, pRunner), "trialstale: the whole trial again");
    expect(pEd->trialNoValueNodes(strSt).isEmpty(), "trialstale: a whole trial leaves no missing-value node");
    expect(pEd->setParamValue(kMeas, QStringLiteral("failTx"), 100.0, &strWhy), "trialstale: make the caliper fail", strWhy);
    expect(fnRunOnly(kMeas), "trialstale: run-only of the failing caliper came back");
    expect(pEd->trialCheckItems(strSt).size() == 4 && fnIsMissing(kMeas) && fnIsMissing(kDown), "trialstale c: a single-run node that gives no item keeps its row as a missing value (and so does the downstream)",
           QStringLiteral("n=%1 cal=%2 down=%3 ran=%4").arg(pEd->trialCheckItems(strSt).size()).arg(fnItemOf(kMeas).dValue).arg(fnItemOf(kDown).dValue).arg(strRanOnly));
    expect(pEd->setParamValue(kMeas, QStringLiteral("failTx"), -1.0, &strWhy), "trialstale: caliper fixed again", strWhy);
    // ---- f. 复审 N2：单跑一个结果 NotFound 的节点（跑成了、判 NG）：它写的检查项是真项，不是缺值 ----
    expect(trialAndWait(pRig, pRunner), "trialstale: the whole trial before the NotFound step");
    expect(pEd->setParamValue(kMeasB, QStringLiteral("notFound"), true, &strWhy) && pEd->setParamValue(kMeasB, QStringLiteral("maxValue"), 5.0, &strWhy), "trialstale: make the second caliper report NotFound with an NG value", strWhy);
    expect(fnRunOnly(kMeasB), "trialstale: run-only of the NotFound node came back");
    expect(fnIsReal(kMeasB) && !fnItemOf(kMeasB).bOk, "trialstale f: a single-run NotFound node keeps its real NG item (not a missing value)", QString::number(fnItemOf(kMeasB).dValue));
    expect(pEd->setParamValue(kMeasB, QStringLiteral("notFound"), false, &strWhy) && pEd->setParamValue(kMeasB, QStringLiteral("maxValue"), 66.0, &strWhy), "trialstale: the second caliper is back to normal", strWhy);
    // ---- d. 名字复用：卡尺 → 卡尺新；卡尺2 → 卡尺 ----
    expect(trialAndWait(pRig, pRunner), "trialstale: the whole trial before the renames");
    auto* pCanvas = qobject_cast<FlowCanvas*>(pEd->canvasWidget());
    expect(pCanvas != nullptr, "trialstale: canvas found");
    const auto fnRename = [&](const QString& strFrom, const QString& strTo) {
        QTimer::singleShot(300, [strTo] { if (auto* pInput = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) { pInput->setTextValue(strTo); pInput->accept(); } });
        if (pCanvas) pCanvas->renameNodeInteractive(strFrom);
        pump(300);
    };
    fnRename(kMeas, QStringLiteral("卡尺新"));
    fnRename(kMeasB, kMeas);   // 20261112 ZJH 原来的卡尺2 改叫「卡尺」（它的上限是 66，原卡尺是 1e9：值 / 上限对不上就是串了）
    // 20261112 ZJH 改名后（还没重跑）项要跟着节点走：表里按方案名认，方案里的「卡尺」现在叫「卡尺新」、方案里的「卡尺2」现在叫「卡尺」——
    // 方案名「卡尺」的项还是原卡尺的（上限 55），方案名「卡尺2」的项还是原卡尺2的（上限 66），不能因为草稿名复用而串
    expect(fnItemOf(QStringLiteral("卡尺新")).dMax == 55.0 && fnItemOf(kMeas).dMax == 66.0 && fnItemOf(kMeasB).dValue == -12345.0, "trialstale d: after the name reuse each item follows the node it was measured by (卡尺新 = old caliper, limit 55; 卡尺 = old 卡尺2, limit 66)",
           [&] { QStringList l; for (const auto& ci : pEd->trialCheckItems(strSt)) l << ci.strNode + QLatin1Char('=') + QString::number(ci.dMax); return l.join(QLatin1Char(',')); }());
    // ---- e. 重载（换工位的效果）之后同工位单跑不合并上一份 ----
    pEd->openStation(strSt);   // 20261112 ZJH 同工位、草稿干净：重载（loadStation 清掉上一份试跑）
    pump(200);
    expect(pEd->trialCheckItems(strSt).isEmpty(), "trialstale e: reloading the station clears the previous trial's items");
    expect(fnRunOnly(kMeasC), "trialstale: run-only after the reload");
    // 20261112 ZJH 重载后执行器重建，单跑会退化成「运行到此」（带上并行支路），所以不断言个数；断言上一份的东西没被并回来：下游那一项没跑过也就不该在
    expect(fnItemOf(kDown).dValue == -12345.0 && fnIsReal(kMeasC), "trialstale e: a run right after the reload does not bring back the previous trial's items (the downstream node was not run)", QString::number(pEd->trialCheckItems(strSt).size()));
    // ---- h. 复审 N4：整条跑 → 删「卡尺3」→ 新拖同名节点：运行之前总表里它没有旧值（不「复活」）----
    expect(trialAndWait(pRig, pRunner), "trialstale: the whole trial before the delete / re-add step");
    expect(fnIsReal(kMeasC), "trialstale h: fixture: the node has a real item before it is deleted");
    expect(pEd->deleteNodes({kMeasC}, &strWhy), "trialstale h: delete the node", strWhy);
    pump(250);
    auto* pCanvasH = qobject_cast<FlowCanvas*>(pEd->canvasWidget());
    const QString strReAdded = pCanvasH ? pCanvasH->addNodeAt(QStringLiteral("Caliper"), kMeasC, QPointF(0.0, 0.0), false) : QString();   // 20261112 ZJH 新拖一个卡尺，名字被去重逻辑给成原名（旧的已删）
    expect(strReAdded == kMeasC, "trialstale h: the re-added node got the old name", strReAdded);
    expect(fnItemOf(kMeasC).dValue == -12345.0, "trialstale h: the re-added same-name node does not inherit the deleted node's item before any run", QString::number(fnItemOf(kMeasC).dValue));
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 失败数交回
}

// ============================================================================
// 20261112 ZJH 走查修复二复审 N1 场景 trialnoinst：逐个检测的源整组试跑找到 3 个、区内卡尺 3 个值；之后源一个都找不到（n = 0）再整条跑——
// 卡尺这一轮是 Skipped(NoInstance)「没有可测」，工位最近一次里它不能还是上一轮的 3 个旧真值
// ============================================================================
int scenarioTrialNoInst(const QString& strRoot) {
    g_nFails = 0;   // 20261112 ZJH 本场景失败数清零
    auto* pRig = new InstRig();   // 20261112 ZJH 故意不释放
    expect(pRig->setUp(strRoot), "trialnoinst: rig set up (图像源 → 源（逐个检测，3 个）→ 卡尺)");
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    if (!pStrip || !pRunner) return 1;
    AppSettings::setAutoRunOnChange(false);
    showStrip(pStrip);
    const QString strSt = QString::fromLatin1(kSt);   // 20261112 ZJH 工位名
    // 20261112 ZJH 卡尺这一项里有几个是真值（有限值）
    const auto fnRealCount = [&] { int n = 0; for (const quartz::abi::CheckItem& ci : pEd->trialCheckItems(strSt)) if (ci.strNode == kMeas && std::isfinite(ci.dValue)) ++n; return n; };
    expect(trialAndWait(pRig, pRunner), "trialnoinst: the whole trial came back");
    expect(fnRealCount() == 3, "trialnoinst: fixture: the caliper has 3 real values after the first trial", QString::number(fnRealCount()));
    QString strWhy;
    expect(pEd->setParamValue(kMatch, QStringLiteral("n"), 0, &strWhy), "trialnoinst: the source finds nothing now", strWhy);
    expect(trialAndWait(pRig, pRunner), "trialnoinst: the whole trial after the source finds nothing came back");
    expect(fnRealCount() == 0, "trialnoinst N1: a whole run where the source found nothing does not keep the caliper's values from the previous trial", QString::number(fnRealCount()));
    return g_nFails == 0 ? 0 : 1;   // 20261112 ZJH 失败数交回
}

}  // namespace

// 20261111 ZJH 子进程入口（TestMain 见到 --instview-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runInstViewUiChild(int argc, char** argv) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    if (argc < 4) return 90;   // 20261111 ZJH 参数不够
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzInstViewUiChildTest"));   // 20261111 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzInstViewUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);   // 20261111 ZJH 场景名
    const QString strRoot = QString::fromLocal8Bit(argv[3]);       // 20261111 ZJH 临时根目录
    QSettings::setDefaultFormat(QSettings::IniFormat);             // 20261111 ZJH 设置一律写临时目录（不碰用户注册表）
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    quartz::foundation::Paths::setRoot(strRoot);                   // 20261111 ZJH 日志 / 审计落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;   // 20261111 ZJH 没认得场景
    if (strScenario == QStringLiteral("instview")) nRc = scenarioInstView(strRoot);
    else if (strScenario == QStringLiteral("instplaces")) nRc = scenarioInstPlaces(strRoot);
    else if (strScenario == QStringLiteral("instfix")) nRc = scenarioInstFix(strRoot);   // 20261111 ZJH S4 评审修复：竞态与状态
    else if (strScenario == QStringLiteral("instcavity")) nRc = scenarioInstCavity(strRoot);   // 20261111 ZJH S4 评审修复：固定穴位模式
    else if (strScenario == QStringLiteral("instgone")) nRc = scenarioInstGone(strRoot);   // 20261111 ZJH S5 评审 S2：改名 / 删除后不悬空
    else if (strScenario == QStringLiteral("trialnoinst")) nRc = scenarioTrialNoInst(strRoot);   // 20261112 ZJH 复审 N1：源没找到件后整条跑不留旧值
    else if (strScenario == QStringLiteral("trialstale")) nRc = scenarioTrialStale(strRoot);   // 20261112 ZJH 走查修复二评审：旧值新鲜度 / 运行到此 / 失败 / 名字复用 / 重载
    else if (strScenario == QStringLiteral("trialmerge")) nRc = scenarioTrialMerge(strRoot);   // 20261112 ZJH 走查修复二项 1：单节点重跑不缩总表
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261111 ZJH 打结论行、直接终止本进程
}

namespace {
// 20261111 ZJH 父进程：起子进程跑一个场景
int runInstViewChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--instview-ui-child"), strScenario, pOut);   // 20261111 ZJH 子进程退出码或 kUiChild* 负码
}
}  // namespace

TEST_CASE("S4b instview: a tool inside a per-instance region shows the 'view which one' drop-down on the setup strip after a run (count right, default = first failing, labels as the old window); tools outside do not; choosing #k shows #k's image and sends nOnlyInstance == k; an automatic rerun and run-only-this-tool run only that one and come back still viewing it; the trial run runs all and updates the options; a shrunken count falls back; switching tool starts over") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("instview"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS instview")));   // 20261111 ZJH 结论行
}

TEST_CASE("S4b instplaces: the drop-down works wherever the preview strip lives - inspection layout and classic layout of the workspace, and an alignment position station") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("instplaces"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS instplaces")));   // 20261111 ZJH 结论行
}

TEST_CASE("S4fix instfix: only the viewed instance keeps images; the last of two quick picks wins; re-selecting the same tool keeps the NG marks; a single-instance run is not taken as the whole trial; writing a limit queues a rerun (switch on) or nothing (off); flipping the setup image keeps the pick; a missing image is filled by a quiet run; reloading the station clears the state") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("instfix"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS instfix")));
}

TEST_CASE("S4fix instcavity: in fixed-cavity mode the labels say view k cavity, the empty cavity is marked and never the default") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("instcavity"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS instcavity")));
}

TEST_CASE("S5 review S2 instgone: after the tool inside a per-instance region is renamed the drop-down does not point at the old name and shows again after a run; after it is deleted the drop-down hides and nothing stale is kept") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("instgone"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS instgone")));   // 20261111 ZJH 结论行
}

TEST_CASE("walkfix2 trialmerge: after a whole trial a single-node run (run-only / limit-triggered rerun) keeps the station's check items whole: the re-run node uses its new values, the others keep the whole trial's; a deleted node's item disappears; another station gets none") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("trialmerge"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS trialmerge")));
}

TEST_CASE("walkfix2 review trialstale: after a whole trial a single run turns the downstream node's carried-over item into a missing value (not the old number); run-to-here and a failing single run keep every row; a reused node name does not inherit the old item; reloading the station drops the previous trial") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("trialstale"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS trialstale")));
}

TEST_CASE("walkfix2 review2 N1: a whole run where the per-instance source found nothing (tools inside the region are Skipped / NoInstance) replaces the previous trial's items instead of carrying the old real values over") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runInstViewChildProcess(QStringLiteral("trialnoinst"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS trialnoinst")));
}
