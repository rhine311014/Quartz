#include "PrecisionMath.h"

#include <QCoreApplication>   // 20261012 ZJH 原因的翻译（上下文 PrecisionMath）
#include <algorithm>          // 20261012 ZJH std::max
#include <cmath>
#include <limits>

namespace quartz::vision::precision {

namespace {

// 20261012 ZJH 一段点的最小二乘直线 y = k·x + b（点少于 2 或 x 全相同返回假）
bool fitLine(const QVector<double>& vecX, const QVector<double>& vecY, double* pK, double* pB) {
    const int nCount = static_cast<int>(vecX.size());   // 20261012 ZJH 点数
    if (nCount < 2 || vecY.size() != vecX.size()) return false;  // 20261031 ZJH 点不够两个或 x、y 个数不等：拟合不了
    double dMx = 0.0, dMy = 0.0;   // 20261012 ZJH 均值（先减均值再算，数值稳）
    for (int i = 0; i < nCount; ++i) {                  // 20261031 ZJH 第一遍累加，求 x、y 的均值
        dMx += vecX[i];            // 20261031 ZJH 累加 x
        dMy += vecY[i];            // 20261031 ZJH 累加 y
    }
    dMx /= nCount;                   // 20261031 ZJH x 的均值
    dMy /= nCount;                   // 20261031 ZJH y 的均值
    double dSxx = 0.0, dSxy = 0.0;   // 20261012 ZJH 离差平方和、离差积和
    for (int i = 0; i < nCount; ++i) {  // 20261031 ZJH 第二遍按离差累加
        dSxx += (vecX[i] - dMx) * (vecX[i] - dMx);  // 20261031 ZJH x 的离差平方
        dSxy += (vecX[i] - dMx) * (vecY[i] - dMy);  // 20261031 ZJH x、y 的离差乘积
    }
    if (dSxx <= 1e-18) return false;   // 20261012 ZJH x 全相同：斜率不定
    *pK = dSxy / dSxx;                 // 20261031 ZJH 斜率 k
    *pB = dMy - *pK * dMx;             // 20261031 ZJH 截距 b，直线过均值点
    return true;   // 20261012 ZJH 返回拟合成功
}

// 20261012 ZJH 步向：+1 / −1 / 0（没动）
int signOf(double d) { return d > 0.0 ? 1 : (d < 0.0 ? -1 : 0); }

}   // 20261012 ZJH namespace

// 20261031 ZJH 一组数的 3σ（样本标准差乘 3），不足两个数返回 NaN
double sigma3(const QVector<double>& vecValues) {
    const int nCount = static_cast<int>(vecValues.size());   // 20261012 ZJH 个数
    if (nCount < 2) return std::numeric_limits<double>::quiet_NaN();   // 20261012 ZJH 一个数没有离散可言
    double dMean = 0.0;   // 20261012 ZJH 均值
    for (double d : vecValues) dMean += d;                   // 20261031 ZJH 累加求和
    dMean /= nCount;     // 20261031 ZJH 除以个数得均值
    double dSum = 0.0;   // 20261012 ZJH 离差平方和
    for (double d : vecValues) dSum += (d - dMean) * (d - dMean);  // 20261031 ZJH 累加离差平方
    return 3.0 * std::sqrt(dSum / (nCount - 1));   // 20261012 ZJH 样本 σ（n − 1）
}

// 20261031 ZJH 由一个点转 θ 前后的位置解旋转中心：解 (I − R)·C = p′ − R·p0
bool rotationCenterFromTurn(const QPointF& p0, const QPointF& pTurned, double dThetaRad, QPointF* pCenter, QString* pWhy) {
    const double dHalf = std::sin(dThetaRad / 2.0);   // 20261012 ZJH det(I − R) = 4·sin²(θ/2)
    if (!pCenter || std::fabs(dHalf) < 1e-6) {        // 20261031 ZJH 没有输出位置，或转角近于零矩阵奇异
        if (pWhy) *pWhy = QCoreApplication::translate("PrecisionMath", "转角太小，求不出旋转中心");  // 20261031 ZJH 写明原因（调用方可不要）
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

// 20261031 ZJH 步进线性度：命令与实测按去程、回程分段拟合，给出增益、线性误差与死区
bool stepLinearity(const QVector<double>& vecCommand, const QVector<double>& vecMeasured, StepLinearity* pOut, QString* pWhy) {
    auto fnFail = [pWhy](const QString& strWhy) {  // 20261031 ZJH 失败出口：写原因并返回假
        if (pWhy) *pWhy = strWhy;                  // 20261031 ZJH 调用方要原因才写
        return false;   // 20261012 ZJH 返回失败
    };
    if (!pOut) return fnFail(QString());                      // 20261031 ZJH 没有输出位置：返回失败，原因给空串
    const int nCount = static_cast<int>(vecCommand.size());   // 20261012 ZJH 点数（起点 + 每步之后）
    // 20261031 ZJH 命令与实测点数不一样就算不了
    if (vecMeasured.size() != vecCommand.size()) return fnFail(QCoreApplication::translate("PrecisionMath", "命令与实测的点数不一样"));
    // 20261031 ZJH 少于 5 点：去程、回程各至少两步
    if (nCount < 5) return fnFail(QCoreApplication::translate("PrecisionMath", "去程、回程各至少要走两步"));
    const int nDir = signOf(vecCommand[1] - vecCommand[0]);   // 20261012 ZJH 去程方向
    if (nDir == 0) return fnFail(QCoreApplication::translate("PrecisionMath", "第一步没有动"));  // 20261031 ZJH 第一步没动，定不了方向
    int nRev = 1;   // 20261012 ZJH 折返点：去程最后一点
    while (nRev + 1 < nCount && signOf(vecCommand[nRev + 1] - vecCommand[nRev]) == nDir) ++nRev;  // 20261031 ZJH 沿去程方向一直走到折返点
    for (int i = nRev + 1; i < nCount; ++i) {   // 20261012 ZJH 回程每一步都要反向（不许再折返）
        // 20261031 ZJH 回程里有一步不是反向：走法不对
        if (signOf(vecCommand[i] - vecCommand[i - 1]) != -nDir) return fnFail(QCoreApplication::translate("PrecisionMath", "走法不对：要先单调去、再单调回"));
    }
    if (nRev < 2) return fnFail(QCoreApplication::translate("PrecisionMath", "去程至少要走两步"));  // 20261031 ZJH 去程步数不够
    if (nCount - 1 - nRev < 2) return fnFail(QCoreApplication::translate("PrecisionMath", "回程至少要走两步"));  // 20261031 ZJH 回程步数不够
    // 20261012 ZJH 去程：起点到折返点；回程：折返之后各点（折返那一步含反向间隙，不进回程的斜率）
    const QVector<double> vecCf = vecCommand.mid(0, nRev + 1), vecMf = vecMeasured.mid(0, nRev + 1);
    const QVector<double> vecCb = vecCommand.mid(nRev + 1), vecMb = vecMeasured.mid(nRev + 1);           // 20261031 ZJH 回程的命令与实测
    double dKf = 0.0, dBf = 0.0, dKb = 0.0, dBb = 0.0;   // 20261012 ZJH 去程 / 回程的斜率与截距
    // 20261031 ZJH 去程、回程各拟合一条直线，任一失败就算不了
    if (!fitLine(vecCf, vecMf, &dKf, &dBf) || !fitLine(vecCb, vecMb, &dKb, &dBb)) return fnFail(QCoreApplication::translate("PrecisionMath", "拟合不出去程或回程"));
    StepLinearity slOut;   // 20261012 ZJH 交回
    slOut.dGainForward = dKf;              // 20261031 ZJH 去程增益（实测 / 命令的斜率）
    slOut.dGainBackward = dKb;             // 20261031 ZJH 回程增益
    slOut.dLinearityPct = std::max(std::fabs(dKf - 1.0), std::fabs(dKb - 1.0)) * 100.0;  // 20261031 ZJH 线性误差：两程增益偏离 1 的较大者，换成百分数
    const double dCr = vecCommand[nRev];   // 20261012 ZJH 折返处的命令位置
    slOut.dDeadZone = std::fabs((dKf * dCr + dBf) - (dKb * dCr + dBb));   // 20261012 ZJH 两条线在折返处的差 = 反向时丢掉的那一截
    slOut.nReversal = nRev;                // 20261031 ZJH 记下折返点下标
    *pOut = slOut;  // 20261031 ZJH 整体写出
    return true;   // 20261012 ZJH 返回算出
}

}   // 20261012 ZJH namespace quartz::vision::precision
