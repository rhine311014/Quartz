#include "TimeSync.h"
#include "Logger.h"

namespace quartz::link {

TimeSync::TimeSync(const Config& cfg, LinkSession& session) : m_cfg(cfg), m_pSession(&session) {
    if (m_cfg.nIntervalMs < 1) m_cfg.nIntervalMs = 1;
    if (m_cfg.nWindow < 1) m_cfg.nWindow = 1;
    if (m_cfg.nMaxOutstanding < 1) m_cfg.nMaxOutstanding = 1;
    if (m_cfg.nMaxRttUs < 1) m_cfg.nMaxRttUs = 1;
}

void TimeSync::tick(qint64 nNowUs) {
    if (m_pSession->state() != SessionState::Online) return;
    if (m_bSentOnce && nNowUs < m_nNextSendUs) return;

    TimeSyncMsg m;
    m.nT1Us = nNowUs;
    QString strErr;
    if (!m_pSession->send(LinkMsgType::TimeSync, m.toPayload(), &strErr)) return;

    m_lstOutstanding.append(nNowUs);
    // 20260913 ZJH 在途表有界：对端不回（升级中、丢包）时它会一直涨。淘汰最旧的——
    // 那一条即使现在回来了也早已过时，它的往返包含了整段没人应答的时间
    while (m_lstOutstanding.size() > m_cfg.nMaxOutstanding) m_lstOutstanding.removeFirst();
    m_bSentOnce = true;
    m_nNextSendUs = nNowUs + static_cast<qint64>(m_cfg.nIntervalMs) * 1000;
    ++m_stats.nSent;
}

bool TimeSync::dispatch(const LinkFrame& frame, qint64 nNowUs) {
    if (frame.type != LinkMsgType::TimeSyncAck) return false;
    TimeSyncAckMsg a;
    QString strErr;
    if (!TimeSyncAckMsg::fromPayload(frame.payload, &a, &strErr)) {
        QZ_LOGW("TimeSync", QStringLiteral("解不开对时应答：%1").arg(strErr));
        return true;   // 是给我的，只是坏了
    }
    // 20260913 ZJH 靠回带的 t1 对上号。对不上的一律不采纳——可能是超时被淘汰的旧请求
    // 迟到了（它的往返包含那段停顿，偏移不可信），也可能是重复应答
    const int nIdx = static_cast<int>(m_lstOutstanding.indexOf(a.nT1Us));
    if (nIdx < 0) {
        ++m_stats.nUnmatched;
        return true;
    }
    m_lstOutstanding.removeAt(nIdx);

    const qint64 t1 = a.nT1Us, t2 = a.nT2Us, t3 = a.nT3Us, t4 = nNowUs;
    const qint64 nRttUs = (t4 - t1) - (t3 - t2);
    if (nRttUs < 0 || nRttUs > m_cfg.nMaxRttUs) {
        // 20260913 ZJH 负往返 = 对端的两个时间戳自相矛盾（时钟被拨过，或报文被伪造）；
        // 超上限 = 明显排过队。两种都不采纳，但要计数——这个数持续上涨说明链路有问题
        ++m_stats.nRejected;
        return true;
    }
    Sample s;
    s.nOffsetUs = ((t2 - t1) + (t3 - t4)) / 2;
    s.nRttUs = nRttUs;
    s.nAtUs = nNowUs;
    m_lstSamples.append(s);
    while (m_lstSamples.size() > m_cfg.nWindow) m_lstSamples.removeFirst();
    ++m_stats.nMatched;
    return true;
}

const TimeSync::Sample* TimeSync::best() const {
    const Sample* pBest = nullptr;
    for (const Sample& s : m_lstSamples)
        if (!pBest || s.nRttUs < pBest->nRttUs) pBest = &s;
    return pBest;
}

qint64 TimeSync::offsetUs() const {
    const Sample* p = best();
    return p ? p->nOffsetUs : 0;
}

qint64 TimeSync::rttUs() const {
    const Sample* p = best();
    return p ? p->nRttUs : 0;
}

}
