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
    using Factory = std::function<std::unique_ptr<T>()>;
    using ResetFn = std::function<void(T&)>;
    struct Stats {
        int     nTotal    = 0;   // 已创建
        int     nFree     = 0;   // 在池里
        int     nUsed     = 0;   // 借出中
        int     nPeakUsed = 0;   // 历史最大借出
        quint64 nFailed   = 0;   // 借不到的次数
    };

    ObjectPool(int nMaxSize, Factory factory, ResetFn reset = nullptr)
        : m_nMaxSize(nMaxSize < 1 ? 1 : nMaxSize)
        , m_factory(std::move(factory))
        , m_reset(std::move(reset)) {}

    ObjectPool(const ObjectPool&) = delete;
    ObjectPool& operator=(const ObjectPool&) = delete;

    ~ObjectPool() {
        // 20260902 ZJH 与 ByteBlockPool 对称：还有对象在外面就释放池，等于给使用者留野指针；这里只能告警不能阻止
        if (!m_setInUse.empty()) qWarning("ObjectPool destroyed with %d objects still in use", static_cast<int>(m_setInUse.size()));
    }

    T* acquire() {
        QMutexLocker locker(&m_mutex);
        T* pObj = nullptr;
        if (!m_vecFree.empty()) {
            pObj = m_vecFree.back();
            m_vecFree.pop_back();
        } else if (static_cast<int>(m_vecOwned.size()) < m_nMaxSize) {
            std::unique_ptr<T> pNew = m_factory();
            if (!pNew) { ++m_stats.nFailed; return nullptr; }
            pObj = pNew.get();
            m_vecOwned.push_back(std::move(pNew));
            m_stats.nTotal = static_cast<int>(m_vecOwned.size());
        } else {
            ++m_stats.nFailed;
            return nullptr;
        }
        m_setInUse.insert(pObj);
        m_stats.nUsed = static_cast<int>(m_setInUse.size());
        m_stats.nFree = static_cast<int>(m_vecFree.size());
        if (m_stats.nUsed > m_stats.nPeakUsed) m_stats.nPeakUsed = m_stats.nUsed;
        return pObj;
    }

    // 20260902 ZJH 只收自己人：外来指针与重复归还返回 false，绝不 push 进空闲栈（那会让两个人借到同一个对象）
    bool release(T* pObj) {
        if (!pObj) return false;
        {
            QMutexLocker locker(&m_mutex);
            if (m_setInUse.erase(pObj) == 0) return false;
        }
        if (m_reset) {
            try { m_reset(*pObj); }                        // reset 可能不便宜，放锁外
            catch (...) {}   // 20260902 ZJH reset 抛异常也必须把对象放回空闲栈：否则槽位永久丢失，池慢慢变成只返回 nullptr；S0-b 接 Logger 后在此记 Warn
        }
        QMutexLocker locker(&m_mutex);
        m_vecFree.push_back(pObj);
        m_stats.nUsed = static_cast<int>(m_setInUse.size());
        m_stats.nFree = static_cast<int>(m_vecFree.size());
        return true;
    }

    // 20260902 ZJH 启动时提前创建，返回实际新建数；不超过上限：首次借用不该付创建的延迟
    int preheat(int nCount) {
        QMutexLocker locker(&m_mutex);
        int nCreated = 0;
        while (nCreated < nCount && static_cast<int>(m_vecOwned.size()) < m_nMaxSize) {
            std::unique_ptr<T> pNew = m_factory();
            if (!pNew) break;
            m_vecFree.push_back(pNew.get());
            m_vecOwned.push_back(std::move(pNew));
            ++nCreated;
        }
        m_stats.nTotal = static_cast<int>(m_vecOwned.size());
        m_stats.nFree  = static_cast<int>(m_vecFree.size());
        return nCreated;
    }

    Stats stats() const { QMutexLocker locker(&m_mutex); return m_stats; }

private:
    const int                       m_nMaxSize;
    Factory                         m_factory;
    ResetFn                         m_reset;
    std::vector<std::unique_ptr<T>> m_vecOwned;   // 所有权
    std::vector<T*>                 m_vecFree;    // 空闲栈，后进先出
    std::unordered_set<T*>          m_setInUse;   // 借出中，用来拒绝外来与重复归还
    mutable QMutex                  m_mutex;
    Stats                           m_stats;
};

// 20260902 ZJH RAII 句柄：离开作用域自动归还，算子里借了忘还这种事从语法上消灭
// 20260902 ZJH 池必须比它发出的所有句柄与裸指针活得久；句柄在池析构后归还等于对已释放内存调用 release
template <typename T>
struct PoolReleaser {
    ObjectPool<T>* pPool = nullptr;
    void operator()(T* pObj) const { if (pPool && pObj) pPool->release(pObj); }
};

template <typename T>
using PoolHandle = std::unique_ptr<T, PoolReleaser<T>>;

template <typename T>
PoolHandle<T> acquireHandle(ObjectPool<T>& pool) {
    return PoolHandle<T>(pool.acquire(), PoolReleaser<T>{&pool});
}

}
