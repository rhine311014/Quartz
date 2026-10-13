// 20261005 ZJH BetterVision 对位复刻 P1-1：平台标定数学的规格用例（S-CAL-01、03…11、13）。
// 数值取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.3 与 10 章 §3.2；出厂样例（WS0/JobCalibs/001）的
// 12 个走位像点、存档 H 与 B 见 AlignTestSupport.h（出处 BV 的 Bin/x64/VSConfig/WS0/JobCalibs/001/CalibMoveImagePos.xml
// 与 JobCalib.xml，测试运行时不读 BV 目录）
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR、出厂样例标定数据（全部对位用例共用一份）
#include "AlignAngle.h"
#include "AlignCalib.h"
#include "AlignHomography.h"
#include "AlignPixelToPlatform.h"   // 20261014 ZJH Q10b-T2 imageToPlatform / axisDeltaToPlatformXY：随动标定的反投影核对
#include <algorithm>  // std::max
#include <cmath>      // std::fabs / std::nan
#include <cstddef>    // std::size_t / std::ptrdiff_t
#include <vector>     // std::vector

using namespace quartz::align;
using namespace quartz::align::testsupport;

namespace {

// 20261005 ZJH 出厂样例的标定结果（评价 / 诊断用）：槽 0（存档 H、m、B、Valid）+ 12 点存档
CalibInfo sampleCalibInfo() {
    CalibInfo info = sampleSlot0();                   // 20261005 ZJH 槽 0 的基本字段
    const std::vector<Vec2> vecImg = sampleImages();  // 20261005 ZJH 12 点
    // 20261005 ZJH 拷进存档数组（两边都是 12 个，双重上界防越界）
    for (std::size_t k = 0; k < vecImg.size() && k < info.arrObjectImg.size(); ++k) {
        info.arrObjectImg[k] = vecImg[k];  // 20261005 ZJH 逐点
    }
    return info;  // 20261005 ZJH 返回
}

// 20261005 ZJH 轴位逐分量比较
void checkAxis(const Axis3& axisActual, const Axis3& axisExpected, double dTol) {
    ALIGN_CHECK_NEAR(axisActual.dX, axisExpected.dX, dTol);  // 20261005 ZJH X
    ALIGN_CHECK_NEAR(axisActual.dY, axisExpected.dY, dTol);  // 20261005 ZJH Y
    ALIGN_CHECK_NEAR(axisActual.dD, axisExpected.dD, dTol);  // 20261005 ZJH D
}

}  // namespace

TEST_CASE("S-CAL-01 标定参数：数据层缺省 0.2/0.2/0.5°、求精 0.5°×3、延时 100 ms；步长与求精角只收非负；H 自由度 0..3 以外按 eAuto") {
    CalibParam param;  // 20261005 ZJH 缺省构造
    CHECK(param.poseStep.dX == 0.2);
    CHECK(param.poseStep.dY == 0.2);
    CHECK(param.poseStep.dDeg == 0.5);
    CHECK(param.dRefineMoveDeg == 0.5);
    CHECK(param.nRefineTimes == 3);
    CHECK(param.nSearchDelayMs == 100);
    CHECK(param.nEnableDisCor == 0);
    CHECK(param.dTileX == 1.0);
    CHECK(param.dTileY == 1.0);
    CHECK(param.bOutPoints == false);
    CHECK(param.nThre == 16);
    CHECK(param.eMarkPattern == CalibMarkPatternMode::Traditional);
    CHECK(validateCalibParam(param) == AlignStatus::Ok);
    // 20261005 ZJH 0 是合法值（方向由算法决定，只拒负数）
    CalibParam paramZero = param;
    paramZero.poseStep = Pose{0.0, 0.0, 0.0};
    CHECK(validateCalibParam(paramZero) == AlignStatus::Ok);
    // 20261005 ZJH 逐项改成负数都要拒
    CalibParam paramBad = param;
    paramBad.poseStep.dX = -0.1;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad = param;
    paramBad.poseStep.dY = -0.1;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad = param;
    paramBad.poseStep.dDeg = -0.5;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad = param;
    paramBad.dRefineMoveDeg = -0.5;  // 20261005 ZJH K-15：负求精角会让 |sin| 分母方向反
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    // 20261005 ZJH 求精角另有上界 < 180°：180° 时分母 2|sin| 约 2.4e-16、>180° 时方向反（BV 不拦，【修】）
    paramBad = param;
    paramBad.dRefineMoveDeg = 180.0;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad.dRefineMoveDeg = 270.0;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad.dRefineMoveDeg = 179.9;  // 20261005 ZJH 上界以内仍合法
    CHECK(validateCalibParam(paramBad) == AlignStatus::Ok);
    paramBad.dRefineMoveDeg = 0.0;    // 20261005 ZJH 0 合法（数据层只收非负；真求精时由求精入口拒绝）
    CHECK(validateCalibParam(paramBad) == AlignStatus::Ok);
    paramBad = param;
    paramBad.nRefineTimes = -1;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad = param;
    paramBad.nSearchDelayMs = -1;
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    paramBad = param;
    paramBad.poseStep.dX = std::nan("");  // 20261005 ZJH NaN 也拒
    CHECK(validateCalibParam(paramBad) == AlignStatus::InvalidArgument);
    // 20261005 ZJH H 自由度清洗：0..3 原样，其余（含 4 镜像相似）改 Auto 并标记
    for (int nDof = 0; nDof <= 3; ++nDof) {
        bool bWrong = true;  // 20261005 ZJH 预置相反值，确认函数真的写了
        CHECK(sanitizeHomographyDof(nDof, &bWrong) == static_cast<HomographyDof>(nDof));
        CHECK(bWrong == false);
    }
    const int arrBad[] = {4, -1, 5, 99};  // 20261005 ZJH 越界值
    for (const int nDof : arrBad) {
        bool bWrong = false;  // 20261005 ZJH 预置相反值
        INFO("dof=", nDof);
        CHECK(sanitizeHomographyDof(nDof, &bWrong) == HomographyDof::Auto);
        CHECK(bWrong == true);
    }
    CHECK(sanitizeHomographyDof(7, nullptr) == HomographyDof::Auto);  // 20261005 ZJH 输出指针可空
}

TEST_CASE("S-CAL-03 走位预处理顺序（乘 s → 直线驱动 → 取反）与 12 个绝对轴位：基准 (100,50,0)、步长 (5,5,8°) → (100,50,0)(105,45,0)…(100,50,−8)(100,50,8)(100,50,0)") {
    PlatformParam plat;     // 20261005 ZJH XYD、s=(+1,−1,−1)、直接驱动
    CalibParam param;       // 20261005 ZJH 标定参数
    param.poseStep = Pose{5.0, 5.0, 8.0};
    CalibMoveOption opt;    // 20261005 ZJH 绝对量、不取反
    std::vector<Axis3> vecPos;  // 20261005 ZJH 输出
    REQUIRE(generateCalibMovePositions(Axis3{100.0, 50.0, 0.0}, param, plat, opt, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 12u);  // 20261005 ZJH S-CAL-02：XYD 九点共 12 次 MMVA
    const Axis3 arrExpected[12] = {{100, 50, 0}, {105, 45, 0}, {105, 50, 0}, {105, 55, 0}, {100, 55, 0}, {95, 55, 0},
                                   {95, 50, 0},  {95, 45, 0},  {100, 45, 0}, {100, 50, -8}, {100, 50, 8}, {100, 50, 0}};
    // 20261005 ZJH 逐项相等
    for (std::size_t k = 0; k < 12; ++k) {
        INFO("k=", k);
        checkAxis(vecPos[k], arrExpected[k], 1e-12);
    }
    // 20261005 ZJH 顺序验证：滑动型直线驱动 + D 取反。先换算后取反得 −(L[sin(θ0−0.5°)−sinθ0]) = +0.868660；
    // 若先取反后换算会得 L[sin(θ0+0.5°)−sinθ0] = 0.867899，两者可区分
    PlatformParam platLine = plat;
    platLine.eDDrive = DDriveType::Line;
    platLine.eDLine = DDriveLineType::Shift;
    platLine.dRotationLength = 100.0;
    CalibParam paramSmall = param;
    paramSmall.poseStep.dDeg = 0.5;
    CalibMoveOption optFlip;
    optFlip.bChangeD = true;
    REQUIRE(generateCalibMovePositions(Axis3{0.0, 0.0, 10.0}, paramSmall, platLine, optFlip, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 12u);
    ALIGN_CHECK_NEAR(vecPos[9].dD, 10.0 + 0.868660088, 1e-6);   // 20261005 ZJH D+
    ALIGN_CHECK_NEAR(vecPos[10].dD, 10.0 - 0.868660088, 1e-6);  // 20261005 ZJH D−
    // 20261005 ZJH X/Y 取反只翻走位
    CalibMoveOption optXY;
    optXY.bChangeX = true;
    optXY.bChangeY = true;
    REQUIRE(generateCalibMovePositions(Axis3{100.0, 50.0, 0.0}, param, plat, optXY, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 12u);
    checkAxis(vecPos[1], Axis3{95.0, 55.0, 0.0}, 1e-12);  // 20261005 ZJH (+δx,+δy) 变成 (−5,+5)
    // 20261005 ZJH 非 XYD 与相机 ShareX 都不支持（BV ShareX 返回空）
    PlatformParam platXy = plat;
    platXy.eType = PlatformType::XY;
    CHECK(generateCalibMovePositions(Axis3{}, param, platXy, opt, &vecPos) == AlignStatus::NotSupported);
    PlatformParam platShare = plat;
    platShare.eCam = CamPlatformType::ShareX;
    CHECK(generateCalibMovePositions(Axis3{}, param, platShare, opt, &vecPos) == AlignStatus::NotSupported);
    CHECK(generateCalibMovePositions(Axis3{}, param, plat, opt, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-CAL-04 直线驱动走位（K-02）：L=100、D0=10、Δθ=0.5° → 滑动型 δd=0.867899、固定型 0.882184；滑动型 D+=10.867899、D−=9.132101") {
    PlatformParam plat;                      // 20261005 ZJH 直线驱动平台
    plat.eDDrive = DDriveType::Line;
    plat.dRotationLength = 100.0;
    plat.sign.nD = 1;  // 20261005 ZJH 规格例 D+ 为 10.867899，即 s_D=+1（缺省 −1 时 D+ 在负方向）
    double dOut = 0.0;  // 20261005 ZJH 换算结果
    plat.eDLine = DDriveLineType::Shift;
    REQUIRE(lineDriveDelta(0.5, 10.0, plat, &dOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dOut, 0.867899, 1e-6);  // 20261005 ZJH 滑动型
    plat.eDLine = DDriveLineType::Fixed;
    REQUIRE(lineDriveDelta(0.5, 10.0, plat, &dOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dOut, 0.882184, 1e-6);  // 20261005 ZJH 固定型
    // 20261005 ZJH S-OUT-04 同一公式的另一组样例：L=100、D0=0、Δθ=1° → 固定 1.74551、滑动 1.74524
    REQUIRE(lineDriveDelta(1.0, 0.0, plat, &dOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dOut, 1.74551, 1e-5);
    plat.eDLine = DDriveLineType::Shift;
    REQUIRE(lineDriveDelta(1.0, 0.0, plat, &dOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dOut, 1.74524, 1e-5);
    // 20261005 ZJH 走位里 D− 用 D0 − δd(+Δθ)，不是按 −Δθ 重算的 D0 + δd(−Δθ) = 9.131340
    CalibParam param;
    param.poseStep = Pose{5.0, 5.0, 0.5};
    std::vector<Axis3> vecPos;  // 20261005 ZJH 输出
    REQUIRE(generateCalibMovePositions(Axis3{0.0, 0.0, 10.0}, param, plat, CalibMoveOption{}, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 12u);
    ALIGN_CHECK_NEAR(vecPos[9].dD, 10.867899, 1e-6);
    ALIGN_CHECK_NEAR(vecPos[10].dD, 9.132101, 1e-6);
    CHECK(std::fabs(vecPos[10].dD - 9.131340) > 5e-4);  // 20261005 ZJH 与「重算」的结果明显不同
    // 20261005 ZJH 直接驱动、臂长 ≤ DBL_EPSILON：原样给角度（L≤ε 时 ΔD=Δθ）
    PlatformParam platDirect;
    REQUIRE(lineDriveDelta(0.5, 10.0, platDirect, &dOut) == AlignStatus::Ok);
    CHECK(dOut == 0.5);
    PlatformParam platZeroL = plat;
    platZeroL.dRotationLength = 0.0;
    REQUIRE(lineDriveDelta(0.5, 10.0, platZeroL, &dOut) == AlignStatus::Ok);
    CHECK(dOut == 0.5);
    // 20261005 ZJH X-05【修】：滑动型 |D0/L|>1 时 asin 无定义（BV 下发 NaN），固定型过 90° 时 tan 发散
    CHECK(lineDriveDelta(0.5, 150.0, plat, &dOut) == AlignStatus::NonFinite);
    plat.eDLine = DDriveLineType::Fixed;
    CHECK(lineDriveDelta(89.0, 10.0, plat, &dOut) == AlignStatus::OutOfRange);
    CHECK(generateCalibMovePositions(Axis3{0.0, 0.0, 150.0}, param, PlatformParam{PlatformType::XYD, AxisSign{}, DDriveType::Line,
                                                                                   DDriveLineType::Shift, 100.0, CamPlatformType::SepFix},
                                     CalibMoveOption{}, &vecPos) == AlignStatus::NonFinite);
}

TEST_CASE("S-CAL-05 相对量模式（CalibSendRelativePos=1）：自后向前差分、首项 0 → (0,0,0)(5,−5,0)(0,5,0)(0,5,0)(−5,0,0)(−5,0,0)(0,−5,0)(0,−5,0)(5,0,0)(0,5,−8)(0,0,16)(0,0,−8)") {
    PlatformParam plat;     // 20261005 ZJH XYD 缺省
    CalibParam param;
    param.poseStep = Pose{5.0, 5.0, 8.0};
    CalibMoveOption opt;
    opt.bSendRelative = true;
    std::vector<Axis3> vecPos;  // 20261005 ZJH 输出
    REQUIRE(generateCalibMovePositions(Axis3{100.0, 50.0, 0.0}, param, plat, opt, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 12u);
    const Axis3 arrExpected[12] = {{0, 0, 0},  {5, -5, 0},  {0, 5, 0},  {0, 5, 0},  {-5, 0, 0}, {-5, 0, 0},
                                   {0, -5, 0}, {0, -5, 0}, {5, 0, 0}, {0, 5, -8}, {0, 0, 16}, {0, 0, -8}};
    // 20261005 ZJH 逐项相等
    for (std::size_t k = 0; k < 12; ++k) {
        INFO("k=", k);
        checkAxis(vecPos[k], arrExpected[k], 1e-12);
    }
    // 20261005 ZJH 相对模式下直线驱动按 D0=0 换算（基准先清零再换算，BAT:1988-2021）：δd = 100·sin(0.5°) = 0.872654
    PlatformParam platLine = plat;
    platLine.eDDrive = DDriveType::Line;
    platLine.eDLine = DDriveLineType::Shift;
    platLine.dRotationLength = 100.0;
    platLine.sign.nD = 1;
    param.poseStep.dDeg = 0.5;
    REQUIRE(generateCalibMovePositions(Axis3{0.0, 0.0, 10.0}, param, platLine, opt, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 12u);
    ALIGN_CHECK_NEAR(vecPos[9].dD, 0.8726535, 1e-6);       // 20261005 ZJH P9 − P8
    ALIGN_CHECK_NEAR(vecPos[10].dD, -2.0 * 0.8726535, 1e-6);  // 20261005 ZJH P10 − P9
}

TEST_CASE("S-CAL-06 九点 H：点对 Δu_k=m_k−m0 ↔ 未带符号步长 (0,0)(+,+)(+,0)(+,−)(0,−)(−,−)(−,0)(−,+)(0,+)；要求 12 个像点；φ=0、m=m0、Q=基准轴位、12 点存档") {
    // 20261005 ZJH 合成数据：已知 H_true（含透视项、H(0)=0）与已知 B_true，正向生成 12 个像点，再看能否原样解回
    Homography hTrue;  // 20261005 ZJH 真值 H
    hTrue.arrH = {0.09, -0.002, 0.0, 0.0015, 0.088, 0.0, 5e-5, -1e-5, 1.0};
    const Vec2 vM0{530.0, 474.0};       // 20261005 ZJH 基准像
    const Vec2 vBTrue{-12.0, 3.5};      // 20261005 ZJH 真值 B
    CalibParam param;                   // 20261005 ZJH 步长 X/Y 不同，能看出符号表与轴对应
    param.poseStep = Pose{5.0, 4.0, 8.0};
    const int arrSign[9][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};  // 20261005 ZJH 九宫格
    std::vector<Vec2> vecImg;  // 20261005 ZJH 12 个像点
    // 20261005 ZJH 0..8：u_k = m0 + H⁻¹(p_k)
    for (int k = 0; k < 9; ++k) {
        Vec2 vOff;  // 20261005 ZJH 像素偏移
        REQUIRE(inverseProjectH(hTrue, Vec2{arrSign[k][0] * 5.0, arrSign[k][1] * 4.0}, &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    // 20261005 ZJH 9 / 10：转 ±8° 后 Mark 的平台位移 (R(±θ) − I)·B
    const double arrTheta[2] = {8.0, -8.0};
    for (const double dTheta : arrTheta) {
        Vec2 vOff;  // 20261005 ZJH 像素偏移
        REQUIRE(inverseProjectH(hTrue, rotateDeg(vBTrue, dTheta) - vBTrue, &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    vecImg.push_back(vM0);  // 20261005 ZJH 11：回基
    REQUIRE(vecImg.size() == 12u);
    CalibInfo info;                              // 20261005 ZJH 工作副本
    info.vRefineOffset = Vec2{0.25, -0.5};       // 20261005 ZJH 预置一个旧求精增量，九点计算不应改它
    const Axis3 axisBase{1.0, 2.0, 3.0};         // 20261005 ZJH 基准轴位
    REQUIRE(calibrateNinePoint(vecImg, param, axisBase, HomographyDof::Auto, &info) == AlignStatus::Ok);
    // 20261005 ZJH H 原样解回（射影，eAuto 9 点 → 射影）
    for (std::size_t i = 0; i < 9; ++i) {
        INFO("h", i);
        ALIGN_CHECK_NEAR(info.h.arrH[i], hTrue.arrH[i], 1e-9);
    }
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dX, vBTrue.dX, 1e-8);  // 20261005 ZJH B 原样解回
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dY, vBTrue.dY, 1e-8);
    CHECK(info.vBenchImage.dX == vM0.dX);   // 20261005 ZJH m = m0
    CHECK(info.vBenchImage.dY == vM0.dY);
    checkAxis(info.axisBench, axisBase, 0.0);  // 20261005 ZJH Q = 基准轴位
    CHECK(info.dImageToPlatformDeg == 0.0);    // 20261005 ZJH φ = 0
    CHECK(info.bValid);
    CHECK(info.vRefineOffset.dX == 0.25);      // 20261005 ZJH 其它字段保留调用方的值
    CHECK(info.vRefineOffset.dY == -0.5);
    // 20261005 ZJH 12 点存档
    for (std::size_t k = 0; k < 12; ++k) {
        CHECK(info.arrObjectImg[k].dX == vecImg[k].dX);
        CHECK(info.arrObjectImg[k].dY == vecImg[k].dY);
    }
    // 20261005 ZJH 拟合用的是未带符号的原始步长：Δu_1 映到 (+Δx, +Δy) = (5, 4)
    Vec2 vP1;
    REQUIRE(projectH(info.h, vecImg[1] - vM0, &vP1));
    ALIGN_CHECK_NEAR(vP1.dX, 5.0, 1e-9);
    ALIGN_CHECK_NEAR(vP1.dY, 4.0, 1e-9);
    // 20261005 ZJH 镜像相似（4）按 eAuto 处理（BV switch default）
    CalibInfo infoMirror;
    CHECK(calibrateNinePoint(vecImg, param, axisBase, HomographyDof::ScaleRotateMirror, &infoMirror) == AlignStatus::Ok);
    // 20261005 ZJH X-04【修】：恰 11 个像点拒绝，且不改输出
    std::vector<Vec2> vec11(vecImg.begin(), vecImg.begin() + 11);
    CalibInfo infoKeep;
    infoKeep.vBenchPlatform = Vec2{7.0, 7.0};
    CHECK(calibrateNinePoint(vec11, param, axisBase, HomographyDof::Auto, &infoKeep) == AlignStatus::NotEnoughPoints);
    CHECK(infoKeep.vBenchPlatform.dX == 7.0);
    CHECK_FALSE(infoKeep.bValid);
    // 20261005 ZJH Δθ = 0：R−I 不可逆，失败且不改输出
    CalibParam paramZeroAngle = param;
    paramZeroAngle.poseStep.dDeg = 0.0;
    CHECK(calibrateNinePoint(vecImg, paramZeroAngle, axisBase, HomographyDof::Auto, &infoKeep) == AlignStatus::Singular);
    CHECK(infoKeep.vBenchPlatform.dX == 7.0);
    CHECK(calibrateNinePoint(vecImg, param, axisBase, HomographyDof::Auto, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-CAL-07 旋转中心：出厂样例 → P_b(+8°)=(−11.19787, 2.49700)、P_b(−8°)=(−12.34079, 4.00894)、平均 B=(−11.769328, 3.252968)（±2e-5）") {
    const std::vector<Vec2> vecImg = sampleImages();  // 20261005 ZJH 12 点
    REQUIRE(vecImg.size() == 12u);
    const Homography h = sampleH();  // 20261005 ZJH 存档 H
    // 20261005 ZJH K-01：求中心时扣 H(0)，H(m9−m0) − H(0) = (−0.23854, −1.58274)
    Vec2 vD9;
    Vec2 vD0;
    REQUIRE(projectH(h, vecImg[9] - vecImg[0], &vD9));
    REQUIRE(projectH(h, Vec2{}, &vD0));
    ALIGN_CHECK_NEAR(vD9.dX - vD0.dX, -0.23854, 1e-5);
    ALIGN_CHECK_NEAR(vD9.dY - vD0.dY, -1.58274, 1e-5);
    Vec2 vPos;  // 20261005 ZJH +8° 的解
    Vec2 vNeg;  // 20261005 ZJH −8° 的解
    REQUIRE(calcBenchMarkPlatformPos(vecImg[0], vecImg[9], 8.0, h, vecImg[0], &vPos) == AlignStatus::Ok);
    REQUIRE(calcBenchMarkPlatformPos(vecImg[0], vecImg[10], -8.0, h, vecImg[0], &vNeg) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vPos.dX, -11.19787, 1e-5);
    ALIGN_CHECK_NEAR(vPos.dY, 2.49700, 1e-5);
    ALIGN_CHECK_NEAR(vNeg.dX, -12.34079, 1e-5);
    ALIGN_CHECK_NEAR(vNeg.dY, 4.00894, 1e-5);
    const Vec2 vAvg = (vPos + vNeg) * 0.5;  // 20261005 ZJH 算术平均
    ALIGN_CHECK_NEAR(vAvg.dX, -11.769328, 2e-5);
    ALIGN_CHECK_NEAR(vAvg.dY, 3.252968, 2e-5);
    // 20261005 ZJH 全流程（自己拟合 H 再求中心）与 XML 存档 B=(−11.769330, 3.252974) 也在 2e-5 内
    CalibParam param;
    param.poseStep = Pose{5.0, 5.0, 8.0};
    CalibInfo info;
    REQUIRE(calibrateNinePoint(vecImg, param, Axis3{}, HomographyDof::Auto, &info) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dX, -11.769330, 2e-5);
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dY, 3.252974, 2e-5);
    // 20261005 ZJH 旋转中心在图像中的位置（结果图画法 DCR:398-578）：c_img = H⁻¹(−B) + m0 = (663.0, 437.5)
    Vec2 vCenterOff;
    REQUIRE(inverseProjectH(h, Vec2{11.769330, -3.252974}, &vCenterOff));
    ALIGN_CHECK_NEAR(vecImg[0].dX + vCenterOff.dX, 663.0, 0.05);
    ALIGN_CHECK_NEAR(vecImg[0].dY + vCenterOff.dY, 437.5, 0.05);
    // 20261005 ZJH θ = 0 时 R−I 不可逆
    CHECK(calcBenchMarkPlatformPos(vecImg[0], vecImg[9], 0.0, h, vecImg[0], &vPos) == AlignStatus::Singular);
}

TEST_CASE("S-CAL-08 求精：三轴位 +θr、−θr、基准，跟随 (I−R(±θr))B_F；g=(−d_y,d_x)/(2|sinθr|)；02 §2.3.7 例一步得 (−11.76933, 3.252974)") {
    const Vec2 vBF{-11.70, 3.20};             // 20261005 ZJH 旧估计 B_F
    const Vec2 vBt{-11.769330, 3.252974};     // 20261005 ZJH 真值 B_t
    const double dTheta = 0.5;                // 20261005 ZJH 求精角
    PlatformParam plat;                       // 20261005 ZJH XYD、s=(+1,−1,−1)、直接驱动
    std::vector<Axis3> vecPos;                // 20261005 ZJH 求精轴位
    REQUIRE(generateRefineMovePositions(Axis3{}, vBF, dTheta, plat, CalibMoveOption{}, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 3u);
    // 20261005 ZJH c(+0.5°)=(0.02748,0.10222)，乘 s 后 [0] = 基 + (0.02748, −0.10222, −0.5)
    checkAxis(vecPos[0], Axis3{0.02748, -0.10222, -0.5}, 1e-5);
    // 20261005 ZJH c(−0.5°)=(−0.02837,−0.10198) → [1] = 基 + (−0.02837, +0.10198, +0.5)
    checkAxis(vecPos[1], Axis3{-0.02837, 0.10198, 0.5}, 1e-5);
    checkAxis(vecPos[2], Axis3{}, 0.0);  // 20261005 ZJH [2] = 基
    // 20261005 ZJH 相对模式：[2] −= [1]、[1] −= [0]、[0] −= 基
    CalibMoveOption optRel;
    optRel.bSendRelative = true;
    std::vector<Axis3> vecAbs;  // 20261005 ZJH 基准 (100,50,0) 的绝对版
    REQUIRE(generateRefineMovePositions(Axis3{100.0, 50.0, 0.0}, vBF, dTheta, plat, CalibMoveOption{}, &vecAbs) == AlignStatus::Ok);
    REQUIRE(generateRefineMovePositions(Axis3{100.0, 50.0, 0.0}, vBF, dTheta, plat, optRel, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecAbs.size() == 3u);
    REQUIRE(vecPos.size() == 3u);
    checkAxis(vecPos[0], Axis3{vecAbs[0].dX - 100.0, vecAbs[0].dY - 50.0, vecAbs[0].dD}, 1e-12);
    checkAxis(vecPos[1], Axis3{vecAbs[1].dX - vecAbs[0].dX, vecAbs[1].dY - vecAbs[0].dY, vecAbs[1].dD - vecAbs[0].dD}, 1e-12);
    checkAxis(vecPos[2], Axis3{100.0 - vecAbs[1].dX, 50.0 - vecAbs[1].dY, -vecAbs[1].dD}, 1e-12);
    // 20261005 ZJH 求精的直线驱动用实际 D0（相对模式也不清零）：D0=10、s_D=+1、滑动型 → [0].dD = 0.867899
    PlatformParam platLine = plat;
    platLine.eDDrive = DDriveType::Line;
    platLine.eDLine = DDriveLineType::Shift;
    platLine.dRotationLength = 100.0;
    platLine.sign.nD = 1;
    REQUIRE(generateRefineMovePositions(Axis3{0.0, 0.0, 10.0}, vBF, dTheta, platLine, optRel, &vecPos) == AlignStatus::Ok);
    REQUIRE(vecPos.size() == 3u);
    ALIGN_CHECK_NEAR(vecPos[0].dD, 0.867899, 1e-6);
    // 20261005 ZJH 更新公式：无噪声时一步回到真值（Q± = B_F + (R(±θ) − I)·g，g = B_t − B_F）
    const Vec2 vG = vBt - vBF;  // 20261005 ZJH 真实增量
    const Vec2 vQPos = vBF + (rotateDeg(vG, dTheta) - vG);   // 20261005 ZJH Q+
    const Vec2 vQNeg = vBF + (rotateDeg(vG, -dTheta) - vG);  // 20261005 ZJH Q−
    ALIGN_CHECK_NEAR(vQPos.dX, -11.700460, 1e-6);  // 20261005 ZJH 规格给的 Q+
    ALIGN_CHECK_NEAR(vQPos.dY, 3.199393, 1e-6);
    ALIGN_CHECK_NEAR(vQNeg.dX, -11.699535, 1e-6);  // 20261005 ZJH 规格给的 Q−
    ALIGN_CHECK_NEAR(vQNeg.dY, 3.200603, 1e-6);
    Vec2 vNew;  // 20261005 ZJH 新 B
    REQUIRE(refineBenchMark(vQPos, vQNeg, dTheta, vBF, &vNew) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vNew.dX, -11.76933, 1e-9);
    ALIGN_CHECK_NEAR(vNew.dY, 3.252974, 1e-9);
    // 20261005 ZJH 直接用规格印出的 6 位小数 Q±：g=(−0.06933, 0.052974)，舍入经 1/(2sin0.5°)≈57 倍放大，容差 5e-5
    REQUIRE(refineBenchMark(Vec2{-11.700460, 3.199393}, Vec2{-11.699535, 3.200603}, dTheta, vBF, &vNew) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vNew.dX - vBF.dX, -0.06933, 5e-5);
    ALIGN_CHECK_NEAR(vNew.dY - vBF.dY, 0.052974, 5e-5);
    // 20261005 ZJH 整条执行：用样例 H、m 合成三张求精像点，executeRefine 更新 B、RefineOffset、Valid
    CalibInfo info = sampleCalibInfo();  // 20261005 ZJH 样例 H 与 m
    info.vBenchPlatform = vBF;           // 20261005 ZJH 工作副本里的旧估计
    info.bValid = false;                 // 20261005 ZJH 看求精后是否置有效
    std::vector<Vec2> vecRefineImg;      // 20261005 ZJH 三张像点
    const Vec2 arrQ[3] = {vQPos, vQNeg, vBF};  // 20261005 ZJH 三个测量平台坐标（基准处 Q = B_F）
    for (const Vec2& vQ : arrQ) {
        Vec2 vOff;  // 20261005 ZJH 像素偏移 H⁻¹(Q − B_F)
        REQUIRE(inverseProjectH(info.h, vQ - vBF, &vOff));
        vecRefineImg.push_back(info.vBenchImage + vOff);
    }
    REQUIRE(executeRefine(vecRefineImg, dTheta, &info) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dX, -11.76933, 1e-8);
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dY, 3.252974, 1e-8);
    ALIGN_CHECK_NEAR(info.vRefineOffset.dX, vG.dX, 1e-8);  // 20261005 ZJH RefineOffset = g
    ALIGN_CHECK_NEAR(info.vRefineOffset.dY, vG.dY, 1e-8);
    CHECK(info.bValid);
    // 20261005 ZJH 求精角必须为正（K-15）；像点少于 3 个；非 XYD
    CHECK(executeRefine(vecRefineImg, 0.0, &info) == AlignStatus::InvalidArgument);
    CHECK(executeRefine(vecRefineImg, -0.5, &info) == AlignStatus::InvalidArgument);
    CHECK(executeRefine(std::vector<Vec2>(vecRefineImg.begin(), vecRefineImg.begin() + 2), dTheta, &info) == AlignStatus::NotEnoughPoints);
    CHECK(generateRefineMovePositions(Axis3{}, vBF, -0.5, plat, CalibMoveOption{}, &vecPos) == AlignStatus::InvalidArgument);
    // 20261005 ZJH 180° 的整数倍：双精度 sin(π) = 1.22e-16 不是 0，旧判据「分母 > 0」会放行并把 B 写成 1e12 量级；
    // 现在按 |sinθ| > 1e-9 与 0 < θ < 180° 拒绝（R3【修】），三个入口一致
    const double arrBadDeg[] = {180.0, 360.0, 540.0, 179.9999999999, 270.0, 1e-12};  // 20261005 ZJH 退化 / 方向反 / 过小
    for (const double dBad : arrBadDeg) {
        INFO("refine deg=", dBad);
        Vec2 vBad{7.0, 7.0};  // 20261005 ZJH 预置值，失败时不应被改
        CHECK(refineBenchMark(Vec2{0.0, 0.0}, Vec2{0.001, 0.0}, dBad, Vec2{-11.7, 3.2}, &vBad) == AlignStatus::InvalidArgument);
        CHECK(vBad.dX == 7.0);
        CHECK(vBad.dY == 7.0);
        CHECK(generateRefineMovePositions(Axis3{}, vBF, dBad, plat, CalibMoveOption{}, &vecPos) == AlignStatus::InvalidArgument);
        CHECK(executeRefine(vecRefineImg, dBad, &info) == AlignStatus::InvalidArgument);
    }
    // 20261005 ZJH 贴近 180° 但 |sin| 仍够大（179.99999°，|sin| ≈ 1.7e-7）照常求精
    Vec2 vNear;  // 20261005 ZJH 结果
    CHECK(refineBenchMark(Vec2{0.0, 0.0}, Vec2{0.001, 0.0}, 179.99999, Vec2{-11.7, 3.2}, &vNear) == AlignStatus::Ok);
    PlatformParam platXy = plat;
    platXy.eType = PlatformType::XY;
    CHECK(generateRefineMovePositions(Axis3{}, vBF, dTheta, platXy, CalibMoveOption{}, &vecPos) == AlignStatus::NotSupported);
    // 20261005 ZJH 执行条件：nMarkType=1；单位置 XYD/X1X2Y/XY1Y2/X1X2Y1Y2，同时标定不含 X1X2Y1Y2
    CHECK(isRefineApplicable(1, PlatformType::XYD, false));
    CHECK(isRefineApplicable(1, PlatformType::XYD, true));
    CHECK(isRefineApplicable(1, PlatformType::X1X2Y1Y2, false));
    CHECK_FALSE(isRefineApplicable(1, PlatformType::X1X2Y1Y2, true));
    CHECK_FALSE(isRefineApplicable(0, PlatformType::XYD, false));
    CHECK_FALSE(isRefineApplicable(5, PlatformType::XYD, false));
    CHECK_FALSE(isRefineApplicable(1, PlatformType::XY, false));
}

TEST_CASE("S-CAL-09 H 拟合数值：样例 9 点线性最小二乘与存档 H 逐元素差 ≤5e-5（C-06 参考指标）；各自由度能精确解回合成数据") {
    const std::vector<Vec2> vecImg = sampleImages();  // 20261005 ZJH 样例像点
    REQUIRE(vecImg.size() == 12u);
    const Homography hArch = sampleH();  // 20261005 ZJH 存档 H
    std::vector<Vec2> vecSrc;  // 20261005 ZJH Δu_k
    std::vector<Vec2> vecDst;  // 20261005 ZJH p_k
    const int arrSign[9][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};
    for (int k = 0; k < 9; ++k) {
        vecSrc.push_back(vecImg[static_cast<std::size_t>(k)] - vecImg[0]);
        vecDst.push_back(Vec2{arrSign[k][0] * 5.0, arrSign[k][1] * 5.0});
    }
    Homography hFit;  // 20261005 ZJH 拟合结果
    REQUIRE(fitHomography(vecSrc, vecDst, HomographyDof::Auto, &hFit) == AlignStatus::Ok);
    CHECK(hFit.arrH[8] == 1.0);  // 20261005 ZJH h8 = 1
    double dMaxElem = 0.0;  // 20261005 ZJH 逐元素最大差
    for (std::size_t i = 0; i < 9; ++i) {
        dMaxElem = std::max(dMaxElem, std::fabs(hFit.arrH[i] - hArch.arrH[i]));
    }
    INFO("max |Δh| = ", dMaxElem);
    CHECK(dMaxElem <= 5e-5);  // 20261005 ZJH 实测 1.77e-5（02 Q3 记的线性最小二乘 1.8e-5）
    // 20261005 ZJH 9 个标定点上的投影差。C-06 写的验收线 ≤1e-4 mm 用现有数据不可达，两个原因叠加：
    //   ① BV 二进制的拟合准则与线性最小二乘不同——存档 h2 = −0.054568，最小二乘解 −0.054550，差 1.8e-5，超过 6 位小数
    //      的舍入半宽 5e-7；评审方独立复算：线性最小二乘 3.29e-4 mm、未归一 DLT 3.93e-4、反向拟合再求逆 1.19e-3，
    //      实现方另测归一 DLT 6.4e-4、LM 2.8e-4，没有一种到 1e-4；
    //   ② 存档 h 只有 6 位小数，单这一舍入就贡献约 1.06e-4 mm。
    // 这里按 5e-4 断言、1e-4 只作告警，待用户裁定修订 C-06 的 P1 验收线（候选：投影差 ≤5e-4 加逐元素 ≤5e-5，
    // 或以 B 与存档差 ≤2e-5 为主判据——见 S-CAL-07 用例），QF-07 拿到高精度日志后再收紧
    double dMaxProj = 0.0;  // 20261005 ZJH 最大投影差
    for (const Vec2& vSrc : vecSrc) {
        Vec2 vA;  // 20261005 ZJH 拟合 H 投影
        Vec2 vB;  // 20261005 ZJH 存档 H 投影
        REQUIRE(projectH(hFit, vSrc, &vA));
        REQUIRE(projectH(hArch, vSrc, &vB));
        dMaxProj = std::max(dMaxProj, distance(vA, vB));
    }
    INFO("max projection diff (mm) = ", dMaxProj);
    CHECK(dMaxProj <= 5e-4);
    WARN_MESSAGE(dMaxProj <= 1e-4, "C-06 的 1e-4 mm 投影差验收线不可达：拟合准则与 BV 二进制不同，且存档只有 6 位小数；待裁定与 QF-07");
    // 20261005 ZJH 存档 H 自身的拟合残差：最大约 0.0751 mm（k7，约 0.8 px）
    double dMaxResidual = 0.0;
    REQUIRE(homographyMaxError(vecSrc, vecDst, hArch, &dMaxResidual, nullptr) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dMaxResidual, 0.075144, 1e-5);
    // 20261005 ZJH 合成数据：三种自由度都能精确解回（恰定与超定各一组）
    Homography hSim;  // 20261005 ZJH 相似 [[a,−b,tx],[b,a,ty]]
    hSim.arrH = {0.09, -0.003, 0.5, 0.003, 0.09, -0.3, 0.0, 0.0, 1.0};
    Homography hAff;  // 20261005 ZJH 仿射
    hAff.arrH = {0.09, -0.002, 0.4, 0.0015, 0.088, -0.2, 0.0, 0.0, 1.0};
    Homography hProj;  // 20261005 ZJH 射影
    hProj.arrH = {0.09, -0.002, 0.4, 0.0015, 0.088, -0.2, 4e-5, -2e-5, 1.0};
    const std::vector<Vec2> vecPts = {{0, 0}, {60, 5}, {-55, 40}, {10, -70}, {45, 45}, {-30, -25}};  // 20261005 ZJH 源点（非共线）
    struct Case {
        const Homography* pH;   // 20261005 ZJH 真值
        HomographyDof eDof;     // 20261005 ZJH 自由度
        std::size_t nPts;       // 20261005 ZJH 用几个点
    };
    const Case arrCases[] = {{&hSim, HomographyDof::ScaleRotate, 2}, {&hSim, HomographyDof::ScaleRotate, 6},
                             {&hAff, HomographyDof::ScaleXYRotateXY, 3}, {&hAff, HomographyDof::ScaleXYRotateXY, 6},
                             {&hProj, HomographyDof::Project, 4}, {&hProj, HomographyDof::Project, 6},
                             {&hSim, HomographyDof::Auto, 2}, {&hAff, HomographyDof::Auto, 3}, {&hProj, HomographyDof::Auto, 6}};
    for (const Case& oneCase : arrCases) {
        std::vector<Vec2> vecS(vecPts.begin(), vecPts.begin() + static_cast<std::ptrdiff_t>(oneCase.nPts));  // 20261005 ZJH 源
        std::vector<Vec2> vecD;  // 20261005 ZJH 目标
        for (const Vec2& v : vecS) {
            Vec2 vOut;
            REQUIRE(projectH(*oneCase.pH, v, &vOut));
            vecD.push_back(vOut);
        }
        Homography hOut;
        INFO("dof=", static_cast<int>(oneCase.eDof), " n=", oneCase.nPts);
        REQUIRE(fitHomography(vecS, vecD, oneCase.eDof, &hOut) == AlignStatus::Ok);
        for (std::size_t i = 0; i < 9; ++i) {
            ALIGN_CHECK_NEAR(hOut.arrH[i], oneCase.pH->arrH[i], 1e-10);
        }
    }
    // 20261005 ZJH eAuto 按点数落地
    CHECK(resolveAutoDof(9) == HomographyDof::Project);
    CHECK(resolveAutoDof(4) == HomographyDof::Project);
    CHECK(resolveAutoDof(3) == HomographyDof::ScaleXYRotateXY);
    CHECK(resolveAutoDof(2) == HomographyDof::ScaleRotate);
    CHECK(resolveAutoDof(1) == HomographyDof::Auto);
    // 20261005 ZJH 失败路径：点数不足、共线、镜像相似、长度不等、NaN
    Homography hOut;
    CHECK(fitHomography({Vec2{1, 1}}, {Vec2{2, 2}}, HomographyDof::Auto, &hOut) == AlignStatus::NotEnoughPoints);
    CHECK(fitHomography({vecPts[0], vecPts[1], vecPts[2]}, {vecPts[0], vecPts[1], vecPts[2]}, HomographyDof::Project, &hOut) ==
          AlignStatus::NotEnoughPoints);
    CHECK(fitHomography({Vec2{0, 0}, Vec2{1, 1}, Vec2{2, 2}}, {Vec2{0, 0}, Vec2{1, 0}, Vec2{2, 1}}, HomographyDof::ScaleXYRotateXY,
                        &hOut) == AlignStatus::Singular);
    CHECK(fitHomography(vecSrc, vecDst, HomographyDof::ScaleRotateMirror, &hOut) == AlignStatus::NotSupported);
    CHECK(fitHomography(vecSrc, std::vector<Vec2>(vecDst.begin(), vecDst.begin() + 8), HomographyDof::Auto, &hOut) ==
          AlignStatus::InvalidArgument);
    std::vector<Vec2> vecNan = vecSrc;
    vecNan[3].dX = std::nan("");
    CHECK(fitHomography(vecNan, vecDst, HomographyDof::Auto, &hOut) == AlignStatus::NonFinite);
    // 20261005 ZJH 归一 h8=1；h8=0 不可归一
    Homography hScaled = hProj;
    for (double& dV : hScaled.arrH) {
        dV *= 2.0;
    }
    REQUIRE(normalizeH(&hScaled));
    for (std::size_t i = 0; i < 9; ++i) {
        ALIGN_CHECK_NEAR(hScaled.arrH[i], hProj.arrH[i], 1e-15);
    }
    Homography hZero = hProj;
    hZero.arrH[8] = 0.0;
    CHECK_FALSE(normalizeH(&hZero));
}

TEST_CASE("S-CAL-10 标定后处理：对象基准位 B_p←B_b+s⊙(Q_p−Q_b)、Q_p←Q_b；基准槽选择；单相机拷贝；自动拷贝类型 1/2；整份拷贝") {
    // 20261005 ZJH 基准槽选择（XVA:13762-13875）
    ObjectBenchContext ctx;  // 20261005 ZJH 不分离、N=2、基准位置 0
    ctx.bEnable = true;
    ctx.nPosNum = 2;
    CHECK(objectCalibBenchSlot(ctx, 1) == 0);   // 20261005 ZJH 位置 1 以位置 0 为基准
    CHECK(objectCalibBenchSlot(ctx, 0) == -1);  // 20261005 ZJH 基准自己不处理
    CHECK(objectCalibBenchSlot(ctx, 3) == 2);   // 20261005 ZJH 扩展块 1：基准 = 0 + N·1
    ObjectBenchContext ctxOff = ctx;
    ctxOff.bEnable = false;
    CHECK(objectCalibBenchSlot(ctxOff, 1) == -1);  // 20261005 ZJH 未启用
    ObjectBenchContext ctxSep = ctx;  // 20261005 ZJH 分离、N=4
    ctxSep.nPosNum = 4;
    ctxSep.bSeparate = true;
    CHECK(objectCalibBenchSlot(ctxSep, 1) == 0);   // 20261005 ZJH 对象侧
    CHECK(objectCalibBenchSlot(ctxSep, 2) == -1);  // 20261005 ZJH 不自标定时目标侧不处理
    ctxSep.eTarAutoCalib = TargetAutoCalibAlignMode::OnObject;
    CHECK(objectCalibBenchSlot(ctxSep, 3) == 2);   // 20261005 ZJH 目标自标定：目标侧基准 = 0 + N/2
    CHECK(objectCalibBenchSlot(ctxSep, 2) == -1);  // 20261005 ZJH 目标侧基准自己
    ObjectBenchContext ctxXypd = ctxSep;
    ctxXypd.eType = PlatformType::XYPD;
    CHECK(objectCalibBenchSlot(ctxXypd, 1) == -1);  // 20261005 ZJH XYPD 前一半不处理
    CHECK(objectCalibBenchSlot(ctxXypd, 3) == 0);   // 20261005 ZJH XYPD 后一半用配置的基准号
    // 20261005 ZJH 基准位更新
    CalibInfo infoBench;  // 20261005 ZJH 基准槽
    infoBench.vBenchPlatform = Vec2{-5.0, 3.0};
    infoBench.axisBench = Axis3{10.0, 20.0, 1.0};
    infoBench.bValid = true;
    CalibInfo infoCur;    // 20261005 ZJH 当前槽
    infoCur.vBenchPlatform = Vec2{99.0, 99.0};
    infoCur.axisBench = Axis3{12.0, 17.0, 2.0};
    const AxisSign sign;  // 20261005 ZJH (+1,−1,−1)
    REQUIRE(applyObjectCalibBench(infoBench, sign, &infoCur) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(infoCur.vBenchPlatform.dX, -5.0 + 2.0, 1e-12);  // 20261005 ZJH s_X·(12−10) = 2
    ALIGN_CHECK_NEAR(infoCur.vBenchPlatform.dY, 3.0 + 3.0, 1e-12);   // 20261005 ZJH s_Y·(17−20) = 3
    checkAxis(infoCur.axisBench, infoBench.axisBench, 0.0);           // 20261005 ZJH Q 换成基准槽的（含 D）
    // 20261005 ZJH 基准槽无效：什么都不改
    CalibInfo infoInvalid = infoBench;
    infoInvalid.bValid = false;
    CalibInfo infoKeep;
    infoKeep.vBenchPlatform = Vec2{1.0, 2.0};
    CHECK(applyObjectCalibBench(infoInvalid, sign, &infoKeep) == AlignStatus::CalibInvalid);
    CHECK(infoKeep.vBenchPlatform.dX == 1.0);
    // 20261005 ZJH 单相机拷贝：本槽所在扩展块里除本槽外的全部
    CHECK(singleCameraCopySlots(1, 2) == std::vector<int>{0});
    CHECK(singleCameraCopySlots(5, 4) == std::vector<int>{4, 6, 7});
    CHECK(singleCameraCopySlots(1, 0).empty());
    // 20261005 ZJH 自动拷贝（BVA:37512-37563）
    int nSrc = -1;               // 20261005 ZJH 源槽
    std::vector<int> vecDst;     // 20261005 ZJH 目标槽
    REQUIRE(autoCopySlots(1, false, 4, 1, &nSrc, &vecDst) == AlignStatus::Ok);
    CHECK(nSrc == 4);
    CHECK(vecDst == std::vector<int>{5, 6, 7});
    REQUIRE(autoCopySlots(1, true, 4, 0, &nSrc, &vecDst) == AlignStatus::Ok);
    CHECK(nSrc == 0);
    CHECK(vecDst == std::vector<int>{1});
    REQUIRE(autoCopySlots(2, true, 4, 0, &nSrc, &vecDst) == AlignStatus::Ok);
    CHECK(nSrc == 2);
    CHECK(vecDst == std::vector<int>{3});
    CHECK(autoCopySlots(3, true, 4, 0, &nSrc, &vecDst) == AlignStatus::InvalidArgument);  // 20261005 ZJH BV 未初始化 → 拒绝
    // 20261005 ZJH 整份拷贝
    std::vector<CalibInfo> vecInfo(4);  // 20261005 ZJH 4 个槽
    for (std::size_t i = 0; i < vecInfo.size(); ++i) {
        vecInfo[i].vBenchPlatform = Vec2{static_cast<double>(i), 0.0};
    }
    vecInfo[0].bValid = true;
    REQUIRE(copyCalibInfo(0, {1, 3}, &vecInfo) == AlignStatus::Ok);
    CHECK(vecInfo[1].vBenchPlatform.dX == 0.0);
    CHECK(vecInfo[1].bValid);
    CHECK(vecInfo[2].vBenchPlatform.dX == 2.0);  // 20261005 ZJH 不在目标里的槽不动
    CHECK(vecInfo[3].vBenchPlatform.dX == 0.0);
    // 20261005 ZJH 有一个目标越界：一个都不拷
    vecInfo[2].vBenchPlatform = Vec2{2.0, 0.0};
    vecInfo[0].vBenchPlatform = Vec2{9.0, 0.0};
    CHECK(copyCalibInfo(0, {2, 4}, &vecInfo) == AlignStatus::InvalidArgument);
    CHECK(vecInfo[2].vBenchPlatform.dX == 2.0);
    CHECK(copyCalibInfo(4, {1}, &vecInfo) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-CAL-11 标定评价：出厂样例全部 OK（−3209、48.2、2.21、1.38、1.83、1.95/7.70°、0.97/0.06、1.008、112.5×112.4、1.0009、0.089474、1.5768）") {
    const CalibInfo info = sampleCalibInfo();  // 20261005 ZJH 出厂样例
    CalibEvaluation eval;                      // 20261005 ZJH 结果
    const Vec2 vImageSize{1280.0, 1024.0};     // 20261005 ZJH 假设的图像尺寸（只用于视野行）
    REQUIRE(evaluateCalibXyd(info, Pose{5.0, 5.0, 8.0}, &vImageSize, &eval) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(eval.dGridCross, -3209.0, 0.5);   // 20261005 ZJH 行 0
    CHECK(eval.bGridOk);
    ALIGN_CHECK_NEAR(eval.dRotateCross, 48.2, 0.05);   // 20261005 ZJH 行 1
    CHECK(eval.bRotateOk);
    ALIGN_CHECK_NEAR(eval.dXStepMax - eval.dXStepMin, 2.21, 0.005);  // 20261005 ZJH 行 2
    CHECK(eval.bXStepOk);
    ALIGN_CHECK_NEAR(eval.dYStepMax - eval.dYStepMin, 1.38, 0.005);  // 20261005 ZJH 行 3
    CHECK(eval.bYStepOk);
    ALIGN_CHECK_NEAR(eval.dDiagMax - eval.dDiagMin, 1.83, 0.005);    // 20261005 ZJH 行 4
    CHECK(eval.bDiagOk);
    ALIGN_CHECK_NEAR(eval.dDMoveRange, 1.95, 0.005);   // 20261005 ZJH 行 5 距离极差
    CHECK(eval.bDChordChecked);
    ALIGN_CHECK_NEAR(eval.dDChordDeg, 7.70, 0.005);    // 20261005 ZJH 行 5 弦夹角
    CHECK(eval.bDMoveOk);
    ALIGN_CHECK_NEAR(eval.dStartEndDx, 0.97, 0.005);   // 20261005 ZJH 行 6
    ALIGN_CHECK_NEAR(eval.dStartEndDy, 0.06, 0.005);
    CHECK(eval.bStartEndOk);
    CHECK(eval.bRatioValid);
    ALIGN_CHECK_NEAR(eval.dImageRatio, 1.008, 0.0005);  // 20261005 ZJH 行 7
    ALIGN_CHECK_NEAR(eval.dStepRatio, 1.0, 1e-12);
    CHECK(eval.bRatioOk);
    ALIGN_CHECK_NEAR(eval.dRangeX, 112.5, 0.05);       // 20261005 ZJH 行 8
    ALIGN_CHECK_NEAR(eval.dRangeY, 112.4, 0.05);
    ALIGN_CHECK_NEAR(eval.dH0OverH4, 1.0009, 0.00005);  // 20261005 ZJH 行 9
    CHECK(eval.bScaleOk);
    CHECK(eval.bRefineOk);                              // 20261005 ZJH 行 13：求精增量 0
    ALIGN_CHECK_NEAR(eval.dResolution, 0.089474, 1e-6);   // 20261005 ZJH 行 14
    ALIGN_CHECK_NEAR(eval.dAxisAngleRad, 1.5768, 0.00005);  // 20261005 ZJH 行 15（弧度，理想 π/2）
    CHECK(eval.bHasFov);
    ALIGN_CHECK_NEAR(eval.dFovX, 1280.0 * eval.dResolution, 1e-9);  // 20261005 ZJH 行 16
    CHECK(calibEvaluationAllOk(eval));
    // 20261005 ZJH NG 样例：求精增量超过 5|h0|（约 5 px）、Δy=0 无法算步长比
    CalibInfo infoBad = info;
    infoBad.vRefineOffset = Vec2{1.0, 0.0};
    CalibEvaluation evalBad;
    REQUIRE(evaluateCalibXyd(infoBad, Pose{5.0, 0.0, 8.0}, nullptr, &evalBad) == AlignStatus::Ok);
    CHECK_FALSE(evalBad.bRefineOk);
    CHECK_FALSE(evalBad.bRatioValid);
    CHECK_FALSE(evalBad.bRatioOk);
    CHECK_FALSE(evalBad.bHasFov);
    CHECK_FALSE(calibEvaluationAllOk(evalBad));
    // 20261005 ZJH 角度步长与实测弦夹角差 > 2°：D 走位 NG
    CalibEvaluation evalAngle;
    REQUIRE(evaluateCalibXyd(info, Pose{5.0, 5.0, 10.0}, nullptr, &evalAngle) == AlignStatus::Ok);
    CHECK_FALSE(evalAngle.bDMoveOk);
    CHECK(evaluateCalibXyd(info, Pose{5.0, 5.0, 8.0}, nullptr, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-CAL-11 标定诊断：出厂样例只报第 5 条「与标定参数差异超过 0.2°」（a1=7.31°、a2=−8.10°），只提示不拦截") {
    const CalibInfo info = sampleCalibInfo();  // 20261005 ZJH 出厂样例
    CalibDiagnosis diag;                       // 20261005 ZJH 结果
    REQUIRE(diagnoseCalibXyd(info, 8.0, nullptr, false, &diag) == AlignStatus::Ok);
    CHECK(diag.bHasStartDirection);
    ALIGN_CHECK_NEAR(diag.dStartDirectionDeg, 44.7, 0.05);  // 20261005 ZJH ① 在 (0°, 90°)
    CHECK_FALSE(diag.bStartDirectionErr);
    CHECK_FALSE(diag.bRangeChecked);                        // 20261005 ZJH ② 没给训练图，不查
    CHECK(diag.bStartEndChecked);
    ALIGN_CHECK_NEAR(diag.dStartEndDist, 0.97, 0.005);      // 20261005 ZJH ③ ≤ 4 px
    CHECK_FALSE(diag.bStartEndErr);
    CHECK(diag.dXStepSpread <= 3.0);                        // 20261005 ZJH ④
    CHECK(diag.dYStepSpread <= 3.0);
    CHECK_FALSE(diag.bStepErr);
    CHECK(diag.bRotateChecked);                             // 20261005 ZJH ⑤
    ALIGN_CHECK_NEAR(diag.dAngle1Deg, 7.31, 0.005);
    ALIGN_CHECK_NEAR(diag.dAngle2Deg, -8.10, 0.005);
    CHECK_FALSE(diag.bRotateDirectionErr);
    CHECK(diag.bRotateAngleErr);                            // 20261005 ZJH |7.31 − 8| = 0.69 > 0.2
    CHECK(diag.nKeyProblems == 1);
    // 20261005 ZJH 给训练图 640×480：前 9 点 X 极差 112.5 px 只占 17.6% < 25%，多报一项
    const Vec2 vTrain{640.0, 480.0};
    REQUIRE(diagnoseCalibXyd(info, 8.0, &vTrain, false, &diag) == AlignStatus::Ok);
    CHECK(diag.bRangeChecked);
    ALIGN_CHECK_NEAR(diag.dRangeRatioX, 112.509789 / 640.0, 1e-6);
    CHECK(diag.bRangeTooSmall);
    CHECK(diag.nKeyProblems == 2);
    // 20261005 ZJH 拾取 + 相机共享 XY：不查首尾
    REQUIRE(diagnoseCalibXyd(info, 8.0, nullptr, true, &diag) == AlignStatus::Ok);
    CHECK_FALSE(diag.bStartEndChecked);
    // 20261005 ZJH 方向错误：P1 落到 P0 左上（θ0 不在 (0°,90°)）
    CalibInfo infoDir = info;
    infoDir.arrObjectImg[1] = Vec2{470.0, 420.0};
    REQUIRE(diagnoseCalibXyd(infoDir, 8.0, nullptr, false, &diag) == AlignStatus::Ok);
    CHECK(diag.bStartDirectionErr);
    // 20261005 ZJH P1 与 P0 重合：BV「没有标定信息」也算一项
    infoDir.arrObjectImg[1] = infoDir.arrObjectImg[0];
    REQUIRE(diagnoseCalibXyd(infoDir, 8.0, nullptr, false, &diag) == AlignStatus::Ok);
    CHECK_FALSE(diag.bHasStartDirection);
    CHECK(diag.bStartDirectionErr);
    // 20261005 ZJH 旋转方向错误：把 P9、P10 对调（先逆后顺）
    CalibInfo infoRot = info;
    infoRot.arrObjectImg[9] = info.arrObjectImg[10];
    infoRot.arrObjectImg[10] = info.arrObjectImg[9];
    REQUIRE(diagnoseCalibXyd(infoRot, 8.0, nullptr, false, &diag) == AlignStatus::Ok);
    CHECK(diag.bRotateDirectionErr);
    CHECK_FALSE(diag.bRotateAngleErr);
    CHECK(diagnoseCalibXyd(info, 8.0, nullptr, false, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-CAL-13 畸变参数：未标定缺省 [1,0,0,0,1,0,0,0,1,0,1,1,0,0,0]；P1 遇到启用畸变或非模板标定报不支持") {
    const DistortionResult result;  // 20261005 ZJH 缺省
    const double arrExpected[15] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0};
    for (std::size_t i = 0; i < 15; ++i) {
        INFO("p", i);
        CHECK(result.arrP[i] == arrExpected[i]);
    }
    CHECK(result.dRms == 0.0);
    const CalibInfo info;  // 20261005 ZJH 标定结果里的畸变字段同缺省
    CHECK(info.distortion.arrP[10] == 1.0);
    CalibParam param;  // 20261005 ZJH 缺省模板标定、不启用畸变
    CHECK(checkCalibParamP1Support(param) == AlignStatus::Ok);
    param.nEnableDisCor = 1;  // 20261005 ZJH 启用畸变 → 不支持（QZ-12）
    CHECK(checkCalibParamP1Support(param) == AlignStatus::NotSupported);
    param.nEnableDisCor = 0;
    param.eMarkPattern = CalibMarkPatternMode::DmCode;  // 20261005 ZJH 二维码标定归 P6
    CHECK(checkCalibParamP1Support(param) == AlignStatus::NotSupported);
    param.eMarkPattern = CalibMarkPatternMode::ManualBoard;
    CHECK(checkCalibParamP1Support(param) == AlignStatus::NotSupported);
}

// ============================================================================
// 20261012 ZJH Q9b-T1 读回轴位的九点标定（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.3、裁定 Q9b-R6 / R9）：
// 机械手重复性 ±10–20 µm，命令步长与实走差得多——拟合用读回的平台位移，D± 两步用读回的转角并扣掉平移残量
// ============================================================================

namespace {

// 20261012 ZJH 九宫格未带符号步长的符号表（与 S-CAL-06 同序）
constexpr int kQ9bGridSign[9][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};

// 20261012 ZJH 一次「实走 ≠ 命令」的合成走位：H_true、B_true 已知；九宫格实走 = 命令 (5, 4) + 偏差、且各点 Rz 抖 0.00x°；D± 用真实转角并带平移残量
struct Q9bMeasuredScene {
    Homography hTrue;              // 20261012 ZJH 真值 H（含透视项、H(0)=0）
    Vec2 vM0{530.0, 474.0};        // 20261012 ZJH 基准像
    Vec2 vBTrue{-12.0, 3.5};       // 20261012 ZJH 真值 B
    MeasuredNinePoint walk;        // 20261012 ZJH 读回的走位
    std::vector<Vec2> vecImg;      // 20261012 ZJH 12 个像点
};

Q9bMeasuredScene q9bMeasuredScene() {
    Q9bMeasuredScene s;   // 20261012 ZJH 结果
    s.hTrue.arrH = {0.09, -0.002, 0.0, 0.0015, 0.088, 0.0, 5e-5, -1e-5, 1.0};
    // 20261012 ZJH 实走偏差：机械手重复性量级 ±10–20 µm（第 0 点是基准自己，偏差 0）
    const double arrErr[9][2] = {{0.0, 0.0},     {0.012, -0.009}, {-0.015, 0.004}, {0.008, 0.018},  {-0.011, -0.014},
                                 {0.016, 0.007}, {-0.006, 0.013}, {0.019, -0.017}, {-0.013, 0.010}};
    // 20261012 ZJH 各点 Rz 抖动（度；第 0 点是基准自己）：|B|≈12.5 mm 时 0.005° 让 Mark 多走约 1.1 µm
    const double arrDeg[9] = {0.0, 0.004, -0.003, 0.005, -0.002, 0.003, -0.005, 0.002, -0.004};
    // 20261012 ZJH 0..8：读回平移 t_k = 命令 + 偏差，Mark 的平台位移 = t_k + (R(θ_k) − I)·B，像点 u_k = m0 + H⁻¹(位移)
    for (int k = 0; k < 9; ++k) {
        const Vec2 vT{kQ9bGridSign[k][0] * 5.0 + arrErr[k][0], kQ9bGridSign[k][1] * 4.0 + arrErr[k][1]};   // 20261012 ZJH 读回平移
        s.walk.vecGrid.push_back(vT);
        s.walk.vecGridDeg.push_back(arrDeg[k]);
        Vec2 vOff;   // 20261012 ZJH 像素偏移
        REQUIRE(inverseProjectH(s.hTrue, vT + (rotateDeg(s.vBTrue, arrDeg[k]) - s.vBTrue), &vOff));
        s.vecImg.push_back(s.vM0 + vOff);
    }
    // 20261012 ZJH 9 / 10：真实转角 +8.02° / −7.97°，各带平移残量（XY 本该不动）
    s.walk.dDegPlus = 8.02;
    s.walk.vShiftPlus = Vec2{0.014, -0.011};
    s.walk.dDegMinus = -7.97;
    s.walk.vShiftMinus = Vec2{-0.009, 0.016};
    for (int i = 0; i < 2; ++i) {
        const double dDeg = i == 0 ? s.walk.dDegPlus : s.walk.dDegMinus;          // 20261012 ZJH 真实转角
        const Vec2 vShift = i == 0 ? s.walk.vShiftPlus : s.walk.vShiftMinus;     // 20261012 ZJH 平移残量
        Vec2 vOff;   // 20261012 ZJH 像素偏移：Mark 的平台位移 (R(θ) − I)·B + t
        REQUIRE(inverseProjectH(s.hTrue, rotateDeg(s.vBTrue, dDeg) - s.vBTrue + vShift, &vOff));
        s.vecImg.push_back(s.vM0 + vOff);
    }
    s.vecImg.push_back(s.vM0);   // 20261012 ZJH 11：回基
    return s;                    // 20261012 ZJH 交回
}

}  // namespace

TEST_CASE("Q9b-T1 读回九点：实走 = 命令 + 偏差（±20 µm）且各点 Rz 抖动、D± 带真实转角与平移残量 → 读回拟合原样解回真 H 与 B；不补 Rz 抖动偏出 0.1 µm 以上；按命令步长拟合映射偏出 5 µm、B 偏出 20 µm 以上") {
    const Q9bMeasuredScene s = q9bMeasuredScene();   // 20261012 ZJH 合成走位
    REQUIRE(s.vecImg.size() == 12u);
    CalibInfo info;                                  // 20261012 ZJH 工作副本
    info.vRefineOffset = Vec2{0.25, -0.5};           // 20261012 ZJH 预置旧求精增量：读回九点同样不应改它
    const Axis3 axisBench{1.0, 2.0, 3.0};            // 20261012 ZJH Q = 调用方给的基准（读回的第 0 步轴位）
    std::vector<Vec2> vecFitDst;   // 20261012 ZJH 拟合用的位移（交回给调用方算残差）
    REQUIRE(calibrateNinePointMeasured(s.vecImg, s.walk, axisBench, HomographyDof::Auto, &info, &vecFitDst) == AlignStatus::Ok);
    // 20261012 ZJH 拟合用的位移 = 读回平移 + 绕中心的那一截（按解出的 B）
    REQUIRE(vecFitDst.size() == 9u);
    for (std::size_t k = 0; k < 9; ++k) {
        const Vec2 vWant = s.walk.vecGrid[k] + (rotateDeg(s.vBTrue, s.walk.vecGridDeg[k]) - s.vBTrue);   // 20261012 ZJH 真位移
        ALIGN_CHECK_NEAR(vecFitDst[k].dX, vWant.dX, 1e-9);
        ALIGN_CHECK_NEAR(vecFitDst[k].dY, vWant.dY, 1e-9);
    }
    // 20261012 ZJH H 原样解回（射影，eAuto 9 点 → 射影）
    for (std::size_t i = 0; i < 9; ++i) {
        INFO("h", i);
        ALIGN_CHECK_NEAR(info.h.arrH[i], s.hTrue.arrH[i], 1e-9);
    }
    // 20261012 ZJH B 原样解回：转角按读回、平移残量扣掉
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dX, s.vBTrue.dX, 1e-8);
    ALIGN_CHECK_NEAR(info.vBenchPlatform.dY, s.vBTrue.dY, 1e-8);
    CHECK(info.vBenchImage.dX == s.vM0.dX);   // 20261012 ZJH m = m0
    CHECK(info.vBenchImage.dY == s.vM0.dY);
    checkAxis(info.axisBench, axisBench, 0.0);   // 20261012 ZJH Q = 调用方给的基准
    CHECK(info.dImageToPlatformDeg == 0.0);      // 20261012 ZJH φ = 0（同九点口径，装配侧另求）
    CHECK(info.bValid);
    CHECK(info.vRefineOffset.dX == 0.25);        // 20261012 ZJH 其它字段保留调用方的值
    CHECK(info.vRefineOffset.dY == -0.5);
    for (std::size_t k = 0; k < 12; ++k) {       // 20261012 ZJH 12 点存档
        CHECK(info.arrObjectImg[k].dX == s.vecImg[k].dX);
        CHECK(info.arrObjectImg[k].dY == s.vecImg[k].dY);
    }
    // 20261012 ZJH 对照一：不补 Rz 抖动（转角清空）——H 把每点绕中心多走的那 1 µm 当成平移，映射偏出 0.1 µm 以上
    MeasuredNinePoint walkNoTurn = s.walk;
    walkNoTurn.vecGridDeg.clear();
    CalibInfo infoNoTurn;
    REQUIRE(calibrateNinePointMeasured(s.vecImg, walkNoTurn, axisBench, HomographyDof::Auto, &infoNoTurn) == AlignStatus::Ok);
    double dWorstNoTurnMm = 0.0;   // 20261012 ZJH 不补时九宫格映射与真位移之差的最大值
    for (std::size_t k = 0; k < 9; ++k) {
        Vec2 vP;   // 20261012 ZJH 映出的位移
        REQUIRE(projectH(infoNoTurn.h, s.vecImg[k] - s.vM0, &vP));
        const Vec2 vWant = s.walk.vecGrid[k] + (rotateDeg(s.vBTrue, s.walk.vecGridDeg[k]) - s.vBTrue);
        dWorstNoTurnMm = std::max(dWorstNoTurnMm, std::hypot(vP.dX - vWant.dX, vP.dY - vWant.dY));
    }
    MESSAGE("不补 Rz 抖动：九宫格映射最大偏差 ", dWorstNoTurnMm, " mm");
    CHECK(dWorstNoTurnMm > 1e-4);
    // 20261012 ZJH 对照二：同一组像点按命令步长 (5, 4, 8°) 拟合——H 把实走位移映错、B 也偏（转角按 ±8°、不扣平移残量）
    CalibParam param;
    param.poseStep = Pose{5.0, 4.0, 8.0};
    CalibInfo infoCmd;
    REQUIRE(calibrateNinePoint(s.vecImg, param, axisBench, HomographyDof::Auto, &infoCmd) == AlignStatus::Ok);
    double dWorstMm = 0.0;   // 20261012 ZJH 命令口径的 H 在九宫格上映出的位移与实走之差的最大值
    for (std::size_t k = 0; k < 9; ++k) {
        Vec2 vP;   // 20261012 ZJH 命令口径映出的位移
        REQUIRE(projectH(infoCmd.h, s.vecImg[k] - s.vM0, &vP));
        dWorstMm = std::max(dWorstMm, std::hypot(vP.dX - s.walk.vecGrid[k].dX, vP.dY - s.walk.vecGrid[k].dY));
    }
    MESSAGE("命令口径：九宫格映射最大偏差 ", dWorstMm, " mm，B 偏差 ",
            std::hypot(infoCmd.vBenchPlatform.dX - s.vBTrue.dX, infoCmd.vBenchPlatform.dY - s.vBTrue.dY), " mm");
    CHECK(dWorstMm > 0.005);
    CHECK(std::hypot(infoCmd.vBenchPlatform.dX - s.vBTrue.dX, infoCmd.vBenchPlatform.dY - s.vBTrue.dY) > 0.02);
}

TEST_CASE("Q9b-T1 扣平移的求中心：零平移与原函数逐位相同；平移残量 t 让 B 少 (R − I)⁻¹·t；转角 0 报 Singular 且不改输出") {
    const std::vector<Vec2> vecImg = sampleImages();   // 20261012 ZJH 出厂样例 12 点
    REQUIRE(vecImg.size() == 12u);
    const Homography h = sampleH();                    // 20261012 ZJH 存档 H
    Vec2 vOld;    // 20261012 ZJH 原函数
    Vec2 vZero;   // 20261012 ZJH 扣平移版、平移 0
    REQUIRE(calcBenchMarkPlatformPos(vecImg[0], vecImg[9], 8.0, h, vecImg[0], &vOld) == AlignStatus::Ok);
    REQUIRE(calcBenchMarkPlatformPosShifted(vecImg[0], vecImg[9], 8.0, Vec2{}, h, vecImg[0], &vZero) == AlignStatus::Ok);
    CHECK(vZero.dX == vOld.dX);   // 20261012 ZJH 逐位相同
    CHECK(vZero.dY == vOld.dY);
    // 20261012 ZJH 平移残量 t：P_b = (R − I)⁻¹(Δ − t) + … = 原值 − (R − I)⁻¹·t
    const Vec2 vShift{0.1, -0.2};
    Vec2 vShifted;
    REQUIRE(calcBenchMarkPlatformPosShifted(vecImg[0], vecImg[9], 8.0, vShift, h, vecImg[0], &vShifted) == AlignStatus::Ok);
    const double dRad = 8.0 * 3.14159265358979323846 / 180.0;                        // 20261012 ZJH 转角（弧度）
    const double dCm1 = std::cos(dRad) - 1.0;                                         // 20261012 ZJH cosθ − 1
    const double dSin = std::sin(dRad);                                               // 20261012 ZJH sinθ
    const double dDet = dCm1 * dCm1 + dSin * dSin;                                    // 20261012 ZJH det(R − I)
    const Vec2 vInvT{(dCm1 * vShift.dX + dSin * vShift.dY) / dDet, (-dSin * vShift.dX + dCm1 * vShift.dY) / dDet};   // 20261012 ZJH (R − I)⁻¹·t
    ALIGN_CHECK_NEAR(vShifted.dX, vOld.dX - vInvT.dX, 1e-9);
    ALIGN_CHECK_NEAR(vShifted.dY, vOld.dY - vInvT.dY, 1e-9);
    Vec2 vKeep{7.0, 7.0};   // 20261012 ZJH 失败时不动
    CHECK(calcBenchMarkPlatformPosShifted(vecImg[0], vecImg[9], 0.0, vShift, h, vecImg[0], &vKeep) == AlignStatus::Singular);
    CHECK(vKeep.dX == 7.0);
    CHECK(vKeep.dY == 7.0);
    CHECK(calcBenchMarkPlatformPosShifted(vecImg[0], vecImg[9], 8.0, vShift, h, vecImg[0], nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("Q9b-T1 读回九点的拒绝：输出空、像点不足 12、九宫格不是 9 个、像点或读回里有 NaN、正 / 反转角为 0——都不改输出") {
    const Q9bMeasuredScene s = q9bMeasuredScene();   // 20261012 ZJH 合成走位
    const Axis3 axisBench{1.0, 2.0, 3.0};            // 20261012 ZJH 基准
    CHECK(calibrateNinePointMeasured(s.vecImg, s.walk, axisBench, HomographyDof::Auto, nullptr) == AlignStatus::InvalidArgument);
    CalibInfo keep;                       // 20261012 ZJH 失败时不应被改
    keep.vBenchPlatform = Vec2{7.0, 7.0};
    const std::vector<Vec2> vec11(s.vecImg.begin(), s.vecImg.begin() + 11);   // 20261012 ZJH 少一个像点
    CHECK(calibrateNinePointMeasured(vec11, s.walk, axisBench, HomographyDof::Auto, &keep) == AlignStatus::NotEnoughPoints);
    MeasuredNinePoint w8 = s.walk;        // 20261012 ZJH 九宫格只有 8 个
    w8.vecGrid.pop_back();
    CHECK(calibrateNinePointMeasured(s.vecImg, w8, axisBench, HomographyDof::Auto, &keep) == AlignStatus::InvalidArgument);
    MeasuredNinePoint wDeg8 = s.walk;     // 20261012 ZJH 转角给了却只有 8 个
    wDeg8.vecGridDeg.pop_back();
    CHECK(calibrateNinePointMeasured(s.vecImg, wDeg8, axisBench, HomographyDof::Auto, &keep) == AlignStatus::InvalidArgument);
    MeasuredNinePoint wNanGridDeg = s.walk;   // 20261012 ZJH 九宫格读回转角里有 NaN
    wNanGridDeg.vecGridDeg[5] = std::nan("");
    CHECK(calibrateNinePointMeasured(s.vecImg, wNanGridDeg, axisBench, HomographyDof::Auto, &keep) == AlignStatus::NonFinite);
    std::vector<Vec2> vecNanImg = s.vecImg;   // 20261012 ZJH 第 11 个像点（D−）是 NaN
    vecNanImg[10].dX = std::nan("");
    CHECK(calibrateNinePointMeasured(vecNanImg, s.walk, axisBench, HomographyDof::Auto, &keep) == AlignStatus::NonFinite);
    MeasuredNinePoint wNanGrid = s.walk;      // 20261012 ZJH 九宫格读回里有 NaN
    wNanGrid.vecGrid[3].dY = std::nan("");
    CHECK(calibrateNinePointMeasured(s.vecImg, wNanGrid, axisBench, HomographyDof::Auto, &keep) == AlignStatus::NonFinite);
    MeasuredNinePoint wNanShift = s.walk;     // 20261012 ZJH D− 平移残量是 NaN
    wNanShift.vShiftMinus.dX = std::nan("");
    CHECK(calibrateNinePointMeasured(s.vecImg, wNanShift, axisBench, HomographyDof::Auto, &keep) == AlignStatus::NonFinite);
    MeasuredNinePoint wNanDeg = s.walk;       // 20261012 ZJH D+ 转角是 NaN
    wNanDeg.dDegPlus = std::nan("");
    CHECK(calibrateNinePointMeasured(s.vecImg, wNanDeg, axisBench, HomographyDof::Auto, &keep) == AlignStatus::NonFinite);
    MeasuredNinePoint wZeroPlus = s.walk;     // 20261012 ZJH D+ 没转（读回转角 0）
    wZeroPlus.dDegPlus = 0.0;
    CHECK(calibrateNinePointMeasured(s.vecImg, wZeroPlus, axisBench, HomographyDof::Auto, &keep) == AlignStatus::Singular);
    MeasuredNinePoint wZeroMinus = s.walk;    // 20261012 ZJH D− 没转
    wZeroMinus.dDegMinus = 0.0;
    CHECK(calibrateNinePointMeasured(s.vecImg, wZeroMinus, axisBench, HomographyDof::Auto, &keep) == AlignStatus::Singular);
    CHECK(keep.vBenchPlatform.dX == 7.0);     // 20261012 ZJH 都没改输出
    CHECK(keep.vBenchPlatform.dY == 7.0);
    CHECK_FALSE(keep.bValid);
}

TEST_CASE("Q9b-T1 读回九点补转角不收敛：九宫格转角相对步长太大（随 Y 走 ±3°、步长 0.2 mm、B = (−12, 3.5) mm）→ 报 Singular、不改输出（不死循环）") {
    // 20261012 ZJH 转角随 Y 走时每遍误差放大（20261013 ZJH 评审 A-M5 复算更正：倍数 = θ·B_x / (步长 + θ·B_x) ≈ −0.628 / −0.428 ≈ 1.5，不是 θ·B_x / 步长）：
    // 补转角的迭代发散，报求不出（20261013 ZJH 评审 A-M5：到 200 遍、交回不收敛标记）。用仿射 H 拟合：射影 H 发散到一定程度会先在投影那一步报 Singular，盖住这道防线；
    // 仿射不会投影失败，没有这道防线时要一直算到数值溢出、由拟合报 NonFinite
    Homography hTrue;   // 20261012 ZJH 真值 H（仿射）
    hTrue.arrH = {0.09, -0.002, 0.0, 0.0015, 0.088, 0.0, 0.0, 0.0, 1.0};
    const Vec2 vM0{530.0, 474.0};    // 20261012 ZJH 基准像
    const Vec2 vBTrue{-12.0, 3.5};   // 20261012 ZJH 真值 B
    MeasuredNinePoint walk;          // 20261012 ZJH 读回
    std::vector<Vec2> vecImg;        // 20261012 ZJH 12 个像点
    for (int k = 0; k < 9; ++k) {
        const Vec2 vT{kQ9bGridSign[k][0] * 0.2, kQ9bGridSign[k][1] * 0.2};   // 20261012 ZJH 读回平移
        const double dDeg = 3.0 * kQ9bGridSign[k][1];                         // 20261012 ZJH 转角随 Y 走（与平移同相，H 全吃进去）
        walk.vecGrid.push_back(vT);
        walk.vecGridDeg.push_back(dDeg);
        Vec2 vOff;
        REQUIRE(inverseProjectH(hTrue, vT + (rotateDeg(vBTrue, dDeg) - vBTrue), &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    walk.dDegPlus = 8.0;
    walk.dDegMinus = -8.0;
    for (const double dDeg : {8.0, -8.0}) {
        Vec2 vOff;
        REQUIRE(inverseProjectH(hTrue, rotateDeg(vBTrue, dDeg) - vBTrue, &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    vecImg.push_back(vM0);
    CalibInfo keep;                       // 20261012 ZJH 失败时不应被改
    keep.vBenchPlatform = Vec2{7.0, 7.0};
    std::vector<Vec2> vecDstKeep{Vec2{1.0, 1.0}};   // 20261012 ZJH 拟合位移也不应被改
    bool bNotConverged = false;   // 20261013 ZJH Q9b 评审 A-M5：发散要交回标记（调用方据此说「转角相对步长太大」）
    const AlignStatus e = calibrateNinePointMeasured(vecImg, walk, Axis3{}, HomographyDof::ScaleXYRotateXY, &keep, &vecDstKeep, &bNotConverged);
    MESSAGE("发散时的状态 ", static_cast<int>(e));
    CHECK(e == AlignStatus::Singular);
    CHECK(bNotConverged);
    CHECK(keep.vBenchPlatform.dX == 7.0);
    CHECK_FALSE(keep.bValid);
    REQUIRE(vecDstKeep.size() == 1u);
    CHECK(vecDstKeep[0].dX == 1.0);
}

// 20261013 ZJH Q9b 评审 A-M5：收敛判据原来是「B 这一遍相对变 1e-12」、最多 30 遍——收缩率 0.89 时早收到 nm 以下也判失败
//（复算：0.45° 时按绝对 1e-7 mm 约 160 遍收住，按相对 1e-12 要约 236 遍——200 遍的上限内收不住）
TEST_CASE("Q9b 评审 A-M5 读回九点补转角收缩慢（每遍约 −0.89、要约 160 遍）也收得到：B 准到 1e-5 mm、不交回不收敛标记") {
    Homography hTrue;   // 20261013 ZJH 真值 H（仿射）
    hTrue.arrH = {0.09, -0.002, 0.0, 0.0015, 0.088, 0.0, 0.0, 0.0, 1.0};
    const Vec2 vM0{530.0, 474.0};    // 20261013 ZJH 基准像
    const Vec2 vBTrue{-12.0, 3.5};   // 20261013 ZJH 真值 B
    MeasuredNinePoint walk;          // 20261013 ZJH 读回
    std::vector<Vec2> vecImg;        // 20261013 ZJH 12 个像点
    for (int k = 0; k < 9; ++k) {
        const Vec2 vT{kQ9bGridSign[k][0] * 0.2, kQ9bGridSign[k][1] * 0.2};   // 20261013 ZJH 读回平移
        // 20261013 ZJH 转角随 Y 走：绕中心那一截抵掉一部分 Y 平移，每遍收缩率 = θ·B_x / (步长 + θ·B_x)；0.45° 时 ≈ −0.0942 / 0.106 ≈ −0.89
        const double dDeg = 0.45 * kQ9bGridSign[k][1];
        walk.vecGrid.push_back(vT);
        walk.vecGridDeg.push_back(dDeg);
        Vec2 vOff;
        REQUIRE(inverseProjectH(hTrue, vT + (rotateDeg(vBTrue, dDeg) - vBTrue), &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    walk.dDegPlus = 8.0;
    walk.dDegMinus = -8.0;
    for (const double dDeg : {8.0, -8.0}) {
        Vec2 vOff;
        REQUIRE(inverseProjectH(hTrue, rotateDeg(vBTrue, dDeg) - vBTrue, &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    vecImg.push_back(vM0);
    CalibInfo info;
    bool bNotConverged = true;   // 20261013 ZJH 收敛时要清成假
    REQUIRE(calibrateNinePointMeasured(vecImg, walk, Axis3{}, HomographyDof::ScaleXYRotateXY, &info, nullptr, &bNotConverged) == AlignStatus::Ok);
    CHECK_FALSE(bNotConverged);
    CHECK(std::fabs(info.vBenchPlatform.dX - vBTrue.dX) < 1e-5);
    CHECK(std::fabs(info.vBenchPlatform.dY - vBTrue.dY) < 1e-5);
}

TEST_CASE("Q9b 评审 A-M5 射影 H 补转角发散：补转角之后拟合先失败——照样交回不收敛标记，不改输出") {
    Homography hTrue;   // 20261013 ZJH 真值 H（仿射数据，按射影拟合）
    hTrue.arrH = {0.09, -0.002, 0.0, 0.0015, 0.088, 0.0, 0.0, 0.0, 1.0};
    const Vec2 vM0{530.0, 474.0};
    const Vec2 vBTrue{-12.0, 3.5};
    MeasuredNinePoint walk;
    std::vector<Vec2> vecImg;
    for (int k = 0; k < 9; ++k) {
        const Vec2 vT{kQ9bGridSign[k][0] * 0.2, kQ9bGridSign[k][1] * 0.2};
        const double dDeg = 3.0 * kQ9bGridSign[k][1];   // 20261013 ZJH 同发散那条：转角随 Y 走 ±3°
        walk.vecGrid.push_back(vT);
        walk.vecGridDeg.push_back(dDeg);
        Vec2 vOff;
        REQUIRE(inverseProjectH(hTrue, vT + (rotateDeg(vBTrue, dDeg) - vBTrue), &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    walk.dDegPlus = 8.0;
    walk.dDegMinus = -8.0;
    for (const double dDeg : {8.0, -8.0}) {
        Vec2 vOff;
        REQUIRE(inverseProjectH(hTrue, rotateDeg(vBTrue, dDeg) - vBTrue, &vOff));
        vecImg.push_back(vM0 + vOff);
    }
    vecImg.push_back(vM0);
    CalibInfo keep;
    keep.vBenchPlatform = Vec2{7.0, 7.0};
    bool bNotConverged = false;
    const AlignStatus e = calibrateNinePointMeasured(vecImg, walk, Axis3{}, HomographyDof::Project, &keep, nullptr, &bNotConverged);
    MESSAGE("射影发散时的状态 ", static_cast<int>(e));
    CHECK(e != AlignStatus::Ok);
    CHECK(bNotConverged);
    CHECK(keep.vBenchPlatform.dX == 7.0);
}

namespace {
// 20261014 ZJH Q10b-T2 随动相机标定的几何真值（同 TestAlignPixel 的 Q10b-T1）：线性映射 L（0.01 mm/px、转 17°、略不正交）、基准像点 m、手眼偏置 B、标定基准位 Q
struct FollowCalibTruth {
    double dL[4] = {0.0, 0.0, 0.0, 0.0};   // 20261014 ZJH L 行主序
    Vec2 vM{1224.0, 1024.0};
    Vec2 vB{35.0, -12.0};
    Axis3 axisQ{100.0, 50.0, 10.0};
    PlatformParam plat;
    bool bRot = true;                      // 20261014 ZJH 眼在手上（假 = 随 XY）
    FollowCalibTruth(bool bRotIn, int nSignD) : bRot(bRotIn) {
        const double dRad = 17.0 * 3.14159265358979323846 / 180.0;
        dL[0] = 0.01 * std::cos(dRad);
        dL[1] = -0.01 * std::sin(dRad) + 0.00002;
        dL[2] = 0.01 * std::sin(dRad);
        dL[3] = 0.01 * std::cos(dRad) * 1.003;
        plat.sign = AxisSign{1, -1, nSignD};
        plat.eCam = bRot ? CamPlatformType::ShareXYD : CamPlatformType::ShareXY;
    }
    double turnOf(const Axis3& a) const { return bRot ? (plat.sign.nD < 0 ? -(a.dD - axisQ.dD) : (a.dD - axisQ.dD)) : 0.0; }
    Vec2 centerOf(const Axis3& a) const { return axisDeltaToPlatformXY(Vec2{a.dX, a.dY}, plat.sign); }   // 20261014 ZJH 旋转中心（机台系）
    // 20261014 ZJH 机台系点在轴位 a 的像
    Vec2 imageOf(const Vec2& vW, const Axis3& a) const {
        const Vec2 vV = rotateDeg(vW - centerOf(a), -turnOf(a)) - vB;
        const double dDet = dL[0] * dL[3] - dL[1] * dL[2];
        return Vec2{vM.dX + (dL[3] * vV.dX - dL[1] * vV.dY) / dDet, vM.dY + (-dL[2] * vV.dX + dL[0] * vV.dY) / dDet};
    }
    // 20261014 ZJH 随平台走的点：基准位时相对中心 vP0，平台到 a 时 = 中心 + R(s_D·(a_d − Q_d))·vP0
    Vec2 carriedAt(const Vec2& vP0, const Axis3& a) const {
        const double dPlat = plat.sign.nD < 0 ? -(a.dD - axisQ.dD) : (a.dD - axisQ.dD);
        return centerOf(a) + rotateDeg(vP0, dPlat);
    }
};

// 20261014 ZJH 12 步走位的轴位（九宫格 3 mm、D ±2°、回基准）；bJitter 叠一组固定的读回抖动（±10 µm、±0.003°）
std::vector<Axis3> followWalkAxes(const Axis3& q, bool bJitter) {
    const double arrGrid[9][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};
    const double arrJit[12][3] = {{0.004, -0.007, 0.001}, {-0.009, 0.002, -0.002}, {0.006, 0.008, 0.003}, {-0.003, -0.010, -0.001},
                                  {0.010, 0.001, 0.002},  {-0.005, 0.006, -0.003}, {0.002, -0.004, 0.0},  {0.008, 0.009, 0.001},
                                  {-0.007, -0.002, -0.002}, {0.003, 0.005, 0.002}, {-0.006, 0.004, -0.001}, {0.001, -0.003, 0.0}};
    std::vector<Axis3> vec;
    for (const auto& g : arrGrid) vec.push_back(Axis3{q.dX + g[0] * 3.0, q.dY + g[1] * 3.0, q.dD});
    vec.push_back(Axis3{q.dX, q.dY, q.dD + 2.0});
    vec.push_back(Axis3{q.dX, q.dY, q.dD - 2.0});
    vec.push_back(q);
    if (bJitter) {
        for (std::size_t k = 0; k < vec.size(); ++k) {
            vec[k].dX += arrJit[k][0];
            vec[k].dY += arrJit[k][1];
            vec[k].dD += arrJit[k][2];
        }
    }
    return vec;
}

// 20261014 ZJH 读回的原始走位（相对第 0 步，乘轴向）
MeasuredNinePoint rawWalkOf(const std::vector<Axis3>& ax, const AxisSign& s) {
    auto delta = [&](const Axis3& a) { return axisDeltaToPlatformXY(Vec2{a.dX - ax[0].dX, a.dY - ax[0].dY}, s); };
    auto deg = [&](const Axis3& a) { return s.nD < 0 ? -(a.dD - ax[0].dD) : (a.dD - ax[0].dD); };
    MeasuredNinePoint w;
    for (int k = 0; k < 9; ++k) {
        w.vecGrid.push_back(delta(ax[static_cast<std::size_t>(k)]));
        w.vecGridDeg.push_back(deg(ax[static_cast<std::size_t>(k)]));
    }
    w.vShiftPlus = delta(ax[9]);
    w.dDegPlus = deg(ax[9]);
    w.vShiftMinus = delta(ax[10]);
    w.dDegMinus = deg(ax[10]);
    return w;
}
}   // namespace

// 20261014 ZJH Q10b-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §2、裁定 Q10b-R3）：随动相机的标定——
// 读回的平台运动换算成「固定相机看随平台走的 Mark」的等效运动（眼在手上：θ′ = −θ、δ′ = −R(−θ)δ；随 XY：九宫格 θ′ = 0、δ′ = −δ，D± 看随平台走的 Mark θ′ = θ、δ′ = 0），
// 交给读回九点同一套拟合。几何真值合成 12 步走位（含读回抖动），解出的标定把世界里固定的 Mark 从任一拍照位姿换算回同一个机台点（1e-6 mm）
TEST_CASE("Q10b-T2 follow-camera calibration: the equivalent walk plus the measured nine-point fit maps a world-fixed mark back from any pose") {
    for (const bool bRot : {true, false}) {
        for (const int nSignD : {1, -1}) {
            for (const bool bJitter : {false, true}) {
                INFO("rot " << bRot << " sD " << nSignD << " jitter " << bJitter);
                const FollowCalibTruth t(bRot, nSignD);
                const std::vector<Axis3> ax = followWalkAxes(t.axisQ, bJitter);
                const Vec2 vW = t.centerOf(t.axisQ) + t.vB + Vec2{0.4, -0.3};   // 20261014 ZJH 世界里固定的 Mark（基准位时在 m 附近）
                const Vec2 vC0 = t.vB + Vec2{-0.5, 0.6};                         // 20261014 ZJH 随平台走的 Mark（随 XY 的 D± 用）
                std::vector<Vec2> vecImg;
                for (const Axis3& a : ax) vecImg.push_back(t.imageOf(vW, a));
                Vec2 vStartD = vecImg[0];
                if (!bRot) {   // 20261014 ZJH 随 XY：D± 两步换成随平台走的 Mark 的像，起点是它在基准位的像
                    vecImg[9] = t.imageOf(t.carriedAt(vC0, ax[9]), ax[9]);
                    vecImg[10] = t.imageOf(t.carriedAt(vC0, ax[10]), ax[10]);
                    vStartD = t.imageOf(t.carriedAt(vC0, ax[0]), ax[0]);
                }
                const MeasuredNinePoint walk = followEquivalentWalk(rawWalkOf(ax, t.plat.sign), t.plat.eCam);
                CalibInfo info;
                REQUIRE(calibrateNinePointMeasured(vecImg, walk, ax[0], HomographyDof::ScaleXYRotateXY, &info, nullptr, nullptr, &vStartD) == AlignStatus::Ok);
                const Axis3 arrPose[] = {Axis3{105.0, 46.0, 10.0}, Axis3{98.0, 53.0, 16.0}, Axis3{101.0, 49.5, 3.5}};
                for (const Axis3& a : arrPose) {
                    CoordPos img;
                    img.vPos = t.imageOf(vW, a);
                    CoordPos out;
                    REQUIRE(imageToPlatform(info, t.plat, CalibMarkPatternMode::Traditional, img, a, &out) == AlignStatus::Ok);
                    const Vec2 vBack = out.vPos + t.centerOf(a);
                    ALIGN_CHECK_NEAR(vBack.dX, vW.dX, 1e-6);
                    ALIGN_CHECK_NEAR(vBack.dY, vW.dY, 1e-6);
                }
            }
        }
    }
}

// 20261014 ZJH Q10b-T2：等效走位的换算本身——固定相机原样；眼在手上 θ′ = −θ、δ′ = −R(−θ)δ；随 XY 九宫格 θ′ = 0、δ′ = −δ、D± θ′ = θ、δ′ = 0
TEST_CASE("Q10b-T2 equivalent walk: fixed unchanged, eye-in-hand negates and unrotates, follow-XY splits grid and D steps") {
    MeasuredNinePoint raw;
    for (int k = 0; k < 9; ++k) {
        raw.vecGrid.push_back(Vec2{1.0 + k, -2.0 * k});
        raw.vecGridDeg.push_back(0.01 * k);
    }
    raw.vShiftPlus = Vec2{0.02, -0.01};
    raw.dDegPlus = 2.0;
    raw.vShiftMinus = Vec2{-0.03, 0.04};
    raw.dDegMinus = -2.0;
    const MeasuredNinePoint same = followEquivalentWalk(raw, CamPlatformType::SepFix);
    CHECK(same.vecGrid[3].dX == raw.vecGrid[3].dX);
    CHECK(same.dDegPlus == raw.dDegPlus);
    const MeasuredNinePoint rot = followEquivalentWalk(raw, CamPlatformType::ShareXYD);
    const Vec2 vExpect = -rotateDeg(raw.vecGrid[4], -raw.vecGridDeg[4]);
    ALIGN_CHECK_NEAR(rot.vecGrid[4].dX, vExpect.dX, 1e-12);
    ALIGN_CHECK_NEAR(rot.vecGrid[4].dY, vExpect.dY, 1e-12);
    CHECK(rot.vecGridDeg[4] == -raw.vecGridDeg[4]);
    CHECK(rot.dDegPlus == -2.0);
    CHECK(rot.dDegMinus == 2.0);
    const Vec2 vShiftExpect = -rotateDeg(raw.vShiftPlus, -raw.dDegPlus);
    ALIGN_CHECK_NEAR(rot.vShiftPlus.dX, vShiftExpect.dX, 1e-12);
    const MeasuredNinePoint xy = followEquivalentWalk(raw, CamPlatformType::ShareXY);
    CHECK(xy.vecGrid[4].dX == -raw.vecGrid[4].dX);
    CHECK(xy.vecGridDeg[4] == 0.0);
    CHECK(xy.dDegPlus == 2.0);
    CHECK(xy.vShiftPlus.dX == 0.0);
    CHECK(xy.vShiftMinus.dY == 0.0);
}
