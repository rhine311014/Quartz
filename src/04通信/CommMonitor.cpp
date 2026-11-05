// 20260913 ZJH M4-P1 Task3：收发流水实现
#include "CommMonitor.h"
#include "Clock.h"

namespace quartz::comm {

// 20261031 ZJH 构造：定下环的容量并预分配
CommMonitor::CommMonitor(int nCapacity)
    : m_nCapacity(nCapacity > 0 ? nCapacity : 1) {   // 20260913 ZJH 非正容量按 1 处理，不信任调用方
    m_ring.resize(m_nCapacity);                      // 预分配：record() 路径上不许再分配
}

// 20261031 ZJH 记一条流水：补时间戳、写入环、更新两个计数器
void CommMonitor::record(const CommExchangeLog& entry) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 通道线程写、界面线程读，全程持锁
    CommExchangeLog e = entry;      // 20261031 ZJH 拷一份，补时间戳不改调用方的
    // 20260913 ZJH 调用方一般不填时间戳，这里补。用单调时钟 nowUs，与工位/帧的时间轴同源
    if (e.nTsUs == 0) e.nTsUs = foundation::nowUs();

    m_ring[m_nWrite] = std::move(e);                 // 20261031 ZJH 写入当前位置
    m_nWrite = (m_nWrite + 1) % m_nCapacity;         // 环回：满了覆盖最旧
    if (m_nFilled < m_nCapacity) ++m_nFilled;        // 20261031 ZJH 没满就多算一条

    // 20260913 ZJH 计数器独立累加，不随环覆盖回退——「一共发生过多少次」与「最近留着哪几条」是两件事
    ++m_nTotal;
    if (!entry.bOk) ++m_nError;  // 20261031 ZJH 失败的另计一次
}

// 20261031 ZJH 按时间正序拷出环里现有的全部流水
QVector<CommExchangeLog> CommMonitor::snapshot() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁拷贝，拷完即放
    QVector<CommExchangeLog> out;   // 20261031 ZJH 拷贝的结果
    out.reserve(m_nFilled);         // 20261031 ZJH 预留现有条数，免得追加时反复扩容
    // 20260913 ZJH 环没满时最旧的在下标 0；满了之后最旧的在 m_nWrite（那正是下一个要被覆盖的位置）。
    // 两种情况用同一个起点表达式：没满时 m_nWrite 恰好等于 m_nFilled，(m_nWrite - m_nFilled) 为 0
    const int nStart = (m_nWrite - m_nFilled + m_nCapacity) % m_nCapacity;
    for (int i = 0; i < m_nFilled; ++i) {  // 20261031 ZJH 从最旧那条起，依次取出现有条数
        out.append(m_ring[(nStart + i) % m_nCapacity]);  // 20261031 ZJH 下标绕回环的开头
    }
    return out;  // 20261031 ZJH 返回拷贝，调用方不必持锁
}

// 20261031 ZJH 累计记录条数（不随环覆盖回退）
quint64 CommMonitor::totalCount() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁读计数器
    return m_nTotal;                // 20261031 ZJH 返回累计条数
}

// 20261031 ZJH 累计失败条数（不随环覆盖回退）
quint64 CommMonitor::errorCount() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁读计数器
    return m_nError;                // 20261031 ZJH 返回累计失败条数
}

// 20261031 ZJH 清空流水，两个计数器保留
void CommMonitor::clear() {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁清空
    // 20260913 ZJH 只清流水，**不清计数器**：计数器是「开机以来一共多少次 / 多少次错」的累计量，
    // 界面上的「清空流水」按钮不该顺手把统计也抹了
    m_ring.fill(CommExchangeLog());
    m_nWrite = 0;  // 20261031 ZJH 写位置回到开头
    m_nFilled = 0;  // 20261031 ZJH 环里不再有记录
}

}   // namespace quartz::comm
