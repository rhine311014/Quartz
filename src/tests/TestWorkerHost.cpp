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

}

using quartz::tests::ProbeState;
using quartz::tests::ProbeWorker;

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
