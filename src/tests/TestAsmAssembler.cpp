// 20261010 ZJH Q1-11 组合根、虚拟场景与图像级端到端（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §1 验收 1、§7）。
//
// 整条链和真机一样走图像：虚拟场景按平台位姿画 PNG → 模拟相机文件夹回放 → 位置工位里的粗定位节点（参考图训练的模板）定位 →
// 装配工位主干（触发中枢下发动作）→ 闭环对位驱动仿真平台 → 平台到位后场景重画 → 复检。
// 压舱：N = 1 / 2 / 4，每点一台相机管目标与对象两个位置，放偏 (0.2, −0.15, 0.5°)：全流程一轮收敛，平台真到位（< 0.005 mm）、复检残差 < 0.005 mm；
// N ≥ 2 角度 < 0.005°；N = 1 只有一颗 60 px 的小 Mark 定角，角度判 0.1°（单点装配要用大 Mark，见台账裁定）。
// 另：主干被改过的方案装配期点名拒绝；PLC 命令字经 FakePlc（真 TCP 通道）走完一轮。
#include <doctest/doctest.h>
#include "AsmPlcCodec.h"          // 地址表
#include "AsmToolRegistry.h"      // 注册内置工具
#include "AsmTrunk.h"             // 主干生成、位置工位
#include "AssemblyAssembler.h"    // 被测：组合根
#include "BvRoughModel.h"         // 粗定位模板参数（位置工位的 Mark 节点）
#include "FakePlc.h"              // PLC 命令字端到端
#include "PluginHost.h"           // 插件（图像源、粗定位、条件）
#include "SimCamera.h"            // SimCameraConfig
#include "SolutionAssembler.h"    // 装配器
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <cmath>
#include <functional>
#include <memory>
#include <string>

using namespace quartz::assembly;
using quartz::app::AssemblyAssembler;
using quartz::app::SolutionAssembler;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

// 20261010 ZJH 等条件成立
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(10);
    }
    return fn();
}

// 20261010 ZJH 一套图像级装配场景：方案（装配工位 + 位置工位 + 模拟相机）、注册表、组合根
struct ImageRig {
    QTemporaryDir tmp;                                   // 20261010 ZJH 一次性根（场景图、引擎变量、标定都在里面）
    QString strRoot;                                     // 20261010 ZJH 配方根
    std::shared_ptr<AsmRuntimeDirectory> pDir = std::make_shared<AsmRuntimeDirectory>();
    quartz::vision::ToolRegistry registry;               // 20261010 ZJH 插件 + 内置工具
    Solution sol = Solution::makeEmpty(QStringLiteral("图像级装配"));
    AssemblyDef def;                                     // 20261010 ZJH 装配定义
    std::unique_ptr<SolutionAssembler> pSa;              // 20261010 ZJH 装配器（先建后拆：组合根在它之后析构）
    std::unique_ptr<AssemblyAssembler> pAsm;             // 20261010 ZJH 组合根

    explicit ImageRig(int nPoints, bool bPlc = false, quint16 nPlcPort = 0) {
        REQUIRE(tmp.isValid());
        strRoot = tmp.path() + QStringLiteral("/recipes");
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        QString strErr;
        REQUIRE(registerAssemblyTools(registry, pDir, &strErr));
        // 20261010 ZJH 场景：点 p 的目标在矩形四角，相机 p 对着它（640 × 480、0.02 mm/px、各装歪一点）
        static const double s_arr[4][2] = {{-30, -20}, {30, -20}, {30, 20}, {-30, 20}};
        QJsonArray arrCam, arrPt;
        for (int p = 1; p <= nPoints; ++p) {
            const QString strCam = QStringLiteral("相机%1").arg(p);
            arrCam.append(QJsonObject{{QStringLiteral("name"), strCam}, {QStringLiteral("folder"), strRoot + QStringLiteral("/scene/") + strCam},
                                      {QStringLiteral("width"), 640}, {QStringLiteral("height"), 480}, {QStringLiteral("scale"), 0.02},
                                      {QStringLiteral("rotDeg"), 0.3 * p - 0.5}, {QStringLiteral("centerX"), s_arr[p - 1][0]}, {QStringLiteral("centerY"), s_arr[p - 1][1]}});
            arrPt.append(QJsonObject{{QStringLiteral("point"), p}, {QStringLiteral("camera"), strCam}, {QStringLiteral("x"), s_arr[p - 1][0]}, {QStringLiteral("y"), s_arr[p - 1][1]}});
            sol.cameras.insert(strCam, QJsonObject{{QStringLiteral("folder"), strRoot + QStringLiteral("/scene/") + strCam}, {QStringLiteral("loop"), true}});
            for (bool bTarget : {true, false}) {
                AsmPosition pos;
                pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
                pos.strCamera = strCam;
                pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
                pos.nPoint = p;
                def.vecPositions.push_back(pos);
            }
        }
        QJsonObject scene{{QStringLiteral("cameras"), arrCam}, {QStringLiteral("points"), arrPt},
                          {QStringLiteral("partError"), QJsonObject{{QStringLiteral("x"), 0.2}, {QStringLiteral("y"), -0.15}, {QStringLiteral("d"), 0.5}}},
                          {QStringLiteral("refDir"), QStringLiteral("scene/ref")}, {QStringLiteral("autoCalib"), true}};
        def.motion.eKind = AsmMotionKind::Sim;
        def.motion.sim.scene = scene;
        if (bPlc) {
            def.plc.bEnabled = true;
            def.plc.strChannel = QStringLiteral("PLC1");
            def.plc.nBase = 100;
            def.plc.nPollMs = 5;
            sol.comm = QJsonObject{{QStringLiteral("channels"), QJsonArray{QJsonObject{
                {QStringLiteral("name"), QStringLiteral("PLC1")},
                {QStringLiteral("kind"), QStringLiteral("master")},
                {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                          {QStringLiteral("port"), static_cast<int>(nPlcPort)}, {QStringLiteral("connectTimeoutMs"), 1000}}},
                {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}, {QStringLiteral("unitId"), 1}}},
                {QStringLiteral("requestTimeoutMs"), 800}, {QStringLiteral("reconnectIntervalMs"), 200}}}}};
        }
        // 20261010 ZJH 装配工位 + 位置工位（主干、位置工位都由生成器出）
        StationDef st;
        st.strName = QStringLiteral("装配1");
        st.trigger = quartz::vision::TriggerMode::Software;
        storeAssemblyDef(&st, AssemblyDef());
        sol.stations.push_back(st);
        AsmTableChange chg;
        REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), def, &chg, &strErr), strErr.toStdString());
        REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &def, &strErr));
        // 20261010 ZJH 先把场景读出来，按参考图的几何给每个位置工位的 Mark 节点配粗定位模板
        AsmSceneRenderer sc;
        REQUIRE_MESSAGE(AsmSceneRenderer::fromJson(scene, strRoot, def.platform.sign, &sc, &strErr), strErr.toStdString());
        for (const AsmPosition& pos : def.vecPositions) {
            namespace bv = quartz::tools::bv;
            const bool bTarget = pos.eRole == AsmRole::Target;
            const QRectF r = sc.markRect(pos.nPoint, bTarget);
            const quartz::align::Vec2 c = sc.markCenterPx(pos.nPoint, bTarget);
            bv::BvRoughTemplate t;
            t.mode = bv::BvRoughMode::Region;
            t.strRefImage = sc.refImagePath(pos.nPoint, bTarget);
            t.patternRect = bv::BvRect{r.x(), r.y(), r.width(), r.height()};
            t.bModelPointCustom = true;
            t.dModelX = c.dX;
            t.dModelY = c.dY;
            t.dAcceptScore = 0.6;
            StationDef* pPos = sol.station(pos.strStation);
            REQUIRE(pPos != nullptr);
            pPos->flow.nodes[1].params = quartz::abi::ParamSet::fromJson(QJsonObject::fromVariantMap(bv::templateToParams(t)));
        }
    }

    // 20261010 ZJH 装起来、跑起来
    void start() {
        pSa = std::make_unique<SolutionAssembler>(registry);
        pAsm = std::make_unique<AssemblyAssembler>(pDir);
        pAsm->setDataRoot(strRoot);
        QString strErr;
        REQUIRE_MESSAGE(pAsm->prepare(sol, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pSa->build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pAsm->build(sol, *pSa, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pSa->startAll(&strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pAsm->start(&strErr), strErr.toStdString());
    }

    ~ImageRig() {
        if (pAsm) pAsm->beforeTeardown();
        if (pSa) pSa->stopAll();
        pAsm.reset();
        pSa.reset();
    }

    // 20261010 ZJH 发一个动作并等完成
    AsmCompletion fire(AsmAction eAction, int nMaxMs = 60000) {
        AsmTriggerHub* pHub = pAsm->hub(QStringLiteral("装配1"));
        REQUIRE(pHub != nullptr);
        QMutex m;
        bool bDone = false;
        AsmCompletion got;
        const int nId = pHub->addListener([&](const AsmCompletion& c) { QMutexLocker l(&m); got = c; bDone = true; });
        quint64 nReq = 0;
        AsmErr eErr = AsmErr::None;
        QString strMsg;
        REQUIRE_MESSAGE(pHub->fire(AsmRequest{eAction, AsmSource::Manual, -1, 7}, &nReq, &eErr, &strMsg), strMsg.toStdString());
        REQUIRE(waitFor([&] { QMutexLocker l(&m); return bDone; }, nMaxMs));
        pHub->removeListener(nId);
        QMutexLocker l(&m);
        return got;
    }
};

}   // namespace

TEST_CASE("Q1-11 图像级全流程: N = 1 / 2 / 4（每点一台相机管目标与对象）放偏 (0.2, −0.15, 0.5°)——收敛、平台真到位、复检残差 < 0.005 mm") {
    for (int n : {1, 2, 4}) {
        INFO("N = ", n);
        ImageRig rig(n);
        rig.start();
        if (n == 1) {
            // 20261010 ZJH 单点只有一颗 60 px 小 Mark 定角：角度精度到不了 0.005°，闭环与复检的角度判 0.1°
            rig.pSa->runner(QStringLiteral("装配1"))->setParams(trunk::kLoop, {{QStringLiteral("precD"), 0.1}}, nullptr);
            rig.pSa->runner(QStringLiteral("装配1"))->setParams(trunk::kRecheck, {{QStringLiteral("tolD"), 0.1}}, nullptr);
            QThread::msleep(50);
        }
        const AsmCompletion c = rig.fire(AsmAction::Full);
        INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
        CHECK(c.outcome == quartz::vision::RunOutcome::Done);
        CHECK(c.bOk);
        CHECK(c.nLoops >= 1);
        CHECK(c.bHasDev);
        CHECK(std::fabs(c.poseDev.dX) < 0.005);
        CHECK(std::fabs(c.poseDev.dY) < 0.005);
        const auto pStage = rig.pAsm->simStage(QStringLiteral("装配1"));
        const auto pScene = rig.pAsm->scene(QStringLiteral("装配1"));
        REQUIRE(pStage != nullptr);
        REQUIRE(pScene != nullptr);
        double dDeg = 0.0;
        const double dMm = pScene->residualMm(pStage->axis(), &dDeg);
        MESSAGE("N=", n, " loops=", c.nLoops, " 真实残差 ", dMm, " mm / ", dDeg, "°；复检 (", c.poseDev.dX, ", ", c.poseDev.dY, ", ", c.poseDev.dDeg, ")");
        CHECK(dMm < 0.005);
        CHECK(dDeg < (n == 1 ? 0.1 : 0.005));
        // 20261010 ZJH 工步追踪：这一次触发成条，节点齐全
        const auto vecTrace = rig.pAsm->runtime(QStringLiteral("装配1"))->trace().snapshot();
        REQUIRE_FALSE(vecTrace.isEmpty());
        CHECK(vecTrace.last().eAction == AsmAction::Full);
        CHECK(vecTrace.last().nPartNo == 7);
        CHECK(vecTrace.last().vecNodes.size() == 11);
    }
}

TEST_CASE("Q1-11 组合根: 主干被改过的方案装配期点名拒绝；位置工位不在方案里点名拒绝") {
    ImageRig rig(1);
    rig.sol.station(QStringLiteral("装配1"))->flow.nodes.removeLast();   // 20261010 ZJH 删掉复检
    SolutionAssembler sa(rig.registry);
    AssemblyAssembler asmAsm(rig.pDir);
    asmAsm.setDataRoot(rig.strRoot);
    QString strErr;
    REQUIRE(asmAsm.prepare(rig.sol, &strErr));
    REQUIRE(sa.build(rig.sol, quartz::vision::SimCameraConfig(), &strErr));
    CHECK_FALSE(asmAsm.build(rig.sol, sa, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配1")));
    CHECK(strErr.contains(trunk::kRecheck));
    CHECK_FALSE(asmAsm.isActive());
    sa.stopAll();
}

TEST_CASE("Q1-11 PLC 命令字端到端: FakePlc（Modbus TCP）写命令 5 → 状态 1 → 全流程 → 结果字 + 状态 2 → 清命令 → 状态 0") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    ImageRig rig(2, true, plc.port());
    rig.start();
    plc.poke(100 + plcmap::kCmd, {5});   // 20261010 ZJH 全流程
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusOk; }, 60000));
    const QVector<quint16> vecDev = plc.peek(100 + plcmap::kDev, 6);
    quartz::align::Axis3 dev;
    REQUIRE(decodeAxis(vecDev, 0, &dev));
    CHECK(std::fabs(dev.dX) < 0.005);
    CHECK(std::fabs(dev.dY) < 0.005);
    CHECK(plc.peek(100 + plcmap::kLoops, 1).value(0) >= 1);
    CHECK(plc.peek(100 + plcmap::kEcho, 1).value(0) == 5);
    plc.poke(100 + plcmap::kCmd, {0});
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusIdle; }, 5000));
    plc.stop();
}
