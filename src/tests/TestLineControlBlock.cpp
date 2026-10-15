// 20261015 ZJH Q13a-T4 产线控制块（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4）。
// 内存字读写（AsmMemoryIo）+ 假执行器，同步调 pollOnce 走每一拍：起控制块第一拍、遗留命令、握手（回显 → 执行一次 → 等清 0 → 清回显）、
// 完成比清 Req 快、错误队列与确认、队列上限、不认识的命令码、违反握手、状态块写入节流与心跳回绕、读写失败、停机状态、晚到的回调
#include <doctest/doctest.h>
#include "AsmTestSupport.h"     // AsmMemoryIo
#include "LineControlBlock.h"   // 被测

#include <QElapsedTimer>
#include <QThread>

#include <functional>
#include <memory>

using quartz::vision::LineArgs;
using quartz::vision::LineCommand;
using quartz::vision::LineControlBlock;
using quartz::vision::LineResult;
using quartz::vision::LineStatusSnapshot;
namespace linecode = quartz::vision::linecode;
namespace lcbmap = quartz::vision::lcbmap;

namespace {

constexpr int kBase = 100;   // 20261015 ZJH 基址

// 20261015 ZJH 假执行器：记下每一条命令；缺省当场回成功，也可以先攒着（模拟投回界面线程、晚一点回）
struct FakeExec {
    QVector<LineCommand> vecCmds;                       // 20261015 ZJH 收到的命令
    QVector<LineArgs>    vecArgs;                       // 20261015 ZJH 附带参数
    LineResult           next;                          // 20261015 ZJH 下一条要回的结果
    bool                 bDefer = false;                // 20261015 ZJH 真 = 先攒着、用例手动回
    LineControlBlock::DoneFn fnPending;                 // 20261015 ZJH 攒着的回调

    LineControlBlock::ExecuteFn fn() {
        return [this](LineCommand eCmd, const LineArgs& args, LineControlBlock::DoneFn fnDone) {
            vecCmds.append(eCmd);
            vecArgs.append(args);
            if (bDefer) {
                fnPending = std::move(fnDone);
                return;
            }
            fnDone(next);   // 20261015 ZJH 当场回（结果仍在下一拍取）
        };
    }
};

// 20261015 ZJH 等条件成立（控制块线程在跑的用例用）
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn() && t.elapsed() < nMaxMs) QThread::msleep(2);
    return fn();
}

// 20261015 ZJH 读状态块里的一个 32 位值（低字在前）
qint32 peekI32(quartz::test::AsmMemoryIo& io, int nAddr) {
    const QVector<quint16> v = io.peek(nAddr, 2);
    return static_cast<qint32>(static_cast<quint32>(v.value(0)) | (static_cast<quint32>(v.value(1)) << 16));
}

}   // namespace

TEST_CASE("Q13a-T4 control block: first poll writes the status block with error code 1, version and heartbeat 1") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    CHECK(blk.shownErrorCode() == linecode::kNotStarted);   // 20261015 ZJH 没起：0
    LineStatusSnapshot st;
    st.nStateCode = 40;
    st.nBits = quartz::vision::linebits::kReady;
    st.nRecipeNo = 3;
    blk.setStatus(st);
    blk.pollOnce();
    CHECK(blk.linkOk());
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(io.peek(kBase + lcbmap::kState) == 40);
    CHECK(io.peek(kBase + lcbmap::kBits) == quartz::vision::linebits::kReady);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == 1);   // 20261015 ZJH 起来了：1 = 没有错误
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 0);
    CHECK(io.peek(kBase + lcbmap::kHeartbeat) == 1);
    CHECK(io.peek(kBase + lcbmap::kVersion) == lcbmap::kBlockVersion);
    CHECK(peekI32(io, kBase + lcbmap::kRecipeNo) == 3);
    CHECK(exec.vecCmds.isEmpty());
}

TEST_CASE("Q13a-T4 control block: a command already present at start is echoed and reported as stale, never executed") {
    quartz::test::AsmMemoryIo io;
    io.poke(kBase + lcbmap::kReq, {7});   // 20261015 ZJH 开机前就留在那里的「复位」
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 7);                                    // 20261015 ZJH 回显
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStaleCommand));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 7);
    blk.pollOnce();
    blk.pollOnce();
    CHECK(exec.vecCmds.isEmpty());                                                 // 20261015 ZJH 没执行
    io.poke(kBase + lcbmap::kReq, {0});                                            // 20261015 ZJH PLC 清 0
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);                                    // 20261015 ZJH 回显清 0
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStaleCommand));   // 20261015 ZJH 错误要 PLC 确认才清
    CHECK(exec.vecCmds.isEmpty());
}

TEST_CASE("Q13a-T4 control block: handshake executes once, keeps the echo until the PLC clears Req even when the command finished first") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();                                   // 20261015 ZJH 第一拍
    io.poke(kBase + lcbmap::kReq, {5});               // 20261015 ZJH PLC：启动
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);        // 20261015 ZJH 回显
    REQUIRE(exec.vecCmds.size() == 1);
    CHECK(exec.vecCmds.first() == LineCommand::StartContinuous);
    CHECK(blk.commandInFlight());
    blk.pollOnce();                                   // 20261015 ZJH 取结果（当场回的也下一拍取）
    CHECK_FALSE(blk.commandInFlight());
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);        // 20261015 ZJH 完成了但 PLC 还没清 Req：回显不清
    blk.pollOnce();
    blk.pollOnce();
    CHECK(exec.vecCmds.size() == 1);                  // 20261015 ZJH 不重复执行
    io.poke(kBase + lcbmap::kReq, {0});
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);        // 20261015 ZJH 清 0 之后才清回显
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == 1);
    // 20261015 ZJH 下一条命令照常接；配方号字段带进参数
    io.poke(kBase + lcbmap::kRecipeInUse, {1, 0x0005, 0x0001});   // 20261015 ZJH 在用 + 配方号 0x00010005
    io.poke(kBase + lcbmap::kReq, {8});
    blk.pollOnce();
    REQUIRE(exec.vecCmds.size() == 2);
    CHECK(exec.vecCmds.last() == LineCommand::Stop);
    CHECK(exec.vecArgs.last().bRecipeIdInUse);
    CHECK(exec.vecArgs.last().nRecipeId == 0x00010005);
}

TEST_CASE("Q13a-T4 control block: a slow command keeps Ack and Busy until the result arrives; the PLC clearing Req early finishes in the same beat") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    exec.bDefer = true;                               // 20261015 ZJH 投回界面线程、晚一点回
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();
    io.poke(kBase + lcbmap::kReq, {8});
    blk.pollOnce();
    REQUIRE(exec.fnPending);
    io.poke(kBase + lcbmap::kReq, {0});               // 20261015 ZJH PLC 看到回显就清 Req（照 MERLIC）
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 8);        // 20261015 ZJH 还在执行：回显保持
    CHECK(blk.commandInFlight());
    io.poke(kBase + lcbmap::kReq, {5});               // 20261015 ZJH 违反握手：执行中又写一条
    blk.pollOnce();
    CHECK(exec.vecCmds.size() == 1);                  // 20261015 ZJH 不理
    io.poke(kBase + lcbmap::kReq, {0});
    exec.fnPending(LineResult{});                     // 20261015 ZJH 结果到了
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);        // 20261015 ZJH Req 早已清 0：同一拍收尾
    CHECK_FALSE(blk.commandInFlight());
}

TEST_CASE("Q13a-T4 control block: failures and warnings queue errors with their cause; AcknowledgeError pops one at a time; the queue is capped at 16") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();
    const auto send = [&](int nCmd) {
        io.poke(kBase + lcbmap::kReq, {static_cast<quint16>(nCmd)});
        blk.pollOnce();   // 20261015 ZJH 回显、交出去
        blk.pollOnce();   // 20261015 ZJH 取结果
        io.poke(kBase + lcbmap::kReq, {0});
        blk.pollOnce();   // 20261015 ZJH 清回显
    };
    exec.next = LineResult{false, linecode::kNotExecutable, QStringLiteral("not ready")};
    send(5);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kNotExecutable));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 5);
    exec.next = LineResult{true, linecode::kStopTimeout, QStringLiteral("timed out")};   // 20261015 ZJH 成功但带警告
    send(8);
    CHECK(blk.pendingErrors() == 2);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kNotExecutable));   // 20261015 ZJH 显示最旧的
    exec.next = LineResult{};
    const qsizetype nExecBefore = exec.vecCmds.size();
    send(11);                                                                                          // 20261015 ZJH 确认
    CHECK(exec.vecCmds.size() == nExecBefore);                                                         // 20261015 ZJH 确认不进执行器
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStopTimeout));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 8);
    send(11);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == 1);                                                 // 20261015 ZJH 都确认了
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 0);
    send(11);                                                                                          // 20261015 ZJH 空着确认：无事
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == 1);
    // 20261015 ZJH 自发错误：原因 0；上限 16
    for (int i = 0; i < 17; ++i) blk.raiseError(linecode::kAssembleFailed);
    CHECK(blk.pendingErrors() == 16);
    blk.pollOnce();
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kAssembleFailed));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 0);
}

TEST_CASE("Q13a-T4 control block: unknown command codes are echoed and reported, not executed") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();
    io.poke(kBase + lcbmap::kReq, {99});
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 99);
    CHECK(exec.vecCmds.isEmpty());
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kUnknownCommand));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 99);
    io.poke(kBase + lcbmap::kReq, {0xFFFF});   // 20261015 ZJH 已完成、等清 0 时又写了一条（违反握手）：不理
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 99);
    io.poke(kBase + lcbmap::kReq, {0});
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    io.poke(kBase + lcbmap::kReq, {0xFFFF});   // 20261015 ZJH 空闲时 PLC 写 -1（INT）：同样按不认识处理
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0xFFFF);
    CHECK(exec.vecCmds.isEmpty());
    CHECK(blk.pendingErrors() == 2);
}

TEST_CASE("Q13a-T4 control block: the status block is rewritten only on change or heartbeat; the heartbeat wraps from 65535 to 1") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 100, exec.fn());   // 20261015 ZJH 心跳 100 ms（下限）
    blk.pollOnce();
    io.clearWriteLog();
    blk.pollOnce();
    blk.pollOnce();
    CHECK(io.writeLog().isEmpty());                          // 20261015 ZJH 没变、心跳没到：不写
    LineStatusSnapshot st;
    st.nStateCode = 136;
    st.nBits = quartz::vision::linebits::kRunning;
    blk.setStatus(st);
    blk.pollOnce();
    REQUIRE(io.writeLog().size() == 1);                      // 20261015 ZJH 变了：写一次
    CHECK(io.peek(kBase + lcbmap::kState) == 136);
    io.clearWriteLog();
    const quint16 nHb = io.peek(kBase + lcbmap::kHeartbeat);
    QThread::msleep(120);
    blk.pollOnce();
    CHECK(io.writeLog().size() == 1);                        // 20261015 ZJH 心跳到点：写
    CHECK(io.peek(kBase + lcbmap::kHeartbeat) == static_cast<quint16>(nHb + 1));
    blk.setHeartbeatForTest(65535);
    QThread::msleep(120);
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kHeartbeat) == 1);         // 20261015 ZJH 回绕跳过 0（0 = 没连）
}

TEST_CASE("Q13a-T4 control block: read failures skip the beat; a failed echo write still executes and is rewritten next beat") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    io.setFailRead(true);
    blk.pollOnce();
    CHECK_FALSE(blk.linkOk());
    CHECK_FALSE(blk.linkError().isEmpty());
    CHECK(blk.shownErrorCode() == linecode::kNotStarted);   // 20261015 ZJH 第一拍没走成
    io.setFailRead(false);
    blk.pollOnce();
    CHECK(blk.linkOk());
    io.poke(kBase + lcbmap::kReq, {5});
    io.setFailWrite(true);
    blk.pollOnce();
    CHECK(exec.vecCmds.size() == 1);                         // 20261015 ZJH Q13a 评审 A-C1：回显写不出去也照常执行（回显 = 开始执行）
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);               // 20261015 ZJH 真没送到
    io.setFailWrite(false);
    blk.pollOnce();
    CHECK(exec.vecCmds.size() == 1);                         // 20261015 ZJH 不重复执行
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);               // 20261015 ZJH 下一拍重写回显：PLC 照常看到握手
    io.poke(kBase + lcbmap::kReq, {0});
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kNoError));
}

TEST_CASE("Q13a-T4 control block: an echo that lands although the write reports a timeout is never a clean completion without execution") {
    // 20261015 ZJH Q13a 评审 A-C1：主站写「应答超时」时帧可能已经被 PLC 收下——PLC 看到回显、清了 Req。原来不执行、把回显当 0，
    // 下一拍读到 0、写出回显 0 与错误码 1：PLC 以为启动干净完成，产线却没动。现在必须是「执行了」
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();                                          // 20261015 ZJH 第一拍
    io.poke(kBase + lcbmap::kReq, {5});
    io.setWriteLandsButFails(true);
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);               // 20261015 ZJH PLC 那边看到了回显
    CHECK(exec.vecCmds.size() == 1);                         // 20261015 ZJH 命令执行了
    CHECK_FALSE(blk.linkOk());                               // 20261015 ZJH 写报了失败
    io.poke(kBase + lcbmap::kReq, {0});                      // 20261015 ZJH PLC 照握手清 Req
    io.setWriteLandsButFails(false);
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(exec.vecCmds.size() == 1);                         // 20261015 ZJH 只执行一次
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kNoError));   // 20261015 ZJH 执行成功：错误码 1 是真话
}

TEST_CASE("Q13a-T4 control block: a stale command on the first beat whose echo write fails still reports 0x2406 once") {
    // 20261015 ZJH Q13a 评审 A-C1 / A-I2：第一拍写失败原来整拍重来——若帧其实已送到、PLC 清了 Req，第二遍读到 0，遗留错误也没了
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    io.poke(kBase + lcbmap::kReq, {5});
    io.setWriteLandsButFails(true);
    blk.pollOnce();                                          // 20261015 ZJH 第一拍：遗留命令，回显送到了却报失败
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);
    io.setWriteLandsButFails(false);
    blk.pollOnce();                                          // 20261015 ZJH PLC 还没清 Req：不再把第一拍重走一遍（不叠第二条遗留错误）
    CHECK(blk.pendingErrors() == 1);
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);
    io.poke(kBase + lcbmap::kReq, {0});                      // 20261015 ZJH PLC 清 Req
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStaleCommand));   // 20261015 ZJH 错误还在
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 5);
    CHECK(blk.pendingErrors() == 1);                         // 20261015 ZJH 只推了一遍
    CHECK(exec.vecCmds.isEmpty());                           // 20261015 ZJH 遗留命令不执行
}

TEST_CASE("Q13a-T4 control block: a spontaneous error raised while the PLC is still offline survives the first beat") {
    // 20261015 ZJH Q13a 评审 A-I2 / B-I1：PLC 晚上电、第一拍读不到——期间开机装配失败报的自发错误，原来第一拍一清就没了（PLC 看到状态 4、错误码 1）
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    io.setFailRead(true);
    blk.pollOnce();                                          // 20261015 ZJH 读不到：第一拍没走成
    blk.raiseError(linecode::kAssembleFailed);               // 20261015 ZJH 开机装配失败
    blk.pollOnce();
    io.setFailRead(false);                                   // 20261015 ZJH PLC 上线
    blk.pollOnce();
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kAssembleFailed));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 0);          // 20261015 ZJH 自发：原因 0
}

TEST_CASE("Q13a-T4 control block: a full error queue drops the oldest and acknowledges the rest in order") {
    // 20261015 ZJH Q13a 评审 B-V10：满了丢最旧（不是丢最新），确认按先来后到逐条弹
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();
    for (quint32 n = 1; n <= 17; ++n) blk.raiseError(0x2100u + n);   // 20261015 ZJH 17 条：第 1 条被挤掉
    CHECK(blk.pendingErrors() == 16);
    for (quint32 n = 2; n <= 17; ++n) {
        INFO("expect " << n);
        CHECK(blk.shownErrorCode() == 0x2100u + n);          // 20261015 ZJH 显示的是最旧那条
        io.poke(kBase + lcbmap::kReq, {11});                 // 20261015 ZJH 确认
        blk.pollOnce();
        io.poke(kBase + lcbmap::kReq, {0});
        blk.pollOnce();
    }
    CHECK(blk.shownErrorCode() == linecode::kNoError);
}

TEST_CASE("Q13a-T4 control block: the thread runs the handshake; stop writes Halted, zero bits, zero echo and zero heartbeat") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 5, 100, exec.fn());
    LineStatusSnapshot st;
    st.nStateCode = 136;
    st.nBits = quartz::vision::linebits::kRunning;
    blk.setStatus(st);
    QString strErr;
    REQUIRE(blk.start(&strErr));
    CHECK_FALSE(blk.start(&strErr));                         // 20261015 ZJH 已经在跑
    REQUIRE(waitFor([&] { return io.peek(kBase + lcbmap::kState) == 136; }, 2000));
    io.poke(kBase + lcbmap::kReq, {8});
    REQUIRE(waitFor([&] { return io.peek(kBase + lcbmap::kAck) == 8; }, 2000));
    io.poke(kBase + lcbmap::kReq, {0});
    REQUIRE(waitFor([&] { return io.peek(kBase + lcbmap::kAck) == 0; }, 2000));
    CHECK(exec.vecCmds.size() == 1);
    blk.stop();
    CHECK(io.peek(kBase + lcbmap::kState) == 2);             // 20261015 ZJH 停机
    CHECK(io.peek(kBase + lcbmap::kBits) == 0);
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(io.peek(kBase + lcbmap::kHeartbeat) == 0);         // 20261015 ZJH 0 = 没连
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == 0);       // 20261015 ZJH 评审 B-V13：没有未确认的错误时写 0（控制块不在了），不是 1
    io.clearWriteLog();
    blk.stop();                                              // 20261015 ZJH 再停不重写
    CHECK(io.writeLog().isEmpty());
}

TEST_CASE("Q13a-T4 control block: a result that arrives after the block is gone is dropped safely") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    exec.bDefer = true;
    {
        LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
        blk.pollOnce();
        io.poke(kBase + lcbmap::kReq, {5});
        blk.pollOnce();
        REQUIRE(exec.fnPending);
    }
    exec.fnPending(LineResult{});   // 20261015 ZJH 控制块已经析构：回调只写交接箱，不碰控制块
    CHECK(true);
}

TEST_CASE("Q13a review B-V11: a slow failing command whose Req was cleared early still reports its own code as the cause") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    exec.bDefer = true;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();
    io.poke(kBase + lcbmap::kReq, {5});
    blk.pollOnce();
    REQUIRE(exec.fnPending);
    io.poke(kBase + lcbmap::kReq, {0});                       // 20261015 ZJH PLC 看到回显就清
    blk.pollOnce();
    exec.fnPending(LineResult{false, linecode::kStartFailed, QStringLiteral("camera")});
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStartFailed));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 5);           // 20261015 ZJH 原因是那条命令，不是此刻的 Req（0）
}

TEST_CASE("Q13a review Q1: a command found on the first read after an outage is treated as stale and not executed") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();                                           // 20261015 ZJH 第一拍走完
    io.setFailRead(true);
    blk.pollOnce();                                           // 20261015 ZJH 断开
    io.poke(kBase + lcbmap::kReq, {6});                       // 20261015 ZJH 断开期间写的（或 PLC 重启后留着的）
    io.setFailRead(false);
    blk.pollOnce();                                           // 20261015 ZJH 恢复后第一拍
    CHECK(exec.vecCmds.isEmpty());                            // 20261015 ZJH 不执行
    CHECK(io.peek(kBase + lcbmap::kAck) == 6);                // 20261015 ZJH 回显同一个码
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStaleCommand));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 6);
    io.poke(kBase + lcbmap::kReq, {0});
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    io.poke(kBase + lcbmap::kReq, {6});                       // 20261015 ZJH 之后正常握手：执行
    blk.pollOnce();
    CHECK(exec.vecCmds.size() == 1);
}

TEST_CASE("Q13a review B-V14: after a restart a callback left over from the previous run does not complete the new command") {
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    exec.bDefer = true;
    LineControlBlock blk(&io, kBase, 5, 100, exec.fn());
    QString strErr;
    REQUIRE(blk.start(&strErr));
    // 20261015 ZJH 先等第一拍走完（错误码 0 → 1）：第一拍之前就在的命令按遗留处理、不执行
    REQUIRE(waitFor([&] { return peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kNoError); }, 2000));
    io.poke(kBase + lcbmap::kReq, {5});
    REQUIRE(waitFor([&] { return exec.vecCmds.size() == 1; }, 2000));
    const LineControlBlock::DoneFn fnOld = exec.fnPending;    // 20261015 ZJH 上一轮没回的那条
    blk.stop();
    io.poke(kBase + lcbmap::kReq, {0});
    REQUIRE(blk.start(&strErr));
    REQUIRE(waitFor([&] { return io.peek(kBase + lcbmap::kAck) == 0 && io.peek(kBase + lcbmap::kHeartbeat) != 0; }, 2000));
    io.poke(kBase + lcbmap::kReq, {8});
    REQUIRE(waitFor([&] { return exec.vecCmds.size() == 2; }, 2000));
    fnOld(LineResult{});                                      // 20261015 ZJH 旧回调晚到
    QThread::msleep(80);
    CHECK(blk.commandInFlight());                             // 20261015 ZJH 新命令仍在等自己的结果
    CHECK(io.peek(kBase + lcbmap::kAck) == 8);
    exec.fnPending(LineResult{});                             // 20261015 ZJH 新命令的结果
    REQUIRE(waitFor([&] { return !blk.commandInFlight(); }, 2000));
    blk.stop();
}

TEST_CASE("Q13a review A-C1: a stale command after an outage whose echo lands while the write reports a failure still leaves its 0x2406") {
    // 20261015 ZJH 断开恢复后的第一拍按遗留处理：回显其实送到了却报失败，PLC 照握手清了 Req——原来撤掉这条错误，PLC 看到的是「干净完成」
    quartz::test::AsmMemoryIo io;
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.pollOnce();                                           // 20261015 ZJH 第一拍
    io.setFailRead(true);
    blk.pollOnce();                                           // 20261015 ZJH 断开
    io.poke(kBase + lcbmap::kReq, {6});
    io.setFailRead(false);
    io.setWriteLandsButFails(true);
    blk.pollOnce();                                           // 20261015 ZJH 恢复后第一拍：遗留，回显送到了却报失败
    CHECK(io.peek(kBase + lcbmap::kAck) == 6);
    io.poke(kBase + lcbmap::kReq, {0});                       // 20261015 ZJH PLC 照握手清 Req
    io.setWriteLandsButFails(false);
    blk.pollOnce();
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(peekI32(io, kBase + lcbmap::kErrCode) == static_cast<qint32>(linecode::kStaleCommand));
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 6);
    CHECK(exec.vecCmds.isEmpty());
}
