#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-1：自选点对位（S-SOL-06；4v4 方式 12、5v5 方式 5）。
//
// 规格：02 §2.7.6、07 §8.6（组合框编码）与 07-R-29、10 §3.5 S-SOL-06、10 §4.8 K-14。
// BV 对应：GetCenterPointAndAngle（BAT:42043-42260）、ExecutePlatformPosRestruct_CalculatePosAngle（BAT:42262-42412）、
//          界面 CDlgAlignCenterSet::UpdateCombox（DlgAlignCenterSet.cpp:310-494）。
// 编码（存的是组合框下标，界面与运行时按同一规则生成 / 解码）：设启用位置升序为 P0<…<P(n−1)，
//   · 位置表：第 k−1 项（k = 1..2^n−1）= {Pi | k 的第 i 位为 1} 的算术平均；
//   · 线段表：按 k 递增取恰有两位为 1 的 k，得 L0=(0,1)、L1=(0,2)、L2=(1,2)、L3=(0,3)…（m = n(n−1)/2 条）；
//   · 角度表：第 j−1 项（j = 1..2^m−1）= {Lt | j 的第 t 位为 1} 各线 SN(∠) 的算术平均（度，不做周期处理）；
//   · n = 2 时：运行时在两表末尾各追加「两点重构」结果（中点与连线角）——但位置下标的检查在追加**之前**（K-14），
//     重构中心永远选不到，只有重构角可选；界面另有排除对 {0,3}、{0,4}、{1,2}、{1,4}（对 nCalPos 取模）不追加。
// 规格勘误（报告里点名）：10 §3.5 S-SOL-06 括注写 K-16，按 10 §4.8 应为 K-14（K-16 是 FVAL 反补偿）。
// ============================================================================
#include "AlignTypes.h"  // CoordPos、AlignPosSet、Pose、AlignStatus
#include <array>         // std::array：线段两端
#include <vector>        // std::vector：点列与组合框表

namespace quartz::align {

// 20261006 ZJH 界面组合框的编码表（07 §8.6；DlgAlignCenterSet.cpp:310-494 的 UpdateCombox）
struct CustomAlignCombo {
    std::vector<std::vector<int>> vecCenterMembers;  // 20261006 ZJH 位置表（不含追加项）：每项参与求中点的位置下标（启用表原下标，升序）
    std::vector<std::array<int, 2>> vecLines;        // 20261006 ZJH 线段表 L0..L(m−1)：两端的位置下标
    std::vector<std::vector<int>> vecAngleMembers;   // 20261006 ZJH 角度表（不含追加项）：每项参与平均的线段序号
    bool bVerticalAppended = false;                  // 20261006 ZJH 两表末尾各追加了「位置ab垂直中心对位 / 角度」
    // 20261006 ZJH 位置组合框的项数（含追加项）
    int centerCount() const { return static_cast<int>(vecCenterMembers.size()) + (bVerticalAppended ? 1 : 0); }
    // 20261006 ZJH 角度组合框的项数（含追加项）
    int angleCount() const { return static_cast<int>(vecAngleMembers.size()) + (bVerticalAppended ? 1 : 0); }
};

// 20261006 ZJH 生成界面组合框编码表（07-R-29）。勾选框数 = 分离 ? N/2 : N，所以 n ≤ 5（4v4 / 5v5 才有自选点）。
// 参数: vecPosIndex - 勾选的位置下标（升序、不重复、0..kMaxPosNum−1）；nMarkNum / bSeparate - 工位形态（定 nCalPos）；pOut - 输出
// 返回: Ok；InvalidArgument（输出空、n<2（BV 两框为空、存 −1）、n>5、下标越界或非升序、nCalPos<1）
AlignStatus customAlignCombo(const std::vector<int>& vecPosIndex, int nMarkNum, bool bSeparate, CustomAlignCombo* pOut);

// 20261006 ZJH 一侧启用的位置下标（升序；BV 遍历 0..MAXPOSNUM−1 收集启用项）
std::vector<int> customEnabledIndices(const AlignPosSet& set, bool bTargetSide);

// 20261006 ZJH 两点重构（ExecutePlatformPosRestruct_CalculatePosAngle）：与 2v2 方式 8 同一套几何
// （公共边水平 / 竖直按 45° 判，侧边点向公共边作垂线），P0' = L0 ∩ L1、P1' = L0 ∩ L2，交点求不出保持原值；
// 输出 (P0'+P1')/2 与 ∠(P0'→P1')（值域 (−180°,180°]，不规范化）。BV 恒返回 TRUE。
// 返回: Ok；InvalidArgument（输出空）
AlignStatus customPairRestruct(const CoordPos& pos0, const CoordPos& pos1, Pose* pPose);

// 20261006 ZJH 自选点求产品位姿（GetCenterPointAndAngle）：按 AlignPosSet 的组合框下标解码。
//   bTargetSide=false 用对象启用表与 nObjectPos / nObjectAngle，true 用目标的（求解用位姿传 !bCurObject，补偿用位姿恒对象）。
//   K-14：位置下标在追加重构点之前检查（越界即失败），所以 n=2 时重构中心选不到；角度下标在追加之后检查，重构角可选。
//   最终角 = SN(所选角)。
// 参数: vecPoints - 一侧的点（下标 0 起）；set - 自选点设置；bTargetSide - 目标侧；pPose - 输出
// 返回: Ok；InvalidArgument（输出空、启用数 <2 或 > 点数、启用下标 ≥ 点数、位置 / 角度下标越界——BV 均返回 FALSE）
AlignStatus customCenterAndAngle(const std::vector<CoordPos>& vecPoints, const AlignPosSet& set, bool bTargetSide, Pose* pPose);

}  // namespace quartz::align
