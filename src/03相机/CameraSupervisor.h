#pragma once
#include "LogThrottle.h"   // 20260905 ZJH 重连失败的节流日志用（见 .cpp checkOne 实现），brief 给的头文件片段没列这一份状态，补充理由见 m_logThrottle 成员注释
#include "WorkerHost.h"
#include <QMutex>
#include <QString>
#include <QVector>
#include <functional>
#include <map>
#include <memory>

namespace quartz::vision {

enum class CameraLink { Connected, Reconnecting };

// 20260905 ZJH 一台被监视的相机（S2 设计 §5.4）。全部是回调：监视器不认识 ICamera、更不认识装配器，
// 判据与处置都由装配层用 lambda 装进来，测试用假回调就能覆盖状态机与退避
struct SupervisedCamera {
    QString                        strName;
    std::function<bool()>          fnIsConnected;
    std::function<qint64()>        fnLastFrameUs;      // 0 = 还没出过帧
    qint64                         nSilenceLimitUs = 0; // 0 = 不用无帧判据（触发模式）；连续模式 = max(3×帧周期, 3 s)
    std::function<bool(QString*)>  fnRestart;          // 装配器的 restartCamera
};

// 20260905 ZJH S2-b Task 2：相机掉线监视与自动重连（S2 设计 §5.4）。只认回调，不认识 ICamera/装配器——
// 判据（isConnected/最近出帧时刻）与处置（重启）全部由 SupervisedCamera 的四个字段从装配层用 lambda 装进来，
// 本类只管状态机、退避表、节流日志与状态回调。看门狗只报警不处置（其类注释明文），处置在这里
class CameraSupervisor {
public:
    using StateFn = std::function<void(const QString& strCam, CameraLink state, int nAttempt, int nReconnects, const QString& strDetail)>;
    CameraSupervisor();
    ~CameraSupervisor();
    void add(const SupervisedCamera& cam);        // start 之前调
    void setStateCallback(StateFn fn);            // 监视线程上回调；接收方自己投递到界面线程
    bool start(int nCheckIntervalMs = 500);       // WorkerHost 线程，登记看门狗 "camsup"
    void stop();
    void checkNow();                              // 20260905 ZJH 测试用：在调用线程同步跑一轮判据与处置
    CameraLink stateOf(const QString& strCam) const;
    int        attemptsOf(const QString& strCam) const;
    int        reconnectsOf(const QString& strCam) const;
    static qint64 backoffMs(int nAttempt);        // 1→1000, 2→2000, 3→4000, 4→8000, ≥5→10000
    // 20260905 ZJH 测试用：把这台相机的「下次重试时刻」拨到过去，下一次 checkNow()/巡检立刻当作到点处理——
    // 用例不用真等 1~10 s 的退避窗口，见 TestCameraSupervisor.cpp
    void forceDueForTests(const QString& strCam);
private:
    class Worker; friend class Worker;
    void checkOne(const QString& strName, qint64 nNowUs);
    // 20260905 ZJH brief 定的公开接口之外新增的私有帮手：checkNow()（调用线程）与 Worker 的定时器回调（巡检线程）
    // 都要「锁内拷一份相机名单、锁外逐台 checkOne」这同一套流程，两处各写一遍容易改一处漏一处，抽成这个私有函数
    // 共用；不影响 brief 定的公开接口，纯粹是实现细节
    void checkAll(qint64 nNowUs);
    struct Entry { SupervisedCamera cam; CameraLink state = CameraLink::Connected; int nAttempt = 0; int nReconnects = 0; qint64 nNextTryUs = 0; qint64 nStartedGrabUs = 0; };
    std::map<QString, Entry>                m_mapEntries;
    mutable QMutex                          m_mutex;
    StateFn                                 m_fnState;
    std::unique_ptr<foundation::WorkerHost> m_pHost;
    // 20260905 ZJH brief 给的头文件片段里没有这一个成员：重连失败要走 LogThrottle 节流（约束原文「节流 QZ_LOGW，
    // LogThrottle 键 = 相机名」），节流状态必须跨多次 checkOne 调用保留，只能是实例成员，不能是局部变量；
    // FlowEngine.h 的 throttle 成员是同一种用法（每实例一份，见其类注释），这里补的是同一件事在本类的对应物。
    // 一个实例只被一条巡检线程/一条调用 checkNow() 的线程串行驱动 checkOne（见 .cpp 类注释），不需要另加锁
    LogThrottle                              m_logThrottle;
};

}
