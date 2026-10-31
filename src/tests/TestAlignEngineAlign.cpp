// 20261005 ZJH BetterVision 对位复刻 P1-4（C 阶段）：对位族与标定族指令的规格用例（FACO / FALG / 拍完即对位 / FCCI / 补偿号 / R-002）。
// 夹具同 TestAlignEngineLoop：AlignEngineRig + VirtualXydPlatform，但这里一律用**真值标定**、不加噪声——结果精确，
// 期望值直接拿引擎状态里的输出量（P / C / O / A）与 PLC 寄存器逐值对，并用虚拟平台验证「照这个量走过去就对准了」。
// 期望值抄 03 §2.15–§2.16、§1.3.2–§1.3.4、§2.50、§6.4（AC-20…24），10 章 S-CMD-01…08、S-REG-07、S-OFS-05、S-CAL-12、S-PIX-10，
// 差异登记表 R-002（2v2 方式 7/8 的两个重构时点）、X-23（拍完即对位的补偿号开关）。
#include <doctest/doctest.h>
#include "AlignEngineSimSupport.h"
#include <cmath>
#include <cstdint>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::BvMemoryIo;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

constexpr int kB = AlignEngineRig::kB;   // 20261005 ZJH 基址 100

// 20261005 ZJH 物理量 → PLC 整数（指数 3，四舍五入远离零）
std::int32_t ints(double v) {
    return static_cast<std::int32_t>(std::lround(v * 1000.0));
}

// 20261005 ZJH 起引擎
void startRigA(AlignEngineRig& rig) {
    QString strErr;
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261005 ZJH 真值标定写进品种 nProduct（基准轴位 0）
void seedCalibA(AlignEngineRig& rig, VirtualXydPlatform& sim, int nProduct = 0) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
    for (int k = 0; k < rig.ws.nPositionNum; ++k) rec.vecSlots[k].info = sim.trueCalib(k, Axis3());
    QString e;
    REQUIRE(rig.store->saveCalib(nProduct, rec, &e));
}

// 20261005 ZJH 搭世界（真值标定、无噪声）
void worldA(AlignEngineRig& rig, VirtualXydPlatform& sim, bool bCalib = true) {
    if (bCalib) seedCalibA(rig, sim);
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startRigA(rig);
}

// 20261005 ZJH 只取写操作
std::vector<BvMemoryIo::Op> writesOfA(const PlcReply& r) {
    std::vector<BvMemoryIo::Op> vec;
    for (const BvMemoryIo::Op& op : r.vecOps) {
        if (op.bWrite) vec.push_back(op);
    }
    return vec;
}

// 20261005 ZJH 字序列 → 双字
std::vector<std::int32_t> dwordsA(const QVector<quint16>& w) {
    std::vector<std::int32_t> vec;
    for (qsizetype i = 0; i + 1 < w.size(); i += 2) {
        vec.push_back(static_cast<std::int32_t>(static_cast<std::uint32_t>(w[i]) | (static_cast<std::uint32_t>(w[i + 1]) << 16)));
    }
    return vec;
}

// 20261005 ZJH MOVE_POS 三个值 → 物理量
Axis3 movePos(const PlcReply& r) {
    REQUIRE(r.vecMovePos.size() == 3);
    return Axis3{r.vecMovePos[0] / 1000.0, r.vecMovePos[1] / 1000.0, r.vecMovePos[2] / 1000.0};
}

}  // namespace

// ============================================================================
// 20261005 ZJH FACO（S-CMD-01…03）
// ============================================================================

TEST_CASE("S-CMD-01 03-AC-20 FACO 成功：MOVE_POS 写 O → [30, 0] → 触发；照 O 走就对准；对象 OK 清除并落盘，再发 FACO 报 7001，只重拍对象即可再成功") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH FOBJ
    PlcReply r = rig.runCommand(30, {1});       // 20261005 ZJH FACO 补偿号 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 30);
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    AlignEngineStatus s = rig.status();
    REQUIRE(s.bHasOutputs);
    const Pose o = s.lastOutputs.posePlatformMotion;   // 20261005 ZJH 运动版 O
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(o.dX), ints(o.dY), ints(o.dDeg)});
    // 20261005 ZJH 写序（S-HSK-03）：清 B+0 → MOVE_POS → [30, 0] → 触发
    const std::vector<BvMemoryIo::Op> w = writesOfA(r);
    REQUIRE(w.size() == 4);
    CHECK(w[0].nAddr == kB);
    CHECK(w[1].nAddr == kB + 64);
    CHECK(w[2].nAddr == kB + 52);
    CHECK(dwordsA(w[2].vecWords) == std::vector<std::int32_t>{30, 0});
    CHECK(w[3].nAddr == kB + 50);
    sim.moveRelative(rig.io, movePos(r));   // 20261005 ZJH PLC 照 O 走
    const Pose res = sim.trueResidual();
    CHECK(std::fabs(res.dX) < 0.002);
    CHECK(std::fabs(res.dY) < 0.002);
    CHECK(std::fabs(res.dDeg) < 0.002);
    // 20261005 ZJH 消耗拍照状态（BenchObject=0 缺省）：对象清、目标留（BenchTarget=1 缺省），并落盘。
    // 20261006 ZJH 评审 F6：清的是逐位置的 OK（照 BV ResetAllMarkImagePosState），「已拍好」旗不动——下一条 FACO 入口按逐位置 OK 重算
    CHECK(s.bObjectSucceed);
    CHECK(s.bTargetSucceed);
    REQUIRE(s.vecObject.size() == 2);
    CHECK_FALSE(s.vecObject[0].bValid);
    CHECK_FALSE(s.vecObject[1].bValid);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecObject.size() == 2);
    CHECK_FALSE(pSd->vecObject[0].bValid);
    CHECK_FALSE(pSd->vecObject[1].bValid);
    CHECK(pSd->vecTarget[0].bValid);
    // 20261005 ZJH 紧接再发 FACO：对象未成功（7001），偏差写 0
    r = rig.runCommand(30, {1});
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectSearchErr);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{0, 0, 0});
    // 20261005 ZJH 只重拍对象即可（S-CMD-09 用例）
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {1});
    CHECK(r.nR == 0);
}

TEST_CASE("S-CMD-02 03-AC-21 K-21 FACO 目标补偿：X 轴负向、dx=0.1 时正常分支写 O−0.1、超限分支写 O+0.1（原始补偿，不按轴向取反），超限不清对象") {
    for (bool bOver : {false, true}) {
        CAPTURE(bOver);
        VirtualXydPlatform sim;
        sim.setupDefault(0.8, -0.6, 1.2, 0.0);
        sim.sign.nX = -1;   // 20261005 ZJH X 轴负向
        AlignEngineRig rig;
        rig.ws.platform.sign.nX = -1;
        // 20261005 ZJH 超限分支：防撞限位收得极小，任何移动量都超
        if (bOver) {
            rig.ws.options.moveLimit = AxisMoveLimit{0.0001, 0.0001, 0.0001, -0.0001, -0.0001, -0.0001, MoveLimitJudgeMode::Normal};
        }
        REQUIRE(rig.prepareStore());
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.bTargetOffsetEnable = true;
            p.vTargetOffset = Vec2{0.1, 0.0};
        }));
        worldA(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        const PlcReply r = rig.runCommand(30, {1});
        REQUIRE(r.bDone);
        const AlignEngineStatus s = rig.status();
        INFO(s.strLastError.toStdString());
        const Pose o = s.lastOutputs.posePlatformMotion;   // 20261005 ZJH 不含补偿的 O
        REQUIRE(r.vecMovePos.size() == 3);
        if (bOver) {
            CHECK(r.nR == -1);
            CHECK(s.eLastError == AlignErrCode::PlatformMoveOverFlow);
            CHECK(r.vecMovePos[0] == ints(o.dX + 0.1));   // 20261005 ZJH O + 原始 dx
            CHECK(s.bObjectSucceed);                      // 20261005 ZJH 超限不清拍照状态
            REQUIRE(s.vecObject.size() == 2);
            CHECK(s.vecObject[0].bValid);                 // 20261006 ZJH 逐位置 OK 也没清
        } else {
            CHECK(r.nR == 0);
            CHECK(r.vecMovePos[0] == ints(o.dX - 0.1));   // 20261005 ZJH O + (−1)·dx
            REQUIRE(s.vecObject.size() == 2);
            CHECK_FALSE(s.vecObject[0].bValid);           // 20261006 ZJH 成功清逐位置 OK（旗不动，评审 F6）
        }
        CHECK(r.vecMovePos[1] == ints(o.dY));
        CHECK(r.vecMovePos[2] == ints(o.dDeg));
    }
}

TEST_CASE("S-CMD-03 03-AC-22 S-ITR-03 FACO 一次对位精度：未达标回 RePlcSymbol（缺省 2）、偏差照写、拍照状态不清；达标回 0") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bOneAlignPrecision = true;
    REQUIRE(rig.prepareStore());
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.precision.dX = 0.01;
        p.precision.dY = 0.01;
        p.precision.dD = 0.01;
    }));
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 2);   // 20261005 ZJH 精度未达
    const Pose o = rig.status().lastOutputs.posePlatformMotion;
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(o.dX), ints(o.dY), ints(o.dDeg)});
    CHECK(rig.status().bObjectSucceed);   // 20261005 ZJH 不清
    REQUIRE(rig.status().vecObject.size() == 2);
    CHECK(rig.status().vecObject[0].bValid);   // 20261006 ZJH 逐位置 OK 也不清
    sim.moveRelative(rig.io, movePos(r));  // 20261005 ZJH PLC 走完
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(30, {1});           // 20261005 ZJH 再算：已达标
    CHECK(r.nR == 0);
    REQUIRE(rig.status().vecObject.size() == 2);
    CHECK_FALSE(rig.status().vecObject[0].bValid);   // 20261006 ZJH 达标成功：清逐位置 OK（旗不动，评审 F6）
}

TEST_CASE("03-AC-03 S-HSK-04 合帧 FACO：B+50 一帧 [1, 30, 0, 0,0,0,0, O_x, O_y, O_d]，不再单独写触发") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    rig.ws.comm.bCombined = true;
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}, {0, 0, 0}).nR == 0);   // 20261005 ZJH 合帧：块尾带当前轴位
    REQUIRE(rig.runCommand(25, {5}, {0, 0, 0}).nR == 0);
    const PlcReply r = rig.runCommand(30, {1}, {0, 0, 0});
    REQUIRE(r.bDone);
    const std::vector<BvMemoryIo::Op> w = writesOfA(r);
    REQUIRE(w.size() == 2);   // 20261005 ZJH 清 B+0、一帧结果
    CHECK(w[1].nAddr == kB + 50);
    const Pose o = rig.status().lastOutputs.posePlatformMotion;
    CHECK(dwordsA(w[1].vecWords) == std::vector<std::int32_t>{1, 30, 0, 0, 0, 0, 0, ints(o.dX), ints(o.dY), ints(o.dDeg)});
}

// ============================================================================
// 20261005 ZJH FALG（S-CMD-04、S-HSK-10）
// ============================================================================

TEST_CASE("S-CMD-04 03-AC-24 S-HSK-10 FALG：成功回 A + s⊙补偿（照它走就对准）、清对象；失败照写上一次的 A（PLC 以 R 为准）；超限回本次 A") {
    VirtualXydPlatform sim;
    sim.setupDefault(-0.7, 0.9, -1.5, 0.0);
    AlignEngineRig rig;
    REQUIRE(rig.prepareStore());
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.bTargetOffsetEnable = true;
        p.vTargetOffset = Vec2{0.2, 0.1};
    }));
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    PlcReply r = rig.runCommand(31, {1});   // 20261005 ZJH FALG
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 31);
    CHECK(r.nR == 0);
    const Axis3 a = rig.status().lastOutputs.axisAbsolute;   // 20261005 ZJH 不含补偿的 A
    // 20261005 ZJH AddLastTargetOffsetForAln：s=(+1,−1) → X +0.2、Y −0.1
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(a.dX + 0.2), ints(a.dY - 0.1), ints(a.dD)});
    sim.setAxes(movePos(r));   // 20261005 ZJH PLC 走到绝对位
    const Pose res = sim.trueResidual();
    CHECK(std::fabs(res.dX) < 0.002);
    CHECK(std::fabs(res.dY) < 0.002);
    CHECK(std::fabs(res.dDeg) < 0.002);
    REQUIRE(rig.status().vecObject.size() == 2);
    CHECK_FALSE(rig.status().vecObject[0].bValid);   // 20261006 ZJH 成功清逐位置 OK（旗不动，评审 F6）
    // 20261005 ZJH 对象已清：失败，B+64 仍写上一次的 A（不含补偿：BV 入口现取 GetAlignPlatformMovementResults——
    // 20261006 ZJH 当前对象轴位没变、残留平台偏差还是上一次的，现算出来就是上一次的 A）
    r = rig.runCommand(31, {1});
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectSearchErr);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(a.dX), ints(a.dY), ints(a.dD)});
}

TEST_CASE("S-CMD-04 S-OUT-05 FALG 超限：回本次算出的 A（不叠补偿）+ 失败，报 7002、不清对象") {
    VirtualXydPlatform sim;
    sim.setupDefault(-0.7, 0.9, -1.5, 0.0);
    AlignEngineRig rig;
    rig.ws.options.moveLimit.dMaxD = 1.0;
    rig.ws.options.moveLimit.dMinD = -1.0;
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const PlcReply r = rig.runCommand(31, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    const AlignEngineStatus s = rig.status();
    CHECK(s.eLastError == AlignErrCode::PlatformMoveOverFlow);
    const Axis3 a = s.lastOutputs.axisAbsolute;
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(a.dX), ints(a.dY), ints(a.dD)});
    CHECK(s.bObjectSucceed);
}

// ============================================================================
// 20261005 ZJH 拍完即对位（S-REG-07、X-23）
// ============================================================================

TEST_CASE("S-REG-07 03-AC-10 拍完即对位：FOBJ P4=5 回绝对位 A、P4=105 回相对偏差 O、FTGT P4=5 同样回 A；不清拍照状态；没拍目标时回失败 7000") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, 0.4, -0.8, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bAlignAfterSearch = true;
    worldA(rig, sim);
    // 20261005 ZJH 还没拍目标：拍完即对位失败（7000），轴位写 0（还没对过位）
    PlcReply r = rig.runCommand(25, {5, 0, 0, 5});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{0, 0, 0});
    CHECK_FALSE(rig.status().bObjectSucceed);   // 20261005 ZJH 返回值赋给「对象已拍好」
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH FTGT（P4=0：只回 R）
    r = rig.runCommand(25, {5, 0, 0, 5});       // 20261005 ZJH FOBJ + 绝对
    CHECK(r.nR == 0);
    Axis3 a = rig.status().lastOutputs.axisAbsolute;
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(a.dX), ints(a.dY), ints(a.dD)});
    CHECK(rig.status().bObjectSucceed);         // 20261005 ZJH 不清拍照状态
    r = rig.runCommand(25, {5, 0, 0, 105});     // 20261005 ZJH FOBJ + 相对
    CHECK(r.nR == 0);
    const Pose o = rig.status().lastOutputs.posePlatformMotion;
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(o.dX), ints(o.dY), ints(o.dDeg)});
    r = rig.runCommand(20, {5, 0, 0, 5});       // 20261005 ZJH FTGT + 绝对（目标拍完即对位）
    CHECK(r.nR == 0);
    a = rig.status().lastOutputs.axisAbsolute;
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(a.dX), ints(a.dY), ints(a.dD)});
    sim.setAxes(movePos(r));                    // 20261005 ZJH 照 A 走就对准
    const Pose res = sim.trueResidual();
    CHECK(std::fabs(res.dX) < 0.002);
    CHECK(std::fabs(res.dY) < 0.002);
}

TEST_CASE("X-23 QU-05 拍完即对位的补偿号：缺省照 BV 传 −1（拒收、沿用 FACO 留下的粘滞号 2）；开关打开用 P4 解出的号（v−1 = 4）") {
    for (bool bFix : {false, true}) {
        CAPTURE(bFix);
        VirtualXydPlatform sim;
        sim.setupDefault(0.5, 0.4, -0.8, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bAlignAfterSearch = true;
        rig.opts.bAlignAfterSearchUseOffsetIndex = bFix;
        REQUIRE(rig.prepareStore());
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.arrOffset[2] = OffsetEntry{0.5, 0.0, 0.0};   // 20261005 ZJH 第 3 组（号 2）有补偿，第 5 组（号 4）没有
        }));
        worldA(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        REQUIRE(rig.runCommand(30, {3}).nR == 0);   // 20261005 ZJH FACO 补偿号 2：粘滞号 = 2
        CHECK(rig.status().nOffsetIndex == 2);
        PlcReply r = rig.runCommand(25, {5, 0, 0, 5});   // 20261005 ZJH FOBJ 拍完即对位，v = 5
        REQUIRE(r.nR == 0);
        const int nIdx = rig.status().nOffsetIndex;
        CHECK(nIdx == (bFix ? 4 : 2));
        const std::vector<std::int32_t> vecAas = r.vecMovePos;
        // 20261005 ZJH 用同一个号做一次 FALG：结果应与拍完即对位一致（同一位姿、同一补偿）
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        r = rig.runCommand(31, {nIdx + 1});
        REQUIRE(r.nR == 0);
        CHECK(r.vecMovePos == vecAas);
    }
}

// ============================================================================
// 20261005 ZJH 补偿号的粘滞与写 0（S-CMD-07、S-CMD-08、S-OFS-05、D-011）
// ============================================================================

TEST_CASE("S-CMD-08 S-OFS-05 D-011 补偿号粘滞：FACO P1=3 → 号 2；P1=0（→ −1）缺省拒收仍是 2，AcceptAsZeroGroup 时变 −1；越界沿用；目标固定号写 0 沿用") {
    for (bool bAccept : {false, true}) {
        CAPTURE(bAccept);
        VirtualXydPlatform sim;
        sim.setupDefault(0.0, 0.0, 0.0, 0.0);
        AlignEngineRig rig;
        rig.opts.eOffsetIndexRule = bAccept ? MinusOneOffsetIndexRule::AcceptAsZeroGroup : MinusOneOffsetIndexRule::BvSizeTCompare;
        worldA(rig, sim);
        // 20261005 ZJH 不拍照：FACO 在设完补偿号之后才因目标未拍好失败，号照样设上
        CHECK(rig.runCommand(30, {3, 4, 6}).nR == -1);
        AlignEngineStatus s = rig.status();
        CHECK(s.nOffsetIndex == 2);
        CHECK(s.nBenchOffsetIndex == 3);
        CHECK(s.nTarFixOffsetIndex == 5);
        CHECK(rig.runCommand(30, {0, 0, 0}).nR == -1);   // 20261005 ZJH 全写 0 → −1
        s = rig.status();
        CHECK(s.nOffsetIndex == (bAccept ? -1 : 2));
        CHECK(s.nBenchOffsetIndex == (bAccept ? -1 : 3));
        CHECK(s.nTarFixOffsetIndex == 5);                 // 20261005 ZJH 目标固定号拒收负数，沿用
        CHECK(rig.runCommand(30, {99}).nR == -1);         // 20261005 ZJH 越界（≥ 25）：沿用
        CHECK(rig.status().nOffsetIndex == (bAccept ? -1 : 2));
    }
}

// ============================================================================
// 20261005 ZJH R-002：2v2 方式 7/8 的两个重构时点
// ============================================================================

TEST_CASE("R-002 S-SOL-01 2v2 方式 7（辅助点中心）：对象在像素→平台之后、补偿之前重构，目标在轴修正之后重构——偏差比方式 0 多出两侧重构的位移") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, -0.3, 0.6, 0.0);
    sim.bWithAux = true;
    sim.vObjAux0Px = Vec2{0.0, 20.0};    // 20261005 ZJH 对象公共边（aux0）比主点低 20 px → 重构后主点下移 20 px
    sim.vObjAux1Px = Vec2{0.0, 40.0};    // 20261005 ZJH 侧边点在主点正下方：侧边线竖直过主点
    sim.vTarAux0Px = Vec2{0.0, -30.0};   // 20261005 ZJH 目标公共边比主点高 30 px → 重构后主点上移 30 px
    sim.vTarAux1Px = Vec2{0.0, -60.0};
    AlignEngineRig rig;
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    // 20261006 ZJH 评审 F1：不重构的品种，请求不要辅助点
    for (const auto& c : rig.port.calls()) {
        for (const PosRequest& req : c.vecReq) CHECK(req.nAuxMask == 0);
    }
    PlcReply r = rig.runCommand(30, {1});   // 20261005 ZJH 方式 0：不重构
    REQUIRE(r.nR == 0);
    const Pose o0 = rig.status().lastOutputs.posePlatformMotion;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.solve.e2v2 = Align2v2Mode::AuxPosCenter; }));
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    // 20261006 ZJH 评审 F1：方式 7 的品种，每一拍都要求端口带回 aux0 与 aux1（端口不出就拒，不拿 (0,0) 去重构）
    REQUIRE_FALSE(rig.port.calls().isEmpty());
    for (const auto& c : rig.port.calls()) {
        for (const PosRequest& req : c.vecReq) CHECK(req.nAuxMask == (kAlignAuxMask0 | kAlignAuxMask1));   // 20261006 ZJH P2-2a 评审 m3：个数改掩码
    }
    r = rig.runCommand(30, {1});            // 20261005 ZJH 方式 7：两侧都重构
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    const Pose o7 = rig.status().lastOutputs.posePlatformMotion;
    // 20261005 ZJH 对象下移 ≈ 0.2 / 0.21 mm、目标上移 ≈ 0.3 / 0.315 mm（两台相机像素当量不同）：平台 Y 多走 ≈ 0.51 mm，X 几乎不变
    MESSAGE("dO = ", o7.dX - o0.dX, " ", o7.dY - o0.dY, " ", o7.dDeg - o0.dDeg);
    CHECK(std::fabs(o7.dX - o0.dX) < 0.05);
    CHECK(std::fabs(std::fabs(o7.dY - o0.dY) - 0.51) < 0.05);
}

// ============================================================================
// 20261005 ZJH FCCI（S-CAL-12）
// ============================================================================

TEST_CASE("S-CAL-12 FCCI：把槽 1 复制到槽 2 并落盘、回 [200, 0] + 触发；槽号越界回失败 5000、一个都不改") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.0, 0.0, 0.0, 0.0);
    AlignEngineRig rig;
    worldA(rig, sim);
    PlcReply r = rig.runCommand(200, {1, 2});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 200);
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);
    REQUIRE(pRec);
    REQUIRE(pRec->vecSlots.size() == 2);
    CHECK(pRec->vecSlots[1].info.h.arrH == pRec->vecSlots[0].info.h.arrH);
    CHECK(pRec->vecSlots[1].info.vBenchPlatform.dX == pRec->vecSlots[0].info.vBenchPlatform.dX);
    CHECK(pRec->vecSlots[1].info.vBenchImage.dY == pRec->vecSlots[0].info.vBenchImage.dY);
    r = rig.runCommand(200, {1, 9});
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

// ============================================================================
// 20261005 ZJH 对位错误码只进状态（S-PIX-10、S-HSK-11）
// ============================================================================

TEST_CASE("S-PIX-10 S-HSK-11 没有标定时 FACO：PLC 只收到 −1，状态里是 7101 与「Err:-2 」前缀") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.3, 0.3, 0.3, 0.0);
    AlignEngineRig rig;
    worldA(rig, sim, false);   // 20261005 ZJH 不写标定（全部槽无效）
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const PlcReply r = rig.runCommand(30, {1});
    CHECK(r.nR == -1);
    const AlignEngineStatus s = rig.status();
    CHECK(s.eLastError == AlignErrCode::AlignCalibInvalid);
    CHECK(s.strLastError.contains(QStringLiteral("Err:-2 ")));
    CHECK(s.bObjectSucceed);   // 20261005 ZJH 失败不清拍照状态
}

// ============================================================================
// 20261006 ZJH P1-4 评审修正：补偿号按品种、FALG 失败带的轴位、消耗拍照状态不动旗、分批拍照累积
// ============================================================================

TEST_CASE("S-CMD-08 C-04 评审 F2 补偿号按品种记（BV 存在每个品种的对位参数里）：A 设号 2 → FSPC 切 B → FACO P1=0（拒收）用的是 B 自己的号 0、"
          "不是 A 的 2 → 切回 A 仍是 2") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, 0.4, -0.8, 0.0);
    AlignEngineRig rig;
    REQUIRE(rig.prepareStore());
    // 20261006 ZJH A（0）与 B（1）都有真值标定、第 3 组（号 2）都有 0.5 mm 的补偿：用错组 O 就差 0.5
    for (int p = 0; p < 2; ++p) {
        seedCalibA(rig, sim, p);
        REQUIRE(rig.editProduct(p, [](AlignProduct& prod) { prod.arrOffset[2] = OffsetEntry{0.5, 0.0, 0.0}; }));
    }
    worldA(rig, sim, false);
    // 20261006 ZJH A：拍好、FACO 号 2
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    REQUIRE(rig.runCommand(30, {3}).nR == 0);
    CHECK(rig.status().nOffsetIndex == 2);
    // 20261006 ZJH 切 B：对位工具换成 B 的参数，号回到 B 自己的（从没设过 = 0）
    REQUIRE(rig.runCommand(5, {2}).nR == 0);
    CHECK(rig.status().nCurrentProduct == 1);
    CHECK(rig.status().nOffsetIndex == 0);
    CHECK(rig.status().nBenchOffsetIndex == 0);
    CHECK(rig.status().nTarFixOffsetIndex == 0);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const PlcReply rZeroP1 = rig.runCommand(30, {0});   // 20261006 ZJH P1=0 → −1，缺省规则拒收、沿用 B 的号 0
    REQUIRE(rZeroP1.nR == 0);
    CHECK(rig.status().nOffsetIndex == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const PlcReply rGroup0 = rig.runCommand(30, {1});   // 20261006 ZJH 明确用号 0
    REQUIRE(rGroup0.nR == 0);
    CHECK(rZeroP1.vecMovePos == rGroup0.vecMovePos);    // 20261006 ZJH 同一组补偿：偏差一样（原来沿用 A 的号 2，差 0.5 mm）
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const PlcReply rGroup2 = rig.runCommand(30, {3});   // 20261006 ZJH 号 2：确实不同（证明上面的「一样」有意义）
    REQUIRE(rGroup2.nR == 0);
    CHECK(rGroup2.vecMovePos != rGroup0.vecMovePos);
    // 20261006 ZJH 切回 A：A 自己记的号 2；B 刚设的号 2 不影响（各记各的）
    REQUIRE(rig.runCommand(5, {1}).nR == 0);
    CHECK(rig.status().nOffsetIndex == 2);
    REQUIRE(rig.runCommand(30, {1}).nR == -1);          // 20261006 ZJH A 设号 0（对象已被消耗，FACO 失败但号照设）
    REQUIRE(rig.runCommand(5, {2}).nR == 0);            // 20261006 ZJH 再切 B：B 记的是 2
    CHECK(rig.status().nOffsetIndex == 2);
}

TEST_CASE("S-CMD-04 03-AC-24 评审 F4 FALG 失败带现算的 A：从没对过位时 = 当前对象轴位 a0（BV 入口 GetAlignPlatformMovementResults），不是 (0,0,0)") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, 0.4, -0.8, 0.0);
    sim.setAxes(Axis3{100.0, 50.0, 0.0});   // 20261006 ZJH 平台当前在 (100, 50, 0)
    AlignEngineRig rig;
    worldA(rig, sim);                        // 20261006 ZJH 写 B+14、起引擎（重启后 = 从没对过位）
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH 只拍对象（读到 a0 = (100, 50, 0)）
    const PlcReply r = rig.runCommand(31, {1});  // 20261006 ZJH FALG：目标没拍，失败
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
    CHECK_FALSE(rig.status().bHasOutputs);
    // 20261006 ZJH B+64 = a0 + 残留偏差（0）= 平台当前位；原来写 (0,0,0)，PLC 不按 R 门控时会把平台开回原点
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(100.0), ints(50.0), ints(0.0)});
}

TEST_CASE("S-CMD-09 S-CMD-06 评审 F6 BenchTarget=0：FACO 成功只清逐位置 OK、「已拍好」旗不动——随后 FAAC（直接用旗）照 BV 过目标门、拍对象，"
          "在对位计算里报 7103，回 [33, −1]") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.8, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bBenchTarget = false;   // 20261006 ZJH 目标也被 FACO 消耗
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    REQUIRE(rig.runCommand(30, {1}).nR == 0);
    AlignEngineStatus s = rig.status();
    CHECK(s.bTargetSucceed);                // 20261006 ZJH 旗不动（BV 只调 ResetAllMarkImagePosState）
    REQUIRE(s.vecTarget.size() == 2);
    CHECK_FALSE(s.vecTarget[0].bValid);     // 20261006 ZJH 逐位置 OK 清了
    rig.port.clearRecords();
    sim.clearCounters();
    const PlcReply r = rig.runCommand(33, {1, 1});   // 20261006 ZJH FAAC：直接用「目标已拍好」旗（照抄）
    REQUIRE(r.bDone);
    CHECK(r.nCode == 33);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::AlignTargetImageNotOk);   // 20261006 ZJH −4（7103），不是门口的 7000
    CHECK(sim.rounds() == 1);                        // 20261006 ZJH 过了目标门、拍了对象（BV 第 1 轮按 S-SNP-10 落盘）
    CHECK(sim.mmvaCount() == 0);                     // 20261006 ZJH 没动平台
}

TEST_CASE("S-RT-07 多条拍照指令分批拍、结果在槽里累积：FOBJ P1=1（位置 0）→ FOBJ P1=2（位置 1）→ FACO 成功，偏差与一次拍全部位置相同") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, 0.4, -0.8, 0.0);
    AlignEngineRig rig;
    worldA(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);     // 20261006 ZJH FTGT 全部位置
    REQUIRE(rig.runCommand(25, {5}).nR == 0);     // 20261006 ZJH FOBJ 全部位置（参考）
    const PlcReply rRef = rig.runCommand(30, {1});  // 20261006 ZJH 参考偏差（对象随之被消耗）
    REQUIRE(rRef.nR == 0);
    REQUIRE(rig.runCommand(25, {1}).nR == 0);     // 20261006 ZJH 只拍位置 0
    AlignEngineStatus s = rig.status();
    REQUIRE(s.vecObject.size() == 2);
    CHECK(s.vecObject[0].bValid);
    CHECK_FALSE(s.vecObject[1].bValid);           // 20261006 ZJH 位置 1 还是上次 FACO 清掉的
    CHECK(rig.runCommand(30, {1}).nR == -1);      // 20261006 ZJH 只有一半：FACO 按逐位置 OK 重算旗，对象未全 OK（7001）
    CHECK(rig.status().eLastError == AlignErrCode::ObjectSearchErr);
    REQUIRE(rig.runCommand(25, {2}).nR == 0);     // 20261006 ZJH 再拍位置 1：位置 0 的结果留在槽里
    s = rig.status();
    CHECK(s.vecObject[0].bValid);
    CHECK(s.vecObject[1].bValid);
    const PlcReply r = rig.runCommand(30, {1});
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(r.vecMovePos == rRef.vecMovePos);       // 20261006 ZJH 与一次拍全部位置逐值相同
}
