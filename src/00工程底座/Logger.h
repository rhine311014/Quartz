#pragma once
#include "FoundationExport.h"   // 20260902 ZJH Logger 的实现随 quartz_abi.dll 迁走，公开方法与两个自由函数需要导出宏跨边界可见
#include <QtGlobal>
#include <QDate>   // 20261021 ZJH HC13-P5：按天滚的当前日期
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
QUARTZ_FOUNDATION_API const char* logLevelName(LogLevel level);   // 20260902 ZJH 定宽 5 字符："TRACE" "DEBUG" "INFO " "WARN " "ERROR" "FATAL"；控制器裁定 2：不在方案导出清单里，但 TestLogger.cpp 直接调用，随 Logger.cpp 迁入 abi 后不导出会 LNK2019，故补加

// 20260902 ZJH 一条日志。时间用墙钟毫秒：日志是给人看的，要能对上现场的钟；帧龄才用单调时钟
struct LogEntry {
    qint64   nTsMs = 0;  // 20261031 ZJH 墙钟毫秒时刻（自 1970 年起）
    LogLevel level = LogLevel::Info;  // 20261031 ZJH 级别
    QString  strModule;               // 20261031 ZJH 模块名
    QString  strThread;               // 20261031 ZJH 写这一条的线程名
    QString  strText;                 // 20261031 ZJH 正文
    bool     bAudit = false;                                   // 20260902 ZJH 审计条目：谁在何时把什么从 A 改成 B
    std::shared_ptr<std::promise<void>> pFlushMarker;          // 20260902 ZJH 非空表示这是 flush 屏障，不是日志
};

QUARTZ_FOUNDATION_API QString formatLogLine(const LogEntry& e);   // 20260902 ZJH "2026-09-02 17:40:01.123 [INFO ] [模块] [线程] 文本"

// 20260902 ZJH sink 只在写线程被调用，write 不必加锁；被别的线程读的接口（snapshot）自己加锁
class ILogSink {
public:
    virtual ~ILogSink() = default;  // 20261031 ZJH 虚析构：经基类指针删 sink 时也能析构干净
    virtual void write(const LogEntry& e, const QString& strLine) = 0;  // 20261031 ZJH 写一行：e 是原始条目，strLine 是排好的一行
    virtual void flush() {}         // 20261031 ZJH 把缓冲冲到系统，缺省什么都不做
};

// 20260902 ZJH 界面环形缓冲：只留最近 N 行，界面日志面板与崩溃守卫直接取快照
class RingSink : public ILogSink {
public:
    explicit RingSink(int nCapacity);  // 20261031 ZJH nCapacity 是最多保留的行数（至少 1）
    void write(const LogEntry& e, const QString& strLine) override;  // 20261031 ZJH 追加一行，超出容量就丢最老的
    QStringList snapshot() const;      // 20261031 ZJH 全部保留行的拷贝（持锁）
    bool trySnapshot(QStringList& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：限时拿锁，拿不到返回 false，绝不在崩溃线程上死等
private:
    const int           m_nCapacity;   // 20261031 ZJH 最多保留的行数
    std::deque<QString> m_deque;       // 20261031 ZJH 最近的若干行，队头最老
    mutable QMutex      m_mutex;       // 20261031 ZJH 护住行队列（const 方法也要加锁，故用「mutable」）
};

// 20260902 ZJH 滚动文件：base.log 写满 nMaxBytes 就整体后移一号，最老的删掉，磁盘占用有上限
// 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-4）：再按天滚——nRetainDays > 0 时，
// 一行日志的日期（本地）与当前文件里的那一天不同，先把这一天的文件整批改名成带日期的归档（base.log → base.<日期>.log、base.i.log → base.<日期>.i.log），
// 再开新的 base.log。**当前文件名照旧是 base.log**（诊断包、现场排查、脚本都认它）。归档按文件名里的日期留 nRetainDays 天、总数不超过 nMaxArchives。
// nRetainDays = 0：只按大小滚（原行为，逐字不变）
class RotatingFileSink : public ILogSink {
public:
    // 20261021 ZJH HC13-P5：公开成员补导出宏——按天滚的用例要直接构造它、喂手写时刻的条目（同 FoundationExport.h 的惯例：只标函数、不标类）
    QUARTZ_FOUNDATION_API RotatingFileSink(const QString& strDir, const QString& strBaseName, qint64 nMaxBytes, int nMaxFiles, int nRetainDays = 0, int nMaxArchives = 200);
    QUARTZ_FOUNDATION_API ~RotatingFileSink() override;  // 20261031 ZJH 析构时冲刷并关文件
    QUARTZ_FOUNDATION_API void write(const LogEntry& e, const QString& strLine) override;  // 20261031 ZJH 写一行，必要时按天归档、按大小滚动
    QUARTZ_FOUNDATION_API void flush() override;         // 20261031 ZJH 把文件缓冲冲到系统
    QUARTZ_FOUNDATION_API QString currentPath() const;   // 20261031 ZJH 当前文件路径（base.log）
    // 20260902 ZJH 当前文件打不开的次数：磁盘满、目录被删、被别的进程独占时日志会整段丢，靠这个数才查得出来。
    // 原子只是为了让别的线程读它不算数据竞争，写它的永远只有写线程
    quint64 openFailureCount() const { return m_nOpenFailures.load(std::memory_order_relaxed); }
private:
    QString pathOf(int nIndex) const;   // 20260902 ZJH 0 = base.log，i = base.i.log
    bool    openCurrent();              // 20261031 ZJH 打开当前文件（追加），失败计一次
    void    rotate();                   // 20261031 ZJH 按大小滚：整体后移一号，最老的删掉
    // 20261021 ZJH HC13-P5：按天滚的几件事（只在写线程上调）
    void    noteDayOf(qint64 nTsMs);                         // 20261021 ZJH 这一行的日期跟当前文件的那一天不同就滚
    void    rollDay();                                       // 20261021 ZJH 当前这一天的文件整批改成带日期的归档、开新文件
    void    pruneArchives(const QDate& dateToday);           // 20261021 ZJH 删超过保留天数 / 总数上限的归档
    static constexpr int kMaxSameDayTags = 100;             // 20261021 ZJH 同一天归档撞名时最多试到第几个序号
    const QString m_strDir;  // 20261031 ZJH 日志目录
    const QString m_strBaseName;    // 20261031 ZJH 文件基名，如 quartz
    const qint64  m_nMaxBytes;      // 20261031 ZJH 单个文件的字节上限
    const int     m_nMaxFiles;      // 20261031 ZJH 按大小滚动保留的文件数（含当前，至少 2）
    const int     m_nRetainDays;    // 20261021 ZJH HC13-P5：归档留几天（0 = 不按天滚）
    const int     m_nMaxArchives;   // 20261021 ZJH HC13-P5：归档总数上限
    QDate         m_dateCurrent;    // 20261021 ZJH HC13-P5：当前 base.log 里是哪一天的（无效 = 还不知道）
    qint64        m_nDayStartMs = 0;   // 20261021 ZJH HC13-P5：m_dateCurrent 那一天本地零点的时刻（判同一天不必每行转日期）
    qint64        m_nDayEndMs = 0;     // 20261021 ZJH 次日零点
    QFile         m_file;              // 20261031 ZJH 当前文件
    // 20260902 ZJH 滚动坏掉了（rename 失败，多半是别的进程占着归档文件）。坏着的时候每 100 次写才重试一次滚动：
    // 不退避的话每写一行都要做一次完整滚动（删 + 一串 rename + 重开），写线程会被 I/O 打死。只在写线程上读写，不用原子
    bool                 m_bRotateBroken = false;
    quint64              m_nWritesSinceBroken = 0;  // 20261031 ZJH 滚动坏着以来超限写了几次，满 100 再试
    std::atomic<quint64> m_nOpenFailures{0};        // 20261031 ZJH 当前文件打不开的累计次数
};

// 20260902 ZJH 审计单独一份文件，只收 bAudit 条目，不滚动：审计要能追溯，宁可占盘也不许自动删
class AuditFileSink : public ILogSink {
public:
    explicit AuditFileSink(const QString& strDir);  // 20261031 ZJH strDir 是日志目录，审计写在其中的 audit.log
    ~AuditFileSink() override;                      // 20261031 ZJH 析构时冲刷并关文件
    void write(const LogEntry& e, const QString& strLine) override;  // 20261031 ZJH 只写审计条目，每条都冲到系统
    void flush() override;  // 20261031 ZJH 冲刷，文件没开着时借机重开
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：审计文件最近一次打开 / 冲刷成功没有；丢了几条（打不开 / 冲不下去）。
    // 原子只为让别的线程读它不算数据竞争，写它的永远只有写线程（构造时除外）
    bool    healthy() const { return m_bHealthy.load(std::memory_order_relaxed); }
    quint64 lostCount() const { return m_nLost.load(std::memory_order_relaxed); }  // 20261031 ZJH 丢掉的审计条数
private:
    bool reopen();   // 20260929 ZJH 打开（追加）；结果记进 m_bHealthy
    QFile                m_file;  // 20261031 ZJH 审计文件 audit.log
    std::atomic<bool>    m_bHealthy{false};  // 20261031 ZJH 最近一次打开或冲刷是否成功
    std::atomic<quint64> m_nLost{0};         // 20261031 ZJH 丢掉的审计条数
};

// 20261031 ZJH 日志器的启动配置
struct LoggerConfig {
    QString  strDir;                                     // 20260902 ZJH 空则用 Paths::logs()
    QString  strBaseName = QStringLiteral("quartz");     // 20260902 ZJH quartz.log / quartz.1.log …
    qint64   nMaxFileBytes = 10 * 1024 * 1024;           // 20261031 ZJH 单个文件 10 MB 就按大小滚
    int      nMaxFiles = 20;  // 20261031 ZJH 按大小滚动保留的文件数
    int      nRingCapacity = 2000;                       // 20261031 ZJH 界面环形缓冲保留的行数
    LogLevel minLevel = LogLevel::Info;                  // 20261031 ZJH 起始级别阈值
    // 20261021 ZJH HC13-P5（设计 R5-4）：按天滚——归档（quartz.<日期>.log）留几天；0 = 只按大小滚（原行为）。归档总数上限另有 nMaxArchives
    int      nRetainDays = 30;
    int      nMaxArchives = 200;  // 20261031 ZJH 按天归档的总数上限
};

// 20260902 ZJH 进程唯一的日志器（设计文档 §4.5）。调用方只把条目推进有界队列，写盘在独立线程；
// 队列满按 DropOldest 丢并计数，绝不让日志把采集线程拖住。start 之前的 log 先攒在队列里
class Logger {
public:
    QUARTZ_FOUNDATION_API static Logger& instance();  // 20261031 ZJH 进程唯一的日志器（故意泄漏、永不析构）
    QUARTZ_FOUNDATION_API bool start(const LoggerConfig& cfg, QString* pErr = nullptr);   // 起写线程；已运行返回 false
    QUARTZ_FOUNDATION_API void stop();                                                    // 排空队列、flush 全部 sink、停线程；关闭态下 log 被丢弃并计数
    QUARTZ_FOUNDATION_API bool isRunning() const;     // 20261031 ZJH 写线程在不在跑
    // 20261031 ZJH 记一条日志：低于阈值直接丢，否则推进队列
    QUARTZ_FOUNDATION_API void log(LogLevel level, const QString& strModule, const QString& strText);
    QUARTZ_FOUNDATION_API void audit(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo);   // 不受阈值过滤
    QUARTZ_FOUNDATION_API void setMinLevel(LogLevel level);          // 20261031 ZJH 改级别阈值，任意线程可调
    QUARTZ_FOUNDATION_API LogLevel minLevel() const;                 // 20261031 ZJH 当前级别阈值
    QUARTZ_FOUNDATION_API bool flush(int nTimeoutMs = 2000);         // 等队列排空并 flush 所有 sink；未运行直接返回 true
    QUARTZ_FOUNDATION_API QStringList ringSnapshot() const;          // 未 start 为空；stop 后仍保留，崩溃守卫停机后也能拿到
    QUARTZ_FOUNDATION_API bool tryRingSnapshot(QStringList& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：两把锁都限时尝试；无环形缓冲时 out 为空并返回 true
    QUARTZ_FOUNDATION_API quint64 droppedCount() const;              // 队列满丢弃 + 关闭态丢弃
    // 20260902 ZJH sink 抛异常的次数：写线程顶层兜底只能计数（在写线程里记日志会自激），要排查落盘问题就看这个数
    QUARTZ_FOUNDATION_API quint64 sinkErrorCount() const;
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：审计落得了盘吗——在跑、且审计文件最近一次打开 / 冲刷成功；丢了几条审计（打不开 / 冲不下去）。
    // 健康只在写线程碰文件时更新：要现核一次先调 flush()（审计文件没开着时冲刷会重开）。试跑真发据此拒开
    QUARTZ_FOUNDATION_API bool auditHealthy() const;
    QUARTZ_FOUNDATION_API quint64 auditLostCount() const;                  // 20261031 ZJH 丢掉的审计条数
    QUARTZ_FOUNDATION_API void addSink(std::shared_ptr<ILogSink> pSink);   // 只能在未运行时调用；跨 start/stop 保留
    QUARTZ_FOUNDATION_API void setQueueCapacity(int nCapacity);            // 只能在未运行时调用；重建队列，旧队列里没写出去的条目计入丢弃
    QUARTZ_FOUNDATION_API void resetForTests();                            // stop + 清空用户 sink、环形缓冲、计数、阈值、队列
private:
    Logger();  // 20261031 ZJH 构造只建队列，start 才起写线程
    ~Logger();  // 20261031 ZJH 析构先停（单例故意泄漏，实际不会走到）
    Logger(const Logger&) = delete;  // 20261031 ZJH 禁止拷贝
    Logger& operator=(const Logger&) = delete;               // 20261031 ZJH 禁止拷贝赋值
    void writerLoop();               // 20261031 ZJH 写线程循环：取条目、逐个 sink 写
    static QString currentThreadName();                      // 20261031 ZJH 当前线程名，没起名的用十六进制 id
    std::shared_ptr<BoundedQueue<LogEntry>> queue() const;   // 20260902 ZJH 锁内取一份引用，调用方在锁外用
    std::shared_ptr<BoundedQueue<LogEntry>>  m_pQueue;   // 20260902 ZJH shared_ptr：换队列时正在用旧队列的调用方拿着自己的引用，旧队列活到它们用完
    std::vector<std::shared_ptr<ILogSink>>   m_vecSinks;     // 用户加的 sink
    std::shared_ptr<RingSink>                m_pRing;        // 20261031 ZJH 界面环形缓冲，stop 后仍保留
    std::shared_ptr<ILogSink>                m_pFileSink;    // 20261031 ZJH 滚动文件
    std::shared_ptr<AuditFileSink>           m_pAuditSink;   // 20260929 ZJH ③ 修复（TRIAL-PA-2）：具体类型，要问它健不健康
    std::thread                              m_thread;       // 20261031 ZJH 写线程
    std::atomic<bool>                        m_bRunning{false};  // 20261031 ZJH 写线程在跑
    std::atomic<bool>                        m_bStopRequested{false};  // 20261031 ZJH 已要求写线程退出
    std::atomic<int>                         m_nMinLevel{static_cast<int>(LogLevel::Info)};  // 20261031 ZJH 级别阈值，原子读写
    std::atomic<quint64>                     m_nDropped{0};      // 20261031 ZJH 关闭态被拒的条数，加上换队列时并进来的旧账
    std::atomic<quint64>                     m_nSinkErrors{0};   // 20260902 ZJH 写线程里 sink 抛异常的次数
    mutable QMutex                           m_mutex;         // 保护 sink 指针与队列的替换
    // 20260902 ZJH 只管 start/stop 的先后（终审 I2，写法同 Watchdog）：无锁的「先查再改」并发 start 时两边都能过检查，
    // 第二次给还在跑的 std::thread 赋值直接 terminate；并发 stop 会对同一个线程 join 两次，那是未定义行为。
    // 绝不能与 m_mutex 合并：stop 要持这把锁 join 写线程，而写线程一直在经 queue() 拿 m_mutex，合了必死锁
    mutable QMutex                           m_lifeMutex;
};

}

// 20260902 ZJH 宏只是省字：模块名用字符串字面量，文本用 QString
#define QZ_LOG(lvl, module, text)  ::quartz::foundation::Logger::instance().log((lvl), (module), (text))
#define QZ_LOGT(module, text) QZ_LOG(::quartz::foundation::LogLevel::Trace, (module), (text))  // 20261031 ZJH Trace 级：最细的跟踪
#define QZ_LOGD(module, text) QZ_LOG(::quartz::foundation::LogLevel::Debug, (module), (text))  // 20261031 ZJH Debug 级：调试信息
#define QZ_LOGI(module, text) QZ_LOG(::quartz::foundation::LogLevel::Info,  (module), (text))  // 20261031 ZJH Info 级：常规信息
#define QZ_LOGW(module, text) QZ_LOG(::quartz::foundation::LogLevel::Warn,  (module), (text))  // 20261031 ZJH Warn 级：警告
#define QZ_LOGE(module, text) QZ_LOG(::quartz::foundation::LogLevel::Error, (module), (text))  // 20261031 ZJH Error 级：错误
#define QZ_LOGF(module, text) QZ_LOG(::quartz::foundation::LogLevel::Fatal, (module), (text))  // 20261031 ZJH Fatal 级：致命错误
