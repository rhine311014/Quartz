// 20261006 ZJH BetterVision 对位复刻 P2-2a：引擎接线与对位族指令的规格用例。
// 夹具同 TestAlignEngineAlign / Loop：AlignEngineRig（双字分体、B=100、T=200、指数 3/3/3）+ VirtualXydPlatform（真值标定、不加噪声，
// 结果精确），个别用例换成假端口固定像点（分区域补偿要指定像素中点、多目标失败槽要注入找不到）。
// 覆盖：FMCO（03-AC-25、S-CMD-14）、FAFO 求取与落盘（03 §2.42、S-OFS-08）、固定目标验证中 FACO 不回复（03-AC-23、S-CMD-15）、
//       分区域补偿（03-AC-26、S-OFS-09）、居中基准 Bench 区（S-ITR-07）、多目标槽（S-SNP-13、S-CMD-08）、多标定扩展槽（S-PIX-04 扩展部分）、
//       对角补偿接线（S-OFS-03）、八字 L3（S-OFS-07）、3v3 / 4v4（最优化、权重、自选点）/ 5v5 L3 收敛（S-SOL）。
// 期望值抄 03 §2.15、§2.42、§2.44、§1.7、§6.4，10 章 S-CMD-14 / 15、S-OFS-07…09、S-ITR-07、S-SNP-13，差异登记表 P2-2a 一节。
#include <doctest/doctest.h>
#include "AlignEngineSimSupport.h"
#include "AlignSpecialOffset.h"   // computeTargetFixOffset、eightShapeDeltaY：期望值由数学库按真值直接算
#include <algorithm>
#include <atomic>                 // 20261006 ZJH 评审 m5：写后钩子只触发一次的旗
#include <cmath>
#include <cstdint>
#include <cstdlib>                // 20261006 ZJH 评审 m6：std::abs（整数）
#include <limits>                 // 20261006 ZJH 评审 m1：非有限像点
#include <memory>                 // 20261006 ZJH 评审 m5：钩子与用例共享的旗
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::BvMemoryIo;
using quartz::test::FakePositionPort;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

constexpr int kB = AlignEngineRig::kB;   // 20261006 ZJH 基址 100
constexpr int kT = 200;                  // 20261006 ZJH 临时区 T（BvRegisterAreas 缺省 200）

// 20261006 ZJH 物理量 → PLC 整数（指数 3，四舍五入远离零，与 BvLink 同口径）
std::int32_t ints(double v) {
    return static_cast<std::int32_t>(std::lround(v * 1000.0));
}

// 20261006 ZJH 起引擎（失败把原因打出来）
void startP(AlignEngineRig& rig) {
    QString strErr;
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261006 ZJH 真值标定写进品种 nProduct（基准轴位 0）：全部结果槽（含多标定扩展的槽 c = i + N·e）都按位置 c mod N 的真值
void seedCalibP(AlignEngineRig& rig, VirtualXydPlatform& sim, int nProduct = 0) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
    const int nN = rig.ws.nPositionNum;
    for (int c = 0; c < static_cast<int>(rec.vecSlots.size()); ++c) {
        rec.vecSlots[c].info = sim.trueCalib(c % nN, Axis3());
    }
    QString e;
    REQUIRE(rig.store->saveCalib(nProduct, rec, &e));
}

// 20261006 ZJH 搭世界：真值标定、挂脚本 PLC 与计算端口、写当前轴位、起引擎
void worldP(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    seedCalibP(rig, sim);
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startP(rig);
}

// 20261006 ZJH 平台回到轴位 0 并写 B+14（下一次拍对象从同一处起）
void homeP(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    sim.setAxes(Axis3());
    sim.publishAxes(rig.io);
}

// 20261006 ZJH MOVE_POS 三个值 → 物理量
Axis3 movePosP(const PlcReply& r) {
    REQUIRE(r.vecMovePos.size() == 3);
    return Axis3{r.vecMovePos[0] / 1000.0, r.vecMovePos[1] / 1000.0, r.vecMovePos[2] / 1000.0};
}

// 20261006 ZJH 每颗对象 Mark 到期望世界点的最大距离（mm）：vecGoal[i] 对应对象 Mark i
double markError(VirtualXydPlatform& sim, const std::vector<Vec2>& vecGoal) {
    const Axis3 a = sim.axes();   // 20261006 ZJH 平台当前轴位
    double dMax = 0.0;
    for (std::size_t i = 0; i < vecGoal.size(); ++i) {
        const Vec2 w = sim.objectWorld(static_cast<int>(i), a);   // 20261006 ZJH 对象 Mark 的世界坐标
        dMax = std::max(dMax, std::hypot(w.dX - vecGoal[i].dX, w.dY - vecGoal[i].dY));
    }
    return dMax;
}

// 20261006 ZJH 不分离 N 位的布景：目标 Mark 固定在 vecTargets，对象 = 目标绕原点转 dDeg 再平移 (dDx, dDy)，相机 k 看目标 k（转角 / 当量各不同）
void setupMarks(VirtualXydPlatform& sim, const std::vector<Vec2>& vecTargets, double dDx, double dDy, double dDeg) {
    sim.vecTarget = vecTargets;
    sim.vecObject0.clear();
    for (const Vec2& t : vecTargets) {
        sim.vecObject0.push_back(VirtualXydPlatform::rotate(t, dDeg) + Vec2{dDx, dDy});
    }
    sim.vRotCenter0 = Vec2{3.0, -4.0};   // 20261006 ZJH 旋转中心不在产品中心
    sim.vecCam.clear();
    for (std::size_t k = 0; k < vecTargets.size(); ++k) {
        VirtualXydPlatform::Camera c;
        c.vCenterWorld = vecTargets[k];
        c.dRotDeg = 0.3 * static_cast<double>(k % 3) - 0.4;
        c.dScale = 0.01 + 0.0002 * static_cast<double>(k);
        sim.vecCam.push_back(c);
    }
    sim.dNoisePx = 0.0;
}

// 20261006 ZJH 分离 4 位的布景：位置 0/1 是对象相机（取料位 y≈0），2/3 是目标相机（装配位 y≈300）；
// vecObject0[2..3] 只是目标相机下的标定 Mark（真值标定用），vecTarget[0..1] 不会被拍
void setupSeparate(VirtualXydPlatform& sim, double dDx, double dDy, double dDeg) {
    sim.vecTarget = {Vec2{0.0, 0.0}, Vec2{0.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};
    sim.vecObject0 = {VirtualXydPlatform::rotate(Vec2{-50.0, 0.0}, dDeg) + Vec2{dDx, dDy},
                      VirtualXydPlatform::rotate(Vec2{50.0, 0.0}, dDeg) + Vec2{dDx, dDy}, Vec2{-49.6, 300.3}, Vec2{50.4, 299.8}};
    sim.vRotCenter0 = Vec2{3.0, -4.0};
    const double arrCx[4] = {-50.0, 50.0, -50.0, 50.0};      // 20261006 ZJH 相机中心 X
    const double arrCy[4] = {0.0, 0.0, 300.0, 300.0};        // 20261006 ZJH 相机中心 Y
    const double arrRot[4] = {0.5, -0.7, 0.2, -0.3};         // 20261006 ZJH 相机转角
    const double arrScale[4] = {0.01, 0.0105, 0.0098, 0.0102};   // 20261006 ZJH 像素当量
    sim.vecCam.clear();
    for (int k = 0; k < 4; ++k) {
        VirtualXydPlatform::Camera c;
        c.vCenterWorld = Vec2{arrCx[k], arrCy[k]};
        c.dRotDeg = arrRot[k];
        c.dScale = arrScale[k];
        sim.vecCam.push_back(c);
    }
    sim.dNoisePx = 0.0;
}

// 20261006 ZJH 只取写操作
std::vector<BvMemoryIo::Op> writesOfP(const PlcReply& r) {
    std::vector<BvMemoryIo::Op> vec;
    for (const BvMemoryIo::Op& op : r.vecOps) {
        if (op.bWrite) vec.push_back(op);
    }
    return vec;
}

// 20261006 ZJH 读 T 区 n 个双字
std::vector<std::int32_t> peekT(AlignEngineRig& rig, int n) {
    return rig.io.with([&](BvMemoryIo& m) { return m.peekDwords(kT, n); });
}

// 20261006 ZJH 往 T 区写 n 个哨兵值（判「没写 T」用）
void pokeTSentinel(AlignEngineRig& rig, int n) {
    rig.io.with([&](BvMemoryIo& m) {
        m.pokeDwords(kT, std::vector<std::int32_t>(static_cast<std::size_t>(n), 777));
        return 0;
    });
}

// 20261006 ZJH 一条内部指令（固定目标验证用）
BvCommand internalCmd(BvCmd eCmd, int nCode, std::array<int, 5> anP) {
    BvCommand cmd;
    cmd.eCmd = eCmd;
    cmd.eClass = BvCommandClass::Normal;
    cmd.nTrigger = 1;
    cmd.nCode = nCode;
    cmd.anP = anP;
    return cmd;
}

// 20261006 ZJH 评审 m6：改品种 0 某位置的标定参数「畸变校正」开关（开 = 这个位置的像素→平台换算报不支持，对象侧按 K-11 沿用旧值）
void setDistortion(AlignEngineRig& rig, int nPos, int nValue) {
    const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);   // 20261006 ZJH 当前标定
    REQUIRE(pRec);
    AlignCalibRecord rec = *pRec;                                                // 20261006 ZJH 工作副本
    REQUIRE(nPos < rec.vecPositions.size());
    rec.vecPositions[nPos].param.nEnableDisCor = nValue;                         // 20261006 ZJH 开 / 关
    QString e;
    REQUIRE(rig.store->saveCalib(0, rec, &e));                                   // 20261006 ZJH 落盘（引擎每次对位现取）
}

// 20261006 ZJH 两组 MOVE_POS 逐值相差不超过 nTol（浮点换算往返的最后一位）
bool movePosNear(const PlcReply& a, const PlcReply& b, int nTol) {
    if (a.vecMovePos.size() != 3 || b.vecMovePos.size() != 3) return false;
    for (std::size_t i = 0; i < 3; ++i) {
        if (std::abs(a.vecMovePos[i] - b.vecMovePos[i]) > nTol) return false;
    }
    return true;
}

}  // namespace

// ============================================================================
// 20261006 ZJH FMCO（S-CMD-14、03-AC-25）
// ============================================================================

TEST_CASE("S-CMD-14 03-AC-25 FMCO N=3：T 写 [3, 1,X,Y,D, 2,…, 3,…]，每组 = 该组补偿下的 C + 目标补偿（直接相加，不受运动输出反向影响）；"
          "补偿号与下料补偿号停在 2，回 [94, 0]，不消耗拍照状态") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.arrOffset[0] = OffsetEntry{0.10, 0.00, 0.00};   // 20261006 ZJH 三组补偿各不相同
        p.arrOffset[1] = OffsetEntry{0.00, 0.20, 0.00};
        p.arrOffset[2] = OffsetEntry{0.00, 0.00, 0.30};
        p.outputReverse.bReverseX = true;                 // 20261006 ZJH 运动输出 X 反向：只作用于 O / A，C 不受影响
        p.bTargetOffsetEnable = true;                     // 20261006 ZJH 目标补偿开
        p.vTargetOffset = Vec2{0.3, -0.2};
    }));
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT（BenchTarget=1 缺省：目标一直保留）
    std::vector<Pose> vecC;                      // 20261006 ZJH 各组补偿下的 C（逐组用 FACO 求，取状态快照）
    for (int k = 0; k < 3; ++k) {
        REQUIRE(rig.runCommand(25, {5}).nR == 0);            // 20261006 ZJH FOBJ（FACO 用掉对象，每组重拍）
        const PlcReply r = rig.runCommand(30, {k + 1});      // 20261006 ZJH FACO 补偿号 k
        INFO("FACO ", k, " ", rig.status().strLastError.toStdString());
        REQUIRE(r.nR == 0);
        const AlignEngineStatus s = rig.status();
        vecC.push_back(s.lastOutputs.posePlatformDisplay);
        CHECK(s.lastOutputs.posePlatformMotion.dX == doctest::Approx(-s.lastOutputs.posePlatformDisplay.dX));   // 20261006 ZJH O 的 X 被反向
    }
    CHECK(std::fabs(vecC[0].dX - vecC[1].dX) > 1e-4);   // 20261006 ZJH 三组确实不同（否则逐组比对证明不了什么）
    REQUIRE(rig.runCommand(25, {5}).nR == 0);           // 20261006 ZJH FOBJ
    pokeTSentinel(rig, 13);
    const PlcReply r = rig.runCommand(94, {3});         // 20261006 ZJH FMCO N=3
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 94);
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    std::vector<std::int32_t> vecExp = {3};   // 20261006 ZJH 期望的 T 区
    for (int k = 0; k < 3; ++k) {
        vecExp.push_back(k + 1);                                   // 20261006 ZJH 组号 1 起
        vecExp.push_back(ints(vecC[static_cast<std::size_t>(k)].dX + 0.3));   // 20261006 ZJH C + 补偿（直接相加）
        vecExp.push_back(ints(vecC[static_cast<std::size_t>(k)].dY - 0.2));
        vecExp.push_back(ints(vecC[static_cast<std::size_t>(k)].dDeg));
    }
    CHECK(peekT(rig, 13) == vecExp);
    // 20261006 ZJH 写序：清 B+0 → T → [94, 0] → 触发
    const std::vector<BvMemoryIo::Op> w = writesOfP(r);
    REQUIRE(w.size() >= 4);
    CHECK(w.front().nAddr == kB);
    CHECK(w[1].nAddr == kT);
    CHECK(w[w.size() - 2].nAddr == kB + 52);
    CHECK(w.back().nAddr == kB + 50);
    const AlignEngineStatus s = rig.status();
    CHECK(s.nOffsetIndex == 2);        // 20261006 ZJH 补偿号停在 N−1
    CHECK(s.nBenchOffsetIndex == 2);   // 20261006 ZJH 下料补偿号同
    REQUIRE(s.vecObject.size() == 2);
    CHECK(s.vecObject[0].bValid);      // 20261006 ZJH FMCO 不消耗拍照状态（03 §3.3 第 2 条）
}

TEST_CASE("S-CMD-14 03-AC-25 FMCO 第 2 组超限：R=−1、不写 T、报 7002，补偿号停在超限那一组；P1=0 回成功、T 只写组数 0（03-D19）；P1=−1 按 1 组") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.arrOffset[1] = OffsetEntry{8.0, 0.0, 0.0};   // 20261006 ZJH 第 2 组补偿 8 mm：C 越过 ±5 mm 防撞限位
    }));
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    pokeTSentinel(rig, 13);
    PlcReply r = rig.runCommand(94, {3});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 94);
    CHECK(r.nR == -1);
    CHECK(r.bTriggered);
    CHECK(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
    CHECK(peekT(rig, 13) == std::vector<std::int32_t>(13, 777));   // 20261006 ZJH 不写 T
    CHECK(rig.status().nOffsetIndex == 1);                          // 20261006 ZJH 停在超限的第 2 组（i = 1）
    // 20261006 ZJH P1 = 0：一组都不算，回「成功、0 组」，T 只写组数
    r = rig.runCommand(94, {0});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    const std::vector<std::int32_t> vecT0 = peekT(rig, 2);
    CHECK(vecT0[0] == 0);
    CHECK(vecT0[1] == 777);
    // 20261006 ZJH P1 = −1：取绝对值 1 组（第 1 组不超限）
    r = rig.runCommand(94, {-1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    const std::vector<std::int32_t> vecT1 = peekT(rig, 5);
    CHECK(vecT1[0] == 1);
    CHECK(vecT1[1] == 1);
    CHECK(rig.status().nOffsetIndex == 0);
}

// ============================================================================
// 20261006 ZJH FAFO（03 §2.42、S-OFS-08）
// ============================================================================

TEST_CASE("S-OFS-08 03 §2.42 FAFO（分离 4 位）：计算步按真值求出目标固定补偿、四舍五入到 6 位落进品种第 P3 组；随后 FACO 用这一组时偏差为 0；"
          "未开 8014、组号越界回失败不落盘、目标 / 对象步报 6000 / 6008、其它步骤不回复") {
    VirtualXydPlatform sim;
    setupSeparate(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    worldP(rig, sim);
    // 20261006 ZJH 目标在非零轴位拍（t 要退回目标标定轴位：t' = t + s⊙(A_tar − Q)）；对象在 0 拍
    sim.setAxes(Axis3{0.4, -0.3, 0.0});
    sim.publishAxes(rig.io);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT 后半（位置 2、3）
    homeP(rig, sim);
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 前半（位置 0、1）
    // 20261006 ZJH 品种没开目标固定补偿：8014
    PlcReply r = rig.runCommand(92, {2, 0, 3});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 92);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetFixOffsetError);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
    // 20261006 ZJH 组号越界（P3 = 30 → 29）：BV 失败报成功，Quartz 回失败、不落盘（D-117）
    r = rig.runCommand(92, {2, 0, 30});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::AlignOffsetIndexErr);
    // 20261006 ZJH 计算步，第 3 组
    r = rig.runCommand(92, {2, 0, 3});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    // 20261006 ZJH 期望值：对象平台坐标 = W_o − C(A_obj = 0)，目标退回标定轴位 = W_t − C(Q = 0)，交给数学库求
    std::vector<CoordPos> vecO(2);
    std::vector<CoordPos> vecTar(2);
    for (int i = 0; i < 2; ++i) {
        vecO[static_cast<std::size_t>(i)].vPos = sim.objectWorld(i, Axis3()) - sim.vRotCenter0;
        vecTar[static_cast<std::size_t>(i)].vPos = sim.vecTarget[static_cast<std::size_t>(2 + i)] - sim.vRotCenter0;
    }
    OffsetEntry fExp;
    REQUIRE(computeTargetFixOffset(vecO, vecTar, rig.ws.layout(), AlignSolveParam(), rig.ws.platform.eType, &fExp) == AlignStatus::Ok);
    const AlignProduct* pProd = rig.store->products()->product(0);
    REQUIRE(pProd != nullptr);
    const OffsetEntry& fGot = pProd->arrTargetFixOffset[2];
    MESSAGE("FAFO f = ", fGot.dX, " ", fGot.dY, " ", fGot.dD, " expected ", fExp.dX, " ", fExp.dY, " ", fExp.dD);
    CHECK(std::fabs(fGot.dX - fExp.dX) < 2e-6);
    CHECK(std::fabs(fGot.dY - fExp.dY) < 2e-6);
    CHECK(std::fabs(fGot.dD - fExp.dD) < 2e-6);
    CHECK(fGot.dX == doctest::Approx(std::round(fGot.dX * 1e6) / 1e6));   // 20261006 ZJH 6 位小数
    CHECK(std::fabs(fGot.dY) > 100.0);                                    // 20261006 ZJH 目标坐标系 → 对象坐标系的 300 mm 搬运
    for (int k = 0; k < kOffsetGroupCount; ++k) {
        if (k == 2) continue;
        CHECK(pProd->arrTargetFixOffset[static_cast<std::size_t>(k)].dX == 0.0);   // 20261006 ZJH 越界那次没写别的组
    }
    // 20261006 ZJH 用这一组对位（FACO P3 = 3 → 目标固定补偿号 2）：同一次拍照，偏差为 0（f 恰把目标搬到对象上）
    r = rig.runCommand(30, {1, 1, 3});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(std::abs(r.vecMovePos[0]) <= 2);
    CHECK(std::abs(r.vecMovePos[1]) <= 2);
    CHECK(std::abs(r.vecMovePos[2]) <= 2);
    CHECK(rig.status().nTarFixOffsetIndex == 2);
    // 20261006 ZJH 目标步（P1 = 0，码 11）：关联标定归 P6，回失败 6000；对象步（P1 = 1）6008
    r = rig.runCommand(92, {0, 12, 1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CalibWholeDmcodeFailed);
    r = rig.runCommand(92, {1, 12, 1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CalibTargetMarkEnable);
    // 20261006 ZJH 其它步骤号：设计内不回复（X-55【兼】）
    r = rig.runCommand(92, {3, 0, 1});
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

// ============================================================================
// 20261006 ZJH 固定目标验证中 FACO 不回复（S-CMD-15、03-AC-23）
// ============================================================================

TEST_CASE("S-CMD-15 03-AC-23 固定目标验证中：引擎不轮询 PLC（B+0 的指令留着、不写心跳），内部 FACO 照算、不回复、照常消耗拍照状态；"
          "失败也不回复；验证结束后 PLC 的指令照收") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const quint64 nBefore = rig.status().nCommandCount;   // 20261006 ZJH 指令计数
    // 20261027 ZJH 置旗放进引擎线程自己的一次轮询读（读前钩子，在 PLC 锁里）：用例线程直接置旗时，引擎这一拍可能已看过旗（还没置）、
    // 正要读 B+0——紧接着戳进去的 FGSP 就被这一拍收下，后面「不收」与内部 FACO 的一串断言跟着红（全量负载下实发一次，11 条）。
    // 在钩子里置：这一拍随后读到的 B+0 是空的（FOBJ 已清触发），之后每一拍都先看到旗；下面戳 FGSP 要拿同一把锁，必在这次读之后
    AlignEngine* pEngine = rig.engine.get();                 // 20261027 ZJH 引擎（rig 析构时先停引擎再拆 PLC，钩子不会碰到已删的引擎）
    auto pArm = std::make_shared<std::atomic<bool>>(true);   // 20261027 ZJH 只在下一笔读 B+0 时置一次（钩子活得比用例的局部量久，用共享指针）
    rig.io.with([pArm, pEngine](BvMemoryIo& m) {
        m.setReadHook([pArm, pEngine](BvMemoryIo&, int nAddr, int) {
            // 20261027 ZJH 轮询读指令块（B+0 起）的那一笔：引擎线程此刻已过了这一拍的验证旗检查
            if (nAddr == kB && pArm->exchange(false)) {
                pEngine->setFixTargetCheckActive(true);
            }
        });
        return 0;
    });
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.engine->fixTargetCheckActive(); }));   // 20261027 ZJH 等钩子真置上（空闲每 5 ms 轮询一次）
    // 20261006 ZJH PLC 这时发 FGSP：验证期间不收
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB + 50, {0, 0, 0, 0, 0});
        m.clearOps();
        m.pokeDwords(kB, {1, 6, 0, 0, 0, 0, 0});
        return 0;
    });
    // 20261027 ZJH 「不该发生」只能给固定窗口：150 ms ≈ 30 个空闲拍。旗已确定生效，负载下最多少看几拍（漏报），不会误红
    CHECK_FALSE(AlignEngineRig::waitUntil([&] { return rig.status().nCommandCount != nBefore; }, 150));
    CHECK(rig.io.with([](BvMemoryIo& m) { return m.ops().empty(); }));   // 20261006 ZJH 一笔读写都没有（不轮询、不写心跳）
    // 20261006 ZJH 内部 FACO：照算、不回复
    QString strErr;
    REQUIRE_MESSAGE(rig.engine->postInternalCommand(internalCmd(BvCmd::FACO, 30, {1, 0, 0, 0, 0}), &strErr), strErr.toStdString());
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.status().nCommandCount >= nBefore + 1; }));
    AlignEngineStatus s = rig.status();
    CHECK(s.strLastCmd == QStringLiteral("FACO"));
    CHECK_FALSE(s.bLastReplied);
    CHECK(s.eLastError == AlignErrCode::Ok);
    CHECK(s.bHasOutputs);
    REQUIRE(s.vecObject.size() == 2);
    CHECK_FALSE(s.vecObject[0].bValid);   // 20261006 ZJH 拍照状态照常消耗（BV 清状态那一段不看验证旗）
    CHECK(rig.io.with([](BvMemoryIo& m) { return m.ops().empty(); }));   // 20261006 ZJH 没往 PLC 写任何东西
    // 20261006 ZJH 再来一次：对象已被清，对位失败（7102），同样不回复
    REQUIRE(rig.engine->postInternalCommand(internalCmd(BvCmd::FACO, 30, {1, 0, 0, 0, 0}), &strErr));
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.status().nCommandCount >= nBefore + 2; }));
    s = rig.status();
    CHECK_FALSE(s.bLastReplied);
    CHECK(s.eLastError == AlignErrCode::AlignObjectImageNotOk);
    CHECK(rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB, 1)[0]; }) == 1);   // 20261006 ZJH PLC 的指令还留在 B+0
    // 20261006 ZJH 验证结束：PLC 的 FGSP 被收下并回复
    rig.engine->setFixTargetCheckActive(false);
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.status().nCommandCount >= nBefore + 3; }));
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 50, 1)[0]; }) == 1; }));
    CHECK(rig.status().strLastCmd == QStringLiteral("FGSP"));
    CHECK(rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 52, 1)[0]; }) == 6);
}

TEST_CASE("S-CMD-15 postInternalCommand：引擎没在跑返回假并说明原因") {
    AlignEngineRig rig;
    REQUIRE(rig.prepareStore());
    rig.engine = std::make_unique<AlignEngine>(rig.ws, rig.sys, &rig.io, &rig.port, rig.store.get(), rig.opts);
    QString strErr;
    CHECK_FALSE(rig.engine->postInternalCommand(internalCmd(BvCmd::FACO, 30, {1, 0, 0, 0, 0}), &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// ============================================================================
// 20261006 ZJH 分区域补偿（S-OFS-09、03-AC-26）
// ============================================================================

TEST_CASE("S-OFS-09 03-AC-26 分区域补偿（不分离 N=2）：2 行 3 列、两 Mark 图像中点落在第 1 行第 2 列 → 补偿号与下料补偿号都改成 5；"
          "落在格外 → 0；中点来源不是 0 / 1 时两号都设成指令自带的补偿号（BV 副作用照抄）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.0, 0.0, 0.0, 0.0);   // 20261006 ZJH 只借它的真值标定（不挂计算端口）
    AlignEngineRig rig;
    seedCalibP(rig, sim);
    // 20261006 ZJH 假端口：两个位置的 Mark 像点固定，图像中点 = ((2400+2600)/2, (1400+1600)/2) = (2500, 1500)
    auto fnStations = [&](double dX0, double dY0, double dX1, double dY1) {
        FakePositionPort::Station st0;
        st0.arrCand[0].dX = dX0;
        st0.arrCand[0].dY = dY0;
        rig.port.setStation(QStringLiteral("S0"), st0);
        FakePositionPort::Station st1;
        st1.arrCand[0].dX = dX1;
        st1.arrCand[0].dY = dY1;
        rig.port.setStation(QStringLiteral("S1"), st1);
    };
    fnStations(2400.0, 1400.0, 2600.0, 1600.0);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.regionOffset.bEnable = true;     // 20261006 ZJH 启用
        p.regionOffset.nRows = 2;          // 20261006 ZJH 2 行
        p.regionOffset.nCols = 3;          // 20261006 ZJH 3 列
        p.regionOffset.dStartX = 0.0;      // 20261006 ZJH 格宽 1000、格高 1000
        p.regionOffset.dStartY = 0.0;
        p.regionOffset.dWidth = 3000.0;
        p.regionOffset.dHeight = 2000.0;
        p.regionOffset.nSearchType = 0;    // 20261006 ZJH 对象两 Mark 中点
    }));
    startP(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    PlcReply r = rig.runCommand(30, {1, 1});   // 20261006 ZJH FACO 补偿号 0、下料补偿号 0
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(rig.status().nOffsetIndex == 5);
    CHECK(rig.status().nBenchOffsetIndex == 5);
    // 20261006 ZJH 中点落在格外：区号 0（BV 返回 0）
    fnStations(5000.0, 5000.0, 5200.0, 5200.0);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH 目标也重拍（假端口两侧同一像点，偏差为 0、不超限）
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {3, 2});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(rig.status().nOffsetIndex == 0);
    CHECK(rig.status().nBenchOffsetIndex == 0);
    // 20261006 ZJH 中点来源 2（条件不成立）：两号都设成指令自带的补偿号 2（下料补偿号不是 P2−1 = 0）
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.regionOffset.nSearchType = 2; }));
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {3, 1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(rig.status().nOffsetIndex == 2);
    CHECK(rig.status().nBenchOffsetIndex == 2);
}

// ============================================================================
// 20261006 ZJH 居中基准（S-ITR-07）
// ============================================================================

TEST_CASE("S-ITR-07 居中基准（不分离 N=2）：FACO 成功时 Bench 区 B+72 写「对准图像中心十字」的 O——照它走对象正好落到两台相机中心；"
          "MOVE_POS 仍是对准目标的 O；失败回复 Bench 区写 0") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    const std::vector<Vec2> vecCenters = {sim.vecCam[0].vCenterWorld, sim.vecCam[1].vCenterWorld};   // 20261006 ZJH 图像中心看到的世界点
    for (Vec2& t : sim.vecTarget) {
        t = t + Vec2{0.25, -0.15};   // 20261006 ZJH 目标 Mark 偏离相机中心：十字 ≠ 目标
    }
    AlignEngineRig rig;
    rig.ws.options.bEnableAlignBenchCenter = true;
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB + 72, {777, 777, 777});
        return 0;
    });
    PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    REQUIRE(r.vecBackup.size() == 3);
    CHECK(r.vecBackup != r.vecMovePos);
    // 20261006 ZJH 写序：清 B+0 → Bench（B+72）→ MOVE_POS → [30, 0] → 触发
    const std::vector<BvMemoryIo::Op> w = writesOfP(r);
    REQUIRE(w.size() == 5);
    CHECK(w[1].nAddr == kB + 72);
    CHECK(w[2].nAddr == kB + 64);
    // 20261006 ZJH 照 Bench 的 O 走：对象落到相机中心
    sim.moveRelative(rig.io, Axis3{r.vecBackup[0] / 1000.0, r.vecBackup[1] / 1000.0, r.vecBackup[2] / 1000.0});
    CHECK(markError(sim, vecCenters) < 0.003);
    // 20261006 ZJH 照 MOVE_POS 的 O 走（从原处）：对象落到目标
    homeP(rig, sim);
    sim.moveRelative(rig.io, movePosP(r));
    CHECK(markError(sim, sim.vecTarget) < 0.003);
    // 20261006 ZJH 失败（对象已被 FACO 用掉）：Bench 区写 0
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB + 72, {777, 777, 777});
        return 0;
    });
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(r.vecBackup == std::vector<std::int32_t>{0, 0, 0});
}

// ============================================================================
// 20261006 ZJH 多目标槽（S-SNP-13、S-CMD-08）
// ============================================================================

TEST_CASE("S-SNP-13 S-CMD-08 L3 多目标：FTGT 的 P2 选槽写入、FACO 的 P2 选槽对位——照各自的 O 走分别对准各自的目标；没拍过的槽报 7000；"
          "多目标号粘滞、八组槽随目标落盘") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    const std::vector<Vec2> vecA = sim.vecTarget;   // 20261006 ZJH 第 1 组目标
    AlignEngineRig rig;
    rig.ws.options.bEnableMultiTarget = true;
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5, 1}).nR == 0);   // 20261006 ZJH FTGT 写槽 0
    CHECK(rig.status().nMultiTargetIndex == 0);
    std::vector<Vec2> vecB = vecA;                  // 20261006 ZJH 第 2 组目标（整体挪开）
    for (Vec2& t : vecB) t = t + Vec2{0.4, -0.25};
    sim.vecTarget = vecB;
    REQUIRE(rig.runCommand(20, {5, 2}).nR == 0);   // 20261006 ZJH FTGT 写槽 1
    CHECK(rig.status().nMultiTargetIndex == 1);
    // 20261006 ZJH FACO 选槽 0：对准第 1 组
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    PlcReply r = rig.runCommand(30, {1, 1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    CHECK(rig.status().nMultiTargetIndex == 0);
    sim.moveRelative(rig.io, movePosP(r));
    CHECK(markError(sim, vecA) < 0.003);
    // 20261006 ZJH FACO 选槽 1：对准第 2 组
    homeP(rig, sim);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {1, 2});
    REQUIRE(r.bDone);
    REQUIRE(r.nR == 0);
    sim.moveRelative(rig.io, movePosP(r));
    CHECK(markError(sim, vecB) < 0.003);
    CHECK(rig.status().nMultiTargetIndex == 1);
    // 20261006 ZJH 槽 2 没拍过：「目标已拍好」= 该槽 OK = 假 → 7000
    homeP(rig, sim);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {1, 3});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
    // 20261006 ZJH 落盘：八组，前两组 OK
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecMultiTarget.size() == kBvMultiTargetMax);
    CHECK(pSd->vecMultiTarget[0].bOk);
    CHECK(pSd->vecMultiTarget[1].bOk);
    CHECK_FALSE(pSd->vecMultiTarget[2].bOk);
    REQUIRE(pSd->vecMultiTarget[1].vecTarget.size() == 2);
    CHECK(pSd->vecMultiTarget[1].vecTarget[0].coord.vPos.dX != pSd->vecMultiTarget[0].vecTarget[0].coord.vPos.dX);
}

TEST_CASE("S-SNP-13 X-31 多目标槽：FTGT 定位失败时该槽 OK 置假并落盘（BV 反把 OK 置真，【修】）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.0, 0.0, 0.0, 0.0);   // 20261006 ZJH 只借真值标定
    AlignEngineRig rig;
    rig.ws.options.bEnableMultiTarget = true;
    seedCalibP(rig, sim);
    startP(rig);
    REQUIRE(rig.runCommand(20, {5, 1}).nR == 0);   // 20261006 ZJH 槽 0 拍成功
    std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecMultiTarget.size() == kBvMultiTargetMax);
    CHECK(pSd->vecMultiTarget[0].bOk);
    rig.port.setFailSearches(100);                  // 20261006 ZJH 接下来全部找不到（含重试）
    const PlcReply r = rig.runCommand(20, {5, 1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    rig.port.setFailSearches(0);
    pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecMultiTarget.size() == kBvMultiTargetMax);
    CHECK_FALSE(pSd->vecMultiTarget[0].bOk);
}

// ============================================================================
// 20261006 ZJH 多标定扩展槽（S-PIX-04 扩展部分、S-SNP-13）
// ============================================================================

TEST_CASE("S-PIX-04 S-SNP-13 L3 多标定扩展（扩展数 1）：FTGT / FOBJ 的 P3 选扩展号写扩展槽，FACO 的 P3 按扩展号装载——两个扩展号各自对准各自的目标；"
          "FTGT 扩展号越界（P3=0 或 > 扩展数 + 1）报 5000 回失败；扩展号 = 扩展数 + 1 收下后归 0") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    const std::vector<Vec2> vecA = sim.vecTarget;   // 20261006 ZJH 扩展 1 的目标
    AlignEngineRig rig;
    rig.ws.nCalibExtensionNum = 1;                  // 20261006 ZJH 1 个扩展：标定槽 4 个，扩展槽 2 组
    worldP(rig, sim);
    // 20261006 ZJH P3 = 0 → 扩展号 −1：越界
    PlcReply r = rig.runCommand(20, {5, 0, 0});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    REQUIRE(rig.runCommand(20, {5, 0, 2}).nR == 0);   // 20261006 ZJH FTGT 扩展 1 拍第 1 组目标
    CHECK(rig.status().nExProductIndex == 1);
    std::vector<Vec2> vecB = vecA;                     // 20261006 ZJH 扩展 0 的目标
    for (Vec2& t : vecB) t = t + Vec2{-0.35, 0.3};
    sim.vecTarget = vecB;
    REQUIRE(rig.runCommand(20, {5, 0, 1}).nR == 0);   // 20261006 ZJH FTGT 扩展 0
    CHECK(rig.status().nExProductIndex == 0);
    // 20261006 ZJH 扩展 1：FOBJ 扩展 1 → FACO 扩展 1 → 对准第 1 组目标（工作槽里此时是第 2 组目标）
    REQUIRE(rig.runCommand(25, {5, 0, 2}).nR == 0);
    r = rig.runCommand(30, {1, 0, 2});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    CHECK(rig.status().nExProductIndex == 1);
    sim.moveRelative(rig.io, movePosP(r));
    CHECK(markError(sim, vecA) < 0.003);
    // 20261006 ZJH 扩展 0
    homeP(rig, sim);
    REQUIRE(rig.runCommand(25, {5, 0, 1}).nR == 0);
    r = rig.runCommand(30, {1, 0, 1});
    REQUIRE(r.bDone);
    REQUIRE(r.nR == 0);
    sim.moveRelative(rig.io, movePosP(r));
    CHECK(markError(sim, vecB) < 0.003);
    // 20261006 ZJH 落盘：两组扩展槽，目标不同
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecEx.size() == 2);
    REQUIRE(pSd->vecEx[1].vecTarget.size() == 2);
    CHECK(pSd->vecEx[1].vecTarget[0].bValid);
    CHECK(pSd->vecEx[1].vecTarget[0].coord.vPos.dX != pSd->vecEx[0].vecTarget[0].coord.vPos.dX);
    // 20261006 ZJH 扩展号 = 扩展数 + 1（P3 = 3）：BV 多放的那一个，收下后交对位工具越界归 0
    homeP(rig, sim);
    r = rig.runCommand(20, {5, 0, 3});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(rig.status().nExProductIndex == 0);
    // 20261006 ZJH P3 = 4 → 扩展号 3 > 扩展数 + 1：越界
    r = rig.runCommand(20, {5, 0, 4});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

// ============================================================================
// 20261006 ZJH 对角补偿接线（S-OFS-03 余下部分）
// ============================================================================

TEST_CASE("S-OFS-03 对角补偿（2v2，类型 3）接进引擎：不再拒绝、FACO 成功，结果与 Mark 坐标系的同一组补偿不同") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, -0.4, 0.8, 0.0);
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.arrOffset[0] = OffsetEntry{0.2, 0.1, 0.05};
        p.size.dObjectL1 = 100.0;   // 20261006 ZJH 产品尺寸（对角补偿要全部 > 0）
        p.size.dObjectW1 = 20.0;
        p.size.dTargetL2 = 100.0;
        p.size.dTargetW2 = 20.0;
        p.nPositionMode = 0;
    }));
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    REQUIRE(r.nR == 0);
    const Pose cMark = rig.status().lastOutputs.posePlatformDisplay;   // 20261006 ZJH Mark 坐标系
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.eOffsetCoord = OffsetCoordType::MarkCoordDiagonal; }));
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    const Pose cDiag = rig.status().lastOutputs.posePlatformDisplay;   // 20261006 ZJH 对角
    CHECK((std::fabs(cDiag.dX - cMark.dX) + std::fabs(cDiag.dY - cMark.dY) + std::fabs(cDiag.dDeg - cMark.dDeg)) > 1e-4);
}

// ============================================================================
// 20261006 ZJH L3：八字（S-OFS-07）与 3v3 / 4v4 / 5v5 收敛（S-SOL）
// ============================================================================

TEST_CASE("S-OFS-07 L3 八字补偿（顺八字 30°）：对象两 Mark 比目标宽 0.2 mm，FAAL 收敛后对象中点相对目标中点偏 ΔY = (d_T − d_O)/(2·tan α)，X 与角度对准") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, -0.5, 1.0, 0.0);
    // 20261006 ZJH 对象两 Mark 相距 100.2 mm（目标 100 mm）
    sim.vecObject0 = {VirtualXydPlatform::rotate(Vec2{-50.1, 0.0}, 1.0) + Vec2{1.0, -0.5}, VirtualXydPlatform::rotate(Vec2{50.1, 0.0}, 1.0) + Vec2{1.0, -0.5}};
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.eightShape.bEnable = true;
        p.eightShape.nMode = 0;
        p.eightShape.dAngleDeg = 30.0;
        p.precision.dX = 0.002;
        p.precision.dY = 0.002;
        p.precision.dD = 0.002;
        p.precision.nMaxTimes = 6;
    }));
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    const PlcReply r = rig.runCommand(32, {1}, {}, 10000);   // 20261006 ZJH FAAL
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    double dDeltaY = 0.0;   // 20261006 ZJH 期望 ΔY（数学库按两侧距离算）
    EightShapeParam param;
    param.bEnable = true;
    param.nMode = 0;
    param.dAngleDeg = 30.0;
    REQUIRE(eightShapeDeltaY(100.0, 100.2, param, &dDeltaY) == AlignStatus::Ok);
    CHECK(std::fabs(dDeltaY) > 0.1);   // 20261006 ZJH 偏移显著（≈ −0.173 mm）
    const Pose res = sim.trueResidual();   // 20261006 ZJH 目标中点 − 对象中点
    MESSAGE("eight-shape residual ", res.dX, " ", res.dY, " ", res.dDeg, " deltaY ", dDeltaY);
    CHECK(std::fabs(res.dX) < 0.003);
    CHECK(std::fabs(res.dY + dDeltaY) < 0.003);   // 20261006 ZJH 真实对象偏 +ΔY：残差 = −ΔY
    CHECK(std::fabs(res.dDeg) < 0.002);
}

TEST_CASE("S-SOL-03 S-SOL-04 S-SOL-05 L3 3v3 / 4v4 / 5v5（不分离）FAAL 自驱闭环收敛：最优化、4v4 权重（圆心取 aux2，端口只在圆位置请求 aux2）、4v4 自选点；"
          "每颗 Mark 真值残差 < 0.003 mm") {
    struct Variant {
        int nN;                 // 20261006 ZJH 位置数
        Align4v4Mode e4v4;      // 20261006 ZJH 4v4 方式（N=4 时用）
        int nAuxExpect;         // 20261006 ZJH 期望圆位置（缺省 0）请求的辅助点掩码（20261006 ZJH 评审 m3：其余位置一律 0）
    };
    const Variant aVariants[] = {
        {3, Align4v4Mode::MainPosOptimize, 0},
        {4, Align4v4Mode::MainPosOptimize, 0},
        {4, Align4v4Mode::MainPosOptimizeWeight, kAlignAuxMask2},
        {4, Align4v4Mode::Custom, 0},
        {5, Align4v4Mode::MainPosOptimize, 0},
    };
    for (const Variant& v : aVariants) {
        INFO("N=", v.nN, " 4v4 mode=", static_cast<int>(v.e4v4));
        std::vector<Vec2> vecTargets;   // 20261006 ZJH 目标 Mark：半径 60 的不规则多边形
        for (int k = 0; k < v.nN; ++k) {
            const double dA = (2.0 * 3.14159265358979323846 * k) / v.nN + 0.2 * k;
            vecTargets.push_back(Vec2{60.0 * std::cos(dA), 45.0 * std::sin(dA)});
        }
        VirtualXydPlatform sim;
        setupMarks(sim, vecTargets, 1.2, -0.8, 1.5);
        sim.bWithAux = true;   // 20261006 ZJH 辅助点全在主点上（aux2 = 圆心 = 主点）
        AlignEngineRig rig(v.nN, false);
        REQUIRE(rig.editProduct(0, [&](AlignProduct& p) {
            p.solve.e4v4 = v.e4v4;
            p.precision.dX = 0.002;
            p.precision.dY = 0.002;
            p.precision.dD = 0.002;
            p.precision.nMaxTimes = 6;
        }));
        worldP(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        rig.port.clearRecords();
        const PlcReply r = rig.runCommand(32, {1}, {}, 15000);
        REQUIRE(r.bDone);
        INFO(rig.status().strLastError.toStdString());
        CHECK(r.nR == 0);
        const double dErr = markError(sim, vecTargets);
        MESSAGE("N=", v.nN, " mode=", static_cast<int>(v.e4v4), " residual ", dErr, " rounds ", sim.rounds());
        CHECK(dErr < 0.003);
        // 20261006 ZJH 评审 m3：位置 0（圆位置）请求 nAuxExpect，其余位置什么都不要
        for (const FakePositionPort::Call& c : rig.port.calls()) {
            for (const PosRequest& req : c.vecReq) CHECK(req.nAuxMask == (req.nPosition == 0 ? v.nAuxExpect : 0));
        }
    }
}

// ============================================================================
// 20261006 ZJH P2-1 评审修正：D-120 平台坐标系补偿搬圆心（引擎层）、R-053 辅助点个数口径
// ============================================================================

TEST_CASE("D-120 L3 4v4 方式 8（权重 0.8，圆心取 aux2）+ 平台坐标系补偿 (0.05, −0.03)：FAAL 收敛后每颗对象 Mark 停在「目标 − 补偿」（BV 把圆心清 0 → 约 12 mm 的错误移动量）") {
    std::vector<Vec2> vecTargets;   // 20261006 ZJH 目标 Mark：与上面 L3 用例同一组不规则四边形
    // 20261006 ZJH 4 颗目标 Mark
    for (int k = 0; k < 4; ++k) {
        const double dA = (2.0 * 3.14159265358979323846 * k) / 4 + 0.2 * k;   // 20261006 ZJH 极角
        vecTargets.push_back(Vec2{60.0 * std::cos(dA), 45.0 * std::sin(dA)});   // 20261006 ZJH 椭圆上取点
    }
    VirtualXydPlatform sim;
    setupMarks(sim, vecTargets, 1.2, -0.8, 1.5);
    sim.bWithAux = true;   // 20261006 ZJH aux2 = 圆心 = 主点
    AlignEngineRig rig(4, false);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.solve.e4v4 = Align4v4Mode::MainPosOptimizeWeight;   // 20261006 ZJH 分支 B
        p.eOffsetCoord = OffsetCoordType::PlatformCoord;      // 20261006 ZJH 平台坐标系补偿
        p.arrOffset[0] = OffsetEntry{0.05, -0.03, 0.0};       // 20261006 ZJH 第 1 组补偿
        p.precision.dX = 0.002;
        p.precision.dY = 0.002;
        p.precision.dD = 0.002;
        p.precision.nMaxTimes = 6;
    }));
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    const PlcReply r = rig.runCommand(32, {1}, {}, 15000);   // 20261006 ZJH FAAL，补偿号 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    std::vector<Vec2> vecGoal;   // 20261006 ZJH 对象虚拟地挪 +补偿后与目标重合 → 真实产品停在目标 − 补偿
    // 20261006 ZJH 逐颗算期望
    for (const Vec2& t : vecTargets) {
        vecGoal.push_back(t - Vec2{0.05, -0.03});
    }
    const double dErr = markError(sim, vecGoal);   // 20261006 ZJH 最大偏离
    MESSAGE("D-120 residual ", dErr, " rounds ", sim.rounds());
    CHECK(dErr < 0.003);
    // 20261006 ZJH 每次下发的移动量都在合理范围（BV 清 0 圆心时第一步就差约 12 mm）
    for (const Axis3& a : sim.payloads()) {
        CHECK(std::fabs(a.dX) < 5.0);
        CHECK(std::fabs(a.dY) < 5.0);
    }
}

TEST_CASE("R-053 R-058 评审 m3 alignAuxMaskAt 按位置的辅助点口径：重构（2v2 方式 7/8、4v4 方式 1/3/9/11、分离 5v5 方式 2/4 的非圆位置）要 aux0|aux1，"
          "4v4 方式 8–11 只在圆位置要 aux2，2v2 方式 3/4 只在读辅助边的那个下标、5/6 两个下标都要 aux0|aux1；对象与目标同口径；不分离 5v5 与其余方式 0") {
    constexpr int A01 = kAlignAuxMask0 | kAlignAuxMask1;   // 20261006 ZJH aux0|aux1
    constexpr int A2 = kAlignAuxMask2;                      // 20261006 ZJH aux2
    AlignSolveParam s;   // 20261006 ZJH 方式表（圆位置缺省 0）
    // 20261006 ZJH 4v4 方式 0..12：每侧下标 k = 0..3 的期望掩码（不分离 N=4、分离 N=8 的对象半与目标半同口径）
    const int arr4v4[13][4] = {
        {0, 0, 0, 0},                       // 20261006 ZJH 0 定位点最优化
        {A01, A01, A01, A01},               // 20261006 ZJH 1 辅助点最优化（重构）
        {0, 0, 0, 0},                       // 20261006 ZJH 2 定位点几何
        {A01, A01, A01, A01},               // 20261006 ZJH 3 辅助点几何（重构）
        {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},   // 20261006 ZJH 4–7 三点基准
        {A2, 0, 0, 0},                      // 20261006 ZJH 8 定位点最优化 + 权重：只有圆（下标 0）要圆心
        {A01 | A2, A01, A01, A01},          // 20261006 ZJH 9 辅助点最优化 + 权重：重构 + 圆心
        {A2, 0, 0, 0},                      // 20261006 ZJH 10 定位点几何 + 权重
        {A01 | A2, A01, A01, A01},          // 20261006 ZJH 11 辅助点几何 + 权重
        {0, 0, 0, 0},                       // 20261006 ZJH 12 自选点
    };
    // 20261006 ZJH 逐个 4v4 方式、逐个位置
    for (int nMode = 0; nMode <= 12; ++nMode) {
        INFO("4v4 mode=", nMode);
        s.e4v4 = static_cast<Align4v4Mode>(nMode);
        for (int p = 0; p < 8; ++p) {
            INFO("position ", p);
            if (p < 4) CHECK(alignAuxMaskAt(AlignLayout{4, false}, s, p) == arr4v4[nMode][p]);   // 20261006 ZJH 不分离
            CHECK(alignAuxMaskAt(AlignLayout{8, true}, s, p) == arr4v4[nMode][p % 4]);           // 20261006 ZJH 分离：目标半同下标
        }
        CHECK(alignAuxMaskAt(AlignLayout{2, false}, s, 0) == 0);   // 20261006 ZJH 4v4 方式只在每侧 4 点时生效
    }
    // 20261006 ZJH 圆位置 2：方式 8 的圆心换到下标 2；越出 0..3 按 0
    s.e4v4 = Align4v4Mode::MainPosOptimizeWeight;
    s.nCirclePos = 2;
    CHECK(alignAuxMaskAt(AlignLayout{4, false}, s, 0) == 0);
    CHECK(alignAuxMaskAt(AlignLayout{4, false}, s, 2) == A2);
    CHECK(alignAuxMaskAt(AlignLayout{8, true}, s, 6) == A2);
    s.nCirclePos = 7;
    CHECK(alignAuxMaskAt(AlignLayout{4, false}, s, 0) == A2);
    s.e4v4 = Align4v4Mode::MainPosOptimize;    // 20261006 ZJH 复位
    s.nCirclePos = 0;
    // 20261006 ZJH 5v5（分离 N=10）：方式 2/4 重构四个非圆位置；圆位置越出 0..4 时 BV 不重构，都不要；权重点是圆相机主点，不要 aux2
    for (int nMode = 0; nMode <= 5; ++nMode) {
        INFO("5v5 mode=", nMode);
        s.e5v5 = static_cast<Align5v5Mode>(nMode);
        const bool bRestruct = (nMode == 2 || nMode == 4);   // 20261006 ZJH 重构的方式
        for (int p = 0; p < 10; ++p) {
            INFO("position ", p);
            CHECK(alignAuxMaskAt(AlignLayout{10, true}, s, p) == ((bRestruct && p % 5 != 0) ? A01 : 0));   // 20261006 ZJH 圆在 0
        }
        CHECK(alignAuxMaskAll(AlignLayout{5, false}, s) == 0);   // 20261006 ZJH BV 不分离 5v5 不重构
    }
    s.e5v5 = Align5v5Mode::AuxPosOptimizeWeight;
    s.nCirclePos = 3;
    CHECK(alignAuxMaskAt(AlignLayout{10, true}, s, 3) == 0);    // 20261006 ZJH 圆位置不要
    CHECK(alignAuxMaskAt(AlignLayout{10, true}, s, 8) == 0);    // 20261006 ZJH 目标半的圆位置同样不要
    CHECK(alignAuxMaskAt(AlignLayout{10, true}, s, 0) == A01);
    s.nCirclePos = 5;
    CHECK(alignAuxMaskAll(AlignLayout{10, true}, s) == 0);      // 20261006 ZJH 圆位置越界：不重构
    s.e5v5 = Align5v5Mode::MainPosOptimize;
    s.nCirclePos = 0;
    // 20261006 ZJH 2v2 方式 0..8：下标 0 / 1 的期望（不分离 N=2、分离 N=4 同口径）
    const int arr2v2[9][2] = {
        {0, 0}, {0, 0}, {0, 0},   // 20261006 ZJH 0–2 只用主点
        {0, A01},                 // 20261006 ZJH 3 位置取 P0、角取位置 2 的辅助边
        {A01, 0},                 // 20261006 ZJH 4 位置取 P1、角取位置 1 的辅助边
        {A01, A01}, {A01, A01},   // 20261006 ZJH 5/6 两条辅助边求交
        {A01, A01}, {A01, A01},   // 20261006 ZJH 7/8 重构
    };
    for (int nMode = 0; nMode <= 8; ++nMode) {
        INFO("2v2 mode=", nMode);
        s.e2v2 = static_cast<Align2v2Mode>(nMode);
        for (int p = 0; p < 4; ++p) {
            INFO("position ", p);
            if (p < 2) CHECK(alignAuxMaskAt(AlignLayout{2, false}, s, p) == arr2v2[nMode][p]);
            CHECK(alignAuxMaskAt(AlignLayout{4, true}, s, p) == arr2v2[nMode][p % 2]);
        }
    }
    // 20261006 ZJH 越界位置、1v1、3v3：0
    s.e2v2 = Align2v2Mode::AuxPosCenter;
    CHECK(alignAuxMaskAt(AlignLayout{2, false}, s, 2) == 0);
    CHECK(alignAuxMaskAt(AlignLayout{2, false}, s, -1) == 0);
    CHECK(alignAuxMaskAll(AlignLayout{1, false}, s) == 0);
    CHECK(alignAuxMaskAll(AlignLayout{3, false}, s) == 0);
    // 20261006 ZJH 文字：连续从 aux0 起写区间，否则逐个列出
    CHECK(alignAuxMaskText(A01) == QStringLiteral("aux0..aux1"));
    CHECK(alignAuxMaskText(A01 | A2) == QStringLiteral("aux0..aux2"));
    CHECK(alignAuxMaskText(A2) == QStringLiteral("aux2"));
    CHECK(alignAuxMaskText(kAlignAuxMask0 | A2) == QStringLiteral("aux0, aux2"));
    CHECK(alignAuxMaskText(0).isEmpty());
}

// ============================================================================
// 20261006 ZJH P2-2a 评审修正（dc16351 评审：2 Major + 8 Minor）
// ============================================================================

TEST_CASE("P2-2a 评审 M1 内部指令队列不跨启停：暂停接收时投进的内部 FACO 在停止 / 再运行后不再执行（不计数、不清对象 OK、不落盘），"
          "之后 PLC 的 FACO 照常成功（修前它在再运行后被执行，PLC 的 FACO 莫名报 7001）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    rig.engine->holdCommands(true);             // 20261006 ZJH 组合根重装前先暂停接收：内部指令也不取
    QString strErr;
    REQUIRE_MESSAGE(rig.engine->postInternalCommand(internalCmd(BvCmd::FACO, 30, {1, 0, 0, 0, 0}), &strErr), strErr.toStdString());
    const quint64 nBefore = rig.status().nCommandCount;   // 20261006 ZJH 投递之后的计数
    QThread::msleep(60);
    CHECK(rig.status().nCommandCount == nBefore);   // 20261006 ZJH 暂停中没取
    rig.engine->stop();                             // 20261006 ZJH 停（引擎对象复用，同组合根重装）
    startP(rig);                                    // 20261006 ZJH 再运行
    // 20261006 ZJH 等 300 ms：修前队列里那条 FACO 在这时被执行（不回 PLC、却清掉对象 OK 并落盘）
    CHECK_FALSE(AlignEngineRig::waitUntil([&] { return rig.status().nCommandCount > nBefore; }, 300));
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecObject.size() == 2);
    CHECK(s.vecObject[0].bValid);                   // 20261006 ZJH 对象 OK 还在
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecObject.size() == 2);
    CHECK(pSd->vecObject[0].bValid);                // 20261006 ZJH 盘上也没被清
    const PlcReply r = rig.runCommand(30, {1});     // 20261006 ZJH PLC 的 FACO
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
}

TEST_CASE("P2-2a 评审 M1 固定目标验证旗不跨启停：验证中停止，旗随停止复位；停着时又被置上，再运行时同样复位——照常轮询、回复 PLC"
          "（修前再运行后不轮询不心跳，PLC 看视觉离线）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    worldP(rig, sim);
    rig.engine->setFixTargetCheckActive(true);      // 20261006 ZJH 验证中
    REQUIRE(rig.engine->fixTargetCheckActive());
    rig.engine->stop();                             // 20261006 ZJH 验证途中停机
    CHECK_FALSE(rig.engine->fixTargetCheckActive());   // 20261006 ZJH 停止收尾复位
    rig.engine->setFixTargetCheckActive(true);      // 20261006 ZJH 停着时界面迟到的一笔
    startP(rig);
    CHECK_FALSE(rig.engine->fixTargetCheckActive());   // 20261006 ZJH 启动复位
    const PlcReply r = rig.runCommand(6, {}, {}, 1500);   // 20261006 ZJH FGSP
    REQUIRE(r.bDone);
    CHECK(r.bTriggered);
    CHECK(r.nCode == 6);
}

TEST_CASE("P2-2a 评审 M2 R-048 订正 扩展号跨停止 / 运行与切品种粘滞（BV 对位工具只在构造时置 0、只由 SetAlignExProductIndex 改）："
          "FOBJ 设扩展号 1 → 停 / 起后仍是 1——FMCO 按扩展 1 的标定槽算、TargetSearchExProduct 关着的 FTGT 写扩展槽 1；FSPC 切走切回仍是 1") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    rig.ws.nCalibExtensionNum = 1;                    // 20261006 ZJH 扩展 1 个：标定槽 4 个（c = i + 2e）、扩展槽 2 组
    rig.ws.options.bTargetSearchExProduct = false;    // 20261006 ZJH 目标拍照不改扩展号（沿用对位工具里的）
    seedCalibP(rig, sim);
    {
        // 20261006 ZJH 扩展 0 的两个标定槽作废：按扩展 0 对位报 7101，按扩展 1 才算得出
        AlignCalibRecord rec = *rig.store->calib(0);
        rec.vecSlots[0].info.bValid = false;
        rec.vecSlots[1].info.bValid = false;
        QString e;
        REQUIRE(rig.store->saveCalib(0, rec, &e));
    }
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startP(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);         // 20261006 ZJH FTGT：扩展号仍是 0（写扩展槽 0）
    REQUIRE(rig.runCommand(25, {5, 0, 2}).nR == 0);   // 20261006 ZJH FOBJ P3 = 2 → 扩展号 1
    REQUIRE(rig.status().nExProductIndex == 1);
    rig.engine->stop();                               // 20261006 ZJH 停 / 起（引擎对象复用）
    startP(rig);
    CHECK(rig.status().nExProductIndex == 1);         // 20261006 ZJH 修前 loadRuntime 归 0
    const PlcReply r = rig.runCommand(94, {1});       // 20261006 ZJH FMCO 1 组：不改扩展号，按对位工具里的扩展号取标定槽
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);                                 // 20261006 ZJH 修前按扩展 0 → 7101
    REQUIRE(rig.runCommand(20, {5}).nR == 0);         // 20261006 ZJH FTGT（TargetSearchExProduct 关）写当前扩展号的扩展槽
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecEx.size() == 2);
    REQUIRE(pSd->vecEx[1].vecTarget.size() == 2);
    CHECK(pSd->vecEx[1].vecTarget[0].bValid);         // 20261006 ZJH 修前写进扩展槽 0，扩展槽 1 的目标从没写过
    REQUIRE(rig.runCommand(5, {2}).nR == 0);          // 20261006 ZJH FSPC 切到品种 2
    CHECK(rig.status().nExProductIndex == 1);
    REQUIRE(rig.runCommand(5, {1}).nR == 0);          // 20261006 ZJH 切回品种 1
    CHECK(rig.status().nExProductIndex == 1);
}

TEST_CASE("P2-2a 评审 m1 FALG 开居中基准、居中算成而主对位失败：失败回复带居中刷新后的绝对位（BV 入口取的指针指着成员缓冲，"
          "居中成功后 GetAlignPlatformMovementResults 把它刷成居中的 A，B:39386-39396、VA:55518 / 55529）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bEnableAlignBenchCenter = true;
    worldP(rig, sim);
    // 20261006 ZJH 位置 2 的目标像点非有限：主对位算不出；居中那一次目标换成图像中心十字，照常算成
    sim.vecTarget[1] = Vec2{std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::quiet_NaN()};
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ（平台在 0）
    const PlcReply r = rig.runCommand(31, {1});  // 20261006 ZJH FALG
    REQUIRE(r.bDone);
    const AlignEngineStatus s = rig.status();
    INFO(s.strLastError.toStdString());
    CHECK(r.nR == -1);
    CHECK(static_cast<int>(s.eLastError) >= static_cast<int>(AlignErrCode::AlignCalibEmpty));        // 20261006 ZJH 主对位失败（7100…7109）
    CHECK(static_cast<int>(s.eLastError) <= static_cast<int>(AlignErrCode::AlignDeviationFailed));
    REQUIRE(s.bHasOutputs);                                 // 20261006 ZJH 居中那一次算成、留下了输出
    const Axis3 aBench = s.lastOutputs.axisAbsolute;        // 20261006 ZJH 居中的绝对位
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(aBench.dX), ints(aBench.dY), ints(aBench.dD)});
    CHECK(r.vecMovePos != std::vector<std::int32_t>{0, 0, 0});   // 20261006 ZJH 修前带入口现算的 a0 + 0 = 平台当前位 (0,0,0)
}

TEST_CASE("P2-2a 评审 m2 多目标覆盖不动「上次成功的模板号」（BV 存在独立数组 m_vnTargetSearchSuccessPatIndex，覆盖时不碰，VA:34201-34211）："
          "FTGC 从模板 2 拍第 1 组、从模板 0 拍第 2 组 → FACO 选第 1 组 → 工作槽模板号仍是 0，随后 FTGC P2 = 10 从模板 0 起") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bEnableMultiTarget = true;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.target.bCandidateEnable = true; }));   // 20261006 ZJH FTGC 走候补：区间 [S, 4]，虚拟平台在起点就找到
    worldP(rig, sim);
    REQUIRE(rig.runCommand(21, {5, 3, 1}).nR == 0);   // 20261006 ZJH FTGC 起点 2、写第 1 组
    REQUIRE(rig.status().vecTarget.size() == 2);
    CHECK(rig.status().vecTarget[0].nCandidate == 2);
    REQUIRE(rig.runCommand(21, {5, 1, 2}).nR == 0);   // 20261006 ZJH FTGC 起点 0、写第 2 组
    CHECK(rig.status().vecTarget[0].nCandidate == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);         // 20261006 ZJH FOBJ
    const PlcReply r = rig.runCommand(30, {1, 1});    // 20261006 ZJH FACO 选第 1 组（模板 2 拍的）
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].nCandidate == 0);            // 20261006 ZJH 修前被第 1 组整槽覆盖成 2
    CHECK(s.vecTarget[1].nCandidate == 0);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(21, {5, 10, 2}).nR == 0);  // 20261006 ZJH FTGC P2 = 10：从各位置上次成功的模板号起
    const QVector<FakePositionPort::Call> vecCalls = rig.port.calls();
    REQUIRE_FALSE(vecCalls.isEmpty());
    for (const PosRequest& req : vecCalls.front().vecReq) {
        CHECK(req.nCandStart == 0);                   // 20261006 ZJH 修前从 2 起
    }
}

TEST_CASE("P2-2a 评审 m4 postInternalCommand 白名单：只收 FACO（类别一律按表内指令执行），FTGT / FCLB / FRST 拒绝并点名，一条都不执行") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    const quint64 nBefore = rig.status().nCommandCount;
    // 20261006 ZJH 不在白名单里的
    for (BvCmd e : {BvCmd::FTGT, BvCmd::FCLB, BvCmd::FRST}) {
        QString strErr;
        INFO(bvCommandName(e));
        CHECK_FALSE(rig.engine->postInternalCommand(internalCmd(e, 20, {5, 0, 0, 0, 0}), &strErr));
        CHECK(strErr.contains(QString::fromLatin1(bvCommandName(e))));   // 20261006 ZJH 说明点名
    }
    QThread::msleep(60);
    CHECK(rig.status().nCommandCount == nBefore);   // 20261006 ZJH 一条都没执行
    BvCommand cmd = internalCmd(BvCmd::FACO, 30, {1, 0, 0, 0, 0});
    cmd.eClass = BvCommandClass::Unknown;           // 20261006 ZJH 调用方给错了类别：引擎强制按表内指令执行
    QString strErr;
    REQUIRE_MESSAGE(rig.engine->postInternalCommand(cmd, &strErr), strErr.toStdString());
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.status().nCommandCount > nBefore; }));
    const AlignEngineStatus s = rig.status();
    INFO(s.strLastError.toStdString());
    CHECK(s.strLastCmd == QStringLiteral("FACO"));
    CHECK(s.eLastError == AlignErrCode::Ok);        // 20261006 ZJH 修前按未知指令报 5001
    CHECK(s.bHasOutputs);
    CHECK_FALSE(s.bLastReplied);                    // 20261006 ZJH 内部指令不回复
}

TEST_CASE("P2-2a 评审 m5 固定目标验证旗只管内部指令：旗在 PLC 的 FACO 收下之后、执行之前被置上——这条 PLC FACO 照常检查、照常回复"
          "（修前按全局旗不回复，PLC 干等自己的超时）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    auto pArm = std::make_shared<std::atomic<bool>>(true);   // 20261006 ZJH 只在下一笔清触发时置一次（钩子活得比用例的局部量久，用共享指针）
    AlignEngine* pEngine = rig.engine.get();                  // 20261006 ZJH 引擎（rig 析构时先停引擎再拆 PLC）
    rig.io.with([pArm, pEngine](BvMemoryIo& m) {
        // 20261006 ZJH 引擎读到触发后写 B+0 = 0 清触发：就在这一刻（执行体开始之前）界面置上验证旗
        m.setWriteHook([pArm, pEngine](BvMemoryIo&, int nAddr, const QVector<quint16>& w) {
            if (nAddr == kB && !w.isEmpty() && w[0] == 0 && pArm->exchange(false)) {
                pEngine->setFixTargetCheckActive(true);
            }
        });
        return 0;
    });
    const PlcReply r = rig.runCommand(30, {1});   // 20261006 ZJH PLC 的 FACO
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(rig.engine->fixTargetCheckActive());     // 20261006 ZJH 旗确实是在执行这条之前置上的
    CHECK(r.bTriggered);                           // 20261006 ZJH 照常回复
    CHECK(r.nCode == 30);
    CHECK(r.nR == 0);
    CHECK(rig.status().bLastReplied);
    rig.engine->setFixTargetCheckActive(false);    // 20261006 ZJH 收尾
}

TEST_CASE("P2-2a 评审 m6 FAFO 计算步刷新 K-11 旧值（BV 求取同样写成员 m_ObjectMarkPlatformPos，BAT:25473）：FAFO 之后对象位置 2 换算失败，"
          "FACO 沿用的是 FAFO 刚换算的点——与新算同值、偏差为 0（修前沿用启动时的零值，算出无意义偏差）") {
    VirtualXydPlatform sim;
    setupSeparate(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);      // 20261006 ZJH FTGT 后半
    REQUIRE(rig.runCommand(25, {12}).nR == 0);      // 20261006 ZJH FOBJ 前半
    PlcReply r = rig.runCommand(92, {2, 0, 2});     // 20261006 ZJH FAFO 计算步，写第 2 组
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    setDistortion(rig, 1, 1);                       // 20261006 ZJH 位置 2 开畸变校正：对象位置 2 换算报不支持 → K-11 沿用旧值
    r = rig.runCommand(30, {1, 1, 2});              // 20261006 ZJH FACO 用第 2 组目标固定补偿：同一次拍照，偏差应为 0
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(std::abs(r.vecMovePos[0]) <= 2);
    CHECK(std::abs(r.vecMovePos[1]) <= 2);
    CHECK(std::abs(r.vecMovePos[2]) <= 2);
}

TEST_CASE("P2-2a 评审 m6 K-11 旧值是重构之后的点（BV 在 m_ObjectMarkPlatformPos 上原地重构，BAT:33295 / 34190）：分离 2v2 方式 7，"
          "对象位置 2 换算失败时沿用上次重构后的点——公共边方向随之改判，结果等于「位置 2 的主点就在重构点上」时的新算") {
    VirtualXydPlatform sim;
    setupSeparate(sim, 0.0, 0.0, 0.0);   // 20261006 ZJH 只借四台相机与真值标定（像点由假端口固定给）
    AlignEngineRig rig(4, true);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.solve.e2v2 = Align2v2Mode::AuxPosCenter; }));
    seedCalibP(rig, sim);
    // 20261006 ZJH 一个位置工位：主点与 aux0 / aux1 都按世界坐标给（真值标定下平台坐标 = 世界 − 旋转中心，重构与平移可交换）
    auto fnStation = [&](int k, const Vec2& wMain, const Vec2& wAux0, const Vec2& wAux1) {
        const Vec2 m = sim.worldToPixel(k, wMain);    // 20261006 ZJH 主点像素
        const Vec2 a0 = sim.worldToPixel(k, wAux0);   // 20261006 ZJH aux0 像素
        const Vec2 a1 = sim.worldToPixel(k, wAux1);   // 20261006 ZJH aux1 像素
        FakePositionPort::Station st;
        st.arrCand[0].dX = m.dX;
        st.arrCand[0].dY = m.dY;
        st.arrCand[0].arrAux[0] = PosAux{a0.dX, a0.dY, 0.0};
        st.arrCand[0].arrAux[1] = PosAux{a1.dX, a1.dY, 0.0};
        rig.port.setStation(QStringLiteral("S%1").arg(k), st);
    };
    // 20261006 ZJH 对象：主点 P0 (−50,0)、P1 (50,0) 水平（公共边用 aux0、侧边用 aux1）；侧边点在主点下方 10 mm（侧边线竖直）；
    // 公共边过 (−50,−5) 与 (60,120) → 重构后 P0r = (−50,−5)、P1r = (50, −5 + 125·100/110)，P0→P1r 的角约 47.4°（> 45° 改判竖直）
    const double dP1rY = -5.0 + 125.0 * 100.0 / 110.0;   // 20261006 ZJH P1r 的 y
    fnStation(0, Vec2{-50.0, 0.0}, Vec2{-50.0, -5.0}, Vec2{-50.0, 10.0});
    fnStation(1, Vec2{50.0, 0.0}, Vec2{60.0, 120.0}, Vec2{50.0, 10.0});
    // 20261006 ZJH 目标：(−50,2)、(50,1)，公共边点在上方 5 mm、侧边点在下方 10 mm
    fnStation(2, Vec2{-50.0, 2.0}, Vec2{-50.0, -3.0}, Vec2{-50.0, 12.0});
    fnStation(3, Vec2{50.0, 1.0}, Vec2{50.0, -4.0}, Vec2{50.0, 11.0});
    startP(rig);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);      // 20261006 ZJH FTGT 后半
    REQUIRE(rig.runCommand(25, {12}).nR == 0);      // 20261006 ZJH FOBJ 前半
    const PlcReply rOrig = rig.runCommand(30, {1});  // 20261006 ZJH 全部新算（公共边水平）；旧值表里留下这一次的对象点
    REQUIRE(rOrig.bDone);
    REQUIRE(rOrig.vecMovePos.size() == 3);
    setDistortion(rig, 1, 1);                       // 20261006 ZJH 位置 2 换算报不支持 → K-11
    REQUIRE(rig.runCommand(25, {12}).nR == 0);      // 20261006 ZJH FOBJ（同样的像点；FACO 成败都不影响）
    const PlcReply rK11 = rig.runCommand(30, {1});
    REQUIRE(rK11.bDone);
    // 20261006 ZJH 参照：标定复原，位置 2 的主点直接放在 P1r 上（辅助点不变）→ 新算
    setDistortion(rig, 1, 0);
    fnStation(1, Vec2{50.0, dP1rY}, Vec2{60.0, 120.0}, Vec2{50.0, 10.0});
    REQUIRE(rig.runCommand(25, {12}).nR == 0);
    const PlcReply rRef = rig.runCommand(30, {1});
    REQUIRE(rRef.bDone);
    MESSAGE("orig ", rOrig.vecMovePos[0], " ", rOrig.vecMovePos[1], " ", rOrig.vecMovePos[2], "  k11 ", rK11.vecMovePos[0], " ", rK11.vecMovePos[1],
            " ", rK11.vecMovePos[2], "  ref ", rRef.vecMovePos[0], " ", rRef.vecMovePos[1], " ", rRef.vecMovePos[2]);
    CHECK_FALSE(movePosNear(rOrig, rRef, 1000));    // 20261006 ZJH 方向改判确实改变了结果（否则下面的比对证明不了什么）
    CHECK(movePosNear(rK11, rRef, 1));              // 20261006 ZJH 沿用重构后的点（修前沿用重构前的点 = 与 rOrig 相同）
    CHECK(rK11.nR == rRef.nR);
}

TEST_CASE("P2-2a 评审 m7 FCLB / FAFO 采图同样记下图像尺寸（BV m_vImageSearch 任何采图都更新）：分离工位新起的引擎里目标位置没取过图，"
          "居中十字 NG（7103 点名位置 3）；FCLB 在位置 3 拍到一帧（定位失败也算）后只剩位置 4；FAFO 目标步之后两个都可用（居中算成，主对位跨 300 mm 超限 7002）") {
    VirtualXydPlatform sim;
    setupSeparate(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.options.bEnableAlignBenchCenter = true;
    rig.ws.options.eTargetAutoCalib = TargetAutoCalibAlignMode::ToTarget;   // 20261006 ZJH 目标位置也能 FCLB（换算口径与缺省相同）
    worldP(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT 后半（落盘）
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 前半（落盘）
    rig.engine->stop();                          // 20261006 ZJH 换一个新引擎：结果槽从 SearchData 恢复，图像尺寸记录是空的
    rig.engine.reset();
    startP(rig);
    PlcReply r = rig.runCommand(30, {1});        // 20261006 ZJH FACO：居中十字的目标位置都 NG
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::AlignTargetImageNotOk);
    CHECK(rig.status().strLastError.contains(QStringLiteral("目标位置 3")));
    sim.setLost(2, true);                        // 20261006 ZJH 位置 3 的标定 Mark 找不到：FCLB 第 1 点拍到帧、定位失败
    r = rig.runCommand(10, {1, 3});              // 20261006 ZJH FCLB nMarkType = 1、标定号 3
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CalibSearchErr);
    sim.setLost(2, false);
    homeP(rig, sim);                             // 20261006 ZJH 平台回 0
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::AlignTargetImageNotOk);
    INFO(rig.status().strLastError.toStdString());
    CHECK(rig.status().strLastError.contains(QStringLiteral("目标位置 4")));   // 20261006 ZJH 修前仍卡在位置 3
    r = rig.runCommand(92, {0, 12, 1});          // 20261006 ZJH FAFO 目标步（码 11）：关联标定归 P6 回 6000，但目标位置「采过图」
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CalibWholeDmcodeFailed);
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);   // 20261006 ZJH 居中过了（修前 7103）
}

TEST_CASE("P2-2a 评审 m3 拍照请求的辅助点按位置要：2v2 方式 3 只在位置 2 要 aux0 / aux1（位姿取位置 2 的辅助边），4v4 方式 8 只在圆位置要 aux2、其余不要") {
    {
        VirtualXydPlatform sim;
        sim.setupDefault(0.8, -0.6, 1.2, 0.0);
        sim.bWithAux = true;
        AlignEngineRig rig;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.solve.e2v2 = Align2v2Mode::MainPosP1AuxL2; }));   // 20261006 ZJH 方式 3
        worldP(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        REQUIRE_FALSE(rig.port.calls().isEmpty());
        for (const FakePositionPort::Call& c : rig.port.calls()) {
            for (const PosRequest& req : c.vecReq) {
                INFO("2v2 mode 3 position ", req.nPosition);
                CHECK(req.nAuxMask == (req.nPosition == 1 ? (kAlignAuxMask0 | kAlignAuxMask1) : 0));   // 20261006 ZJH 位置 2 要 aux0|aux1
            }
        }
    }
    {
        std::vector<Vec2> vecTargets;   // 20261006 ZJH 4 颗目标 Mark（同上面的 L3）
        for (int k = 0; k < 4; ++k) {
            const double dA = (2.0 * 3.14159265358979323846 * k) / 4 + 0.2 * k;
            vecTargets.push_back(Vec2{60.0 * std::cos(dA), 45.0 * std::sin(dA)});
        }
        VirtualXydPlatform sim;
        setupMarks(sim, vecTargets, 1.2, -0.8, 1.5);
        sim.bWithAux = true;
        AlignEngineRig rig(4, false);
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.solve.e4v4 = Align4v4Mode::MainPosOptimizeWeight;   // 20261006 ZJH 方式 8：不重构，只有权重点取圆相机 aux2
            p.solve.nCirclePos = 2;                               // 20261006 ZJH 圆在位置 3
        }));
        worldP(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        REQUIRE_FALSE(rig.port.calls().isEmpty());
        for (const FakePositionPort::Call& c : rig.port.calls()) {
            for (const PosRequest& req : c.vecReq) {
                INFO("4v4 mode 8 position ", req.nPosition);
                CHECK(req.nAuxMask == (req.nPosition == 2 ? kAlignAuxMask2 : 0));   // 20261006 ZJH 只有圆位置要 aux2（修前每个位置都要 aux0..aux2）
            }
        }
    }
}
