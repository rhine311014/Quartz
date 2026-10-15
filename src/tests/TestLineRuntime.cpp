// 20261015 ZJH Q13a-T1 产线运行时（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §2、§3、§5）。
// 假步骤（同 TestRecipeManager 的做法）：每一步记次数、可设失败；「装配器在不在跑」由假步骤维护，状态由运行时按它推出。
// 覆盖：命令 × 状态准拒表（照 MERLIC BadNotExecutable）、开机、启动失败进出错态与报警、复位、停机、优雅停止（等动作 / 超时转中止）、中止、
// 忙时拒（含嵌套事件循环里排进来的命令）、重装三种策略、换型保持原运行态与出错判定、写入权限矩阵、接管 / 交还与自动交还、状态码与状态位、审计执行者
#include <doctest/doctest.h>
#include "LineRuntime.h"     // 被测
#include "RecipeManager.h"   // 换型接入
#include "Solution.h"        // 空方案（换型的假装载器）

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>
#include <QTimer>

#include <functional>
#include <memory>
#include <string>

using quartz::vision::LineArgs;
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineState;
using quartz::vision::LineSteps;
using quartz::vision::ReassemblePolicy;
using quartz::vision::ReleaseReason;
using quartz::vision::TakeOverOrigin;
namespace linecode = quartz::vision::linecode;
namespace linebits = quartz::vision::linebits;

namespace {

// 20261015 ZJH 转事件循环直到条件成立（优雅停止的定时器要它）
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;   // 20261015 ZJH 计时
    t.start();
    while (!fn() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);   // 20261015 ZJH 让定时器跑
        QThread::msleep(1);
    }
    return fn();   // 20261015 ZJH 最后再看一次
}

// 20261015 ZJH 一条审计
struct AuditRow {
    QString strUser;   // 20261015 ZJH 记在谁头上
    QString strWhat;   // 20261015 ZJH 做了什么
    QString strFrom;   // 20261015 ZJH 从
    QString strTo;     // 20261015 ZJH 到
};

// 20261015 ZJH 假产线：每一步记次数、可设失败
struct FakeLine {
    bool    bStarted = false;                                // 20261015 ZJH 装配器在跑
    bool    bHasStations = true;                             // 20261015 ZJH 有工位
    bool    bAssembleOk = true;                              // 20261015 ZJH 装配成不成
    QString strAssembleErr = QStringLiteral("assemble broke");
    bool    bStartOk = true;                                 // 20261015 ZJH 起不起得来
    QString strStartErr = QStringLiteral("camera A failed");
    bool    bBeforeStartOk = true;                           // 20261015 ZJH 启动前钩子成不成
    QString strBusyAction;                                   // 20261015 ZJH 非空 = 有动作在跑
    int     nAssemble = 0, nStart = 0, nStop = 0, nRelease = 0, nQuiesce = 0, nBefore = 0, nAfter = 0;   // 20261015 ZJH 次数
    int     nStopRebuild = 0;                                // 20261015 ZJH 重装 / 复位前的停（Q13a 评审 A-I4）
    bool    bLastAlign = true;                               // 20261015 ZJH 最近一次起要不要起对位
    std::function<void()> fnDuringStart;                     // 20261015 ZJH 起的时候顺手做的事（嵌套事件循环）
    std::function<void()> fnDuringBefore;                    // 20261015 ZJH 启动前钩子里做的事（重装）

    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString* pErr) {
            ++nAssemble;
            bStarted = false;   // 20261015 ZJH 装配器 build 之前总是停着的
            if (!bAssembleOk) {
                if (pErr) *pErr = strAssembleErr;
                return false;
            }
            return true;
        };
        s.fnStart = [this](bool bAlign, QString* pErr) {
            ++nStart;
            bLastAlign = bAlign;
            if (fnDuringStart) fnDuringStart();
            if (!bStartOk) {
                if (pErr) *pErr = strStartErr;
                return false;   // 20261015 ZJH 失败自己回滚到停着（bStarted 仍假）
            }
            bStarted = true;
            return true;
        };
        s.fnStop = [this] { ++nStop; bStarted = false; };
        s.fnStopForRebuild = [this] { ++nStopRebuild; bStarted = false; };
        s.fnRelease = [this] { ++nRelease; bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [this] { return bHasStations; };
        s.fnBusyAction = [this] { return strBusyAction; };
        s.fnQuiesce = [this] { ++nQuiesce; };
        s.fnBeforeStart = [this](QString* pErr) {
            ++nBefore;
            if (fnDuringBefore) fnDuringBefore();
            if (!bBeforeStartOk) {
                if (pErr) *pErr = QStringLiteral("flush failed");
                return false;
            }
            return true;
        };
        s.fnAfterAssemble = [this] { ++nAfter; };
        return s;
    }
};

// 20261015 ZJH 一套：假产线 + 运行时 + 记下的审计与报警
struct Rig {
    FakeLine          line;        // 20261015 ZJH 假产线
    LineRuntime       rt;          // 20261015 ZJH 被测
    QVector<AuditRow> vecAudit;    // 20261015 ZJH 审计
    QStringList       lstErrors;   // 20261015 ZJH errorRaised
    // 20261015 ZJH Q13a 评审 B-I11 / B-V4：errorRaised 的码与来源也记下（控制块按来源决定报不报 PLC）
    struct ErrRow {
        QString    strWhy;                         // 20261015 ZJH 原因
        quint32    nCode = 0;                      // 20261015 ZJH 错误码
        LineSource eSource = LineSource::Ui;       // 20261015 ZJH 来源
    };
    QVector<ErrRow>   vecErr;

    Rig() {
        rt.setSteps(line.steps());
        rt.setAuditFn([this](const QString& u, const QString& w, const QString& f, const QString& t) { vecAudit.append(AuditRow{u, w, f, t}); });
        QObject::connect(&rt, &LineRuntime::errorRaised, &rt, [this](const QString& s, quint32 n, LineSource e) {
            lstErrors << s;
            vecErr.append(ErrRow{s, n, e});
        });
    }
    // 20261015 ZJH 下一条命令并等它完成（优雅停止的回调晚到）
    LineResult run(LineCommand eCmd, LineSource eSrc = LineSource::Ui, const QString& strUser = QStringLiteral("tester")) {
        LineResult res;      // 20261015 ZJH 结果
        bool bDone = false;  // 20261015 ZJH 回调来了没有
        rt.submit(eCmd, LineCaller{eSrc, strUser}, LineArgs{}, [&res, &bDone](const LineResult& r) {
            res = r;
            bDone = true;
        });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
        return res;
    }
    // 20261015 ZJH 审计里有几条「做了什么」= strWhat
    int auditCount(const QString& strWhat) const {
        int n = 0;
        for (const AuditRow& r : vecAudit) n += (r.strWhat == strWhat) ? 1 : 0;
        return n;
    }
};

// 20261015 ZJH 把运行时带到指定状态（从开机起）
void bringTo(Rig& rig, LineState eState) {
    switch (eState) {
        case LineState::Preoperational: return;   // 20261015 ZJH 构造完就是启动中
        case LineState::Initialized:
            rig.line.bHasStations = false;          // 20261015 ZJH 空方案
            REQUIRE(rig.rt.boot(false, nullptr));
            break;
        case LineState::Ready: REQUIRE(rig.rt.boot(false, nullptr)); break;
        case LineState::Running: REQUIRE(rig.rt.boot(true, nullptr)); break;
        case LineState::Error:
            rig.line.bStartOk = false;              // 20261015 ZJH 自动运行起不来
            REQUIRE_FALSE(rig.rt.boot(true, nullptr));
            rig.line.bStartOk = true;
            break;
        case LineState::Halted:
            REQUIRE(rig.rt.boot(false, nullptr));
            REQUIRE(rig.run(LineCommand::Halt).bOk);
            break;
        case LineState::SingleExecution: FAIL("not reachable in Q13a"); break;
    }
    REQUIRE(rig.rt.state() == eState);
}

}   // namespace

TEST_CASE("Q13a-T1 line types: MERLIC state codes, status bits, command codes") {
    using quartz::vision::lineCommandFromCode;
    using quartz::vision::lineStateCode;
    using quartz::vision::lineStatusBits;
    // 20261015 ZJH MERLIC gMV_CurrentState 的按位编码
    CHECK(lineStateCode(LineState::Preoperational, false) == 1);
    CHECK(lineStateCode(LineState::Halted, false) == 2);
    CHECK(lineStateCode(LineState::Error, false) == 4);
    CHECK(lineStateCode(LineState::Initialized, false) == 24);
    CHECK(lineStateCode(LineState::Ready, false) == 40);
    CHECK(lineStateCode(LineState::SingleExecution, false) == 72);
    CHECK(lineStateCode(LineState::Running, false) == 136);
    CHECK(lineStateCode(LineState::Running, true) == 264);   // 20261015 ZJH 接管时报 FrontendAccess
    // 20261015 ZJH 状态位：就绪位只在就绪、不忙、没接管时亮
    CHECK(lineStatusBits(LineState::Ready, false, false) == linebits::kReady);
    CHECK(lineStatusBits(LineState::Ready, true, false) == linebits::kBusy);
    CHECK(lineStatusBits(LineState::Ready, false, true) == linebits::kTakenOver);
    CHECK(lineStatusBits(LineState::Running, false, false) == linebits::kRunning);
    CHECK(lineStatusBits(LineState::Error, false, false) == linebits::kError);
    CHECK(lineStatusBits(LineState::Halted, false, false) == linebits::kHalted);
    CHECK(lineStatusBits(LineState::Initialized, false, false) == linebits::kInitialized);
    CHECK(lineStatusBits(LineState::Preoperational, false, false) == linebits::kPreop);
    // 20261015 ZJH 命令码只认 0..11
    LineCommand eCmd = LineCommand::None;
    CHECK(lineCommandFromCode(5, &eCmd));
    CHECK(eCmd == LineCommand::StartContinuous);
    CHECK(lineCommandFromCode(11, &eCmd));
    CHECK(eCmd == LineCommand::AcknowledgeError);
    CHECK_FALSE(lineCommandFromCode(12, &eCmd));
    CHECK_FALSE(lineCommandFromCode(-1, &eCmd));
}

TEST_CASE("Q13a-T1 runtime: boot assembles and auto-starts; without auto-start stays Ready; empty solution boots to Initialized") {
    {
        Rig rig;
        CHECK(rig.rt.state() == LineState::Preoperational);   // 20261015 ZJH 开机前
        REQUIRE(rig.rt.boot(true, nullptr));
        CHECK(rig.rt.state() == LineState::Running);
        CHECK(rig.line.nAssemble == 1);
        CHECK(rig.line.nStart == 1);
        CHECK(rig.line.nAfter == 1);                          // 20261015 ZJH 装配成功之后的钩子
        CHECK(rig.auditCount(QStringLiteral("产线开机")) == 1);
        CHECK(rig.vecAudit.last().strUser == QStringLiteral("系统"));
        CHECK(rig.vecAudit.last().strTo == QStringLiteral("运行中"));
    }
    {
        Rig rig;
        REQUIRE(rig.rt.boot(false, nullptr));
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.line.nStart == 0);   // 20261015 ZJH 不自动运行
    }
    {
        Rig rig;
        rig.line.bHasStations = false;
        REQUIRE(rig.rt.boot(true, nullptr));
        CHECK(rig.rt.state() == LineState::Initialized);   // 20261015 ZJH 没工位：不起
        CHECK(rig.line.nStart == 0);
    }
}

TEST_CASE("Q13a-T1 runtime: boot assemble failure enters Error without exiting, raises the alarm once and audits under 系统") {
    Rig rig;
    rig.line.bAssembleOk = false;
    QString strErr;
    CHECK_FALSE(rig.rt.boot(true, &strErr));
    CHECK(strErr == QStringLiteral("assemble broke"));
    CHECK(rig.rt.state() == LineState::Error);
    CHECK(rig.rt.lastError() == QStringLiteral("assemble broke"));
    REQUIRE(rig.lstErrors.size() == 1);
    CHECK(rig.lstErrors.first() == QStringLiteral("assemble broke"));
    CHECK(rig.line.nStart == 0);
    REQUIRE(rig.auditCount(QStringLiteral("产线开机")) == 1);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("系统"));
    CHECK(rig.vecAudit.last().strTo.startsWith(QStringLiteral("出错")));
    // 20261015 ZJH 修好之后复位：重新装配回到就绪（复位不起线）
    rig.line.bAssembleOk = true;
    const LineResult res = rig.run(LineCommand::Reset);
    CHECK(res.bOk);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.line.nAssemble == 2);
}

TEST_CASE("Q13a-T1 runtime: command x state matrix follows MERLIC (not executable in the wrong state)") {
    // 20261015 ZJH 期望：true = 成功；否则是错误码
    const LineState arrStates[] = {LineState::Preoperational, LineState::Initialized, LineState::Ready, LineState::Running, LineState::Error, LineState::Halted};
    for (const LineState eState : arrStates) {
        for (int nCode = 0; nCode <= 11; ++nCode) {
            Rig rig;
            bringTo(rig, eState);
            const auto eCmd = static_cast<LineCommand>(nCode);
            INFO("state ", quartz::vision::lineStateName(eState).toStdString(), " command ", nCode);
            quint32 nWant = linecode::kNoError;   // 20261015 ZJH 期望的错误码
            switch (eCmd) {
                case LineCommand::None: nWant = linecode::kUnknownCommand; break;
                case LineCommand::SelectModeAutomatic:
                case LineCommand::AcknowledgeError: nWant = linecode::kNoError; break;
                case LineCommand::PrepareRecipe:
                case LineCommand::UnprepareRecipe:
                case LineCommand::StartSingleJob:
                case LineCommand::DequeueResult: nWant = linecode::kNotSupported; break;
                case LineCommand::StartContinuous: nWant = eState == LineState::Ready ? linecode::kNoError : linecode::kNotExecutable; break;
                case LineCommand::Stop:
                case LineCommand::Abort: nWant = eState == LineState::Running ? linecode::kNoError : linecode::kNotExecutable; break;
                case LineCommand::Halt:
                case LineCommand::Reset: nWant = eState != LineState::Preoperational ? linecode::kNoError : linecode::kNotExecutable; break;
            }
            const LineResult res = rig.run(eCmd);
            CHECK(res.nError == nWant);
            CHECK(res.bOk == (nWant == linecode::kNoError));
            if (res.bOk) CHECK(res.strWhy.isEmpty());          // 20261015 ZJH 成功不带原因
            if (!res.bOk) CHECK_FALSE(res.strWhy.isEmpty());   // 20261015 ZJH 拒了必须说原因
        }
    }
}

TEST_CASE("Q13a-T1 runtime: start failure enters Error with the step reason and the alarm; start from Error is refused until reset") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    rig.line.bStartOk = false;
    const LineResult res = rig.run(LineCommand::StartContinuous);
    CHECK_FALSE(res.bOk);
    CHECK(res.nError == linecode::kStartFailed);
    CHECK(res.strWhy == QStringLiteral("camera A failed"));
    CHECK(rig.rt.state() == LineState::Error);
    REQUIRE(rig.lstErrors.size() == 1);
    CHECK(rig.auditCount(QStringLiteral("产线启动")) == 1);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("tester"));
    CHECK(rig.vecAudit.last().strTo.contains(QStringLiteral("camera A failed")));
    // 20261015 ZJH 出错态再启动：拒（要先复位），原因里点名上次的错
    rig.line.bStartOk = true;
    const LineResult res2 = rig.run(LineCommand::StartContinuous);
    CHECK(res2.nError == linecode::kNotExecutable);
    CHECK(res2.strWhy.contains(QStringLiteral("camera A failed")));
    // 20261015 ZJH 复位 → 就绪 → 启动成
    CHECK(rig.run(LineCommand::Reset).bOk);
    CHECK(rig.run(LineCommand::StartContinuous).bOk);
    CHECK(rig.rt.state() == LineState::Running);
}

TEST_CASE("Q13a-T1 runtime: graceful stop waits for the running action without blocking, then stops; abort stops at once") {
    Rig rig;
    rig.rt.setBusyPollMs(5);
    bringTo(rig, LineState::Running);
    rig.line.strBusyAction = QStringLiteral("装配1");   // 20261015 ZJH 有动作在跑
    LineResult res;
    bool bDone = false;
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Ui, QStringLiteral("tester")}, LineArgs{}, [&](const LineResult& r) {
        res = r;
        bDone = true;
    });
    // 20261015 ZJH 当场没停：不接新命令了、在等、忙
    CHECK_FALSE(bDone);
    CHECK(rig.line.nQuiesce == 1);
    CHECK(rig.line.nStop == 0);
    CHECK(rig.rt.busy());
    CHECK((rig.rt.statusBits() & linebits::kBusy) != 0);
    // 20261015 ZJH 在等的时候来的命令：忙
    CHECK(rig.run(LineCommand::Abort).nError == linecode::kBusy);
    // 20261015 ZJH 转几拍事件循环，动作还没完：仍在等
    pumpUntil([] { return false; }, 60);
    CHECK_FALSE(bDone);
    // 20261015 ZJH 动作做完 → 停
    rig.line.strBusyAction.clear();
    REQUIRE(pumpUntil([&bDone] { return bDone; }, 2000));
    CHECK(res.bOk);
    CHECK(res.nError == linecode::kNoError);
    CHECK(rig.line.nStop == 1);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK_FALSE(rig.rt.busy());
    CHECK(rig.auditCount(QStringLiteral("产线停止")) == 1);
    // 20261015 ZJH 中止：有动作也当场停、不等
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    rig.line.strBusyAction = QStringLiteral("装配1");
    const LineResult resAbort = rig.run(LineCommand::Abort);
    CHECK(resAbort.bOk);
    CHECK(rig.line.nStop == 2);
    CHECK(rig.line.nQuiesce == 1);   // 20261015 ZJH 中止不走优雅那一步
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.auditCount(QStringLiteral("产线中止")) == 1);
}

TEST_CASE("Q13a-T1 runtime: graceful stop times out, stops anyway and reports the warning code") {
    Rig rig;
    rig.rt.setBusyPollMs(5);
    rig.rt.setGracefulStopLimitMs(80);
    bringTo(rig, LineState::Running);
    rig.line.strBusyAction = QStringLiteral("装配1");   // 20261015 ZJH 一直不做完
    QElapsedTimer t;
    t.start();
    const LineResult res = rig.run(LineCommand::Stop);
    CHECK(t.elapsed() >= 70);                            // 20261015 ZJH 真等了（留余量：定时器可能早到）
    CHECK(res.bOk);                                      // 20261015 ZJH 线是停了的
    CHECK(res.nError == linecode::kStopTimeout);         // 20261015 ZJH 但带警告
    CHECK_FALSE(res.strWhy.isEmpty());
    CHECK(rig.line.nStop == 1);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.vecAudit.last().strTo.contains(QStringLiteral("超时")));
}

TEST_CASE("Q13a-T1 runtime: halt releases resources; afterwards only reset brings the line back") {
    Rig rig;
    bringTo(rig, LineState::Running);
    const LineResult res = rig.run(LineCommand::Halt);
    CHECK(res.bOk);
    CHECK(rig.line.nRelease == 1);
    CHECK(rig.rt.state() == LineState::Halted);
    CHECK(rig.rt.stateCode() == 2);
    CHECK(rig.run(LineCommand::StartContinuous).nError == linecode::kNotExecutable);
    CHECK(rig.run(LineCommand::Halt).bOk);   // 20261015 ZJH 停机自转（照 MERLIC）
    CHECK(rig.line.nRelease == 2);
    CHECK(rig.run(LineCommand::Reset).bOk);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.auditCount(QStringLiteral("产线停机")) == 2);
    CHECK(rig.auditCount(QStringLiteral("产线复位")) == 1);
}

TEST_CASE("Q13a-T1 runtime: a command queued from a nested event loop during start is refused as busy") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    LineResult resNested;        // 20261015 ZJH 嵌套那条的结果
    bool bNestedDone = false;
    // 20261015 ZJH 起的时候转一次事件循环：排在队里的「复位」在这里被执行
    rig.line.fnDuringStart = [&] {
        QMetaObject::invokeMethod(&rig.rt, [&] {
            rig.rt.submit(LineCommand::Reset, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&](const LineResult& r) {
                resNested = r;
                bNestedDone = true;
            });
        }, Qt::QueuedConnection);
        QCoreApplication::processEvents();
    };
    CHECK(rig.run(LineCommand::StartContinuous).bOk);
    REQUIRE(bNestedDone);
    CHECK(resNested.nError == linecode::kBusy);
    CHECK(rig.line.nAssemble == 1);   // 20261015 ZJH 复位没做
    CHECK(rig.rt.state() == LineState::Running);
}

TEST_CASE("Q13a-T1 runtime: before-start hook runs before busy (it may reassemble); a failing hook aborts the start") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    // 20261015 ZJH 钩子里重装（编辑器欠的那次）：运行时此刻不忙，重装照做
    bool bReassembled = false;
    rig.line.fnDuringBefore = [&] { bReassembled = rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr); };
    CHECK(rig.run(LineCommand::StartContinuous).bOk);
    CHECK(bReassembled);
    CHECK(rig.line.nAssemble == 2);   // 20261015 ZJH 开机一次 + 钩子里一次
    CHECK(rig.rt.state() == LineState::Running);
    // 20261015 ZJH 钩子失败：不起
    rig.line.fnDuringBefore = nullptr;
    REQUIRE(rig.run(LineCommand::Abort).bOk);
    rig.line.bBeforeStartOk = false;
    const int nStartBefore = rig.line.nStart;
    const LineResult res = rig.run(LineCommand::StartContinuous);
    CHECK_FALSE(res.bOk);
    CHECK(res.strWhy == QStringLiteral("flush failed"));
    CHECK(rig.line.nStart == nStartBefore);
}

TEST_CASE("Q13a-T1 runtime: reassemble keeps the previous run state, honours Run/Stay, and enters Error when assembly fails") {
    Rig rig;
    bringTo(rig, LineState::Running);
    const LineCaller caller{LineSource::Reassemble, QString()};
    // 20261015 ZJH 在跑：保持 → 重装后接着跑
    CHECK(rig.rt.reassemble(caller, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.line.nStart == 2);
    // 20261015 ZJH 停着：保持 → 重装后仍停着（标定保存后不再替用户起线）
    REQUIRE(rig.run(LineCommand::Abort).bOk);
    CHECK(rig.rt.reassemble(caller, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.line.nStart == 2);
    // 20261015 ZJH 装完就起：起，且照传对位标志（BV 导入只起线）
    CHECK(rig.rt.reassemble(caller, ReassemblePolicy::Run, false, nullptr));
    CHECK(rig.rt.state() == LineState::Running);
    CHECK_FALSE(rig.line.bLastAlign);
    // 20261015 ZJH 装完停着
    CHECK(rig.rt.reassemble(caller, ReassemblePolicy::Stay, true, nullptr));
    CHECK(rig.rt.state() == LineState::Ready);
    // 20261015 ZJH 装配失败：出错态、报警、审计一条「产线重装」
    rig.line.bAssembleOk = false;
    QString strErr;
    CHECK_FALSE(rig.rt.reassemble(caller, ReassemblePolicy::KeepState, true, &strErr));
    CHECK(strErr == QStringLiteral("assemble broke"));
    CHECK(rig.rt.state() == LineState::Error);
    CHECK(rig.lstErrors.size() == 1);
    CHECK(rig.auditCount(QStringLiteral("产线重装")) == 1);
    // 20261015 ZJH 修好再重装：从出错态回到就绪（编辑器改好流程后再应用的那条路）
    rig.line.bAssembleOk = true;
    CHECK(rig.rt.reassemble(caller, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.rt.state() == LineState::Ready);
}

TEST_CASE("Q13a-T1 runtime: recipe switch keeps the run state and starts through the same fnStart (running -> restarted, stopped -> stays stopped)") {
    Rig rig;
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("A"));
    quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
    // 20261015 ZJH 假装载器：按文件名造一份空方案（不碰盘）
    mgr.setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
        *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
        return true;
    });
    rig.rt.attachRecipeManager(&mgr);
    bringTo(rig, LineState::Running);
    QString strErr;
    // 20261015 ZJH 在跑时换型：停 → 装 → 起（同一份 fnStart，即修掉漏起装配工位的那一份）
    REQUIRE(mgr.openPath(QStringLiteral("B.json"), &strErr));
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.line.nStop == 1);
    CHECK(rig.line.nAssemble == 2);
    CHECK(rig.line.nStart == 2);
    CHECK(rig.line.nAfter == 2);
    CHECK_FALSE(rig.rt.busy());
    // 20261015 ZJH 停着换型：换完仍停着（原来会被拉起来）
    REQUIRE(rig.run(LineCommand::Abort).bOk);
    REQUIRE(mgr.openPath(QStringLiteral("C.json"), &strErr));
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.line.nStart == 2);
    CHECK(rig.line.nAssemble == 3);
    // 20261015 ZJH 换型进行中算忙，说法是「换型中」
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    QString strBusyDuringSwitch;   // 20261015 ZJH 换型里的起那一刻在忙什么
    rig.line.fnDuringStart = [&] { strBusyDuringSwitch = rig.rt.busyWhat(); };
    REQUIRE(mgr.openPath(QStringLiteral("D.json"), &strErr));
    CHECK(strBusyDuringSwitch.contains(QStringLiteral("换型")));
    CHECK_FALSE(rig.rt.busy());   // 20261015 ZJH 换完不忙
}

TEST_CASE("Q13a-T1 runtime: recipe switch that ends not running although it was running enters Error; a failed last build enters Error; an early abort leaves the state alone") {
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("A"));
    {
        Rig rig;
        quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
        mgr.setLoader([](const QString&, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QStringLiteral("B"));
            return true;
        });
        rig.rt.attachRecipeManager(&mgr);
        bringTo(rig, LineState::Running);
        rig.line.bStartOk = false;   // 20261015 ZJH 新的起不来、回滚也起不来
        QString strErr;
        CHECK_FALSE(mgr.openPath(QStringLiteral("B.json"), &strErr));
        CHECK(rig.rt.state() == LineState::Error);
        CHECK(rig.rt.lastError().contains(QStringLiteral("camera A failed")));
        CHECK(rig.lstErrors.size() == 1);
        CHECK(rig.auditCount(QStringLiteral("换型出错")) == 1);
    }
    {
        Rig rig;
        quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
        mgr.setLoader([](const QString&, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QStringLiteral("B"));
            return true;
        });
        rig.rt.attachRecipeManager(&mgr);
        bringTo(rig, LineState::Ready);
        rig.line.bAssembleOk = false;   // 20261015 ZJH 新的装不上、回滚也装不上
        QString strErr;
        CHECK_FALSE(mgr.openPath(QStringLiteral("B.json"), &strErr));
        CHECK(rig.rt.state() == LineState::Error);
        CHECK(rig.rt.lastError().contains(QStringLiteral("assemble broke")));
    }
    {
        Rig rig;
        quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
        mgr.setLoader([](const QString&, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QStringLiteral("B"));
            return true;
        });
        // 20261015 ZJH 脏且存不下：换型在停机之前就退了，状态原样（出错态不会被「换型结束」悄悄改成就绪）
        mgr.setSaver([](QString* pErr) {
            if (pErr) *pErr = QStringLiteral("disk full");
            return false;
        });
        rig.rt.attachRecipeManager(&mgr);
        bringTo(rig, LineState::Error);
        sol.markDirty();
        QString strErr;
        CHECK_FALSE(mgr.openPath(QStringLiteral("B.json"), &strErr));
        CHECK(rig.rt.state() == LineState::Error);
        CHECK(rig.line.nStop == 0);
    }
}

TEST_CASE("Q13a-T1 runtime: write access matrix for UI and PLC callers (not controlled / controlled / taken over)") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    // 20261015 ZJH 不受控：界面直接管
    QString strWhy;
    CHECK(rig.rt.uiMayControl(&strWhy));
    CHECK(rig.run(LineCommand::StartContinuous).bOk);
    REQUIRE(rig.run(LineCommand::Abort).bOk);
    // 20261015 ZJH 受控、没接管：界面拒（不进运行时），PLC 照收
    rig.rt.setRemoteControlled(true);
    CHECK_FALSE(rig.rt.uiMayControl(&strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    const LineResult resUi = rig.run(LineCommand::StartContinuous);
    CHECK(resUi.nError == linecode::kRemoteControlled);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).bOk);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("PLC"));
    // 20261015 ZJH 接管：界面能管、PLC 拒（码 0x2403），状态码 264、状态位 bit3
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    CHECK(rig.rt.stateCode() == 264);
    CHECK((rig.rt.statusBits() & linebits::kTakenOver) != 0);
    CHECK((rig.rt.statusBits() & linebits::kRunning) != 0);   // 20261015 ZJH 接管不停线，PLC 仍看得到在跑
    const LineResult resPlc = rig.run(LineCommand::Stop, LineSource::Plc, QString());
    CHECK(resPlc.nError == linecode::kFrontendAccess);
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.run(LineCommand::Abort).bOk);
    // 20261015 ZJH 接管着：界面那边的重装照做
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::Stay, true, nullptr));
    // 20261015 ZJH 评审 B-V8：IO 来的命令与 PLC 一样，接管时拒
    CHECK(rig.run(LineCommand::StartContinuous, LineSource::Io, QString()).nError == linecode::kFrontendAccess);
    // 20261015 ZJH 交还：界面又被拒
    rig.rt.release(ReleaseReason::Manual);
    CHECK(rig.run(LineCommand::StartContinuous).nError == linecode::kRemoteControlled);
}

TEST_CASE("Q13a-T1 runtime: take over needs remote control and an idle line; release reasons are audited; disabling remote control ends the takeover; shutdown releases") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    QString strWhy;
    // 20261015 ZJH 不受控：没有接管这回事
    CHECK_FALSE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    rig.rt.setRemoteControlled(true);
    // 20261015 ZJH 忙时（优雅停止在等）不接管
    rig.rt.setBusyPollMs(5);
    REQUIRE(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).bOk);
    rig.line.strBusyAction = QStringLiteral("装配1");
    bool bStopDone = false;
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&](const LineResult&) { bStopDone = true; });
    CHECK_FALSE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    rig.line.strBusyAction.clear();
    REQUIRE(pumpUntil([&] { return bStopDone; }, 2000));
    // 20261015 ZJH 接管 → 再接管不改接管人
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Setup, &strWhy));
    CHECK(rig.rt.takeOver(QStringLiteral("other"), TakeOverOrigin::Manual, &strWhy));
    CHECK(rig.rt.takenOverBy() == QStringLiteral("eng"));
    CHECK(rig.rt.takeOverOrigin() == TakeOverOrigin::Setup);
    CHECK(rig.auditCount(QStringLiteral("接管产线")) == 1);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("eng"));
    // 20261015 ZJH 降回操作员：自动交还、写明原因
    rig.rt.release(ReleaseReason::Logout);
    CHECK_FALSE(rig.rt.takenOver());
    REQUIRE(rig.auditCount(QStringLiteral("交还控制")) == 1);
    CHECK(rig.vecAudit.last().strTo.contains(QStringLiteral("降回操作员")));
    rig.rt.release(ReleaseReason::Manual);   // 20261015 ZJH 没接管：什么都不记
    CHECK(rig.auditCount(QStringLiteral("交还控制")) == 1);
    // 20261015 ZJH 控制块停用：接管随之结束
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    rig.rt.setRemoteControlled(false);
    CHECK_FALSE(rig.rt.takenOver());
    CHECK(rig.rt.uiMayControl(&strWhy));
    // 20261015 ZJH 退出：交还（原因「退出」）、之后命令一律拒
    rig.rt.setRemoteControlled(true);
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    rig.rt.shutdown();
    CHECK_FALSE(rig.rt.takenOver());
    CHECK(rig.vecAudit.last().strTo.contains(QStringLiteral("退出")));
    CHECK(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).nError == linecode::kBusy);
}

TEST_CASE("Q13a-T1 runtime: shutdown completes a pending graceful stop at once") {
    Rig rig;
    rig.rt.setBusyPollMs(5);
    bringTo(rig, LineState::Running);
    rig.line.strBusyAction = QStringLiteral("装配1");
    bool bDone = false;
    LineResult res;
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Ui, QStringLiteral("tester")}, LineArgs{}, [&](const LineResult& r) {
        res = r;
        bDone = true;
    });
    REQUIRE_FALSE(bDone);
    rig.rt.shutdown();
    CHECK(bDone);                  // 20261015 ZJH 当场收尾
    CHECK(res.bOk);
    CHECK(rig.line.nStop == 1);
    CHECK(rig.rt.state() == LineState::Ready);
}

TEST_CASE("Q13a-T1 runtime: audit actor per source (UI current user, PLC, 系统 for boot and reassemble)") {
    Rig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("系统"));
    REQUIRE(rig.run(LineCommand::StartContinuous, LineSource::Ui, QStringLiteral("alice")).bOk);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("alice"));
    CHECK(rig.vecAudit.last().strFrom == QStringLiteral("就绪"));
    CHECK(rig.vecAudit.last().strTo == QStringLiteral("运行中"));
    REQUIRE(rig.run(LineCommand::Abort, LineSource::Plc, QString()).bOk);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("PLC"));
    // 20261015 ZJH 评审 B-V9 / B-M1：主从推送来的记在「主机」头上（失败才记）
    rig.line.bAssembleOk = false;
    CHECK_FALSE(rig.rt.reassemble(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("主机"));
    rig.line.bAssembleOk = true;
    REQUIRE(rig.run(LineCommand::Reset, LineSource::Plc, QString()).bOk);
    // 20261015 ZJH 成功的重装不记（触发它的动作各有审计），失败才记、记在系统头上
    const qsizetype nBefore = rig.vecAudit.size();   // 20261015 ZJH 重装之前的审计条数
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.vecAudit.size() == nBefore);
    rig.line.bAssembleOk = false;
    CHECK_FALSE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("系统"));
}

TEST_CASE("Q13a review A-M1: a failed start never publishes a transient ready-and-idle beat, and the error is raised before the error state") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    rig.line.bStartOk = false;
    // 20261015 ZJH 每一发 stateChanged 时拍一张：状态、忙不忙、那时已收到几条 errorRaised
    struct Snap {
        LineState eState;
        bool      bBusy;
        qsizetype nErrorsSeen;
    };
    auto pSnaps = std::make_shared<QVector<Snap>>();
    QObject::connect(&rig.rt, &LineRuntime::stateChanged, &rig.rt, [&rig, pSnaps] {
        pSnaps->append(Snap{rig.rt.state(), rig.rt.busy(), rig.vecErr.size()});
    });
    const LineResult res = rig.run(LineCommand::StartContinuous);
    CHECK_FALSE(res.bOk);
    REQUIRE(pSnaps->size() >= 2);
    CHECK(pSnaps->first().bBusy);                                   // 20261015 ZJH 置忙那一发
    for (qsizetype i = 0; i < pSnaps->size(); ++i) {
        INFO("snapshot " << i);
        CHECK_FALSE((pSnaps->at(i).eState == LineState::Ready && !pSnaps->at(i).bBusy));   // 20261015 ZJH 没有一拍「就绪、不忙」
    }
    CHECK(pSnaps->last().eState == LineState::Error);
    CHECK_FALSE(pSnaps->last().bBusy);
    // 20261015 ZJH errorRaised 先于出错态那一发：第一张「出错」快照里错误已经收到
    for (qsizetype i = 0; i < pSnaps->size(); ++i) {
        if (pSnaps->at(i).eState != LineState::Error) continue;
        CHECK(pSnaps->at(i).nErrorsSeen == 1);
        break;
    }
}

TEST_CASE("Q13a review A-M2: exiting while a graceful stop still waits on a running action finishes it with the stop-timeout warning") {
    Rig rig;
    rig.rt.setBusyPollMs(5);
    bringTo(rig, LineState::Running);
    rig.line.strBusyAction = QStringLiteral("装配1");   // 20261015 ZJH 动作一直在跑
    bool bDone = false;
    LineResult res;
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&](const LineResult& r) {
        res = r;
        bDone = true;
    });
    REQUIRE_FALSE(bDone);
    rig.rt.shutdown();
    CHECK(bDone);                                         // 20261015 ZJH 当场收尾
    CHECK(res.bOk);                                       // 20261015 ZJH 线停了
    CHECK(res.nError == linecode::kStopTimeout);          // 20261015 ZJH 但在跑的动作被中止：警告码
    CHECK(rig.vecAudit.last().strTo.contains(QStringLiteral("退出时中止")));
}

TEST_CASE("Q13a review A-I4: reassembly and reset stop through the rebuild stop; stop, abort and halt keep the plain stop") {
    Rig rig;
    bringTo(rig, LineState::Running);
    const int nStop0 = rig.line.nStop;               // 20261015 ZJH 普通的停
    const int nRb0 = rig.line.nStopRebuild;          // 20261015 ZJH 重装的停
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.line.nStopRebuild == nRb0 + 1);
    CHECK(rig.line.nStop == nStop0);
    REQUIRE(rig.run(LineCommand::Reset).bOk);        // 20261015 ZJH 在跑时复位
    CHECK(rig.line.nStopRebuild == nRb0 + 2);
    CHECK(rig.line.nStop == nStop0);
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    REQUIRE(rig.run(LineCommand::Abort).bOk);
    CHECK(rig.line.nStop == nStop0 + 1);             // 20261015 ZJH 中止：普通的停（对位急停）
    CHECK(rig.line.nStopRebuild == nRb0 + 2);
}

TEST_CASE("Q13a review A-I5: under PLC control without a takeover a UI-side reassembly is not done but owed; the next PLC start assembles first") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    rig.rt.setRemoteControlled(true);
    const int nAsm0 = rig.line.nAssemble;   // 20261015 ZJH 开机那一次
    QString strErr;
    CHECK_FALSE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(rig.line.nAssemble == nAsm0);     // 20261015 ZJH 没装、没停
    CHECK(rig.rt.reassemblyOwed());
    CHECK(rig.vecErr.isEmpty());            // 20261015 ZJH 不是出错
    pumpUntil([] { return false; }, 30);
    CHECK(rig.line.nAssemble == nAsm0);     // 20261015 ZJH 不自己补（那就又绕过了 PLC）
    // 20261015 ZJH PLC 复位本来就按方案重新装配：欠的还了，之后的启动不再多装一遍
    REQUIRE(rig.run(LineCommand::Reset, LineSource::Plc, QString()).bOk);
    CHECK(rig.line.nAssemble == nAsm0 + 1);
    CHECK_FALSE(rig.rt.reassemblyOwed());
    REQUIRE(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).bOk);
    CHECK(rig.line.nAssemble == nAsm0 + 1);
    REQUIRE(rig.run(LineCommand::Abort, LineSource::Plc, QString()).bOk);
    // 20261015 ZJH 再欠一次：PLC 启动前先按方案补装
    CHECK_FALSE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    REQUIRE(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).bOk);
    CHECK(rig.line.nAssemble == nAsm0 + 2);
    CHECK_FALSE(rig.rt.reassemblyOwed());
    CHECK(rig.rt.state() == LineState::Running);
    // 20261015 ZJH 接管之后照常重装（保持原运行态：接着跑）
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strErr));
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    CHECK(rig.line.nAssemble == nAsm0 + 3);
    CHECK(rig.rt.state() == LineState::Running);
}

TEST_CASE("Q13a review A-M4: while halted a reassembly or a recipe switch assembles nothing and the line stays halted; reset assembles") {
    Rig rig;
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("A"));
    quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
    mgr.setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
        *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
        return true;
    });
    rig.rt.attachRecipeManager(&mgr);
    bringTo(rig, LineState::Running);
    REQUIRE(rig.run(LineCommand::Halt).bOk);
    const int nAsm0 = rig.line.nAssemble;
    const int nStart0 = rig.line.nStart;
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::Run, true, nullptr));
    CHECK(rig.rt.state() == LineState::Halted);   // 20261015 ZJH 没被重装带出来
    CHECK(rig.line.nAssemble == nAsm0);
    CHECK(rig.line.nStart == nStart0);
    QString strErr;
    REQUIRE(mgr.openPath(QStringLiteral("B.json"), &strErr));
    CHECK(rig.rt.state() == LineState::Halted);   // 20261015 ZJH 换型也不带出来
    CHECK(rig.line.nAssemble == nAsm0);
    CHECK(rig.vecErr.isEmpty());
    REQUIRE(rig.run(LineCommand::Reset).bOk);     // 20261015 ZJH 只有复位：按（新）方案装配
    CHECK(rig.line.nAssemble == nAsm0 + 1);
    CHECK(rig.rt.state() == LineState::Ready);
}

TEST_CASE("Q13a review A-C2: a reassembly arriving while a graceful stop waits is owed, done afterwards without restarting, and a failing one is not retried") {
    Rig rig;
    rig.rt.setBusyPollMs(5);
    bringTo(rig, LineState::Running);
    rig.line.strBusyAction = QStringLiteral("装配1");
    bool bDone = false;
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&bDone](const LineResult&) { bDone = true; });
    REQUIRE(rig.rt.busy());
    const int nAsm0 = rig.line.nAssemble;
    const int nStart0 = rig.line.nStart;
    QString strErr;
    CHECK(rig.rt.reassembleWhenIdle(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    CHECK(rig.rt.reassemblyOwed());
    CHECK(rig.line.nAssemble == nAsm0);           // 20261015 ZJH 忙：先记下
    // 20261015 ZJH 评审 B-V2：普通的重装忙时拒（原因说忙），什么都不动
    CHECK_FALSE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    CHECK(strErr.contains(QStringLiteral("忙")));
    CHECK(rig.line.nAssemble == nAsm0);
    rig.line.strBusyAction.clear();               // 20261015 ZJH 动作做完 → 停 → 补装
    REQUIRE(pumpUntil([&] { return bDone && !rig.rt.reassemblyOwed(); }, 3000));
    CHECK(rig.line.nAssemble == nAsm0 + 1);
    CHECK(rig.line.nStart == nStart0);            // 20261015 ZJH PLC 停了：保持原运行态 = 不起
    CHECK(rig.rt.state() == LineState::Ready);
    // 20261015 ZJH 不忙：当场装；在跑就接着跑
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    CHECK(rig.rt.reassembleWhenIdle(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    CHECK(rig.line.nAssemble == nAsm0 + 2);
    CHECK(rig.rt.state() == LineState::Running);
    // 20261015 ZJH 补做时装配失败：进出错态、报一次，不反复重试
    rig.line.strBusyAction = QStringLiteral("装配1");
    bDone = false;
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&bDone](const LineResult&) { bDone = true; });
    CHECK(rig.rt.reassembleWhenIdle(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    rig.line.bAssembleOk = false;
    const int nAsm1 = rig.line.nAssemble;
    rig.line.strBusyAction.clear();
    REQUIRE(pumpUntil([&] { return bDone && rig.rt.state() == LineState::Error; }, 3000));
    pumpUntil([] { return false; }, 60);
    CHECK(rig.line.nAssemble == nAsm1 + 1);
    CHECK_FALSE(rig.rt.reassemblyOwed());
    REQUIRE(rig.vecErr.size() == 1);
    CHECK(rig.vecErr.first().eSource == LineSource::Link);
    CHECK(rig.vecErr.first().nCode == linecode::kAssembleFailed);
}

TEST_CASE("Q13a review B-I3 / B-V4: each error path raises its own code and source; a PLC start whose hook reassembly fails raises once as the PLC's") {
    {
        Rig rig;   // 20261015 ZJH 开机装配失败：(0x2111, 开机)
        rig.line.bAssembleOk = false;
        CHECK_FALSE(rig.rt.boot(false, nullptr));
        REQUIRE(rig.vecErr.size() == 1);
        CHECK(rig.vecErr.first().nCode == linecode::kAssembleFailed);
        CHECK(rig.vecErr.first().eSource == LineSource::Boot);
    }
    {
        Rig rig;   // 20261015 ZJH 开机自动运行起不来：(0x2110, 开机)
        rig.line.bStartOk = false;
        CHECK_FALSE(rig.rt.boot(true, nullptr));
        REQUIRE(rig.vecErr.size() == 1);
        CHECK(rig.vecErr.first().nCode == linecode::kStartFailed);
        CHECK(rig.vecErr.first().eSource == LineSource::Boot);
    }
    {
        Rig rig;   // 20261015 ZJH PLC 启动起不来：(0x2110, PLC)；PLC 复位装不上：(0x2111, PLC)
        bringTo(rig, LineState::Ready);
        rig.line.bStartOk = false;
        CHECK_FALSE(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).bOk);
        rig.line.bAssembleOk = false;
        CHECK_FALSE(rig.run(LineCommand::Reset, LineSource::Plc, QString()).bOk);
        REQUIRE(rig.vecErr.size() == 2);
        CHECK(rig.vecErr.at(0).nCode == linecode::kStartFailed);
        CHECK(rig.vecErr.at(0).eSource == LineSource::Plc);
        CHECK(rig.vecErr.at(1).nCode == linecode::kAssembleFailed);
        CHECK(rig.vecErr.at(1).eSource == LineSource::Plc);
    }
    {
        Rig rig;   // 20261015 ZJH PLC 启动前钩子里的重装失败：只报一次，算在 PLC 头上（原来先以「重装」来源报一遍）
        bringTo(rig, LineState::Ready);
        rig.line.fnDuringBefore = [&rig] {
            rig.line.bAssembleOk = false;
            rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr);
        };
        rig.line.bBeforeStartOk = false;   // 20261015 ZJH 编辑器的钩子在重装失败时回假
        const LineResult res = rig.run(LineCommand::StartContinuous, LineSource::Plc, QString());
        CHECK_FALSE(res.bOk);
        CHECK(res.nError == linecode::kAssembleFailed);
        REQUIRE(rig.vecErr.size() == 1);
        CHECK(rig.vecErr.first().eSource == LineSource::Plc);
        CHECK(rig.vecErr.first().nCode == linecode::kAssembleFailed);
    }
}

TEST_CASE("Q13a review B-V6: a before-start hook that reassembles an empty solution refuses the start as not executable and leaves the line not assembled") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    rig.line.fnDuringBefore = [&rig] {
        rig.line.bHasStations = false;   // 20261015 ZJH 编辑器把工位都删了
        rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr);
    };
    const LineResult res = rig.run(LineCommand::StartContinuous);
    CHECK_FALSE(res.bOk);
    CHECK(res.nError == linecode::kNotExecutable);
    CHECK(rig.rt.state() == LineState::Initialized);
    CHECK(rig.line.nStart == 0);
    CHECK(rig.vecErr.isEmpty());   // 20261015 ZJH 不是出错
}

TEST_CASE("Q13a review Q2: under PLC control boot only assembles to ready and waits for the PLC start") {
    Rig rig;
    rig.rt.setRemoteControlled(true);
    REQUIRE(rig.rt.boot(true, nullptr));   // 20261015 ZJH 「启动后自动运行」开着
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.line.nStart == 0);
}

TEST_CASE("Q13a review B-V1 / B-V5: a command arriving while a recipe switch starts is refused as busy; a stopped switch whose new build fails and whose rollback succeeds ends ready without an alarm") {
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("A"));
    {
        Rig rig;
        quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
        mgr.setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
            return true;
        });
        rig.rt.attachRecipeManager(&mgr);
        bringTo(rig, LineState::Running);
        LineResult resIn;            // 20261015 ZJH 换型起的那一刻来的 PLC 命令
        bool bGot = false;
        rig.line.fnDuringStart = [&] {
            rig.rt.submit(LineCommand::Abort, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&](const LineResult& r) {
                resIn = r;
                bGot = true;
            });
        };
        QString strErr;
        REQUIRE(mgr.openPath(QStringLiteral("B.json"), &strErr));
        REQUIRE(bGot);
        CHECK(resIn.nError == linecode::kBusy);
        CHECK(rig.rt.state() == LineState::Running);
    }
    {
        Rig rig;
        quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
        mgr.setLoader([](const QString&, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QStringLiteral("B"));
            return true;
        });
        rig.rt.attachRecipeManager(&mgr);
        bringTo(rig, LineState::Ready);
        int nBuild = 0;   // 20261015 ZJH 第一次（新方案）装不上，第二次（回滚）装上
        rig.line.fnDuringStart = nullptr;
        quartz::vision::LineSteps steps = rig.line.steps();
        steps.fnAssemble = [&rig, &nBuild](QString* pErr) {
            ++rig.line.nAssemble;
            if (++nBuild == 1) {
                if (pErr) *pErr = QStringLiteral("new recipe broke");
                return false;
            }
            return true;
        };
        rig.rt.setSteps(steps);
        QString strErr;
        CHECK_FALSE(mgr.openPath(QStringLiteral("B.json"), &strErr));
        CHECK(rig.rt.state() == LineState::Ready);   // 20261015 ZJH 回滚装上了：回就绪
        CHECK(rig.vecErr.isEmpty());                  // 20261015 ZJH 不报警
    }
}
