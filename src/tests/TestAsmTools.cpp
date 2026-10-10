// 20261010 ZJH Q1-9 拍照定位与对位计算两个工步（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、§5.2、裁定 Q1-d）的规格用例。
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
    const auto* pSolve = asmNodeOf(rep2, trunk::kSolve);
    REQUIRE(pSolve != nullptr);
    CHECK(pSolve->status == ToolStatus::Failed);
    CHECK(t2.scalar(QStringLiteral("对位计算.err")).value(0).toInt() == static_cast<int>(AsmErr::MissingMarks));
    CHECK(pSolve->strErr.contains(QStringLiteral("对象2")));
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

TEST_CASE("Q1-9 对位计算: 拍目标、拍对象、计算分三次触发——计算读引擎变量，出 A / P / C，写回引擎变量") {
    AsmStepRig rig(2);
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Compute, &t);
    const auto* pNr = asmNodeOf(rep, trunk::kSolve);
    REQUIRE(pNr != nullptr);
    INFO(pNr->strErr.toStdString());
    CHECK(pNr->status == ToolStatus::Ok);
    CHECK(t.scalar(QStringLiteral("对位计算.ok")).value(0).toBool());
    CHECK_FALSE(t.scalar(QStringLiteral("对位计算.overrun")).value(0).toBool());
    const quartz::align::Axis3 a{t.scalar(QStringLiteral("对位计算.axisX")).value(0).toDouble(),
                                 t.scalar(QStringLiteral("对位计算.axisY")).value(0).toDouble(),
                                 t.scalar(QStringLiteral("对位计算.axisD")).value(0).toDouble()};
    double dMm = 0, dDeg = 0;
    rig.scene.residual(a, &dMm, &dDeg);
    CHECK(dMm < 1e-6);   // 20261010 ZJH 把平台摆到 A 就对好
    CHECK(t.scalar(QStringLiteral("对位计算.dD")).isEmpty() == false);
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.bHasOutput);
    CHECK(v.axisOutput.dX == doctest::Approx(a.dX));
}

TEST_CASE("Q1-9 对位计算: 超限是判定不是失败——状态 Ok、ok 假、错误码超限") {
    AsmStepRig rig(2);
    AssemblyDef d = rig.pRt->def();
    rig.run(AsmAction::Target);
    rig.run(AsmAction::Object);
    // 20261010 ZJH 超限收紧到 0.01：这次的平台偏差（0.3 mm 级）一定超（运行时换定义即生效，不用重装）
    d.limits = quartz::align::AxisMoveLimit{0.01, 0.01, 0.01, -0.01, -0.01, -0.01};
    rig.pRt->setDef(d);
    ResultTable t;
    const auto rep = rig.run(AsmAction::Compute, &t);
    CHECK(asmNodeOf(rep, trunk::kSolve)->status == ToolStatus::Ok);
    CHECK_FALSE(t.scalar(QStringLiteral("对位计算.ok")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("对位计算.overrun")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("对位计算.err")).value(0).toInt() == static_cast<int>(AsmErr::OverRun));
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

TEST_CASE("Q1-9 注册: 五个内置工具都注册上；同一张表再注册一次报重名") {
    quartz::vision::ToolRegistry reg;
    auto pDir = std::make_shared<AsmRuntimeDirectory>();
    QString strErr;
    REQUIRE(registerAssemblyTools(reg, pDir, &strErr));
    for (const char* sz : {kTypeAction, kTypeCapture, kTypeSolve, kTypeLoop, kTypeRecheck}) CHECK(reg.has(QLatin1String(sz)));
    CHECK_FALSE(registerAssemblyTools(reg, pDir, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}
