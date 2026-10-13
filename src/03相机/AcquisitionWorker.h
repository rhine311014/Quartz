#pragma once
// 20260904 ZJH 采集线程（S2 设计 §5.3、S2-a Task 5）：PluginCamera 内部持有，唯一职责是把宿主 SPSC 排空、
// 交给装配层给的 FrameHandler——真正的 HImage 构造、HALCON 全局锁都发生在 handler 里，不在本类里。
// 形状抄 SimCamera::SimWorker（QTimer 必须在 onStarted() 里 new，它才归工作线程；onStopping() 里 stop()），
// 但本类是独立的 .h/.cpp（不像 SimWorker 是 SimCamera 的私有嵌套类）：本类只用 PluginCamera 的公开接口
// （popRaw/pool），不需要 friend 访问私有成员。handler 在构造时整份转交给本类自己的成员（PluginCamera 自己
// 不再存一份，Task 5 评审 M6：那份拷贝只存不读，是跨线程捕获状态的一次无谓复制，已删）
#include "ICamera.h"
#include "WorkerHost.h"
#include <QElapsedTimer>
#include <QString>
#include <atomic>   // 20261013 ZJH Q10a-T5b 门铃标志
#include <functional>   // 20261014 ZJH Q10a 评审 A-I6 ③ 用例钩子

class QTimer;   // 20260904 ZJH 前置声明足够：只在 .cpp 里 new，头文件不需要 QTimer 的完整定义（界面层头文件的同款写法）

namespace quartz::vision {

class PluginCamera;

// 20260904 ZJH 单消费者：本类是 PluginCamera::m_spsc 唯一允许在“采集线程运行期间”调用 popRaw 的对象，
// 见 PluginCamera.h::popRaw() 的注释。一个实例只服务一次 startGrab～stopGrab 会话，
// 由外层的 foundation::WorkerHost 管生命周期（本类不持有也不管理任何线程对象）
class AcquisitionWorker : public foundation::WorkerBase {
public:
    // 20260904 ZJH pOwner 唯一构造点在 PluginCamera::startGrab，传 this，恒非空；用 Q_ASSERT 在构造期就
    // 炸出来（Task 5 评审 M4），而不是让 onStarted() 里排空循环第一次调 m_pOwner->popRaw() 时空指针崩溃——
    // 崩得越早、离错误源越近，越好查
    AcquisitionWorker(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler);
    // 20260904 ZJH QTimer 必须在这里 new：只有工作线程真正跑起来之后（moveToThread 已生效）才有正确的线程亲和；
    // 在构造函数里 new 的话，QTimer 会归到构造 AcquisitionWorker 时所在的那条线程（通常是控制线程），
    // 之后每次 timeout 信号都会跨线程排队投递，既多一趟排队延迟又违反“QTimer 归工作线程”的既有约定
    void onStarted() override;
    // 20260904 ZJH WorkerHost::stop() 通过队列把这个调用投给工作线程自己执行（见 WorkerHost.cpp），
    // 在这里停表保证：调用返回后，这条工作线程不会再有新的 timeout 事件被排进队列
    void onStopping() override;
    // 20261013 ZJH Q10a-T5b 门铃（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §4、裁定 Q10a-R9）：
    // 插件回调线程推完 SPSC 调它，叫醒采集线程来排空——任意线程可调、不阻塞；已经有一次排空在排队就不再排（合并）。
    // 原来靠 1 ms 精确定时器轮询：Qt 在 Windows 上的精确定时器用多媒体定时器，一个进程只有 16 个名额（实测），用完退回 10–15.6 ms 一跳，
    // 16 台相机时帧在 SPSC 里平均多躺 5–8 ms。调用前提：本对象与采集线程都活着（PluginCamera 只在插件产帧期间登记门铃）
    void ring();
    // 20261014 ZJH Q10a 评审 A-I6 ③ 用例口子：每次排空取空之后调一次（空 = 不调）。只在没有采集线程时设 / 清（startGrab 之前设、stopGrab 之后清：
    // 线程的起停给了先后关系，不用加锁）；生产代码不设
    static void setDrainedHookForTest(std::function<void()> fn);

private:
    // 20261013 ZJH Q10a-T5b 排空一次（采集线程上跑：门铃排队来的、兜底定时器来的都走这里）
    void drain();
    // 20260904 ZJH 节流后的 beat：Task 5 评审 M5——原来定时器每 1ms tick 都无条件 beat()，与 SDK 回调线程
    // 「每帧 beat」争用 Watchdog 内部同一把全局锁，1000 次/秒纯属浪费；改成至多每 200ms 真正打一次看门狗。
    // 同时也是 Task 5 评审 C1 修复的一部分：排空长队列时循环内部每次迭代都调这个函数，内部节流决定要不要
    // 真正碰锁，代价可忽略（一次单调时钟读），保证哪怕一直在处理慢 handler 也不会让 2000ms 的心跳窗口被吃满
    void beatIfDue();

    PluginCamera*          m_pOwner;    // 20260904 ZJH 生命周期由调用方保证：PluginCamera 持有 WorkerHost（间接持有本对象），
                                         // stopGrab() 保证先 stop() 收尾本对象所在线程、再析构 PluginCamera 的其它状态
    ICamera::FrameHandler   m_handler;  // 20260904 ZJH 构造时整份拷入的独立副本，可能为空（见 onStarted 里的排空分支）
    QTimer*                 m_pTimer = nullptr;   // 20260904 ZJH 归工作线程所有（parent=this），onStarted 里 new、onStopping 里 stop；对象本身随 WorkerHost 收尾时的 deleteLater 一起析构，不需要手动 delete
    QElapsedTimer            m_beatTimer;          // 20260904 ZJH 配合 beatIfDue() 节流；默认构造是 invalid，第一次调用必打一次
    std::atomic<bool>        m_bDrainPosted{false};   // 20261013 ZJH Q10a-T5b 已经有一次排空在排队（门铃合并用；排空开头先清）
};

}
