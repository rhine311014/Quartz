// 20261005 ZJH BetterVision 对位复刻 P1-1：角度规范化与平面旋转的实现（接口说明见 AlignAngle.h）
#include "AlignAngle.h"
#include <cmath>  // std::floor / std::cos / std::sin / std::atan2 / std::hypot

namespace quartz::align {

namespace {

inline constexpr double kDegPerRad = 180.0 / kPi;  // 20261005 ZJH 弧度 → 度的倍率
inline constexpr double kRadPerDeg = kPi / 180.0;  // 20261005 ZJH 度 → 弧度的倍率

// 20261005 ZJH 地板取模：把 dValue 折进 [0, dPeriod)。
// 参数: dValue - 任意实数角；dPeriod - 周期（360、180、2π、π）
// 返回: [0, dPeriod) 内的等价角；NaN 原样透传
double floorMod(double dValue, double dPeriod) {
    // 20261005 ZJH 主式 θ − T·⌊θ/T⌋，与 09 §9.2.1 推断的 BV 实现一致
    double dResult = dValue - dPeriod * std::floor(dValue / dPeriod);
    // 20261005 ZJH 兜底：θ 是极小负数时 θ+T 在双精度里舍入成恰好 T，半开区间要求归到 0
    if (dResult >= dPeriod) {
        dResult = 0.0;  // 20261005 ZJH 舍入到周期本身的情形按端点规则归 0
    }
    return dResult;  // 20261005 ZJH 返回折叠后的角
}

}  // namespace

// 20261005 ZJH 度 → 弧度
double degToRad(double dDeg) {
    return dDeg * kRadPerDeg;  // 20261005 ZJH 返回弧度值
}

// 20261005 ZJH 弧度 → 度
double radToDeg(double dRad) {
    return dRad * kDegPerRad;  // 20261005 ZJH 返回度值
}

// 20261005 ZJH [0, 360)：Norm(360)=0、Norm(−45)=315（S-NUM-02）
double normDeg(double dDeg) {
    return floorMod(dDeg, 360.0);  // 20261005 ZJH 直接按 360 取模
}

// 20261005 ZJH [−180, 180)：先平移 +180 取模再移回，SignedNorm(180)=SignedNorm(−180)=SignedNorm(540)=−180
double signedNormDeg(double dDeg) {
    return floorMod(dDeg + 180.0, 360.0) - 180.0;  // 20261005 ZJH 平移—取模—移回
}

// 20261005 ZJH [0, 180)：NormMod180(180)=0
double normMod180Deg(double dDeg) {
    return floorMod(dDeg, 180.0);  // 20261005 ZJH 按 180 取模
}

// 20261005 ZJH [−90, 90)：SignedNormMod180(90)=SignedNormMod180(−90)=−90、(135)=−45
double signedNormMod180Deg(double dDeg) {
    return floorMod(dDeg + 90.0, 180.0) - 90.0;  // 20261005 ZJH 平移 +90、按 180 取模、移回
}

// 20261005 ZJH [0, 2π)
double normRad(double dRad) {
    return floorMod(dRad, 2.0 * kPi);  // 20261005 ZJH 按 2π 取模
}

// 20261005 ZJH [−π, π)：SignedNorm(π) = −π
double signedNormRad(double dRad) {
    return floorMod(dRad + kPi, 2.0 * kPi) - kPi;  // 20261005 ZJH 平移 +π、按 2π 取模、移回
}

// 20261005 ZJH [0, π)：NormMod180(π) = 0
double normMod180Rad(double dRad) {
    return floorMod(dRad, kPi);  // 20261005 ZJH 按 π 取模
}

// 20261005 ZJH [−π/2, π/2)
double signedNormMod180Rad(double dRad) {
    return floorMod(dRad + 0.5 * kPi, kPi) - 0.5 * kPi;  // 20261005 ZJH 平移 +π/2、按 π 取模、移回
}

// 20261005 ZJH R(θ)·v。平台 Y 向下，θ>0 在台面上看是顺时针（02 §2.0.3 裁定 #6）
Vec2 rotateDeg(const Vec2& v, double dDeg) {
    const double dRad = dDeg * kRadPerDeg;  // 20261005 ZJH 角度转弧度，标准库三角函数只认弧度
    const double dCos = std::cos(dRad);     // 20261005 ZJH cosθ
    const double dSin = std::sin(dRad);     // 20261005 ZJH sinθ
    // 20261005 ZJH [[cos, −sin], [sin, cos]]·(x, y)
    return Vec2{dCos * v.dX - dSin * v.dY, dSin * v.dX + dCos * v.dY};
}

// 20261005 ZJH p' = R(θ)(p − c) + c + t
Vec2 rotateShiftDeg(const Vec2& vSrc, double dDeg, const Vec2& vShift, const Vec2& vCenter) {
    const Vec2 vRel = vSrc - vCenter;              // 20261005 ZJH 先移到以 c 为原点
    const Vec2 vRot = rotateDeg(vRel, dDeg);       // 20261005 ZJH 绕原点转 θ
    return vRot + vCenter + vShift;                // 20261005 ZJH 移回并叠加平移
}

// 20261005 ZJH p' = p + R(α)(dx, dy)：在「以 α 为 X 轴」的局部系里给出的位移转到全局
Vec2 shiftAlongAngleDeg(const Vec2& vSrc, double dAlongDeg, const Vec2& vShift) {
    return vSrc + rotateDeg(vShift, dAlongDeg);  // 20261005 ZJH 位移先转到全局方向再加
}

// 20261005 ZJH 点积
double dot(const Vec2& a, const Vec2& b) {
    return a.dX * b.dX + a.dY * b.dY;  // 20261005 ZJH 返回 ax·bx + ay·by
}

// 20261005 ZJH 叉积 z 分量
double cross(const Vec2& a, const Vec2& b) {
    return a.dX * b.dY - a.dY * b.dX;  // 20261005 ZJH 返回 ax·by − ay·bx
}

// 20261005 ZJH 向量长度
double length(const Vec2& v) {
    return std::hypot(v.dX, v.dY);  // 20261005 ZJH hypot 避免平方溢出
}

// 20261005 ZJH 两点距离
double distance(const Vec2& a, const Vec2& b) {
    return length(b - a);  // 20261005 ZJH 返回差向量长度
}

// 20261005 ZJH 方向角 atan2(dy, dx)，值域 (−180, 180]
double lineAngleDeg(const Vec2& vFrom, const Vec2& vTo) {
    const Vec2 vDir = vTo - vFrom;                             // 20261005 ZJH 方向向量
    double dDeg = std::atan2(vDir.dY, vDir.dX) * kDegPerRad;   // 20261005 ZJH atan2 值域 [−π, π]，换成度
    // 20261005 ZJH atan2(−0, 负数) 给 −π：BV 口径是 (−180, 180]，−180 归到 +180
    if (dDeg <= -180.0) {
        dDeg = 180.0;  // 20261005 ZJH 端点按 BV 值域归右端
    }
    return dDeg;  // 20261005 ZJH 返回方向角（度）
}

// 20261005 ZJH u → v 的有向角 atan2(u×v, u·v)，值域 (−180, 180]
double angleBetweenDeg(const Vec2& vFromDir, const Vec2& vToDir) {
    double dDeg = std::atan2(cross(vFromDir, vToDir), dot(vFromDir, vToDir)) * kDegPerRad;  // 20261005 ZJH 有向夹角（度）
    // 20261005 ZJH 同上：正好反向且叉积为 −0 时 atan2 给 −180，按值域归 +180
    if (dDeg <= -180.0) {
        dDeg = 180.0;  // 20261005 ZJH 端点归右端
    }
    return dDeg;  // 20261005 ZJH 返回有向角（度）
}

// 20261005 ZJH θ_BV = −φ_HALCON（S-NUM-04）
double bvDegFromHalconRad(double dPhiHalconRad) {
    return -dPhiHalconRad * kDegPerRad;  // 20261005 ZJH 取反（旋向相反）再换成度
}

}  // namespace quartz::align
