#include "FindCircleParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& FindCircleParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("circleRoi", "圆区域", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"radius", 40.0}});
        roi.lstEnumText = {QStringLiteral("circle")}; roi.strTip = QStringLiteral("相对基准坐标系的期望圆：圆心与半径"); v.push_back(roi);
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0); l1.varMin = 2.0; l1.varMax = 500.0; v.push_back(l1);
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0); l2.varMin = 1.0; l2.varMax = 100.0; v.push_back(l2);
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30); nm.varMin = 5; nm.varMax = 360; v.push_back(nm);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5); ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec dmin = spec("diameterMin", "直径下限", T::Judge, "判定", P::Double, -1e9); dmin.varMin = -1e9; dmin.varMax = 1e9; dmin.strSuffix = QStringLiteral("px"); dmin.nDecimals = 3; v.push_back(dmin);
        abi::ParamSpec dmax = spec("diameterMax", "直径上限", T::Judge, "判定", P::Double, 1e9); dmax.varMin = -1e9; dmax.varMax = 1e9; dmax.strSuffix = QStringLiteral("px"); dmax.nDecimals = 3; v.push_back(dmax);
        return v;
    }();
    return s_vecSpecs;
}
bool FindCircleParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap r = c.value(QStringLiteral("circleRoi")).toMap();
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dRadius = r.value(QStringLiteral("radius")).toDouble();
    m_dLen1 = c.value(QStringLiteral("measureLength1")).toDouble(); m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dDiameterMin = c.value(QStringLiteral("diameterMin")).toDouble(); m_dDiameterMax = c.value(QStringLiteral("diameterMax")).toDouble();
    return true;
}
void FindCircleParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("circleRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("measureLength1"), m_dLen1); o.insert(QStringLiteral("measureLength2"), m_dLen2);
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures); o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("diameterMin"), m_dDiameterMin); o.insert(QStringLiteral("diameterMax"), m_dDiameterMax);
}
void FindCircleParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
