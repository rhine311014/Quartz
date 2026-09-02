# Quartz S0-b1 工程底座（日志、看门狗、线程宿主、崩溃守卫）实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 交付工程底座剩下的四个件：异步分级日志 `Logger`、线程心跳 `Watchdog`、Worker 加 QThread 套路 `WorkerHost`、进程级崩溃守卫 `CrashGuard`，全部进 `quartz_foundation`，配单元测试与一个真崩溃的子进程集成测试。

**Architecture:** 依赖顺序 Logger → Watchdog → WorkerHost → CrashGuard。Logger 用 S0-a 的 `BoundedQueue<LogEntry>` 做异步队列、独立 `std::thread` 写盘；Watchdog 用 `std::thread` 巡检；WorkerHost 用 Qt 的 Worker 对象加 `moveToThread`，`finished→deleteLater` 让 worker 在自己线程末尾死；CrashGuard 用 Win32 `SetUnhandledExceptionFilter` 加 `std::set_terminate`，写 minidump 与「遗言」。四个件都是单例或宿主类，测试通过 `resetForTests()` 隔离。

**Tech Stack:** C++20、MSVC（Visual Studio 18 2026）、CMake presets、Qt 6.10.1 Core、doctest、DbgHelp（Windows SDK 10.0.26100.0）。

**Spec:** `docs/superpowers/specs/2026-09-02-quartz-architecture-design.md` §4.4（WorkerHost）、§4.5（Logger、CrashGuard、Watchdog）、§17（构建约束）。

## Global Constraints

- C++20；生成器 `Visual Studio 18 2026`，x64；全部 target 带 `HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN`，`/W4 /permissive- /utf-8`，零警告。
- `quartz_foundation` 只依赖 C++20、QtCore、Windows SDK；禁止 HALCON、OpenCV、QtGui、QtWidgets。本计划新增链接 `dbghelp`（Windows SDK 自带，链接器按 `WindowsTargetPlatformVersion` 自动找到）。
- 命名：变量 camelCase；成员 `m_` 加类型前缀；静态 `s_`；全局 `g_`；常量 `k`；文件 PascalCase；命名空间 `quartz::foundation`。
- 注释以 `20260902 ZJH` 开头写「为什么」。`#include` 只写文件名。CMake 显式列源文件。
- 写文件一律用编辑器或 Write 工具，不用 shell heredoc。
- 每个任务先写失败测试、编译确认失败、再写实现、再跑绿；每个任务一次提交，提交里带 DEVLOG.md 条目；提交信息结尾带 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；任何测试失败或出现警告都不许提交。
- 测试判据是 doctest 打印的条数。当前基线 29 项，本计划结束 51 项。
- 单例（Logger、Watchdog）跨用例共享，每个用例开头与结尾调 `resetForTests()`。
- 一次性验证脚本放 `.tmp_test/`，任务结束删除。

## 文件结构

| 文件 | 职责 | 任务 |
|---|---|---|
| `src/00工程底座/Logger.h/.cpp` | 级别、条目、格式化、三种 sink、Logger 单例与写线程、`QZ_LOG*` 宏 | 1 |
| `src/tests/TestLogger.cpp` | 8 个用例 | 1 |
| `src/00工程底座/ObjectPool.h`、`ByteBlockPool.h` | 遗留 Minor 第 24 条：两处注释补 `20260902 ZJH` 前缀 | 1 |
| `src/00工程底座/Watchdog.h/.cpp` | 登记、心跳、巡检线程、状态机、回调、快照 | 2 |
| `src/tests/TestWatchdog.cpp` | 5 个用例 | 2 |
| `src/00工程底座/WorkerHost.h/.cpp` | `WorkerBase`、`WorkerHost`、`StopResult` | 3 |
| `src/tests/TestWorkerHost.cpp` | 6 个用例（含 `.moc` 包含） | 3 |
| `src/00工程底座/CrashGuard.h/.cpp` | 配置、安装、minidump、遗言 | 4 |
| `src/tests/TestMain.cpp` | 加 `--crash-child` 模式 | 4 |
| `src/tests/TestCrashGuard.cpp` | 3 个用例（1 个进程内、2 个子进程） | 4 |
| `docs/验收记录-S0b1.md`、`README.md`、`HANDOFF.md`、`DEVLOG.md` | 收尾 | 5 |

---

### Task 1: Logger 异步分级日志

**Files:**
- Create: `src/00工程底座/Logger.h`
- Create: `src/00工程底座/Logger.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`（源文件列表加 `Logger.h`、`Logger.cpp`）
- Modify: `src/00工程底座/ObjectPool.h`、`src/00工程底座/ByteBlockPool.h`（注释前缀）
- Modify: `src/tests/CMakeLists.txt`（加 `TestLogger.cpp`）
- Test: `src/tests/TestLogger.cpp`

**Interfaces:**
- Consumes: `BoundedQueue<T>`（`BoundedQueue.h`：`push`、`pop(out, nTimeoutMs)`、`stop()`、`restart()`、`stats().nDropped`，stop 后 push 返回 false、pop 取完剩余再返回 false）；`Paths::logs()`、`Paths::ensureDir()`。
- Produces: `enum class LogLevel`、`struct LogEntry`、`const char* logLevelName(LogLevel)`、`QString formatLogLine(const LogEntry&)`、`class ILogSink`、`RingSink`、`RotatingFileSink`、`AuditFileSink`、`struct LoggerConfig`、`class Logger`（`instance/start/stop/isRunning/log/audit/setMinLevel/minLevel/flush/ringSnapshot/droppedCount/addSink/setQueueCapacity/resetForTests`）、宏 `QZ_LOG QZ_LOGT QZ_LOGD QZ_LOGI QZ_LOGW QZ_LOGE QZ_LOGF`。

- [ ] **Step 1: 补两处注释前缀（遗留 Minor 第 24 条）**

`src/00工程底座/ObjectPool.h` 里
`    // 启动时提前创建，返回实际新建数；不超过上限`
改为
`    // 20260902 ZJH 启动时提前创建，返回实际新建数；不超过上限：首次借用不该付创建的延迟`

`src/00工程底座/ByteBlockPool.h` 里
`    // 只能调一次。块大小向上取整到 64 的倍数；整块内存清零，避免脏数据花屏`
改为
`    // 20260902 ZJH 只能调一次。块大小向上取整到 64 的倍数；整块内存清零，避免脏数据花屏`

- [ ] **Step 2: 写失败测试 TestLogger.cpp**

```cpp
#include <doctest/doctest.h>
#include "Logger.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QStringList>
#include <QThread>
#include <QUuid>
#include <memory>

using namespace quartz::foundation;

namespace {
// 20260902 ZJH 测试用内存 sink：写线程送来的行收进列表；别的线程读快照要加锁
struct MemorySink : ILogSink {
    void write(const LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
    QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
    mutable QMutex mutex;
    QStringList lines;
};

QString makeTempDir() {
    const QString s = QDir::tempPath() + "/quartz_log_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(s);
    return s;
}

// 20260902 ZJH 小容量、小文件：几行就能把环形缓冲与滚动都撞出来
LoggerConfig cfgFor(const QString& strDir) {
    LoggerConfig c;
    c.strDir = strDir; c.nRingCapacity = 3; c.nMaxFileBytes = 120; c.nMaxFiles = 3; c.minLevel = LogLevel::Debug;
    return c;
}

// 20260902 ZJH 等一个条件成立，最多等 nTimeoutMs；写线程是异步的，断言前要给它时间
template <typename Pred>
bool waitFor(Pred pred, int nTimeoutMs) {
    for (int i = 0; i < nTimeoutMs / 5; ++i) { if (pred()) return true; QThread::msleep(5); }
    return pred();
}

struct LoggerFixture {   // 每个用例独立目录，结束时复位单例并删目录
    LoggerFixture() : strDir(makeTempDir()) { Logger::instance().resetForTests(); }
    ~LoggerFixture() { Logger::instance().resetForTests(); QDir(strDir).removeRecursively(); }
    QString strDir;
};
}

TEST_CASE("Logger: 一行日志的格式与定宽级别名") {
    LogEntry e; e.nTsMs = 0; e.level = LogLevel::Warn; e.strModule = "Camera"; e.strThread = "main"; e.strText = "hello";
    const QString s = formatLogLine(e);
    const QString strTail = " [WARN ] [Camera] [main] hello";
    CHECK(s.endsWith(strTail));
    CHECK(s.length() == 23 + strTail.length());   // 时间固定 23 字符：yyyy-MM-dd HH:mm:ss.zzz
    CHECK(QString(logLevelName(LogLevel::Info)) == "INFO ");
    CHECK(QString(logLevelName(LogLevel::Trace)) == "TRACE");
    CHECK(QString(logLevelName(LogLevel::Fatal)) == "FATAL");
}

TEST_CASE("Logger: 低于阈值的级别被过滤，审计不受阈值影响") {
    LoggerFixture fx;
    auto pMem = std::make_shared<MemorySink>();
    Logger::instance().addSink(pMem);
    LoggerConfig c = cfgFor(fx.strDir); c.minLevel = LogLevel::Warn;
    REQUIRE(Logger::instance().start(c));
    QZ_LOGI("T", "info dropped");
    QZ_LOGW("T", "warn kept");
    Logger::instance().audit("admin", "threshold", "10", "12");
    REQUIRE(Logger::instance().flush());
    const QStringList lst = pMem->snapshot();
    REQUIRE(lst.size() == 2);
    CHECK(lst[0].contains("[WARN ] [T]"));
    CHECK(lst[1].contains("[audit]"));
    CHECK(lst[1].contains("admin | threshold | 10 -> 12"));
}

TEST_CASE("Logger: 线程列取线程对象名，没名字取十六进制 id") {
    LoggerFixture fx;
    auto pMem = std::make_shared<MemorySink>();
    Logger::instance().addSink(pMem);
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    QThread::currentThread()->setObjectName("tmain");
    QZ_LOGI("N", "named");
    QThread::currentThread()->setObjectName(QString());
    QZ_LOGI("N", "unnamed");
    REQUIRE(Logger::instance().flush());
    const QStringList lst = pMem->snapshot();
    REQUIRE(lst.size() == 2);
    CHECK(lst[0].contains("[tmain] named"));
    CHECK(lst[1].contains("] [0x"));
}

TEST_CASE("Logger: 环形缓冲只留最近 N 行且按序") {
    LoggerFixture fx;
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));   // 环形容量 3
    for (int i = 0; i < 5; ++i) QZ_LOGI("R", QString("line%1").arg(i));
    REQUIRE(Logger::instance().flush());
    const QStringList ring = Logger::instance().ringSnapshot();
    REQUIRE(ring.size() == 3);
    CHECK(ring[0].endsWith("line2"));
    CHECK(ring[1].endsWith("line3"));
    CHECK(ring[2].endsWith("line4"));
}

TEST_CASE("Logger: 文件写满即滚动，文件数有上限") {
    LoggerFixture fx;
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));   // 120 字节 / 最多 3 个文件
    for (int i = 0; i < 40; ++i) QZ_LOGI("F", QString("0123456789abcdef-%1").arg(i));   // 每行约 60 字节
    REQUIRE(Logger::instance().flush());
    Logger::instance().stop();
    CHECK(QFile::exists(fx.strDir + "/quartz.log"));
    CHECK(QFile::exists(fx.strDir + "/quartz.1.log"));
    CHECK(QFile::exists(fx.strDir + "/quartz.2.log"));
    CHECK_FALSE(QFile::exists(fx.strDir + "/quartz.3.log"));
    CHECK(QFileInfo(fx.strDir + "/quartz.1.log").size() >= 120);   // 归档的一定是写满的
}

TEST_CASE("Logger: 审计单独落 audit.log") {
    LoggerFixture fx;
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    QZ_LOGI("A", "normal line");
    Logger::instance().audit("engineer", "exposure", "1000", "1500");
    REQUIRE(Logger::instance().flush());
    Logger::instance().stop();
    QFile f(fx.strDir + "/audit.log");
    REQUIRE(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString all = QString::fromUtf8(f.readAll());
    CHECK(all.contains("engineer | exposure | 1000 -> 1500"));
    CHECK_FALSE(all.contains("normal line"));
}

TEST_CASE("Logger: 队列满按 DropOldest 丢并计数") {
    LoggerFixture fx;
    QZ_LOGI("Q", "m-1");   // 20260902 ZJH 换队列前先留一条，验证它被计入丢弃
    Logger::instance().setQueueCapacity(2);
    auto pMem = std::make_shared<MemorySink>();
    Logger::instance().addSink(pMem);
    for (int i = 0; i < 5; ++i) QZ_LOGI("Q", QString("m%1").arg(i));   // 写线程还没起：队列只留最后 2 条
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    REQUIRE(waitFor([&] { return pMem->snapshot().size() == 2; }, 2000));   // 先让写线程把 2 条排空，再推 flush 屏障
    REQUIRE(Logger::instance().flush());
    CHECK(Logger::instance().droppedCount() == 4);   // 1 条随旧队列丢弃 + 3 条 DropOldest
    const QStringList lst = pMem->snapshot();
    REQUIRE(lst.size() == 2);
    CHECK(lst[0].endsWith("m3"));
    CHECK(lst[1].endsWith("m4"));
}

TEST_CASE("Logger: flush 返回时已写到 sink；stop 后 log 被丢弃且再 start 可用") {
    LoggerFixture fx;
    auto pMem = std::make_shared<MemorySink>();
    Logger::instance().addSink(pMem);
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    QZ_LOGE("S", "before");
    REQUIRE(Logger::instance().flush());
    CHECK(pMem->snapshot().size() == 1);
    Logger::instance().stop();
    CHECK_FALSE(Logger::instance().isRunning());
    QZ_LOGE("S", "while stopped");       // 关闭态：不崩，计丢弃
    CHECK(Logger::instance().droppedCount() >= 1);
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    QZ_LOGE("S", "after");
    REQUIRE(Logger::instance().flush());
    CHECK(pMem->snapshot().size() == 2);
}
```

- [ ] **Step 3: 加进 tests/CMakeLists.txt，编译确认失败**

在 `add_executable(quartz_tests ...)` 列表末尾加 `TestLogger.cpp`。
Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`Logger.h` 找不到。

- [ ] **Step 4: 写 Logger.h**

```cpp
#pragma once
#include <QtGlobal>
#include <QFile>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <atomic>
#include <deque>
#include <future>
#include <memory>
#include <thread>
#include <vector>
#include "BoundedQueue.h"

namespace quartz::foundation {

// 20260902 ZJH 六级：Trace 最细，Fatal 最重。数值顺序用于阈值过滤
enum class LogLevel { Trace = 0, Debug = 1, Info = 2, Warn = 3, Error = 4, Fatal = 5 };
const char* logLevelName(LogLevel level);   // 定宽 5 字符："TRACE" "DEBUG" "INFO " "WARN " "ERROR" "FATAL"

// 20260902 ZJH 一条日志。时间用墙钟毫秒：日志是给人看的，要能对上现场的钟；帧龄才用单调时钟
struct LogEntry {
    qint64   nTsMs = 0;
    LogLevel level = LogLevel::Info;
    QString  strModule;
    QString  strThread;
    QString  strText;
    bool     bAudit = false;                                   // 审计条目：谁在何时把什么从 A 改成 B
    std::shared_ptr<std::promise<void>> pFlushMarker;          // 非空表示这是 flush 屏障，不是日志
};

QString formatLogLine(const LogEntry& e);   // "2026-09-02 17:40:01.123 [INFO ] [模块] [线程] 文本"

// 20260902 ZJH sink 只在写线程被调用，write 不必加锁；被别的线程读的接口（snapshot）自己加锁
class ILogSink {
public:
    virtual ~ILogSink() = default;
    virtual void write(const LogEntry& e, const QString& strLine) = 0;
    virtual void flush() {}
};

// 20260902 ZJH 界面环形缓冲：只留最近 N 行，界面日志面板与崩溃守卫直接取快照
class RingSink : public ILogSink {
public:
    explicit RingSink(int nCapacity);
    void write(const LogEntry& e, const QString& strLine) override;
    QStringList snapshot() const;
    bool trySnapshot(QStringList& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：限时拿锁，拿不到返回 false，绝不在崩溃线程上死等
private:
    const int           m_nCapacity;
    std::deque<QString> m_deque;
    mutable QMutex      m_mutex;
};

// 20260902 ZJH 滚动文件：base.log 写满 nMaxBytes 就整体后移一号，最老的删掉，磁盘占用有上限
class RotatingFileSink : public ILogSink {
public:
    RotatingFileSink(const QString& strDir, const QString& strBaseName, qint64 nMaxBytes, int nMaxFiles);
    ~RotatingFileSink() override;
    void write(const LogEntry& e, const QString& strLine) override;
    void flush() override;
    QString currentPath() const;
private:
    QString pathOf(int nIndex) const;   // 0 = base.log，i = base.i.log
    bool    openCurrent();
    void    rotate();
    const QString m_strDir;
    const QString m_strBaseName;
    const qint64  m_nMaxBytes;
    const int     m_nMaxFiles;
    QFile         m_file;
};

// 20260902 ZJH 审计单独一份文件，只收 bAudit 条目，不滚动：审计要能追溯，宁可占盘也不许自动删
class AuditFileSink : public ILogSink {
public:
    explicit AuditFileSink(const QString& strDir);
    ~AuditFileSink() override;
    void write(const LogEntry& e, const QString& strLine) override;
    void flush() override;
private:
    QFile m_file;
};

struct LoggerConfig {
    QString  strDir;                                     // 空则用 Paths::logs()
    QString  strBaseName = QStringLiteral("quartz");     // quartz.log / quartz.1.log …
    qint64   nMaxFileBytes = 10 * 1024 * 1024;
    int      nMaxFiles = 20;
    int      nRingCapacity = 2000;
    LogLevel minLevel = LogLevel::Info;
};

// 20260902 ZJH 进程唯一的日志器（设计文档 §4.5）。调用方只把条目推进有界队列，写盘在独立线程；
// 队列满按 DropOldest 丢并计数，绝不让日志把采集线程拖住。start 之前的 log 先攒在队列里
class Logger {
public:
    static Logger& instance();
    bool start(const LoggerConfig& cfg, QString* pErr = nullptr);   // 起写线程；已运行返回 false
    void stop();                                                    // 排空队列、flush 全部 sink、停线程；关闭态下 log 被丢弃并计数
    bool isRunning() const;
    void log(LogLevel level, const QString& strModule, const QString& strText);
    void audit(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo);   // 不受阈值过滤
    void setMinLevel(LogLevel level);
    LogLevel minLevel() const;
    bool flush(int nTimeoutMs = 2000);         // 等队列排空并 flush 所有 sink；未运行直接返回 true
    QStringList ringSnapshot() const;          // 未 start 为空；stop 后仍保留，崩溃守卫停机后也能拿到
    bool tryRingSnapshot(QStringList& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：两把锁都限时尝试；无环形缓冲时 out 为空并返回 true
    quint64 droppedCount() const;              // 队列满丢弃 + 关闭态丢弃
    void addSink(std::shared_ptr<ILogSink> pSink);   // 只能在未运行时调用；跨 start/stop 保留
    void setQueueCapacity(int nCapacity);            // 只能在未运行时调用；重建队列，旧队列里没写出去的条目计入丢弃
    void resetForTests();                            // stop + 清空用户 sink、环形缓冲、计数、阈值、队列
private:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;
    void writerLoop();
    static QString currentThreadName();
    std::shared_ptr<BoundedQueue<LogEntry>> queue() const;   // 20260902 ZJH 锁内取一份引用，调用方在锁外用
    std::shared_ptr<BoundedQueue<LogEntry>>  m_pQueue;       // 20260902 ZJH shared_ptr：换队列时正在用旧队列的调用方拿着自己的引用，旧队列活到它们用完
    std::vector<std::shared_ptr<ILogSink>>   m_vecSinks;     // 用户加的 sink
    std::shared_ptr<RingSink>                m_pRing;
    std::shared_ptr<ILogSink>                m_pFileSink;
    std::shared_ptr<ILogSink>                m_pAuditSink;
    std::thread                              m_thread;
    std::atomic<bool>                        m_bRunning{false};
    std::atomic<bool>                        m_bStopRequested{false};
    std::atomic<int>                         m_nMinLevel{static_cast<int>(LogLevel::Info)};
    std::atomic<quint64>                     m_nDropped{0};
    mutable QMutex                           m_mutex;         // 保护 sink 指针与队列的替换
};

}

// 20260902 ZJH 宏只是省字：模块名用字符串字面量，文本用 QString
#define QZ_LOG(lvl, module, text)  ::quartz::foundation::Logger::instance().log((lvl), (module), (text))
#define QZ_LOGT(module, text) QZ_LOG(::quartz::foundation::LogLevel::Trace, (module), (text))
#define QZ_LOGD(module, text) QZ_LOG(::quartz::foundation::LogLevel::Debug, (module), (text))
#define QZ_LOGI(module, text) QZ_LOG(::quartz::foundation::LogLevel::Info,  (module), (text))
#define QZ_LOGW(module, text) QZ_LOG(::quartz::foundation::LogLevel::Warn,  (module), (text))
#define QZ_LOGE(module, text) QZ_LOG(::quartz::foundation::LogLevel::Error, (module), (text))
#define QZ_LOGF(module, text) QZ_LOG(::quartz::foundation::LogLevel::Fatal, (module), (text))
```

- [ ] **Step 5: 写 Logger.cpp**

```cpp
#include "Logger.h"
#include "Paths.h"
#include <QDateTime>
#include <QDir>
#include <QThread>
#include <chrono>

namespace quartz::foundation {

const char* logLevelName(LogLevel level) {
    static const char* const s_arrNames[] = { "TRACE", "DEBUG", "INFO ", "WARN ", "ERROR", "FATAL" };
    const int n = static_cast<int>(level);
    return (n >= 0 && n < 6) ? s_arrNames[n] : "?????";
}

QString formatLogLine(const LogEntry& e) {
    // 20260902 ZJH 固定列宽：时间 23 字符、级别 5 字符，肉眼扫日志时列是对齐的
    return QDateTime::fromMSecsSinceEpoch(e.nTsMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
         + QStringLiteral(" [") + QLatin1String(logLevelName(e.level)) + QStringLiteral("] [")
         + e.strModule + QStringLiteral("] [") + e.strThread + QStringLiteral("] ") + e.strText;
}

// ---------- RingSink ----------
RingSink::RingSink(int nCapacity) : m_nCapacity(nCapacity < 1 ? 1 : nCapacity) {}

void RingSink::write(const LogEntry&, const QString& strLine) {
    QMutexLocker locker(&m_mutex);
    m_deque.push_back(strLine);
    while (static_cast<int>(m_deque.size()) > m_nCapacity) m_deque.pop_front();
}

QStringList RingSink::snapshot() const {
    QMutexLocker locker(&m_mutex);
    QStringList lst;
    lst.reserve(static_cast<qsizetype>(m_deque.size()));
    for (const QString& s : m_deque) lst.append(s);
    return lst;
}

// ---------- RotatingFileSink ----------
RotatingFileSink::RotatingFileSink(const QString& strDir, const QString& strBaseName, qint64 nMaxBytes, int nMaxFiles)
    : m_strDir(strDir), m_strBaseName(strBaseName)
    , m_nMaxBytes(nMaxBytes < 1 ? 1 : nMaxBytes)
    , m_nMaxFiles(nMaxFiles < 2 ? 2 : nMaxFiles) {   // 20260902 ZJH 至少当前 + 一个归档，否则「滚动」没意义
    openCurrent();
}

RotatingFileSink::~RotatingFileSink() {
    if (m_file.isOpen()) { m_file.flush(); m_file.close(); }
}

QString RotatingFileSink::pathOf(int nIndex) const {
    return nIndex == 0 ? m_strDir + QStringLiteral("/") + m_strBaseName + QStringLiteral(".log")
                       : m_strDir + QStringLiteral("/") + m_strBaseName + QStringLiteral(".") + QString::number(nIndex) + QStringLiteral(".log");
}

bool RotatingFileSink::openCurrent() {
    QDir().mkpath(m_strDir);
    m_file.setFileName(pathOf(0));
    // 20260902 ZJH Text 模式：Windows 下 \n 落盘成 \r\n，记事本直接能看
    return m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

void RotatingFileSink::write(const LogEntry&, const QString& strLine) {
    if (!m_file.isOpen() && !openCurrent()) return;    // 20260902 ZJH 打不开就丢这一行：日志不能反过来拖垮主流程
    m_file.write(strLine.toUtf8());
    m_file.write("\n", 1);
    if (m_file.size() >= m_nMaxBytes) rotate();
}

void RotatingFileSink::flush() { if (m_file.isOpen()) m_file.flush(); }

QString RotatingFileSink::currentPath() const { return pathOf(0); }

void RotatingFileSink::rotate() {
    // 20260902 ZJH 最老的删掉，其余整体后移一号，当前文件变成 .1，再开一个新的当前文件
    m_file.close();
    QFile::remove(pathOf(m_nMaxFiles - 1));
    for (int i = m_nMaxFiles - 2; i >= 1; --i) {
        if (QFile::exists(pathOf(i))) QFile::rename(pathOf(i), pathOf(i + 1));
    }
    QFile::rename(pathOf(0), pathOf(1));
    openCurrent();
}

// ---------- AuditFileSink ----------
AuditFileSink::AuditFileSink(const QString& strDir) {
    QDir().mkpath(strDir);
    m_file.setFileName(strDir + QStringLiteral("/audit.log"));
    m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

AuditFileSink::~AuditFileSink() {
    if (m_file.isOpen()) { m_file.flush(); m_file.close(); }
}

void AuditFileSink::write(const LogEntry& e, const QString& strLine) {
    if (!e.bAudit || !m_file.isOpen()) return;
    m_file.write(strLine.toUtf8());
    m_file.write("\n", 1);
}

void AuditFileSink::flush() { if (m_file.isOpen()) m_file.flush(); }

// ---------- Logger ----------
Logger& Logger::instance() {
    static Logger s_logger;
    return s_logger;
}

Logger::Logger()
    : m_pQueue(std::make_shared<BoundedQueue<LogEntry>>(8192, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{})) {}

Logger::~Logger() { stop(); }

QString Logger::currentThreadName() {
    QThread* pThread = QThread::currentThread();
    const QString strName = pThread ? pThread->objectName() : QString();
    if (!strName.isEmpty()) return strName;
    // 20260902 ZJH 没起名的线程用十六进制 id：至少能把同一线程的日志串起来
    return QStringLiteral("0x") + QString::number(reinterpret_cast<quintptr>(QThread::currentThreadId()), 16);
}

bool Logger::start(const LoggerConfig& cfg, QString* pErr) {
    if (m_bRunning.load()) {
        if (pErr) *pErr = QStringLiteral("Logger already running");
        return false;
    }
    const QString strDir = cfg.strDir.isEmpty() ? Paths::logs() : cfg.strDir;
    if (!Paths::ensureDir(strDir, pErr)) return false;
    {
        QMutexLocker locker(&m_mutex);
        m_pRing      = std::make_shared<RingSink>(cfg.nRingCapacity);
        m_pFileSink  = std::make_shared<RotatingFileSink>(strDir, cfg.strBaseName, cfg.nMaxFileBytes, cfg.nMaxFiles);
        m_pAuditSink = std::make_shared<AuditFileSink>(strDir);
    }
    m_nMinLevel.store(static_cast<int>(cfg.minLevel));
    m_bStopRequested.store(false);
    queue()->restart();                        // 20260902 ZJH 上次 stop 把队列关了，重开
    m_bRunning.store(true);
    m_thread = std::thread([this] { writerLoop(); });
    return true;
}

void Logger::stop() {
    if (!m_bRunning.load()) return;
    m_bStopRequested.store(true);
    queue()->stop();                           // 20260902 ZJH 关闭：写线程取完剩余后 pop 返回 false 退出；此后 log 的 push 返回 false
    if (m_thread.joinable()) m_thread.join();
    QMutexLocker locker(&m_mutex);
    if (m_pFileSink)  m_pFileSink->flush();
    if (m_pAuditSink) m_pAuditSink->flush();
    for (auto& p : m_vecSinks) p->flush();
    m_pFileSink.reset();
    m_pAuditSink.reset();                      // m_pRing 保留：崩溃守卫要在停机后还能拿到最后几行
    m_bRunning.store(false);
}

bool Logger::isRunning() const { return m_bRunning.load(); }

void Logger::log(LogLevel level, const QString& strModule, const QString& strText) {
    if (static_cast<int>(level) < m_nMinLevel.load(std::memory_order_relaxed)) return;
    LogEntry e;
    e.nTsMs = QDateTime::currentMSecsSinceEpoch();
    e.level = level;
    e.strModule = strModule;
    e.strThread = currentThreadName();
    e.strText = strText;
    if (!queue()->push(std::move(e))) m_nDropped.fetch_add(1, std::memory_order_relaxed);   // 关闭态才会 false
}

void Logger::audit(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo) {
    LogEntry e;
    e.nTsMs = QDateTime::currentMSecsSinceEpoch();
    e.level = LogLevel::Info;
    e.strModule = QStringLiteral("audit");
    e.strThread = currentThreadName();
    e.strText = strUser + QStringLiteral(" | ") + strWhat + QStringLiteral(" | ") + strFrom + QStringLiteral(" -> ") + strTo;
    e.bAudit = true;
    if (!queue()->push(std::move(e))) m_nDropped.fetch_add(1, std::memory_order_relaxed);
}

void Logger::setMinLevel(LogLevel level) { m_nMinLevel.store(static_cast<int>(level)); }
LogLevel Logger::minLevel() const { return static_cast<LogLevel>(m_nMinLevel.load()); }

std::shared_ptr<BoundedQueue<LogEntry>> Logger::queue() const {
    QMutexLocker locker(&m_mutex);
    return m_pQueue;
}

bool Logger::flush(int nTimeoutMs) {
    if (!m_bRunning.load()) return true;
    const std::shared_ptr<BoundedQueue<LogEntry>> pQueue = queue();
    LogEntry marker;
    marker.pFlushMarker = std::make_shared<std::promise<void>>();
    std::future<void> fut = marker.pFlushMarker->get_future();
    if (!pQueue->push(std::move(marker))) return false;
    if (fut.wait_for(std::chrono::milliseconds(nTimeoutMs)) != std::future_status::ready) return false;
    // 20260902 ZJH 屏障条目本身可能被 DropOldest 挤掉：promise 被销毁时 future 也会「就绪」，但 get() 抛 broken_promise，那不算 flush 成功
    try { fut.get(); return true; }
    catch (const std::future_error&) { return false; }
}

void Logger::writerLoop() {
    // 20260902 ZJH sink 指针只在线程不跑时被替换（start/stop/addSink 都要求未运行），这里不必加锁；
    // 队列同理，运行期间不会被换（setQueueCapacity/resetForTests 都要求未运行），取一次引用就够
    const std::shared_ptr<BoundedQueue<LogEntry>> pQueue = queue();
    while (true) {
        LogEntry e;
        if (!pQueue->pop(e, 200)) {
            if (m_bStopRequested.load()) break;   // 关闭且已取空
            continue;
        }
        if (e.pFlushMarker) {
            if (m_pFileSink)  m_pFileSink->flush();
            if (m_pAuditSink) m_pAuditSink->flush();
            for (auto& p : m_vecSinks) p->flush();
            e.pFlushMarker->set_value();
            continue;
        }
        const QString strLine = formatLogLine(e);
        if (m_pRing)      m_pRing->write(e, strLine);
        if (m_pFileSink)  m_pFileSink->write(e, strLine);
        if (m_pAuditSink) m_pAuditSink->write(e, strLine);
        for (auto& p : m_vecSinks) p->write(e, strLine);
    }
}

bool RingSink::trySnapshot(QStringList& out, int nTimeoutMs) const {
    // 20260902 ZJH 崩溃线程可能正是在 write() 里持锁时崩的，普通 lock 会自锁；限时拿不到就放弃这段信息
    if (!m_mutex.tryLock(nTimeoutMs)) return false;
    out.clear();
    out.reserve(static_cast<qsizetype>(m_deque.size()));
    for (const QString& s : m_deque) out.append(s);
    m_mutex.unlock();
    return true;
}

bool Logger::tryRingSnapshot(QStringList& out, int nTimeoutMs) const {
    std::shared_ptr<RingSink> pRing;
    if (!m_mutex.tryLock(nTimeoutMs)) return false;   // 20260902 ZJH 同理，Logger 自己的锁也只限时尝试
    pRing = m_pRing;
    m_mutex.unlock();
    if (!pRing) { out.clear(); return true; }
    return pRing->trySnapshot(out, nTimeoutMs);
}

QStringList Logger::ringSnapshot() const {
    std::shared_ptr<RingSink> pRing;
    { QMutexLocker locker(&m_mutex); pRing = m_pRing; }
    return pRing ? pRing->snapshot() : QStringList();
}

quint64 Logger::droppedCount() const {
    return queue()->stats().nDropped + m_nDropped.load(std::memory_order_relaxed);
}

void Logger::addSink(std::shared_ptr<ILogSink> pSink) {
    if (m_bRunning.load() || !pSink) return;
    QMutexLocker locker(&m_mutex);
    m_vecSinks.push_back(std::move(pSink));
}

void Logger::setQueueCapacity(int nCapacity) {
    if (m_bRunning.load()) return;
    QMutexLocker locker(&m_mutex);
    // 20260902 ZJH 旧队列里没写出去的条目与它已经丢掉的都并入总丢弃数，换队列不能让账断掉
    m_nDropped.fetch_add(static_cast<quint64>(m_pQueue->size()) + m_pQueue->stats().nDropped, std::memory_order_relaxed);
    m_pQueue = std::make_shared<BoundedQueue<LogEntry>>(nCapacity < 1 ? 1 : nCapacity, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{});
}

void Logger::resetForTests() {
    stop();
    QMutexLocker locker(&m_mutex);
    m_vecSinks.clear();
    m_pRing.reset();
    m_nDropped.store(0);
    m_nMinLevel.store(static_cast<int>(LogLevel::Info));
    m_pQueue = std::make_shared<BoundedQueue<LogEntry>>(8192, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{});
}

}
```

- [ ] **Step 6: 加进 foundation/CMakeLists.txt，编译并跑**

在 `add_library(quartz_foundation STATIC ...)` 列表加 `Logger.h`、`Logger.cpp`。
Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*Logger*"`
Expected: `test cases: 8 | 8 passed | 0 failed`；不带过滤 `test cases: 37 | 37 passed | 0 failed | 0 skipped`；零警告。过滤跑三遍确认稳定。

- [ ] **Step 7: DEVLOG 与提交**

`DEVLOG.md` 顶部（时间取 `date "+%H:%M"`）：

```
### HH:MM - S0-b1 Task 1：异步分级日志 Logger
- **修改文件**: `src/00工程底座/Logger.h`, `src/00工程底座/Logger.cpp`, `src/00工程底座/CMakeLists.txt`, `src/00工程底座/ObjectPool.h`, `src/00工程底座/ByteBlockPool.h`, `src/tests/CMakeLists.txt`, `src/tests/TestLogger.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: 六级日志、定宽格式、环形缓冲/滚动文件/审计三种 sink、BoundedQueue 异步写线程、flush 屏障、DropOldest 计数、QZ_LOG 宏；顺手补齐 preheat/init 两处注释前缀（遗留 Minor 24）；新增 8 项测试，累计 37 项通过
- **关联功能**: 工程底座（设计文档 §4.5）
```

```powershell
git add "src/00工程底座/Logger.h" "src/00工程底座/Logger.cpp" "src/00工程底座/CMakeLists.txt" "src/00工程底座/ObjectPool.h" "src/00工程底座/ByteBlockPool.h" src/tests/CMakeLists.txt src/tests/TestLogger.cpp DEVLOG.md
git commit -m "feat(foundation): 异步分级日志 Logger

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 2: Watchdog 线程心跳看门狗

**Files:**
- Create: `src/00工程底座/Watchdog.h`
- Create: `src/00工程底座/Watchdog.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestWatchdog.cpp`

**Interfaces:**
- Consumes: `nowUs()`（`Clock.h`）；`QZ_LOGI/QZ_LOGW/QZ_LOGE`（`Logger.h`）。
- Produces: `class Watchdog`：`enum class State { Ok, Warn, Alarm }`、`struct WorkerStatus { QString strName; int nPeriodMs; qint64 nLastBeatUs; State state; }`、`using Callback = std::function<void(const QString&, State, qint64 nSilentMs)>`、`instance()`、`registerWorker(name, periodMs)`、`unregisterWorker(name)`、`beat(name)`、`start(intervalMs=500)`、`stop()`、`isRunning()`、`stateOf(name)`、`snapshot()`、`setCallback(cb)`、`checkNow()`、`resetForTests()`、`static const char* stateName(State)`。
- 规则：沉默 > 3 倍周期 → Warn；> 10 倍 → Alarm；只升不降；`beat()` 让状态回到 Ok；每次状态变化记日志并回调。

- [ ] **Step 1: 写失败测试 TestWatchdog.cpp**

```cpp
#include <doctest/doctest.h>
#include "Watchdog.h"
#include <QMutex>
#include <QThread>
#include <QVector>

using namespace quartz::foundation;

namespace {
struct DogFixture {
    DogFixture()  { Watchdog::instance().resetForTests(); }
    ~DogFixture() { Watchdog::instance().resetForTests(); }
};
struct Recorder {   // 20260902 ZJH 回调在监视线程里来，记录要加锁
    void on(const QString& strName, Watchdog::State state, qint64) { QMutexLocker l(&mutex); names.append(strName); states.append(state); }
    QMutex mutex; QStringList names; QVector<Watchdog::State> states;
};
}

TEST_CASE("Watchdog: 按时心跳保持 Ok；未登记的 beat 被忽略") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("acq", 10);
    for (int i = 0; i < 5; ++i) { QThread::msleep(5); dog.beat("acq"); dog.checkNow(); }
    CHECK(dog.stateOf("acq") == Watchdog::State::Ok);
    dog.beat("nobody");
    CHECK(dog.snapshot().size() == 1);
    CHECK(dog.stateOf("nobody") == Watchdog::State::Ok);
}

TEST_CASE("Watchdog: 沉默超过 3 倍周期 Warn，超过 10 倍 Alarm，只升不降") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("proc", 10);
    QThread::msleep(45);            // > 30 ms
    dog.checkNow();
    CHECK(dog.stateOf("proc") == Watchdog::State::Warn);
    QThread::msleep(80);            // 累计 > 100 ms
    dog.checkNow();
    CHECK(dog.stateOf("proc") == Watchdog::State::Alarm);
    dog.checkNow();                 // 再巡检不会降回 Warn
    CHECK(dog.stateOf("proc") == Watchdog::State::Alarm);
}

TEST_CASE("Watchdog: 恢复心跳回到 Ok，每次状态变化都回调") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    Recorder rec;
    dog.setCallback([&rec](const QString& n, Watchdog::State s, qint64 ms) { rec.on(n, s, ms); });
    dog.registerWorker("ui", 10);
    QThread::msleep(45);  dog.checkNow();
    QThread::msleep(80);  dog.checkNow();
    dog.beat("ui");
    CHECK(dog.stateOf("ui") == Watchdog::State::Ok);
    QMutexLocker l(&rec.mutex);
    REQUIRE(rec.states.size() == 3);
    CHECK(rec.states[0] == Watchdog::State::Warn);
    CHECK(rec.states[1] == Watchdog::State::Alarm);
    CHECK(rec.states[2] == Watchdog::State::Ok);
    CHECK(rec.names[2] == "ui");
}

TEST_CASE("Watchdog: 监视线程自动巡检") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("cam", 10);
    REQUIRE(dog.start(5));
    CHECK(dog.isRunning());
    CHECK_FALSE(dog.start(5));      // 重复 start 返回 false
    QThread::msleep(200);
    CHECK(dog.stateOf("cam") == Watchdog::State::Alarm);
    dog.stop();
    CHECK_FALSE(dog.isRunning());
}

TEST_CASE("Watchdog: 注销后不再出现；重复登记覆盖周期并复位") {
    DogFixture fx;
    Watchdog& dog = Watchdog::instance();
    dog.registerWorker("a", 10);
    dog.registerWorker("b", 10);
    dog.unregisterWorker("a");
    QVector<Watchdog::WorkerStatus> v = dog.snapshot();
    REQUIRE(v.size() == 1);
    CHECK(v[0].strName == "b");
    QThread::msleep(45); dog.checkNow();
    CHECK(dog.stateOf("b") == Watchdog::State::Warn);
    dog.registerWorker("b", 20);    // 重新登记：周期 20，状态复位
    v = dog.snapshot();
    REQUIRE(v.size() == 1);
    CHECK(v[0].nPeriodMs == 20);
    CHECK(v[0].state == Watchdog::State::Ok);
    CHECK(QString(Watchdog::stateName(Watchdog::State::Alarm)) == "Alarm");
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`Watchdog.h` 找不到。

- [ ] **Step 3: 写 Watchdog.h**

```cpp
#pragma once
#include <QtGlobal>
#include <QMutex>
#include <QString>
#include <QVector>
#include <atomic>
#include <functional>
#include <map>
#include <thread>

namespace quartz::foundation {

// 20260902 ZJH 看门狗（设计文档 §4.5）：每个 worker 登记期望周期并在循环里 beat；监视线程巡检，
// 沉默超过 3 倍周期记 Warn，超过 10 倍升 Alarm 并回调界面；恢复心跳回到 Ok。
// 它只报警不处置：卡死的线程怎么处理是工位级策略（设计文档 §10）
class Watchdog {
public:
    enum class State { Ok, Warn, Alarm };
    struct WorkerStatus {
        QString strName;
        int     nPeriodMs = 0;
        qint64  nLastBeatUs = 0;
        State   state = State::Ok;
    };
    using Callback = std::function<void(const QString& strName, State state, qint64 nSilentMs)>;

    static Watchdog& instance();
    void registerWorker(const QString& strName, int nPeriodMs);   // 重复登记 = 覆盖周期并复位为 Ok
    void unregisterWorker(const QString& strName);
    void beat(const QString& strName);                           // 未登记的忽略
    bool start(int nCheckIntervalMs = 500);                      // 已运行返回 false
    void stop();
    bool isRunning() const;
    State stateOf(const QString& strName) const;                 // 未登记返回 Ok
    QVector<WorkerStatus> snapshot() const;
    bool trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：限时拿锁，拿不到返回 false
    void setCallback(Callback cb);                               // 状态变化时调用（巡检线程或 beat 的调用线程），回调里别再调 Watchdog
                                                                 // 20260902 ZJH 回调在轮询线程里被调用，回调里不能调 stop()：那会让轮询线程 join 自己
    void checkNow();                                             // 立即巡检一次（测试与崩溃守卫用）
    void resetForTests();                                        // stop + 清空登记与回调
    static const char* stateName(State s);                       // "Ok" "Warn" "Alarm"

private:
    Watchdog() = default;
    ~Watchdog();
    Watchdog(const Watchdog&) = delete;
    Watchdog& operator=(const Watchdog&) = delete;
    void monitorLoop(int nIntervalMs);
    struct Info { int nPeriodMs; qint64 nLastBeatUs; State state; };
    std::map<QString, Info> m_mapWorkers;
    mutable QMutex          m_mutex;
    mutable QMutex          m_lifeMutex;   // 20260902 ZJH 只管 start/stop 的先后，与 m_mutex 分开：stop 要持锁 join 轮询线程，而轮询线程循环里要拿 m_mutex，共用一把会死锁
    Callback                m_callback;
    std::thread             m_thread;
    std::atomic<bool>       m_bRunning{false};
    std::atomic<bool>       m_bStopRequested{false};
};

}
```

- [ ] **Step 4: 写 Watchdog.cpp**

```cpp
#include "Watchdog.h"
#include "Clock.h"
#include "Logger.h"
#include <chrono>

namespace quartz::foundation {

Watchdog& Watchdog::instance() {
    static Watchdog s_dog;
    return s_dog;
}

Watchdog::~Watchdog() { stop(); }

const char* Watchdog::stateName(State s) {
    switch (s) {
    case State::Ok:    return "Ok";
    case State::Warn:  return "Warn";
    case State::Alarm: return "Alarm";
    }
    return "?";
}

void Watchdog::registerWorker(const QString& strName, int nPeriodMs) {
    QMutexLocker locker(&m_mutex);
    m_mapWorkers[strName] = Info{ nPeriodMs < 1 ? 1 : nPeriodMs, nowUs(), State::Ok };
}

void Watchdog::unregisterWorker(const QString& strName) {
    QMutexLocker locker(&m_mutex);
    m_mapWorkers.erase(strName);
}

void Watchdog::beat(const QString& strName) {
    Callback cb;
    State oldState = State::Ok;
    bool bRecovered = false;
    {
        QMutexLocker locker(&m_mutex);
        auto it = m_mapWorkers.find(strName);
        if (it == m_mapWorkers.end()) return;
        it->second.nLastBeatUs = nowUs();
        if (it->second.state != State::Ok) {   // 20260902 ZJH 只有从 Warn/Alarm 回来才算状态变化，正常心跳不打日志
            oldState = it->second.state;
            it->second.state = State::Ok;
            bRecovered = true;
            cb = m_callback;
        }
    }
    if (bRecovered) {
        QZ_LOGI("Watchdog", QStringLiteral("%1 恢复心跳（之前 %2）").arg(strName, QLatin1String(stateName(oldState))));
        if (cb) cb(strName, State::Ok, 0);   // 20260902 ZJH 锁外回调：回调若碰界面或日志都不会撞锁
    }
}

void Watchdog::checkNow() {
    struct Change { QString strName; State state; qint64 nSilentMs; };
    QVector<Change> vecChanges;
    Callback cb;
    const qint64 nNow = nowUs();
    {
        QMutexLocker locker(&m_mutex);
        cb = m_callback;
        for (auto& [strName, info] : m_mapWorkers) {
            const qint64 nSilentMs = (nNow - info.nLastBeatUs) / 1000;
            State want = State::Ok;
            if (nSilentMs > 10LL * info.nPeriodMs)     want = State::Alarm;
            else if (nSilentMs > 3LL * info.nPeriodMs) want = State::Warn;
            // 20260902 ZJH 只升不降：巡检看到的沉默时间只会变长，降级只由 beat() 做
            if (static_cast<int>(want) > static_cast<int>(info.state)) {
                info.state = want;
                vecChanges.push_back({strName, want, nSilentMs});
            }
        }
    }
    for (const Change& c : vecChanges) {
        if (c.state == State::Warn) QZ_LOGW("Watchdog", QStringLiteral("%1 已沉默 %2 ms（Warn）").arg(c.strName).arg(c.nSilentMs));
        else                        QZ_LOGE("Watchdog", QStringLiteral("%1 已沉默 %2 ms（Alarm）").arg(c.strName).arg(c.nSilentMs));
        if (cb) cb(c.strName, c.state, c.nSilentMs);
    }
}

bool Watchdog::start(int nCheckIntervalMs) {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 start 时无锁的「先查再改」两边都能过检查，第二次给还在跑的 std::thread 赋值会直接 terminate
    if (m_bRunning.load()) return false;
    m_bStopRequested.store(false);
    m_bRunning.store(true);
    m_thread = std::thread([this, nCheckIntervalMs] { monitorLoop(nCheckIntervalMs < 1 ? 1 : nCheckIntervalMs); });
    return true;
}

void Watchdog::stop() {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 stop 会对同一个 std::thread 各 join 一次，那是未定义行为；持锁 join 期间轮询线程只需要 m_mutex，不会等这把锁
    if (!m_bRunning.load()) return;
    m_bStopRequested.store(true);
    if (m_thread.joinable()) m_thread.join();
    m_bRunning.store(false);
}

bool Watchdog::isRunning() const { return m_bRunning.load(); }

void Watchdog::monitorLoop(int nIntervalMs) {
    while (!m_bStopRequested.load()) {
        checkNow();
        // 20260902 ZJH 分片睡：stop 最多等 10 ms 就能退出，不用等完整个巡检间隔
        int nLeft = nIntervalMs;
        while (nLeft > 0 && !m_bStopRequested.load()) {
            const int nStep = nLeft < 10 ? nLeft : 10;
            std::this_thread::sleep_for(std::chrono::milliseconds(nStep));
            nLeft -= nStep;
        }
    }
}

Watchdog::State Watchdog::stateOf(const QString& strName) const {
    QMutexLocker locker(&m_mutex);
    auto it = m_mapWorkers.find(strName);
    return it == m_mapWorkers.end() ? State::Ok : it->second.state;
}

bool Watchdog::trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const {
    // 20260902 ZJH worker 可能在 beat() 里持锁时崩，崩溃线程再普通 lock 就自锁；限时拿不到就放弃
    if (!m_mutex.tryLock(nTimeoutMs)) return false;
    out.clear();
    for (const auto& [strName, info] : m_mapWorkers) out.push_back({strName, info.nPeriodMs, info.nLastBeatUs, info.state});
    m_mutex.unlock();
    return true;
}

QVector<Watchdog::WorkerStatus> Watchdog::snapshot() const {
    QMutexLocker locker(&m_mutex);
    QVector<WorkerStatus> vec;
    for (const auto& [strName, info] : m_mapWorkers) vec.push_back({strName, info.nPeriodMs, info.nLastBeatUs, info.state});
    return vec;
}

void Watchdog::setCallback(Callback cb) {
    QMutexLocker locker(&m_mutex);
    m_callback = std::move(cb);
}

void Watchdog::resetForTests() {
    stop();
    QMutexLocker locker(&m_mutex);
    m_mapWorkers.clear();
    m_callback = nullptr;
}

}
```

- [ ] **Step 5: 加进 foundation/CMakeLists.txt，编译并跑**

列表加 `Watchdog.h`、`Watchdog.cpp`。
Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*Watchdog*"`
Expected: `test cases: 5 | 5 passed | 0 failed`；总数 42 全绿；零警告；过滤跑三遍稳定。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S0-b1 Task 2：线程心跳看门狗 Watchdog
- **修改文件**: `src/00工程底座/Watchdog.h`, `src/00工程底座/Watchdog.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestWatchdog.cpp`
- **修改类型**: 新增
- **修改内容**: 登记期望周期、beat、监视线程分片睡巡检、沉默 3 倍 Warn 10 倍 Alarm 只升不降、beat 恢复 Ok、状态变化记日志并锁外回调、快照；新增 5 项测试，累计 42 项通过
- **关联功能**: 工程底座（设计文档 §4.5）
```

```powershell
git add "src/00工程底座/Watchdog.h" "src/00工程底座/Watchdog.cpp" "src/00工程底座/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestWatchdog.cpp DEVLOG.md
git commit -m "feat(foundation): 线程心跳看门狗 Watchdog

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 3: WorkerHost 线程宿主

**Files:**
- Create: `src/00工程底座/WorkerHost.h`（含 `Q_OBJECT`，AUTOMOC 会处理）
- Create: `src/00工程底座/WorkerHost.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestWorkerHost.cpp`（文件末尾 `#include "TestWorkerHost.moc"`）

**Interfaces:**
- Consumes: `Watchdog::instance().registerWorker/unregisterWorker/beat/snapshot/stateOf`；`QZ_LOGF`。
- Produces: `class WorkerBase : public QObject`（`explicit WorkerBase(const QString& strName)`、`name()`、`stopRequested()`、虚槽 `onStarted()`、`onStopping()`、保护方法 `beat()`）；`enum class StopResult { NotRunning, Clean, Terminated }`；`class WorkerHost`（`WorkerHost(std::unique_ptr<WorkerBase>, int nHeartbeatPeriodMs = 0)`、`start()`、`stop(int nTimeoutMs = 3000)`、`isRunning()`、`worker()`、`thread()`、`invoke(std::function<void()>)`）。
- 生命周期：一个宿主只能 start 一次（stop 后再 start 返回 false）；start 后 worker 归工作线程，`finished→deleteLater` 在线程末尾释放；被强制终止的 worker 故意弃置不释放（析构可能等死线程持有的锁）；从未 start 的宿主析构时自己删 worker。

- [ ] **Step 1: 写失败测试 TestWorkerHost.cpp**

```cpp
#include <doctest/doctest.h>
#include "WorkerHost.h"
#include "Watchdog.h"
#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <memory>

using namespace quartz::foundation;

namespace quartz::tests {

// 20260902 ZJH worker 在 stop 后就被 deleteLater 掉了，所有要在 stop 之后断言的量都放在测试自己拥有的状态块里
struct ProbeState {
    std::atomic<QThread*> pStartedThread{nullptr};
    std::atomic<QThread*> pStoppingThread{nullptr};
    std::atomic<QThread*> pInvokeThread{nullptr};
    std::atomic<int>      nTicks{0};
    std::atomic<bool>     bHang{false};        // 为 true 时 onStarted 后投递一个长睡眠，模拟卡死
    std::atomic<bool>     bDestroyed{false};
};

// 20260902 ZJH 记录 onStarted/onStopping 在哪个线程跑；开一个 20 ms 定时器数拍并喂狗
class ProbeWorker : public WorkerBase {
    Q_OBJECT
public:
    ProbeWorker(const QString& strName, ProbeState* pState) : WorkerBase(strName), m_pState(pState) {}
    ~ProbeWorker() override { m_pState->bDestroyed = true; }
public slots:
    void onStarted() override {
        m_pState->pStartedThread = QThread::currentThread();
        m_pTimer = new QTimer(this);   // 定时器必须在工作线程里建，才归工作线程的事件循环
        m_pTimer->setInterval(20);
        connect(m_pTimer, &QTimer::timeout, this, [this] { ++m_pState->nTicks; beat(); });
        m_pTimer->start();
        if (m_pState->bHang) QMetaObject::invokeMethod(this, [] { QThread::msleep(5000); }, Qt::QueuedConnection);
    }
    void onStopping() override {
        m_pState->pStoppingThread = QThread::currentThread();
        if (m_pTimer) m_pTimer->stop();
    }
private:
    ProbeState* m_pState;
    QTimer*     m_pTimer = nullptr;
};

}

using quartz::tests::ProbeState;
using quartz::tests::ProbeWorker;

TEST_CASE("WorkerHost: onStarted 在工作线程执行，定时器在工作线程里走") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe1", &st));
    CHECK_FALSE(host.isRunning());
    REQUIRE(host.start());
    CHECK(host.isRunning());
    CHECK_FALSE(host.start());      // 只能 start 一次
    QThread::msleep(150);
    CHECK(st.pStartedThread.load() == host.thread());
    CHECK(st.pStartedThread.load() != QThread::currentThread());
    CHECK(st.nTicks.load() >= 3);
    CHECK(host.stop() == StopResult::Clean);
}

TEST_CASE("WorkerHost: stop 先在工作线程跑 onStopping，再结束线程并在线程末尾释放 worker") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe2", &st));
    REQUIRE(host.start());
    QThread::msleep(50);
    QThread* pThread = host.thread();
    CHECK(host.stop() == StopResult::Clean);
    CHECK(st.pStoppingThread.load() == pThread);
    CHECK(st.bDestroyed.load());
    CHECK(host.worker() == nullptr);
    CHECK_FALSE(host.isRunning());
    CHECK(host.stop() == StopResult::NotRunning);
    CHECK_FALSE(host.start());   // 20260902 ZJH 一次性宿主：stop 后不能再 start
}

TEST_CASE("WorkerHost: invoke 把函数投递到工作线程执行") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe3", &st));
    CHECK_FALSE(host.invoke([] {}));   // 未运行返回 false
    REQUIRE(host.start());
    REQUIRE(host.invoke([&st] { st.pInvokeThread = QThread::currentThread(); }));
    QThread::msleep(100);
    CHECK(st.pInvokeThread.load() == host.thread());
    host.stop();
}

TEST_CASE("WorkerHost: 登记心跳周期后看门狗能看见它，停机后注销") {
    Watchdog::instance().resetForTests();
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe4", &st), 20);
    REQUIRE(host.start());
    QThread::msleep(150);
    Watchdog::instance().checkNow();
    CHECK(Watchdog::instance().snapshot().size() == 1);
    CHECK(Watchdog::instance().stateOf("probe4") == Watchdog::State::Ok);
    CHECK(host.stop() == StopResult::Clean);
    CHECK(Watchdog::instance().snapshot().size() == 0);
    Watchdog::instance().resetForTests();
}

TEST_CASE("WorkerHost: 不响应的 worker 超时被强制终止") {
    ProbeState st;
    st.bHang = true;
    WorkerHost host(std::make_unique<ProbeWorker>("probe5", &st));
    REQUIRE(host.start());
    QThread::msleep(80);                        // 让长睡眠已经开始
    CHECK(host.stop(200) == StopResult::Terminated);
    CHECK_FALSE(host.isRunning());
    CHECK(host.worker() == nullptr);   // 20260902 ZJH 被终止的 worker 已弃置，指针清空
    CHECK_FALSE(host.start());         // 20260902 ZJH 一次性宿主
    // 20260902 ZJH 故意不断言 bDestroyed：被 terminate 的线程不会跑析构，worker 是有意泄漏的
}

TEST_CASE("WorkerHost: 从未 start 的宿主析构时自己删 worker") {
    ProbeState st;
    {
        WorkerHost host(std::make_unique<ProbeWorker>("probe6", &st));
        CHECK(host.worker() != nullptr);
    }
    CHECK(st.bDestroyed.load());
}

#include "TestWorkerHost.moc"
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`WorkerHost.h` 找不到。

- [ ] **Step 3: 写 WorkerHost.h**

```cpp
#pragma once
#include <QObject>
#include <QPointer>
#include <QString>
#include <QThread>
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::foundation {

// 20260902 ZJH 所有工作线程里跑的对象都继承它。onStarted/onStopping 保证在工作线程里执行：
// QTimer、相机句柄、socket 这些有线程亲和的东西必须在这两处创建与销毁。
// 循环体里定期调 beat() 喂看门狗，并检查 stopRequested() 及时退出长任务
class WorkerBase : public QObject {
    Q_OBJECT
public:
    explicit WorkerBase(const QString& strName);
    QString name() const { return m_strName; }
    bool stopRequested() const { return m_bStopRequested.load(std::memory_order_relaxed); }
public slots:
    virtual void onStarted() {}
    virtual void onStopping() {}
protected:
    void beat();          // 喂看门狗；宿主没登记心跳时无害
private:
    friend class WorkerHost;
    void requestStop() { m_bStopRequested.store(true, std::memory_order_relaxed); }
    const QString     m_strName;
    std::atomic<bool> m_bStopRequested{false};
};

enum class StopResult { NotRunning, Clean, Terminated };

// 20260902 ZJH Worker 加 QThread 的固定套路（设计文档 §4.4）：
// start = moveToThread、started→onStarted、登记看门狗；
// stop  = 置停止标志、队列投递 onStopping、quit、wait(超时)、超时 terminate 并记 Fatal。
// worker 由 finished→deleteLater 在工作线程末尾释放，宿主只通过 QPointer 观察它；被强制终止时不释放（故意弃置，见 stop）。
// 一个宿主只能 start 一次（stop 后 start 返回 false，由 m_bUsedUp 保证）；不可拷贝不可移动
class WorkerHost {
public:
    explicit WorkerHost(std::unique_ptr<WorkerBase> pWorker, int nHeartbeatPeriodMs = 0);
    ~WorkerHost();                                     // 还在跑就 stop()；从未 start 就自己删 worker
    WorkerHost(const WorkerHost&) = delete;
    WorkerHost& operator=(const WorkerHost&) = delete;
    bool start();
    StopResult stop(int nTimeoutMs = 3000);
    bool isRunning() const;
    WorkerBase* worker() const { return m_pWorker.data(); }
    QThread* thread() { return &m_thread; }
    bool invoke(std::function<void()> fn);            // 队列投递到工作线程执行；未运行返回 false
private:
    QThread              m_thread;
    QPointer<WorkerBase> m_pWorker;
    WorkerBase*          m_pOwnedBeforeStart = nullptr;   // start 之前归我们；start 之后交给线程末尾的 deleteLater
    const QString        m_strName;
    const int            m_nHeartbeatPeriodMs;
    std::atomic<bool>    m_bStarted{false};   // 20260902 ZJH isRunning 在别的线程无锁读，裸 bool 是数据竞争
    std::atomic<bool>    m_bUsedUp{false};    // 20260902 ZJH stop 过一次就置 true：宿主一次性，线程结束后 worker 已释放或已弃置
    mutable QMutex       m_lifeMutex;         // 20260902 ZJH 只管 start/stop 的先后，不进 isRunning/worker/thread/invoke：工作线程经 invoke 可能回调宿主，stop 持锁 wait 时若那些函数也要这把锁就死锁
};

}
```

- [ ] **Step 4: 写 WorkerHost.cpp**

```cpp
#include "WorkerHost.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QDeadlineTimer>
#include <QMetaObject>

namespace quartz::foundation {

WorkerBase::WorkerBase(const QString& strName) : m_strName(strName) { setObjectName(strName); }

void WorkerBase::beat() { Watchdog::instance().beat(m_strName); }

WorkerHost::WorkerHost(std::unique_ptr<WorkerBase> pWorker, int nHeartbeatPeriodMs)
    : m_pWorker(pWorker.get())
    , m_pOwnedBeforeStart(pWorker.release())
    , m_strName(m_pWorker ? m_pWorker->name() : QString())
    , m_nHeartbeatPeriodMs(nHeartbeatPeriodMs) {
    m_thread.setObjectName(m_strName);   // 20260902 ZJH 线程名进日志的 [线程] 列，也方便调试器里认线程
}

WorkerHost::~WorkerHost() {
    if (isRunning()) stop();
    delete m_pOwnedBeforeStart;          // 从未 start：worker 还归我们
}

bool WorkerHost::start() {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 start 无锁「先查再改」两边都过检查，会给还在跑的 QThread 重新 moveToThread/接线
    if (m_bStarted.load() || m_bUsedUp.load() || !m_pWorker) return false;   // 20260902 ZJH 运行中、已用过、或没有 worker 都拒绝
    m_pWorker->moveToThread(&m_thread);
    // 20260902 ZJH started 在工作线程里发，直连即在工作线程执行 onStarted；finished 也在工作线程里发，
    // deleteLater 投到本线程队列，QThread 收尾时处理 DeferredDelete，worker 在自己的线程里死
    QObject::connect(&m_thread, &QThread::started, m_pWorker.data(), &WorkerBase::onStarted);
    QObject::connect(&m_thread, &QThread::finished, m_pWorker.data(), &QObject::deleteLater);
    m_pOwnedBeforeStart = nullptr;
    if (m_nHeartbeatPeriodMs > 0) Watchdog::instance().registerWorker(m_strName, m_nHeartbeatPeriodMs);
    m_bStarted.store(true);
    m_thread.start();
    return true;
}

StopResult WorkerHost::stop(int nTimeoutMs) {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 stop 会双重 wait/terminate 同一线程
    if (!m_bStarted.load() || !m_thread.isRunning()) return StopResult::NotRunning;
    if (m_pWorker) {
        m_pWorker->requestStop();
        // 20260902 ZJH onStopping 必须在工作线程里跑（关 timer、关设备），走队列投递
        QMetaObject::invokeMethod(m_pWorker.data(), &WorkerBase::onStopping, Qt::QueuedConnection);
        // 20260902 ZJH 这里不能紧接着在调用线程直接写 m_thread.quit()：实测 quit() 会立刻置工作线程
        // 事件循环的 interrupt 标志并唤醒它，循环醒来先查这个标志就直接退出，不会再派发已投递但还没
        // 处理的 onStopping——它永远不会跑（执行时 100% 复现）。改成把 quit 也投进同一个 worker 对象的
        // 队列：Qt 对同一 receiver 的排队任务按投递顺序派发，onStopping 一定先跑完；线程卡死时两个
        // 排队任务都不会被派发，交给下面的超时兜底
        QThread* pThread = &m_thread;
        QMetaObject::invokeMethod(m_pWorker.data(), [pThread] { pThread->quit(); }, Qt::QueuedConnection);
    } else {
        m_thread.quit();   // 20260902 ZJH worker 理论上不会在此为空，防御性兜底：没有 onStopping 要等，直接退出线程
    }
    StopResult result = StopResult::Clean;
    if (!m_thread.wait(QDeadlineTimer(nTimeoutMs))) {
        QZ_LOGF("WorkerHost", QStringLiteral("%1 在 %2 ms 内未退出，强制终止，worker 对象弃置不释放").arg(m_strName).arg(nTimeoutMs));
        m_thread.terminate();            // 20260902 ZJH 最后手段：线程里持有的锁与资源都不会释放，所以先记 Fatal
        m_thread.wait();
        // 20260902 ZJH 被 TerminateThread 杀掉的线程不会再跑事件循环：finished→deleteLater 投进它的队列永远不执行。
        // 这里也不能代它 delete：析构可能去等它死前持有的锁、去停归属于死线程的定时器。所以 worker 对象故意弃置不释放，
        // 进程随后本就该重启（Fatal 已记）；清掉指针是为了不让 invoke/start 再碰它
        m_pWorker.clear();
        result = StopResult::Terminated;
    }
    // 20260902 ZJH 故意等线程真正结束后再注销：停机期间 worker 若真卡死，看门狗照样能报，不提前把它藏起来
    if (m_nHeartbeatPeriodMs > 0) Watchdog::instance().unregisterWorker(m_strName);
    m_bStarted.store(false);
    m_bUsedUp.store(true);   // 20260902 ZJH 一次性：线程结束后 worker 已释放或已弃置，这个宿主不能再 start
    return result;
}

bool WorkerHost::isRunning() const { return m_bStarted.load() && m_thread.isRunning(); }

bool WorkerHost::invoke(std::function<void()> fn) {
    if (!isRunning() || !m_pWorker || !fn) return false;
    QMetaObject::invokeMethod(m_pWorker.data(), std::move(fn), Qt::QueuedConnection);
    return true;
}

}
```

- [ ] **Step 5: 加进 foundation/CMakeLists.txt，编译并跑**

列表加 `WorkerHost.h`、`WorkerHost.cpp`。
Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*WorkerHost*"`
Expected: `test cases: 6 | 6 passed | 0 failed`；总数 48 全绿；零警告；过滤跑三遍稳定。若「强制终止」用例在本机不稳定，报告观察到的输出，不要删用例。

- [ ] **Step 6: DEVLOG 与提交**

```
### HH:MM - S0-b1 Task 3：线程宿主 WorkerHost
- **修改文件**: `src/00工程底座/WorkerHost.h`, `src/00工程底座/WorkerHost.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestWorkerHost.cpp`
- **修改类型**: 新增
- **修改内容**: WorkerBase（onStarted/onStopping 在工作线程执行、stopRequested、beat 喂狗）与 WorkerHost（moveToThread、started→onStarted、finished→deleteLater、stop 队列投递 onStopping 后 quit/wait/超时 terminate 记 Fatal、心跳登记与注销、invoke 队列投递）；新增 6 项测试，累计 48 项通过
- **关联功能**: 工程底座（设计文档 §4.4）
```

```powershell
git add "src/00工程底座/WorkerHost.h" "src/00工程底座/WorkerHost.cpp" "src/00工程底座/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestWorkerHost.cpp DEVLOG.md
git commit -m "feat(foundation): 线程宿主 WorkerHost

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 4: CrashGuard 崩溃守卫

**Files:**
- Create: `src/00工程底座/CrashGuard.h`
- Create: `src/00工程底座/CrashGuard.cpp`
- Modify: `src/00工程底座/CMakeLists.txt`（源文件列表加两行；`target_link_libraries(quartz_foundation PUBLIC Qt6::Core dbghelp)`）
- Modify: `src/tests/TestMain.cpp`（加 `--crash-child` 模式）
- Modify: `src/tests/CMakeLists.txt`
- Test: `src/tests/TestCrashGuard.cpp`

**Interfaces:**
- Consumes: `Logger::instance().ringSnapshot()`；`Watchdog::instance().snapshot()`、`Watchdog::stateName()`；`nowUs()`；`Paths::logs()`、`Paths::ensureDir()`。
- Produces: `struct CrashGuardConfig { QString strCrashDir; std::function<QString()> contextProvider; }`；`class CrashGuard`（静态：`configure(cfg)`、`install(cfg, pErr)`、`isInstalled()`、`crashDir()`、`writeLastWords(reason)`、`writeMiniDump(pExceptionPointers, tag)`）。
- 崩溃路径：未处理异常 → 新建时间戳目录 → `crash.dmp` + `lastwords.txt`，返回 `EXCEPTION_EXECUTE_HANDLER`；`std::terminate` → 同目录结构 `terminate.dmp` + `lastwords.txt`，`_exit(3)`。

- [ ] **Step 1: 写失败测试 TestCrashGuard.cpp**

```cpp
#include <doctest/doctest.h>
#include "CrashGuard.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QUuid>

using namespace quartz::foundation;

namespace {
QString makeTempDir(const QString& strTag) {
    const QString s = QDir::tempPath() + "/quartz_crash_" + strTag + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(s);
    return s;
}
QStringList findFiles(const QString& strDir, const QString& strSuffix) {
    QStringList lst;
    QDirIterator it(strDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { const QString p = it.next(); if (p.endsWith(strSuffix)) lst.append(p); }
    return lst;
}
// 20260902 ZJH 用自己这个 exe 起子进程，让它真的崩；父进程只看目录里有没有东西
int runCrashChild(const QString& strDir, const QString& strMode) {
    QProcess proc;
    proc.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--crash-child"), strDir, strMode});
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(20000));   // 写 dump 可能要几秒
    return proc.exitCode();
}
QString readAll(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly | QIODevice::Text));
    return QString::fromUtf8(f.readAll());
}
}

// 20260902 ZJH REQUIRE 失败会直接跳出用例，靠最后一行 removeRecursively 清理就会漏；用析构兜底
struct TempDirGuard {
    QString strDir;
    ~TempDirGuard() { QDir(strDir).removeRecursively(); }
};

TEST_CASE("CrashGuard: 遗言文件含原因、上下文、看门狗快照与最后 200 行日志") {
    const QString strDir = makeTempDir("lastwords");
    TempDirGuard guard{strDir};   // 20260902 ZJH 析构兜底清理，REQUIRE 失败也不漏目录
    Logger::instance().resetForTests();
    LoggerConfig c; c.strDir = strDir + "/logs"; c.nRingCapacity = 300;
    REQUIRE(Logger::instance().start(c));
    for (int i = 0; i < 250; ++i) QZ_LOGI("CG", QString("line%1").arg(i));
    REQUIRE(Logger::instance().flush());
    Watchdog::instance().resetForTests();
    Watchdog::instance().registerWorker("acq", 50);
    CrashGuardConfig cfg;
    cfg.strCrashDir = strDir + "/crash";
    cfg.contextProvider = [] { return QStringLiteral("recipe=lineA v7"); };
    CrashGuard::configure(cfg);                       // 进程内只配置不装钩子：装了会跟测试框架的异常处理打架
    const QString strPath = CrashGuard::writeLastWords("manual test");
    REQUIRE_FALSE(strPath.isEmpty());
    const QString all = readAll(strPath);
    CHECK(all.contains("reason: manual test"));
    CHECK(all.contains("context: recipe=lineA v7"));
    CHECK(all.contains("acq period=50ms"));
    CHECK(all.contains("line249\n"));
    CHECK(all.contains("line50\n"));
    CHECK_FALSE(all.contains("line49\n"));            // 只留最后 200 行
    Logger::instance().resetForTests();
    Watchdog::instance().resetForTests();
}

TEST_CASE("CrashGuard: 子进程访问违例产生 minidump 与遗言") {
    const QString strDir = makeTempDir("av");
    TempDirGuard guard{strDir};   // 20260902 ZJH 析构兜底清理，REQUIRE 失败也不漏目录
    const int nExit = runCrashChild(strDir, "av");
    CHECK(nExit != 99);
    CHECK(findFiles(strDir, ".dmp").size() == 1);
    CHECK(QFileInfo(strDir + "/" + findFiles(strDir, ".dmp").first()).size() > 0);   // 20260902 ZJH 只查存在等于没查：MiniDumpWriteDump 失败也会留下文件名
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    const QString all = readAll(words[0]);
    CHECK(all.contains("unhandled exception 0xc0000005"));
    CHECK(all.contains("context: recipe=demo v1"));
}

TEST_CASE("CrashGuard: 子进程 std::terminate 产生 minidump 与遗言") {
    const QString strDir = makeTempDir("terminate");
    TempDirGuard guard{strDir};   // 20260902 ZJH 析构兜底清理，REQUIRE 失败也不漏目录
    const int nExit = runCrashChild(strDir, "terminate");
    CHECK(nExit == 3);
    CHECK(findFiles(strDir, ".dmp").size() == 1);
    CHECK(QFileInfo(strDir + "/" + findFiles(strDir, ".dmp").first()).size() > 0);   // 20260902 ZJH 只查存在等于没查：MiniDumpWriteDump 失败也会留下文件名
    const QStringList words = findFiles(strDir, "lastwords.txt");
    REQUIRE(words.size() == 1);
    CHECK(readAll(words[0]).contains("reason: std::terminate"));
}
```

- [ ] **Step 2: 加进 tests/CMakeLists.txt，编译确认失败**

Run: `cmake --build --preset debug --target quartz_tests`
Expected: 编译失败，`CrashGuard.h` 找不到。

- [ ] **Step 3: 写 CrashGuard.h**

```cpp
#pragma once
#include <QString>
#include <functional>

namespace quartz::foundation {

struct CrashGuardConfig {
    QString strCrashDir;                                  // 空则 Paths::logs() + "/crash"
    std::function<QString()> contextProvider;             // 返回「当前方案名与版本」一类的上下文，写进遗言
};

// 20260902 ZJH 崩溃守卫（设计文档 §4.5）：进程级最后一道。未处理异常与 std::terminate 都落到同一处：
// 先写 minidump（纯 Win32 API），再写「遗言」文本（原因、时间、上下文、各线程最近心跳、最后 200 行日志）；
// 遗言路径会用 Qt 字符串与堆，堆损坏型崩溃可能拿不到遗言，g_bHandling 保证不会二次挂死，S0 接受。
// 20260902 ZJH 启动契约：configure/install 都只在主线程、其它线程起来之前各调一次；install 之后配置冻结，崩溃线程无锁读它
// 不做进程内自动重启，交给外部守护
class CrashGuard {
public:
    static void configure(const CrashGuardConfig& cfg);                    // 只记配置，不装钩子（测试进程内用）
    static bool install(const CrashGuardConfig& cfg, QString* pErr = nullptr);   // configure + 装钩子 + 关系统错误弹框
    static bool isInstalled();
    static QString crashDir();
    static QString writeLastWords(const QString& strReason);               // 新建时间戳目录写遗言，返回路径；失败空串
    static QString writeMiniDump(void* pExceptionPointers, const QString& strTag);   // 新建时间戳目录写 dump；返回路径
};

}
```

- [ ] **Step 4: 写 CrashGuard.cpp**

```cpp
#include "CrashGuard.h"
#include "Clock.h"
#include "Logger.h"
#include "Paths.h"
#include "Watchdog.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <string>
#include <windows.h>
#include <dbghelp.h>

namespace quartz::foundation {
namespace {

CrashGuardConfig  g_cfg;
std::atomic<bool> g_bInstalled{false};
std::mutex        g_installMutex;   // 20260902 ZJH 只串行化 configure/install 这两个写方；崩溃路径读 g_cfg 不加锁，靠启动契约保证
std::atomic<bool> g_bHandling{false};   // 20260902 ZJH 崩溃处理里再崩就直接放行，避免递归

QString effectiveCrashDir() {
    return g_cfg.strCrashDir.isEmpty() ? Paths::logs() + QStringLiteral("/crash") : g_cfg.strCrashDir;
}

// 20260902 ZJH 每次事件一个时间戳目录（含毫秒），dump 与遗言放一起，事后一眼对得上
QString stampDir() {
    const QString strDir = effectiveCrashDir() + QStringLiteral("/") + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    QDir().mkpath(strDir);
    return strDir;
}

QString writeDumpInto(const QString& strDir, EXCEPTION_POINTERS* pEx, const QString& strTag) {
    const QString strPath = strDir + QStringLiteral("/") + strTag + QStringLiteral(".dmp");
    const std::wstring wstrPath = strPath.toStdWString();
    HANDLE hFile = CreateFileW(wstrPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE) return QString();
    MINIDUMP_EXCEPTION_INFORMATION mei{};
    mei.ThreadId = GetCurrentThreadId();
    mei.ExceptionPointers = pEx;
    mei.ClientPointers = FALSE;
    // 20260902 ZJH 带间接引用内存与线程信息：能看到崩溃线程栈上指针指向的对象，又不至于把整个堆都写进去
    const MINIDUMP_TYPE type = static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory | MiniDumpWithThreadInfo);
    const BOOL bOk = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), hFile, type, pEx ? &mei : nullptr, nullptr, nullptr);
    CloseHandle(hFile);
    if (!bOk) DeleteFileW(wstrPath.c_str());   // 20260902 ZJH 写 dump 失败留下的 0 字节文件只会误导事后分析，删掉
    return bOk ? strPath : QString();
}

QString writeLastWordsInto(const QString& strDir, const QString& strReason) {
    const QString strPath = strDir + QStringLiteral("/lastwords.txt");
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return QString();
    QString s;
    s += QStringLiteral("reason: ") + strReason + QStringLiteral("\n");
    s += QStringLiteral("time: ") + QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QStringLiteral("\n");
    s += QStringLiteral("context: ") + (g_cfg.contextProvider ? g_cfg.contextProvider() : QStringLiteral("(none)")) + QStringLiteral("\n");
    s += QStringLiteral("threads (watchdog):\n");
    const qint64 nNow = nowUs();
    QVector<Watchdog::WorkerStatus> vecWorkers;
    // 20260902 ZJH 限时 200 ms：崩溃线程若正持有看门狗的锁，普通 snapshot 会把自己锁死，这里宁可少一段信息
    if (Watchdog::instance().trySnapshot(vecWorkers, 200)) {
        for (const Watchdog::WorkerStatus& w : vecWorkers) {
            s += QStringLiteral("  %1 period=%2ms silent=%3ms state=%4\n")
                     .arg(w.strName).arg(w.nPeriodMs).arg((nNow - w.nLastBeatUs) / 1000).arg(QLatin1String(Watchdog::stateName(w.state)));
        }
    } else {
        s += QStringLiteral("  (unavailable: watchdog lock held, maybe by the crashing thread)\n");
    }
    s += QStringLiteral("last log lines:\n");
    QStringList ring;
    if (Logger::instance().tryRingSnapshot(ring, 200)) {   // 20260902 ZJH 同上：写线程在 RingSink::write 里崩时不能再等它的锁
        const qsizetype nFrom = ring.size() > 200 ? ring.size() - 200 : 0;
        for (qsizetype i = nFrom; i < ring.size(); ++i) s += QStringLiteral("  ") + ring[i] + QStringLiteral("\n");
    } else {
        s += QStringLiteral("  (unavailable: logger lock held, maybe by the crashing thread)\n");
    }
    f.write(s.toUtf8());
    f.close();
    return strPath;
}

void handleCrash(EXCEPTION_POINTERS* pEx, const QString& strReason) {
    const QString strDir = stampDir();
    writeDumpInto(strDir, pEx, pEx ? QStringLiteral("crash") : QStringLiteral("terminate"));   // dump 先写：遗言用到 Qt 与堆，风险更高
    writeLastWordsInto(strDir, strReason);
}

LONG WINAPI unhandledFilter(EXCEPTION_POINTERS* pEx) {
    if (g_bHandling.exchange(true)) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD dwCode = (pEx && pEx->ExceptionRecord) ? pEx->ExceptionRecord->ExceptionCode : 0;
    handleCrash(pEx, QStringLiteral("unhandled exception 0x%1").arg(static_cast<qulonglong>(dwCode), 8, 16, QLatin1Char('0')));
    return EXCEPTION_EXECUTE_HANDLER;   // 20260902 ZJH 让进程按异常码退出，不弹 WER 对话框
}

[[noreturn]] void terminateHandler() {
    if (!g_bHandling.exchange(true)) handleCrash(nullptr, QStringLiteral("std::terminate"));
    _exit(3);   // 20260902 ZJH 不走 abort()：abort 会再进一次报告流程，且可能弹框
}

}

void CrashGuard::configure(const CrashGuardConfig& cfg) {
    std::lock_guard<std::mutex> lock(g_installMutex);
    if (g_bInstalled.load()) {   // 20260902 ZJH 装好钩子后配置冻结：崩溃线程无锁读 g_cfg，此后再改就是数据竞争
        QZ_LOGW("CrashGuard", QStringLiteral("configure() after install() ignored"));
        return;
    }
    g_cfg = cfg;
}

bool CrashGuard::install(const CrashGuardConfig& cfg, QString* pErr) {
    std::lock_guard<std::mutex> lock(g_installMutex);
    if (g_bInstalled.load()) return true;   // 20260902 ZJH 幂等：钩子只装一次，重复调用直接成功
    g_cfg = cfg;                            // 20260902 ZJH 不经 configure()：g_installMutex 不可重入
    if (!Paths::ensureDir(effectiveCrashDir(), pErr)) return false;
    // 20260902 ZJH 关掉系统的错误弹框：无人值守的产线机器上一个弹框等于挂死；
    // 崩溃现场若连打开文件都失败，系统一样会弹「找不到文件」对话框卡死进程，三个标志一起关才是真的无人值守
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    SetUnhandledExceptionFilter(unhandledFilter);
    std::set_terminate(terminateHandler);
    g_bInstalled.store(true);
    return true;
}

bool CrashGuard::isInstalled() { return g_bInstalled.load(); }

QString CrashGuard::crashDir() { return effectiveCrashDir(); }

QString CrashGuard::writeLastWords(const QString& strReason) { return writeLastWordsInto(stampDir(), strReason); }

QString CrashGuard::writeMiniDump(void* pExceptionPointers, const QString& strTag) {
    return writeDumpInto(stampDir(), static_cast<EXCEPTION_POINTERS*>(pExceptionPointers), strTag);
}

}
```

- [ ] **Step 5: 改 TestMain.cpp 加子进程模式**

```cpp
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "CrashGuard.h"
#include <QCoreApplication>
#include <QString>
#include <cstring>
#include <exception>

// 20260902 ZJH 崩溃守卫的集成测试：父进程用 --crash-child <目录> <av|terminate> 起一个自己，
// 让它真的崩，再检查目录里有没有 dmp 与遗言。要在 doctest 之前拦下，且不进 doctest
static int runCrashChild(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    quartz::foundation::CrashGuardConfig cfg;
    cfg.strCrashDir = QString::fromLocal8Bit(argv[2]);
    cfg.contextProvider = [] { return QStringLiteral("recipe=demo v1"); };
    if (!quartz::foundation::CrashGuard::install(cfg)) return 98;
    if (std::strcmp(argv[3], "av") == 0) {
        volatile int* pNull = nullptr;
        *pNull = 1;                        // 访问违例
    } else {
        std::terminate();
    }
    return 99;   // 不该到这里
}

// 20260902 ZJH 先起一个不跑事件循环的 QCoreApplication：Paths 要用 applicationDirPath()，
// WorkerHost 测试要用信号槽队列投递
int main(int argc, char** argv) {
    if (argc >= 4 && std::strcmp(argv[1], "--crash-child") == 0) return runCrashChild(argc, argv);
    QCoreApplication app(argc, argv);
    doctest::Context context(argc, argv);
    return context.run();
}
```

- [ ] **Step 6: 改 CMake，编译并跑**

`src/00工程底座/CMakeLists.txt`：列表加 `CrashGuard.h`、`CrashGuard.cpp`；链接行改为
`target_link_libraries(quartz_foundation PUBLIC Qt6::Core dbghelp)`
并加一行注释 `# 20260902 ZJH dbghelp：MiniDumpWriteDump 所在，Windows SDK 自带，链接器按 WindowsTargetPlatformVersion 自动找到`。

Run: `cmake --build --preset debug --target quartz_tests` 然后 `build\Debug\quartz_tests.exe -tc="*CrashGuard*"`
Expected: `test cases: 3 | 3 passed | 0 failed`；总数 51 全绿；零警告。子进程用例各跑三遍确认稳定；每次运行后临时目录已被用例自己删掉。若链接报 `MiniDumpWriteDump` 未解析或找不到 `dbghelp.lib`，报告 BLOCKED 并附原文，不要自己改链接路径。

- [ ] **Step 7: DEVLOG 与提交**

```
### HH:MM - S0-b1 Task 4：崩溃守卫 CrashGuard
- **修改文件**: `src/00工程底座/CrashGuard.h`, `src/00工程底座/CrashGuard.cpp`, `src/00工程底座/CMakeLists.txt`, `src/tests/CMakeLists.txt`, `src/tests/TestMain.cpp`, `src/tests/TestCrashGuard.cpp`
- **修改类型**: 新增 / 修改
- **修改内容**: SetUnhandledExceptionFilter 与 std::set_terminate 落到同一处：时间戳目录里先写 minidump（DbgHelp，带间接引用内存与线程信息）再写遗言（原因、时间、上下文、看门狗快照、最后 200 行日志）；关系统错误弹框；TestMain 加 --crash-child 子进程模式；新增 3 项测试（1 进程内 2 真崩子进程），累计 51 项通过
- **关联功能**: 工程底座（设计文档 §4.5）
```

```powershell
git add "src/00工程底座/CrashGuard.h" "src/00工程底座/CrashGuard.cpp" "src/00工程底座/CMakeLists.txt" src/tests/CMakeLists.txt src/tests/TestMain.cpp src/tests/TestCrashGuard.cpp DEVLOG.md
git commit -m "feat(foundation): 崩溃守卫 CrashGuard，minidump 与遗言

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

### Task 5: 验收记录与文档收尾

**Files:**
- Create: `docs/验收记录-S0b1.md`
- Modify: `README.md`（状态段；③ 节的 RESULT 行改 51；② 目录导览里 `src/00工程底座/` 一行的描述已含这四个件，不动）
- Modify: `HANDOFF.md`
- Modify: `DEVLOG.md`

- [ ] **Step 1: 全量跑一遍**

Run: `powershell -ExecutionPolicy Bypass -File scripts\run_tests.ps1`
Expected: `RESULT total=51 passed=51 failed=0`，退出码 0。再做一次干净重编确认零警告：`cmake --build --preset debug --clean-first --target quartz_tests`，输出里搜不到 "warning"。

- [ ] **Step 2: 写 docs/验收记录-S0b1.md**

```markdown
# S0-b1 验收记录：日志、看门狗、线程宿主、崩溃守卫

> 记录时间：（实际时间）
> 对应计划：docs/superpowers/plans/2026-09-02-quartz-s0b1-foundation-threads-logging.md
> 自动化基线：scripts/run_tests.ps1 → RESULT total=51 passed=51 failed=0；干净重编零警告

| # | 验收项 | 判定 | 证据 |
|---|---|---|---|
| 1 | 日志六级、定宽格式、阈值过滤、审计不受阈值影响 | 通过 | TestLogger |
| 2 | 环形缓冲、滚动文件上限、审计单独落盘 | 通过 | TestLogger |
| 3 | 日志异步：队列满 DropOldest 计数、flush 屏障、关闭态不崩 | 通过 | TestLogger |
| 4 | 看门狗 3 倍 Warn、10 倍 Alarm、只升不降、心跳恢复、回调、监视线程 | 通过 | TestWatchdog |
| 5 | WorkerHost：onStarted/onStopping 在工作线程、定时器归工作线程、finished→deleteLater、invoke、心跳登记 | 通过 | TestWorkerHost |
| 6 | WorkerHost 超时强制终止并记 Fatal | 通过 | TestWorkerHost「不响应的 worker 超时被强制终止」 |
| 7 | 崩溃守卫：真崩子进程产生 minidump 与遗言（访问违例、std::terminate 各一） | 通过 | TestCrashGuard |
| 8 | 遗言含上下文、看门狗快照、最后 200 行日志 | 通过 | TestCrashGuard |
| 9 | 关闭系统错误弹框 | 部分 | SetErrorMode 已调，无自动化断言，需实机观察崩溃时不弹框 |

## 遗留 Minor（本切片评审记录）

（执行时由评审结论填写；S0-a 的遗留清单见 docs/验收记录-S0a.md，本切片处理了其第 24 条）
```

- [ ] **Step 3: 更新 README.md、HANDOFF.md、DEVLOG.md**

README：状态段改为「当前状态：**S0-b1 完成**（日志、看门狗、线程宿主、崩溃守卫，51 项测试全绿），S0-b2 进行中。」并保留原有链接，验收记录链接改为同时列 S0a 与 S0b1；③ 节末行 `RESULT total=29 passed=29 failed=0` 改为 `RESULT total=51 passed=51 failed=0`。

HANDOFF：第 2 节加 `- [x] S0-b1 完成：Logger、Watchdog、WorkerHost、CrashGuard，51 项测试全绿，验收记录 docs/验收记录-S0b1.md`；第 3 节把「写 S0-b 计划」一条改为「写 S0-b2 计划：quartz_abi.dll 契约、插件宿主与指纹校验、空算子插件模板、SimCamera、无头模式、空运行画面」；第 5 节改为 1. 读 docs/验收记录-S0b1.md 的遗留 Minor；2. 写 S0-b2 计划；3. 每次改动后更新 DEVLOG.md。头部保存时间与触发原因更新。

DEVLOG 顶部：
```
### HH:MM - S0-b1 收尾：验收记录与状态同步
- **修改文件**: `docs/验收记录-S0b1.md`, `README.md`, `HANDOFF.md`
- **修改类型**: 新增 / 修改
- **修改内容**: S0-b1 验收记录（51 项全绿、干净重编零警告）；README 状态与 RESULT 行改 51；HANDOFF 指向 S0-b2
- **关联功能**: 工程底座 S0-b1 收尾
```

- [ ] **Step 4: 提交**

```powershell
git add "docs/验收记录-S0b1.md" README.md HANDOFF.md DEVLOG.md
git commit -m "docs: S0-b1 验收记录与状态更新

Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>"
```

---

## 自查

**规格覆盖**：§4.4 WorkerHost 的 start/stop 协议、onStarted 里建 QTimer、invokeMethod 跨线程、循环里 beat → Task 3；§4.5 Logger 六级、模块名与线程名、三个 sink、独立线程队列 → Task 1；CrashGuard 的 minidump、最后 200 行、方案名与版本（contextProvider）、各线程最近心跳、不自动重启 → Task 4；Watchdog 登记周期、500 ms 巡检、3 倍 Warn、10 倍 Alarm、通知界面（回调）→ Task 2。§4.5 里「日志写入走独立线程的队列，调用方不阻塞」由 BoundedQueue DropOldest 保证。

**占位符扫描**：验收记录里「（实际时间）」与「（执行时由评审结论填写）」是运行期填写项；其余无 TBD。

**类型一致性**：`Watchdog::WorkerStatus` 字段名在 Task 2 头文件、Task 4 遗言拼接、TestWatchdog 一致；`Logger::ringSnapshot()` 返回 `QStringList`，Task 4 用 `qsizetype` 索引；`WorkerBase::beat()` 调 `Watchdog::instance().beat(name)`，Task 3 心跳用例依赖 Task 2 的 `registerWorker/unregisterWorker/snapshot/stateOf`；测试计数 29 → 37 → 42 → 48 → 51 与各任务 Expected 一致。

---

## 执行后记（2026-09-02 终审修复）

计划正文里的代码块已在执行期按裁定 4–16 同步；终审（整条分支复审）之后又做了一波修复，共三次提交，代码块**未**再回写，以 `docs/验收记录-S0b1.md` 的「终审修复」一节与当前源码为准：

- `42e4a63` C1 每线程 terminate 处理器（`CrashGuard::installForCurrentThread()`，Logger 写线程 / Watchdog 巡检线程 / WorkerHost 工作线程入口自动装，`thread-throw` 子进程用例）；I3 线程顶层兜底（`HostThread::run()` 记 Fatal 后 rethrow 保留 dump）；I4 单例故意泄漏与 `shutdownFoundation()`；M3。
- `d1a363e` I2 Logger 生命周期互斥；I5 WorkerHost `m_ptrMutex` 只护指针；I6 滚动失败退化为截断并退避；M1 线程自行退出时也注销看门狗。
- `6b1541f` M2 看门狗计时余量（100 ms 周期）；M7 多生产者压测；M4/M8；README、验收记录、HANDOFF 同步（测试 51 → 53）。

未在本切片处理、需回写 spec 或留给 S0-b2 计划的：I1（静态库单例跨 DLL 分层）、停机与静态析构顺序写入 spec §10、M9（purecall / invalid_parameter / 堆损坏 __fastfail）、`StopResult::Terminated` 之后的进程出口。
