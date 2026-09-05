#include "CameraSupervisor.h"
#include "Clock.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QTimer>
#include <algorithm>

namespace quartz::vision {

// 20260905 ZJH 工作线程对象，照抄 SimCamera::SimWorker 的既定套路（QTimer 必须在 onStarted 里建，才归工作线程；
// WorkerHost 的心跳周期在构造时已经定好，这里只管定时器本身）。定时器每次 tick：先 beat() 喂狗，
// 再对全部相机跑一轮 checkAll——巡检本身可能因为 checkOne 里锁外调 fnRestart 而耗时数秒，
// 但那不影响 beat：beat 在每次 tick 开头就已经喂过，看门狗只关心"这条线程的事件循环还活着"
class CameraSupervisor::Worker : public foundation::WorkerBase {
public:
    Worker(CameraSupervisor* pOwner, const QString& strName, int nIntervalMs)
        : WorkerBase(strName), m_pOwner(pOwner), m_nIntervalMs(nIntervalMs) {}
    void onStarted() override {
        m_pTimer = new QTimer(this);
        m_pTimer->setTimerType(Qt::PreciseTimer);
        connect(m_pTimer, &QTimer::timeout, this, [this] {
            beat();
            m_pOwner->checkAll(foundation::nowUs());
        });
        m_pTimer->start(m_nIntervalMs);
    }
    void onStopping() override { if (m_pTimer) m_pTimer->stop(); }
private:
    CameraSupervisor* m_pOwner;
    int                m_nIntervalMs;
    QTimer*            m_pTimer = nullptr;
};

CameraSupervisor::CameraSupervisor() = default;

CameraSupervisor::~CameraSupervisor() {
    stop();   // 20260905 ZJH 同 SimCamera 的既有纪律：宿主还在跑就先停，不指望调用方总记得先 stop() 再析构
}

void CameraSupervisor::add(const SupervisedCamera& cam) {
    // 20260905 ZJH 只在 start() 之前调（类头注释与 brief 都这么约定），调用方是装配层的 attachSupervisor()，
    // 单线程建表阶段；仍然加锁——锁本身开销可忽略，换来的是就算调用方以后违反约定也不会因为并发改 std::map 而崩
    QMutexLocker lock(&m_mutex);
    Entry e;
    e.cam = cam;   // state/nAttempt/nReconnects/nNextTryUs/nStartedGrabUs 全部取 Entry 的默认值（Connected/0/0/0/0）：
                   // nStartedGrabUs 特意不在这里填成"现在"——checkOne 的判据本来就以「fnLastFrameUs() 与
                   // nStartedGrabUs 取较大者」为参考点，二者都是 0 时 nRef>0 这一guard 直接短路掉无帧判据，
                   // 新增相机在还没真正来得及出第一帧的窗口里不会被误判掉线，不需要另外在这里播种一个"现在"
    m_mapEntries[cam.strName] = std::move(e);
}

void CameraSupervisor::setStateCallback(StateFn fn) {
    m_fnState = std::move(fn);   // 20260905 ZJH 同样约定在 start() 之前调；被 checkOne 在巡检线程/调用线程上读，不加锁（同 m_fnState 的既定用法）
}

bool CameraSupervisor::start(int nCheckIntervalMs) {
    // 20260905 ZJH 宿主一次性（同 SimCamera::startGrab/PluginCamera::startGrab 的既有约定）：每次 start() 都新建
    // 一个 WorkerHost，上一次的应该已经在 stop() 里放掉。心跳周期 = 4 × 巡检间隔——巡检本身可能因为锁外调
    // fnRestart 单次耗时到秒级，给看门狗留够余量，不能按巡检间隔本身的 2 倍那么紧（那是 SimCamera 定时器场景，
    // 那边一次 tick 只做内存操作，微秒级；这边一次 tick 可能真的等相机重启，量级不同）
    auto pHost = std::make_unique<foundation::WorkerHost>(
        std::make_unique<Worker>(this, QStringLiteral("camsup"), nCheckIntervalMs),
        nCheckIntervalMs * 4);
    if (!pHost->start()) return false;
    QMutexLocker lock(&m_mutex);
    m_pHost = std::move(pHost);
    return true;
}

void CameraSupervisor::stop() {
    // 20260905 ZJH 锁内把宿主搬出、锁外 stop()（同 SimCamera::stopGrab 的既有手法）：WorkerHost::stop() 要等
    // 巡检线程收尾，绝不能持着 m_mutex 等它——巡检线程的 checkAll/checkOne 也要这把锁，持锁等它就是自死锁
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker lock(&m_mutex); pHost = std::move(m_pHost); }
    if (pHost) {
        // 20260905 ZJH 停超时给足余量（10 s，与退避封顶同一个量级，而不是 WorkerHost 默认的 3 s）：巡检线程
        // 的一次 tick 可能正卡在 fnRestart 里（真实相机重启可能到秒级，见类头/brief 的说明），3 s 太容易被
        // 撞上——超时会走 WorkerHost 的强制 terminate 分支，而 fnRestart 内部这时正持着装配器的
        // m_cameraCtrlMutex，线程被强杀等于这把锁再也没人释放，之后任何相机控制调用永久卡死，
        // 比"多等几秒才退出"严重得多，宁可等得久一点
        const foundation::StopResult result = pHost->stop(10000);
        if (result == foundation::StopResult::Terminated)
            QZ_LOGF("CameraSupervisor", QStringLiteral("巡检线程 10 s 内未能退出，已被强制终止——它可能正卡在某次相机重启里，"
                                                        "装配器的相机控制锁有永久卡死风险，建议重启进程"));
    }
}

void CameraSupervisor::checkNow() {
    checkAll(foundation::nowUs());   // 20260905 ZJH 测试用：调用线程同步跑一轮，与 Worker 定时器回调共用同一个 checkAll
}

void CameraSupervisor::checkAll(qint64 nNowUs) {
    // 20260905 ZJH 先在锁内拷一份要处理的相机名单，再逐台在锁外调 checkOne——checkOne 内部自己会按需短暂加锁，
    // 这里不能让"遍历 m_mapEntries"跨越 checkOne 内部可能出现的锁外阻塞调用（fnRestart），
    // 否则等于一直攥着锁不放，add()/stateOf() 等别的线程会被卡住
    QVector<QString> names;
    { QMutexLocker lock(&m_mutex); for (const auto& kv : m_mapEntries) names.push_back(kv.first); }
    for (const QString& strName : names) checkOne(strName, nNowUs);
}

CameraLink CameraSupervisor::stateOf(const QString& strCam) const {
    QMutexLocker lock(&m_mutex);
    const auto it = m_mapEntries.find(strCam);
    return it == m_mapEntries.end() ? CameraLink::Connected : it->second.state;   // 未登记的名字：视同"没问题"，同 Watchdog::stateOf 的既有惯例
}

int CameraSupervisor::attemptsOf(const QString& strCam) const {
    QMutexLocker lock(&m_mutex);
    const auto it = m_mapEntries.find(strCam);
    return it == m_mapEntries.end() ? 0 : it->second.nAttempt;
}

int CameraSupervisor::reconnectsOf(const QString& strCam) const {
    QMutexLocker lock(&m_mutex);
    const auto it = m_mapEntries.find(strCam);
    return it == m_mapEntries.end() ? 0 : it->second.nReconnects;
}

qint64 CameraSupervisor::backoffMs(int nAttempt) {
    // 20260905 ZJH 退避表（brief 定案）：1→1000, 2→2000, 3→4000, 4→8000, ≥5 封顶 10000；<=1（含 0/负数，防御性）按第 1 次算
    if (nAttempt <= 1) return 1000;
    if (nAttempt == 2) return 2000;
    if (nAttempt == 3) return 4000;
    if (nAttempt == 4) return 8000;
    return 10000;
}

void CameraSupervisor::forceDueForTests(const QString& strCam) {
    // 20260905 ZJH 测试用：把「下次重试时刻」拨到过去，下一次 checkNow()/巡检立刻当作到点处理，用例不用真等 1~10 s 的退避
    QMutexLocker lock(&m_mutex);
    const auto it = m_mapEntries.find(strCam);
    if (it != m_mapEntries.end()) it->second.nNextTryUs = 0;
}

void CameraSupervisor::checkOne(const QString& strName, qint64 nNowUs) {
    // ============ 第一段：锁内判据 + 状态迁移；Reconnecting 分支只判"到点没到点"，到点则占位 nAttempt ============
    bool bJustWentDown = false;                    // 本次 tick 触发了 Connected → Reconnecting
    bool bAttemptDue = false;                       // 本次 tick 该调一次 fnRestart 了
    std::function<bool(QString*)> fnRestart;        // 锁外要调的重启函数，锁内拷出来
    int  nAttemptForCall = 0;                        // 本次尝试是第几次（用于日志与失败时算下一档退避）
    int  nReconnectsSnapshot = 0;                    // 状态迁移那一刻的累计重连数，供回调带出去
    {
        QMutexLocker lock(&m_mutex);
        const auto it = m_mapEntries.find(strName);
        if (it == m_mapEntries.end()) return;   // 防御：目前 add() 之后没有删除接口，理论到不了，纯粹兜底不崩
        Entry& e = it->second;

        if (e.state == CameraLink::Connected) {
            // 20260905 ZJH 判据（S2 设计 §5.4 / 任务约束）：!isConnected() 为真，或者（仅连续模式）无帧时长超限。
            // nRef 取「最近一帧时刻」与「起流时刻」两者较大值——刚 start/重启后还没出过帧时（fnLastFrameUs()==0）
            // 用起流时刻兜底，避免起步空窗期被误判掉线；nRef>0 这个 guard 顺带处理了"两者都是 0"（刚 add()、
            // 从没连过）的情况——此时无帧判据整体不生效，只剩 isConnected() 一条
            const qint64 nLastFrame = e.cam.fnLastFrameUs ? e.cam.fnLastFrameUs() : 0;
            const qint64 nRef = std::max(nLastFrame, e.nStartedGrabUs);
            const bool bConnected = e.cam.fnIsConnected && e.cam.fnIsConnected();
            const bool bSilent = e.cam.nSilenceLimitUs > 0 && nRef > 0 && (nNowUs - nRef) > e.cam.nSilenceLimitUs;
            const bool bDown = !bConnected || bSilent;
            if (bDown) {
                e.state = CameraLink::Reconnecting;
                e.nAttempt = 0;
                e.nNextTryUs = nNowUs + backoffMs(1) * 1000;
                bJustWentDown = true;
                nReconnectsSnapshot = e.nReconnects;
            }
            // bDown 为假：仍是 Connected，本次 tick 什么都不做
        } else {
            // Reconnecting：只看退避时钟到没到，到点才占一次 nAttempt 并把 fnRestart 带到锁外去调——
            // 这一个 tick 只做"判定掉线"或"到点重试"二选一，不会在同一个 tick 里做完两件事（转 Reconnecting
            // 那一刻 nNextTryUs 已经设到未来，下面 nNowUs>=e.nNextTryUs 天然为假）
            if (nNowUs >= e.nNextTryUs) {
                ++e.nAttempt;
                bAttemptDue = true;
                fnRestart = e.cam.fnRestart;
                nAttemptForCall = e.nAttempt;
            }
        }
    }

    if (bJustWentDown) {
        QZ_LOGW("CameraSupervisor", QStringLiteral("相机 %1 判定掉线，进入重连（%2 ms 后第 1 次重试）").arg(strName).arg(backoffMs(1)));
        if (m_fnState) m_fnState(strName, CameraLink::Reconnecting, 0, nReconnectsSnapshot, QStringLiteral("判定掉线"));
        return;
    }
    if (!bAttemptDue) return;   // Reconnecting 但还没到点：这个 tick 什么都不做

    // ============ 第二段：锁外调 fnRestart——它会拿装配器的相机控制锁，可能耗时数秒，绝不能持 m_mutex ============
    QString strErr;
    const bool bOk = fnRestart ? fnRestart(&strErr) : false;
    // 20260905 ZJH 用重启结束后重新采的时刻，不用进入本函数时的 nNowUs：fnRestart 可能耗时数秒，
    // 无论是成功后的"起流时刻"还是失败后下一档退避的起点，都该从"重启这件事真正做完"算起——
    // 用调用前的旧 nNowUs 会让慢重启偷走下一轮退避窗口，极端情况下下一次判据前脚就又到点，等于没有退避
    const qint64 nDoneUs = foundation::nowUs();

    // ============ 第三段：锁内落盘结果 ============
    int nAttemptAfter = nAttemptForCall;
    int nReconnectsAfter = 0;
    {
        QMutexLocker lock(&m_mutex);
        const auto it = m_mapEntries.find(strName);
        if (it == m_mapEntries.end()) return;
        Entry& e = it->second;
        if (bOk) {
            e.state = CameraLink::Connected;
            e.nAttempt = 0;
            ++e.nReconnects;
            e.nStartedGrabUs = nDoneUs;
            nAttemptAfter = 0;
        } else {
            // 失败：nAttempt 保持本次已经 ++ 过的值，下一档退避按"下一次尝试的序号"（当前值+1）算
            e.nNextTryUs = nDoneUs + backoffMs(e.nAttempt + 1) * 1000;
            nAttemptAfter = e.nAttempt;
        }
        nReconnectsAfter = e.nReconnects;
    }

    // ============ 第四段：锁外日志 + 状态回调（回调期间绝不持 m_mutex，接收方可能转发/做别的事） ============
    if (bOk) {
        QZ_LOGI("CameraSupervisor", QStringLiteral("相机 %1 第 %2 次重连成功").arg(strName).arg(nAttemptForCall));
        if (m_fnState) m_fnState(strName, CameraLink::Connected, 0, nReconnectsAfter, QString());
    } else {
        // 20260905 ZJH 失败走节流：长时间掉线的相机会一直重试（退避封顶 10 s 后每 10 s 一次），
        // 不节流的话，一条一直连不上的相机能在几小时里刷出几百条一模一样的 Warn。键=相机名，
        // 状态码固定传 0——同一相机的"重连失败"只算一种状态，重复出现时按时间窗合并，略过数带进文案
        int nSuppressed = 0;
        if (m_logThrottle.shouldLog(strName, 0, nDoneUs, &nSuppressed)) {
            QZ_LOGW("CameraSupervisor", QStringLiteral("相机 %1 第 %2 次重连失败：%3（期间略过 %4 条同类日志）")
                        .arg(strName).arg(nAttemptForCall).arg(strErr).arg(nSuppressed));
        }
        if (m_fnState) m_fnState(strName, CameraLink::Reconnecting, nAttemptAfter, nReconnectsAfter, strErr);
    }
}

}
