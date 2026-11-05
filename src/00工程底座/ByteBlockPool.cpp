#include "ByteBlockPool.h"
#include <QDebug>
#include <cstring>
#include <malloc.h>   // _aligned_malloc / _aligned_free（MSVC）

namespace quartz::foundation {

// 20261031 ZJH 析构：释放整块内存，还有块在外面时先告警
ByteBlockPool::~ByteBlockPool() {
    // 20260902 ZJH 还有块在外面就释放整块内存，等于给使用者留了野指针。
    // 这里只能告警，不能阻止：进程退出时 HImage 的释放顺序不由我们控制
    if (m_stats.nUsed > 0) {
        qWarning("ByteBlockPool destroyed with %d blocks still in use", m_stats.nUsed);  // 20261031 ZJH 打一条告警，带上没还的块数
    }
    // 20261031 ZJH init 成功过才有整块内存要释放
    if (m_pArena) {
        _aligned_free(m_pArena);  // 20261031 ZJH 与对齐分配配对释放
        m_pArena = nullptr;       // 20261031 ZJH 置空，防止重复释放
    }
}

// 20261031 ZJH 一次性分配整块对齐内存并切成定长块，只能调一次，失败返回假并写 pErr
bool ByteBlockPool::init(size_t nBlockBytes, int nBlockCount, QString* pErr) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与借还、统计互斥
    // 20261031 ZJH 已经 init 过：不许再来一次
    if (m_pArena) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool already initialized");  // 20261031 ZJH 写原因
        return false;               // 20261031 ZJH 拒绝重复初始化
    }
    // 20261031 ZJH 块大小或块数不合法
    if (nBlockBytes == 0 || nBlockCount <= 0) {
        if (pErr) *pErr = QStringLiteral("ByteBlockPool: block bytes and count must be positive");  // 20261031 ZJH 写原因
        return false;  // 20261031 ZJH 参数不合法
    }
    // 20260902 ZJH 块大小取整到 64 的倍数：每块起点都落在缓存行边界，块与块之间不共享缓存行
    const size_t nRounded = (nBlockBytes + kAlign - 1) / kAlign * kAlign;
    const size_t nTotal   = nRounded * static_cast<size_t>(nBlockCount);  // 20261031 ZJH 整块内存的总字节数
    quint8* pArena = static_cast<quint8*>(_aligned_malloc(nTotal, kAlign));  // 20261031 ZJH 按 64 字节对齐一次性分配整块
    // 20261031 ZJH 分配失败（内存不够）
    if (!pArena) {
        // 20261031 ZJH 写原因，带上要的字节数
        if (pErr) *pErr = QStringLiteral("ByteBlockPool: cannot allocate %1 bytes").arg(static_cast<qulonglong>(nTotal));
        return false;                 // 20261031 ZJH 分配失败
    }
    std::memset(pArena, 0, nTotal);   // 一次性清零：新内存里可能是上个程序留下的垃圾

    m_pArena      = pArena;           // 20261031 ZJH 接管整块内存
    m_nArenaBytes = nTotal;           // 20261031 ZJH 记下总字节数，判归属用
    m_nBlockBytes = nRounded;         // 20261031 ZJH 取整后的块大小
    m_vecBlocks.resize(static_cast<size_t>(nBlockCount));  // 20261031 ZJH 每块一个描述符，下标即序号
    m_vecInUse.assign(static_cast<size_t>(nBlockCount), 0);  // 20261031 ZJH 全部标成未借出
    // 20260902 ZJH 放到 resize/assign 之后：万一它们中途抛出，m_nCount 还停在 0，release() 的越界校验（nIndex >= m_nCount）
    // 就会把任何外来 release 都挡在外面，不会拿着半初始化的 m_vecBlocks 做越界索引
    m_nCount = nBlockCount;
    m_vecFree.clear();  // 20261031 ZJH 清空空闲栈
    m_vecFree.reserve(static_cast<size_t>(nBlockCount));  // 20261031 ZJH 一次留够容量，后面压栈不再分配
    // 20261031 ZJH 填好每块的描述符：首地址、大小、序号
    for (int i = 0; i < nBlockCount; ++i) {
        // 20261031 ZJH 第 i 块的首地址 = 区首 + i × 块大小
        m_vecBlocks[static_cast<size_t>(i)] = ByteBlock{ m_pArena + static_cast<size_t>(i) * nRounded, nRounded, i };
    }
    // 20260902 ZJH 倒序压栈：后进先出的栈顶是 0 号块，第一次 acquire 拿到的是区首，便于调试时肉眼核对
    for (int i = nBlockCount - 1; i >= 0; --i) m_vecFree.push_back(i);

    m_stats = BlockPoolStats{};  // 20261031 ZJH 统计清零重来
    m_stats.nTotal      = nBlockCount;  // 20261031 ZJH 总块数
    m_stats.nFree       = nBlockCount;  // 20261031 ZJH 起初全部空闲
    m_stats.nBlockBytes = nRounded;     // 20261031 ZJH 取整后的块大小
    if (pErr) pErr->clear();            // 20261031 ZJH 成功时清掉调用方的旧错误文本
    return true;                        // 20261031 ZJH 初始化成功
}

// 20261031 ZJH 借一块：池空返回空并计一次失败
ByteBlock* ByteBlockPool::acquire() {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与归还、统计互斥
    // 20261031 ZJH 没有空闲块
    if (m_vecFree.empty()) {
        ++m_stats.nFailed;          // 20261031 ZJH 计一次借不到（等于采集侧丢一帧）
        return nullptr;             // 20261031 ZJH 借不到
    }
    const int nIndex = m_vecFree.back();  // 20261031 ZJH 栈顶的空闲序号（后进先出）
    m_vecFree.pop_back();                 // 20261031 ZJH 从空闲栈摘掉
    m_vecInUse[static_cast<size_t>(nIndex)] = 1;  // 20261031 ZJH 标成借出中
    m_stats.nFree = static_cast<int>(m_vecFree.size());  // 20261031 ZJH 更新空闲块数
    ++m_stats.nUsed;                      // 20261031 ZJH 借出块数加一
    if (m_stats.nUsed > m_stats.nPeakUsed) m_stats.nPeakUsed = m_stats.nUsed;  // 20261031 ZJH 刷新借出峰值
    return &m_vecBlocks[static_cast<size_t>(nIndex)];    // 20261031 ZJH 返回这块的描述符
}

// 20261031 ZJH 归还一块：外来的块、重复归还都返回假
bool ByteBlockPool::release(ByteBlock* p) {
    if (!p) return false;  // 20261031 ZJH 空指针直接拒
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与借出、统计互斥
    const int nIndex = p->nIndex;   // 20261031 ZJH 块自报的序号，下面校验它
    // 20260902 ZJH 三重校验：序号在范围内、地址就是本池那个描述符、当前确实借出中。任一不满足都是别人的块或重复归还
    if (nIndex < 0 || nIndex >= m_nCount) return false;
    if (p != &m_vecBlocks[static_cast<size_t>(nIndex)]) return false;  // 20261031 ZJH 地址必须就是本池那个描述符
    if (!m_vecInUse[static_cast<size_t>(nIndex)]) return false;        // 20261031 ZJH 不在借出中：重复归还
    m_vecInUse[static_cast<size_t>(nIndex)] = 0;                       // 20261031 ZJH 标回未借出
    m_vecFree.push_back(nIndex);  // 20261031 ZJH 序号压回空闲栈
    m_stats.nFree = static_cast<int>(m_vecFree.size());                // 20261031 ZJH 更新空闲块数
    --m_stats.nUsed;              // 20261031 ZJH 借出块数减一
    return true;                  // 20261031 ZJH 归还成功
}

// 20261031 ZJH 指针是否落在本池的整块内存里（块内任意位置都算）
bool ByteBlockPool::owns(const void* pData) const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与 init 互斥
    if (!m_pArena || !pData) return false;  // 20261031 ZJH 还没 init 或空指针：不属于本池
    const quint8* p = static_cast<const quint8*>(pData);  // 20261031 ZJH 按字节指针比较地址
    return p >= m_pArena && p < m_pArena + m_nArenaBytes;  // 20261031 ZJH 落在区首到区尾之间才算
}

// 20261031 ZJH 由像素指针反查块描述符，不属于本池返回空
ByteBlock* ByteBlockPool::fromData(const void* pData) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与 init 互斥
    if (!m_pArena || !pData) return nullptr;  // 20261031 ZJH 还没 init 或空指针
    const quint8* p = static_cast<const quint8*>(pData);  // 20261031 ZJH 按字节指针算偏移
    if (p < m_pArena || p >= m_pArena + m_nArenaBytes) return nullptr;  // 20261031 ZJH 不在整块内存里：不是本池的
    const size_t nIndex = static_cast<size_t>(p - m_pArena) / m_nBlockBytes;  // 20261031 ZJH 偏移除以块大小 = 块序号
    return &m_vecBlocks[nIndex];  // 20261031 ZJH 返回该块的描述符（借没借出由 release 自己查）
}

// 20261031 ZJH 统计快照
BlockPoolStats ByteBlockPool::stats() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁拷一份，读到的是同一瞬间的值
    return m_stats;                 // 20261031 ZJH 返回副本
}

}
