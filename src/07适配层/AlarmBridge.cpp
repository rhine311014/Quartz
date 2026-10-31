#include "AlarmBridge.h"
#include <QMetaObject>

namespace quartz::ui {

// 20260905 ZJH pParent 照单转给 QObject：桥不挂在任何界面控件下面（main.cpp 里是一个局部栈对象，没有父对象），
// 但构造函数留 pParent 形参是和 SignalBridge 一样的常规写法，测试/以后想挂到某个对象树下都不用改签名
AlarmBridge::AlarmBridge(QObject* pParent) : QObject(pParent) {}

// 20261031 ZJH 看门狗状态变化：任意线程调，状态换成整数后投递到主线程再发「watchdogAlarm」
void AlarmBridge::postWatchdog(const QString& strWorker, foundation::Watchdog::State state, qint64 nSilentMs) {
    // 20260905 ZJH state 先转成 int：watchdogAlarm 信号的参数类型是 int（类头注释已经说明原因），
    // 转换放在投递之前做完，lambda 里只管拷贝好的值，不用在主线程里重新认识 Watchdog::State 这个类型
    const int nState = static_cast<int>(state);
    // 20260905 ZJH 本函数可能在看门狗巡检线程上调用（Watchdog::setCallback 类注释：巡检线程或 beat 的调用线程）。
    // 全部参数按值捕获进 lambda（strWorker/nState/nSilentMs 都是值语义类型，捕获即拷贝）：投递之后原调用方那份
    // strWorker 引用可能已经失效，lambda 真正跑起来是排到主线程事件循环之后的事，绝不能捕获引用。
    // this 显式列出（不用 [=] 隐式捕获 this——C++20 起隐式捕获 this 已弃用，MSVC /W4 会警告，撞了本项目的零警告线）
    QMetaObject::invokeMethod(
        this,
        [this, strWorker, nState, nSilentMs] { emit watchdogAlarm(strWorker, nState, nSilentMs); },
        Qt::QueuedConnection);   // 20260905 ZJH 排到桥所在线程（主线程）的事件队列，emit 真正发生时已经在主线程上
}

// 20261031 ZJH 相机通断变化：相机监视线程调，换算成通没通后投递到主线程再发「cameraLinkChanged」
void AlarmBridge::postCameraLink(const QString& strCam, vision::CameraLink link, int nAttempt, int nReconnects, const QString& strDetail) {
    // 20260905 ZJH cameraLinkChanged 信号带的是 bool bConnected，不是 CameraLink 这个枚举——界面只关心「通没通」，
    // 不必认识 vision::CameraLink 这个类型（分层：07适配层往上不该再暴露内核的枚举）。这里就近换算好再投递
    const bool bConnected = (link == vision::CameraLink::Connected);
    // 20260905 ZJH 同 postWatchdog：全部参数按值捕获，避免投递之后引用悬空；this 显式列出，理由同上
    QMetaObject::invokeMethod(
        this,
        [this, strCam, bConnected, nAttempt, nReconnects, strDetail] { emit cameraLinkChanged(strCam, bConnected, nAttempt, nReconnects, strDetail); },
        Qt::QueuedConnection);
}

}
