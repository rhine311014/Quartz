// 20261010 ZJH Q1-9 闭环对位（复合节点）与复检（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.3、§5.4）的规格用例。
//
// 压舱的四条：
//   ① 全流程（拍目标 → 闭环对位 → 复检）在像素级虚拟场景 + 仿真平台上收敛：N = 1 / 2 / 4，每点一台相机管目标与对象两个位置，
//      起始放偏 (0.3, −0.2, 0.8°)、定位噪声 0.05 px，三轮内收敛、复检残差 < 0.005 mm（与 0.005°），平台真的走到了对的位置；
//   ② 欠冲（走到率 0.9）照样收敛；次数用完（maxTimes = 1、走到率 0.5）判没收敛（状态 Ok、ok 假、错误码 10）；超限不动平台、判超限；
//   ③ 停止旗在等到位时置位：闭环协作退出、记被中止；没有运动输出：配置错；
//   ④ 工步追踪：闭环节点下挂每轮的子步（拍对象 / 计算 / 下发并等到位），轮次连续。
#include <doctest/doctest.h>
#include "AsmTestSupport.h"   // 工步夹具、场景端口
#include <QThread>
#include <string>
#include <thread>

using namespace quartz::assembly;
using quartz::abi::ResultTable;
using quartz::abi::ToolStatus;
using quartz::test::AsmStepRig;
using quartz::test::asmNodeOf;

TEST_CASE("Q1-9 全流程: N = 1 / 2 / 4 放偏 (0.3, −0.2, 0.8°)、噪声 0.05 px——三轮内收敛，复检残差 < 0.005 mm / 0.005°，平台真到位") {
    for (int n : {1, 2, 4}) {
        AsmStepRig rig(n);
        rig.scene.dNoisePx = 0.05;
        ResultTable t;
        const auto rep = rig.run(AsmAction::Full, &t);
        INFO("N = ", n);
        const auto* pLoop = asmNodeOf(rep, trunk::kLoop);
        REQUIRE(pLoop != nullptr);
        INFO("闭环：", pLoop->strErr.toStdString());
        CHECK(pLoop->status == ToolStatus::Ok);
        CHECK(t.scalar(QStringLiteral("闭环对位.ok")).value(0).toBool());
        CHECK(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
        const int nLoops = t.scalar(QStringLiteral("闭环对位.loops")).value(0).toInt();
        CHECK(nLoops >= 1);
        CHECK(nLoops <= 3);
        const auto* pRe = asmNodeOf(rep, trunk::kRecheck);
        REQUIRE(pRe != nullptr);
        CHECK(pRe->status == ToolStatus::Ok);
        CHECK(t.scalar(QStringLiteral("复检.ok")).value(0).toBool());
        CHECK(std::fabs(t.scalar(QStringLiteral("复检.dX")).value(0).toDouble()) < 0.005);
        CHECK(std::fabs(t.scalar(QStringLiteral("复检.dY")).value(0).toDouble()) < 0.005);
        CHECK(std::fabs(t.scalar(QStringLiteral("复检.dD")).value(0).toDouble()) < 0.005);
        double dMm = 0, dDeg = 0;
        rig.scene.residual(rig.pStage->axis(), &dMm, &dDeg);
        CHECK(dMm < 0.005);
        CHECK(dDeg < 0.005);
        CHECK(rep.bOk);
        const AsmVarsData v = rig.pRt->vars().snapshot();
        CHECK(v.bHasResidual);
    }
}

TEST_CASE("Q1-9 闭环: 欠冲（走到率 0.9）照样收敛；次数用完判没收敛（状态 Ok、ok 假、错误码 10）") {
    AsmStepRig rig(2);
    rig.pStage->setGain(0.9);
    ResultTable t;
    rig.run(AsmAction::Full, &t);
    CHECK(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("闭环对位.loops")).value(0).toInt() >= 2);   // 20261010 ZJH 欠冲要多走
    AsmStepRig rig2(2);
    rig2.pStage->setGain(0.5);
    rig2.setParams(trunk::kLoop, {{QStringLiteral("maxTimes"), 1}});
    ResultTable t2;
    const auto rep2 = rig2.run(AsmAction::Full, &t2);
    CHECK(asmNodeOf(rep2, trunk::kLoop)->status == ToolStatus::Ok);
    CHECK_FALSE(t2.scalar(QStringLiteral("闭环对位.ok")).value(0).toBool());
    CHECK_FALSE(t2.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(t2.scalar(QStringLiteral("闭环对位.err")).value(0).toInt() == static_cast<int>(AsmErr::NotConverged));
    CHECK(rig2.pStage->moveCount() == 1);
}

TEST_CASE("Q2a-T3 闭环: 精度取「超限与精度判定」节点的参数（经运行时镜像）——精度放宽到 1 mm / 1°，下发一次就收尾") {
    AsmStepRig rig(2);
    rig.pStage->setGain(0.5);   // 20261011 ZJH 走一半：缺省精度 0.005 要走好几次
    rig.setParams(trunk::kJudge, {{QStringLiteral("precX"), 1.0}, {QStringLiteral("precY"), 1.0}, {QStringLiteral("precD"), 1.0}});
    ResultTable t;
    const auto rep = rig.run(AsmAction::Full, &t);
    INFO(asmNodeOf(rep, trunk::kLoop)->strErr.toStdString());
    CHECK(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("闭环对位.loops")).value(0).toInt() == 1);   // 20261011 ZJH 第一轮必动，第二轮就在精度内
    CHECK(rig.pStage->moveCount() == 1);
}

TEST_CASE("Q1-9 闭环: 超限——不动平台、判超限（状态 Ok、ok 假、错误码 8）") {
    AsmStepRig rig(2);
    AssemblyDef d = rig.pRt->def();
    d.limits = quartz::align::AxisMoveLimit{0.01, 0.01, 0.01, -0.01, -0.01, -0.01};
    rig.pRt->setDef(d);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Full, &t);
    CHECK(asmNodeOf(rep, trunk::kLoop)->status == ToolStatus::Ok);
    CHECK(t.scalar(QStringLiteral("闭环对位.err")).value(0).toInt() == static_cast<int>(AsmErr::OverRun));
    CHECK(rig.pStage->moveCount() == 0);
}

TEST_CASE("Q1-9 闭环: 等到位时停止旗置位——协作退出、记被中止；没有运动输出——配置错") {
    AsmStepRig rig(2);
    rig.pStage->setDelayMs(400);
    std::thread stopper([&rig] { QThread::msleep(80); rig.bStop.store(true); });
    ResultTable t;
    const auto rep = rig.run(AsmAction::Full, &t);
    stopper.join();
    const auto* pLoop = asmNodeOf(rep, trunk::kLoop);
    REQUIRE(pLoop != nullptr);
    CHECK(pLoop->status == ToolStatus::Aborted);
    CHECK(t.scalar(QStringLiteral("闭环对位.err")).value(0).toInt() == static_cast<int>(AsmErr::Aborted));
    AsmStepRig rig2(2, 0.3, -0.2, 0.8, false);   // 20261010 ZJH 没接运动输出
    ResultTable t2;
    const auto rep2 = rig2.run(AsmAction::Full, &t2);
    CHECK(asmNodeOf(rep2, trunk::kLoop)->status == ToolStatus::Failed);
    CHECK(t2.scalar(QStringLiteral("闭环对位.err")).value(0).toInt() == static_cast<int>(AsmErr::Config));
}

TEST_CASE("Q1-9 复检: 不动平台直接复检——残差 = 当前偏差，超差判 NG（状态 Ok、ok 假、错误码 11）") {
    AsmStepRig rig(2);
    rig.run(AsmAction::Target);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Recheck, &t);
    CHECK(asmNodeOf(rep, trunk::kRecheck)->status == ToolStatus::Ok);
    CHECK_FALSE(t.scalar(QStringLiteral("复检.ok")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("复检.err")).value(0).toInt() == static_cast<int>(AsmErr::RecheckOutOfTol));
    CHECK(std::fabs(t.scalar(QStringLiteral("复检.dD")).value(0).toDouble()) == doctest::Approx(0.8).epsilon(1e-6));
}

TEST_CASE("Q1-9 工步追踪: 闭环节点下挂每轮子步，轮次从 1 连续，每轮有拍对象与计算，动了的轮次有下发") {
    AsmStepRig rig(2);
    rig.run(AsmAction::Full);
    const QVector<AsmTraceEntry> vec = rig.pRt->trace().snapshot();
    REQUIRE(vec.size() == 1);
    const AsmTraceNode* pLoop = nullptr;
    for (const AsmTraceNode& n : vec.at(0).vecNodes) {
        if (n.strNode == trunk::kLoop) pLoop = &n;
    }
    REQUIRE(pLoop != nullptr);
    REQUIRE(pLoop->vecSub.size() >= 3);
    int nLastRound = 0;
    int nMoves = 0;
    for (const AsmTraceSub& s : pLoop->vecSub) {
        CHECK(s.nRound >= nLastRound);
        CHECK(s.nRound <= nLastRound + 1);
        nLastRound = s.nRound;
        if (s.strStep == QStringLiteral("下发并等到位")) ++nMoves;
        CHECK(s.nStartUs >= 0);
    }
    CHECK(nMoves == rig.pStage->moveCount());
    CHECK(vec.at(0).eAction == AsmAction::Full);
}

TEST_CASE("Q1 评审 C1 装配工步只在装配工位的运行器里跑：不经「节点开始」钩子的一轮（编辑区试跑 / 单跑）拍照、计算、闭环、复检一律配置错，平台不动、引擎变量不写") {
    AsmStepRig rig(2);
    const quint64 nRevBefore = rig.pRt->vars().revision();   // 20261010 ZJH 引擎变量的改动计数
    const int nMovesBefore = rig.pStage->moveCount();         // 20261010 ZJH 平台动过几次
    ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Full, &t, false);   // 20261010 ZJH 不经生产钩子
    for (const QString& strNode : {trunk::kCapTarget, trunk::kLoop, trunk::kRecheck}) {
        INFO(strNode.toStdString());
        const quartz::vision::NodeReport* pNode = asmNodeOf(rep, strNode);
        REQUIRE(pNode != nullptr);
        CHECK(pNode->status == ToolStatus::ConfigError);
        CHECK(pNode->strErr.contains(QStringLiteral("运行器")));
    }
    CHECK(rig.pStage->moveCount() == nMovesBefore);       // 20261010 ZJH 平台没动
    CHECK(rig.pRt->vars().revision() == nRevBefore);      // 20261010 ZJH 引擎变量一个字没写
    // 20261010 ZJH 同一个台架经生产钩子跑：照常拍照、闭环、平台动
    ResultTable t2;
    const quartz::vision::RunReport rep2 = rig.run(AsmAction::Full, &t2);
    REQUIRE(asmNodeOf(rep2, trunk::kLoop) != nullptr);
    CHECK(asmNodeOf(rep2, trunk::kLoop)->status == ToolStatus::Ok);
    CHECK(rig.pStage->moveCount() > nMovesBefore);
}
