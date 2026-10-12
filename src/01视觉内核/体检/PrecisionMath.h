#pragma once
// ============================================================================
// 20261012 ZJH Q6 精度体检的计算（设计 §2）：第 2 步的 3σ、第 7 步按已知转角求旋转中心（R6）、第 8 步的步进线性度与反向死区。
// 20261012 ZJH 评审 A-M9：三点自由拟合圆随 R6 删掉（没有调用方；小转角下它的圆心误差约「噪声 × 2 / 转角²」，不该再被拿来用）
// 纯数学：不碰 HALCON、不碰界面。
// ============================================================================
#include <QPointF>
#include <QString>
#include <QVector>

namespace quartz::vision::precision {

// 20261012 ZJH 3σ：样本标准差（n − 1）的 3 倍；不足两个数返回 NaN
double sigma3(const QVector<double>& vecValues);

// 20261012 ZJH 已知转角求旋转中心（第 7 步）：点 p0 绕中心 C 转 dThetaRad（弧度，与坐标系同手性：x→y 为正）到 pTurned，
// 则 C = (I − R)⁻¹ (pTurned − R·p0)。比三点自由拟合圆稳得多（误差约「点的噪声 / 转角」，自由拟合约「噪声 × 2 / 转角²」）。
// 转角太小（|sin(θ/2)| < 1e-6）返回假
bool rotationCenterFromTurn(const QPointF& p0, const QPointF& pTurned, double dThetaRad, QPointF* pCenter, QString* pWhy);

// 20261012 ZJH 步进线性度与死区的结论
struct StepLinearity {
    double dGainForward = 0.0;    // 20261012 ZJH 去程：实测 / 命令的斜率
    double dGainBackward = 0.0;   // 20261012 ZJH 回程：同上
    double dLinearityPct = 0.0;   // 20261012 ZJH 线性误差：max(|去程斜率 − 1|, |回程斜率 − 1|) × 100（%）
    double dDeadZone = 0.0;       // 20261012 ZJH 反向死区：在折返那一点，去程与回程两条拟合线之差的绝对值（与输入同单位）
    int nReversal = -1;           // 20261012 ZJH 折返点下标（去程最后一点）
};
// 20261012 ZJH vecCommand：起点（0）与每走一步之后的命令位置；vecMeasured：同序的实测位置（都相对起点、同单位）。
// 走法：先单调去、再单调回（折返一次）；去程、回程各至少两步。不合要求返回假（*pWhy 说原因）
bool stepLinearity(const QVector<double>& vecCommand, const QVector<double>& vecMeasured, StepLinearity* pOut, QString* pWhy);

}   // 20261012 ZJH namespace quartz::vision::precision
