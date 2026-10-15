// 20261013 ZJH Q9c-T3 拾取段（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3–§4、裁定 Q9c-R4–R7 / R11 / R12 / R20）：
// 主干的拾取段与动作 7 / 8、拍料写料表、拾取求解（示教的两种抓取位来源、拾取、分槽不回落、一个带角度的 Mark）、引擎变量的料与拾取段往返、拍照阶段、重放。
// 步进夹具：场景点 2 / 3 当料盘里料的两个 Mark（世界里固定 = 场景的「目标」点），料盘相机是场景相机 2；料挪位 = 改这两个点。
// 用例名一律 ASCII 前缀（过滤用 -sf=*TestAsmPickSection*）
#include <doctest/doctest.h>
#include "AlignAngle.h"        // align::rotateDeg
#include "AsmReplay.h"         // asmReplay
#include "AsmTestSupport.h"    // 步进夹具
#include "AsmToolsPick.h"      // 被测：拾取求解
#include "AsmToolsAction.h"    // 20261013 ZJH Q9c 评审 A-M8：头节点的动作枚举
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
        // 20261013 ZJH Q9c 评审 A-I1：偏差是输出版（同计算的产品偏差 P：乘轴向），缺省轴向 s_D = −1
        CHECK(scalar(t2, trunk::kPickSolve, "devD").toDouble() == doctest::Approx(-qal::signedNormDeg(w.dDeg - 3.0)));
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
    // 20261013 ZJH 同一槽写两次也算坏（20261013 ZJH Q9c 评审 A-M4：拾取段读得严了，两条都写齐，才走得到「两次」那一关）
    const QJsonObject oSlotFull{{QStringLiteral("slot"), 1},
                                {QStringLiteral("origin"), QJsonObject{{QStringLiteral("x"), 1.0}, {QStringLiteral("y"), 2.0}, {QStringLiteral("d"), 3.0}}},
                                {QStringLiteral("grip"), QJsonObject{{QStringLiteral("x"), 4.0}, {QStringLiteral("y"), 5.0}, {QStringLiteral("d"), 6.0}}},
                                {QStringLiteral("marks"), 1}};
    QJsonArray arr2;
    arr2.append(oSlotFull);
    arr2.append(oSlotFull);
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

// ============================ 20261013 ZJH Q9c 整分支评审修正第 1 批（内核） ============================
namespace {

// 20261013 ZJH 读不到轴位的运动输出（通讯抖了一下）
class PickBrokenMotion : public IAsmMotion {
public:
    bool moveAbsolute(const qal::Axis3&, int, const std::atomic_bool*, bool*, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("断线");
        return false;
    }
    bool currentAxis(qal::Axis3*, QString* pErr) override {
        if (pErr) *pErr = QStringLiteral("断线");
        return false;
    }
};

// 20261013 ZJH 读出 NaN 的运动输出
class PickNanMotion : public IAsmMotion {
public:
    bool moveAbsolute(const qal::Axis3&, int, const std::atomic_bool*, bool*, QString*) override { return true; }
    bool currentAxis(qal::Axis3* pOut, QString*) override {
        *pOut = qal::Axis3{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0};
        return true;
    }
};

// 20261013 ZJH 前 nFinite 次读到有限位姿 (20, −15, 4°)，之后读到 NaN——拍料读轴照常，只让后面那一下（示教读当前位姿）读坏
class PickNanLaterMotion : public IAsmMotion {
public:
    explicit PickNanLaterMotion(int nFinite) : m_nFinite(nFinite) {}
    bool moveAbsolute(const qal::Axis3&, int, const std::atomic_bool*, bool*, QString*) override { return true; }
    bool currentAxis(qal::Axis3* pOut, QString*) override {
        *pOut = m_nCalls++ < m_nFinite ? qal::Axis3{20.0, -15.0, 4.0} : qal::Axis3{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0};
        return true;
    }
    int calls() const { return m_nCalls; }   // 20261013 ZJH 读了几次

private:
    int m_nFinite = 0;   // 20261013 ZJH 前几次给有限数
    int m_nCalls = 0;    // 20261013 ZJH 已读次数
};

// 20261013 ZJH 场景同 pickScene，旋转中心不在原点（A 评审用例缺口 2：原来端到端里「绝对坐标 = 世界坐标」恰好重合，坐标口径没钉住）
void pickSceneRc(AsmVirtualScene& s) {
    s.vRc0 = qal::Vec2{12.0, -7.0};
    pickScene(s);
}

}   // namespace

// 20261013 ZJH Q9c 评审 A-S1：拍料在读轴位那一步就失败（一个都没拍）——这个用途的旧 Mark 一律记无效；拾取求解既不拿上一颗料示教、也不拿它求解
TEST_CASE("Q9cR-A a part capture failing before the shot invalidates the old part Marks: teach keeps the slot and the recorded grip, pick keeps the last pick") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    placePart(rig.scene, PartPose{103.0, 47.5, 13.0});
    REQUIRE(rig.run(AsmAction::Pick).bOk);
    const AsmVarsData v0 = rig.pRt->vars().snapshot();
    REQUIRE(v0.pick.bHasLast);
    REQUIRE(v0.mapParts.value(1).bValid);
    // 20261013 ZJH 缺省来源「记下的」、记了一个抓取位；运动输出读不到
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 1}});
    rig.pRt->vars().update([](AsmVarsData& d) {
        d.pick.bHasGrip = true;
        d.pick.axisGrip = qal::Axis3{1.0, 2.0, 3.0};
        d.pick.nGripMs = 1;
    });
    rig.pRt->setMotion(std::make_shared<PickBrokenMotion>());
    quartz::abi::ResultTable t;
    quartz::vision::RunReport rep = rig.run(AsmAction::PickTeach, &t);
    CHECK_FALSE(rep.bOk);
    CHECK_FALSE(scalar(t, trunk::kPickSolve, "ok").toBool());
    const AsmVarsData v1 = rig.pRt->vars().snapshot();
    CHECK_FALSE(v1.mapParts.value(1).bValid);   // 20261013 ZJH 旧 Mark 记无效
    CHECK_FALSE(v1.mapParts.value(2).bValid);
    CHECK(v1.pick.vecSlots.at(0).frame.vOrigin.dX == v0.pick.vecSlots.at(0).frame.vOrigin.dX);   // 20261013 ZJH 槽没被改写
    CHECK(v1.pick.vecSlots.at(0).axisGrip.dX == v0.pick.vecSlots.at(0).axisGrip.dX);
    CHECK(v1.pick.bHasGrip);   // 20261013 ZJH 记下的抓取位没被用掉
    quartz::abi::ResultTable t2;
    rep = rig.run(AsmAction::Pick, &t2);
    CHECK_FALSE(rep.bOk);
    const AsmVarsData v2 = rig.pRt->vars().snapshot();
    CHECK(v2.pick.axisLast.dX == v0.pick.axisLast.dX);   // 20261013 ZJH 最近一次拾取没被假位姿改写
    CHECK(v2.pick.axisLast.dY == v0.pick.axisLast.dY);
}

// 20261013 ZJH Q9c 评审 A-S1 第二层：本轮拍料没成（这里直接跑工具、结果表里拍料判了 NG 或根本没有），引擎变量里的料 Mark 再有效也不示教
TEST_CASE("Q9cR-A the pick solve needs this round's part capture to have succeeded, whatever the engine variables hold") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);   // 20261013 ZJH 料表里是有效的料 Mark
    const AsmVarsData v0 = rig.pRt->vars().snapshot();
    REQUIRE(v0.mapParts.value(1).bValid);
    rig.pStage->setAxis(qal::Axis3{30.0, 5.0, -2.0});   // 20261013 ZJH 示教的话会读到这个
    std::unique_ptr<quartz::abi::ITool> pTool = rig.registry.create(QLatin1String(kTypePick));
    REQUIRE(pTool);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(rig.pRt->nodeParams(trunk::kPickSolve), &strErr), strErr.toStdString());
    for (int nCase = 0; nCase < 2; ++nCase) {
        INFO("case " << nCase);
        quartz::abi::ResultTable t;
        if (nCase == 1) t.setScalar(trunk::kCapPart, QStringLiteral("ok"), {false});   // 20261013 ZJH 拍料判了 NG（卡槽判 NG / 没找到）
        quartz::abi::RunContext rc;
        rc.pTable = &t;
        rc.strStation = QStringLiteral("装配1");
        rc.nRunSeq = 900 + nCase;
        rig.pRt->noteNodeStart(rc.nRunSeq, trunk::kPickSolve);                       // 20261013 ZJH 当成生产轮
        rig.pRt->noteAction(rc.nRunSeq, AsmAction::PickTeach, AsmSource::Manual);    // 20261013 ZJH 本轮示教
        quartz::abi::ToolContext ctx(rc);
        ctx.strNode = trunk::kPickSolve;
        CHECK(pTool->run(ctx) == quartz::abi::ToolStatus::Failed);
        CHECK(ctx.strError.contains(QStringLiteral("拍料")));
        CHECK(scalar(t, trunk::kPickSolve, "err").toInt() == static_cast<int>(AsmErr::CaptureFailed));
        CHECK(rig.pRt->vars().snapshot().pick.vecSlots.at(0).axisGrip.dX == doctest::Approx(20.0));   // 20261013 ZJH 槽没改
    }
}

// 20261013 ZJH Q9c 评审 A-I1：拾取的偏差是输出版（同计算的产品偏差 P：乘轴向）——缺省轴向 (+1, −1, −1) 下 Y 与 D 反号；引擎变量里的最近一次同口径
TEST_CASE("Q9cR-A the pick deviation is the output version like compute's P (times the axis signs); the last pick in the vars too") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    REQUIRE(rig.def.platform.sign.nY == -1);
    REQUIRE(rig.def.platform.sign.nD == -1);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    quartz::abi::ResultTable t1;
    REQUIRE(rig.run(AsmAction::PickTeach, &t1).bOk);
    placePart(rig.scene, PartPose{103.0, 47.5, 13.0});
    quartz::abi::ResultTable t2;
    REQUIRE(rig.run(AsmAction::Pick, &t2).bOk);
    const double dRawX = scalar(t2, trunk::kPickSolve, "originX").toDouble() - scalar(t1, trunk::kPickSolve, "originX").toDouble();
    const double dRawY = scalar(t2, trunk::kPickSolve, "originY").toDouble() - scalar(t1, trunk::kPickSolve, "originY").toDouble();
    const double dRawD = qal::signedNormDeg(scalar(t2, trunk::kPickSolve, "originDeg").toDouble() - scalar(t1, trunk::kPickSolve, "originDeg").toDouble());
    REQUIRE(std::abs(dRawY) > 0.1);   // 20261013 ZJH Y 真挪了（反号才看得出）
    CHECK(scalar(t2, trunk::kPickSolve, "devX").toDouble() == doctest::Approx(dRawX));
    CHECK(scalar(t2, trunk::kPickSolve, "devY").toDouble() == doctest::Approx(-dRawY));
    CHECK(scalar(t2, trunk::kPickSolve, "devD").toDouble() == doctest::Approx(-dRawD));
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.pick.poseLastDev.dY == doctest::Approx(-dRawY));
    CHECK(v.pick.poseLastDev.dDeg == doctest::Approx(-dRawD));
}

// 20261013 ZJH Q9c 评审 A-M1：示教记下料位置与它那份标定的指纹——示教之后重标了料盘相机，拾取回没示教（要重新示教）；重教之后照常。
// A-M2：料不进 EWMA 的标定指纹（重标料盘相机不作废 B）
TEST_CASE("Q9cR-A a teach is keyed to the part positions and their calibration: after re-calibrating the tray camera a pick asks to re-teach; the EWMA key ignores parts") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    const QString strEwmaKey = rig.pRt->calibFingerprint();
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    REQUIRE(rig.run(AsmAction::Pick).bOk);
    // 20261013 ZJH 重标料盘相机（标定换了一份：旋转中心估计不同、时刻不同）
    AsmCalibExtra ex;
    ex.nTsMs = 123456789;
    rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, rig.scene.trueCalib(2, qal::Axis3{0.5, 0.0, 0.0}), ex);
    CHECK(rig.pRt->calibFingerprint() == strEwmaKey);   // 20261013 ZJH A-M2：料不进 EWMA 的指纹
    quartz::abi::ResultTable t;
    quartz::vision::RunReport rep = rig.run(AsmAction::Pick, &t);
    CHECK_FALSE(rep.bOk);
    CHECK(scalar(t, trunk::kPickSolve, "err").toInt() == static_cast<int>(AsmErr::PickNotTaught));
    CHECK(whyOf(rep, trunk::kPickSolve).find("重新示教") != std::string::npos);
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);   // 20261013 ZJH 重教之后照常
    CHECK(rig.run(AsmAction::Pick).bOk);
}

// 20261013 ZJH Q9c 评审 A-M4：拾取段读得严——示教槽缺原点 / 抓取位 / Mark 个数、两个 Mark 缺间距、记下的抓取位缺分量，都算这一段读坏（只丢这一段）
TEST_CASE("Q9cR-A engine vars: a teach slot or a recorded grip with missing fields is a broken pick section") {
    const QJsonObject oOrigin{{QStringLiteral("x"), 1.0}, {QStringLiteral("y"), 2.0}, {QStringLiteral("d"), 3.0}};
    const QJsonObject oGrip{{QStringLiteral("x"), 4.0}, {QStringLiteral("y"), 5.0}, {QStringLiteral("d"), 6.0}};
    auto slotWithout = [&](const QString& strDrop, int nMarks) {
        QJsonObject s{{QStringLiteral("slot"), 0}, {QStringLiteral("origin"), oOrigin}, {QStringLiteral("grip"), oGrip}, {QStringLiteral("marks"), nMarks},
                      {QStringLiteral("span"), 8.0}, {QStringLiteral("tsMs"), 5.0}};
        s.remove(strDrop);
        return QJsonObject{{QStringLiteral("pick"), QJsonObject{{QStringLiteral("slots"), QJsonArray{s}}}}};
    };
    AsmVarsData d;
    QString strErr, strWarn;
    REQUIRE(AsmVarsData::fromJson(slotWithout(QStringLiteral("nothing"), 2), &d, &strErr, &strWarn));   // 20261013 ZJH 齐全：读得进
    CHECK(strWarn.isEmpty());
    CHECK(d.pick.vecSlots.at(0).bValid);
    // 20261013 ZJH 缺什么说什么：原来只核「拾取段」三个字——缺键的那道检查删了，下游「缺 x」「应当是 1–2 的整数」顶上也照绿（变异 M4a / M4b 存活）
    const std::pair<const char*, QString> arrDrop[] = {{"origin", QStringLiteral("缺或不是对象")},
                                                       {"grip", QStringLiteral("缺或不是对象")},
                                                       {"marks", QStringLiteral("缺 Mark 个数")},
                                                       {"span", QStringLiteral("缺间距")}};
    for (const auto& [szKey, strWhy] : arrDrop) {
        INFO(std::string(szKey));   // 20261013 ZJH const char* 会被打成地址
        strWarn.clear();
        REQUIRE(AsmVarsData::fromJson(slotWithout(QString::fromLatin1(szKey), 2), &d, &strErr, &strWarn));
        CHECK(strWarn.contains(QStringLiteral("拾取段")));
        CHECK_MESSAGE(strWarn.contains(strWhy), strWarn.toStdString());
        CHECK_FALSE(d.pick.vecSlots.at(0).bValid);
    }
    strWarn.clear();   // 20261013 ZJH 一个 Mark 时不要间距
    REQUIRE(AsmVarsData::fromJson(slotWithout(QStringLiteral("span"), 1), &d, &strErr, &strWarn));
    CHECK(strWarn.isEmpty());
    CHECK(d.pick.vecSlots.at(0).bValid);
    strWarn.clear();   // 20261013 ZJH 原点缺一个分量
    QJsonObject oShort = slotWithout(QStringLiteral("nothing"), 2);
    QJsonObject oPick = oShort.value(QStringLiteral("pick")).toObject();
    QJsonArray arr = oPick.value(QStringLiteral("slots")).toArray();
    QJsonObject s0 = arr.at(0).toObject();
    s0.insert(QStringLiteral("origin"), QJsonObject{{QStringLiteral("x"), 1.0}, {QStringLiteral("y"), 2.0}});
    arr[0] = s0;
    oPick.insert(QStringLiteral("slots"), arr);
    oShort.insert(QStringLiteral("pick"), oPick);
    REQUIRE(AsmVarsData::fromJson(oShort, &d, &strErr, &strWarn));
    CHECK(strWarn.contains(QStringLiteral("拾取段")));
    CHECK_MESSAGE(strWarn.contains(QStringLiteral("缺 d")), strWarn.toStdString());   // 20261013 ZJH 点名缺的分量
    strWarn.clear();   // 20261013 ZJH 记下的抓取位是空对象
    REQUIRE(AsmVarsData::fromJson(QJsonObject{{QStringLiteral("pick"), QJsonObject{{QStringLiteral("grip"), QJsonObject()}}}}, &d, &strErr, &strWarn));
    CHECK(strWarn.contains(QStringLiteral("拾取段")));
    CHECK_MESSAGE(strWarn.contains(QStringLiteral("缺 x")), strWarn.toStdString());
    CHECK_FALSE(d.pick.bHasGrip);
}

// 20261013 ZJH Q9c 评审 A-M5 / B-S2：没有拾取段不记抓取位；当前位姿示教读到非有限数不示教；示教一次（不论来源）就清掉记下的抓取位
TEST_CASE("Q9cR-A record grip needs a pick section; a current-pose teach refuses a non-finite pose; any teach uses up a recorded grip") {
    {
        AsmStepRig rig(1);   // 20261013 ZJH 没有拾取段
        QString strWhy;
        AsmErr eCode = AsmErr::None;
        CHECK_FALSE(rig.pRt->recordGrip(qal::Axis3{1.0, 2.0, 3.0}, &strWhy, &eCode));
        CHECK(strWhy.contains(QStringLiteral("拾取段")));
        CHECK(eCode == AsmErr::SectionAbsent);
        CHECK_FALSE(rig.pRt->vars().snapshot().pick.bHasGrip);
    }
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    // 20261013 ZJH 先数一次当前位姿示教读几次轴（拍料读、示教读，最后一下是示教）——原来整轮都读 NaN，拍料先失败，
    // 示教那道有限数核查删了也照绿（变异 M5b 存活）
    auto pCount = std::make_shared<PickNanLaterMotion>(1 << 20);
    rig.pRt->setMotion(pCount);
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    const int nReads = pCount->calls();
    REQUIRE(nReads >= 2);
    // 20261013 ZJH 拍料读到有限数、只有示教那一下读到 NaN：拒，槽里还是上一次的
    rig.pRt->setMotion(std::make_shared<PickNanLaterMotion>(nReads - 1));
    quartz::abi::ResultTable t;
    quartz::vision::RunReport rep = rig.run(AsmAction::PickTeach, &t);
    CHECK_FALSE(rep.bOk);
    CHECK(scalar(t, trunk::kCapPart, "ok").toBool());   // 20261013 ZJH 拍料是成的（不是被拍料挡下）
    CHECK(scalar(t, trunk::kPickSolve, "err").toInt() == static_cast<int>(AsmErr::CaptureFailed));
    CHECK(rig.pRt->vars().snapshot().pick.vecSlots.at(0).axisGrip.dX == doctest::Approx(20.0));   // 20261013 ZJH NaN 没进槽
    // 20261013 ZJH 当前位姿示教，手上还有一个记下的抓取位：示教之后它也清掉（不留到很久以后被别的示教用上）
    rig.pRt->setMotion(rig.pStage);
    rig.pStage->setAxis(qal::Axis3{20.0, -15.0, 4.0});
    QString strWhy;
    REQUIRE(rig.pRt->recordGrip(qal::Axis3{7.0, 8.0, 9.0}, &strWhy));
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.pick.vecSlots.at(0).axisGrip.dX == doctest::Approx(20.0));   // 20261013 ZJH 用的是当前位姿
    CHECK_FALSE(v.pick.bHasGrip);                                          // 20261013 ZJH 记下的也清了
}

// 20261013 ZJH Q9c 评审 A 用例缺口 2：旋转中心不在原点时，示教 → 料挪位 → 拾取照样是刚体（坐标口径：绝对坐标 = imageToPlatform 输出 + s⊙a）
TEST_CASE("Q9cR-A rotation center off the origin: teach, move the part, pick - the TCP lands on the same spot of the moved part") {
    AsmStepRig rig(pickSceneRc, pickLayout(2), true, qal::StageParam{}, enablePick);
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    const qal::Axis3 axisK{20.0, -15.0, 4.0};
    rig.pStage->setAxis(axisK);
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    const qal::Vec2 vGripL = qal::rotateDeg(rig.scene.rotCenter(axisK) - qal::Vec2{100.0, 50.0}, -3.0);   // 20261013 ZJH 抓取点在料上的局部坐标
    for (const PartPose w : {PartPose{103.0, 47.5, 13.0}, PartPose{98.0, 52.0, -40.0}}) {
        INFO("part " << w.dX << "," << w.dY << "," << w.dDeg);
        placePart(rig.scene, w);
        rig.pStage->setAxis(qal::Axis3{-5.0, 8.0, 1.5});   // 20261013 ZJH 拍料时平台在别处、还转了一点
        quartz::abi::ResultTable t;
        const quartz::vision::RunReport rep = rig.run(AsmAction::Pick, &t);
        REQUIRE_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
        const qal::Axis3 a = pickAxisOf(t);
        const qal::Vec2 vWant = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(vGripL, w.dDeg);
        const qal::Vec2 vGot = rig.scene.rotCenter(a);
        CHECK(std::hypot(vGot.dX - vWant.dX, vGot.dY - vWant.dY) < 1e-6);
    }
}

// 20261013 ZJH Q9c 评审 A 用例缺口 4：料位置挂只记录卡槽——拍料那一拍顺带上膛记录工位、阶段按拾取下发（来料预检，裁定 Q9c-R12）
TEST_CASE("Q9cR-A a record-only incoming slot on a part position side-runs its record station with the pick phase") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, [](AssemblyDef& d) {
        d.sections.bPick = true;
        AsmSlot s;
        s.strName = QStringLiteral("来料外观");
        s.nStage = 1;
        s.strPosition = QStringLiteral("料1");
        s.strToolType = QStringLiteral("Blob");
        s.eMode = AsmSlotMode::Record;
        d.vecSlots << s;
    });
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    rig.run(AsmAction::PickTeach);
    bool bSeen = false;
    for (const qal::PosRequest& q : rig.pPort->lastRequests()) {
        if (q.strStation != QStringLiteral("装配1·料1")) continue;
        bSeen = true;
        CHECK(q.lstVerdictNodes.isEmpty());   // 20261013 ZJH 只记录：不核判定
        REQUIRE(q.vecSideRuns.size() == 1);
        REQUIRE(q.vecSideRuns.at(0).vecOverrides.size() == 1);
        CHECK(q.vecSideRuns.at(0).vecOverrides.at(0).value.toInt() == static_cast<int>(AsmShot::Pick));
    }
    CHECK(bSeen);
}

namespace {

// 20261013 ZJH 只拾取的场景：料盘相机一台（相机 1，对着 (100, 50)）；点 1 = 平台带着走的标定针（对象那份），点 2 / 3 = 料的两个顶面 Mark（世界里固定）
void trayCalibScene(AsmVirtualScene& s) {
    s.setupPoints(1, 0.0, 0.0, 0.0);   // 20261013 ZJH 标定针在轴位 0 时位于 (−30, −20)
    for (int k = 0; k < 2; ++k) {
        s.vecTarget.push_back(qal::Vec2{});
        s.vecTargetDeg.push_back(0.0);
        s.vecObject0.push_back(qal::Vec2{});
        s.vecObjectDeg0.push_back(0.0);
    }
    quartz::test::AsmSimCamera tray;   // 20261013 ZJH 料盘相机：0.02 mm / px，装歪 0.5°
    tray.vCenterWorld = qal::Vec2{100.0, 50.0};
    tray.dScale = 0.02;
    tray.dRotDeg = 0.5;
    s.vecCam = {tray};
    placePart(s, PartPose{100.0, 50.0, 3.0});
}

// 20261013 ZJH 标定针走到料盘相机下的基准位：s⊙a = (100, 50) − (−30, −20)，缺省轴向 (+1, −1, −1)
const qal::Axis3 kTrayBase{130.0, -70.0, 0.0};

// 20261013 ZJH 位置表：料1 / 料2（料盘相机）+ 标定1（料盘相机的标定点，设基准位）
QVector<AsmRigPos> trayCalibLayout() {
    QVector<AsmRigPos> vec;
    for (int k = 1; k <= 2; ++k) {
        AsmRigPos p;
        p.strName = QStringLiteral("料%1").arg(k);
        p.strCamera = QStringLiteral("料盘");
        p.nCam = 1;
        p.eRole = AsmRole::Part;
        p.nPoint = k;
        p.nScenePoint = k + 1;
        p.bTargetMark = true;
        vec << p;
    }
    AsmRigPos c;
    c.strName = QStringLiteral("标定1");
    c.strCamera = QStringLiteral("料盘");
    c.nCam = 1;
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.nScenePoint = 1;
    c.bTargetMark = false;   // 20261013 ZJH 拍的是平台带过来的标定针
    c.bBase = true;
    c.base = kTrayBase;
    vec << c;
    return vec;
}

}   // namespace

// 20261013 ZJH Q9c 评审 A 用例缺口 3（裁定 Q9c-R19）：只拾取的工位，只拍料的料盘相机靠标定点标定——存成「料盘/target」、与真标定吻合；
// 之后示教、料挪位、拾取：抓取位姿照样落在新料的同一点上（原来拾取用例都是直接注入真标定，存只拍料相机标定那条路没跑过）
TEST_CASE("Q9cR-A pick only: the tray camera is calibrated through its calib point (saved as the target copy), then teach and pick land on the moved part") {
    AsmStepRig rig(trayCalibScene, trayCalibLayout(), true, qal::StageParam{}, [](AssemblyDef& d) { d.strTemplate = kAsmTemplatePick; });
    REQUIRE(rig.def.validate(nullptr));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, qal::CalibInfo());   // 20261013 ZJH 从没标定起
    const quartz::vision::RunReport repCal = rig.run(AsmAction::Calibrate);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        INFO(strNode.toStdString(), "：", whyOf(repCal, strNode));
        const quartz::vision::NodeReport* pNode = quartz::test::asmNodeOf(repCal, strNode);
        REQUIRE(pNode != nullptr);
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    qal::CalibInfo info;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("料盘"), AsmRole::Target, &info));
    CHECK(info.bValid);
    const qal::CalibInfo truth = rig.scene.trueCalib(1, kTrayBase);
    double dH = 0.0;
    for (std::size_t i = 0; i < 9; ++i) dH = std::max(dH, std::fabs(info.h.arrH[i] - truth.h.arrH[i]));
    CHECK(dH <= 1e-9);
    CHECK(info.axisBench.dX == doctest::Approx(kTrayBase.dX));
    CHECK_FALSE(rig.pRt->calib().calibFor(QStringLiteral("料盘"), AsmRole::Object, nullptr));   // 20261013 ZJH 只拍料：不存对象那份
    // 20261013 ZJH 示教（当前位姿）→ 料挪位 → 拾取
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    const qal::Axis3 axisK{110.0, -40.0, 2.0};
    rig.pStage->setAxis(axisK);
    REQUIRE_MESSAGE(rig.run(AsmAction::PickTeach).bOk, "teach");
    const qal::Vec2 vGripL = qal::rotateDeg(rig.scene.rotCenter(axisK) - qal::Vec2{100.0, 50.0}, -3.0);   // 20261013 ZJH 抓取点在料上的局部坐标
    const PartPose w{102.0, 48.5, -12.0};
    placePart(rig.scene, w);
    rig.pStage->setAxis(qal::Axis3{0.0, 0.0, 0.0});
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Pick, &t);
    REQUIRE_MESSAGE(rep.bOk, whyOf(rep, trunk::kPickSolve));
    const qal::Axis3 a = pickAxisOf(t);
    const qal::Vec2 vWant = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(vGripL, w.dDeg);
    const qal::Vec2 vGot = rig.scene.rotCenter(a);
    CHECK(std::hypot(vGot.dX - vWant.dX, vGot.dY - vWant.dY) < 1e-6);
}

// 20261013 ZJH Q9c 评审 A-M8（裁定 Q9c-R20「上限一处定」）：头节点的动作枚举、拍照阶段节点的阶段枚举——文字与取值等长，文字与动作 / 阶段的说法一致
//（取值从上限生成、文字是手写表：加动作时漏改文字表，下拉里会少一项或错位）
TEST_CASE("Q9cR-A action and shot-phase enums: as many texts as values, and each text is the action / phase name") {
    AsmActionTool act(std::make_shared<AsmRuntimeDirectory>());   // 20261013 ZJH 只看参数规格（不跑）
    const quartz::abi::ParamSpec* pAct = nullptr;
    for (const quartz::abi::ParamSpec& sp : act.paramSpecs()) {
        if (sp.strKey == QStringLiteral("action")) pAct = &sp;
    }
    REQUIRE(pAct != nullptr);
    REQUIRE(pAct->lstEnumText.size() == pAct->lstEnumValue.size());
    CHECK(pAct->lstEnumValue.last().toInt() == kAsmMaxAction);
    for (int n = 1; n <= kAsmMaxAction; ++n) {
        INFO("action " << n);
        CHECK(pAct->lstEnumText.at(n) == actionText(static_cast<AsmAction>(n)));
    }
    AsmShotPhaseTool ph;
    const quartz::abi::ParamSpec& sPh = ph.paramSpecs().at(0);
    REQUIRE(sPh.lstEnumText.size() == sPh.lstEnumValue.size());
    CHECK(sPh.lstEnumValue.last().toInt() == kAsmMaxShot);
    for (int n = 0; n <= kAsmMaxShot; ++n) {
        INFO("shot " << n);
        CHECK(sPh.lstEnumText.at(n) == shotText(static_cast<AsmShot>(n)));
    }
}

// 20261013 ZJH Q9c 评审 A-I2：缺省来源「记下的」却没记——错误码 18（PLC 据此先发 9 记抓取位），不再是笼统的配置错 13
TEST_CASE("Q9cR-A teaching from a recorded grip that was never recorded answers error 18, not a config error") {
    AsmStepRig rig(pickScene, pickLayout(2), true, qal::StageParam{}, enablePick);
    quartz::abi::ResultTable t;
    CHECK_FALSE(rig.run(AsmAction::PickTeach, &t).bOk);
    CHECK(scalar(t, trunk::kPickSolve, "err").toInt() == static_cast<int>(AsmErr::GripNotRecorded));
}
