// 20260915 ZJH U-06：幅值曲线控件的纯几何（见 ProfileMath.h 头注）
#include "ProfileMath.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P5a：instanceTagText

#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260922 ZJH 见头文件。三条退化判据，每一条都对应一种会画出错图的输入
ProfileSplit profileSplit(int nTotal, int nProfileLen) {
    if (nTotal <= 0) return {0, 0};                                  // 没数据
    // 长度非法（0 / 1 / 负数）、或比总长还大：当作"只有一条"。
    // nProfileLen == 1 也归到这里——每条只有一个点画不成曲线，而且那多半是调用方传错了
    if (nProfileLen <= 1 || nProfileLen > nTotal) return {nTotal, 1};
    // 除不尽：说明这两个数对不上（算子与界面版本不一致之类）。不要"画到哪算哪"——
    // 最后那条残缺的会在图上拖出一条不存在的斜线。整个退化成一条，宁可不切
    if (nTotal % nProfileLen != 0) return {nTotal, 1};
    return {nProfileLen, nTotal / nProfileLen};
}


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

QString profileHeaderText(double dThreshold, int nPass, int nTotal, int nInst, bool bCavity) {
    const QString strBody = QCoreApplication::translate("quartz::ui::ProfileMath", "阈值 %1 · %2 / %3 个候选过阈值 · 拖红线改阈值")
                                .arg(QString::number(dThreshold, 'g', 4)).arg(nPass).arg(nTotal);
    if (nInst < 0) return strBody;                                              // 不是逐个的：原样
    return QCoreApplication::translate("quartz::ui::ProfileMath", "幅值曲线 · %1 · %2").arg(abi::instanceTagText(nInst, bCavity), strBody);   // 1 起（R1）；穴位「3 号穴」（P5a）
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
