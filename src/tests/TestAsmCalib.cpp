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
#include "AlignHomography.h"  // align::projectH：用标定把像素换世界
#include "AsmCalibCore.h"    // 被测：标定纯函数
#include "AsmCapsule.h"      // 20261012 ZJH Q9b-T4 胶囊里的每台相机基准
#include "AsmPipeline.h"     // 被测：像素 → 世界的镜像角度
#include "AsmStageMotion.h"  // 20261013 ZJH Q9b 评审 A-M6：机械手经平台换算的运动输出（包一层被停）
#include "AsmStepCore.h"     // 20261012 ZJH Q9b-T2 被测：captureRole 拒标定点
#include "AsmTestSupport.h"  // 虚拟场景
#include <algorithm>         // std::max
#include <atomic>            // 20261012 ZJH Q9b-T2 停止旗
#include <cmath>
#include <limits>
#include <memory>            // 20261012 ZJH Q9b-T4 std::make_shared（包一层运动输出）
#include <optional>          // 20261014 ZJH Q11a-T2 被停的假运动可指定驱动自述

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
    w.axisBase = base;   // 20261012 ZJH Q9b-T1 基准轴位随走位记录走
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
        REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &cur, &strWhy, k) == AsmErr::None, strWhy.toStdString());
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
        REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 1760000000789, &r, &strWhy) == AsmErr::None, strWhy.toStdString());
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
    REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &r0, &strWhy, 0) == AsmErr::None, strWhy.toStdString());
    REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &r2, &strWhy) == AsmErr::None, strWhy.toStdString());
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
            REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &r, &strWhy) == AsmErr::None, strWhy.toStdString());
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

// ============================================================================
// 20261011 ZJH 标定三节点与动作 6（设计 §4.2、§7）：在虚拟场景 + 仿真平台上按「标定」动作跑主干
// ============================================================================

namespace {

// 20261011 ZJH 把运行时里全部「相机/用途」的标定作废（模拟没标定过的工位）
void voidAllCalibs(quartz::test::AsmStepRig& rig) {
    for (const AsmPosition& p : rig.def.vecPositions) rig.pRt->calib().setCalibFor(p.strCamera, p.eRole, CalibInfo());   // 20261011 ZJH 缺省 bValid = 假
}

// 20261011 ZJH 两份标定的 H 逐元素差的最大值
double hDiff(const CalibInfo& a, const CalibInfo& b) {
    double d = 0.0;   // 20261011 ZJH 最大差
    for (std::size_t i = 0; i < 9; ++i) d = std::max(d, std::fabs(a.h.arrH[i] - b.h.arrH[i]));
    return d;
}

}   // namespace

TEST_CASE("Q2a-T5 标定动作: N = 2 按「标定」走一遍——存进「相机/对象」与「相机/目标」、H 与真标定吻合、12 点各拍一次、目标 Mark 作废、平台回到基准、落盘、追踪有子步") {
    quartz::test::AsmStepRig rig(2);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});   // 20261011 ZJH 用例不等平台稳定
    REQUIRE(rig.run(AsmAction::Target).bOk);                                 // 20261011 ZJH 先拍一次目标：标定之后应被作废
    REQUIRE(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);
    voidAllCalibs(rig);                                                      // 20261011 ZJH 从没标定起
    const Axis3 a0 = rig.pStage->axis();                                     // 20261011 ZJH 基准轴位
    const int nSnaps0 = rig.pPort->snaps();                                  // 20261011 ZJH 端口拍了几次（一次并行拍算一次）
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
        CHECK(t.scalar(strNode + QStringLiteral(".ok")).value(0).toBool());
    }
    CHECK(rig.pPort->snaps() - nSnaps0 == 12);   // 20261011 ZJH 12 个走位点各拍一次（两台相机一起拍）
    const Axis3 aEnd = rig.pStage->axis();       // 20261011 ZJH 走完回到基准
    CHECK(aEnd.dX == doctest::Approx(a0.dX));
    CHECK(aEnd.dY == doctest::Approx(a0.dY));
    CHECK(aEnd.dD == doctest::Approx(a0.dD));
    for (int p = 1; p <= 2; ++p) {
        INFO("相机", p);
        const QString strCam = QStringLiteral("相机%1").arg(p);
        CalibInfo obj, tar;
        REQUIRE(rig.pRt->calib().calibFor(strCam, AsmRole::Object, &obj));
        REQUIRE(rig.pRt->calib().calibFor(strCam, AsmRole::Target, &tar));   // 20261011 ZJH 目标沿用对象（缺省开）
        CHECK(obj.bValid);
        CHECK(hDiff(obj, rig.scene.trueCalib(p, a0)) <= 1e-12);
        CHECK(hDiff(tar, obj) == 0.0);
        AsmCalibExtra ex;
        REQUIRE(rig.pRt->calib().extraFor(strCam, AsmRole::Object, &ex));
        CHECK(ex.strPosition == QStringLiteral("对象%1").arg(p));
        CHECK(ex.vecAxes.size() == 12);
        CHECK(ex.nTsMs > 0);
    }
    // 20261011 ZJH 目标 Mark 作废（标定换了，旧的目标像点换出来的世界坐标不再可信——同 BV FCLB）
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK_FALSE(v.mapTargets.value(1).bValid);
    CHECK_FALSE(v.mapTargets.value(2).bValid);
    // 20261011 ZJH 已落盘：另一个实例读回四份
    AsmCalibStore again(rig.pRt->calib().filePath());
    QString strWarn;
    REQUIRE(again.load(&strWarn));
    CHECK(again.keys().size() == 4);
    // 20261011 ZJH 结果表：求解出两台相机；追踪：标定走位下挂走位子步
    CHECK(t.scalar(QStringLiteral("标定求解.camera")) == QVariantList{QStringLiteral("相机1"), QStringLiteral("相机2")});
    const QVector<AsmTraceEntry> vecTrace = rig.pRt->trace().snapshot();
    REQUIRE_FALSE(vecTrace.isEmpty());
    const AsmTraceEntry& e = vecTrace.last();
    CHECK(e.eAction == AsmAction::Calibrate);
    int nWalkSubs = 0;   // 20261011 ZJH 走位子步个数
    for (const AsmTraceNode& n : e.vecNodes) {
        if (n.strNode == trunk::kCalibWalk) nWalkSubs = static_cast<int>(n.vecSub.size());
    }
    CHECK(nWalkSubs >= 12);
}

TEST_CASE("Q2a-T5 标定动作: 作废标定后全流程报没有标定；按「标定」走一遍之后全流程收敛、复检残差 < 0.005 mm / 0.005°（N = 1 / 2）") {
    for (int n : {1, 2}) {
        INFO("N = ", n);
        quartz::test::AsmStepRig rig(n);
        rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
        voidAllCalibs(rig);
        quartz::abi::ResultTable t0;
        rig.run(AsmAction::Full, &t0);
        CHECK_FALSE(t0.scalar(QStringLiteral("闭环对位.ok")).value(0).toBool());
        CHECK(t0.scalar(QStringLiteral("闭环对位.err")).value(0).toInt() == static_cast<int>(AsmErr::NoCalib));
        REQUIRE(rig.run(AsmAction::Calibrate).bOk);
        quartz::abi::ResultTable t;
        rig.run(AsmAction::Full, &t);
        CHECK(t.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
        CHECK(t.scalar(QStringLiteral("复检.ok")).value(0).toBool());
        double dMm = 0.0, dDeg = 0.0;   // 20261011 ZJH 场景里的真实残差
        rig.scene.residual(rig.pStage->axis(), &dMm, &dDeg);
        CHECK(dMm < 0.005);
        CHECK(dDeg < 0.005);
    }
}

TEST_CASE("Q2a-T5 标定动作: 有相机没有对象位置——标定走位报配置错并点名，平台不动、不拍") {
    quartz::test::AsmStepRig rig(1);
    AssemblyDef def = rig.pRt->def();
    def.vecPositions[0].strCamera = QStringLiteral("相机9");   // 20261011 ZJH 目标1 换到一台只看目标的相机
    rig.pRt->setDef(def);
    const Axis3 a0 = rig.pStage->axis();
    const int nSnaps0 = rig.pPort->snaps();
    const int nMoves0 = rig.pStage->moveCount();
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    CHECK(pWalk->strErr.contains(QStringLiteral("相机9")));
    CHECK(t.scalar(QStringLiteral("标定走位.err")).value(0).toInt() == static_cast<int>(AsmErr::Config));
    CHECK(rig.pPort->snaps() == nSnaps0);
    CHECK(rig.pStage->moveCount() == nMoves0);
    CHECK(rig.pStage->axis().dX == a0.dX);
    CHECK_FALSE(t.scalar(QStringLiteral("存标定.ok")).value(0).toBool());   // 20261011 ZJH 下游跟着不成
}

TEST_CASE("Q2a-T5 标定动作: 「目标沿用对象」关掉——只写「相机/对象」，目标的标定与目标 Mark 都不动") {
    quartz::test::AsmStepRig rig(1);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    rig.setParams(trunk::kCalibSave, {{QStringLiteral("targetFollowsObject"), false}});
    REQUIRE(rig.run(AsmAction::Target).bOk);
    CalibInfo tarBefore;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &tarBefore));
    rig.pRt->calib().setCalibFor(QStringLiteral("相机1"), AsmRole::Object, CalibInfo());   // 20261011 ZJH 对象那份先作废：看得出标定之后写了新的
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);
    CalibInfo obj, tar;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, &obj));
    CHECK(obj.bValid);
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &tar));
    CHECK(tar.vBenchPlatform.dX == tarBefore.vBenchPlatform.dX);   // 20261011 ZJH 目标那份原样
    CHECK(tar.vBenchImage.dX == tarBefore.vBenchImage.dX);
    CHECK(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);   // 20261011 ZJH 目标 Mark 不作废
}

TEST_CASE("Q2a-T5 标定动作: 走位中途停止——标定走位记被中止，标定库不动") {
    quartz::test::AsmStepRig rig(1);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    voidAllCalibs(rig);
    int nMoved = 0;   // 20261011 ZJH 走了几步
    rig.pStage->setMovedFn([&](const quartz::align::AxisVec&) {   // 20261011 ZJH Q4-T3：到位回调交实轴
        if (++nMoved == 3) rig.bStop.store(true);   // 20261011 ZJH 第 3 步到位时按停止
    });
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    rig.pStage->setMovedFn(nullptr);
    rig.bStop.store(false);
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    CHECK(pWalk->status == quartz::abi::ToolStatus::Aborted);
    CHECK(nMoved <= 4);   // 20261011 ZJH 停下了，没有走完 12 步
    CalibInfo obj;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, &obj));
    CHECK_FALSE(obj.bValid);   // 20261011 ZJH 还是作废的那份
}

// ============================================================================
// 20261011 ZJH Q4-T5 物理平台的标定与全流程（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.4）：
// 标定走位在虚拟 XYD 生成、经平台换算逐点逆解成实轴下发；仿真平台存实轴，场景按正解后的虚拟位姿出 Mark
// ============================================================================

namespace {

// 20261011 ZJH 一种物理平台
quartz::align::StageParam stageOf(quartz::align::StageKind eKind, quartz::align::UvwLayout eLayout = quartz::align::UvwLayout::X1X2Y,
                                  quartz::align::UvwSlider eSlider = quartz::align::UvwSlider::Fixed) {
    quartz::align::StageParam p;
    p.eKind = eKind;
    p.uvw = quartz::align::uvwDefaultParam(eLayout);
    p.uvw.eSlider = eSlider;
    return p;
}

}   // namespace

TEST_CASE("Q4-T5 物理平台的标定与全流程（步进夹具，N = 2）：UVW 三构型 × 两种滑块与 θXY——按「标定」走一遍 H 与真标定吻合、平台回到基准；全流程收敛、真实残差 < 0.005 mm / 0.005°") {
    using quartz::align::StageKind;
    using quartz::align::UvwLayout;
    using quartz::align::UvwSlider;
    struct Case {
        const char* szName;
        quartz::align::StageParam stage;
    };
    const Case arr[] = {
        {"UVW X1X2Y 固定滑块", stageOf(StageKind::Uvw, UvwLayout::X1X2Y, UvwSlider::Fixed)},
        {"UVW X1X2Y 移动滑块", stageOf(StageKind::Uvw, UvwLayout::X1X2Y, UvwSlider::Moving)},
        {"UVW XY1Y2 固定滑块", stageOf(StageKind::Uvw, UvwLayout::XY1Y2, UvwSlider::Fixed)},
        {"UVW XY1Y2 移动滑块", stageOf(StageKind::Uvw, UvwLayout::XY1Y2, UvwSlider::Moving)},
        {"UVW X1X2Y1Y2 固定滑块", stageOf(StageKind::Uvw, UvwLayout::X1X2Y1Y2, UvwSlider::Fixed)},
        {"UVW X1X2Y1Y2 移动滑块", stageOf(StageKind::Uvw, UvwLayout::X1X2Y1Y2, UvwSlider::Moving)},
        {"θXY", stageOf(StageKind::Dxy)},
    };
    for (const Case& c : arr) {
        INFO(std::string(c.szName));
        quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, c.stage);
        rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});   // 20261011 ZJH 用例不等平台稳定
        voidAllCalibs(rig);                                                      // 20261011 ZJH 从没标定起
        const Axis3 a0 = rig.virtualPose();                                      // 20261011 ZJH 基准位姿（虚拟）
        const quartz::align::AxisVec ax0 = rig.pStage->axes();                   // 20261011 ZJH 基准实轴
        quartz::abi::ResultTable t;
        const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
        for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
            const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
            REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
            INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
            CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
        }
        // 20261011 ZJH 标定的 H 与真标定吻合（走位的虚拟位姿经逆解 → 实轴 → 正解还原，误差在 1e-12 量级）
        for (int p = 1; p <= 2; ++p) {
            CalibInfo obj;
            REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机%1").arg(p), AsmRole::Object, &obj));
            CHECK(obj.bValid);
            CHECK(hDiff(obj, rig.scene.trueCalib(p, a0)) <= 1e-9);
            CHECK(obj.axisBench.dX == doctest::Approx(a0.dX).scale(1.0));   // 20261011 ZJH Q = 虚拟基准位姿（不是实轴）
            CHECK(obj.axisBench.dD == doctest::Approx(a0.dD).scale(1.0));
        }
        // 20261011 ZJH 走完回到基准：实轴逐根回到起点
        const quartz::align::AxisVec axEnd = rig.pStage->axes();
        REQUIRE(axEnd.nCount == ax0.nCount);
        for (int i = 0; i < ax0.nCount; ++i) CHECK(axEnd.arrV[static_cast<std::size_t>(i)] == doctest::Approx(ax0.arrV[static_cast<std::size_t>(i)]).scale(1.0));
        // 20261011 ZJH 全流程：收敛、复检通过、场景里真实残差（按实轴正解出的虚拟位姿）< 0.005 mm / 0.005°
        quartz::abi::ResultTable tf;
        rig.run(AsmAction::Full, &tf);
        INFO("闭环：", tf.scalar(QStringLiteral("闭环对位.err")).value(0).toInt());
        CHECK(tf.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
        CHECK(tf.scalar(QStringLiteral("复检.ok")).value(0).toBool());
        double dMm = 0.0, dDeg = 0.0;
        rig.scene.residual(rig.virtualPose(), &dMm, &dDeg);
        CHECK(dMm < 0.005);
        CHECK(dDeg < 0.005);
        // 20261011 ZJH 闭环节点的实轴目标 = 平台最后的实轴（走到率 1）
        const int nAxes = tf.scalar(QStringLiteral("闭环对位.stageAxisCount")).value(0).toInt();
        CHECK(nAxes == quartz::align::stageAxisCount(c.stage));
        const quartz::align::AxisVec axNow = rig.pStage->axes();
        for (int i = 0; i < nAxes && i < axNow.nCount; ++i) {
            CHECK(tf.scalar(QStringLiteral("闭环对位.stageAxis%1").arg(i + 1)).value(0).toDouble() == doctest::Approx(axNow.arrV[static_cast<std::size_t>(i)]).scale(1.0));
        }
    }
}

TEST_CASE("Q4-T5 物理平台：拍照时实轴读数与机构对不上（正解无解）——拍照失败并点名「正解」，不拿 0 当轴位") {
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stageOf(quartz::align::StageKind::Uvw, quartz::align::UvwLayout::X1X2Y, quartz::align::UvwSlider::Moving));
    quartz::align::AxisVec bad;   // 20261011 ZJH X1、X2 之差 120 mm：移动滑块缺省几何下无解
    bad.nCount = 3;
    bad.arrV = {100.0, -20.0, 0.0, 0.0};
    rig.pStage->setAxes(bad);
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Target, &t);
    CHECK_FALSE(rep.bOk);
    CHECK(t.scalar(QStringLiteral("拍照定位·目标.err")).value(0).toInt() == static_cast<int>(AsmErr::CaptureFailed));
    const auto* pNode = quartz::test::asmNodeOf(rep, QStringLiteral("拍照定位·目标"));
    REQUIRE(pNode != nullptr);
    CHECK(pNode->strErr.contains(QStringLiteral("正解")));
    CHECK(rig.pPort->snaps() == 0);   // 20261011 ZJH 读轴就失败了：一张都没拍
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（X-1 = A-1 / B-2；A-2）
// ============================================================================

TEST_CASE("Q4R-X1 「计算」转不到（UVW 目标转角超出允许）：判 NG（8）且照样写回引擎变量的最近一次输出——看板据此出「转不到」一行，不留上一单的数") {
    using quartz::align::StageKind;
    using quartz::align::UvwLayout;
    using quartz::align::UvwSlider;
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stageOf(StageKind::Uvw, UvwLayout::X1X2Y, UvwSlider::Fixed));
    rig.def.limits.dMaxD = 20.0;   // 20261012 ZJH 超限放宽到 20°：靠允许转角（10°）兜底（评审 A 的场景）
    rig.def.limits.dMinD = -20.0;
    rig.pRt->setDef(rig.def);
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    REQUIRE(rig.run(AsmAction::Compute).bOk);
    CHECK(std::fabs(rig.pRt->vars().snapshot().axisOutput.dD) < 2.0);   // 20261012 ZJH 第一单正常
    rig.scene.setupPoints(2, 0.3, -0.2, 12.0);   // 20261012 ZJH 第二单：产品转了 12°
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    quartz::abi::ResultTable t;
    rig.run(AsmAction::Compute, &t);
    CHECK(t.scalar(trunk::kMotionOut + QStringLiteral(".err")).value(0).toInt() == static_cast<int>(AsmErr::OverRun));
    CHECK(std::fabs(rig.pRt->vars().snapshot().axisOutput.dD) > 10.0);   // 20261012 ZJH 写回了这一单的 A（转 −12°；原来留着上一单的 −0.8° 左右）
}

TEST_CASE("Q4R-A2 标定走位先把全部走位点逆解核一遍：转不到的点在动平台之前点名（平台一步没动、报配置错）；读基准轴位时正解失败报拍照失败（不是运动超时）") {
    using quartz::align::StageKind;
    using quartz::align::UvwLayout;
    using quartz::align::UvwSlider;
    quartz::align::StageParam st = stageOf(StageKind::Uvw, UvwLayout::X1X2Y, UvwSlider::Fixed);
    st.uvw.dMaxDeg = 0.3;   // 20261012 ZJH 走位的转角 ±0.5° 超出允许
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.2, true, st);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}, {QStringLiteral("stepD"), 0.5}});
    voidAllCalibs(rig);
    const int nMoves0 = rig.pStage->moveCount();
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    CHECK_FALSE(rep.bOk);
    CHECK(rig.pStage->moveCount() == nMoves0);   // 20261012 ZJH 平台一步没动（原来走了几步才在下发时发现）
    CHECK(t.scalar(trunk::kCalibWalk + QStringLiteral(".err")).value(0).toInt() == static_cast<int>(AsmErr::Config));
    const auto* pNode = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pNode != nullptr);
    INFO(pNode->strErr.toStdString());
    CHECK(pNode->strErr.contains(QStringLiteral("走位")));
    CHECK(pNode->strErr.contains(QStringLiteral("平台没动")));
    // 20261012 ZJH 读基准轴位就失败（读数与机构对不上）：报拍照失败，不报运动超时
    quartz::test::AsmStepRig rig2(2, 0.3, -0.2, 0.8, true, stageOf(StageKind::Uvw, UvwLayout::X1X2Y, UvwSlider::Moving));
    quartz::align::AxisVec bad;   // 20261012 ZJH X1、X2 之差 120 mm：移动滑块缺省几何下无解
    bad.nCount = 3;
    bad.arrV = {100.0, -20.0, 0.0, 0.0};
    rig2.pStage->setAxes(bad);
    quartz::abi::ResultTable t2;
    rig2.run(AsmAction::Calibrate, &t2);
    CHECK(t2.scalar(trunk::kCalibWalk + QStringLiteral(".err")).value(0).toInt() == static_cast<int>(AsmErr::CaptureFailed));
}

// ============================================================================
// 20261012 ZJH Q9a-T1 机械手平台的标定与全流程（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.1、裁定 Q9a-R1 / R2）：
// 平面机械手在虚拟 XYθ 里就是一台 XYθ——标定走位逐点经「平台 → 控制器」换算下发、仿真平台存控制器 X / Y / Rz，场景按换回来的虚拟位姿出 Mark。
// 基座放在控制器 (−300, 0)（工作区离基座 300 mm，像现场的 SCARA），工作范围 150–500 mm
// ============================================================================

namespace {

// 20261012 ZJH 机械手平台：基座 (−300, 0)、工作范围 [dRMin, dRMax]，其余缺省（轴向 (+1, −1, −1)）
quartz::align::StageParam robotStageOf(double dRMin = 150.0, double dRMax = 500.0) {
    quartz::align::StageParam p;                            // 20261012 ZJH 物理平台参数
    p.eKind = quartz::align::StageKind::Robot;              // 20261012 ZJH 机械手
    p.robot.vBase = quartz::align::Vec2{-300.0, 0.0};       // 20261012 ZJH 基座在控制器坐标
    p.robot.dRMin = dRMin;                                  // 20261012 ZJH 内半径
    p.robot.dRMax = dRMax;                                  // 20261012 ZJH 外半径
    return p;                                               // 20261012 ZJH 交回
}

}   // namespace

TEST_CASE("Q9a-T1 robot stage calibration and full flow (step rig, N = 2): calibration walk through the controller conversion reproduces the true H and returns to the bench; full flow converges with true residual < 0.005 mm / 0.005 deg; controller axes in the loop output") {
    const quartz::align::StageParam stage = robotStageOf();
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stage);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});   // 20261012 ZJH 用例不等平台稳定
    voidAllCalibs(rig);                                                      // 20261012 ZJH 从没标定起
    const Axis3 a0 = rig.virtualPose();                                      // 20261012 ZJH 基准位姿（虚拟）
    const quartz::align::AxisVec ax0 = rig.pStage->axes();                   // 20261012 ZJH 基准时的控制器 X / Y / Rz
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    // 20261012 ZJH 标定的 H 与真标定吻合、Q = 虚拟基准位姿
    for (int p = 1; p <= 2; ++p) {
        CalibInfo obj;
        REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机%1").arg(p), AsmRole::Object, &obj));
        CHECK(obj.bValid);
        CHECK(hDiff(obj, rig.scene.trueCalib(p, a0)) <= 1e-9);
        CHECK(obj.axisBench.dX == doctest::Approx(a0.dX).scale(1.0));
        CHECK(obj.axisBench.dD == doctest::Approx(a0.dD).scale(1.0));
    }
    // 20261012 ZJH 走完回到基准：控制器三根轴逐根回到起点
    const quartz::align::AxisVec axEnd = rig.pStage->axes();
    REQUIRE(axEnd.nCount == 3);
    for (int i = 0; i < 3; ++i) CHECK(axEnd.arrV[static_cast<std::size_t>(i)] == doctest::Approx(ax0.arrV[static_cast<std::size_t>(i)]).scale(1.0));
    // 20261012 ZJH 全流程：收敛、复检通过、真实残差 < 0.005 mm / 0.005°
    quartz::abi::ResultTable tf;
    rig.run(AsmAction::Full, &tf);
    INFO("闭环：", tf.scalar(QStringLiteral("闭环对位.err")).value(0).toInt());
    CHECK(tf.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(tf.scalar(QStringLiteral("复检.ok")).value(0).toBool());
    double dMm = 0.0, dDeg = 0.0;
    rig.scene.residual(rig.virtualPose(), &dMm, &dDeg);
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
    // 20261012 ZJH 闭环节点的实轴目标 = 控制器 X / Y / Rz（走到率 1：就是平台最后的读数）；= sign ⊙ 虚拟位姿
    CHECK(tf.scalar(QStringLiteral("闭环对位.stageAxisCount")).value(0).toInt() == 3);
    const quartz::align::AxisVec axNow = rig.pStage->axes();
    const Axis3 vNow = rig.virtualPose();
    for (int i = 0; i < 3; ++i) {
        CHECK(tf.scalar(QStringLiteral("闭环对位.stageAxis%1").arg(i + 1)).value(0).toDouble() == doctest::Approx(axNow.arrV[static_cast<std::size_t>(i)]).scale(1.0));
    }
    CHECK(axNow.arrV[1] == doctest::Approx(-vNow.dY).scale(1.0));   // 20261012 ZJH 控制器 Y = −平台 y
    CHECK(axNow.arrV[2] == doctest::Approx(-vNow.dD).scale(1.0));   // 20261012 ZJH 控制器 Rz = −平台 d
}

TEST_CASE("Q9a-T1 robot stage: a closed-loop target outside the working range is refused before anything moves, naming the distance and the range") {
    // 20261012 ZJH 工作范围收成 299.95–300.05 mm：基准位置（离基座 300 mm）够得着，闭环要走的 0.3 mm 级位移够不着
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, robotStageOf(299.95, 300.05));
    const quartz::align::AxisVec ax0 = rig.pStage->axes();   // 20261012 ZJH 起点
    const int nMoves = rig.pStage->moveCount();               // 20261012 ZJH 下发次数
    quartz::abi::ResultTable tf;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Full, &tf);
    const auto* pLoop = quartz::test::asmNodeOf(rep, trunk::kLoop);
    REQUIRE(pLoop != nullptr);
    INFO(pLoop->strErr.toStdString());
    // 20261012 ZJH 够不着 = 超限判 NG（同 UVW 转不到：工件 / 设定的事，不是干不成），没收敛
    CHECK(tf.scalar(QStringLiteral("闭环对位.err")).value(0).toInt() == static_cast<int>(AsmErr::OverRun));
    CHECK_FALSE(tf.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(pLoop->strErr.contains(QStringLiteral("够不着")));
    CHECK(pLoop->strErr.contains(QStringLiteral("299.95–300.05")));
    CHECK(rig.pStage->moveCount() == nMoves);   // 20261012 ZJH 一步都没走
    const quartz::align::AxisVec axEnd = rig.pStage->axes();
    for (int i = 0; i < 3; ++i) CHECK(axEnd.arrV[static_cast<std::size_t>(i)] == ax0.arrV[static_cast<std::size_t>(i)]);
}

// ============================================================================
// 20261012 ZJH Q9b-T1 读回轴位拟合（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.3、裁定 Q9b-R6 / R9）
// ============================================================================

namespace {

// 20261012 ZJH 机械手式走位：每步实走 = 命令 + 偏差（偏差表按步循环取：XY ±15 µm、Rz ±0.015°），像点按实走拍、读回轴位记实走；
// 求精按 fit 口径一次次滚出来（B 估计也用 fit 口径）
AsmCalibCamWalk walkInSceneJitter(quartz::test::AsmVirtualScene& scene, int nPoint, const Axis3& base, const AsmCalibWalkSettings& s,
                                  const AsmCalibFitOpt& fit) {
    static const double s_arrErr[][3] = {{0.007, -0.005, 0.002},  {0.012, -0.009, 0.004},   {-0.015, 0.004, -0.006}, {0.008, 0.013, 0.003},
                                         {-0.011, -0.014, 0.005}, {0.014, 0.007, -0.004},   {-0.006, 0.013, 0.006},  {0.013, -0.012, -0.003},
                                         {-0.013, 0.010, 0.002},  {0.009, -0.011, 0.012},   {-0.010, 0.012, -0.015}, {0.005, 0.006, 0.001},
                                         {0.011, 0.004, 0.009},   {-0.008, -0.012, -0.007}, {0.003, 0.009, 0.004}};
    constexpr int kErrCount = static_cast<int>(sizeof(s_arrErr) / sizeof(s_arrErr[0]));   // 20261012 ZJH 偏差表长度
    int nStep = 0;   // 20261012 ZJH 走到第几步（取偏差用）
    auto actualOf = [&nStep](const Axis3& a) {
        const double* pErr = s_arrErr[nStep++ % kErrCount];   // 20261012 ZJH 这一步的偏差
        return Axis3{a.dX + pErr[0], a.dY + pErr[1], a.dD + pErr[2]};
    };
    const quartz::align::PlatformParam plat;   // 20261012 ZJH XYD、轴向与场景同（+1, −1, −1）
    AsmCalibCamWalk w;                          // 20261012 ZJH 结果
    w.strCamera = QStringLiteral("相机%1").arg(nPoint);
    w.strPosition = QStringLiteral("对象%1").arg(nPoint);
    w.nImageW = scene.vecCam.at(static_cast<std::size_t>(nPoint - 1)).nWidth;
    w.nImageH = scene.vecCam.at(static_cast<std::size_t>(nPoint - 1)).nHeight;
    w.axisBase = base;
    std::vector<Axis3> vecPlan;   // 20261012 ZJH 12 个命令走位
    QString strWhy;
    REQUIRE_MESSAGE(asmCalibWalkPlan(base, s, plat, &vecPlan, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(vecPlan.size() == 12u);
    for (const Axis3& a : vecPlan) {
        const Axis3 act = actualOf(a);           // 20261012 ZJH 实走
        double dX = 0.0, dY = 0.0, dDeg = 0.0;   // 20261012 ZJH 像素与角度
        scene.markPixel(nPoint, nPoint, false, act, &dX, &dY, &dDeg);
        w.vecImg.push_back(Vec2{dX, dY});
        w.vecAxes.push_back(act);                // 20261012 ZJH 读回 = 实走
    }
    // 20261012 ZJH 求精：第 k 次用前 k 次求精之后的 B 估计出 3 个命令轴位，实走同样带偏差
    for (int k = 0; k < s.nRefineTimes; ++k) {
        AsmCalibCamResult cur;   // 20261012 ZJH 到目前为止的解
        REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &cur, &strWhy, k, fit) == AsmErr::None, strWhy.toStdString());
        std::vector<Axis3> vecRef;   // 20261012 ZJH 3 个求精轴位
        REQUIRE_MESSAGE(asmCalibRefinePlan(base, cur.info.vBenchPlatform, s, plat, &vecRef, &strWhy) == AsmErr::None, strWhy.toStdString());
        REQUIRE(vecRef.size() == 3u);
        std::vector<Vec2> vecImg;    // 20261012 ZJH 3 个像点
        std::vector<Axis3> vecAx;    // 20261012 ZJH 3 个读回轴位
        for (const Axis3& a : vecRef) {
            const Axis3 act = actualOf(a);
            double dX = 0.0, dY = 0.0, dDeg = 0.0;
            scene.markPixel(nPoint, nPoint, false, act, &dX, &dY, &dDeg);
            vecImg.push_back(Vec2{dX, dY});
            vecAx.push_back(act);
        }
        w.vecRefine.push_back(vecImg);
        w.vecRefineAxes.push_back(vecAx);
    }
    return w;   // 20261012 ZJH 返回
}

// 20261012 ZJH 两份标定把同一组像素换到世界的最大差（mm）
double worldGap(const quartz::test::AsmVirtualScene& scene, const CalibInfo& a, const CalibInfo& b) {
    double dMax = 0.0;   // 20261012 ZJH 最大差
    for (const Vec2& px : {Vec2{100.0, 200.0}, Vec2{1224.0, 1024.0}, Vec2{2300.0, 1900.0}}) {
        const Vec2 ga = worldOf(scene, a, px), gb = worldOf(scene, b, px);
        dMax = std::max(dMax, std::hypot(ga.dX - gb.dX, ga.dY - gb.dY));
    }
    return dMax;   // 20261012 ZJH 返回
}

// 20261012 ZJH 拟合口径（逻辑平台缺省：XYD、轴向 (+1, −1, −1)、D 直接驱动，与虚拟场景同）
AsmCalibFitOpt fitOf(AsmCalibFit eFit) {
    AsmCalibFitOpt f;   // 20261012 ZJH 结果
    f.eFit = eFit;
    return f;           // 20261012 ZJH 返回
}

}   // namespace

TEST_CASE("Q9b-T1 拟合口径：0 自动 → 机械手读回、XYθ / UVW / θXY 命令；1 / 2 照选；越界按自动；显示文字") {
    const quartz::align::StageParam robot = robotStageOf();   // 20261012 ZJH 机械手
    quartz::align::StageParam xyd;                             // 20261012 ZJH 缺省 XYθ
    quartz::align::StageParam uvw;
    uvw.eKind = quartz::align::StageKind::Uvw;
    quartz::align::StageParam dxy;
    dxy.eKind = quartz::align::StageKind::Dxy;
    CHECK(asmCalibFitResolve(0, robot) == AsmCalibFit::Measured);
    CHECK(asmCalibFitResolve(0, xyd) == AsmCalibFit::Command);
    CHECK(asmCalibFitResolve(0, uvw) == AsmCalibFit::Command);
    CHECK(asmCalibFitResolve(0, dxy) == AsmCalibFit::Command);
    CHECK(asmCalibFitResolve(1, robot) == AsmCalibFit::Command);   // 20261012 ZJH 照选
    CHECK(asmCalibFitResolve(2, xyd) == AsmCalibFit::Measured);
    CHECK(asmCalibFitResolve(7, robot) == AsmCalibFit::Measured);  // 20261012 ZJH 越界按自动
    CHECK(asmCalibFitResolve(-1, xyd) == AsmCalibFit::Command);
    CHECK(asmCalibFitText(AsmCalibFit::Auto) == QStringLiteral("自动"));
    CHECK(asmCalibFitText(AsmCalibFit::Command) == QStringLiteral("命令步长"));
    CHECK(asmCalibFitText(AsmCalibFit::Measured) == QStringLiteral("读回轴位"));
}

TEST_CASE("Q9b-T1 读回拟合（虚拟场景，每步实走带 ±15 µm / ±0.015° 偏差、轴向 +1 −1 −1）：读回口径与真标定吻合、Q = 第 0 步读回、残差为零；同一组走位按命令口径偏出 1 µm 以上") {
    quartz::test::AsmVirtualScene scene;
    scene.setupPoints(2, 0.3, -0.2, 0.8);
    const Axis3 base{0.4, -0.3, 0.2};   // 20261012 ZJH 基准轴位（命令）
    AsmCalibWalkSettings s;             // 20261012 ZJH 缺省步长 0.2 / 0.2 / 0.5
    for (int p = 1; p <= 2; ++p) {
        INFO("点 ", p);
        const AsmCalibCamWalk w = walkInSceneJitter(scene, p, base, s, fitOf(AsmCalibFit::Measured));
        AsmCalibCamResult r;
        QString strWhy;
        REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 1760000000789, &r, &strWhy, -1, fitOf(AsmCalibFit::Measured)) == AsmErr::None,
                        strWhy.toStdString());
        CHECK(r.eFit == AsmCalibFit::Measured);
        const Axis3 a0 = w.vecAxes.at(0);      // 20261012 ZJH 第 0 步读回（实走，带偏差）
        CHECK(r.info.axisBench.dX == a0.dX);   // 20261012 ZJH Q = 第 0 步读回，不是命令的基准
        CHECK(r.info.axisBench.dY == a0.dY);
        CHECK(r.info.axisBench.dD == a0.dD);
        const CalibInfo truth = scene.trueCalib(p, a0);   // 20261012 ZJH 真标定
        CHECK(hDiff(r.info, truth) <= 1e-12);
        CHECK(worldGap(scene, r.info, truth) <= 1e-9);
        REQUIRE(r.extra.vecResidual.size() == 9);
        CHECK(r.extra.dMaxResidual < 1e-9);   // 20261012 ZJH 残差按读回位移算：零
        CHECK(r.info.dImageToPlatformDeg == doctest::Approx(scene.vecCam[static_cast<std::size_t>(p - 1)].dRotDeg).epsilon(1e-9));
        // 20261012 ZJH 对照：同一组走位按命令口径——H 把实走的偏差当成步长、B 按命令转角，世界坐标偏出 1 µm 以上
        AsmCalibCamResult rc;
        REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &rc, &strWhy, -1, fitOf(AsmCalibFit::Command)) == AsmErr::None,
                        strWhy.toStdString());
        CHECK(rc.eFit == AsmCalibFit::Command);
        const CalibInfo truthCmd = scene.trueCalib(p, base);   // 20261012 ZJH 命令口径的 Q 是命令基准
        MESSAGE("命令口径：世界坐标偏 ", worldGap(scene, rc.info, truthCmd), " mm，最大拟合残差 ", rc.extra.dMaxResidual, " mm");
        CHECK(worldGap(scene, rc.info, truthCmd) > 0.001);
        CHECK(rc.extra.dMaxResidual > 0.001);
    }
}

TEST_CASE("Q9b-T1 读回口径的求精：一步一解——求精两次（求精角 2°，实走带偏差）B 仍与真标定吻合、求精增量 = 新旧 B 之差；求精缺读回轴位报标定失败并点名") {
    quartz::test::AsmVirtualScene scene;
    scene.setupPoints(1, 0.3, -0.2, 0.8);
    const Axis3 base{0.0, 0.0, 0.0};
    AsmCalibWalkSettings s;
    s.nRefineTimes = 2;      // 20261012 ZJH 求精两次
    s.dRefineDeg = 2.0;      // 20261012 ZJH 求精角 2°
    const AsmCalibFitOpt fit = fitOf(AsmCalibFit::Measured);
    const AsmCalibCamWalk w = walkInSceneJitter(scene, 1, base, s, fit);
    REQUIRE(w.vecRefine.size() == 2u);
    REQUIRE(w.vecRefineAxes.size() == 2u);
    AsmCalibCamResult r1, r2;   // 20261012 ZJH 求精一次 / 两次
    QString strWhy;
    REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &r1, &strWhy, 1, fit) == AsmErr::None, strWhy.toStdString());
    REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &r2, &strWhy, -1, fit) == AsmErr::None, strWhy.toStdString());
    const CalibInfo truth = scene.trueCalib(1, w.vecAxes.at(0));   // 20261012 ZJH 真标定（Q = 第 0 步读回）
    CHECK(worldGap(scene, r2.info, truth) <= 1e-9);   // 20261012 ZJH 最后一次求精的 B 仍准（读回的转角与平移都扣了）
    // 20261012 ZJH 求精增量 = 这一次的 B − 上一次的 B
    CHECK(r2.info.vRefineOffset.dX == doctest::Approx(r2.info.vBenchPlatform.dX - r1.info.vBenchPlatform.dX).epsilon(1e-12).scale(1.0));
    CHECK(r2.info.vRefineOffset.dY == doctest::Approx(r2.info.vBenchPlatform.dY - r1.info.vBenchPlatform.dY).epsilon(1e-12).scale(1.0));
    // 20261012 ZJH 求精的像点有、读回轴位没有：报标定失败，点名相机与第几次
    AsmCalibCamWalk wNoAxes = w;
    wNoAxes.vecRefineAxes.clear();
    AsmCalibCamResult rBad;
    CHECK(asmSolveCalibCam(wNoAxes, s, quartz::align::HomographyDof::Auto, 0, &rBad, &strWhy, -1, fit) == AsmErr::CalibFailed);
    CHECK(strWhy.contains(QStringLiteral("相机1")));
    CHECK(strWhy.contains(QStringLiteral("第 1 次求精")));
    // 20261012 ZJH 命令口径不看读回轴位：照样求得出
    CHECK(asmSolveCalibCam(wNoAxes, s, quartz::align::HomographyDof::Auto, 0, &rBad, &strWhy, -1, fitOf(AsmCalibFit::Command)) == AsmErr::None);
    // 20261012 ZJH 带定位噪声（0.05 px）：每次求精解出的 B 都不同——求精增量逐位等于这一次与上一次 B 之差、且不为零
    quartz::test::AsmVirtualScene sceneNoisy;
    sceneNoisy.setupPoints(1, 0.3, -0.2, 0.8);
    sceneNoisy.dNoisePx = 0.05;
    const AsmCalibCamWalk wNoisy = walkInSceneJitter(sceneNoisy, 1, base, s, fit);
    AsmCalibCamResult n1, n2;   // 20261012 ZJH 求精一次 / 两次
    REQUIRE_MESSAGE(asmSolveCalibCam(wNoisy, s, quartz::align::HomographyDof::Auto, 0, &n1, &strWhy, 1, fit) == AsmErr::None, strWhy.toStdString());
    REQUIRE_MESSAGE(asmSolveCalibCam(wNoisy, s, quartz::align::HomographyDof::Auto, 0, &n2, &strWhy, -1, fit) == AsmErr::None, strWhy.toStdString());
    CHECK(n2.info.vRefineOffset.dX == n2.info.vBenchPlatform.dX - n1.info.vBenchPlatform.dX);
    CHECK(n2.info.vRefineOffset.dY == n2.info.vBenchPlatform.dY - n1.info.vBenchPlatform.dY);
    CHECK(std::hypot(n2.info.vRefineOffset.dX, n2.info.vRefineOffset.dY) > 1e-9);
}

TEST_CASE("Q9b-T1 读回口径的拒绝：D 轴直线驱动报配置错（读数是行程不是角度）；读回轴位不足 12 个报标定失败——都点名相机") {
    quartz::test::AsmVirtualScene scene;
    scene.setupPoints(1, 0.3, -0.2, 0.8);
    const Axis3 base{0.0, 0.0, 0.0};
    AsmCalibWalkSettings s;
    const AsmCalibCamWalk w = walkInSceneJitter(scene, 1, base, s, fitOf(AsmCalibFit::Measured));
    AsmCalibFitOpt fitLine = fitOf(AsmCalibFit::Measured);
    fitLine.plat.eDDrive = quartz::align::DDriveType::Line;   // 20261012 ZJH D 轴直线驱动
    AsmCalibCamResult r;
    QString strWhy;
    CHECK(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &r, &strWhy, -1, fitLine) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("相机1")));
    CHECK(strWhy.contains(QStringLiteral("直线驱动")));
    AsmCalibCamWalk wShort = w;   // 20261012 ZJH 读回轴位只剩 11 个
    wShort.vecAxes.pop_back();
    CHECK(asmSolveCalibCam(wShort, s, quartz::align::HomographyDof::Auto, 0, &r, &strWhy, -1, fitOf(AsmCalibFit::Measured)) == AsmErr::CalibFailed);
    CHECK(strWhy.contains(QStringLiteral("相机1")));
    CHECK(strWhy.contains(QStringLiteral("11")));
    // 20261012 ZJH 命令口径不看读回：照样求得出
    CHECK(asmSolveCalibCam(wShort, s, quartz::align::HomographyDof::Auto, 0, &r, &strWhy, -1, fitOf(AsmCalibFit::Command)) == AsmErr::None);
}

TEST_CASE("Q9b-T1 标定求解的拟合口径（步进夹具 N = 2，平台走到率 0.98——每步只走九成八）：机械手自动走读回（求精一次）存下的 H 与真标定吻合；改成命令步长偏出；XYθ 自动走命令偏出、改成读回吻合") {
    struct Case {
        bool bRobot;   // 20261012 ZJH 机械手平台
        int  nFit;     // 20261012 ZJH 「标定求解」的 fitAxes
        bool bExact;   // 20261012 ZJH 应与真标定吻合
    };
    for (const Case c : {Case{true, 0, true}, Case{true, 1, false}, Case{false, 0, false}, Case{false, 2, true}}) {
        INFO("机械手 ", c.bRobot, "，fitAxes ", c.nFit);
        quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, c.bRobot ? robotStageOf() : quartz::align::StageParam{});
        // 20261012 ZJH 用例不等平台稳定；读回口径顺带走一次求精（求精也按读回解）
        rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}, {QStringLiteral("refineTimes"), c.bExact ? 1 : 0}});
        rig.setParams(trunk::kCalibSolve, {{QStringLiteral("fitAxes"), c.nFit}});
        rig.pStage->setGain(0.98);   // 20261012 ZJH 走不到位：命令步长与实走差 2%
        // 20261012 ZJH 起点不取 0（基准轴位要真起作用：命令口径 Q = 走位前读的当前位姿）
        const Axis3 poseStart{0.4, -0.3, 0.2};
        if (c.bRobot) {
            quartz::align::AxisVec axStart;   // 20261012 ZJH 起点的控制器轴
            REQUIRE(quartz::align::stageInverse(rig.stage, quartz::align::Pose{poseStart.dX, poseStart.dY, poseStart.dD}, &axStart) == quartz::align::AlignStatus::Ok);
            rig.pStage->setAxes(axStart);
        } else {
            rig.pStage->setAxis(poseStart);
        }
        voidAllCalibs(rig);
        const Axis3 a0 = rig.virtualPose();   // 20261012 ZJH 起始位姿（第 0 步就是它：原地不动，读回 = 起始）
        quartz::abi::ResultTable t;
        const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
        for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
            const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
            REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
            INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
            CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
        }
        // 20261012 ZJH 输出里点名口径
        const QVariantList lstFit = t.scalar(QStringLiteral("标定求解.fit"));
        REQUIRE(lstFit.size() == 2);
        CHECK(lstFit.at(0).toString() == (c.bExact ? QStringLiteral("读回轴位") : QStringLiteral("命令步长")));
        // 20261012 ZJH 子步备注（阶段板卡片逐行显示它）读回口径时点名
        const QVector<AsmTraceEntry> vecTrace = rig.pRt->trace().snapshot();
        REQUIRE_FALSE(vecTrace.isEmpty());
        const AsmTraceNode* pTraceSolve = nullptr;   // 20261012 ZJH 这一轮「标定求解」的追踪
        for (const AsmTraceNode& n : vecTrace.back().vecNodes) {
            if (n.strNode == trunk::kCalibSolve) pTraceSolve = &n;
        }
        REQUIRE(pTraceSolve != nullptr);
        REQUIRE_FALSE(pTraceSolve->vecSub.isEmpty());
        CHECK(pTraceSolve->vecSub.first().strNote.contains(QStringLiteral("读回轴位拟合")) == c.bExact);
        for (int p = 1; p <= 2; ++p) {
            CalibInfo obj;
            REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("相机%1").arg(p), AsmRole::Object, &obj));
            const double dGap = hDiff(obj, rig.scene.trueCalib(p, a0));   // 20261012 ZJH H 与真标定之差
            MESSAGE("相机", p, " H 差 ", dGap);
            // 20261012 ZJH Q = 起始位姿（两种口径都是：命令口径是走位前读的当前位姿，读回口径是第 0 步读回）
            CHECK(obj.axisBench.dX == doctest::Approx(a0.dX).epsilon(1e-12).scale(1.0));
            CHECK(obj.axisBench.dY == doctest::Approx(a0.dY).epsilon(1e-12).scale(1.0));
            CHECK(obj.axisBench.dD == doctest::Approx(a0.dD).epsilon(1e-12).scale(1.0));
            CHECK(std::fabs(a0.dX - 0.4) < 1e-9);
            if (c.bExact) {
                CHECK(dGap <= 1e-9);
            } else {
                CHECK(dGap > 1e-6);
            }
        }
    }
}

TEST_CASE("Q9b-T1 标定走位求精时的旋转中心估计也按「标定求解」的拟合口径（机械手、走到率 0.98）：第一步求精的下发目标 = 按读回口径的 B 估计算出的走位；按命令口径估计会差出去") {
    const quartz::align::StageParam stage = robotStageOf();
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stage);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}, {QStringLiteral("refineTimes"), 1}});   // 20261012 ZJH 求精一次
    constexpr double kGain = 0.98;   // 20261012 ZJH 走到率：下发目标 = 上一位置 + (到位 − 上一位置) / 走到率
    rig.pStage->setGain(kGain);
    // 20261012 ZJH 起点不取 0（求精走位要按这一组的基准算）
    quartz::align::AxisVec axStart;
    REQUIRE(quartz::align::stageInverse(stage, quartz::align::Pose{0.4, -0.3, 0.2}, &axStart) == quartz::align::AlignStatus::Ok);
    rig.pStage->setAxes(axStart);
    voidAllCalibs(rig);
    const Axis3 poseStart = rig.virtualPose();                    // 20261012 ZJH 起点位姿（走位基准）
    REQUIRE(std::fabs(poseStart.dX - 0.4) < 1e-9);
    std::vector<quartz::align::AxisVec> vecMoved;                 // 20261012 ZJH 每一步到位后的控制器轴
    rig.pStage->setMovedFn([&vecMoved](const quartz::align::AxisVec& a) { vecMoved.push_back(a); });
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    rig.pStage->setMovedFn(nullptr);
    const auto* pSolve = quartz::test::asmNodeOf(rep, trunk::kCalibSolve);
    REQUIRE(pSolve != nullptr);
    CHECK(pSolve->status == quartz::abi::ToolStatus::Ok);
    REQUIRE(vecMoved.size() >= 15u);   // 20261012 ZJH 12 步走位 + 相机1 的 3 步求精（之后是相机2 的）
    // 20261012 ZJH 用记下的实走重建相机1 的走位记录（像点按场景在那一位姿算，与端口同一口径）
    AsmCalibCamWalk w;
    w.strCamera = QStringLiteral("相机1");
    w.axisBase = poseStart;
    for (std::size_t i = 0; i < 12; ++i) {
        const Axis3 pose = quartz::test::virtualPoseOf(stage, vecMoved[i]);   // 20261012 ZJH 第 i 步实走的位姿
        double dX = 0.0, dY = 0.0, dDeg = 0.0;
        rig.scene.markPixel(1, 1, false, pose, &dX, &dY, &dDeg);
        w.vecImg.push_back(Vec2{dX, dY});
        w.vecAxes.push_back(pose);
    }
    // 20261012 ZJH 第一步求精真正下发的目标（控制器轴）：由第 11、12 步到位反推
    quartz::align::AxisVec axSent = vecMoved[12];
    for (int k = 0; k < 3; ++k) {
        const std::size_t n = static_cast<std::size_t>(k);
        axSent.arrV[n] = vecMoved[11].arrV[n] + (vecMoved[12].arrV[n] - vecMoved[11].arrV[n]) / kGain;
    }
    AsmCalibWalkSettings s;   // 20261012 ZJH 节点缺省（步长 0.2 / 0.2 / 0.5、求精角 0.5°）
    s.nRefineTimes = 1;
    quartz::align::PlatformParam plat;   // 20261012 ZJH 物理平台的逻辑轴向 +1
    plat.sign = quartz::align::AxisSign{1, 1, 1};
    // 20261012 ZJH 按某个口径估计 B → 第一步求精的下发目标（控制器轴）
    auto sentBy = [&](AsmCalibFit eFit) {
        AsmCalibFitOpt fit;
        fit.eFit = eFit;
        fit.plat = plat;
        AsmCalibCamResult cur;
        QString strWhy;
        REQUIRE_MESSAGE(asmSolveCalibCam(w, s, quartz::align::HomographyDof::Auto, 0, &cur, &strWhy, 0, fit) == AsmErr::None, strWhy.toStdString());
        std::vector<Axis3> vecRef;
        REQUIRE_MESSAGE(asmCalibRefinePlan(poseStart, cur.info.vBenchPlatform, s, plat, &vecRef, &strWhy) == AsmErr::None, strWhy.toStdString());
        quartz::align::AxisVec ax;
        REQUIRE(quartz::align::stageInverse(stage, quartz::align::Pose{vecRef[0].dX, vecRef[0].dY, vecRef[0].dD}, &ax) == quartz::align::AlignStatus::Ok);
        return ax;
    };
    const quartz::align::AxisVec axMeasured = sentBy(AsmCalibFit::Measured);
    const quartz::align::AxisVec axCommand = sentBy(AsmCalibFit::Command);
    double dGapMeasured = 0.0, dGapCommand = 0.0;   // 20261012 ZJH 与真正下发的目标之差（最大分量）
    for (int k = 0; k < 3; ++k) {
        const std::size_t n = static_cast<std::size_t>(k);
        dGapMeasured = std::max(dGapMeasured, std::fabs(axMeasured.arrV[n] - axSent.arrV[n]));
        dGapCommand = std::max(dGapCommand, std::fabs(axCommand.arrV[n] - axSent.arrV[n]));
    }
    MESSAGE("第一步求精：读回口径差 ", dGapMeasured, "，命令口径差 ", dGapCommand);
    CHECK(dGapMeasured <= 1e-9);
    CHECK(dGapCommand > 1e-6);
}

// ============================================================================
// 20261012 ZJH Q9b-T2 标定点：标定来源、按生产用途存（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.1，计划 T2）
// ============================================================================

TEST_CASE("Q9b-T2 标定来源：有标定点用标定点（优先于对象位置）、其次点号最小的对象位置、都没有报配置错并说加标定点；asmCalibRoleOf / asmCalibSaveRoles 按相机的生产用途") {
    AssemblyDef def;   // 20261012 ZJH 下看只拍目标 + 标定点；上看拍对象
    def.vecPositions = {posOf(QStringLiteral("目标1"), QStringLiteral("下看"), AsmRole::Target, 1),
                        posOf(QStringLiteral("对象2"), QStringLiteral("上看"), AsmRole::Object, 2),
                        posOf(QStringLiteral("标定1"), QStringLiteral("下看"), AsmRole::Calib, 0),
                        posOf(QStringLiteral("对象1"), QStringLiteral("上看"), AsmRole::Object, 1),
                        posOf(QStringLiteral("目标2"), QStringLiteral("下看"), AsmRole::Target, 2)};
    QVector<AsmCalibTarget> vec;
    QString strWhy;
    REQUIRE_MESSAGE(asmCalibTargets(def, &vec, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strCamera == QStringLiteral("下看"));
    CHECK(vec[0].pos.strName == QStringLiteral("标定1"));   // 20261012 ZJH 只拍目标的相机：用标定点
    CHECK(vec[1].strCamera == QStringLiteral("上看"));
    CHECK(vec[1].pos.strName == QStringLiteral("对象1"));   // 20261012 ZJH 点号最小的对象位置
    // 20261012 ZJH 上看也加一个标定点：优先用它（用户专门加的）
    AssemblyDef defUp = def;
    defUp.vecPositions.push_back(posOf(QStringLiteral("标定2"), QStringLiteral("上看"), AsmRole::Calib, 0));
    REQUIRE_MESSAGE(asmCalibTargets(defUp, &vec, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[1].pos.strName == QStringLiteral("标定2"));
    // 20261012 ZJH 下看去掉标定点：只拍目标的相机标不了，点名相机、说加标定点
    AssemblyDef defNo = def;
    defNo.vecPositions.removeAt(2);
    CHECK(asmCalibTargets(defNo, &vec, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("下看")));
    CHECK(strWhy.contains(QStringLiteral("标定点")));
    // 20261012 ZJH 换平台坐标用哪份标定：标定点跟着相机的生产用途走
    CHECK(asmCalibRoleOf(def, def.vecPositions[2]) == AsmRole::Target);   // 20261012 ZJH 下看没有对象位置 → 目标那份
    CHECK(asmCalibRoleOf(def, def.vecPositions[0]) == AsmRole::Target);   // 20261012 ZJH 目标、对象原样
    CHECK(asmCalibRoleOf(def, def.vecPositions[1]) == AsmRole::Object);
    CHECK(asmCalibRoleOf(defUp, defUp.vecPositions[5]) == AsmRole::Object);   // 20261012 ZJH 上看有对象位置 → 对象那份
    // 20261012 ZJH 存哪几份：按生产用途
    CHECK(asmCalibSaveRoles(def, QStringLiteral("下看"), true) == QVector<AsmRole>{AsmRole::Target});
    CHECK(asmCalibSaveRoles(def, QStringLiteral("下看"), false) == QVector<AsmRole>{AsmRole::Target});   // 20261012 ZJH 只拍目标：不看开关
    CHECK(asmCalibSaveRoles(def, QStringLiteral("上看"), true) == QVector<AsmRole>{AsmRole::Object});    // 20261012 ZJH 上看不管目标
    AssemblyDef both;   // 20261012 ZJH 一台相机同管目标与对象
    both.vecPositions = {posOf(QStringLiteral("目标1"), QStringLiteral("相机A"), AsmRole::Target, 1),
                         posOf(QStringLiteral("对象1"), QStringLiteral("相机A"), AsmRole::Object, 1)};
    CHECK(asmCalibSaveRoles(both, QStringLiteral("相机A"), true) == QVector<AsmRole>{AsmRole::Object, AsmRole::Target});
    CHECK(asmCalibSaveRoles(both, QStringLiteral("相机A"), false) == QVector<AsmRole>{AsmRole::Object});
    CHECK(asmCalibSaveRoles(both, QStringLiteral("没这台"), true).isEmpty());
}

TEST_CASE("Q9b-T2 按标定点拍（captureRole）直接拒：标定点只在标定走位时拍——报配置错、说清楚，平台不动、引擎变量不动") {
    quartz::test::AsmStepRig rig(1);
    const int nMoves = rig.pStage->moveCount();   // 20261012 ZJH 下发次数
    std::atomic_bool bStop{false};
    AsmCaptureResult r;
    CHECK_FALSE(captureRole(*rig.pRt, AsmRole::Calib, AsmShot::Calib, 1000, bStop, &r));
    CHECK(r.eErr == AsmErr::Config);
    CHECK(r.strErr.contains(QStringLiteral("只在标定走位")));
    CHECK(rig.pStage->moveCount() == nMoves);
    CHECK(rig.pRt->vars().snapshot().mapObjects.isEmpty());
}

TEST_CASE("Q9b-T2 标定指纹不看标定点：同一台相机加一个标定点，指纹不变（EWMA 不会因此当成「标定换了」作废）") {
    quartz::test::AsmStepRig rig(2);
    const QString strBefore = rig.pRt->calibFingerprint();   // 20261012 ZJH 加之前
    REQUIRE_FALSE(strBefore.isEmpty());
    AssemblyDef def = rig.pRt->def();
    AsmPosition c = def.vecPositions.at(0);   // 20261012 ZJH 抄第一个位置的相机
    c.strName = QStringLiteral("标定1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.strStation = QStringLiteral("装配1·标定1");
    def.vecPositions.push_back(c);
    rig.pRt->setDef(def);
    CHECK(rig.pRt->calibFingerprint() == strBefore);
}

// ============================================================================
// 20261012 ZJH Q9b-T4 按标定基准位分组走位（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.2，计划 T4）
// ============================================================================

namespace {

// 20261012 ZJH 上看 / 下看场景：目标在 (−30, −20)；夹爪上的零件（对象）离目标 50 mm，平台在起点时它在上看视野中心；
// 相机 1 = 上看对着零件、相机 2 = 下看对着目标（各装得歪一点）
void sceneUpDown(quartz::test::AsmVirtualScene& s) {
    s.setupPoints(1, 50.0, 0.0, 0.8);   // 20261012 ZJH 零件 = 目标绕原点转 0.8° 再平移 (50, 0)
    quartz::test::AsmSimCamera up = s.vecCam.at(0);
    up.vCenterWorld = s.vecObject0.at(0);   // 20261012 ZJH 上看对着起点时的零件
    up.dRotDeg = 0.4;
    quartz::test::AsmSimCamera down = s.vecCam.at(0);
    down.vCenterWorld = s.vecTarget.at(0);  // 20261012 ZJH 下看对着目标
    down.dRotDeg = -0.6;
    s.vecCam = {up, down};
}

// 20261012 ZJH 上看 / 下看的位置表：目标1（下看）、对象1（上看）、标定2（下看的标定点，拍的是平台带过去的零件；设单独基准位 base2）
QVector<quartz::test::AsmRigPos> layoutUpDown(const Axis3& base2, bool bBase = true) {
    quartz::test::AsmRigPos t;
    t.strName = QStringLiteral("目标1");
    t.strCamera = QStringLiteral("下看");
    t.nCam = 2;
    t.eRole = AsmRole::Target;
    t.nPoint = 1;
    t.nScenePoint = 1;
    t.bTargetMark = true;
    quartz::test::AsmRigPos o;
    o.strName = QStringLiteral("对象1");
    o.strCamera = QStringLiteral("上看");
    o.nCam = 1;
    o.eRole = AsmRole::Object;
    o.nPoint = 1;
    o.nScenePoint = 1;
    o.bTargetMark = false;
    quartz::test::AsmRigPos c;
    c.strName = QStringLiteral("标定2");
    c.strCamera = QStringLiteral("下看");
    c.nCam = 2;
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.nScenePoint = 1;
    c.bTargetMark = false;   // 20261012 ZJH 拍的是平台带过来的零件
    c.bBase = bBase;
    c.base = base2;
    return {t, o, c};
}

}   // namespace

TEST_CASE("Q9b-T4 标定分组：没设基准位的共用一组在前；设了的按位置表顺序，基准位相同（差 < 1 µm）的并成一组；差得多分组；标不了原样报") {
    AssemblyDef def;
    def.vecPositions = {posOf(QStringLiteral("目标1"), QStringLiteral("下看"), AsmRole::Target, 1),
                        posOf(QStringLiteral("对象1"), QStringLiteral("上看"), AsmRole::Object, 1),
                        posOf(QStringLiteral("标定1"), QStringLiteral("下看"), AsmRole::Calib, 0),
                        posOf(QStringLiteral("目标2"), QStringLiteral("侧看"), AsmRole::Target, 2),
                        posOf(QStringLiteral("对象2"), QStringLiteral("侧看"), AsmRole::Object, 2),
                        posOf(QStringLiteral("目标3"), QStringLiteral("斜看"), AsmRole::Target, 3),
                        posOf(QStringLiteral("对象3"), QStringLiteral("斜看"), AsmRole::Object, 3)};
    def.vecPositions[2].bCalibBase = true;   // 20261012 ZJH 下看的标定点
    def.vecPositions[2].axisCalibBase = Axis3{50.0, 0.0, 0.0};
    def.vecPositions[4].bCalibBase = true;   // 20261012 ZJH 侧看的对象2：差 0.5 µm，并进同一组
    def.vecPositions[4].axisCalibBase = Axis3{50.0005, 0.0, 0.0};
    QVector<AsmCalibGroup> vec;
    QString strWhy;
    REQUIRE_MESSAGE(asmCalibGroups(def, &vec, &strWhy) == AsmErr::None, strWhy.toStdString());
    REQUIRE(vec.size() == 2);
    CHECK_FALSE(vec[0].bOwnBase);   // 20261012 ZJH 共用组在前：上看、斜看
    REQUIRE(vec[0].vecTargets.size() == 2);
    CHECK(vec[0].vecTargets[0].strCamera == QStringLiteral("上看"));
    CHECK(vec[0].vecTargets[1].strCamera == QStringLiteral("斜看"));
    CHECK(vec[1].bOwnBase);         // 20261012 ZJH 单独基准位那一组：下看（标定点）、侧看
    REQUIRE(vec[1].vecTargets.size() == 2);
    CHECK(vec[1].vecTargets[0].strCamera == QStringLiteral("下看"));
    CHECK(vec[1].vecTargets[0].pos.strName == QStringLiteral("标定1"));
    CHECK(vec[1].vecTargets[1].strCamera == QStringLiteral("侧看"));
    CHECK(vec[1].axisBase.dX == 50.0);
    // 20261012 ZJH 侧看差 2 µm：分开成两组（按位置表顺序：下看先）
    def.vecPositions[4].axisCalibBase.dX = 50.002;
    REQUIRE(asmCalibGroups(def, &vec, &strWhy) == AsmErr::None);
    REQUIRE(vec.size() == 3);
    CHECK(vec[1].vecTargets[0].strCamera == QStringLiteral("下看"));
    CHECK(vec[2].vecTargets[0].strCamera == QStringLiteral("侧看"));
    // 20261012 ZJH 角度差 0.002°：也分开
    def.vecPositions[4].axisCalibBase = Axis3{50.0, 0.0, 0.002};
    REQUIRE(asmCalibGroups(def, &vec, &strWhy) == AsmErr::None);
    CHECK(vec.size() == 3);
    // 20261012 ZJH 下看去掉标定点：标不了，原样报（点名下看）
    def.vecPositions.removeAt(2);
    CHECK(asmCalibGroups(def, &vec, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("下看")));
}

TEST_CASE("Q9b-T4 上看 / 下看两组走位（步进夹具）：上看原地走、下看先走到单独基准位再走 12 步、走完回起点；存成「上看/object」「下看/target」（下看 Q = 基准位）；之后拍目标、拍对象、计算出的绝对目标照走即对准") {
    const Axis3 base2{-50.0, -0.4, 0.0};   // 20261012 ZJH 下看的标定基准位：零件走到目标上方（XYθ 轴向 +1 −1 −1）
    quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    voidAllCalibs(rig);
    const Axis3 a0 = rig.virtualPose();   // 20261012 ZJH 起点
    std::vector<Axis3> vecMoved;          // 20261012 ZJH 每一步到位后的位姿
    rig.pStage->setMovedFn([&vecMoved, &rig](const quartz::align::AxisVec&) { vecMoved.push_back(rig.pStage->axis()); });
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    rig.pStage->setMovedFn(nullptr);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    // 20261012 ZJH 走法：12 步原地（上看）→ 第 13 步就是走到下看的基准位 → 12 步 → 回起点
    REQUIRE(vecMoved.size() == 25u);
    CHECK(std::hypot(vecMoved[12].dX - base2.dX, vecMoved[12].dY - base2.dY) < 1e-9);
    CHECK(std::hypot(vecMoved[11].dX - a0.dX, vecMoved[11].dY - a0.dY) < 1e-9);   // 20261012 ZJH 第 1 组走完回到起点
    CHECK(std::hypot(vecMoved.back().dX - a0.dX, vecMoved.back().dY - a0.dY) < 1e-9);   // 20261012 ZJH 全部走完回起点
    // 20261012 ZJH 输出：每台相机那一组的基准
    const QVariantList lstBaseX = t.scalar(QStringLiteral("标定走位.camBaseX"));
    REQUIRE(lstBaseX.size() == 2);
    CHECK(lstBaseX.at(0).toDouble() == a0.dX);
    CHECK(lstBaseX.at(1).toDouble() == base2.dX);
    // 20261012 ZJH 胶囊：走位的输出带每台相机的基准（声明过的字段才进胶囊）；求解的输入同
    AsmCapsule capWalk, capSolve;
    REQUIRE(rig.pRt->capsule(trunk::kCalibWalk, &capWalk));
    CHECK(capWalk.outputs.value(QStringLiteral("camBaseX")) == lstBaseX);
    REQUIRE(rig.pRt->capsule(trunk::kCalibSolve, &capSolve));
    const QVariantList lstInBase = capSolve.inputs.value(QStringLiteral("camBaseX"));
    REQUIRE(lstInBase.size() == 2);
    CHECK(lstInBase.at(0).toDouble() == a0.dX);
    CHECK(lstInBase.at(1).toDouble() == base2.dX);
    // 20261012 ZJH 存键：上看 → object；下看（只拍目标，标定点标的）→ target，Q = 基准位；没有多余的键
    CalibInfo up, down;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("上看"), AsmRole::Object, &up));
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Target, &down));
    CHECK(up.bValid);
    CHECK(down.bValid);
    CHECK(hDiff(up, rig.scene.trueCalib(1, a0)) <= 1e-9);
    CHECK(hDiff(down, rig.scene.trueCalib(2, base2)) <= 1e-9);
    CHECK(down.axisBench.dX == doctest::Approx(base2.dX).epsilon(1e-12).scale(1.0));
    CHECK(down.axisBench.dY == doctest::Approx(base2.dY).epsilon(1e-12).scale(1.0));
    CHECK_FALSE(rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Object, nullptr));
    CHECK_FALSE(rig.pRt->calib().calibFor(QStringLiteral("上看"), AsmRole::Target, nullptr));
    // 20261012 ZJH 生产：拍目标、拍对象、计算 → 绝对目标照走 → 零件对准目标
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    quartz::abi::ResultTable tc;
    REQUIRE(rig.run(AsmAction::Compute, &tc).bOk);
    const Axis3 target{tc.scalar(trunk::kMotionOut + QStringLiteral(".axisX")).value(0).toDouble(),
                       tc.scalar(trunk::kMotionOut + QStringLiteral(".axisY")).value(0).toDouble(),
                       tc.scalar(trunk::kMotionOut + QStringLiteral(".axisD")).value(0).toDouble()};
    rig.pStage->setAxis(target);
    double dMm = 0.0, dDeg = 0.0;
    rig.scene.residual(rig.virtualPose(), &dMm, &dDeg);
    MESSAGE("两相机对准后真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

TEST_CASE("Q9b-T4 两组走位中途停止：报「第 2 组（下看）第 N 步被中止」，标定库不动") {
    const Axis3 base2{-50.0, -0.4, 0.0};
    quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    voidAllCalibs(rig);
    int nMoves = 0;   // 20261012 ZJH 第 14 步（第 2 组第 2 步）到位后按停止
    rig.pStage->setMovedFn([&nMoves, &rig](const quartz::align::AxisVec&) {
        if (++nMoves == 14) rig.bStop = true;
    });
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    rig.pStage->setMovedFn(nullptr);
    rig.bStop = false;
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    INFO(pWalk->strErr.toStdString());
    CHECK(pWalk->strErr.contains(QStringLiteral("第 2 组")));
    CHECK(pWalk->strErr.contains(QStringLiteral("下看")));
    CHECK(pWalk->strErr.contains(QStringLiteral("第 2 步")));   // 20261012 ZJH 组内步号（不是全程第 14 步）
    CalibInfo down;
    CHECK_FALSE((rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Target, &down) && down.bValid));   // 20261012 ZJH 标定库不动（作废着）
}

TEST_CASE("Q9b-T4 单独基准位够不着（机械手）：动平台之前就拒，点名第几组与「够不着」，机械手一步没动") {
    // 20261012 ZJH 机械手平台的逻辑轴向 +1：基准位放到 1000 mm 外（工作范围 150–500 mm）
    quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(Axis3{1000.0, 0.0, 0.0}), true, robotStageOf());
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    const int nMoves = rig.pStage->moveCount();   // 20261012 ZJH 下发次数
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    INFO(pWalk->strErr.toStdString());
    CHECK(pWalk->status != quartz::abi::ToolStatus::Ok);
    CHECK(pWalk->strErr.contains(QStringLiteral("第 2 组")));
    CHECK(pWalk->strErr.contains(QStringLiteral("够不着")));
    CHECK(rig.pStage->moveCount() == nMoves);   // 20261012 ZJH 一步都没走
}

namespace {

// 20261012 ZJH 第 N 次下发失败的运动输出（包一层仿真平台；用例造「回起始位姿那一步失败」）
class FailAtMotion final : public IAsmMotion {
public:
    FailAtMotion(std::shared_ptr<AsmSimStage> p, int nFailAt) : m_p(std::move(p)), m_nFailAt(nFailAt) {}
    bool moveAbsolute(const Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override {
        if (++m_nMoves == m_nFailAt) {   // 20261012 ZJH 这一次失败
            if (pErr) *pErr = QStringLiteral("fake: move failed");
            return false;
        }
        return m_p->moveAbsolute(target, nTimeoutMs, pStop, pbTimeout, pErr);
    }
    bool currentAxis(Axis3* pOut, QString* pErr) override { return m_p->currentAxis(pOut, pErr); }

private:
    std::shared_ptr<AsmSimStage> m_p;   // 20261012 ZJH 真走的仿真平台
    int m_nFailAt = 0;                  // 20261012 ZJH 第几次失败（1 起）
    int m_nMoves = 0;                   // 20261012 ZJH 下发了几次
};

}   // namespace

TEST_CASE("Q9b-T4 两组走位：回起始位姿那一步失败——标定走位报失败（带运动输出的原话），标定库不动") {
    const Axis3 base2{-50.0, -0.4, 0.0};
    quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    voidAllCalibs(rig);
    rig.pRt->setMotion(std::make_shared<FailAtMotion>(rig.pStage, 25));   // 20261012 ZJH 12 + 12 步之后回起点那一下失败
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    INFO(pWalk->strErr.toStdString());
    CHECK(pWalk->status != quartz::abi::ToolStatus::Ok);
    CHECK(pWalk->strErr.contains(QStringLiteral("fake: move failed")));
    CalibInfo down;
    CHECK_FALSE((rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Target, &down) && down.bValid));   // 20261012 ZJH 标定库不动（作废着）
}

// ============================================================================
// 20261013 ZJH Q9b 整分支评审修正第 1 批（docs/superpowers/specs/2026-10-12-quartz-q9b-rulings.md §3）
// ============================================================================

namespace {

// 20261013 ZJH 第 N 次下发时置停止旗、这一下当被停（模拟走到一半按了停止）；其余照转给真正的运动输出
class StopAtMotion final : public IAsmMotion {
public:
    // 20261014 ZJH Q11a-T2：info 给了就报它（造「停不住」的运动输出），没给转交真正的运动输出
    StopAtMotion(std::shared_ptr<IAsmMotion> p, std::atomic_bool* pStopFlag, int nStopAt, std::optional<AsmDriveInfo> info = std::nullopt)
        : m_p(std::move(p)), m_pStopFlag(pStopFlag), m_nStopAt(nStopAt), m_info(std::move(info)) {}
    AsmDriveInfo driveInfo() const override { return m_info ? *m_info : m_p->driveInfo(); }   // 20261014 ZJH Q11a-T2
    bool moveAbsolute(const Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) override {
        if (++m_nMoves == m_nStopAt) {   // 20261013 ZJH 这一下被停
            m_pStopFlag->store(true);
            if (pErr) *pErr = QStringLiteral("fake: stopped while moving");
            return false;
        }
        return m_p->moveAbsolute(target, nTimeoutMs, pStop, pbTimeout, pErr);
    }
    bool currentAxis(Axis3* pOut, QString* pErr) override { return m_p->currentAxis(pOut, pErr); }

private:
    std::shared_ptr<IAsmMotion> m_p;        // 20261013 ZJH 真正的运动输出
    std::atomic_bool* m_pStopFlag = nullptr;   // 20261013 ZJH 夹具的停止旗
    int m_nStopAt = 0;                      // 20261013 ZJH 第几次被停（1 起）
    int m_nMoves = 0;                       // 20261013 ZJH 下发了几次
    std::optional<AsmDriveInfo> m_info;     // 20261014 ZJH Q11a-T2 指定的驱动自述（空 = 转交）
};

// 20261013 ZJH 两组走位的三个节点都通过
void checkCalibOk(const quartz::vision::RunReport& rep) {
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
}

}   // namespace

TEST_CASE("Q9b 评审 A-I1 两台相机都设了单独基准位（没有共用组）、机械手起点在工作范围外：动之前就拒，说回不到起始位姿，机械手一步没动") {
    QVector<quartz::test::AsmRigPos> lay = layoutUpDown(Axis3{-50.0, 0.4, 0.0});   // 20261013 ZJH 下看标定点的基准位（机械手轴向 +1）
    lay[1].bBase = true;                                                            // 20261013 ZJH 上看的对象位置也设单独基准位 → 没有共用组
    lay[1].base = Axis3{10.0, 0.0, 0.0};
    quartz::test::AsmStepRig rig(sceneUpDown, lay, true, robotStageOf());
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    // 20261013 ZJH 机械手停在基座边：虚拟位姿 x = −200（离基座 100 mm，工作范围 150–500 外）；读数正解不核范围，读得出
    quartz::align::AxisVec ax = rig.pStage->axes();
    ax.arrV[0] = -200.0;   // 20261013 ZJH 控制器 X = +1 × 平台 x
    ax.arrV[1] = 0.0;
    ax.arrV[2] = 0.0;
    rig.pStage->setAxes(ax);
    const int nMoves = rig.pStage->moveCount();   // 20261013 ZJH 下发次数
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    INFO(pWalk->strErr.toStdString());
    CHECK(pWalk->status != quartz::abi::ToolStatus::Ok);
    CHECK(pWalk->strErr.contains(QStringLiteral("回不到起始位姿")));
    CHECK(pWalk->strErr.contains(QStringLiteral("够不着")));
    CHECK(rig.pStage->moveCount() == nMoves);   // 20261013 ZJH 一步都没走
}

TEST_CASE("Q9b 评审 A-M1 命令口径、走到率 0.98：单独基准位那一组的 Q 取第 0 步拍照时读回的轴位（实际到位处），不是下发的基准位；输出的相机基准同") {
    const Axis3 base2{-50.0, -0.4, 0.0};
    quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    rig.pStage->setGain(0.98);   // 20261013 ZJH 每步只走九成八：读回与下发差得出
    voidAllCalibs(rig);
    std::vector<Axis3> vecMoved;   // 20261013 ZJH 每一下到位后的轴位
    rig.pStage->setMovedFn([&vecMoved, &rig](const quartz::align::AxisVec&) { vecMoved.push_back(rig.pStage->axis()); });
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    rig.pStage->setMovedFn(nullptr);
    checkCalibOk(rep);
    REQUIRE(vecMoved.size() == 25u);
    const Axis3 aGot = vecMoved[12];   // 20261013 ZJH 下看那一组第 1 步实际到的轴位
    CHECK(std::hypot(aGot.dX - base2.dX, aGot.dY - base2.dY) > 0.1);   // 20261013 ZJH 造得出差别
    CalibInfo down;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Target, &down));
    CHECK(down.axisBench.dX == aGot.dX);
    CHECK(down.axisBench.dY == aGot.dY);
    CHECK(down.axisBench.dD == aGot.dD);
    const QVariantList lstBaseX = t.scalar(QStringLiteral("标定走位.camBaseX"));
    REQUIRE(lstBaseX.size() == 2);
    CHECK(lstBaseX.at(1).toDouble() == aGot.dX);
}

TEST_CASE("Q9b 评审 A-M6 两台相机都设了单独基准位（没有共用组）：按位置表顺序两组各走 12 步、走完回起点（25 下）；各自的 Q 是各自的基准位、H 与真值吻合") {
    const Axis3 base2{-50.0, -0.4, 0.0};   // 20261013 ZJH 下看（位置表里先出现）
    const Axis3 base1{5.0, -3.0, 0.0};     // 20261013 ZJH 上看
    QVector<quartz::test::AsmRigPos> lay = layoutUpDown(base2);
    lay[1].bBase = true;
    lay[1].base = base1;
    quartz::test::AsmStepRig rig(sceneUpDown, lay);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    voidAllCalibs(rig);
    const Axis3 a0 = rig.virtualPose();   // 20261013 ZJH 起点
    std::vector<Axis3> vecMoved;
    rig.pStage->setMovedFn([&vecMoved, &rig](const quartz::align::AxisVec&) { vecMoved.push_back(rig.pStage->axis()); });
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    rig.pStage->setMovedFn(nullptr);
    checkCalibOk(rep);
    REQUIRE(vecMoved.size() == 25u);
    CHECK(std::hypot(vecMoved[0].dX - base2.dX, vecMoved[0].dY - base2.dY) < 1e-9);    // 20261013 ZJH 第 1 组（下看）先走到它的基准位
    CHECK(std::hypot(vecMoved[12].dX - base1.dX, vecMoved[12].dY - base1.dY) < 1e-9);  // 20261013 ZJH 第 2 组（上看）
    CHECK(std::hypot(vecMoved.back().dX - a0.dX, vecMoved.back().dY - a0.dY) < 1e-9);  // 20261013 ZJH 回起点
    CalibInfo up, down;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("上看"), AsmRole::Object, &up));
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Target, &down));
    CHECK(up.axisBench.dX == doctest::Approx(base1.dX).epsilon(1e-12).scale(1.0));
    CHECK(down.axisBench.dX == doctest::Approx(base2.dX).epsilon(1e-12).scale(1.0));
    CHECK(hDiff(up, rig.scene.trueCalib(1, base1)) <= 1e-9);
    CHECK(hDiff(down, rig.scene.trueCalib(2, base2)) <= 1e-9);
}

TEST_CASE("Q9b 评审 A-I2 机械手、走到率 0.98、读回口径（自动）两组走位：下看那一组的 Q 是第 0 步读回；两台相机的 H 与真值吻合；拍目标、拍对象、计算出的位姿照走即对准（< 5 µm）") {
    const Axis3 base2{-50.0, 0.4, 0.0};   // 20261013 ZJH 机械手轴向 +1：零件走到目标上方
    quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2), true, robotStageOf());
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    rig.pStage->setGain(0.98);
    voidAllCalibs(rig);
    const Axis3 a0 = rig.virtualPose();   // 20261013 ZJH 起点（虚拟位姿）
    std::vector<Axis3> vecMoved;          // 20261013 ZJH 每一下到位后的虚拟位姿
    rig.pStage->setMovedFn([&vecMoved, &rig](const quartz::align::AxisVec&) { vecMoved.push_back(rig.virtualPose()); });
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    rig.pStage->setMovedFn(nullptr);
    checkCalibOk(rep);
    CHECK(t.scalar(QStringLiteral("标定求解.fit")).value(1).toString() == QStringLiteral("读回轴位"));
    REQUIRE(vecMoved.size() == 25u);
    CalibInfo up, down;
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("上看"), AsmRole::Object, &up));
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("下看"), AsmRole::Target, &down));
    CHECK(hDiff(up, rig.scene.trueCalib(1, a0)) <= 1e-9);
    CHECK(hDiff(down, rig.scene.trueCalib(2, base2)) <= 1e-9);
    CHECK(down.axisBench.dX == doctest::Approx(vecMoved[12].dX).epsilon(1e-12).scale(1.0));   // 20261013 ZJH 第 0 步读回
    CHECK(down.axisBench.dY == doctest::Approx(vecMoved[12].dY).epsilon(1e-12).scale(1.0));
    CHECK(std::hypot(down.axisBench.dX - base2.dX, down.axisBench.dY - base2.dY) > 0.1);   // 20261013 ZJH 不是下发的基准位
    // 20261013 ZJH 生产：拍目标、拍对象、计算 → 计算出的虚拟位姿逆解成控制器轴位直接摆上 → 零件对准目标
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    quartz::abi::ResultTable tc;
    REQUIRE(rig.run(AsmAction::Compute, &tc).bOk);
    const quartz::align::Pose target{tc.scalar(trunk::kMotionOut + QStringLiteral(".axisX")).value(0).toDouble(),
                                     tc.scalar(trunk::kMotionOut + QStringLiteral(".axisY")).value(0).toDouble(),
                                     tc.scalar(trunk::kMotionOut + QStringLiteral(".axisD")).value(0).toDouble()};
    quartz::align::AxisVec axTarget;
    REQUIRE(quartz::align::stageInverse(rig.stage, target, &axTarget) == quartz::align::AlignStatus::Ok);
    rig.pStage->setAxes(axTarget);
    double dMm = 0.0, dDeg = 0.0;
    rig.scene.residual(rig.virtualPose(), &dMm, &dDeg);
    MESSAGE("机械手两组标定后真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

TEST_CASE("Q9b 评审 A-M2 读回口径配直线驱动的 D 轴：标定走位动平台之前就拒（原来走完 12 步才报），平台一步没动") {
    quartz::test::AsmStepRig rig(1);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    rig.setParams(trunk::kCalibSolve, {{QStringLiteral("fitAxes"), 2}});   // 20261013 ZJH 读回轴位
    AssemblyDef d = rig.pRt->def();
    d.platform.eDDrive = quartz::align::DDriveType::Line;   // 20261013 ZJH D 轴直线驱动
    rig.pRt->setDef(d);
    const int nMoves = rig.pStage->moveCount();
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pWalk != nullptr);
    INFO(pWalk->strErr.toStdString());
    CHECK(pWalk->status != quartz::abi::ToolStatus::Ok);
    CHECK(pWalk->strErr.contains(QStringLiteral("直接驱动")));
    CHECK(rig.pStage->moveCount() == nMoves);
}

TEST_CASE("Q9b 评审 A-M6 回起始位姿那一下被停：说「在回起始位姿时被中止」；机械手两组走位第 2 组第 2 步被停：点名组与组内步号、带运动输出的原话") {
    {
        const Axis3 base2{-50.0, -0.4, 0.0};
        quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2));
        rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
        voidAllCalibs(rig);
        rig.pRt->setMotion(std::make_shared<StopAtMotion>(rig.pStage, &rig.bStop, 25));   // 20261013 ZJH 12 + 12 之后回起点那一下
        const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
        rig.bStop = false;
        const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
        REQUIRE(pWalk != nullptr);
        INFO(pWalk->strErr.toStdString());
        CHECK(pWalk->strErr.contains(QStringLiteral("回起始位姿时被中止")));
    }
    {
        const Axis3 base2{-50.0, 0.4, 0.0};
        quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(base2), true, robotStageOf());
        rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
        voidAllCalibs(rig);
        auto pMotion = std::make_shared<quartz::assembly::AsmStageMotion>(rig.pStage, rig.stage);   // 20261013 ZJH 同夹具：机械手经平台换算
        // 20261013 ZJH 第 2 组第 2 步。20261014 ZJH Q11a-T2：说法按运动输出停得住吗——夹具的仿真平台停得住，这里照真机械手说停不住
        rig.pRt->setMotion(std::make_shared<StopAtMotion>(pMotion, &rig.bStop, 14, AsmDriveInfo{QStringLiteral("机械手文本协议"), false}));
        const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
        rig.bStop = false;
        const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
        REQUIRE(pWalk != nullptr);
        INFO(pWalk->strErr.toStdString());
        CHECK(pWalk->strErr.contains(QStringLiteral("第 2 组（下看）第 2 步被中止")));
        CHECK(pWalk->strErr.contains(QStringLiteral("fake: stopped while moving")));
    }
}

TEST_CASE("Q9b 评审 B-M2 基准位跟着标定来源走：加了标定点，对象位置上的基准位搬到标定点上；来源本来就有的不动、别处清掉；标不了的相机不动") {
    AssemblyDef def;
    def.vecPositions = {posOf(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                        posOf(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                        posOf(QStringLiteral("标定1"), QStringLiteral("相机1"), AsmRole::Calib, 0),
                        posOf(QStringLiteral("目标2"), QStringLiteral("相机2"), AsmRole::Target, 2),
                        posOf(QStringLiteral("对象2"), QStringLiteral("相机3"), AsmRole::Object, 2)};
    def.vecPositions[1].bCalibBase = true;   // 20261013 ZJH 相机1 的对象位置上挂着（标定来源已换成标定1）
    def.vecPositions[1].axisCalibBase = Axis3{5.0, 6.0, 0.5};
    def.vecPositions[3].bCalibBase = true;   // 20261013 ZJH 相机2 只拍目标、没有标定点：标不了，不动
    def.vecPositions[3].axisCalibBase = Axis3{7.0, 8.0, 0.0};
    asmCalibBaseFollowSource(&def);
    CHECK(def.vecPositions[2].bCalibBase);
    CHECK(def.vecPositions[2].axisCalibBase.dX == 5.0);
    CHECK(def.vecPositions[2].axisCalibBase.dD == 0.5);
    CHECK_FALSE(def.vecPositions[1].bCalibBase);
    CHECK(def.vecPositions[3].bCalibBase);
    // 20261013 ZJH 来源已有：别处挂的清掉，来源的不动
    def.vecPositions[1].bCalibBase = true;
    def.vecPositions[1].axisCalibBase = Axis3{1.0, 1.0, 1.0};
    asmCalibBaseFollowSource(&def);
    CHECK(def.vecPositions[2].axisCalibBase.dX == 5.0);
    CHECK_FALSE(def.vecPositions[1].bCalibBase);
}

TEST_CASE("Q9b 评审 A-M5 读回口径补转角不收敛：标定求解说「九宫格各点读回的转角相对走位步长太大」，不说像点重合") {
    quartz::align::Homography hTrue;   // 20261013 ZJH 真值 H（仿射）
    hTrue.arrH = {0.09, -0.002, 0.0, 0.0015, 0.088, 0.0, 0.0, 0.0, 1.0};
    const Vec2 vM0{530.0, 474.0};      // 20261013 ZJH 基准像
    const Vec2 vBTrue{-12.0, 3.5};     // 20261013 ZJH 真值 B
    static const int s_arrGrid[9][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};
    AsmCalibCamWalk w;                 // 20261013 ZJH 一台相机的走位（读回轴位 = 平台位移，轴向 +1）
    w.strCamera = QStringLiteral("相机1");
    for (const auto& g : s_arrGrid) {
        const Vec2 vT{g[0] * 0.2, g[1] * 0.2};   // 20261013 ZJH 平移
        const double dDeg = 3.0 * g[1];           // 20261013 ZJH 转角随 Y 走（每遍放大约 3 倍：发散）
        Vec2 vOff;
        REQUIRE(quartz::align::inverseProjectH(hTrue, vT + (quartz::align::rotateDeg(vBTrue, dDeg) - vBTrue), &vOff));
        w.vecImg.push_back(vM0 + vOff);
        w.vecAxes.push_back(Axis3{vT.dX, vT.dY, dDeg});
    }
    for (const double dDeg : {8.0, -8.0}) {
        Vec2 vOff;
        REQUIRE(quartz::align::inverseProjectH(hTrue, quartz::align::rotateDeg(vBTrue, dDeg) - vBTrue, &vOff));
        w.vecImg.push_back(vM0 + vOff);
        w.vecAxes.push_back(Axis3{0.0, 0.0, dDeg});
    }
    w.vecImg.push_back(vM0);
    w.vecAxes.push_back(Axis3{});
    AsmCalibWalkSettings s;
    s.dStepX = 0.2;
    s.dStepY = 0.2;
    s.dStepD = 8.0;
    AsmCalibFitOpt fit;
    fit.eFit = AsmCalibFit::Measured;
    fit.plat.sign = quartz::align::AxisSign{1, 1, 1};
    AsmCalibCamResult res;
    QString strWhy;
    CHECK(asmSolveCalibCam(w, s, quartz::align::HomographyDof::ScaleXYRotateXY, 0, &res, &strWhy, -1, fit) == AsmErr::CalibFailed);
    INFO(strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("转角相对走位步长太大")));
}

// ============================================================================
// 20261013 ZJH Q9c-T2 料相机的标定（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §2、裁定 Q9c-R19）
// ============================================================================

TEST_CASE("Q9c-T2 part cameras: calibrated through a calib point, the result is the target copy; a part on a camera that also shoots objects uses the object copy") {
    AssemblyDef def;   // 20261013 ZJH 料盘相机只拍料 + 标定点；上看拍对象也拍一个料（少见，但口径要对）
    def.vecPositions = {posOf(QStringLiteral("目标1"), QStringLiteral("下看"), AsmRole::Target, 1), posOf(QStringLiteral("对象1"), QStringLiteral("上看"), AsmRole::Object, 1),
                        posOf(QStringLiteral("料1"), QStringLiteral("料盘"), AsmRole::Part, 1), posOf(QStringLiteral("标定1"), QStringLiteral("料盘"), AsmRole::Calib, 0),
                        posOf(QStringLiteral("料2"), QStringLiteral("上看"), AsmRole::Part, 2), posOf(QStringLiteral("标定2"), QStringLiteral("下看"), AsmRole::Calib, 0)};
    CHECK(asmCalibRoleOf(def, def.vecPositions[2]) == AsmRole::Target);   // 20261013 ZJH 料盘只拍料 → 目标那份
    CHECK(asmCalibRoleOf(def, def.vecPositions[4]) == AsmRole::Object);   // 20261013 ZJH 上看有对象 → 对象那份
    CHECK(asmCalibSaveRoles(def, QStringLiteral("料盘"), true) == QVector<AsmRole>{AsmRole::Target});   // 20261013 ZJH 原来得空表、一份都不存
    CHECK(asmCalibSaveRoles(def, QStringLiteral("料盘"), false) == QVector<AsmRole>{AsmRole::Target});
    CHECK(asmCalibSaveRoles(def, QStringLiteral("上看"), true) == QVector<AsmRole>{AsmRole::Object});
    QVector<AsmCalibTarget> vec;   // 20261013 ZJH 标定来源：料盘用标定点
    QString strWhy;
    REQUIRE_MESSAGE(asmCalibTargets(def, &vec, &strWhy) == AsmErr::None, strWhy.toStdString());
    bool bTray = false;
    for (const AsmCalibTarget& t : vec) {
        if (t.strCamera != QStringLiteral("料盘")) continue;
        bTray = true;
        CHECK(t.pos.strName == QStringLiteral("标定1"));
    }
    CHECK(bTray);
    AssemblyDef noCal = def;   // 20261013 ZJH 料盘没有标定点：标不了，点名相机、说加标定点
    noCal.vecPositions.removeAt(3);
    CHECK(asmCalibTargets(noCal, &vec, &strWhy) == AsmErr::Config);
    CHECK(strWhy.contains(QStringLiteral("料盘")));
    CHECK(strWhy.contains(QStringLiteral("标定点")));
}

// 20261014 ZJH Q11a-T2（裁定 Q11a-R6）：标定走位被停的说法按运动输出停得住吗——停得住（仿真、周期交换）说停在哪一步；
// 停不住（PLC 撤请求、机械手）保留运动输出的原话（可能还在走），与平台构型无关（原来按机械手构型判，XYθ 上的 PLC 也说停在第几步）
TEST_CASE("Q11a-T2 a stopped calibration walk speaks by the drive's capability: a halting drive names the step, a non-halting one keeps the drive's own words") {
    for (const bool bHalts : {true, false}) {
        INFO("halts ", bHalts);
        quartz::test::AsmStepRig rig(sceneUpDown, layoutUpDown(Axis3{-50.0, -0.4, 0.0}));   // 20261014 ZJH XYθ 平台
        rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
        voidAllCalibs(rig);
        rig.pRt->setMotion(std::make_shared<StopAtMotion>(rig.pStage, &rig.bStop, 14, AsmDriveInfo{QStringLiteral("test drive"), bHalts}));   // 20261014 ZJH 第 2 组第 2 步
        const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
        rig.bStop = false;
        const auto* pWalk = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
        REQUIRE(pWalk != nullptr);
        INFO(pWalk->strErr.toStdString());
        CHECK(pWalk->strErr.contains(QStringLiteral("第 2 组")));
        CHECK(pWalk->strErr.contains(QStringLiteral("被中止")));
        CHECK(pWalk->strErr.contains(QStringLiteral("fake: stopped while moving")) == !bHalts);   // 20261014 ZJH 停不住才带运动输出的原话
    }
}

// 20261023 ZJH P2-f1 标定开始门的 Mark 一关：按标定同一套来源规则问「训没训」，交回没训的来源位置（表驱动）
TEST_CASE("P2-f1 calib start gate: untrained calibration source Marks are listed per camera by the walk's own source rules") {
    // 20261023 ZJH 一张两台固定相机、四个位置的表：C1 管目标·点1 / 对象·点1，C2 管目标·点2 / 对象·点2
    AssemblyDef def;
    def.vecPositions << posOf(QStringLiteral("目标·点1"), QStringLiteral("C1"), AsmRole::Target, 1)
                     << posOf(QStringLiteral("对象·点1"), QStringLiteral("C1"), AsmRole::Object, 1)
                     << posOf(QStringLiteral("目标·点2"), QStringLiteral("C2"), AsmRole::Target, 2)
                     << posOf(QStringLiteral("对象·点2"), QStringLiteral("C2"), AsmRole::Object, 2);
    // 20261023 ZJH 「训过的位置」集合 → 问训没训的函数（名字在集合里 = 训过）
    auto trainedSet = [](QStringList lst) { return [lst](const AsmPosition& p) { return lst.contains(p.strName); }; };
    // 20261023 ZJH 结果只比位置名（顺序也比：相机按表里第一次出现的顺序）
    auto names = [](const QVector<AsmPosition>& v) { QStringList lst; for (const AsmPosition& p : v) lst << p.strName; return lst; };

    SUBCASE("nothing trained: both fixed cameras' object positions (the walk shoots those), in table order") {
        CHECK(names(asmCalibUntrainedSources(def, trainedSet({}))) == QStringList{QStringLiteral("对象·点1"), QStringLiteral("对象·点2")});
    }
    SUBCASE("only targets trained: still blocked -- targets are not what a fixed camera calibrates with") {
        CHECK(names(asmCalibUntrainedSources(def, trainedSet({QStringLiteral("目标·点1"), QStringLiteral("目标·点2")})))
              == QStringList{QStringLiteral("对象·点1"), QStringLiteral("对象·点2")});
    }
    SUBCASE("object Marks trained: gate open") {
        CHECK(asmCalibUntrainedSources(def, trainedSet({QStringLiteral("对象·点1"), QStringLiteral("对象·点2")})).isEmpty());
    }
    SUBCASE("a calibration point outranks the object: its own Mark is what must be trained") {
        def.vecPositions << posOf(QStringLiteral("标定·C1"), QStringLiteral("C1"), AsmRole::Calib, 9);
        CHECK(names(asmCalibUntrainedSources(def, trainedSet({QStringLiteral("对象·点1"), QStringLiteral("对象·点2")}))) == QStringList{QStringLiteral("标定·C1")});
    }
    SUBCASE("camera with no source (targets only) is not listed here -- asmCalibTargets reports it") {
        AssemblyDef d2;
        d2.vecPositions << posOf(QStringLiteral("目标·点1"), QStringLiteral("C1"), AsmRole::Target, 1);
        CHECK(asmCalibUntrainedSources(d2, trainedSet({})).isEmpty());
    }
    SUBCASE("follow-XY camera: world-fixed target is the source and the object is the D source -- both must be trained") {
        AssemblyDef d3;
        d3.vecPositions << posOf(QStringLiteral("目标·点1"), QStringLiteral("C1"), AsmRole::Target, 1)
                        << posOf(QStringLiteral("对象·点1"), QStringLiteral("C1"), AsmRole::Object, 1);
        for (AsmPosition& p : d3.vecPositions) p.eMount = AsmMount::Follow;
        CHECK(names(asmCalibUntrainedSources(d3, trainedSet({}))) == QStringList{QStringLiteral("目标·点1"), QStringLiteral("对象·点1")});
        CHECK(names(asmCalibUntrainedSources(d3, trainedSet({QStringLiteral("目标·点1")}))) == QStringList{QStringLiteral("对象·点1")});
        CHECK(asmCalibUntrainedSources(d3, trainedSet({QStringLiteral("目标·点1"), QStringLiteral("对象·点1")})).isEmpty());
    }
    SUBCASE("no question asked (hook not wired): nothing listed") {
        CHECK(asmCalibUntrainedSources(def, std::function<bool(const AsmPosition&)>()).isEmpty());
    }
}

// 20261026 ZJH P2-f2b（裁定 P2f2-5 / P2f2-7）：标定指纹——相机 / 安装方式 / 平台段 / 标定方式进，品种与位置名不进；
// 标定时记下，平台改了运行时当场作废（calibFor 没有）、改回来又认；没记指纹的老标定照认
TEST_CASE("P2-f2b calib fingerprint: camera, mount, platform and method go in, product does not; a calibration walk stores it; a platform change voids it, changing back restores it; old ones without it stay valid") {
    quartz::test::AsmStepRig rig(1);
    const AssemblyDef d0 = rig.def;
    const QString strFp = asmCalibFingerprint(d0, QStringLiteral("相机1"));
    CHECK(strFp.size() == 16);
    CHECK(asmCalibFingerprint(d0, QStringLiteral("相机2")) != strFp);
    AssemblyDef dProd = d0;
    dProd.nProduct = 3;   // 20261026 ZJH 换品种：不变
    CHECK(asmCalibFingerprint(dProd, QStringLiteral("相机1")) == strFp);
    AssemblyDef dSign = d0;
    dSign.platform.sign.nY = -dSign.platform.sign.nY;   // 20261026 ZJH 改轴向：变
    CHECK(asmCalibFingerprint(dSign, QStringLiteral("相机1")) != strFp);
    AssemblyDef dMethod = d0;
    dMethod.strCalibMethod = QStringLiteral("qrAuto");   // 20261026 ZJH 换方式：变
    CHECK(asmCalibFingerprint(dMethod, QStringLiteral("相机1")) != strFp);
    AssemblyDef dMount = d0;
    for (AsmPosition& p : dMount.vecPositions) p.eMount = AsmMount::FollowRot;   // 20261026 ZJH 换安装：变
    CHECK(asmCalibFingerprint(dMount, QStringLiteral("相机1")) != strFp);
    CHECK(asmCalibFingerprints(d0).value(QStringLiteral("相机1")) == strFp);
    // 20261026 ZJH 评审重要 1：只做范围 / 一致性检查的门限不进指纹（UVW 允许转角、四轴门限、机械手工作范围）；机械手基座进
    AssemblyDef dUvw = d0;
    dUvw.stage.eKind = quartz::align::StageKind::Uvw;
    const QString strUvw = asmCalibFingerprint(dUvw, QStringLiteral("相机1"));
    AssemblyDef dUvw2 = dUvw;
    dUvw2.stage.uvw.dMaxDeg += 1.0;
    dUvw2.stage.uvw.dAgreeMm += 0.05;
    CHECK(asmCalibFingerprint(dUvw2, QStringLiteral("相机1")) == strUvw);
    AssemblyDef dRobot = d0;
    dRobot.stage.eKind = quartz::align::StageKind::Robot;
    const QString strRobot = asmCalibFingerprint(dRobot, QStringLiteral("相机1"));
    AssemblyDef dRobot2 = dRobot;
    dRobot2.stage.robot.dRMax += 50.0;
    dRobot2.stage.robot.dRMin += 5.0;
    CHECK(asmCalibFingerprint(dRobot2, QStringLiteral("相机1")) == strRobot);
    dRobot2.stage.robot.vBase.dX += 1.0;
    CHECK(asmCalibFingerprint(dRobot2, QStringLiteral("相机1")) != strRobot);
    // 20261026 ZJH 老标定（夹具补的，没有指纹）：平台改了照认
    rig.pRt->setDef(dSign);
    CHECK(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    rig.pRt->setDef(d0);
    // 20261026 ZJH 走一遍标定：记下指纹
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);
    AsmCalibExtra ex;
    REQUIRE(rig.pRt->calib().extraFor(QStringLiteral("相机1"), AsmRole::Object, &ex));
    CHECK(ex.strFp == strFp);
    CHECK(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    rig.pRt->setDef(dSign);   // 20261026 ZJH 平台改了：当场没标
    CHECK_FALSE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    CHECK_FALSE(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, nullptr));
    rig.pRt->setDef(dProd);   // 20261026 ZJH 改回来（换了品种）：又认
    CHECK(rig.pRt->calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    // 20261026 ZJH 落盘读回：fp 在
    AsmCalibStore again(rig.pRt->calib().filePath());
    QString strWarn;
    REQUIRE(again.load(&strWarn));
    AsmCalibExtra exBack;
    REQUIRE(again.extraFor(QStringLiteral("相机1"), AsmRole::Object, &exBack));
    CHECK(exBack.strFp == strFp);
    again.setFingerprints({{QStringLiteral("相机1"), QStringLiteral("0000000000000000")}});
    CHECK_FALSE(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    again.setFingerprints({});   // 20261026 ZJH 空表 = 不核
    CHECK(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    // 20261026 ZJH 新起一个运行时（重启 / 重装）：构造时就按此刻的定义核——平台改过的当场没标，没改过的照认
    {
        AsmRuntime rtSign(QStringLiteral("装配1"), dSign, rig.tmp.path() + QStringLiteral("/装配1"));
        QStringList lstWarn;
        rtSign.open(&lstWarn);
        CHECK_FALSE(rtSign.calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
        AsmRuntime rtSame(QStringLiteral("装配1"), d0, rig.tmp.path() + QStringLiteral("/装配1"));
        rtSame.open(&lstWarn);
        CHECK(rtSame.calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));
    }
}
