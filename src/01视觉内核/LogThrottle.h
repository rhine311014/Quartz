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
    explicit LogThrottle(qint64 nWindowUs = 5'000'000) : m_nWindowUs(nWindowUs) {}

    // 返回 true 表示该记这一条；*pSuppressed 是上一条放行之后被压住的条数
    bool shouldLog(const QString& strKey, int nState, qint64 nNowUs, int* pSuppressed) {
        Entry& e = m_map[strKey];
        const bool bStateChanged = !e.bBad || e.nState != nState;
        const bool bExpired = nNowUs - e.nLastLogUs >= m_nWindowUs;
        if (bStateChanged || bExpired) {
            if (pSuppressed) *pSuppressed = e.nSuppressed;
            e.bBad = true;
            e.nState = nState;
            e.nLastLogUs = nNowUs;
            e.nSuppressed = 0;
            return true;
        }
        ++e.nSuppressed;
        if (pSuppressed) *pSuppressed = e.nSuppressed;
        return false;
    }

    // 节点这一轮 Ok：之前坏过就返回 true（记一条「恢复」，*pSuppressed 是坏的期间被压住的条数），并清状态
    bool noteOk(const QString& strKey, int* pSuppressed) {
        const auto it = m_map.find(strKey);
        if (it == m_map.end() || !it->bBad) { if (pSuppressed) *pSuppressed = 0; return false; }
        if (pSuppressed) *pSuppressed = it->nSuppressed;
        m_map.erase(it);
        return true;
    }

private:
    struct Entry { bool bBad = false; int nState = 0; qint64 nLastLogUs = 0; int nSuppressed = 0; };
    QHash<QString, Entry> m_map;
    qint64                m_nWindowUs;
};

}
