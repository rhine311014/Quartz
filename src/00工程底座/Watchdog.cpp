#include "Watchdog.h"
#include "Clock.h"
#include "CrashGuard.h"
#include "Logger.h"
#include <chrono>
#include <exception>

namespace quartz::foundation {

// 20261031 ZJH 进程内唯一的看门狗
Watchdog& Watchdog::instance() {
    // 20260902 ZJH 故意泄漏、永不析构（终审 I4）：与 Logger 同理，函数内静态的析构顺序由首次调用决定，
    // 而崩溃处理器要读看门狗快照，它最可能在静态析构期触发。不析构就没有「读到已析构对象」这一说；
    // 巡检线程请用 shutdownFoundation() 显式停
    static Watchdog* s_pDog = new Watchdog;
    return *s_pDog;  // 20261031 ZJH 返回那份永不析构的实例
}

Watchdog::~Watchdog() { stop(); }  // 20261031 ZJH 析构先停巡检（单例故意泄漏，实际不会走到）

// 20261031 ZJH 状态的名字，日志与遗言用
const char* Watchdog::stateName(State s) {
    // 20261031 ZJH 按状态取名字
    switch (s) {
    case State::Ok:    return "Ok";  // 20261031 ZJH 正常
    case State::Warn:  return "Warn";  // 20261031 ZJH 沉默超 3 倍周期
    case State::Alarm: return "Alarm";  // 20261031 ZJH 沉默超 10 倍周期
    }
    return "?";                        // 20261031 ZJH 认不得的值
}

// 20261031 ZJH 登记一条线程及其期望周期，重复登记会覆盖周期并复位为 Ok
void Watchdog::registerWorker(const QString& strName, int nPeriodMs) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与巡检、心跳互斥
    // 20261031 ZJH 周期至少 1 ms，登记那一刻算第一次心跳
    m_mapWorkers[strName] = Info{ nPeriodMs < 1 ? 1 : nPeriodMs, nowUs(), State::Ok };
}

// 20261031 ZJH 注销一条线程，没登记过的忽略
void Watchdog::unregisterWorker(const QString& strName) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与巡检、心跳互斥
    m_mapWorkers.erase(strName);    // 20261031 ZJH 从登记表摘掉
}

// 20261031 ZJH 报一次心跳：从 Warn 或 Alarm 回来时记日志并回调 Ok
namespace {
thread_local QString t_strCurrentWorker;   // 20261106 ZJH 现场简化 P4：本线程登记的工作名（空 = 不是登记过的工作线程）
}

// 20261106 ZJH 现场简化 P4：记下本线程的工作名（见头文件）
void Watchdog::setCurrentThreadWorker(const QString& strName) { t_strCurrentWorker = strName; }

// 20261106 ZJH 现场简化 P4：本线程的工作名（见头文件）
QString Watchdog::currentThreadWorker() { return t_strCurrentWorker; }

// 20261106 ZJH 现场简化 P4：按本线程的工作名喂一下（没记名字：什么都不做）
void Watchdog::beatCurrentThread() {
    if (t_strCurrentWorker.isEmpty()) return;   // 20261106 ZJH 不是登记过的工作线程
    beat(t_strCurrentWorker);                   // 20261106 ZJH 同普通心跳（没登记的名字照旧忽略）
}

void Watchdog::beat(const QString& strName) {
    Callback cb;  // 20261031 ZJH 锁内拷出的回调，锁外调
    State oldState = State::Ok;  // 20261031 ZJH 恢复之前的状态，日志用
    bool bRecovered = false;     // 20261031 ZJH 这次心跳是不是从异常状态恢复
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 只在查改登记表时持锁
        auto it = m_mapWorkers.find(strName);  // 20261031 ZJH 按名字找登记项
        if (it == m_mapWorkers.end()) return;  // 20261031 ZJH 没登记：忽略
        it->second.nLastBeatUs = nowUs();      // 20261031 ZJH 记下心跳时刻
        if (it->second.state != State::Ok) {   // 20260902 ZJH 只有从 Warn/Alarm 回来才算状态变化，正常心跳不打日志
            oldState = it->second.state;       // 20261031 ZJH 记下恢复前的状态
            it->second.state = State::Ok;      // 20261031 ZJH 回到正常
            bRecovered = true;                 // 20261031 ZJH 标记恢复，锁外打日志与回调
            cb = m_callback;                   // 20261031 ZJH 拷一份回调，锁外调
        }
    }
    // 20261031 ZJH 从异常状态恢复：打一条日志并回调
    if (bRecovered) {
        // 20261031 ZJH 日志带上恢复前的状态
        QZ_LOGI("Watchdog", QStringLiteral("%1 恢复心跳（之前 %2）").arg(strName, QLatin1String(stateName(oldState))));
        if (cb) cb(strName, State::Ok, 0);   // 20260902 ZJH 锁外回调：回调若碰界面或日志都不会撞锁
    }
}

// 20261031 ZJH 巡检一次：按沉默时长升级状态，变化的逐条打日志并回调
void Watchdog::checkNow() {
    struct Change { QString strName; State state; qint64 nSilentMs; };  // 20261031 ZJH 一次状态变化：线程名、新状态、沉默毫秒
    QVector<Change> vecChanges;  // 20261031 ZJH 本轮的全部状态变化
    Callback cb;                 // 20261031 ZJH 锁内拷出的回调，锁外调
    const qint64 nNow = nowUs();  // 20261031 ZJH 本轮统一用同一个此刻
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 只在扫登记表时持锁
        cb = m_callback;                // 20261031 ZJH 拷一份回调
        // 20261031 ZJH 逐条线程算沉默时长，判该处于哪一级
        for (auto& [strName, info] : m_mapWorkers) {
            const qint64 nSilentMs = (nNow - info.nLastBeatUs) / 1000;  // 20261031 ZJH 沉默了多少毫秒
            State want = State::Ok;     // 20261031 ZJH 按沉默时长算出的状态
            if (nSilentMs > 10LL * info.nPeriodMs)     want = State::Alarm;  // 20261031 ZJH 超过 10 倍周期：Alarm
            else if (nSilentMs > 3LL * info.nPeriodMs) want = State::Warn;   // 20261031 ZJH 超过 3 倍周期：Warn
            // 20260902 ZJH 只升不降：巡检看到的沉默时间只会变长，降级只由 beat() 做
            if (static_cast<int>(want) > static_cast<int>(info.state)) {
                info.state = want;  // 20261031 ZJH 升级状态
                vecChanges.push_back({strName, want, nSilentMs});  // 20261031 ZJH 记下这次变化，锁外再处理
            }
        }
    }
    // 20261031 ZJH 锁外逐条处理状态变化：打日志、回调
    for (const Change& c : vecChanges) {
        // 20261031 ZJH Warn 记一条警告日志
        if (c.state == State::Warn) QZ_LOGW("Watchdog", QStringLiteral("%1 已沉默 %2 ms（Warn）").arg(c.strName).arg(c.nSilentMs));
        // 20261031 ZJH 否则是 Alarm：记一条错误日志
        else                        QZ_LOGE("Watchdog", QStringLiteral("%1 已沉默 %2 ms（Alarm）").arg(c.strName).arg(c.nSilentMs));
        // 20260902 ZJH 顶层兜底（设计文档 §2 原则 7）：cb 是外部代码（界面、上位机通知），它抛出的异常会顺着
        // 巡检线程一路穿到 std::terminate，整个进程陪葬。就地兜住只记一条错误，别的 worker 的报警照常发；
        // catch 里绝不能再调 cb：坏回调会被调用两次，第二次八成还是同样的异常
        if (cb) {
            try { cb(c.strName, c.state, c.nSilentMs); }  // 20261031 ZJH 调外部回调（界面、上位机通知）
            // 20261031 ZJH 标准异常：记一条错误，接着处理下一条
            catch (const std::exception& ex) { QZ_LOGE("Watchdog", QStringLiteral("%1 的状态回调抛异常：%2").arg(c.strName, QString::fromUtf8(ex.what()))); }
            // 20261031 ZJH 非标准异常：同样只记一条错误
            catch (...)                      { QZ_LOGE("Watchdog", QStringLiteral("%1 的状态回调抛出非标准异常").arg(c.strName)); }
        }
    }
}

// 20261031 ZJH 起巡检线程，nCheckIntervalMs 是巡检间隔，已在跑返回假
bool Watchdog::start(int nCheckIntervalMs) {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 start 时无锁的「先查再改」两边都能过检查，第二次给还在跑的 std::thread 赋值会直接 terminate
    if (m_bRunning.load()) return false;  // 20261031 ZJH 已在跑：不重复起
    m_bStopRequested.store(false);        // 20261031 ZJH 清掉上次的退出请求
    m_bRunning.store(true);               // 20261031 ZJH 先标记在跑，再起线程
    // 20261031 ZJH 巡检间隔至少 1 ms
    m_thread = std::thread([this, nCheckIntervalMs] { monitorLoop(nCheckIntervalMs < 1 ? 1 : nCheckIntervalMs); });
    return true;  // 20261031 ZJH 起好了
}

// 20261031 ZJH 停巡检线程并等它退出
void Watchdog::stop() {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 stop 会对同一个 std::thread 各 join 一次，那是未定义行为；持锁 join 期间轮询线程只需要 m_mutex，不会等这把锁
    if (!m_bRunning.load()) return;    // 20261031 ZJH 没在跑：什么都不做
    m_bStopRequested.store(true);      // 20261031 ZJH 要求巡检线程退出
    if (m_thread.joinable()) m_thread.join();  // 20261031 ZJH 等巡检线程退出
    m_bRunning.store(false);                   // 20261031 ZJH 标记已停
}

bool Watchdog::isRunning() const { return m_bRunning.load(); }  // 20261031 ZJH 巡检线程在不在跑

// 20261031 ZJH 巡检线程：每隔 nIntervalMs 巡检一次，直到要求退出
void Watchdog::monitorLoop(int nIntervalMs) {
    // 20260902 ZJH MSVC 的 set_terminate 是每线程的：巡检线程自己装一次，它上面逃出去的异常才有 dump 与遗言（终审 C1）
    CrashGuard::installForCurrentThread();
    // 20261031 ZJH 没要求退出就一直巡检
    while (!m_bStopRequested.load()) {
        // 20260902 ZJH 顶层兜底（设计文档 §2 原则 7）：checkNow 里除了回调（已各自兜住）还有日志与容器分配，
        // 任何一处抛出来都不能让巡检线程死掉——线程一死看门狗就再也不报警，比报错更危险。记一条错误接着下一轮
        try {
            checkNow();  // 20261031 ZJH 按沉默时长升级各线程状态，变化的报日志与回调
        } catch (const std::exception& ex) {  // 20261031 ZJH 标准异常：记一条错误，接着下一轮
            // 20261031 ZJH 记一条错误，带上异常文本
            QZ_LOGE("Watchdog", QStringLiteral("巡检本轮异常：%1").arg(QString::fromUtf8(ex.what())));
        } catch (...) {  // 20261031 ZJH 非标准异常：同样只记一条错误
            QZ_LOGE("Watchdog", QStringLiteral("巡检本轮抛出非标准异常"));  // 20261031 ZJH 记一条错误
        }
        // 20260902 ZJH 分片睡：stop 最多等 10 ms 就能退出，不用等完整个巡检间隔
        int nLeft = nIntervalMs;  // 20261031 ZJH 这一轮还要睡的毫秒数
        // 20261031 ZJH 分片睡完整个间隔，中途要求退出就提前走
        while (nLeft > 0 && !m_bStopRequested.load()) {
            const int nStep = nLeft < 10 ? nLeft : 10;  // 20261031 ZJH 每片最多 10 ms
            std::this_thread::sleep_for(std::chrono::milliseconds(nStep));  // 20261031 ZJH 睡一片
            nLeft -= nStep;  // 20261031 ZJH 扣掉睡过的
        }
    }
}

// 20261031 ZJH 某条线程当前的状态，未登记返回 Ok
Watchdog::State Watchdog::stateOf(const QString& strName) const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与巡检、心跳互斥
    auto it = m_mapWorkers.find(strName);  // 20261031 ZJH 按名字找登记项
    return it == m_mapWorkers.end() ? State::Ok : it->second.state;  // 20261031 ZJH 没登记当 Ok，否则返回登记的状态
}

// 20261031 ZJH 全部登记线程的状态快照
QVector<Watchdog::WorkerStatus> Watchdog::snapshot() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁拷一份
    QVector<WorkerStatus> vec;      // 20261031 ZJH 快照结果
    // 20261031 ZJH 逐条拷出名字、周期、最后心跳、状态
    for (const auto& [strName, info] : m_mapWorkers) vec.push_back({strName, info.nPeriodMs, info.nLastBeatUs, info.state});
    return vec;                     // 20261031 ZJH 返回快照
}

// 20261031 ZJH 限时拿锁做快照，崩溃现场用，拿不到返回假
bool Watchdog::trySnapshot(QVector<WorkerStatus>& out, int nTimeoutMs) const {
    // 20260902 ZJH worker 可能在 beat() 里持锁时崩，崩溃线程再普通 lock 就自锁；限时拿不到就放弃
    if (!m_mutex.tryLock(nTimeoutMs)) return false;
    out.clear();  // 20261031 ZJH 清掉调用方的旧内容
    // 20261031 ZJH 逐条拷出名字、周期、最后心跳、状态
    for (const auto& [strName, info] : m_mapWorkers) out.push_back({strName, info.nPeriodMs, info.nLastBeatUs, info.state});
    m_mutex.unlock();  // 20261031 ZJH 手动拿的锁手动放
    return true;       // 20261031 ZJH 拿到了快照
}

// 20261031 ZJH 装状态变化回调，空 = 摘掉
void Watchdog::setCallback(Callback cb) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与巡检、心跳互斥
    m_callback = std::move(cb);     // 20261031 ZJH 换上新回调
}

// 20261031 ZJH 测试用：停巡检、清空登记表与回调
void Watchdog::resetForTests() {
    stop();  // 20261031 ZJH 先停巡检线程
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 再持锁清表
    m_mapWorkers.clear();           // 20261031 ZJH 清空登记表
    m_callback = nullptr;           // 20261031 ZJH 摘掉回调
}

}
