// 20261021 ZJH HC13-P2（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R2-1…R2-5）：
// 停线 / 装配的慢等待离开界面线程（ResponsiveWait）、工位先全部喊停再逐个 join、局部循环里的统计与重入。
// 测试进程是 QCoreApplication、doctest 跑在主线程——正好就是 ResponsiveWait 要服务的那条线程
#include <doctest/doctest.h>

#include "CameraPluginHost.h"
#include "HalconEngine.h"
#include "LineRuntime.h"
#include "PluginHost.h"
#include "ResponsiveWait.h"
#include "SolutionAssembler.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QJsonDocument>
#include <QMutex>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <stdexcept>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
using quartz::app::SolutionAssembler;
using quartz::foundation::ResponsiveWait;

namespace {

// 20261021 ZJH 一个**不看停止请求**的慢算子：每轮整睡 nBlockMs（模拟一个卡住的 HALCON 算子——协作式的模板算子一喊停就退，测不出串行 / 并行的差别）
constexpr int kBlockMs = 300;   // 20261021 ZJH 每轮睡多久
class Hc13BlockTool : public ITool {
public:
    QString typeName() const override { return QStringLiteral("Hc13Block"); }
    QString displayName() const override { return QStringLiteral("HC13 阻塞"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<ParamSpec>& paramSpecs() const override { static const QVector<ParamSpec> s_vec; return s_vec; }
    QVector<FieldDesc> outputFields() const override { return {}; }
    bool applyParams(const ParamSet&, QString*) override { return true; }
    ToolStatus run(ToolContext& ctx) override {
        QThread::msleep(kBlockMs);                                  // 20261021 ZJH 整睡，不看 stopRequested
        ctx.table().setScalar(ctx.strNode, QStringLiteral("ok"), {true});
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261021 ZJH 注册表：插件 + 本文件的阻塞算子，进程内只建一次
ToolRegistry& hc13LifeRegistry() {
    static ToolRegistry s_registry;   // 20261021 ZJH 进程内一份
    static bool s_bLoaded = false;    // 20261021 ZJH 只加载一次
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        QString strErr;
        s_registry.registerTool(QStringLiteral("Hc13Block"), [] { return std::unique_ptr<ITool>(new Hc13BlockTool); }, &strErr);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261021 ZJH 一个连续采集工位：一台相机、一个节点（类型可选）
StationDef hc13Station(const QString& strName, const QString& strCamera, const QString& strType) {
    StationDef def;
    QString strErr;
    REQUIRE(def.fromJson(QJsonDocument::fromJson(R"({
        "name": "工位", "cameras": ["Cam"],
        "trigger": {"mode": "Continuous", "timeoutMs": 200},
        "queue": {"capacity": 4, "policy": "DropOldest", "maxAgeMs": 5000},
        "flow": {"nodes": [{"name": "节点", "type": "Template", "params": {}}], "edges": []}
    })").object(), &strErr));
    def.strName = strName;
    def.lstCameras = QStringList{strCamera};
    def.flow.nodes[0].strType = strType;
    return def;
}

// 20261021 ZJH 用例里开 ResponsiveWait 的作用域守卫（不论怎么出去都关掉，别漏给后面的用例）
struct EnableWait {
    EnableWait() { ResponsiveWait::setEnabled(true); }
    ~EnableWait() { ResponsiveWait::setEnabled(false); }
};

// 20261021 ZJH 数收到几个事件（按类型）
class EventCounter : public QObject {
public:
    int nPress = 0;   // 20261021 ZJH 鼠标按下
    int nClose = 0;   // 20261021 ZJH 关窗
protected:
    bool event(QEvent* pEv) override {
        if (pEv->type() == QEvent::MouseButtonPress) ++nPress;
        if (pEv->type() == QEvent::Close) ++nClose;
        return QObject::event(pEv);
    }
};

// 20261021 ZJH 等条件成立（最多 nMaxMs）；等的时候处理事件
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return fn();
}

}   // namespace

TEST_CASE("HC13-responsive-wait: disabled or off the main thread runs inline") {
    REQUIRE_FALSE(ResponsiveWait::enabled());   // 20261021 ZJH 缺省关
    Qt::HANDLE hRan = nullptr;                  // 20261021 ZJH fn 跑在哪条线程
    ResponsiveWait::run([&hRan] { hRan = QThread::currentThreadId(); });
    CHECK(hRan == QThread::currentThreadId());  // 20261021 ZJH 关着：就地
    CHECK_FALSE(ResponsiveWait::active());
    EnableWait on;                              // 20261021 ZJH 开
    Qt::HANDLE hOuter = nullptr;                // 20261021 ZJH 工作线程上调 run：就地
    std::thread worker([&hOuter] {
        Qt::HANDLE hInner = nullptr;
        ResponsiveWait::run([&hInner] { hInner = QThread::currentThreadId(); });
        hOuter = (hInner == QThread::currentThreadId()) ? hInner : nullptr;   // 20261021 ZJH 同一条线程 = 就地
    });
    worker.join();
    CHECK(hOuter != nullptr);
}

TEST_CASE("HC13-responsive-wait: enabled on the main thread runs on another thread while timers keep firing") {
    EnableWait on;                                  // 20261021 ZJH 开
    Qt::HANDLE hRan = nullptr;                      // 20261021 ZJH fn 跑在哪条线程
    std::atomic<bool> bFnDone{false};               // 20261021 ZJH fn 跑完没有
    bool bTimerFiredBeforeDone = false;             // 20261021 ZJH 定时器在 fn 跑完之前就响了（界面线程没冻）
    bool bActiveInTimer = false;                    // 20261021 ZJH 定时器里看 active
    Qt::HANDLE hNested = nullptr;                   // 20261021 ZJH 局部循环里嵌套的 run 跑在哪
    QTimer::singleShot(50, [&] {
        bTimerFiredBeforeDone = !bFnDone.load();
        bActiveInTimer = ResponsiveWait::active();
        ResponsiveWait::run([&hNested] { hNested = QThread::currentThreadId(); });   // 20261021 ZJH 嵌套：就地
    });
    ResponsiveWait::run([&] {
        hRan = QThread::currentThreadId();
        QThread::msleep(400);                       // 20261021 ZJH 慢等待
        bFnDone.store(true);
    });
    CHECK(hRan != QThread::currentThreadId());      // 20261021 ZJH 在临时线程上跑
    CHECK(bTimerFiredBeforeDone);                   // 20261021 ZJH 等的时候主线程的定时器照常响
    CHECK(bActiveInTimer);                          // 20261021 ZJH 局部循环里 active 为真
    CHECK(hNested == QThread::currentThreadId());   // 20261021 ZJH 嵌套的在主线程上就地做
    CHECK_FALSE(ResponsiveWait::active());          // 20261021 ZJH 出来了
}

TEST_CASE("HC13-responsive-wait: exceptions come back to the caller") {
    EnableWait on;
    CHECK_THROWS_AS(ResponsiveWait::run([] { throw std::runtime_error("boom"); }), std::runtime_error);
    CHECK_FALSE(ResponsiveWait::active());          // 20261021 ZJH 深度照样减回来
}

TEST_CASE("HC13-responsive-wait: user input is swallowed during the wait, everything else passes") {
    EnableWait on;
    EventCounter counter;                           // 20261021 ZJH 收事件的对象（不是窗口：关窗不推迟）
    QTimer::singleShot(30, [&counter] {
        QEvent press(QEvent::MouseButtonPress);     // 20261021 ZJH 合成的鼠标按下（自动化脚本 / QTest 的那种）
        QCoreApplication::sendEvent(&counter, &press);
        QEvent close(QEvent::Close);                // 20261021 ZJH 关窗事件发给非窗口对象：照常交
        QCoreApplication::sendEvent(&counter, &close);
    });
    ResponsiveWait::run([] { QThread::msleep(200); });
    CHECK(counter.nPress == 0);                     // 20261021 ZJH 等的时候吞了
    CHECK(counter.nClose == 1);                     // 20261021 ZJH 非窗口对象的关窗照常
    QEvent press(QEvent::MouseButtonPress);         // 20261021 ZJH 等完之后：照常交
    QCoreApplication::sendEvent(&counter, &press);
    CHECK(counter.nPress == 1);
}

TEST_CASE("HC13-stop-all-parallel: stations are all told to stop first, so stopAll waits for the slowest frame, not the sum") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;                    // 20261021 ZJH 模拟相机：小图、快帧（队列一直满着）
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    SolutionAssembler assembler(hc13LifeRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("HC13 停线"));
    for (int i = 0; i < 4; ++i) solution.stations.push_back(hc13Station(QStringLiteral("工位%1").arg(i + 1), QStringLiteral("Sim1"), QStringLiteral("Hc13Block")));   // 20261021 ZJH 四个工位共用一台相机
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    // 20261021 ZJH 等四个工位都跑过至少一轮、队列里都排着帧（停的那一刻每个工位都在跑一帧、身后还有帧）
    REQUIRE(waitFor([&assembler] {
        for (const auto& kv : assembler.collectStats().stations) if (kv.second.nRuns < 1) return false;
        return true;
    }, 5000));
    QThread::msleep(100);                           // 20261021 ZJH 让各工位进入下一帧的中途
    QElapsedTimer t;                                // 20261021 ZJH 量 stopAll
    t.start();
    assembler.stopAll();
    const qint64 nStopMs = t.elapsed();             // 20261021 ZJH 停线耗时
    INFO("stopAll took " << nStopMs << " ms");
    // 20261021 ZJH 逐个喊停（原实现）：工位 1 收尾 ≤ 300 ms 期间工位 2–4 各自又取了下一帧，于是每个都要再整睡一轮——≈ 4 × 300 ms。
    // 先全部喊停：四个同时收尾，≈ 300 ms。阈值取中间
    CHECK(nStopMs < 2 * kBlockMs);
}

TEST_CASE("HC13-stats-during-lifecycle: while the UI thread waits, stats come from the last snapshot and re-entry is refused") {
    REQUIRE(HalconEngine::init(nullptr));
    SimCameraConfig camTemplate;
    camTemplate.nWidth = 64;
    camTemplate.nHeight = 48;
    camTemplate.dFps = 50.0;
    SolutionAssembler assembler(hc13LifeRegistry());
    Solution solution = Solution::makeEmpty(QStringLiteral("HC13 统计"));
    solution.stations.push_back(hc13Station(QStringLiteral("工位1"), QStringLiteral("Sim1"), QStringLiteral("Hc13Block")));
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE(waitFor([&assembler] { const auto s = assembler.collectStats(); return !s.stations.isEmpty() && s.stations.first().second.nRuns >= 1; }, 5000));
    const qint64 nLastCollected = assembler.collectStats().nCollectedUs;   // 20261021 ZJH 停之前最后一份快照的时刻
    EnableWait on;                                  // 20261021 ZJH 界面模式
    bool bTimerRan = false;                         // 20261021 ZJH 局部循环里的定时器跑了
    bool bSnapshot = false;                         // 20261021 ZJH 拿到的是那份快照
    int nStationsInTimer = -1;                      // 20261021 ZJH 重入的拆除 / 停止之后容器里还有几个工位
    QTimer::singleShot(30, [&] {
        bTimerRan = true;
        bSnapshot = assembler.collectStats().nCollectedUs == nLastCollected;
        // 20261021 ZJH 重入的拆除与停止：什么都不做——临时线程此刻正遍历这些容器（没有重入闸的话 releaseAll 会把工位整批析构在它脚下）
        assembler.releaseAll();
        assembler.stopAll();
        nStationsInTimer = static_cast<int>(assembler.stationNames().size());
    });
    assembler.stopAll();                            // 20261021 ZJH 工位在整睡 300 ms：局部循环里定时器先响
    CHECK(bTimerRan);
    CHECK(bSnapshot);
    CHECK(nStationsInTimer == 1);                   // 20261021 ZJH 重入的拆除没拆
    CHECK_FALSE(assembler.started());               // 20261021 ZJH 外层那一次照常停完
    CHECK(assembler.stationNames().size() == 1);    // 20261021 ZJH 容器还在（装配状态，没被拆）
}

TEST_CASE("HC13-line-busy-during-wait: the line runtime reports busy while the UI thread is in a responsive wait") {
    LineRuntime rt;                                 // 20261021 ZJH 没接步骤的运行时
    CHECK_FALSE(rt.busy());                         // 20261021 ZJH 平时不忙
    EnableWait on;
    bool bBusyInWait = false;                       // 20261021 ZJH 局部循环里忙不忙
    QString strWhat;                                // 20261021 ZJH 在忙什么
    QTimer::singleShot(30, [&] { bBusyInWait = rt.busy(); strWhat = rt.busyWhat(); });
    ResponsiveWait::run([] { QThread::msleep(150); });
    CHECK(bBusyInWait);
    CHECK_FALSE(strWhat.isEmpty());
    CHECK_FALSE(rt.busy());                         // 20261021 ZJH 等完不忙
}

// 20261021 ZJH HC13-P4（设计 R4-2）：HalconAcqCamera 的取图线程入口装崩溃守卫、循环外有顶层兜底（真 HALCON 采集接口在用例里起不来，按源码钉住）
TEST_CASE("HC13-halcon-acq-thread-guarded: the grab thread installs the crash guard and catches what escapes the loop") {
    QFile f(QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES) + QStringLiteral("/../src/03相机")).absoluteFilePath(QStringLiteral("HalconAcqCamera.cpp")));
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strSrc = QString::fromUtf8(f.readAll());
    const qsizetype nStart = strSrc.indexOf(QStringLiteral("m_thread = std::thread("));   // 20261021 ZJH 取图线程的入口
    REQUIRE(nStart >= 0);
    const qsizetype nEnd = strSrc.indexOf(QStringLiteral("return true;"), nStart);          // 20261021 ZJH 到 startGrab 的返回为止
    REQUIRE(nEnd > nStart);
    const QString strEntry = strSrc.mid(nStart, nEnd - nStart);
    const qsizetype nGuard = strEntry.indexOf(QStringLiteral("CrashGuard::installForCurrentThread()"));
    const qsizetype nLoop = strEntry.indexOf(QStringLiteral("grabLoop();"));
    CHECK(nGuard >= 0);
    CHECK(nLoop > nGuard);                                     // 20261021 ZJH 先装守卫再进循环
    CHECK(strEntry.indexOf(QStringLiteral("catch (...)")) > nLoop);   // 20261021 ZJH 循环外有兜底
    CHECK(strEntry.contains(QStringLiteral("m_bDeviceLost.store(true)")));   // 20261021 ZJH 兜住之后转断开（交监视器重连）
}

TEST_CASE("HC13-build-with-wait-enabled: a plugin camera opened off the UI thread runs and stops normally") {
    REQUIRE(HalconEngine::init(nullptr));
    CameraPluginHost host;                          // 20261021 ZJH 假插件相机（Fake 品牌）
    REQUIRE(host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")) >= 1);
    REQUIRE(host.brands().contains(QStringLiteral("Fake")));
    SolutionAssembler assembler(hc13LifeRegistry(), &host);
    Solution solution = Solution::makeEmpty(QStringLiteral("HC13 插件相机"));
    QJsonObject camJson;
    camJson.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    solution.cameras.insert(QStringLiteral("Cam1"), camJson);
    solution.stations.push_back(hc13Station(QStringLiteral("工位1"), QStringLiteral("Cam1"), QStringLiteral("Template")));
    std::atomic<int> nRecords{0};                   // 20261021 ZJH 收到几条记录
    EnableWait on;                                  // 20261021 ZJH 界面模式：open 与停线都在临时线程上
    QString strErr;
    REQUIRE_MESSAGE(assembler.build(solution, SimCameraConfig(), &strErr), strErr.toStdString());
    assembler.setPublisher([&nRecords](const RunRecord&) { ++nRecords; });
    REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
    CHECK(waitFor([&nRecords] { return nRecords.load() >= 2; }, 5000));   // 20261021 ZJH 在出帧
    assembler.stopAll();
    CHECK_FALSE(assembler.started());
    const int nAfterStop = nRecords.load();         // 20261021 ZJH 停完之后不再来
    QThread::msleep(100);
    CHECK(nRecords.load() == nAfterStop);
}
