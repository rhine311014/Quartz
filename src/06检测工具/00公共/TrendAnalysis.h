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
    if (v.empty()) return std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 空集：没有中位数
    const std::size_t n = v.size() / 2;  // 20261031 ZJH 中位所在下标（偶数个时是靠上的那一个）
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n), v.end());  // 20261031 ZJH 只把第 n 小的放到位，它左边都不比它大
    const double dHi = v[n];             // 20261031 ZJH 第 n 小的值
    if (v.size() % 2 == 1) return dHi;   // 20261031 ZJH 奇数个：它就是中位数
    // 20261031 ZJH 偶数个：左半边的最大值即第 n−1 小
    const double dLo = *std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n));
    return 0.5 * (dLo + dHi);            // 20261031 ZJH 偶数个：取中间两个的平均
}

// 20260930 ZJH 基函数：直线 {1, t}，圆弧 {1, cos t, sin t}
inline int basisSize(bool bArc) { return bArc ? 3 : 2; }
// 20261031 ZJH 在位置参数 t 处求各基函数的值，写进 pOut
inline void basis(bool bArc, double t, double* pOut) {
    pOut[0] = 1.0;  // 20261031 ZJH 常数项
    if (bArc) { pOut[1] = std::cos(t); pOut[2] = std::sin(t); }  // 20261031 ZJH 圆弧：一阶谐波（吸收圆心偏移）
    else      { pOut[1] = t; }  // 20261031 ZJH 直线：一次项（吸收倾斜）
}

// 20260930 ZJH 最小二乘：对 vecUse 标记的点解正规方程（带主元的高斯消元）；奇异返回 false
inline bool leastSquares(const std::vector<double>& vecPos, const std::vector<double>& vecT, const std::vector<char>& vecUse, bool bArc, double* pCoef) {
    const int k = basisSize(bArc);  // 20261031 ZJH 未知系数的个数
    double a[3][4] = {};   // 增广矩阵 [A | b]
    int nUsed = 0;         // 20261031 ZJH 参与拟合的点数
    // 20261031 ZJH 逐点累加正规方程：A 加 φφᵀ、b 加 φ 乘位置
    for (std::size_t i = 0; i < vecPos.size(); ++i) {
        if (!vecUse[i]) continue;  // 20261031 ZJH 没选中的点不参与
        double phi[3] = {};        // 20261031 ZJH 这个点的基函数值
        basis(bArc, vecT[i], phi);  // 20261031 ZJH 按它的位置参数求
        for (int r = 0; r < k; ++r) {  // 20261031 ZJH 逐行累加
            for (int c = 0; c < k; ++c) a[r][c] += phi[r] * phi[c];  // 20261031 ZJH 系数矩阵部分
            a[r][k] += phi[r] * vecPos[i];  // 20261031 ZJH 右端项部分
        }
        ++nUsed;                       // 20261031 ZJH 计入一个点
    }
    if (nUsed < k + 1) return false;   // 点太少：拟合没有意义（至少多一个点才有残差可谈）
    // 20261031 ZJH 高斯约当消元，逐列选主元
    for (int col = 0; col < k; ++col) {
        int nPivot = col;              // 20261031 ZJH 主元行，先取对角线上的
        for (int r = col + 1; r < k; ++r)                     // 20261031 ZJH 往下找这一列绝对值最大的行
            if (std::abs(a[r][col]) > std::abs(a[nPivot][col])) nPivot = r;
        if (std::abs(a[nPivot][col]) < 1e-12) return false;   // 奇异（所有点的位置参数相同之类）
        if (nPivot != col) for (int c = 0; c <= k; ++c) std::swap(a[col][c], a[nPivot][c]);  // 20261031 ZJH 主元不在对角线上：整行换上来
        for (int r = 0; r < k; ++r) {  // 20261031 ZJH 把其余各行在这一列上消成 0
            if (r == col) continue;    // 20261031 ZJH 主元行自己不消
            const double f = a[r][col] / a[col][col];  // 20261031 ZJH 消元倍数
            for (int c = col; c <= k; ++c) a[r][c] -= f * a[col][c];  // 20261031 ZJH 这一行减去倍数乘主元行
        }
    }
    for (int r = 0; r < k; ++r) pCoef[r] = a[r][k] / a[r][r];         // 20261031 ZJH 已成对角阵：各系数 = 右端除以对角元
    return true;  // 20261031 ZJH 解出来了
}

// 20261031 ZJH 用拟合系数在位置参数 t 处求基准值
inline double evalBasis(bool bArc, const double* pCoef, double t) {
    double phi[3] = {};  // 20261031 ZJH 基函数值
    basis(bArc, t, phi);  // 20261031 ZJH 在 t 处求
    double d = 0.0;       // 20261031 ZJH 累加和
    for (int r = 0; r < basisSize(bArc); ++r) d += pCoef[r] * phi[r];  // 20261031 ZJH 系数与基函数值逐项相乘求和
    return d;             // 20261031 ZJH 这一处的基准值
}

}   // namespace detail

// 20260930 ZJH 走势分析（裁定 P8-b / P8-c）。
// 参数: vecPos - 每个点的边位置（NaN = 没量到）；vecT - 位置参数（直线 = 沿路径的距离，圆弧 = 角度弧度）；bArc - 圆弧路径（一阶谐波拟合）；
//       bClosed - 整圈（缺陷段与突变跨接缝相连）；mode - 基准；dDevTol - 偏离容差（超过它才算偏离）；nMinRun - 缺陷段最少要有几个偏离的点
inline TrendResult analyzeTrend(const std::vector<double>& vecPos, const std::vector<double>& vecT, bool bArc, bool bClosed,
                                RefMode mode, double dDevTol, int nMinRun) {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的占位值
    const std::size_t n = vecPos.size();  // 20261031 ZJH 点数（卡尺个数）
    TrendResult r;                        // 20261031 ZJH 输出
    r.vecDev.assign(n, dNaN);       // 20261031 ZJH 逐点偏离先全为 NaN
    std::vector<double> vecValid;   // 量到的位置
    std::vector<char> vecUse(n, 0);       // 20261031 ZJH 每个点量到没有（1 = 量到）
    for (std::size_t i = 0; i < n; ++i) {  // 20261031 ZJH 逐点挑出量到的
        if (std::isnan(vecPos[i])) continue;  // 20261031 ZJH 没量到：跳过
        vecUse[i] = 1;                        // 20261031 ZJH 标记量到
        vecValid.push_back(vecPos[i]);        // 20261031 ZJH 收进量到的位置
    }
    r.nValid = static_cast<int>(vecValid.size());  // 20261031 ZJH 量到的点数
    if (r.nValid == 0) return r;   // 一处也没量到：统计全 NaN，没有缺陷可谈（判定由「量到个数」管）
    r.dMin = *std::min_element(vecValid.begin(), vecValid.end());  // 20261031 ZJH 位置最小值
    r.dMax = *std::max_element(vecValid.begin(), vecValid.end());  // 20261031 ZJH 位置最大值
    r.dRange = r.dMax - r.dMin;    // 20261031 ZJH 位置极差

    // ---- 基准 ----
    std::vector<double> vecRef(n, detail::median(vecValid));   // 中位数档，也是拟合失败时的退路
    if (mode == RefMode::Fit) {  // 20261031 ZJH 拟合档：两遍稳健拟合
        double coef[3] = {};     // 20261031 ZJH 第一遍的拟合系数
        if (detail::leastSquares(vecPos, vecT, vecUse, bArc, coef)) {  // 20261031 ZJH 第一遍用全部量到的点，解不出就退回中位数
            // 第二遍：剔掉偏离超过 2.5 倍稳健尺度的点再拟合——缺口本身不把基准拉偏
            std::vector<double> vecRes;
            for (std::size_t i = 0; i < n; ++i)                        // 20261031 ZJH 逐个量到的点算第一遍的残差
                if (vecUse[i]) vecRes.push_back(vecPos[i] - detail::evalBasis(bArc, coef, vecT[i]));
            const double dMed = detail::median(vecRes);                // 20261031 ZJH 残差的中位数
            std::vector<double> vecAbs;  // 20261031 ZJH 残差离中位数的绝对偏差
            for (double d : vecRes) vecAbs.push_back(std::abs(d - dMed));           // 20261031 ZJH 逐个收下，求中位绝对偏差用
            const double dScale = std::max(0.5, 1.4826 * detail::median(vecAbs));   // 下限 0.5 px：残差几乎全 0 时别把正常点也剔掉
            std::vector<char> vecKeep(n, 0);  // 20261031 ZJH 第二遍要用的点
            for (std::size_t i = 0; i < n; ++i)  // 20261031 ZJH 残差离残差中位数不超过 2.5 倍稳健尺度的才留下
                vecKeep[i] = vecUse[i] && std::abs(vecPos[i] - detail::evalBasis(bArc, coef, vecT[i]) - dMed) <= 2.5 * dScale;
            double coef2[3] = {};                // 20261031 ZJH 第二遍的拟合系数
            // 20261031 ZJH 第二遍解得出才换用它的系数，解不出沿用第一遍
            if (detail::leastSquares(vecPos, vecT, vecKeep, bArc, coef2)) std::copy(coef2, coef2 + 3, coef);
            for (std::size_t i = 0; i < n; ++i) vecRef[i] = detail::evalBasis(bArc, coef, vecT[i]);  // 20261031 ZJH 逐点算出基准值
        }
    }

    // ---- 偏离 ----
    for (std::size_t i = 0; i < n; ++i) {
        if (!vecUse[i]) continue;  // 20261031 ZJH 没量到：偏离保持 NaN
        r.vecDev[i] = vecPos[i] - vecRef[i];  // 20261031 ZJH 偏离 = 位置 − 基准
        if (r.nMaxDevIndex < 0 || std::abs(r.vecDev[i]) > r.dMaxDev) {  // 20261031 ZJH 第一个量到的点，或偏离更大：记为最大偏离
            r.dMaxDev = std::abs(r.vecDev[i]);  // 20261031 ZJH 最大偏离（绝对值）
            r.nMaxDevIndex = static_cast<int>(i);                       // 20261031 ZJH 发生在哪个点
        }
    }

    // ---- 突变：相邻两个量到的点（跨过没量到的点照算；整圈时最后一个与第一个也相邻）----
    int nPrev = -1;
    // 20261031 ZJH 按下标顺序，每个量到的点与前一个量到的点比
    for (std::size_t i = 0; i < n; ++i) {
        if (!vecUse[i]) continue;  // 20261031 ZJH 没量到：跳过，不打断相邻关系
        if (nPrev >= 0) {          // 20261031 ZJH 前面已有量到的点
            // 20261031 ZJH 与前一个量到的点的位置差（绝对值）
            const double dJump = std::abs(vecPos[i] - vecPos[static_cast<std::size_t>(nPrev)]);
            // 20261031 ZJH 第一个差值或更大的：记为最大突变，下标取后一个点
            if (r.nJumpIndex < 0 || dJump > r.dMaxJump) { r.dMaxJump = dJump; r.nJumpIndex = static_cast<int>(i); }
        }
        nPrev = static_cast<int>(i);  // 20261031 ZJH 记下这个点，作下一次比较的前一个
    }
    if (bClosed && r.nValid >= 2) {   // 20261031 ZJH 整圈：最后一个量到的点与第一个也算相邻
        int nFirst = -1;              // 20261031 ZJH 第一个量到的点
        // 20261031 ZJH 从头找第一个量到的点
        for (std::size_t i = 0; i < n; ++i) if (vecUse[i]) { nFirst = static_cast<int>(i); break; }
        // 20261031 ZJH 接缝两侧的位置差（绝对值）
        const double dJump = std::abs(vecPos[static_cast<std::size_t>(nFirst)] - vecPos[static_cast<std::size_t>(nPrev)]);
        if (dJump > r.dMaxJump) { r.dMaxJump = dJump; r.nJumpIndex = nFirst; }  // 20261031 ZJH 更大就记下，下标取接缝后的第一个点
    }

    // ---- 缺陷段：连续偏离超过容差的量到的点；没量到的点不打断一段也不算进一段 ----
    std::vector<Defect> vecRuns;
    Defect cur;                     // 20261031 ZJH 正在累积的这一段
    bool bIn = false;               // 20261031 ZJH 当前是否在一段里
    // 20261031 ZJH 按下标顺序扫一遍，连续偏离的点归成一段
    for (std::size_t i = 0; i < n; ++i) {
        if (!vecUse[i]) continue;   // 没量到：跳过（不打断）
        const bool bOff = std::abs(r.vecDev[i]) > dDevTol;  // 20261031 ZJH 偏离超过容差
        if (bOff) {                 // 20261031 ZJH 偏离：开新段或延长当前段
            // 20261031 ZJH 不在段里：以这个点开新段
            if (!bIn) { cur = Defect(); cur.nStart = static_cast<int>(i); bIn = true; }
            cur.nEnd = static_cast<int>(i);                 // 20261031 ZJH 段尾挪到这个点
            ++cur.nPoints;          // 20261031 ZJH 段里点数加一
            // 20261031 ZJH 段里第一个点，或偏离更大：更新峰值（带符号）
            if (cur.nPoints == 1 || std::abs(r.vecDev[i]) > std::abs(cur.dPeak)) cur.dPeak = r.vecDev[i];
        } else if (bIn) {           // 20261031 ZJH 没偏离且正在段里：这一段结束
            vecRuns.push_back(cur);  // 20261031 ZJH 收下这一段
            bIn = false;             // 20261031 ZJH 出段
        }
    }
    if (bIn) vecRuns.push_back(cur);  // 20261031 ZJH 扫到末尾仍在段里：收下最后一段
    // 整圈：最后一段贴着末尾、第一段贴着开头（中间只隔没量到的点）就是同一段，跨接缝合起来
    if (bClosed && vecRuns.size() >= 2) {
        int nFirstValid = -1, nLastValid = -1;  // 20261031 ZJH 第一个与最后一个量到的点
        // 20261031 ZJH 一遍扫出第一个与最后一个量到的点
        for (std::size_t i = 0; i < n; ++i) if (vecUse[i]) { if (nFirstValid < 0) nFirstValid = static_cast<int>(i); nLastValid = static_cast<int>(i); }
        Defect& first = vecRuns.front();        // 20261031 ZJH 第一段（要并进去的那段）
        const Defect& last = vecRuns.back();    // 20261031 ZJH 最后一段
        if (first.nStart == nFirstValid && last.nEnd == nLastValid) {  // 20261031 ZJH 两段分别贴着开头与末尾：跨接缝是同一段
            first.nStart = last.nStart;         // 20261031 ZJH 段首改成末段的起点（nStart 大于 nEnd 表示跨接缝）
            first.nPoints += last.nPoints;      // 20261031 ZJH 点数相加
            if (std::abs(last.dPeak) > std::abs(first.dPeak)) first.dPeak = last.dPeak;  // 20261031 ZJH 峰值取两段中偏离更大的
            vecRuns.pop_back();                 // 20261031 ZJH 末段已并入第一段，去掉
        }
    }
    for (const Defect& d : vecRuns)             // 20261031 ZJH 只留点数够「缺陷最短点数」的段（至少 1 个）
        if (d.nPoints >= std::max(1, nMinRun)) r.vecDefects.push_back(d);
    return r;  // 20261031 ZJH 交回分析结果
}

}   // namespace quartz::tools::trend
