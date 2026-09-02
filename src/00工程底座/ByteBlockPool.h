#pragma once
#include <QtGlobal>
#include <QMutex>
#include <QString>
#include <cstddef>
#include <memory>
#include <vector>

namespace quartz::foundation {

// 20260902 ZJH 一块固定大小的内存。pData 64 字节对齐，nIndex 是池内序号，归还时靠它做身份校验
struct ByteBlock {
    quint8* pData  = nullptr;
    size_t  nBytes = 0;
    int     nIndex = -1;
};

struct BlockPoolStats {
    int     nTotal      = 0;
    int     nFree       = 0;
    int     nUsed       = 0;
    int     nPeakUsed   = 0;
    quint64 nFailed     = 0;   // 借不到的次数，等于采集侧的丢帧数
    size_t  nBlockBytes = 0;   // 取整后的块大小
};

// 20260902 ZJH 固定块内存池（设计文档 §4.3）：启动时一次性分配一整块连续内存，运行期零分配零释放。
// 相机 SDK 回调把像素拷进块，HImage 以外部内存引用块，释放回调把块归还。
// 不自动扩容：扩容就是运行期 new，又回到碎片与抖动；块数在配置期估够（每相机 采集队列容量 + 工位队列容量 + 2）
// 20260902 ZJH 不可拷贝不可移动
class ByteBlockPool {
public:
    static constexpr size_t kAlign = 64;

    ByteBlockPool() = default;
    ~ByteBlockPool();
    ByteBlockPool(const ByteBlockPool&) = delete;
    ByteBlockPool& operator=(const ByteBlockPool&) = delete;

    // 20260902 ZJH 只能调一次。块大小向上取整到 64 的倍数；整块内存清零，避免脏数据花屏
    bool init(size_t nBlockBytes, int nBlockCount, QString* pErr);

    ByteBlock* acquire();             // 池空返回 nullptr 并计 nFailed
    bool       release(ByteBlock* p); // 外来块、重复归还返回 false
    bool       owns(const void* pData) const;
    // 20260902 ZJH HALCON GenImage1Extern 的清理回调只拿到像素指针，靠它反查块描述符后归还；
    // 指向块内任意位置都算该块；不属于本池返回 nullptr。不检查是否借出中，release() 自己会查
    ByteBlock* fromData(const void* pData);
    BlockPoolStats stats() const;

private:
    quint8*                 m_pArena      = nullptr;   // 一整块连续内存
    size_t                  m_nArenaBytes = 0;
    size_t                  m_nBlockBytes = 0;
    int                     m_nCount      = 0;
    std::vector<ByteBlock>  m_vecBlocks;               // 块描述，索引即 nIndex
    std::vector<int>        m_vecFree;                 // 空闲索引栈，后进先出
    std::vector<quint8>     m_vecInUse;                // 1 = 借出中
    mutable QMutex          m_mutex;
    BlockPoolStats          m_stats;
};

// 20260902 ZJH RAII 守卫：unique_ptr 的删除器改成归还。回调里用它，异常或提前 return 都不漏块
// 20260902 ZJH 池必须比它发出的所有句柄与裸指针活得久；句柄在池析构后归还等于对已释放内存调用 release
struct ByteBlockReleaser {
    ByteBlockPool* pPool = nullptr;
    void operator()(ByteBlock* p) const { if (pPool && p) pPool->release(p); }
};
using ByteBlockGuard = std::unique_ptr<ByteBlock, ByteBlockReleaser>;

inline ByteBlockGuard acquireGuard(ByteBlockPool& pool) {
    return ByteBlockGuard(pool.acquire(), ByteBlockReleaser{&pool});
}

}
