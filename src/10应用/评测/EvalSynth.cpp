// 20260907 ZJH EvalSynth 实现：合成样本采样是纯随机数计算（不碰图像），applySample 才落到 HALCON 图像算子
#include "EvalSynth.h"
#include <random>

namespace quartz::app::eval {

QVector<SynthSample> generateSamples(const SynthSpec& spec, double dOriginRow, double dOriginCol) {
    QVector<SynthSample> vec;
    // 20260908 ZJH SM 后续波 W1-2：轮数兜底。EvalConfig::parse 已经把 JSON 里的 seedRounds 卡在 1–20，但
    // SynthSpec 也可能被测试/调用方直接构造（默认成员初值是 1，写 0 或负数就会一个样本都不生成，看起来像是
    // 合成谱没配对）——这里按 1 兜住，行为与「只采一轮」一致，不静默返回空
    const int nRounds = spec.nSeedRounds > 0 ? spec.nSeedRounds : 1;
    vec.reserve(static_cast<qsizetype>(spec.nCount) * nRounds);
    int nGlobal = 0;   // 跨轮全局递增的样本序号：CSV/日志里指认某一个样本时用它，各轮之间不重号
    for (int r = 0; r < nRounds; ++r) {
        // 20260907 ZJH 固定种子的确定性 PRNG：同 spec 同原点必同果，供测试核对可重复性
        // 20260908 ZJH SM 后续波 W1-2：第 r 轮用 nSeed + r。r == 0 时就是 nSeed 本身，所以 nSeedRounds == 1
        // 的老配置采出来的样本与本波之前逐字节一致（这是「多轮只是加大样本量、不改变已有结论」的前提）
        std::mt19937 rng(spec.nSeed + static_cast<unsigned>(r));
        // 20260907 ZJH min==max 时不构造 uniform_real_distribution（a==b 是该分布构造函数的未定义行为），直接返回该常量
        auto uni = [&rng](double a, double b) { return a >= b ? a : std::uniform_real_distribution<double>(a, b)(rng); };
        for (int i = 0; i < spec.nCount; ++i) {
            SynthSample s;
            s.nIndex = nGlobal++;   // 全局序号；每轮内部的第几个由 nRound 配合看
            s.nRound = r;
            s.dRotDeg = uni(spec.dRotMin, spec.dRotMax);
            s.dScale = uni(spec.dScaleMin, spec.dScaleMax);
            s.dShiftRow = uni(spec.dShiftMin, spec.dShiftMax);
            s.dShiftCol = uni(spec.dShiftMin, spec.dShiftMax);   // 行列各自独立采样，不共用同一个随机数
            s.dOcclusion = uni(spec.dOcclMin, spec.dOcclMax);
            s.dBright = uni(spec.dBrightMin, spec.dBrightMax);
            s.dNoise = uni(spec.dNoiseMin, spec.dNoiseMax);
            s.mat.HomMat2dIdentity();   // 从单位矩阵开始叠加，避免遗留上一轮循环的矩阵状态
            // 20260907 ZJH 绕原点(dOriginRow, dOriginCol)转、绕原点缩：两步都以原点为不动点，原点变换前后位置不变
            s.mat = s.mat.HomMat2dRotate(s.dRotDeg * kPi / 180.0, dOriginRow, dOriginCol);
            s.mat = s.mat.HomMat2dScale(s.dScale, s.dScale, dOriginRow, dOriginCol);
            s.mat = s.mat.HomMat2dTranslate(s.dShiftRow, s.dShiftCol);   // 最后平移，把不动的原点搬到真值位置
            s.dTruthRow = dOriginRow + s.dShiftRow;   // 解析真值：直接用采样到的平移量算，不经过浮点矩阵累计误差
            s.dTruthCol = dOriginCol + s.dShiftCol;
            vec << s;
        }
    }
    return vec;
}

HalconCpp::HImage applySample(const HalconCpp::HImage& ref, const SynthSample& s, const EvalCase& c) {
    // 20260907 ZJH "constant"：变换后空出的区域用常量（黑）填充；"false"：不放大画布，尺寸与输入一致，
    // 保证合成图与参考图分辨率相同，后续匹配算子不用关心尺寸变化
    HalconCpp::HImage img = ref.AffineTransImage(s.mat, "constant", "false");
    if (s.dOcclusion > 0.0) {
        // 20260907 ZJH 遮挡：以真值为中心、按模型 ROI 尺寸 × 采样到的缩放算零件包围盒，从包围盒顶部盖住
        // occlusion 比例的高度——模拟产线常见的"来料被上道工序部分遮挡"场景
        const double dH = (c.dR2 - c.dR1) * s.dScale;
        const double dW = (c.dC2 - c.dC1) * s.dScale;
        HalconCpp::HRegion occ;
        occ.GenRectangle1(s.dTruthRow - dH / 2, s.dTruthCol - dW / 2, s.dTruthRow - dH / 2 + dH * s.dOcclusion, s.dTruthCol + dW / 2);
        img = img.PaintRegion(occ, 128.0, "fill");   // 灰度 128：中性灰，不偏亮不偏暗，不引入方向性偏置
    }
    if (s.dBright != 0.0) img = img.ScaleImage(1.0, s.dBright);   // 乘法系数 1.0 保持对比度，只做加法平移亮度
    if (s.dNoise > 0.0) img = img.AddNoiseWhite(s.dNoise);        // 高斯白噪声，sigma = s.dNoise
    return img;
}

}   // namespace quartz::app::eval
