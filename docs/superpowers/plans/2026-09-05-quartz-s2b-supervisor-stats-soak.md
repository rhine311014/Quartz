# S2-b 监视与长跑 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 让 Quartz 在相机掉线时自动重连并在界面标红，把池、队列、工位、看门狗的统计汇聚上屏，接通看门狗告警与软触发超时报警的出口，并提供 `--soak` 无头连跑模式按设计 §10 的判据出结论。

**Architecture:** 新增 `RuntimeStats` 聚合结构由装配器 `collectStats()` 填充；`CameraSupervisor` 在 `quartz_vision` 里只认回调（连接判据、最近帧时刻、重启函数），不认识装配器；装配器把 `startAll` 的相机段拆成 `startCamera/stopCamera` 供重连复用，并用一把相机控制互斥量把主线程与监视线程的控制调用串行化；界面新增浮动 `StatsPanel` 与 `RailBar::setStationAlarm`，全部经 `std::function` 注入，窗口仍不认识装配器；`--soak` 复用 `HeadlessRunner`，判据抽成纯函数 `soakVerdict()` 可离线测试。

**Tech Stack:** C++20 / MSVC 14.52 / Qt 6.10.1 / HALCON 26.05 / CMake preset `vs2026` + build preset `debug` / doctest / 假相机插件 `quartz_cam_fake.dll`（`Disconnect=1` / `Reconnect=1` 钩子）

**Spec:** `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（本计划覆盖 §5.4、§7、§8、§10、§11 的 `TestCameraSupervisor`、§12 验收记录；S2-a 已交付 §3–§6、§9）

## Global Constraints

- 回答与文档简体中文；标识符英文；注释中文、`20260905 ZJH` 开头、讲为什么；行尾注释与代码间至少两个空格；多行注释用 `//`。
- 零警告（`/W4 /permissive- /utf-8`）。基线用例 **158 跑 + 1 skip**（含另一并行工作流的用例，以实测为准），只许增不许减。
- 构建 `cmake --build --preset debug`；测试 `build/Debug/quartz_tests.exe`；无头 `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20`。
- **分层不破**：`MainWindow` 只接受 `std::function` 注入，不持装配器指针（S1-b 启停按钮、S2-a 的先例）；`CameraSupervisor` 在 `03相机` 内只认回调；`quartz_ui` 不链 `10应用`。
- **相机控制串行化**：`ICamera` 契约要求 open/close/startGrab/stopGrab 由一条控制线程串行调用。监视线程重连时必须经装配器的 `startCamera/stopCamera`，两者与 `startAll/stopAll` 共用 `m_cameraCtrlMutex`；`stopAll` 先停监视器再停相机，重连绝不与停机交叠。
- **看门狗只报警不处置**（`Watchdog.h` 类注释）；处置全在 `CameraSupervisor`。
- **无帧判掉线只在 Continuous 模式**（设计 §5.4）；帧周期来源顺序：相机段 `expectedFps` → `features.AcquisitionFrameRate` → 兜底 5 fps（与 S2-a 终审修复波给看门狗定的同源；本计划 T2 把设计 §5.4「三者都取不到时判据整体失效」改成「兜底 5 fps」以保持一致）。
- 退避 1 s → 2 s → 4 s → 8 s → 10 s 封顶，无限重试；重连成功后重放 feature（`PluginCamera::open()` 自带）+ 触发序列 + `startGrab`。
- 日志节流走既有 `LogThrottle`（`src/01视觉内核/LogThrottle.h`），同类每秒最多一条，条目带累计次数。
- DEVLOG：每次修改后在 `## [2026-09-05]` 段顶部加条目（改前重读、最小 Edit），时间用 `date "+%H:%M"`。
- 一次性文件放 `.tmp_test/s2b-<task>/`，结束删自己的子目录。
- **git**：同一工作树有另一会话并行提交工具算子；**绝不 `git add -A`/`.`/目录**，只 add 具体路径；共享文件（`DEVLOG.md`、`src/tests/CMakeLists.txt`、顶层 `CMakeLists.txt`）改前重读、最小 Edit、提交前 `git diff --staged --stat` 复核；不 push；提交末尾 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；含中文路径用 `git -c core.quotepath=false`。
- 动既有类前必须先 Read 头文件（CLAUDE.md 陷阱 7）。

## File Structure

| 文件 | 责任 |
|---|---|
| `src/01视觉内核/RuntimeStats.h` | 聚合结构 `CameraStats` / `RuntimeStats`（纯数据，无逻辑） |
| `src/10应用/SolutionAssembler.h/.cpp` | `startCamera/stopCamera/restartCamera`、`collectStats()`、`m_cameraCtrlMutex`、相机 → 工位映射、fps 滑窗、监视器装配 |
| `src/03相机/CameraSupervisor.h/.cpp` | 监视线程：判据、退避、状态机、状态回调；只认回调 |
| `src/07适配层/AlarmBridge.h/.cpp` | 把看门狗回调线程 / 监视线程的告警投递到主线程的 QObject（信号 `alarm`、`cameraLink`） |
| `src/01视觉内核/StationRunner.cpp` | `publishTimeout` 处加节流 Warn 日志 |
| `src/09界面/运行画面/StatsPanel.h/.cpp` | 浮动统计面板，1 s 刷新，`std::function<RuntimeStats()>` 注入 |
| `src/09界面/运行画面/RailBar.h/.cpp` | `setStationAlarm(strStation, strText)`：工位点标红 + 提示 |
| `src/09界面/运行画面/MainWindow.h/.cpp` | `setStatsProvider`、统计按钮、超时状态栏文字、相机离线标红接线 |
| `src/10应用/CommandLine.h/.cpp` | `--soak <分钟>` |
| `src/10应用/SoakVerdict.h/.cpp` | 采样序列 → 判据结论（纯函数，可测） |
| `src/10应用/HeadlessRunner.cpp` | soak 循环：每 10 s 采样打印，结束总表与退出码；看门狗回调接线 |
| `src/10应用/main.cpp` | 看门狗回调、监视器启停、StatsPanel 注入 |
| `src/tests/TestRuntimeStats.cpp`、`TestCameraSupervisor.cpp`、`TestAlarmBridge.cpp`、`TestSoakVerdict.cpp` | 见各任务 |
| `docs/验收记录-S2b.md` | 收尾 |

---

### Task 1: RuntimeStats 与装配器的相机启停拆分

**Files:**
- Create: `src/01视觉内核/RuntimeStats.h`
- Modify: `src/10应用/SolutionAssembler.h`, `src/10应用/SolutionAssembler.cpp`
- Create: `src/tests/TestRuntimeStats.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`（若头文件需登记）, `src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes：`foundation::BlockPoolStats`、`foundation::QueueStats`、`vision::StationStats`、`foundation::Watchdog::snapshot()`、`PluginCamera::stats()/isConnected()`、`SimCamera::poolStats()/framesProduced()`。
- Produces：

```cpp
// src/01视觉内核/RuntimeStats.h
#pragma once
#include "ByteBlockPool.h"
#include "BoundedQueue.h"
#include "StationRunner.h"
#include "Watchdog.h"
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// 20260905 ZJH 一台相机的上屏统计（S2 设计 §7）。strState 三选一："Connected" / "Reconnecting" / "Offline"，
// 由监视器写、collectStats 读；S2-a 只有 Connected
struct CameraStats {
    QString strName, strBrand, strModel, strSerial;
    QString strState = QStringLiteral("Connected");
    int     nReconnects = 0;              // 累计重连成功次数
    int     nAttempt    = 0;              // 当前重连第几次（Connected 时为 0）
    quint64 nFrames = 0, nLostPacket = 0, nPoolStarved = 0, nSpscDropped = 0;
    double  dFps = 0.0;                   // 最近 10 秒滑动窗口内的实测帧率
    foundation::BlockPoolStats pool;
};

struct RuntimeStats {
    QVector<CameraStats>                                   cameras;
    QVector<QPair<QString, foundation::QueueStats>>        queues;      // 工位名 → 队列
    QVector<QPair<QString, StationStats>>                  stations;
    QVector<foundation::Watchdog::WorkerStatus>            workers;
    QMap<QString, QStringList>                             cameraStations;   // 相机名 → 消费它的工位（界面标红用）
    qint64                                                 nCollectedUs = 0;
};

}
```

装配器新增（都在 `SolutionAssembler.h`）：

```cpp
    // 20260905 ZJH S2-b：相机级启停，startAll/stopAll 与监视器的重连共用；四个函数都在 m_cameraCtrlMutex 内执行整段，
    // 保证 ICamera 契约要求的「控制调用串行」在主线程与监视线程之间也成立
    bool startCamera(const QString& strCamera, QString* pErr);    // 触发序列下发 + startGrab（扇出 lambda 同 startAll）
    void stopCamera(const QString& strCamera);                    // stopGrab
    bool restartCamera(const QString& strCamera, QString* pErr);  // stopGrab → close → open(serial) → startCamera
    RuntimeStats collectStats();                                  // 任意线程可调（各统计源自带锁/原子）
    void setCameraState(const QString& strCamera, const QString& strState, int nAttempt, int nReconnects);   // 监视器写
```

- [ ] **Step 1：写失败的用例**

`src/tests/TestRuntimeStats.cpp`（用回放方案 + Sim 相机即可，不需要插件）：

```cpp
#include "SolutionAssembler.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include "PluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QThread>

using namespace quartz;
using namespace quartz::app;
using namespace quartz::vision;

// 20260905 ZJH 与 TestSolutionAssembler 同款装配：合成图 Sim 相机、一个 Continuous 工位、模板算子
static Solution makeSimSolution() {
    // 20260905 ZJH makeDefault = 工位「工位1」+ 相机 Sim1（合成图）+ Continuous + 一个模板节点（Solution.h:46），不依赖 HALCONEXAMPLES；
    // 模板算子来自 plugins/tools，所以用例开头要 loadAll
    return Solution::makeDefault();
}

TEST_CASE("collectStats 汇聚相机、队列、工位与看门狗") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    SolutionAssembler assembler(registry);
    SimCameraConfig tmpl;
    QString strErr;
    Solution solution = makeSimSolution();
    REQUIRE_MESSAGE(assembler.build(solution, tmpl, &strErr), strErr.toStdString());
    REQUIRE(assembler.startAll(&strErr));
    QThread::msleep(400);
    const RuntimeStats st = assembler.collectStats();
    assembler.stopAll();

    REQUIRE(st.cameras.size() == 1);
    CHECK(st.cameras[0].strBrand == QStringLiteral("Sim"));
    CHECK(st.cameras[0].strState == QStringLiteral("Connected"));
    CHECK(st.cameras[0].nFrames >= 1u);
    CHECK(st.cameras[0].pool.nTotal > 0);
    REQUIRE(st.queues.size() == st.stations.size());
    CHECK(st.stations.size() >= 1);
    CHECK(st.cameraStations.value(st.cameras[0].strName).size() >= 1);
    CHECK(st.nCollectedUs > 0);
    // 20260905 ZJH 看门狗快照里至少有工位线程一条（WorkerHost 自动登记）
    bool bFound = false;
    for (const auto& w : st.workers) if (w.strName.contains(QStringLiteral("工位")) || w.nPeriodMs > 0) bFound = true;
    CHECK(bFound);
}

TEST_CASE("fps 滑窗：两次采样间隔内按帧数差算") {
    ToolRegistry registry;
    SolutionAssembler assembler(registry);
    SimCameraConfig tmpl; tmpl.dFps = 20.0;
    QString strErr;
    Solution solution = makeSimSolution();
    REQUIRE(assembler.build(solution, tmpl, &strErr));
    REQUIRE(assembler.startAll(&strErr));
    (void)assembler.collectStats();          // 第一次采样只登记基准
    QThread::msleep(1000);
    const RuntimeStats st = assembler.collectStats();
    assembler.stopAll();
    // 20260905 ZJH 20 fps 的 Sim 相机一秒约 20 帧；允许 ±50% 的时序余量，只证明滑窗在算而不是常 0
    CHECK(st.cameras[0].dFps > 8.0);
    CHECK(st.cameras[0].dFps < 40.0);
}

TEST_CASE("startCamera/stopCamera 可单独对一台相机反复调用") {
    ToolRegistry registry;
    SolutionAssembler assembler(registry);
    SimCameraConfig tmpl;
    QString strErr;
    Solution solution = makeSimSolution();
    REQUIRE(assembler.build(solution, tmpl, &strErr));
    REQUIRE(assembler.startAll(&strErr));
    const QString strCam = assembler.collectStats().cameras[0].strName;
    assembler.stopCamera(strCam);
    const quint64 nBefore = assembler.collectStats().cameras[0].nFrames;
    QThread::msleep(300);
    CHECK(assembler.collectStats().cameras[0].nFrames == nBefore);   // 停了就不涨
    REQUIRE(assembler.startCamera(strCam, &strErr));
    QThread::msleep(300);
    CHECK(assembler.collectStats().cameras[0].nFrames > nBefore);    // 重启后继续涨
    assembler.stopAll();
}
```

Run: `cmake --build --preset debug --target quartz_tests`
Expected: FAIL（`RuntimeStats.h` 不存在、`collectStats` 未声明）。

- [ ] **Step 2：实现**

1. `RuntimeStats.h` 按上文原样。
2. `SolutionAssembler`：加 `QMutex m_cameraCtrlMutex`；把 `startAll()` 里「按触发模式下发序列 + `startGrab(扇出 lambda)`」那一段原样搬进 `startCamera(strCam, pErr)`，`startAll` 改为对每台相机调它；`stopAll` 里先（T2 起）停监视器、再对每台相机 `stopCamera`。`restartCamera`：锁内 `stopGrab → close → open(spec.strSerial / Sim 的 strCam)` → `startCamera` 的锁内版本（避免递归锁：把无锁实现拆成 `startCameraLocked`）。
3. 每台相机存一份 `CameraRuntime{ CameraSpec spec; QString strState; int nAttempt, nReconnects; QVector<QPair<qint64,quint64>> vecFpsWindow; }`（`std::map<QString, CameraRuntime>`），`collectStats()` 用它填 `CameraStats`：`PluginCamera` 走 `dynamic_cast` 取 `stats()`/`isConnected()`，`SimCamera` 走 `framesProduced()/poolStats()`；fps = 滑窗内最早与最新两点的帧数差 / 时间差，窗口只保留最近 10 s 的采样点，第一次采样返回 0。
4. `cameraStations` 直接从 `m_mapFanout` 导出（`FanoutTarget.pRunner->def().strName`）。
5. `setCameraState` 只写 `CameraRuntime` 的三个字段（锁 `m_statsMutex`，与相机控制锁分开——统计读不该被重连卡住）。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例 +3；零警告；无头 `pass=20`。

```bash
git add "src/01视觉内核/RuntimeStats.h" src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp src/tests/TestRuntimeStats.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(app): 运行统计汇聚与相机级启停拆分"
```

---

### Task 2: CameraSupervisor 掉线重连

**Files:**
- Create: `src/03相机/CameraSupervisor.h`, `src/03相机/CameraSupervisor.cpp`
- Modify: `src/10应用/SolutionAssembler.h/.cpp`（装配监视器：`attachSupervisor()`；`stopAll` 先停它）
- Modify: `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md` §5.4（帧周期兜底 5 fps 的措辞）
- Create: `src/tests/TestCameraSupervisor.cpp`
- Modify: `src/01视觉内核/CMakeLists.txt`（`QZ_CAMERA_DIR` 源文件组）, `src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes：Task 1 的 `restartCamera`、`setCameraState`；`PluginCamera::isConnected()/stats().nLastFrameUs`；`foundation::WorkerHost`。
- Produces：

```cpp
// src/03相机/CameraSupervisor.h
#pragma once
#include "WorkerHost.h"
#include <QMutex>
#include <QString>
#include <QVector>
#include <functional>
#include <map>
#include <memory>

namespace quartz::vision {

enum class CameraLink { Connected, Reconnecting };

// 20260905 ZJH 一台被监视的相机（S2 设计 §5.4）。全部是回调：监视器不认识 ICamera、更不认识装配器，
// 判据与处置都由装配层用 lambda 装进来，测试用假回调就能覆盖状态机与退避
struct SupervisedCamera {
    QString                        strName;
    std::function<bool()>          fnIsConnected;
    std::function<qint64()>        fnLastFrameUs;      // 0 = 还没出过帧
    qint64                         nSilenceLimitUs = 0; // 0 = 不用无帧判据（触发模式）；连续模式 = max(3×帧周期, 3 s)
    std::function<bool(QString*)>  fnRestart;          // 装配器的 restartCamera
};

class CameraSupervisor {
public:
    using StateFn = std::function<void(const QString& strCam, CameraLink state, int nAttempt, int nReconnects, const QString& strDetail)>;
    CameraSupervisor();
    ~CameraSupervisor();
    void add(const SupervisedCamera& cam);        // start 之前调
    void setStateCallback(StateFn fn);            // 监视线程上回调；接收方自己投递到界面线程
    bool start(int nCheckIntervalMs = 500);       // WorkerHost 线程，登记看门狗 "camsup"
    void stop();
    void checkNow();                              // 20260905 ZJH 测试用：在调用线程同步跑一轮判据与处置
    CameraLink stateOf(const QString& strCam) const;
    int        attemptsOf(const QString& strCam) const;
    int        reconnectsOf(const QString& strCam) const;
    static qint64 backoffMs(int nAttempt);        // 1→1000, 2→2000, 3→4000, 4→8000, ≥5→10000
private:
    class Worker; friend class Worker;
    void checkOne(const QString& strName, qint64 nNowUs);
    struct Entry { SupervisedCamera cam; CameraLink state = CameraLink::Connected; int nAttempt = 0; int nReconnects = 0; qint64 nNextTryUs = 0; qint64 nStartedGrabUs = 0; };
    std::map<QString, Entry>                m_mapEntries;
    mutable QMutex                          m_mutex;
    StateFn                                 m_fnState;
    std::unique_ptr<foundation::WorkerHost> m_pHost;
};

}
```

- [ ] **Step 1：写失败的用例**

`src/tests/TestCameraSupervisor.cpp`（全部用假回调，不碰相机，毫秒级跑完）：

```cpp
#include "CameraSupervisor.h"
#include "Clock.h"
#include <doctest/doctest.h>
#include <atomic>

using namespace quartz::vision;
using quartz::foundation::nowUs;

TEST_CASE("退避表") {
    CHECK(CameraSupervisor::backoffMs(1) == 1000);
    CHECK(CameraSupervisor::backoffMs(2) == 2000);
    CHECK(CameraSupervisor::backoffMs(3) == 4000);
    CHECK(CameraSupervisor::backoffMs(4) == 8000);
    CHECK(CameraSupervisor::backoffMs(5) == 10000);
    CHECK(CameraSupervisor::backoffMs(40) == 10000);
}

TEST_CASE("isConnected 为假 → Reconnecting → 退避后重试 → 成功回 Connected 并计数") {
    std::atomic<bool> bConnected{true};
    std::atomic<int>  nRestarts{0};
    std::atomic<bool> bRestartOk{false};
    CameraSupervisor sup;
    SupervisedCamera cam;
    cam.strName = QStringLiteral("Cam1");
    cam.fnIsConnected = [&] { return bConnected.load(); };
    cam.fnLastFrameUs = [] { return nowUs(); };
    cam.nSilenceLimitUs = 0;
    cam.fnRestart = [&](QString*) { ++nRestarts; if (bRestartOk.load()) { bConnected = true; return true; } return false; };
    sup.add(cam);
    QVector<CameraLink> vecStates;
    sup.setStateCallback([&](const QString&, CameraLink s, int, int, const QString&) { vecStates.push_back(s); });

    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Connected);
    bConnected = false;
    sup.checkNow();                                          // 判掉线：进 Reconnecting，第 1 次重试要等 1 s
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Reconnecting);
    CHECK(nRestarts.load() == 0);                            // 退避未到，不该立刻重启
    sup.checkNow();
    CHECK(nRestarts.load() == 0);
    // 20260905 ZJH 用例不真等 1 秒：CameraSupervisor 暴露一个测试钩子把「下次重试时刻」拨到过去
    sup.forceDueForTests(QStringLiteral("Cam1"));
    sup.checkNow();                                          // 第 1 次重试，失败
    CHECK(nRestarts.load() == 1);
    CHECK(sup.attemptsOf(QStringLiteral("Cam1")) == 1);
    sup.forceDueForTests(QStringLiteral("Cam1"));
    bRestartOk = true;
    sup.checkNow();                                          // 第 2 次重试，成功
    CHECK(nRestarts.load() == 2);
    CHECK(sup.stateOf(QStringLiteral("Cam1")) == CameraLink::Connected);
    CHECK(sup.attemptsOf(QStringLiteral("Cam1")) == 0);
    CHECK(sup.reconnectsOf(QStringLiteral("Cam1")) == 1);
    REQUIRE(vecStates.size() >= 2);
    CHECK(vecStates.front() == CameraLink::Reconnecting);
    CHECK(vecStates.back() == CameraLink::Connected);
}

TEST_CASE("连续模式：超过静默上限判掉线；触发模式（上限 0）永不按无帧判") {
    std::atomic<qint64> nLast{nowUs()};
    CameraSupervisor sup;
    SupervisedCamera cont; cont.strName = QStringLiteral("C"); cont.fnIsConnected = [] { return true; };
    cont.fnLastFrameUs = [&] { return nLast.load(); }; cont.nSilenceLimitUs = 3000 * 1000; cont.fnRestart = [](QString*) { return true; };
    SupervisedCamera trig = cont; trig.strName = QStringLiteral("T"); trig.nSilenceLimitUs = 0;
    sup.add(cont); sup.add(trig);
    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("C")) == CameraLink::Connected);
    nLast = nowUs() - 5000 * 1000;                           // 5 秒没帧
    sup.checkNow();
    CHECK(sup.stateOf(QStringLiteral("C")) == CameraLink::Reconnecting);
    CHECK(sup.stateOf(QStringLiteral("T")) == CameraLink::Connected);
}

TEST_CASE("监视线程起停，看门狗登记 camsup") {
    CameraSupervisor sup;
    REQUIRE(sup.start(100));
    // 20260905 ZJH 不能用 stateOf()：它对未登记的名字也返回 Ok（Watchdog.h 注释），断言会空过；查快照里有没有这个名字
    bool bFound = false;
    for (const auto& w : quartz::foundation::Watchdog::instance().snapshot()) if (w.strName == QStringLiteral("camsup")) bFound = true;
    CHECK(bFound);
    sup.stop();
    bFound = false;
    for (const auto& w : quartz::foundation::Watchdog::instance().snapshot()) if (w.strName == QStringLiteral("camsup")) bFound = true;
    CHECK_FALSE(bFound);
}
```

`forceDueForTests(strCam)` 加进公开接口（注释标明测试用：把 `nNextTryUs` 置 0）。

Run: 构建测试目标。Expected: FAIL。

- [ ] **Step 2：实现**

`checkOne` 的判据：`bDown = !fnIsConnected() || (nSilenceLimitUs > 0 && nLast > 0 && nNow - nLast > nSilenceLimitUs)`；**刚 start/重启后未出过帧时（`nLast == 0`）以 `nStartedGrabUs` 起算**，避免起步空窗被判掉线。状态机：Connected 且 bDown → Reconnecting，`nAttempt=0`，`nNextTryUs = now + backoff(1)`，回调；Reconnecting 且 `now >= nNextTryUs` → `++nAttempt`，调 `fnRestart`（**锁外**调用——重启会拿装配器的相机控制锁并可能耗时数秒；回调期间别持 `m_mutex`），成功 → Connected、`nAttempt=0`、`++nReconnects`、`nStartedGrabUs=now`、Info 日志、回调；失败 → `nNextTryUs = now + backoff(nAttempt+1)`、Warn 日志（走 `LogThrottle`，键 = 相机名）。`Worker` 抄 `SimCamera::SimWorker`：`QTimer` 在 `onStarted` 建，`beat()` 后对每台调 `checkOne`。

装配器：`attachSupervisor()` 在 `startAll` 成功后建 `CameraSupervisor`，每台相机 `add`：`fnIsConnected` 对 `PluginCamera` 用 `isConnected()`，Sim 恒真；`fnLastFrameUs` 用 `stats().nLastFrameUs`（Sim 用 `framesProduced()` 变化的时刻——简化：Sim 返回 `nowUs()`，即 Sim 不做无帧判据）；`nSilenceLimitUs` 仅当该相机对应工位 `Continuous` 时 = `max(3 × 1e6 / fps, 3e6)`；`fnRestart = [this, strCam](QString* e) { return restartCamera(strCam, e); }`；状态回调 → `setCameraState` + 转发给外部（`setCameraLinkCallback(fn)` 供 main.cpp 接 AlarmBridge）。`stopAll` 顺序：`m_pSupervisor->stop()` → 相机 → 工位。

设计 §5.4「三者都取不到时这条判据整体失效」改为「兜底 5 fps（与看门狗周期同源）」。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例 +4；零警告。

```bash
git add "src/03相机/CameraSupervisor.h" "src/03相机/CameraSupervisor.cpp" src/10应用/SolutionAssembler.h src/10应用/SolutionAssembler.cpp "src/01视觉内核/CMakeLists.txt" src/tests/TestCameraSupervisor.cpp src/tests/CMakeLists.txt docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md DEVLOG.md
git commit -m "feat(camera): 相机监视器——掉线判据、指数退避重连与状态回调"
```

---

### Task 3: 告警出口——看门狗回调、软触发超时报警、AlarmBridge

**Files:**
- Create: `src/07适配层/AlarmBridge.h`, `src/07适配层/AlarmBridge.cpp`
- Modify: `src/01视觉内核/StationRunner.cpp`（`publishTimeout` 节流 Warn）
- Modify: `src/10应用/main.cpp`, `src/10应用/HeadlessRunner.cpp`（`Watchdog::setCallback` 接线；HeadlessRunner 记 Alarm 计数供 soak 判据）
- Create: `src/tests/TestAlarmBridge.cpp`
- Modify: `src/07适配层/CMakeLists.txt`（或 `quartz_ui` 源文件组）, `src/tests/CMakeLists.txt`

**Interfaces:**
- Produces：

```cpp
// src/07适配层/AlarmBridge.h
#pragma once
#include "CameraSupervisor.h"
#include "Watchdog.h"
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20260905 ZJH 告警桥（S2 设计 §8）：看门狗巡检线程与相机监视线程的回调都不在主线程，界面对象只能在主线程碰。
// 桥挂在主线程，两个 post* 从任意线程调，内部 QMetaObject::invokeMethod(Qt::QueuedConnection) 投递后再发信号
class AlarmBridge : public QObject {
    Q_OBJECT
public:
    explicit AlarmBridge(QObject* pParent = nullptr);
    void postWatchdog(const QString& strWorker, foundation::Watchdog::State state, qint64 nSilentMs);   // 任意线程
    void postCameraLink(const QString& strCam, vision::CameraLink link, int nAttempt, int nReconnects, const QString& strDetail);   // 任意线程
signals:
    void watchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs);     // 主线程；nState = Watchdog::State 的整数值
    void cameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail);
};

}
```

- [ ] **Step 1：写失败的用例**

`src/tests/TestAlarmBridge.cpp`：

```cpp
#include "AlarmBridge.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QThread>

using namespace quartz;

TEST_CASE("告警桥把工作线程的回调投递到主线程") {
    ui::AlarmBridge bridge;
    QSignalSpy spyWd(&bridge, &ui::AlarmBridge::watchdogAlarm);
    QSignalSpy spyCam(&bridge, &ui::AlarmBridge::cameraLinkChanged);
    QThread* pThread = QThread::create([&bridge] {
        bridge.postWatchdog(QStringLiteral("cam:Cam1"), foundation::Watchdog::State::Alarm, 12345);
        bridge.postCameraLink(QStringLiteral("Cam1"), vision::CameraLink::Reconnecting, 2, 0, QStringLiteral("isConnected=false"));
    });
    pThread->start(); pThread->wait();
    QElapsedTimer t; t.start();
    while (t.elapsed() < 1000 && (spyWd.isEmpty() || spyCam.isEmpty())) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE(spyWd.size() == 1);
    CHECK(spyWd[0][0].toString() == QStringLiteral("cam:Cam1"));
    CHECK(spyWd[0][1].toInt() == static_cast<int>(foundation::Watchdog::State::Alarm));
    REQUIRE(spyCam.size() == 1);
    CHECK(spyCam[0][1].toBool() == false);
    CHECK(spyCam[0][2].toInt() == 2);
    delete pThread;
}

TEST_CASE("软触发超时的 Warn 日志被节流：连续 20 次超时不超过 2 条日志") {
    // 20260905 ZJH 直接测 LogThrottle 的用法与 StationRunner::publishTimeout 相同的键与窗口（1 s）；
    // 真正的 StationRunner 超时链已有 TestStationRunner 覆盖，这里只证明节流参数
    vision::LogThrottle throttle(1000 * 1000);   // 20260905 ZJH explicit LogThrottle(qint64 nWindowUs)，缺省 5 s，这里用 1 s 窗口
    int nLogged = 0, nSuppressed = 0;
    const qint64 nBase = 1000000;
    for (int i = 0; i < 20; ++i) {
        int nSup = 0;
        if (throttle.shouldLog(QStringLiteral("timeout:工位1"), 1, nBase + i * 10000, &nSup)) ++nLogged;
        nSuppressed = nSup;
    }
    CHECK(nLogged <= 2);
    CHECK(nSuppressed >= 18);
}
```

Run: 构建测试目标。Expected: FAIL。

- [ ] **Step 2：实现**

1. `AlarmBridge` 按头文件；`post*` 用 `QMetaObject::invokeMethod(this, [=]{ emit ...; }, Qt::QueuedConnection)`。**`Q_DECLARE_METATYPE` 与 `qRegisterMetaType` 不需要**——lambda 投递不经元类型系统。
2. `StationRunner::publishTimeout`：类里加 `LogThrottle m_throttle{1000 * 1000}`，超时处 `if (m_throttle.shouldLog("timeout:" + 工位名, 1, nowUs(), &nSup)) QZ_LOGW("Station", "软触发超时 ... （期间抑制 %n 条）")`；正常出帧处 `noteOk`（读 `LogThrottle.h` 的 `noteOk` 语义）。
3. `main.cpp`：建 `AlarmBridge alarmBridge`（主线程），`Watchdog::instance().setCallback([&](name, state, ms){ if (state == Alarm) QZ_LOGE(...); alarmBridge.postWatchdog(...); })`；装配器 `setCameraLinkCallback` → `alarmBridge.postCameraLink`。窗口的接线在 Task 4。**退出前 `Watchdog::instance().setCallback(nullptr)`**，否则桥析构后巡检线程还可能回调到悬垂引用。
4. `HeadlessRunner.cpp`：`setCallback` 记 `std::atomic<int> nAlarms`（Alarm 计数）并写日志；结束打印 `watchdogAlarms=N`；同样退出前清回调。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例 +2；零警告；无头 `pass=20` 且输出多一行 `watchdogAlarms=0`。

```bash
git add "src/07适配层/AlarmBridge.h" "src/07适配层/AlarmBridge.cpp" "src/07适配层/CMakeLists.txt" "src/01视觉内核/StationRunner.cpp" "src/01视觉内核/StationRunner.h" src/10应用/main.cpp src/10应用/HeadlessRunner.cpp src/tests/TestAlarmBridge.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(ui): 告警桥——看门狗与相机链路告警投递主线程，超时日志节流"
```

---

### Task 4: StatsPanel 与界面标红

**Files:**
- Create: `src/09界面/运行画面/StatsPanel.h`, `src/09界面/运行画面/StatsPanel.cpp`
- Modify: `src/09界面/运行画面/RailBar.h/.cpp`（`setStationAlarm`）
- Modify: `src/09界面/运行画面/MainWindow.h/.cpp`（`setStatsProvider`、统计按钮、超时状态栏文字、`onCameraLinkChanged`、`onWatchdogAlarm`）
- Modify: `src/10应用/main.cpp`（注入 `collectStats`，连 `AlarmBridge` 信号到窗口槽）
- Modify: `src/09界面/CMakeLists.txt`（源文件组）

**Interfaces:**
- Consumes：Task 1 的 `RuntimeStats`、Task 3 的 `AlarmBridge` 信号。
- Produces：
  - `MainWindow::setStatsProvider(std::function<vision::RuntimeStats()> fn)`；`public slots: void onCameraLinkChanged(const QString&, bool, int, int, const QString&)`、`void onWatchdogAlarm(const QString&, int, qint64)`。
  - `RailBar::setStationAlarm(const QString& strStation, const QString& strText)`（空串清除；有告警时该工位点画红底并作 tooltip，优先级高于 bLastOk 的着色）。
  - `StatsPanel`：`QWidget`，`setProvider(fn)`，`setVisible` 时起 1 s `QTimer`，隐藏时停；四个分组用 `QTreeWidget`（相机 / 队列 / 工位 / 看门狗），每行「名称 | 值」；相机行 `strState != "Connected"` 时整行红字并显示「离线（重连中，第 N 次）」；看门狗行 `state != Ok` 红字。

- [ ] **Step 1：实现（无自动化用例——原生 HWindow 与 QWidget 无法离屏构造，S1-b 裁定 4 同款，闸门 = 零警告 + 全量仍绿 + 12 秒界面冒烟 + 人工验收）**

1. `StatsPanel` 抄 `PropertyDrawer` 的浮层做法（`MainWindow.cpp:583` 的 `setGeometry` 放在 `resizeEvent` 里，与抽屉并排靠右下或左下，宽 360、高不超过视图一半）；默认隐藏；「统计」浮动按钮与 `属性` 按钮同排。
2. `RailBar::setStationAlarm`：`QMap<QString, QString> m_mapAlarm`；绘制工位点时若有告警：红底白字「!」；tooltip = 文本。
3. `MainWindow::onCameraLinkChanged`：用 `m_fnStats()` 取 `cameraStations` 找出该相机的工位，`bConnected=false` 时对每个工位 `setStationAlarm(工位, "相机 X 离线（重连中，第 N 次）")`，为真时清除并在状态栏临时提示「相机 X 已恢复（第 M 次重连）」；`onWatchdogAlarm`：`nState == Alarm` 时状态栏临时提示「看门狗告警：<worker> 已静默 <ms> ms」。
4. 软触发超时的报警文字：`onFlushed` 里若 `counters.nTimeouts` 比上次增加，状态栏临时提示「工位 X 软触发超时（累计 N）」（临时提示走 S1-b 的 sticky 机制，自清）。
5. `main.cpp`：`window.setStatsProvider([&assembler]{ return assembler.collectStats(); })`；`QObject::connect(&alarmBridge, &AlarmBridge::cameraLinkChanged, &window, &MainWindow::onCameraLinkChanged)`；同理 `watchdogAlarm`。

- [ ] **Step 2：冒烟**

起 `build/Debug/quartz.exe`（缺省回放方案），12 秒后关窗：日志无 ERROR、`logs/crash/` 无新目录；用 `build/Debug/quartz.exe --solution recipes/hik.json`（相机断开时）：预期装配失败提示但进程不崩。两条输出贴进报告。

- [ ] **Step 3：提交**

```bash
git add "src/09界面/运行画面/StatsPanel.h" "src/09界面/运行画面/StatsPanel.cpp" "src/09界面/运行画面/RailBar.h" "src/09界面/运行画面/RailBar.cpp" "src/09界面/运行画面/MainWindow.h" "src/09界面/运行画面/MainWindow.cpp" "src/09界面/CMakeLists.txt" src/10应用/main.cpp DEVLOG.md
git commit -m "feat(ui): 统计面板、相机离线标红与超时/看门狗告警上屏"
```

---

### Task 5: `--soak` 连跑与判据

**Files:**
- Modify: `src/10应用/CommandLine.h/.cpp`（`--soak <分钟>`，与 `--frames` 互斥：给了 soak 就忽略 frames）
- Create: `src/10应用/SoakVerdict.h`, `src/10应用/SoakVerdict.cpp`
- Modify: `src/10应用/HeadlessRunner.cpp`（soak 循环）
- Modify: `src/10应用/CMakeLists.txt`（若源文件需登记；`psapi` 链接）
- Create: `src/tests/TestSoakVerdict.cpp`
- Modify: `src/tests/CMakeLists.txt`

**Interfaces:**
- Produces：

```cpp
// src/10应用/SoakVerdict.h
#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::app {

// 20260905 ZJH 每 10 秒一条采样（S2 设计 §10）。全部是累计量或瞬时量，判据函数自己做差分
struct SoakSample {
    qint64  nTsMs = 0;            // 自 soak 开始的毫秒
    quint64 nFrames = 0;          // 全部相机累计帧
    quint64 nLostPacket = 0;
    quint64 nPoolFailed = 0;      // 池借不到（累计）
    int     nPoolPeak = 0;
    quint64 nQueueDropped = 0;    // 全部工位累计（nDropped + nExpired）
    int     nQueuePeak = 0;
    qint64  nMaxAgeUs = 0;        // 本采样窗口内看到的最大帧龄
    quint64 nRssBytes = 0;
    int     nWatchdogAlarms = 0;  // 累计
    int     nCrashDirs = 0;       // logs/crash 目录数
};

struct SoakVerdict {
    bool        bPass = true;
    QStringList lstFailures;      // 每条一句人话
    QString     strSummary;       // 总表文本
};

// 20260905 ZJH 纯函数：按 §10 六条判据出结论。nMaxAgeLimitUs = 帧龄上限（缺省 500 ms）
SoakVerdict soakVerdict(const QVector<SoakSample>& vecSamples, qint64 nMaxAgeLimitUs);

}
```

判据（写进 `soakVerdict`）：① `nCrashDirs` 末值 == 首值；② 池借不到总数 / 总帧数 < 0.001（总帧为 0 时判失败「没有帧」）；③ 队列丢弃：后半段增量 ≤ 前半段增量 × 1.5（前半段增量为 0 时后半段增量 ≤ 5 视为通过）；④ 所有采样的 `nMaxAgeUs` < 上限；⑤ RSS：从第 5 分钟（或采样数不足时从第 10% 处）到末值增长 < 5%；⑥ `nWatchdogAlarms` 末值 == 0。`strSummary` 打印六条各自的数与通过与否。

- [ ] **Step 1：写失败的用例**

`src/tests/TestSoakVerdict.cpp`：

```cpp
#include "SoakVerdict.h"
#include <doctest/doctest.h>

using namespace quartz::app;

static QVector<SoakSample> healthy(int n) {
    QVector<SoakSample> v;
    for (int i = 0; i < n; ++i) {
        SoakSample s; s.nTsMs = i * 10000; s.nFrames = 90ull * (i + 1); s.nLostPacket = 0; s.nPoolFailed = 0; s.nPoolPeak = 3;
        s.nQueueDropped = 2ull * (i + 1); s.nQueuePeak = 2; s.nMaxAgeUs = 120000; s.nRssBytes = 200000000ull + i * 1000; s.nWatchdogAlarms = 0; s.nCrashDirs = 0;
        v.push_back(s);
    }
    return v;
}

TEST_CASE("健康序列全部通过") {
    const SoakVerdict r = soakVerdict(healthy(360), 500000);
    CHECK(r.bPass);
    CHECK(r.lstFailures.isEmpty());
    CHECK(r.strSummary.contains(QStringLiteral("帧")));
}

TEST_CASE("崩溃目录增加判失败") {
    auto v = healthy(60); v.last().nCrashDirs = 1;
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);
    CHECK(r.lstFailures.size() == 1);
}

TEST_CASE("队列丢弃加速判失败，匀速通过") {
    auto v = healthy(60);
    for (int i = 30; i < 60; ++i) v[i].nQueueDropped = v[29].nQueueDropped + 10ull * (i - 29);   // 后半段增量 300 vs 前半段 60
    CHECK_FALSE(soakVerdict(v, 500000).bPass);
    CHECK(soakVerdict(healthy(60), 500000).bPass);
}

TEST_CASE("RSS 从第 5 分钟起增长超过 5% 判失败") {
    auto v = healthy(60);                                   // 60 × 10 s = 10 分钟
    for (int i = 30; i < 60; ++i) v[i].nRssBytes = 200000000ull + (i - 30) * 1000000ull;   // 末值 +15%
    const SoakVerdict r = soakVerdict(v, 500000);
    CHECK_FALSE(r.bPass);
}

TEST_CASE("帧龄超上限与看门狗 Alarm 各判失败") {
    auto a = healthy(30); a[10].nMaxAgeUs = 600000;
    CHECK_FALSE(soakVerdict(a, 500000).bPass);
    auto b = healthy(30); b.last().nWatchdogAlarms = 1;
    CHECK_FALSE(soakVerdict(b, 500000).bPass);
}
```

Run: 构建测试目标。Expected: FAIL。

- [ ] **Step 2：实现**

1. `CommandLine`：`--soak <分钟>`（int ≥ 1），`opt.nSoakMinutes`，0 = 未给。
2. `HeadlessRunner`：`opt.nSoakMinutes > 0` 时走 soak 分支——装配、`startAll`（监视器由 Task 2 放在 `startAll` 成功后自动起，这里不用单独调）、每 10 s：`collectStats()` 汇总成 `SoakSample`（帧龄取各队列 `nLastAgeUs` 的最大值——窗口内最大值需要在 10 s 内多次采集，简化为每 1 s 采一次 `nLastAgeUs` 取最大、每 10 s 出一条样本），RSS 用 `GetProcessMemoryInfo`（`PROCESS_MEMORY_COUNTERS::WorkingSetSize`，链 `psapi.lib`），`logs/crash` 目录数用 `QDir::entryList(QDir::Dirs|QDir::NoDotAndDotDot).size()`；每条样本打一行 `soak t=<s> frames=<n> fps=<f> lost=<n> pool=<used>/<peak>/<failed> q=<depth>/<peak>/<dropped> maxAgeMs=<n> rssMB=<n> wdAlarms=<n>`；Software 工位每秒 `softTrigger` 一次（沿用现有循环的做法）；到时 `stopAll`，`soakVerdict`，打印 `strSummary` 与 `result=pass|fail`，退出码 0 / 7。
3. `--soak 1` 用缺省回放方案跑 60 秒作冒烟（贴输出）。

- [ ] **Step 3：跑到全绿并提交**

Expected: 用例 +5；零警告；`--soak 1` 跑完 `result=pass`。

```bash
git add src/10应用/CommandLine.h src/10应用/CommandLine.cpp src/10应用/SoakVerdict.h src/10应用/SoakVerdict.cpp src/10应用/HeadlessRunner.cpp src/10应用/CMakeLists.txt src/tests/TestSoakVerdict.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(app): --soak 无头连跑与六条判据"
```

---

### Task 6: 收尾——验收记录、README、五分钟假相机连跑

**Files:**
- Create: `docs/验收记录-S2b.md`
- Modify: `src/03相机/README.md`（`CameraSupervisor` 已落地；`CameraPool` 仍待）, `src/09界面/README.md`（若存在，补 StatsPanel）
- Modify: `HANDOFF.md`, `DEVLOG.md`

- [ ] **Step 1：假相机五分钟连跑**

写一份 `recipes/soak_fake.json`（`brand: "Fake"`，`features{Width:640,Height:480,AcquisitionFrameRate:30}`，`expectedFps: 30`，一个 Continuous 工位，图像源→判定），跑 `build/Debug/quartz.exe --headless --solution recipes/soak_fake.json --soak 5`，预期 `result=pass`；再跑一次期间用假插件的 `Disconnect` 钩子验证重连——由于无头模式没法外部切钩子，改为在 `TestCameraSupervisor` 之外补一条集成用例：`PluginCamera`（Fake）+ 装配器 + 监视器，`setFeature("Disconnect","1")` 后 `checkNow()` 进 Reconnecting，`setFeature("Reconnect","1")` + `forceDueForTests` + `checkNow()` 回 Connected 且帧继续增长（放进 `TestCameraSupervisor.cpp`，用例 +1）。

- [ ] **Step 2：验收记录与文档**

`docs/验收记录-S2b.md`：结果一览（用例数、`--soak 5` 假相机结论、真机 1 小时**待链路恢复**）、裁定表、评审链、人工验收清单（拔网线 → 界面标红「重连中」→ 插回自动恢复；统计面板六个数；软触发超时状态栏提示；看门狗告警提示；真机 `--soak 60` 六条判据）、遗留。README 表格更新。HANDOFF 更新为「S2 完成，待真机验证；下一步 S3」。

- [ ] **Step 3：提交**

```bash
git add "docs/验收记录-S2b.md" recipes/soak_fake.json "src/03相机/README.md" src/tests/TestCameraSupervisor.cpp HANDOFF.md DEVLOG.md
git commit -m "docs(camera): S2-b 验收记录、假相机五分钟连跑与收尾"
```


---

## 执行后记（2026-09-05 23:05，控制端回写；终审修复波落地后补最后一行）

| 任务 | 提交 | 评审结论 | 用例数 |
|---|---|---|---|
| T1 RuntimeStats 与相机级启停 | 42dd048 | 通过（0 C / 0 I / 5 M） | 161 |
| T2 CameraSupervisor | ae327bd + 8959c75 | opus 需修 → 通过：巡检不可取消（多相机断网串行重启撞 10 s 停机预算、terminate 永锁控制互斥量）加协作取消 + 每轮一台；起流时刻播种；厂商时间戳换主机单调钟；回调加锁；每台喂狗 | 167 |
| T3 告警桥与超时节流 | bf37639 | 通过（0/0/2 M） | 170 |
| T4 StatsPanel 与标红 | 8876e0f | 通过（0/0/2 M）；两条界面冒烟 | 170 |
| T5 `--soak` 与判据 | b7688e0 | 通过（0/0/4 M）；`--soak 1` 回放方案 pass | 177 |
| T6 收尾 | 2cef9e6 | （评审与终审并行） | 178 + 1 skip |

**与计划的偏差**：
1. 用例数目标 158→177 的路径中夹着另一并行工作流的用例，最终以实测为准（178 跑 + 1 skip）。
2. T1 后两条用例计划漏了 `loadAll` 工具插件（`makeDefault` 带模板节点），控制端裁定三条都加。
3. T2 的 C1（协作取消与每轮一台重启）、I2（`PluginCamera::onFrame` 改记主机 `nowUs()`）是评审后新增，计划未写；设计 §5.4「三者都取不到时判据失效」改为「兜底 5 fps」。
4. T4 的 `RailBar` 实际是 `QListWidget` 项文本而非 `paintEvent`，按兜底条款适配。
5. T5 额外改了 `HeadlessRunner.h`/`main.cpp`（`nSoakMinutes` 传递，必要）；`QString::arg` 不认 `%%`，判据文本一处自修。
6. T6 的 `--soak 5` 首次被另一会话重链插件 DLL 杀掉（t≈90 s），重跑通过；重连集成用例实测断开 509 ms → 恢复 1522 ms。
7. **真机验证仍未完成**（相机网口自 09-04 傍晚断开）：S2-a 九步 + S2-b 的拔网线/插回、真机 `--soak 60` 全部待链路恢复。
8. 执行环境：子代理被流看门狗判停累计 8 次（本切片 3 次，均在读文件阶段，恢复同一代理无损失）；共享文件与 `build/` 目录与另一会话互相影响两次（CMake 重配、进程被替换）。

**终审修复波**：`54d8a55` + `b85fe54`（统计不摸插件句柄、停机锁超时、告警清除、日志节流、判据④过期口径、T6 三处文字修正）→ opus 复审发现两条本波引入的 Important → 轮 2 `4f30873`（状态复位、节流加锁）→ sonnet 复审通过。最终 179 跑 + 1 skip，零警告，`--soak 5` 假相机 pass。
