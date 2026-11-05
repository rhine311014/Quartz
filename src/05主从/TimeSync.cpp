#include "TimeSync.h"
#include "Logger.h"

namespace quartz::link {

// 20261031 ZJH 构造：记下参数与发送通道，把不合理的参数夹回可用值
TimeSync::TimeSync(const Config& cfg, ILinkSender& sender) : m_cfg(cfg), m_pSender(&sender) {
    if (m_cfg.nIntervalMs < 1) m_cfg.nIntervalMs = 1;  // 20261031 ZJH 对时周期至少 1 毫秒
    if (m_cfg.nWindow < 1) m_cfg.nWindow = 1;          // 20261031 ZJH 取样窗至少 1 个
    if (m_cfg.nMaxOutstanding < 1) m_cfg.nMaxOutstanding = 1;  // 20261031 ZJH 在途请求至少允许 1 个
    if (m_cfg.nMaxRttUs < 1) m_cfg.nMaxRttUs = 1;              // 20261031 ZJH 往返上限至少 1 微秒
}

// 20261031 ZJH 推进一拍：在线且到点就发一次对时请求，记下 t1
void TimeSync::tick(qint64 nNowUs) {
    if (m_pSender->state() != SessionState::Online) return;  // 20261031 ZJH 不在线不对时
    if (m_bSentOnce && nNowUs < m_nNextSendUs) return;       // 20261031 ZJH 发过之后要等满周期，第一次不等

    TimeSyncMsg m;  // 20261031 ZJH 要发的对时请求
    m.nT1Us = nNowUs;  // 20261031 ZJH 此刻就是 t1
    QString strErr;    // 20261031 ZJH 发送失败的原因
    if (!m_pSender->send(LinkMsgType::TimeSync, m.toPayload(), &strErr)) return;  // 20261031 ZJH 发不出去就下一拍再试，不排下一次时刻

    m_lstOutstanding.append(nNowUs);  // 20261031 ZJH 记进在途表，等应答时对号
    // 20260913 ZJH 在途表有界：对端不回（升级中、丢包）时它会一直涨。淘汰最旧的——
    // 那一条即使现在回来了也早已过时，它的往返包含了整段没人应答的时间
    while (m_lstOutstanding.size() > m_cfg.nMaxOutstanding) m_lstOutstanding.removeFirst();
    m_bSentOnce = true;  // 20261031 ZJH 已发过第一次
    m_nNextSendUs = nNowUs + static_cast<qint64>(m_cfg.nIntervalMs) * 1000;  // 20261031 ZJH 排好下一次对时的时刻
    ++m_stats.nSent;     // 20261031 ZJH 发出计数加一
}

// 20261031 ZJH 收对时应答：按 t1 对号，算往返与偏移，合格的样本进取样窗
bool TimeSync::dispatch(const LinkFrame& frame, qint64 nNowUs) {
    if (frame.type != LinkMsgType::TimeSyncAck) return false;  // 20261031 ZJH 不是对时应答，让给别的消费者
    TimeSyncAckMsg a;  // 20261031 ZJH 解出来的对时应答
    QString strErr;    // 20261031 ZJH 解包失败的原因
    if (!TimeSyncAckMsg::fromPayload(frame.payload, &a, &strErr)) {  // 20261031 ZJH 解不开
        QZ_LOGW("TimeSync", QStringLiteral("解不开对时应答：%1").arg(strErr));  // 20261031 ZJH 记一条警告
        return true;   // 是给我的，只是坏了
    }
    // 20260913 ZJH 靠回带的 t1 对上号。对不上的一律不采纳——可能是超时被淘汰的旧请求
    // 迟到了（它的往返包含那段停顿，偏移不可信），也可能是重复应答
    const int nIdx = static_cast<int>(m_lstOutstanding.indexOf(a.nT1Us));
    if (nIdx < 0) {  // 20261031 ZJH 在途表里没有这个 t1
        ++m_stats.nUnmatched;  // 20261031 ZJH 对不上号计数加一
        return true;           // 20261031 ZJH 已消化，不采纳
    }
    m_lstOutstanding.removeAt(nIdx);  // 20261031 ZJH 对上了，从在途表摘掉

    const qint64 t1 = a.nT1Us, t2 = a.nT2Us, t3 = a.nT3Us, t4 = nNowUs;  // 20261031 ZJH 四个时间戳，t4 是此刻
    const qint64 nRttUs = (t4 - t1) - (t3 - t2);  // 20261031 ZJH 往返等于总时长减去从机内部停留时长
    if (nRttUs < 0 || nRttUs > m_cfg.nMaxRttUs) {                        // 20261031 ZJH 负往返或超上限
        // 20260913 ZJH 负往返 = 对端的两个时间戳自相矛盾（时钟被拨过，或报文被伪造）；
        // 超上限 = 明显排过队。两种都不采纳，但要计数——这个数持续上涨说明链路有问题
        ++m_stats.nRejected;  // 20261031 ZJH 拒收计数加一
        return true;          // 20261031 ZJH 已消化，不采纳
    }
    Sample s;                 // 20261031 ZJH 本次样本
    s.nOffsetUs = ((t2 - t1) + (t3 - t4)) / 2;  // 20261031 ZJH 偏移等于两段单向差的平均
    s.nRttUs = nRttUs;        // 20261031 ZJH 本次往返
    s.nAtUs = nNowUs;         // 20261031 ZJH 收到应答的时刻
    m_lstSamples.append(s);   // 20261031 ZJH 追加到取样窗
    while (m_lstSamples.size() > m_cfg.nWindow) m_lstSamples.removeFirst();  // 20261031 ZJH 只留最近 nWindow 个样本
    ++m_stats.nMatched;       // 20261031 ZJH 采纳计数加一
    return true;              // 20261031 ZJH 已消化并采纳
}

// 20261031 ZJH 在取样窗里找往返最小的样本，没有样本返回空
const TimeSync::Sample* TimeSync::best() const {
    const Sample* pBest = nullptr;  // 20261031 ZJH 当前最好的样本
    for (const Sample& s : m_lstSamples)  // 20261031 ZJH 逐个比往返
        if (!pBest || s.nRttUs < pBest->nRttUs) pBest = &s;
    return pBest;                   // 20261031 ZJH 往返最小的那个，窗空时为空
}

// 20261031 ZJH 当前偏移估计，从机时钟减主机时钟
qint64 TimeSync::offsetUs() const {
    const Sample* p = best();  // 20261031 ZJH 往返最小的样本
    return p ? p->nOffsetUs : 0;  // 20261031 ZJH 没有样本时报 0
}

// 20261031 ZJH 当前采用样本的往返
qint64 TimeSync::rttUs() const {
    const Sample* p = best();  // 20261031 ZJH 往返最小的样本
    return p ? p->nRttUs : 0;  // 20261031 ZJH 没有样本时报 0
}

}
