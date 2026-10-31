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
        const qint64 nValue = nValueUs > 0 ? nValueUs : 0;       // 20261031 ZJH 负值当 0
        if (m_nCount == 0 || nValue < m_nMin) m_nMin = nValue;   // 首条要同时定 min 与 max，不能只比大小
        if (nValue > m_nMax) m_nMax = nValue;                     // 20261031 ZJH 更新精确最大值
        if (nValue > kMaxTrackedUs) ++m_nOverflow;                // 封顶的是分桶；m_nMax 上面已经记了精确值
        ++m_arrCounts[static_cast<size_t>(bucketOf(nValue))];     // 20261031 ZJH 对应桶的计数加一
        ++m_nCount;  // 20261031 ZJH 总条数加一
    }

    // 20260913 ZJH dP 夹到 [0,1]；秩取 ceil(dP×N) 再夹到 [1,N]，与 TestLatencyHistogram 里的离线算法
    // 用同一个秩定义——秩定义不同的话，比对出的误差里会混进「差一个样本」的噪声。
    // 返回命中桶的中点：低段桶宽为 1，中点就是值本身，因此低段完全精确
    qint64 quantile(double dP) const {
        if (m_nCount == 0) return 0;  // 20261031 ZJH 还没有样本：返回 0
        const double dClamped = dP < 0.0 ? 0.0 : (dP > 1.0 ? 1.0 : dP);  // 20261031 ZJH dP 夹到 [0,1]
        // 20261031 ZJH 秩取 ceil(dP×N)：要找的是从小到大第几个样本
        quint64 nRank = static_cast<quint64>(std::ceil(dClamped * static_cast<double>(m_nCount)));
        if (nRank < 1) nRank = 1;     // 20261031 ZJH 秩下限夹到 1
        if (nRank > m_nCount) nRank = m_nCount;  // 20261031 ZJH 秩上限夹到 N
        quint64 nSeen = 0;                       // 20261031 ZJH 已累计扫过的样本数
        // 20261031 ZJH 从小到大逐桶累加，找第 nRank 个样本落在哪一桶
        for (int i = 0; i < kBucketCount; ++i) {
            nSeen += m_arrCounts[static_cast<size_t>(i)];  // 20261031 ZJH 累加这一桶的样本数
            // 20261031 ZJH 第 nRank 个样本落在这一桶
            if (nSeen >= nRank) {
                const qint64 nLo = bucketLow(i);             // 20261031 ZJH 该桶下界
                const qint64 nHi = bucketHigh(i);            // 20261031 ZJH 该桶上界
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

    qint64  max() const { return m_nMax; }  // 20261031 ZJH 精确最大值
    qint64  min() const { return m_nMin; }  // 20261031 ZJH 精确最小值
    quint64 count() const { return m_nCount; }  // 20261031 ZJH 累计记录条数
    quint64 overflow() const { return m_nOverflow; }  // 20261031 ZJH 超出封顶的条数
    // 20261031 ZJH 清空：全部桶与统计量归零
    void    reset() {
        m_arrCounts.fill(0);                    // 20261031 ZJH 全部桶计数清零
        m_nCount = 0;  // 20261031 ZJH 条数清零
        m_nOverflow = 0;                        // 20261031 ZJH 溢出计数清零
        m_nMax = 0;    // 20261031 ZJH 最大值清零
        m_nMin = 0;    // 20261031 ZJH 最小值清零（下一条首样本会重新定）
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
        return kSubBucketCount + (nExp - kSubBucketBits) * kSubHalfCount + nSub;           // 20261031 ZJH 高段：低段之后，按段号与段内子桶号算下标
    }
    // 20261031 ZJH 桶下标 → 该桶能装的最小值
    static qint64 bucketLow(int nIdx) {
        if (nIdx < kSubBucketCount) return nIdx;                  // 20261031 ZJH 低段：下界就是下标本身
        const int nOff = nIdx - kSubBucketCount;                  // 20261031 ZJH 在高段里的偏移
        const int nExp = kSubBucketBits + nOff / kSubHalfCount;   // 该桶所属的 2 的幂次
        const int nSub = nOff % kSubHalfCount;                    // 20261031 ZJH 段内第几个子桶
        return (static_cast<qint64>(kSubHalfCount) + nSub) << (nExp - (kSubBucketBits - 1));   // 补回隐含首位
    }
    // 20261031 ZJH 桶下标 → 该桶能装的最大值
    static qint64 bucketHigh(int nIdx) {
        if (nIdx < kSubBucketCount) return nIdx;   // 低段桶宽为 1，上下界相同
        const int nOff = nIdx - kSubBucketCount;   // 20261031 ZJH 在高段里的偏移
        const int nExp = kSubBucketBits + nOff / kSubHalfCount;  // 20261031 ZJH 该桶所属的 2 的幂次
        return bucketLow(nIdx) + (qint64{1} << (nExp - (kSubBucketBits - 1))) - 1;  // 20261031 ZJH 下界加桶宽再减 1，桶宽是 2 的 (e-6) 次方
    }

private:
    std::array<quint32, kBucketCount> m_arrCounts{};   // 值初始化清零；运行期只自增，绝不分配
    quint64 m_nCount    = 0;   // 累计记录条数
    quint64 m_nOverflow = 0;   // 超过 kMaxTrackedUs 的条数
    qint64  m_nMax      = 0;   // 精确最大值，不受分桶封顶影响
    qint64  m_nMin      = 0;   // 精确最小值
};

}
