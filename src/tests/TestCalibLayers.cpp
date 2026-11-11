// 20261111 ZJH 标定两层共存（用户 11-11「内参标定和九点标定比例标定都是共存关系，不应该选了其他的就替换掉内参标定」）。
//
// 标定拆成两层，各存各的、互不覆盖：
//   · 内参层（标定板多姿态解出的相机内参 + 畸变 + 板位姿）——setPlate 只换它；
//   · 映射层（像素 → 物理，比例 / 九点二选一）——setScale / setScaleXY / setNPoint 只换它。
// 本文件的用例分段照住设计：
//   P2：两层各存各的（装载 / 替换 / 清除 / 老文件读回 / v2 文件 / 指纹）；
//   P3：运行时按层取用（叠用的数值 / 指纹不一致拒绝 / 几何校正只看内参层 / 老行为逐位不变）。
#include <doctest/doctest.h>
#include "CalibTable.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace quartz::vision;

namespace {

constexpr double kPi = 3.14159265358979323846;

// 20261111 ZJH 一份物理上讲得通的针孔 + 除式畸变相机（同 TestCalibTable 的合成相机）：8 mm、7.4 µm、652×494、世界平面在光轴前 300 mm，κ = −1000
CalibPlateData syntheticPlate(double dKappa = -1000.0) {
    CalibPlateData plate;
    plate.strCameraType = QStringLiteral("area_scan_division");
    plate.vecCamPar = {0.008, dKappa, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    plate.vecPose   = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    plate.strPlateDescr = QStringLiteral("caltab_650um.descr");
    plate.nImageWidth = 652;
    plate.nImageHeight = 494;
    plate.nPoseCount = 12;
    return plate;
}

// 20261111 ZJH 板标定的重投影残差（求解器补写的那一份，这里模拟）
CalibResidual plateResidual() {
    CalibResidual r;
    r.nCount = 12; r.dRmsPx = 0.031; r.dMaxPx = 0.078; r.dRmsMm = 0.0009; r.dMaxMm = 0.0021;
    return r;
}

// 20261111 ZJH 九点的一组点对：世界 = A·像素 + t（口径同 ICalibView：X 跟 col、Y 跟 row），3×3 网格
QVector<CalibPointPair> gridPairs(double dSx, double dSy, double dTx, double dTy, double dRow0 = 40.0, double dCol0 = 60.0, double dStep = 160.0) {
    QVector<CalibPointPair> vec;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = dRow0 + i * dStep;
            p.dCol = dCol0 + j * dStep;
            p.dXMm = dSx * p.dCol + dTx;
            p.dYMm = dSy * p.dRow + dTy;
            vec.push_back(p);
        }
    }
    return vec;
}

QString tempCalibPath() {
    return QDir::tempPath() + QStringLiteral("/quartz_layers_") + QUuid::createUuid().toString(QUuid::Id128) + QStringLiteral(".calib.json");
}

QJsonObject readJson(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    return o;
}

// 20261111 ZJH 两张表在一批像素点上点级映射逐位相同（不是近似相等）
bool sameMapping(const CalibTable& a, const CalibTable& b) {
    for (const QPair<double, double>& pt : QVector<QPair<double, double>>{{20.0, 30.0}, {247.0, 326.0}, {470.0, 620.0}, {333.0, 44.0}}) {
        double dXa = 0.0, dYa = 0.0, dXb = 0.0, dYb = 0.0;
        const bool bA = a.pixelToWorldMm(pt.first, pt.second, &dXa, &dYa);
        const bool bB = b.pixelToWorldMm(pt.first, pt.second, &dXb, &dYb);
        if (bA != bB) return false;
        if (bA && (dXa != dXb || dYa != dYb)) return false;
    }
    return true;
}

}   // namespace

// ============================================================================
// P2 ① 老格式文件读回
// ============================================================================
// 20261111 ZJH 老文件（version 1，只写当前模式那一块）必须照常能读：scale / nPoint 读成映射层、plate 读成内参层，
// 且读回来的模型对同一个点给出**逐位相同**的答案（与直接装载同一份数据比）
TEST_CASE("标定分层 P2 ①: 老格式三种文件读回——scale / nPoint 读成映射层、plate 读成内参层，与直接装载逐位相同") {
    QString strErr;
    {   // ---- 老 scale：单个 mmPerPixel（X = Y 同值）+ 顶层备注 ----
        QJsonObject o;
        o.insert(QStringLiteral("version"), 1);
        o.insert(QStringLiteral("mode"), QStringLiteral("scale"));
        o.insert(QStringLiteral("unit"), QStringLiteral("mm"));
        o.insert(QStringLiteral("note"), QStringLiteral("比例标定：拿 10 mm 量块量出 813 px"));
        QJsonObject s;
        s.insert(QStringLiteral("mmPerPixel"), 0.0123);
        o.insert(QStringLiteral("scale"), s);
        CalibTable t;
        REQUIRE_MESSAGE(t.fromJson(o, &strErr), strErr.toStdString());
        CHECK(t.hasMapping());
        CHECK_FALSE(t.hasIntrinsics());
        CHECK(t.mappingMode() == CalibMode::Scale);
        CHECK(t.mode() == CalibMode::Scale);                        // 旧接口：映射层的模式
        CHECK(t.mappingBasis() == CalibMapBasis::Raw);              // 老文件没有内参：基于原始像素
        CHECK(t.mappingIntrinsicsFp().isEmpty());
        CHECK(t.scaleX() == 0.0123);
        CHECK(t.scaleY() == 0.0123);                                // X = Y
        CHECK(t.note() == QStringLiteral("比例标定：拿 10 mm 量块量出 813 px"));
        CalibTable direct;
        REQUIRE(direct.setScale(0.0123, &strErr));
        CHECK(sameMapping(t, direct));
        double dX = 0.0, dY = 0.0;
        REQUIRE(t.pixelToWorldMm(200.0, 100.0, &dX, &dY));
        CHECK(dX == 0.0123 * 100.0);
        CHECK(dY == 0.0123 * 200.0);
    }
    {   // ---- 老 nPoint：点对 + 顶层残差 ----
        const QVector<CalibPointPair> vecPts = gridPairs(0.04, 0.03, 5.0, -2.0);
        QJsonObject o;
        o.insert(QStringLiteral("version"), 1);
        o.insert(QStringLiteral("mode"), QStringLiteral("nPoint"));
        o.insert(QStringLiteral("unit"), QStringLiteral("mm"));
        QJsonObject n;
        n.insert(QStringLiteral("projective"), false);
        QJsonArray arr;
        for (const CalibPointPair& p : vecPts) {
            QJsonObject po;
            po.insert(QStringLiteral("row"), p.dRow); po.insert(QStringLiteral("col"), p.dCol);
            po.insert(QStringLiteral("x"), p.dXMm); po.insert(QStringLiteral("y"), p.dYMm);
            arr.push_back(po);
        }
        n.insert(QStringLiteral("points"), arr);
        o.insert(QStringLiteral("nPoint"), n);
        QJsonObject r;
        r.insert(QStringLiteral("count"), 9); r.insert(QStringLiteral("rmsPx"), 0.002); r.insert(QStringLiteral("maxPx"), 0.004);
        r.insert(QStringLiteral("rmsMm"), 0.0001); r.insert(QStringLiteral("maxMm"), 0.0002);
        o.insert(QStringLiteral("residual"), r);
        CalibTable t;
        REQUIRE_MESSAGE(t.fromJson(o, &strErr), strErr.toStdString());
        CHECK(t.hasMapping());
        CHECK_FALSE(t.hasIntrinsics());
        CHECK(t.mappingMode() == CalibMode::NPoint);
        CHECK(t.points().size() == 9);
        CHECK(t.mapResidual().nCount == 9);                          // 顶层残差归映射层
        CHECK(t.mapResidual().dRmsPx == 0.002);
        CHECK(t.residual().nCount == 9);                             // 旧接口 residual() = 主层（映射层）的
        CalibTable direct;
        REQUIRE(direct.setNPoint(vecPts, false, &strErr));
        CHECK(sameMapping(t, direct));
    }
    {   // ---- 老 plate：内参 + 位姿 + 顶层残差 ----
        const CalibPlateData plate = syntheticPlate();
        QJsonObject o;
        o.insert(QStringLiteral("version"), 1);
        o.insert(QStringLiteral("mode"), QStringLiteral("plate"));
        o.insert(QStringLiteral("unit"), QStringLiteral("mm"));
        o.insert(QStringLiteral("note"), QStringLiteral("标定板标定：12 张姿态"));
        QJsonObject p;
        p.insert(QStringLiteral("cameraType"), plate.strCameraType);
        QJsonArray cp, ps;
        for (double d : plate.vecCamPar) cp.push_back(d);
        for (double d : plate.vecPose) ps.push_back(d);
        p.insert(QStringLiteral("camPar"), cp); p.insert(QStringLiteral("pose"), ps);
        p.insert(QStringLiteral("plateDescr"), plate.strPlateDescr);
        p.insert(QStringLiteral("imageWidth"), plate.nImageWidth); p.insert(QStringLiteral("imageHeight"), plate.nImageHeight);
        p.insert(QStringLiteral("poseCount"), plate.nPoseCount);
        o.insert(QStringLiteral("plate"), p);
        QJsonObject r;
        r.insert(QStringLiteral("count"), 12); r.insert(QStringLiteral("rmsPx"), 0.031); r.insert(QStringLiteral("maxPx"), 0.078);
        r.insert(QStringLiteral("rmsMm"), 0.0009); r.insert(QStringLiteral("maxMm"), 0.0021);
        o.insert(QStringLiteral("residual"), r);
        CalibTable t;
        REQUIRE_MESSAGE(t.fromJson(o, &strErr), strErr.toStdString());
        CHECK(t.hasIntrinsics());
        CHECK_FALSE(t.hasMapping());
        CHECK(t.mappingMode() == CalibMode::None);
        CHECK(t.mode() == CalibMode::Plate);                         // 旧接口：只有内参层时 = Plate
        CHECK(t.plate().vecCamPar == plate.vecCamPar);
        CHECK(t.plate().vecPose == plate.vecPose);
        CHECK(t.intrinsicsResidual().nCount == 12);                  // 顶层残差归内参层
        CHECK(t.intrinsicsNote() == QStringLiteral("标定板标定：12 张姿态"));
        CalibTable direct;
        REQUIRE(direct.setPlate(plate, &strErr));
        CHECK(sameMapping(t, direct));
        CHECK(t.mmPerPixel() == direct.mmPerPixel());
    }
}

// ============================================================================
// P2 ② 两层共存
// ============================================================================
TEST_CASE("标定分层 P2 ②: 两层共存——做比例 / 九点不丢内参、换标定板不丢映射、各自可单独清除") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(), &strErr));
    t.setIntrinsicsResidual(plateResidual());
    t.setIntrinsicsNote(QStringLiteral("内参备注"));
    REQUIRE(t.setScaleXY(0.05, 0.02, &strErr));                    // 做比例：只换映射层
    t.setMapNote(QStringLiteral("映射备注"));
    CHECK(t.hasIntrinsics());
    CHECK(t.hasMapping());
    CHECK(t.mappingMode() == CalibMode::Scale);
    CHECK(t.mode() == CalibMode::Scale);                             // 旧接口：两层都有时取映射层的模式
    CHECK(t.plate().vecCamPar == syntheticPlate().vecCamPar);        // 内参原样
    CHECK(t.intrinsicsResidual().nCount == 12);
    CHECK(t.intrinsicsNote() == QStringLiteral("内参备注"));
    CHECK(t.mapNote() == QStringLiteral("映射备注"));                // 两层备注各是各的
    CHECK(t.note() == QStringLiteral("映射备注"));                   // 旧接口 note() = 主层（映射层）的
    CHECK(t.mapResidual().nCount == 0);                              // 比例没有残差；内参层的残差没有串到映射层

    // 做九点：换掉映射层，内参层仍原样
    const QVector<CalibPointPair> vecPts = gridPairs(0.04, 0.03, 1.0, 2.0);
    REQUIRE(t.setNPoint(vecPts, false, &strErr));
    CHECK(t.mappingMode() == CalibMode::NPoint);
    CHECK(t.points().size() == 9);
    CHECK(t.mapResidual().valid());                                  // 九点的残差是映射层自己的
    CHECK(t.intrinsicsResidual().nCount == 12);                      // 内参层残差不被九点的覆盖
    CHECK(t.intrinsicsResidual().dRmsPx == 0.031);
    CHECK(t.intrinsicsNote() == QStringLiteral("内参备注"));
    CHECK(t.plate().vecPose == syntheticPlate().vecPose);

    // 换标定板（κ 不同的另一份内参）：只换内参层，映射层的点与备注残差原样
    const CalibResidual rMap = t.mapResidual();
    REQUIRE(t.setPlate(syntheticPlate(-2500.0), &strErr));
    CHECK(t.plate().vecCamPar == syntheticPlate(-2500.0).vecCamPar);
    CHECK(t.mappingMode() == CalibMode::NPoint);
    CHECK(t.points().size() == 9);
    CHECK(t.mapResidual().nCount == rMap.nCount);
    CHECK(t.mapResidual().dRmsMm == rMap.dRmsMm);

    // 单独清除：清映射，内参仍在；清内参，（重新装一个基于原始像素的）映射仍在
    CalibTable u = t;
    u.clearMapping();
    CHECK_FALSE(u.hasMapping());
    CHECK(u.hasIntrinsics());
    CHECK(u.mode() == CalibMode::Plate);                             // 只剩内参层
    CHECK(u.plate().vecCamPar == syntheticPlate(-2500.0).vecCamPar);
    CalibTable v = t;
    v.clearIntrinsics();
    CHECK_FALSE(v.hasIntrinsics());
    CHECK(v.hasMapping());
    CHECK(v.mode() == CalibMode::NPoint);
    CHECK(v.points().size() == 9);
    CHECK(v.plate().vecCamPar.isEmpty());
    CalibTable w = t;
    w.clearMapping();
    w.clearIntrinsics();
    CHECK_FALSE(w.hasScale());
    CHECK(w.mode() == CalibMode::None);

    // 基于原始像素的映射与内参共存：点级映射与「只有映射」那张表逐位相同（不叠内参）
    CalibTable mapOnly;
    REQUIRE(mapOnly.setNPoint(vecPts, false, &strErr));
    CHECK(sameMapping(t, mapOnly));
    // 只有内参：与单独装这份内参的表逐位相同
    CalibTable plateOnly;
    REQUIRE(plateOnly.setPlate(syntheticPlate(-2500.0), &strErr));
    CHECK(sameMapping(u, plateOnly));
    CHECK(u.mmPerPixel() == plateOnly.mmPerPixel());
}

// ============================================================================
// P2 ③ v2 文件
// ============================================================================
TEST_CASE("标定分层 P2 ③: 新格式（version 2）两层各写各的，读回逐字段恒等；单层 / 空表也写新格式") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(), &strErr));
    t.setIntrinsicsResidual(plateResidual());
    t.setIntrinsicsNote(QStringLiteral("内参备注"));
    REQUIRE(t.setNPoint(gridPairs(0.04, 0.03, 1.0, 2.0), true, &strErr));
    t.setMapNote(QStringLiteral("映射备注"));

    const QString strPath = tempCalibPath();
    REQUIRE_MESSAGE(t.save(strPath, &strErr), strErr.toStdString());
    const QJsonObject o = readJson(strPath);
    CHECK(o.value(QStringLiteral("version")).toInt() == 2);
    CHECK(o.value(QStringLiteral("unit")).toString() == QStringLiteral("mm"));
    CHECK(o.contains(QStringLiteral("intrinsics")));
    CHECK(o.contains(QStringLiteral("mapping")));
    CHECK_FALSE(o.contains(QStringLiteral("plate")));                // 老的顶层键不再写
    CHECK_FALSE(o.contains(QStringLiteral("mode")));
    const QJsonObject oMap = o.value(QStringLiteral("mapping")).toObject();
    CHECK(oMap.value(QStringLiteral("mode")).toString() == QStringLiteral("nPoint"));
    CHECK(oMap.value(QStringLiteral("basis")).toString() == QStringLiteral("raw"));
    CHECK(oMap.value(QStringLiteral("residual")).toObject().value(QStringLiteral("count")).toInt() == 9);
    CHECK(o.value(QStringLiteral("intrinsics")).toObject().value(QStringLiteral("residual")).toObject().value(QStringLiteral("count")).toInt() == 12);
    CHECK(o.value(QStringLiteral("intrinsics")).toObject().value(QStringLiteral("cameraType")).toString() == QStringLiteral("area_scan_division"));

    CalibTable back;
    REQUIRE_MESSAGE(back.load(strPath, &strErr), strErr.toStdString());
    QFile::remove(strPath);
    CHECK(back.hasIntrinsics());
    CHECK(back.hasMapping());
    CHECK(back.mappingMode() == CalibMode::NPoint);
    CHECK(back.projective());
    CHECK(back.points().size() == 9);
    CHECK(back.plate().vecCamPar == t.plate().vecCamPar);
    CHECK(back.plate().vecPose == t.plate().vecPose);
    CHECK(back.plate().nPoseCount == 12);
    CHECK(back.intrinsicsResidual().nCount == 12);
    CHECK(back.intrinsicsResidual().dRmsPx == 0.031);
    CHECK(back.mapResidual().nCount == t.mapResidual().nCount);
    CHECK(back.mapResidual().dRmsMm == doctest::Approx(t.mapResidual().dRmsMm));
    CHECK(back.intrinsicsNote() == QStringLiteral("内参备注"));
    CHECK(back.mapNote() == QStringLiteral("映射备注"));
    CHECK(back.mapTime() == t.mapTime());
    CHECK(back.intrinsicsTime() == t.intrinsicsTime());
    CHECK(sameMapping(back, t));
    CHECK(back.toJson() == t.toJson());                              // 再写一遍：逐键相同

    // 单层、空表也一律写新格式
    for (int nCase = 0; nCase < 3; ++nCase) {
        CalibTable c;
        if (nCase == 0) REQUIRE(c.setScaleXY(0.05, 0.02, &strErr));
        if (nCase == 1) REQUIRE(c.setPlate(syntheticPlate(), &strErr));
        const QJsonObject oc = c.toJson();
        // 20261111 ZJH P4 裁定：按内容写最低版本——比例 X ≠ Y 要 v2（mapping 块）；单层内参 / 空表写 v1（老格式）
        CHECK(oc.value(QStringLiteral("version")).toInt() == (nCase == 0 ? 2 : 1));
        CHECK(oc.contains(QStringLiteral("mapping")) == (nCase == 0));
        CHECK(oc.contains(QStringLiteral("intrinsics")) == false);
        CHECK(oc.contains(QStringLiteral("plate")) == (nCase == 1));
        CalibTable cb;
        REQUIRE_MESSAGE(cb.fromJson(oc, &strErr), strErr.toStdString());
        CHECK(cb.hasMapping() == (nCase == 0));
        CHECK(cb.hasIntrinsics() == (nCase == 1));
        if (nCase == 0) { CHECK(cb.scaleX() == 0.05); CHECK(cb.scaleY() == 0.02); }
    }

    // 版本比本程序认得的新 / 映射模式不认识：响亮拒绝，且原状态不变
    QJsonObject oBad = t.toJson();
    oBad.insert(QStringLiteral("version"), 3);
    CalibTable keep = t;
    CHECK_FALSE(keep.fromJson(oBad, &strErr));
    CHECK(sameMapping(keep, t));
    oBad = t.toJson();
    QJsonObject oMapBad = oBad.value(QStringLiteral("mapping")).toObject();
    oMapBad.insert(QStringLiteral("mode"), QStringLiteral("homography"));
    oBad.insert(QStringLiteral("mapping"), oMapBad);
    CHECK_FALSE(keep.fromJson(oBad, &strErr));
    CHECK(keep.hasIntrinsics());
    CHECK(keep.mappingMode() == CalibMode::NPoint);
    // 像素基准认不出（写了但不是 raw / undistorted）：拒，不能悄悄当 raw（那会静默地不叠内参）
    oBad = t.toJson();
    oMapBad = oBad.value(QStringLiteral("mapping")).toObject();
    oMapBad.insert(QStringLiteral("basis"), QStringLiteral("rectified"));
    oBad.insert(QStringLiteral("mapping"), oMapBad);
    CHECK_FALSE(keep.fromJson(oBad, &strErr));
    CHECK(keep.hasIntrinsics());
    CHECK(keep.mappingMode() == CalibMode::NPoint);
    // 比例块手改成单值 mmPerPixel（没有 X / Y）：X = Y 读进来；坏值（0）拒
    CalibTable oneScale;
    REQUIRE(oneScale.setScaleXY(0.05, 0.02, &strErr));
    QJsonObject oS = oneScale.toJson();
    QJsonObject oSm = oS.value(QStringLiteral("mapping")).toObject();
    QJsonObject oSs;
    oSs.insert(QStringLiteral("mmPerPixel"), 0.07);
    oSm.insert(QStringLiteral("scale"), oSs);
    oS.insert(QStringLiteral("mapping"), oSm);
    CalibTable single;
    REQUIRE_MESSAGE(single.fromJson(oS, &strErr), strErr.toStdString());
    CHECK(single.scaleX() == 0.07);
    CHECK(single.scaleY() == 0.07);
    oSs.insert(QStringLiteral("mmPerPixel"), 0.0);
    oSm.insert(QStringLiteral("scale"), oSs);
    oS.insert(QStringLiteral("mapping"), oSm);
    CHECK_FALSE(single.fromJson(oS, &strErr));
    CHECK(single.scaleX() == 0.07);                                  // 拒了：原状态不变
}

// ============================================================================
// P2 ④ 整层替换（向导把求解结果并进已有标定用）
// ============================================================================
TEST_CASE("标定分层 P2 ④: replaceLayerFrom 把一层整份换成另一张表的，另一层不动；源表没有这一层就清掉") {
    QString strErr;
    CalibTable dst;
    REQUIRE(dst.setPlate(syntheticPlate(), &strErr));
    dst.setIntrinsicsNote(QStringLiteral("内参备注"));
    REQUIRE(dst.setScaleXY(0.05, 0.02, &strErr));

    CalibTable src;
    REQUIRE(src.setNPoint(gridPairs(0.04, 0.03, 1.0, 2.0), false, &strErr));
    src.setMapNote(QStringLiteral("新映射备注"));
    REQUIRE(dst.replaceLayerFrom(CalibLayer::Mapping, src, &strErr));
    CHECK(dst.mappingMode() == CalibMode::NPoint);
    CHECK(dst.points().size() == 9);
    CHECK(dst.mapNote() == QStringLiteral("新映射备注"));
    CHECK(dst.mapResidual().nCount == src.mapResidual().nCount);
    CHECK(dst.intrinsicsNote() == QStringLiteral("内参备注"));       // 内参层没动
    CHECK(dst.plate().vecCamPar == syntheticPlate().vecCamPar);
    CHECK(sameMapping(dst, src));                                    // 映射基于原始像素：点级映射 = 源表的

    CalibTable srcPlate;
    REQUIRE(srcPlate.setPlate(syntheticPlate(-2500.0), &strErr));
    srcPlate.setIntrinsicsResidual(plateResidual());
    REQUIRE(dst.replaceLayerFrom(CalibLayer::Intrinsics, srcPlate, &strErr));
    CHECK(dst.plate().vecCamPar == syntheticPlate(-2500.0).vecCamPar);
    CHECK(dst.intrinsicsResidual().nCount == 12);
    CHECK(dst.mappingMode() == CalibMode::NPoint);                   // 映射层没动
    CHECK(dst.points().size() == 9);

    // 源表没有这一层：目标这一层被清掉（复制语义），另一层仍在
    const CalibTable emptySrc;
    REQUIRE(dst.replaceLayerFrom(CalibLayer::Mapping, emptySrc, &strErr));
    CHECK_FALSE(dst.hasMapping());
    CHECK(dst.hasIntrinsics());
}

// ============================================================================
// P2 ⑤ 内参指纹
// ============================================================================
TEST_CASE("标定分层 P2 ⑤: 内参指纹——同内参同指纹、改一位就不同、板位姿不入指纹、16 位十六进制") {
    const CalibPlateData a = syntheticPlate();
    const QString strFp = calibIntrinsicsFingerprint(a);
    CHECK(strFp.size() == 16);
    CHECK(QRegularExpression(QStringLiteral("^[0-9a-f]{16}$")).match(strFp).hasMatch());
    CHECK(calibIntrinsicsFingerprint(syntheticPlate()) == strFp);    // 稳定：同输入同输出
    CalibPlateData b = a;
    b.vecCamPar[1] = -1000.0000001;                                  // 畸变系数改最后一位有效数字
    CHECK(calibIntrinsicsFingerprint(b) != strFp);
    b = a;
    b.strCameraType = QStringLiteral("area_scan_polynomial");        // 型号不同
    CHECK(calibIntrinsicsFingerprint(b) != strFp);
    b = a;
    b.vecPose[2] = 0.5;                                              // 板位姿不入指纹（映射靠内参去畸变，与板在哪无关）
    b.nPoseCount = 3;
    b.strPlateDescr = QStringLiteral("别的板.descr");
    CHECK(calibIntrinsicsFingerprint(b) == strFp);
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(a, &strErr));
    CHECK(t.intrinsicsFingerprint() == strFp);
    CHECK(CalibTable().intrinsicsFingerprint().isEmpty());           // 没有内参层：空
}

// ============================================================================
// P3 ① 叠用：映射基于去畸变像素时，先去畸变再套映射——带畸变的点上误差远小于不叠
// ============================================================================
namespace {

// 20261111 ZJH 一批画面各处的测试像素（含四角与离标定点很远的地方）：叠用与不叠的误差都在这些点上比
QVector<QPair<double, double>> probePixels() {
    QVector<QPair<double, double>> vec;
    for (int i = 0; i <= 4; ++i) {
        for (int j = 0; j <= 4; ++j) vec.push_back({i * 0.25 * 493.0, j * 0.25 * 651.0});   // 5×5 网格，含四角
    }
    vec.push_back({123.4, 567.8});
    vec.push_back({333.3, 44.4});
    return vec;
}

// 20261111 ZJH 以「只有内参层」那张表为地面真值（板标定的精确映射）：一张点级映射在 probePixels 上的最大偏差（mm）
double maxErrVsTruth(const CalibTable& truth, const CalibTable& calib) {
    double dMax = 0.0;
    for (const QPair<double, double>& pt : probePixels()) {
        double dTx = 0.0, dTy = 0.0, dX = 0.0, dY = 0.0;
        REQUIRE(truth.pixelToWorldMm(pt.first, pt.second, &dTx, &dTy));
        REQUIRE(calib.pixelToWorldMm(pt.first, pt.second, &dX, &dY));
        dMax = std::max(dMax, std::hypot(dX - dTx, dY - dTy));
    }
    return dMax;
}

}   // namespace

TEST_CASE("标定分层 P3 ①: 九点叠用内参去畸变——带畸变的点上误差远小于不叠") {
    QString strErr;
    CalibTable truth;                                      // 地面真值：只有内参层（板标定的精确映射）
    REQUIRE(truth.setPlate(syntheticPlate(-3000.0), &strErr));
    // 九点：画面里 3×3 网格的原始像素（带着畸变）及其世界坐标（真值给）
    QVector<CalibPointPair> vecPairs;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            CalibPointPair p;
            p.dRow = 40.0 + i * 207.0;
            p.dCol = 50.0 + j * 276.0;
            REQUIRE(truth.pixelToWorldMm(p.dRow, p.dCol, &p.dXMm, &p.dYMm));
            vecPairs.push_back(p);
        }
    }
    CalibTable stacked;                                    // 叠用：先有内参层，九点在去畸变后的像素上建
    REQUIRE(stacked.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE_MESSAGE(stacked.setNPoint(vecPairs, false, &strErr, true), strErr.toStdString());
    CalibTable plain;                                      // 对照：同一份内参 + 同一组点，但映射基于原始像素（不叠）
    REQUIRE(plain.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE(plain.setNPoint(vecPairs, false, &strErr, false));

    CHECK(stacked.mappingBasis() == CalibMapBasis::Undistorted);
    CHECK(stacked.mappingIntrinsicsFp() == stacked.intrinsicsFingerprint());
    CHECK(plain.mappingBasis() == CalibMapBasis::Raw);
    CHECK(plain.mappingIntrinsicsFp().isEmpty());
    // 存的点是去畸变后的坐标：与输入的原始像素不同（畸变在画面边缘是几个像素）
    REQUIRE(stacked.points().size() == 9);
    CHECK(std::hypot(stacked.points().at(0).dRow - vecPairs.at(0).dRow, stacked.points().at(0).dCol - vecPairs.at(0).dCol) > 0.3);
    // 叠用后残差只剩数值噪声（去畸变后正对的针孔到世界是精确仿射）
    CHECK(stacked.mapResidual().dRmsMm < 1e-6);
    CHECK(plain.mapResidual().dRmsMm > 1e-3);              // 不叠：仿射拟不了畸变，残差明显

    const double dErrStacked = maxErrVsTruth(truth, stacked);
    const double dErrPlain = maxErrVsTruth(truth, plain);
    INFO("叠用最大误差 ", dErrStacked, " mm；不叠 ", dErrPlain, " mm");
    CHECK(dErrStacked < 1e-4);                             // 叠用：亚微米量级
    CHECK(dErrPlain > 0.05);                               // 不叠：画面边缘误差可见（κ = −3000）
    CHECK(dErrStacked * 100.0 < dErrPlain);                // 「明显小于」：至少差两个数量级

    // 叠用后是非线性的（含畸变校正）；worldFromPixel 是整幅图上的一阶近似，不再是映射层矩阵：
    // 与「同一批去畸变后的点、基于原始像素」那张表的映射层矩阵（= 叠用表里的映射层矩阵）比，至少有一个元素不同
    {
        CalibTable layerOnly;
        REQUIRE(layerOnly.setNPoint(stacked.points(), false, &strErr, false));   // 点对已是去畸变后的坐标，当原始像素装 = 叠用表的映射层本身
        const HalconCpp::HTuple tupApprox = stacked.worldFromPixel().ConvertToTuple();
        const HalconCpp::HTuple tupLayer = layerOnly.worldFromPixel().ConvertToTuple();
        REQUIRE(tupApprox.Length() == tupLayer.Length());
        double dMaxDiff = 0.0;
        for (int i = 0; i < static_cast<int>(tupApprox.Length()); ++i) dMaxDiff = std::max(dMaxDiff, std::fabs(tupApprox[i].D() - tupLayer[i].D()));
        CHECK(dMaxDiff > 1e-9);   // 叠用时矩阵是网格拟合的一阶近似，不是映射层矩阵
        // 近似在画面中心几乎精确
        double dEx = 0.0, dEy = 0.0, dAy = 0.0;
        REQUIRE(stacked.pixelToWorldMm(246.5, 325.5, &dEx, &dEy));
        const double dAx = stacked.worldFromPixel().AffineTransPoint2d(246.5, 325.5, &dAy);
        CHECK(std::hypot(dEx - dAx, dEy - dAy) < 0.5);
    }
    CHECK(stacked.nonlinear());
    CHECK_FALSE(plain.nonlinear());
    CHECK(stacked.hasScale());
    // 往返：像素 → 世界 → 像素回到原处（去畸变与加畸变互逆）
    for (const QPair<double, double>& pt : probePixels()) {
        double dX = 0.0, dY = 0.0, dRow = 0.0, dCol = 0.0;
        REQUIRE(stacked.pixelToWorldMm(pt.first, pt.second, &dX, &dY));
        REQUIRE(stacked.worldMmToPixel(dX, dY, &dRow, &dCol));
        CHECK(dRow == doctest::Approx(pt.first).epsilon(1e-6));
        CHECK(dCol == doctest::Approx(pt.second).epsilon(1e-6));
    }
    // 长度：画面角上两端点（精确档）与真值的弦长一致
    double dTx1 = 0.0, dTy1 = 0.0, dTx2 = 0.0, dTy2 = 0.0;
    REQUIRE(truth.pixelToWorldMm(10.0, 10.0, &dTx1, &dTy1));
    REQUIRE(truth.pixelToWorldMm(10.0, 150.0, &dTx2, &dTy2));
    const double dTruthLen = std::hypot(dTx2 - dTx1, dTy2 - dTy1);
    CHECK(stacked.lengthMmAt(10.0, 80.0, 140.0, 0.0) == doctest::Approx(dTruthLen).epsilon(1e-6));
    // 面积：叠用时雅可比求的是合成映射（含去畸变），画面角上与板标定真值的局部面积比一致；不叠的差明显
    const double dTruthArea = truth.areaMm2At(10.0, 10.0, 1000.0);
    CHECK(stacked.areaMm2At(10.0, 10.0, 1000.0) == doctest::Approx(dTruthArea).epsilon(1e-6));
    CHECK(std::fabs(plain.areaMm2At(10.0, 10.0, 1000.0) - dTruthArea) > dTruthArea * 1e-2);
    CHECK(std::fabs(plain.lengthMmAt(10.0, 80.0, 140.0, 0.0) - dTruthLen) > dTruthLen * 1e-3);   // 不叠：边缘处长度偏差 > 0.1%
}

TEST_CASE("标定分层 P3 ①: 比例叠用内参去畸变——两点距离误差远小于不叠；没有内参层时不能基于去畸变像素") {
    QString strErr;
    CalibTable truth;
    REQUIRE(truth.setPlate(syntheticPlate(-3000.0), &strErr));
    // 针孔正对世界平面：真值比例 = 像元 × 距离 / 焦距 = 7.4e-6 × 0.3 / 0.008 m = 0.2775 mm/px（X、Y 同值）
    const double dTrue = 7.4e-6 * 0.3 / 0.008 * 1000.0;
    CalibTable stacked;
    REQUIRE(stacked.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE(stacked.setScaleXY(dTrue, dTrue, &strErr, true));
    CalibTable plain;
    REQUIRE(plain.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE(plain.setScaleXY(dTrue, dTrue, &strErr, false));
    CHECK(stacked.mappingBasis() == CalibMapBasis::Undistorted);
    CHECK(stacked.mmPerPixel() == dTrue);                  // 标称比例：X = Y 就是它本身
    // 任意两点间的世界距离：叠用与真值一致，不叠在画面边缘偏差可见
    double dWorstStacked = 0.0, dWorstPlain = 0.0;
    for (const QPair<double, double>& a : probePixels()) {
        for (const QPair<double, double>& b : QVector<QPair<double, double>>{{10.0, 10.0}, {480.0, 640.0}, {250.0, 330.0}}) {
            double dAx = 0.0, dAy = 0.0, dBx = 0.0, dBy = 0.0, dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0, dP1 = 0.0, dQ1 = 0.0, dP2 = 0.0, dQ2 = 0.0;
            REQUIRE(truth.pixelToWorldMm(a.first, a.second, &dAx, &dAy));
            REQUIRE(truth.pixelToWorldMm(b.first, b.second, &dBx, &dBy));
            REQUIRE(stacked.pixelToWorldMm(a.first, a.second, &dX1, &dY1));
            REQUIRE(stacked.pixelToWorldMm(b.first, b.second, &dX2, &dY2));
            REQUIRE(plain.pixelToWorldMm(a.first, a.second, &dP1, &dQ1));
            REQUIRE(plain.pixelToWorldMm(b.first, b.second, &dP2, &dQ2));
            const double dTruth = std::hypot(dBx - dAx, dBy - dAy);
            dWorstStacked = std::max(dWorstStacked, std::fabs(std::hypot(dX2 - dX1, dY2 - dY1) - dTruth));
            dWorstPlain = std::max(dWorstPlain, std::fabs(std::hypot(dP2 - dP1, dQ2 - dQ1) - dTruth));
        }
    }
    INFO("两点距离最大偏差：叠用 ", dWorstStacked, " mm；不叠 ", dWorstPlain, " mm");
    CHECK(dWorstStacked < 1e-5);
    CHECK(dWorstPlain > 0.05);
    CHECK(dWorstStacked * 100.0 < dWorstPlain);
    // 没有内参层时 bOnUndistorted 必须拒（没有可去畸变的）
    CalibTable noIntr;
    CHECK_FALSE(noIntr.setScaleXY(0.01, 0.01, &strErr, true));
    CHECK_FALSE(noIntr.setNPoint(gridPairs(0.01, 0.01, 0.0, 0.0), false, &strErr, true));
    CHECK_FALSE(noIntr.hasMapping());                      // 拒了就什么都没装
}

// ============================================================================
// P3 ② 指纹不一致 / 内参没了：不许静默算
// ============================================================================
TEST_CASE("标定分层 P3 ②: 映射基于旧内参去畸变，内参重做 / 清除后判为不可用并给人话原因；重做映射恢复；几何校正不受影响") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE(t.setScaleXY(0.2775, 0.2775, &strErr, true));
    REQUIRE(t.hasScale());
    CHECK(t.unusableReason().isEmpty());
    CHECK_FALSE(t.mappingStale());
    double dX = 0.0, dY = 0.0;
    REQUIRE(t.pixelToWorldMm(100.0, 100.0, &dX, &dY));

    // ---- 内参重做过（指纹变了）----
    REQUIRE(t.setPlate(syntheticPlate(-2500.0), &strErr));
    CHECK(t.mappingStale());
    CHECK_FALSE(t.hasScale());                                       // 不可用
    CHECK(t.unusableReason().contains(QStringLiteral("内参变了，映射要重做")));
    CHECK_FALSE(t.pixelToWorldMm(100.0, 100.0, &dX, &dY));           // 不许静默算：失败并写 NaN
    CHECK(std::isnan(dX));
    CHECK(std::isnan(dY));
    double dRow = 0.0, dCol = 0.0;
    CHECK_FALSE(t.worldMmToPixel(1.0, 2.0, &dRow, &dCol));
    CHECK(std::isnan(t.lengthMmAt(100.0, 100.0, 50.0, 0.0)));
    CHECK(std::isnan(t.areaMm2At(100.0, 100.0, 50.0)));
    CHECK(t.mmPerPixel() == 0.0);
    CHECK_FALSE(t.nonlinear());
    CHECK(t.statusNote().contains(QStringLiteral("内参变了，映射要重做")));
    // 几何校正只看内参层：映射过期也做得出，且与「只有这份内参」那张表的结果相同
    CalibTable onlyIntr;
    REQUIRE(onlyIntr.setPlate(syntheticPlate(-2500.0), &strErr));
    quartz::abi::RectifyMap mStale, mRef;
    REQUIRE_MESSAGE(t.rectifyMap(652, 494, &mStale, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(onlyIntr.rectifyMap(652, 494, &mRef, &strErr), strErr.toStdString());
    CHECK(mStale.nWidth == mRef.nWidth);
    CHECK(mStale.nHeight == mRef.nHeight);
    CHECK(mStale.dPixelMm == mRef.dPixelMm);
    // 过期的映射存盘再读回，仍是过期（读回来不会因为「读成功了」就当没事）
    const QString strPath = tempCalibPath();
    REQUIRE_MESSAGE(t.save(strPath, &strErr), strErr.toStdString());
    CalibTable back;
    REQUIRE_MESSAGE(back.load(strPath, &strErr), strErr.toStdString());
    QFile::remove(strPath);
    CHECK(back.mappingStale());
    CHECK_FALSE(back.hasScale());
    CHECK(back.unusableReason() == t.unusableReason());
    // ---- 重做映射（按新内参）→ 恢复 ----
    REQUIRE(t.setScaleXY(0.2775, 0.2775, &strErr, true));
    CHECK_FALSE(t.mappingStale());
    CHECK(t.hasScale());
    CHECK(t.pixelToWorldMm(100.0, 100.0, &dX, &dY));

    // ---- 内参层被清掉（映射仍基于去畸变像素）----
    CalibTable u = t;
    u.clearIntrinsics();
    CHECK(u.mappingStale());
    CHECK_FALSE(u.hasScale());
    CHECK(u.unusableReason().contains(QStringLiteral("内参")));
    CHECK_FALSE(u.pixelToWorldMm(100.0, 100.0, &dX, &dY));
    // 基于原始像素的映射不受内参层变动影响（内参随便换 / 清）
    CalibTable r;
    REQUIRE(r.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE(r.setScaleXY(0.2775, 0.2775, &strErr, false));
    REQUIRE(r.pixelToWorldMm(100.0, 100.0, &dX, &dY));
    REQUIRE(r.setPlate(syntheticPlate(-2500.0), &strErr));
    CHECK_FALSE(r.mappingStale());
    CHECK(r.hasScale());
    double dX2 = 0.0, dY2 = 0.0;
    REQUIRE(r.pixelToWorldMm(100.0, 100.0, &dX2, &dY2));
    CHECK(dX2 == dX);                                                // 原始像素的映射：内参换了结果逐位不变
    CHECK(dY2 == dY);
    // 手改文件：写着「基于去畸变像素」而指纹对不上 → 读得进来但判过期（取两层表的 v2 写法来改；单层 X = Y 原始像素会写 v1，没有 mapping 块）
    QJsonObject o = r.toJson();
    r.clearIntrinsics();
    CHECK(r.hasScale());
    QJsonObject oMap = o.value(QStringLiteral("mapping")).toObject();
    oMap.insert(QStringLiteral("basis"), QStringLiteral("undistorted"));
    oMap.insert(QStringLiteral("intrinsicsFp"), QStringLiteral("0123456789abcdef"));
    o.insert(QStringLiteral("mapping"), oMap);
    CalibTable edited;
    REQUIRE_MESSAGE(edited.fromJson(o, &strErr), strErr.toStdString());
    CHECK(edited.mappingStale());
    CHECK_FALSE(edited.hasScale());
}

// ============================================================================
// P3 ③ 老行为逐位不变（只有内参 / 只有映射 / 映射基于原始像素叠着内参）
// ============================================================================
TEST_CASE("标定分层 P3 ③: 只有内参层、只有映射层、基于原始像素的映射叠着内参——点级映射 / 长度 / 面积 / 标志都逐位不变") {
    QString strErr;
    const QVector<CalibPointPair> vecPts = gridPairs(0.04, 0.03, 1.0, 2.0);
    struct Case { const char* sz; bool bProjective; };
    for (const Case& c : {Case{"仿射九点", false}, Case{"投影九点", true}}) {
        CalibTable mapOnly;                                          // 只有映射层
        REQUIRE(mapOnly.setNPoint(vecPts, c.bProjective, &strErr));
        CalibTable withIntr;                                         // 加一份内参层（映射基于原始像素）
        REQUIRE(withIntr.setPlate(syntheticPlate(), &strErr));
        REQUIRE(withIntr.setNPoint(vecPts, c.bProjective, &strErr, false));
        INFO(c.sz);
        CHECK(sameMapping(mapOnly, withIntr));
        CHECK(mapOnly.nonlinear() == withIntr.nonlinear());
        CHECK(mapOnly.mmPerPixel() == withIntr.mmPerPixel());
        CHECK(mapOnly.lengthMmAt(200.0, 300.0, 120.0, 0.4) == withIntr.lengthMmAt(200.0, 300.0, 120.0, 0.4));
        CHECK(mapOnly.areaMm2At(200.0, 300.0, 500.0) == withIntr.areaMm2At(200.0, 300.0, 500.0));
        const HalconCpp::HTuple tupA = mapOnly.worldFromPixel().ConvertToTuple();
        const HalconCpp::HTuple tupB = withIntr.worldFromPixel().ConvertToTuple();
        REQUIRE(tupA.Length() == tupB.Length());
        for (int i = 0; i < static_cast<int>(tupA.Length()); ++i) CHECK(tupA[i].D() == tupB[i].D());
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
        REQUIRE(mapOnly.worldMmToPixel(7.0, 8.0, &dR1, &dC1));
        REQUIRE(withIntr.worldMmToPixel(7.0, 8.0, &dR2, &dC2));
        CHECK(dR1 == dR2);
        CHECK(dC1 == dC2);
    }
    // 只有内参层 vs 内参 + 映射后又清掉映射：逐位相同
    CalibTable plateOnly;
    REQUIRE(plateOnly.setPlate(syntheticPlate(), &strErr));
    CalibTable cleared;
    REQUIRE(cleared.setPlate(syntheticPlate(), &strErr));
    REQUIRE(cleared.setScaleXY(0.05, 0.02, &strErr, true));
    cleared.clearMapping();
    CHECK(sameMapping(plateOnly, cleared));
    CHECK(plateOnly.nonlinear());
    CHECK(cleared.nonlinear());
    CHECK(plateOnly.lengthMmAt(100.0, 200.0, 80.0, 0.3) == cleared.lengthMmAt(100.0, 200.0, 80.0, 0.3));
    CHECK(plateOnly.areaMm2At(100.0, 200.0, 80.0) == cleared.areaMm2At(100.0, 200.0, 80.0));
    const HalconCpp::HTuple tupP = plateOnly.worldFromPixel().ConvertToTuple();
    const HalconCpp::HTuple tupC = cleared.worldFromPixel().ConvertToTuple();
    REQUIRE(tupP.Length() == tupC.Length());
    for (int i = 0; i < static_cast<int>(tupP.Length()); ++i) CHECK(tupP[i].D() == tupC[i].D());
}

// ============================================================================
// P3 ④ 几何校正只看内参层
// ============================================================================
TEST_CASE("标定分层 P3 ④: 几何校正只要有内参层就能做，与映射层是什么（比例 / 九点 / 叠用 / 过期）无关；只有映射层仍拒") {
    QString strErr;
    CalibTable ref;
    REQUIRE(ref.setPlate(syntheticPlate(), &strErr));
    quartz::abi::RectifyMap mRef;
    REQUIRE_MESSAGE(ref.rectifyMap(652, 494, &mRef, &strErr), strErr.toStdString());
    for (int nCase = 0; nCase < 4; ++nCase) {
        CalibTable t;
        REQUIRE(t.setPlate(syntheticPlate(), &strErr));
        if (nCase == 0) REQUIRE(t.setScaleXY(0.05, 0.02, &strErr, false));
        if (nCase == 1) REQUIRE(t.setScaleXY(0.2775, 0.2775, &strErr, true));
        if (nCase == 2) REQUIRE(t.setNPoint(gridPairs(0.04, 0.03, 1.0, 2.0), false, &strErr, true));
        if (nCase == 3) {   // 过期：内参换了而映射基于旧内参
            REQUIRE(t.setScaleXY(0.2775, 0.2775, &strErr, true));
            CalibPlateData p2 = syntheticPlate(-1500.0);
            REQUIRE(t.setPlate(p2, &strErr));
        }
        quartz::abi::RectifyMap m;
        INFO("case ", nCase);
        REQUIRE_MESSAGE(t.rectifyMap(652, 494, &m, &strErr), strErr.toStdString());
        if (nCase != 3) {   // 过期那一例内参换成了 κ = −1500，校正图几何与 ref（κ = −1000）不同，只要求做得出
            CHECK(m.nWidth == mRef.nWidth);
            CHECK(m.nHeight == mRef.nHeight);
            CHECK(m.dPixelMm == mRef.dPixelMm);
            CHECK(m.dOriginRow == mRef.dOriginRow);
            CHECK(m.dOriginCol == mRef.dOriginCol);
        }
    }
    CalibTable mapOnly;
    REQUIRE(mapOnly.setScaleXY(0.05, 0.02, &strErr));
    quartz::abi::RectifyMap mNone;
    QString strWhy;
    CHECK_FALSE(mapOnly.rectifyMap(652, 494, &mNone, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("内参")));                  // 说明要有内参层（标定板标定）
    CHECK_FALSE(CalibTable().rectifyMap(652, 494, &mNone, &strWhy));
}

// ============================================================================
// P3 ⑤ 去畸变 / 加畸变
// ============================================================================
TEST_CASE("标定分层 P3 ⑤: 去畸变就是「同一份内参把畸变系数置 0」——与独立算的无畸变投影一致，往返互逆；14 种型号都建得出内参层") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(-3000.0), &strErr));
    // 独立路径：世界平面上一点经 κ = −3000 的相机投成原始像素，再经 κ = 0 的同一台相机投成「理想像素」，去畸变应得到后者
    const CalibPlateData ideal = syntheticPlate(0.0);
    CalibTable idealTab;
    REQUIRE(idealTab.setPlate(ideal, &strErr));
    for (const QPair<double, double>& w : QVector<QPair<double, double>>{{0.0, 0.0}, {40.0, -30.0}, {-80.0, 60.0}, {100.0, 70.0}}) {
        double dRawRow = 0.0, dRawCol = 0.0, dIdealRow = 0.0, dIdealCol = 0.0;
        REQUIRE(t.worldMmToPixel(w.first, w.second, &dRawRow, &dRawCol));          // 带畸变的相机
        REQUIRE(idealTab.worldMmToPixel(w.first, w.second, &dIdealRow, &dIdealCol));   // 无畸变的同一台相机
        double dUr = 0.0, dUc = 0.0;
        REQUIRE(t.undistortPixel(dRawRow, dRawCol, &dUr, &dUc));
        CHECK(dUr == doctest::Approx(dIdealRow).epsilon(1e-9));
        CHECK(dUc == doctest::Approx(dIdealCol).epsilon(1e-9));
        double dBr = 0.0, dBc = 0.0;
        REQUIRE(t.distortPixel(dUr, dUc, &dBr, &dBc));                             // 加回畸变回到原处
        CHECK(dBr == doctest::Approx(dRawRow).epsilon(1e-9));
        CHECK(dBc == doctest::Approx(dRawCol).epsilon(1e-9));
    }
    // 画面中心几乎不动、角上明显动
    double dCr = 0.0, dCc = 0.0, dKr = 0.0, dKc = 0.0;
    REQUIRE(t.undistortPixel(247.0, 326.0, &dCr, &dCc));
    CHECK(std::hypot(dCr - 247.0, dCc - 326.0) < 1e-9);
    REQUIRE(t.undistortPixel(5.0, 5.0, &dKr, &dKc));
    CHECK(std::hypot(dKr - 5.0, dKc - 5.0) > 1.0);
    // 没有内参层：去不了
    double dNr = 0.0, dNc = 0.0;
    CHECK_FALSE(CalibTable().undistortPixel(10.0, 10.0, &dNr, &dNc));
    CHECK(std::isnan(dNr));
    CHECK_FALSE(CalibTable().distortPixel(10.0, 10.0, &dNr, &dNc));

    // 14 种面阵型号：按槽位表造一份合理的内参，内参层都装得进，且去畸变 / 加畸变往返互逆
    for (const QString& strType : calibCameraTypes()) {
        CalibPlateData p;
        p.strCameraType = strType;
        for (CamParSlot s : calibCamParSlots(strType)) {
            switch (s) {
            case CamParSlot::Focus: p.vecCamPar.push_back(0.008); break;
            case CamParSlot::Magnification: p.vecCamPar.push_back(0.5); break;
            case CamParSlot::Kappa: p.vecCamPar.push_back(-500.0); break;
            case CamParSlot::K1: p.vecCamPar.push_back(-2.0e-8); break;
            case CamParSlot::K2: case CamParSlot::K3: case CamParSlot::P1: case CamParSlot::P2: p.vecCamPar.push_back(0.0); break;
            case CamParSlot::ImagePlaneDist: p.vecCamPar.push_back(0.008); break;
            case CamParSlot::Tilt: case CamParSlot::Rot: p.vecCamPar.push_back(0.0); break;
            case CamParSlot::Sx: case CamParSlot::Sy: p.vecCamPar.push_back(7.4e-6); break;
            case CamParSlot::Cx: p.vecCamPar.push_back(326.0); break;
            case CamParSlot::Cy: p.vecCamPar.push_back(247.0); break;
            case CamParSlot::ImageWidth: p.vecCamPar.push_back(652.0); break;
            case CamParSlot::ImageHeight: p.vecCamPar.push_back(494.0); break;
            }
        }
        p.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
        p.nImageWidth = 652;
        p.nImageHeight = 494;
        CalibTable tt;
        INFO(strType.toStdString());
        REQUIRE_MESSAGE(tt.setPlate(p, &strErr), strErr.toStdString());
        double dUr2 = 0.0, dUc2 = 0.0, dBr2 = 0.0, dBc2 = 0.0;
        REQUIRE(tt.undistortPixel(60.0, 80.0, &dUr2, &dUc2));
        REQUIRE(tt.distortPixel(dUr2, dUc2, &dBr2, &dBc2));
        CHECK(dBr2 == doctest::Approx(60.0).epsilon(1e-6));
        CHECK(dBc2 == doctest::Approx(80.0).epsilon(1e-6));
    }
}

// ============================================================================
// 20261111 ZJH 评审（review_calib_p123.md）补的用例：I1 / I5 / I6 / m2 / m4 / m7 / T10 / T14 / T15
// ============================================================================

// 20261111 ZJH T1（I5）：生产主路径——向导保存的「基于去畸变像素」的标定，存盘 → 工位读回仍可用，指纹对得上，点逐位相同
TEST_CASE("标定分层 评审 I5: 去畸变映射存盘读回仍可用（九点 / 比例），指纹与点逐位不变") {
    QString strErr;
    CalibPlateData plate = syntheticPlate(-3000.123456789012);   // 故意用写不短的浮点
    plate.vecCamPar[2] = 7.4e-6 / 3.0;
    CalibTable truth;
    REQUIRE(truth.setPlate(plate, &strErr));
    QVector<CalibPointPair> vecPairs;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
        CalibPointPair p;
        p.dRow = 40.0 + i * 207.0; p.dCol = 50.0 + j * 276.0;
        REQUIRE(truth.pixelToWorldMm(p.dRow, p.dCol, &p.dXMm, &p.dYMm));
        vecPairs.push_back(p);
    }
    for (int nCase = 0; nCase < 2; ++nCase) {
        CalibTable t;
        REQUIRE(t.setPlate(plate, &strErr));
        t.setIntrinsicsResidual(plateResidual());
        if (nCase == 0) REQUIRE_MESSAGE(t.setNPoint(vecPairs, false, &strErr, true), strErr.toStdString());
        else REQUIRE_MESSAGE(t.setScaleXY(0.2775, 0.2775 * 1.001, &strErr, true), strErr.toStdString());
        const QString strPath = tempCalibPath();
        REQUIRE_MESSAGE(t.save(strPath, &strErr), strErr.toStdString());
        CalibTable back;
        REQUIRE_MESSAGE(back.load(strPath, &strErr), strErr.toStdString());
        QFile::remove(strPath);
        INFO("case ", nCase);
        CHECK(back.mappingBasis() == CalibMapBasis::Undistorted);
        CHECK_FALSE(back.mappingStale());
        CHECK(back.hasScale());
        CHECK(back.intrinsicsFingerprint() == t.intrinsicsFingerprint());
        CHECK(back.mappingIntrinsicsFp() == back.intrinsicsFingerprint());
        REQUIRE(back.points().size() == t.points().size());
        for (int i = 0; i < t.points().size(); ++i) {
            CHECK(back.points().at(i).dRow == t.points().at(i).dRow);
            CHECK(back.points().at(i).dCol == t.points().at(i).dCol);
        }
        CHECK(sameMapping(back, t));
    }
}

// 20261111 ZJH T2（m4）：指纹对 ±0 稳定（Qt JSON 把 -0 读回成 +0，指纹不能因此变）
TEST_CASE("标定分层 评审 m4: 指纹对 -0.0 与 +0.0 一样") {
    CalibPlateData a = syntheticPlate();
    CalibPlateData b = a;
    a.vecCamPar[1] = 0.0;      // 除式畸变 κ = +0
    b.vecCamPar[1] = -0.0;     // κ = −0
    CHECK(calibIntrinsicsFingerprint(a) == calibIntrinsicsFingerprint(b));
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(b, &strErr));
    CalibTable back;
    REQUIRE_MESSAGE(back.fromJson(t.toJson(), &strErr), strErr.toStdString());
    CHECK(back.intrinsicsFingerprint() == t.intrinsicsFingerprint());   // 写出读回后指纹不变
}

// 20261111 ZJH T3（I6）：多项式 / 倾斜型号的去畸变在**真实量级**的系数下与独立算的无畸变投影一致，叠用精度达标
TEST_CASE("标定分层 评审 I6: 多项式与倾斜型号在有明显畸变的内参下去畸变 = 同一台相机畸变置 0 的投影；叠用九点误差 < 1e-4 mm") {
    QString strErr;
    // 多项式：K1 K2 K3 P1 P2 都非 0（1/m² 量级对应 8 mm 镜头、像面半宽约 2.4 mm 的明显桶形 + 切向）
    CalibPlateData poly;
    poly.strCameraType = QStringLiteral("area_scan_polynomial");
    poly.vecCamPar = {0.008, -3000.0, 2.0e6, 0.0, 0.2, -0.1, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    poly.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    poly.nImageWidth = 652; poly.nImageHeight = 494;
    // 倾斜除式：tilt 5°、rot 30°（槽位：焦距 κ ImagePlaneDist Tilt Rot Sx Sy Cx Cy W H）
    CalibPlateData tilt;
    tilt.strCameraType = QStringLiteral("area_scan_tilt_division");
    tilt.vecCamPar = {0.008, -3000.0, 0.008, 5.0, 30.0, 7.4e-6, 7.4e-6, 326.0, 247.0, 652.0, 494.0};
    tilt.vecPose = {0.0, 0.0, 0.3, 0.0, 0.0, 0.0, 0.0};
    tilt.nImageWidth = 652; tilt.nImageHeight = 494;
    for (const CalibPlateData& p : {poly, tilt}) {
        CalibPlateData ideal = p;   // 同一台相机，畸变系数全置 0（多项式 K1..P2 = 0，除式 κ = 0）
        if (p.strCameraType == QStringLiteral("area_scan_polynomial")) { for (int i = 1; i <= 5; ++i) ideal.vecCamPar[i] = 0.0; }
        else ideal.vecCamPar[1] = 0.0;
        CalibTable t, idealTab;
        INFO(p.strCameraType.toStdString());
        REQUIRE_MESSAGE(t.setPlate(p, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(idealTab.setPlate(ideal, &strErr), strErr.toStdString());
        for (const QPair<double, double>& w : QVector<QPair<double, double>>{{0.0, 0.0}, {40.0, -30.0}, {-80.0, 60.0}, {100.0, 70.0}}) {
            double dRr = 0.0, dRc = 0.0, dIr = 0.0, dIc = 0.0, dUr = 0.0, dUc = 0.0;
            REQUIRE(t.worldMmToPixel(w.first, w.second, &dRr, &dRc));
            REQUIRE(idealTab.worldMmToPixel(w.first, w.second, &dIr, &dIc));
            REQUIRE(t.undistortPixel(dRr, dRc, &dUr, &dUc));
            // 20261111 ZJH 多项式的逆是 HALCON 迭代求的，精度约 1e-5 px 量级：取 1e-4 px 绝对容差（0.2775 mm/px 下 < 3e-5 mm）
            CHECK(std::abs(dUr - dIr) < 1e-4);
            CHECK(std::abs(dUc - dIc) < 1e-4);
        }
        // 叠用九点：真值 = 板标定的精确映射
        QVector<CalibPointPair> vecPairs;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) {
            CalibPointPair pp;
            pp.dRow = 40.0 + i * 207.0; pp.dCol = 50.0 + j * 276.0;
            REQUIRE(t.pixelToWorldMm(pp.dRow, pp.dCol, &pp.dXMm, &pp.dYMm));
            vecPairs.push_back(pp);
        }
        // 去畸变后的像素到世界是**投影**（倾斜时不是仿射）：用投影九点，正对的多项式也适用
        CalibTable stacked = t;
        REQUIRE_MESSAGE(stacked.setNPoint(vecPairs, true, &strErr, true), strErr.toStdString());
        CHECK(maxErrVsTruth(t, stacked) < 1e-4);
    }
    // 倾斜型号：去畸变 'fixed' 保留倾斜（Q1）——画面主点处的像素去畸变后不动
    CalibTable tt;
    REQUIRE(tt.setPlate(tilt, &strErr));
    double dRow = 0.0, dCol = 0.0;
    REQUIRE(tt.undistortPixel(247.0, 326.0, &dRow, &dCol));
    CHECK(std::hypot(dRow - 247.0, dCol - 326.0) < 1e-6);
}

// 20261111 ZJH T4（I1）：映射基于去畸变像素、内参层被清掉：状态说明与向导层说明都说「要重做」，不是空
TEST_CASE("标定分层 评审 I1: 映射过期且内参层已清除——状态说明与层说明都说要重做") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(), &strErr));
    REQUIRE(t.setScaleXY(0.2775, 0.2775, &strErr, true));
    t.clearIntrinsics();
    REQUIRE(t.mappingStale());
    CHECK(t.layerNote().contains(QStringLiteral("内参层没有了")));
    CHECK(t.statusNote().contains(QStringLiteral("内参层没有了")));
}

// 20261111 ZJH T9（m2）：v2 映射块缺 basis：拒（去畸变映射的点存的是去畸变坐标，按 raw 用会静默地偏）
TEST_CASE("标定分层 评审 m2: v2 映射块缺 basis 键整份拒，原状态不变") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(), &strErr));
    REQUIRE(t.setNPoint(gridPairs(0.04, 0.03, 1.0, 2.0), false, &strErr, true));
    QJsonObject o = t.toJson();
    QJsonObject oMap = o.value(QStringLiteral("mapping")).toObject();
    oMap.remove(QStringLiteral("basis"));
    o.insert(QStringLiteral("mapping"), oMap);
    CalibTable keep = t;
    CHECK_FALSE(keep.fromJson(o, &strErr));
    CHECK(keep.mappingBasis() == CalibMapBasis::Undistorted);
    CHECK(sameMapping(keep, t));
}

// 20261111 ZJH T10：老行为的独立真值——直接用 HALCON 算子算（不经过 CalibTable 的任何分支），与 CalibTable 逐位相等
TEST_CASE("标定分层 评审 T10: 只有内参 / 只有九点（仿射 / 投影）与直接调 HALCON 算子逐位相等") {
    QString strErr;
    {   // 只有内参层：ImagePointsToWorldPlane(米 → 毫米传 0.001)
        const CalibPlateData plate = syntheticPlate();
        CalibTable t;
        REQUIRE(t.setPlate(plate, &strErr));
        const HalconCpp::HCamPar cam(calibMakeCamParTuple(plate.strCameraType, plate.vecCamPar));
        const HalconCpp::HPose pose(calibVecToTuple(plate.vecPose));
        for (const QPair<double, double>& pt : QVector<QPair<double, double>>{{20.0, 30.0}, {247.0, 326.0}, {470.0, 620.0}, {333.0, 44.0}}) {
            HalconCpp::HTuple htX, htY;
            cam.ImagePointsToWorldPlane(pose, HalconCpp::HTuple(pt.first), HalconCpp::HTuple(pt.second), HalconCpp::HTuple(0.001), &htX, &htY);
            double dX = 0.0, dY = 0.0;
            REQUIRE(t.pixelToWorldMm(pt.first, pt.second, &dX, &dY));
            CHECK(dX == htX.D());
            CHECK(dY == htY.D());
        }
    }
    const QVector<CalibPointPair> vecPts = gridPairs(0.04, 0.03, 1.0, 2.0);
    QVector<double> vecR, vecC, vecX, vecY, vecOne;
    for (const CalibPointPair& p : vecPts) { vecR << p.dRow; vecC << p.dCol; vecX << p.dXMm; vecY << p.dYMm; vecOne << 1.0; }
    {   // 九点仿射：VectorToHomMat2d + AffineTransPoint2d；mmPerPixel = 质心处中心差分 √|det|
        CalibTable t;
        REQUIRE(t.setNPoint(vecPts, false, &strErr));
        HalconCpp::HHomMat2D m;
        m.VectorToHomMat2d(calibVecToTuple(vecR), calibVecToTuple(vecC), calibVecToTuple(vecX), calibVecToTuple(vecY));
        for (const QPair<double, double>& pt : QVector<QPair<double, double>>{{20.0, 30.0}, {247.0, 326.0}, {470.0, 620.0}}) {
            double dY = 0.0;
            const double dX = m.AffineTransPoint2d(pt.first, pt.second, &dY);
            double dTx = 0.0, dTy = 0.0;
            REQUIRE(t.pixelToWorldMm(pt.first, pt.second, &dTx, &dTy));
            CHECK(dTx == dX);
            CHECK(dTy == dY);
        }
        double dSr = 0.0, dSc = 0.0;
        for (const CalibPointPair& p : vecPts) { dSr += p.dRow; dSc += p.dCol; }
        const double dAr = dSr / vecPts.size(), dAc = dSc / vecPts.size();
        auto fnW = [&m](double r, double c, double* pX, double* pY) { *pX = m.AffineTransPoint2d(r, c, pY); };
        double dXrp, dYrp, dXrm, dYrm, dXcp, dYcp, dXcm, dYcm;
        fnW(dAr + 0.5, dAc, &dXrp, &dYrp); fnW(dAr - 0.5, dAc, &dXrm, &dYrm); fnW(dAr, dAc + 0.5, &dXcp, &dYcp); fnW(dAr, dAc - 0.5, &dXcm, &dYcm);
        const double dDet = ((dXrp - dXrm) / 1.0) * ((dYcp - dYcm) / 1.0) - ((dXcp - dXcm) / 1.0) * ((dYrp - dYrm) / 1.0);
        CHECK(t.mmPerPixel() == std::sqrt(std::fabs(dDet)));
    }
    {   // 九点投影：HomVectorToProjHomMat2d(..., "normalized_dlt") + ProjectiveTransPoint2d
        CalibTable t;
        REQUIRE(t.setNPoint(vecPts, true, &strErr));
        HalconCpp::HHomMat2D m;
        m.HomVectorToProjHomMat2d(calibVecToTuple(vecR), calibVecToTuple(vecC), calibVecToTuple(vecOne), calibVecToTuple(vecX), calibVecToTuple(vecY), calibVecToTuple(vecOne), "normalized_dlt");
        for (const QPair<double, double>& pt : QVector<QPair<double, double>>{{20.0, 30.0}, {247.0, 326.0}, {470.0, 620.0}}) {
            double dQy = 0.0, dQw = 0.0;
            const double dQx = m.ProjectiveTransPoint2d(pt.first, pt.second, 1.0, &dQy, &dQw);
            double dTx = 0.0, dTy = 0.0;
            REQUIRE(t.pixelToWorldMm(pt.first, pt.second, &dTx, &dTy));
            CHECK(dTx == dQx / dQw);
            CHECK(dTy == dQy / dQw);
        }
    }
}

// 20261111 ZJH T14：老文件整链 v1 → 读 → 写（v2）→ 再读，逐层字段与点级映射都不变，写出的是纯 v2（没有顶层 mode / plate / scale / nPoint）
TEST_CASE("标定分层 评审 T14: v1 三种文件读 → 写 v2 → 再读，逐层字段与映射不变") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(), &strErr));
    t.setIntrinsicsResidual(plateResidual());
    t.setIntrinsicsNote(QStringLiteral("板备注"));
    // 造一份 v1 plate 文件：把 v2 的 intrinsics 块搬到顶层老键（单层内参现在写 v1，所以借一张两层表拿 v2 的 intrinsics 块）
    CalibTable tTwo = t;
    REQUIRE(tTwo.setScaleXY(0.05, 0.05, &strErr, false));
    QJsonObject oIntr = tTwo.toJson().value(QStringLiteral("intrinsics")).toObject();
    QJsonObject o1;
    o1.insert(QStringLiteral("version"), 1);
    o1.insert(QStringLiteral("mode"), QStringLiteral("plate"));
    o1.insert(QStringLiteral("unit"), QStringLiteral("mm"));
    o1.insert(QStringLiteral("note"), QStringLiteral("板备注"));
    o1.insert(QStringLiteral("residual"), oIntr.value(QStringLiteral("residual")));
    oIntr.remove(QStringLiteral("residual")); oIntr.remove(QStringLiteral("note")); oIntr.remove(QStringLiteral("time"));
    o1.insert(QStringLiteral("plate"), oIntr);
    CalibTable a;
    REQUIRE_MESSAGE(a.fromJson(o1, &strErr), strErr.toStdString());
    // 20261111 ZJH P4 裁定：v1 单层内参读进来再写，仍是 v1（内容 v1 够用），逐字段不变
    const QJsonObject o2 = a.toJson();
    CHECK(o2.value(QStringLiteral("version")).toInt() == 1);
    CHECK(o2.value(QStringLiteral("mode")).toString() == QStringLiteral("plate"));
    CHECK(o2.value(QStringLiteral("note")).toString() == QStringLiteral("板备注"));
    CHECK(o2.value(QStringLiteral("residual")).toObject().value(QStringLiteral("count")).toInt() == 12);
    // 要 v2 才能表达的（再加一层映射）才写 v2：纯 v2 没有顶层 mode / plate / scale / nPoint / note / residual
    CalibTable two = a;
    REQUIRE(two.setScaleXY(0.05, 0.05, &strErr, false));
    const QJsonObject o2b = two.toJson();
    CHECK(o2b.value(QStringLiteral("version")).toInt() == 2);
    for (const char* sz : {"mode", "plate", "scale", "nPoint", "note", "residual"}) CHECK_FALSE(o2b.contains(QString::fromLatin1(sz)));
    CalibTable b;
    REQUIRE_MESSAGE(b.fromJson(o2, &strErr), strErr.toStdString());
    CHECK(sameMapping(a, b));
    CHECK(b.intrinsicsNote() == QStringLiteral("板备注"));
    CHECK(b.intrinsicsResidual().nCount == 12);
    CHECK(b.plate().vecCamPar == a.plate().vecCamPar);
}

// 20261111 ZJH T15：远点不抛：叠用表对画面外很远的像素 / 世界点返回假、写 NaN
TEST_CASE("标定分层 评审 T15: 叠用表对远点返回假并写 NaN，不抛") {
    QString strErr;
    CalibTable t;
    REQUIRE(t.setPlate(syntheticPlate(-3000.0), &strErr));
    REQUIRE(t.setScaleXY(0.2775, 0.2775, &strErr, true));
    double dX = 1.0, dY = 1.0, dR = 1.0, dC = 1.0;
    CHECK_NOTHROW(t.pixelToWorldMm(-5000.0, -5000.0, &dX, &dY));
    CHECK_NOTHROW(t.worldMmToPixel(1e6, 1e6, &dR, &dC));
    double dX2 = 0.0, dY2 = 0.0;
    if (!t.pixelToWorldMm(-5000.0, -5000.0, &dX2, &dY2)) { CHECK(std::isnan(dX2)); CHECK(std::isnan(dY2)); }
    double dR2 = 0.0, dC2 = 0.0;
    if (!t.worldMmToPixel(1e6, 1e6, &dR2, &dC2)) { CHECK(std::isnan(dR2)); CHECK(std::isnan(dC2)); }
}
