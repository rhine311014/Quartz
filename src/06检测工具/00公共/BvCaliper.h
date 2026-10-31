#pragma once
// 20261007 ZJH 对位 P2-4a：BetterVision 卡尺找线 / 找圆（sv 库 scFindLine / scFindCircle，闭源）的 Quartz 自写内核。
// 规格：docs/reference/bettervision/06-搜索工具.md §0.4、§1.10、§10 C4–C5；09-底层算法库sv接口.md §9.7、§9.14 第 7 条、§9.16 第 6–7 条。
//
// 为什么自写而不套 HALCON metrology / measure_pos（09 §9.7.6 的建议）：metrology 不能逐个屏蔽卡尺、剔点集合与 eRansacRobust 不同；
// measure_pos 的高斯导数幅值不是「灰度差」口径，BV 的对比度阈值（灰度级之差）没法原样用。这里按 09 §9.7.6 第 3 条「自写投影 + 差分」：
//   · 卡尺 = 一个仿射矩形：沿搜索方向长 SearchLen、沿投影方向长 ProjectLen；投影 = 每个搜索位置上把投影方向的双线性取样求平均；
//   · 差分 = 半宽 h 的「后 h 个均值 − 前 h 个均值」，理想台阶边的响应恰好等于台阶高度（与 BV 对比度阈值同一口径）；
//   · 边 = 响应的局部极值（按极性取号），高斯峰（对数抛物线）插值到亚像素（三点有非正时退回普通抛物线）；
//     双边缘 = 第一极性的边 + 其后第一个第二极性的边，取中点；
//   · 每卡尺的候选按分数（|响应|）降序或按位置升序排，取第 FitPointIndex 个；被掩模的卡尺不参与；
//   · 找线：正交最小二乘（主轴），剔点 = 逐个去掉残差最大的点、共去 n 个（至少留 2 点）；
//   · 找圆：代数拟合（Kasa）起步 + 几何距离 Gauss-Newton 精化，剔点同上（至少留 3 点）。
// 以上全部是**近似**（差异登记表 P2-4a 节）：卡尺端点是否落在线段两端、差分核、对比度定义、评分函数、eRansacRobust / eRobust 的剔点
// 算法、不按分数排序时候选的编号顺序都闭源，须按 S-TL-14 用现场图回归（QF-07 / QF-08）。
//
// 坐标约定（同 BvRoughModel.h）：x = 列、y = 行，像素中心在整数坐标上；角度弧度、BV 正向（y 向下时 θ>0 是屏幕顺时针），
// R(θ) = [[cos, −sin], [sin, cos]] 作用于 (x, y)。本头文件只用标准库（不碰 Qt、HALCON），用例可以直接验每一步。
#include <algorithm>   // 20261007 ZJH std::sort / std::stable_sort / std::min / std::max
#include <cmath>       // 20261007 ZJH std::floor / std::sqrt / std::atan2 / std::cos / std::sin / std::abs
#include <cstddef>     // 20261007 ZJH std::size_t
#include <vector>      // 20261007 ZJH std::vector

namespace quartz::tools::bv {

inline constexpr double kCalPi = 3.14159265358979323846;   // 20261007 ZJH 圆周率（本头文件自用，不依赖别的头）

// ============================================================================
// 20261007 ZJH 一、二维小件
// ============================================================================

// 20261007 ZJH 二维点 / 向量（x = 列、y = 行，像素）
struct BvPt {
    double dX = 0.0;   // 20261007 ZJH x（列）
    double dY = 0.0;   // 20261007 ZJH y（行）
};

// 20261007 ZJH 向量加
inline BvPt operator+(const BvPt& a, const BvPt& b) { return BvPt{a.dX + b.dX, a.dY + b.dY}; }
// 20261007 ZJH 向量减
inline BvPt operator-(const BvPt& a, const BvPt& b) { return BvPt{a.dX - b.dX, a.dY - b.dY}; }
// 20261007 ZJH 数乘
inline BvPt operator*(const BvPt& a, double d) { return BvPt{a.dX * d, a.dY * d}; }
// 20261007 ZJH 点积
inline double dotOf(const BvPt& a, const BvPt& b) { return a.dX * b.dX + a.dY * b.dY; }
// 20261007 ZJH 叉积（z 分量）
inline double crossOf(const BvPt& a, const BvPt& b) { return a.dX * b.dY - a.dY * b.dX; }
// 20261007 ZJH 长度
inline double lengthOf(const BvPt& a) { return std::sqrt(dotOf(a, a)); }
// 20261007 ZJH 绕原点按 BV 正向转 dRad（y 向下时屏幕顺时针为正）
inline BvPt rotateOf(const BvPt& a, double dRad) {
    const double dC = std::cos(dRad);                                   // 20261007 ZJH cosθ
    const double dS = std::sin(dRad);                                   // 20261007 ZJH sinθ
    return BvPt{dC * a.dX - dS * a.dY, dS * a.dX + dC * a.dY};          // 20261007 ZJH R(θ)·a
}
// 20261007 ZJH 绕点 c 转 dRad（103 夹角修正把线段两端绕辅助点转，BaseRoughCornerSearchTool.cpp:8073-8076）
inline BvPt rotateAbout(const BvPt& a, const BvPt& c, double dRad) { return rotateOf(a - c, dRad) + c; }

// 20261007 ZJH 方向的角度（弧度，(−π, π]，BV scLine::GetRotation 的值域，06 §1.15）
inline double angleOf(const BvPt& v) { return std::atan2(v.dY, v.dX); }

// ---- 20261007 ZJH 角度规范化（度；svAngle.h:72-77 / 92-97，06 §1.15、09 §9.15 第 1 条）。一律返回新值 ----
// 20261007 ZJH Norm：[0, 360)
inline double normDeg(double d) {
    double r = d - 360.0 * std::floor(d / 360.0);   // 20261007 ZJH 地板取模
    if (r >= 360.0) r -= 360.0;                     // 20261007 ZJH 浮点边界兜底（等于周期时归 0）
    return r;                                       // 20261007 ZJH 交回
}
// 20261007 ZJH SignedNorm：[−180, 180)（06 §9 裁定 2）
inline double signedNormDeg(double d) {
    double r = d - 360.0 * std::floor((d + 180.0) / 360.0);   // 20261007 ZJH 平移半周期后取模
    if (r >= 180.0) r -= 360.0;                               // 20261007 ZJH 浮点边界兜底
    return r;                                                 // 20261007 ZJH 交回
}
// 20261007 ZJH NormMod180：[0, 180)
inline double normMod180Deg(double d) {
    double r = d - 180.0 * std::floor(d / 180.0);   // 20261007 ZJH 地板取模
    if (r >= 180.0) r -= 180.0;                     // 20261007 ZJH 浮点边界兜底
    return r;                                       // 20261007 ZJH 交回
}
// 20261007 ZJH SignedNormMod180：[−90, 90)
inline double signedNormMod180Deg(double d) {
    double r = d - 180.0 * std::floor((d + 90.0) / 180.0);   // 20261007 ZJH 平移半周期后取模
    if (r >= 90.0) r -= 180.0;                               // 20261007 ZJH 浮点边界兜底
    return r;                                                // 20261007 ZJH 交回
}
// 20261007 ZJH 弧度规范化到 (−π, π]（sfAngleLine2Line 的推断值域，09 §9.4.2，近似）
inline double signedRadPi(double dRad) {
    double r = dRad - 2.0 * kCalPi * std::floor((dRad + kCalPi) / (2.0 * kCalPi));   // 20261007 ZJH 先折到 [−π, π)
    if (r <= -kCalPi) r += 2.0 * kCalPi;                                              // 20261007 ZJH −π 改成 +π（左开右闭）
    return r;                                                                         // 20261007 ZJH 交回
}

// ============================================================================
// 20261007 ZJH 二、灰度图视图与双线性取样
// ============================================================================

// 20261007 ZJH 一幅单通道图的只读视图（8 位或 16 位，行主序、无行填充；指针由调用方的图像对象保活）
struct BvGrayView {
    const unsigned char* pU8 = nullptr;     // 20261007 ZJH 8 位像素（与 pU16 二选一）
    const unsigned short* pU16 = nullptr;   // 20261007 ZJH 16 位像素
    int nWidth = 0;                         // 20261007 ZJH 宽
    int nHeight = 0;                        // 20261007 ZJH 高
    // 20261007 ZJH 整数坐标处的灰度（调用方保证在图内）
    double pixel(int nX, int nY) const {
        const std::size_t uIdx = static_cast<std::size_t>(nY) * static_cast<std::size_t>(nWidth) + static_cast<std::size_t>(nX);   // 20261007 ZJH 下标
        return pU8 != nullptr ? static_cast<double>(pU8[uIdx]) : static_cast<double>(pU16[uIdx]);   // 20261007 ZJH 按位深取
    }
    // 20261007 ZJH 双线性取样：(x, y) 必须落在 [0, W−1] × [0, H−1] 内，否则返回假（卡尺出图的那部分不参与）
    bool sample(double dX, double dY, double* pV) const {
        // 20261007 ZJH 没有像素或出图（含 NaN）：取不到
        if ((pU8 == nullptr && pU16 == nullptr) || !(dX >= 0.0 && dY >= 0.0 && dX <= nWidth - 1.0 && dY <= nHeight - 1.0)) return false;
        const int nX0 = static_cast<int>(std::floor(dX));         // 20261007 ZJH 左邻列
        const int nY0 = static_cast<int>(std::floor(dY));         // 20261007 ZJH 上邻行
        const int nX1 = std::min(nX0 + 1, nWidth - 1);            // 20261007 ZJH 右邻列（右边界上退化成同一列）
        const int nY1 = std::min(nY0 + 1, nHeight - 1);           // 20261007 ZJH 下邻行
        const double dFx = dX - nX0;                              // 20261007 ZJH 列向小数
        const double dFy = dY - nY0;                              // 20261007 ZJH 行向小数
        const double dTop = pixel(nX0, nY0) * (1.0 - dFx) + pixel(nX1, nY0) * dFx;   // 20261007 ZJH 上一行插值
        const double dBot = pixel(nX0, nY1) * (1.0 - dFx) + pixel(nX1, nY1) * dFx;   // 20261007 ZJH 下一行插值
        *pV = dTop * (1.0 - dFy) + dBot * dFy;                    // 20261007 ZJH 行向插值
        return true;                                              // 20261007 ZJH 取到了
    }
};

// ============================================================================
// 20261007 ZJH 三、卡尺与边缘
// ============================================================================

// 20261007 ZJH 边缘极性 = BV EdgePolarity（Include/svDef.h:159-164）：0 暗→亮、1 亮→暗、2 不关心（沿卡尺搜索方向看）
enum class BvEdgePolarity { DarkToLight = 0, LightToDark = 1, DontCare = 2 };

// 20261007 ZJH 双边缘的第二极性 = 第一极性取反，不关心保持（06 §1.10 第 7 条、S-TL-15；BaseRoughLineSearchTool.cpp:3406-3417）
inline BvEdgePolarity secondPolarityOf(BvEdgePolarity p) {
    switch (p) {   // 20261007 ZJH 按第一极性取反
    case BvEdgePolarity::DarkToLight: return BvEdgePolarity::LightToDark;   // 20261007 ZJH 暗→亮 ↔ 亮→暗
    case BvEdgePolarity::LightToDark: return BvEdgePolarity::DarkToLight;   // 20261007 ZJH 亮→暗 ↔ 暗→亮
    case BvEdgePolarity::DontCare:    return BvEdgePolarity::DontCare;      // 20261007 ZJH 不关心保持
    }
    return BvEdgePolarity::DontCare;   // 20261007 ZJH 枚举外（不可达）
}

// 20261007 ZJH 103 的「找线灰度管控」（EnableJudgeGrayForward，BaseRoughCornerSearchTool.cpp:4261；sv 库内语义闭源）：
// 近似为「边往搜索方向前 [起始, 起始 + 跨度] 像素内的投影灰度都落在 [低, 高]」，否则这个候选边不要（差异登记表 P2-4a，近似）
struct BvJudgeGray {
    bool bEnable = false;   // 20261007 ZJH 开关（缺省关，BaseRoughCornerSearchTool.h:83-87）
    int  nLow = 0;          // 20261007 ZJH 灰度下限
    int  nHigh = 255;       // 20261007 ZJH 灰度上限
    int  nStart = 2;        // 20261007 ZJH 起始位置（像素，从边往前）
    int  nLength = 5;       // 20261007 ZJH 像素跨度
};

// 20261007 ZJH 一个卡尺的取边参数（SetCaliperProperty / SetFitPointIndex / EnableCaliperSortByScore 那几项）
struct BvEdgeParams {
    double         dContrast = 10.0;                          // 20261007 ZJH 对比度阈值（灰度差）
    int            nHalfWidth = 1;                            // 20261007 ZJH 差分滤波半宽（像素，≥1）
    BvEdgePolarity polarity = BvEdgePolarity::LightToDark;    // 20261007 ZJH 极性（新建缺省亮→暗，C-05）
    bool           bDualEdge = false;                         // 20261007 ZJH 双边缘
    bool           bSortByScore = true;                       // 20261007 ZJH 候选按分数排序（假 = 按位置）
    int            nFitIndex = 0;                             // 20261007 ZJH 取第几个候选（FitPointIndex）
    BvJudgeGray    judge;                                     // 20261007 ZJH 103 的灰度管控
};

// 20261007 ZJH 一个卡尺（仿射矩形）：中心、搜索方向单位向量、两条边长
struct BvCaliperRect {
    BvPt   ptCenter;            // 20261007 ZJH 中心
    BvPt   vSearch{1.0, 0.0};   // 20261007 ZJH 搜索方向（单位向量）；投影方向 = 它转 +90°
    double dSearchLen = 50.0;   // 20261007 ZJH 沿搜索方向的全长
    double dProjectLen = 5.0;   // 20261007 ZJH 沿投影方向的全长
};

// 20261007 ZJH 卡尺四角（叠加用；顺序 搜索起点侧左 → 搜索终点侧左 → 终点侧右 → 起点侧右）
inline std::vector<BvPt> caliperCorners(const BvCaliperRect& r) {
    const BvPt vP{-r.vSearch.dY, r.vSearch.dX};                 // 20261007 ZJH 投影方向
    const BvPt a = r.vSearch * (r.dSearchLen * 0.5);            // 20261007 ZJH 半搜索向量
    const BvPt b = vP * (r.dProjectLen * 0.5);                  // 20261007 ZJH 半投影向量
    return {r.ptCenter - a - b, r.ptCenter + a - b, r.ptCenter + a + b, r.ptCenter - a + b};   // 20261007 ZJH 四角
}

// 20261007 ZJH 一个候选边：沿搜索方向离卡尺中心的有符号距离、分数（|差分响应|，灰度级）
struct BvEdgeCand {
    double dPos = 0.0;     // 20261007 ZJH 位置（像素，负 = 搜索起点那侧）
    double dScore = 0.0;   // 20261007 ZJH 分数
    int    nSign = 0;      // 20261007 ZJH 响应符号：+1 暗→亮、−1 亮→暗（双边缘配对用）
};

// 20261007 ZJH 卡尺投影：搜索位置 s_i = −L/2 + i（i = 0..⌊L⌋）、每个位置沿投影方向取 K = max(1, round(P)) 个等分点求平均。
// 投影点有一个出图 = 这个位置无效（vecValid[i] = 0），差分时跨过它的响应都不算
inline void caliperProfile(const BvGrayView& img, const BvCaliperRect& r, std::vector<double>* pVals, std::vector<char>* pValid) {
    const int nSteps = std::max(1, static_cast<int>(std::floor(r.dSearchLen)));           // 20261007 ZJH 采样间隔数（≥1）
    const int nK = std::max(1, static_cast<int>(std::lround(r.dProjectLen)));             // 20261007 ZJH 投影点数
    const BvPt vP{-r.vSearch.dY, r.vSearch.dX};                                           // 20261007 ZJH 投影方向
    pVals->assign(static_cast<std::size_t>(nSteps + 1), 0.0);                             // 20261007 ZJH 投影值
    pValid->assign(static_cast<std::size_t>(nSteps + 1), 0);                              // 20261007 ZJH 有效标志
    // 20261007 ZJH 逐个搜索位置
    for (int i = 0; i <= nSteps; ++i) {
        const double dS = -r.dSearchLen * 0.5 + i;                                        // 20261007 ZJH 搜索位置
        double dSum = 0.0;                                                                // 20261007 ZJH 投影和
        bool bAll = true;                                                                 // 20261007 ZJH 全部取到
        // 20261007 ZJH 沿投影方向等分取样（取每段中点，与卡尺宽度对称）
        for (int j = 0; j < nK && bAll; ++j) {
            const double dU = -r.dProjectLen * 0.5 + (j + 0.5) * r.dProjectLen / nK;     // 20261007 ZJH 投影位置
            const BvPt pt = r.ptCenter + r.vSearch * dS + vP * dU;                        // 20261007 ZJH 取样点
            double dV = 0.0;                                                              // 20261007 ZJH 灰度
            bAll = img.sample(pt.dX, pt.dY, &dV);                                         // 20261007 ZJH 取样（出图 = 无效）
            dSum += dV;                                                                   // 20261007 ZJH 累加
        }
        (*pVals)[static_cast<std::size_t>(i)] = bAll ? dSum / nK : 0.0;                   // 20261007 ZJH 平均
        (*pValid)[static_cast<std::size_t>(i)] = static_cast<char>(bAll ? 1 : 0);                            // 20261007 ZJH 有效
    }
}

// 20261007 ZJH 灰度管控（103）：候选边往搜索方向前 [pos+start, pos+start+len] 内的投影值都要在 [low, high]；落出投影范围按不合格
inline bool judgeGrayOk(const std::vector<double>& vecVals, const std::vector<char>& vecValid, double dSearchLen, double dPos, const BvJudgeGray& j) {
    if (!j.bEnable) return true;                                                          // 20261007 ZJH 没开：都合格
    const double dFrom = dPos + j.nStart + dSearchLen * 0.5;                              // 20261007 ZJH 起点（换成投影下标）
    const double dTo = dFrom + std::max(0, j.nLength);                                    // 20261007 ZJH 终点
    const int nFrom = static_cast<int>(std::ceil(dFrom));                                 // 20261007 ZJH 第一个整数下标
    const int nTo = static_cast<int>(std::floor(dTo));                                    // 20261007 ZJH 最后一个整数下标
    // 20261007 ZJH 区间伸出投影：判不合格（看不全不能算过）
    if (nFrom < 0 || nTo >= static_cast<int>(vecVals.size())) return false;
    // 20261007 ZJH 逐个下标看
    for (int i = nFrom; i <= nTo; ++i) {
        if (vecValid[static_cast<std::size_t>(i)] == 0) return false;                      // 20261007 ZJH 出图的不算过
        const double dV = vecVals[static_cast<std::size_t>(i)];                           // 20261007 ZJH 投影值
        if (dV < j.nLow || dV > j.nHigh) return false;                                    // 20261007 ZJH 出了 [低, 高]
    }
    return true;                                                                          // 20261007 ZJH 合格
}

// 20261007 ZJH 一个卡尺上某一极性的全部单边候选（未排序，按位置升序产生）
inline std::vector<BvEdgeCand> singleEdges(const std::vector<double>& vecVals, const std::vector<char>& vecValid, double dSearchLen,
                                           int nHalfWidth, double dContrast, BvEdgePolarity pol, const BvJudgeGray& judge) {
    std::vector<BvEdgeCand> vecOut;                                                       // 20261007 ZJH 结果
    const int nN = static_cast<int>(vecVals.size());                                      // 20261007 ZJH 投影点数
    const int nH = std::max(1, nHalfWidth);                                               // 20261007 ZJH 半宽（≥1）
    // 20261007 ZJH 差分响应 g[k]：位于 s_k + 0.5（k 与 k+1 之间），= 后 h 个均值 − 前 h 个均值；跨到无效点的不算
    std::vector<double> vecG(static_cast<std::size_t>(std::max(0, nN - 1)), 0.0);         // 20261007 ZJH 响应
    std::vector<char> vecGOk(vecG.size(), 0);                                             // 20261007 ZJH 响应有效
    for (int k = nH - 1; k + nH < nN; ++k) {   // 20261007 ZJH 逐个差分位置（前后各要 h 个投影点）
        double dAfter = 0.0, dBefore = 0.0;                                               // 20261007 ZJH 后 / 前 h 个的和
        bool bOk = true;                                                                  // 20261007 ZJH 全部有效
        // 20261007 ZJH 累加前后各 h 个
        for (int m = 0; m < nH && bOk; ++m) {
            bOk = vecValid[static_cast<std::size_t>(k + 1 + m)] != 0 && vecValid[static_cast<std::size_t>(k - m)] != 0;   // 20261007 ZJH 两侧都有效
            dAfter += vecVals[static_cast<std::size_t>(k + 1 + m)];                       // 20261007 ZJH 后侧
            dBefore += vecVals[static_cast<std::size_t>(k - m)];                          // 20261007 ZJH 前侧
        }
        vecG[static_cast<std::size_t>(k)] = bOk ? (dAfter - dBefore) / nH : 0.0;          // 20261007 ZJH 响应
        vecGOk[static_cast<std::size_t>(k)] = static_cast<char>(bOk ? 1 : 0);                               // 20261007 ZJH 有效
    }
    // 20261007 ZJH 按极性取号：暗→亮看 +g、亮→暗看 −g、不关心看 |g|
    auto fnF = [&](int k) {
        const double dG = vecG[static_cast<std::size_t>(k)];                              // 20261007 ZJH 响应
        if (pol == BvEdgePolarity::DarkToLight) return dG;                                // 20261007 ZJH 暗→亮
        if (pol == BvEdgePolarity::LightToDark) return -dG;                               // 20261007 ZJH 亮→暗
        return std::abs(dG);                                                              // 20261007 ZJH 不关心
    };
    const int nG = static_cast<int>(vecG.size());                                         // 20261007 ZJH 响应个数
    // 20261007 ZJH 逐个响应找局部极大（平台取第一个：左边严格小、右边不大）
    for (int k = 0; k < nG; ++k) {
        if (vecGOk[static_cast<std::size_t>(k)] == 0) continue;                           // 20261007 ZJH 无效
        const double dF = fnF(k);                                                         // 20261007 ZJH 本点
        if (dF < dContrast || dF <= 0.0) continue;                                        // 20261007 ZJH 不够对比度
        const bool bLeft = k > 0 && vecGOk[static_cast<std::size_t>(k - 1)] != 0;         // 20261007 ZJH 左邻有效
        const bool bRight = k + 1 < nG && vecGOk[static_cast<std::size_t>(k + 1)] != 0;   // 20261007 ZJH 右邻有效
        const double dL = bLeft ? fnF(k - 1) : -1e300;                                    // 20261007 ZJH 左邻值（无效当极小）
        const double dR = bRight ? fnF(k + 1) : -1e300;                                   // 20261007 ZJH 右邻值
        if (!(dF > dL && dF >= dR)) continue;                                             // 20261007 ZJH 不是局部极大
        double dDelta = 0.0;                                                              // 20261007 ZJH 亚像素偏移
        // 20261007 ZJH 两邻都有效：三点都为正时按高斯峰插值（对数抛物线——成像边缘的梯度剖面近高斯，普通抛物线在半像素相位上
        // 偏 0.05–0.07 px，合成图实测单点误差 0.15 px；BV 的插值闭源，近似），否则退回普通抛物线；都钳在 ±0.5
        if (bLeft && bRight) {
            if (dL > 0.0 && dR > 0.0) {   // 20261007 ZJH 三点都为正：按高斯峰（对数抛物线）
                const double dLnL = std::log(dL), dLnF = std::log(dF), dLnR = std::log(dR);   // 20261007 ZJH 取对数
                const double dDen = dLnL - 2.0 * dLnF + dLnR;                             // 20261007 ZJH 对数的二阶差分（极大处 < 0）
                if (dDen < 0.0) dDelta = std::clamp(0.5 * (dLnL - dLnR) / dDen, -0.5, 0.5);   // 20261007 ZJH 高斯峰顶偏移
            } else {
                const double dDen = dL - 2.0 * dF + dR;                                   // 20261007 ZJH 二阶差分（极大处 < 0）
                if (dDen < 0.0) dDelta = std::clamp(0.5 * (dL - dR) / dDen, -0.5, 0.5);    // 20261007 ZJH 抛物线顶点偏移
            }
        }
        BvEdgeCand c;                                                                     // 20261007 ZJH 候选
        c.dPos = -dSearchLen * 0.5 + k + 0.5 + dDelta;                                    // 20261007 ZJH 位置（离卡尺中心）
        c.dScore = dF;                                                                    // 20261007 ZJH 分数
        c.nSign = vecG[static_cast<std::size_t>(k)] >= 0.0 ? 1 : -1;                      // 20261007 ZJH 实际极性
        // 20261007 ZJH 103 灰度管控不过：不要
        if (!judgeGrayOk(vecVals, vecValid, dSearchLen, c.dPos, judge)) continue;
        vecOut.push_back(c);                                                              // 20261007 ZJH 收下
    }
    return vecOut;                                                                        // 20261007 ZJH 交回
}

// 20261007 ZJH 一个卡尺的全部候选（单边或双边，已按 BV 的排序规则排好）
inline std::vector<BvEdgeCand> caliperCandidates(const BvGrayView& img, const BvCaliperRect& r, const BvEdgeParams& ep) {
    std::vector<double> vecVals;                                                          // 20261007 ZJH 投影
    std::vector<char> vecValid;                                                           // 20261007 ZJH 有效
    caliperProfile(img, r, &vecVals, &vecValid);                                          // 20261007 ZJH 投影
    std::vector<BvEdgeCand> vecCand;                                                      // 20261007 ZJH 候选
    // 20261007 ZJH 单边：直接取
    if (!ep.bDualEdge) {
        vecCand = singleEdges(vecVals, vecValid, r.dSearchLen, ep.nHalfWidth, ep.dContrast, ep.polarity, ep.judge);   // 20261007 ZJH 单边：直接取该极性的候选
    } else {
        // 20261007 ZJH 双边：第一极性的边 + 其后第一个第二极性的边（期望宽度 BV 不设，近似），取中点、分数取两者均值
        const BvEdgePolarity pol2 = secondPolarityOf(ep.polarity);                        // 20261007 ZJH 第二极性
        const std::vector<BvEdgeCand> v1 = singleEdges(vecVals, vecValid, r.dSearchLen, ep.nHalfWidth, ep.dContrast, ep.polarity, ep.judge);   // 20261007 ZJH 第一边
        const std::vector<BvEdgeCand> v2 = singleEdges(vecVals, vecValid, r.dSearchLen, ep.nHalfWidth, ep.dContrast, pol2, ep.judge);         // 20261007 ZJH 第二边
        // 20261007 ZJH 逐个第一边配对
        for (const BvEdgeCand& e1 : v1) {
            // 20261007 ZJH 找它之后最近的第二边（同一点不配自己：位置要严格大）
            for (const BvEdgeCand& e2 : v2) {
                if (e2.dPos > e1.dPos + 1e-9) {   // 20261007 ZJH 在第一边之后：配成一对
                    BvEdgeCand c;                                                         // 20261007 ZJH 一对
                    c.dPos = (e1.dPos + e2.dPos) * 0.5;                                   // 20261007 ZJH 中点（BV 缺省拟合中心线，FitLineIndex 0）
                    c.dScore = (e1.dScore + e2.dScore) * 0.5;                             // 20261007 ZJH 分数
                    c.nSign = e1.nSign;                                                   // 20261007 ZJH 第一边极性
                    vecCand.push_back(c);                                                 // 20261007 ZJH 收下
                    break;                                                                // 20261007 ZJH 只配最近的一个
                }
            }
        }
    }
    // 20261007 ZJH 排序：按分数降序（同分按位置）或按位置升序（不按分数排时的编号顺序闭源，按位置近似，09 §9.16 第 6 条）
    if (ep.bSortByScore) {
        std::stable_sort(vecCand.begin(), vecCand.end(), [](const BvEdgeCand& a, const BvEdgeCand& b) { return a.dScore > b.dScore; });   // 20261007 ZJH 分数降序（稳定排序：同分保持位置序）
    } else {
        std::stable_sort(vecCand.begin(), vecCand.end(), [](const BvEdgeCand& a, const BvEdgeCand& b) { return a.dPos < b.dPos; });   // 20261007 ZJH 位置升序
    }
    return vecCand;                                                                       // 20261007 ZJH 交回
}

// 20261007 ZJH 一个卡尺按 FitPointIndex 取出的点（没有这么多候选 = 这个卡尺不出点）
inline bool caliperPick(const BvGrayView& img, const BvCaliperRect& r, const BvEdgeParams& ep, BvPt* pPt) {
    const std::vector<BvEdgeCand> vecCand = caliperCandidates(img, r, ep);                // 20261007 ZJH 候选
    const int nIdx = std::max(0, ep.nFitIndex);                                           // 20261007 ZJH 取第几个
    if (nIdx >= static_cast<int>(vecCand.size())) return false;                           // 20261007 ZJH 不够：不出点
    *pPt = r.ptCenter + r.vSearch * vecCand[static_cast<std::size_t>(nIdx)].dPos;         // 20261007 ZJH 换回图像坐标
    return true;                                                                          // 20261007 ZJH 出点
}

// ============================================================================
// 20261007 ZJH 四、拟合点、找线、找圆
// ============================================================================

// 20261007 ZJH 一个拟合点（BV GetFitData + GetUsed：按卡尺顺序；被掩模或没找到边的卡尺不出点）
struct BvFitPoint {
    BvPt pt;              // 20261007 ZJH 原始边缘点
    int  nCaliper = 0;    // 20261007 ZJH 来自第几个卡尺
    bool bUsed = true;    // 20261007 ZJH 参与了最终拟合（被剔为局外点 = 假）
};

// 20261007 ZJH 卡尺 k 是否被掩模（逐卡尺布尔，S-TL-15；表比卡尺短时多出来的卡尺不掩模）
inline bool caliperMasked(const std::vector<bool>& vecMask, int k) {
    return k >= 0 && k < static_cast<int>(vecMask.size()) && vecMask[static_cast<std::size_t>(k)];   // 20261007 ZJH 查表
}

// 20261007 ZJH 一条找线工具（运行态，起止点已经随动过）
struct BvLineSpec {
    BvPt              ptStart;                       // 20261007 ZJH 起点
    BvPt              ptEnd;                         // 20261007 ZJH 终点
    int               nCaliperNum = 20;              // 20261007 ZJH 卡尺个数（≥2）
    double            dSearchLen = 50.0;             // 20261007 ZJH 搜索长
    double            dProjectLen = 5.0;             // 20261007 ZJH 投影长
    double            dSearchRotation = kCalPi / 2;  // 20261007 ZJH 搜索方向 = 线方向 + 这个角（弧度，BV 正向）
    std::vector<bool> vecMask;                       // 20261007 ZJH 逐卡尺掩模
    int               nOutPoints = 10;               // 20261007 ZJH 剔除局外点个数（eRansacRobust 绝对个数）
    BvEdgeParams      edge;                          // 20261007 ZJH 取边参数
};

// 20261007 ZJH 找线结果：拟合线（过 P1、P2，方向与起→止同向）、全部拟合点
struct BvLineResult {
    bool                    bOk = false;    // 20261007 ZJH 拟合成功
    BvPt                    ptP1;           // 20261007 ZJH 线段端点 1（首个参与点在线上的投影）
    BvPt                    ptP2;           // 20261007 ZJH 线段端点 2（末个参与点在线上的投影）
    BvPt                    vDir{1.0, 0.0};  // 20261007 ZJH 单位方向（与起→止同向）
    double                  dRms = 0.0;     // 20261007 ZJH 参与点到线的均方根距离（BV 也算但不用）
    std::vector<BvFitPoint> vecPts;         // 20261007 ZJH 拟合点
};

// 20261007 ZJH 沿线等分布卡尺：第 k 个中心 = 起点 + k/(N−1)·(终点−起点)（端点卡尺落在两端，近似，09 §9.16 第 6 条）；
// 起止点重合时方向无定义，返回空
inline std::vector<BvCaliperRect> lineCalipers(const BvLineSpec& s) {
    std::vector<BvCaliperRect> vec;                                                       // 20261007 ZJH 结果
    const BvPt vD = s.ptEnd - s.ptStart;                                                  // 20261007 ZJH 起→止
    const double dLen = lengthOf(vD);                                                     // 20261007 ZJH 长度
    if (!(dLen > 1e-9) || s.nCaliperNum < 2) return vec;                                  // 20261007 ZJH 退化：不布
    const BvPt vU = vD * (1.0 / dLen);                                                    // 20261007 ZJH 线方向
    const BvPt vS = rotateOf(vU, s.dSearchRotation);                                      // 20261007 ZJH 搜索方向
    // 20261007 ZJH 逐个卡尺
    for (int k = 0; k < s.nCaliperNum; ++k) {
        BvCaliperRect r;                                                                  // 20261007 ZJH 一个卡尺
        r.ptCenter = s.ptStart + vD * (static_cast<double>(k) / (s.nCaliperNum - 1));     // 20261007 ZJH 中心
        r.vSearch = vS;                                                                   // 20261007 ZJH 搜索方向
        r.dSearchLen = s.dSearchLen;                                                      // 20261007 ZJH 搜索长
        r.dProjectLen = s.dProjectLen;                                                    // 20261007 ZJH 投影长
        vec.push_back(r);                                                                 // 20261007 ZJH 收下
    }
    return vec;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 正交最小二乘拟合直线（只用参与点）：重心 + 协方差主轴方向。少于 2 点或点全重合返回假
inline bool fitLineTls(const std::vector<BvFitPoint>& vecPts, BvPt* pCentroid, BvPt* pDir) {
    double dSx = 0.0, dSy = 0.0;                                                          // 20261007 ZJH 坐标和
    int nN = 0;                                                                           // 20261007 ZJH 参与点数
    for (const BvFitPoint& p : vecPts) {   // 20261007 ZJH 累加参与点求重心
        if (!p.bUsed) continue;                                                           // 20261007 ZJH 剔掉的不算
        dSx += p.pt.dX; dSy += p.pt.dY; ++nN;                                             // 20261007 ZJH 累加
    }
    if (nN < 2) return false;                                                             // 20261007 ZJH 不够两点
    const BvPt c{dSx / nN, dSy / nN};                                                     // 20261007 ZJH 重心
    double dXx = 0.0, dYy = 0.0, dXy = 0.0;                                               // 20261007 ZJH 二阶中心矩
    for (const BvFitPoint& p : vecPts) {   // 20261007 ZJH 累加二阶中心矩
        if (!p.bUsed) continue;                                                           // 20261007 ZJH 剔掉的不算
        const BvPt d = p.pt - c;                                                          // 20261007 ZJH 去重心
        dXx += d.dX * d.dX; dYy += d.dY * d.dY; dXy += d.dX * d.dY;                       // 20261007 ZJH 累加
    }
    if (dXx + dYy <= 1e-24) return false;                                                 // 20261007 ZJH 点全重合：方向无定义
    const double dPhi = 0.5 * std::atan2(2.0 * dXy, dXx - dYy);                           // 20261007 ZJH 主轴角
    *pCentroid = c;                                                                       // 20261007 ZJH 交出重心
    *pDir = BvPt{std::cos(dPhi), std::sin(dPhi)};                                         // 20261007 ZJH 交出方向
    return true;                                                                          // 20261007 ZJH 成功
}

// 20261007 ZJH 点到（过 c、方向 u 的）直线的有符号距离
inline double distToLine(const BvPt& p, const BvPt& c, const BvPt& u) { return crossOf(u, p - c); }

// 20261007 ZJH 找线（scFindLine::Execute 的等价）：布卡尺 → 逐卡尺取点 → 剔 n 个最大残差点（至少留 2 点）→ 正交最小二乘。
// 拟合方向朝起→止；P1 / P2 = 首个 / 末个参与点在线上的投影
inline BvLineResult findLine(const BvGrayView& img, const BvLineSpec& s) {
    BvLineResult res;                                                                     // 20261007 ZJH 结果
    const std::vector<BvCaliperRect> vecCal = lineCalipers(s);                           // 20261007 ZJH 卡尺
    if (vecCal.empty()) return res;                                                       // 20261007 ZJH 退化：失败
    // 20261007 ZJH 逐卡尺取点（被掩模的跳过）
    for (int k = 0; k < static_cast<int>(vecCal.size()); ++k) {
        if (caliperMasked(s.vecMask, k)) continue;                                        // 20261007 ZJH 掩模
        BvPt pt;                                                                          // 20261007 ZJH 边缘点
        if (caliperPick(img, vecCal[static_cast<std::size_t>(k)], s.edge, &pt)) res.vecPts.push_back(BvFitPoint{pt, k, true});   // 20261007 ZJH 收下
    }
    const int nCount = static_cast<int>(res.vecPts.size());                               // 20261007 ZJH 点数
    if (nCount < 2) return res;                                                           // 20261007 ZJH 不够两点：失败
    const int nRemove = std::clamp(s.nOutPoints, 0, nCount - 2);                          // 20261007 ZJH 实际剔几个（至少留 2 点）
    BvPt c, u;                                                                            // 20261007 ZJH 重心、方向
    // 20261007 ZJH 逐个剔残差最大的点
    for (int r = 0; r < nRemove; ++r) {
        if (!fitLineTls(res.vecPts, &c, &u)) return res;                                  // 20261007 ZJH 拟合不出：失败
        int nWorst = -1;                                                                  // 20261007 ZJH 最大残差点
        double dWorst = -1.0;                                                             // 20261007 ZJH 最大残差
        for (int i = 0; i < nCount; ++i) {   // 20261007 ZJH 找残差最大的参与点
            const BvFitPoint& p = res.vecPts[static_cast<std::size_t>(i)];                // 20261007 ZJH 一个点
            if (!p.bUsed) continue;                                                       // 20261007 ZJH 已剔
            const double dD = std::abs(distToLine(p.pt, c, u));                           // 20261007 ZJH 残差
            if (dD > dWorst) { dWorst = dD; nWorst = i; }                                 // 20261007 ZJH 更大
        }
        if (nWorst >= 0) res.vecPts[static_cast<std::size_t>(nWorst)].bUsed = false;      // 20261007 ZJH 剔掉
    }
    if (!fitLineTls(res.vecPts, &c, &u)) return res;                                      // 20261007 ZJH 最终拟合
    if (dotOf(u, s.ptEnd - s.ptStart) < 0.0) u = u * -1.0;                                // 20261007 ZJH 方向朝起→止
    int nFirst = -1, nLast = -1;                                                          // 20261007 ZJH 首 / 末参与点
    double dSq = 0.0;                                                                     // 20261007 ZJH 残差平方和
    int nUsed = 0;                                                                        // 20261007 ZJH 参与点数
    for (int i = 0; i < nCount; ++i) {   // 20261007 ZJH 统计参与点
        const BvFitPoint& p = res.vecPts[static_cast<std::size_t>(i)];                    // 20261007 ZJH 一个点
        if (!p.bUsed) continue;                                                           // 20261007 ZJH 已剔
        if (nFirst < 0) nFirst = i;                                                       // 20261007 ZJH 首个
        nLast = i;                                                                        // 20261007 ZJH 末个
        const double dD = distToLine(p.pt, c, u);                                         // 20261007 ZJH 残差
        dSq += dD * dD; ++nUsed;                                                          // 20261007 ZJH 累加
    }
    // 20261007 ZJH 点在线上的投影
    auto fnProj = [&](const BvPt& p) { return c + u * dotOf(p - c, u); };
    res.ptP1 = fnProj(res.vecPts[static_cast<std::size_t>(nFirst)].pt);                  // 20261007 ZJH 端点 1
    res.ptP2 = fnProj(res.vecPts[static_cast<std::size_t>(nLast)].pt);                   // 20261007 ZJH 端点 2
    // 20261007 ZJH 只有一个参与点的退化（不会发生：至少 2 点）兜底：端点沿方向错开
    if (lengthOf(res.ptP2 - res.ptP1) < 1e-12) res.ptP2 = res.ptP1 + u;
    res.vDir = u;                                                                         // 20261007 ZJH 方向
    res.dRms = nUsed > 0 ? std::sqrt(dSq / nUsed) : 0.0;                                  // 20261007 ZJH 均方根
    res.bOk = true;                                                                       // 20261007 ZJH 成功
    return res;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 辅助点 FindLineUseMidPoint / FindLineUsePoint（06 §1.10、S-TL-16）：S = 首个参与点、E = 末个参与点、中点 = (S+E)/2——
// 是原始边缘点，不是拟合线上的投影。点列空 → 假（BV 同）；点列非空却没有参与点 → BV 返回 (0,0) 且成功（X-78），
// Quartz 按 QZ-06 改为假（调用方记 −31−j，差异登记表 P2-4a）
inline bool usedMidpoint(const std::vector<BvFitPoint>& vecPts, BvPt* pMid, BvPt* pStart, BvPt* pEnd) {
    int nFirst = -1, nLast = -1;                                                          // 20261007 ZJH 首 / 末参与点
    for (int i = 0; i < static_cast<int>(vecPts.size()); ++i) {   // 20261007 ZJH 找首个与末个参与点
        if (!vecPts[static_cast<std::size_t>(i)].bUsed) continue;                         // 20261007 ZJH 剔掉的不算
        if (nFirst < 0) nFirst = i;                                                       // 20261007 ZJH 首个
        nLast = i;                                                                        // 20261007 ZJH 末个
    }
    if (nFirst < 0) return false;                                                         // 20261007 ZJH 空或无参与点：失败
    const BvPt s = vecPts[static_cast<std::size_t>(nFirst)].pt;                           // 20261007 ZJH S
    const BvPt e = vecPts[static_cast<std::size_t>(nLast)].pt;                            // 20261007 ZJH E
    if (pStart) *pStart = s;                                                              // 20261007 ZJH 交出 S
    if (pEnd) *pEnd = e;                                                                  // 20261007 ZJH 交出 E
    if (pMid) *pMid = (s + e) * 0.5;                                                      // 20261007 ZJH 交出中点
    return true;                                                                          // 20261007 ZJH 成功
}

// 20261007 ZJH 两条无限长直线求交（sfInterSectLineLine；直线 = 一点 + 方向）：平行（含重合）返回假（−35）
inline bool intersectLines(const BvPt& a, const BvPt& da, const BvPt& b, const BvPt& db, BvPt* pOut) {
    const double dCross = crossOf(da, db);                                                // 20261007 ZJH 方向叉积
    const double dScale = lengthOf(da) * lengthOf(db);                                    // 20261007 ZJH 量纲（相对判平行）
    if (!(dScale > 0.0) || std::abs(dCross) <= 1e-12 * dScale) return false;              // 20261007 ZJH 平行 / 退化
    const double dT = crossOf(b - a, db) / dCross;                                        // 20261007 ZJH 沿 a 的参数
    *pOut = a + da * dT;                                                                  // 20261007 ZJH 交点
    return true;                                                                          // 20261007 ZJH 成功
}

// 20261007 ZJH 一个找圆工具（运行态，圆心与起始角已经随动过）
struct BvCircleSpec {
    BvPt              ptCenter;                      // 20261007 ZJH 圆心
    double            dRadius = 100.0;               // 20261007 ZJH 半径
    double            dArcStart = 0.0;               // 20261007 ZJH 起始角（弧度，BV 正向）
    double            dArcSpan = 2.0 * kCalPi;       // 20261007 ZJH 张角（弧度）
    int               nCaliperNum = 20;              // 20261007 ZJH 卡尺个数
    double            dSearchLen = 50.0;             // 20261007 ZJH 搜索长
    double            dProjectLen = 20.0;            // 20261007 ZJH 投影长
    bool              bOutward = false;              // 20261007 ZJH 离心搜索（假 = 向心 eInward）
    std::vector<bool> vecMask;                       // 20261007 ZJH 逐卡尺掩模
    int               nOutPoints = 10;               // 20261007 ZJH 剔除局外点个数（找圆是 eRobust，09 §9.13 第 2 条）
    BvEdgeParams      edge;                          // 20261007 ZJH 取边参数
};

// 20261007 ZJH 找圆结果
struct BvCircleResult {
    bool                    bOk = false;     // 20261007 ZJH 成功
    BvPt                    ptCenter;        // 20261007 ZJH 圆心
    double                  dRadius = 0.0;   // 20261007 ZJH 半径
    std::vector<BvFitPoint> vecPts;          // 20261007 ZJH 拟合点
};

// 20261007 ZJH 沿圆弧等分布卡尺：整圈（|张角| ≥ 2π）按 N 等分、否则首尾落在弧两端；卡尺中心在半径 r 上、搜索方向径向（向心为负）
inline std::vector<BvCaliperRect> circleCalipers(const BvCircleSpec& s) {
    std::vector<BvCaliperRect> vec;                                                       // 20261007 ZJH 结果
    if (s.nCaliperNum < 2 || !(s.dRadius > 0.0)) return vec;                              // 20261007 ZJH 退化
    // 20261007 ZJH 整圈：BV 的 Model.xml 按 %f 存弧度（6.283185 比 2π 小 3e-7），容差放到 1e-5，否则首尾两个卡尺几乎落在同一处
    const bool bFull = std::abs(s.dArcSpan) >= 2.0 * kCalPi - 1e-5;
    const double dStep = bFull ? s.dArcSpan / s.nCaliperNum : s.dArcSpan / (s.nCaliperNum - 1);   // 20261007 ZJH 角步长
    for (int k = 0; k < s.nCaliperNum; ++k) {   // 20261007 ZJH 逐个卡尺布在圆弧上
        const double dA = s.dArcStart + dStep * k;                                        // 20261007 ZJH 卡尺角
        const BvPt vR{std::cos(dA), std::sin(dA)};                                        // 20261007 ZJH 径向（sc2Vector(r,θ) 约定）
        BvCaliperRect r;                                                                  // 20261007 ZJH 一个卡尺
        r.ptCenter = s.ptCenter + vR * s.dRadius;                                         // 20261007 ZJH 中心
        r.vSearch = s.bOutward ? vR : vR * -1.0;                                          // 20261007 ZJH 离心 / 向心
        r.dSearchLen = s.dSearchLen;                                                      // 20261007 ZJH 搜索长
        r.dProjectLen = s.dProjectLen;                                                    // 20261007 ZJH 投影长
        vec.push_back(r);                                                                 // 20261007 ZJH 收下
    }
    return vec;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 圆拟合（只用参与点）：Kasa 代数解起步，再按几何距离做 Gauss-Newton（≤20 步）。少于 3 点或共线返回假
inline bool fitCircleLs(const std::vector<BvFitPoint>& vecPts, BvPt* pCenter, double* pRadius) {
    double dMx = 0.0, dMy = 0.0;                                                          // 20261007 ZJH 重心（去重心改善条件数）
    int nN = 0;                                                                           // 20261007 ZJH 参与点数
    for (const BvFitPoint& p : vecPts) {   // 20261007 ZJH 累加参与点（重心与尺度）
        if (!p.bUsed) continue;                                                           // 20261007 ZJH 剔掉的不算
        dMx += p.pt.dX; dMy += p.pt.dY; ++nN;                                             // 20261007 ZJH 累加
    }
    if (nN < 3) return false;                                                             // 20261007 ZJH 不够三点
    dMx /= nN; dMy /= nN;                                                                 // 20261007 ZJH 重心
    // 20261007 ZJH Kasa：最小化 Σ(x²+y²+Dx+Ey+F)²，正规方程 3×3
    double a[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};                                   // 20261007 ZJH 系数矩阵
    double b[3] = {0, 0, 0};                                                              // 20261007 ZJH 右端
    for (const BvFitPoint& p : vecPts) {   // 20261007 ZJH 累加法方程
        if (!p.bUsed) continue;                                                           // 20261007 ZJH 剔掉的不算
        const double x = p.pt.dX - dMx, y = p.pt.dY - dMy, z = x * x + y * y;             // 20261007 ZJH 去重心坐标
        const double v[3] = {x, y, 1.0};                                                  // 20261007 ZJH 行向量
        for (int i = 0; i < 3; ++i) {   // 20261007 ZJH 外积进 3×3 法方程
            for (int j = 0; j < 3; ++j) a[i][j] += v[i] * v[j];                           // 20261007 ZJH AᵀA
            b[i] -= v[i] * z;                                                             // 20261007 ZJH −Aᵀz
        }
    }
    // 20261007 ZJH 3×3 克拉默法则解 [D E F]
    auto fnDet = [](const double m[3][3]) {
        return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])   // 20261007 ZJH 3×3 行列式（按第一行展开）
             + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    };
    const double dDet = fnDet(a);                                                         // 20261007 ZJH 主行列式
    if (std::abs(dDet) < 1e-18) return false;                                             // 20261007 ZJH 共线：失败
    double sol[3] = {0, 0, 0};                                                            // 20261007 ZJH 解
    for (int c = 0; c < 3; ++c) {   // 20261007 ZJH 克拉默法则逐列求解
        double m[3][3];                                                                   // 20261007 ZJH 换列后的矩阵
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m[i][j] = (j == c) ? b[i] : a[i][j];   // 20261007 ZJH 第 c 列换成右端
        sol[c] = fnDet(m) / dDet;                                                         // 20261007 ZJH 克拉默
    }
    double dCx = -sol[0] * 0.5, dCy = -sol[1] * 0.5;                                      // 20261007 ZJH 圆心（去重心坐标）
    const double dR2 = dCx * dCx + dCy * dCy - sol[2];                                    // 20261007 ZJH 半径平方
    if (!(dR2 > 0.0)) return false;                                                       // 20261007 ZJH 无实圆
    double dR = std::sqrt(dR2);                                                           // 20261007 ZJH 半径
    // 20261007 ZJH Gauss-Newton：残差 e_i = |p_i − c| − r，雅可比行 [−dx/d, −dy/d, −1]
    for (int it = 0; it < 20; ++it) {
        double h[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};                               // 20261007 ZJH JᵀJ
        double g[3] = {0, 0, 0};                                                          // 20261007 ZJH −Jᵀe
        for (const BvFitPoint& p : vecPts) {   // 20261007 ZJH 逐点累加雅可比
            if (!p.bUsed) continue;                                                       // 20261007 ZJH 剔掉的不算
            const double dx = p.pt.dX - dMx - dCx, dy = p.pt.dY - dMy - dCy;              // 20261007 ZJH 到圆心
            const double d = std::sqrt(dx * dx + dy * dy);                                // 20261007 ZJH 距离
            if (d < 1e-12) continue;                                                      // 20261007 ZJH 点在圆心上：跳过
            const double j[3] = {-dx / d, -dy / d, -1.0};                                 // 20261007 ZJH 雅可比行
            const double e = d - dR;                                                      // 20261007 ZJH 残差
            for (int r = 0; r < 3; ++r) {   // 20261007 ZJH JᵀJ 与 Jᵀe 按行累加
                for (int c = 0; c < 3; ++c) h[r][c] += j[r] * j[c];                       // 20261007 ZJH JᵀJ
                g[r] -= j[r] * e;                                                         // 20261007 ZJH −Jᵀe
            }
        }
        const double dH = fnDet(h);                                                       // 20261007 ZJH 行列式
        if (std::abs(dH) < 1e-18) break;                                                  // 20261007 ZJH 奇异：停在当前解
        double dl[3] = {0, 0, 0};                                                         // 20261007 ZJH 步长
        for (int c = 0; c < 3; ++c) {   // 20261007 ZJH 逐列解出步长
            double m[3][3];                                                               // 20261007 ZJH 换列
            for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) m[r][k] = (k == c) ? g[r] : h[r][k];   // 20261007 ZJH 第 c 列换成右端
            dl[c] = fnDet(m) / dH;                                                        // 20261007 ZJH 克拉默
        }
        dCx += dl[0]; dCy += dl[1]; dR += dl[2];                                          // 20261007 ZJH 走一步
        if (std::abs(dl[0]) + std::abs(dl[1]) + std::abs(dl[2]) < 1e-10) break;           // 20261007 ZJH 收敛
    }
    if (!(dR > 0.0) || !std::isfinite(dR) || !std::isfinite(dCx) || !std::isfinite(dCy)) return false;   // 20261007 ZJH 发散：失败
    *pCenter = BvPt{dCx + dMx, dCy + dMy};                                                // 20261007 ZJH 加回重心
    *pRadius = dR;                                                                        // 20261007 ZJH 半径
    return true;                                                                          // 20261007 ZJH 成功
}

// 20261007 ZJH 找圆（scFindCircle::Execute 的等价）：布卡尺 → 逐卡尺取点 → 剔 n 个最大径向残差点（至少留 3 点）→ 圆拟合
inline BvCircleResult findCircle(const BvGrayView& img, const BvCircleSpec& s) {
    BvCircleResult res;                                                                   // 20261007 ZJH 结果
    const std::vector<BvCaliperRect> vecCal = circleCalipers(s);                          // 20261007 ZJH 卡尺
    if (vecCal.empty()) return res;                                                       // 20261007 ZJH 退化：失败
    for (int k = 0; k < static_cast<int>(vecCal.size()); ++k) {   // 20261007 ZJH 逐个卡尺取边点
        if (caliperMasked(s.vecMask, k)) continue;                                        // 20261007 ZJH 掩模
        BvPt pt;                                                                          // 20261007 ZJH 边缘点
        if (caliperPick(img, vecCal[static_cast<std::size_t>(k)], s.edge, &pt)) res.vecPts.push_back(BvFitPoint{pt, k, true});   // 20261007 ZJH 收下
    }
    const int nCount = static_cast<int>(res.vecPts.size());                               // 20261007 ZJH 点数
    if (nCount < 3) return res;                                                           // 20261007 ZJH 不够三点
    const int nRemove = std::clamp(s.nOutPoints, 0, nCount - 3);                          // 20261007 ZJH 实际剔几个（至少留 3 点）
    BvPt c;                                                                               // 20261007 ZJH 圆心
    double dR = 0.0;                                                                      // 20261007 ZJH 半径
    for (int r = 0; r < nRemove; ++r) {   // 20261007 ZJH 最多剔 nRemove 个局外点
        if (!fitCircleLs(res.vecPts, &c, &dR)) return res;                                // 20261007 ZJH 拟合不出：失败
        int nWorst = -1;                                                                  // 20261007 ZJH 最大残差点
        double dWorst = -1.0;                                                             // 20261007 ZJH 最大残差
        for (int i = 0; i < nCount; ++i) {   // 20261007 ZJH 找残差最大的参与点
            const BvFitPoint& p = res.vecPts[static_cast<std::size_t>(i)];                // 20261007 ZJH 一个点
            if (!p.bUsed) continue;                                                       // 20261007 ZJH 已剔
            const double dD = std::abs(lengthOf(p.pt - c) - dR);                          // 20261007 ZJH 径向残差
            if (dD > dWorst) { dWorst = dD; nWorst = i; }                                 // 20261007 ZJH 更大
        }
        if (nWorst >= 0) res.vecPts[static_cast<std::size_t>(nWorst)].bUsed = false;      // 20261007 ZJH 剔掉
    }
    if (!fitCircleLs(res.vecPts, &c, &dR)) return res;                                    // 20261007 ZJH 最终拟合
    res.ptCenter = c;                                                                     // 20261007 ZJH 圆心
    res.dRadius = dR;                                                                     // 20261007 ZJH 半径
    res.bOk = true;                                                                       // 20261007 ZJH 成功
    return res;                                                                           // 20261007 ZJH 交回
}

}   // namespace quartz::tools::bv
