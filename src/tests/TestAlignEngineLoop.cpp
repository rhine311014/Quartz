// 20261005 ZJH BetterVision 对位复刻 P1-4（C 阶段 L3）：对位引擎闭环用例——虚拟 XYD 平台 + 假位置端口 + 脚本 PLC。
// 夹具：AlignEngineRig（双字分体、B=100、指数 3/3/3、N=2 不分离）+ VirtualXydPlatform（真值旋转中心 (3,−4)、两台固定相机、
// 轴符号 s=(+1,−1,−1)，按平台真位姿与真值标定出 Mark 像点，可加 σ 像素噪声；脚本 PLC 收到 MMVA 后走平台、写 B+14、回到位）。
// 覆盖：FCLB 12 步走位与 H / 旋转中心回归、FTGT→FOBJ→FACO 迭代收敛、FAAL 自驱闭环（S-ITR-02 次数）、一次对位、目标补偿发 / 不发、
// AskStagePosEachMove、超限 7002 不发 MMVA、Mark 丢失、MMVA 超时 / 判失败、急停、FSPC 切换与 SearchData 恢复、复位后陈旧目标、FAAC / FXYA。
// 用例名以规格编号开头；期望值抄 02 §2.3、§2.9，03 §2.4 / §2.15–§2.20 / §6，10 章 S-CAL / S-ITR / S-MV / S-CMD。
#include <doctest/doctest.h>
#include "AlignCalib.h"
#include "AlignEngineSimSupport.h"
#include <QElapsedTimer>
#include <QThread>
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

// 20261005 ZJH 双字 → mm（指数 3）
double mm(std::int32_t n) {
    return n / 1000.0;
}

// 20261005 ZJH 起引擎（失败把原因打出来）
void startRig(AlignEngineRig& rig) {
    QString strErr;
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261005 ZJH 把真值标定（基准轴位 q）写进品种 nProduct：结果精确，不经 FCLB
void seedTrueCalib(AlignEngineRig& rig, VirtualXydPlatform& sim, int nProduct = 0, const Axis3& q = Axis3()) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
    for (int k = 0; k < rig.ws.nPositionNum; ++k) rec.vecSlots[k].info = sim.trueCalib(k, q);
    QString e;
    INFO(e.toStdString());
    REQUIRE(rig.store->saveCalib(nProduct, rec, &e));
}

// 20261005 ZJH 改品种 0 的标定参数（每个位置同一组）：步长、求精角、求精次数；搜索延时 0
void setCalibParams(AlignEngineRig& rig, const Pose& step, double dRefineDeg, int nRefineTimes) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = *rig.store->calib(0);
    for (AlignCalibPosition& p : rec.vecPositions) {
        p.param.poseStep = step;
        p.param.dRefineMoveDeg = dRefineDeg;
        p.param.nRefineTimes = nRefineTimes;
        p.param.nSearchDelayMs = 0;
    }
    QString e;
    REQUIRE(rig.store->saveCalib(0, rec, &e));
}

// 20261005 ZJH 搭世界：挂脚本 PLC、写当前轴位、起引擎（标定由调用方先写好）
void startWorld(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    rig.opts.nCalibMoveSettleMs = 0;    // 20261005 ZJH 用例不等 Sleep(100)
    rig.opts.nCalibRefineSettleMs = 0;  // 20261005 ZJH 用例不等 Sleep(500)
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startRig(rig);
}

// 20261005 ZJH 改品种 0 的精度与最多次数
void setPrecision(AlignEngineRig& rig, double dEps, int nMaxTimes) {
    REQUIRE(rig.editProduct(0, [&](AlignProduct& p) {
        p.precision.dX = dEps;
        p.precision.dY = dEps;
        p.precision.dD = dEps;
        p.precision.nMaxTimes = nMaxTimes;
    }));
}

// 20261005 ZJH 这条指令期间有没有往 B+52 写过 MMVA 码 3
bool wroteMmva(const PlcReply& r) {
    for (const BvMemoryIo::Op& op : r.vecOps) {
        if (op.bWrite && op.nAddr == kB + 52 && op.vecWords.size() >= 2 && op.vecWords[0] == 3 && op.vecWords[1] == 0) return true;
    }
    return false;
}

// 20261005 ZJH 两个轴位逐分量近似相等
bool axisNear(const Axis3& a, const Axis3& b, double dTol) {
    return std::fabs(a.dX - b.dX) <= dTol && std::fabs(a.dY - b.dY) <= dTol && std::fabs(a.dD - b.dD) <= dTol;
}

}  // namespace

// ============================================================================
// 20261005 ZJH FCLB：走位与回归（S-CAL-02…08、S-CMD-10）
// ============================================================================

TEST_CASE("S-CAL-02 S-CAL-03 FCLB（P1=1）：12 次 MMVA 依次是走位生成器的输出、每点到位后拍标定 Mark，RefineTime=0 时恰好 12 次") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.0, 0.0, 0.0, 0.0);
    AlignEngineRig rig;
    setCalibParams(rig, Pose{2.0, 2.0, 2.0}, 2.0, 0);
    const Axis3 base{1.0, -0.5, 0.3};   // 20261005 ZJH 基准轴位（读 B+14 得到）
    sim.setAxes(base);
    startWorld(rig, sim);
    const PlcReply r = rig.runCommand(10, {1, 1});   // 20261005 ZJH FCLB 对象、标定号 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 10);
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    CHECK(sim.snapCount() == 12);                  // 20261005 ZJH 每点拍一张
    const std::vector<Axis3> pay = sim.payloads();  // 20261005 ZJH 实际下发的载荷
    std::vector<Axis3> expect;                      // 20261005 ZJH 生成器输出
    CalibParam param;
    param.poseStep = Pose{2.0, 2.0, 2.0};
    REQUIRE(generateCalibMovePositions(base, param, rig.ws.platform, rig.ws.options.calibMove, &expect) == AlignStatus::Ok);
    REQUIRE(pay.size() == 12);
    REQUIRE(expect.size() == 12);
    for (std::size_t k = 0; k < 12; ++k) {
        INFO("k=", k);
        CHECK(axisNear(pay[k], expect[k], 0.0005));
    }
    // 20261005 ZJH S-CAL-03 用例的样子：第 1 步 X 加 2、Y 减 2（s_Y = −1），第 9 步 D 减 2（s_D = −1）
    CHECK(pay[1].dX == doctest::Approx(3.0).epsilon(1e-9));
    CHECK(pay[1].dY == doctest::Approx(-2.5).epsilon(1e-9));
    CHECK(pay[9].dD == doctest::Approx(-1.7).epsilon(1e-9));
    CHECK(axisNear(pay[11], base, 1e-9));           // 20261005 ZJH 最后回零
    CHECK(rig.status().nMmvaCount == 12);
}

TEST_CASE("P1-7 S-CAL-02 FCLB 的标定拍照请求带当前品种号；走位后标定节点报未训练（这个品种的标定模板训不成）→ 报标定模板无效 2015、回失败") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.0, 0.0, 0.0, 0.0);
    AlignEngineRig rig;
    setCalibParams(rig, Pose{2.0, 2.0, 2.0}, 2.0, 0);
    sim.setAxes(Axis3{1.0, -0.5, 0.3});
    startWorld(rig, sim);
    // 20261006 ZJH ① 品种 1 正常标定：12 次拍照的请求都带 nProduct = 0（当前品种下标）
    const PlcReply r = rig.runCommand(10, {1, 1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    const QVector<quartz::test::FakePositionPort::Call> vecCalls = rig.port.calls();
    REQUIRE(vecCalls.size() == 12);
    for (const quartz::test::FakePositionPort::Call& c : vecCalls) {
        for (const PosRequest& q : c.vecReq) CHECK(q.nProduct == 0);
    }
    // 20261006 ZJH ② 标定节点报未训练（−12）：第一次走位后拍照即失败 → 2015（不是「搜索失败」），回失败
    rig.port.setComputeFn([&sim](const PosRequest& q) {
        PosResult x = sim.compute(q);   // 20261006 ZJH 照常推进虚拟平台的计数
        x.bOk = false;                  // 20261006 ZJH 节点报未训练
        x.nToolErr = -12;
        x.strErr = QStringLiteral("Err:-12");
        return x;
    });
    const PlcReply r2 = rig.runCommand(10, {1, 1});
    REQUIRE(r2.bDone);
    CHECK(r2.nR != 0);
    CHECK(rig.status().eLastError == AlignErrCode::CalibSearchToolInvalid);
    CHECK(rig.status().vecLastErrorPositions == QVector<int>{0});
}

TEST_CASE("S-CAL-06 S-CAL-07 S-CAL-08 FCLB 回归：σ=0.05 px、求精 3 次，H 与真值逐元素吻合、旋转中心 B 与真值 ≤0.05 mm，12+9 次 MMVA，评价落盘") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.2, -0.8, 1.5, 0.05);
    AlignEngineRig rig;
    setCalibParams(rig, Pose{2.0, 2.0, 2.0}, 2.0, 3);
    startWorld(rig, sim);
    const Axis3 base = sim.axes();   // 20261005 ZJH 基准 = 当前轴位 (0,0,0)
    // 20261005 ZJH 两个位置逐个标
    for (int k = 0; k < 2; ++k) {
        sim.clearCounters();
        const PlcReply r = rig.runCommand(10, {1, k + 1});
        REQUIRE(r.bDone);
        INFO("k=", k, " ", rig.status().strLastError.toStdString());
        CHECK(r.nR == 0);
        CHECK(sim.mmvaCount() == 12 + 9);   // 20261005 ZJH 九宫格 + 正反旋转 + 回零 12 次，求精 3 × 3 次
        CHECK(sim.snapCount() == 12 + 9);
    }
    const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);
    REQUIRE(pRec);
    REQUIRE(pRec->vecSlots.size() >= 2);
    for (int k = 0; k < 2; ++k) {
        const CalibInfo& got = pRec->vecSlots[k].info;
        const CalibInfo want = sim.trueCalib(k, base);
        INFO("k=", k);
        CHECK(got.bValid);
        CHECK(pRec->vecSlots[k].bHasEvaluation);   // 20261005 ZJH 评价自动给出并落盘（QZ-28）
        // 20261005 ZJH 线性部分 h0 h1 h3 h4：σ=0.05 px、200 px 步长下误差 ~1e-6 mm/px
        for (int e : {0, 1, 3, 4}) {
            INFO("h", e);
            CHECK(std::fabs(got.h.arrH[static_cast<std::size_t>(e)] - want.h.arrH[static_cast<std::size_t>(e)]) <= 5e-5);
        }
        CHECK(std::fabs(got.h.arrH[2]) <= 2e-3);   // 20261005 ZJH 平移项吸收 m0 的噪声（≈ H·σ）
        CHECK(std::fabs(got.h.arrH[5]) <= 2e-3);
        CHECK(std::fabs(got.h.arrH[6]) <= 1e-5);   // 20261005 ZJH 射影项近 0
        CHECK(std::fabs(got.h.arrH[7]) <= 1e-5);
        CHECK(std::fabs(got.vBenchPlatform.dX - want.vBenchPlatform.dX) <= 0.05);   // 20261005 ZJH 旋转中心
        CHECK(std::fabs(got.vBenchPlatform.dY - want.vBenchPlatform.dY) <= 0.05);
        CHECK(std::fabs(got.vBenchImage.dX - want.vBenchImage.dX) <= 0.5);          // 20261005 ZJH m = m0
        CHECK(std::fabs(got.vBenchImage.dY - want.vBenchImage.dY) <= 0.5);
        CHECK(axisNear(got.axisBench, base, 1e-9));                                  // 20261005 ZJH Q
        CHECK(got.arrObjectImg[11].dX != 0.0);                                       // 20261005 ZJH 12 像点存档
    }
    CHECK(axisNear(sim.axes(), base, 1e-9));   // 20261005 ZJH 走完回到基准
}

TEST_CASE("S-CMD-10 S-CAL-02 FCLB 之后不重拍目标直接 FACO 报「请先保证目标搜索成功」；重拍目标后 FACO 成功") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.5, 0.3, 0.5, 0.0);
    AlignEngineRig rig;
    setCalibParams(rig, Pose{2.0, 2.0, 2.0}, 2.0, 1);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);      // 20261005 ZJH FTGT 全部位置（标定前拍的目标）
    CHECK(rig.status().bTargetSucceed);
    REQUIRE(rig.runCommand(10, {1, 1}).nR == 0);   // 20261005 ZJH FCLB 位置 1
    REQUIRE(rig.runCommand(10, {1, 2}).nR == 0);   // 20261005 ZJH FCLB 位置 2
    AlignEngineStatus s = rig.status();
    CHECK_FALSE(s.bTargetSucceed);                 // 20261005 ZJH 标定作废目标
    REQUIRE(s.vecTarget.size() == 2);
    CHECK_FALSE(s.vecTarget[0].bValid);
    CHECK_FALSE(s.vecTarget[1].bValid);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);      // 20261005 ZJH FOBJ
    PlcReply r = rig.runCommand(30, {1});          // 20261005 ZJH FACO：目标已作废
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);      // 20261005 ZJH 重拍目标
    REQUIRE(rig.runCommand(25, {5}).nR == 0);      // 20261005 ZJH FOBJ
    r = rig.runCommand(30, {1});                   // 20261005 ZJH FACO 成功
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
}

// ============================================================================
// 20261005 ZJH FTGT → FOBJ → FACO（PLC 自己走）收敛
// ============================================================================

TEST_CASE("S-CMD-01 L3 FTGT→FOBJ→FACO 迭代收敛：初始 (+1.8, −2.0) mm / +3°、σ=0.05 px，FCLB 标定后 3 次内真值残差 <0.002 mm / 0.002°") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.8, -2.0, 3.0, 0.05);
    AlignEngineRig rig;
    setCalibParams(rig, Pose{2.0, 2.0, 2.0}, 2.0, 3);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(10, {1, 1}).nR == 0);   // 20261005 ZJH 先标定两个位置（带噪声）
    REQUIRE(rig.runCommand(10, {1, 2}).nR == 0);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);      // 20261005 ZJH FTGT（BenchTarget=1：目标一直复用）
    const Pose res0 = sim.trueResidual();          // 20261005 ZJH 初始真值偏差
    CHECK(std::fabs(res0.dDeg) > 2.5);
    bool bConverged = false;   // 20261005 ZJH 达标
    int nIter = 0;             // 20261005 ZJH 用了几次
    for (nIter = 1; nIter <= 3 && !bConverged; ++nIter) {
        REQUIRE(rig.runCommand(25, {5}).nR == 0);  // 20261005 ZJH FOBJ（FACO 用掉对象，每次重拍）
        const PlcReply r = rig.runCommand(30, {1});
        REQUIRE(r.bDone);
        INFO("iter ", nIter, " ", rig.status().strLastError.toStdString());
        REQUIRE(r.nR == 0);
        REQUIRE(r.vecMovePos.size() == 3);
        sim.moveRelative(rig.io, Axis3{mm(r.vecMovePos[0]), mm(r.vecMovePos[1]), mm(r.vecMovePos[2])});   // 20261005 ZJH PLC 按 O 走
        const Pose res = sim.trueResidual();
        MESSAGE("iter ", nIter, " residual ", res.dX, " ", res.dY, " ", res.dDeg);
        bConverged = std::fabs(res.dX) < 0.002 && std::fabs(res.dY) < 0.002 && std::fabs(res.dDeg) < 0.002;
    }
    CHECK(bConverged);
    CHECK(nIter - 1 <= 3);
}

// ============================================================================
// 20261005 ZJH FAAL 自驱闭环（S-ITR-01…06、S-MV-01…07）
// ============================================================================

TEST_CASE("S-ITR-01 S-CMD-05 L3 FAAL 自驱闭环收敛：真值标定、σ=0.05 px、精度 0.002、M=5，回成功且真值残差 <0.002 mm / 0.002°") {
    VirtualXydPlatform sim;
    sim.setupDefault(-1.5, 2.0, -3.0, 0.05);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.002, 5);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH FTGT
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1}, {}, 10000);   // 20261005 ZJH FAAL 补偿号 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 32);
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    const Pose res = sim.trueResidual();
    MESSAGE("FAAL residual ", res.dX, " ", res.dY, " ", res.dDeg, " snaps ", sim.rounds(), " moves ", sim.mmvaCount());
    CHECK(std::fabs(res.dX) < 0.002);
    CHECK(std::fabs(res.dY) < 0.002);
    CHECK(std::fabs(res.dDeg) < 0.002);
    CHECK(sim.mmvaCount() == sim.rounds() - 1);   // 20261005 ZJH 达标那一轮不动
    CHECK(sim.mmvaCount() >= 1);                     // 20261005 ZJH 首轮必动
}

TEST_CASE("S-ITR-02 03-AC-27 FAAL M=3、第 3 次拍照才达标（平台只走到 60%）：拍 3、动 2、回成功、次数记 2") {
    VirtualXydPlatform sim;
    sim.setupDefault(2.0, 1.5, 2.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.5, 3);
    startWorld(rig, sim);
    sim.setGain(0.6);   // 20261005 ZJH 每次只走 60%：偏差 → 40% → 16%
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(sim.rounds() == 3);
    CHECK(sim.mmvaCount() == 2);
    CHECK(rig.status().nLastReportTimes == 2);
}

TEST_CASE("S-ITR-02 03-AC-28 FAAL 到 M 次仍不达标（平台只走 20%）：拍 M+1、动 M、回失败并报 8016") {
    VirtualXydPlatform sim;
    sim.setupDefault(2.0, 1.5, 2.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.05, 2);
    startWorld(rig, sim);
    sim.setGain(0.2);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(sim.rounds() == 3);
    CHECK(sim.mmvaCount() == 2);
    CHECK(rig.status().eLastError == AlignErrCode::MulAlignNumOver);
}

TEST_CASE("S-ITR-02 首轮即使已在精度内也先动一次：已对齐时拍 2、动 1、次数记 1") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.0, 0.0, 0.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.01, 3);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(sim.rounds() == 2);
    CHECK(sim.mmvaCount() == 1);
    CHECK(rig.status().nLastReportTimes == 1);
}

TEST_CASE("S-ITR-02 03-AC-29 X-49 FAAL M=0：拍 1、动 1、不判精度直接回成功") {
    VirtualXydPlatform sim;
    sim.setupDefault(2.0, 1.5, 2.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.0001, 0);
    startWorld(rig, sim);
    sim.setGain(0.6);   // 20261005 ZJH 走不到位也回成功：没验精度（X-49 照抄）
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(sim.rounds() == 1);
    CHECK(sim.mmvaCount() == 1);
}

TEST_CASE("S-ITR-04 03-AC-32 一次对位模式：算 → 超限 → 动一次 → 回成功，不再拍、不判精度") {
    VirtualXydPlatform sim;
    sim.setupDefault(2.0, 1.5, 2.0, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bAlignOneTime = true;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.0001, 3);
    startWorld(rig, sim);
    sim.setGain(0.6);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(sim.rounds() == 1);
    CHECK(sim.mmvaCount() == 1);
}

TEST_CASE("S-ITR-05 03-AC-31 目标补偿「不发 PLC」：达标后再走一步（残差 + 补偿），最终真值落在目标上") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, -1.0, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.01, 3);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.bTargetOffsetEnable = true;
        p.bTargetOffsetToPlc = false;
        p.vTargetOffset = Vec2{0.3, -0.2};
    }));
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(sim.rounds() == 2);
    CHECK(sim.mmvaCount() == 2);   // 20261005 ZJH 第 0 轮动一次 + 达标后补偿那一次
    const std::vector<Axis3> pay = sim.payloads();
    REQUIRE(pay.size() == 2);
    // 20261005 ZJH 末步 = 残差（≈0）+ 补偿按轴向：s=(+1,−1) → (+0.3, +0.2)
    CHECK(pay[1].dX - pay[0].dX == doctest::Approx(0.3).epsilon(0.02));
    CHECK(pay[1].dY - pay[0].dY == doctest::Approx(0.2).epsilon(0.02));
    const Pose res = sim.trueResidual();   // 20261005 ZJH 对准「目标 − 补偿」再加回补偿：最终落在目标上
    CHECK(std::fabs(res.dX) < 0.005);
    CHECK(std::fabs(res.dY) < 0.005);
    CHECK(r.vecBackup == std::vector<std::int32_t>{0, 0, 0});   // 20261005 ZJH 不写 B+72
}

TEST_CASE("S-ITR-05 03-AC-31 目标补偿「发 PLC」：不额外走，补偿后的绝对位写 B+72") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, -1.0, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.01, 3);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.bTargetOffsetEnable = true;
        p.bTargetOffsetToPlc = true;
        p.vTargetOffset = Vec2{0.3, -0.2};
    }));
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(sim.rounds() == 2);
    CHECK(sim.mmvaCount() == 1);   // 20261005 ZJH 不额外走
    const Axis3 a = rig.status().lastOutputs.axisAbsolute;   // 20261005 ZJH 最后一轮算出的 A
    REQUIRE(r.vecBackup.size() == 3);
    CHECK(r.vecBackup[0] == static_cast<std::int32_t>(std::lround((a.dX + 0.3) * 1000)));   // 20261005 ZJH A + s⊙补偿
    CHECK(r.vecBackup[1] == static_cast<std::int32_t>(std::lround((a.dY + 0.2) * 1000)));
    CHECK(r.vecBackup[2] == static_cast<std::int32_t>(std::lround(a.dD * 1000)));
    const Pose res = sim.trueResidual();   // 20261005 ZJH 平台停在「目标 − 补偿」处，补偿留给 PLC
    CHECK(res.dX == doctest::Approx(0.3).epsilon(0.02));
    CHECK(res.dY == doctest::Approx(-0.2).epsilon(0.02));
}

TEST_CASE("S-ITR-06 03-AC-33 AskStagePosEachMove：=1 每轮拍对象都读 B+14；=0 第 2 轮起不读、用上一轮下发的绝对位") {
    for (bool bAsk : {true, false}) {
        CAPTURE(bAsk);
        VirtualXydPlatform sim;
        sim.setupDefault(2.0, 1.5, 2.0, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bAskStagePosEachMove = bAsk;
        seedTrueCalib(rig, sim);
        setPrecision(rig, 0.01, 3);
        startWorld(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        sim.clearCounters();
        const PlcReply r = rig.runCommand(32, {1});
        REQUIRE(r.bDone);
        CHECK(r.nR == 0);
        CHECK(sim.rounds() == 2);                     // 20261005 ZJH 第 0 轮动、第 1 轮达标
        CHECK(r.readsAt(kB + 14) == (bAsk ? 2 : 1));     // 20261005 ZJH 第 2 轮起是否读 B+14
    }
}

TEST_CASE("S-MV-07 MMVA 到位后视觉记下的当前平台位 = 下发的绝对位") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, 0.5, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.01, 3);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    CHECK_FALSE(rig.status().bHasCurrentPlatform);
    sim.clearCounters();
    REQUIRE(rig.runCommand(32, {1}).nR == 0);
    const std::vector<Axis3> pay = sim.payloads();
    REQUIRE(!pay.empty());
    const AlignEngineStatus s = rig.status();
    CHECK(s.bHasCurrentPlatform);
    CHECK(axisNear(s.axisCurrentPlatform, pay.back(), 0.0006));
    CHECK(s.nMmvaCount == static_cast<quint64>(pay.size()));
}

TEST_CASE("S-MV-05 S-OUT-05 R-005 超限：平台偏差超出防撞限位报 7002、不发 MMVA、回失败") {
    VirtualXydPlatform sim;
    sim.setupDefault(2.0, 1.5, 2.0, 0.0);
    AlignEngineRig rig;
    rig.ws.options.moveLimit.dMaxX = 1.0;
    rig.ws.options.moveLimit.dMinX = -1.0;
    seedTrueCalib(rig, sim);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(sim.mmvaCount() == 0);
    CHECK_FALSE(wroteMmva(r));
    CHECK(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
}

TEST_CASE("S-SNP-06 L3 Mark 丢失：FAAL 拍对象找不到 → 回失败 2032、不动平台") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, 1.0, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.setLost(1, true);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(sim.mmvaCount() == 0);
    const AlignEngineStatus s = rig.status();
    CHECK(s.eLastError == AlignErrCode::SearchToolSearchFailed);
    REQUIRE(s.vecLastErrorPositions.size() == 1);
    CHECK(s.vecLastErrorPositions[0] == 1);
    CHECK_FALSE(s.bObjectSucceed);
}

TEST_CASE("S-MV-03 X-60 MMVA 超时：PLC 不回到位 → 等满上限回失败 4004") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, 1.0, 1.0, 0.0);
    AlignEngineRig rig;
    rig.opts.nMmvaTimeoutMs = 300;
    seedTrueCalib(rig, sim);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.setAnswer(false);
    QElapsedTimer t;
    t.start();
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(t.elapsed() >= 300);
    CHECK(r.nR == -1);
    CHECK(sim.mmvaCount() == 1);
    CHECK(rig.status().eLastError == AlignErrCode::CommRecvDataTimeOut);
}

TEST_CASE("S-MV-02 K-23 PLC 回走位失败码 [1, 3, −1]：MMVA 判失败、回失败 4006") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, 1.0, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.setReplyCode(-1);
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(sim.mmvaCount() == 1);
    CHECK(rig.status().eLastError == AlignErrCode::CommProRegAnalysizeReadDataErr);
}

TEST_CASE("S-MV-06 S-RT-02 急停：FAAL 等到位时停止运行 → 3 s 内停下、不回复") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, 1.0, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.setAnswer(false);   // 20261005 ZJH PLC 不回到位：引擎一直等（上限 30 s）
    rig.io.with([&](BvMemoryIo& m) {
        m.pokeDwords(kB + 50, {0, 0, 0, 0, 0});
        m.clearOps();
        m.pokeDwords(kB, {1, 32, 1, 0, 0, 0, 0});   // 20261005 ZJH PLC 发 FAAL
        return 0;
    });
    REQUIRE(AlignEngineRig::waitUntil([&] { return sim.mmvaCount() == 1; }, 5000));   // 20261005 ZJH 已下发、在等到位
    QThread::msleep(100);
    QElapsedTimer t;
    t.start();
    rig.engine->stop();
    CHECK(t.elapsed() < 3000);
    CHECK_FALSE(rig.engine->isRunning());
    // 20261005 ZJH 不回复：B+52 还是 MMVA 码 3（没被 [32, R] 覆盖），B+50 还是 MMVA 的那次 1
    const std::vector<std::int32_t> res = rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 52, 2); });
    CHECK(res[0] == 3);
    CHECK(rig.status().eLastError == AlignErrCode::EngineStopped);
}

// ============================================================================
// 20261005 ZJH 切品种、复位、陈旧目标（C-04、S-CMD-11、S-CMD-13、S-CMD-09）
// ============================================================================

TEST_CASE("C-04 S-CMD-11 FSPC 切换与 SearchData 恢复：A 拍好目标 → 切 B → 切回 A → 只拍对象即可 FACO；A 的对象被 FACO 清过则直接 FACO 失败") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.8, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim, 0);   // 20261005 ZJH 只有品种 A（0）有标定
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH A：FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH A：FOBJ
    REQUIRE(rig.runCommand(30, {1}).nR == 0);   // 20261005 ZJH A：FACO 成功（对象被清并落盘）
    REQUIRE(rig.runCommand(5, {2}).nR == 0);    // 20261005 ZJH FSPC → B
    AlignEngineStatus s = rig.status();
    CHECK(s.nCurrentProduct == 1);
    CHECK_FALSE(s.bTargetSucceed);              // 20261005 ZJH B 没拍过
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH B：FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH B：FOBJ
    PlcReply r = rig.runCommand(30, {1});       // 20261005 ZJH B 没标定：FACO 失败（标定信息无效 7101）
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::AlignCalibInvalid);
    CHECK(rig.status().strLastError.contains(QStringLiteral("Err:-2")));
    REQUIRE(rig.runCommand(5, {1}).nR == 0);    // 20261005 ZJH FSPC → A
    s = rig.status();
    CHECK(s.bTargetSucceed);                    // 20261005 ZJH A 的目标从 SearchData 恢复（BenchTarget=1）
    CHECK_FALSE(s.bObjectSucceed);              // 20261005 ZJH A 的对象上次 FACO 后已清
    r = rig.runCommand(30, {1});                // 20261005 ZJH 不拍对象直接 FACO：失败
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectSearchErr);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH 只拍对象
    r = rig.runCommand(30, {1});
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
}

TEST_CASE("S-CMD-13 S-CMD-09 复位后陈旧目标：FRST 不清缓存（FTGT → FRST → FOBJ → FACO 成功）；BenchTarget=0 时 FACO 用掉目标、再对位必须重拍目标") {
    {
        VirtualXydPlatform sim;
        sim.setupDefault(0.6, -0.4, 0.8, 0.0);
        AlignEngineRig rig;
        seedTrueCalib(rig, sim);
        startWorld(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(1).bTriggered);      // 20261005 ZJH FRST
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        CHECK(rig.runCommand(30, {1}).nR == 0);
    }
    {
        VirtualXydPlatform sim;
        sim.setupDefault(0.6, -0.4, 0.8, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bBenchTarget = false;
        seedTrueCalib(rig, sim);
        startWorld(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        REQUIRE(rig.runCommand(30, {1}).nR == 0);   // 20261005 ZJH 用掉目标与对象
        REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH 只重拍对象
        const PlcReply r = rig.runCommand(30, {1});
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
        // 20261005 ZJH 盘上也作废了：换一个引擎实例（重启）仍没有目标
        rig.engine->stop();
        rig.engine.reset();
        startRig(rig);
        CHECK_FALSE(rig.status().bTargetSucceed);
    }
}

// ============================================================================
// 20261005 ZJH FAAC / FXYA（S-CMD-06）
// ============================================================================

TEST_CASE("S-CMD-06 03-AC-34 FAAC 用 FOBC 拍对象、起始候补 = P2−1（产品候补开：每位置 [S,4]），闭环收敛回 [33, 0]") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, -0.5, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.01, 3);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.object.bCandidateEnable = true;
        p.object.arrCandidateValid = {true, true, true, true, true};
    }));
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    rig.port.clearRecords();
    sim.clearCounters();
    const PlcReply r = rig.runCommand(33, {1, 3});   // 20261005 ZJH FAAC 补偿号 1、起始候补 3（下标 2）
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 33);
    CHECK(r.nR == 0);
    const auto calls = rig.port.calls();
    REQUIRE(!calls.isEmpty());
    for (const auto& c : calls) {
        for (const PosRequest& req : c.vecReq) {
            CHECK(req.strMarkNode == QStringLiteral("O"));
            CHECK(req.nCandStart == 2);
            CHECK(req.nCandEnd == 4);
        }
    }
    const Pose res = sim.trueResidual();
    CHECK(std::fabs(res.dX) < 0.01);
    CHECK(std::fabs(res.dY) < 0.01);
}

TEST_CASE("S-CMD-06 FXYA 对象走候补、目标补偿没有「发 PLC」：即使产品选了发 PLC 也叠进运动量、不写 B+72，回 [37, 0]") {
    VirtualXydPlatform sim;
    sim.setupDefault(1.0, -1.0, 1.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.01, 3);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.bTargetOffsetEnable = true;
        p.bTargetOffsetToPlc = true;
        p.vTargetOffset = Vec2{0.3, -0.2};
    }));
    startWorld(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    sim.clearCounters();
    const PlcReply r = rig.runCommand(37, {1, 1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 37);
    CHECK(r.nR == 0);
    CHECK(sim.mmvaCount() == 2);   // 20261005 ZJH 达标后补偿那一步照走
    CHECK(r.vecBackup == std::vector<std::int32_t>{0, 0, 0});
    const Pose res = sim.trueResidual();
    CHECK(std::fabs(res.dX) < 0.005);
    CHECK(std::fabs(res.dY) < 0.005);
}

// ============================================================================
// 20261006 ZJH P1-4 评审修正（F7）：闭环里的延时 1 / 2、对象落盘规则、顶层指令结束复位
// ============================================================================

TEST_CASE("S-SNP-03 S-SNP-10 L3 FAAL 闭环：第 1 轮拍对象前等延时 1、第 2 轮起等延时 2；对象只在第 1 轮落盘（Temp 轴位槽同），之后各轮只改内存") {
    VirtualXydPlatform sim;
    sim.setupDefault(2.0, 1.5, 2.0, 0.0);
    AlignEngineRig rig;
    seedTrueCalib(rig, sim);
    setPrecision(rig, 0.5, 3);
    // 20261006 ZJH 延时 1 = 30 ms、延时 2 = 500 ms（启用）：两者差得足够远，满载 CPU 下也分得开（只用下界判延时 2、上界留 470 ms 余量判延时 1）
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.nObjectSearchDelayMs = 30;
        p.nObjectSearchDelay2Ms = 500;
        p.bObjectSearchDelay2Enable = true;
    }));
    startWorld(rig, sim);
    sim.setGain(0.6);   // 20261006 ZJH 每次只走 60%：拍 3 轮（同 03-AC-27）
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    rig.port.clearRecords();
    sim.clearCounters();
    const qint64 nSendUs = quartz::foundation::nowUs();   // 20261006 ZJH PLC 发 FAAL 的时刻
    const PlcReply r = rig.runCommand(32, {1}, {}, 10000);
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    const auto calls = rig.port.calls();   // 20261006 ZJH 每轮拍对象一次（两个位置一次上膛）
    REQUIRE(calls.size() == 3);
    const qint64 nFirstMs = (calls[0].nTsUs - nSendUs) / 1000;      // 20261006 ZJH 发令 → 第 1 轮采图
    const qint64 nGap12Ms = (calls[1].nTsUs - calls[0].nTsUs) / 1000;   // 20261006 ZJH 第 1 → 2 轮
    const qint64 nGap23Ms = (calls[2].nTsUs - calls[1].nTsUs) / 1000;   // 20261006 ZJH 第 2 → 3 轮
    MESSAGE("first ", nFirstMs, " ms, gap12 ", nGap12Ms, " ms, gap23 ", nGap23Ms, " ms");
    CHECK(nFirstMs >= 25);    // 20261006 ZJH 第 1 轮等了延时 1
    CHECK(nFirstMs < 500);    // 20261006 ZJH 第 1 轮没等延时 2
    CHECK(nGap12Ms >= 495);   // 20261006 ZJH 第 2 轮等了延时 2
    CHECK(nGap23Ms >= 495);   // 20261006 ZJH 第 3 轮同样
    // 20261006 ZJH 落盘：盘上对象 = 第 1 轮的结果与轴位（平台还在 0 时），内存 = 最后一轮的结果
    const Vec2 vRound1 = sim.worldToPixel(0, sim.objectWorld(0, Axis3()));   // 20261006 ZJH 第 1 轮位置 0 的对象像点（无噪声）
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecObject.size() == 2);
    CHECK(pSd->vecObject[0].coord.vPos.dX == doctest::Approx(vRound1.dX).epsilon(1e-9));
    CHECK(pSd->vecObject[0].coord.vPos.dY == doctest::Approx(vRound1.dY).epsilon(1e-9));
    CHECK(pSd->vecObject[0].axisPlatform.dX == doctest::Approx(0.0));   // 20261006 ZJH Temp 轴位槽也是第 1 轮的
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecObject.size() == 2);
    CHECK(std::fabs(s.vecObject[0].dX - vRound1.dX) > 1.0);   // 20261006 ZJH 内存里是最后一轮（平台走过了）
    CHECK(s.vecObject[0].axis.dX == doctest::Approx(0.0));    // 20261006 ZJH Temp 轴位槽只在第 1 轮写
}

TEST_CASE("X-35 QZ-33 D-035 顶层指令结束复位「自动对位中」与轮次：FAAL（AskStagePosEachMove=0）之后独立的 FOBJ 照样读 B+14、照常落盘；"
          "FAAL → FCNT → FOBJ 同样") {
    for (bool bWithFcnt : {false, true}) {
        CAPTURE(bWithFcnt);
        VirtualXydPlatform sim;
        sim.setupDefault(2.0, 1.5, 2.0, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bAskStagePosEachMove = false;   // 20261006 ZJH 闭环第 2 轮起不读 PLC、用视觉记下的当前位
        seedTrueCalib(rig, sim);
        setPrecision(rig, 0.5, 3);
        startWorld(rig, sim);
        sim.setGain(0.6);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(32, {1}, {}, 10000).nR == 0);   // 20261006 ZJH FAAL：结束时轮次已到 3
        REQUIRE(rig.status().nAlignTime >= 2);
        // 20261006 ZJH FCNT 置「自动对位中」（BV 不复位，X-35）；Quartz 本条结束复位
        if (bWithFcnt) {
            REQUIRE(rig.runCommand(51, {5}).nR == 0);
        }
        sim.moveRelative(rig.io, Axis3{0.3, -0.2, 0.0});   // 20261006 ZJH PLC 自己挪了平台（B+14 变了，视觉记的当前位没变）
        const PlcReply r = rig.runCommand(25, {5});        // 20261006 ZJH 独立的 FOBJ
        REQUIRE(r.nR == 0);
        CHECK(r.readsAt(kB + 14) == 1);                    // 20261006 ZJH 读了 PLC 轴位（没被当成闭环第 N 轮去用视觉记的当前位）
        const AlignEngineStatus s = rig.status();
        REQUIRE(s.vecObject.size() == 2);
        CHECK(std::fabs(s.vecObject[0].axis.dX - sim.axes().dX) < 0.0006);   // 20261006 ZJH Temp 轴位槽 = 刚读的轴位（非自动 → 写；PLC 整数化 0.001 mm）
        const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
        REQUIRE(pSd);
        REQUIRE(pSd->vecObject.size() == 2);
        CHECK(pSd->vecObject[0].coord.vPos.dX == doctest::Approx(s.vecObject[0].dX).epsilon(1e-12));   // 20261006 ZJH 照常落盘
        CHECK(std::fabs(pSd->vecObject[0].axisPlatform.dX - sim.axes().dX) < 0.0006);   // 20261006 ZJH 盘上同（整数化 0.001 mm）
    }
}
