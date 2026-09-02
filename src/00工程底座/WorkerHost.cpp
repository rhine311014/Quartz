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
    delete m_pOwnedBeforeStart;          // 20260902 ZJH 从未 start：worker 还归我们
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
        // 事件循环的 interrupt 标志并唤醒它，循环醒来先查这个标志就直接退出，根本不会去派发排在
        // 后面、已经投递但还没处理的 onStopping 事件——onStopping 永远不会跑（TestWorkerHost.cpp
        // "stop 先在工作线程跑 onStopping" 用例实测复现：pStoppingThread 始终是 nullptr）。
        // 改成把 quit 也投进同一个 worker 对象的队列：两次投递都发生在本（调用）线程，Qt 对同一
        // receiver 的排队任务按投递顺序派发，onStopping 一定先跑完；quit 这次是工作线程在处理自己
        // 队列时调用自己身上的 quit，不再有别的线程跟它抢 interrupt 时机。线程卡死时这两个排队任务
        // 都不会被派发，交给下面的超时兜底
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
