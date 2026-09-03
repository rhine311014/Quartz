#include "ImageSourceParams.h"
namespace quartz::tools {
const QVector<abi::ParamSpec>& ImageSourceParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec gray;
        gray.strKey = QStringLiteral("toGray");
        gray.strLabel = QStringLiteral("转灰度");
        gray.tier = abi::ParamTier::Field;
        gray.strGroup = QStringLiteral("采集");
        gray.type = abi::ParamType::Bool;
        gray.varDefault = true;
        gray.strTip = QStringLiteral("多通道相机图转单通道灰度；S1 的四个算子都只吃灰度");
        return QVector<abi::ParamSpec>{gray};
    }();
    return s_vecSpecs;
}
bool ImageSourceParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(specs(), checked, pErr)) return false;
    m_bToGray = checked.value(QStringLiteral("toGray")).toBool();
    return true;
}
void ImageSourceParams::toJson(QJsonObject& o) const { o.insert(QStringLiteral("toGray"), m_bToGray); }
void ImageSourceParams::fromJson(const QJsonObject& o) { m_bToGray = o.value(QStringLiteral("toGray")).toBool(true); }
}
