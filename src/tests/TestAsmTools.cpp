// 20261010 ZJH Q1-9 拍照定位与计算段工步（20261011 ZJH Q2a-T3 原「对位计算」拆成五个）（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、§5.2、裁定 Q1-d）的规格用例。
//
// 压舱的三条：
//   ① 一个拍照工步拍同一用途的全部位置：输出逐位置多行（点号、位置、x、y、角度、分数、成败）与拍照轴位，结果进引擎变量；
//   ② 部分失败：没定位成功的位置记为无效（旧的有效值不留着被误用）、找到的照记；工步 Failed + 错误码「拍照失败」；之后计算点名缺哪个；
//   ③ 计算读引擎变量（不读本轮结果表）：拍目标、拍对象、计算分三次触发也能算，输出写回引擎变量。
#include <doctest/doctest.h>
#include "AsmTestSupport.h"   // 工步夹具、场景端口
#include <QFile>
#include <QFileInfo>
#include <string>

using namespace quartz::assembly;
using quartz::abi::ResultTable;
using quartz::abi::ToolStatus;
using quartz::test::AsmStepRig;
using quartz::test::asmNodeOf;

TEST_CASE("Q1-9 拍照定位: 拍目标——全部目标位置一次拍，逐位置多行输出，进引擎变量（带拍照轴位）") {
    AsmStepRig rig(2);
    rig.pStage->setAxis(quartz::align::Axis3{0.1, -0.2, 0.05});   // 20261010 ZJH 平台不在零位：拍照轴位要记下来
    ResultTable t;
    const auto rep = rig.run(AsmAction::Target, &t);
    const auto* pNr = asmNodeOf(rep, trunk::kCapTarget);
    REQUIRE(pNr != nullptr);
    CHECK(pNr->status == ToolStatus::Ok);
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.ok")).value(0).toBool());
    const QVariantList lstPoint = t.scalar(QStringLiteral("拍照定位·目标.point"));
    REQUIRE(lstPoint.size() == 2);
    CHECK(lstPoint.at(0).toInt() == 1);
    CHECK(lstPoint.at(1).toInt() == 2);
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.position")).value(1).toString() == QStringLiteral("目标2"));
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.found")).size() == 2);
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.x")).size() == 2);
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.axisY")).value(0).toDouble() == doctest::Approx(-0.2));
    const AsmVarsData v = rig.pRt->vars().snapshot();
    REQUIRE(v.mapTargets.contains(2));
    CHECK(v.mapTargets.value(2).bValid);
    CHECK(v.mapTargets.value(2).axis.dD == doctest::Approx(0.05));
    CHECK(v.mapTargets.value(2).strPosition == QStringLiteral("目标2"));
    CHECK(v.mapObjects.isEmpty());   // 20261010 ZJH 拍目标不碰对象
    CHECK(rig.pPort->snaps() == 1);   // 20261010 ZJH 两个位置一次拍
}

// 20261013 ZJH Q10a-T3（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3、裁定 Q10a-R4）：拍照的节拍——
// 逐位置出帧时延、一拍偏差（帧时刻最晚 − 最早）、整拍耗时进输出；逐位置一条追踪子步（起点 = 被戳的时刻、时长 = 出帧时延）。
// 拿不到帧的位置时延 −1、不记子步；一帧都没拿到时偏差 −1
TEST_CASE("Q10a-T3 capture timing: per-position frame latency, the shot skew and the shot time go to the outputs; one trace sub-step per position") {
    AsmStepRig rig(2);
    rig.pPort->setLatencyUs(QStringLiteral("装配1·目标1"), 12000);
    rig.pPort->setLatencyUs(QStringLiteral("装配1·目标2"), 15500);
    ResultTable t;
    REQUIRE(rig.run(AsmAction::Target, &t).bOk);
    const QVariantList lstLat = t.scalar(QStringLiteral("拍照定位·目标.latencyMs"));
    REQUIRE(lstLat.size() == 2);
    CHECK(lstLat.at(0).toDouble() == doctest::Approx(12.0));
    CHECK(lstLat.at(1).toDouble() == doctest::Approx(15.5));
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.skewMs")).value(0).toDouble() == doctest::Approx(3.5));
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.shotMs")).value(0).toDouble() >= 15.0);   // 20261013 ZJH Q10a-T6 场景端口等到最晚那帧（15.5 ms）才回
    // 20261013 ZJH 追踪：拍目标节点下两条子步，名字是位置名、时长是出帧时延、同一刻被戳
    const QVector<AsmTraceEntry> vecTr = rig.pRt->trace().snapshot();
    REQUIRE_FALSE(vecTr.isEmpty());
    const AsmTraceNode* pNode = nullptr;
    for (const AsmTraceNode& n : vecTr.last().vecNodes) {
        if (n.strNode == trunk::kCapTarget) pNode = &n;
    }
    REQUIRE(pNode != nullptr);
    REQUIRE(pNode->vecSub.size() == 2);
    CHECK(pNode->vecSub.at(0).strStep == QStringLiteral("目标1"));
    CHECK(pNode->vecSub.at(0).nUs == 12000);
    CHECK(pNode->vecSub.at(1).strStep == QStringLiteral("目标2"));
    CHECK(pNode->vecSub.at(1).nUs == 15500);
    CHECK(pNode->vecSub.at(0).nStartUs == pNode->vecSub.at(1).nStartUs);
    CHECK(pNode->vecSub.at(0).bOk);
    // 20261013 ZJH 一个位置没设时延（端口不给被戳 / 帧时刻）：它的时延 −1、不记子步；偏差只看拿到帧的那一个 = 0
    AsmStepRig rig2(2);
    rig2.pPort->setLatencyUs(QStringLiteral("装配1·目标2"), 8000);
    ResultTable t2;
    REQUIRE(rig2.run(AsmAction::Target, &t2).bOk);
    const QVariantList lstLat2 = t2.scalar(QStringLiteral("拍照定位·目标.latencyMs"));
    REQUIRE(lstLat2.size() == 2);
    CHECK(lstLat2.at(0).toDouble() == doctest::Approx(-1.0));
    CHECK(lstLat2.at(1).toDouble() == doctest::Approx(8.0));
    CHECK(t2.scalar(QStringLiteral("拍照定位·目标.skewMs")).value(0).toDouble() == doctest::Approx(0.0));
    const QVector<AsmTraceEntry> vecTr2 = rig2.pRt->trace().snapshot();
    REQUIRE_FALSE(vecTr2.isEmpty());
    for (const AsmTraceNode& n : vecTr2.last().vecNodes) {
        if (n.strNode == trunk::kCapTarget) CHECK(n.vecSub.size() == 1);
    }
    // 20261013 ZJH 都没设：两个 −1、偏差 −1
    AsmStepRig rig3(2);
    ResultTable t3;
    REQUIRE(rig3.run(AsmAction::Target, &t3).bOk);
    CHECK(t3.scalar(QStringLiteral("拍照定位·目标.latencyMs")).value(0).toDouble() == doctest::Approx(-1.0));
    CHECK(t3.scalar(QStringLiteral("拍照定位·目标.skewMs")).value(0).toDouble() == doctest::Approx(-1.0));
}

TEST_CASE("Q1-9 拍照定位: 一个位置没找到——工步 Failed、错误码拍照失败；找到的照记、没找到的记无效；随后计算点名缺的点") {
    AsmStepRig rig(2);
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);   // 20261010 ZJH 先拍一次全成：对象 2 有一份旧的有效值
    REQUIRE(rig.pRt->vars().snapshot().mapObjects.value(2).bValid);
    rig.pPort->setLost(QStringLiteral("装配1·对象2"), true);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Object, &t);
    const auto* pNr = asmNodeOf(rep, trunk::kCapObject);
    REQUIRE(pNr != nullptr);
    CHECK(pNr->status == ToolStatus::Failed);
    CHECK(pNr->strErr.contains(QStringLiteral("对象2")));
    CHECK_FALSE(t.scalar(QStringLiteral("拍照定位·对象.ok")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("拍照定位·对象.err")).value(0).toInt() == static_cast<int>(AsmErr::CaptureFailed));
    const QVariantList lstFound = t.scalar(QStringLiteral("拍照定位·对象.found"));
    REQUIRE(lstFound.size() == 2);
    CHECK(lstFound.at(0).toBool());
    CHECK_FALSE(lstFound.at(1).toBool());
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.mapObjects.value(1).bValid);
    CHECK_FALSE(v.mapObjects.value(2).bValid);   // 20261010 ZJH 旧的有效值被这次的失败盖掉
    ResultTable t2;
    const auto rep2 = rig.run(AsmAction::Compute, &t2);
    // 20261011 ZJH Q2a-T3：缺点在计算段第一个工步（像素转世界）就点名；下游工步说上游没算成
    const auto* pP2w = asmNodeOf(rep2, trunk::kPixelToWorld);
    REQUIRE(pP2w != nullptr);
    CHECK(pP2w->status == ToolStatus::Failed);
    CHECK(t2.scalar(QStringLiteral("像素转世界.err")).value(0).toInt() == static_cast<int>(AsmErr::MissingMarks));
    CHECK(pP2w->strErr.contains(QStringLiteral("对象2")));
    const auto* pComp = asmNodeOf(rep2, trunk::kCompensate);
    REQUIRE(pComp != nullptr);
    CHECK(pComp->status == ToolStatus::Failed);
    CHECK(pComp->strErr.contains(trunk::kPixelToWorld));
}

TEST_CASE("Q1-9 拍照定位: 端口整次拍不到（超时）——工步 Failed、拍照失败；超时时长参数生效范围") {
    AsmStepRig rig(1);
    rig.pPort->setFailAll(true);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Target, &t);
    CHECK(asmNodeOf(rep, trunk::kCapTarget)->status == ToolStatus::Failed);
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.err")).value(0).toInt() == static_cast<int>(AsmErr::CaptureFailed));
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("role"), 0);
    ps.set(QStringLiteral("timeoutMs"), 999999);   // 20261010 ZJH 超上限：校验钳到 60000（不拒）
    QString strErr;
    CHECK(quartz::vision::FlowEngine::applyParams(rig.inst, trunk::kCapTarget, ps, &strErr));
}

TEST_CASE("Q2a-T3 计算段: 拍目标、拍对象、计算分三次触发——五个工步都跑成，出 A / P / C，写回引擎变量") {
    AsmStepRig rig(2);
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Compute, &t);
    for (const QString& strNode : {trunk::kPixelToWorld, trunk::kCompensate, trunk::kAlignSolve, trunk::kJudge, trunk::kMotionOut}) {
        const auto* pNr = asmNodeOf(rep, strNode);
        REQUIRE(pNr != nullptr);
        INFO(strNode.toStdString(), "：", pNr->strErr.toStdString());
        CHECK(pNr->status == ToolStatus::Ok);
        CHECK(t.scalar(strNode + QStringLiteral(".ok")).value(0).toBool());
    }
    CHECK(t.scalar(QStringLiteral("像素转世界.point")).size() == 2);         // 20261011 ZJH 逐点两行
    CHECK(t.scalar(QStringLiteral("像素转世界.objX")).size() == 2);
    CHECK(t.scalar(QStringLiteral("补偿.group")).value(0).toInt() == 0);    // 20261011 ZJH 缺省第 0 组
    CHECK(t.scalar(QStringLiteral("对位求解.n")).value(0).toInt() == 2);
    CHECK_FALSE(t.scalar(QStringLiteral("超限与精度判定.overrun")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("超限与精度判定.dD")).isEmpty() == false);
    const quartz::align::Axis3 a{t.scalar(QStringLiteral("运动输出.axisX")).value(0).toDouble(),
                                 t.scalar(QStringLiteral("运动输出.axisY")).value(0).toDouble(),
                                 t.scalar(QStringLiteral("运动输出.axisD")).value(0).toDouble()};
    double dMm = 0, dDeg = 0;
    rig.scene.residual(a, &dMm, &dDeg);
    CHECK(dMm < 1e-6);   // 20261010 ZJH 把平台摆到 A 就对好
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.bHasOutput);
    CHECK(v.axisOutput.dX == doctest::Approx(a.dX));
}

TEST_CASE("Q2a-T3 计算段: 超限是判定不是失败——判定节点状态 Ok、ok 假、错误码超限；运动输出照样算出 A") {
    AsmStepRig rig(2);
    AssemblyDef d = rig.pRt->def();
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    // 20261010 ZJH 超限收紧到 0.01：这次的平台偏差（0.3 mm 级）一定超（运行时换定义即生效，不用重装）
    d.limits = quartz::align::AxisMoveLimit{0.01, 0.01, 0.01, -0.01, -0.01, -0.01};
    rig.pRt->setDef(d);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Compute, &t);
    CHECK(asmNodeOf(rep, trunk::kJudge)->status == ToolStatus::Ok);
    CHECK_FALSE(t.scalar(QStringLiteral("超限与精度判定.ok")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("超限与精度判定.overrun")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("超限与精度判定.err")).value(0).toInt() == static_cast<int>(AsmErr::OverRun));
    CHECK(asmNodeOf(rep, trunk::kMotionOut)->status == ToolStatus::Ok);
    CHECK(t.scalar(QStringLiteral("运动输出.axisX")).isEmpty() == false);
}

TEST_CASE("Q2a-T3 计算段参数取自运行时镜像：换补偿组、求解方法即生效；只改工具实例（编辑区那份）不影响生产") {
    AsmStepRig rig(2);
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    rig.pRt->vars().update([](AsmVarsData& d) { d.vecOffsetGroups[3] = quartz::align::OffsetEntry{0.05, -0.02, 0.1}; });
    ResultTable t0;
    rig.run(AsmAction::Compute, &t0);
    const double dA0 = t0.scalar(QStringLiteral("运动输出.axisX")).value(0).toDouble();   // 20261011 ZJH 第 0 组（全零）时的 A
    // 20261011 ZJH ① 只改工具实例：镜像没变 → 结果不变
    quartz::abi::ParamSet psInst;
    psInst.set(QStringLiteral("group"), 3);
    QString strErr;
    REQUIRE(quartz::vision::FlowEngine::applyParams(rig.inst, trunk::kCompensate, psInst, &strErr));
    ResultTable t1;
    rig.run(AsmAction::Compute, &t1);
    CHECK(t1.scalar(QStringLiteral("补偿.group")).value(0).toInt() == 0);
    CHECK(t1.scalar(QStringLiteral("运动输出.axisX")).value(0).toDouble() == dA0);
    // 20261011 ZJH ② 镜像换成第 3 组：用上了（补偿量与 A 都变）
    rig.setParams(trunk::kCompensate, {{QStringLiteral("group"), 3}});
    ResultTable t2;
    rig.run(AsmAction::Compute, &t2);
    CHECK(t2.scalar(QStringLiteral("补偿.group")).value(0).toInt() == 3);
    CHECK(t2.scalar(QStringLiteral("补偿.offX")).value(0).toDouble() == doctest::Approx(0.05));
    CHECK(t2.scalar(QStringLiteral("运动输出.axisX")).value(0).toDouble() != dA0);
    // 20261011 ZJH ③ 求解方法改刚体：2 点照样对好
    rig.setParams(trunk::kCompensate, {{QStringLiteral("group"), 0}});
    rig.setParams(trunk::kAlignSolve, {{QStringLiteral("method"), 1}});
    ResultTable t3;
    rig.run(AsmAction::Compute, &t3);
    const quartz::align::Axis3 a{t3.scalar(QStringLiteral("运动输出.axisX")).value(0).toDouble(),
                                 t3.scalar(QStringLiteral("运动输出.axisY")).value(0).toDouble(),
                                 t3.scalar(QStringLiteral("运动输出.axisD")).value(0).toDouble()};
    double dMm = 0, dDeg = 0;
    rig.scene.residual(a, &dMm, &dDeg);
    CHECK(dMm < 1e-6);
    CHECK(t3.scalar(QStringLiteral("对位求解.branch")).value(0).toInt() == static_cast<int>(quartz::align::SolveBranch::Optimize));
}

TEST_CASE("Q1-9 引擎变量一轮结束落一次盘（裁定 Q1-h）：拍目标后文件里有目标；关掉落盘（评测用）就不写") {
    AsmStepRig rig(2);
    const QString strFile = rig.pRt->vars().filePath();
    QFile::remove(strFile);
    rig.run(AsmAction::Target);
    REQUIRE(QFile::exists(strFile));
    AsmVarsStore again(QFileInfo(strFile).absolutePath());
    QString strWarn;
    REQUIRE(again.load(rig.pRt->def().productName(), &strWarn));
    CHECK(again.snapshot().mapTargets.value(2).bValid);
    QFile::remove(strFile);
    rig.pRt->setPersist(false);
    rig.run(AsmAction::Object);
    CHECK_FALSE(QFile::exists(strFile));
}

TEST_CASE("Q1-9 注册: 内置工具都注册上（Q2a-T3 计算段五个，旧「对位计算」没了）；同一张表再注册一次报重名") {
    quartz::vision::ToolRegistry reg;
    auto pDir = std::make_shared<AsmRuntimeDirectory>();
    QString strErr;
    REQUIRE(registerAssemblyTools(reg, pDir, &strErr));
    for (const char* sz : {kTypeAction, kTypeCapture, kTypePixelToWorld, kTypeCompensate, kTypeAlignSolve, kTypeJudge, kTypeMotionOut, kTypeLoop, kTypeRecheck}) {
        CHECK(reg.has(QLatin1String(sz)));
    }
    CHECK_FALSE(reg.has(QStringLiteral("AsmSolve")));
    CHECK_FALSE(registerAssemblyTools(reg, pDir, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// 20261014 ZJH Q10a 评审 A-I3：帧早于被戳（同步线上别的触发源 / 旧帧）出帧时延记 0，不记成 −1（−1 专指没拿到帧），子步也不写「没出帧」
TEST_CASE("Q10a review capture timing: a frame earlier than its trigger counts as zero latency, not as no frame") {
    AsmStepRig rig(2);
    rig.pPort->setLatencyUs(QStringLiteral("装配1·目标1"), -3000);
    rig.pPort->setLatencyUs(QStringLiteral("装配1·目标2"), 12000);
    ResultTable t;
    REQUIRE(rig.run(AsmAction::Target, &t).bOk);
    const QVariantList lstLat = t.scalar(QStringLiteral("拍照定位·目标.latencyMs"));
    REQUIRE(lstLat.size() == 2);
    CHECK(lstLat.at(0).toDouble() == 0.0);
    CHECK(lstLat.at(1).toDouble() == doctest::Approx(12.0));
}
