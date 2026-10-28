// 20261018 ZJH Q13e-T3 IO 控制线服务（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R1、R4、R6、R7、§3、§5 第二条）。
// ① 机器级配置的解析：没文件 = 不启用；enabled 不是布尔、缺设备 / 输入 / 输出、Ready / Error 没接、一根命令输入都没接、准备配方没号位、
//    线号不是整数 / 小于 -1、号位超过 8 根、同一根线分给两个信号都点名拒；认不得的键、被钳的时间参数、号位没准备配方记警告。
// ② 起：没有插件宿主 / 品牌找不到拒；线号超出设备路数拒；起来后受 IO 控制、设备常驻，停了全部输出 0、设备关、撤受控。
// ③ 与方案 io.devices 用同一台设备（同品牌、设备名不分大小写）拒并点名；没起不核。
// ④ 端到端（产线运行时 + 结果汇集器 + 内存 IO）：单次运行 → Ready 落 → 结果到 → ResultState / OK / 结果线 → Ready 回；
//    没接换型管理器的准备配方 → Error 锁存 + 报原因；接管时 Ready 0、命令被拒（Error），交还后复位做成清 Error
#include <doctest/doctest.h>
#include "LineIoService.h"   // 被测
#include "LineResults.h"     // 结果汇集器
#include "LineRuntime.h"     // 产线运行时
#include "MemIo.h"           // 内存 IO 函数表
#include "RecipeManager.h"   // 20261018 ZJH Q13e 评审 B-I5：准备配方换号端到端
#include "Solution.h"        // 20261018 ZJH 同上：换型管理器按文件名造空方案

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QThread>

#include <functional>

using quartz::app::LineIoConfig;
using quartz::app::LineIoService;
using quartz::app::loadLineIoConfig;
using quartz::app::parseLineIoConfig;
using quartz::test::MemIoBoard;
using quartz::test::memIoFresh;
using quartz::test::memIoVTable;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineState;
using quartz::vision::LineSteps;
using quartz::vision::TakeOverOrigin;
using quartz::vision::ReleaseReason;

namespace {

// 20261018 ZJH 等条件成立，期间转事件循环（控制线的命令要投回本线程给运行时）
bool pumpWait(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(2);
    }
    return fn();
}

// 20261018 ZJH 一份好配置：输入 0 单次运行、1 准备配方、2–3 号位、4 复位；输出 0 Ready、1 Error、2 ResultState、3 OK、4 Result0
QJsonObject goodJson(const QString& strDevice) {
    return QJsonObject{
        {QStringLiteral("enabled"), true},
        {QStringLiteral("device"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Mem")}, {QStringLiteral("device"), strDevice}}},
        {QStringLiteral("pollMs"), 2},
        {QStringLiteral("readyLowMs"), 20},
        {QStringLiteral("inputs"), QJsonObject{{QStringLiteral("startSingleJob"), 0}, {QStringLiteral("prepareRecipe"), 1},
                                               {QStringLiteral("recipeBits"), QJsonArray{2, 3}}, {QStringLiteral("reset"), 4}}},
        {QStringLiteral("outputs"), QJsonObject{{QStringLiteral("ready"), 0}, {QStringLiteral("error"), 1}, {QStringLiteral("resultState"), 2},
                                                {QStringLiteral("ok"), 3}, {QStringLiteral("results"), QJsonArray{4}}}}};
}

// 20261018 ZJH 在 goodJson 上改一个段里的一个键（值为空 QJsonValue = 删掉这个键）
QJsonObject withKey(const QJsonObject& base, const QString& strSection, const QString& strKey, const QJsonValue& v) {
    QJsonObject o = base;
    if (strSection.isEmpty()) {
        if (v.isUndefined()) o.remove(strKey);
        else o.insert(strKey, v);
        return o;
    }
    QJsonObject sec = o.value(strSection).toObject();
    if (v.isUndefined()) sec.remove(strKey);
    else sec.insert(strKey, v);
    o.insert(strSection, sec);
    return o;
}

// 20261018 ZJH 假产线步骤：起停只改一个布尔；单次运行只出工位「甲」
struct MiniLine {
    bool bStarted = false;   // 20261018 ZJH 在跑
    int  nAssemble = 0;      // 20261018 ZJH Q13e 评审 A-M2：装配了几次（复位一定装配一次；核「排着的命令没交运行时」）
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString*) {
            ++nAssemble;   // 20261018 ZJH 记一次
            bStarted = false;
            return true;
        };
        s.fnStart = [this](bool, QString*) {
            bStarted = true;
            return true;
        };
        s.fnStop = [this] { bStarted = false; };
        s.fnRelease = [this] { bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [] { return true; };
        s.fnBusyAction = [] { return QString(); };
        s.fnQuiesce = [] {};
        s.fnJobStations = [] { return QStringList{QStringLiteral("甲")}; };
        s.fnSingleStart = [this](const QStringList&, QString*) {
            bStarted = true;
            return true;
        };
        s.fnSingleStop = [this] { bStarted = false; };
        return s;
    }
};

}   // namespace

TEST_CASE("Q13e-T3 line io config: missing file disables; bad enabled, device, inputs and outputs are named; Ready and Error are required") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    LineIoConfig cfg;
    QString strErr;
    // 20261018 ZJH 没文件：不启用、不报错（今天的行为）
    CHECK(loadLineIoConfig(tmp.path() + QStringLiteral("/none.json"), &cfg, &strErr));
    CHECK_FALSE(cfg.bEnabled);
    // 20261018 ZJH 坏 JSON：读不进
    {
        QFile f(tmp.path() + QStringLiteral("/bad.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{ not json");
    }
    CHECK_FALSE(loadLineIoConfig(tmp.path() + QStringLiteral("/bad.json"), &cfg, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20261018 ZJH 不启用：其余键不看
    CHECK(parseLineIoConfig(QJsonObject{{QStringLiteral("enabled"), false}, {QStringLiteral("inputs"), QStringLiteral("x")}}, &cfg, &strErr));
    CHECK_FALSE(cfg.bEnabled);
    // 20261018 ZJH 没写 enabled：不启用，记警告
    CHECK(parseLineIoConfig(QJsonObject{{QStringLiteral("pollMs"), 5}}, &cfg, &strErr));
    CHECK_FALSE(cfg.bEnabled);
    CHECK(cfg.lstWarnings.join(QLatin1Char('\n')).contains(QStringLiteral("enabled")));
    // 20261018 ZJH enabled 不是布尔
    CHECK_FALSE(parseLineIoConfig(QJsonObject{{QStringLiteral("enabled"), 1}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("enabled")));
    const QJsonObject good = goodJson(QStringLiteral("x"));
    // 20261018 ZJH 缺设备 / 品牌 / 设备名
    CHECK_FALSE(parseLineIoConfig(withKey(good, QString(), QStringLiteral("device"), QJsonValue::Undefined), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("device")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("device"), QStringLiteral("brand"), QString()), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("device.brand")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("device"), QStringLiteral("device"), QJsonValue::Undefined), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("device.device")));
    // 20261018 ZJH 缺输入 / 输出段
    CHECK_FALSE(parseLineIoConfig(withKey(good, QString(), QStringLiteral("inputs"), QJsonValue::Undefined), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("inputs")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QString(), QStringLiteral("outputs"), QJsonValue::Undefined), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("outputs")));
    // 20261018 ZJH Ready / Error 必配
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("outputs"), QStringLiteral("ready"), -1), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("outputs.ready")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("outputs"), QStringLiteral("error"), QJsonValue::Undefined), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("outputs.error")));
    // 20261018 ZJH 一根命令输入都没接（只有号位不算）
    QJsonObject noCmd = good;
    noCmd.insert(QStringLiteral("inputs"), QJsonObject{{QStringLiteral("recipeBits"), QJsonArray{2}}});
    CHECK_FALSE(parseLineIoConfig(noCmd, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("inputs")));
    // 20261018 ZJH 准备配方没号位
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("recipeBits"), QJsonValue::Undefined), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("recipeBits")));
    // 20261018 ZJH 好配置：线号、时间参数照写
    REQUIRE(parseLineIoConfig(good, &cfg, &strErr));
    CHECK(cfg.bEnabled);
    CHECK(cfg.strBrand == QStringLiteral("Mem"));
    CHECK(cfg.strDevice == QStringLiteral("x"));
    CHECK(cfg.map.nStartSingleJob == 0);
    CHECK(cfg.map.nPrepareRecipe == 1);
    CHECK(cfg.map.vecRecipeBits == QVector<int>{2, 3});
    CHECK(cfg.map.nReset == 4);
    CHECK(cfg.map.nStartContinuous == -1);   // 20261018 ZJH 没写 = 不接
    CHECK(cfg.map.nStop == -1);
    CHECK(cfg.map.nReady == 0);
    CHECK(cfg.map.nError == 1);
    CHECK(cfg.map.vecResults == QVector<int>{4});
    CHECK(cfg.map.nBusy == -1);
    CHECK(cfg.opt.nPollMs == 2);
    CHECK(cfg.opt.nReadyLowMs == 20);
    CHECK(cfg.opt.nDebounceMs == 0);
    CHECK(cfg.lstWarnings.isEmpty());
}

TEST_CASE("Q13e-T3 line io config: bad line numbers, too many recipe bits and a line given to two signals are refused; unknown keys and clamps warn") {
    LineIoConfig cfg;
    QString strErr;
    const QJsonObject good = goodJson(QStringLiteral("x"));
    // 20261018 ZJH 小于 -1、带小数、不是数
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("reset"), -2), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("inputs.reset")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("reset"), 1.5), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("inputs.reset")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("outputs"), QStringLiteral("ok"), QStringLiteral("3")), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("outputs.ok")));
    // 20261018 ZJH 号位：超过 8 根、里面有负数、不是数组
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("recipeBits"), QJsonArray{2, 3, 5, 6, 7, 8, 9, 10, 11}), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("8")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("recipeBits"), QJsonArray{-1}), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("recipeBits[0]")));
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("recipeBits"), 2), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("recipeBits")));
    // 20261018 ZJH 同一根输入分给两个信号：点名线号与两个信号
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("reset"), 0), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("startSingleJob")));
    CHECK(strErr.contains(QStringLiteral("reset")));
    // 20261018 ZJH 号位与命令输入撞号
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("recipeBits"), QJsonArray{2, 1}), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("recipeBits[1]")));
    // 20261018 ZJH 同一根输出分给两个信号（结果线与 Ready）
    CHECK_FALSE(parseLineIoConfig(withKey(good, QStringLiteral("outputs"), QStringLiteral("results"), QJsonArray{0}), &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("results[0]")));
    CHECK(strErr.contains(QStringLiteral("ready")));
    // 20261018 ZJH 输入与输出同号不算冲突（两套线号；好配置里 0–4 号输入输出本来就同号）；加一根不撞的输出照过
    CHECK(parseLineIoConfig(withKey(good, QStringLiteral("outputs"), QStringLiteral("busy"), 5), &cfg, &strErr));
    CHECK(cfg.map.nBusy == 5);
    // 20261018 ZJH 认不得的键、被钳的时间参数、类型不对的时间参数、号位没准备配方：照起、记警告
    QJsonObject warn = withKey(good, QStringLiteral("inputs"), QStringLiteral("startSingle"), 7);
    warn = withKey(warn, QString(), QStringLiteral("pollMs"), 0);
    warn = withKey(warn, QString(), QStringLiteral("readyLowMs"), QStringLiteral("x"));
    warn = withKey(warn, QString(), QStringLiteral("debounceMs"), 99999);
    warn = withKey(warn, QStringLiteral("inputs"), QStringLiteral("prepareRecipe"), -1);
    REQUIRE(parseLineIoConfig(warn, &cfg, &strErr));
    const QString strWarn = cfg.lstWarnings.join(QLatin1Char('\n'));   // 20261018 ZJH 全部警告
    CHECK(strWarn.contains(QStringLiteral("inputs.startSingle")));
    CHECK(strWarn.contains(QStringLiteral("pollMs")));
    CHECK(strWarn.contains(QStringLiteral("readyLowMs")));
    CHECK(strWarn.contains(QStringLiteral("debounceMs")));
    CHECK(strWarn.contains(QStringLiteral("recipeBits")));
    CHECK(cfg.opt.nPollMs == 2);
    CHECK(cfg.opt.nReadyLowMs == 50);
    CHECK(cfg.opt.nDebounceMs == 1000);
}

TEST_CASE("Q13e-T3 line io service: start needs a plugin for the brand and lines within the device; once up the line is IO-controlled and the device stays open until stop") {
    LineRuntime rt;   // 20261018 ZJH 没装步骤的运行时（这里只看受控与设备）
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    QString strErr;
    LineIoConfig cfg;
    REQUIRE(parseLineIoConfig(goodJson(QStringLiteral("lios-a")), &cfg, &strErr));
    // 20261018 ZJH 没有插件宿主、也没给函数表：拒并点名品牌
    {
        LineIoService svc(&rt, nullptr);
        CHECK_FALSE(svc.start(cfg, &strErr));
        CHECK(strErr.contains(QStringLiteral("Mem")));
        CHECK_FALSE(svc.active());
        CHECK_FALSE(rt.remoteControlled());
    }
    // 20261018 ZJH 设备只有 4 出：Result0 在 4 号线，超出
    MemIoBoard& board = memIoFresh("lios-a", 8, 4);
    {
        LineIoService svc(&rt, nullptr);
        svc.setVTableForTest(memIoVTable());
        CHECK_FALSE(svc.start(cfg, &strErr));
        CHECK(strErr.contains(QStringLiteral("outputs.results[0]")));
        CHECK(board.nOpenHandles == 0);   // 20261018 ZJH 拒了就关
    }
    // 20261018 ZJH 设备只有 4 入：复位在 4 号线，超出
    memIoFresh("lios-a", 4, 8);
    {
        LineIoService svc(&rt, nullptr);
        svc.setVTableForTest(memIoVTable());
        CHECK_FALSE(svc.start(cfg, &strErr));
        CHECK(strErr.contains(QStringLiteral("inputs.reset")));
    }
    // 20261018 ZJH 打不开
    {
        MemIoBoard& b = memIoFresh("lios-a");
        {
            std::lock_guard<std::mutex> lock(b.mutex);
            b.bFailOpen = true;
        }
        LineIoService svc(&rt, nullptr);
        svc.setVTableForTest(memIoVTable());
        CHECK_FALSE(svc.start(cfg, &strErr));
        CHECK(strErr.contains(QStringLiteral("mem open failed")));
    }
    // 20261018 ZJH 起来：受 IO 控制、设备开着；停了：全部输出 0、设备关、撤受控
    MemIoBoard& good = memIoFresh("lios-a");
    LineIoService svc(&rt, nullptr);
    svc.setVTableForTest(memIoVTable());
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    CHECK(svc.active());
    CHECK(rt.remoteControlledBy(LineSource::Io));
    CHECK(rt.remoteSourcesText() == QStringLiteral("IO"));
    CHECK(svc.summary().contains(QStringLiteral("lios-a")));
    CHECK(good.nOpenHandles == 1);
    CHECK_FALSE(svc.start(cfg, &strErr));   // 20261018 ZJH 已在跑
    good.setInput(0, false);
    REQUIRE(pumpWait([&] { return svc.linkOk(); }, 2000));
    svc.stop();
    CHECK_FALSE(svc.active());
    CHECK_FALSE(rt.remoteControlled());
    CHECK(good.nOpenHandles == 0);
    for (int nLine = 0; nLine < 5; ++nLine) {
        CAPTURE(nLine);
        CHECK(good.output(nLine) == 0);
    }
    svc.stop();   // 20261018 ZJH 幂等
}

TEST_CASE("Q13e-T3 line io service: a solution IO device that is the control line's device is refused by name; not checked when not running") {
    LineRuntime rt;
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    memIoFresh("lios-b");
    LineIoService svc(&rt, nullptr);
    svc.setVTableForTest(memIoVTable());
    const QJsonObject solIo{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Mem")},
                                                                                                         {QStringLiteral("device"), QStringLiteral("LIOS-B")}}}}}};
    QString strErr;
    CHECK(svc.checkIoConflict(solIo, &strErr));   // 20261018 ZJH 没起：不核
    LineIoConfig cfg;
    REQUIRE(parseLineIoConfig(goodJson(QStringLiteral("lios-b")), &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    // 20261018 ZJH 同品牌、设备名只差大小写：同一台
    CHECK_FALSE(svc.checkIoConflict(solIo, &strErr));
    CHECK(strErr.contains(QStringLiteral("IO1")));
    CHECK(strErr.contains(QStringLiteral("lios-b")));
    // 20261018 ZJH 别的设备名 / 别的品牌：不冲突
    const QJsonObject other{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Mem")}, {QStringLiteral("device"), QStringLiteral("other")}}},
                                                                    {QStringLiteral("IO2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), QStringLiteral("lios-b")}}}}}};
    CHECK(svc.checkIoConflict(other, &strErr));
    CHECK(svc.checkIoConflict(QJsonObject{}, &strErr));
    svc.stop();
    CHECK(svc.checkIoConflict(solIo, &strErr));
}

TEST_CASE("Q13e-T3 line io service: end to end single job, a refused prepare latches Error, a takeover holds Ready low and refuses IO commands") {
    quartz::vision::LineResultHub hub;   // 20261018 ZJH 汇集器（最先建、最后死）
    MiniLine line;                       // 20261018 ZJH 假产线步骤
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setResultHub(&hub);
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    REQUIRE(rt.boot(false, nullptr));    // 20261018 ZJH 开机到就绪
    // 20261018 ZJH 结果区清单：甲.判.ok（BOOL#0）
    quartz::vision::ExposeItem it;
    it.eKind = quartz::vision::ExposeKind::Result;
    it.strStation = QStringLiteral("甲");
    it.strNode = QStringLiteral("判");
    it.strRef = QStringLiteral("ok");
    it.strName = QStringLiteral("合格");
    it.eType = quartz::vision::ExposeType::Bool;
    it.nSlot = 0;
    hub.setLayout({it});
    MemIoBoard& board = memIoFresh("lios-c");
    LineIoService svc(&rt, nullptr);
    svc.setVTableForTest(memIoVTable());
    svc.setResultHub(&hub);
    QStringList lstFailed;   // 20261018 ZJH 没做成的命令
    QObject::connect(&svc, &LineIoService::commandFailed, &svc, [&lstFailed](const QString& s) { lstFailed << s; });
    LineIoConfig cfg;
    QString strErr;
    REQUIRE(parseLineIoConfig(goodJson(QStringLiteral("lios-c")), &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    const auto out = [&board](int nLine) { return board.output(nLine); };
    REQUIRE(pumpWait([&] { return out(0) == 1; }, 3000));   // 20261018 ZJH Ready 1
    CHECK(out(1) == 0);                                      // 20261018 ZJH Error 0
    // 20261018 ZJH 单次运行：Ready 落、进 72；PLC 看到 Ready 落就清掉输入（照 MERLIC）
    board.setInput(0, true);
    REQUIRE(pumpWait([&] { return rt.state() == LineState::SingleExecution; }, 3000));
    // 20261018 ZJH Q13e 变异 S21：推给控制线的状态带着这一单的作业号（别的来源连发单次运行时，控制线靠它认出新的一单）
    CHECK(rt.runningJobId() != 0);
    CHECK(svc.controlForTest()->statusForTest().nJobId == rt.runningJobId());
    REQUIRE(pumpWait([&] { return out(0) == 0; }, 3000));
    board.setInput(0, false);
    // 20261018 ZJH 参与工位出记录：汇集器出结果 → 运行时回就绪 → 结果线、ResultState、OK 先写好，Ready 才回 1
    quartz::vision::RunRecord rec;
    rec.strStation = QStringLiteral("甲");
    rec.bHasFrame = true;
    rec.bOk = true;
    quartz::vision::ExposedValue v;
    v.strNode = QStringLiteral("判");
    v.strRef = QStringLiteral("ok");
    v.eType = quartz::vision::ExposeType::Bool;
    v.value = true;
    v.nFlags = quartz::vision::exposeflag::kValid | quartz::vision::exposeflag::kComputed;
    rec.vecExposed = {v};
    hub.onRecord(rec);
    REQUIRE(pumpWait([&] { return out(0) == 1; }, 3000));
    CHECK(rt.state() == LineState::Ready);
    CHECK(out(2) == 1);   // 20261018 ZJH ResultState
    CHECK(out(3) == 1);   // 20261018 ZJH OK
    CHECK(out(4) == 1);   // 20261018 ZJH Result0 = BOOL#0
    CHECK(lstFailed.isEmpty());
    // 20261018 ZJH 准备 1 号配方：本例没接换型管理器 → 运行时拒 → Error 锁存、报原因
    board.setInput(2, true);
    board.setInput(1, true);
    REQUIRE(pumpWait([&] { return out(1) == 1; }, 3000));
    REQUIRE(pumpWait([&] { return !lstFailed.isEmpty(); }, 3000));
    CHECK(lstFailed.first().contains(QStringLiteral("准备配方")));
    board.setInput(1, false);
    board.setInput(2, false);
    // 20261018 ZJH 接管：Ready 0、结果线清零；IO 的复位被拒（Error 照锁）
    REQUIRE(rt.takeOver(QStringLiteral("eng"), TakeOverOrigin::Manual, &strErr));
    REQUIRE(pumpWait([&] { return out(0) == 0 && out(2) == 0 && out(4) == 0; }, 3000));
    board.setInput(4, true);
    REQUIRE(pumpWait([&] { return lstFailed.size() >= 2; }, 3000));
    CHECK(lstFailed.last().contains(QStringLiteral("IO 命令不执行")));
    CHECK(out(1) == 1);
    board.setInput(4, false);
    // 20261018 ZJH 交还：复位做成 → Error 清、Ready 回 1
    rt.release(ReleaseReason::Manual);
    REQUIRE(pumpWait([&] { return out(0) == 1; }, 3000));
    QThread::msleep(20);   // 20261018 ZJH 让轮询线程看到复位回 0（沿要从 0 起）
    board.setInput(4, true);
    REQUIRE(pumpWait([&] { return out(1) == 0 && out(0) == 1; }, 3000));
    CHECK(rt.state() == LineState::Ready);
    CHECK(lstFailed.size() == 2);
    board.setInput(4, false);
    svc.stop();
    CHECK(out(0) == 0);
    CHECK_FALSE(rt.remoteControlled());
}

// =====================================================================================
// 20261018 ZJH Q13e 评审修正（review-a / review-b）：配置的边与警告、品牌口径、断线监视、停了之后排着的命令、准备配方换号端到端、界面复位不清锁存
// =====================================================================================
namespace {

// 20261018 ZJH 方案库夹具（同 TestLineRuntime 的 RecipeRig）：临时目录里写几份配方，换型管理器扫过、按文件名造空方案
struct IoRecipeRig {
    QTemporaryDir dir;                                     // 20261018 ZJH 方案目录
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("a"));
    std::unique_ptr<quartz::vision::RecipeManager> pMgr;   // 20261018 ZJH 换型管理器
    explicit IoRecipeRig(const QStringList& lstNames) {
        REQUIRE(dir.isValid());
        for (const QString& strName : lstNames) {
            QFile f(dir.path() + QLatin1Char('/') + strName + QStringLiteral(".json"));
            REQUIRE(f.open(QIODevice::WriteOnly));
            f.write(QStringLiteral("{\"name\":\"%1\",\"stations\":[]}").arg(strName).toUtf8());
        }
        pMgr = std::make_unique<quartz::vision::RecipeManager>(sol, dir.path() + QStringLiteral("/a.json"));
        pMgr->setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
            *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
            return true;
        });
    }
};

}   // namespace

TEST_CASE("Q13e review line io config: integer-only periods, exact edges, unknown keys in every section, a single command input is enough") {
    LineIoConfig cfg;
    QString strErr;
    const QJsonObject good = goodJson(QStringLiteral("x"));
    // 20261018 ZJH A-M6 / B-M2：小数的时间参数用缺省并说出来（原来静默当 0）
    QJsonObject frac = withKey(good, QString(), QStringLiteral("readyLowMs"), 49.5);
    frac = withKey(frac, QString(), QStringLiteral("pollMs"), 10.5);
    REQUIRE(parseLineIoConfig(frac, &cfg, &strErr));
    CHECK(cfg.opt.nReadyLowMs == 50);
    CHECK(cfg.opt.nPollMs == 10);
    QString strWarn = cfg.lstWarnings.join(QLatin1Char('\n'));
    CHECK(strWarn.contains(QStringLiteral("readyLowMs")));
    CHECK(strWarn.contains(QStringLiteral("pollMs")));
    // 20261018 ZJH S16：上限钳
    QJsonObject big = withKey(good, QString(), QStringLiteral("pollMs"), 5000);
    big = withKey(big, QString(), QStringLiteral("readyLowMs"), 99999);
    big = withKey(big, QString(), QStringLiteral("debounceMs"), 1001);
    REQUIRE(parseLineIoConfig(big, &cfg, &strErr));
    CHECK(cfg.opt.nPollMs == 1000);
    CHECK(cfg.opt.nReadyLowMs == 5000);
    CHECK(cfg.opt.nDebounceMs == 1000);
    // 20261018 ZJH S15：正好 8 根号位能起
    REQUIRE(parseLineIoConfig(withKey(good, QStringLiteral("inputs"), QStringLiteral("recipeBits"), QJsonArray{2, 3, 5, 6, 7, 8, 9, 10}), &cfg, &strErr));
    CHECK(cfg.map.vecRecipeBits.size() == 8);
    // 20261018 ZJH S14：只接一根命令输入也行（每一根各试一次）
    for (const char* sz : {"startSingleJob", "prepareRecipe", "reset", "startContinuous", "stop"}) {
        CAPTURE(sz);
        QJsonObject one = good;
        QJsonObject in{{QString::fromLatin1(sz), 0}};
        if (QString::fromLatin1(sz) == QStringLiteral("prepareRecipe")) in.insert(QStringLiteral("recipeBits"), QJsonArray{1});
        one.insert(QStringLiteral("inputs"), in);
        CHECK(parseLineIoConfig(one, &cfg, &strErr));
    }
    // 20261018 ZJH S13：顶层、device、outputs 里认不得的键都说
    QJsonObject unk = withKey(good, QString(), QStringLiteral("poll"), 5);
    unk = withKey(unk, QStringLiteral("device"), QStringLiteral("brnad"), QStringLiteral("x"));
    unk = withKey(unk, QStringLiteral("outputs"), QStringLiteral("redy"), 9);
    REQUIRE(parseLineIoConfig(unk, &cfg, &strErr));
    strWarn = cfg.lstWarnings.join(QLatin1Char('\n'));
    CHECK(strWarn.contains(QStringLiteral("「poll」")));
    CHECK(strWarn.contains(QStringLiteral("device.brnad")));
    CHECK(strWarn.contains(QStringLiteral("outputs.redy")));
}

TEST_CASE("Q13e review line io service: the brand compares case-sensitively like the plugin host (S9); the link monitor reports a loss once after the threshold and a recovery (S17)") {
    LineRuntime rt;
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    MemIoBoard& board = memIoFresh("lios-d");
    LineIoService svc(&rt, nullptr);
    svc.setVTableForTest(memIoVTable());
    LineIoConfig cfg;
    QString strErr;
    REQUIRE(parseLineIoConfig(goodJson(QStringLiteral("lios-d")), &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    // 20261018 ZJH 品牌只差大小写：插件宿主认成两个品牌，不算同一台
    const QJsonObject other{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("mem")},
                                                                                                         {QStringLiteral("device"), QStringLiteral("lios-d")}}}}}};
    CHECK(svc.checkIoConflict(other, &strErr));
    // 20261018 ZJH 断线监视：阈值缩成 50 ms、手动走拍
    int nLost = 0;      // 20261018 ZJH 报了几次断线
    int nRestored = 0;  // 20261018 ZJH 报了几次恢复
    QObject::connect(&svc, &LineIoService::linkLost, &svc, [&nLost](const QString&) { ++nLost; });
    QObject::connect(&svc, &LineIoService::linkRestored, &svc, [&nRestored] { ++nRestored; });
    svc.setLinkLostMsForTest(50);
    REQUIRE(pumpWait([&] { return svc.linkOk(); }, 2000));
    {
        std::lock_guard<std::mutex> lock(board.mutex);
        board.bFailRead = true;
    }
    REQUIRE(pumpWait([&] { return !svc.linkOk(); }, 2000));
    svc.linkTickForTest();          // 20261018 ZJH 开始计
    CHECK(nLost == 0);
    QThread::msleep(80);
    svc.linkTickForTest();          // 20261018 ZJH 过了阈值：报一次
    svc.linkTickForTest();          // 20261018 ZJH 不重报
    CHECK(nLost == 1);
    {
        std::lock_guard<std::mutex> lock(board.mutex);
        board.bFailRead = false;
    }
    REQUIRE(pumpWait([&] { return svc.linkOk(); }, 2000));
    svc.linkTickForTest();
    CHECK(nRestored == 1);
    svc.stop();
}

TEST_CASE("Q13e review line io service: a command queued before a stop and restart is refused, not run (A-M2)") {
    quartz::vision::LineResultHub hub;
    MiniLine line;
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setResultHub(&hub);
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    REQUIRE(rt.boot(false, nullptr));
    MemIoBoard& board = memIoFresh("lios-e");
    LineIoService svc(&rt, nullptr);
    svc.setVTableForTest(memIoVTable());
    LineIoConfig cfg;
    QString strErr;
    REQUIRE(parseLineIoConfig(goodJson(QStringLiteral("lios-e")), &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    REQUIRE(pumpWait([&] { return board.output(0) == 1; }, 3000));   // 20261018 ZJH Ready 1
    board.setInput(4, true);                                           // 20261018 ZJH 复位：命令投到界面线程（不转事件循环，它排着）
    QElapsedTimer t;
    t.start();
    while (!(svc.controlForTest() && svc.controlForTest()->commandInFlight()) && t.elapsed() < 3000) QThread::msleep(2);
    REQUIRE(svc.controlForTest()->commandInFlight());
    const int nAsm0 = line.nAssemble;   // 20261018 ZJH 复位会装配一次
    svc.stop();
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());   // 20261018 ZJH 重起（新的一代）
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);      // 20261018 ZJH 排着的那条现在才到界面线程
    CHECK(line.nAssemble == nAsm0);                                   // 20261018 ZJH 没交给运行时
    board.setInput(4, false);
    svc.stop();
}

TEST_CASE("Q13e review line io service: prepare recipe over IO switches the recipe end to end, and a UI reset does not clear a latched IO error (B-I5 / B-I1)") {
    quartz::vision::LineResultHub hub;
    MiniLine line;
    LineRuntime rt;
    rt.setSteps(line.steps());
    rt.setResultHub(&hub);
    rt.setAuditFn([](const QString&, const QString&, const QString&, const QString&) {});
    IoRecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    REQUIRE(rt.boot(false, nullptr));
    REQUIRE(rt.preparedRecipeNo() == 1);
    MemIoBoard& board = memIoFresh("lios-f");
    LineIoService svc(&rt, nullptr);
    svc.setVTableForTest(memIoVTable());
    LineIoConfig cfg;
    QString strErr;
    REQUIRE(parseLineIoConfig(goodJson(QStringLiteral("lios-f")), &cfg, &strErr));
    REQUIRE_MESSAGE(svc.start(cfg, &strErr), strErr.toStdString());
    const auto out = [&board](int nLine) { return board.output(nLine); };
    REQUIRE(pumpWait([&] { return out(0) == 1; }, 3000));
    // 20261018 ZJH 号位 2 = Bit1（输入 3）→ 准备配方：换到 2 号、Ready 回 1、Error 0
    board.setInput(3, true);
    board.setInput(1, true);
    REQUIRE(pumpWait([&] { return rt.preparedRecipeNo() == 2; }, 3000));
    board.setInput(1, false);
    board.setInput(3, false);
    REQUIRE(pumpWait([&] { return out(0) == 1 && !svc.controlForTest()->commandInFlight(); }, 3000));
    CHECK(out(1) == 0);
    // 20261018 ZJH 准备一个不存在的号（3 = Bit0 + Bit1）：没换成、Error 锁存
    QThread::msleep(30);
    board.setInput(2, true);
    board.setInput(3, true);
    board.setInput(1, true);
    REQUIRE(pumpWait([&] { return out(1) == 1; }, 3000));
    board.setInput(1, false);
    board.setInput(2, false);
    board.setInput(3, false);
    CHECK(rt.preparedRecipeNo() == 2);
    // 20261018 ZJH 界面复位（接管 → 复位 → 交还）：锁存不清——要再下一条做得成的 IO 命令
    REQUIRE(rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strErr));
    bool bDone = false;
    rt.submit(quartz::vision::LineCommand::Reset, quartz::vision::LineCaller{LineSource::Ui, QStringLiteral("eng")}, quartz::vision::LineArgs{},
              [&bDone](const quartz::vision::LineResult&) { bDone = true; });
    REQUIRE(pumpWait([&] { return bDone; }, 3000));
    rt.release(ReleaseReason::Manual);
    REQUIRE(pumpWait([&] { return out(0) == 1; }, 3000));
    CHECK(out(1) == 1);
    CHECK(svc.controlForTest()->errorLatched());
    QThread::msleep(30);
    board.setInput(4, true);                    // 20261018 ZJH IO 复位做成：清
    REQUIRE(pumpWait([&] { return out(1) == 0 && out(0) == 1; }, 3000));
    board.setInput(4, false);
    svc.stop();
}
