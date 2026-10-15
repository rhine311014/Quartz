// 20261005 ZJH BetterVision 对位复刻 P1-1：像素 ↔ 平台换算、目标轴修正、轴符号与错误码的规格用例
//（S-NUM-05、S-NUM-06、S-NUM-07、S-PIX-01…07、S-PIX-10）。
// 数值取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.4、§2.5 与 10 章 §3.1、§3.3；
// 出厂样例槽 0 的 H、m、B 见 AlignTestSupport.h（02 §2.2.4 / §2.4.9 引用的 WS0/JobCalibs/001），测试运行时不读 BV 目录
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR、出厂样例标定数据（全部对位用例共用一份）
#include "AlignAngle.h"       // 20261014 ZJH Q10b-T1 rotateDeg：随动相机的几何真值
#include "AlignHomography.h"
#include "AlignPixelToPlatform.h"
#include <cmath>    // std::fabs
#include <cstddef>  // std::size_t
#include <string>   // std::string
#include <vector>   // std::vector

using namespace quartz::align;
using namespace quartz::align::testsupport;

namespace {

// 20261005 ZJH 只有主点的图像坐标
CoordPos imagePoint(double dU, double dV, double dAngle) {
    CoordPos pos;                // 20261005 ZJH 结果（辅助点缺省 0）
    pos.vPos = Vec2{dU, dV};     // 20261005 ZJH 主点
    pos.dAngle = dAngle;         // 20261005 ZJH 角度
    return pos;                  // 20261005 ZJH 返回
}

}  // namespace

TEST_CASE("S-NUM-05 轴 ↔ 平台增量只乘 s：平台偏差 (1,2,3)、s=(+1,−1,−1) → XYD 运动版 (1,−2,−3)；同 s 的 XDPY / XDPY1 → (1,2,−3)") {
    const AxisSign sign;  // 20261005 ZJH XYD 缺省 (+1,−1,−1)
    const Axis3 axisXyd = platformDeltaToAxis(Pose{1.0, 2.0, 3.0}, sign, PlatformType::XYD);
    CHECK(axisXyd.dX == 1.0);
    CHECK(axisXyd.dY == -2.0);
    CHECK(axisXyd.dD == -3.0);
    const Axis3 axisXdpy = platformDeltaToAxis(Pose{1.0, 2.0, 3.0}, sign, PlatformType::XDPY);
    CHECK(axisXdpy.dX == 1.0);
    CHECK(axisXdpy.dY == 2.0);   // 20261005 ZJH 输出 Y 再取反一次
    CHECK(axisXdpy.dD == -3.0);
    const Axis3 axisXdpy1 = platformDeltaToAxis(Pose{1.0, 2.0, 3.0}, sign, PlatformType::XDPY1);
    CHECK(axisXdpy1.dY == 2.0);
    // 20261005 ZJH 反方向（轴差 → 平台位移）同样只乘 s（s⁻¹ = s）
    const Vec2 vPlat = axisDeltaToPlatformXY(Vec2{3.0, 4.0}, sign);
    CHECK(vPlat.dX == 3.0);
    CHECK(vPlat.dY == -4.0);
    // 20261005 ZJH BV 轴方向类型整数 → 符号：只有 −1（eDirectNegative）取负，1 与 2（eDirectNone）都是 +1
    CHECK(axisSignFromDirectType(-1) == -1);
    CHECK(axisSignFromDirectType(1) == 1);
    CHECK(axisSignFromDirectType(2) == 1);
}

TEST_CASE("S-NUM-06 H 行主序、作用于像素偏移：H(0,0)=(−0.054568,−0.040533)、H(69.7652,25.6726)=(6.1541,2.2802)、H(56.8,0)=(5.015242,−0.014193)、H(0,56.8)=(−0.089835,5.042012)；运行不扣 H(0)（K-01）") {
    const CalibInfo info = sampleSlot0();  // 20261005 ZJH 样例
    Vec2 vOut;                             // 20261005 ZJH 投影结果
    REQUIRE(projectH(info.h, Vec2{0.0, 0.0}, &vOut));
    ALIGN_CHECK_NEAR(vOut.dX, -0.054568, 1e-12);  // 20261005 ZJH H(0) 不为 0
    ALIGN_CHECK_NEAR(vOut.dY, -0.040533, 1e-12);
    REQUIRE(projectH(info.h, Vec2{69.7652, 25.6726}, &vOut));
    ALIGN_CHECK_NEAR(vOut.dX, 6.1541, 1e-4);
    ALIGN_CHECK_NEAR(vOut.dY, 2.2802, 1e-4);
    REQUIRE(projectH(info.h, Vec2{56.8, 0.0}, &vOut));
    ALIGN_CHECK_NEAR(vOut.dX, 5.015242, 1e-6);
    ALIGN_CHECK_NEAR(vOut.dY, -0.014193, 1e-6);
    REQUIRE(projectH(info.h, Vec2{0.0, 56.8}, &vOut));
    ALIGN_CHECK_NEAR(vOut.dX, -0.089835, 1e-6);
    ALIGN_CHECK_NEAR(vOut.dY, 5.042012, 1e-6);
    // 20261005 ZJH K-01：在基准像点、基准轴位下换算，结果是 B + H(0)，不是 B
    const PlatformParam plat;  // 20261005 ZJH XYD 缺省
    CoordPos posOut;           // 20261005 ZJH 平台坐标
    REQUIRE(imageToPlatform(info, plat, CalibMarkPatternMode::Traditional, imagePoint(530.234836, 474.327389, 0.0), Axis3{}, &posOut) ==
            AlignStatus::Ok);
    ALIGN_CHECK_NEAR(posOut.vPos.dX, -11.769330 - 0.054568, 1e-9);
    ALIGN_CHECK_NEAR(posOut.vPos.dY, 3.252974 - 0.040533, 1e-9);
    // 20261005 ZJH 保存前归一 h8 = 1：整体缩放后归一回原值，投影不变
    Homography hScaled = info.h;
    for (double& dV : hScaled.arrH) {
        dV *= 3.0;  // 20261005 ZJH 齐次缩放
    }
    REQUIRE(normalizeH(&hScaled));
    CHECK(hScaled.arrH[8] == 1.0);
    ALIGN_CHECK_NEAR(hScaled.arrH[0], 0.089513, 1e-15);
    // 20261005 ZJH 射影分母 w 为 0：投影失败而不是给 Inf（X-05 原则）
    Homography hBad;
    hBad.arrH = {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 1.0, 0.0, 1.0};  // 20261005 ZJH w = x + 1
    CHECK_FALSE(projectH(hBad, Vec2{-1.0, 3.0}, &vOut));
    // 20261005 ZJH 求逆：H·H⁻¹ 投影回原点
    Homography hInv;
    REQUIRE(invertH(info.h, &hInv));
    CHECK(hInv.arrH[8] == 1.0);
    Vec2 vBack;
    REQUIRE(projectH(info.h, Vec2{12.5, -40.0}, &vOut));
    REQUIRE(projectH(hInv, vOut, &vBack));
    ALIGN_CHECK_NEAR(vBack.dX, 12.5, 1e-9);
    ALIGN_CHECK_NEAR(vBack.dY, -40.0, 1e-9);
    Homography hSingular;
    hSingular.arrH = {1.0, 2.0, 0.0, 2.0, 4.0, 0.0, 0.0, 0.0, 1.0};  // 20261005 ZJH 前两行线性相关
    CHECK_FALSE(invertH(hSingular, &hInv));
    CHECK_FALSE(inverseProjectH(hSingular, Vec2{1.0, 1.0}, &vOut));
}

TEST_CASE("S-NUM-07 平台角 = 图像角 + φ，不规范化：φ=170°、θ_img=30° → 200°（不是 −160°），辅助点角度同主点") {
    CalibInfo info = sampleSlot0();     // 20261005 ZJH 样例
    info.dImageToPlatformDeg = 170.0;   // 20261005 ZJH 2×2 型标定才会非零，这里人为设置
    const PlatformParam plat;           // 20261005 ZJH XYD 缺省
    CoordPos posOut;                    // 20261005 ZJH 平台坐标
    REQUIRE(imageToPlatform(info, plat, CalibMarkPatternMode::Traditional, imagePoint(600.0, 500.0, 30.0), Axis3{}, &posOut) ==
            AlignStatus::Ok);
    CHECK(posOut.dAngle == 200.0);
    for (std::size_t k = 0; k < 4; ++k) {
        CHECK(posOut.arrAuxAngle[k] == 200.0);
    }
}

TEST_CASE("S-PIX-01 主公式 P = B − Z(s⊙(a−Q)) + H(u−m)：样例槽 0、a=(2.0,1.0,0)、u=(600,500) → P=(−7.6152, 6.5331)（±1e-4）") {
    const CalibInfo info = sampleSlot0();  // 20261005 ZJH 样例
    const PlatformParam plat;              // 20261005 ZJH XYD、s=(+1,−1,−1)、SepFix
    CoordPos posOut;                       // 20261005 ZJH 平台坐标
    REQUIRE(imageToPlatform(info, plat, CalibMarkPatternMode::Traditional, imagePoint(600.0, 500.0, 0.0), Axis3{2.0, 1.0, 0.0},
                            &posOut) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(posOut.vPos.dX, -7.6152, 1e-4);
    ALIGN_CHECK_NEAR(posOut.vPos.dY, 6.5331, 1e-4);
    // 20261005 ZJH D 轴读数不参与（D 绕中心转，不移动中心）
    CoordPos posD;
    REQUIRE(imageToPlatform(info, plat, CalibMarkPatternMode::Traditional, imagePoint(600.0, 500.0, 0.0), Axis3{2.0, 1.0, 35.0}, &posD) ==
            AlignStatus::Ok);
    CHECK(posD.vPos.dX == posOut.vPos.dX);
    CHECK(posD.vPos.dY == posOut.vPos.dY);
    // 20261005 ZJH P1 范围外：非 XYD、相机不固定、全局二维码
    PlatformParam platXy = plat;
    platXy.eType = PlatformType::XY;
    CHECK(imageToPlatform(info, platXy, CalibMarkPatternMode::Traditional, imagePoint(1, 1, 0), Axis3{}, &posOut) == AlignStatus::NotSupported);
    PlatformParam platCam = plat;
    platCam.eCam = CamPlatformType::SepX;
    CHECK(imageToPlatform(info, platCam, CalibMarkPatternMode::Traditional, imagePoint(1, 1, 0), Axis3{}, &posOut) == AlignStatus::NotSupported);
    CHECK(imageToPlatform(info, plat, CalibMarkPatternMode::WholeDmCodeBoard, imagePoint(1, 1, 0), Axis3{}, &posOut) ==
          AlignStatus::NotSupported);
    CHECK(imageToPlatform(info, plat, CalibMarkPatternMode::Traditional, imagePoint(1, 1, 0), Axis3{}, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-02 清零规则 Z：XYD/UVW 保留；XDPY/XDPY1 只清 ΔY；XYPD/XY/X/Y 全清；手动二维码 / 棋盘格标定的位置全清") {
    const Vec2 vShift{1.0, 2.0};  // 20261005 ZJH 轴平移
    // 20261005 ZJH 走 default 分支的平台：模板标定保留、手动标定全清
    const PlatformType arrDefault[] = {PlatformType::XYD, PlatformType::X1X2Y, PlatformType::XY1Y2, PlatformType::X1X2Y1Y2,
                                       PlatformType::XD,  PlatformType::YD,    PlatformType::YX1X2PD, PlatformType::YDPX1X2,
                                       PlatformType::DXY, PlatformType::Unknown};
    for (const PlatformType eType : arrDefault) {
        INFO("type=", static_cast<int>(eType));
        const Vec2 vKeep = applyZeroRule(vShift, eType, CalibMarkPatternMode::Traditional);
        CHECK(vKeep.dX == 1.0);
        CHECK(vKeep.dY == 2.0);
        const Vec2 vDm = applyZeroRule(vShift, eType, CalibMarkPatternMode::DmCode);  // 20261005 ZJH 自动二维码不清
        CHECK(vDm.dX == 1.0);
        const Vec2 vManualDm = applyZeroRule(vShift, eType, CalibMarkPatternMode::ManualDmCode);
        CHECK(vManualDm.dX == 0.0);
        CHECK(vManualDm.dY == 0.0);
        const Vec2 vBoard = applyZeroRule(vShift, eType, CalibMarkPatternMode::ManualBoard);
        CHECK(vBoard.dX == 0.0);
        CHECK(vBoard.dY == 0.0);
    }
    // 20261005 ZJH XDPY / XDPY1：只清 ΔY，且优先于手动标定规则（case 在 default 之前）
    const PlatformType arrXdpy[] = {PlatformType::XDPY, PlatformType::XDPY1};
    for (const PlatformType eType : arrXdpy) {
        const Vec2 vOut = applyZeroRule(vShift, eType, CalibMarkPatternMode::ManualBoard);
        CHECK(vOut.dX == 1.0);
        CHECK(vOut.dY == 0.0);
    }
    // 20261005 ZJH XYPD / XY / X / Y：全清
    const PlatformType arrClear[] = {PlatformType::XYPD, PlatformType::XY, PlatformType::X, PlatformType::Y};
    for (const PlatformType eType : arrClear) {
        const Vec2 vOut = applyZeroRule(vShift, eType, CalibMarkPatternMode::Traditional);
        CHECK(vOut.dX == 0.0);
        CHECK(vOut.dY == 0.0);
    }
    // 20261005 ZJH 积分路径：XYD + 手动棋盘格 → 轴平移不参与（坐标系固定在靶标上）
    const CalibInfo info = sampleSlot0();
    CoordPos posA;
    CoordPos posB;
    REQUIRE(imageToPlatform(info, PlatformParam{}, CalibMarkPatternMode::ManualBoard, imagePoint(600, 500, 0), Axis3{2, 1, 0}, &posA) ==
            AlignStatus::Ok);
    REQUIRE(imageToPlatform(info, PlatformParam{}, CalibMarkPatternMode::ManualBoard, imagePoint(600, 500, 0), Axis3{}, &posB) ==
            AlignStatus::Ok);
    CHECK(posA.vPos.dX == posB.vPos.dX);
    CHECK(posA.vPos.dY == posB.vPos.dY);
}

TEST_CASE("S-PIX-03 换算校验：槽号越界 / 标定无效 / 畸变启用 / 像素映射分支都失败；主点与 4 个辅助点逐个换算（辅助点用主点角度），任一点失败整体失败") {
    std::vector<CalibInfo> vecCalib(4, sampleSlot0());  // 20261005 ZJH 4 个槽同一份样例
    std::vector<CalibParam> vecParam(2);                // 20261005 ZJH N=2 每位置一份参数
    const PlatformParam plat;                           // 20261005 ZJH XYD 缺省
    SlotLayout layout;                                  // 20261005 ZJH N=2、不分离、无扩展
    layout.nMarkNum = 2;
    CoordPos img = imagePoint(600.0, 500.0, 12.0);      // 20261005 ZJH 主点
    img.arrAux[0] = Vec2{610.0, 505.0};                 // 20261005 ZJH 辅助点 0
    img.arrAux[1] = Vec2{590.0, 495.0};                 // 20261005 ZJH 辅助点 1
    img.arrAuxAngle[0] = 77.0;                          // 20261005 ZJH 辅助点自带角度（BV 不用，换算时用主点角度）
    CoordPos posOut;                                    // 20261005 ZJH 输出
    REQUIRE(imageToPlatformSlot(vecCalib, vecParam, plat, layout, 1, img, Axis3{2.0, 1.0, 0.0}, &posOut) == AlignStatus::Ok);
    // 20261005 ZJH 辅助点与主点同公式：B' + H(aux − m)
    const CalibInfo& info = vecCalib[1];
    Vec2 vAux0;
    REQUIRE(projectH(info.h, img.arrAux[0] - info.vBenchImage, &vAux0));
    ALIGN_CHECK_NEAR(posOut.arrAux[0].dX, info.vBenchPlatform.dX - 2.0 + vAux0.dX, 1e-12);  // 20261005 ZJH ΔA=(2,−1)
    ALIGN_CHECK_NEAR(posOut.arrAux[0].dY, info.vBenchPlatform.dY + 1.0 + vAux0.dY, 1e-12);
    CHECK(posOut.arrAuxAngle[0] == 12.0);  // 20261005 ZJH 辅助点角度 = 主点角度 + φ(0)
    // 20261005 ZJH 未用的辅助点（缺省 (0,0)）BV 也照样换算
    Vec2 vAux3;
    REQUIRE(projectH(info.h, Vec2{} - info.vBenchImage, &vAux3));
    ALIGN_CHECK_NEAR(posOut.arrAux[3].dX, info.vBenchPlatform.dX - 2.0 + vAux3.dX, 1e-12);
    // 20261005 ZJH 槽号越界：扩展关时 < N
    CHECK(imageToPlatformSlot(vecCalib, vecParam, plat, layout, 2, img, Axis3{}, &posOut) == AlignStatus::InvalidArgument);
    CHECK(imageToPlatformSlot(vecCalib, vecParam, plat, layout, -1, img, Axis3{}, &posOut) == AlignStatus::InvalidArgument);
    // 20261005 ZJH 扩展开（Max=1）时 < N·2，且不能超出标定容器
    SlotLayout layoutEx = layout;
    layoutEx.bExtensionEnabled = true;
    layoutEx.nExtensionMax = 1;
    CHECK(imageToPlatformSlot(vecCalib, vecParam, plat, layoutEx, 3, img, Axis3{}, &posOut) == AlignStatus::Ok);
    CHECK(imageToPlatformSlot(vecCalib, vecParam, plat, layoutEx, 4, img, Axis3{}, &posOut) == AlignStatus::InvalidArgument);
    std::vector<CalibInfo> vecShort(1, sampleSlot0());
    CHECK(imageToPlatformSlot(vecShort, vecParam, plat, layout, 1, img, Axis3{}, &posOut) == AlignStatus::InvalidArgument);
    // 20261005 ZJH 标定参数按 r = c mod N 取，缺了就失败
    std::vector<CalibParam> vecParamShort(1);
    CHECK(imageToPlatformSlot(vecCalib, vecParamShort, plat, layout, 1, img, Axis3{}, &posOut) == AlignStatus::InvalidArgument);
    // 20261005 ZJH 标定无效：不读目标平台坐标时失败，读的时候放行（BAT:38150-38156）
    std::vector<CalibInfo> vecInvalid = vecCalib;
    vecInvalid[1].bValid = false;
    CHECK(imageToPlatformSlot(vecInvalid, vecParam, plat, layout, 1, img, Axis3{}, &posOut) == AlignStatus::CalibInvalid);
    SlotLayout layoutRead = layout;
    layoutRead.bReadTargetPlatformPos = true;
    CHECK(imageToPlatformSlot(vecInvalid, vecParam, plat, layoutRead, 1, img, Axis3{}, &posOut) == AlignStatus::Ok);
    // 20261005 ZJH 该位置启用畸变：P1 不支持，不静默跳过（S-CAL-13）
    std::vector<CalibParam> vecParamDis = vecParam;
    vecParamDis[1].nEnableDisCor = 1;
    CHECK(imageToPlatformSlot(vecCalib, vecParamDis, plat, layout, 1, img, Axis3{}, &posOut) == AlignStatus::NotSupported);
    // 20261005 ZJH 分离 + 像素映射：目标槽走映射分支（P6），对象槽照常
    SlotLayout layoutMap;
    layoutMap.nMarkNum = 4;
    layoutMap.bSeparate = true;
    layoutMap.bSeparatePixelMap = true;
    std::vector<CalibParam> vecParam4(4);
    CHECK(imageToPlatformSlot(vecCalib, vecParam4, plat, layoutMap, 2, img, Axis3{}, &posOut) == AlignStatus::NotSupported);
    CHECK(imageToPlatformSlot(vecCalib, vecParam4, plat, layoutMap, 1, img, Axis3{}, &posOut) == AlignStatus::Ok);
    // 20261005 ZJH 任一辅助点失败整体失败、不写输出：H 的 w = x + 1，辅助点 2 的 Δu.x = −1
    CalibInfo infoW;
    infoW.h.arrH = {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 1.0, 0.0, 1.0};
    infoW.bValid = true;
    CoordPos imgW = imagePoint(5.0, 5.0, 0.0);
    imgW.arrAux[2] = Vec2{-1.0, 3.0};
    CoordPos posKeep;
    posKeep.vPos = Vec2{42.0, 42.0};
    CHECK(imageToPlatform(infoW, plat, CalibMarkPatternMode::Traditional, imgW, Axis3{}, &posKeep) == AlignStatus::Singular);
    CHECK(posKeep.vPos.dX == 42.0);
}

TEST_CASE("S-PIX-04 槽下标 c=i+N·e；分离时对象槽 [0,N/2)、目标槽 [N/2,N)；eAlignOnObject 时目标槽换算改用对象槽的 Q") {
    CHECK(calibSlotIndex(1, 2, 0) == 1);  // 20261005 ZJH 扩展关 e=0
    CHECK(calibSlotIndex(1, 2, 3) == 7);  // 20261005 ZJH 1 + 2·3
    CHECK_FALSE(isTargetSlot(0, 4, true));
    CHECK_FALSE(isTargetSlot(1, 4, true));
    CHECK(isTargetSlot(2, 4, true));
    CHECK(isTargetSlot(3, 4, true));
    CHECK(isTargetSlot(6, 4, true));   // 20261005 ZJH 扩展块 1 的目标槽
    CHECK_FALSE(isTargetSlot(2, 4, false));  // 20261005 ZJH 不分离没有目标槽
    // 20261005 ZJH eAlignOnObject：分离、读轴关联、非 XYPD、目标槽 → Q 换成对象槽 c − N/2 的
    std::vector<CalibInfo> vecCalib(4, sampleSlot0());
    vecCalib[0].axisBench = Axis3{10.0, 0.0, 0.0};  // 20261005 ZJH 对象槽 0 的 Q
    vecCalib[2].axisBench = Axis3{50.0, 0.0, 0.0};  // 20261005 ZJH 目标槽 2 的 Q（贴合位）
    const std::vector<CalibParam> vecParam(4);
    const PlatformParam plat;
    SlotLayout layout;
    layout.nMarkNum = 4;
    layout.bSeparate = true;
    layout.eTarAutoCalib = TargetAutoCalibAlignMode::OnObject;
    const CoordPos img = imagePoint(600.0, 500.0, 0.0);
    const Axis3 axisCur{12.0, 0.0, 0.0};
    CoordPos posSlot;
    REQUIRE(imageToPlatformSlot(vecCalib, vecParam, plat, layout, 2, img, axisCur, &posSlot) == AlignStatus::Ok);
    CoordPos posExpect;
    REQUIRE(imageToPlatform(vecCalib[2], plat, CalibMarkPatternMode::Traditional, img, axisCur, &posExpect, &vecCalib[0].axisBench) ==
            AlignStatus::Ok);
    CHECK(posSlot.vPos.dX == posExpect.vPos.dX);  // 20261005 ZJH 与显式传对象槽 Q 的结果逐位相同
    CHECK(posSlot.vPos.dY == posExpect.vPos.dY);
    // 20261005 ZJH 缺省模式用本槽 Q：结果相差 s_X·(50 − 10) = 40 mm
    layout.eTarAutoCalib = TargetAutoCalibAlignMode::Default;
    CoordPos posOwn;
    REQUIRE(imageToPlatformSlot(vecCalib, vecParam, plat, layout, 2, img, axisCur, &posOwn) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(posOwn.vPos.dX - posSlot.vPos.dX, 40.0, 1e-9);
    // 20261005 ZJH 对象槽不受影响
    layout.eTarAutoCalib = TargetAutoCalibAlignMode::OnObject;
    CoordPos posObj;
    REQUIRE(imageToPlatformSlot(vecCalib, vecParam, plat, layout, 0, img, axisCur, &posObj) == AlignStatus::Ok);
    CoordPos posObjDirect;
    REQUIRE(imageToPlatform(vecCalib[0], plat, CalibMarkPatternMode::Traditional, img, axisCur, &posObjDirect) == AlignStatus::Ok);
    CHECK(posObj.vPos.dX == posObjDirect.vPos.dX);
}

TEST_CASE("S-PIX-05 逆变换与主公式互逆：同轴位下 Img(Plat(u)) = u（±1e-6 px），手动标定清零时也互逆") {
    const CalibInfo info = sampleSlot0();  // 20261005 ZJH 样例
    const PlatformParam plat;              // 20261005 ZJH XYD 缺省
    const Vec2 arrU[] = {{600.0, 500.0}, {100.0, 900.0}, {530.234836, 474.327389}, {1279.5, 3.25}};  // 20261005 ZJH 一组像点
    const Axis3 arrAxis[] = {{0.0, 0.0, 0.0}, {2.0, 1.0, 0.0}, {-7.5, 13.25, 4.0}};                 // 20261005 ZJH 一组轴位
    const CalibMarkPatternMode arrMode[] = {CalibMarkPatternMode::Traditional, CalibMarkPatternMode::ManualBoard};
    for (const CalibMarkPatternMode eMode : arrMode) {
        for (const Axis3& axis : arrAxis) {
            for (const Vec2& vU : arrU) {
                CoordPos posPlat;  // 20261005 ZJH 正向
                REQUIRE(imageToPlatform(info, plat, eMode, imagePoint(vU.dX, vU.dY, 0.0), axis, &posPlat) == AlignStatus::Ok);
                Vec2 vBack;  // 20261005 ZJH 逆向
                REQUIRE(platformToImage(info, plat, eMode, posPlat.vPos, axis, &vBack) == AlignStatus::Ok);
                INFO("u=(", vU.dX, ",", vU.dY, ") mode=", static_cast<int>(eMode));
                ALIGN_CHECK_NEAR(vBack.dX, vU.dX, 1e-6);
                ALIGN_CHECK_NEAR(vBack.dY, vU.dY, 1e-6);
            }
        }
    }
    Vec2 vOut;
    CHECK(platformToImage(info, plat, CalibMarkPatternMode::Traditional, Vec2{}, Axis3{}, nullptr) == AlignStatus::InvalidArgument);
    PlatformParam platXy = plat;
    platXy.eType = PlatformType::XY;
    CHECK(platformToImage(info, platXy, CalibMarkPatternMode::Traditional, Vec2{}, Axis3{}, &vOut) == AlignStatus::NotSupported);
}

TEST_CASE("S-PIX-06 目标轴修正 T'=T−s⊙(A_obj−A_tar)：s=(+1,−1)、A_obj=(100,50)、A_tar=(103,48)、T=(1,1) → T'=(4,3)；主点辅助点一起平移、角度不动；规则表") {
    const AxisSign sign;                                 // 20261005 ZJH (+1,−1,−1)
    const std::vector<Axis3> vecObj = {{100.0, 50.0, 0.0}};  // 20261005 ZJH 对象拍照轴位（Case1 不随平台 → 取最后一个）
    const Axis3 axisTar{103.0, 48.0, 0.0};               // 20261005 ZJH 目标拍照轴位
    TargetAxisRule rule;                                 // 20261005 ZJH Case1、XYD、不随平台
    Vec2 vDelta;                                         // 20261005 ZJH 修正量
    REQUIRE(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, rule, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == -3.0);  // 20261005 ZJH +1·(100−103)
    CHECK(vDelta.dY == -2.0);  // 20261005 ZJH −1·(50−48)
    CoordPos posT = imagePoint(1.0, 1.0, 33.0);  // 20261005 ZJH 目标点 T（平台坐标）
    posT.arrAux[1] = Vec2{2.0, -1.0};
    const CoordPos posFixed = applyTargetAxisCorrection(posT, vDelta);
    CHECK(posFixed.vPos.dX == 4.0);
    CHECK(posFixed.vPos.dY == 3.0);
    CHECK(posFixed.arrAux[1].dX == 5.0);   // 20261005 ZJH 辅助点同步
    CHECK(posFixed.arrAux[1].dY == 1.0);
    CHECK(posFixed.dAngle == 33.0);        // 20261005 ZJH 角度不动
    // 20261005 ZJH XDPY / XDPY1：Δy = 0
    TargetAxisRule ruleXdpy = rule;
    ruleXdpy.eType = PlatformType::XDPY;
    REQUIRE(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, ruleXdpy, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == -3.0);
    CHECK(vDelta.dY == 0.0);
    // 20261005 ZJH XYPD / X / Y：不修
    TargetAxisRule ruleXypd = rule;
    ruleXypd.eType = PlatformType::XYPD;
    REQUIRE(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, ruleXypd, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 0.0);
    CHECK(vDelta.dY == 0.0);
    // 20261005 ZJH XY Case1：单相机多 Mark 未焊接 → −s⊙(A_obj,last − A_tar)（反号）；否则 0
    TargetAxisRule ruleXy = rule;
    ruleXy.eType = PlatformType::XY;
    REQUIRE(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, ruleXy, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 0.0);
    ruleXy.bXySingleCamMultiMarkNoWeld = true;
    REQUIRE(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, ruleXy, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 3.0);
    CHECK(vDelta.dY == 2.0);
    // 20261005 ZJH XYD Case1 手动标定：不修
    TargetAxisRule ruleManual = rule;
    ruleManual.bManualCalibMode = true;
    REQUIRE(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, ruleManual, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 0.0);
    // 20261005 ZJH Case2：不随平台取 [K/2 − 1]，随平台取 [i mod N/2]
    const std::vector<Axis3> vecObj4 = {{100.0, 50.0, 0.0}, {101.0, 51.0, 0.0}, {7.0, 7.0, 0.0}, {8.0, 8.0, 0.0}};
    TargetAxisRule rule2;
    rule2.eCase = AlignCase::Separate;
    REQUIRE(targetAxisCorrection(vecObj4, axisTar, 2, 4, sign, rule2, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == -2.0);  // 20261005 ZJH [4/2 − 1] = [1] = (101,51)：+1·(101−103)
    CHECK(vDelta.dY == -3.0);  // 20261005 ZJH −1·(51−48)
    rule2.eTargetMove = TargetMoveType::MoveByPlatform;
    REQUIRE(targetAxisCorrection(vecObj4, axisTar, 2, 4, sign, rule2, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == -3.0);  // 20261005 ZJH 2 mod 2 = 0 → (100,50)
    REQUIRE(targetAxisCorrection(vecObj4, axisTar, 3, 4, sign, rule2, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == -2.0);  // 20261005 ZJH 3 mod 2 = 1 → (101,51)
    // 20261005 ZJH Case2：固定虚拟坐标 ∧ 像素映射、或手动标定 → 不修；XY → 不修
    TargetAxisRule rule2Map = rule2;
    rule2Map.bFixedVirtualPixelMap = true;
    REQUIRE(targetAxisCorrection(vecObj4, axisTar, 2, 4, sign, rule2Map, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 0.0);
    // 20261005 ZJH Case2 目标固定补偿：再扣 s⊙(Q_obj,0 − Q_tar,N/2)，平台规则之后执行（XY 清零后也照扣）
    TargetAxisRule rule2Fix = rule2;
    rule2Fix.eType = PlatformType::XY;
    rule2Fix.bEnableTargetFixOffset = true;
    rule2Fix.axisObjCalib0 = Axis3{10.0, 20.0, 0.0};
    rule2Fix.axisTarCalibHalf = Axis3{12.0, 25.0, 0.0};
    REQUIRE(targetAxisCorrection(vecObj4, axisTar, 2, 4, sign, rule2Fix, &vDelta) == AlignStatus::Ok);
    CHECK(vDelta.dX == 2.0);   // 20261005 ZJH 0 − (+1·(10−12))
    CHECK(vDelta.dY == -5.0);  // 20261005 ZJH 0 − (−1·(20−25))
    // 20261005 ZJH 对象轴位下标规则与越界（BV 会越界访问，这里返回 −1 / InvalidArgument）
    CHECK(objectAxisIndexForTarget(AlignCase::NotSeparate, TargetMoveType::MoveByPlatform, 1, 2, 2) == 1);
    CHECK(objectAxisIndexForTarget(AlignCase::NotSeparate, TargetMoveType::NoMove, 0, 2, 3) == 2);
    CHECK(objectAxisIndexForTarget(AlignCase::NotSeparate, TargetMoveType::MoveByPlatform, 5, 2, 2) == -1);
    CHECK(objectAxisIndexForTarget(AlignCase::Separate, TargetMoveType::NoMove, 2, 4, 4) == 1);
    CHECK(objectAxisIndexForTarget(AlignCase::Separate, TargetMoveType::MoveByPlatform, 3, 4, 4) == 1);
    CHECK(objectAxisIndexForTarget(AlignCase::Separate, TargetMoveType::NoMove, 2, 4, 1) == -1);
    CHECK(targetAxisCorrection({}, axisTar, 0, 2, sign, rule, &vDelta) == AlignStatus::InvalidArgument);
    CHECK(targetAxisCorrection(vecObj, axisTar, 0, 2, sign, rule, nullptr) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-07 对象平台坐标换算失败也置 OK（K-11）：失败位置保持上一次的平台坐标、OK 恒真，对位错误码 −5 不出现") {
    // 20261005 ZJH N=2 不分离：槽 0 是样例（换算成功），槽 1 标定无效（换算失败）
    std::vector<CalibInfo> vecCalib(2, sampleSlot0());  // 20261005 ZJH 两个槽
    REQUIRE(vecCalib.size() == 2u);
    vecCalib[1].bValid = false;                          // 20261005 ZJH 槽 1 无效 → CalibInvalid
    const std::vector<CalibParam> vecParam(2);           // 20261005 ZJH 每位置一份缺省参数
    const PlatformParam plat;                            // 20261005 ZJH XYD、s=(+1,−1,−1)、SepFix
    SlotLayout layout;                                   // 20261005 ZJH N=2、不分离、无扩展
    layout.nMarkNum = 2;
    const std::vector<CoordPos> vecImg = {imagePoint(600.0, 500.0, 0.0), imagePoint(600.0, 500.0, 0.0)};  // 20261005 ZJH 两张搜索结果
    const std::vector<Axis3> vecAxis = {Axis3{2.0, 1.0, 0.0}, Axis3{2.0, 1.0, 0.0}};                    // 20261005 ZJH 两个拍照轴位
    std::vector<CoordPos> vecPlat(2);          // 20261005 ZJH 对象平台坐标的「上一次的值」（BV 成员里的旧值）
    REQUIRE(vecPlat.size() == 2u);
    vecPlat[0].vPos = Vec2{99.0, 99.0};        // 20261005 ZJH 位置 0 旧值（本次会被覆盖）
    vecPlat[1].vPos = Vec2{55.0, 66.0};        // 20261005 ZJH 位置 1 旧值（本次换算失败，应原样保留）
    std::vector<bool> vecOk;                   // 20261005 ZJH OK 标志
    std::vector<AlignStatus> vecStatus;        // 20261005 ZJH 逐位置换算状态
    REQUIRE(objectPlatformPosForAlign(vecCalib, vecParam, plat, layout, 0, vecImg, vecAxis, &vecPlat, &vecOk, &vecStatus) ==
            AlignStatus::Ok);
    REQUIRE(vecOk.size() == 2u);
    REQUIRE(vecStatus.size() == 2u);
    // 20261005 ZJH 位置 0：换算成功，结果同 S-PIX-01 的样例 (−7.6152, 6.5331)
    CHECK(vecStatus[0] == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(vecPlat[0].vPos.dX, -7.6152, 1e-4);
    ALIGN_CHECK_NEAR(vecPlat[0].vPos.dY, 6.5331, 1e-4);
    // 20261005 ZJH 位置 1：换算失败（标定无效），平台坐标保持旧值，但 OK 仍为真（K-11）
    CHECK(vecStatus[1] == AlignStatus::CalibInvalid);
    CHECK(vecPlat[1].vPos.dX == 55.0);
    CHECK(vecPlat[1].vPos.dY == 66.0);
    CHECK(vecOk[0]);
    CHECK(vecOk[1]);
    // 20261005 ZJH 扩展号越界（扩展关时槽 i + N·1 ≥ N）：两个位置都换算失败，照样全部置 OK、全部保持旧值
    std::vector<CoordPos> vecPlatEx(2);        // 20261005 ZJH 旧值
    REQUIRE(vecPlatEx.size() == 2u);
    vecPlatEx[0].vPos = Vec2{1.0, 2.0};
    vecPlatEx[1].vPos = Vec2{3.0, 4.0};
    REQUIRE(objectPlatformPosForAlign(vecCalib, vecParam, plat, layout, 1, vecImg, vecAxis, &vecPlatEx, &vecOk, &vecStatus) ==
            AlignStatus::Ok);
    REQUIRE(vecOk.size() == 2u);
    REQUIRE(vecStatus.size() == 2u);
    CHECK(vecStatus[0] == AlignStatus::InvalidArgument);
    CHECK(vecStatus[1] == AlignStatus::InvalidArgument);
    CHECK(vecPlatEx[0].vPos.dX == 1.0);
    CHECK(vecPlatEx[1].vPos.dY == 4.0);
    CHECK(vecOk[0]);
    CHECK(vecOk[1]);
    // 20261005 ZJH 逐位置状态输出可空
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, plat, layout, 0, vecImg, vecAxis, &vecPlat, &vecOk) == AlignStatus::Ok);
    // 20261005 ZJH P1 范围外整体拒绝（不让 K-11 拿旧值静默继续）：非 XYD、相机装在轴上
    PlatformParam platXy = plat;
    platXy.eType = PlatformType::XY;
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, platXy, layout, 0, vecImg, vecAxis, &vecPlat, &vecOk) ==
          AlignStatus::NotSupported);
    PlatformParam platCam = plat;
    platCam.eCam = CamPlatformType::SepX;
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, platCam, layout, 0, vecImg, vecAxis, &vecPlat, &vecOk) ==
          AlignStatus::NotSupported);
    // 20261005 ZJH 参数非法：输出空、N ≤ 0、输入个数不足 N（BV .at() 会抛异常）
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, plat, layout, 0, vecImg, vecAxis, nullptr, &vecOk) ==
          AlignStatus::InvalidArgument);
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, plat, layout, 0, vecImg, vecAxis, &vecPlat, nullptr) ==
          AlignStatus::InvalidArgument);
    SlotLayout layoutZero;                     // 20261005 ZJH N = 0
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, plat, layoutZero, 0, vecImg, vecAxis, &vecPlat, &vecOk) ==
          AlignStatus::InvalidArgument);
    const std::vector<Axis3> vecAxisShort(1);  // 20261005 ZJH 轴位只有 1 个
    CHECK(objectPlatformPosForAlign(vecCalib, vecParam, plat, layout, 0, vecImg, vecAxisShort, &vecPlat, &vecOk) ==
          AlignStatus::InvalidArgument);
}

TEST_CASE("S-PIX-10 对位错误码 −1…−10 ↔ 界面 7100…7109，文本前缀 \"Err:%d \"") {
    CHECK(alignErrorUiCode(AlignError::CalibEmpty) == 7100);
    CHECK(alignErrorUiCode(AlignError::CalibInvalid) == 7101);
    CHECK(alignErrorUiCode(AlignError::ObjectSearchNotAllOk) == 7102);
    CHECK(alignErrorUiCode(AlignError::TargetSearchNotAllOk) == 7103);
    CHECK(alignErrorUiCode(AlignError::ObjectPlatformCalcFailed) == 7104);
    CHECK(alignErrorUiCode(AlignError::ObjectRestructFailed) == 7105);
    CHECK(alignErrorUiCode(AlignError::ObjectOffsetFailed) == 7106);
    CHECK(alignErrorUiCode(AlignError::TargetPlatformCalcFailed) == 7107);
    CHECK(alignErrorUiCode(AlignError::TargetRestructFailed) == 7108);
    CHECK(alignErrorUiCode(AlignError::PlatformOffsetCalcFailed) == 7109);
    CHECK(alignErrorUiCode(AlignError::None) == 0);
    CHECK(static_cast<int>(AlignError::CalibEmpty) == -1);              // 20261005 ZJH 整数值与 BV 一一对应
    CHECK(static_cast<int>(AlignError::PlatformOffsetCalcFailed) == -10);
    CHECK(alignErrorPrefix(AlignError::ObjectSearchNotAllOk) == std::string("Err:-3 "));
    AlignError eErr = AlignError::None;  // 20261005 ZJH 整数 → 枚举
    REQUIRE(alignErrorFromInt(-5, &eErr));
    CHECK(eErr == AlignError::ObjectPlatformCalcFailed);
    REQUIRE(alignErrorFromInt(0, &eErr));
    CHECK(eErr == AlignError::None);
    CHECK_FALSE(alignErrorFromInt(-11, &eErr));
    CHECK_FALSE(alignErrorFromInt(1, &eErr));
    CHECK_FALSE(alignErrorFromInt(-1, nullptr));
}

namespace {
// 20261014 ZJH Q10b-T1 随动相机的几何真值：像素偏移 → 平台偏移的线性映射 L（0.01 mm/px、转 17°），基准像点 m、手眼偏置 B、标定基准位 Q。
// 相机看到的平台坐标 P = R(θc)·(B + L(u − m))，P = 世界点（机台系）− s⊙a；眼在手上 θc = s_D·(a_d − Q_d)，随 XY 时 θc = 0
struct FollowTruth {
    double dL[4] = {0.0, 0.0, 0.0, 0.0};   // 20261014 ZJH L 行主序
    Vec2 vM{1224.0, 1024.0};               // 20261014 ZJH 基准像点 m
    Vec2 vB{35.0, -12.0};                  // 20261014 ZJH 手眼偏置 B（标定朝向下）
    Axis3 axisQ{100.0, 50.0, 10.0};        // 20261014 ZJH 标定基准位 Q
    FollowTruth() {
        const double dRad = 17.0 * 3.14159265358979323846 / 180.0;
        dL[0] = 0.01 * std::cos(dRad);
        dL[1] = -0.01 * std::sin(dRad);
        dL[2] = 0.01 * std::sin(dRad);
        dL[3] = 0.01 * std::cos(dRad);
    }
    CalibInfo calib() const {
        CalibInfo c;
        c.h.arrH = {dL[0], dL[1], 0.0, dL[2], dL[3], 0.0, 0.0, 0.0, 1.0};
        c.vBenchPlatform = vB;
        c.vBenchImage = vM;
        c.axisBench = axisQ;
        c.dImageToPlatformDeg = 0.0;
        c.bValid = true;
        return c;
    }
    // 20261014 ZJH 相机转角 θc（随 XY 恒 0）
    double turnOf(const Axis3& a, const PlatformParam& plat, bool bRot) const {
        if (!bRot) return 0.0;
        return plat.sign.nD < 0 ? -(a.dD - axisQ.dD) : (a.dD - axisQ.dD);
    }
    // 20261014 ZJH 世界点 W（机台系）在轴位 a 拍到的像：P = W − s⊙a，V = R(−θc)·P，u = m + L⁻¹(V − B)
    Vec2 imageOf(const Vec2& vW, const Axis3& a, const PlatformParam& plat, bool bRot) const {
        const Vec2 vC = axisDeltaToPlatformXY(Vec2{a.dX, a.dY}, plat.sign);   // 20261014 ZJH 旋转中心的机台坐标
        const Vec2 vV = rotateDeg(vW - vC, -turnOf(a, plat, bRot)) - vB;      // 20261014 ZJH V − B = L(u − m)
        const double dDet = dL[0] * dL[3] - dL[1] * dL[2];
        return Vec2{vM.dX + (dL[3] * vV.dX - dL[1] * vV.dY) / dDet, vM.dY + (-dL[2] * vV.dX + dL[0] * vV.dY) / dDet};
    }
};
}   // namespace

// 20261014 ZJH Q10b-T1（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §1、裁定 Q10b-R1 / R2）：随动相机的换算——
// 随 XY（ShareXY）：P = B + H(u − m)，拍照轴位不进式子；眼在手上（ShareXYD）：P = R(θc)·(B + H(u − m))、角度加 θc，θc = s_D·(a_d − Q_d)。
// 世界里固定的 Mark 在几个拍照位姿下拍，换算回机台系（P + s⊙a）都落回同一点；逆变换回到原像点；辅助点同样转
TEST_CASE("Q10b-T1 follow cameras: ShareXY drops the capture shift, ShareXYD also turns with D; a world-fixed mark maps back to the same machine point from any pose") {
    const FollowTruth t;
    const CalibInfo info = t.calib();
    const Vec2 vW{140.0, 30.0};   // 20261014 ZJH 世界里固定的 Mark（机台系）
    const Axis3 arrPose[] = {Axis3{100.0, 50.0, 10.0}, Axis3{103.5, 47.0, 10.0}, Axis3{98.0, 52.5, 17.5}, Axis3{101.0, 49.0, -4.0}};
    for (const bool bRot : {false, true}) {
        for (const int nSignD : {1, -1}) {
            INFO("rot " << bRot << " sD " << nSignD);
            PlatformParam plat;
            plat.sign = AxisSign{1, -1, nSignD};
            plat.eCam = bRot ? CamPlatformType::ShareXYD : CamPlatformType::ShareXY;
            for (const Axis3& a : arrPose) {
                // 20261014 ZJH Q10b 评审 A-M4：图里的角度由世界角造——世界角 25° 在相机里 = 25 − φ − θc（相机跟着转了 θc）
                const double dWorldDeg = 25.0;
                CoordPos img = imagePoint(0.0, 0.0, dWorldDeg - info.dImageToPlatformDeg - t.turnOf(a, plat, bRot));
                img.vPos = t.imageOf(vW, a, plat, bRot);
                for (std::size_t k = 0; k < 4; ++k) img.arrAux[k] = img.vPos + Vec2{10.0 * static_cast<double>(k + 1), 0.0};
                CoordPos out;
                REQUIRE(imageToPlatform(info, plat, CalibMarkPatternMode::Traditional, img, a, &out) == AlignStatus::Ok);
                const Vec2 vMachine = out.vPos + axisDeltaToPlatformXY(Vec2{a.dX, a.dY}, plat.sign);   // 20261014 ZJH 机台系 = P + s⊙a
                ALIGN_CHECK_NEAR(vMachine.dX, vW.dX, 1e-9);
                ALIGN_CHECK_NEAR(vMachine.dY, vW.dY, 1e-9);
                const double dTurn = t.turnOf(a, plat, bRot);
                ALIGN_CHECK_NEAR(out.dAngle, dWorldDeg, 1e-12);   // 20261014 ZJH 角度换回世界角（加了相机转角）
                // 20261014 ZJH 辅助点：同一个变换（与主点的差 = R(θc)·L·Δu）
                const Vec2 vAuxExpect = rotateDeg(Vec2{t.dL[0] * 10.0, t.dL[2] * 10.0}, dTurn);
                ALIGN_CHECK_NEAR(out.arrAux[0].dX - out.vPos.dX, vAuxExpect.dX, 1e-9);
                ALIGN_CHECK_NEAR(out.arrAux[0].dY - out.vPos.dY, vAuxExpect.dY, 1e-9);
                Vec2 vBack;
                REQUIRE(platformToImage(info, plat, CalibMarkPatternMode::Traditional, out.vPos, a, &vBack) == AlignStatus::Ok);
                ALIGN_CHECK_NEAR(vBack.dX, img.vPos.dX, 1e-6);
                ALIGN_CHECK_NEAR(vBack.dY, img.vPos.dY, 1e-6);
            }
        }
    }
    // 20261014 ZJH 固定相机照旧：同一个像点换算与拍照轴位有关（减 s⊙(a − Q)）——与随 XY 区分开
    PlatformParam platFix;
    CoordPos o1;
    CoordPos o2;
    REQUIRE(imageToPlatform(info, platFix, CalibMarkPatternMode::Traditional, imagePoint(1300.0, 1000.0, 0.0), Axis3{100.0, 50.0, 10.0}, &o1) == AlignStatus::Ok);
    REQUIRE(imageToPlatform(info, platFix, CalibMarkPatternMode::Traditional, imagePoint(1300.0, 1000.0, 0.0), Axis3{103.0, 50.0, 10.0}, &o2) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(o2.vPos.dX - o1.vPos.dX, -3.0, 1e-12);
    PlatformParam platXy;
    platXy.eCam = CamPlatformType::ShareXY;
    REQUIRE(imageToPlatform(info, platXy, CalibMarkPatternMode::Traditional, imagePoint(1300.0, 1000.0, 0.0), Axis3{100.0, 50.0, 10.0}, &o1) == AlignStatus::Ok);
    REQUIRE(imageToPlatform(info, platXy, CalibMarkPatternMode::Traditional, imagePoint(1300.0, 1000.0, 0.0), Axis3{103.0, 50.0, 10.0}, &o2) == AlignStatus::Ok);
    CHECK(o2.vPos.dX == o1.vPos.dX);   // 20261014 ZJH 随 XY：同一像点、不同轴位，平台坐标一样
    // 20261014 ZJH 别的相机安装方式照旧不支持
    PlatformParam platSep;
    platSep.eCam = CamPlatformType::SepXY;
    CHECK(imageToPlatform(info, platSep, CalibMarkPatternMode::Traditional, imagePoint(1, 1, 0), Axis3{}, &o1) == AlignStatus::NotSupported);
}
