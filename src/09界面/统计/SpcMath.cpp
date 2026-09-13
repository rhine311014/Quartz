// 20260913 ZJH H2 P1：SPC 纯算术的实现。见 SpcMath.h 头注说明这一层为什么要单独存在。
#include "SpcMath.h"
#include <cmath>

namespace quartz::ui {

SpcLimits computeLimits(const QVector<double>& vecValues) {
    SpcLimits out;
    const int nCount = static_cast<int>(vecValues.size());
    if (nCount < 2) return out;      // 20260913 ZJH 少于 2 点没有移动极差，限线无从谈起

    double dSum = 0.0;
    for (double dV : vecValues) dSum += dV;
    out.dCenter = dSum / nCount;

    // 20260913 ZJH 移动极差：相邻两点差的绝对值，共 nCount-1 个
    double dMrSum = 0.0;
    for (int i = 1; i < nCount; ++i) dMrSum += std::fabs(vecValues[i] - vecValues[i - 1]);
    out.dMrBar = dMrSum / (nCount - 1);

    out.dSigmaWithin = out.dMrBar / kSpcD2;
    // 20260913 ZJH 用 kSpcA2I·MR̄ 而不是 3·σ̂：两者数学上等价（2.660 = 3/1.128），
    // 但前者与教科书和现场表格的写法一致，评审对得上
    out.dUclI = out.dCenter + kSpcA2I * out.dMrBar;
    out.dLclI = out.dCenter - kSpcA2I * out.dMrBar;
    out.dUclMr = kSpcD4 * out.dMrBar;
    out.nPoints = nCount;
    out.bValid = true;
    return out;
}

}
