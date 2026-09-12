#pragma once
// 20260912 ZJH A2-T1 合成图渲染器：给亚像素精度评测台提供**真值精确已知**的边与圆。
//
// 为什么必须自己渲染而不是拿 HALCON 示例图：精度判据要的是「量得值减真值」，真值必须精确到远小于
// 被测量的偏差（这里是 1/100 px 量级）。示例图的真值只能靠另一套算法反推，那等于拿被测对象给自己打分。
// 这里的图是按解析式画出来的，真值就是写在参数里的那个数，没有任何反推环节。
//
// 成像模型三段，与真实工业成像的对应关系写在各自的注释里：
//   ① 理想阶跃：物方的明暗分界线，位置是连续的实数 x0，不受像素网格约束；
//   ② 高斯点扩散（PSF）：镜头衍射 + 离焦 + 传感器串扰的合并等效，用标准差 dPsf（像素）表示。
//      真实工业镜头在合焦点上大致落在 0.5–1.0 px，本文件缺省 0.8；给 0 就是「理想无模糊」的极限情形；
//   ③ 像素面积积分：传感器像元不是采样点而是**有面积的桶**，接收的是感光面上的积分。这一段最容易被
//      漏掉——只在像素中心取一个样，算出来的亚像素误差会系统性地偏小，评测台就会高估算法精度。
//      这里对每个像素做 nSub 段等距子采样求平均，nSub=16 时残余离散化误差 < 1e-4 px，远小于要分辨的量级。
// 噪声是加性高斯（读出噪声的主要成分），用 std::mt19937 + 固定种子，**同一种子逐位可复现**——
// 精度回归用例不能引入跑间抖动，否则门槛只能放得很松、也就测不出东西了。
#include <HalconCpp.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace quartz::testing {

// 20260912 ZJH 阶跃边经高斯 PSF 卷积后的解析式就是误差函数：在位置 x 处的亮度占比 ∈ [0,1]。
// dPsf <= 0 时退化成理想阶跃（硬边），用来看「除 PSF 之外的其它误差源有多大」
inline double stepBlurAt(double dX, double dX0, double dPsf) {
    if (dPsf <= 0.0) return dX >= dX0 ? 1.0 : 0.0;
    constexpr double kSqrt2 = 1.41421356237309504880;
    return 0.5 * (1.0 + std::erf((dX - dX0) / (dPsf * kSqrt2)));
}

// 20260912 ZJH 一条直阶跃边。bVertical=true 时边垂直于**列**方向（亮侧在 col > dX0），否则垂直于行方向。
// 像素中心在整数坐标，像元覆盖 [k-0.5, k+0.5]，与 HALCON 的像素口径一致（见 abi/BaseTransform.h 的说明）。
// 一维问题按行/列只算一次查找表再铺开：400×400 图上省掉 16 万次 erf，评测台才跑得进常规用例套
inline HalconCpp::HImage renderStepEdge(int nW, int nH, double dX0, bool bVertical,
                                        double dPsf = 0.8, double dNoise = 0.0, unsigned nSeed = 1,
                                        double dLo = 40.0, double dHi = 220.0) {
    constexpr int nSub = 16;
    const int nLut = std::max(nW, nH);
    std::vector<double> vecLut(static_cast<size_t>(nLut));
    for (int k = 0; k < nLut; ++k) {
        double dSum = 0.0;
        // 20260912 ZJH 像元内 nSub 段等距子采样求平均 = 感光面上的面积积分。漏掉这一段会系统性高估精度
        for (int i = 0; i < nSub; ++i) dSum += stepBlurAt(k + (i + 0.5) / nSub - 0.5, dX0, dPsf);
        vecLut[static_cast<size_t>(k)] = dLo + (dHi - dLo) * dSum / nSub;
    }
    std::vector<unsigned char> vecBuf(static_cast<size_t>(nW) * static_cast<size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dV = vecLut[static_cast<size_t>(bVertical ? c : r)];
            if (dNoise > 0.0) dV += nd(rng);
            vecBuf[static_cast<size_t>(r) * static_cast<size_t>(nW) + static_cast<size_t>(c)] =
                static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20260912 ZJH 一个亮圆盘，圆心 (dRow0, dCol0)、半径 dRadius 都是精确已知的实数真值。
// PSF 作用在「到圆周的带符号距离」上：圆周的局部曲率半径远大于 PSF 宽度时这是准确的近似，
// 本评测台用的半径 60 px 对 PSF 0.8 px 完全满足。二维要逐像素算，子采样取 4×4（16 个样点）——
// 比一维那条省，但圆周上每个像元只被切一刀，4×4 的残余误差已在 1e-3 px 以下
inline HalconCpp::HImage renderDisc(int nW, int nH, double dRow0, double dCol0, double dRadius,
                                    double dPsf = 0.8, double dNoise = 0.0, unsigned nSeed = 1,
                                    double dLo = 40.0, double dHi = 220.0) {
    constexpr int nSub = 4;
    std::vector<unsigned char> vecBuf(static_cast<size_t>(nW) * static_cast<size_t>(nH));
    std::mt19937 rng(nSeed);
    std::normal_distribution<double> nd(0.0, dNoise > 0.0 ? dNoise : 1.0);
    for (int r = 0; r < nH; ++r) {
        for (int c = 0; c < nW; ++c) {
            double dSum = 0.0;
            for (int i = 0; i < nSub; ++i) {
                for (int j = 0; j < nSub; ++j) {
                    const double dRr = r + (i + 0.5) / nSub - 0.5;
                    const double dCc = c + (j + 0.5) / nSub - 0.5;
                    // 圆内（到圆心的距离 < 半径）为亮：把「半径 − 距离」当成到边界的带符号量喂给 PSF
                    dSum += stepBlurAt(dRadius, std::hypot(dRr - dRow0, dCc - dCol0), dPsf);
                }
            }
            double dV = dLo + (dHi - dLo) * dSum / (nSub * nSub);
            if (dNoise > 0.0) dV += nd(rng);
            vecBuf[static_cast<size_t>(r) * static_cast<size_t>(nW) + static_cast<size_t>(c)] =
                static_cast<unsigned char>(std::clamp<long>(std::lround(dV), 0L, 255L));
        }
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20260912 ZJH 一组偏差的均值与样本标准差。评测台里「偏差」恒定是「量得值 − 真值」，
// 所以均值就是**系统偏差（bias）**、标准差就是**重复性（noise-limited precision）**，两者要分开判：
// bias 可以靠标定或补偿消掉，std 消不掉，是这套量测链的物理下限
struct BiasStd {
    double dBias = 0.0;
    double dStd = 0.0;
    int    nCount = 0;
};
inline BiasStd biasStdOf(const std::vector<double>& vecErr) {
    BiasStd out;
    out.nCount = static_cast<int>(vecErr.size());
    if (vecErr.empty()) return out;
    double dSum = 0.0;
    for (double dE : vecErr) dSum += dE;
    out.dBias = dSum / vecErr.size();
    if (vecErr.size() < 2) return out;
    double dVar = 0.0;
    for (double dE : vecErr) dVar += (dE - out.dBias) * (dE - out.dBias);
    out.dStd = std::sqrt(dVar / (vecErr.size() - 1));   // 样本标准差（n−1），不是总体
    return out;
}

}   // namespace quartz::testing
