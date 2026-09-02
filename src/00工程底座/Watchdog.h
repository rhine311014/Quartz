#pragma once
#include "FoundationExport.h"   // 20260902 ZJH Watchdog 的实现随 quartz_abi.dll 迁走，公开方法需要导出宏跨边界可见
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

    QUARTZ_FOUNDATION_API static Watchdog& instance();
    QUARTZ_FOUNDATION_API void registerWorker(const QString& strName, int nPeriodMs);   // 20260902 ZJH 重复登记 = 覆盖周期并复位为 Ok
    QUARTZ_FOUNDATION_API void unregisterWorker(const QString& strName);
    QUARTZ_FOUNDATION_API void beat(const QString& strName);                           // 20260902 ZJH 未登记的忽略
    QUARTZ_FOUNDATION_API bool start(int nCheckIntervalMs = 500);                      // 20260902 ZJH 已运行返回 false
    QUARTZ_FOUNDATION_API void stop();
    QUARTZ_FOUNDATION_API bool isRunning() const;
    QUARTZ_FOUNDATION_API State stateOf(const QString& strName) const;                 // 20260902 ZJH 未登记返回 Ok
    QUARTZ_FOUNDATION_API QVector<WorkerStatus> snapshot() const;
    QUARTZ_FOUNDATION_API bool trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：限时拿锁，拿不到返回 false
    QUARTZ_FOUNDATION_API void setCallback(Callback cb);                               // 20260902 ZJH 状态变化时调用（巡检线程或 beat 的调用线程），回调里不能调 stop()：那会让轮询线程 join 自己
    QUARTZ_FOUNDATION_API void checkNow();                                             // 20260902 ZJH 立即巡检一次（测试与崩溃守卫用）
    QUARTZ_FOUNDATION_API void resetForTests();                                        // 20260902 ZJH stop + 清空登记与回调
    QUARTZ_FOUNDATION_API static const char* stateName(State s);                       // 20260902 ZJH "Ok" "Warn" "Alarm"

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
