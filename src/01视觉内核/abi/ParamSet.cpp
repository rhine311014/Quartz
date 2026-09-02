#include "ParamSet.h"

namespace quartz::abi {

void ParamSet::set(const QString& strKey, const QVariant& value) { m_map.insert(strKey, value); }
QVariant ParamSet::value(const QString& strKey, const QVariant& varDefault) const { return m_map.value(strKey, varDefault); }
bool ParamSet::contains(const QString& strKey) const { return m_map.contains(strKey); }
QStringList ParamSet::keys() const { return m_map.keys(); }
QJsonObject ParamSet::toJson() const { return QJsonObject::fromVariantMap(m_map); }
ParamSet ParamSet::fromJson(const QJsonObject& o) { ParamSet ps; ps.m_map = o.toVariantMap(); return ps; }

bool ParamSet::validate(const QVector<ParamSpec>& specs, ParamSet& io, QString* pErr, QStringList* pCorrections) {
    for (const ParamSpec& spec : specs) {
        if (!io.contains(spec.strKey)) { io.set(spec.strKey, spec.varDefault); continue; }   // 20260902 ZJH 缺省填入不算修正
        const QVariant varOld = io.value(spec.strKey);
        switch (spec.type) {
        case ParamType::Int: {
            qlonglong n = varOld.toLongLong();
            if (spec.varMin.isValid() && n < spec.varMin.toLongLong()) n = spec.varMin.toLongLong();
            if (spec.varMax.isValid() && n > spec.varMax.toLongLong()) n = spec.varMax.toLongLong();
            // 20260902 ZJH 奇数约束：偶数加一；加一越上界就减二，仍是奇数且不越界
            if (spec.bOddOnly && n % 2 == 0) { n += 1; if (spec.varMax.isValid() && n > spec.varMax.toLongLong()) n -= 2; }
            if (n != varOld.toLongLong()) {
                io.set(spec.strKey, n);
                if (pCorrections) *pCorrections << QStringLiteral("%1: %2 -> %3").arg(spec.strKey).arg(varOld.toLongLong()).arg(n);
            }
            break;
        }
        case ParamType::Double: {
            double d = varOld.toDouble();
            if (spec.varMin.isValid() && d < spec.varMin.toDouble()) d = spec.varMin.toDouble();
            if (spec.varMax.isValid() && d > spec.varMax.toDouble()) d = spec.varMax.toDouble();
            if (d != varOld.toDouble()) {
                io.set(spec.strKey, d);
                if (pCorrections) *pCorrections << QStringLiteral("%1: %2 -> %3").arg(spec.strKey).arg(varOld.toDouble()).arg(d);
            }
            break;
        }
        case ParamType::Enum: {
            // 20260902 ZJH 枚举没有「最近的合法值」，改不了就拒绝，让界面回显原因
            if (!spec.lstEnumValue.contains(varOld)) {
                if (pErr) *pErr = QStringLiteral("键 %1 的值 %2 不在枚举表内").arg(spec.strKey, varOld.toString());
                return false;
            }
            break;
        }
        case ParamType::Bool: case ParamType::Text: case ParamType::Button: case ParamType::Roi:
            break;
        }
    }
    return true;
}

}
