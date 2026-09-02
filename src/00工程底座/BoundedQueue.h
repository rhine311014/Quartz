#pragma once
#include <QtGlobal>
#include <QMutex>
#include <QWaitCondition>
#include <QDeadlineTimer>
#include <deque>
#include <functional>
#include <utility>

namespace quartz::foundation {

// 20260902 ZJH 满队列的三种处置。产线默认 DropOldest：旧帧对产线没意义，产品早走了；
// Block 只给离线批处理，用在采集线程上会把相机卡住
enum class DropPolicy { DropOldest, DropNewest, Block };

// 20260902 ZJH 六个统计量都要上屏（设计文档原则 2），所以一次拷出整包
struct QueueStats {
    quint64 nPushed    = 0;   // 累计推入
    quint64 nPopped    = 0;   // 累计取出
    quint64 nDropped   = 0;   // 满队列按策略丢弃
    quint64 nExpired   = 0;   // 超过帧龄上限被清除
    int     nPeak      = 0;   // 历史最大深度
    qint64  nLastAgeUs = 0;   // 最近一次取出时该项的年龄
};

// 20260902 ZJH 有界阻塞队列（设计文档 §4.1）：工位的帧队列。QMutex + QWaitCondition，
// 唤醒一律在锁外做，避免被唤醒的线程立刻撞锁
// 20260902 ZJH 析构前必须 stop() 并 join 所有生产者与消费者线程，否则析构中的 QMutex/QWaitCondition 下还有等待者，是未定义行为。
// 不可拷贝不可移动，放容器请用 std::unique_ptr 或 std::deque
template <typename T>
class BoundedQueue {
public:
    using AgeFn = std::function<qint64(const T&)>;

    BoundedQueue(int nCapacity, DropPolicy policy, qint64 nMaxAgeUs, AgeFn ageOf)
        : m_nCapacity(nCapacity < 1 ? 1 : nCapacity)
        , m_policy(policy)
        , m_nMaxAgeUs(nMaxAgeUs)
        , m_ageOf(std::move(ageOf)) {}

    BoundedQueue(const BoundedQueue&) = delete;
    BoundedQueue& operator=(const BoundedQueue&) = delete;

    bool push(T item) {
        QMutexLocker locker(&m_mutex);
        if (m_bStopped) return false;   // 20260902 ZJH 已关闭：所有策略的 push 一律拒绝且不计入丢弃，语义见 stop()
        expireLocked();                                        // 先清过期，再看满不满
        while (static_cast<int>(m_deque.size()) >= m_nCapacity) {
            if (m_policy == DropPolicy::DropOldest) {
                m_deque.pop_front();
                ++m_stats.nDropped;
            } else if (m_policy == DropPolicy::DropNewest) {
                ++m_stats.nDropped;
                return false;
            } else {                                           // Block
                if (m_bStopped) return false;
                m_condNotFull.wait(&m_mutex);
                if (m_bStopped) return false;
            }
        }
        m_deque.push_back(std::move(item));
        ++m_stats.nPushed;
        const int nSize = static_cast<int>(m_deque.size());
        if (nSize > m_stats.nPeak) m_stats.nPeak = nSize;
        locker.unlock();
        m_condNotEmpty.wakeOne();                              // 锁外唤醒
        return true;
    }

    // nTimeoutMs < 0 无限等；超时或 stop 返回 false
    bool pop(T& out, int nTimeoutMs) {
        const QDeadlineTimer deadline = nTimeoutMs < 0 ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(nTimeoutMs);   // 20260902 ZJH 负数表示无限等；QDeadlineTimer 是 Qt 6 的推荐重载，比 ULONG_MAX 语义直白
        QMutexLocker locker(&m_mutex);
        while (m_deque.empty() && !m_bStopped) {
            if (!m_condNotEmpty.wait(&m_mutex, deadline) && m_deque.empty()) return false;   // 20260902 ZJH 超时瞬间刚好来了帧就直接取走，不让调用方看到假超时
        }
        if (m_deque.empty()) return false;                     // 被 stop 唤醒且没东西
        out = std::move(m_deque.front());
        m_deque.pop_front();
        ++m_stats.nPopped;
        m_stats.nLastAgeUs = m_ageOf ? m_ageOf(out) : 0;
        locker.unlock();
        m_condNotFull.wakeOne();
        return true;
    }

    // 20260902 ZJH 关闭：唤醒所有等待者；此后 push 一律返回 false，pop 取完剩余项后返回 false（在途的帧不丢，停机时最后几件的判定不会消失）；restart() 重新打开
    void stop() {
        { QMutexLocker locker(&m_mutex); m_bStopped = true; }
        m_condNotEmpty.wakeAll();
        m_condNotFull.wakeAll();
    }
    void restart() { QMutexLocker locker(&m_mutex); m_bStopped = false; }
    // 20260902 ZJH 清掉的项按丢弃计数，让「推入 = 取出 + 丢弃 + 过期 + 在队」恒等，统计面板不会出现无法解释的缺口；
    // 腾出了位置就必须叫醒 Block 策略下卡在 push 的生产者，否则它只能等到 stop
    void clear() {
        {
            QMutexLocker locker(&m_mutex);
            m_stats.nDropped += static_cast<quint64>(m_deque.size());
            m_deque.clear();
        }
        m_condNotFull.wakeAll();
    }
    int  size() const { QMutexLocker locker(&m_mutex); return static_cast<int>(m_deque.size()); }
    QueueStats stats() const { QMutexLocker locker(&m_mutex); return m_stats; }

private:
    // 20260902 ZJH 从队头开始清：队头最老，一旦队头没过期后面的更不会过期
    void expireLocked() {
        if (m_nMaxAgeUs <= 0 || !m_ageOf) return;
        while (!m_deque.empty() && m_ageOf(m_deque.front()) > m_nMaxAgeUs) {
            m_deque.pop_front();
            ++m_stats.nExpired;
        }
    }

    const int         m_nCapacity;
    const DropPolicy  m_policy;
    const qint64      m_nMaxAgeUs;
    AgeFn             m_ageOf;
    std::deque<T>     m_deque;
    mutable QMutex    m_mutex;
    QWaitCondition    m_condNotEmpty;
    QWaitCondition    m_condNotFull;
    bool              m_bStopped = false;
    QueueStats        m_stats;
};

}
