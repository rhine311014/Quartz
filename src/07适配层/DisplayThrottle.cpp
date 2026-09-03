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
    if (!view.bHasFrame) ++c.nTimeouts;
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
