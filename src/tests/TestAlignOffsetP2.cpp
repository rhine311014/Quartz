// 20261006 ZJH BetterVision 对位复刻 P2-1：补偿与数值约定的规格用例——补偿用位姿 3v3+（S-OFS-04 余下、K-12）、
// 对角补偿类型 3/4（S-OFS-03 余下、X-03、K-04）、八字（S-OFS-07）、目标固定补偿（S-OFS-08）、分区域补偿（S-OFS-09、07-R-31）、
// 居中基准（S-ITR-07 数学部分）、scRect 像素化（S-NUM-09）、仿射矩形角点（S-NUM-10）。
// 数值：10 §3 各条原文用例（区号 5、10.5/3.2→11/14/3、S-PIX-06 同组轴位）；其余按 02 §2.5.5、§2.6.2–2.6.5 公式用 Python 双精度独立复算。
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR
#include "AlignAffineRect.h"
#include "AlignAngle.h"
#include "AlignOffset.h"
#include "AlignSolve.h"
#include "AlignSpecialOffset.h"
#include <array>    // std::array
#include <cmath>    // std::nan
#include <vector>   // std::vector

using namespace quartz::align;

namespace {

// 20261006 ZJH 只有主点的点
CoordPos ptAt(double dX, double dY) {
    CoordPos pos;             // 20261006 ZJH 辅助点缺省 0
    pos.vPos = Vec2{dX, dY};  // 20261006 ZJH 主点
    return pos;               // 20261006 ZJH 返回
}

// 20261006 ZJH 02 §2.6.7 的对象两点（2v2 方式 0），带辅助点与角度（验证对角补偿输出清零）
std::vector<CoordPos> diagObjects() {
    CoordPos pos0 = ptAt(-20.0, 5.0);      // 20261006 ZJH P0
    pos0.dAngle = 1.5;                     // 20261006 ZJH 角度（补偿后清零）
    pos0.arrAux[0] = Vec2{-21.0, 5.0};     // 20261006 ZJH 辅助点（对角补偿输出 0）
    CoordPos pos1 = ptAt(20.0, 5.5);       // 20261006 ZJH P1
    return {pos0, pos1};                   // 20261006 ZJH 返回
}

// 20261006 ZJH 对角补偿参数：补偿 (0.1, −0.05, 0.2°)、尺寸 L1=40 W1=20 L2=41 W2=20
OffsetCompensationParam diagParam(OffsetCoordType eCoord, int nMode) {
    OffsetCompensationParam param;              // 20261006 ZJH 缺省
    param.cur = OffsetEntry{0.1, -0.05, 0.2};   // 20261006 ZJH 当前组
    param.eCoord = eCoord;                      // 20261006 ZJH 类型 3 或 4
    param.size.dObjectL1 = 40.0;                // 20261006 ZJH 对象长
    param.size.dObjectW1 = 20.0;                // 20261006 ZJH 对象宽
    param.size.dTargetL2 = 41.0;                // 20261006 ZJH 目标长
    param.size.dTargetW2 = 20.0;                // 20261006 ZJH 目标宽
    param.nPositionMode = nMode;                // 20261006 ZJH 对角模式
    return param;                               // 20261006 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261006 ZJH S-OFS-04 补偿用位姿 3v3+
// ---------------------------------------------------------------------------

TEST_CASE("S-OFS-04 补偿用位姿 3v3：取向规则 𝓗(01‖02)——|02| > 1.1·|01| 取 N180(∠02) 再折 90°，否则 SN90(∠01)；≤45° 不折") {
    AlignSolveParam param;  // 20261006 ZJH 3v3 方式 0
    Pose pose;              // 20261006 ZJH 输出
    // 20261006 ZJH 竖边长：∠02 = 91.4943° → −90 → 1.494334°
    REQUIRE(offsetProductPose({ptAt(0, 0), ptAt(10.0, 0.5), ptAt(-0.3, 11.5)}, AlignLayout{3, false}, param, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dDeg, 1.494333591266539, 1e-9);
    ALIGN_CHECK_NEAR(pose.dX, (10.0 - 0.3) / 3.0, 1e-12);  // 20261006 ZJH 方式 0：质心
    // 20261006 ZJH 竖边不够长（10.904 ≤ 1.1·10.0125）：SN90(∠01) = 2.862405°
    REQUIRE(offsetProductPose({ptAt(0, 0), ptAt(10.0, 0.5), ptAt(-0.3, 10.9)}, AlignLayout{3, false}, param, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dDeg, 2.862405226111747, 1e-9);
    // 20261006 ZJH 「竖边」只有 30°（≤45°）：不折
    param.e3v3 = Align3v3Mode::MainPos123C3;
    REQUIRE(offsetProductPose({ptAt(0, 0), ptAt(10.0, 0.0), ptAt(20.0, 11.547005383792516)}, AlignLayout{6, true}, param, &pose) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dDeg, 30.0, 1e-9);
    CHECK(pose.dX == 20.0);  // 20261006 ZJH 方式 3：P2
}

TEST_CASE("S-OFS-04 补偿用位姿 4v4：0–3 中线交点 + 𝓗(01‖02)；4–7 以角为准；8–11 权重恰为 1.0 时取圆相机 aux2（否则同 0–3）；12 自选点按对象表") {
    std::vector<CoordPos> vec4 = {ptAt(0.0, 0.0), ptAt(10.0, 0.3), ptAt(-0.4, 30.0), ptAt(9.8, 30.5)};  // 20261006 ZJH 竖长四边形
    vec4[1].arrAux[2] = Vec2{8.0, 4.0};  // 20261006 ZJH CH1 的圆心
    AlignSolveParam param;               // 20261006 ZJH 方式表
    Pose pose;                           // 20261006 ZJH 输出
    REQUIRE(offsetProductPose(vec4, AlignLayout{4, false}, param, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 4.85, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.7638984609300081, 1e-9);  // 20261006 ZJH |02| 长 → N180(∠02)−90
    // 20261006 ZJH 方式 5（124C2）：P1、𝓗(01‖13)
    param.e4v4 = Align4v4Mode::MainPos124C2;
    REQUIRE(offsetProductPose(vec4, AlignLayout{8, true}, param, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 10.0);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.37943670141898167, 1e-9);
    // 20261006 ZJH 方式 8、权重 0.8：同方式 0
    param.e4v4 = Align4v4Mode::MainPosOptimizeWeight;
    param.nCirclePos = 1;
    REQUIRE(offsetProductPose(vec4, AlignLayout{4, false}, param, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 4.85, 1e-12);
    // 20261006 ZJH 权重恰为 1.0：圆相机 aux2 + 以角 1 取向
    param.dWeight = 1.0;
    REQUIRE(offsetProductPose(vec4, AlignLayout{4, false}, param, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 8.0);
    CHECK(pose.dY == 4.0);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.37943670141898167, 1e-9);
    // 20261006 ZJH 方式 12：自选点（补偿用位姿恒按对象表）——对象表启用 2、3，位置下标 2 = 中点，角下标 0 = 线(2,3)
    param.e4v4 = Align4v4Mode::Custom;
    param.posSet.arrEnableObject = {false, false, true, true, false, false, false, false, false, false};
    param.posSet.nObjectPos = 2;
    param.posSet.arrEnableTarget = {true, true, false, false, false, false, false, false, false, false};  // 20261006 ZJH 目标表不参与
    REQUIRE(offsetProductPose(vec4, AlignLayout{4, false}, param, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 4.7, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, 2.806370251788252, 1e-9);  // 20261006 ZJH SN(∠((−0.4,30)→(9.8,30.5)))，bvlib 独立复算（评审：不调被测库算期望）
    // 20261006 ZJH 方式越界
    param.e4v4 = static_cast<Align4v4Mode>(13);
    CHECK(offsetProductPose(vec4, AlignLayout{4, false}, param, &pose) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-OFS-04 K-12 补偿用位姿 5v5：权重=1 且圆位置 4 时 BV 按 CH0（照抄）、修正开关按 CH4；方式 5 自选点缺 break 但位姿已写好、调用方不查返回值——缺省按自选点（D-112 勘误）") {
    const std::vector<CoordPos> vec5 = {ptAt(-20.0, -10.0), ptAt(20.0, -9.7), ptAt(-19.8, 10.1), ptAt(20.3, 10.4), ptAt(0.5, 30.0)};  // 20261006 ZJH 圆在 CH4
    AlignSolveParam param;                            // 20261006 ZJH 5v5 方式 1
    param.e5v5 = Align5v5Mode::MainPosOptimizeWeight;
    param.nCirclePos = 4;
    param.dWeight = 1.0;
    Pose pose;  // 20261006 ZJH 输出
    // 20261006 ZJH K-12 照抄：位置 = CH0 主点、矩形 = (1,2,3,4)
    REQUIRE(offsetProductPose(vec5, AlignLayout{5, false}, param, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == -20.0);
    ALIGN_CHECK_NEAR(pose.dDeg, -26.44976807407224, 1e-9);
    // 20261006 ZJH 修正开关：位置 = CH4、矩形 = (0,1,2,3)
    param.bFix5v5OffsetCirclePos4 = true;
    REQUIRE(offsetProductPose(vec5, AlignLayout{10, true}, param, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 0.5);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.4297102894010436, 1e-9);
    // 20261006 ZJH 权重 0.8：中线交点（圆位置 4 本来就对），越界圆位置按 0
    param.dWeight = 0.8;
    REQUIRE(offsetProductPose(vec5, AlignLayout{5, false}, param, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 0.12499999999999999, 1e-12);
    ALIGN_CHECK_NEAR(pose.dY, 0.1999999999999993, 1e-12);
    // 20261006 ZJH 权重 1 + 圆位置越界：BV default 返回 FALSE
    param.dWeight = 1.0;
    param.nCirclePos = 6;
    CHECK(offsetProductPose(vec5, AlignLayout{5, false}, param, &pose) == AlignStatus::InvalidArgument);
    // 20261006 ZJH 方式 5：BV 自选点分支在 GetCenterPointAndAngle 成功时已写好位置与角，才漏 break 落进 default 返回 FALSE；
    // 5 处调用方都不看返回值 → 实际按自选点补偿。缺省启用 0、1，下标 0/0 → 位置 P0、角 SN(∠P0P1)（bvlib 复算）
    param.e5v5 = Align5v5Mode::Custom;
    REQUIRE(offsetProductPose(vec5, AlignLayout{5, false}, param, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == -20.0);
    CHECK(pose.dY == -10.0);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.4297102894010436, 1e-9);
    // 20261006 ZJH 评审反例：补偿 (0.1, 0, 0.2°)。类型 0 Mark 坐标系：绕 P0 转 0.2°、在转后点上重算自选点角、沿它平移
    OffsetCompensationParam ocp;                 // 20261006 ZJH 补偿参数
    ocp.cur = OffsetEntry{0.1, 0.0, 0.2};
    std::vector<CoordPos> vecOut;                // 20261006 ZJH 输出
    REQUIRE(applyOffsetCompensation(vec5, AlignLayout{5, false}, param, ocp, &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 5u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.900006039513375, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, -9.998900970337509, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.098703071373674, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, -9.559276741431221, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[4].vPos.dY, 30.072413689986192, 1e-9);
    // 20261006 ZJH 类型 2 混合：绕 P0 转、平台平移——BV P0' = (−19.9, −10.0)（旧实现退回绕原点转，得 (−19.86497, −10.06975)）
    ocp.eCoord = OffsetCoordType::MarkPlatformCoord;
    REQUIRE(applyOffsetCompensation(vec5, AlignLayout{5, false}, param, ocp, &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 5u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.9, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, -10.0, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.09870911088705, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, -9.560375771093712, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[4].vPos.dX, 0.4602490503757529, 1e-9);
    // 20261006 ZJH 自选点本身解码失败（位置下标越界）：BV GetCenterPointAndAngle 什么都不写就返回 FALSE——
    // 位姿失败；Mark 坐标系平移角求不出 → Singular（BV 用未初始化角，【修】）；平台坐标系不需要位姿，照常
    param.posSet.nObjectPos = 99;
    CHECK(offsetProductPose(vec5, AlignLayout{5, false}, param, &pose) == AlignStatus::InvalidArgument);
    ocp.eCoord = OffsetCoordType::MarkCoord;
    CHECK(applyOffsetCompensation(vec5, AlignLayout{5, false}, param, ocp, &vecOut) == AlignStatus::Singular);
    ocp.cur = OffsetEntry{0.1, 0.0, 0.0};
    ocp.eCoord = OffsetCoordType::PlatformCoord;
    REQUIRE(applyOffsetCompensation(vec5, AlignLayout{5, false}, param, ocp, &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 5u);
    ALIGN_CHECK_NEAR(vecOut[4].vPos.dX, 0.6, 1e-12);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH D-120 平台坐标系 / 混合补偿搬 4v4 方式 8–11 的权重圆心 aux2（P2-1 评审 Major 2）
// ---------------------------------------------------------------------------

namespace {

// 20261006 ZJH 分支 B 用例的一般四边形（与 TestAlignSolveMulti 的 skewQuad 同数）：对象圆心在 CH0 aux2，目标 = 绕原点转 0.4° 平移 (0.25,−0.15)，
// 目标圆心再多偏 δ = (0.05, 0.03)
struct WeightCase {
    std::vector<CoordPos> vecObj;  // 20261006 ZJH 对象四角（CH0 带圆心与一个非零 aux0）
    std::vector<CoordPos> vecTar;  // 20261006 ZJH 目标四角（CH0 带圆心）
};

// 20261006 ZJH 造分支 B 的对象 / 目标
WeightCase weightCase() {
    const std::vector<Vec2> vecQuad = {{-19.0, -9.5}, {21.2, -9.1}, {-18.6, 10.4}, {21.4, 10.8}};  // 20261006 ZJH 对象四角
    WeightCase wc;  // 20261006 ZJH 结果
    // 20261006 ZJH 逐角建对象与目标
    for (const Vec2& v : vecQuad) {
        wc.vecObj.push_back(ptAt(v.dX, v.dY));                                // 20261006 ZJH 对象主点
        const Vec2 vT = rotateDeg(v, 0.4) + Vec2{0.25, -0.15};                // 20261006 ZJH 目标主点（造输入，不是期望值）
        wc.vecTar.push_back(ptAt(vT.dX, vT.dY));                              // 20261006 ZJH 目标主点
    }
    wc.vecObj[0].arrAux[2] = Vec2{-15.0, -6.0};                                               // 20261006 ZJH 对象圆心
    wc.vecObj[0].arrAux[0] = Vec2{-18.0, -9.0};                                               // 20261006 ZJH 非零 aux0：平台补偿仍按 BV 清 0
    wc.vecTar[0].arrAux[2] = rotateDeg(Vec2{-15.0, -6.0}, 0.4) + Vec2{0.25, -0.15} + Vec2{0.05, 0.03};  // 20261006 ZJH 目标圆心多偏 δ
    return wc;  // 20261006 ZJH 返回
}

}  // namespace

TEST_CASE("D-120 平台坐标系 / 混合补偿：4v4 方式 8–11 的圆心 aux2 随主点一起转、一起平移（BV 清 0 → 平台偏差约 12 mm 垃圾值，【修】）；分支 B 端到端") {
    const WeightCase wc = weightCase();  // 20261006 ZJH 对象 / 目标
    AlignSolveParam solve;               // 20261006 ZJH 4v4 方式 8，圆在 CH0，权重 0.8
    solve.e4v4 = Align4v4Mode::MainPosOptimizeWeight;
    solve.nCirclePos = 0;
    // 20261006 ZJH ① 评审复算：类型 1、补偿 (0.001, 0, 0)——BV 平台偏差 (−11.676, −5.010)，搬圆心后 (0.289, −0.126)（bvlib）
    OffsetCompensationParam ocp;                  // 20261006 ZJH 平台坐标系补偿
    ocp.cur = OffsetEntry{0.001, 0.0, 0.0};
    ocp.eCoord = OffsetCoordType::PlatformCoord;
    std::vector<CoordPos> vecComp;                // 20261006 ZJH 补偿后的对象点
    REQUIRE(applyOffsetCompensation(wc.vecObj, AlignLayout{4, false}, solve, ocp, &vecComp) == AlignStatus::Ok);
    REQUIRE(vecComp.size() == 4u);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dX, -14.999, 1e-12);  // 20261006 ZJH 圆心跟着平移
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dY, -6.0, 1e-12);
    CHECK(vecComp[0].arrAux[0].dX == 0.0);  // 20261006 ZJH 其余辅助点仍按 BV 规则（2v2 方式不是 3/5/6）清 0
    AlignSolveResult result;                // 20261006 ZJH 求解输出
    REQUIRE(solveAlign(vecComp, wc.vecTar, AlignLayout{4, false}, solve, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    CHECK(result.eBranch == SolveBranch::OptimizeWeight4);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.28900002436929534, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.12600698126029802, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.4, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.3218888248030931, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.2079160038952418, 1e-9);
    // 20261006 ZJH ② 类型 1、补偿 (0.02, −0.01, 0.05°)：圆心与主点一起绕平台原点转 D 再平移
    ocp.cur = OffsetEntry{0.02, -0.01, 0.05};
    REQUIRE(applyOffsetCompensation(wc.vecObj, AlignLayout{4, false}, solve, ocp, &vecComp) == AlignStatus::Ok);
    REQUIRE(vecComp.size() == 4u);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dX, -14.974758301332331, 1e-9);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dY, -6.023087683098024, 1e-9);
    REQUIRE(solveAlign(vecComp, wc.vecTar, AlignLayout{4, false}, solve, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.2699392870112741, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.11612235886540222, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dDeg, 0.35, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.2988090074488762, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.18766397404530402, 1e-9);
    // 20261006 ZJH ③ 类型 2 混合：绕补偿用位姿中心（权重 0.8 → 中线交点 (1.25, 0.65)）转 D，再平台平移——圆心同样搬
    ocp.eCoord = OffsetCoordType::MarkPlatformCoord;
    REQUIRE(applyOffsetCompensation(wc.vecObj, AlignLayout{4, false}, solve, ocp, &vecComp) == AlignStatus::Ok);
    REQUIRE(vecComp.size() == 4u);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dX, -14.974190593432741, 1e-9);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dY, -6.02417826624043, 1e-9);
    REQUIRE(solveAlign(vecComp, wc.vecTar, AlignLayout{4, false}, solve, PlatformType::XYD, false, &result) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(result.posePlatform.dX, 0.26936492775196313, 1e-9);
    ALIGN_CHECK_NEAR(result.posePlatform.dY, -0.11503526397948041, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dX, 0.29824129954928597, 1e-9);
    ALIGN_CHECK_NEAR(result.poseProduct.dY, -0.18657339090289807, 1e-9);
    // 20261006 ZJH ④ 方式 8–11 都搬（分离 N=8 同为 4v4）；方式 0 不搬（不用 aux2，照 BV 清 0）
    ocp.eCoord = OffsetCoordType::PlatformCoord;
    ocp.cur = OffsetEntry{0.001, 0.0, 0.0};
    for (int nMode = 8; nMode <= 11; ++nMode) {
        INFO("4v4 mode=", nMode);
        solve.e4v4 = static_cast<Align4v4Mode>(nMode);
        REQUIRE(applyOffsetCompensation(wc.vecObj, AlignLayout{8, true}, solve, ocp, &vecComp) == AlignStatus::Ok);
        REQUIRE(vecComp.size() == 4u);
        ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dX, -14.999, 1e-12);
    }
    solve.e4v4 = Align4v4Mode::MainPosOptimize;
    REQUIRE(applyOffsetCompensation(wc.vecObj, AlignLayout{4, false}, solve, ocp, &vecComp) == AlignStatus::Ok);
    REQUIRE(vecComp.size() == 4u);
    CHECK(vecComp[0].arrAux[2].dX == 0.0);
    // 20261006 ZJH ⑤ 2v2 方式 3：四个辅助点照 BV 全搬（原规则不变）
    AlignSolveParam solve2;  // 20261006 ZJH 2v2 方式 3
    solve2.e2v2 = Align2v2Mode::MainPosP1AuxL2;
    const std::vector<CoordPos> vec2 = {wc.vecObj[0], wc.vecObj[1]};
    REQUIRE(applyOffsetCompensation(vec2, AlignLayout{2, false}, solve2, ocp, &vecComp) == AlignStatus::Ok);
    REQUIRE(vecComp.size() == 2u);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[0].dX, -17.999, 1e-12);
    ALIGN_CHECK_NEAR(vecComp[0].arrAux[2].dX, -14.999, 1e-12);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-OFS-03 对角补偿类型 3 / 4
// ---------------------------------------------------------------------------

TEST_CASE("S-OFS-03 对角补偿类型 3（2v2）：绕 (P0+P1)/2 转 θ_diag+D，沿 β=SN90(∠P0P1)−γ 平移；模式 0/1；输出只有主点、角度清零") {
    std::vector<CoordPos> vecOut;  // 20261006 ZJH 输出
    bool bApplied = false;         // 20261006 ZJH 是否补偿
    AlignSolveParam solve;         // 20261006 ZJH 2v2 方式 0
    // 20261006 ZJH 模式 0：θ_diag = −0.561705°（不折叠 K-04）、γ = 26.565051°、β = −25.848891°
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal, 0), &vecOut,
                                    &bApplied) == AlignStatus::Ok);
    CHECK(bApplied);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.932984949029446, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 5.037665850299955, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.069374440644097, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, 5.285139605266258, 1e-9);
    CHECK(vecOut[0].dAngle == 0.0);           // 20261006 ZJH K-05
    CHECK(vecOut[0].arrAux[0].dX == 0.0);     // 20261006 ZJH 新建点只写 XY
    // 20261006 ZJH 模式 1：θ_diag = +0.561705°、γ = −26.565051°
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{4, true}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal, 1), &vecOut) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.88311451709484, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, 5.767252829202693, 1e-9);
    // 20261006 ZJH 叠加尺寸差：F1=0.3、F2=−0.1 → +((41−40−0.3)−0.3)/2 = 0.2、+((20−20+0.1)+0.1)/2 = 0.1
    OffsetCompensationParam paramXY = diagParam(OffsetCoordType::MarkCoordDiagonal, 0);
    paramXY.size.bOffsetXYEnable = true;
    paramXY.size.dF1 = 0.3;
    paramXY.size.dF2 = -0.1;
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, paramXY, &vecOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.70939561851363, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 5.0404607169314035, 1e-9);
    // 20261006 ZJH S-NUM-03 / K-04：θ_diag 是 sfAngleLine2Line 原值（这里 −0.5617°），SignedNormMod180 的结果被丢弃
    double dDiag = 0.0;
    REQUIRE(diagonalAngleOffsetDeg(40.0, 20.0, 41.0, 20.0, 0, &dDiag) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDiag, -0.561705332566547, 1e-9);
}

TEST_CASE("S-OFS-03 对角补偿类型 4：旋转同类型 3（θ_diag+D），方向参考点 = 原始点绕同一中心只转 D（源码，R-041）；尺寸 / 模式 / 点数 / 2v2 方式 3–6 拒绝（X-03、D-106）") {
    std::vector<CoordPos> vecOut;  // 20261006 ZJH 输出
    AlignSolveParam solve;         // 20261006 ZJH 2v2 方式 0
    // 20261006 ZJH 模式 0：β 比类型 3 多 D=0.2° → −25.648891°
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal2, 0),
                                    &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.932676102301528, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 5.0379044341508195, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.069683287372015, 1e-9);
    // 20261006 ZJH 模式 1
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal2, 1),
                                    &vecOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, 5.767643056895548, 1e-9);
    // 20261006 ZJH D 取反：等价于 D=−0.2（旋转与方向都翻）——与手算的 D=−0.2 结果一致
    OffsetCompensationParam paramRevD = diagParam(OffsetCoordType::MarkCoordDiagonal2, 0);
    paramRevD.flags.bReverseD = true;
    OffsetCompensationParam paramNegD = diagParam(OffsetCoordType::MarkCoordDiagonal2, 0);
    paramNegD.cur.dD = -0.2;
    std::vector<CoordPos> vecNeg;  // 20261006 ZJH 手动取负的结果
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, paramRevD, &vecOut) == AlignStatus::Ok);
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, paramNegD, &vecNeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, vecNeg[0].vPos.dX, 1e-12);
    // 20261006 ZJH 拒绝：任一尺寸 ≤ 0、模式 2、2v2 方式 3/4/5/6（BV 算完返回 FALSE → −7）、点数不是 2（X-03 / D-106）
    OffsetCompensationParam paramBad = diagParam(OffsetCoordType::MarkCoordDiagonal, 0);
    paramBad.size.dTargetW2 = 0.0;
    CHECK(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, paramBad, &vecOut) == AlignStatus::InvalidArgument);
    CHECK(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal, 2), &vecOut) ==
          AlignStatus::InvalidArgument);
    for (int nMode : {3, 4, 5, 6}) {
        INFO("2v2 mode=", nMode);
        AlignSolveParam solveBad;  // 20261006 ZJH 2v2 方式 3–6
        solveBad.e2v2 = static_cast<Align2v2Mode>(nMode);
        CHECK(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solveBad, diagParam(OffsetCoordType::MarkCoordDiagonal, 0),
                                      &vecOut) == AlignStatus::InvalidArgument);
    }
    const std::vector<CoordPos> vec3 = {ptAt(0, 0), ptAt(1, 0), ptAt(0, 1)};
    CHECK(applyOffsetCompensation(vec3, AlignLayout{3, false}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal, 0), &vecOut) ==
          AlignStatus::InvalidArgument);
    CHECK(applyOffsetCompensation({ptAt(0, 0)}, AlignLayout{1, false}, solve, diagParam(OffsetCoordType::MarkCoordDiagonal2, 0), &vecOut) ==
          AlignStatus::InvalidArgument);
    // 20261006 ZJH 补偿全零：BV 不进总控，尺寸非法也不报错、原样输出
    OffsetCompensationParam paramZero = paramBad;
    paramZero.cur = OffsetEntry{};
    REQUIRE(applyOffsetCompensation(diagObjects(), AlignLayout{2, false}, solve, paramZero, &vecOut) == AlignStatus::Ok);
    CHECK(vecOut[0].dAngle == 1.5);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-OFS-07 八字
// ---------------------------------------------------------------------------

TEST_CASE("S-OFS-07 八字：ΔY=(d_T−d_O)/(2tanα8)，逆八字取反，α8 精确为 0 不补；对象沿产品角平移 (0,−ΔY)、角度清零") {
    EightShapeParam param;  // 20261006 ZJH 顺八字 30°
    param.bEnable = true;
    param.dAngleDeg = 30.0;
    double dDeltaY = 0.0;   // 20261006 ZJH 输出
    // 20261006 ZJH d_T = 40.2、d_O = 40.0 → 0.2 / (2·tan30°) = 0.173205
    REQUIRE(eightShapeDeltaY(40.2, 40.0, param, &dDeltaY) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeltaY, 0.1732050807568902, 1e-12);
    param.nMode = 1;  // 20261006 ZJH 逆八字
    REQUIRE(eightShapeDeltaY(40.2, 40.0, param, &dDeltaY) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDeltaY, -0.1732050807568902, 1e-12);
    param.nMode = 7;  // 20261006 ZJH BV 只判 ==0：其它值都按逆八字
    REQUIRE(eightShapeDeltaY(40.2, 40.0, param, &dDeltaY) == AlignStatus::Ok);
    CHECK(dDeltaY < 0.0);
    param.dAngleDeg = 0.0;  // 20261006 ZJH 角度为 0：不算
    REQUIRE(eightShapeDeltaY(40.2, 40.0, param, &dDeltaY) == AlignStatus::Ok);
    CHECK(dDeltaY == 0.0);
    param.dAngleDeg = 30.0;  // 20261006 ZJH 输入 NaN：BV 无防护，本库 NonFinite
    CHECK(eightShapeDeltaY(std::nan(""), 40.0, param, &dDeltaY) == AlignStatus::NonFinite);
    // 20261006 ZJH 两 Mark 距离：不分离 N=2、分离 N=4 / 8 取每侧前两点；分离 N=2（D-107）与其它位置数拒绝
    const std::vector<CoordPos> vecObj = {ptAt(-20.0, 5.0), ptAt(20.0, 5.5)};  // 20261006 ZJH 02 §2.6.7 对象
    double dDist = 0.0;                                                         // 20261006 ZJH 距离
    REQUIRE(eightShapeMarkDistance(vecObj, AlignLayout{2, false}, &dDist) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dDist, std::sqrt(40.0 * 40.0 + 0.25), 1e-12);
    CHECK(eightShapeMarkDistance(vecObj, AlignLayout{4, true}, &dDist) == AlignStatus::Ok);
    CHECK(eightShapeMarkDistance(vecObj, AlignLayout{8, true}, &dDist) == AlignStatus::Ok);
    CHECK(eightShapeMarkDistance(vecObj, AlignLayout{2, true}, &dDist) == AlignStatus::InvalidArgument);
    CHECK(eightShapeMarkDistance(vecObj, AlignLayout{3, false}, &dDist) == AlignStatus::InvalidArgument);
    CHECK(eightShapeMarkDistance({ptAt(0, 0)}, AlignLayout{2, false}, &dDist) == AlignStatus::InvalidArgument);
    // 20261006 ZJH 平移：产品角 α = ∠(P0→P1) = 0.716160°，每点 + R(α)(0, −0.173205)
    std::vector<CoordPos> vecIn = vecObj;  // 20261006 ZJH 输入（带角度与辅助点）
    vecIn[0].dAngle = 2.0;
    vecIn[0].arrAux[1] = Vec2{-20.0, 7.0};
    std::vector<CoordPos> vecOut;  // 20261006 ZJH 输出
    REQUIRE(applyEightShape(vecIn, AlignLayout{2, false}, AlignSolveParam{}, 0.1732050807568902, &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.997835105616307, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 4.826808449304511, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.002164894383693, 1e-9);
    CHECK(vecOut[0].dAngle == 0.0);  // 20261006 ZJH 新建点角度为 0
    const Vec2 vAuxShift = vecOut[0].arrAux[1] - Vec2{-20.0, 7.0};  // 20261006 ZJH 辅助点同样平移
    const Vec2 vMainShift = vecOut[0].vPos - Vec2{-20.0, 5.0};
    ALIGN_CHECK_NEAR(vAuxShift.dX, vMainShift.dX, 1e-12);
    // 20261006 ZJH ΔY 精确为 0：原样（角度保留）
    REQUIRE(applyEightShape(vecIn, AlignLayout{2, false}, AlignSolveParam{}, 0.0, &vecOut) == AlignStatus::Ok);
    CHECK(vecOut[0].dAngle == 2.0);
    // 20261006 ZJH 位姿求不出（方式 5 辅助线退化）：BV 用未初始化角，本库 Singular
    AlignSolveParam solve5;  // 20261006 ZJH 2v2 方式 5
    solve5.e2v2 = Align2v2Mode::AuxL12L1;
    CHECK(applyEightShape(vecObj, AlignLayout{2, false}, solve5, 0.1, &vecOut) == AlignStatus::Singular);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-OFS-08 目标固定补偿
// ---------------------------------------------------------------------------

TEST_CASE("S-OFS-08 目标固定补偿：求取 f=(ō−t̄, −θp)；应用 T'=R(f_D)T+f_XY 把标定时的目标搬回对象（往返 ±1e-9）；退回标定轴位 t'=t+s⊙(A_tar−Q)") {
    const double dAlpha = 1.2;       // 20261006 ZJH 目标坐标系相对对象坐标系的转角
    const Vec2 vT{3.0, -1.5};        // 20261006 ZJH 平移
    const std::vector<Vec2> vecObjPts = {{-20.0, 5.0}, {20.0, 5.5}};  // 20261006 ZJH 对象两点
    std::vector<CoordPos> vecObj;    // 20261006 ZJH 对象
    std::vector<CoordPos> vecTar;    // 20261006 ZJH 目标 = R(α)O + t（模拟两套相机的固定刚体关系）
    for (const Vec2& v : vecObjPts) {
        vecObj.push_back(ptAt(v.dX, v.dY));                            // 20261006 ZJH 对象点
        const Vec2 vTar = rotateDeg(v, dAlpha) + vT;                   // 20261006 ZJH 目标点
        vecTar.push_back(ptAt(vTar.dX, vTar.dY));
    }
    OffsetEntry fix;  // 20261006 ZJH 输出
    REQUIRE(computeTargetFixOffset(vecObj, vecTar, AlignLayout{4, true}, AlignSolveParam{}, PlatformType::XYD, &fix) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(fix.dD, -dAlpha, 1e-9);  // 20261006 ZJH −θp
    const Vec2 vExpect = -rotateDeg(vT, -dAlpha);  // 20261006 ZJH ō − mean(R(−α)T) = −R(−α)t
    ALIGN_CHECK_NEAR(fix.dX, vExpect.dX, 1e-9);
    ALIGN_CHECK_NEAR(fix.dY, vExpect.dY, 1e-9);
    // 20261006 ZJH 应用：目标点（含辅助点）搬回对象、角度不动
    vecTar[0].arrAux[0] = rotateDeg(Vec2{-21.0, 5.0}, dAlpha) + vT;
    vecTar[0].dAngle = 3.0;
    const std::vector<CoordPos> vecBack = applyTargetFixOffset(vecTar, true, false, fix);
    REQUIRE(vecBack.size() == 2u);
    ALIGN_CHECK_NEAR(vecBack[0].vPos.dX, -20.0, 1e-9);
    ALIGN_CHECK_NEAR(vecBack[1].vPos.dY, 5.5, 1e-9);
    ALIGN_CHECK_NEAR(vecBack[0].arrAux[0].dX, -21.0, 1e-9);
    CHECK(vecBack[0].dAngle == 3.0);
    // 20261006 ZJH 未开启、内部基准、组全零：原样
    CHECK(applyTargetFixOffset(vecTar, false, false, fix)[0].vPos.dX == vecTar[0].vPos.dX);
    CHECK(applyTargetFixOffset(vecTar, true, true, fix)[0].vPos.dX == vecTar[0].vPos.dX);
    CHECK(applyTargetFixOffset(vecTar, true, false, OffsetEntry{})[0].vPos.dX == vecTar[0].vPos.dX);
    // 20261006 ZJH 只角度非零也要做（三分量任一非零）
    const std::vector<CoordPos> vecRot = applyTargetFixOffset(vecTar, true, false, OffsetEntry{0.0, 0.0, 90.0});
    ALIGN_CHECK_NEAR(vecRot[0].vPos.dX, -vecTar[0].vPos.dY, 1e-9);
    // 20261006 ZJH 不分离、点数不足、非 XYD：拒绝
    CHECK(computeTargetFixOffset(vecObj, vecTar, AlignLayout{2, false}, AlignSolveParam{}, PlatformType::XYD, &fix) ==
          AlignStatus::InvalidArgument);
    CHECK(computeTargetFixOffset({vecObj[0]}, vecTar, AlignLayout{4, true}, AlignSolveParam{}, PlatformType::XYD, &fix) ==
          AlignStatus::InvalidArgument);
    CHECK(computeTargetFixOffset(vecObj, vecTar, AlignLayout{4, true}, AlignSolveParam{}, PlatformType::XYPD, &fix) ==
          AlignStatus::NotSupported);
    // 20261006 ZJH 退回目标标定轴位：s=(+1,−1)、A_tar=(103,48)、Q=(100,50)、T=(1,1) → (1+3, 1+2) = (4,3)（与 S-PIX-06 同组数）
    CoordPos posT = ptAt(1.0, 1.0);
    posT.arrAux[2] = Vec2{2.0, 2.0};
    const CoordPos posBack = targetFixOffsetSourcePoint(posT, Axis3{103.0, 48.0, 0.0}, Axis3{100.0, 50.0, 0.0}, AxisSign{1, -1, -1});
    CHECK(posBack.vPos.dX == 4.0);
    CHECK(posBack.vPos.dY == 3.0);
    CHECK(posBack.arrAux[2].dX == 5.0);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-OFS-09 分区域补偿
// ---------------------------------------------------------------------------

TEST_CASE("S-OFS-09 07-R-31 分区域补偿：2 行 3 列、点落在第 1 行第 2 列 → 区号 5；不在任何格 → 0；行×列>25 拒绝；仅启用、不分离、N=2") {
    AlignOffsetByArea cfg;   // 20261006 ZJH 起点 (10,10)、300×200、2 行 3 列 → 格 100×100
    cfg.bEnable = true;
    cfg.nRows = 2;
    cfg.nCols = 3;
    cfg.dHeight = 200.0;
    int nIndex = -1;         // 20261006 ZJH 输出
    REQUIRE(regionOffsetIndex(cfg, Vec2{250.0, 150.0}, &nIndex) == AlignStatus::Ok);
    CHECK(nIndex == 5);      // 20261006 ZJH 1 × 3 + 2
    REQUIRE(regionOffsetIndex(cfg, Vec2{60.0, 60.0}, &nIndex) == AlignStatus::Ok);
    CHECK(nIndex == 0);
    REQUIRE(regionOffsetIndex(cfg, Vec2{150.0, 190.0}, &nIndex) == AlignStatus::Ok);
    CHECK(nIndex == 4);
    // 20261006 ZJH 公共边界（x=110）按闭区间归序号小的格（推断 R-042）
    REQUIRE(regionOffsetIndex(cfg, Vec2{110.0, 60.0}, &nIndex) == AlignStatus::Ok);
    CHECK(nIndex == 0);
    // 20261006 ZJH 不在任何格：BV 返回 0（选用第 1 组）
    REQUIRE(regionOffsetIndex(cfg, Vec2{500.0, 500.0}, &nIndex) == AlignStatus::Ok);
    CHECK(nIndex == 0);
    // 20261006 ZJH 中点用两个 Mark 的图像坐标
    const Vec2 vMid = regionOffsetMidpoint(ptAt(200.0, 140.0), ptAt(300.0, 160.0));
    CHECK(vMid.dX == 250.0);
    CHECK(vMid.dY == 150.0);
    // 20261006 ZJH 配置校验：行×列 = 30 > 25、行 0、非有限
    AlignOffsetByArea cfgBad = cfg;
    cfgBad.nRows = 5;
    cfgBad.nCols = 6;
    CHECK(validateRegionOffsetConfig(cfgBad) == AlignStatus::InvalidArgument);
    CHECK(regionOffsetIndex(cfgBad, vMid, &nIndex) == AlignStatus::InvalidArgument);
    cfgBad.nCols = 5;  // 20261006 ZJH 25 恰好允许
    CHECK(validateRegionOffsetConfig(cfgBad) == AlignStatus::Ok);
    cfgBad.nRows = 0;
    CHECK(validateRegionOffsetConfig(cfgBad) == AlignStatus::InvalidArgument);
    cfgBad = cfg;
    cfgBad.dWidth = std::nan("");
    CHECK(validateRegionOffsetConfig(cfgBad) == AlignStatus::InvalidArgument);
    // 20261006 ZJH 生效条件：启用 ∧ 不分离 ∧ N=2 ∧ 来源 0/1
    CHECK(isRegionOffsetApplicable(cfg, AlignLayout{2, false}));
    CHECK_FALSE(isRegionOffsetApplicable(cfg, AlignLayout{4, true}));
    CHECK_FALSE(isRegionOffsetApplicable(cfg, AlignLayout{3, false}));
    cfg.nSearchType = 2;
    CHECK_FALSE(isRegionOffsetApplicable(cfg, AlignLayout{2, false}));
    cfg.nSearchType = 1;
    cfg.bEnable = false;
    CHECK_FALSE(isRegionOffsetApplicable(cfg, AlignLayout{2, false}));
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-ITR-07 居中基准
// ---------------------------------------------------------------------------

TEST_CASE("S-ITR-07 居中基准：十字 = (W/2, H/2)、角 0；FAAL/FAAC 取 C、FACO/FALG 取 O；内部基准下用基准补偿、目标补偿与固定补偿不做") {
    const CoordPos posCross = crossBenchImagePoint(1281, 1024);  // 20261006 ZJH 奇数宽
    CHECK(posCross.vPos.dX == 640.5);
    CHECK(posCross.vPos.dY == 512.0);
    CHECK(posCross.dAngle == 0.0);
    AlignOutputs out;                                // 20261006 ZJH 四个输出量
    out.posePlatformDisplay = Pose{1.0, 2.0, 3.0};   // 20261006 ZJH C
    out.posePlatformMotion = Pose{-1.0, -2.0, -3.0};  // 20261006 ZJH O
    CHECK(selectBenchOffset(out, BenchOffsetSource::PlatformDisplay).dX == 1.0);
    CHECK(selectBenchOffset(out, BenchOffsetSource::PlatformMotion).dDeg == -3.0);
    // 20261006 ZJH 内部基准下：补偿只看基准组（当前组 9 不参与）、目标补偿与固定补偿原样
    OffsetCompensationParam ocp;          // 20261006 ZJH 内部基准
    ocp.bInnerAlignBench = true;
    ocp.cur = OffsetEntry{9.0, 9.0, 9.0};
    ocp.bench = OffsetEntry{0.1, -0.05, 0.2};
    std::vector<CoordPos> vecOut;          // 20261006 ZJH 输出
    REQUIRE(applyOffsetCompensation({ptAt(-20.0, 5.0), ptAt(20.0, 5.5)}, AlignLayout{2, false}, AlignSolveParam{}, ocp, &vecOut) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.89822, 1e-5);  // 20261006 ZJH 02 §2.6.7 同值（按 Mark 坐标系、用基准组）
    const std::vector<CoordPos> vecTar = {ptAt(1.0, 1.0)};
    CHECK(applyTargetOffsetToTargets(vecTar, true, true, 0.5, 0.5)[0].vPos.dX == 1.0);
    CHECK(applyTargetFixOffset(vecTar, true, true, OffsetEntry{1.0, 1.0, 1.0})[0].vPos.dX == 1.0);
}

// ---------------------------------------------------------------------------
// 20261006 ZJH S-NUM-09 / S-NUM-10
// ---------------------------------------------------------------------------

TEST_CASE("S-NUM-09 scRect 像素化：x=10.5、w=3.2 → Left=11、Right=14、宽=3（两端各自取整后相减，不是 round(w)）") {
    PixelRect rect;  // 20261006 ZJH 输出
    REQUIRE(pixelizeRect(10.5, 2.4, 3.2, 5.0, &rect) == AlignStatus::Ok);
    CHECK(rect.nLeft == 11);
    CHECK(rect.nRight == 14);
    CHECK(rect.width() == 3);
    CHECK(rect.nTop == 2);     // 20261006 ZJH ⌊2.9⌋
    CHECK(rect.nBottom == 7);  // 20261006 ZJH ⌊7.9⌋
    CHECK(rect.height() == 5);
    // 20261006 ZJH 负坐标：⌊−0.5+0.5⌋=0、⌊−1.5+0.5⌋=−1（floor 不是向零截断）
    REQUIRE(pixelizeRect(-0.5, -1.5, 1.0, 1.0, &rect) == AlignStatus::Ok);
    CHECK(rect.nLeft == 0);
    CHECK(rect.nTop == -1);
    // 20261006 ZJH 非有限 / 超出 32 位 / 输出空
    CHECK(pixelizeRect(std::nan(""), 0.0, 1.0, 1.0, &rect) == AlignStatus::NonFinite);
    CHECK(pixelizeRect(3e9, 0.0, 1.0, 1.0, &rect) == AlignStatus::OutOfRange);
    CHECK(pixelizeRect(0.0, 0.0, 1.0, 1.0, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-NUM-10 仿射矩形 skew 约定（推断 R-040）：skew=0 时 y 边在下方；位置虚拟四种模式互为逆运算、补出的点与产品尺寸构成同一矩形（±1e-9）") {
    // 20261006 ZJH 约定本身：x 边 0°、skew 0 → Py=(0,5)、Popp=(10,5)；skew 180° → Py=(0,−5)
    AffineRectCorners c = affineRectFromCornerPo(Vec2{0.0, 0.0}, 10.0, 5.0, 0.0, 0.0);
    ALIGN_CHECK_NEAR(c.vPy.dY, 5.0, 1e-12);
    ALIGN_CHECK_NEAR(c.vPopp.dX, 10.0, 1e-12);
    c = affineRectFromCornerPo(Vec2{0.0, 0.0}, 10.0, 5.0, 0.0, 180.0);
    ALIGN_CHECK_NEAR(c.vPy.dY, -5.0, 1e-12);
    // 20261006 ZJH 转 3° 的 40×20 矩形（q0 左上、q1 右上、q2 左下、q3 右下）
    const std::array<Vec2, 4> arrTruth = {Vec2{100.0, 50.0}, Vec2{139.94518139018294, 52.09343824971776}, Vec2{98.95328087514112, 69.97259069509147},
                                          Vec2{138.89846226532407, 72.06602894480923}};
    const int arrKnownA[4] = {0, 2, 0, 1};  // 20261006 ZJH 各模式拍到的第一个点
    const int arrKnownB[4] = {1, 3, 2, 3};  // 20261006 ZJH 各模式拍到的第二个点
    for (int nMode = 0; nMode <= 3; ++nMode) {
        INFO("virtual mode=", nMode);
        std::array<Vec2, 4> arrQuad{};  // 20261006 ZJH 只放拍到的两个点
        arrQuad[static_cast<std::size_t>(arrKnownA[nMode])] = arrTruth[static_cast<std::size_t>(arrKnownA[nMode])];
        arrQuad[static_cast<std::size_t>(arrKnownB[nMode])] = arrTruth[static_cast<std::size_t>(arrKnownB[nMode])];
        REQUIRE(completeVirtualCorners(nMode, 40.0, 20.0, &arrQuad) == AlignStatus::Ok);
        for (std::size_t i = 0; i < 4u; ++i) {
            ALIGN_CHECK_NEAR(arrQuad[i].dX, arrTruth[i].dX, 1e-9);
            ALIGN_CHECK_NEAR(arrQuad[i].dY, arrTruth[i].dY, 1e-9);
        }
    }
    // 20261006 ZJH x 边转角折叠（照抄）：模式 0 上边 100° → SN90 = −80°，补出的点落到另一侧：q2=(19.696,3.473)、q3=(26.642,−35.919)
    std::array<Vec2, 4> arrFold{};
    arrFold[1] = Vec2{-6.945927106677212, 39.39231012048832};
    REQUIRE(completeVirtualCorners(0, 40.0, 20.0, &arrFold) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(arrFold[2].dX, 19.69615506024416, 1e-9);
    ALIGN_CHECK_NEAR(arrFold[3].dY, -35.91934656714971, 1e-9);
    // 20261006 ZJH 非法：模式 4（BV 两处用法不一致，交调用方）、尺寸 ≤ 0、输出空
    std::array<Vec2, 4> arrBad{};
    CHECK(completeVirtualCorners(4, 40.0, 20.0, &arrBad) == AlignStatus::InvalidArgument);
    CHECK(completeVirtualCorners(0, 40.0, 0.0, &arrBad) == AlignStatus::InvalidArgument);
    CHECK(completeVirtualCorners(0, 40.0, 20.0, nullptr) == AlignStatus::InvalidArgument);
}
