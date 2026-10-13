// 20261014 ZJH Q10b 随动安装与眼在手上——装配侧（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md，
// 计划 docs/superpowers/plans/2026-10-14-q10b-follow-mount.md）。
// T3：安装方式的读写与校验（一台相机一种、随动要 D 直驱）、标定记录带安装方式（对不上 = 没标）、换算输入 / 料坐标 / 指纹按位置的安装方式
#include <doctest/doctest.h>
#include "AlignPixelToPlatform.h"  // align::imageToPlatform：换算对照
#include "AsmCalibStore.h"         // 被测：标定记录带安装方式
#include "AsmPick.h"               // asmPartAbs / AsmPickFrame：料绝对坐标对照
#include "AsmPipeline.h"           // 被测：asmPixelToWorld 按点的相机安装
#include "AsmRuntime.h"            // 被测：标定指纹 / 料指纹
#include "AsmStepCore.h"           // 被测：computeInputOf / asmPartFrameOf
#include "AsmTestSupport.h"        // 虚拟场景、步进夹具
#include "AsmVars.h"               // AsmVarsData / AsmMark：手放料 Mark
#include "AssemblyDef.h"           // 被测：安装方式读写、校验、换算平台
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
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

TEST_CASE("Q10b-T3 part frame on a follow-XY part camera: converted as ShareXY (no capture shift) then made absolute with s*a; the rig's fixed record is no calibration") {
    AsmStepRig rig(partScene, partLayout(), true, qal::StageParam{}, [](AssemblyDef& d) {
        d.sections.bPick = true;   // 20261014 ZJH 开拾取段
        for (AsmPosition& p : d.vecPositions) {
            if (p.strCamera == QStringLiteral("料盘")) p.eMount = AsmMount::Follow;   // 20261014 ZJH 料盘相机随 XY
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
    ex.eMount = AsmMount::Follow;
    rig.pRt->calib().setCalibFor(QStringLiteral("料盘"), AsmRole::Target, c, ex);
    REQUIRE_MESSAGE(asmPartFrameOf(*rig.pRt, rig.def, rig.pRt->vars().snapshot(), &f, &vecAbs, nullptr, &strWhy) == AsmErr::None, strWhy.toStdString());
    qal::PlatformParam plat = rig.def.platform;
    plat.eCam = qal::CamPlatformType::ShareXY;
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
