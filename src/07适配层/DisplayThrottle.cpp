#include "DisplayThrottle.h"

namespace quartz::ui {

DisplayThrottle::DisplayThrottle(int nPeriodMs, QObject* pParent) : QObject(pParent), m_nPeriodMs(nPeriodMs < 10 ? 10 : nPeriodMs) {
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &DisplayThrottle::flush);
}

void DisplayThrottle::onRecord(const RecordView& view) {
    Slot& slot = m_mapSlots[view.strStation];
    StationCounters& c = slot.counters;
    ++c.nRuns;
    // 20260903 ZJH 四个互斥桶（与 S0-b3 工位行一致）：没帧（软触发超时）优先于中止，中止优先于判定；判定用工位结果 bOk
    // 20261021 ZJH HC13-P3：漏检记录（硬触发丢帧，也没帧）不是超时——按 NG 计（PLC 按 NG 剔了它），另记漏检数
    if (view.bMissed) { ++c.nNotOk; ++c.nMissed; }
    else if (!view.bHasFrame) ++c.nTimeouts;
    else if (view.bAborted) ++c.nAborted;
    else if (view.bOk) ++c.nPass;
    else ++c.nNotOk;
    c.nDropped = view.nQueueDropped;   // 队列累计值，覆盖即最新
    c.nLastUs = view.nTotalUs;
    slot.latest = view;                // 20260903 ZJH 覆盖即释放上一条的帧与显示包
    m_setDirty.insert(view.strStation);
    if (!m_timer.isActive()) m_timer.start(m_nPeriodMs);
}

void DisplayThrottle::flushNow() { m_timer.stop(); flush(); }

void DisplayThrottle::dropStation(const QString& strStation) {
    // 20260907 ZJH 终审 F1：拓扑替换那一刻丢掉这个工位排队待刷的旧记录——它按旧拓扑产生，节点名可能已不存在，
    // 刷出去会让 RailBar 为已删节点新建灰行（鬼影）。只清 latest 与脏标记，绝不动 counters：
    // 产量/OK/NG 是跨拓扑的累计量，清零等于告诉操作员这条线刚开工（T6 已定的「流程变更不清零」取舍）。
    // 同理绝不 m_mapSlots.remove(strStation)——那会连 counters 一起抹掉，是同一个错误的另一种写法
    const auto it = m_mapSlots.find(strStation);
    if (it != m_mapSlots.end()) it->latest = RecordView();   // 顺带把那一块相机池块还给池子（覆盖即释放，同 onRecord 的注释）
    m_setDirty.remove(strStation);                            // 已经排队待刷的那一条就此作废，flush() 不会再发它
}

void DisplayThrottle::flush() {
    if (m_setDirty.isEmpty()) return;
    const QSet<QString> setDirty = m_setDirty;   // 20260903 ZJH 先拷一份再发信号：接收方槽里可能再喂记录进来
    m_setDirty.clear();
    for (const QString& strStation : setDirty) {
        const auto it = m_mapSlots.constFind(strStation);
        if (it != m_mapSlots.constEnd()) emit flushed(strStation, it->latest, it->counters);
    }
}

}
