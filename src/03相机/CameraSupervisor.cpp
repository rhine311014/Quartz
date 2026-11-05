#include "CameraSupervisor.h"
#include "Clock.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QTimer>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20260905 ZJH 工作线程对象，照抄 SimCamera::SimWorker 的既定套路（QTimer 必须在 onStarted 里建，才归工作线程；
// WorkerHost 的心跳周期在构造时已经定好，这里只管定时器本身）。定时器每次 tick：先 beat() 喂一下狗（覆盖
// "这一轮总共 0 台相机"或"第一台之前"这段空档），再对全部相机跑一轮 checkAll——评审修复轮 1（I4）：
// 额外把 [this]{beat();} 传给 checkAll，让它在每台相机之间也喂一次，因为一轮巡检可能因为某台相机的
// fnRestart 耗时数秒（尤其真实硬件重启），只在 tick 开头喂一次不够覆盖这段耗时
class CameraSupervisor::Worker : public foundation::WorkerBase {
public:
    // 20261031 ZJH 构造：记下所属监视器与巡检间隔
    Worker(CameraSupervisor* pOwner, const QString& strName, int nIntervalMs)
        : WorkerBase(strName), m_pOwner(pOwner), m_nIntervalMs(nIntervalMs) {}
    // 20261031 ZJH 线程起来后建巡检定时器（在这里建它才归工作线程）
    void onStarted() override {
        m_pTimer = new QTimer(this);  // 20261031 ZJH 父对象是本工作对象，随它销毁
        m_pTimer->setTimerType(Qt::PreciseTimer);  // 20261031 ZJH 精确定时器，按毫秒准点巡检
        connect(m_pTimer, &QTimer::timeout, this, [this] {  // 20261031 ZJH 定时器每跳一次：喂狗后巡检全部相机
            beat();                   // 20261031 ZJH 先喂一次狗
            m_pOwner->checkAll([this] { beat(); });         // 20261031 ZJH 巡检全部相机，每台之间也喂狗
        });
        m_pTimer->start(m_nIntervalMs);                     // 20261031 ZJH 按巡检间隔开跑
    }
    void onStopping() override { if (m_pTimer) m_pTimer->stop(); }  // 20261031 ZJH 停线程前先停定时器
private:
    CameraSupervisor* m_pOwner;  // 20261031 ZJH 所属监视器
    int                m_nIntervalMs;  // 20261031 ZJH 巡检间隔（毫秒）
    QTimer*            m_pTimer = nullptr;  // 20261031 ZJH 巡检定时器，onStarted 里建
};

CameraSupervisor::CameraSupervisor() = default;  // 20261031 ZJH 缺省构造：成员取类内初值，巡检线程要等 start 才起

// 20261031 ZJH 析构：先停巡检线程
CameraSupervisor::~CameraSupervisor() {
    stop();   // 20260905 ZJH 同 SimCamera 的既有纪律：宿主还在跑就先停，不指望调用方总记得先 stop() 再析构
}

// 20261031 ZJH 登记一台要监视的相机（start 之前调）
void CameraSupervisor::add(const SupervisedCamera& cam) {
    // 20260905 ZJH 只在 start() 之前调（类头注释与 brief 都这么约定），调用方是装配层的 attachSupervisor()，
    // 单线程建表阶段；仍然加锁——锁本身开销可忽略，换来的是就算调用方以后违反约定也不会因为并发改 std::map 而崩
    QMutexLocker lock(&m_mutex);
    Entry e;  // 20261031 ZJH 新的监视记录，初始状态为连着
    e.cam = cam;  // 20261031 ZJH 记下判据与处置回调
    // 20260905 ZJH 评审修复轮 1（I1）：原来这里特意不播种 nStartedGrabUs（留 0），理由是"两者都是 0 时
    // nRef>0 这个 guard 直接短路掉无帧判据"——但这个短路是永久的，不是"起步宽限"：一台开流成功、之后却
    // 从未真正出过帧的相机（比如触发模式配置错了，或者真机上电默认硬触发——见 CLAUDE.md 相机陷阱②），
    // fnLastFrameUs() 会永远是 0，nStartedGrabUs 也永远是 0，静默判据永远测不出这种"看起来在连但其实没有
    // 在产出任何东西"的情形。改成播种为 add() 这一刻的 now()：判据本身已经有 nSilenceLimitUs（连续模式下
    // 至少 3 s）做起步宽限，不会因为"刚 add 还没来得及出第一帧"就被误判；真正需要模拟"起流已久"的测试场景，
    // 用下面新增的 seedStartedGrabForTests() 把它拨到更早的过去
    e.nStartedGrabUs = foundation::nowUs();
    m_mapEntries[cam.strName] = std::move(e);  // 20261031 ZJH 按相机名登记，同名覆盖
}

// 20261031 ZJH 装状态回调（start 之前调）
void CameraSupervisor::setStateCallback(StateFn fn) {
    m_fnState = std::move(fn);   // 20260905 ZJH 同样约定在 start() 之前调；被 checkOne 在巡检线程/调用线程上读，不加锁（同 m_fnState 的既定用法）
}

// 20261031 ZJH 起巡检线程，每 nCheckIntervalMs 巡检一次全部相机，起不来返回假
bool CameraSupervisor::start(int nCheckIntervalMs) {
    // 20260905 ZJH 评审修复轮 1（C1）：清掉上一轮 stop() 留下的中止标志——不清的话这一次 start() 起的巡检线程
    // 一进 checkAll 就会看到 m_bAborting 仍是真，永远不会真正处理任何相机
    m_bAborting.store(false, std::memory_order_relaxed);
    // 20260905 ZJH 宿主一次性（同 SimCamera::startGrab/PluginCamera::startGrab 的既有约定）：每次 start() 都新建
    // 一个 WorkerHost，上一次的应该已经在 stop() 里放掉。心跳周期 = 4 × 巡检间隔——巡检本身可能因为锁外调
    // fnRestart 单次耗时到秒级，给看门狗留够余量，不能按巡检间隔本身的 2 倍那么紧（那是 SimCamera 定时器场景，
    // 那边一次 tick 只做内存操作，微秒级；这边一次 tick 可能真的等相机重启，量级不同）
    auto pHost = std::make_unique<foundation::WorkerHost>(
        std::make_unique<Worker>(this, QStringLiteral("camsup"), nCheckIntervalMs),
        nCheckIntervalMs * 4);
    if (!pHost->start()) return false;  // 20261031 ZJH 线程起不来
    QMutexLocker lock(&m_mutex);        // 20261031 ZJH 持锁存宿主，与 stop 搬出互斥
    m_pHost = std::move(pHost);         // 20261031 ZJH 留住宿主，stop 时停
    return true;                        // 20261031 ZJH 巡检线程已起
}

// 20261031 ZJH 停巡检线程：先置中止标志，再锁外停宿主
void CameraSupervisor::stop() {
    // 20260905 ZJH 评审修复轮 1（C1）：必须在搬出/停宿主之前就置真——巡检线程如果正在 checkAll 的循环里
    // （每台之间都会查这个标志）或者正准备调 fnRestart（调用前也会再查一次），这个标志要在它下一次检查点
    // 之前就已经可见，才能让它尽快自己退出，不必等到当前这一轮全部处理完
    m_bAborting.store(true, std::memory_order_relaxed);
    // 20260905 ZJH 锁内把宿主搬出、锁外 stop()（同 SimCamera::stopGrab 的既有手法）：WorkerHost::stop() 要等
    // 巡检线程收尾，绝不能持着 m_mutex 等它——巡检线程的 checkAll/checkOne 也要这把锁，持锁等它就是自死锁
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker lock(&m_mutex); pHost = std::move(m_pHost); }  // 20261031 ZJH 锁内把宿主搬出来
    if (pHost) {  // 20261031 ZJH 确实在跑才停
        // 20260905 ZJH 停超时给足余量（10 s）而不是 WorkerHost 默认的 3 s。评审修复轮 1（C1）把 checkAll
        // 改成"每轮最多真正调用一次 fnRestart、每台之间都查 m_bAborting"之后，join 时最坏情况下只需要等
        // 一次已经在途的 fnRestart 自然跑完（真实相机重启大约 4~6 s），10 s 留了接近一倍的余量；在这之前
        // 版本里 checkAll 会对一轮内所有到期相机挨个调 fnRestart，两台以上就可能超过原先的预算——这正是
        // C1 要修的问题，不是靠拉长这个超时本身解决的，拉长只是双保险。超时仍然真的触发（说明单次 fnRestart
        // 本身异常地慢，或者 m_bAborting 没被巡检线程及时观察到）会走 WorkerHost 的强制 terminate 分支，
        // 而 fnRestart 内部这时正持着装配器的 m_cameraCtrlMutex，线程被强杀等于这把锁再也没人释放，
        // 之后任何相机控制调用永久卡死——比多等几秒严重得多，事发时打一条 Fatal 留痕迹，不静默吞掉
        const foundation::StopResult result = pHost->stop(10000);
        if (result == foundation::StopResult::Terminated)  // 20261031 ZJH 等满 10 s 仍没退出、被强杀了
            QZ_LOGF("CameraSupervisor", QStringLiteral("巡检线程 10 s 内未能退出，已被强制终止——它可能正卡在某次相机重启里，"
                                                        "装配器的相机控制锁有永久卡死风险，建议重启进程"));
    }
}

// 20261031 ZJH 在调用线程上同步巡检一轮（用例用）
void CameraSupervisor::checkNow() {
    checkAll();   // 20260905 ZJH 测试用：调用线程同步跑一轮，与 Worker 定时器回调共用同一个 checkAll；不传 fnBeat（调用线程没有 WorkerBase 可喂）
}

// 20261031 ZJH 巡检一轮：锁内拷相机名单，锁外逐台判
void CameraSupervisor::checkAll(const std::function<void()>& fnBeat) {
    // 20260905 ZJH 先在锁内拷一份要处理的相机名单，再逐台在锁外调 checkOne——checkOne 内部自己会按需短暂加锁，
    // 这里不能让"遍历 m_mapEntries"跨越 checkOne 内部可能出现的锁外阻塞调用（fnRestart），
    // 否则等于一直攥着锁不放，add()/stateOf() 等别的线程会被卡住
    QVector<QString> names;
    // 20261031 ZJH 锁内拷出全部相机名
    { QMutexLocker lock(&m_mutex); for (const auto& kv : m_mapEntries) names.push_back(kv.first); }
    // 20260905 ZJH 评审修复轮 1（C1）：这一轮最多真正调用一次 fnRestart——传给每个 checkOne 的同一个 bool，
    // 第一台占用之后传 true，checkOne 内部据此拒绝再对后面到期的相机发起重启（原样留到下一轮，不改它们的
    // 任何状态）。多台相机同时掉线时，之前的实现会在一轮里对所有到期相机挨个调 fnRestart，真实硬件一次重启
    // 4~6 s，两台以上单轮就可能拖到 10 s+，stop() 的超时预算等不到——这个名额把单轮的最坏耗时压到"一次重启"
    bool bRoundBudgetUsed = false;
    for (const QString& strName : names) {  // 20261031 ZJH 逐台巡检
        // 20260905 ZJH 评审修复轮 1（C1）：每台之间都查一次中止标志——stop() 可能在处理上一台相机（尤其是它
        // 恰好触发了 fnRestart，耗时数秒）期间才被调用，这里及时发现并整个退出，不再处理剩下的相机（含那些
        // 只是判定掉线、不涉及 fnRestart 的相机——巡检线程马上要退出了，没必要再做任何事）
        if (m_bAborting.load(std::memory_order_relaxed)) return;
        if (fnBeat) fnBeat();   // 20260905 ZJH 评审修复轮 1（I4）：每台之间喂一次狗，覆盖一次可能耗时数秒的重启
        // 20260905 ZJH 评审修复轮 1（M2）：每台相机现采一次 foundation::nowUs()，不再共用进入 checkAll 时的
        // 单一时刻——一轮如果因为前面某台相机的 fnRestart 耗时数秒，后面相机的判据/退避计算要用当下真实的
        // 时刻，不能用几秒前的旧值（旧值会让"已经过去的时间"凭空消失，静默判据、退避到点判断都会算晚）
        checkOne(strName, foundation::nowUs(), &bRoundBudgetUsed);
    }
}

// 20261031 ZJH 查一台相机的当前状态
CameraLink CameraSupervisor::stateOf(const QString& strCam) const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 持锁读记录表
    const auto it = m_mapEntries.find(strCam);  // 20261031 ZJH 按名字找记录
    return it == m_mapEntries.end() ? CameraLink::Connected : it->second.state;   // 未登记的名字：视同"没问题"，同 Watchdog::stateOf 的既有惯例
}

// 20261031 ZJH 查本轮掉线已重试的次数，未登记为 0
int CameraSupervisor::attemptsOf(const QString& strCam) const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 持锁读记录表
    const auto it = m_mapEntries.find(strCam);  // 20261031 ZJH 按名字找记录
    return it == m_mapEntries.end() ? 0 : it->second.nAttempt;  // 20261031 ZJH 未登记为 0
}

// 20261031 ZJH 查累计重连成功的次数，未登记为 0
int CameraSupervisor::reconnectsOf(const QString& strCam) const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 持锁读记录表
    const auto it = m_mapEntries.find(strCam);  // 20261031 ZJH 按名字找记录
    return it == m_mapEntries.end() ? 0 : it->second.nReconnects;  // 20261031 ZJH 未登记为 0
}

// 20261031 ZJH 第 nAttempt 次重试前要等的毫秒数：逐次翻倍，封顶 10 s
qint64 CameraSupervisor::backoffMs(int nAttempt) {
    // 20260905 ZJH 退避表（brief 定案）：1→1000, 2→2000, 3→4000, 4→8000, ≥5 封顶 10000；<=1（含 0/负数，防御性）按第 1 次算
    if (nAttempt <= 1) return 1000;
    if (nAttempt == 2) return 2000;  // 20261031 ZJH 第 2 次等 2 s
    if (nAttempt == 3) return 4000;  // 20261031 ZJH 第 3 次等 4 s
    if (nAttempt == 4) return 8000;  // 20261031 ZJH 第 4 次等 8 s
    return 10000;                    // 20261031 ZJH 第 5 次起封顶 10 s
}

// 20261031 ZJH 用例用：让这台相机下一次巡检就到点重试
void CameraSupervisor::forceDueForTests(const QString& strCam) {
    // 20260905 ZJH 测试用：把「下次重试时刻」拨到过去，下一次 checkNow()/巡检立刻当作到点处理，用例不用真等 1~10 s 的退避
    QMutexLocker lock(&m_mutex);
    const auto it = m_mapEntries.find(strCam);  // 20261031 ZJH 按名字找记录
    if (it != m_mapEntries.end()) it->second.nNextTryUs = 0;  // 20261031 ZJH 下次重试时刻拨到 0，必然已到点
}

// 20261031 ZJH 用例用：改写这台相机的起流时刻
void CameraSupervisor::seedStartedGrabForTests(const QString& strCam, qint64 nUs) {
    // 20260905 ZJH 评审修复轮 1（I1）：测试用，见 .h 声明处注释——add() 现在会自动播种成调用那一刻的 now()，
    // 需要模拟"起流已久、只是最近才没帧"的场景时用这个把它拨到足够早的过去
    QMutexLocker lock(&m_mutex);
    const auto it = m_mapEntries.find(strCam);  // 20261031 ZJH 按名字找记录
    if (it != m_mapEntries.end()) it->second.nStartedGrabUs = nUs;  // 20261031 ZJH 改成用例给的时刻
}

// 20261031 ZJH 判一台相机：连着时判掉线，重连中到点就锁外调一次重启，再落盘结果并回调状态
void CameraSupervisor::checkOne(const QString& strName, qint64 nNowUs, bool* pRoundBudgetUsed) {
    // ============ 第一段：锁内判据 + 状态迁移；Reconnecting 分支只判"到点没到点"，到点则占位 nAttempt ============
    bool bJustWentDown = false;                    // 本次 tick 触发了 Connected → Reconnecting
    bool bAttemptDue = false;                       // 本次 tick 该调一次 fnRestart 了
    std::function<bool(QString*)> fnRestart;        // 锁外要调的重启函数，锁内拷出来
    int  nAttemptForCall = 0;                        // 本次尝试是第几次（用于日志与失败时算下一档退避）
    int  nReconnectsSnapshot = 0;                    // 状态迁移那一刻的累计重连数，供回调带出去
    {
        QMutexLocker lock(&m_mutex);            // 20261031 ZJH 第一段整段持锁
        const auto it = m_mapEntries.find(strName);  // 20261031 ZJH 按名字找记录
        if (it == m_mapEntries.end()) return;   // 防御：目前 add() 之后没有删除接口，理论到不了，纯粹兜底不崩
        Entry& e = it->second;                  // 20261031 ZJH 这台相机的监视记录

        if (e.state == CameraLink::Connected) {  // 20261031 ZJH 当前连着：判要不要转入重连
            // 20260905 ZJH 判据（S2 设计 §5.4 / 任务约束）：!isConnected() 为真，或者（仅连续模式）无帧时长超限。
            // nRef 取「最近一帧时刻」与「起流时刻」两者较大值——刚 start/重启后还没出过帧时（fnLastFrameUs()==0）
            // 用起流时刻兜底，避免起步空窗期被误判掉线。
            // 20260905 ZJH S2-b Task 6 收尾改写：add() 现在无条件把 nStartedGrabUs 播种成调用那一刻的 now()
            // （见 add() 实现），"两者都是 0"（刚 add()、从没连过）这个情形评审修复轮 1（I1）之后已经不可达——
            // nRef>0 这个 guard 因此只剩防御意义（万一未来 add() 的播种逻辑被改掉，也不会让判据整体失效）
            const qint64 nLastFrame = e.cam.fnLastFrameUs ? e.cam.fnLastFrameUs() : 0;
            const qint64 nRef = std::max(nLastFrame, e.nStartedGrabUs);  // 20261031 ZJH 无帧时长的起算点
            const bool bConnected = e.cam.fnIsConnected && e.cam.fnIsConnected();  // 20261031 ZJH 相机自报连着（没装回调按没连算）
            // 20261031 ZJH 只在连续模式判：距起算点的无帧时长超过上限
            const bool bSilent = e.cam.nSilenceLimitUs > 0 && nRef > 0 && (nNowUs - nRef) > e.cam.nSilenceLimitUs;
            const bool bDown = !bConnected || bSilent;                   // 20261031 ZJH 两条判据任一成立即判掉线
            if (bDown) {  // 20261031 ZJH 判定掉线：转入重连
                e.state = CameraLink::Reconnecting;                      // 20261031 ZJH 状态改为重连中
                e.nAttempt = 0;  // 20261031 ZJH 本轮还没重试过
                e.nNextTryUs = nNowUs + backoffMs(1) * 1000;             // 20261031 ZJH 第 1 次重试排在 1 s 之后
                bJustWentDown = true;  // 20261031 ZJH 锁外要记日志并回调
                nReconnectsSnapshot = e.nReconnects;                     // 20261031 ZJH 回调要带的累计重连数
            }
            // bDown 为假：仍是 Connected，本次 tick 什么都不做
        } else {
            // Reconnecting：只看退避时钟到没到，到点才占一次 nAttempt 并把 fnRestart 带到锁外去调——
            // 这一个 tick 只做"判定掉线"或"到点重试"二选一，不会在同一个 tick 里做完两件事（转 Reconnecting
            // 那一刻 nNextTryUs 已经设到未来，下面 nNowUs>=e.nNextTryUs 天然为假）。
            // 20260905 ZJH 评审修复轮 1（C1）：额外加两条门槛——本轮的重启名额（*pRoundBudgetUsed）没被占用，
            // 且没有正在停止（m_bAborting）。任何一条不满足都不占用名额、不 ++nAttempt、不调 fnRestart，
            // 这台相机原样留到下一轮（nNextTryUs 不变，下一轮仍然判定"到点"，不会因为这次被跳过而错过重试）
            if (nNowUs >= e.nNextTryUs && !*pRoundBudgetUsed && !m_bAborting.load(std::memory_order_relaxed)) {
                ++e.nAttempt;  // 20261031 ZJH 占一次重试序号
                bAttemptDue = true;  // 20261031 ZJH 锁外要调一次重启
                fnRestart = e.cam.fnRestart;  // 20261031 ZJH 拷出重启函数，锁外调
                nAttemptForCall = e.nAttempt;  // 20261031 ZJH 这次是第几次重试
                *pRoundBudgetUsed = true;      // 20261031 ZJH 占掉本轮唯一的重启名额
            }
        }
    }

    if (bJustWentDown) {  // 20261031 ZJH 刚判定掉线
        // 20261031 ZJH 记警告：判定掉线，以及第 1 次重试前要等多久
        QZ_LOGW("CameraSupervisor", QStringLiteral("相机 %1 判定掉线，进入重连（%2 ms 后第 1 次重试）").arg(strName).arg(backoffMs(1)));
        // 20261031 ZJH 回调：转入重连，尚未重试
        if (m_fnState) m_fnState(strName, CameraLink::Reconnecting, 0, nReconnectsSnapshot, QCoreApplication::translate("CameraSupervisor", "判定掉线"));
        return;                 // 20261031 ZJH 本次只做判定，到点再重试
    }
    if (!bAttemptDue) return;   // Reconnecting 但还没到点，或者到点了但本轮名额已用/正在停止：这个 tick 什么都不做

    // 20260905 ZJH 评审修复轮 1（C1）：调 fnRestart 前最后再查一次 m_bAborting——上面判定"这次该重启"跟真正
    // 调用之间隔着解锁，stop() 可能恰好在这个窄窗口里被调用；这里直接放弃这次重启并返回，不再往下走。
    // nAttempt 已经在上面 ++ 过、名额也已经标记用掉，这里不回滚——本类即将随 stop() 一起被停用/重建
    // （SolutionAssembler::attachSupervisor() 每次 startAll 都新建一个），不需要为这个即将销毁的实例保真
    if (m_bAborting.load(std::memory_order_relaxed)) return;

    // ============ 第二段：锁外调 fnRestart——它会拿装配器的相机控制锁，可能耗时数秒，绝不能持 m_mutex ============
    QString strErr;
    const bool bOk = fnRestart ? fnRestart(&strErr) : false;  // 20261031 ZJH 锁外调重启，没装回调按失败算
    // 20260905 ZJH 用重启结束后重新采的时刻，不用进入本函数时的 nNowUs：fnRestart 可能耗时数秒，
    // 无论是成功后的"起流时刻"还是失败后下一档退避的起点，都该从"重启这件事真正做完"算起——
    // 用调用前的旧 nNowUs 会让慢重启偷走下一轮退避窗口，极端情况下下一次判据前脚就又到点，等于没有退避
    const qint64 nDoneUs = foundation::nowUs();

    // ============ 第三段：锁内落盘结果 ============
    int nAttemptAfter = nAttemptForCall;
    int nReconnectsAfter = 0;  // 20261031 ZJH 落盘后的累计重连数，回调要带
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 第三段持锁落盘
        const auto it = m_mapEntries.find(strName);  // 20261031 ZJH 重新按名字找记录
        if (it == m_mapEntries.end()) return;        // 20261031 ZJH 防御：找不到就不落盘
        Entry& e = it->second;                       // 20261031 ZJH 这台相机的监视记录
        if (bOk) {  // 20261031 ZJH 重启成功：回到连着
            e.state = CameraLink::Connected;         // 20261031 ZJH 状态改为连着
            e.nAttempt = 0;  // 20261031 ZJH 重试次数清零
            ++e.nReconnects;  // 20261031 ZJH 累计重连成功加一
            e.nStartedGrabUs = nDoneUs;              // 20261031 ZJH 起流时刻记为重启做完那一刻，无帧判据从这里起算
            nAttemptAfter = 0;                       // 20261031 ZJH 回调带的重试次数为 0
        } else {              // 20261031 ZJH 重启失败：排下一档退避
            // 失败：nAttempt 保持本次已经 ++ 过的值，下一档退避按"下一次尝试的序号"（当前值+1）算
            e.nNextTryUs = nDoneUs + backoffMs(e.nAttempt + 1) * 1000;
            nAttemptAfter = e.nAttempt;  // 20261031 ZJH 回调带已重试的次数
        }
        nReconnectsAfter = e.nReconnects;  // 20261031 ZJH 回调带累计重连数
    }

    // ============ 第四段：锁外日志 + 状态回调（回调期间绝不持 m_mutex，接收方可能转发/做别的事） ============
    if (bOk) {
        // 20261031 ZJH 记信息日志：第几次重连成功
        QZ_LOGI("CameraSupervisor", QStringLiteral("相机 %1 第 %2 次重连成功").arg(strName).arg(nAttemptForCall));
        if (m_fnState) m_fnState(strName, CameraLink::Connected, 0, nReconnectsAfter, QString());  // 20261031 ZJH 回调：回到连着
    } else {  // 20261031 ZJH 重启失败
        // 20260905 ZJH 失败走节流：长时间掉线的相机会一直重试（退避封顶 10 s 后每 10 s 一次），
        // 不节流的话，一条一直连不上的相机能在几小时里刷出几百条一模一样的 Warn。键=相机名，
        // 状态码固定传 0——同一相机的"重连失败"只算一种状态，重复出现时按时间窗合并，略过数带进文案
        int nSuppressed = 0;
        if (m_logThrottle.shouldLog(strName, 0, nDoneUs, &nSuppressed)) {  // 20261031 ZJH 节流：到了该记的时候才记
            // 20261031 ZJH 记警告：第几次重连失败、原因，以及期间略过的条数
            QZ_LOGW("CameraSupervisor", QStringLiteral("相机 %1 第 %2 次重连失败：%3（期间略过 %4 条同类日志）")
                        .arg(strName).arg(nAttemptForCall).arg(strErr).arg(nSuppressed));
        }
        // 20261031 ZJH 回调：仍在重连，带已试次数与失败原因
        if (m_fnState) m_fnState(strName, CameraLink::Reconnecting, nAttemptAfter, nReconnectsAfter, strErr);
    }
}

}
