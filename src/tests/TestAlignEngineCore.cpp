// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段）：对位引擎骨架 + 管理族 + 拍照族的规格用例。
// 夹具：线程安全的内存 PLC（LockedBvIo）+ 假位置端口（FakePositionPort）+ 临时目录里的运行数据；引擎在自己的线程上跑，
// 用例线程扮 PLC：写指令块 → 等引擎处理完（指令计数涨）→ 读结果区与操作日志。缺省形态：双字分体、B=100、指数 3/3/3（1 mm → 1000）、
// N=2 不分离、3 个品种。期望值抄 03 章 §1–§3、§6（AC）与 10 章 S-HSK / S-SNP / S-CMD / S-REG / S-RT；用例名以规格编号开头
#include <doctest/doctest.h>
#include "AlignEngineTestSupport.h"
#include <QElapsedTimer>
#include <QRegularExpression>   // 20261006 ZJH 03-AC-44：耗时三位小数的行格式
#include <QThread>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::BvMemoryIo;
using quartz::test::FakePositionPort;
using quartz::test::PlcReply;

namespace {

constexpr int kB = AlignEngineRig::kB;   // 20261005 ZJH 基址 100

// 20261005 ZJH 字序列 → 双字（低字在前）
std::vector<std::int32_t> dwords(const QVector<quint16>& w) {
    std::vector<std::int32_t> vec;   // 20261005 ZJH 结果
    for (qsizetype i = 0; i + 1 < w.size(); i += 2) {
        vec.push_back(static_cast<std::int32_t>(static_cast<std::uint32_t>(w[i]) | (static_cast<std::uint32_t>(w[i + 1]) << 16)));
    }
    return vec;
}

// 20261005 ZJH 只取写操作
std::vector<BvMemoryIo::Op> writesOf(const PlcReply& r) {
    std::vector<BvMemoryIo::Op> vec;   // 20261005 ZJH 结果
    for (const BvMemoryIo::Op& op : r.vecOps) {
        if (op.bWrite) vec.push_back(op);
    }
    return vec;
}

// 20261005 ZJH 起引擎（失败把原因打出来）
void startRig(AlignEngineRig& rig) {
    QString strErr;
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261005 ZJH 一个位置工位：全部候补都在 (dX, dY, dAngle)
FakePositionPort::Station stationAt(double dX, double dY, double dAngle = 0.0) {
    FakePositionPort::Station st;   // 20261005 ZJH 缺省全找到
    for (FakePositionPort::Mark& mk : st.arrCand) {
        mk.dX = dX;
        mk.dY = dY;
        mk.dAngle = dAngle;
    }
    return st;
}

// 20261005 ZJH 给运行数据写一份 SearchData（目标 / 对象轴位槽），模拟「上次拍过」
void seedSearchAxes(AlignEngineRig& rig, const std::vector<Axis3>& vecTarget, const std::vector<Axis3>& vecObject) {
    REQUIRE(rig.prepareStore());
    AlignSearchData data = AlignSearchData::makeDefault(rig.ws.storeShape());
    for (std::size_t i = 0; i < vecTarget.size(); ++i) data.vecTarget[static_cast<qsizetype>(i)].axisPlatform = vecTarget[i];
    for (std::size_t i = 0; i < vecObject.size(); ++i) data.vecObject[static_cast<qsizetype>(i)].axisPlatform = vecObject[i];
    QString strErr;
    REQUIRE(rig.store->saveSearchData(0, data, &strErr));
}

// 20261005 ZJH 端口最近一次调用的位置列表
std::vector<int> lastCallPositions(FakePositionPort& port) {
    const QVector<FakePositionPort::Call> calls = port.calls();
    std::vector<int> vec;
    if (calls.isEmpty()) return vec;
    for (const PosRequest& req : calls.back().vecReq) vec.push_back(req.nPosition);
    return vec;
}

// 20261005 ZJH 最近日志里有没有含某段文字的行
bool logHas(const AlignEngineStatus& s, const QString& strPart) {
    for (const QString& line : s.lstRecentLog) {
        if (line.contains(strPart)) return true;
    }
    return false;
}

}  // namespace

// ============================================================================
// 20261005 ZJH 轮询、握手、未知指令（S-HSK）
// ============================================================================

TEST_CASE("S-HSK-01 03-AC-01 S-CMD-13 FRST：读到触发先写 B+0=0，之后只写 [1] 与触发，没有 R") {
    AlignEngineRig rig;
    startRig(rig);
    const PlcReply r = rig.runCommand(1);   // 20261005 ZJH FRST
    REQUIRE(r.bDone);
    const std::vector<BvMemoryIo::Op> w = writesOf(r);
    REQUIRE(w.size() == 3);
    CHECK(w[0].nAddr == kB);                                         // 20261005 ZJH ① 清 PLC 触发
    CHECK(dwords(w[0].vecWords) == std::vector<std::int32_t>{0});
    CHECK(w[1].nAddr == kB + 52);                                    // 20261005 ZJH ② [码]，只 1 个值
    CHECK(dwords(w[1].vecWords) == std::vector<std::int32_t>{1});
    CHECK(w[2].nAddr == kB + 50);                                    // 20261005 ZJH ③ 视觉触发
    CHECK(dwords(w[2].vecWords) == std::vector<std::int32_t>{1});
    REQUIRE(!r.vecOps.empty());
    CHECK_FALSE(r.vecOps.front().bWrite);                            // 20261005 ZJH 第一笔是轮询读指令块
    CHECK(r.vecOps.front().nAddr == kB);
    const AlignEngineStatus s = rig.status();
    CHECK(s.bLastReplied);
    CHECK(s.eLastError == AlignErrCode::Ok);
}

TEST_CASE("S-CMD-13 03-AC-47 FRST 不清任何缓存：FTGT → FRST → FOBJ 后目标与对象都已拍好") {
    AlignEngineRig rig;
    rig.plcCurrentAxis(1.0, 2.0, 0.0);
    startRig(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH FTGT 全部位置
    REQUIRE(rig.runCommand(1).bTriggered);      // 20261005 ZJH FRST
    CHECK(rig.status().bTargetSucceed);         // 20261005 ZJH 目标仍在
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH FOBJ 全部位置
    const AlignEngineStatus s = rig.status();
    CHECK(s.bTargetSucceed);
    CHECK(s.bObjectSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    CHECK(s.vecTarget[1].bValid);
}

TEST_CASE("S-HSK-07 03-AC-06 未知 / 已注释指令：清触发、不回复、报警 5001；视觉主动码不报警；P1 之外的指令按未实现") {
    AlignEngineRig rig;
    startRig(rig);
    PlcReply r = rig.runCommand(230);   // 20261005 ZJH 表外码（日志里出现过）
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK_FALSE(r.bTriggered);
    CHECK(rig.status().eLastError == AlignErrCode::CmdCommCommandUnknow);
    CHECK_FALSE(rig.status().bLastReplied);
    r = rig.runCommand(34);             // 20261005 ZJH FAHL：解析分支已注释
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK(rig.status().eLastError == AlignErrCode::CmdCommCommandUnknow);
    r = rig.runCommand(3);              // 20261005 ZJH PLC 发 MMVA 码：只清触发、不报警
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK(rig.status().eLastError == AlignErrCode::Ok);
    r = rig.runCommand(57);             // 20261005 ZJH FCHB（P5 期）：按未实现
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK(rig.status().eLastError == AlignErrCode::CmdCommCommandUnknow);
    CHECK(rig.status().strLastCmd == QStringLiteral("FCHB"));
}

TEST_CASE("S-HSK-07 X-55 修正开关打开：未知与未实现指令回 [原码, −1]，非法位置码与 FCHK P1≠10 回本指令失败") {
    AlignEngineRig rig;
    rig.ws.comm.bReplyFailInsteadOfSilence = true;
    startRig(rig);
    PlcReply r = rig.runCommand(230);
    REQUIRE(r.bDone);
    CHECK(r.bTriggered);
    CHECK(r.nCode == 230);
    CHECK(r.nR == -1);
    r = rig.runCommand(57);             // 20261005 ZJH 未实现
    CHECK(r.bTriggered);
    CHECK(r.nCode == 57);
    CHECK(r.nR == -1);
    r = rig.runCommand(20, {7});        // 20261005 ZJH FTGT 码 6 不支持
    CHECK(r.bTriggered);
    CHECK(r.nCode == 20);
    CHECK(r.nR == -1);
    r = rig.runCommand(50, {3});        // 20261005 ZJH FCHK P1≠10
    CHECK(r.bTriggered);
    CHECK(r.nCode == 50);
    CHECK(r.nR == -1);
}

TEST_CASE("S-HSK-09 FCHK 特殊握手：握手前其它指令丢弃不回复、P1≠10 的 FCHK 不回，P1=10 回 [50] 与触发后放行") {
    AlignEngineRig rig;
    rig.ws.comm.bUseSpecialComm = true;
    startRig(rig);
    PlcReply r = rig.runCommand(6);     // 20261005 ZJH FGSP：握手前
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK(rig.status().eLastError == AlignErrCode::CmdCommCommandUnknow);   // 20261005 ZJH 「握手失败」
    r = rig.runCommand(50, {3});        // 20261005 ZJH FCHK P1≠10
    CHECK(r.writesAfterClear() == 0);
    CHECK_FALSE(rig.status().bHandshakeDone);
    r = rig.runCommand(50, {10});       // 20261005 ZJH 握手
    const std::vector<BvMemoryIo::Op> w = writesOf(r);
    REQUIRE(w.size() == 3);
    CHECK(w[1].nAddr == kB + 52);
    CHECK(dwords(w[1].vecWords) == std::vector<std::int32_t>{50});   // 20261005 ZJH 只写 [码]
    CHECK(w[2].nAddr == kB + 50);
    CHECK(rig.status().bHandshakeDone);
    r = rig.runCommand(6);              // 20261005 ZJH 握手后放行
    CHECK(r.bTriggered);
    CHECK(r.nCode == 6);
    CHECK(r.nR == 0);
}

TEST_CASE("S-HSK-02 启动延时：线程起来后先等 nStartupDelayMs 才轮询") {
    AlignEngineRig rig;
    rig.opts.nStartupDelayMs = 400;
    startRig(rig);
    QThread::msleep(150);
    CHECK(rig.io.with([](BvMemoryIo& m) { return m.readCount(); }) == 0);   // 20261005 ZJH 延时内一笔都不读
    CHECK(AlignEngineRig::waitUntil([&] { return rig.io.with([](BvMemoryIo& m) { return m.readCount(); }) > 0; }, 3000));
    // 20261006 ZJH P1-4D：停了再起 = BV 的「恢复运行」（工作线程只是挂起过），不再等启动延时——组合根重装复用引擎时也是这条路
    rig.engine->stop();
    const int nReadsBefore = rig.io.with([](BvMemoryIo& m) { return m.readCount(); });   // 20261006 ZJH 停之前的读数
    startRig(rig);
    CHECK(AlignEngineRig::waitUntil([&] { return rig.io.with([](BvMemoryIo& m) { return m.readCount(); }) > nReadsBefore; }, 350));   // 20261006 ZJH 不到 400 ms 的启动延时就开始轮询
}

TEST_CASE("S-HSK-08 视觉在线状态：心跳写 1，停止写一次 2，退出写 3") {
    AlignEngineRig rig;
    rig.ws.comm.bVisionOnlineStatus = true;
    startRig(rig);
    auto statusReg = [&] { return rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 48, 1)[0]; }); };
    CHECK(AlignEngineRig::waitUntil([&] { return statusReg() == 1; }, 4000));   // 20261005 ZJH 1500 ms 心跳
    rig.engine->stop();
    CHECK(statusReg() == 2);   // 20261005 ZJH 挂起
    startRig(rig);
    rig.engine->stop(true);
    CHECK(statusReg() == 3);   // 20261005 ZJH 软件退出
}

// ============================================================================
// 20261005 ZJH 品种与参数管理（S-CMD-11 / 12）
// ============================================================================

TEST_CASE("S-CMD-11 FGSP 回 [6, 0, 品种号+1, 1]；FSPC 切品种、已是目标直接成功、越界与 0 回失败") {
    AlignEngineRig rig;
    startRig(rig);
    PlcReply r = rig.runCommand(6);
    REQUIRE(r.bTriggered);
    CHECK(r.nCode == 6);
    CHECK(r.nR == 0);
    CHECK(r.vecExtra == std::vector<std::int32_t>{1, 1});
    r = rig.runCommand(5, {2});         // 20261005 ZJH FSPC 品种 2
    CHECK(r.nCode == 5);
    CHECK(r.nR == 0);
    CHECK(rig.status().nCurrentProduct == 1);
    CHECK(rig.store->currentIndex() == 1);   // 20261005 ZJH 当前号落盘
    r = rig.runCommand(6);
    CHECK(r.vecExtra == std::vector<std::int32_t>{2, 1});
    r = rig.runCommand(5, {2});         // 20261005 ZJH 已是目标：直接成功
    CHECK(r.nR == 0);
    r = rig.runCommand(5, {9});         // 20261005 ZJH 只有 3 个品种
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ProductIndexOutOfRange);
    CHECK(rig.status().nCurrentProduct == 1);
    r = rig.runCommand(5, {0});         // 20261005 ZJH P1=0 → −1
    CHECK(r.nR == -1);
}

TEST_CASE("S-CMD-11 C-04 切品种先清 OK 再从目标品种 SearchData 恢复：A 拍目标 → 切 B → 切回 A 目标仍已拍好") {
    AlignEngineRig rig;
    rig.port.setStation(QStringLiteral("S0"), stationAt(123.0, 45.0));
    startRig(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261005 ZJH A 拍目标
    REQUIRE(rig.status().bTargetSucceed);
    REQUIRE(rig.runCommand(5, {2}).nR == 0);    // 20261005 ZJH 切 B（没拍过）
    AlignEngineStatus s = rig.status();
    CHECK_FALSE(s.bTargetSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK_FALSE(s.vecTarget[0].bValid);
    REQUIRE(rig.runCommand(5, {1}).nR == 0);    // 20261005 ZJH 切回 A
    s = rig.status();
    CHECK(s.bTargetSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    CHECK(s.vecTarget[0].dX == doctest::Approx(123.0));
    CHECK_FALSE(s.bObjectSucceed);              // 20261005 ZJH A 的对象从没拍过
}

TEST_CASE("S-CMD-11 S-CFG-13 FSPC 下发品种级相机参数（作为相机基准）；下发失败回失败") {
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(1, [](AlignProduct& p) {
        AlignProductCamera cam;
        cam.nCamIndex = 1;
        cam.dShutterMs = 5.5;
        cam.dGain = 2.0;
        p.vecCameras = {cam};
    }));
    startRig(rig);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(5, {2}).nR == 0);
    QVector<PosExposure> vecExp = rig.port.exposures();
    REQUIRE(vecExp.size() == 1);
    CHECK(vecExp[0].strStation == QStringLiteral("S1"));   // 20261005 ZJH 相机 1 → 位置 1 的工位
    CHECK(vecExp[0].bShutter);
    CHECK(vecExp[0].dShutterMs == doctest::Approx(5.5));
    CHECK(vecExp[0].bGain);
    CHECK(vecExp[0].dGain == doctest::Approx(2.0));
    CHECK(vecExp[0].bBaseline);
    REQUIRE(rig.runCommand(5, {1}).nR == 0);               // 20261005 ZJH 回品种 1（没有相机参数 = 成功）
    FakePositionPort::Station st;
    st.bExposureOk = false;
    rig.port.setStation(QStringLiteral("S1"), st);
    const PlcReply r = rig.runCommand(5, {2});
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CameraExposureSetParamErr);
}

TEST_CASE("S-CMD-12 FGAL / FGOF / FGPO：BK 区写 [X,Y,D]（YXD 也不排），数据在结果块之前，结果块后置触发；FGOF 越界 2008") {
    AlignEngineRig rig;
    rig.ws.comm.bOrderYxd = true;   // 20261005 ZJH YXD：BK 区照样不交换（K-19）
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.precision.dX = 0.011;
        p.precision.dY = 0.022;
        p.precision.dD = 0.033;
        p.baseOffset = OffsetEntry{0.1, 0.2, 0.3};
        p.arrOffset[4] = OffsetEntry{-0.5, 0.25, 0.125};
    }));
    startRig(rig);
    PlcReply r = rig.runCommand(14);   // 20261005 ZJH FGAL
    CHECK(r.nCode == 14);
    CHECK(r.nR == 0);
    CHECK(r.vecBackup == std::vector<std::int32_t>{11, 22, 33});
    const std::vector<BvMemoryIo::Op> w = writesOf(r);
    REQUIRE(w.size() == 4);
    CHECK(w[1].nAddr == kB + 72);      // 20261005 ZJH BK → 结果 → 触发
    CHECK(w[2].nAddr == kB + 52);
    CHECK(w[3].nAddr == kB + 50);
    r = rig.runCommand(18, {0});       // 20261005 ZJH FGOF 基础补偿
    CHECK(r.nR == 0);
    CHECK(r.vecBackup == std::vector<std::int32_t>{100, 200, 300});
    r = rig.runCommand(18, {5});       // 20261005 ZJH 第 5 组（下标 4）
    CHECK(r.vecBackup == std::vector<std::int32_t>{-500, 250, 125});
    r = rig.runCommand(18, {27});      // 20261005 ZJH 越界
    CHECK(r.nR == -1);
    CHECK(r.vecBackup == std::vector<std::int32_t>{0, 0, 0});
    CHECK(rig.status().eLastError == AlignErrCode::AlignOffsetIndexErr);
    r = rig.runCommand(67);            // 20261005 ZJH FGPO：没对过位 = 0，恒成功
    CHECK(r.nCode == 67);
    CHECK(r.nR == 0);
    CHECK(r.vecBackup == std::vector<std::int32_t>{0, 0, 0});
}

TEST_CASE("S-CMD-12 FALL 读 B+22 设精度、不落盘，FSSV 才落盘；非正值 8002；读备用轴位失败回失败（X-56 修）") {
    AlignEngineRig rig;
    startRig(rig);
    rig.plcBackupAxis(0.005, 0.006, 0.007);
    PlcReply r = rig.runCommand(15);   // 20261005 ZJH FALL
    CHECK(r.nCode == 15);
    CHECK(r.nR == 0);
    CHECK(r.readsAt(kB + 22) == 1);    // 20261005 ZJH 读备用轴位
    r = rig.runCommand(14);            // 20261005 ZJH FGAL 读回内存值
    CHECK(r.vecBackup == std::vector<std::int32_t>{5, 6, 7});
    CHECK(rig.store->products()->product(0)->precision.dX == doctest::Approx(0.01));   // 20261005 ZJH 盘上没变
    r = rig.runCommand(7, {0});        // 20261005 ZJH FSSV 当前品种
    CHECK(r.nCode == 7);
    CHECK(r.nR == 0);
    CHECK(rig.store->products()->product(0)->precision.dX == doctest::Approx(0.005));  // 20261005 ZJH 落盘了
    rig.plcBackupAxis(0.005, -0.001, 0.007);
    r = rig.runCommand(15);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::AlignPrecisionIsNegative);
    // 20261005 ZJH 读备用轴位失败：本条第 3 笔操作（轮询读、清零写之后）超时
    r = rig.runCommand(15, {}, {}, 5000, [](BvMemoryIo& m) { m.failOp(2, BvIoError::Timeout); });
    CHECK(r.bTriggered);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::SetAlignOffSetFail);
    r = rig.runCommand(7, {9});        // 20261005 ZJH FSSV 越界
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

TEST_CASE("S-CMD-12 FGAC 回 [16, 0, 次数]；FALC 1..50 只改内存，越界回失败（X-57 修）") {
    AlignEngineRig rig;
    startRig(rig);
    PlcReply r = rig.runCommand(16);
    CHECK(r.nCode == 16);
    CHECK(r.nR == 0);
    CHECK(r.vecExtra[0] == 1);         // 20261005 ZJH 缺省 M=1
    r = rig.runCommand(17, {7});       // 20261005 ZJH FALC 7（原值，不减 1）
    CHECK(r.nR == 0);
    CHECK(rig.runCommand(16).vecExtra[0] == 7);
    CHECK(rig.store->products()->product(0)->precision.nMaxTimes == 1);   // 20261005 ZJH 不落盘
    r = rig.runCommand(17, {0});
    CHECK(r.bTriggered);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::SetAlignerMaxTimeFail);
    CHECK(rig.runCommand(17, {51}).nR == -1);
    CHECK(rig.runCommand(17, {50}).nR == 0);
    CHECK(rig.runCommand(16).vecExtra[0] == 50);
}

TEST_CASE("S-CMD-12 FOFS 读 B+22 写补偿并落盘（连同 FALL 的内存改动）、−1 写基础补偿；超上限 8005") {
    AlignEngineRig rig;
    startRig(rig);
    rig.plcBackupAxis(0.3, -0.4, 0.2);
    PlcReply r = rig.runCommand(19, {3});   // 20261005 ZJH FOFS 第 3 组（下标 2）
    CHECK(r.nCode == 19);
    CHECK(r.nR == 0);
    const OffsetEntry e = rig.store->products()->product(0)->arrOffset[2];
    CHECK(e.dX == doctest::Approx(0.3));
    CHECK(e.dY == doctest::Approx(-0.4));
    CHECK(e.dD == doctest::Approx(0.2));
    CHECK(rig.runCommand(18, {3}).vecBackup == std::vector<std::int32_t>{300, -400, 200});
    REQUIRE(rig.runCommand(19, {0}).nR == 0);   // 20261005 ZJH 基础补偿
    CHECK(rig.store->products()->product(0)->baseOffset.dY == doctest::Approx(-0.4));
    rig.plcBackupAxis(1.5, 0.0, 0.0);
    r = rig.runCommand(19, {1});
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::BeyondAlignOffSetRange);
    CHECK(rig.store->products()->product(0)->arrOffset[0].dX == doctest::Approx(0.0));   // 20261005 ZJH 没写
    rig.plcBackupAxis(0.002, 0.002, 0.002);
    REQUIRE(rig.runCommand(15).nR == 0);        // 20261005 ZJH FALL（只改内存）
    rig.plcBackupAxis(0.1, 0.1, 0.1);
    REQUIRE(rig.runCommand(19, {1}).nR == 0);   // 20261005 ZJH FOFS 整份落盘
    CHECK(rig.store->products()->product(0)->precision.dX == doctest::Approx(0.002));
    CHECK(rig.store->products()->product(0)->arrOffset[0].dX == doctest::Approx(0.1));
}

// ============================================================================
// 20261005 ZJH 拍照族（S-SNP）
// ============================================================================

TEST_CASE("S-SNP-07 03-AC-12 FTGT 成功：目标结果槽与轴位槽更新、目标已拍好、SearchData 落盘、回 [20, 0] 与触发") {
    AlignEngineRig rig;
    rig.port.setStation(QStringLiteral("S0"), stationAt(111.5, 222.25, 1.5));
    rig.port.setStation(QStringLiteral("S1"), stationAt(333.0, 444.0, -2.0));
    rig.plcCurrentAxis(10.0, 20.0, 0.5);
    startRig(rig);
    const PlcReply r = rig.runCommand(20, {5});   // 20261005 ZJH 码 4 = 全部位置
    CHECK(r.bTriggered);
    CHECK(r.nCode == 20);
    CHECK(r.nR == 0);
    CHECK(r.readsAt(kB + 14) == 1);               // 20261005 ZJH 分体：读当前轴位一次
    const AlignEngineStatus s = rig.status();
    CHECK(s.bTargetSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    CHECK(s.vecTarget[0].dX == doctest::Approx(111.5));
    CHECK(s.vecTarget[0].dY == doctest::Approx(222.25));
    CHECK(s.vecTarget[0].dAngle == doctest::Approx(1.5));
    CHECK(s.vecTarget[1].dX == doctest::Approx(333.0));
    CHECK(s.vecTarget[0].axis.dX == doctest::Approx(10.0));
    CHECK(s.vecTarget[1].axis.dD == doctest::Approx(0.5));
    const std::shared_ptr<const AlignSearchData> pDisk = rig.store->searchData(0);
    REQUIRE(pDisk);
    REQUIRE(pDisk->vecTarget.size() == 2);
    CHECK(pDisk->vecTarget[1].bValid);
    CHECK(pDisk->vecTarget[1].axisPlatform.dY == doctest::Approx(20.0));
    const QVector<FakePositionPort::Call> calls = rig.port.calls();
    REQUIRE(calls.size() == 1);
    REQUIRE(calls[0].vecReq.size() == 2);
    CHECK(calls[0].vecReq[0].strStation == QStringLiteral("S0"));
    CHECK(calls[0].vecReq[0].strMarkNode == QStringLiteral("T"));
    CHECK(calls[0].vecReq[0].nCandStart == 0);
    CHECK(calls[0].vecReq[0].nCandEnd == 0);      // 20261005 ZJH 候补开关全关：只用模板 0
}

TEST_CASE("S-SNP-06 03-AC-13 FTGT 失败也覆盖：成功过的位置置 NG、XYθ 清 0、辅助点保留、模板号 = 区间起点，照样落盘") {
    AlignEngineRig rig;
    startRig(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    FakePositionPort::Station st = stationAt(50.0, 60.0);
    st.arrCand[0].bFound = false;
    st.arrCand[0].arrAux[0] = PosAux{7.0, 8.0, 9.0};
    rig.port.setStation(QStringLiteral("S1"), st);
    const PlcReply r = rig.runCommand(20, {5});
    CHECK(r.nR == -1);
    const AlignEngineStatus s = rig.status();
    CHECK_FALSE(s.bTargetSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    CHECK_FALSE(s.vecTarget[1].bValid);
    CHECK(s.vecTarget[1].dX == doctest::Approx(0.0));
    CHECK(s.vecTarget[1].dY == doctest::Approx(0.0));
    CHECK(s.vecTarget[1].nCandidate == 0);
    CHECK(s.eLastError == AlignErrCode::SearchToolSearchFailed);
    CHECK(s.vecLastErrorPositions == QVector<int>{1});
    const std::shared_ptr<const AlignSearchData> pDisk = rig.store->searchData(0);
    REQUIRE(pDisk);
    CHECK_FALSE(pDisk->vecTarget[1].bValid);
    CHECK(pDisk->vecTarget[1].coord.arrAux[0].dX == doctest::Approx(7.0));   // 20261005 ZJH 末模板辅助点
}

TEST_CASE("S-SNP-02 03-AC-16 目标侧取轴位：TargetPosSame 复用缓存不读 PLC（缓存为空失败）；合帧直接用指令里的轴值") {
    SUBCASE("TargetPosSame 缓存为空") {
        AlignEngineRig rig;
        rig.ws.options.bTargetPosSame = true;
        startRig(rig);
        const PlcReply r = rig.runCommand(20, {1});
        CHECK(r.nR == -1);
        CHECK(r.readsAt(kB + 14) == 0);
        CHECK(rig.status().eLastError == AlignErrCode::CommGetAxisPosIsNull);
    }
    SUBCASE("TargetPosSame 复用首位置缓存") {
        AlignEngineRig rig;
        rig.ws.options.bTargetPosSame = true;
        seedSearchAxes(rig, {Axis3{5.0, 6.0, 7.0}, Axis3{8.0, 9.0, 1.0}}, {});
        startRig(rig);
        const PlcReply r = rig.runCommand(20, {2});   // 20261005 ZJH 位置 1
        CHECK(r.nR == 0);
        CHECK(r.readsAt(kB + 14) == 0);
        CHECK(rig.status().vecTarget[1].axis.dX == doctest::Approx(8.0));
    }
    SUBCASE("合帧用指令自带轴位") {
        AlignEngineRig rig;
        rig.ws.comm.bCombined = true;
        startRig(rig);
        const PlcReply r = rig.runCommand(20, {1}, {1000, 2000, 3000});
        CHECK(r.readsAt(kB + 14) == 0);
        const AlignEngineStatus s = rig.status();
        CHECK(s.vecTarget[0].axis.dX == doctest::Approx(1.0));
        CHECK(s.vecTarget[0].axis.dY == doctest::Approx(2.0));
        CHECK(s.vecTarget[0].axis.dD == doctest::Approx(3.0));
    }
}

TEST_CASE("S-SNP-02 对象侧取轴位：ObjectPosSame 复用首位置的 Temp 槽、否则读 B+14") {
    SUBCASE("ObjectPosSame") {
        AlignEngineRig rig;
        rig.ws.options.bObjectPosSame = true;
        seedSearchAxes(rig, {}, {Axis3{1.0, 1.0, 1.0}, Axis3{4.0, 5.0, 6.0}});
        startRig(rig);
        const PlcReply r = rig.runCommand(25, {2});   // 20261005 ZJH FOBJ 位置 1
        CHECK(r.nR == 0);
        CHECK(r.readsAt(kB + 14) == 0);
        CHECK(rig.status().vecObject[1].axis.dY == doctest::Approx(5.0));
    }
    SUBCASE("读 PLC") {
        AlignEngineRig rig;
        rig.plcCurrentAxis(-3.0, 4.5, 0.25);
        startRig(rig);
        const PlcReply r = rig.runCommand(25, {1});
        CHECK(r.nR == 0);
        CHECK(r.readsAt(kB + 14) == 1);
        CHECK(rig.status().vecObject[0].axis.dX == doctest::Approx(-3.0));
        CHECK(rig.status().bObjectSucceed);   // 20261005 ZJH 「已拍好」旗 = 这条拍照入口的返回值（不是「全部位置 OK」）
    }
}

TEST_CASE("S-SNP-03 拍照延时在读轴之后、采图之前：目标用 SearchDelayTime，非自动对位的对象用延时 1") {
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.nTargetSearchDelayMs = 120;
        p.nObjectSearchDelayMs = 80;
        p.nObjectSearchDelay2Ms = 2000;   // 20261005 ZJH 延时 2 取得很大：误用它时与延时 1 拉开一个数量级，满载也分得清
        p.bObjectSearchDelay2Enable = true;
    }));
    std::atomic<qint64> nReadUs{0};
    rig.io.with([&](BvMemoryIo& m) {
        m.setReadHook([&](BvMemoryIo&, int nAddr, int) {
            if (nAddr == kB + 14) nReadUs.store(quartz::foundation::nowUs());
        });
        return 0;
    });
    startRig(rig);
    REQUIRE(rig.runCommand(20, {1}).nR == 0);
    QVector<FakePositionPort::Call> calls = rig.port.calls();
    REQUIRE(!calls.isEmpty());
    CHECK(calls.back().nTsUs - nReadUs.load() >= 115000);   // 20261005 ZJH ≥ 120 ms（留 5 ms 计时余量）
    REQUIRE(rig.runCommand(25, {1}).nR == 0);
    calls = rig.port.calls();
    const qint64 nGap = calls.back().nTsUs - nReadUs.load();
    CHECK(nGap >= 75000);    // 20261005 ZJH 延时 1 = 80 ms
    CHECK(nGap < 1500000);   // 20261005 ZJH 不是延时 2（2000 ms）
}

TEST_CASE("S-SNP-04 03-AC-14 候补：FTGT 系统开关关只用模板 0；FTGC P2=10 从上次成功模板开始；成对同步同号、第一组全成功即停；不同步每位置 [S,4]") {
    SUBCASE("FTGT 系统开关关") {
        AlignEngineRig rig;
        rig.ws.options.bSearchCandidate = false;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.target.bCandidateEnable = true; p.target.arrCandidateValid[1] = true; }));
        FakePositionPort::Station st;
        st.arrCand[0].bFound = false;   // 20261005 ZJH 模板 0 找不到、模板 1 找得到
        rig.port.setStation(QStringLiteral("S0"), st);
        startRig(rig);
        CHECK(rig.runCommand(20, {1}).nR == -1);
        const QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 1);
        CHECK(calls[0].vecReq[0].nCandEnd == 0);
    }
    SUBCASE("FTGC P2=10 从上次成功模板开始") {
        AlignEngineRig rig;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.target.bCandidateEnable = true;
            for (bool& b : p.target.arrCandidateValid) b = true;
        }));
        FakePositionPort::Station st;
        st.arrCand[0].bFound = false;
        st.arrCand[1].bFound = false;
        st.arrCand[2].dX = 77.0;        // 20261005 ZJH 模板 2 找到
        rig.port.setStation(QStringLiteral("S0"), st);
        startRig(rig);
        REQUIRE(rig.runCommand(21, {1, 1}).nR == 0);   // 20261005 ZJH 起点 0：试到 2 成功
        CHECK(rig.status().vecTarget[0].nCandidate == 2);
        CHECK(rig.status().vecTarget[0].dX == doctest::Approx(77.0));
        rig.port.clearRecords();
        REQUIRE(rig.runCommand(21, {1, 10}).nR == 0);  // 20261005 ZJH P2=10：从上次成功的 2 开始
        const QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 1);
        CHECK(calls[0].vecReq[0].nCandStart == 2);
        CHECK(calls[0].vecReq[0].nCandEnd == 4);
    }
    SUBCASE("成对同步") {
        AlignEngineRig rig;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.target.bCandidateEnable = true;
            p.target.bCandidateSync = true;
            p.target.arrCandidateValid[1] = true;
            p.target.arrCandidateValid[2] = true;   // 20261005 ZJH 候补 2 也启用：j=1 全成功后若不停，会多拍一帧、模板号被改成 2
        }));
        FakePositionPort::Station st1;
        st1.arrCand[0].bFound = false;   // 20261005 ZJH 位置 1 只有模板 1 找得到
        rig.port.setStation(QStringLiteral("S1"), st1);
        startRig(rig);
        REQUIRE(rig.runCommand(21, {5, 1}).nR == 0);
        const QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 2);                       // 20261005 ZJH j=0 不全成功 → j=1 全成功即停
        CHECK(calls[1].vecReq[0].nCandStart == 1);
        CHECK(calls[1].vecReq[1].nCandStart == 1);
        CHECK(calls[1].vecReq[1].nCandEnd == 1);
        CHECK(rig.status().vecTarget[0].nCandidate == 1);   // 20261005 ZJH 同号
        CHECK(rig.status().vecTarget[1].nCandidate == 1);
    }
    SUBCASE("不同步") {
        AlignEngineRig rig;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.target.bCandidateEnable = true; p.target.arrCandidateValid[1] = true; }));
        startRig(rig);
        REQUIRE(rig.runCommand(21, {5, 2}).nR == 0);   // 20261005 ZJH 起点 1
        const QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 1);
        CHECK(calls[0].vecReq[0].nCandStart == 1);
        CHECK(calls[0].vecReq[0].nCandEnd == 4);
        CHECK(calls[0].vecReq[1].nCandStart == 1);
    }
}

TEST_CASE("S-SNP-05 03-AC-15 重试：SearchTimes=2 时最多采图 3 次，成功即停") {
    AlignEngineRig rig;
    rig.ws.options.bSearchRetry = true;
    rig.ws.options.nSearchTimes = 2;
    startRig(rig);
    rig.port.setFailSearches(5);
    CHECK(rig.runCommand(20, {1}).nR == -1);
    CHECK(rig.port.calls().size() == 3);
    rig.port.clearRecords();
    rig.port.setFailSearches(1);
    CHECK(rig.runCommand(20, {1}).nR == 0);
    CHECK(rig.port.calls().size() == 2);
}

TEST_CASE("S-SNP-08 03-AC-17 FCNT（N=2 单相机）目标 0=(⌊W/2⌋,⌊H/2⌋)、1=(W,⌊H/2⌋)；FCNO 把对象设成 (⌊W/2⌋,⌊H/2⌋,0)") {
    AlignEngineRig rig;
    rig.ws.nCameraNum = 1;
    FakePositionPort::Station st = stationAt(10.0, 20.0);
    st.nWidth = 2448;
    st.nHeight = 2047;   // 20261005 ZJH 奇数：⌊H/2⌋ = 1023
    rig.port.setStation(QStringLiteral("S0"), st);
    rig.port.setStation(QStringLiteral("S1"), st);
    startRig(rig);
    PlcReply r = rig.runCommand(51, {5});   // 20261005 ZJH FCNT 全部位置
    CHECK(r.nCode == 51);
    CHECK(r.nR == 0);
    AlignEngineStatus s = rig.status();
    CHECK(s.bObjectSucceed);
    CHECK(s.bTargetSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].dX == doctest::Approx(1224.0));
    CHECK(s.vecTarget[0].dY == doctest::Approx(1023.0));
    CHECK(s.vecTarget[1].dX == doctest::Approx(2448.0));
    CHECK(s.vecTarget[1].dY == doctest::Approx(1023.0));
    CHECK(s.vecObject[0].dX == doctest::Approx(10.0));
    r = rig.runCommand(83, {1});            // 20261005 ZJH FCNO 位置 0
    CHECK(r.nCode == 83);
    CHECK(r.nR == 0);
    s = rig.status();
    CHECK(s.vecObject[0].bValid);
    CHECK(s.vecObject[0].dX == doctest::Approx(1224.0));
    CHECK(s.vecObject[0].dY == doctest::Approx(1023.0));
    CHECK(s.vecObject[0].dAngle == doctest::Approx(0.0));
    CHECK(s.vecTarget[0].dX == doctest::Approx(10.0));
}

TEST_CASE("S-SNP-08 FCNT 单位置、目标对象分离：目标十字在目标相机（p+N/2）的图像中心，轴位也写那个槽") {
    AlignEngineRig rig(2, true);
    FakePositionPort::Station stTarget;
    stTarget.nWidth = 1000;
    stTarget.nHeight = 801;
    rig.port.setStation(QStringLiteral("S1"), stTarget);
    rig.plcCurrentAxis(2.0, 3.0, 0.0);
    startRig(rig);
    REQUIRE(rig.runCommand(51, {1}).nR == 0);   // 20261005 ZJH 码 0：对象位置 0、目标位置 1
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[1].bValid);
    CHECK(s.vecTarget[1].dX == doctest::Approx(500.0));
    CHECK(s.vecTarget[1].dY == doctest::Approx(400.0));
    CHECK(s.vecTarget[1].axis.dX == doctest::Approx(2.0));
    CHECK(lastCallPositions(rig.port) == std::vector<int>{0});   // 20261005 ZJH 只拍对象位置 0
}

TEST_CASE("S-SNP-09 测试旗改显式参数：PLC 顶层指令一律回复——FTGC 入口预检失败回 FTGC 失败（X-26 / X-56 修）") {
    AlignEngineRig rig;
    FakePositionPort::Station st;
    st.bReady = false;   // 20261005 ZJH 相机没在采集
    rig.port.setStation(QStringLiteral("S1"), st);
    startRig(rig);
    PlcReply r = rig.runCommand(21, {1, 1});
    CHECK(r.bTriggered);
    CHECK(r.nCode == 21);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CameraNotGrab);
    CHECK(rig.port.calls().isEmpty());   // 20261005 ZJH 没拍
    rig.port.setStation(QStringLiteral("S1"), FakePositionPort::Station());
    rig.engine->stop();
    rig.ws.vecPositions[1].target.strNode.clear();   // 20261005 ZJH 位置 1 没有目标节点
    rig.engine.reset();
    startRig(rig);
    r = rig.runCommand(20, {2});
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchToolInvalid);
}

TEST_CASE("S-SNP-10 SearchData 重启后恢复：FTGT 成功后换一个引擎实例再起，目标仍已拍好") {
    AlignEngineRig rig;
    rig.port.setStation(QStringLiteral("S0"), stationAt(12.0, 34.0));
    startRig(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    rig.engine->stop(true);
    rig.engine.reset();
    QString strErr;
    REQUIRE(rig.store->load(&strErr));   // 20261005 ZJH 重启：重新加载
    startRig(rig);
    const AlignEngineStatus s = rig.status();
    CHECK(s.bTargetSucceed);
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].dX == doctest::Approx(12.0));
    CHECK(rig.runCommand(25, {5}).nR == 0);   // 20261005 ZJH 只拍对象
    CHECK(rig.status().bObjectSucceed);
}

TEST_CASE("S-REG-07 03-AC-10 拍完即对位码：P4=0 / 100 只回 R；P4=5 走对位分支（只拍了一个目标位置：对位前检查不过，回失败并照样带轴位）；选项关时一律不对位") {
    SUBCASE("选项开") {
        AlignEngineRig rig;
        rig.ws.options.bAlignAfterSearch = true;
        startRig(rig);
        CHECK(rig.runCommand(20, {1, 0, 0, 0}).nR == 0);
        CHECK(rig.runCommand(20, {1, 0, 0, 100}).nR == 0);
        const PlcReply r = rig.runCommand(20, {1, 0, 0, 5});
        CHECK(r.bTriggered);
        CHECK(r.nR == -1);
        const std::vector<BvMemoryIo::Op> w = writesOf(r);
        REQUIRE(w.size() == 4);
        CHECK(w[1].nAddr == kB + 64);       // 20261005 ZJH 分体：轴位 → 结果 → 触发（S-HSK-10 失败照样带轴）
        CHECK(w[2].nAddr == kB + 52);
        CHECK(w[3].nAddr == kB + 50);
        // 20261005 ZJH C 阶段：拍完即对位真的走对位——位置 1 的目标没拍过，「目标未全 OK」报 7000（B 阶段这里是 9101 的桩）
        CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
        CHECK_FALSE(rig.status().bTargetSucceed);
        const PlcReply rc = rig.runCommand(21, {1, 1, 0, 0, 105});   // 20261005 ZJH FTGC 的 P5
        CHECK(rc.nCode == 21);
        CHECK(rc.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
    }
    SUBCASE("选项关") {
        AlignEngineRig rig;
        startRig(rig);
        const PlcReply r = rig.runCommand(20, {1, 0, 0, 5});
        CHECK(r.nR == 0);
        CHECK(writesOf(r).size() == 3);
    }
}

TEST_CASE("S-REG-06 03-AC-11 位置码（分离 N=4）：FTGT P1=12 拍后半、P1=259 拍 {0,1}、P1=260 拍 {2}；不支持的码不回复") {
    AlignEngineRig rig(4, true);
    startRig(rig);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);
    CHECK(lastCallPositions(rig.port) == std::vector<int>{2, 3});
    REQUIRE(rig.runCommand(20, {259}).nR == 0);
    CHECK(lastCallPositions(rig.port) == std::vector<int>{0, 1});
    REQUIRE(rig.runCommand(20, {260}).nR == 0);
    CHECK(lastCallPositions(rig.port) == std::vector<int>{2});
    const PlcReply r = rig.runCommand(20, {7});   // 20261005 ZJH 码 6 不支持
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

// ============================================================================
// 20261005 ZJH 运行时（S-RT）
// ============================================================================

TEST_CASE("S-RT-02 S-MV-06 停止运行打断取图等待：3 s 内停下，在途指令不回复") {
    AlignEngineRig rig;
    rig.port.setBlockUntilStop(true);
    startRig(rig);
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB, {1, 20, 1, 0, 0, 0, 0});   // 20261005 ZJH FTGT 位置 0
        return 0;
    });
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.port.blocking(); }, 3000));
    QElapsedTimer t;
    t.start();
    rig.engine->stop();
    CHECK(t.elapsed() < 3000);
    const AlignEngineStatus s = rig.status();
    CHECK_FALSE(s.bRunning);
    CHECK(s.eLastError == AlignErrCode::EngineStopped);
    CHECK_FALSE(s.bLastReplied);
    CHECK(rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 50, 1)[0]; }) == 0);   // 20261005 ZJH 没置视觉触发
}

TEST_CASE("S-RT-04 S-HSK-11 取图超时：内部错误 3001 并列出未到图位置，PLC 只收到 R=−1，结果槽不动") {
    AlignEngineRig rig;
    FakePositionPort::Station st;
    st.eSnap = PosSnapStatus::Timeout;
    rig.port.setStation(QStringLiteral("S1"), st);
    startRig(rig);
    const PlcReply r = rig.runCommand(20, {5});
    CHECK(r.nCode == 20);
    CHECK(r.nR == -1);   // 20261005 ZJH 不是 3001
    const AlignEngineStatus s = rig.status();
    CHECK(s.eLastError == AlignErrCode::CameraGrabTimeOut);
    CHECK(s.vecLastErrorPositions == QVector<int>{1});
    CHECK_FALSE(s.vecTarget[0].bValid);   // 20261005 ZJH 采图失败不写结果槽
    const QVector<FakePositionPort::Call> calls = rig.port.calls();
    REQUIRE(calls.size() == 1);
    CHECK(calls[0].nTimeoutMs == rig.opts.nSnapTimeoutMs);
}

TEST_CASE("S-RT-05 按（位置, 候补）切曝光：FTGC 用起始候补的表值、关的项回到基准、Gamma 随请求；P2=0 不切；切换失败只报警") {
    SUBCASE("开") {
        AlignEngineRig rig;
        rig.ws.options.bSearchShutter = true;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.target.bCandidateEnable = true;
            p.target.arrCandidateValid[2] = true;   // 20261005 ZJH 候补 2 启用（区间 [2,4] 里至少有一个能试）
            AlignSearchShutter sh2;
            sh2.bShutterEnable = true;
            sh2.dShutterMs = 3.0;
            sh2.bGammaEnable = true;
            sh2.dGamma = 0.8;
            p.target.vecShutters[0][2] = sh2;
            AlignSearchShutter sh0;
            sh0.bShutterEnable = true;
            sh0.dShutterMs = 1.0;
            p.target.vecShutters[0][0] = sh0;
        }));
        startRig(rig);
        rig.port.clearRecords();
        REQUIRE(rig.runCommand(21, {1, 3}).nR == 0);   // 20261005 ZJH 起始候补 2
        QVector<PosExposure> vecExp = rig.port.exposures();
        REQUIRE(vecExp.size() == 1);
        CHECK(vecExp[0].strStation == QStringLiteral("S0"));
        CHECK(vecExp[0].bShutter);
        CHECK(vecExp[0].dShutterMs == doctest::Approx(3.0));
        CHECK_FALSE(vecExp[0].bGain);                   // 20261005 ZJH 增益开关关：回到基准
        CHECK_FALSE(vecExp[0].bBaseline);
        QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 1);
        REQUIRE(calls[0].vecReq[0].optGamma.has_value());
        CHECK(*calls[0].vecReq[0].optGamma == doctest::Approx(0.8));
        CHECK(calls[0].nTimeoutMs == rig.opts.nSnapTimeoutGammaMs);   // 20261005 ZJH 有 Gamma：T1 = 5000
        rig.port.clearRecords();
        REQUIRE(rig.runCommand(20, {1}).nR == 0);      // 20261005 ZJH FTGT：候补 0
        vecExp = rig.port.exposures();
        REQUIRE(vecExp.size() == 1);
        CHECK(vecExp[0].dShutterMs == doctest::Approx(1.0));
        calls = rig.port.calls();
        CHECK_FALSE(calls[0].vecReq[0].optGamma.has_value());
        rig.port.clearRecords();
        REQUIRE(rig.runCommand(21, {1, 0}).nR == 0);   // 20261005 ZJH P2=0：BV 报 3010 不切
        CHECK(rig.port.exposures().isEmpty());
        FakePositionPort::Station st;
        st.bExposureOk = false;
        rig.port.setStation(QStringLiteral("S0"), st);
        CHECK(rig.runCommand(20, {1}).nR == 0);        // 20261005 ZJH 切换失败只报警、不中止
    }
    SUBCASE("关") {
        AlignEngineRig rig;
        startRig(rig);
        rig.port.clearRecords();
        REQUIRE(rig.runCommand(21, {1, 3}).nR == 0);
        CHECK(rig.port.exposures().isEmpty());
    }
}

TEST_CASE("S-RT-05 QZ-23 切曝光后丢一帧（选项，缺省关 = 同 BV）：只对切成功的位置、只在这条指令的第一次采图") {
    SUBCASE("缺省关") {
        AlignEngineRig rig;
        rig.ws.options.bSearchShutter = true;
        startRig(rig);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        const QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 1);
        CHECK_FALSE(calls[0].vecReq[0].bDropFirstFrame);
        CHECK_FALSE(calls[0].vecReq[1].bDropFirstFrame);
    }
    SUBCASE("开") {
        AlignEngineRig rig;
        rig.ws.options.bSearchShutter = true;
        rig.ws.options.bSearchRetry = true;
        rig.ws.options.nSearchTimes = 1;
        rig.opts.bDropFrameAfterExposureSwitch = true;
        startRig(rig);
        rig.port.setFailSearches(1);                     // 20261005 ZJH 第一次找不到 → 重拍一次
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        QVector<FakePositionPort::Call> calls = rig.port.calls();
        REQUIRE(calls.size() == 2);
        CHECK(calls[0].vecReq[0].bDropFirstFrame);       // 20261005 ZJH 切过曝光后的第一次采图丢一帧
        CHECK(calls[0].vecReq[1].bDropFirstFrame);
        CHECK_FALSE(calls[1].vecReq[0].bDropFirstFrame);  // 20261005 ZJH 重拍不再丢
        FakePositionPort::Station st;
        st.bExposureOk = false;                          // 20261005 ZJH 位置 1 切曝光失败
        rig.port.setStation(QStringLiteral("S1"), st);
        rig.port.clearRecords();
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        calls = rig.port.calls();
        REQUIRE(calls.size() == 1);
        CHECK(calls[0].vecReq[0].bDropFirstFrame);
        CHECK_FALSE(calls[0].vecReq[1].bDropFirstFrame);  // 20261005 ZJH 没切成功的位置不丢
    }
}

TEST_CASE("03-AC-03 S-HSK-04 合帧：FTGT 结果在 B+50 一帧写 [1, 20, 0]；FCNT 结果块不看合帧开关，分体写再补触发") {
    AlignEngineRig rig;
    rig.ws.comm.bCombined = true;
    startRig(rig);
    PlcReply r = rig.runCommand(20, {1}, {1000, 2000, 0});
    std::vector<BvMemoryIo::Op> w = writesOf(r);
    REQUIRE(w.size() == 2);
    CHECK(w[1].nAddr == kB + 50);
    CHECK(dwords(w[1].vecWords) == std::vector<std::int32_t>{1, 20, 0});
    r = rig.runCommand(51, {1}, {1000, 2000, 0});
    w = writesOf(r);
    REQUIRE(w.size() == 3);
    CHECK(w[1].nAddr == kB + 52);
    CHECK(dwords(w[1].vecWords) == std::vector<std::int32_t>{51, 0});
    CHECK(w[2].nAddr == kB + 50);
}

// ============================================================================
// 20261006 ZJH P1-4 评审修正：FSSV 大小品种、指令前后成对日志、急停打断切曝光
// ============================================================================

TEST_CASE("S-CMD-12 评审 F3 FSSV 大小品种：P1 / P2 先按 GetProductIndex(P1−1, P2−1) 换成全局品种号再存；大 / 小品种号越界按 −1 = 当前品种（照 BV）") {
    AlignEngineRig rig;
    rig.ws.bProductFaChd = true;    // 20261006 ZJH 大小品种模式
    rig.sys.nMaxFaJobNums = 2;      // 20261006 ZJH 2 个大品种
    rig.sys.nMaxChildJobNums = 3;   // 20261006 ZJH 每个 3 个小品种：全局 6 个
    REQUIRE(rig.prepareStore());
    QString strErr;
    // 20261006 ZJH 大品种 f 的小品种 c = 全局 3f + c（Jobs.xml FaJob<i>.ChdJob<j>）
    REQUIRE_MESSAGE(rig.store->editProducts([](AlignProductTable* pT, QString*) {
        pT->vecFamilies.clear();
        for (int f = 0; f < 2; ++f) {
            AlignProductFamily fam;                               // 20261006 ZJH 一个大品种
            fam.strName = QStringLiteral("Fa%1").arg(f + 1);
            for (int c = 0; c < 3; ++c) {
                fam.vecChildren << (3 * f + c);                   // 20261006 ZJH 全局号
                fam.lstChildNames << QStringLiteral("Chd%1").arg(c + 1);
            }
            pT->vecFamilies << fam;
        }
        return true;
    }, &strErr), strErr.toStdString());
    startRig(rig);
    REQUIRE(rig.runCommand(5, {2, 2}).nR == 0);   // 20261006 ZJH FSPC 大 2 小 2 → 全局 4
    REQUIRE(rig.status().nCurrentProduct == 4);
    rig.plcBackupAxis(0.004, 0.005, 0.006);
    REQUIRE(rig.runCommand(15).nR == 0);          // 20261006 ZJH FALL：只改内存（全局品种 4）
    PlcReply r = rig.runCommand(7, {2, 2});       // 20261006 ZJH FSSV 大 2 小 2 → 全局 4
    CHECK(r.nCode == 7);
    CHECK(r.nR == 0);
    CHECK(rig.store->products()->product(4)->precision.dX == doctest::Approx(0.004));   // 20261006 ZJH 落到全局品种 4
    CHECK(rig.store->products()->product(1)->precision.dX == doctest::Approx(0.01));    // 20261006 ZJH 不是把 P1−1 = 1 当全局号（原来的错）
    // 20261006 ZJH 大品种号越界：GetProductIndex 回 −1 → 存当前品种（照 BV，不回失败）
    rig.plcBackupAxis(0.007, 0.008, 0.009);
    REQUIRE(rig.runCommand(15).nR == 0);
    r = rig.runCommand(7, {9, 1});
    CHECK(r.nR == 0);
    CHECK(rig.store->products()->product(4)->precision.dX == doctest::Approx(0.007));
}

TEST_CASE("03-AC-44 S-LOG-01 每条指令前后成对写「+指令[名]:开始执行」「-指令[名]:执行结束 耗时:x.xxxms」（三位小数），+ 在 − 之前") {
    AlignEngineRig rig;
    startRig(rig);
    REQUIRE(rig.runCommand(1).bDone);   // 20261006 ZJH FRST
    const QStringList lst = rig.status().lstRecentLog;   // 20261006 ZJH 最近日志（每行前面是 HH:mm:ss.zzz）
    int nBegin = -1;   // 20261006 ZJH 「+指令」那一行
    int nEnd = -1;     // 20261006 ZJH 「-指令」那一行
    const QRegularExpression reEnd(QStringLiteral("-指令\\[FRST\\]:执行结束 耗时:\\d+\\.\\d{3}ms$"));   // 20261006 ZJH BV 的 %.3f
    for (int i = 0; i < lst.size(); ++i) {
        if (lst[i].endsWith(QStringLiteral("+指令[FRST]:开始执行"))) nBegin = i;   // 20261006 ZJH 记下（取最后一次）
        if (reEnd.match(lst[i]).hasMatch()) nEnd = i;
    }
    INFO(lst.join(QLatin1Char('\n')).toStdString());
    REQUIRE(nBegin >= 0);
    REQUIRE(nEnd >= 0);
    CHECK(nBegin < nEnd);
    // 20261006 ZJH 未知指令同样成对（表外码记 UNKNOWN）
    REQUIRE(rig.runCommand(230).bDone);
    const QStringList lst2 = rig.status().lstRecentLog;
    bool bUnknownBegin = false;   // 20261006 ZJH 有没有 +指令[UNKNOWN]
    bool bUnknownEnd = false;     // 20261006 ZJH 有没有 -指令[UNKNOWN]
    for (const QString& line : lst2) {
        if (line.endsWith(QStringLiteral("+指令[UNKNOWN]:开始执行"))) bUnknownBegin = true;
        if (line.contains(QStringLiteral("-指令[UNKNOWN]:执行结束 耗时:"))) bUnknownEnd = true;
    }
    CHECK(bUnknownBegin);
    CHECK(bUnknownEnd);
}

TEST_CASE("S-RT-02 S-RT-05 评审 F1 急停打断切曝光：位置端口卡在等相机控制锁（切曝光阻塞）时停止运行——片间看到停止标志，2 s 内停下、不强杀，余下位置不再切") {
    AlignEngineRig rig(4, true);            // 20261006 ZJH 4 个位置（目标对象分离，2v2）：原来每个位置在锁忙时各等两份锁，累加越过 5 s 强杀时限
    rig.ws.options.bSearchShutter = true;   // 20261006 ZJH 系统开关开：拍照前逐位置切曝光
    startRig(rig);
    rig.port.setBlockExposureUntilStop(true);
    rig.io.with([&](BvMemoryIo& m) {
        m.pokeDwords(kB + 50, {0, 0, 0, 0, 0});
        m.pokeDwords(kB, {1, 20, 5, 0, 0, 0, 0});   // 20261006 ZJH PLC 发 FTGT（全部位置），不等
        return 0;
    });
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.port.exposures().size() >= 1; }, 5000));   // 20261006 ZJH 卡在第一个位置的切曝光里
    QThread::msleep(100);
    QElapsedTimer t;
    t.start();
    rig.engine->stop();
    CHECK(t.elapsed() < 2000);                  // 20261006 ZJH 没有等到强杀
    CHECK_FALSE(rig.engine->isRunning());
    CHECK(rig.port.exposures().size() == 1);    // 20261006 ZJH 停了就不再切余下的位置
    CHECK(rig.status().eLastError == AlignErrCode::EngineStopped);
    rig.port.setBlockExposureUntilStop(false);
    QString strErr;
    CHECK_MESSAGE(rig.engine->start(&strErr), strErr.toStdString());   // 20261006 ZJH 没被强杀（没中毒）：能再起
}

// ============================================================================
// 20261006 ZJH P1-7 按品种切模板（用户 10-06 裁定，差异登记表 D-102）：引擎侧
// ============================================================================

TEST_CASE("P1-7 S-CFG-13 拍照请求带当前品种号：FTGT 每个位置的请求 nProduct = 当前品种下标；FSPC 切到品种 2 后变成 1；FOBJ 同样") {
    AlignEngineRig rig;
    startRig(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT 全部位置（品种 1）
    QVector<FakePositionPort::Call> vecCalls = rig.port.calls();
    REQUIRE_FALSE(vecCalls.isEmpty());
    for (const PosRequest& req : vecCalls.last().vecReq) CHECK(req.nProduct == 0);
    REQUIRE(rig.runCommand(5, {2}).nR == 0);    // 20261006 ZJH FSPC 切到品种 2
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    vecCalls = rig.port.calls();
    REQUIRE(vecCalls.size() >= 2);
    for (const FakePositionPort::Call& c : vecCalls) {
        for (const PosRequest& req : c.vecReq) CHECK(req.nProduct == 1);   // 20261006 ZJH 切品种后自然生效
    }
}

// 20261006 ZJH 原用例还钉着「FCLB 走位前问位置端口、没有模板就不走位不拍报 2015」——D-103 / R-037 已照 BV 去掉这道预查（主会话 10-06 裁定），
// 那一段删掉；FCLB 照 BV 走第 1 点、拍完由节点报未训练记 2015 的新做法由 TestAlignEngineLoop 里「P1-7 D-103 R-037 照 BV」用例钉住（要脚本 PLC 回 MMVA，本夹具没有）
TEST_CASE("P1-7 节点报未训练（该品种在这个位置没有可用模板，Err:-2/-12/-22）：FTGT 报目标模板无效 2011、FOBJ 报 2010（点名位置与品种），回失败") {
    AlignEngineRig rig;
    rig.plcCurrentAxis(1.0, 2.0, 0.0);
    // 20261006 ZJH 品种 2（下标 1）在目标位置 2、对象位置 1 没有模板：节点报 −12；其余照常找到
    rig.port.setComputeFn([](const PosRequest& req) {
        PosResult r;                                                     // 20261006 ZJH 结果
        r.nPosition = req.nPosition;
        r.nCandidate = req.nCandStart;
        const bool bUntrained = req.nProduct == 1 && ((req.strMarkNode == QStringLiteral("T") && req.nPosition == 1)
                                                      || (req.strMarkNode == QStringLiteral("O") && req.nPosition == 0));
        if (bUntrained) {
            r.bOk = false;
            r.nToolErr = -12;                                            // 20261006 ZJH 区域工具训练未成功
            r.strErr = QStringLiteral("Err:-12");
            return r;
        }
        r.bOk = true;
        r.dX = 100.0;
        r.dY = 200.0;
        r.dScore = 0.9;
        return r;
    });
    startRig(rig);
    CHECK(rig.runCommand(20, {5}).nR == 0);     // 20261006 ZJH 品种 1：照常
    REQUIRE(rig.runCommand(5, {2}).nR == 0);    // 20261006 ZJH FSPC 品种 2
    PlcReply r = rig.runCommand(20, {5});       // 20261006 ZJH FTGT 全部位置
    CHECK(r.nR != 0);
    AlignEngineStatus st = rig.status();
    CHECK(st.eLastError == AlignErrCode::TargetSearchToolInvalid);
    CHECK(st.vecLastErrorPositions == QVector<int>{1});
    CHECK(st.strLastError.contains(QStringLiteral("品种 2")));
    r = rig.runCommand(25, {5});                // 20261006 ZJH FOBJ 全部位置
    CHECK(r.nR != 0);
    st = rig.status();
    CHECK(st.eLastError == AlignErrCode::ObjectSearchToolInvalid);
    CHECK(st.vecLastErrorPositions == QVector<int>{0});
    CHECK(st.strLastError.contains(QStringLiteral("品种 2")));   // 20261006 ZJH FOBJ 也点名品种（原 FCLB 段的品种断言挪到这里，覆盖不减）
}

// 20261006 ZJH 核 BV 源码后钉住拍照族的现行做法（差异登记表 D-103 更正）：BV 的 Check*SearchToolValid 只看「模板库整体加载成没成」
// （vsBaseVisionAlign.cpp:30221-30237 把 Init*SearchToolRepository 的返回值赋给 m_bValid*SearchTool；单个位置的模板读不出来时
// 线程里只是把那个工具留空，整体照样返回 TRUE：42597-42740），所以当前品种在某个位置没有模板时 BV **照常**切曝光、读轴、延时、取图，
// 搜索时 ExecuteAln*Search 拿到空工具返回 FALSE（设 2011 / 2010 的那句被注释掉了：44238 / 44757），SearchMark 记 2032，开着重试还会重拍，
// 最后回失败。Quartz 拍照族与之一致（不在拍照前问 hasProductTemplate），只是内部错误码点名得更细（2011 / 2010 + 品种，PLC 看不到）
TEST_CASE("P1-7 D-103 核 BV 源码：没有模板的品种照 BV 照常读轴、延时、取图，开着重试照常重拍，回失败；拍照族不在拍照前问 hasProductTemplate") {
    AlignEngineRig rig;                                                  // 20261006 ZJH 夹具：内存 PLC + 假位置端口，N=2、3 个品种
    rig.ws.options.bSearchRetry = true;                                  // 20261006 ZJH 开重试（BV SearchTimes）
    rig.ws.options.nSearchTimes = 2;                                     // 20261006 ZJH 失败后最多再拍 2 次 → 一共 3 次取图
    // 20261006 ZJH 品种 2（下标 1）的目标 / 对象延时各 60 ms：用来确认「延时照常」（读轴与取图之间隔开至少这么久）
    REQUIRE(rig.editProduct(1, [](AlignProduct& p) {
        p.nTargetSearchDelayMs = 60;                                     // 20261006 ZJH 目标拍照延时
        p.nObjectSearchDelayMs = 60;                                     // 20261006 ZJH 对象拍照延时 1
    }));
    // 20261006 ZJH 端口被问的话会答「没有」：若拍照族在拍照前问了，就会被拦下、取图 0 次——用例要的是照 BV 不问、照拍
    rig.port.setMissingTemplate(QStringLiteral("S0"), QStringLiteral("T"), 1);
    rig.port.setMissingTemplate(QStringLiteral("S0"), QStringLiteral("O"), 1);
    // 20261006 ZJH 定位节点对品种 2 报未训练（−12：该品种在这个位置没有可用模板）；别的品种照常找到
    rig.port.setComputeFn([](const PosRequest& req) {
        PosResult r;                                                     // 20261006 ZJH 结果
        r.nPosition = req.nPosition;                                     // 20261006 ZJH 回显位置
        r.nCandidate = req.nCandStart;                                   // 20261006 ZJH 失败时 = 区间起点
        // 20261006 ZJH 品种 2：未训练
        if (req.nProduct == 1) {
            r.bOk = false;                                               // 20261006 ZJH 定位失败
            r.nToolErr = -12;                                            // 20261006 ZJH 区域工具训练未成功
            r.strErr = QStringLiteral("Err:-12");                        // 20261006 ZJH BV 原样文本
            return r;                                                    // 20261006 ZJH 交回
        }
        r.bOk = true;                                                    // 20261006 ZJH 别的品种：找到
        r.dX = 100.0;                                                    // 20261006 ZJH 主点 x
        r.dY = 200.0;                                                    // 20261006 ZJH 主点 y
        r.dScore = 0.9;                                                  // 20261006 ZJH 分数
        return r;                                                        // 20261006 ZJH 交回
    });
    std::atomic<qint64> nReadUs{0};                                      // 20261006 ZJH 最近一次读轴位（B+14）的时刻
    // 20261006 ZJH 读钩子：记下读 B+14 的时刻（延时在读轴之后、取图之前，S-SNP-03）
    rig.io.with([&](BvMemoryIo& m) {
        m.setReadHook([&](BvMemoryIo&, int nAddr, int) {
            if (nAddr == kB + 14) nReadUs.store(quartz::foundation::nowUs());   // 20261006 ZJH 读轴位
        });
        return 0;                                                        // 20261006 ZJH with 要个返回值
    });
    startRig(rig);                                                       // 20261006 ZJH 起引擎
    REQUIRE(rig.runCommand(5, {2}).nR == 0);                             // 20261006 ZJH FSPC 切到品种 2
    // 20261006 ZJH 目标、对象各走一遍：FTGT（指令 20）报 2011，FOBJ（指令 25）报 2010
    struct Leg { int nCmd; AlignErrCode eCode; };                        // 20261006 ZJH 一条指令与它该记的码
    for (const Leg& leg : {Leg{20, AlignErrCode::TargetSearchToolInvalid}, Leg{25, AlignErrCode::ObjectSearchToolInvalid}}) {
        INFO("指令 " << leg.nCmd);                                        // 20261006 ZJH 失败时认得出是哪一条
        rig.port.clearRecords();                                         // 20261006 ZJH 清掉上一条的取图记录
        const int nQueriesBefore = rig.port.templateQueries();           // 20261006 ZJH 之前被问过几次
        const PlcReply r = rig.runCommand(leg.nCmd, {1});                // 20261006 ZJH 拍位置 1
        REQUIRE(r.bDone);                                                // 20261006 ZJH 回复了
        CHECK(r.nR != 0);                                                // 20261006 ZJH 回失败（与 BV 相同）
        const QVector<FakePositionPort::Call> vecCalls = rig.port.calls();   // 20261006 ZJH 这一条的取图记录
        CHECK(vecCalls.size() == 3);                                     // 20261006 ZJH 照常取图 1 次 + 重试 2 次（BV 同样重拍）
        // 20261006 ZJH 有取图记录才核延时：第一次取图离读轴至少 55 ms（延时 60 ms，留 5 ms 计时余量）
        if (!vecCalls.isEmpty()) {
            CHECK(vecCalls.front().nTsUs - nReadUs.load() >= 55000);
        }
        CHECK(rig.port.templateQueries() == nQueriesBefore);             // 20261006 ZJH 拍照族不在拍照前问端口（BV 不在这里拦）
        const AlignEngineStatus st = rig.status();                       // 20261006 ZJH 引擎状态
        CHECK(st.eLastError == leg.eCode);                               // 20261006 ZJH 内部码点名该侧模板无效（BV 记 2032，PLC 看不到）
        CHECK(st.vecLastErrorPositions == QVector<int>{0});              // 20261006 ZJH 点名位置 1（下标 0）
    }
}

// 20261029 ZJH 全仓审核 A1-3：引擎 tick 原来在 pollCommand（读指令块、读到触发就清 B+0）**之后**才置「在执行指令」。
// 组合根重装前的「暂停接收 → 等在途指令回完 → 停」正撞在轮询读里时，看到的是「闲着」、立刻停机；轮询随后交出指令，
// 执行体按「停机中不回复」收场——PLC 的触发已被清掉却收不到任何回复，只能干等自己的超时
TEST_CASE("A1-3 审核 重装前暂停接收撞上正在进行的轮询读：holdCommands + waitIdle 要等这条已被收下的指令回完，PLC 收得到回复") {
    std::atomic<bool> bArmed{false};     // 20261029 ZJH 读前钩子：下一笔读 B+0（轮询读指令块）时卡住一次（先于 rig 声明：钩子活不过它们）
    std::atomic<bool> bEntered{false};   // 20261029 ZJH 引擎线程已经进到这一笔轮询读里
    AlignEngineRig rig;                  // 20261029 ZJH 缺省台架：双字分体、B = 100、2 个位置
    startRig(rig);                       // 20261029 ZJH 起引擎（空闲每 5 ms 轮询一次）
    // 20261029 ZJH 在 PLC 锁里一次做完：清结果区、装钩子、上膛、写 FTGT 指令块——引擎的下一笔 B+0 读必卡在钩子里、随后读到这条指令
    rig.io.with([&](BvMemoryIo& m) {
        m.pokeDwords(kB + 50, {0, 0, 0, 0, 0});   // 20261029 ZJH 清视觉触发与上次的结果
        m.setReadHook([&](BvMemoryIo&, int nAddr, int) {
            // 20261029 ZJH 只卡轮询读指令块的那一笔、只卡一次
            if (nAddr == kB && bArmed.exchange(false)) {
                bEntered.store(true);    // 20261029 ZJH 告诉用例线程：引擎已在轮询读里（已过暂停接收的检查）
                QThread::msleep(300);    // 20261029 ZJH 模拟一笔慢读（钩子在 PLC 锁里；用例线程这期间不碰 PLC）
            }
        });
        bArmed.store(true);                            // 20261029 ZJH 上膛
        m.pokeDwords(kB, {1, 20, 5, 0, 0, 0, 0});      // 20261029 ZJH PLC 发 FTGT（位置码 5 = 全部位置）
        return 0;                                      // 20261029 ZJH with 要个返回值
    });
    REQUIRE(AlignEngineRig::waitUntil([&] { return bEntered.load(); }));   // 20261029 ZJH 等引擎卡进这笔轮询读
    rig.engine->holdCommands(true);                    // 20261029 ZJH 组合根重装第一步：暂停接收
    const bool bIdle = rig.engine->waitIdle(3000);     // 20261029 ZJH 共同截止内等在途指令回完（修前此刻看到「闲着」立刻返回）
    rig.engine->stop();                                // 20261029 ZJH 停（修前在途指令按「停机中不回复」收场）
    CHECK(bIdle);                                      // 20261029 ZJH 截止内等到了
    const std::vector<std::int32_t> vecRes = rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 50, 3); });   // 20261029 ZJH 结果区 B+50 起
    CHECK(vecRes[0] == 1);                             // 20261029 ZJH 视觉触发：回过了（修前 0）
    CHECK(vecRes[1] == 20);                            // 20261029 ZJH 回显 FTGT
    CHECK(vecRes[2] == 0);                             // 20261029 ZJH 结果 OK
}
