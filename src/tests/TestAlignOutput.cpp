// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位输出与运动学的规格用例（S-OUT-01…S-OUT-05）。
// 数值取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.8.1–2.8.2、07 章 R-18 与 10 章 §3.6；
// K-07（开 D 反向时绝对位与相对量不一致）的期望值按 02 §2.8.2 两条公式用 Python 双精度独立复算
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR、出厂样例标定数据（全部对位用例共用一份）
#include "AlignOutput.h"
#include "BvNumeric.h"
#include <cmath>    // std::fabs、std::nan
#include <cstdint>  // std::int32_t
#include <limits>   // std::numeric_limits

using namespace quartz::align;

namespace {

// 20261005 ZJH D 轴直线驱动的 XYD 平台参数
PlatformParam lineDrivePlatform(DDriveLineType eLine, double dLength) {
    PlatformParam plat;              // 20261005 ZJH 缺省 XYD、s=(+1,−1,−1)
    plat.eDDrive = DDriveType::Line;  // 20261005 ZJH 直线驱动
    plat.eDLine = eLine;             // 20261005 ZJH 滑动型 / 固定型
    plat.dRotationLength = dLength;  // 20261005 ZJH 臂长 L
    return plat;                     // 20261005 ZJH 返回
}

}  // namespace

TEST_CASE("S-OUT-01 四个输出量：P ×s 翻 Y；C ×s 翻 Y + 贴合轴；O ×s 翻 Y 反向 + 贴合轴；A = a0 + [×s 翻 Y 反向]、不加贴合轴") {
    PlatformParam plat;                                     // 20261005 ZJH XYD、s=(+1,−1,−1)、直接驱动
    const Pose poseProductRaw{0.5, 0.6, 0.7};               // 20261005 ZJH 求解的原始产品偏差
    const Pose posePlatformRaw{1.0, 2.0, 3.0};              // 20261005 ZJH 求解的原始平台偏差
    const Vec2 vFit{0.01, 0.02};                            // 20261005 ZJH 贴合轴偏差（P6，这里只验加在哪）
    OutputReverseFlags reverse;                             // 20261005 ZJH 反向开关：X、D
    reverse.bReverseX = true;
    reverse.bReverseD = true;
    const Axis3 axisBase{100.0, 50.0, 10.0};                // 20261005 ZJH a0
    // 20261005 ZJH P：只 ×s
    const Pose poseP = productOffsetOutput(poseProductRaw, plat);
    CHECK(poseP.dX == 0.5);
    CHECK(poseP.dY == -0.6);
    CHECK(poseP.dDeg == -0.7);
    // 20261005 ZJH C：×s + 贴合轴（不受反向开关影响）
    const Pose poseC = platformOffsetDisplay(posePlatformRaw, plat, vFit);
    ALIGN_CHECK_NEAR(poseC.dX, 1.01, 1e-12);
    ALIGN_CHECK_NEAR(poseC.dY, -1.98, 1e-12);
    CHECK(poseC.dDeg == -3.0);
    // 20261005 ZJH O：×s → 反向 X、D → + 贴合轴（贴合轴只加一次）
    Pose poseO;
    REQUIRE(platformOffsetMotion(posePlatformRaw, axisBase, plat, reverse, vFit, &poseO) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseO.dX, -0.99, 1e-12);
    ALIGN_CHECK_NEAR(poseO.dY, -1.98, 1e-12);
    CHECK(poseO.dDeg == 3.0);
    // 20261005 ZJH A：a0 + 反向后的增量，不加贴合轴
    Axis3 axisA;
    REQUIRE(absoluteTargetAxis(posePlatformRaw, axisBase, plat, reverse, &axisA) == AlignStatus::Ok);
    CHECK(axisA.dX == 99.0);
    CHECK(axisA.dY == 48.0);
    CHECK(axisA.dD == 13.0);
    // 20261005 ZJH 聚合入口同值
    OutputContext ctx;
    ctx.plat = plat;
    ctx.reverse = reverse;
    ctx.axisBase = axisBase;
    ctx.vFitOffset = vFit;
    AlignOutputs out;
    REQUIRE(computeAlignOutputs(poseProductRaw, posePlatformRaw, ctx, &out) == AlignStatus::Ok);
    CHECK(out.poseProduct.dY == -0.6);
    ALIGN_CHECK_NEAR(out.posePlatformDisplay.dX, 1.01, 1e-12);
    ALIGN_CHECK_NEAR(out.posePlatformMotion.dX, -0.99, 1e-12);
    CHECK(out.axisAbsolute.dD == 13.0);
    // 20261005 ZJH XDPY 平台：P / C / O / A 的 Y 再翻一次（分项函数给出公式；P1 聚合入口只放行 XYD）
    PlatformParam platXdpy = plat;
    platXdpy.eType = PlatformType::XDPY;
    CHECK(productOffsetOutput(poseProductRaw, platXdpy).dY == 0.6);
    CHECK(platformOffsetDisplay(posePlatformRaw, platXdpy, Vec2{}).dY == 2.0);
    REQUIRE(absoluteTargetAxis(posePlatformRaw, axisBase, platXdpy, OutputReverseFlags{}, &axisA) == AlignStatus::Ok);
    CHECK(axisA.dY == 52.0);
    ctx.plat = platXdpy;
    CHECK(computeAlignOutputs(poseProductRaw, posePlatformRaw, ctx, &out) == AlignStatus::NotSupported);
    CHECK(computeAlignOutputs(poseProductRaw, posePlatformRaw, ctx, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-OUT-02 绝对目标基准 a0：不分离取对象最后一个拍照轴位；分离取前半最后一个；位置虚拟按模式取；越界返回 −1") {
    AbsoluteBaseRule rule;  // 20261005 ZJH 缺省不分离
    CHECK(absoluteBaseAxisIndex(rule, 2) == 1);
    CHECK(absoluteBaseAxisIndex(rule, 1) == 0);
    CHECK(absoluteBaseAxisIndex(rule, 0) == -1);  // 20261005 ZJH 空表（BV .at() 抛异常，【修】）
    rule.bSeparate = true;  // 20261005 ZJH 分离：[K/2 − 1]
    CHECK(absoluteBaseAxisIndex(rule, 4) == 1);
    CHECK(absoluteBaseAxisIndex(rule, 8) == 3);
    CHECK(absoluteBaseAxisIndex(rule, 1) == -1);  // 20261005 ZJH K=1 时 K/2−1 = −1
    // 20261005 ZJH 只开系统虚拟、品种对象不虚拟：仍 [K/2 − 1]
    rule.bPositionVirtualSystem = true;
    CHECK(absoluteBaseAxisIndex(rule, 8) == 3);
    // 20261005 ZJH 对象虚拟模式 0→[0]、1→[2]、2→[0]、3→[1]、其它 → [K/2 − 1]
    rule.bObjectVirtual = true;
    rule.nObjectVirtualMode = 0;
    CHECK(absoluteBaseAxisIndex(rule, 8) == 0);
    rule.nObjectVirtualMode = 1;
    CHECK(absoluteBaseAxisIndex(rule, 8) == 2);
    CHECK(absoluteBaseAxisIndex(rule, 2) == -1);  // 20261005 ZJH [2] 越界
    rule.nObjectVirtualMode = 2;
    CHECK(absoluteBaseAxisIndex(rule, 8) == 0);
    rule.nObjectVirtualMode = 3;
    CHECK(absoluteBaseAxisIndex(rule, 8) == 1);
    rule.nObjectVirtualMode = 9;
    CHECK(absoluteBaseAxisIndex(rule, 8) == 3);
}

TEST_CASE("S-OUT-03 XYD 绝对目标与整数化：平台偏差 (0.560383, 0.004217, 2.296628°)、a0=(100,50,0) → A=(100.560383, 49.995783, −2.296628)；倍率 4/4/5 与 3/3/3") {
    const Pose posePlatformRaw{0.560383, 0.004217, 2.296628};  // 20261005 ZJH 02 §2.8.2 例的平台偏差
    Axis3 axisA;                                               // 20261005 ZJH 绝对目标
    REQUIRE(absoluteTargetAxis(posePlatformRaw, Axis3{100.0, 50.0, 0.0}, PlatformParam{}, OutputReverseFlags{}, &axisA) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dX, 100.560383, 1e-9);
    ALIGN_CHECK_NEAR(axisA.dY, 49.995783, 1e-9);
    ALIGN_CHECK_NEAR(axisA.dD, -2.296628, 1e-12);
    std::int32_t nX = 0;  // 20261005 ZJH X 整数
    std::int32_t nY = 0;  // 20261005 ZJH Y 整数
    std::int32_t nD = 0;  // 20261005 ZJH D 整数
    // 20261005 ZJH 结构缺省 10⁴/10⁴/10⁵
    REQUIRE(bvPackDouble(axisA.dX, 4, &nX) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(axisA.dY, 4, &nY) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(axisA.dD, 5, &nD) == AlignStatus::Ok);
    CHECK(nX == 1005604);
    CHECK(nY == 499958);
    CHECK(nD == -229663);
    // 20261005 ZJH 现场实际生效 10³/10³/10³（C-11：两套都跑）
    REQUIRE(bvPackDouble(axisA.dX, 3, &nX) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(axisA.dY, 3, &nY) == AlignStatus::Ok);
    REQUIRE(bvPackDouble(axisA.dD, 3, &nD) == AlignStatus::Ok);
    CHECK(nX == 100560);
    CHECK(nY == 49996);
    CHECK(nD == -2297);
}

TEST_CASE("S-OUT-04 D 直线驱动：L=100、D₀=0、Δθ=1° → 固定型 1.74551、滑动型 1.74524；L≤ε 时 ΔD=Δθ；绝对位与相对量不开反向时一致") {
    // 20261005 ZJH s_D = −1，所以原始平台角 −1° 换成 θ' = +1°
    const Pose posePlatformRaw{0.0, 0.0, -1.0};
    Axis3 axisA;  // 20261005 ZJH 绝对目标
    Pose poseO;   // 20261005 ZJH 运动版偏差
    // 20261005 ZJH 固定型：100·tan1°
    const PlatformParam platFixed = lineDrivePlatform(DDriveLineType::Fixed, 100.0);
    REQUIRE(absoluteTargetAxis(posePlatformRaw, Axis3{0, 0, 0}, platFixed, OutputReverseFlags{}, &axisA) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dD, 1.74551, 1e-5);
    REQUIRE(platformOffsetMotion(posePlatformRaw, Axis3{0, 0, 0}, platFixed, OutputReverseFlags{}, Vec2{}, &poseO) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseO.dDeg, axisA.dD, 1e-9);  // 20261005 ZJH 不开反向：相对量 = 绝对增量
    // 20261005 ZJH 滑动型：100·sin1°
    const PlatformParam platShift = lineDrivePlatform(DDriveLineType::Shift, 100.0);
    REQUIRE(absoluteTargetAxis(posePlatformRaw, Axis3{0, 0, 0}, platShift, OutputReverseFlags{}, &axisA) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dD, 1.74524, 1e-5);
    REQUIRE(platformOffsetMotion(posePlatformRaw, Axis3{0, 0, 0}, platShift, OutputReverseFlags{}, Vec2{}, &poseO) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseO.dDeg, axisA.dD, 1e-9);
    // 20261005 ZJH 02 §2.8.2 例：L=100、d0=10、θ'=0.5° → 滑动型 0.867899、固定型 0.882184（相对版复算同值）
    const Pose poseHalf{0.0, 0.0, -0.5};
    REQUIRE(absoluteTargetAxis(poseHalf, Axis3{0, 0, 10.0}, platShift, OutputReverseFlags{}, &axisA) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dD - 10.0, 0.867899, 1e-6);
    REQUIRE(platformOffsetMotion(poseHalf, Axis3{0, 0, 10.0}, platShift, OutputReverseFlags{}, Vec2{}, &poseO) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseO.dDeg, 0.867899, 1e-6);
    REQUIRE(absoluteTargetAxis(poseHalf, Axis3{0, 0, 10.0}, platFixed, OutputReverseFlags{}, &axisA) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dD - 10.0, 0.882184, 1e-6);
    // 20261005 ZJH L ≤ ε：两套都按直接驱动给角增量（BV 相对量此处写 0，按 S-OUT-04 【修】）
    const PlatformParam platZero = lineDrivePlatform(DDriveLineType::Shift, 0.0);
    REQUIRE(absoluteTargetAxis(posePlatformRaw, Axis3{0, 0, 5.0}, platZero, OutputReverseFlags{}, &axisA) == AlignStatus::Ok);
    CHECK(axisA.dD == 6.0);
    REQUIRE(platformOffsetMotion(posePlatformRaw, Axis3{0, 0, 5.0}, platZero, OutputReverseFlags{}, Vec2{}, &poseO) == AlignStatus::Ok);
    CHECK(poseO.dDeg == 1.0);
}

TEST_CASE("S-OUT-04 K-07：开 D 反向时绝对位「先换算后取反」与相对量「先取反后反推」不一致，两套都保持") {
    const Pose poseHalf{0.0, 0.0, -0.5};  // 20261005 ZJH θ' = +0.5°
    OutputReverseFlags reverse;           // 20261005 ZJH 只开 D 反向
    reverse.bReverseD = true;
    Axis3 axisA;  // 20261005 ZJH 绝对目标
    Pose poseO;   // 20261005 ZJH 运动版偏差
    // 20261005 ZJH 滑动型：A.D = 10 − 0.8678985…；相对量 = L_e − L·sin(asin(L_e/L) + 0.5°) = −0.868659…
    const PlatformParam platShift = lineDrivePlatform(DDriveLineType::Shift, 100.0);
    REQUIRE(absoluteTargetAxis(poseHalf, Axis3{0, 0, 10.0}, platShift, reverse, &axisA) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dD, 9.132101450323585, 1e-9);
    REQUIRE(platformOffsetMotion(poseHalf, Axis3{0, 0, 10.0}, platShift, reverse, Vec2{}, &poseO) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseO.dDeg, -0.868659449992613, 1e-9);
    CHECK(std::fabs(poseO.dDeg - (axisA.dD - 10.0)) > 5e-4);  // 20261005 ZJH 二者确实不同（差约 7.6e-4 mm）
    // 20261005 ZJH 固定型：A.D = 9.117816…；相对量 = −0.880643…
    const PlatformParam platFixed = lineDrivePlatform(DDriveLineType::Fixed, 100.0);
    REQUIRE(absoluteTargetAxis(poseHalf, Axis3{0, 0, 10.0}, platFixed, reverse, &axisA) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(axisA.dD, 9.117816483241567, 1e-9);
    REQUIRE(platformOffsetMotion(poseHalf, Axis3{0, 0, 10.0}, platFixed, reverse, Vec2{}, &poseO) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseO.dDeg, -0.8806425508285791, 1e-9);
}

TEST_CASE("S-OUT-04 X-05【修】：直线驱动越界拒绝下发（BV 得 NaN / 发散值）") {
    Axis3 axisA;  // 20261005 ZJH 绝对目标
    Pose poseO;   // 20261005 ZJH 运动版偏差
    // 20261005 ZJH 滑动型 |D0/L| > 1：asin 定义域外
    const PlatformParam platShift = lineDrivePlatform(DDriveLineType::Shift, 100.0);
    CHECK(absoluteTargetAxis(Pose{0, 0, -1.0}, Axis3{0, 0, 150.0}, platShift, OutputReverseFlags{}, &axisA) == AlignStatus::NonFinite);
    // 20261005 ZJH 绝对位合法、但开 D 反向后 L_e > L：相对量 asin 定义域外
    OutputReverseFlags reverse;
    reverse.bReverseD = true;
    REQUIRE(absoluteTargetAxis(Pose{0, 0, 1.0}, Axis3{0, 0, 99.99}, platShift, reverse, &axisA) == AlignStatus::Ok);
    CHECK(axisA.dD > 100.0);
    CHECK(platformOffsetMotion(Pose{0, 0, 1.0}, Axis3{0, 0, 99.99}, platShift, reverse, Vec2{}, &poseO) == AlignStatus::NonFinite);
    // 20261005 ZJH 固定型 θ0 + θ' 到 90°：tan 发散
    const PlatformParam platFixed = lineDrivePlatform(DDriveLineType::Fixed, 100.0);
    CHECK(absoluteTargetAxis(Pose{0, 0, -95.0}, Axis3{0, 0, 0.0}, platFixed, OutputReverseFlags{}, &axisA) == AlignStatus::OutOfRange);
    CHECK(platformOffsetMotion(Pose{0, 0, -95.0}, Axis3{0, 0, 0.0}, platFixed, OutputReverseFlags{}, Vec2{}, &poseO) ==
          AlignStatus::OutOfRange);
    // 20261005 ZJH 输入本身非有限
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    CHECK(absoluteTargetAxis(Pose{dNan, 0, 0}, Axis3{}, PlatformParam{}, OutputReverseFlags{}, &axisA) == AlignStatus::NonFinite);
    CHECK(platformOffsetMotion(Pose{0, dNan, 0}, Axis3{}, PlatformParam{}, OutputReverseFlags{}, Vec2{}, &poseO) == AlignStatus::NonFinite);
    CHECK(absoluteTargetAxis(Pose{}, Axis3{}, PlatformParam{}, OutputReverseFlags{}, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-OUT-05 超限判定：有符号、严格不等、上下限独立；UVWR 管控模式永不超限（X-50【兼】）；NaN 判超限（【修】）") {
    AxisMoveLimit limit;  // 20261005 ZJH 缺省 ±5
    CHECK_FALSE(isAxisMoveOverRun(Pose{0.0, 0.0, 0.0}, limit));
    CHECK_FALSE(isAxisMoveOverRun(Pose{5.0, -5.0, 5.0}, limit));   // 20261005 ZJH 等于上下限不算超限
    CHECK(isAxisMoveOverRun(Pose{5.000001, 0.0, 0.0}, limit));      // 20261005 ZJH 严格大于上限
    CHECK(isAxisMoveOverRun(Pose{0.0, -5.000001, 0.0}, limit));     // 20261005 ZJH 严格小于下限
    CHECK(isAxisMoveOverRun(Pose{0.0, 0.0, 6.0}, limit));
    // 20261005 ZJH 带符号、上下限独立：上限 1、下限 −10 时 −6 不超、+2 超
    limit.dMaxX = 1.0;
    limit.dMinX = -10.0;
    CHECK_FALSE(isAxisMoveOverRun(Pose{-6.0, 0.0, 0.0}, limit));
    CHECK(isAxisMoveOverRun(Pose{2.0, 0.0, 0.0}, limit));
    // 20261005 ZJH 03-AC-21 场景：X 轴负向、补偿 dx=0.1 时，正常分支判 C+(−0.1)，与 C+0.1 结果可以不同
    limit.dMaxX = 0.95;
    CHECK_FALSE(isAxisMoveOverRun(Pose{1.0 - 0.1, 0.0, 0.0}, limit));
    CHECK(isAxisMoveOverRun(Pose{1.0 + 0.1, 0.0, 0.0}, limit));
    // 20261005 ZJH UVWR 管控：BV 函数体整段注释，恒不超限
    limit.eMode = MoveLimitJudgeMode::Uvwr;
    CHECK_FALSE(isAxisMoveOverRun(Pose{100.0, 100.0, 100.0}, limit));
    // 20261005 ZJH 非有限：判为超限（BV 比较全假会照发）
    const AxisMoveLimit limitDefault;
    CHECK(isAxisMoveOverRun(Pose{std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0}, limitDefault));
    CHECK(isAxisMoveOverRun(Pose{0.0, std::numeric_limits<double>::infinity(), 0.0}, limitDefault));
}
