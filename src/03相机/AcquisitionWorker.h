#pragma once
// 20260904 ZJH 采集线程（S2 设计 §3、S2-a Task 5）：PluginCamera 内部持有，唯一职责是把宿主 SPSC 排空、
// 交给装配层给的 FrameHandler——真正的 HImage 构造、HALCON 全局锁都发生在 handler 里，不在本类里。
// 形状抄 SimCamera::SimWorker（QTimer 必须在 onStarted() 里 new，它才归工作线程；onStopping() 里 stop()），
// 但本类是独立的 .h/.cpp（不像 SimWorker 是 SimCamera 的私有嵌套类）：本类只用 PluginCamera 的公开接口
// （popRaw/pool），不需要 friend 访问私有成员。handler 在构造时整份转交给本类自己的成员，
// 此后与 PluginCamera::m_handler（仅供控制线程侧记录“最近一次 startGrab 给了什么”的独立拷贝）互不回读，
// 避免每次排空都要跨线程加锁读 PluginCamera 的成员
#include "ICamera.h"
#include "WorkerHost.h"
#include <QString>

class QTimer;   // 20260904 ZJH 前置声明足够：只在 .cpp 里 new，头文件不需要 QTimer 的完整定义（MainWindow.h 同款写法）

namespace quartz::vision {

class PluginCamera;

// 20260904 ZJH 单消费者：本类是 PluginCamera::m_spsc 唯一允许在“采集线程运行期间”调用 popRaw 的对象，
// 见 PluginCamera.h::popRaw() 的注释。一个实例只服务一次 startGrab～stopGrab 会话，
// 由外层的 foundation::WorkerHost 管生命周期（本类不持有也不管理任何线程对象）
class AcquisitionWorker : public foundation::WorkerBase {
public:
    AcquisitionWorker(PluginCamera* pOwner, const QString& strName, ICamera::FrameHandler handler);
    // 20260904 ZJH QTimer 必须在这里 new：只有工作线程真正跑起来之后（moveToThread 已生效）才有正确的线程亲和；
    // 在构造函数里 new 的话，QTimer 会归到构造 AcquisitionWorker 时所在的那条线程（通常是控制线程），
    // 之后每次 timeout 信号都会跨线程排队投递，既多一趟排队延迟又违反“QTimer 归工作线程”的既有约定
    void onStarted() override;
    // 20260904 ZJH WorkerHost::stop() 通过队列把这个调用投给工作线程自己执行（见 WorkerHost.cpp），
    // 在这里停表保证：调用返回后，这条工作线程不会再有新的 timeout 事件被排进队列
    void onStopping() override;

private:
    PluginCamera*          m_pOwner;    // 20260904 ZJH 生命周期由调用方保证：PluginCamera 持有 WorkerHost（间接持有本对象），
                                         // stopGrab() 保证先 stop() 收尾本对象所在线程、再析构 PluginCamera 的其它状态
    ICamera::FrameHandler   m_handler;  // 20260904 ZJH 构造时整份拷入的独立副本，可能为空（见 onStarted 里的排空分支）
    QTimer*                 m_pTimer = nullptr;   // 20260904 ZJH 归工作线程所有（parent=this），onStarted 里 new、onStopping 里 stop；对象本身随 WorkerHost 收尾时的 deleteLater 一起析构，不需要手动 delete
};

}
