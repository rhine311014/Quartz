// 20261015 ZJH Q13a-T1 产线运行时（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §2、§3、§5）。
// 假步骤（同 TestRecipeManager 的做法）：每一步记次数、可设失败；「装配器在不在跑」由假步骤维护，状态由运行时按它推出。
// 覆盖：命令 × 状态准拒表（照 MERLIC BadNotExecutable）、开机、启动失败进出错态与报警、复位、停机、优雅停止（等动作 / 超时转中止）、中止、
// 忙时拒（含嵌套事件循环里排进来的命令）、重装三种策略、换型保持原运行态与出错判定、写入权限矩阵、接管 / 交还与自动交还、状态码与状态位、审计执行者
#include <doctest/doctest.h>
#include "LineRuntime.h"     // 被测
#include "RecipeManager.h"   // 换型接入
#include "Solution.h"        // 空方案（换型的假装载器）
#include "Audit.h"           // 20261015 ZJH Q13b 评审 B-I5：换型期间的审计执行者
#include "LineResults.h"     // 20261015 ZJH Q13d-T3：结果汇集器（单次运行等它说齐了）
#include "ResponsiveWait.h"  // 20261029 ZJH 审核 P3c：只因局部等待而忙时的欠装

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QThread>
#include <QTemporaryDir>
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
    int     nLeave = 0;                                      // 20261018 ZJH Q13f-T2：离开连续运行之前的钩子调了几次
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
        s.fnLeaveRunning = [this] { ++nLeave; };   // 20261018 ZJH Q13f-T2：记次数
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
                // 20261015 ZJH Q13b：本矩阵没接换型管理器——准备配方在任何状态都回「本版不支持」（Q13b 评审 A-M1：能力 / 从机先判、再判状态；
                // 接了管理器之后只在未装配 / 就绪收，见 RecipeRig 那几条）；卸载在就绪 / 装着空方案时收
                case LineCommand::PrepareRecipe: nWant = linecode::kNotSupported; break;
                case LineCommand::UnprepareRecipe:
                    nWant = (eState == LineState::Initialized || eState == LineState::Ready) ? linecode::kNoError : linecode::kNotExecutable;
                    break;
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

namespace {
// 20261015 ZJH Q13b：方案库夹具——临时目录里写几份配方（带 stations），换型管理器扫过、按文件名造空方案（不碰真装配）
struct RecipeRig {
    QTemporaryDir dir;                                   // 20261015 ZJH 方案目录
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("a"));
    std::unique_ptr<quartz::vision::RecipeManager> pMgr;
    QStringList lstFailLoad;                             // 20261015 ZJH 读这些文件名时失败
    explicit RecipeRig(const QStringList& lstNames) {
        REQUIRE(dir.isValid());
        for (const QString& strName : lstNames) {
            QFile f(dir.path() + QLatin1Char('/') + strName + QStringLiteral(".json"));
            REQUIRE(f.open(QIODevice::WriteOnly));
            f.write(QStringLiteral("{\"name\":\"%1\",\"stations\":[]}").arg(strName).toUtf8());
        }
        pMgr = std::make_unique<quartz::vision::RecipeManager>(sol, dir.path() + QStringLiteral("/a.json"));
        pMgr->setLoader([this](const QString& strPath, quartz::vision::Solution* pOut, QString* pErr) {
            const QString strBase = QFileInfo(strPath).completeBaseName();
            if (lstFailLoad.contains(strBase)) {
                if (pErr) *pErr = QStringLiteral("broken file");
                return false;
            }
            *pOut = quartz::vision::Solution::makeEmpty(strBase);
            return true;
        });
    }
};
}   // namespace

TEST_CASE("Q13b runtime: prepare refuses without a number or with an unknown one, is a no-op for the prepared recipe, and switches to another staying stopped") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    REQUIRE(rig.rt.preparedRecipeNo() == 1);
    const auto prepare = [&rig](bool bInUse, int nNo) {
        LineResult res;
        bool bDone = false;
        rig.rt.submit(LineCommand::PrepareRecipe, LineCaller{LineSource::Plc, QString()}, LineArgs{bInUse, nNo}, [&](const LineResult& r) {
            res = r;
            bDone = true;
        });
        REQUIRE(bDone);
        return res;
    };
    CHECK(prepare(false, 2).nError == linecode::kRecipeUnknown);   // 20261015 ZJH 没给号
    CHECK(prepare(true, 9).nError == linecode::kRecipeUnknown);    // 20261015 ZJH 方案库里没有
    const int nAsm0 = rig.line.nAssemble;
    CHECK(prepare(true, 1).bOk);                                   // 20261015 ZJH 就是当前这份：不重装
    CHECK(rig.line.nAssemble == nAsm0);
    CHECK(prepare(true, 2).bOk);                                   // 20261015 ZJH 换到 2 号：停着换、换完停着
    CHECK(rig.rt.preparedRecipeNo() == 2);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.line.nAssemble == nAsm0 + 1);
    CHECK(rig.line.nStart == 0);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("PLC"));
    // 20261015 ZJH 运行中不收（先停）
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    CHECK(prepare(true, 3).nError == linecode::kNotExecutable);
    CHECK(rig.rt.preparedRecipeNo() == 2);
}

TEST_CASE("Q13b runtime: unprepare releases the line and blocks reassembly until a prepare or a reset assembles again") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    REQUIRE(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).bOk);
    CHECK(rig.rt.state() == LineState::Initialized);
    CHECK(rig.rt.unprepared());
    CHECK(rig.rt.stateCode() == 24);
    CHECK(rig.rt.preparedRecipeNo() == 0);
    CHECK(rig.line.nRelease == 1);
    const int nAsm0 = rig.line.nAssemble;
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::Run, true, nullptr));   // 20261015 ZJH 卸载态：不装
    CHECK(rig.line.nAssemble == nAsm0);
    CHECK(rig.rt.state() == LineState::Initialized);
    CHECK(rig.run(LineCommand::StartContinuous, LineSource::Plc, QString()).nError == linecode::kNotExecutable);
    CHECK(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).nError == linecode::kNotExecutable);   // 20261015 ZJH 已经卸了
    // 20261015 ZJH 准备同一份：按方案当前内容装回来
    LineResult res;
    rig.rt.submit(LineCommand::PrepareRecipe, LineCaller{LineSource::Plc, QString()}, LineArgs{true, 1}, [&res](const LineResult& r) { res = r; });
    CHECK(res.bOk);
    CHECK(rig.line.nAssemble == nAsm0 + 1);
    CHECK_FALSE(rig.rt.unprepared());
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.rt.preparedRecipeNo() == 1);
    // 20261015 ZJH 再卸，复位也装得回来
    REQUIRE(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).bOk);
    REQUIRE(rig.run(LineCommand::Reset, LineSource::Plc, QString()).bOk);
    CHECK_FALSE(rig.rt.unprepared());
    CHECK(rig.rt.state() == LineState::Ready);
}

TEST_CASE("Q13b runtime: a prepare that cannot load answers 0x2202 without stopping; one whose assembly fails and rolls back answers 0x2111 without an error state; a slave refuses 0x2205") {
    {
        Rig rig;
        RecipeRig rr({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});
        rr.lstFailLoad << QStringLiteral("b");
        rig.rt.attachRecipeManager(rr.pMgr.get());
        rr.pMgr->rescan(rr.dir.path());
        bringTo(rig, LineState::Ready);
        const int nStop0 = rig.line.nStop;
        LineResult res;
        rig.rt.submit(LineCommand::PrepareRecipe, LineCaller{LineSource::Plc, QString()}, LineArgs{true, 2}, [&res](const LineResult& r) { res = r; });
        CHECK(res.nError == linecode::kRecipeLoadFailed);
        CHECK(rig.line.nStop == nStop0);                    // 20261015 ZJH 读不进：线没停
        CHECK(rig.rt.preparedRecipeNo() == 1);
        CHECK(rig.rt.state() == LineState::Ready);
        // 20261015 ZJH 3 号装配失败：回滚回 1 号（就绪），只报一次、算在 PLC 头上
        rig.line.bAssembleOk = false;
        int nCalls = 0;   // 20261015 ZJH 第一次（新配方）失败，回滚那次成
        quartz::vision::LineSteps steps = rig.line.steps();
        steps.fnAssemble = [&rig, &nCalls](QString* pErr) {
            ++rig.line.nAssemble;
            if (++nCalls == 1) {
                if (pErr) *pErr = QStringLiteral("assemble broke");
                return false;
            }
            return true;
        };
        rig.rt.setSteps(steps);
        rig.rt.submit(LineCommand::PrepareRecipe, LineCaller{LineSource::Plc, QString()}, LineArgs{true, 3}, [&res](const LineResult& r) { res = r; });
        CHECK(res.nError == linecode::kAssembleFailed);
        CHECK(rig.rt.preparedRecipeNo() == 1);              // 20261015 ZJH 回滚回原配方
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.vecErr.isEmpty());                        // 20261015 ZJH 回滚成了：不进出错态、不当自发错误报
    }
    {
        Rig rig;
        RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
        rig.rt.attachRecipeManager(rr.pMgr.get());
        rr.pMgr->rescan(rr.dir.path());
        rig.rt.setRecipeCommandsAvailable(false, QStringLiteral("slave"));
        bringTo(rig, LineState::Ready);
        LineResult res;
        rig.rt.submit(LineCommand::PrepareRecipe, LineCaller{LineSource::Plc, QString()}, LineArgs{true, 2}, [&res](const LineResult& r) { res = r; });
        CHECK(res.nError == linecode::kRecipeOnSlave);
        CHECK(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).nError == linecode::kRecipeOnSlave);
        CHECK(rig.rt.state() == LineState::Ready);
    }
}

namespace {
// 20261015 ZJH Q13b 评审修正用：带配方号下准备配方命令（同步回调：换型在界面线程上同步做）
LineResult prepareNo(Rig& rig, int nNo, LineSource eSrc = LineSource::Plc) {
    LineResult res;      // 20261015 ZJH 结果
    bool bDone = false;  // 20261015 ZJH 回调来了没有
    rig.rt.submit(LineCommand::PrepareRecipe, LineCaller{eSrc, QString()}, LineArgs{true, nNo}, [&res, &bDone](const LineResult& r) {
        res = r;
        bDone = true;
    });
    REQUIRE(bDone);
    return res;
}
// 20261015 ZJH 往夹具的方案目录里多写一份配方（带号或不带号）
void writeRecipeFile(RecipeRig& rr, const QString& strFile, int nRecipeNo) {
    QFile f(rr.dir.path() + QLatin1Char('/') + strFile);
    REQUIRE(f.open(QIODevice::WriteOnly));
    QString strJson = QStringLiteral("{\"name\":\"%1\",\"stations\":[]").arg(QFileInfo(strFile).completeBaseName());
    if (nRecipeNo > 0) strJson += QStringLiteral(",\"recipeNo\":%1").arg(nRecipeNo);
    f.write((strJson + QStringLiteral("}")).toUtf8());
}
}   // namespace

TEST_CASE("Q13b review A-I1: a prepare of another number that fails to assemble while unprepared stays unprepared without reacquiring the old recipe; one that succeeds clears the flag") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    QStringList lstWarn;   // 20261015 ZJH 本机告警（A-M5）
    QObject::connect(&rig.rt, &LineRuntime::warningRaised, &rig.rt, [&lstWarn](const QString& s) { lstWarn << s; });
    bringTo(rig, LineState::Ready);
    REQUIRE(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).bOk);
    const int nRelease0 = rig.line.nRelease;   // 20261015 ZJH 卸载之后的释放次数
    const int nAsm0 = rig.line.nAssemble;      // 20261015 ZJH 卸载之后的装配次数
    rig.line.bAssembleOk = false;              // 20261015 ZJH 2 号装不上（回滚那次若真装也会失败——卸载态回滚不装）
    const LineResult res = prepareNo(rig, 2);
    CHECK(res.nError == linecode::kAssembleFailed);
    CHECK(rig.rt.state() == LineState::Initialized);     // 20261015 ZJH 仍是未装配
    CHECK(rig.rt.unprepared());                          // 20261015 ZJH 仍是卸载态
    CHECK(rig.rt.preparedRecipeNo() == 0);
    CHECK(rig.line.nAssemble == nAsm0 + 1);              // 20261015 ZJH 只装了 2 号那一次；回滚不装 1 号
    CHECK(rig.line.nRelease == nRelease0 + 1);           // 20261015 ZJH 第一次装配的半截放掉
    CHECK(rig.vecErr.isEmpty());                         // 20261015 ZJH 不进出错态
    CHECK(rr.pMgr->currentRecipeNo() == 1);              // 20261015 ZJH 方案内容换回原配方
    REQUIRE(lstWarn.size() == 1);                        // 20261015 ZJH 本机告警一条（A-M5）
    CHECK(lstWarn.first().contains(QStringLiteral("准备 2 号")));   // 20261015 ZJH 点名是哪个号没准备成
    // 20261015 ZJH 成功路径：卸载态里准备别的号——装上、清卸载标记、就绪
    rig.line.bAssembleOk = true;
    CHECK(prepareNo(rig, 3).bOk);
    CHECK_FALSE(rig.rt.unprepared());
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.rt.preparedRecipeNo() == 3);
}

TEST_CASE("Q13b review A-I2: after an unprepare a failed reset leaves an error without the unprepared flag, and a re-apply recovers") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    REQUIRE(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).bOk);
    rig.line.bAssembleOk = false;   // 20261015 ZJH 复位时相机被别的进程占着
    CHECK(rig.run(LineCommand::Reset, LineSource::Plc, QString()).nError == linecode::kAssembleFailed);
    CHECK(rig.rt.state() == LineState::Error);
    CHECK_FALSE(rig.rt.unprepared());   // 20261015 ZJH 卸载语义到出错为止
    rig.line.bAssembleOk = true;        // 20261015 ZJH 修好了
    const int nAsm0 = rig.line.nAssemble;
    QString strErr;
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Ui, QStringLiteral("tester")}, ReassemblePolicy::KeepState, true, &strErr));   // 20261015 ZJH 重新应用
    CHECK(rig.line.nAssemble == nAsm0 + 1);   // 20261015 ZJH 真装了（原来卸载闸静默不装、还报成功）
    CHECK(rig.rt.state() == LineState::Ready);
}

TEST_CASE("Q13b review A-M1: a slave answers 0x2205 to prepare and unprepare in every state") {
    const LineState arrStates[] = {LineState::Preoperational, LineState::Initialized, LineState::Ready, LineState::Running, LineState::Error, LineState::Halted};
    for (const LineState eState : arrStates) {
        INFO("state ", quartz::vision::lineStateName(eState).toStdString());
        Rig rig;
        RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
        rig.rt.attachRecipeManager(rr.pMgr.get());
        rr.pMgr->rescan(rr.dir.path());
        rig.rt.setRecipeCommandsAvailable(false, QStringLiteral("slave"));
        bringTo(rig, eState);
        CHECK(prepareNo(rig, 2).nError == linecode::kRecipeOnSlave);
        CHECK(rig.run(LineCommand::UnprepareRecipe, LineSource::Plc, QString()).nError == linecode::kRecipeOnSlave);
        CHECK(rig.rt.state() == eState);   // 20261015 ZJH 什么都没动
    }
}

TEST_CASE("Q13b review B-I5: a dirty recipe that cannot be saved answers 0x2203 and a failing precheck answers 0x2202, neither stops the line, and the precheck sees the target") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    const int nStop0 = rig.line.nStop;   // 20261015 ZJH 之前的停线次数
    rr.sol.markDirty();                  // 20261015 ZJH 当前配方有未存改动
    rr.pMgr->setSaver([](QString* pErr) {
        if (pErr) *pErr = QStringLiteral("disk full");
        return false;
    });
    CHECK(prepareNo(rig, 2).nError == linecode::kRecipeSaveFailed);
    CHECK(rig.line.nStop == nStop0);     // 20261015 ZJH 存不下：没停线
    CHECK(rig.rt.preparedRecipeNo() == 1);
    CHECK(rig.rt.state() == LineState::Ready);
    rr.sol.clearDirty();
    QString strSeen;                     // 20261015 ZJH 预检看到的方案名
    rr.pMgr->setPrecheck([&strSeen](const quartz::vision::Solution& next, QString* pErr) {
        strSeen = next.strName;
        if (pErr) *pErr = QStringLiteral("trigger loop");
        return false;
    });
    const LineResult res = prepareNo(rig, 3);
    CHECK(res.nError == linecode::kRecipeLoadFailed);
    CHECK(res.strWhy.contains(QStringLiteral("trigger loop")));
    CHECK(strSeen == QStringLiteral("c"));   // 20261015 ZJH 预检拿到的是目标方案
    CHECK(rig.line.nStop == nStop0);         // 20261015 ZJH 预检不过：没停线
    CHECK(rig.rt.preparedRecipeNo() == 1);
    CHECK(rig.vecErr.isEmpty());
}

TEST_CASE("Q13b review B-I5: when the rollback also fails the error is raised once with the PLC as source and the command answers 0x2111") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    rig.line.bAssembleOk = false;   // 20261015 ZJH 新的装不上，回滚也装不上
    CHECK(prepareNo(rig, 2).nError == linecode::kAssembleFailed);
    CHECK(rig.rt.state() == LineState::Error);
    REQUIRE(rig.vecErr.size() == 1);                        // 20261015 ZJH 只报一次
    CHECK(rig.vecErr.first().eSource == LineSource::Plc);   // 20261015 ZJH 算在命令头上（控制块不当自发错误再报一遍）
    CHECK(rig.vecErr.first().nCode == linecode::kAssembleFailed);
}

TEST_CASE("Q13b review B-I5: a PLC prepare runs the recipe manager's audits under PLC and restores the logged-in user afterwards") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    const QString strPrev = quartz::foundation::Audit::user();   // 20261015 ZJH 用例结束还原
    quartz::foundation::Audit::setUser(QStringLiteral("tester"));
    QString strDuring;   // 20261015 ZJH 换型期间的审计用户（管理器的「切换方案」等按它记）
    rr.pMgr->setPrecheck([&strDuring](const quartz::vision::Solution&, QString*) {
        strDuring = quartz::foundation::Audit::user();
        return true;
    });
    CHECK(prepareNo(rig, 2).bOk);
    CHECK(strDuring == QStringLiteral("PLC"));
    CHECK(quartz::foundation::Audit::user() == QStringLiteral("tester"));   // 20261015 ZJH 换完还原
    quartz::foundation::Audit::setUser(strPrev);
}

TEST_CASE("Q13b review A-M2 / B-I6: booting into a startup error enters Error with source Boot and code 0x2202, publishes no idle non-error state first and audits one boot entry") {
    Rig rig;
    QVector<QPair<LineState, bool>> vecPub;   // 20261015 ZJH 每次 stateChanged 时的（状态、忙）
    QObject::connect(&rig.rt, &LineRuntime::stateChanged, &rig.rt, [&rig, &vecPub] { vecPub.append(qMakePair(rig.rt.state(), rig.rt.busy())); });
    rig.rt.bootIntoError(QStringLiteral("boot recipe broken"), linecode::kRecipeLoadFailed);
    CHECK(rig.rt.state() == LineState::Error);
    REQUIRE(rig.vecErr.size() == 1);
    CHECK(rig.vecErr.first().eSource == LineSource::Boot);
    CHECK(rig.vecErr.first().nCode == linecode::kRecipeLoadFailed);
    CHECK(rig.rt.lastError() == QStringLiteral("boot recipe broken"));
    REQUIRE_FALSE(vecPub.isEmpty());
    for (const auto& pub : vecPub) {
        INFO("published ", quartz::vision::lineStateName(pub.first).toStdString(), " busy ", pub.second);
        CHECK((pub.second || pub.first == LineState::Error || pub.first == LineState::Preoperational));   // 20261015 ZJH 没有「未装配 / 就绪、不忙」那一拍
    }
    CHECK(rig.auditCount(QStringLiteral("产线开机")) == 1);   // 20261015 ZJH 只一条开机审计（B-M9）
    CHECK(rig.vecAudit.last().strTo.startsWith(QStringLiteral("出错")));
    CHECK(rig.line.nAssemble == 1);   // 20261015 ZJH 空方案照样装（组合根的各出口接好）
}

TEST_CASE("Q13b review A-Q1: a halted line reports prepared recipe number 0 until reset") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    CHECK(rig.rt.preparedRecipeNo() == 1);
    REQUIRE(rig.run(LineCommand::Halt, LineSource::Plc, QString()).bOk);
    CHECK(rig.rt.preparedRecipeNo() == 0);   // 20261015 ZJH 停机：资源都放了（同卸载）
    REQUIRE(rig.run(LineCommand::Reset, LineSource::Plc, QString()).bOk);
    CHECK(rig.rt.preparedRecipeNo() == 1);
}

TEST_CASE("Q13b review A-Q3 / A-C1: a number added after the last scan is found by one rescan; a conflicted temporary number cannot be prepared") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    writeRecipeFile(rr, QStringLiteral("d.json"), 0);   // 20261015 ZJH 扫描之后才拷进来的配方（下一次扫描分到 3 号）
    CHECK(prepareNo(rig, 3).bOk);                       // 20261015 ZJH 先重扫一次再找
    CHECK(rig.rt.preparedRecipeNo() == 3);
    // 20261015 ZJH 两份都写着 7 号、没有归属记录：谁都不留，各用临时号——临时号与 7 号 PLC 都换不到
    writeRecipeFile(rr, QStringLiteral("x.json"), 7);
    writeRecipeFile(rr, QStringLiteral("y.json"), 7);
    rr.pMgr->rescan(rr.dir.path());
    CHECK(rr.pMgr->recipeCount() == 3);                 // 20261015 ZJH a、b、d（撞号的不算）
    int nTemp = 0;                                      // 20261015 ZJH 撞号那份的临时号
    for (const auto& info : rr.pMgr->recipes()) {
        if (info.bNoConflict) nTemp = info.nRecipeNo;
    }
    REQUIRE(nTemp > 0);
    CHECK(prepareNo(rig, nTemp).nError == linecode::kRecipeUnknown);
    CHECK(prepareNo(rig, 7).nError == linecode::kRecipeUnknown);
    CHECK(rig.rt.preparedRecipeNo() == 3);
    // 20261015 ZJH 正在跑的 d（3 号）也被撞了号（没有归属记录：谁都不留）：B+18 报 0（临时号不报给 PLC）
    writeRecipeFile(rr, QStringLiteral("0.json"), 3);
    rr.pMgr->rescan(rr.dir.path());
    CHECK(rig.rt.preparedRecipeNo() == 0);
}

// =====================================================================================
// 20261015 ZJH Q13d-T3 单次运行、作业号、迭代参数（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R1–R5、R10）
// =====================================================================================
namespace {

using quartz::vision::ExposeType;        // 20261015 ZJH 开放参数类型（REAL / INT 等），造迭代参数用
using quartz::vision::LineIterParam;     // 20261015 ZJH 一条迭代参数（类型 + 位号 + 值）
using quartz::vision::LineResultHub;     // 20261015 ZJH 结果汇集器：按作业把各工位记录并成一条结果
using quartz::vision::LineResultInbox;   // 20261015 ZJH 汇集器的收件箱接口
using quartz::vision::LineResultRecord;  // 20261015 ZJH 汇集器交出的一条结果
using quartz::vision::LineResultState;   // 20261015 ZJH 结果状态（已完成 / 失败 / 已中止）
using quartz::vision::RunRecord;         // 20261015 ZJH 工位一次运行的记录（喂给汇集器）

// 20261015 ZJH 收件箱：记下汇集器交出来的结果
struct HubInbox : LineResultInbox {
    QVector<LineResultRecord> vec;   // 20261015 ZJH 按交付顺序存下的结果，用例按下标核
    void deliver(const LineResultRecord& rec) override { vec.push_back(rec); }   // 20261015 ZJH 汇集器交一条就追加一条
};

// 20261015 ZJH 一套：假产线 + 运行时 + 汇集器；单次运行的步骤也是假的（只记次数、维护「装配器在跑」）
struct SingleRig : Rig {
    LineResultHub hub;                                   // 20261015 ZJH 汇集器
    std::shared_ptr<HubInbox> pInbox = std::make_shared<HubInbox>();   // 20261015 ZJH 收件箱
    QStringList   lstStations{QStringLiteral("甲"), QStringLiteral("乙")};   // 20261015 ZJH 出结果的工位
    int           nSingleStart = 0, nSingleStop = 0;     // 20261015 ZJH 次数
    bool          bSingleStartOk = true;                 // 20261015 ZJH 单次起不起得来
    bool          bIterOk = true;                        // 20261015 ZJH 迭代参数核不核得过
    QVector<QVector<LineIterParam>> vecIterCalls;        // 20261015 ZJH 每次设迭代参数的那一组
    QStringList   lstWarn;                               // 20261015 ZJH warningRaised

    // 20261015 ZJH 构造：装上单次运行的假步骤、接汇集器与收件箱、缩短超时、收警告
    SingleRig() {
        LineSteps st = line.steps();   // 20261015 ZJH 在基础假步骤上补单次运行的四步
        st.fnJobStations = [this] { return lstStations; };   // 20261015 ZJH 参与这一单的工位：用例可改 lstStations（清空测「没有工位」）
        // 20261015 ZJH 起单次运行：记次数；bSingleStartOk 假时模拟相机起不来
        st.fnSingleStart = [this](const QStringList&, QString* pErr) {
            ++nSingleStart;   // 20261015 ZJH 记一次「起单次」
            // 20261015 ZJH 用例要求起失败：写原因、返回假
            if (!bSingleStartOk) {
                if (pErr) *pErr = QStringLiteral("camera B failed");   // 20261015 ZJH 调用方要原因才写
                return false;   // 20261015 ZJH 假 = 没起来
            }
            line.bStarted = true;   // 20261015 ZJH 装配器起了
            return true;   // 20261015 ZJH 真 = 起来了
        };
        st.fnSingleStop = [this] { ++nSingleStop; line.bStarted = false; };   // 20261015 ZJH 停单次：记次数、装配器停
        // 20261015 ZJH 设迭代参数：每次都记下这一组（空组 = 清回配方值）；bIterOk 假时非空组核不过
        st.fnSetIterParams = [this](const QVector<LineIterParam>& vec, QString* pWhy) {
            vecIterCalls.push_back(vec);   // 20261015 ZJH 记下这次设的是哪一组
            // 20261015 ZJH 非空且用例要求核不过：写原因、返回假（清空永远成功）
            if (!vec.isEmpty() && !bIterOk) {
                if (pWhy) *pWhy = QStringLiteral("REAL#9 没有开放参数");   // 20261015 ZJH 原因里带位号，用例按它认警告
                return false;   // 20261015 ZJH 假 = 核不过
            }
            return true;   // 20261015 ZJH 真 = 设上了
        };
        rt.setSteps(st);   // 20261015 ZJH 把补好的步骤交给被测运行时
        hub.addInbox(pInbox);   // 20261015 ZJH 汇集器出的结果送到本收件箱
        rt.setResultHub(&hub);   // 20261015 ZJH 运行时接上汇集器（没接时单次运行回「本版不支持」）
        rt.setSingleJobTimeoutMs(1000);   // 20261015 ZJH 最短：超时用例不等太久
        QObject::connect(&rt, &LineRuntime::warningRaised, &rt, [this](const QString& w) { lstWarn << w; });   // 20261015 ZJH 收下每条警告文字
    }
    // 20261015 ZJH 一个工位交来一条有帧的记录
    void feed(const QString& strStation, bool bOk) {
        RunRecord r;   // 20261015 ZJH 造一条运行记录
        r.strStation = strStation;   // 20261015 ZJH 哪个工位交的
        r.bHasFrame = true;   // 20261015 ZJH 有帧：汇集器才算这个工位交过
        r.bOk = bOk;   // 20261015 ZJH 这个工位的判定
        hub.onRecord(r);   // 20261015 ZJH 直接喂给汇集器（同步处理）
    }
    // 20261015 ZJH 带参数下一条命令并等它完成
    LineResult runWith(LineCommand eCmd, LineSource eSrc, const LineArgs& args) {
        LineResult res;   // 20261015 ZJH 命令结果
        bool bDone = false;   // 20261015 ZJH 回调来了没有
        // 20261015 ZJH 下命令：来源由用例指定（PLC 带迭代参数才生效），回调里抄结果
        rt.submit(eCmd, LineCaller{eSrc, QStringLiteral("tester")}, args, [&res, &bDone](const LineResult& r) {
            res = r;   // 20261015 ZJH 抄下结果
            bDone = true;   // 20261015 ZJH 标记已回
        });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));   // 20261015 ZJH 转事件循环等回调，最多 5 s
        return res;   // 20261015 ZJH 返回这条命令的结果
    }
};

// 20261015 ZJH 一组迭代参数：REAL#0 = 1.5
QVector<LineIterParam> oneIter() {
    LineIterParam p;   // 20261015 ZJH 唯一一条参数
    p.eType = ExposeType::Real;   // 20261015 ZJH 实数型
    p.nSlot = 0;   // 20261015 ZJH 位号 0
    p.value = 1.5f;   // 20261015 ZJH 临时值
    return {p};   // 20261015 ZJH 只含这一条的一组
}

}   // namespace

// 20261015 ZJH 单次运行：就绪下收 → 进 72 当场回命令完成 → 汇集器说齐了 → 停装配器 → 回就绪；作业号分配、结果号、审计
TEST_CASE("Q13d-T3 runtime: a single job acks on entering 72 and returns to Ready when the hub reports the result") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 先走到就绪（单次运行只在就绪下收）
    const LineResult res = rig.run(LineCommand::StartSingleJob);   // 20261015 ZJH 界面下单次运行
    // 20261015 ZJH 这段测：进 72 当场回成功、运行位亮、不算忙、作业号 1、只起单次不起整条线
    CHECK(res.bOk);
    CHECK(res.nError == linecode::kNoError);
    CHECK(rig.rt.state() == LineState::SingleExecution);
    CHECK(rig.rt.stateCode() == 72);
    CHECK((rig.rt.statusBits() & linebits::kRunning) != 0);
    CHECK_FALSE(rig.rt.busy());   // 20261015 ZJH 单次运行不算忙（停止 / 中止要收得进来）
    CHECK(rig.rt.runningJobId() == 1);
    CHECK(rig.hub.runningJobId() == 1);
    CHECK(rig.nSingleStart == 1);
    CHECK(rig.line.nStart == 0);   // 20261015 ZJH 不走整条线的起（装配工位、对位、主从都不起）
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 甲先交
    CHECK(rig.rt.state() == LineState::SingleExecution);   // 20261015 ZJH 乙还没到
    rig.feed(QStringLiteral("乙"), true);   // 20261015 ZJH 乙交：齐了，汇集器出「已完成」
    REQUIRE(pumpUntil([&rig] { return rig.rt.state() == LineState::Ready; }, 3000));   // 20261015 ZJH 完成回调是排队来的，转事件循环等回就绪
    // 20261015 ZJH 这段测收尾：装配器停一次、作业号归 0、只出一条「已完成」、审计记一条、迭代参数起前与收尾各清一次
    CHECK(rig.nSingleStop == 1);
    CHECK(rig.rt.runningJobId() == 0);
    CHECK_FALSE(rig.rt.singleRunning());
    REQUIRE(rig.pInbox->vec.size() == 1);
    CHECK(rig.pInbox->vec[0].eState == LineResultState::Completed);
    CHECK(rig.pInbox->vec[0].nJobId == 1);
    CHECK(rig.auditCount(QStringLiteral("单次运行完成")) == 1);
    CHECK(rig.vecAudit.last().strTo.contains(QStringLiteral("已完成")));
    CHECK(rig.vecIterCalls.size() == 2);   // 20261015 ZJH 起之前清一次、收尾清一次（界面来的：配方值）
    CHECK(rig.vecIterCalls.first().isEmpty());
    // 20261015 ZJH 第二单：作业号递增
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);
    CHECK(rig.rt.runningJobId() == 2);
}

// 20261015 ZJH 停止（8）等这一单做完（期间算忙）；中止（9）立即、补一条「已中止」
TEST_CASE("Q13d-T3 runtime: Stop waits for the single job, Abort ends it at once with an aborted result") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起第一单
    bool bStopDone = false;   // 20261015 ZJH 停止的回调到了没有
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&bStopDone](const LineResult&) { bStopDone = true; });   // 20261015 ZJH PLC 下停止，不等回调（它要等这一单做完）
    // 20261015 ZJH 这段测：停止挂着时算忙、标签「停止中」、再来的命令拒忙
    CHECK_FALSE(bStopDone);   // 20261015 ZJH 在等这一单
    CHECK(rig.rt.busy());
    CHECK(rig.rt.busyLabel() == QStringLiteral("停止中"));
    CHECK(rig.run(LineCommand::Stop).nError == linecode::kBusy);   // 20261015 ZJH 等的期间别的命令拒「忙」
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 甲交（合格）
    rig.feed(QStringLiteral("乙"), false);   // 20261015 ZJH 乙交（不合格）：齐了，这一单做完
    REQUIRE(pumpUntil([&bStopDone] { return bStopDone; }, 3000));   // 20261015 ZJH 等挂着的停止回来
    // 20261015 ZJH 这段测：做完才停、回就绪、不再忙、结果是「已完成」、停止审计记一条
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK_FALSE(rig.rt.busy());
    REQUIRE(rig.pInbox->vec.size() == 1);
    CHECK(rig.pInbox->vec[0].eState == LineResultState::Completed);   // 20261015 ZJH 做完了才停
    CHECK(rig.auditCount(QStringLiteral("产线停止")) == 1);   // 20261015 ZJH 停止等完才记
    // 20261015 ZJH Q13d 评审 A-I2：停止在等这一单时，中止抢在前面——立即收尾（已中止），挂着的停止一并回成功
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起第二单
    bool bStop2Done = false;   // 20261015 ZJH 第二次停止的回调
    LineResult stop2;          // 20261015 ZJH 它的结果
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Plc, QString()}, LineArgs{}, [&](const LineResult& r) { bStop2Done = true; stop2 = r; });   // 20261015 ZJH 再挂一个停止，回调里抄结果
    // 20261015 ZJH 这段测：停止挂着时只挡启动类命令，中止 / 停机 / 复位放行；中止后停止一并回成功、出「已中止」
    CHECK_FALSE(bStop2Done);   // 20261015 ZJH 在等这一单
    CHECK(rig.rt.busyBlocks(LineCommand::StartContinuous));   // 20261015 ZJH 别的命令仍算忙
    CHECK_FALSE(rig.rt.busyBlocks(LineCommand::Abort));       // 20261015 ZJH 中止 / 停机 / 复位不挡
    CHECK_FALSE(rig.rt.busyBlocks(LineCommand::Halt));
    CHECK_FALSE(rig.rt.busyBlocks(LineCommand::Reset));
    CHECK(rig.run(LineCommand::Abort).bOk);   // 20261015 ZJH 中止当场收得进来
    CHECK(bStop2Done);                        // 20261015 ZJH 挂着的停止一并回
    CHECK(stop2.bOk);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK_FALSE(rig.rt.busy());
    REQUIRE(rig.pInbox->vec.size() == 2);
    CHECK(rig.pInbox->vec[1].eState == LineResultState::Aborted);
    // 20261015 ZJH 中止：已到的值照填，状态「已中止」，当场回就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起第三单
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 只到了甲，乙没来
    CHECK(rig.run(LineCommand::Abort).bOk);   // 20261015 ZJH 中止：当场收尾
    // 20261015 ZJH 这段测：中止立即回就绪、第三条结果是「已中止」、装配器累计停了三次
    CHECK(rig.rt.state() == LineState::Ready);
    REQUIRE(rig.pInbox->vec.size() == 3);
    CHECK(rig.pInbox->vec[2].eState == LineResultState::Aborted);
    CHECK(rig.nSingleStop == 3);
    pumpUntil([] { return false; }, 50);   // 20261015 ZJH 中止补的那条的完成回调晚到：按作业号认出是收过尾的，不管
    CHECK(rig.rt.state() == LineState::Ready);
}

// 20261015 ZJH 作业超时：补一条「失败」、回就绪、报警告；不进出错态
TEST_CASE("Q13d-T3 runtime: a single job that times out yields a failed result and goes back to Ready, not Error") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套（超时已缩到 1 s）
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起一单
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 乙一直不来
    REQUIRE(pumpUntil([&rig] { return rig.rt.state() != LineState::SingleExecution; }, 4000));   // 20261015 ZJH 等超时把它收掉，最多 4 s
    // 20261015 ZJH 这段测：回就绪不进出错、结果「失败」、一条带「超时」的警告、装配器停了
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.lstErrors.isEmpty());
    REQUIRE(rig.pInbox->vec.size() == 1);
    CHECK(rig.pInbox->vec[0].eState == LineResultState::Failed);
    REQUIRE(rig.lstWarn.size() == 1);
    CHECK(rig.lstWarn.first().contains(QStringLiteral("超时")));
    CHECK(rig.nSingleStop == 1);
}

// 20261015 ZJH 起不来进出错态（同连续运行）；一个参与工位都没有回 0x2408、状态不动；没接汇集器回 0x2405
TEST_CASE("Q13d-T3 runtime: single job refusals and start failure") {
    // 20261015 ZJH 第一段测：装配器起不来 → 命令失败（错误码「启动失败」）、进出错态、作业号没留下
    {
        SingleRig rig;   // 20261015 ZJH 独立一套
        bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
        rig.bSingleStartOk = false;   // 20261015 ZJH 让假的「起单次」失败
        const LineResult res = rig.run(LineCommand::StartSingleJob);   // 20261015 ZJH 下单次运行
        CHECK_FALSE(res.bOk);
        CHECK(res.nError == linecode::kStartFailed);
        CHECK(rig.rt.state() == LineState::Error);
        CHECK(rig.rt.runningJobId() == 0);
        CHECK(rig.hub.runningJobId() == 0);
    }
    // 20261015 ZJH 第二段测：一个参与工位都没有 → 回「没有工位」、状态不动、根本没去起
    {
        SingleRig rig;   // 20261015 ZJH 独立一套
        bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
        rig.lstStations.clear();   // 20261015 ZJH 清空参与工位
        const LineResult res = rig.run(LineCommand::StartSingleJob);   // 20261015 ZJH 下单次运行
        CHECK(res.nError == linecode::kNoSingleStations);
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.nSingleStart == 0);
    }
    // 20261015 ZJH 第三段测：没接汇集器 → 回「本版不支持」
    {
        SingleRig rig;   // 20261015 ZJH 独立一套
        rig.rt.setResultHub(nullptr);   // 20261015 ZJH 摘掉汇集器
        bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
        CHECK(rig.run(LineCommand::StartSingleJob).nError == linecode::kNotSupported);
    }
    // 20261015 ZJH 第四段测：运行中下单次运行 → 状态不允许
    {
        SingleRig rig;   // 20261015 ZJH 别的状态：同启动（状态不允许）
        bringTo(rig, LineState::Running);   // 20261015 ZJH 走到运行中
        CHECK(rig.run(LineCommand::StartSingleJob).nError == linecode::kNotExecutable);
    }
}

// 20261015 ZJH 单次运行中：启动连续 / 准备配方状态不允许；重装记成欠装、这一单做完补；复位先中止这一单
TEST_CASE("Q13d-T3 runtime: during a single job reassembly is owed until it ends and Reset aborts it") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起一单
    // 20261015 ZJH 这段测：单次中再下启动连续 → 状态不允许
    CHECK(rig.run(LineCommand::StartContinuous).nError == linecode::kNotExecutable);
    const int nAsmBefore = rig.line.nAssemble;   // 20261015 ZJH 重装前的装配次数
    QString strErr;   // 20261015 ZJH 重装失败原因（这里不该失败）
    // 20261015 ZJH 这段测：单次中重装返回真但只记欠装、不当场装
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));
    CHECK(rig.line.nAssemble == nAsmBefore);   // 20261015 ZJH 没当场装
    CHECK(rig.rt.reassemblyOwed());
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 甲交
    rig.feed(QStringLiteral("乙"), true);   // 20261015 ZJH 乙交：这一单做完
    REQUIRE(pumpUntil([&rig, nAsmBefore] { return rig.line.nAssemble == nAsmBefore + 1; }, 3000));   // 20261015 ZJH 做完补装
    CHECK(rig.rt.state() == LineState::Ready);   // 20261015 ZJH 保持原运行态：单次不算「在跑」，装完停着
    CHECK(rig.line.nStart == 0);
    // 20261015 ZJH 复位：先中止这一单（补一条「已中止」）再重新装配
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 再起一单
    CHECK(rig.run(LineCommand::Reset).bOk);   // 20261015 ZJH 单次中复位
    CHECK(rig.rt.state() == LineState::Ready);
    REQUIRE(rig.pInbox->vec.size() == 2);
    CHECK(rig.pInbox->vec[1].eState == LineResultState::Aborted);
    CHECK_FALSE(rig.rt.singleRunning());
}

// 20261029 ZJH 审核 A2-5：单次运行中收到「装完就起」（Run）的重装——设备页绑相机 / BV 导入时调用方拿 assembler.started() 判「在跑」，单次运行里它为真，
// 于是传进来 Run。记成欠装时要降成「保持原运行态」，这一单做完补装那一刻按当时的运行态重判：没人按启动，补装完停在就绪、不起连续运行
TEST_CASE("Audit A2-5 runtime: a Run reassembly owed during a single job is re-judged when it is flushed and does not start continuous running") {
    SingleRig rig;   // 20261029 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261029 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261029 ZJH 起一单（装配器此刻在跑）
    REQUIRE(rig.line.bStarted);   // 20261029 ZJH 前提：调用方看到的「在跑」为真
    const int nAsmBefore = rig.line.nAssemble;   // 20261029 ZJH 重装前的装配次数
    QString strErr;   // 20261029 ZJH 重装失败原因（这里不该失败）
    // 20261029 ZJH 这段测：单次中来的 Run 重装只记欠装、不当场装
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::Run, true, &strErr));   // 20261029 ZJH 设备页 / BV 导入的「装完就起」：收下（推迟做）
    CHECK(rig.line.nAssemble == nAsmBefore);   // 20261029 ZJH 没当场装（不打断这一单）
    CHECK(rig.rt.reassemblyOwed());            // 20261029 ZJH 记成欠装
    rig.feed(QStringLiteral("甲"), true);   // 20261029 ZJH 甲交
    rig.feed(QStringLiteral("乙"), true);   // 20261029 ZJH 乙交：这一单做完 → 收尾 → 下一拍补装
    REQUIRE(pumpUntil([&rig, nAsmBefore] { return rig.line.nAssemble == nAsmBefore + 1; }, 3000));   // 20261029 ZJH 等补装（补装与起线在同一拍里做完）
    // 20261029 ZJH 这段测：补装完停在就绪——没起整条线、没开连续作业、欠装已还
    CHECK(rig.rt.state() == LineState::Ready);   // 20261029 ZJH 停在就绪（原来进了运行中 136）
    CHECK(rig.line.nStart == 0);                 // 20261029 ZJH 整条线的起一次都没调
    CHECK(rig.rt.runningJobId() == 0);           // 20261029 ZJH 没开连续作业
    CHECK_FALSE(rig.rt.reassemblyOwed());        // 20261029 ZJH 欠装已还
}

// 20261029 ZJH 审核 A6-1：忙时（优雅停止在等动作做完）收到「装完就起」（Run）的 reassembleWhenIdle——记欠装时同样要降成「保持原运行态」。
// 20261029 ZJH 原样留着 Run 的话，停止做完补装那一刻会把刚停下的线又起起来（没人按启动、推翻了这条停止）
TEST_CASE("Audit A6-1 runtime: a Run reassembly owed while a graceful stop waits is re-judged when flushed and does not restart the line") {
    Rig rig;                     // 20261029 ZJH 假产线 + 运行时
    rig.rt.setBusyPollMs(5);     // 20261029 ZJH 优雅停止查得勤一点（用例快）
    bringTo(rig, LineState::Running);   // 20261029 ZJH 开机自动运行
    rig.line.strBusyAction = QStringLiteral("装配1");   // 20261029 ZJH 有动作在跑：停止要等它
    bool bDone = false;          // 20261029 ZJH 停止回了没有
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Ui, QString()}, LineArgs{}, [&bDone](const LineResult&) { bDone = true; });   // 20261029 ZJH 界面停止（优雅）
    REQUIRE(rig.rt.busy());      // 20261029 ZJH 前提：停止在等 = 忙
    const int nAsm0 = rig.line.nAssemble;   // 20261029 ZJH 补装前的装配次数
    const int nStart0 = rig.line.nStart;    // 20261029 ZJH 补装前的起线次数
    QString strErr;              // 20261029 ZJH 失败原因（这里不该失败）
    // 20261029 ZJH 这段测：忙时来的 Run 只记欠装、不当场装
    CHECK(rig.rt.reassembleWhenIdle(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::Run, true, &strErr));   // 20261029 ZJH 收下（推迟做）
    CHECK(rig.rt.reassemblyOwed());               // 20261029 ZJH 记成欠装
    CHECK(rig.line.nAssemble == nAsm0);           // 20261029 ZJH 没当场装
    rig.line.strBusyAction.clear();               // 20261029 ZJH 动作做完 → 停 → 下一拍补装
    REQUIRE(pumpUntil([&] { return bDone && !rig.rt.reassemblyOwed(); }, 3000));   // 20261029 ZJH 等停止回、欠装还掉
    pumpUntil([] { return false; }, 60);          // 20261029 ZJH 再转一会儿：补装若要起线也已经起了
    // 20261029 ZJH 这段测：补装了一次、停在就绪——线没被补装拉起来（原来按 Run 起了线：nStart + 1、运行中）
    CHECK(rig.line.nAssemble == nAsm0 + 1);       // 20261029 ZJH 补装了
    CHECK(rig.line.nStart == nStart0);            // 20261029 ZJH 没起线
    CHECK(rig.rt.state() == LineState::Ready);    // 20261029 ZJH 停在就绪
}

// 20261029 ZJH 审核 P3c（P2e 报）：「忙」只因外部的局部等待（ResponsiveWait：界面线程在局部循环里等装配器收尾 / 开相机 / 写图队列清空，
// 20261029 ZJH 这一段不在运行时自己的忙标记里）时来的 reassembleWhenIdle 记成欠装——原来等待结束时什么通知都没有（不发 stateChanged），
// 20261029 ZJH 欠装要等下一次状态变化才补，方案已改、运行还是旧的；现在等待结束后一个查询间隔内就补
TEST_CASE("Audit P3c runtime: a reassembly owed only because of an outside responsive wait is done once the wait ends, without another state change") {
    // 20261029 ZJH 用例里开局部等待的作用域守卫（不论怎么出去都关掉，别漏给后面的用例；同 TestHc13Lifecycle 的 EnableWait）
    struct WaitOn {
        WaitOn() { quartz::foundation::ResponsiveWait::setEnabled(true); }     // 20261029 ZJH 开：主线程上的等待走局部循环
        ~WaitOn() { quartz::foundation::ResponsiveWait::setEnabled(false); }   // 20261029 ZJH 关：恢复缺省
    };
    Rig rig;                                      // 20261029 ZJH 假产线 + 运行时
    rig.rt.setBusyPollMs(5);                      // 20261029 ZJH 欠装重查得勤一点（用例快）
    bringTo(rig, LineState::Ready);               // 20261029 ZJH 开机、停在就绪（运行时自己不忙）
    const int nAsm0 = rig.line.nAssemble;         // 20261029 ZJH 之前的装配次数
    WaitOn on;                                    // 20261029 ZJH 开局部等待
    bool bBusyInWait = false;                     // 20261029 ZJH 等的时候运行时说不说忙
    bool bAccepted = false;                       // 20261029 ZJH 重装收下了没有
    bool bOwedInWait = false;                     // 20261029 ZJH 等的时候记成欠装没有
    QString strErr;                               // 20261029 ZJH 失败原因（这里不该失败）
    // 20261029 ZJH 等的时候（局部循环里定时器照走）来一次 reassembleWhenIdle：只因局部等待而忙，记成欠装
    QTimer::singleShot(30, &rig.rt, [&] {
        bBusyInWait = rig.rt.busy();              // 20261029 ZJH 前提：局部等待算忙
        bAccepted = rig.rt.reassembleWhenIdle(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr);   // 20261029 ZJH 收下（推迟做）
        bOwedInWait = rig.rt.reassemblyOwed();    // 20261029 ZJH 记成欠装
    });
    quartz::foundation::ResponsiveWait::run([] { QThread::msleep(150); });   // 20261029 ZJH 一段 150 ms 的纯等待（界面线程进局部循环）
    REQUIRE(bBusyInWait);                         // 20261029 ZJH 前提成立：定时器在等待里跑了、看到忙
    CHECK(bAccepted);                             // 20261029 ZJH 收下了
    CHECK(bOwedInWait);                           // 20261029 ZJH 当时记成欠装
    // 20261029 ZJH 这段测：等待结束了、运行时的状态没变过——欠装照样补上（修复前一直欠着，要等下一次状态变化）
    CHECK(pumpUntil([&rig] { return !rig.rt.reassemblyOwed(); }, 1000));   // 20261029 ZJH 欠装还掉
    CHECK(rig.line.nAssemble == nAsm0 + 1);       // 20261029 ZJH 补装了一次
    CHECK(rig.rt.state() == LineState::Ready);    // 20261029 ZJH 保持原运行态：停在就绪
}

// 20261015 ZJH 作业号：进运行中分配（开机自动运行、启动、重装后自动恢复都是新作业），离开归 0；汇集器同步
TEST_CASE("Q13d-T3 runtime: every entry into Running opens a new continuous job and leaving ends it") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Running);   // 20261015 ZJH 开机自动运行
    // 20261015 ZJH 这段测：进运行中分到作业 1，运行时与汇集器一致；连续作业每条记录出一条结果、带作业号
    CHECK(rig.rt.runningJobId() == 1);
    CHECK(rig.hub.runningJobId() == 1);
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 连续作业：每条记录一条结果
    REQUIRE(rig.pInbox->vec.size() == 1);
    CHECK(rig.pInbox->vec[0].nJobId == 1);
    QString strErr;   // 20261015 ZJH 重装失败原因
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));   // 20261015 ZJH 运行中重装：保持原运行态，装完自动再起
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.rt.runningJobId() == 2);   // 20261015 ZJH 重装后自动恢复：新作业
    CHECK(rig.run(LineCommand::Stop).bOk);   // 20261015 ZJH 停线：离开运行中
    // 20261015 ZJH 这段测：停了作业号归 0、汇集器同步；没作业时的记录不出结果；再启动分到作业 3
    CHECK(rig.rt.runningJobId() == 0);
    CHECK(rig.hub.runningJobId() == 0);
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 没有作业：不出结果
    CHECK(rig.pInbox->vec.size() == 1);
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);   // 20261015 ZJH 界面再启动连续运行
    CHECK(rig.rt.runningJobId() == 3);
}

// 20261015 ZJH 迭代参数：PLC 启动带的设到会话覆盖；核不过命令照常成功、带警告码 0x4210 并报警；重装后自动恢复运行沿用；界面启动 = 配方值（清）
TEST_CASE("Q13d-T3 runtime: iteration parameters follow the PLC start, survive automatic restarts and are cleared by a UI start") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    LineArgs args;   // 20261015 ZJH PLC 启动命令带的参数
    args.bIterRead = true;   // 20261015 ZJH 声明这次读了迭代参数区
    args.vecIter = oneIter();   // 20261015 ZJH 带一条 REAL#0 = 1.5
    LineResult res = rig.runWith(LineCommand::StartContinuous, LineSource::Plc, args);   // 20261015 ZJH PLC 带迭代参数启动连续运行
    // 20261015 ZJH 这段测：命令成功无警告码，起之前那一组设到了会话覆盖
    CHECK(res.bOk);
    CHECK(res.nError == linecode::kNoError);
    REQUIRE_FALSE(rig.vecIterCalls.isEmpty());
    CHECK(rig.vecIterCalls.last().size() == 1);   // 20261015 ZJH 起之前设上
    QString strErr;   // 20261015 ZJH 重装失败原因
    const qsizetype nCallsBefore = rig.vecIterCalls.size();   // 20261015 ZJH 重装前设过几次
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));   // 20261015 ZJH 运行中重装：装完自动恢复运行
    // 20261015 ZJH 这段测：自动恢复时又设了一次，而且还是 PLC 那一组
    REQUIRE(rig.vecIterCalls.size() == nCallsBefore + 1);
    CHECK(rig.vecIterCalls.last().size() == 1);   // 20261015 ZJH 自动恢复运行：沿用
    CHECK(rig.run(LineCommand::Stop).bOk);   // 20261015 ZJH 停线，准备换界面启动
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);   // 20261015 ZJH 界面启动：配方值
    CHECK(rig.vecIterCalls.last().isEmpty());
    CHECK(rig.run(LineCommand::Stop).bOk);   // 20261015 ZJH 再停，准备测核不过
    // 20261015 ZJH 核不过：照常起、带警告码、报警
    rig.bIterOk = false;   // 20261015 ZJH 让假的「设迭代参数」对非空组返回假
    res = rig.runWith(LineCommand::StartContinuous, LineSource::Plc, args);   // 20261015 ZJH PLC 再带同一组启动
    CHECK(res.bOk);
    CHECK(res.nError == linecode::kIterParamsRejected);
    CHECK(rig.rt.state() == LineState::Running);
    REQUIRE_FALSE(rig.lstWarn.isEmpty());
    CHECK(rig.lstWarn.last().contains(QStringLiteral("REAL#9")));
    // 20261015 ZJH 作废之后自动恢复运行不再带
    rig.bIterOk = true;   // 20261015 ZJH 恢复能核过：确认后面清空不是因为核不过
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, &strErr));   // 20261015 ZJH 运行中重装、自动恢复
    CHECK(rig.vecIterCalls.last().isEmpty());
    CHECK(rig.run(LineCommand::Stop).bOk);   // 20261015 ZJH 停线回就绪，准备测单次
    // 20261015 ZJH 单次运行：PLC 带的只对这一单（收尾清掉）
    res = rig.runWith(LineCommand::StartSingleJob, LineSource::Plc, args);   // 20261015 ZJH PLC 带迭代参数下单次运行
    CHECK(res.bOk);
    CHECK(rig.vecIterCalls.last().size() == 1);
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 甲交
    rig.feed(QStringLiteral("乙"), true);   // 20261015 ZJH 乙交：这一单做完
    REQUIRE(pumpUntil([&rig] { return rig.rt.state() == LineState::Ready; }, 3000));   // 20261015 ZJH 等收尾回就绪
    CHECK(rig.vecIterCalls.last().isEmpty());   // 20261015 ZJH 收尾时清回配方值
}
// 20261015 ZJH Q13d 评审 B-I4：带汇集器与单次步骤的命令 × 状态矩阵（就绪 / 运行中 / 单次运行）。单次运行中：准备 / 卸载配方、两种启动都是「状态不允许」，
// 停机 / 复位 / 中止先中止这一单再做；结果出队由控制块做（这里回本版不支持）。停止（8）在单次中要等这一单，另有用例
TEST_CASE("Q13d review runtime: command x state matrix with a result hub covers single execution") {
    const LineState arrStates[] = {LineState::Ready, LineState::Running, LineState::SingleExecution};   // 20261015 ZJH 要扫的三个状态
    // 20261015 ZJH 外层：逐个状态
    for (const LineState eState : arrStates) {
        // 20261015 ZJH 内层：命令码 0..11 全扫（None 到 DequeueResult）
        for (int nCode = 0; nCode <= 11; ++nCode) {
            const auto eCmd = static_cast<LineCommand>(nCode);   // 20261015 ZJH 码转命令枚举
            if (eState == LineState::SingleExecution && eCmd == LineCommand::Stop) continue;   // 20261015 ZJH 等这一单：见停止用例
            SingleRig rig;   // 20261015 ZJH 每格一套新的，互不影响
            bringTo(rig, eState == LineState::SingleExecution ? LineState::Ready : eState);   // 20261015 ZJH 单次运行没法直接走到：先到就绪
            if (eState == LineState::SingleExecution) REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 要单次运行态：就绪下起一单
            REQUIRE(rig.rt.state() == eState);   // 20261015 ZJH 确认已在要扫的状态
            INFO("state ", quartz::vision::lineStateName(eState).toStdString(), " command ", nCode);   // 20261015 ZJH 失败时打出是哪一格
            quint32 nWant = linecode::kNoError;   // 20261015 ZJH 期望的错误码
            // 20261015 ZJH 按命令定期望码
            switch (eCmd) {
                case LineCommand::None: nWant = linecode::kUnknownCommand; break;   // 20261015 ZJH 0 不是命令
                case LineCommand::SelectModeAutomatic:
                case LineCommand::AcknowledgeError: nWant = linecode::kNoError; break;   // 20261015 ZJH 选自动 / 确认错误：任何状态都成功
                case LineCommand::PrepareRecipe: nWant = linecode::kNotSupported; break;   // 20261015 ZJH 没接换型管理器（接了的见 RecipeRig 用例）
                case LineCommand::UnprepareRecipe: nWant = eState == LineState::Ready ? linecode::kNoError : linecode::kNotExecutable; break;   // 20261015 ZJH 卸载配方只在就绪下收
                case LineCommand::StartSingleJob:
                case LineCommand::StartContinuous: nWant = eState == LineState::Ready ? linecode::kNoError : linecode::kNotExecutable; break;   // 20261015 ZJH 两种启动只在就绪下收
                case LineCommand::Stop:
                case LineCommand::Abort: nWant = eState == LineState::Ready ? linecode::kNotExecutable : linecode::kNoError; break;   // 20261015 ZJH 停止 / 中止：就绪下没东西可停
                case LineCommand::Halt:
                case LineCommand::Reset: nWant = linecode::kNoError; break;   // 20261015 ZJH 停机 / 复位：任何状态都收
                case LineCommand::DequeueResult: nWant = linecode::kNotSupported; break;   // 20261015 ZJH 结果出队归控制块，运行时回不支持
            }
            const LineResult res = rig.run(eCmd);   // 20261015 ZJH 下这条命令
            // 20261015 ZJH 这段测：错误码与期望一致，成功与否只看是不是无错
            CHECK(res.nError == nWant);
            CHECK(res.bOk == (nWant == linecode::kNoError));
            // 20261015 ZJH 单次运行中被成功的停机 / 复位 / 中止打断时（选自动、确认错误不打断）：这一单要先中止、补一条「已中止」
            if (eState == LineState::SingleExecution && res.bOk && eCmd != LineCommand::SelectModeAutomatic && eCmd != LineCommand::AcknowledgeError) {
                CHECK(rig.rt.state() != LineState::SingleExecution);   // 20261015 ZJH 停机 / 复位 / 中止：这一单先中止
                CHECK_FALSE(rig.rt.singleRunning());
                REQUIRE_FALSE(rig.pInbox->vec.isEmpty());
                CHECK(rig.pInbox->vec.last().eState == LineResultState::Aborted);
                CHECK(rig.rt.lastSingleOutcome() == LineResultState::Aborted);   // 20261015 ZJH A-M8：界面据此不留判定块
            }
        }
    }
}

// 20261015 ZJH Q13d 评审 A-C1：运行中换型「没动过产线」就失败（预检不过）——线照跑，连续作业要还在（原来作业被结束了、之后的记录全不出结果）
TEST_CASE("Q13d review runtime: a recipe switch that fails before touching the line keeps the continuous job") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});   // 20261015 ZJH 两份配方 a / b 的换型夹具
    rig.rt.attachRecipeManager(rr.pMgr.get());   // 20261015 ZJH 运行时接上换型管理器
    rr.pMgr->rescan(rr.dir.path());   // 20261015 ZJH 扫一遍方案目录，编号就位
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);   // 20261015 ZJH 起连续运行
    REQUIRE(rig.rt.runningJobId() != 0);   // 20261015 ZJH 确认有作业
    // 20261015 ZJH 装预检：一律不过（模拟触发成环），换型在动产线之前就失败
    rr.pMgr->setPrecheck([](const quartz::vision::Solution&, QString* pErr) {
        if (pErr) *pErr = QStringLiteral("trigger loop");   // 20261015 ZJH 失败原因
        return false;   // 20261015 ZJH 假 = 预检不过
    });
    QString strErr;   // 20261015 ZJH 换型失败原因
    // 20261015 ZJH 这段测：换型失败后线还在跑、作业还在、运行时与汇集器作业号一致、之后的记录照出结果
    CHECK_FALSE(rr.pMgr->switchTo(2, &strErr));   // 20261015 ZJH 界面换型：预检不过，没停线
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.rt.runningJobId() != 0);             // 20261015 ZJH 作业补开了
    CHECK(rig.hub.runningJobId() == rig.rt.runningJobId());
    const qsizetype n0 = rig.pInbox->vec.size();   // 20261015 ZJH 喂记录前收件箱里有几条
    rig.feed(QStringLiteral("甲"), true);            // 20261015 ZJH 之后的记录照常出结果
    CHECK(rig.pInbox->vec.size() == n0 + 1);
}

// 20261015 ZJH Q13d 评审 A-M3：单次运行中被换型（入口都拦了，兜底路）——这一单中止、装配器停、状态回就绪；换型没动产线就失败也不会停在 72
TEST_CASE("Q13d review runtime: a recipe switch during a single job aborts it and stops the assembler") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});   // 20261015 ZJH 两份配方 a / b 的换型夹具
    rig.rt.attachRecipeManager(rr.pMgr.get());   // 20261015 ZJH 运行时接上换型管理器
    rr.pMgr->rescan(rr.dir.path());   // 20261015 ZJH 扫一遍方案目录，编号就位
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起一单
    // 20261015 ZJH 装预检：一律不过，换型在动产线之前就失败
    rr.pMgr->setPrecheck([](const quartz::vision::Solution&, QString* pErr) {
        if (pErr) *pErr = QStringLiteral("trigger loop");   // 20261015 ZJH 失败原因
        return false;   // 20261015 ZJH 假 = 预检不过
    });
    QString strErr;   // 20261015 ZJH 换型失败原因
    CHECK_FALSE(rr.pMgr->switchTo(2, &strErr));   // 20261015 ZJH 直接调管理器换型（绕过入口拦截，走兜底路）
    // 20261015 ZJH 这段测：换型失败也不停在 72——这一单中止、装配器停、回就绪、出一条「已中止」
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK_FALSE(rig.rt.singleRunning());
    CHECK(rig.nSingleStop == 1);           // 20261015 ZJH 装配器停了
    CHECK_FALSE(rig.line.bStarted);
    REQUIRE(rig.pInbox->vec.size() == 1);
    CHECK(rig.pInbox->vec[0].eState == LineResultState::Aborted);
}

// 20261015 ZJH Q13d 评审 A-M1：这一单刚好并好（完成回调还排着）时下中止——按实际出的那条收尾：只有一条结果、审计写「已完成」
TEST_CASE("Q13d review runtime: Abort racing a just-merged single job records what was actually delivered") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261015 ZJH 起一单
    rig.feed(QStringLiteral("甲"), true);   // 20261015 ZJH 甲交
    rig.feed(QStringLiteral("乙"), true);   // 20261015 ZJH 齐了：汇集器出「已完成」、完成回调排进事件队列（还没处理）
    CHECK(rig.run(LineCommand::Abort).bOk);   // 20261015 ZJH submit 同步执行：抢在排着的完成回调前面
    // 20261015 ZJH 这段测：按实际出的那条收尾——回就绪、只有一条「已完成」、审计写已完成、最近收尾记已完成
    CHECK(rig.rt.state() == LineState::Ready);
    REQUIRE(rig.pInbox->vec.size() == 1);     // 20261015 ZJH 没有再补一条「已中止」
    CHECK(rig.pInbox->vec[0].eState == LineResultState::Completed);
    bool bAudited = false;   // 20261015 ZJH 「单次运行完成」那条审计写的是已完成
    // 20261015 ZJH 翻全部审计，找「单次运行完成」那条（有多条以最后一条为准）
    for (const auto& r : rig.vecAudit) {
        if (r.strWhat == QStringLiteral("单次运行完成")) bAudited = r.strTo.contains(QStringLiteral("已完成"));   // 20261015 ZJH 命中就看它写的是不是已完成
    }
    CHECK(bAudited);
    CHECK(rig.rt.lastSingleOutcome() == LineResultState::Completed);
    pumpUntil([] { return false; }, 50);   // 20261015 ZJH 排着的完成回调到了：按作业号认出收过尾、不管
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.pInbox->vec.size() == 1);
}

// 20261015 ZJH Q13d 评审 B-I4（计划 T3）：单次运行的迭代参数核不过——照常进 72、命令成功带警告 0x4210、报警；超时收尾的那一单记「失败」
TEST_CASE("Q13d review runtime: a single job with rejected iteration parameters warns 0x4210 and a timed-out one ends as failed") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套（超时 1 s）
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    rig.bIterOk = false;   // 20261015 ZJH 让迭代参数核不过
    LineArgs args;   // 20261015 ZJH PLC 启动命令带的参数
    args.bIterRead = true;   // 20261015 ZJH 声明读了迭代参数区
    args.vecIter = oneIter();   // 20261015 ZJH 带一条 REAL#0 = 1.5
    const LineResult res = rig.runWith(LineCommand::StartSingleJob, LineSource::Plc, args);   // 20261015 ZJH PLC 带参数下单次运行
    // 20261015 ZJH 这段测：命令照常成功但带警告码、照常进 72、报一条带位号的警告
    CHECK(res.bOk);
    CHECK(res.nError == linecode::kIterParamsRejected);
    CHECK(rig.rt.state() == LineState::SingleExecution);
    REQUIRE_FALSE(rig.lstWarn.isEmpty());
    CHECK(rig.lstWarn.last().contains(QStringLiteral("REAL#9")));
    REQUIRE(pumpUntil([&rig] { return rig.rt.state() == LineState::Ready; }, 3000));   // 20261015 ZJH 没人交记录：1 s 超时
    CHECK(rig.rt.lastSingleOutcome() == LineResultState::Failed);   // 20261015 ZJH 自己收的尾（界面留判定块）
}

// 20261015 ZJH Q13d 评审 B-Q1：「装完停着」的重装结束了这一段运行——迭代参数作废，之后「装完就起」的重装不能把它带回来
TEST_CASE("Q13d review runtime: a rebuild that leaves the line stopped drops the iteration parameters") {
    SingleRig rig;   // 20261015 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);   // 20261015 ZJH 走到就绪
    LineArgs args;   // 20261015 ZJH PLC 启动命令带的参数
    args.bIterRead = true;   // 20261015 ZJH 声明读了迭代参数区
    args.vecIter = oneIter();   // 20261015 ZJH 带一条 REAL#0 = 1.5
    REQUIRE(rig.runWith(LineCommand::StartContinuous, LineSource::Plc, args).bOk);   // 20261015 ZJH PLC 带参数启动连续运行
    QString strErr;   // 20261015 ZJH 重装失败原因
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::Stay, true, &strErr));   // 20261015 ZJH 「装完停着」的重装：结束这一段运行
    REQUIRE(rig.rt.state() == LineState::Ready);   // 20261015 ZJH 确认停在就绪
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::Run, true, &strErr));   // 20261015 ZJH 「装完就起」的重装
    REQUIRE(rig.rt.state() == LineState::Running);   // 20261015 ZJH 确认起来了
    // 20261015 ZJH 这段测：这次起线设的是空组（配方值），不是上一段 PLC 带的
    REQUIRE_FALSE(rig.vecIterCalls.isEmpty());
    CHECK(rig.vecIterCalls.last().isEmpty());   // 20261015 ZJH 配方值（原来会把上一段运行的临时值带回来）
}
// 20261015 ZJH Q13d 变异 R01 / R02 / R14：界面启动带来的迭代参数区不用；中止之后立刻再起一单，上一单晚到的完成回调认作业号不管；
// 超时撞上「刚好并好」时不报超时、按实际那一条收尾
TEST_CASE("Q13d review runtime: UI starts ignore iteration words, late completions are matched by job id, and a timeout racing completion is not reported") {
    SingleRig rig;
    bringTo(rig, LineState::Ready);
    LineArgs args;   // 20261015 ZJH 带迭代参数（来源是界面）
    args.bIterRead = true;
    args.vecIter = oneIter();
    REQUIRE(rig.runWith(LineCommand::StartContinuous, LineSource::Ui, args).bOk);
    REQUIRE_FALSE(rig.vecIterCalls.isEmpty());
    CHECK(rig.vecIterCalls.last().isEmpty());   // 20261015 ZJH R01：界面来的不用（配方值）
    REQUIRE(rig.run(LineCommand::Stop).bOk);
    // 20261015 ZJH R02：起一单 → 中止（补的那条的完成回调排进事件队列）→ 不处理事件、立刻再起一单
    const auto submitNow = [&rig](LineCommand eCmd) {   // 20261015 ZJH 直接提交、不泵事件
        LineResult res;
        rig.rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, LineArgs{}, [&res](const LineResult& r) { res = r; });
        return res;
    };
    REQUIRE(submitNow(LineCommand::StartSingleJob).bOk);
    REQUIRE(submitNow(LineCommand::Abort).bOk);
    REQUIRE(submitNow(LineCommand::StartSingleJob).bOk);
    const quint32 nJob2 = rig.rt.runningJobId();
    pumpUntil([] { return false; }, 80);   // 20261015 ZJH 上一单的完成回调到了
    CHECK(rig.rt.state() == LineState::SingleExecution);   // 20261015 ZJH 不把第二单当成做完了
    CHECK(rig.rt.runningJobId() == nJob2);
    // 20261015 ZJH R14：第二单两工位都交了（并好、完成回调还排着）——此刻超时
    rig.feed(QStringLiteral("甲"), true);
    rig.feed(QStringLiteral("乙"), true);
    const qsizetype nWarn0 = rig.lstWarn.size();
    rig.rt.fireSingleTimeoutForTest();
    CHECK(rig.lstWarn.size() == nWarn0);   // 20261015 ZJH 不报超时
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.rt.lastSingleOutcome() == LineResultState::Completed);
    CHECK(rig.pInbox->vec.last().eState == LineResultState::Completed);
}

// ---------------------------------------------------------------------------
// 20261018 ZJH Q13e-T1：受控按来源合并（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R4）
// ---------------------------------------------------------------------------

TEST_CASE("Q13e-T1 runtime: remote control is merged per source; withdrawing one source keeps the takeover, withdrawing the last ends it") {
    Rig rig;
    bringTo(rig, LineState::Ready);
    QString strWhy;   // 20261018 ZJH 拒的原因
    int nChanged = 0;   // 20261018 ZJH stateChanged 发了几次（控制方变了才发）
    QObject::connect(&rig.rt, &LineRuntime::stateChanged, &rig.rt, [&nChanged] { ++nChanged; });
    // 20261018 ZJH 一份都没有：不受控、说法为空
    CHECK_FALSE(rig.rt.remoteControlled());
    CHECK(rig.rt.remoteSourcesText().isEmpty());
    // 20261018 ZJH 只有 IO：受控、说法「IO」；界面拒的原因写 IO、不写 PLC
    rig.rt.setRemoteControlled(LineSource::Io, true);
    CHECK(nChanged == 1);
    CHECK(rig.rt.remoteControlled());
    CHECK(rig.rt.remoteControlledBy(LineSource::Io));
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Plc));
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("IO"));
    CHECK_FALSE(rig.rt.uiMayControl(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("产线由 IO 控制")));
    CHECK_FALSE(strWhy.contains(QStringLiteral("PLC")));
    // 20261018 ZJH 界面来的重装同样拦（记成欠装），原因写 IO
    QString strErr;
    CHECK_FALSE(rig.rt.reassemble(LineCaller{LineSource::Ui, QStringLiteral("tester")}, ReassemblePolicy::Stay, true, &strErr));
    CHECK(strErr.contains(QStringLiteral("产线由 IO 控制")));
    // 20261018 ZJH 同一份再报一次：没变、不发
    rig.rt.setRemoteControlled(LineSource::Io, true);
    CHECK(nChanged == 1);
    // 20261018 ZJH 再加 PLC：两份都在
    rig.rt.setRemoteControlled(LineSource::Plc, true);
    CHECK(nChanged == 2);
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("PLC + IO"));
    // 20261018 ZJH 接管：审计「从」写此刻的控制方
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    CHECK(rig.vecAudit.last().strWhat == QStringLiteral("接管产线"));
    CHECK(rig.vecAudit.last().strFrom == QStringLiteral("PLC + IO"));
    // 20261018 ZJH IO 来的命令被拒，原因写「IO 命令不执行」
    const LineResult resIo = rig.run(LineCommand::StartContinuous, LineSource::Io, QString());
    CHECK(resIo.nError == linecode::kFrontendAccess);
    CHECK(resIo.strWhy.contains(QStringLiteral("IO 命令不执行")));
    // 20261018 ZJH 撤 PLC 那一份：IO 还在 → 仍受控、接管照旧（原来控制块一停就把接管也结束了）
    rig.rt.setRemoteControlled(LineSource::Plc, false);
    CHECK(rig.rt.remoteControlled());
    CHECK(rig.rt.takenOver());
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("IO"));
    // 20261018 ZJH 交还：审计「到」写此刻的控制方
    rig.rt.release(ReleaseReason::Manual);
    CHECK(rig.vecAudit.last().strWhat == QStringLiteral("交还控制"));
    CHECK(rig.vecAudit.last().strTo.startsWith(QStringLiteral("IO（")));
    // 20261018 ZJH 再接管、撤最后一份：接管随之结束、界面能管
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    rig.rt.setRemoteControlled(LineSource::Io, false);
    CHECK_FALSE(rig.rt.remoteControlled());
    CHECK_FALSE(rig.rt.takenOver());
    CHECK(rig.rt.uiMayControl(&strWhy));
    // 20261018 ZJH 别的来源不是控制方：报了也不算、不发（Q13f 起主机 Link 是控制方，见 Q13f-T2 的用例）
    const int nBefore = nChanged;   // 20261018 ZJH 此刻发过几次
    rig.rt.setRemoteControlled(LineSource::Ui, true);
    rig.rt.setRemoteControlled(LineSource::Boot, true);
    CHECK_FALSE(rig.rt.remoteControlled());
    CHECK(nChanged == nBefore);
}

// 20261029 ZJH 审核 A2-10（ADR 0027 成对审计）：接管期间最后一份受控来源被撤，接管随之结束——要记一条「交还控制」，原因写明「受控来源全撤」；
// 撤的不是最后一份不记；没接管时撤最后一份也不记（没有可交还的接管）
TEST_CASE("Audit A2-10 runtime: withdrawing the last controlled source while taken over audits the hand-back with its reason") {
    Rig rig;   // 20261029 ZJH 假产线 + 运行时 + 审计记录
    bringTo(rig, LineState::Ready);   // 20261029 ZJH 走到就绪
    QString strWhy;   // 20261029 ZJH 接管被拒的原因（这里不该被拒）
    rig.rt.setRemoteControlled(LineSource::Plc, true);   // 20261029 ZJH 产线控制块那一份
    rig.rt.setRemoteControlled(LineSource::Io, true);    // 20261029 ZJH IO 控制线那一份
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));   // 20261029 ZJH 界面接管（记一条「接管产线」）
    REQUIRE(rig.auditCount(QStringLiteral("接管产线")) == 1);   // 20261029 ZJH 前提：接管那一条已记
    // 20261029 ZJH 这段测：先撤 PLC 那一份——IO 还在，接管照旧、不记交还
    rig.rt.setRemoteControlled(LineSource::Plc, false);   // 20261029 ZJH 撤 PLC 那一份
    CHECK(rig.rt.takenOver());                                  // 20261029 ZJH IO 还在：接管照旧
    CHECK(rig.auditCount(QStringLiteral("交还控制")) == 0);   // 20261029 ZJH 没交还就不记
    // 20261029 ZJH 这段测：再撤 IO 那一份（最后一份）——接管结束，并成对记一条「交还控制」：记在接管人头上、从接管人、到原控制方（写明原因）
    rig.rt.setRemoteControlled(LineSource::Io, false);   // 20261029 ZJH 撤最后一份
    CHECK_FALSE(rig.rt.takenOver());                              // 20261029 ZJH 接管随之结束
    REQUIRE(rig.auditCount(QStringLiteral("交还控制")) == 1);   // 20261029 ZJH 成对记了一条（原来 0 条）
    CHECK(rig.vecAudit.last().strWhat == QStringLiteral("交还控制"));            // 20261029 ZJH 最近一条就是它
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("eng"));                 // 20261029 ZJH 记在接管人头上
    CHECK(rig.vecAudit.last().strFrom == QStringLiteral("eng"));                 // 20261029 ZJH 从接管人
    CHECK(rig.vecAudit.last().strTo == QStringLiteral("IO（受控来源全撤）"));   // 20261029 ZJH 到原控制方、写明原因
    // 20261029 ZJH 这段测：没接管时撤最后一份——没有可交还的接管，不记
    rig.rt.setRemoteControlled(LineSource::Plc, true);    // 20261029 ZJH 再受控
    rig.rt.setRemoteControlled(LineSource::Plc, false);   // 20261029 ZJH 不接管直接撤
    CHECK(rig.auditCount(QStringLiteral("交还控制")) == 1);   // 20261029 ZJH 仍只有那一条
}

TEST_CASE("Q13e-T1 runtime: the bool overload is the PLC share; booting while only the IO line controls does not auto-start") {
    Rig rig;
    // 20261018 ZJH 老接口 = PLC 那一份
    rig.rt.setRemoteControlled(true);
    CHECK(rig.rt.remoteControlledBy(LineSource::Plc));
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Io));
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("PLC"));
    rig.rt.setRemoteControlled(false);
    CHECK_FALSE(rig.rt.remoteControlled());
    // 20261018 ZJH 只有 IO 线受控：开机停在就绪（等 IO 的启动输入 / 单次运行）
    rig.rt.setRemoteControlled(LineSource::Io, true);
    REQUIRE(rig.rt.boot(true, nullptr));
    CHECK(rig.rt.state() == LineState::Ready);
}

// 20261018 ZJH Q13e 评审 B-I5：IO 来源的准备配方——撞号临时号的拒绝与换型失败的告警写「IO」不写「PLC」
TEST_CASE("Q13e review runtime: an IO prepare names IO in the conflicted-number refusal and in the failed-switch warning") {
    Rig rig;
    RecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rr.lstFailLoad << QStringLiteral("b");
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    bringTo(rig, LineState::Ready);
    QStringList lstWarn;   // 20261018 ZJH warningRaised
    QObject::connect(&rig.rt, &LineRuntime::warningRaised, &rig.rt, [&lstWarn](const QString& s) { lstWarn << s; });
    const LineResult resLoad = prepareNo(rig, 2, LineSource::Io);   // 20261018 ZJH b 读不进
    CHECK(resLoad.nError == linecode::kRecipeLoadFailed);
    REQUIRE(lstWarn.size() == 1);
    CHECK(lstWarn.first().startsWith(QStringLiteral("IO 准备 2 号配方没成")));
    writeRecipeFile(rr, QStringLiteral("x.json"), 7);
    writeRecipeFile(rr, QStringLiteral("y.json"), 7);
    rr.pMgr->rescan(rr.dir.path());
    int nTemp = 0;   // 20261018 ZJH 撞号那份的临时号
    for (const auto& info : rr.pMgr->recipes()) {
        if (info.bNoConflict) nTemp = info.nRecipeNo;
    }
    REQUIRE(nTemp > 0);
    const LineResult resTemp = prepareNo(rig, nTemp, LineSource::Io);
    CHECK(resTemp.nError == linecode::kRecipeUnknown);
    CHECK(resTemp.strWhy.contains(QStringLiteral("IO 不能按它换")));
    CHECK_FALSE(resTemp.strWhy.contains(QStringLiteral("PLC")));
}

// =====================================================================================
// 20261018 ZJH Q13f-T2 主从统一启停（设计 docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md R4、R6）
// =====================================================================================
TEST_CASE("Q13f-T2 runtime: the master (Link) is a controlled source: text, UI refused until takeover, master commands refused while taken over, the last share ends the takeover") {
    Rig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    rig.rt.setRemoteControlled(LineSource::Link, true);   // 20261018 ZJH 本机是从机
    CHECK(rig.rt.remoteControlled());
    CHECK(rig.rt.remoteControlledBy(LineSource::Link));
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("主机"));
    QString strWhy;
    CHECK_FALSE(rig.rt.uiMayControl(&strWhy));            // 20261018 ZJH 本机界面要先接管
    CHECK(strWhy.contains(QStringLiteral("主机")));
    CHECK(rig.run(LineCommand::StartContinuous).nError == linecode::kRemoteControlled);
    rig.rt.setRemoteControlled(LineSource::Plc, true);
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("PLC + 主机"));
    rig.rt.setRemoteControlled(LineSource::Plc, false);
    // 20261018 ZJH 主机的启动照做，审计记在「主机」头上
    CHECK(rig.run(LineCommand::StartContinuous, LineSource::Link, QString()).bOk);
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("主机"));
    // 20261018 ZJH 本机接管：主机的停止被拒、说清是谁的命令
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    const LineResult res = rig.run(LineCommand::Stop, LineSource::Link, QString());
    CHECK_FALSE(res.bOk);
    CHECK(res.nError == linecode::kFrontendAccess);
    CHECK(res.strWhy.contains(QStringLiteral("主机")));
    CHECK(rig.rt.state() == LineState::Running);
    // 20261018 ZJH 推送重装不经写入权限：接管着照样装（现状，设计 R4 写明）
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Link, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    // 20261018 ZJH 交还后主机的停止照做
    rig.rt.release(ReleaseReason::Manual);
    CHECK(rig.run(LineCommand::Stop, LineSource::Link, QString()).bOk);
    CHECK(rig.rt.state() == LineState::Ready);
    // 20261018 ZJH 撤了主机那一份（不再是从机）：接管随之结束、界面能管
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    rig.rt.setRemoteControlled(LineSource::Link, false);
    CHECK_FALSE(rig.rt.remoteControlled());
    CHECK_FALSE(rig.rt.takenOver());
    CHECK(rig.rt.uiMayControl(&strWhy));
}

TEST_CASE("Q13f-T2 runtime: the leave-running hook runs before stop, abort, halt and reset only while running continuously; reassembly does not run it") {
    Rig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    // 20261018 ZJH 不在运行：停机不调
    CHECK(rig.run(LineCommand::Halt).bOk);
    CHECK(rig.line.nLeave == 0);
    CHECK(rig.run(LineCommand::Reset).bOk);   // 20261018 ZJH 停机态复位：不在运行，不调
    CHECK(rig.line.nLeave == 0);
    // 20261018 ZJH 在运行：停止、中止、停机、复位各调一次，且在停线之前（停的那一刻钩子已经调过）
    int nStopAtLeave = -1;   // 20261018 ZJH 钩子被调时停线调过几次
    LineSteps s = rig.line.steps();
    s.fnLeaveRunning = [&rig, &nStopAtLeave] {
        ++rig.line.nLeave;
        nStopAtLeave = rig.line.nStop + rig.line.nRelease + rig.line.nStopRebuild;
    };
    rig.rt.setSteps(s);
    const auto stopsNow = [&rig] { return rig.line.nStop + rig.line.nRelease + rig.line.nStopRebuild; };
    for (const LineCommand eCmd : {LineCommand::Stop, LineCommand::Abort, LineCommand::Halt, LineCommand::Reset}) {
        CAPTURE(static_cast<int>(eCmd));
        if (rig.rt.state() == LineState::Halted) REQUIRE(rig.run(LineCommand::Reset).bOk);   // 20261018 ZJH 停机之后先复位回就绪
        REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
        REQUIRE(rig.rt.state() == LineState::Running);
        const int nLeaveBefore = rig.line.nLeave;
        const int nStopsBefore = stopsNow();
        CHECK(rig.run(eCmd).bOk);
        CHECK(rig.line.nLeave == nLeaveBefore + 1);
        CHECK(nStopAtLeave == nStopsBefore);   // 20261018 ZJH 钩子在停线之前
    }
    // 20261018 ZJH 重装（保持运行态）不调：主机马上又起，从机不必跟着停
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    const int nLeaveBefore = rig.line.nLeave;
    CHECK(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.line.nLeave == nLeaveBefore);
}

// 20261019 ZJH Q13f 评审 A-M7 / B 变异 #44：优雅停止有动作在跑——先让装配工位不接新命令、再带从机停，钩子在等之前调一次；换型不调
TEST_CASE("Q13f review runtime: a graceful stop with an action running quiesces first, runs the leave-running hook once before waiting; a recipe switch does not run it") {
    Rig rig;
    QStringList lstOrder;   // 20261019 ZJH 调用次序
    LineSteps s = rig.line.steps();
    s.fnQuiesce = [&rig, &lstOrder] {
        ++rig.line.nQuiesce;
        lstOrder << QStringLiteral("quiesce");
    };
    s.fnLeaveRunning = [&rig, &lstOrder] {
        ++rig.line.nLeave;
        lstOrder << QStringLiteral("leave");
    };
    rig.rt.setSteps(s);
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("A"));
    quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
    mgr.setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {   // 20261019 ZJH 假装载器：按文件名造一份空方案
        *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
        return true;
    });
    rig.rt.attachRecipeManager(&mgr);
    bringTo(rig, LineState::Running);
    rig.line.strBusyAction = QStringLiteral("装配甲");   // 20261019 ZJH 有动作在跑
    bool bDone = false;   // 20261019 ZJH 停止回了没有
    rig.rt.submit(LineCommand::Stop, LineCaller{LineSource::Ui, QStringLiteral("tester")}, LineArgs{}, [&bDone](const LineResult&) { bDone = true; });
    CHECK(lstOrder == QStringList{QStringLiteral("quiesce"), QStringLiteral("leave")});   // 20261019 ZJH 先关装配工位、再带从机停
    CHECK_FALSE(bDone);                    // 20261019 ZJH 还在等动作
    rig.line.strBusyAction.clear();        // 20261019 ZJH 动作做完
    REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
    CHECK(rig.line.nLeave == 1);           // 20261019 ZJH 收尾不再调
    CHECK(rig.rt.state() == LineState::Ready);
    // 20261019 ZJH 换型（在跑时换：停 → 装 → 起）不带从机停（R6：主机马上又起）
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    QString strErr;
    REQUIRE(mgr.openPath(QStringLiteral("B.json"), &strErr));
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.line.nLeave == 1);           // 20261019 ZJH 换型没调
}

// 20261019 ZJH Q13f 评审 B 变异 #43：单次运行中停机 / 复位 / 中止不带从机停——单次运行不起主从链路（Q13d），从机本来就没被带起来
TEST_CASE("Q13f review runtime: halt, reset and abort during a single job do not run the leave-running hook") {
    SingleRig rig;
    bringTo(rig, LineState::Ready);
    for (const LineCommand eCmd : {LineCommand::Halt, LineCommand::Reset, LineCommand::Abort}) {
        CAPTURE(static_cast<int>(eCmd));
        if (rig.rt.state() == LineState::Halted) REQUIRE(rig.run(LineCommand::Reset).bOk);   // 20261019 ZJH 停机之后先复位回就绪
        REQUIRE(rig.run(LineCommand::StartSingleJob).bOk);   // 20261019 ZJH 起一单
        REQUIRE(rig.rt.state() == LineState::SingleExecution);
        CHECK(rig.run(eCmd).bOk);
        CHECK(rig.line.nLeave == 0);   // 20261019 ZJH 不调
    }
}

// =====================================================================================
// 20261020 ZJH Q15a-T1 通讯插件来源（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R5–R7）
// =====================================================================================
TEST_CASE("Q15a-T1 runtime: a communication plugin (Plugin) is a controlled source: text, UI refused until takeover, plugin commands refused while taken over") {
    Rig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    rig.rt.setRemoteControlled(LineSource::Plugin, true);   // 20261020 ZJH 运行着一个 control 插件实例
    CHECK(rig.rt.remoteControlled());
    CHECK(rig.rt.remoteControlledBy(LineSource::Plugin));
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Link));   // 20261020 ZJH 自己一位，不占主机那一位
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("通讯插件"));
    QString strWhy;
    CHECK_FALSE(rig.rt.uiMayControl(&strWhy));            // 20261020 ZJH 界面要先接管
    CHECK(strWhy.contains(QStringLiteral("通讯插件")));
    CHECK(rig.run(LineCommand::StartContinuous).nError == linecode::kRemoteControlled);
    rig.rt.setRemoteControlled(LineSource::Link, true);
    CHECK(rig.rt.remoteSourcesText() == QStringLiteral("主机 + 通讯插件"));
    rig.rt.setRemoteControlled(LineSource::Link, false);
    // 20261020 ZJH 插件的启动照做，审计记在宿主点的名头上（「插件:<实例名>」）；没点名时记「通讯插件」
    CHECK(rig.run(LineCommand::StartContinuous, LineSource::Plugin, QStringLiteral("插件:产线 MQTT")).bOk);
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.vecAudit.last().strUser == QStringLiteral("插件:产线 MQTT"));
    CHECK(lineActorOf(LineCaller{LineSource::Plugin, QString()}) == QStringLiteral("通讯插件"));
    // 20261020 ZJH 界面接管：插件的停止被拒（写入权限，照 MERLIC），说清是谁的命令
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    const LineResult res = rig.run(LineCommand::Stop, LineSource::Plugin, QStringLiteral("插件:产线 MQTT"));
    CHECK_FALSE(res.bOk);
    CHECK(res.nError == linecode::kFrontendAccess);
    CHECK(res.strWhy.contains(QStringLiteral("通讯插件")));
    CHECK(rig.rt.state() == LineState::Running);
    // 20261020 ZJH 交还后插件的停止照做
    rig.rt.release(ReleaseReason::Manual);
    CHECK(rig.run(LineCommand::Stop, LineSource::Plugin, QStringLiteral("插件:产线 MQTT")).bOk);
    CHECK(rig.rt.state() == LineState::Ready);
    // 20261020 ZJH 插件那一份撤了（实例停了）：接管随之结束、界面能管
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strWhy));
    rig.rt.setRemoteControlled(LineSource::Plugin, false);
    CHECK_FALSE(rig.rt.remoteControlled());
    CHECK_FALSE(rig.rt.takenOver());
    CHECK(rig.rt.uiMayControl(&strWhy));
}

TEST_CASE("Q15a-T1 runtime: measurement and part ids of a start or single-job command go with that job's results only") {
    SingleRig rig;   // 20261020 ZJH 带汇集器的一套
    bringTo(rig, LineState::Ready);
    LineArgs args;   // 20261020 ZJH 插件动作带的号
    args.strMeasId = QStringLiteral("M-17");
    args.strPartId = QStringLiteral("P-3");
    // 20261020 ZJH 单次运行带号：这一单的结果带号
    REQUIRE(rig.runWith(LineCommand::StartSingleJob, LineSource::Plugin, args).bOk);
    rig.feed(QStringLiteral("甲"), true);
    rig.feed(QStringLiteral("乙"), true);
    REQUIRE(pumpUntil([&rig] { return rig.rt.state() == LineState::Ready; }, 3000));
    REQUIRE(rig.pInbox->vec.size() == 1);
    CHECK(rig.pInbox->vec[0].strMeasId == QStringLiteral("M-17"));
    CHECK(rig.pInbox->vec[0].strPartId == QStringLiteral("P-3"));
    CHECK(rig.pInbox->vec[0].nJobStartMs > 0);
    // 20261020 ZJH 下一单不带：干净
    REQUIRE(rig.runWith(LineCommand::StartSingleJob, LineSource::Ui, LineArgs{}).bOk);
    rig.feed(QStringLiteral("甲"), true);
    rig.feed(QStringLiteral("乙"), true);
    REQUIRE(pumpUntil([&rig] { return rig.rt.state() == LineState::Ready; }, 3000));
    REQUIRE(rig.pInbox->vec.size() == 2);
    CHECK(rig.pInbox->vec[1].strMeasId.isEmpty());
    CHECK(rig.pInbox->vec[1].strPartId.isEmpty());
    // 20261020 ZJH 连续启动带号：这一段的每条结果带号
    args.strMeasId = QStringLiteral("LOT-2");
    args.strPartId.clear();
    REQUIRE(rig.runWith(LineCommand::StartContinuous, LineSource::Plugin, args).bOk);
    REQUIRE(rig.rt.state() == LineState::Running);
    rig.feed(QStringLiteral("甲"), true);
    rig.feed(QStringLiteral("乙"), true);
    REQUIRE(rig.pInbox->vec.size() == 4);
    CHECK(rig.pInbox->vec[2].strMeasId == QStringLiteral("LOT-2"));
    CHECK(rig.pInbox->vec[3].strMeasId == QStringLiteral("LOT-2"));
    CHECK(rig.pInbox->vec[3].strPartId.isEmpty());
    // 20261020 ZJH 运行中重装（保持原运行态）：停 → 装 → 自动再起，开的是新作业、不是那条启动命令起的——不带它的号
    REQUIRE(rig.rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, ReassemblePolicy::KeepState, true, nullptr));
    REQUIRE(rig.rt.state() == LineState::Running);
    rig.feed(QStringLiteral("甲"), true);
    REQUIRE(rig.pInbox->vec.size() == 5);
    CHECK(rig.pInbox->vec[4].nJobId != rig.pInbox->vec[3].nJobId);   // 20261020 ZJH 确实是新作业
    CHECK(rig.pInbox->vec[4].strMeasId.isEmpty());
    rig.pInbox->vec.removeLast();   // 20261020 ZJH 后面按原来的条数核
    // 20261020 ZJH 停了再起（界面、不带号）：上一段的号不残留
    REQUIRE(rig.run(LineCommand::Stop).bOk);
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    rig.feed(QStringLiteral("甲"), true);
    REQUIRE(rig.pInbox->vec.size() == 5);
    CHECK(rig.pInbox->vec[4].strMeasId.isEmpty());
}

TEST_CASE("A4 runtime start gate: a shut gate refuses continuous and single starts with its reason; boot auto-run, reassemble-run and a recipe switch stay ready with a warning; an open gate changes nothing") {
    // 20261027 ZJH A4（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md 裁定 A4-4）：本机训练中一切启动都拒
    const QString strWhy = QStringLiteral("本机正在训练 工位1/异常，训完之前不能启动生产（急着开线就放弃这单、改送训练机）");
    bool bShut = true;   // 20261027 ZJH 闸关着
    {
        Rig rig;
        QStringList lstWarn;
        QObject::connect(&rig.rt, &LineRuntime::warningRaised, &rig.rt, [&lstWarn](const QString& s) { lstWarn << s; });
        rig.rt.setStartGate([&bShut, strWhy](QString* pWhy) {
            if (bShut && pWhy) *pWhy = strWhy;
            return !bShut;
        });
        // 20261027 ZJH 开机自动运行：停在就绪、报警告（不算开机失败、不进出错）
        REQUIRE(rig.rt.boot(true, nullptr));
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.line.nStart == 0);
        REQUIRE(lstWarn.size() == 1);
        CHECK(lstWarn.last().contains(strWhy));
        CHECK(rig.lstErrors.isEmpty());
        // 20261027 ZJH 六路启动同一句：界面、PLC 各试一次（同一个 stateAllows）
        for (const LineSource eSrc : {LineSource::Ui, LineSource::Plc}) {
            const LineResult res = rig.run(LineCommand::StartContinuous, eSrc);
            CHECK_FALSE(res.bOk);
            CHECK(res.nError == linecode::kNotExecutable);
            CHECK(res.strWhy == strWhy);
        }
        CHECK(rig.line.nStart == 0);
        CHECK(rig.line.nBefore == 0);   // 20261027 ZJH 启动前钩子都不跑（状态先拒）
        // 20261027 ZJH 重装「装完就起」：装好、停在就绪、报警告
        const LineCaller caller{LineSource::Reassemble, QString()};
        CHECK(rig.rt.reassemble(caller, ReassemblePolicy::Run, true, nullptr));
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.line.nStart == 0);
        CHECK(lstWarn.size() == 2);
        // 20261027 ZJH 闸开了：照常起
        bShut = false;
        CHECK(rig.run(LineCommand::StartContinuous).bOk);
        CHECK(rig.rt.state() == LineState::Running);
        CHECK(rig.line.nStart == 1);
        // 20261027 ZJH 在跑时闸再关：重装「保持」不起（停在就绪），不进出错
        bShut = true;
        CHECK(rig.rt.reassemble(caller, ReassemblePolicy::KeepState, true, nullptr));
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.line.nStart == 1);
        CHECK(rig.lstErrors.isEmpty());
    }
    {
        // 20261027 ZJH 换型：换型前在跑、闸关着——换完停在就绪、报警告（不当成「没能恢复运行」进出错）
        Rig rig;
        quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("A"));
        quartz::vision::RecipeManager mgr(sol, QStringLiteral("A.json"));
        mgr.setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
            return true;
        });
        rig.rt.attachRecipeManager(&mgr);
        bShut = false;
        rig.rt.setStartGate([&bShut, strWhy](QString* pWhy) {
            if (bShut && pWhy) *pWhy = strWhy;
            return !bShut;
        });
        bringTo(rig, LineState::Running);
        QStringList lstWarn;
        QObject::connect(&rig.rt, &LineRuntime::warningRaised, &rig.rt, [&lstWarn](const QString& s) { lstWarn << s; });
        bShut = true;
        QString strErr;
        REQUIRE(mgr.openPath(QStringLiteral("B.json"), &strErr));
        CHECK(rig.rt.state() == LineState::Ready);
        CHECK(rig.line.nStart == 1);
        CHECK(rig.lstErrors.isEmpty());
        REQUIRE(lstWarn.size() == 1);
        CHECK(lstWarn.last().contains(strWhy));
    }
    {
        // 20261027 ZJH 单次运行同样拒（能力齐了才落到同一个判法）：没接单次运行能力时先回「不支持」
        Rig rig;
        rig.rt.setStartGate([strWhy](QString* pWhy) {
            if (pWhy) *pWhy = strWhy;
            return false;
        });
        REQUIRE(rig.rt.boot(false, nullptr));
        CHECK(rig.run(LineCommand::StartSingleJob).nError == linecode::kNotSupported);
        QString strGate;
        CHECK_FALSE(rig.rt.startGateAllows(&strGate));
        CHECK(strGate == strWhy);
    }
}
