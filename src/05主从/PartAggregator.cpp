#include "PartAggregator.h"
#include <QVector>
#include <algorithm>

namespace quartz::link {

PartAggregator::PartAggregator(const Config& cfg) : m_cfg(cfg) {
    if (m_cfg.nTimeoutMs < 1) m_cfg.nTimeoutMs = 1;
    if (m_cfg.nMaxPending < 1) m_cfg.nMaxPending = 1;
}

void PartAggregator::setVerdictSink(VerdictFn fn) {
    QMutexLocker locker(&m_mutex);
    m_sink = std::move(fn);
}

PartVerdict PartAggregator::settleLocked(quint64 nPartKey, Pending& p, bool bTimedOut, qint64 nNowUs) {
    PartVerdict v;
    v.nPartKey = nPartKey;
    v.bTimedOut = bTimedOut;
    v.nExpected = static_cast<int>(m_cfg.lstStations.size());
    v.nReported = static_cast<int>(p.mapOk.size());
    v.nSpanUs = nNowUs - p.nFirstUs;

    // 20260913 ZJH 按**配置顺序**遍历而不是按 hash 顺序：报文里「谁没到」的次序要稳定，
    // 现场对着工位列表看的时候才对得上
    for (const QString& strStation : m_cfg.lstStations) {
        const auto it = p.mapOk.constFind(strStation);
        if (it == p.mapOk.constEnd()) {
            v.lstMissing << strStation;
        } else if (!it.value()) {
            v.lstNotOk << strStation;
        }
    }

    // 20260913 ZJH 全线判定：已到的工位里有判不合格的 ⇒ 不合格；
    // 缺席的按策略——MissingIsNg 下「没被证明合格 = 不合格」，理由见头文件里那段
    v.bOk = v.lstNotOk.isEmpty();
    if (!v.lstMissing.isEmpty() && m_cfg.missing == MissingPolicy::MissingIsNg) v.bOk = false;

    m_mapPending.remove(nPartKey);
    if (bTimedOut) ++m_stats.nTimedOut; else ++m_stats.nComplete;
    return v;
}

void PartAggregator::submit(const vision::RunRecord& rec, qint64 nArrivedUs) {
    // 20260913 ZJH 件号 0 = 未知（abi::Frame 的约定）。这种记录无从判断哪几条属于同一件，
    // 不进汇总、单独计数——现场看到这个数在涨说明件号源没配，那是个该被看见的配置问题
    if (rec.nPartNo == 0) {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nNoPartNo;
        return;
    }

    QVector<PartVerdict> vecEmit;   // 锁外再发，见下
    VerdictFn sink;
    {
        QMutexLocker locker(&m_mutex);
        sink = m_sink;
        // 20260913 ZJH **迟到**：这一件已经结算过了，那条记录现在才到（某工位偶发卡顿，现场常态）。
        // 必须能安全落地——不崩、不重发判定、也不静默丢：计数、丢弃。
        // 迟到率高说明汇总窗口配短了，那是个该被看见的信号
        if (!m_mapPending.contains(rec.nPartNo) && m_setRecentlySettled.contains(rec.nPartNo)) {
            ++m_stats.nLate;
            return;
        }

        Pending& p = m_mapPending[rec.nPartNo];
        if (p.mapOk.isEmpty()) {
            // 20261029 ZJH 审核 S4：第一条的到达时刻取主机时钟上的 nArrivedUs，不取 rec.nDoneTsUs（远程记录那是从机的时钟）
            p.nFirstUs = nArrivedUs;   // 20261029 ZJH 超时与跨度的起点
            ++m_stats.nParts;
        }
        p.mapOk.insert(rec.strStation, rec.bOk);
        // 20260929 ZJH 规范审查 P1-1：统计字段是 int；在途件数超过 nMaxPending 就被逐出，显式转换不会越界
        const int nPending = static_cast<int>(m_mapPending.size());
        if (nPending > m_stats.nPeakPending) m_stats.nPeakPending = nPending;

        // 凑齐了就地结算
        if (p.mapOk.size() >= m_cfg.lstStations.size()) {
            vecEmit.push_back(settleLocked(rec.nPartNo, p, false, nArrivedUs));   // 20261029 ZJH 审核 S4：跨度的终点同样按主机时钟
            noteSettledLocked(rec.nPartNo);
        } else if (nPending > m_cfg.nMaxPending) {
            // 20260913 ZJH 待汇总表满：淘汰**最旧**的那一件（按第一条到达时刻）。
            // 与落盘出口的「拒绝最新」相反，理由也相反：落盘最早那条最要紧；
            // 而这里最旧的那件早就该出判定了，留着只占地方。
            // 淘汰时走超时路径出一次判定（缺席按策略），不是无声丢掉
            quint64 nOldest = 0;
            qint64 nOldestUs = 0;
            bool bFirst = true;
            for (auto it = m_mapPending.constBegin(); it != m_mapPending.constEnd(); ++it) {
                if (bFirst || it.value().nFirstUs < nOldestUs) {
                    nOldest = it.key();
                    nOldestUs = it.value().nFirstUs;
                    bFirst = false;
                }
            }
            const auto itOld = m_mapPending.find(nOldest);
            if (itOld != m_mapPending.end()) {
                vecEmit.push_back(settleLocked(nOldest, itOld.value(), true, nArrivedUs));   // 20261029 ZJH 审核 S4：淘汰时的跨度也按主机时钟
                noteSettledLocked(nOldest);
                ++m_stats.nEvicted;
            }
        }
    }
    // 20260913 ZJH 回调一律在**锁外**发：回调里可能回头调 submit/stats，持锁发就是自锁。
    // 与本仓其它「emit 在锁外」的地方（BoundedQueue、DisplayThrottle）同一条惯例
    if (sink) for (const PartVerdict& v : vecEmit) sink(v);
}

void PartAggregator::tick(qint64 nNowUs) {
    QVector<PartVerdict> vecEmit;
    VerdictFn sink;
    {
        QMutexLocker locker(&m_mutex);
        sink = m_sink;
        const qint64 nLimitUs = static_cast<qint64>(m_cfg.nTimeoutMs) * 1000;
        QVector<quint64> vecExpired;
        for (auto it = m_mapPending.constBegin(); it != m_mapPending.constEnd(); ++it) {
            if (nNowUs - it.value().nFirstUs >= nLimitUs) vecExpired.push_back(it.key());
        }
        // 20260913 ZJH 按件号排序再结算：同一拍里有多件超时时，出判定的次序要稳定可复现，
        // 否则用例与现场日志都对不上账（QHash 的遍历顺序不保证）
        std::sort(vecExpired.begin(), vecExpired.end());
        for (quint64 nKey : vecExpired) {
            const auto it = m_mapPending.find(nKey);
            if (it == m_mapPending.end()) continue;
            vecEmit.push_back(settleLocked(nKey, it.value(), true, nNowUs));
            noteSettledLocked(nKey);
        }
    }
    if (sink) for (const PartVerdict& v : vecEmit) sink(v);
}

PartAggregator::Stats PartAggregator::stats() const {
    QMutexLocker locker(&m_mutex);
    return m_stats;
}

int PartAggregator::pendingCount() const {
    QMutexLocker locker(&m_mutex);
    return static_cast<int>(m_mapPending.size());
}

void PartAggregator::noteSettledLocked(quint64 nPartKey) {
    // 20260913 ZJH 「刚结算过」的定长环：认迟到只需要最近这些件，记住全部历史件号会无界增长。
    // 环长取待汇总上界的两倍——迟到超过这么多件才到的记录已经没有任何意义了，
    // 那种情况按「新的一件」处理并随后超时，行为仍然是安全的（只是多一条超时判定）
    m_setRecentlySettled.insert(nPartKey);
    m_vecSettledOrder.push_back(nPartKey);
    while (m_vecSettledOrder.size() > m_cfg.nMaxPending * 2) {
        m_setRecentlySettled.remove(m_vecSettledOrder.front());
        m_vecSettledOrder.pop_front();
    }
}

}
