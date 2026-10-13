// 20261014 ZJH Q10b 随动安装与眼在手上——装配侧（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md，
// 计划 docs/superpowers/plans/2026-10-14-q10b-follow-mount.md）。
// T3：安装方式的读写与校验（一台相机一种、随动要 D 直驱）、标定记录带安装方式（对不上 = 没标）、换算输入 / 料坐标 / 指纹按位置的安装方式
#include <doctest/doctest.h>
#include "AlignPixelToPlatform.h"  // align::imageToPlatform：换算对照
#include "AsmCalibCore.h"          // 20261014 ZJH Q10b-T4 被测：标定来源、走位求解
#include "AsmCalibStore.h"         // 被测：标定记录带安装方式
#include "AsmPick.h"               // asmPartAbs / AsmPickFrame：料绝对坐标对照
#include "AsmPipeline.h"           // 被测：asmPixelToWorld 按点的相机安装
#include "AsmRuntime.h"            // 被测：标定指纹 / 料指纹
#include "AsmStepCore.h"           // 被测：computeInputOf / asmPartFrameOf
#include "AsmImageRig.h"           // 20261014 ZJH Q10b-T5 图像级夹具（组合根全流程）
#include "AsmMachine.h"            // 20261014 ZJH Q10b-T6 被测：机台示意
#include "AsmSceneRenderer.h"      // 20261014 ZJH Q10b-T5 被测：图像级场景的随动相机
#include "AsmTestSupport.h"        // 虚拟场景、步进夹具
#include "AsmTrunk.h"              // 20261014 ZJH Q10b-T4 trunk::kCalibWalk 等节点名
#include "AsmVars.h"               // AsmVarsData / AsmMark：手放料 Mark
#include "AssemblyDef.h"           // 被测：安装方式读写、校验、换算平台
#include <QDir>
#include <QFile>
#include <QFileInfo>   // 20261014 ZJH Q10b-T5 预置标定文件的目录
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <algorithm>   // 20261014 ZJH Q10b-T4 std::max
#include <cmath>    // std::abs
#include <string>

using namespace quartz::assembly;
namespace qal = quartz::align;
using quartz::test::AsmRigPos;
using quartz::test::AsmStepRig;
using quartz::test::AsmVirtualScene;

namespace {

// 20261014 ZJH 一行拍照位置
AsmPosition mountPos(const QString& strName, const QString& strCamera, AsmRole eRole, int nPoint, AsmMount eMount) {
    AsmPosition p;                                       // 20261014 ZJH 新行
    p.strName = strName;                                 // 20261014 ZJH 位置名
    p.strCamera = strCamera;                             // 20261014 ZJH 相机
    p.eRole = eRole;                                     // 20261014 ZJH 用途
    p.nPoint = nPoint;                                   // 20261014 ZJH 点号
    p.eMount = eMount;                                   // 20261014 ZJH 安装方式
    p.strStation = QStringLiteral("装配1·") + strName;   // 20261014 ZJH 位置工位名
    return p;                                            // 20261014 ZJH 交回
}

// 20261014 ZJH 两点：相机1 管点 1 的目标与对象、相机2 管点 2 的；安装方式按相机给
AssemblyDef mountDef(AsmMount eCam1, AsmMount eCam2) {
    AssemblyDef d;                                                          // 20261014 ZJH 缺省其余字段（XYθ、D 直驱）
    d.lstProducts = {QStringLiteral("品种1"), QStringLiteral("品种2")};    // 20261014 ZJH 两个品种
    d.vecPositions = {mountPos(QStringLiteral("位置1"), QStringLiteral("相机1"), AsmRole::Target, 1, eCam1),
                      mountPos(QStringLiteral("位置2"), QStringLiteral("相机2"), AsmRole::Target, 2, eCam2),
                      mountPos(QStringLiteral("位置3"), QStringLiteral("相机1"), AsmRole::Object, 1, eCam1),
                      mountPos(QStringLiteral("位置4"), QStringLiteral("相机2"), AsmRole::Object, 2, eCam2)};
    return d;                                                               // 20261014 ZJH 交回
}

// 20261014 ZJH 校验并取错误文字（合法时返回空串）
QString whyOf(const AssemblyDef& d) {
    QString strErr;                                   // 20261014 ZJH 错误文字
    return d.validate(&strErr) ? QString() : strErr;  // 20261014 ZJH 合法 → 空串
}

// 20261014 ZJH 读 / 写一个 JSON 文件（标定文件对照）
QJsonObject readJson(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(f.readAll()).object();
}
void writeJson(const QString& strPath, const QJsonObject& o) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(o).toJson());
}

// 20261014 ZJH 拾取场景：一个对位点（相机 1）+ 料盘相机 2 对着 (100, 50)（场景点只用来绑端口，料 Mark 由用例手放）
void partScene(AsmVirtualScene& s) {
    s.setupPoints(1, 0.3, -0.2, 0.8);
    quartz::test::AsmSimCamera cam;   // 20261014 ZJH 料盘相机：0.02 mm / px，装歪 0.5°
    cam.vCenterWorld = qal::Vec2{100.0, 50.0};
    cam.dScale = 0.02;
    cam.dRotDeg = 0.5;
    s.vecCam.push_back(cam);
}

// 20261014 ZJH 位置表：点 1 的目标 / 对象（相机 1）+ 一个料（料盘相机 2）
QVector<AsmRigPos> partLayout() {
    AsmRigPos t;
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("相机1");
    t.nCam = 1;
    t.eRole = AsmRole::Target;
    AsmRigPos o = t;
    o.strName = QStringLiteral("对象1");
    o.eRole = AsmRole::Object;
    o.bTargetMark = false;
    AsmRigPos p;
    p.strName = QStringLiteral("料1");
    p.strCamera = QStringLiteral("料盘");
    p.nCam = 2;
    p.eRole = AsmRole::Part;
    p.nPoint = 1;
    return QVector<AsmRigPos>{t, o, p};
}

}   // namespace

TEST_CASE("Q10b-T3 assembly def: follow / followRot round-trip through JSON and pass validate when one camera keeps one mount and D is directly driven") {
    for (const AsmMount eMount : {AsmMount::Fixed, AsmMount::Follow, AsmMount::FollowRot}) {
        INFO("mount " << static_cast<int>(eMount));
        const AssemblyDef d = mountDef(eMount, AsmMount::Fixed);
        CHECK(whyOf(d).isEmpty());
        const QJsonObject o = d.toJson();
        const QJsonObject oRow = o.value(QStringLiteral("positions")).toArray().at(0).toObject();
        CHECK(oRow.value(QStringLiteral("mount")).toString() == asmMountKey(eMount));
        AssemblyDef back;
        QString strErr;
        REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
        CHECK(back.vecPositions.at(0).eMount == eMount);
        CHECK(back.vecPositions.at(2).eMount == eMount);
        CHECK(back.vecPositions.at(1).eMount == AsmMount::Fixed);
        CHECK(asmCameraMount(back, QStringLiteral("相机1")) == eMount);
        CHECK(asmPlatformFor(back, back.vecPositions.at(0)).eCam == asmCamTypeOf(eMount));
        CHECK(asmPlatformFor(back, back.vecPositions.at(0)).sign.nY == back.platform.sign.nY);   // 20261014 ZJH 其余照工位平台
    }
    CHECK(asmMountKey(AsmMount::Follow) == QStringLiteral("follow"));
    CHECK(asmMountKey(AsmMount::FollowRot) == QStringLiteral("followRot"));
    CHECK(asmCamTypeOf(AsmMount::Fixed) == qal::CamPlatformType::SepFix);
    CHECK(asmCamTypeOf(AsmMount::Follow) == qal::CamPlatformType::ShareXY);
    CHECK(asmCamTypeOf(AsmMount::FollowRot) == qal::CamPlatformType::ShareXYD);
    CHECK(asmCameraMount(mountDef(AsmMount::Follow, AsmMount::Fixed), QStringLiteral("没有这台")) == AsmMount::Fixed);
    CHECK(mountText(AsmMount::FollowRot) == QStringLiteral("眼在手上"));
}

TEST_CASE("Q10b-T3 validate: one camera with two mounts is refused naming the camera and both positions; follow on a line-driven D is refused naming the position; an unknown spelling names all three") {
    AssemblyDef d = mountDef(AsmMount::FollowRot, AsmMount::Fixed);
    d.vecPositions[2].eMount = AsmMount::Follow;   // 20261014 ZJH 相机1：位置1 眼在手上、位置3 随动
    const QString strWhy = whyOf(d);
    CHECK(strWhy.contains(QStringLiteral("相机1")));
    CHECK(strWhy.contains(QStringLiteral("位置1")));
    CHECK(strWhy.contains(QStringLiteral("位置3")));
    CHECK(strWhy.contains(QStringLiteral("眼在手上")));
    d.vecPositions[2].eMount = AsmMount::Fixed;   // 20261014 ZJH 随动混固定也拒
    CHECK(whyOf(d).contains(QStringLiteral("位置3")));
    for (const AsmMount eMount : {AsmMount::Follow, AsmMount::FollowRot}) {
        INFO("mount " << static_cast<int>(eMount));
        AssemblyDef dl = mountDef(AsmMount::Fixed, eMount);
        dl.platform.eDDrive = qal::DDriveType::Line;   // 20261014 ZJH 直线驱动的 D
        const QString strLine = whyOf(dl);
        CHECK(strLine.contains(QStringLiteral("位置2")));
        CHECK(strLine.contains(QStringLiteral("直接驱动")));
        dl.platform.eDDrive = qal::DDriveType::Direct;
        CHECK(whyOf(dl).isEmpty());
    }
    AssemblyDef dFixed = mountDef(AsmMount::Fixed, AsmMount::Fixed);   // 20261014 ZJH 全固定：直线驱动照收（只拦随动）
    dFixed.platform.eDDrive = qal::DDriveType::Line;
    CHECK(whyOf(dFixed).isEmpty());
    QJsonObject o = mountDef(AsmMount::Fixed, AsmMount::Fixed).toJson();   // 20261014 ZJH 写法认不得
    QJsonArray arr = o.value(QStringLiteral("positions")).toArray();
    QJsonObject oRow = arr.at(0).toObject();
    oRow.insert(QStringLiteral("mount"), QStringLiteral("eyeInHand"));
    arr.replace(0, oRow);
    o.insert(QStringLiteral("positions"), arr);
    AssemblyDef bad;
    QString strErr;
    CHECK_FALSE(AssemblyDef::fromJson(o, &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("eyeInHand")));
    CHECK(strErr.contains(QStringLiteral("followRot")));
}

TEST_CASE("Q10b-T3 calib store: mount is written only for follow cameras and read back; a record under another mount reads as uncalibrated (fixed by default); an unknown mount makes the file bad") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    AsmVirtualScene sc;
    sc.setupPoints(1, 0.1, -0.1, 0.2);
    const qal::CalibInfo info = sc.trueCalib(1, qal::Axis3{});
    {
        AsmCalibStore store(strFile);
        QString strWarn, strErr;
        REQUIRE(store.load(&strWarn));
        AsmCalibExtra exRot;
        exRot.eMount = AsmMount::FollowRot;
        AsmCalibExtra exXy;
        exXy.eMount = AsmMount::Follow;
        store.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, info, exRot);
        store.setCalibFor(QStringLiteral("相机2"), AsmRole::Object, info, exXy);
        store.setCalibFor(QStringLiteral("相机3"), AsmRole::Object, info);   // 20261014 ZJH 固定
        REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    }
    const QJsonObject oFile = readJson(strFile);
    const QJsonObject oCalibs = oFile.value(QStringLiteral("calibs")).toObject();
    CHECK(oCalibs.value(QStringLiteral("相机1/object")).toObject().value(QStringLiteral("mount")).toString() == QStringLiteral("followRot"));
    CHECK(oCalibs.value(QStringLiteral("相机2/object")).toObject().value(QStringLiteral("mount")).toString() == QStringLiteral("follow"));
    CHECK_FALSE(oCalibs.value(QStringLiteral("相机3/object")).toObject().contains(QStringLiteral("mount")));
    {
        AsmCalibStore again(strFile);
        QString strWarn;
        REQUIRE(again.load(&strWarn));
        CHECK(strWarn.isEmpty());
        qal::CalibInfo got;
        CHECK(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got, AsmMount::FollowRot));
        CHECK(got.bValid);
        CHECK_FALSE(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));   // 20261014 ZJH 缺省固定：对不上
        CHECK_FALSE(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got, AsmMount::Follow));
        CHECK(again.calibFor(QStringLiteral("相机2"), AsmRole::Object, &got, AsmMount::Follow));
        CHECK_FALSE(again.calibFor(QStringLiteral("相机2"), AsmRole::Object, &got, AsmMount::FollowRot));
        CHECK(again.calibFor(QStringLiteral("相机3"), AsmRole::Object, &got));
        CHECK_FALSE(again.calibFor(QStringLiteral("相机3"), AsmRole::Object, &got, AsmMount::Follow));
        AsmCalibExtra ex;
        REQUIRE(again.extraFor(QStringLiteral("相机1"), AsmRole::Object, &ex));
        CHECK(ex.eMount == AsmMount::FollowRot);
    }
    // 20261014 ZJH 坏写法：不认得的字、数字、空串 → 整份按坏（读成固定会拿随动的标定按固定换算）
    const QJsonValue arrBad[] = {QJsonValue(QStringLiteral("eyeInHand")), QJsonValue(2), QJsonValue(QString())};
    for (const QJsonValue& vBad : arrBad) {
        INFO(QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("v"), vBad}}).toJson(QJsonDocument::Compact)).toStdString());
        QJsonObject oBadCalibs = oCalibs;
        QJsonObject oEntry = oBadCalibs.value(QStringLiteral("相机1/object")).toObject();
        oEntry.insert(QStringLiteral("mount"), vBad);
        oBadCalibs.insert(QStringLiteral("相机1/object"), oEntry);
        QJsonObject oBadFile = oFile;
        oBadFile.insert(QStringLiteral("calibs"), oBadCalibs);
        QDir().mkpath(dir.path() + QStringLiteral("/bad"));
        const QString strBad = dir.path() + QStringLiteral("/bad/calib.json");
        writeJson(strBad, oBadFile);
        AsmCalibStore bad(strBad);
        QString strWarn;
        REQUIRE(bad.load(&strWarn));
        CHECK_FALSE(strWarn.isEmpty());
        CHECK(bad.keys().isEmpty());
        QFile::remove(strBad);
        QFile::remove(strBad + QStringLiteral(".bad"));
    }
}

TEST_CASE("Q10b-T3 pixel to world: each point converts with its own camera mount (target and object differ); the target axis correction is the same for every mount") {
    AsmVirtualScene sc;
    sc.setupPoints(1, 0.1, -0.2, 0.3);
    AsmComputeIn in;
    in.plat.sign = qal::AxisSign{1, -1, -1};   // 20261014 ZJH 轴向带负号：转角与平移都要乘它
    AsmPointIn t;
    t.nPoint = 1;
    t.bValid = true;
    t.img.vPos = qal::Vec2{1100.0, 950.0};
    t.img.dAngle = 2.0;
    t.axis = qal::Axis3{1.0, -0.5, 3.0};
    t.calib = sc.trueCalib(1, qal::Axis3{0.2, 0.1, 0.5});
    t.strPosition = QStringLiteral("目标1");
    AsmPointIn o = t;
    o.img.vPos = qal::Vec2{1300.0, 1010.0};
    o.axis = qal::Axis3{0.3, 0.2, 7.0};
    o.strPosition = QStringLiteral("对象1");
    // 20261014 ZJH 单点按某种安装直接换（对照）
    auto convert = [&in](const AsmPointIn& p, qal::CamPlatformType eCam) {
        qal::PlatformParam plat = in.plat;
        plat.eCam = eCam;
        qal::CoordPos pos;
        REQUIRE(qal::imageToPlatform(p.calib, plat, qal::CalibMarkPatternMode::Traditional, p.img, p.axis, &pos) == qal::AlignStatus::Ok);
        return pos;
    };
    const qal::CamPlatformType eFix = qal::CamPlatformType::SepFix;
    const qal::CamPlatformType eXy = qal::CamPlatformType::ShareXY;
    const qal::CamPlatformType eRot = qal::CamPlatformType::ShareXYD;
    // 20261014 ZJH 全固定：目标轴修正量 = 修正后 − 直接换
    in.vecTargets = {t};
    in.vecObjects = {o};
    AsmWorldPoints wFix;
    QString strWhy;
    REQUIRE_MESSAGE(asmPixelToWorld(in, &wFix, &strWhy) == AsmErr::None, strWhy.toStdString());
    const qal::Vec2 vCorr = wFix.vecTar[0].vPos - convert(t, eFix).vPos;
    const qal::CamPlatformType arrPairs[][2] = {{eXy, eRot}, {eRot, eXy}, {eRot, eFix}};
    for (const auto& pr : arrPairs) {
        INFO("target " << static_cast<int>(pr[0]) << " object " << static_cast<int>(pr[1]));
        t.eCam = pr[0];
        o.eCam = pr[1];
        in.vecTargets = {t};
        in.vecObjects = {o};
        AsmWorldPoints w;
        REQUIRE_MESSAGE(asmPixelToWorld(in, &w, &strWhy) == AsmErr::None, strWhy.toStdString());
        const qal::CoordPos refObj = convert(o, pr[1]);
        CHECK(w.vecObj[0].vPos.dX == refObj.vPos.dX);
        CHECK(w.vecObj[0].vPos.dY == refObj.vPos.dY);
        CHECK(w.vecObj[0].dAngle == refObj.dAngle);
        const qal::CoordPos refTar = convert(t, pr[0]);
        CHECK(w.vecTar[0].vPos.dX - refTar.vPos.dX == doctest::Approx(vCorr.dX).epsilon(1e-12));
        CHECK(w.vecTar[0].vPos.dY - refTar.vPos.dY == doctest::Approx(vCorr.dY).epsilon(1e-12));
        CHECK(w.vecTar[0].dAngle == refTar.dAngle);
        // 20261014 ZJH 随动的换算确实与固定不同（否则上面的对照什么也没证）
        CHECK(std::abs(refTar.vPos.dX - convert(t, eFix).vPos.dX) > 1e-3);
    }
}

TEST_CASE("Q10b-T3 compute input takes the position's mount: an eye-in-hand camera gets ShareXYD and only its eye-in-hand record (the rig's fixed record reads as none)") {
    AsmStepRig rig(1);
    AssemblyDef d = rig.pRt->def();
    for (AsmPosition& p : d.vecPositions) p.eMount = AsmMount::FollowRot;   // 20261014 ZJH 相机1 的目标与对象都眼在手上
    REQUIRE(whyOf(d).isEmpty());
    rig.pRt->setDef(d);
    AsmComputeIn in;
    QString strWhy;
    REQUIRE(computeInputOf(*rig.pRt, rig.pRt->vars().snapshot(), &in, &strWhy) == AsmErr::None);
    REQUIRE(in.vecObjects.size() == 1);
    REQUIRE(in.vecTargets.size() == 1);
    CHECK(in.vecObjects[0].eCam == qal::CamPlatformType::ShareXYD);
    CHECK(in.vecTargets[0].eCam == qal::CamPlatformType::ShareXYD);
    CHECK_FALSE(in.vecObjects[0].calib.bValid);   // 20261014 ZJH 夹具补的是固定标定：对不上 = 没标
    CHECK_FALSE(in.vecTargets[0].calib.bValid);
    qal::CalibInfo c = rig.scene.trueCalib(1, qal::Axis3{});
    c.vBenchPlatform.dX += 0.25;   // 20261014 ZJH 与固定那份分得开
    AsmCalibExtra ex;
    ex.eMount = AsmMount::FollowRot;
    rig.pRt->calib().setCalibFor(QStringLiteral("相机1"), AsmRole::Object, c, ex);
    rig.pRt->calib().setCalibFor(QStringLiteral("相机1"), AsmRole::Target, c, ex);
    REQUIRE(computeInputOf(*rig.pRt, rig.pRt->vars().snapshot(), &in, &strWhy) == AsmErr::None);
    CHECK(in.vecObjects[0].calib.bValid);
    CHECK(in.vecTargets[0].calib.bValid);
    CHECK(in.vecObjects[0].calib.vBenchPlatform.dX == c.vBenchPlatform.dX);
}

// 20261014 ZJH Q10b 评审 B-I5：只拍料的随 XY 相机不合法了（没有对象位置标不了 D±）——改成眼在手上的料盘相机（机械手法兰相机拍料）
TEST_CASE("Q10b-T3 part frame on an eye-in-hand part camera: converted as ShareXYD (camera turn applied) then made absolute with s*a; the rig's fixed record is no calibration") {
    AsmStepRig rig(partScene, partLayout(), true, qal::StageParam{}, [](AssemblyDef& d) {
        d.sections.bPick = true;   // 20261014 ZJH 开拾取段
        for (AsmPosition& p : d.vecPositions) {
            if (p.strCamera == QStringLiteral("料盘")) p.eMount = AsmMount::FollowRot;   // 20261014 ZJH 料盘相机眼在手上
        }
    });
    REQUIRE(whyOf(rig.def).isEmpty());
    AsmMark m;   // 20261014 ZJH 料 Mark：拍照时轴位离标定基准远（固定与随动差出这一段平移）
    m.bValid = true;
    m.dX = 1300.0;
    m.dY = 900.0;
    m.dAngle = 12.0;
    m.axis = qal::Axis3{4.0, -3.0, 6.0};
    rig.pRt->vars().update([m](AsmVarsData& v) { v.mapParts.insert(1, m); });
    AsmPickFrame f;
    QVector<qal::CoordPos> vecAbs;
    QString strWhy;
    CHECK(asmPartFrameOf(*rig.pRt, rig.def, rig.pRt->vars().snapshot(), &f, &vecAbs, nullptr, &strWhy) == AsmErr::NoCalib);
    CHECK(strWhy.contains(QStringLiteral("料1")));
    const qal::CalibInfo c = rig.scene.trueCalib(2, qal::Axis3{1.0, 2.0, 0.0});
    AsmCalibExtra ex;
    ex.eMount = AsmMount::FollowRot;
    rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, c, ex);
    REQUIRE_MESSAGE(asmPartFrameOf(*rig.pRt, rig.def, rig.pRt->vars().snapshot(), &f, &vecAbs, nullptr, &strWhy) == AsmErr::None, strWhy.toStdString());
    qal::PlatformParam plat = rig.def.platform;
    plat.eCam = qal::CamPlatformType::ShareXYD;
    qal::CoordPos img;
    img.vPos = qal::Vec2{m.dX, m.dY};
    img.dAngle = m.dAngle;
    qal::CoordPos ref;
    REQUIRE(qal::imageToPlatform(c, plat, qal::CalibMarkPatternMode::Traditional, img, m.axis, &ref) == qal::AlignStatus::Ok);
    const qal::CoordPos abs = asmPartAbs(ref, m.axis, plat.sign);
    REQUIRE(vecAbs.size() == 1);
    CHECK(vecAbs[0].vPos.dX == abs.vPos.dX);
    CHECK(vecAbs[0].vPos.dY == abs.vPos.dY);
    CHECK(f.dDeg == doctest::Approx(abs.dAngle));
}

TEST_CASE("Q10b-T3 fingerprints read the eye-in-hand records under the position's mount: new numbers with the same time stamp change both the calib and the part fingerprint") {
    AsmStepRig rig(partScene, partLayout(), true, qal::StageParam{}, [](AssemblyDef& d) {
        d.sections.bPick = true;                                                 // 20261014 ZJH 开拾取段
        for (AsmPosition& p : d.vecPositions) p.eMount = AsmMount::FollowRot;   // 20261014 ZJH 全部眼在手上
    });
    REQUIRE(whyOf(rig.def).isEmpty());
    // 20261014 ZJH 写一组眼在手上的标定：时刻固定，只改 B（指纹只能靠读到的数值变）
    auto put = [&rig](double dShift) {
        AsmCalibExtra ex;
        ex.eMount = AsmMount::FollowRot;
        ex.nTsMs = 1000;
        qal::CalibInfo c1 = rig.scene.trueCalib(1, qal::Axis3{});
        c1.vBenchPlatform.dX += dShift;
        qal::CalibInfo c2 = rig.scene.trueCalib(2, qal::Axis3{});
        c2.vBenchPlatform.dX += dShift;
        rig.pRt->calib().setCalibFor(QStringLiteral("相机1"), AsmRole::Object, c1, ex);
        rig.pRt->calib().setCalibFor(QStringLiteral("相机1"), AsmRole::Target, c1, ex);
        rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, c2, ex);
    };
    put(0.0);
    const QString strCalib = rig.pRt->calibFingerprint();
    const QString strPart = rig.pRt->partFingerprint();
    REQUIRE_FALSE(strCalib.isEmpty());
    REQUIRE_FALSE(strPart.isEmpty());
    put(0.5);
    CHECK(rig.pRt->calibFingerprint() != strCalib);
    CHECK(rig.pRt->partFingerprint() != strPart);
}

// ============================================================================
// 20261014 ZJH Q10b-T4 随动相机的标定流程（设计 §2、裁定 Q10b-R3–R6）
// ============================================================================

namespace {

// 20261014 ZJH 只给 asmCalibTargets 看的位置表（不过 validate：点号不配对也行）
AssemblyDef sourceDef(const QVector<AsmPosition>& vec) {
    AssemblyDef d;
    d.vecPositions = vec;
    return d;
}

// 20261014 ZJH 两份标定的 H 逐元素差的最大值
double hDiffOf(const qal::CalibInfo& a, const qal::CalibInfo& b) {
    double d = 0.0;   // 20261014 ZJH 最大差
    for (std::size_t i = 0; i < 9; ++i) d = std::max(d, std::fabs(a.h.arrH[i] - b.h.arrH[i]));
    return d;
}

// 20261014 ZJH Q10b 评审 A-M4：真值在像点 vM 处的平台坐标（解出的基准像点不一定是图心——比 B 要按同一个像点比）
qal::Vec2 truthBenchAt(const qal::CalibInfo& truth, const qal::Vec2& vM) {
    const qal::Vec2 vD = vM - truth.vBenchImage;   // 20261014 ZJH 像点差（像素）
    return qal::Vec2{truth.vBenchPlatform.dX + truth.h.arrH[0] * vD.dX + truth.h.arrH[1] * vD.dY,
                     truth.vBenchPlatform.dY + truth.h.arrH[3] * vD.dX + truth.h.arrH[4] * vD.dY};
}

// 20261014 ZJH 解出的每台相机评价都 OK（标定求解节点的 evalOk 列表）
bool allEvalOk(const quartz::abi::ResultTable& t) {
    const QVariantList lst = t.scalar(QStringLiteral("标定求解.evalOk"));
    if (lst.isEmpty()) return false;
    for (const QVariant& v : lst) {
        if (!v.toBool()) return false;
    }
    return true;
}

// 20261014 ZJH 世界点在轴位 a 时被相机 k 看到，按标定 info（相机安装 eCam）换回平台坐标，再加旋转中心回到世界——应当就是它自己
qal::Vec2 roundTrip(AsmVirtualScene& sc, int nCam, int nPoint, bool bTarget, const qal::Axis3& a, const qal::CalibInfo& info, qal::CamPlatformType eCam) {
    qal::CoordPos img;
    double dX = 0.0, dY = 0.0, dDeg = 0.0;
    sc.markPixel(nCam, nPoint, bTarget, a, &dX, &dY, &dDeg);
    img.vPos = qal::Vec2{dX, dY};
    img.dAngle = dDeg;
    qal::PlatformParam plat;
    plat.sign = sc.sign;
    plat.eCam = eCam;
    qal::CoordPos pos;
    REQUIRE(qal::imageToPlatform(info, plat, qal::CalibMarkPatternMode::Traditional, img, a, &pos) == qal::AlignStatus::Ok);
    return pos.vPos + sc.rotCenter(a);
}

// 20261014 ZJH 眼在手上场景：相机 1 装在平台上对着目标（轴位 0 时）、相机 2 固定对着对象
void eyeInHandScene(AsmVirtualScene& s) {
    s.setupPoints(1, 0.3, -0.2, 0.8);
    s.vecCam[0].eMount = AsmMount::FollowRot;
    quartz::test::AsmSimCamera cam2 = s.vecCam[0];
    cam2.eMount = AsmMount::Fixed;
    cam2.vCenterWorld = s.vecObject0[0];
    cam2.dRotDeg = -0.4;
    s.vecCam.push_back(cam2);
}

// 20261014 ZJH 眼在手上场景的位置表：目标1（相机 1，世界里固定）、对象1（相机 2，随平台走）
QVector<AsmRigPos> eyeInHandLayout() {
    AsmRigPos t;
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("相机1");
    t.nCam = 1;
    t.eRole = AsmRole::Target;
    AsmRigPos o;
    o.strName = QStringLiteral("对象1");
    o.strCamera = QStringLiteral("相机2");
    o.nCam = 2;
    o.eRole = AsmRole::Object;
    o.bTargetMark = false;
    return QVector<AsmRigPos>{t, o};
}

}   // namespace

TEST_CASE("Q10b-T4 calibration sources by mount: eye-in-hand takes calib point > smallest target > smallest part; follow-XY adds the smallest object for D+-; fixed keeps calib point > object; missing ones are named") {
    const QString c1 = QStringLiteral("相机1");
    const AsmMount eRot = AsmMount::FollowRot;
    const AsmMount eXy = AsmMount::Follow;
    QVector<AsmCalibTarget> vec;
    QString strWhy;
    // 20261014 ZJH 眼在手上：点号最小的目标（不是对象）
    REQUIRE(asmCalibTargets(sourceDef({mountPos(QStringLiteral("对象1"), c1, AsmRole::Object, 1, eRot), mountPos(QStringLiteral("目标2"), c1, AsmRole::Target, 2, eRot),
                                       mountPos(QStringLiteral("目标1"), c1, AsmRole::Target, 1, eRot)}),
                            &vec, &strWhy) == AsmErr::None);
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].pos.strName == QStringLiteral("目标1"));
    CHECK_FALSE(vec[0].bHasD);
    // 20261014 ZJH 有标定点用标定点
    REQUIRE(asmCalibTargets(sourceDef({mountPos(QStringLiteral("目标1"), c1, AsmRole::Target, 1, eRot), mountPos(QStringLiteral("标定1"), c1, AsmRole::Calib, 0, eRot)}),
                            &vec, &strWhy) == AsmErr::None);
    CHECK(vec[0].pos.strName == QStringLiteral("标定1"));
    // 20261014 ZJH 没有目标：料（不是对象）
    REQUIRE(asmCalibTargets(sourceDef({mountPos(QStringLiteral("对象1"), c1, AsmRole::Object, 1, eRot), mountPos(QStringLiteral("料2"), c1, AsmRole::Part, 2, eRot),
                                       mountPos(QStringLiteral("料1"), c1, AsmRole::Part, 1, eRot)}),
                            &vec, &strWhy) == AsmErr::None);
    CHECK(vec[0].pos.strName == QStringLiteral("料1"));
    // 20261014 ZJH 目标与料都有：目标在先（料只有拾取时才在料盘里）
    REQUIRE(asmCalibTargets(sourceDef({mountPos(QStringLiteral("料1"), c1, AsmRole::Part, 1, eRot), mountPos(QStringLiteral("目标3"), c1, AsmRole::Target, 3, eRot)}),
                            &vec, &strWhy) == AsmErr::None);
    CHECK(vec[0].pos.strName == QStringLiteral("目标3"));
    // 20261014 ZJH 只有对象：标不了，点名相机、说世界里固定
    CHECK(asmCalibTargets(sourceDef({mountPos(QStringLiteral("对象1"), c1, AsmRole::Object, 1, eRot)}), &vec, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(c1));
    CHECK(strWhy.contains(QStringLiteral("世界里固定")));
    // 20261014 ZJH 随 XY：九宫格拍目标，D± 拍点号最小的对象
    REQUIRE(asmCalibTargets(sourceDef({mountPos(QStringLiteral("对象2"), c1, AsmRole::Object, 2, eXy), mountPos(QStringLiteral("目标1"), c1, AsmRole::Target, 1, eXy),
                                       mountPos(QStringLiteral("对象1"), c1, AsmRole::Object, 1, eXy)}),
                            &vec, &strWhy) == AsmErr::None);
    CHECK(vec[0].pos.strName == QStringLiteral("目标1"));
    CHECK(vec[0].bHasD);
    CHECK(vec[0].posD.strName == QStringLiteral("对象1"));
    // 20261014 ZJH 随 XY 没有对象：点名相机、说对象位置
    CHECK(asmCalibTargets(sourceDef({mountPos(QStringLiteral("目标1"), c1, AsmRole::Target, 1, eXy)}), &vec, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(c1));
    CHECK(strWhy.contains(QStringLiteral("对象位置")));
    // 20261014 ZJH 固定照旧：对象（不是目标）
    REQUIRE(asmCalibTargets(sourceDef({mountPos(QStringLiteral("目标1"), c1, AsmRole::Target, 1, AsmMount::Fixed),
                                       mountPos(QStringLiteral("对象1"), c1, AsmRole::Object, 1, AsmMount::Fixed)}),
                            &vec, &strWhy) == AsmErr::None);
    CHECK(vec[0].pos.strName == QStringLiteral("对象1"));
    CHECK_FALSE(vec[0].bHasD);
    // 20261014 ZJH 标定基准位跟着来源走：眼在手上的基准位从对象搬到目标
    AssemblyDef dBase = sourceDef({mountPos(QStringLiteral("对象1"), c1, AsmRole::Object, 1, eRot), mountPos(QStringLiteral("目标1"), c1, AsmRole::Target, 1, eRot)});
    dBase.vecPositions[0].bCalibBase = true;
    dBase.vecPositions[0].axisCalibBase = qal::Axis3{1.0, 2.0, 3.0};
    asmCalibBaseFollowSource(&dBase);
    CHECK_FALSE(dBase.vecPositions[0].bCalibBase);
    CHECK(dBase.vecPositions[1].bCalibBase);
    CHECK(dBase.vecPositions[1].axisCalibBase.dD == 3.0);
}

TEST_CASE("Q10b-T4 eye-in-hand calibration walk (step rig): the walk shoots the world-fixed target, skips refining it, and the saved eye-in-hand record matches the scene truth; marks convert back to the world from other poses") {
    AsmStepRig rig(eyeInHandScene, eyeInHandLayout(), true, qal::StageParam{}, [](AssemblyDef& d) {
        d.vecPositions[0].eMount = AsmMount::FollowRot;   // 20261014 ZJH 相机 1 眼在手上
        // 20261014 ZJH Q10b 评审 A-M4：单独标定基准位 D ≠ 0——B 是标定那一刻朝向下的手眼偏置（R(s_D·Q_d)），零位标照不出
        d.vecPositions[0].bCalibBase = true;
        d.vecPositions[0].axisCalibBase = qal::Axis3{0.4, -0.2, 2.5};
    });
    REQUIRE(whyOf(rig.def).isEmpty());
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}, {QStringLiteral("refineTimes"), 1}});   // 20261014 ZJH 求精一次：只给固定的相机 2 走
    const int nSnaps0 = rig.pPort->snaps();
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    // 20261014 ZJH 共用组（相机 2）12 步 + 求精 3 步，单独基准位那组（眼在手上的相机 1，不求精）12 步
    CHECK(rig.pPort->snaps() - nSnaps0 == 27);
    CHECK(allEvalOk(t));   // 20261014 ZJH Q10b 评审 A-I1：评价表按等效走位算（第 1 行原来反号）
    qal::CalibInfo info;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &info, AsmMount::FollowRot));
    CHECK(info.bValid);
    CHECK_FALSE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &info));   // 20261014 ZJH 按固定取：对不上
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &info, AsmMount::FollowRot));
    const qal::CalibInfo truth = rig.scene.trueCalib(1, info.axisBench);
    CHECK(info.axisBench.dD == doctest::Approx(2.5));   // 20261014 ZJH 标定那一刻 D = 基准位的 2.5°
    CHECK(hDiffOf(info, truth) <= 1e-9);
    const qal::Vec2 vTruthB = truthBenchAt(truth, info.vBenchImage);   // 20261014 ZJH 同一个像点按真值换
    CHECK(info.vBenchPlatform.dX == doctest::Approx(vTruthB.dX).epsilon(1e-9));
    CHECK(info.vBenchPlatform.dY == doctest::Approx(vTruthB.dY).epsilon(1e-9));
    CHECK(info.dImageToPlatformDeg == doctest::Approx(truth.dImageToPlatformDeg).epsilon(1e-9));
    AsmCalibExtra ex;
    REQUIRE(rig.pRt->calib().extraFor(QStringLiteral("相机1"), AsmRole::Target, &ex));
    CHECK(ex.eMount == AsmMount::FollowRot);
    CHECK(ex.strPosition == QStringLiteral("目标1"));
    // 20261014 ZJH 世界里固定的目标从别的位姿看：换回世界还是它（1 µm）
    for (const qal::Axis3& a : {qal::Axis3{1.5, -0.8, 2.0}, qal::Axis3{-0.6, 0.4, -3.5}}) {
        const qal::Vec2 vBack = roundTrip(rig.scene, 1, 1, true, a, info, qal::CamPlatformType::ShareXYD);
        CHECK(std::hypot(vBack.dX - rig.scene.vecTarget[0].dX, vBack.dY - rig.scene.vecTarget[0].dY) < 1e-6);
    }
}

TEST_CASE("Q10b-T4 follow-XY calibration walk (step rig): grid on the world-fixed target, D+- on the carried object plus its bench shot in the same snap, no refine; target and object marks convert back from other poses") {
    AsmStepRig rig2(1);   // 20261014 ZJH 缺省位置表：相机 1 管目标1 / 对象1
    rig2.scene.vecCam[0].eMount = AsmMount::Follow;   // 20261014 ZJH 相机 1 随 XY（夹具补的固定标定对不上，标定后才有）
    AssemblyDef d = rig2.pRt->def();
    for (AsmPosition& p : d.vecPositions) p.eMount = AsmMount::Follow;
    REQUIRE(whyOf(d).isEmpty());
    rig2.pRt->setDef(d);
    rig2.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}, {QStringLiteral("refineTimes"), 1}});
    // 20261014 ZJH Q10b 评审 A-M3：「目标沿用对象」关掉——随动相机标的就是目标那一侧，照样写目标那份
    rig2.setParams(trunk::kCalibSave, {{QStringLiteral("targetFollowsObject"), false}});
    const int nSnaps0 = rig2.pPort->snaps();
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig2.run(AsmAction::Calibrate, &t);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    CHECK(rig2.pPort->snaps() - nSnaps0 == 12);   // 20261014 ZJH 12 步各一拍（D± 起点与第 0 步同一拍；随动不求精）
    CHECK(allEvalOk(t));   // 20261014 ZJH Q10b 评审 A-I1：第 1、5 行用 D± 起点像代 P11（原来拿两个不同的 Mark 比）
    qal::CalibInfo info;
    qal::CalibInfo infoTar;
    CHECK(rig2.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &infoTar, AsmMount::Follow));   // 20261014 ZJH A-M3
    REQUIRE(rig2.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, &info, AsmMount::Follow));
    const qal::CalibInfo truth = rig2.scene.trueCalib(1, info.axisBench);
    CHECK(hDiffOf(info, truth) <= 1e-9);
    CHECK(info.vBenchPlatform.dX == doctest::Approx(truth.vBenchPlatform.dX).epsilon(1e-9));
    CHECK(info.vBenchPlatform.dY == doctest::Approx(truth.vBenchPlatform.dY).epsilon(1e-9));
    AsmCalibExtra ex;
    REQUIRE(rig2.pRt->calib().extraFor(QStringLiteral("相机1"), AsmRole::Object, &ex));
    CHECK(ex.eMount == AsmMount::Follow);
    CHECK(ex.strPosition == QStringLiteral("目标1"));
    for (const qal::Axis3& a : {qal::Axis3{1.5, -0.8, 2.0}, qal::Axis3{-0.6, 0.4, -3.5}}) {
        const qal::Vec2 vTar = roundTrip(rig2.scene, 1, 1, true, a, info, qal::CamPlatformType::ShareXY);
        CHECK(std::hypot(vTar.dX - rig2.scene.vecTarget[0].dX, vTar.dY - rig2.scene.vecTarget[0].dY) < 1e-6);
        const qal::Vec2 vObj = roundTrip(rig2.scene, 1, 1, false, a, info, qal::CamPlatformType::ShareXY);
        const qal::Vec2 vObjTruth = rig2.scene.objectWorld(1, a);
        CHECK(std::hypot(vObj.dX - vObjTruth.dX, vObj.dY - vObjTruth.dY) < 1e-6);
    }
}

TEST_CASE("Q10b-T4 follow-XY solve on a hand-made walk: matches the scene truth; refine data handed in is ignored (no refine for follow cameras); without the D+- bench shot it fails naming the camera") {
    AsmVirtualScene sc;
    sc.setupPoints(1, 0.3, -0.2, 0.8);
    sc.vecCam[0].eMount = AsmMount::Follow;
    qal::PlatformParam plat;
    plat.sign = sc.sign;
    const AsmCalibWalkSettings s;   // 20261014 ZJH 缺省步长 0.2 mm / 0.2 mm / 0.5°
    std::vector<qal::Axis3> vecPlan;
    QString strWhy;
    REQUIRE(asmCalibWalkPlan(qal::Axis3{0.3, -0.1, 1.0}, s, plat, &vecPlan, &strWhy) == AsmErr::None);
    REQUIRE(vecPlan.size() == static_cast<std::size_t>(qal::kCalibMovePointCount));
    // 20261014 ZJH 第 k 步拍到的像：九宫格与回基准拍世界里固定的目标，D± 拍随平台走的对象
    auto shot = [&sc](bool bTarget, const qal::Axis3& a) {
        double dX = 0.0, dY = 0.0, dDeg = 0.0;
        sc.markPixel(1, 1, bTarget, a, &dX, &dY, &dDeg);
        return qal::Vec2{dX, dY};
    };
    AsmCalibCamWalk walk;
    walk.strCamera = QStringLiteral("相机1");
    walk.eMount = AsmMount::Follow;
    walk.axisBase = vecPlan[0];
    for (std::size_t k = 0; k < vecPlan.size(); ++k) {
        const bool bD = k == static_cast<std::size_t>(qal::kCalibFitPointCount) || k == static_cast<std::size_t>(qal::kCalibFitPointCount) + 1;
        walk.vecImg.push_back(shot(!bD, vecPlan[k]));
        walk.vecAxes.push_back(vecPlan[k]);
    }
    walk.bStartD = true;
    walk.vStartImgD = shot(false, vecPlan[0]);
    AsmCalibFitOpt fit;   // 20261014 ZJH 拟合口径给命令：随动照样走读回
    fit.eFit = AsmCalibFit::Command;
    fit.plat = plat;
    AsmCalibCamResult res;
    REQUIRE_MESSAGE(asmSolveCalibCam(walk, s, qal::HomographyDof::ScaleXYRotateXY, 0, &res, &strWhy, -1, fit) == AsmErr::None, strWhy.toStdString());
    const qal::CalibInfo truth = sc.trueCalib(1, res.info.axisBench);
    CHECK(hDiffOf(res.info, truth) <= 1e-9);
    // 20261014 ZJH 基准位不在零位：解出的基准像点 m 是目标的像、不是图心——比「m 这一点按真值换出的平台坐标」= 解出的 B
    const qal::Vec2 vDm = res.info.vBenchImage - truth.vBenchImage;   // 20261014 ZJH 两个基准像点之差（像素）
    const qal::Vec2 vTruthAtM{truth.vBenchPlatform.dX + truth.h.arrH[0] * vDm.dX + truth.h.arrH[1] * vDm.dY,
                              truth.vBenchPlatform.dY + truth.h.arrH[3] * vDm.dX + truth.h.arrH[4] * vDm.dY};
    CHECK(res.info.vBenchPlatform.dX == doctest::Approx(vTruthAtM.dX).epsilon(1e-9));
    CHECK(res.info.vBenchPlatform.dY == doctest::Approx(vTruthAtM.dY).epsilon(1e-9));
    CHECK(res.eFit == AsmCalibFit::Measured);
    CHECK(res.extra.eMount == AsmMount::Follow);
    CHECK(res.bEvalOk);   // 20261014 ZJH Q10b 评审 A-I1
    // 20261014 ZJH 塞一组求精数据：随动不求精，结果逐位不变
    AsmCalibCamWalk walkRef = walk;
    walkRef.vecRefine.push_back({qal::Vec2{1300.0, 1000.0}, qal::Vec2{1100.0, 1000.0}, walk.vecImg[0]});
    walkRef.vecRefineAxes.push_back({vecPlan[0], vecPlan[0], vecPlan[0]});
    AsmCalibCamResult resRef;
    REQUIRE(asmSolveCalibCam(walkRef, s, qal::HomographyDof::ScaleXYRotateXY, 0, &resRef, &strWhy, -1, fit) == AsmErr::None);
    CHECK(resRef.info.vBenchPlatform.dX == res.info.vBenchPlatform.dX);
    CHECK(resRef.info.vBenchPlatform.dY == res.info.vBenchPlatform.dY);
    // 20261014 ZJH 没拍 D± 起点：标定失败、点名相机
    walk.bStartD = false;
    CHECK(asmSolveCalibCam(walk, s, qal::HomographyDof::ScaleXYRotateXY, 0, &res, &strWhy, -1, fit) == AsmErr::CalibFailed);
    CHECK(strWhy.contains(QStringLiteral("相机1")));
    CHECK(strWhy.contains(QStringLiteral("随平台走")));
}

// ============================================================================
// 20261014 ZJH Q10b-T5 仿真与端到端（设计 §4、裁定 Q10b-R8）
// ============================================================================

namespace {

// 20261014 ZJH 机械手平台：基座 (−300, 0)、工作范围 [150, 500]（同 Q9a 用例）
qal::StageParam robotStage() {
    qal::StageParam p;
    p.eKind = qal::StageKind::Robot;
    p.robot.vBase = qal::Vec2{-300.0, 0.0};
    p.robot.dRMin = 150.0;
    p.robot.dRMax = 500.0;
    return p;
}

// 20261014 ZJH 跑一遍标定、再跑全流程：收敛、复检过、场景里的真实残差 < 0.005 mm / 0.005°
void calibrateThenFull(AsmStepRig& rig) {
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    quartz::abi::ResultTable tc;
    const quartz::vision::RunReport repC = rig.run(AsmAction::Calibrate, &tc);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(repC, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        REQUIRE(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Full, &t);
    INFO("闭环：", t.scalar(QStringLiteral("闭环对位.err")).value(0).toInt());
    CHECK(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(t.scalar(QStringLiteral("复检.ok")).value(0).toBool());
    double dMm = 0.0, dDeg = 0.0;
    rig.scene.residual(rig.virtualPose(), &dMm, &dDeg);
    MESSAGE("真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

}   // namespace

TEST_CASE("Q10b-T5 eye-in-hand end to end (step rig, XYtheta and robot): calibrate on the world-fixed target, shoot the target from the moving camera, shoot the object with a fixed camera, closed loop converges on the scene truth") {
    for (const bool bRobot : {false, true}) {
        INFO("robot ", bRobot);
        AsmStepRig rig(eyeInHandScene, eyeInHandLayout(), true, bRobot ? robotStage() : qal::StageParam{},
                       [](AssemblyDef& d) {
                           d.vecPositions[0].eMount = AsmMount::FollowRot;   // 20261014 ZJH 相机 1 眼在手上
                           d.motion.eKind = AsmMotionKind::Sim;              // 20261014 ZJH 定义里写上运动输出（夹具另接仿真平台；机械手平台校验要它）
                       });
        REQUIRE_MESSAGE(whyOf(rig.def).isEmpty(), whyOf(rig.def).toStdString());
        calibrateThenFull(rig);
    }
}

TEST_CASE("Q10b-T5 follow-XY end to end (step rig): one camera on the XY carriage shoots the world-fixed target and the carried object; calibrate then closed loop converges on the scene truth") {
    AsmStepRig rig(1);
    rig.scene.vecCam[0].eMount = AsmMount::Follow;
    AssemblyDef d = rig.pRt->def();
    for (AsmPosition& p : d.vecPositions) p.eMount = AsmMount::Follow;
    REQUIRE(whyOf(d).isEmpty());
    rig.pRt->setDef(d);
    calibrateThenFull(rig);
}

TEST_CASE("Q10b-T5 scene renderer follow cameras: a world point seen from any pose converts back through the renderer's true calibration (fixed / follow-XY / eye-in-hand); setCameraMount names unknown cameras") {
    const QJsonObject scene{{QStringLiteral("cameras"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("相机1")}, {QStringLiteral("folder"), QStringLiteral("scene/相机1")},
                                                                              {QStringLiteral("width"), 640}, {QStringLiteral("height"), 480}, {QStringLiteral("scale"), 0.02},
                                                                              {QStringLiteral("rotDeg"), 0.7}, {QStringLiteral("centerX"), -30.0}, {QStringLiteral("centerY"), -20.0}}}},
                            {QStringLiteral("points"), QJsonArray{QJsonObject{{QStringLiteral("point"), 1}, {QStringLiteral("camera"), QStringLiteral("相机1")},
                                                                             {QStringLiteral("x"), -30.0}, {QStringLiteral("y"), -20.0}}}},
                            {QStringLiteral("rotCenter"), QJsonObject{{QStringLiteral("x"), 2.0}, {QStringLiteral("y"), -1.0}}}};
    const qal::AxisSign sign{1, -1, -1};
    AsmSceneRenderer r;
    QString strErr;
    REQUIRE_MESSAGE(AsmSceneRenderer::fromJson(scene, QStringLiteral("C:/recipes"), sign, &r, &strErr), strErr.toStdString());
    CHECK_FALSE(r.setCameraMount(QStringLiteral("没有这台"), AsmMount::Follow));
    const qal::Vec2 vW{-29.6, -20.3};   // 20261014 ZJH 世界里固定的一点（目标附近）
    const qal::Axis3 q{0.4, -0.2, 1.5};  // 20261014 ZJH 标定轴位
    const qal::CamPlatformType arrCam[] = {qal::CamPlatformType::SepFix, qal::CamPlatformType::ShareXY, qal::CamPlatformType::ShareXYD};
    const AsmMount arrMount[] = {AsmMount::Fixed, AsmMount::Follow, AsmMount::FollowRot};
    for (int k = 0; k < 3; ++k) {
        INFO("mount ", k);
        REQUIRE(r.setCameraMount(QStringLiteral("相机1"), arrMount[k]));
        const AsmSceneCamera& cam = r.cameras().at(0);
        CHECK(cam.eMount == arrMount[k]);
        qal::CalibInfo info;
        REQUIRE(r.trueCalib(QStringLiteral("相机1"), q, &info));
        qal::PlatformParam plat;
        plat.sign = sign;
        plat.eCam = arrCam[k];
        for (const qal::Axis3& a : {qal::Axis3{1.2, 0.7, -2.0}, qal::Axis3{-0.5, 1.1, 4.0}}) {
            qal::CoordPos img;
            img.vPos = r.worldToPixelAt(cam, vW, a);
            img.dAngle = 10.0 - cam.dRotDeg - r.camTurnDeg(cam, a);   // 20261014 ZJH 世界角 10° 在图里的角
            qal::CoordPos pos;
            REQUIRE(qal::imageToPlatform(info, plat, qal::CalibMarkPatternMode::Traditional, img, a, &pos) == qal::AlignStatus::Ok);
            const qal::Vec2 vRc = qal::Vec2{2.0 + sign.nX * a.dX, -1.0 + sign.nY * a.dY};   // 20261014 ZJH 此刻的旋转中心
            CHECK(pos.vPos.dX + vRc.dX == doctest::Approx(vW.dX).epsilon(1e-9));
            CHECK(pos.vPos.dY + vRc.dY == doctest::Approx(vW.dY).epsilon(1e-9));
            CHECK(pos.dAngle == doctest::Approx(10.0).epsilon(1e-9));
        }
    }
    // 20261014 ZJH 随动相机的像随轴位变：同一世界点在两个轴位的像不同（固定相机相同）
    REQUIRE(r.setCameraMount(QStringLiteral("相机1"), AsmMount::Follow));
    const AsmSceneCamera& camF = r.cameras().at(0);
    CHECK(std::abs(r.worldToPixelAt(camF, vW, qal::Axis3{1.0, 0.0, 0.0}).dX - r.worldToPixelAt(camF, vW, qal::Axis3{}).dX) > 10.0);
}

TEST_CASE("Q10b-T5 image-level full flow through the assembler: camera 1 follow-XY, camera 2 eye-in-hand; auto calibration writes records under each mount and the closed loop converges on the scene truth") {
    quartz::test::AsmImageRig rig(2);
    AssemblyDef d;
    QString strErr;
    REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &d, &strErr));
    for (AsmPosition& p : d.vecPositions) p.eMount = p.strCamera == QStringLiteral("相机1") ? AsmMount::Follow : AsmMount::FollowRot;
    REQUIRE(whyOf(d).isEmpty());
    storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
    // 20261014 ZJH 相机1 先有一份固定安装时的标定（安装改成随动之前留下的）：开机自动标定按安装方式取，对不上当没有、按真几何重写
    {
        const QString strPre = rig.strRoot + QStringLiteral("/assembly/装配1/calib.json");
        QDir().mkpath(QFileInfo(strPre).absolutePath());
        AsmCalibStore pre(strPre);
        pre.load(nullptr);
        qal::CalibInfo infoOld;
        infoOld.h.arrH = {0.021, 0.0, 0.0, 0.0, 0.021, 0.0, 0.0, 0.0, 1.0};
        infoOld.vBenchImage = qal::Vec2{320.0, 240.0};
        infoOld.vBenchPlatform = qal::Vec2{1.5, -2.5};
        infoOld.bValid = true;
        pre.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, infoOld);
        REQUIRE(pre.save(&strErr));
    }
    rig.start();
    AsmCalibStore st(rig.strRoot + QStringLiteral("/assembly/装配1/calib.json"));   // 20261014 ZJH 组合根自动标定写的那份
    REQUIRE(st.load(nullptr));
    qal::CalibInfo info;
    CHECK(st.calibFor(QStringLiteral("相机1"), AsmRole::Object, &info, AsmMount::Follow));
    CHECK(st.calibFor(QStringLiteral("相机2"), AsmRole::Object, &info, AsmMount::FollowRot));
    CHECK_FALSE(st.calibFor(QStringLiteral("相机2"), AsmRole::Object, &info));   // 20261014 ZJH 按固定取：对不上
    const auto pStage = rig.pAsm->simStage(QStringLiteral("装配1"));
    const auto pScene = rig.pAsm->scene(QStringLiteral("装配1"));
    REQUIRE(pStage != nullptr);
    REQUIRE(pScene != nullptr);
    // 20261014 ZJH 先把平台挪开（到位后场景重画）：目标在非零位拍——随动相机此刻看到的目标框跟着相机位置变
    bool bTimeout = false;
    QString strMove;
    REQUIRE_MESSAGE(pStage->moveAbsolute(qal::Axis3{0.5, -0.4, 0.3}, 3000, nullptr, &bTimeout, &strMove), strMove.toStdString());
    const AsmCompletion c = rig.fire(AsmAction::Full);
    INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
    CHECK(c.bOk);
    double dDeg = 0.0;
    const double dMm = pScene->residualMm(pStage->axis(), &dDeg);
    MESSAGE("loops=", c.nLoops, " 真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

// ============================================================================
// 20261014 ZJH Q10b-T6 机台示意（设计 §5、裁定 Q10b-R9）
// ============================================================================

TEST_CASE("Q10b-T6 machine schematic: an eye-in-hand target mark lands on its world place from the capture pose; the follow camera's field of view is drawn at the last capture pose; never-shot follow cameras are noted") {
    AsmVirtualScene sc;
    eyeInHandScene(sc);   // 20261014 ZJH 相机 1 眼在手上对着目标、相机 2 固定对着对象
    AssemblyDef def;
    def.vecPositions = {mountPos(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1, AsmMount::FollowRot),
                        mountPos(QStringLiteral("对象1"), QStringLiteral("相机2"), AsmRole::Object, 1, AsmMount::Fixed)};
    def.platform.sign = sc.sign;
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    AsmCalibExtra exRot;
    exRot.eMount = AsmMount::FollowRot;
    exRot.nImageW = sc.vecCam[0].nWidth;
    exRot.nImageH = sc.vecCam[0].nHeight;
    store.setCalibFor(QStringLiteral("相机1"), AsmRole::Target, sc.trueCalib(1, qal::Axis3{0.2, -0.3, 1.0}), exRot);
    store.setCalibFor(QStringLiteral("相机2"), AsmRole::Object, sc.trueCalib(2, qal::Axis3{}));
    // 20261014 ZJH 还没拍过：视野按零位画、说明里点名相机1（20261014 ZJH 评审 B-I8：给一份空的引擎变量也要说——组合根总会给）
    const AsmVarsData vEmpty;
    AsmMachineInput in0;
    in0.pDef = &def;
    in0.pCalib = &store;
    in0.pVars = &vEmpty;
    const AsmMachineScene s0 = asmMachineScene(in0);
    CHECK(s0.lstNotes.join(QStringLiteral("\n")).contains(QStringLiteral("还没拍过")));
    CHECK(s0.lstNotes.join(QStringLiteral("\n")).contains(QStringLiteral("相机1")));
    // 20261014 ZJH 在轴位 a 拍到目标：Mark 落在世界目标处（机台系 = 世界 − 零位旋转中心）；视野基准点 = 相机此刻的视野中心
    const qal::Axis3 a{1.4, -0.9, 3.0};
    AsmVarsData v;
    AsmMark m;
    m.bValid = true;
    sc.markPixel(1, 1, true, a, &m.dX, &m.dY, &m.dAngle);
    m.axis = a;
    m.nTsMs = 1000;
    v.mapTargets.insert(1, m);
    // 20261014 ZJH Q10b 评审 A-M1 / B-I7：工位最后一拍在别处（机械手去上看相机那边拍对象）——相机1 的视野仍按它自己那一拍画
    v.axisCurrent = qal::Axis3{-7.0, 5.0, -4.0};
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    in.pVars = &v;
    const AsmMachineScene s = asmMachineScene(in);
    const AsmMachineMark* pMk = nullptr;
    for (const AsmMachineMark& mk : s.vecMarks) {
        if (mk.eRole == AsmRole::Target && mk.nPoint == 1) pMk = &mk;
    }
    REQUIRE(pMk != nullptr);
    CHECK(pMk->vPos.dX == doctest::Approx(sc.vecTarget[0].dX - sc.vRc0.dX).epsilon(1e-9));
    CHECK(pMk->vPos.dY == doctest::Approx(sc.vecTarget[0].dY - sc.vRc0.dY).epsilon(1e-9));
    CHECK(pMk->dDeg == doctest::Approx(sc.vecTargetDeg[0]).epsilon(1e-9));
    const AsmMachineFov* pFov = nullptr;
    for (const AsmMachineFov& f : s.vecFov) {
        if (f.strCamera == QStringLiteral("相机1")) pFov = &f;
    }
    REQUIRE(pFov != nullptr);
    const qal::Vec2 vCam = sc.camCenterAt(1, a) - sc.vRc0;   // 20261014 ZJH 相机此刻的视野中心（机台系）
    CHECK(pFov->vBench.dX == doctest::Approx(vCam.dX).epsilon(1e-9));
    CHECK(pFov->vBench.dY == doctest::Approx(vCam.dY).epsilon(1e-9));
    CHECK(pFov->bHasSize);
    CHECK_FALSE(s.lstNotes.join(QStringLiteral("\n")).contains(QStringLiteral("还没拍过")));
    // 20261014 ZJH 固定相机2 的视野照旧（与轴位无关）
    const AsmMachineFov* pFov2 = nullptr;
    for (const AsmMachineFov& f : s.vecFov) {
        if (f.strCamera == QStringLiteral("相机2")) pFov2 = &f;
    }
    REQUIRE(pFov2 != nullptr);
    CHECK(pFov2->vBench.dX == doctest::Approx(sc.vecCam[1].vCenterWorld.dX - sc.vRc0.dX).epsilon(1e-9));
}

// ============================================================================
// 20261014 ZJH Q10b 整分支评审修正（A 线 / B 线）
// ============================================================================

TEST_CASE("Q10b review A-I3 / B-I5 validate: follow (XY only) is refused on UVW / thetaXY / robot stages and needs an object position on that camera; eye-in-hand is fine on any stage") {
    // 20261014 ZJH 平台构型：非 XYθ 上「随动」拒、「眼在手上」照收
    const qal::StageKind arrKind[] = {qal::StageKind::Uvw, qal::StageKind::Dxy, qal::StageKind::Robot};
    for (const qal::StageKind eKind : arrKind) {
        INFO("stage " << static_cast<int>(eKind));
        AssemblyDef d = mountDef(AsmMount::Fixed, AsmMount::Follow);
        d.stage.eKind = eKind;
        if (eKind == qal::StageKind::Uvw) d.stage.uvw = qal::uvwDefaultParam(qal::UvwLayout::X1X2Y1Y2);
        if (eKind == qal::StageKind::Robot) d.stage = robotStage();   // 20261014 ZJH 机械手要有效的工作范围
        d.platform.sign = qal::AxisSign{1, 1, 1};   // 20261014 ZJH 物理平台的逻辑轴向全 +1
        d.motion.eKind = AsmMotionKind::Sim;        // 20261014 ZJH 物理平台要有运动输出
        const QString strWhy = whyOf(d);
        CHECK(strWhy.contains(QStringLiteral("位置2")));
        CHECK(strWhy.contains(QStringLiteral("眼在手上")));
        for (AsmPosition& p : d.vecPositions) {
            if (p.eMount == AsmMount::Follow) p.eMount = AsmMount::FollowRot;
        }
        CHECK_MESSAGE(whyOf(d).isEmpty(), whyOf(d).toStdString());
    }
    // 20261014 ZJH 随 XY 的相机没有对象位置：拒、点名相机与「对象位置」
    AssemblyDef dNoObj = mountDef(AsmMount::Fixed, AsmMount::Fixed);
    dNoObj.vecPositions[1].eMount = AsmMount::Follow;   // 20261014 ZJH 位置2（相机2 的目标）
    dNoObj.vecPositions[3].strCamera = QStringLiteral("相机1");   // 20261014 ZJH 对象2 挪到相机1：相机2 只剩目标
    const QString strNoObj = whyOf(dNoObj);
    CHECK(strNoObj.contains(QStringLiteral("相机2")));
    CHECK(strNoObj.contains(QStringLiteral("对象位置")));
    dNoObj.vecPositions[1].eMount = AsmMount::FollowRot;   // 20261014 ZJH 眼在手上只要世界里固定的 Mark：照收
    CHECK(whyOf(dNoObj).isEmpty());
}

TEST_CASE("Q10b review A-I3 self-check: a camera that actually turns with D but is set to follow (XY only) is refused in the solve, saying eye-in-hand") {
    AsmVirtualScene sc;
    sc.setupPoints(1, 0.3, -0.2, 0.8);
    sc.vecCam[0].eMount = AsmMount::FollowRot;   // 20261014 ZJH 相机其实装在转台 / 法兰上
    qal::PlatformParam plat;
    plat.sign = sc.sign;
    const AsmCalibWalkSettings s;
    std::vector<qal::Axis3> vecPlan;
    QString strWhy;
    REQUIRE(asmCalibWalkPlan(qal::Axis3{0.3, -0.1, 1.0}, s, plat, &vecPlan, &strWhy) == AsmErr::None);
    // 20261014 ZJH 照随 XY 的拍法：九宫格拍目标、D± 拍对象（跟着相机转，在图里不动）
    auto shot = [&sc](bool bTarget, const qal::Axis3& a) {
        double dX = 0.0, dY = 0.0, dDeg = 0.0;
        sc.markPixel(1, 1, bTarget, a, &dX, &dY, &dDeg);
        return qal::Vec2{dX, dY};
    };
    AsmCalibCamWalk walk;
    walk.strCamera = QStringLiteral("相机1");
    walk.eMount = AsmMount::Follow;   // 20261014 ZJH 安装方式选错了
    walk.axisBase = vecPlan[0];
    for (std::size_t k = 0; k < vecPlan.size(); ++k) {
        const bool bD = k == static_cast<std::size_t>(qal::kCalibFitPointCount) || k == static_cast<std::size_t>(qal::kCalibFitPointCount) + 1;
        walk.vecImg.push_back(shot(!bD, vecPlan[k]));
        walk.vecAxes.push_back(vecPlan[k]);
    }
    walk.bStartD = true;
    walk.vStartImgD = shot(false, vecPlan[0]);
    AsmCalibFitOpt fit;
    fit.plat = plat;
    AsmCalibCamResult res;
    CHECK(asmSolveCalibCam(walk, s, qal::HomographyDof::ScaleXYRotateXY, 0, &res, &strWhy, -1, fit) == AsmErr::CalibFailed);
    CHECK(strWhy.contains(QStringLiteral("相机1")));
    CHECK(strWhy.contains(QStringLiteral("眼在手上")));
}

TEST_CASE("Q10b review A-M5: a calibration group of follow cameras only does not pre-check the refine walk (UVW whose allowed turn is below the refine angle still calibrates)") {
    qal::StageParam st;   // 20261014 ZJH UVW：允许转角 0.3°，比求精角 0.5° 小
    st.eKind = qal::StageKind::Uvw;
    st.uvw = qal::uvwDefaultParam(qal::UvwLayout::X1X2Y1Y2);
    st.uvw.dMaxDeg = 0.3;
    AsmStepRig rig(1, 0.3, -0.2, 0.8, true, st);
    rig.scene.vecCam[0].eMount = AsmMount::FollowRot;   // 20261014 ZJH 相机 1 眼在手上（管目标1 / 对象1）
    AssemblyDef d = rig.pRt->def();
    for (AsmPosition& p : d.vecPositions) p.eMount = AsmMount::FollowRot;
    d.motion.eKind = AsmMotionKind::Sim;   // 20261014 ZJH 定义里写上运动输出（夹具另接）
    REQUIRE_MESSAGE(whyOf(d).isEmpty(), whyOf(d).toStdString());
    rig.pRt->setDef(d);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}, {QStringLiteral("stepD"), 0.2}, {QStringLiteral("refineTimes"), 1}, {QStringLiteral("refineDeg"), 0.5}});
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    qal::CalibInfo info;
    CHECK(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &info, AsmMount::FollowRot));
}
