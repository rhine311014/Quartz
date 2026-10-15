// 20261015 ZJH Q13a-T4 产线控制服务（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4、§5）。
// ① 机器级配置的解析：没文件 = 不启用；enabled 不是布尔、缺通道、文本 / ASCII 协议、base 非法都点名拒；周期钳范围；不启用时其余键不看。
// ② FakePlc（Modbus TCP 真通道）+ 产线运行时（假步骤）端到端：状态码随运行时、PLC 写 5 → 回显 5 → 136 → 清 0 → 回显 0；写 8 → 40；
//    界面接管时 PLC 命令回 0x2403（原因 5）、状态码 264；运行时的自发错误（重装失败）报给 PLC（原因 0）；停服务写停机、心跳 0，运行时撤掉受控。
// ③ 通道单帧字数不够时拒并点名
#include <doctest/doctest.h>
#include "FakePlc.h"              // 假 PLC（Modbus TCP）
#include "LineControlService.h"   // 被测
#include "LineRuntime.h"          // 产线运行时
#include "RecipeManager.h"        // 20261015 ZJH Q13b：准备配方经它换型

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>

#include <functional>
#include <memory>

using quartz::app::LineControlConfig;
using quartz::app::LineControlService;
using quartz::app::loadLineControlConfig;
using quartz::app::parseLineControlConfig;
using quartz::vision::LineArgs;
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineState;
using quartz::vision::LineSteps;
namespace linecode = quartz::vision::linecode;
namespace lcbmap = quartz::vision::lcbmap;

namespace {

// 20261015 ZJH 等条件成立，期间转事件循环（控制块的命令要投回本线程给运行时）
bool pumpWait(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(2);
    }
    return fn();
}

// 20261015 ZJH Modbus TCP 主站通道（连本机 FakePlc）
QJsonObject channelJson(quint16 nPort) {
    return QJsonObject{
        {QStringLiteral("name"), QStringLiteral("产线控制")},
        {QStringLiteral("kind"), QStringLiteral("master")},
        {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                  {QStringLiteral("port"), static_cast<int>(nPort)}, {QStringLiteral("connectTimeoutMs"), 1000}}},
        {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}, {QStringLiteral("unitId"), 1}}},
        {QStringLiteral("requestTimeoutMs"), 500},
        {QStringLiteral("reconnectIntervalMs"), 200}};
}

// 20261015 ZJH 假产线步骤：起停只改一个布尔；装配可设失败
struct MiniLine {
    bool bStarted = false;      // 20261015 ZJH 在跑
    bool bAssembleOk = true;    // 20261015 ZJH 装配成不成
    bool bStartOk = true;       // 20261015 ZJH 起不起得来
    int  nAssemble = 0;         // 20261015 ZJH 装配了几次
    std::function<bool(QString*)> fnBefore;   // 20261015 ZJH 启动前钩子（编辑器欠的重装；可空）
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString* pErr) {
            ++nAssemble;
            bStarted = false;
            if (!bAssembleOk && pErr) *pErr = QStringLiteral("assemble broke");
            return bAssembleOk;
        };
        s.fnStart = [this](bool, QString* pErr) {
            if (!bStartOk) {
                if (pErr) *pErr = QStringLiteral("camera failed");
                return false;
            }
            bStarted = true;
            return true;
        };
        s.fnBeforeStart = [this](QString* pErr) { return !fnBefore || fnBefore(pErr); };
        s.fnStop = [this] { bStarted = false; };
        s.fnRelease = [this] { bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [] { return true; };
        s.fnBusyAction = [] { return QString(); };
        s.fnQuiesce = [] {};
        return s;
    }
};

}   // namespace

TEST_CASE("Q13a-T4 line control config: missing file disables; bad enabled, missing channel, text protocol and bad base are named; periods are clamped") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    LineControlConfig cfg;
    QString strErr;
    // 20261015 ZJH 没文件：不启用、不报错（今天的行为）
    CHECK(loadLineControlConfig(tmp.path() + QStringLiteral("/none.json"), &cfg, &strErr));
    CHECK_FALSE(cfg.bEnabled);
    // 20261015 ZJH 坏 JSON：读不进
    {
        QFile f(tmp.path() + QStringLiteral("/bad.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{ not json");
    }
    CHECK_FALSE(loadLineControlConfig(tmp.path() + QStringLiteral("/bad.json"), &cfg, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20261015 ZJH 不启用：其余键不看
    CHECK(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), false}, {QStringLiteral("base"), QStringLiteral("x")}}, &cfg, &strErr));
    CHECK_FALSE(cfg.bEnabled);
    // 20261015 ZJH enabled 不是布尔
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), 1}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("enabled")));
    // 20261015 ZJH 启用但缺通道
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("channel")));
    // 20261015 ZJH 文本协议不行（要能读写寄存器）
    QJsonObject chText = channelJson(502);
    chText.insert(QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("terminator"), QStringLiteral("CRLF")}});
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), chText}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("text")));
    // 20261015 ZJH base 负数 / 小数
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)}, {QStringLiteral("base"), -1}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("base")));
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)}, {QStringLiteral("base"), 1.5}}, &cfg, &strErr));
    // 20261015 ZJH 好配置：周期钳范围
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)}, {QStringLiteral("base"), 1000},
                                               {QStringLiteral("pollMs"), 1}, {QStringLiteral("heartbeatMs"), 99999}}, &cfg, &strErr));
    CHECK(cfg.bEnabled);
    CHECK(cfg.nBase == 1000);
    CHECK(cfg.nPollMs == 5);
    CHECK(cfg.nHeartbeatMs == 10000);
    CHECK(cfg.channel.strName == QStringLiteral("产线控制"));
    CHECK(cfg.channel.nPort == 502);
}

TEST_CASE("Q13a-T4 line control service: end to end over Modbus TCP — start, stop, takeover refusal, spontaneous error, shutdown state") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    constexpr int kBase = 200;   // 20261015 ZJH 控制块基址
    MiniLine line;
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});   // 20261015 ZJH 不写真审计
    REQUIRE(rt.boot(false, nullptr));   // 20261015 ZJH 就绪
    LineControlService svc(&rt);
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(plc.port())},
                                               {QStringLiteral("base"), kBase}, {QStringLiteral("pollMs"), 5}, {QStringLiteral("heartbeatMs"), 100}}, &cfg, &strErr));
    svc.setRecipeNoFn([] { return 7; });
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    CHECK(svc.active());
    CHECK(rt.remoteControlled());                       // 20261015 ZJH 受 PLC 控制
    CHECK(svc.summary().contains(QStringLiteral("基址 200")));   // 20261015 ZJH 一句话里点名基址
    const auto word = [&](int nOff) { return plc.peek(kBase + nOff, 1).value(0); };
    // 20261015 ZJH 状态码就绪、错误码 1、配方号、心跳在走
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 40 && word(lcbmap::kErrCode) == 1; }, 5000));
    CHECK(word(lcbmap::kRecipeNo) == 7);
    const quint16 nHb0 = word(lcbmap::kHeartbeat);
    CHECK(pumpWait([&] { return word(lcbmap::kHeartbeat) != nHb0; }, 2000));
    CHECK(svc.linkOk());
    // 20261015 ZJH PLC：启动（5）→ 回显 5 → 运行中 136 → 清 0 → 回显 0
    plc.poke(kBase + lcbmap::kReq, {5});
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 5; }, 3000));
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 136; }, 3000));
    CHECK(rt.state() == LineState::Running);
    plc.poke(kBase + lcbmap::kReq, {0});
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));
    // 20261015 ZJH PLC：停止（8）→ 就绪 40
    plc.poke(kBase + lcbmap::kReq, {8});
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 40; }, 3000));
    plc.poke(kBase + lcbmap::kReq, {0});
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));
    CHECK(word(lcbmap::kErrCode) == 1);
    // 20261015 ZJH 界面接管：状态码 264；PLC 的启动回 0x2403、原因 5，产线不动
    REQUIRE(rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strErr));
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 264; }, 3000));
    plc.poke(kBase + lcbmap::kReq, {5});
    REQUIRE(pumpWait([&] { return word(lcbmap::kErrCode) == linecode::kFrontendAccess; }, 3000));
    CHECK(word(lcbmap::kErrCause) == 5);
    CHECK(rt.state() == LineState::Ready);
    plc.poke(kBase + lcbmap::kReq, {0});
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));
    rt.release(quartz::vision::ReleaseReason::Manual);
    // 20261015 ZJH PLC 确认错误（11）→ 错误码回 1
    plc.poke(kBase + lcbmap::kReq, {11});
    REQUIRE(pumpWait([&] { return word(lcbmap::kErrCode) == 1 && word(lcbmap::kAck) == 11; }, 3000));
    plc.poke(kBase + lcbmap::kReq, {0});
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));
    // 20261015 ZJH Q13a 评审 A-I5：受 PLC 控制、界面没接管——界面 / 编辑器来的重装不做（不停 PLC 正控制的线），记成欠装、不报 PLC
    const int nAssembleBefore = line.nAssemble;
    CHECK_FALSE(rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, quartz::vision::ReassemblePolicy::KeepState, true, nullptr));
    CHECK(line.nAssemble == nAssembleBefore);
    CHECK(rt.reassemblyOwed());
    CHECK(word(lcbmap::kErrCode) == 1);
    // 20261015 ZJH 自发错误：主从推送后重装失败（不是 PLC 下的命令）→ 报给 PLC，原因 0；状态码出错 4
    line.bAssembleOk = false;
    CHECK_FALSE(rt.reassemble(LineCaller{LineSource::Link, QString()}, quartz::vision::ReassemblePolicy::KeepState, true, nullptr));
    REQUIRE(pumpWait([&] { return word(lcbmap::kErrCode) == linecode::kAssembleFailed; }, 3000));
    CHECK(word(lcbmap::kErrCause) == 0);
    CHECK(word(lcbmap::kState) == 4);
    // 20261015 ZJH 停服务：停机状态、心跳 0；运行时撤掉受控
    svc.stop();
    CHECK(word(lcbmap::kState) == 2);
    CHECK(word(lcbmap::kHeartbeat) == 0);
    CHECK_FALSE(rt.remoteControlled());
    CHECK_FALSE(svc.active());
    plc.stop();
}

TEST_CASE("Q13a-T4 line control service: a channel whose frame is too small for the status block is refused by name; a disabled config starts nothing") {
    LineRuntime rt;
    LineControlService svc(&rt);
    QString strErr;
    // 20261015 ZJH 不启用：什么都不做、返回真
    CHECK(svc.start(LineControlConfig{}, &strErr));
    CHECK_FALSE(svc.active());
    CHECK_FALSE(rt.remoteControlled());
    // 20261015 ZJH 上位链路 BV 口径一帧只许 8 个字：状态块要 12 个
    QJsonObject ch = channelJson(8501);
    ch.insert(QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}, {QStringLiteral("terminator"), QStringLiteral("CR")}, {QStringLiteral("maxWords"), 8}});
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), ch}}, &cfg, &strErr));
    CHECK_FALSE(svc.start(cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("12")));
    CHECK_FALSE(svc.active());
    CHECK_FALSE(rt.remoteControlled());
}

TEST_CASE("Q13a review B-I11: over the PLC a failing start and a failing hook reassembly report once with cause 5, a UI failure is not reported, status bits follow") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    constexpr int kBase = 300;   // 20261015 ZJH 控制块基址
    namespace linebits = quartz::vision::linebits;
    MiniLine line;
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    REQUIRE(rt.boot(false, nullptr));
    LineControlService svc(&rt);
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(plc.port())},
                                               {QStringLiteral("base"), kBase}, {QStringLiteral("pollMs"), 5}, {QStringLiteral("heartbeatMs"), 100}}, &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    const auto word = [&](int nOff) { return plc.peek(kBase + nOff, 1).value(0); };
    // 20261015 ZJH 一条 PLC 命令走完握手（写 → 等回显 → 清 0 → 等回显清）
    const auto plcCommand = [&](int nCode, const std::function<bool()>& fnDone) {
        plc.poke(kBase + lcbmap::kReq, {static_cast<quint16>(nCode)});
        REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == nCode && fnDone(); }, 3000));
        plc.poke(kBase + lcbmap::kReq, {0});
        REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));
    };
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 40 && word(lcbmap::kErrCode) == 1; }, 5000));
    // 20261015 ZJH 评审 B-V17：状态位——就绪 bit0
    CHECK((word(lcbmap::kBits) & linebits::kReady) != 0);
    CHECK((word(lcbmap::kBits) & linebits::kRunning) == 0);
    plcCommand(5, [&] { return word(lcbmap::kState) == 136; });
    CHECK((word(lcbmap::kBits) & linebits::kRunning) != 0);   // 20261015 ZJH 运行中 bit1
    CHECK((word(lcbmap::kBits) & linebits::kReady) == 0);
    plcCommand(9, [&] { return word(lcbmap::kState) == 40; });
    // 20261015 ZJH ① PLC 的启动起不来：随命令结果报一次（0x2110，原因 5）；运行时的出错不再当自发错误报一遍（评审 B-V15）
    line.bStartOk = false;
    plcCommand(5, [&] { return word(lcbmap::kErrCode) == linecode::kStartFailed; });
    CHECK(word(lcbmap::kErrCause) == 5);
    CHECK(word(lcbmap::kState) == 4);
    CHECK((word(lcbmap::kBits) & linebits::kError) != 0);      // 20261015 ZJH 出错 bit2
    pumpWait([] { return false; }, 60);
    CHECK(svc.blockForTest()->pendingErrors() == 1);
    plcCommand(11, [&] { return word(lcbmap::kErrCode) == 1; });   // 20261015 ZJH 确认
    line.bStartOk = true;
    // 20261015 ZJH ② 界面下的命令失败不报 PLC（评审 B-V16）：接管 → 界面复位装不上 → 错误码仍 1；状态位带接管 bit3
    REQUIRE(rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strErr));
    line.bAssembleOk = false;
    bool bUiDone = false;
    rt.submit(LineCommand::Reset, LineCaller{LineSource::Ui, QStringLiteral("eng")}, LineArgs{}, [&bUiDone](const LineResult& r) { bUiDone = !r.bOk; });
    REQUIRE(bUiDone);
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 264; }, 3000));
    CHECK((word(lcbmap::kBits) & linebits::kTakenOver) != 0);
    pumpWait([] { return false; }, 60);
    CHECK(word(lcbmap::kErrCode) == 1);
    CHECK(svc.blockForTest()->pendingErrors() == 0);
    rt.release(quartz::vision::ReleaseReason::Manual);
    line.bAssembleOk = true;
    plcCommand(7, [&] { return word(lcbmap::kState) == 40; });   // 20261015 ZJH PLC 复位回就绪
    // 20261015 ZJH ③ PLC 启动前的钩子（编辑器欠的重装）失败：只报一次、原因 5（评审 B-I3：原来先以「重装」来源报一遍原因 0）
    line.fnBefore = [&rt, &line](QString* pErr) {
        line.bAssembleOk = false;
        return rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, quartz::vision::ReassemblePolicy::KeepState, true, pErr);
    };
    plcCommand(5, [&] { return word(lcbmap::kErrCode) == linecode::kAssembleFailed; });
    CHECK(word(lcbmap::kErrCause) == 5);
    pumpWait([] { return false; }, 60);
    CHECK(svc.blockForTest()->pendingErrors() == 1);
    svc.stop();
    plc.stop();
}

TEST_CASE("Q13a review B-I5 / B-M3: a slave image too small is refused by name; a solution channel on the same listening port is a conflict; a misspelled key is warned") {
    LineRuntime rt;
    LineControlService svc(&rt);
    QString strErr;
    // 20261015 ZJH 拼错的键：照常读其余的，告警里点名
    LineControlConfig cfgWarn;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), false}, {QStringLiteral("pollMS"), 5}}, &cfgWarn, &strErr));
    REQUIRE_FALSE(cfgWarn.lstWarnings.isEmpty());
    CHECK(cfgWarn.lstWarnings.join(QLatin1Char('\n')).contains(QStringLiteral("pollMS")));
    // 20261015 ZJH 从站映像 100 个字、基址 90：放不下 30 个字
    quint16 nPort = 0;
    {
        QTcpServer probe;                                   // 20261015 ZJH 借一个空闲端口
        REQUIRE(probe.listen(QHostAddress::LocalHost, 0));
        nPort = probe.serverPort();
    }
    const QJsonObject slave{{QStringLiteral("name"), QStringLiteral("产线控制")}, {QStringLiteral("kind"), QStringLiteral("slave")},
                            {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpServer")}, {QStringLiteral("port"), static_cast<int>(nPort)}}},
                            {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}, {QStringLiteral("unitId"), 1}}},
                            {QStringLiteral("registerSize"), 100}};
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), slave}, {QStringLiteral("base"), 90}}, &cfg, &strErr));
    CHECK_FALSE(svc.start(cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("100")));
    CHECK_FALSE(svc.active());
    // 20261015 ZJH 基址 0 放得下：起来；方案里另一个从站监听同一个端口 = 冲突
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), slave}, {QStringLiteral("base"), 0}}, &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    QJsonObject theirs = slave;
    theirs.insert(QStringLiteral("name"), QStringLiteral("方案从站"));
    const QJsonObject comm{{QStringLiteral("channels"), QJsonArray{theirs}}};
    CHECK_FALSE(svc.checkCommConflict(comm, &strErr));
    CHECK(strErr.contains(QString::number(nPort)));
    QJsonObject other = theirs;   // 20261015 ZJH 换个端口：不冲突
    other.insert(QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpServer")}, {QStringLiteral("port"), static_cast<int>(nPort) + 1}});
    CHECK(svc.checkCommConflict(QJsonObject{{QStringLiteral("channels"), QJsonArray{other}}}, &strErr));
    svc.stop();
}

TEST_CASE("Q13b service: prepare and unprepare over the PLC — the recipe number and count follow, an unknown number is refused with cause 2") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    constexpr int kBase = 400;   // 20261015 ZJH 控制块基址
    // 20261015 ZJH 方案库：两份配方（带 stations），按文件名造空方案（不碰真装配）
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    for (const QString& strName : {QStringLiteral("a"), QStringLiteral("b")}) {
        QFile f(dir.path() + QLatin1Char('/') + strName + QStringLiteral(".json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QStringLiteral("{\"name\":\"%1\",\"stations\":[]}").arg(strName).toUtf8());
    }
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("a"));
    quartz::vision::RecipeManager mgr(sol, dir.path() + QStringLiteral("/a.json"));
    mgr.setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
        *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
        return true;
    });
    MiniLine line;
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    rt.attachRecipeManager(&mgr);
    mgr.rescan(dir.path());
    REQUIRE(rt.boot(false, nullptr));
    LineControlService svc(&rt);
    svc.setRecipeNoFn([&rt] { return static_cast<qint32>(rt.preparedRecipeNo()); });
    svc.setRecipeCountFn([&mgr] { return static_cast<qint32>(mgr.recipeCount()); });
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(plc.port())},
                                               {QStringLiteral("base"), kBase}, {QStringLiteral("pollMs"), 5}, {QStringLiteral("heartbeatMs"), 100}}, &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    const auto word = [&](int nOff) { return plc.peek(kBase + nOff, 1).value(0); };
    const auto plcCommand = [&](int nCode, const std::function<bool()>& fnDone) {
        plc.poke(kBase + lcbmap::kReq, {static_cast<quint16>(nCode)});
        REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == nCode && fnDone(); }, 3000));
        plc.poke(kBase + lcbmap::kReq, {0});
        REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));
    };
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 40 && word(lcbmap::kErrCode) == 1; }, 5000));
    CHECK(word(lcbmap::kRecipeNo) == 1);
    CHECK(word(lcbmap::kRecipeCount) == 2);          // 20261015 ZJH 配方数
    // 20261015 ZJH 准备 2 号：B+1 = 1、B+2..3 = 2
    plc.poke(kBase + lcbmap::kRecipeInUse, {1});
    plc.poke(kBase + lcbmap::kRecipeId, {2, 0});
    plcCommand(2, [&] { return word(lcbmap::kRecipeNo) == 2; });
    CHECK(word(lcbmap::kState) == 40);
    CHECK(word(lcbmap::kErrCode) == 1);
    // 20261015 ZJH 卸载：未装配 24、配方号 0
    plcCommand(3, [&] { return word(lcbmap::kState) == 24 && word(lcbmap::kRecipeNo) == 0; });
    CHECK(rt.unprepared());
    // 20261015 ZJH 准备一个不存在的号：0x2201、原因 2，状态不动
    plc.poke(kBase + lcbmap::kRecipeId, {9, 0});
    plcCommand(2, [&] { return word(lcbmap::kErrCode) == linecode::kRecipeUnknown; });
    CHECK(word(lcbmap::kErrCause) == 2);
    CHECK(word(lcbmap::kState) == 24);
    svc.stop();
    plc.stop();
}

TEST_CASE("Q13b review B-I6: a startup recipe failure reaches the PLC as spontaneous error 0x2202 with cause 0") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);
    QString strErr;
    REQUIRE(plc.listen(&strErr));
    constexpr int kBase = 400;   // 20261015 ZJH 控制块基址
    MiniLine line;
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    LineControlService svc(&rt);   // 20261015 ZJH 同组合根：控制块先起，再开机（开机时的错误 PLC 要看得到）
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(plc.port())},
                                               {QStringLiteral("base"), kBase}, {QStringLiteral("pollMs"), 5}, {QStringLiteral("heartbeatMs"), 100}}, &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    rt.bootIntoError(QStringLiteral("boot recipe broken"), linecode::kRecipeLoadFailed);   // 20261015 ZJH 开机配方装不上
    const auto word = [&](int nOff) { return plc.peek(kBase + nOff, 1).value(0); };
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 4 && word(lcbmap::kErrCode) == linecode::kRecipeLoadFailed; }, 5000));
    CHECK(word(lcbmap::kErrCause) == 0);   // 20261015 ZJH 自发错误：原因 0（不是哪条命令引起的）
    CHECK(word(lcbmap::kRecipeNo) == 0);   // 20261015 ZJH 没接换型管理器：配方号 0
    svc.stop();
    plc.stop();
}
