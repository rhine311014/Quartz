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
#include <thread>
#include <vector>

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

struct LoggerFixture {   // 20260902 ZJH 每个用例独立目录，结束时复位单例并删目录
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
    CHECK(s.length() == 23 + strTail.length());   // 20260902 ZJH 时间固定 23 字符：yyyy-MM-dd HH:mm:ss.zzz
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
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));   // 20260902 ZJH 环形容量 3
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
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));   // 20260902 ZJH 120 字节 / 最多 3 个文件
    for (int i = 0; i < 40; ++i) QZ_LOGI("F", QString("0123456789abcdef-%1").arg(i));   // 20260902 ZJH 每行约 60 字节
    REQUIRE(Logger::instance().flush());
    Logger::instance().stop();
    CHECK(QFile::exists(fx.strDir + "/quartz.log"));
    CHECK(QFile::exists(fx.strDir + "/quartz.1.log"));
    CHECK(QFile::exists(fx.strDir + "/quartz.2.log"));
    CHECK_FALSE(QFile::exists(fx.strDir + "/quartz.3.log"));
    CHECK(QFileInfo(fx.strDir + "/quartz.1.log").size() >= 120);   // 20260902 ZJH 归档的一定是写满的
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
    for (int i = 0; i < 5; ++i) QZ_LOGI("Q", QString("m%1").arg(i));   // 20260902 ZJH 写线程还没起：队列只留最后 2 条
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    REQUIRE(waitFor([&] { return pMem->snapshot().size() == 2; }, 2000));   // 20260902 ZJH 先让写线程把 2 条排空，再推 flush 屏障
    REQUIRE(Logger::instance().flush());
    CHECK(Logger::instance().droppedCount() == 4);   // 20260902 ZJH 1 条随旧队列丢弃 + 3 条 DropOldest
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
    QZ_LOGE("S", "while stopped");       // 20260902 ZJH 关闭态：不崩，计丢弃
    CHECK(Logger::instance().droppedCount() >= 1);
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    QZ_LOGE("S", "after");
    REQUIRE(Logger::instance().flush());
    CHECK(pMem->snapshot().size() == 2);
}

// 20260929 ZJH ③ 修复（TRIAL-PA-2，先红后绿）：审计文件打不开时原来 (void) 掉——之后每条审计静默丢弃，没有任何地方看得出来，
// 试跑真发照样真写 PLC。现在：打不开 / 冲不下去计丢失、报不健康；原因排除之后下一条审计或下一次冲刷自己重开
TEST_CASE("Logger ③ 修复: 审计文件打不开时计丢失并报不健康；能写了自己重开") {
    LoggerFixture fx;
    const QString strAudit = fx.strDir + "/audit.log";
    REQUIRE(QDir().mkpath(strAudit));   // 同名目录占住：审计文件打不开
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    CHECK_FALSE(Logger::instance().auditHealthy());
    Logger::instance().audit("甲", "改参", "1", "2");
    REQUIRE(Logger::instance().flush());
    CHECK(Logger::instance().auditLostCount() == 1);
    CHECK_FALSE(Logger::instance().auditHealthy());
    REQUIRE(QDir(strAudit).removeRecursively());   // 占位挪走：下一条审计当场重开
    Logger::instance().audit("甲", "改参", "2", "3");
    REQUIRE(Logger::instance().flush());
    CHECK(Logger::instance().auditHealthy());
    CHECK(Logger::instance().auditLostCount() == 1);
    QFile f(strAudit);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QString strAll = QString::fromUtf8(f.readAll());
    f.close();
    CHECK(strAll.contains("2 -> 3"));
    CHECK_FALSE(strAll.contains("1 -> 2"));   // 丢了的那条就是丢了（计数里有）
    Logger::instance().stop();
    CHECK_FALSE(Logger::instance().auditHealthy());   // 没在跑：审计进不了盘
    // 冲刷也会重开：再占住、再起，不写审计——占位挪走后只冲刷一次就恢复（试跑真发打开前就靠这一下现核）
    REQUIRE(QFile::remove(strAudit));
    REQUIRE(QDir().mkpath(strAudit));
    REQUIRE(Logger::instance().start(cfgFor(fx.strDir)));
    CHECK_FALSE(Logger::instance().auditHealthy());
    REQUIRE(QDir(strAudit).removeRecursively());
    REQUIRE(Logger::instance().flush());
    CHECK(Logger::instance().auditHealthy());
}

TEST_CASE("Logger: 多线程并发投递，账目平衡") {
    // 20260902 ZJH 终审 M7：前 8 个 Logger 用例全从主线程投产，多生产者这条路一次都没压过。
    // 这里 8 条线程各 2000 行同时投，断言不崩且账目平衡——每一行要么写到了 sink，要么被计进了 droppedCount，不许凭空消失
    LoggerFixture fx;
    Logger::instance().setQueueCapacity(1024);   // 20260902 ZJH 故意给小队列：8 条生产者一定撞满它，逼出 DropOldest 那条路
    auto pMem = std::make_shared<MemorySink>();
    Logger::instance().addSink(pMem);
    LoggerConfig c = cfgFor(fx.strDir);
    c.nMaxFileBytes = 4 * 1024 * 1024;   // 20260902 ZJH 压测不测滚动：120 字节那份配置会让 16000 行滚上几千次，用例要跑到分钟级
    REQUIRE(Logger::instance().start(c));
    constexpr int nThreads = 8;
    constexpr int nPerThread = 2000;
    std::vector<std::thread> vecThreads;
    vecThreads.reserve(nThreads);
    for (int t = 0; t < nThreads; ++t) {
        vecThreads.emplace_back([t] {
            for (int i = 0; i < nPerThread; ++i) QZ_LOGI("MP", QStringLiteral("t%1-%2").arg(t).arg(i));
        });
    }
    for (std::thread& th : vecThreads) th.join();
    REQUIRE(Logger::instance().flush());
    const QStringList lst = pMem->snapshot();
    // 20260902 ZJH 账目：写出去的 + 丢掉的 = 投进来的。类型显式转一遍，qsizetype 与 quint64 直接比会有符号警告
    CHECK(static_cast<quint64>(lst.size()) + Logger::instance().droppedCount() == static_cast<quint64>(nThreads) * nPerThread);
    // 20260902 ZJH 并发下最怕的不是丢，是写出半截的脏行：逐行查非空（不用 CHECK 逐行断言，16000 次会把报告刷爆）
    bool bAnyEmpty = false;
    for (const QString& s : lst) { if (s.isEmpty()) { bAnyEmpty = true; break; } }
    CHECK_FALSE(bAnyEmpty);
}
