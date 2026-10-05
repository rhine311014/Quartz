// 20261005 ZJH BetterVision 对位复刻 P1-1：角度规范化与旋转约定的规格用例（S-NUM-01、S-NUM-02、S-NUM-04）。
// 数值取自 docs/reference/bettervision/10-复刻规格与缺陷清单.md §3.1、09 章 §9.15 与 notes/gap-01.md 样例表
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR、出厂样例标定数据（全部对位用例共用一份）
#include "AlignAngle.h"
#include <cmath>   // std::fabs
#include <random>  // std::mt19937：值域性质的随机抽样

using namespace quartz::align;

TEST_CASE("S-NUM-01 旋转约定：R(8°)(−11.769330, 3.252974) 减原向量 = (−0.3382, −1.6696)，θ>0 在 Y 向下的台面上是顺时针") {
    const Vec2 vMark{-11.769330, 3.252974};  // 20261005 ZJH 出厂样例 B（XML 存档值）
    const Vec2 vRot = rotateDeg(vMark, 8.0);  // 20261005 ZJH R(8°)·B
    ALIGN_CHECK_NEAR(vRot.dX - vMark.dX, -0.3382, 1e-4);  // 20261005 ZJH 规格 ±1e-4
    ALIGN_CHECK_NEAR(vRot.dY - vMark.dY, -1.6696, 1e-4);
    // 20261005 ZJH R(90°)(1,0) = (0,1)：X 右转到 Y 下，屏幕上看是顺时针（02 §2.0.3 裁定 #6）
    const Vec2 vQuarter = rotateDeg(Vec2{1.0, 0.0}, 90.0);
    ALIGN_CHECK_NEAR(vQuarter.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(vQuarter.dY, 1.0, 1e-12);
    // 20261005 ZJH 绕中心转再平移：p' = R(θ)(p−c)+c+t（AB:109-121）
    const Vec2 vRs = rotateShiftDeg(Vec2{2.0, 1.0}, 90.0, Vec2{0.5, -0.5}, Vec2{1.0, 1.0});
    ALIGN_CHECK_NEAR(vRs.dX, 1.0 + 0.5, 1e-12);   // 20261005 ZJH (1,0) 转 90° 得 (0,1)，+c=(1,2)，+t=(1.5,1.5)
    ALIGN_CHECK_NEAR(vRs.dY, 2.0 - 0.5, 1e-12);
    // 20261005 ZJH 沿角平移：p' = p + R(α)(dx,dy)（AB:124-133）
    const Vec2 vAlong = shiftAlongAngleDeg(Vec2{10.0, 20.0}, 90.0, Vec2{1.0, 0.0});
    ALIGN_CHECK_NEAR(vAlong.dX, 10.0, 1e-12);
    ALIGN_CHECK_NEAR(vAlong.dY, 21.0, 1e-12);
}

TEST_CASE("S-NUM-01 方向角口径：lineAngle 与 angleBetween 的值域是 (−180°, 180°]（scLine::GetRotation），与 SignedNorm 端点相反") {
    CHECK(lineAngleDeg(Vec2{0.0, 0.0}, Vec2{-1.0, 0.0}) == 180.0);   // 20261005 ZJH 正左：+180，不是 −180
    CHECK(lineAngleDeg(Vec2{0.0, 0.0}, Vec2{-1.0, -0.0}) == 180.0);  // 20261005 ZJH −0 的 y 分量也归 +180
    ALIGN_CHECK_NEAR(lineAngleDeg(Vec2{0.0, 0.0}, Vec2{0.0, 1.0}), 90.0, 1e-12);   // 20261005 ZJH 正下 = +90°（顺时针）
    ALIGN_CHECK_NEAR(lineAngleDeg(Vec2{1.0, 1.0}, Vec2{2.0, 0.0}), -45.0, 1e-12);  // 20261005 ZJH 右上 = −45°
    CHECK(angleBetweenDeg(Vec2{1.0, 0.0}, Vec2{-1.0, 0.0}) == 180.0);  // 20261005 ZJH 正好反向：+180
    ALIGN_CHECK_NEAR(angleBetweenDeg(Vec2{1.0, 0.0}, Vec2{0.0, 1.0}), 90.0, 1e-12);   // 20261005 ZJH u→v 有向角
    ALIGN_CHECK_NEAR(angleBetweenDeg(Vec2{0.0, 1.0}, Vec2{1.0, 0.0}), -90.0, 1e-12);  // 20261005 ZJH 反过来取负
    CHECK(signedNormDeg(lineAngleDeg(Vec2{0.0, 0.0}, Vec2{-1.0, 0.0})) == -180.0);  // 20261005 ZJH 两套口径在 ±180 处符号相反
}

TEST_CASE("S-NUM-02 角度规范化端点（度）：SignedNorm(180)=(−180)=(540)=−180；SignedNormMod180(90)=(−90)=−90、(135)=−45；NormMod180(180)=0；Norm(360)=0、Norm(−45)=315") {
    CHECK(signedNormDeg(180.0) == -180.0);   // 20261005 ZJH [−180,180) 右端开
    CHECK(signedNormDeg(-180.0) == -180.0);  // 20261005 ZJH 左端闭
    CHECK(signedNormDeg(540.0) == -180.0);   // 20261005 ZJH 多一圈
    CHECK(signedNormMod180Deg(90.0) == -90.0);   // 20261005 ZJH [−90,90) 右端开
    CHECK(signedNormMod180Deg(-90.0) == -90.0);  // 20261005 ZJH 左端闭
    CHECK(signedNormMod180Deg(135.0) == -45.0);  // 20261005 ZJH 模 180 折叠
    CHECK(normMod180Deg(180.0) == 0.0);          // 20261005 ZJH [0,180) 右端开
    CHECK(normDeg(360.0) == 0.0);                // 20261005 ZJH [0,360) 右端开
    CHECK(normDeg(-45.0) == 315.0);              // 20261005 ZJH 负角折到正区间
    // 20261005 ZJH 极小负数：θ+360 舍入成 360 时必须归 0（兜底分支）
    CHECK(normDeg(-1e-20) == 0.0);
    // 20261005 ZJH 值域性质：任意角折叠后落在半开区间内且与原角模周期相等
    std::mt19937 rng(20261005u);                                    // 20261005 ZJH 固定种子，结果可复现
    std::uniform_real_distribution<double> dist(-1000.0, 1000.0);  // 20261005 ZJH ±1000° 均匀抽样
    // 20261005 ZJH 抽 2000 个角
    for (int i = 0; i < 2000; ++i) {
        const double dDeg = dist(rng);              // 20261005 ZJH 原角
        const double dSn = signedNormDeg(dDeg);     // 20261005 ZJH [−180,180)
        const double dSn90 = signedNormMod180Deg(dDeg);  // 20261005 ZJH [−90,90)
        const double dN180 = normMod180Deg(dDeg);   // 20261005 ZJH [0,180)
        const double dN = normDeg(dDeg);            // 20261005 ZJH [0,360)
        INFO("deg=", dDeg);
        CHECK((dSn >= -180.0 && dSn < 180.0));
        CHECK((dSn90 >= -90.0 && dSn90 < 90.0));
        CHECK((dN180 >= 0.0 && dN180 < 180.0));
        CHECK((dN >= 0.0 && dN < 360.0));
        ALIGN_CHECK_NEAR(normDeg(dSn - dDeg), 0.0, 1e-9);  // 20261005 ZJH 与原角同余（差是 360 的整数倍）
    }
}

TEST_CASE("S-NUM-02 角度规范化端点（弧度）与 gap-01 样例表：SignedNorm(π)=−π、NormMod180(π)=0、Norm(2π)=0、Norm(−π/4)=7π/4") {
    CHECK(signedNormRad(kPi) == -kPi);   // 20261005 ZJH π+π=2π 精确，取模得 0，移回 −π
    CHECK(signedNormRad(-kPi) == -kPi);  // 20261005 ZJH 左端闭
    ALIGN_CHECK_NEAR(signedNormRad(3.0 * kPi), -kPi, 1e-12);          // 20261005 ZJH 多一圈
    ALIGN_CHECK_NEAR(signedNormMod180Rad(0.5 * kPi), -0.5 * kPi, 1e-12);   // 20261005 ZJH [−π/2,π/2) 右端开
    ALIGN_CHECK_NEAR(signedNormMod180Rad(-0.5 * kPi), -0.5 * kPi, 1e-12);  // 20261005 ZJH 左端闭
    ALIGN_CHECK_NEAR(signedNormMod180Rad(0.75 * kPi), -0.25 * kPi, 1e-12);  // 20261005 ZJH 135° → −45°
    CHECK(normMod180Rad(kPi) == 0.0);  // 20261005 ZJH [0,π) 右端开
    CHECK(normRad(2.0 * kPi) == 0.0);  // 20261005 ZJH [0,2π) 右端开
    // 20261005 ZJH gap-01 样例表（θ → Norm / NormMod180）
    struct Row {
        double dTheta;     // 20261005 ZJH 原值（弧度）
        double dNorm;      // 20261005 ZJH Norm 期望
        double dNorm180;   // 20261005 ZJH NormMod180 期望
    };
    const Row arrRows[] = {
        {0.0, 0.0, 0.0},
        {0.25 * kPi, 0.25 * kPi, 0.25 * kPi},
        {kPi, kPi, 0.0},
        {1.5 * kPi, 1.5 * kPi, 0.5 * kPi},
        {2.0 * kPi, 0.0, 0.0},
        {-0.25 * kPi, 1.75 * kPi, 0.75 * kPi},
        {-kPi, kPi, 0.0},
        {2.5 * kPi, 0.5 * kPi, 0.5 * kPi},
    };
    // 20261005 ZJH 逐行比对
    for (const Row& row : arrRows) {
        INFO("theta=", row.dTheta);
        ALIGN_CHECK_NEAR(normRad(row.dTheta), row.dNorm, 1e-12);
        ALIGN_CHECK_NEAR(normMod180Rad(row.dTheta), row.dNorm180, 1e-12);
    }
    // 20261005 ZJH 度 / 弧度互换
    ALIGN_CHECK_NEAR(radToDeg(degToRad(37.5)), 37.5, 1e-12);
    ALIGN_CHECK_NEAR(degToRad(180.0), kPi, 1e-15);
}

TEST_CASE("S-NUM-04 HALCON 角度换算 θ_BV = −φ_HALCON：图像绕参考点顺时针转 5°（HALCON 给 −5° 弧度）→ 输出 +5") {
    ALIGN_CHECK_NEAR(bvDegFromHalconRad(degToRad(-5.0)), 5.0, 1e-12);   // 20261005 ZJH 顺时针 5°
    ALIGN_CHECK_NEAR(bvDegFromHalconRad(degToRad(5.0)), -5.0, 1e-12);   // 20261005 ZJH 逆时针 5°
    ALIGN_CHECK_NEAR(bvDegFromHalconRad(0.0), 0.0, 1e-15);              // 20261005 ZJH 零角不变
}
