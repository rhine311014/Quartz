// 20261010 ZJH Q1-11 组合根、虚拟场景与图像级端到端（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §1 验收 1、§7）。
//
// 整条链和真机一样走图像：虚拟场景按平台位姿画 PNG → 模拟相机文件夹回放 → 位置工位里的粗定位节点（参考图训练的模板）定位 →
// 装配工位主干（触发中枢下发动作）→ 闭环对位驱动仿真平台 → 平台到位后场景重画 → 复检。
// 压舱：N = 1 / 2 / 4，每点一台相机管目标与对象两个位置，放偏 (0.2, −0.15, 0.5°)：全流程一轮收敛，平台真到位（< 0.005 mm）、复检残差 < 0.005 mm；
// N ≥ 2 角度 < 0.005°；N = 1 只有一颗 60 px 的小 Mark 定角，角度判 0.1°（单点装配要用大 Mark，见台账裁定）。
// 另：主干被改过的方案装配期点名拒绝；PLC 命令字经 FakePlc（真 TCP 通道）走完一轮。
#include <doctest/doctest.h>
#include "AsmImageRig.h"          // 20261011 ZJH Q2a-T9 图像级场景夹具（共享）
#include "AsmCalibStore.h"        // 20261012 ZJH Q8 评审 A-I1：读回自动标定的附带信息
#include "AsmCreate.h"            // 20261011 ZJH Q2e-T4 缺省定义（新建装配工位的组合根那一跳）
#include "AsmPlcCodec.h"          // 地址表
#include "AsmStageMotion.h"       // 20261011 ZJH Q4-T5 平台换算（运行时的运动输出是不是它）
#include "AsmTestSupport.h"       // 20261011 ZJH Q4-T5 virtualPoseOf：实轴 → 虚拟位姿
#include "AsmToolRegistry.h"      // 注册内置工具
#include "AsmTrunk.h"             // 主干生成、位置工位
#include "AssemblyAssembler.h"    // 被测：组合根
#include "FakePlc.h"              // PLC 命令字端到端
#include "IRunPersist.h"          // 20261109 ZJH CPK 统计 P3：假落盘出口（看对位工位怎么登记）
#include "PluginHost.h"           // 插件（图像源、粗定位、条件）
#include "SimCamera.h"            // SimCameraConfig
#include "SolutionAssembler.h"    // 装配器
#include <HalconCpp.h>            // 20261104 ZJH P5-5 写图片文件夹里的图
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>              // 20261102 ZJH 第 2 刀 P3：写坏的源文件
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>

using namespace quartz::assembly;
using quartz::app::AssemblyAssembler;
using quartz::app::SolutionAssembler;
using quartz::vision::Solution;
using quartz::vision::StationDef;

// 20261011 ZJH Q2a-T9 场景夹具抽到 AsmImageRig.h（卡槽用例共用）
using ImageRig = quartz::test::AsmImageRig;

namespace {

// 20261010 ZJH 等条件成立（转给共享夹具里的同一个函数）
bool waitFor(const std::function<bool()>& fn, int nMaxMs) { return quartz::test::asmWaitFor(fn, nMaxMs); }

}   // namespace

TEST_CASE("Q1-11 图像级全流程: N = 1 / 2 / 4（每点一台相机管目标与对象）放偏 (0.2, −0.15, 0.5°)——收敛、平台真到位、复检残差 < 0.005 mm") {
    for (int n : {1, 2, 4}) {
        INFO("N = ", n);
        ImageRig rig(n);
        rig.start();
        if (n == 1) {
            // 20261010 ZJH 单点只有一颗 60 px 小 Mark 定角：角度精度到不了 0.005°，闭环与复检的角度判 0.1°
            rig.pAsm->runtime(QStringLiteral("装配1"))->setNodeParam(trunk::kJudge, QStringLiteral("precD"), 0.1);   // 20261011 ZJH Q2a-T3：精度在判定节点（镜像）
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
        CHECK(vecTrace.last().vecNodes.size() == 19);   // 20261011 ZJH Q2a-T5 主干 19 个节点
    }
}

// 20261109 ZJH CPK 统计 P2（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §4「P2 定」）：对位工位每件的记录带着自己的对位数（随件落盘 → runs.vals）——
// 「计算」那一件带产品偏差 P（= 中枢回的 poseDev），不带复检的；超容差判 NG 的「复检」带复检偏差、不带贴合残差；OK 的「全流程」两样都带、与中枢的残差环最后一个相等、不带 P。
// 走真图像链（虚拟场景 → 位置工位 → 主干），数是工位线程从同一张结果表抄的，与中枢回给 PLC 的逐位相等
TEST_CASE("CPK2 assembly station: each part's record carries its own alignment numbers — product offset on a compute, recheck deviation on every recheck, fit residual only on an OK one") {
    ImageRig rig(2);
    rig.start();
    const QString strSt = QStringLiteral("装配1");
    quartz::vision::StationRunner* pRunner = rig.pSa->runner(strSt);
    REQUIRE(pRunner != nullptr);
    CHECK(pRunner->fixedRecordValues() == asmRecordValueSpecs());   // 20261109 ZJH 组合根注入了对位的固定组
    QMutex m;                                         // 20261109 ZJH 护下面的记录表（工位线程写、测试线程读）
    QVector<quartz::vision::RunRecord> vecRecs;       // 20261109 ZJH 装配1 发布的记录
    rig.pSa->setPublisher([&m, &vecRecs, strSt](const quartz::vision::RunRecord& r) {
        if (r.strStation != strSt) return;            // 20261109 ZJH 位置工位的记录不要
        quartz::vision::RunRecord c = r;
        c.pFrame.reset();                             // 20261109 ZJH 不囤帧
        QMutexLocker l(&m);
        vecRecs << c;
    });
    // 20261109 ZJH 等某一轮的记录（发布排在回复之后：中枢回了，记录可能还差一拍）
    const auto recOf = [&m, &vecRecs](quint64 nSeq) {
        quartz::vision::RunRecord got;
        const bool bFound = waitFor([&] {
            QMutexLocker l(&m);
            for (const quartz::vision::RunRecord& r : vecRecs) {
                if (r.nRunSeq == nSeq) { got = r; return true; }
            }
            return false;
        }, 10000);
        REQUIRE(bFound);
        return got;
    };
    const QString kDx = QString::fromLatin1(quartz::vision::kCpkAsmDx), kDy = QString::fromLatin1(quartz::vision::kCpkAsmDy), kDt = QString::fromLatin1(quartz::vision::kCpkAsmDtheta);
    const QString kRx = QString::fromLatin1(quartz::vision::kCpkAsmRckDx), kRy = QString::fromLatin1(quartz::vision::kCpkAsmRckDy), kRd = QString::fromLatin1(quartz::vision::kCpkAsmRckDd);
    const QString kSx = QString::fromLatin1(quartz::vision::kCpkAsmResX), kSy = QString::fromLatin1(quartz::vision::kCpkAsmResY), kSt = QString::fromLatin1(quartz::vision::kCpkAsmResTheta);
    // 20261109 ZJH ① 拍目标、拍对象、计算：放偏 (0.2, −0.15, 0.5°) 的来料——这一件带产品偏差 P
    rig.fire(AsmAction::Target);
    rig.fire(AsmAction::Object);
    const AsmCompletion cC = rig.fire(AsmAction::Compute);
    INFO("计算：", cC.strErr.toStdString());
    REQUIRE(cC.bOk);
    REQUIRE(cC.bHasDev);
    const quartz::vision::RunRecord rC = recOf(cC.nRunSeq);
    CHECK(rC.mapVals.value(kDx) == cC.poseDev.dX);   // 20261109 ZJH 同一张结果表抄的：逐位相等
    CHECK(rC.mapVals.value(kDy) == cC.poseDev.dY);
    CHECK(rC.mapVals.value(kDt) == cC.poseDev.dDeg);
    CHECK(std::fabs(rC.mapVals.value(kDx)) > 0.05);  // 20261109 ZJH 真是来料偏差（放偏 0.2 mm 量级），不是零
    CHECK_FALSE(rC.mapVals.contains(kRx));           // 20261109 ZJH 计算不跑复检
    CHECK_FALSE(rC.mapVals.contains(kSx));
    // 20261109 ZJH ② 不走位直接复检：残差就是来料偏差、超容差判 NG——复检偏差记、贴合残差不记
    const AsmCompletion cR = rig.fire(AsmAction::Recheck);
    INFO("复检：", cR.strErr.toStdString());
    CHECK_FALSE(cR.bOk);
    CHECK(cR.eErr == AsmErr::RecheckOutOfTol);
    REQUIRE(cR.bHasDev);
    const quartz::vision::RunRecord rR = recOf(cR.nRunSeq);
    CHECK_FALSE(rR.bOk);
    CHECK(rR.mapVals.value(kRx) == cR.poseDev.dX);
    CHECK(rR.mapVals.value(kRy) == cR.poseDev.dY);
    CHECK(rR.mapVals.value(kRd) == cR.poseDev.dDeg);
    CHECK_FALSE(rR.mapVals.contains(kSx));           // 20261109 ZJH NG 件：没有贴合残差
    CHECK_FALSE(rR.mapVals.contains(kDx));           // 20261109 ZJH 复检不跑判定工步
    // 20261109 ZJH ③ 全流程收敛、复检 OK：复检偏差与贴合残差都记、相等，且就是中枢残差环的最后一个；没有 P（闭环里的不记）
    const AsmCompletion cF = rig.fire(AsmAction::Full);
    INFO("全流程：", cF.strErr.toStdString());
    REQUIRE(cF.bOk);
    REQUIRE(cF.bHasDev);
    const quartz::vision::RunRecord rF = recOf(cF.nRunSeq);
    CHECK(rF.mapVals.value(kRx) == cF.poseDev.dX);
    CHECK(rF.mapVals.value(kSx) == cF.poseDev.dX);
    CHECK(rF.mapVals.value(kSy) == cF.poseDev.dY);
    CHECK(rF.mapVals.value(kSt) == cF.poseDev.dDeg);
    const QVector<quartz::align::Pose> vecRes = rig.pAsm->hub(strSt)->residualHistory();
    REQUIRE(vecRes.size() == 1);                     // 20261109 ZJH 中枢的残差环只收了这一个（NG 的复检不进）
    CHECK(rF.mapVals.value(kSx) == vecRes.last().dX);
    CHECK_FALSE(rF.mapVals.contains(kDx));
    CHECK(rF.mapVals.size() == 6);                   // 20261109 ZJH 复检偏差三个 + 贴合残差三个
}

namespace {
// 20261109 ZJH CPK 统计 P3：记下装配器告诉落盘出口的工位 / 相机（同 TestSolutionAssembler 的假出口，只记不写）
struct NotePersist : quartz::app::IRunPersist {
    QMutex m;                // 20261109 ZJH 装配在调用线程上，保险起见加锁
    QStringList lstCalls;    // 20261109 ZJH 调用记录
    void beginAssembly(const QString&) override {}
    void noteStation(const QString& strStation, bool bFile, const QStringList& lstCams) override {
        QMutexLocker l(&m);
        lstCalls << QStringLiteral("station:%1:file=%2:%3").arg(strStation).arg(bFile ? 1 : 0).arg(lstCams.join(QLatin1Char(',')));
    }
    void noteCamera(const QString& strCam, bool bSim) override {
        QMutexLocker l(&m);
        lstCalls << QStringLiteral("camera:%1:sim=%2").arg(strCam).arg(bSim ? 1 : 0);
    }
    int inFlightReserve() const override { return 0; }
    void onRecord(const quartz::vision::RunRecord&) override {}
};
}   // namespace

// 20261109 ZJH CPK 统计 P3（设计「P3 定」origin）：对位工位（装配节拍来源）不再按「文件来源」登记——组合根按它拍照位置用的相机补登，
// 落盘出口据此定来源（真相机 = camera，关了「模拟 / 回放也落盘」照样落库；全是模拟 = sim）。本夹具的拍照位置是文件夹回放的模拟相机
TEST_CASE("CPK3 assembler: the assembly station is noted to the persist outlet with its positions' cameras instead of as a file source") {
    NotePersist persist;   // 20261109 ZJH 先建后拆：比夹具里的装配器活得久
    ImageRig rig(1);
    rig.pSa = std::make_unique<SolutionAssembler>(rig.registry);
    rig.pAsm = std::make_unique<AssemblyAssembler>(rig.pDir);
    rig.pAsm->setDataRoot(rig.strRoot);
    rig.pSa->setPersist(&persist);
    QString strErr;
    REQUIRE_MESSAGE(rig.pAsm->prepare(rig.sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pSa->build(rig.sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pAsm->build(rig.sol, *rig.pSa, &strErr), strErr.toStdString());   // 20261109 ZJH 组合根按装配定义补登
    QMutexLocker l(&persist.m);
    INFO(persist.lstCalls.join(QStringLiteral(" | ")).toStdString());
    QString strLast;   // 20261109 ZJH 装配1 最后一次登记（出口按工位名覆盖：以最后那一次为准）
    for (const QString& s : persist.lstCalls) {
        if (s.startsWith(QStringLiteral("station:装配1:"))) strLast = s;
    }
    CHECK(strLast == QStringLiteral("station:装配1:file=0:相机1"));                   // 20261109 ZJH 两个位置共用一台相机：只列一次
    CHECK(persist.lstCalls.contains(QStringLiteral("camera:相机1:sim=1")));           // 20261109 ZJH 文件夹回放 = 模拟（出口据此记 sim）
}

TEST_CASE("Q1-11 组合根: 主干被改过的方案装配期点名拒绝；位置工位不在方案里点名拒绝") {
    ImageRig rig(1);
    // 20261010 ZJH 删掉复检（20261011 ZJH Q2a-T5：按名字删——标定段接在复检后面，最后一个已不是复检）
    QVector<quartz::vision::FlowNode>& vecNodes = rig.sol.station(QStringLiteral("装配1"))->flow.nodes;
    for (qsizetype i = 0; i < vecNodes.size(); ++i) {
        if (vecNodes.at(i).strName == trunk::kRecheck) {
            vecNodes.removeAt(i);
            break;
        }
    }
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

// 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：位置工位读图片文件夹 / 单张图片也能装配
// （原来点名拒「要软触发、从相机取图」）；仍要软触发——连续触发的照旧点名拒
TEST_CASE("P5-5 assembler: a position station reading an image folder or a single image assembles (soft trigger); a continuous one is still refused by name") {
    ImageRig rig(1);
    AssemblyDef def;
    REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &def, nullptr));
    REQUIRE(def.vecPositions.size() >= 2);
    const QString strPos0 = positionStationOf(QStringLiteral("装配1"), def.vecPositions.at(0));   // 20261104 ZJH 第一个位置工位：改读文件夹
    const QString strPos1 = positionStationOf(QStringLiteral("装配1"), def.vecPositions.at(1));   // 20261104 ZJH 第二个：改读单张图片
    const QString strDir = rig.strRoot + QStringLiteral("/p55_imgs");                              // 20261104 ZJH 图片文件夹
    REQUIRE(QDir().mkpath(strDir));
    {
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        img.WriteImage("png", 0, (strDir + QStringLiteral("/a_01.png")).toStdString().c_str());
        img.WriteImage("png", 0, (strDir + QStringLiteral("/a_02.png")).toStdString().c_str());
    }
    // 20261104 ZJH 第一个图像源改成文件夹、第二个改成单张图片（同六步页 ① 卡上那一下写的键）
    auto fnSetSource = [&rig](const QString& strSt, const QString& strSource, const QString& strPath) {
        StationDef* pSt = rig.sol.station(strSt);
        REQUIRE(pSt);
        for (quartz::vision::FlowNode& n : pSt->flow.nodes) {
            if (n.strType != QLatin1String("ImageSource")) continue;
            n.params.set(QStringLiteral("source"), strSource);
            n.params.set(QStringLiteral("imageFile"), strPath);
            return;
        }
        FAIL("no image source in " << strSt.toStdString());
    };
    fnSetSource(strPos0, QStringLiteral("folder"), strDir);
    fnSetSource(strPos1, QStringLiteral("file"), strDir + QStringLiteral("/a_01.png"));
    {
        SolutionAssembler sa(rig.registry);
        AssemblyAssembler asmAsm(rig.pDir);
        asmAsm.setDataRoot(rig.strRoot);
        QString strErr;
        REQUIRE(asmAsm.prepare(rig.sol, &strErr));
        REQUIRE(sa.build(rig.sol, quartz::vision::SimCameraConfig(), &strErr));
        INFO(strErr.toStdString());
        CHECK(asmAsm.build(rig.sol, sa, &strErr));   // 20261104 ZJH 读盘的位置工位装得上
        CHECK(asmAsm.isActive());
        asmAsm.stop();
        sa.stopAll();
    }
    // 20261104 ZJH 连续触发的读盘位置工位：照旧点名拒（位置要按一下出一帧）
    rig.sol.station(strPos0)->trigger = quartz::vision::TriggerMode::Continuous;
    {
        SolutionAssembler sa(rig.registry);
        AssemblyAssembler asmAsm(rig.pDir);
        asmAsm.setDataRoot(rig.strRoot);
        QString strErr;
        REQUIRE(asmAsm.prepare(rig.sol, &strErr));
        REQUIRE(sa.build(rig.sol, quartz::vision::SimCameraConfig(), &strErr));
        CHECK_FALSE(asmAsm.build(rig.sol, sa, &strErr));
        CHECK(strErr.contains(strPos0));
        sa.stopAll();
    }
}

TEST_CASE("Q1-11 PLC 命令字端到端: FakePlc（Modbus TCP）写命令 5 → 状态 1 → 全流程 → 结果字 + 状态 2 → 清命令 → 状态 0") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    ImageRig rig(2, true, plc.port());
    plc.poke(100 + plcmap::kStatus, {9});   // 20261010 ZJH 评审 I1：状态块里的旧值，起轮询第一拍清成 0
    rig.start();
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusIdle; }, 5000));   // 20261010 ZJH 轮询起来了
    plc.poke(100 + plcmap::kCmd, {5});   // 20261010 ZJH 全流程（0 → 5 的沿）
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

TEST_CASE("Q1 评审 I1 停机时动作在跑：组合根先中止、把被中止回给 PLC（状态 4、错误码 12、回显），再拆") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    ImageRig rig(2, true, plc.port(), 600);   // 20261010 ZJH 每次运动 600 ms：拆的时候动作一定还在跑
    plc.poke(100 + plcmap::kStatus, {9});
    rig.start();
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusIdle; }, 5000));
    plc.poke(100 + plcmap::kCmd, {5});        // 20261010 ZJH 全流程
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusBusy; }, 5000));
    QThread::msleep(150);                     // 20261010 ZJH 进到闭环里
    rig.pAsm->beforeTeardown();               // 20261010 ZJH 停机 / 重装时装配器先调的就是它
    CHECK(plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusError);
    CHECK(plc.peek(100 + plcmap::kErr, 1).value(0) == static_cast<int>(AsmErr::Aborted));
    CHECK(plc.peek(100 + plcmap::kEcho, 1).value(0) == 5);
    plc.stop();
}

TEST_CASE("Q1 评审 I3 改拍照位置表的组合根那一跳：忙时拒、方案不动；闲时只换位置行（品种保留）、全量重装、装完照常跑；重装没成表照样进方案并告警；引擎变量按配方的资产前缀存（第 2 刀）") {
    ImageRig rig(2, false, 0, 300);
    rig.start();
    const QString strSt = QStringLiteral("装配1");
    // 20261102 ZJH 第 2 刀 P2（U1 / D1）：① 换品种去掉了——引擎变量落在这份方案的资产前缀下（老整份方案 = assets），owner = 资产前缀
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE(rig.pAsm->runtime(strSt) != nullptr);
    CHECK(rig.pAsm->runtime(strSt)->vars().owner() == QStringLiteral("assets"));
    CHECK(rig.pAsm->runtime(strSt)->vars().filePath().endsWith(QStringLiteral("/assets/assembly/装配1/vars.json")));
    CHECK(rig.pAsm->runtime(strSt)->def().nProduct == 0);   // 20261102 ZJH 品种表只读：照方案
    // 20261010 ZJH ② 忙时改表：拒、方案不动、不重装
    quint64 nReq = 0;
    REQUIRE(rig.pAsm->hub(strSt)->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    AssemblyDef defNow;
    REQUIRE(assemblyDefOf(*rig.sol.station(strSt), &defNow, &strMsg));
    QVector<AsmPosition> vecRows = defNow.vecPositions;
    std::reverse(vecRows.begin(), vecRows.end());   // 20261010 ZJH 一处无害的改动：行序倒过来
    const QByteArray before = QJsonDocument(rig.sol.toJson()).toJson(QJsonDocument::Compact);
    int nReassemble = 0;   // 20261010 ZJH 重装了几次
    int nAfter = 0;        // 20261010 ZJH 收尾回调了几次
    quartz::app::AsmTableApplyHooks hooks;
    hooks.fnReassemble = [&](QString*) { ++nReassemble; return true; };
    hooks.fnAfter = [&] { ++nAfter; };
    QString strApplyErr;
    CHECK_FALSE(quartz::app::applyAssemblyTable(&rig.sol, strSt, vecRows, rig.pAsm->hub(strSt), hooks, &strApplyErr));
    CHECK(strApplyErr.contains(QStringLiteral("动作进行中")));
    CHECK(nReassemble == 0);
    CHECK(nAfter == 0);
    CHECK(QJsonDocument(rig.sol.toJson()).toJson(QJsonDocument::Compact) == before);
    REQUIRE(waitFor([&] { return !rig.pAsm->hub(strSt)->busy(); }, 60000));
    // 20261010 ZJH ③ 闲时：只换位置行、全量重装（与 main 同一套：停 → 装 → 起）、收尾回调
    hooks.fnReassemble = [&](QString* pErr) {
        ++nReassemble;
        rig.pSa->stopAll();   // 20261010 ZJH 装配器的拆工位钩子先拆装配组合根
        return rig.pAsm->prepare(rig.sol, pErr) && rig.pSa->build(rig.sol, quartz::vision::SimCameraConfig(), pErr)
               && rig.pAsm->build(rig.sol, *rig.pSa, pErr) && rig.pSa->startAll(pErr) && rig.pAsm->start(pErr);
    };
    REQUIRE_MESSAGE(quartz::app::applyAssemblyTable(&rig.sol, strSt, vecRows, rig.pAsm->hub(strSt), hooks, &strApplyErr), strApplyErr.toStdString());
    CHECK(strApplyErr.isEmpty());
    CHECK(nReassemble == 1);
    CHECK(nAfter == 1);
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*rig.sol.station(strSt), &got, &strMsg));
    CHECK(got.nProduct == 0);                                             // 20261010 ZJH 品种保留（20261102 ZJH 第 2 刀：只读、照方案）
    REQUIRE(got.vecPositions.size() == vecRows.size());
    CHECK(got.vecPositions.first().strName == vecRows.first().strName);   // 20261010 ZJH 行序跟着改了
    REQUIRE(rig.pAsm->runtime(strSt) != nullptr);
    CHECK(rig.pAsm->runtime(strSt)->vars().owner() == QStringLiteral("assets"));   // 20261102 ZJH 重装后照旧是这份配方的引擎变量
    const AsmCompletion c = rig.fire(AsmAction::Full);                    // 20261010 ZJH 装完照常跑
    INFO("错误：", c.strErr.toStdString());
    CHECK(c.bOk);
    // 20261010 ZJH ④ 重装没成：表照样进方案（返回真），告警说出来
    hooks.fnReassemble = [](QString* pErr) {
        if (pErr) *pErr = QStringLiteral("模拟重装失败");
        return false;
    };
    std::reverse(vecRows.begin(), vecRows.end());
    REQUIRE(quartz::app::applyAssemblyTable(&rig.sol, strSt, vecRows, rig.pAsm->hub(strSt), hooks, &strApplyErr));
    CHECK(strApplyErr.contains(QStringLiteral("模拟重装失败")));
    REQUIRE(assemblyDefOf(*rig.sol.station(strSt), &got, &strMsg));
    CHECK(got.vecPositions.first().strName == vecRows.first().strName);
}

TEST_CASE("Q2a-T3 方案改参经装配器同步进运行时的参数镜像：逐键（setParam）与批量（setParams）都跟上，计算段用新值") {
    ImageRig rig(2);
    rig.start();
    rig.pSa->bindSolution(rig.sol);   // 20261011 ZJH 同 main：方案改参转给工位，再通知装配器的改参监听
    const QString strSt = QStringLiteral("装配1");
    const std::shared_ptr<AsmRuntime> pRt = rig.pAsm->runtime(strSt);
    REQUIRE(pRt != nullptr);
    QString strErr;
    REQUIRE_MESSAGE(rig.sol.setParam(strSt, trunk::kJudge, QStringLiteral("precX"), 0.2, rig.registry, &strErr), strErr.toStdString());
    CHECK(pRt->nodeParams(trunk::kJudge).value(QStringLiteral("precX")).toDouble() == doctest::Approx(0.2));
    REQUIRE_MESSAGE(rig.sol.setParams(strSt, trunk::kCompensate, QVariantMap{{QStringLiteral("group"), 4}, {QStringLiteral("revX"), true}}, rig.registry, &strErr),
                    strErr.toStdString());
    CHECK(pRt->nodeParams(trunk::kCompensate).value(QStringLiteral("group")).toInt() == 4);
    CHECK(pRt->nodeParams(trunk::kCompensate).value(QStringLiteral("revX")).toBool());
    // 20261011 ZJH 计算段立即用新组：跑一轮计算，补偿节点报第 4 组
    rig.fire(AsmAction::Target);
    rig.fire(AsmAction::Object);
    const AsmCompletion c = rig.fire(AsmAction::Compute);
    INFO("错误：", c.strErr.toStdString());
    CHECK(c.bOk);
    rig.sol.setParamChanged({});    // 20261011 ZJH 摘回调：rig 析构时装配器先于方案拆
    rig.sol.setParamsChanged({});
    rig.sol.setExposesChanged({});  // 20261015 ZJH Q13c 评审 A-Q4：bindSolution 新挂的开放回调同口径摘掉
}

TEST_CASE("Q2e-T4 新建 / 删除 / 改设置的组合根那一跳：任一装配工位动作进行中三者都拒（点名）、方案不动、不重装；闲时各重装一次、收尾一次，新建的工位装起来有运行时、删掉的没了；重装没成照样进方案并告警") {
    ImageRig rig(2, false, 0, 300);   // 20261011 ZJH 两点（单点只有一颗小 Mark 定角，全流程角度达不到缺省精度，同 I3 用例）
    rig.start();
    const QString strSt = QStringLiteral("装配1");
    const QString strNew = QStringLiteral("装配2");
    int nReassemble = 0;   // 20261011 ZJH 重装了几次
    int nAfter = 0;        // 20261011 ZJH 收尾回调了几次
    quartz::app::AsmTableApplyHooks hooks;
    hooks.fnReassemble = [&](QString*) { ++nReassemble; return true; };
    hooks.fnAfter = [&] { ++nAfter; };
    auto solBytes = [&rig] { return QJsonDocument(rig.sol.toJson()).toJson(QJsonDocument::Compact); };
    // 20261011 ZJH ① 装配1 动作进行中：新建装配2、删装配1、改装配1 的设置都拒（全量重装会把在跑的动作中止），点名在忙的工位
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    quint64 nReq = 0;
    REQUIRE(rig.pAsm->hub(strSt)->fire(AsmRequest{AsmAction::Full, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg));
    const QByteArray before = solBytes();
    const AssemblyDef defNew = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AssemblyDef defSet;
    REQUIRE(assemblyDefOf(*rig.sol.station(strSt), &defSet, &strMsg));
    defSet.sections.bRecheck = false;
    QString strErr;
    CHECK_FALSE(quartz::app::createAssembly(&rig.sol, strNew, defNew, rig.pAsm.get(), hooks, &strErr));
    CHECK(strErr.contains(QStringLiteral("动作进行中")));
    CHECK(strErr.contains(strSt));
    CHECK_FALSE(quartz::app::removeAssembly(&rig.sol, strSt, rig.pAsm.get(), hooks, &strErr));
    CHECK(strErr.contains(QStringLiteral("动作进行中")));
    CHECK_FALSE(quartz::app::applyAssemblyDef(&rig.sol, strSt, defSet, rig.pAsm.get(), hooks, &strErr));
    CHECK(strErr.contains(QStringLiteral("动作进行中")));
    CHECK(nReassemble == 0);
    CHECK(nAfter == 0);
    CHECK(solBytes() == before);
    REQUIRE(waitFor([&] { return !rig.pAsm->hub(strSt)->busy(); }, 60000));
    // 20261011 ZJH ② 闲时新建：真重装（与 main 同一套：停 → 装 → 起）→ 新工位有运行时（位置工位的 Mark 还没训练也装得起来）
    hooks.fnReassemble = [&](QString* pErr) {
        ++nReassemble;
        rig.pSa->stopAll();   // 20261011 ZJH 装配器的拆工位钩子先拆装配组合根
        return rig.pAsm->prepare(rig.sol, pErr) && rig.pSa->build(rig.sol, quartz::vision::SimCameraConfig(), pErr)
               && rig.pAsm->build(rig.sol, *rig.pSa, pErr) && rig.pSa->startAll(pErr) && rig.pAsm->start(pErr);
    };
    REQUIRE_MESSAGE(quartz::app::createAssembly(&rig.sol, strNew, defNew, rig.pAsm.get(), hooks, &strErr), strErr.toStdString());
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());
    CHECK(nReassemble == 1);
    CHECK(nAfter == 1);
    CHECK(rig.pAsm->runtime(strNew) != nullptr);
    CHECK(rig.pAsm->runtime(strSt) != nullptr);
    // 20261011 ZJH ③ 改设置：关掉装配2 的复检段 → 重装后它的运行时定义跟上
    AssemblyDef def2;
    REQUIRE(assemblyDefOf(*rig.sol.station(strNew), &def2, &strMsg));
    def2.sections.bRecheck = false;
    REQUIRE_MESSAGE(quartz::app::applyAssemblyDef(&rig.sol, strNew, def2, rig.pAsm.get(), hooks, &strErr), strErr.toStdString());
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());
    CHECK(nReassemble == 2);
    CHECK(nAfter == 2);
    REQUIRE(rig.pAsm->runtime(strNew) != nullptr);
    CHECK_FALSE(rig.pAsm->runtime(strNew)->def().sections.bRecheck);
    // 20261011 ZJH ④ 删装配2：重装后它没有运行时、方案里连位置工位一起没了；装配1 照常跑
    REQUIRE_MESSAGE(quartz::app::removeAssembly(&rig.sol, strNew, rig.pAsm.get(), hooks, &strErr), strErr.toStdString());
    CHECK(nReassemble == 3);
    CHECK(nAfter == 3);
    CHECK(rig.pAsm->runtime(strNew) == nullptr);
    CHECK(rig.sol.station(strNew) == nullptr);
    CHECK(rig.sol.station(positionStationName(strNew, QStringLiteral("目标1"))) == nullptr);
    const AsmCompletion c = rig.fire(AsmAction::Full);
    INFO("错误：", c.strErr.toStdString());
    CHECK(c.bOk);
    // 20261011 ZJH ⑤ 重装没成：照样进方案（返回真），告警说出来
    hooks.fnReassemble = [](QString* pErr) {
        if (pErr) *pErr = QStringLiteral("模拟重装失败");
        return false;
    };
    REQUIRE(quartz::app::createAssembly(&rig.sol, QStringLiteral("装配3"), defNew, rig.pAsm.get(), hooks, &strErr));
    CHECK(strErr.contains(QStringLiteral("模拟重装失败")));
    CHECK(rig.sol.station(QStringLiteral("装配3")) != nullptr);
}

TEST_CASE("Q2e-T7 向导新建的装配工位整份重装之后能发动作：「计算」回完成记录（Mark 还没训练 → 不过并说原因），装配1 照常") {
    ImageRig rig(2, false, 0, 0);
    rig.start();
    quartz::app::AsmTableApplyHooks hooks;
    hooks.fnReassemble = [&](QString* pErr) {   // 20261011 ZJH 与 main 同一套：停 → 装 → 起
        rig.pSa->stopAll();
        return rig.pAsm->prepare(rig.sol, pErr) && rig.pSa->build(rig.sol, quartz::vision::SimCameraConfig(), pErr)
               && rig.pAsm->build(rig.sol, *rig.pSa, pErr) && rig.pSa->startAll(pErr) && rig.pAsm->start(pErr);
    };
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::createAssembly(&rig.sol, QStringLiteral("装配2"), defaultAssemblyDef({QStringLiteral("相机1")}, {}), rig.pAsm.get(), hooks, &strErr),
                    strErr.toStdString());
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());
    AsmTriggerHub* pHub = rig.pAsm->hub(QStringLiteral("装配2"));
    REQUIRE(pHub != nullptr);
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE_MESSAGE(pHub->fire(AsmRequest{AsmAction::Compute, AsmSource::Manual, -1, 0}, &nReq, &eErr, &strMsg), strMsg.toStdString());
    REQUIRE(waitFor([&] { return pHub->last().nReqId == nReq && !pHub->busy(); }, 60000));
    const AsmCompletion c = pHub->last();
    INFO("原因：", c.strErr.toStdString());
    CHECK(c.req.eAction == AsmAction::Compute);
    CHECK_FALSE(c.bOk);                 // 20261011 ZJH 新工位的 Mark 都还没训练
    CHECK_FALSE(c.strErr.isEmpty());    // 20261011 ZJH 说得出原因
    const AsmCompletion c1 = rig.fire(AsmAction::Full);   // 20261011 ZJH 原来的工位照常
    INFO("装配1：", c1.strErr.toStdString());
    CHECK(c1.bOk);
}

TEST_CASE("Q2e 评审 I2 向导的通道名只列能字读写的：ASCII 模板通道不列（缺省协议 Modbus TCP 照列），名字去首尾空白、空名跳过") {
    const QJsonObject comm{{QStringLiteral("channels"), QJsonArray{
        QJsonObject{{QStringLiteral("name"), QStringLiteral("扫码")}, {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("ascii")}}}},
        QJsonObject{{QStringLiteral("name"), QStringLiteral("PLC1")}, {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("mc3e")}}}},
        QJsonObject{{QStringLiteral("name"), QStringLiteral(" PLC2 ")}},   // 20261011 ZJH 没写协议 = 缺省 modbusTcp
        QJsonObject{{QStringLiteral("name"), QString()}, {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}}}}}}};
    CHECK(quartz::app::asmWordChannels(comm) == QStringList{QStringLiteral("PLC1"), QStringLiteral("PLC2")});
    CHECK(quartz::app::asmWordChannels(QJsonObject()).isEmpty());
}

TEST_CASE("Q2e 评审 I3 改设置删掉挂着卡槽的位置：卡槽跟着去掉，组合根把它作为告警交出（方案已改、照样重装与收尾）") {
    Solution sol = Solution::makeEmpty(QStringLiteral("改设置告警"));
    for (int k = 1; k <= 2; ++k) sol.cameras.insert(QStringLiteral("相机%1").arg(k), QJsonObject());
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    AsmPosition t2;   // 20261011 ZJH 第二个点（相机2）
    t2.strName = QStringLiteral("目标2");
    t2.strCamera = QStringLiteral("相机2");
    t2.eRole = AsmRole::Target;
    t2.nPoint = 2;
    AsmPosition o2 = t2;
    o2.strName = QStringLiteral("对象2");
    o2.eRole = AsmRole::Object;
    d.vecPositions << t2 << o2;
    AsmSlot s;   // 20261011 ZJH 挂在对象2 上
    s.strName = QStringLiteral("读码");
    s.nStage = 1;
    s.strPosition = QStringLiteral("对象2");
    s.strToolType = QStringLiteral("DataCode");
    s.eMode = AsmSlotMode::Record;
    d.vecSlots << s;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    AssemblyDef wiz;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &wiz, &strErr));
    REQUIRE(wiz.vecPositions.size() == 4);
    wiz.vecPositions.resize(2);   // 20261011 ZJH 向导把位置数拉回 2：点 2 两行没了
    int nReassemble = 0;
    int nAfter = 0;
    quartz::app::AsmTableApplyHooks hooks;
    hooks.fnReassemble = [&](QString*) { ++nReassemble; return true; };
    hooks.fnAfter = [&] { ++nAfter; };
    REQUIRE_MESSAGE(quartz::app::applyAssemblyDef(&sol, QStringLiteral("装配1"), wiz, nullptr, hooks, &strErr), strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("读码")));   // 20261011 ZJH 告警点名去掉的卡槽
    CHECK(nReassemble == 1);
    CHECK(nAfter == 1);
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.vecSlots.isEmpty());
    CHECK(got.vecPositions.size() == 2);
}

// ============================================================================
// 20261011 ZJH Q4-T5 物理平台经组合根（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2、§2.5）
// ============================================================================

namespace {

// 20261011 ZJH 四轴 UVW（固定滑块、BV 缺省几何）
quartz::align::StageParam uvw4() {
    quartz::align::StageParam p;
    p.eKind = quartz::align::StageKind::Uvw;
    p.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    return p;
}

}   // namespace

TEST_CASE("Q4-T5 图像级全流程（组合根）：UVW 四轴与 θXY，N = 2 放偏 (0.2, −0.15, 0.5°)——收敛、真实残差 < 0.005 mm；运动输出是平台换算、仿真平台存实轴、回复带实轴") {
    quartz::align::StageParam dxy;
    dxy.eKind = quartz::align::StageKind::Dxy;   // 20261011 ZJH θ 在下、XY 在上（轴向 XYθ 出厂口径）
    for (const quartz::align::StageParam& stage : {uvw4(), dxy}) {
        INFO("平台：", stage.eKind == quartz::align::StageKind::Uvw ? "UVW 四轴" : "θXY");
        ImageRig rig(2, false, 0, 0, stage);
        rig.start();
        const auto pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
        REQUIRE(pRt != nullptr);
        CHECK(dynamic_cast<AsmStageMotion*>(pRt->motion()) != nullptr);   // 20261011 ZJH 运动输出包了平台换算
        const auto pStage = rig.pAsm->simStage(QStringLiteral("装配1"));
        const auto pScene = rig.pAsm->scene(QStringLiteral("装配1"));
        REQUIRE(pStage != nullptr);
        REQUIRE(pScene != nullptr);
        CHECK(pStage->axisCount() == quartz::align::stageAxisCount(stage));   // 20261011 ZJH 仿真平台存实轴
        const AsmCompletion c = rig.fire(AsmAction::Full);
        INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
        CHECK(c.bOk);
        REQUIRE(c.bHasStageAxes);   // 20261011 ZJH 回复带实轴（PLC 写它）
        REQUIRE(c.bHasAxis);
        const quartz::align::AxisVec axNow = pStage->axes();
        REQUIRE(c.stageAxes.nCount == axNow.nCount);
        // 20261011 ZJH 回复的实轴 = IK(回复的虚拟 A)（闭环最后一次算出的目标；收敛那一轮精度内不再下发，所以与平台实轴只差在精度内）
        quartz::align::AxisVec want;
        REQUIRE(quartz::align::stageInverse(stage, quartz::align::Pose{c.axisOut.dX, c.axisOut.dY, c.axisOut.dD}, &want) == quartz::align::AlignStatus::Ok);
        for (int i = 0; i < axNow.nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);
            CHECK(c.stageAxes.arrV[k] == doctest::Approx(want.arrV[k]).epsilon(1e-9).scale(1.0));
            CHECK(std::fabs(c.stageAxes.arrV[k] - axNow.arrV[k]) < 0.01);
        }
        double dDeg = 0.0;
        const double dMm = pScene->residualMm(quartz::test::virtualPoseOf(stage, axNow), &dDeg);   // 20261011 ZJH 场景按实轴正解出的虚拟位姿算真实残差
        MESSAGE("loops=", c.nLoops, " 真实残差 ", dMm, " mm / ", dDeg, "°");
        CHECK(dMm < 0.005);
        CHECK(dDeg < 0.005);
    }
}

TEST_CASE("Q4-T5 PLC 命令字端到端（FakePlc）：UVW 四轴全流程——结果块 B+20..25 是前三根实轴、第 4 根在 B+50..51") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    ImageRig rig(2, true, plc.port(), 0, uvw4());
    plc.poke(100 + plcmap::kStatus, {9});   // 20261011 ZJH 状态块里放个旧值：等它被清成 0 = 轮询器走过第一拍（否则命令字会被当成上次停机遗留、回 4 / 12）
    rig.start();
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusIdle; }, 5000));
    plc.poke(100 + plcmap::kCmd, {5});   // 20261011 ZJH 全流程
    REQUIRE(waitFor([&] { const int n = plc.peek(100 + plcmap::kStatus, 1).value(0); return n >= plcmap::kStatusOk; }, 60000));   // 20261011 ZJH 等到有结论
    INFO("状态 ", plc.peek(100 + plcmap::kStatus, 1).value(0), " 错误码 ", plc.peek(100 + plcmap::kErr, 1).value(0),
         " 中枢：", rig.pAsm->runtime(QStringLiteral("装配1")) ? "有运行时" : "没有运行时");
    REQUIRE(plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusOk);
    const quartz::align::AxisVec axNow = rig.pAsm->simStage(QStringLiteral("装配1"))->axes();   // 20261011 ZJH 平台最后的实轴
    REQUIRE(axNow.nCount == 4);
    // 20261011 ZJH 结果块是闭环最后一次算出的实轴目标（精度内不再下发）：与平台实轴差在精度内；PLC 以 0.001 mm 量化
    quartz::align::Axis3 out;
    REQUIRE(decodeAxis(plc.peek(100 + plcmap::kAxisOut, 6), 0, &out));
    CHECK(std::fabs(out.dX - axNow.arrV[0]) < 0.01);
    CHECK(std::fabs(out.dY - axNow.arrV[1]) < 0.01);
    CHECK(std::fabs(out.dD - axNow.arrV[2]) < 0.01);
    const double d4 = intToScale(getI32(plc.peek(100 + plcmap::kAxisOut4, 2), 0));   // 20261011 ZJH 第 4 根
    CHECK(std::fabs(d4 - axNow.arrV[3]) < 0.01);
    CHECK(std::fabs(d4) > 0.05);   // 20261011 ZJH 放偏 0.5° 走过：第 4 根不是零（写进去了）
    plc.poke(100 + plcmap::kCmd, {0});
    REQUIRE(waitFor([&] { return plc.peek(100 + plcmap::kStatus, 1).value(0) == plcmap::kStatusIdle; }, 5000));
    plc.stop();
}

TEST_CASE("Q8R-A1 assembler: auto calibration of a virtual scene carries the scene camera image size; an existing calibration without size gets only the size back-filled") {
    ImageRig rig(2);
    const QString strCalib = rig.strRoot + QStringLiteral("/assembly/装配1/calib.json");   // 20261012 ZJH 同组合根 dataDirOf
    QDir().mkpath(QFileInfo(strCalib).absolutePath());
    quartz::align::CalibInfo infoOld;   // 20261012 ZJH 现场标过的一份（数字与真值不同、没有图幅）：开机只回填图幅、数字不动
    infoOld.h.arrH = {0.021, 0.0, 0.0, 0.0, 0.021, 0.0, 0.0, 0.0, 1.0};
    infoOld.vBenchImage = quartz::align::Vec2{320.0, 240.0};
    infoOld.vBenchPlatform = quartz::align::Vec2{1.5, -2.5};
    infoOld.bValid = true;
    QString strErr;
    {
        AsmCalibStore pre(strCalib);
        pre.load(nullptr);
        pre.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, infoOld);
        REQUIRE_MESSAGE(pre.save(&strErr), strErr.toStdString());
    }
    AssemblyAssembler asmAsm(rig.pDir);
    asmAsm.setDataRoot(rig.strRoot);
    REQUIRE_MESSAGE(asmAsm.prepare(rig.sol, &strErr), strErr.toStdString());
    AsmCalibStore after(strCalib);
    QString strWarn;
    REQUIRE(after.load(&strWarn));
    for (int p = 1; p <= 2; ++p) {
        for (AsmRole eRole : {AsmRole::Object, AsmRole::Target}) {
            INFO("相机", p, " 用途 ", static_cast<int>(eRole));
            AsmCalibExtra ex;
            REQUIRE(after.extraFor(QStringLiteral("相机%1").arg(p), eRole, &ex));
            CHECK(ex.nImageW == 640);   // 20261012 ZJH 场景相机的图幅
            CHECK(ex.nImageH == 480);
        }
    }
    quartz::align::CalibInfo got;
    REQUIRE(after.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    CHECK(got.vBenchPlatform.dX == 1.5);   // 20261012 ZJH 现场标定的数字不动
    CHECK(got.h.arrH[0] == 0.021);
}

// 20261012 ZJH Q9a-T3 向导的通道名单：文本协议（机械手）不进字读写那一份，单独一份文本通道
TEST_CASE("Q9a-T3 wizard channel lists: text channels are not word channels; asmTextChannels lists only protocol text (names trimmed, empty skipped)") {
    const QJsonObject comm = QJsonDocument::fromJson(QByteArray(R"({"channels":[
        {"name":"PLC1","protocol":{"type":"modbusTcp"}},
        {"name":" arm1 ","protocol":{"type":"text"}},
        {"name":"tpl","protocol":{"type":"ascii"}},
        {"name":"","protocol":{"type":"text"}},
        {"name":"PLC2"}]})")).object();
    CHECK(quartz::app::asmWordChannels(comm) == QStringList{QStringLiteral("PLC1"), QStringLiteral("PLC2")});
    CHECK(quartz::app::asmTextChannels(comm) == QStringList{QStringLiteral("arm1")});
    CHECK(quartz::app::asmTextChannels(QJsonObject()).isEmpty());
}

// 20261102 ZJH 第 2 刀 P3（D2；评审 Spec c1–c3）：另存为新配方时各装配工位的引擎变量——照抄当前抄基准 / 补偿、清 EWMA；源配方还没迁过时读旧的当前品种文件；
// 源文件坏了只按空读、不另存 .bad（另存为不动源配方）；全部缺省写一份空的（挡住旧品种文件之后迁进来）；普通工位不碰
TEST_CASE("k2-P3 fork assembly vars for a new recipe: copy keeps references and offsets and drops EWMA, falls back to the unmigrated legacy file, never touches a bad source, all-defaults writes an empty file") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRoot = tmp.path();
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("分叉"));
    AssemblyDef def;
    def.lstProducts = {QStringLiteral("A"), QStringLiteral("B")};
    def.nProduct = 1;   // 20261102 ZJH 记着的当前品种 B
    for (const QString& strName : {QStringLiteral("装配1"), QStringLiteral("装配2"), QStringLiteral("装配3")}) {
        quartz::vision::StationDef st;
        st.strName = strName;
        storeAssemblyDef(&st, def);
        sol.stations.push_back(st);
    }
    quartz::vision::StationDef plain;   // 20261102 ZJH 普通工位：不碰
    plain.strName = QStringLiteral("检测A");
    sol.stations.push_back(plain);
    QString strErr;
    // 20261102 ZJH 装配1：源配方 assets/甲 有文件（基准 + 补偿 + 学过的 EWMA）
    {
        AsmVarsStore src(asmRecipeVarsFile(strRoot, QStringLiteral("assets/甲"), QStringLiteral("装配1")), QStringLiteral("assets/甲"));
        src.update([](AsmVarsData& d) {
            d.mapRefs.insert(QStringLiteral("装配1·上料1"), AsmRefPose{10.0, 20.0, 0.5, QStringLiteral("相机1"), QString()});
            d.vecOffsetGroups[0].dX = 0.25;
            d.ewma.nUpdates = 9;
        });
        REQUIRE(src.save(&strErr));
    }
    // 20261102 ZJH 装配2：源配方还没有文件，旧的当前品种 B 那份在（A 那份不该被用）
    {
        const QString strData = strRoot + QStringLiteral("/assembly/装配2");
        AsmVarsStore b(asmLegacyProductVarsFile(strData, QStringLiteral("B")), QString());
        b.update([](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 0.5; });
        REQUIRE(b.save(&strErr));
        AsmVarsStore a(asmLegacyProductVarsFile(strData, QStringLiteral("A")), QString());
        a.update([](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 9.0; });
        REQUIRE(a.save(&strErr));
    }
    // 20261102 ZJH 装配3：源配方的文件是坏的
    const QString strBad = asmRecipeVarsFile(strRoot, QStringLiteral("assets/甲"), QStringLiteral("装配3"));
    REQUIRE(QDir().mkpath(QFileInfo(strBad).absolutePath()));
    {
        QFile f(strBad);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{ broken");
    }
    QStringList lstWarn;
    quartz::app::forkAssemblyRecipeVars(sol, strRoot, QStringLiteral("assets/甲"), QStringLiteral("assets/乙"), true, nullptr, &lstWarn);
    CHECK(lstWarn.isEmpty());
    auto fnRead = [&](const QString& strSt, const QString& strPrefix) {   // 20261102 ZJH 读新配方那一份
        AsmVarsStore s(asmRecipeVarsFile(strRoot, strPrefix, strSt), strPrefix);
        QString strW;
        s.load(&strW);
        return s.snapshot();
    };
    const AsmVarsData d1 = fnRead(QStringLiteral("装配1"), QStringLiteral("assets/乙"));
    CHECK(d1.mapRefs.value(QStringLiteral("装配1·上料1")).dY == 20.0);
    CHECK(d1.vecOffsetGroups[0].dX == 0.25);
    CHECK(d1.ewma.nUpdates == 0);                                  // 20261102 ZJH EWMA 清掉
    CHECK(fnRead(QStringLiteral("装配2"), QStringLiteral("assets/乙")).vecOffsetGroups[0].dX == 0.5);   // 20261102 ZJH 旧的当前品种 B 那份
    CHECK(QFileInfo::exists(asmRecipeVarsFile(strRoot, QStringLiteral("assets/乙"), QStringLiteral("装配3"))));   // 20261102 ZJH 坏源：写空的
    CHECK_FALSE(QFileInfo::exists(strBad + QStringLiteral(".bad")));   // 20261102 ZJH 源配方目录不动
    CHECK_FALSE(QFileInfo::exists(asmRecipeVarsFile(strRoot, QStringLiteral("assets/乙"), QStringLiteral("检测A"))));   // 20261102 ZJH 普通工位不碰
    // 20261102 ZJH 全部缺省：写空的（有文件，之后不会被旧品种文件迁进来）
    quartz::app::forkAssemblyRecipeVars(sol, strRoot, QStringLiteral("assets/甲"), QStringLiteral("assets/丙"), false, nullptr, &lstWarn);
    const QString strEmpty = asmRecipeVarsFile(strRoot, QStringLiteral("assets/丙"), QStringLiteral("装配2"));
    REQUIRE(QFileInfo::exists(strEmpty));
    CHECK(fnRead(QStringLiteral("装配2"), QStringLiteral("assets/丙")).vecOffsetGroups[0].dX == 0.0);
    CHECK(fnRead(QStringLiteral("装配1"), QStringLiteral("assets/丙")).mapRefs.isEmpty());
    QString strNote;
    CHECK_FALSE(asmMigrateLegacyVars(strEmpty, strRoot + QStringLiteral("/assembly/装配2"), QStringLiteral("B"), &strNote));   // 20261102 ZJH 有文件：不迁
}
