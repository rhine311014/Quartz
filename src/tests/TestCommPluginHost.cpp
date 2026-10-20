// 20261020 ZJH Q15a-T3 通讯插件宿主的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R1–R11）：
// 经假通讯插件真 DLL（testroot/plugins/comm）走发现与核验、实例起停与 Shutdown、事件扇出（状态 / 接管 / 就绪 / 作业 / 结果 / 错误 / 配方）、
// 动作排到界面线程（来源 Plugin、ActionDone 带作业号、只有监视权限拒、接管时拒、在途上限、排着 / 在途时实例停了不发）、受控位、查询快照、
// 实例日志、起不来 / 校验不过 / 插件在各处崩（SEH 接住、拉黑、上下文进坟场）、实例增删改与配置读写
#include <doctest/doctest.h>
#include "CommPluginHost.h"   // 被测
#include "RecipeManager.h"
#include "Solution.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLibrary>
#include <QTemporaryDir>

#include <functional>
#include <memory>
#include <utility>

using namespace quartz::app;   // 20261020 ZJH 被测在应用层命名空间
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineState;
using quartz::vision::LineSteps;

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 假通讯插件的目录（测试插件不进主程序的真目录）
QString commDir() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/comm");
}

// 20261020 ZJH 转事件循环直到条件成立或超时
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;   // 20261020 ZJH 计时
    t.start();
    while (!fn()) {
        if (t.elapsed() > nMaxMs) return false;   // 20261020 ZJH 超时
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;   // 20261020 ZJH 成立了
}

// 20261020 ZJH 只转事件循环一会儿（看「不该来的没有来」）
void pumpFor(int nMs) {
    pumpUntil([] { return false; }, nMs);
}

// 20261020 ZJH 假插件的上膛位置（同 FakeComm.cpp 的 CrashAt）
enum CrashAt { kCrashNone = 0, kCrashCreate = 1, kCrashValidate = 2, kCrashStop = 3, kCrashDestroy = 4, kCrashSpecs = 5, kCrashStartAfterThread = 6, kCrashCaps = 7 };

// 20261020 ZJH 假插件给用例的几个导出（同一个模块：宿主已加载，这里再 load 只加引用计数、从不卸载）
struct FakeComm {
    using QueueFn = int (*)(const char*, const char*, unsigned int*, char*, int);
    using EventsFn = int (*)(const char*, char*, int);
    using QueryFn = int (*)(const char*, int, unsigned int, char*, int);
    using LogFn = int (*)(const char*, int, const char*);
    using StatFn = int (*)(int);
    using PauseFn = int (*)(const char*, int);
    using ArmFn = void (*)(int);
    QueueFn  fnQueue = nullptr;
    EventsFn fnEvents = nullptr;
    EventsFn fnSnaps = nullptr;
    EventsFn fnConfig = nullptr;
    QueryFn  fnQuery = nullptr;
    LogFn    fnLog = nullptr;
    StatFn   fnStat = nullptr;
    PauseFn  fnPause = nullptr;
    ArmFn    fnArm = nullptr;

    static FakeComm& get() {
        static FakeComm s;   // 20261020 ZJH 进程里一份
        static bool s_bInit = false;
        if (!s_bInit) {
            static QLibrary lib(commDir() + QStringLiteral("/quartz_comm_fake.dll"));   // 20261020 ZJH 不 unload
            REQUIRE(lib.load());
            s.fnQueue = reinterpret_cast<QueueFn>(lib.resolve("fakeCommQueue"));
            s.fnEvents = reinterpret_cast<EventsFn>(lib.resolve("fakeCommEvents"));
            s.fnSnaps = reinterpret_cast<EventsFn>(lib.resolve("fakeCommSnaps"));
            s.fnConfig = reinterpret_cast<EventsFn>(lib.resolve("fakeCommConfig"));
            s.fnQuery = reinterpret_cast<QueryFn>(lib.resolve("fakeCommQuery"));
            s.fnLog = reinterpret_cast<LogFn>(lib.resolve("fakeCommLog"));
            s.fnStat = reinterpret_cast<StatFn>(lib.resolve("fakeCommStat"));
            s.fnPause = reinterpret_cast<PauseFn>(lib.resolve("fakeCommPause"));
            s.fnArm = reinterpret_cast<ArmFn>(lib.resolve("fakeCommArmCrash"));
            REQUIRE(s.fnQueue);
            REQUIRE(s.fnEvents);
            REQUIRE(s.fnSnaps);
            REQUIRE(s.fnConfig);
            REQUIRE(s.fnQuery);
            REQUIRE(s.fnLog);
            REQUIRE(s.fnStat);
            REQUIRE(s.fnPause);
            REQUIRE(s.fnArm);
            s_bInit = true;
        }
        return s;
    }
    // 20261020 ZJH 发一个动作：返回 (返回码, 动作号)
    std::pair<int, unsigned int> queue(const char* szName, const QByteArray& json, QString* pErr = nullptr) {
        unsigned int nId = 0;          // 20261020 ZJH 动作号
        char szErr[512] = {0};         // 20261020 ZJH 拒因
        const int nRc = fnQueue(szName, json.constData(), &nId, szErr, sizeof(szErr));
        if (pErr) *pErr = QString::fromUtf8(szErr);
        return {nRc, nId};
    }
    // 20261020 ZJH 取一份「按行」的文本（事件 / 快照 / 配置；同查询类的写法）
    static QByteArray textOf(EventsFn fn, const char* szName) {
        const int nNeed = fn(szName, nullptr, 0);
        if (nNeed <= 0) return QByteArray();
        QByteArray buf(nNeed, '\0');
        fn(szName, buf.data(), nNeed);
        return QByteArray(buf.constData());
    }
    // 20261020 ZJH 某实例收到的事件：(类型, JSON 对象)；停了的实例取它停时留下的
    QVector<std::pair<int, QJsonObject>> events(const char* szName) {
        QVector<std::pair<int, QJsonObject>> vec;   // 20261020 ZJH 结果
        for (const QByteArray& line : textOf(fnEvents, szName).split('\n')) {
            const qsizetype nTab = line.indexOf('\t');
            if (nTab <= 0) continue;
            vec.push_back({line.left(nTab).toInt(), QJsonDocument::fromJson(line.mid(nTab + 1)).object()});
        }
        return vec;
    }
    // 20261020 ZJH 某实例收到的某类事件
    QVector<QJsonObject> eventsOf(const char* szName, int nType) {
        QVector<QJsonObject> vec;
        for (const auto& e : events(szName)) {
            if (e.first == nType) vec.push_back(e.second);
        }
        return vec;
    }
    // 20261020 ZJH 收到某类事件当场查的快照：(状态, 配方表)
    QVector<std::pair<QJsonObject, QJsonArray>> snapsOf(const char* szName, int nType) {
        QVector<std::pair<QJsonObject, QJsonArray>> vec;
        for (const QByteArray& line : textOf(fnSnaps, szName).split('\n')) {
            const QList<QByteArray> parts = line.split('\t');
            if (parts.size() != 3 || parts[0].toInt() != nType) continue;
            vec.push_back({QJsonDocument::fromJson(parts[1]).object(), QJsonDocument::fromJson(parts[2]).array()});
        }
        return vec;
    }
    // 20261020 ZJH 查询（同宿主表：先问要多大再取）
    QByteArray query(const char* szName, int nWhat, unsigned int nArg) {
        const int nNeed = fnQuery(szName, nWhat, nArg, nullptr, 0);
        if (nNeed <= 0) return QByteArray();
        QByteArray buf(nNeed, '\0');
        const int nAgain = fnQuery(szName, nWhat, nArg, buf.data(), nNeed);
        REQUIRE(nAgain == nNeed);
        return QByteArray(buf.constData());
    }
    QByteArray config(const char* szName) { return textOf(fnConfig, szName); }
};

// 20261020 ZJH 假产线步骤：起停只改布尔；起、单次运行都可设失败
struct CommLine {
    bool bStarted = false;    // 20261020 ZJH 在跑
    bool bStartOk = true;     // 20261020 ZJH 起不起得来
    bool bSingleOk = true;    // 20261020 ZJH 单次运行起不起得来
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };
        s.fnStart = [this](bool, QString* pErr) {
            if (!bStartOk) {
                if (pErr) *pErr = QStringLiteral("camera failed");
                return false;
            }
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
        s.fnSingleStart = [this](const QStringList&, QString* pErr) {
            if (!bSingleOk) {
                if (pErr) *pErr = QStringLiteral("single failed");
                return false;
            }
            bStarted = true;
            return true;
        };
        s.fnSingleStop = [this] { bStarted = false; };
        s.fnSetIterParams = [](const QVector<quartz::vision::LineIterParam>&, QString*) { return true; };
        return s;
    }
};

// 20261020 ZJH 一套：汇集器 + 运行时 + 宿主（构造顺序 = 析构的反序：宿主先死）
struct HostRig {
    quartz::vision::LineResultHub hub;   // 20261020 ZJH 汇集器
    CommLine                      line;  // 20261020 ZJH 假产线
    LineRuntime                   rt;    // 20261020 ZJH 运行时
    QStringList                   lstAuditUser;   // 20261020 ZJH 审计的执行者
    std::unique_ptr<CommPluginHost> pHost;        // 20261020 ZJH 被测

    HostRig() {
        rt.setSteps(line.steps());
        rt.setResultHub(&hub);
        rt.setAuditFn([this](const QString& u, const QString&, const QString&, const QString&) { lstAuditUser << u; });
        pHost = std::make_unique<CommPluginHost>(&rt, &hub);
        pHost->loadAll(commDir());
        FakeComm::get();   // 20261020 ZJH 宿主加载之后再取导出
    }
    ~HostRig() {
        FakeComm::get().fnArm(kCrashNone);   // 20261020 ZJH 没走到的膛退掉（不连累后面的用例）
        pHost.reset();                       // 20261020 ZJH 宿主先停全部实例
    }
    // 20261020 ZJH 一个实例的配置
    static CommInstanceConfig inst(int nId, const char* szName, quint32 nAccess, const QJsonObject& objParams = QJsonObject()) {
        CommInstanceConfig c;
        c.nId = nId;
        c.strPlugin = QStringLiteral("fake");
        c.strName = QString::fromUtf8(szName);
        c.bEnabled = true;
        c.nAccess = nAccess;
        c.objParams = objParams;
        return c;
    }
    // 20261020 ZJH 界面下一条命令并等它完成
    LineResult run(LineCommand eCmd) {
        LineResult res;
        bool bDone = false;
        rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult& r) {
            res = r;
            bDone = true;
        });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
        return res;
    }
    // 20261020 ZJH 一个工位交来一条有帧的记录
    void feed(bool bOk) {
        quartz::vision::RunRecord r;
        r.strStation = QStringLiteral("甲");
        r.bHasFrame = true;
        r.bOk = bOk;
        hub.onRecord(r);
    }
    // 20261020 ZJH 按编号找实例此刻的样子
    CommInstanceInfo info(int nId) const {
        for (const CommInstanceInfo& i : pHost->instances()) {
            if (i.cfg.nId == nId) return i;
        }
        FAIL("no instance");
        return CommInstanceInfo{};
    }
};

// 20261020 ZJH 方案库：目录里几份空方案（a → 1 号、b → 2 号），换型管理器接上
struct CommRecipeRig {
    QTemporaryDir dir;                                     // 20261020 ZJH 方案目录
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("a"));
    std::unique_ptr<quartz::vision::RecipeManager> pMgr;   // 20261020 ZJH 换型管理器
    explicit CommRecipeRig(const QStringList& lstNames) {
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

// 20261020 ZJH 插件记录里按文件名找
const CommPluginRecord* recordByFile(const QVector<CommPluginRecord>& vec, const QString& strFile) {
    for (const CommPluginRecord& r : vec) {
        if (r.strFile.endsWith(QLatin1Char('/') + strFile)) return &r;
    }
    return nullptr;
}

}   // namespace

// ===========================================================================
// 发现与核验
// ===========================================================================
TEST_CASE("Q15a-T3 comm host: discovery loads the good plugin and refuses a newer major, a newer minor, a duplicate name, a short table, no name and no exports") {
    CommPluginHost host(nullptr, nullptr);   // 20261020 ZJH 不接运行时也能发现
    CHECK(host.loadAll(commDir() + QStringLiteral("/none")) == 0);   // 20261020 ZJH 目录不在：0
    const int nLoaded = host.loadAll(commDir());
    CHECK(nLoaded == 4);   // 20261020 ZJH fake、fakecrash（崩在 start 里，加载时好好的）、fakeui（Q15b 通讯页用例用）与 fake_minor1（Q15g：按 1.1 编的照常加载）
    const QVector<CommPluginRecord> vec = host.plugins();
    const CommPluginRecord* pGood = recordByFile(vec, QStringLiteral("quartz_comm_fake.dll"));
    REQUIRE(pGood);
    CHECK(pGood->bLoaded);
    CHECK(pGood->strName == QStringLiteral("fake"));
    CHECK(pGood->strVersion == QStringLiteral("0.9.1"));
    CHECK(pGood->strDescription == QStringLiteral("test plugin"));
    CHECK(pGood->strAbiVersion == QStringLiteral("1.2"));   // 20261020 ZJH Q15d 升到 1.1（追加 RecipesChanged，评审 A-M12）；Q15g 升到 1.2（宿主表加 getLayout、追加 LayoutChanged）
    CHECK(pGood->nCapabilities == kCommAccessBoth);
    // 20261020 ZJH 各种拒因：(文件, 原因里该有的话)
    const std::pair<const char*, const char*> aRefused[] = {
        {"quartz_comm_fake_dup.dll", "quartz_comm_fake.dll"},   // 20261020 ZJH 重名：点名谁先登记
        {"quartz_comm_fake_major2.dll", "主版本 2"},
        {"quartz_comm_fake_minor9.dll", "次版本 9"},
        {"quartz_comm_fake_short.dll", "大小不符"},             // 20261020 ZJH 评审 B-I7
        {"quartz_comm_fake_noname.dll", "没报名字"},
        {"quartz_comm_fake_noexport.dll", "缺少导出函数"},
        {"quartz_comm_fake_nostop.dll", "缺 stop"},              // 20261020 ZJH 缺必需的函数：点名
    };
    for (const auto& pr : aRefused) {
        INFO(std::string(pr.first));
        const CommPluginRecord* p = recordByFile(vec, QString::fromLatin1(pr.first));
        REQUIRE(p);
        CHECK_FALSE(p->bLoaded);
        CHECK(p->strReason.contains(QString::fromUtf8(pr.second)));
    }
    CHECK(host.vtableOf(QStringLiteral("fake")) != nullptr);
    CHECK(host.vtableOf(QStringLiteral("fake_major2")) == nullptr);
    CHECK(host.vtableOf(QStringLiteral("fake_short")) == nullptr);
    CHECK(host.loadAll(commDir()) == 0);   // 20261020 ZJH 同文件不加载两次
    CHECK(host.plugins().size() == vec.size());
    // 20261020 ZJH 宿主用的是自己拷的函数表副本（插件之后改它不影响）
    CHECK(host.vtableOf(QStringLiteral("fake"))->nStructSize == sizeof(QuartzCommVTable));
    // 20261020 ZJH 参数声明经宿主解析
    const QVector<CommParamSpec> specs = host.paramSpecsOf(QStringLiteral("fake"));
    REQUIRE(specs.size() == 7);
    CHECK(specs[6].strKey == QStringLiteral("port"));
    CHECK(host.paramSpecsOf(QStringLiteral("nope")).isEmpty());
}

// ===========================================================================
// 起停
// ===========================================================================
TEST_CASE("Q15a-T3 comm host: instances start with tidied params, a control-only instance gets events, Shutdown is the last event, and a running control instance makes the line remote-controlled") {
    HostRig rig;
    REQUIRE(rig.rt.boot(false, nullptr));   // 20261020 ZJH 开机到就绪（接管要不忙）
    FakeComm& fc = FakeComm::get();
    const int nStop0 = fc.fnStat(2), nDestroy0 = fc.fnStat(3), nShut0 = fc.fnStat(5);   // 20261020 ZJH 起点计数
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "ctl", kCommAccessControl, QJsonObject{{QStringLiteral("port"), 500}, {QStringLiteral("junk"), 1}})
                     << HostRig::inst(2, "mon", kCommAccessMonitor);
    cfg.vecInstances[1].bEnabled = false;   // 20261020 ZJH 第二个不启用
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    CHECK(rig.info(1).eState == CommInstanceState::Running);
    CHECK(rig.info(1).nGranted == kCommAccessControl);
    CHECK(rig.info(2).eState == CommInstanceState::Stopped);   // 20261020 ZJH 没启用不起
    CHECK(rig.rt.remoteControlledBy(LineSource::Plugin));      // 20261020 ZJH control 实例在跑：受控
    // 20261020 ZJH 插件收到的配置：参数按声明收拾（port 钳到 100、junk 去掉、缺的补缺省）、授予的访问等级
    const QJsonObject oCfg = QJsonDocument::fromJson(fc.config("ctl")).object();
    CHECK(oCfg.value(QStringLiteral("id")).toInt() == 1);
    CHECK(oCfg.value(QStringLiteral("name")).toString() == QStringLiteral("ctl"));
    CHECK(oCfg.value(QStringLiteral("access")).toString() == QStringLiteral("control"));
    const QJsonObject oPar = oCfg.value(QStringLiteral("params")).toObject();
    CHECK(oPar.value(QStringLiteral("port")).toInt() == 100);
    CHECK_FALSE(oPar.contains(QStringLiteral("junk")));
    CHECK(oPar.value(QStringLiteral("greeting")).toString() == QStringLiteral("hi"));
    CHECK(rig.pHost->instanceLog(1).join(QLatin1Char('\n')).contains(QStringLiteral("参数「junk」插件没声明")));
    // 20261020 ZJH monitor 实例起来：不受控
    REQUIRE(rig.pHost->startInstance(2, nullptr));
    CHECK(rig.info(2).nGranted == kCommAccessMonitor);
    // 20261020 ZJH 插件从宿主表拿到的就是实际授予的等级
    using AccessFn = int (*)(const char*);
    static QLibrary s_lib(commDir() + QStringLiteral("/quartz_comm_fake.dll"));
    REQUIRE(s_lib.load());
    const auto fnAccess = reinterpret_cast<AccessFn>(s_lib.resolve("fakeCommAccess"));
    REQUIRE(fnAccess);
    CHECK(fnAccess("ctl") == static_cast<int>(kCommAccessControl));
    CHECK(fnAccess("mon") == static_cast<int>(kCommAccessMonitor));
    // 20261020 ZJH 接管：状态没变、状态码变成 264——两个实例都收到 StateChanged（取舍 T1-j：control 级也收事件；评审 B-I3）
    QString strWhy;
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strWhy));
    for (const char* sz : {"ctl", "mon"}) {
        INFO(std::string(sz));
        REQUIRE(pumpUntil([&] { return !fc.eventsOf(sz, QUARTZ_COMM_EVENT_STATE_CHANGED).isEmpty(); }, 3000));
        const QJsonObject o = fc.eventsOf(sz, QUARTZ_COMM_EVENT_STATE_CHANGED).last();
        CHECK(o.value(QStringLiteral("from")).toString() == QStringLiteral("Ready"));
        CHECK(o.value(QStringLiteral("to")).toString() == QStringLiteral("Ready"));
        CHECK(o.value(QStringLiteral("stateCode")).toInt() == 264);
        CHECK(o.value(QStringLiteral("takenOver")).toBool());
    }
    rig.pHost->stopInstance(1);
    CHECK(rig.info(1).eState == CommInstanceState::Stopped);
    CHECK(fc.fnStat(2) == nStop0 + 1);
    CHECK(fc.fnStat(3) == nDestroy0 + 1);
    CHECK(fc.fnStat(5) == nShut0 + 1);   // 20261020 ZJH stop 调到时插件已经收到 Shutdown
    const auto vecDead = fc.events("ctl");   // 20261020 ZJH 停时留下的事件
    REQUIRE_FALSE(vecDead.isEmpty());
    CHECK(vecDead.last().first == QUARTZ_COMM_EVENT_SHUTDOWN);   // 20261020 ZJH Shutdown 是最后一个
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Plugin));   // 20261020 ZJH 只剩 monitor：不受控
    CHECK_FALSE(rig.rt.takenOver());                               // 20261020 ZJH 最后一份撤了：接管结束
    // 20261020 ZJH 交还（接管结束）也发 StateChanged：状态码回 40
    REQUIRE(pumpUntil([&] { return fc.eventsOf("mon", QUARTZ_COMM_EVENT_STATE_CHANGED).last().value(QStringLiteral("stateCode")).toInt() == 40; }, 3000));
    CHECK(rig.info(2).eState == CommInstanceState::Running);
    rig.pHost->stopInstance(1);   // 20261020 ZJH 再停：什么都不做
    CHECK(fc.fnStat(2) == nStop0 + 1);
    rig.pHost->stopAll();
    CHECK(rig.info(2).eState == CommInstanceState::Stopped);
    CHECK(fc.fnStat(4) == 0);   // 20261020 ZJH 插件里没有运行着的实例
    CHECK(rig.pHost->instanceLog(2).join(QLatin1Char('\n')).contains(QStringLiteral("已停止")));
}

// ===========================================================================
// 事件
// ===========================================================================
TEST_CASE("Q15g-P1 comm host: getLayout returns the result area list; a layout change swaps the snapshot before LayoutChanged goes out; the host unhooks its listener when destroyed") {
    auto item = [](const char* szName, quartz::vision::ExposeType eType, int nSlot) {   // 20261020 ZJH 一项结果开放
        quartz::vision::ExposeItem it;
        it.eKind = quartz::vision::ExposeKind::Result;
        it.strStation = QStringLiteral("甲");
        it.strNode = QStringLiteral("测");
        it.strRef = QString::fromUtf8(szName);
        it.strName = QString::fromUtf8(szName);
        it.eType = eType;
        it.nSlot = nSlot;
        return it;
    };
    quartz::vision::LineResultHub hubOuter;   // 20261020 ZJH 比宿主活得久的汇集器（析构摘监听的用例）
    {
        HostRig rig;
        rig.hub.setLayout({item("宽", quartz::vision::ExposeType::Real, 0)});   // 20261020 ZJH 起实例之前就有清单
        FakeComm& fc = FakeComm::get();
        CommPluginsConfig cfg;
        cfg.vecInstances << HostRig::inst(1, "lay", kCommAccessMonitor);
        rig.pHost->setConfig(cfg);
        rig.pHost->startEnabled();
        REQUIRE(rig.rt.boot(false, nullptr));
        CHECK(fc.query("lay", 4, 0) == QByteArray(R"([{"name":"宽","slot":0,"type":"REAL"}])"));   // 20261020 ZJH 起来就能查（快照）
        // 20261020 ZJH 清单换了：先换快照、再发 LayoutChanged——插件在自己线程上收到事件的那一刻查（假插件当场记下），读到的是新的
        //（Q15g 评审 A-I6：原来在用例线程上事后查，次序反过来也绿）
        rig.hub.setLayout({item("宽", quartz::vision::ExposeType::Real, 0), item("码", quartz::vision::ExposeType::String, 0)});
        REQUIRE(pumpUntil([&] { return !fc.snapsOf("lay", QUARTZ_COMM_EVENT_LAYOUT_CHANGED).isEmpty(); }, 3000));
        const QJsonArray arr = fc.snapsOf("lay", QUARTZ_COMM_EVENT_LAYOUT_CHANGED).front().second;   // 20261020 ZJH 收到事件那一刻的清单
        REQUIRE(arr.size() == 2);
        CHECK(arr[1].toObject().value(QStringLiteral("type")).toString() == QStringLiteral("STRING"));
        // 20261020 ZJH Q15g 评审 A-I2 / B-I3：同一份清单再设一次（每次装配都会设）不再发 LayoutChanged
        rig.hub.setLayout({item("宽", quartz::vision::ExposeType::Real, 0), item("码", quartz::vision::ExposeType::String, 0)});
        pumpFor(200);
        CHECK(fc.eventsOf("lay", QUARTZ_COMM_EVENT_LAYOUT_CHANGED).size() == 1);
        // 20261020 ZJH 另一个宿主挂在外面的汇集器上，宿主没了监听要摘掉（Q15g 评审 A-I6：数监听个数，不靠「没崩」——监听里 weak_ptr 失效本来也不崩）
        auto pOther = std::make_unique<CommPluginHost>(nullptr, &hubOuter);
        CHECK(hubOuter.layoutListenerCount() == 1);
        pOther.reset();
        CHECK(hubOuter.layoutListenerCount() == 0);
    }
    hubOuter.setLayout({item("x", quartz::vision::ExposeType::DInt, 0)});   // 20261020 ZJH 不崩：监听已摘
    CHECK(hubOuter.layout().size() == 1);
}

TEST_CASE("Q15g-P1 comm host: a plugin built against ABI 1.1 still loads, runs and simply sees event 11 as an unknown type") {
    HostRig rig;
    const QVector<CommPluginRecord> vec = rig.pHost->plugins();
    const CommPluginRecord* pOld = recordByFile(vec, QStringLiteral("quartz_comm_fake_minor1.dll"));
    REQUIRE(pOld);
    CHECK(pOld->bLoaded);                                        // 20261020 ZJH 次版本比宿主低：照收（宿主表只在末尾追加）
    CHECK(pOld->strAbiVersion == QStringLiteral("1.1"));
    static QLibrary s_lib(commDir() + QStringLiteral("/quartz_comm_fake_minor1.dll"));   // 20261020 ZJH 这个变体自己的导出（宿主已加载，只加引用计数）
    REQUIRE(s_lib.load());
    const auto fnEvents = reinterpret_cast<FakeComm::EventsFn>(s_lib.resolve("fakeCommEvents"));
    const auto fnSnaps = reinterpret_cast<FakeComm::EventsFn>(s_lib.resolve("fakeCommSnaps"));
    REQUIRE(fnEvents);
    REQUIRE(fnSnaps);
    CommPluginsConfig cfg;
    CommInstanceConfig c = HostRig::inst(1, "old", kCommAccessMonitor);
    c.strPlugin = QStringLiteral("fake_minor1");
    cfg.vecInstances << c;
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.info(1).eState == CommInstanceState::Running);
    quartz::vision::ExposeItem it;   // 20261020 ZJH 一项结果开放
    it.eKind = quartz::vision::ExposeKind::Result;
    it.strStation = QStringLiteral("甲");
    it.strNode = QStringLiteral("测");
    it.strRef = QStringLiteral("w");
    it.strName = QStringLiteral("w");
    it.eType = quartz::vision::ExposeType::DInt;
    rig.hub.setLayout({it});   // 20261020 ZJH 清单换了：宿主照发 11 号（插件按约定跳过不认识的）
    REQUIRE(pumpUntil([&] { return FakeComm::textOf(fnEvents, "old").startsWith("11\t") || FakeComm::textOf(fnEvents, "old").contains("\n11\t"); }, 3000));
    CHECK_FALSE(FakeComm::textOf(fnSnaps, "old").contains("11\t"));   // 20261020 ZJH 1.1 的插件不查清单
    CHECK(rig.info(1).eState == CommInstanceState::Running);         // 20261020 ZJH 照常跑着
}

TEST_CASE("Q15a-T3 comm host: every running instance gets state, ready, job, result and error events; queries return snapshots that are current when an event arrives") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "ev1", kCommAccessMonitor) << HostRig::inst(2, "ev2", kCommAccessMonitor);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));   // 20261020 ZJH 开机：启动中 → 就绪
    for (const char* sz : {"ev1", "ev2"}) {
        INFO(std::string(sz));
        REQUIRE(pumpUntil([&] { return !fc.eventsOf(sz, QUARTZ_COMM_EVENT_READY).isEmpty(); }, 3000));
        const QVector<QJsonObject> vecState = fc.eventsOf(sz, QUARTZ_COMM_EVENT_STATE_CHANGED);
        REQUIRE_FALSE(vecState.isEmpty());
        CHECK(vecState.first().value(QStringLiteral("from")).toString() == QStringLiteral("Preoperational"));
        CHECK(vecState.last().value(QStringLiteral("to")).toString() == QStringLiteral("Ready"));
        CHECK(vecState.last().value(QStringLiteral("stateCode")).toInt() == 40);
        CHECK_FALSE(vecState.last().value(QStringLiteral("takenOver")).toBool());
        CHECK(fc.eventsOf(sz, QUARTZ_COMM_EVENT_READY).first().value(QStringLiteral("jobId")).toInt() == 0);   // 20261020 ZJH 开机进就绪：没有刚结束的作业
    }
    // 20261020 ZJH 连续运行：作业开始、出一条结果
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("ev1", QUARTZ_COMM_EVENT_JOB_STARTED).isEmpty(); }, 3000));
    const QJsonObject oJob = fc.eventsOf("ev1", QUARTZ_COMM_EVENT_JOB_STARTED).first();
    CHECK(oJob.value(QStringLiteral("jobId")).toInt() == 1);
    CHECK(oJob.value(QStringLiteral("continuous")).toBool());
    // 20261020 ZJH StateChanged（进运行中）在 JobStarted 之前
    {
        const auto vec = fc.events("ev1");
        qsizetype nState = -1, nJob = -1;
        for (qsizetype i = 0; i < vec.size(); ++i) {
            if (vec[i].first == QUARTZ_COMM_EVENT_STATE_CHANGED && vec[i].second.value(QStringLiteral("to")).toString() == QStringLiteral("ContinuousExecution")) nState = i;
            if (vec[i].first == QUARTZ_COMM_EVENT_JOB_STARTED) nJob = i;
        }
        REQUIRE(nState >= 0);
        CHECK(nState < nJob);
    }
    rig.feed(false);   // 20261020 ZJH 甲交一条 NG
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("ev2", QUARTZ_COMM_EVENT_RESULT_READY).isEmpty(); }, 3000));
    const QJsonObject oRes = fc.eventsOf("ev2", QUARTZ_COMM_EVENT_RESULT_READY).first();
    CHECK(oRes.value(QStringLiteral("resultId")).toInt() == 1);
    CHECK(oRes.value(QStringLiteral("jobId")).toInt() == 1);
    CHECK(oRes.value(QStringLiteral("judge")).toString() == QStringLiteral("NG"));
    CHECK(oRes.value(QStringLiteral("station")).toString() == QStringLiteral("甲"));
    // 20261020 ZJH 查询：状态快照、按号取结果、最近 N 条
    const QJsonObject oSt = QJsonDocument::fromJson(fc.query("ev1", 0, 0)).object();
    CHECK(oSt.value(QStringLiteral("state")).toString() == QStringLiteral("ContinuousExecution"));
    CHECK(oSt.value(QStringLiteral("jobId")).toInt() == 1);
    CHECK(oSt.value(QStringLiteral("lastResultId")).toInt() == 1);
    CHECK(QJsonDocument::fromJson(fc.query("ev1", 2, 0)).object().value(QStringLiteral("resultId")).toInt() == 1);   // 20261020 ZJH 0 = 最近一条
    CHECK(QJsonDocument::fromJson(fc.query("ev1", 2, 1)).object().value(QStringLiteral("judge")).toString() == QStringLiteral("NG"));
    CHECK(fc.query("ev1", 2, 99).isEmpty());   // 20261020 ZJH 没有这一条
    CHECK(QJsonDocument::fromJson(fc.query("ev1", 3, 10)).array().size() == 1);
    // 20261020 ZJH 停止：回就绪，Ready 带刚结束的作业号
    REQUIRE(rig.run(LineCommand::Stop).bOk);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("ev1", QUARTZ_COMM_EVENT_READY).size() == 2; }, 3000));
    CHECK(fc.eventsOf("ev1", QUARTZ_COMM_EVENT_READY).last().value(QStringLiteral("jobId")).toInt() == 1);
    // 20261020 ZJH 出错：起不来 → Error 事件（来源界面）；插件收到 Error 当场查的状态已经是出错（评审 A-M2：事件晚于快照）。
    // 运行时先发 errorRaised、后发 stateChanged：挂在宿主之后的这个槽正好落在两者之间，这时查到的必须已经是出错（插件线程查的时机不定，靠它测不准）
    QString strStateAtError;   // 20261020 ZJH 错误信号那一刻快照里的状态
    QObject::connect(&rig.rt, &LineRuntime::errorRaised, &rig.rt, [&fc, &strStateAtError](const QString&, quint32, LineSource) {
        strStateAtError = QJsonDocument::fromJson(fc.query("ev1", 0, 0)).object().value(QStringLiteral("state")).toString();
    });
    rig.line.bStartOk = false;
    CHECK_FALSE(rig.run(LineCommand::StartContinuous).bOk);
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("ev1", QUARTZ_COMM_EVENT_ERROR).isEmpty(); }, 3000));
    const QJsonObject oErr = fc.eventsOf("ev1", QUARTZ_COMM_EVENT_ERROR).first();
    CHECK(oErr.value(QStringLiteral("code")).toInteger() == quartz::vision::linecode::kStartFailed);
    CHECK(oErr.value(QStringLiteral("source")).toString() == QStringLiteral("Ui"));
    CHECK(oErr.value(QStringLiteral("why")).toString().contains(QStringLiteral("camera failed")));
    REQUIRE(pumpUntil([&] { return !fc.snapsOf("ev1", QUARTZ_COMM_EVENT_ERROR).isEmpty(); }, 3000));
    CHECK(fc.snapsOf("ev1", QUARTZ_COMM_EVENT_ERROR).first().first.value(QStringLiteral("state")).toString() == QStringLiteral("Error"));
    CHECK(strStateAtError == QStringLiteral("Error"));
    // 20261020 ZJH 复位回就绪：不是作业结束回来的，Ready 的作业号 0（上一个作业的号只带一次）
    REQUIRE(rig.run(LineCommand::Reset).bOk);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("ev1", QUARTZ_COMM_EVENT_READY).size() == 3; }, 3000));
    CHECK(fc.eventsOf("ev1", QUARTZ_COMM_EVENT_READY).last().value(QStringLiteral("jobId")).toInt() == 0);
    CHECK(rig.info(1).nDropped == 0);
    // 20261020 ZJH 配方表：来源由组合根给，准备着的由运行时判（这里没接换型管理器：都不是）
    rig.pHost->setRecipeSource([] { return QVector<CommRecipeEntry>{{1, QStringLiteral("甲"), false}, {2, QStringLiteral("乙"), true}}; });
    const QJsonArray arrRec = QJsonDocument::fromJson(fc.query("ev1", 1, 0)).array();
    REQUIRE(arrRec.size() == 2);
    CHECK(arrRec[1].toObject().value(QStringLiteral("name")).toString() == QStringLiteral("乙"));
    CHECK_FALSE(arrRec[1].toObject().value(QStringLiteral("prepared")).toBool());   // 20261020 ZJH 来源说的不算，运行时说了算
}

TEST_CASE("Q15a review comm host: a single job reports JobStarted after entering single execution, ActionDone carries its job id, Ready carries the ended job, and a failed single job reports no JobStarted") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "single", kCommAccessBoth);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("single", QUARTZ_COMM_EVENT_READY).isEmpty(); }, 3000));
    // 20261020 ZJH 单次运行（带测量号）：StateChanged(Ready → SingleExecution) 在 JobStarted 之前；ActionDone 的作业号 = JobStarted 的
    REQUIRE(fc.queue("single", R"({"action": "StartSingleJob", "measId": "S-1"})").first == 0);
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("single", QUARTZ_COMM_EVENT_ACTION_DONE).isEmpty(); }, 3000));
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("single", QUARTZ_COMM_EVENT_JOB_STARTED).isEmpty(); }, 3000));
    const QJsonObject oJob = fc.eventsOf("single", QUARTZ_COMM_EVENT_JOB_STARTED).first();
    CHECK_FALSE(oJob.value(QStringLiteral("continuous")).toBool());
    CHECK(oJob.value(QStringLiteral("measId")).toString() == QStringLiteral("S-1"));
    const QJsonObject oDone = fc.eventsOf("single", QUARTZ_COMM_EVENT_ACTION_DONE).first();
    CHECK(oDone.value(QStringLiteral("ok")).toBool());
    CHECK(oDone.value(QStringLiteral("jobId")).toInt() == oJob.value(QStringLiteral("jobId")).toInt());
    CHECK(oDone.value(QStringLiteral("jobId")).toInt() > 0);
    {
        const auto vec = fc.events("single");
        qsizetype nState = -1, nJob = -1;
        for (qsizetype i = 0; i < vec.size(); ++i) {
            if (vec[i].first == QUARTZ_COMM_EVENT_STATE_CHANGED && vec[i].second.value(QStringLiteral("to")).toString() == QStringLiteral("SingleExecution")) nState = i;
            if (vec[i].first == QUARTZ_COMM_EVENT_JOB_STARTED) nJob = i;
        }
        REQUIRE(nState >= 0);
        CHECK(nState < nJob);
    }
    // 20261020 ZJH 这一单做完：回就绪，Ready 带这一单的作业号；结果带测量号
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("single", QUARTZ_COMM_EVENT_READY).size() == 2; }, 3000));
    CHECK(fc.eventsOf("single", QUARTZ_COMM_EVENT_READY).last().value(QStringLiteral("jobId")).toInt() == oJob.value(QStringLiteral("jobId")).toInt());
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("single", QUARTZ_COMM_EVENT_RESULT_READY).isEmpty(); }, 3000));
    CHECK(fc.eventsOf("single", QUARTZ_COMM_EVENT_RESULT_READY).first().value(QStringLiteral("measId")).toString() == QStringLiteral("S-1"));
    // 20261020 ZJH 单次运行起不来：作业号作废，不发 JobStarted；ActionDone 失败、作业号 0
    rig.line.bSingleOk = false;
    REQUIRE(fc.queue("single", R"({"action": "StartSingleJob"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("single", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 2; }, 3000));
    pumpFor(50);
    CHECK(fc.eventsOf("single", QUARTZ_COMM_EVENT_JOB_STARTED).size() == 1);
    CHECK_FALSE(fc.eventsOf("single", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("ok")).toBool());
    CHECK(fc.eventsOf("single", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("jobId")).toInt() == 0);
}

TEST_CASE("Q15d-P1 comm host: a change in recipe numbers or names sends RecipesChanged; refreshing an unchanged list does not") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "rc", kCommAccessMonitor);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    QVector<CommRecipeEntry> vec{{1, QStringLiteral("a"), false}};   // 20261020 ZJH 配方表来源（用例改它）
    rig.pHost->setRecipeSource([&vec] { return vec; });
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rc", QUARTZ_COMM_EVENT_RECIPES_CHANGED).size() == 1; }, 3000));   // 20261020 ZJH 第一次接上：变了
    rig.pHost->refreshRecipes();   // 20261020 ZJH 没变：不发
    pumpFor(200);
    CHECK(fc.eventsOf("rc", QUARTZ_COMM_EVENT_RECIPES_CHANGED).size() == 1);
    vec.push_back(CommRecipeEntry{2, QStringLiteral("b"), false});   // 20261020 ZJH 加了一个
    rig.pHost->refreshRecipes();
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rc", QUARTZ_COMM_EVENT_RECIPES_CHANGED).size() == 2; }, 3000));
    vec[1].strName = QStringLiteral("b2");   // 20261020 ZJH 改名
    rig.pHost->refreshRecipes();
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rc", QUARTZ_COMM_EVENT_RECIPES_CHANGED).size() == 3; }, 3000));
    vec[0].bPrepared = true;   // 20261020 ZJH 准备着没有由运行时判、不算配方表变了
    rig.pHost->refreshRecipes();
    pumpFor(200);
    CHECK(fc.eventsOf("rc", QUARTZ_COMM_EVENT_RECIPES_CHANGED).size() == 3);
    CHECK(fc.eventsOf("rc", QUARTZ_COMM_EVENT_RECIPES_CHANGED).last().isEmpty());   // 20261020 ZJH 载荷 {}
}

TEST_CASE("Q15a review comm host: the prepared recipe shows up after the recipe manager is attached late, and preparing another one sends Unprepared then Prepared with current snapshots") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "rec", kCommAccessBoth);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));   // 20261020 ZJH 开机时还没有换型管理器（同组合根）
    CHECK(QJsonDocument::fromJson(fc.query("rec", 0, 0)).object().value(QStringLiteral("recipeNo")).toInt() == 0);
    // 20261020 ZJH 换型管理器接上、扫描、组合根刷新配方表：快照的配方号对上、发 RecipePrepared（评审 B-I2）
    CommRecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    REQUIRE(rig.rt.preparedRecipeNo() == 1);
    quartz::vision::RecipeManager* pMgr = rr.pMgr.get();
    rig.pHost->setRecipeSource([pMgr] {
        QVector<CommRecipeEntry> vec;
        for (const quartz::vision::RecipeInfo& r : pMgr->recipes()) vec.push_back(CommRecipeEntry{r.nRecipeNo, r.strName, false});
        return vec;
    });
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("rec", QUARTZ_COMM_EVENT_RECIPE_PREPARED).isEmpty(); }, 3000));
    CHECK(fc.eventsOf("rec", QUARTZ_COMM_EVENT_RECIPE_PREPARED).first().value(QStringLiteral("recipeNo")).toInt() == 1);
    CHECK(fc.eventsOf("rec", QUARTZ_COMM_EVENT_RECIPE_UNPREPARED).isEmpty());   // 20261020 ZJH 原来是 0：没有要卸的
    CHECK(QJsonDocument::fromJson(fc.query("rec", 0, 0)).object().value(QStringLiteral("recipeNo")).toInt() == 1);
    const QJsonArray arr1 = QJsonDocument::fromJson(fc.query("rec", 1, 0)).array();
    REQUIRE(arr1.size() == 2);
    CHECK(arr1[0].toObject().value(QStringLiteral("prepared")).toBool());
    CHECK_FALSE(arr1[1].toObject().value(QStringLiteral("prepared")).toBool());
    // 20261020 ZJH 插件准备 2 号：先 Unprepared{1}、再 Prepared{2}；收到 Prepared 当场查的快照已经是 2 号（评审 A-M2）
    REQUIRE(fc.queue("rec", R"({"action": "PrepareRecipe", "recipeId": 2})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rec", QUARTZ_COMM_EVENT_RECIPE_PREPARED).size() == 2; }, 3000));
    REQUIRE(rig.rt.preparedRecipeNo() == 2);
    {
        const auto vec = fc.events("rec");
        qsizetype nUn = -1, nPre = -1;
        for (qsizetype i = 0; i < vec.size(); ++i) {
            if (vec[i].first == QUARTZ_COMM_EVENT_RECIPE_UNPREPARED && vec[i].second.value(QStringLiteral("recipeNo")).toInt() == 1) nUn = i;
            if (vec[i].first == QUARTZ_COMM_EVENT_RECIPE_PREPARED && vec[i].second.value(QStringLiteral("recipeNo")).toInt() == 2) nPre = i;
        }
        REQUIRE(nUn >= 0);
        CHECK(nUn < nPre);
    }
    REQUIRE(pumpUntil([&] { return fc.snapsOf("rec", QUARTZ_COMM_EVENT_RECIPE_PREPARED).size() == 2; }, 3000));
    const auto snap = fc.snapsOf("rec", QUARTZ_COMM_EVENT_RECIPE_PREPARED).last();
    CHECK(snap.first.value(QStringLiteral("recipeNo")).toInt() == 2);
    REQUIRE(snap.second.size() == 2);
    CHECK(snap.second[1].toObject().value(QStringLiteral("prepared")).toBool());
    CHECK_FALSE(snap.second[0].toObject().value(QStringLiteral("prepared")).toBool());
    // 20261020 ZJH 停机：配方号报 0 → Unprepared{2}
    REQUIRE(fc.queue("rec", R"({"action": "Halt"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rec", QUARTZ_COMM_EVENT_RECIPE_UNPREPARED).size() == 2; }, 3000));
    CHECK(fc.eventsOf("rec", QUARTZ_COMM_EVENT_RECIPE_UNPREPARED).last().value(QStringLiteral("recipeNo")).toInt() == 2);
    rig.pHost->stopAll();   // 20261020 ZJH 换型管理器比宿主先死（同组合根）：先停实例
    rig.pHost->setRecipeSource(nullptr);
}

TEST_CASE("Q15d review comm host: a start action carrying a recipe id runs only if that recipe is prepared when it executes; a PrepareRecipe queued just before it counts") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "rec", kCommAccessBoth);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    CommRecipeRig rr({QStringLiteral("a"), QStringLiteral("b")});
    rig.rt.attachRecipeManager(rr.pMgr.get());
    rr.pMgr->rescan(rr.dir.path());
    REQUIRE(rig.rt.preparedRecipeNo() == 1);
    // 20261020 ZJH 带的是 2 号、准备着的是 1 号：不执行，ActionDone 带 kNotExecutable 与原因（评审 A-I4 / B-I1：照 MERLIC 报错，不偷偷按 1 号跑）
    REQUIRE(fc.queue("rec", R"({"action": "StartSingleJob", "recipeId": 2})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 1; }, 3000));
    const QJsonObject oRefused = fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE).last();   // 20261020 ZJH 被拒的那一条
    CHECK_FALSE(oRefused.value(QStringLiteral("ok")).toBool());
    CHECK(oRefused.value(QStringLiteral("code")).toInteger() == quartz::vision::linecode::kNotExecutable);
    CHECK(oRefused.value(QStringLiteral("why")).toString() == QStringLiteral("配方 2 没准备（准备着的是 1）"));
    CHECK(oRefused.value(QStringLiteral("jobId")).toInt() == 0);
    CHECK(rig.rt.state() == LineState::Ready);
    // 20261020 ZJH 先准备 2 号、紧跟着起作业带 2 号（不等 ActionDone）：按次序在界面线程上执行，起作业那一刻准备着的已是 2 号
    REQUIRE(fc.queue("rec", R"({"action": "PrepareRecipe", "recipeId": 2})").first == 0);
    REQUIRE(fc.queue("rec", R"({"action": "StartContinuous", "recipeId": 2})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 3; }, 3000));
    const auto vecDone = fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE);   // 20261020 ZJH 三条 ActionDone
    CHECK(vecDone[1].value(QStringLiteral("ok")).toBool());
    const std::string strWhy = vecDone[2].value(QStringLiteral("why")).toString().toStdString();   // 20261020 ZJH 先拼好：doctest 的消息参数里不能写 a + b
    CHECK_MESSAGE(vecDone[2].value(QStringLiteral("ok")).toBool(), strWhy);
    CHECK(rig.rt.state() == LineState::Running);
    // 20261020 ZJH Q15e（设计 R10）：卸载配方带的号不是准备着的那个：同样不执行、说清楚
    REQUIRE(fc.queue("rec", R"({"action": "UnprepareRecipe", "recipeId": 1})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 4; }, 3000));
    CHECK(fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("why")).toString() == QStringLiteral("配方 1 没准备（准备着的是 2）"));
    CHECK(rig.rt.preparedRecipeNo() == 2);
    // 20261020 ZJH 停机收尾（不带配方号的起作业照旧按准备着的跑，Q15a 的用例已覆盖）
    REQUIRE(fc.queue("rec", R"({"action": "Halt"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("rec", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 5; }, 3000));
    rig.pHost->stopAll();   // 20261020 ZJH 换型管理器比宿主先死（同组合根）：先停实例
}

TEST_CASE("Q15a review comm host: a slow plugin loses the oldest events and is told how many on the next one") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "slow", kCommAccessMonitor);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("slow", QUARTZ_COMM_EVENT_JOB_STARTED).isEmpty(); }, 3000));
    REQUIRE(fc.fnPause("slow", 1) == 0);
    pumpFor(100);   // 20261020 ZJH 等插件线程从手上那一次 waitEvent 出来
    for (int i = 0; i < kCommEventQueueCap + 50; ++i) rig.feed(true);   // 20261020 ZJH 306 条结果：队列 256 装不下
    CHECK(rig.info(1).nQueued == kCommEventQueueCap);
    CHECK(rig.info(1).nDropped >= 50);
    REQUIRE(fc.fnPause("slow", 0) == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("slow", QUARTZ_COMM_EVENT_RESULT_READY).size() >= kCommEventQueueCap; }, 5000));
    int nDroppedSeen = 0;   // 20261020 ZJH 插件看到的丢弃数
    for (const QJsonObject& o : fc.eventsOf("slow", QUARTZ_COMM_EVENT_RESULT_READY)) nDroppedSeen += o.value(QStringLiteral("dropped")).toInt();
    CHECK(nDroppedSeen == static_cast<int>(rig.info(1).nDropped));   // 20261020 ZJH 丢了几个就说几个
}

// ===========================================================================
// 动作
// ===========================================================================
TEST_CASE("Q15a-T3 comm host: actions run on the UI thread as the Plugin source, come back as ActionDone, and are refused for monitor instances, bad JSON and takeover") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "act", kCommAccessBoth) << HostRig::inst(2, "watch", kCommAccessMonitor);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    // 20261020 ZJH 只有监视权限：当场拒
    QString strErr;
    CHECK(fc.queue("watch", R"({"action": "StartContinuous"})", &strErr).first == 1);
    CHECK(strErr.contains(QStringLiteral("监视")));
    // 20261020 ZJH 读不出 / 认不出：当场拒
    CHECK(fc.queue("act", "nope", &strErr).first == 3);
    CHECK(fc.queue("act", R"({"action": "Launch"})", &strErr).first == 3);
    CHECK(strErr.contains(QStringLiteral("Launch")));
    // 20261020 ZJH 启动：入队即回动作号，界面线程上执行，审计记在「插件:act」头上，结果带测量号，ActionDone 带它起的作业号
    const auto r1 = fc.queue("act", R"({"action": "StartContinuous", "measId": "LOT-9", "userId": {"seq": 1}})");
    CHECK(r1.first == 0);
    CHECK(r1.second == 1);
    CHECK(rig.rt.state() == LineState::Ready);   // 20261020 ZJH 还没到界面线程
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).isEmpty(); }, 3000));
    CHECK(rig.rt.state() == LineState::Running);
    const QJsonObject oDone = fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).first();
    CHECK(oDone.value(QStringLiteral("actionId")).toInt() == 1);
    CHECK(oDone.value(QStringLiteral("action")).toString() == QStringLiteral("StartContinuous"));
    CHECK(oDone.value(QStringLiteral("ok")).toBool());
    CHECK(oDone.value(QStringLiteral("userId")).toObject().value(QStringLiteral("seq")).toInt() == 1);
    CHECK(oDone.value(QStringLiteral("jobId")).toInt() == static_cast<int>(rig.rt.runningJobId()));   // 20261020 ZJH 评审 B-I4
    CHECK(fc.eventsOf("watch", QUARTZ_COMM_EVENT_ACTION_DONE).isEmpty());   // 20261020 ZJH 只回给发的那个实例
    CHECK(rig.lstAuditUser.contains(QStringLiteral("插件:act")));
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("watch", QUARTZ_COMM_EVENT_JOB_STARTED).isEmpty(); }, 3000));
    CHECK(fc.eventsOf("watch", QUARTZ_COMM_EVENT_JOB_STARTED).first().value(QStringLiteral("measId")).toString() == QStringLiteral("LOT-9"));
    CHECK(fc.eventsOf("watch", QUARTZ_COMM_EVENT_JOB_STARTED).first().value(QStringLiteral("jobId")).toInt() == oDone.value(QStringLiteral("jobId")).toInt());
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return !fc.eventsOf("watch", QUARTZ_COMM_EVENT_RESULT_READY).isEmpty(); }, 3000));
    CHECK(fc.eventsOf("watch", QUARTZ_COMM_EVENT_RESULT_READY).first().value(QStringLiteral("measId")).toString() == QStringLiteral("LOT-9"));
    // 20261020 ZJH 界面接管：插件的停止被拒（kFrontendAccess），产线不动
    QString strWhy;
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strWhy));
    const auto r2 = fc.queue("act", R"({"action": "Stop"})");
    REQUIRE(r2.first == 0);
    CHECK(r2.second == 2);   // 20261020 ZJH 动作号递增
    REQUIRE(pumpUntil([&] { return fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 2; }, 3000));
    const QJsonObject oDone2 = fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).last();
    CHECK(oDone2.value(QStringLiteral("actionId")).toInt() == 2);
    CHECK_FALSE(oDone2.value(QStringLiteral("ok")).toBool());
    CHECK(oDone2.value(QStringLiteral("code")).toInteger() == quartz::vision::linecode::kFrontendAccess);
    CHECK(oDone2.value(QStringLiteral("userId")).isNull());
    CHECK(oDone2.value(QStringLiteral("jobId")).toInt() == 0);
    CHECK(rig.rt.state() == LineState::Running);
    CHECK(rig.pHost->instanceLog(1).join(QLatin1Char('\n')).contains(QStringLiteral("动作 #2 Stop 没做")));
    rig.rt.release(quartz::vision::ReleaseReason::Manual);
    // 20261020 ZJH 准备配方：配方号随动作交给运行时（没接换型管理器：运行时拒，ActionDone 带拒因）
    const auto r3 = fc.queue("act", R"({"action": "PrepareRecipe", "recipeId": 4})");
    REQUIRE(r3.first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 3; }, 3000));
    CHECK_FALSE(fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("ok")).toBool());
    // 20261020 ZJH 运行中：不起作业的动作做成了、作业号 0；再发启动（运行中不收）没做成、作业号 0（不是此刻在跑的那个）
    REQUIRE(rig.rt.state() == LineState::Running);
    REQUIRE(rig.rt.runningJobId() != 0);
    REQUIRE(fc.queue("act", R"({"action": "SelectModeAutomatic"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 4; }, 3000));
    CHECK(fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("ok")).toBool());
    CHECK(fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("jobId")).toInt() == 0);
    REQUIRE(fc.queue("act", R"({"action": "StartContinuous"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 5; }, 3000));
    CHECK_FALSE(fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("ok")).toBool());
    CHECK(fc.eventsOf("act", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("jobId")).toInt() == 0);
}

TEST_CASE("Q15a review comm host: results produced while no instance runs are not stored, but a newly started instance sees the current status") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    REQUIRE(rig.rt.boot(false, nullptr));
    REQUIRE(rig.run(LineCommand::StartContinuous).bOk);
    for (int i = 0; i < 3; ++i) rig.feed(true);   // 20261020 ZJH 没有运行着的实例：不序列化、不进仓库（取舍 T1-w）
    REQUIRE(rig.hub.lastResultId() == 3);
    REQUIRE(rig.pHost->addInstance(HostRig::inst(1, "late2", kCommAccessMonitor), nullptr) == 1);
    REQUIRE(rig.pHost->startInstance(1, nullptr));
    CHECK(QJsonDocument::fromJson(fc.query("late2", 3, 10)).array().isEmpty());
    CHECK(fc.query("late2", 2, 0).isEmpty());
    CHECK(QJsonDocument::fromJson(fc.query("late2", 0, 0)).object().value(QStringLiteral("lastResultId")).toInt() == 3);   // 20261020 ZJH 状态是此刻的
    rig.feed(true);   // 20261020 ZJH 有实例了：进仓库
    CHECK(QJsonDocument::fromJson(fc.query("late2", 2, 0)).object().value(QStringLiteral("resultId")).toInt() == 4);
    CHECK(QJsonDocument::fromJson(fc.query("late2", 0, 0)).object().value(QStringLiteral("lastResultId")).toInt() == 4);
}

TEST_CASE("Q15a review comm host: more than 64 actions in flight are refused until the UI thread catches up") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "flood", kCommAccessBoth);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    const quint64 nArrived0 = rig.pHost->actionsArrivedForTest();   // 20261020 ZJH 起点
    // 20261020 ZJH 不转事件循环：一个都到不了界面线程
    for (int i = 0; i < kCommMaxActionsInFlight; ++i) {
        INFO(i);
        REQUIRE(fc.queue("flood", R"({"action": "SelectModeAutomatic"})").first == 0);
    }
    QString strErr;
    CHECK(fc.queue("flood", R"({"action": "SelectModeAutomatic"})", &strErr).first == 5);   // 20261020 ZJH 第 65 个：拒
    CHECK(strErr.contains(QStringLiteral("在途")));
    REQUIRE(pumpUntil([&] { return rig.pHost->actionsArrivedForTest() == nArrived0 + kCommMaxActionsInFlight; }, 3000));
    REQUIRE(pumpUntil([&] { return fc.eventsOf("flood", QUARTZ_COMM_EVENT_ACTION_DONE).size() == kCommMaxActionsInFlight; }, 3000));
    CHECK(fc.queue("flood", R"({"action": "SelectModeAutomatic"})").first == 0);   // 20261020 ZJH 跟上了：又收
}

TEST_CASE("Q15a-T3 comm host: an action still queued when its instance stops is dropped without reaching the runtime") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "late", kCommAccessBoth);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    const quint64 nArrived0 = rig.pHost->actionsArrivedForTest();   // 20261020 ZJH 起点
    REQUIRE(fc.queue("late", R"({"action": "StartContinuous"})").first == 0);   // 20261020 ZJH 排着、还没到界面线程
    rig.pHost->stopInstance(1);                                                 // 20261020 ZJH 实例先停了
    REQUIRE(pumpUntil([&] { return rig.pHost->actionsArrivedForTest() == nArrived0 + 1; }, 3000));   // 20261020 ZJH 排着的那个到了界面线程
    CHECK(rig.rt.state() == LineState::Ready);   // 20261020 ZJH 没交运行时
    CHECK(rig.lstAuditUser.filter(QStringLiteral("插件:late")).isEmpty());
    CHECK(fc.queue("late", R"({"action": "Stop"})").first == -1);   // 20261020 ZJH 插件里也没这个实例了
}

TEST_CASE("Q15a review comm host: a graceful stop's ActionDone arrives when the job ends, and none arrives once the instance has stopped") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "grace", kCommAccessBoth);
    rig.pHost->setConfig(cfg);
    rig.pHost->startEnabled();
    REQUIRE(rig.rt.boot(false, nullptr));
    // 20261020 ZJH 单次运行中下停止：停止等这一单做完，ActionDone 这时才来
    REQUIRE(fc.queue("grace", R"({"action": "StartSingleJob"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("grace", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 1; }, 3000));
    const quint64 nArrived0 = rig.pHost->actionsArrivedForTest();
    REQUIRE(fc.queue("grace", R"({"action": "Stop"})").first == 0);
    REQUIRE(pumpUntil([&] { return rig.pHost->actionsArrivedForTest() == nArrived0 + 1; }, 3000));
    pumpFor(50);
    CHECK(fc.eventsOf("grace", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 1);   // 20261020 ZJH 还在等这一单
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("grace", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 2; }, 3000));
    CHECK(fc.eventsOf("grace", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("action")).toString() == QStringLiteral("Stop"));
    CHECK(fc.eventsOf("grace", QUARTZ_COMM_EVENT_ACTION_DONE).last().value(QStringLiteral("ok")).toBool());
    // 20261020 ZJH 再来一次，但停止还在等的时候实例停了：之后这一单做完，ActionDone 不发（Shutdown 仍是最后一个事件）
    REQUIRE(rig.rt.state() == LineState::Ready);
    REQUIRE(fc.queue("grace", R"({"action": "StartSingleJob"})").first == 0);
    REQUIRE(pumpUntil([&] { return fc.eventsOf("grace", QUARTZ_COMM_EVENT_ACTION_DONE).size() == 3; }, 3000));
    const quint64 nArrived1 = rig.pHost->actionsArrivedForTest();
    REQUIRE(fc.queue("grace", R"({"action": "Stop"})").first == 0);
    REQUIRE(pumpUntil([&] { return rig.pHost->actionsArrivedForTest() == nArrived1 + 1; }, 3000));
    rig.pHost->stopInstance(1);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.rt.state() == LineState::Ready; }, 3000));   // 20261020 ZJH 停止做完了
    pumpFor(50);
    const auto vecDead = fc.events("grace");
    REQUIRE_FALSE(vecDead.isEmpty());
    CHECK(vecDead.last().first == QUARTZ_COMM_EVENT_SHUTDOWN);
    int nDone = 0;
    for (const auto& e : vecDead) nDone += e.first == QUARTZ_COMM_EVENT_ACTION_DONE ? 1 : 0;
    CHECK(nDone == 3);   // 20261020 ZJH 第四个动作（在途的停止）没有 ActionDone
}

// ===========================================================================
// 失败与崩溃
// ===========================================================================
TEST_CASE("Q15a-T3 comm host: a plugin that refuses to start, a failing validation, a missing plugin and a crashing plugin each fail only their instance") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    const int nCreate0 = fc.fnStat(0), nDestroy0 = fc.fnStat(3);   // 20261020 ZJH 起点计数
    CommPluginsConfig cfg;
    cfg.vecInstances << HostRig::inst(1, "failstart", kCommAccessMonitor, QJsonObject{{QStringLiteral("failStart"), true}})
                     << HostRig::inst(2, "badval", kCommAccessMonitor, QJsonObject{{QStringLiteral("badValidate"), true}})
                     << HostRig::inst(3, "ghost", kCommAccessMonitor)
                     << HostRig::inst(4, "boom", kCommAccessMonitor)
                     << HostRig::inst(5, "fine", kCommAccessMonitor)
                     << HostRig::inst(6, "badfield", kCommAccessMonitor, QJsonObject{{QStringLiteral("badField"), true}})
                     << HostRig::inst(7, "bigval", kCommAccessMonitor, QJsonObject{{QStringLiteral("bigValidate"), 1}})
                     << HostRig::inst(8, "hugeval", kCommAccessMonitor, QJsonObject{{QStringLiteral("bigValidate"), 2}});
    cfg.vecInstances[2].strPlugin = QStringLiteral("nope");
    cfg.vecInstances[3].strPlugin = QStringLiteral("fakecrash");
    rig.pHost->setConfig(cfg);
    QString strErr;
    // 20261020 ZJH 起不来：建过、销毁了、置出错（不拉黑：改了配置还能起）
    CHECK_FALSE(rig.pHost->startInstance(1, &strErr));
    CHECK(strErr.contains(QStringLiteral("fail requested")));
    CHECK(fc.fnStat(0) == nCreate0 + 1);
    CHECK(fc.fnStat(3) == nDestroy0 + 1);
    CHECK(rig.info(1).eState == CommInstanceState::Failed);
    CHECK_FALSE(rig.info(1).bPoisoned);
    // 20261020 ZJH 校验不过：不建；只有单项 error 也拦，原因点名那一项；校验输出比宿主的初始缓冲大照样读全；过大当错（评审 A-M3）
    CHECK_FALSE(rig.pHost->startInstance(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("bad config")));
    CHECK_FALSE(rig.pHost->startInstance(6, &strErr));
    CHECK(strErr.contains(QStringLiteral("port")));
    CHECK_FALSE(rig.pHost->startInstance(7, &strErr));
    CHECK(strErr.contains(QStringLiteral("big xxx")));
    CHECK_FALSE(rig.pHost->startInstance(8, &strErr));
    CHECK(strErr.contains(QStringLiteral("过大")));
    CHECK(fc.fnStat(0) == nCreate0 + 1);
    // 20261020 ZJH 插件没加载
    CHECK_FALSE(rig.pHost->startInstance(3, &strErr));
    CHECK(strErr.contains(QStringLiteral("nope")));
    CHECK(rig.info(3).bPluginMissing);
    // 20261020 ZJH start 里崩：SEH 接住、拉黑；再起直接拒
    CHECK_FALSE(rig.pHost->startInstance(4, &strErr));
    CHECK(strErr.contains(QStringLiteral("start")));
    CHECK(rig.info(4).bPoisoned);
    CHECK(rig.info(4).eState == CommInstanceState::Failed);
    CHECK_FALSE(rig.pHost->startInstance(4, &strErr));
    CHECK(strErr.contains(QStringLiteral("重启程序")));
    // 20261020 ZJH 别的实例照常
    CHECK(rig.pHost->startInstance(5, &strErr));
    CHECK(rig.info(5).eState == CommInstanceState::Running);
    // 20261020 ZJH 改了配置（去掉 failStart）：上一次的出错作废、能起
    CommInstanceConfig c1 = rig.info(1).cfg;
    c1.objParams = QJsonObject();
    REQUIRE(rig.pHost->updateInstance(c1, &strErr));
    CHECK(rig.info(1).eState == CommInstanceState::Stopped);
    CHECK(rig.pHost->startInstance(1, &strErr));
    CHECK_FALSE(rig.pHost->startInstance(99, &strErr));
    CHECK(strErr.contains(QStringLiteral("99")));
}

TEST_CASE("Q15a review comm host: a crash in paramSpecs, capabilities, validate, create, stop or destroy poisons only that instance; a crash in stop does not destroy and drops the remote bit") {
    HostRig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    FakeComm& fc = FakeComm::get();
    // 20261020 ZJH 起实例时各处崩：(上膛位置, 原因里该有的话)
    const std::pair<int, const char*> aStart[] = {{kCrashSpecs, "paramSpecs"}, {kCrashCaps, "capabilities"}, {kCrashValidate, "validate"}, {kCrashCreate, "create"}};
    int nId = 1;   // 20261020 ZJH 实例编号
    for (const auto& pr : aStart) {
        INFO(std::string(pr.second));
        const QByteArray name = QByteArray("crash") + QByteArray::number(nId);
        REQUIRE(rig.pHost->addInstance(HostRig::inst(nId, name.constData(), kCommAccessMonitor), nullptr) == nId);
        fc.fnArm(pr.first);
        QString strErr;
        CHECK_FALSE(rig.pHost->startInstance(nId, &strErr));
        CHECK(strErr.contains(QString::fromLatin1(pr.second)));
        CHECK(rig.info(nId).bPoisoned);
        CHECK(rig.info(nId).eState == CommInstanceState::Failed);
        CHECK_FALSE(rig.pHost->startInstance(nId, &strErr));   // 20261020 ZJH 拉黑：再起直接拒
        CHECK(strErr.contains(QStringLiteral("重启程序")));
        ++nId;
    }
    // 20261020 ZJH create 不崩、返回空：起不来，不拉黑
    REQUIRE(rig.pHost->addInstance(HostRig::inst(20, "nullcreate", kCommAccessMonitor), nullptr) == 20);
    fc.fnArm(8);
    QString strNull;
    CHECK_FALSE(rig.pHost->startInstance(20, &strNull));
    CHECK(strNull.contains(QStringLiteral("没建出实例")));
    CHECK_FALSE(rig.info(20).bPoisoned);
    CHECK(rig.pHost->startInstance(20, &strNull));   // 20261020 ZJH 退膛了：能起
    // 20261020 ZJH 吞掉 Shutdown 接着一直等的插件：宿主放了 Shutdown 就关队列，它的 waitEvent 回得来，stop 照常 join
    REQUIRE(rig.pHost->addInstance(HostRig::inst(21, "deaf", kCommAccessMonitor, QJsonObject{{QStringLiteral("ignoreShutdown"), true}}), nullptr) == 21);
    REQUIRE(rig.pHost->startInstance(21, nullptr));
    rig.pHost->stopInstance(21);
    CHECK(rig.info(21).eState == CommInstanceState::Stopped);
    // 20261020 ZJH 只校验（不起）时崩：报一条 error，不拉黑
    fc.fnArm(kCrashValidate);
    const CommValidation v = rig.pHost->validateInstance(HostRig::inst(50, "v", kCommAccessMonitor), nullptr);
    CHECK(v.hasError());
    // 20261020 ZJH stop 里崩：不再 destroy、拉黑、control 实例的受控位撤掉
    const int nDestroy0 = fc.fnStat(3);
    REQUIRE(rig.pHost->addInstance(HostRig::inst(10, "stopcrash", kCommAccessBoth), nullptr) == 10);
    REQUIRE(rig.pHost->startInstance(10, nullptr));
    REQUIRE(rig.rt.remoteControlledBy(LineSource::Plugin));
    const int nGrave0 = CommPluginHost::graveyardSizeForTest();
    fc.fnArm(kCrashStop);
    rig.pHost->stopInstance(10);
    CHECK(rig.info(10).bPoisoned);
    CHECK(rig.info(10).strError.contains(QStringLiteral("stop")));
    CHECK(fc.fnStat(3) == nDestroy0);   // 20261020 ZJH 没 destroy
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Plugin));
    CHECK(CommPluginHost::graveyardSizeForTest() == nGrave0 + 1);   // 20261020 ZJH 上下文进了坟场
    // 20261020 ZJH destroy 里崩：拉黑
    REQUIRE(rig.pHost->addInstance(HostRig::inst(11, "destroycrash", kCommAccessMonitor), nullptr) == 11);
    REQUIRE(rig.pHost->startInstance(11, nullptr));
    fc.fnArm(kCrashDestroy);
    rig.pHost->stopInstance(11);
    CHECK(rig.info(11).bPoisoned);
    CHECK(rig.info(11).strError.contains(QStringLiteral("destroy")));
}

TEST_CASE("Q15a review comm host: a poisoned instance's context outlives removal and reconfiguration while the plugin's thread still uses it") {
    HostRig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    FakeComm& fc = FakeComm::get();
    const int nGrave0 = CommPluginHost::graveyardSizeForTest();
    REQUIRE(rig.pHost->addInstance(HostRig::inst(1, "zombie", kCommAccessBoth), nullptr) == 1);
    fc.fnArm(kCrashStartAfterThread);   // 20261020 ZJH start 里先起线程再崩：线程成了僵尸
    QString strErr;
    CHECK_FALSE(rig.pHost->startInstance(1, &strErr));
    CHECK(rig.info(1).bPoisoned);
    CHECK(CommPluginHost::graveyardSizeForTest() == nGrave0 + 1);
    // 20261020 ZJH 删实例、换配置之后，僵尸线程照样用宿主表（写日志、查状态）：上下文还在，不崩（评审 A-I1 / B-I1）
    REQUIRE(rig.pHost->removeInstance(1, &strErr));
    rig.pHost->setConfig(CommPluginsConfig{});
    CHECK(fc.fnLog("zombie", QUARTZ_COMM_LOG_ERROR, "still here") == 0);
    CHECK_FALSE(fc.query("zombie", 0, 0).isEmpty());
    CHECK(fc.queue("zombie", R"({"action": "Stop"})").first == 2);   // 20261020 ZJH 拉黑的实例不收动作（读的是还活着的上下文）
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Plugin));   // 20261020 ZJH 拉黑的 control 实例不算受控来源
    pumpFor(100);   // 20261020 ZJH 僵尸线程还在 waitEvent 里转
}

TEST_CASE("Q15a-T3 comm host: validation reports plugin messages, tidy warnings, a missing plugin and an access level the plugin cannot give") {
    HostRig rig;
    QStringList w;
    CommValidation v = rig.pHost->validateInstance(HostRig::inst(1, "v", kCommAccessMonitor, QJsonObject{{QStringLiteral("extra"), 1}}), &w);
    CHECK_FALSE(v.hasError());
    REQUIRE(v.vecMessages.size() == 1);
    CHECK(v.vecMessages[0].strText == QStringLiteral("looks fine"));
    CHECK(w.join(QLatin1Char('\n')).contains(QStringLiteral("extra")));
    v = rig.pHost->validateInstance(HostRig::inst(1, "v", kCommAccessMonitor, QJsonObject{{QStringLiteral("badValidate"), true}}), &w);
    CHECK(v.hasError());
    CHECK(v.mapFields.value(QStringLiteral("badValidate")) == QStringLiteral("error"));
    CommInstanceConfig cNo = HostRig::inst(1, "v", kCommAccessMonitor);
    cNo.strPlugin = QStringLiteral("nope");
    v = rig.pHost->validateInstance(cNo, &w);
    CHECK(v.hasError());
    // 20261020 ZJH 只会监视的插件（用例登记一张收窄了能力的函数表）要 control：起不来，校验也说
    static QuartzCommVTable s_vtMon;   // 20261020 ZJH 拷一份 fake 的表、改能力
    s_vtMon = *rig.pHost->vtableOf(QStringLiteral("fake"));
    s_vtMon.capabilities = [] { return static_cast<unsigned int>(QUARTZ_COMM_ACCESS_MONITOR); };
    rig.pHost->registerVTableForTest(QStringLiteral("monitoronly"), &s_vtMon);
    CommInstanceConfig cCtl = HostRig::inst(7, "needctl", kCommAccessControl);
    cCtl.strPlugin = QStringLiteral("monitoronly");
    v = rig.pHost->validateInstance(cCtl, &w);
    CHECK(v.hasError());
    REQUIRE(rig.pHost->addInstance(cCtl, nullptr) == 7);
    QString strErr;
    CHECK_FALSE(rig.pHost->startInstance(7, &strErr));
    CHECK(strErr.contains(QStringLiteral("访问等级")));
    // 20261020 ZJH 要 both：收窄成 monitor 起得来、不受控
    cCtl.nAccess = kCommAccessBoth;
    REQUIRE(rig.pHost->updateInstance(cCtl, &strErr));
    REQUIRE(rig.pHost->startInstance(7, &strErr));
    CHECK(rig.info(7).nGranted == kCommAccessMonitor);
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Plugin));
}

// ===========================================================================
// 实例管理、配置与日志
// ===========================================================================
TEST_CASE("Q15a review comm host: updating the only running control instance keeps the takeover") {
    HostRig rig;
    REQUIRE(rig.rt.boot(false, nullptr));
    QString strErr;
    REQUIRE(rig.pHost->addInstance(HostRig::inst(1, "upd", kCommAccessBoth), &strErr) == 1);
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    REQUIRE(rig.rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strErr));
    // 20261020 ZJH 接管着改参数：停了马上照原样再起——接管不能被这一停一起撤掉（评审 A-I2）
    CommInstanceConfig c = rig.info(1).cfg;
    c.objParams = QJsonObject{{QStringLiteral("port"), 20}};
    REQUIRE(rig.pHost->updateInstance(c, &strErr));
    CHECK(rig.info(1).eState == CommInstanceState::Running);
    CHECK(rig.rt.remoteControlledBy(LineSource::Plugin));
    CHECK(rig.rt.takenOver());
    // 20261020 ZJH 改成起不来的配置：最后才撤受控位（这时接管才随之结束）
    c.objParams = QJsonObject{{QStringLiteral("failStart"), true}};
    CHECK_FALSE(rig.pHost->updateInstance(c, &strErr));
    CHECK_FALSE(rig.rt.remoteControlledBy(LineSource::Plugin));
    CHECK_FALSE(rig.rt.takenOver());
}

TEST_CASE("Q15a-T3 comm host: instances are added, renamed, restarted on update, removed, saved and loaded; plugin logs obey the level and log signals are coalesced") {
    HostRig rig;
    FakeComm& fc = FakeComm::get();
    QString strErr;
    CommInstanceConfig c = HostRig::inst(0, "  one  ", kCommAccessMonitor);   // 20261020 ZJH 编号 0 = 自动给
    const int nId = rig.pHost->addInstance(c, &strErr);
    CHECK(nId == 1);
    CHECK(rig.info(1).cfg.strName == QStringLiteral("one"));   // 20261020 ZJH 去了空白
    CHECK(rig.pHost->addInstance(HostRig::inst(0, "ONE", kCommAccessMonitor), &strErr) == 0);   // 20261020 ZJH 重名（不分大小写）
    CHECK(strErr.contains(QStringLiteral("ONE")));
    CHECK(rig.pHost->addInstance(HostRig::inst(1, "two", kCommAccessMonitor), &strErr) == 0);   // 20261020 ZJH 编号已有
    CommInstanceConfig cBad = HostRig::inst(0, "x", 0);
    CHECK(rig.pHost->addInstance(cBad, &strErr) == 0);   // 20261020 ZJH 访问等级一位都没有
    CommInstanceConfig cEmpty = HostRig::inst(0, "", kCommAccessMonitor);
    CHECK(rig.pHost->addInstance(cEmpty, &strErr) == 2);
    CHECK(rig.info(2).cfg.strName == QStringLiteral("fake 2"));   // 20261020 ZJH 缺省名
    // 20261020 ZJH 实例变化的通知排队、合并：上面几次增删只来一次
    int nChanged = 0;   // 20261020 ZJH instancesChanged 次数
    QObject::connect(rig.pHost.get(), &CommPluginHost::instancesChanged, rig.pHost.get(), [&nChanged] { ++nChanged; });
    pumpFor(50);
    CHECK(nChanged == 1);
    // 20261020 ZJH 起着改：停了按新参数再起
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    CommInstanceConfig cUp = rig.info(1).cfg;
    cUp.objParams = QJsonObject{{QStringLiteral("greeting"), QStringLiteral("yo")}};
    cUp.strLogLevel = QStringLiteral("warning");
    REQUIRE(rig.pHost->updateInstance(cUp, &strErr));
    CHECK(rig.info(1).eState == CommInstanceState::Running);
    CHECK(rig.pHost->instanceLog(1).filter(QStringLiteral("已启动")).size() == 1);   // 20261020 ZJH 改成 warning 之后再起：info 的「已启动」不记
    CHECK(QJsonDocument::fromJson(fc.config("one")).object().value(QStringLiteral("params")).toObject().value(QStringLiteral("greeting")).toString() == QStringLiteral("yo"));
    CommInstanceConfig cPlug = cUp;
    cPlug.strPlugin = QStringLiteral("other");
    CHECK_FALSE(rig.pHost->updateInstance(cPlug, &strErr));   // 20261020 ZJH 插件不许改
    CommInstanceConfig cDupName = rig.info(2).cfg;
    cDupName.strName = QStringLiteral("One");
    CHECK_FALSE(rig.pHost->updateInstance(cDupName, &strErr));   // 20261020 ZJH 改成别人的名字
    // 20261020 ZJH 插件日志：低于门槛（warning）的不记；宿主自己的 info 行也按这个门槛
    const qsizetype nLog0 = rig.pHost->instanceLog(1).size();
    REQUIRE(fc.fnLog("one", QUARTZ_COMM_LOG_INFO, "quiet") == 0);
    REQUIRE(fc.fnLog("one", QUARTZ_COMM_LOG_ERROR, "loud") == 0);
    const QString strLog = rig.pHost->instanceLog(1).join(QLatin1Char('\n'));
    CHECK_FALSE(strLog.contains(QStringLiteral("quiet")));
    CHECK(strLog.contains(QStringLiteral(" E loud")));
    CHECK(rig.pHost->instanceLog(1).size() == nLog0 + 1);
    // 20261020 ZJH 日志信号排队、同一实例合并：连写三条只来一次，处理完再写又来一次
    pumpFor(50);
    int nLogSignals = 0;   // 20261020 ZJH 实例 1 的日志信号
    QObject::connect(rig.pHost.get(), &CommPluginHost::instanceLogChanged, rig.pHost.get(), [&nLogSignals](int nWhich) { nLogSignals += nWhich == 1 ? 1 : 0; });
    for (int i = 0; i < 3; ++i) REQUIRE(fc.fnLog("one", QUARTZ_COMM_LOG_WARN, "posted") == 0);
    pumpFor(50);
    CHECK(nLogSignals == 1);
    REQUIRE(fc.fnLog("one", QUARTZ_COMM_LOG_WARN, "again") == 0);
    CHECK(pumpUntil([&nLogSignals] { return nLogSignals == 2; }, 3000));
    // 20261020 ZJH 存盘、读回（读回时运行着的先停）
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.filePath(QStringLiteral("comm_plugins.json"));
    REQUIRE(rig.pHost->loadConfig(strPath, &strErr));   // 20261020 ZJH 文件不在：没有实例（运行着的停掉）
    CHECK(rig.pHost->instances().isEmpty());
    CHECK(fc.fnStat(4) == 0);
    REQUIRE(rig.pHost->addInstance(cUp, &strErr) == 1);
    REQUIRE(rig.pHost->saveConfig(&strErr));
    CHECK_FALSE(QFile::exists(strPath + QStringLiteral(".bad")));
    rig.pHost->setConfig(CommPluginsConfig{});
    REQUIRE(rig.pHost->loadConfig(strPath, &strErr));
    REQUIRE(rig.pHost->instances().size() == 1);
    CHECK(rig.info(1).cfg.strLogLevel == QStringLiteral("warning"));
    CHECK(rig.info(1).cfg.objParams.value(QStringLiteral("greeting")).toString() == QStringLiteral("yo"));
    // 20261020 ZJH 删：运行着的先停
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    REQUIRE(rig.pHost->removeInstance(1, &strErr));
    CHECK(rig.pHost->instances().isEmpty());
    CHECK(fc.fnStat(4) == 0);
    CHECK(rig.pHost->instanceLog(1).isEmpty());
    CHECK_FALSE(rig.pHost->removeInstance(1, &strErr));
    // 20261020 ZJH 读坏了的配置：之后存盘先把原文件备份成 .bad（评审 B-M6：现场手改坏了还能修）
    {
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{\"instances\": [ broken");
    }
    CHECK_FALSE(rig.pHost->loadConfig(strPath, &strErr));
    REQUIRE(rig.pHost->addInstance(HostRig::inst(0, "fresh", kCommAccessMonitor), &strErr) > 0);
    REQUIRE(rig.pHost->saveConfig(&strErr));
    QFile fBad(strPath + QStringLiteral(".bad"));
    REQUIRE(fBad.open(QIODevice::ReadOnly));
    CHECK(fBad.readAll().contains("broken"));
    CommPluginsConfig back;
    REQUIRE(loadCommPluginsConfig(strPath, &back, &strErr));
    REQUIRE(back.vecInstances.size() == 1);
    CHECK(back.vecInstances[0].strName == QStringLiteral("fresh"));
}
