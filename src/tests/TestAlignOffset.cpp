// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位补偿的规格用例（S-OFS-01…S-OFS-06，附 S-NUM-03）。
// 数值取自 docs/reference/bettervision/02-对位算法库与标定数学.md §2.6.7（Mark 坐标系例）、07 章 R-26、10 章 §3.4；
// 平台坐标系 / 混合坐标系的期望值按 02 §2.6.3 表的公式用 Python 双精度独立复算
#include <doctest/doctest.h>
#include "AlignTestSupport.h"  // ALIGN_CHECK_NEAR、出厂样例标定数据（全部对位用例共用一份）
#include "AlignAngle.h"
#include "AlignOffset.h"
#include "AlignSolve.h"
#include <cmath>    // std::fabs
#include <vector>   // std::vector

using namespace quartz::align;

namespace {

// 20261005 ZJH 02 §2.6.7 的对象两点（2v2 方式 0），主点带非零角度、辅助点按主点 ±(1,0) 摆放，用来验辅助点与 K-05
std::vector<CoordPos> sampleObjects() {
    CoordPos pos0;                       // 20261005 ZJH P0
    pos0.vPos = Vec2{-20.0, 5.0};        // 20261005 ZJH 主点
    pos0.dAngle = 1.5;                   // 20261005 ZJH 线角（补偿后应清零）
    pos0.arrAux[0] = Vec2{-21.0, 5.0};   // 20261005 ZJH aux0
    pos0.arrAux[1] = Vec2{-19.0, 5.0};   // 20261005 ZJH aux1
    pos0.arrAuxAngle[0] = 2.5;           // 20261005 ZJH 辅助角（补偿后应清零）
    CoordPos pos1;                       // 20261005 ZJH P1
    pos1.vPos = Vec2{20.0, 5.5};         // 20261005 ZJH 主点
    pos1.dAngle = -1.5;                  // 20261005 ZJH 线角
    pos1.arrAux[0] = Vec2{19.0, 5.5};    // 20261005 ZJH aux0
    pos1.arrAux[1] = Vec2{21.0, 5.5};    // 20261005 ZJH aux1
    return {pos0, pos1};                 // 20261005 ZJH 返回
}

// 20261005 ZJH 02 §2.6.7 的补偿：(dx, dy, D) = (0.1, −0.05, 0.2°)，放在当前组，基础补偿 0
OffsetCompensationParam sampleParam(OffsetCoordType eCoord) {
    OffsetCompensationParam param;              // 20261005 ZJH 缺省：无取反 / 对调、非内部基准
    param.cur = OffsetEntry{0.1, -0.05, 0.2};   // 20261005 ZJH 当前组
    param.eCoord = eCoord;                      // 20261005 ZJH 坐标系类型
    return param;                               // 20261005 ZJH 返回
}

}  // namespace

TEST_CASE("S-OFS-01 补偿合成：Base=(0.1,0.2,0.3)、Offset[2]=(0.01,0,0)、Y 取反、XSetting=1 → (−0.2, 0.11, 0.3)；先取反后对调") {
    std::vector<OffsetEntry> vecGroups(kOffsetGroupCount);  // 20261005 ZJH 25 组补偿表
    REQUIRE(vecGroups.size() == 25u);
    vecGroups[2] = OffsetEntry{0.01, 0.0, 0.0};             // 20261005 ZJH 第 3 组（PLC 写 3 → 内部 2）
    const OffsetEntry base{0.1, 0.2, 0.3};                  // 20261005 ZJH 基础补偿
    OffsetDirectionFlags flags;                             // 20261005 ZJH Y 取反 + X/Y 对调
    flags.bReverseY = true;
    flags.bSwapXY = true;
    const OffsetEntry cur = offsetEntryAt(vecGroups, plcCodeToIndex(3));
    const OffsetEntry sum = composeOffset(cur, base, OffsetEntry{}, false, flags);
    ALIGN_CHECK_NEAR(sum.dX, -0.2, 1e-12);
    ALIGN_CHECK_NEAR(sum.dY, 0.11, 1e-12);
    ALIGN_CHECK_NEAR(sum.dD, 0.3, 1e-12);
    // 20261005 ZJH 顺序验证：若先对调后取反会得 (0.2, −0.11)，这里必须是 (−0.2, 0.11)
    CHECK(sum.dX < 0.0);
    // 20261005 ZJH D 取反只翻角
    flags = OffsetDirectionFlags{};
    flags.bReverseD = true;
    CHECK(composeOffset(cur, base, OffsetEntry{}, false, flags).dD == -0.3);
    // 20261005 ZJH 内部基准对位：改用基准补偿组，取反 / 对调照样作用
    flags = OffsetDirectionFlags{};
    flags.bReverseX = true;
    const OffsetEntry sumBench = composeOffset(cur, base, OffsetEntry{0.5, 0.6, 0.7}, true, flags);
    CHECK(sumBench.dX == -0.5);
    CHECK(sumBench.dY == 0.6);
    CHECK(sumBench.dD == 0.7);
    // 20261005 ZJH 六个分量任一 |·| > 1e-6 才补偿（等于 1e-6 不算）
    CHECK_FALSE(isOffsetCompensationNeeded(OffsetEntry{}, OffsetEntry{}));
    CHECK_FALSE(isOffsetCompensationNeeded(OffsetEntry{1e-6, -1e-6, 1e-6}, OffsetEntry{0.0, 0.0, -1e-6}));
    CHECK(isOffsetCompensationNeeded(OffsetEntry{0.0, 0.0, 0.0}, OffsetEntry{0.0, 0.0, -1.1e-6}));
    CHECK(isOffsetCompensationNeeded(OffsetEntry{0.0, 2e-6, 0.0}, OffsetEntry{}));
}

TEST_CASE("S-OFS-02 Mark 坐标系补偿（02 §2.6.7）：(−19.89822, 4.88179)、(20.09979, 5.52142)；补偿后角度清零（K-05）") {
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 补偿后的对象点
    bool bApplied = false;         // 20261005 ZJH 是否补偿
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter,
                                    sampleParam(OffsetCoordType::MarkCoord), &vecOut, &bApplied) == AlignStatus::Ok);
    CHECK(bApplied);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.89822, 1e-5);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 4.88179, 1e-5);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.09979, 1e-5);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, 5.52142, 1e-5);
    // 20261005 ZJH 中间量：c_p=(0,5.25)、α=0.71616°，转后 (−19.99901,4.93019)/(19.99901,5.56981)，α'=0.91616°
    Pose pose;  // 20261005 ZJH 补偿用位姿
    REQUIRE(offsetProductPose(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter, &pose) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(pose.dX, 0.0, 1e-12);
    ALIGN_CHECK_NEAR(pose.dY, 5.25, 1e-12);
    ALIGN_CHECK_NEAR(pose.dDeg, 0.71616, 1e-5);
    // 20261005 ZJH 辅助点与主点同样「绕 c_p 转 D、再沿 α' 平移」：aux 与主点的相对位移被转了 D
    const Vec2 vRel = vecOut[0].arrAux[0] - vecOut[0].vPos;  // 20261005 ZJH 原相对位移 (−1, 0)
    const Vec2 vExpectRel = rotateDeg(Vec2{-1.0, 0.0}, 0.2);
    ALIGN_CHECK_NEAR(vRel.dX, vExpectRel.dX, 1e-12);
    ALIGN_CHECK_NEAR(vRel.dY, vExpectRel.dY, 1e-12);
    // 20261005 ZJH K-05：主点角度与辅助角度都清零
    CHECK(vecOut[0].dAngle == 0.0);
    CHECK(vecOut[1].dAngle == 0.0);
    CHECK(vecOut[0].arrAuxAngle[0] == 0.0);
    // 20261005 ZJH 不需要补偿时原样输出、角度保留
    OffsetCompensationParam paramZero;  // 20261005 ZJH 全零
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter, paramZero, &vecOut,
                                    &bApplied) == AlignStatus::Ok);
    CHECK_FALSE(bApplied);
    REQUIRE(vecOut.size() == 2u);
    CHECK(vecOut[0].dAngle == 1.5);
    CHECK(vecOut[0].vPos.dX == -20.0);
}

TEST_CASE("S-OFS-03 平台坐标系（类型 1）与混合（类型 2）；辅助点只在 2v2 方式 3/5/6 搬（方式 4 漏掉，照抄）") {
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    // 20261005 ZJH 类型 1：p'' = R(D)p + (dx, dy)
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter,
                                    sampleParam(OffsetCoordType::PlatformCoord), &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.917331410231927, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 4.880156509984478, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.08067957037208, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, 5.519779520422322, 1e-9);
    CHECK(vecOut[0].arrAux[0].dX == 0.0);  // 20261005 ZJH 方式 0：辅助点输出 0
    CHECK(vecOut[0].dAngle == 0.0);
    // 20261005 ZJH 类型 2：绕 c_p 转 D，再直接平移 (dx, dy)
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter,
                                    sampleParam(OffsetCoordType::MarkPlatformCoord), &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.899005490302002, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 4.880188494781078, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.099005490302005, 1e-9);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dY, 5.5198115052189225, 1e-9);
    CHECK(vecOut[1].arrAux[1].dX == 0.0);  // 20261005 ZJH 平移步按平台坐标系规则：方式 0 辅助点为 0
    // 20261005 ZJH 方式 3：辅助点随主点一起转、平移
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosP1AuxL2,
                                    sampleParam(OffsetCoordType::PlatformCoord), &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    const Vec2 vAux = rotateDeg(Vec2{-21.0, 5.0}, 0.2) + Vec2{0.1, -0.05};
    ALIGN_CHECK_NEAR(vecOut[0].arrAux[0].dX, vAux.dX, 1e-12);
    ALIGN_CHECK_NEAR(vecOut[0].arrAux[0].dY, vAux.dY, 1e-12);
    // 20261005 ZJH 方式 4：BV 条件把方式 3 写了两遍，方式 4 的辅助点输出 0
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::AuxL1MainPosP2,
                                    sampleParam(OffsetCoordType::PlatformCoord), &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    CHECK(vecOut[0].arrAux[0].dX == 0.0);
    CHECK(vecOut[0].arrAux[1].dY == 0.0);
    // 20261006 ZJH 对角类型 3/4（P2-1 起实现，数值用例在 TestAlignOffsetP2）：产品尺寸缺省全 0 → BV 返回 FALSE；
    // 类型非法（且需要补偿时）报错；类型非法但无需补偿时 BV 不进总控、不报错
    CHECK(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter,
                                  sampleParam(OffsetCoordType::MarkCoordDiagonal), &vecOut) == AlignStatus::InvalidArgument);
    CHECK(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter,
                                  sampleParam(static_cast<OffsetCoordType>(7)), &vecOut) == AlignStatus::InvalidArgument);
    OffsetCompensationParam paramZeroBad;  // 20261005 ZJH 补偿全零 + 非法类型
    paramZeroBad.eCoord = static_cast<OffsetCoordType>(7);
    CHECK(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter, paramZeroBad, &vecOut) ==
          AlignStatus::Ok);
    // 20261005 ZJH X-03：对角补偿 + 3v3（不分离 N=3 / 分离 N=6）配置期拒绝；20261006 ZJH 2v2 放行、其余点数 D-106 拒绝
    CHECK(validateOffsetCoordConfig(OffsetCoordType::MarkCoordDiagonal, AlignLayout{3, false}) == AlignStatus::InvalidArgument);
    CHECK(validateOffsetCoordConfig(OffsetCoordType::MarkCoordDiagonal2, AlignLayout{6, true}) == AlignStatus::InvalidArgument);
    CHECK(validateOffsetCoordConfig(OffsetCoordType::MarkCoordDiagonal, AlignLayout{4, true}) == AlignStatus::Ok);
    CHECK(validateOffsetCoordConfig(OffsetCoordType::MarkCoordDiagonal2, AlignLayout{2, false}) == AlignStatus::Ok);
    CHECK(validateOffsetCoordConfig(OffsetCoordType::MarkCoordDiagonal, AlignLayout{4, false}) == AlignStatus::InvalidArgument);
    CHECK(validateOffsetCoordConfig(OffsetCoordType::MarkCoordDiagonal2, AlignLayout{1, false}) == AlignStatus::InvalidArgument);
    CHECK(validateOffsetCoordConfig(OffsetCoordType::PlatformCoord, AlignLayout{3, false}) == AlignStatus::Ok);
    CHECK(validateOffsetCoordConfig(static_cast<OffsetCoordType>(-1), AlignLayout{2, false}) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-OFS-03 分离时只补前半（对象）；内部基准对位不看类型、用基准补偿按 Mark 坐标系；位姿求不出时类型 0 拒绝、类型 2 绕原点") {
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    // 20261005 ZJH 分离 N=4：对象 2 个点，与不分离 N=2 的结果相同
    std::vector<CoordPos> vecSep = sampleObjects();  // 20261005 ZJH 前两个是对象
    vecSep.push_back(CoordPos{});                    // 20261005 ZJH 后半占位（目标），不应参与
    vecSep.push_back(CoordPos{});
    REQUIRE(applyOffsetCompensation(vecSep, AlignLayout{4, true}, Align2v2Mode::MainPosCenter,
                                    sampleParam(OffsetCoordType::MarkCoord), &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[1].vPos.dX, 20.09979, 1e-5);
    // 20261005 ZJH 内部基准：类型写平台坐标系也按 Mark 坐标系、用基准补偿
    OffsetCompensationParam paramBench;                  // 20261005 ZJH 内部基准
    paramBench.bInnerAlignBench = true;
    paramBench.eCoord = OffsetCoordType::PlatformCoord;
    paramBench.bench = OffsetEntry{0.1, -0.05, 0.2};
    paramBench.cur = OffsetEntry{9.0, 9.0, 9.0};         // 20261005 ZJH 当前组不参与
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter, paramBench, &vecOut) ==
            AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, -19.89822, 1e-5);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, 4.88179, 1e-5);
    // 20261005 ZJH 内部基准且基准补偿全 0：不补（即使当前组非 0）
    paramBench.bench = OffsetEntry{};
    bool bApplied = true;
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::MainPosCenter, paramBench, &vecOut,
                                    &bApplied) == AlignStatus::Ok);
    CHECK_FALSE(bApplied);
    // 20261005 ZJH 方式 5 两条辅助边平行（都水平）：类型 0 平移角未定义 → Singular（【修】）
    CHECK(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::AuxL12L1,
                                  sampleParam(OffsetCoordType::MarkCoord), &vecOut) == AlignStatus::Singular);
    // 20261005 ZJH 类型 2：旋转中心退回 (0,0)（BV sc2Vector 缺省构造），平移不需要位姿——确定性结果照抄
    REQUIRE(applyOffsetCompensation(sampleObjects(), AlignLayout{2, false}, Align2v2Mode::AuxL12L1,
                                    sampleParam(OffsetCoordType::MarkPlatformCoord), &vecOut) == AlignStatus::Ok);
    REQUIRE(vecOut.size() == 2u);
    const Vec2 vExpect = rotateDeg(Vec2{-20.0, 5.0}, 0.2) + Vec2{0.1, -0.05};
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dX, vExpect.dX, 1e-12);
    ALIGN_CHECK_NEAR(vecOut[0].vPos.dY, vExpect.dY, 1e-12);
    // 20261005 ZJH 点数不足 / 形态无效
    const std::vector<CoordPos> vecOne(1);
    CHECK(applyOffsetCompensation(vecOne, AlignLayout{2, false}, Align2v2Mode::MainPosCenter,
                                  sampleParam(OffsetCoordType::MarkCoord), &vecOut) == AlignStatus::InvalidArgument);
    CHECK(applyOffsetCompensation(sampleObjects(), AlignLayout{7, false}, Align2v2Mode::MainPosCenter,
                                  sampleParam(OffsetCoordType::MarkCoord), &vecOut) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-OFS-04 补偿用位姿与求解用位姿分开实现（K-03）：1v1 / 2v2 九种方式结果一致，3v3 起两套规则不同（1.1 倍取向 vs 弧度平均）") {
    // 20261005 ZJH 带辅助点的两点（方式 3–6 要用）
    std::vector<CoordPos> vecObj = sampleObjects();
    vecObj[0].arrAux[1] = Vec2{-20.05, 7.0};  // 20261005 ZJH 让两条辅助边不平行
    vecObj[1].arrAux[1] = Vec2{20.1, 8.0};
    for (int nMode = 0; nMode <= 8; ++nMode) {
        INFO("2v2 mode=", nMode);
        const Align2v2Mode eMode = static_cast<Align2v2Mode>(nMode);  // 20261005 ZJH 本轮方式
        Pose poseOffset;  // 20261005 ZJH 补偿用
        Pose poseSolve;   // 20261005 ZJH 求解用
        REQUIRE(offsetProductPose(vecObj, AlignLayout{2, false}, eMode, &poseOffset) == AlignStatus::Ok);
        REQUIRE(alignProductPose(vecObj, AlignLayout{2, false}, eMode, &poseSolve) == AlignStatus::Ok);
        CHECK(poseOffset.dX == poseSolve.dX);
        CHECK(poseOffset.dY == poseSolve.dY);
        CHECK(poseOffset.dDeg == poseSolve.dDeg);
    }
    Pose pose;  // 20261005 ZJH 输出
    REQUIRE(offsetProductPose(vecObj, AlignLayout{1, false}, Align2v2Mode::MainPosCenter, &pose) == AlignStatus::Ok);
    CHECK(pose.dDeg == 0.0);  // 20261005 ZJH 1v1 角恒 0
    // 20261006 ZJH 3v3 方式 0：两套位置都是质心，角度规则不同——补偿用 𝓗(01‖02)：|P0P2|=8.0156 不大于 1.1·|P0P1|=11.055 → SN90(∠01)=5.710593°；
    // 求解用 avg(∠01, ∠02) = (5.710593 + 86.423666)/2 = 46.067129°（Python 双精度独立复算）
    std::vector<CoordPos> vec3(3);
    vec3[0].vPos = Vec2{0.0, 0.0};   // 20261006 ZJH P0
    vec3[1].vPos = Vec2{10.0, 1.0};  // 20261006 ZJH P1
    vec3[2].vPos = Vec2{0.5, 8.0};   // 20261006 ZJH P2
    Pose poseOff3;    // 20261006 ZJH 补偿用
    Pose poseSolve3;  // 20261006 ZJH 求解用
    REQUIRE(offsetProductPose(vec3, AlignLayout{3, false}, Align2v2Mode::MainPosCenter, &poseOff3) == AlignStatus::Ok);
    REQUIRE(alignProductPose(vec3, AlignLayout{3, false}, Align2v2Mode::MainPosCenter, &poseSolve3) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(poseOff3.dX, 3.5, 1e-12);
    ALIGN_CHECK_NEAR(poseSolve3.dY, 3.0, 1e-12);
    ALIGN_CHECK_NEAR(poseOff3.dDeg, 5.710593137499642, 1e-9);
    ALIGN_CHECK_NEAR(poseSolve3.dDeg, 46.06712938125115, 1e-9);
    CHECK(offsetProductPose(vecObj, AlignLayout{2, false}, static_cast<Align2v2Mode>(9), &pose) == AlignStatus::InvalidArgument);
}

TEST_CASE("S-OFS-05 补偿号：PLC 写 0 → −1 → BV 拒收、沿用上一次（缺省【兼】，首条写 0 用第 1 组）；修正开关下该组为零、基础补偿照常；目标固定补偿号写 0 或越界 → 粘滞") {
    std::vector<OffsetEntry> vecGroups(kOffsetGroupCount);  // 20261005 ZJH 25 组
    REQUIRE(vecGroups.size() == 25u);
    vecGroups[0] = OffsetEntry{0.3, 0.0, 0.0};              // 20261005 ZJH 第 1 组
    vecGroups[4] = OffsetEntry{0.0, 0.4, 0.0};              // 20261005 ZJH 第 5 组
    const OffsetEntry base{0.01, 0.02, 0.0};                // 20261005 ZJH 基础补偿
    CHECK(plcCodeToIndex(0) == -1);
    CHECK(plcCodeToIndex(5) == 4);
    // 20261005 ZJH ① 缺省规则（BvSizeTCompare，与 BV 一致）：首条 FACO 补偿号写 0 → −1 被拒收，号保持初值 0，用的是第 1 组
    int nCur = 0;  // 20261005 ZJH 当前补偿号（BV 构造缺省 0，AP:3342）
    CHECK_FALSE(setCurOffsetIndex(plcCodeToIndex(0), kOffsetGroupCount, &nCur));
    CHECK(nCur == 0);
    const OffsetEntry sumFirst = composeOffset(offsetEntryAt(vecGroups, nCur), base, OffsetEntry{}, false, OffsetDirectionFlags{});
    CHECK(sumFirst.dX == 0.3 + 0.01);  // 20261005 ZJH 第 1 组 + 基础，而不是只剩基础补偿
    CHECK(sumFirst.dY == 0.02);
    // 20261005 ZJH 上一单写 5（接受），这一单写 0：BV 继续用第 5 组（粘滞）
    CHECK(setCurOffsetIndex(plcCodeToIndex(5), kOffsetGroupCount, &nCur));
    CHECK(nCur == 4);
    CHECK_FALSE(setCurOffsetIndex(plcCodeToIndex(0), kOffsetGroupCount, &nCur));
    CHECK(nCur == 4);
    CHECK(offsetEntryAt(vecGroups, nCur).dY == 0.4);
    // 20261005 ZJH 显式传缺省规则，结果相同
    CHECK_FALSE(setCurOffsetIndex(-1, kOffsetGroupCount, &nCur, MinusOneOffsetIndexRule::BvSizeTCompare));
    CHECK(nCur == 4);
    // 20261005 ZJH 缺省规则的枚举值是 0：值初始化的配置字段自动取兼容口径
    CHECK(MinusOneOffsetIndexRule{} == MinusOneOffsetIndexRule::BvSizeTCompare);
    // 20261005 ZJH ② 修正开关（AcceptAsZeroGroup，规格 S-OFS-05 文字口径）：接受 −1，组补偿为零，只剩基础补偿
    CHECK(setCurOffsetIndex(plcCodeToIndex(0), kOffsetGroupCount, &nCur, MinusOneOffsetIndexRule::AcceptAsZeroGroup));
    CHECK(nCur == -1);
    const OffsetEntry sum = composeOffset(offsetEntryAt(vecGroups, nCur), base, OffsetEntry{}, false, OffsetDirectionFlags{});
    CHECK(sum.dX == 0.01);
    CHECK(sum.dY == 0.02);
    // 20261005 ZJH ③ 两种规则下越界号（PLC 写 26 → 25 ≥ 组数）与 < −1 都拒收、沿用上一次
    CHECK_FALSE(setCurOffsetIndex(plcCodeToIndex(26), kOffsetGroupCount, &nCur, MinusOneOffsetIndexRule::AcceptAsZeroGroup));
    CHECK(nCur == -1);
    CHECK_FALSE(setCurOffsetIndex(-2, kOffsetGroupCount, &nCur, MinusOneOffsetIndexRule::AcceptAsZeroGroup));
    CHECK(nCur == -1);
    nCur = 4;
    CHECK_FALSE(setCurOffsetIndex(plcCodeToIndex(26), kOffsetGroupCount, &nCur));
    CHECK(nCur == 4);
    CHECK_FALSE(setCurOffsetIndex(-2, kOffsetGroupCount, &nCur));
    CHECK(nCur == 4);
    CHECK(setCurOffsetIndex(0, kOffsetGroupCount, &nCur));
    CHECK(nCur == 0);
    // 20261005 ZJH 组数为 0：BV 的 size()−1 下溢后任何号都接受、随后越界；本库一律拒收（【修】）
    CHECK_FALSE(setCurOffsetIndex(0, 0, &nCur));
    CHECK(nCur == 0);
    // 20261005 ZJH ④ 目标固定补偿号：写 0（−1）与越界都粘滞（这一条规格与 BV 一致）
    int nTarFix = 3;  // 20261005 ZJH 上一次的号
    CHECK_FALSE(setCurTarFixOffsetIndex(plcCodeToIndex(0), kOffsetGroupCount, &nTarFix));
    CHECK(nTarFix == 3);
    CHECK_FALSE(setCurTarFixOffsetIndex(25, kOffsetGroupCount, &nTarFix));
    CHECK(nTarFix == 3);
    CHECK(setCurTarFixOffsetIndex(7, kOffsetGroupCount, &nTarFix));
    CHECK(nTarFix == 7);
    // 20261005 ZJH 取组：越界与 −1 都是零补偿
    CHECK(offsetEntryAt(vecGroups, -1).dX == 0.0);
    CHECK(offsetEntryAt(vecGroups, 25).dY == 0.0);
    CHECK(offsetEntryAt(vecGroups, 0).dX == 0.3);
    CHECK_FALSE(setCurOffsetIndex(1, kOffsetGroupCount, nullptr));
}

TEST_CASE("S-OFS-06 目标补偿：叠绝对位按轴向取符号（XDPY 再翻 Y）、角度不动；FACO/FALG 按轴向取反、其余直接加（K-22）；FACO 超限用原始补偿（K-21）") {
    const AxisSign sign;  // 20261005 ZJH XYD 缺省 (+1, −1, −1)
    // 20261005 ZJH 叠到绝对位（AddLastTargetOffsetForAln）
    const Axis3 axisAbs = addTargetOffsetToAbsolute(Axis3{100.0, 50.0, -2.0}, 0.1, 0.2, sign, PlatformType::XYD);
    ALIGN_CHECK_NEAR(axisAbs.dX, 100.1, 1e-12);
    ALIGN_CHECK_NEAR(axisAbs.dY, 49.8, 1e-12);
    CHECK(axisAbs.dD == -2.0);
    const Axis3 axisXdpy = addTargetOffsetToAbsolute(Axis3{100.0, 50.0, -2.0}, 0.1, 0.2, sign, PlatformType::XDPY);
    ALIGN_CHECK_NEAR(axisXdpy.dY, 50.2, 1e-12);  // 20261005 ZJH XDPY 再翻 Y
    // 20261005 ZJH 叠到偏差量：FACO / FALG 按轴向取反（不做 XDPY 翻 Y）
    const Pose poseSigned = addTargetOffsetToDelta(Pose{1.0, 1.0, 0.5}, 0.1, 0.2, TargetOffsetSign::AxisSigned, sign);
    ALIGN_CHECK_NEAR(poseSigned.dX, 1.1, 1e-12);
    ALIGN_CHECK_NEAR(poseSigned.dY, 0.8, 1e-12);
    CHECK(poseSigned.dDeg == 0.5);
    // 20261005 ZJH FAAL / FAAC / FMCO / FGLU / 拍完即对位：直接相加
    const Pose poseDirect = addTargetOffsetToDelta(Pose{1.0, 1.0, 0.5}, 0.1, 0.2, TargetOffsetSign::Direct, sign);
    ALIGN_CHECK_NEAR(poseDirect.dX, 1.1, 1e-12);
    ALIGN_CHECK_NEAR(poseDirect.dY, 1.2, 1e-12);
    // 20261005 ZJH 03-AC-21：X 轴负向、dx=0.1 → 正常分支写 O−0.1，超限分支写 O+0.1
    const AxisSign signXNeg{-1, -1, -1};
    ALIGN_CHECK_NEAR(addTargetOffsetToDelta(Pose{2.0, 0.0, 0.0}, 0.1, 0.0, TargetOffsetSign::AxisSigned, signXNeg).dX, 1.9, 1e-12);
    ALIGN_CHECK_NEAR(addTargetOffsetToDelta(Pose{2.0, 0.0, 0.0}, 0.1, 0.0, TargetOffsetSign::Direct, signXNeg).dX, 2.1, 1e-12);
    // 20261005 ZJH 对位计算内部：启用且非内部基准时全部目标点（含辅助点）平移 −(dx, dy)
    std::vector<CoordPos> vecTar(2);  // 20261005 ZJH 两个目标点
    vecTar[0].vPos = Vec2{1.0, 2.0};
    vecTar[0].arrAux[3] = Vec2{3.0, 4.0};
    vecTar[0].dAngle = 7.0;
    const std::vector<CoordPos> vecShifted = applyTargetOffsetToTargets(vecTar, true, false, 0.1, 0.2);
    REQUIRE(vecShifted.size() == 2u);
    ALIGN_CHECK_NEAR(vecShifted[0].vPos.dX, 0.9, 1e-12);
    ALIGN_CHECK_NEAR(vecShifted[0].vPos.dY, 1.8, 1e-12);
    ALIGN_CHECK_NEAR(vecShifted[0].arrAux[3].dX, 2.9, 1e-12);
    CHECK(vecShifted[0].dAngle == 7.0);
    // 20261005 ZJH 三种原样返回的情形：结果先存下来、先 REQUIRE 长度再取下标（Debug 越界断言会弹框挂死进程）
    const std::vector<CoordPos> vecDisabled = applyTargetOffsetToTargets(vecTar, false, false, 0.1, 0.2);  // 20261005 ZJH 未启用
    REQUIRE(vecDisabled.size() == 2u);
    CHECK(vecDisabled[0].vPos.dX == 1.0);
    const std::vector<CoordPos> vecInnerBench = applyTargetOffsetToTargets(vecTar, true, true, 0.1, 0.2);  // 20261005 ZJH 内部基准
    REQUIRE(vecInnerBench.size() == 2u);
    CHECK(vecInnerBench[0].vPos.dX == 1.0);
    const std::vector<CoordPos> vecZero = applyTargetOffsetToTargets(vecTar, true, false, 0.0, 0.0);  // 20261005 ZJH 补偿精确为 0
    REQUIRE(vecZero.size() == 2u);
    CHECK(vecZero[0].vPos.dX == 1.0);
}

TEST_CASE("S-NUM-03 规范化返回新值不改原值；对角补偿夹角不折叠（K-04）") {
    const double dRaw = 540.0;                    // 20261005 ZJH 原值
    const double dNorm = signedNormDeg(dRaw);     // 20261005 ZJH 规范化结果
    CHECK(dNorm == -180.0);
    CHECK(dRaw == 540.0);                         // 20261005 ZJH 原值不变（纯函数）
    // 20261005 ZJH 对象 40×20、目标 40.2×20.4：模式 0 夹角 +0.341042°、模式 1 −0.341042°
    double dAngle = 0.0;  // 20261005 ZJH 输出
    REQUIRE(diagonalAngleOffsetDeg(40.0, 20.0, 40.2, 20.4, 0, &dAngle) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dAngle, 0.3410422788588532, 1e-12);
    REQUIRE(diagonalAngleOffsetDeg(40.0, 20.0, 40.2, 20.4, 1, &dAngle) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dAngle, -0.3410422788588532, 1e-12);
    // 20261005 ZJH 不折叠：结果就是 sfAngleLine2Line 的有向角本身（BV 丢弃 SignedNormMod180 的返回值）。
    // 合法尺寸下两条对角线方向角同在一个象限、差值落在 (−90°, 90°)，折叠与否数值相同；断言结构上等于未折叠的有向角
    REQUIRE(diagonalAngleOffsetDeg(10.0, 30.0, 30.0, 10.0, 0, &dAngle) == AlignStatus::Ok);
    ALIGN_CHECK_NEAR(dAngle, angleBetweenDeg(Vec2{10.0, 30.0}, Vec2{30.0, 10.0}), 1e-12);
    // 20261005 ZJH 参数校验：模式只收 0/1、尺寸必须为正
    CHECK(diagonalAngleOffsetDeg(40.0, 20.0, 40.2, 20.4, 2, &dAngle) == AlignStatus::InvalidArgument);
    CHECK(diagonalAngleOffsetDeg(0.0, 20.0, 40.2, 20.4, 0, &dAngle) == AlignStatus::InvalidArgument);
    CHECK(diagonalAngleOffsetDeg(40.0, 20.0, 40.2, 20.4, 0, nullptr) == AlignStatus::InvalidArgument);
}
