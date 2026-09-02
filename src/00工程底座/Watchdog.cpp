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
