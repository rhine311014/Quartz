#include "CaliperParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& CaliperParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("measureRoi", "量测矩形", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"phi", 0.0}, {"len1", 100.0}, {"len2", 10.0}});
        roi.lstEnumText = {QStringLiteral("rect2")}; roi.strTip = QStringLiteral("相对基准坐标系；phi 为弧度，len1 沿量测方向的半长"); v.push_back(roi);
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0); sg.varMin = 0.4; sg.varMax = 10.0; v.push_back(sg);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        abi::ParamSpec sel = spec("pairSelect", "取对", T::Field, "边提取", P::Enum, QStringLiteral("widest"));
        sel.lstEnumText = {QStringLiteral("首对"), QStringLiteral("末对"), QStringLiteral("最宽")}; sel.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("widest")}; v.push_back(sel);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mn = spec("min", "宽度下限", T::Judge, "判定", P::Double, -1e9); mn.varMin = -1e9; mn.varMax = 1e9; mn.strSuffix = QStringLiteral("px"); mn.nDecimals = 3; v.push_back(mn);
        abi::ParamSpec mx = spec("max", "宽度上限", T::Judge, "判定", P::Double, 1e9); mx.varMin = -1e9; mx.varMax = 1e9; mx.strSuffix = QStringLiteral("px"); mx.nDecimals = 3; v.push_back(mx);
        return v;
    }();
    return s_vecSpecs;
}
bool CaliperParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap r = c.value(QStringLiteral("measureRoi")).toMap();
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dPhi = r.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r.value(QStringLiteral("len2")).toDouble();
    m_dSigma = c.value(QStringLiteral("sigma")).toDouble();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_strPairSelect = c.value(QStringLiteral("pairSelect")).toString();
    m_dMin = c.value(QStringLiteral("min")).toDouble();
    m_dMax = c.value(QStringLiteral("max")).toDouble();
    return true;
}
void CaliperParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("measureRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("sigma"), m_dSigma); o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("pairSelect"), m_strPairSelect);
    o.insert(QStringLiteral("min"), m_dMin); o.insert(QStringLiteral("max"), m_dMax);
}
void CaliperParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
