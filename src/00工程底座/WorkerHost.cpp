#include "WorkerHost.h"
#include "CrashGuard.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QDeadlineTimer>
#include <QMetaObject>
#include <exception>

namespace quartz::foundation {

namespace {
// 20260929 ZJH 仅供用例的 stop 投递钩子（见 WorkerHost.h）。用原子量存：stop() 可能在任意线程上读它
std::atomic<WorkerHost::StopPostedHook> s_pfnStopPostedHook{nullptr};
}

// 20260929 ZJH 设或清测试钩子；传 nullptr 即清除
void WorkerHost::setStopPostedHookForTest(StopPostedHook pfnHook) { s_pfnStopPostedHook.store(pfnHook); }

WorkerBase::WorkerBase(const QString& strName) : m_strName(strName) { setObjectName(strName); }

void WorkerHost::HostThread::run() {
    // 20260902 ZJH MSVC 的 set_terminate 是每线程的：工作线程自己装一次，否则它上面逃逸的异常
    // （产线上最常见的崩法：工位线程里的 HALCON/std 异常）走的是 __fastfail，既无 dump 也无遗言（终审 C1）
    CrashGuard::installForCurrentThread();
    try {
        exec();   // 20260902 ZJH 事件循环：onStopping、invoke 的仿函数、定时器回调都在这里面跑
    } catch (...) {
        // 20260902 ZJH 先把异常文本记成 Fatal 并同步落盘，再原样 rethrow：rethrow 会走到 Qt 那个 noexcept
        // 的线程入口触发 std::terminate，由本线程刚装好的处理器写 dump 与遗言——那时遗言里的「最后 200 行」
        // 已经带上这条 Fatal，事后不必开调试器就知道是谁抛的。不 rethrow 就等于把异常吞了，线程静悄悄结束
        // 20260929 ZJH 规范审查 P0-6：原来分 std::exception / 其余两支，工位线程最常见的 HALCON 异常只记成「非标准异常」；
        // 改走 CrashGuard 的描述钩子（组合根注入的版本带错误码与算子名）
        const QString strWhat = CrashGuard::describeException(std::current_exception());   // 异常的一句话
        QZ_LOGF("WorkerHost", QStringLiteral("%1 工作线程逃逸异常：%2")
                                  .arg(m_pHost->m_strName, strWhat.isEmpty() ? QStringLiteral("非标准异常") : strWhat));
        Logger::instance().flush(200);
        throw;
    }
}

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
    // 20260902 ZJH 这条必须接在 onStarted 之前：Qt 是在调 run() 之前就发 started 的，所以 onStarted 里抛的异常
    // 根本不经过 HostThread::run() 的 try，处理器也还没装。同一信号的槽按接线顺序执行，先接这条就先装好处理器；
    // installForCurrentThread 幂等，run() 里再装一次没有代价（终审 C1）
    QObject::connect(&m_thread, &QThread::started, m_pWorker.data(), [] { CrashGuard::installForCurrentThread(); }, Qt::DirectConnection);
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
    if (!m_bStarted.load()) return StopResult::NotRunning;   // 20260902 ZJH 从未 start 或已经停过：没有任何要收拾的
    if (!m_thread.isRunning()) {
        // 20260902 ZJH 工作线程自己退出了（worker 自己调了 quit，或事件循环因异常退出）：这里也必须把收尾做完（终审 M1）。
        // 早先这条路直接返回 NotRunning，看门狗里就留下一个再也不会 beat 的幽灵 worker，稳定 Warn→Alarm 地报，
        // 把真正的报警全淹掉；m_bStarted 也一直卡在 true，之后再 stop 一样查不出问题
        { QMutexLocker ptr(&m_ptrMutex); m_pWorker.clear(); }
        if (m_nHeartbeatPeriodMs > 0) Watchdog::instance().unregisterWorker(m_strName);
        m_bStarted.store(false);
        m_bUsedUp.store(true);   // 20260902 ZJH 线程已经结束，worker 归它的 deleteLater 处理，这个宿主同样用过即弃
        return StopResult::NotRunning;
    }
    // 20260902 ZJH 一进来就把指针取走并清空（终审 I5）：此后 invoke/worker 一律看不到它，不会有人在我们
    // wait/terminate 的这段时间里往一个正在收尾的对象上投递。取到局部量用，锁绝不跨下面的 wait()——
    // 工作线程收尾时可能回调宿主，持锁 wait 就是死锁
    // 20260929 ZJH 取指针、清空、两次投递、用例钩子都在**同一段** m_ptrMutex 里做完（与 invoke() 同一纪律）。
    // 原因：退出请求一进队列，醒着的工作线程就可能执行它；而 Qt 的 postEvent 是在事件入队、解锁**之后**才去调目标线程
    // 事件分发器的 wakeUp()。工作线程若抢先 quit、走进 QThreadPrivate::finish() 把分发器删了，被抢占的投递方回来
    // wakeUp 就读到已释放的内存（09-29 全量偶发 SIGSEGV：TestLinkWorker ④、TestLinkAssembler ㉑，栈顶
    // QEventDispatcherWin32::wakeUp ← postEvent ← 本函数投递 quit 那一行）。所以退出那一拍要先过这把锁：投递方没走完
    // 投递，工作线程就退不了。锁里只有非阻塞的投递，仍然绝不跨下面的 wait() 持有，与 m_lifeMutex 之间也不成环
    WorkerBase* pWorker = nullptr;
    {
        QMutexLocker ptr(&m_ptrMutex);
        pWorker = m_pWorker.data();
        m_pWorker.clear();
        if (pWorker) {
            pWorker->requestStop();
            // 20260902 ZJH onStopping 必须在工作线程里跑（关 timer、关设备），走队列投递
            QMetaObject::invokeMethod(pWorker, &WorkerBase::onStopping, Qt::QueuedConnection);
            // 20260902 ZJH 这里不能紧接着在调用线程直接写 m_thread.quit()：实测 quit() 会立刻置工作线程
            // 事件循环的 interrupt 标志并唤醒它，循环醒来先查这个标志就直接退出，根本不会去派发排在
            // 后面、已经投递但还没处理的 onStopping 事件——onStopping 永远不会跑（TestWorkerHost.cpp
            // "stop 先在工作线程跑 onStopping" 用例实测复现：pStoppingThread 始终是 nullptr）。
            // 改成把 quit 也投进同一个 worker 对象的队列：两次投递都发生在本（调用）线程，Qt 对同一
            // receiver 的排队任务按投递顺序派发，onStopping 一定先跑完；quit 这次是工作线程在处理自己
            // 队列时调用自己身上的 quit，不再有别的线程跟它抢 interrupt 时机。线程卡死时这两个排队任务
            // 都不会被派发，交给下面的超时兜底
            QThread* pThread = &m_thread;        // 20260929 ZJH 宿主活得比工作线程久（下面 wait / terminate 之后才返回），裸指针可捕获
            QMutex* pPostGate = &m_ptrMutex;     // 20260929 ZJH 投递闸：就是此刻本线程持着的这把锁
            QMetaObject::invokeMethod(pWorker, [pThread, pPostGate] {
                // 20260929 ZJH 先等投递方把 postEvent 走完再退出；拿到即放，不持锁进 quit，线程被强杀也不会留下锁死的闸
                { QMutexLocker waitPoster(pPostGate); }
                pThread->quit();
            }, Qt::QueuedConnection);
            // 20260929 ZJH 用例钩子：模拟投递方刚把退出请求放进队列、还没走完 postEvent 就被抢占（此时仍持着闸）
            if (const StopPostedHook pfnHook = s_pfnStopPostedHook.load()) pfnHook(this);
        }
    }
    if (!pWorker) {
        m_thread.quit();   // 20260902 ZJH worker 理论上不会在此为空，防御性兜底：没有 onStopping 要等，直接退出线程
    }
    StopResult result = StopResult::Clean;
    if (!m_thread.wait(QDeadlineTimer(nTimeoutMs))) {
        QZ_LOGF("WorkerHost", QStringLiteral("%1 在 %2 ms 内未退出，强制终止，worker 对象弃置不释放").arg(m_strName).arg(nTimeoutMs));
        m_thread.terminate();            // 20260902 ZJH 最后手段：线程里持有的锁与资源都不会释放，所以先记 Fatal
        m_thread.wait();
        // 20260902 ZJH 被 TerminateThread 杀掉的线程不会再跑事件循环：finished→deleteLater 投进它的队列永远不执行。
        // 这里也不能代它 delete：析构可能去等它死前持有的锁、去停归属于死线程的定时器。所以 worker 对象故意弃置不释放，
        // 进程随后本就该重启（Fatal 已记）。指针在本函数开头就已经清空了，这里不必再清
        result = StopResult::Terminated;
    }
    // 20260902 ZJH 故意等线程真正结束后再注销：停机期间 worker 若真卡死，看门狗照样能报，不提前把它藏起来
    if (m_nHeartbeatPeriodMs > 0) Watchdog::instance().unregisterWorker(m_strName);
    m_bStarted.store(false);
    m_bUsedUp.store(true);   // 20260902 ZJH 一次性：线程结束后 worker 已释放或已弃置，这个宿主不能再 start
    return result;
}

bool WorkerHost::isRunning() const { return m_bStarted.load() && m_thread.isRunning(); }

WorkerBase* WorkerHost::worker() const {
    QMutexLocker ptr(&m_ptrMutex);   // 20260902 ZJH 与 stop() 清指针互斥：锁外读 QPointer 与另一线程清它是数据竞争
    return m_pWorker.data();
}

bool WorkerHost::invoke(std::function<void()> fn) {
    if (!fn) return false;
    // 20260902 ZJH 查指针和投递必须在同一把锁里做完（终审 I5）：锁外查完再投递的话，两步之间 stop() 可能已经跑完，
    // worker 已被工作线程 deleteLater，投递就落到已释放对象上。投递本身是非阻塞的（只把事件塞进对方队列），
    // 不会在锁内等工作线程，所以锁范围虽小却完整
    QMutexLocker ptr(&m_ptrMutex);
    if (!m_bStarted.load() || !m_pWorker) return false;   // 20260902 ZJH 未 start、已停、或 stop 已经开始
    QMetaObject::invokeMethod(m_pWorker.data(), std::move(fn), Qt::QueuedConnection);
    return true;
}

}
