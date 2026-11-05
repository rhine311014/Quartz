#pragma once
#include "LogThrottle.h"   // 20260905 ZJH 重连失败的节流日志用（见 .cpp checkOne 实现），brief 给的头文件片段没列这一份状态，补充理由见 m_logThrottle 成员注释
#include "WorkerHost.h"
#include <QMutex>
#include <QString>
#include <QVector>
#include <atomic>          // 20260905 ZJH 评审修复轮 1（C1）：m_bAborting
#include <functional>
#include <map>
#include <memory>

namespace quartz::vision {

enum class CameraLink { Connected, Reconnecting };  // 20261031 ZJH 相机链路状态：连着 / 正在重连

// 20260905 ZJH 一台被监视的相机（S2 设计 §5.4）。全部是回调：监视器不认识 ICamera、更不认识装配器，
// 判据与处置都由装配层用 lambda 装进来，测试用假回调就能覆盖状态机与退避
struct SupervisedCamera {
    QString                        strName;            // 20261031 ZJH 相机名（方案里的键）
    std::function<bool()>          fnIsConnected;      // 20261031 ZJH 问相机连着没有
    std::function<qint64()>        fnLastFrameUs;      // 0 = 还没出过帧
    qint64                         nSilenceLimitUs = 0;  // 0 = 不用无帧判据（触发模式）；连续模式 = max(3×帧周期, 3 s)
    std::function<bool(QString*)>  fnRestart;          // 装配器的 restartCamera
};

// 20260905 ZJH S2-b Task 2：相机掉线监视与自动重连（S2 设计 §5.4）。只认回调，不认识 ICamera/装配器——
// 判据（isConnected/最近出帧时刻）与处置（重启）全部由 SupervisedCamera 的四个字段从装配层用 lambda 装进来，
// 本类只管状态机、退避表、节流日志与状态回调。看门狗只报警不处置（其类注释明文），处置在这里
class CameraSupervisor {
public:
    // 20261031 ZJH 状态回调：相机名、新状态、本轮已重试的次数、累计重连成功次数、说明文字
    using StateFn = std::function<void(const QString& strCam, CameraLink state, int nAttempt, int nReconnects, const QString& strDetail)>;
    CameraSupervisor();  // 20261031 ZJH 构造：还没有任何相机
    ~CameraSupervisor();  // 20261031 ZJH 析构：先停巡检线程
    void add(const SupervisedCamera& cam);        // start 之前调
    void setStateCallback(StateFn fn);            // 监视线程上回调；接收方自己投递到界面线程
    bool start(int nCheckIntervalMs = 500);       // WorkerHost 线程，登记看门狗 "camsup"
    void stop();  // 20261031 ZJH 停巡检线程（先置中止标志，最多等 10 s）
    // 20260905 ZJH 评审修复轮 1（M1）：仅供测试，不得在 start() 之后调用——工作线程也在跑的话，两条线程会
    // 并发调 checkOne：同一台相机可能被双重重启（两边各判一次"到点"、各调一次 fnRestart），且 m_logThrottle
    // 内部是 QHash，没有加锁（一个实例只该被一条线程串行驱动，见类头/m_logThrottle 成员注释），并发调用是 UB
    void checkNow();
    CameraLink stateOf(const QString& strCam) const;  // 20261031 ZJH 这台相机的当前状态，未登记的视同连着
    int        attemptsOf(const QString& strCam) const;  // 20261031 ZJH 本轮掉线已重试的次数
    int        reconnectsOf(const QString& strCam) const;  // 20261031 ZJH 累计重连成功的次数
    static qint64 backoffMs(int nAttempt);        // 1→1000, 2→2000, 3→4000, 4→8000, ≥5→10000
    // 20260905 ZJH 测试用：把这台相机的「下次重试时刻」拨到过去，下一次 checkNow()/巡检立刻当作到点处理——
    // 用例不用真等 1~10 s 的退避窗口，见 TestCameraSupervisor.cpp
    void forceDueForTests(const QString& strCam);
    // 20260905 ZJH 评审修复轮 1（I1）：测试用，把这台相机的「起流时刻」改写成任意过去的时刻。add() 现在会自动
    // 把它播种成调用 add() 那一刻的 now()（见 add() 实现注释），这个钩子给需要模拟"起流已久、只是最近才没帧"
    // 的用例用——不这样拨的话，新播种的 now() 会在 nRef=max(fnLastFrameUs(),nStartedGrabUs) 里盖过一个更早的
    // 「最近一帧时刻」，静默判据测不出来
    void seedStartedGrabForTests(const QString& strCam, qint64 nUs);
private:
    class Worker; friend class Worker;  // 20261031 ZJH 巡检线程上的工作对象，要调私有的 checkAll
    // 20260905 ZJH 评审修复轮 1（C1）：pRoundBudgetUsed 是 checkAll 传下来的"这一轮还能不能再调一次 fnRestart"
    // 的名额，见 checkAll 与本函数 .cpp 实现里的用法——一轮最多真正调用一次 fnRestart，其余到期相机原样留到
    // 下一轮，不修改它们的任何状态
    void checkOne(const QString& strName, qint64 nNowUs, bool* pRoundBudgetUsed);
    // 20260905 ZJH brief 定的公开接口之外新增的私有帮手：checkNow()（调用线程）与 Worker 的定时器回调（巡检线程）
    // 都要「锁内拷一份相机名单、锁外逐台 checkOne」这同一套流程，两处各写一遍容易改一处漏一处，抽成这个私有函数
    // 共用；不影响 brief 定的公开接口，纯粹是实现细节。
    // 20260905 ZJH 评审修复轮 1（I4/M2）：fnBeat 非空时在每台相机之间调一次（Worker 传 [this]{beat();}，
    // checkNow() 传空——调用线程没有 WorkerBase 可喂）；不再接收单一的"这一轮"时刻，改成 .cpp 里每台各自
    // 现采 foundation::nowUs()，理由同见 .cpp
    void checkAll(const std::function<void()>& fnBeat = {});
    // 20261031 ZJH 一台相机的监视记录：回调、状态、本轮重试次数、累计重连数、下次重试时刻、起流时刻
    struct Entry { SupervisedCamera cam; CameraLink state = CameraLink::Connected; int nAttempt = 0; int nReconnects = 0; qint64 nNextTryUs = 0; qint64 nStartedGrabUs = 0; };
    std::map<QString, Entry>                m_mapEntries;  // 20261031 ZJH 相机名到监视记录
    mutable QMutex                          m_mutex;       // 20261031 ZJH 保护监视记录表（const 查询也要加锁，故用「mutable」）
    StateFn                                 m_fnState;     // 20261031 ZJH 状态回调，start 之前装好
    std::unique_ptr<foundation::WorkerHost> m_pHost;       // 20261031 ZJH 巡检线程的宿主，start 时建、stop 时放
    // 20260905 ZJH 评审修复轮 1（C1）：stop() 在真正停宿主之前先置真，checkAll 的循环与 checkOne 调 fnRestart
    // 之前都会查——多相机同时掉线时，之前的实现会在 checkAll 一轮里对所有到期相机挨个调 fnRestart（每台真实
    // 相机重启可能到 4~6 s），stop() 的 WorkerHost::stop() 超时等不到这么久就会强制 terminate 巡检线程，
    // 而 fnRestart 这时正持着装配器的 m_cameraCtrlMutex，线程被强杀等于这把锁永久锁死。原子量不需要 m_mutex：
    // 只是一个"要不要现在退出"的信号旗，读写双方都只关心最新值，不需要与其它字段的更新原子地绑在一起
    std::atomic<bool>                       m_bAborting{false};
    // 20260905 ZJH brief 给的头文件片段里没有这一个成员：重连失败要走 LogThrottle 节流（约束原文「节流 QZ_LOGW，
    // LogThrottle 键 = 相机名」），节流状态必须跨多次 checkOne 调用保留，只能是实例成员，不能是局部变量；
    // FlowEngine.h 的 throttle 成员是同一种用法（每实例一份，见其类注释），这里补的是同一件事在本类的对应物。
    // 一个实例只被一条巡检线程/一条调用 checkNow() 的线程串行驱动 checkOne（见 .cpp 类注释），不需要另加锁
    LogThrottle                              m_logThrottle;
};

}
