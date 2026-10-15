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

// =====================================================================================
// 20261015 ZJH Q13d-T5 控制块 v2（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R8、R9）
// =====================================================================================
namespace {  // 20261015 ZJH Q13d 用例私有的辅助

using quartz::vision::ExposeType;         // 20261015 ZJH 开放值类型
using quartz::vision::LineControlLayout;  // 20261015 ZJH 结果区 / 迭代参数区布局
using quartz::vision::LineResultOptions;  // 20261015 ZJH 控制块的结果选项
using quartz::vision::LineResultRecord;   // 20261015 ZJH 一条结果
using quartz::vision::LineResultState;    // 20261015 ZJH 结果状态
using quartz::vision::LineTypeCounts;     // 20261015 ZJH 每类型预留个数

// 20261015 ZJH 一条结果：结果号 n、DINT#0 = n * 10（有效）
LineResultRecord resultOf(quint32 nId) {
    LineResultRecord rec;                       // 20261015 ZJH 要返回的结果
    rec.nResultId = nId;                        // 20261015 ZJH 结果号 = 入参，用例按它认是哪一条
    rec.nJobId = 4;                             // 20261015 ZJH 作业号固定 4，用例核记录头
    rec.eState = LineResultState::Completed;    // 20261015 ZJH 已完成
    quartz::vision::ExposedValue v;             // 20261015 ZJH 唯一的开放值
    v.eType = ExposeType::DInt;                 // 20261015 ZJH DINT 类型
    v.nSlot = 0;                                // 20261015 ZJH 位号 0
    v.value = static_cast<int>(nId * 10);       // 20261015 ZJH 值 = 结果号 × 10，便于核对
    v.nFlags = quartz::vision::exposeflag::kValid;   // 20261015 ZJH 有效
    rec.vecValues = {v};                        // 20261015 ZJH 结果只带这一个值
    return rec;                                 // 20261015 ZJH 返回拼好的结果
}

// 20261015 ZJH 结果区预留 DINT 1 个（记录头 8 + DINT 段 3 = 11 个字）
LineResultOptions dintOptions(bool bDequeue, int nCap, int nTimeoutMs) {
    LineTypeCounts res;                                      // 20261015 ZJH 结果区每类型预留
    res.nDInt = 1;                                           // 20261015 ZJH 只预留 DINT 1 个
    LineResultOptions opt;                                   // 20261015 ZJH 要返回的选项
    opt.layout = LineControlLayout(res, LineTypeCounts{});   // 20261015 ZJH 迭代参数区不预留
    opt.bDequeue = bDequeue;                                 // 20261015 ZJH 真 = 出队模式，假 = 自由运行
    opt.nCapacity = nCap;                                    // 20261015 ZJH 出队模式的队列容量
    opt.nDequeueTimeoutMs = nTimeoutMs;                      // 20261015 ZJH 队空时结果出队最多等多久
    return opt;                                              // 20261015 ZJH 返回选项
}

constexpr int kArea = kBase + LineControlLayout::kResultArea;   // 20261015 ZJH 结果区起点

}   // namespace

// 20261015 ZJH 状态块 v2：作业号、版本 2、丢弃数 / 队列条数起来是 0
TEST_CASE("Q13d-T5 control block: the status block carries the running job id and version 2") {
    quartz::test::AsmMemoryIo io;   // 20261015 ZJH 内存字读写，代替 PLC
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    LineStatusSnapshot st;          // 20261015 ZJH 要报的产线状态
    st.nRunningJobId = 5;           // 20261015 ZJH 正在跑作业 5
    blk.setStatus(st);              // 20261015 ZJH 交给控制块
    blk.pollOnce();                 // 20261015 ZJH 走一拍，写状态块
    // 20261015 ZJH 作业号写进状态块、版本 2、最近结果号 / 丢弃数 / 队列条数都是 0
    CHECK(peekI32(io, kBase + lcbmap::kJobId) == 5);
    CHECK(io.peek(kBase + lcbmap::kVersion) == 2);
    CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 0);
    CHECK(peekI32(io, kBase + lcbmap::kDropped) == 0);
    CHECK(io.peek(kBase + lcbmap::kQueued) == 0);
}

// 20261015 ZJH 出队模式：满了丢最旧计数；结果出队（10）写最旧一条进结果区（值先写、记录头后写）；队空等结果到了再写；等到超时回 0x4409
TEST_CASE("Q13d-T5 control block: dequeue mode keeps a bounded queue and DequeueResult writes the oldest result") {
    quartz::test::AsmMemoryIo io;   // 20261015 ZJH 内存字读写，代替 PLC
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    blk.setResultOptions(dintOptions(true, 2, 60));   // 20261015 ZJH 出队模式、容量 2、队空等 60 ms
    blk.pollOnce();   // 20261015 ZJH 第一拍
    for (quint32 n = 1; n <= 3; ++n) blk.resultInbox()->deliver(resultOf(n));   // 20261015 ZJH 三条进容量 2 的队：丢掉 1
    blk.pollOnce();   // 20261015 ZJH 这一拍收进队列、更新状态块
    CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 3);   // 20261015 ZJH 最新出的结果
    CHECK(peekI32(io, kBase + lcbmap::kDropped) == 1);        // 20261015 ZJH 丢了 1 条
    CHECK(io.peek(kBase + lcbmap::kQueued) == 2);             // 20261015 ZJH 队里 2 条
    io.clearWriteLog();   // 20261015 ZJH 清写序记录，下面只看出队这一拍的写
    io.poke(kBase + lcbmap::kReq, {10});   // 20261015 ZJH PLC：结果出队
    blk.pollOnce();   // 20261015 ZJH 回显并写最旧一条
    CHECK(io.peek(kBase + lcbmap::kAck) == 10);
    CHECK(peekI32(io, kArea + 0) == 2);    // 20261015 ZJH 最旧的是 2（1 被丢了）
    CHECK(peekI32(io, kArea + 2) == 4);    // 20261015 ZJH 作业号
    CHECK(io.peek(kArea + 6) == 1);        // 20261015 ZJH 已完成
    CHECK(io.peek(kArea + 8) == 1);        // 20261015 ZJH DINT 使用位
    CHECK(peekI32(io, kArea + 9) == 20);   // 20261015 ZJH 值
    CHECK(exec.vecCmds.isEmpty());         // 20261015 ZJH 不进运行时
    int nBodyAt = -1;   // 20261015 ZJH 值段那一笔在写序里的位置
    int nHeadAt = -1;   // 20261015 ZJH 记录头那一笔
    const auto log = io.writeLog();   // 20261015 ZJH 出队这一拍的写序
    // 20261015 ZJH 遍历每一笔写，记下值段首与记录头首各在第几笔
    for (int i = 0; i < log.size(); ++i) {
        if (log[i].first == kArea + LineControlLayout::kHeaderWords) nBodyAt = i;   // 20261015 ZJH 写到值段首：记位置
        if (log[i].first == kArea) nHeadAt = i;   // 20261015 ZJH 写到记录头首：记位置
    }
    REQUIRE(nBodyAt >= 0);   // 20261015 ZJH 两笔都要有
    REQUIRE(nHeadAt >= 0);
    CHECK(nBodyAt < nHeadAt);   // 20261015 ZJH 值先写、记录头后写
    io.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 清 Req
    blk.pollOnce();   // 20261015 ZJH 清回显
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);      // 20261015 ZJH 握手收完
    CHECK(io.peek(kBase + lcbmap::kQueued) == 1);   // 20261015 ZJH 队里剩 1 条
    // 20261015 ZJH 再出一条：3；队空了
    io.poke(kBase + lcbmap::kReq, {10});   // 20261015 ZJH PLC：结果出队
    blk.pollOnce();   // 20261015 ZJH 写结果 3
    CHECK(peekI32(io, kArea + 0) == 3);
    io.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 清 Req
    blk.pollOnce();   // 20261015 ZJH 收完握手
    // 20261015 ZJH 队空：等着；结果到了当拍写
    io.poke(kBase + lcbmap::kReq, {10});   // 20261015 ZJH PLC：结果出队（此时队空）
    blk.pollOnce();   // 20261015 ZJH 回显、开始等
    CHECK(io.peek(kBase + lcbmap::kAck) == 10);
    CHECK(peekI32(io, kArea + 0) == 3);   // 20261015 ZJH 还没变
    blk.resultInbox()->deliver(resultOf(4));   // 20261015 ZJH 等的途中来了结果 4
    blk.pollOnce();   // 20261015 ZJH 当拍写进结果区
    CHECK(peekI32(io, kArea + 0) == 4);
    io.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 清 Req
    blk.pollOnce();   // 20261015 ZJH 收完握手
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);
    CHECK(blk.shownErrorCode() == linecode::kNoError);   // 20261015 ZJH 等到了：没有报错
    // 20261015 ZJH 队空等到超时：回警告 0x4409（原因 10），结果区不动
    io.poke(kBase + lcbmap::kReq, {10});   // 20261015 ZJH PLC：结果出队（队空）
    blk.pollOnce();   // 20261015 ZJH 开始等
    QThread::msleep(80);   // 20261015 ZJH 超过 60 ms 出队超时
    blk.pollOnce();   // 20261015 ZJH 这一拍判超时
    CHECK(blk.shownErrorCode() == linecode::kNoResult);
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 10);
    CHECK(peekI32(io, kArea + 0) == 4);
}

// 20261015 ZJH 自由运行：新结果下一拍就写（中间的被覆盖、不计丢弃）；写成了最近结果号才变；写失败下一拍重写；结果出队回 0x2409
TEST_CASE("Q13d-T5 control block: free-run mode writes the newest result each poll and refuses DequeueResult") {
    quartz::test::AsmMemoryIo io;   // 20261015 ZJH 内存字读写，代替 PLC
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    blk.setResultOptions(dintOptions(false, 10, 1000));   // 20261015 ZJH 自由运行（容量与超时在这里用不到）
    blk.pollOnce();   // 20261015 ZJH 第一拍
    blk.resultInbox()->deliver(resultOf(1));   // 20261015 ZJH 来结果 1
    blk.pollOnce();   // 20261015 ZJH 下一拍直接写进结果区
    // 20261015 ZJH 结果区与最近结果号都是 1
    CHECK(peekI32(io, kArea + 0) == 1);
    CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 1);
    blk.resultInbox()->deliver(resultOf(2));   // 20261015 ZJH 同一拍内连来两条
    blk.resultInbox()->deliver(resultOf(3));   // 20261015 ZJH 2 被覆盖
    blk.pollOnce();   // 20261015 ZJH 只写最新的 3
    // 20261015 ZJH 结果区是 3、值 30；覆盖不算丢弃
    CHECK(peekI32(io, kArea + 0) == 3);
    CHECK(peekI32(io, kArea + 9) == 30);
    CHECK(peekI32(io, kBase + lcbmap::kDropped) == 0);
    io.setFailWrite(true);   // 20261015 ZJH 写不出去：最近结果号不变
    blk.resultInbox()->deliver(resultOf(4));   // 20261015 ZJH 来结果 4
    blk.pollOnce();   // 20261015 ZJH 这一拍写失败
    io.setFailWrite(false);   // 20261015 ZJH 恢复可写，才能读回状态核对
    CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 3);   // 20261015 ZJH 写失败：最近结果号还是 3
    blk.pollOnce();          // 20261015 ZJH 下一拍重写
    // 20261015 ZJH 重写成功：结果区与最近结果号都到 4
    CHECK(peekI32(io, kArea + 0) == 4);
    CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 4);
    io.poke(kBase + lcbmap::kReq, {10});   // 20261015 ZJH PLC 在自由运行下发结果出队
    blk.pollOnce();   // 20261015 ZJH 控制块拒绝
    CHECK(blk.shownErrorCode() == linecode::kDequeueInFreeRun);   // 20261015 ZJH 报 0x2409
}

// 20261015 ZJH 启动 / 单次运行之前读一次迭代参数区（使用位为 1 的交给运行时）；读不到这一拍不回显、下一拍重来；别的命令不读
TEST_CASE("Q13d-T5 control block: start commands read the iteration area first; a failed read retries without echoing") {
    quartz::test::AsmMemoryIo io;   // 20261015 ZJH 内存字读写，代替 PLC
    FakeExec exec;                  // 20261015 ZJH 假执行器，记下收到的参数
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    LineTypeCounts it;              // 20261015 ZJH 迭代参数区每类型预留
    it.nDInt = 2;                   // 20261015 ZJH DINT 2 个
    LineResultOptions opt;          // 20261015 ZJH 控制块结果选项
    opt.layout = LineControlLayout(LineTypeCounts{}, it);   // 20261015 ZJH 迭代参数区：DINT 2 个（结果区只有记录头）
    blk.setResultOptions(opt);   // 20261015 ZJH 交给控制块
    const int nIter = kBase + opt.layout.iterBase();   // 20261015 ZJH 迭代参数区起点
    io.poke(nIter, {0x0002, 0, 0, 7, 0});               // 20261015 ZJH 使用位：位号 1；位号 1 = 7
    blk.pollOnce();   // 20261015 ZJH 第一拍
    io.poke(kBase + lcbmap::kReq, {4});   // 20261015 ZJH 单次运行
    blk.pollOnce();   // 20261015 ZJH 先读迭代参数区，再把命令交给执行器
    // 20261015 ZJH 执行器收到一条命令，参数里带读到的 DINT#1 = 7
    REQUIRE(exec.vecArgs.size() == 1);
    CHECK(exec.vecArgs[0].bIterRead);
    REQUIRE(exec.vecArgs[0].vecIter.size() == 1);
    CHECK(exec.vecArgs[0].vecIter[0].nSlot == 1);
    CHECK(exec.vecArgs[0].vecIter[0].value.toInt() == 7);
    io.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 清 Req
    blk.pollOnce();   // 20261015 ZJH 清 Req 后走两拍：让完成结果与清回显都落地
    blk.pollOnce();   // 20261015 ZJH 第二拍，握手收完
    io.poke(kBase + lcbmap::kReq, {8});   // 20261015 ZJH 停止：不读
    blk.pollOnce();   // 20261015 ZJH 交给执行器
    // 20261015 ZJH 停止命令的参数没有读迭代参数区
    REQUIRE(exec.vecArgs.size() == 2);
    CHECK_FALSE(exec.vecArgs[1].bIterRead);
}

// 20261015 ZJH 结果区按通道单帧上限分笔写
TEST_CASE("Q13d-T5 control block: the result area is written in chunks no larger than the channel frame") {
    quartz::test::AsmMemoryIo io;   // 20261015 ZJH 内存字读写，代替 PLC
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    LineTypeCounts res;             // 20261015 ZJH 结果区每类型预留
    res.nString = 2;   // 20261015 ZJH 记录头 8 + 1 + 32 = 41 个字
    LineResultOptions opt;          // 20261015 ZJH 控制块结果选项
    opt.layout = LineControlLayout(res, LineTypeCounts{});   // 20261015 ZJH 只有结果区
    opt.bDequeue = false;           // 20261015 ZJH 自由运行：结果来了下一拍就写
    opt.nMaxWordsPerRequest = 10;   // 20261015 ZJH 通道一帧最多 10 个字
    blk.setResultOptions(opt);      // 20261015 ZJH 交给控制块
    blk.pollOnce();                 // 20261015 ZJH 第一拍
    io.clearWriteLog();             // 20261015 ZJH 清写序记录，只看写结果这一拍
    blk.resultInbox()->deliver(resultOf(1));   // 20261015 ZJH 来结果 1
    blk.pollOnce();                 // 20261015 ZJH 写结果区
    int nAreaWrites = 0;   // 20261015 ZJH 写进结果区的笔数
    // 20261015 ZJH 遍历每一笔写：只数落在结果区 41 个字里的，且每笔不超 10 个字
    for (const auto& w : io.writeLog()) {
        if (w.first < kArea || w.first >= kArea + 41) continue;   // 20261015 ZJH 不在结果区（状态块等）：跳过
        CHECK(w.second.size() <= 10);
        ++nAreaWrites;   // 20261015 ZJH 结果区笔数加 1
    }
    CHECK(nAreaWrites == 5);   // 20261015 ZJH 值段 33 个字 4 笔 + 记录头 1 笔
    CHECK(peekI32(io, kArea + 0) == 1);   // 20261015 ZJH 记录头里的结果号写对了
}

// 20261015 ZJH 迭代参数区读不到（寄存器只开到它之前）：这一拍作废——不回显、不执行，下一拍重来（不当成断线恢复的遗留命令）
TEST_CASE("Q13d-T5 control block: an unreadable iteration area voids the poll without echoing or executing") {
    LineTypeCounts it;              // 20261015 ZJH 迭代参数区每类型预留
    it.nDInt = 2;                   // 20261015 ZJH DINT 2 个（使用位 1 + 值 4 = 5 个字）
    LineResultOptions opt;          // 20261015 ZJH 控制块结果选项
    opt.layout = LineControlLayout(LineTypeCounts{}, it);   // 20261015 ZJH 结果区只有记录头
    quartz::test::AsmMemoryIo io(kBase + opt.layout.iterBase() + 2);   // 20261015 ZJH 迭代参数区 5 个字只开了 2 个：读越界
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    blk.setResultOptions(opt);      // 20261015 ZJH 交给控制块
    blk.pollOnce();                 // 20261015 ZJH 第一拍
    io.poke(kBase + lcbmap::kReq, {5});   // 20261015 ZJH 启动
    for (int i = 0; i < 3; ++i) blk.pollOnce();   // 20261015 ZJH 连走 3 拍，每拍都读不到迭代参数区
    CHECK(exec.vecCmds.isEmpty());   // 20261015 ZJH 没执行
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);   // 20261015 ZJH 没回显
    // 20261015 ZJH Q13d 评审 A-I3：区读不到不算主通道断——状态块与心跳照写（原来整拍 return，PLC 会判视觉掉线）
    CHECK(blk.linkOk());
    CHECK(io.peek(kBase + lcbmap::kHeartbeat) != 0);
    CHECK(blk.shownErrorCode() == linecode::kNoError);   // 20261015 ZJH 没报遗留命令
    // 20261015 ZJH 一直读不到：过了放弃时限（轮询 20 ms → 1000 ms）就回显、命令不执行、报 0x2801（原因 5），不无限挂着
    QThread::msleep(1100);   // 20261015 ZJH 等过 1000 ms 放弃时限
    blk.pollOnce();          // 20261015 ZJH 这一拍判放弃
    CHECK(exec.vecCmds.isEmpty());                         // 20261015 ZJH 没执行（不照配方值硬跑）
    CHECK(io.peek(kBase + lcbmap::kAck) == 5);             // 20261015 ZJH 回显了：PLC 能走完握手
    CHECK(blk.shownErrorCode() == linecode::kAreaIoFailed);   // 20261015 ZJH 报 0x2801
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 5);           // 20261015 ZJH 原因 = 启动命令码 5
    io.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 清 Req
    blk.pollOnce();   // 20261015 ZJH 清回显
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);   // 20261015 ZJH 握手收完
}

// 20261015 ZJH Q13d 评审 A-I3：PLC 中途放弃（清了 Req）——读迭代参数区失败的计时作废，下一条从头算（不会一来就被放弃）
TEST_CASE("Q13d review control block: clearing the request resets the iteration-area give-up clock") {
    LineTypeCounts it;              // 20261015 ZJH 迭代参数区每类型预留
    it.nDInt = 2;                   // 20261015 ZJH DINT 2 个
    LineResultOptions opt;          // 20261015 ZJH 控制块结果选项
    opt.layout = LineControlLayout(LineTypeCounts{}, it);   // 20261015 ZJH 结果区只有记录头
    quartz::test::AsmMemoryIo io(kBase + opt.layout.iterBase() + 2);   // 20261015 ZJH 读越界
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    blk.setResultOptions(opt);      // 20261015 ZJH 交给控制块
    blk.pollOnce();                 // 20261015 ZJH 第一拍
    io.poke(kBase + lcbmap::kReq, {5});   // 20261015 ZJH PLC：启动
    blk.pollOnce();                         // 20261015 ZJH 第一次读不到：开始计时
    QThread::msleep(1100);                  // 20261015 ZJH 等过放弃时限，但期间不走拍
    io.poke(kBase + lcbmap::kReq, {0});     // 20261015 ZJH PLC 放弃
    blk.pollOnce();                         // 20261015 ZJH 看到 Req 清 0：计时作废
    io.poke(kBase + lcbmap::kReq, {5});     // 20261015 ZJH 再发一次
    blk.pollOnce();                         // 20261015 ZJH 又读不到：重新开始计时
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);   // 20261015 ZJH 从头算：这一拍只是重来，没被当成「早就超时」放弃
    CHECK(blk.shownErrorCode() == linecode::kNoError);   // 20261015 ZJH 没报 0x2801
}

// 20261015 ZJH Q13d 评审 A-I3：出队时结果区一直写不进——到 dequeueTimeoutMs 收尾、报 0x2801，那一条放回队头（下一次出队还是它）
TEST_CASE("Q13d review control block: a result area that cannot be written ends DequeueResult at the timeout and keeps the result") {
    LineTypeCounts res;             // 20261015 ZJH 结果区每类型预留
    res.nDInt = 1;                  // 20261015 ZJH DINT 1 个
    LineResultOptions opt;          // 20261015 ZJH 控制块结果选项（缺省出队模式）
    opt.layout = LineControlLayout(res, LineTypeCounts{});   // 20261015 ZJH 迭代参数区不预留
    opt.nDequeueTimeoutMs = 50;     // 20261015 ZJH 出队超时 50 ms
    quartz::test::AsmMemoryIo io(kBase + LineControlLayout::kResultArea + 2);   // 20261015 ZJH 结果区只开了 2 个字：写越界
    FakeExec exec;                  // 20261015 ZJH 假执行器
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
    blk.setResultOptions(opt);      // 20261015 ZJH 交给控制块
    blk.pollOnce();                 // 20261015 ZJH 第一拍
    LineResultRecord rec;           // 20261015 ZJH 要出队的一条结果
    rec.nResultId = 1;              // 20261015 ZJH 结果号 1
    rec.eState = LineResultState::Completed;   // 20261015 ZJH 已完成
    blk.resultInbox()->deliver(rec);           // 20261015 ZJH 进队
    io.poke(kBase + lcbmap::kReq, {10});       // 20261015 ZJH PLC：结果出队
    blk.pollOnce();                            // 20261015 ZJH 回显并开始写（写越界失败）
    CHECK(io.peek(kBase + lcbmap::kAck) == 10);   // 20261015 ZJH 回显了、在写
    CHECK(blk.linkOk());                           // 20261015 ZJH 区写不进不算主通道断
    QThread::msleep(80);                           // 20261015 ZJH 超过 50 ms 出队超时
    blk.pollOnce();                                // 20261015 ZJH 过了出队超时：收尾
    CHECK(blk.shownErrorCode() == linecode::kAreaIoFailed);   // 20261015 ZJH 报 0x2801
    CHECK(io.peek(kBase + lcbmap::kErrCause) == 10);          // 20261015 ZJH 原因 = 结果出队命令码 10
    CHECK(io.peek(kBase + lcbmap::kQueued) == 1);  // 20261015 ZJH 那一条放回去了
    io.poke(kBase + lcbmap::kReq, {0});            // 20261015 ZJH PLC 清 Req
    blk.pollOnce();                                // 20261015 ZJH 清回显
    CHECK(io.peek(kBase + lcbmap::kAck) == 0);     // 20261015 ZJH 握手收完（PLC 能接着发别的）
}

// 20261015 ZJH Q13d 评审 A-I1 兜底：收件箱收到比已收过的号小的一条（投递乱了序）——最近结果号不倒退；自由运行不拿旧的盖新的
TEST_CASE("Q13d review control block: an out-of-order older result never moves the last result id back") {
    // 20261015 ZJH 出队与自由运行两种模式各跑一遍
    for (const bool bDequeue : {true, false}) {
        INFO("dequeue ", bDequeue);   // 20261015 ZJH 失败时标出是哪种模式
        LineTypeCounts res;           // 20261015 ZJH 结果区每类型预留
        res.nDInt = 1;                // 20261015 ZJH DINT 1 个
        LineResultOptions opt;        // 20261015 ZJH 控制块结果选项
        opt.bDequeue = bDequeue;      // 20261015 ZJH 本轮的模式
        opt.layout = LineControlLayout(res, LineTypeCounts{});   // 20261015 ZJH 迭代参数区不预留
        quartz::test::AsmMemoryIo io(kBase + opt.layout.span());   // 20261015 ZJH 内存刚好开到控制块末尾
        FakeExec exec;                // 20261015 ZJH 假执行器
        LineControlBlock blk(&io, kBase, 20, 500, exec.fn());   // 20261015 ZJH 轮询 20 ms、心跳 500 ms
        blk.setResultOptions(opt);    // 20261015 ZJH 交给控制块
        blk.pollOnce();               // 20261015 ZJH 第一拍
        LineResultRecord r6;          // 20261015 ZJH 新的一条：结果号 6
        r6.nResultId = 6;             // 20261015 ZJH 结果号 6
        r6.eState = LineResultState::Completed;   // 20261015 ZJH 已完成
        LineResultRecord r5 = r6;     // 20261015 ZJH 旧的一条：拷一份再改号
        r5.nResultId = 5;             // 20261015 ZJH 结果号 5
        blk.resultInbox()->deliver(r6);   // 20261015 ZJH 先投新号
        blk.resultInbox()->deliver(r5);   // 20261015 ZJH 晚到的旧号
        blk.pollOnce();                   // 20261015 ZJH 这一拍处理两条
        CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 6);   // 20261015 ZJH 不倒退到 5
        if (!bDequeue) CHECK(peekI32(io, kBase + LineControlLayout::kResultArea) == 6);   // 20261015 ZJH 结果区里是新的那条
    }
}
// 20261015 ZJH Q13d 变异 C14：自由运行的最近结果号是「结果区里那一条」——结果区写不进时不变（先变的话 PLC 会去读旧值）
TEST_CASE("Q13d review control block: in free-run mode the last result id only moves once the result area is written") {
    LineTypeCounts res;
    res.nDInt = 1;
    LineResultOptions opt;
    opt.bDequeue = false;   // 20261015 ZJH 自由运行
    opt.layout = LineControlLayout(res, LineTypeCounts{});
    quartz::test::AsmMemoryIo io(kBase + LineControlLayout::kResultArea);   // 20261015 ZJH 只开到状态块末尾：结果区写不进
    FakeExec exec;
    LineControlBlock blk(&io, kBase, 20, 500, exec.fn());
    blk.setResultOptions(opt);
    blk.pollOnce();
    LineResultRecord rec;
    rec.nResultId = 1;
    rec.eState = LineResultState::Completed;
    blk.resultInbox()->deliver(rec);
    blk.pollOnce();
    blk.pollOnce();
    CHECK(peekI32(io, kBase + lcbmap::kLastResultId) == 0);   // 20261015 ZJH 没写成：还是 0
    CHECK(blk.linkOk());                                       // 20261015 ZJH 区写不进不算主通道断
}
