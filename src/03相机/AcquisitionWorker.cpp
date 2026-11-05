#include "AcquisitionWorker.h"
#include "Logger.h"           // 20261014 ZJH Q12a 评审 A-m6：等门铃失败记一次错
#include "PluginCamera.h"
#include <QThread>            // 20261014 ZJH Q12a 评审 A-m6：等门铃失败时睡一片
#include <QtGlobal>
#include <utility>
#ifndef NOMINMAX              // 20261031 ZJH 别处没定义过才定义，免得重定义告警
#define NOMINMAX              // 20261014 ZJH Q12a-T3 C4：别让 windows.h 的 min / max 宏撞 std::min / std::max
#endif
#ifndef WIN32_LEAN_AND_MEAN   // 20261031 ZJH 同上：没定义过才定义
#define WIN32_LEAN_AND_MEAN   // 20261014 ZJH Q12a：windows.h 只带常用部分（少编译、少宏冲突）
#endif
#include <windows.h>          // 20261014 ZJH Q12a-T3 C4：门铃事件（CreateEventW / SetEvent / WaitForSingleObject）

namespace quartz::vision {

namespace {
// 20261013 ZJH Q10a-T5b 兜底定时器的周期：取帧靠门铃，定时器只管喂狗（200 ms 节流，心跳 2000 ms）与万一漏敲门时的最迟取帧。
// 20261014 ZJH Q12a-T3 C4：定时器去掉了，它现在是排空循环每一片的最长等待（同样管喂狗与兜底取帧）
constexpr int kFallbackMs = 50;
// 20261014 ZJH Q10a 评审 A-I6 ③ 用例钩子（见 setDrainedHookForTest）
std::function<void()>& drainedHook() {
    static std::function<void()> s_fn;      // 20261031 ZJH 进程唯一的用例钩子，生产代码里恒为空
    return s_fn;  // 20261031 ZJH 交出引用：设钩子与调钩子都经它
}
std::atomic<bool> s_bFailDoorbell{false};   // 20261014 ZJH Q12a 评审 B-I3 用例口子：之后构造的对象不建门铃事件
std::atomic<bool> s_bDropNextRing{false};   // 20261014 ZJH Q12a 评审 B 变异 3 用例口子：下一次敲门什么都不做
}   // namespace

void AcquisitionWorker::setDrainedHookForTest(std::function<void()> fn) { drainedHook() = std::move(fn); }   // 20261014 ZJH 只在没有采集线程时调

void AcquisitionWorker::setFailDoorbellForTest(bool bFail) { s_bFailDoorbell.store(bFail); }   // 20261014 ZJH Q12a 评审 B-I3

void AcquisitionWorker::setDropNextRingForTest(bool bDrop) { s_bDropNextRing.store(bDrop); }   // 20261014 ZJH Q12a 评审 B 变异 3

// 20261031 ZJH 构造：记下所属相机与帧处理器，并建门铃事件
AcquisitionWorker::AcquisitionWorker(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler)
    : WorkerBase(strName)
    , m_pOwner(pOwner)
    , m_handler(std::move(handler))
{
    Q_ASSERT(pOwner);   // 20260904 ZJH Task 5 评审 M4：构造期就炸，见头文件构造函数注释
    // 20261014 ZJH Q12a-T3 C4：门铃事件——自动复位（敲门 = 置位，排空循环等到就自动复位；重复置位只算一次，与合并标志一起不丢不重）。
    // 建不出来（句柄耗尽之类）留空：doorbellOk() 为假，PluginCamera::startGrab 报错、不起线程
    if (!s_bFailDoorbell.load()) m_hDoorbell = CreateEventW(nullptr, FALSE, FALSE, nullptr);   // 20261014 ZJH Q12a 评审 B-I3：用例口子打开时不建（造建不出来）
}

// 20261031 ZJH 析构：关掉门铃事件句柄
AcquisitionWorker::~AcquisitionWorker() {
    if (m_hDoorbell) CloseHandle(static_cast<HANDLE>(m_hDoorbell));   // 20261014 ZJH Q12a-T3 C4：线程已收尾、不会再有人敲门（PluginCamera 先摘门铃再停宿主）
}

// 20261031 ZJH 采集线程起来后由宿主调：把排空循环排进本线程的事件循环
void AcquisitionWorker::onStarted() {
    // 20261014 ZJH Q12a-T3 C4：排空循环排进本线程的事件循环（在 exec() 里跑：HostThread::run 的 try 兜得住它抛的异常；
    // 直接在 onStarted 里循环的话不在那层 try 里，见 WorkerHost.cpp 对 started 信号的注释）。不建定时器：循环每一片最多等 50 ms，管喂狗与兜底取帧
    QMetaObject::invokeMethod(this, [this] { runLoop(); }, Qt::QueuedConnection);
}

// 20261031 ZJH 敲门：插件回调线程推完帧后调，叫醒采集线程来排空
void AcquisitionWorker::ring() {
    // 20261014 ZJH Q12a 评审 B 变异 3 用例口子：丢掉这一次敲门（先 relaxed 读一眼，生产里不做读改写）；用掉就复位
    if (s_bDropNextRing.load(std::memory_order_relaxed) && s_bDropNextRing.exchange(false)) return;
    // 20261013 ZJH 已经有一次排空在排队：它开头先清标志再取，这一帧一定被它（或清标志之后再敲的那一次）取走——不再排
    if (m_bDrainPosted.exchange(true, std::memory_order_acq_rel)) return;
    // 20261014 ZJH Q12a-T3 C4：置位门铃事件就返回（不阻塞插件回调线程；不走窗口消息——原来 invokeMethod 投 Qt 排队事件，16 台同时敲时均值 0.8–2 ms）
    SetEvent(static_cast<HANDLE>(m_hDoorbell));
}

// 20261031 ZJH 让排空循环尽快退出（停取流前调）：置退出标志并敲醒它，正在排空的那一轮照常排完
void AcquisitionWorker::quitLoop() {
    m_bLoopQuit.store(true, std::memory_order_release);   // 20261014 ZJH Q12a-T3 C4：循环下一次醒来就退出
    SetEvent(static_cast<HANDLE>(m_hDoorbell));           // 20261014 ZJH 叫醒它（不等那一片）
}

// 20261031 ZJH 排空循环：等门铃或一片到时，然后排空
void AcquisitionWorker::runLoop() {
    // 20261014 ZJH Q12a-T3 C4：等门铃（最多一片 50 ms）→ 排空；停止请求（宿主置）或 quitLoop（PluginCamera 停取流前置）就退出、回到事件循环
    // 处理宿主排队的 onStopping / quit。醒来先看停止再排空：停取流时剩在 SPSC 里的帧由 PluginCamera::stopGrab 在线程收尾之后排空归还（同原来的退出路径）
    while (!stopRequested() && !m_bLoopQuit.load(std::memory_order_acquire)) {
        const DWORD nWait = WaitForSingleObject(static_cast<HANDLE>(m_hDoorbell), static_cast<DWORD>(kFallbackMs));   // 20261014 ZJH 门铃或一片到时
        // 20261014 ZJH Q12a 评审 A-m6：等失败（句柄坏了之类）会立刻返回——不处理就是不记日志、占满一个核的空转。记一次错，之后每一片睡够再兜底取帧
        if (nWait == WAIT_FAILED) {
            if (!m_bWaitFailLogged) {       // 20261031 ZJH 这条错还没记过
                m_bWaitFailLogged = true;   // 20261014 ZJH 只记一次
                QZ_LOGE("Acq", QStringLiteral("%1 等门铃失败（错误 %2），改成每 %3 ms 兜底取帧").arg(name()).arg(GetLastError()).arg(kFallbackMs));   // i18n: skip（日志）
            }
            QThread::msleep(static_cast<unsigned long>(kFallbackMs));   // 20261014 ZJH 睡一片（不空转）
        }
        if (stopRequested() || m_bLoopQuit.load(std::memory_order_acquire)) break;   // 20261014 ZJH 要停了：不再取帧
        drain();   // 20261014 ZJH 门铃来的取帧；一片到时的兜底取帧与喂狗
    }
}

// 20261031 ZJH 排空一次：把 SPSC 里的帧逐个交给帧处理器
void AcquisitionWorker::drain() {
    // 20261013 ZJH Q10a-T5b 先清门铃标志再取：清之后才推进来的帧会再敲一次门，不会漏。用交换（读改写）：与敲门那一下的交换同在一条修改序上，
    // 读到它写的「真」就与之同步——敲门之前推进 SPSC 的帧下面一定弹得出来
    m_bDrainPosted.exchange(false, std::memory_order_acq_rel);
    beatIfDue();  // 20261031 ZJH 进来先喂一次狗（内部节流）
    RawFrame raw;  // 20261031 ZJH 每次弹出的一帧
    // 20260904 ZJH 一次性排空而不是每个定时器周期只处理一帧：1ms 定时器周期是“多久检查一次有没有新帧”的
    // 轮询间隔，不是帧率上限——如果只处理一帧就等下一轮 timeout，相当于把帧率钳死在 1000 fps，
    // 攒了几帧就应该一次性都交出去。
    // 20261013 ZJH Q10a-T5b：现在每次排空由门铃（或 50 ms 兜底定时器）触发，「一次排空」的道理不变
    // 20261014 ZJH Q12a-T3 C4：兜底定时器换成了排空循环的一片，道理同样不变
    // 20260904 ZJH stopRequested() 守卫是 Task 5 评审 C1 的修复（WorkerHost.h 里 WorkerBase 类注释的既有契约：循环体里要
    // 定期查 stopRequested() 及时退出）：处理器吞吐低于相机帧率时 SPSC 可能连续非空，不加这条，这个 while
    // 会一直不返回 exec()，WorkerHost::stop() 排队的 onStopping/quit 永远派发不到，3 秒后被 TerminateThread
    // 强杀——杀在 popRaw() 中间是槽已清、m_nRead 已推进但块没归还，永久漏出；杀在 m_handler(raw) 里可能正
    // 持着 HALCON 全局锁。stopRequested() 一旦为真立即跳出，这一轮没排完的帧留给 PluginCamera::stopGrab()
    // 里 join 采集线程之后的排空步骤处理——那一步排在 join 之后，顺序本来就对，不会跟这里抢 SPSC
    while (!stopRequested()) {
        // 20261014 ZJH Q12a 评审 B 变异 4：取空了就收手——用例钩子调在这一刻（排空还没返回、之后没有任何收尾），
        // 「先清标志再取」这条不变式被挪动（清标志挪到排空末尾，钩子前后都算）时，钩子推进来的那一帧敲不响门、只能等一片，用例照得出
        if (!m_pOwner->popRaw(&raw)) {
            if (drainedHook()) drainedHook()();   // 20261014 ZJH Q10a 评审 A-I6 ③ 用例在「刚取空」这一刻推帧（生产代码不设）
            break;
        }
        if (m_handler) {  // 20261031 ZJH 有帧处理器：交给它
            // 20260904 ZJH 块所有权交给处理器：从这一刻起这个块归处理器处置（转交 HImage 保活或用完释放），
            // 本线程不再碰这块内存。处理器内部若抛异常，WorkerHost 工作线程顶层已有 try/CrashGuard 兜底
            // （见 WorkerHost.h::HostThread 注释），这里不必再包一层——但块的归还责任从抛出那一刻起就在
            // 处理器那一侧了，本类管不到
            m_handler(raw);
        } else {  // 20261031 ZJH 没有帧处理器：直接把块归还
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
}

// 20261031 ZJH 节流喂狗：距上次超过 200 ms 才真正打一次看门狗
void AcquisitionWorker::beatIfDue() {
    // 20260904 ZJH 首次调用必打（isValid() 为假，短路不读 elapsed()，避免读未启动计时器的未定义行为）；
    // 此后每 200ms 才真正碰一次 Watchdog 的全局锁。心跳参数是 2000ms（PluginCamera.cpp::kAcqHeartbeatMs），
    // 200ms 节流后仍有 10 倍余量，不会因为省了这些调用而被巡检线程误报
    if (!m_beatTimer.isValid() || m_beatTimer.elapsed() >= 200) {
        beat();  // 20261031 ZJH 打一次看门狗心跳
        m_beatTimer.restart();  // 20261031 ZJH 从现在起重新计时
    }
}

}
