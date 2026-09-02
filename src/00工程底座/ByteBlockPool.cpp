#include "ByteBlockPool.h"
#include <QDebug>
#include <cstring>
#include <malloc.h>   // _aligned_malloc / _aligned_free（MSVC）

namespace quartz::foundation {

ByteBlockPool::~ByteBlockPool() {
    // 20260902 ZJH 还有块在外面就释放整块内存，等于给使用者留了野指针。
    // 这里只能告警，不能阻止：进程退出时 HImage 的释放顺序不由我们控制
    if (m_stats.nUsed > 0) {
        qWarning("ByteBlockPool destroyed with %d blocks still in use", m_stats.nUsed);
    }
    if (m_pArena) {
        _aligned_free(m_pArena);
        m_pArena = nullptr;
    }
}

bool ByteBlockPool::init(size_t nBlockBytes, int nBlockCount, QString* pErr) {
    QMutexLocker locker(&m_mutex);
    if (m_pArena) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool already initialized");
        return false;
    }
    if (nBlockBytes == 0 || nBlockCount <= 0) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool: block bytes and count must be positive");
        return false;
    }
    // 20260902 ZJH 块大小取整到 64 的倍数：每块起点都落在缓存行边界，块与块之间不共享缓存行
    const size_t nRounded = (nBlockBytes + kAlign - 1) / kAlign * kAlign;
    const size_t nTotal   = nRounded * static_cast<size_t>(nBlockCount);
    quint8* pArena = static_cast<quint8*>(_aligned_malloc(nTotal, kAlign));
    if (!pArena) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool: cannot allocate %1 bytes").arg(static_cast<qulonglong>(nTotal));
        return false;
    }
    std::memset(pArena, 0, nTotal);   // 一次性清零：新内存里可能是上个程序留下的垃圾

    m_pArena      = pArena;
    m_nArenaBytes = nTotal;
    m_nBlockBytes = nRounded;
    m_vecBlocks.resize(static_cast<size_t>(nBlockCount));
    m_vecInUse.assign(static_cast<size_t>(nBlockCount), 0);
    // 20260902 ZJH 放到 resize/assign 之后：万一它们中途抛出，m_nCount 还停在 0，release() 的越界校验（nIndex >= m_nCount）
    // 就会把任何外来 release 都挡在外面，不会拿着半初始化的 m_vecBlocks 做越界索引
    m_nCount = nBlockCount;
    m_vecFree.clear();
    m_vecFree.reserve(static_cast<size_t>(nBlockCount));
    for (int i = 0; i < nBlockCount; ++i) {
        m_vecBlocks[static_cast<size_t>(i)] = ByteBlock{ m_pArena + static_cast<size_t>(i) * nRounded, nRounded, i };
    }
    // 20260902 ZJH 倒序压栈：后进先出的栈顶是 0 号块，第一次 acquire 拿到的是区首，便于调试时肉眼核对
    for (int i = nBlockCount - 1; i >= 0; --i) m_vecFree.push_back(i);

    m_stats = BlockPoolStats{};
    m_stats.nTotal      = nBlockCount;
    m_stats.nFree       = nBlockCount;
    m_stats.nBlockBytes = nRounded;
    if (pErr) pErr->clear();
    return true;
}

ByteBlock* ByteBlockPool::acquire() {
    QMutexLocker locker(&m_mutex);
    if (m_vecFree.empty()) {
        ++m_stats.nFailed;
        return nullptr;
    }
    const int nIndex = m_vecFree.back();
    m_vecFree.pop_back();
    m_vecInUse[static_cast<size_t>(nIndex)] = 1;
    m_stats.nFree = static_cast<int>(m_vecFree.size());
    ++m_stats.nUsed;
    if (m_stats.nUsed > m_stats.nPeakUsed) m_stats.nPeakUsed = m_stats.nUsed;
    return &m_vecBlocks[static_cast<size_t>(nIndex)];
}

bool ByteBlockPool::release(ByteBlock* p) {
    if (!p) return false;
    QMutexLocker locker(&m_mutex);
    const int nIndex = p->nIndex;
    // 20260902 ZJH 三重校验：序号在范围内、地址就是本池那个描述符、当前确实借出中。任一不满足都是别人的块或重复归还
    if (nIndex < 0 || nIndex >= m_nCount) return false;
    if (p != &m_vecBlocks[static_cast<size_t>(nIndex)]) return false;
    if (!m_vecInUse[static_cast<size_t>(nIndex)]) return false;
    m_vecInUse[static_cast<size_t>(nIndex)] = 0;
    m_vecFree.push_back(nIndex);
    m_stats.nFree = static_cast<int>(m_vecFree.size());
    --m_stats.nUsed;
    return true;
}

bool ByteBlockPool::owns(const void* pData) const {
    QMutexLocker locker(&m_mutex);
    if (!m_pArena || !pData) return false;
    const quint8* p = static_cast<const quint8*>(pData);
    return p >= m_pArena && p < m_pArena + m_nArenaBytes;
}

ByteBlock* ByteBlockPool::fromData(const void* pData) {
    QMutexLocker locker(&m_mutex);
    if (!m_pArena || !pData) return nullptr;
    const quint8* p = static_cast<const quint8*>(pData);
    if (p < m_pArena || p >= m_pArena + m_nArenaBytes) return nullptr;
    const size_t nIndex = static_cast<size_t>(p - m_pArena) / m_nBlockBytes;
    return &m_vecBlocks[nIndex];
}

BlockPoolStats ByteBlockPool::stats() const {
    QMutexLocker locker(&m_mutex);
    return m_stats;
}

}
