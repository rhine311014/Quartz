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
    if (m_bStarted || !m_pWorker) return false;
    m_pWorker->moveToThread(&m_thread);
    // 20260902 ZJH started 在工作线程里发，直连即在工作线程执行 onStarted；finished 也在工作线程里发，
    // deleteLater 投到本线程队列，QThread 收尾时处理 DeferredDelete，worker 在自己的线程里死
    QObject::connect(&m_thread, &QThread::started, m_pWorker.data(), &WorkerBase::onStarted);
    QObject::connect(&m_thread, &QThread::finished, m_pWorker.data(), &QObject::deleteLater);
    m_pOwnedBeforeStart = nullptr;
    if (m_nHeartbeatPeriodMs > 0) Watchdog::instance().registerWorker(m_strName, m_nHeartbeatPeriodMs);
    m_bStarted = true;
    m_thread.start();
    return true;
}

StopResult WorkerHost::stop(int nTimeoutMs) {
    if (!m_bStarted || !m_thread.isRunning()) return StopResult::NotRunning;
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
        QZ_LOGF("WorkerHost", QStringLiteral("%1 在 %2 ms 内未退出，强制终止").arg(m_strName).arg(nTimeoutMs));
        m_thread.terminate();            // 20260902 ZJH 最后手段：线程里持有的锁与资源都不会释放，所以先记 Fatal
        m_thread.wait();
        result = StopResult::Terminated;
    }
    if (m_nHeartbeatPeriodMs > 0) Watchdog::instance().unregisterWorker(m_strName);
    m_bStarted = false;
    return result;
}

bool WorkerHost::isRunning() const { return m_bStarted && m_thread.isRunning(); }

bool WorkerHost::invoke(std::function<void()> fn) {
    if (!isRunning() || !m_pWorker || !fn) return false;
    QMetaObject::invokeMethod(m_pWorker.data(), std::move(fn), Qt::QueuedConnection);
    return true;
}

}
