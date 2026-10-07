// 20261007 ZJH BetterVision 对位复刻 P2-5b：对位界面冒烟用例（正式 doctest；做法照 TestBvTemplateUi：自己这个 exe 带 `--align-ui-child <场景> <根目录>`
// 起子进程，子进程里 QApplication + offscreen + 真部件，结论打到标准输出、std::_Exit 退出；设置写到独立组织名、根目录一律临时目录）。
//
// 场景：
//   pick-confirm   就地手动选点：运行画面收到请求 → 网格上方出提示条（标题点名工位 / 位置 / 类别 / 品种、倒计时）、那一格被选中并冻住；
//                  没点「确认」是灰的；点图（与左键同一条路 manualPickAt）→ 十字、说明换成坐标、「确认」亮；点「确认」→ 交出原图坐标与那一帧的图幅、提示条收起
//   pick-expire    倒计时到期：本窗口按放弃回答、提示条收起（不留悬空）；引擎撤销：收起、不回答；两个排队：显示「还有 1 个排队」，放弃第一个后摆第二个
//   display        FCPI 切显示：第 2 个 BV 工位 → 网格只铺它的位置工位、过滤条出现；同值不重复切；0 → 全部；点「显示全部」之后 PLC 再发 0 不切
//   teach          虚拟对象页：前置校验（没搜对象就算 → 拦下、点名位置）；搜对象 → 投给引擎、等 nSeq 涨 1 → 完成；计算 → 偏移进表、「保存」亮；保存 → 带着那组偏移投出去
//   um             μm 显示：change2um 开着时补偿表 X / Y 显示 = mm × 1000（2 位）、表头 μm、θ 4 位；改一格 500 μm → 存 0.5 mm；1500 μm 超 1.0 mm 上限被拒
//   import-check   导入页「共用相机各位置用自己的取图变换」缺省不勾
#include <doctest/doctest.h>

#include "AlignConfig.h"         // 造 align 段
#include "AlignDataStore.h"      // 运行数据（当前品种、虚拟对象使能、补偿）
#include "AlignFieldSpec.h"      // alignFromDisplay：μm → mm
#include "AlignHooks.h"          // 钩子与 POD
#include "AlignPageModel.h"      // 对位窗口的逻辑层
#include "AlignProduct.h"        // 品种
#include "AlignWindow.h"         // 被测：对位窗口
#include "ManualPickBar.h"       // 被测：提示条
#include "Paths.h"               // 子进程根目录
#include "PermGuard.h"           // 工程师登录
#include "RunWindow.h"           // 被测：运行画面
#include "Solution.h"            // 内存方案
#include "StationGrid.h"         // 网格（FCPI 过滤）
#include "ToolRegistry.h"        // 注册表

#include <HalconCpp.h>           // 造一帧
#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <vector>

#ifdef _WIN32
#include <crtdbg.h>    // 20261007 ZJH Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // 20261007 ZJH SetErrorMode：崩溃不弹 WER 对话框
#endif

using namespace quartz::ui;
namespace qv = quartz::vision;
namespace qa = quartz::align;

namespace {

int g_nFails = 0;   // 20261007 ZJH 子进程里失败的检查数

// 20261007 ZJH 子进程里的检查：打一行、记失败
void expect(bool bOk, const char* szWhat) {
    std::printf("%s %s\n", bOk ? "ok  " : "FAIL", szWhat);
    std::fflush(stdout);
    if (!bOk) ++g_nFails;
}

// 20261007 ZJH 推事件循环（含 deleteLater）
void pump(int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

// 20261007 ZJH 一帧 64×48 的灰图（采集时刻 nTs）
quartz::abi::FramePtr makeFrame(qint64 nTs) {
    auto pFrame = std::make_shared<quartz::abi::Frame>();   // 20261007 ZJH 帧
    pFrame->nTsUs = nTs;                                     // 20261007 ZJH 时刻
    pFrame->hoImage.GenImageConst("byte", 64, 48);           // 20261007 ZJH 64×48
    return pFrame;
}

// 20261007 ZJH 两个 BV 工位：WS0 位置 1 / 2 → S1 / S2，WS1 位置 1 → S3（运行画面三格）
qv::Solution makeRunSolution() {
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("p25b"));
    for (const char* sz : {"S1", "S2", "S3"}) {
        qv::StationDef st;
        st.strName = QString::fromLatin1(sz);
        st.strExecutor = QStringLiteral("local");
        st.trigger = qv::TriggerMode::Software;
        sol.stations.push_back(st);
    }
    qa::AlignConfig cfg;
    qa::AlignWorkstationConfig ws0;
    ws0.strName = QStringLiteral("WS0");
    ws0.strDisplayName = QStringLiteral("预对位");
    ws0.nPositionNum = 2;
    for (int k = 0; k < 2; ++k) {
        qa::AlignPositionConfig p;
        p.nIndex = k;
        p.strStation = QStringLiteral("S%1").arg(k + 1);
        p.target.strNode = QStringLiteral("T");
        ws0.vecPositions.push_back(p);
    }
    qa::AlignWorkstationConfig ws1;
    ws1.strName = QStringLiteral("WS1");
    ws1.nBvIndex = 1;
    ws1.nPositionNum = 2;
    qa::AlignPositionConfig p;
    p.nIndex = 0;
    p.strStation = QStringLiteral("S3");
    p.target.strNode = QStringLiteral("T");
    ws1.vecPositions.push_back(p);
    cfg.vecWorkstations = {ws0, ws1};
    sol.align = cfg.toJson();
    return sol;
}

// 20261007 ZJH 运行画面台架
struct RunRig {
    qv::ToolRegistry registry;
    qv::Solution sol = makeRunSolution();
    std::unique_ptr<RunWindow> pWin;
    std::vector<AlignManualPickAnswer> vecAnswers;   // 20261007 ZJH 交回的回答
    RunRig() {
        pWin = std::make_unique<RunWindow>(sol, registry, QVector<qv::PluginRecord>());
        pWin->setManualPickAnswerFn([this](const AlignManualPickAnswer& a) { vecAnswers.push_back(a); });
        // 20261007 ZJH 给三格各喂一帧（S1 那一帧时刻 1000）
        int n = 0;
        for (const char* sz : {"S1", "S2", "S3"}) {
            RecordView rv;
            rv.strStation = QString::fromLatin1(sz);
            rv.bHasFrame = true;
            rv.pFrame = makeFrame(1000 + n++);
            pWin->onFlushed(rv.strStation, rv, StationCounters());
        }
        pump(100);
    }
    AlignManualPickPrompt prompt(quint64 nId, const QString& strStation, int nTimeoutMs) const {
        AlignManualPickPrompt p;
        p.nId = nId;
        p.strWorkstation = QStringLiteral("WS0");
        p.nPosition = strStation == QStringLiteral("S2") ? 1 : 0;
        p.strStation = strStation;
        p.strNode = QStringLiteral("T");
        p.nProduct = 1;
        p.nFrameTsUs = 1000;
        p.nImageWidth = 64;
        p.nImageHeight = 48;
        p.nTimeoutMs = nTimeoutMs;
        return p;
    }
};

int scenarioPickConfirm() {
    RunRig rig;
    ManualPickBar* pBar = rig.pWin->manualPickBar();
    expect(pBar != nullptr && pBar->isHidden(), "bar hidden before any request");
    rig.pWin->beginManualPick(rig.prompt(7, QStringLiteral("S1"), 60000));
    pump(50);
    expect(!pBar->isHidden(), "bar shown on request");
    expect(pBar->titleText() == QStringLiteral("手动选点 · WS0 位置 1 目标（品种 2）"), "title names ws / position / kind / product");
    expect(pBar->remainText() == QStringLiteral("剩 60 s"), "countdown 60 s");
    expect(!pBar->confirmEnabled(), "confirm disabled before a point");
    expect(pBar->hintText().contains(QStringLiteral("S1")), "hint names the station tile");
    rig.pWin->manualPickAt(100.0, 20.0);                                   // 20261007 ZJH 点在 64×48 的图外
    expect(!pBar->confirmEnabled(), "click outside the image is ignored (confirm still disabled)");
    expect(rig.pWin->manualPickAt(10.0, 20.0), "click on image accepted");
    expect(pBar->confirmEnabled(), "confirm enabled after a point");
    expect(pBar->hintText().contains(QStringLiteral("列 10.0")), "hint shows the picked column");
    QPushButton* pOk = pBar->findChild<QPushButton*>(QStringLiteral("manualPickOk"));
    expect(pOk != nullptr, "confirm button found");
    if (pOk) pOk->click();
    pump(50);
    expect(rig.vecAnswers.size() == 1, "one answer");
    if (!rig.vecAnswers.empty()) {
        const AlignManualPickAnswer& a = rig.vecAnswers.front();
        expect(a.nId == 7 && a.bPicked, "answer picked for id 7");
        expect(a.dX == 10.0 && a.dY == 20.0, "answer carries raw image coords");
        expect(a.nFrameWidth == 64 && a.nFrameHeight == 48, "answer carries the frame size");
    }
    expect(pBar->isHidden(), "bar hidden after confirm");
    return g_nFails;
}

int scenarioPickExpire() {
    RunRig rig;
    ManualPickBar* pBar = rig.pWin->manualPickBar();
    rig.pWin->beginManualPick(rig.prompt(1, QStringLiteral("S1"), 600));   // 20261007 ZJH 0.6 s 到期
    pump(50);
    expect(!pBar->isHidden(), "bar shown");
    pump(1200);                                                            // 20261007 ZJH 等过期
    expect(rig.vecAnswers.size() == 1 && !rig.vecAnswers.front().bPicked, "expiry answered as cancelled");
    expect(pBar->isHidden(), "no dangling bar after expiry");
    // 20261007 ZJH 引擎撤销：收起、不回答
    rig.pWin->beginManualPick(rig.prompt(2, QStringLiteral("S1"), 60000));
    pump(50);
    expect(!pBar->isHidden(), "bar shown again");
    rig.pWin->withdrawManualPick(2);
    pump(50);
    expect(pBar->isHidden(), "bar hidden after engine withdraw");
    expect(rig.vecAnswers.size() == 1, "withdraw does not answer");
    // 20261007 ZJH 两个排队：放弃第一个后摆第二个
    rig.pWin->beginManualPick(rig.prompt(3, QStringLiteral("S1"), 60000));
    rig.pWin->beginManualPick(rig.prompt(4, QStringLiteral("S2"), 60000));
    pump(50);
    expect(pBar->findChildren<QWidget*>().size() > 0, "bar has children");
    QPushButton* pAbandon = pBar->findChild<QPushButton*>(QStringLiteral("manualPickAbandon"));
    if (pAbandon) pAbandon->click();
    pump(50);
    expect(rig.vecAnswers.size() == 2 && rig.vecAnswers.back().nId == 3 && !rig.vecAnswers.back().bPicked, "abandon answered id 3");
    expect(!pBar->isHidden() && pBar->titleText().contains(QStringLiteral("位置 2")), "second request shown after abandoning the first");
    return g_nFails;
}

int scenarioDisplay() {
    RunRig rig;
    StationGrid* pGrid = rig.pWin->findChild<StationGrid*>();
    expect(pGrid != nullptr, "grid found");
    if (!pGrid) return g_nFails;
    expect(pGrid->currentPageStations().size() == 3, "all three tiles at start");
    rig.pWin->applyAlignDisplaySwitch(2);                                  // 20261007 ZJH 第 2 个 BV 工位（WS1 → S3）
    pump(50);
    expect(pGrid->currentPageStations() == QStringList{QStringLiteral("S3")}, "only WS1 stations after FCPI 2");
    expect(pGrid->displayFilter() == QStringList{QStringLiteral("S3")}, "filter set");
    rig.pWin->applyAlignDisplaySwitch(1);                                  // 20261007 ZJH WS0 → S1、S2
    pump(50);
    expect(pGrid->currentPageStations() == (QStringList{QStringLiteral("S1"), QStringLiteral("S2")}), "WS0 stations after FCPI 1");
    rig.pWin->applyAlignDisplaySwitch(0);
    pump(50);
    expect(pGrid->currentPageStations().size() == 3 && pGrid->displayFilter().isEmpty(), "all after FCPI 0");
    rig.pWin->applyAlignDisplaySwitch(2);
    pump(50);
    QPushButton* pShowAll = nullptr;   // 20261007 ZJH 过滤条上的「显示全部」
    for (QPushButton* p : pGrid->findChildren<QPushButton*>()) if (p->text() == QStringLiteral("显示全部")) pShowAll = p;
    expect(pShowAll != nullptr, "show-all button exists");
    if (pShowAll) pShowAll->click();
    pump(50);
    expect(pGrid->displayFilter().isEmpty(), "show-all clears the filter");
    rig.pWin->applyAlignDisplaySwitch(0);                                  // 20261007 ZJH 已经是全部：不重复切（不会出问题，过滤仍空）
    pump(50);
    expect(pGrid->displayFilter().isEmpty(), "FCPI 0 after show-all keeps all");
    rig.pWin->applyAlignDisplaySwitch(2);
    pump(50);
    expect(pGrid->displayFilter() == QStringList{QStringLiteral("S3")}, "FCPI 2 switches again after show-all");
    return g_nFails;
}

// 20261007 ZJH 对位窗口台架：WS0 不分离 2 位置、位置都映射对象 + 虚拟对象节点；当前品种 0 开虚拟对象；offsetMax X = 1.0 mm
struct WinRig {
    qv::Solution sol;
    std::unique_ptr<qa::AlignDataStore> pStore;
    std::unique_ptr<AlignWindow> pWin;
    std::vector<AlignTeachRequest> vecTeach;   // 20261007 ZJH 投给引擎的示教步
    AlignTeachState teach;                     // 20261007 ZJH 假引擎的示教状态
    bool bUm = false;
    bool setUp(const QString& strRoot, bool bChange2um) {
        bUm = bChange2um;
        sol = qv::Solution::makeDefault();
        qa::AlignConfig cfg;
        cfg.system.bChange2um = bChange2um;
        qa::AlignWorkstationConfig ws;
        ws.strName = QStringLiteral("WS0");
        ws.nPositionNum = 2;
        ws.options.offsetMax = qa::OffsetEntry{1.0, 1.0, 0.5};
        for (int k = 0; k < 2; ++k) {
            qa::AlignPositionConfig p;
            p.nIndex = k;
            p.strStation = QStringLiteral("工位1");
            p.object.strNode = QStringLiteral("模板");
            p.virtualObject.strNode = QStringLiteral("模板");
            ws.vecPositions.push_back(p);
        }
        cfg.vecWorkstations.push_back(ws);
        sol.align = cfg.toJson();
        QString strErr;
        pStore = std::make_unique<qa::AlignDataStore>(qa::AlignDataStore::dirFor(strRoot + QStringLiteral("/align"), QStringLiteral("WS0")), ws.storeShape());
        if (!pStore->load(&strErr) || !pStore->ensureProductCount(2, &strErr)) return false;
        if (!pStore->editProducts([](qa::AlignProductTable* pT, QString*) {
                pT->vecProducts[0].bVirtualObjectEnable = true;
                pT->vecProducts[0].arrOffset[3] = qa::OffsetEntry{0.0125, -0.25, 0.123456};
                return true;
            }, &strErr)) return false;
        teach.vecObjectOk = {false, false};
        teach.vecVirtualOk = {false, false};
        AlignHooks h;
        h.fnSolution = [this] { return &sol; };
        h.fnStore = [this](const QString& strWs) -> qa::AlignDataStore* { return strWs == QStringLiteral("WS0") ? pStore.get() : nullptr; };
        h.fnRunning = [] { return true; };
        h.fnStatus = [] { return QVector<AlignStationStatus>(); };
        h.fnVirtualTeach = [this](const QString&, const AlignTeachRequest& req, QString*) {
            vecTeach.push_back(req);
            // 20261007 ZJH 假引擎：下一拍做完（这里直接做）
            ++teach.nSeq;
            teach.bLastOk = true;
            if (req.eStep == AlignTeachStep::SnapObject && req.nPos < teach.vecObjectOk.size()) teach.vecObjectOk[req.nPos] = true;
            if (req.eStep == AlignTeachStep::SnapVirtual && req.nPos < teach.vecVirtualOk.size()) teach.vecVirtualOk[req.nPos] = true;
            if (req.eStep == AlignTeachStep::Compute) teach.vecOffsets = {QPointF(-8.2015, -8.3179), QPointF(1.25, 0.5)};
            return true;
        };
        h.fnVirtualTeachState = [this](const QString&, AlignTeachState* pOut) {
            *pOut = teach;
            return true;
        };
        pWin = std::make_unique<AlignWindow>(h);
        pWin->model()->setAuditFn([](const QString&, const QString&, const QString&) {});
        pWin->refresh();
        pump(100);
        return true;
    }
};

int scenarioTeach(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, false)) { expect(false, "setup"); return g_nFails; }
    rig.pWin->showPage(5);
    pump(50);
    // 20261007 ZJH 没搜对象就算：拦下、点名位置 1
    const QString strBlocked = rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0);
    expect(strBlocked.contains(QStringLiteral("对象位置 1")), "compute blocked until objects found");
    expect(rig.vecTeach.empty(), "nothing posted when blocked");
    // 20261007 ZJH 搜对象 1、2，搜虚拟对象 1、2
    for (int k = 0; k < 2; ++k) {
        expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapObject), k).isEmpty(), "snap object posted");
        pump(400);
        expect(rig.pWin->teachStatusText().contains(QStringLiteral("完成")), "snap object finished");
        expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapVirtual), k).isEmpty(), "snap virtual posted");
        pump(400);
    }
    expect(rig.vecTeach.size() == 4, "four snaps posted");
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0).isEmpty(), "compute posted");
    pump(400);
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("偏移算好了")), "offsets computed");
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Save), 0).isEmpty(), "save posted");
    pump(400);
    expect(!rig.vecTeach.empty() && rig.vecTeach.back().eStep == AlignTeachStep::Save && rig.vecTeach.back().vecOffsets.size() == 2
               && rig.vecTeach.back().vecOffsets.at(0) == QPointF(-8.2015, -8.3179), "save carries the computed offsets");
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("已写进当前品种")), "save finished");
    // 20261007 ZJH 品种没开虚拟对象：拦下
    QString strErr;
    rig.pStore->editProducts([](qa::AlignProductTable* pT, QString*) { pT->vecProducts[0].bVirtualObjectEnable = false; return true; }, &strErr);
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapObject), 0).contains(QStringLiteral("没有开启虚拟对象")), "blocked when product has no virtual object");
    return g_nFails;
}

int scenarioUm(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, true)) { expect(false, "setup"); return g_nFails; }
    rig.pWin->showPage(1);
    pump(100);
    const QStringList lstHead = rig.pWin->offsetHeaders();
    expect(lstHead.size() >= 4 && lstHead.at(1) == QStringLiteral("X μm") && lstHead.at(3) == QStringLiteral("θ °"), "offset headers in um");
    // 20261007 ZJH 补偿 3（第 4 行：0 基础 + 1..25）：X 0.0125 mm → 12.50 μm；Y −0.25 mm → −250.00；θ 0.123456° → 0.1235（4 位）
    expect(rig.pWin->productCellText(4, 1) == QStringLiteral("12.50"), "X shown as um with 2 decimals");
    expect(rig.pWin->productCellText(4, 2) == QStringLiteral("-250.00"), "Y shown as um with 2 decimals");
    expect(rig.pWin->productCellText(4, 3) == QStringLiteral("0.1235"), "theta not scaled, 4 decimals");
    // 20261007 ZJH 显示 500 μm 写进去：存 0.5 mm（BV 拿 500 比 1.0 mm 上限会拒，Q9 第 2 条）
    QString strErr;
    expect(rig.pWin->model()->setProductValue(0, 0, QStringLiteral("offsets[3][0]"), QJsonValue(alignFromDisplay(QStringLiteral("offsets[3][0]"), 500.0, true)), &strErr),
           "500 um accepted (0.5 mm under 1.0 mm limit)");
    expect(std::abs(rig.pStore->products()->vecProducts.at(0).arrOffset[3].dX - 0.5) < 1e-12, "stored 0.5 mm");
    expect(!rig.pWin->model()->setProductValue(0, 0, QStringLiteral("offsets[3][0]"), QJsonValue(alignFromDisplay(QStringLiteral("offsets[3][0]"), 1500.0, true)), &strErr),
           "1500 um rejected (1.5 mm over 1.0 mm limit)");
    return g_nFails;
}

int scenarioImportCheck(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, false)) { expect(false, "setup"); return g_nFails; }
    expect(!rig.pWin->importOwnTransferChecked(), "own-transfer checkbox unchecked by default (BV behaviour)");
    return g_nFails;
}

// 20261007 ZJH 父进程一侧：起子进程跑一个场景
int runAlignUiChildProcess(const QString& strScenario, QString* pOut) {
    QTemporaryDir root;
    if (!root.isValid()) return -100;
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    env.insert(QStringLiteral("QT_QPA_FONTDIR"), QStringLiteral("C:/Windows/Fonts"));
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--align-ui-child"), strScenario, root.path()});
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

// 20261007 ZJH 子进程入口（TestMain 见到 --align-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runAlignUiChild(int argc, char** argv) {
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzAlignUiChildTest"));   // 20261007 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzAlignUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);
    const QString strRoot = QString::fromLocal8Bit(argv[3]);
    quartz::foundation::Paths::setRoot(strRoot);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    int nRc = 91;
    if (strScenario == QStringLiteral("pick-confirm")) nRc = scenarioPickConfirm();
    else if (strScenario == QStringLiteral("pick-expire")) nRc = scenarioPickExpire();
    else if (strScenario == QStringLiteral("display")) nRc = scenarioDisplay();
    else if (strScenario == QStringLiteral("teach")) nRc = scenarioTeach(strRoot);
    else if (strScenario == QStringLiteral("um")) nRc = scenarioUm(strRoot);
    else if (strScenario == QStringLiteral("import-check")) nRc = scenarioImportCheck(strRoot);
    else std::printf("FAIL unknown scenario\n");
    std::printf("%s %s\n", nRc == 0 ? "PASS" : "FAIL", argv[2]);
    std::fflush(stdout);
    std::_Exit(nRc);
}

TEST_CASE("P2-5b UI-36 就地手动选点提示条：请求 → 提示条（标题 / 倒计时）、没点确认是灰的；点图 → 确认亮；确认交出原图坐标与帧图幅、提示条收起") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("pick-confirm"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS pick-confirm")));
}

TEST_CASE("P2-5b QU-10 就地手动选点：倒计时到期按放弃回答、提示条不悬空；引擎撤销收起不回答；排队的放弃一个摆下一个") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("pick-expire"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS pick-expire")));
}

TEST_CASE("P2-5b UI-14 FCPI 切显示：网格只铺那个 BV 工位的位置工位、0 回全部、「显示全部」后不重复切") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("display"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS display")));
}

TEST_CASE("P2-5b UI-34 虚拟对象页：前置校验拦下、搜对象 / 虚拟对象 / 计算 / 保存逐步投给引擎并等结果、保存带着算出的偏移") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("teach"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS teach")));
}

TEST_CASE("P2-5b UI-17 μm 显示：补偿表 X / Y × 1000（2 位）、θ 不换（4 位）、表头 μm；上限按 mm 判") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("um"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS um")));
}

TEST_CASE("P2-5b R-127 导入页「共用相机各位置用自己的取图变换」缺省不勾（照 BV）") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("import-check"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS import-check")));
}
