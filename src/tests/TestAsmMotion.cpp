// 20261010 ZJH Q1-6 运动输出适配器（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5、§5.7）的规格用例。
//
// 压舱的三条：
//   ① PLC 数值：× 1000、四舍五入远离零、32 位低字在前；超出 int32 / 非有限数拒绝（MSVC llround 超范围返回 0 的坑：判范围在 double 上做）；
//   ② 仿真平台：按走到率走、耗时可设、停止旗随时退、超时报超时、到位后调「已移动」回调（虚拟场景据此重画）；
//   ③ PLC 运动的四相握手：写目标 → 请求 1 → 等到位 1 → 请求 0 → 等到位 0；超时、停止、通道故障都如实报，请求字最后一定回 0。
//      20261011 ZJH Q2a-T6 第 0 相：抬请求前到位字残留 1（上一次没清）先等它回 0，等不到报运动超时、一个字都不写。
#include <doctest/doctest.h>
#include "AsmPlcCodec.h"     // 被测：编解码与地址表
#include "AsmPlcMotion.h"    // 被测：PLC 运动
#include "AsmSimStage.h"     // 被测：仿真平台
#include "AsmStageMotion.h"  // 20261011 ZJH Q4-T3 被测：平台换算
#include "AsmTestSupport.h"  // 内存寄存器
#include "AlignStage.h"      // 20261011 ZJH Q4-T3 正逆解（造起点、核目标）
#include <memory>            // 20261011 ZJH Q4-T3 std::make_shared
#include <QElapsedTimer>
#include <QThread>           // 20261011 ZJH Q2a-T6：扮 PLC 过一会儿清到位
#include <atomic>
#include <cmath>
#include <limits>
#include <string>
#include <thread>

using namespace quartz::assembly;
using quartz::align::Axis3;
using quartz::test::AsmMemoryIo;

namespace {

constexpr int kB = 100;   // 20261010 ZJH 用例基址

// 20261010 ZJH 扮 PLC 的运动程序：请求 1 → 把目标抄进当前轴位、置到位 1；请求 0 → 到位清 0。bArrive=false 时永远不到位（超时用例）
void armPlcMotion(AsmMemoryIo& io, bool bArrive = true) {
    io.setHook([bArrive](AsmMemoryIo& m, int nAddr, const QVector<quint16>& vec) {
        if (nAddr != kB + plcmap::kMoveReq || vec.isEmpty()) return;   // 20261010 ZJH 只关心请求字
        if (vec.at(0) == 1) {
            if (!bArrive) return;
            m.poke(kB + plcmap::kAxisCur, m.peek(kB + plcmap::kMoveTarget, 6));   // 20261010 ZJH 走到
            m.poke(kB + plcmap::kInPos, {1});                                      // 20261010 ZJH 到位
        } else {
            m.poke(kB + plcmap::kInPos, {0});   // 20261010 ZJH 请求撤了：到位清 0
        }
    });
}

}   // namespace

TEST_CASE("Q1-6 编码: × 1000 四舍五入远离零，超出 int32 与非有限数拒绝") {
    qint32 n = 0;
    REQUIRE(scaleToInt(1.2345, &n));
    CHECK(n == 1235);   // 20261010 ZJH 1234.5 → 1235
    REQUIRE(scaleToInt(-1.2345, &n));
    CHECK(n == -1235);  // 20261010 ZJH −1234.5 → −1235（远离零）
    REQUIRE(scaleToInt(0.0004, &n));
    CHECK(n == 0);
    REQUIRE(scaleToInt(2147483.647, &n));
    CHECK(n == 2147483647);
    CHECK_FALSE(scaleToInt(2147483.648, &n));   // 20261010 ZJH 进位后超 int32
    CHECK_FALSE(scaleToInt(3.0e6, &n));
    CHECK_FALSE(scaleToInt(-3.0e6, &n));
    CHECK_FALSE(scaleToInt(std::numeric_limits<double>::quiet_NaN(), &n));
    CHECK_FALSE(scaleToInt(std::numeric_limits<double>::infinity(), &n));
    CHECK(intToScale(-1235) == doctest::Approx(-1.235));
}

TEST_CASE("Q1-6 编码: 32 位低字在前；轴位六个字往返") {
    QVector<quint16> w(2, 0);
    putI32(&w, 0, 0x12345678);
    CHECK(w.at(0) == 0x5678);
    CHECK(w.at(1) == 0x1234);
    putI32(&w, 0, -2);
    CHECK(w.at(0) == 0xFFFE);
    CHECK(w.at(1) == 0xFFFF);
    CHECK(getI32(w, 0) == -2);
    QVector<quint16> vecAxis;
    QString strErr;
    REQUIRE(encodeAxis(Axis3{12.345, -0.001, 179.999}, &vecAxis, &strErr));
    REQUIRE(vecAxis.size() == 6);
    Axis3 back;
    REQUIRE(decodeAxis(vecAxis, 0, &back));
    CHECK(back.dX == doctest::Approx(12.345));
    CHECK(back.dY == doctest::Approx(-0.001));
    CHECK(back.dD == doctest::Approx(179.999));
    CHECK_FALSE(decodeAxis(vecAxis, 1, &back));   // 20261010 ZJH 字不够
    CHECK_FALSE(encodeAxis(Axis3{1e7, 0.0, 0.0}, &vecAxis, &strErr));
}

TEST_CASE("Q1-6 仿真平台: 走到率 1 一步到位、0.5 走一半；读当前轴位；已移动回调带新轴位") {
    AsmSimDef def;
    def.axisStart = Axis3{1.0, 2.0, 3.0};
    AsmSimStage stage(def);
    Axis3 cur;
    QString strErr;
    REQUIRE(stage.currentAxis(&cur, &strErr));
    CHECK(cur.dX == 1.0);
    quartz::align::AxisVec moved;   // 20261011 ZJH Q4-T3：到位回调交实轴（XYθ 时就是 X / Y / D）
    stage.setMovedFn([&moved](const quartz::align::AxisVec& a) { moved = a; });
    bool bTimeout = false;
    REQUIRE(stage.moveAbsolute(Axis3{2.0, 4.0, 5.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK(stage.axis().dY == 4.0);
    REQUIRE(moved.nCount == 3);
    CHECK(moved.arrV[2] == 5.0);
    CHECK(stage.moveCount() == 1);
    stage.setGain(0.5);
    REQUIRE(stage.moveAbsolute(Axis3{4.0, 4.0, 5.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK(stage.axis().dX == doctest::Approx(3.0));   // 20261010 ZJH 2 → 4 只走一半
}

TEST_CASE("Q1-6 仿真平台: 耗时超过超时报超时、不动；停止旗退出、不动") {
    AsmSimDef def;
    def.nDelayMs = 200;
    AsmSimStage stage(def);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(stage.moveAbsolute(Axis3{1.0, 0.0, 0.0}, 30, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(stage.axis().dX == 0.0);
    std::atomic_bool bStop{false};
    std::thread stopper([&bStop] { std::this_thread::sleep_for(std::chrono::milliseconds(30)); bStop.store(true); });
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(stage.moveAbsolute(Axis3{1.0, 0.0, 0.0}, 5000, &bStop, &bTimeout, &strErr));
    stopper.join();
    CHECK_FALSE(bTimeout);
    CHECK(t.elapsed() < 180);   // 20261010 ZJH 停止旗来了立刻退，不等满 200 ms
    CHECK(stage.axis().dX == 0.0);
}

TEST_CASE("Q1-6 PLC 运动: 四相握手——写目标、请求 1、等到位、请求 0、等到位清 0；当前轴位读回目标") {
    AsmMemoryIo io;
    armPlcMotion(io);
    AsmPlcMotion motion(&io, kB, 1);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAbsolute(Axis3{1.5, -2.25, 0.125}, 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(io.peek(kB + plcmap::kMoveReq) == 0);   // 20261010 ZJH 请求撤了
    CHECK(io.peek(kB + plcmap::kInPos) == 0);     // 20261010 ZJH 握手收尾
    Axis3 cur;
    REQUIRE(motion.currentAxis(&cur, &strErr));
    CHECK(cur.dX == doctest::Approx(1.5));
    CHECK(cur.dY == doctest::Approx(-2.25));
    CHECK(cur.dD == doctest::Approx(0.125));
    // 20261010 ZJH 写序：目标在请求之前
    const auto log = io.writeLog();
    REQUIRE(log.size() >= 3);
    CHECK(log.at(0).first == kB + plcmap::kMoveTarget);
    CHECK(log.at(1).first == kB + plcmap::kMoveReq);
    CHECK(log.at(1).second.value(0) == 1);
}

TEST_CASE("Q1-6 PLC 运动: 不到位报超时且请求回 0；停止旗报中止；通道故障报原因") {
    AsmMemoryIo io;
    armPlcMotion(io, false);   // 20261010 ZJH 永远不到位
    AsmPlcMotion motion(&io, kB, 1);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAbsolute(Axis3{1.0, 0.0, 0.0}, 50, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(io.peek(kB + plcmap::kMoveReq) == 0);
    std::atomic_bool bStop{true};
    io.clearWriteLog();
    CHECK_FALSE(motion.moveAbsolute(Axis3{1.0, 0.0, 0.0}, 1000, &bStop, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(io.peek(kB + plcmap::kMoveReq) == 0);
    CHECK(io.writeLog().isEmpty());   // 20261010 ZJH 已经在停：一个字都不写（不给 PLC 发一个马上又撤的运动请求）
    io.setFailWrite(true);
    CHECK_FALSE(motion.moveAbsolute(Axis3{1.0, 0.0, 0.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("Q2a-T6 PLC 运动第 0 相（Q1 M1）：到位信号残留 1——先等它回 0 才写目标、抬请求；一直不回 0 报运动超时并说明「上一次的到位信号没清」，一个字都不写") {
    AsmMemoryIo io;
    std::atomic<int> nInPosAtReq{-1};   // 20261011 ZJH 抬请求那一刻到位字是几（第 0 相保证是 0）
    io.setHook([&nInPosAtReq](AsmMemoryIo& m, int nAddr, const QVector<quint16>& vec) {
        if (nAddr != kB + plcmap::kMoveReq || vec.isEmpty()) return;   // 20261011 ZJH 只关心请求字
        if (vec.at(0) == 1) {
            nInPosAtReq.store(m.peek(kB + plcmap::kInPos));
            m.poke(kB + plcmap::kAxisCur, m.peek(kB + plcmap::kMoveTarget, 6));   // 20261011 ZJH 走到
            m.poke(kB + plcmap::kInPos, {1});                                      // 20261011 ZJH 到位
        } else {
            m.poke(kB + plcmap::kInPos, {0});   // 20261011 ZJH 请求撤了：到位清 0
        }
    });
    io.poke(kB + plcmap::kInPos, {1});   // 20261011 ZJH 上一次握手的到位信号没清
    AsmPlcMotion motion(&io, kB, 1);
    std::thread plc([&io] {
        QThread::msleep(30);                    // 20261011 ZJH PLC 过一会儿才清
        io.poke(kB + plcmap::kInPos, {0});
    });
    bool bTimeout = false;
    QString strErr;
    const bool bOk = motion.moveAbsolute(Axis3{1.0, 2.0, 0.5}, 2000, nullptr, &bTimeout, &strErr);
    plc.join();
    REQUIRE_MESSAGE(bOk, strErr.toStdString());
    CHECK(nInPosAtReq.load() == 0);   // 20261011 ZJH 到位清了才抬请求（否则残留的 1 会被当成这一次的到位）
    // 20261011 ZJH 一直不清：超时、说明原因、一个字都不写
    io.setHook(nullptr);
    io.poke(kB + plcmap::kInPos, {1});
    io.clearWriteLog();
    CHECK_FALSE(motion.moveAbsolute(Axis3{1.0, 2.0, 0.5}, 60, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(strErr.contains(QStringLiteral("没清")));
    CHECK(io.writeLog().isEmpty());
}

// ============================================================================
// 20261011 ZJH Q4-T3 运动输出两层：实轴驱动（仿真 1–4 根、PLC 3 / 4 根）+ 平台换算（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）
// ============================================================================

namespace {

// 20261011 ZJH 实轴向量（用例里大量用到）
quartz::align::AxisVec axes(std::initializer_list<double> lst) {
    quartz::align::AxisVec v;   // 20261011 ZJH 新向量
    for (double d : lst) v.arrV[static_cast<std::size_t>(v.nCount++)] = d;
    return v;
}

// 20261011 ZJH 扮 PLC 的四轴运动程序：前三根抄 B+40..45 → B+4..9，第四根抄 B+52..53 → B+48..49
void armPlcMotion4(AsmMemoryIo& io) {
    io.setHook([](AsmMemoryIo& m, int nAddr, const QVector<quint16>& vec) {
        if (nAddr != kB + plcmap::kMoveReq || vec.isEmpty()) return;
        if (vec.at(0) == 1) {
            m.poke(kB + plcmap::kAxisCur, m.peek(kB + plcmap::kMoveTarget, 6));      // 20261011 ZJH 前三根走到
            m.poke(kB + plcmap::kAxisCur4, m.peek(kB + plcmap::kMoveTarget4, 2));    // 20261011 ZJH 第四根走到
            m.poke(kB + plcmap::kInPos, {1});
        } else {
            m.poke(kB + plcmap::kInPos, {0});
        }
    });
}

// 20261011 ZJH UVW 平台参数（BV 缺省几何）
quartz::align::StageParam uvwStage(quartz::align::UvwLayout eLayout) {
    quartz::align::StageParam p;
    p.eKind = quartz::align::StageKind::Uvw;
    p.uvw = quartz::align::uvwDefaultParam(eLayout);
    return p;
}

}   // namespace

TEST_CASE("Q4-T3 仿真平台四根实轴：走到率逐轴插值、到位回调交实轴、轴数不对拒且不动") {
    AsmSimDef def;
    def.dGain = 0.5;                                          // 20261011 ZJH 每次走一半
    AsmSimStage stage(def, axes({1.0, 2.0, 3.0, 4.0}));      // 20261011 ZJH 四根实轴起点
    CHECK(stage.axisCount() == 4);
    quartz::align::AxisVec moved;
    stage.setMovedFn([&moved](const quartz::align::AxisVec& a) { moved = a; });
    bool bTimeout = false;
    QString strErr;
    REQUIRE(stage.moveAxes(axes({3.0, 4.0, 5.0, 6.0}), 1000, nullptr, &bTimeout, &strErr));
    quartz::align::AxisVec now;
    REQUIRE(stage.readAxes(&now, &strErr));
    REQUIRE(now.nCount == 4);
    CHECK(now.arrV[0] == doctest::Approx(2.0));
    CHECK(now.arrV[3] == doctest::Approx(5.0));
    REQUIRE(moved.nCount == 4);
    CHECK(moved.arrV[3] == doctest::Approx(5.0));
    // 20261011 ZJH 给三根：轴数不对，拒且不动
    CHECK_FALSE(stage.moveAxes(axes({0.0, 0.0, 0.0}), 1000, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("轴数")));
    CHECK(stage.moveCount() == 1);
    // 20261011 ZJH 四轴平台不能当 XYθ 用：moveAbsolute 拒（要经平台换算）
    CHECK_FALSE(stage.moveAbsolute(Axis3{0.0, 0.0, 0.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK(stage.moveCount() == 1);
}

TEST_CASE("Q4-T3 XYθ 仿真平台：moveAbsolute 与 moveAxes 同一套插值、数值与原来逐位相同") {
    AsmSimDef def;
    def.axisStart = Axis3{0.1, -0.2, 0.3};
    def.dGain = 0.9;
    AsmSimStage a(def);
    AsmSimStage b(def);
    bool bTimeout = false;
    QString strErr;
    REQUIRE(a.moveAbsolute(Axis3{1.234, -5.678, 0.9}, 1000, nullptr, &bTimeout, &strErr));
    REQUIRE(b.moveAxes(axes({1.234, -5.678, 0.9}), 1000, nullptr, &bTimeout, &strErr));
    // 20261011 ZJH 原来的写法：axis += gain·(target − axis)
    const double dX = 0.1 + 0.9 * (1.234 - 0.1);
    CHECK(a.axis().dX == dX);
    CHECK(b.axis().dX == dX);
    quartz::align::AxisVec v;
    REQUIRE(a.readAxes(&v, &strErr));
    CHECK(v.nCount == 3);
    CHECK(v.arrV[1] == a.axis().dY);
}

TEST_CASE("Q4-T3 PLC 四根实轴：前三根写 B+40..45、第四根写 B+52..53（目标在请求之前）；读当前轴 B+4..9 + B+48..49") {
    AsmMemoryIo io;
    armPlcMotion4(io);
    AsmPlcMotion motion(&io, kB, 1, 4);   // 20261011 ZJH 四根实轴
    CHECK(motion.axisCount() == 4);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAxes(axes({1.5, -2.25, 0.125, 7.5}), 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(getI32(io.peek(kB + plcmap::kMoveTarget4, 2), 0) == 7500);   // 20261011 ZJH 第四根 × 1000
    quartz::align::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    REQUIRE(cur.nCount == 4);
    CHECK(cur.arrV[0] == doctest::Approx(1.5));
    CHECK(cur.arrV[3] == doctest::Approx(7.5));
    // 20261011 ZJH 写序：两段目标都在请求之前
    const auto log = io.writeLog();
    int nReqAt = -1, nT3At = -1, nT4At = -1;   // 20261011 ZJH 各写入在日志里的序号
    for (int i = 0; i < log.size(); ++i) {
        if (log.at(i).first == kB + plcmap::kMoveReq && nReqAt < 0) nReqAt = i;
        if (log.at(i).first == kB + plcmap::kMoveTarget && nT3At < 0) nT3At = i;
        if (log.at(i).first == kB + plcmap::kMoveTarget4 && nT4At < 0) nT4At = i;
    }
    CHECK(nT3At >= 0);
    CHECK(nT4At >= 0);
    CHECK(nT3At < nReqAt);
    CHECK(nT4At < nReqAt);
    // 20261011 ZJH 扩展字不压老布局：0..47 的最后一个（到位字 B+47）之后
    CHECK(plcmap::kAxisCur4 >= plcmap::kSpan);
    CHECK(plcmap::kSpan4 == plcmap::kMoveTarget4 + 2);
    // 20261011 ZJH 三轴 PLC 不碰扩展字
    AsmMemoryIo io3;
    armPlcMotion(io3);
    AsmPlcMotion m3(&io3, kB, 1);
    REQUIRE(m3.moveAxes(axes({1.0, 2.0, 3.0}), 1000, nullptr, &bTimeout, &strErr));
    for (const auto& w : io3.writeLog()) CHECK(w.first < kB + plcmap::kSpan);
}

TEST_CASE("Q4-T3 平台换算：UVW 下发 = 逆解后的实轴、读轴 = 正解后的虚拟位姿；转角超允许拒且平台不动；读数无解拒并点名") {
    const quartz::align::StageParam stage = uvwStage(quartz::align::UvwLayout::X1X2Y);
    quartz::align::AxisVec start;   // 20261011 ZJH 起点：虚拟位姿 (0.5, −0.3, 0.2) 的实轴
    REQUIRE(quartz::align::stageInverse(stage, quartz::align::Pose{0.5, -0.3, 0.2}, &start) == quartz::align::AlignStatus::Ok);
    auto pSim = std::make_shared<AsmSimStage>(AsmSimDef{}, start);
    AsmStageMotion motion(pSim, stage);
    Axis3 cur;
    QString strErr;
    REQUIRE_MESSAGE(motion.currentAxis(&cur, &strErr), strErr.toStdString());
    CHECK(cur.dX == doctest::Approx(0.5).epsilon(1e-12));
    CHECK(cur.dY == doctest::Approx(-0.3).epsilon(1e-12));
    CHECK(cur.dD == doctest::Approx(0.2).epsilon(1e-12));
    bool bTimeout = false;
    REQUIRE_MESSAGE(motion.moveAbsolute(Axis3{1.2, -0.7, 0.3}, 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    quartz::align::AxisVec now;
    REQUIRE(pSim->readAxes(&now, &strErr));
    CHECK(now.arrV[0] == doctest::Approx(0.898806).epsilon(1e-6));   // 20261011 ZJH BV 测试向量
    CHECK(now.arrV[1] == doctest::Approx(1.495714).epsilon(1e-6));
    CHECK(now.arrV[2] == doctest::Approx(1.005663).epsilon(1e-6));
    REQUIRE(motion.currentAxis(&cur, &strErr));
    CHECK(cur.dD == doctest::Approx(0.3).epsilon(1e-12));
    // 20261011 ZJH 转角超出允许（缺省 ±10°）：拒、点名、平台不动
    const int nMoves = pSim->moveCount();
    CHECK_FALSE(motion.moveAbsolute(Axis3{0.0, 0.0, 12.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("允许")));
    CHECK(strErr.contains(QStringLiteral("12")));
    CHECK(pSim->moveCount() == nMoves);
    // 20261011 ZJH 实轴读数与机构对不上（移动滑块：X1、X2 之差超出 114 mm）：读轴拒并点名读数
    quartz::align::StageParam moving = stage;
    moving.uvw.eSlider = quartz::align::UvwSlider::Moving;
    auto pSim2 = std::make_shared<AsmSimStage>(AsmSimDef{}, axes({100.0, -20.0, 0.0}));
    AsmStageMotion motion2(pSim2, moving);
    CHECK_FALSE(motion2.currentAxis(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("正解")));
    CHECK(strErr.contains(QStringLiteral("X1")));
}

TEST_CASE("Q4-T3 平台换算：θXY 往返；四轴 UVW 经 PLC 下发写四根") {
    quartz::align::StageParam dxy;
    dxy.eKind = quartz::align::StageKind::Dxy;   // 20261011 ZJH θ 在下、XY 在上（轴向 XYθ 出厂口径）
    auto pSim = std::make_shared<AsmSimStage>(AsmSimDef{}, axes({0.0, 0.0, 0.0}));
    AsmStageMotion motion(pSim, dxy);
    bool bTimeout = false;
    QString strErr;
    REQUIRE(motion.moveAbsolute(Axis3{3.0, 4.0, 90.0}, 1000, nullptr, &bTimeout, &strErr));
    quartz::align::AxisVec now;
    REQUIRE(pSim->readAxes(&now, &strErr));
    CHECK(now.arrV[0] == doctest::Approx(4.0));    // 20261011 ZJH R(−90°)(3,4) = (4,−3)，轴向 (+1,−1,−1)
    CHECK(now.arrV[1] == doctest::Approx(3.0));
    CHECK(now.arrV[2] == doctest::Approx(-90.0));
    Axis3 cur;
    REQUIRE(motion.currentAxis(&cur, &strErr));
    CHECK(cur.dX == doctest::Approx(3.0));
    CHECK(cur.dY == doctest::Approx(4.0));
    CHECK(cur.dD == doctest::Approx(90.0));
    // 20261011 ZJH 四轴 UVW 经 PLC：四根都写
    AsmMemoryIo io;
    armPlcMotion4(io);
    auto pPlc = std::make_shared<AsmPlcMotion>(&io, kB, 1, 4);
    AsmStageMotion m4(pPlc, uvwStage(quartz::align::UvwLayout::X1X2Y1Y2));
    REQUIRE_MESSAGE(m4.moveAbsolute(Axis3{1.2, -0.7, 0.3}, 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    quartz::align::AxisVec want;
    REQUIRE(quartz::align::stageInverse(uvwStage(quartz::align::UvwLayout::X1X2Y1Y2), quartz::align::Pose{1.2, -0.7, 0.3}, &want) == quartz::align::AlignStatus::Ok);
    CHECK(intToScale(getI32(io.peek(kB + plcmap::kMoveTarget4, 2), 0)) == doctest::Approx(want.arrV[3]).epsilon(1e-3));
    REQUIRE(m4.currentAxis(&cur, &strErr));
    // 20261011 ZJH PLC 以 0.001 mm 量化：X1 − X2 差 ±0.001 mm、两连接点 y 差 114 mm → 转角误差约 5e-4°
    CHECK(std::fabs(cur.dD - 0.3) < 1e-3);
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（A-5 / A-7 / A-11）
// ============================================================================

TEST_CASE("Q4R-A5 四轴读数矛盾的报错点名矛盾的那对轴与差值（不只给门限）") {
    const quartz::align::StageParam stage = uvwStage(quartz::align::UvwLayout::X1X2Y1Y2);
    quartz::align::AxisVec ax;
    REQUIRE(quartz::align::stageInverse(stage, quartz::align::Pose{0.5, -0.3, 0.2}, &ax) == quartz::align::AlignStatus::Ok);
    REQUIRE(ax.nCount == 4);
    ax.arrV[3] += 0.08;   // 20261012 ZJH Y2 比由其余三根推出的值大 0.08 mm（门限 0.05）
    auto pSim = std::make_shared<AsmSimStage>(AsmSimDef{}, ax);
    AsmStageMotion m(pSim, stage);
    Axis3 a;
    QString strErr;
    CHECK_FALSE(m.currentAxis(&a, &strErr));
    INFO(strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("Y1")));
    CHECK(strErr.contains(QStringLiteral("0.080")));
}

TEST_CASE("Q4R-A7 仿真平台构造时把实轴根数夹进 1–4（越界的起点不会让插值写出 std::array 的边）") {
    quartz::align::AxisVec bad;
    bad.nCount = 7;
    bad.arrV = {1.0, 2.0, 3.0, 4.0};
    AsmSimStage s(AsmSimDef{}, bad);
    CHECK(s.axisCount() == 4);
    quartz::align::AxisVec none;
    none.nCount = -2;
    AsmSimStage s0(AsmSimDef{}, none);
    CHECK(s0.axisCount() == 1);
}

TEST_CASE("Q4R-A11 四轴 PLC 读当前轴一次读完 B+4..49（同一帧），不分两次读") {
    AsmMemoryIo io;
    armPlcMotion4(io);
    AsmPlcMotion motion(&io, kB, 1, 4);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAxes(axes({1.5, -2.25, 0.125, 7.5}), 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    const int nReads = io.reads();
    quartz::align::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    CHECK(io.reads() - nReads == 1);
    REQUIRE(cur.nCount == 4);
    CHECK(cur.arrV[1] == doctest::Approx(-2.25));
    CHECK(cur.arrV[3] == doctest::Approx(7.5));
}

// ============================================================================
// 20261012 ZJH Q9a-T1 平台换算：机械手（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.1、裁定 Q9a-R2）
// ============================================================================

TEST_CASE("Q9a-T1 stage motion: robot — the drive gets sign times pose (controller X / Y / Rz) and reads come back as the pose; an unreachable target is refused before anything moves, naming the distance and the range") {
    quartz::align::StageParam robot;
    robot.eKind = quartz::align::StageKind::Robot;   // 20261012 ZJH 缺省轴向 (+1, −1, −1)、基座在控制器原点
    robot.robot.dRMin = 100.0;
    robot.robot.dRMax = 400.0;
    auto pSim = std::make_shared<AsmSimStage>(AsmSimDef{}, axes({200.0, 0.0, 0.0}));   // 20261012 ZJH 仿真平台存控制器 X / Y / Rz
    AsmStageMotion motion(pSim, robot);
    Axis3 cur;
    QString strErr;
    REQUIRE_MESSAGE(motion.currentAxis(&cur, &strErr), strErr.toStdString());
    CHECK(cur.dX == 200.0);
    bool bTimeout = false;
    REQUIRE_MESSAGE(motion.moveAbsolute(Axis3{250.0, 30.0, 1.5}, 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    quartz::align::AxisVec now;
    REQUIRE(pSim->readAxes(&now, &strErr));
    CHECK(now.arrV[0] == 250.0);
    CHECK(now.arrV[1] == -30.0);   // 20261012 ZJH 控制器 Y = −平台 y
    CHECK(now.arrV[2] == -1.5);    // 20261012 ZJH 控制器 Rz = −平台 d
    REQUIRE(motion.currentAxis(&cur, &strErr));
    CHECK(cur.dX == 250.0);
    CHECK(cur.dY == 30.0);
    CHECK(cur.dD == 1.5);
    // 20261012 ZJH 够不着（离基座 500 mm，范围 100–400）：拒、点名距离与范围、平台不动
    const int nMoves = pSim->moveCount();
    CHECK_FALSE(motion.moveAbsolute(Axis3{500.0, 0.0, 0.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("够不着")));
    CHECK(strErr.contains(QStringLiteral("500.000")));
    CHECK(strErr.contains(QStringLiteral("100–400")));
    CHECK(pSim->moveCount() == nMoves);
}
