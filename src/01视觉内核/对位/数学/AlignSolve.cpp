// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位求解的实现（接口说明见 AlignSolve.h）
// 20261006 ZJH P2-1：3v3 / 4v4 / 5v5 位姿、4v4 / 5v5 重构、最优化与权重分支
#include "AlignSolve.h"
#include "AlignAngle.h"        // signedNormDeg、signedNormMod180Deg、rotateDeg、lineAngleDeg、cross、dot、length、distance
#include "AlignCustomPoint.h"  // customCenterAndAngle：4v4 方式 12、5v5 方式 5
#include "AlignRigid.h"        // rigidTransform、rigidTransformProduct：最优化法
#include <array>               // std::array：矩形四角下标
#include <cmath>               // std::fabs、std::isfinite
#include <cstddef>             // std::size_t

namespace quartz::align {

namespace {

inline constexpr double kParallelSinEps = 1e-12;  // 20261005 ZJH 两线平行判据：|sin 夹角| ≤ 此值视为平行（BV 判据在二进制里，推断值）
inline constexpr double kRestructHorizontalDeg = 45.0;  // 20261005 ZJH 2v2 重构判公共边水平：|SN90(∠(P0→P1))| < 45°（BAT:20090-20092）
inline constexpr int k5v5PointCount = 5;          // 20261006 ZJH 5v5 每侧点数（圆位置 0..4）
inline constexpr int k4v4CirclePosMax = 3;        // 20261006 ZJH 4v4 圆位置上限（越界按 0，BAT:39147-39166）

// 20261005 ZJH 点 p 在过 a、b 的直线上的垂足（scLine::Project，BAT:20113 注释「计算给定点在当前直线上的投影点」）。
// a、b 重合时直线无定义（scLine 的构造在二进制里，行为未知），返回 false 且不写 *pOut，由调用方按「求交失败保持原值」处理
bool projectPointOnLine(const Vec2& a, const Vec2& b, const Vec2& p, Vec2* pOut) {
    const Vec2 vDir = b - a;                 // 20261005 ZJH 直线方向
    const double dLen2 = dot(vDir, vDir);    // 20261005 ZJH 方向长度平方
    // 20261005 ZJH 两点重合（或 NaN）：没有直线可投
    if (!(dLen2 > 0.0)) {
        return false;  // 20261005 ZJH 退化
    }
    const double dT = dot(p - a, vDir) / dLen2;  // 20261005 ZJH 垂足参数 t = (p−a)·d / |d|²
    *pOut = a + vDir * dT;                       // 20261005 ZJH 垂足 = a + t·d
    return true;                                 // 20261005 ZJH 成功
}

// 20261005 ZJH 侧边线 L1 / L2 与公共边 L0 的交点（BAT:20094-20183 一侧的那一半）：
//   侧边线过 vSide 与【方式 7：主点 vMain｜方式 8：vSide 在 L0 上的垂足】。返回 false 表示交点求不出（保持原值）
bool restructCorner(const Vec2& vL0a, const Vec2& vL0b, const Vec2& vSide, const Vec2& vMain, Align2v2Mode e2v2, Vec2* pOut) {
    Vec2 vSecond = vMain;  // 20261005 ZJH 侧边线第二点，方式 7 取主点
    // 20261005 ZJH 方式 8：第二点改为侧边点在公共边上的垂足（侧边线 ⊥ 公共边）
    if (e2v2 == Align2v2Mode::AuxPosVerticalCenter) {
        // 20261005 ZJH 公共边退化时垂足无定义，按求交失败处理
        if (!projectPointOnLine(vL0a, vL0b, vSide, &vSecond)) {
            return false;  // 20261005 ZJH 保持原值
        }
    }
    // 20261005 ZJH L0 ∩ 侧边线；侧边点恰在 L0 上（方式 8 时垂足与它重合）或两线平行都求不出
    return intersectLines(vL0a, vL0b, vSide, vSecond, pOut);  // 20261005 ZJH 返回是否求得交点
}

// 20261005 ZJH 2v2 方式值是否在 BV 枚举 0..8 之内（导入的配置可能带越界值，BV switch default 返回 FALSE）
bool is2v2ModeValid(Align2v2Mode e2v2) {
    const int nMode = static_cast<int>(e2v2);  // 20261005 ZJH 取整数值比较范围
    return nMode >= 0 && nMode <= 8;           // 20261005 ZJH 返回是否合法
}

// 20261005 ZJH 判断平台是否属于「只平移、θ 只记账」的 XY 类（XY / X / Y）
bool isXyClassPlatform(PlatformType eType) {
    return eType == PlatformType::XY || eType == PlatformType::X || eType == PlatformType::Y;  // 20261005 ZJH 返回是否 XY 类
}

// 20261006 ZJH 两条线角的「平均」（BV scDegree((rad01 + rad23)/2).SignedNorm()，BAT:38812 等）：
// 线角取 scLine::GetRotation 口径 (−180°,180°]，相加除 2 再 SN，不做圆周平均（K-03）
double avgLineDeg(const Vec2& a0, const Vec2& a1, const Vec2& b0, const Vec2& b1) {
    return signedNormDeg((lineAngleDeg(a0, a1) + lineAngleDeg(b0, b1)) * 0.5);  // 20261006 ZJH 返回 [−180,180)
}

// 20261006 ZJH 矩形四角 a b / c d 的中线交点（BAT:38952-38976）：直线(mid(a,b), mid(c,d)) ∩ 直线(mid(a,c), mid(b,d))
bool rectMidLineCenter(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d, Vec2* pOut) {
    return intersectLines((a + b) * 0.5, (c + d) * 0.5, (a + c) * 0.5, (b + d) * 0.5, pOut);  // 20261006 ZJH 返回是否求得
}

// 20261006 ZJH 矩形四角 a b / c d 的产品角（BAT:38979-39018）：|ab| > |ac| ? avg(∠ab, ∠cd) : avg(∠bd, ∠ac)（严格大于）
double rectAngleDeg(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d) {
    // 20261006 ZJH 横边比竖边长：取两条横边
    if (distance(a, b) > distance(a, c)) {
        return avgLineDeg(a, b, c, d);  // 20261006 ZJH avg(01, 23)
    }
    return avgLineDeg(b, d, a, c);  // 20261006 ZJH avg(13, 02)：BV 先加 line13 再加 line02
}

// 20261006 ZJH 5v5 去掉圆相机 k 后的四个下标（按下标升序 = TL / TR / BL / BR，BAT:39460-39841 五个分支的布局图）
std::array<std::size_t, 4> rectIndicesWithout(int nCircle) {
    std::array<std::size_t, 4> arrIdx{};  // 20261006 ZJH 结果
    std::size_t uPut = 0;                 // 20261006 ZJH 写入位置
    // 20261006 ZJH 0..4 中跳过 k
    for (int i = 0; i < k5v5PointCount; ++i) {
        // 20261006 ZJH 不是圆相机且还没写满 4 个
        if (i != nCircle && uPut < arrIdx.size()) {
            arrIdx[uPut] = static_cast<std::size_t>(i);  // 20261006 ZJH 收集
            ++uPut;                                      // 20261006 ZJH 前进
        }
    }
    return arrIdx;  // 20261006 ZJH 返回（调用方保证 k ∈ 0..4）
}

// 20261006 ZJH 取前 n 个点（自选点按 BV 的「一侧恰 N 个点」口径解码，多传的点不参与）
std::vector<CoordPos> headPoints(const std::vector<CoordPos>& vecPoints, int nCount) {
    return std::vector<CoordPos>(vecPoints.begin(), vecPoints.begin() + nCount);  // 20261006 ZJH 调用方已保证 size ≥ nCount
}

// 20261006 ZJH 2v2 位姿（P1 原实现，BAT:38594-38770）
AlignStatus pose2v2(const std::vector<CoordPos>& vecPoints, Align2v2Mode e2v2, Pose* pPose) {
    // 20261005 ZJH 先校验方式值
    if (!is2v2ModeValid(e2v2)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH BV switch default 返回 FALSE
    }
    const CoordPos& pos0 = vecPoints[0];  // 20261005 ZJH 位置 0（主点 + 辅助点）
    const CoordPos& pos1 = vecPoints[1];  // 20261005 ZJH 位置 1
    const Vec2 vMainP0 = pos0.vPos;  // 20261005 ZJH 主点连线起点 P0
    const Vec2 vMainP1 = pos1.vPos;  // 20261005 ZJH 主点连线终点 P1
    // 20261005 ZJH 方式 0/7/8：中点 + 主点连线角
    if (e2v2 == Align2v2Mode::MainPosCenter || e2v2 == Align2v2Mode::AuxPosCenter ||
        e2v2 == Align2v2Mode::AuxPosVerticalCenter) {
        const Vec2 vMid = (vMainP0 + vMainP1) * 0.5;                        // 20261005 ZJH (P0+P1)/2
        *pPose = Pose{vMid.dX, vMid.dY, lineAngleDeg(vMainP0, vMainP1)};  // 20261005 ZJH θ = ∠(P0→P1)
        return AlignStatus::Ok;                                                         // 20261005 ZJH 成功
    }
    // 20261005 ZJH 方式 1：基准 1 —— 位置 P0，角度主点连线
    if (e2v2 == Align2v2Mode::MainPosC1) {
        *pPose = Pose{pos0.vPos.dX, pos0.vPos.dY, lineAngleDeg(vMainP0, vMainP1)};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                                                 // 20261005 ZJH 成功
    }
    // 20261005 ZJH 方式 2：基准 2 —— 位置 P1，角度主点连线
    if (e2v2 == Align2v2Mode::MainPosC2) {
        *pPose = Pose{pos1.vPos.dX, pos1.vPos.dY, lineAngleDeg(vMainP0, vMainP1)};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                                                 // 20261005 ZJH 成功
    }
    // 20261005 ZJH 方式 3：位置 P0，角度取「位置 2」（下标 1）辅助边 aux0→aux1
    if (e2v2 == Align2v2Mode::MainPosP1AuxL2) {
        *pPose = Pose{pos0.vPos.dX, pos0.vPos.dY, lineAngleDeg(pos1.arrAux[0], pos1.arrAux[1])};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                                                   // 20261005 ZJH 成功
    }
    // 20261005 ZJH 方式 4：位置 P1，角度取「位置 1」（下标 0）辅助边 aux0→aux1
    if (e2v2 == Align2v2Mode::AuxL1MainPosP2) {
        *pPose = Pose{pos1.vPos.dX, pos1.vPos.dY, lineAngleDeg(pos0.arrAux[0], pos0.arrAux[1])};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                                                   // 20261005 ZJH 成功
    }
    // 20261005 ZJH 方式 5/6：两条辅助边求交作位置
    Vec2 vCross;  // 20261005 ZJH 交点
    // 20261005 ZJH 平行 / 退化：BV 返回 FALSE（调用方不查返回值，见头注【修】）
    if (!intersectLines(pos0.arrAux[0], pos0.arrAux[1], pos1.arrAux[0], pos1.arrAux[1], &vCross)) {
        return AlignStatus::Singular;  // 20261005 ZJH 交点求不出
    }
    // 20261005 ZJH 方式 5 取线 0（位置 1 的边）的角，方式 6 取线 1（位置 2 的边）的角
    const double dDeg = (e2v2 == Align2v2Mode::AuxL12L1) ? lineAngleDeg(pos0.arrAux[0], pos0.arrAux[1])
                                                         : lineAngleDeg(pos1.arrAux[0], pos1.arrAux[1]);
    *pPose = Pose{vCross.dX, vCross.dY, dDeg};  // 20261005 ZJH 写出
    return AlignStatus::Ok;                      // 20261005 ZJH 成功
}

// 20261006 ZJH 3v3 位姿（GetAlignProductPosAngle_3VS3，BAT:38772-38916）：四种方式角度都是 avg(01, 02)
AlignStatus pose3v3(const std::vector<CoordPos>& vecPoints, Align3v3Mode e3v3, Pose* pPose) {
    const Vec2 vP0 = vecPoints[0].vPos;  // 20261006 ZJH 主点 P0
    const Vec2 vP1 = vecPoints[1].vPos;  // 20261006 ZJH 主点 P1
    const Vec2 vP2 = vecPoints[2].vPos;  // 20261006 ZJH 主点 P2
    const double dDeg = avgLineDeg(vP0, vP1, vP0, vP2);  // 20261006 ZJH θ = avg(∠01, ∠02)
    // 20261006 ZJH 按方式取位置
    switch (e3v3) {
        case Align3v3Mode::MainPosOptimize: {            // 20261031 ZJH 方式 0：取三点质心作位置
            const Vec2 vSum = vP0 + vP1 + vP2;                               // 20261006 ZJH 三点和
            *pPose = Pose{vSum.dX / 3.0, vSum.dY / 3.0, dDeg};               // 20261006 ZJH 方式 0：质心 (pt0+pt1+pt2)/3
            return AlignStatus::Ok;                                          // 20261006 ZJH 成功
        }
        case Align3v3Mode::MainPos123C1:          // 20261031 ZJH 方式 1：位置取 P0
            *pPose = Pose{vP0.dX, vP0.dY, dDeg};  // 20261006 ZJH 方式 1：P0
            return AlignStatus::Ok;                // 20261006 ZJH 成功
        case Align3v3Mode::MainPos123C2:          // 20261031 ZJH 方式 2：位置取 P1
            *pPose = Pose{vP1.dX, vP1.dY, dDeg};  // 20261006 ZJH 方式 2：P1
            return AlignStatus::Ok;                // 20261006 ZJH 成功
        case Align3v3Mode::MainPos123C3:          // 20261031 ZJH 方式 3：位置取 P2
            *pPose = Pose{vP2.dX, vP2.dY, dDeg};  // 20261006 ZJH 方式 3：P2
            return AlignStatus::Ok;                // 20261006 ZJH 成功
    }
    return AlignStatus::InvalidArgument;  // 20261006 ZJH 越界方式值：BV switch default 返回 FALSE
}

// 20261006 ZJH 4v4 位姿（GetAlignProductPosAngle_4VS4，BAT:38918-39392）
AlignStatus pose4v4(const std::vector<CoordPos>& vecPoints, const AlignSolveParam& param, bool bAuxiliary, bool bTargetSide, Pose* pPose) {
    const Vec2 vP0 = vecPoints[0].vPos;  // 20261006 ZJH CH0 左上
    const Vec2 vP1 = vecPoints[1].vPos;  // 20261006 ZJH CH1 右上
    const Vec2 vP2 = vecPoints[2].vPos;  // 20261006 ZJH CH2 左下
    const Vec2 vP3 = vecPoints[3].vPos;  // 20261006 ZJH CH3 右下
    const int nMode = static_cast<int>(param.e4v4);  // 20261006 ZJH 方式整数值
    const bool bWeightMode = (nMode >= 8 && nMode <= 11);  // 20261006 ZJH 方式 8–11（权重类）
    // 20261006 ZJH 方式 0–3，或权重类的基础点：矩形中线交点 + 长边取对边平均
    if ((nMode >= 0 && nMode <= 3) || (bWeightMode && !bAuxiliary)) {
        Vec2 vCenter;  // 20261006 ZJH 中线交点
        // 20261006 ZJH 中线退化（mid01==mid23 等）或平行：BV 返回 FALSE（求解调用方不查，【修】）
        if (!rectMidLineCenter(vP0, vP1, vP2, vP3, &vCenter)) {
            return AlignStatus::Singular;  // 20261006 ZJH 求不出
        }
        *pPose = Pose{vCenter.dX, vCenter.dY, rectAngleDeg(vP0, vP1, vP2, vP3)};  // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                     // 20261006 ZJH 成功
    }
    // 20261006 ZJH 权重类的权重点：圆相机 k 的 aux2（圆心）
    if (bWeightMode) {
        const int nCircle = (param.nCirclePos >= 0 && param.nCirclePos <= k4v4CirclePosMax) ? param.nCirclePos : 0;  // 20261006 ZJH 越界按 0（BAT:39163-39165）
        const Vec2 vCircle = vecPoints[static_cast<std::size_t>(nCircle)].arrAux[2];  // 20261006 ZJH 圆心
        double dDeg = 0.0;  // 20261006 ZJH 角度
        // 20261006 ZJH 按圆所在相机选两条边（BAT:39169-39235）
        if (nCircle == 0) {
            dDeg = avgLineDeg(vP0, vP1, vP0, vP2);  // 20261006 ZJH avg(01, 02)
        } else if (nCircle == 1) {                  // 20261031 ZJH 圆在相机 1：取上边与右边
            dDeg = avgLineDeg(vP0, vP1, vP1, vP3);  // 20261006 ZJH avg(01, 13)
        } else if (nCircle == 2) {                  // 20261031 ZJH 圆在相机 2：取下边与左边
            dDeg = avgLineDeg(vP2, vP3, vP0, vP2);  // 20261006 ZJH avg(23, 02)
        } else {  // 20261031 ZJH 圆在相机 3：取下边与右边
            dDeg = avgLineDeg(vP2, vP3, vP1, vP3);  // 20261006 ZJH avg(23, 13)
        }
        *pPose = Pose{vCircle.dX, vCircle.dY, dDeg};  // 20261006 ZJH 写出
        return AlignStatus::Ok;                        // 20261006 ZJH 成功
    }
    // 20261006 ZJH 方式 4–7：以某一角为位置，取相邻两边平均
    if (nMode == 4) {
        *pPose = Pose{vP0.dX, vP0.dY, avgLineDeg(vP0, vP1, vP0, vP2)};  // 20261006 ZJH 123C1：P0、avg(01,02)
        return AlignStatus::Ok;                                          // 20261006 ZJH 成功
    }
    // 20261006 ZJH 124C2
    if (nMode == 5) {
        *pPose = Pose{vP1.dX, vP1.dY, avgLineDeg(vP0, vP1, vP1, vP3)};  // 20261006 ZJH P1、avg(01,13)
        return AlignStatus::Ok;                                          // 20261006 ZJH 成功
    }
    // 20261006 ZJH 134C3
    if (nMode == 6) {
        *pPose = Pose{vP2.dX, vP2.dY, avgLineDeg(vP0, vP2, vP2, vP3)};  // 20261006 ZJH P2、avg(02,23)
        return AlignStatus::Ok;                                          // 20261006 ZJH 成功
    }
    // 20261006 ZJH 234C4
    if (nMode == 7) {
        *pPose = Pose{vP3.dX, vP3.dY, avgLineDeg(vP1, vP3, vP2, vP3)};  // 20261006 ZJH P3、avg(13,23)
        return AlignStatus::Ok;                                          // 20261006 ZJH 成功
    }
    // 20261006 ZJH 方式 12：自选点（求解用位姿传 !bCurObject，BAT:39375-39382）
    if (nMode == 12) {
        return customCenterAndAngle(headPoints(vecPoints, 4), param.posSet, bTargetSide, pPose);  // 20261006 ZJH 透传
    }
    return AlignStatus::InvalidArgument;  // 20261006 ZJH 越界方式值：BV switch default 返回 FALSE
}

// 20261006 ZJH 5v5 位姿（GetAlignProductPosAngle_5VS5，BAT:39394-40193）
AlignStatus pose5v5(const std::vector<CoordPos>& vecPoints, const AlignSolveParam& param, bool bAuxiliary, bool bTargetSide, Pose* pPose) {
    const int nMode = static_cast<int>(param.e5v5);  // 20261006 ZJH 方式整数值
    // 20261006 ZJH 方式 0：BV 空分支，返回 TRUE 不写输出（BAT:39415-39419）
    if (nMode == 0) {
        return AlignStatus::Ok;  // 20261006 ZJH 照抄：不写
    }
    // 20261006 ZJH 方式 5：自选点
    if (nMode == 5) {
        return customCenterAndAngle(headPoints(vecPoints, k5v5PointCount), param.posSet, bTargetSide, pPose);  // 20261006 ZJH 透传
    }
    // 20261006 ZJH 越界方式值
    if (nMode < 1 || nMode > 4) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH BV switch default 返回 FALSE
    }
    const int nCircle = param.nCirclePos;  // 20261006 ZJH 圆所在位置
    // 20261006 ZJH 圆位置只收 0..4（BAT:39455-39457 default 返回 FALSE）
    if (nCircle < 0 || nCircle >= k5v5PointCount) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 圆位置非法
    }
    const std::array<std::size_t, 4> arrIdx = rectIndicesWithout(nCircle);  // 20261006 ZJH 其余四点 TL/TR/BL/BR
    const Vec2 vA = vecPoints[arrIdx[0]].vPos;  // 20261006 ZJH 左上
    const Vec2 vB = vecPoints[arrIdx[1]].vPos;  // 20261006 ZJH 右上
    const Vec2 vC = vecPoints[arrIdx[2]].vPos;  // 20261006 ZJH 左下
    const Vec2 vD = vecPoints[arrIdx[3]].vPos;  // 20261006 ZJH 右下
    const double dDeg = rectAngleDeg(vA, vB, vC, vD);  // 20261006 ZJH 角：长边取对边平均
    // 20261006 ZJH 权重点：圆相机的主点（BAT:39896、39953…，注意不是 aux2）
    if (bAuxiliary) {
        const Vec2 vCircle = vecPoints[static_cast<std::size_t>(nCircle)].vPos;  // 20261006 ZJH 圆相机主点
        *pPose = Pose{vCircle.dX, vCircle.dY, dDeg};                            // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                  // 20261006 ZJH 成功
    }
    Vec2 vCenter;  // 20261006 ZJH 矩形中线交点
    // 20261006 ZJH 中线求交失败：BV 返回 FALSE（【修】）
    if (!rectMidLineCenter(vA, vB, vC, vD, &vCenter)) {
        return AlignStatus::Singular;  // 20261006 ZJH 求不出
    }
    *pPose = Pose{vCenter.dX, vCenter.dY, dDeg};  // 20261006 ZJH 写出
    return AlignStatus::Ok;                        // 20261006 ZJH 成功
}

// 20261006 ZJH 矩形四边重构（4v4 BAT:20253-20373、5v5 BAT:20480-20530 等）：a b / c d 四点按 aux0（横边）/ aux1（竖边）建四条边，
// 四个交点依次写进槽 0..3（4v4 时 a..d 就是 0..3）；交点求不出该槽保持原值。四条边都用改写前的辅助点（辅助点本身不改）
// 返回: 求不出、保持原值的槽数（0..4，D-122）
int restructQuad(std::vector<CoordPos>* pvecPoints, std::size_t uA, std::size_t uB, std::size_t uC, std::size_t uD) {
    std::vector<CoordPos>& vec = *pvecPoints;                                              // 20261006 ZJH 别名
    const Vec2 vL0a = vec[uA].arrAux[0], vL0b = vec[uB].arrAux[0];                         // 20261006 ZJH 上边 L0
    const Vec2 vL1a = vec[uB].arrAux[1], vL1b = vec[uD].arrAux[1];                         // 20261006 ZJH 右边 L1
    const Vec2 vL2a = vec[uC].arrAux[0], vL2b = vec[uD].arrAux[0];                         // 20261006 ZJH 下边 L2
    const Vec2 vL3a = vec[uA].arrAux[1], vL3b = vec[uC].arrAux[1];                         // 20261006 ZJH 左边 L3
    Vec2 arrNew[4];                                                                        // 20261006 ZJH 四个交点
    const bool bOk0 = intersectLines(vL0a, vL0b, vL3a, vL3b, &arrNew[0]);                  // 20261006 ZJH 左上 = L0 ∩ L3
    const bool bOk1 = intersectLines(vL0a, vL0b, vL1a, vL1b, &arrNew[1]);                  // 20261006 ZJH 右上 = L0 ∩ L1
    const bool bOk2 = intersectLines(vL2a, vL2b, vL3a, vL3b, &arrNew[2]);                  // 20261006 ZJH 左下 = L2 ∩ L3
    const bool bOk3 = intersectLines(vL2a, vL2b, vL1a, vL1b, &arrNew[3]);                  // 20261006 ZJH 右下 = L2 ∩ L1
    const bool arrOk[4] = {bOk0, bOk1, bOk2, bOk3};                                        // 20261006 ZJH 逐槽是否求得
    int nUnresolved = 0;                                                                   // 20261006 ZJH 保持原值的槽数
    // 20261006 ZJH 依次写槽 0..3（只改主点位置）
    for (std::size_t i = 0; i < 4u; ++i) {
        // 20261006 ZJH 求得才覆盖，否则保持原值（BV 线退化时 SetFromStartEnd 失败、直线留缺省 x 轴照样求交写垃圾值，【修】D-122）
        if (arrOk[i]) {
            vec[i].vPos = arrNew[i];  // 20261006 ZJH 覆盖主点
        } else {            // 20261031 ZJH 交点求不出，这一槽保持原值并计数
            ++nUnresolved;  // 20261006 ZJH 记一槽
        }
    }
    return nUnresolved;  // 20261006 ZJH 返回保持原值的槽数
}

// 20261006 ZJH 4v4 位置虚拟的投影重构（BAT:20269-20340）：把两个辅助点投影到一条已知边上作主点；投影失败（边退化）保持原值
// 参数: pnUnresolved - 输出投影失败、保持原值的槽数（0..2）
AlignStatus restructQuadVirtual(std::vector<CoordPos>* pvecPoints, int nVirtualMode, int* pnUnresolved) {
    std::vector<CoordPos>& vec = *pvecPoints;  // 20261006 ZJH 别名
    const Vec2 vL0a = vec[0].arrAux[0], vL0b = vec[1].arrAux[0];  // 20261006 ZJH 上边 L0
    const Vec2 vL1a = vec[1].arrAux[1], vL1b = vec[3].arrAux[1];  // 20261006 ZJH 右边 L1
    const Vec2 vL2a = vec[2].arrAux[0], vL2b = vec[3].arrAux[0];  // 20261006 ZJH 下边 L2
    const Vec2 vL3a = vec[0].arrAux[1], vL3b = vec[2].arrAux[1];  // 20261006 ZJH 左边 L3
    std::size_t uFirst = 0;   // 20261006 ZJH 第一个改写的槽
    std::size_t uSecond = 0;  // 20261006 ZJH 第二个改写的槽
    Vec2 vLineA;              // 20261006 ZJH 投影目标边起点
    Vec2 vLineB;              // 20261006 ZJH 投影目标边终点
    std::size_t uAux = 0;     // 20261006 ZJH 用哪个辅助点投影
    // 20261006 ZJH 按虚拟模式选边与点（拍到的两个位置在已知边上，补出另外两个）
    if (nVirtualMode == 0) {
        uFirst = 0; uSecond = 1; vLineA = vL0a; vLineB = vL0b; uAux = 1;  // 20261006 ZJH 1 2 拍、(3)(4) 虚：aux1 投到上边
    } else if (nVirtualMode == 1) {  // 20261031 ZJH 下边两点实拍、上边虚拟：重构槽 2 与槽 3
        uFirst = 2; uSecond = 3; vLineA = vL2a; vLineB = vL2b; uAux = 1;  // 20261006 ZJH (1)(2) 虚、3 4 拍：aux1 投到下边
    } else if (nVirtualMode == 2) {  // 20261031 ZJH 左边两点实拍、右边虚拟：重构槽 0 与槽 2
        uFirst = 0; uSecond = 2; vLineA = vL3a; vLineB = vL3b; uAux = 0;  // 20261006 ZJH 1 3 拍、(2)(4) 虚：aux0 投到左边
    } else if (nVirtualMode == 3) {           // 20261031 ZJH 右边两点实拍、左边虚拟：重构槽 1 与槽 3
        uFirst = 1; uSecond = 3; vLineA = vL1a; vLineB = vL1b; uAux = 0;  // 20261006 ZJH (1)(3) 虚、2 4 拍：aux0 投到右边
    } else {          // 20261031 ZJH 其余模式值不认
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 模式非法：BV default 返回 FALSE（BAT:20333-20336）
    }
    Vec2 vNewFirst;   // 20261006 ZJH 第一个槽的新主点
    Vec2 vNewSecond;  // 20261006 ZJH 第二个槽的新主点
    const bool bFirst = projectPointOnLine(vLineA, vLineB, vec[uFirst].arrAux[uAux], &vNewFirst);     // 20261006 ZJH 投影 1
    const bool bSecond = projectPointOnLine(vLineA, vLineB, vec[uSecond].arrAux[uAux], &vNewSecond);  // 20261006 ZJH 投影 2
    // 20261006 ZJH 投影成功才覆盖
    if (bFirst) {
        vec[uFirst].vPos = vNewFirst;  // 20261006 ZJH 覆盖
    }
    // 20261006 ZJH 投影成功才覆盖
    if (bSecond) {
        vec[uSecond].vPos = vNewSecond;  // 20261006 ZJH 覆盖
    }
    *pnUnresolved = (bFirst ? 0 : 1) + (bSecond ? 0 : 1);  // 20261006 ZJH 保持原值的槽数
    return AlignStatus::Ok;                                // 20261006 ZJH 成功
}

// 20261006 ZJH 权重合成（BAT:40437-40448 / 40537-40548 / 40678-40689）：角度只取基础解，XY 按 (1−w)·基础 + w·权重
Pose blendWeight(const Pose& poseBase, const Vec2& vWeightXY, double dWeight) {
    const double dX = poseBase.dX * (1.0 - dWeight) + vWeightXY.dX * dWeight;  // 20261006 ZJH X 混合（与 BV 运算顺序一致）
    const double dY = poseBase.dY * (1.0 - dWeight) + vWeightXY.dY * dWeight;  // 20261006 ZJH Y 混合
    return Pose{dX, dY, poseBase.dDeg};                                        // 20261006 ZJH 角度 = 基础解
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 形态与几何工具
// ---------------------------------------------------------------------------

int alignPairCount(const AlignLayout& layout) {
    // 20261005 ZJH 分离：只认 2/4/6/8/10（GetAlignProductPosAngle 的 switch，BAT:40195-40243）
    if (layout.bSeparate) {
        // 20261005 ZJH N 必须是 2..10 的偶数
        if (layout.nMarkNum >= 2 && layout.nMarkNum <= 10 && layout.nMarkNum % 2 == 0) {
            return layout.nMarkNum / 2;  // 20261005 ZJH 每侧 N/2 个点
        }
        return 0;  // 20261005 ZJH 其余组合 BV 返回 FALSE
    }
    // 20261005 ZJH 不分离：只认 1..5（BAT:40245-40290）
    if (layout.nMarkNum >= 1 && layout.nMarkNum <= 5) {
        return layout.nMarkNum;  // 20261005 ZJH 每侧 N 个点
    }
    return 0;  // 20261005 ZJH 其余组合 BV 返回 FALSE
}

// 20261031 ZJH 求两条直线（各由两点给出）的交点，平行或退化时返回假
bool intersectLines(const Vec2& a0, const Vec2& a1, const Vec2& b0, const Vec2& b1, Vec2* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return false;  // 20261005 ZJH 无处可写
    }
    const Vec2 vDirA = a1 - a0;            // 20261005 ZJH 线 A 的方向
    const Vec2 vDirB = b1 - b0;            // 20261005 ZJH 线 B 的方向
    const double dLenA = length(vDirA);    // 20261005 ZJH 线 A 方向长度
    const double dLenB = length(vDirB);    // 20261005 ZJH 线 B 方向长度
    // 20261005 ZJH 任一条线两点重合：BV scLine 构不出直线，按求交失败处理
    if (!(dLenA > 0.0) || !(dLenB > 0.0)) {
        return false;  // 20261005 ZJH 退化
    }
    const double dDen = cross(vDirA, vDirB);  // 20261005 ZJH dA × dB = |dA||dB|·sin(夹角)
    // 20261005 ZJH 平行或几乎平行：交点不存在或数值无意义
    if (!(std::fabs(dDen) > kParallelSinEps * dLenA * dLenB)) {
        return false;  // 20261005 ZJH 平行
    }
    // 20261005 ZJH a0 + t·dA 落在线 B 上：t = ((b0 − a0) × dB) / (dA × dB)
    const double dT = cross(b0 - a0, vDirB) / dDen;
    *pOut = a0 + vDirA * dT;  // 20261005 ZJH 写出交点
    return true;              // 20261005 ZJH 求交成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 求解用的产品位姿（K-03：与 AlignOffset 的补偿用位姿分开实现）
// ---------------------------------------------------------------------------

AlignStatus alignProductPose(const std::vector<CoordPos>& vecPoints, const AlignLayout& layout, const AlignSolveParam& param, bool bAuxiliary,
                             bool bTargetSide, Pose* pPose) {
    // 20261005 ZJH 输出指针校验
    if (pPose == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nPairs = alignPairCount(layout);  // 20261005 ZJH 每侧点数
    // 20261005 ZJH 形态无效：BV 分派 default 返回 FALSE
    if (nPairs <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 点数不足：BV 用 .at() 会抛异常，本库先校验
    if (vecPoints.size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261006 ZJH 按每侧点数分派（BAT:40195-40297）
    if (nPairs == 1) {
        // 20261005 ZJH 1v1：位置取 P0，角度恒 0（BAT:38580-38592「暂时认为产品角度是 0°」）
        *pPose = Pose{vecPoints[0].vPos.dX, vecPoints[0].vPos.dY, 0.0};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                           // 20261005 ZJH 成功
    }
    // 20261006 ZJH 2v2：bAuxiliary 不影响（BV 2v2 位姿函数不读它）
    if (nPairs == 2) {
        return pose2v2(vecPoints, param.e2v2, pPose);  // 20261006 ZJH 透传
    }
    // 20261006 ZJH 3v3
    if (nPairs == 3) {
        return pose3v3(vecPoints, param.e3v3, pPose);  // 20261006 ZJH 透传
    }
    // 20261006 ZJH 4v4
    if (nPairs == 4) {
        return pose4v4(vecPoints, param, bAuxiliary, bTargetSide, pPose);  // 20261006 ZJH 透传
    }
    return pose5v5(vecPoints, param, bAuxiliary, bTargetSide, pPose);  // 20261006 ZJH 5v5（alignPairCount 最大 5）
}

// 20261031 ZJH 只指定 2v2 方式的便捷重载：其余方式取缺省，按对象侧主点求位姿
AlignStatus alignProductPose(const std::vector<CoordPos>& vecPoints, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose) {
    AlignSolveParam param;  // 20261006 ZJH 其余方式取缺省（全 0）
    param.e2v2 = e2v2;      // 20261006 ZJH 只设 2v2 方式
    return alignProductPose(vecPoints, layout, param, false, false, pPose);  // 20261006 ZJH 委托完整重载
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 辅助点重构
// ---------------------------------------------------------------------------

bool isRestructRequired(const AlignLayout& layout, const AlignSolveParam& param) {
    const int nPairs = alignPairCount(layout);  // 20261005 ZJH 每侧点数（形态无效为 0）
    // 20261005 ZJH 2v2：方式 7/8（eAlignerPos12_AuxiPos_Center / _VerticalCenter）
    if (nPairs == 2) {
        return param.e2v2 == Align2v2Mode::AuxPosCenter || param.e2v2 == Align2v2Mode::AuxPosVerticalCenter;  // 20261005 ZJH 返回
    }
    // 20261005 ZJH 4v4：辅助点最优化 / 几何 / 最优化+权重 / 几何+权重（方式 1/3/9/11）
    if (nPairs == 4) {
        const int nMode = static_cast<int>(param.e4v4);                      // 20261005 ZJH 方式整数值
        return nMode == 1 || nMode == 3 || nMode == 9 || nMode == 11;        // 20261005 ZJH 返回
    }
    // 20261005 ZJH 5v5：只在分离 N=10 时判（BV 不分离 N=5 不重构），方式 2/4
    if (nPairs == 5 && layout.bSeparate) {
        const int nMode = static_cast<int>(param.e5v5);  // 20261005 ZJH 方式整数值
        return nMode == 2 || nMode == 4;                 // 20261005 ZJH 返回
    }
    return false;  // 20261005 ZJH 1v1、3v3、不分离 5v5 与形态无效：不重构
}

// 20261031 ZJH 按对位方式用辅助点重构主点位置，pnUnresolved 输出求不出、保持原值的槽数
AlignStatus restructPoints(std::vector<CoordPos>* pvecPoints, const AlignLayout& layout, const AlignSolveParam& param,
                           int nPositionVirtualMode, int* pnUnresolved) {
    int nUnresolvedLocal = 0;  // 20261006 ZJH 调用方不要时的落脚处
    int* pnUnres = (pnUnresolved != nullptr) ? pnUnresolved : &nUnresolvedLocal;  // 20261006 ZJH 保持原值的槽数写到这里
    *pnUnres = 0;  // 20261006 ZJH 先清 0（不需要重构、参数非法时都是 0）
    // 20261005 ZJH 输出指针校验
    if (pvecPoints == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 不需要重构：BV 不调重构函数，点原样
    if (!isRestructRequired(layout, param)) {
        return AlignStatus::Ok;  // 20261005 ZJH 无事可做
    }
    const int nPairs = alignPairCount(layout);  // 20261006 ZJH 每侧点数（需要重构时为 2 / 4 / 5）
    // 20261005 ZJH 点数不足（BV .at() 会抛异常，本库先校验）
    if (pvecPoints->size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261006 ZJH 4v4（BAT:20219-20406）
    if (nPairs == 4) {
        // 20261006 ZJH 位置虚拟：该侧虚拟开且 N=8（BAT:20269）
        if (nPositionVirtualMode >= 0 && layout.nMarkNum == 8) {
            return restructQuadVirtual(pvecPoints, nPositionVirtualMode, pnUnres);  // 20261006 ZJH 投影版（模式非法返回 InvalidArgument）
        }
        *pnUnres = restructQuad(pvecPoints, 0u, 1u, 2u, 3u);  // 20261006 ZJH 四边求交，记下求不出的槽数
        return AlignStatus::Ok;                               // 20261006 ZJH BV 恒返回 TRUE
    }
    // 20261006 ZJH 5v5（BAT:20408-20837，只在分离 N=10 到这里）
    if (nPairs == 5) {
        // 20261006 ZJH 圆位置不在 0..4：BV 五个标志都不置、什么都不做、返回 TRUE（BAT:20461-20463）
        if (param.nCirclePos < 0 || param.nCirclePos >= k5v5PointCount) {
            return AlignStatus::Ok;  // 20261006 ZJH 照抄：不重构
        }
        const std::array<std::size_t, 4> arrIdx = rectIndicesWithout(param.nCirclePos);   // 20261006 ZJH 其余四点
        *pnUnres = restructQuad(pvecPoints, arrIdx[0], arrIdx[1], arrIdx[2], arrIdx[3]);  // 20261006 ZJH 交点依次写槽 0..3
        return AlignStatus::Ok;                                                           // 20261006 ZJH BV 恒返回 TRUE
    }
    CoordPos& pos0 = (*pvecPoints)[0];  // 20261005 ZJH 位置 0（改写其主点）
    CoordPos& pos1 = (*pvecPoints)[1];  // 20261005 ZJH 位置 1（改写其主点）
    // 20261005 ZJH 判公共边方向：θ = SN90(∠(P0→P1))，|θ| < 45° 为水平（BAT:20090-20092）
    const double dDirDeg = signedNormMod180Deg(lineAngleDeg(pos0.vPos, pos1.vPos));
    const bool bHorizontal = std::fabs(dDirDeg) < kRestructHorizontalDeg;  // 20261005 ZJH 是否水平
    const std::size_t uCommon = bHorizontal ? 0u : 1u;  // 20261005 ZJH 公共边用的辅助点下标：水平 aux0、竖直 aux1
    const std::size_t uSide = bHorizontal ? 1u : 0u;    // 20261005 ZJH 侧边用的辅助点下标：水平 aux1、竖直 aux0
    const Vec2 vL0a = pos0.arrAux[uCommon];  // 20261005 ZJH 公共边 L0 起点（位置 0 的公共边点）
    const Vec2 vL0b = pos1.arrAux[uCommon];  // 20261005 ZJH 公共边 L0 终点（位置 1 的公共边点）
    Vec2 vNew0;  // 20261005 ZJH L0 ∩ L1
    Vec2 vNew1;  // 20261005 ZJH L0 ∩ L2
    // 20261005 ZJH 两个交点都用改写前的主点算（BV 先建好三条线再依次覆盖 P0、P1）
    const bool bNew0 = restructCorner(vL0a, vL0b, pos0.arrAux[uSide], pos0.vPos, param.e2v2, &vNew0);
    // 20261031 ZJH 位置 1 的新主点：公共边与位置 1 侧边的交点
    const bool bNew1 = restructCorner(vL0a, vL0b, pos1.arrAux[uSide], pos1.vPos, param.e2v2, &vNew1);
    // 20261005 ZJH 交点求得才覆盖 P0（只改位置，BAT:20170-20175）
    if (bNew0) {
        pos0.vPos = vNew0;  // 20261005 ZJH P0 ← L0 ∩ L1
    }
    // 20261005 ZJH 交点求得才覆盖 P1（BAT:20178-20183）
    if (bNew1) {
        pos1.vPos = vNew1;  // 20261005 ZJH P1 ← L0 ∩ L2
    }
    *pnUnres = (bNew0 ? 0 : 1) + (bNew1 ? 0 : 1);  // 20261006 ZJH 保持原值的点数（D-122）
    return AlignStatus::Ok;                        // 20261005 ZJH BV 2v2 重构恒返回 TRUE
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 分支选择与开放表
// ---------------------------------------------------------------------------

SolveBranch selectSolveBranch(const AlignLayout& layout, const AlignSolveParam& param) {
    const int nPairs = alignPairCount(layout);  // 20261005 ZJH 每侧点数
    // 20261005 ZJH 形态无效
    if (nPairs <= 0) {
        return SolveBranch::Invalid;  // 20261005 ZJH 无分支
    }
    // 20261005 ZJH 3v3：方式 0 最优化，其余几何（BAT:40335-40345）
    if (nPairs == 3) {
        return (param.e3v3 == Align3v3Mode::MainPosOptimize) ? SolveBranch::Optimize : SolveBranch::Geometry;  // 20261005 ZJH 返回
    }
    // 20261005 ZJH 4v4：0/1 最优化、8/9 最优化+权重、10/11 几何+权重，其余几何
    if (nPairs == 4) {
        const int nMode = static_cast<int>(param.e4v4);  // 20261005 ZJH 方式整数值
        // 20261005 ZJH 定位点 / 辅助点最优化
        if (nMode == 0 || nMode == 1) {
            return SolveBranch::Optimize;  // 20261005 ZJH 分支 A
        }
        // 20261005 ZJH 最优化 + 权重
        if (nMode == 8 || nMode == 9) {
            return SolveBranch::OptimizeWeight4;  // 20261005 ZJH 分支 B
        }
        // 20261005 ZJH 几何 + 权重
        if (nMode == 10 || nMode == 11) {
            return SolveBranch::GeometryWeight;  // 20261005 ZJH 分支 D
        }
        return SolveBranch::Geometry;  // 20261005 ZJH 分支 E（2-7、12 及越界值都落到 else）
    }
    // 20261005 ZJH 5v5：0 最优化、1/2 最优化+权重、3/4 几何+权重，其余几何
    if (nPairs == 5) {
        const int nMode = static_cast<int>(param.e5v5);  // 20261005 ZJH 方式整数值
        // 20261005 ZJH 最优化
        if (nMode == 0) {
            return SolveBranch::Optimize;  // 20261005 ZJH 分支 A
        }
        // 20261005 ZJH 5 点最优化 + 权重
        if (nMode == 1 || nMode == 2) {
            return SolveBranch::OptimizeWeight5;  // 20261005 ZJH 分支 C
        }
        // 20261005 ZJH 几何 + 权重
        if (nMode == 3 || nMode == 4) {
            return SolveBranch::GeometryWeight;  // 20261005 ZJH 分支 D
        }
        return SolveBranch::Geometry;  // 20261005 ZJH 分支 E
    }
    return SolveBranch::Geometry;  // 20261005 ZJH 1v1、2v2 全部九种都是几何法
}

// 20261031 ZJH 当前对位方式被关闭时，改选表中第一个开放的方式，返回改选后的方式值
int resolveOpenAlignMode(int nCurrent, const std::vector<bool>& vecOpen) {
    // 20261005 ZJH 当前值不在表内：BV 遍历找不到匹配项，什么都不改
    if (nCurrent < 0 || static_cast<std::size_t>(nCurrent) >= vecOpen.size()) {
        return nCurrent;  // 20261005 ZJH 原值
    }
    // 20261005 ZJH 当前方式开放：直接用
    if (vecOpen[static_cast<std::size_t>(nCurrent)]) {
        return nCurrent;  // 20261005 ZJH 原值
    }
    // 20261005 ZJH 被关闭：按表顺序找第一个开放项（下标 = 枚举值）
    for (std::size_t i = 0; i < vecOpen.size(); ++i) {
        // 20261005 ZJH 找到开放项即改选它
        if (vecOpen[i]) {
            return static_cast<int>(i);  // 20261005 ZJH 返回第一个开放项
        }
    }
    return nCurrent;  // 20261005 ZJH 全关：BV 内层循环找不到，品种值保持不变
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 几何法
// ---------------------------------------------------------------------------

double applyVerticalMode(double dTargetDeg, VerticalMode eMode) {
    // 20261005 ZJH 模式 0：目标角 −90°（BAT:41315-41322）
    if (eMode == VerticalMode::Minus90) {
        return signedNormDeg(signedNormDeg(dTargetDeg) - 90.0);  // 20261005 ZJH 先规范、减 90、再规范
    }
    // 20261005 ZJH 模式 1：目标角 +90°（BAT:41323-41330）
    if (eMode == VerticalMode::Plus90) {
        return signedNormDeg(signedNormDeg(dTargetDeg) + 90.0);  // 20261005 ZJH 先规范、加 90、再规范
    }
    return dTargetDeg;  // 20261005 ZJH 模式 2（缺省）与其它值：原样，不规范化
}

// 20261031 ZJH 几何法求对位偏差：由对象与目标的位姿算出产品偏差与平台偏差
AlignStatus solveGeometry(const Pose& poseObject, const Pose& poseTarget, const AlignSolveParam& param, PlatformType eType,
                          bool bInnerAlignBench, Pose* pProduct, Pose* pPlatform) {
    // 20261005 ZJH 输出指针校验
    if (pProduct == nullptr || pPlatform == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const double dTargetDeg = applyVerticalMode(poseTarget.dDeg, param.eVertical);  // 20261005 ZJH ① 垂直模式修正目标角
    double dProductDeg = signedNormDeg(dTargetDeg - poseObject.dDeg);                // 20261005 ZJH ② Δθp = SN(θ_T − θ_O)
    const Vec2 vObj{poseObject.dX, poseObject.dY};                                  // 20261005 ZJH 对象位置 O
    const Vec2 vTar{poseTarget.dX, poseTarget.dY};                                  // 20261005 ZJH 目标位置 T
    const Vec2 vProductXY = vTar - vObj;                                            // 20261005 ZJH ΔXYp = T − O
    const bool bMoveXyOnly = (param.eMove == AlignMoveType::XY);                    // 20261005 ZJH 移动类型 XY（K-06 只特判这一种）
    double dPlatformDeg = 0.0;                                                      // 20261005 ZJH 平台角 θ
    Vec2 vPlatformXY;                                                               // 20261005 ZJH 平台 XY
    // 20261005 ZJH ③ 按平台类型求平台偏差（02 §2.7.3 表）
    if (eType == PlatformType::XYPD) {
        // 20261005 ZJH XYPD：D 装在目标侧
        if (!bInnerAlignBench) {
            // 20261005 ZJH 移动类型 XY：产品偏差角清零（K-06）
            if (bMoveXyOnly) {
                dProductDeg = 0.0;  // 20261005 ZJH 清零
            }
            dPlatformDeg = -dProductDeg;                                 // 20261005 ZJH D 转的是目标：θ = −Δθp
            vPlatformXY = rotateDeg(vTar, dPlatformDeg) - vObj;          // 20261005 ZJH XY = R(θ)T − O
        } else {  // 20261031 ZJH 内部基准对位
            // 20261005 ZJH 内部基准：无论何种移动类型都清零（BAT:41371-41394，前一个 if 冗余照抄）
            dProductDeg = 0.0;                // 20261005 ZJH 清零
            dPlatformDeg = 0.0;               // 20261005 ZJH θ = 0
            vPlatformXY = vTar - vObj;        // 20261005 ZJH XY = T − O
        }
    } else if (isXyClassPlatform(eType)) {    // 20261031 ZJH 只有平移轴的平台
        // 20261005 ZJH XY / X / Y：没有 D 轴，θ 只记账
        if (bMoveXyOnly) {
            dProductDeg = 0.0;  // 20261005 ZJH K-06 清零
        }
        dPlatformDeg = dProductDeg;   // 20261005 ZJH θ 照填 Δθp
        vPlatformXY = vTar - vObj;    // 20261005 ZJH XY = T − O
    } else {                    // 20261031 ZJH 其余带旋转轴的平台
        // 20261005 ZJH XYD 类（XYD、UVW、XD、YD、XDPY、XDPY1 及其它值）：绕原点转 θ 再平移
        if (bMoveXyOnly) {
            dProductDeg = 0.0;  // 20261005 ZJH K-06 清零（产品偏差角也清，影响 XYD 的精度判定）
        }
        dPlatformDeg = dProductDeg;                         // 20261005 ZJH θ = Δθp
        vPlatformXY = vTar - rotateDeg(vObj, dPlatformDeg);  // 20261005 ZJH XY = T − R(θ)O，满足 R(θ)O + XY = T
    }
    // 20261005 ZJH ④ 出口再规范一次角度（GetAlginOffset 末尾的 SignedNorm）
    *pProduct = Pose{vProductXY.dX, vProductXY.dY, signedNormDeg(dProductDeg)};      // 20261005 ZJH 产品偏差
    *pPlatform = Pose{vPlatformXY.dX, vPlatformXY.dY, signedNormDeg(dPlatformDeg)};  // 20261005 ZJH 平台偏差
    return AlignStatus::Ok;                                                          // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261006 ZJH 最优化法与权重平台变换
// ---------------------------------------------------------------------------

AlignStatus solveOptimizePoints(const std::vector<Vec2>& vecObj, const std::vector<Vec2>& vecTar, AlignMoveType eMove, PlatformType eType,
                                RigidMethod eMethod, Pose* pProduct, Pose* pPlatform) {
    // 20261006 ZJH 输出指针校验
    if (pProduct == nullptr || pPlatform == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 参数非法
    }
    Pose poseProduct;  // 20261006 ZJH 产品偏差
    // 20261006 ZJH ① 产品偏差：以对象质心为旋转中心（sfGetRigidTransformationProduct，BAT:41196）
    const AlignStatus eProd = rigidTransformProduct(vecObj, vecTar, eMethod, &poseProduct);
    // 20261006 ZJH 刚体求不出：BV 返回 FALSE（对位报 −10）
    if (eProd != AlignStatus::Ok) {
        return eProd;  // 20261006 ZJH 透传
    }
    const bool bMoveXyOnly = (eMove == AlignMoveType::XY);  // 20261006 ZJH 移动类型 XY（K-06）
    Pose posePlatform;                                       // 20261006 ZJH 平台偏差
    // 20261006 ZJH ② 移动类型 XY：产品偏差角清零、平台 = 产品偏差（XYPD 与其它平台两支写法相同，BAT:41212-41221 / 41264-41276）
    if (bMoveXyOnly) {
        poseProduct.dDeg = 0.0;      // 20261006 ZJH 产品角清零
        posePlatform = poseProduct;  // 20261006 ZJH 平台 = 产品（XY 是以质心为中心的平移）
    } else if (eType == PlatformType::XYPD) {  // 20261031 ZJH 平台为 XYPD 时走两步法
        // 20261006 ZJH ③ XYPD 两步法（BAT:41224-41258）：先求目标转到对象的角 θd（原点为中心）
        Pose poseBack;  // 20261006 ZJH 目标 → 对象
        // 20261031 ZJH 目标点集刚体变换到对象点集，以原点为中心
        const AlignStatus eBack = rigidTransform(vecTar, vecObj, Vec2{}, eMethod, &poseBack);
        // 20261006 ZJH 求不出：透传
        if (eBack != AlignStatus::Ok) {
            return eBack;  // 20261006 ZJH 透传
        }
        std::vector<Vec2> vecTarRot;  // 20261006 ZJH 目标绕原点转 θd 后的点（按实际点数遍历，X-01【修】）
        vecTarRot.reserve(vecTar.size());  // 20261006 ZJH 预留
        // 20261006 ZJH 逐点旋转
        for (const Vec2& v : vecTar) {
            vecTarRot.push_back(rotateDeg(v, poseBack.dDeg));  // 20261006 ZJH T' = R(θd)T
        }
        Pose poseFwd;  // 20261006 ZJH 对象 → 转后目标，只取平移（其角度丢弃）
        // 20261031 ZJH 对象点集刚体变换到转后的目标点集，只要平移
        const AlignStatus eFwd = rigidTransform(vecObj, vecTarRot, Vec2{}, eMethod, &poseFwd);
        // 20261006 ZJH 求不出：透传
        if (eFwd != AlignStatus::Ok) {
            return eFwd;  // 20261006 ZJH 透传
        }
        posePlatform = Pose{poseFwd.dX, poseFwd.dY, poseBack.dDeg};  // 20261006 ZJH 平台 = (X, Y, θd)
    } else {              // 20261031 ZJH 其余平台类型
        // 20261006 ZJH ④ 其它平台：以平台原点为旋转中心直接求 (X, Y, θ)（BAT:41280-41288）
        const AlignStatus ePlat = rigidTransform(vecObj, vecTar, Vec2{}, eMethod, &posePlatform);
        // 20261006 ZJH 求不出：透传
        if (ePlat != AlignStatus::Ok) {
            return ePlat;  // 20261006 ZJH 透传
        }
    }
    *pProduct = poseProduct;    // 20261006 ZJH 写出产品偏差
    *pPlatform = posePlatform;  // 20261006 ZJH 写出平台偏差
    return AlignStatus::Ok;     // 20261006 ZJH 成功
}

// 20261031 ZJH 权重点的平台 XY：按平台类型把对象与目标权重点做平台变换后求差
Vec2 weightPlatformXY(const Pose& poseObjectWeight, const Pose& poseTargetWeight, double dBasePlatformDeg, PlatformType eType) {
    const Vec2 vObj{poseObjectWeight.dX, poseObjectWeight.dY};  // 20261006 ZJH O_w
    const Vec2 vTar{poseTargetWeight.dX, poseTargetWeight.dY};  // 20261006 ZJH T_w
    // 20261006 ZJH XYPD：对象只平移、目标绕原点转 θ_b（PlatformTransformRotateShift* 的 XYPD 支）
    if (eType == PlatformType::XYPD) {
        return rotateDeg(vTar, dBasePlatformDeg) - vObj;  // 20261006 ZJH R(θ_b)T_w − O_w
    }
    // 20261006 ZJH XY / X / Y：两边都不转
    if (isXyClassPlatform(eType)) {
        return vTar - vObj;  // 20261006 ZJH T_w − O_w
    }
    return vTar - rotateDeg(vObj, dBasePlatformDeg);  // 20261006 ZJH XYD 类：T_w − R(θ_b)O_w
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 求解入口
// ---------------------------------------------------------------------------

AlignStatus solveAlign(const std::vector<CoordPos>& vecObject, const std::vector<CoordPos>& vecTarget, const AlignLayout& layout,
                       const AlignSolveParam& param, PlatformType eType, bool bInnerAlignBench, AlignSolveResult* pResult) {
    // 20261005 ZJH 输出指针校验
    if (pResult == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 只接 XYD；XYPD 的两次求解（S-SOL-07）、XY 类、UVW 都归 P6
    if (eType != PlatformType::XYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台不支持
    }
    const SolveBranch eBranch = selectSolveBranch(layout, param);  // 20261005 ZJH 选分支
    // 20261005 ZJH 形态无效：BV GetAlginOffset 里位姿函数全部 FALSE（不检查）→ 本库直接拒绝
    if (eBranch == SolveBranch::Invalid) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    const int nPairs = alignPairCount(layout);  // 20261006 ZJH 每侧点数
    // 20261006 ZJH 点数不足（BV .at() 会抛异常）
    if (vecObject.size() < static_cast<std::size_t>(nPairs) || vecTarget.size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 点数不够
    }
    AlignSolveResult result;   // 20261005 ZJH 局部结果，全部成功才写出
    result.eBranch = eBranch;  // 20261006 ZJH 记下分支
    // 20261006 ZJH 分支 E 几何：两侧位姿 + 几何法（BAT:40694-40726）
    if (eBranch == SolveBranch::Geometry) {
        // 20261005 ZJH 对象位姿（BV 不查返回值；求不出时角度是未初始化值——本库拒绝，【修】）；对象 bCurObject=TRUE → 自选点用对象表
        const AlignStatus eObj = alignProductPose(vecObject, layout, param, false, false, &result.poseObject);
        // 20261005 ZJH 对象位姿失败即整体失败
        if (eObj != AlignStatus::Ok) {
            return eObj;  // 20261005 ZJH 透传原因
        }
        // 20261005 ZJH 目标位姿（同上）；目标 bCurObject=FALSE → 自选点用目标表
        const AlignStatus eTar = alignProductPose(vecTarget, layout, param, false, true, &result.poseTarget);
        // 20261005 ZJH 目标位姿失败即整体失败
        if (eTar != AlignStatus::Ok) {
            return eTar;  // 20261005 ZJH 透传原因
        }
        // 20261005 ZJH 几何法（只在输出空时失败，这里兜底透传）
        const AlignStatus eGeo = solveGeometry(result.poseObject, result.poseTarget, param, eType, bInnerAlignBench, &result.poseProduct,
                                               &result.posePlatform);
        // 20261005 ZJH 透传
        if (eGeo != AlignStatus::Ok) {
            return eGeo;  // 20261005 ZJH 透传
        }
        *pResult = result;       // 20261005 ZJH 写出
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    Pose poseProductBase;   // 20261006 ZJH 基础解：产品偏差
    Pose posePlatformBase;  // 20261006 ZJH 基础解：平台偏差
    // 20261006 ZJH 分支 D：基础解 = 不带辅助的位姿 + 几何法（BAT:40560-40604）
    if (eBranch == SolveBranch::GeometryWeight) {
        // 20261006 ZJH 基础位姿（BV 取缺省 bAuxiliary=FALSE、bCurObject=TRUE，两侧都按对象口径——D 分支没有自选点，不影响）
        const AlignStatus eObj = alignProductPose(vecObject, layout, param, false, false, &result.poseObject);
        // 20261006 ZJH 求不出：BV 不查、用未初始化值（【修】）
        if (eObj != AlignStatus::Ok) {
            return eObj;  // 20261006 ZJH 透传
        }
        const AlignStatus eTar = alignProductPose(vecTarget, layout, param, false, false, &result.poseTarget);  // 20261006 ZJH 目标基础位姿
        // 20261006 ZJH 求不出：透传
        if (eTar != AlignStatus::Ok) {
            return eTar;  // 20261006 ZJH 透传
        }
        // 20261006 ZJH 几何法（含垂直模式与 K-06）
        const AlignStatus eGeo =
            solveGeometry(result.poseObject, result.poseTarget, param, eType, bInnerAlignBench, &poseProductBase, &posePlatformBase);
        // 20261006 ZJH 透传
        if (eGeo != AlignStatus::Ok) {
            return eGeo;  // 20261006 ZJH 透传
        }
    } else {              // 20261031 ZJH 分支 A、B、C 不走几何法
        // 20261006 ZJH 分支 A / B / C：最优化基础解。先挑参与的主点（A、B 取前 nPairs 个；C 去掉圆相机）
        std::vector<Vec2> vecObjPts;  // 20261006 ZJH 对象主点
        std::vector<Vec2> vecTarPts;  // 20261006 ZJH 目标主点
        // 20261006 ZJH 分支 C（_Optimize_Weight BAT:40878-41044）：圆位置只收 0..4，去掉圆相机剩 4 点
        if (eBranch == SolveBranch::OptimizeWeight5) {
            // 20261006 ZJH 圆位置越界：BV default 返回 FALSE
            if (param.nCirclePos < 0 || param.nCirclePos >= k5v5PointCount) {
                return AlignStatus::InvalidArgument;  // 20261006 ZJH 圆位置非法
            }
            // 20261006 ZJH 其余四点按下标升序（BV 按 CH 顺序 push）
            for (std::size_t uIdx : rectIndicesWithout(param.nCirclePos)) {
                vecObjPts.push_back(vecObject[uIdx].vPos);  // 20261006 ZJH 对象
                vecTarPts.push_back(vecTarget[uIdx].vPos);  // 20261006 ZJH 目标
            }
        } else {  // 20261031 ZJH 分支 A、B
            // 20261006 ZJH 分支 A / B：前 nPairs 个主点（BV 用容器全部点，引擎传的恰是 nPairs 个）
            for (int i = 0; i < nPairs; ++i) {
                vecObjPts.push_back(vecObject[static_cast<std::size_t>(i)].vPos);  // 20261006 ZJH 对象
                vecTarPts.push_back(vecTarget[static_cast<std::size_t>(i)].vPos);  // 20261006 ZJH 目标
            }
        }
        // 20261006 ZJH 最优化（不应用垂直模式）
        const AlignStatus eOpt =
            solveOptimizePoints(vecObjPts, vecTarPts, param.eMove, eType, param.eRigid, &poseProductBase, &posePlatformBase);
        // 20261006 ZJH 刚体求不出：BV 返回 FALSE（对位报 −10）
        if (eOpt != AlignStatus::Ok) {
            return eOpt;  // 20261006 ZJH 透传
        }
    }
    // 20261006 ZJH 分支 A：基础解即结果
    if (eBranch == SolveBranch::Optimize) {
        result.poseProduct = Pose{poseProductBase.dX, poseProductBase.dY, signedNormDeg(poseProductBase.dDeg)};       // 20261006 ZJH 出口 SN
        result.posePlatform = Pose{posePlatformBase.dX, posePlatformBase.dY, signedNormDeg(posePlatformBase.dDeg)};  // 20261006 ZJH 出口 SN
        *pResult = result;                                                                                             // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                                                        // 20261006 ZJH 成功
    }
    // 20261006 ZJH 分支 B / C / D 的权重解（S-SOL-05）：权重系数必须是有限数（界面钳到 [0,1]，配置可手改）
    if (!std::isfinite(param.dWeight)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 权重非法
    }
    Pose poseObjectWeight;  // 20261006 ZJH 对象权重点位姿
    Pose poseTargetWeight;  // 20261006 ZJH 目标权重点位姿
    // 20261006 ZJH 权重点位姿（bAuxiliary=TRUE；BV 不查返回值——圆位置越界或求交失败时用缺省值，【修】）
    const AlignStatus eObjW = alignProductPose(vecObject, layout, param, true, false, &poseObjectWeight);
    // 20261006 ZJH 求不出：透传
    if (eObjW != AlignStatus::Ok) {
        return eObjW;  // 20261006 ZJH 透传
    }
    const AlignStatus eTarW = alignProductPose(vecTarget, layout, param, true, false, &poseTargetWeight);  // 20261006 ZJH 目标权重点位姿
    // 20261006 ZJH 求不出：透传
    if (eTarW != AlignStatus::Ok) {
        return eTarW;  // 20261006 ZJH 透传
    }
    Pose poseProductWeight;   // 20261006 ZJH 权重几何解：产品偏差（只用 XY = T_w − O_w）
    Pose posePlatformUnused;  // 20261006 ZJH 权重几何解：平台偏差（BV 随后用平台变换覆盖其 XY、角改取基础解，不用）
    // 20261031 ZJH 用权重点位姿走一次几何法，只取产品偏差 XY
    const AlignStatus eGeoW =
        solveGeometry(poseObjectWeight, poseTargetWeight, param, eType, bInnerAlignBench, &poseProductWeight, &posePlatformUnused);
    // 20261006 ZJH 只在输出空时失败，兜底透传
    if (eGeoW != AlignStatus::Ok) {
        return eGeoW;  // 20261006 ZJH 透传
    }
    // 20261006 ZJH 权重平台 XY：按基础解的平台角做平台变换再求差（BAT:40416-40424）
    const Vec2 vPlatformWeightXY = weightPlatformXY(poseObjectWeight, poseTargetWeight, posePlatformBase.dDeg, eType);
    const Pose poseProduct = blendWeight(poseProductBase, Vec2{poseProductWeight.dX, poseProductWeight.dY}, param.dWeight);  // 20261006 ZJH 产品混合
    const Pose posePlatform = blendWeight(posePlatformBase, vPlatformWeightXY, param.dWeight);                               // 20261006 ZJH 平台混合
    result.poseProduct = Pose{poseProduct.dX, poseProduct.dY, signedNormDeg(poseProduct.dDeg)};       // 20261006 ZJH 出口 SN
    result.posePlatform = Pose{posePlatform.dX, posePlatform.dY, signedNormDeg(posePlatform.dDeg)};  // 20261006 ZJH 出口 SN
    // 20261006 ZJH 分支 D 额外记权重点位姿供界面显示（BAT:40625-40639）
    if (eBranch == SolveBranch::GeometryWeight) {
        result.poseObjectWeight = poseObjectWeight;  // 20261006 ZJH 对象权重点
        result.poseTargetWeight = poseTargetWeight;  // 20261006 ZJH 目标权重点
    }
    *pResult = result;       // 20261006 ZJH 写出
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 对位后的理论点
// ---------------------------------------------------------------------------

std::vector<CoordPos> alignedObjectPoints(const std::vector<CoordPos>& vecObject, const Pose& posePlatform, PlatformType eType) {
    // 20261005 ZJH XYPD / XY / X / Y：对象只平移（PlatformTransformRotateShiftObject 前四支）
    const bool bShiftOnly = (eType == PlatformType::XYPD) || isXyClassPlatform(eType);
    const double dRotDeg = bShiftOnly ? 0.0 : posePlatform.dDeg;  // 20261005 ZJH 实际旋转角
    const Vec2 vShift{posePlatform.dX, posePlatform.dY};          // 20261005 ZJH 平移量 XY
    std::vector<CoordPos> vecOut = vecObject;                     // 20261005 ZJH 拷一份再逐点改写
    // 20261005 ZJH 逐个对象点变换
    for (CoordPos& pos : vecOut) {
        pos.vPos = rotateDeg(pos.vPos, dRotDeg) + vShift;  // 20261005 ZJH p' = R(θ)p + XY
        pos.dAngle = pos.dAngle + dRotDeg;                  // 20261005 ZJH 角度 + θ（X-02【修】）
        // 20261005 ZJH 4 个辅助点同样变换
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);            // 20261005 ZJH 下标
            pos.arrAux[uK] = rotateDeg(pos.arrAux[uK], dRotDeg) + vShift;  // 20261005 ZJH 辅助点位置
            pos.arrAuxAngle[uK] = pos.arrAuxAngle[uK] + dRotDeg;           // 20261005 ZJH 辅助点角度
        }
    }
    return vecOut;  // 20261005 ZJH 返回理论点
}

// 20261031 ZJH 对位后目标点的理论位置：只有 XYPD 平台的目标随 D 轴转，其余原样返回
std::vector<CoordPos> alignedTargetPoints(const std::vector<CoordPos>& vecTarget, const Pose& posePlatform, PlatformType eType) {
    std::vector<CoordPos> vecOut = vecTarget;  // 20261005 ZJH 拷一份
    // 20261005 ZJH 只有 XYPD 的目标随 D 转，其余平台目标不动
    if (eType != PlatformType::XYPD) {
        return vecOut;  // 20261005 ZJH 原样返回
    }
    const double dRotDeg = posePlatform.dDeg;  // 20261005 ZJH 目标侧转角 θ
    // 20261005 ZJH 逐个目标点绕原点转 θ
    for (CoordPos& pos : vecOut) {
        pos.vPos = rotateDeg(pos.vPos, dRotDeg);  // 20261005 ZJH p' = R(θ)p
        pos.dAngle = pos.dAngle + dRotDeg;        // 20261005 ZJH 角度 + θ
        // 20261005 ZJH 辅助点同样转
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);   // 20261005 ZJH 下标
            pos.arrAux[uK] = rotateDeg(pos.arrAux[uK], dRotDeg);  // 20261005 ZJH 辅助点位置
            pos.arrAuxAngle[uK] = pos.arrAuxAngle[uK] + dRotDeg;  // 20261005 ZJH 辅助点角度
        }
    }
    return vecOut;  // 20261005 ZJH 返回理论点
}

}  // namespace quartz::align
