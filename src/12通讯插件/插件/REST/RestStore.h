#pragma once
// 20261020 ZJH Q15e-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R3，取舍 E-b）：REST 插件的内存数据库（header-only 纯逻辑）。
// 照 MERLIC REST 插件的 In-Memory Database：一个库存一类东西（动作 / 作业 / 事件 / 结果 / 错误），按号从小到大排；容量按存的 JSON 字节数算，
// 超了按保留率从最旧的开始丢（MERLIC：缺省留 70 %）；分页照 MERLIC 的 OpenAPI：limit 1–1000、after / before 开区间、direction 定从哪头取与返回次序。
// 另有事件会话号（UUID v4）：每次起实例换一个，客户端靠它发现库被清空、号重新开始
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace quartz::reststore {

constexpr std::size_t kEntryOverhead = 64;   // 20261020 ZJH 每条的固定开销（字节，计容量用：防一大堆极小条目不占容量）
constexpr int kMaxLimit = 1000;              // 20261020 ZJH 一页最多多少条（MERLIC 的 QueryLimit 上限）

// 20261020 ZJH 一条记录
struct Entry {
    unsigned long long nId = 0;     // 20261020 ZJH 号（库里唯一、从小到大）
    long long          nRecipe = -1;   // 20261020 ZJH 配方号（按配方筛用；-1 = 不相干）
    long long          nJob = -1;      // 20261020 ZJH 作业号（按作业筛用；-1 = 不相干）
    std::string        strJson;     // 20261020 ZJH 这一条的 JSON（应答里原样拼）
};

// 20261020 ZJH 一次分页查询
struct PageQuery {
    int                nLimit = 0;         // 20261020 ZJH 最多多少条（1–1000）
    bool               bHasAfter = false;  // 20261020 ZJH 给了 after
    unsigned long long nAfter = 0;         // 20261020 ZJH 只要号 > after 的
    bool               bHasBefore = false; // 20261020 ZJH 给了 before
    unsigned long long nBefore = 0;        // 20261020 ZJH 只要号 < before 的
    bool               bOldToNew = false;  // 20261020 ZJH 真 = 从最旧的取、从旧到新排；假（缺省 new_to_old）= 从最新的取、从新到旧排
};

// 20261020 ZJH 一个库
class Store {
public:
    // 20261020 ZJH nCapacityBytes = 容量；nRetainPercent = 回收后留下多少（%）
    Store(std::size_t nCapacityBytes = 1024 * 1024, int nRetainPercent = 70) { configure(nCapacityBytes, nRetainPercent); }

    // 20261020 ZJH 改容量与保留率（起实例时按参数设；超了当场回收）
    void configure(std::size_t nCapacityBytes, int nRetainPercent) {
        m_nCapacity = nCapacityBytes < 1 ? 1 : nCapacityBytes;
        m_nRetainPercent = nRetainPercent < 0 ? 0 : (nRetainPercent > 100 ? 100 : nRetainPercent);
        reclaim();
    }

    // 20261020 ZJH 放一条：号已在 → 换掉（作业 / 动作的状态会变）；号比现有的都大 → 追加；否则按号插进去（不该有：号只增）
    void put(Entry e) {
        const auto it = std::lower_bound(m_deq.begin(), m_deq.end(), e.nId, [](const Entry& x, unsigned long long n) { return x.nId < n; });   // 20261020 ZJH 第一个号 >= 它的
        if (it != m_deq.end() && it->nId == e.nId) {
            m_nBytes -= sizeOf(*it);
            m_nBytes += sizeOf(e);
            *it = std::move(e);
        } else {
            m_nBytes += sizeOf(e);
            m_deq.insert(it, std::move(e));
        }
        reclaim();
    }

    // 20261020 ZJH 按号找（没有 = nullptr；回收掉的也是 nullptr）
    const Entry* find(unsigned long long nId) const {
        const auto it = std::lower_bound(m_deq.begin(), m_deq.end(), nId, [](const Entry& x, unsigned long long n) { return x.nId < n; });
        return (it != m_deq.end() && it->nId == nId) ? &*it : nullptr;
    }

    // 20261020 ZJH 分页：先按 after / before 开区间截出范围（号有序：二分），再按 fnKeep 筛，从 direction 那头取 limit 条、按那个方向排
    template <class Keep>
    std::vector<const Entry*> page(const PageQuery& q, Keep fnKeep) const {
        auto itLo = m_deq.begin();   // 20261020 ZJH 范围开头（号 > after）
        auto itHi = m_deq.end();     // 20261020 ZJH 范围结尾（号 < before）
        if (q.bHasAfter) itLo = std::upper_bound(m_deq.begin(), m_deq.end(), q.nAfter, [](unsigned long long n, const Entry& x) { return n < x.nId; });
        if (q.bHasBefore) itHi = std::lower_bound(m_deq.begin(), m_deq.end(), q.nBefore, [](const Entry& x, unsigned long long n) { return x.nId < n; });
        std::vector<const Entry*> vecOut;   // 20261020 ZJH 结果
        if (itLo >= itHi || q.nLimit <= 0) return vecOut;
        if (q.bOldToNew) {
            for (auto it = itLo; it != itHi && static_cast<int>(vecOut.size()) < q.nLimit; ++it) {
                if (fnKeep(*it)) vecOut.push_back(&*it);
            }
        } else {
            for (auto it = itHi; it != itLo && static_cast<int>(vecOut.size()) < q.nLimit;) {
                --it;
                if (fnKeep(*it)) vecOut.push_back(&*it);
            }
        }
        return vecOut;
    }
    std::vector<const Entry*> page(const PageQuery& q) const { return page(q, [](const Entry&) { return true; }); }

    // 20261020 ZJH 有没有满足条件的（按配方 / 作业查时判 404 用）
    template <class Keep>
    bool any(Keep fnKeep) const {
        return std::any_of(m_deq.begin(), m_deq.end(), fnKeep);
    }

    // 20261020 ZJH 清空（换会话）
    void clear() {
        m_deq.clear();
        m_nBytes = 0;
    }

    std::size_t size() const { return m_deq.size(); }      // 20261020 ZJH 条数
    std::size_t bytes() const { return m_nBytes; }          // 20261020 ZJH 已用字节（计容量的口径）
    unsigned long long oldestId() const { return m_deq.empty() ? 0 : m_deq.front().nId; }   // 20261020 ZJH 最旧的号（空 = 0）

private:
    static std::size_t sizeOf(const Entry& e) { return e.strJson.size() + kEntryOverhead; }

    // 20261020 ZJH 超了容量：从最旧的丢，丢到不超过「容量 × 保留率」为止（MERLIC：满了一次回收一大块，不是每条都挤）
    void reclaim() {
        if (m_nBytes <= m_nCapacity) return;
        const std::size_t nTarget = m_nCapacity / 100 * static_cast<std::size_t>(m_nRetainPercent) + m_nCapacity % 100 * static_cast<std::size_t>(m_nRetainPercent) / 100;   // 20261020 ZJH 留多少（不溢出地算 容量 × 保留率 / 100）
        while (!m_deq.empty() && m_nBytes > nTarget) {
            m_nBytes -= sizeOf(m_deq.front());
            m_deq.pop_front();
        }
    }

    std::deque<Entry> m_deq;          // 20261020 ZJH 记录（按号从小到大）
    std::size_t       m_nBytes = 0;   // 20261020 ZJH 已用字节
    std::size_t       m_nCapacity = 1024 * 1024;   // 20261020 ZJH 容量
    int               m_nRetainPercent = 70;       // 20261020 ZJH 保留率
};

// 20261020 ZJH 解析分页参数（取查询参数的函数 fnGet(key, &bFound) → 值）；不对 → 假 + 原因（英文，进 400 的 message）。
// limit 必填 1–1000；after / before 非负整数；direction = new_to_old（缺省）/ old_to_new
template <class Get>
bool parsePage(Get fnGet, PageQuery* pOut, std::string* pWhy) {
    PageQuery q;   // 20261020 ZJH 结果
    // 20261020 ZJH 一个非负十进制整数（最多 19 位，防溢出）
    const auto uintOf = [](const std::string& s, unsigned long long* pN) {
        if (s.empty() || s.size() > 19) return false;
        unsigned long long n = 0;
        for (const char c : s) {
            if (c < '0' || c > '9') return false;
            n = n * 10 + static_cast<unsigned long long>(c - '0');
        }
        *pN = n;
        return true;
    };
    bool bFound = false;   // 20261020 ZJH 有没有这个参数
    const std::string strLimit = fnGet("limit", &bFound);
    unsigned long long nLimit = 0;   // 20261020 ZJH limit 的值
    if (!bFound) { *pWhy = "query parameter 'limit' is required"; return false; }
    if (!uintOf(strLimit, &nLimit) || nLimit < 1 || nLimit > static_cast<unsigned long long>(kMaxLimit)) { *pWhy = "'limit' must be an integer from 1 to 1000"; return false; }
    q.nLimit = static_cast<int>(nLimit);
    const std::string strAfter = fnGet("after", &bFound);
    if (bFound) {
        if (!uintOf(strAfter, &q.nAfter)) { *pWhy = "'after' must be a non-negative integer"; return false; }
        q.bHasAfter = true;
    }
    const std::string strBefore = fnGet("before", &bFound);
    if (bFound) {
        if (!uintOf(strBefore, &q.nBefore)) { *pWhy = "'before' must be a non-negative integer"; return false; }
        q.bHasBefore = true;
    }
    const std::string strDir = fnGet("direction", &bFound);
    if (bFound && strDir != "new_to_old" && strDir != "old_to_new") { *pWhy = "'direction' must be new_to_old or old_to_new"; return false; }
    q.bOldToNew = bFound && strDir == "old_to_new";
    *pOut = q;
    return true;
}

// 20261020 ZJH 一个 UUID v4（随机 122 位 + 版本 4 + 变体 10xx），小写 8-4-4-4-12
inline std::string newSessionId(std::uint64_t nHi, std::uint64_t nLo) {
    nHi = (nHi & 0xFFFFFFFFFFFF0FFFull) | 0x0000000000004000ull;   // 20261020 ZJH 第 13 个十六进制位 = 4（版本）
    nLo = (nLo & 0x3FFFFFFFFFFFFFFFull) | 0x8000000000000000ull;   // 20261020 ZJH 第 17 个十六进制位的高两位 = 10（变体）
    static const char* const s_hex = "0123456789abcdef";
    std::string strOut;   // 20261020 ZJH 结果
    for (int i = 0; i < 32; ++i) {
        if (i == 8 || i == 12 || i == 16 || i == 20) strOut.push_back('-');
        const std::uint64_t nWord = i < 16 ? nHi : nLo;          // 20261020 ZJH 前 16 位取高 64 位
        const int nShift = 60 - 4 * (i % 16);                    // 20261020 ZJH 这一位的移位
        strOut.push_back(s_hex[(nWord >> nShift) & 0xF]);
    }
    return strOut;
}
inline std::string newSessionId() {
    std::random_device rd;   // 20261020 ZJH 系统随机源（Windows 上是 BCryptGenRandom）
    std::mt19937_64 gen((static_cast<std::uint64_t>(rd()) << 32) ^ rd());   // 20261020 ZJH 只用来展开两个 64 位
    const std::uint64_t nHi = gen();
    const std::uint64_t nLo = gen();
    return newSessionId(nHi, nLo);
}

}   // namespace quartz::reststore
