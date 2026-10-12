#include "PrecisionMath.h"

#include <QCoreApplication>   // 原因的翻译（上下文 PrecisionMath）
#include <algorithm>          // std::max
#include <cmath>
#include <limits>

namespace quartz::vision::precision {

namespace {

// 20261012 ZJH 一段点的最小二乘直线 y = k·x + b（点少于 2 或 x 全相同返回假）
bool fitLine(const QVector<double>& vecX, const QVector<double>& vecY, double* pK, double* pB) {
    const int nCount = static_cast<int>(vecX.size());   // 20261012 ZJH 点数
    if (nCount < 2 || vecY.size() != vecX.size()) return false;
    double dMx = 0.0, dMy = 0.0;   // 20261012 ZJH 均值（先减均值再算，数值稳）
    for (int i = 0; i < nCount; ++i) {
        dMx += vecX[i];
        dMy += vecY[i];
    }
    dMx /= nCount;
    dMy /= nCount;
    double dSxx = 0.0, dSxy = 0.0;   // 20261012 ZJH 离差平方和、离差积和
    for (int i = 0; i < nCount; ++i) {
        dSxx += (vecX[i] - dMx) * (vecX[i] - dMx);
        dSxy += (vecX[i] - dMx) * (vecY[i] - dMy);
    }
    if (dSxx <= 1e-18) return false;   // 20261012 ZJH x 全相同：斜率不定
    *pK = dSxy / dSxx;
    *pB = dMy - *pK * dMx;
    return true;   // 20261012 ZJH 返回拟合成功
}

// 20261012 ZJH 步向：+1 / −1 / 0（没动）
int signOf(double d) { return d > 0.0 ? 1 : (d < 0.0 ? -1 : 0); }

}   // namespace

double sigma3(const QVector<double>& vecValues) {
    const int nCount = static_cast<int>(vecValues.size());   // 20261012 ZJH 个数
    if (nCount < 2) return std::numeric_limits<double>::quiet_NaN();   // 20261012 ZJH 一个数没有离散可言
    double dMean = 0.0;   // 20261012 ZJH 均值
    for (double d : vecValues) dMean += d;
    dMean /= nCount;
    double dSum = 0.0;   // 20261012 ZJH 离差平方和
    for (double d : vecValues) dSum += (d - dMean) * (d - dMean);
    return 3.0 * std::sqrt(dSum / (nCount - 1));   // 20261012 ZJH 样本 σ（n − 1）
}

bool fitCircle(const QVector<QPointF>& vecPts, CircleFit* pOut, QString* pWhy) {
    auto fnFail = [pWhy](const QString& strWhy) {
        if (pWhy) *pWhy = strWhy;
        return false;   // 20261012 ZJH 返回失败
    };
    const int nCount = static_cast<int>(vecPts.size());   // 20261012 ZJH 点数
    if (!pOut) return fnFail(QString());
    if (nCount < 3) return fnFail(QCoreApplication::translate("PrecisionMath", "拟合圆至少要 3 个点（现在 %1 个）").arg(nCount));
    // 20261012 ZJH 先减均值（数值稳），在中心化坐标里解 x² + y² + D·x + E·y + F = 0 的最小二乘
    double dMx = 0.0, dMy = 0.0;   // 20261012 ZJH 均值
    for (const QPointF& pt : vecPts) {
        dMx += pt.x();
        dMy += pt.y();
    }
    dMx /= nCount;
    dMy /= nCount;
    double dSxx = 0.0, dSyy = 0.0, dSxy = 0.0, dSxz = 0.0, dSyz = 0.0, dSz = 0.0;   // 20261012 ZJH 各阶和（z = x² + y²）
    for (const QPointF& pt : vecPts) {
        const double dX = pt.x() - dMx;   // 20261012 ZJH 中心化 x
        const double dY = pt.y() - dMy;   // 20261012 ZJH 中心化 y
        const double dZ = dX * dX + dY * dY;
        dSxx += dX * dX;
        dSyy += dY * dY;
        dSxy += dX * dY;
        dSxz += dX * dZ;
        dSyz += dY * dZ;
        dSz += dZ;
    }
    const double dScale = dSxx + dSyy;   // 20261012 ZJH 点的散布（判重合 / 共线用的尺度）
    if (dScale <= 1e-18) return fnFail(QCoreApplication::translate("PrecisionMath", "拟合圆的点全重合"));
    const double dDet = dSxx * dSyy - dSxy * dSxy;   // 20261012 ZJH 中心化后 Σx = Σy = 0：只剩 2×2
    if (dDet <= 1e-12 * dScale * dScale) return fnFail(QCoreApplication::translate("PrecisionMath", "拟合圆的点在一条直线上"));
    const double dD = (-dSxz * dSyy + dSyz * dSxy) / dDet;   // 20261012 ZJH 克莱姆法则
    const double dE = (-dSyz * dSxx + dSxz * dSxy) / dDet;
    const double dF = -dSz / nCount;
    const double dR2 = dD * dD / 4.0 + dE * dE / 4.0 - dF;   // 20261012 ZJH 半径平方
    if (!(dR2 > 0.0)) return fnFail(QCoreApplication::translate("PrecisionMath", "拟合圆失败（半径不是正数）"));
    CircleFit cfOut;   // 20261012 ZJH 交回
    cfOut.dCx = -dD / 2.0 + dMx;
    cfOut.dCy = -dE / 2.0 + dMy;
    cfOut.dR = std::sqrt(dR2);
    double dSum = 0.0;   // 20261012 ZJH 点到圆的距离平方和
    for (const QPointF& pt : vecPts) {
        const double dDist = std::hypot(pt.x() - cfOut.dCx, pt.y() - cfOut.dCy) - cfOut.dR;
        dSum += dDist * dDist;
    }
    cfOut.dRmsResidual = std::sqrt(dSum / nCount);
    *pOut = cfOut;
    return true;   // 20261012 ZJH 返回拟合成功
}

bool rotationCenterFromTurn(const QPointF& p0, const QPointF& pTurned, double dThetaRad, QPointF* pCenter, QString* pWhy) {
    const double dHalf = std::sin(dThetaRad / 2.0);   // 20261012 ZJH det(I − R) = 4·sin²(θ/2)
    if (!pCenter || std::fabs(dHalf) < 1e-6) {
        if (pWhy) *pWhy = QCoreApplication::translate("PrecisionMath", "转角太小，求不出旋转中心");
        return false;   // 20261012 ZJH 返回失败：转角太小
    }
    const double dCos = std::cos(dThetaRad), dSin = std::sin(dThetaRad);   // 20261012 ZJH R = [[c, −s], [s, c]]
    const double dRx = dCos * p0.x() - dSin * p0.y(), dRy = dSin * p0.x() + dCos * p0.y();   // 20261012 ZJH R·p0
    const double dVx = pTurned.x() - dRx, dVy = pTurned.y() - dRy;                           // 20261012 ZJH pTurned − R·p0 = (I − R)·C
    const double dDet = 4.0 * dHalf * dHalf;                                                // 20261012 ZJH (1 − c)² + s²
    // 20261012 ZJH (I − R)⁻¹ = [[1 − c, −s], [s, 1 − c]] / det
    *pCenter = QPointF(((1.0 - dCos) * dVx - dSin * dVy) / dDet, (dSin * dVx + (1.0 - dCos) * dVy) / dDet);
    return true;   // 20261012 ZJH 返回解出
}

bool stepLinearity(const QVector<double>& vecCommand, const QVector<double>& vecMeasured, StepLinearity* pOut, QString* pWhy) {
    auto fnFail = [pWhy](const QString& strWhy) {
        if (pWhy) *pWhy = strWhy;
        return false;   // 20261012 ZJH 返回失败
    };
    if (!pOut) return fnFail(QString());
    const int nCount = static_cast<int>(vecCommand.size());   // 20261012 ZJH 点数（起点 + 每步之后）
    if (vecMeasured.size() != vecCommand.size()) return fnFail(QCoreApplication::translate("PrecisionMath", "命令与实测的点数不一样"));
    if (nCount < 5) return fnFail(QCoreApplication::translate("PrecisionMath", "去程、回程各至少要走两步"));
    const int nDir = signOf(vecCommand[1] - vecCommand[0]);   // 20261012 ZJH 去程方向
    if (nDir == 0) return fnFail(QCoreApplication::translate("PrecisionMath", "第一步没有动"));
    int nRev = 1;   // 20261012 ZJH 折返点：去程最后一点
    while (nRev + 1 < nCount && signOf(vecCommand[nRev + 1] - vecCommand[nRev]) == nDir) ++nRev;
    for (int i = nRev + 1; i < nCount; ++i) {   // 20261012 ZJH 回程每一步都要反向（不许再折返）
        if (signOf(vecCommand[i] - vecCommand[i - 1]) != -nDir) return fnFail(QCoreApplication::translate("PrecisionMath", "走法不对：要先单调去、再单调回"));
    }
    if (nRev < 2) return fnFail(QCoreApplication::translate("PrecisionMath", "去程至少要走两步"));
    if (nCount - 1 - nRev < 2) return fnFail(QCoreApplication::translate("PrecisionMath", "回程至少要走两步"));
    // 20261012 ZJH 去程：起点到折返点；回程：折返之后各点（折返那一步含反向间隙，不进回程的斜率）
    const QVector<double> vecCf = vecCommand.mid(0, nRev + 1), vecMf = vecMeasured.mid(0, nRev + 1);
    const QVector<double> vecCb = vecCommand.mid(nRev + 1), vecMb = vecMeasured.mid(nRev + 1);
    double dKf = 0.0, dBf = 0.0, dKb = 0.0, dBb = 0.0;   // 20261012 ZJH 去程 / 回程的斜率与截距
    if (!fitLine(vecCf, vecMf, &dKf, &dBf) || !fitLine(vecCb, vecMb, &dKb, &dBb)) return fnFail(QCoreApplication::translate("PrecisionMath", "拟合不出去程或回程"));
    StepLinearity slOut;   // 20261012 ZJH 交回
    slOut.dGainForward = dKf;
    slOut.dGainBackward = dKb;
    slOut.dLinearityPct = std::max(std::fabs(dKf - 1.0), std::fabs(dKb - 1.0)) * 100.0;
    const double dCr = vecCommand[nRev];   // 20261012 ZJH 折返处的命令位置
    slOut.dDeadZone = std::fabs((dKf * dCr + dBf) - (dKb * dCr + dBb));   // 20261012 ZJH 两条线在折返处的差 = 反向时丢掉的那一截
    slOut.nReversal = nRev;
    *pOut = slOut;
    return true;   // 20261012 ZJH 返回算出
}

}   // namespace quartz::vision::precision
