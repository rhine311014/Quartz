// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位补偿的实现（接口说明见 AlignOffset.h）
// 20261006 ZJH P2-1：补偿用位姿 3v3 / 4v4 / 5v5、对角补偿类型 3/4
// 20261006 ZJH P2-1 评审修正：5v5 方式 5 缺省按自选点（D-112 勘误）、平台坐标系补偿搬 4v4 方式 8–11 的 aux2（D-120）
#include "AlignOffset.h"
#include "AlignAngle.h"        // rotateDeg、rotateShiftDeg、shiftAlongAngleDeg、lineAngleDeg、angleBetweenDeg、distance、规范化
#include "AlignCustomPoint.h"  // customCenterAndAngle：4v4 方式 12、5v5 方式 5
#include <array>               // std::array：矩形四角下标
#include <cmath>               // std::fabs
#include <cstddef>             // std::size_t

namespace quartz::align {

namespace {

inline constexpr double kOrientLengthRatio = 1.1;  // 20261006 ZJH 取向规则的边长比阈值（BAT:27185 等「dlineSeg02Length > dlineSeg01Length*1.1」）
inline constexpr double kOrientFoldDeg = 45.0;     // 20261006 ZJH 取向规则竖边折返阈值：N180 角 > 45° 再减 90°
inline constexpr int k5v5Points = 5;               // 20261006 ZJH 5v5 每侧点数
inline constexpr int k4v4CircleMax = 3;            // 20261006 ZJH 4v4 圆位置上限（越界按 0）

// 20261005 ZJH 2v2 方式值是否在 BV 枚举 0..8 之内（K-03：与 AlignSolve 各写一份，互不调用）
bool isOffset2v2ModeValid(Align2v2Mode e2v2) {
    const int nMode = static_cast<int>(e2v2);  // 20261005 ZJH 取整数值比较范围
    return nMode >= 0 && nMode <= 8;           // 20261005 ZJH 返回是否合法
}

// 20261005 ZJH 平台坐标系补偿是否搬辅助点（BAT:31517-31520）：BV 条件写的是「3 || 3 || 5 || 6」，方式 4 漏掉了——照抄
bool platformOffsetMovesAux(Align2v2Mode e2v2) {
    // 20261031 ZJH 方式 3、5、6 才搬辅助点，方式 4 按 BV 原样漏掉
    return e2v2 == Align2v2Mode::MainPosP1AuxL2 || e2v2 == Align2v2Mode::AuxL12L1 ||
           e2v2 == Align2v2Mode::AuxL12L2;  // 20261005 ZJH 返回是否搬辅助点
}

// 20261006 ZJH 平台坐标系补偿逐个辅助点要不要搬（平台旋转 / 平台平移共用）：
//   ① BV 规则：2v2 方式 3/5/6 → 4 个全搬（不看点数，照抄）；
//   ② D-120【修】（P2-1 评审 Major 2）：每侧 4 点且 4v4 方式 8–11 → aux2（权重解的圆心）与主点一起搬。
//      BV 此时把 aux2 清 0，求解的权重点变成 (0,0) 而目标侧圆心是真值，平台偏差差出约 12 mm（PLC 可见）；
//   其余辅助点照 BV 清 0（4v4 方式 1/3/9/11 的 aux0 / aux1 在补偿之前已用于重构，之后不再读）
std::array<bool, kAuxPointCount> platformOffsetAuxMask(const AlignLayout& layout, const AlignSolveParam& solve) {
    std::array<bool, kAuxPointCount> arrMove{};  // 20261006 ZJH 缺省全不搬（BV 清 0）
    // 20261006 ZJH ① BV 原规则：全搬
    if (platformOffsetMovesAux(solve.e2v2)) {
        arrMove.fill(true);  // 20261006 ZJH 4 个都搬
        return arrMove;      // 20261006 ZJH 返回
    }
    const int n4v4 = static_cast<int>(solve.e4v4);  // 20261006 ZJH 4v4 方式整数值
    // 20261006 ZJH ② 4v4 权重方式：圆心 aux2 一起搬（【修】D-120）
    if (alignPairCount(layout) == 4 && n4v4 >= 8 && n4v4 <= 11) {
        arrMove[2] = true;  // 20261006 ZJH 只搬 aux2
    }
    return arrMove;  // 20261006 ZJH 返回逐点开关
}

// 20261005 ZJH 新建一个「只拷 XY、角度为 0」的点（BV 补偿里每点都是 new CCoordPos，只写位置，K-05）
CoordPos makeZeroAnglePos(const Vec2& vPos) {
    CoordPos pos;        // 20261005 ZJH 缺省构造：角度、辅助点、辅助角度都是 0
    pos.vPos = vPos;     // 20261005 ZJH 只写主点位置
    return pos;          // 20261005 ZJH 返回
}

// 20261006 ZJH 补偿用取向规则 𝓗(a,b ‖ c,d)（BAT:27185-27203、27486-27515 等）：|cd| > 1.1·|ab| → N180(∠cd)，>45° 再减 90°；
// 否则 SN90(∠ab)
double orientRuleDeg(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d) {
    // 20261006 ZJH 竖边比横边长 1.1 倍以上：以竖边为 Mark 坐标系方向
    if (distance(c, d) > distance(a, b) * kOrientLengthRatio) {
        double dDeg = normMod180Deg(lineAngleDeg(c, d));  // 20261006 ZJH 规范到 [0,180)
        // 20261006 ZJH 大于 45° 折回（竖边 ~90° 变成 ~0°）
        if (dDeg > kOrientFoldDeg) {
            dDeg -= 90.0;  // 20261006 ZJH 减 90°
        }
        return dDeg;  // 20261006 ZJH 返回竖边口径的角
    }
    return signedNormMod180Deg(lineAngleDeg(a, b));  // 20261006 ZJH 横边口径：规范到 [−90,90)
}

// 20261006 ZJH 矩形四角 a b / c d 的中线交点（补偿用位姿自己的一份，K-03）
bool offsetRectCenter(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d, Vec2* pOut) {
    return intersectLines((a + b) * 0.5, (c + d) * 0.5, (a + c) * 0.5, (b + d) * 0.5, pOut);  // 20261006 ZJH 返回是否求得
}

// 20261006 ZJH 5v5 去掉圆相机 k 后的四个下标（升序 = TL/TR/BL/BR）
std::array<std::size_t, 4> offsetRectIndices(int nCircle) {
    std::array<std::size_t, 4> arrIdx{};  // 20261006 ZJH 结果
    std::size_t uPut = 0;                 // 20261006 ZJH 写入位置
    // 20261006 ZJH 0..4 中跳过 k
    for (int i = 0; i < k5v5Points; ++i) {
        // 20261006 ZJH 不是圆相机且还没写满
        if (i != nCircle && uPut < arrIdx.size()) {
            arrIdx[uPut] = static_cast<std::size_t>(i);  // 20261006 ZJH 收集
            ++uPut;                                      // 20261006 ZJH 前进
        }
    }
    return arrIdx;  // 20261006 ZJH 返回（调用方保证 k ∈ 0..4）
}

// 20261006 ZJH 2v2 补偿用位姿（P1 原实现，BAT:26971-27145）
AlignStatus offsetPose2v2(const std::vector<CoordPos>& vecObject, Align2v2Mode e2v2, Pose* pPose) {
    // 20261005 ZJH 2v2 方式值越界：BV switch default 返回 FALSE（BAT:27135-27141）
    if (!isOffset2v2ModeValid(e2v2)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 方式非法
    }
    const Vec2 vP0 = vecObject[0].vPos;                   // 20261005 ZJH 主点 P0
    const Vec2 vP1 = vecObject[1].vPos;                   // 20261005 ZJH 主点 P1
    const double dMainDeg = lineAngleDeg(vP0, vP1);       // 20261005 ZJH ∠(P0→P1)，不规范化
    const std::array<Vec2, kAuxPointCount>& arrAux0 = vecObject[0].arrAux;  // 20261005 ZJH 位置 1 的辅助点
    const std::array<Vec2, kAuxPointCount>& arrAux1 = vecObject[1].arrAux;  // 20261005 ZJH 位置 2 的辅助点
    // 20261005 ZJH 按方式取位置与角（02 §2.6.2 表）
    switch (e2v2) {
        case Align2v2Mode::MainPosCenter:                      // 20261031 ZJH 方式 0：主点中心
        case Align2v2Mode::AuxPosCenter:                       // 20261031 ZJH 方式 7：辅助点中心
        case Align2v2Mode::AuxPosVerticalCenter: {             // 20261031 ZJH 方式 8：辅助点垂直中心
            const Vec2 vMid = (vP0 + vP1) * 0.5;               // 20261005 ZJH 方式 0/7/8：中点
            *pPose = Pose{vMid.dX, vMid.dY, dMainDeg};          // 20261005 ZJH 角 = 主点连线角
            return AlignStatus::Ok;                             // 20261005 ZJH 成功
        }
        case Align2v2Mode::MainPosC1:                 // 20261031 ZJH 方式 1：取位置 1 主点
            *pPose = Pose{vP0.dX, vP0.dY, dMainDeg};  // 20261005 ZJH 方式 1：P0
            return AlignStatus::Ok;                    // 20261005 ZJH 成功
        case Align2v2Mode::MainPosC2:                 // 20261031 ZJH 方式 2：取位置 2 主点
            *pPose = Pose{vP1.dX, vP1.dY, dMainDeg};  // 20261005 ZJH 方式 2：P1
            return AlignStatus::Ok;                    // 20261005 ZJH 成功
        case Align2v2Mode::MainPosP1AuxL2:             // 20261031 ZJH 方式 3：位置 1 主点配位置 2 的辅助边
            *pPose = Pose{vP0.dX, vP0.dY, lineAngleDeg(arrAux1[0], arrAux1[1])};  // 20261005 ZJH 方式 3：P0 + 位置 2 的边
            return AlignStatus::Ok;                                                // 20261005 ZJH 成功
        case Align2v2Mode::AuxL1MainPosP2:             // 20261031 ZJH 方式 4：位置 2 主点配位置 1 的辅助边
            *pPose = Pose{vP1.dX, vP1.dY, lineAngleDeg(arrAux0[0], arrAux0[1])};  // 20261005 ZJH 方式 4：P1 + 位置 1 的边
            return AlignStatus::Ok;                                                // 20261005 ZJH 成功
        case Align2v2Mode::AuxL12L1:                   // 20261031 ZJH 方式 5：两辅助边交点，取线 0 的角
        case Align2v2Mode::AuxL12L2: {                 // 20261031 ZJH 方式 6：两辅助边交点，取线 1 的角
            Vec2 vCross;  // 20261005 ZJH 两条辅助边的交点
            // 20261005 ZJH 平行或退化：BV 返回 FALSE
            if (!intersectLines(arrAux0[0], arrAux0[1], arrAux1[0], arrAux1[1], &vCross)) {
                return AlignStatus::Singular;  // 20261005 ZJH 求交失败
            }
            // 20261005 ZJH 方式 5 取线 0 的角，方式 6 取线 1 的角
            const double dDeg = (e2v2 == Align2v2Mode::AuxL12L1) ? lineAngleDeg(arrAux0[0], arrAux0[1])
                                                                 : lineAngleDeg(arrAux1[0], arrAux1[1]);
            *pPose = Pose{vCross.dX, vCross.dY, dDeg};  // 20261005 ZJH 写出
            return AlignStatus::Ok;                      // 20261005 ZJH 成功
        }
    }
    return AlignStatus::InvalidArgument;  // 20261005 ZJH 走不到（前面已校验方式值），兜底
}

// 20261006 ZJH 3v3 补偿用位姿（GetProductPosAngle_3VS3，BAT:27147-27345）：角度一律 𝓗(P0,P1 ‖ P0,P2)
AlignStatus offsetPose3v3(const std::vector<CoordPos>& vecObject, Align3v3Mode e3v3, Pose* pPose) {
    const Vec2 vP0 = vecObject[0].vPos;  // 20261006 ZJH P0
    const Vec2 vP1 = vecObject[1].vPos;  // 20261006 ZJH P1
    const Vec2 vP2 = vecObject[2].vPos;  // 20261006 ZJH P2
    const double dDeg = orientRuleDeg(vP0, vP1, vP0, vP2);  // 20261006 ZJH 取向角
    // 20261006 ZJH 按方式取位置
    switch (e3v3) {
        case Align3v3Mode::MainPosOptimize: {                   // 20261031 ZJH 方式 0：三点质心
            const Vec2 vSum = vP0 + vP1 + vP2;                  // 20261006 ZJH 三点和
            *pPose = Pose{vSum.dX / 3.0, vSum.dY / 3.0, dDeg};  // 20261006 ZJH 方式 0：质心
            return AlignStatus::Ok;                             // 20261006 ZJH 成功
        }
        case Align3v3Mode::MainPos123C1:          // 20261031 ZJH 方式 1：取第 1 点
            *pPose = Pose{vP0.dX, vP0.dY, dDeg};  // 20261006 ZJH 方式 1：P0
            return AlignStatus::Ok;                // 20261006 ZJH 成功
        case Align3v3Mode::MainPos123C2:          // 20261031 ZJH 方式 2：取第 2 点
            *pPose = Pose{vP1.dX, vP1.dY, dDeg};  // 20261006 ZJH 方式 2：P1
            return AlignStatus::Ok;                // 20261006 ZJH 成功
        case Align3v3Mode::MainPos123C3:          // 20261031 ZJH 方式 3：取第 3 点
            *pPose = Pose{vP2.dX, vP2.dY, dDeg};  // 20261006 ZJH 方式 3：P2
            return AlignStatus::Ok;                // 20261006 ZJH 成功
    }
    return AlignStatus::InvalidArgument;  // 20261006 ZJH 越界方式值：BV default 返回 FALSE
}

// 20261006 ZJH 4v4「以角 k 为准」的取向角（权重点 / 方式 4–7 共用）：k=0 𝓗(01‖02)、1 𝓗(01‖13)、2 𝓗(23‖02)、3 𝓗(23‖13)
double offsetCornerAngleDeg(const Vec2& vP0, const Vec2& vP1, const Vec2& vP2, const Vec2& vP3, int nCorner) {
    // 20261006 ZJH 角 0：上边 01 对左边 02
    if (nCorner == 0) {
        return orientRuleDeg(vP0, vP1, vP0, vP2);  // 20261006 ZJH 返回
    }
    // 20261006 ZJH 角 1：上边 01 对右边 13
    if (nCorner == 1) {
        return orientRuleDeg(vP0, vP1, vP1, vP3);  // 20261006 ZJH 返回
    }
    // 20261006 ZJH 角 2：下边 23 对左边 02
    if (nCorner == 2) {
        return orientRuleDeg(vP2, vP3, vP0, vP2);  // 20261006 ZJH 返回
    }
    return orientRuleDeg(vP2, vP3, vP1, vP3);  // 20261006 ZJH 角 3：下边 23 对右边 13
}

// 20261006 ZJH 4v4 补偿用位姿（GetProductPosAngle_4VS4，BAT:27347-28158）
AlignStatus offsetPose4v4(const std::vector<CoordPos>& vecObject, const AlignSolveParam& solve, Pose* pPose) {
    const Vec2 vP0 = vecObject[0].vPos;  // 20261006 ZJH CH0 左上
    const Vec2 vP1 = vecObject[1].vPos;  // 20261006 ZJH CH1 右上
    const Vec2 vP2 = vecObject[2].vPos;  // 20261006 ZJH CH2 左下
    const Vec2 vP3 = vecObject[3].vPos;  // 20261006 ZJH CH3 右下
    const int nMode = static_cast<int>(solve.e4v4);  // 20261006 ZJH 方式整数值
    // 20261006 ZJH 方式 8–11 且权重恰为 1.0（精确比较，BAT:27537）：以圆为基准补偿
    if (nMode >= 8 && nMode <= 11 && solve.dWeight == 1.0) {
        const int nCircle = (solve.nCirclePos >= 0 && solve.nCirclePos <= k4v4CircleMax) ? solve.nCirclePos : 0;  // 20261006 ZJH 越界按 0
        const Vec2 vCircle = vecObject[static_cast<std::size_t>(nCircle)].arrAux[2];                             // 20261006 ZJH 圆心 aux2
        *pPose = Pose{vCircle.dX, vCircle.dY, offsetCornerAngleDeg(vP0, vP1, vP2, vP3, nCircle)};                // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                                                  // 20261006 ZJH 成功
    }
    // 20261006 ZJH 方式 0–3 与权重不为 1 的 8–11：中线交点 + 𝓗(01‖02)（这里没有 BV 求解用位姿那道 mid 相等预检）
    if ((nMode >= 0 && nMode <= 3) || (nMode >= 8 && nMode <= 11)) {
        Vec2 vCenter;  // 20261006 ZJH 中线交点
        // 20261006 ZJH 求交失败：BV 返回 FALSE
        if (!offsetRectCenter(vP0, vP1, vP2, vP3, &vCenter)) {
            return AlignStatus::Singular;  // 20261006 ZJH 求不出
        }
        *pPose = Pose{vCenter.dX, vCenter.dY, orientRuleDeg(vP0, vP1, vP0, vP2)};  // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                    // 20261006 ZJH 成功
    }
    // 20261006 ZJH 方式 4–7：以角 P(mode−4) 为位置、取向按该角（BAT:27909-28141）
    if (nMode >= 4 && nMode <= 7) {
        const int nCorner = nMode - 4;                                                  // 20261006 ZJH 角序号
        const Vec2 vCorner = vecObject[static_cast<std::size_t>(nCorner)].vPos;         // 20261006 ZJH 该角主点
        *pPose = Pose{vCorner.dX, vCorner.dY, offsetCornerAngleDeg(vP0, vP1, vP2, vP3, nCorner)};  // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                          // 20261006 ZJH 成功
    }
    // 20261006 ZJH 方式 12：自选点（补偿用位姿恒按对象表，BAT:28142-28148 用缺省 bTargePoint=FALSE）
    if (nMode == 12) {
        const std::vector<CoordPos> vecHead(vecObject.begin(), vecObject.begin() + 4);  // 20261006 ZJH 一侧恰 4 点
        return customCenterAndAngle(vecHead, solve.posSet, false, pPose);              // 20261006 ZJH 透传
    }
    return AlignStatus::InvalidArgument;  // 20261006 ZJH 越界方式值：BV default 返回 FALSE
}

// 20261006 ZJH 5v5 补偿用位姿（GetProductPosAngle_5VS5，BAT:28160-28936）
AlignStatus offsetPose5v5(const std::vector<CoordPos>& vecObject, const AlignSolveParam& solve, Pose* pPose) {
    const int nMode = static_cast<int>(solve.e5v5);  // 20261006 ZJH 方式整数值
    // 20261006 ZJH 方式 5 自选点（BAT:28920-28929）：BV 缺 break 落进 default 返回 FALSE，但 GetCenterPointAndAngle 成功时
    // 位置与角已写好，补偿的调用方都不看返回值——实际就是按自选点补偿（P2-1 评审勘误 D-112）。只有自选点本身解码失败才失败
    // （BV 那时什么都不写：Mark 旋转中心留 (0,0)、平移角未初始化，由调用方按原规则处理）
    if (nMode == 5) {
        const std::vector<CoordPos> vecHead(vecObject.begin(), vecObject.begin() + k5v5Points);  // 20261006 ZJH 一侧恰 5 点
        return customCenterAndAngle(vecHead, solve.posSet, false, pPose);                       // 20261006 ZJH 按自选点（补偿用位姿恒按对象表）
    }
    // 20261006 ZJH 越界方式值
    if (nMode < 0 || nMode > 4) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH BV default 返回 FALSE
    }
    const bool bCircleBase = (solve.dWeight == 1.0);  // 20261006 ZJH 权重恰为 1.0：以圆相机主点为准（精确比较，BAT:28188）
    int nCircle = solve.nCirclePos;                   // 20261006 ZJH 圆所在位置
    // 20261006 ZJH 权重 = 1：0..3 照用、4 当成 0（K-12 照抄，BAT:28216-28218）、其它失败
    if (bCircleBase) {
        // 20261006 ZJH 圆位置 4：BV 写成 bCH0
        if (nCircle == 4) {
            nCircle = solve.bFix5v5OffsetCirclePos4 ? 4 : 0;  // 20261006 ZJH 修正开关打开才按 4
        } else if (nCircle < 0 || nCircle > 4) {  // 20261031 ZJH 圆位置越出 0 到 4
            return AlignStatus::InvalidArgument;  // 20261006 ZJH BV default 返回 FALSE（BAT:28219-28221）
        }
    } else if (nCircle < 0 || nCircle > 4) {      // 20261031 ZJH 权重不为 1 且圆位置越界
        nCircle = 0;  // 20261006 ZJH 权重不为 1：越界按 0（BAT:28543-28545）
    }
    const std::array<std::size_t, 4> arrIdx = offsetRectIndices(nCircle);  // 20261006 ZJH 其余四点 a b / c d
    const Vec2 vA = vecObject[arrIdx[0]].vPos;  // 20261006 ZJH 左上
    const Vec2 vB = vecObject[arrIdx[1]].vPos;  // 20261006 ZJH 右上
    const Vec2 vC = vecObject[arrIdx[2]].vPos;  // 20261006 ZJH 左下
    const Vec2 vD = vecObject[arrIdx[3]].vPos;  // 20261006 ZJH 右下
    const double dDeg = orientRuleDeg(vA, vB, vA, vC);  // 20261006 ZJH 𝓗(ab ‖ ac)
    // 20261006 ZJH 以圆相机主点为位置
    if (bCircleBase) {
        const Vec2 vCircle = vecObject[static_cast<std::size_t>(nCircle)].vPos;  // 20261006 ZJH 圆相机主点
        *pPose = Pose{vCircle.dX, vCircle.dY, dDeg};                            // 20261006 ZJH 写出
        return AlignStatus::Ok;                                                  // 20261006 ZJH 成功
    }
    Vec2 vCenter;  // 20261006 ZJH 中线交点
    // 20261006 ZJH 求交失败：BV 返回 FALSE
    if (!offsetRectCenter(vA, vB, vC, vD, &vCenter)) {
        return AlignStatus::Singular;  // 20261006 ZJH 求不出
    }
    *pPose = Pose{vCenter.dX, vCenter.dY, dDeg};  // 20261006 ZJH 写出
    return AlignStatus::Ok;                        // 20261006 ZJH 成功
}

// 20261005 ZJH Mark 坐标系旋转（MarkCoordOffsetRotationObjectPlatformPos，BAT:29042-29175）：
//   中心 = 补偿用产品位置（位姿求不出时 BV 的 sc2Vector 缺省构造为 (0,0)，照抄），主点与 4 个辅助点都转
std::vector<CoordPos> markCoordRotate(const std::vector<CoordPos>& vecIn, const AlignLayout& layout, const AlignSolveParam& solve,
                                      int nCount, double dRotDeg) {
    Pose pose;  // 20261005 ZJH 补偿用产品位姿
    // 20261005 ZJH BV 不检查 GetProductPosAngle 的返回值；失败时 vProductPos 保持 (0,0)
    const bool bPoseOk = (offsetProductPose(vecIn, layout, solve, &pose) == AlignStatus::Ok);
    const Vec2 vCenter = bPoseOk ? Vec2{pose.dX, pose.dY} : Vec2{};  // 20261005 ZJH 旋转中心 c_p
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));  // 20261005 ZJH 预留
    // 20261005 ZJH 逐点绕 c_p 转 D
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];                    // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(rotateShiftDeg(src.vPos, dRotDeg, Vec2{}, vCenter));  // 20261005 ZJH 主点：p' = c + R(D)(p − c)
        // 20261005 ZJH 4 个辅助点同样绕 c_p 转
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);                         // 20261005 ZJH 下标
            pos.arrAux[uK] = rotateShiftDeg(src.arrAux[uK], dRotDeg, Vec2{}, vCenter);  // 20261005 ZJH 辅助点
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    return vecOut;  // 20261005 ZJH 返回旋转后的点（角度全 0）
}

// 20261005 ZJH Mark 坐标系平移（MarkCoordOffsetXYObjectPltfmPt，BAT:29178-29329）：
//   在（已旋转的）输入点上重算补偿用产品角 α'，每点沿 α' 平移 R(α')(dx, dy)。位姿求不出 → Singular（BV 角未初始化，【修】）
AlignStatus markCoordShift(const std::vector<CoordPos>& vecIn, const AlignLayout& layout, const AlignSolveParam& solve, int nCount,
                           const Vec2& vShift, std::vector<CoordPos>* pvecOut) {
    Pose pose;  // 20261005 ZJH 补偿用产品位姿（取角 α'）
    const AlignStatus ePose = offsetProductPose(vecIn, layout, solve, &pose);  // 20261006 ZJH 求位姿
    // 20261005 ZJH 位姿求不出：BV 用未初始化的 degProductAngle（UB），本库拒绝
    if (ePose != AlignStatus::Ok) {
        return AlignStatus::Singular;  // 20261005 ZJH 【修】
    }
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));  // 20261005 ZJH 预留
    // 20261005 ZJH 逐点沿 α' 平移
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];                     // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(shiftAlongAngleDeg(src.vPos, pose.dDeg, vShift));  // 20261005 ZJH p'' = p' + R(α')(dx,dy)
        // 20261005 ZJH 4 个辅助点同样平移
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);                          // 20261005 ZJH 下标
            pos.arrAux[uK] = shiftAlongAngleDeg(src.arrAux[uK], pose.dDeg, vShift);     // 20261005 ZJH 辅助点
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    *pvecOut = vecOut;       // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261005 ZJH 平台坐标系旋转（PltfmCoordOffsetRotationObjectPltfmPt，BAT:31486-31555）：绕平台原点转 D，
// 辅助点按 platformOffsetAuxMask 搬（BV 只在 2v2 方式 3/5/6 搬；20261006 ZJH D-120 另搬 4v4 方式 8–11 的 aux2），其余留 0
std::vector<CoordPos> platformCoordRotate(const std::vector<CoordPos>& vecIn, const AlignLayout& layout, const AlignSolveParam& solve,
                                          int nCount, double dRotDeg) {
    const std::array<bool, kAuxPointCount> arrMove = platformOffsetAuxMask(layout, solve);  // 20261006 ZJH 逐个辅助点是否搬
    std::vector<CoordPos> vecOut;                        // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));    // 20261005 ZJH 预留
    // 20261005 ZJH 逐点绕原点转 D
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];        // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(rotateDeg(src.vPos, dRotDeg));   // 20261005 ZJH 主点：p' = R(D)p
        // 20261006 ZJH 4 个辅助点逐个看开关
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);  // 20261005 ZJH 下标
            // 20261006 ZJH 要搬的才绕原点转，否则保持新建点的 0
            if (arrMove[uK]) {
                pos.arrAux[uK] = rotateDeg(src.arrAux[uK], dRotDeg);  // 20261005 ZJH 辅助点
            }
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    return vecOut;  // 20261005 ZJH 返回
}

// 20261005 ZJH 平台坐标系平移（PltfmCoordOffsetXYObjectPltfmPt，BAT:31558-31693）：直接加 (dx, dy)，辅助点规则同上
std::vector<CoordPos> platformCoordShift(const std::vector<CoordPos>& vecIn, const AlignLayout& layout, const AlignSolveParam& solve,
                                         int nCount, const Vec2& vShift) {
    const std::array<bool, kAuxPointCount> arrMove = platformOffsetAuxMask(layout, solve);  // 20261006 ZJH 逐个辅助点是否搬
    std::vector<CoordPos> vecOut;                        // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));    // 20261005 ZJH 预留
    // 20261005 ZJH 逐点平移
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];   // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(src.vPos + vShift);         // 20261005 ZJH 主点：p'' = p' + (dx, dy)
        // 20261006 ZJH 4 个辅助点逐个看开关
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);  // 20261005 ZJH 下标
            // 20261006 ZJH 要搬的才平移，否则保持新建点的 0（类型 2 时 Mark 旋转转好的辅助点在这里按 BV 被清掉）
            if (arrMove[uK]) {
                pos.arrAux[uK] = src.arrAux[uK] + vShift;  // 20261005 ZJH 辅助点
            }
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    return vecOut;  // 20261005 ZJH 返回
}

// 20261006 ZJH 对角补偿类型 3/4（ExecuteCoordinateCompensation 的 eMarkCoordDiagonal / 2 两支，BAT:32788-33005；
// 旋转 MarkCoordDiagonalOffsetRotationObjectPlatformPos BAT:29409-30400、平移 MarkCoordDiagonalOffsetXYObjectPltfmPt BAT:30401-31484）。
// 调用方已保证需要补偿（六分量有非零）。只有 2v2 有定义（见头文件）
AlignStatus diagonalCompensation(const std::vector<CoordPos>& vecHead, const AlignSolveParam& solve, const OffsetCompensationParam& param,
                                 std::vector<CoordPos>* pvecOut) {
    const ProductSizeInfo& size = param.size;  // 20261006 ZJH 产品尺寸
    // 20261006 ZJH 尺寸任一 ≤ 0（含 NaN）：BV 返回 FALSE（BAT:32790-32793）
    if (!(size.dObjectL1 > 0.0) || !(size.dObjectW1 > 0.0) || !(size.dTargetL2 > 0.0) || !(size.dTargetW2 > 0.0)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 尺寸非法
    }
    // 20261006 ZJH 对角模式只收 0/1（BAT:32795-32798）
    if (param.nPositionMode != 0 && param.nPositionMode != 1) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 模式非法
    }
    // 20261006 ZJH 只有 2v2：3v3 X-03、其余点数 BV 输出零点（D-106）
    if (vecHead.size() != 2u) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 点数非法
    }
    const int n2v2 = static_cast<int>(solve.e2v2);  // 20261006 ZJH 2v2 方式整数值
    // 20261006 ZJH 2v2 方式 3/4/5/6：BV 算完后返回 FALSE（BAT:32887-32893、32998-33004），这里先判、结果相同（对位报 −7）
    if (n2v2 >= 3 && n2v2 <= 6) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 方式不允许
    }
    double dRotD = param.cur.dD + param.base.dD;  // 20261006 ZJH D = 当前组 + 基础的角（对角不用基准补偿表）
    // 20261006 ZJH D 取反开关（BAT:32806-32809）
    if (param.flags.bReverseD) {
        dRotD = -dRotD;  // 20261006 ZJH 取反
    }
    double dDiagDeg = 0.0;  // 20261006 ZJH 对角线夹角 θ_diag（不折叠，K-04）
    // 20261006 ZJH 尺寸与模式已校验，这里不会失败
    if (diagonalAngleOffsetDeg(size.dObjectL1, size.dObjectW1, size.dTargetL2, size.dTargetW2, param.nPositionMode, &dDiagDeg) !=
        AlignStatus::Ok) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 兜底
    }
    const double dRotTotal = dDiagDeg + dRotD;                       // 20261006 ZJH 位置旋转角 θ_diag + D
    const Vec2 vP0 = vecHead[0].vPos;                                // 20261006 ZJH 原 P0
    const Vec2 vP1 = vecHead[1].vPos;                                // 20261006 ZJH 原 P1
    const Vec2 vCenter = (vP0 + vP1) * 0.5;                          // 20261006 ZJH 旋转中心 (P0+P1)/2（BAT:29423-29425）
    const Vec2 vRot0 = rotateShiftDeg(vP0, dRotTotal, Vec2{}, vCenter);  // 20261006 ZJH 转后 P0'
    const Vec2 vRot1 = rotateShiftDeg(vP1, dRotTotal, Vec2{}, vCenter);  // 20261006 ZJH 转后 P1'
    const bool bType4 = (param.eCoord == OffsetCoordType::MarkCoordDiagonal2);  // 20261006 ZJH 类型 4
    // 20261006 ZJH 方向参考点：类型 3 用原始点；类型 4 用原始点绕同一中心只转 D（BAT:32936-32941）
    const Vec2 vDir0 = bType4 ? rotateShiftDeg(vP0, dRotD, Vec2{}, vCenter) : vP0;
    const Vec2 vDir1 = bType4 ? rotateShiftDeg(vP1, dRotD, Vec2{}, vCenter) : vP1;  // 20261031 ZJH 类型 4 时 P1 也只转 D
    // 20261006 ZJH 平移量：当前组 + 基础的 XY 经取反、对调（与 composeOffset 同序：先取反后对调）
    const OffsetEntry sum = composeOffset(param.cur, param.base, param.bench, false, param.flags);
    Vec2 vShift{sum.dX, sum.dY};  // 20261006 ZJH (dx, dy)
    // 20261006 ZJH 叠加尺寸差平移（XYOffsetCalculate AB:328-349，运算顺序照抄）
    if (size.bOffsetXYEnable) {
        const double dLeft = size.dF1;                                  // 20261006 ZJH 左边距
        const double dRight = size.dTargetL2 - size.dObjectL1 - size.dF1;  // 20261006 ZJH 右边距
        const double dTop = size.dF2;                                   // 20261006 ZJH 上边距
        const double dBottom = size.dTargetW2 - size.dObjectW1 - size.dF2;  // 20261006 ZJH 下边距
        vShift = vShift + Vec2{(dRight - dLeft) * 0.5, (dBottom - dTop) * 0.5};  // 20261006 ZJH 加上居中差
    }
    // 20261006 ZJH 对象对角线角 γ = SN90(∠)（AngleDiagonalCalculate AB:352-383，这里的 SN90 结果是被使用的）
    const double dHalfL = 0.5 * size.dObjectL1;  // 20261006 ZJH L1/2
    const double dHalfW = 0.5 * size.dObjectW1;  // 20261006 ZJH W1/2
    const Vec2 vDiagA = (param.nPositionMode == 0) ? Vec2{-dHalfL, -dHalfW} : Vec2{dHalfL, -dHalfW};  // 20261006 ZJH 对角线起点
    const Vec2 vDiagB = (param.nPositionMode == 0) ? Vec2{dHalfL, dHalfW} : Vec2{-dHalfL, dHalfW};    // 20261006 ZJH 对角线终点
    const double dGammaDeg = signedNormMod180Deg(lineAngleDeg(vDiagA, vDiagB));                       // 20261006 ZJH γ
    // 20261006 ZJH 平移方向 β = SN90(∠(Q0→Q1)) − γ（BAT:30427、30964）
    const double dBetaDeg = signedNormMod180Deg(lineAngleDeg(vDir0, vDir1)) - dGammaDeg;
    std::vector<CoordPos> vecOut;  // 20261006 ZJH 输出：只有主点，辅助点与角度为 0（BV 新建点只写 XY）
    vecOut.push_back(makeZeroAnglePos(shiftAlongAngleDeg(vRot0, dBetaDeg, vShift)));  // 20261006 ZJH P0'' = P0' + R(β)(dx,dy)
    vecOut.push_back(makeZeroAnglePos(shiftAlongAngleDeg(vRot1, dBetaDeg, vShift)));  // 20261006 ZJH P1''
    *pvecOut = vecOut;       // 20261006 ZJH 写出
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿号
// ---------------------------------------------------------------------------

int plcCodeToIndex(int nPlcCode) {
    return nPlcCode - 1;  // 20261005 ZJH 1 起编号转 0 起，PLC 写 0 得 −1
}

// 20261031 ZJH 设当前补偿号：负 1 按规则决定粘滞或接受，其余越界一律拒收保持旧号
bool setCurOffsetIndex(int nNew, int nGroupCount, int* pnCur, MinusOneOffsetIndexRule eRule) {
    // 20261005 ZJH 输出指针校验
    if (pnCur == nullptr) {
        return false;  // 20261005 ZJH 无处可写
    }
    // 20261005 ZJH −1（PLC 写 0）：BV 因 int 与 size_t 比较而拒收（缺省【兼】）；修正开关按规格文字接受为零补偿
    if (nNew == -1) {
        // 20261005 ZJH 缺省复现 BV：拒收，号保持上一次的值
        if (eRule == MinusOneOffsetIndexRule::BvSizeTCompare) {
            return false;  // 20261005 ZJH 粘滞
        }
        *pnCur = -1;   // 20261005 ZJH 修正开关：接受 −1，offsetEntryAt(−1) 取零补偿
        return true;   // 20261005 ZJH 已接受
    }
    // 20261005 ZJH 其余负数与 ≥ 组数：拒收（AP:4364、4437）。组数 ≤ 0 时 BV 的 size()−1 下溢成 SIZE_MAX、任何号都接受，
    // 之后 .at() 越界抛异常——本库按 10 §4.1 第 1 条一律拒收（【修】）
    if (nNew < 0 || nNew >= nGroupCount) {
        return false;  // 20261005 ZJH 粘滞
    }
    *pnCur = nNew;  // 20261005 ZJH 接受新号
    return true;    // 20261005 ZJH 已接受
}

// 20261031 ZJH 设当前目标固定补偿号：只收组内有效号，其余保持旧号
bool setCurTarFixOffsetIndex(int nNew, int nGroupCount, int* pnCur) {
    // 20261005 ZJH 输出指针校验
    if (pnCur == nullptr) {
        return false;  // 20261005 ZJH 无处可写
    }
    // 20261005 ZJH 只收 [0, 组数)：PLC 写 0（−1）与越界都拒收、保持旧号（AP:4378-4387）
    if (nNew < 0 || nNew >= nGroupCount) {
        return false;  // 20261005 ZJH 粘滞
    }
    *pnCur = nNew;  // 20261005 ZJH 接受新号
    return true;    // 20261005 ZJH 已接受
}

// 20261031 ZJH 按号取补偿组，越界时给零补偿
OffsetEntry offsetEntryAt(const std::vector<OffsetEntry>& vecGroups, int nIndex) {
    // 20261005 ZJH 号越界（含 −1）：BV 返回缺省构造的零补偿（AP:4346-4356）
    if (nIndex < 0 || static_cast<std::size_t>(nIndex) >= vecGroups.size()) {
        return OffsetEntry{};  // 20261005 ZJH 零补偿
    }
    return vecGroups[static_cast<std::size_t>(nIndex)];  // 20261005 ZJH 返回该组
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 合成
// ---------------------------------------------------------------------------

bool isOffsetCompensationNeeded(const OffsetEntry& cur, const OffsetEntry& base) {
    // 20261005 ZJH 六个分量任一 |·| > 1e-6（严格大于，等于 1e-6 不算）
    return std::fabs(base.dX) > kOffsetApplyEps || std::fabs(base.dY) > kOffsetApplyEps || std::fabs(base.dD) > kOffsetApplyEps ||
           std::fabs(cur.dX) > kOffsetApplyEps || std::fabs(cur.dY) > kOffsetApplyEps || std::fabs(cur.dD) > kOffsetApplyEps;
}

// 20261031 ZJH 合成实际要用的补偿量：先取和，再逐轴取反，最后 XY 对调
OffsetEntry composeOffset(const OffsetEntry& cur, const OffsetEntry& base, const OffsetEntry& bench, bool bUseBench,
                          const OffsetDirectionFlags& flags) {
    // 20261005 ZJH ① 取和：内部基准用基准补偿组，否则 当前组 + 基础补偿
    OffsetEntry sum = bUseBench ? bench : OffsetEntry{cur.dX + base.dX, cur.dY + base.dY, cur.dD + base.dD};
    // 20261005 ZJH ② 逐轴取反（先取反）
    if (flags.bReverseX) {
        sum.dX = -sum.dX;  // 20261005 ZJH X 取反
    }
    // 20261005 ZJH Y 取反
    if (flags.bReverseY) {
        sum.dY = -sum.dY;  // 20261005 ZJH Y 取反
    }
    // 20261005 ZJH D 取反
    if (flags.bReverseD) {
        sum.dD = -sum.dD;  // 20261005 ZJH D 取反
    }
    // 20261005 ZJH ③ X/Y 对调（后对调）
    if (flags.bSwapXY) {
        const double dTmp = sum.dX;  // 20261005 ZJH 暂存 X
        sum.dX = sum.dY;             // 20261005 ZJH X ← Y
        sum.dY = dTmp;               // 20261005 ZJH Y ← 原 X
    }
    return sum;  // 20261005 ZJH 返回合成后的补偿
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿用的产品位姿（K-03：独立实现，不调用 AlignSolve 的 alignProductPose）
// ---------------------------------------------------------------------------

AlignStatus offsetProductPose(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, const AlignSolveParam& param, Pose* pPose) {
    // 20261005 ZJH 输出指针校验
    if (pPose == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nPairs = alignPairCount(layout);  // 20261005 ZJH 每侧点数
    // 20261005 ZJH 形态无效（GetProductPosAngle 的 switch default）
    if (nPairs <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 点数不足
    if (vecObject.size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261005 ZJH 1v1：(P0, 0)（BAT:26957-26969）
    if (nPairs == 1) {
        *pPose = Pose{vecObject[0].vPos.dX, vecObject[0].vPos.dY, 0.0};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                           // 20261005 ZJH 成功
    }
    // 20261006 ZJH 2v2
    if (nPairs == 2) {
        return offsetPose2v2(vecObject, param.e2v2, pPose);  // 20261006 ZJH 透传
    }
    // 20261006 ZJH 3v3
    if (nPairs == 3) {
        return offsetPose3v3(vecObject, param.e3v3, pPose);  // 20261006 ZJH 透传
    }
    // 20261006 ZJH 4v4
    if (nPairs == 4) {
        return offsetPose4v4(vecObject, param, pPose);  // 20261006 ZJH 透传
    }
    return offsetPose5v5(vecObject, param, pPose);  // 20261006 ZJH 5v5
}

// 20261031 ZJH 只给 2v2 方式的简化重载，其余方式取缺省
AlignStatus offsetProductPose(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose) {
    AlignSolveParam param;  // 20261006 ZJH 其余方式取缺省
    param.e2v2 = e2v2;      // 20261006 ZJH 只设 2v2 方式
    return offsetProductPose(vecObject, layout, param, pPose);  // 20261006 ZJH 委托完整重载
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿应用
// ---------------------------------------------------------------------------

AlignStatus applyOffsetCompensation(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, const AlignSolveParam& solve,
                                    const OffsetCompensationParam& param, std::vector<CoordPos>* pvecOut, bool* pbApplied) {
    // 20261005 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nCount = alignPairCount(layout);  // 20261005 ZJH 参与补偿的对象点数（分离时 N/2）
    // 20261005 ZJH 形态无效
    if (nCount <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 对象点不够：BV .at() 会抛异常
    if (vecObject.size() < static_cast<std::size_t>(nCount)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261005 ZJH 原样输出用的前 nCount 个点（不补偿时角度保留）
    const std::vector<CoordPos> vecHead(vecObject.begin(), vecObject.begin() + nCount);
    // 20261005 ZJH 分支一：内部基准对位——不看坐标系类型，基准补偿任一分量非 0（精确比较）才按 Mark 坐标系补
    if (param.bInnerAlignBench) {
        const bool bBenchNonZero = (param.bench.dD != 0.0) || (param.bench.dX != 0.0) || (param.bench.dY != 0.0);  // 20261005 ZJH BAT:34287
        // 20261005 ZJH 基准补偿全 0：不补
        if (!bBenchNonZero) {
            *pvecOut = vecHead;  // 20261005 ZJH 原样
            // 20261005 ZJH 告知调用方没有补偿
            if (pbApplied != nullptr) {
                *pbApplied = false;  // 20261005 ZJH 未补偿
            }
            return AlignStatus::Ok;  // 20261005 ZJH 成功
        }
        const OffsetEntry benchSum = composeOffset(param.cur, param.base, param.bench, true, param.flags);  // 20261005 ZJH 基准量取反 / 对调
        const std::vector<CoordPos> vecRot = markCoordRotate(vecHead, layout, solve, nCount, benchSum.dD);   // 20261005 ZJH Mark 旋转
        std::vector<CoordPos> vecOut;  // 20261005 ZJH 平移结果
        // 20261005 ZJH Mark 平移（位姿求不出时失败）
        const AlignStatus eShift = markCoordShift(vecRot, layout, solve, nCount, Vec2{benchSum.dX, benchSum.dY}, &vecOut);
        // 20261005 ZJH 平移失败整体失败
        if (eShift != AlignStatus::Ok) {
            return eShift;  // 20261005 ZJH 透传
        }
        *pvecOut = vecOut;  // 20261005 ZJH 写出
        // 20261005 ZJH 告知调用方做了补偿
        if (pbApplied != nullptr) {
            *pbApplied = true;  // 20261005 ZJH 已补偿
        }
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    // 20261005 ZJH 分支二：常规对位。先判要不要补——六分量都 ≤ 1e-6 时 BV 根本不调总控，类型非法也不报错（BAT:34250-34262）
    if (!isOffsetCompensationNeeded(param.cur, param.base)) {
        *pvecOut = vecHead;  // 20261005 ZJH 原样（角度保留）
        // 20261005 ZJH 告知调用方没有补偿
        if (pbApplied != nullptr) {
            *pbApplied = false;  // 20261005 ZJH 未补偿
        }
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    const int nCoord = static_cast<int>(param.eCoord);  // 20261005 ZJH 类型整数值
    // 20261005 ZJH 0..4 之外的值：总控 default 返回 FALSE（对位报 −7）
    if (nCoord < 0 || nCoord > 4) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 类型非法
    }
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    // 20261006 ZJH 对角类型 3/4
    if (nCoord == 3 || nCoord == 4) {
        const AlignStatus eDiag = diagonalCompensation(vecHead, solve, param, &vecOut);  // 20261006 ZJH 对角补偿
        // 20261006 ZJH 失败（尺寸 / 模式 / 点数 / 2v2 方式不允许）：对位报 −7
        if (eDiag != AlignStatus::Ok) {
            return eDiag;  // 20261006 ZJH 透传
        }
    } else {               // 20261031 ZJH 类型 0、1、2
        const OffsetEntry sum = composeOffset(param.cur, param.base, param.bench, false, param.flags);  // 20261005 ZJH 当前组 + 基础，取反后对调
        const Vec2 vShift{sum.dX, sum.dY};  // 20261005 ZJH 平移量 (dx, dy)
        // 20261005 ZJH 类型 1：平台坐标系——绕原点转、直接平移
        if (param.eCoord == OffsetCoordType::PlatformCoord) {
            const std::vector<CoordPos> vecRot = platformCoordRotate(vecHead, layout, solve, nCount, sum.dD);  // 20261005 ZJH 旋转
            vecOut = platformCoordShift(vecRot, layout, solve, nCount, vShift);                               // 20261005 ZJH 平移
        } else {  // 20261031 ZJH 类型 0 或 2
            // 20261005 ZJH 类型 0 与 2 都先做 Mark 坐标系旋转
            const std::vector<CoordPos> vecRot = markCoordRotate(vecHead, layout, solve, nCount, sum.dD);
            // 20261005 ZJH 类型 0：Mark 坐标系平移（沿转后产品角）
            if (param.eCoord == OffsetCoordType::MarkCoord) {
                const AlignStatus eShift = markCoordShift(vecRot, layout, solve, nCount, vShift, &vecOut);  // 20261005 ZJH 平移
                // 20261005 ZJH 位姿求不出：失败
                if (eShift != AlignStatus::Ok) {
                    return eShift;  // 20261005 ZJH 透传
                }
            } else {                // 20261031 ZJH 类型 2
                vecOut = platformCoordShift(vecRot, layout, solve, nCount, vShift);  // 20261005 ZJH 类型 2：平台坐标系平移
            }
        }
    }
    *pvecOut = vecOut;  // 20261005 ZJH 写出
    // 20261005 ZJH 告知调用方做了补偿
    if (pbApplied != nullptr) {
        *pbApplied = true;  // 20261005 ZJH 已补偿
    }
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 只给 2v2 方式的补偿重载，其余求解方式取缺省
AlignStatus applyOffsetCompensation(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, Align2v2Mode e2v2,
                                    const OffsetCompensationParam& param, std::vector<CoordPos>* pvecOut, bool* pbApplied) {
    AlignSolveParam solve;  // 20261006 ZJH 其余方式取缺省
    solve.e2v2 = e2v2;      // 20261006 ZJH 只设 2v2 方式
    return applyOffsetCompensation(vecObject, layout, solve, param, pvecOut, pbApplied);  // 20261006 ZJH 委托完整重载
}

// 20261031 ZJH 配置期核补偿坐标系类型与点数是否搭得上
AlignStatus validateOffsetCoordConfig(OffsetCoordType eCoord, const AlignLayout& layout) {
    const int nCoord = static_cast<int>(eCoord);  // 20261005 ZJH 类型整数值
    // 20261005 ZJH 0/1/2：任意点数都有定义
    if (nCoord >= 0 && nCoord <= 2) {
        return AlignStatus::Ok;  // 20261005 ZJH 合法
    }
    // 20261005 ZJH 对角类型 3/4
    if (nCoord == 3 || nCoord == 4) {
        // 20261006 ZJH 只有 2v2 有定义：3v3 X-03、其余点数 D-106，配置期拒绝
        if (alignPairCount(layout) != 2) {
            return AlignStatus::InvalidArgument;  // 20261005 ZJH 拒绝该组合
        }
        return AlignStatus::Ok;  // 20261006 ZJH 2v2：合法（尺寸 / 模式 / 2v2 方式在补偿时校验）
    }
    return AlignStatus::InvalidArgument;  // 20261005 ZJH 未知类型
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 对角夹角
// ---------------------------------------------------------------------------

AlignStatus diagonalAngleOffsetDeg(double dObjectL1, double dObjectW1, double dTargetL2, double dTargetW2, int nPosMode,
                                   double* pdOut) {
    // 20261005 ZJH 输出指针校验
    if (pdOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 模式只收 0/1（AB:288-291）
    if (nPosMode != 0 && nPosMode != 1) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 模式非法
    }
    // 20261005 ZJH 尺寸必须为正（AB:293-296）；NaN 也拒绝
    if (!(dObjectL1 > 0.0) || !(dObjectW1 > 0.0) || !(dTargetL2 > 0.0) || !(dTargetW2 > 0.0)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 尺寸非法
    }
    // 20261005 ZJH 模式 0 对角线方向 (L, W)，模式 1 方向 (−L, W)（终点减起点）
    const double dSignX = (nPosMode == 0) ? 1.0 : -1.0;          // 20261005 ZJH X 方向号
    const Vec2 vObjDir{dSignX * dObjectL1, dObjectW1};           // 20261005 ZJH 对象对角线方向
    const Vec2 vTarDir{dSignX * dTargetL2, dTargetW2};           // 20261005 ZJH 目标对角线方向
    // 20261005 ZJH sfAngleLine2Line 之后 BV 调了 SignedNormMod180() 却丢弃返回值（K-04）：这里同样不折叠
    *pdOut = angleBetweenDeg(vObjDir, vTarDir);
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 目标补偿
// ---------------------------------------------------------------------------

std::vector<CoordPos> applyTargetOffsetToTargets(const std::vector<CoordPos>& vecTarget, bool bEnable, bool bInnerAlignBench,
                                                 double dOffsetX, double dOffsetY) {
    std::vector<CoordPos> vecOut = vecTarget;  // 20261005 ZJH 拷一份
    // 20261005 ZJH 未启用、内部基准、或补偿精确为 0：原样（BAT:33778-33781）
    if (!bEnable || bInnerAlignBench || (dOffsetX == 0.0 && dOffsetY == 0.0)) {
        return vecOut;  // 20261005 ZJH 原样
    }
    const Vec2 vShift{-dOffsetX, -dOffsetY};  // 20261005 ZJH CCoordPos::Offset(−dx, −dy)
    // 20261005 ZJH 全部目标点平移
    for (CoordPos& pos : vecOut) {
        pos.vPos = pos.vPos + vShift;  // 20261005 ZJH 主点
        // 20261005 ZJH 4 个辅助点同样平移（Offset 遍历全部辅助点）
        for (Vec2& vAux : pos.arrAux) {
            vAux = vAux + vShift;  // 20261005 ZJH 辅助点
        }
    }
    return vecOut;  // 20261005 ZJH 返回
}

// 20261031 ZJH 把目标补偿叠到对位增量上，按开关决定是否随轴向取反
Pose addTargetOffsetToDelta(const Pose& poseDelta, double dOffsetX, double dOffsetY, TargetOffsetSign eSign, const AxisSign& sign) {
    double dAddX = dOffsetX;  // 20261005 ZJH 实际叠加的 X
    double dAddY = dOffsetY;  // 20261005 ZJH 实际叠加的 Y
    // 20261005 ZJH FACO / FALG：按平台 X/Y 坐标类型取反（XVA:34721-34727、55552-55558），不做 XDPY 翻 Y
    if (eSign == TargetOffsetSign::AxisSigned) {
        dAddX = (sign.nX < 0) ? -dOffsetX : dOffsetX;  // 20261005 ZJH X 轴反向则取负
        dAddY = (sign.nY < 0) ? -dOffsetY : dOffsetY;  // 20261005 ZJH Y 轴反向则取负
    }
    return Pose{poseDelta.dX + dAddX, poseDelta.dY + dAddY, poseDelta.dDeg};  // 20261005 ZJH 角度不动
}

// 20261031 ZJH 把目标补偿叠到下发的绝对轴位上，按轴向取反，XDPY 类再翻 Y
Axis3 addTargetOffsetToAbsolute(const Axis3& axisAbs, double dOffsetX, double dOffsetY, const AxisSign& sign, PlatformType eType) {
    const double dAddX = (sign.nX < 0) ? -dOffsetX : dOffsetX;  // 20261005 ZJH X 轴反向则取负（XVA:63849-63852）
    double dAddY = (sign.nY < 0) ? -dOffsetY : dOffsetY;  // 20261005 ZJH Y 轴反向则取负
    // 20261005 ZJH XDPY / XDPY1 的输出 Y 再翻一次（XVA:63855-63858）
    if (eType == PlatformType::XDPY || eType == PlatformType::XDPY1) {
        dAddY = -dAddY;  // 20261005 ZJH 翻 Y
    }
    return Axis3{axisAbs.dX + dAddX, axisAbs.dY + dAddY, axisAbs.dD};  // 20261005 ZJH 角度不动
}

}  // namespace quartz::align
