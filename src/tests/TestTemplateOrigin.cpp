// 20261106 ZJH 现场简化 P2：定位点放到图形中心——框画偏了，中心照样是框里那个形状的中心；掩模盖住的不算；三种框都认；没有边缘交回假
#include <doctest/doctest.h>
#include "TemplateOrigin.h"
#include <HalconCpp.h>
#include <QVariantMap>
#include <cmath>

using namespace quartz::ui;
using namespace HalconCpp;

namespace {
// 20261106 ZJH 白底 500×400，黑色空心方框：外沿行 170–229、列 270–329，框线 4 像素宽——外沿亚像素边缘在 169.5 / 229.5、269.5 / 329.5，中心 (199.5, 299.5)
HImage hollowSquare() {
    HImage img;
    img.GenImageConst("byte", 500, 400);
    img = img.ScaleImage(0.0, 255.0);
    HRegion outer;
    outer.GenRectangle1(170.0, 270.0, 229.0, 329.0);
    HRegion inner;
    inner.GenRectangle1(174.0, 274.0, 225.0, 325.0);
    img = img.PaintRegion(outer, 0.0, "fill");
    img = img.PaintRegion(inner, 255.0, "fill");
    return img;
}
QVariantMap rect1(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
}   // namespace

TEST_CASE("FieldSimplify P2 shape center: an off-centre model box still gives the centre of the shape inside it") {
    double dR = 0.0, dC = 0.0;
    // 20261106 ZJH 框中心 (210, 295)，偏了 (10.5, −4.5)
    REQUIRE(shapeCenterInRoi(hollowSquare(), rect1(150, 230, 270, 360), HRegion(), &dR, &dC));
    CHECK(dR == doctest::Approx(199.5).epsilon(0.002));
    CHECK(dC == doctest::Approx(299.5).epsilon(0.002));
    // 20261106 ZJH 框角点反着给也一样
    REQUIRE(shapeCenterInRoi(hollowSquare(), rect1(270, 360, 150, 230), HRegion(), &dR, &dC));
    CHECK(dR == doctest::Approx(199.5).epsilon(0.002));
    // 20261106 ZJH 旋转矩形框、圆框
    REQUIRE(shapeCenterInRoi(hollowSquare(), {{"row", 205.0}, {"col", 302.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 55.0}}, HRegion(), &dR, &dC));
    CHECK(dC == doctest::Approx(299.5).epsilon(0.002));
    REQUIRE(shapeCenterInRoi(hollowSquare(), {{"row", 205.0}, {"col", 302.0}, {"radius", 70.0}}, HRegion(), &dR, &dC));
    CHECK(dR == doctest::Approx(199.5).epsilon(0.002));
}

TEST_CASE("FieldSimplify P2 shape center: an edge under the mask does not pull the centre; no edges or nothing left after the mask gives false") {
    HImage img = hollowSquare();
    HRegion dot;
    dot.GenCircle(155.0, 240.0, 5.0);   // 20261106 ZJH 框里左上角一个黑点（杂物）
    img = img.PaintRegion(dot, 0.0, "fill");
    double dR = 0.0, dC = 0.0;
    REQUIRE(shapeCenterInRoi(img, rect1(140, 230, 270, 360), HRegion(), &dR, &dC));
    CHECK(std::abs(dR - 199.5) > 3.0);   // 20261106 ZJH 不盖：杂点把外接框拉过去
    HRegion mask;
    mask.GenCircle(155.0, 240.0, 9.0);
    REQUIRE(shapeCenterInRoi(img, rect1(140, 230, 270, 360), mask, &dR, &dC));
    CHECK(dR == doctest::Approx(199.5).epsilon(0.002));   // 20261106 ZJH 盖住：回到方框中心
    CHECK(dC == doctest::Approx(299.5).epsilon(0.002));
    // 20261106 ZJH 白图：没有边缘
    HImage blank;
    blank.GenImageConst("byte", 500, 400);
    CHECK_FALSE(shapeCenterInRoi(blank, rect1(150, 230, 270, 360), HRegion(), &dR, &dC));
    // 20261106 ZJH 掩模盖住整个框
    HRegion all;
    all.GenRectangle1(0.0, 0.0, 399.0, 499.0);
    CHECK_FALSE(shapeCenterInRoi(img, rect1(150, 230, 270, 360), all, &dR, &dC));
    // 20261106 ZJH 认不出的框 / 没有图
    CHECK_FALSE(shapeCenterInRoi(img, QVariantMap(), HRegion(), &dR, &dC));
    CHECK_FALSE(shapeCenterInRoi(HImage(), rect1(150, 230, 270, 360), HRegion(), &dR, &dC));
}
