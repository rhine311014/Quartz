#pragma once
// 20260930 ZJH P8a（设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md 裁定 P8-b / P8-c）：趋势边缘的走势分析。
// 纯函数：只吃「每个卡尺的边位置」与「它在路径上的位置参数」，不碰 HALCON、不碰 Qt——用例直接喂数字验。header-only、全部 inline
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace quartz::tools::trend {

// 20260930 ZJH 基准怎么定（裁定 P8-b）：拟合 = 直线路径按线性、圆弧路径按一阶谐波（倾斜 / 偏心不算缺陷）；中位数 = 边应在固定位置（倾斜本身就是缺陷）
enum class RefMode { Fit, Median };

// 20260930 ZJH 一段缺陷：下标 [nStart, nEnd]（含两端，整圈跨接缝时 nStart > nEnd），段里偏离绝对值最大的那个（带符号）
struct Defect {
    int    nStart = 0;       // 段里第一个偏离的点
    int    nEnd = 0;         // 段里最后一个偏离的点
    int    nPoints = 0;      // 段里量到且偏离的点数（没量到的点不算）
    double dPeak = 0.0;      // 偏离绝对值最大的那个（带符号：往量测方向正向鼓为正）
};

// 20260930 ZJH 一次分析的结果。位置的统计量对量到的点算；没量到的点在逐点列表里是 NaN
struct TrendResult {
    std::vector<double> vecDev;                                        // 每个点的偏离 = 位置 − 基准（没量到 NaN）
    int    nValid = 0;                                                 // 量到的点数
    double dMin = std::numeric_limits<double>::quiet_NaN();            // 位置最小
    double dMax = std::numeric_limits<double>::quiet_NaN();            // 位置最大
    double dRange = std::numeric_limits<double>::quiet_NaN();          // 位置极差
    double dMaxDev = std::numeric_limits<double>::quiet_NaN();         // 最大偏离（绝对值）
    int    nMaxDevIndex = -1;                                          // 最大偏离在哪个点
    double dMaxJump = std::numeric_limits<double>::quiet_NaN();        // 最大突变：相邻两个量到的点的位置差（绝对值）
    int    nJumpIndex = -1;                                            // 最大突变发生在哪个点（后一个点的下标）
    std::vector<Defect> vecDefects;                                    // 缺陷段
};

namespace detail {

// 20260930 ZJH 中位数（拷一份再 nth_element；空集 NaN）
inline double median(std::vector<double> v) {
    if (v.empty()) return std::numeric_limits<double>::quiet_NaN();
    const std::size_t n = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n), v.end());
    const double dHi = v[n];
    if (v.size() % 2 == 1) return dHi;
    const double dLo = *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n));
    return 0.5 * (dLo + dHi);
}

// 20260930 ZJH 基函数：直线 {1, t}，圆弧 {1, cos t, sin t}
inline int basisSize(bool bArc) { return bArc ? 3 : 2; }
inline void basis(bool bArc, double t, double* pOut) {
    pOut[0] = 1.0;
    if (bArc) { pOut[1] = std::cos(t); pOut[2] = std::sin(t); }
    else      { pOut[1] = t; }
}

// 20260930 ZJH 最小二乘：对 vecUse 标记的点解正规方程（带主元的高斯消元）；奇异返回 false
inline bool leastSquares(const std::vector<double>& vecPos, const std::vector<double>& vecT, const std::vector<char>& vecUse, bool bArc, double* pCoef) {
    const int k = basisSize(bArc);
    double a[3][4] = {};   // 增广矩阵 [A | b]
    int nUsed = 0;
    for (std::size_t i = 0; i < vecPos.size(); ++i) {
        if (!vecUse[i]) continue;
        double phi[3] = {};
        basis(bArc, vecT[i], phi);
        for (int r = 0; r < k; ++r) {
            for (int c = 0; c < k; ++c) a[r][c] += phi[r] * phi[c];
            a[r][k] += phi[r] * vecPos[i];
        }
        ++nUsed;
    }
    if (nUsed < k + 1) return false;   // 点太少：拟合没有意义（至少多一个点才有残差可谈）
    for (int col = 0; col < k; ++col) {
        int nPivot = col;
        for (int r = col + 1; r < k; ++r)
            if (std::abs(a[r][col]) > std::abs(a[nPivot][col])) nPivot = r;
        if (std::abs(a[nPivot][col]) < 1e-12) return false;   // 奇异（所有点的位置参数相同之类）
        if (nPivot != col) for (int c = 0; c <= k; ++c) std::swap(a[col][c], a[nPivot][c]);
        for (int r = 0; r < k; ++r) {
            if (r == col) continue;
            const double f = a[r][col] / a[col][col];
            for (int c = col; c <= k; ++c) a[r][c] -= f * a[col][c];
        }
    }
    for (int r = 0; r < k; ++r) pCoef[r] = a[r][k] / a[r][r];
    return true;
}

inline double evalBasis(bool bArc, const double* pCoef, double t) {
    double phi[3] = {};
    basis(bArc, t, phi);
    double d = 0.0;
    for (int r = 0; r < basisSize(bArc); ++r) d += pCoef[r] * phi[r];
    return d;
}

}   // namespace detail

// 20260930 ZJH 走势分析（裁定 P8-b / P8-c）。
// 参数: vecPos - 每个点的边位置（NaN = 没量到）；vecT - 位置参数（直线 = 沿路径的距离，圆弧 = 角度弧度）；bArc - 圆弧路径（一阶谐波拟合）；
//       bClosed - 整圈（缺陷段与突变跨接缝相连）；mode - 基准；dDevTol - 偏离容差（超过它才算偏离）；nMinRun - 缺陷段最少要有几个偏离的点
inline TrendResult analyzeTrend(const std::vector<double>& vecPos, const std::vector<double>& vecT, bool bArc, bool bClosed,
                                RefMode mode, double dDevTol, int nMinRun) {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    const std::size_t n = vecPos.size();
    TrendResult r;
    r.vecDev.assign(n, dNaN);
    std::vector<double> vecValid;   // 量到的位置
    std::vector<char> vecUse(n, 0);
    for (std::size_t i = 0; i < n; ++i) {
        if (std::isnan(vecPos[i])) continue;
        vecUse[i] = 1;
        vecValid.push_back(vecPos[i]);
    }
    r.nValid = static_cast<int>(vecValid.size());
    if (r.nValid == 0) return r;   // 一处也没量到：统计全 NaN，没有缺陷可谈（判定由「量到个数」管）
    r.dMin = *std::min_element(vecValid.begin(), vecValid.end());
    r.dMax = *std::max_element(vecValid.begin(), vecValid.end());
    r.dRange = r.dMax - r.dMin;

    // ---- 基准 ----
    std::vector<double> vecRef(n, detail::median(vecValid));   // 中位数档，也是拟合失败时的退路
    if (mode == RefMode::Fit) {
        double coef[3] = {};
        if (detail::leastSquares(vecPos, vecT, vecUse, bArc, coef)) {
            // 第二遍：剔掉偏离超过 2.5 倍稳健尺度的点再拟合——缺口本身不把基准拉偏
            std::vector<double> vecRes;
            for (std::size_t i = 0; i < n; ++i)
                if (vecUse[i]) vecRes.push_back(vecPos[i] - detail::evalBasis(bArc, coef, vecT[i]));
            const double dMed = detail::median(vecRes);
            std::vector<double> vecAbs;
            for (double d : vecRes) vecAbs.push_back(std::abs(d - dMed));
            const double dScale = std::max(0.5, 1.4826 * detail::median(vecAbs));   // 下限 0.5 px：残差几乎全 0 时别把正常点也剔掉
            std::vector<char> vecKeep(n, 0);
            for (std::size_t i = 0; i < n; ++i)
                vecKeep[i] = vecUse[i] && std::abs(vecPos[i] - detail::evalBasis(bArc, coef, vecT[i]) - dMed) <= 2.5 * dScale;
            double coef2[3] = {};
            if (detail::leastSquares(vecPos, vecT, vecKeep, bArc, coef2)) std::copy(coef2, coef2 + 3, coef);
            for (std::size_t i = 0; i < n; ++i) vecRef[i] = detail::evalBasis(bArc, coef, vecT[i]);
        }
    }

    // ---- 偏离 ----
    for (std::size_t i = 0; i < n; ++i) {
        if (!vecUse[i]) continue;
        r.vecDev[i] = vecPos[i] - vecRef[i];
        if (r.nMaxDevIndex < 0 || std::abs(r.vecDev[i]) > r.dMaxDev) {
            r.dMaxDev = std::abs(r.vecDev[i]);
            r.nMaxDevIndex = static_cast<int>(i);
        }
    }

    // ---- 突变：相邻两个量到的点（跨过没量到的点照算；整圈时最后一个与第一个也相邻）----
    int nPrev = -1;
    for (std::size_t i = 0; i < n; ++i) {
        if (!vecUse[i]) continue;
        if (nPrev >= 0) {
            const double dJump = std::abs(vecPos[i] - vecPos[static_cast<std::size_t>(nPrev)]);
            if (r.nJumpIndex < 0 || dJump > r.dMaxJump) { r.dMaxJump = dJump; r.nJumpIndex = static_cast<int>(i); }
        }
        nPrev = static_cast<int>(i);
    }
    if (bClosed && r.nValid >= 2) {
        int nFirst = -1;
        for (std::size_t i = 0; i < n; ++i) if (vecUse[i]) { nFirst = static_cast<int>(i); break; }
        const double dJump = std::abs(vecPos[static_cast<std::size_t>(nFirst)] - vecPos[static_cast<std::size_t>(nPrev)]);
        if (dJump > r.dMaxJump) { r.dMaxJump = dJump; r.nJumpIndex = nFirst; }
    }

    // ---- 缺陷段：连续偏离超过容差的量到的点；没量到的点不打断一段也不算进一段 ----
    std::vector<Defect> vecRuns;
    Defect cur;
    bool bIn = false;
    for (std::size_t i = 0; i < n; ++i) {
        if (!vecUse[i]) continue;   // 没量到：跳过（不打断）
        const bool bOff = std::abs(r.vecDev[i]) > dDevTol;
        if (bOff) {
            if (!bIn) { cur = Defect(); cur.nStart = static_cast<int>(i); bIn = true; }
            cur.nEnd = static_cast<int>(i);
            ++cur.nPoints;
            if (cur.nPoints == 1 || std::abs(r.vecDev[i]) > std::abs(cur.dPeak)) cur.dPeak = r.vecDev[i];
        } else if (bIn) {
            vecRuns.push_back(cur);
            bIn = false;
        }
    }
    if (bIn) vecRuns.push_back(cur);
    // 整圈：最后一段贴着末尾、第一段贴着开头（中间只隔没量到的点）就是同一段，跨接缝合起来
    if (bClosed && vecRuns.size() >= 2) {
        int nFirstValid = -1, nLastValid = -1;
        for (std::size_t i = 0; i < n; ++i) if (vecUse[i]) { if (nFirstValid < 0) nFirstValid = static_cast<int>(i); nLastValid = static_cast<int>(i); }
        Defect& first = vecRuns.front();
        const Defect& last = vecRuns.back();
        if (first.nStart == nFirstValid && last.nEnd == nLastValid) {
            first.nStart = last.nStart;
            first.nPoints += last.nPoints;
            if (std::abs(last.dPeak) > std::abs(first.dPeak)) first.dPeak = last.dPeak;
            vecRuns.pop_back();
        }
    }
    for (const Defect& d : vecRuns)
        if (d.nPoints >= std::max(1, nMinRun)) r.vecDefects.push_back(d);
    return r;
}

}   // namespace quartz::tools::trend
