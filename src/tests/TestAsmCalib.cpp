// 20261011 ZJH Q2a-T5 装配标定（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4、§7、裁定 Q2a-4 / Q2a-5）的规格用例。
//
// 压舱的几条：
//   ① φ = H 左上 2×2 极分解的旋转角：纯旋转、各向异性缩放、镜像各一；退化的 H 报不出来；
//   ② 按拍照位置表分组：每台相机取点号最小的对象位置；没有对象位置的相机报配置错并点名；
//   ③ 虚拟场景里按走位序列拍出的 12 个像点（不带噪声）→ 求出的 H 与真标定逐位吻合，像素换世界的映射与真标定一致（B 与 m 成对等价）、φ = 相机转角；
//      求精之后 B 不变；
//   ④ 定位噪声 σ = 0.05 px（D 步长 2°）：基准 Mark 的世界位置误差 ≤ 0.05 mm；
//   ⑤ 镜像标定：像素 → 世界把图里的角度取反再加 φ（单点求解的角度靠它）。
#include <doctest/doctest.h>
#include "AlignHomography.h" // align::projectH：用标定把像素换世界
#include "AsmCalibCore.h"    // 被测：标定纯函数
#include "AsmPipeline.h"     // 被测：像素 → 世界的镜像角度
#include "AsmTestSupport.h"  // 虚拟场景
#include <algorithm>         // std::max
#include <cmath>
#include <limits>

using namespace quartz::assembly;
using quartz::align::Axis3;
using quartz::align::CalibInfo;
using quartz::align::Homography;
using quartz::align::Vec2;

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261011 ZJH π

// 20261011 ZJH 左上 2×2 为 [[a, b], [c, d]]、平移为 0 的 H
Homography hOf(double a, double b, double c, double d) {
    Homography h;                            // 20261011 ZJH 结果
    h.arrH = {a, b, 0.0, c, d, 0.0, 0.0, 0.0, 1.0};
    return h;
}

// 20261011 ZJH 一个拍照位置
AsmPosition posOf(const QString& strName, const QString& strCamera, AsmRole eRole, int nPoint) {
    AsmPosition p;   // 20261011 ZJH 结果
    p.strName = strName;
    p.strCamera = strCamera;
    p.eRole = eRole;
    p.nPoint = nPoint;
    p.strStation = QStringLiteral("装配1·") + strName;
    return p;
}

// 20261011 ZJH 用虚拟场景「走一遍」：按走位序列逐个轴位算对象 Mark 的像素（点 p 在相机 p 里），求精按当前 B 估计滚出来
AsmCalibCamWalk walkInScene(quartz::test::AsmVirtualScene& scene, int nPoint, const Axis3& base, const AsmCalibWalkSettings& s) {
    const quartz::align::PlatformParam plat;   // 20261011 ZJH XYD、轴向与场景同（+1, −1, −1）
    AsmCalibCamWalk w;                          // 20261011 ZJH 结果
    w.strCamera = QStringLiteral("相机%1").arg(nPoint);
    w.strPosition = QStringLiteral("对象%1").arg(nPoint);
    w.nImageW = scene.vecCam.at(static_cast<std::size_t>(nPoint - 1)).nWidth;
    w.nImageH = scene.vecCam.at(static_cast<std::size_t>(nPoint - 1)).nHeight;
    std::vector<Axis3> vecPlan;   // 20261011 ZJH 12 个走位
    QString strWhy;
    REQUIRE_MESSAGE(asmCalibWalkPlan(base, s, plat, &vecPlan, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(vecPlan.size() == 12u);
    for (const Axis3& a : vecPlan) {
        double dX = 0.0, dY = 0.0, dDeg = 0.0;   // 20261011 ZJH 像素与角度
        scene.markPixel(nPoint, nPoint, false, a, &dX, &dY, &dDeg);
        w.vecImg.push_back(Vec2{dX, dY});
        w.vecAxes.push_back(a);
    }
    // 20261011 ZJH 求精：第 k 次用前 k 次求精之后的 B 估计出 3 个轴位
    for (int k = 0; k < s.nRefineTimes; ++k) {
        AsmCalibCamResult cur;   // 20261011 ZJH 到目前为止的解
        REQUIRE_MESSAGE(asmSolveCalibCam(w, base, s, quartz::align::HomographyDof::Auto, 0, &cur, &strWhy, k) == AsmErr::None, strWhy.toStdString());
        std::vector<Axis3> vecRef;   // 20261011 ZJH 3 个求精轴位
        REQUIRE_MESSAGE(asmCalibRefinePlan(base, cur.info.vBenchPlatform, s, plat, &vecRef, &strWhy) == AsmErr::None, strWhy.toStdString());
        REQUIRE(vecRef.size() == 3u);
        std::vector<Vec2> vecImg;   // 20261011 ZJH 3 个像点
        for (const Axis3& a : vecRef) {
            double dX = 0.0, dY = 0.0, dDeg = 0.0;
            scene.markPixel(nPoint, nPoint, false, a, &dX, &dY, &dDeg);
            vecImg.push_back(Vec2{dX, dY});
        }
        w.vecRefine.push_back(vecImg);
    }
    return w;   // 20261011 ZJH 返回
}

// 20261011 ZJH 一份标定把像素 p 换到世界：rotCenter(Q) + B + H(p − m)（XYD、相机固定；与对位库的运行换算同一个式子，不扣轴位差）
Vec2 worldOf(const quartz::test::AsmVirtualScene& scene, const CalibInfo& c, const Vec2& p) {
    Vec2 d;   // 20261011 ZJH H(p − m)
    REQUIRE(quartz::align::projectH(c.h, p - c.vBenchImage, &d));
    return scene.rotCenter(c.axisBench) + c.vBenchPlatform + d;
}

}   // namespace

TEST_CASE("Q2a-T5 φ: 由 H 的极分解求旋转角——纯旋转、各向异性缩放、镜像；退化的 H 报不出来") {
    AsmPhi phi;   // 20261011 ZJH 结果
    // 20261011 ZJH 纯旋转 + 等比缩放：H = 0.01·R(30°)
    const double r30 = 30.0 * kPi / 180.0;
    REQUIRE(asmPhiFromH(hOf(0.01 * std::cos(r30), -0.01 * std::sin(r30), 0.01 * std::sin(r30), 0.01 * std::cos(r30)), &phi));
    CHECK(phi.dDeg == doctest::Approx(30.0).epsilon(1e-12));
    CHECK_FALSE(phi.bMirror);
    // 20261011 ZJH 各向异性缩放：H = R(−12°)·diag(0.01, 0.012)——极分解的 R 仍是 −12°
    const double rm12 = -12.0 * kPi / 180.0;
    const double c = std::cos(rm12), s = std::sin(rm12);
    REQUIRE(asmPhiFromH(hOf(c * 0.01, -s * 0.012, s * 0.01, c * 0.012), &phi));
    CHECK(phi.dDeg == doctest::Approx(-12.0).epsilon(1e-12));
    CHECK_FALSE(phi.bMirror);
    // 20261011 ZJH 镜像：H = 0.01·R(25°)·diag(1, −1) = 0.01·[[cos, sin], [sin, −cos]]——反射轴角 25°
    const double r25 = 25.0 * kPi / 180.0;
    REQUIRE(asmPhiFromH(hOf(0.01 * std::cos(r25), 0.01 * std::sin(r25), 0.01 * std::sin(r25), -0.01 * std::cos(r25)), &phi));
    CHECK(phi.dDeg == doctest::Approx(25.0).epsilon(1e-12));
    CHECK(phi.bMirror);
    CalibInfo mirrored;   // 20261011 ZJH 镜像判定给像素 → 世界用
    mirrored.h = hOf(0.01 * std::cos(r25), 0.01 * std::sin(r25), 0.01 * std::sin(r25), -0.01 * std::cos(r25));
    CHECK(asmCalibMirrored(mirrored));
    CHECK_FALSE(asmCalibMirrored(CalibInfo()));   // 20261011 ZJH 单位阵不镜像
    // 20261011 ZJH 退化：全零、秩 1、非有限
    CHECK_FALSE(asmPhiFromH(hOf(0.0, 0.0, 0.0, 0.0), &phi));
    CHECK_FALSE(asmPhiFromH(hOf(1.0, 2.0, 2.0, 4.0), &phi));
    CHECK_FALSE(asmPhiFromH(hOf(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0, 1.0), &phi));
}

TEST_CASE("Q2a-T5 标定分组: 每台相机取点号最小的对象位置（按相机在表里出现的顺序）；没有对象位置的相机报配置错并点名") {
    AssemblyDef def;
    def.vecPositions = {posOf(QStringLiteral("目标1"), QStringLiteral("相机A"), AsmRole::Target, 1),
                        posOf(QStringLiteral("对象2"), QStringLiteral("相机A"), AsmRole::Object, 2),
                        posOf(QStringLiteral("对象1"), QStringLiteral("相机A"), AsmRole::Object, 1),
                        posOf(QStringLiteral("目标2"), QStringLiteral("相机B"), AsmRole::Target, 2),
                        posOf(QStringLiteral("对象3"), QStringLiteral("相机B"), AsmRole::Object, 3)};
    QVector<AsmCalibTarget> vec;
    QString strWhy;
    REQUIRE_MESSAGE(asmCalibTargets(def, &vec, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strCamera == QStringLiteral("相机A"));
    CHECK(vec[0].pos.strName == QStringLiteral("对象1"));   // 20261011 ZJH 点号最小，不是表里先出现的对象2
    CHECK(vec[1].strCamera == QStringLiteral("相机B"));
    CHECK(vec[1].pos.strName == QStringLiteral("对象3"));
    // 20261011 ZJH 相机C 只有目标位置
    def.vecPositions.push_back(posOf(QStringLiteral("目标4"), QStringLiteral("相机C"), AsmRole::Target, 4));
    CHECK(asmCalibTargets(def, &vec, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("相机C")));
    // 20261011 ZJH 表空
    def.vecPositions.clear();
    CHECK(asmCalibTargets(def, &vec, &strWhy) == AsmErr::Config);
    CHECK_FALSE(strWhy.isEmpty());
}

TEST_CASE("Q2a-T5 标定求解: 虚拟场景按走位拍出的 12 个像点（无噪声）→ H 与真标定逐位吻合、像素换世界与真标定一致、φ = 相机转角、残差为零、评价全 OK") {
    quartz::test::AsmVirtualScene scene;
    scene.setupPoints(2, 0.3, -0.2, 0.8);
    const Axis3 base{0.4, -0.3, 0.2};   // 20261011 ZJH 基准轴位（不取 0：Q 要真起作用）
    AsmCalibWalkSettings s;             // 20261011 ZJH 缺省步长 0.2 / 0.2 / 0.5
    for (int p = 1; p <= 2; ++p) {
        INFO("点 ", p);
        const AsmCalibCamWalk w = walkInScene(scene, p, base, s);
        AsmCalibCamResult r;
        QString strWhy;
        REQUIRE_MESSAGE(asmSolveCalibCam(w, base, s, quartz::align::HomographyDof::Auto, 1760000000789, &r, &strWhy) == AsmErr::None, strWhy.toStdString());
        const CalibInfo truth = scene.trueCalib(p, base);   // 20261011 ZJH 真标定（m = 图心）
        // 20261011 ZJH 逐元素绝对差 ≤ 1e-12（主元 0.01 量级 → 相对 1e-10；平移与射影项真值为 0，拟合出 1e-15 量级的数值噪声）
        for (std::size_t i = 0; i < 9; ++i) CHECK(std::fabs(r.info.h.arrH[i] - truth.h.arrH[i]) <= 1e-12);
        // 20261011 ZJH B 与 m 成对等价：任意像素换出来的世界坐标一致
        for (const Vec2& px : {Vec2{100.0, 200.0}, Vec2{1224.0, 1024.0}, Vec2{2300.0, 1900.0}}) {
            const Vec2 got = worldOf(scene, r.info, px), want = worldOf(scene, truth, px);
            CHECK(got.dX == doctest::Approx(want.dX).epsilon(1e-9).scale(1.0));
            CHECK(got.dY == doctest::Approx(want.dY).epsilon(1e-9).scale(1.0));
        }
        CHECK(r.info.axisBench.dX == base.dX);   // 20261011 ZJH Q = 基准轴位
        CHECK(r.info.axisBench.dD == base.dD);
        CHECK(r.info.dImageToPlatformDeg == doctest::Approx(scene.vecCam[static_cast<std::size_t>(p - 1)].dRotDeg).epsilon(1e-9));   // 20261011 ZJH φ
        CHECK_FALSE(r.bMirror);
        CHECK(r.info.bValid);
        CHECK(r.bEvalOk);
        // 20261011 ZJH 附带：12 个轴位原样、9 个残差为零、来源位置与时刻
        REQUIRE(r.extra.vecAxes.size() == 12);
        CHECK(r.extra.vecAxes[1].dX == w.vecAxes[1].dX);
        REQUIRE(r.extra.vecResidual.size() == 9);
        CHECK(r.extra.dMaxResidual < 1e-9);
        CHECK(r.extra.strPosition == QStringLiteral("对象%1").arg(p));
        CHECK(r.extra.nTsMs == 1760000000789);
        CHECK(r.strCamera == QStringLiteral("相机%1").arg(p));
    }
}

TEST_CASE("Q2a-T5 标定求解: 求精两次（无噪声）——B 不变、求精增量为零；求精角越界在走位前就报配置错") {
    quartz::test::AsmVirtualScene scene;
    scene.setupPoints(1, 0.3, -0.2, 0.8);
    const Axis3 base{0.0, 0.0, 0.0};
    AsmCalibWalkSettings s;
    s.nRefineTimes = 2;      // 20261011 ZJH 求精两次
    s.dRefineDeg = 1.0;      // 20261011 ZJH 求精角 1°
    const AsmCalibCamWalk w = walkInScene(scene, 1, base, s);
    REQUIRE(w.vecRefine.size() == 2u);
    AsmCalibCamResult r0, r2;   // 20261011 ZJH 不求精 / 求精两次
    QString strWhy;
    REQUIRE_MESSAGE(asmSolveCalibCam(w, base, s, quartz::align::HomographyDof::Auto, 0, &r0, &strWhy, 0) == AsmErr::None, strWhy.toStdString());
    REQUIRE_MESSAGE(asmSolveCalibCam(w, base, s, quartz::align::HomographyDof::Auto, 0, &r2, &strWhy) == AsmErr::None, strWhy.toStdString());
    CHECK(r2.info.vBenchPlatform.dX == doctest::Approx(r0.info.vBenchPlatform.dX).epsilon(1e-9).scale(1.0));
    CHECK(r2.info.vBenchPlatform.dY == doctest::Approx(r0.info.vBenchPlatform.dY).epsilon(1e-9).scale(1.0));
    CHECK(std::hypot(r2.info.vRefineOffset.dX, r2.info.vRefineOffset.dY) < 1e-9);
    // 20261011 ZJH 求精角 180°：求精分母为零，走位前就拒绝
    s.dRefineDeg = 180.0;
    std::vector<Axis3> vecRef;
    CHECK(asmCalibRefinePlan(base, r0.info.vBenchPlatform, s, quartz::align::PlatformParam(), &vecRef, &strWhy) == AsmErr::Config);
    CHECK_FALSE(strWhy.isEmpty());
}

TEST_CASE("Q2a-T5 标定求解: 定位噪声 σ = 0.05 px（XY 步长 0.5 mm、D 步长 2°）——20 组噪声里基准 Mark 的世界位置误差最大也 ≤ 0.05 mm") {
    // 20261011 ZJH 误差的大头是「H 的角度误差 × Mark 离旋转中心的距离（这里约 36 mm）」再经 (R−I)⁻¹ 放大：
    // XY 步长 0.2 mm（20 px）时 H 的角度误差约 0.0008 rad，B 会差到 0.07 mm；步长 0.5 mm、转 ±2° 时压到 0.05 mm 以内
    AsmCalibWalkSettings s;
    s.dStepX = 0.5;   // 20261011 ZJH XY 步长 0.5 mm（50 px）
    s.dStepY = 0.5;
    s.dStepD = 2.0;   // 20261011 ZJH 转 ±2°（0.5° 时 (R−I)⁻¹ 放大 115 倍，2° 时 29 倍）
    const Axis3 base{0.0, 0.0, 0.0};
    double dWorst = 0.0;      // 20261011 ZJH 20 组里最大的误差
    double dWorstRes = 0.0;   // 20261011 ZJH 20 组里最大的拟合残差
    for (unsigned nSeed = 1; nSeed <= 20; ++nSeed) {
        quartz::test::AsmVirtualScene scene;
        scene.setupPoints(2, 0.3, -0.2, 0.8);
        scene.dNoisePx = 0.05;            // 20261011 ZJH 定位噪声
        scene.rng.seed(20261011u + nSeed);   // 20261011 ZJH 每组换种子（可复现）
        for (int p = 1; p <= 2; ++p) {
            const AsmCalibCamWalk w = walkInScene(scene, p, base, s);
            AsmCalibCamResult r;
            QString strWhy;
            REQUIRE_MESSAGE(asmSolveCalibCam(w, base, s, quartz::align::HomographyDof::Auto, 0, &r, &strWhy) == AsmErr::None, strWhy.toStdString());
            // 20261011 ZJH 基准 Mark（对象 Mark 在基准轴位）的真像素 → 用求出的标定换世界，与真位置比
            const Vec2 truthWorld = scene.objectWorld(p, base);
            const Vec2 truthPx = scene.worldToPixel(p, truthWorld);
            const Vec2 got = worldOf(scene, r.info, truthPx);
            dWorst = std::max(dWorst, std::hypot(got.dX - truthWorld.dX, got.dY - truthWorld.dY));
            dWorstRes = std::max(dWorstRes, r.extra.dMaxResidual);
        }
    }
    INFO("最大误差 ", dWorst, " mm，最大拟合残差 ", dWorstRes, " mm");
    CHECK(dWorst <= 0.05);
    CHECK(dWorstRes < 0.005);   // 20261011 ZJH H 的拟合残差：0.05 px × 0.01 mm/px 的几倍
}

TEST_CASE("Q2a-T5 像素→世界: 镜像标定把图里的角度取反再加 φ（单点的角度靠它）；不镜像照旧 θ + φ") {
    // 20261011 ZJH 一个点：目标与对象在同一台相机里，对象的图里角度 10°
    auto inputWith = [](const CalibInfo& c) {
        AsmComputeIn in;   // 20261011 ZJH 输入
        for (AsmRole eRole : {AsmRole::Target, AsmRole::Object}) {
            AsmPointIn pt;
            pt.nPoint = 1;
            pt.bValid = true;
            pt.img.vPos = Vec2{1224.0, 1024.0};
            pt.img.dAngle = eRole == AsmRole::Object ? 10.0 : 0.0;
            pt.calib = c;
            pt.strPosition = eRole == AsmRole::Object ? QStringLiteral("对象1") : QStringLiteral("目标1");
            (eRole == AsmRole::Target ? in.vecTargets : in.vecObjects).push_back(pt);
        }
        return in;
    };
    const double r25 = 25.0 * kPi / 180.0;
    CalibInfo c;   // 20261011 ZJH 镜像标定，φ = 25°
    c.h = hOf(0.01 * std::cos(r25), 0.01 * std::sin(r25), 0.01 * std::sin(r25), -0.01 * std::cos(r25));
    c.vBenchImage = Vec2{1224.0, 1024.0};
    c.dImageToPlatformDeg = 25.0;
    c.bValid = true;
    AsmWorldPoints w;
    QString strWhy;
    REQUIRE_MESSAGE(asmPixelToWorld(inputWith(c), &w, &strWhy) == AsmErr::None, strWhy.toStdString());
    CHECK(w.vecObj[0].dAngle == doctest::Approx(15.0));   // 20261011 ZJH φ − θ = 25 − 10
    CHECK(w.vecTar[0].dAngle == doctest::Approx(25.0));   // 20261011 ZJH φ − 0
    // 20261011 ZJH 不镜像：θ + φ
    c.h = hOf(0.01 * std::cos(r25), -0.01 * std::sin(r25), 0.01 * std::sin(r25), 0.01 * std::cos(r25));
    REQUIRE_MESSAGE(asmPixelToWorld(inputWith(c), &w, &strWhy) == AsmErr::None, strWhy.toStdString());
    CHECK(w.vecObj[0].dAngle == doctest::Approx(35.0));
}
