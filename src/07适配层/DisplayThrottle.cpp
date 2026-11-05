#include "DisplayThrottle.h"

namespace quartz::ui {

// 20261031 ZJH 构造：刷新周期最少 10 毫秒，给小了按 10 算
DisplayThrottle::DisplayThrottle(int nPeriodMs, QObject* pParent) : QObject(pParent), m_nPeriodMs(nPeriodMs < 10 ? 10 : nPeriodMs) {
    m_timer.setSingleShot(true);  // 20261031 ZJH 单次定时器：有新记录才开，到点刷一次就停
    connect(&m_timer, &QTimer::timeout, this, &DisplayThrottle::flush);  // 20261031 ZJH 到点把脏工位刷给界面
}

// 20261031 ZJH 收一条记录：累加计数、覆盖最新一条、标脏，定时器没在走就开
void DisplayThrottle::onRecord(const RecordView& view) {
    Slot& slot = m_mapSlots[view.strStation];  // 20261031 ZJH 这个工位的格子，第一次来时自动建
    StationCounters& c = slot.counters;        // 20261031 ZJH 就地改这个工位的计数
    ++c.nRuns;  // 20261031 ZJH 累计运行轮数
    // 20260903 ZJH 四个互斥桶（与 S0-b3 工位行一致）：没帧（软触发超时）优先于中止，中止优先于判定；判定用工位结果 bOk
    // 20261021 ZJH HC13-P3：漏检记录（硬触发丢帧，也没帧）不是超时——按 NG 计（PLC 按 NG 剔了它），另记漏检数
    if (view.bMissed) { ++c.nNotOk; ++c.nMissed; }
    else if (!view.bHasFrame) ++c.nTimeouts;  // 20261031 ZJH 没帧：软触发超时
    else if (view.bAborted) ++c.nAborted;     // 20261031 ZJH 被停止打断的一轮
    else if (view.bOk) ++c.nPass;             // 20261031 ZJH 工位结果合格
    else ++c.nNotOk;                   // 20261031 ZJH 有帧、没中止、判定不通过
    c.nDropped = view.nQueueDropped;   // 队列累计值，覆盖即最新
    c.nLastUs = view.nTotalUs;         // 20261031 ZJH 最近一轮的引擎耗时
    slot.latest = view;                // 20260903 ZJH 覆盖即释放上一条的帧与显示包
    m_setDirty.insert(view.strStation);  // 20261031 ZJH 标脏，下次刷新时发这个工位
    if (!m_timer.isActive()) m_timer.start(m_nPeriodMs);  // 20261031 ZJH 定时器没在走就开一轮，已在走就等它到点
}

void DisplayThrottle::flushNow() { m_timer.stop(); flush(); }  // 20261031 ZJH 立刻刷：停掉在走的定时器后直接刷

// 20261031 ZJH 拓扑替换时丢掉这个工位排队待刷的旧记录，计数不动
void DisplayThrottle::dropStation(const QString& strStation) {
    // 20260907 ZJH 终审 F1：拓扑替换那一刻丢掉这个工位排队待刷的旧记录——它按旧拓扑产生，节点名可能已不存在，
    // 刷出去会让 RailBar 为已删节点新建灰行（鬼影）。只清 latest 与脏标记，绝不动 counters：
    // 产量/OK/NG 是跨拓扑的累计量，清零等于告诉操作员这条线刚开工（T6 已定的「流程变更不清零」取舍）。
    // 同理绝不 m_mapSlots.remove(strStation)——那会连 counters 一起抹掉，是同一个错误的另一种写法
    const auto it = m_mapSlots.find(strStation);
    if (it != m_mapSlots.end()) it->latest = RecordView();   // 顺带把那一块相机池块还给池子（覆盖即释放，同 onRecord 的注释）
    m_setDirty.remove(strStation);                            // 已经排队待刷的那一条就此作废，flush() 不会再发它
}

// 20261031 ZJH 定时器到点：把每个脏工位的最新记录与计数快照发给界面
void DisplayThrottle::flush() {
    if (m_setDirty.isEmpty()) return;            // 20261031 ZJH 没有脏工位就不发
    const QSet<QString> setDirty = m_setDirty;   // 20260903 ZJH 先拷一份再发信号：接收方槽里可能再喂记录进来
    m_setDirty.clear();  // 20261031 ZJH 清脏标记，此后来的记录算下一轮
    // 20261031 ZJH 逐个脏工位发信号
    for (const QString& strStation : setDirty) {
        const auto it = m_mapSlots.constFind(strStation);  // 20261031 ZJH 按工位名找格子
        if (it != m_mapSlots.constEnd()) emit flushed(strStation, it->latest, it->counters);  // 20261031 ZJH 找到格子才发最新记录与计数快照
    }
}

}
