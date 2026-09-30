#include "DlSegmentParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处

namespace quartz::tools {

const QVector<abi::ParamSpec>& DlSegmentParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        dl::DlCommonParams::appendSpecs(v);   // 交付包、设备、检测区域、检测框、输入图
        abi::ParamSpec minReg = spec("minRegion", "最小区域", T::Field, "筛选", P::Double, 0.0);
        minReg.varMin = 0.0; minReg.varMax = 1e9; minReg.nDecimals = 1; minReg.strSuffix = QStringLiteral("px2");
        minReg.strTip = QStringLiteral("比它小的连通块不计（碎点、噪声），按原图像素算。"
                                       "模型输入比原图小时，模型上的一个像素在原图上就是一小块，碎点起步就有好几个像素");
        v.push_back(minReg);
        // 键叫 classAreasMax：「改限」按「检查项来源字段 + Max」找判定档参数（各类面积的来源字段是 classAreas），改哪一类都写这一个上限
        abi::ParamSpec areaMax = spec("classAreasMax", "缺陷面积上限", T::Judge, "判定", P::Double, 0.0);
        areaMax.varMin = 0.0; areaMax.varMax = 1e9; areaMax.nDecimals = 1; areaMax.strSuffix = QStringLiteral("px2");
        areaMax.strTip = QStringLiteral("每个缺陷类的面积都不许超过它（一个上限管全部缺陷类，第 0 类是背景不计）。"
                                        "缺省 0 = 一个缺陷像素都不许有；允许小瑕疵就调大，同时配合「最小区域」滤碎点");
        v.push_back(areaMax);
        return v;
    }();
    return s_vecSpecs;
}

bool DlSegmentParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DlSegment", pCorrections)) return false;
    m_common.read(c);
    m_dMinRegion = c.value(QStringLiteral("minRegion")).toDouble();
    m_dAreaMax = c.value(QStringLiteral("classAreasMax")).toDouble();
    return true;
}

void DlSegmentParams::toJson(QJsonObject& o) const {
    m_common.toJson(o);
    o.insert(QStringLiteral("minRegion"), m_dMinRegion);
    o.insert(QStringLiteral("classAreasMax"), m_dAreaMax);
}

void DlSegmentParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
