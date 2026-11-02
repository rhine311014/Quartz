// 20261026 ZJH P2-g1 用途「目标+对象」（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md §1 g1）。
//
// 为什么非测不可：
//   · 固定上料相机一次拍、目标是设定好的图像位置——这种用法原来没有，按「不是对象就当目标」写的分支会把它静默落进错的那边
//     （标定取错那份、拍目标时报「没有目标位置」让全流程起手就失败）；
//   · 偏差 = 对象 − 基准，要与「目标拍在基准那里」的两位置工位逐位一样，否则现场换成上料定位后精度悄悄变；
//   · 没设基准不能拿 0 当基准去算（平台会被送到图像原点那一处）。
#include <doctest/doctest.h>

#include "AsmCalibCore.h"     // 被测：asmCalibRoleOf / asmCalibSaveRoles / calibSourceIndex
#include "AsmCalibStore.h"    // 被测：按对象那份存取
#include "AsmCreate.h"        // 被测：asmPairPoint
#include "AsmStepCore.h"      // 被测：captureRole / computeInputOf / asmMissingReference
#include "AsmTestSupport.h"   // 虚拟场景、工步夹具
#include "AsmTrunk.h"         // trunk 节点名
#include "AsmVars.h"          // 被测：refs 往返
#include "AssemblyDef.h"      // 被测：用途写法、校验
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>
#include <memory>

using namespace quartz::assembly;
using quartz::align::Pose;

namespace {

// 20261026 ZJH 一个拍照位置（位置工位名按生成规则）
AsmPosition rowOf(const QString& strName, const QString& strCam, AsmRole eRole, int nPoint) {
    AsmPosition p;
    p.strName = strName;
    p.strCamera = strCam;
    p.eRole = eRole;
    p.nPoint = nPoint;
    p.strStation = QStringLiteral("装配1·") + strName;
    return p;
}

// 20261026 ZJH 校验的原因（过了 = 空）
QString whyOf(const AssemblyDef& d) {
    QString strErr;
    return d.validate(&strErr) ? QString() : strErr;
}

// 20261026 ZJH 一行目标+对象的工步夹具（相机1 拍场景第 1 点的对象 Mark）
quartz::test::AsmStepRig* newRefRig() {
    QVector<quartz::test::AsmRigPos> vecLay(1);
    vecLay[0].strName = QStringLiteral("上料1");
    vecLay[0].strCamera = QStringLiteral("相机1");
    vecLay[0].nCam = 1;
    vecLay[0].eRole = AsmRole::TargetRef;
    vecLay[0].nPoint = 1;
    vecLay[0].nScenePoint = 1;
    vecLay[0].bTargetMark = false;   // 20261026 ZJH 拍的是跟平台走的对象 Mark
    return new quartz::test::AsmStepRig([](quartz::test::AsmVirtualScene& s) { s.setupPoints(1, 0.3, -0.2, 0.8); }, vecLay);
}

}   // namespace

TEST_CASE("P2-g1 definition: targetRef reads and writes, forms a point on its own, fixed mount only, no other row on its point") {
    AssemblyDef d;
    d.vecPositions = {rowOf(QStringLiteral("上料1"), QStringLiteral("相机1"), AsmRole::TargetRef, 1)};
    CHECK(whyOf(d).isEmpty());   // 20261026 ZJH 单独成点（没有目标 / 对象位置也行）
    QJsonObject o = d.toJson();
    CHECK(QJsonDocument(o).toJson(QJsonDocument::Compact).contains("\"role\":\"targetRef\""));
    AssemblyDef back;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK(back.vecPositions.at(0).eRole == AsmRole::TargetRef);
    CHECK(roleText(AsmRole::TargetRef) == QStringLiteral("目标+对象"));
    CHECK(errText(AsmErr::NoReference) == QStringLiteral("没设基准"));
    CHECK(static_cast<int>(AsmRole::TargetRef) == 4);
    CHECK(static_cast<int>(AsmErr::NoReference) == 19);
    // 20261026 ZJH 与目标 / 对象混用：别的点照旧成对
    AssemblyDef dMix = d;
    dMix.vecPositions << rowOf(QStringLiteral("目标2"), QStringLiteral("相机2"), AsmRole::Target, 2) << rowOf(QStringLiteral("对象2"), QStringLiteral("相机2"), AsmRole::Object, 2);
    CHECK(whyOf(dMix).isEmpty());
    // 20261026 ZJH 同一点再有对象 / 目标 / 目标+对象：拒并点名
    for (AsmRole eOther : {AsmRole::Object, AsmRole::Target, AsmRole::TargetRef}) {
        AssemblyDef dBad = d;
        dBad.vecPositions << rowOf(QStringLiteral("别的"), QStringLiteral("相机1"), eOther, 1);
        const QString strWhy = whyOf(dBad);
        INFO(strWhy.toStdString());
        CHECK(strWhy.contains(QStringLiteral("上料1")));
        CHECK(strWhy.contains(QStringLiteral("点 1")));
    }
    // 20261026 ZJH 随动 / 眼在手上：拒
    AssemblyDef dFollow = d;
    dFollow.vecPositions[0].eMount = AsmMount::FollowRot;
    dFollow.platform.eDDrive = quartz::align::DDriveType::Direct;
    CHECK(whyOf(dFollow).contains(QStringLiteral("固定安装")));
    // 20261026 ZJH 按对象找点 1：交它；按目标找：没有
    CHECK(d.position(AsmRole::Object, 1) == &d.vecPositions.at(0));
    CHECK(d.position(AsmRole::Target, 1) == nullptr);
    CHECK(d.points() == QVector<int>{1});
    // 20261026 ZJH 老写法认不得的报错里列上新写法
    QJsonObject oBad = o;
    QJsonArray arr = oBad.value(QStringLiteral("positions")).toArray();
    QJsonObject r0 = arr.at(0).toObject();
    r0.insert(QStringLiteral("role"), QStringLiteral("targetref"));
    arr[0] = r0;
    oBad.insert(QStringLiteral("positions"), arr);
    CHECK_FALSE(AssemblyDef::fromJson(oBad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("targetRef")));
}

TEST_CASE("P2-g1 calibration side: a target+object row uses the object copy; it is the fixed camera's calibration source; it pairs to the first free point") {
    AssemblyDef d;
    d.vecPositions = {rowOf(QStringLiteral("上料1"), QStringLiteral("相机1"), AsmRole::TargetRef, 1)};
    CHECK(asmCalibRoleOf(d, d.vecPositions.at(0)) == AsmRole::Object);
    CHECK(asmCalibSaveRoles(d, QStringLiteral("相机1"), true) == QVector<AsmRole>{AsmRole::Object});
    CHECK(asmCalibSourceIndex(d, QStringLiteral("相机1")) == 0);
    AsmPosition c = rowOf(QStringLiteral("标定点1"), QStringLiteral("相机1"), AsmRole::Calib, 0);
    d.vecPositions << c;
    CHECK(asmCalibRoleOf(d, d.vecPositions.at(1)) == AsmRole::Object);   // 20261026 ZJH 标定点按这台相机的生产用途：对象那份
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    quartz::align::CalibInfo info;
    info.bValid = true;
    store.setCalibFor(QStringLiteral("相机1"), AsmRole::TargetRef, info);   // 20261026 ZJH 直接按目标+对象存：落在对象那份
    CHECK(store.keys() == QStringList{QStringLiteral("相机1/object")});
    CHECK(store.calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    // 20261026 ZJH 点号：目标+对象自己成点——第一个没被占的；对象 / 目标的新点不落在它上面
    AssemblyDef dPair;
    dPair.vecPositions = {rowOf(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1), rowOf(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                          rowOf(QStringLiteral("上料2"), QStringLiteral("相机2"), AsmRole::TargetRef, 2)};
    CHECK(asmPairPoint(dPair, -1, AsmRole::TargetRef) == 3);
    CHECK(asmPairPoint(dPair, 2, AsmRole::TargetRef) == 2);   // 20261026 ZJH 换的就是它自己那行：它的点空出来
    CHECK(asmPairPoint(dPair, -1, AsmRole::Target) == 3);
}

TEST_CASE("P2-g1 engine variables: refs round trip by position station, not written when empty, a bad entry is named") {
    AsmVarsData d;
    QJsonObject o;
    QString strErr;
    REQUIRE(d.toJson(&o, &strErr));
    CHECK_FALSE(o.contains(QStringLiteral("refs")));
    d.mapRefs.insert(QStringLiteral("装配1·上料1"), AsmRefPose{612.25, 480.5, -1.75, QStringLiteral("相机1")});
    REQUIRE(d.toJson(&o, &strErr));
    REQUIRE(o.contains(QStringLiteral("refs")));
    AsmVarsData back;
    REQUIRE_MESSAGE(AsmVarsData::fromJson(o, &back, &strErr), strErr.toStdString());
    REQUIRE(back.mapRefs.contains(QStringLiteral("装配1·上料1")));
    CHECK(back.mapRefs.value(QStringLiteral("装配1·上料1")).dX == 612.25);
    CHECK(back.mapRefs.value(QStringLiteral("装配1·上料1")).dY == 480.5);
    CHECK(back.mapRefs.value(QStringLiteral("装配1·上料1")).dDeg == -1.75);
    CHECK_FALSE(back.extra.contains(QStringLiteral("refs")));   // 20261026 ZJH 认得的键不进 extra
    QJsonObject oBad = o;
    oBad.insert(QStringLiteral("refs"), QJsonObject{{QStringLiteral("上料1"), QStringLiteral("x")}});
    CHECK_FALSE(AsmVarsData::fromJson(oBad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("refs")));
    d.mapRefs.insert(QStringLiteral("装配1·上料2"), AsmRefPose{std::nan(""), 0.0, 0.0, QStringLiteral("相机1")});
    CHECK_FALSE(d.toJson(&o, &strErr));   // 20261026 ZJH 非有限数拒绝落盘
    AssemblyDef def;
    def.vecPositions = {rowOf(QStringLiteral("上料1"), QStringLiteral("相机1"), AsmRole::TargetRef, 1), rowOf(QStringLiteral("上料3"), QStringLiteral("相机1"), AsmRole::TargetRef, 3)};
    AsmVarsData v;
    CHECK(asmMissingReference(def, v) == QStringLiteral("上料1"));
    v.mapRefs.insert(QStringLiteral("装配1·上料1"), AsmRefPose{0.0, 0.0, 0.0, QStringLiteral("相机1")});
    CHECK(asmMissingReference(def, v) == QStringLiteral("上料3"));
    v.mapRefs.insert(QStringLiteral("装配1·上料3"), AsmRefPose{0.0, 0.0, 0.0, QStringLiteral("相机1")});
    CHECK(asmMissingReference(def, v).isEmpty());
}

TEST_CASE("P2-g1 flow: shooting the target does nothing, the object shot takes it, compute without a reference refuses by name, with the target's pose as reference it computes exactly like a target row, the full flow converges") {
    // 20261026 ZJH 对照：一点两位置（目标、对象同一台相机），先拍目标、再拍对象、计算
    quartz::test::AsmStepRig ref(1);
    REQUIRE(ref.run(AsmAction::Target).bOk);
    const AsmMark mkT = ref.pRt->vars().snapshot().mapTargets.value(1);   // 20261026 ZJH 目标拍在哪：拿它当基准
    REQUIRE(mkT.bValid);
    REQUIRE(ref.run(AsmAction::Object).bOk);
    REQUIRE(ref.run(AsmAction::Compute).bOk);
    const AsmVarsData vRef = ref.pRt->vars().snapshot();
    std::unique_ptr<quartz::test::AsmStepRig> pRig(newRefRig());
    quartz::test::AsmStepRig& rig = *pRig;
    // 20261026 ZJH 拍目标：什么都不拍、照样成功（全流程不在第一步就失败）
    const int nSnaps0 = rig.pPort->snaps();
    REQUIRE(rig.run(AsmAction::Target).bOk);
    CHECK(rig.pPort->snaps() == nSnaps0);
    CHECK(rig.pRt->vars().snapshot().mapTargets.isEmpty());
    // 20261026 ZJH 拍对象：它进对象表
    REQUIRE(rig.run(AsmAction::Object).bOk);
    CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).bValid);
    CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).strPosition == QStringLiteral("上料1"));
    // 20261026 ZJH 没设基准：计算拒、点名、错误码 19（不拿 0 当基准）
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Compute, &t);
    CHECK_FALSE(rep.bOk);
    CHECK(t.scalar(trunk::kPixelToWorld + QStringLiteral(".err")).value(0).toInt() == static_cast<int>(AsmErr::NoReference));
    const auto* pNode = quartz::test::asmNodeOf(rep, trunk::kPixelToWorld);
    REQUIRE(pNode != nullptr);
    CHECK(pNode->strErr.contains(QStringLiteral("上料1")));
    CHECK_FALSE(rig.pRt->vars().snapshot().bHasOutput);
    // 20261026 ZJH 基准 = 对照里目标拍到的位姿：计算结果与对照逐位一样（同一场景、同一标定、同一拍照轴位）
    rig.pRt->vars().update([&mkT](AsmVarsData& d) { d.mapRefs.insert(QStringLiteral("装配1·上料1"), AsmRefPose{mkT.dX, mkT.dY, mkT.dAngle, QStringLiteral("相机1")}); });
    REQUIRE(rig.run(AsmAction::Compute).bOk);
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK(v.axisOutput.dX == doctest::Approx(vRef.axisOutput.dX).epsilon(1e-12));
    CHECK(v.axisOutput.dY == doctest::Approx(vRef.axisOutput.dY).epsilon(1e-12));
    CHECK(v.axisOutput.dD == doctest::Approx(vRef.axisOutput.dD).epsilon(1e-12));
    CHECK(v.poseProduct.dX == doctest::Approx(vRef.poseProduct.dX).epsilon(1e-12));
    CHECK(v.poseProduct.dDeg == doctest::Approx(vRef.poseProduct.dDeg).epsilon(1e-12));
    // 20261026 ZJH 全流程：闭环收敛、复检残差 < 0.005 mm / 0.005°
    REQUIRE(rig.run(AsmAction::Full).bOk);
    const AsmVarsData vFull = rig.pRt->vars().snapshot();
    REQUIRE(vFull.bHasResidual);
    CHECK(std::fabs(vFull.poseResidual.dX) < 0.005);
    CHECK(std::fabs(vFull.poseResidual.dY) < 0.005);
    CHECK(std::fabs(vFull.poseResidual.dDeg) < 0.005);
}

// 20261026 ZJH P2-g2（裁定 P2g-6 / P2g-7）：objectOnce 只在真时写、新建工位缺省真；targetFrom 只在每次拍时写、只给目标行；用过的 Mark 只在真时写 spent
TEST_CASE("P2-g2 definition and variables: objectOnce and targetFrom round trip and are written only when set; spent marks round trip; new stations default to object once") {
    AssemblyDef d;
    d.vecPositions = {rowOf(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1), rowOf(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1)};
    QJsonObject o = d.toJson();
    CHECK_FALSE(o.contains(QStringLiteral("objectOnce")));
    CHECK_FALSE(QJsonDocument(o).toJson(QJsonDocument::Compact).contains("targetFrom"));
    d.bObjectOnce = true;
    d.vecPositions[0].bTargetEvery = true;
    o = d.toJson();
    CHECK(o.value(QStringLiteral("objectOnce")).toBool());
    AssemblyDef back;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK(back.bObjectOnce);
    CHECK(back.vecPositions.at(0).bTargetEvery);
    CHECK_FALSE(back.vecPositions.at(1).bTargetEvery);
    CHECK(whyOf(back).isEmpty());
    AssemblyDef bad = back;
    bad.vecPositions[1].bTargetEvery = true;   // 20261026 ZJH 对象行不许
    CHECK(whyOf(bad).contains(QStringLiteral("目标从哪来")));
    QJsonObject oBad = o;
    QJsonArray arr = oBad.value(QStringLiteral("positions")).toArray();
    QJsonObject r0 = arr.at(0).toObject();
    r0.insert(QStringLiteral("targetFrom"), QStringLiteral("sometimes"));
    arr[0] = r0;
    oBad.insert(QStringLiteral("positions"), arr);
    CHECK_FALSE(AssemblyDef::fromJson(oBad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("sometimes")));
    CHECK(defaultAssemblyDef({QStringLiteral("相机1")}, {}).bObjectOnce);
    // 20261026 ZJH 引擎变量：spent 只在真时写
    AsmVarsData v;
    AsmMark m;
    m.bValid = true;
    v.mapObjects.insert(1, m);
    QJsonObject ov;
    REQUIRE(v.toJson(&ov, &strErr));
    CHECK_FALSE(QJsonDocument(ov).toJson(QJsonDocument::Compact).contains("spent"));
    v.mapObjects[1].bSpent = true;
    REQUIRE(v.toJson(&ov, &strErr));
    AsmVarsData vb;
    REQUIRE_MESSAGE(AsmVarsData::fromJson(ov, &vb, &strErr), strErr.toStdString());
    CHECK(vb.mapObjects.value(1).bSpent);
}

TEST_CASE("P2-g2 flow: with objectOnce a second compute needs a new object shot (also after a full flow); without it the old reuse stays; a target shot every time is spent once the piece is done") {
    // 20261026 ZJH 新工位（objectOnce）
    {
        quartz::test::AsmStepRig rig(1);
        AssemblyDef d = rig.def;
        d.bObjectOnce = true;
        rig.pRt->setDef(d);
        REQUIRE(rig.run(AsmAction::Target).bOk);
        REQUIRE(rig.run(AsmAction::Object).bOk);
        REQUIRE(rig.run(AsmAction::Compute).bOk);
        CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).bSpent);
        CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).bValid);   // 20261026 ZJH 位姿照留（机台示意照画）
        quartz::abi::ResultTable t;
        const quartz::vision::RunReport rep = rig.run(AsmAction::Compute, &t);
        CHECK_FALSE(rep.bOk);
        const auto* pNode = quartz::test::asmNodeOf(rep, trunk::kPixelToWorld);
        REQUIRE(pNode != nullptr);
        CHECK(pNode->strErr.contains(QStringLiteral("先拍对象")));
        CHECK(t.scalar(trunk::kPixelToWorld + QStringLiteral(".err")).value(0).toInt() == static_cast<int>(AsmErr::MissingMarks));
        REQUIRE(rig.run(AsmAction::Object).bOk);
        CHECK(rig.run(AsmAction::Compute).bOk);
        // 20261026 ZJH 全流程（闭环 + 复检）之后同样：复检重拍的那一份也作废
        REQUIRE(rig.run(AsmAction::Full).bOk);
        CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).bSpent);
        CHECK_FALSE(rig.run(AsmAction::Compute).bOk);
    }
    // 20261026 ZJH 没有复检段：闭环对完位（下发过）对象就作废（不靠复检那一下）
    {
        QVector<quartz::test::AsmRigPos> vecLay(1);
        vecLay[0].strName = QStringLiteral("上料1");
        vecLay[0].strCamera = QStringLiteral("相机1");
        vecLay[0].eRole = AsmRole::TargetRef;
        vecLay[0].bTargetMark = false;
        quartz::test::AsmStepRig rig([](quartz::test::AsmVirtualScene& s) { s.setupPoints(1, 0.3, -0.2, 0.8); }, vecLay, true, quartz::align::StageParam{},
                                     [](AssemblyDef& d) {
                                         d.bObjectOnce = true;
                                         d.sections.bRecheck = false;
                                     });
        quartz::test::AsmStepRig ref(1);
        REQUIRE(ref.run(AsmAction::Target).bOk);
        const AsmMark mkT = ref.pRt->vars().snapshot().mapTargets.value(1);
        rig.pRt->vars().update([&mkT](AsmVarsData& d) { d.mapRefs.insert(QStringLiteral("装配1·上料1"), AsmRefPose{mkT.dX, mkT.dY, mkT.dAngle, QStringLiteral("相机1")}); });
        REQUIRE(rig.run(AsmAction::Full).bOk);
        CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).bSpent);
        CHECK_FALSE(rig.run(AsmAction::Compute).bOk);
    }
    // 20261026 ZJH 老方案（没有 objectOnce）：拍一次对象连算两次照旧
    {
        quartz::test::AsmStepRig rig(1);
        REQUIRE(rig.run(AsmAction::Target).bOk);
        REQUIRE(rig.run(AsmAction::Object).bOk);
        REQUIRE(rig.run(AsmAction::Compute).bOk);
        CHECK(rig.run(AsmAction::Compute).bOk);
        CHECK_FALSE(rig.pRt->vars().snapshot().mapObjects.value(1).bSpent);
    }
    // 20261026 ZJH 每次拍的目标（有复检段）：计算之后还在（复检要用）、复检之后作废；没有复检段时计算之后就作废
    {
        quartz::test::AsmStepRig rig(1);
        AssemblyDef d = rig.def;
        d.vecPositions[0].bTargetEvery = true;
        rig.pRt->setDef(d);
        REQUIRE(rig.run(AsmAction::Target).bOk);
        REQUIRE(rig.run(AsmAction::Object).bOk);
        REQUIRE(rig.run(AsmAction::Compute).bOk);
        CHECK_FALSE(rig.pRt->vars().snapshot().mapTargets.value(1).bSpent);
        REQUIRE(rig.run(AsmAction::Recheck).bOk);
        CHECK(rig.pRt->vars().snapshot().mapTargets.value(1).bSpent);
        quartz::abi::ResultTable t;
        const quartz::vision::RunReport rep = rig.run(AsmAction::Compute, &t);
        CHECK_FALSE(rep.bOk);
        const auto* pNode = quartz::test::asmNodeOf(rep, trunk::kPixelToWorld);
        REQUIRE(pNode != nullptr);
        CHECK(pNode->strErr.contains(QStringLiteral("先拍目标")));
        REQUIRE(rig.run(AsmAction::Target).bOk);   // 20261026 ZJH 重拍目标：又能算
        CHECK(rig.run(AsmAction::Compute).bOk);
        AssemblyDef dNoRe = d;
        dNoRe.sections.bRecheck = false;
        rig.pRt->setDef(dNoRe);
        REQUIRE(rig.run(AsmAction::Target).bOk);
        REQUIRE(rig.run(AsmAction::Compute).bOk);
        CHECK(rig.pRt->vars().snapshot().mapTargets.value(1).bSpent);   // 20261026 ZJH 没有复检段：对位之后就作废
    }
}

// 20261026 ZJH P2-g3（裁定 P2g-3）：运行时设基准——写进那个品种的引擎变量、当场落盘、记审计；不是目标+对象 / 非有限数 / 品种对不上都拒；
// 「当前这件」取这个位置最近一拍的对象位姿，没拍过说先拍
TEST_CASE("P2-g3 runtime: setReference writes the product's refs and saves; refuses other roles, non-finite values and a stale product; the last shot gives the current piece") {
    std::unique_ptr<quartz::test::AsmStepRig> pRig(newRefRig());
    quartz::test::AsmStepRig& rig = *pRig;
    const QString strProduct = rig.pRt->vars().owner();   // 20261102 ZJH 第 2 刀 P2：这份引擎变量是谁的（原来是当前品种）
    QString strErr;
    quartz::align::Pose pose;
    CHECK_FALSE(asmReferenceFromLastShot(rig.pRt->def(), rig.pRt->vars().snapshot(), QStringLiteral("上料1"), &pose, &strErr));
    CHECK(strErr.contains(QStringLiteral("先把件放好")));
    REQUIRE(rig.run(AsmAction::Object).bOk);
    {   // 20261027 ZJH 那一拍没定位成功：不拿它当基准
        AsmVarsData vBad = rig.pRt->vars().snapshot();
        vBad.mapObjects[1].bValid = false;
        CHECK_FALSE(asmReferenceFromLastShot(rig.pRt->def(), vBad, QStringLiteral("上料1"), &pose, &strErr));
    }
    REQUIRE(asmReferenceFromLastShot(rig.pRt->def(), rig.pRt->vars().snapshot(), QStringLiteral("上料1"), &pose, &strErr));
    const AsmMark mk = rig.pRt->vars().snapshot().mapObjects.value(1);
    CHECK(pose.dX == mk.dX);
    CHECK(pose.dY == mk.dY);
    CHECK(pose.dDeg == mk.dAngle);
    CHECK_FALSE(asmReferenceFromLastShot(rig.pRt->def(), rig.pRt->vars().snapshot(), QStringLiteral("别的"), &pose, &strErr));
    REQUIRE_MESSAGE(rig.pRt->setReference(strProduct, QStringLiteral("上料1"), quartz::align::Pose{100.5, 200.25, -1.5}, &strErr), strErr.toStdString());
    CHECK(rig.pRt->vars().snapshot().mapRefs.value(QStringLiteral("装配1·上料1")).dY == 200.25);
    AsmVarsStore again(rig.pRt->vars().filePath(), QString());   // 20261026 ZJH 已落盘（20261102 ZJH 第 2 刀：同一个文件）
    QString strWarn;
    REQUIRE(again.load(&strWarn));
    CHECK(again.snapshot().mapRefs.value(QStringLiteral("装配1·上料1")).dX == 100.5);
    CHECK_FALSE(rig.pRt->setReference(strProduct, QStringLiteral("不存在"), quartz::align::Pose{}, &strErr));
    CHECK_FALSE(rig.pRt->setReference(strProduct, QStringLiteral("上料1"), quartz::align::Pose{std::nan(""), 0.0, 0.0}, &strErr));
    CHECK_FALSE(rig.pRt->setReference(QStringLiteral("assets/别的配方"), QStringLiteral("上料1"), quartz::align::Pose{1.0, 2.0, 3.0}, &strErr));
    CHECK(strErr.contains(QStringLiteral("换过配方")));   // 20261102 ZJH 第 2 刀 P2：基准随配方
    CHECK(rig.pRt->vars().snapshot().mapRefs.value(QStringLiteral("装配1·上料1")).dX == 100.5);   // 20261026 ZJH 拒了不动
}

// 20261027 ZJH P2-g 评审重要 1：基准跟着位置工位走——改名不丢、两个目标+对象互换名字不串；换了相机 = 没设；三个数缺一个按坏文件
TEST_CASE("P2-g1 references follow the position station: a rename keeps it, swapping names does not swap them, a camera change unsets it, a missing number is refused") {
    AsmPosition a = rowOf(QStringLiteral("上料1"), QStringLiteral("相机1"), AsmRole::TargetRef, 1);
    AsmPosition b = rowOf(QStringLiteral("上料2"), QStringLiteral("相机2"), AsmRole::TargetRef, 2);
    AsmVarsData v;
    v.mapRefs.insert(a.strStation, AsmRefPose{10.0, 20.0, 0.0, QStringLiteral("相机1")});
    v.mapRefs.insert(b.strStation, AsmRefPose{30.0, 40.0, 0.0, QStringLiteral("相机2")});
    AsmRefPose r;
    // 20261027 ZJH 互换名字（位置工位名不变）：各自的基准不串
    std::swap(a.strName, b.strName);
    REQUIRE(asmRefOf(a, v, &r));
    CHECK(r.dX == 10.0);
    REQUIRE(asmRefOf(b, v, &r));
    CHECK(r.dX == 30.0);
    // 20261027 ZJH 改名：照找得到
    a.strName = QStringLiteral("A工位");
    CHECK(asmRefOf(a, v, nullptr));
    // 20261027 ZJH 换相机：当没设（门与计算都拒）
    a.strCamera = QStringLiteral("相机3");
    CHECK_FALSE(asmRefOf(a, v, nullptr));
    AssemblyDef d;
    d.vecPositions = {a, b};
    CHECK(asmMissingReference(d, v) == QStringLiteral("A工位"));
    // 20261027 ZJH 缺 y：读盘拒（不拿 0 当基准）
    QJsonObject o;
    QString strErr;
    REQUIRE(v.toJson(&o, &strErr));
    QJsonObject oRefs = o.value(QStringLiteral("refs")).toObject();
    QJsonObject oOne = oRefs.value(a.strStation).toObject();
    CHECK(oOne.value(QStringLiteral("camera")).toString() == QStringLiteral("相机1"));
    oOne.remove(QStringLiteral("y"));
    oRefs.insert(a.strStation, oOne);
    o.insert(QStringLiteral("refs"), oRefs);
    AsmVarsData back;
    CHECK_FALSE(AsmVarsData::fromJson(o, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("缺 x / y / d")));
}

// 20261027 ZJH P2-g 评审重要 1：设基准按位置工位名存、记相机；值没变不再记审计
TEST_CASE("P2-g3 runtime: setReference keys by the position station with the camera") {
    std::unique_ptr<quartz::test::AsmStepRig> pRig(newRefRig());
    quartz::test::AsmStepRig& rig = *pRig;
    const QString strProduct = rig.pRt->vars().owner();   // 20261102 ZJH 第 2 刀 P2：这份引擎变量是谁的（原来是当前品种）
    QString strErr;
    REQUIRE(rig.pRt->setReference(strProduct, QStringLiteral("上料1"), Pose{5.0, 6.0, 7.0}, &strErr));
    const AsmVarsData v = rig.pRt->vars().snapshot();
    REQUIRE(v.mapRefs.contains(QStringLiteral("装配1·上料1")));
    CHECK(v.mapRefs.value(QStringLiteral("装配1·上料1")).strCamera == QStringLiteral("相机1"));
    CHECK(rig.pRt->setReference(strProduct, QStringLiteral("上料1"), Pose{5.0, 6.0, 7.0}, &strErr));   // 20261027 ZJH 同值照样成功
}

// 20261027 ZJH A2-a2b：找顶点的位置拍照时请求带角度键 dir（端口按它取朝向，angle 是夹角）；Mark 模板不带；端口取键按请求；
// 基准认定位方式（换了 = 没设）；向导比对认定位方式
TEST_CASE("A2-a2b capture: a find-corner position asks for dir as its angle; the port honours the request key; references and settings see the locator") {
    QVector<quartz::test::AsmRigPos> vecLay(2);
    vecLay[0].strName = QStringLiteral("目标1");
    vecLay[0].strCamera = QStringLiteral("相机1");
    vecLay[0].eRole = AsmRole::Target;
    vecLay[1].strName = QStringLiteral("对象1");
    vecLay[1].strCamera = QStringLiteral("相机1");
    vecLay[1].eRole = AsmRole::Object;
    vecLay[1].bTargetMark = false;
    quartz::test::AsmStepRig rig([](quartz::test::AsmVirtualScene& s) { s.setupPoints(1, 0.3, -0.2, 0.8); }, vecLay, true, quartz::align::StageParam{},
                                 [](AssemblyDef& d) { d.vecPositions[1].strLocator = QStringLiteral("corner"); });
    REQUIRE(rig.run(AsmAction::Object).bOk);
    const QVector<quartz::align::PosRequest> vecReq = rig.pPort->lastRequests();
    REQUIRE(vecReq.size() == 1);
    CHECK(vecReq.at(0).strAngleKey == QStringLiteral("dir"));
    CHECK(rig.pRt->vars().snapshot().mapObjects.value(1).strLocator == QStringLiteral("corner"));   // 20261027 ZJH 评审重要 7：上一拍记定位方式
    REQUIRE(rig.run(AsmAction::Target).bOk);
    CHECK(rig.pPort->lastRequests().value(0).strAngleKey.isEmpty());
    // 20261027 ZJH 基准认定位方式
    AsmPosition p = rowOf(QStringLiteral("上料1"), QStringLiteral("相机1"), AsmRole::TargetRef, 1);
    AsmVarsData v;
    v.mapRefs.insert(p.strStation, AsmRefPose{1.0, 2.0, 3.0, QStringLiteral("相机1"), QString()});
    CHECK(asmRefOf(p, v, nullptr));
    p.strLocator = QStringLiteral("corner");
    CHECK_FALSE(asmRefOf(p, v, nullptr));
    v.mapRefs[p.strStation].strLocator = QStringLiteral("corner");
    CHECK(asmRefOf(p, v, nullptr));
    QJsonObject o;
    QString strErr;
    REQUIRE(v.toJson(&o, &strErr));
    AsmVarsData back;
    REQUIRE(AsmVarsData::fromJson(o, &back, &strErr));
    CHECK(back.mapRefs.value(p.strStation).strLocator == QStringLiteral("corner"));
    {
        QJsonObject oBad = o;   // 20261027 ZJH locator 写成数
        QJsonObject oRefs = oBad.value(QStringLiteral("refs")).toObject();
        QJsonObject oOne = oRefs.value(p.strStation).toObject();
        oOne.insert(QStringLiteral("locator"), 5);
        oRefs.insert(p.strStation, oOne);
        oBad.insert(QStringLiteral("refs"), oRefs);
        AsmVarsData bad;
        CHECK_FALSE(AsmVarsData::fromJson(oBad, &bad, &strErr));
        CHECK(strErr.contains(QStringLiteral("locator")));
    }
    // 20261027 ZJH 向导比对
    AssemblyDef a = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AssemblyDef b = a;
    b.vecPositions[0].strLocator = QStringLiteral("corner");
    CHECK_FALSE(sameAssemblySettings(a, b));
    // 20261027 ZJH 找顶点的上料位置设基准：记下定位方式（读回认得）
    QVector<quartz::test::AsmRigPos> vecRef(1);
    vecRef[0].strName = QStringLiteral("上料1");
    vecRef[0].strCamera = QStringLiteral("相机1");
    vecRef[0].nCam = 1;
    vecRef[0].eRole = AsmRole::TargetRef;
    vecRef[0].nPoint = 1;
    vecRef[0].nScenePoint = 1;
    vecRef[0].bTargetMark = false;
    quartz::test::AsmStepRig rigRef([](quartz::test::AsmVirtualScene& s) { s.setupPoints(1, 0.3, -0.2, 0.8); }, vecRef, true, quartz::align::StageParam{},
                                    [](AssemblyDef& d) { d.vecPositions[0].strLocator = QStringLiteral("corner"); });
    REQUIRE(rigRef.pRt->setReference(rigRef.pRt->vars().owner(), QStringLiteral("上料1"), Pose{5.0, 6.0, 7.0}, &strErr));
    CHECK(rigRef.pRt->vars().snapshot().mapRefs.value(QStringLiteral("装配1·上料1")).strLocator == QStringLiteral("corner"));
    // 20261027 ZJH 评审次要 12：标定点不许找顶点
    {
        AssemblyDef c;   // 20261027 ZJH 一对目标 / 对象 + 一个标定点（都带位置工位名）
        c.vecPositions = {rowOf(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                          rowOf(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                          rowOf(QStringLiteral("标定点1"), QStringLiteral("相机1"), AsmRole::Calib, 0)};
        const int nCalib = 2;
        REQUIRE_MESSAGE(whyOf(c).isEmpty(), whyOf(c).toStdString());
        c.vecPositions[nCalib].strLocator = QStringLiteral("corner");
        CHECK(whyOf(c).contains(QStringLiteral("标定点")));
    }
    // 20261027 ZJH 评审重要 7：换回 Mark 模板后读进来——对象的上一拍作废、对象位置的基准删掉、落盘；目标的照留
    REQUIRE(rig.pRt->vars().snapshot().mapObjects.value(1).bValid);
    REQUIRE(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);
    rig.pRt->vars().update([](AsmVarsData& vv) {
        vv.mapRefs.insert(QStringLiteral("装配1·对象1"), AsmRefPose{1.0, 2.0, 3.0, QStringLiteral("相机1"), QStringLiteral("corner")});
        vv.bHasOutput = true;     // 20261027 ZJH 假装算过、复检过
        vv.bHasResidual = true;
    });
    REQUIRE(rig.pRt->vars().save(&strErr));
    AssemblyDef dMark = rig.def;
    dMark.vecPositions[1].strLocator.clear();
    for (int nOpen = 0; nOpen < 2; ++nOpen) {
        INFO("open ", nOpen);
        AsmRuntime rt2(QStringLiteral("装配1"), dMark, rig.tmp.path() + QStringLiteral("/装配1"));
        QStringList lstW;
        REQUIRE(rt2.open(&lstW));
        const AsmVarsData v2 = rt2.vars().snapshot();
        CHECK_FALSE(v2.mapObjects.value(1).bValid);
        CHECK(v2.mapTargets.value(1).bValid);
        CHECK_FALSE(v2.mapRefs.contains(QStringLiteral("装配1·对象1")));
        CHECK_FALSE(v2.bHasOutput);     // 20261027 ZJH 上一轮结果一并作废
        CHECK_FALSE(v2.bHasResidual);
        // 20261027 ZJH 第一次开作废并落盘（告警点名）；第二次开读到的已是作废后的、不再告警
        CHECK(lstW.join(QLatin1Char('|')).contains(QStringLiteral("上一拍作废")) == (nOpen == 0));
    }
    // 20261027 ZJH 运行中换定义（setDef）：当场作废（rig 自己那份内存里还有效）
    REQUIRE(rig.pRt->vars().snapshot().mapObjects.value(1).bValid);
    rig.pRt->setDef(dMark);
    CHECK_FALSE(rig.pRt->vars().snapshot().mapObjects.value(1).bValid);
    CHECK(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);
}
