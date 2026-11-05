#pragma once
#include "FoundationExport.h"   // 20260902 ZJH WorkerBase/WorkerHost 的实现随 quartz_abi.dll 迁走，需要导出宏跨边界可见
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
// 20260902 ZJH WorkerBase 带 Q_OBJECT，moc 生成的 staticMetaObject 必须随类导出，所以这里用类级导出
// （其它三个类都只标方法，不标类）。类级导出会让 std::atomic<bool> 这个成员报 C4251「没有 dll 接口」，
// 但它只在本类内部访问，导出类不会跨边界拷贝它，压掉这一条即可
#pragma warning(push)
#pragma warning(disable: 4251)
// 20261031 ZJH 工作线程里跑的对象的基类：工作名、停止标志、看门狗心跳
class QUARTZ_FOUNDATION_API WorkerBase : public QObject {
    Q_OBJECT
public:
    explicit WorkerBase(const QString& strName);  // 20261031 ZJH strName 是工作名，宿主拿它做线程名与看门狗登记名
    QString name() const { return m_strName; }    // 20261031 ZJH 工作名
    bool stopRequested() const { return m_bStopRequested.load(std::memory_order_relaxed); }  // 20261031 ZJH 宿主已要求停止，长任务据此及早退出
public slots:
    virtual void onStarted() {}                   // 20261031 ZJH 槽：线程起来后在工作线程里调，建有线程亲和的资源
    virtual void onStopping() {}                  // 20261031 ZJH 槽：停止时在工作线程里调，关定时器、关设备
protected:
    void beat();          // 20260902 ZJH 喂看门狗；宿主没登记心跳时无害
private:
    friend class WorkerHost;  // 20261031 ZJH 让宿主能调下面的 requestStop
    void requestStop() { m_bStopRequested.store(true, std::memory_order_relaxed); }  // 20261031 ZJH 宿主停机时置停止标志
    const QString     m_strName;  // 20261031 ZJH 工作名，构造时定死
    std::atomic<bool> m_bStopRequested{false};  // 20261031 ZJH 停止标志：只由宿主停机时置位，任意线程可读
};
#pragma warning(pop)

enum class StopResult { NotRunning, Clean, Terminated };  // 20261031 ZJH stop 的结果：本来就没在跑、正常退出、超时被强杀

// 20260902 ZJH Worker 加 QThread 的固定套路（设计文档 §4.4）：
// start = moveToThread、started→onStarted、登记看门狗；
// stop  = 置停止标志、队列投递 onStopping、quit、wait(超时)、超时 terminate 并记 Fatal。
// worker 由 finished→deleteLater 在工作线程末尾释放，宿主只通过 QPointer 观察它；被强制终止时不释放（故意弃置，见 stop）。
// 一个宿主只能 start 一次；不可拷贝不可移动（stop 后 start 返回 false，由 m_bUsedUp 保证）
class WorkerHost {
public:
    // 20261031 ZJH 接管 worker 的所有权，nHeartbeatPeriodMs 大于 0 时登记看门狗心跳周期
    QUARTZ_FOUNDATION_API explicit WorkerHost(std::unique_ptr<WorkerBase> pWorker, int nHeartbeatPeriodMs = 0);
    QUARTZ_FOUNDATION_API ~WorkerHost();                                     // 20260902 ZJH 还在跑就 stop()；从未 start 就自己删 worker
    WorkerHost(const WorkerHost&) = delete;  // 20261031 ZJH 禁止拷贝
    WorkerHost& operator=(const WorkerHost&) = delete;                       // 20261031 ZJH 禁止拷贝赋值
    QUARTZ_FOUNDATION_API bool start();      // 20261031 ZJH 起工作线程，只能起一次，失败返回假
    QUARTZ_FOUNDATION_API StopResult stop(int nTimeoutMs = 3000);            // 20261031 ZJH 停工作线程，超时就强杀
    QUARTZ_FOUNDATION_API bool isRunning() const;  // 20261031 ZJH 工作线程在不在跑
    // 20260902 ZJH invoke() 与 worker() 可以在任意线程调，指针由 m_ptrMutex 保护（终审 I5）：
    // stop() 一开始就在锁里把 worker 指针取走清空，所以 stop 开始之后 invoke() 一律返回 false、worker() 一律返回 nullptr。
    // 这是有意的：那之后 worker 正在收尾或已被工作线程 deleteLater，再向它投递就是往已释放对象上 postEvent
    QUARTZ_FOUNDATION_API WorkerBase* worker() const;
    QThread* thread() { return &m_thread; }   // 20260902 ZJH inline 成员不需要导出宏：调用方内联展开即可跨边界工作
    QUARTZ_FOUNDATION_API bool invoke(std::function<void()> fn);            // 20260902 ZJH 队列投递到工作线程执行；未运行或 stop 已开始返回 false
    // 20260929 ZJH 仅供用例：stop() 把退出请求投递出去之后调一次，参数是正在停的宿主。
    // 用来模拟「投递方在 Qt postEvent 尾部被抢占」——那一刻它还要碰工作线程的事件分发器，工作线程不能抢先收尾。
    // 缺省为空（零开销）。进程级、不护并发：只许在测试主线程里、且没有别的宿主正在停的时候设和清。
    // 钩子被调时 stop() 正持着 m_ptrMutex（投递闸），钩子里不许调本宿主的 worker() / invoke()——同线程重入会自锁
    using StopPostedHook = void (*)(WorkerHost* pHost);
    QUARTZ_FOUNDATION_API static void setStopPostedHookForTest(StopPostedHook pfnHook);  // 20261031 ZJH 设或清 stop 的投递钩子，空指针即清
private:
    // 20260902 ZJH 工作线程的顶层兜底（设计文档 §2 原则 7，终审 C1/I3）：run() 开头装每线程的 terminate 处理器，
    // 再把事件循环整个包进 try——onStopping、invoke 的仿函数、定时器回调都在 exec() 里跑，它们抛出来的异常
    // 原本会直接穿到 Qt 那个 noexcept 的线程入口，处理器没装就是 0xC0000409，既无 dump 也无遗言
    class HostThread : public QThread {
    public:
        explicit HostThread(WorkerHost* pHost) : m_pHost(pHost) {}  // 20261031 ZJH pHost 是所属宿主，日志里取它的名字
    protected:
        void run() override;   // 20261031 ZJH 装 terminate 处理器后跑事件循环，逃逸异常先记 Fatal 再抛
    private:
        WorkerHost* m_pHost;   // 20260902 ZJH 只用来取宿主名字写日志，宿主活得比线程久
    };
    HostThread           m_thread{this};                  // 20261031 ZJH 工作线程
    QPointer<WorkerBase> m_pWorker;                       // 20261031 ZJH worker 的观察指针，对象被删后自动变空
    WorkerBase*          m_pOwnedBeforeStart = nullptr;   // 20260902 ZJH start 之前归我们；start 之后交给线程末尾的 deleteLater
    const QString        m_strName;                       // 20261031 ZJH 工作名，线程名与看门狗登记名
    const int            m_nHeartbeatPeriodMs;            // 20261031 ZJH 看门狗心跳周期，0 = 不登记
    std::atomic<bool>    m_bStarted{false};               // 20261031 ZJH 已 start、还没 stop
    std::atomic<bool> m_bUsedUp{false};   // 20260902 ZJH stop 过一次就置 true：宿主一次性，见 Finding 3 的原因
    mutable QMutex    m_lifeMutex;        // 20260902 ZJH 只管 start/stop 的先后，不进 isRunning/worker/thread/invoke：工作线程经 invoke 可能回调宿主，stop 持锁 wait 时若那些函数也要这把锁就死锁
    // 20260902 ZJH 只护 m_pWorker，绝不跨 wait() 持有（终审 I5）：QPointer 不是线程安全的，
    // invoke/worker 在锁外读它、stop 在另一线程清它，就是数据竞争；而且 isRunning 为真之后 worker 也可能已经被
    // 工作线程 deleteLater 掉，向它 postEvent 等于写已释放内存。锁里只做「查指针 + 投递」——投递是非阻塞的，
    // 不会在锁内等工作线程，所以这把锁与 m_lifeMutex 之间不会形成环
    // 20260929 ZJH 兼作 stop() 的投递闸：stop 持着它投递退出请求，工作线程执行 quit 前要先过这把锁——
    // Qt 的 postEvent 入队解锁之后才碰目标线程的事件分发器，工作线程不能在投递方走完之前收尾把分发器删掉
    mutable QMutex    m_ptrMutex;
};

}
