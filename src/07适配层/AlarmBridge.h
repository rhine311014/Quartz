#pragma once
#include "CameraSupervisor.h"
#include "Watchdog.h"
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20260905 ZJH 告警桥（S2 设计 §8）：看门狗巡检线程与相机监视线程的回调都不在主线程，界面对象只能在主线程碰。
// 桥挂在主线程，两个 post* 从任意线程调，内部 QMetaObject::invokeMethod(Qt::QueuedConnection) 投递后再发信号
class AlarmBridge : public QObject {
    Q_OBJECT
public:
    explicit AlarmBridge(QObject* pParent = nullptr);
    void postWatchdog(const QString& strWorker, foundation::Watchdog::State state, qint64 nSilentMs);   // 任意线程
    void postCameraLink(const QString& strCam, vision::CameraLink link, int nAttempt, int nReconnects, const QString& strDetail);   // 任意线程
signals:
    void watchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs);     // 主线程；nState = Watchdog::State 的整数值
    void cameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail);
};

}
