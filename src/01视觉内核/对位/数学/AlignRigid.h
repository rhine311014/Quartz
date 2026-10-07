#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-1：刚体最小二乘（S-SOL-04 的数学内核）。
//
// 规格：02 §2.7.4（最优化法）、09 §9.5.1「刚体模型」、10 §3.5 S-SOL-04。
// BV 对应：svHomography.h 的 sfGetRigidTransformation / sfGetRigidTransformationProduct（实现在二进制库里，闭源）。
// 模型（09 §9.5.1，与 AB:109-121 的运动模型同式）：dst ≈ R(θ)(src − O) + O + T，θ 为度，平台 Y 向下所以 θ>0 是顺时针。
//   · 平台偏差：O = 平台原点 (0,0)（BV 一律传 PtOrigin(0,0)）；
//   · 产品偏差：O = src 的质心（sfGetRigidTransformationProduct）。
// 【推断】（02 Q2 / 09 §9.16，登记 R-039）：按二维 Procrustes 闭式解实现——先各自去质心，
//   θ = atan2(Σ(x̃·ỹ' − ỹ·x̃'), Σ(x̃·x̃' + ỹ·ỹ'))，再由 θ 反求 T = d̄ − R(θ)(s̄ − O) − O。
//   旋转只由去质心后的点决定，与 O 无关；O 只影响 T。
// AlignMethod（eMinDistance / eAverageDistance）：BV 全工程 6 处调用都不传、一律取缺省 eAverageDistance；
//   两者区别在二进制里不可见（02 §2.7.4），本库两个值同式（推断，R-039），只校验取值合法。
// 退化输入（BV 行为未知）：点数 < 2、两组点数不等、src 或 dst 全部重合（去质心后全 0，旋转无定义）→ 拒绝。
// 20261006 ZJH P2-1 评审 6（D-121）：Σ点积与Σ叉积同时（相对 √(Σ|s̃|²·Σ|d̃|²) 不超过 1e-12）为 0——如 dst 是 src 的镜像且
//   src 关于质心「复平方和」为 0——任何转角残差都一样，旋转无定义 → Singular（atan2(0,0) 不再静默给 0°）。
// ============================================================================
#include "AlignTypes.h"  // Vec2、Pose、RigidMethod、AlignStatus
#include <vector>        // std::vector：点列

namespace quartz::align {

// 20261006 ZJH 以给定旋转中心 O 求刚体变换（sfGetRigidTransformation，HOM.h:49）：
//   输出 Pose{Tx, Ty, θ}，满足 dst ≈ R(θ)(src − O) + O + T。θ ∈ (−180°, 180°]（atan2 口径，调用方需要时再 SN）。
// 参数: vecSrc / vecDst - 一一对应的点（个数相同且 ≥ 2）；vOrigin - 旋转中心 O；eMethod - 方法（两值同式）；pOut - 输出
// 返回: Ok；InvalidArgument（输出空、个数不等或 < 2、方法值非法）；Singular（src 或 dst 全部重合、Σ点积与Σ叉积同时为 0）；
//       NonFinite（出现 NaN / Inf）
AlignStatus rigidTransform(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, const Vec2& vOrigin, RigidMethod eMethod,
                           Pose* pOut);

// 20261006 ZJH 以 src 质心为旋转中心求刚体变换（sfGetRigidTransformationProduct，HOM.h:50）：
//   O = mean(src)，于是 T = mean(dst) − mean(src)；θ 同 rigidTransform。
// 返回: 同 rigidTransform
AlignStatus rigidTransformProduct(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, RigidMethod eMethod, Pose* pOut);

}  // namespace quartz::align
