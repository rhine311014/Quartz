// 20261005 ZJH BetterVision 对位复刻 P1-1：平台标定数学的实现（接口说明见 AlignCalib.h）
#include "AlignCalib.h"
#include "AlignAngle.h"       // rotateDeg / degToRad / radToDeg / angleBetweenDeg / signedNormDeg / lineAngleDeg / distance / cross
#include "AlignHomography.h"  // fitHomography / projectH / sanitizeHomographyDof
#include <algorithm>          // std::max_element / std::min_element / std::max / std::min
#include <array>              // std::array：九宫格符号表
#include <cfloat>             // DBL_EPSILON：直线驱动臂长判据（与 BV 同一常量）
#include <cmath>              // std::sin / std::cos / std::tan / std::asin / std::atan / std::fabs / std::isfinite / std::sqrt / std::atan2
#include <cstddef>            // std::size_t

namespace quartz::align {

namespace {

inline constexpr double kMinRotateDet = 1e-12;  // 20261005 ZJH (R−I) 行列式 2(1−cosθ) 的下限，θ≈0 时不可逆
inline constexpr double kMaxRefineDeg = 180.0;  // 20261005 ZJH 求精角上界（不含）：θr ≥ 180° 时 |sinθr| 分母为 0 或方向反（K-15）
inline constexpr double kMinRefineSin = 1e-9;   // 20261005 ZJH 求精分母 |sinθr| 的下限：sin(π) 在双精度下是 1.22e-16 而不是 0，必须用阈值判

// 20261005 ZJH 求精角是否可用：有限、0 < θr < 180° 且 |sinθr| > 1e-9（02 §2.3.7 的分母 2|sinθr| 远离 0）。
// BV 不检查：θr = 180° 时分母约 2.4e-16，B 被写成 1e12 量级的垃圾值；θr ∈ (180°, 360°) 时 |sin| 让 g 方向反（同负角）
bool isRefineAngleUsable(double dRefineDeg) {
    // 20261005 ZJH 非有限或不在 (0, 180) 内：拒绝（比较写成「不满足合法条件」，NaN 也落进来）
    if (!std::isfinite(dRefineDeg) || !(dRefineDeg > 0.0 && dRefineDeg < kMaxRefineDeg)) {
        return false;  // 20261005 ZJH 角度非法
    }
    return std::fabs(std::sin(degToRad(dRefineDeg))) > kMinRefineSin;  // 20261005 ZJH 返回分母是否足够大（排除贴近 0 / 180 的角）
}

// 20261005 ZJH 九宫格平台位移的符号表（BAT:5835-5853）：(0,0)(+,+)(+,0)(+,−)(0,−)(−,−)(−,0)(−,+)(0,+)
inline constexpr std::array<std::array<int, 2>, kCalibFitPointCount> kNineGridSign = {{
    {0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1},  // 20261031 ZJH 依次是基准点与周围八格
}};

// 20261005 ZJH 乘轴符号：BV 只认「eDirectNegative → 取负」，所以符号 <0 取负、其余原样
double applySign(double dValue, int nSign) {
    return (nSign < 0) ? -dValue : dValue;  // 20261005 ZJH 负号取反，其余不变
}

// 20261005 ZJH 标定方向取反（K-08：只作用于走位）
void applyChangeFlags(const CalibMoveOption& opt, double* pdX, double* pdY, double* pdD) {
    // 20261005 ZJH X 取反开关
    if (opt.bChangeX) {
        *pdX = -*pdX;  // 20261005 ZJH X 走位反向
    }
    // 20261005 ZJH Y 取反开关
    if (opt.bChangeY) {
        *pdY = -*pdY;  // 20261005 ZJH Y 走位反向
    }
    // 20261005 ZJH D 取反开关
    if (opt.bChangeD) {
        *pdD = -*pdD;  // 20261005 ZJH D 走位反向
    }
}

// 20261005 ZJH 轴位相减（相对量差分用）
Axis3 axisMinus(const Axis3& a, const Axis3& b) {
    return Axis3{a.dX - b.dX, a.dY - b.dY, a.dD - b.dD};  // 20261005 ZJH 逐轴差
}

// 20261005 ZJH 一组值的极差（max − min），输出最大最小值；空集合返回 0
double rangeOf(const double* pBegin, const double* pEnd, double* pdMax, double* pdMin) {
    // 20261005 ZJH 空集合没有极差
    if (pBegin == pEnd) {
        *pdMax = 0.0;  // 20261005 ZJH 最大值置 0
        *pdMin = 0.0;  // 20261005 ZJH 最小值置 0
        return 0.0;    // 20261005 ZJH 极差 0
    }
    *pdMax = *std::max_element(pBegin, pEnd);  // 20261005 ZJH 最大值
    *pdMin = *std::min_element(pBegin, pEnd);  // 20261005 ZJH 最小值
    return *pdMax - *pdMin;                    // 20261005 ZJH 返回极差
}

// 20261005 ZJH 三点外接圆心（DCR:10-30 tfGet3PointCenter 的克莱姆法则，g==0 时失败）
bool circumCenter(const Vec2& p1, const Vec2& p2, const Vec2& p3, Vec2* pCenter) {
    const double dA = 2.0 * (p2.dX - p1.dX);  // 20261005 ZJH 第一条中垂线方程 x 系数
    const double dB = 2.0 * (p2.dY - p1.dY);  // 20261005 ZJH 第一条中垂线方程 y 系数
    const double dC = p2.dX * p2.dX + p2.dY * p2.dY - p1.dX * p1.dX - p1.dY * p1.dY;  // 20261005 ZJH 第一条常数项
    const double dD = 2.0 * (p3.dX - p2.dX);  // 20261005 ZJH 第二条中垂线方程 x 系数
    const double dE = 2.0 * (p3.dY - p2.dY);  // 20261005 ZJH 第二条中垂线方程 y 系数
    const double dF = p3.dX * p3.dX + p3.dY * p3.dY - p2.dX * p2.dX - p2.dY * p2.dY;  // 20261005 ZJH 第二条常数项
    const double dG = dB * dD - dE * dA;  // 20261005 ZJH 克莱姆分母
    // 20261005 ZJH 三点共线（含重合）时分母为 0，BV 返回 false 跳过该项检查
    if (dG == 0.0) {
        return false;  // 20261005 ZJH 无外接圆
    }
    *pCenter = Vec2{(dB * dF - dE * dC) / dG, (dD * dC - dA * dF) / dG};  // 20261005 ZJH 圆心
    return true;  // 20261005 ZJH 求得圆心
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 参数
// ---------------------------------------------------------------------------

// 20261005 ZJH 标定参数合法性
AlignStatus validateCalibParam(const CalibParam& param) {
    // 20261005 ZJH 步长三项与求精角：必须有限且非负（方向由算法决定，DKC:8171-9663 界面只收非负）
    const double arrNonNeg[] = {param.poseStep.dX, param.poseStep.dY, param.poseStep.dDeg, param.dRefineMoveDeg};
    // 20261005 ZJH 逐项检查
    for (const double dV : arrNonNeg) {
        // 20261005 ZJH NaN 也落进这里（比较为假）
        if (!(std::isfinite(dV) && dV >= 0.0)) {
            return AlignStatus::InvalidArgument;  // 20261005 ZJH 负数或非有限
        }
    }
    // 20261005 ZJH 求精角另有上界：≥ 180° 时求精分母 2|sinθr| 为 0 或方向反（K-15），BV 不拦、会写出垃圾 B（【修】）。
    // 0 仍合法（数据层只收非负；真要求精时 generateRefineMovePositions / refineBenchMark 会拒 0）
    if (!(param.dRefineMoveDeg < kMaxRefineDeg)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 求精角过大
    }
    // 20261005 ZJH 求精次数与搜索延时：非负整数
    if (param.nRefineTimes < 0 || param.nSearchDelayMs < 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 负整数
    }
    return AlignStatus::Ok;  // 20261005 ZJH 合法
}

// 20261005 ZJH P1 支持性检查
AlignStatus checkCalibParamP1Support(const CalibParam& param) {
    // 20261005 ZJH 畸变校正启用：BV 的 scImageWarp 模型闭源（02 Q4），P1 不做（QZ-12）
    if (param.nEnableDisCor != 0) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 不支持畸变校正
    }
    // 20261005 ZJH 非模板标定（二维码、全局二维码、手动二维码、棋盘格）归 P6
    if (param.eMarkPattern != CalibMarkPatternMode::Traditional) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 不支持该标定方式
    }
    return AlignStatus::Ok;  // 20261005 ZJH P1 可处理
}

// ---------------------------------------------------------------------------
// 20261005 ZJH D 轴直线驱动
// ---------------------------------------------------------------------------

AlignStatus lineDriveDelta(double dDeltaDeg, double dD0, const PlatformParam& plat, double* pdOut) {
    // 20261005 ZJH 输出指针校验
    if (pdOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 角增量非有限，任何驱动方式都没有意义
    if (!std::isfinite(dDeltaDeg)) {
        return AlignStatus::NonFinite;  // 20261005 ZJH 非有限
    }
    // 20261005 ZJH 直接驱动、或臂长 ≤ DBL_EPSILON：BV 不换算，原样给角度（S-OUT-04「L≤ε 时 ΔD=Δθ」）
    if (plat.eDDrive != DDriveType::Line || !(plat.dRotationLength > DBL_EPSILON)) {
        *pdOut = dDeltaDeg;      // 20261005 ZJH 原样输出
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    // 20261005 ZJH 当前行程非有限无法求起始角
    if (!std::isfinite(dD0)) {
        return AlignStatus::NonFinite;  // 20261005 ZJH 非有限
    }
    const double dL = plat.dRotationLength;  // 20261005 ZJH 臂长 L
    const double dRatio = dD0 / dL;          // 20261005 ZJH D0/L
    double dOut = 0.0;                       // 20261005 ZJH 行程增量
    // 20261005 ZJH BV 写法是「== 滑动型 ? sin : 其余一律按固定型」，未知值也落固定型
    if (plat.eDLine == DDriveLineType::Shift) {
        // 20261005 ZJH 滑动型：|D0/L| > 1 时 asin 无定义（BV 得 NaN 并下发，X-05【修】）
        if (!(std::fabs(dRatio) <= 1.0)) {
            return AlignStatus::NonFinite;  // 20261005 ZJH 定义域外
        }
        const double dStartDeg = radToDeg(std::asin(dRatio));  // 20261005 ZJH θ0 = asin(D0/L)（度）
        // 20261005 ZJH δd = L·[sin(θ0+δ) − sinθ0]
        dOut = (std::sin(degToRad(dStartDeg + dDeltaDeg)) - std::sin(degToRad(dStartDeg))) * dL;
    } else {  // 20261031 ZJH 固定型：按 atan 与 tan 换算
        const double dStartDeg = radToDeg(std::atan(dRatio));  // 20261005 ZJH θ0 = atan(D0/L)（度）
        // 20261005 ZJH 固定型：θ0+δ 到 ±90° 时 tan 发散，BV 无防护（X-05【修】）
        if (!(std::fabs(dStartDeg + dDeltaDeg) < 90.0)) {
            return AlignStatus::OutOfRange;  // 20261005 ZJH 角度越界
        }
        // 20261005 ZJH δd = L·[tan(θ0+δ) − tanθ0]
        dOut = (std::tan(degToRad(dStartDeg + dDeltaDeg)) - std::tan(degToRad(dStartDeg))) * dL;
    }
    // 20261005 ZJH 兜底：结果非有限一律拒绝
    if (!std::isfinite(dOut)) {
        return AlignStatus::NonFinite;  // 20261005 ZJH 非有限
    }
    *pdOut = dOut;           // 20261005 ZJH 写出行程增量
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 走位生成
// ---------------------------------------------------------------------------

AlignStatus generateCalibMovePositions(const Axis3& axisBase, const CalibParam& param, const PlatformParam& plat,
                                       const CalibMoveOption& opt, std::vector<Axis3>* pvecOut) {
    // 20261005 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH P1 只做 XYD；UVW 生成器不做相对量、XY/XD 等点数不同，归 P6
    if (plat.eType != PlatformType::XYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台不支持
    }
    // 20261005 ZJH 相机装在平台 X 轴上：BV 直接返回空走位（BAT:1976）
    if (plat.eCam == CamPlatformType::ShareX) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 相机安装方式不支持
    }
    // 20261005 ZJH ① 基准轴位：相对模式下按 0 生成（BAT:1988-1993）
    const Axis3 axis0 = opt.bSendRelative ? Axis3{} : axisBase;
    // 20261005 ZJH ② 乘轴符号：平台位移 → 轴位移（BAT:1997-2002）
    double dOffX = applySign(param.poseStep.dX, plat.sign.nX);    // 20261005 ZJH δx = s_X·Δx
    double dOffY = applySign(param.poseStep.dY, plat.sign.nY);    // 20261005 ZJH δy = s_Y·Δy
    double dOffD = applySign(param.poseStep.dDeg, plat.sign.nD);  // 20261005 ZJH δd = s_D·Δθ（度）
    // 20261005 ZJH ③ D 直线驱动换算：角增量 → 行程，D0 是（相对模式下为 0 的）当前行程（BAT:2004-2021）
    double dLineD = 0.0;  // 20261005 ZJH 换算结果
    const AlignStatus eLine = lineDriveDelta(dOffD, axis0.dD, plat, &dLineD);  // 20261005 ZJH 直接驱动时原样返回
    // 20261005 ZJH 直线驱动越界：拒绝生成（BV 会下发 NaN）
    if (eLine != AlignStatus::Ok) {
        return eLine;  // 20261005 ZJH 透传原因
    }
    dOffD = dLineD;  // 20261005 ZJH 采用换算后的 D 增量
    // 20261005 ZJH ④ 标定方向取反（BAT:2024-2042），顺序必须在换算之后
    applyChangeFlags(opt, &dOffX, &dOffY, &dOffD);
    const double dX0 = axis0.dX;  // 20261005 ZJH 基准 X
    const double dY0 = axis0.dY;  // 20261005 ZJH 基准 Y
    const double dD0 = axis0.dD;  // 20261005 ZJH 基准 D
    std::vector<Axis3> vecPos;    // 20261005 ZJH 12 个走位
    vecPos.reserve(kCalibMovePointCount);  // 20261005 ZJH 预留
    vecPos.push_back(axis0);                                    // 20261005 ZJH 0：基
    vecPos.push_back(Axis3{dX0 + dOffX, dY0 + dOffY, dD0});     // 20261005 ZJH 1：(+δx, +δy)
    vecPos.push_back(Axis3{dX0 + dOffX, dY0, dD0});             // 20261005 ZJH 2：(+δx, 0)
    vecPos.push_back(Axis3{dX0 + dOffX, dY0 - dOffY, dD0});     // 20261005 ZJH 3：(+δx, −δy)
    vecPos.push_back(Axis3{dX0, dY0 - dOffY, dD0});             // 20261005 ZJH 4：(0, −δy)
    vecPos.push_back(Axis3{dX0 - dOffX, dY0 - dOffY, dD0});     // 20261005 ZJH 5：(−δx, −δy)
    vecPos.push_back(Axis3{dX0 - dOffX, dY0, dD0});             // 20261005 ZJH 6：(−δx, 0)
    vecPos.push_back(Axis3{dX0 - dOffX, dY0 + dOffY, dD0});     // 20261005 ZJH 7：(−δx, +δy)
    vecPos.push_back(Axis3{dX0, dY0 + dOffY, dD0});             // 20261005 ZJH 8：(0, +δy)
    vecPos.push_back(Axis3{dX0, dY0, dD0 + dOffD});             // 20261005 ZJH 9：D+
    // 20261005 ZJH 10：D−。K-02：直线驱动时用 +Δθ 换出的行程取负，不按 −Δθ 重新换算（BAT:2118）
    vecPos.push_back(Axis3{dX0, dY0, dD0 - dOffD});
    vecPos.push_back(axis0);                                    // 20261005 ZJH 11：回基
    // 20261005 ZJH 相对量模式：自后向前差分（用尚未改写的前一项），首项置 0（BAT:2130-2142）
    if (opt.bSendRelative) {
        // 20261005 ZJH 从最后一项往前，每项减去前一项
        for (std::size_t i = vecPos.size() - 1; i > 0; --i) {
            vecPos[i] = axisMinus(vecPos[i], vecPos[i - 1]);  // 20261005 ZJH P_k ← P_k − P_{k−1}
        }
        vecPos[0] = Axis3{};  // 20261005 ZJH 首项 0
    }
    *pvecOut = vecPos;       // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 九点 H + 旋转中心
// ---------------------------------------------------------------------------

AlignStatus calcBenchMarkPlatformPos(const Vec2& vStartImg, const Vec2& vRotatedImg, double dRotateDeg, const Homography& h,
                                     const Vec2& vBenchImg, Vec2* pvBench) {
    // 20261012 ZJH Q9b-T1：零平移转调扣平移版（原来的函数体挪过去了，减 0.0 是精确的，结果逐位不变）
    return calcBenchMarkPlatformPosShifted(vStartImg, vRotatedImg, dRotateDeg, Vec2{}, h, vBenchImg, pvBench);
}

// 20261031 ZJH 由一次转动前后的两张像求基准 Mark 的平台坐标，先扣掉转动那一步的平移残量
AlignStatus calcBenchMarkPlatformPosShifted(const Vec2& vStartImg, const Vec2& vRotatedImg, double dRotateDeg, const Vec2& vShift,
                                            const Homography& h, const Vec2& vBenchImg, Vec2* pvBench) {
    // 20261005 ZJH 输出指针校验
    if (pvBench == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const double dRad = degToRad(dRotateDeg);   // 20261005 ZJH 转角（弧度）
    const double dCm1 = std::cos(dRad) - 1.0;   // 20261005 ZJH cosθ − 1
    const double dSin = std::sin(dRad);         // 20261005 ZJH sinθ
    const double dDet = dCm1 * dCm1 + dSin * dSin;  // 20261005 ZJH det(R−I) = (c−1)² + s² = 2(1−cosθ)
    // 20261005 ZJH θ≈0（或 NaN）时 R−I 不可逆（AB:209-212 返回 FALSE）
    if (!(dDet > kMinRotateDet)) {
        return AlignStatus::Singular;  // 20261005 ZJH 不可逆
    }
    Vec2 vDstStart;   // 20261005 ZJH d_s = H(m_s − m_b)
    Vec2 vDstRot;     // 20261005 ZJH d_r = H(m_r − m_b)
    Vec2 vDstBench;   // 20261005 ZJH d_0 = H(0)——K-01：求中心时要扣它
    // 20261005 ZJH 三次投影任一失败即整体失败
    if (!projectH(h, vStartImg - vBenchImg, &vDstStart) || !projectH(h, vRotatedImg - vBenchImg, &vDstRot) ||
        !projectH(h, Vec2{}, &vDstBench)) {
        return AlignStatus::Singular;  // 20261005 ZJH 投影失败
    }
    // 20261005 ZJH 旋转前后的平台位移 Δ = (R−I)·P_s；20261012 ZJH Q9b-T1 先扣平移残量 t（读回口径：转动那一步 XY 实走带了一点）
    const Vec2 vOffset = vDstRot - vDstStart - vShift;
    // 20261005 ZJH (R−I)⁻¹ = 1/det·[[c−1, s], [−s, c−1]]
    const double dPx = (dCm1 * vOffset.dX + dSin * vOffset.dY) / dDet;   // 20261005 ZJH P_s.x
    const double dPy = (-dSin * vOffset.dX + dCm1 * vOffset.dY) / dDet;  // 20261005 ZJH P_s.y
    // 20261005 ZJH 起点相对中心的向量 → 扣回起点与基准之间的平台差：P_b = P_s + d_0 − d_s
    *pvBench = Vec2{dPx, dPy} + vDstBench - vDstStart;
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 九点标定按命令步长：九宫格拟合单应，再用正反两步转动求基准 Mark 平台坐标
AlignStatus calibrateNinePoint(const std::vector<Vec2>& vecImage, const CalibParam& param, const Axis3& axisBase,
                               HomographyDof eDof, CalibInfo* pInfo) {
    // 20261005 ZJH 输出指针校验
    if (pInfo == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH X-04【修】：BV 只查 ≥11、末尾却读第 12 个；这里要求至少 12 个
    if (vecImage.size() < static_cast<std::size_t>(kCalibMovePointCount)) {
        return AlignStatus::NotEnoughPoints;  // 20261005 ZJH 像点不足
    }
    // 20261005 ZJH 前 12 个像点必须有限
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibMovePointCount); ++k) {
        // 20261005 ZJH 任一分量 NaN / Inf 拒绝
        if (!std::isfinite(vecImage[k].dX) || !std::isfinite(vecImage[k].dY)) {
            return AlignStatus::NonFinite;  // 20261005 ZJH 非有限像点
        }
    }
    const Vec2 vM0 = vecImage[0];  // 20261005 ZJH 基准像 m0（同时是起点）
    std::vector<Vec2> vecSrc;      // 20261005 ZJH 像素偏移 Δu_k
    std::vector<Vec2> vecDst;      // 20261005 ZJH 平台位移 p_k
    vecSrc.reserve(kCalibFitPointCount);  // 20261005 ZJH 预留
    vecDst.reserve(kCalibFitPointCount);  // 20261005 ZJH 预留
    // 20261005 ZJH 组 9 个点对：像素差 → 未带任何符号的原始步长（K-08，BAT:5835-5853）
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibFitPointCount); ++k) {
        vecSrc.push_back(vecImage[k] - vM0);  // 20261005 ZJH Δu_k = m_k − m_0
        // 20261005 ZJH p_k = (符号x·Δx, 符号y·Δy)
        vecDst.push_back(Vec2{kNineGridSign[k][0] * param.poseStep.dX, kNineGridSign[k][1] * param.poseStep.dY});
    }
    // 20261005 ZJH 自由度：非 0..3 一律 Auto（BAT:5861-5889 switch default，日志由调用方记）
    const HomographyDof eUse = sanitizeHomographyDof(static_cast<int>(eDof), nullptr);
    Homography h;  // 20261005 ZJH 拟合结果
    const AlignStatus eFit = fitHomography(vecSrc, vecDst, eUse, &h);  // 20261005 ZJH 线性最小二乘
    // 20261005 ZJH 拟合失败（步长为 0、像点重合等）
    if (eFit != AlignStatus::Ok) {
        return eFit;  // 20261005 ZJH 透传原因，不改 *pInfo
    }
    Vec2 vBenchPos;  // 20261005 ZJH 正转（m9，+Δθ）算出的 B
    Vec2 vBenchNeg;  // 20261005 ZJH 反转（m10，−Δθ）算出的 B
    // 20261005 ZJH 正转：起点 = 基准 = m0（BAT:5913-5930）
    const AlignStatus ePos = calcBenchMarkPlatformPos(vM0, vecImage[9], param.poseStep.dDeg, h, vM0, &vBenchPos);
    // 20261005 ZJH 正转求中心失败（Δθ=0 等）
    if (ePos != AlignStatus::Ok) {
        return ePos;  // 20261005 ZJH 透传
    }
    // 20261005 ZJH 反转：角度取负（BAT:5933-5939）
    const AlignStatus eNeg = calcBenchMarkPlatformPos(vM0, vecImage[10], -param.poseStep.dDeg, h, vM0, &vBenchNeg);
    // 20261005 ZJH 反转求中心失败
    if (eNeg != AlignStatus::Ok) {
        return eNeg;  // 20261005 ZJH 透传
    }
    // 20261005 ZJH 全部成功后一次写出（BV 失败时工作副本不会被采纳，这里干脆不改）
    pInfo->h = h;                                          // 20261005 ZJH H
    pInfo->vBenchImage = vM0;                              // 20261005 ZJH m = m0
    pInfo->axisBench = axisBase;                           // 20261005 ZJH Q = 基准轴位
    pInfo->vBenchPlatform = (vBenchPos + vBenchNeg) * 0.5;  // 20261005 ZJH B = 正反两解的算术平均
    // 20261005 ZJH 12 个走位像点存档（评价 / 诊断用）
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibMovePointCount); ++k) {
        pInfo->arrObjectImg[k] = vecImage[k];  // 20261005 ZJH 原样存
    }
    pInfo->dImageToPlatformDeg = 0.0;  // 20261005 ZJH H 型标定 φ 恒 0（BAT:5968）
    pInfo->bValid = true;              // 20261005 ZJH 标记有效
    return AlignStatus::Ok;            // 20261005 ZJH 成功
}

// 20261031 ZJH 相机随平台走时，把读回的走位换成等效的相机固定口径
MeasuredNinePoint followEquivalentWalk(const MeasuredNinePoint& raw, CamPlatformType eCam) {
    MeasuredNinePoint w = raw;   // 20261014 ZJH 固定相机（及其余）原样
    // 20261014 ZJH 九宫格第 k 点的读回转角（空 = 0）
    auto gridDeg = [&raw](std::size_t k) { return k < raw.vecGridDeg.size() ? raw.vecGridDeg[k] : 0.0; };
    if (eCam == CamPlatformType::ShareXYD) {  // 20261031 ZJH 眼在手上
        // 20261014 ZJH 眼在手上：相机随平台平移且转，世界里固定的 Mark 相对相机反着走、反着转
        w.vecGridDeg.assign(raw.vecGrid.size(), 0.0);
        for (std::size_t k = 0; k < raw.vecGrid.size(); ++k) {      // 20261031 ZJH 九宫格逐点换算
            const double dDeg = gridDeg(k);                         // 20261014 ZJH 这一点读回的转角
            w.vecGrid[k] = -rotateDeg(raw.vecGrid[k], -dDeg);       // 20261014 ZJH δ′ = −R(−θ)·δ
            w.vecGridDeg[k] = -dDeg;                                // 20261014 ZJH θ′ = −θ
        }
        w.vShiftPlus = -rotateDeg(raw.vShiftPlus, -raw.dDegPlus);   // 20261031 ZJH 正转一步的平移残量反着走、反着转
        w.dDegPlus = -raw.dDegPlus;  // 20261031 ZJH 正转角取负
        w.vShiftMinus = -rotateDeg(raw.vShiftMinus, -raw.dDegMinus);  // 20261031 ZJH 反转一步同样处理
        w.dDegMinus = -raw.dDegMinus;  // 20261031 ZJH 反转角取负
    } else if (eCam == CamPlatformType::ShareXY) {                    // 20261031 ZJH 随 XY 的相机
        // 20261014 ZJH 随 XY：九宫格看世界里固定的 Mark——相机只平移不转，Mark 反着走、不转
        w.vecGridDeg.assign(raw.vecGrid.size(), 0.0);
        for (std::size_t k = 0; k < raw.vecGrid.size(); ++k) w.vecGrid[k] = -raw.vecGrid[k];   // 20261014 ZJH δ′ = −δ、θ′ = 0
        // 20261014 ZJH D± 看随平台走的 Mark——相机与中心一起平移（平移残量抵掉），Mark 绕中心转
        w.vShiftPlus = Vec2{};
        w.vShiftMinus = Vec2{};  // 20261031 ZJH 反转一步的平移残量同样清零
    }
    return w;   // 20261014 ZJH 交回等效走位
}

// 20261031 ZJH 九点标定按读回的实际走位：九宫格有转角时迭代补绕中心的位移，直到基准点收敛
AlignStatus calibrateNinePointMeasured(const std::vector<Vec2>& vecImage, const MeasuredNinePoint& walk, const Axis3& axisBench,
                                       HomographyDof eDof, CalibInfo* pInfo, std::vector<Vec2>* pvecFitDst, bool* pbNotConverged,
                                       const Vec2* pvStartImgD) {
    if (pbNotConverged) *pbNotConverged = false;   // 20261013 ZJH Q9b 评审 A-M5：先当收敛
    // 20261012 ZJH 输出指针校验
    if (pInfo == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261012 ZJH 参数非法
    }
    // 20261012 ZJH 像点至少 12 个（同命令口径 X-04）
    if (vecImage.size() < static_cast<std::size_t>(kCalibMovePointCount)) {
        return AlignStatus::NotEnoughPoints;  // 20261012 ZJH 像点不足
    }
    // 20261012 ZJH 九宫格读回必须恰好 9 个（与 Δu_0..Δu_8 一一配对）
    if (walk.vecGrid.size() != static_cast<std::size_t>(kCalibFitPointCount)) {
        return AlignStatus::InvalidArgument;  // 20261012 ZJH 读回不成套
    }
    // 20261012 ZJH 九宫格读回转角：空 = 全 0；给了就要 9 个
    if (!walk.vecGridDeg.empty() && walk.vecGridDeg.size() != static_cast<std::size_t>(kCalibFitPointCount)) {
        return AlignStatus::InvalidArgument;  // 20261012 ZJH 转角不成套
    }
    // 20261012 ZJH 前 12 个像点、两步转动的转角与平移残量都必须有限（九宫格读回位移与转角的 NaN 落到拟合点对里，由 fitHomography 报 NonFinite）
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibMovePointCount); ++k) {
        if (!std::isfinite(vecImage[k].dX) || !std::isfinite(vecImage[k].dY)) {  // 20261031 ZJH 任一分量 NaN 或 Inf 就拒绝
            return AlignStatus::NonFinite;  // 20261012 ZJH 非有限像点
        }
    }
    bool bGridTurn = false;   // 20261012 ZJH 九宫格有没有哪一点读回转角不为 0（要补绕中心的那一截；NaN 也算，补出来的 NaN 由拟合报出）
    for (const double d : walk.vecGridDeg) {  // 20261031 ZJH 逐点看九宫格读回转角
        if (d != 0.0) bGridTurn = true;       // 20261031 ZJH 有一点转了就要迭代补量
    }
    // 20261031 ZJH 两步转动的转角与平移残量任一非有限就拒绝
    if (!std::isfinite(walk.dDegPlus) || !std::isfinite(walk.dDegMinus) || !std::isfinite(walk.vShiftPlus.dX) || !std::isfinite(walk.vShiftPlus.dY) ||
        !std::isfinite(walk.vShiftMinus.dX) || !std::isfinite(walk.vShiftMinus.dY)) {
        return AlignStatus::NonFinite;  // 20261012 ZJH 非有限转角 / 平移残量
    }
    const Vec2 vM0 = vecImage[0];  // 20261012 ZJH 基准像 m0（同时是起点）
    // 20261014 ZJH Q10b-T2 D± 两步的起点（随 XY 的相机看随平台走的 Mark：它在基准位的像；缺省 = m0）
    const Vec2 vStartD = pvStartImgD ? *pvStartImgD : vM0;
    if (!std::isfinite(vStartD.dX) || !std::isfinite(vStartD.dY)) {  // 20261031 ZJH 起点非有限就拒绝
        return AlignStatus::NonFinite;  // 20261014 ZJH 非有限起点
    }
    std::vector<Vec2> vecSrc;      // 20261012 ZJH 像素偏移 Δu_k
    std::vector<Vec2> vecDst;      // 20261012 ZJH 拟合用的平台位移 d_k（读回平移；九宫格有转角时补绕中心的那一截）
    vecSrc.reserve(kCalibFitPointCount);  // 20261012 ZJH 预留
    vecDst.reserve(kCalibFitPointCount);  // 20261012 ZJH 预留
    // 20261012 ZJH 组 9 个点对：像素差 → 读回位移（命令口径这里是未带符号的原始步长）
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibFitPointCount); ++k) {
        vecSrc.push_back(vecImage[k] - vM0);  // 20261012 ZJH Δu_k = m_k − m_0
        vecDst.push_back(walk.vecGrid[k]);    // 20261012 ZJH d_k = s⊙(a_k − a_0)
    }
    // 20261012 ZJH 自由度：非 0..3 一律 Auto（同命令口径）
    const HomographyDof eUse = sanitizeHomographyDof(static_cast<int>(eDof), nullptr);
    Homography h;     // 20261012 ZJH 拟合结果
    Vec2 vBench;      // 20261012 ZJH B（正反两解的平均）
    Vec2 vBenchPrev;  // 20261012 ZJH 上一遍的 B（判收敛）
    constexpr int kMaxPass = 200;              // 20261012 ZJH 补转角最多迭代几遍（20261013 ZJH Q9b 评审 A-M5：30 → 200，收缩率 0.9 也收得到）
    constexpr double kConvergeMm = 1e-7;       // 20261013 ZJH Q9b 评审 A-M5：B 这一遍只变这么多（绝对，mm）就算收敛——原来相对 1e-12，收缩慢时早收到 nm 以下也判失败
    // 20261012 ZJH 第 1 遍按纯平移；九宫格有转角时迭代：d_k = 平移 + (R(θ_k) − I)·B，B 取上一遍的解，直到 B 不再变
    for (int nP = 0;; ++nP) {
        // 20261012 ZJH 第 2 遍起补绕中心的那一截（第 0 点转角 0，补量 0）
        if (nP > 0) {
            for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibFitPointCount); ++k) {  // 20261031 ZJH 逐点补绕中心的那一截位移
                vecDst[k] = walk.vecGrid[k] + (rotateDeg(vBench, walk.vecGridDeg[k]) - vBench);  // 20261031 ZJH 读回平移加上绕上一遍基准点转出的位移
            }
        }
        const AlignStatus eFit = fitHomography(vecSrc, vecDst, eUse, &h);  // 20261012 ZJH 线性最小二乘
        // 20261012 ZJH 拟合失败（读回位移重合、像点重合等）
        if (eFit != AlignStatus::Ok) {
            if (nP > 0 && pbNotConverged) *pbNotConverged = true;   // 20261013 ZJH Q9b 评审 A-M5：第 1 遍拟得出、补转角之后拟不出 = 补量发散
            return eFit;  // 20261012 ZJH 透传原因，不改 *pInfo
        }
        Vec2 vBenchPos;  // 20261012 ZJH D+ 一步（m9）算出的 B
        Vec2 vBenchNeg;  // 20261012 ZJH D− 一步（m10）算出的 B
        // 20261012 ZJH 正转：读回转角、扣平移残量；起点 = 基准 = m0
        const AlignStatus ePos = calcBenchMarkPlatformPosShifted(vStartD, vecImage[9], walk.dDegPlus, walk.vShiftPlus, h, vM0, &vBenchPos);   // 20261014 ZJH Q10b-T2 起点可换
        // 20261012 ZJH 正转求中心失败（读回转角 0 等）
        if (ePos != AlignStatus::Ok) {
            return ePos;  // 20261012 ZJH 透传
        }
        // 20261012 ZJH 反转：读回转角本身是负的，不再取负（命令口径是 −Δθ）
        const AlignStatus eNeg = calcBenchMarkPlatformPosShifted(vStartD, vecImage[10], walk.dDegMinus, walk.vShiftMinus, h, vM0, &vBenchNeg);   // 20261014 ZJH Q10b-T2 起点可换
        // 20261012 ZJH 反转求中心失败
        if (eNeg != AlignStatus::Ok) {
            return eNeg;  // 20261012 ZJH 透传
        }
        vBench = (vBenchPos + vBenchNeg) * 0.5;   // 20261012 ZJH 这一遍的 B
        // 20261012 ZJH 纯平移：一遍就是解
        if (!bGridTurn) break;
        // 20261013 ZJH Q9b 评审 A-M5：收敛 = B 这一遍只变了 1e-7 mm（绝对）
        if (nP > 0 && std::hypot(vBench.dX - vBenchPrev.dX, vBench.dY - vBenchPrev.dY) <= kConvergeMm) break;
        // 20261012 ZJH 不收敛（九宫格转角相对步长太大）：求不出，不改输出
        if (nP + 1 >= kMaxPass) {
            if (pbNotConverged) *pbNotConverged = true;   // 20261013 ZJH Q9b 评审 A-M5：调用方说清是转角相对步长太大
            return AlignStatus::Singular;  // 20261012 ZJH 透传
        }
        vBenchPrev = vBench;   // 20261012 ZJH 记下这一遍，下一遍按它补
    }
    // 20261012 ZJH 全部成功后一次写出（失败时不改，同命令口径）
    pInfo->h = h;                                          // 20261012 ZJH H
    pInfo->vBenchImage = vM0;                              // 20261012 ZJH m = m0
    pInfo->axisBench = axisBench;                          // 20261012 ZJH Q = 第 0 步读回的轴位（调用方给）
    pInfo->vBenchPlatform = vBench;                        // 20261012 ZJH B = 最后一遍正反两解的算术平均
    // 20261012 ZJH 12 个走位像点存档（评价 / 诊断用）
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibMovePointCount); ++k) {
        pInfo->arrObjectImg[k] = vecImage[k];  // 20261012 ZJH 原样存
    }
    pInfo->dImageToPlatformDeg = 0.0;  // 20261012 ZJH φ 由装配侧按 H 另求（同命令口径）
    pInfo->bValid = true;              // 20261012 ZJH 标记有效
    if (pvecFitDst) *pvecFitDst = vecDst;   // 20261012 ZJH 拟合用的位移交回（调用方算逐点残差）
    return AlignStatus::Ok;            // 20261012 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 求精
// ---------------------------------------------------------------------------

bool isRefineApplicable(int nMarkType, PlatformType eType, bool bAllPositionsAtOnce) {
    // 20261005 ZJH 只有对象 / 平台标定（nMarkType=1）才求精
    if (nMarkType != 1) {
        return false;  // 20261005 ZJH 目标平面（0）、全局二维码先算后采（5）不求精
    }
    // 20261005 ZJH XYD 与两种三轴 UVW：单位置与同时标定都求精
    if (eType == PlatformType::XYD || eType == PlatformType::X1X2Y || eType == PlatformType::XY1Y2) {
        return true;  // 20261005 ZJH 求精
    }
    // 20261005 ZJH 四轴 UVW 只在单位置标定时求精（XVA:7667 的同时标定分支不含它）
    return (eType == PlatformType::X1X2Y1Y2) && !bAllPositionsAtOnce;
}

// 20261031 ZJH 生成求精要走的 3 个轴位：正转、反转、回基准，按需改成相对量
AlignStatus generateRefineMovePositions(const Axis3& axisBase, const Vec2& vBenchEstimate, double dRefineDeg,
                                        const PlatformParam& plat, const CalibMoveOption& opt, std::vector<Axis3>* pvecOut) {
    // 20261005 ZJH 输出指针校验；求精角必须在 (0°, 180°) 且远离两端（K-15：负角与 >180° 会让 |sin| 分母方向反、
    // 0 与 180° 的整数倍会让分母为 0）。走位阶段就拒绝，免得平台白走三步后求精才失败
    if (pvecOut == nullptr || !isRefineAngleUsable(dRefineDeg)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH P1 只做 XYD
    if (plat.eType != PlatformType::XYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台不支持
    }
    std::vector<Axis3> vecPos;  // 20261005 ZJH 3 个求精轴位
    vecPos.reserve(kRefineMovePointCount);  // 20261005 ZJH 预留
    const std::array<double, 2> arrTheta = {dRefineDeg, -dRefineDeg};  // 20261005 ZJH 先 +θr 后 −θr
    // 20261005 ZJH 正反各生成一个轴位（BAT:16784-16900）
    for (const double dTheta : arrTheta) {
        const Vec2 vRot = rotateDeg(vBenchEstimate, dTheta);  // 20261005 ZJH R(θ)·B_F
        double dOffX = vBenchEstimate.dX - vRot.dX;  // 20261005 ZJH 跟随 c(θ) = (I − R(θ))·B_F 的 x
        double dOffY = vBenchEstimate.dY - vRot.dY;  // 20261005 ZJH 跟随的 y
        double dOffD = dTheta;                       // 20261005 ZJH 转角
        dOffX = applySign(dOffX, plat.sign.nX);      // 20261005 ZJH 乘 s_X
        dOffY = applySign(dOffY, plat.sign.nY);      // 20261005 ZJH 乘 s_Y
        dOffD = applySign(dOffD, plat.sign.nD);      // 20261005 ZJH 乘 s_D
        double dLineD = 0.0;                         // 20261005 ZJH 直线驱动换算结果
        // 20261005 ZJH 求精的直线驱动用实际 D0（BAT 里相对模式清零被注释掉了），且 −θ 单独换算
        const AlignStatus eLine = lineDriveDelta(dOffD, axisBase.dD, plat, &dLineD);
        // 20261005 ZJH 越界拒绝
        if (eLine != AlignStatus::Ok) {
            return eLine;  // 20261005 ZJH 透传
        }
        dOffD = dLineD;                                // 20261005 ZJH 采用换算后的 D 增量
        applyChangeFlags(opt, &dOffX, &dOffY, &dOffD);  // 20261005 ZJH 标定方向取反
        // 20261005 ZJH 基 + 增量
        vecPos.push_back(Axis3{axisBase.dX + dOffX, axisBase.dY + dOffY, axisBase.dD + dOffD});
    }
    vecPos.push_back(axisBase);  // 20261005 ZJH [2] = 基准
    // 20261005 ZJH 相对模式：自后向前差分，再 [0] −= 基（BAT:16924-16936）
    if (opt.bSendRelative) {
        // 20261005 ZJH 从最后一项往前减前一项
        for (std::size_t i = vecPos.size() - 1; i > 0; --i) {
            vecPos[i] = axisMinus(vecPos[i], vecPos[i - 1]);  // 20261005 ZJH [i] −= [i−1]
        }
        vecPos[0] = axisMinus(vecPos[0], axisBase);  // 20261005 ZJH [0] −= 基
    }
    *pvecOut = vecPos;       // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 求精时把像点换成平台坐标，按旧基准点加像素偏移的投影
AlignStatus refineMeasurePlatformPos(const CalibInfo& info, const Vec2& vImg, Vec2* pvPlat) {
    // 20261005 ZJH 输出指针校验
    if (pvPlat == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    Vec2 vDelta;  // 20261005 ZJH H(u − m)
    // 20261005 ZJH 像素偏移投到平台偏移
    if (!projectH(info.h, vImg - info.vBenchImage, &vDelta)) {
        return AlignStatus::Singular;  // 20261005 ZJH 投影失败
    }
    *pvPlat = info.vBenchPlatform + vDelta;  // 20261005 ZJH P = B_F + H(u − m)，不扣轴位
    return AlignStatus::Ok;                  // 20261005 ZJH 成功
}

// 20261031 ZJH 由正反两次求精的平台坐标算新的基准 Mark 位置
AlignStatus refineBenchMark(const Vec2& vPlatPositive, const Vec2& vPlatNegative, double dRefineDeg, const Vec2& vOldBench,
                            Vec2* pvNewBench) {
    // 20261005 ZJH 输出指针校验；求精角必须在 (0°, 180°) 且 |sinθ| > 1e-9。180° 的整数倍不能用「分母 > 0」判：
    // sin(π) 在双精度下是 1.22e-16，原写法会放行并把 B 写成 1e12 量级的垃圾值（【修】，BV 同样不拦）
    if (pvNewBench == nullptr || !isRefineAngleUsable(dRefineDeg)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const double dDen = 2.0 * std::fabs(std::sin(degToRad(dRefineDeg)));  // 20261005 ZJH 2|sinθ|（K-15 照抄绝对值；上面已保证 > 2e-9）
    const Vec2 vD = vPlatNegative - vPlatPositive;  // 20261005 ZJH d = Q− − Q+
    const Vec2 vG{-vD.dY / dDen, vD.dX / dDen};     // 20261005 ZJH g = (−d_y, d_x)/(2|sinθ|)
    *pvNewBench = vOldBench + vG;                   // 20261005 ZJH B_new = B_F + g
    return AlignStatus::Ok;                         // 20261005 ZJH 成功
}

// 20261031 ZJH 执行求精：两张像换平台坐标、套公式更新基准点并记下修正量
AlignStatus executeRefine(const std::vector<Vec2>& vecImage, double dRefineDeg, CalibInfo* pInfo) {
    // 20261005 ZJH 输出指针校验
    if (pInfo == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 求精固定 3 个点（+θ、−θ、基准）
    if (vecImage.size() < static_cast<std::size_t>(kRefineMovePointCount)) {
        return AlignStatus::NotEnoughPoints;  // 20261005 ZJH 像点不足
    }
    Vec2 vPos;  // 20261005 ZJH Q+（+θ 那张）
    Vec2 vNeg;  // 20261005 ZJH Q−（−θ 那张）
    const AlignStatus eP = refineMeasurePlatformPos(*pInfo, vecImage[0], &vPos);  // 20261005 ZJH 换算 +θ 像点
    // 20261005 ZJH 换算失败
    if (eP != AlignStatus::Ok) {
        return eP;  // 20261005 ZJH 透传
    }
    const AlignStatus eN = refineMeasurePlatformPos(*pInfo, vecImage[1], &vNeg);  // 20261005 ZJH 换算 −θ 像点
    // 20261005 ZJH 换算失败
    if (eN != AlignStatus::Ok) {
        return eN;  // 20261005 ZJH 透传
    }
    Vec2 vNew;  // 20261005 ZJH 新 B
    const AlignStatus eR = refineBenchMark(vPos, vNeg, dRefineDeg, pInfo->vBenchPlatform, &vNew);  // 20261005 ZJH 更新公式
    // 20261005 ZJH 求精角非法
    if (eR != AlignStatus::Ok) {
        return eR;  // 20261005 ZJH 透传
    }
    pInfo->vRefineOffset = vNew - pInfo->vBenchPlatform;  // 20261005 ZJH RefineOffset = B_new − B_old = g（BAT:17037）
    pInfo->vBenchPlatform = vNew;                         // 20261005 ZJH 写回 B
    pInfo->bValid = true;                                 // 20261005 ZJH 标记有效
    return AlignStatus::Ok;                               // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 标定后处理
// ---------------------------------------------------------------------------

int objectCalibBenchSlot(const ObjectBenchContext& ctx, int nCalibSlot) {
    // 20261005 ZJH 未启用、位置数非法、槽号为负：不处理
    if (!ctx.bEnable || ctx.nPosNum <= 0 || nCalibSlot < 0) {
        return -1;  // 20261005 ZJH 不处理
    }
    const int nEx = nCalibSlot / ctx.nPosNum;   // 20261005 ZJH 扩展产品序号 e
    const int nRem = nCalibSlot % ctx.nPosNum;  // 20261005 ZJH 位置序号 r
    const int nHalf = ctx.nPosNum / 2;          // 20261005 ZJH N/2
    int nBench = ctx.nBenchIndex;               // 20261005 ZJH 基准位置号（块内）
    // 20261005 ZJH 分离工位按半边处理（XVA:13785-13834）
    if (ctx.bSeparate) {
        // 20261005 ZJH XYPD：只处理后一半（目标侧做平台标定）
        if (ctx.eType == PlatformType::XYPD) {
            // 20261005 ZJH 前一半直接返回
            if (nRem < nHalf) {
                return -1;  // 20261005 ZJH 不处理
            }
        } else if (ctx.eTarAutoCalib != TargetAutoCalibAlignMode::Default) {  // 20261031 ZJH 非 XYPD 且目标自标定
            // 20261005 ZJH 目标自标定：前一半用基准号，后一半用基准号 + N/2
            if (nRem >= nHalf) {
                nBench = ctx.nBenchIndex + nHalf;  // 20261005 ZJH 目标侧基准
            }
        } else if (nRem >= nHalf) {                // 20261031 ZJH 不自标定且属于目标侧
            return -1;  // 20261005 ZJH 不自标定时目标侧不处理
        }
    }
    const int nBenchSlot = nBench + nEx * ctx.nPosNum;  // 20261005 ZJH 绝对基准槽 = b + N·e
    // 20261005 ZJH 本槽就是基准槽：不处理
    if (nBenchSlot == nCalibSlot) {
        return -1;  // 20261005 ZJH 不处理
    }
    return nBenchSlot;  // 20261005 ZJH 返回基准槽
}

// 20261031 ZJH 用基准槽的标定结果改写本槽：基准点按两槽标定轴位之差平移，轴位换成基准槽的
AlignStatus applyObjectCalibBench(const CalibInfo& bench, const AxisSign& sign, CalibInfo* pCur) {
    // 20261005 ZJH 输出指针校验
    if (pCur == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 基准槽无效：BV 什么都不改（XVA:13839）
    if (!bench.bValid) {
        return AlignStatus::CalibInvalid;  // 20261005 ZJH 基准无效
    }
    const double dDx = applySign(pCur->axisBench.dX - bench.axisBench.dX, sign.nX);  // 20261005 ZJH s_X·(Q_cur − Q_bench).x
    const double dDy = applySign(pCur->axisBench.dY - bench.axisBench.dY, sign.nY);  // 20261005 ZJH s_Y·(Q_cur − Q_bench).y
    pCur->vBenchPlatform = bench.vBenchPlatform + Vec2{dDx, dDy};  // 20261005 ZJH B_cur ← B_bench + s⊙ΔQ
    pCur->axisBench = bench.axisBench;                              // 20261005 ZJH Q_cur ← Q_bench（整份轴位，含 D）
    return AlignStatus::Ok;                                         // 20261005 ZJH 成功
}

// 20261031 ZJH 单相机标定后要复制到的槽：同一扩展块内除本槽外全部
std::vector<int> singleCameraCopySlots(int nCalibSlot, int nPosNum) {
    std::vector<int> vecSlots;  // 20261005 ZJH 目标槽列表
    // 20261005 ZJH 位置数或槽号非法：空列表
    if (nPosNum <= 0 || nCalibSlot < 0) {
        return vecSlots;  // 20261005 ZJH 空
    }
    const int nEx = nCalibSlot / nPosNum;  // 20261005 ZJH 扩展产品序号
    // 20261005 ZJH 扩展块 [e·N, (e+1)·N) 内除本槽外全部
    for (int k = nEx * nPosNum; k < (nEx + 1) * nPosNum; ++k) {
        // 20261005 ZJH 跳过本槽
        if (k != nCalibSlot) {
            vecSlots.push_back(k);  // 20261005 ZJH 加入目标
        }
    }
    return vecSlots;  // 20261005 ZJH 返回目标槽
}

// 20261031 ZJH 自动复制标定的源槽与目标槽：分离时按类型取前半或后半
AlignStatus autoCopySlots(int nType, bool bSeparate, int nPosNum, int nExIndex, int* pnSrc, std::vector<int>* pvecDst) {
    // 20261005 ZJH 参数校验
    if (pnSrc == nullptr || pvecDst == nullptr || nPosNum <= 0 || nExIndex < 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    int nSrc = 0;  // 20261005 ZJH 源槽
    int nEnd = 0;  // 20261005 ZJH 范围尾（不含）
    // 20261005 ZJH 分离：按类型取前半或后半
    if (bSeparate) {
        // 20261005 ZJH 类型 1：对象（前半）
        if (nType == 1) {
            nSrc = nExIndex * nPosNum;                // 20261005 ZJH 前半首槽
            nEnd = nExIndex * nPosNum + nPosNum / 2;  // 20261005 ZJH 前半尾
        } else if (nType == 2) {                      // 20261031 ZJH 类型 2：目标（后半）
            nSrc = nExIndex * nPosNum + nPosNum / 2;  // 20261005 ZJH 后半首槽
            nEnd = nExIndex * nPosNum + nPosNum;      // 20261005 ZJH 后半尾
        } else {  // 20261031 ZJH 其它类型
            return AlignStatus::InvalidArgument;  // 20261005 ZJH BV 此时源槽号未初始化（UB），这里拒绝
        }
    } else {  // 20261031 ZJH 不分离：整块
        nSrc = nExIndex * nPosNum;            // 20261005 ZJH 不分离：块首槽
        nEnd = nExIndex * nPosNum + nPosNum;  // 20261005 ZJH 块尾
    }
    pvecDst->clear();  // 20261005 ZJH 清空输出
    // 20261005 ZJH 源之后到范围尾的每个槽
    for (int k = nSrc; k < nEnd; ++k) {
        // 20261005 ZJH 跳过源槽本身
        if (k != nSrc) {
            pvecDst->push_back(k);  // 20261005 ZJH 加入目标
        }
    }
    *pnSrc = nSrc;           // 20261005 ZJH 写出源槽
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 把源槽标定整份拷到各目标槽，先全量校验再拷，不会只拷一半
AlignStatus copyCalibInfo(int nSrc, const std::vector<int>& vecDst, std::vector<CalibInfo>* pvecInfo) {
    // 20261005 ZJH 容器指针校验
    if (pvecInfo == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nCount = static_cast<int>(pvecInfo->size());  // 20261005 ZJH 槽总数
    // 20261005 ZJH BV 同款前置检查：目标个数不超过槽数、源槽在范围内
    if (static_cast<int>(vecDst.size()) > nCount || nSrc < 0 || nSrc >= nCount) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 越界
    }
    // 20261005 ZJH 先全量校验目标槽号（BV 边拷边查，越界时已拷了一部分；这里要么全拷要么不拷）
    for (const int nDst : vecDst) {
        // 20261005 ZJH 目标槽越界
        if (nDst < 0 || nDst >= nCount) {
            return AlignStatus::InvalidArgument;  // 20261005 ZJH 越界
        }
    }
    const CalibInfo infoSrc = (*pvecInfo)[static_cast<std::size_t>(nSrc)];  // 20261005 ZJH 先拷一份源（防目标里含源本身）
    // 20261005 ZJH 整份覆盖到每个目标
    for (const int nDst : vecDst) {
        (*pvecInfo)[static_cast<std::size_t>(nDst)] = infoSrc;  // 20261005 ZJH 深拷贝
    }
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 评价与诊断
// ---------------------------------------------------------------------------

bool calibEvaluationAllOk(const CalibEvaluation& eval) {
    // 20261005 ZJH 只汇总带 OK/NG 的行
    return eval.bGridOk && eval.bRotateOk && eval.bXStepOk && eval.bYStepOk && eval.bDiagOk && eval.bDMoveOk &&
           eval.bStartEndOk && eval.bRatioOk && eval.bScaleOk && eval.bRefineOk;
}

// 20261031 ZJH XYD 九点标定评价：逐项算 OK 或 NG，供界面显示
AlignStatus evaluateCalibXyd(const CalibInfo& info, const Pose& poseStep, const Vec2* pImageSize, CalibEvaluation* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const auto& arrP = info.arrObjectImg;  // 20261005 ZJH 12 个存档像点 P0..P11
    const auto& arrH = info.h.arrH;        // 20261005 ZJH h0..h8
    CalibEvaluation eval;               // 20261005 ZJH 结果
    // 20261005 ZJH 行 0：九宫格方向 z = (P1−P0)×(P2−P1)，z<0 为「逆时针」OK
    eval.dGridCross = cross(arrP[1] - arrP[0], arrP[2] - arrP[1]);
    eval.bGridOk = (eval.dGridCross < 0.0);  // 20261005 ZJH 逆时针 OK
    // 20261005 ZJH 行 1：角度顺逆 z = (P10−P11)×(P11−P9)，z>0 为「先顺后逆」OK
    eval.dRotateCross = cross(arrP[10] - arrP[11], arrP[11] - arrP[9]);
    eval.bRotateOk = (eval.dRotateCross > 0.0);  // 20261005 ZJH 先顺后逆 OK
    // 20261005 ZJH 行 2：X 步长 {x3−x4, x4−x5, x7−x8, x8−x1, x0−x2, x0−x6} 取绝对值后的极差
    const double arrX[] = {std::fabs(arrP[3].dX - arrP[4].dX), std::fabs(arrP[4].dX - arrP[5].dX), std::fabs(arrP[7].dX - arrP[8].dX),
                           std::fabs(arrP[8].dX - arrP[1].dX), std::fabs(arrP[0].dX - arrP[2].dX), std::fabs(arrP[0].dX - arrP[6].dX)};
    const double dXRange = rangeOf(std::begin(arrX), std::end(arrX), &eval.dXStepMax, &eval.dXStepMin);  // 20261005 ZJH 极差
    eval.bXStepOk = (dXRange <= kEvalPixelLimit);  // 20261005 ZJH ≤ L 为 OK
    // 20261005 ZJH 行 3：Y 步长 {y1−y2, y2−y3, y5−y6, y6−y7, y0−y4, y0−y8}
    const double arrY[] = {std::fabs(arrP[1].dY - arrP[2].dY), std::fabs(arrP[2].dY - arrP[3].dY), std::fabs(arrP[5].dY - arrP[6].dY),
                           std::fabs(arrP[6].dY - arrP[7].dY), std::fabs(arrP[0].dY - arrP[4].dY), std::fabs(arrP[0].dY - arrP[8].dY)};
    const double dYRange = rangeOf(std::begin(arrY), std::end(arrY), &eval.dYStepMax, &eval.dYStepMin);  // 20261005 ZJH 极差
    eval.bYStepOk = (dYRange <= kEvalPixelLimit);  // 20261005 ZJH ≤ L 为 OK
    // 20261005 ZJH 行 4：对角距离 P0P1、P0P3、P0P5、P0P7 的极差
    const double arrDiag[] = {distance(arrP[0], arrP[1]), distance(arrP[0], arrP[3]), distance(arrP[0], arrP[5]), distance(arrP[0], arrP[7])};
    const double dDiagRange = rangeOf(std::begin(arrDiag), std::end(arrDiag), &eval.dDiagMax, &eval.dDiagMin);  // 20261005 ZJH 极差
    eval.bDiagOk = (dDiagRange <= kEvalPixelLimit);  // 20261005 ZJH ≤ L 为 OK
    // 20261005 ZJH 行 5：D 走位距离 P10P11、P9P11 的极差
    const double arrD[] = {distance(arrP[10], arrP[11]), distance(arrP[9], arrP[11])};
    double dDMax = 0.0;  // 20261005 ZJH 最大值（只为调用 rangeOf）
    double dDMin = 0.0;  // 20261005 ZJH 最小值
    eval.dDMoveRange = rangeOf(std::begin(arrD), std::end(arrD), &dDMax, &dDMin);  // 20261005 ZJH 极差
    eval.bDMoveOk = (eval.dDMoveRange <= kEvalPixelLimit);  // 20261005 ZJH 先按距离判
    // 20261005 ZJH 距离 OK 才再看弦夹角；P9 或 P10 与 P11 重合时 BV 跳过角度项（DCE:466）
    const bool bP9Same = (arrP[9].dX == arrP[11].dX && arrP[9].dY == arrP[11].dY);     // 20261005 ZJH P9 == P11
    const bool bP10Same = (arrP[10].dX == arrP[11].dX && arrP[10].dY == arrP[11].dY);  // 20261005 ZJH P10 == P11
    // 20261005 ZJH 角度检查条件
    if (eval.bDMoveOk && !bP9Same && !bP10Same) {
        eval.bDChordChecked = true;  // 20261005 ZJH 算了弦夹角
        // 20261005 ZJH θ = ∠(P11→P10, P9→P11)：sfAngleLine2Line(L1110, L911) 取绝对值
        eval.dDChordDeg = angleBetweenDeg(arrP[10] - arrP[11], arrP[11] - arrP[9]);
        // 20261005 ZJH ||θ| − Δθ| > 2° 为 NG（Δθ 取参数原值，DCE:476）
        if (std::fabs(std::fabs(eval.dDChordDeg) - poseStep.dDeg) > kEvalAngleLimitDeg) {
            eval.bDMoveOk = false;  // 20261005 ZJH 角度走位不准
        }
    }
    // 20261005 ZJH 行 6：起终点 |x11−x0|、|y11−y0| 都 < L
    eval.dStartEndDx = std::fabs(arrP[11].dX - arrP[0].dX);  // 20261005 ZJH X 差
    eval.dStartEndDy = std::fabs(arrP[11].dY - arrP[0].dY);  // 20261005 ZJH Y 差
    eval.bStartEndOk = (eval.dStartEndDx < kEvalPixelLimit && eval.dStartEndDy < kEvalPixelLimit);  // 20261005 ZJH 严格小于
    // 20261005 ZJH 行 7：|P0P2|/|P1P2| 对比 Δx/Δy
    const double d02 = distance(arrP[0], arrP[2]);  // 20261005 ZJH |P0P2|
    const double d12 = distance(arrP[1], arrP[2]);  // 20261005 ZJH |P1P2|
    // 20261005 ZJH 分母为 0 时不可算，BV 判 NG（「移动范围过小」）
    if (d12 != 0.0 && poseStep.dY != 0.0) {
        eval.bRatioValid = true;                            // 20261005 ZJH 可算
        eval.dImageRatio = d02 / d12;                       // 20261005 ZJH 图像比
        eval.dStepRatio = poseStep.dX / poseStep.dY;        // 20261005 ZJH 步长比
        eval.bRatioOk = (std::fabs(eval.dStepRatio - eval.dImageRatio) <= kEvalRatioLimit);  // 20261005 ZJH 差 ≤ 0.05
    } else {                       // 20261031 ZJH 分母为 0：不可算
        eval.bRatioValid = false;  // 20261005 ZJH 不可算
        eval.bRatioOk = false;     // 20261005 ZJH NG
    }
    // 20261005 ZJH 行 8：12 点 X、Y 极差（只显示）
    double arrAllX[kCalibMovePointCount] = {};  // 20261005 ZJH 全部 X
    double arrAllY[kCalibMovePointCount] = {};  // 20261005 ZJH 全部 Y
    // 20261005 ZJH 拷出坐标
    for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibMovePointCount); ++k) {
        arrAllX[k] = arrP[k].dX;  // 20261005 ZJH X
        arrAllY[k] = arrP[k].dY;  // 20261005 ZJH Y
    }
    double dTmpMax = 0.0;  // 20261005 ZJH 占位
    double dTmpMin = 0.0;  // 20261005 ZJH 占位
    eval.dRangeX = rangeOf(std::begin(arrAllX), std::end(arrAllX), &dTmpMax, &dTmpMin);  // 20261005 ZJH X 极差
    eval.dRangeY = rangeOf(std::begin(arrAllY), std::end(arrAllY), &dTmpMax, &dTmpMin);  // 20261005 ZJH Y 极差
    // 20261005 ZJH 行 9：h0/h4 ∈ [0.95, 1.05]（NaN 判 NG，BV 判 OK——只影响显示的【修】）
    eval.dH0OverH4 = arrH[0] / arrH[4];
    // 20261031 ZJH 比值有限且落在上下限之间才算 OK
    eval.bScaleOk = std::isfinite(eval.dH0OverH4) && eval.dH0OverH4 >= kEvalScaleLow && eval.dH0OverH4 <= kEvalScaleHigh;
    // 20261005 ZJH 行 13：旋转中心误差 |x| ≤ 5|h0| 且 |y| ≤ 5|h4|（约 5 px，DCE:1327）
    eval.vRefineOffset = info.vRefineOffset;
    // 20261031 ZJH 求精修正量任一轴超过约 5 像素对应的平台距离就判 NG
    eval.bRefineOk = !(std::fabs(info.vRefineOffset.dX) > kEvalRefineFactor * std::fabs(arrH[0]) ||
                       std::fabs(info.vRefineOffset.dY) > kEvalRefineFactor * std::fabs(arrH[4]));
    // 20261005 ZJH 行 14：像素分辨率 ½(√(h0²+h1²) + √(h3²+h4²))
    eval.dResolution = (std::sqrt(arrH[0] * arrH[0] + arrH[1] * arrH[1]) + std::sqrt(arrH[3] * arrH[3] + arrH[4] * arrH[4])) / 2.0;
    // 20261005 ZJH 行 15：轴夹角 ½[atan2(h0,h1) + atan2(h4,−h3)]（弧度）
    eval.dAxisAngleRad = (std::atan2(arrH[0], arrH[1]) + std::atan2(arrH[4], -arrH[3])) / 2.0;
    // 20261005 ZJH 行 16：给了图像尺寸才算视野
    if (pImageSize != nullptr) {
        eval.bHasFov = true;                              // 20261005 ZJH 有视野
        eval.dFovX = pImageSize->dX * eval.dResolution;   // 20261005 ZJH 宽 × r
        eval.dFovY = pImageSize->dY * eval.dResolution;   // 20261005 ZJH 高 × r
    }
    *pOut = eval;            // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH XYD 九点标定诊断：方向、范围、首尾、步长、转角五项，汇总异常数
AlignStatus diagnoseCalibXyd(const CalibInfo& info, double dStepDeg, const Vec2* pTrainImageSize, bool bPickShareXY,
                             CalibDiagnosis* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const auto& arrP = info.arrObjectImg;  // 20261005 ZJH P0..P11
    CalibDiagnosis diag;                // 20261005 ZJH 结果
    // 20261005 ZJH ① 九宫格初始方向 θ0 = ∠(P0→P1) 须在 (0°, 90°)
    const Vec2 vDir = arrP[1] - arrP[0];  // 20261005 ZJH P0→P1
    // 20261005 ZJH 零向量：BV Angle() 失败，记「没有标定信息」
    if (vDir.dX == 0.0 && vDir.dY == 0.0) {
        diag.bHasStartDirection = false;  // 20261005 ZJH 无方向
        diag.bStartDirectionErr = true;   // 20261005 ZJH 记一项异常
    } else {  // 20261031 ZJH 有方向时再判角度范围
        diag.bHasStartDirection = true;                         // 20261005 ZJH 有方向
        diag.dStartDirectionDeg = lineAngleDeg(arrP[0], arrP[1]);     // 20261005 ZJH θ0（度）
        // 20261005 ZJH ≤0 或 ≥90 为「九宫格移动方向错误」
        diag.bStartDirectionErr = (diag.dStartDirectionDeg <= 0.0 || diag.dStartDirectionDeg >= 90.0);
    }
    // 20261005 ZJH ② 训练图存在时，前 9 点 X/Y 极差 ≥ 图宽/高的 25%
    if (pTrainImageSize != nullptr && pTrainImageSize->dX > 0.0 && pTrainImageSize->dY > 0.0) {
        diag.bRangeChecked = true;  // 20261005 ZJH 做了这项检查
        double dMinX = 10000.0;     // 20261005 ZJH BV 初值 10000（DCR:224），照抄
        double dMinY = 10000.0;     // 20261005 ZJH 同上
        double dMaxX = 0.0;         // 20261005 ZJH BV 初值 0，照抄
        double dMaxY = 0.0;         // 20261005 ZJH 同上
        // 20261005 ZJH 前 9 个走位点
        for (std::size_t k = 0; k < static_cast<std::size_t>(kCalibFitPointCount); ++k) {
            dMaxX = std::max(arrP[k].dX, dMaxX);  // 20261005 ZJH X 最大
            dMaxY = std::max(arrP[k].dY, dMaxY);  // 20261005 ZJH Y 最大
            dMinX = std::min(arrP[k].dX, dMinX);  // 20261005 ZJH X 最小
            dMinY = std::min(arrP[k].dY, dMinY);  // 20261005 ZJH Y 最小
        }
        diag.dRangeRatioX = (dMaxX - dMinX) / pTrainImageSize->dX;  // 20261005 ZJH 横向占比
        diag.dRangeRatioY = (dMaxY - dMinY) / pTrainImageSize->dY;  // 20261005 ZJH 纵向占比
        diag.bRangeTooSmall = (diag.dRangeRatioX < kDiagRangeRatio || diag.dRangeRatioY < kDiagRangeRatio);  // 20261005 ZJH 任一 < 25%
    }
    // 20261005 ZJH ③ 非「拾取 + 相机共享 XY」时首尾点距离 ≤ 4 px
    if (!bPickShareXY) {
        diag.bStartEndChecked = true;                         // 20261005 ZJH 做了这项检查
        diag.dStartEndDist = distance(arrP[0], arrP[11]);           // 20261005 ZJH |P0P11|
        diag.bStartEndErr = (diag.dStartEndDist > kDiagStartEndPx);  // 20261005 ZJH > 4 px 报警
    }
    // 20261005 ZJH ④ 九宫格步长：X 组 {|x1−x8|, |x4−x3|, |x5−x4|, |x8−x7|}、Y 组 {|y2−y1|, |y3−y2|, |y6−y5|, |y7−y6|}
    const double arrGx[] = {std::fabs(arrP[1].dX - arrP[8].dX), std::fabs(arrP[4].dX - arrP[3].dX), std::fabs(arrP[5].dX - arrP[4].dX),
                            std::fabs(arrP[8].dX - arrP[7].dX)};
    // 20261031 ZJH Y 组四个步长的绝对值
    const double arrGy[] = {std::fabs(arrP[2].dY - arrP[1].dY), std::fabs(arrP[3].dY - arrP[2].dY), std::fabs(arrP[6].dY - arrP[5].dY),
                            std::fabs(arrP[7].dY - arrP[6].dY)};
    double dGMax = 0.0;  // 20261005 ZJH 占位
    double dGMin = 0.0;  // 20261005 ZJH 占位
    diag.dXStepSpread = rangeOf(std::begin(arrGx), std::end(arrGx), &dGMax, &dGMin);  // 20261005 ZJH X 组极差
    diag.dYStepSpread = rangeOf(std::begin(arrGy), std::end(arrGy), &dGMax, &dGMin);  // 20261005 ZJH Y 组极差
    diag.bStepErr = (diag.dXStepSpread > kDiagStepSpreadPx || diag.dYStepSpread > kDiagStepSpreadPx);  // 20261005 ZJH 任一 > 3 px
    // 20261005 ZJH ⑤ 旋转角：外接圆心 c(P9, P10, P11)，a1 = SN(∠(P11−c → P9−c))、a2 = SN(∠(P11−c → P10−c))
    Vec2 vCenter;  // 20261005 ZJH 外接圆心
    // 20261005 ZJH 三点共线时 BV 跳过该项
    if (circumCenter(arrP[9], arrP[10], arrP[11], &vCenter)) {
        diag.bRotateChecked = true;   // 20261005 ZJH 做了这项检查
        diag.vRotateCenter = vCenter;  // 20261005 ZJH 记圆心
        const Vec2 vLine0 = arrP[11] - vCenter;  // 20261005 ZJH c → P11
        // 20261005 ZJH 有向角再 SignedNorm 到 [−180, 180)（scDegree(…).SignedNorm()）
        diag.dAngle1Deg = signedNormDeg(angleBetweenDeg(vLine0, arrP[9] - vCenter));
        diag.dAngle2Deg = signedNormDeg(angleBetweenDeg(vLine0, arrP[10] - vCenter));  // 20261031 ZJH a2：P11 到 P10 的转角
        const double dParam = std::fabs(dStepDeg);  // 20261005 ZJH 设定旋转角取绝对值
        // 20261005 ZJH a1 < −1° 或 a2 > 1°：旋转方向有误或角度过小
        if (diag.dAngle1Deg < -kDiagRotateDirDeg || diag.dAngle2Deg > kDiagRotateDirDeg) {
            diag.bRotateDirectionErr = true;  // 20261005 ZJH 方向错误
        } else if (std::fabs(std::fabs(diag.dAngle1Deg) - dParam) > kDiagRotateAngleDeg ||  // 20261031 ZJH 方向对，再看转角与设定差多少
                   std::fabs(std::fabs(diag.dAngle2Deg) - dParam) > kDiagRotateAngleDeg) {
            diag.bRotateAngleErr = true;  // 20261005 ZJH 「与标定参数差异超过 0.2°」
        }
    }
    // 20261005 ZJH 汇总异常项（与 BV nKeyItem 计数口径一致：每条检查至多一项）
    diag.nKeyProblems = (diag.bStartDirectionErr ? 1 : 0) + (diag.bRangeTooSmall ? 1 : 0) + (diag.bStartEndErr ? 1 : 0) +
                        (diag.bStepErr ? 1 : 0) + ((diag.bRotateDirectionErr || diag.bRotateAngleErr) ? 1 : 0);
    *pOut = diag;            // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

}  // namespace quartz::align
