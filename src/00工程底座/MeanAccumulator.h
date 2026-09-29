#pragma once
// 20260929 ZJH 规范审查 P0-3：平均耗时累加器。工位统计的 nAvgUs（StationRunner）与无头每节点 avgUs（HeadlessRunner）共用，
// 两处原来各自手写 avg += (x - avg) / n 的整数增量均值：除法向零截断，n 超过单帧偏差的微秒数之后增量恒为 0，均值冻住
// （用例实测：前十万帧 50 ms、后三十万帧 70 ms，旧写法停在 50.013 ms，真值 65.004 ms）。
// 改成「累计总和 / 样本数」，取值时才除并四舍五入。qint64 总和的余量：50 ms × 86.4 万帧/天 ≈ 4.3e10 us/天，
// 离 9.2e18 的上限还有两亿天。header-only：值语义的小件，跟 LatencyHistogram 一样留在底座静态库
#include <QtGlobal>

namespace quartz::foundation {

class MeanAccumulator {
public:
    // 20260929 ZJH 记一个样本（微秒）
    void add(qint64 nValue) {
        m_nSum += nValue;   // 累计总和，除法留到取值时做，不在累加时丢精度
        ++m_nCount;         // 样本数
    }
    // 20260929 ZJH 已记的样本数
    qint64 count() const { return m_nCount; }
    // 20260929 ZJH 当前均值（四舍五入到整数微秒）；一个样本都没有时为 0
    qint64 mean() const {
        if (m_nCount <= 0) return 0;                        // 还没有样本
        const qint64 nHalf = m_nCount / 2;                  // 四舍五入用的半个除数
        return m_nSum >= 0 ? (m_nSum + nHalf) / m_nCount    // 非负总和：加半个再除
                           : (m_nSum - nHalf) / m_nCount;   // 负总和（耗时不会为负，留着让语义对称）
    }

private:
    qint64 m_nSum = 0;     // 样本总和（微秒）
    qint64 m_nCount = 0;   // 样本数
};

}   // namespace quartz::foundation
