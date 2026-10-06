#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-2b：尺寸复核（CheckMode）的纯数学——由一侧参与检查的 Mark 平台坐标算边长 / 夹角并判超差。
//
// 规格：10 章 S-IN-04（边编号、判据、点未齐或位置数不支持视为通过、角度检查缺省禁用）、04 §8.3、04-F4、07 §6「C 检查模式」、
//       K-24（点未到齐或位置数不在支持表里视为通过）、X-47（角度检查函数首行 return TRUE：缺省禁用）。
// 源：vsXYDVisionAlignCheck.cpp（下称 C）14-2337 CheckTargetDistance、2338-4630 CheckObjectDistance、4631-6312 两个角度检查、
//     6313-6701 两位置角度检查。
// 要点：
//   · 边编号（平台坐标、mm）：2 点 [|01|]；3 点 [|01|,|02|,|12|]；4 点 [a,b,c,d]（左上、右上、左下、右下）[|ab|,|cd|,|ac|,|bd|]；
//     不分离 5 位置只用前 4 点；分离 10 位置（每侧 5 点）去掉「圆位置」后按原序排成矩形（C:2012-2324）；
//   · 支持表：不分离 N ∈ {2,3,4,5}，分离 N ∈ {4,6,8,10}（每侧 2..5 点）；其余点数一律视为通过（K-24，调用方处理）；
//   · 判定 |d_i − Std_i| ≤ Thr，含等号，所有边共用一个阈值（C:222）；位置码 19 / 20 的局部检查在 4 边的矩形类只判 d0 / d1（C:559-645）；
//   · 角度（只在 X-47 的修正开关打开时用）：4 点取四条边的方向角 ∠(P1−P0)、∠(P3−P1)、∠(P3−P2)、∠(P2−P0)，相邻差规范到 [−180°,180°)
//    （C:4769-4777 的 SignedNorm）；两位置角度取 ∠(P1−P0)（C:6382-6383）。5 点角度的各圆位置分支只在 BV 死代码里，不实现（按不支持返回）。
// 只用标准库，不链 Qt；失败返回假、不抛异常。
// ============================================================================
#include "AlignTypes.h"   // Vec2
#include <array>          // std::array：定长的边表
#include <vector>         // std::vector：一侧的点

namespace quartz::align {

inline constexpr int kSizeCheckMaxEdges = 6;   // 20261006 ZJH 标准 / 实测尺寸最多 6 个（Job.xml TargetDis0..5、NewTargetDis0..5）

// 20261006 ZJH 一侧的边（或夹角）测量结果
struct SizeCheckEdges {
    int nCount = 0;                                    // 20261006 ZJH 有效项数（2 点 1 条边、3 点 3 条、4 / 5 点 4 条）
    std::array<double, kSizeCheckMaxEdges> arrValue{};   // 20261006 ZJH 各项的值（边长 mm 或夹角度），多余项为 0
};

// 20261006 ZJH 由一侧参与检查的点（按位置序，已换算成平台坐标）算边长。
// 参数: vecPts - 这一侧的点（不分离为全部 N 个，分离为本侧 N/2 个）；bSeparate - 工位目标对象分离；
//       nCirclePos - 分离 5 点时要去掉的圆位置（品种 AlignerCirclePos，0..4）；pOut - 输出
// 返回: 真 = 算出了；假 = 点数 / 圆位置不在支持表（调用方按通过处理，K-24）或输出为空
bool sizeCheckEdges(const std::vector<Vec2>& vecPts, bool bSeparate, int nCirclePos, SizeCheckEdges* pOut);

// 20261006 ZJH 超差判定：|实测_i − 标准_i| ≤ 阈值（含等号，共用一个阈值）。
// 参数: meas - 实测；arrStd - 标准；dThr - 阈值；nOnlyEdge - −1 判全部有效项，0..5 只判这一项（位置码 19 → 0、20 → 1）；
//       pEach - 可空，逐项结果（没判的项为真）
// 返回: 真 = 全部（或指定的那一项）在阈值内
bool sizeCheckPass(const SizeCheckEdges& meas, const std::array<double, kSizeCheckMaxEdges>& arrStd, double dThr, int nOnlyEdge,
                   std::array<bool, kSizeCheckMaxEdges>* pEach = nullptr);

// 20261006 ZJH 4 点的相邻边夹角差（度）：[∠01 − ∠13, ∠13 − ∠23, ∠23 − ∠02, ∠02 − ∠01]，各差规范到 [−180,180)。
// 只支持 4 点（不分离 N=4、分离 N=8）；其余返回假（调用方按通过处理）
bool sizeCheckAngles(const std::vector<Vec2>& vecPts, SizeCheckEdges* pOut);

// 20261006 ZJH 两位置角度（度）：∠(P1 − P0) 规范到 [−180,180)
double sizeCheckTwoPosAngle(const Vec2& p0, const Vec2& p1);

}  // namespace quartz::align
