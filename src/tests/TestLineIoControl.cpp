// 20261018 ZJH Q13e-T2 IO 控制线（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R2、R3、R7、§5 第一条）。
// 用内存 IO 函数表（MemIo.h：用例直接设输入、不回环）+ 记下命令的假执行器 + 手拨时钟，同步调 pollOnce 一拍一拍核：
// 单次运行按住重复、Ready 落起与拉低期、准备配方上升沿与号位（号 0 本地拒、出错锁存与清除）、复位 / 启动 / 停止按沿、起来时已为 1 的不算、
// 在途期间来的沿做完再处理、几根同时的优先级、去抖、清零条件、结果线来自收件箱且先于 Ready 写、读失败不动、写失败重写、停时全写 0
#include <doctest/doctest.h>
#include "IoDevice.h"        // IO 设备
#include "LineIoControl.h"   // 被测
#include "MemIo.h"           // 内存 IO 函数表

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

#include <deque>
#include <memory>

using quartz::test::MemIoBoard;
using quartz::test::memIoFresh;
using quartz::test::memIoVTable;
using quartz::vision::ExposedValue;
using quartz::vision::ExposeType;
using quartz::vision::IoDevice;
using quartz::vision::LineArgs;
using quartz::vision::LineCommand;
using quartz::vision::LineIoControl;
using quartz::vision::LineIoMap;
using quartz::vision::LineIoOptions;
using quartz::vision::LineIoStatus;
using quartz::vision::LineResult;
using quartz::vision::LineResultRecord;
using quartz::vision::LineResultState;
namespace exposeflag = quartz::vision::exposeflag;
namespace linejudge = quartz::vision::linejudge;

namespace {

// 20261018 ZJH 线号：输入 0 单次运行、1 准备配方、2–4 号位（Bit0–2）、5 复位、6 启动连续、7 停止；
// 输出 0 Ready、1 Error、2 ResultState、3 OK、4–5 Result0–1、6 忙、7 运行中
enum : int { kInSingle = 0, kInPrepare = 1, kInBit0 = 2, kInBit1 = 3, kInBit2 = 4, kInReset = 5, kInStartCont = 6, kInStop = 7 };
enum : int { kOutReady = 0, kOutError = 1, kOutResultState = 2, kOutOk = 3, kOutResult0 = 4, kOutResult1 = 5, kOutBusy = 6, kOutRunning = 7 };

LineIoMap fullMap() {
    LineIoMap m;   // 20261018 ZJH 全部信号都接
    m.nStartSingleJob = kInSingle;
    m.nPrepareRecipe = kInPrepare;
    m.vecRecipeBits = {kInBit0, kInBit1, kInBit2};
    m.nReset = kInReset;
    m.nStartContinuous = kInStartCont;
    m.nStop = kInStop;
    m.nReady = kOutReady;
    m.nError = kOutError;
    m.nResultState = kOutResultState;
    m.nOk = kOutOk;
    m.vecResults = {kOutResult0, kOutResult1};
    m.nBusy = kOutBusy;
    m.nRunning = kOutRunning;
    return m;
}

// 20261018 ZJH 产线就绪（不清结果）
LineIoStatus stReady() {
    LineIoStatus st;
    st.bReady = true;
    st.bClearResults = false;
    return st;
}

// 20261018 ZJH 单次运行中
LineIoStatus stSingle() {
    LineIoStatus st;
    st.bRunning = true;
    st.bSingle = true;
    st.bClearResults = false;
    return st;
}

// 20261018 ZJH 一条结果：状态、判定、BOOL 位（位号 → 值，都有效）
LineResultRecord makeRec(LineResultState eState, quint16 nJudge, std::initializer_list<std::pair<int, bool>> lstBools) {
    static quint32 s_nId = 0;   // 20261018 ZJH 结果号递增
    LineResultRecord rec;
    rec.nResultId = ++s_nId;
    rec.eState = eState;
    rec.nJudge = nJudge;
    for (const auto& pr : lstBools) {
        ExposedValue v;
        v.eType = ExposeType::Bool;
        v.nSlot = pr.first;
        v.value = pr.second;
        v.nFlags = exposeflag::kValid | exposeflag::kComputed;
        rec.vecValues.append(v);
    }
    return rec;
}

// 20261018 ZJH 一台内存 IO 板子 + 被测 + 记命令的假执行器 + 手拨时钟
struct IoRig {
    struct Call {
        LineCommand              eCmd = LineCommand::None;   // 20261018 ZJH 命令
        LineArgs                 args;                       // 20261018 ZJH 参数
        LineIoControl::DoneFn    fnDone;                     // 20261018 ZJH 完成回调（用例调）
    };
    MemIoBoard&    board;                // 20261018 ZJH 板子（用例设输入、读输出）
    IoDevice       dev{memIoVTable(), QStringLiteral("IO1")};   // 20261018 ZJH 被测借的设备
    qint64         nNow = 1000;          // 20261018 ZJH 手拨时钟（毫秒）
    std::deque<Call> dqCalls;            // 20261018 ZJH 交出去、还没回的命令
    QVector<LineCommand> vecFailedCmd;   // 20261018 ZJH 报「没做成」的命令
    QStringList    lstFailed;            // 20261018 ZJH 报「没做成」的原因
    std::unique_ptr<LineIoControl> pCtl;  // 20261018 ZJH 被测

    explicit IoRig(const LineIoMap& map = fullMap(), LineIoOptions opt = LineIoOptions{}) : board(memIoFresh("lio")) {
        REQUIRE(dev.open(QStringLiteral("lio"), nullptr));
        pCtl = std::make_unique<LineIoControl>(&dev, map, opt, [this](LineCommand eCmd, const LineArgs& args, LineIoControl::DoneFn fn) {
            dqCalls.push_back(Call{eCmd, args, std::move(fn)});
        });
        pCtl->setNowFnForTest([this] { return nNow; });
        pCtl->setFailedFn([this](LineCommand eCmd, const QString& strWhy) {
            vecFailedCmd.append(eCmd);
            lstFailed << strWhy;
        });
    }
    ~IoRig() { pCtl.reset(); }   // 20261018 ZJH 先毁被测再关设备
    void tick(int nMs = 10) {    // 20261018 ZJH 时钟走 nMs 再走一拍
        nNow += nMs;
        pCtl->pollOnce();
    }
    // 20261018 ZJH 回最早那一条命令
    LineCommand answer(bool bOk = true, const QString& strWhy = QString()) {
        REQUIRE_FALSE(dqCalls.empty());
        Call c = std::move(dqCalls.front());
        dqCalls.pop_front();
        c.fnDone(LineResult{bOk, bOk ? 1u : 0x2401u, strWhy});
        return c.eCmd;
    }
    int out(int nLine) { return board.output(nLine); }   // 20261018 ZJH 线上的输出
    void in(int nLine, bool bOn) { board.setInput(nLine, bOn); }   // 20261018 ZJH 设一根输入
};

}   // namespace

TEST_CASE("Q13e-T2 line io: options are clamped and at most eight recipe bits are kept") {
    LineIoMap m = fullMap();
    m.vecRecipeBits = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};   // 20261018 ZJH 十根号位：只认前八根
    LineIoOptions opt;
    opt.nPollMs = 0;          // 20261018 ZJH 钳到 2
    opt.nDebounceMs = 5000;   // 20261018 ZJH 钳到 1000
    opt.nReadyLowMs = -5;     // 20261018 ZJH 钳到 0
    IoRig rig(m, opt);
    CHECK(rig.pCtl->options().nPollMs == 2);
    CHECK(rig.pCtl->options().nDebounceMs == 1000);
    CHECK(rig.pCtl->options().nReadyLowMs == 0);
    CHECK(rig.pCtl->map().vecRecipeBits.size() == 8);
}

TEST_CASE("Q13e-T2 line io: a held single-job input runs one job after another; Ready drops at acceptance and stays low for readyLowMs") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();   // 20261018 ZJH 第一拍：定基准、全部输出写一遍
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.out(kOutBusy) == 0);
    rig.in(kInSingle, true);
    rig.tick();   // 20261018 ZJH 单次运行为 1、线上 Ready 已是 1 → 受理
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().eCmd == LineCommand::StartSingleJob);
    CHECK_FALSE(rig.dqCalls.front().args.bRecipeIdInUse);   // 20261018 ZJH 不带号、不带迭代参数（设计 R5）
    CHECK(rig.out(kOutReady) == 0);   // 20261018 ZJH 受理那一拍 Ready 落
    CHECK(rig.out(kOutBusy) == 1);
    CHECK(rig.pCtl->commandInFlight());
    // 20261018 ZJH 进 72 就回命令完成；单次运行中
    rig.answer();
    rig.pCtl->setStatus(stSingle());
    rig.tick();
    CHECK_FALSE(rig.pCtl->commandInFlight());
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutRunning) == 1);
    // 20261018 ZJH 结果到、回就绪——做得太快：拉低期（50 ms，从受理起算，此刻 20 ms）没满，Ready 仍为 0，结果线先写好
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));
    rig.pCtl->setStatus(stReady());
    rig.tick();
    CHECK(rig.out(kOutResultState) == 1);
    CHECK(rig.out(kOutOk) == 1);
    CHECK(rig.out(kOutResult0) == 1);
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutBusy) == 1);    // 20261018 ZJH 拉低期里算忙
    CHECK(rig.dqCalls.empty());        // 20261018 ZJH 拉低期里不受理下一单
    rig.tick(40);   // 20261018 ZJH 受理之后 60 ms：Ready 回 1
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.out(kOutBusy) == 0);
    CHECK(rig.dqCalls.empty());   // 20261018 ZJH Ready 回 1 的这一拍不受理：PLC 至少看得到一拍 Ready = 1
    rig.tick();   // 20261018 ZJH 仍按住：再来一单
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().eCmd == LineCommand::StartSingleJob);
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutResultState) == 0);   // 20261018 ZJH 新的一单在处理：ResultState / OK 先落
    CHECK(rig.out(kOutOk) == 0);
    CHECK(rig.out(kOutResult0) == 1);       // 20261018 ZJH 结果线留到新结果来（照 MERLIC）
    // 20261018 ZJH PLC 看到 Ready 落、清掉输入：这一单做完就停
    rig.in(kInSingle, false);
    rig.answer();
    rig.pCtl->setStatus(stSingle());
    rig.tick();
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kNg, {{0, false}}));
    rig.pCtl->setStatus(stReady());
    rig.tick(100);
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.out(kOutResultState) == 1);
    CHECK(rig.out(kOutOk) == 0);   // 20261018 ZJH 判定 NG
    CHECK(rig.out(kOutResult0) == 0);
    rig.tick();
    CHECK(rig.dqCalls.empty());   // 20261018 ZJH 输入清了：不再来
    CHECK(rig.lstFailed.isEmpty());
}

TEST_CASE("Q13e-T2 line io: the single job waits for the line to be ready and for Ready to have been high on the wire") {
    IoRig rig;
    rig.in(kInSingle, false);
    rig.tick();   // 20261018 ZJH 没推过状态：不就绪
    CHECK(rig.out(kOutReady) == 0);
    rig.in(kInSingle, true);
    rig.tick();
    CHECK(rig.dqCalls.empty());   // 20261018 ZJH 不就绪：不受理
    rig.pCtl->setStatus(stReady());
    rig.tick();   // 20261018 ZJH 这一拍才把 Ready 写成 1：不受理
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.dqCalls.empty());
    rig.tick();   // 20261018 ZJH 线上 Ready 已是 1：受理
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().eCmd == LineCommand::StartSingleJob);
}

TEST_CASE("Q13e-T2 line io: prepare recipe on a rising edge reads the bits; number 0 is refused locally and latches Error until a command succeeds") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    // 20261018 ZJH 号 5 = Bit0 + Bit2
    rig.in(kInBit0, true);
    rig.in(kInBit2, true);
    rig.in(kInPrepare, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().eCmd == LineCommand::PrepareRecipe);
    CHECK(rig.dqCalls.front().args.bRecipeIdInUse);
    CHECK(rig.dqCalls.front().args.nRecipeId == 5);
    rig.answer();
    rig.tick();
    rig.tick();   // 20261018 ZJH 按住不重复（沿）
    CHECK(rig.dqCalls.empty());
    CHECK(rig.out(kOutError) == 0);
    // 20261018 ZJH 号位全 0：本地拒（不交给运行时）、Error 锁存、Ready 照样落一下
    rig.in(kInPrepare, false);
    rig.in(kInBit0, false);
    rig.in(kInBit2, false);
    rig.tick(100);
    CHECK(rig.out(kOutReady) == 1);
    rig.in(kInPrepare, true);
    rig.tick();
    CHECK(rig.dqCalls.empty());
    REQUIRE(rig.lstFailed.size() == 1);
    CHECK(rig.vecFailedCmd.front() == LineCommand::PrepareRecipe);
    CHECK(rig.out(kOutError) == 1);
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.pCtl->errorLatched());
    rig.tick(100);
    CHECK(rig.out(kOutReady) == 1);   // 20261018 ZJH 拉低期过了 Ready 回 1；Error 仍锁着
    CHECK(rig.out(kOutError) == 1);
    // 20261018 ZJH 运行时拒了（号不在方案库里）：同样锁存、报原因
    rig.in(kInPrepare, false);
    rig.tick();
    rig.in(kInBit0, true);
    rig.in(kInBit1, true);
    rig.in(kInPrepare, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().args.nRecipeId == 3);
    rig.answer(false, QStringLiteral("no recipe 3"));
    rig.tick();
    CHECK(rig.out(kOutError) == 1);
    CHECK(rig.lstFailed.last() == QStringLiteral("no recipe 3"));
    // 20261018 ZJH 下一条做成了：清锁存
    rig.in(kInPrepare, false);
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().eCmd == LineCommand::Reset);
    rig.answer();
    rig.tick();
    CHECK(rig.out(kOutError) == 0);
    CHECK_FALSE(rig.pCtl->errorLatched());
    // 20261018 ZJH 出错态本身也让 Error 为 1（与锁存无关）
    LineIoStatus st = stReady();
    st.bReady = false;
    st.bError = true;
    rig.pCtl->setStatus(st);
    rig.tick();
    CHECK(rig.out(kOutError) == 1);
}

TEST_CASE("Q13e-T2 line io: reset, start continuous and stop act on rising edges and do not repeat while held") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Reset);
    for (int i = 0; i < 5; ++i) rig.tick();
    CHECK(rig.dqCalls.empty());   // 20261018 ZJH 按住不重复
    rig.in(kInReset, false);
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Reset);   // 20261018 ZJH 回 0 再置 1：再来一次
    rig.in(kInStartCont, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::StartContinuous);
    LineIoStatus st;   // 20261018 ZJH 连续运行中
    st.bRunning = true;
    st.bClearResults = false;
    rig.pCtl->setStatus(st);
    rig.tick();
    CHECK(rig.out(kOutRunning) == 1);
    CHECK(rig.out(kOutReady) == 0);
    rig.in(kInStop, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Stop);
    CHECK(rig.lstFailed.isEmpty());
}

TEST_CASE("Q13e-T2 line io: inputs already high when the line starts are ignored until they return to 0") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.in(kInSingle, true);
    rig.in(kInReset, true);
    rig.in(kInPrepare, true);
    rig.in(kInBit0, true);
    for (int i = 0; i < 5; ++i) rig.tick();
    CHECK(rig.dqCalls.empty());   // 20261018 ZJH 起来时就挂着的：一条都不做
    CHECK(rig.out(kOutReady) == 1);
    // 20261018 ZJH 单次运行回 0 再置 1：认
    rig.in(kInSingle, false);
    rig.tick();
    rig.in(kInSingle, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::StartSingleJob);
    // 20261018 ZJH 复位回 0 再置 1：认
    rig.pCtl->setStatus(stReady());
    rig.in(kInSingle, false);
    rig.tick(100);
    rig.in(kInReset, false);
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Reset);
}

TEST_CASE("Q13e-T2 line io: an edge that arrives while a command is in flight is handled after it; a pulse shorter than that is lost") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);   // 20261018 ZJH 复位在途
    rig.in(kInStop, true);              // 20261018 ZJH 在途期间来的停止
    rig.tick();
    CHECK(rig.dqCalls.size() == 1);     // 20261018 ZJH 在途：不出第二条
    CHECK(rig.answer() == LineCommand::Reset);
    rig.tick();                         // 20261018 ZJH 复位回来了：这一拍处理停止
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.dqCalls.front().eCmd == LineCommand::Stop);
    // 20261018 ZJH 停止在途期间来了又走的启动脉冲：丢
    rig.in(kInStartCont, true);
    rig.tick();
    rig.in(kInStartCont, false);
    rig.tick();
    CHECK(rig.answer() == LineCommand::Stop);
    rig.tick();
    rig.tick();
    CHECK(rig.dqCalls.empty());
}

TEST_CASE("Q13e-T2 line io: simultaneous edges run only the highest priority command; the single job is lowest") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    // 20261018 ZJH 四根同时上升：只做停止，其余丢
    rig.in(kInStop, true);
    rig.in(kInReset, true);
    rig.in(kInBit0, true);
    rig.in(kInPrepare, true);
    rig.in(kInStartCont, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Stop);
    for (int i = 0; i < 3; ++i) rig.tick();
    CHECK(rig.dqCalls.empty());
    // 20261018 ZJH 复位、准备配方、启动同时：复位
    for (int nLine : {kInStop, kInReset, kInPrepare, kInStartCont}) rig.in(nLine, false);
    rig.tick();
    rig.in(kInReset, true);
    rig.in(kInPrepare, true);
    rig.in(kInStartCont, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Reset);
    // 20261018 ZJH 准备配方与启动同时：准备配方
    for (int nLine : {kInReset, kInPrepare, kInStartCont}) rig.in(nLine, false);
    rig.tick();
    rig.in(kInPrepare, true);
    rig.in(kInStartCont, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::PrepareRecipe);
    // 20261018 ZJH 启动与单次运行同时：启动（单次运行最低）
    for (int nLine : {kInPrepare, kInStartCont}) rig.in(nLine, false);
    rig.tick(100);
    rig.in(kInStartCont, true);
    rig.in(kInSingle, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::StartContinuous);
}

TEST_CASE("Q13e-T2 line io: with debounce an input must stay stable for debounceMs before it counts") {
    LineIoOptions opt;
    opt.nDebounceMs = 20;
    IoRig rig(fullMap(), opt);
    rig.pCtl->setStatus(stReady());
    rig.tick();
    // 20261018 ZJH 10 ms 的毛刺：不算
    rig.in(kInReset, true);
    rig.tick();
    rig.in(kInReset, false);
    rig.tick();
    rig.tick(30);
    CHECK(rig.dqCalls.empty());
    // 20261018 ZJH 稳定 20 ms 才算
    rig.in(kInReset, true);
    rig.tick();      // 20261018 ZJH 变了：从这一刻起算
    rig.tick();      // 20261018 ZJH 10 ms
    CHECK(rig.dqCalls.empty());
    rig.tick();      // 20261018 ZJH 20 ms：算
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Reset);
}

TEST_CASE("Q13e-T2 line io: takeover, halt and unprepare clear the result lines, ResultState and OK and they stay clear until a new result") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}, {1, true}}));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 1);
    CHECK(rig.out(kOutOk) == 1);
    CHECK(rig.out(kOutResult0) == 1);
    CHECK(rig.out(kOutResult1) == 1);
    // 20261018 ZJH 接管：就绪位 0、清结果
    LineIoStatus st;
    st.bClearResults = true;
    rig.pCtl->setStatus(st);
    rig.tick();
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutResultState) == 0);
    CHECK(rig.out(kOutOk) == 0);
    CHECK(rig.out(kOutResult0) == 0);
    CHECK(rig.out(kOutResult1) == 0);
    // 20261018 ZJH 清零期间来的结果（界面运行一次）也不写
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));
    rig.tick();
    CHECK(rig.out(kOutResult0) == 0);
    // 20261018 ZJH 交还、回就绪：结果线仍为 0，等新结果
    rig.pCtl->setStatus(stReady());
    rig.tick();
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.out(kOutResultState) == 0);
    CHECK(rig.out(kOutResult0) == 0);
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{1, true}}));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 1);
    CHECK(rig.out(kOutResult0) == 0);   // 20261018 ZJH 这条只有 BOOL 1 位
    CHECK(rig.out(kOutResult1) == 1);
}

TEST_CASE("Q13e-T2 line io: results come from the inbox; aborted / failed and invalid values give 0; result lines are written before Ready") {
    IoRig rig;
    rig.pCtl->setStatus(stSingle());
    rig.tick();   // 20261018 ZJH 第一拍全写一遍
    rig.board.takeWriteLog();
    // 20261018 ZJH 结果与就绪同一拍到：写序 结果线 → ResultState / OK → Ready
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}, {1, true}}));
    rig.pCtl->setStatus(stReady());
    rig.tick();
    const auto vecLog = rig.board.takeWriteLog();
    QVector<int> vecOrder;   // 20261018 ZJH 写了哪些线（按先后）
    for (const auto& pr : vecLog) vecOrder.append(pr.first);
    REQUIRE(vecOrder.contains(kOutReady));
    const qsizetype nReadyAt = vecOrder.indexOf(kOutReady);   // 20261018 ZJH Ready 写在第几笔
    for (int nLine : {kOutResult0, kOutResult1, kOutResultState, kOutOk}) {
        CAPTURE(nLine);
        REQUIRE(vecOrder.contains(nLine));
        CHECK(vecOrder.indexOf(nLine) < nReadyAt);
    }
    CHECK(vecOrder.indexOf(kOutResult0) < vecOrder.indexOf(kOutResultState));
    CHECK(vecOrder.indexOf(kOutRunning) < nReadyAt);
    // 20261018 ZJH 中止：ResultState / OK 为 0，结果线按值
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Aborted, linejudge::kUnknown, {{0, true}}));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 0);
    CHECK(rig.out(kOutOk) == 0);
    CHECK(rig.out(kOutResult0) == 1);
    CHECK(rig.out(kOutResult1) == 0);   // 20261018 ZJH 这条没有 BOOL 1 位
    // 20261018 ZJH 失败、值无效（节点没跑成）：结果线 0
    LineResultRecord rec = makeRec(LineResultState::Failed, linejudge::kUnknown, {{0, true}});
    rec.vecValues[0].nFlags = exposeflag::kNodeFailed;
    rig.pCtl->resultInbox()->deliver(rec);
    rig.tick();
    CHECK(rig.out(kOutResult0) == 0);
    // 20261018 ZJH 别的类型的同位号不算 BOOL
    LineResultRecord recInt = makeRec(LineResultState::Completed, linejudge::kNg, {});
    ExposedValue v;
    v.eType = ExposeType::DInt;
    v.nSlot = 0;
    v.value = 1;
    v.nFlags = exposeflag::kValid;
    recInt.vecValues.append(v);
    rig.pCtl->resultInbox()->deliver(recInt);
    rig.tick();
    CHECK(rig.out(kOutResultState) == 1);
    CHECK(rig.out(kOutOk) == 0);       // 20261018 ZJH 判定 NG
    CHECK(rig.out(kOutResult0) == 0);
}

TEST_CASE("Q13e-T2 line io: entering a single job from any source clears ResultState and OK; outputs are only written when they change") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {}));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 1);
    rig.board.takeWriteLog();
    rig.tick();
    rig.tick();
    CHECK(rig.board.takeWriteLog().empty());   // 20261018 ZJH 没变：一笔都不写
    // 20261018 ZJH 界面 / PLC 起的单次运行：进单次运行那一拍清 ResultState / OK
    rig.pCtl->setStatus(stSingle());
    rig.tick();
    CHECK(rig.out(kOutResultState) == 0);
    CHECK(rig.out(kOutOk) == 0);
    CHECK(rig.out(kOutRunning) == 1);
}

TEST_CASE("Q13e-T2 line io: a read failure does nothing that tick; a write failure is retried and holds Ready low") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    CHECK(rig.pCtl->linkOk());
    // 20261018 ZJH 读不到：这一拍什么都不做、记断开
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = kInStop;
    }
    rig.in(kInReset, true);
    rig.tick();
    CHECK(rig.dqCalls.empty());
    CHECK_FALSE(rig.pCtl->linkOk());
    CHECK_FALSE(rig.pCtl->linkError().isEmpty());
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = -1;
    }
    rig.tick();   // 20261018 ZJH 恢复：断开期间升起的复位按「处理过的 0 → 此刻 1」照做
    REQUIRE(rig.dqCalls.size() == 1);
    CHECK(rig.answer() == LineCommand::Reset);
    CHECK(rig.pCtl->linkOk());
    rig.tick(100);
    REQUIRE(rig.out(kOutReady) == 1);
    // 20261018 ZJH 结果线写不进：Ready 拉低（PLC 不能在结果没写好时看到 Ready 为 1）、下一拍重写
    LineIoStatus st = stSingle();
    rig.pCtl->setStatus(st);
    rig.tick();
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailWriteLine = kOutResult0;
    }
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));
    rig.pCtl->setStatus(stReady());
    rig.tick();
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutResult0) == 0);
    CHECK_FALSE(rig.pCtl->linkOk());
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailWriteLine = -1;
    }
    rig.tick();
    CHECK(rig.out(kOutResult0) == 1);
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.pCtl->linkOk());
}

TEST_CASE("Q13e-T2 line io: start runs the polling thread and stop writes every output to 0") {
    IoRig rig;
    rig.pCtl->setNowFnForTest({});   // 20261018 ZJH 真线程用真时钟
    rig.pCtl->setStatus(stReady());
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));
    REQUIRE(rig.pCtl->start(nullptr));
    QString strErr;
    CHECK_FALSE(rig.pCtl->start(&strErr));   // 20261018 ZJH 已在跑
    CHECK_FALSE(strErr.isEmpty());
    QElapsedTimer t;
    t.start();
    while (rig.out(kOutReady) != 1 && t.elapsed() < 3000) QThread::msleep(2);
    REQUIRE(rig.out(kOutReady) == 1);
    REQUIRE(rig.out(kOutResult0) == 1);
    rig.pCtl->stop();
    for (int nLine = 0; nLine < 8; ++nLine) {
        CAPTURE(nLine);
        CHECK(rig.out(nLine) == 0);
    }
    rig.pCtl->stop();   // 20261018 ZJH 幂等
}

TEST_CASE("Q13e-T2 line io: start refuses a device that is not open") {
    MemIoBoard& board = memIoFresh("lio-closed");
    (void)board;
    IoDevice dev(memIoVTable(), QStringLiteral("IO9"));   // 20261018 ZJH 没开
    LineIoControl ctl(&dev, fullMap(), LineIoOptions{}, {});
    QString strErr;
    CHECK_FALSE(ctl.start(&strErr));
    CHECK_FALSE(strErr.isEmpty());
}

// =====================================================================================
// 20261018 ZJH Q13e 评审修正（review-a / review-b）：写序分方向、定基准前不就绪、拉低期含去抖且至少一拍、作业号判新单、
// 写失败只挡上升沿、输入久读不到落 Ready、已在目标状态的停止 / 启动连续算做成、状态换算表、各处变异缺口
// =====================================================================================
namespace {

// 20261018 ZJH 写序里某根线第一次写成某值是第几笔（没有 = -1）
int writeAt(const std::vector<std::pair<int, int>>& vec, int nLine, int nValue) {
    for (size_t i = 0; i < vec.size(); ++i) {
        if (vec[i].first == nLine && vec[i].second == nValue) return static_cast<int>(i);
    }
    return -1;
}

// 20261018 ZJH 单次运行中、带作业号
LineIoStatus stSingleJob(quint32 nJobId) {
    LineIoStatus st = stSingle();
    st.nJobId = nJobId;
    return st;
}

// 20261018 ZJH 一条带作业号的已完成结果
LineResultRecord recOfJob(quint32 nJobId, quint16 nJudge, std::initializer_list<std::pair<int, bool>> lstBools) {
    LineResultRecord rec = makeRec(LineResultState::Completed, nJudge, lstBools);
    rec.nJobId = nJobId;
    return rec;
}

}   // namespace

TEST_CASE("Q13e review line io: when a held single job is accepted Ready falls first, before ResultState and OK (A-I1); when it rises it is written last") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInSingle, true);
    rig.tick();                                  // 20261018 ZJH 第一单受理
    REQUIRE(rig.dqCalls.size() == 1);
    rig.answer();
    rig.pCtl->setStatus(stSingleJob(1));
    rig.tick();
    rig.pCtl->resultInbox()->deliver(recOfJob(1, linejudge::kOk, {{0, true}}));
    rig.pCtl->setStatus(stReady());
    rig.tick(100);                               // 20261018 ZJH 第一单做完：Ready 回 1、ResultState / OK 为 1
    REQUIRE(rig.out(kOutReady) == 1);
    REQUIRE(rig.out(kOutResultState) == 1);
    rig.board.takeWriteLog();
    rig.tick();                                  // 20261018 ZJH 仍按着：受理第二单——Ready 由 1 落 0
    REQUIRE(rig.dqCalls.size() == 1);
    const auto vecLog = rig.board.takeWriteLog();
    const int nReady0 = writeAt(vecLog, kOutReady, 0);
    REQUIRE(nReady0 >= 0);
    CHECK(nReady0 < writeAt(vecLog, kOutResultState, 0));   // 20261018 ZJH 落的时候 Ready 最先
    CHECK(nReady0 < writeAt(vecLog, kOutOk, 0));
    CHECK(nReady0 < writeAt(vecLog, kOutBusy, 1));
    CHECK(nReady0 == 0);
}

TEST_CASE("Q13e review line io: if Ready cannot be lowered nothing else is written that tick; the next tick lowers it first") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));
    rig.tick();
    REQUIRE(rig.out(kOutReady) == 1);
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailWriteLine = kOutReady;
    }
    LineIoStatus st;   // 20261018 ZJH 接管：Ready 要落、结果线要清
    st.bClearResults = true;
    rig.pCtl->setStatus(st);
    rig.board.takeWriteLog();
    rig.tick();
    CHECK(rig.board.takeWriteLog().empty());     // 20261018 ZJH Ready 落不下来：结果线也不动
    CHECK(rig.out(kOutResultState) == 1);
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailWriteLine = -1;
    }
    rig.tick();
    const auto vecLog = rig.board.takeWriteLog();
    REQUIRE_FALSE(vecLog.empty());
    CHECK(vecLog.front() == std::make_pair(static_cast<int>(kOutReady), 0));   // 20261018 ZJH 先落 Ready
    CHECK(rig.out(kOutResultState) == 0);
}

TEST_CASE("Q13e review line io: Ready stays 0 until the inputs have been read once (A-I3)") {
    IoRig rig;
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.bFailRead = true;
    }
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.tick();
    CHECK(rig.out(kOutReady) == 0);              // 20261018 ZJH 没定基准：不就绪
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.bFailRead = false;
    }
    rig.tick();
    CHECK(rig.out(kOutReady) == 1);
}

TEST_CASE("Q13e review line io: the Ready low window includes the debounce, so a PLC that drops the input after seeing Ready fall gets exactly one job (A-I4)") {
    LineIoOptions opt;
    opt.nDebounceMs = 100;
    opt.nReadyLowMs = 50;
    IoRig rig(fullMap(), opt);
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInSingle, true);
    for (int i = 0; i < 11 && rig.dqCalls.empty(); ++i) rig.tick();   // 20261018 ZJH 去抖 100 ms 之后受理
    REQUIRE(rig.dqCalls.size() == 1);
    rig.answer();                                 // 20261018 ZJH 做得很快
    rig.pCtl->setStatus(stReady());
    rig.tick(20);                                 // 20261018 ZJH PLC 看到 Ready 落、20 ms 后撤输入
    rig.in(kInSingle, false);
    for (int i = 0; i < 30; ++i) rig.tick();      // 20261018 ZJH 走 300 ms
    CHECK(rig.dqCalls.empty());                   // 20261018 ZJH 只一单
    CHECK(rig.out(kOutReady) == 1);
}

TEST_CASE("Q13e review line io: with readyLowMs 0 a local refusal still drops Ready for one tick (A-I5); the low window boundary is exclusive (C1)") {
    {
        LineIoOptions opt;
        opt.nReadyLowMs = 0;
        IoRig rig(fullMap(), opt);
        rig.pCtl->setStatus(stReady());
        rig.tick();
        rig.in(kInPrepare, true);                 // 20261018 ZJH 号位全 0
        rig.tick();
        CHECK(rig.out(kOutReady) == 0);           // 20261018 ZJH 那一拍落
        CHECK(rig.out(kOutError) == 1);
        rig.tick();
        CHECK(rig.out(kOutReady) == 1);           // 20261018 ZJH 下一拍回
    }
    {
        IoRig rig;                                // 20261018 ZJH 缺省拉低 50 ms
        rig.pCtl->setStatus(stReady());
        rig.tick();
        rig.in(kInReset, true);
        rig.tick();                               // 20261018 ZJH 受理（t0）
        rig.answer();
        rig.tick(49);                             // 20261018 ZJH t0 + 49：还在拉低期
        CHECK(rig.out(kOutReady) == 0);
        rig.tick(1);                              // 20261018 ZJH t0 + 50：过了
        CHECK(rig.out(kOutReady) == 1);
    }
}

TEST_CASE("Q13e review line io: a command in flight longer than the low window keeps Ready 0 and busy 1 (C2 / C3); a busy line holds a waiting single job even with Ready on the wire (C14)") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    rig.tick(100);
    rig.tick(100);                                // 20261018 ZJH 复位挂着 200 ms 不回
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutBusy) == 1);
    rig.answer();
    rig.tick();
    REQUIRE(rig.out(kOutReady) == 1);
    // 20261018 ZJH 线上 Ready 已是 1，产线被别的来源带成忙：按着的单次运行不受理
    LineIoStatus st = stReady();
    st.bReady = false;
    rig.pCtl->setStatus(st);
    rig.in(kInSingle, true);
    rig.tick();
    CHECK(rig.dqCalls.empty());
    CHECK(rig.out(kOutReady) == 0);
}

TEST_CASE("Q13e review line io: a new job id clears ResultState / OK even without a gap in the single state, and an older job's record only refreshes the result lines (A-M5); the single state is tracked between ticks (C17)") {
    IoRig rig;
    rig.pCtl->setStatus(stSingleJob(1));
    rig.tick();
    rig.pCtl->resultInbox()->deliver(recOfJob(1, linejudge::kOk, {{0, true}}));
    rig.tick();                                   // 20261018 ZJH 第 1 单的结果到（状态仍是单次运行 1）
    CHECK(rig.out(kOutResultState) == 1);
    rig.tick();                                   // 20261018 ZJH 同一单再走一拍：不当成新的一单
    CHECK(rig.out(kOutResultState) == 1);
    // 20261018 ZJH 两拍之间第 1 单回了就绪、第 2 单又开始：作业号变了 = 新的一单
    rig.pCtl->setStatus(stSingleJob(2));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 0);
    CHECK(rig.out(kOutResult0) == 1);             // 20261018 ZJH 结果线留到新结果来
    // 20261018 ZJH 处理中才到一条第 1 单的记录：只刷结果线
    rig.pCtl->resultInbox()->deliver(recOfJob(1, linejudge::kOk, {{0, false}, {1, true}}));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 0);
    CHECK(rig.out(kOutOk) == 0);
    CHECK(rig.out(kOutResult1) == 1);
    rig.pCtl->resultInbox()->deliver(recOfJob(2, linejudge::kOk, {{0, true}}));
    rig.pCtl->setStatus(stReady());
    rig.tick();
    CHECK(rig.out(kOutResultState) == 1);
    CHECK(rig.out(kOutOk) == 1);
}

TEST_CASE("Q13e review line io: a write failure does not lower a Ready that is already high (B-M4); a failed result record gives ResultState 0 (C19)") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    REQUIRE(rig.out(kOutReady) == 1);
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailWriteLine = kOutResult0;
    }
    rig.board.takeWriteLog();
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));   // 20261018 ZJH 别的来源做得太快、两拍之间就回了就绪
    rig.tick();
    CHECK(rig.out(kOutReady) == 1);               // 20261018 ZJH 已经是 1 的不拉低（不出一个假的落沿）
    CHECK(writeAt(rig.board.takeWriteLog(), kOutReady, 0) < 0);
    CHECK_FALSE(rig.pCtl->linkOk());
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailWriteLine = -1;
    }
    rig.tick();
    CHECK(rig.out(kOutResult0) == 1);
    CHECK(rig.out(kOutResultState) == 1);
    rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Failed, linejudge::kUnknown, {}));
    rig.tick();
    CHECK(rig.out(kOutResultState) == 0);
}

TEST_CASE("Q13e review line io: inputs unreadable for longer than max(100 ms, 3 ticks) drop Ready, a short failure does not (B-M6); a read-failure tick accepts no single job (C27)") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    REQUIRE(rig.out(kOutReady) == 1);
    rig.in(kInSingle, true);
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = kInStop;
    }
    for (int i = 0; i < 5; ++i) rig.tick();       // 20261018 ZJH 读不到 40 ms：Ready 照旧、也不受理
    CHECK(rig.out(kOutReady) == 1);
    CHECK(rig.dqCalls.empty());
    for (int i = 0; i < 7; ++i) rig.tick();       // 20261018 ZJH 读不到 110 ms：Ready 落
    CHECK(rig.out(kOutReady) == 0);
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = -1;
    }
    rig.tick();                                   // 20261018 ZJH 读回来：Ready 回 1（这一拍按旧的线上 Ready 不受理）
    CHECK(rig.out(kOutReady) == 1);
    rig.tick();
    CHECK(rig.dqCalls.size() == 1);
}

TEST_CASE("Q13e review line io: a stop while not running and a start continuous while running continuously are done, not latched (B-I2); a start refused during a single job latches") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInStop, true);                        // 20261018 ZJH 「保险起见先停一次」
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    rig.answer(false, QStringLiteral("not running"));
    rig.tick();
    CHECK_FALSE(rig.pCtl->errorLatched());
    CHECK(rig.out(kOutError) == 0);
    CHECK(rig.lstFailed.isEmpty());
    LineIoStatus st;                              // 20261018 ZJH 连续运行中
    st.bRunning = true;
    st.bClearResults = false;
    rig.pCtl->setStatus(st);
    rig.in(kInStartCont, true);
    rig.tick(100);
    REQUIRE(rig.dqCalls.size() == 1);
    rig.answer(false, QStringLiteral("already running"));
    rig.tick();
    CHECK_FALSE(rig.pCtl->errorLatched());
    // 20261018 ZJH 单次运行中来的启动连续被拒：不是「已在目标状态」，锁存
    rig.in(kInStartCont, false);
    rig.pCtl->setStatus(stSingleJob(3));
    rig.tick(100);
    rig.in(kInStartCont, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    rig.answer(false, QStringLiteral("single running"));
    rig.tick();
    CHECK(rig.pCtl->errorLatched());
    CHECK(rig.lstFailed.size() == 1);
}

// 20261029 ZJH 审核 A2-11：界面接管、产线停着时，PLC 在 stop 线上给上升沿——运行时回「界面已接管」（0x2403），但产线已在 PLC 要的状态，
// 照 line-io.md §3 算做成：不锁存 Error、不报没做成（§5 已写明这一例外）。不在目标状态的启动连续照 §5 算没做成、锁存 Error
TEST_CASE("Audit A2-11 line io: during a takeover a stop while already stopped counts as done (the section 3 exception noted in section 5); a start continuous is refused and latches Error") {
    using quartz::vision::LineState;          // 20261029 ZJH 产线状态（造接管时的状态快照）
    using quartz::vision::lineIoStatusOf;     // 20261029 ZJH 运行时状态 → 控制线状态（同组合根的换算）
    using quartz::vision::lineStatusBits;     // 20261029 ZJH 状态位字（接管时就绪位为 0）
    namespace linecode = quartz::vision::linecode;   // 20261029 ZJH 运行时回的错误码
    IoRig rig;   // 20261029 ZJH 板子 + 被测 + 假执行器
    // 20261029 ZJH 回最早那一条命令：照运行时接管期间的回法——没做成、0x2403「界面已接管」
    const auto answerTakenOver = [&rig] {
        REQUIRE_FALSE(rig.dqCalls.empty());   // 20261029 ZJH 要有在途的命令
        IoRig::Call c = std::move(rig.dqCalls.front());   // 20261029 ZJH 取出最早那条
        rig.dqCalls.pop_front();                          // 20261029 ZJH 从在途表摘掉
        c.fnDone(LineResult{false, linecode::kFrontendAccess, QStringLiteral("界面已接管（eng）：IO 命令不执行")});   // 20261029 ZJH 回拒
        return c.eCmd;   // 20261029 ZJH 交回是哪条命令
    };   // 20261029 ZJH 回拒的小工具到此
    // 20261029 ZJH 界面接管、产线停在就绪：控制线看到的 Ready 为 0、没在跑
    const LineIoStatus stTaken = lineIoStatusOf(LineState::Ready, lineStatusBits(LineState::Ready, false, true), true, 0);   // 20261029 ZJH 不忙、接管着、没有作业
    REQUIRE_FALSE(stTaken.bReady);     // 20261029 ZJH 前提：接管期间就绪位为 0
    REQUIRE_FALSE(stTaken.bRunning);   // 20261029 ZJH 前提：停着
    rig.pCtl->setStatus(stTaken);   // 20261029 ZJH 推给控制线
    rig.tick();   // 20261029 ZJH 基准拍（读成输入）
    // 20261029 ZJH 这段测：停着时来的停止——交给运行时、被回 0x2403，按「已在目标状态」算做成：不锁存、Error 0、不报没做成
    rig.in(kInStop, true);   // 20261029 ZJH stop 上升沿
    rig.tick();              // 20261029 ZJH 这一拍出命令
    REQUIRE(rig.dqCalls.size() == 1);                 // 20261029 ZJH 接管期间沿命令照样交给运行时
    CHECK(answerTakenOver() == LineCommand::Stop);    // 20261029 ZJH 交出去的是停止，回「界面已接管」
    rig.tick();   // 20261029 ZJH 收结果的那一拍
    CHECK_FALSE(rig.pCtl->errorLatched());   // 20261029 ZJH 已在目标状态：不锁存
    CHECK(rig.out(kOutError) == 0);          // 20261029 ZJH 线上 Error 仍为 0
    CHECK(rig.lstFailed.isEmpty());          // 20261029 ZJH 不报没做成
    // 20261029 ZJH 这段测：同样接管、停着，来的是启动连续——不在目标状态，照 §5 算没做成：锁存 Error、报没做成
    rig.in(kInStop, false);   // 20261029 ZJH stop 回 0
    rig.tick(100);            // 20261029 ZJH 过拉低期
    rig.in(kInStartCont, true);   // 20261029 ZJH startContinuous 上升沿
    rig.tick();                   // 20261029 ZJH 这一拍出命令
    REQUIRE(rig.dqCalls.size() == 1);                           // 20261029 ZJH 交给了运行时
    CHECK(answerTakenOver() == LineCommand::StartContinuous);   // 20261029 ZJH 交出去的是启动连续，回「界面已接管」
    rig.tick();   // 20261029 ZJH 收结果的那一拍
    CHECK(rig.pCtl->errorLatched());   // 20261029 ZJH 没做成：锁存
    CHECK(rig.out(kOutError) == 1);    // 20261029 ZJH 线上 Error 置 1
    REQUIRE(rig.vecFailedCmd.size() == 1);                              // 20261029 ZJH 报了一条没做成
    CHECK(rig.vecFailedCmd.first() == LineCommand::StartContinuous);   // 20261029 ZJH 报的是启动连续
}

TEST_CASE("Q13e review line io: a successful command clears the latch and busy before Ready rises in the same tick (C24); a callback from before a restart is not taken for the new command (C29)") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    rig.in(kInPrepare, true);                     // 20261018 ZJH 号位全 0：锁存
    rig.tick();
    rig.in(kInPrepare, false);
    rig.tick(100);
    REQUIRE(rig.out(kOutError) == 1);
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    rig.board.takeWriteLog();
    rig.answer();
    rig.tick(100);                                // 20261018 ZJH 复位回来、拉低期也过了：Error 落、忙落、Ready 起同一拍
    const auto vecLog = rig.board.takeWriteLog();
    const int nReady1 = writeAt(vecLog, kOutReady, 1);
    REQUIRE(nReady1 >= 0);
    CHECK(writeAt(vecLog, kOutError, 0) >= 0);
    CHECK(writeAt(vecLog, kOutError, 0) < nReady1);
    CHECK(writeAt(vecLog, kOutBusy, 0) < nReady1);
    // 20261018 ZJH 重起之前交出去的命令晚到的回调：不当成重起之后那一条的
    rig.in(kInReset, false);
    rig.tick();
    rig.in(kInReset, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);
    IoRig::Call old = std::move(rig.dqCalls.front());   // 20261018 ZJH 重起之前那一条（还没回）
    rig.dqCalls.pop_front();
    REQUIRE(rig.pCtl->start(nullptr));            // 20261018 ZJH 重起（状态回到「刚起来」）
    rig.pCtl->stop();
    rig.in(kInReset, false);
    rig.tick();                                   // 20261018 ZJH 重起后第一拍：定基准
    rig.in(kInStop, true);
    rig.tick();
    REQUIRE(rig.dqCalls.size() == 1);             // 20261018 ZJH 新的一条（停止）在途
    old.fnDone(LineResult{false, 0x2401u, QStringLiteral("stale")});
    rig.tick();
    CHECK(rig.pCtl->commandInFlight());           // 20261018 ZJH 旧回调没把新命令收掉
    CHECK_FALSE(rig.pCtl->errorLatched());
    CHECK(rig.answer() == LineCommand::Stop);
    rig.tick();
    CHECK_FALSE(rig.pCtl->commandInFlight());
}

TEST_CASE("Q13e review line io: stop writes Ready first (C33); options clamp their upper bounds (C34)") {
    {
        IoRig rig;
        rig.pCtl->setNowFnForTest({});
        rig.pCtl->setStatus(stReady());
        rig.pCtl->resultInbox()->deliver(makeRec(LineResultState::Completed, linejudge::kOk, {{0, true}}));
        REQUIRE(rig.pCtl->start(nullptr));
        QElapsedTimer t;
        t.start();
        while (rig.out(kOutReady) != 1 && t.elapsed() < 3000) QThread::msleep(2);
        REQUIRE(rig.out(kOutReady) == 1);
        rig.board.takeWriteLog();
        rig.pCtl->stop();
        const auto vecLog = rig.board.takeWriteLog();
        REQUIRE_FALSE(vecLog.empty());
        CHECK(vecLog.front() == std::make_pair(static_cast<int>(kOutReady), 0));
    }
    {
        LineIoOptions opt;
        opt.nPollMs = 5000;
        opt.nDebounceMs = -1;
        opt.nReadyLowMs = 99999;
        IoRig rig(fullMap(), opt);
        CHECK(rig.pCtl->options().nPollMs == 1000);
        CHECK(rig.pCtl->options().nDebounceMs == 0);
        CHECK(rig.pCtl->options().nReadyLowMs == 5000);
    }
}

TEST_CASE("Q13e review line io: lineIoStatusOf maps every line state with and without a takeover (B-I6)") {
    using quartz::vision::LineState;
    using quartz::vision::lineIoStatusOf;
    using quartz::vision::lineStatusBits;
    const LineState arr[] = {LineState::Preoperational, LineState::Initialized, LineState::Ready, LineState::SingleExecution,
                             LineState::Running, LineState::Error, LineState::Halted};
    for (const LineState e : arr) {
        for (const bool bTaken : {false, true}) {
            CAPTURE(static_cast<int>(e));
            CAPTURE(bTaken);
            const quint16 nBits = lineStatusBits(e, false, bTaken);   // 20261018 ZJH 不忙
            const LineIoStatus st = lineIoStatusOf(e, nBits, bTaken, 7);
            CHECK(st.bReady == (e == LineState::Ready && !bTaken));
            CHECK(st.bError == (e == LineState::Error));
            CHECK(st.bRunning == (e == LineState::Running || e == LineState::SingleExecution));
            CHECK(st.bSingle == (e == LineState::SingleExecution));
            CHECK(st.bClearResults == (bTaken || e == LineState::Halted || e == LineState::Initialized || e == LineState::Preoperational));
            CHECK(st.nJobId == 7u);
        }
    }
    // 20261018 ZJH 就绪但忙：不就绪
    CHECK_FALSE(lineIoStatusOf(LineState::Ready, lineStatusBits(LineState::Ready, true, false), false, 0).bReady);
}

// 20261018 ZJH Q13e 变异 C11：轮询周期大时久读不到的门槛按 3 拍算（50 ms 一拍 → 150 ms），不是固定的 100 ms
TEST_CASE("Q13e review line io: with a 50 ms poll the read-stale threshold is three ticks, 150 ms, not 100 ms (B-M6)") {
    LineIoOptions opt;
    opt.nPollMs = 50;
    IoRig rig(fullMap(), opt);
    rig.pCtl->setStatus(stReady());
    rig.tick(50);
    REQUIRE(rig.out(kOutReady) == 1);
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = kInStop;
    }
    rig.tick(50);                                 // 20261018 ZJH 读不到的第一拍（起点）
    rig.tick(50);
    rig.tick(50);                                 // 20261018 ZJH 读不到 100 ms：不到 3 拍，Ready 照旧
    CHECK(rig.out(kOutReady) == 1);
    rig.tick(50);                                 // 20261018 ZJH 150 ms = 3 拍：落
    CHECK(rig.out(kOutReady) == 0);
}

// 20261018 ZJH Q13e 变异 C27：单次运行按着、上一单做完、Ready 回 1 之后的那一拍读不到输入——这一拍不得凭上一拍读到的电平受理下一单
TEST_CASE("Q13e review line io: a read-failure tick right after Ready came back does not accept the held single job on stale levels (C27)") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    REQUIRE(rig.out(kOutReady) == 1);
    rig.in(kInSingle, true);
    rig.tick();                                   // 20261018 ZJH 第一单受理
    REQUIRE(rig.dqCalls.size() == 1);
    rig.answer();
    rig.tick(100);                                // 20261018 ZJH 收完成、过了拉低期：Ready 回 1（这一拍不受理下一单）
    REQUIRE(rig.out(kOutReady) == 1);
    REQUIRE(rig.dqCalls.empty());
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = kInStop;        // 20261018 ZJH 读不到（单次运行那根上一拍读到的是 1）
    }
    rig.tick();
    CHECK(rig.dqCalls.empty());                   // 20261018 ZJH 读失败的一拍不出命令（不凭旧电平）
    {
        std::lock_guard<std::mutex> lock(rig.board.mutex);
        rig.board.nFailReadLine = -1;
    }
    rig.tick();
    CHECK(rig.dqCalls.size() == 1);               // 20261018 ZJH 读回来：照常受理下一单
}

// 20261018 ZJH Q13e 变异 C28（评审 A-I2）：运行时先推状态、再回完成——收到「命令回了」那一拍取的状态至少是回完成那一刻的。
// 单线程走拍造不出两步之间的窗口，借失败回调（在收在途命令里同步调）当钩子：回调里把状态推成出错，这一拍 Ready 不得按旧的就绪升起
TEST_CASE("Q13e review line io: the status used in the tick that collects a finished command is at least as new as the completion (A-I2)") {
    IoRig rig;
    rig.pCtl->setStatus(stReady());
    rig.tick();
    REQUIRE(rig.out(kOutReady) == 1);
    rig.in(kInReset, true);
    rig.tick();                                   // 20261018 ZJH 复位受理（在途）
    REQUIRE(rig.dqCalls.size() == 1);
    REQUIRE(rig.out(kOutReady) == 0);
    rig.pCtl->setFailedFn([&rig](LineCommand, const QString&) {
        LineIoStatus st;                          // 20261018 ZJH 复位没成、产线进了出错态（运行时推状态在回完成之前）
        st.bError = true;
        st.bClearResults = false;
        rig.pCtl->setStatus(st);
    });
    rig.answer(false, QStringLiteral("装不上"));
    rig.tick(100);                                // 20261018 ZJH 收到没做成：这一拍按出错态写，Ready 不升
    CHECK(rig.out(kOutReady) == 0);
    CHECK(rig.out(kOutError) == 1);
}
