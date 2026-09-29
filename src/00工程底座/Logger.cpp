#include "Logger.h"
#include "CrashGuard.h"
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

bool RingSink::trySnapshot(QStringList& out, int nTimeoutMs) const {
    // 20260902 ZJH 崩溃线程可能正是在 write() 里持锁时崩的，普通 lock 会自锁；限时拿不到就放弃这段信息
    if (!m_mutex.tryLock(nTimeoutMs)) return false;
    out.clear();
    out.reserve(static_cast<qsizetype>(m_deque.size()));
    for (const QString& s : m_deque) out.append(s);
    m_mutex.unlock();
    return true;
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
    const bool bOk = m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    // 20260902 ZJH 打不开只能丢行，但不能连丢了多少都不知道：计数给上层查（磁盘满、目录被删都长这样）
    if (!bOk) m_nOpenFailures.fetch_add(1, std::memory_order_relaxed);
    return bOk;
}

void RotatingFileSink::write(const LogEntry&, const QString& strLine) {
    if (!m_file.isOpen() && !openCurrent()) return;    // 20260902 ZJH 打不开就丢这一行：日志不能反过来拖垮主流程
    m_file.write(strLine.toUtf8());
    m_file.write("\n", 1);
    if (m_file.size() < m_nMaxBytes) return;           // 20260902 ZJH 没写满，最常见的路径，先走掉
    // 20260902 ZJH 滚动坏掉时退避：每 100 次超限写才重试一次。上限因此松成「maxBytes + 100 行」，仍然是有界的，
    // 比每行都做一次完整滚动（写线程被 I/O 打死）好得多
    if (m_bRotateBroken && ++m_nWritesSinceBroken < 100) return;
    rotate();
}

void RotatingFileSink::flush() { if (m_file.isOpen()) m_file.flush(); }

QString RotatingFileSink::currentPath() const { return pathOf(0); }

void RotatingFileSink::rotate() {
    // 20260902 ZJH 最老的删掉，其余整体后移一号，当前文件变成 .1，再开一个新的当前文件
    m_file.close();
    (void)QFile::remove(pathOf(m_nMaxFiles - 1));   // 20260902 ZJH 删不掉最多多留一个归档，不影响下面那步，不值得为它退化
    for (int i = m_nMaxFiles - 2; i >= 1; --i) {
        // 20260902 ZJH 中间号搬不动同样不致命（那一号会被下一轮覆盖或留成重号旧档），继续往下走
        if (QFile::exists(pathOf(i))) (void)QFile::rename(pathOf(i), pathOf(i + 1));
    }
    // 20260902 ZJH 这一步才是「日志占盘有上限」的命门（终审 I6）：Windows 上别的进程（编辑器、杀毒、日志查看器）
    // 占着 .1 时 rename 会失败，当前文件还是那个已经超限的文件，再 Append 重开就等于每写一行都要滚一次——
    // 磁盘无上限增长，写线程被 I/O 打死。失败就退化成截断当前文件：宁可丢掉这一段旧日志，也要保住上限
    if (!QFile::rename(pathOf(0), pathOf(1))) {
        // 20260902 ZJH 只报一次：这里跑在写线程上，绝不能用 QZ_LOG（会再进日志队列自激），只能走 Qt 自己的告警通道
        if (!m_bRotateBroken) qWarning("RotatingFileSink: rotate failed, truncating %s", qUtf8Printable(pathOf(0)));
        m_bRotateBroken = true;
        m_nWritesSinceBroken = 0;
        m_file.setFileName(pathOf(0));
        // 20260902 ZJH Truncate 而不是 Append：Append 会接着写那个已经超限的文件，上限就彻底没了
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) m_nOpenFailures.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    m_bRotateBroken = false;   // 20260902 ZJH 这轮滚成了：占着文件的进程已经放手，退避解除
    m_nWritesSinceBroken = 0;
    (void)openCurrent();
}

// ---------- AuditFileSink ----------
AuditFileSink::AuditFileSink(const QString& strDir) {
    QDir().mkpath(strDir);
    m_file.setFileName(strDir + QStringLiteral("/audit.log"));
    // 20260902 ZJH 审计文件打不开就无法落审计条目，但不能因日志问题导致业务崩溃，故忽略打开失败
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：照旧不拦业务，但记下「不健康」——原来 (void) 掉之后每条审计静默丢弃，没有任何地方看得出来
    (void)reopen();
}

bool AuditFileSink::reopen() {
    const bool bOk = m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    m_bHealthy.store(bOk, std::memory_order_relaxed);
    return bOk;
}

AuditFileSink::~AuditFileSink() {
    if (m_file.isOpen()) { m_file.flush(); m_file.close(); }
}

void AuditFileSink::write(const LogEntry& e, const QString& strLine) {
    if (!e.bAudit) return;
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：没开着就当场重开（照 RotatingFileSink：目录被删 / 文件被占过后恢复了就自己接上）；
    // 还是打不开就丢这一条并计数（写线程里绝不能记日志：会自激）
    if (!m_file.isOpen() && !reopen()) {
        m_nLost.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    m_file.write(strLine.toUtf8());
    m_file.write("\n", 1);
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：每条都冲到系统——审计条目少而要紧（进程崩了，缓冲里的审计就没了）；
    // 冲不下去（磁盘满、句柄失效）算这一条丢了、标不健康，关掉让下一条重开
    if (!m_file.flush()) {
        m_nLost.fetch_add(1, std::memory_order_relaxed);
        m_bHealthy.store(false, std::memory_order_relaxed);
        m_file.close();
    }
}

void AuditFileSink::flush() {
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：没开着就借这次冲刷重开一次（Logger::flush 在写线程上调到这里）——原因排除之后不必等下一条审计
    // 才恢复；试跑真发打开前就靠这一下现核审计落得了盘
    if (!m_file.isOpen()) {
        (void)reopen();
        return;
    }
    if (!m_file.flush()) {
        m_bHealthy.store(false, std::memory_order_relaxed);
        m_file.close();
    }
}

// ---------- Logger ----------
Logger& Logger::instance() {
    // 20260902 ZJH 故意泄漏、永不析构（终审 I4）：函数内静态的析构顺序由「谁先第一次调用」决定，
    // 看门狗巡检线程里的 QZ_LOGW 完全可能是 Logger 的第一次构造，于是 Logger 反而先于 Watchdog 析构；
    // 崩溃处理器又最可能在静态析构期触发，那时再读日志环形缓冲就是读已析构对象。
    // 不析构就没有这些顺序问题，代价是进程退出时不还这块内存（OS 会收）；要落盘请显式调 shutdownFoundation()
    static Logger* s_pLogger = new Logger;
    return *s_pLogger;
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

std::shared_ptr<BoundedQueue<LogEntry>> Logger::queue() const {
    QMutexLocker locker(&m_mutex);
    return m_pQueue;
}

bool Logger::start(const LoggerConfig& cfg, QString* pErr) {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 start 时无锁的「先查再改」两边都能过检查，第二次给还在跑的 std::thread 赋值会直接 terminate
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
    queue()->restart();                       // 20260902 ZJH 上次 stop 把队列关了，重开
    m_bRunning.store(true);
    m_thread = std::thread([this] { writerLoop(); });
    return true;
}

void Logger::stop() {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 stop 会对同一个 std::thread 各 join 一次，那是未定义行为；持这把锁 join 期间写线程只要 m_mutex，不会来等它
    if (!m_bRunning.load()) return;
    m_bStopRequested.store(true);
    queue()->stop();                          // 20260902 ZJH 关闭：写线程取完剩余后 pop 返回 false 退出；此后 log 的 push 返回 false
    if (m_thread.joinable()) m_thread.join();
    QMutexLocker locker(&m_mutex);
    if (m_pFileSink)  m_pFileSink->flush();
    if (m_pAuditSink) m_pAuditSink->flush();
    for (auto& p : m_vecSinks) p->flush();
    m_pFileSink.reset();
    m_pAuditSink.reset();                      // 20260902 ZJH m_pRing 保留：崩溃守卫要在停机后还能拿到最后几行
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
    if (!queue()->push(std::move(e))) m_nDropped.fetch_add(1, std::memory_order_relaxed);   // 20260902 ZJH 关闭态才会 false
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

bool Logger::auditHealthy() const {
    if (!m_bRunning.load()) return false;   // 没在跑：审计进不了盘
    QMutexLocker locker(&m_mutex);
    return m_pAuditSink && m_pAuditSink->healthy();
}

quint64 Logger::auditLostCount() const {
    QMutexLocker locker(&m_mutex);
    return m_pAuditSink ? m_pAuditSink->lostCount() : 0;
}
LogLevel Logger::minLevel() const { return static_cast<LogLevel>(m_nMinLevel.load()); }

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
    // 20260902 ZJH MSVC 的 set_terminate 是每线程的：写线程自己装一次，它上面逃出去的异常才有 dump 与遗言（终审 C1）
    CrashGuard::installForCurrentThread();
    const std::shared_ptr<BoundedQueue<LogEntry>> pQueue = queue();   // 20260902 ZJH 运行期间队列不会被换（setQueueCapacity/resetForTests 都要求未运行），取一次就够
    // 20260902 ZJH sink 指针只在线程不跑时被替换（start/stop/addSink 都要求未运行），这里不必加锁
    while (true) {
        LogEntry e;
        if (!pQueue->pop(e, 200)) {
            if (m_bStopRequested.load()) break;   // 20260902 ZJH 关闭且已取空
            continue;
        }
        if (e.pFlushMarker) {
            // 20260902 ZJH sink 的 flush 抛异常也必须把屏障放行：否则调用方要死等到 flush 超时，还会以为是队列没排空
            try {
                if (m_pFileSink)  m_pFileSink->flush();
                if (m_pAuditSink) m_pAuditSink->flush();
                for (auto& p : m_vecSinks) p->flush();
            } catch (const std::exception&) { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }
              catch (...)                   { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }
            e.pFlushMarker->set_value();
            continue;
        }
        const QString strLine = formatLogLine(e);
        // 20260902 ZJH 顶层兜底（设计文档 §2 原则 7）：某个 sink（用户自己加的、或磁盘满时的文件 sink）抛异常
        // 不能把整条写线程带走，只计数并接着写下一条。这里绝不能记日志：日志会再进队列，写线程等于给自己造活，出错时自激
        try {
            if (m_pRing)      m_pRing->write(e, strLine);
            if (m_pFileSink)  m_pFileSink->write(e, strLine);
            if (m_pAuditSink) m_pAuditSink->write(e, strLine);
            for (auto& p : m_vecSinks) p->write(e, strLine);
        } catch (const std::exception&) { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }
          catch (...)                   { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }
    }
}

QStringList Logger::ringSnapshot() const {
    std::shared_ptr<RingSink> pRing;
    { QMutexLocker locker(&m_mutex); pRing = m_pRing; }
    return pRing ? pRing->snapshot() : QStringList();
}

bool Logger::tryRingSnapshot(QStringList& out, int nTimeoutMs) const {
    std::shared_ptr<RingSink> pRing;
    if (!m_mutex.tryLock(nTimeoutMs)) return false;   // 20260902 ZJH 同理，Logger 自己的锁也只限时尝试
    pRing = m_pRing;
    m_mutex.unlock();
    if (!pRing) { out.clear(); return true; }
    return pRing->trySnapshot(out, nTimeoutMs);
}

quint64 Logger::droppedCount() const {
    return queue()->stats().nDropped + m_nDropped.load(std::memory_order_relaxed);
}

quint64 Logger::sinkErrorCount() const { return m_nSinkErrors.load(std::memory_order_relaxed); }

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
    stop();                            // 20260902 ZJH 先 stop（它自己拿 m_lifeMutex）再拿 m_mutex，两把锁始终前后串行、绝不嵌套
    QMutexLocker locker(&m_mutex);
    m_vecSinks.clear();
    m_pRing.reset();
    m_nDropped.store(0);
    m_nMinLevel.store(static_cast<int>(LogLevel::Info));
    m_pQueue = std::make_shared<BoundedQueue<LogEntry>>(8192, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{});
}

}
