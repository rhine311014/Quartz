#pragma once
#include <QHash>
#include <QString>
#include <QtGlobal>

namespace quartz::vision {

// 20260903 ZJH 非 Ok 节点的日志节流（S0-b3 遗留 6 / 终审建议 3）：S1 起判定算子返回非 Ok 是**正常业务结果**（NG 件），
// 30 fps 的 NG 批次每秒 30 条 Warn 会把 Logger 队列刷满、真正的告警被 droppedCount 吞掉。规则：同一键同一状态在窗口内
// 只放行一条，期间计数；状态一变立即放行并带上略过数；恢复 Ok 报一次「恢复」。不加锁：一个 FlowInstance 只被一条工位
// 线程用
class LogThrottle {
public:
    explicit LogThrottle(qint64 nWindowUs = 5'000'000) : m_nWindowUs(nWindowUs) {}  // 20261031 ZJH 窗口缺省 5 秒

    // 返回 true 表示该记这一条；*pSuppressed 是上一条放行之后被压住的条数
    bool shouldLog(const QString& strKey, int nState, qint64 nNowUs, int* pSuppressed) {
        Entry& e = m_map[strKey];  // 20261031 ZJH 取这个键的记录，没有就新建一条
        const bool bStateChanged = !e.bBad || e.nState != nState;  // 20261031 ZJH 之前是好的，或换了一种非 Ok 状态
        const bool bExpired = nNowUs - e.nLastLogUs >= m_nWindowUs;  // 20261031 ZJH 距上次放行已超过一个窗口
        // 20261031 ZJH 状态变了或窗口到了：放行这一条，重开计数
        if (bStateChanged || bExpired) {
            if (pSuppressed) *pSuppressed = e.nSuppressed;           // 20261031 ZJH 报出上次放行后压住了几条
            e.bBad = true;  // 20261031 ZJH 记为坏状态
            e.nState = nState;  // 20261031 ZJH 记下这次的状态码
            e.nLastLogUs = nNowUs;  // 20261031 ZJH 记下放行时刻，作为新窗口起点
            e.nSuppressed = 0;      // 20261031 ZJH 重开压住计数
            return true;            // 20261031 ZJH 该记这一条
        }
        ++e.nSuppressed;            // 20261031 ZJH 窗口内同状态：压住，计数加一
        if (pSuppressed) *pSuppressed = e.nSuppressed;  // 20261031 ZJH 报出累计压住的条数
        return false;               // 20261031 ZJH 不该记
    }

    // 节点这一轮 Ok：之前坏过就返回 true（记一条「恢复」，*pSuppressed 是坏的期间被压住的条数），并清状态
    bool noteOk(const QString& strKey, int* pSuppressed) {
        const auto it = m_map.find(strKey);  // 20261031 ZJH 找这个键的记录
        if (it == m_map.end() || !it->bBad) { if (pSuppressed) *pSuppressed = 0; return false; }  // 20261031 ZJH 没记录或之前就是好的：不用报恢复
        if (pSuppressed) *pSuppressed = it->nSuppressed;  // 20261031 ZJH 报出坏的期间压住了几条
        m_map.erase(it);                     // 20261031 ZJH 恢复了就删掉记录，下次坏了从头算
        return true;  // 20261031 ZJH 该记一条「恢复」
    }

private:
    struct Entry { bool bBad = false; int nState = 0; qint64 nLastLogUs = 0; int nSuppressed = 0; };  // 20261031 ZJH 一个键的节流状态：是否坏、状态码、上次放行时刻、压住条数
    QHash<QString, Entry> m_map;  // 20261031 ZJH 键 → 节流状态
    qint64                m_nWindowUs;  // 20261031 ZJH 节流窗口长度（微秒）
};

}
