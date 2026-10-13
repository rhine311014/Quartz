// 20261013 ZJH Q9c-T1 拾取数学（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3、裁定 Q9c-R3 / R4）：
// 料坐标系（一个带角度 / 两个连线）、绝对坐标、刚体性质（吸嘴偏离旋转中心照样落在新料的抓取点上）、朝向分槽边界、Δθ 折叠、三项判定、两种轴向。
// 真值来自世界模型：轴位 0 时旋转中心在原点，平台上 x0 那一点在轴位 a 落在 s⊙a + R(s_D·a_d)·x0（与摸底附录 A 的 numpy 复算同一个模型）。
// 用例名一律 ASCII 前缀（过滤用 -sf=*TestAsmPick*）
#include <doctest/doctest.h>
#include "AlignAngle.h"   // align::rotateDeg
#include "AsmPick.h"      // 被测

#include <cmath>

using namespace quartz::assembly;
namespace qal = quartz::align;

namespace {

// 20261013 ZJH 世界模型：轴位 a 时平台上 x0（轴位 0 时的位置）那一点在哪
qal::Vec2 platPoint(const qal::Axis3& a, const qal::Vec2& x0, const qal::AxisSign& s) {
    const qal::Vec2 vShift{s.nX < 0 ? -a.dX : a.dX, s.nY < 0 ? -a.dY : a.dY};   // 20261013 ZJH s⊙a：旋转中心挪到这里
    const double dRot = s.nD < 0 ? -a.dD : a.dD;                                  // 20261013 ZJH 台面转 s_D·a_d
    return vShift + qal::rotateDeg(x0, dRot);                                     // 20261013 ZJH 旋转中心在原点：先转再挪
}

// 20261013 ZJH 料：世界位姿 (x, y, θ)，局部两个 Mark
struct Part {
    double dX, dY, dDeg;
    qal::Vec2 world(const qal::Vec2& vLocal) const { return qal::Vec2{dX, dY} + qal::rotateDeg(vLocal, dDeg); }
};

const qal::Vec2 kL0{-6.0, 1.5};   // 20261013 ZJH Mark0 在料上的位置
const qal::Vec2 kL1{9.0, 1.5};    // 20261013 ZJH Mark1 在料上的位置

// 20261013 ZJH 相机在轴位 aShot 时拍到的料 Mark 的平台坐标（相对此刻旋转中心：w − s⊙a），再用 asmPartAbs 换回绝对坐标——走一遍被测的换算
qal::CoordPos shotAbs(const qal::Vec2& w, double dDeg, const qal::Axis3& aShot, const qal::AxisSign& s) {
    qal::CoordPos p;                                                                         // 20261013 ZJH 平台坐标
    p.vPos = w - qal::Vec2{s.nX < 0 ? -aShot.dX : aShot.dX, s.nY < 0 ? -aShot.dY : aShot.dY};
    p.dAngle = dDeg;
    return asmPartAbs(p, aShot, s);                                                          // 20261013 ZJH 被测：加回 s⊙a
}

// 20261013 ZJH 两个 Mark 的料坐标系
AsmPickFrame frame2(const Part& part, const qal::Axis3& aShot, const qal::AxisSign& s) {
    AsmPickFrame f;   // 20261013 ZJH 结果
    REQUIRE(asmPickFrame({shotAbs(part.world(kL0), 0.0, aShot, s), shotAbs(part.world(kL1), 0.0, aShot, s)}, &f, nullptr) == AsmErr::None);
    return f;
}

}   // namespace

TEST_CASE("Q9c-T1 pick frame: one Mark keeps its angle, two Marks take the midpoint and the Mark0-to-Mark1 line; coincident Marks and wrong counts are refused") {
    AsmPickFrame f;      // 20261013 ZJH 结果
    QString strWhy;      // 20261013 ZJH 原因
    qal::CoordPos a;     // 20261013 ZJH Mark0
    a.vPos = qal::Vec2{10.0, 20.0};
    a.dAngle = 33.0;
    REQUIRE(asmPickFrame({a}, &f, &strWhy) == AsmErr::None);
    CHECK(f.nMarks == 1);
    CHECK(f.vOrigin.dX == 10.0);
    CHECK(f.vOrigin.dY == 20.0);
    CHECK(f.dDeg == 33.0);
    CHECK(f.dSpanMm == 0.0);
    qal::CoordPos b;     // 20261013 ZJH Mark1：在 Mark0 的右下（Y 向下：连线角 +45°，顺时针）
    b.vPos = qal::Vec2{13.0, 23.0};
    b.dAngle = -70.0;    // 20261013 ZJH 两个 Mark 时不用 Mark 自己的角度
    REQUIRE(asmPickFrame({a, b}, &f, &strWhy) == AsmErr::None);
    CHECK(f.nMarks == 2);
    CHECK(f.vOrigin.dX == doctest::Approx(11.5));
    CHECK(f.vOrigin.dY == doctest::Approx(21.5));
    CHECK(f.dDeg == doctest::Approx(45.0));
    CHECK(f.dSpanMm == doctest::Approx(std::sqrt(18.0)));
    REQUIRE(asmPickFrame({b, a}, &f, &strWhy) == AsmErr::None);   // 20261013 ZJH 反过来：有方向
    CHECK(f.dDeg == doctest::Approx(-135.0));
    qal::CoordPos c = a;   // 20261013 ZJH 与 Mark0 只差 0.5 µm：太近
    c.vPos.dX += 0.0005;
    CHECK(asmPickFrame({a, c}, &f, &strWhy) == AsmErr::ComputeFailed);
    CHECK(strWhy.contains(QStringLiteral("太近")));
    CHECK(asmPickFrame({}, &f, &strWhy) == AsmErr::Config);
    CHECK(asmPickFrame({a, b, c}, &f, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("3 个")));
}

TEST_CASE("Q9c-T1 pick solve: rigid - the nozzle lands on the same spot of the moved part wherever it sits on the table, for both axis sign sets") {
    for (const qal::AxisSign s : {qal::AxisSign{1, -1, -1}, qal::AxisSign{-1, 1, 1}}) {
        INFO("sign " << s.nX << s.nY << s.nD);
        // 20261013 ZJH 吸嘴在平台上（轴位 0 时）的位置：在旋转中心上、偏 5 mm、偏 (3, 4) mm
        for (const qal::Vec2 vNozzle0 : {qal::Vec2{0.0, 0.0}, qal::Vec2{5.0, 0.0}, qal::Vec2{3.0, 4.0}}) {
            INFO("nozzle " << vNozzle0.dX << "," << vNozzle0.dY);
            const Part partB{100.0, 50.0, 3.0};             // 20261013 ZJH 示教时的料
            const qal::Axis3 axisK{20.0, -15.0, 4.0};       // 20261013 ZJH 示教的抓取位姿
            const qal::Vec2 vGripW = platPoint(axisK, vNozzle0, s);   // 20261013 ZJH 吸嘴在料上抓的那一点（世界）
            const qal::Vec2 vGripL = qal::rotateDeg(vGripW - qal::Vec2{partB.dX, partB.dY}, -partB.dDeg);   // 20261013 ZJH 换到料的局部
            AsmPickTeach t;                                 // 20261013 ZJH 示教（拍照轴位与抓取位姿无关：拍的时候机械手在别处）
            t.bValid = true;
            t.frame = frame2(partB, qal::Axis3{-30.0, 40.0, 7.0}, s);
            t.axisGrip = axisK;
            // 20261013 ZJH 料换三处：转 10°、−23°、178°（Δθ 越过 ±180 的折叠也走一遍）
            for (const Part partN : {Part{103.0, 47.5, 13.0}, Part{98.0, 52.0, -20.0}, Part{101.0, 49.0, 178.0}}) {
                INFO("part " << partN.dX << "," << partN.dY << "," << partN.dDeg);
                const AsmPickFrame fN = frame2(partN, qal::Axis3{5.0, -2.0, 0.0}, s);
                AsmPickSolved r;   // 20261013 ZJH 求解
                QString strWhy;
                REQUIRE(asmPickSolve(t, fN, s, AsmPickLimits{}, &r, &strWhy) == AsmErr::None);
                const qal::Vec2 vGot = platPoint(r.axisPick, vNozzle0, s);   // 20261013 ZJH 吸嘴实际落点
                const qal::Vec2 vWant = partN.world(vGripL);                 // 20261013 ZJH 新料上的同一点
                CHECK(std::hypot(vGot.dX - vWant.dX, vGot.dY - vWant.dY) < 1e-9);
                // 20261013 ZJH 夹爪朝向跟着料转：s_D·(a_d − K_d) = 料转的角度
                const double dTurn = (s.nD < 0 ? -1.0 : 1.0) * (r.axisPick.dD - axisK.dD);
                CHECK(std::abs(qal::signedNormDeg(dTurn - (partN.dDeg - partB.dDeg))) < 1e-9);
                CHECK(r.poseDev.dDeg == doctest::Approx(qal::signedNormDeg(partN.dDeg - partB.dDeg)));
            }
        }
    }
}

TEST_CASE("Q9c-T1 pick solve: the part does not move -> the taught grip pose comes back; the deviation is now minus taught") {
    const qal::AxisSign s{1, -1, -1};   // 20261013 ZJH 缺省轴向
    AsmPickTeach t;                     // 20261013 ZJH 示教
    t.bValid = true;
    t.frame = frame2(Part{100.0, 50.0, 3.0}, qal::Axis3{0.0, 0.0, 0.0}, s);
    t.axisGrip = qal::Axis3{20.0, -15.0, 4.0};
    AsmPickSolved r;
    REQUIRE(asmPickSolve(t, t.frame, s, AsmPickLimits{}, &r, nullptr) == AsmErr::None);
    CHECK(r.axisPick.dX == doctest::Approx(20.0));
    CHECK(r.axisPick.dY == doctest::Approx(-15.0));
    CHECK(r.axisPick.dD == doctest::Approx(4.0));
    CHECK(r.dShiftMm == doctest::Approx(0.0).scale(1.0));
    AsmPickFrame f = t.frame;           // 20261013 ZJH 料只平移 (+0.3, −0.2)
    f.vOrigin.dX += 0.3;
    f.vOrigin.dY -= 0.2;
    REQUIRE(asmPickSolve(t, f, s, AsmPickLimits{}, &r, nullptr) == AsmErr::None);
    CHECK(r.poseDev.dX == doctest::Approx(0.3));
    CHECK(r.poseDev.dY == doctest::Approx(-0.2));
    CHECK(r.axisPick.dX == doctest::Approx(20.3));    // 20261013 ZJH s_X = +1
    CHECK(r.axisPick.dY == doctest::Approx(-14.8));   // 20261013 ZJH s_Y = −1：平台 −0.2 = 轴 +0.2
    CHECK(r.dShiftMm == doctest::Approx(std::hypot(0.3, 0.2)));
}

TEST_CASE("Q9c-T1 pick solve: the turn folds into [-180, 180) - taught at -179 deg, now 179 deg is a -2 deg turn, not 358") {
    const qal::AxisSign s{1, -1, -1};   // 20261013 ZJH 缺省轴向
    AsmPickTeach t;                     // 20261013 ZJH 一个带角度的 Mark
    t.bValid = true;
    t.frame.nMarks = 1;
    t.frame.vOrigin = qal::Vec2{0.0, 0.0};
    t.frame.dDeg = -179.0;
    t.axisGrip = qal::Axis3{0.0, 0.0, 10.0};
    AsmPickFrame f = t.frame;
    f.dDeg = 179.0;
    AsmPickSolved r;
    REQUIRE(asmPickSolve(t, f, s, AsmPickLimits{}, &r, nullptr) == AsmErr::None);
    CHECK(r.poseDev.dDeg == doctest::Approx(-2.0));
    CHECK(r.axisPick.dD == doctest::Approx(12.0));   // 20261013 ZJH s_D = −1：平台 −2° = 轴 +2°
}

TEST_CASE("Q9c-T1 pick slot: off is always 0; on splits at k*90 +- 45 by the platform-frame heading") {
    CHECK(asmPickSlot(123.0, false) == 0);
    CHECK(asmPickSlot(-170.0, false) == 0);
    struct Case { double dDeg; int nSlot; };
    for (const Case c : {Case{-44.9, 0}, Case{0.0, 0}, Case{44.9, 0}, Case{45.0, 1}, Case{45.1, 1}, Case{90.0, 1}, Case{134.9, 1}, Case{135.1, 2}, Case{180.0, 2},
                         Case{-180.0, 2}, Case{224.9, 2}, Case{225.1, 3}, Case{270.0, 3}, Case{-90.0, 3}, Case{314.9, 3}, Case{315.0, 0}, Case{315.1, 0}, Case{-45.0, 0},
                         Case{-45.1, 3}, Case{720.0, 0}}) {
        INFO("deg " << c.dDeg);
        CHECK(asmPickSlot(c.dDeg, true) == c.nSlot);
    }
}

TEST_CASE("Q9c-T1 pick solve: refuses an untaught slot and a Mark count that changed; the result is still written before a limit refusal") {
    const qal::AxisSign s{1, -1, -1};   // 20261013 ZJH 缺省轴向
    AsmPickTeach t;                     // 20261013 ZJH 没示教
    AsmPickFrame f;
    f.nMarks = 1;
    AsmPickSolved r;
    QString strWhy;
    CHECK(asmPickSolve(t, f, s, AsmPickLimits{}, &r, &strWhy) == AsmErr::PickNotTaught);
    CHECK(strWhy.contains(QStringLiteral("示教")));
    t.bValid = true;                    // 20261013 ZJH 示教是两个 Mark
    t.frame.nMarks = 2;
    t.frame.dSpanMm = 15.0;
    CHECK(asmPickSolve(t, f, s, AsmPickLimits{}, &r, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("重新示教")));
}

TEST_CASE("Q9c-T1 pick solve: the three limits pass at the limit, refuse just above it and name what was exceeded; 0 means unchecked") {
    const qal::AxisSign s{1, 1, 1};   // 20261013 ZJH 轴向全正：轴位 = 平台坐标，好算门限
    AsmPickTeach t;                   // 20261013 ZJH 两个 Mark、间距 10、示教抓取位 (0, 0, 0)、料原点 (0, 0) 朝向 0
    t.bValid = true;
    t.frame.nMarks = 2;
    t.frame.dSpanMm = 10.0;
    t.axisGrip = qal::Axis3{0.0, 0.0, 0.0};
    AsmPickFrame f = t.frame;         // 20261013 ZJH 料平移 (3, 4)：抓取位姿平移 5
    f.vOrigin = qal::Vec2{3.0, 4.0};
    AsmPickSolved r;
    QString strWhy;
    AsmPickLimits lim;                // 20261013 ZJH 平移上限
    lim.dSpanTolMm = 0.0;
    lim.dMaxShiftMm = 5.0;
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::None);
    lim.dMaxShiftMm = 4.999;
    r = AsmPickSolved{};   // 20261013 ZJH 先清掉上一次的结果：判 NG 这一次自己要写出
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("最大偏移")));
    CHECK(r.dShiftMm == doctest::Approx(5.0));   // 20261013 ZJH 判 NG 也写出了结果（界面要显示差多少）
    CHECK(r.axisPick.dX == doctest::Approx(3.0));
    lim.dMaxShiftMm = 0.0;            // 20261013 ZJH 转角上限
    f.vOrigin = qal::Vec2{0.0, 0.0};
    f.dDeg = -30.0;
    lim.dMaxTurnDeg = 30.0;
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::None);
    lim.dMaxTurnDeg = 29.99;
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("最大转角")));
    lim.dMaxTurnDeg = 0.0;            // 20261013 ZJH 间距容差
    f.dDeg = 0.0;
    f.dSpanMm = 10.5;
    lim.dSpanTolMm = 0.5;
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::None);
    f.dSpanMm = 10.51;
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("间距")));
    lim.dSpanTolMm = 0.0;             // 20261013 ZJH 0 = 不查
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::None);
    // 20261013 ZJH 一个 Mark 时没有间距可查（间距恒 0），容差开着也放行
    AsmPickTeach t1 = t;
    t1.frame.nMarks = 1;
    t1.frame.dSpanMm = 0.0;
    AsmPickFrame f1 = t1.frame;
    lim.dSpanTolMm = 0.5;
    CHECK(asmPickSolve(t1, f1, s, lim, &r, &strWhy) == AsmErr::None);
}

// 20261013 ZJH Q9c 评审 A-M3：三项都超时先说间距（认错 Mark / 拍错料时料坐标系本身就错，偏移与转角都不可信），间距不查时再说转角、最后偏移
TEST_CASE("Q9cR-A pick solve: with every limit exceeded the spacing is named first, then the turn, then the shift") {
    const qal::AxisSign s{1, 1, 1};
    AsmPickTeach t;   // 20261013 ZJH 两个 Mark、间距 10、示教抓取位 (0, 0, 0)、料原点 (0, 0) 朝向 0
    t.bValid = true;
    t.frame.nMarks = 2;
    t.frame.dSpanMm = 10.0;
    AsmPickFrame f = t.frame;
    f.vOrigin = qal::Vec2{3.0, 4.0};   // 20261013 ZJH 平移 5
    f.dDeg = 20.0;                     // 20261013 ZJH 转 20°
    f.dSpanMm = 11.0;                  // 20261013 ZJH 间距差 1
    AsmPickLimits lim;
    lim.dMaxShiftMm = 1.0;
    lim.dMaxTurnDeg = 1.0;
    lim.dSpanTolMm = 0.5;
    AsmPickSolved r;
    QString strWhy;
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("间距")));
    lim.dSpanTolMm = 0.0;   // 20261013 ZJH 间距不查：转角在偏移之前
    CHECK(asmPickSolve(t, f, s, lim, &r, &strWhy) == AsmErr::OverRun);
    CHECK(strWhy.contains(QStringLiteral("最大转角")));
}
