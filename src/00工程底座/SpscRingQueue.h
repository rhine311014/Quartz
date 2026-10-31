#pragma once
#include <QtGlobal>
#include <atomic>
#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>

namespace quartz::foundation {

// 20260902 ZJH 向上取整到 2 的幂：让 index & mask 代替取模，每秒上万次 push/pop 时省一次除法
inline size_t roundUpPow2(size_t n) {
    constexpr size_t kMax = size_t{1} << (sizeof(size_t) * 8 - 1);   // 20260902 ZJH size_t 里最大的 2 的幂，再左移一次就归零死循环
    if (n > kMax) return kMax;  // 20261031 ZJH 超过最大的 2 的幂就钳住，防止死循环
    size_t p = 1;               // 20261031 ZJH 从 1 起逐次翻倍
    while (p < n) p <<= 1;      // 20261031 ZJH 翻倍到不小于 n 为止
    return p;                   // 20261031 ZJH 不小于 n 的最小 2 的幂
}

// 20260902 ZJH 单生产者单消费者无锁环形队列（设计文档 §4.2）。
// 只用在相机 SDK 回调线程到采集线程这一跳：回调必须在微秒级返回，不能碰锁。
// 读写计数器单调递增，取索引时才 & mask，所以全部槽位可用（write - read == capacity 即满）。
// 20260902 ZJH 不可拷贝不可移动
#ifdef _MSC_VER
#pragma warning(push)
// 20260902 ZJH 禁用 C4324：alignas(64) 对齐填充是故意的，用来避免读写索引的伪共享
#pragma warning(disable: 4324)
#endif
// 20261031 ZJH T 是槽位里放的元素类型（生产代码里是插件相机的原始帧 RawFrame，见 PluginCamera）
template <typename T>
class SpscRingQueue {
    // 20261031 ZJH 编译期挡住不满足要求的元素类型
    static_assert(std::is_default_constructible_v<T> && std::is_move_assignable_v<T>,
                  "SpscRingQueue<T> requires T default-constructible and move-assignable");   // 20260902 ZJH 槽位清空靠 T{}，取出靠移动赋值
public:
    // 20261031 ZJH 容量向上取整到 2 的幂，至少 2
    explicit SpscRingQueue(size_t nCapacity)
        : m_nCapacity(roundUpPow2(nCapacity < 2 ? 2 : nCapacity))
        , m_nMask(m_nCapacity - 1)
        , m_vecBuffer(m_nCapacity) {}

    SpscRingQueue(const SpscRingQueue&) = delete;  // 20261031 ZJH 禁止拷贝（也就不会隐式生成移动）
    SpscRingQueue& operator=(const SpscRingQueue&) = delete;  // 20261031 ZJH 禁止拷贝赋值

    // 生产者线程专用。满返回 false 并计一次丢弃，绝不阻塞：采集不能被处理拖住
    bool push(T item) {
        const size_t nWrite = m_nWrite.load(std::memory_order_relaxed);   // 自己写的，relaxed 够
        const size_t nRead  = m_nRead.load(std::memory_order_acquire);    // 看消费者进度，要 acquire
        // 20261031 ZJH 已满（写比读多出一整圈）：丢掉这一个
        if (nWrite - nRead >= m_nCapacity) {
            m_nDropped.fetch_add(1, std::memory_order_relaxed);           // 20261031 ZJH 计一次丢弃，统计用
            return false;  // 20261031 ZJH 满了，没放进去
        }
        m_vecBuffer[nWrite & m_nMask] = std::move(item);                  // 20261031 ZJH 移进写指针对应的槽位
        m_nWrite.store(nWrite + 1, std::memory_order_release);            // 先写数据再发布索引
        return true;  // 20261031 ZJH 放进去了
    }

    // 消费者线程专用。空返回 false，绝不阻塞：等不等由上层决定
    bool pop(T& out) {
        const size_t nRead  = m_nRead.load(std::memory_order_relaxed);    // 20261031 ZJH 自己写的读指针，relaxed 够
        const size_t nWrite = m_nWrite.load(std::memory_order_acquire);   // 与生产者的 release 配对
        if (nRead == nWrite) return false;  // 20261031 ZJH 读写指针相等 = 空
        T& slot = m_vecBuffer[nRead & m_nMask];  // 20261031 ZJH 读指针对应的槽位
        out = std::move(slot);                   // 20261031 ZJH 移给调用方
        slot = T{};                                                       // 清槽：shared_ptr 立即归零，不拖延释放
        m_nRead.store(nRead + 1, std::memory_order_release);              // 20261031 ZJH 发布读进度：生产者据此判满，槽位可以复用
        return true;  // 20261031 ZJH 取到了一个
    }

    size_t  capacity() const { return m_nCapacity; }  // 20261031 ZJH 实际容量（已取整到 2 的幂）
    // 20260902 ZJH 只供统计显示的近似值。两次原子读不是同一瞬间的快照：先读 read 再读 write 保证差值不为负
    //（写指针任何时刻不小于读指针且只增不减），但两次读之间若消费者取走又生产者补上，差值会超过容量，所以再钳到容量。
    // 想要精确值就得让两端共享一个计数器，那会把两条缓存行绑在一起，违背 SPSC 各跑各的初衷
    size_t  size() const {
        const size_t nRead  = m_nRead.load(std::memory_order_acquire);  // 20261031 ZJH 先读读指针
        const size_t nWrite = m_nWrite.load(std::memory_order_acquire);  // 20261031 ZJH 再读写指针，保证差值不为负
        const size_t nDiff  = nWrite - nRead;  // 20261031 ZJH 两端此刻的差
        return nDiff > m_nCapacity ? m_nCapacity : nDiff;                // 20261031 ZJH 钳到容量以内
    }
    quint64 droppedCount() const { return m_nDropped.load(std::memory_order_relaxed); }  // 20261031 ZJH 队列满被丢掉的累计次数

private:
    const size_t   m_nCapacity;  // 20261031 ZJH 实际容量，2 的幂
    const size_t   m_nMask;      // 20261031 ZJH 容量减 1，按位与代替取模
    std::vector<T> m_vecBuffer;  // 20261031 ZJH 环形缓冲的槽位
    // 20260902 ZJH 三个原子量各占一条 64 字节缓存行：读写索引挨在一起会互相把对方的缓存行打失效（伪共享）
    alignas(64) std::atomic<size_t>  m_nWrite{0};  // 20261031 ZJH 写指针：只有生产者写
    alignas(64) std::atomic<size_t>  m_nRead{0};   // 20261031 ZJH 读指针：只有消费者写
    alignas(64) std::atomic<quint64> m_nDropped{0};  // 20261031 ZJH 丢弃计数：只有生产者写
};
#ifdef _MSC_VER  // 20261031 ZJH MSVC：恢复上面压栈的告警设置
#pragma warning(pop)
#endif

}
