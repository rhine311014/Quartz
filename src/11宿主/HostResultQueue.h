#pragma once
// 20260913 ZJH 定长结果队列。每条持一份 RunRecord 的**值拷贝**，而 RunRecord 里有 pFrame——
// 那是一个 shared_ptr，拷一份就**钉住一块帧池块**，而帧池是定长的
// （架构线 HC1 的 poolBlocksFor 是唯一口径）。
//
// 【为什么定长丢最旧】上位机可能慢、可能忘了 release、可能干脆崩了。不设上限的话，
// 这个队列会把帧池吃干净，采集侧再也借不到块——**视觉软件因为上位机不读结果而停产**，
// 这是绝不能有的耦合。丢最旧的代价只是丢结果，而结果本来就是「拉不走就过时」的东西。
//
// 【两段容量】待取队列与已取未放队列**各自**限 nCapacity，所以最坏钉住 2 × nCapacity 块。
// 这个数必须记进帧池预算——两段都限是有意的：只限前一段的话，上位机一直 poll 却从不
// release，照样能把池吃光，那就等于没限。
#include "RunRecord.h"
#include <QImage>
#include <deque>
#include <map>
#include <memory>
#include <mutex>

namespace quartz::host {

class HostResultQueue {
public:
    struct Entry {
        long long                     nRunId = 0;
        quartz::vision::RunRecord     record;     // 值拷贝（含检查项与帧）
        std::shared_ptr<const QImage> pDisplay;   // 烧过才有，见 Task 5
    };

    explicit HostResultQueue(int nCapacity = 4);

    // 20260913 ZJH **在工位线程上调用**（SolutionAssembler::setPublisher 的回调里）。
    // 只做入队，绝不烧图、绝不拷像素——那会拖慢工位线程，产线节拍就是被它决定的。
    // 返回新的 run_id（从 1 开始，严格递增；0 永远不是合法 run_id）
    long long push(const quartz::vision::RunRecord& rec);

    // 20260913 ZJH 取走队首搬进「已取未放」。取不到返回 false
    bool popFront(Entry* pOut);

    // 20260913 ZJH 在「已取未放」里找。返回的指针只在**持锁期间**有效，
    // 所以别把它交出这个类——用 withEntry 更安全
    template <class Fn>
    bool withEntry(long long nRunId, Fn&& fn) {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto                        it = m_live.find(nRunId);
        if (it == m_live.end()) return false;
        fn(it->second);
        return true;
    }

    void release(long long nRunId);

    // 20260913 ZJH 给「已取未放」里的那条补上烧好的显示图（Task 5）。找不到返回 false
    bool setDisplay(long long nRunId, std::shared_ptr<const QImage> pImage);

    int  pendingCount() const;
    int  liveCount() const;
    int  capacity() const { return m_nCapacity; }
    // 20260913 ZJH 被挤掉的条数。上位机拉得太慢时这个数会涨，是**给现场看的指标**，
    // 不是内部调试量：它涨说明上位机没跟上，而不是视觉侧出了问题
    long long droppedCount() const;

    // 20260913 ZJH 停机时清空：帧池块必须在相机与池之前放掉
    void clear();

private:
    mutable std::mutex           m_mutex;
    const int                    m_nCapacity;
    long long                    m_nNextRunId = 1;
    long long                    m_nDropped   = 0;
    std::deque<Entry>            m_pending;   // 未被 poll 走的
    std::map<long long, Entry>   m_live;      // 已 poll、未 release 的
};

}   // namespace quartz::host
