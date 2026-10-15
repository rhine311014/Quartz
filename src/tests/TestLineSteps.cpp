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

#include <QJsonObject>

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
