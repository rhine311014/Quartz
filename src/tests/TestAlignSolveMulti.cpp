// 20261006 ZJH BetterVision 对位复刻 P2-1：3v3 / 4v4 / 5v5 求解的规格用例——最优化（S-SOL-04）、权重（S-SOL-05）、
// 自选点（S-SOL-06、07-R-29、K-14）、多点位姿（S-SOL-01 余下部分）、4v4 / 5v5 辅助点重构（S-PIX-09 余下部分）。
// 数值：02 §2.7.4 样例（无噪声版，规格的带噪声数只能 ±1e-3 对照）、10 §3.5 S-SOL-04 的往返用例、07-R-29 三例；
// 其余期望值按 02 §2.7.1–2.7.6、§2.5.4 的公式用 Python 双精度独立复算（不调用被测代码）。
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR
#include "AlignAngle.h"
#include "AlignCustomPoint.h"
#include "AlignRigid.h"
#include "AlignSolve.h"
#include <cmath>    // std::nan
#include <vector>   // std::vector

using namespace quartz::align;

namespace {

// 20261006 ZJH 只有主点的点
CoordPos mainPt(double dX, double dY) {
    CoordPos pos;             // 20261006 ZJH 辅助点缺省 0
    pos.vPos = Vec2{dX, dY};  // 20261006 ZJH 主点
    return pos;               // 20261006 ZJH 返回
}

// 20261006 ZJH 一组主点
std::vector<CoordPos> mainPts(const std::vector<Vec2>& vecPts) {
    std::vector<CoordPos> vecOut;  // 20261006 ZJH 结果
    // 20261006 ZJH 逐个包装
    for (const Vec2& v : vecPts) {
        vecOut.push_back(mainPt(v.dX, v.dY));  // 20261006 ZJH 主点
    }
    return vecOut;  // 20261006 ZJH 返回
}

// 20261006 ZJH 刚体变换一组点：dst = R(θ)(src − O) + O + T
std::vector<Vec2> rigidMap(const std::vector<Vec2>& vecSrc, double dDeg, const Vec2& vCenter, const Vec2& vShift) {
    std::vector<Vec2> vecOut;  // 20261006 ZJH 结果
    // 20261006 ZJH 逐点变换
    for (const Vec2& v : vecSrc) {
        vecOut.push_back(rotateShiftDeg(v, dDeg, vShift, vCenter));  // 20261006 ZJH AB:109-121 同式
    }
    return vecOut;  // 20261006 ZJH 返回
}

// 20261006 ZJH 02 §2.7.4 样例的对象四角（CH0 左上、CH1 右上、CH2 左下、CH3 右下）
std::vector<Vec2> sampleCorners() {
    return {{-19.0, -9.5}, {21.0, -9.5}, {-19.0, 10.5}, {21.0, 10.5}};  // 20261006 ZJH 返回
}

// 20261006 ZJH 一般四边形（不对称，各方式位姿互不相同）
std::vector<Vec2> skewQuad() {
    return {{-19.0, -9.5}, {21.2, -9.1}, {-18.6, 10.4}, {21.4, 10.8}};  // 20261006 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261006 ZJH S-SOL-04 刚体最小二乘与最优化法
// ---------------------------------------------------------------------------

TEST_CASE("S-SOL-04 刚体最小二乘：src 绕 O 转 +1° 再平移 (0.1,−0.2) → 解出 (0.1, −0.2, +1°)；产品以质心为中心、平台以原点为中心，往返 ±1e-9") {
    const std::vector<Vec2> vecSrc = {{-19.0, -9.5}, {21.0, -9.4}, {-18.7, 10.6}, {20.8, 10.5}, {0.3, 2.0}};  // 20261006 ZJH 不对称的 5 点
    Pose pose;  // 20261006 ZJH 输出
    // 20261006 ZJH 产品偏差：O = src 质心
    Vec2 vMean;  // 20261006 ZJH 质心
    // 20261006 ZJH 逐点累加 1/n 份
    for (const Vec2& v : vecSrc) {
        vMean = vMean + v * (1.0 / static_cast<double>(vecSrc.size()));  // 20261006 ZJH 累加
    }
    REQUIRE(rigidTransformProduct(vecSrc, rigidMap(vecSrc, 1.0, vMean, Vec2{0.1, -0.2}), RigidMethod::AverageDistance, &pose) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 0.1, 1e-9);
    ALIGN_CHECK_NEAR(pose.dY, -0.2, 1e-9);
    ALIGN_CHECK_NEAR(pose.dDeg, 1.0, 1e-9);
    // 20261006 ZJH 平台偏差：O = 原点（BV 一律传 PtOrigin(0,0)）
    REQUIRE(rigidTransform(vecSrc, rigidMap(vecSrc, 1.0, Vec2{}, Vec2{0.1, -0.2}), Vec2{}, RigidMethod::AverageDistance, &pose) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 0.1, 1e-9);
    ALIGN_CHECK_NEAR(pose.dY, -0.2, 1e-9);
    ALIGN_CHECK_NEAR(pose.dDeg, 1.0, 1e-9);
    // 20261006 ZJH 任意旋转中心 O=(3,−2)、θ=−2.5°、T=(0.05,0.07)；两个 AlignMethod 同式（推断 R-039）
    const std::vector<Vec2> vecDst = rigidMap(vecSrc, -2.5, Vec2{3.0, -2.0}, Vec2{0.05, 0.07});
    for (RigidMethod eMethod : {RigidMethod::MinDistance, RigidMethod::AverageDistance}) {
        REQUIRE(rigidTransform(vecSrc, vecDst, Vec2{3.0, -2.0}, eMethod, &pose) == AlignStatus::Ok);
        ALIGN_CHECK_NEAR(pose.dX, 0.05, 1e-9);
        ALIGN_CHECK_NEAR(pose.dY, 0.07, 1e-9);
        ALIGN_CHECK_NEAR(pose.dDeg, -2.5, 1e-9);
    }
    // 20261006 ZJH 角度回绕：±179.5° 与 179.9° 都按 atan2 口径 (−180,180] 解回
    for (double dDeg : {179.5, -179.5, 179.9}) {
        INFO("deg=", dDeg);
        REQUIRE(rigidTransform(vecSrc, rigidMap(vecSrc, dDeg, Vec2{}, Vec2{1.0, 2.0}), Vec2{}, RigidMethod::AverageDistance, &pose) ==
                AlignStatus::Ok);
        ALIGN_CHECK_NEAR(pose.dDeg, dDeg, 1e-9);
        ALIGN_CHECK_NEAR(pose.dX, 1.0, 1e-9);
    }
    // 20261006 ZJH 共线点也有方向，可解
    const std::vector<Vec2> vecLine = {{0.0, 0.0}, {1.0, 0.0}, {2.5, 0.0}};
    REQUIRE(rigidTransform(vecLine, rigidMap(vecLine, 30.0, Vec2{}, Vec2{-1.0, 0.5}), Vec2{}, RigidMethod::AverageDistance, &pose) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dDeg, 30.0, 1e-9);
    // 20261006 ZJH 退化与非法：单点、个数不等、src 全部重合、dst 全部重合、方法值非法、输出空、NaN
    CHECK(rigidTransform({{1.0, 1.0}}, {{2.0, 2.0}}, Vec2{}, RigidMethod::AverageDistance, &pose) == AlignStatus::InvalidArgument);
    CHECK(rigidTransform(vecSrc, vecLine, Vec2{}, RigidMethod::AverageDistance, &pose) == AlignStatus::InvalidArgument);
    CHECK(rigidTransform({{1.0, 1.0}, {1.0, 1.0}}, {{0.0, 0.0}, {1.0, 0.0}}, Vec2{}, RigidMethod::AverageDistance, &pose) ==
          AlignStatus::Singular);
    CHECK(rigidTransformProduct({{0.0, 0.0}, {1.0, 0.0}}, {{3.0, 3.0}, {3.0, 3.0}}, RigidMethod::AverageDistance, &pose) ==
          AlignStatus::Singular);
    CHECK(rigidTransform(vecLine, vecLine, Vec2{}, static_cast<RigidMethod>(2), &pose) == AlignStatus::InvalidArgument);
    CHECK(rigidTransformProduct(vecLine, vecLine, RigidMethod::AverageDistance, nullptr) == AlignStatus::InvalidArgument);
    CHECK(rigidTransform({{0.0, 0.0}, {std::nan(""), 0.0}}, {{0.0, 0.0}, {1.0, 0.0}}, Vec2{}, RigidMethod::AverageDistance, &pose) ==
          AlignStatus::NonFinite);
    // 20261006 ZJH P2-1 评审 6：镜像对称（dst = src 关于 y=x 的镜像，Σ s̃·d̃ = Σ s̃×d̃ = 0）——任何转角的残差都一样，atan2(0,0) 不能静默给 0°
    const std::vector<Vec2> vecCross = {{1.0, 0.0}, {-1.0, 0.0}, {0.0, 1.0}, {0.0, -1.0}};   // 20261006 ZJH 十字四点
    const std::vector<Vec2> vecMirror = {{0.0, 1.0}, {0.0, -1.0}, {1.0, 0.0}, {-1.0, 0.0}};  // 20261006 ZJH 关于 y=x 镜像
    CHECK(rigidTransform(vecCross, vecMirror, Vec2{}, RigidMethod::AverageDistance, &pose) == AlignStatus::Singular);
    CHECK(rigidTransformProduct(vecCross, vecMirror, RigidMethod::MinDistance, &pose) == AlignStatus::Singular);
    // 20261006 ZJH 平移过的镜像同样退化（去质心后判）
    const std::vector<Vec2> vecMirrorShift = {{5.0, 4.0}, {5.0, 2.0}, {6.0, 3.0}, {4.0, 3.0}};  // 20261006 ZJH 镜像 + (5,3)
    CHECK(rigidTransform(vecCross, vecMirrorShift, Vec2{}, RigidMethod::AverageDistance, &pose) == AlignStatus::Singular);
}

TEST_CASE("S-SOL-04 最优化法（02 §2.7.4 样例）：四角转 0.3° 平移 (0.2,−0.1) → 平台 (0.2,−0.1,0.3°)、产品 (0.197368,−0.094771,0.3°)；规格带噪声数差 <1e-3") {
    const std::vector<Vec2> vecObj = sampleCorners();                                  // 20261006 ZJH 对象四角
    const std::vector<Vec2> vecTar = rigidMap(vecObj, 0.3, Vec2{}, Vec2{0.2, -0.1});   // 20261006 ZJH 目标 = 绕原点转 0.3° 再平移（无噪声）
    AlignSolveParam param;                     // 20261006 ZJH 4v4 方式 0（定位点最优化，缺省）
    AlignSolveResult result;                   // 20261006 ZJH 输出
    REQUIRE(solveAlign(mainPts(vecObj), mainPts(vecTar), AlignLayout{4, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::Optimize);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.2, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.1, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.3, 1e-9);
    // 20261006 ZJH 产品偏差以对象质心 (1, 0.5) 为中心：XY = R(0.3°)s̄ + t − s̄
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.19736831033171498, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.09477089004486672, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dDeg, 0.3, 1e-9);
    // 20261006 ZJH 规格数（加了 ±0.002 噪声、噪声值没印出）：产品 (0.19787,−0.09477)、平台 (0.20051,−0.10002) 与无噪声解差 <1e-3
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.19787, 1e-3);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.20051, 1e-3);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.10002, 1e-3);
    // 20261006 ZJH 分支 A 不写位姿（BV m_ObjectBasePos 只在几何分支写）
    CHECK(result.poseObject.dX == 0.0);
    // 20261006 ZJH S-SOL-03：最优化路径不应用垂直模式——模式 0 下结果不变
    param.eVertical = VerticalMode::Minus90;
    AlignSolveResult resultV;  // 20261006 ZJH 垂直模式 0 的结果
    REQUIRE(solveAlign(mainPts(vecObj), mainPts(vecTar), AlignLayout{4, false}, param, PlatformType::XYD, false, &resultV) ==
            AlignStatus::Ok);
    CHECK(resultV.posePlatform.dDeg == result.posePlatform.dDeg);
    CHECK(resultV.poseProduct.dX == result.poseProduct.dX);
    // 20261006 ZJH K-06：移动类型 XY 时产品偏差角清零、平台 = 产品偏差（XY 是以质心为中心的平移）
    param.eVertical = VerticalMode::None;
    param.eMove = AlignMoveType::XY;
    REQUIRE(solveAlign(mainPts(vecObj), mainPts(vecTar), AlignLayout{8, true}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.poseProduct.dDeg == 0.0);
    CHECK(result.posePlatform.dDeg == 0.0);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.19736831033171498, 1e-9);
    // 20261006 ZJH 3v3 方式 0、5v5 方式 0 同属分支 A
    param.eMove = AlignMoveType::XYD;
    const std::vector<Vec2> vecObj3 = {vecObj[0], vecObj[1], vecObj[2]};          // 20261006 ZJH 三点
    const std::vector<Vec2> vecTar3 = {vecTar[0], vecTar[1], vecTar[2]};
    REQUIRE(solveAlign(mainPts(vecObj3), mainPts(vecTar3), AlignLayout{6, true}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.2, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.3, 1e-9);
    std::vector<Vec2> vecObj5 = vecObj;  // 20261006 ZJH 五点
    vecObj5.push_back(Vec2{2.0, 1.0});
    REQUIRE(solveAlign(mainPts(vecObj5), mainPts(rigidMap(vecObj5, 0.3, Vec2{}, Vec2{0.2, -0.1})), AlignLayout{5, false}, param,
                       PlatformType::XYD, false, &result) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.1, 1e-9);
    // 20261006 ZJH 全部点重合（退化）：BV 刚体失败报 −10，本库 Singular
    const std::vector<Vec2> vecSame(4, Vec2{1.0, 1.0});
    CHECK(solveAlign(mainPts(vecSame), mainPts(vecTar), AlignLayout{4, false}, AlignSolveParam{}, PlatformType::XYD, false, &result) ==
          AlignStatus::Singular);
}

TEST_CASE("S-SOL-04 最优化 XYPD 两步法（P6 平台，solveOptimizePoints 直接调）：先求目标→对象角 θd，再求对象→R(θd)T 的平移；solveAlign 对 XYPD 仍回 NotSupported") {
    const std::vector<Vec2> vecObj = {{-19.0, -9.5}, {21.0, -9.5}, {-19.0, 10.5}};        // 20261006 ZJH 对象
    const std::vector<Vec2> vecTar = rigidMap(vecObj, 0.5, Vec2{}, Vec2{0.3, -0.2});       // 20261006 ZJH 目标 = R(0.5°)O + t
    Pose poseProduct;   // 20261006 ZJH 产品偏差
    Pose posePlatform;  // 20261006 ZJH 平台偏差
    REQUIRE(solveOptimizePoints(vecObj, vecTar, AlignMoveType::XYD, PlatformType::XYPD, RigidMethod::AverageDistance, &poseProduct,
                                &posePlatform) == AlignStatus::Ok);
    // 20261006 ZJH θd = −0.5°；R(θd)T = O + R(−0.5°)t → 平台平移 = R(−0.5°)t
    ALIGN_CHECK_NEAR(posePlatform.dDeg, -0.5, 1e-9);
    ALIGN_CHECK_NEAR(posePlatform.dX, 0.2982432698195766, 1e-9);
    ALIGN_CHECK_NEAR(posePlatform.dY, -0.20261034526234645, 1e-9);
    ALIGN_CHECK_NEAR(poseProduct.dDeg, 0.5, 1e-9);  // 20261006 ZJH 产品偏差照常
    // 20261006 ZJH XY 类平台走「其它平台」分支（以原点为中心直接求）
    REQUIRE(solveOptimizePoints(vecObj, vecTar, AlignMoveType::XYD, PlatformType::XY, RigidMethod::AverageDistance, &poseProduct,
                                &posePlatform) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(posePlatform.dDeg, 0.5, 1e-9);
    // 20261006 ZJH 平台闸门：非 XYD 一律 NotSupported（XYPD 两次求解 S-SOL-07 归 P6）
    AlignSolveResult result;  // 20261006 ZJH 输出
    CHECK(solveAlign(mainPts(vecObj), mainPts(vecTar), AlignLayout{3, false}, AlignSolveParam{}, PlatformType::XYPD, false, &result) ==
          AlignStatus::NotSupported);
    CHECK(solveOptimizePoints(vecObj, vecTar, AlignMoveType::XYD, PlatformType::XYD, RigidMethod::AverageDistance, nullptr,
                              &posePlatform) == AlignStatus::InvalidArgument);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-SOL-01 多点位姿（02 §2.7.1 表）
// ---------------------------------------------------------------------------

TEST_CASE("S-SOL-01 3v3 位姿：方式 0/1/2/3 = 质心 / P0 / P1 / P2，角 = avg(∠01,∠02)（弧度相加除 2，不做圆周平均 K-03）") {
    std::vector<CoordPos> vec3 = mainPts({{0.0, 0.0}, {10.0, 1.0}, {0.5, 8.0}});  // 20261006 ZJH 三点
    AlignSolveParam param;  // 20261006 ZJH 方式表
    Pose pose;              // 20261006 ZJH 输出
    const double dAvg = 46.067129381251135;  // 20261006 ZJH (5.710593 + 86.423666)/2
    REQUIRE(alignProductPose(vec3, AlignLayout{3, false}, param, false, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 3.5, 1e-12);
    ALIGN_CHECK_NEAR(pose.dY, 3.0, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, dAvg, 1e-9);
    const Vec2 arrExpect[3] = {{0.0, 0.0}, {10.0, 1.0}, {0.5, 8.0}};  // 20261006 ZJH 方式 1/2/3 的位置
    for (int nMode = 1; nMode <= 3; ++nMode) {
        INFO("3v3 mode=", nMode);
        param.e3v3 = static_cast<Align3v3Mode>(nMode);
        REQUIRE(alignProductPose(vec3, AlignLayout{6, true}, param, false, false, &pose) == AlignStatus::Ok);
        CHECK(pose.dX == arrExpect[nMode - 1].dX);
        CHECK(pose.dY == arrExpect[nMode - 1].dY);
        ALIGN_CHECK_NEAR(pose.dDeg, dAvg, 1e-9);
    }
    // 20261006 ZJH K-03 回绕：两条线角 179° 与 −179° 平均成 0°（不是 180°）——照抄 BV
    const double dSin = std::sin(degToRad(1.0));  // 20261006 ZJH sin 1°
    const double dCos = std::cos(degToRad(1.0));  // 20261006 ZJH cos 1°
    vec3 = mainPts({{0.0, 0.0}, {-10.0 * dCos, 10.0 * dSin}, {-10.0 * dCos, -10.0 * dSin}});
    param.e3v3 = Align3v3Mode::MainPos123C1;
    REQUIRE(alignProductPose(vec3, AlignLayout{3, false}, param, false, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.0, 1e-9);
    // 20261006 ZJH 点数不足 / 方式越界
    CHECK(alignProductPose(mainPts({{0, 0}, {1, 0}}), AlignLayout{3, false}, param, false, false, &pose) == AlignStatus::InvalidArgument);
    param.e3v3 = static_cast<Align3v3Mode>(9);
    CHECK(alignProductPose(vec3, AlignLayout{3, false}, param, false, false, &pose) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-01 4v4 位姿：0–3 中线交点 + 长边取对边平均；4–7 以角为准；8–11 基础点同 0–3、权重点取圆相机 aux2；越界方式拒绝") {
    std::vector<CoordPos> vec4 = mainPts(skewQuad());  // 20261006 ZJH 一般四边形
    vec4[2].arrAux[2] = Vec2{-15.0, 6.0};              // 20261006 ZJH CH2 的圆心
    vec4[3].arrAux[2] = Vec2{16.0, 7.0};               // 20261006 ZJH CH3 的圆心
    AlignSolveParam param;  // 20261006 ZJH 方式表
    Pose pose;              // 20261006 ZJH 输出
    // 20261006 ZJH 方式 0–3：中线交点 (1.25, 0.65)、|01|>|02| → avg(01,23)
    for (int nMode = 0; nMode <= 3; ++nMode) {
        INFO("4v4 mode=", nMode);
        param.e4v4 = static_cast<Align4v4Mode>(nMode);
        REQUIRE(alignProductPose(vec4, AlignLayout{4, false}, param, false, false, &pose) == AlignStatus::Ok);
        ALIGN_CHECK_NEAR(pose.dX, 1.25, 1e-12);
        ALIGN_CHECK_NEAR(pose.dY, 0.65, 1e-12);
        ALIGN_CHECK_NEAR(pose.dDeg, 0.5715135713411996, 1e-9);
    }
    // 20261006 ZJH 方式 4–7：P0..P3 + 相邻两边平均（avg 有约 45° 的常数偏置，求解只用差）
    const double arrDeg[4] = {44.709284775517574, 44.99713542587696, 44.71070990185984, 44.99856055221926};  // 20261006 ZJH Python 复算
    for (int nMode = 4; nMode <= 7; ++nMode) {
        INFO("4v4 mode=", nMode);
        param.e4v4 = static_cast<Align4v4Mode>(nMode);
        REQUIRE(alignProductPose(vec4, AlignLayout{8, true}, param, false, false, &pose) == AlignStatus::Ok);
        CHECK(pose.dX == vec4[static_cast<std::size_t>(nMode - 4)].vPos.dX);
        ALIGN_CHECK_NEAR(pose.dDeg, arrDeg[nMode - 4], 1e-9);
    }
    // 20261006 ZJH 方式 8–11：bAuxiliary=false 同 0–3；true 取圆相机 aux2，角按圆位置（k=2：avg(23,02)；k=3：avg(23,13)）
    param.e4v4 = Align4v4Mode::MainPosGeometryWeight;
    param.nCirclePos = 2;
    REQUIRE(alignProductPose(vec4, AlignLayout{4, false}, param, false, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 1.25, 1e-12);
    REQUIRE(alignProductPose(vec4, AlignLayout{4, false}, param, true, false, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == -15.0);
    CHECK(pose.dY == 6.0);
    ALIGN_CHECK_NEAR(pose.dDeg, 44.71070990185984, 1e-9);
    param.nCirclePos = 3;
    REQUIRE(alignProductPose(vec4, AlignLayout{4, false}, param, true, false, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 16.0);
    ALIGN_CHECK_NEAR(pose.dDeg, 44.99856055221926, 1e-9);
    param.nCirclePos = 7;  // 20261006 ZJH 4v4 圆位置越界按 0（BAT:39163-39165）
    REQUIRE(alignProductPose(vec4, AlignLayout{4, false}, param, true, false, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == vec4[0].arrAux[2].dX);
    ALIGN_CHECK_NEAR(pose.dDeg, 44.709284775517574, 1e-9);
    // 20261006 ZJH 竖长矩形（|01| ≤ |02|）取 avg(13,02)
    param.e4v4 = Align4v4Mode::MainPosGeometry;
    REQUIRE(alignProductPose(mainPts({{0.0, 0.0}, {10.0, 0.3}, {-0.4, 30.0}, {9.8, 30.5}}), AlignLayout{4, false}, param, false, false,
                             &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 4.85, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, 90.5716675811745, 1e-9);
    // 20261006 ZJH 中线退化（四点重合）→ Singular（BV 返回 FALSE 且求解不查，【修】）；方式越界 → InvalidArgument
    CHECK(alignProductPose(mainPts({{1, 1}, {1, 1}, {1, 1}, {1, 1}}), AlignLayout{4, false}, param, false, false, &pose) ==
          AlignStatus::Singular);
    param.e4v4 = static_cast<Align4v4Mode>(13);
    CHECK(alignProductPose(vec4, AlignLayout{4, false}, param, false, false, &pose) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-01 5v5 位姿：圆位置 k 之外四点按下标升序成矩形；权重点取圆相机主点；方式 0 空分支不写输出；圆位置越界拒绝") {
    // 20261006 ZJH 同一个矩形 (−20,−10)(20,−9.7) / (−19.8,10.1)(20.3,10.4)：中线交点 (0.125, 0.2)、|ab|>|ac| → avg(ab,cd)=0.429175°（Python 复算）
    const double dRectX = 0.12499999999999999;   // 20261006 ZJH 期望中心 X
    const double dRectY = 0.1999999999999993;    // 20261006 ZJH 期望中心 Y
    const double dRectDeg = 0.42917451105157056;  // 20261006 ZJH 期望角
    std::vector<CoordPos> vec5 = mainPts({{-20.0, -10.0}, {0.2, -9.9}, {20.0, -9.7}, {-19.8, 10.1}, {20.3, 10.4}});  // 20261006 ZJH 圆在 CH1
    AlignSolveParam param;                              // 20261006 ZJH 方式表
    param.e5v5 = Align5v5Mode::MainPosGeometryWeight;   // 20261006 ZJH 方式 3
    param.nCirclePos = 1;                               // 20261006 ZJH 圆在位置 1 → 矩形 0 2 / 3 4
    Pose pose;                                          // 20261006 ZJH 输出
    REQUIRE(alignProductPose(vec5, AlignLayout{5, false}, param, false, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, dRectX, 1e-12);
    ALIGN_CHECK_NEAR(pose.dY, dRectY, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, dRectDeg, 1e-9);
    REQUIRE(alignProductPose(vec5, AlignLayout{5, false}, param, true, false, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 0.2);  // 20261006 ZJH 权重点 = 圆相机主点（不是 aux2）
    CHECK(pose.dY == -9.9);
    ALIGN_CHECK_NEAR(pose.dDeg, dRectDeg, 1e-9);
    // 20261006 ZJH 圆在 CH2：剩下 (0,1,3,4) 是同一个矩形，结果相同
    vec5 = mainPts({{-20.0, -10.0}, {20.0, -9.7}, {0.2, -9.9}, {-19.8, 10.1}, {20.3, 10.4}});
    param.nCirclePos = 2;
    REQUIRE(alignProductPose(vec5, AlignLayout{10, true}, param, false, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, dRectX, 1e-12);
    ALIGN_CHECK_NEAR(pose.dY, dRectY, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, dRectDeg, 1e-9);
    // 20261006 ZJH 方式 0：BV 空分支，返回成功但不写输出
    param.e5v5 = Align5v5Mode::MainPosOptimize;
    pose = Pose{9.0, 9.0, 9.0};
    REQUIRE(alignProductPose(vec5, AlignLayout{5, false}, param, false, false, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 9.0);
    // 20261006 ZJH 圆位置越界（BV default 返回 FALSE）、方式越界
    param.e5v5 = Align5v5Mode::AuxPosGeometryWeight;
    param.nCirclePos = 5;
    CHECK(alignProductPose(vec5, AlignLayout{5, false}, param, false, false, &pose) == AlignStatus::InvalidArgument);
    param.nCirclePos = 0;
    param.e5v5 = static_cast<Align5v5Mode>(6);
    CHECK(alignProductPose(vec5, AlignLayout{5, false}, param, false, false, &pose) == AlignStatus::InvalidArgument);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-SOL-05 权重合成
// ---------------------------------------------------------------------------

TEST_CASE("S-SOL-05 权重（4v4 方式 8 分支 B）：角度只取基础解、只混合 XY；权重平台 XY = T_w − R(θ_b)O_w；w=0/0.8/1") {
    const double dTheta = 0.4;             // 20261006 ZJH 真值转角
    const Vec2 vT{0.25, -0.15};            // 20261006 ZJH 真值平移
    const Vec2 vDelta{0.05, 0.03};         // 20261006 ZJH 目标圆相对四角的额外偏移（让权重解与基础解不同）
    std::vector<CoordPos> vecObj = mainPts(skewQuad());                               // 20261006 ZJH 对象四角
    vecObj[0].arrAux[2] = Vec2{-15.0, -6.0};                                          // 20261006 ZJH 对象圆心在 CH0
    std::vector<CoordPos> vecTar = mainPts(rigidMap(skewQuad(), dTheta, Vec2{}, vT));  // 20261006 ZJH 目标四角 = 精确刚体
    vecTar[0].arrAux[2] = rotateDeg(Vec2{-15.0, -6.0}, dTheta) + vT + vDelta;          // 20261006 ZJH 目标圆心多偏 δ
    AlignSolveParam param;                            // 20261006 ZJH 4v4 方式 8
    param.e4v4 = Align4v4Mode::MainPosOptimizeWeight;
    param.nCirclePos = 0;
    // 20261006 ZJH 期望（Python 复算）：平台 XY = t + w·δ；产品 XY = (1−w)(d̄−s̄) + w(T_w − O_w)；两个角都 = θ
    const double arrW[3] = {0.0, 0.8, 1.0};
    const Vec2 arrProd[3] = {{0.24543171918806994, -0.1412892646690418},
                             {0.32288882480309283, -0.2079160038952418},
                             {0.3422531012068486, -0.2245726887017918}};
    for (int i = 0; i < 3; ++i) {
        INFO("w=", arrW[i]);
        param.dWeight = arrW[i];
        AlignSolveResult result;  // 20261006 ZJH 输出
        REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{4, false}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
        CHECK(result.eBranch == SolveBranch::OptimizeWeight4);
        ALIGN_CHECK_NEAR(result.posePlatform.dDeg, dTheta, 1e-9);
        ALIGN_CHECK_NEAR(result.poseProduct.dDeg, dTheta, 1e-9);
        ALIGN_CHECK_NEAR(result.posePlatform.dX, vT.dX + arrW[i] * vDelta.dX, 1e-9);
        ALIGN_CHECK_NEAR(result.posePlatform.dY, vT.dY + arrW[i] * vDelta.dY, 1e-9);
        ALIGN_CHECK_NEAR(result.poseProduct.dX, arrProd[i].dX, 1e-9);
        ALIGN_CHECK_NEAR(result.poseProduct.dY, arrProd[i].dY, 1e-9);
        CHECK(result.poseObjectWeight.dX == 0.0);  // 20261006 ZJH 分支 B 不写权重点位姿
    }
    // 20261006 ZJH 权重解的平台变换按平台类型（PlatformTransform）：XYPD 转目标、XY 类不转
    const Pose poseOw{1.0, 2.0, 0.0};   // 20261006 ZJH O_w
    const Pose poseTw{1.5, 2.5, 0.0};   // 20261006 ZJH T_w
    // 20261006 ZJH 期望值用 bvlib 独立复算的常数（评审：不调被测库的 rotateDeg 算期望）
    const Vec2 vXyd = weightPlatformXY(poseOw, poseTw, 30.0, PlatformType::XYD);
    ALIGN_CHECK_NEAR(vXyd.dX, 1.6339745962155612, 1e-12);  // 20261006 ZJH T_w − R(30°)O_w
    ALIGN_CHECK_NEAR(vXyd.dY, 0.2679491924311228, 1e-12);
    const Vec2 vXypd = weightPlatformXY(poseOw, poseTw, 30.0, PlatformType::XYPD);
    ALIGN_CHECK_NEAR(vXypd.dX, -0.9509618943233418, 1e-12);  // 20261006 ZJH R(30°)T_w − O_w
    ALIGN_CHECK_NEAR(vXypd.dY, 0.9150635094610968, 1e-12);
    const Vec2 vXy = weightPlatformXY(poseOw, poseTw, 30.0, PlatformType::X);
    ALIGN_CHECK_NEAR(vXy.dX, 0.5, 1e-12);
    // 20261006 ZJH 权重非有限：拒绝
    param.dWeight = std::nan("");
    AlignSolveResult result;  // 20261006 ZJH 输出
    CHECK(solveAlign(vecObj, vecTar, AlignLayout{4, false}, param, PlatformType::XYD, false, &result) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-05 权重（4v4 方式 10 分支 D）：基础解 = 中线交点位姿 + 几何法；记下基础与权重点位姿；结果与分支 B 同形") {
    const double dTheta = 0.4;       // 20261006 ZJH 真值转角
    const Vec2 vT{0.25, -0.15};      // 20261006 ZJH 真值平移
    const Vec2 vDelta{0.05, 0.03};   // 20261006 ZJH 圆的额外偏移
    std::vector<CoordPos> vecObj = mainPts(skewQuad());                               // 20261006 ZJH 对象四角
    vecObj[0].arrAux[2] = Vec2{-15.0, -6.0};                                          // 20261006 ZJH 对象圆心
    std::vector<CoordPos> vecTar = mainPts(rigidMap(skewQuad(), dTheta, Vec2{}, vT));  // 20261006 ZJH 目标四角
    vecTar[0].arrAux[2] = rotateDeg(Vec2{-15.0, -6.0}, dTheta) + vT + vDelta;          // 20261006 ZJH 目标圆心
    AlignSolveParam param;                                                             // 20261006 ZJH 4v4 方式 10，权重 0.8
    param.e4v4 = Align4v4Mode::MainPosGeometryWeight;
    AlignSolveResult result;  // 20261006 ZJH 输出
    REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{4, false}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::GeometryWeight);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, dTheta, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.29, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.126, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.3228888248030929, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.20791600389524129, 1e-9);
    // 20261006 ZJH 分支 D 记基础位姿与权重点位姿（BV m_ObjectBasePos / m_ObjectWeightPos，界面显示）
    ALIGN_CHECK_NEAR(result.poseObject.dX, 1.25, 1e-12);
    ALIGN_CHECK_NEAR(result.poseObject.dDeg, 0.5715135713411996, 1e-9);
    CHECK(result.poseObjectWeight.dX == -15.0);
    ALIGN_CHECK_NEAR(result.poseTargetWeight.dX, vecTar[0].arrAux[2].dX, 1e-12);
}

TEST_CASE("S-SOL-05 权重（5v5 方式 1 分支 C、方式 3 分支 D）：基础解去掉圆相机；权重点 = 圆相机主点；平台 XY = t + w·δ") {
    const double dTheta = -0.3;      // 20261006 ZJH 真值转角
    const Vec2 vT{0.12, 0.2};        // 20261006 ZJH 真值平移
    const Vec2 vDelta{-0.04, 0.02};  // 20261006 ZJH 圆相机多偏 δ
    const std::vector<Vec2> vecObjPts = {{-20.0, -10.0}, {20.0, -9.6}, {-19.7, 10.2}, {20.4, 10.5}, {0.5, -4.0}};  // 20261006 ZJH 圆在 CH4
    std::vector<Vec2> vecTarPts = rigidMap(vecObjPts, dTheta, Vec2{}, vT);  // 20261006 ZJH 目标
    vecTarPts[4] = vecTarPts[4] + vDelta;                                   // 20261006 ZJH 圆相机多偏
    AlignSolveParam param;  // 20261006 ZJH 5v5 方式 1，圆在 4，权重 0.8
    param.e5v5 = Align5v5Mode::MainPosOptimizeWeight;
    param.nCirclePos = 4;
    AlignSolveResult result;  // 20261006 ZJH 输出
    REQUIRE(solveAlign(mainPts(vecObjPts), mainPts(vecTarPts), AlignLayout{10, true}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::OptimizeWeight5);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, dTheta, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.088, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 0.216, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.07152693087781604, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, 0.21376546661517554, 1e-9);
    // 20261006 ZJH 方式 3（几何 + 权重）：基础解由矩形 (0..3) 位姿得出，同样 θ 与 t
    param.e5v5 = Align5v5Mode::MainPosGeometryWeight;
    REQUIRE(solveAlign(mainPts(vecObjPts), mainPts(vecTarPts), AlignLayout{5, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::GeometryWeight);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, dTheta, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.088, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.07152693087781606, 1e-9);
    CHECK(result.poseObjectWeight.dX == 0.5);  // 20261006 ZJH 权重点 = 圆相机主点
    // 20261006 ZJH 圆位置越界：分支 C 的 _Optimize_Weight 返回 FALSE
    param.e5v5 = Align5v5Mode::AuxPosOptimizeWeight;
    param.nCirclePos = -1;
    CHECK(solveAlign(mainPts(vecObjPts), mainPts(vecTarPts), AlignLayout{5, false}, param, PlatformType::XYD, false, &result) ==
          AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-05 K-06 权重分支 B / C / D 在移动类型 XY 下：基础解与权重解的角都清零，平台变换按 0° 做——平台偏差 = 产品偏差、两个角都是 0") {
    // 20261006 ZJH 分支 B（4v4 方式 8）：数据同上面分支 B 用例
    std::vector<CoordPos> vecObj = mainPts(skewQuad());                                 // 20261006 ZJH 对象四角
    vecObj[0].arrAux[2] = Vec2{-15.0, -6.0};                                            // 20261006 ZJH 对象圆心
    std::vector<CoordPos> vecTar = mainPts(rigidMap(skewQuad(), 0.4, Vec2{}, Vec2{0.25, -0.15}));  // 20261006 ZJH 目标四角
    vecTar[0].arrAux[2] = rotateDeg(Vec2{-15.0, -6.0}, 0.4) + Vec2{0.25, -0.15} + Vec2{0.05, 0.03};  // 20261006 ZJH 目标圆心多偏 δ
    AlignSolveParam param;  // 20261006 ZJH 4v4 方式 8、权重 0.8、移动类型 XY
    param.e4v4 = Align4v4Mode::MainPosOptimizeWeight;
    param.eMove = AlignMoveType::XY;
    AlignSolveResult result;  // 20261006 ZJH 输出
    REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{4, false}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::OptimizeWeight4);
    CHECK(result.poseProduct.dDeg == 0.0);
    CHECK(result.posePlatform.dDeg == 0.0);
    // 20261006 ZJH bvlib 复算：0.2·(质心为中心的平移) + 0.8·(T_w − O_w)，平台与产品同值
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.32288882480309283, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.2079160038952418, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.32288882480309283, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.2079160038952418, 1e-9);
    // 20261006 ZJH 分支 D（4v4 方式 10）：0.2·(中线交点之差) + 0.8·(T_w − O_w)
    param.e4v4 = Align4v4Mode::MainPosGeometryWeight;
    REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{4, false}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::GeometryWeight);
    CHECK(result.poseProduct.dDeg == 0.0);
    CHECK(result.posePlatform.dDeg == 0.0);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.3228888248030929, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.20791600389524129, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.3228888248030929, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.20791600389524129, 1e-9);
    // 20261006 ZJH 分支 C（5v5 方式 1，圆在 4）：数据同上面分支 C 用例
    const std::vector<Vec2> vecObjPts = {{-20.0, -10.0}, {20.0, -9.6}, {-19.7, 10.2}, {20.4, 10.5}, {0.5, -4.0}};  // 20261006 ZJH 对象
    std::vector<Vec2> vecTarPts = rigidMap(vecObjPts, -0.3, Vec2{}, Vec2{0.12, 0.2});  // 20261006 ZJH 目标
    vecTarPts[4] = vecTarPts[4] + Vec2{-0.04, 0.02};                                   // 20261006 ZJH 圆相机多偏 δ
    AlignSolveParam param5;  // 20261006 ZJH 5v5 方式 1、圆在 4、权重 0.8、移动类型 XY
    param5.e5v5 = Align5v5Mode::MainPosOptimizeWeight;
    param5.nCirclePos = 4;
    param5.eMove = AlignMoveType::XY;
    REQUIRE(solveAlign(mainPts(vecObjPts), mainPts(vecTarPts), AlignLayout{10, true}, param5, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::OptimizeWeight5);
    CHECK(result.poseProduct.dDeg == 0.0);
    CHECK(result.posePlatform.dDeg == 0.0);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.07152693087781604, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, 0.21376546661517554, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.07152693087781604, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 0.21376546661517554, 1e-9);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-SOL-06 自选点
// ---------------------------------------------------------------------------

TEST_CASE("S-SOL-06 07-R-29 自选点组合框编码三例：勾 3 个 → 7 项 / 7 项、下标 2 = 线12_线13；4 位勾 1、2 → 4 / 2（追加垂直中心）；勾 1、4 → 3 / 1") {
    CustomAlignCombo combo;  // 20261006 ZJH 输出
    // 20261006 ZJH 例 1：勾选位置 1、2、3（下标 0、1、2）
    REQUIRE(customAlignCombo({0, 1, 2}, 4, false, &combo) == AlignStatus::Ok);
    CHECK(combo.centerCount() == 7);
    CHECK(combo.angleCount() == 7);
    CHECK_FALSE(combo.bVerticalAppended);
    REQUIRE(combo.vecLines.size() == 3u);
    CHECK(combo.vecLines[0] == std::array<int, 2>{0, 1});  // 20261006 ZJH L0 = 线12
    CHECK(combo.vecLines[1] == std::array<int, 2>{0, 2});  // 20261006 ZJH L1 = 线13
    CHECK(combo.vecLines[2] == std::array<int, 2>{1, 2});  // 20261006 ZJH L2 = 线23
    REQUIRE(combo.vecAngleMembers.size() == 7u);
    CHECK(combo.vecAngleMembers[2] == std::vector<int>{0, 1});  // 20261006 ZJH 下标 2 = 线12_线13_平均角度
    CHECK(combo.vecCenterMembers[2] == std::vector<int>{0, 1});  // 20261006 ZJH 位置表下标 2 = 位置12中点
    CHECK(combo.vecCenterMembers[6] == std::vector<int>{0, 1, 2});
    // 20261006 ZJH 例 2：不分离 4 位、勾位置 1、2 → 不在排除对 → 追加垂直中心
    REQUIRE(customAlignCombo({0, 1}, 4, false, &combo) == AlignStatus::Ok);
    CHECK(combo.centerCount() == 4);
    CHECK(combo.angleCount() == 2);
    CHECK(combo.bVerticalAppended);
    // 20261006 ZJH 例 3：勾位置 1、4（下标 0、3）→ 属于排除对 {0,3} → 不追加
    REQUIRE(customAlignCombo({0, 3}, 4, false, &combo) == AlignStatus::Ok);
    CHECK(combo.centerCount() == 3);
    CHECK(combo.angleCount() == 1);
    // 20261006 ZJH 其余排除对与取模：分离 10 位（nCalPos=5）下标 1、4 排除；不分离 5 位下标 1、2 排除；0、2 追加
    REQUIRE(customAlignCombo({1, 4}, 10, true, &combo) == AlignStatus::Ok);
    CHECK_FALSE(combo.bVerticalAppended);
    REQUIRE(customAlignCombo({1, 2}, 5, false, &combo) == AlignStatus::Ok);
    CHECK_FALSE(combo.bVerticalAppended);
    REQUIRE(customAlignCombo({0, 2}, 5, false, &combo) == AlignStatus::Ok);
    CHECK(combo.bVerticalAppended);
    // 20261006 ZJH 5 点：31 项位置、10 条线、1023 项角度
    REQUIRE(customAlignCombo({0, 1, 2, 3, 4}, 5, false, &combo) == AlignStatus::Ok);
    CHECK(combo.centerCount() == 31);
    CHECK(combo.vecLines.size() == 10u);
    CHECK(combo.angleCount() == 1023);
    // 20261006 ZJH 非法：少于 2 个（BV 两框为空存 −1）、多于 5、非升序、越界、形态
    CHECK(customAlignCombo({0}, 4, false, &combo) == AlignStatus::InvalidArgument);
    CHECK(customAlignCombo({0, 1, 2, 3, 4, 5}, 6, false, &combo) == AlignStatus::InvalidArgument);
    CHECK(customAlignCombo({1, 0}, 4, false, &combo) == AlignStatus::InvalidArgument);
    CHECK(customAlignCombo({0, 10}, 4, false, &combo) == AlignStatus::InvalidArgument);
    CHECK(customAlignCombo({0, 1}, 1, true, &combo) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-06 K-14 自选点解码：掩码表顺序；n=2 时位置下标在追加重构点之前检查（重构中心选不到）、重构角可选；对象 / 目标各用各的表") {
    std::vector<CoordPos> vec4 = mainPts({{0.0, 0.0}, {10.0, 1.0}, {0.5, 8.0}, {11.0, 9.0}});  // 20261006 ZJH 4 点
    AlignPosSet set;                                       // 20261006 ZJH 启用 0、1、2
    set.arrEnableObject = {true, true, true, false, false, false, false, false, false, false};
    Pose pose;                                             // 20261006 ZJH 输出
    set.nObjectPos = 6;    // 20261006 ZJH 掩码 7 → 三点平均
    set.nObjectAngle = 2;  // 20261006 ZJH 掩码 3 → L0、L1 平均
    REQUIRE(customCenterAndAngle(vec4, set, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 3.5, 1e-12);
    ALIGN_CHECK_NEAR(pose.dY, 3.0, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, 46.067129381251135, 1e-9);
    set.nObjectPos = 3;    // 20261006 ZJH 掩码 4 → 只有第 3 个启用点（P2）
    set.nObjectAngle = 4;  // 20261006 ZJH 掩码 5 → L0、L2
    REQUIRE(customCenterAndAngle(vec4, set, false, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 0.5);
    ALIGN_CHECK_NEAR(pose.dDeg, 74.66312066083188, 1e-9);
    set.nObjectAngle = 6;  // 20261006 ZJH 掩码 7 → 三线平均
    REQUIRE(customCenterAndAngle(vec4, set, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dDeg, 78.58330231555546, 1e-9);
    set.nObjectAngle = 7;  // 20261006 ZJH 3 点没有追加项：角度表只有 7 项
    CHECK(customCenterAndAngle(vec4, set, false, &pose) == AlignStatus::InvalidArgument);
    // 20261006 ZJH n=2：启用 0、1，带辅助点（公共边水平用 aux0，侧边 aux1）
    std::vector<CoordPos> vec2 = mainPts({{-20.0, 5.0}, {20.0, 5.5}});
    vec2[0].arrAux[0] = Vec2{-18.0, 4.9};
    vec2[0].arrAux[1] = Vec2{-20.2, 7.0};
    vec2[1].arrAux[0] = Vec2{18.0, 5.6};
    vec2[1].arrAux[1] = Vec2{20.3, 8.0};
    AlignPosSet set2;        // 20261006 ZJH 缺省启用 0、1
    set2.nObjectPos = 3;     // 20261006 ZJH 界面上的「位置12垂直中心对位」（追加项，下标 3）
    CHECK(customCenterAndAngle(vec2, set2, false, &pose) == AlignStatus::InvalidArgument);  // 20261006 ZJH K-14：选不到
    set2.nObjectPos = 2;     // 20261006 ZJH 位置12中点
    set2.nObjectAngle = 1;   // 20261006 ZJH 追加项：两点重构角
    REQUIRE(customCenterAndAngle(vec2, set2, false, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, 1.1139442267334196, 1e-9);
    Pose poseRe;  // 20261006 ZJH 重构本身：P0'、P1' 是侧边点在公共边上的垂足
    REQUIRE(customPairRestruct(vec2[0], vec2[1], &poseRe) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseRe.dX, 0.09371456779458498, 1e-9);
    ALIGN_CHECK_NEAR(poseRe.dY, 5.251822227707117, 1e-9);
    set2.nObjectAngle = 2;   // 20261006 ZJH 越界
    CHECK(customCenterAndAngle(vec2, set2, false, &pose) == AlignStatus::InvalidArgument);
    // 20261006 ZJH 目标侧用目标表：启用 0、1、3，下标都是 0
    AlignPosSet setT;  // 20261006 ZJH 目标表
    setT.arrEnableTarget = {true, true, false, true, false, false, false, false, false, false};
    REQUIRE(customCenterAndAngle(vec4, setT, true, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 0.0);  // 20261006 ZJH 下标 0 → 第一个启用点
    ALIGN_CHECK_NEAR(pose.dDeg, 5.710593137499643, 1e-9);  // 20261006 ZJH 角下标 0 → L0 = 线(0,1)
    // 20261006 ZJH 非法：启用数 < 2、启用下标超出点数、启用数多于点数
    AlignPosSet setBad;  // 20261006 ZJH 只启用 0
    setBad.arrEnableObject = {true, false, false, false, false, false, false, false, false, false};
    CHECK(customCenterAndAngle(vec4, setBad, false, &pose) == AlignStatus::InvalidArgument);
    setBad.arrEnableObject = {true, false, false, false, false, true, false, false, false, false};
    CHECK(customCenterAndAngle(vec4, setBad, false, &pose) == AlignStatus::InvalidArgument);
    CHECK(customCenterAndAngle(vec4, set, false, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-06 4v4 方式 12 求解（分支 E 几何）：对象用对象表、目标用目标表（BV 传 !bCurObject）") {
    const std::vector<Vec2> vecObjPts = {{0.0, 0.0}, {10.0, 1.0}, {0.5, 8.0}, {11.0, 9.0}};  // 20261006 ZJH 对象
    const std::vector<Vec2> vecTarPts = rigidMap(vecObjPts, 0.5, Vec2{}, Vec2{0.2, 0.1});    // 20261006 ZJH 目标
    AlignSolveParam param;                     // 20261006 ZJH 4v4 方式 12
    param.e4v4 = Align4v4Mode::Custom;
    param.posSet.arrEnableObject = {true, true, true, false, false, false, false, false, false, false};  // 20261006 ZJH 对象 0、1、2
    param.posSet.arrEnableTarget = {true, true, false, true, false, false, false, false, false, false};  // 20261006 ZJH 目标 0、1、3
    param.posSet.nObjectPos = 6;
    param.posSet.nObjectAngle = 2;
    param.posSet.nTargetPos = 6;
    param.posSet.nTargetAngle = 2;
    AlignSolveResult result;  // 20261006 ZJH 输出
    REQUIRE(solveAlign(mainPts(vecObjPts), mainPts(vecTarPts), AlignLayout{4, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::Geometry);
    ALIGN_CHECK_NEAR(result.poseTarget.dDeg, 23.0, 1e-9);  // 20261006 ZJH avg(∠01, ∠03) + 0.5 = 22.5 + 0.5
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, -23.067129381251135, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 2.775054454996571, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 2.1054855938315207, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 3.670645009787953, 1e-9);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-PIX-09 4v4 / 5v5 辅助点重构
// ---------------------------------------------------------------------------

namespace {

// 20261006 ZJH 转 2° 的 40×20 矩形四角（左上 (−20,−10)），aux0 在横边（上：0、1；下：2、3）、aux1 在竖边（左：0、2；右：1、3），
// 主点故意偏离角点 (0.3, −0.2)
std::vector<CoordPos> restructRect() {
    const Vec2 vBase{-20.0, -10.0};                    // 20261006 ZJH 左上角
    const Vec2 vUx = rotateDeg(Vec2{1.0, 0.0}, 2.0);   // 20261006 ZJH 横边方向
    const Vec2 vUy = rotateDeg(Vec2{0.0, 1.0}, 2.0);   // 20261006 ZJH 竖边方向
    const Vec2 arrCorner[4] = {vBase, vBase + vUx * 40.0, vBase + vUy * 20.0, vBase + vUx * 40.0 + vUy * 20.0};  // 20261006 ZJH 四角
    const double arrA0[4] = {5.0, -6.0, 4.0, -7.0};    // 20261006 ZJH aux0 沿横边的距离
    const double arrA1[4] = {3.0, 4.0, -2.0, -5.0};    // 20261006 ZJH aux1 沿竖边的距离
    std::vector<CoordPos> vec(4);                      // 20261006 ZJH 结果
    for (std::size_t i = 0; i < 4u; ++i) {
        vec[i].vPos = arrCorner[i] + Vec2{0.3, -0.2};            // 20261006 ZJH 主点偏离
        vec[i].arrAux[0] = arrCorner[i] + vUx * arrA0[i];        // 20261006 ZJH 横边上的点
        vec[i].arrAux[1] = arrCorner[i] + vUy * arrA1[i];        // 20261006 ZJH 竖边上的点
        vec[i].dAngle = 7.0;                                     // 20261006 ZJH 角度（重构不改）
    }
    return vec;  // 20261006 ZJH 返回
}

}  // namespace

TEST_CASE("S-PIX-09 4v4 辅助点重构（方式 1/3/9/11）：上 L0、右 L1、下 L2、左 L3，四角 = 相邻两边交点，只改主点") {
    const Vec2 arrCorner[4] = {{-20.0, -10.0},
                               {19.975633080763828, -8.604020131899961},
                               {-20.69798993405002, 9.987816540381914},
                               {19.277643146713807, 11.383796408481953}};  // 20261006 ZJH Python 复算的真角点
    AlignSolveParam param;                        // 20261006 ZJH 4v4 方式 3（辅助点几何）
    param.e4v4 = Align4v4Mode::AuxPosGeometry;
    for (bool bSep : {false, true}) {
        INFO("separate=", bSep);
        std::vector<CoordPos> vec = restructRect();  // 20261006 ZJH 一侧四点
        REQUIRE(restructPoints(&vec, AlignLayout{bSep ? 8 : 4, bSep}, param) == AlignStatus::Ok);
        for (std::size_t i = 0; i < 4u; ++i) {
            ALIGN_CHECK_NEAR(vec[i].vPos.dX, arrCorner[i].dX, 1e-9);
            ALIGN_CHECK_NEAR(vec[i].vPos.dY, arrCorner[i].dY, 1e-9);
            CHECK(vec[i].dAngle == 7.0);  // 20261006 ZJH 角度不动
        }
    }
    // 20261006 ZJH 方式 0（定位点最优化）不重构
    param.e4v4 = Align4v4Mode::MainPosOptimize;
    std::vector<CoordPos> vec = restructRect();
    REQUIRE(restructPoints(&vec, AlignLayout{4, false}, param) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vec[0].vPos.dX, -19.7, 1e-12);
    // 20261006 ZJH 一条边退化（左边两个 aux1 重合）：涉及左边的 P0、P2 保持原值，P1、P3 照常
    // 20261006 ZJH D-122：BV 此时直线留缺省 x 轴、照样求交写垃圾值；本库保持原值并报出 2 个槽求不出（可识别）
    param.e4v4 = Align4v4Mode::AuxPosOptimizeWeight;
    vec = restructRect();
    vec[2].arrAux[1] = vec[0].arrAux[1];
    int nUnresolved = -1;  // 20261006 ZJH 保持原值的槽数
    REQUIRE(restructPoints(&vec, AlignLayout{4, false}, param, -1, &nUnresolved) == AlignStatus::Ok);
    CHECK(nUnresolved == 2);
    ALIGN_CHECK_NEAR(vec[0].vPos.dX, -19.7, 1e-12);
    ALIGN_CHECK_NEAR(vec[2].vPos.dY, restructRect()[2].vPos.dY, 1e-12);  // 20261006 ZJH P2 也保持原值
    ALIGN_CHECK_NEAR(vec[1].vPos.dX, arrCorner[1].dX, 1e-9);
    // 20261006 ZJH 正常数据求得全部 4 个：报 0；不需要重构的方式也报 0
    vec = restructRect();
    REQUIRE(restructPoints(&vec, AlignLayout{4, false}, param, -1, &nUnresolved) == AlignStatus::Ok);
    CHECK(nUnresolved == 0);
    nUnresolved = -1;
    AlignSolveParam paramNo;  // 20261006 ZJH 4v4 方式 0：不重构
    REQUIRE(restructPoints(&vec, AlignLayout{4, false}, paramNo, -1, &nUnresolved) == AlignStatus::Ok);
    CHECK(nUnresolved == 0);
    // 20261006 ZJH 点数不足
    std::vector<CoordPos> vec3(3);
    CHECK(restructPoints(&vec3, AlignLayout{4, false}, param) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-09 4v4 位置虚拟（分离 N=8）：辅助点投影到已知边代替求交；模式非法回 InvalidArgument（BV FALSE → −9/−6）；不分离 N=4 不走虚拟") {
    AlignSolveParam param;                       // 20261006 ZJH 4v4 方式 1（辅助点最优化）
    param.e4v4 = Align4v4Mode::AuxPosOptimize;
    std::vector<CoordPos> vec = restructRect();  // 20261006 ZJH 一侧四点
    vec[0].arrAux[1] = vec[0].arrAux[1] + Vec2{0.5, 0.0};  // 20261006 ZJH 让左边不再垂直上边：投影与求交结果不同
    std::vector<CoordPos> vecVirt = vec;   // 20261006 ZJH 虚拟模式 0
    REQUIRE(restructPoints(&vecVirt, AlignLayout{8, true}, param, 0) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecVirt[0].vPos.dX, -19.500608987435044, 1e-9);  // 20261006 ZJH aux1(P0) 在上边的垂足
    ALIGN_CHECK_NEAR(vecVirt[0].vPos.dY, -9.982560881563968, 1e-9);
    ALIGN_CHECK_NEAR(vecVirt[2].vPos.dX, vec[2].vPos.dX, 1e-12);       // 20261006 ZJH 模式 0 只改 P0、P1
    std::vector<CoordPos> vecNormal = vec;  // 20261006 ZJH 同数据求交
    REQUIRE(restructPoints(&vecNormal, AlignLayout{8, true}, param) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecNormal[0].vPos.dX, -19.40142711466998, 1e-9);  // 20261006 ZJH L0 ∩ L3
    std::vector<CoordPos> vecVirt2 = vec;  // 20261006 ZJH 虚拟模式 2：P0、P2 ← aux0 投到左边
    REQUIRE(restructPoints(&vecVirt2, AlignLayout{8, true}, param, 2) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecVirt2[0].vPos.dY, -10.125118785808064, 1e-9);
    ALIGN_CHECK_NEAR(vecVirt2[2].vPos.dX, -20.755286263673845, 1e-9);
    std::vector<CoordPos> vecBad = vec;  // 20261006 ZJH 模式 4：BV default 返回 FALSE
    CHECK(restructPoints(&vecBad, AlignLayout{8, true}, param, 4) == AlignStatus::InvalidArgument);
    // 20261006 ZJH D-122：投影目标边退化（上边两个 aux0 重合）→ P0、P1 都投不上、保持原值，报 2
    std::vector<CoordPos> vecDegen = vec;  // 20261006 ZJH 输入输出
    vecDegen[1].arrAux[0] = vecDegen[0].arrAux[0];
    int nUnresolved = -1;  // 20261006 ZJH 保持原值的槽数
    REQUIRE(restructPoints(&vecDegen, AlignLayout{8, true}, param, 0, &nUnresolved) == AlignStatus::Ok);
    CHECK(nUnresolved == 2);
    CHECK(vecDegen[0].vPos.dX == vec[0].vPos.dX);
    std::vector<CoordPos> vecN4 = vec;   // 20261006 ZJH 不分离 N=4：BV 条件 m_iMarkNum==8 不成立，照常求交
    REQUIRE(restructPoints(&vecN4, AlignLayout{4, false}, param, 0) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecN4[0].vPos.dX, -19.40142711466998, 1e-9);
}

TEST_CASE("S-PIX-09 5v5 辅助点重构（分离 N=10，方式 2/4）：四个交点依次写槽 0..3、槽 4 保持；圆不在 4 时槽位语义错位（照抄）；圆位置越界不重构") {
    AlignSolveParam param;                            // 20261006 ZJH 5v5 方式 2
    param.e5v5 = Align5v5Mode::AuxPosOptimizeWeight;
    const std::vector<CoordPos> vecRect = restructRect();  // 20261006 ZJH 矩形四角的点
    const Vec2 arrCorner[4] = {{-20.0, -10.0},
                               {19.975633080763828, -8.604020131899961},
                               {-20.69798993405002, 9.987816540381914},
                               {19.277643146713807, 11.383796408481953}};  // 20261006 ZJH 真角点
    // 20261006 ZJH 圆在 4：槽 0..3 就是矩形四角、槽 4（圆）不动
    std::vector<CoordPos> vec5 = vecRect;
    vec5.push_back(mainPt(0.5, 1.5));
    param.nCirclePos = 4;
    REQUIRE(restructPoints(&vec5, AlignLayout{10, true}, param) == AlignStatus::Ok);
    for (std::size_t i = 0; i < 4u; ++i) {
        ALIGN_CHECK_NEAR(vec5[i].vPos.dX, arrCorner[i].dX, 1e-9);
    }
    CHECK(vec5[4].vPos.dX == 0.5);
    // 20261006 ZJH 圆在 2：矩形由槽 0,1,3,4 构成，交点依次写进槽 0..3——槽 2（原来的圆）被写成左下角、槽 4 保持原值（照抄）
    std::vector<CoordPos> vecK2 = {vecRect[0], vecRect[1], mainPt(0.5, 1.5), vecRect[2], vecRect[3]};
    param.nCirclePos = 2;
    REQUIRE(restructPoints(&vecK2, AlignLayout{10, true}, param) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecK2[2].vPos.dX, arrCorner[2].dX, 1e-9);  // 20261006 ZJH 槽 2 = 左下角
    ALIGN_CHECK_NEAR(vecK2[3].vPos.dX, arrCorner[3].dX, 1e-9);  // 20261006 ZJH 槽 3 = 右下角
    CHECK(vecK2[4].vPos.dX == vecRect[3].vPos.dX);              // 20261006 ZJH 槽 4 保持（右下相机的原主点）
    // 20261006 ZJH 圆位置越界：BV 五个标志都不置，什么都不做
    std::vector<CoordPos> vecBadK = vec5;
    param.nCirclePos = 9;
    vecBadK[0].vPos = Vec2{1.0, 1.0};
    int nUnresolved = -1;  // 20261006 ZJH 保持原值的槽数（不重构也报 0）
    REQUIRE(restructPoints(&vecBadK, AlignLayout{10, true}, param, -1, &nUnresolved) == AlignStatus::Ok);
    CHECK(vecBadK[0].vPos.dX == 1.0);
    CHECK(nUnresolved == 0);
    // 20261006 ZJH D-122：圆在 4、下边两个 aux0 重合 → 左下、右下两槽求不出、保持原值，报 2
    std::vector<CoordPos> vecDeg5 = vecRect;
    vecDeg5.push_back(mainPt(0.5, 1.5));
    vecDeg5[3].arrAux[0] = vecDeg5[2].arrAux[0];
    param.nCirclePos = 4;
    REQUIRE(restructPoints(&vecDeg5, AlignLayout{10, true}, param, -1, &nUnresolved) == AlignStatus::Ok);
    CHECK(nUnresolved == 2);
    CHECK(vecDeg5[2].vPos.dX == vecRect[2].vPos.dX);
    // 20261006 ZJH 不分离 5v5 不重构（BV 只在分离 N=10 判）
    CHECK_FALSE(isRestructRequired(AlignLayout{5, false}, param));
}

TEST_CASE("S-PIX-09 S-SOL-05 5v5 方式 2（分离 N=10、圆在 2）重构后接分支 C 端到端：槽 2 被写成左下角、权重点取的是它而不是圆——圆的 δ 整个丢掉（照抄）") {
    AlignSolveParam param;                            // 20261006 ZJH 5v5 方式 2（辅助点最优化 + 权重），圆在 2，权重 0.8
    param.e5v5 = Align5v5Mode::AuxPosOptimizeWeight;
    param.nCirclePos = 2;
    const std::vector<CoordPos> vecRect = restructRect();  // 20261006 ZJH 矩形四角（带 aux0 / aux1，主点偏离角点）
    // 20261006 ZJH 槽：0 左上、1 右上、2 圆、3 左下相机、4 右下相机
    std::vector<CoordPos> vecObj = {vecRect[0], vecRect[1], mainPt(0.5, 1.5), vecRect[2], vecRect[3]};
    std::vector<CoordPos> vecTar;  // 20261006 ZJH 目标 = 对象（主点与辅助点）绕原点转 0.35° 再平移 (0.15, −0.08)
    for (const CoordPos& pos : vecObj) {
        CoordPos t = pos;                                                    // 20261006 ZJH 拷一份
        t.vPos = rotateDeg(pos.vPos, 0.35) + Vec2{0.15, -0.08};              // 20261006 ZJH 主点（造输入）
        t.arrAux[0] = rotateDeg(pos.arrAux[0], 0.35) + Vec2{0.15, -0.08};    // 20261006 ZJH aux0
        t.arrAux[1] = rotateDeg(pos.arrAux[1], 0.35) + Vec2{0.15, -0.08};    // 20261006 ZJH aux1
        vecTar.push_back(t);                                                 // 20261006 ZJH 收集
    }
    vecTar[2].vPos = vecTar[2].vPos + Vec2{0.06, -0.04};  // 20261006 ZJH 目标圆多偏 δ（若槽位语义正确，平台 XY 应为 t + 0.8δ = (0.198, −0.112)）
    // 20261006 ZJH BV 管线：两侧先重构、再求解
    REQUIRE(restructPoints(&vecObj, AlignLayout{10, true}, param) == AlignStatus::Ok);
    REQUIRE(restructPoints(&vecTar, AlignLayout{10, true}, param) == AlignStatus::Ok);
    REQUIRE(vecObj.size() == 5u);
    ALIGN_CHECK_NEAR(vecObj[2].vPos.dX, -20.69798993405002, 1e-9);  // 20261006 ZJH 槽 2 = 左下角（bvlib 复算）
    ALIGN_CHECK_NEAR(vecObj[4].vPos.dX, 19.577643146713807, 1e-9);  // 20261006 ZJH 槽 4 = 右下相机的原主点（没被改）
    AlignSolveResult result;  // 20261006 ZJH 输出
    REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{10, true}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::OptimizeWeight5);
    // 20261006 ZJH 基础解取槽 0、1、3、4（左上、右上、右下角、右下原主点），权重点取槽 2（左下角）——都是刚体跟随，平台 XY 恰为 t
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.15, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.08, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.35, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.10025274485162043, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.16944145347866568, 1e-9);
}
