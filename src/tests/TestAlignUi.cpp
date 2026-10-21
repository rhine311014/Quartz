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
//   pick-frame     评审 M1：提示条先到、格子还是上一件——「确认」灰、提醒等失败那一帧；失败那一帧穿透冻结摆上、旧点清掉；之后的新帧不刷；回答带帧时刻
//   pick-display   评审 m5：选点进行中 FCPI 切走——正在点的那一格保持可见，收场后补切
//   teach-ws       评审 M2：等 WS0 的一步时切到 WS1——不认 WS1 的状态与偏移；工位下拉等待中灰着；切回按 WS0 的结果收场
//   teach-late     评审 m3：超时那一步迟到的完成不被下一步认领（按请求号对）
//   teach-flags    评审 m2：前置校验用本页自己的「已搜到」标志（引擎槽早就 OK 也要先搜）；换品种清零
//   teach-audit    评审 m1：「保存」引擎回失败不记审计，回成功记一条
#include <doctest/doctest.h>

#include "AlignConfig.h"         // 造 align 段
#include "AlignDataStore.h"      // 运行数据（当前品种、虚拟对象使能、补偿）
#include "AlignFieldSpec.h"      // alignFromDisplay：μm → mm
#include "AlignHooks.h"          // 钩子与 POD
#include "AlignPageModel.h"      // 对位窗口的逻辑层
#include "AlignProduct.h"        // 品种
#include "AlignWindow.h"         // 被测：对位窗口
#include "ManualPickBar.h"       // 被测：提示条
#include "ImageViewPort.h"       // 20261007 ZJH 评审 M1：格子画面那一帧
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

// 20261021 ZJH 推事件循环直到条件成立或超时；返回最终条件。正向断言按真实状态等（示教页的收场要等 150 ms 一跳的 pollTeach），
// 不用固定时长赌那一跳落进窗口——全量负载下子进程被抢走 CPU，固定窗口会漏掉（teach-ws 偶发红的根因）
bool pumpUntil(const std::function<bool()>& fnDone, int nMaxMs) {
    QElapsedTimer t;   // 20261021 ZJH 计时
    t.start();         // 20261021 ZJH 开始
    // 20261021 ZJH 条件没成立且没超时：处理一轮事件（定时器槽在这里跑）
    while (!fnDone() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);           // 20261021 ZJH 跑到点的定时器与投递来的事件
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // 20261021 ZJH 与 pump 一致：处理 deleteLater
    }
    return fnDone();   // 20261021 ZJH 最终结果（超时也再看一次）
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
    // 20261007 ZJH 评审 M1：给一格喂一条记录（采集时刻 nTs），走节流器交来的同一条路
    void feed(const QString& strStation, qint64 nTs) {
        RecordView rv;
        rv.strStation = strStation;
        rv.bHasFrame = true;
        rv.pFrame = makeFrame(nTs);
        pWin->onFlushed(strStation, rv, StationCounters());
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

// 20261007 ZJH 评审 M1：提示条先到、格子还是上一件的帧——「确认」灰、提醒等失败那一帧；失败那一帧到了穿透冻结摆上去、提醒消失、旧帧上的点清掉；
// 之后的新帧不再刷它；在失败那一帧上点了才能确认，回答带着这一帧的时刻
int scenarioPickFrame() {
    RunRig rig;
    ManualPickBar* pBar = rig.pWin->manualPickBar();
    StationGrid* pGrid = rig.pWin->findChild<StationGrid*>();
    expect(pGrid != nullptr && pGrid->view(QStringLiteral("S1")) != nullptr, "grid and S1 view found");
    if (!pGrid || !pGrid->view(QStringLiteral("S1"))) return g_nFails;
    ImageViewPort* pView = pGrid->view(QStringLiteral("S1"));
    AlignManualPickPrompt p = rig.prompt(11, QStringLiteral("S1"), 60000);
    p.nFrameTsUs = 5000;                                                   // 20261007 ZJH 失败那一帧还没到（格子上是时刻 1000 的上一件）
    rig.pWin->beginManualPick(p);
    pump(50);
    expect(!pBar->confirmEnabled(), "confirm disabled before a point");
    expect(pBar->noteText().contains(QStringLiteral("等待失败那一帧")), "note says waiting for the failed frame");
    expect(rig.pWin->manualPickAt(10.0, 20.0), "click on the old frame is recorded");
    expect(!pBar->confirmEnabled(), "confirm stays disabled while the tile shows another frame");
    rig.feed(QStringLiteral("S1"), 5000);                                  // 20261007 ZJH 失败那一帧到了（经 100 ms 节流）
    pump(100);
    expect(pView->currentFrame() && pView->currentFrame()->nTsUs == 5000, "the failed frame passes the freeze");
    expect(pBar->noteText().isEmpty(), "note cleared once the failed frame is shown");
    expect(!pBar->hintText().contains(QStringLiteral("已点")), "point placed on the old frame is cleared");
    expect(!pBar->confirmEnabled(), "confirm disabled until a point on the failed frame");
    rig.feed(QStringLiteral("S1"), 6000);                                  // 20261007 ZJH 之后的新帧
    pump(100);
    expect(pView->currentFrame() && pView->currentFrame()->nTsUs == 5000, "later frames do not replace the failed frame");
    expect(rig.pWin->manualPickAt(12.0, 22.0), "click on the failed frame");
    expect(pBar->confirmEnabled(), "confirm enabled on the failed frame");
    QPushButton* pOk = pBar->findChild<QPushButton*>(QStringLiteral("manualPickOk"));
    if (pOk) pOk->click();
    pump(50);
    expect(!rig.vecAnswers.empty() && rig.vecAnswers.back().bPicked && rig.vecAnswers.back().dX == 12.0 && rig.vecAnswers.back().nFrameTsUs == 5000,
           "answer picked on the failed frame carries its timestamp");
    return g_nFails;
}

// 20261007 ZJH 评审 m5：选点进行中 PLC 切显示（FCPI）——正在点的那一格保持可见；收场后补切
int scenarioPickDisplay() {
    RunRig rig;
    StationGrid* pGrid = rig.pWin->findChild<StationGrid*>();
    expect(pGrid != nullptr, "grid found");
    if (!pGrid) return g_nFails;
    rig.pWin->beginManualPick(rig.prompt(21, QStringLiteral("S1"), 60000));
    pump(50);
    rig.pWin->applyAlignDisplaySwitch(2);                                  // 20261007 ZJH 切到 WS1（只有 S3）
    pump(50);
    expect(pGrid->currentPageStations().contains(QStringLiteral("S1")), "tile being picked stays visible");
    QPushButton* pAbandon = rig.pWin->manualPickBar()->findChild<QPushButton*>(QStringLiteral("manualPickAbandon"));
    if (pAbandon) pAbandon->click();
    pump(50);
    expect(pGrid->currentPageStations() == QStringList{QStringLiteral("S3")}, "deferred FCPI applied after the pick ends");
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

// 20261007 ZJH 假引擎（示教）：每个 BV 工位一份状态、各自的请求号；bAuto 真 = 投进来当场做完，假 = 排队等 completeNext()
struct FakeTeachEngine {
    // 20261007 ZJH 排着的一步
    struct Pending {
        QString strWs;          // 20261007 ZJH 工位
        AlignTeachRequest req;  // 20261007 ZJH 这一步
        quint64 nId = 0;        // 20261007 ZJH 请求号
    };
    QHash<QString, AlignTeachState> mapState;   // 20261007 ZJH 工位 → 示教状态
    QHash<QString, quint64> mapNextId;          // 20261007 ZJH 工位 → 已分配的最大请求号
    QHash<QString, QVector<QPointF>> mapOffsets;   // 20261007 ZJH 工位 → 「计算」算出的偏移
    bool bAuto = true;                          // 20261007 ZJH 当场做完
    bool bFailSave = false;                     // 20261007 ZJH 「保存」回失败
    std::vector<Pending> vecPending;            // 20261007 ZJH 排着的
    std::vector<AlignTeachRequest> vecPosted;   // 20261007 ZJH 投进来的（全部工位）
    // 20261007 ZJH 做完一步：nSeq 涨 1、回显请求号、按步骤改结果
    void complete(const Pending& p) {
        AlignTeachState& st = mapState[p.strWs];
        ++st.nSeq;
        st.nLastRequestId = p.nId;
        st.bLastOk = !(bFailSave && p.req.eStep == AlignTeachStep::Save);
        st.strLastError = st.bLastOk ? QString() : QStringLiteral("落盘失败");
        if (p.req.eStep == AlignTeachStep::SnapObject && p.req.nPos < st.vecObjectOk.size()) st.vecObjectOk[p.req.nPos] = true;
        if (p.req.eStep == AlignTeachStep::SnapVirtual && p.req.nPos < st.vecVirtualOk.size()) st.vecVirtualOk[p.req.nPos] = true;
        if (p.req.eStep == AlignTeachStep::Compute) st.vecOffsets = mapOffsets.value(p.strWs);
    }
    // 20261007 ZJH 做完排在最前的一步；没有返回假
    bool completeNext() {
        if (vecPending.empty()) return false;
        const Pending p = vecPending.front();
        vecPending.erase(vecPending.begin());
        complete(p);
        return true;
    }
};

// 20261007 ZJH 对位窗口台架：WS0 不分离 2 位置、位置都映射对象 + 虚拟对象节点；当前品种 0 开虚拟对象；offsetMax X = 1.0 mm。
// bTwoWs：再加一个同样的 WS1（示教状态 nSeq 起步 5、自带一组偏移——评审 M2 用它核「等 WS0 时切到 WS1 不能认错」）
struct WinRig {
    qv::Solution sol;
    std::unique_ptr<qa::AlignDataStore> pStore;
    std::unique_ptr<qa::AlignDataStore> pStore1;
    std::unique_ptr<AlignWindow> pWin;
    FakeTeachEngine fake;                      // 20261007 ZJH 假引擎
    QStringList lstAudit;                      // 20261007 ZJH 审计
    bool bUm = false;
    static qa::AlignWorkstationConfig wsConfig(const QString& strName) {
        qa::AlignWorkstationConfig ws;
        ws.strName = strName;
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
        return ws;
    }
    static std::unique_ptr<qa::AlignDataStore> makeStore(const QString& strRoot, const qa::AlignWorkstationConfig& ws) {
        QString strErr;
        auto p = std::make_unique<qa::AlignDataStore>(qa::AlignDataStore::dirFor(strRoot + QStringLiteral("/align"), ws.strName), ws.storeShape());
        if (!p->load(&strErr) || !p->ensureProductCount(2, &strErr)) return nullptr;
        if (!p->editProducts([](qa::AlignProductTable* pT, QString*) {
                pT->vecProducts[0].bVirtualObjectEnable = true;
                pT->vecProducts[1].bVirtualObjectEnable = true;
                pT->vecProducts[0].arrOffset[3] = qa::OffsetEntry{0.0125, -0.25, 0.123456};
                return true;
            }, &strErr)) return nullptr;
        return p;
    }
    bool setUp(const QString& strRoot, bool bChange2um, bool bTwoWs = false) {
        bUm = bChange2um;
        sol = qv::Solution::makeDefault();
        qa::AlignConfig cfg;
        cfg.system.bChange2um = bChange2um;
        cfg.vecWorkstations.push_back(wsConfig(QStringLiteral("WS0")));
        if (bTwoWs) {
            qa::AlignWorkstationConfig ws1 = wsConfig(QStringLiteral("WS1"));
            ws1.nBvIndex = 1;
            cfg.vecWorkstations.push_back(ws1);
        }
        sol.align = cfg.toJson();
        pStore = makeStore(strRoot, cfg.vecWorkstations.at(0));
        if (!pStore) return false;
        if (bTwoWs) {
            pStore1 = makeStore(strRoot, cfg.vecWorkstations.at(1));
            if (!pStore1) return false;
        }
        AlignTeachState st0;
        st0.vecObjectOk = {false, false};
        st0.vecVirtualOk = {false, false};
        fake.mapState.insert(QStringLiteral("WS0"), st0);
        fake.mapOffsets.insert(QStringLiteral("WS0"), {QPointF(-8.2015, -8.3179), QPointF(1.25, 0.5)});
        AlignTeachState st1 = st0;   // 20261007 ZJH WS1：步数起步 5、上一步成功、带着一组别的偏移
        st1.nSeq = 5;
        st1.bLastOk = true;
        st1.vecOffsets = {QPointF(7.0, 7.0), QPointF(7.0, 7.0)};
        fake.mapState.insert(QStringLiteral("WS1"), st1);
        fake.mapOffsets.insert(QStringLiteral("WS1"), st1.vecOffsets);
        AlignHooks h;
        h.fnSolution = [this] { return &sol; };
        h.fnStore = [this](const QString& strWs) -> qa::AlignDataStore* {
            if (strWs == QStringLiteral("WS0")) return pStore.get();
            if (strWs == QStringLiteral("WS1")) return pStore1.get();
            return nullptr;
        };
        h.fnRunning = [] { return true; };
        h.fnStatus = [] { return QVector<AlignStationStatus>(); };
        h.fnVirtualTeach = [this](const QString& strWs, const AlignTeachRequest& req, quint64* pnId, QString*) {
            fake.vecPosted.push_back(req);
            FakeTeachEngine::Pending p;
            p.strWs = strWs;
            p.req = req;
            p.nId = ++fake.mapNextId[strWs];
            if (pnId) *pnId = p.nId;
            if (fake.bAuto) fake.complete(p);   // 20261007 ZJH 当场做完
            else fake.vecPending.push_back(p);  // 20261007 ZJH 排队
            return true;
        };
        h.fnVirtualTeachState = [this](const QString& strWs, AlignTeachState* pOut) {
            if (!fake.mapState.contains(strWs)) return false;
            *pOut = fake.mapState.value(strWs);
            return true;
        };
        pWin = std::make_unique<AlignWindow>(h);
        pWin->model()->setAuditFn([this](const QString& w, const QString&, const QString& t) { lstAudit << (w + QLatin1Char('|') + t); });
        pWin->refresh();
        pump(100);
        return true;
    }
    // 20261021 ZJH 等投出去的这一步收场（teachWaiting 变假）。引擎做完之后要等 150 ms 一跳的 pollTeach 看到才收场；
    // 原来固定 pump(300)，全量负载下可能一跳都没赶上 → 下一步被「上一步还没做完」拒掉、本页标志没置上 → 「计算」被前置校验拦下
    bool waitTeachSettled(int nMaxMs = 10000) {
        return pumpUntil([this] { return !pWin->teachWaiting(); }, nMaxMs);   // 20261021 ZJH 上限只防挂死，不是时序假设
    }
    // 20261021 ZJH 投一步并等它收场（引擎自动做完时用）：真 = 投出去了且收了场
    bool stepAndSettle(AlignTeachStep eStep, int nPos) {
        // 20261021 ZJH 被前置校验或重入拦下：没投出去
        if (!pWin->teachStepForTest(static_cast<int>(eStep), nPos).isEmpty()) return false;
        return waitTeachSettled();   // 20261021 ZJH 投出去了：等收场
    }
    // 20261007 ZJH 本页把四步搜索都做一遍（自动做完）
    // 20261021 ZJH 每一步都核「投出去、收了场、完成」——原来吞掉返回值，一步被拒要到三步之后的「计算」才露出来
    void snapAll() {
        for (int k = 0; k < 2; ++k) {   // 20261021 ZJH 两个位置，每个先对象后虚拟对象（与原顺序一致）
            expect(stepAndSettle(AlignTeachStep::SnapObject, k), "snapAll: snap object posted and settled");
            expect(pWin->teachStatusText().contains(QStringLiteral("完成")), "snapAll: snap object finished");
            expect(stepAndSettle(AlignTeachStep::SnapVirtual, k), "snapAll: snap virtual posted and settled");
            expect(pWin->teachStatusText().contains(QStringLiteral("完成")), "snapAll: snap virtual finished");
        }
    }
    int teachAudits() const {
        int n = 0;
        for (const QString& s : lstAudit) if (s.contains(QStringLiteral("虚拟对象偏移"))) ++n;
        return n;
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
    expect(rig.fake.vecPosted.empty(), "nothing posted when blocked");
    // 20261007 ZJH 搜对象 1、2，搜虚拟对象 1、2
    // 20261021 ZJH 每步投出后等收场再核结果（原来固定 pump(400)，同 teach-ws 的时序赌注）
    for (int k = 0; k < 2; ++k) {
        expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapObject), k).isEmpty(), "snap object posted");
        expect(rig.waitTeachSettled(), "snap object settled");
        expect(rig.pWin->teachStatusText().contains(QStringLiteral("完成")), "snap object finished");
        expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapVirtual), k).isEmpty(), "snap virtual posted");
        expect(rig.waitTeachSettled(), "snap virtual settled");
    }
    expect(rig.fake.vecPosted.size() == 4, "four snaps posted");
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0).isEmpty(), "compute posted");
    expect(rig.waitTeachSettled(), "compute settled");
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("偏移算好了")), "offsets computed");
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Save), 0).isEmpty(), "save posted");
    expect(rig.waitTeachSettled(), "save settled");
    expect(!rig.fake.vecPosted.empty() && rig.fake.vecPosted.back().eStep == AlignTeachStep::Save && rig.fake.vecPosted.back().vecOffsets.size() == 2
               && rig.fake.vecPosted.back().vecOffsets.at(0) == QPointF(-8.2015, -8.3179), "save carries the computed offsets");
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("已写进当前品种")), "save finished");
    expect(rig.teachAudits() == 1, "one audit after a successful save");
    // 20261007 ZJH 品种没开虚拟对象：拦下
    QString strErr;
    rig.pStore->editProducts([](qa::AlignProductTable* pT, QString*) { pT->vecProducts[0].bVirtualObjectEnable = false; return true; }, &strErr);
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapObject), 0).contains(QStringLiteral("没有开启虚拟对象")), "blocked when product has no virtual object");
    return g_nFails;
}

// 20261007 ZJH 评审 M2：等 WS0 的一步时切到 WS1——不认 WS1 的状态、不把 WS1 的偏移当算好；WS0 的结果在 WS1 页上不收场；切回 WS0 按 WS0 的结果收场
int scenarioTeachWs(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, false, true)) { expect(false, "setup"); return g_nFails; }
    rig.pWin->showPage(5);
    pump(50);
    rig.snapAll();
    rig.fake.bAuto = false;                                                             // 20261007 ZJH 之后的步排队
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0).isEmpty(), "compute on WS0 posted");
    pump(50);
    expect(!rig.pWin->workstationComboEnabled(), "workstation combo disabled while a step is pending");
    rig.pWin->selectWorkstationForTest(1);                                              // 20261007 ZJH 硬换到 WS1
    // 20261021 ZJH 负向窗口：给 pollTeach 几跳机会去「错认」WS1。「看过一跳但什么都没变」没有信号可等，只能固定时长；
    // 负载下最多漏报（一跳没跑就核了），不会误红
    pump(400);
    expect(!rig.pWin->teachStatusText().contains(QStringLiteral("偏移算好了")), "WS1 state is not taken as the WS0 compute result");
    expect(!rig.pWin->teachSaveEnabled(), "no offsets taken from WS1");
    rig.fake.completeNext();                                                            // 20261007 ZJH WS0 的计算做完（页上是 WS1）
    // 20261021 ZJH 等 pollTeach 真看到 WS0 做完：页上是 WS1 → 不收场、只放开下拉让人切回。原来固定 pump(400)，
    // 负载下可能还没看到就核了「没套用」——那样的通过不算数
    expect(pumpUntil([&rig] { return rig.pWin->workstationComboEnabled(); }, 10000), "WS0 completion seen while WS1 is shown (combo released)");
    expect(rig.pWin->teachWaiting(), "WS0 step not settled on the WS1 page");
    expect(!rig.pWin->teachSaveEnabled(), "WS0 result not applied while WS1 is shown");
    rig.pWin->selectWorkstationForTest(0);                                              // 20261007 ZJH 切回 WS0
    expect(rig.waitTeachSettled(), "WS0 step settled after switching back");           // 20261021 ZJH 等下一跳 pollTeach 按 WS0 的结果收场
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("偏移算好了")), "settled with the WS0 result after switching back");
    expect(rig.pWin->teachSaveEnabled(), "save enabled with WS0 offsets");
    expect(rig.pWin->workstationComboEnabled(), "combo enabled again");
    rig.fake.bAuto = true;
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Save), 0).isEmpty(), "save posted");
    expect(rig.waitTeachSettled(), "save settled");                                     // 20261021 ZJH 等保存收场（原来固定 pump(400)）
    expect(!rig.fake.vecPosted.empty() && rig.fake.vecPosted.back().eStep == AlignTeachStep::Save && rig.fake.vecPosted.back().vecOffsets.size() == 2
               && rig.fake.vecPosted.back().vecOffsets.at(0) == QPointF(-8.2015, -8.3179), "save carries the WS0 offsets, not WS1's");
    return g_nFails;
}

// 20261007 ZJH 评审 m3：一步超时后，它迟到的完成不被下一步认领；下一步按自己的请求号收场
int scenarioTeachLate(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, false)) { expect(false, "setup"); return g_nFails; }
    rig.pWin->showPage(5);
    pump(50);
    rig.fake.bAuto = false;
    rig.pWin->setTeachWaitLimitForTest(300);                                            // 20261007 ZJH 0.3 s 没回应按超时
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapObject), 0).isEmpty(), "first step posted");
    expect(rig.waitTeachSettled(), "first step gave up waiting");                       // 20261021 ZJH 等 pollTeach 按 0.3 s 上限收场（原来固定 pump(800)）
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("没有回应")), "first step timed out");
    // 20261021 ZJH 第二步不按 0.3 s 超时：本段核的是「迟到的完成不被认领」，第二步自己若在负载下也超时，下面「正在」那条会误红
    rig.pWin->setTeachWaitLimitForTest(60000);
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::SnapObject), 1).isEmpty(), "second step posted");
    rig.fake.completeNext();                                                            // 20261007 ZJH 第一步迟到的完成
    pump(200);                                                                          // 20261021 ZJH 负向窗口：给 pollTeach 机会错认；负载下最多漏报、不会误红
    expect(!rig.pWin->teachStatusText().contains(QStringLiteral("完成")), "late completion of the timed-out step is not claimed");
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("正在")), "still waiting for the second step");
    rig.fake.completeNext();                                                            // 20261007 ZJH 第二步做完
    expect(rig.waitTeachSettled(), "second step settled");                             // 20261021 ZJH 等收场（原来固定 pump(400)）
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("搜对象位置 2 完成")), "second step settles with its own id");
    return g_nFails;
}

// 20261007 ZJH 评审 m2：前置校验用本页本次会话自己的「已搜到」标志（BV vbPosIndex / vbVirtualPosIndex），不看引擎结果槽；换品种清零
int scenarioTeachFlags(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, false)) { expect(false, "setup"); return g_nFails; }
    AlignTeachState& st = rig.fake.mapState[QStringLiteral("WS0")];
    st.vecObjectOk = {true, true};                                                      // 20261007 ZJH 引擎结果槽早就 OK（别处搜过的）
    st.vecVirtualOk = {true, true};
    rig.pWin->showPage(5);
    pump(50);
    const QString strWhy = rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0);
    expect(strWhy.contains(QStringLiteral("先「搜对象」")), "compute blocked: this page has not searched the objects");
    expect(rig.fake.vecPosted.empty(), "nothing posted");
    // 20261021 ZJH 每步投出后等收场（原来固定 pump(300) 且不看返回值：一步被拒，下面的「先搜虚拟对象」会因为对象没搜全而误红）
    for (int k = 0; k < 2; ++k) {                                                       // 20261007 ZJH 本页搜两个对象
        expect(rig.stepAndSettle(AlignTeachStep::SnapObject, k), "snap object posted and settled");
    }
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0).contains(QStringLiteral("先「搜虚拟对象」")),
           "compute blocked: this page has not searched the virtual objects");
    for (int k = 0; k < 2; ++k) {   // 20261021 ZJH 本页搜两个虚拟对象
        expect(rig.stepAndSettle(AlignTeachStep::SnapVirtual, k), "snap virtual posted and settled");
    }
    // 20261007 ZJH 换当前品种：本页的标志清零
    QString strErr;
    rig.pStore->editProducts([](qa::AlignProductTable* pT, QString*) { pT->nCurrentIndex = 1; return true; }, &strErr);
    rig.pWin->refresh();
    pump(200);
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0).contains(QStringLiteral("先「搜对象」")),
           "flags cleared after the current product changed");
    rig.snapAll();
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Compute), 0).isEmpty(), "compute allowed after this page searched all");
    return g_nFails;
}

// 20261007 ZJH 评审 m1：「保存」引擎回失败不记审计；回成功才记一条
int scenarioTeachAudit(const QString& strRoot) {
    WinRig rig;
    if (!rig.setUp(strRoot, false)) { expect(false, "setup"); return g_nFails; }
    rig.pWin->showPage(5);
    pump(50);
    rig.snapAll();
    expect(rig.stepAndSettle(AlignTeachStep::Compute, 0), "compute posted and settled");   // 20261021 ZJH 原来固定 pump(300) 且不看返回值
    rig.fake.bFailSave = true;                                                          // 20261007 ZJH 保存回失败
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Save), 0).isEmpty(), "save posted");
    expect(rig.waitTeachSettled(), "save settled");                                     // 20261021 ZJH 等收场（原来固定 pump(400)）
    expect(rig.pWin->teachStatusText().contains(QStringLiteral("失败")), "save failure shown");
    expect(rig.teachAudits() == 0, "no audit when the engine failed to save");
    rig.fake.bFailSave = false;
    expect(rig.pWin->teachStepForTest(static_cast<int>(AlignTeachStep::Save), 0).isEmpty(), "save posted again");
    expect(rig.waitTeachSettled(), "second save settled");                              // 20261021 ZJH 等收场（原来固定 pump(400)）
    expect(rig.teachAudits() == 1, "one audit after the engine saved");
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
    else if (strScenario == QStringLiteral("pick-frame")) nRc = scenarioPickFrame();
    else if (strScenario == QStringLiteral("pick-display")) nRc = scenarioPickDisplay();
    else if (strScenario == QStringLiteral("display")) nRc = scenarioDisplay();
    else if (strScenario == QStringLiteral("teach-ws")) nRc = scenarioTeachWs(strRoot);
    else if (strScenario == QStringLiteral("teach-late")) nRc = scenarioTeachLate(strRoot);
    else if (strScenario == QStringLiteral("teach-flags")) nRc = scenarioTeachFlags(strRoot);
    else if (strScenario == QStringLiteral("teach-audit")) nRc = scenarioTeachAudit(strRoot);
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

TEST_CASE("P2-5b 评审 M1 就地手动选点只在定位失败那一帧上点：先到的提示条确认灰着、失败那一帧穿透冻结、旧帧上的点清掉、之后的新帧不刷、回答带帧时刻") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("pick-frame"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS pick-frame")));
}

TEST_CASE("P2-5b 评审 m5 选点进行中 FCPI 切显示：正在点的那一格保持可见，收场后补切") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("pick-display"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS pick-display")));
}

TEST_CASE("P2-5b 评审 M2 示教等待中切工位：不认另一工位的状态与偏移、等待中工位下拉灰着、切回按原工位的结果收场") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("teach-ws"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS teach-ws")));
}

TEST_CASE("P2-5b 评审 m3 示教按请求号收场：超时那一步迟到的完成不被下一步认领") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("teach-late"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS teach-late")));
}

TEST_CASE("P2-5b 评审 m2 示教前置校验用本页自己的已搜到标志（BV vbPosIndex）：引擎槽早已 OK 也要先在本页搜；换品种清零") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("teach-flags"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS teach-flags")));
}

TEST_CASE("P2-5b 评审 m1 示教「保存」的审计在引擎回成功之后记：回失败不记") {
    QString strOut;
    const int nRc = runAlignUiChildProcess(QStringLiteral("teach-audit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS teach-audit")));
}
