// 20260913 ZJH 结果队列的实现。全部方法自己加锁——push 在**工位线程**上被调，
// 其余在上位机线程上被调，两边随时并发。
#include "HostResultQueue.h"

namespace quartz::host {

HostResultQueue::HostResultQueue(int nCapacity)
    // 20260913 ZJH 容量下限 1：传 0 或负数会让队列永远是空的，而调用方多半只是没配。
    // 悄悄退化成「什么都拿不到」比钳到 1 难查得多
    : m_nCapacity(nCapacity < 1 ? 1 : nCapacity) {}

long long HostResultQueue::push(const vision::RunRecord& rec) {
    std::lock_guard<std::mutex> lock(m_mutex);
    Entry e;
    e.nRunId = m_nNextRunId++;
    e.record = rec;   // 20260913 ZJH 值拷贝：pFrame / pDisplay 是 shared_ptr，这一拷就钉住了帧池块
    m_pending.push_back(std::move(e));
    // 20260913 ZJH 丢最旧。用 while 不用 if：容量是构造时定死的，理论上一次只会超一条，
    // 但 while 让这段对「将来有人把容量做成可动态调小」也成立
    while (static_cast<int>(m_pending.size()) > m_nCapacity) {
        m_pending.pop_front();
        ++m_nDropped;
    }
    return m_pending.empty() ? 0 : m_pending.back().nRunId;
}

bool HostResultQueue::popFront(Entry* pOut) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_pending.empty()) return false;
    Entry e = std::move(m_pending.front());
    m_pending.pop_front();
    // 20260913 ZJH 已取未放这一段同样要限长，理由见头文件：只限前一段的话，
    // 上位机一直 poll 却从不 release 照样能把帧池吃光
    while (static_cast<int>(m_live.size()) >= m_nCapacity) {
        m_live.erase(m_live.begin());   // map 按 run_id 升序，begin() 就是最旧的
        ++m_nDropped;
    }
    if (pOut) *pOut = e;
    m_live.emplace(e.nRunId, std::move(e));
    return true;
}

void HostResultQueue::release(long long nRunId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_live.erase(nRunId);
}

bool HostResultQueue::setDisplay(long long nRunId, std::shared_ptr<const QImage> pImage) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto                        it = m_live.find(nRunId);
    if (it == m_live.end()) return false;
    it->second.pDisplay = std::move(pImage);
    return true;
}

int HostResultQueue::pendingCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<int>(m_pending.size());
}

int HostResultQueue::liveCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<int>(m_live.size());
}

long long HostResultQueue::droppedCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_nDropped;
}

void HostResultQueue::clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_pending.clear();
    m_live.clear();
    // 20260913 ZJH 计数器**不清**：它记的是这一趟跑下来上位机漏掉多少条，
    // 停机清空不该把这个事实抹掉（与 CommMonitor::clear 同一口径）
}

}   // namespace quartz::host
