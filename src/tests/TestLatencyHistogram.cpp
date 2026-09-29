#include "LatencyHistogram.h"
#include "MeanAccumulator.h"   // 20260929 ZJH 规范审查 P0-3
#include <doctest/doctest.h>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <cstdlib>   // 20260929 ZJH std::llabs
#include <functional>
#include <random>

using quartz::foundation::LatencyHistogram;
using quartz::foundation::MeanAccumulator;

// 20260929 ZJH 规范审查 P0-3：原来 StationRunner / HeadlessRunner 用 avg += (x - avg) / n 的整数增量均值，除法向零截断——
// n 超过单帧偏差的微秒数之后增量恒为 0，均值就冻住了。10 帧/秒跑一小时（n = 36000）之后，36 ms 以内的变化全被吞掉。
// 现场形态：7×24 跑到第十万帧节拍从 50 ms 劣化到 70 ms，统计面板「平均 ms」还停在 50
TEST_CASE("MeanAccumulator 规范审查 P0-3: 长序列里节拍劣化，均值要跟上，不能冻住") {
    MeanAccumulator acc;
    long double ldSum = 0;                                  // 用长浮点独立算真值
    for (int i = 0; i < 100000; ++i) {                      // 前十万帧：50 ms 上下小幅抖动（0..30 us）
        const qint64 nUs = 50000 + (i % 7) * 5;
        acc.add(nUs);
        ldSum += nUs;
    }
    for (int i = 0; i < 300000; ++i) {                      // 后三十万帧：劣化到 70 ms
        acc.add(70000);
        ldSum += 70000;
    }
    const qint64 nExpected = static_cast<qint64>(std::llround(ldSum / 400000.0L));   // 真值约 65004
    CHECK(acc.count() == 400000);
    INFO("mean=", acc.mean(), " expected=", nExpected);
    CHECK(std::llabs(acc.mean() - nExpected) <= 1);
}

TEST_CASE("MeanAccumulator 规范审查 P0-3: 空为 0；四舍五入而不是向零截断") {
    MeanAccumulator acc;
    CHECK(acc.count() == 0);
    CHECK(acc.mean() == 0);
    acc.add(1);
    acc.add(2);                                             // 1.5 → 2
    CHECK(acc.mean() == 2);
    acc.add(8);                                             // 11 / 3 = 3.67 → 4
    CHECK(acc.mean() == 4);
}

// 20260913 ZJH 离线精确分位数：拷贝后排序，按 ceil(p*N) 取第几个（1 基）。与直方图内部用同一个秩定义，
// 两边秩定义不同的话，误差里会混进「差一个样本」的噪声，就没法判断误差到底是分桶引起的还是口径引起的
static qint64 exactQuantile(QVector<qint64> vec, double dP) {
    std::sort(vec.begin(), vec.end());
    const int nRank = std::max(1, static_cast<int>(std::ceil(dP * vec.size())));   // 秩至少是 1
    return vec[std::min<int>(nRank, static_cast<int>(vec.size())) - 1];            // 夹到 N 以内再转 0 基
}

TEST_CASE("直方图：低段每微秒一桶，完全精确") {
    LatencyHistogram hist;
    for (qint64 v = 0; v < 128; ++v) hist.record(v);   // 低段 [0,128) 每个值各一条
    CHECK(hist.count() == 128);
    // 低段桶宽为 1，中点就是值本身，任何分位数都应当逐值精确
    for (qint64 v = 0; v < 128; ++v) {
        const double dP = static_cast<double>(v + 1) / 128.0;   // 第 v+1 条的分位点
        CHECK(hist.quantile(dP) == v);
    }
    CHECK(hist.min() == 0);
    CHECK(hist.max() == 127);
}

TEST_CASE("直方图：分段边界的桶归属连续、不重不漏") {
    // 127/128 分属低段末桶与高段首桶；255/256 跨一个 2 的幂。三处都必须落进各自那一个桶里
    LatencyHistogram a, b, c, d;
    a.record(127);
    b.record(128);
    c.record(255);
    d.record(256);
    CHECK(a.quantile(0.5) == 127);    // 低段，精确
    CHECK(b.quantile(0.5) >= 128);    // 桶 [128,129] 的中点
    CHECK(b.quantile(0.5) <= 129);
    CHECK(c.quantile(0.5) >= 254);    // 桶 [254,255]
    CHECK(c.quantile(0.5) <= 255);
    CHECK(d.quantile(0.5) >= 256);    // 桶 [256,259]
    CHECK(d.quantile(0.5) <= 259);

    // 20260913 ZJH 布局本身也要钉住：相邻桶必须首尾相接，不留缝也不重叠。
    // 缝会让某些值无处可去，重叠会让同一个值有两个下标，两种错都不会被上面的分位数用例抓到
    for (int i = 1; i < LatencyHistogram::kBucketCount; ++i) {
        CHECK(LatencyHistogram::bucketLow(i) == LatencyHistogram::bucketHigh(i - 1) + 1);
    }
    // 每个桶的下界与上界都要映射回它自己，否则 record 与 quantile 会用不同的桶
    for (int i = 0; i < LatencyHistogram::kBucketCount; ++i) {
        CHECK(LatencyHistogram::bucketOf(LatencyHistogram::bucketLow(i)) == i);
        CHECK(LatencyHistogram::bucketOf(LatencyHistogram::bucketHigh(i)) == i);
    }
}

TEST_CASE("直方图：四种分布下与离线排序的相对误差不超过 1%") {
    // 20260913 ZJH 产线延迟是双峰加长尾，不是单峰平滑分布——这正是不用 P² 五标记估计而用分桶的理由
    // （设计 §3.1）。四种分布各跑一遍，P50/P95/P99 三个分位数逐一与离线排序比对
    std::mt19937 gen(20260913);   // 固定种子：跑间可复现
    QVector<qint64> vec;
    LatencyHistogram hist;

    auto runOne = [&](const char* strName, const std::function<qint64()>& draw) {
        hist.reset();
        vec.clear();
        vec.reserve(200000);
        for (int i = 0; i < 200000; ++i) {
            const qint64 v = draw();
            vec.push_back(v);
            hist.record(v);
        }
        for (double dP : {0.50, 0.95, 0.99}) {
            const qint64 nExact = exactQuantile(vec, dP);
            const qint64 nEst = hist.quantile(dP);
            const double dRel = nExact > 0 ? std::abs(static_cast<double>(nEst - nExact)) / static_cast<double>(nExact) : 0.0;
            INFO(strName << " p=" << dP << " exact=" << nExact << " est=" << nEst << " rel=" << dRel);
            CHECK(dRel <= 0.01);
        }
    };

    {   // 均匀：1 ms 到 20 ms
        std::uniform_int_distribution<int> dist(1000, 20000);
        runOne("uniform", [&] { return static_cast<qint64>(dist(gen)); });
    }
    {   // 对数正态：中位数约 5 ms，右偏
        std::lognormal_distribution<double> dist(std::log(5000.0), 0.4);
        runOne("lognormal", [&] { return static_cast<qint64>(dist(gen)); });
    }
    {   // 双峰：95% 落在 5 ms，5% 落在 80 ms（换型、重载那一类）
        std::uniform_int_distribution<int> pick(0, 99);
        std::uniform_int_distribution<int> lo(4500, 5500), hi(75000, 85000);
        runOne("bimodal", [&] { return static_cast<qint64>(pick(gen) < 95 ? lo(gen) : hi(gen)); });
    }
    {   // 长尾：99% 落在 5 ms，1% 落在 300 ms（缺页、内部重分配）
        std::uniform_int_distribution<int> pick(0, 999);
        std::uniform_int_distribution<int> lo(4800, 5200), tail(280000, 320000);
        runOne("longtail", [&] { return static_cast<qint64>(pick(gen) < 990 ? lo(gen) : tail(gen)); });
    }
}

TEST_CASE("直方图：空、负值、溢出与 reset") {
    LatencyHistogram hist;
    // 空直方图：分位数与极值都是 0，不能读越界
    CHECK(hist.count() == 0);
    CHECK(hist.quantile(0.99) == 0);
    CHECK(hist.max() == 0);
    CHECK(hist.min() == 0);

    hist.record(-5);   // 负值当 0，不能被当成巨大的无符号下标
    CHECK(hist.count() == 1);
    CHECK(hist.quantile(0.5) == 0);
    CHECK(hist.min() == 0);

    const qint64 nHuge = LatencyHistogram::kMaxTrackedUs / 2 * 5;   // 稳稳超过上界
    hist.record(nHuge);
    CHECK(hist.overflow() == 1);
    CHECK(hist.max() == nHuge);   // max 记精确值：封顶的是分桶，不是事实

    hist.reset();
    CHECK(hist.count() == 0);
    CHECK(hist.overflow() == 0);
    CHECK(hist.max() == 0);
    CHECK(hist.min() == 0);
}

TEST_CASE("直方图：分位数绝不超出实测的 [min, max] 区间") {
    // 20260913 ZJH 这条是 HC1-T3 全量回归里真炸出来的缺陷（P99=321 > max=320）。
    // 根因：quantile() 返回**桶中点**，而实测值可能落在桶的低端——320 落进桶 [320,323]，
    // 中点 321 就比实测最大值还大。界面上显示「P99 9.1 ms / max 9.0 ms」是自相矛盾的，
    // 而且 StationStats 的 nP99Us <= nMaxUs 这条不变量会被打破。
    // 桶中点本身没错（它让误差居中而不是一边倒），错在**没有夹回实测区间**。
    {
        LatencyHistogram hist;
        hist.record(320);                       // 桶 [320,323] 的下界，中点 321
        CHECK(hist.max() == 320);
        CHECK(hist.quantile(0.99) <= hist.max());
        CHECK(hist.quantile(0.99) >= hist.min());
        CHECK(hist.quantile(0.50) == 320);      // 只有一条样本，分位数只能是它本身
    }
    {
        LatencyHistogram hist;
        hist.record(323);                       // 同一个桶的**上界**，中点 321 反过来比实测最小值还小
        CHECK(hist.min() == 323);
        CHECK(hist.quantile(0.01) >= hist.min());
        CHECK(hist.quantile(0.50) == 323);
    }
    {
        // 一批落在同一个宽桶里的值：任何分位数都必须落在实测区间内
        LatencyHistogram hist;
        for (qint64 v : {100000LL, 100001LL, 131071LL}) hist.record(v);
        for (double dP : {0.0, 0.25, 0.5, 0.75, 0.95, 0.99, 1.0}) {
            const qint64 nQ = hist.quantile(dP);
            INFO("p=" << dP << " q=" << nQ << " min=" << hist.min() << " max=" << hist.max());
            CHECK(nQ >= hist.min());
            CHECK(nQ <= hist.max());
        }
    }
}

TEST_CASE("直方图：分位数入参越界被夹紧") {
    LatencyHistogram hist;
    for (qint64 v = 1; v <= 100; ++v) hist.record(v);
    CHECK(hist.quantile(0.0) == 1);      // 夹到最小的那一条
    CHECK(hist.quantile(1.0) == 100);
    CHECK(hist.quantile(-1.0) == 1);     // 负数夹到 0
    CHECK(hist.quantile(7.0) == 100);    // 大于 1 夹到 1
}
