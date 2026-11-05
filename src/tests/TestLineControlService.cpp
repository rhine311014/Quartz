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
#include "LineResults.h"          // 20261015 ZJH Q13d-T6：结果汇集器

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
        s.fnStart = [this](QString* pErr) {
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

// 20261102 ZJH 第 3 刀 P3（D2）：基恩士上位链路的 BV 口径（pcLinkBv）随 BV 删了。机器级的 line_control.json 不经 loadSolutionFile，
// 通道还写着 pcLinkBv 时解析当场换成 pcLink（不换的话 CommConfig 不认协议、整份拒、控制块起不来），告警点名没带过去的设置；盘上的文件不改写
TEST_CASE("K3 line control config: a pcLinkBv channel is read as pcLink with a warning naming the dropped settings; the file on disk is untouched") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QJsonObject chBv = channelJson(8501);   // 20261102 ZJH 同一条 TCP 主站通道，协议换成 BV 口径（结束符 CRLF、一帧 200 个字：都和普通口径不一样）
    chBv.insert(QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}, {QStringLiteral("terminator"), QStringLiteral("CRLF")},
                                                       {QStringLiteral("maxWords"), 200}});
    const QByteArray baFile = QJsonDocument(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), chBv}, {QStringLiteral("base"), 100}}).toJson();
    const QString strPath = tmp.path() + QStringLiteral("/line_control.json");
    {
        QFile f(strPath);   // 20261102 ZJH 现场的老配置文件
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(baFile);
    }
    LineControlConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(loadLineControlConfig(strPath, &cfg, &strErr), strErr.toStdString());   // 20261102 ZJH 不拒
    CHECK(cfg.bEnabled);
    CHECK(cfg.channel.strProtocol == QStringLiteral("pcLink"));   // 20261102 ZJH 换成普通上位链路
    CHECK(cfg.channel.strName == QStringLiteral("产线控制"));     // 20261102 ZJH 通道级的设置原样
    CHECK(cfg.channel.nPort == 8501);
    CHECK(cfg.nBase == 100);
    const QString strWarn = cfg.lstWarnings.join(QLatin1Char('\n'));
    INFO(strWarn.toStdString());
    CHECK(strWarn.contains(QStringLiteral("pcLinkBv")));   // 20261102 ZJH 告警说了换口径
    CHECK(strWarn.contains(QStringLiteral("CRLF")));       // 20261102 ZJH 点名没带过去的结束符
    CHECK(strWarn.contains(QStringLiteral("200")));        // 20261102 ZJH 与一帧字数
    {
        QFile f(strPath);   // 20261102 ZJH 盘上的文件一个字节没动
        REQUIRE(f.open(QIODevice::ReadOnly));
        CHECK(f.readAll() == baFile);
    }
    // 20261102 ZJH 已经是普通上位链路：照常读，不提 BV 口径
    QJsonObject chPlain = channelJson(8501);
    chPlain.insert(QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLink")}});
    LineControlConfig cfgPlain;
    REQUIRE_MESSAGE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), chPlain}}, &cfgPlain, &strErr), strErr.toStdString());
    CHECK(cfgPlain.channel.strProtocol == QStringLiteral("pcLink"));
    CHECK_FALSE(cfgPlain.lstWarnings.join(QLatin1Char('\n')).contains(QStringLiteral("pcLinkBv")));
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
    CHECK_FALSE(rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, quartz::vision::ReassemblePolicy::KeepState, nullptr));
    CHECK(line.nAssemble == nAssembleBefore);
    CHECK(rt.reassemblyOwed());
    CHECK(word(lcbmap::kErrCode) == 1);
    // 20261015 ZJH 自发错误：主从推送后重装失败（不是 PLC 下的命令）→ 报给 PLC，原因 0；状态码出错 4
    line.bAssembleOk = false;
    CHECK_FALSE(rt.reassemble(LineCaller{LineSource::Link, QString()}, quartz::vision::ReassemblePolicy::KeepState, nullptr));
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
    // 20261102 ZJH 一帧只许 8 个字的通道：状态块要 20 个（Q13d 起 B+10..29）。原来用上位链路 BV 口径的 maxWords 8 造，
    // 第 3 刀 P3 那个口径删了，改用从站——从站单帧上限 = 寄存器映像字数（只建不起，核字数在起通道之前）
    QJsonObject ch = channelJson(0);
    ch.insert(QStringLiteral("kind"), QStringLiteral("slave"));
    ch.insert(QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpServer")}, {QStringLiteral("port"), 0}});
    ch.insert(QStringLiteral("registerSize"), 8);
    LineControlConfig cfg;
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), ch}}, &cfg, &strErr));
    CHECK_FALSE(svc.start(cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("20")));   // 20261015 ZJH Q13d：状态块 20 个字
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
    // 20261020 ZJH Q15a-T1：通讯插件下的启动起不来——插件自己收 ActionDone / Error 事件，不报 PLC（错误码仍 1、错误队列空）
    line.bStartOk = false;
    bool bPlugDone = false;   // 20261020 ZJH 插件命令回了失败
    rt.submit(LineCommand::StartContinuous, LineCaller{LineSource::Plugin, QStringLiteral("插件:甲")}, LineArgs{}, [&bPlugDone](const LineResult& r) { bPlugDone = !r.bOk; });
    REQUIRE(pumpWait([&] { return bPlugDone; }, 3000));
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 4; }, 3000));   // 20261020 ZJH 运行时确实出错了
    pumpWait([] { return false; }, 60);
    CHECK(word(lcbmap::kErrCode) == 1);
    CHECK(svc.blockForTest()->pendingErrors() == 0);
    line.bStartOk = true;
    plcCommand(7, [&] { return word(lcbmap::kState) == 40; });   // 20261020 ZJH PLC 复位回就绪
    // 20261015 ZJH ③ PLC 启动前的钩子（编辑器欠的重装）失败：只报一次、原因 5（评审 B-I3：原来先以「重装」来源报一遍原因 0）
    line.fnBefore = [&rt, &line](QString* pErr) {
        line.bAssembleOk = false;
        return rt.reassemble(LineCaller{LineSource::Reassemble, QString()}, quartz::vision::ReassemblePolicy::KeepState, pErr);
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

// =====================================================================================
// 20261015 ZJH Q13d-T6 控制服务：结果区 / 迭代参数区配置、跨度、端到端单次运行（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md §3、R8–R10）
// =====================================================================================

// 20261015 ZJH 新键：缺省、读值、坏模式与非整数点名拒、超范围钳并说、认不得的子键说；不启用时也读单次运行超时
TEST_CASE("Q13d-T6 line control config: results, iterParams and singleJobTimeoutMs") {
    LineControlConfig cfg;   // 20261015 ZJH 解析结果（各段复用同一份）
    QString strErr;          // 20261015 ZJH 解析失败时的原因
    // 20261015 ZJH 第一段：不写新键，只给启用与通道 → 看各新键的缺省值
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)}}, &cfg, &strErr));
    // 20261015 ZJH 缺省：单次运行超时 10 s、出队模式、队列容量 10
    CHECK(cfg.nSingleJobTimeoutMs == 10000);
    CHECK(cfg.results.bDequeue);
    CHECK(cfg.results.nCapacity == 10);
    CHECK(cfg.results.layout.span() == 38);   // 20261015 ZJH 没预留：固定块 + 记录头
    // 20261015 ZJH 第二段：结果区配置——自由运行、容量 5000（超上限）、出队超时 500、DINT 4 个、REAL 300 个（超上限）、LREAL 认不得
    const QJsonObject res{{QStringLiteral("mode"), QStringLiteral("freeRun")}, {QStringLiteral("capacity"), 5000}, {QStringLiteral("dequeueTimeoutMs"), 500},
                          {QStringLiteral("DINT"), 4}, {QStringLiteral("REAL"), 300}, {QStringLiteral("LREAL"), 1}};
    const QJsonObject iter{{QStringLiteral("BOOL"), 16}};   // 20261015 ZJH 迭代参数区：预留 16 个 BOOL
    // 20261015 ZJH 带上结果区、迭代参数区与单次运行超时 100 ms（低于下限）一起解析：钳位不拒，解析照样成功
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)}, {QStringLiteral("results"), res},
                                               {QStringLiteral("iterParams"), iter}, {QStringLiteral("singleJobTimeoutMs"), 100}}, &cfg, &strErr));
    // 20261015 ZJH 读到的值：freeRun = 不出队、容量与 REAL 个数钳到上限、超时钳到下限、两条警告点名
    CHECK_FALSE(cfg.results.bDequeue);
    CHECK(cfg.results.nCapacity == 1000);                       // 20261015 ZJH 钳
    CHECK(cfg.results.nDequeueTimeoutMs == 500);
    CHECK(cfg.results.layout.results().nDInt == 4);
    CHECK(cfg.results.layout.results().nReal == 256);           // 20261015 ZJH 钳到 256
    CHECK(cfg.results.layout.iter().nBool == 16);
    CHECK(cfg.nSingleJobTimeoutMs == 1000);                      // 20261015 ZJH 钳到 1 s
    CHECK(cfg.lstWarnings.join(QLatin1Char('|')).contains(QStringLiteral("LREAL")));   // 20261015 ZJH 认不得的类型说出来
    CHECK(cfg.lstWarnings.join(QLatin1Char('|')).contains(QStringLiteral("results.REAL")));   // 20261015 ZJH 钳过的 REAL 个数也说出来
    // 20261015 ZJH 第三段：坏的结果区模式（fifo 不认）→ 拒，错误里点名 results.mode
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)},
                                                   {QStringLiteral("results"), QJsonObject{{QStringLiteral("mode"), QStringLiteral("fifo")}}}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("results.mode")));
    // 20261015 ZJH 第四段：迭代参数区个数写成非整数 1.5 → 拒，错误里点名 iterParams.DINT
    CHECK_FALSE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(502)},
                                                   {QStringLiteral("iterParams"), QJsonObject{{QStringLiteral("DINT"), 1.5}}}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("iterParams.DINT")));
    // 20261015 ZJH 第五段：不启用产线控制时，单次运行超时照样读（运行时的单次运行不靠 PLC 也要用）
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), false}, {QStringLiteral("singleJobTimeoutMs"), 30000}}, &cfg, &strErr));
    CHECK(cfg.nSingleJobTimeoutMs == 30000);                     // 20261015 ZJH 不启用也读
}

// 20261015 ZJH 跨度按配置算：从站镜像放不下整块（固定块 + 结果区 + 迭代参数区）就点名拒
TEST_CASE("Q13d-T6 line control service: the span check uses the configured result and iteration areas") {
    LineRuntime rt;                 // 20261015 ZJH 产线运行时（不起步骤，只给服务挂靠）
    LineControlService svc(&rt);    // 20261015 ZJH 被测：控制服务
    quint16 nPort = 0;   // 20261015 ZJH 借一个空闲端口（同 B-I5 那条）
    {
        QTcpServer probe;   // 20261015 ZJH 临时监听器：端口传 0 让系统挑一个空闲的
        REQUIRE(probe.listen(QHostAddress::LocalHost, 0));
        nPort = probe.serverPort();   // 20261015 ZJH 记下端口；出块时 probe 析构把端口放回
    }
    // 20261015 ZJH 从站通道：本机做 Modbus TCP 服务端，寄存器镜像只开 100 个字
    QJsonObject ch{{QStringLiteral("name"), QStringLiteral("产线控制")}, {QStringLiteral("kind"), QStringLiteral("slave")},
                   {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpServer")}, {QStringLiteral("port"), static_cast<int>(nPort)}}},
                   {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}, {QStringLiteral("unitId"), 1}}},
                   {QStringLiteral("registerSize"), 100}};   // 20261015 ZJH 固定块 30 个字放得下，加上结果区就放不下
    LineControlConfig cfg;   // 20261015 ZJH 控制服务配置
    QString strErr;          // 20261015 ZJH 解析 / 启动失败的原因
    // 20261015 ZJH 基址 10、结果区预留 4 个 STRING：配置本身合法，解析要成功
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), ch}, {QStringLiteral("base"), 10},
                                               {QStringLiteral("results"), QJsonObject{{QStringLiteral("STRING"), 4}}}}, &cfg, &strErr));
    const int nSpan = cfg.results.layout.span();   // 20261015 ZJH 30 + 8 + (1 + 64) = 103
    CHECK(nSpan == 103);   // 20261015 ZJH 跨度按配置算对
    CHECK_FALSE(svc.start(cfg, &strErr));          // 20261015 ZJH 10 + 103 > 100
    // 20261015 ZJH 拒的原因里点出整块字数，服务没起来
    CHECK(strErr.contains(QString::number(nSpan)));
    CHECK_FALSE(svc.active());
}

// 20261015 ZJH 端到端（FakePlc Modbus TCP + 假产线步骤 + 汇集器）：PLC 写迭代参数区再写 4 → 回显 4、状态 72、作业号 1 →
// 参与工位出记录 → 状态 40、最近结果号 1 → PLC 写 10 → 结果区里是这一条、DINT#0 有效；开放结果的位号超出预留时报警
TEST_CASE("Q13d-T6 line control service: end to end single job with iteration parameters and DequeueResult over Modbus TCP") {
    quartz::test::FakePlc plc(quartz::test::FakePlc::Dialect::ModbusTcp, 1024);   // 20261015 ZJH 假 PLC：Modbus TCP 从站，1024 个字的寄存器
    QString strErr;   // 20261015 ZJH 各步失败的原因
    REQUIRE(plc.listen(&strErr));   // 20261015 ZJH 假 PLC 开始监听（端口由它自己挑）
    constexpr int kBase = 300;   // 20261015 ZJH 控制块基址
    quartz::vision::LineResultHub hub;   // 20261015 ZJH 汇集器（最先建、最后死）
    MiniLine line;   // 20261015 ZJH 假产线步骤
    QVector<QVector<quartz::vision::LineIterParam>> vecIterCalls;   // 20261015 ZJH 设迭代参数的每一组
    LineSteps st = line.steps();   // 20261015 ZJH 先拿基础步骤，再补单次运行要用的几步
    st.fnJobStations = [] { return QStringList{QStringLiteral("甲")}; };   // 20261015 ZJH 参与单次运行的只有工位「甲」
    st.fnSingleStart = [&line](const QStringList&, QString*) { line.bStarted = true; return true; };   // 20261015 ZJH 单次运行起：置在跑、总成功
    st.fnSingleStop = [&line] { line.bStarted = false; };   // 20261015 ZJH 单次运行停：清在跑
    st.fnSetIterParams = [&vecIterCalls](const QVector<quartz::vision::LineIterParam>& v, QString*) { vecIterCalls.push_back(v); return true; };   // 20261015 ZJH 设迭代参数：记下这一组、总成功
    LineRuntime rt;   // 20261015 ZJH 产线运行时
    rt.setSteps(st);   // 20261015 ZJH 挂上假步骤
    rt.setResultHub(&hub);   // 20261015 ZJH 挂上汇集器：参与工位出齐记录 → 运行时收尾
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});   // 20261015 ZJH 审计吞掉（不碰真 audit.log）
    REQUIRE(rt.boot(false, nullptr));   // 20261015 ZJH 开机到就绪
    quartz::vision::ExposeItem it;   // 20261015 ZJH 结果区清单：甲.测.width（DINT#0）与一项超出预留的（DINT#3）
    it.eKind = quartz::vision::ExposeKind::Result;   // 20261015 ZJH 开放结果（不是参数）
    it.strStation = QStringLiteral("甲");   // 20261015 ZJH 所在工位
    it.strNode = QStringLiteral("测");   // 20261015 ZJH 所在节点
    it.strRef = QStringLiteral("width");   // 20261015 ZJH 节点里的输出名
    it.strName = QStringLiteral("宽度");   // 20261015 ZJH 显示名（报警点名用它）
    it.eType = quartz::vision::ExposeType::DInt;   // 20261015 ZJH 类型 DINT
    it.nSlot = 0;   // 20261015 ZJH 位号 0
    hub.setLayout({it});   // 20261015 ZJH 汇集器按这份清单抄值
    LineControlService svc(&rt);   // 20261015 ZJH 被测：控制服务
    svc.setResultHub(&hub);   // 20261015 ZJH 服务也挂汇集器：结果进收件箱、清单换了重核预留
    QStringList lstShort;   // 20261015 ZJH 预留不够的报警
    QObject::connect(&svc, &LineControlService::resultAreaShort, &svc, [&lstShort](const QString& w) { lstShort << w; });   // 20261015 ZJH 每次报警记下原因
    LineControlConfig cfg;   // 20261015 ZJH 控制服务配置：基址 300、5 ms 轮询、结果区 DINT 2 个、迭代参数区 REAL 1 个
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(plc.port())}, {QStringLiteral("base"), kBase},
                                               {QStringLiteral("pollMs"), 5}, {QStringLiteral("heartbeatMs"), 100},
                                               {QStringLiteral("results"), QJsonObject{{QStringLiteral("DINT"), 2}}},
                                               {QStringLiteral("iterParams"), QJsonObject{{QStringLiteral("REAL"), 1}}}}, &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());   // 20261015 ZJH 起控制服务（失败把原因打出来）
    CHECK(lstShort.isEmpty());   // 20261015 ZJH DINT#0 在预留之内
    const auto word = [&](int nOff) { return plc.peek(kBase + nOff, 1).value(0); };   // 20261015 ZJH 读控制块里偏移 nOff 的一个字
    const auto dword = [&](int nOff) { const QVector<quint16> v = plc.peek(kBase + nOff, 2); return static_cast<quint32>(v.value(0)) | (static_cast<quint32>(v.value(1)) << 16); };   // 20261015 ZJH 读两个字拼成 32 位（低字在前）
    // 20261015 ZJH 等控制块写出就绪（状态 40）与地址表版本 2
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 40 && word(lcbmap::kVersion) == 2; }, 5000));
    // 20261015 ZJH PLC 先写迭代参数区：REAL#0 = 2.5（使用位 1），再下单次运行
    const int nIterAt = cfg.results.layout.iterBase();   // 20261015 ZJH 迭代参数区起点（相对基址）
    plc.poke(kBase + nIterAt, {0x0001, 0x0000, 0x4020});   // 20261015 ZJH 使用位 1 + 2.5f（0x40200000，低字在前）
    plc.poke(kBase + lcbmap::kReq, {4});   // 20261015 ZJH 命令码 4 = 单次运行
    // 20261015 ZJH 等回显 4、状态 72（单次运行中）；作业号 1；迭代参数先设下去、值 2.5
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 4 && word(lcbmap::kState) == 72; }, 3000));
    CHECK(dword(lcbmap::kJobId) == 1);
    REQUIRE_FALSE(vecIterCalls.isEmpty());
    REQUIRE(vecIterCalls.first().size() == 1);
    CHECK(vecIterCalls.first()[0].value.toFloat() == 2.5f);
    plc.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 撤命令（握手收尾）
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));   // 20261015 ZJH 等回显也清 0
    // 20261015 ZJH 参与工位出记录：汇集器出结果 → 运行时收尾回就绪；最近结果号 1
    quartz::vision::RunRecord rec;   // 20261015 ZJH 工位「甲」这一拍的运行记录
    rec.strStation = QStringLiteral("甲");   // 20261015 ZJH 来自参与工位
    rec.bHasFrame = true;   // 20261015 ZJH 有图（算作出了记录）
    rec.bOk = true;   // 20261015 ZJH 判定 OK
    quartz::vision::ExposedValue v;   // 20261015 ZJH 记录里抄出的开放值：测.width = 64
    v.strNode = QStringLiteral("测");   // 20261015 ZJH 节点名（对上清单）
    v.strRef = QStringLiteral("width");   // 20261015 ZJH 输出名（对上清单）
    v.eType = quartz::vision::ExposeType::DInt;   // 20261015 ZJH 类型 DINT
    v.value = 64;   // 20261015 ZJH 值
    v.nFlags = quartz::vision::exposeflag::kValid | quartz::vision::exposeflag::kComputed;   // 20261015 ZJH 有效且本拍算过
    rec.vecExposed = {v};   // 20261015 ZJH 挂进记录
    hub.onRecord(rec);   // 20261015 ZJH 交给汇集器：参与工位齐了 → 出一条结果
    // 20261015 ZJH 等回就绪、最近结果号 1；作业号清 0、队里有 1 条待出队
    REQUIRE(pumpWait([&] { return word(lcbmap::kState) == 40 && dword(lcbmap::kLastResultId) == 1; }, 3000));
    CHECK(dword(lcbmap::kJobId) == 0);
    CHECK(word(lcbmap::kQueued) == 1);
    // 20261015 ZJH PLC：结果出队 → 结果区里是这一条
    plc.poke(kBase + lcbmap::kReq, {10});   // 20261015 ZJH 命令码 10 = 结果出队
    // 20261015 ZJH 回显先写（那时队里还有一条）、结果区写完本拍末尾才写状态块：等到队列条数也落定再读（原来在两次写之间读，偶发 1 ≠ 0）
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 10 && dword(30) == 1 && word(lcbmap::kQueued) == 0; }, 3000));
    CHECK(dword(32) == 1);       // 20261015 ZJH 作业号
    CHECK(word(36) == 1);        // 20261015 ZJH 已完成
    CHECK(word(37) == 1);        // 20261015 ZJH 判定 OK
    CHECK(word(38) == 0x0001);   // 20261015 ZJH DINT 使用位：位号 0
    CHECK(dword(39) == 64);      // 20261015 ZJH 值
    CHECK(word(lcbmap::kQueued) == 0);   // 20261015 ZJH 出队后队空
    plc.poke(kBase + lcbmap::kReq, {0});   // 20261015 ZJH PLC 撤命令
    REQUIRE(pumpWait([&] { return word(lcbmap::kAck) == 0; }, 3000));   // 20261015 ZJH 等回显清 0
    CHECK(word(lcbmap::kErrCode) == 1);   // 20261015 ZJH 错误码 1 = 没有错误（整个流程没报错）
    // 20261015 ZJH 开放结果改了：有一项位号超出预留（DINT#3，预留 2 个）→ 报警一次
    quartz::vision::ExposeItem it2 = it;   // 20261015 ZJH 照「宽度」复制一项
    it2.strName = QStringLiteral("越界宽度");   // 20261015 ZJH 换个名字好认
    it2.nSlot = 3;   // 20261015 ZJH 位号 3：超出 DINT 预留的 2 个
    hub.setLayout({it, it2});   // 20261015 ZJH 换清单 → 服务的监听重核预留
    REQUIRE(lstShort.size() == 1);
    CHECK(lstShort.first().contains(QStringLiteral("越界宽度")));
    hub.setLayout({it, it2});   // 20261015 ZJH 同一份不重报
    CHECK(lstShort.size() == 1);   // 20261015 ZJH 还是 1 条
    // 20261015 ZJH Q13d 评审 B-I2：开放参数的位号超出迭代参数区预留（REAL#1，预留 1 个）也点名——PLC 永远写不到它
    quartz::vision::ExposeItem par = it;   // 20261015 ZJH 照「宽度」复制，改成开放参数
    par.eKind = quartz::vision::ExposeKind::Param;   // 20261015 ZJH 开放参数（PLC 经迭代参数区写）
    par.strRef = QStringLiteral("gain");   // 20261015 ZJH 参数名
    par.strName = QStringLiteral("越界增益");   // 20261015 ZJH 显示名
    par.eType = quartz::vision::ExposeType::Real;   // 20261015 ZJH 类型 REAL
    par.nSlot = 1;   // 20261015 ZJH 位号 1：超出 REAL 预留的 1 个
    quartz::vision::ExposeItem parOk = par;   // 20261015 ZJH 预留之内的那项（REAL#0）不点名
    parOk.strName = QStringLiteral("增益");   // 20261015 ZJH 显示名
    parOk.nSlot = 0;   // 20261015 ZJH 位号 0：在预留之内
    svc.setExposesFn([&] { return QVector<quartz::vision::ExposeItem>{it, parOk, par}; });   // 20261015 ZJH 全方案开放项：结果 1 项 + 参数 2 项
    hub.setLayout({it});   // 20261015 ZJH 清单换过：重核（结果区够了，迭代参数区不够）
    // 20261015 ZJH 第二条报警点名「越界增益」，不点 REAL#0、也不再带结果区的「越界宽度」
    REQUIRE(lstShort.size() == 2);
    CHECK(lstShort.last().contains(QStringLiteral("越界增益")));
    CHECK_FALSE(lstShort.last().contains(QStringLiteral("REAL#0")));   // 20261015 ZJH 预留之内的「增益」（REAL#0）不在点名里（不拿名字子串核：「越界增益」也含「增益」）
    CHECK_FALSE(lstShort.last().contains(QStringLiteral("越界宽度")));
    svc.stop();   // 20261015 ZJH 先停服务（摘掉汇集器上的监听）
    plc.stop();   // 20261015 ZJH 再停假 PLC
}
// 20261015 ZJH Q13d 变异 V04：主站 Modbus 的地址上限按整块跨度核（不是固定的 30 个字）
TEST_CASE("Q13d review line control service: the Modbus address limit checks the whole configured span") {
    LineRuntime rt;
    LineControlService svc(&rt);
    LineControlConfig cfg;
    QString strErr;
    // 20261015 ZJH 基址 65500：固定块放得下（65500 + 29 ≤ 65535），加上结果区（4 个 STRING，跨度 103）就超了
    REQUIRE(parseLineControlConfig(QJsonObject{{QStringLiteral("enabled"), true}, {QStringLiteral("channel"), channelJson(1)}, {QStringLiteral("base"), 65500},
                                               {QStringLiteral("results"), QJsonObject{{QStringLiteral("STRING"), 4}}}}, &cfg, &strErr));
    CHECK_FALSE(svc.start(cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("65535")));
    CHECK_FALSE(svc.active());
}
