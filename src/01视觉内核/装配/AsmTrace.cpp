// 20261010 ZJH Q1-5 工步追踪环（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.8）
#include "AsmTrace.h"
#include <QMutexLocker>

namespace quartz::assembly {

AsmTraceRing::AsmTraceRing(int nCapacity) : m_nCapacity(nCapacity < 1 ? 1 : nCapacity) {}   // 20261010 ZJH 容量至少 1

// 20261031 ZJH 推一条追踪：锁内入队并丢掉超出容量的最旧条目，锁外加改动计数
void AsmTraceRing::push(AsmTraceEntry entry) {
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        m_deque.push_back(std::move(entry));   // 20261010 ZJH 新的放最后
        // 20261010 ZJH 满了丢最旧（一次推一条，最多丢一条；容量改小时 while 兜住）
        while (static_cast<int>(m_deque.size()) > m_nCapacity) m_deque.pop_front();
    }
    m_nRevision.fetch_add(1);   // 20261010 ZJH 界面据此重取
}

// 20261031 ZJH 取一份快照拷贝，界面拿去显示不用持锁
QVector<AsmTraceEntry> AsmTraceRing::snapshot() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    QVector<AsmTraceEntry> vec;    // 20261010 ZJH 结果
    vec.reserve(static_cast<qsizetype>(m_deque.size()));       // 20261031 ZJH 一次预留够，免得逐条扩容
    for (const AsmTraceEntry& e : m_deque) vec.push_back(e);   // 20261010 ZJH 最旧在前
    return vec;   // 20261010 ZJH 返回
}

// 20261031 ZJH 改动计数：界面比对它决定要不要重取快照
quint64 AsmTraceRing::revision() const {
    return m_nRevision.load();   // 20261010 ZJH 改动计数
}

}   // namespace quartz::assembly
