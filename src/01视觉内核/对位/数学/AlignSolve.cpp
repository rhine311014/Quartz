// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位求解的实现（接口说明见 AlignSolve.h）
#include "AlignSolve.h"
#include "AlignAngle.h"  // signedNormDeg、signedNormMod180Deg、rotateDeg、lineAngleDeg、cross、dot、length
#include <cmath>         // std::fabs
#include <cstddef>       // std::size_t

namespace quartz::align {

namespace {

inline constexpr double kParallelSinEps = 1e-12;  // 20261005 ZJH 两线平行判据：|sin 夹角| ≤ 此值视为平行（BV 判据在二进制里，推断值）
inline constexpr double kRestructHorizontalDeg = 45.0;  // 20261005 ZJH 2v2 重构判公共边水平：|SN90(∠(P0→P1))| < 45°（BAT:20090-20092）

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

AlignStatus alignProductPose(const std::vector<CoordPos>& vecPoints, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose) {
    // 20261005 ZJH 输出指针校验
    if (pPose == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nPairs = alignPairCount(layout);  // 20261005 ZJH 每侧点数
    // 20261005 ZJH 形态无效：BV 分派 default 返回 FALSE
    if (nPairs <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 3v3 及以上的位姿（弧度平均、自选点等）归 P2
    if (nPairs >= 3) {
        return AlignStatus::NotSupported;  // 20261005 ZJH P2
    }
    // 20261005 ZJH 点数不足：BV 用 .at() 会抛异常，本库先校验
    if (vecPoints.size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261005 ZJH 1v1：位置取 P0，角度恒 0（BAT:38580-38592「暂时认为产品角度是 0°」）
    if (nPairs == 1) {
        *pPose = Pose{vecPoints[0].vPos.dX, vecPoints[0].vPos.dY, 0.0};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                           // 20261005 ZJH 成功
    }
    // 20261005 ZJH 以下为 2v2（BAT:38594-38770），先校验方式值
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

AlignStatus restructPoints(std::vector<CoordPos>* pvecPoints, const AlignLayout& layout, const AlignSolveParam& param) {
    // 20261005 ZJH 输出指针校验
    if (pvecPoints == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 不需要重构：BV 不调重构函数，点原样
    if (!isRestructRequired(layout, param)) {
        return AlignStatus::Ok;  // 20261005 ZJH 无事可做
    }
    // 20261005 ZJH 4v4 / 5v5 的重构归 P2
    if (alignPairCount(layout) != 2) {
        return AlignStatus::NotSupported;  // 20261005 ZJH P2
    }
    // 20261005 ZJH 2v2 至少要两个点（BV .at() 会抛异常，本库先校验）
    if (pvecPoints->size() < 2u) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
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
    const bool bNew1 = restructCorner(vL0a, vL0b, pos1.arrAux[uSide], pos1.vPos, param.e2v2, &vNew1);
    // 20261005 ZJH 交点求得才覆盖 P0（只改位置，BAT:20170-20175）
    if (bNew0) {
        pos0.vPos = vNew0;  // 20261005 ZJH P0 ← L0 ∩ L1
    }
    // 20261005 ZJH 交点求得才覆盖 P1（BAT:20178-20183）
    if (bNew1) {
        pos1.vPos = vNew1;  // 20261005 ZJH P1 ← L0 ∩ L2
    }
    return AlignStatus::Ok;  // 20261005 ZJH BV 2v2 重构恒返回 TRUE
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
        } else {
            // 20261005 ZJH 内部基准：无论何种移动类型都清零（BAT:41371-41394，前一个 if 冗余照抄）
            dProductDeg = 0.0;                // 20261005 ZJH 清零
            dPlatformDeg = 0.0;               // 20261005 ZJH θ = 0
            vPlatformXY = vTar - vObj;        // 20261005 ZJH XY = T − O
        }
    } else if (isXyClassPlatform(eType)) {
        // 20261005 ZJH XY / X / Y：没有 D 轴，θ 只记账
        if (bMoveXyOnly) {
            dProductDeg = 0.0;  // 20261005 ZJH K-06 清零
        }
        dPlatformDeg = dProductDeg;   // 20261005 ZJH θ 照填 Δθp
        vPlatformXY = vTar - vObj;    // 20261005 ZJH XY = T − O
    } else {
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
// 20261005 ZJH 求解入口
// ---------------------------------------------------------------------------

AlignStatus solveAlign(const std::vector<CoordPos>& vecObject, const std::vector<CoordPos>& vecTarget, const AlignLayout& layout,
                       const AlignSolveParam& param, PlatformType eType, bool bInnerAlignBench, AlignSolveResult* pResult) {
    // 20261005 ZJH 输出指针校验
    if (pResult == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH P1 只接 XYD；XYPD 的两次求解（S-SOL-07）、XY 类、UVW 都归 P6
    if (eType != PlatformType::XYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台不支持
    }
    const SolveBranch eBranch = selectSolveBranch(layout, param);  // 20261005 ZJH 选分支
    // 20261005 ZJH 形态无效：BV GetAlginOffset 里位姿函数全部 FALSE（不检查）→ 本库直接拒绝
    if (eBranch == SolveBranch::Invalid) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 最优化 / 权重分支（P2）
    if (eBranch != SolveBranch::Geometry) {
        return AlignStatus::NotSupported;  // 20261005 ZJH P2
    }
    Pose poseObject;  // 20261005 ZJH 对象位姿
    Pose poseTarget;  // 20261005 ZJH 目标位姿
    // 20261005 ZJH 对象位姿（BV 不查返回值；求不出时角度是未初始化值——本库拒绝，【修】）
    const AlignStatus eObj = alignProductPose(vecObject, layout, param.e2v2, &poseObject);
    // 20261005 ZJH 对象位姿失败即整体失败
    if (eObj != AlignStatus::Ok) {
        return eObj;  // 20261005 ZJH 透传原因（3v3+ 在此返回 NotSupported）
    }
    // 20261005 ZJH 目标位姿（同上）
    const AlignStatus eTar = alignProductPose(vecTarget, layout, param.e2v2, &poseTarget);
    // 20261005 ZJH 目标位姿失败即整体失败
    if (eTar != AlignStatus::Ok) {
        return eTar;  // 20261005 ZJH 透传原因
    }
    AlignSolveResult result;          // 20261005 ZJH 局部结果，全部成功才写出
    result.poseObject = poseObject;   // 20261005 ZJH 记下对象位姿（界面显示）
    result.poseTarget = poseTarget;   // 20261005 ZJH 记下目标位姿（垂直模式修正前，与 BV m_TargetBasePos 一致）
    // 20261005 ZJH 几何法
    const AlignStatus eGeo =
        solveGeometry(poseObject, poseTarget, param, eType, bInnerAlignBench, &result.poseProduct, &result.posePlatform);
    // 20261005 ZJH 几何法只在输出空时失败，这里兜底透传
    if (eGeo != AlignStatus::Ok) {
        return eGeo;  // 20261005 ZJH 透传
    }
    *pResult = result;       // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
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
