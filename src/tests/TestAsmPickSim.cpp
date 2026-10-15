// 20261013 ZJH Q9c-T5 拾取的仿真（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §6、裁定 Q9c-R8 / R18）：
// 步进场景的 grasp（抓走后料随平台走）与「示教 → 换料 → 拾取 → 抓 → 上看拍对象 → 拍目标 → 计算 → 放」端到端（机械手贴装 + 拾取、XYθ 引导 + 拾取）；
// 图像级渲染器的料盘（JSON、出图、graspTray 的放偏量与步进模型一致、setTrayPose）；图像级端到端（料盘相机找料 → 拾取 → 抓 → 放）。
// 用例名一律 ASCII 前缀（过滤用 -sf=*TestAsmPickSim*）
#include <doctest/doctest.h>
#include "AlignAngle.h"        // align::rotateDeg / signedNormDeg
#include "AlignStage.h"        // 机械手平台
#include "AsmImageRig.h"       // 图像级夹具
#include "AsmSceneRenderer.h"  // 被测：料盘
#include "AsmTestSupport.h"    // 步进夹具
#include "AsmTrunk.h"          // 节点名
#include "ResultTable.h"       // abi::ResultTable
#include <QJsonArray>
#include <QTemporaryDir>
#include <cmath>
#include <string>

using namespace quartz::assembly;
namespace qal = quartz::align;
using quartz::test::AsmRigPos;
using quartz::test::AsmStepRig;
using quartz::test::AsmVirtualScene;

namespace {

const qal::Vec2 kL0{-6.0, 1.5};       // 20261013 ZJH 料上顶面 Mark0（料局部坐标，原点 = 料的参考点）
const qal::Vec2 kL1{9.0, 1.5};        // 20261013 ZJH 顶面 Mark1
const qal::Vec2 kBottom{2.0, -3.0};   // 20261013 ZJH 底面 Mark（上看相机拍它，对到目标上）

struct PartPose {
    double dX, dY, dDeg;
};

// 20261013 ZJH 料摆到 w：场景点 2 / 3 = 料的两个顶面 Mark（世界里固定）
void placePart(AsmVirtualScene& s, const PartPose& w) {
    s.vecTarget[1] = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(kL0, w.dDeg);
    s.vecTargetDeg[1] = w.dDeg;
    s.vecTarget[2] = qal::Vec2{w.dX, w.dY} + qal::rotateDeg(kL1, w.dDeg);
    s.vecTargetDeg[2] = w.dDeg;
}

// 20261013 ZJH 场景：点 1 的目标（下看）+ 料盘相机 2；料先摆在 (100, 50, 3°)
void simScene(AsmVirtualScene& s) {
    s.setupPoints(1, 0.0, 0.0, 0.0);
    for (int k = 0; k < 2; ++k) {
        s.vecTarget.push_back(qal::Vec2{});
        s.vecTargetDeg.push_back(0.0);
        s.vecObject0.push_back(qal::Vec2{});
        s.vecObjectDeg0.push_back(0.0);
    }
    quartz::test::AsmSimCamera cam;
    cam.vCenterWorld = qal::Vec2{100.0, 50.0};
    cam.dScale = 0.02;
    cam.dRotDeg = 0.5;
    s.vecCam.push_back(cam);
    placePart(s, PartPose{100.0, 50.0, 3.0});
}

// 20261013 ZJH 位置表：目标1（下看，相机 1）、对象1（上看拍底面 Mark，借相机 1：步进场景不管视野）、料1 / 料2（料盘相机 2）
QVector<AsmRigPos> simLayout() {
    QVector<AsmRigPos> vec;
    AsmRigPos t;
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("下看");
    t.nCam = 1;
    t.eRole = AsmRole::Target;
    vec << t;
    AsmRigPos o = t;
    o.strName = QStringLiteral("对象1");
    o.strCamera = QStringLiteral("上看");
    o.eRole = AsmRole::Object;
    o.bTargetMark = false;
    vec << o;
    for (int k = 1; k <= 2; ++k) {
        AsmRigPos p;
        p.strName = QStringLiteral("料%1").arg(k);
        p.strCamera = QStringLiteral("料盘");
        p.nCam = 2;
        p.eRole = AsmRole::Part;
        p.nPoint = k;
        p.nScenePoint = k + 1;
        vec << p;
    }
    return vec;
}

// 20261013 ZJH 结果表里的标量
double num(const quartz::abi::ResultTable& t, const QString& strNode, const char* sz) {
    const QVariantList lst = t.scalar(strNode + QLatin1Char('.') + QLatin1String(sz));
    return lst.isEmpty() ? std::nan("") : lst.first().toDouble();
}

// 20261013 ZJH 平台走到虚拟位姿 a（经运行时的运动输出：机械手 / UVW 走平台换算）
void moveTo(AsmStepRig& rig, const qal::Axis3& a) {
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(rig.pRt->motion()->moveAbsolute(a, 5000, nullptr, &bTimeout, &strErr), strErr.toStdString());
}

// 20261013 ZJH 一整拍：示教（机械手在 K、料在起始位姿）→ 料换到 w → 拾取 → 走过去抓 → 走到上看拍照位 U → 拍对象、拍目标、计算 → 走到放置位姿。
// 交回放好之后底面 Mark 与目标的残差（mm）与角差；pdGripDiff 交回「抓到手里的相对位姿」与示教那一刻的差（mm）
void pickAndPlace(AsmStepRig& rig, const qal::Axis3& axisK, const PartPose& w, const qal::Axis3& axisU, double* pdResMm, double* pdResDeg, double* pdGripDiff) {
    rig.setParams(trunk::kPickSolve, {{QStringLiteral("gripSource"), 0}});
    moveTo(rig, axisK);
    REQUIRE(rig.run(AsmAction::PickTeach).bOk);
    // 20261013 ZJH 示教那一刻要是就这样抓：底面 Mark 在轴位 0 时的位置（相对抓法的真值）
    AsmVirtualScene probe = rig.scene;
    probe.grasp(rig.virtualPose(), qal::Vec2{100.0, 50.0}, 3.0, 1, kBottom, 0.0);
    const qal::Vec2 vTeach0 = probe.vecObject0.at(0);
    placePart(rig.scene, w);
    moveTo(rig, qal::Axis3{0.0, 0.0, 0.0});   // 20261013 ZJH 拍料时机械手在别处
    quartz::abi::ResultTable t;
    REQUIRE(rig.run(AsmAction::Pick, &t).bOk);
    const qal::Axis3 aPick{num(t, trunk::kPickSolve, "axisX"), num(t, trunk::kPickSolve, "axisY"), num(t, trunk::kPickSolve, "axisD")};
    moveTo(rig, aPick);
    rig.scene.grasp(rig.virtualPose(), qal::Vec2{w.dX, w.dY}, w.dDeg, 1, kBottom, 0.0);   // 20261013 ZJH 抓走：底面 Mark 从此随平台
    *pdGripDiff = std::hypot(rig.scene.vecObject0.at(0).dX - vTeach0.dX, rig.scene.vecObject0.at(0).dY - vTeach0.dY);
    moveTo(rig, axisU);   // 20261013 ZJH 拿到上看相机上方
    REQUIRE(rig.run(AsmAction::Object).bOk);
    REQUIRE(rig.run(AsmAction::Target).bOk);
    quartz::abi::ResultTable tc;
    REQUIRE(rig.run(AsmAction::Compute, &tc).bOk);
    const qal::Axis3 aPlace{num(tc, trunk::kMotionOut, "axisX"), num(tc, trunk::kMotionOut, "axisY"), num(tc, trunk::kMotionOut, "axisD")};
    moveTo(rig, aPlace);   // 20261013 ZJH 放
    // 20261013 ZJH 只看点 1（场景点 2 / 3 是料盘里的顶面 Mark，residual() 会把它们也算进去）
    const qal::Axis3 aNow = rig.virtualPose();
    const qal::Vec2 d = rig.scene.objectWorld(1, aNow) - rig.scene.vecTarget.at(0);
    *pdResMm = std::hypot(d.dX, d.dY);
    *pdResDeg = std::fabs(qal::signedNormDeg(rig.scene.objectDeg(1, aNow) - rig.scene.vecTargetDeg.at(0)));
}

}   // namespace

TEST_CASE("Q9c-T5 step scene grasp: the grasped point rides the platform exactly from the grasp pose on") {
    AsmVirtualScene s;
    s.setupPoints(1, 0.0, 0.0, 0.0);
    s.vRc0 = qal::Vec2{3.0, -2.0};   // 20261013 ZJH 旋转中心不在原点也成立
    const qal::Axis3 a{12.0, -7.0, 5.0};
    const qal::Vec2 vPart{40.0, 30.0};
    s.grasp(a, vPart, 20.0, 1, kBottom, 0.0);
    const qal::Vec2 w = vPart + qal::rotateDeg(kBottom, 20.0);   // 20261013 ZJH 抓的那一刻：对象 Mark 就在料上那一点
    CHECK(std::hypot(s.objectWorld(1, a).dX - w.dX, s.objectWorld(1, a).dY - w.dY) < 1e-9);
    CHECK(s.objectDeg(1, a) == doctest::Approx(20.0));
    const qal::Axis3 b{-3.0, 4.0, -10.0};   // 20261013 ZJH 平台再走：跟着平台的刚体运动走
    const qal::Vec2 vB = s.rotCenter(b) + qal::rotateDeg(w - s.rotCenter(a), s.sign.nD * (b.dD - a.dD));
    CHECK(std::hypot(s.objectWorld(1, b).dX - vB.dX, s.objectWorld(1, b).dY - vB.dY) < 1e-9);
    CHECK(s.objectDeg(1, b) == doctest::Approx(20.0 + s.sign.nD * (b.dD - a.dD)));
}

TEST_CASE("Q9c-T5 pick then place on an XY-theta stage (guide + pick): the grip in hand equals the taught grip, the bottom Mark lands on the target") {
    AsmStepRig rig(simScene, simLayout(), true, qal::StageParam{}, [](AssemblyDef& d) { d.sections.bPick = true; });
    double dRes = 1.0, dResDeg = 1.0, dGrip = 1.0;
    pickAndPlace(rig, qal::Axis3{130.0, -70.0, -3.0}, PartPose{103.0, 47.5, 13.0}, qal::Axis3{0.5, -0.4, 0.2}, &dRes, &dResDeg, &dGrip);
    CHECK(dGrip < 1e-6);    // 20261013 ZJH 拾取在整条链上是刚体运动：抓到手里与示教时一样
    CHECK(dRes < 0.005);    // 20261013 ZJH 放好之后
    CHECK(dResDeg < 0.005);
}

TEST_CASE("Q9c-T5 pick then place with a robot (place template + pick): the grip in hand equals the taught grip, the bottom Mark lands on the target") {
    qal::StageParam robot;   // 20261013 ZJH 机械手平台（逻辑轴向 +1，物理轴向在机械手参数里）
    robot.eKind = qal::StageKind::Robot;
    AsmStepRig rig(simScene, simLayout(), true, robot, [](AssemblyDef& d) {
        d.strTemplate = kAsmTemplatePlace;
        d.sections.bPick = true;
    });
    double dRes = 1.0, dResDeg = 1.0, dGrip = 1.0;
    pickAndPlace(rig, qal::Axis3{131.0, 69.0, 4.0}, PartPose{98.0, 52.0, -20.0}, qal::Axis3{-0.6, 0.3, -0.5}, &dRes, &dResDeg, &dGrip);
    CHECK(dGrip < 1e-6);
    CHECK(dRes < 0.005);
    CHECK(dResDeg < 0.005);
}

TEST_CASE("Q9c-T5 renderer tray: JSON reads the camera, pose and marks; graspTray gives the same held offset as the step model; setTrayPose puts a new part back") {
    QTemporaryDir tmp;
    const QJsonObject scene{
        {QStringLiteral("cameras"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("下看")}, {QStringLiteral("folder"), QStringLiteral("a")},
                                                           {QStringLiteral("centerX"), -30.0}, {QStringLiteral("centerY"), -20.0}},
                                               QJsonObject{{QStringLiteral("name"), QStringLiteral("料盘")}, {QStringLiteral("folder"), QStringLiteral("b")},
                                                           {QStringLiteral("centerX"), 100.0}, {QStringLiteral("centerY"), 50.0}}}},
        {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("point"), 1}, {QStringLiteral("camera"), QStringLiteral("下看")},
                                                          {QStringLiteral("x"), -30.0}, {QStringLiteral("y"), -20.0}}}},
        {QStringLiteral("rotCenter"), QJsonObject{{QStringLiteral("x"), 3.0}, {QStringLiteral("y"), -2.0}}},
        {QStringLiteral("trayParts"), QJsonObject{{QStringLiteral("camera"), QStringLiteral("料盘")}, {QStringLiteral("x"), 100.0}, {QStringLiteral("y"), 50.0},
                                                  {QStringLiteral("deg"), 3.0},
                                                  {QStringLiteral("marks"), QJsonArray{QJsonObject{{QStringLiteral("x"), -32.5}, {QStringLiteral("y"), -18.5}},
                                                                                       QJsonObject{{QStringLiteral("x"), -24.5}, {QStringLiteral("y"), -18.5}}}}}}};
    const qal::AxisSign sign{1, -1, -1};
    AsmSceneRenderer r;
    QString strErr;
    REQUIRE_MESSAGE(AsmSceneRenderer::fromJson(scene, tmp.path(), sign, &r, &strErr), strErr.toStdString());
    REQUIRE(r.hasTray());
    CHECK(r.tray().strCamera == QStringLiteral("料盘"));
    REQUIRE(r.tray().vecMarks.size() == 2);
    CHECK_FALSE(r.trayHeld());
    // 20261013 ZJH 顶面中心 (−28.5, −18.5) 落在 (100, 50)：两个 Mark 在它两侧 ±4 mm、转 3°
    const qal::Vec2 vM1 = r.trayMarkWorld(1);
    CHECK(vM1.dX == doctest::Approx(100.0 - 4.0 * std::cos(3.0 * 3.14159265358979323846 / 180.0)));
    CHECK(vM1.dY == doctest::Approx(50.0 - 4.0 * std::sin(3.0 * 3.14159265358979323846 / 180.0)));
    // 20261013 ZJH 抓：放偏量与步进模型一致（目标点 p 在料坐标里就是它自己）
    const qal::Axis3 a{120.0, -60.0, 2.0};
    REQUIRE(r.graspTray(a, &strErr));
    CHECK(r.trayHeld());
    CHECK_FALSE(r.graspTray(a, &strErr));   // 20261013 ZJH 已经抓走
    AsmVirtualScene s;   // 20261013 ZJH 步进模型：同样的旋转中心与轴向
    s.sign = sign;
    s.vRc0 = qal::Vec2{3.0, -2.0};
    s.setupPoints(1, 0.0, 0.0, 0.0);
    const qal::Vec2 c{-28.5, -18.5};   // 20261013 ZJH 料坐标里顶面中心；料坐标 p 的世界位置 = R(3°)(p − c) + (100, 50)
    const qal::Vec2 vWorldT = qal::rotateDeg(qal::Vec2{-30.0, -20.0} - c, 3.0) + qal::Vec2{100.0, 50.0};   // 20261013 ZJH 底面 Mark（料坐标 = 目标点）此刻在哪
    s.grasp(a, vWorldT, 3.0, 1, qal::Vec2{}, 0.0);
    for (const qal::Axis3 b : {qal::Axis3{0.0, 0.0, 0.0}, qal::Axis3{1.5, -2.0, 0.7}}) {
        CHECK(std::hypot(r.objectWorld(1, b).dX - s.objectWorld(1, b).dX, r.objectWorld(1, b).dY - s.objectWorld(1, b).dY) < 1e-9);
        CHECK(qal::signedNormDeg(r.objectDeg(1, b) - s.objectDeg(1, b)) == doctest::Approx(0.0).scale(1.0));
    }
    r.setTrayPose(qal::Pose{101.0, 49.0, 5.0});   // 20261013 ZJH 换一颗料
    CHECK_FALSE(r.trayHeld());
    CHECK(r.trayPose().dDeg == 5.0);
    CHECK(r.graspTray(a, &strErr));
    // 20261013 ZJH 没有料盘：抓不了
    QJsonObject noTray = scene;
    noTray.remove(QStringLiteral("trayParts"));
    AsmSceneRenderer r2;
    REQUIRE(AsmSceneRenderer::fromJson(noTray, tmp.path(), sign, &r2, &strErr));
    CHECK_FALSE(r2.hasTray());
    CHECK_FALSE(r2.graspTray(a, &strErr));
    CHECK(strErr.contains(QStringLiteral("料盘")));
    // 20261013 ZJH 料盘相机不在场景里 / 没有 Mark：读不进
    QJsonObject bad = scene;
    QJsonObject oTray = scene.value(QStringLiteral("trayParts")).toObject();
    oTray.insert(QStringLiteral("camera"), QStringLiteral("没有"));
    bad.insert(QStringLiteral("trayParts"), oTray);
    CHECK_FALSE(AsmSceneRenderer::fromJson(bad, tmp.path(), sign, &r2, &strErr));
    oTray.insert(QStringLiteral("camera"), QStringLiteral("料盘"));
    oTray.insert(QStringLiteral("marks"), QJsonArray{});
    bad.insert(QStringLiteral("trayParts"), oTray);
    CHECK_FALSE(AsmSceneRenderer::fromJson(bad, tmp.path(), sign, &r2, &strErr));
    // 20261013 ZJH 只拾取：没有点、有料盘也能读
    QJsonObject pickOnly = scene;
    pickOnly.insert(QStringLiteral("points"), QJsonArray{});
    CHECK_MESSAGE(AsmSceneRenderer::fromJson(pickOnly, tmp.path(), sign, &r2, &strErr), strErr.toStdString());
}

TEST_CASE("Q9c-T5 image level: the tray camera finds the part, the pick pose grips it like the teach, then up-look + down-look place it within 10 um / 0.02 deg (two points)") {
    // 20261013 ZJH 两个对位点：料底面两个 Mark 对两个目标（转角由 60 mm 连线定；单点只靠一颗 60 px 小 Mark 定角，开环一次放角度到不了 0.02°）
    quartz::test::AsmImageRig rig(2, false, 0, 0, qal::StageParam{}, true);
    quartz::vision::StationDef* pSt = rig.sol.station(QStringLiteral("装配1"));
    REQUIRE(pSt != nullptr);
    quartz::vision::FlowNode* pPick = pSt->flow.node(trunk::kPickSolve);
    REQUIRE(pPick != nullptr);
    pPick->params.set(QStringLiteral("gripSource"), 0);   // 20261013 ZJH 示教读当前位姿
    rig.start();
    const std::shared_ptr<AsmRuntime> pRt = rig.pDir->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    std::shared_ptr<AsmSceneRenderer> pScene = rig.pAsm->scene(QStringLiteral("装配1"));
    REQUIRE(pScene != nullptr);
    auto moveTo = [&](const qal::Axis3& a) {
        bool bTimeout = false;
        QString strErr;
        REQUIRE_MESSAGE(pRt->motion()->moveAbsolute(a, 5000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    };
    // 20261013 ZJH 示教的抓取位：放好时的料坐标原点 (0, 0)（= 旋转中心 rc0）抓在手里的位置，再偏一点（抓得不正，放的时候上看纠正）
    const qal::Vec2 c{-28.5, -18.5};
    const qal::Vec2 vRc0Part = qal::rotateDeg(qal::Vec2{0.0, 0.0} - c, 3.0) + qal::Vec2{100.0, 50.0};   // 20261013 ZJH 料坐标原点此刻在世界的哪
    const qal::Axis3 axisK{vRc0Part.dX + 0.2, -(vRc0Part.dY) - 0.1, -3.0 + 0.3};                        // 20261013 ZJH 轴向 (+1, −1, −1)
    moveTo(axisK);
    AsmCompletion cc = rig.fire(AsmAction::PickTeach);
    REQUIRE_MESSAGE(cc.bOk, cc.strErr.toStdString());
    // 20261013 ZJH 示教那一刻要是就这样抓：放偏量（相对抓法的真值）
    AsmSceneRenderer probe = *pScene;
    QString strErr;
    REQUIRE(probe.graspTray(axisK, &strErr));
    const qal::Pose eTeach = probe.partError();
    // 20261013 ZJH 换一颗料：挪 (0.6, −0.3)、转到 6°
    pScene->setTrayPose(qal::Pose{100.6, 49.7, 6.0});
    moveTo(qal::Axis3{0.0, 0.0, 0.0});   // 20261013 ZJH 拍料时机械手在别处
    REQUIRE_MESSAGE(pScene->renderAt(qal::Axis3{0.0, 0.0, 0.0}, &strErr), strErr.toStdString());   // 20261013 ZJH 换了料：重画（不靠到位回调）
    cc = rig.fire(AsmAction::Pick);
    REQUIRE_MESSAGE(cc.bOk, cc.strErr.toStdString());
    REQUIRE(cc.bHasAxis);
    moveTo(cc.axisOut);
    REQUIRE(pScene->graspTray(cc.axisOut, &strErr));
    const qal::Pose ePick = pScene->partError();
    CHECK(std::hypot(ePick.dX - eTeach.dX, ePick.dY - eTeach.dY) < 0.01);   // 20261013 ZJH 抓到手里与示教时一样（图像级：10 µm）
    CHECK(std::fabs(qal::signedNormDeg(ePick.dDeg - eTeach.dDeg)) < 0.02);
    moveTo(qal::Axis3{0.0, 0.0, 0.0});   // 20261013 ZJH 拿到上看拍照位
    REQUIRE_MESSAGE(pScene->renderAt(qal::Axis3{0.0, 0.0, 0.0}, &strErr), strErr.toStdString());   // 20261013 ZJH 抓走了：料盘里没料、对象 Mark 跟着手里的料
    cc = rig.fire(AsmAction::Pick);   // 20261013 ZJH 料盘空了：拍料找不到，拾取回 NG（不会拿上一颗的位姿去抓）
    CHECK_FALSE(cc.bOk);
    CHECK_FALSE(cc.bHasAxis);
    cc = rig.fire(AsmAction::Object);
    REQUIRE_MESSAGE(cc.bOk, cc.strErr.toStdString());
    cc = rig.fire(AsmAction::Target);
    REQUIRE_MESSAGE(cc.bOk, cc.strErr.toStdString());
    cc = rig.fire(AsmAction::Compute);
    REQUIRE_MESSAGE(cc.bOk, cc.strErr.toStdString());
    moveTo(cc.axisOut);   // 20261013 ZJH 放
    double dDeg = 1.0;
    CHECK(pScene->residualMm(cc.axisOut, &dDeg) < 0.01);
    CHECK(dDeg < 0.02);
}
