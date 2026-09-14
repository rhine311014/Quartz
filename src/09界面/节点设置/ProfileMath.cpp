// 20260915 ZJH U-06：幅值曲线控件的纯几何（见 ProfileMath.h 头注）
#include "ProfileMath.h"

#include <algorithm>
#include <cmath>

namespace quartz::ui {

ProfileScale profileScale(const QVector<double>& vecProfile, const QVector<double>& vecEdgeAmp, double dThreshold) {
    double dMin = 0.0, dMax = 0.0;   // 0 永远在范围里：阈值线是相对 0 的
    bool bAny = false;
    auto take = [&](double d) {
        if (std::isnan(d) || std::isinf(d)) return;
        if (!bAny) { dMin = std::min(0.0, d); dMax = std::max(0.0, d); bAny = true; }
        else { dMin = std::min(dMin, d); dMax = std::max(dMax, d); }
    };
    for (double d : vecProfile) take(d);
    for (double d : vecEdgeAmp) take(d);
    take(std::abs(dThreshold));
    take(-std::abs(dThreshold));
    ProfileScale s;
    if (!bAny || dMax - dMin <= 0.0) { s.dMin = -1.0; s.dMax = 1.0; return s; }
    const double dPad = (dMax - dMin) * 0.05;
    s.dMin = dMin - dPad;
    s.dMax = dMax + dPad;
    return s;
}

double valueToY(double dValue, const ProfileScale& scale, int nTop, int nHeight) {
    const double dRange = scale.dMax - scale.dMin;
    if (dRange <= 0.0 || nHeight <= 0) return nTop;
    return nTop + (scale.dMax - dValue) / dRange * nHeight;   // dMax 在上沿
}

double yToValue(double dY, const ProfileScale& scale, int nTop, int nHeight) {
    if (nHeight <= 0) return scale.dMax;
    return scale.dMax - (dY - nTop) / nHeight * (scale.dMax - scale.dMin);
}

int passingCandidates(const QVector<double>& vecEdgeAmp, double dThreshold) {
    int n = 0;
    for (double d : vecEdgeAmp) if (!std::isnan(d) && std::abs(d) >= dThreshold) ++n;
    return n;
}

QVector<double> toDoubles(const QVariantList& lst) {
    QVector<double> out;
    out.reserve(lst.size());
    for (const QVariant& v : lst) out.push_back(v.toDouble());
    return out;
}

}
