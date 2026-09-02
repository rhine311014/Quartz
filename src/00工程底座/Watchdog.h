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
    void registerWorker(const QString& strName, int nPeriodMs);   // 20260902 ZJH 重复登记 = 覆盖周期并复位为 Ok
    void unregisterWorker(const QString& strName);
    void beat(const QString& strName);                           // 20260902 ZJH 未登记的忽略
    bool start(int nCheckIntervalMs = 500);                      // 20260902 ZJH 已运行返回 false
    void stop();
    bool isRunning() const;
    State stateOf(const QString& strName) const;                 // 20260902 ZJH 未登记返回 Ok
    QVector<WorkerStatus> snapshot() const;
    bool trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：限时拿锁，拿不到返回 false
    void setCallback(Callback cb);                               // 20260902 ZJH 状态变化时调用（巡检线程或 beat 的调用线程），回调里不能调 stop()：那会让轮询线程 join 自己
    void checkNow();                                             // 20260902 ZJH 立即巡检一次（测试与崩溃守卫用）
    void resetForTests();                                        // 20260902 ZJH stop + 清空登记与回调
    static const char* stateName(State s);                       // 20260902 ZJH "Ok" "Warn" "Alarm"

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
