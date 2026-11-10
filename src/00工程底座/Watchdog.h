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
    enum class State { Ok, Warn, Alarm };  // 20261031 ZJH 心跳状态：正常、沉默超 3 倍周期、超 10 倍周期
    // 20261031 ZJH 一条登记线程的状态快照，界面与崩溃遗言用
    struct WorkerStatus {
        QString strName;                   // 20261031 ZJH 登记名
        int     nPeriodMs = 0;             // 20261031 ZJH 期望心跳周期（毫秒）
        qint64  nLastBeatUs = 0;           // 20261031 ZJH 最后一次心跳的单调时钟微秒
        State   state = State::Ok;         // 20261031 ZJH 当前状态
    };
    // 20261031 ZJH 状态变化回调：线程名、新状态、已沉默的毫秒数
    using Callback = std::function<void(const QString& strName, State state, qint64 nSilentMs)>;

    QUARTZ_FOUNDATION_API static Watchdog& instance();  // 20261031 ZJH 进程内唯一的看门狗（故意泄漏、永不析构）
    QUARTZ_FOUNDATION_API void registerWorker(const QString& strName, int nPeriodMs);   // 20260902 ZJH 重复登记 = 覆盖周期并复位为 Ok
    QUARTZ_FOUNDATION_API void unregisterWorker(const QString& strName);               // 20261031 ZJH 注销，没登记过的忽略
    QUARTZ_FOUNDATION_API void beat(const QString& strName);                           // 20260902 ZJH 未登记的忽略
    // 20261106 ZJH 现场简化 P4（AlignSim 实测：标定走位在一轮流程里走十几步，工位线程 6 s 没心跳，看门狗误报）：
    // 工作线程起来时记下自己登记的名字（WorkerHost 做），本线程里的长等待（等平台到位）调 beatCurrentThread 喂到它；没记名字的线程什么都不做
    QUARTZ_FOUNDATION_API static void setCurrentThreadWorker(const QString& strName);
    QUARTZ_FOUNDATION_API static QString currentThreadWorker();
    QUARTZ_FOUNDATION_API void beatCurrentThread();
    QUARTZ_FOUNDATION_API bool start(int nCheckIntervalMs = 500);                      // 20260902 ZJH 已运行返回 false
    QUARTZ_FOUNDATION_API void stop();  // 20261031 ZJH 停巡检线程，没在跑时什么都不做
    QUARTZ_FOUNDATION_API bool isRunning() const;  // 20261031 ZJH 巡检线程在不在跑
    QUARTZ_FOUNDATION_API State stateOf(const QString& strName) const;                 // 20260902 ZJH 未登记返回 Ok
    QUARTZ_FOUNDATION_API QVector<WorkerStatus> snapshot() const;                      // 20261031 ZJH 全部登记线程的状态快照（持锁拷一份）
    QUARTZ_FOUNDATION_API bool trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const;   // 20260902 ZJH 崩溃现场用：限时拿锁，拿不到返回 false
    QUARTZ_FOUNDATION_API void setCallback(Callback cb);                               // 20260902 ZJH 状态变化时调用（巡检线程或 beat 的调用线程），回调里不能调 stop()：那会让轮询线程 join 自己
    QUARTZ_FOUNDATION_API void checkNow();                                             // 20260902 ZJH 立即巡检一次（测试与崩溃守卫用）
    QUARTZ_FOUNDATION_API void resetForTests();                                        // 20260902 ZJH stop + 清空登记与回调
    QUARTZ_FOUNDATION_API static const char* stateName(State s);                       // 20260902 ZJH "Ok" "Warn" "Alarm"

private:
    Watchdog() = default;  // 20261031 ZJH 只能经 instance 拿到
    ~Watchdog();           // 20261031 ZJH 析构先停巡检（单例故意泄漏，实际不会走到）
    Watchdog(const Watchdog&) = delete;  // 20261031 ZJH 禁止拷贝
    Watchdog& operator=(const Watchdog&) = delete;  // 20261031 ZJH 禁止拷贝赋值
    void monitorLoop(int nIntervalMs);              // 20261031 ZJH 巡检线程的循环体，nIntervalMs 是巡检间隔
    struct Info { int nPeriodMs; qint64 nLastBeatUs; State state; };  // 20261031 ZJH 登记表里每条线程的周期、最后心跳、状态
    std::map<QString, Info> m_mapWorkers;  // 20261031 ZJH 登记名 → 状态
    mutable QMutex          m_mutex;       // 20261031 ZJH 护住登记表与回调
    mutable QMutex          m_lifeMutex;   // 20260902 ZJH 只管 start/stop 的先后，与 m_mutex 分开：stop 要持锁 join 轮询线程，而轮询线程循环里要拿 m_mutex，共用一把会死锁
    Callback                m_callback;    // 20261031 ZJH 状态变化回调，m_mutex 护
    std::thread             m_thread;      // 20261031 ZJH 巡检线程
    std::atomic<bool>       m_bRunning{false};  // 20261031 ZJH 巡检线程在跑
    std::atomic<bool>       m_bStopRequested{false};  // 20261031 ZJH 已要求巡检线程退出
};

}
