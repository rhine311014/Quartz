#include "Watchdog.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "Logger.h"
#include <chrono>
#include <exception>

namespace quartz::foundation {

Watchdog& Watchdog::instance() {
    // 20260902 ZJH 故意泄漏、永不析构（终审 I4）：与 Logger 同理，函数内静态的析构顺序由首次调用决定，
    // 而崩溃处理器要读看门狗快照，它最可能在静态析构期触发。不析构就没有「读到已析构对象」这一说；
    // 巡检线程请用 shutdownFoundation() 显式停
    static Watchdog* s_pDog = new Watchdog;
    return *s_pDog;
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
        // 20260902 ZJH 顶层兜底（设计文档 §2 原则 7）：cb 是外部代码（界面、上位机通知），它抛出的异常会顺着
        // 巡检线程一路穿到 std::terminate，整个进程陪葬。就地兜住只记一条错误，别的 worker 的报警照常发；
        // catch 里绝不能再调 cb：坏回调会被调用两次，第二次八成还是同样的异常
        if (cb) {
            try { cb(c.strName, c.state, c.nSilentMs); }
            catch (const std::exception& ex) { QZ_LOGE("Watchdog", QStringLiteral("%1 的状态回调抛异常：%2").arg(c.strName, QString::fromUtf8(ex.what()))); }
            catch (...)                      { QZ_LOGE("Watchdog", QStringLiteral("%1 的状态回调抛出非标准异常").arg(c.strName)); }
        }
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
    // 20260902 ZJH MSVC 的 set_terminate 是每线程的：巡检线程自己装一次，它上面逃出去的异常才有 dump 与遗言（终审 C1）
    CrashGuard::installForCurrentThread();
    while (!m_bStopRequested.load()) {
        // 20260902 ZJH 顶层兜底（设计文档 §2 原则 7）：checkNow 里除了回调（已各自兜住）还有日志与容器分配，
        // 任何一处抛出来都不能让巡检线程死掉——线程一死看门狗就再也不报警，比报错更危险。记一条错误接着下一轮
        try {
            checkNow();
        } catch (const std::exception& ex) {
            QZ_LOGE("Watchdog", QStringLiteral("巡检本轮异常：%1").arg(QString::fromUtf8(ex.what())));
        } catch (...) {
            QZ_LOGE("Watchdog", QStringLiteral("巡检本轮抛出非标准异常"));
        }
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

QVector<Watchdog::WorkerStatus> Watchdog::snapshot() const {
    QMutexLocker locker(&m_mutex);
    QVector<WorkerStatus> vec;
    for (const auto& [strName, info] : m_mapWorkers) vec.push_back({strName, info.nPeriodMs, info.nLastBeatUs, info.state});
    return vec;
}

bool Watchdog::trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const {
    // 20260902 ZJH worker 可能在 beat() 里持锁时崩，崩溃线程再普通 lock 就自锁；限时拿不到就放弃
    if (!m_mutex.tryLock(nTimeoutMs)) return false;
    out.clear();
    for (const auto& [strName, info] : m_mapWorkers) out.push_back({strName, info.nPeriodMs, info.nLastBeatUs, info.state});
    m_mutex.unlock();
    return true;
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
