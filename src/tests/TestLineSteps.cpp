// 20261015 ZJH Q13a-T2 产线运行时的生命周期步骤 + 组合根回归（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3.1、§3.3、§7）。
// 真装配器（图像级装配夹具 AsmImageRig）+ FakePlc（Modbus TCP 真通道）：步骤用 makeLineSteps 造——main 用的就是这一份。
// 摸底查实的缺陷：换型的启动回调没起装配工位，换型 / 回滚之后 PLC 命令字轮询不起来。判据：PLC 状态字里预先放一个旧值 9，
// 新一代轮询起来的第一拍会把它清成 0（Q1 评审 I1）；不起来就一直是 9。
// 另一条用例按原 main 换型启动回调的写法（不起装配工位）造一份步骤跑同一个换型：轮询没起来——证明这条回归用例照得出那个缺陷
#include <doctest/doctest.h>
#include "AsmImageRig.h"        // 图像级装配场景夹具
#include "AsmPlcCodec.h"        // PLC 通用映射地址表
#include "FakePlc.h"            // 假 PLC（Modbus TCP）
#include "LineRuntime.h"        // 产线运行时
#include "LineSteps.h"          // 被测：makeLineSteps
#include "RecipeManager.h"      // 换型
#include "SimCamera.h"          // SimCameraConfig
#include "HalconEngine.h"       // 20261015 ZJH Q13d-T4：真装配器跑模板算子
#include "LineResults.h"        // 20261015 ZJH Q13d-T4：结果汇集器
#include "LineVerdict.h"        // 20261026 ZJH P2-e1：单机整线判定
#include "PluginHost.h"         // 20261015 ZJH Q13d-T4：模板算子注册表
#include "SolutionInterface.h"  // 20261015 ZJH Q13d-T4：开放标记
#include "StationRunner.h"      // 20261015 ZJH Q13d-T4：会话覆盖

#include "AsmSlots.h"   // 20261015 ZJH Q13d 变异 P02：记录工位的归属键
#include "LinkAssembler.h"   // 20261018 ZJH Q13f-T3：从机链路随装配起
#include <QJsonDocument>   // 20261015 ZJH Q13d-T4：工位定义
#include <QTcpServer>      // 20261018 ZJH Q13f-T3：要一个空闲端口
#include <QJsonObject>
#include <QJsonArray>     // 20261019 ZJH Q13f 评审：方案通道段 / 主机的从机表

#include <limits>   // 20261015 ZJH Q13d 变异 P11：NaN
#include <memory>

using quartz::app::LineStepDeps;
using quartz::app::makeLineSteps;
using quartz::vision::LineArgs;
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineState;
namespace plcmap = quartz::assembly::plcmap;

namespace {

constexpr int kBase = 100;   // 20261015 ZJH 夹具里装配工位命令字的基址

// 20261015 ZJH 一套：图像级装配场景 + FakePlc + 装配器 / 装配工位组合根（运行时用步骤驱动它们，不走夹具的 start）
struct LineRig {
    quartz::test::FakePlc            plc{quartz::test::FakePlc::Dialect::ModbusTcp, 1024};   // 20261015 ZJH 假 PLC
    std::unique_ptr<quartz::test::AsmImageRig> pScene;                                   // 20261015 ZJH 场景（方案、注册表、装配器的家）
    quartz::vision::SimCameraConfig  cam;                                                // 20261015 ZJH 模拟相机模板
    LineStepDeps                     deps;                                               // 20261015 ZJH 步骤的依赖

    LineRig() {
        QString strErr;
        REQUIRE(plc.listen(&strErr));
        pScene = std::make_unique<quartz::test::AsmImageRig>(2, true, plc.port());   // 20261015 ZJH 两点、开 PLC 命令字
        pScene->pSa = std::make_unique<quartz::app::SolutionAssembler>(pScene->registry);
        pScene->pAsm = std::make_unique<quartz::app::AssemblyAssembler>(pScene->pDir);
        pScene->pAsm->setDataRoot(pScene->strRoot);
        deps.pSa = pScene->pSa.get();
        deps.pSol = &pScene->sol;
        deps.pCamTemplate = &cam;
        deps.pAsm = pScene->pAsm.get();
    }
    ~LineRig() {
        pScene.reset();   // 20261015 ZJH 夹具析构：装配工位拆、装配器停（运行时已先析构）
        plc.stop();
    }
    // 20261015 ZJH 状态字放一个旧值：新一代轮询起来的第一拍会清成 0
    void pokeStale() { plc.poke(kBase + plcmap::kStatus, {9}); }
    // 20261015 ZJH 轮询起来了没有（状态字被清成空闲）
    bool pollerAlive(int nMaxMs) {
        return quartz::test::asmWaitFor([this] { return plc.peek(kBase + plcmap::kStatus, 1).value(0) == plcmap::kStatusIdle; }, nMaxMs);
    }
};

// 20261015 ZJH 下一条命令并等它完成
LineResult runCmd(LineRuntime& rt, LineCommand eCmd) {
    LineResult res;
    bool bDone = false;
    rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, LineArgs{}, [&](const LineResult& r) {
        res = r;
        bDone = true;
    });
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();   // 20261015 ZJH 优雅停止的定时器
        return bDone;
    }, 15000));
    return res;
}

}   // namespace

TEST_CASE("Q13a-T2 line steps: the assembly PLC poller runs again after a recipe switch, a rollback, stop/start and reset") {
    LineRig rig;
    LineRuntime rt;   // 20261015 ZJH 声明在夹具之后：先于装配器析构（步骤里是借用指针）
    // 20261015 ZJH Q13b：装配可以强制失败一次（换型的回滚那一步要用；读不进的那条现在不停线、走不到回滚）
    quartz::vision::LineSteps steps = makeLineSteps(rig.deps);
    bool bFailAssembleOnce = false;
    const auto fnAsm = steps.fnAssemble;
    steps.fnAssemble = [&bFailAssembleOnce, fnAsm](QString* pErr) {
        if (bFailAssembleOnce) {
            bFailAssembleOnce = false;
            if (pErr) *pErr = QStringLiteral("forced assembly failure");
            return false;
        }
        return fnAsm(pErr);
    };
    rt.setSteps(steps);
    // 20261015 ZJH 换型：假装载器按换型前的快照读回同一份内容（装载失败开关给回滚那一步用）
    const QJsonObject snapshot = rig.pScene->sol.toJson();
    bool bFailLoad = false;
    quartz::vision::RecipeManager mgr(rig.pScene->sol, QStringLiteral("A.json"));
    mgr.setLoader([&snapshot, &bFailLoad](const QString&, quartz::vision::Solution* pOut, QString* pErr) {
        if (bFailLoad) {
            if (pErr) *pErr = QStringLiteral("load failed");
            return false;
        }
        return pOut->fromJson(snapshot, pErr);
    });
    rt.attachRecipeManager(&mgr);
    // 20261015 ZJH 开机自动运行：轮询起来
    rig.pokeStale();
    QString strErr;
    REQUIRE_MESSAGE(rt.boot(true, &strErr), strErr.toStdString());
    REQUIRE(rt.state() == LineState::Running);
    REQUIRE(rig.pollerAlive(5000));
    // 20261015 ZJH ① 换型（在跑）：停 → 装 → 起；新一代轮询起来了（原来的缺陷：一直是 9）
    rig.pokeStale();
    REQUIRE_MESSAGE(mgr.openPath(QStringLiteral("B.json"), &strErr), strErr.toStdString());
    CHECK(rt.state() == LineState::Running);
    CHECK(rig.pollerAlive(5000));
    // 20261015 ZJH 换型之后 PLC 命令照样被接：命令字 5（全流程）→ 状态 2（OK）→ 清命令 → 状态 0
    rig.plc.poke(kBase + plcmap::kCmd, {5});
    CHECK(quartz::test::asmWaitFor([&] { return rig.plc.peek(kBase + plcmap::kStatus, 1).value(0) == plcmap::kStatusOk; }, 60000));
    CHECK(rig.plc.peek(kBase + plcmap::kEcho, 1).value(0) == 5);
    rig.plc.poke(kBase + plcmap::kCmd, {0});
    CHECK(rig.pollerAlive(5000));
    // 20261015 ZJH ② 换型读不了新的（Q13b 先读后停）：线根本没停——照常在跑
    bFailLoad = true;
    CHECK_FALSE(mgr.openPath(QStringLiteral("C.json"), &strErr));
    bFailLoad = false;
    CHECK(strErr.contains(QStringLiteral("产线没停")));
    CHECK(rt.state() == LineState::Running);
    // 20261015 ZJH ②b 新的装不上：回滚按原方案重装、按换型前的运行态起——轮询同样起来
    bFailAssembleOnce = true;
    rig.pokeStale();
    CHECK_FALSE(mgr.openPath(QStringLiteral("C.json"), &strErr));
    CHECK(rt.state() == LineState::Running);
    CHECK(rig.pollerAlive(5000));
    // 20261015 ZJH ③ 顶栏停止 → 启动（停止的拆工位钩子退役了接线，启动按方案重接）
    REQUIRE(runCmd(rt, LineCommand::Stop).bOk);
    CHECK(rt.state() == LineState::Ready);
    rig.pokeStale();
    REQUIRE(runCmd(rt, LineCommand::StartContinuous).bOk);
    CHECK(rig.pollerAlive(5000));
    // 20261015 ZJH ④ 复位（停 → 重新装配 → 就绪）→ 启动
    REQUIRE(runCmd(rt, LineCommand::Reset).bOk);
    CHECK(rt.state() == LineState::Ready);
    rig.pokeStale();
    REQUIRE(runCmd(rt, LineCommand::StartContinuous).bOk);
    CHECK(rig.pollerAlive(5000));
    // 20261015 ZJH ⑤ 停换型：换完仍停着（新行为）——轮询不起、状态字原样
    REQUIRE(runCmd(rt, LineCommand::Abort).bOk);
    rig.pokeStale();
    REQUIRE_MESSAGE(mgr.openPath(QStringLiteral("D.json"), &strErr), strErr.toStdString());
    CHECK(rt.state() == LineState::Ready);
    CHECK_FALSE(rig.pollerAlive(300));
    rt.shutdown();
}

TEST_CASE("Q13a-T2 line steps: steps written like the old recipe-switch start callback leave the assembly poller down (the regression the case above guards)") {
    LineRig rig;
    LineRuntime rt;
    quartz::vision::LineSteps steps = makeLineSteps(rig.deps);
    // 20261015 ZJH 原 main 换型启动回调的写法：链路 → 工位 → 对位，没有装配工位的重接与启动（本夹具没有链路与对位）
    quartz::app::SolutionAssembler* pSa = rig.deps.pSa;
    quartz::vision::LineSteps legacy = steps;
    legacy.fnStart = [pSa](bool, QString* pErr) { return pSa->startAll(pErr); };
    rt.setSteps(legacy);
    const QJsonObject snapshot = rig.pScene->sol.toJson();
    quartz::vision::RecipeManager mgr(rig.pScene->sol, QStringLiteral("A.json"));
    mgr.setLoader([&snapshot](const QString&, quartz::vision::Solution* pOut, QString* pErr) { return pOut->fromJson(snapshot, pErr); });
    rt.attachRecipeManager(&mgr);
    // 20261015 ZJH 开机用正确的那份起（只看换型那一步）。开机前先放旧值、等它被清：开机那一代轮询的第一拍过了，
    // 后面放的旧值才不会被它晚到的第一拍顺手清掉（通道连上要时间，不等的话这条用例会假绿 / 假红）
    rt.setSteps(steps);
    rig.pokeStale();
    QString strErr;
    REQUIRE_MESSAGE(rt.boot(true, &strErr), strErr.toStdString());
    REQUIRE(rig.pollerAlive(5000));
    rt.setSteps(legacy);
    rig.pokeStale();
    REQUIRE_MESSAGE(mgr.openPath(QStringLiteral("B.json"), &strErr), strErr.toStdString());
    CHECK(rt.state() == LineState::Running);   // 20261015 ZJH 工位起来了，看上去一切正常
    // 20261015 ZJH 但装配工位的轮询没起：状态字一直是旧值。等的时长与上一条的判据同为 5 s（Q13a 评审 B-M9：短窗口证明不了回归用例在旧写法下会红）
    CHECK_FALSE(rig.pollerAlive(5000));
    rt.shutdown();
}

TEST_CASE("Q13a review B-V20: halt empties the containers and stops the poller; reset and start bring the poller back") {
    LineRig rig;
    LineRuntime rt;
    rt.setSteps(makeLineSteps(rig.deps));
    rig.pokeStale();
    QString strErr;
    REQUIRE_MESSAGE(rt.boot(true, &strErr), strErr.toStdString());
    REQUIRE(rig.pollerAlive(5000));
    REQUIRE(runCmd(rt, LineCommand::Halt).bOk);
    CHECK(rt.state() == LineState::Halted);
    CHECK(rig.deps.pSa->stationNames().isEmpty());   // 20261015 ZJH 工位、相机、通道都拆了
    rig.pokeStale();
    CHECK_FALSE(rig.pollerAlive(1500));                // 20261015 ZJH 轮询也没了
    REQUIRE(runCmd(rt, LineCommand::Reset).bOk);      // 20261015 ZJH 复位：按方案重新装配，回到就绪（不起）
    CHECK(rt.state() == LineState::Ready);
    CHECK_FALSE(rig.deps.pSa->stationNames().isEmpty());
    REQUIRE(runCmd(rt, LineCommand::StartContinuous).bOk);
    CHECK(rig.pollerAlive(5000));
    rt.shutdown();
}

TEST_CASE("Q13a review B-V21: an empty solution boots to not-assembled and a start is refused") {
    LineRig rig;
    quartz::vision::Solution empty = quartz::vision::Solution::makeEmpty(QStringLiteral("empty"));
    LineStepDeps deps = rig.deps;   // 20261015 ZJH 同一个装配器，换成空方案
    deps.pSol = &empty;
    deps.pAsm = nullptr;
    LineRuntime rt;
    rt.setSteps(makeLineSteps(deps));
    QString strErr;
    REQUIRE_MESSAGE(rt.boot(true, &strErr), strErr.toStdString());
    CHECK(rt.state() == LineState::Initialized);       // 20261015 ZJH 没有工位：未装配，不自动运行
    const LineResult res = runCmd(rt, LineCommand::StartContinuous);
    CHECK_FALSE(res.bOk);
    CHECK(res.nError == quartz::vision::linecode::kNotExecutable);
    rt.shutdown();
}

TEST_CASE("Q13a review B-V32: the composition root's reassembly policy per path") {
    using quartz::app::ReassemblePath;
    using quartz::app::reassemblePolicyFor;
    using RP = quartz::vision::ReassemblePolicy;
    // 20261015 ZJH 编辑器应用、标定保存、改表 / 卡槽 / 新建工位：保持原运行态（原来在跑才起）
    CHECK(reassemblePolicyFor(ReassemblePath::ApplyTopology, true) == RP::KeepState);
    CHECK(reassemblePolicyFor(ReassemblePath::Calibration, true) == RP::KeepState);
    CHECK(reassemblePolicyFor(ReassemblePath::AsmTable, true) == RP::KeepState);
    // 20261015 ZJH 设备窗口、BV 导入：照传入
    CHECK(reassemblePolicyFor(ReassemblePath::DeviceRebuild, true) == RP::Run);
    CHECK(reassemblePolicyFor(ReassemblePath::DeviceRebuild, false) == RP::Stay);
    CHECK(reassemblePolicyFor(ReassemblePath::BvImport, true) == RP::Run);
    CHECK(reassemblePolicyFor(ReassemblePath::BvImport, false) == RP::Stay);
    // 20261015 ZJH 从机收推送：保持原运行态（Q13a 评审 A-C2：中间被 PLC 停了就不起）
    CHECK(reassemblePolicyFor(ReassemblePath::SlavePush, true) == RP::KeepState);
}

// 20261029 ZJH 审核 A6-1：界面来源的重装（标定保存 / 撤销重做、改拍照位置表 / 卡槽、新建 / 删除装配工位）在产线忙（停止在等动作做完）时
// 20261029 ZJH 原来直接被拒、不记欠装：方案已经换了、工位一直用旧标定。现在记成欠装，忙一结束补装一次，保持原运行态（停止之后停在就绪）
TEST_CASE("Audit A6-1 line steps: a UI reassembly (calibration, table) while the line is busy is owed and done once the busy ends, staying stopped") {
    using quartz::app::ReassemblePath;
    LineRuntime rt;                 // 20261029 ZJH 被测运行时（假步骤，不接真装配器）
    int nAssemble = 0;              // 20261029 ZJH 装配了几次
    int nStart = 0;                 // 20261029 ZJH 起线了几次
    bool bStarted = false;          // 20261029 ZJH 假装配器在不在跑
    QString strBusyAction;          // 20261029 ZJH 非空 = 有装配动作在跑（优雅停止要等它）
    quartz::vision::LineSteps steps;   // 20261029 ZJH 假步骤：只记次数、维护「在跑」
    steps.fnAssemble = [&](QString*) { ++nAssemble; bStarted = false; return true; };   // 20261029 ZJH 装配：总是成、装完停着
    steps.fnStart = [&](bool, QString*) { ++nStart; bStarted = true; return true; };   // 20261029 ZJH 起：总是成
    steps.fnStop = [&] { bStarted = false; };                                          // 20261029 ZJH 停
    steps.fnStopForRebuild = [&] { bStarted = false; };                                // 20261029 ZJH 重装前的停
    steps.fnRelease = [&] { bStarted = false; };                                       // 20261029 ZJH 停机
    steps.fnStarted = [&] { return bStarted; };                                        // 20261029 ZJH 在不在跑
    steps.fnHasStations = [] { return true; };                                         // 20261029 ZJH 有工位
    steps.fnBusyAction = [&] { return strBusyAction; };                                // 20261029 ZJH 在跑的动作
    steps.fnQuiesce = [] {};                                                           // 20261029 ZJH 不接新命令（无事可做）
    rt.setSteps(steps);
    rt.setBusyPollMs(5);            // 20261029 ZJH 优雅停止查得勤一点（用例快）
    REQUIRE(rt.boot(true, nullptr));   // 20261029 ZJH 开机自动运行
    REQUIRE(rt.state() == LineState::Running);
    strBusyAction = QStringLiteral("装配1");   // 20261029 ZJH 有动作在跑
    bool bDone = false;             // 20261029 ZJH 停止回了没有
    rt.submit(LineCommand::Stop, LineCaller{LineSource::Ui, QStringLiteral("tester")}, LineArgs{}, [&bDone](const LineResult&) { bDone = true; });   // 20261029 ZJH 优雅停止：等动作做完
    REQUIRE(rt.busy());             // 20261029 ZJH 前提：此刻产线忙
    const int nAsm0 = nAssemble;    // 20261029 ZJH 之前的装配次数
    const int nStart0 = nStart;     // 20261029 ZJH 之前的起线次数
    QString strErr;                 // 20261029 ZJH 失败原因
    // 20261029 ZJH 这段测：忙时标定保存、改拍照位置表各来一次重装——都收下（记成欠装），不当场装
    INFO("reassemble error: " << strErr.toStdString());
    CHECK(quartz::app::reassembleFromUi(rt, ReassemblePath::Calibration, &strErr));   // 20261029 ZJH 标定保存后的重装
    CHECK(quartz::app::reassembleFromUi(rt, ReassemblePath::AsmTable, &strErr));      // 20261029 ZJH 改表后的重装
    CHECK(rt.reassemblyOwed());     // 20261029 ZJH 记成欠装（原来：拒、不记）
    CHECK(nAssemble == nAsm0);      // 20261029 ZJH 没当场装
    strBusyAction.clear();          // 20261029 ZJH 动作做完 → 停 → 补装
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();   // 20261029 ZJH 优雅停止的定时器与补装那一拍
        return bDone && !rt.reassemblyOwed();
    }, 3000));
    // 20261029 ZJH 这段测：补装了恰好一次（两次欠装合成一份），保持原运行态 = 停在就绪
    CHECK(nAssemble == nAsm0 + 1);  // 20261029 ZJH 补装一次
    CHECK(nStart == nStart0);       // 20261029 ZJH 没起线
    CHECK(rt.state() == LineState::Ready);   // 20261029 ZJH 停在就绪
}

// 20261029 ZJH 审核 P3c（P2e 报）：BV 导入的重装改走 reassembleFromUi，它得照传入——导入前产线在跑就装完起产线、停着就停着，对位不在全量重装里起（bStartAlign 假）
TEST_CASE("Audit P3c line steps: reassembleFromUi carries the BV import's run-after and align choice") {
    using quartz::app::ReassemblePath;
    LineRuntime rt;                 // 20261029 ZJH 被测运行时（假步骤，不接真装配器）
    int nStart = 0;                 // 20261029 ZJH 起线了几次
    bool bStarted = false;          // 20261029 ZJH 假装配器在不在跑
    bool bLastAlign = true;         // 20261029 ZJH 最近一次起线要不要起对位
    quartz::vision::LineSteps steps;   // 20261029 ZJH 假步骤：只记次数、维护「在跑」
    steps.fnAssemble = [&](QString*) { bStarted = false; return true; };                          // 20261029 ZJH 装配：总是成、装完停着
    steps.fnStart = [&](bool bAlign, QString*) { ++nStart; bLastAlign = bAlign; bStarted = true; return true; };   // 20261029 ZJH 起：记下对位起不起
    steps.fnStop = [&] { bStarted = false; };                                                    // 20261029 ZJH 停
    steps.fnStopForRebuild = [&] { bStarted = false; };                                          // 20261029 ZJH 重装前的停
    steps.fnRelease = [&] { bStarted = false; };                                                 // 20261029 ZJH 停机
    steps.fnStarted = [&] { return bStarted; };                                                  // 20261029 ZJH 在不在跑
    steps.fnHasStations = [] { return true; };                                                   // 20261029 ZJH 有工位
    steps.fnBusyAction = [] { return QString(); };                                               // 20261029 ZJH 没有在跑的动作
    steps.fnQuiesce = [] {};                                                                     // 20261029 ZJH 不接新命令（无事可做）
    rt.setSteps(steps);
    REQUIRE(rt.boot(false, nullptr));   // 20261029 ZJH 开机、停在就绪
    REQUIRE(rt.state() == LineState::Ready);
    QString strErr;                 // 20261029 ZJH 失败原因（这里不该失败）
    // 20261029 ZJH 这段测：导入前产线在跑（bRunAfter 真）——装完就起（此刻停着也起），对位留着停
    CHECK(quartz::app::reassembleFromUi(rt, ReassemblePath::BvImport, &strErr, true, false));
    CHECK(rt.state() == LineState::Running);   // 20261029 ZJH 起来了
    CHECK(nStart == 1);             // 20261029 ZJH 起了一次
    CHECK_FALSE(bLastAlign);        // 20261029 ZJH 对位没起
    // 20261029 ZJH 这段测：导入前产线停着（bRunAfter 假）——装完停着（此刻在跑也不再起）
    CHECK(quartz::app::reassembleFromUi(rt, ReassemblePath::BvImport, &strErr, false, false));
    CHECK(rt.state() == LineState::Ready);     // 20261029 ZJH 停在就绪
    CHECK(nStart == 1);             // 20261029 ZJH 没再起
}

TEST_CASE("Q13a review A-I4: the line steps wire a rebuild stop that is not the plain stop") {
    // 20261015 ZJH 重装 / 复位要用不急停对位的停（对位交给拆工位钩子）。用例夹具里没有对位引擎，两种停法的效果分不出来，
    // 这里只钉「接上了」——没接上时运行时退回普通的停（对位急停，在途 BV 指令不回复）
    LineRig rig;
    const quartz::vision::LineSteps steps = makeLineSteps(rig.deps);
    CHECK(static_cast<bool>(steps.fnStopForRebuild));
    CHECK(static_cast<bool>(steps.fnStop));
}

TEST_CASE("Q13a review B-I5: assembly refuses by name when the comm check reports a clash with the line control block") {
    LineRig rig;
    LineStepDeps deps = rig.deps;
    // 20261015 ZJH 组合根接的是控制服务的 checkCommConflict；这里注入一个报冲突的
    deps.fnCommCheck = [](const QJsonObject&, QString* pErr) {
        if (pErr) *pErr = QStringLiteral("serial COM3 clash");
        return false;
    };
    QString strErr;
    CHECK_FALSE(quartz::app::lineAssemble(deps, &strErr));
    CHECK(strErr.contains(QStringLiteral("COM3")));
    CHECK(rig.deps.pSa->stationNames().isEmpty());   // 20261015 ZJH 没装
}

// 20261018 ZJH Q13e-T3（设计 R1）：方案的 IO 设备是 IO 控制线那一台——不装、点名（开机、换型、重装都经这一步）
TEST_CASE("Q13e-T3 line steps: assembly refuses by name when the io check reports the IO control line's device") {
    LineRig rig;
    LineStepDeps deps = rig.deps;
    QJsonObject seen;   // 20261018 ZJH 交给检查的是不是方案的 io 段
    // 20261018 ZJH 组合根接的是 IO 控制线服务的 checkIoConflict；这里注入一个报冲突的
    deps.fnIoCheck = [&seen](const QJsonObject& io, QString* pErr) {
        seen = io;
        if (pErr) *pErr = QStringLiteral("IO1 is the line io device");
        return false;
    };
    deps.pSol->io = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{}}}}};
    QString strErr;
    CHECK_FALSE(quartz::app::lineAssemble(deps, &strErr));
    CHECK(strErr.contains(QStringLiteral("IO1 is the line io device")));
    CHECK(seen.contains(QStringLiteral("devices")));
    CHECK(rig.deps.pSa->stationNames().isEmpty());   // 20261018 ZJH 没装
}

// =====================================================================================
// 20261015 ZJH Q13d-T4 单次运行与迭代参数的组合根侧（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R2、R7、R10）
// =====================================================================================
namespace {

// 20261015 ZJH 引入 Q13d 用到的视觉内核类型短名（开放项、迭代参数、结果汇集器与收件人、结果记录与状态）
using quartz::vision::ExposeItem;
using quartz::vision::ExposeKind;
using quartz::vision::ExposeType;
using quartz::vision::LineIterParam;
using quartz::vision::LineResultHub;
using quartz::vision::LineResultInbox;
using quartz::vision::LineResultRecord;
using quartz::vision::LineResultState;

// 20261015 ZJH 模板算子注册表（按进程只加载一次）
quartz::vision::ToolRegistry& stepsRegistry() {
    static quartz::vision::ToolRegistry s_registry;  // 20261015 ZJH 进程内共用的工具注册表（装配器构造时要引用它，必须活到进程结束）
    static bool s_bLoaded = false;  // 20261015 ZJH 是否已加载过插件
    // 20261015 ZJH 第一次用才加载插件，之后直接复用
    if (!s_bLoaded) {
        quartz::vision::PluginHost host;  // 20261015 ZJH 插件宿主，只负责把工具插件登记进注册表
        // 20261015 ZJH 从程序目录下 plugins/tools 加载全部工具插件（工位流程里的 Template 节点要用）
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;  // 20261015 ZJH 记下已加载，免得重复加载
    }
    return s_registry;  // 20261015 ZJH 返回已加载好的注册表
}

// 20261015 ZJH 一个最小检测工位：一台模拟相机、一个模板节点
quartz::vision::StationDef inspStation(const QString& strName, const QString& strCam, quartz::vision::TriggerMode mode) {
    quartz::vision::StationDef def;  // 20261015 ZJH 要造的工位定义
    QString strErr;  // 20261015 ZJH 解析失败时的原因
    // 20261015 ZJH 从一段固定 JSON 解析出工位骨架（一个模板节点、无连线），解析失败直接判用例失败
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位", "cameras": ["Cam"],
        "trigger": {"mode": "Continuous", "timeoutMs": 1000},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 500},
        "flow": {"nodes": [{"name": "模板", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strName;  // 20261015 ZJH 覆盖成调用方要的工位名
    def.lstCameras = QStringList{strCam};  // 20261015 ZJH 覆盖成调用方指定的那一台相机
    def.trigger = mode;  // 20261015 ZJH 覆盖触发方式（连续 / 软触发）
    return def;  // 20261015 ZJH 返回造好的工位定义
}

// 20261015 ZJH 一项开放
ExposeItem stepItem(ExposeKind eKind, const char* szRef, const char* szName, ExposeType eType, int nSlot) {
    ExposeItem it;  // 20261015 ZJH 要拼出来的那一项
    it.eKind = eKind;  // 20261015 ZJH 种类：参数或结果
    it.strRef = QString::fromUtf8(szRef);  // 20261015 ZJH 节点里的参数 / 结果键
    it.strName = QString::fromUtf8(szName);  // 20261015 ZJH 对外显示的名字
    it.eType = eType;  // 20261015 ZJH 对外数据类型
    it.nSlot = nSlot;  // 20261015 ZJH 该类型里的位号
    return it;  // 20261015 ZJH 返回拼好的开放项
}

// 20261015 ZJH 收件箱
struct StepInbox : LineResultInbox {
    QMutex mutex;  // 20261015 ZJH 保护 vec（工位线程投、测试线程读）
    QVector<LineResultRecord> vec;  // 20261015 ZJH 按进箱顺序存收到的结果
    void deliver(const LineResultRecord& rec) override { QMutexLocker l(&mutex); vec.push_back(rec); }  // 20261015 ZJH 加锁追加一条
    int count() { QMutexLocker l(&mutex); return static_cast<int>(vec.size()); }  // 20261015 ZJH 加锁返回已收条数
    LineResultRecord at(int i) { QMutexLocker l(&mutex); return vec.at(i); }  // 20261015 ZJH 加锁返回第 i 条的副本（不交出引用，免得锁外被改）
};

// 20261015 ZJH 一套：汇集器（最先建、最后死）→ 装配器 → 方案（连续工位 + 软触发工位，各一台模拟相机）
struct InspRig {
    LineResultHub                     hub;                                  // 20261015 ZJH 汇集器
    std::shared_ptr<StepInbox>        pInbox = std::make_shared<StepInbox>();  // 20261015 ZJH 收件箱（汇集器只弱持有，夹具持有强引用）
    quartz::app::SolutionAssembler    assembler{stepsRegistry()};          // 20261015 ZJH 装配器
    quartz::vision::Solution          sol = quartz::vision::Solution::makeEmpty(QStringLiteral("单次运行"));  // 20261015 ZJH 被装配的方案（构造函数里加工位）
    quartz::vision::SimCameraConfig   cam;                                  // 20261015 ZJH 模拟相机模板
    LineStepDeps                      deps;                                 // 20261015 ZJH 步骤的依赖
    QStringList                       lstWarn;                              // 20261015 ZJH fnWarn

    InspRig() {  // 20261015 ZJH 构造：配模拟相机、建两个工位并开放参数 / 结果、接好步骤依赖
        REQUIRE(quartz::vision::HalconEngine::init(nullptr));  // 20261015 ZJH 先初始化 HALCON 引擎，模板节点要用
        cam.nWidth = 64;  // 20261015 ZJH 模拟图宽 64（软工位的宽度结果会读到它）
        cam.nHeight = 48;  // 20261015 ZJH 模拟图高 48，图小跑得快
        cam.dFps = 30.0;  // 20261015 ZJH 连续取流帧率 30
        cam.nPoolBlocks = 16;  // 20261015 ZJH 帧缓冲池 16 块
        // 20261015 ZJH 加两个工位：连续取流工位（相机 CamC）与软触发工位（相机 CamS）
        sol.stations.push_back(inspStation(QStringLiteral("连续"), QStringLiteral("CamC"), quartz::vision::TriggerMode::Continuous));
        sol.stations.push_back(inspStation(QStringLiteral("软"), QStringLiteral("CamS"), quartz::vision::TriggerMode::Software));
        // 20261015 ZJH 连续工位开放一项结果：通过（BOOL#0）
        quartz::vision::writeNodeExposes(*sol.station(QStringLiteral("连续"))->flow.node(QStringLiteral("模板")),
                                         {stepItem(ExposeKind::Result, "ok", "连续通过", ExposeType::Bool, 0)});
        // 20261015 ZJH 软工位开放一项结果宽度（DINT#0）与一项参数延时（DINT#0，参数与结果分区不撞）
        quartz::vision::writeNodeExposes(*sol.station(QStringLiteral("软"))->flow.node(QStringLiteral("模板")),
                                         {stepItem(ExposeKind::Result, "width", "宽度", ExposeType::DInt, 0),
                                          stepItem(ExposeKind::Param, "delayMs", "延时", ExposeType::DInt, 0)});
        hub.addInbox(pInbox);  // 20261015 ZJH 收件箱登记到汇集器
        deps.pSa = &assembler;  // 20261015 ZJH 步骤用这个装配器
        deps.pSol = &sol;  // 20261015 ZJH 步骤装配这个方案
        deps.pCamTemplate = &cam;  // 20261015 ZJH 缺相机时按这个模板建模拟相机
        deps.pResultHub = &hub;  // 20261015 ZJH 步骤把结果区清单与作业交给这个汇集器
        deps.fnWarn = [this](const QString& w) { lstWarn << w; };  // 20261015 ZJH 报警记进 lstWarn 供用例核对
    }
    ~InspRig() { assembler.stopAll(); }  // 20261015 ZJH 析构先停全部工位，免得工位线程在夹具成员死后还在跑
};

// 20261015 ZJH 下一条命令并等它完成（带来源与参数）
LineResult runWithArgs(LineRuntime& rt, LineCommand eCmd, LineSource eSrc, const LineArgs& args) {
    LineResult res;  // 20261015 ZJH 命令完成回调交回的结果
    bool bDone = false;  // 20261015 ZJH 回调是否已到
    // 20261015 ZJH 以 tester 身份、指定来源提交命令，完成时记下结果并置位
    rt.submit(eCmd, LineCaller{eSrc, QStringLiteral("tester")}, args, [&](const LineResult& r) {
        res = r;  // 20261015 ZJH 记下结果
        bDone = true;  // 20261015 ZJH 通知外面已完成
    });
    // 20261015 ZJH 一边转事件循环一边等回调，最多 15 秒，超时判用例失败
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();
        return bDone;
    }, 15000));
    return res;  // 20261015 ZJH 返回命令结果
}

}   // namespace

// 20261015 ZJH 出结果的工位：装配场景里只有装配工位与它的拍照位置工位——一个都不出（它们由装配引擎驱动）
TEST_CASE("Q13d-T4 line steps: assembly-driven stations are not job stations") {
    LineRig rig;  // 20261015 ZJH 装配场景的夹具（装配工位 + 拍照位置工位）
    QString strErr;  // 20261015 ZJH 装配失败原因
    REQUIRE_MESSAGE(quartz::app::lineAssemble(rig.deps, &strErr), strErr.toStdString());  // 20261015 ZJH 先装好
    // 20261015 ZJH 装出了工位，但没有一个算作业工位
    CHECK_FALSE(rig.deps.pSa->stationNames().isEmpty());
    CHECK(quartz::app::lineJobStations(rig.deps).isEmpty());
    rig.deps.pSa->stopAll();  // 20261015 ZJH 收尾停掉全部工位
}

// 20261015 ZJH 单次运行端到端（真装配器）：只起装配器、软触发工位戳一下、连续工位收第一帧 → 汇集器并一条 → 停回就绪；结果区清单按开放结果
TEST_CASE("Q13d-T4 line steps: a single job on a real assembler yields one merged result and stops the assembler") {
    InspRig rig;  // 20261015 ZJH 连续 + 软触发两工位的夹具
    LineRuntime rt;   // 20261015 ZJH 声明在夹具之后：先死
    rt.setSteps(makeLineSteps(rig.deps));  // 20261015 ZJH 运行时用真步骤（真装配器）
    rt.setResultHub(&rig.hub);  // 20261015 ZJH 运行时把作业交给夹具的汇集器
    QString strErr;  // 20261015 ZJH 开机失败原因
    // 20261015 ZJH 开机并确认到了就绪
    REQUIRE_MESSAGE(rt.boot(false, &strErr), strErr.toStdString());
    REQUIRE(rt.state() == LineState::Ready);
    // 20261015 ZJH 两个检测工位都是作业工位
    CHECK(quartz::app::lineJobStations(rig.deps) == QStringList({QStringLiteral("连续"), QStringLiteral("软")}));
    REQUIRE(rig.hub.layout().size() == 2);   // 20261015 ZJH 两项结果（参数不进）
    const LineResult res = runCmd(rt, LineCommand::StartSingleJob);  // 20261015 ZJH 发单次运行命令
    // 20261015 ZJH 命令被接受，分到作业号 1
    REQUIRE_MESSAGE(res.bOk, res.strWhy.toStdString());
    CHECK(rt.runningJobId() == 1);
    // 20261015 ZJH 等这一单跑完、运行时自己回到就绪（最多 10 秒）
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();
        return rt.state() == LineState::Ready;
    }, 10000));
    CHECK_FALSE(rig.assembler.started());  // 20261015 ZJH 单次跑完装配器已停
    // 20261015 ZJH 收件箱恰好一条已完成的合并结果，两项值都有效
    REQUIRE(rig.pInbox->count() == 1);
    const LineResultRecord r = rig.pInbox->at(0);  // 20261015 ZJH 取出那一条
    CHECK(r.eState == LineResultState::Completed);
    REQUIRE(r.vecValues.size() == 2);
    CHECK((r.vecValues[0].nFlags & quartz::vision::exposeflag::kValid) != 0);
    CHECK((r.vecValues[1].nFlags & quartz::vision::exposeflag::kValid) != 0);
    CHECK(r.vecValues[1].value.toInt() == 64);   // 20261015 ZJH 软工位的宽度
    // 20261015 ZJH 开放标记改了：装配器的监听重算清单（不重装）
    QVector<ExposeItem> vecC = quartz::vision::readNodeExposes(*rig.sol.station(QStringLiteral("连续"))->flow.node(QStringLiteral("模板")));
    vecC.push_back(stepItem(ExposeKind::Result, "width", "连续宽度", ExposeType::DInt, 1));  // 20261015 ZJH 连续工位多开放一项结果（DINT#1，不撞位）
    // 20261015 ZJH 经方案的正式入口改开放标记，触发监听
    REQUIRE_MESSAGE(rig.sol.setNodeExposes(QStringLiteral("连续"), QStringLiteral("模板"), vecC, &stepsRegistry(), &strErr), strErr.toStdString());
    CHECK(rig.hub.layout().size() == 3);  // 20261015 ZJH 清单随之变成三项
}

// 20261015 ZJH 迭代参数整组核：对上开放参数才设（会话覆盖）；对不上 / 类型不对 / 超范围（不钳）整组不用、全部清掉；空组清掉
TEST_CASE("Q13d-T4 line steps: iteration parameters map to exposed parameters and are refused as a whole when anything is off") {
    InspRig rig;  // 20261015 ZJH 连续 + 软触发两工位的夹具
    QString strErr;  // 20261015 ZJH 装配失败原因
    REQUIRE_MESSAGE(quartz::app::lineAssemble(rig.deps, &strErr), strErr.toStdString());  // 20261015 ZJH 先装好，才有运行器可设会话覆盖
    quartz::vision::StationRunner* pRunner = rig.assembler.runner(QStringLiteral("软"));  // 20261015 ZJH 软工位的运行器（延时参数开放在它的模板节点上）
    REQUIRE(pRunner);  // 20261015 ZJH 必须拿得到
    const auto iter = [](ExposeType e, int nSlot, const QVariant& v) {   // 20261015 ZJH 一项迭代参数
        LineIterParam p;  // 20261015 ZJH 要拼出来的迭代参数
        p.eType = e;  // 20261015 ZJH 类型
        p.nSlot = nSlot;  // 20261015 ZJH 位号
        p.value = v;  // 20261015 ZJH 值
        return p;  // 20261015 ZJH 返回拼好的一项
    };
    QString strWhy;  // 20261015 ZJH 拒绝原因
    // 20261015 ZJH 正常：DINT#0 = 20 对上延时参数，设成一项会话覆盖 delayMs = 20
    REQUIRE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20)}, &strWhy));
    REQUIRE(pRunner->sessionOverrides().size() == 1);
    CHECK(pRunner->sessionOverrides()[0].strKey == QStringLiteral("delayMs"));
    CHECK(pRunner->sessionOverrides()[0].value.toInt() == 20);
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 3, 5)}, &strWhy));   // 20261015 ZJH 没有 DINT#3
    CHECK(strWhy.contains(QStringLiteral("DINT#3")));
    CHECK(pRunner->sessionOverrides().isEmpty());   // 20261015 ZJH 整组不用：清掉
    REQUIRE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20)}, &strWhy));  // 20261015 ZJH 先恢复一项覆盖，下面才看得出「清掉」
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 5000)}, &strWhy));   // 20261015 ZJH 超 1000：拒（不钳）
    // 20261015 ZJH Q13d 评审 B-M5：核步骤自己那句（「= 5000 超出范围」）——只核「超出范围」会被运行器那道兜底的报错同样满足
    CHECK(strWhy.contains(QStringLiteral("= 5000 超出范围")));
    CHECK(pRunner->sessionOverrides().isEmpty());  // 20261015 ZJH 拒了也清掉
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, -1)}, &strWhy));   // 20261015 ZJH 下限同样不钳（规格最小 0）
    CHECK(strWhy.contains(QStringLiteral("= -1 超出范围")));
    REQUIRE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20)}, &strWhy));  // 20261015 ZJH 再恢复一项覆盖
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::Real, 0, 1.0)}, &strWhy));   // 20261015 ZJH 类型对不上：没有 REAL#0 参数
    CHECK(strWhy.contains(QStringLiteral("REAL#0")));   // 20261015 ZJH Q13d 评审 B-M6：核原因与清掉
    CHECK(pRunner->sessionOverrides().isEmpty());
    REQUIRE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20)}, &strWhy));  // 20261015 ZJH 再恢复一项覆盖
    REQUIRE(quartz::app::lineSetIterParams(rig.deps, {}, &strWhy));   // 20261015 ZJH 空组：清掉
    CHECK(pRunner->sessionOverrides().isEmpty());
}

// 20261015 ZJH Q13d 评审 B-I1（设计 R2）：两个软触发工位共用一台相机——一单只戳一次（一帧扇给两个已上膛的工位），两工位都出记录、并成一条
TEST_CASE("Q13d review line steps: stations sharing a software-trigger camera are fired once per single job") {
    InspRig rig;  // 20261015 ZJH 连续 + 软触发两工位的夹具
    rig.sol.stations.push_back(inspStation(QStringLiteral("软2"), QStringLiteral("CamS"), quartz::vision::TriggerMode::Software));   // 20261015 ZJH 与「软」共用 CamS
    LineRuntime rt;   // 20261015 ZJH 声明在夹具之后：先死
    rt.setSteps(makeLineSteps(rig.deps));  // 20261015 ZJH 运行时用真步骤
    rt.setResultHub(&rig.hub);  // 20261015 ZJH 作业交给夹具的汇集器
    QString strErr;  // 20261015 ZJH 开机失败原因
    REQUIRE_MESSAGE(rt.boot(false, &strErr), strErr.toStdString());  // 20261015 ZJH 开机（会装配三个工位）
    REQUIRE(quartz::app::lineJobStations(rig.deps).contains(QStringLiteral("软2")));  // 20261015 ZJH 软2 也是作业工位
    auto* pCam = dynamic_cast<quartz::vision::SimCamera*>(rig.assembler.camera(QStringLiteral("CamS")));   // 20261015 ZJH stopAll 只停取流、相机对象还在
    REQUIRE(pCam);  // 20261015 ZJH 必须是模拟相机，才能数出帧数
    const quint64 nFrames0 = pCam->framesProduced();   // 20261015 ZJH 之前出过几帧
    const LineResult res = runCmd(rt, LineCommand::StartSingleJob);  // 20261015 ZJH 发单次运行命令
    REQUIRE_MESSAGE(res.bOk, res.strWhy.toStdString());  // 20261015 ZJH 命令被接受
    // 20261015 ZJH 等这一单跑完回到就绪（最多 10 秒）
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();
        return rt.state() == LineState::Ready;
    }, 10000));
    CHECK(pCam->framesProduced() - nFrames0 == 1);   // 20261015 ZJH 只戳了一次（原来逐工位戳：2）
    REQUIRE(rig.pInbox->count() == 1);  // 20261015 ZJH 三个工位并成一条
    CHECK(rig.pInbox->at(0).eState == LineResultState::Completed);   // 20261015 ZJH 两个工位都认到了那一帧
}

// 20261015 ZJH Q13d 评审 A-M5 / A-M9 / A-M4：撞位的开放参数整组拒并点名；坏 UTF-8 的文字整组拒；REAL 按单精度最短十进制设（0.1f → 0.1，不是 0.100000001…）
TEST_CASE("Q13d review line steps: iteration parameters refuse collided exposes and broken text, and REAL keeps the decimal the PLC wrote") {
    InspRig rig;  // 20261015 ZJH 连续 + 软触发两工位的夹具
    const auto iter = [](ExposeType e, int nSlot, const QVariant& v) {   // 20261015 ZJH 一项迭代参数
        LineIterParam p;  // 20261015 ZJH 要拼出来的迭代参数
        p.eType = e;  // 20261015 ZJH 类型
        p.nSlot = nSlot;  // 20261015 ZJH 位号
        p.value = v;  // 20261015 ZJH 值
        return p;  // 20261015 ZJH 返回拼好的一项
    };
    // 20261015 ZJH A-M4：单精度按最短十进制转 double——精确相等（直接加宽是 0.10000000149… / 0.30000001192…）
    CHECK(quartz::app::iterRealValue(0.1f) == 0.1);
    CHECK(quartz::app::iterRealValue(0.3f) == 0.3);
    CHECK(quartz::app::iterRealValue(-2.5f) == -2.5);
    CHECK(static_cast<double>(0.3f) != 0.3);   // 20261015 ZJH 对照：直接加宽确实不等
    QString strErr;  // 20261015 ZJH 装配失败原因
    REQUIRE_MESSAGE(quartz::app::lineAssemble(rig.deps, &strErr), strErr.toStdString());  // 20261015 ZJH 先装好
    quartz::vision::StationRunner* pRunner = rig.assembler.runner(QStringLiteral("软"));  // 20261015 ZJH 软工位运行器，看会话覆盖
    REQUIRE(pRunner);  // 20261015 ZJH 必须拿得到
    QString strWhy;  // 20261015 ZJH 拒绝原因
    // 20261015 ZJH 先设上一项覆盖，下面才看得出拒绝时「清掉」
    REQUIRE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20)}, &strWhy));
    REQUIRE(pRunner->sessionOverrides().size() == 1);
    // 20261015 ZJH A-M9：STRING 解码时认出不是合法 UTF-8（值无效）——整组拒、点名、会话覆盖清掉
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20), iter(ExposeType::String, 0, QVariant())}, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("UTF-8")));
    CHECK(pRunner->sessionOverrides().isEmpty());
    // 20261015 ZJH A-M5：另一个工位也有一项参数开放在 DINT#0（手改文件留下的撞位）——落在哪一项说不准：整组拒、点名
    quartz::vision::writeNodeExposes(*rig.sol.station(QStringLiteral("连续"))->flow.node(QStringLiteral("模板")),
                                     {stepItem(ExposeKind::Result, "ok", "连续通过", ExposeType::Bool, 0),
                                      stepItem(ExposeKind::Param, "delayMs", "撞位延时", ExposeType::DInt, 0)});
    // 20261015 ZJH 写 DINT#0：撞位说不准落哪项 → 整组拒、原因点名「有问题」、覆盖清空
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {iter(ExposeType::DInt, 0, 20)}, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("有问题")));
    CHECK(pRunner->sessionOverrides().isEmpty());
    rig.assembler.stopAll();  // 20261015 ZJH 收尾停掉全部工位
}

// 20261015 ZJH 结果区清单去掉有问题的开放结果并报警（手改文件留下的撞位）
TEST_CASE("Q13d-T4 line steps: problem exposes are left out of the result area with a warning") {
    InspRig rig;  // 20261015 ZJH 连续 + 软触发两工位的夹具
    // 20261015 ZJH 绕过方案入口直接改连续工位的开放标记，造出与软工位「宽度」撞位的结果
    quartz::vision::writeNodeExposes(*rig.sol.station(QStringLiteral("连续"))->flow.node(QStringLiteral("模板")),
                                     {stepItem(ExposeKind::Result, "ok", "连续通过", ExposeType::Bool, 0),
                                      stepItem(ExposeKind::Result, "width", "撞位宽度", ExposeType::DInt, 0)});   // 20261015 ZJH 与「宽度」撞 DINT#0
    QString strErr;  // 20261015 ZJH 装配失败原因
    REQUIRE_MESSAGE(quartz::app::lineAssemble(rig.deps, &strErr), strErr.toStdString());  // 20261015 ZJH 装配照常成功（撞位只报警不拦装配）
    // 20261015 ZJH 清单只剩两项、报警恰好一条
    CHECK(rig.hub.layout().size() == 2);
    REQUIRE(rig.lstWarn.size() == 1);
    CHECK(rig.lstWarn.first().contains(QStringLiteral("撞位宽度")));   // 20261015 ZJH Q13d 评审 B-M7：点名的是后加撞位的那一项（只核「宽度」两项都满足）
}
// 20261015 ZJH Q13d 变异 P02 / P11：记录工位不参与单次运行；NaN 的 REAL 迭代参数整组拒（先于对位）
TEST_CASE("Q13d review line steps: record stations do not take part and a NaN REAL is refused") {
    InspRig rig;
    quartz::vision::StationDef rec = inspStation(QStringLiteral("记录"), QStringLiteral("CamR"), quartz::vision::TriggerMode::Software);
    rec.extra.insert(QLatin1String(quartz::assembly::kRecordOwnerKey), QStringLiteral("某装配工位"));   // 20261015 ZJH 跟着拍照位置的记录工位
    rig.sol.stations.push_back(rec);
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::lineAssemble(rig.deps, &strErr), strErr.toStdString());
    REQUIRE(rig.assembler.stationNames().contains(QStringLiteral("记录")));
    CHECK_FALSE(quartz::app::lineJobStations(rig.deps).contains(QStringLiteral("记录")));   // 20261015 ZJH P02
    LineIterParam p;   // 20261015 ZJH REAL#0 = NaN
    p.eType = ExposeType::Real;
    p.nSlot = 0;
    p.value = QVariant(std::numeric_limits<float>::quiet_NaN());
    QString strWhy;
    CHECK_FALSE(quartz::app::lineSetIterParams(rig.deps, {p}, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("不是有效的数")));   // 20261015 ZJH P11
    rig.assembler.stopAll();
}

// 20261018 ZJH Q13f-T3（设计 docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md R1、R2）：从机链路随装配起、停线只关门、停机拆掉
TEST_CASE("Q13f-T3 line steps: a slave's link comes up with the assembly, stays up through a stop with the gate closed, opens the gate on start and goes down on release") {
    LineRig rig;
    quartz::app::LinkAssembler link;   // 20261018 ZJH 被测的主从接线（声明在步骤依赖之后、先死：链路线程先停）
    LineStepDeps deps = rig.deps;
    deps.pLink = &link;
    quint16 nPort = 0;   // 20261018 ZJH 空闲端口（绑 0 问出来再放掉）
    {
        QTcpServer srv;
        REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
        nPort = srv.serverPort();
    }
    deps.pSol->link = QJsonObject{{QStringLiteral("role"), QStringLiteral("slave")}, {QStringLiteral("listenPort"), static_cast<int>(nPort)}};
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::lineAssemble(deps, &strErr), strErr.toStdString());
    CHECK(link.endpointRunning());        // 20261018 ZJH 装配上就在（停着的从机主机也连得上）
    CHECK_FALSE(link.stationsOpen());     // 20261018 ZJH 门关着
    // 20261019 ZJH Q13f 评审 B-I2：装配器起来的那一刻门还关着（全部起来才开）——原来起链路那一步就开了门
    int nOpenAtStartAll = -1;             // 20261019 ZJH 装配器起的那一刻门开没开（-1 = 钩子没被调）
    deps.pSa->setBeforeStartHook([&link, &nOpenAtStartAll] { nOpenAtStartAll = link.stationsOpen() ? 1 : 0; });
    REQUIRE_MESSAGE(quartz::app::lineStart(deps, true, &strErr), strErr.toStdString());
    deps.pSa->setBeforeStartHook({});     // 20261019 ZJH 摘掉（捕获的是本用例的局部变量）
    CHECK(nOpenAtStartAll == 0);
    CHECK(link.stationsOpen());           // 20261018 ZJH 起线开门
    quartz::app::lineStop(deps);
    CHECK(link.endpointRunning());        // 20261018 ZJH 停止不停链路
    CHECK_FALSE(link.stationsOpen());
    quartz::app::lineRelease(deps);
    CHECK_FALSE(link.endpointRunning());  // 20261018 ZJH 停机拆掉
}

// 20261018 ZJH Q13f-T4（设计 R6）：组合根的步骤接上了「离开连续运行之前带从机停」
TEST_CASE("Q13f-T4 line steps: the leave-running hook is wired") {
    LineRig rig;
    const quartz::vision::LineSteps steps = makeLineSteps(rig.deps);
    CHECK(static_cast<bool>(steps.fnLeaveRunning));
    steps.fnLeaveRunning();   // 20261018 ZJH 没有主从链路：什么都不做、不崩
}

// 20261019 ZJH Q13f 评审 B-I2：从机起线失败（方案通道的端口被占，装配器起不来）——门一直关着、链路还在（取舍 T3 原来没有用例）
TEST_CASE("Q13f review line steps: a slave whose start fails keeps the station gate closed and its link up") {
    LineRig rig;
    quartz::app::LinkAssembler link;   // 20261019 ZJH 被测（声明在夹具之后、先死：链路线程先停）
    LineStepDeps deps = rig.deps;
    deps.pLink = &link;
    quint16 nPort = 0;   // 20261019 ZJH 主从监听端口
    {
        QTcpServer srv;
        REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
        nPort = srv.serverPort();
    }
    QTcpServer blocker;   // 20261019 ZJH 占住一个端口：方案里的从站通道监听不上 → 装配器起线失败
    REQUIRE(blocker.listen(QHostAddress::Any, 0));
    QJsonObject comm = deps.pSol->comm;   // 20261019 ZJH 方案通道段加一条从站通道
    QJsonArray arrChannels = comm.value(QStringLiteral("channels")).toArray();
    arrChannels.append(QJsonObject{
        {QStringLiteral("name"), QStringLiteral("占口")},
        {QStringLiteral("kind"), QStringLiteral("slave")},
        {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpServer")}, {QStringLiteral("port"), static_cast<int>(blocker.serverPort())}}},
        {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}, {QStringLiteral("unitId"), 1}}},
        {QStringLiteral("registerSize"), 16}});
    comm.insert(QStringLiteral("channels"), arrChannels);
    deps.pSol->comm = comm;
    deps.pSol->link = QJsonObject{{QStringLiteral("role"), QStringLiteral("slave")}, {QStringLiteral("listenPort"), static_cast<int>(nPort)}};
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::lineAssemble(deps, &strErr), strErr.toStdString());
    CHECK_FALSE(quartz::app::lineStart(deps, true, &strErr));
    CHECK_FALSE(link.stationsOpen());   // 20261019 ZJH 门一直关着
    CHECK(link.endpointRunning());      // 20261019 ZJH 链路还在（停着的从机主机照样连得上）
    quartz::app::lineRelease(deps);
}

// 20261019 ZJH Q13f 评审 B 变异 #26 / #27（设计 R1）：主机链路照旧跟着主机产线——装配时不起、起线起、停线停
TEST_CASE("Q13f review line steps: a master's link is not up after assembly, comes up on start and goes down on stop") {
    LineRig rig;
    quartz::app::LinkAssembler link;   // 20261019 ZJH 被测
    LineStepDeps deps = rig.deps;
    deps.pLink = &link;
    quint16 nPort = 0;   // 20261019 ZJH 一台不在听的从机（主机链路退避重连，不挡起线）
    {
        QTcpServer srv;
        REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
        nPort = srv.serverPort();
    }
    const QJsonObject slave{{QStringLiteral("name"), QStringLiteral("从机A")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), static_cast<int>(nPort)}};
    deps.pSol->link = QJsonObject{{QStringLiteral("role"), QStringLiteral("master")}, {QStringLiteral("slaves"), QJsonArray{slave}}};
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::lineAssemble(deps, &strErr), strErr.toStdString());
    CHECK_FALSE(link.endpointRunning());   // 20261019 ZJH 装配时不起（主机链路常驻的话，HC9 件号基准会取到上一轮的件号）
    REQUIRE_MESSAGE(quartz::app::lineStart(deps, true, &strErr), strErr.toStdString());
    CHECK(link.endpointRunning());         // 20261019 ZJH 起线起
    quartz::app::lineStop(deps);
    CHECK_FALSE(link.endpointRunning());   // 20261019 ZJH 停线停
}

// 20261026 ZJH P2-e1 评审 I1：方案带主从时本机不判整线（主机有自己的整线判定）——参与工位为空；没有主从时装配工位照算
TEST_CASE("P2-e1 line steps: with a master/slave link in the solution the line verdict has no participants; without it the assembly station participates") {
    {
        LineRig rig;   // 20261026 ZJH 没有主从
        quartz::vision::LineVerdictHub hub;   // 20261026 ZJH 被测的整线判定
        LineStepDeps deps = rig.deps;
        deps.pLineVerdict = &hub;
        QString strErr;
        REQUIRE_MESSAGE(quartz::app::lineAssemble(deps, &strErr), strErr.toStdString());
        CHECK_FALSE(hub.stations().isEmpty());   // 20261026 ZJH 装配工位（软触发）算
        deps.pSa->stopAll();
    }
    LineRig rig;   // 20261026 ZJH 主机
    quartz::app::LinkAssembler link;
    quartz::vision::LineVerdictHub hub;
    LineStepDeps deps = rig.deps;
    deps.pLink = &link;
    deps.pLineVerdict = &hub;
    quint16 nPort = 0;   // 20261026 ZJH 一台不在听的从机（同上一条）
    {
        QTcpServer srv;
        REQUIRE(srv.listen(QHostAddress::LocalHost, 0));
        nPort = srv.serverPort();
    }
    const QJsonObject slave{{QStringLiteral("name"), QStringLiteral("从机A")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")}, {QStringLiteral("port"), static_cast<int>(nPort)}};
    deps.pSol->link = QJsonObject{{QStringLiteral("role"), QStringLiteral("master")}, {QStringLiteral("slaves"), QJsonArray{slave}}};
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::lineAssemble(deps, &strErr), strErr.toStdString());
    CHECK(hub.stations().isEmpty());   // 20261026 ZJH 主从：本机不判
    REQUIRE_MESSAGE(quartz::app::lineStart(deps, true, &strErr), strErr.toStdString());
    CHECK(hub.stations().isEmpty());   // 20261026 ZJH 开线也不判
    quartz::app::lineStop(deps);
}

// 20261019 ZJH Q13f 评审 B-I5：主机的控制动作 → 本机产线命令（原来写在 main 里，Stop 映射成 Abort、SwitchProduct 回成功都照不出）
TEST_CASE("Q13f review line steps: the master's Start and Stop map to a continuous start and a graceful stop; SwitchProduct and unknown actions are refused") {
    LineCommand eCmd = LineCommand::None;   // 20261019 ZJH 映射出来的命令
    QString strWhy;                         // 20261019 ZJH 拒的原因
    CHECK(quartz::app::slaveControlCommand(QStringLiteral("Start"), &eCmd, &strWhy));
    CHECK(eCmd == LineCommand::StartContinuous);
    CHECK(quartz::app::slaveControlCommand(QStringLiteral("Stop"), &eCmd, &strWhy));
    CHECK(eCmd == LineCommand::Stop);       // 20261019 ZJH 优雅停止，不是中止
    eCmd = LineCommand::None;
    CHECK_FALSE(quartz::app::slaveControlCommand(QStringLiteral("SwitchProduct"), &eCmd, &strWhy));
    CHECK(eCmd == LineCommand::None);       // 20261019 ZJH 拒的不动命令
    CHECK(strWhy.contains(QStringLiteral("配方")));
    CHECK_FALSE(quartz::app::slaveControlCommand(QStringLiteral("Bogus"), &eCmd, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("Bogus")));
}

// 20261026 ZJH P2-e1（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-4）：整线判定挂在记录扇出上——装配后按方案定参与工位（连续采集的不算），
// 单次运行按这一单的参与工位清零；两个软触发工位各一条凑成一件
TEST_CASE("P2-e1 line steps: the line verdict hub takes the triggered stations on assembly and a single job judges the part from both soft stations' records") {
    quartz::vision::LineVerdictHub verdict;   // 20261026 ZJH 声明在夹具之前：最后死（工位线程的扇出拿着它的指针）
    QMutex mutexGot;                           // 20261026 ZJH 收件在工位线程上
    std::vector<quartz::vision::LineVerdict> vecGot;   // 20261026 ZJH 收到的结论
    verdict.setVerdictFn([&](const quartz::vision::LineVerdict& v, quint64, quint64) {
        QMutexLocker l(&mutexGot);
        vecGot.push_back(v);
    });
    InspRig rig;   // 20261026 ZJH 连续 + 软触发两工位，再加一个软触发工位
    rig.sol.stations.push_back(inspStation(QStringLiteral("软2"), QStringLiteral("CamS2"), quartz::vision::TriggerMode::Software));
    rig.deps.pLineVerdict = &verdict;
    LineRuntime rt;   // 20261026 ZJH 声明在夹具之后：先死
    rt.setSteps(makeLineSteps(rig.deps));
    rt.setResultHub(&rig.hub);
    QString strErr;
    REQUIRE_MESSAGE(rt.boot(false, &strErr), strErr.toStdString());
    REQUIRE(rt.state() == LineState::Ready);
    CHECK(verdict.stations() == (QStringList{QStringLiteral("软"), QStringLiteral("软2")}));   // 20261026 ZJH 连续采集的不算
    quartz::vision::RunRecord recStray;   // 20261026 ZJH 单次运行之前留着的半截件（单次运行换段要把它清掉）
    recStray.strStation = QStringLiteral("软2");
    recStray.nPartNo = 777;
    recStray.bOk = true;
    verdict.onRecord(recStray, 0);
    REQUIRE(verdict.pendingCount() == 1);
    const quint64 nGenBoot = verdict.generation();   // 20261026 ZJH 装配那一段
    const LineResult res = runCmd(rt, LineCommand::StartSingleJob);
    REQUIRE_MESSAGE(res.bOk, res.strWhy.toStdString());
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();
        return rt.state() == LineState::Ready;
    }, 10000));
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();
        QMutexLocker l(&mutexGot);
        return !vecGot.empty();
    }, 5000));
    std::vector<quartz::vision::LineVerdict> vecCopy;   // 20261026 ZJH 锁内拷出来（不拿着锁去析构夹具：停工位时扇出可能还要这把锁）
    {
        QMutexLocker l(&mutexGot);
        vecCopy = vecGot;
    }
    REQUIRE(vecCopy.size() == 1);
    CHECK(vecCopy[0].lstMissing.isEmpty());   // 20261026 ZJH 两个工位都到了
    CHECK(vecCopy[0].nGeneration == nGenBoot + 1);   // 20261026 ZJH 单次运行开了新的一段（塞进去的半截件不在这一段里）
    CHECK(verdict.totalCount() == 1);
    CHECK(verdict.pendingCount() == 0);
    // 20261026 ZJH 开线：整线判定清零（累计从头算）
    const LineResult resRun = runCmd(rt, LineCommand::StartContinuous);
    REQUIRE_MESSAGE(resRun.bOk, resRun.strWhy.toStdString());
    CHECK(verdict.totalCount() == 0);
    CHECK(verdict.stations() == (QStringList{QStringLiteral("软"), QStringLiteral("软2")}));
    // 20261026 ZJH 评审 I6：停线——在等的半截件作废（不再被定时器判成「缺 X」）
    quartz::vision::RunRecord recHalf;   // 20261026 ZJH 只有「软」交了的一件
    recHalf.strStation = QStringLiteral("软");
    recHalf.nPartNo = 999;
    recHalf.bOk = true;
    verdict.onRecord(recHalf, 0);
    CHECK(verdict.pendingCount() == 1);
    const LineResult resStop = runCmd(rt, LineCommand::Stop);
    CHECK_MESSAGE(resStop.bOk, resStop.strWhy.toStdString());
    REQUIRE(quartz::test::asmWaitFor([&] {
        QCoreApplication::processEvents();
        return rt.state() == LineState::Ready;
    }, 10000));
    CHECK(verdict.pendingCount() == 0);
    CHECK(verdict.totalCount() == 0);   // 20261026 ZJH 没判（累计还是开线后的 0）
}
