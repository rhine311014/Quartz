#pragma once
#include <QtGlobal>
#include <array>
#include <bit>
#include <cmath>

namespace quartz::foundation {

// 20260913 ZJH 延迟分桶直方图（HC1 设计 §3.1）：HdrHistogram 式对数-线性分桶，值的单位是微秒。
//
// 为什么不用 P² 五标记在线估计（总体计划 M3-T5 原写的是 Percentile.h）：产线延迟是典型的**双峰加长尾**
// ——绝大多数帧 5 ms，偶尔一帧 300 ms（缺页、HALCON 内部重分配、磁盘抖动）。P² 的标记会被长尾拖着走，
// 而且**给不出误差上界**；分桶的误差上界只取决于桶宽，与分布形状无关，还顺带给出精确的 max 与溢出计数。
// 代价是每个直方图 kBucketCount×4 ≈ 6.9 KB，运行期零分配、零系统调用。
//
// 分桶布局：
//   低段 [0,128) —— 每 1 µs 一桶，**完全精确**，下标就是值本身；
//   高段 v ≥ 128 —— 按 2 的幂分段，每段 64 个子桶。e = v 的最高位序号（≥7），
//                   idx = 128 + (e-7)×64 + ((v >> (e-6)) & 63)。
//   段上界封顶 e = kMaxExponent；更大的值落顶桶并计 m_nOverflow——正常流程不可能出现，
//   出现了必须能看见，而不是被静默截断成一个看着正常的数。
// 每段桶宽为该段下界的 1/64，quantile() 返回桶中点 ⇒ 相对误差 ≤ 1/128 ≈ 0.78%（低段为 0）。
//
// 线程安全：**没有**。调用方自己保证互斥（StationRunner 把 record 与读分位数都放进它既有的 m_mutex
// 临界区）。刻意不自带锁：它要被塞进别人已经有的临界区，自带锁只会多一次无谓的原子操作，
// 还会诱使调用方以为「分位数与计数量各自加锁」是安全的——那会读到半截快照
class LatencyHistogram {
public:
    static constexpr int    kSubBucketBits  = 7;                        // 低段位数
    static constexpr int    kSubBucketCount = 1 << kSubBucketBits;      // 128，低段桶数
    static constexpr int    kSubHalfCount   = kSubBucketCount / 2;      // 64，高段每段的子桶数
    static constexpr int    kMaxExponent    = 31;                       // 高段最高的 2 的幂次
    // 128 + 25×64 = 1728 个桶，quint32 计数 ⇒ 6912 字节
    static constexpr int    kBucketCount    = kSubBucketCount + (kMaxExponent - kSubBucketBits + 1) * kSubHalfCount;
    static constexpr qint64 kMaxTrackedUs   = (qint64{1} << (kMaxExponent + 1)) - 1;   // 2^32-1 µs ≈ 71.6 min

    // 20260913 ZJH 负值当 0：调用方算时间差时偶尔会拿到负数（时钟回拨、两个纪元相减），
    // 不做这一步就会被 bit_width 当成巨大的无符号数，落进顶桶把 P99 彻底污染
    void record(qint64 nValueUs) {
        const qint64 nValue = nValueUs > 0 ? nValueUs : 0;
        if (m_nCount == 0 || nValue < m_nMin) m_nMin = nValue;   // 首条要同时定 min 与 max，不能只比大小
        if (nValue > m_nMax) m_nMax = nValue;
        if (nValue > kMaxTrackedUs) ++m_nOverflow;                // 封顶的是分桶；m_nMax 上面已经记了精确值
        ++m_arrCounts[static_cast<size_t>(bucketOf(nValue))];
        ++m_nCount;
    }

    // 20260913 ZJH dP 夹到 [0,1]；秩取 ceil(dP×N) 再夹到 [1,N]，与 TestLatencyHistogram 里的离线算法
    // 用同一个秩定义——秩定义不同的话，比对出的误差里会混进「差一个样本」的噪声。
    // 返回命中桶的中点：低段桶宽为 1，中点就是值本身，因此低段完全精确
    qint64 quantile(double dP) const {
        if (m_nCount == 0) return 0;
        const double dClamped = dP < 0.0 ? 0.0 : (dP > 1.0 ? 1.0 : dP);
        quint64 nRank = static_cast<quint64>(std::ceil(dClamped * static_cast<double>(m_nCount)));
        if (nRank < 1) nRank = 1;
        if (nRank > m_nCount) nRank = m_nCount;
        quint64 nSeen = 0;
        for (int i = 0; i < kBucketCount; ++i) {
            nSeen += m_arrCounts[static_cast<size_t>(i)];
            if (nSeen >= nRank) {
                const qint64 nLo = bucketLow(i);
                const qint64 nHi = bucketHigh(i);
                const qint64 nMid = nLo + (nHi - nLo) / 2;   // 桶中点：误差居中，不一边倒
                // 20260913 ZJH 夹回**实测**区间。桶中点是对「落在这个桶里的那些值」的估计，
                // 实测值却可能贴着桶的某一端：单条样本 320 落进桶 [320,323]，中点 321 就比实测最大值还大，
                // 于是 StationStats 的 nP99Us <= nMaxUs 被打破，界面上会出现「P99 9.1 ms / max 9.0 ms」
                // 这种自相矛盾的显示。夹紧只会让估计更靠近某个**真实出现过**的值，误差上界不因此变差。
                // （这个缺陷是 HC1-T3 的全量回归真炸出来的，不是事后设想的；TestLatencyHistogram 里
                //  「分位数绝不超出实测的 [min,max] 区间」那条用例把两个方向都钉住了）
                return nMid < m_nMin ? m_nMin : (nMid > m_nMax ? m_nMax : nMid);
            }
        }
        return m_nMax;   // 不可达（秩已夹进总数之内），留作纵深防御
    }

    qint64  max() const { return m_nMax; }
    qint64  min() const { return m_nMin; }
    quint64 count() const { return m_nCount; }
    quint64 overflow() const { return m_nOverflow; }
    void    reset() {
        m_arrCounts.fill(0);
        m_nCount = 0;
        m_nOverflow = 0;
        m_nMax = 0;
        m_nMin = 0;
    }

    // 20260913 ZJH 下标换算三件套做成静态：测试要能脱开实例直接钉住布局本身（相邻桶首尾相接、
    // 每个桶的上下界都映射回自己）。缝会让某些值无处可去，重叠会让同一个值有两个下标，
    // 这两种错都不会被分位数用例抓到，只能靠直接比对布局
    static int bucketOf(qint64 nValue) {
        if (nValue < kSubBucketCount) return static_cast<int>(nValue < 0 ? 0 : nValue);   // 低段：下标即值
        if (nValue > kMaxTrackedUs) return kBucketCount - 1;                               // 超上界：顶桶
        const int nExp = std::bit_width(static_cast<quint64>(nValue)) - 1;                 // 最高位序号，≥7
        const int nShift = nExp - (kSubBucketBits - 1);                                    // = e-6，≥1
        const int nSub = static_cast<int>((nValue >> nShift) & (kSubHalfCount - 1));       // 去掉隐含首位后的高 6 位
        return kSubBucketCount + (nExp - kSubBucketBits) * kSubHalfCount + nSub;
    }
    static qint64 bucketLow(int nIdx) {
        if (nIdx < kSubBucketCount) return nIdx;
        const int nOff = nIdx - kSubBucketCount;
        const int nExp = kSubBucketBits + nOff / kSubHalfCount;   // 该桶所属的 2 的幂次
        const int nSub = nOff % kSubHalfCount;
        return (static_cast<qint64>(kSubHalfCount) + nSub) << (nExp - (kSubBucketBits - 1));   // 补回隐含首位
    }
    static qint64 bucketHigh(int nIdx) {
        if (nIdx < kSubBucketCount) return nIdx;   // 低段桶宽为 1，上下界相同
        const int nOff = nIdx - kSubBucketCount;
        const int nExp = kSubBucketBits + nOff / kSubHalfCount;
        return bucketLow(nIdx) + (qint64{1} << (nExp - (kSubBucketBits - 1))) - 1;
    }

private:
    std::array<quint32, kBucketCount> m_arrCounts{};   // 值初始化清零；运行期只自增，绝不分配
    quint64 m_nCount    = 0;   // 累计记录条数
    quint64 m_nOverflow = 0;   // 超过 kMaxTrackedUs 的条数
    qint64  m_nMax      = 0;   // 精确最大值，不受分桶封顶影响
    qint64  m_nMin      = 0;   // 精确最小值
};

}
