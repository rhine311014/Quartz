// 20261012 ZJH Q9a-T1 机械手构型（StageKind::Robot）的正逆解、工作范围、轴信息与参数校验
// （设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.1、裁定 Q9a-R1 / R2）。
// 平面机械手在平台坐标里就是一台 XYθ：控制器 (X, Y, Rz) = sign ⊙ 平台 (x, y, d)；下发目标核工作范围（TCP 到基座的平面距离），读数来的位姿不核。
// 用例名一律 ASCII 前缀（过滤用 -sf=*TestAlignStageRobot*）
#include <doctest/doctest.h>
#include "AlignStage.h"   // 被测

#include <cmath>    // std::fabs、std::nan
#include <limits>   // 非有限数

using namespace quartz::align;

namespace {

// 20261012 ZJH 缺省机械手平台：轴向 (+1, −1, −1)、基座在控制器原点、工作范围 0–600 mm
StageParam robotStage() {
    StageParam p;                  // 20261012 ZJH 物理平台参数
    p.eKind = StageKind::Robot;    // 20261012 ZJH 机械手
    return p;                      // 20261012 ZJH 交回
}

// 20261012 ZJH 两个小量逐位相等之外的近似（doctest::Approx 对小量太宽，这里用显式门限）
bool near(double dA, double dB) { return std::fabs(dA - dB) < 1e-12; }

}   // namespace

TEST_CASE("Q9a-T1 robot stage: defaults; inverse is sign times pose (controller X, Y, Rz); forward undoes it; another sign works the same way") {
    const StageParam p = robotStage();
    CHECK(p.robot.sign.nX == 1);
    CHECK(p.robot.sign.nY == -1);
    CHECK(p.robot.sign.nD == -1);
    CHECK(p.robot.vBase.dX == 0.0);
    CHECK(p.robot.dRMin == 0.0);
    CHECK(p.robot.dRMax == 600.0);
    CHECK(validateStageParam(p) == AlignStatus::Ok);
    AxisVec axes;   // 20261012 ZJH 控制器 X / Y / Rz
    REQUIRE(stageInverse(p, Pose{120.0, 35.5, 2.25}, &axes) == AlignStatus::Ok);
    CHECK(axes.nCount == 3);
    CHECK(axes.arrV[0] == 120.0);
    CHECK(axes.arrV[1] == -35.5);   // 20261012 ZJH 平台 Y 向下 = 控制器 −Y
    CHECK(axes.arrV[2] == -2.25);   // 20261012 ZJH 平台顺时针 = 控制器 Rz 负向
    Pose back;   // 20261012 ZJH 正解回来
    REQUIRE(stageForward(p, axes, &back) == AlignStatus::Ok);
    CHECK(back.dX == 120.0);
    CHECK(back.dY == 35.5);
    CHECK(back.dDeg == 2.25);
    StageParam q = p;   // 20261012 ZJH 换一组轴向
    q.robot.sign = AxisSign{-1, 1, 1};
    REQUIRE(stageInverse(q, Pose{120.0, 35.5, 2.25}, &axes) == AlignStatus::Ok);
    CHECK(axes.arrV[0] == -120.0);
    CHECK(axes.arrV[1] == 35.5);
    CHECK(axes.arrV[2] == 2.25);
    REQUIRE(stageForward(q, axes, &back) == AlignStatus::Ok);
    CHECK(back.dX == 120.0);
    CHECK(back.dY == 35.5);
    CHECK(back.dDeg == 2.25);
    // 20261012 ZJH 轴增量是线性的：sign ⊙ Δ
    AxisVec inc;
    REQUIRE(stageIncrement(p, Pose{200.0, 10.0, 1.0}, Pose{0.5, -0.25, 0.1}, &inc) == AlignStatus::Ok);
    CHECK(inc.nCount == 3);
    CHECK(near(inc.arrV[0], 0.5));
    CHECK(near(inc.arrV[1], 0.25));
    CHECK(near(inc.arrV[2], -0.1));
}

TEST_CASE("Q9a-T1 robot stage: axis info is X / Y / Rz; Rz is the only angle axis; only X runs along X") {
    const StageParam p = robotStage();
    CHECK(stageAxisCount(p) == 3);
    CHECK(stageAxisName(p, 0) == "X");
    CHECK(stageAxisName(p, 1) == "Y");
    CHECK(stageAxisName(p, 2) == "Rz");
    CHECK(stageAxisName(p, 3).empty());
    CHECK_FALSE(stageAxisIsAngle(p, 0));
    CHECK_FALSE(stageAxisIsAngle(p, 1));
    CHECK(stageAxisIsAngle(p, 2));
    CHECK(stageAxisAlongX(p, 0));
    CHECK_FALSE(stageAxisAlongX(p, 1));
    CHECK_FALSE(stageAxisAlongX(p, 2));
}

TEST_CASE("Q9a-T1 robot stage: the working range is checked on targets (both edges inclusive, base given in controller coordinates); poses read back with slack are not checked") {
    StageParam p = robotStage();
    p.robot.vBase = Vec2{100.0, -50.0};   // 20261012 ZJH 基座在控制器 (100, −50)
    p.robot.dRMin = 150.0;
    p.robot.dRMax = 500.0;
    AxisVec axes;
    // 20261012 ZJH 平台 (600, 50) → 控制器 (600, −50)：离基座正好 500（外边界算够得着）
    CHECK(robotReachMm(p.robot, Pose{600.0, 50.0, 0.0}) == 500.0);
    CHECK(stageInverse(p, Pose{600.0, 50.0, 0.0}, &axes) == AlignStatus::Ok);
    CHECK(stageInverse(p, Pose{600.001, 50.0, 0.0}, &axes) == AlignStatus::OutOfRange);
    // 20261012 ZJH 平台 (250, 50) → 控制器 (250, −50)：离基座正好 150（内边界算够得着）
    CHECK(stageInverse(p, Pose{250.0, 50.0, 0.0}, &axes) == AlignStatus::Ok);
    CHECK(stageInverse(p, Pose{249.999, 50.0, 0.0}, &axes) == AlignStatus::OutOfRange);
    // 20261012 ZJH 够不着不写输出
    AxisVec keep;   // 20261012 ZJH 哨兵
    keep.nCount = 7;
    CHECK(stageInverse(p, Pose{0.0, 0.0, 0.0}, &keep) == AlignStatus::OutOfRange);   // 20261012 ZJH 离基座 hypot(100, 50) ≈ 111.8 < 150
    CHECK(keep.nCount == 7);
    // 20261012 ZJH 读数来的位姿（带余量）不核：机械手自己就在那里
    REQUIRE(stageInverse(p, Pose{0.0, 0.0, 0.0}, &axes, kStageReadSlackDeg) == AlignStatus::Ok);
    CHECK(axes.arrV[0] == 0.0);
    // 20261012 ZJH 正解不核工作范围
    AxisVec far;   // 20261012 ZJH 远处的读数
    far.nCount = 3;
    far.arrV = {5000.0, 0.0, 0.0, 0.0};
    Pose pose;
    CHECK(stageForward(p, far, &pose) == AlignStatus::Ok);
    CHECK(pose.dX == 5000.0);
}

TEST_CASE("Q9a-T1 robot stage: parameter validation names the issue (sign per axis, base, range); a bad parameter blocks both directions") {
    int nBad = 99;                                           // 20261012 ZJH 问题轴
    StageParamIssue eIssue = StageParamIssue::None;          // 20261012 ZJH 问题种类
    StageParam p = robotStage();
    p.robot.sign.nY = 0;                                     // 20261012 ZJH Y 轴向不是 ±1
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(nBad == 1);
    CHECK(eIssue == StageParamIssue::Sigma);
    p = robotStage();
    p.robot.sign.nD = 2;                                     // 20261012 ZJH Rz 轴向不是 ±1
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(nBad == 2);
    CHECK(eIssue == StageParamIssue::Sigma);
    p = robotStage();
    p.robot.vBase.dX = std::numeric_limits<double>::quiet_NaN();   // 20261012 ZJH 基座不是有限数
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(nBad == -1);
    CHECK(eIssue == StageParamIssue::RobotBase);
    p = robotStage();
    p.robot.vBase.dY = 100000.5;                             // 20261012 ZJH 基座超出 ±100000
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(eIssue == StageParamIssue::RobotBase);
    p = robotStage();
    p.robot.vBase = Vec2{-100000.0, 100000.0};               // 20261012 ZJH 边界上算合法
    CHECK(validateStageParam(p) == AlignStatus::Ok);
    p = robotStage();
    p.robot.dRMin = 600.0;                                   // 20261012 ZJH 内半径 = 外半径
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(eIssue == StageParamIssue::RobotRange);
    p = robotStage();
    p.robot.dRMin = -1.0;                                    // 20261012 ZJH 内半径为负
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(eIssue == StageParamIssue::RobotRange);
    p = robotStage();
    p.robot.dRMax = 5000.001;                                // 20261012 ZJH 外半径超上限
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(eIssue == StageParamIssue::RobotRange);
    p = robotStage();
    p.robot.dRMax = std::numeric_limits<double>::quiet_NaN();   // 20261012 ZJH 外半径不是有限数
    CHECK(validateStageParam(p, &nBad, &eIssue) == AlignStatus::InvalidArgument);
    CHECK(eIssue == StageParamIssue::RobotRange);
    p = robotStage();
    p.robot.dRMax = 5000.0;                                  // 20261012 ZJH 上限本身合法
    CHECK(validateStageParam(p) == AlignStatus::Ok);
    // 20261012 ZJH 参数坏了：正逆解都不做
    p = robotStage();
    p.robot.dRMin = 700.0;
    AxisVec axes;
    CHECK(stageInverse(p, Pose{650.0, 0.0, 0.0}, &axes) == AlignStatus::InvalidArgument);
    AxisVec read;   // 20261012 ZJH 读数
    read.nCount = 3;
    Pose pose;
    CHECK(stageForward(p, read, &pose) == AlignStatus::InvalidArgument);
}
