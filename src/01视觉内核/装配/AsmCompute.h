#pragma once
// 20261010 ZJH Q1-8 装配计算核心（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.2、裁定 Q1-e）。
// 纯函数（不碰 Qt 对象以外的状态）：给定每个点的目标 / 对象像点、拍照轴位与标定，算产品偏差 P、平台偏差、运动版 O、绝对目标轴位 A 与超限。
// 逻辑平台只支持 XYD（物理平台 Q4 在运动输出层换算）；相机安装按每个点的 eCam（20261014 ZJH Q10b-T3 固定 / 随动 / 眼在手上）。顺序照 AlignEngine FACO 的 ③⑤⑥⑪⑫：
//   对象像素 → 平台（各自标定、对象拍照轴位）→ 补偿（Mark 坐标系，N = 2…5）→ 目标像素 → 平台 + 目标轴修正（目标不随平台、A_obj = 对象拍照轴位）
//   → 求解（N = 1 单点 + 角度；2…5 solveAlign 缺省方式；6…8 刚体最小二乘）→ 输出（a0 = 对象拍照轴位）→ 超限（判 C）
#include "AsmTypes.h"
#include "AlignOutput.h"   // align::AlignOutputs、AxisMoveLimit
#include "AlignTypes.h"    // align::CoordPos、Axis3、CalibInfo、PlatformParam、OffsetEntry
#include <QString>
#include <QVector>

namespace quartz::assembly {

// 20261010 ZJH 一个点的一侧（目标或对象）
struct AsmPointIn {
    int              nPoint = 0;       // 点号
    bool             bValid = false;   // 这一次定位成功
    align::CoordPos  img;              // 像点（vPos = 像素 x / y，dAngle = 图里的角度）
    align::Axis3     axis;             // 拍照时的轴位
    align::CalibInfo calib;            // 这个拍照位置的标定
    QString          strPosition;      // 拍照位置名（报错点名用）
    // 20261014 ZJH Q10b-T3 这个位置相机的安装（换算按它：固定 SepFix / 随动 ShareXY / 眼在手上 ShareXYD；缺省固定）
    align::CamPlatformType eCam = align::CamPlatformType::SepFix;
};

// 20261010 ZJH 计算输入
struct AsmComputeIn {
    QVector<AsmPointIn>   vecTargets;   // 按点号升序
    QVector<AsmPointIn>   vecObjects;   // 按点号升序，与 vecTargets 等长、同点号
    align::PlatformParam  plat;         // 平台
    align::OffsetEntry    offset;       // 补偿偏置（Mark 坐标系）
    align::AxisMoveLimit  limit;        // 超限
};

// 20261010 ZJH 计算输出
struct AsmComputeOut {
    align::AlignOutputs out;            // P / C / O / A
    bool                bOverrun = false;   // 超限
    int                 nBranch = -1;   // 求解分支（solveAlign 的 SolveBranch 整数值；N = 1 为 4 几何、N ≥ 6 为 0 最优化）
    int                 nPoints = 0;    // 点数 N
    align::Pose         poseProductRaw;  // 20261012 ZJH Q7：求解的原始产品偏差（目标 − 对象，未乘轴向）；复检的 E = −它（实际 − 理想）
    align::Pose         poseBiasUsed;   // 20261012 ZJH Q7 评审 A-I1：这一次补偿扣掉的 EWMA 偏置（没扣 = 零；瞄准令牌记它）
};

// 20261010 ZJH 算：成功返回 AsmErr::None；失败返回错误码并在 pDetail 写原因（点名点号 / 位置）
AsmErr computeAssembly(const AsmComputeIn& in, AsmComputeOut* pOut, QString* pDetail);

}   // namespace quartz::assembly
