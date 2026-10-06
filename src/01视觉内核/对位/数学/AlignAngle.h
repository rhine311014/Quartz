#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：角度规范化与平面旋转（S-NUM-01、S-NUM-02、S-NUM-04）。
//
// 规范化函数的值域（BV svAngle.h:72-77、92-97 的注释，09 §9.2.1）——全部是半开区间，端点归属照抄：
//   norm             [0, 360)      / [0, 2π)
//   signedNorm       [−180, 180)   / [−π, π)
//   normMod180       [0, 180)      / [0, π)
//   signedNormMod180 [−90, 90)     / [−π/2, π/2)
// BV 的实现体在二进制里看不见，按 09 章推断用「地板取模」实现，并兜底「舍入后恰好等于周期」的情形。
// BV 的规范化是 const 成员、返回新值不改对象；本库是纯函数，天然满足（K-04 的「结果被丢弃」由调用方照抄）。
//
// 旋转矩阵 R(θ) = [[cos, −sin], [sin, cos]]，θ 为度（AB:109-121）。平台 Y 向下，所以 θ>0 在台面上是顺时针。
// ============================================================================
#include "AlignTypes.h"  // Vec2

namespace quartz::align {

// 20261005 ZJH 度 → 弧度
double degToRad(double dDeg);
// 20261005 ZJH 弧度 → 度
double radToDeg(double dRad);

// 20261005 ZJH 度版规范化（返回新值）
double normDeg(double dDeg);              // 20261005 ZJH → [0, 360)
double signedNormDeg(double dDeg);        // 20261005 ZJH → [−180, 180)
double normMod180Deg(double dDeg);        // 20261005 ZJH → [0, 180)
double signedNormMod180Deg(double dDeg);  // 20261005 ZJH → [−90, 90)

// 20261005 ZJH 弧度版规范化（返回新值）
double normRad(double dRad);              // 20261005 ZJH → [0, 2π)
double signedNormRad(double dRad);        // 20261005 ZJH → [−π, π)
double normMod180Rad(double dRad);        // 20261005 ZJH → [0, π)
double signedNormMod180Rad(double dRad);  // 20261005 ZJH → [−π/2, π/2)

// 20261005 ZJH R(θ)·v，θ 为度（AB:109-121 去掉旋转中心与平移的部分）
Vec2 rotateDeg(const Vec2& v, double dDeg);
// 20261005 ZJH 绕中心 c 旋转再平移：p' = R(θ)(p−c) + c + t（AB:109-121 vfGetTransformRotateShiftPoint）
Vec2 rotateShiftDeg(const Vec2& vSrc, double dDeg, const Vec2& vShift, const Vec2& vCenter);
// 20261005 ZJH 沿角平移：p' = p + R(α)(dx, dy)（AB:124-133 vfGetTransformShiftAlongRotateAnglePoint）
Vec2 shiftAlongAngleDeg(const Vec2& vSrc, double dAlongDeg, const Vec2& vShift);

// 20261005 ZJH 点积
double dot(const Vec2& a, const Vec2& b);
// 20261005 ZJH 二维叉积 z 分量 a×b = ax·by − ay·bx（标定评价判九宫格顺逆用）
double cross(const Vec2& a, const Vec2& b);
// 20261005 ZJH 向量长度
double length(const Vec2& v);
// 20261005 ZJH 两点距离
double distance(const Vec2& a, const Vec2& b);

// 20261005 ZJH 直线 p→q 的方向角（度），值域 (−180, 180]——BV scLine::GetRotation / sc2Vector::Angle 的口径
// （svLine.h:75-77、svVector.h:45-47），与 signedNorm 的 [−180, 180) 端点相反，正好 ±180° 时两条路径符号相反
double lineAngleDeg(const Vec2& vFrom, const Vec2& vTo);
// 20261005 ZJH 从方向 u 转到方向 v 的有向角（度），值域 (−180, 180]（sfAngleLine2Line 推断口径，09 §9.4.2）
double angleBetweenDeg(const Vec2& vFromDir, const Vec2& vToDir);

// 20261005 ZJH HALCON 角度 → BV 角度（S-NUM-04）：HALCON 屏幕逆时针为正、弧度；BV 屏幕顺时针为正、度。
// θ_BV = −φ_HALCON（换成度）。例：图像绕参考点顺时针转 5°，HALCON 给 −5°（弧度），这里返回 +5
double bvDegFromHalconRad(double dPhiHalconRad);

}  // namespace quartz::align
