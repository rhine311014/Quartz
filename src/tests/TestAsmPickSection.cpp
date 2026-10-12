// 20261013 ZJH Q9c-T3 拾取段（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3–§4、裁定 Q9c-R4–R7 / R11 / R12 / R20）：
// 主干的拾取段与动作 7 / 8、拍料写料表、拾取求解（示教的两种抓取位来源、拾取、分槽不回落、一个带角度的 Mark）、引擎变量的料与拾取段往返、拍照阶段、重放。
// 步进夹具：场景点 2 / 3 当料盘里料的两个 Mark（世界里固定 = 场景的「目标」点），料盘相机是场景相机 2；料挪位 = 改这两个点。
// 用例名一律 ASCII 前缀（过滤用 -sf=*TestAsmPickSection*）
#include <doctest/doctest.h>
#include "AlignAngle.h"        // align::rotateDeg
#include "AsmReplay.h"         // asmReplay
#include "AsmTestSupport.h"    // 步进夹具
#include "AsmToolsPick.h"      // 被测：拾取求解
#include "AsmToolsSlot.h"      // 被测：拍照阶段节点
#include "AsmTrunk.h"          // 被测：拾取段
#include "AsmVars.h"           // 被测：引擎变量的料与拾取段
#include "Logger.h"            // 20261013 ZJH Q9c-T4 示教审计收进内存
#include <QMutex>
#include <QTemporaryDir>
#include "AsmStepCore.h"       // 被测：asmPartFrameOf
#include "ToolRegistry.h"      // 按类型建工具
#include "ResultTable.h"     // abi::ResultTable
#include "ToolContext.h"     // abi::ToolContext
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <limits>
#include <string>

using namespace quartz::assembly;
namespace qal = quartz::align;
using quartz::test::AsmRigPos;
using quartz::test::AsmStepRig;
using quartz::test::AsmVirtualScene;

namespace {

const qal::Vec2 kL0{-6.0, 1.5};   // 20261013 ZJH 料上 Mark0 的位置（料局部坐标）
const qal::Vec2 kL1{9.0, 1.5};    // 20261013 ZJH 料上 Mark1 的位置

// 20261013 ZJH 料的世界位姿
struct PartPose {
    double dX, dY, dDeg;
};

// 20261013 ZJH 把料摆到 w：场景点 2 / 3 = 料的两个 Mark（角度都取料的朝向）
void placePart(AsmVirtualScene& s, const PartPose& w) {
    s.vecTarget[1] = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(kL0, w.dDeg);
    s.vecTargetDeg[1] = w.dDeg;
    s.vecTarget[2] = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(kL1, w.dDeg);
    s.vecTargetDeg[2] = w.dDeg;
}

// 20261013 ZJH 场景：一个对位点（相机 1）+ 料盘相机 2 对着 (100, 50)；料先摆在 (100, 50, 3°)
void pickScene(AsmVirtualScene& s) {
    s.setupPoints(1, 0.3, -0.2, 0.8);
    for (int k = 0; k < 2; ++k) {   // 20261013 ZJH 场景点 2 / 3：料的两个 Mark（对象那一份不用，摆成一样免得残差函数越界）
        s.vecTarget.push_back(qal::Vec2{});
        s.vecTargetDeg.push_back(0.0);
        s.vecObject0.push_back(qal::Vec2{});
        s.vecObjectDeg0.push_back(0.0);
    }
    quartz::test::AsmSimCamera cam;   // 20261013 ZJH 料盘相机：0.02 mm / px，装歪 0.5°
    cam.vCenterWorld = qal::Vec2{100.0, 50.0};
    cam.dScale = 0.02;
    cam.dRotDeg = 0.5;
    s.vecCam.push_back(cam);
    placePart(s, PartPose{100.0, 50.0, 3.0});
}

// 20261013 ZJH 位置表：点 1 的目标 / 对象（相机 1）+ 料（料盘相机 2，nParts 个 Mark）
QVector<AsmRigPos> pickLayout(int nParts) {
    QVector<AsmRigPos> vec;
    AsmRigPos t;
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("相机1");
    t.nCam = 1;
    t.eRole = AsmRole::Target;
    vec << t;
    AsmRigPos o = t;
    o.strName = QStringLiteral("对象1");
    o.eRole = AsmRole::Object;
    o.bTargetMark = false;
    vec << o;
    for (int k = 1; k <= nParts; ++k) {
        AsmRigPos p;
        p.strName = QStringLiteral("料%1").arg(k);
        p.strCamera = QStringLiteral("料盘");
        p.nCam = 2;
        p.eRole = AsmRole::Part;
        p.nPoint = k;
        p.nScenePoint = k + 1;
        p.bTargetMark = true;   // 20261013 ZJH 世界里固定
        vec << p;
    }
    return vec;
}

// 20261013 ZJH 开拾取段
void enablePick(AssemblyDef& d) { d.sections.bPick = true; }

// 20261013 ZJH 结果表里的标量
QVariant scalar(const quartz::abi::ResultTable& t, const QString& strNode, const char* szField) {
    const QVariantList lst = t.scalar(strNode + QLatin1Char('.') + QLatin1String(szField));
    return lst.isEmpty() ? QVariant() : lst.first();
}

// 20261013 ZJH 拾取求解输出的抓取位姿
qal::Axis3 pickAxisOf(const quartz::abi::ResultTable& t) {
    return qal::Axis3{scalar(t, trunk::kPickSolve, "axisX").toDouble(), scalar(t, trunk::kPickSolve, "axisY").toDouble(),
                      scalar(t, trunk::kPickSolve, "axisD").toDouble()};
}

// 20261013 ZJH 节点报告里的原因
std::string whyOf(const quartz::vision::RunReport& rep, const QString& strNode) {
    const quartz::vision::NodeReport* p = quartz::test::asmNodeOf(rep, strNode);
    return p ? p->strErr.toStdString() : std::string("(no report)");
}

// 20261013 ZJH 主干里某个节点的前驱（按连线顺序）
QStringList predsOf(const quartz::vision::Flow& f, const QString& strNode) {
    QStringList lst;
    for (const quartz::vision::FlowEdge& e : f.edges) {
        if (e.strTo == strNode) lst << e.strFrom;
    }
    return lst;
}

}   // namespace

TEST_CASE("Q9c-T3 trunk: the pick section (gate, part capture, pick solve) comes last and only when present; the capture shoots parts; pick-only is head + calib + pick") {
    AssemblyDef g;   // 20261013 ZJH 引擎变量不看位置表：主干只看模板与可选工段
    const quartz::vision::Flow f0 = generateTrunk(g, nullptr);
    CHECK(f0.node(trunk::kGatePick) == nullptr);
    CHECK(f0.nodes.size() == 19);   // 20261013 ZJH 没开拾取的老方案：逐节点不变
    g.sections.bPick = true;
    const quartz::vision::Flow f1 = generateTrunk(g, nullptr);
    REQUIRE(f1.node(trunk::kGatePick) != nullptr);
    REQUIRE(f1.node(trunk::kCapPart) != nullptr);
    REQUIRE(f1.node(trunk::kPickSolve) != nullptr);
    CHECK(f1.nodes.size() == 22);
    CHECK(f1.node(trunk::kPickSolve)->strType == QLatin1String(kTypePick));
    CHECK(f1.node(trunk::kCapPart)->params.value(QStringLiteral("role")).toInt() == static_cast<int>(AsmRole::Part));
    CHECK(predsOf(f1, trunk::kGatePick) == QStringList{trunk::kAction, trunk::kCalibSave});
    CHECK(predsOf(f1, trunk::kCapPart) == QStringList{trunk::kGatePick});
    CHECK(predsOf(f1, trunk::kPickSolve) == QStringList{trunk::kCapPart});
    QString strWhy;
    CHECK_MESSAGE(trunkMatches(f1, g, &strWhy), strWhy.toStdString());
    CHECK_FALSE(trunkMatches(f0, g, &strWhy));   // 20261013 ZJH 开了拾取、主干还是老的：结构校验认得出
    bool bSeen = false;   // 20261013 ZJH 主干清单：拾取段两个工步只跑在 7 / 8（循环上限一处定，原来写死到标定，拾取段的动作清单为空）
    for (const AsmTrunkStep& st : trunkSteps(g)) {
        if (st.strNode != trunk::kPickSolve) continue;
        bSeen = true;
        CHECK(st.vecActions == QVector<AsmAction>{AsmAction::PickTeach, AsmAction::Pick});
        CHECK(st.nStage == 2);
    }
    CHECK(bSeen);
    AssemblyDef pk;   // 20261013 ZJH 只拾取：头 + 标定段 4 个 + 拾取段 3 个
    pk.strTemplate = kAsmTemplatePick;
    const quartz::vision::Flow fp = generateTrunk(pk, nullptr);
    CHECK(fp.nodes.size() == 8);
    CHECK(fp.node(trunk::kCapTarget) == nullptr);
    CHECK(predsOf(fp, trunk::kGateCalib) == QStringList{trunk::kAction});
    CHECK(predsOf(fp, trunk::kGatePick) == QStringList{trunk::kAction, trunk::kCalibSave});
    CHECK_MESSAGE(trunkMatches(fp, pk, &strWhy), strWhy.toStdString());
}

TEST_CASE("Q9c-T3 actions 7 / 8: texts, accepted up to 8 (9 is still unknown), they run only the pick section and need one") {
    CHECK(actionText(AsmAction::PickTeach) == QStringLiteral("拾取示教"));
    CHECK(actionText(AsmAction::Pick) == QStringLiteral("拾取"));
    CHECK(shotText(AsmShot::Pick) == QStringLiteral("拾取"));
    AsmAction e = AsmAction::None;
    CHECK(actionFromInt(7, &e));
    CHECK(e == AsmAction::PickTeach);
    CHECK(actionFromInt(8, &e));
    CHECK(e == AsmAction::Pick);
    CHECK_FALSE(actionFromInt(9, &e));
    for (const AsmSection s : {AsmSection::Target, AsmSection::Object, AsmSection::Compute, AsmSection::Loop, AsmSection::Recheck, AsmSection::Calib}) {
        CHECK_FALSE(sectionRuns(s, AsmAction::PickTeach));
        CHECK_FALSE(sectionRuns(s, AsmAction::Pick));
    }
    CHECK(sectionRuns(AsmSection::Pick, AsmAction::PickTeach));
    CHECK(sectionRuns(AsmSection::Pick, AsmAction::Pick));
    CHECK_FALSE(sectionRuns(AsmSection::Pick, AsmAction::Compute));
    CHECK(sectionField(AsmSection::Pick) == QStringLiteral("doPick"));
    AssemblyDef d;   // 20261013 ZJH 没开拾取段
    QString strWhy;
    CHECK_FALSE(actionAvailable(d, AsmAction::Pick, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("拾取段")));
    CHECK(strWhy.contains(QStringLiteral("拾取")));
    d.sections.bPick = true;
    CHECK(actionAvailable(d, AsmAction::PickTeach, nullptr));
    CHECK(actionAvailable(d, AsmAction::Pick, nullptr));
}

TEST_CASE("Q9c-T3 teach at the current pose, move the part, pick: the pick pose puts the TCP on the same spot of the moved part; part Marks go to the part table") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});   // 20261013 ZJH 示教那一刻读当前位姿
    const qal::Axis3 axisK{20.0, -15.0, 4.0};   // 20261013 ZJH 抓取位（步进场景里夹爪不挡相机）
    rig.pStage->setAxis(axisK);
    quartz::abi::ResultTable t;
    quartz::vision::RunReport rep = rig.run(AsmAction::PickTeach, &t);
    REQUIRE_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
    CHECK(scalar(t, trunk::kPickSolve, "taught").toBool());
    CHECK(scalar(t, trunk::kPickSolve, "slot").toInt() == 0);
    AsmVarsData v = rig.pRt->vars().snapshot();
    REQUIRE(v.pick.vecSlots.at(0).bValid);
    CHECK(v.pick.vecSlots.at(0).axisGrip.dX == doctest::Approx(20.0));
    CHECK(v.pick.vecSlots.at(0).axisGrip.dD == doctest::Approx(4.0));
    CHECK(v.mapParts.size() == 2);   // 20261013 ZJH 料进料表
    CHECK(v.mapParts.value(1).bValid);
    CHECK(v.mapObjects.isEmpty());   // 20261013 ZJH 原来「不是目标就是对象」：料会写进对象表
    CHECK(v.mapTargets.isEmpty());
    // 20261013 ZJH 抓取点（TCP = 旋转中心）在料上的局部坐标
    const qal::Vec2 vGripL = qal::rotateDeg(rig.scene.rotCenter(axisK) - qal::Vec2{100.0, 50.0}, -3.0);
    for (const PartPose w : {PartPose{103.0, 47.5, 13.0}, PartPose{98.0, 52.0, -20.0}, PartPose{101.0, 49.0, 178.0}}) {
        INFO("part " << w.dX << "," << w.dY << "," << w.dDeg);
        placePart(rig.scene, w);
        rig.pStage->setAxis(qal::Axis3{-5.0, 8.0, 0.0});   // 20261013 ZJH 拍料时机械手在别处
        quartz::abi::ResultTable t2;
        rep = rig.run(AsmAction::Pick, &t2);
        REQUIRE_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
        const qal::Axis3 a = pickAxisOf(t2);
        const qal::Vec2 vWant = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(vGripL, w.dDeg);   // 20261013 ZJH 新料上的同一点
        const qal::Vec2 vGot = rig.scene.rotCenter(a);
        CHECK(std::hypot(vGot.dX - vWant.dX, vGot.dY - vWant.dY) < 1e-6);
        CHECK(qal::signedNormDeg(-(a.dD - axisK.dD) - (w.dDeg - 3.0)) == doctest::Approx(0.0).scale(1.0));   // 20261013 ZJH s_D = −1
        CHECK(scalar(t2, trunk::kPickSolve, "devD").toDouble() == doctest::Approx(qal::signedNormDeg(w.dDeg - 3.0)));
        CHECK_FALSE(scalar(t2, trunk::kPickSolve, "limitNg").toBool());
        CHECK(scalar(t2, trunk::kPickSolve, "stageAxisCount").toInt() == 3);   // 20261013 ZJH XYθ：实轴就是虚拟轴
        CHECK(scalar(t2, trunk::kPickSolve, "stageAxis1").toDouble() == doctest::Approx(a.dX));
        CHECK(scalar(t2, trunk::kPickSolve, "stageInc1").toDouble() == doctest::Approx(a.dX - (-5.0)));   // 20261013 ZJH 增量从拍料时的轴位起算
        CHECK(scalar(t2, trunk::kPickSolve, "stageInc2").toDouble() == doctest::Approx(a.dY - 8.0));
        v = rig.pRt->vars().snapshot();
        CHECK(v.pick.bHasLast);
        CHECK(v.pick.axisLast.dX == doctest::Approx(a.dX));
    }
}

TEST_CASE("Q9c-T3 recorded grip (the default source): teaching without one is refused naming 记抓取位; with one it teaches and the record is used up") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    quartz::vision::RunReport rep = rig.run(AsmAction::PickTeach);
    CHECK_FALSE(rep.bOk);
    CHECK(whyOf(rep, trunk::kPickSolve).find("记抓取位") != std::string::npos);
    CHECK_FALSE(rig.pRt->vars().snapshot().pick.vecSlots.at(0).bValid);
    rig.pRt->vars().update([](AsmVarsData& d) {
        d.pick.bHasGrip = true;
        d.pick.axisGrip = qal::Axis3{12.0, -3.0, 2.0};
        d.pick.nGripMs = 1;
    });
    rig.pStage->setAxis(qal::Axis3{-5.0, 8.0, 0.0});   // 20261013 ZJH 机械手已经移开（读当前位姿的话会是这个，不该用它）
    rep = rig.run(AsmAction::PickTeach);
    REQUIRE_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.pick.vecSlots.at(0).axisGrip.dX == doctest::Approx(12.0));
    CHECK(v.pick.vecSlots.at(0).axisGrip.dY == doctest::Approx(-3.0));
    CHECK_FALSE(v.pick.bHasGrip);   // 20261013 ZJH 用掉就清
    rep = rig.run(AsmAction::PickTeach);
    CHECK_FALSE(rep.bOk);   // 20261013 ZJH 再示教要再记
}

TEST_CASE("Q9c-T3 orientation slots: a part turned by 90 deg lands in slot 1; untaught it is a not-taught NG naming the slot (no fallback to slot 0); teaching slot 1 leaves slot 0 alone") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}, {QStringLiteral("slots"), true}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);   // 20261013 ZJH 料朝向 3°：槽 0
    placePart(rig.scene, PartPose{100.0, 50.0, 93.0});   // 20261013 ZJH 转 90°：槽 1
    quartz::abi::ResultTable t;
    quartz::vision::RunReport rep = rig.run(AsmAction::Pick, &t);
    CHECK_FALSE(rep.bOk);
    CHECK(scalar(t, trunk::kPickSolve, "err").toInt() == static_cast<int>(AsmErr::PickNotTaught));
    CHECK(scalar(t, trunk::kPickSolve, "slot").toInt() == 1);
    const std::string strWhy = whyOf(rep, trunk::kPickSolve);
    CHECK(strWhy.find("槽 1") != std::string::npos);
    CHECK(strWhy.find("90°") != std::string::npos);
    rig.pStage->setAxis(qal::Axis3{25.0, -10.0, -86.0});   // 20261013 ZJH 在这个朝向示教
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.pick.vecSlots.at(1).bValid);
    CHECK(v.pick.vecSlots.at(0).axisGrip.dX == doctest::Approx(20.0));   // 20261013 ZJH 槽 0 原样
    rep = rig.run(AsmAction::Pick, &t);
    CHECK_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
}

TEST_CASE("Q9c-T3 one part Mark with its angle: teach and pick follow the Mark angle") {
    AsmStepRig rig(pickScene, pickLayout(1), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    const qal::Axis3 axisK{20.0, -15.0, 4.0};
    rig.pStage->setAxis(axisK);
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    const qal::Vec2 vM0 = rig.scene.vecTarget[1];   // 20261013 ZJH 示教时 Mark0（一个 Mark：原点就是它，朝向是它的角度）
    const qal::Vec2 vGripL = qal::rotateDeg(rig.scene.rotCenter(axisK) - vM0, -3.0);
    placePart(rig.scene, PartPose{98.0, 52.0, -20.0});
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Pick, &t);
    REQUIRE_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
    const qal::Axis3 a = pickAxisOf(t);
    const qal::Vec2 vWant = rig.scene.vecTarget[1] + qal::rotateDeg(vGripL, -20.0);
    const qal::Vec2 vGot = rig.scene.rotCenter(a);
    CHECK(std::hypot(vGot.dX - vWant.dX, vGot.dY - vWant.dY) < 1e-6);
    CHECK(a.dD == doctest::Approx(4.0 + 23.0));   // 20261013 ZJH 料转 −23°、s_D = −1
    CHECK(scalar(t, trunk::kPickSolve, "marks").toInt() == 1);
}

TEST_CASE("Q9c-T3 engine vars: parts and the pick section are written only when present and read back; a broken pick section is dropped with a warning, the rest is kept") {
    AsmVarsData d;   // 20261013 ZJH 空：不写 parts / pick
    QJsonObject o;
    QString strErr;
    REQUIRE(d.toJson(&o, &strErr));
    CHECK_FALSE(o.contains(QStringLiteral("parts")));
    CHECK_FALSE(o.contains(QStringLiteral("pick")));
    AsmMark m;   // 20261013 ZJH 一个料 Mark
    m.bValid = true;
    m.dX = 11.5;
    m.dY = 22.5;
    m.dAngle = 3.0;
    m.strPosition = QStringLiteral("料1");
    d.mapParts.insert(1, m);
    d.mapTargets.insert(1, m);
    AsmPickTeach t;   // 20261013 ZJH 槽 2 示教
    t.bValid = true;
    t.frame.vOrigin = qal::Vec2{100.25, 50.5};
    t.frame.dDeg = 181.5;
    t.frame.dSpanMm = 15.0;
    t.frame.nMarks = 2;
    t.axisGrip = qal::Axis3{20.0, -15.0, 4.0};
    t.nTsMs = 1234;
    d.pick.vecSlots[2] = t;
    d.pick.bHasGrip = true;
    d.pick.axisGrip = qal::Axis3{1.0, 2.0, 3.0};
    d.pick.nGripMs = 99;
    d.pick.bHasLast = true;
    d.pick.axisLast = qal::Axis3{4.0, 5.0, 6.0};
    d.pick.poseLastDev = qal::Pose{0.1, -0.2, 0.3};
    d.pick.nLastSlot = 2;
    d.pick.nLastMs = 777;
    REQUIRE(d.toJson(&o, &strErr));
    CHECK(o.contains(QStringLiteral("parts")));
    CHECK(o.contains(QStringLiteral("pick")));
    AsmVarsData back;
    QString strWarn;
    REQUIRE(AsmVarsData::fromJson(o, &back, &strErr, &strWarn));
    CHECK(strWarn.isEmpty());
    CHECK(back.mapParts.value(1).dX == 11.5);
    CHECK(back.pick.vecSlots.at(2).bValid);
    CHECK_FALSE(back.pick.vecSlots.at(0).bValid);
    CHECK(back.pick.vecSlots.at(2).frame.dDeg == 181.5);
    CHECK(back.pick.vecSlots.at(2).frame.nMarks == 2);
    CHECK(back.pick.vecSlots.at(2).axisGrip.dY == -15.0);
    CHECK(back.pick.vecSlots.at(2).nTsMs == 1234);
    CHECK(back.pick.bHasGrip);
    CHECK(back.pick.axisGrip.dD == 3.0);
    CHECK(back.pick.nGripMs == 99);
    CHECK(back.pick.bHasLast);
    CHECK(back.pick.poseLastDev.dDeg == 0.3);
    CHECK(back.pick.nLastSlot == 2);
    QJsonObject o2;
    REQUIRE(back.toJson(&o2, &strErr));
    CHECK(QJsonDocument(o2).toJson(QJsonDocument::Compact) == QJsonDocument(o).toJson(QJsonDocument::Compact));   // 20261013 ZJH 存一次逐字不变
    // 20261013 ZJH 拾取段读坏（槽号越界）：只丢这一段、说一声，料与目标照常
    QJsonObject bad = o;
    QJsonObject oPick;
    QJsonArray arr;
    arr.append(QJsonObject{{QStringLiteral("slot"), 7}});
    oPick.insert(QStringLiteral("slots"), arr);
    bad.insert(QStringLiteral("pick"), oPick);
    AsmVarsData b2;
    strWarn.clear();
    REQUIRE(AsmVarsData::fromJson(bad, &b2, &strErr, &strWarn));
    CHECK(strWarn.contains(QStringLiteral("拾取段")));
    CHECK(b2.pick.isEmpty());
    CHECK(b2.mapParts.value(1).bValid);
    CHECK(b2.mapTargets.value(1).bValid);
    // 20261013 ZJH 同一槽写两次也算坏
    QJsonArray arr2;
    arr2.append(QJsonObject{{QStringLiteral("slot"), 1}});
    arr2.append(QJsonObject{{QStringLiteral("slot"), 1}});
    oPick.insert(QStringLiteral("slots"), arr2);
    bad.insert(QStringLiteral("pick"), oPick);
    strWarn.clear();
    REQUIRE(AsmVarsData::fromJson(bad, &b2, &strErr, &strWarn));
    CHECK(strWarn.contains(QStringLiteral("两次")));
    // 20261013 ZJH 示教里有非有限数：拒绝落盘并点名槽
    AsmVarsData nan = d;
    nan.pick.vecSlots[2].axisGrip.dX = std::numeric_limits<double>::quiet_NaN();
    CHECK_FALSE(nan.toJson(&o, &strErr));
    CHECK(strErr.contains(QStringLiteral("pick.slots[2]")));
}

TEST_CASE("Q9c-T3 the part capture is a pick shot: the phase node reports pick and incoming; an affect slot on a part position gets phase 4") {
    AsmShotPhaseTool tool;   // 20261013 ZJH 拍照阶段节点
    quartz::abi::ParamSet ps;
    ps.set(QStringLiteral("phase"), static_cast<int>(AsmShot::Pick));
    QString strErr;
    REQUIRE_MESSAGE(tool.applyParams(ps, &strErr), strErr.toStdString());
    quartz::abi::ResultTable table;
    quartz::abi::RunContext rc;
    rc.pTable = &table;
    quartz::abi::ToolContext ctx(rc);
    ctx.strNode = QStringLiteral("拍照阶段");
    REQUIRE(tool.run(ctx) == quartz::abi::ToolStatus::Ok);
    CHECK(scalar(table, QStringLiteral("拍照阶段"), "pick").toBool());
    CHECK(scalar(table, QStringLiteral("拍照阶段"), "incoming").toBool());   // 20261013 ZJH 拍料也是来料
    CHECK(scalar(table, QStringLiteral("拍照阶段"), "phaseName").toString() == QStringLiteral("拾取"));
    ps.set(QStringLiteral("phase"), 5);
    CHECK_FALSE(tool.applyParams(ps, &strErr));   // 20261013 ZJH 越界照旧拒
    // 20261013 ZJH 料位置挂影响回复卡槽：拍料那一拍下发阶段 4
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, [](AssemblyDef& d) {
        d.sections.bPick = true;
        AsmSlot s;
        s.strName = QStringLiteral("来料读码");
        s.nStage = 1;
        s.strPosition = QStringLiteral("料1");
        s.strToolType = QStringLiteral("DataCode");
        s.eMode = AsmSlotMode::Affect;
        d.vecSlots << s;
    });
    rig.run(AsmAction::PickTeach);   // 20261013 ZJH 示教会因没记抓取位判 NG，拍料照样拍了
    bool bSeen = false;
    for (const qal::PosRequest& q : rig.pPort->lastRequests()) {
        if (q.strStation != QStringLiteral("装配1·料1")) continue;
        bSeen = true;
        REQUIRE(q.vecOverrides.size() == 1);
        CHECK(q.vecOverrides.at(0).value.toInt() == static_cast<int>(AsmShot::Pick));
        CHECK(q.lstVerdictNodes == QStringList{QStringLiteral("来料读码")});
    }
    CHECK(bSeen);
}

TEST_CASE("Q9c-T3 replay: the pick solve replays from the last part frame and slot teach with the current limits; the teach branch is not replayable") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}, {QStringLiteral("slots"), true}});
    placePart(rig.scene, PartPose{100.0, 50.0, 93.0});   // 20261013 ZJH 在槽 1 上做（重放要用上次那一槽，不能当成 0 槽）
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    AsmReplayResult r = asmReplay(*rig.pRt, trunk::kPickSolve);
    CHECK_FALSE(r.bOk);
    CHECK(r.strWhy.contains(QStringLiteral("示教")));
    placePart(rig.scene, PartPose{103.0, 47.5, 103.0});   // 20261013 ZJH 转 10°，还在槽 1
    REQUIRE(rig.run(AsmAction::Pick).bOk);
    r = asmReplay(*rig.pRt, trunk::kPickSolve);
    REQUIRE_MESSAGE(r.bOk, r.strWhy.toStdString());
    CHECK(r.lstChanged.isEmpty());   // 20261013 ZJH 参数没变：与在线逐位相同（含槽 1）
    CHECK(r.fields.value(QStringLiteral("slot")).value(0).toInt() == 1);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}, {QStringLiteral("slots"), true}, {QStringLiteral("maxTurnDeg"), 5.0}});   // 20261013 ZJH 改门限：料转了 10°
    r = asmReplay(*rig.pRt, trunk::kPickSolve);
    REQUIRE_MESSAGE(r.bOk, r.strWhy.toStdString());
    CHECK(r.lstChanged == QStringList{QStringLiteral("limitNg")});
    CHECK(r.fields.value(QStringLiteral("limitNg")).value(0).toBool());
}

TEST_CASE("Q9c-T3 a pick section needs a directly driven D axis (a line-driven D reads stroke, the pick turn cannot be converted)") {
    AssemblyDef d;
    d.sections.bPick = true;
    AsmPosition t;
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("相机1");
    t.strStation = QStringLiteral("装配1·目标1");
    AsmPosition o = t;
    o.strName = QStringLiteral("对象1");
    o.eRole = AsmRole::Object;
    o.strStation = QStringLiteral("装配1·对象1");
    AsmPosition p = t;
    p.strName = QStringLiteral("料1");
    p.eRole = AsmRole::Part;
    p.strStation = QStringLiteral("装配1·料1");
    d.vecPositions = {t, o, p};
    QString strWhy;
    CHECK_MESSAGE(d.validate(&strWhy), strWhy.toStdString());
    d.platform.eDDrive = qal::DDriveType::Line;
    d.platform.dRotationLength = 100.0;
    CHECK_FALSE(d.validate(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("直接驱动")));
    d.sections.bPick = false;   // 20261013 ZJH 没开拾取：直线驱动照旧能用（料位置也得去掉）
    d.vecPositions.removeLast();
    CHECK_MESSAGE(d.validate(&strWhy), strWhy.toStdString());
}

TEST_CASE("Q9c-T3 part frame directly: a mirrored part camera negates a single Mark's angle before the conversion; an invalid Mark or a missing calibration is named") {
    AsmStepRig rig(pickScene, pickLayout(1), true, qal::StageParam{}, enablePick);
    qal::CalibInfo c = rig.scene.trueCalib(2, qal::Axis3{});   // 20261013 ZJH 料盘相机的真标定，第一列取反 = x 镜像（行列式变负）
    c.h.arrH[0] = -c.h.arrH[0];
    c.h.arrH[3] = -c.h.arrH[3];
    c.dImageToPlatformDeg = 10.0;
    rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, c);
    rig.pRt->vars().update([](AsmVarsData& d) {
        AsmMark m;   // 20261013 ZJH 图里 30°
        m.bValid = true;
        m.dX = 1224.0;
        m.dY = 1024.0;
        m.dAngle = 30.0;
        d.mapParts.insert(1, m);
    });
    AsmPickFrame f;
    QString strWhy;
    REQUIRE_MESSAGE(asmPartFrameOf(*rig.pRt, rig.def, rig.pRt->vars().snapshot(), &f, nullptr, nullptr, &strWhy) == AsmErr::None, strWhy.toStdString());
    CHECK(f.dDeg == doctest::Approx(-20.0));   // 20261013 ZJH 镜像：φ − θ_img = 10 − 30（不取反会是 40）
    rig.pRt->vars().update([](AsmVarsData& d) { d.mapParts[1].bValid = false; });
    CHECK(asmPartFrameOf(*rig.pRt, rig.def, rig.pRt->vars().snapshot(), &f, nullptr, nullptr, &strWhy) == AsmErr::MissingMarks);
    CHECK(strWhy.contains(QStringLiteral("料1")));
    rig.pRt->vars().update([](AsmVarsData& d) { d.mapParts[1].bValid = true; });
    c.bValid = false;   // 20261013 ZJH 标定作废
    rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, c);
    CHECK(asmPartFrameOf(*rig.pRt, rig.def, rig.pRt->vars().snapshot(), &f, nullptr, nullptr, &strWhy) == AsmErr::NoCalib);
    CHECK(strWhy.contains(QStringLiteral("标定点")));
}

TEST_CASE("Q9c-T3 the pick solve refuses to run in any action but 7 / 8 (the gate keeps it out; this is the second line)") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    std::unique_ptr<quartz::abi::ITool> pTool = rig.registry.create(QLatin1String(kTypePick));
    REQUIRE(pTool);
    quartz::abi::ResultTable t;
    quartz::abi::RunContext rc;
    rc.pTable = &t;
    rc.strStation = QStringLiteral("装配1");
    rc.nRunSeq = 999;
    rig.pRt->noteNodeStart(999, trunk::kPickSolve);                   // 20261013 ZJH 当成生产轮
    rig.pRt->noteAction(999, AsmAction::Compute, AsmSource::Manual);  // 20261013 ZJH 本轮动作是计算
    quartz::abi::ToolContext ctx(rc);
    ctx.strNode = trunk::kPickSolve;
    CHECK(pTool->run(ctx) == quartz::abi::ToolStatus::Failed);
    CHECK(ctx.strError.contains(QStringLiteral("不是拾取示教")));
}

TEST_CASE("Q9c-T3 a pick beyond a limit is an over-run NG (error 8) that still shows where it would grip and records it as the last pick") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}, {QStringLiteral("maxShiftMm"), 1.0}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    placePart(rig.scene, PartPose{103.0, 47.5, 3.0});   // 20261013 ZJH 只平移 (3, −2.5)：抓取位姿离示教约 3.9 mm，超过 1 mm
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Pick, &t);   // 20261013 ZJH 判 NG = ok 假、状态照样 Ok（同超限判定：中枢按 ok 回 NG）
    CHECK_FALSE(scalar(t, trunk::kPickSolve, "ok").toBool());
    CHECK(scalar(t, trunk::kPickSolve, "err").toInt() == static_cast<int>(AsmErr::OverRun));
    CHECK(whyOf(rep, trunk::kPickSolve).find("最大偏移") != std::string::npos);
    CHECK(scalar(t, trunk::kPickSolve, "limitNg").toBool());
    CHECK(scalar(t, trunk::kPickSolve, "shiftMm").toDouble() == doctest::Approx(std::hypot(3.0, 2.5)));
    CHECK(scalar(t, trunk::kPickSolve, "axisX").toDouble() == doctest::Approx(23.0));   // 20261013 ZJH s_X = +1：平移 3
    CHECK(rig.pRt->vars().snapshot().pick.bHasLast);   // 20261013 ZJH 判 NG 也记（界面显示差多少）
}

TEST_CASE("Q9c-T4 teach is audited (station / product / slot, before -> after); a pick is not") {
    quartz::foundation::Logger::instance().resetForTests();
    struct Sink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QMutex mutex;
        QStringList lines;
    };
    auto pSink = std::make_shared<Sink>();
    quartz::foundation::Logger::instance().addSink(pSink);
    QTemporaryDir logDir;
    quartz::foundation::LoggerConfig cfg;
    cfg.strDir = logDir.path();
    REQUIRE(quartz::foundation::Logger::instance().start(cfg));
    {
        AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
        rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
        rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
        REQUIRE(rig.run(AsmAction::PickTeach).bOk);
        REQUIRE(rig.run(AsmAction::Pick).bOk);
    }
    REQUIRE(quartz::foundation::Logger::instance().flush());
    QStringList lst;
    {
        QMutexLocker l(&pSink->mutex);
        for (const QString& s : pSink->lines) {
            if (s.contains(QStringLiteral("audit")) && s.contains(QStringLiteral("拾取示教/"))) lst << s;
        }
    }
    quartz::foundation::Logger::instance().resetForTests();
    REQUIRE(lst.size() == 1);   // 20261013 ZJH 只有示教那一次
    CHECK(lst.at(0).contains(QStringLiteral("拾取示教/装配1/品种1/槽0")));
    CHECK(lst.at(0).contains(QStringLiteral("抓取位(20.000,-15.000,4.000)")));
    CHECK(lst.at(0).contains(QStringLiteral("无")));   // 20261013 ZJH 改前没示教过
}
