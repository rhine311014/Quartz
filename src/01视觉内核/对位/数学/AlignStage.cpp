// 20261011 ZJH Q4-T1 运控平台构型的严格正逆解（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §1；
// 公式、方向约定与已登记的【修】见 AlignStage.h 文件头）。
//
// UVW 正解的统一写法：取一对同类轴（X1X2Y / X1X2Y1Y2 用 X1、X2；XY1Y2 用 Y1、Y2），两读数之差 d 只与转角有关。
// 把 Y 类对写成 X 类的形状——X 类 (P, Q) = (ΔA, ΔB)，Y 类 (P, Q) = (ΔB, −ΔA)，ΔA / ΔB 为两连接点 x / y 之差——
// 两种滑块的方程都成 P·g(θ) − Q·h(θ) = d：移动滑块 (g, h) = (cosθ − 1, sinθ)，固定滑块 (g, h) = (secθ − 1, tanθ)。
// 推导（X 类，Y 类同理）：移动滑块 u = (c−1)ax − s·ay + x，两轴相减 x 消掉；固定滑块 u = k·ax − t·ay + t·y + x，相减 x、y 都消掉。
#include "AlignStage.h"
#include "AlignAngle.h"   // rotateDeg：θXY 用平台坐标的旋转矩阵（[[cos, −sin], [sin, cos]]，D 顺时针为正）
#include <algorithm>      // std::max、std::min
#include <cmath>          // std::cos、sin、tan、sqrt、atan、atan2、acos、asin、fabs、hypot、isfinite
#include <limits>         // std::numeric_limits：「没有转折点」用 +∞
#include <vector>         // std::vector：候选根

namespace quartz::align {

namespace {

constexpr double kTiny = 1e-12;           // 20261011 ZJH 退化判据：系数近 0（连接点重合、P² ≈ Q² 等）
constexpr double kRootCheckRel = 1e-9;    // 20261011 ZJH 增根判据：代回平方前原式的相对残差
constexpr double kAngleSlackDeg = 1e-9;   // 20261011 ZJH 允许转角比较的余量：正好在边上的收

// 20261011 ZJH 实轴的方向种类：X 类沿平台 X、Y 类沿平台 Y
enum class AxisDir { X, Y };

// 20261011 ZJH UVW 构型的轴数
int uvwAxisCount(UvwLayout eLayout) {
    return eLayout == UvwLayout::X1X2Y1Y2 ? 4 : 3;   // 20261011 ZJH 四轴 4 根，其余 3 根
}

// 20261011 ZJH UVW 构型是不是认得的值（方案里读进来的整数可能不在枚举里）
bool uvwLayoutKnown(UvwLayout eLayout) {
    return eLayout == UvwLayout::X1X2Y || eLayout == UvwLayout::XY1Y2 || eLayout == UvwLayout::X1X2Y1Y2;   // 20261011 ZJH 三种
}

// 20261011 ZJH 第 nIndex 根轴的种类（轴序：X1X2Y = [X1, X2, Y]；XY1Y2 = [X, Y1, Y2]；X1X2Y1Y2 = [X1, X2, Y1, Y2]）
AxisDir uvwAxisDir(UvwLayout eLayout, int nIndex) {
    if (eLayout == UvwLayout::XY1Y2) return nIndex == 0 ? AxisDir::X : AxisDir::Y;   // 20261011 ZJH 只有第 0 根是 X 类
    return nIndex <= 1 ? AxisDir::X : AxisDir::Y;                                     // 20261011 ZJH 其余构型前两根是 X 类
}

// 20261011 ZJH 定转角用的那对同类轴：X1X2Y / X1X2Y1Y2 用 X1、X2（下标 0、1）；XY1Y2 用 Y1、Y2（下标 1、2）
void uvwThetaPair(UvwLayout eLayout, int* pnFirst, int* pnSecond) {
    const bool bYPair = (eLayout == UvwLayout::XY1Y2);   // 20261011 ZJH XY1Y2 角色对调
    *pnFirst = bYPair ? 1 : 0;                           // 20261011 ZJH 第一根
    *pnSecond = bYPair ? 2 : 1;                          // 20261011 ZJH 第二根
}

// 20261011 ZJH 同类两轴之差方程的系数：X 类 (P, Q) = (ΔA, ΔB)；Y 类 (P, Q) = (ΔB, −ΔA)（见文件头）
void pairCoeffs(AxisDir eDir, const Vec2& a1, const Vec2& a2, double* pdP, double* pdQ) {
    const double dA = a1.dX - a2.dX;   // 20261011 ZJH 两连接点 x 之差
    const double dB = a1.dY - a2.dY;   // 20261011 ZJH 两连接点 y 之差
    if (eDir == AxisDir::X) {          // 20261011 ZJH X 类：原样
        *pdP = dA;                     // 20261031 ZJH P 取两连接点 x 之差
        *pdQ = dB;                     // 20261031 ZJH Q 取两连接点 y 之差
    } else {                           // 20261011 ZJH Y 类：w = s·ax + (c−1)ay + y = (c−1)·ay − s·(−ax) + y，换成 X 类的形状
        *pdP = dB;                     // 20261031 ZJH P 取两连接点 y 之差
        *pdQ = -dA;                    // 20261031 ZJH Q 取 x 之差的相反数
    }
}

// 20261011 ZJH 单根轴的逆解值（算法方向：x、y mm，θ 弧度），未乘 σ
double uvwAxisValue(UvwSlider eSlider, AxisDir eDir, const Vec2& a, double dX, double dY, double dTh) {
    if (eSlider == UvwSlider::Moving) {                                  // 20261011 ZJH 移动滑块：转动副在台面上
        const double dC = std::cos(dTh);                                 // 20261011 ZJH cosθ
        const double dS = std::sin(dTh);                                 // 20261011 ZJH sinθ
        if (eDir == AxisDir::X) return (dC - 1.0) * a.dX - dS * a.dY + dX;   // 20261011 ZJH u = (c−1)ax − s·ay + x
        return dS * a.dX + (dC - 1.0) * a.dY + dY;                           // 20261011 ZJH w = s·ax + (c−1)ay + y
    }
    const double dT = std::tan(dTh);                                     // 20261011 ZJH tanθ
    const double dK = 1.0 / std::cos(dTh) - 1.0;                         // 20261011 ZJH k = secθ − 1
    if (eDir == AxisDir::X) return dK * a.dX - dT * a.dY + dT * dY + dX;     // 20261011 ZJH u = k·ax − t·ay + t·y + x
    return dT * a.dX + dK * a.dY - dT * dX + dY;                             // 20261011 ZJH w = t·ax + k·ay − t·x + y
}

// 20261011 ZJH 方程 P·g(θ) − Q·h(θ) = d 在 (−90°, 90°) 里的转折点 |θ*|（度）：导数为 0 处。没有转折点返回 +∞。
//   移动滑块 f = P·cosθ − Q·sinθ，f' = −P·sinθ − Q·cosθ = 0 → tanθ* = −Q / P（P ≈ 0 时在 ±90°，开区间里没有）；
//   固定滑块 f = P·secθ − Q·tanθ，f' = sec²θ·(P·sinθ − Q) = 0 → sinθ* = Q / P（|Q / P| ≥ 1 时没有）。
// 转折点落在允许转角内，同一个 d 在允许转角里可能对应两个转角——正解不唯一（validateStageParam 拒）
double turningPointDeg(UvwSlider eSlider, double dP, double dQ) {
    constexpr double kInf = std::numeric_limits<double>::infinity();   // 20261011 ZJH 没有转折点
    if (std::fabs(dP) < kTiny) return kInf;                           // 20261011 ZJH P ≈ 0：两种滑块都单调
    if (eSlider == UvwSlider::Moving) return std::fabs(std::atan(-dQ / dP)) * 180.0 / kPi;   // 20261011 ZJH 移动滑块
    const double dRatio = dQ / dP;                                     // 20261011 ZJH 固定滑块 sinθ* = Q / P
    if (std::fabs(dRatio) >= 1.0) return kInf;                         // 20261011 ZJH 超出 sin 的值域：没有转折点
    return std::fabs(std::asin(dRatio)) * 180.0 / kPi;                 // 20261011 ZJH 返回 |θ*|（度）
}

// 20261011 ZJH 解 P·g(θ) − Q·h(θ) = d 在 (−90°, 90°) 里的全部实根（弧度，已剔增根）
std::vector<double> solvePairTheta(UvwSlider eSlider, double dP, double dQ, double dD) {
    std::vector<double> vecRoots;   // 20261011 ZJH 实根
    const double dRhs = dD + dP;    // 20261011 ZJH 右边：P·cosθ − Q·sinθ = d + P（或 P·secθ − Q·tanθ = d + P）
    if (eSlider == UvwSlider::Moving) {         // 20261031 ZJH 移动滑块：化成余弦形式直接求
        // 20261011 ZJH R·cos(θ + φ) = d + P，R = √(P² + Q²)、φ = atan2(Q, P)：两个解 θ = −φ ± acos(r)，没有平方、不会有增根
        const double dR = std::hypot(dP, dQ);   // 20261011 ZJH 振幅（参数校验已保证 > 0）
        if (dR < kTiny) return vecRoots;        // 20261011 ZJH 防御：连接点重合
        double dCos = dRhs / dR;                // 20261011 ZJH r
        if (std::fabs(dCos) > 1.0 + 1e-12) return vecRoots;   // 20261011 ZJH |r| > 1：无实根
        dCos = std::max(-1.0, std::min(1.0, dCos));            // 20261011 ZJH 舍入误差夹回 [−1, 1]
        const double dPhi = std::atan2(dQ, dP);                // 20261011 ZJH φ
        const double dAcos = std::acos(dCos);                  // 20261011 ZJH acos(r) ∈ [0, π]
        for (double dTh : {-dPhi + dAcos, -dPhi - dAcos}) {    // 20261011 ZJH 两个解
            dTh = std::atan2(std::sin(dTh), std::cos(dTh));    // 20261011 ZJH 规范到 (−π, π]
            if (std::cos(dTh) > kTiny) vecRoots.push_back(dTh);   // 20261011 ZJH 只要 |θ| < 90°（UVW 的物理范围）
        }
        return vecRoots;   // 20261011 ZJH 返回
    }
    // 20261011 ZJH 固定滑块：P·secθ − Q·tanθ = d + P，|θ| < 90° 时 secθ = √(1 + t²)
    if (std::fabs(dP) < kTiny) {                       // 20261011 ZJH P ≈ 0：−Q·t = d → t = −d / Q（一次方程，唯一）
        if (std::fabs(dQ) < kTiny) return vecRoots;    // 20261011 ZJH 防御：连接点重合
        vecRoots.push_back(std::atan(-dD / dQ));       // 20261011 ZJH θ = atan(t)
        return vecRoots;                        // 20261031 ZJH 只有这一个根
    }
    // 20261011 ZJH 平方：P²(1 + t²) = (d + P + Q·t)² → (P² − Q²)t² − 2(d+P)Q·t + P² − (d+P)² = 0
    const double dA = dP * dP - dQ * dQ;        // 20261011 ZJH 二次项系数
    const double dB = -2.0 * dRhs * dQ;         // 20261011 ZJH 一次项系数
    const double dC = dP * dP - dRhs * dRhs;    // 20261011 ZJH 常数项
    std::vector<double> vecT;                   // 20261011 ZJH 平方后方程的根（含可能的增根）
    const double dScale = std::max({dP * dP, dQ * dQ, 1.0});   // 20261011 ZJH 判「二次项退化」的量级
    if (std::fabs(dA) < kTiny * dScale) {       // 20261011 ZJH P² ≈ Q²：退成一次方程 b·t + c = 0
        if (std::fabs(dB) < kTiny) return vecRoots;   // 20261011 ZJH 一次项也没有：无解
        vecT.push_back(-dC / dB);                     // 20261031 ZJH 一次方程的唯一根
    } else {  // 20261031 ZJH 真正的二次方程
        double dDisc = dB * dB - 4.0 * dA * dC;       // 20261011 ZJH 判别式
        if (dDisc < 0.0) {  // 20261031 ZJH 判别式为负
            if (dDisc > -1e-12 * dB * dB) dDisc = 0.0;   // 20261011 ZJH 重根被舍入成微小负数：按 0
            else return vecRoots;                        // 20261011 ZJH 无实根（BV 在这里直接 return、不写输出，X-06）
        }
        // 20261011 ZJH 数值稳定的求根：q = −½(b + sgn(b)·√Δ)，t1 = q / a、t2 = c / q（避免两数相近相减）
        const double dSq = std::sqrt(dDisc);                       // 20261011 ZJH √Δ
        const double dQq = -0.5 * (dB + (dB >= 0.0 ? dSq : -dSq));  // 20261011 ZJH q
        vecT.push_back(dQq / dA);                                   // 20261011 ZJH 一个根
        if (std::fabs(dQq) > kTiny) vecT.push_back(dC / dQq);       // 20261011 ZJH 另一个根（q ≈ 0 时两根都是 0，已在上面）
    }
    // 20261031 ZJH 逐个候选根代回原式核对
    for (double dT : vecT) {
        // 20261011 ZJH 代回平方前的原式剔增根：P·√(1 + t²) = d + P + Q·t（BV「取 |t| 小」可能选到增根）
        const double dLhs = dP * std::sqrt(1.0 + dT * dT);   // 20261011 ZJH 左边
        const double dRhsT = dRhs + dQ * dT;                 // 20261011 ZJH 右边
        const double dTol = kRootCheckRel * std::max({1.0, std::fabs(dLhs), std::fabs(dRhsT)});   // 20261011 ZJH 相对容差
        if (std::fabs(dLhs - dRhsT) <= dTol) vecRoots.push_back(std::atan(dT));   // 20261011 ZJH 真根
    }
    return vecRoots;   // 20261011 ZJH 返回
}

// 20261011 ZJH 一个 double 是否有限
bool finite(double d) { return std::isfinite(d); }

// 20261011 ZJH 一个位姿的三个分量是否都有限
bool poseFinite(const Pose& p) { return finite(p.dX) && finite(p.dY) && finite(p.dDeg); }

// 20261011 ZJH UVW 逆解（参数已校验）
AlignStatus uvwInverse(const UvwParam& u, const Pose& pose, AxisVec* pOut, double dSlackDeg) {
    // 20261011 ZJH 奇点防护（X-05【修】）。20261012 ZJH Q4 评审 A-3：dSlackDeg = 读回来的位姿多收的余量（下发目标为 0）
    if (std::fabs(pose.dDeg) > u.dMaxDeg + kAngleSlackDeg + dSlackDeg) return AlignStatus::OutOfRange;
    const double dX = pose.dX;                       // 20261011 ZJH 算法方向 x = X0
    const double dY = -pose.dY;                      // 20261011 ZJH y = −Y0（算法方向 Y 向上）
    const double dTh = -pose.dDeg * kPiBv / 180.0;   // 20261011 ZJH θ = −D0·π̃/180（逆时针为正；BV 截断 π）
    AxisVec out;                                     // 20261011 ZJH 先算到临时量，成了再写
    out.nCount = uvwAxisCount(u.eLayout);            // 20261011 ZJH 轴数
    for (int i = 0; i < out.nCount; ++i) {           // 20261011 ZJH 逐轴
        const UvwAxis& ax = u.arrAxis[static_cast<std::size_t>(i)];   // 20261011 ZJH 这根轴
        const double dV = uvwAxisValue(u.eSlider, uvwAxisDir(u.eLayout, i), ax.vLink, dX, dY, dTh);   // 20261011 ZJH 未乘 σ
        out.arrV[static_cast<std::size_t>(i)] = dV * ax.nSigma;   // 20261011 ZJH 最后乘 σ
        if (!finite(out.arrV[static_cast<std::size_t>(i)])) return AlignStatus::NonFinite;   // 20261011 ZJH 防御
    }
    *pOut = out;              // 20261011 ZJH 成了才写
    return AlignStatus::Ok;   // 20261011 ZJH 成功
}

// 20261011 ZJH UVW 正解（参数已校验、轴数与有限性已核）
AlignStatus uvwForward(const UvwParam& u, const AxisVec& axes, Pose* pOut, StageForwardDiag* pDiag) {
    const int nCount = uvwAxisCount(u.eLayout);   // 20261011 ZJH 轴数
    std::array<double, kStageAxisMax> arrU{};     // 20261011 ZJH 乘过 σ 的读数（算法方向）
    for (int i = 0; i < nCount; ++i) {            // 20261031 ZJH 逐轴换算读数
        const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 轴下标
        arrU[k] = axes.arrV[k] * u.arrAxis[k].nSigma;   // 20261011 ZJH 正解开头乘 σ
    }
    int nA = 0, nB = 1;                       // 20261011 ZJH 定转角的那对轴
    uvwThetaPair(u.eLayout, &nA, &nB);        // 20261031 ZJH 按构型取出这对轴的下标
    double dP = 0.0, dQ = 0.0;                // 20261011 ZJH 方程系数
    // 20261031 ZJH 由这对轴的连接点得方程系数 P、Q
    pairCoeffs(uvwAxisDir(u.eLayout, nA), u.arrAxis[static_cast<std::size_t>(nA)].vLink, u.arrAxis[static_cast<std::size_t>(nB)].vLink, &dP, &dQ);
    // 20261031 ZJH 用两轴读数之差解出全部候选转角
    const std::vector<double> vecRoots = solvePairTheta(u.eSlider, dP, dQ, arrU[static_cast<std::size_t>(nA)] - arrU[static_cast<std::size_t>(nB)]);
    if (vecRoots.empty()) return AlignStatus::NoSolution;   // 20261011 ZJH 无实根：读数与机构参数对不上（X-06【修】）
    // 20261011 ZJH 允许转角内的根（参数校验保证转折点在允许转角外 → 至多一个；防御起见仍取 |θ| 最小）
    bool bHave = false;                       // 20261011 ZJH 找到没有
    double dTh = 0.0;                         // 20261011 ZJH 选中的转角（弧度，算法方向）
    for (double d : vecRoots) {               // 20261031 ZJH 逐个候选根筛选
        const double dDeg = std::fabs(d) * 180.0 / kPiBv;   // 20261011 ZJH |D0|（度）
        if (dDeg > u.dMaxDeg + kStageReadSlackDeg) continue;   // 20261011 ZJH 超出允许转角的不要（20261012 ZJH Q4 评审 A-3：读数量化与伺服跟随留余量）
        if (!bHave || std::fabs(d) < std::fabs(dTh)) dTh = d;  // 20261031 ZJH 首个或更小的根留下
        bHave = true;  // 20261031 ZJH 已找到至少一个
    }
    if (!bHave) return AlignStatus::OutOfRange;   // 20261011 ZJH 有实根但都超出允许转角：平台转过头了
    // 20261011 ZJH x、y：每根 X 类轴给一个「x + t·y = A_i」（移动滑块是「x = A_i」），每根 Y 类轴给一个「−t·x + y = B_j」（「y = B_j」）；
    // 同类方程系数相同，取平均即最小二乘（三轴时就是 BV 用一根 X 类 + 一根 Y 类）
    const double dC = std::cos(dTh);            // 20261011 ZJH cosθ
    const double dS = std::sin(dTh);            // 20261011 ZJH sinθ
    const double dT = std::tan(dTh);            // 20261011 ZJH tanθ
    const double dK = 1.0 / dC - 1.0;           // 20261011 ZJH secθ − 1
    double dSumA = 0.0, dSumB = 0.0;            // 20261011 ZJH 两类方程右边之和
    int nX = 0, nY = 0;                         // 20261011 ZJH 两类轴数
    // 20261011 ZJH 同类方程之间的分歧（最大 − 最小）：四轴时 = 第四根轴的实测与由其余三根推出的值之差。
    // 不能拿最小二乘之后的残差判——平均会把 Y2 的偏差平分到两根 Y 类轴上，残差只剩一半
    double dMinA = 0.0, dMaxA = 0.0, dMinB = 0.0, dMaxB = 0.0;
    int arrIdxA[kStageAxisMax] = {-1, -1, -1, -1};   // 20261012 ZJH Q4 评审 A-5：两类轴各自的下标（点名矛盾的那一类）
    int arrIdxB[kStageAxisMax] = {-1, -1, -1, -1};   // 20261031 ZJH Y 类轴的下标，未用到的位置为 −1
    for (int i = 0; i < nCount; ++i) {               // 20261031 ZJH 逐轴列方程，边界为轴数
        const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 轴下标
        const Vec2& a = u.arrAxis[k].vLink;     // 20261011 ZJH 连接点
        const bool bMoving = (u.eSlider == UvwSlider::Moving);  // 20261031 ZJH 是不是移动滑块
        if (uvwAxisDir(u.eLayout, i) == AxisDir::X) {           // 20261031 ZJH X 类轴给出一个 A 方程
            const double dAi = bMoving ? arrU[k] - (dC - 1.0) * a.dX + dS * a.dY : arrU[k] - dK * a.dX + dT * a.dY;   // 20261011 ZJH A_i
            arrIdxA[nX] = i;                         // 20261012 ZJH 记下标
            dMinA = (nX == 0) ? dAi : std::min(dMinA, dAi);     // 20261031 ZJH X 类的最小值
            dMaxA = (nX == 0) ? dAi : std::max(dMaxA, dAi);     // 20261031 ZJH X 类的最大值
            dSumA += dAi;  // 20261031 ZJH X 类求和，供取平均
            ++nX;          // 20261031 ZJH X 类轴数加一
        } else {           // 20261031 ZJH Y 类轴给出一个 B 方程
            const double dBj = bMoving ? arrU[k] - dS * a.dX - (dC - 1.0) * a.dY : arrU[k] - dT * a.dX - dK * a.dY;   // 20261011 ZJH B_j
            arrIdxB[nY] = i;                         // 20261012 ZJH 记下标
            dMinB = (nY == 0) ? dBj : std::min(dMinB, dBj);  // 20261031 ZJH Y 类的最小值
            dMaxB = (nY == 0) ? dBj : std::max(dMaxB, dBj);  // 20261031 ZJH Y 类的最大值
            dSumB += dBj;  // 20261031 ZJH Y 类求和，供取平均
            ++nY;          // 20261031 ZJH Y 类轴数加一
        }
    }
    // 20261011 ZJH 四轴：读数矛盾超门限就不解（三轴时按构造没有分歧：定转角的那对 A 相等、Y 类只有一根）
    if (nCount == 4 && !(std::max(dMaxA - dMinA, dMaxB - dMinB) <= u.dAgreeMm)) {   // 20261011 ZJH NaN 也落这里
        if (pDiag) {   // 20261012 ZJH Q4 评审 A-5：分歧大的那一类点名（四轴时定转角那对的分歧按构造为 0，矛盾落在另一类）
            const bool bB = (dMaxB - dMinB) >= (dMaxA - dMinA);                     // 20261031 ZJH Y 类分歧更大就点名 Y 类
            pDiag->dSpreadMm = bB ? dMaxB - dMinB : dMaxA - dMinA;                  // 20261031 ZJH 写出分歧量（mm）
            pDiag->nAxisA = bB ? arrIdxB[0] : arrIdxA[0];  // 20261031 ZJH 矛盾那一类的第一根轴
            pDiag->nAxisB = bB ? arrIdxB[1] : arrIdxA[1];  // 20261031 ZJH 矛盾那一类的第二根轴
        }
        return AlignStatus::Inconsistent;                  // 20261031 ZJH 四根轴的读数互相矛盾
    }
    const double dMeanA = dSumA / nX;   // 20261011 ZJH 构型保证两类轴都至少一根
    const double dMeanB = dSumB / nY;   // 20261031 ZJH Y 类方程的平均
    double dX = 0.0, dY = 0.0;          // 20261011 ZJH 算法方向的平移
    if (u.eSlider == UvwSlider::Moving) {  // 20261031 ZJH 移动滑块
        dX = dMeanA;                    // 20261011 ZJH 移动滑块：x、y 直接是平均
        dY = dMeanB;                    // 20261031 ZJH Y 方向平移
    } else {  // 20261031 ZJH 固定滑块
        dX = (dMeanA - dT * dMeanB) / (1.0 + dT * dT);   // 20261011 ZJH 固定滑块：解 [1 t; −t 1]·(x, y) = (A, B)
        dY = (dMeanB + dT * dMeanA) / (1.0 + dT * dT);   // 20261031 ZJH 解二元一次方程组得 y
    }
    const Pose out{dX, -dY, -dTh * 180.0 / kPiBv};   // 20261011 ZJH 出口反做：X0 = x、Y0 = −y、D0 = −θ·180/π̃
    if (!poseFinite(out)) return AlignStatus::NonFinite;   // 20261011 ZJH 防御
    *pOut = out;              // 20261011 ZJH 成了才写
    return AlignStatus::Ok;   // 20261011 ZJH 成功
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261011 ZJH 参数与轴信息
// ---------------------------------------------------------------------------

UvwParam uvwDefaultParam(UvwLayout eLayout) {
    UvwParam p;            // 20261011 ZJH 固定滑块、允许转角 10°、四轴门限 0.05 mm、σ 全 +1
    p.eLayout = eLayout;   // 20261011 ZJH 构型
    switch (eLayout) {     // 20261011 ZJH 连接点照 BV vsUVW.h（按本库轴序）
    case UvwLayout::X1X2Y:   // 20261031 ZJH 两个 X 类、一个 Y 类
        // 20261031 ZJH 各轴连接点，第四项不用
        p.arrAxis = {UvwAxis{Vec2{67.5, -57.0}, 1}, UvwAxis{Vec2{67.5, 57.0}, 1}, UvwAxis{Vec2{-57.0, 67.5}, 1}, UvwAxis{Vec2{0.0, 0.0}, 1}};
        break;
    case UvwLayout::XY1Y2:   // 20261011 ZJH BV 列序 Y1、Y2、X → 本库 [X, Y1, Y2]
        // 20261031 ZJH 各轴连接点，第四项不用
        p.arrAxis = {UvwAxis{Vec2{70.0, -78.5}, 1}, UvwAxis{Vec2{-78.5, 79.0}, 1}, UvwAxis{Vec2{78.5, 79.0}, 1}, UvwAxis{Vec2{0.0, 0.0}, 1}};
        break;
    case UvwLayout::X1X2Y1Y2:  // 20261031 ZJH 两个 X 类、两个 Y 类
        // 20261031 ZJH 四根轴的连接点
        p.arrAxis = {UvwAxis{Vec2{67.5, -57.0}, 1}, UvwAxis{Vec2{-67.5, 57.0}, 1}, UvwAxis{Vec2{57.0, 67.5}, 1}, UvwAxis{Vec2{-57.0, -67.5}, 1}};
        break;
    }
    return p;   // 20261011 ZJH 返回
}

// 20261031 ZJH 平台构型的实轴根数
int stageAxisCount(const StageParam& param) {
    if (param.eKind == StageKind::Uvw) return uvwAxisCount(param.uvw.eLayout);   // 20261011 ZJH UVW：3 或 4
    return 3;                                                                     // 20261011 ZJH XYθ、θXY：3 根
}

// 20261031 ZJH 第 nIndex 根实轴是否沿平台 X 方向
bool stageAxisAlongX(const StageParam& param, int nIndex) {
    if (nIndex < 0 || nIndex >= stageAxisCount(param)) return false;                                  // 20261012 ZJH 越界
    if (param.eKind == StageKind::Uvw) return uvwAxisDir(param.uvw.eLayout, nIndex) == AxisDir::X;   // 20261012 ZJH UVW：按构型
    return nIndex == 0;                                                                               // 20261012 ZJH XYθ / θXY：只有第 0 根沿 X
}

// 20261031 ZJH 第 nIndex 根实轴给界面看的轴名，越界或不认得返回空串
std::string stageAxisName(const StageParam& param, int nIndex) {
    if (nIndex < 0 || nIndex >= stageAxisCount(param)) return std::string();   // 20261011 ZJH 越界：空串
    switch (param.eKind) {  // 20261031 ZJH 按平台种类给名字
    case StageKind::Xyd: {  // 20261031 ZJH XYθ 平台
        static const char* const s_arr[] = {"X", "Y", "D"};   // 20261011 ZJH XYθ
        return s_arr[nIndex];  // 20261031 ZJH 返回第 nIndex 个名字
    }
    case StageKind::Dxy: {     // 20261031 ZJH θXY 平台
        static const char* const s_arr[] = {"X", "Y", "θ"};   // 20261011 ZJH θXY
        return s_arr[nIndex];  // 20261031 ZJH 返回第 nIndex 个名字
    }
    case StageKind::Robot: {   // 20261031 ZJH 机械手
        static const char* const s_arr[] = {"X", "Y", "Rz"};   // 20261012 ZJH Q9a 机械手（控制器的轴名）
        return s_arr[nIndex];  // 20261031 ZJH 返回第 nIndex 个名字
    }
    case StageKind::Uvw:       // 20261031 ZJH UVW 按构型给名字，见下
        break;
    }
    switch (param.uvw.eLayout) {  // 20261031 ZJH UVW 按构型给名字
    case UvwLayout::X1X2Y: {      // 20261031 ZJH 两个 X 类、一个 Y 类
        static const char* const s_arr[] = {"X1", "X2", "Y"};  // 20261031 ZJH X1X2Y 的轴名
        return s_arr[nIndex];     // 20261031 ZJH 返回第 nIndex 个名字
    }
    case UvwLayout::XY1Y2: {      // 20261031 ZJH 一个 X 类、两个 Y 类
        static const char* const s_arr[] = {"X", "Y1", "Y2"};  // 20261031 ZJH XY1Y2 的轴名
        return s_arr[nIndex];     // 20261031 ZJH 返回第 nIndex 个名字
    }
    case UvwLayout::X1X2Y1Y2: {   // 20261031 ZJH 四轴构型
        static const char* const s_arr[] = {"X1", "X2", "Y1", "Y2"};  // 20261031 ZJH X1X2Y1Y2 的轴名
        return s_arr[nIndex];     // 20261031 ZJH 返回第 nIndex 个名字
    }
    }
    return std::string();   // 20261011 ZJH 不认得的构型
}

// 20261031 ZJH 第 nIndex 根实轴是不是角度轴
bool stageAxisIsAngle(const StageParam& param, int nIndex) {
    if (param.eKind == StageKind::Uvw) return false;   // 20261011 ZJH UVW 全是直线轴
    return nIndex == 2;                                // 20261011 ZJH XYθ 的 D、θXY 的 θ
}

// 20261031 ZJH 输出 UVW 定转角用的那对轴的下标，不是 UVW 时都为 −1
void stageThetaPair(const StageParam& param, int* pnFirst, int* pnSecond) {
    int nA = -1, nB = -1;   // 20261011 ZJH 不是 UVW：没有这对
    if (param.eKind == StageKind::Uvw && uvwLayoutKnown(param.uvw.eLayout)) uvwThetaPair(param.uvw.eLayout, &nA, &nB);  // 20261031 ZJH UVW 且构型认得才取
    if (pnFirst) *pnFirst = nA;  // 20261031 ZJH 调用方要才写第一根
    if (pnSecond) *pnSecond = nB;  // 20261031 ZJH 调用方要才写第二根
}

// 20261031 ZJH UVW 正解的转折点角度（度），不是 UVW 返回 −1
double stageTurningPointDeg(const StageParam& param) {
    if (param.eKind != StageKind::Uvw || !uvwLayoutKnown(param.uvw.eLayout)) return -1.0;   // 20261012 ZJH 不是 UVW：没有这一说
    const UvwParam& u = param.uvw;  // 20261031 ZJH UVW 参数
    int nA = 0, nB = 1;   // 20261012 ZJH 定转角的那对轴
    uvwThetaPair(u.eLayout, &nA, &nB);           // 20261031 ZJH 按构型取这对轴
    double dP = 0.0, dQ = 0.0;                   // 20261031 ZJH 方程系数
    // 20261031 ZJH 由这对轴的连接点得方程系数 P、Q
    pairCoeffs(uvwAxisDir(u.eLayout, nA), u.arrAxis[static_cast<std::size_t>(nA)].vLink, u.arrAxis[static_cast<std::size_t>(nB)].vLink, &dP, &dQ);
    return turningPointDeg(u.eSlider, dP, dQ);   // 20261012 ZJH |θ*|（度）
}

// 20261031 ZJH 核平台参数是否合法，pnBadAxis 输出出问题的轴号，peIssue 输出问题种类
AlignStatus validateStageParam(const StageParam& param, int* pnBadAxis, StageParamIssue* peIssue) {
    // 20261011 ZJH 统一的失败出口：写问题轴与问题种类
    auto bad = [pnBadAxis, peIssue](int nAxis, StageParamIssue eIssue) {
        if (pnBadAxis) *pnBadAxis = nAxis;  // 20261031 ZJH 调用方要才写轴号
        if (peIssue) *peIssue = eIssue;     // 20261031 ZJH 调用方要才写问题种类
        return AlignStatus::InvalidArgument;         // 20261031 ZJH 统一返回参数非法
    };
    if (peIssue) *peIssue = StageParamIssue::None;   // 20261011 ZJH 先当合法
    switch (param.eKind) {        // 20261031 ZJH 按平台种类分别核
    case StageKind::Xyd:          // 20261031 ZJH XYθ 平台
        return AlignStatus::Ok;   // 20261011 ZJH XYθ 的轴向在逻辑平台参数里（PlatformParam::sign），这里没有要核的
    case StageKind::Dxy: {        // 20261031 ZJH θXY 平台
        const int arrSign[3] = {param.dxySign.nX, param.dxySign.nY, param.dxySign.nD};   // 20261011 ZJH 三根轴的轴向
        for (int i = 0; i < 3; ++i) {  // 20261031 ZJH 逐根核轴向
            if (arrSign[i] != 1 && arrSign[i] != -1) return bad(i, StageParamIssue::Sigma);   // 20261011 ZJH 只收 ±1
        }
        return AlignStatus::Ok;              // 20261031 ZJH θXY 合法
    }
    case StageKind::Robot: {                 // 20261031 ZJH 机械手
        const RobotParam& r = param.robot;   // 20261012 ZJH Q9a 机械手参数
        const int arrSign[3] = {r.sign.nX, r.sign.nY, r.sign.nD};   // 20261012 ZJH 控制器 X / Y / Rz 的方向
        for (int i = 0; i < 3; ++i) {        // 20261031 ZJH 逐根核轴向
            if (arrSign[i] != 1 && arrSign[i] != -1) return bad(i, StageParamIssue::Sigma);   // 20261012 ZJH 只收 ±1
        }
        // 20261012 ZJH 基座：有限且在 ±100000 mm 里（NaN 也拒）
        if (!(std::fabs(r.vBase.dX) <= kRobotBaseMaxMm) || !(std::fabs(r.vBase.dY) <= kRobotBaseMaxMm)) return bad(-1, StageParamIssue::RobotBase);
        // 20261012 ZJH 工作范围：0 ≤ 内半径 < 外半径 ≤ 5000（NaN 也拒）
        if (!(r.dRMin >= 0.0 && r.dRMin < r.dRMax && r.dRMax <= kRobotRangeMaxMm)) return bad(-1, StageParamIssue::RobotRange);
        return AlignStatus::Ok;  // 20261031 ZJH 机械手合法
    }
    case StageKind::Uvw:         // 20261031 ZJH UVW 留到下面核
        break;
    }
    // 20261011 ZJH 枚举 switch 不写 default（漏枚举值由 /w44062 报）；方案里读进来不认得的整数落到这里
    if (param.eKind != StageKind::Uvw) return bad(-1, StageParamIssue::Kind);
    const UvwParam& u = param.uvw;   // 20261011 ZJH UVW 参数
    if (!uvwLayoutKnown(u.eLayout)) return bad(-1, StageParamIssue::Layout);                                       // 20261011 ZJH 构型
    if (u.eSlider != UvwSlider::Fixed && u.eSlider != UvwSlider::Moving) return bad(-1, StageParamIssue::Slider);  // 20261011 ZJH 滑块
    if (!(u.dMaxDeg > 0.0 && u.dMaxDeg <= kUvwMaxDegLimit)) return bad(-1, StageParamIssue::MaxDeg);               // 20261011 ZJH 允许转角 (0, 45]（NaN 也拒）
    if (!(u.dAgreeMm >= kUvwAgreeMmMin && u.dAgreeMm <= kUvwAgreeMmLimit)) return bad(-1, StageParamIssue::AgreeMm);   // 20261011 ZJH 四轴门限（20261012 ZJH Q4 评审 A-4：[0.005, 10]）
    const int nCount = uvwAxisCount(u.eLayout);   // 20261011 ZJH 轴数
    for (int i = 0; i < nCount; ++i) {            // 20261031 ZJH 逐根核连接点与轴向，边界为轴数
        const UvwAxis& a = u.arrAxis[static_cast<std::size_t>(i)];  // 20261031 ZJH 这根轴的参数
        if (!finite(a.vLink.dX) || !finite(a.vLink.dY)) return bad(i, StageParamIssue::LinkNotFinite);   // 20261011 ZJH 连接点有限
        if (a.nSigma != 1 && a.nSigma != -1) return bad(i, StageParamIssue::Sigma);                       // 20261011 ZJH σ 只收 ±1
    }
    int nA = 0, nB = 1;   // 20261011 ZJH 定转角的那对轴
    uvwThetaPair(u.eLayout, &nA, &nB);  // 20261031 ZJH 按构型取这对轴
    double dP = 0.0, dQ = 0.0;          // 20261031 ZJH 方程系数
    // 20261031 ZJH 由这对轴的连接点得方程系数 P、Q
    pairCoeffs(uvwAxisDir(u.eLayout, nA), u.arrAxis[static_cast<std::size_t>(nA)].vLink, u.arrAxis[static_cast<std::size_t>(nB)].vLink, &dP, &dQ);
    // 20261011 ZJH 两连接点重合：定不出转角。20261012 ZJH Q4 评审 A-9：判据从 1e-12 mm 改成工程量 kUvwPairMinMm（再近转角对读数太不敏感）
    if (!(std::hypot(dP, dQ) >= kUvwPairMinMm)) return bad(nB, StageParamIssue::PairDegenerate);
    // 20261011 ZJH 正解唯一：转折点要落在允许转角之外（否则同一组读数在允许转角里对应两个转角）。
    // 20261012 ZJH Q4 评审 A-9：留余量——要超过 允许转角 + max(允许转角, 5°)：平台被推过允许转角、越过转折点时，镜像根不会落回允许转角里冒充
    if (turningPointDeg(u.eSlider, dP, dQ) <= u.dMaxDeg + std::max(u.dMaxDeg, kUvwUniqueMarginDeg)) return bad(nB, StageParamIssue::NotUnique);
    return AlignStatus::Ok;   // 20261011 ZJH 合法
}

// ---------------------------------------------------------------------------
// 20261011 ZJH 正逆解与轴增量
// ---------------------------------------------------------------------------

AlignStatus stageInverse(const StageParam& param, const Pose& pose, AxisVec* pOut, double dSlackDeg) {
    if (!pOut || !poseFinite(pose)) return AlignStatus::InvalidArgument;               // 20261011 ZJH 输出空 / 输入非有限
    if (!(dSlackDeg >= 0.0) || !finite(dSlackDeg)) return AlignStatus::InvalidArgument;   // 20261012 ZJH Q4 评审 A-3：余量非负有限（NaN 也拒）
    if (validateStageParam(param) != AlignStatus::Ok) return AlignStatus::InvalidArgument;   // 20261011 ZJH 参数非法
    switch (param.eKind) {  // 20261031 ZJH 按平台种类分别求
    case StageKind::Xyd: {                         // 20261011 ZJH XYθ：实轴就是虚拟轴
        AxisVec out;        // 20261031 ZJH 实轴量
        out.nCount = 3;     // 20261031 ZJH 三根轴
        out.arrV = {pose.dX, pose.dY, pose.dDeg, 0.0};  // 20261031 ZJH X、Y、D 原样，第四项不用
        *pOut = out;        // 20261031 ZJH 写出
        return AlignStatus::Ok;                    // 20261031 ZJH 成功
    }
    case StageKind::Dxy: {                         // 20261011 ZJH θXY：(Xp, Yp) = R(−D)·(x, y)，Dp = D；轴量 = s ⊙ 平台量
        const Vec2 vAxis = rotateDeg(Vec2{pose.dX, pose.dY}, -pose.dDeg);   // 20261011 ZJH 轴平移（平台坐标）
        AxisVec out;  // 20261031 ZJH 实轴量
        out.nCount = 3;  // 20261031 ZJH 三根轴
        out.arrV = {vAxis.dX * param.dxySign.nX, vAxis.dY * param.dxySign.nY, pose.dDeg * param.dxySign.nD, 0.0};  // 20261031 ZJH 平台量逐轴乘轴向
        if (!finite(out.arrV[0]) || !finite(out.arrV[1]) || !finite(out.arrV[2])) return AlignStatus::NonFinite;   // 20261011 ZJH 防御
        *pOut = out;     // 20261031 ZJH 写出
        return AlignStatus::Ok;                    // 20261031 ZJH 成功
    }
    case StageKind::Robot: {                       // 20261012 ZJH Q9a 机械手：控制器 = sign ⊙ 平台
        const AxisSign& s = param.robot.sign;      // 20261012 ZJH 控制器轴向
        AxisVec out;  // 20261031 ZJH 控制器轴量
        out.nCount = 3;  // 20261031 ZJH 三根轴
        out.arrV = {pose.dX * s.nX, pose.dY * s.nY, pose.dDeg * s.nD, 0.0};  // 20261031 ZJH 逐轴乘轴向
        // 20261012 ZJH 下发目标（余量 0）核工作范围：TCP 到基座的平面距离在 [内半径, 外半径] 才够得着（边界算够得着）
        if (dSlackDeg == 0.0) {
            const double dReach = robotReachMm(param.robot, pose);   // 20261012 ZJH 到基座的距离
            if (!(dReach >= param.robot.dRMin && dReach <= param.robot.dRMax)) return AlignStatus::OutOfRange;  // 20261031 ZJH 够不着
        }
        *pOut = out;  // 20261031 ZJH 写出
        return AlignStatus::Ok;  // 20261031 ZJH 成功
    }
    case StageKind::Uvw:         // 20261031 ZJH UVW 平台
        return uvwInverse(param.uvw, pose, pOut, dSlackDeg);   // 20261011 ZJH UVW（20261012 ZJH 带余量；θXY / XYθ 没有允许转角，余量不起作用）
    }
    return AlignStatus::InvalidArgument;   // 20261011 ZJH 不认得的构型（validate 已拦，防御）
}

// 20261031 ZJH 正解：由实轴读数求平台位姿，pDiag 在四轴读数矛盾时输出诊断
AlignStatus stageForward(const StageParam& param, const AxisVec& axes, Pose* pOut, StageForwardDiag* pDiag) {
    if (!pOut) return AlignStatus::InvalidArgument;                                          // 20261011 ZJH 输出空
    if (validateStageParam(param) != AlignStatus::Ok) return AlignStatus::InvalidArgument;   // 20261011 ZJH 参数非法
    const int nCount = stageAxisCount(param);                                                // 20261011 ZJH 应有的轴数
    if (axes.nCount != nCount) return AlignStatus::InvalidArgument;                          // 20261011 ZJH 轴数不对
    for (int i = 0; i < nCount; ++i) {  // 20261031 ZJH 逐根核读数，边界为轴数
        if (!finite(axes.arrV[static_cast<std::size_t>(i)])) return AlignStatus::InvalidArgument;   // 20261011 ZJH 读数非有限
    }
    switch (param.eKind) {              // 20261031 ZJH 按平台种类分别求
    case StageKind::Xyd:                           // 20261011 ZJH XYθ：原样
        *pOut = Pose{axes.arrV[0], axes.arrV[1], axes.arrV[2]};  // 20261031 ZJH X、Y、D 原样
        return AlignStatus::Ok;                    // 20261031 ZJH 成功
    case StageKind::Dxy: {                         // 20261011 ZJH θXY：平台量 = s ⊙ 轴量；(x, y) = R(D)·(Xp, Yp)
        const double dXp = axes.arrV[0] * param.dxySign.nX;   // 20261011 ZJH 轴平移 X（平台坐标）
        const double dYp = axes.arrV[1] * param.dxySign.nY;   // 20261011 ZJH 轴平移 Y
        const double dD = axes.arrV[2] * param.dxySign.nD;    // 20261011 ZJH 转台角（度，顺时针为正）
        const Vec2 v = rotateDeg(Vec2{dXp, dYp}, dD);         // 20261011 ZJH 虚拟位姿的平移
        const Pose out{v.dX, v.dY, dD};                        // 20261031 ZJH 平台位姿
        if (!poseFinite(out)) return AlignStatus::NonFinite;   // 20261011 ZJH 防御
        *pOut = out;  // 20261031 ZJH 写出
        return AlignStatus::Ok;                    // 20261031 ZJH 成功
    }
    case StageKind::Robot: {                       // 20261012 ZJH Q9a 机械手：平台 = sign ⊙ 控制器（±1 自己就是逆）
        const AxisSign& s = param.robot.sign;      // 20261012 ZJH 控制器轴向
        *pOut = Pose{axes.arrV[0] * s.nX, axes.arrV[1] * s.nY, axes.arrV[2] * s.nD};  // 20261031 ZJH 逐轴乘轴向
        return AlignStatus::Ok;                    // 20261012 ZJH 读数不核工作范围（机械手自己就在那里）
    }
    case StageKind::Uvw:                   // 20261031 ZJH UVW 平台
        return uvwForward(param.uvw, axes, pOut, pDiag);   // 20261011 ZJH UVW（20261012 ZJH 矛盾时写诊断）
    }
    return AlignStatus::InvalidArgument;   // 20261011 ZJH 不认得的构型（防御）
}

// 20261031 ZJH 机械手末端到基座的平面距离（mm），用来核工作范围
double robotReachMm(const RobotParam& robot, const Pose& pose) {
    const double dX = pose.dX * robot.sign.nX - robot.vBase.dX;   // 20261012 ZJH 控制器 X 相对基座
    const double dY = pose.dY * robot.sign.nY - robot.vBase.dY;   // 20261012 ZJH 控制器 Y 相对基座
    return std::hypot(dX, dY);                                   // 20261012 ZJH 平面距离
}

// 20261031 ZJH 平台走完位移 poseDelta 到达 poseEnd 时各实轴的增量：终点与起点两次逆解相减
AlignStatus stageIncrement(const StageParam& param, const Pose& poseEnd, const Pose& poseDelta, AxisVec* pOut) {  // 20261031 ZJH 起点取终点减位移，任一逆解失败原样返回错误码
    if (!pOut || !poseFinite(poseDelta)) return AlignStatus::InvalidArgument;   // 20261011 ZJH 输出空 / 增量非有限
    AxisVec end;     // 20261011 ZJH IK(P_end)
    AlignStatus e = stageInverse(param, poseEnd, &end);  // 20261031 ZJH 终点的实轴量
    if (e != AlignStatus::Ok) return e;                  // 20261031 ZJH 逆解失败原样交出
    const Pose poseStart{poseEnd.dX - poseDelta.dX, poseEnd.dY - poseDelta.dY, poseEnd.dDeg - poseDelta.dDeg};   // 20261011 ZJH P_start = P_end − Δ
    AxisVec start;   // 20261011 ZJH IK(P_start)
    e = stageInverse(param, poseStart, &start);          // 20261031 ZJH 起点的实轴量
    if (e != AlignStatus::Ok) return e;                  // 20261031 ZJH 逆解失败原样交出
    AxisVec out;     // 20261011 ZJH 两次逆解相减
    out.nCount = end.nCount;  // 20261031 ZJH 轴数同终点
    for (int i = 0; i < out.nCount; ++i) {               // 20261031 ZJH 逐轴相减，边界为轴数
        const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 轴下标
        out.arrV[k] = end.arrV[k] - start.arrV[k];          // 20261031 ZJH 终点减起点
    }
    *pOut = out;              // 20261031 ZJH 写出
    return AlignStatus::Ok;   // 20261011 ZJH 成功
}

}  // namespace quartz::align
