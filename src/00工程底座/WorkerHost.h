#pragma once
#include <QMutex>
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
    void beat();          // 20260902 ZJH 喂看门狗；宿主没登记心跳时无害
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
// 一个宿主只能 start 一次；不可拷贝不可移动（stop 后 start 返回 false，由 m_bUsedUp 保证）
class WorkerHost {
public:
    explicit WorkerHost(std::unique_ptr<WorkerBase> pWorker, int nHeartbeatPeriodMs = 0);
    ~WorkerHost();                                     // 20260902 ZJH 还在跑就 stop()；从未 start 就自己删 worker
    WorkerHost(const WorkerHost&) = delete;
    WorkerHost& operator=(const WorkerHost&) = delete;
    bool start();
    StopResult stop(int nTimeoutMs = 3000);
    bool isRunning() const;
    WorkerBase* worker() const { return m_pWorker.data(); }
    QThread* thread() { return &m_thread; }
    bool invoke(std::function<void()> fn);            // 20260902 ZJH 队列投递到工作线程执行；未运行返回 false
private:
    QThread              m_thread;
    QPointer<WorkerBase> m_pWorker;
    WorkerBase*          m_pOwnedBeforeStart = nullptr;   // 20260902 ZJH start 之前归我们；start 之后交给线程末尾的 deleteLater
    const QString        m_strName;
    const int            m_nHeartbeatPeriodMs;
    std::atomic<bool>    m_bStarted{false};
    std::atomic<bool> m_bUsedUp{false};   // 20260902 ZJH stop 过一次就置 true：宿主一次性，见 Finding 3 的原因
    mutable QMutex    m_lifeMutex;        // 20260902 ZJH 只管 start/stop 的先后，不进 isRunning/worker/thread/invoke：工作线程经 invoke 可能回调宿主，stop 持锁 wait 时若那些函数也要这把锁就死锁
};

}
