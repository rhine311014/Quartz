#include "AcquisitionWorker.h"
#include "PluginCamera.h"
#include <QTimer>
#include <QtGlobal>
#include <utility>

namespace quartz::vision {

namespace {
// 20261013 ZJH Q10a-T5b 兜底定时器的周期：取帧靠门铃，定时器只管喂狗（200 ms 节流，心跳 2000 ms）与万一漏敲门时的最迟取帧
constexpr int kFallbackMs = 50;
// 20261014 ZJH Q10a 评审 A-I6 ③ 用例钩子（见 setDrainedHookForTest）
std::function<void()>& drainedHook() {
    static std::function<void()> s_fn;
    return s_fn;
}
}   // namespace

void AcquisitionWorker::setDrainedHookForTest(std::function<void()> fn) { drainedHook() = std::move(fn); }   // 20261014 ZJH 只在没有采集线程时调

AcquisitionWorker::AcquisitionWorker(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler)
    : WorkerBase(strName)
    , m_pOwner(pOwner)
    , m_handler(std::move(handler))
{
    Q_ASSERT(pOwner);   // 20260904 ZJH Task 5 评审 M4：构造期就炸，见头文件构造函数注释
}

void AcquisitionWorker::onStarted() {
    // 20260904 ZJH QTimer 必须在这里 new，它才归工作线程（SimCamera::SimWorker 同款约定，见该类注释）
    m_pTimer = new QTimer(this);
    // 20261013 ZJH Q10a-T5b 取帧改由门铃驱动（ring），定时器只兜底：粗定时器不占多媒体定时器名额（一个进程 16 个；原来的 1 ms 精确定时器
    // 每台相机占一个，16 台就用完，之后新开的退回 10–15.6 ms 一跳）
    m_pTimer->setTimerType(Qt::CoarseTimer);
    connect(m_pTimer, &QTimer::timeout, this, [this] { drain(); });
    m_pTimer->start(kFallbackMs);
}

void AcquisitionWorker::ring() {
    // 20261013 ZJH 已经有一次排空在排队：它开头先清标志再取，这一帧一定被它（或清标志之后再敲的那一次）取走——不再排
    if (m_bDrainPosted.exchange(true, std::memory_order_acq_rel)) return;
    // 20261013 ZJH 投给本对象所在的采集线程（排队连接：不阻塞插件回调线程，回调要微秒级返回）
    QMetaObject::invokeMethod(this, [this] { drain(); }, Qt::QueuedConnection);
}

void AcquisitionWorker::drain() {
    // 20261013 ZJH Q10a-T5b 先清门铃标志再取：清之后才推进来的帧会再敲一次门，不会漏。用交换（读改写）：与敲门那一下的交换同在一条修改序上，
    // 读到它写的「真」就与之同步——敲门之前推进 SPSC 的帧下面一定弹得出来
    m_bDrainPosted.exchange(false, std::memory_order_acq_rel);
    beatIfDue();
    RawFrame raw;
    // 20260904 ZJH 一次性排空而不是每个定时器周期只处理一帧：1ms 定时器周期是“多久检查一次有没有新帧”的
    // 轮询间隔，不是帧率上限——如果只处理一帧就等下一轮 timeout，相当于把帧率钳死在 1000 fps，
    // 攒了几帧就应该一次性都交出去。
    // 20261013 ZJH Q10a-T5b：现在每次排空由门铃（或 50 ms 兜底定时器）触发，「一次排空」的道理不变
    // 20260904 ZJH stopRequested() 守卫是 Task 5 评审 C1 的修复（WorkerHost.h 里 WorkerBase 类注释的既有契约：循环体里要
    // 定期查 stopRequested() 及时退出）：处理器吞吐低于相机帧率时 SPSC 可能连续非空，不加这条，这个 while
    // 会一直不返回 exec()，WorkerHost::stop() 排队的 onStopping/quit 永远派发不到，3 秒后被 TerminateThread
    // 强杀——杀在 popRaw() 中间是槽已清、m_nRead 已推进但块没归还，永久漏出；杀在 m_handler(raw) 里可能正
    // 持着 HALCON 全局锁。stopRequested() 一旦为真立即跳出，这一轮没排完的帧留给 PluginCamera::stopGrab()
    // 里 join 采集线程之后的排空步骤处理——那一步排在 join 之后，顺序本来就对，不会跟这里抢 SPSC
    while (!stopRequested() && m_pOwner->popRaw(&raw)) {
        if (m_handler) {
            // 20260904 ZJH 块所有权交给处理器：从这一刻起这个块归处理器处置（转交 HImage 保活或用完释放），
            // 本线程不再碰这块内存。处理器内部若抛异常，WorkerHost 工作线程顶层已有 try/CrashGuard 兜底
            // （见 WorkerHost.h::HostThread 注释），这里不必再包一层——但块的归还责任从抛出那一刻起就在
            // 处理器那一侧了，本类管不到
            m_handler(raw);
        } else {
            // 20260904 ZJH handler 为空：没有下游能接这一帧，直接归还池，不能只 pop 不还——否则这个块
            // 永远漏在外面，是池泄漏而不是丢帧统计能覆盖的路径。当前 PluginCamera::startGrab 只在
            // handler 非空时才会构造本类，这个分支是防御性兜底（万一以后有调用方直接构造本类并传空 handler）。
            // pool() 不再判空（Task 5 评审 M4）：本类只可能在 PluginCamera::open() 成功之后才被构造
            // （startGrab 顶部先查 m_bOpen），而 pool() 一旦创建就终身非空（ICamera::pool() 注释），
            // 与上面 m_pOwner 不判空同一个道理——统一按「这里不会是空」处理，不该判的地方判了反而掩盖真正的 bug
            if (raw.pBlock) m_pOwner->pool()->release(raw.pBlock);
        }
        beatIfDue();   // 20260904 ZJH 每处理一帧都调一次：排空长队列时不能只靠循环外层入口那一次 beat
    }
    if (drainedHook()) drainedHook()();   // 20261014 ZJH Q10a 评审 A-I6 ③ 用例在「刚取空」这一刻推帧（生产代码不设）
}

void AcquisitionWorker::onStopping() {
    if (m_pTimer) m_pTimer->stop();   // 20260904 ZJH 停表：返回后不会再有新的 timeout 事件排进这条线程的队列
}

void AcquisitionWorker::beatIfDue() {
    // 20260904 ZJH 首次调用必打（isValid() 为假，短路不读 elapsed()，避免读未启动计时器的未定义行为）；
    // 此后每 200ms 才真正碰一次 Watchdog 的全局锁。心跳参数是 2000ms（PluginCamera.cpp::kAcqHeartbeatMs），
    // 200ms 节流后仍有 10 倍余量，不会因为省了这些调用而被巡检线程误报
    if (!m_beatTimer.isValid() || m_beatTimer.elapsed() >= 200) {
        beat();
        m_beatTimer.restart();
    }
}

}
