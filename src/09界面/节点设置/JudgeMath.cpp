#include "JudgeMath.h"

#include <cmath>

namespace quartz::ui {

namespace {
// 20260914 ZJH 按小数位四舍五入。用 std::round 而不是 QString::number 再转回：后者绕一圈字符串，
// 而且 'g' 格式在大数上会切成科学计数
double roundTo(double d, int nDecimals) {
    if (nDecimals <= 0) return std::round(d);
    const double dScale = std::pow(10.0, nDecimals);
    return std::round(d * dScale) / dScale;
}
}   // namespace

ToleranceRange toleranceRange(double dValue, double dTol, bool bPercent, int nDecimals) {
    // 20260914 ZJH 负公差按绝对值：±(-2) 没有意义，写它的人想表达的就是 ±2。不在这里报错——
    // 这是个纯算术函数，报错该在界面收输入的那一刻做
    const double dAbsTol = std::fabs(dTol);
    // 20260914 ZJH 百分比按**当前值的绝对值**算幅度：当前值是负数时（位置偏移可以为负），
    // ±2% 的幅度仍然是正的，否则 min/max 会翻过来
    const double dDelta = bPercent ? std::fabs(dValue) * dAbsTol / 100.0 : dAbsTol;
    ToleranceRange r;
    r.dMin = roundTo(dValue - dDelta, nDecimals);
    r.dMax = roundTo(dValue + dDelta, nDecimals);
    return r;
}

QString fieldOfSource(const QString& strSource) {
    const int nDot = strSource.lastIndexOf(QLatin1Char('.'));
    // 20260914 ZJH 取**最后一个**点号之后：节点名本身可能带点（用户起的名字，"工位1.找圆"这种见过）
    return nDot < 0 ? strSource : strSource.mid(nDot + 1);
}

LimitKeys limitKeysFor(const QVector<abi::ParamSpec>& vecSpecs, const QString& strField) {
    LimitKeys keys;
    if (strField.isEmpty()) return keys;
    // 20260914 ZJH 只认 tier==Judge 的规格：Field/Expert 里也有叫 xxxMin 的（比如搜索范围 scaleRowMin），
    // 那些是算法参数不是判定限，改了会把算子搞坏。先精确找 `<字段>Min/Max`
    const QString strMin = strField + QStringLiteral("Min");
    const QString strMax = strField + QStringLiteral("Max");
    bool bHasBareMin = false, bHasBareMax = false;
    for (const abi::ParamSpec& spec : vecSpecs) {
        if (spec.tier != abi::ParamTier::Judge) continue;
        if (spec.strKey == strMin) keys.strMinKey = spec.strKey;
        else if (spec.strKey == strMax) keys.strMaxKey = spec.strKey;
        else if (spec.strKey == QLatin1String("min")) bHasBareMin = true;
        else if (spec.strKey == QLatin1String("max")) bHasBareMax = true;
    }
    if (keys.found()) return keys;
    // 20260914 ZJH 回落到裸的 min/max（卡尺、浓淡）。**只在精确名一个都没找到时**才回落——
    // 一个算子同时有 diameterMin 与 min 时，min 管的必定是别的项，不能拿来改直径
    if (bHasBareMin) keys.strMinKey = QStringLiteral("min");
    if (bHasBareMax) keys.strMaxKey = QStringLiteral("max");
    return keys;
}

QString limitEditError(const LimitKeys& keys, double dMin, double dMax) {
    const bool bMin = !keys.strMinKey.isEmpty();   // 这一项有下限参数
    const bool bMax = !keys.strMaxKey.isEmpty();   // 这一项有上限参数
    if (!bMin && !bMax) return QStringLiteral("这一项没有可改的上下限参数");
    if (bMin && !std::isfinite(dMin)) return QStringLiteral("下限不是一个数");
    if (bMax && !std::isfinite(dMax)) return QStringLiteral("上限不是一个数");
    // 20260915 ZJH 相等允许（点公差），只拦「下限大于上限」
    if (bMin && bMax && dMin > dMax) {
        return QStringLiteral("下限 %1 大于上限 %2——写反了每一件都会判 NG").arg(QString::number(dMin, 'g', 6), QString::number(dMax, 'g', 6));
    }
    return QString();   // 合法
}

}
