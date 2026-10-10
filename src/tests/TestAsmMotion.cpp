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
#include "AsmTestSupport.h"  // 内存寄存器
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
    Axis3 moved;
    stage.setMovedFn([&moved](const Axis3& a) { moved = a; });
    bool bTimeout = false;
    REQUIRE(stage.moveAbsolute(Axis3{2.0, 4.0, 5.0}, 1000, nullptr, &bTimeout, &strErr));
    CHECK(stage.axis().dY == 4.0);
    CHECK(moved.dD == 5.0);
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
