#pragma once
#include <QtGlobal>
#include <QMutex>
#include <functional>
#include <memory>
#include <unordered_set>
#include <utility>
#include <vector>

namespace quartz::foundation {

// 20260902 ZJH 对象池（设计文档 §4.3）：贵的对象别反复创建。用于推理会话、预处理临时对象。
// 空闲栈后进先出：刚还回来的对象缓存还热着。不自动扩容：池空返回 nullptr，由调用方决定丢弃
// 20260902 ZJH ResetFn 不应抛异常；抛了也会被吞掉并照常归还
// 20260902 ZJH 不可拷贝不可移动，放容器请用 std::unique_ptr 或 std::deque
template <typename T>
class ObjectPool {
public:
    using Factory = std::function<std::unique_ptr<T>()>;  // 20261031 ZJH 工厂：池里不够时新建一个对象，返回空表示建不了
    using ResetFn = std::function<void(T&)>;              // 20261031 ZJH 归还时把对象恢复干净的钩子，可为空
    // 20261031 ZJH 池的统计快照
    struct Stats {
        int     nTotal    = 0;   // 已创建
        int     nFree     = 0;   // 在池里
        int     nUsed     = 0;   // 借出中
        int     nPeakUsed = 0;   // 历史最大借出
        quint64 nFailed   = 0;   // 借不到的次数
    };

    // 20261031 ZJH nMaxSize 是最多创建的对象数（至少 1），factory 建对象，reset 归还时复位
    ObjectPool(int nMaxSize, Factory factory, ResetFn reset = nullptr)
        : m_nMaxSize(nMaxSize < 1 ? 1 : nMaxSize)
        , m_factory(std::move(factory))
        , m_reset(std::move(reset)) {}

    ObjectPool(const ObjectPool&) = delete;  // 20261031 ZJH 禁止拷贝
    ObjectPool& operator=(const ObjectPool&) = delete;  // 20261031 ZJH 禁止拷贝赋值

    // 20261031 ZJH 析构：池拥有的全部对象随之释放
    ~ObjectPool() {
        // 20260902 ZJH 与 ByteBlockPool 对称：还有对象在外面就释放池，等于给使用者留野指针；这里只能告警不能阻止
        if (!m_setInUse.empty()) qWarning("ObjectPool destroyed with %d objects still in use", static_cast<int>(m_setInUse.size()));
    }

    // 20261031 ZJH 借一个对象：先取空闲的，没有就在上限内新建，都不行返回空
    T* acquire() {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与归还、预热、统计互斥
        T* pObj = nullptr;              // 20261031 ZJH 要借出的对象
        // 20261031 ZJH 有空闲的：取栈顶那个
        if (!m_vecFree.empty()) {
            pObj = m_vecFree.back();    // 20261031 ZJH 栈顶是最近还回来的，缓存还热着
            m_vecFree.pop_back();       // 20261031 ZJH 从空闲栈摘掉
        } else if (static_cast<int>(m_vecOwned.size()) < m_nMaxSize) {  // 20261031 ZJH 没有空闲、但还没到上限：新建一个
            std::unique_ptr<T> pNew = m_factory();  // 20261031 ZJH 用工厂建新对象
            if (!pNew) { ++m_stats.nFailed; return nullptr; }  // 20261031 ZJH 工厂建不出来：计一次失败，返回空
            pObj = pNew.get();                      // 20261031 ZJH 要借出的就是新建的这个
            m_vecOwned.push_back(std::move(pNew));  // 20261031 ZJH 所有权交给池
            m_stats.nTotal = static_cast<int>(m_vecOwned.size());  // 20261031 ZJH 更新已创建数
        } else {  // 20261031 ZJH 已到上限且没有空闲
            ++m_stats.nFailed;                      // 20261031 ZJH 计一次借不到
            return nullptr;  // 20261031 ZJH 借不到
        }
        m_setInUse.insert(pObj);                    // 20261031 ZJH 登记为借出中，归还时据此校验
        m_stats.nUsed = static_cast<int>(m_setInUse.size());  // 20261031 ZJH 更新借出数
        m_stats.nFree = static_cast<int>(m_vecFree.size());   // 20261031 ZJH 更新空闲数
        if (m_stats.nUsed > m_stats.nPeakUsed) m_stats.nPeakUsed = m_stats.nUsed;  // 20261031 ZJH 刷新借出峰值
        return pObj;  // 20261031 ZJH 返回借到的对象
    }

    // 20260902 ZJH 只收自己人：外来指针与重复归还返回 false，绝不 push 进空闲栈（那会让两个人借到同一个对象）
    bool release(T* pObj) {
        if (!pObj) return false;  // 20261031 ZJH 空指针直接拒
        {
            QMutexLocker locker(&m_mutex);  // 20261031 ZJH 只在查改借出表时持锁
            if (m_setInUse.erase(pObj) == 0) return false;  // 20261031 ZJH 不在借出表里：外来的或重复归还
        }
        // 20261031 ZJH 有复位钩子：在锁外把对象恢复干净
        if (m_reset) {
            try { m_reset(*pObj); }                        // reset 可能不便宜，放锁外
            catch (...) {}   // 20260902 ZJH reset 抛异常也必须把对象放回空闲栈：否则槽位永久丢失，池慢慢变成只返回 nullptr；S0-b 接 Logger 后在此记 Warn
        }
        QMutexLocker locker(&m_mutex);                     // 20261031 ZJH 再持锁放回空闲栈
        m_vecFree.push_back(pObj);  // 20261031 ZJH 压回空闲栈顶
        m_stats.nUsed = static_cast<int>(m_setInUse.size());  // 20261031 ZJH 更新借出数
        m_stats.nFree = static_cast<int>(m_vecFree.size());   // 20261031 ZJH 更新空闲数
        return true;                // 20261031 ZJH 归还成功
    }

    // 20260902 ZJH 启动时提前创建，返回实际新建数；不超过上限：首次借用不该付创建的延迟
    int preheat(int nCount) {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与借还、统计互斥
        int nCreated = 0;               // 20261031 ZJH 本次实际新建的个数
        // 20261031 ZJH 建够 nCount 个或到上限为止
        while (nCreated < nCount && static_cast<int>(m_vecOwned.size()) < m_nMaxSize) {
            std::unique_ptr<T> pNew = m_factory();  // 20261031 ZJH 用工厂建新对象
            if (!pNew) break;                       // 20261031 ZJH 工厂建不出来就停
            m_vecFree.push_back(pNew.get());        // 20261031 ZJH 新对象直接进空闲栈
            m_vecOwned.push_back(std::move(pNew));  // 20261031 ZJH 所有权交给池
            ++nCreated;  // 20261031 ZJH 新建数加一
        }
        m_stats.nTotal = static_cast<int>(m_vecOwned.size());  // 20261031 ZJH 更新已创建数
        m_stats.nFree  = static_cast<int>(m_vecFree.size());   // 20261031 ZJH 更新空闲数
        return nCreated;  // 20261031 ZJH 返回实际新建数
    }

    Stats stats() const { QMutexLocker locker(&m_mutex); return m_stats; }  // 20261031 ZJH 统计快照（持锁拷一份）

private:
    const int                       m_nMaxSize;   // 20261031 ZJH 最多创建的对象数，构造时定死
    Factory                         m_factory;    // 20261031 ZJH 新建对象的工厂
    ResetFn                         m_reset;      // 20261031 ZJH 归还时的复位钩子，可为空
    std::vector<std::unique_ptr<T>> m_vecOwned;   // 所有权
    std::vector<T*>                 m_vecFree;    // 空闲栈，后进先出
    std::unordered_set<T*>          m_setInUse;   // 借出中，用来拒绝外来与重复归还
    mutable QMutex                  m_mutex;      // 20261031 ZJH 护住对象表、空闲栈、借出表与统计（复位钩子在锁外调）。const 方法也要加锁，故用「mutable」
    Stats                           m_stats;      // 20261031 ZJH 统计量，借还时同步更新
};

// 20260902 ZJH RAII 句柄：离开作用域自动归还，算子里借了忘还这种事从语法上消灭
// 20260902 ZJH 池必须比它发出的所有句柄与裸指针活得久；句柄在池析构后归还等于对已释放内存调用 release
template <typename T>
struct PoolReleaser {
    ObjectPool<T>* pPool = nullptr;  // 20261031 ZJH 要归还到的池
    void operator()(T* pObj) const { if (pPool && pObj) pPool->release(pObj); }  // 20261031 ZJH 句柄析构时调：池与对象都在才归还
};

// 20261031 ZJH 借到的对象的 RAII 句柄类型，析构时自动归还
template <typename T>
using PoolHandle = std::unique_ptr<T, PoolReleaser<T>>;

// 20261031 ZJH 借一个对象并包进 RAII 句柄，池空时句柄为空
template <typename T>
PoolHandle<T> acquireHandle(ObjectPool<T>& pool) {
    return PoolHandle<T>(pool.acquire(), PoolReleaser<T>{&pool});  // 20261031 ZJH 池空时 acquire 返回空，句柄也就是空的
}

}
