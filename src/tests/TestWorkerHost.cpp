#include <doctest/doctest.h>
#include "WorkerHost.h"
#include "Watchdog.h"
#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <memory>

using namespace quartz::foundation;

namespace quartz::tests {

// 20260902 ZJH worker 在 stop 后就被 deleteLater 掉了，所有要在 stop 之后断言的量都放在测试自己拥有的状态块里
struct ProbeState {
    std::atomic<QThread*> pStartedThread{nullptr};
    std::atomic<QThread*> pStoppingThread{nullptr};
    std::atomic<QThread*> pInvokeThread{nullptr};
    std::atomic<int>      nTicks{0};
    std::atomic<bool>     bHang{false};        // 20260902 ZJH 为 true 时 onStarted 后投递一个长睡眠，模拟卡死
    std::atomic<bool>     bDestroyed{false};
    QString               strWorkerSeen;     // 20261106 ZJH 现场简化 P4：onStarted 时本线程登记的工作名（停机 join 之后再读）
};

// 20260902 ZJH 记录 onStarted/onStopping 在哪个线程跑；开一个 20 ms 定时器数拍并喂狗
class ProbeWorker : public WorkerBase {
    Q_OBJECT
public:
    ProbeWorker(const QString& strName, ProbeState* pState) : WorkerBase(strName), m_pState(pState) {}
    ~ProbeWorker() override { m_pState->bDestroyed = true; }
public slots:
    void onStarted() override {
        m_pState->pStartedThread = QThread::currentThread();
        m_pState->strWorkerSeen = quartz::foundation::Watchdog::currentThreadWorker();   // 20261106 ZJH 现场简化 P4
        m_pTimer = new QTimer(this);   // 20260902 ZJH 定时器必须在工作线程里建，才归工作线程的事件循环
        m_pTimer->setInterval(20);
        connect(m_pTimer, &QTimer::timeout, this, [this] { ++m_pState->nTicks; beat(); });
        m_pTimer->start();
        if (m_pState->bHang) QMetaObject::invokeMethod(this, [] { QThread::msleep(5000); }, Qt::QueuedConnection);
    }
    void onStopping() override {
        m_pState->pStoppingThread = QThread::currentThread();
        if (m_pTimer) m_pTimer->stop();
    }
private:
    ProbeState* m_pState;
    QTimer*     m_pTimer = nullptr;
};

// 20260929 ZJH stop 投递窗口用例的共享状态。钩子是进程级函数指针、不能带捕获，所以状态放文件级原子量
std::atomic<WorkerHost*> g_pWindowHost{nullptr};        // 只对这个宿主生效，别的宿主停机时钩子直接放行
std::atomic<bool>        g_bWindowHookRan{false};       // 钩子确实被调到了（没调到的话下面的判据什么都证明不了）
std::atomic<bool>        g_bFinishedInWindow{false};    // 投递窗口里工作线程是否已经开始收尾

// 20260929 ZJH 模拟投递方在 Qt postEvent 尾部被抢占：退出请求已经进了队列，投递方却还没碰完工作线程的事件分发器。
// 这段时间里工作线程若能执行 quit 走进 finish()，就会把投递方马上要碰的分发器删掉——09-29 全量崩溃的形状
void stopWindowHook(WorkerHost* pHost) {
    if (pHost != g_pWindowHost.load()) return;   // 20260929 ZJH 不是本用例的宿主：不插手
    g_bWindowHookRan = true;                     // 20260929 ZJH 记下钩子确实跑过
    // 20260929 ZJH 最多「被抢占」200 ms，每 5 ms 看一眼；一旦看见工作线程开始收尾就提前结束
    for (int i = 0; i < 40 && !pHost->thread()->isFinished(); ++i) QThread::msleep(5);
    g_bFinishedInWindow = pHost->thread()->isFinished();   // 20260929 ZJH isFinished = 已进入 finish()，分发器随时会被删
}

}

using quartz::tests::ProbeState;
using quartz::tests::ProbeWorker;
using quartz::tests::g_pWindowHost;
using quartz::tests::g_bWindowHookRan;
using quartz::tests::g_bFinishedInWindow;
using quartz::tests::stopWindowHook;

TEST_CASE("WorkerHost: onStarted 在工作线程执行，定时器在工作线程里走") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe1", &st));
    CHECK_FALSE(host.isRunning());
    REQUIRE(host.start());
    CHECK(host.isRunning());
    CHECK_FALSE(host.start());      // 20260902 ZJH 只能 start 一次
    QThread::msleep(150);
    CHECK(st.pStartedThread.load() == host.thread());
    CHECK(st.pStartedThread.load() != QThread::currentThread());
    CHECK(st.nTicks.load() >= 3);
    CHECK(host.stop() == StopResult::Clean);
}

// 20261106 ZJH 现场简化 P4：工作线程起来时记下自己的工作名（长等待里按它喂看门狗）
TEST_CASE("FieldSimplify P4 worker host: the worker thread knows its own worker name from the start") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe-fs", &st));
    REQUIRE(host.start());
    QThread::msleep(100);
    CHECK(host.stop() == StopResult::Clean);
    CHECK(st.strWorkerSeen == QStringLiteral("probe-fs"));
}

TEST_CASE("WorkerHost: stop 先在工作线程跑 onStopping，再结束线程并在线程末尾释放 worker") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe2", &st));
    REQUIRE(host.start());
    QThread::msleep(50);
    QThread* pThread = host.thread();
    CHECK(host.stop() == StopResult::Clean);
    CHECK(st.pStoppingThread.load() == pThread);
    CHECK(st.bDestroyed.load());
    CHECK(host.worker() == nullptr);
    CHECK_FALSE(host.isRunning());
    CHECK(host.stop() == StopResult::NotRunning);
    CHECK_FALSE(host.start());   // 20260902 ZJH 一次性宿主：stop 后不能再 start
}

TEST_CASE("WorkerHost: stop 投递退出请求的窗口里，工作线程不得抢先收尾") {
    // 20260929 ZJH 09-29 全量偶发 SIGSEGV（TestLinkWorker ④、TestLinkAssembler ㉑）的根因：Qt 的 postEvent 先把事件放进队列、
    // 解锁，**之后**才调目标线程事件分发器的 wakeUp()。stop() 投递的恰好是让线程退出的请求，醒着的工作线程能在这个窗口里
    // 执行 quit、走进 QThreadPrivate::finish() 把分发器删掉，投递方被抢占后回来 wakeUp 就读到已释放的内存。
    // 钩子把「被抢占」拉长到 200 ms，判据是这段时间里工作线程还没开始收尾
    ProbeState st;                                                      // 20260929 ZJH 用例自己拥有的观测块
    WorkerHost host(std::make_unique<ProbeWorker>("probe7", &st));
    REQUIRE(host.start());
    QThread::msleep(50);                        // 20260929 ZJH 让 20 ms 定时器转起来：工作线程常醒着，最容易抢进窗口
    QThread* pThread = host.thread();           // 20260929 ZJH 记下工作线程，停机后比对 onStopping 在哪条线程跑
    g_pWindowHost = &host;                      // 20260929 ZJH 钩子只认这个宿主
    g_bWindowHookRan = false;
    g_bFinishedInWindow = false;
    WorkerHost::setStopPostedHookForTest(&stopWindowHook);
    const StopResult r = host.stop();           // 20260929 ZJH 钩子在 stop() 里投递完退出请求后被调
    WorkerHost::setStopPostedHookForTest(nullptr);   // 20260929 ZJH 先清钩子再断言：REQUIRE 抛出去也不会留给后面的用例
    g_pWindowHost = nullptr;
    CHECK(r == StopResult::Clean);              // 20260929 ZJH 闸门只是让工作线程晚几百毫秒退，不该变成超时强杀
    REQUIRE(g_bWindowHookRan.load());
    CHECK_FALSE(g_bFinishedInWindow.load());    // 20260929 ZJH 核心判据：投递窗口里工作线程还没进 finish()
    CHECK(st.pStoppingThread.load() == pThread);   // 20260929 ZJH onStopping 照旧先在工作线程跑
    CHECK(st.bDestroyed.load());                // 20260929 ZJH worker 照旧在线程末尾释放
}

TEST_CASE("WorkerHost: invoke 把函数投递到工作线程执行") {
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe3", &st));
    CHECK_FALSE(host.invoke([] {}));   // 20260902 ZJH 未运行返回 false
    REQUIRE(host.start());
    REQUIRE(host.invoke([&st] { st.pInvokeThread = QThread::currentThread(); }));
    QThread::msleep(100);
    CHECK(st.pInvokeThread.load() == host.thread());
    host.stop();
}

TEST_CASE("WorkerHost: 登记心跳周期后看门狗能看见它，停机后注销") {
    Watchdog::instance().resetForTests();
    ProbeState st;
    WorkerHost host(std::make_unique<ProbeWorker>("probe4", &st), 20);
    REQUIRE(host.start());
    QThread::msleep(150);
    Watchdog::instance().checkNow();
    CHECK(Watchdog::instance().snapshot().size() == 1);
    CHECK(Watchdog::instance().stateOf("probe4") == Watchdog::State::Ok);
    CHECK(host.stop() == StopResult::Clean);
    CHECK(Watchdog::instance().snapshot().size() == 0);
    Watchdog::instance().resetForTests();
}

TEST_CASE("WorkerHost: 不响应的 worker 超时被强制终止") {
    ProbeState st;
    st.bHang = true;
    WorkerHost host(std::make_unique<ProbeWorker>("probe5", &st));
    REQUIRE(host.start());
    QThread::msleep(80);                        // 20260902 ZJH 让长睡眠已经开始
    CHECK(host.stop(200) == StopResult::Terminated);
    CHECK_FALSE(host.isRunning());
    CHECK(host.worker() == nullptr);   // 20260902 ZJH 被终止的 worker 已弃置，指针清空
    CHECK_FALSE(host.start());         // 20260902 ZJH 一次性宿主
    // 20260902 ZJH 故意不断言 bDestroyed：被 terminate 的线程不会跑析构，worker 是有意泄漏的
}

TEST_CASE("WorkerHost: 从未 start 的宿主析构时自己删 worker") {
    ProbeState st;
    {
        WorkerHost host(std::make_unique<ProbeWorker>("probe6", &st));
        CHECK(host.worker() != nullptr);
    }
    CHECK(st.bDestroyed.load());
}

#include "TestWorkerHost.moc"
