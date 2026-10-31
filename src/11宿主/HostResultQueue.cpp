// 20260913 ZJH 结果队列的实现。全部方法自己加锁——push 在**工位线程**上被调，
// 其余在上位机线程上被调，两边随时并发。
#include "HostResultQueue.h"

namespace quartz::host {

// 20261031 ZJH 构造函数：设定待取与已取未放两段各自的容量上限
HostResultQueue::HostResultQueue(int nCapacity)
    // 20260913 ZJH 容量下限 1：传 0 或负数会让队列永远是空的，而调用方多半只是没配。
    // 悄悄退化成「什么都拿不到」比钳到 1 难查得多
    : m_nCapacity(nCapacity < 1 ? 1 : nCapacity) {}

// 20261031 ZJH 入队一条运行结果（在工位线程上调用）：分配 run_id，待取段超限就丢最旧。返回新 run_id
long long HostResultQueue::push(const vision::RunRecord& rec) {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁，与上位机线程的取 / 放互斥
    Entry e;          // 20261031 ZJH 新建一条队列项
    e.nRunId = m_nNextRunId++;                  // 20261031 ZJH 分配 run_id 并让计数器自增（从 1 起严格递增）
    e.record = rec;   // 20260913 ZJH 值拷贝：pFrame / pDisplay 是 shared_ptr，这一拷就钉住了帧池块
    m_pending.push_back(std::move(e));          // 20261031 ZJH 追加到待取段队尾
    // 20260913 ZJH 丢最旧。用 while 不用 if：容量是构造时定死的，理论上一次只会超一条，
    // 但 while 让这段对「将来有人把容量做成可动态调小」也成立
    while (static_cast<int>(m_pending.size()) > m_nCapacity) {
        m_pending.pop_front();  // 20261031 ZJH 丢掉待取段里最旧的一条
        ++m_nDropped;           // 20261031 ZJH 累计被挤掉的条数加一
    }
    return m_pending.empty() ? 0 : m_pending.back().nRunId;  // 20261031 ZJH 返回刚入队这条的 run_id（待取段为空时回 0）
}

// 20261031 ZJH 取走待取段队首并搬进已取未放段。取到返回真，待取段为空返回假
bool HostResultQueue::popFront(Entry* pOut) {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁，与 push 和 release 互斥
    if (m_pending.empty()) return false;        // 20261031 ZJH 待取段为空：没有可取，返回假
    Entry e = std::move(m_pending.front());     // 20261031 ZJH 移动取出队首这一条
    m_pending.pop_front();                      // 20261031 ZJH 把已搬走的队首从待取段弹掉
    // 20260913 ZJH 已取未放这一段同样要限长，理由见头文件：只限前一段的话，
    // 上位机一直 poll 却从不 release 照样能把帧池吃光
    while (static_cast<int>(m_live.size()) >= m_nCapacity) {
        m_live.erase(m_live.begin());   // map 按 run_id 升序，begin() 就是最旧的
        ++m_nDropped;                   // 20261031 ZJH 被挤掉的已取项也计入丢弃数
    }
    if (pOut) *pOut = e;                // 20261031 ZJH 调用方要的话，拷一份给它
    m_live.emplace(e.nRunId, std::move(e));  // 20261031 ZJH 登记进已取未放表，等上位机 release
    return true;                        // 20261031 ZJH 取到了，返回真
}

// 20261031 ZJH 放掉一条已取未放的结果，它钉着的帧随记录一起放开
void HostResultQueue::release(long long nRunId) {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁，与 push 和 popFront 互斥
    m_live.erase(nRunId);                       // 20261031 ZJH 按 run_id 删除，没有这一条也无妨
}

// 20261031 ZJH 给已取未放的某条补上烧好的显示图。找不到（已被放掉）返回假
bool HostResultQueue::setDisplay(long long nRunId, std::shared_ptr<const QImage> pImage) {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁，与其他操作互斥
    auto                        it = m_live.find(nRunId);  // 20261031 ZJH 在已取未放表里找这一条
    if (it == m_live.end()) return false;                  // 20261031 ZJH 找不到（可能已被放掉）：不写，返回假
    it->second.pDisplay = std::move(pImage);               // 20261031 ZJH 挂上显示图缓存，之后再要图直接复用
    return true;  // 20261031 ZJH 补写成功，返回真
}

// 20261031 ZJH 待取段当前条数
int HostResultQueue::pendingCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁（锁是「mutable」的，const 方法也能加）
    return static_cast<int>(m_pending.size());  // 20261031 ZJH 返回待取段条数
}

// 20261031 ZJH 已取未放段当前条数
int HostResultQueue::liveCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁（锁是「mutable」的，const 方法也能加）
    return static_cast<int>(m_live.size());     // 20261031 ZJH 返回已取未放段条数
}

// 20261031 ZJH 累计被挤掉的条数，给现场看的指标
long long HostResultQueue::droppedCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁（锁是「mutable」的，const 方法也能加）
    return m_nDropped;  // 20261031 ZJH 返回累计被挤掉的条数
}

// 20261031 ZJH 清空两段队列，让它们钉着的帧池块先放回。丢弃计数不清
void HostResultQueue::clear() {
    std::lock_guard<std::mutex> lock(m_mutex);  // 20261031 ZJH 持锁，与其他操作互斥
    m_pending.clear();  // 20261031 ZJH 清空待取段
    m_live.clear();     // 20261031 ZJH 清空已取未放段
    // 20260913 ZJH 计数器**不清**：它记的是这一趟跑下来上位机漏掉多少条，
    // 停机清空不该把这个事实抹掉（与 CommMonitor::clear 同一口径）
}

}   // namespace quartz::host
