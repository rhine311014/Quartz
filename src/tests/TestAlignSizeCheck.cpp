// 20261006 ZJH BetterVision 对位复刻 P2-2b：尺寸复核纯数学（S-IN-04、04 §8.3、K-24、X-47）的规格用例。
// 期望值按 04 §8.3 的边编号与判据手算（勾股数取整，结果精确）。
#include <doctest/doctest.h>
#include "AlignSizeCheck.h"
#include <cmath>
#include <vector>

using namespace quartz::align;

TEST_CASE("S-IN-04 尺寸复核 2 点：一条边 |01|") {
    SizeCheckEdges e;
    REQUIRE(sizeCheckEdges({Vec2{0.0, 0.0}, Vec2{3.0, 4.0}}, false, 0, &e));
    CHECK(e.nCount == 1);
    CHECK(e.arrValue[0] == doctest::Approx(5.0));
    CHECK(e.arrValue[1] == 0.0);   // 20261006 ZJH 多余项为 0（BV 写 NewTargetDis1..5 = 0）
}

TEST_CASE("S-IN-04 尺寸复核 3 点：[|01|, |02|, |12|]") {
    SizeCheckEdges e;
    REQUIRE(sizeCheckEdges({Vec2{0.0, 0.0}, Vec2{3.0, 4.0}, Vec2{6.0, 0.0}}, false, 0, &e));
    CHECK(e.nCount == 3);
    CHECK(e.arrValue[0] == doctest::Approx(5.0));   // 20261006 ZJH |01|
    CHECK(e.arrValue[1] == doctest::Approx(6.0));   // 20261006 ZJH |02|
    CHECK(e.arrValue[2] == doctest::Approx(5.0));   // 20261006 ZJH |12|
}

TEST_CASE("S-IN-04 尺寸复核 4 点（左上、右上、左下、右下）：[|01|, |23|, |02|, |13|]") {
    SizeCheckEdges e;
    REQUIRE(sizeCheckEdges({Vec2{0.0, 0.0}, Vec2{10.0, 0.0}, Vec2{0.0, 5.0}, Vec2{12.0, 5.0}}, false, 0, &e));
    CHECK(e.nCount == 4);
    CHECK(e.arrValue[0] == doctest::Approx(10.0));            // 20261006 ZJH |01| 上边
    CHECK(e.arrValue[1] == doctest::Approx(12.0));            // 20261006 ZJH |23| 下边
    CHECK(e.arrValue[2] == doctest::Approx(5.0));             // 20261006 ZJH |02| 左边
    CHECK(e.arrValue[3] == doctest::Approx(std::sqrt(29.0)));  // 20261006 ZJH |13| 右边（(2,5)）
}

TEST_CASE("S-IN-04 尺寸复核 5 点：不分离只用前 4 点；分离去掉圆位置后按原序排成矩形，圆位置越出 0..4 按不支持") {
    const std::vector<Vec2> vec = {Vec2{0.0, 0.0}, Vec2{10.0, 0.0}, Vec2{50.0, 50.0}, Vec2{0.0, 5.0}, Vec2{10.0, 5.0}};
    SizeCheckEdges e;
    REQUIRE(sizeCheckEdges(vec, false, 2, &e));   // 20261006 ZJH 不分离：前 4 点 (0,0)(10,0)(50,50)(0,5)
    CHECK(e.nCount == 4);
    CHECK(e.arrValue[0] == doctest::Approx(10.0));                       // 20261006 ZJH |01|
    CHECK(e.arrValue[1] == doctest::Approx(std::hypot(50.0, 45.0)));     // 20261006 ZJH |23|
    REQUIRE(sizeCheckEdges(vec, true, 2, &e));    // 20261006 ZJH 分离、圆在位置 2：剩 (0,0)(10,0)(0,5)(10,5)
    CHECK(e.nCount == 4);
    CHECK(e.arrValue[0] == doctest::Approx(10.0));
    CHECK(e.arrValue[1] == doctest::Approx(10.0));
    CHECK(e.arrValue[2] == doctest::Approx(5.0));
    CHECK(e.arrValue[3] == doctest::Approx(5.0));
    CHECK_FALSE(sizeCheckEdges(vec, true, 5, &e));    // 20261006 ZJH 圆位置越界（BV switch 没有这一分支）
    CHECK_FALSE(sizeCheckEdges(vec, true, -1, &e));
}

TEST_CASE("K-24 尺寸复核：点数不在支持表（1 点、6 点、空）返回假，调用方按通过处理") {
    SizeCheckEdges e;
    CHECK_FALSE(sizeCheckEdges({Vec2{0.0, 0.0}}, false, 0, &e));
    CHECK_FALSE(sizeCheckEdges(std::vector<Vec2>(6), false, 0, &e));
    CHECK_FALSE(sizeCheckEdges({}, true, 0, &e));
    CHECK_FALSE(sizeCheckEdges({Vec2{0.0, 0.0}, Vec2{1.0, 0.0}}, false, 0, nullptr));   // 20261006 ZJH 输出为空
}

TEST_CASE("S-IN-04 尺寸复核判定：|d − Std| ≤ Thr 含等号、所有边共用一个阈值；局部检查只判指定的一条") {
    SizeCheckEdges e;
    e.nCount = 4;
    e.arrValue = {10.5, 20.0, 5.0, 5.25, 0.0, 0.0};
    const std::array<double, kSizeCheckMaxEdges> arrStd{10.0, 20.0, 5.0, 5.0, 99.0, 99.0};   // 20261006 ZJH 第 5、6 项不参与（nCount = 4）
    CHECK(sizeCheckPass(e, arrStd, 0.5, -1));        // 20261006 ZJH 差 0.5 恰在阈值上（含等号）
    std::array<bool, kSizeCheckMaxEdges> arrEach{};
    CHECK_FALSE(sizeCheckPass(e, arrStd, 0.4, -1, &arrEach));   // 20261006 ZJH 阈值 0.4：第 1 条超
    CHECK_FALSE(arrEach[0]);
    CHECK(arrEach[1]);
    CHECK(arrEach[3]);                               // 20261006 ZJH 差 0.25 ≤ 0.4
    CHECK(sizeCheckPass(e, arrStd, 0.4, 1));         // 20261006 ZJH 只判第 2 条（码 20）：通过
    CHECK_FALSE(sizeCheckPass(e, arrStd, 0.4, 0));   // 20261006 ZJH 只判第 1 条（码 19）：超
}

TEST_CASE("X-47 尺寸复核角度（修正开关打开时用）：4 点相邻边夹角差规范到 [−180,180)；两位置角 ∠(P1−P0)") {
    SizeCheckEdges e;
    // 20261006 ZJH 矩形：∠01 = 0°、∠13 = 90°、∠23 = 0°、∠02 = 90° → [−90, 90, −90, 90]
    REQUIRE(sizeCheckAngles({Vec2{0.0, 0.0}, Vec2{10.0, 0.0}, Vec2{0.0, 5.0}, Vec2{10.0, 5.0}}, &e));
    CHECK(e.nCount == 4);
    CHECK(e.arrValue[0] == doctest::Approx(-90.0));
    CHECK(e.arrValue[1] == doctest::Approx(90.0));
    CHECK(e.arrValue[2] == doctest::Approx(-90.0));
    CHECK(e.arrValue[3] == doctest::Approx(90.0));
    CHECK_FALSE(sizeCheckAngles({Vec2{0.0, 0.0}, Vec2{1.0, 0.0}}, &e));   // 20261006 ZJH 只支持 4 点
    CHECK(sizeCheckTwoPosAngle(Vec2{0.0, 0.0}, Vec2{1.0, 1.0}) == doctest::Approx(45.0));
    CHECK(sizeCheckTwoPosAngle(Vec2{0.0, 0.0}, Vec2{-1.0, 0.0}) == doctest::Approx(-180.0));   // 20261006 ZJH 180° 规范成 −180°
}
