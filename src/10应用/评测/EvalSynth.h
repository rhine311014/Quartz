// 20260907 ZJH SM Task 10：合成样本——从 SynthSpec 采样一组变换参数并给出解析真值，供 Task 11/12 的引擎跑匹配后对比
#pragma once
#include "EvalConfig.h"
#include <QVector>
#include <HalconCpp.h>

namespace quartz::app::eval {

// 20260907 ZJH π 用双精度字面量，不用 M_PI（MSVC 非 _USE_MATH_DEFINES 下未必定义）；EvalSynth.cpp 与
// Task 11 的 EvalEngine.cpp 共用这一份角度制→弧度制换算常量
inline constexpr double kPi = 3.14159265358979323846;

// 20260907 ZJH 一个合成样本：变换参数 + 解析真值（原点在变换后的落点）+ 落地用的仿射矩阵
struct SynthSample {
    int    nIndex = 0;
    double dRotDeg = 0;      // 采样到的旋转角（度）
    double dScale = 1;       // 采样到的缩放
    double dShiftRow = 0, dShiftCol = 0;   // 采样到的平移（像素）
    double dOcclusion = 0;   // 采样到的遮挡比例 [0,1]
    double dBright = 0;      // 采样到的亮度偏移
    double dNoise = 0;       // 采样到的高斯噪声 sigma
    double dTruthRow = 0, dTruthCol = 0;   // 解析真值 = 原点 + 平移（旋转/缩放绕原点做，不改变原点位置）
    HalconCpp::HHomMat2D mat;   // 与上述参数等价的仿射矩阵：先绕原点转、再绕原点缩、最后平移
};

// 20260907 ZJH std::mt19937(spec.nSeed) 采样 spec.nCount 个样本；同参（spec 与原点）必同果，供测试验证可重复性
QVector<SynthSample> generateSamples(const SynthSpec& spec, double dOriginRow, double dOriginCol);

// 20260907 ZJH 把一个合成样本的变换/遮挡/亮度/噪声施加到参考图上，产出评测用的合成图像
// 顺序：仿射变换（常量填充、不放大画布）→ 遮挡矩形（灰度 128 覆盖零件包围盒顶部一部分）→ 整体加亮度 → 加白噪声
HalconCpp::HImage applySample(const HalconCpp::HImage& ref, const SynthSample& s, const EvalCase& c);

}   // namespace quartz::app::eval
