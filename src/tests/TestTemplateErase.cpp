// 20261026 ZJH P2-t5（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-7）：点选擦边——
// 离点击最近的那条轮廓；短的（≤ 60 px）整条、长的点击处沿弧长两边各 30 px；那一段膨胀 5 px 成带；参考轮廓按训练域重心 + 原点偏移摆到参考图上
#include <doctest/doctest.h>
#include "TemplateErase.h"

#include <HalconCpp.h>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <cmath>

using namespace quartz::ui;

namespace {
// 20261026 ZJH 一条横线：行 dRow，列 dC0 起每 1 px 一点、共 n 个点
QVector<QPointF> hLine(double dRow, double dC0, int n) {
    QVector<QPointF> v;
    for (int i = 0; i < n; ++i) v.push_back(QPointF(dC0 + i, dRow));
    return v;
}
}   // namespace

TEST_CASE("P2-t5 erase: the nearest contour point, a short contour goes whole, a long one loses only 30 px either side of the click") {
    const QVector<QVector<QPointF>> contours{hLine(50.0, 0.0, 201), hLine(120.0, 300.0, 41)};
    int nC = -1, nI = -1;
    double dDist = 0.0;
    REQUIRE(nearestContourPoint(contours, 53.0, 100.0, &nC, &nI, &dDist));
    CHECK(nC == 0);
    CHECK(nI == 100);
    CHECK(dDist == doctest::Approx(3.0));
    REQUIRE(nearestContourPoint(contours, 121.0, 320.0, &nC, &nI, &dDist));
    CHECK(nC == 1);
    CHECK_FALSE(nearestContourPoint({}, 0.0, 0.0, &nC, &nI, &dDist));
    bool bWhole = true;
    const QVector<QPointF> seg = contourSegmentAround(contours.at(0), 100, kEraseHalfLen, kEraseShortLen, &bWhole);
    CHECK_FALSE(bWhole);
    CHECK(seg.size() == 61);                                  // 20261026 ZJH 70..130
    CHECK(seg.first().x() == doctest::Approx(70.0));
    CHECK(seg.last().x() == doctest::Approx(130.0));
    CHECK(polylineLength(seg) == doctest::Approx(60.0));
    // 20261026 ZJH 点在端头：只往里走
    const QVector<QPointF> segEnd = contourSegmentAround(contours.at(0), 0, kEraseHalfLen, kEraseShortLen, &bWhole);
    CHECK(segEnd.first().x() == doctest::Approx(0.0));
    CHECK(segEnd.last().x() == doctest::Approx(30.0));
    // 20261026 ZJH 40 px 的短边：整条
    const QVector<QPointF> segShort = contourSegmentAround(contours.at(1), 20, kEraseHalfLen, kEraseShortLen, &bWhole);
    CHECK(bWhole);
    CHECK(segShort.size() == 41);
    CHECK(contourSegmentAround(contours.at(0), 999, kEraseHalfLen, kEraseShortLen, &bWhole).isEmpty());   // 20261026 ZJH 下标不对
}

TEST_CASE("P2-t5 erase: the band covers the segment 5 px either side and nothing far away; reference contours are placed at centroid plus origin") {
    const QVector<QPointF> seg = hLine(50.0, 70.0, 61);
    const HalconCpp::HRegion band = eraseBandOf(seg, kEraseBand);
    REQUIRE(band.IsInitialized());
    CHECK(band.TestRegionPoint(54, 100));         // 20261026 ZJH 线下 4 px：在带里
    CHECK(band.TestRegionPoint(46, 70));          // 20261026 ZJH 端头上 4 px
    CHECK_FALSE(band.TestRegionPoint(58, 100));   // 20261026 ZJH 8 px：不在
    CHECK_FALSE(band.TestRegionPoint(50, 20));    // 20261026 ZJH 段外的同一条线：不在
    CHECK_FALSE(eraseBandOf(QVector<QPointF>{QPointF(1.0, 1.0)}, kEraseBand).IsInitialized());
    // 20261026 ZJH 参考轮廓：模型坐标系里的线 + 重心 (10, 20) + 原点偏移 (1, 2) → 参考图上平移 (11, 22)
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strStem = tmp.path() + QStringLiteral("/m.ref");
    HalconCpp::HXLDCont cont;
    cont.GenContourPolygonXld(HalconCpp::HTuple(0.0).Append(0.0), HalconCpp::HTuple(0.0).Append(30.0));
    cont.WriteObject((strStem + QStringLiteral(".contours.hobj")).toStdString().c_str());
    {
        QFile f(strStem + QStringLiteral(".model.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("domainCentroidRow"), 10.0}, {QStringLiteral("domainCentroidCol"), 20.0},
                                          {QStringLiteral("originRow"), 1.0}, {QStringLiteral("originCol"), 2.0}, {QStringLiteral("roi"), QJsonObject()}}).toJson());
    }
    const QVector<QVector<QPointF>> pts = loadReferenceContourPoints(strStem);
    REQUIRE(pts.size() == 1);
    REQUIRE(pts.at(0).size() == 2);
    CHECK(pts.at(0).at(0).y() == doctest::Approx(11.0));
    CHECK(pts.at(0).at(0).x() == doctest::Approx(22.0));
    CHECK(pts.at(0).at(1).x() == doctest::Approx(52.0));
    CHECK(loadReferenceContourPoints(tmp.path() + QStringLiteral("/none")).isEmpty());
}
