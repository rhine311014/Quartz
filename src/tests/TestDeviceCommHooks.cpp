// 20261020 ZJH Q15b-P1 设备窗口「通讯」页钩子的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md R2 / R5 / R6 / R9 / R10 / R11，取舍 B-d / B-g / B-h）：
// 真宿主 + 假通讯插件 DLL（testroot/plugins/comm）：转换、添加取缺省并存盘、改参数存收拾过的并只审计改了的键（密码打码）、运行中改 = 重起、
// 启停改开机启动并存盘、起不来照记开机启动、删除、插件没加载的实例参数不动、内置条目、校验转换；
// 20261020 ZJH 评审修正：按新参数再起不来 / 存盘没成照样存盘审计并交回原因、取声明崩了不加不改、声明读不出参数不动、配置读坏的提示、起不来的实例停止清开机启动
#include <doctest/doctest.h>
#include "CommPluginHost.h"
#include "DeviceCommHooks.h"   // 被测
#include "Logger.h"            // 审计收进内存

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QLibrary>
#include <QMutex>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <memory>

using namespace quartz::app;   // 20261020 ZJH 钩子与宿主在应用层

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 假通讯插件的目录
QString commDir() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/comm");
}

// 20261020 ZJH 审计收进内存（同 TestDeviceMotionHooks 的写法）
struct CommAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    CommAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_commhooks_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~CommAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261020 ZJH 含 strKey 的审计行
    QStringList lines(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

// 20261020 ZJH 一套：临时配置 + 宿主（不接运行时）+ 钩子
struct HooksRig {
    QTemporaryDir   dir;    // 20261020 ZJH 配置目录
    CommPluginHost  host{nullptr, nullptr};
    quartz::ui::CommHooks hooks;
    QString         strCfg;  // 20261020 ZJH 配置文件
    quartz::ui::LineControlInfo lineInfo;   // 20261020 ZJH 内置条目的来源（用例可改）

    explicit HooksRig(const QByteArray& baInitialConfig = QByteArray()) {
        REQUIRE(dir.isValid());
        strCfg = dir.filePath(QStringLiteral("comm_plugins.json"));
        // 20261020 ZJH 给了初始配置就先写盘
        if (!baInitialConfig.isEmpty()) {
            QFile f(strCfg);
            REQUIRE(f.open(QIODevice::WriteOnly));
            f.write(baInitialConfig);
        }
        host.loadAll(commDir());
        QString strErr;
        REQUIRE(host.loadConfig(strCfg, &strErr));
        installCommHooks(&hooks, &host, [this] { return lineInfo; }, commDir());
    }
    ~HooksRig() { host.stopAll(); }
    // 20261020 ZJH 读回配置文件里的实例
    CommPluginsConfig saved() {
        CommPluginsConfig cfg;
        QString strErr;
        REQUIRE(loadCommPluginsConfig(strCfg, &cfg, &strErr));
        return cfg;
    }
    // 20261020 ZJH Q15b 变异 K18 / K19：读回配置里的第 i 个实例——先 REQUIRE 个数（直接下标越界在 Debug 版弹 Qt 断言框、用例挂死）
    CommInstanceConfig savedAt(qsizetype i) {
        const CommPluginsConfig cfg = saved();
        REQUIRE(cfg.vecInstances.size() > i);
        return cfg.vecInstances[i];
    }
    // 20261020 ZJH 按编号找界面侧实例
    quartz::ui::CommUiInstance inst(int nId) {
        for (const quartz::ui::CommUiInstance& i : hooks.fnInstances()) {
            if (i.nId == nId) return i;
        }
        FAIL("no instance");
        return quartz::ui::CommUiInstance{};
    }
};

// 20261020 ZJH 界面变体插件给用例的导出：实例收到的配置原文
QByteArray fakeUiConfig(const char* szName) {
    using ConfigFn = int (*)(const char*, char*, int);
    static QLibrary s_lib(commDir() + QStringLiteral("/quartz_comm_fakeui.dll"));   // 20261020 ZJH 不 unload
    REQUIRE(s_lib.load());
    const auto fn = reinterpret_cast<ConfigFn>(s_lib.resolve("fakeCommConfig"));
    REQUIRE(fn);
    const int nNeed = fn(szName, nullptr, 0);
    if (nNeed <= 0) return QByteArray();
    QByteArray buf(nNeed, '\0');
    fn(szName, buf.data(), nNeed);
    return QByteArray(buf.constData());
}

}   // namespace

TEST_CASE("Q15b-P1 comm hooks: plugins and parameter specs are converted; adding takes the declared defaults, monitor access, saves and audits") {
    CommAuditCapture audit;
    HooksRig rig;
    const QVector<quartz::ui::CommUiPlugin> plugins = rig.hooks.fnPlugins();
    const auto itUi = std::find_if(plugins.cbegin(), plugins.cend(), [](const quartz::ui::CommUiPlugin& p) { return p.strName == QStringLiteral("fakeui"); });
    REQUIRE(itUi != plugins.cend());
    CHECK(itUi->bLoaded);
    CHECK(itUi->strVersion == QStringLiteral("0.9.1"));
    CHECK(itUi->nCapabilities == (quartz::ui::kCommUiMonitor | quartz::ui::kCommUiControl));
    CHECK(std::any_of(plugins.cbegin(), plugins.cend(), [](const quartz::ui::CommUiPlugin& p) { return !p.bLoaded && !p.strReason.isEmpty(); }));   // 20261020 ZJH 没加载的也列（带原因）
    // 20261020 ZJH 参数声明
    const QVector<quartz::ui::CommUiParamSpec> specs = rig.hooks.fnParamSpecs(QStringLiteral("fakeui"));
    REQUIRE(specs.size() == 8);
    CHECK(specs[0].strKey == QStringLiteral("host"));
    CHECK(specs[0].strWidget.isEmpty());   // 20261020 ZJH Q15f 评审 B-I3：没写控件提示 = 普通输入框
    CHECK(specs[7].strWidget == QStringLiteral("directory"));   // 20261020 ZJH 写了 directory：带到界面
    CHECK(specs[0].strCategory == QStringLiteral("Connection"));
    CHECK(specs[0].strHint == QStringLiteral("broker address"));
    CHECK(specs[1].eType == quartz::ui::CommUiParamType::Int);
    CHECK(specs[1].bHasMax);
    CHECK(specs[1].dMax == 65535.0);
    CHECK(specs[4].eType == quartz::ui::CommUiParamType::Password);
    CHECK(specs[5].eType == quartz::ui::CommUiParamType::Enum);
    REQUIRE(specs[5].vecItems.size() == 3);
    CHECK(specs[5].vecItems[2].strTitle == QStringLiteral("exactly once"));
    CHECK(specs[6].eType == quartz::ui::CommUiParamType::Real);
    CHECK(specs[6].strSuffix == QStringLiteral("Hz"));
    CHECK(specs[6].dStep == 0.5);
    // 20261020 ZJH 添加：参数取缺省、监视、不起、开机不起；存盘；审计
    QString strErr;
    const int nId = rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr);
    REQUIRE(nId == 1);
    const quartz::ui::CommUiInstance i = rig.inst(1);
    CHECK(i.strName == QStringLiteral("fakeui 1"));
    CHECK(i.nAccess == quartz::ui::kCommUiMonitor);
    CHECK_FALSE(i.bEnabled);
    CHECK(i.eState == quartz::ui::CommUiState::Stopped);
    CHECK(i.objParams.value(QStringLiteral("host")).toString() == QStringLiteral("localhost"));
    CHECK(i.objParams.value(QStringLiteral("port")).toInt() == 1883);
    CHECK(i.objParams.value(QStringLiteral("qos")).toInt() == 1);
    CHECK(i.objParams.size() == 8);   // 20261020 ZJH Q15f 评审 B-I3：fakeui 多了 logDir（带选目录提示）
    const CommPluginsConfig saved = rig.saved();
    REQUIRE(saved.vecInstances.size() == 1);
    CHECK(saved.vecInstances[0].objParams.value(QStringLiteral("rate")).toDouble() == 0.5);
    CHECK(audit.lines(QStringLiteral("通讯实例添加")).size() == 1);
    CHECK(audit.lines(QStringLiteral("通讯实例添加")).first().contains(QStringLiteral("fakeui 1（fakeui #1）")));
    // 20261020 ZJH 没加载的插件不让加
    CHECK(rig.hooks.fnAdd(QStringLiteral("nope"), &strErr) == 0);
    CHECK(strErr.contains(QStringLiteral("nope")));
    CHECK(rig.hooks.fnInstances().size() == 1);
}

TEST_CASE("Q15b-P1 comm hooks: updating saves the tidied params, audits only changed keys with passwords masked, and keeps the boot flag") {
    CommAuditCapture audit;
    HooksRig rig;
    QString strErr;
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr) == 1);
    quartz::ui::CommUiInstance u = rig.inst(1);
    u.strName = QStringLiteral("产线 MQTT");
    u.nAccess = quartz::ui::kCommUiMonitor | quartz::ui::kCommUiControl;
    u.bEnabled = true;   // 20261020 ZJH 开机启动只由启停改：这里改了也不算
    u.objParams.insert(QStringLiteral("host"), QStringLiteral("broker"));
    u.objParams.insert(QStringLiteral("password"), QStringLiteral("s3cret"));
    u.objParams.insert(QStringLiteral("port"), 99999);
    u.objParams.insert(QStringLiteral("junk"), 1);
    REQUIRE(rig.hooks.fnUpdate(u, &strErr));
    const CommPluginsConfig saved = rig.saved();
    REQUIRE(saved.vecInstances.size() == 1);
    const CommInstanceConfig& c = saved.vecInstances[0];
    CHECK(c.strName == QStringLiteral("产线 MQTT"));
    CHECK(c.nAccess == kCommAccessBoth);
    CHECK_FALSE(c.bEnabled);
    CHECK(c.objParams.value(QStringLiteral("port")).toInt() == 65535);   // 20261020 ZJH 存收拾过的（取舍 B-g）
    CHECK_FALSE(c.objParams.contains(QStringLiteral("junk")));
    CHECK(c.objParams.value(QStringLiteral("host")).toString() == QStringLiteral("broker"));
    const QStringList lstParams = audit.lines(QStringLiteral("通讯实例改参数"));
    REQUIRE(lstParams.size() == 1);
    CHECK(lstParams.first().contains(QStringLiteral("host：localhost → broker")));
    CHECK(lstParams.first().contains(QStringLiteral("password：**** → ****")));
    CHECK(lstParams.first().contains(QStringLiteral("port：1883 → 65535")));
    CHECK_FALSE(lstParams.first().contains(QStringLiteral("s3cret")));   // 20261020 ZJH 取舍 B-h
    CHECK_FALSE(lstParams.first().contains(QStringLiteral("qos")));      // 20261020 ZJH 没改的不记
    const QStringList lstSet = audit.lines(QStringLiteral("通讯实例改设置"));
    REQUIRE(lstSet.size() == 1);
    CHECK(lstSet.first().contains(QStringLiteral("名称：fakeui 1 → 产线 MQTT")));
    CHECK(lstSet.first().contains(QStringLiteral("访问等级：monitor → both")));
    // 20261020 ZJH 什么都没改：不审计
    REQUIRE(rig.hooks.fnUpdate(rig.inst(1), &strErr));
    CHECK(audit.lines(QStringLiteral("通讯实例改参数")).size() == 1);
    CHECK(audit.lines(QStringLiteral("通讯实例改设置")).size() == 1);
    // 20261020 ZJH 宿主拒（与别的实例重名）：不存、不审计
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr) == 2);
    quartz::ui::CommUiInstance u2 = rig.inst(2);
    u2.strName = QStringLiteral("产线 mqtt");
    CHECK_FALSE(rig.hooks.fnUpdate(u2, &strErr));
    CHECK(strErr.contains(QStringLiteral("产线 mqtt")));
    CHECK(rig.savedAt(1).strName == QStringLiteral("fakeui 2"));
    CHECK_FALSE(rig.hooks.fnUpdate(quartz::ui::CommUiInstance{}, &strErr));   // 20261020 ZJH 没有这个编号
}

TEST_CASE("Q15b-P1 comm hooks: start and stop set the boot flag and save; a running instance restarts with new params; a failed start still records the boot flag") {
    CommAuditCapture audit;
    HooksRig rig;
    QString strErr;
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr) == 1);
    quartz::ui::CommUiInstance u = rig.inst(1);
    u.strName = QStringLiteral("uihooks");
    REQUIRE(rig.hooks.fnUpdate(u, &strErr));
    REQUIRE(rig.hooks.fnStart(1, &strErr));
    CHECK(rig.inst(1).eState == quartz::ui::CommUiState::Running);
    CHECK(rig.inst(1).bEnabled);
    CHECK(rig.savedAt(0).bEnabled);   // 20261020 ZJH 取舍 B-d：开机也起
    CHECK(audit.lines(QStringLiteral("通讯实例启动")).first().contains(QStringLiteral("运行中")));
    // 20261020 ZJH 运行中改参数：宿主停 → 改 → 再起，插件收到新参数；开机启动不变
    u = rig.inst(1);
    u.objParams.insert(QStringLiteral("rate"), 2.5);
    REQUIRE(rig.hooks.fnUpdate(u, &strErr));
    CHECK(rig.inst(1).eState == quartz::ui::CommUiState::Running);
    CHECK(QJsonDocument::fromJson(fakeUiConfig("uihooks")).object().value(QStringLiteral("params")).toObject().value(QStringLiteral("rate")).toDouble() == 2.5);
    CHECK(rig.savedAt(0).bEnabled);
    // 20261020 ZJH 停：开机不起、存盘、审计
    REQUIRE(rig.hooks.fnStop(1, &strErr));
    CHECK(rig.inst(1).eState == quartz::ui::CommUiState::Stopped);
    CHECK_FALSE(rig.savedAt(0).bEnabled);
    CHECK(audit.lines(QStringLiteral("通讯实例停止")).size() == 1);
    CHECK_FALSE(rig.hooks.fnStart(9, &strErr));
    CHECK_FALSE(rig.hooks.fnStop(9, &strErr));
    // 20261020 ZJH 起不来（普通假插件的 failStart）：返回原因，但照记开机启动（多半是对端暂时不在）
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fake"), &strErr) == 2);
    quartz::ui::CommUiInstance f = rig.inst(2);
    f.objParams.insert(QStringLiteral("failStart"), true);
    REQUIRE(rig.hooks.fnUpdate(f, &strErr));
    CHECK_FALSE(rig.hooks.fnStart(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("fail requested")));
    CHECK(rig.savedAt(1).bEnabled);
    CHECK(audit.lines(QStringLiteral("通讯实例启动")).last().contains(QStringLiteral("起不来")));
}

TEST_CASE("Q15b-P1 comm hooks: removing saves and audits; an instance of a missing plugin keeps its params; built-ins and validation are converted") {
    CommAuditCapture audit;
    HooksRig rig(QByteArray(R"({"instances": [{"id": 4, "plugin": "gone", "name": "old", "params": {"a": 1}}]})"));
    QString strErr;
    quartz::ui::CommUiInstance g = rig.inst(4);
    CHECK(g.bPluginMissing);
    g.strName = QStringLiteral("old2");
    g.objParams.insert(QStringLiteral("a"), 2);
    REQUIRE(rig.hooks.fnUpdate(g, &strErr));
    CHECK(rig.savedAt(0).strName == QStringLiteral("old2"));
    CHECK(rig.savedAt(0).objParams.value(QStringLiteral("a")).toInt() == 1);   // 20261020 ZJH 插件没加载：参数不动
    REQUIRE(rig.hooks.fnRemove(4, &strErr));
    CHECK(rig.saved().vecInstances.isEmpty());
    CHECK(audit.lines(QStringLiteral("通讯实例删除")).size() == 1);
    CHECK_FALSE(rig.hooks.fnRemove(4, &strErr));
    // 20261020 ZJH 内置条目
    rig.lineInfo.strSummary = QStringLiteral("Modbus 10.0.0.2:502");
    rig.lineInfo.bLinkOk = true;
    rig.lineInfo.strIoProblem = QStringLiteral("设备打不开");
    const QVector<quartz::ui::CommUiBuiltin> b = rig.hooks.fnBuiltins();
    REQUIRE(b.size() == 2);
    CHECK(b[0].strTitle == QStringLiteral("产线控制块"));
    CHECK(b[0].bEnabled);
    CHECK(b[0].bLinkOk);
    CHECK(b[0].strSummary == QStringLiteral("Modbus 10.0.0.2:502"));
    CHECK(b[0].strConfigPath.endsWith(QStringLiteral("line_control.json")));
    CHECK(b[1].strTitle == QStringLiteral("IO 控制线"));
    CHECK_FALSE(b[1].bEnabled);
    CHECK(b[1].strProblem == QStringLiteral("设备打不开"));
    CHECK(b[1].strConfigPath.endsWith(QStringLiteral("line_io.json")));
    // 20261020 ZJH 校验：认证但用户名空 → 单项 error；不认证 → 用户名 / 密码压灰；多出来的键 → 收拾提醒
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr) > 0);
    quartz::ui::CommUiInstance u = rig.hooks.fnInstances().first();
    u.objParams.insert(QStringLiteral("auth"), true);
    u.objParams.insert(QStringLiteral("extra"), 1);
    quartz::ui::CommUiValidation v = rig.hooks.fnValidate(u);
    CHECK(v.hasError());
    CHECK(v.mapFields.value(QStringLiteral("user")) == QStringLiteral("error"));
    CHECK(v.lstDisabled.isEmpty());
    CHECK(v.lstTidyWarnings.join(QLatin1Char('\n')).contains(QStringLiteral("extra")));
    u.objParams.insert(QStringLiteral("auth"), false);
    u.objParams.insert(QStringLiteral("port"), 80);
    v = rig.hooks.fnValidate(u);
    CHECK_FALSE(v.hasError());
    CHECK(v.lstDisabled == QStringList{QStringLiteral("user"), QStringLiteral("password")});
    CHECK(v.mapFields.value(QStringLiteral("port")) == QStringLiteral("warning"));
    // 20261020 ZJH 刷新：再扫一遍（同文件不加载两次）
    const qsizetype nPlugins = rig.hooks.fnPlugins().size();
    rig.hooks.fnRescan();
    CHECK(rig.hooks.fnPlugins().size() == nPlugins);
    REQUIRE(rig.hooks.fnLog);
    CHECK_FALSE(rig.hooks.fnLog(u.nId).isEmpty());   // 20261020 ZJH 「已添加」那一行
}

// ===========================================================================
// 20261020 ZJH Q15b 评审修正：钩子按宿主实际的样子存盘 / 审计（再起不来、存盘没成照样算改了）、声明崩了 / 读不出不动参数、配置读坏的提示、起不来的实例停止清开机启动
// ===========================================================================
namespace {

// 20261020 ZJH 给普通假插件上膛：下一次走到 nWhere 时崩一次（同 TestCommPluginHost 的 fnArm；5 = paramSpecs）
void armFakeCrash(int nWhere) {
    using ArmFn = void (*)(int);
    static QLibrary s_lib(commDir() + QStringLiteral("/quartz_comm_fake.dll"));   // 20261020 ZJH 与宿主加载的是同一个模块；不 unload
    REQUIRE(s_lib.load());
    const auto fn = reinterpret_cast<ArmFn>(s_lib.resolve("fakeCommArmCrash"));
    REQUIRE(fn);
    fn(nWhere);
}

}   // namespace

TEST_CASE("Q15b review comm hooks: a running instance that cannot restart with new params is still saved and audited; the hook returns true with the reason") {
    CommAuditCapture audit;
    HooksRig rig;
    QString strErr;
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fake"), &strErr) == 1);
    REQUIRE(rig.hooks.fnStart(1, &strErr));
    quartz::ui::CommUiInstance u = rig.inst(1);
    u.objParams.insert(QStringLiteral("failStart"), true);   // 20261020 ZJH 新参数下起不来
    CHECK(rig.hooks.fnUpdate(u, &strErr));                   // 20261020 ZJH 宿主已经换上了新参数：算改了
    CHECK(strErr.contains(QStringLiteral("起不来")));
    CHECK(strErr.contains(QStringLiteral("fail requested")));
    CHECK(rig.inst(1).eState == quartz::ui::CommUiState::Failed);
    CHECK(rig.savedAt(0).objParams.value(QStringLiteral("failStart")).toBool());   // 20261020 ZJH 存了
    CHECK(rig.savedAt(0).bEnabled);                                                 // 20261020 ZJH 开机启动不动
    const QStringList lst = audit.lines(QStringLiteral("通讯实例改参数"));
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().contains(QStringLiteral("failStart：false → true")));
    // 20261020 ZJH 起不来、记着开机启动：停止清掉开机启动（评审 A-I4 / B-I1）
    REQUIRE(rig.hooks.fnStop(1, &strErr));
    CHECK(strErr.isEmpty());
    CHECK_FALSE(rig.inst(1).bEnabled);
    CHECK_FALSE(rig.savedAt(0).bEnabled);
    CHECK(audit.lines(QStringLiteral("通讯实例停止")).last().contains(QStringLiteral("停着，开机不起")));
}

TEST_CASE("Q15b review comm hooks: when saving fails, add, update, start, stop and remove still take effect and audit, and hand back the save error") {
    CommAuditCapture audit;
    HooksRig rig;
    REQUIRE(QDir().mkpath(rig.strCfg));   // 20261020 ZJH 配置文件的位置被一个目录占着：存盘一定不成
    QString strErr;
    const int nId = rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr);
    CHECK(nId == 1);                                   // 20261020 ZJH 已加上：编号照回
    CHECK(strErr.contains(QStringLiteral("存盘没成")));
    CHECK(rig.hooks.fnInstances().size() == 1);
    CHECK(audit.lines(QStringLiteral("通讯实例添加")).size() == 1);
    quartz::ui::CommUiInstance u = rig.inst(1);
    u.objParams.insert(QStringLiteral("host"), QStringLiteral("broker"));
    strErr.clear();
    CHECK(rig.hooks.fnUpdate(u, &strErr));
    CHECK(strErr.contains(QStringLiteral("存盘没成")));
    CHECK(rig.inst(1).objParams.value(QStringLiteral("host")).toString() == QStringLiteral("broker"));
    CHECK(audit.lines(QStringLiteral("通讯实例改参数")).size() == 1);
    strErr.clear();
    CHECK(rig.hooks.fnStart(1, &strErr));
    CHECK(strErr.contains(QStringLiteral("存盘没成")));
    CHECK(rig.inst(1).eState == quartz::ui::CommUiState::Running);
    strErr.clear();
    CHECK(rig.hooks.fnStop(1, &strErr));
    CHECK(strErr.contains(QStringLiteral("存盘没成")));
    CHECK(rig.inst(1).eState == quartz::ui::CommUiState::Stopped);
    CHECK(audit.lines(QStringLiteral("通讯实例停止")).size() == 1);
    strErr.clear();
    CHECK(rig.hooks.fnRemove(1, &strErr));
    CHECK(strErr.contains(QStringLiteral("存盘没成")));
    CHECK(rig.hooks.fnInstances().isEmpty());
    CHECK(audit.lines(QStringLiteral("通讯实例删除")).size() == 1);
}

TEST_CASE("Q15b review comm hooks: a crash while reading parameter specs refuses add and update; specs that cannot be read keep the old params") {
    CommAuditCapture audit;
    HooksRig rig;
    QString strErr;
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fake"), &strErr) == 1);
    // 20261020 ZJH 加：取声明时崩 → 不加
    armFakeCrash(5);
    CHECK(rig.hooks.fnAdd(QStringLiteral("fake"), &strErr) == 0);
    CHECK(strErr.contains(QStringLiteral("异常")));
    CHECK(rig.hooks.fnInstances().size() == 1);
    // 20261020 ZJH 改：取声明时崩 → 不改（收拾会把参数清空）
    quartz::ui::CommUiInstance u = rig.inst(1);
    u.strName = QStringLiteral("改了名");
    u.objParams.insert(QStringLiteral("greeting"), QStringLiteral("yo"));
    armFakeCrash(5);
    CHECK_FALSE(rig.hooks.fnUpdate(u, &strErr));
    CHECK(strErr.contains(QStringLiteral("没改")));
    CHECK(rig.inst(1).strName == QStringLiteral("fake 1"));
    CHECK(rig.savedAt(0).objParams.value(QStringLiteral("greeting")).toString() == QStringLiteral("hi"));
    CHECK(audit.lines(QStringLiteral("通讯实例改")).isEmpty());
    // 20261020 ZJH 声明整份读不出（插件返回的不是 JSON）：参数不动，名字照改
    static QuartzCommVTable s_vtBad;   // 20261020 ZJH 拷一份 fake 的表、换掉参数声明
    s_vtBad = *rig.host.vtableOf(QStringLiteral("fake"));
    s_vtBad.paramSpecs = []() -> const char* { return "not json"; };
    rig.host.registerVTableForTest(QStringLiteral("fake"), &s_vtBad);
    REQUIRE(rig.hooks.fnUpdate(u, &strErr));
    CHECK(rig.inst(1).strName == QStringLiteral("改了名"));
    CHECK(rig.inst(1).objParams.value(QStringLiteral("greeting")).toString() == QStringLiteral("hi"));
    CHECK(rig.savedAt(0).objParams.size() == rig.inst(1).objParams.size());   // 20261020 ZJH 没被清空
    CHECK(rig.inst(1).objParams.size() > 1);
}

TEST_CASE("Q15b review comm hooks: a broken config file shows a note naming the file and the .bad backup until the first save") {
    HooksRig rig;
    CHECK(rig.hooks.fnConfigNote().isEmpty());   // 20261020 ZJH 读成了：没有提示
    const QString strBroken = rig.dir.filePath(QStringLiteral("broken.json"));
    {
        QFile f(strBroken);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{ broken");
    }
    QString strErr;
    CHECK_FALSE(rig.host.loadConfig(strBroken, &strErr));
    const QString strNote = rig.hooks.fnConfigNote();
    CHECK(strNote.contains(QStringLiteral("broken.json")));
    CHECK(strNote.contains(QStringLiteral(".bad")));
    CHECK(strNote.contains(strErr));
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fake"), &strErr) == 1);   // 20261020 ZJH 第一次存盘：先备份成 .bad
    CHECK(QFile::exists(strBroken + QStringLiteral(".bad")));
    CHECK(rig.hooks.fnConfigNote().isEmpty());
}

TEST_CASE("Q15b review comm hooks: stopping an instance that was already blacklisted clears the boot flag without blaming a new crash; enabling is idempotent") {
    CommAuditCapture audit;
    HooksRig rig;
    QString strErr;
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fakecrash"), &strErr) == 1);
    CHECK_FALSE(rig.hooks.fnStart(1, &strErr));   // 20261020 ZJH 崩在 start 里：拉黑，照记开机启动
    REQUIRE(rig.inst(1).bPoisoned);
    CHECK(rig.savedAt(0).bEnabled);
    strErr = QStringLiteral("stale");
    REQUIRE(rig.hooks.fnStop(1, &strErr));
    CHECK(strErr.isEmpty());   // 20261020 ZJH 停的时候没崩：不报（之前的崩不算这一次的，变异 K26）
    CHECK_FALSE(rig.savedAt(0).bEnabled);
    CHECK(audit.lines(QStringLiteral("通讯实例停止")).last().contains(QStringLiteral("停着，开机不起")));
    // 20261020 ZJH 只改开机启动：没变也算成功，没有这个编号才是假（变异 H01）
    CHECK(rig.host.setInstanceEnabled(1, false));
    CHECK_FALSE(rig.host.setInstanceEnabled(99, true));
}

// 20261025 ZJH P2-b3b 撤销用的「加回」：原编号、原配置、原开机启动，不起；存盘、审计；编号占着 / 重名 / 没编号拒
TEST_CASE("P2-b3b comm hooks: restore puts an instance back with its number, config and boot flag (not started), saves and audits; a taken number, a taken name or no number is refused") {
    CommAuditCapture audit;
    HooksRig rig;
    QString strErr;
    REQUIRE(rig.hooks.fnAdd(QStringLiteral("fakeui"), &strErr) == 1);
    quartz::ui::CommUiInstance i = rig.inst(1);
    i.strName = QStringLiteral("产线 MQTT");
    i.objParams[QStringLiteral("port")] = 2000;
    REQUIRE(rig.hooks.fnUpdate(i, &strErr));
    rig.hooks.fnStart(1, &strErr);   // 20261025 ZJH 记开机启动（起不起得来都记）
    const quartz::ui::CommUiInstance snap = rig.inst(1);
    REQUIRE(snap.bEnabled);
    REQUIRE(rig.hooks.fnRemove(1, &strErr));
    REQUIRE(rig.hooks.fnRestore(snap, &strErr));
    const quartz::ui::CommUiInstance back = rig.inst(1);
    CHECK(back.strName == QStringLiteral("产线 MQTT"));
    CHECK(back.objParams.value(QStringLiteral("port")).toInt() == 2000);
    CHECK(back.bEnabled);
    CHECK(back.eState == quartz::ui::CommUiState::Stopped);   // 20261025 ZJH 不起（原来在跑的由撤销那头再起）
    const CommInstanceConfig saved = rig.savedAt(0);
    CHECK(saved.nId == 1);
    CHECK(saved.bEnabled);
    CHECK(saved.objParams.value(QStringLiteral("port")).toInt() == 2000);
    CHECK(audit.lines(QStringLiteral("通讯实例恢复")).size() == 1);
    // 20261025 ZJH 编号占着：拒、说编号
    CHECK_FALSE(rig.hooks.fnRestore(snap, &strErr));
    CHECK(strErr.contains(QStringLiteral("编号 1")));   // 20261025 ZJH 评审 7：只查「1」太宽
    // 20261025 ZJH 换个编号、名字还是那个：重名拒
    quartz::ui::CommUiInstance other = snap;
    other.nId = 5;
    CHECK_FALSE(rig.hooks.fnRestore(other, &strErr));
    CHECK(strErr.contains(QStringLiteral("产线 MQTT")));
    // 20261025 ZJH 没编号：拒
    other.nId = 0;
    other.strName = QStringLiteral("别的");
    CHECK_FALSE(rig.hooks.fnRestore(other, &strErr));
    CHECK(rig.saved().vecInstances.size() == 1);
    CHECK(audit.lines(QStringLiteral("通讯实例恢复")).size() == 1);
}
