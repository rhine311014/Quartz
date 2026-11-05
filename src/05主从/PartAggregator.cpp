#include "PartAggregator.h"
#include <QVector>
#include <algorithm>

namespace quartz::link {

// 20261031 ZJH 构造：记下参数，把不合理的值夹回可用值
PartAggregator::PartAggregator(const Config& cfg) : m_cfg(cfg) {
    if (m_cfg.nTimeoutMs < 1) m_cfg.nTimeoutMs = 1;  // 20261031 ZJH 汇总窗口至少 1 毫秒
    if (m_cfg.nMaxPending < 1) m_cfg.nMaxPending = 1;  // 20261031 ZJH 待汇总上界至少 1 件
}

// 20261031 ZJH 记下判定回调
void PartAggregator::setVerdictSink(VerdictFn fn) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与 submit、tick 里取回调互斥
    m_sink = std::move(fn);         // 20261031 ZJH 换上新回调
}

// 20261031 ZJH 结算一件：按配置顺序列出缺席与不合格的工位，按策略出全线判定，并从待汇总表摘掉
PartVerdict PartAggregator::settleLocked(quint64 nPartKey, Pending& p, bool bTimedOut, qint64 nNowUs) {
    PartVerdict v;  // 20261031 ZJH 要出的判定
    v.nPartKey = nPartKey;  // 20261031 ZJH 件号
    v.bTimedOut = bTimedOut;  // 20261031 ZJH 是否超时或淘汰出的
    v.nExpected = static_cast<int>(m_cfg.lstStations.size());  // 20261031 ZJH 该到的工位数
    v.nReported = static_cast<int>(p.mapOk.size());            // 20261031 ZJH 已到的工位数
    v.nSpanUs = nNowUs - p.nFirstUs;  // 20261031 ZJH 从第一条到达到现在的跨度

    // 20260913 ZJH 按**配置顺序**遍历而不是按 hash 顺序：报文里「谁没到」的次序要稳定，
    // 现场对着工位列表看的时候才对得上
    for (const QString& strStation : m_cfg.lstStations) {
        const auto it = p.mapOk.constFind(strStation);  // 20261031 ZJH 查这个工位交没交结果
        if (it == p.mapOk.constEnd()) {                 // 20261031 ZJH 没交，记为缺席
            v.lstMissing << strStation;                 // 20261031 ZJH 记进缺席名单
        } else if (!it.value()) {                       // 20261031 ZJH 交了但判不合格
            v.lstNotOk << strStation;                   // 20261031 ZJH 记进不合格名单
        }
    }

    // 20260913 ZJH 全线判定：已到的工位里有判不合格的 ⇒ 不合格；
    // 缺席的按策略——MissingIsNg 下「没被证明合格 = 不合格」，理由见头文件里那段
    v.bOk = v.lstNotOk.isEmpty();
    if (!v.lstMissing.isEmpty() && m_cfg.missing == MissingPolicy::MissingIsNg) v.bOk = false;  // 20261031 ZJH 有缺席且策略是缺席判不合格，全线判不合格

    m_mapPending.remove(nPartKey);  // 20261031 ZJH 结算完从待汇总表摘掉
    if (bTimedOut) ++m_stats.nTimedOut; else ++m_stats.nComplete;  // 20261031 ZJH 按出判定的方式计数
    return v;                       // 20261031 ZJH 交给调用方在锁外发出
}

// 20261031 ZJH 喂一条工位记录：找到它那一件，凑齐就结算，表满就淘汰最旧的一件
void PartAggregator::submit(const vision::RunRecord& rec, qint64 nArrivedUs) {
    // 20260913 ZJH 件号 0 = 未知（abi::Frame 的约定）。这种记录无从判断哪几条属于同一件，
    // 不进汇总、单独计数——现场看到这个数在涨说明件号源没配，那是个该被看见的配置问题
    if (rec.nPartNo == 0) {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 计数在锁里改
        ++m_stats.nNoPartNo;            // 20261031 ZJH 未知件号计数加一
        return;                     // 20261031 ZJH 不进汇总
    }

    QVector<PartVerdict> vecEmit;   // 锁外再发，见下
    VerdictFn sink;                 // 20261031 ZJH 锁里抄一份回调，锁外再调
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 下面全部状态都在锁里改
        sink = m_sink;                  // 20261031 ZJH 抄出当前回调
        // 20260913 ZJH **迟到**：这一件已经结算过了，那条记录现在才到（某工位偶发卡顿，现场常态）。
        // 必须能安全落地——不崩、不重发判定、也不静默丢：计数、丢弃。
        // 迟到率高说明汇总窗口配短了，那是个该被看见的信号
        if (!m_mapPending.contains(rec.nPartNo) && m_setRecentlySettled.contains(rec.nPartNo)) {
            ++m_stats.nLate;  // 20261031 ZJH 迟到计数加一
            return;           // 20261031 ZJH 丢弃这条迟到的记录
        }

        Pending& p = m_mapPending[rec.nPartNo];  // 20261031 ZJH 找这一件的等齐状态，没有就新建
        if (p.mapOk.isEmpty()) {                 // 20261031 ZJH 新建的件还没有任何工位结果
            // 20261029 ZJH 审核 S4：第一条的到达时刻取主机时钟上的 nArrivedUs，不取 rec.nDoneTsUs（远程记录那是从机的时钟）
            p.nFirstUs = nArrivedUs;   // 20261029 ZJH 超时与跨度的起点
            ++m_stats.nParts;          // 20261031 ZJH 见过的件数加一
        }
        p.mapOk.insert(rec.strStation, rec.bOk);  // 20261031 ZJH 记下这个工位的判定，同一工位重复交则覆盖
        // 20260929 ZJH 规范审查 P1-1：统计字段是 int；在途件数超过 nMaxPending 就被逐出，显式转换不会越界
        const int nPending = static_cast<int>(m_mapPending.size());
        if (nPending > m_stats.nPeakPending) m_stats.nPeakPending = nPending;  // 20261031 ZJH 刷新待汇总件数峰值

        // 凑齐了就地结算
        if (p.mapOk.size() >= m_cfg.lstStations.size()) {
            vecEmit.push_back(settleLocked(rec.nPartNo, p, false, nArrivedUs));   // 20261029 ZJH 审核 S4：跨度的终点同样按主机时钟
            noteSettledLocked(rec.nPartNo);  // 20261031 ZJH 记进刚结算环，供认迟到
        } else if (nPending > m_cfg.nMaxPending) {  // 20261031 ZJH 没凑齐且待汇总表已超上界
            // 20260913 ZJH 待汇总表满：淘汰**最旧**的那一件（按第一条到达时刻）。
            // 与落盘出口的「拒绝最新」相反，理由也相反：落盘最早那条最要紧；
            // 而这里最旧的那件早就该出判定了，留着只占地方。
            // 淘汰时走超时路径出一次判定（缺席按策略），不是无声丢掉
            quint64 nOldest = 0;
            qint64 nOldestUs = 0;  // 20261031 ZJH 最旧那件的第一条到达时刻
            bool bFirst = true;    // 20261031 ZJH 遍历的第一项直接当候选
            for (auto it = m_mapPending.constBegin(); it != m_mapPending.constEnd(); ++it) {  // 20261031 ZJH 遍历待汇总表找第一条到得最早的那件
                if (bFirst || it.value().nFirstUs < nOldestUs) {  // 20261031 ZJH 比当前候选更早
                    nOldest = it.key();  // 20261031 ZJH 记下它的件号
                    nOldestUs = it.value().nFirstUs;              // 20261031 ZJH 记下它的到达时刻
                    bFirst = false;      // 20261031 ZJH 之后的项要比较
                }
            }
            const auto itOld = m_mapPending.find(nOldest);  // 20261031 ZJH 找到最旧那件
            if (itOld != m_mapPending.end()) {              // 20261031 ZJH 它还在表里
                vecEmit.push_back(settleLocked(nOldest, itOld.value(), true, nArrivedUs));   // 20261029 ZJH 审核 S4：淘汰时的跨度也按主机时钟
                noteSettledLocked(nOldest);                 // 20261031 ZJH 记进刚结算环
                ++m_stats.nEvicted;  // 20261031 ZJH 淘汰计数加一
            }
        }
    }
    // 20260913 ZJH 回调一律在**锁外**发：回调里可能回头调 submit/stats，持锁发就是自锁。
    // 与本仓其它「emit 在锁外」的地方（BoundedQueue、DisplayThrottle）同一条惯例
    if (sink) for (const PartVerdict& v : vecEmit) sink(v);
}

// 20261031 ZJH 推进时钟：把等满汇总窗口还没凑齐的件按超时结算
void PartAggregator::tick(qint64 nNowUs) {
    QVector<PartVerdict> vecEmit;  // 20261031 ZJH 本拍要发出的判定
    VerdictFn sink;                // 20261031 ZJH 锁里抄一份回调，锁外再调
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 下面全部状态都在锁里改
        sink = m_sink;                  // 20261031 ZJH 抄出当前回调
        const qint64 nLimitUs = static_cast<qint64>(m_cfg.nTimeoutMs) * 1000;  // 20261031 ZJH 汇总窗口换算成微秒
        QVector<quint64> vecExpired;    // 20261031 ZJH 本拍超时的件号
        for (auto it = m_mapPending.constBegin(); it != m_mapPending.constEnd(); ++it) {  // 20261031 ZJH 遍历全部待汇总的件
            if (nNowUs - it.value().nFirstUs >= nLimitUs) vecExpired.push_back(it.key());  // 20261031 ZJH 从第一条到达算起已满窗口，记为超时
        }
        // 20260913 ZJH 按件号排序再结算：同一拍里有多件超时时，出判定的次序要稳定可复现，
        // 否则用例与现场日志都对不上账（QHash 的遍历顺序不保证）
        std::sort(vecExpired.begin(), vecExpired.end());
        for (quint64 nKey : vecExpired) {  // 20261031 ZJH 逐件按超时结算
            const auto it = m_mapPending.find(nKey);  // 20261031 ZJH 再找一次，确认它还在表里
            if (it == m_mapPending.end()) continue;   // 20261031 ZJH 已经不在就跳过
            vecEmit.push_back(settleLocked(nKey, it.value(), true, nNowUs));  // 20261031 ZJH 按超时出判定，缺席按策略
            noteSettledLocked(nKey);                  // 20261031 ZJH 记进刚结算环，供认迟到
        }
    }
    if (sink) for (const PartVerdict& v : vecEmit) sink(v);  // 20261031 ZJH 锁外逐个发出判定
}

// 20261031 ZJH 取计数快照
PartAggregator::Stats PartAggregator::stats() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与 submit、tick 互斥
    return m_stats;                 // 20261031 ZJH 返回拷贝
}

// 20261031 ZJH 当前还在等齐的件数
int PartAggregator::pendingCount() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与 submit、tick 互斥
    return static_cast<int>(m_mapPending.size());  // 20261031 ZJH 待汇总表的大小
}

// 20261031 ZJH 把刚结算的件号记进定长环，超长就从最旧的删
void PartAggregator::noteSettledLocked(quint64 nPartKey) {
    // 20260913 ZJH 「刚结算过」的定长环：认迟到只需要最近这些件，记住全部历史件号会无界增长。
    // 环长取待汇总上界的两倍——迟到超过这么多件才到的记录已经没有任何意义了，
    // 那种情况按「新的一件」处理并随后超时，行为仍然是安全的（只是多一条超时判定）
    m_setRecentlySettled.insert(nPartKey);
    m_vecSettledOrder.push_back(nPartKey);  // 20261031 ZJH 记下结算次序
    while (m_vecSettledOrder.size() > m_cfg.nMaxPending * 2) {  // 20261031 ZJH 环长超过待汇总上界的两倍就删最旧
        m_setRecentlySettled.remove(m_vecSettledOrder.front());  // 20261031 ZJH 从集合里删掉最旧的件号
        m_vecSettledOrder.pop_front();      // 20261031 ZJH 从次序表里删掉它
    }
}

}
