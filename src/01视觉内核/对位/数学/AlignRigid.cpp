// 20261006 ZJH BetterVision 对位复刻 P2-1：刚体最小二乘的实现（接口说明见 AlignRigid.h）
#include "AlignRigid.h"
#include "AlignAngle.h"  // radToDeg、rotateDeg
#include <cmath>         // std::atan2、std::isfinite、std::hypot、std::sqrt
#include <cstddef>       // std::size_t

namespace quartz::align {

namespace {

inline constexpr double kRigidDegenerateRel = 1e-12;  // 20261006 ZJH 旋转无定义判据：|Σ点积 + iΣ叉积| ≤ 此值 × √(Σ|s̃|²·Σ|d̃|²)（推断值）

// 20261006 ZJH 点列质心（调用方已保证非空）
Vec2 centroidOf(const std::vector<Vec2>& vecPts) {
    double dSumX = 0.0;  // 20261006 ZJH X 累加
    double dSumY = 0.0;  // 20261006 ZJH Y 累加
    // 20261006 ZJH 逐点累加
    for (const Vec2& v : vecPts) {
        dSumX += v.dX;  // 20261006 ZJH 累加 X
        dSumY += v.dY;  // 20261006 ZJH 累加 Y
    }
    const double dN = static_cast<double>(vecPts.size());  // 20261006 ZJH 点数（非 0）
    return Vec2{dSumX / dN, dSumY / dN};                    // 20261006 ZJH 返回质心
}

// 20261006 ZJH 只求旋转角（度）：去质心后 θ = atan2(Σ s̃×d̃, Σ s̃·d̃)。旋转与旋转中心 O 无关（09 §9.5.1 推导）。
// 返回 Ok 时写 *pdDeg；src 或 dst 全部重合（平方和为 0）→ Singular；非有限 → NonFinite
AlignStatus rigidRotationDeg(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, const Vec2& vSrcMean, const Vec2& vDstMean,
                             double* pdDeg) {
    double dDot = 0.0;    // 20261006 ZJH Σ(x̃·x̃' + ỹ·ỹ')：cosθ 方向分量
    double dCross = 0.0;  // 20261006 ZJH Σ(x̃·ỹ' − ỹ·x̃')：sinθ 方向分量
    double dSrcSq = 0.0;  // 20261006 ZJH Σ|s̃|²：src 是否全部重合
    double dDstSq = 0.0;  // 20261006 ZJH Σ|d̃|²：dst 是否全部重合
    // 20261006 ZJH 逐对累加去质心后的点积与叉积
    for (std::size_t i = 0; i < vecSrc.size(); ++i) {
        const Vec2 vS = vecSrc[i] - vSrcMean;  // 20261006 ZJH 去质心的 src
        const Vec2 vD = vecDst[i] - vDstMean;  // 20261006 ZJH 去质心的 dst
        dDot += dot(vS, vD);                    // 20261006 ZJH 点积
        dCross += cross(vS, vD);                // 20261006 ZJH 叉积
        dSrcSq += dot(vS, vS);                  // 20261006 ZJH src 平方和
        dDstSq += dot(vD, vD);                  // 20261006 ZJH dst 平方和
    }
    // 20261006 ZJH 出现 NaN / Inf：输入里有非有限数
    if (!std::isfinite(dDot) || !std::isfinite(dCross) || !std::isfinite(dSrcSq) || !std::isfinite(dDstSq)) {
        return AlignStatus::NonFinite;  // 20261006 ZJH 拒绝
    }
    // 20261006 ZJH 任一组点全部重合：没有方向信息，旋转无定义（BV 二进制行为未知，本库拒绝）
    if (!(dSrcSq > 0.0) || !(dDstSq > 0.0)) {
        return AlignStatus::Singular;  // 20261006 ZJH 退化
    }
    // 20261006 ZJH P2-1 评审 6：Σ点积与Σ叉积同时（相对）为 0——典型是 dst 为 src 的镜像且 Σs̃² = 0（复数意义），
    // 任何转角的残差平方和都相同，旋转无定义；atan2(0,0) 会静默给 0°，本库判退化。阈值相对于 √(Σ|s̃|²·Σ|d̃|²)
    // （Cauchy–Schwarz 上界）取 1e-12，与求交的平行判据同量级（D-121）
    if (std::hypot(dDot, dCross) <= kRigidDegenerateRel * std::sqrt(dSrcSq * dDstSq)) {
        return AlignStatus::Singular;  // 20261006 ZJH 镜像对称等退化
    }
    *pdDeg = radToDeg(std::atan2(dCross, dDot));  // 20261006 ZJH θ ∈ (−180°, 180°]
    return AlignStatus::Ok;                        // 20261006 ZJH 成功
}

// 20261006 ZJH 公共入口校验：输出非空、个数相同且 ≥ 2、方法值合法
AlignStatus checkRigidInput(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, RigidMethod eMethod, const Pose* pOut) {
    // 20261006 ZJH 输出指针
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    // 20261006 ZJH 两组点必须一一对应，且至少 2 对（1 对没有方向）
    if (vecSrc.size() != vecDst.size() || vecSrc.size() < 2u) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 点数非法
    }
    const int nMethod = static_cast<int>(eMethod);  // 20261006 ZJH 方法整数值
    // 20261006 ZJH 只认 BV 枚举的 0 / 1
    if (nMethod != 0 && nMethod != 1) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 方法非法
    }
    return AlignStatus::Ok;  // 20261006 ZJH 校验通过
}

}  // namespace

AlignStatus rigidTransform(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, const Vec2& vOrigin, RigidMethod eMethod,
                           Pose* pOut) {
    const AlignStatus eCheck = checkRigidInput(vecSrc, vecDst, eMethod, pOut);  // 20261006 ZJH 入口校验
    // 20261006 ZJH 校验失败直接返回
    if (eCheck != AlignStatus::Ok) {
        return eCheck;  // 20261006 ZJH 透传
    }
    const Vec2 vSrcMean = centroidOf(vecSrc);  // 20261006 ZJH s̄
    const Vec2 vDstMean = centroidOf(vecDst);  // 20261006 ZJH d̄
    double dDeg = 0.0;                         // 20261006 ZJH θ
    const AlignStatus eRot = rigidRotationDeg(vecSrc, vecDst, vSrcMean, vDstMean, &dDeg);  // 20261006 ZJH 求 θ
    // 20261006 ZJH 求 θ 失败（退化 / 非有限）
    if (eRot != AlignStatus::Ok) {
        return eRot;  // 20261006 ZJH 透传
    }
    // 20261006 ZJH T = d̄ − R(θ)(s̄ − O) − O：最小二乘下质心严格对上
    const Vec2 vT = vDstMean - rotateDeg(vSrcMean - vOrigin, dDeg) - vOrigin;
    // 20261006 ZJH 旋转中心本身非有限时 T 也会非有限
    if (!std::isfinite(vT.dX) || !std::isfinite(vT.dY)) {
        return AlignStatus::NonFinite;  // 20261006 ZJH 拒绝
    }
    *pOut = Pose{vT.dX, vT.dY, dDeg};  // 20261006 ZJH 写出 (Tx, Ty, θ)
    return AlignStatus::Ok;            // 20261006 ZJH 成功
}

AlignStatus rigidTransformProduct(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, RigidMethod eMethod, Pose* pOut) {
    const AlignStatus eCheck = checkRigidInput(vecSrc, vecDst, eMethod, pOut);  // 20261006 ZJH 入口校验（先校验再求质心，空表不除零）
    // 20261006 ZJH 校验失败直接返回
    if (eCheck != AlignStatus::Ok) {
        return eCheck;  // 20261006 ZJH 透传
    }
    return rigidTransform(vecSrc, vecDst, centroidOf(vecSrc), eMethod, pOut);  // 20261006 ZJH O = src 质心，返回同一套结果
}

}  // namespace quartz::align
