// 20261026 ZJH P2-d1（设计 docs/superpowers/specs/2026-10-26-quartz-p2d-roi-base-design.md 裁定 P2d-3）：按形状把 ROI 在参考系与这一帧之间换算——
// rect2 / circle 往返精确、与取样那一套同口径；rect1 不转时照 rect1 柄、转了摆成 rect2 柄（方向 = 基准旋转）、写回角度没动精确回 rect1、转过了按外接框写
#include "RoiBase.h"
#include "BaseTransform.h"   // 20261026 ZJH 奇异基准按六元组拼（HALCON 的缩放算子不收 0）
#include "ToolHelpers.h"   // 20261026 ZJH 评审 4：独立对照——工具运行时自己摆框的那一份（placeShapeRoi / placeRect1Roi）
#include "TouchSample.h"   // 20261026 ZJH 对照取样那一套（同口径）
#include <doctest/doctest.h>
#include <cmath>
#include <string>

using namespace quartz::vision;

namespace {

constexpr double kDeg = 3.14159265358979323846 / 180.0;   // 20261026 ZJH 一度

// 20261026 ZJH 基准：绕 (200, 300) 转 dDeg 度、再平移 (dTr, dTc)
HalconCpp::HHomMat2D makeBase(double dDeg, double dTr, double dTc) {
    HalconCpp::HHomMat2D h;
    h.HomMat2dIdentity();
    h = h.HomMat2dRotate(dDeg * kDeg, 200.0, 300.0);
    h = h.HomMat2dTranslate(dTr, dTc);
    return h;
}

QVariantMap rect2(double r, double c, double phi, double l1, double l2) {
    return {{QStringLiteral("row"), r}, {QStringLiteral("col"), c}, {QStringLiteral("phi"), phi}, {QStringLiteral("len1"), l1}, {QStringLiteral("len2"), l2}};
}

QVariantMap rect1(double r1, double c1, double r2, double c2) {
    return {{QStringLiteral("r1"), r1}, {QStringLiteral("c1"), c1}, {QStringLiteral("r2"), r2}, {QStringLiteral("c2"), c2}};
}

// 20261026 ZJH 评审 4：工具参数里的三形状 ROI（字段同斑点 / 浓淡的 ShapeRoi，placeShapeRoi 是模板，同形即可）
struct OracleRoi {
    QString strShape;
    double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;                 // 20261026 ZJH rect1
    double dRow2 = 0, dCol2 = 0, dPhi = 0, dLen1 = 0, dLen2 = 0;   // 20261026 ZJH rect2
    double dRowC = 0, dColC = 0, dRadius = 0;                  // 20261026 ZJH circle
};

// 20261026 ZJH 参数里的框 → 对照结构
OracleRoi oracleOf(const QString& strShape, const QVariantMap& m) {
    OracleRoi o;
    o.strShape = strShape;
    if (strShape == QStringLiteral("rect1")) {
        o.dR1 = m.value(QStringLiteral("r1")).toDouble(); o.dC1 = m.value(QStringLiteral("c1")).toDouble();
        o.dR2 = m.value(QStringLiteral("r2")).toDouble(); o.dC2 = m.value(QStringLiteral("c2")).toDouble();
    } else if (strShape == QStringLiteral("rect2")) {
        o.dRow2 = m.value(QStringLiteral("row")).toDouble(); o.dCol2 = m.value(QStringLiteral("col")).toDouble();
        o.dPhi = m.value(QStringLiteral("phi")).toDouble();
        o.dLen1 = m.value(QStringLiteral("len1")).toDouble(); o.dLen2 = m.value(QStringLiteral("len2")).toDouble();
    } else {
        o.dRowC = m.value(QStringLiteral("row")).toDouble(); o.dColC = m.value(QStringLiteral("col")).toDouble();
        o.dRadius = m.value(QStringLiteral("radius")).toDouble();
    }
    return o;
}

// 20261026 ZJH 角度差按整圈折（差 2π 是同一个方向）
bool phiNear(double a, double b, double dTol = 1e-9) {
    return std::abs(std::remainder(a - b, 2.0 * 3.14159265358979323846)) < dTol;
}

// 20261026 ZJH 两个框的各键相差都在 dTol 以内
bool roiNear(const QVariantMap& a, const QVariantMap& b, double dTol = 1e-6) {
    for (auto it = b.cbegin(); it != b.cend(); ++it) {
        if (!a.contains(it.key())) return false;
        if (std::abs(a.value(it.key()).toDouble() - it.value().toDouble()) > dTol) return false;
    }
    return true;
}

}   // namespace

TEST_CASE("P2-d1 roiFromBase / roiToBase: rect2 and circle go to the frame like touch sampling does and come back exactly under translation plus rotation") {
    const HalconCpp::HHomMat2D h = makeBase(30.0, 12.0, -40.0);   // 20261026 ZJH 转 30°、平移
    const QVariantMap ref2 = rect2(150.0, 260.0, 0.2, 40.0, 8.0);
    const RoiShown shown2 = roiFromBase(QStringLiteral("rect2"), ref2, h);
    CHECK(shown2.strShape == QStringLiteral("rect2"));
    CHECK(roiNear(shown2.roi, touch::touchRoiFromBase(touch::TouchTool::Caliper, ref2, h)));   // 20261026 ZJH 与取样同口径
    CHECK(std::abs(shown2.roi.value(QStringLiteral("phi")).toDouble() - (0.2 + 30.0 * kDeg)) < 1e-9);   // 20261026 ZJH 方向加旋转
    bool bBoxed = true;
    CHECK(roiNear(roiToBase(QStringLiteral("rect2"), shown2, h, &bBoxed), ref2));
    CHECK_FALSE(bBoxed);
    const QVariantMap refC{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("radius"), 25.0}};
    const RoiShown shownC = roiFromBase(QStringLiteral("circle"), refC, h);
    CHECK(roiNear(shownC.roi, touch::touchRoiFromBase(touch::TouchTool::Circle, refC, h)));
    CHECK(roiNear(roiToBase(QStringLiteral("circle"), shownC, h, nullptr), refC));
    // 20261026 ZJH 单位阵：原样
    HalconCpp::HHomMat2D hId;
    hId.HomMat2dIdentity();
    CHECK(roiNear(roiFromBase(QStringLiteral("rect2"), ref2, hId).roi, ref2));
    // 20261026 ZJH 没认得的形状：原样
    const QVariantMap poly{{QStringLiteral("rows"), QVariantList{1.0, 2.0}}};
    CHECK(roiFromBase(QStringLiteral("polygon"), poly, h).roi == poly);
    CHECK(roiToBase(QStringLiteral("polygon"), RoiShown{QStringLiteral("polygon"), poly}, h, nullptr) == poly);
}

TEST_CASE("P2-d1 rect1: a base without rotation keeps rect1 handles and round-trips; a rotated base shows the runtime rotated box as rect2 and comes back to the same rect1; a box the user turned is written as its bounding box and says so") {
    const QVariantMap ref1 = rect1(100.0, 200.0, 140.0, 300.0);   // 20261026 ZJH 参考系的正框：中心 (120, 250)、半宽 50、半高 20
    // 20261026 ZJH 只平移：照 rect1 柄、平移过去、往返精确
    const HalconCpp::HHomMat2D hT = makeBase(0.0, 15.0, -25.0);
    const RoiShown shownT = roiFromBase(QStringLiteral("rect1"), ref1, hT);
    CHECK(shownT.strShape == QStringLiteral("rect1"));
    CHECK(roiNear(shownT.roi, rect1(115.0, 175.0, 155.0, 275.0)));
    bool bBoxed = true;
    CHECK(roiNear(roiToBase(QStringLiteral("rect1"), shownT, hT, &bBoxed), ref1));
    CHECK_FALSE(bBoxed);
    // 20261026 ZJH 转 25°：摆成 rect2（方向 = 25°、半长 50、半宽 20：运行时 placeRect1Roi 折成的那个转框）
    const HalconCpp::HHomMat2D hR = makeBase(25.0, 5.0, 8.0);
    const RoiShown shownR = roiFromBase(QStringLiteral("rect1"), ref1, hR);
    CHECK(shownR.strShape == QStringLiteral("rect2"));
    CHECK(std::abs(shownR.roi.value(QStringLiteral("phi")).toDouble() - 25.0 * kDeg) < 1e-9);
    CHECK(std::abs(shownR.roi.value(QStringLiteral("len1")).toDouble() - 50.0) < 1e-6);
    CHECK(std::abs(shownR.roi.value(QStringLiteral("len2")).toDouble() - 20.0) < 1e-6);
    CHECK(roiNear(roiToBase(QStringLiteral("rect1"), shownR, hR, &bBoxed), ref1));   // 20261026 ZJH 柄没转：精确回 rect1
    CHECK_FALSE(bBoxed);
    // 20261026 ZJH 柄只挪了位置：中心跟着动、仍是正框
    RoiShown moved = shownR;
    moved.roi.insert(QStringLiteral("row"), shownR.roi.value(QStringLiteral("row")).toDouble() + 3.0);
    const QVariantMap backMoved = roiToBase(QStringLiteral("rect1"), moved, hR, &bBoxed);
    CHECK_FALSE(bBoxed);
    CHECK(std::abs((backMoved.value(QStringLiteral("c2")).toDouble() - backMoved.value(QStringLiteral("c1")).toDouble()) - 100.0) < 1e-6);   // 20261026 ZJH 宽没变
    // 20261026 ZJH 柄转了 90°：长宽对调还是正框
    RoiShown turned90 = shownR;
    turned90.roi.insert(QStringLiteral("phi"), 25.0 * kDeg + 90.0 * kDeg);
    turned90.roi.insert(QStringLiteral("len1"), 20.0);
    turned90.roi.insert(QStringLiteral("len2"), 50.0);
    CHECK(roiNear(roiToBase(QStringLiteral("rect1"), turned90, hR, &bBoxed), ref1));
    CHECK_FALSE(bBoxed);
    // 20261026 ZJH 柄被转了 10°：按参考系外接框写、说一声
    RoiShown turned = shownR;
    turned.roi.insert(QStringLiteral("phi"), 35.0 * kDeg);
    const QVariantMap boxed = roiToBase(QStringLiteral("rect1"), turned, hR, &bBoxed);
    CHECK(bBoxed);
    const double dHalfW = 50.0 * std::cos(10.0 * kDeg) + 20.0 * std::sin(10.0 * kDeg);   // 20261026 ZJH 外接半宽
    CHECK(std::abs((boxed.value(QStringLiteral("c2")).toDouble() - boxed.value(QStringLiteral("c1")).toDouble()) - 2.0 * dHalfW) < 1e-6);
    // 20261026 ZJH 基准转了、图上新画了一个正框：按能盖住它的转框写、说一声（宽 = 半宽·cos + 半高·sin 的两倍）
    const RoiShown drawnAxis{QStringLiteral("rect1"), rect1(100.0, 200.0, 140.0, 300.0)};
    const QVariantMap covered = roiToBase(QStringLiteral("rect1"), drawnAxis, hR, &bBoxed);
    CHECK(bBoxed);
    const double dCovW = 50.0 * std::cos(25.0 * kDeg) + 20.0 * std::sin(25.0 * kDeg);
    CHECK(std::abs((covered.value(QStringLiteral("c2")).toDouble() - covered.value(QStringLiteral("c1")).toDouble()) - 2.0 * dCovW) < 1e-6);
    // 20261026 ZJH 参数是 rect2：柄怎么转都照转框写回
    CHECK(roiNear(roiToBase(QStringLiteral("rect2"), turned, hR, &bBoxed), rect2(120.0, 250.0, 10.0 * kDeg, 50.0, 20.0)));
    CHECK_FALSE(bBoxed);
}

namespace {

// 20261026 ZJH 评审 5：基准 = 先绕 (200, 300) 按 (dSr, dSc) 缩放、再转 dDeg 度、再平移（缩放在旋转之前：长宽沿参考系的轴缩）
HalconCpp::HHomMat2D makeScaledBase(double dSr, double dSc, double dDeg, double dTr, double dTc) {
    HalconCpp::HHomMat2D h;
    h.HomMat2dIdentity();
    h = h.HomMat2dScale(dSr, dSc, 200.0, 300.0);
    h = h.HomMat2dRotate(dDeg * kDeg, 200.0, 300.0);
    h = h.HomMat2dTranslate(dTr, dTc);
    return h;
}

// 20261026 ZJH 图上的 rect2 与对照摆出来的转框一致（方向按整圈折）
bool rect2MatchesPlaced(const QVariantMap& shown, const quartz::tools::PlacedShape& p) {
    return std::abs(shown.value(QStringLiteral("row")).toDouble() - p.dRow) < 1e-6 && std::abs(shown.value(QStringLiteral("col")).toDouble() - p.dCol) < 1e-6
        && phiNear(shown.value(QStringLiteral("phi")).toDouble(), p.dPhi) && std::abs(shown.value(QStringLiteral("len1")).toDouble() - p.dLen1) < 1e-6
        && std::abs(shown.value(QStringLiteral("len2")).toDouble() - p.dLen2) < 1e-6;
}

}   // namespace

TEST_CASE("P2-d1 roiFromBase puts every shape where the tool itself puts it (placeShapeRoi / placeRect1Roi) under rotation, uniform and anisotropic scale, negative and half-turn angles, and roiToBase brings it back") {
    struct B { const char* szName; HalconCpp::HHomMat2D h; };
    const B arrBases[] = {
        {"rot30", makeScaledBase(1.0, 1.0, 30.0, 12.0, -40.0)},
        {"scale2-rot30", makeScaledBase(2.0, 2.0, 30.0, 5.0, 7.0)},
        {"aniso", makeScaledBase(2.0, 0.5, 0.0, 3.0, -4.0)},
        {"aniso-rot20", makeScaledBase(2.0, 0.5, 20.0, 0.0, 9.0)},
        {"neg30", makeScaledBase(1.0, 1.0, -30.0, -6.0, 11.0)},
        {"half-turn", makeScaledBase(1.0, 1.0, 180.0, 2.0, 2.0)},
    };
    const QVariantMap arrRect2[] = {rect2(150.0, 260.0, 0.2, 40.0, 8.0), rect2(150.0, 260.0, -3.14159265358979323846 / 2.0, 30.0, 6.0),
                                    rect2(150.0, 260.0, 3.14159265358979323846, 25.0, 9.0)};
    const QVariantMap ref1 = rect1(100.0, 200.0, 140.0, 300.0);
    const QVariantMap refC{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("radius"), 25.0}};
    for (const B& b : arrBases) {
        INFO(std::string(b.szName));   // 20261026 ZJH const char* 会被打成地址（doctest）
        bool bBoxed = true;
        for (const QVariantMap& ref2 : arrRect2) {   // 20261026 ZJH 转框：方向 0.2 / −90° / 180°
            const RoiShown shown = roiFromBase(QStringLiteral("rect2"), ref2, b.h);
            CHECK(rect2MatchesPlaced(shown.roi, quartz::tools::placeShapeRoi(oracleOf(QStringLiteral("rect2"), ref2), b.h)));
            const QVariantMap back = roiToBase(QStringLiteral("rect2"), shown, b.h, &bBoxed);
            CHECK(roiNear(back, QVariantMap{{QStringLiteral("row"), ref2.value(QStringLiteral("row"))}, {QStringLiteral("col"), ref2.value(QStringLiteral("col"))},
                                            {QStringLiteral("len1"), ref2.value(QStringLiteral("len1"))}, {QStringLiteral("len2"), ref2.value(QStringLiteral("len2"))}}));
            CHECK(phiNear(back.value(QStringLiteral("phi")).toDouble(), ref2.value(QStringLiteral("phi")).toDouble()));
            CHECK_FALSE(bBoxed);
        }
        {   // 20261026 ZJH 圆：中心 + 等效半径
            const RoiShown shown = roiFromBase(QStringLiteral("circle"), refC, b.h);
            const quartz::tools::PlacedShape p = quartz::tools::placeShapeRoi(oracleOf(QStringLiteral("circle"), refC), b.h);
            CHECK(roiNear(shown.roi, QVariantMap{{QStringLiteral("row"), p.dRow}, {QStringLiteral("col"), p.dCol}, {QStringLiteral("radius"), p.dRadius}}));
            CHECK(roiNear(roiToBase(QStringLiteral("circle"), shown, b.h, nullptr), refC));
        }
        {   // 20261026 ZJH 正框：工具摆成的转框（两份对照一致）；不转 / 转半圈照 rect1 柄、别的摆 rect2 柄
            const RoiShown shown = roiFromBase(QStringLiteral("rect1"), ref1, b.h);
            const quartz::tools::PlacedShape p = quartz::tools::placeShapeRoi(oracleOf(QStringLiteral("rect1"), ref1), b.h);
            const quartz::tools::PlacedRect pr = quartz::tools::placeRect1Roi(oracleOf(QStringLiteral("rect1"), ref1), b.h);
            CHECK(std::abs(pr.dLen1 - p.dLen1) < 1e-9);
            CHECK(phiNear(pr.dPhi, p.dPhi));
            if (shown.strShape == QStringLiteral("rect1")) {
                CHECK(phiNear(std::remainder(p.dPhi, 3.14159265358979323846), 0.0, kRoiRect1RotTolRad));   // 20261026 ZJH 只在不转 / 转半圈时
                CHECK(roiNear(shown.roi, rect1(p.dRow - p.dLen2, p.dCol - p.dLen1, p.dRow + p.dLen2, p.dCol + p.dLen1)));
            } else {
                CHECK(rect2MatchesPlaced(shown.roi, p));
            }
            CHECK(roiNear(roiToBase(QStringLiteral("rect1"), shown, b.h, &bBoxed), ref1));
            CHECK_FALSE(bBoxed);
        }
    }
    // 20261026 ZJH 半圈的基准：正框还是正框（转 180° 的矩形与原来同一块）
    CHECK(roiFromBase(QStringLiteral("rect1"), ref1, makeScaledBase(1.0, 1.0, 180.0, 0.0, 0.0)).strShape == QStringLiteral("rect1"));
    CHECK(roiFromBase(QStringLiteral("rect1"), ref1, makeScaledBase(1.0, 1.0, -30.0, 0.0, 0.0)).strShape == QStringLiteral("rect2"));
}

TEST_CASE("P2-d1 rect1 rotation tolerance edges, a rect2 angle a full turn off comes back folded, a 90 degree turn the other way swaps, and an unknown shape under a singular base passes through") {
    const QVariantMap ref1 = rect1(100.0, 200.0, 140.0, 300.0);
    bool bBoxed = true;
    // 20261026 ZJH 容差 0.05°：0.04° 照 rect1 柄、写回精确；0.06° 摆 rect2
    const HalconCpp::HHomMat2D hIn = makeBase(0.04, 0.0, 0.0);
    const HalconCpp::HHomMat2D hOut = makeBase(0.06, 0.0, 0.0);
    CHECK(roiFromBase(QStringLiteral("rect1"), ref1, hIn).strShape == QStringLiteral("rect1"));
    CHECK(roiFromBase(QStringLiteral("rect1"), ref1, hOut).strShape == QStringLiteral("rect2"));
    // 20261026 ZJH 差一点到半圈（±179.99°）：折半圈后只差 0.01°，仍照 rect1 柄（两头的折法各管一边）
    CHECK(roiFromBase(QStringLiteral("rect1"), ref1, makeBase(179.99, 0.0, 0.0)).strShape == QStringLiteral("rect1"));
    CHECK(roiFromBase(QStringLiteral("rect1"), ref1, makeBase(-179.99, 0.0, 0.0)).strShape == QStringLiteral("rect1"));
    // 20261026 ZJH 图上新画的正框：0.04° 的基准下精确、不标；0.06° 下按外接写、标
    const RoiShown drawn{QStringLiteral("rect1"), rect1(100.0, 200.0, 140.0, 300.0)};
    roiToBase(QStringLiteral("rect1"), drawn, hIn, &bBoxed);
    CHECK_FALSE(bBoxed);
    roiToBase(QStringLiteral("rect1"), drawn, hOut, &bBoxed);
    CHECK(bBoxed);
    // 20261026 ZJH 柄差一点没转（0.04°）还算正、差 0.06° 就按外接
    const HalconCpp::HHomMat2D hR = makeBase(25.0, 0.0, 0.0);
    RoiShown shown = roiFromBase(QStringLiteral("rect1"), ref1, hR);
    shown.roi.insert(QStringLiteral("phi"), 25.04 * kDeg);
    roiToBase(QStringLiteral("rect1"), shown, hR, &bBoxed);
    CHECK_FALSE(bBoxed);
    shown.roi.insert(QStringLiteral("phi"), 25.06 * kDeg);
    roiToBase(QStringLiteral("rect1"), shown, hR, &bBoxed);
    CHECK(bBoxed);
    // 20261026 ZJH 柄反着转了 90°：长宽对调还是正框
    shown.roi.insert(QStringLiteral("phi"), 25.0 * kDeg - 90.0 * kDeg);
    shown.roi.insert(QStringLiteral("len1"), 20.0);
    shown.roi.insert(QStringLiteral("len2"), 50.0);
    CHECK(roiNear(roiToBase(QStringLiteral("rect1"), shown, hR, &bBoxed), ref1));
    CHECK_FALSE(bBoxed);
    // 20261026 ZJH rect2 柄的角度多了一整圈：写回折到 (−π, π]（同一个框不算变了）
    const QVariantMap ref2 = rect2(150.0, 260.0, 0.2, 40.0, 8.0);
    RoiShown shown2 = roiFromBase(QStringLiteral("rect2"), ref2, hR);
    shown2.roi.insert(QStringLiteral("phi"), shown2.roi.value(QStringLiteral("phi")).toDouble() + 2.0 * 3.14159265358979323846);
    CHECK(std::abs(roiToBase(QStringLiteral("rect2"), shown2, hR, nullptr).value(QStringLiteral("phi")).toDouble() - 0.2) < 1e-9);
    // 20261026 ZJH 奇异基准下没认得的形状：原样、不抛（求逆在认形状之后）
    const HalconCpp::HHomMat2D hSing = quartz::abi::homFromTuple(QVariantList{0.0, 0.0, 0.0, 0.0, 0.0, 0.0});   // 20261026 ZJH 全零：求逆会抛
    const QVariantMap poly{{QStringLiteral("rows"), QVariantList{1.0, 2.0}}};
    CHECK_NOTHROW(roiToBase(QStringLiteral("polygon"), RoiShown{QStringLiteral("polygon"), poly}, hSing, nullptr));
    CHECK(roiBaseShapeKnown(QStringLiteral("rect1")));
    CHECK(roiBaseShapeKnown(QStringLiteral("circle")));
    CHECK_FALSE(roiBaseShapeKnown(QStringLiteral("polygon")));
}
