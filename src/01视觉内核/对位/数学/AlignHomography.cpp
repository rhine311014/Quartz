// 20261005 ZJH BetterVision 对位复刻 P1-1：单应矩阵拟合 / 投影 / 逆投影的实现（接口说明见 AlignHomography.h）
#include "AlignHomography.h"
#include <algorithm>  // std::max
#include <cmath>      // std::sqrt / std::fabs / std::isfinite
#include <cstddef>    // std::size_t

namespace quartz::align {

namespace {

inline constexpr double kMinProjectW = 1e-12;   // 20261005 ZJH 射影分母 w 的最小绝对值，再小视为投到无穷远
inline constexpr double kRankTol = 1e-12;       // 20261005 ZJH QR 对角元相对最大对角元的秩判据
inline constexpr double kDetRelTol = 1e-12;     // 20261005 ZJH 3×3 行列式相对行范数乘积的奇异判据
inline constexpr double kMinH8 = 1e-15;         // 20261005 ZJH 归一 h8=1 时 |h8| 的下限

// 20261005 ZJH Householder QR 解超定线性最小二乘 min‖A·x − b‖。
// 参数: vecA - m×n 行主序（按值传入，就地被改写成 R）；vecB - 长度 m（按值传入，就地被改写成 Qᵀb）；
//       nRows / nCols - m、n（要求 m ≥ n ≥ 1）；pvecX - 输出长度 n 的解
// 返回: true 成功；false 表示 m<n 或秩亏（某对角元相对过小）
bool solveLeastSquares(std::vector<double> vecA, std::vector<double> vecB, std::size_t nRows, std::size_t nCols,
                       std::vector<double>* pvecX) {
    // 20261005 ZJH 方程数少于未知数、或没有未知数：没有唯一最小二乘解
    if (nRows < nCols || nCols == 0) {
        return false;  // 20261005 ZJH 维度不合法
    }
    // 20261005 ZJH 行主序下标：第 i 行第 j 列
    auto at = [&vecA, nCols](std::size_t nI, std::size_t nJ) -> double& { return vecA[nI * nCols + nJ]; };
    std::vector<double> vecDiag(nCols, 0.0);  // 20261005 ZJH R 的对角元（Householder 反射后的 −sign·‖列‖）
    // 20261005 ZJH 逐列做 Householder 反射，把第 k 列第 k 行以下消成 0
    for (std::size_t k = 0; k < nCols; ++k) {
        double dNorm2 = 0.0;  // 20261005 ZJH 第 k 列从第 k 行起的平方和
        // 20261005 ZJH 累加子列平方和
        for (std::size_t i = k; i < nRows; ++i) {
            dNorm2 += at(i, k) * at(i, k);  // 20261005 ZJH 平方累加
        }
        const double dNorm = std::sqrt(dNorm2);  // 20261005 ZJH 子列 2-范数
        // 20261005 ZJH 整列为 0：该未知量不受任何方程约束，秩亏
        if (dNorm == 0.0) {
            return false;  // 20261005 ZJH 秩亏
        }
        // 20261005 ZJH 取与对角元异号的 α，避免 a_kk − α 相减抵消
        const double dAlpha = (at(k, k) > 0.0) ? -dNorm : dNorm;
        at(k, k) -= dAlpha;  // 20261005 ZJH 第 k 列从第 k 行起此时就是反射向量 v
        double dVNorm2 = 0.0;  // 20261005 ZJH ‖v‖²
        // 20261005 ZJH 累加 v 的平方和
        for (std::size_t i = k; i < nRows; ++i) {
            dVNorm2 += at(i, k) * at(i, k);  // 20261005 ZJH 平方累加
        }
        // 20261005 ZJH 对右侧各列施加反射 (I − 2vvᵀ/‖v‖²)
        for (std::size_t j = k + 1; j < nCols; ++j) {
            double dS = 0.0;  // 20261005 ZJH vᵀ·a_j
            // 20261005 ZJH 内积
            for (std::size_t i = k; i < nRows; ++i) {
                dS += at(i, k) * at(i, j);  // 20261005 ZJH 逐项乘加
            }
            const double dF = 2.0 * dS / dVNorm2;  // 20261005 ZJH 反射系数
            // 20261005 ZJH a_j ← a_j − f·v
            for (std::size_t i = k; i < nRows; ++i) {
                at(i, j) -= dF * at(i, k);  // 20261005 ZJH 逐项更新
            }
        }
        double dSb = 0.0;  // 20261005 ZJH vᵀ·b
        // 20261005 ZJH 右端项也做同一反射
        for (std::size_t i = k; i < nRows; ++i) {
            dSb += at(i, k) * vecB[i];  // 20261005 ZJH 逐项乘加
        }
        const double dFb = 2.0 * dSb / dVNorm2;  // 20261005 ZJH 反射系数
        // 20261005 ZJH b ← b − f·v
        for (std::size_t i = k; i < nRows; ++i) {
            vecB[i] -= dFb * at(i, k);  // 20261005 ZJH 逐项更新
        }
        vecDiag[k] = dAlpha;  // 20261005 ZJH 记下 R_kk
    }
    double dMaxDiag = 0.0;  // 20261005 ZJH 最大 |R_kk|，作秩判据的尺度
    // 20261005 ZJH 找最大对角元
    for (std::size_t k = 0; k < nCols; ++k) {
        dMaxDiag = std::max(dMaxDiag, std::fabs(vecDiag[k]));  // 20261005 ZJH 取大
    }
    // 20261005 ZJH 任一对角元相对过小即视为秩亏（点共线、重复点等）
    for (std::size_t k = 0; k < nCols; ++k) {
        // 20261005 ZJH 相对判据：与最大对角元之比 ≤ 1e-12
        if (std::fabs(vecDiag[k]) <= dMaxDiag * kRankTol) {
            return false;  // 20261005 ZJH 秩亏
        }
    }
    pvecX->assign(nCols, 0.0);  // 20261005 ZJH 解向量清零
    // 20261005 ZJH 回代 R·x = Qᵀb（从最后一个未知量往前）
    for (std::size_t kk = nCols; kk-- > 0;) {
        double dSum = vecB[kk];  // 20261005 ZJH 右端
        // 20261005 ZJH 减去已解出的后续未知量贡献
        for (std::size_t j = kk + 1; j < nCols; ++j) {
            dSum -= at(kk, j) * (*pvecX)[j];  // 20261005 ZJH R_kj·x_j
        }
        (*pvecX)[kk] = dSum / vecDiag[kk];  // 20261005 ZJH x_k = (…)/R_kk
    }
    return true;  // 20261005 ZJH 解出
}

// 20261005 ZJH 一个点对里有无 NaN / Inf
bool isFiniteVec(const Vec2& v) {
    return std::isfinite(v.dX) && std::isfinite(v.dY);  // 20261005 ZJH 两分量都有限才算有限
}

// 20261005 ZJH 一个自由度需要的最少点数（每点两个方程）
int minPointsFor(HomographyDof eDof) {
    // 20261005 ZJH 按自由度查表
    switch (eDof) {
    case HomographyDof::ScaleRotate:
        return 2;  // 20261005 ZJH 相似 4 未知量 → 2 点
    case HomographyDof::ScaleXYRotateXY:
        return 3;  // 20261005 ZJH 仿射 6 未知量 → 3 点
    case HomographyDof::Project:
        return 4;  // 20261005 ZJH 射影 8 未知量 → 4 点
    case HomographyDof::Auto:
        return 2;  // 20261005 ZJH Auto 最少能退化到相似（2 点）
    case HomographyDof::ScaleRotateMirror:
        return 2;  // 20261005 ZJH 不实现，给个占位值（调用方先挡掉）
    }
    return 2;  // 20261005 ZJH 枚举外的值（不应出现）按最宽松处理
}

}  // namespace

// 20261005 ZJH 配置值清洗：0..3 原样，其余改 Auto（BAT:1017-1030 SetHomographyDOF 与 BAT:5861-5889 switch default）
HomographyDof sanitizeHomographyDof(int nRawDof, bool* pbWasWrong) {
    const bool bInRange = (nRawDof >= static_cast<int>(HomographyDof::Auto) &&
                           nRawDof <= static_cast<int>(HomographyDof::Project));  // 20261005 ZJH 是否在 [eAuto, eProject]
    // 20261005 ZJH 调用方要知道是否被改写（记日志 "WrongParam , turn to eAuto"）
    if (pbWasWrong != nullptr) {
        *pbWasWrong = !bInRange;  // 20261005 ZJH 越界即标记
    }
    // 20261005 ZJH 越界一律 Auto；在范围内原样转换
    return bInRange ? static_cast<HomographyDof>(nRawDof) : HomographyDof::Auto;
}

// 20261005 ZJH eAuto 落地（推断规则见头文件）
HomographyDof resolveAutoDof(int nPointCount) {
    // 20261005 ZJH ≥4 点：射影（出厂样例 dof=0 的 9 点结果含透视项）
    if (nPointCount >= 4) {
        return HomographyDof::Project;  // 20261005 ZJH 射影
    }
    // 20261005 ZJH 恰 3 点：仿射恰定
    if (nPointCount == 3) {
        return HomographyDof::ScaleXYRotateXY;  // 20261005 ZJH 仿射
    }
    // 20261005 ZJH 恰 2 点：只能相似
    if (nPointCount == 2) {
        return HomographyDof::ScaleRotate;  // 20261005 ZJH 相似
    }
    return HomographyDof::Auto;  // 20261005 ZJH 少于 2 点：无法拟合，原样返回 Auto 由调用方报点数不足
}

// 20261005 ZJH 线性最小二乘拟合 H（h8=1）
AlignStatus fitHomography(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, HomographyDof eDof, Homography* pH) {
    // 20261005 ZJH 输出指针与点对长度校验
    if (pH == nullptr || vecSrc.size() != vecDst.size()) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 镜像相似：BV 设值时就改成 Auto、界面也选不到，本库不实现
    if (eDof == HomographyDof::ScaleRotateMirror) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 不支持
    }
    const int nPoints = static_cast<int>(vecSrc.size());  // 20261005 ZJH 点对数
    // 20261005 ZJH 输入里有 NaN / Inf 直接拒绝，免得解出一张全 NaN 的 H 悄悄落盘
    for (std::size_t i = 0; i < vecSrc.size(); ++i) {
        // 20261005 ZJH 任一端非有限即拒绝
        if (!isFiniteVec(vecSrc[i]) || !isFiniteVec(vecDst[i])) {
            return AlignStatus::NonFinite;  // 20261005 ZJH 非有限输入
        }
    }
    // 20261005 ZJH eAuto 按点数落到具体自由度
    const HomographyDof eUse = (eDof == HomographyDof::Auto) ? resolveAutoDof(nPoints) : eDof;
    // 20261005 ZJH Auto 落地失败（< 2 点）或点数少于该自由度所需
    if (eUse == HomographyDof::Auto || nPoints < minPointsFor(eUse)) {
        return AlignStatus::NotEnoughPoints;  // 20261005 ZJH 点数不足
    }
    const std::size_t nRows = 2 * vecSrc.size();  // 20261005 ZJH 每点两个方程
    std::vector<double> vecB(nRows, 0.0);         // 20261005 ZJH 右端项 [u0, v0, u1, v1, …]
    std::vector<double> vecX;                     // 20261005 ZJH 解向量
    Homography hOut;                              // 20261005 ZJH 输出 H（缺省单位阵，下面整张覆写）
    // 20261005 ZJH 按自由度组装方程并求解
    switch (eUse) {
    case HomographyDof::ScaleRotate: {
        const std::size_t nCols = 4;                    // 20261005 ZJH 未知量 a、b、tx、ty
        std::vector<double> vecA(nRows * nCols, 0.0);   // 20261005 ZJH 系数矩阵
        // 20261005 ZJH 每点两行：u = a·x − b·y + tx；v = b·x + a·y + ty
        for (std::size_t i = 0; i < vecSrc.size(); ++i) {
            const double dX = vecSrc[i].dX;  // 20261005 ZJH 源 x
            const double dY = vecSrc[i].dY;  // 20261005 ZJH 源 y
            const std::size_t nU = 2 * i;    // 20261005 ZJH u 方程所在行
            const std::size_t nV = 2 * i + 1;  // 20261005 ZJH v 方程所在行
            vecA[nU * nCols + 0] = dX;   // 20261005 ZJH u 行：a 的系数 x
            vecA[nU * nCols + 1] = -dY;  // 20261005 ZJH u 行：b 的系数 −y
            vecA[nU * nCols + 2] = 1.0;  // 20261005 ZJH u 行：tx 的系数 1
            vecA[nV * nCols + 0] = dY;   // 20261005 ZJH v 行：a 的系数 y
            vecA[nV * nCols + 1] = dX;   // 20261005 ZJH v 行：b 的系数 x
            vecA[nV * nCols + 3] = 1.0;  // 20261005 ZJH v 行：ty 的系数 1
            vecB[nU] = vecDst[i].dX;     // 20261005 ZJH u 右端
            vecB[nV] = vecDst[i].dY;     // 20261005 ZJH v 右端
        }
        // 20261005 ZJH 解不出（点重合等）即奇异
        if (!solveLeastSquares(vecA, vecB, nRows, nCols, &vecX)) {
            return AlignStatus::Singular;  // 20261005 ZJH 秩亏
        }
        // 20261005 ZJH H = [[a, −b, tx], [b, a, ty], [0, 0, 1]]
        hOut.arrH = {vecX[0], -vecX[1], vecX[2], vecX[1], vecX[0], vecX[3], 0.0, 0.0, 1.0};
        break;
    }
    case HomographyDof::ScaleXYRotateXY: {
        const std::size_t nCols = 6;                    // 20261005 ZJH 未知量 h0..h5
        std::vector<double> vecA(nRows * nCols, 0.0);   // 20261005 ZJH 系数矩阵
        // 20261005 ZJH 每点两行：u = h0x + h1y + h2；v = h3x + h4y + h5
        for (std::size_t i = 0; i < vecSrc.size(); ++i) {
            const double dX = vecSrc[i].dX;    // 20261005 ZJH 源 x
            const double dY = vecSrc[i].dY;    // 20261005 ZJH 源 y
            const std::size_t nU = 2 * i;      // 20261005 ZJH u 方程所在行
            const std::size_t nV = 2 * i + 1;  // 20261005 ZJH v 方程所在行
            vecA[nU * nCols + 0] = dX;   // 20261005 ZJH h0 的系数
            vecA[nU * nCols + 1] = dY;   // 20261005 ZJH h1 的系数
            vecA[nU * nCols + 2] = 1.0;  // 20261005 ZJH h2 的系数
            vecA[nV * nCols + 3] = dX;   // 20261005 ZJH h3 的系数
            vecA[nV * nCols + 4] = dY;   // 20261005 ZJH h4 的系数
            vecA[nV * nCols + 5] = 1.0;  // 20261005 ZJH h5 的系数
            vecB[nU] = vecDst[i].dX;     // 20261005 ZJH u 右端
            vecB[nV] = vecDst[i].dY;     // 20261005 ZJH v 右端
        }
        // 20261005 ZJH 三点共线等情形解不出
        if (!solveLeastSquares(vecA, vecB, nRows, nCols, &vecX)) {
            return AlignStatus::Singular;  // 20261005 ZJH 秩亏
        }
        // 20261005 ZJH 仿射：透视项 h6=h7=0，h8=1
        hOut.arrH = {vecX[0], vecX[1], vecX[2], vecX[3], vecX[4], vecX[5], 0.0, 0.0, 1.0};
        break;
    }
    case HomographyDof::Project: {
        const std::size_t nCols = 8;                    // 20261005 ZJH 未知量 h0..h7（h8 固定为 1）
        std::vector<double> vecA(nRows * nCols, 0.0);   // 20261005 ZJH 系数矩阵
        // 20261005 ZJH 线性化：u = h0x + h1y + h2 − h6·x·u − h7·y·u；v 同理
        for (std::size_t i = 0; i < vecSrc.size(); ++i) {
            const double dX = vecSrc[i].dX;    // 20261005 ZJH 源 x
            const double dY = vecSrc[i].dY;    // 20261005 ZJH 源 y
            const double dU = vecDst[i].dX;    // 20261005 ZJH 目标 u
            const double dV = vecDst[i].dY;    // 20261005 ZJH 目标 v
            const std::size_t nU = 2 * i;      // 20261005 ZJH u 方程所在行
            const std::size_t nV = 2 * i + 1;  // 20261005 ZJH v 方程所在行
            vecA[nU * nCols + 0] = dX;         // 20261005 ZJH h0 的系数
            vecA[nU * nCols + 1] = dY;         // 20261005 ZJH h1 的系数
            vecA[nU * nCols + 2] = 1.0;        // 20261005 ZJH h2 的系数
            vecA[nU * nCols + 6] = -dX * dU;   // 20261005 ZJH h6 的系数 −x·u
            vecA[nU * nCols + 7] = -dY * dU;   // 20261005 ZJH h7 的系数 −y·u
            vecA[nV * nCols + 3] = dX;         // 20261005 ZJH h3 的系数
            vecA[nV * nCols + 4] = dY;         // 20261005 ZJH h4 的系数
            vecA[nV * nCols + 5] = 1.0;        // 20261005 ZJH h5 的系数
            vecA[nV * nCols + 6] = -dX * dV;   // 20261005 ZJH h6 的系数 −x·v
            vecA[nV * nCols + 7] = -dY * dV;   // 20261005 ZJH h7 的系数 −y·v
            vecB[nU] = dU;                     // 20261005 ZJH u 右端
            vecB[nV] = dV;                     // 20261005 ZJH v 右端
        }
        // 20261005 ZJH 退化构型（多点共线）解不出
        if (!solveLeastSquares(vecA, vecB, nRows, nCols, &vecX)) {
            return AlignStatus::Singular;  // 20261005 ZJH 秩亏
        }
        // 20261005 ZJH 射影：h8 固定 1
        hOut.arrH = {vecX[0], vecX[1], vecX[2], vecX[3], vecX[4], vecX[5], vecX[6], vecX[7], 1.0};
        break;
    }
    case HomographyDof::Auto:
        return AlignStatus::NotEnoughPoints;  // 20261005 ZJH 上面已挡掉，不可达
    case HomographyDof::ScaleRotateMirror:
        return AlignStatus::NotSupported;  // 20261005 ZJH 上面已挡掉，不可达
    }
    // 20261005 ZJH 解里出现非有限值（数值病态）同样拒绝
    for (const double dH : hOut.arrH) {
        // 20261005 ZJH 任一元素非有限即失败
        if (!std::isfinite(dH)) {
            return AlignStatus::NonFinite;  // 20261005 ZJH 非有限解
        }
    }
    *pH = hOut;  // 20261005 ZJH 成功才写出，失败时不改调用方的 H
    return AlignStatus::Ok;  // 20261005 ZJH 拟合成功
}

// 20261005 ZJH H 投影
bool projectH(const Homography& h, const Vec2& vSrc, Vec2* pDst) {
    const auto& arrA = h.arrH;  // 20261005 ZJH 行主序 h0..h8
    const double dW = arrA[6] * vSrc.dX + arrA[7] * vSrc.dY + arrA[8];  // 20261005 ZJH 齐次分母 w
    // 20261005 ZJH w 过小（或 NaN，比较为假）：投到无穷远，拒绝
    if (!(std::fabs(dW) > kMinProjectW)) {
        return false;  // 20261005 ZJH 投影失败
    }
    const double dX = (arrA[0] * vSrc.dX + arrA[1] * vSrc.dY + arrA[2]) / dW;  // 20261005 ZJH x' = (h0x+h1y+h2)/w
    const double dY = (arrA[3] * vSrc.dX + arrA[4] * vSrc.dY + arrA[5]) / dW;  // 20261005 ZJH y' = (h3x+h4y+h5)/w
    // 20261005 ZJH 结果非有限（输入本身是 Inf 等）也拒绝
    if (!std::isfinite(dX) || !std::isfinite(dY)) {
        return false;  // 20261005 ZJH 投影失败
    }
    // 20261005 ZJH 输出指针可空时只做可投性检查
    if (pDst != nullptr) {
        *pDst = Vec2{dX, dY};  // 20261005 ZJH 写出投影结果
    }
    return true;  // 20261005 ZJH 投影成功
}

namespace {

// 20261005 ZJH 3×3 伴随矩阵（= det·逆矩阵）与奇异判定；按最大元缩放到 O(1)，方便后续按 w 阈值投影。
// 返回: true 可逆；false 奇异或非有限
bool adjugateScaled(const Homography& h, Homography* pAdj) {
    const auto& arrM = h.arrH;  // 20261005 ZJH 行主序 h0..h8
    // 20261005 ZJH 记 [[dA,dB,dC],[dD,dE,dF],[dG,dH,dI]]（矩阵元素也守 d 前缀，不用单字母）
    const double dA = arrM[0], dB = arrM[1], dC = arrM[2];  // 20261005 ZJH 第 0 行
    const double dD = arrM[3], dE = arrM[4], dF = arrM[5];  // 20261005 ZJH 第 1 行
    const double dG = arrM[6], dH = arrM[7], dI = arrM[8];  // 20261005 ZJH 第 2 行
    // 20261005 ZJH 伴随矩阵（余子式转置）
    std::array<double, 9> arrAdj = {dE * dI - dF * dH, dC * dH - dB * dI, dB * dF - dC * dE,
                                    dF * dG - dD * dI,  dA * dI - dC * dG,  dC * dD - dA * dF,
                                    dD * dH - dE * dG, dB * dG - dA * dH, dA * dE - dB * dD};
    const double dDet = dA * arrAdj[0] + dB * arrAdj[3] + dC * arrAdj[6];  // 20261005 ZJH 行列式（按第 0 行展开）
    // 20261005 ZJH 三行的 2-范数之积作尺度，行列式相对它过小即奇异（与 H 的整体缩放无关）
    const double dScale = std::sqrt(dA * dA + dB * dB + dC * dC) * std::sqrt(dD * dD + dE * dE + dF * dF) *
                          std::sqrt(dG * dG + dH * dH + dI * dI);
    // 20261005 ZJH 尺度为 0（有整行为 0）或行列式相对过小：不可逆
    if (!(dScale > 0.0) || !(std::fabs(dDet) > dScale * kDetRelTol)) {
        return false;  // 20261005 ZJH 奇异
    }
    double dMaxAbs = 0.0;  // 20261005 ZJH 伴随矩阵最大绝对值元素
    // 20261005 ZJH 找最大元
    for (const double dV : arrAdj) {
        dMaxAbs = std::max(dMaxAbs, std::fabs(dV));  // 20261005 ZJH 取大
    }
    // 20261005 ZJH 最大元为 0 或非有限：退化
    if (!(dMaxAbs > 0.0) || !std::isfinite(dMaxAbs)) {
        return false;  // 20261005 ZJH 退化
    }
    // 20261005 ZJH 缩放到最大元为 1（齐次矩阵整体缩放不改投影结果）
    for (double& dV : arrAdj) {
        dV /= dMaxAbs;  // 20261005 ZJH 逐元素缩放
    }
    pAdj->arrH = arrAdj;  // 20261005 ZJH 写出
    return true;  // 20261005 ZJH 可逆
}

}  // namespace

// 20261005 ZJH H 求逆并归一 h8=1
bool invertH(const Homography& h, Homography* pInv) {
    Homography hAdj;  // 20261005 ZJH 缩放后的伴随矩阵
    // 20261005 ZJH 奇异直接失败
    if (pInv == nullptr || !adjugateScaled(h, &hAdj)) {
        return false;  // 20261005 ZJH 不可逆或输出空
    }
    // 20261005 ZJH 逆矩阵 h8≈0 时无法按 BV 约定归一，视为失败
    if (!normalizeH(&hAdj)) {
        return false;  // 20261005 ZJH 归一失败
    }
    *pInv = hAdj;  // 20261005 ZJH 写出
    return true;  // 20261005 ZJH 求逆成功
}

// 20261005 ZJH H 逆投影（不必归一：齐次投影与缩放无关）
bool inverseProjectH(const Homography& h, const Vec2& vDst, Vec2* pSrc) {
    Homography hAdj;  // 20261005 ZJH 缩放后的伴随矩阵
    // 20261005 ZJH 不可逆即失败
    if (!adjugateScaled(h, &hAdj)) {
        return false;  // 20261005 ZJH 奇异
    }
    return projectH(hAdj, vDst, pSrc);  // 20261005 ZJH 用伴随矩阵投影即得逆投影
}

// 20261005 ZJH 归一 h8 = 1
bool normalizeH(Homography* pH) {
    // 20261005 ZJH 输出空不可写
    if (pH == nullptr) {
        return false;  // 20261005 ZJH 参数非法
    }
    const double dH8 = pH->arrH[8];  // 20261005 ZJH 当前 h8
    // 20261005 ZJH |h8| 过小或非有限无法归一，保持原值
    if (!(std::fabs(dH8) > kMinH8) || !std::isfinite(dH8)) {
        return false;  // 20261005 ZJH 归一失败
    }
    // 20261005 ZJH 全部元素除以 h8
    for (double& dV : pH->arrH) {
        dV /= dH8;  // 20261005 ZJH 逐元素
    }
    pH->arrH[8] = 1.0;  // 20261005 ZJH 消除除法舍入，h8 精确为 1
    return true;  // 20261005 ZJH 归一成功
}

// 20261005 ZJH 最大误差 max‖H(src_i) − dst_i‖
AlignStatus homographyMaxError(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, const Homography& h,
                               double* pdMaxError, std::vector<Vec2>* pvecOffset) {
    // 20261005 ZJH 参数校验：输出不空、点对等长且非空
    if (pdMaxError == nullptr || vecSrc.size() != vecDst.size() || vecSrc.empty()) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    double dMax = 0.0;            // 20261005 ZJH 当前最大误差
    std::vector<Vec2> vecOffset;  // 20261005 ZJH 逐点误差
    vecOffset.reserve(vecSrc.size());  // 20261005 ZJH 预留容量
    // 20261005 ZJH 逐点投影求差
    for (std::size_t i = 0; i < vecSrc.size(); ++i) {
        Vec2 vProj;  // 20261005 ZJH 投影结果
        // 20261005 ZJH 某点投不出去即整体失败
        if (!projectH(h, vecSrc[i], &vProj)) {
            return AlignStatus::Singular;  // 20261005 ZJH 投影失败
        }
        const Vec2 vErr = vProj - vecDst[i];  // 20261005 ZJH Δi = H(src_i) − dst_i
        vecOffset.push_back(vErr);            // 20261005 ZJH 记下逐点误差
        dMax = std::max(dMax, std::sqrt(vErr.dX * vErr.dX + vErr.dY * vErr.dY));  // 20261005 ZJH 更新最大值
    }
    *pdMaxError = dMax;  // 20261005 ZJH 写出最大误差
    // 20261005 ZJH 调用方需要逐点误差时才写
    if (pvecOffset != nullptr) {
        *pvecOffset = vecOffset;  // 20261005 ZJH 写出逐点误差
    }
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

}  // namespace quartz::align
