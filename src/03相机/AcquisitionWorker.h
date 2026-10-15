#pragma once
// 20260904 ZJH 采集线程（S2 设计 §5.3、S2-a Task 5）：PluginCamera 内部持有，唯一职责是把宿主 SPSC 排空、
// 交给装配层给的 FrameHandler——真正的 HImage 构造、HALCON 全局锁都发生在 handler 里，不在本类里。
// 形状抄 SimCamera::SimWorker（QTimer 必须在 onStarted() 里 new，它才归工作线程；onStopping() 里 stop()），
// 但本类是独立的 .h/.cpp（不像 SimWorker 是 SimCamera 的私有嵌套类）：本类只用 PluginCamera 的公开接口
// （popRaw/pool），不需要 friend 访问私有成员。handler 在构造时整份转交给本类自己的成员（PluginCamera 自己
// 不再存一份，Task 5 评审 M6：那份拷贝只存不读，是跨线程捕获状态的一次无谓复制，已删）
// 20261014 ZJH Q12a（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §4 C4，裁定 Q12a-R9）：取帧不再走定时器与 Qt 排队事件——
// 采集线程起来后在自己的事件循环里跑「等门铃事件（最多一片 50 ms）→ 排空」的循环，插件回调敲门 = SetEvent。上面说的 QTimer 已经没有了
// （原来的 1 ms 定时器 Q10a 改成门铃 + 50 ms 兜底定时器；兜底这一片现在是循环的最长等待）。基准实测：16 台同时出帧时 Qt 排队事件门铃
// （窗口消息）这一跳均值 0.8–2 ms、是尾巴的大头，内核事件门铃 13–40 µs（docs/reference/q12a-latency-bench.md）
#include "ICamera.h"
#include "WorkerHost.h"
#include <QElapsedTimer>
#include <QString>
#include <atomic>   // 20261013 ZJH Q10a-T5b 门铃标志
#include <functional>   // 20261014 ZJH Q10a 评审 A-I6 ③ 用例钩子

namespace quartz::vision {

class PluginCamera;

// 20260904 ZJH 单消费者：本类是 PluginCamera::m_spsc 唯一允许在“采集线程运行期间”调用 popRaw 的对象，
// 见 PluginCamera.h::popRaw() 的注释。一个实例只服务一次 startGrab～stopGrab 会话，
// 由外层的 foundation::WorkerHost 管生命周期（本类不持有也不管理任何线程对象）
class AcquisitionWorker : public foundation::WorkerBase {
public:
    // 20260904 ZJH pOwner 唯一构造点在 PluginCamera::startGrab，传 this，恒非空；用 Q_ASSERT 在构造期就
    // 炸出来（Task 5 评审 M4），而不是让 onStarted() 里排空循环第一次调 m_pOwner->popRaw() 时空指针崩溃——
    // 崩得越早、离错误源越近，越好查。
    // 20261014 ZJH Q12a-T3 C4：构造时建门铃事件（自动复位）；建不出来 doorbellOk() 为假，PluginCamera::startGrab 据此报错、不起线程
    AcquisitionWorker(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler);
    ~AcquisitionWorker() override;   // 20261014 ZJH Q12a-T3 C4：关门铃事件句柄
    // 20261014 ZJH Q12a-T3 C4：门铃事件建好了没有（系统句柄耗尽之类才会假）
    bool doorbellOk() const { return m_hDoorbell != nullptr; }
    // 20261014 ZJH Q12a-T3 C4：把排空循环排进本线程的事件循环（在 exec() 里跑：HostThread::run 的 try 兜得住它抛的异常；
    // 直接在 onStarted 里循环的话不在那层 try 里，见 WorkerHost.cpp 对 started 信号的注释）
    void onStarted() override;
    // 20261013 ZJH Q10a-T5b 门铃（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R9）：
    // 插件回调线程推完 SPSC 调它，叫醒采集线程来排空——任意线程可调、不阻塞；已经有一次排空在排队就不再排（合并）。
    // 原来靠 1 ms 精确定时器轮询：Qt 在 Windows 上的精确定时器用多媒体定时器，一个进程只有 16 个名额（实测），用完退回 10–15.6 ms 一跳，
    // 16 台相机时帧在 SPSC 里平均多躺 5–8 ms。调用前提：本对象与采集线程都活着（PluginCamera 只在插件产帧期间登记门铃）。
    // 20261014 ZJH Q12a-T3 C4：敲门 = SetEvent（原来是 invokeMethod 投 Qt 排队事件，走窗口消息，16 台同时敲时均值 0.8–2 ms）
    void ring();
    // 20261014 ZJH Q12a-T3 C4：让排空循环当场退出（任意线程可调、不阻塞）——停取流时在停宿主之前调，免得宿主的 stop 等循环那一片（≤ 50 ms）。
    // 调用前提同 ring()：本对象与采集线程都活着
    void quitLoop();
    // 20261014 ZJH Q10a 评审 A-I6 ③ 用例口子：每次排空取空之后调一次（空 = 不调）。只在没有采集线程时设 / 清（startGrab 之前设、stopGrab 之后清：
    // 线程的起停给了先后关系，不用加锁）；生产代码不设。
    // 20261014 ZJH Q12a 评审 B 变异 4：调用点挪到「这一次排空发现队列空了」那一刻（还在排空里、合并标志之后的任何收尾之前）——
    // 清标志要是被挪到排空末尾（无论在钩子前还是后），钩子推进来的帧都敲不响门、只能等一片
    static void setDrainedHookForTest(std::function<void()> fn);
    // 20261014 ZJH Q12a 评审 B-I3 用例口子：为真时之后构造的对象不建门铃事件（doorbellOk() 为假），造「系统资源不足」那条起取流回滚；
    // 只在没有采集线程时设 / 清；生产代码不设
    static void setFailDoorbellForTest(bool bFail);
    // 20261014 ZJH Q12a 评审 B 变异 3 用例口子：为真时下一次敲门什么都不做（不置合并标志、不置事件），那一帧只能等一片 50 ms 的兜底取帧；
    // 用掉一次就复位；生产代码不设
    static void setDropNextRingForTest(bool bDrop);

private:
    // 20261013 ZJH Q10a-T5b 排空一次（采集线程上跑）。20261014 ZJH Q12a-T3 C4：门铃叫醒的、一片到时兜底的都走这里
    void drain();
    // 20261014 ZJH Q12a-T3 C4：排空循环——等门铃（最多一片 50 ms）→ 排空；停止请求（宿主置）或 quitLoop 之后退出，回到事件循环处理宿主排队的 onStopping / quit
    void runLoop();
    // 20260904 ZJH 节流后的 beat：Task 5 评审 M5——原来定时器每 1ms tick 都无条件 beat()，与 SDK 回调线程
    // 「每帧 beat」争用 Watchdog 内部同一把全局锁，1000 次/秒纯属浪费；改成至多每 200ms 真正打一次看门狗。
    // 同时也是 Task 5 评审 C1 修复的一部分：排空长队列时循环内部每次迭代都调这个函数，内部节流决定要不要
    // 真正碰锁，代价可忽略（一次单调时钟读），保证哪怕一直在处理慢 handler 也不会让 2000ms 的心跳窗口被吃满
    void beatIfDue();

    PluginCamera*          m_pOwner;    // 20260904 ZJH 生命周期由调用方保证：PluginCamera 持有 WorkerHost（间接持有本对象），
                                         // stopGrab() 保证先 stop() 收尾本对象所在线程、再析构 PluginCamera 的其它状态
    ICamera::FrameHandler   m_handler;  // 20260904 ZJH 构造时整份拷入的独立副本，可能为空（见 drain 里的空处理器分支）
    QElapsedTimer            m_beatTimer;          // 20260904 ZJH 配合 beatIfDue() 节流；默认构造是 invalid，第一次调用必打一次
    // 20261013 ZJH Q10a-T5b 已经有一次排空在排队（门铃合并用；排空开头先清）。
    // 20261014 ZJH Q12a 评审 B 变异 6：换成自动复位事件之后它只省一次 SetEvent 系统调用（事件本身就把连敲合并成一次）——删掉合并早退是等价的
    std::atomic<bool>        m_bDrainPosted{false};
    bool                     m_bWaitFailLogged = false;   // 20261014 ZJH Q12a 评审 A-m6：等门铃失败的错误只记一次（只有采集线程碰）
    void*                    m_hDoorbell = nullptr;   // 20261014 ZJH Q12a-T3 C4 门铃事件（Windows 自动复位事件的 HANDLE；空 = 没建出来）
    std::atomic<bool>        m_bLoopQuit{false};      // 20261014 ZJH Q12a-T3 C4 quitLoop 置：排空循环当场退出
};

}
