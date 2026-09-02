#pragma once
#include "AbiExport.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QVariantMap>
#include <QVector>

namespace quartz::abi {

// 20260902 ZJH 校验后的参数值集（spec §5.2 / §5.6）：算子的 applyParams 只收它；未知键原样保留（前向兼容）
class ParamSet {
public:
    QUARTZ_ABI_API void     set(const QString& strKey, const QVariant& value);
    QUARTZ_ABI_API QVariant value(const QString& strKey, const QVariant& varDefault = QVariant()) const;
    QUARTZ_ABI_API bool     contains(const QString& strKey) const;
    QUARTZ_ABI_API QStringList keys() const;
    QUARTZ_ABI_API QJsonObject toJson() const;
    QUARTZ_ABI_API static ParamSet fromJson(const QJsonObject& o);
    // 20260902 ZJH 热更新语义（spec §5.6）：能自动修正的修正并回显（钳到边界、偶数加一、缺省填入），
    // 不能的拒绝并给原因（枚举值不在表内）。pCorrections 每条形如 "key: 旧 -> 新"
    QUARTZ_ABI_API static bool validate(const QVector<ParamSpec>& specs, ParamSet& io, QString* pErr, QStringList* pCorrections = nullptr);
private:
    QVariantMap m_map;
};

}
