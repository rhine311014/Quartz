// 20261103 ZJH 卡尺「自动」找边（06检测工具/00公共/EdgeScan.h，照用户 DEMO 的 vision/Caliper.cpp）的纯剖面用例。
//
// 为什么非测不可：
//   · 用户 11-03「还有找不到边的情况」——HALCON 固定 σ + 固定阈值在纹理强 / 边弱时找错或找不到；自动档按信噪比 + 跨尺度确认选边，
//     选错了现场看到的是「定位对着、量的却是纹理边」，最难查；
//   · 锁定（波形上单击一个峰）之后：目标边还在就量它、旁边的边抢不走；目标边没了要判不可靠，不能去量旁边那条（DEMO 原来会，这里加了位置门）。
#include <doctest/doctest.h>
#include "EdgeScan.h"

#include <cmath>
#include <vector>

using namespace quartz::tools::edgescan;

namespace {

// 20261103 ZJH 可复现的小噪声（线性同余）：幅度 ±dAmp
struct Lcg {
    unsigned int nState = 12345u;   // 20261103 ZJH 种子
    double next(double dAmp) {      // 20261103 ZJH 下一个噪声值
        nState = nState * 1103515245u + 12345u;
        return dAmp * (static_cast<double>((nState >> 8) & 0xFFFF) / 32767.5 - 1.0);
    }
};

// 20261103 ZJH 造一条剖面：长度 dLength、两端外延按 padSamples；fnValue(t) 给每个样本的灰度（t = k − nPad）
template <typename Fn>
Profile makeProfile(double dLength, Fn fnValue) {
    Profile prof;                        // 20261103 ZJH 剖面
    prof.nPad = padSamples();
    prof.dLength = dLength;
    const int nSamples = static_cast<int>(std::ceil(dLength)) + 1 + 2 * prof.nPad;
    for (int k = 0; k < nSamples; ++k) prof.vecValues.push_back(fnValue(static_cast<double>(k - prof.nPad)));
    prof.vecRoughness.assign(prof.vecValues.size(), 0.0);   // 20261103 ZJH 纹理通道全 0（只测灰度）
    return prof;
}

}   // namespace

TEST_CASE("11-03 edge scan: a noisy step is found where it is, with the right polarity and a clear signal; a flat profile finds nothing; the wrong polarity says so") {
    Lcg rng;
    const Profile prof = makeProfile(100.0, [&](double t) { return (t < 50.0 ? 30.0 : 200.0) + rng.next(5.0); });   // 20261103 ZJH 49.5 处暗→亮
    const Pick p = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Center, -1.0);
    REQUIRE(p.bOk);
    CHECK(std::abs(p.dPosition - 49.5) < 0.3);
    CHECK(p.nPolarity == 1);
    CHECK(p.dSnr >= 10.0);
    Lcg rng2;
    const Profile flat = makeProfile(100.0, [&](double) { return 100.0 + rng2.next(5.0); });   // 20261103 ZJH 只有噪声
    const Pick pf = pickEdge(flat.vecValues, flat, 0, 0.0, EdgeRule::Center, -1.0);
    CHECK_FALSE(pf.bOk);
    CHECK(pf.nFail == 1);   // 20261103 ZJH 没有清楚的边
    CHECK(pf.dMaxSnr < kMinLearnSnr);
    const Pick pn = pickEdge(prof.vecValues, prof, -1, 0.0, EdgeRule::Center, -1.0);   // 20261103 ZJH 只要亮→暗
    CHECK_FALSE(pn.bOk);
    CHECK(pn.nFail == 3);   // 20261103 ZJH 该极性没有边
}

TEST_CASE("11-03 edge scan: two edges and the four rules — first, last, strongest, nearest the given position") {
    Lcg rng;
    // 20261103 ZJH 29.5 处暗→亮（台阶 80）、69.5 处亮→暗（台阶 150）
    const Profile prof = makeProfile(100.0, [&](double t) { return (t < 30.0 ? 50.0 : (t < 70.0 ? 130.0 : -20.0)) + rng.next(3.0); });
    const Pick pFirst = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::First, -1.0);
    const Pick pLast = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Last, -1.0);
    const Pick pStrong = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Strongest, -1.0);
    const Pick pAt = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Position, 33.0);
    REQUIRE(pFirst.bOk);
    REQUIRE(pLast.bOk);
    REQUIRE(pStrong.bOk);
    REQUIRE(pAt.bOk);
    CHECK(std::abs(pFirst.dPosition - 29.5) < 0.3);
    CHECK(pFirst.nPolarity == 1);
    CHECK(std::abs(pLast.dPosition - 69.5) < 0.3);
    CHECK(pLast.nPolarity == -1);
    CHECK(std::abs(pStrong.dPosition - 69.5) < 0.3);   // 20261103 ZJH 台阶 150 的那条
    CHECK(std::abs(pAt.dPosition - 29.5) < 0.3);       // 20261103 ZJH 离 33 最近
    // 20261103 ZJH 两条相距 40：尺度上限 = 40 / 3 ≈ 13，σ 在 1–8 里都行；选的尺度不超过 8
    CHECK(pStrong.dSigma <= 8.0);
}

TEST_CASE("11-03 edge scan: a texture region next to a flat one — the boundary is found, not a texture edge") {
    Lcg rng;
    // 20261103 ZJH 左边周期 6 的纹理（±40，均值 90），右边平坦 200：真分界在 49.5 处（均值 90 → 200）
    const Profile prof = makeProfile(100.0, [&](double t) {
        if (t >= 50.0) return 200.0 + rng.next(2.0);
        const int nPhase = static_cast<int>(std::floor(t + 1000.0)) % 6;   // 20261103 ZJH 三格亮三格暗
        return (nPhase < 3 ? 130.0 : 50.0) + rng.next(2.0);
    });
    const Pick p = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Center, -1.0);
    REQUIRE(p.bOk);
    CHECK(std::abs(p.dPosition - 49.5) < 2.0);   // 20261103 ZJH 纹理里一格一条的边不会被当成它
    CHECK(p.nPolarity == 1);
}

TEST_CASE("11-03 edge scan: a locked edge is measured even with a neighbour of the same polarity; when it is gone the neighbour does not take its place; too weak and ambiguous are unreliable") {
    Lcg rng;
    // 20261103 ZJH 两条暗→亮：29.5（台阶 60）、59.5（台阶 60）
    const Profile prof = makeProfile(100.0, [&](double t) { return (t < 30.0 ? 40.0 : (t < 60.0 ? 100.0 : 160.0)) + rng.next(2.0); });
    Lock lock;
    double dMinSnr = 0.0;
    REQUIRE(lockAt(prof, 0, 1, 59.0, &lock, &dMinSnr));
    CHECK(std::abs(lock.dPosition - 59.5) < 0.3);
    CHECK(lock.nPolarity == 1);
    CHECK(lock.dPosTol == doctest::Approx(15.0).epsilon(1e-9));   // 20261103 ZJH 0.5 × 邻峰距离 30 = 15，不超过自动值 max(5, 15)
    CHECK(dMinSnr >= kMinMeasureSnr);
    CHECK(dMinSnr <= kLockMaxSnr);
    const Measured m = measureLocked(prof, lock, dMinSnr);
    REQUIRE(m.bReliable);
    CHECK(std::abs(m.dPosition - 59.5) < 0.3);   // 20261103 ZJH 旁边那条（29.5）抢不走
    // 20261103 ZJH 换一件：59.5 那条没了（只剩 29.5 一条同极性的）——不能量成 29.5
    Lcg rng2;
    const Profile gone = makeProfile(100.0, [&](double t) { return (t < 30.0 ? 40.0 : 100.0) + rng2.next(2.0); });
    const Measured mg = measureLocked(gone, lock, dMinSnr);
    CHECK_FALSE(mg.bReliable);
    CHECK_FALSE(mg.bFound);
    CHECK(mg.nFail == 1);
    // 20261103 ZJH 这条边弱成锁定时的 1/4：对比度门判不可靠（多半抓到了别的）
    Lcg rng3;
    const Profile weak = makeProfile(100.0, [&](double t) { return (t < 30.0 ? 40.0 : (t < 60.0 ? 100.0 : 115.0)) + rng3.next(0.5); });
    const Measured mw = measureLocked(weak, lock, kMinMeasureSnr);
    CHECK_FALSE(mw.bReliable);
    CHECK(mw.nFail == 3);
}

TEST_CASE("11-03 edge scan: edges listed and paired like measure_pairs — a run of one polarity takes its first, the first polarity can be required") {
    Lcg rng;
    // 20261103 ZJH 19.5 ↑、29.5 ↑、59.5 ↓、69.5 ↑、84.5 ↓
    const Profile prof = makeProfile(100.0, [&](double t) {
        double v = 20.0;
        if (t >= 20.0) v = 80.0;
        if (t >= 30.0) v = 160.0;
        if (t >= 60.0) v = 40.0;
        if (t >= 70.0) v = 180.0;
        if (t >= 85.0) v = 30.0;
        return v + rng.next(2.0);
    });
    const std::vector<Edge> vecEdges = listEdges(prof, 0);
    REQUIRE(vecEdges.size() == 5);
    CHECK(std::abs(vecEdges[0].dPosition - 19.5) < 0.5);
    CHECK(std::abs(vecEdges[4].dPosition - 84.5) < 0.5);
    const std::vector<EdgePair> vecAny = pairEdges(vecEdges, 0);
    REQUIRE(vecAny.size() == 2);
    CHECK(std::abs(vecAny[0].first.dPosition - 19.5) < 0.5);    // 20261103 ZJH 一串暗→亮取第一条（同 measure_pairs 的 all）
    CHECK(std::abs(vecAny[0].second.dPosition - 59.5) < 0.5);
    CHECK(std::abs(vecAny[1].width() - 15.0) < 0.6);
    const std::vector<EdgePair> vecDown = pairEdges(vecEdges, -1);   // 20261103 ZJH 先亮→暗
    REQUIRE(vecDown.size() == 1);
    CHECK(std::abs(vecDown[0].first.dPosition - 59.5) < 0.5);
    CHECK(std::abs(vecDown[0].second.dPosition - 69.5) < 0.5);
}

TEST_CASE("11-03 edge scan review: lowering the signal gate below 5 finds weak edges the default misses, and never loses one the default finds") {
    bool bGap = false;        // 20261103 ZJH 找到过「默认门找不到、降门找得到」的台阶高度
    bool bMonotone = true;    // 20261103 ZJH 默认门找得到的，降门也找得到
    for (int nStep = 1; nStep <= 40; ++nStep) {   // 20261103 ZJH 台阶从 1 到 40，噪声 ±5 不变
        Lcg rng;
        const Profile prof = makeProfile(100.0, [&](double t) { return (t < 50.0 ? 100.0 : 100.0 + nStep) + rng.next(5.0); });
        const Pick pHigh = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Center, -1.0);        // 20261103 ZJH 默认门 5
        const Pick pLow = pickEdge(prof.vecValues, prof, 0, 0.0, EdgeRule::Center, -1.0, 2.5);    // 20261103 ZJH 降到 2.5
        const bool bLowRight = pLow.bOk && std::abs(pLow.dPosition - 49.5) < 1.5;
        const bool bHighRight = pHigh.bOk && std::abs(pHigh.dPosition - 49.5) < 1.5;
        if (bLowRight && !pHigh.bOk) bGap = true;
        if (bHighRight && !bLowRight) bMonotone = false;
    }
    CHECK(bGap);
    CHECK(bMonotone);
}

TEST_CASE("11-03 edge scan review: a peak no neighbouring scale confirms is not an edge (noise / texture); the same peak confirmed one scale up is") {
    // 20261103 ZJH 手搭各尺度的候选（不经过求导，只测选边规则）：σ 1 上一个很强的暗→亮峰（位置 40），别的尺度什么都没有——孤立峰不算边
    Profile prof;
    prof.dLength = 100.0;
    prof.nPad = padSamples();
    prof.vecValues.assign(static_cast<size_t>(100 + 2 * prof.nPad + 1), 100.0);
    ScaleBank bank;
    for (std::vector<double>& vecResp : bank.arrResp) vecResp.assign(prof.vecValues.size(), 0.0);   // 20261103 ZJH 响应全零（判谷要用）
    Candidate lone;   // 20261103 ZJH 只在 σ 1 上的峰
    lone.dPosition = 40.0;
    lone.dResponse = 50.0;
    lone.dSnr = 30.0;
    lone.dScore = 30.0;
    bank.arrCands[0].push_back(lone);
    bank.arrScaleMax[0] = 30.0;
    bank.dMaxSnr = 30.0;
    const Pick pLone = pickEdge(bank, prof, 0, 0.0, EdgeRule::Center, -1.0);
    CHECK_FALSE(pLone.bOk);
    CHECK(pLone.nFail == 2);   // 20261103 ZJH 没有跨尺度确认的
    // 20261103 ZJH 同一条边 σ 2 上也在（同极性、差 1 px）：确认了，选到它（位置追到最细一层）
    Candidate up = lone;
    up.dPosition = 41.0;
    up.dSnr = 20.0;
    up.dScore = 20.0;
    bank.arrCands[1].push_back(up);
    bank.arrScaleMax[1] = 20.0;
    const Pick pOk = pickEdge(bank, prof, 0, 0.0, EdgeRule::Center, -1.0);
    CHECK(pOk.bOk);
    CHECK(std::abs(pOk.dPosition - 40.0) < 0.5);
    // 20261103 ZJH 上一层的是反极性：不算确认
    bank.arrCands[1].front().dResponse = -50.0;
    CHECK_FALSE(pickEdge(bank, prof, 0, 0.0, EdgeRule::Center, -1.0).bOk);
}
