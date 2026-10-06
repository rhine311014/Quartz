// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位求解的规格用例（S-SOL-01、S-SOL-02、S-SOL-03，
// 及提前到 P1 的 S-PIX-09 2v2 辅助点重构），
// 以及 01 §1.3.3「贯穿的数值例子」端到端用例 TestAlignChain（求解 → 输出 → 整数化两套倍率）。
// 数值取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.7.9、§2.8.2、01-总览.md §1.3.3 与 10 章 §3.5–3.6；
// 2v2 方式 1–8 的期望值按 02 §2.7.1 表与 §2.5.4 重构规则独立复算（Python 分数 / 双精度），不来自被测代码
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR、出厂样例标定数据（全部对位用例共用一份）
#include "AlignAngle.h"
#include "AlignOutput.h"
#include "AlignSolve.h"
#include "BvNumeric.h"
#include <cmath>    // std::fabs
#include <cstddef>  // std::size_t
#include <cstdint>  // std::int32_t
#include <vector>   // std::vector

using namespace quartz::align;

namespace {

// 20261005 ZJH 只有主点的平台坐标点
CoordPos mainPoint(double dX, double dY) {
    CoordPos pos;              // 20261005 ZJH 辅助点缺省 0
    pos.vPos = Vec2{dX, dY};   // 20261005 ZJH 主点
    return pos;                // 20261005 ZJH 返回
}

// 20261005 ZJH 带两个辅助点（aux0、aux1）的平台坐标点
CoordPos auxPoint(double dX, double dY, double dA0x, double dA0y, double dA1x, double dA1y) {
    CoordPos pos = mainPoint(dX, dY);  // 20261005 ZJH 主点
    pos.arrAux[0] = Vec2{dA0x, dA0y};  // 20261005 ZJH aux0
    pos.arrAux[1] = Vec2{dA1x, dA1y};  // 20261005 ZJH aux1
    return pos;                        // 20261005 ZJH 返回
}

// 20261005 ZJH 02 §2.7.9 的对象两点（对象拍照轴位下），附一组辅助点供方式 3–6 用
std::vector<CoordPos> sampleObjects() {
    return {auxPoint(-20.0, 5.0, -22.0, 4.9, -20.05, 7.0), auxPoint(20.0, 5.5, 22.0, 5.6, 20.1, 8.0)};  // 20261005 ZJH O0、O1
}

// 20261005 ZJH 02 §2.7.9 的目标两点（已做目标轴修正），附一组辅助点
std::vector<CoordPos> sampleTargets() {
    return {auxPoint(-19.6, 4.2, -21.6, 4.05, -19.7, 6.2), auxPoint(20.3, 6.3, 22.3, 6.4, 20.35, 8.3)};  // 20261005 ZJH T0、T1
}

}  // namespace

TEST_CASE("S-SOL-01 求解分支与缺省：2v2=0、3v3=4v4=5v5=0、权重 0.8、圆位置 0、移动 XYD、垂直模式 2；只有与每侧位置数匹配的 NvsN 生效") {
    const AlignSolveParam param;  // 20261005 ZJH 缺省参数（ATP:3305-3330）
    CHECK(static_cast<int>(param.e2v2) == 0);
    CHECK(static_cast<int>(param.e3v3) == 0);
    CHECK(static_cast<int>(param.e4v4) == 0);
    CHECK(static_cast<int>(param.e5v5) == 0);
    CHECK(param.dWeight == 0.8);
    CHECK(param.nCirclePos == 0);
    CHECK(param.eMove == AlignMoveType::XYD);
    CHECK(static_cast<int>(param.eVertical) == 2);
    // 20261005 ZJH 枚举整数值与 BV 一一对应（2v2 九种、3v3 四种、4v4 十三种、5v5 六种）
    CHECK(static_cast<int>(Align2v2Mode::AuxPosVerticalCenter) == 8);
    CHECK(static_cast<int>(Align3v3Mode::MainPos123C3) == 3);
    CHECK(static_cast<int>(Align4v4Mode::Custom) == 12);
    CHECK(static_cast<int>(Align5v5Mode::Custom) == 5);
    // 20261005 ZJH 每侧点数：分离 2/4/6/8/10 → 1..5；不分离 1..5；其余 0
    CHECK(alignPairCount(AlignLayout{2, true}) == 1);
    CHECK(alignPairCount(AlignLayout{4, true}) == 2);
    CHECK(alignPairCount(AlignLayout{10, true}) == 5);
    CHECK(alignPairCount(AlignLayout{3, true}) == 0);
    CHECK(alignPairCount(AlignLayout{1, false}) == 1);
    CHECK(alignPairCount(AlignLayout{2, false}) == 2);
    CHECK(alignPairCount(AlignLayout{6, false}) == 0);
    CHECK(alignPairCount(AlignLayout{0, false}) == 0);
    // 20261005 ZJH 分支表（02 §2.7.2）：1v1 / 2v2 全部几何；3v3=0 最优化；4v4 8/9、10/11；5v5 1/2、3/4
    AlignSolveParam p = param;  // 20261005 ZJH 可改的副本
    CHECK(selectSolveBranch(AlignLayout{1, false}, p) == SolveBranch::Geometry);
    for (int nMode = 0; nMode <= 8; ++nMode) {
        p.e2v2 = static_cast<Align2v2Mode>(nMode);
        CHECK(selectSolveBranch(AlignLayout{4, true}, p) == SolveBranch::Geometry);
    }
    CHECK(selectSolveBranch(AlignLayout{3, false}, p) == SolveBranch::Optimize);
    p.e3v3 = Align3v3Mode::MainPos123C2;
    CHECK(selectSolveBranch(AlignLayout{6, true}, p) == SolveBranch::Geometry);
    p.e4v4 = Align4v4Mode::AuxPosOptimize;
    CHECK(selectSolveBranch(AlignLayout{4, false}, p) == SolveBranch::Optimize);
    p.e4v4 = Align4v4Mode::AuxPosOptimizeWeight;
    CHECK(selectSolveBranch(AlignLayout{8, true}, p) == SolveBranch::OptimizeWeight4);
    p.e4v4 = Align4v4Mode::MainPosGeometryWeight;
    CHECK(selectSolveBranch(AlignLayout{4, false}, p) == SolveBranch::GeometryWeight);
    p.e4v4 = Align4v4Mode::Custom;
    CHECK(selectSolveBranch(AlignLayout{4, false}, p) == SolveBranch::Geometry);
    p.e5v5 = Align5v5Mode::AuxPosOptimizeWeight;
    CHECK(selectSolveBranch(AlignLayout{5, false}, p) == SolveBranch::OptimizeWeight5);
    p.e5v5 = Align5v5Mode::AuxPosGeometryWeight;
    CHECK(selectSolveBranch(AlignLayout{10, true}, p) == SolveBranch::GeometryWeight);
    p.e5v5 = Align5v5Mode::Custom;
    CHECK(selectSolveBranch(AlignLayout{5, false}, p) == SolveBranch::Geometry);
    CHECK(selectSolveBranch(AlignLayout{7, false}, p) == SolveBranch::Invalid);
}

TEST_CASE("S-SOL-01 开放表回退（07-R-28）：被关闭的方式改选第一个开放项；不在表内或全关保持原值") {
    std::vector<bool> vecOpen(9, true);  // 20261005 ZJH 2v2 九项缺省全开
    CHECK(resolveOpenAlignMode(4, vecOpen) == 4);
    vecOpen[0] = false;                  // 20261005 ZJH 关掉方式 0 与 4
    vecOpen[4] = false;
    CHECK(resolveOpenAlignMode(4, vecOpen) == 1);  // 20261005 ZJH 第一个开放项是 1
    CHECK(resolveOpenAlignMode(0, vecOpen) == 1);
    CHECK(resolveOpenAlignMode(3, vecOpen) == 3);  // 20261005 ZJH 开放的不动
    CHECK(resolveOpenAlignMode(12, vecOpen) == 12);  // 20261005 ZJH 不在表内
    CHECK(resolveOpenAlignMode(-1, vecOpen) == -1);
    const std::vector<bool> vecAllClosed(4, false);  // 20261005 ZJH 全关
    CHECK(resolveOpenAlignMode(2, vecAllClosed) == 2);
}

TEST_CASE("S-SOL-01 范围与校验：非 XYD 平台返回 NotSupported（P6）；3v3 起 P2-1 已实现；点数不足、形态无效、方式越界拒绝") {
    AlignSolveResult result;      // 20261005 ZJH 输出
    const AlignSolveParam param;  // 20261005 ZJH 缺省
    const std::vector<CoordPos> vec3 = {mainPoint(0, 0), mainPoint(1, 0), mainPoint(0, 1)};  // 20261005 ZJH 三点
    // 20261006 ZJH 3v3 方式 0 = 最优化（P2-1 起支持）：对象与目标相同 → 偏差全 0
    REQUIRE(solveAlign(vec3, vec3, AlignLayout{3, false}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::Optimize);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.0, 1e-12);
    AlignSolveParam p3 = param;
    p3.e3v3 = Align3v3Mode::MainPos123C1;  // 20261006 ZJH 3v3 几何（位姿是弧度平均）
    REQUIRE(solveAlign(vec3, vec3, AlignLayout{3, false}, p3, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::Geometry);
    p3.e3v3 = static_cast<Align3v3Mode>(4);  // 20261006 ZJH 3v3 方式越界：分支表落几何、位姿 default 返回 FALSE
    CHECK(solveAlign(vec3, vec3, AlignLayout{3, false}, p3, PlatformType::XYD, false, &result) == AlignStatus::InvalidArgument);
    // 20261005 ZJH 非 XYD 平台
    CHECK(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, param, PlatformType::XY, false, &result) ==
          AlignStatus::NotSupported);
    // 20261005 ZJH 点数不足（2v2 只给 1 个点）
    const std::vector<CoordPos> vec1 = {mainPoint(0, 0)};
    CHECK(solveAlign(vec1, sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, &result) ==
          AlignStatus::InvalidArgument);
    // 20261005 ZJH 形态无效
    CHECK(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{3, true}, param, PlatformType::XYD, false, &result) ==
          AlignStatus::InvalidArgument);
    // 20261005 ZJH 2v2 方式越界（导入值 9）
    AlignSolveParam pBad = param;
    pBad.e2v2 = static_cast<Align2v2Mode>(9);
    CHECK(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, pBad, PlatformType::XYD, false, &result) ==
          AlignStatus::InvalidArgument);
    CHECK(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, nullptr) ==
          AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-02 几何法（02 §2.7.9）：产品 (0.35, 0, 2.296628°)、平台 (0.560383, 0.004217, 2.296628°)，满足 R(θ)O + XY = T") {
    AlignSolveResult result;      // 20261005 ZJH 输出
    const AlignSolveParam param;  // 20261005 ZJH 缺省：2v2 方式 0、移动 XYD、垂直模式 2
    REQUIRE(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    // 20261005 ZJH 位姿：O=(0,5.25)、θ_O=0.716160°；T=(0.35,5.25)、θ_T=3.012788°
    ALIGN_CHECK_NEAR(result.poseObject.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(result.poseObject.dY, 5.25, 1e-12);
    ALIGN_CHECK_NEAR(result.poseObject.dDeg, 0.716160, 1e-6);
    ALIGN_CHECK_NEAR(result.poseTarget.dX, 0.35, 1e-12);
    ALIGN_CHECK_NEAR(result.poseTarget.dDeg, 3.012788, 1e-6);
    // 20261005 ZJH 产品偏差
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.35, 1e-12);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(result.poseProduct.dDeg, 2.296628, 1e-6);
    // 20261005 ZJH 平台偏差
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.560383, 1e-6);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 0.004217, 1e-6);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 2.296628, 1e-6);
    // 20261005 ZJH 运动学关系：R(θ)·O + XY = T（绕旋转中心转 2.3° 把产品中心带偏 (−0.2104, −0.0042)，要补回）
    const Vec2 vMoved = rotateDeg(Vec2{result.poseObject.dX, result.poseObject.dY}, result.posePlatform.dDeg) +
                        Vec2{result.posePlatform.dX, result.posePlatform.dY};
    ALIGN_CHECK_NEAR(vMoved.dX, result.poseTarget.dX, 1e-12);
    ALIGN_CHECK_NEAR(vMoved.dY, result.poseTarget.dY, 1e-12);
    // 20261005 ZJH 对位后理论点：对象经 R(θ)O + XY 落到目标主点附近；目标（XYD）不动；对象角度 = 原角 + θ（X-02【修】）
    const std::vector<CoordPos> vecAligned = alignedObjectPoints(sampleObjects(), result.posePlatform, PlatformType::XYD);
    REQUIRE(vecAligned.size() == 2u);
    const Vec2 vExpect0 = rotateDeg(Vec2{-20.0, 5.0}, result.posePlatform.dDeg) + Vec2{result.posePlatform.dX, result.posePlatform.dY};
    ALIGN_CHECK_NEAR(vecAligned[0].vPos.dX, vExpect0.dX, 1e-12);
    ALIGN_CHECK_NEAR(vecAligned[0].vPos.dY, vExpect0.dY, 1e-12);
    ALIGN_CHECK_NEAR(vecAligned[0].dAngle, result.posePlatform.dDeg, 1e-12);
    const std::vector<CoordPos> vecTarAligned = alignedTargetPoints(sampleTargets(), result.posePlatform, PlatformType::XYD);
    REQUIRE(vecTarAligned.size() == 2u);
    CHECK(vecTarAligned[1].vPos.dX == 20.3);
}

TEST_CASE("S-SOL-02 2v2 全部九种方式（02 §2.7.1 表）：先 restructPoints（只有 7/8 改主点）再求解，方式 7/8 = 重构后按方式 0 取中点与连线角") {
    // 20261005 ZJH 期望值：{对象 x, y, θ, 目标 x, y, θ, 平台 X, Y, θ}，按表的定义用 Python 双精度独立复算；
    // 方式 7/8 两行是 02 §2.5.4 重构（辅助点 aux0 在公共边、aux1 在侧边）之后的值，不再等于方式 0
    struct Expect {
        double dOx, dOy, dOdeg, dTx, dTy, dTdeg, dPx, dPy, dPdeg;  // 20261005 ZJH 见上
    };
    const Expect arrExpect[9] = {
        {0.0, 5.25, 0.7161599454704085, 0.35, 5.25, 3.012787504183339, 0.5603831433034816, 0.004217033367302392, 2.2966275587129417},
        {-20.0, 5.0, 0.7161599454704085, -19.6, 4.2, 3.012787504183339, 0.5843000093659718, 0.005475815791648131, 2.2966275587129417},
        {20.0, 5.5, 0.7161599454704085, 20.3, 6.3, 3.012787504183339, 0.53646627724099, 0.002958250942956653, 2.2966275587129417},
        {-20.0, 5.0, 128.36748538486154, -19.6, 4.2, 135.7440592028887, 0.8764254234250792, 1.8091838466935544, 7.376573818027168},
        {20.0, 5.5, 47.121096396661464, 20.3, 6.3, 48.53229458389086, 0.4415176944960635, 0.3091168829639903, 1.4111981872293882},
        {2.0500000000000114, 30.80000000000002, 47.121096396661464, -0.17279718039088365, 28.296571611662927, 48.53229458389086,
         -1.4636464171798018, -2.544573118192396, 1.4111981872293882},
        {2.0500000000000114, 30.80000000000002, 128.36748538486154, -0.17279718039088365, 28.296571611662927, 135.7440592028887,
         1.7485850709946895, -2.5117193218514124, 7.376573818027168},
        {0.0022164385747295593, 5.25003526152278, 0.9114468746865092, 0.3509822098432995, 5.225052578431248, 3.064161552983296,
         0.5459750393044503, -0.021360763680795536, 2.1527146782967748},
        {0.06078007115967549, 5.250966955677541, 0.911446874686509, 0.4331614695773988, 5.229451695979655, 3.064161552983296,
         0.5696669946679358, -0.020092515500746977, 2.1527146782967748},
    };
    for (int nMode = 0; nMode <= 8; ++nMode) {
        INFO("2v2 mode=", nMode);
        AlignSolveParam param;                            // 20261005 ZJH 缺省
        param.e2v2 = static_cast<Align2v2Mode>(nMode);    // 20261005 ZJH 本轮方式
        AlignSolveResult result;                          // 20261005 ZJH 输出
        std::vector<CoordPos> vecObj = sampleObjects();   // 20261005 ZJH 对象点（重构会改写主点）
        std::vector<CoordPos> vecTar = sampleTargets();   // 20261005 ZJH 目标点
        // 20261005 ZJH BV 管线：对象在补偿前、目标在轴修正后重构；不需要重构的方式原样返回 Ok
        REQUIRE(restructPoints(&vecObj, AlignLayout{4, true}, param) == AlignStatus::Ok);
        REQUIRE(restructPoints(&vecTar, AlignLayout{4, true}, param) == AlignStatus::Ok);
        REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{4, true}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
        const Expect& e = arrExpect[nMode];  // 20261005 ZJH 本轮期望
        ALIGN_CHECK_NEAR(result.poseObject.dX, e.dOx, 1e-9);
        ALIGN_CHECK_NEAR(result.poseObject.dY, e.dOy, 1e-9);
        ALIGN_CHECK_NEAR(result.poseObject.dDeg, e.dOdeg, 1e-9);
        ALIGN_CHECK_NEAR(result.poseTarget.dX, e.dTx, 1e-9);
        ALIGN_CHECK_NEAR(result.poseTarget.dY, e.dTy, 1e-9);
        ALIGN_CHECK_NEAR(result.poseTarget.dDeg, e.dTdeg, 1e-9);
        ALIGN_CHECK_NEAR(result.posePlatform.dX, e.dPx, 1e-9);
        ALIGN_CHECK_NEAR(result.posePlatform.dY, e.dPy, 1e-9);
        ALIGN_CHECK_NEAR(result.posePlatform.dDeg, e.dPdeg, 1e-9);
        // 20261005 ZJH 产品偏差 = T − O，角 = SN(θ_T − θ_O)
        ALIGN_CHECK_NEAR(result.poseProduct.dX, e.dTx - e.dOx, 1e-9);
        ALIGN_CHECK_NEAR(result.poseProduct.dY, e.dTy - e.dOy, 1e-9);
        ALIGN_CHECK_NEAR(result.poseProduct.dDeg, e.dPdeg, 1e-9);
    }
}

TEST_CASE("S-PIX-09 2v2 辅助点重构（方式 7/8，提前到 P1）：公共边 L0 ∩ 侧边线改写主点；方式 8 侧边线垂直 L0；公共边竖直时 aux0/aux1 互换") {
    // 20261005 ZJH 样例 A（公共边水平：∠(P0→P1) = atan2(30, 40) = 36.87° < 45°）。L0 过 aux0：(−8,−6)、(8,6)，方向 (4,3)
    const std::vector<CoordPos> vecA = {auxPoint(-20.0, -14.0, -8.0, -6.0, -19.0, -8.0), auxPoint(20.0, 16.0, 8.0, 6.0, 13.0, 16.0)};
    AlignSolveParam param;  // 20261005 ZJH 2v2 方式按小节切换
    // 20261005 ZJH 方式 8：aux1 在 L0 上的垂足分别是 (−16,−12)、(16,12)，侧边线 ⊥ L0，交点就是垂足
    param.e2v2 = Align2v2Mode::AuxPosVerticalCenter;
    std::vector<CoordPos> vec8 = vecA;  // 20261005 ZJH 输入输出
    REQUIRE(restructPoints(&vec8, AlignLayout{2, false}, param) == AlignStatus::Ok);
    REQUIRE(vec8.size() == 2u);
    ALIGN_CHECK_NEAR(vec8[0].vPos.dX, -16.0, 1e-12);
    ALIGN_CHECK_NEAR(vec8[0].vPos.dY, -12.0, 1e-12);
    ALIGN_CHECK_NEAR(vec8[1].vPos.dX, 16.0, 1e-12);
    ALIGN_CHECK_NEAR(vec8[1].vPos.dY, 12.0, 1e-12);
    // 20261005 ZJH 只改主点位置：辅助点与角度不动
    CHECK(vec8[0].arrAux[1].dX == -19.0);
    CHECK(vec8[1].arrAux[0].dY == 6.0);
    // 20261005 ZJH 方式 7：侧边线过 aux1 与原主点 → P0' = (−424/21, −106/7)、P1' = (64/3, 16)
    param.e2v2 = Align2v2Mode::AuxPosCenter;
    std::vector<CoordPos> vec7 = vecA;  // 20261005 ZJH 输入输出
    REQUIRE(restructPoints(&vec7, AlignLayout{2, false}, param) == AlignStatus::Ok);
    REQUIRE(vec7.size() == 2u);
    ALIGN_CHECK_NEAR(vec7[0].vPos.dX, -424.0 / 21.0, 1e-12);
    ALIGN_CHECK_NEAR(vec7[0].vPos.dY, -106.0 / 7.0, 1e-12);
    ALIGN_CHECK_NEAR(vec7[1].vPos.dX, 64.0 / 3.0, 1e-12);
    ALIGN_CHECK_NEAR(vec7[1].vPos.dY, 16.0, 1e-12);
    // 20261005 ZJH 样例 B（公共边竖直：∠(P0→P1) ≈ 92.9°，SN90 后 |θ| ≥ 45°）：公共边改用 aux1 (0,−10)、(0,10)，即 x = 0；侧边用 aux0
    const std::vector<CoordPos> vecB = {auxPoint(1.0, -20.0, 4.0, -21.0, 0.0, -10.0), auxPoint(-1.0, 20.0, 5.0, 22.0, 0.0, 10.0)};
    param.e2v2 = Align2v2Mode::AuxPosVerticalCenter;
    std::vector<CoordPos> vecB8 = vecB;  // 20261005 ZJH 方式 8
    REQUIRE(restructPoints(&vecB8, AlignLayout{4, true}, param) == AlignStatus::Ok);  // 20261005 ZJH 分离 N=4 同为 2v2
    REQUIRE(vecB8.size() == 2u);
    ALIGN_CHECK_NEAR(vecB8[0].vPos.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(vecB8[0].vPos.dY, -21.0, 1e-12);
    ALIGN_CHECK_NEAR(vecB8[1].vPos.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(vecB8[1].vPos.dY, 22.0, 1e-12);
    param.e2v2 = Align2v2Mode::AuxPosCenter;
    std::vector<CoordPos> vecB7 = vecB;  // 20261005 ZJH 方式 7：P0' = (0, −59/3)、P1' = (0, 61/3)
    REQUIRE(restructPoints(&vecB7, AlignLayout{4, true}, param) == AlignStatus::Ok);
    REQUIRE(vecB7.size() == 2u);
    ALIGN_CHECK_NEAR(vecB7[0].vPos.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(vecB7[0].vPos.dY, -59.0 / 3.0, 1e-12);
    ALIGN_CHECK_NEAR(vecB7[1].vPos.dY, 61.0 / 3.0, 1e-12);
    // 20261005 ZJH 求交失败保持原值、不报错（BV 2v2 重构恒 TRUE）：方式 8 下 P0 的侧边点落在 L0 上 → 侧边线退化，P0 不动、P1 照改
    std::vector<CoordPos> vecDegen = vecA;  // 20261005 ZJH 输入输出
    REQUIRE(vecDegen.size() == 2u);
    vecDegen[0].arrAux[1] = Vec2{-4.0, -3.0};  // 20261005 ZJH 恰在 L0（过原点、方向 (4,3)）上
    param.e2v2 = Align2v2Mode::AuxPosVerticalCenter;
    int nUnresolved = -1;  // 20261006 ZJH D-122：保持原值的点数（可识别）
    REQUIRE(restructPoints(&vecDegen, AlignLayout{2, false}, param, -1, &nUnresolved) == AlignStatus::Ok);
    CHECK(nUnresolved == 1);  // 20261006 ZJH 只有 P0 求不出
    REQUIRE(vecDegen.size() == 2u);
    CHECK(vecDegen[0].vPos.dX == -20.0);
    CHECK(vecDegen[0].vPos.dY == -14.0);
    ALIGN_CHECK_NEAR(vecDegen[1].vPos.dX, 16.0, 1e-12);
    // 20261005 ZJH 方式 7 下侧边线与 L0 平行：同样保持原值
    std::vector<CoordPos> vecParallel = vecA;  // 20261005 ZJH 输入输出
    REQUIRE(vecParallel.size() == 2u);
    vecParallel[0].arrAux[1] = Vec2{-24.0, -17.0};  // 20261005 ZJH aux1 → P0 方向 (4,3)，与 L0 平行
    param.e2v2 = Align2v2Mode::AuxPosCenter;
    REQUIRE(restructPoints(&vecParallel, AlignLayout{2, false}, param) == AlignStatus::Ok);
    REQUIRE(vecParallel.size() == 2u);
    CHECK(vecParallel[0].vPos.dX == -20.0);
    CHECK(vecParallel[0].vPos.dY == -14.0);
    // 20261005 ZJH 方式 0–6 不重构：原样返回 Ok
    for (int nMode = 0; nMode <= 6; ++nMode) {
        INFO("2v2 mode=", nMode);
        param.e2v2 = static_cast<Align2v2Mode>(nMode);  // 20261005 ZJH 本轮方式
        CHECK_FALSE(isRestructRequired(AlignLayout{2, false}, param));
        std::vector<CoordPos> vecSame = vecA;  // 20261005 ZJH 输入输出
        REQUIRE(restructPoints(&vecSame, AlignLayout{2, false}, param) == AlignStatus::Ok);
        REQUIRE(vecSame.size() == 2u);
        CHECK(vecSame[0].vPos.dX == -20.0);
        CHECK(vecSame[1].vPos.dY == 16.0);
    }
    // 20261005 ZJH 端到端（XYD 几何法）：对象 = 样例 A，目标的主点本就在角点上（重构后不变），目标 = 对象角点平移 (1, 2)。
    // 先重构：平台偏差 (1, 2, 0°)；漏了重构（按原主点中点 (0,1)）会得到 (1, 1, 0°)——这就是 F1/R2 要防的静默错位
    const std::vector<CoordPos> vecTarA = {auxPoint(-15.0, -10.0, -7.0, -4.0, -18.0, -6.0), auxPoint(17.0, 14.0, 9.0, 8.0, 14.0, 18.0)};
    param.e2v2 = Align2v2Mode::AuxPosVerticalCenter;
    std::vector<CoordPos> vecObjR = vecA;     // 20261005 ZJH 对象（重构）
    std::vector<CoordPos> vecTarR = vecTarA;  // 20261005 ZJH 目标（重构）
    REQUIRE(restructPoints(&vecObjR, AlignLayout{2, false}, param) == AlignStatus::Ok);
    REQUIRE(restructPoints(&vecTarR, AlignLayout{2, false}, param) == AlignStatus::Ok);
    REQUIRE(vecTarR.size() == 2u);
    ALIGN_CHECK_NEAR(vecTarR[0].vPos.dX, -15.0, 1e-12);  // 20261005 ZJH 目标主点已在角点上，重构不变
    ALIGN_CHECK_NEAR(vecTarR[1].vPos.dY, 14.0, 1e-12);
    AlignSolveResult result;  // 20261005 ZJH 重构后的解
    REQUIRE(solveAlign(vecObjR, vecTarR, AlignLayout{2, false}, param, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.poseObject.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(result.poseObject.dY, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 1.0, 1e-12);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 2.0, 1e-12);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.0, 1e-12);
    AlignSolveResult resultRaw;  // 20261005 ZJH 漏掉重构的错误结果（对照）
    REQUIRE(solveAlign(vecA, vecTarA, AlignLayout{2, false}, param, PlatformType::XYD, false, &resultRaw) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(resultRaw.posePlatform.dY, 1.0, 1e-12);
    // 20261005 ZJH 触发条件表（IsObjectReConstruct / IsTargetReConstruct）：2v2 方式 7/8；4v4 方式 1/3/9/11；分离 N=10 的 5v5 方式 2/4
    AlignSolveParam paramTab;  // 20261005 ZJH 缺省全 0
    paramTab.e2v2 = Align2v2Mode::AuxPosCenter;
    CHECK(isRestructRequired(AlignLayout{2, false}, paramTab));
    CHECK(isRestructRequired(AlignLayout{4, true}, paramTab));
    CHECK_FALSE(isRestructRequired(AlignLayout{1, false}, paramTab));  // 20261005 ZJH 1v1 不看 2v2 方式
    CHECK_FALSE(isRestructRequired(AlignLayout{7, true}, paramTab));   // 20261005 ZJH 形态无效
    for (int nMode = 0; nMode <= 12; ++nMode) {
        INFO("4v4 mode=", nMode);
        paramTab.e4v4 = static_cast<Align4v4Mode>(nMode);  // 20261005 ZJH 本轮方式
        const bool bExpect = (nMode == 1 || nMode == 3 || nMode == 9 || nMode == 11);  // 20261005 ZJH 辅助点类
        CHECK(isRestructRequired(AlignLayout{4, false}, paramTab) == bExpect);
        CHECK(isRestructRequired(AlignLayout{8, true}, paramTab) == bExpect);
    }
    for (int nMode = 0; nMode <= 5; ++nMode) {
        INFO("5v5 mode=", nMode);
        paramTab.e5v5 = static_cast<Align5v5Mode>(nMode);  // 20261005 ZJH 本轮方式
        CHECK(isRestructRequired(AlignLayout{10, true}, paramTab) == (nMode == 2 || nMode == 4));
        CHECK_FALSE(isRestructRequired(AlignLayout{5, false}, paramTab));  // 20261005 ZJH 不分离 5v5 BV 不判
    }
    // 20261006 ZJH 4v4 / 5v5 的重构 P2-1 已实现（几何用例见 TestAlignSolveMulti）：辅助点全 0 时四条边都退化、主点保持原值；参数非法
    paramTab.e4v4 = Align4v4Mode::AuxPosOptimize;
    std::vector<CoordPos> vec4(4);  // 20261005 ZJH 4 个点
    vec4[3].vPos = Vec2{7.0, 8.0};  // 20261006 ZJH 主点做个记号
    CHECK(restructPoints(&vec4, AlignLayout{4, false}, paramTab) == AlignStatus::Ok);
    CHECK(vec4[3].vPos.dX == 7.0);  // 20261006 ZJH 求交失败保持原值
    CHECK(restructPoints(nullptr, AlignLayout{2, false}, param) == AlignStatus::InvalidArgument);
    std::vector<CoordPos> vecOne = {auxPoint(0.0, 0.0, 1.0, 0.0, 0.0, 1.0)};  // 20261005 ZJH 只有 1 个点
    CHECK(restructPoints(&vecOne, AlignLayout{2, false}, param) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-SOL-02 1v1：位姿取 P0、角恒 0，平台偏差 = T − O、角 0") {
    const std::vector<CoordPos> vecObj = {mainPoint(1.0, 2.0)};   // 20261005 ZJH 对象 P0
    const std::vector<CoordPos> vecTar = {mainPoint(1.5, 1.0)};   // 20261005 ZJH 目标 T0
    AlignSolveResult result;                                      // 20261005 ZJH 输出
    REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{2, true}, AlignSolveParam{}, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.poseObject.dDeg == 0.0);
    CHECK(result.posePlatform.dDeg == 0.0);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.5, 1e-12);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -1.0, 1e-12);
    // 20261005 ZJH 不分离 N=1 同为 1v1
    REQUIRE(solveAlign(vecObj, vecTar, AlignLayout{1, false}, AlignSolveParam{}, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.5, 1e-12);
}

TEST_CASE("S-SOL-02 方式 5/6 辅助线平行：BV 用未初始化角（UB），本库返回 Singular（【修】）") {
    // 20261005 ZJH 两条辅助边都水平 → 平行
    const std::vector<CoordPos> vecObj = {auxPoint(-20, 5, -22, 5, -18, 5), auxPoint(20, 5, 18, 6, 22, 6)};
    AlignSolveParam param;                     // 20261005 ZJH 方式 5
    param.e2v2 = Align2v2Mode::AuxL12L1;
    AlignSolveResult result;                   // 20261005 ZJH 输出
    CHECK(solveAlign(vecObj, sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, &result) ==
          AlignStatus::Singular);
    Vec2 vCross;  // 20261005 ZJH 交点
    CHECK_FALSE(intersectLines(Vec2{0, 0}, Vec2{1, 0}, Vec2{0, 1}, Vec2{2, 1}, &vCross));  // 20261005 ZJH 平行
    CHECK_FALSE(intersectLines(Vec2{0, 0}, Vec2{0, 0}, Vec2{0, 1}, Vec2{2, 3}, &vCross));  // 20261005 ZJH 退化
    REQUIRE(intersectLines(Vec2{0, 0}, Vec2{1, 1}, Vec2{0, 2}, Vec2{2, 0}, &vCross));
    ALIGN_CHECK_NEAR(vCross.dX, 1.0, 1e-12);
    ALIGN_CHECK_NEAR(vCross.dY, 1.0, 1e-12);
}

TEST_CASE("S-SOL-02 移动类型 XY（K-06）：产品偏差角也清零，平台 θ=0、XY = T − O") {
    AlignSolveParam param;               // 20261005 ZJH 移动类型 XY
    param.eMove = AlignMoveType::XY;
    AlignSolveResult result;             // 20261005 ZJH 输出
    REQUIRE(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    CHECK(result.poseProduct.dDeg == 0.0);   // 20261005 ZJH 产品偏差角被清零（影响精度判定）
    CHECK(result.posePlatform.dDeg == 0.0);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.35, 1e-12);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 0.0, 1e-12);
    // 20261005 ZJH 其它移动类型（XD/YD/X/Y/D）求解里不处理，与 XYD 同
    param.eMove = AlignMoveType::XD;
    REQUIRE(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 2.296628, 1e-6);
}

TEST_CASE("S-SOL-02 几何法平台类型表（纯查表，P6 平台由此函数给出）：XYPD 转目标、XY 类只平移，出口角规范到 [−180,180)") {
    const Pose poseObj{0.0, 5.25, 0.716160};   // 20261005 ZJH 对象位姿
    const Pose poseTar{0.35, 5.25, 3.012788};  // 20261005 ZJH 目标位姿
    const AlignSolveParam param;               // 20261005 ZJH 缺省
    Pose poseProduct;                          // 20261005 ZJH 产品偏差
    Pose posePlatform;                         // 20261005 ZJH 平台偏差
    // 20261005 ZJH XYPD 非内部基准：θ = −Δθp，XY = R(θ)T − O
    REQUIRE(solveGeometry(poseObj, poseTar, param, PlatformType::XYPD, false, &poseProduct, &posePlatform) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(posePlatform.dDeg, -2.296628, 1e-12);
    const Vec2 vRotT = rotateDeg(Vec2{0.35, 5.25}, -2.296628);
    ALIGN_CHECK_NEAR(posePlatform.dX, vRotT.dX - 0.0, 1e-12);
    ALIGN_CHECK_NEAR(posePlatform.dY, vRotT.dY - 5.25, 1e-12);
    // 20261005 ZJH XYPD 内部基准：全清零、XY = T − O
    REQUIRE(solveGeometry(poseObj, poseTar, param, PlatformType::XYPD, true, &poseProduct, &posePlatform) == AlignStatus::Ok);
    CHECK(poseProduct.dDeg == 0.0);
    CHECK(posePlatform.dDeg == 0.0);
    ALIGN_CHECK_NEAR(posePlatform.dX, 0.35, 1e-12);
    // 20261005 ZJH XY 平台：θ 照填 Δθp，XY = T − O
    REQUIRE(solveGeometry(poseObj, poseTar, param, PlatformType::XY, false, &poseProduct, &posePlatform) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(posePlatform.dDeg, 2.296628, 1e-12);
    ALIGN_CHECK_NEAR(posePlatform.dX, 0.35, 1e-12);
    ALIGN_CHECK_NEAR(posePlatform.dY, 0.0, 1e-12);
    // 20261005 ZJH 角度跨 ±180：θ_T=170、θ_O=−170 → Δθp = SN(340) = −20
    REQUIRE(solveGeometry(Pose{0, 0, -170.0}, Pose{0, 0, 170.0}, param, PlatformType::XYD, false, &poseProduct, &posePlatform) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseProduct.dDeg, -20.0, 1e-12);
    // 20261005 ZJH XYPD：Δθp = −180 → θ = +180 → 出口 SN → −180
    REQUIRE(solveGeometry(Pose{0, 0, 0.0}, Pose{0, 0, -180.0}, param, PlatformType::XYPD, false, &poseProduct, &posePlatform) ==
            AlignStatus::Ok);
    CHECK(posePlatform.dDeg == -180.0);
}

TEST_CASE("S-SOL-03 垂直模式：目标角 10° → 模式 0 得 −80°、1 得 100°、2 得 10°；−100° 模式 0 → 170°；90° 模式 1 → −180°") {
    ALIGN_CHECK_NEAR(applyVerticalMode(10.0, VerticalMode::Minus90), -80.0, 1e-12);
    ALIGN_CHECK_NEAR(applyVerticalMode(10.0, VerticalMode::Plus90), 100.0, 1e-12);
    CHECK(applyVerticalMode(10.0, VerticalMode::None) == 10.0);
    ALIGN_CHECK_NEAR(applyVerticalMode(-100.0, VerticalMode::Minus90), 170.0, 1e-12);
    CHECK(applyVerticalMode(90.0, VerticalMode::Plus90) == -180.0);
    CHECK(applyVerticalMode(400.0, static_cast<VerticalMode>(7)) == 400.0);  // 20261005 ZJH 其它值原样、不规范化
    // 20261005 ZJH 几何法确实用了垂直模式：模式 0 时 Δθp = SN(θ_T − 90 − θ_O)；开关 m_bAlignAngleVertical 不参与（被注释）
    AlignSolveParam param;                     // 20261005 ZJH 模式 0、开关保持缺省关
    param.eVertical = VerticalMode::Minus90;
    Pose poseProduct;                          // 20261005 ZJH 产品偏差
    Pose posePlatform;                         // 20261005 ZJH 平台偏差
    REQUIRE(solveGeometry(Pose{0, 0, 0.0}, Pose{0, 0, 10.0}, param, PlatformType::XYD, false, &poseProduct, &posePlatform) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseProduct.dDeg, -80.0, 1e-12);
    // 20261005 ZJH 求解结果里记的目标位姿是修正前的（BV m_TargetBasePos）
    AlignSolveResult result;
    REQUIRE(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, param, PlatformType::XYD, false, &result) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.poseTarget.dDeg, 3.012788, 1e-6);
    ALIGN_CHECK_NEAR(result.poseProduct.dDeg, 3.012787504183339 - 90.0 - 0.7161599454704085, 1e-9);
    // 20261005 ZJH 最优化路径不应用垂直模式（P2-1 起有最优化，用例 S-SOL-03 最优化不用垂直模式 在 TestAlignSolveMulti）
    CHECK(selectSolveBranch(AlignLayout{3, false}, param) == SolveBranch::Optimize);
}

TEST_CASE("S-OUT-03 TestAlignChain：01 §1.3.3 贯穿例四步——求解 → 输出 → 整数化（10⁴/10⁴/10⁵ 与 10³/10³/10³）") {
    // 20261005 ZJH 第 1 步：求解（02 §2.7.9）
    AlignSolveResult result;  // 20261005 ZJH 求解结果
    REQUIRE(solveAlign(sampleObjects(), sampleTargets(), AlignLayout{2, false}, AlignSolveParam{}, PlatformType::XYD, false,
                       &result) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.35, 1e-6);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, 0.0, 1e-6);
    ALIGN_CHECK_NEAR(result.poseProduct.dDeg, 2.296628, 1e-6);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.560383, 1e-6);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, 0.004217, 1e-6);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 2.296628, 1e-6);
    // 20261005 ZJH 第 2 步：输出（02 §2.8.2）。XYD、s=(+1,−1,−1)、直接驱动、对象拍照轴位 a0=(100,50,0)
    const std::vector<Axis3> vecObjAxis = {Axis3{100.0, 50.0, 0.0}, Axis3{100.0, 50.0, 0.0}};  // 20261005 ZJH 两个对象拍照轴位
    const int nBase = absoluteBaseAxisIndex(AbsoluteBaseRule{}, static_cast<int>(vecObjAxis.size()));  // 20261005 ZJH 不分离取最后一个
    REQUIRE(nBase == 1);
    OutputContext ctx;                                            // 20261005 ZJH 缺省 XYD、(+1,−1,−1)、直接驱动
    ctx.axisBase = vecObjAxis[static_cast<std::size_t>(nBase)];   // 20261005 ZJH a0
    AlignOutputs out;                                             // 20261005 ZJH 四个输出量
    REQUIRE(computeAlignOutputs(result.poseProduct, result.posePlatform, ctx, &out) == AlignStatus::Ok);
    // 20261005 ZJH 运动版偏差 = s ⊙ 平台偏差 = (0.560383, −0.004217, −2.296628)
    ALIGN_CHECK_NEAR(out.posePlatformMotion.dX, 0.560383, 1e-6);
    ALIGN_CHECK_NEAR(out.posePlatformMotion.dY, -0.004217, 1e-6);
    ALIGN_CHECK_NEAR(out.posePlatformMotion.dDeg, -2.296628, 1e-6);
    // 20261005 ZJH 绝对目标 = a0 + 运动版偏差 = (100.560383, 49.995783, −2.296628)
    ALIGN_CHECK_NEAR(out.axisAbsolute.dX, 100.560383, 1e-6);
    ALIGN_CHECK_NEAR(out.axisAbsolute.dY, 49.995783, 1e-6);
    ALIGN_CHECK_NEAR(out.axisAbsolute.dD, -2.296628, 1e-6);
    // 20261005 ZJH 第 3 步：整数化（05 §6.2，round half away from zero）
    std::int32_t nX = 0;  // 20261005 ZJH X 整数
    std::int32_t nY = 0;  // 20261005 ZJH Y 整数
    std::int32_t nD = 0;  // 20261005 ZJH D 整数
    // 20261005 ZJH 结构缺省倍率 10⁴/10⁴/10⁵：绝对目标 (1005604, 499958, −229663)
    REQUIRE(bvPackDouble(out.axisAbsolute.dX, 4, &nX) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.axisAbsolute.dY, 4, &nY) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.axisAbsolute.dD, 5, &nD) == AlignStatus::Ok);
    CHECK(nX == 1005604);
    CHECK(nY == 499958);
    CHECK(nD == -229663);
    // 20261005 ZJH FACO 回的相对量 (5604, −42, −229663)
    REQUIRE(bvPackDouble(out.posePlatformMotion.dX, 4, &nX) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.posePlatformMotion.dY, 4, &nY) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.posePlatformMotion.dDeg, 5, &nD) == AlignStatus::Ok);
    CHECK(nX == 5604);
    CHECK(nY == -42);
    CHECK(nD == -229663);
    // 20261005 ZJH 现场实际生效的 10³/10³/10³（C-11）：绝对 (100560, 49996, −2297)、相对 (560, −4, −2297)
    REQUIRE(bvPackDouble(out.axisAbsolute.dX, 3, &nX) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.axisAbsolute.dY, 3, &nY) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.axisAbsolute.dD, 3, &nD) == AlignStatus::Ok);
    CHECK(nX == 100560);
    CHECK(nY == 49996);
    CHECK(nD == -2297);
    REQUIRE(bvPackDouble(out.posePlatformMotion.dX, 3, &nX) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.posePlatformMotion.dY, 3, &nY) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(out.posePlatformMotion.dDeg, 3, &nD) == AlignStatus::Ok);
    CHECK(nX == 560);
    CHECK(nY == -4);
    CHECK(nD == -2297);
    // 20261005 ZJH 第 4 步（写哪个寄存器归协议层 P1-2）：FAAL 经 MMVA 写的是第 2 步的绝对目标，FACO 写的是第 3 步的相对量；
    // 这里核对两者口径的关系：绝对目标 − a0 = 相对量（直接驱动、无反向时恒成立）
    ALIGN_CHECK_NEAR(out.axisAbsolute.dX - ctx.axisBase.dX, out.posePlatformMotion.dX, 1e-12);
    ALIGN_CHECK_NEAR(out.axisAbsolute.dY - ctx.axisBase.dY, out.posePlatformMotion.dY, 1e-12);
    ALIGN_CHECK_NEAR(out.axisAbsolute.dD - ctx.axisBase.dD, out.posePlatformMotion.dDeg, 1e-12);
}
