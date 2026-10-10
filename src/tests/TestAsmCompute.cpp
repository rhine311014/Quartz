// 20261010 ZJH Q1-8 装配计算核心（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.2、裁定 Q1-e）的规格用例。
//
// 压舱的三条：
//   ① 算对：虚拟场景（真标定）里任意放偏的对象，按算出的目标轴位 A 摆平台后与目标重合——N = 1（单点 + 角度）、2、4（solveAlign）、6（刚体最小二乘）；
//      目标拍照轴位与对象拍照轴位不同时也对（目标轴修正）；
//   ② 点名的失败：没有标定 / 标定无效、Mark 没定位成功、两侧点数或点号对不上、平台不是 XYD、N = 1 或 N > 5 却有补偿偏置；
//   ③ 超限判平台偏差 C（上下限各自、严格不等）。
// 「与 AlignEngine FACO 逐位相同」在 Q1-10 用真 AlignEngine 比，不在这里重抄一遍那串调用。
#include <doctest/doctest.h>
#include "AsmCompute.h"      // 被测
#include "AsmTestSupport.h"  // 虚拟场景
#include <QString>
#include <string>

using namespace quartz::assembly;
using quartz::align::Axis3;
using quartz::test::AsmVirtualScene;

namespace {

// 20261010 ZJH 按场景造计算输入：目标在 axisTar 拍、对象在 axisObj 拍
AsmComputeIn inputOf(AsmVirtualScene& sc, int nPoints, const Axis3& axisTar, const Axis3& axisObj) {
    AsmComputeIn in;
    in.limit.dMaxX = in.limit.dMaxY = in.limit.dMaxD = 50.0;     // 20261010 ZJH 超限放宽（本组用例不测超限）
    in.limit.dMinX = in.limit.dMinY = in.limit.dMinD = -50.0;
    for (int p = 1; p <= nPoints; ++p) {
        for (bool bTarget : {true, false}) {
            AsmPointIn pt;
            pt.nPoint = p;
            pt.bValid = true;
            pt.axis = bTarget ? axisTar : axisObj;
            double dX = 0, dY = 0, dDeg = 0;
            sc.markPixel(p, p, bTarget, pt.axis, &dX, &dY, &dDeg);
            pt.img.vPos = quartz::align::Vec2{dX, dY};
            pt.img.dAngle = dDeg;
            pt.calib = sc.trueCalib(p, Axis3{});   // 20261010 ZJH 在轴位 0 标的
            pt.strPosition = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
            (bTarget ? in.vecTargets : in.vecObjects).push_back(pt);
        }
    }
    return in;
}

}   // namespace

TEST_CASE("Q1-8 计算: N = 1 / 2 / 4 / 6 放偏 (0.3, −0.2, 0.8°)——按 A 摆平台后与目标重合（< 1e-6 mm、1e-6°）") {
    for (int n : {1, 2, 4, 6}) {
        AsmVirtualScene sc;
        sc.setupPoints(n, 0.3, -0.2, 0.8);
        const Axis3 a0{0.0, 0.0, 0.0};
        AsmComputeOut out;
        QString strWhy;
        INFO("N = ", n);
        REQUIRE_MESSAGE(computeAssembly(inputOf(sc, n, a0, a0), &out, &strWhy) == AsmErr::None, strWhy.toStdString());
        CHECK(out.nPoints == n);
        double dMm = 0, dDeg = 0;
        sc.residual(out.out.axisAbsolute, &dMm, &dDeg);
        CHECK(dMm < 1e-6);
        CHECK(dDeg < 1e-6);
        CHECK_FALSE(out.bOverrun);
        // 20261010 ZJH 输出量 P 是按轴向换算过的产品偏差（S-OUT-01：P = s⊙原始偏差）：原始角差 = 目标角 − 对象角 = −0.8°，D 轴向 −1 → +0.8°
        CHECK(out.out.poseProduct.dDeg == doctest::Approx(sc.sign.nD * -0.8).epsilon(1e-9));
    }
}

TEST_CASE("Q1-8 计算: 目标在别的轴位拍的（平台拍完目标又动过）——目标轴修正后照样对") {
    AsmVirtualScene sc;
    sc.setupPoints(2, -0.15, 0.25, -0.4);
    const Axis3 axisTar{1.0, -0.5, 0.0};   // 20261010 ZJH 拍目标时平台在这里
    const Axis3 axisObj{0.2, 0.1, 0.3};    // 20261010 ZJH 拍对象时平台在那里
    AsmComputeOut out;
    QString strWhy;
    REQUIRE(computeAssembly(inputOf(sc, 2, axisTar, axisObj), &out, &strWhy) == AsmErr::None);
    double dMm = 0, dDeg = 0;
    sc.residual(out.out.axisAbsolute, &dMm, &dDeg);
    CHECK(dMm < 1e-6);
    CHECK(dDeg < 1e-6);
}

TEST_CASE("Q1-8 计算: 失败都点名——无标定、标定无效、没定位成功、点数 / 点号对不上") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.3, -0.2, 0.8);
    AsmComputeOut out;
    QString strWhy;
    AsmComputeIn in = inputOf(sc, 2, Axis3{}, Axis3{});
    in.vecObjects[1].calib.bValid = false;
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::NoCalib);
    CHECK(strWhy.contains(QStringLiteral("对象2")));
    in = inputOf(sc, 2, Axis3{}, Axis3{});
    in.vecTargets[0].bValid = false;
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::MissingMarks);
    CHECK(strWhy.contains(QStringLiteral("目标1")));
    in = inputOf(sc, 2, Axis3{}, Axis3{});
    in.vecObjects.removeLast();
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::MissingMarks);
    in = inputOf(sc, 2, Axis3{}, Axis3{});
    in.vecObjects[1].nPoint = 3;
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::Config);
    in = AsmComputeIn();
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::MissingMarks);
}

TEST_CASE("Q1-8 计算: 平台不是 XYD 拒；补偿偏置 N = 1 / 2 / 6 都照算（Q2a-T2 起单点、多点补偿用装配口径，Q1 原是报配置错）") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.3, -0.2, 0.8);
    AsmComputeOut out;
    QString strWhy;
    AsmComputeIn in = inputOf(sc, 2, Axis3{}, Axis3{});
    in.plat.eType = quartz::align::PlatformType::XY;
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::Config);
    in = inputOf(sc, 2, Axis3{}, Axis3{});
    in.offset = quartz::align::OffsetEntry{0.01, 0.0, 0.0};
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::None);
    AsmVirtualScene sc1;
    sc1.setupPoints(1, 0.3, -0.2, 0.8);
    in = inputOf(sc1, 1, Axis3{}, Axis3{});
    in.offset = quartz::align::OffsetEntry{0.01, 0.0, 0.0};
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::None);
    AsmVirtualScene sc6;
    sc6.setupPoints(6, 0.3, -0.2, 0.8);
    in = inputOf(sc6, 6, Axis3{}, Axis3{});
    in.offset = quartz::align::OffsetEntry{0.0, 0.0, 0.1};
    CHECK(computeAssembly(in, &out, &strWhy) == AsmErr::None);
}

TEST_CASE("Q1-8 计算: 超限判平台偏差 C，上下限各自、严格不等") {
    AsmVirtualScene sc;
    sc.setupPoints(2, 0.3, -0.2, 0.8);
    AsmComputeIn in = inputOf(sc, 2, Axis3{}, Axis3{});
    AsmComputeOut out;
    QString strWhy;
    REQUIRE(computeAssembly(in, &out, &strWhy) == AsmErr::None);
    const double dCx = out.out.posePlatformDisplay.dX;   // 20261010 ZJH 平台偏差 C 的 X
    in.limit.dMaxX = std::fabs(dCx) * 0.5;                // 20261010 ZJH 上下限都收到 |C.x| 的一半
    in.limit.dMinX = -std::fabs(dCx) * 0.5;
    REQUIRE(computeAssembly(in, &out, &strWhy) == AsmErr::None);   // 20261010 ZJH 算得出来：超限是判定、不是失败
    CHECK(out.bOverrun);
    in.limit.dMaxX = std::fabs(dCx);                      // 20261010 ZJH 恰好等于：不算超（严格不等）
    in.limit.dMinX = -std::fabs(dCx);
    REQUIRE(computeAssembly(in, &out, &strWhy) == AsmErr::None);
    CHECK_FALSE(out.bOverrun);
}
