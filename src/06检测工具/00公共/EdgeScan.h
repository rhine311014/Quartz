#pragma once
// ============================================================================
// 20261103 ZJH 用户 11-03「这个曲线图不友好…还有找不到边的情况」：卡尺「自动」找边（照用户自己的 DEMO——C:\Users\XL\Desktop\DEMO
// 的 vision/Caliper.cpp，对应 VisionPro 卡尺的「对比度 + 信噪比」思路）。HALCON measure_pos / pairs 用固定 σ + 固定幅值阈值，
// 纹理一强就被纹理边淹没、边一弱就找不到；这里换成：
//   1) 沿量测方向逐像素采样，垂直方向取 2×半宽+1 条线平均（抑制与线垂直方向的噪声与纹理）；
//   2) 多尺度：σ = 1/2/4/8 的尺度归一化一阶导数 σ·d(G_σ*p)/dt（阶跃边在各尺度响应相同，细纹理在大尺度被抹平）；
//   3) 按信噪比选边：SNR = |响应| / (1.4826·局部 MAD)，局部窗口两侧各留 3σ 保护带（同雷达 CFAR），纹理与噪声都算「噪声」；
//      候选必须跨尺度确认（相邻尺度同极性同位置也在），孤立的噪声峰不算；
//   4) 两个通道：灰度（亮度台阶）与纹理（横向相邻像素差的平均 = 粗糙度），后者找网点区 / 光滑区这类平均亮度几乎不变的分界；
//   5) 选好边后在不会把相邻边平滑到一起的尺度里取定位最准的那个（σ/SNR 最小）；
//   6) 锁定（波形上单击一个峰）后按「同极性 + 位置先验 + 对比度相似」打分，信噪比不够或有几乎一样好的第二候选就判「不可靠」，不给错的数。
// 纯 C++（std::vector），header-only、全 inline：卡尺插件与用例共用一份（同 ToolHelpers.h 的定位，不进 ABI）。
// 采样（HALCON 取灰度）在卡尺插件里做，本文件只吃采好的剖面。各常量与推导照 DEMO 原样（注释里的实测数据也是 DEMO 的）
// ============================================================================
#include <algorithm>   // std::sort / std::nth_element / std::min / std::max
#include <array>       // std::array：尺度表
#include <cmath>       // std::exp / std::log / std::abs / std::ceil / std::lround
#include <cstddef>     // std::ptrdiff_t
#include <vector>      // std::vector：剖面与响应

namespace quartz::tools::edgescan {

inline constexpr std::array<double, 4> kSigmas{1.0, 2.0, 4.0, 8.0};   // 20261103 ZJH 尝试的尺度（像素）
inline constexpr double kMadToSigma = 1.4826;      // 20261103 ZJH MAD → 高斯标准差的换算系数
inline constexpr double kNoiseFloorRatio = 0.02;   // 20261103 ZJH 噪声下限 = 2% × 最大响应：干净图上 MAD≈0，限制 SNR 最高 50
inline constexpr double kNoiseFloorAbs = 0.05;     // 20261103 ZJH 噪声绝对下限（灰度）
inline constexpr double kMinLearnSnr = 5.0;        // 20261103 ZJH 选边要求的最低信噪比：平坦噪声图上偶然的最大响应约 2~3
inline constexpr double kMinMeasureSnr = 4.0;      // 20261103 ZJH 判「可靠」的缺省信噪比门槛（参数 minSnr 的缺省）
inline constexpr double kMinCandidateSnr = 2.0;    // 20261103 ZJH 进候选的最低信噪比（更低的局部极值当噪声）
inline constexpr double kComfortSnr = 10.0;        // 20261103 ZJH 选尺度：信噪比 ≥ 10 的尺度里取 σ/SNR 最小（定位误差 ≈ 1.22·σ/SNR）
inline constexpr double kSignificantRatio = 0.25;  // 20261103 ZJH 显著候选：SNR ≥ max(5, 0.25 × 本尺度最高)
inline constexpr double kSameEdgeTol = 3.0;        // 20261103 ZJH 不同尺度上相距 ≤ 3 像素（或 ≤ σ）的候选视为同一条边
inline constexpr double kNeighborScanSigma = 2.0;  // 20261103 ZJH 只在 σ ≤ 2 的细尺度上找相邻边（大尺度会把相邻边合成一个假峰）
inline constexpr double kNeighborSigmaRatio = 3.0; // 20261103 ZJH 尺度上限 = 邻边距离 / 3（高斯导数 ±3σ 内两条边会互相干扰）
inline constexpr double kValleyRatio = 0.3;        // 20261103 ZJH 同极性两峰之间响应跌破较小峰的 30% 才算两条分开的边
inline constexpr double kAmbiguityRatio = 0.85;    // 20261103 ZJH 第二候选得分 ≥ 0.85 × 最佳 → 有歧义，判不可靠
inline constexpr double kPosPriorMin = 5.0;        // 20261103 ZJH 位置先验标准差下限（像素）
inline constexpr double kPosPriorRatio = 0.15;     // 20261103 ZJH 位置先验标准差 = max(5, 0.15 × 量测长度)
inline constexpr double kContrastLogSd = 0.7;      // 20261103 ZJH 对比度相似度：ln(对比度比) 的标准差（2 倍差异权重约 0.6）
inline constexpr double kKernelSigmas = 4.0;       // 20261103 ZJH 导数核半径 4σ（截在 3σ 时周期纹理会从截断处漏进来）
inline constexpr double kPadSigmas = kKernelSigmas;   // 20261103 ZJH 剖面两端各向外多采一个最大核半径：端点附近的边也有完整响应
inline constexpr int kNoiseWindowMin = 16;         // 20261103 ZJH 局部噪声窗口半宽下限（样本）
inline constexpr double kNoiseWindowSigmas = 8.0;  // 20261103 ZJH 局部噪声窗口半宽 = max(16, 8σ)
inline constexpr double kChannelPreferTol = 3.0;   // 20261103 ZJH 灰度边与纹理边都找到、又不是同一条时，纹理边要离参考点近 3 像素以上才用
inline constexpr double kLockNeighborRatio = 0.5;  // 20261103 ZJH 锁边：位置容差 = 0.5 × 最近同极性邻峰距离
inline constexpr double kLockMinPosTol = 2.0;      // 20261103 ZJH 锁边：位置容差下限
inline constexpr double kLockSnrRatio = 0.5;       // 20261103 ZJH 锁边：信噪比门槛 = 0.5 × 这条边的信噪比
inline constexpr double kLockMaxSnr = 20.0;        // 20261103 ZJH 锁边：信噪比门槛上限
inline constexpr double kPosGateSd = 1.5;          // 20261103 ZJH 锁定测量的位置门：离锁定位置超过 1.5 个位置标准差的候选不要（锁边时容差 = 邻峰距离 / 2，邻峰正好在 2 个标准差上）
inline constexpr double kLockContrastRatio = 0.5;  // 20261103 ZJH 锁边：最小对比度比（同 VisionPro 把对比度阈值设在目标边与干扰边之间）

// 20261103 ZJH 沿量测方向的剖面：下标 k ↔ 线上位置 t = k − nPad（像素，0 = 量测框起点）
struct Profile {
    std::vector<double> vecValues;     // 20261103 ZJH 灰度通道：垂直方向平均后的灰度
    std::vector<double> vecRoughness;  // 20261103 ZJH 纹理通道：垂直方向相邻采样点灰度差的平均（网纹等粗糙区高、光滑区低）
    int nPad = 0;                      // 20261103 ZJH 起点前多采的样本数（终点后同样多）
    double dLength = 0.0;              // 20261103 ZJH 量测长度（= 2 × len1）
    const std::vector<double>& channel(int nChannel) const { return nChannel == 1 ? vecRoughness : vecValues; }   // 20261103 ZJH 按通道取
};

// 20261103 ZJH 两端外延样本数：按最大尺度的核半径
inline int padSamples() { return static_cast<int>(std::ceil(kPadSigmas * kSigmas.back())); }

// 20261103 ZJH 尺度归一化一阶导数：r_k = σ · Σ_j h_j · p_{k−j}，h_j = −j·e^{−j²/2σ²} / Σ j²e^{−j²/2σ²}
//（归一化使线性斜坡的导数恰为 1；阶跃边峰值 ≈ 对比度 / √(2π)，与 σ 无关）。边界复制延拓
inline std::vector<double> scaleNormalizedDerivative(const std::vector<double>& vecProfile, double dSigma) {
    const int nRadius = std::max(1, static_cast<int>(std::ceil(kKernelSigmas * dSigma)));   // 20261103 ZJH 核半径
    std::vector<double> vecKernel(static_cast<size_t>(2 * nRadius + 1), 0.0);              // 20261103 ZJH 导数核（下标 j + nRadius）
    double dNorm = 0.0;                                                                     // 20261103 ZJH Σ j²·e^{…}
    for (int nJ = -nRadius; nJ <= nRadius; ++nJ) {   // 20261103 ZJH 逐个核系数
        const double dWeight = std::exp(-0.5 * nJ * nJ / (dSigma * dSigma));   // 20261103 ZJH 高斯权
        vecKernel[static_cast<size_t>(nJ + nRadius)] = -nJ * dWeight;          // 20261103 ZJH 导数核
        dNorm += nJ * nJ * dWeight;                                           // 20261103 ZJH 归一化分母
    }
    const int nSize = static_cast<int>(vecProfile.size());      // 20261103 ZJH 剖面长度
    std::vector<double> vecResponse(vecProfile.size(), 0.0);   // 20261103 ZJH 响应
    for (int nK = 0; nK < nSize; ++nK) {   // 20261103 ZJH 逐样本卷积
        double dSum = 0.0;                 // 20261103 ZJH 卷积和
        for (int nJ = -nRadius; nJ <= nRadius; ++nJ) {
            const int nIdx = std::min(nSize - 1, std::max(0, nK - nJ));   // 20261103 ZJH 复制延拓
            dSum += vecKernel[static_cast<size_t>(nJ + nRadius)] * vecProfile[static_cast<size_t>(nIdx)];   // 20261103 ZJH 累加
        }
        vecResponse[static_cast<size_t>(nK)] = dSigma * dSum / dNorm;   // 20261103 ZJH 尺度归一化
    }
    return vecResponse;   // 20261103 ZJH 交回
}

// 20261103 ZJH 局部鲁棒噪声：每个样本取前后 max(16, 8σ) 个样本内（两侧各跳过 3σ 保护带）的 1.4826 × MAD，设下限（干净图上 MAD≈0）
inline std::vector<double> localNoise(const std::vector<double>& vecResponse, double dSigma) {
    const int nSize = static_cast<int>(vecResponse.size());   // 20261103 ZJH 样本数
    const int nHalf = std::max(kNoiseWindowMin, static_cast<int>(std::ceil(kNoiseWindowSigmas * dSigma)));   // 20261103 ZJH 窗口半宽
    double dMaxAbs = 0.0;   // 20261103 ZJH 最大幅值（相对下限用）
    for (double dValue : vecResponse) dMaxAbs = std::max(dMaxAbs, std::abs(dValue));   // 20261103 ZJH 逐个比
    const double dFloor = std::max(kNoiseFloorRatio * dMaxAbs, kNoiseFloorAbs);   // 20261103 ZJH 噪声下限
    // 20261103 ZJH 保护带 3σ（同 CFAR）：边自身的响应不混进窗口，否则噪声估高、信噪比估低（弱边被迫用大尺度，定位误差 0.10 → 0.36 像素）
    const int nGuard = static_cast<int>(std::ceil(kKernelSigmas * 0.75 * dSigma));
    std::vector<double> vecNoise(vecResponse.size(), dFloor);   // 20261103 ZJH 各样本噪声
    std::vector<double> vecWindow;                              // 20261103 ZJH 窗口内的值（复用缓冲）
    for (int nK = 0; nK < nSize; ++nK) {   // 20261103 ZJH 逐样本
        vecWindow.clear();
        for (int nI = std::max(0, nK - nGuard - nHalf); nI <= std::min(nSize - 1, nK + nGuard + nHalf); ++nI) {   // 20261103 ZJH 两段训练窗口
            if (std::abs(nI - nK) > nGuard) vecWindow.push_back(vecResponse[static_cast<size_t>(nI)]);   // 20261103 ZJH 保护带外的
        }
        if (vecWindow.size() < static_cast<size_t>(kNoiseWindowMin)) {   // 20261103 ZJH 剖面太短：退回不带保护带的窗口
            const int nLo = std::max(0, nK - nHalf);           // 20261103 ZJH 窗口起点
            const int nHi = std::min(nSize - 1, nK + nHalf);   // 20261103 ZJH 窗口终点
            vecWindow.assign(vecResponse.begin() + nLo, vecResponse.begin() + nHi + 1);
        }
        if (vecWindow.empty()) continue;   // 20261103 ZJH 空剖面（不会）：留下限
        const size_t nMid = vecWindow.size() / 2;   // 20261103 ZJH 中位数下标
        std::nth_element(vecWindow.begin(), vecWindow.begin() + static_cast<std::ptrdiff_t>(nMid), vecWindow.end());
        const double dMedian = vecWindow[nMid];     // 20261103 ZJH 窗口中位数
        for (double& dValue : vecWindow) dValue = std::abs(dValue - dMedian);   // 20261103 ZJH 绝对偏差
        std::nth_element(vecWindow.begin(), vecWindow.begin() + static_cast<std::ptrdiff_t>(nMid), vecWindow.end());
        vecNoise[static_cast<size_t>(nK)] = std::max(kMadToSigma * vecWindow[nMid], dFloor);   // 20261103 ZJH MAD → σ，设下限
    }
    return vecNoise;   // 20261103 ZJH 交回
}

// 20261103 ZJH 剖面上的一个候选边
struct Candidate {
    double dPosition = 0.0;   // 20261103 ZJH 线上位置（亚像素）
    double dResponse = 0.0;   // 20261103 ZJH 带符号响应（正 = 沿量测方向由暗到亮 / 由光滑到粗糙）
    double dSnr = 0.0;        // 20261103 ZJH 信噪比
    double dScore = 0.0;      // 20261103 ZJH 打分（选边时等于 SNR）
    int polarity() const { return dResponse > 0.0 ? 1 : -1; }   // 20261103 ZJH 极性
};

// 20261103 ZJH 响应的局部极值（nPolarity 0 按幅值、±1 只找该极性），抛物线插值到亚像素。bWhole 真 = 两端外延也找（找相邻边用）
inline std::vector<Candidate> findCandidates(const std::vector<double>& vecResponse, const Profile& prof, int nPolarity,
                                             const std::vector<double>& vecNoise, bool bWhole = false) {
    std::vector<Candidate> vecOut;   // 20261103 ZJH 候选
    const int nSize = static_cast<int>(vecResponse.size());   // 20261103 ZJH 样本数
    const auto fnStrength = [&](int nK) {   // 20261103 ZJH 用于比较的强度：按极性取正向，或取绝对值
        const double dValue = vecResponse[static_cast<size_t>(nK)];
        return nPolarity == 0 ? std::abs(dValue) : nPolarity * dValue;
    };
    const int nFirst = bWhole ? 1 : std::max(1, prof.nPad);   // 20261103 ZJH 搜索起点
    const int nLast = bWhole ? nSize - 2 : std::min(nSize - 2, prof.nPad + static_cast<int>(std::ceil(prof.dLength)));   // 20261103 ZJH 搜索终点
    for (int nK = nFirst; nK <= nLast; ++nK) {   // 20261103 ZJH 逐样本
        const double dCenter = fnStrength(nK);   // 20261103 ZJH 本样本强度
        if (dCenter <= 0.0 || dCenter <= fnStrength(nK - 1) || dCenter < fnStrength(nK + 1)) continue;   // 20261103 ZJH 局部极大（左严格右不严格，平台只取一次）
        const double dSnr = dCenter / vecNoise[static_cast<size_t>(nK)];   // 20261103 ZJH 信噪比
        if (dSnr < kMinCandidateSnr) continue;   // 20261103 ZJH 太弱：噪声
        const double dA = fnStrength(nK - 1), dC = fnStrength(nK + 1);   // 20261103 ZJH 左右邻
        const double dDenom = dA - 2.0 * dCenter + dC;   // 20261103 ZJH 二阶差分（极大处为负）
        const double dOffset = dDenom < 0.0 ? std::min(0.5, std::max(-0.5, 0.5 * (dA - dC) / dDenom)) : 0.0;   // 20261103 ZJH 抛物线顶点偏移
        const double dPosition = nK - prof.nPad + dOffset;   // 20261103 ZJH 线上位置
        if (!bWhole && (dPosition < -0.5 || dPosition > prof.dLength + 0.5)) continue;   // 20261103 ZJH 插值点出了量测范围
        Candidate c;   // 20261103 ZJH 候选
        c.dPosition = dPosition;
        c.dResponse = vecResponse[static_cast<size_t>(nK)];
        c.dSnr = dSnr;
        c.dScore = dSnr;
        vecOut.push_back(c);
    }
    return vecOut;   // 20261103 ZJH 交回
}

// 20261103 ZJH 选边规则（同 DEMO nEdgeRule）
enum class EdgeRule { Center = 0, Strongest = 1, First = 2, Last = 3, Position = 4 };

// 20261103 ZJH 一个通道上的选边结果
struct Pick {
    bool bOk = false;          // 20261103 ZJH 选到没有
    int nPolarity = 0;         // 20261103 ZJH 极性
    double dPosition = 0.0;    // 20261103 ZJH 线上位置
    double dSigma = 1.0;       // 20261103 ZJH 选中的尺度
    double dContrast = 0.0;    // 20261103 ZJH 归一化响应幅值
    double dSnr = 0.0;         // 20261103 ZJH 信噪比
    double dDistToRef = 1e300; // 20261103 ZJH 目标边离参考点（中点 / 指定位置）的距离
    double dMaxSnr = 0.0;      // 20261103 ZJH 本通道全部尺度的最高信噪比（选不到时报告用）
    int nFail = 0;             // 20261103 ZJH 选不到的原因：1 没有清楚的边、2 没有跨尺度确认的、3 该极性没有边、4 离邻边太近、5 指定尺度上没有
};

// 20261103 ZJH 一个通道在四个尺度上的响应与候选（评审：列边 / 波形里每个峰都要选一次，各尺度只算一遍、共用）
struct ScaleBank {
    std::array<std::vector<double>, kSigmas.size()> arrResp;       // 20261103 ZJH 各尺度响应（判两峰之间有没有谷）
    std::array<std::vector<Candidate>, kSigmas.size()> arrCands;   // 20261103 ZJH 各尺度量测范围内的候选
    std::array<std::vector<Candidate>, kSigmas.size()> arrWhole;   // 20261103 ZJH 细尺度整条剖面（含外延）的候选（找相邻边）
    std::array<double, kSigmas.size()> arrScaleMax{};              // 20261103 ZJH 各尺度最高信噪比
    double dMaxSnr = 0.0;                                          // 20261103 ZJH 全部尺度最高信噪比
};

// 20261103 ZJH 一个通道各尺度算一遍
inline ScaleBank analyzeScales(const std::vector<double>& vecValues, const Profile& prof) {
    ScaleBank bank;   // 20261103 ZJH 结果
    for (size_t i = 0; i < kSigmas.size(); ++i) {   // 20261103 ZJH 各尺度
        bank.arrResp[i] = scaleNormalizedDerivative(vecValues, kSigmas[i]);   // 20261103 ZJH 本尺度响应
        const std::vector<double> vecNoise = localNoise(bank.arrResp[i], kSigmas[i]);   // 20261103 ZJH 本尺度局部噪声
        bank.arrCands[i] = findCandidates(bank.arrResp[i], prof, 0, vecNoise);
        if (kSigmas[i] <= kNeighborScanSigma) bank.arrWhole[i] = findCandidates(bank.arrResp[i], prof, 0, vecNoise, true);   // 20261103 ZJH 细尺度看外延里的邻边
        for (const Candidate& c : bank.arrCands[i]) bank.arrScaleMax[i] = std::max(bank.arrScaleMax[i], c.dSnr);   // 20261103 ZJH 本尺度最高
        bank.dMaxSnr = std::max(bank.dMaxSnr, bank.arrScaleMax[i]);   // 20261103 ZJH 全部尺度最高
    }
    return bank;   // 20261103 ZJH 交回
}

// 20261103 ZJH 在一个通道上选边：跨尺度确认的显著边里按规则选一条（缺省离参考点最近），再在不会把相邻边平滑到一起的尺度里选定位最准的尺度。
// nPolarityMode 0 自动 / ±1；dSigmaMode 0 自动 / 固定尺度；dRef = 参考点（离中点最近 / 指定位置时用，< 0 = 中点）。
// dLearnSnr = 选边门槛（DEMO 学习时固定 5；这里没锁时每帧都在「学」，评审：信噪比门槛调到 5 以下时跟着降，否则调了没用）
inline Pick pickEdge(const ScaleBank& bank, const Profile& prof, int nPolarityMode, double dSigmaMode, EdgeRule rule, double dRef, double dLearnSnr = kMinLearnSnr) {
    Pick pick;   // 20261103 ZJH 结果
    constexpr size_t nScales = kSigmas.size();               // 20261103 ZJH 尺度数
    const auto& arrCands = bank.arrCands;                    // 20261103 ZJH 各尺度候选
    const auto& arrResp = bank.arrResp;                      // 20261103 ZJH 各尺度响应
    const auto& arrWhole = bank.arrWhole;                    // 20261103 ZJH 细尺度整条剖面候选
    const auto& arrScaleMax = bank.arrScaleMax;              // 20261103 ZJH 各尺度最高
    pick.dMaxSnr = bank.dMaxSnr;                             // 20261103 ZJH 全部尺度最高
    const double dLinkSnr = std::min(kMinMeasureSnr, dLearnSnr);   // 20261103 ZJH 跨尺度确认的门（门槛降到 4 以下时跟着降）
    if (pick.dMaxSnr < dLearnSnr) { pick.nFail = 1; return pick; }   // 20261103 ZJH 没有足够强的边（平坦区域、框没跨过边）
    const auto fnSignificant = [&](size_t i, const Candidate& c) { return c.dSnr >= std::max(dLearnSnr, kSignificantRatio * arrScaleMax[i]); };   // 20261103 ZJH 显著
    // 20261103 ZJH 第 nScale 层与 (dPos, nPol) 同极性、相距 ≤ max(3, dTol)、SNR ≥ 4 的最近候选
    const auto fnLinked = [&](size_t nScale, double dPos, int nPol, double dTol) -> const Candidate* {
        const Candidate* pBest = nullptr;                    // 20261103 ZJH 最近的匹配
        double dBest = std::max(kSameEdgeTol, dTol);         // 20261103 ZJH 允许的最大距离
        for (const Candidate& c : arrCands[nScale]) {
            const double dDist = std::abs(c.dPosition - dPos);   // 20261103 ZJH 距离
            if (c.polarity() == nPol && c.dSnr >= dLinkSnr && dDist <= dBest) { dBest = dDist; pBest = &c; }
        }
        return pBest;
    };
    const double dMid = (rule == EdgeRule::Position || rule == EdgeRule::Center) && dRef >= 0.0 ? dRef : 0.5 * prof.dLength;   // 20261103 ZJH 参考点
    double dTarget = 0.0;      // 20261103 ZJH 目标边位置（最细一层）
    int nTargetPol = 0;        // 20261103 ZJH 目标边极性
    double dBestKey = 1e300;   // 20261103 ZJH 规则的排序键（越小越优先）
    bool bAnySignificant = false;   // 20261103 ZJH 有没有显著候选（分「没确认」与「极性不对」两种失败）
    for (size_t i = 0; i < nScales; ++i) {   // 20261103 ZJH 2. 目标边：显著 + 跨尺度确认 + 追到最细一层
        for (const Candidate& c : arrCands[i]) {
            if (!fnSignificant(i, c)) continue;   // 20261103 ZJH 不显著
            bAnySignificant = true;
            const int nPol = c.polarity();        // 20261103 ZJH 极性
            if (nPolarityMode != 0 && nPol != nPolarityMode) continue;   // 20261103 ZJH 要的不是这个极性
            const bool bConfirmed = (i > 0 && fnLinked(i - 1, c.dPosition, nPol, kSigmas[i]) != nullptr)
                                    || (i + 1 < nScales && fnLinked(i + 1, c.dPosition, nPol, kSigmas[i + 1]) != nullptr);   // 20261103 ZJH 跨尺度确认
            if (!bConfirmed) continue;   // 20261103 ZJH 孤立峰：噪声或纹理
            double dFine = c.dPosition;  // 20261103 ZJH 向细处追踪
            for (size_t f = i; f > 0; --f) {
                const Candidate* p = fnLinked(f - 1, dFine, nPol, kSigmas[f]);   // 20261103 ZJH 更细一层
                if (!p) break;
                dFine = p->dPosition;
            }
            // 20261103 ZJH 排序键：离参考点最近 / 最强 / 第一条 / 最后一条
            const double dKey = rule == EdgeRule::Strongest ? -c.dSnr : rule == EdgeRule::First ? dFine : rule == EdgeRule::Last ? -dFine : std::abs(dFine - dMid);
            if (dKey < dBestKey) { dBestKey = dKey; dTarget = dFine; nTargetPol = nPol; }
        }
    }
    if (nTargetPol == 0) { pick.nFail = (nPolarityMode != 0 && bAnySignificant) ? 3 : 2; return pick; }   // 20261103 ZJH 选不到
    // 20261103 ZJH 3. 尺度上限：细尺度上离目标最近的另一条显著边距离 / 3（同极性要有谷才算另一条：一条模糊斜坡上的两段不算）
    const auto fnValley = [&](size_t i, double dA, double dB) {
        const std::vector<double>& r = arrResp[i];   // 20261103 ZJH 本尺度响应
        const int nN = static_cast<int>(r.size());
        const int nA = std::min(nN - 1, std::max(0, static_cast<int>(std::lround(dA)) + prof.nPad));   // 20261103 ZJH 峰 A 样本
        const int nB = std::min(nN - 1, std::max(0, static_cast<int>(std::lround(dB)) + prof.nPad));   // 20261103 ZJH 峰 B 样本
        const double dPeak = std::min(std::abs(r[static_cast<size_t>(nA)]), std::abs(r[static_cast<size_t>(nB)]));   // 20261103 ZJH 较小峰
        const double dSign = r[static_cast<size_t>(nA)] >= 0.0 ? 1.0 : -1.0;   // 20261103 ZJH 极性
        for (int k = std::min(nA, nB); k <= std::max(nA, nB); ++k) {
            if (dSign * r[static_cast<size_t>(k)] < kValleyRatio * dPeak) return true;   // 20261103 ZJH 中间有谷
        }
        return false;   // 20261103 ZJH 连成一片
    };
    double dNeighbor = 1e300;   // 20261103 ZJH 最近邻边距离
    for (size_t i = 0; i < nScales && kSigmas[i] <= kNeighborScanSigma; ++i) {
        for (const Candidate& c : arrWhole[i]) {
            const double dDist = std::abs(c.dPosition - dTarget);   // 20261103 ZJH 与目标边的距离
            if (!fnSignificant(i, c) || dDist <= kSameEdgeTol) continue;
            if (c.polarity() != nTargetPol || fnValley(i, c.dPosition, dTarget)) dNeighbor = std::min(dNeighbor, dDist);   // 20261103 ZJH 反极性一定是另一条
        }
    }
    const double dMaxSigma = std::max(kSigmas.front(), dNeighbor / kNeighborSigmaRatio);   // 20261103 ZJH 允许的最大尺度
    // 20261103 ZJH 4. 各尺度上与目标同极性、相近的候选：信噪比够（≥10）的取 σ/SNR 最小，都不够取信噪比最高
    int nChosen = -1;            // 20261103 ZJH 选中的尺度下标
    Candidate chosen;            // 20261103 ZJH 选中的候选
    bool bBestComfort = false;   // 20261103 ZJH 当前最佳信噪比够不够
    double dBestCost = 1e300;    // 20261103 ZJH 当前最佳的代价
    for (size_t i = 0; i < nScales; ++i) {
        if (dSigmaMode > 0.0 ? kSigmas[i] != dSigmaMode : kSigmas[i] > dMaxSigma) continue;   // 20261103 ZJH 手动尺度只用它；自动跳过太大的
        for (const Candidate& c : arrCands[i]) {
            if (c.polarity() != nTargetPol || std::abs(c.dPosition - dTarget) > std::max(kSameEdgeTol, kSigmas[i])) continue;   // 20261103 ZJH 不是这条边
            // 20261103 ZJH 先比「信噪比够不够」再比代价（合成一个数在双精度下会失效：DEMO 实测选错过）
            const bool bComfort = c.dSnr >= kComfortSnr;
            const double dCost = bComfort ? kSigmas[i] / c.dSnr : -c.dSnr;
            if (nChosen < 0 || (bComfort && !bBestComfort) || (bComfort == bBestComfort && dCost < dBestCost)) {
                bBestComfort = bComfort; dBestCost = dCost; nChosen = static_cast<int>(i); chosen = c;
            }
        }
    }
    if (nChosen < 0) { pick.nFail = dSigmaMode > 0.0 ? 5 : 4; return pick; }   // 20261103 ZJH 目标只在被限制掉的大尺度上（紧挨强边的弱边）
    pick.bOk = true;
    pick.nPolarity = nTargetPol;
    pick.dPosition = chosen.dPosition;
    pick.dSigma = kSigmas[static_cast<size_t>(nChosen)];
    pick.dContrast = std::abs(chosen.dResponse);
    pick.dSnr = chosen.dSnr;
    pick.dDistToRef = std::abs(dTarget - dMid);
    return pick;   // 20261103 ZJH 交回
}

// 20261103 ZJH 同上，直接给剖面（各尺度现算）
inline Pick pickEdge(const std::vector<double>& vecValues, const Profile& prof, int nPolarityMode, double dSigmaMode, EdgeRule rule, double dRef,
                     double dLearnSnr = kMinLearnSnr) {
    return pickEdge(analyzeScales(vecValues, prof), prof, nPolarityMode, dSigmaMode, rule, dRef, dLearnSnr);
}

// 20261103 ZJH 两个通道都选一次、挑一条（同 DEMO learnCaliper）：nChannelMode −1 自动 / 0 灰度 / 1 纹理
struct ChannelPick {
    Pick pick;          // 20261103 ZJH 选中的那条
    int nChannel = 0;   // 20261103 ZJH 来自哪个通道
};
inline ChannelPick pickBothChannels(const Profile& prof, int nChannelMode, int nPolarityMode, double dSigmaMode, EdgeRule rule, double dRef,
                                     double dLearnSnr = kMinLearnSnr) {
    Pick gray, texture;   // 20261103 ZJH 两个通道
    if (nChannelMode != 1) gray = pickEdge(prof.vecValues, prof, nPolarityMode, dSigmaMode, rule, dRef, dLearnSnr);         // 20261103 ZJH 灰度
    if (nChannelMode != 0) texture = pickEdge(prof.vecRoughness, prof, nPolarityMode, dSigmaMode, rule, dRef, dLearnSnr);   // 20261103 ZJH 纹理
    bool bTexture = texture.bOk && !gray.bOk;   // 20261103 ZJH 用纹理边
    if (texture.bOk && gray.bOk) {   // 20261103 ZJH 两个都选到
        const double dSame = std::max({kSameEdgeTol, gray.dSigma, texture.dSigma});   // 20261103 ZJH 同一条边的容差
        if (std::abs(texture.dPosition - gray.dPosition) <= dSame) bTexture = texture.dSnr > gray.dSnr;   // 20261103 ZJH 同一条：信噪比高的
        else if (rule == EdgeRule::Strongest) bTexture = texture.dSnr > gray.dSnr;                          // 20261103 ZJH 最强
        else if (rule == EdgeRule::First) bTexture = texture.dPosition < gray.dPosition;                    // 20261103 ZJH 第一条
        else if (rule == EdgeRule::Last) bTexture = texture.dPosition > gray.dPosition;                     // 20261103 ZJH 最后一条
        else bTexture = texture.dDistToRef + kChannelPreferTol < gray.dDistToRef;                          // 20261103 ZJH 离参考点近（灰度边定位更准，纹理要近 3 像素以上）
    }
    ChannelPick out;   // 20261103 ZJH 结果
    if (bTexture) { out.pick = texture; out.nChannel = 1; return out; }   // 20261103 ZJH 纹理
    if (gray.bOk || nChannelMode == 0) { out.pick = gray; out.nChannel = 0; return out; }   // 20261103 ZJH 灰度（或只许灰度）
    if (nChannelMode == 1) { out.pick = texture; out.nChannel = 1; return out; }   // 20261103 ZJH 只许纹理（失败原因按它）
    out.pick = gray.dMaxSnr >= texture.dMaxSnr ? gray : texture;   // 20261103 ZJH 都没有：报信噪比更高那个通道的原因
    out.nChannel = gray.dMaxSnr >= texture.dMaxSnr ? 0 : 1;
    out.pick.dMaxSnr = std::max(gray.dMaxSnr, texture.dMaxSnr);
    return out;
}

// 20261103 ZJH 锁定的边（波形上单击一个峰得来；同 DEMO lockCaliperToEdge 锁成手动的那几项）
struct Lock {
    int nChannel = 0;              // 20261103 ZJH 通道
    int nPolarity = 0;             // 20261103 ZJH 极性
    double dSigma = 1.0;           // 20261103 ZJH 尺度
    double dPosition = 0.0;        // 20261103 ZJH 位置
    double dContrast = 0.0;        // 20261103 ZJH 对比度（0 = 不比对比度）
    double dPosTol = 0.0;          // 20261103 ZJH 位置容差（≤ 0 = 自动 max(5, 0.15 × 长度)）
    double dMinContrastRatio = 0.0;   // 20261103 ZJH 最小对比度比（0 = 不查）
};

// 20261103 ZJH 一次测量的结果
struct Measured {
    bool bFound = false;      // 20261103 ZJH 找到候选边
    bool bReliable = false;   // 20261103 ZJH 可靠
    double dPosition = 0.0;   // 20261103 ZJH 位置
    double dSnr = 0.0;        // 20261103 ZJH 信噪比
    double dContrast = 0.0;   // 20261103 ZJH 对比度（归一化响应幅值）
    int nFail = 0;            // 20261103 ZJH 不可靠的原因：1 该极性没有边、2 信噪比不够、3 对比度太低、4 有歧义
    double dOther = 0.0;      // 20261103 ZJH 歧义时另一条的位置
};

// 20261103 ZJH 锁定后测量：锁定的通道与尺度上找同极性候选，按「信噪比 × 位置先验 × 对比度相似」打分（同 DEMO measureCaliper）
inline Measured measureLocked(const Profile& prof, const Lock& lock, double dMinSnr, double dAmbiguity = kAmbiguityRatio) {
    Measured m;   // 20261103 ZJH 结果
    const std::vector<double> vecResp = scaleNormalizedDerivative(prof.channel(lock.nChannel), lock.dSigma);   // 20261103 ZJH 锁定尺度上的响应
    std::vector<Candidate> vecCands = findCandidates(vecResp, prof, lock.nPolarity, localNoise(vecResp, lock.dSigma));   // 20261103 ZJH 只要同极性
    if (vecCands.empty()) { m.nFail = 1; return m; }   // 20261103 ZJH 边消失（缺料、遮挡）或极性反了
    const double dPosSd = lock.dPosTol > 0.0 ? lock.dPosTol : std::max(kPosPriorMin, kPosPriorRatio * prof.dLength);   // 20261103 ZJH 位置先验标准差
    // 20261103 ZJH 位置门（DEMO 没有，这里加的）：离锁定位置超过 1.5 个标准差的候选不要——锁定的边没了、旁边又有一条一样强的同极性边时，
    // DEMO 的打分只剩一个候选、照样判可靠，量的是旁边那条；加了门就是「锁定的那条边不见了」
    vecCands.erase(std::remove_if(vecCands.begin(), vecCands.end(), [&](const Candidate& c) { return std::abs(c.dPosition - lock.dPosition) > kPosGateSd * dPosSd; }),
                   vecCands.end());
    if (vecCands.empty()) { m.nFail = 1; return m; }   // 20261103 ZJH 锁定位置附近没有同极性的边
    for (Candidate& c : vecCands) {   // 20261103 ZJH 打分
        const double dZ = (c.dPosition - lock.dPosition) / dPosSd;   // 20261103 ZJH 偏离锁定位置的标准分
        double dScore = c.dSnr * std::exp(-0.5 * dZ * dZ);          // 20261103 ZJH 信噪比 × 位置先验
        if (lock.dContrast > 0.0) {   // 20261103 ZJH 有锁定对比度：再乘对比度相似度
            const double dLogZ = std::log(std::max(std::abs(c.dResponse) / lock.dContrast, 1e-6)) / kContrastLogSd;
            dScore *= std::exp(-0.5 * dLogZ * dLogZ);
        }
        c.dScore = dScore;
    }
    std::sort(vecCands.begin(), vecCands.end(), [](const Candidate& a, const Candidate& b) { return a.dScore > b.dScore; });   // 20261103 ZJH 按得分
    const Candidate& best = vecCands.front();   // 20261103 ZJH 最佳
    m.bFound = true;
    m.dPosition = best.dPosition;
    m.dSnr = best.dSnr;
    m.dContrast = std::abs(best.dResponse);
    if (best.dSnr < dMinSnr) { m.nFail = 2; return m; }   // 20261103 ZJH 太弱
    if (lock.dMinContrastRatio > 0.0 && lock.dContrast > 0.0 && m.dContrast < lock.dMinContrastRatio * lock.dContrast) { m.nFail = 3; return m; }   // 20261103 ZJH 比锁定时弱太多
    for (size_t i = 1; i < vecCands.size(); ++i) {   // 20261103 ZJH 歧义：几乎一样好的第二候选（相距不到 σ 的算同一条的旁瓣）
        if (std::abs(vecCands[i].dPosition - best.dPosition) <= lock.dSigma) continue;
        if (vecCands[i].dScore >= dAmbiguity * best.dScore) { m.nFail = 4; m.dOther = vecCands[i].dPosition; return m; }
        break;   // 20261103 ZJH 已按得分排序
    }
    m.bReliable = true;
    return m;   // 20261103 ZJH 交回
}

// 20261103 ZJH 一条边（自动档边对 / 列边用）：跨尺度确认、按 pickEdge 选好尺度后的位置
struct Edge {
    double dPosition = 0.0;   // 20261103 ZJH 位置
    int nPolarity = 0;        // 20261103 ZJH 极性
    double dSnr = 0.0;        // 20261103 ZJH 信噪比
    double dSigma = 1.0;      // 20261103 ZJH 尺度
    int nChannel = 0;         // 20261103 ZJH 通道
    double dContrast = 0.0;   // 20261103 ZJH 对比度（归一化响应幅值）
};

// 20261103 ZJH 量测范围内全部跨尺度确认的显著边（灰度通道；按位置排序，同一条边只留一次）：每条按「指定位置」规则再选一次尺度与精确位置。
// 评审（性能）：各尺度只算一遍，同极性、相距 ≤ 3 px 的种子只选一次（一条真边在四个尺度上各有一个种子）
inline std::vector<Edge> listEdges(const Profile& prof, int nPolarityMode, double dLearnSnr = kMinLearnSnr) {
    std::vector<Edge> vecOut;   // 20261103 ZJH 结果
    const ScaleBank bank = analyzeScales(prof.vecValues, prof);   // 20261103 ZJH 各尺度一遍
    std::vector<Candidate> vecSeeds;   // 20261103 ZJH 各尺度够强的候选（种子）
    for (const auto& vecCands : bank.arrCands) {
        for (const Candidate& c : vecCands) {
            if (c.dSnr < dLearnSnr || (nPolarityMode != 0 && c.polarity() != nPolarityMode)) continue;   // 20261103 ZJH 不够强 / 极性不对
            bool bNear = false;   // 20261103 ZJH 已有同极性的种子在它附近
            for (const Candidate& o : vecSeeds) bNear = bNear || (o.polarity() == c.polarity() && std::abs(o.dPosition - c.dPosition) <= kSameEdgeTol);
            if (!bNear) vecSeeds.push_back(c);
        }
    }
    for (const Candidate& seed : vecSeeds) {   // 20261103 ZJH 每个种子按「指定位置 + 该极性」选一次
        const Pick p = pickEdge(bank, prof, seed.polarity(), 0.0, EdgeRule::Position, seed.dPosition, dLearnSnr);
        if (!p.bOk || std::abs(p.dPosition - seed.dPosition) > std::max(kSameEdgeTol, p.dSigma)) continue;   // 20261103 ZJH 选到别的边了
        bool bDup = false;   // 20261103 ZJH 已经收过
        for (const Edge& e : vecOut) bDup = bDup || (e.nPolarity == p.nPolarity && std::abs(e.dPosition - p.dPosition) <= kSameEdgeTol);
        if (bDup) continue;
        vecOut.push_back(Edge{p.dPosition, p.nPolarity, p.dSnr, p.dSigma, 0, p.dContrast});
    }
    std::sort(vecOut.begin(), vecOut.end(), [](const Edge& a, const Edge& b) { return a.dPosition < b.dPosition; });   // 20261103 ZJH 沿量测方向
    return vecOut;   // 20261103 ZJH 交回
}

// 20261103 ZJH 一对边（自动档边对）：nFirstPol 第一条边的极性（0 = 两种都行），相邻的反极性边配成一对（同 measure_pairs：一串同极性只取第一条）
struct EdgePair {
    Edge first;    // 20261103 ZJH 第一条
    Edge second;   // 20261103 ZJH 第二条
    double width() const { return second.dPosition - first.dPosition; }   // 20261103 ZJH 宽度
};
inline std::vector<EdgePair> pairEdges(const std::vector<Edge>& vecEdges, int nFirstPol) {
    std::vector<EdgePair> vecOut;   // 20261103 ZJH 结果
    size_t i = 0;                   // 20261103 ZJH 游标
    while (i < vecEdges.size()) {
        if (nFirstPol != 0 && vecEdges[i].nPolarity != nFirstPol) { ++i; continue; }   // 20261103 ZJH 不是要的起始极性
        size_t j = i + 1;   // 20261103 ZJH 找下一条反极性的
        while (j < vecEdges.size() && vecEdges[j].nPolarity == vecEdges[i].nPolarity) ++j;
        if (j >= vecEdges.size()) break;   // 20261103 ZJH 后面没有反极性的了
        vecOut.push_back(EdgePair{vecEdges[i], vecEdges[j]});
        i = j + 1;   // 20261103 ZJH 从这一对之后接着找
    }
    return vecOut;   // 20261103 ZJH 交回
}

// 20261103 ZJH 锁边：波形上点了 dClick（这一轮的峰列表里离它最近、8 px 吸附由界面做），按 DEMO lockCaliperToEdge 定锁定参数。
// 极性 = 所点峰的方向；通道 = 这一轮的通道；在该通道、该极性上按「指定位置」选一次尺度与精确位置；位置容差 = 0.5 × 最近同极性邻峰（2 ~ 自动值）；
// 信噪比门槛 = 0.5 × 这条边的信噪比（4 ~ 20）；最小对比度比 0.5。选不到交回假
inline bool lockAt(const Profile& prof, int nChannel, int nPolarity, double dClick, Lock* pLock, double* pMinSnr, const ScaleBank* pBank = nullptr) {
    // 20261103 ZJH 按点的位置选（给了这个通道现成的各尺度结果就用它：波形里每个峰都要锁一次）
    const Pick p = pBank ? pickEdge(*pBank, prof, nPolarity, 0.0, EdgeRule::Position, dClick) : pickEdge(prof.channel(nChannel), prof, nPolarity, 0.0, EdgeRule::Position, dClick);
    if (!p.bOk) return false;   // 20261103 ZJH 选不到
    const std::vector<double> vecResp = scaleNormalizedDerivative(prof.channel(nChannel), p.dSigma);   // 20261103 ZJH 选定尺度上的响应
    double dNeighbor = -1.0;   // 20261103 ZJH 最近同极性邻峰距离
    for (const Candidate& c : findCandidates(vecResp, prof, 0, localNoise(vecResp, p.dSigma))) {
        const double dDist = std::abs(c.dPosition - p.dPosition);   // 20261103 ZJH 到选定边的距离
        if (c.polarity() == p.nPolarity && dDist > std::max(kSameEdgeTol, p.dSigma) && (dNeighbor < 0.0 || dDist < dNeighbor)) dNeighbor = dDist;
    }
    const double dAutoTol = std::max(kPosPriorMin, kPosPriorRatio * prof.dLength);   // 20261103 ZJH 自动位置容差
    pLock->nChannel = nChannel;
    pLock->nPolarity = p.nPolarity;
    pLock->dSigma = p.dSigma;
    pLock->dPosition = p.dPosition;
    pLock->dContrast = p.dContrast;
    pLock->dPosTol = dNeighbor > 0.0 ? std::min(dAutoTol, std::max(kLockMinPosTol, kLockNeighborRatio * dNeighbor)) : dAutoTol;
    pLock->dMinContrastRatio = kLockContrastRatio;
    if (pMinSnr) *pMinSnr = std::min(kLockMaxSnr, std::max(kMinMeasureSnr, kLockSnrRatio * p.dSnr));   // 20261103 ZJH 门槛
    return true;
}

}   // namespace quartz::tools::edgescan
