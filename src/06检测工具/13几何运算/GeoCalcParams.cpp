#include "GeoCalcParams.h"
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& GeoCalcParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        v.push_back(spec("nodeA", "元素 A 节点", T::Field, "输入", P::Text, QString()));
        abi::ParamSpec ka = spec("kindA", "元素 A 类型", T::Field, "输入", P::Enum, QStringLiteral("point"));
        ka.lstEnumText = {QStringLiteral("点"), QStringLiteral("线"), QStringLiteral("圆")};
        ka.lstEnumValue = {QStringLiteral("point"), QStringLiteral("line"), QStringLiteral("circle")};
        v.push_back(ka);
        v.push_back(spec("nodeB", "元素 B 节点", T::Field, "输入", P::Text, QString()));
        abi::ParamSpec kb = spec("kindB", "元素 B 类型", T::Field, "输入", P::Enum, QStringLiteral("line"));
        kb.lstEnumText = {QStringLiteral("点"), QStringLiteral("线"), QStringLiteral("圆")};
        kb.lstEnumValue = {QStringLiteral("point"), QStringLiteral("line"), QStringLiteral("circle")};
        v.push_back(kb);
        abi::ParamSpec ms = spec("measure", "度量", T::Field, "计算", P::Enum, QStringLiteral("distance"));
        ms.lstEnumText = {QStringLiteral("距离"), QStringLiteral("夹角"), QStringLiteral("交点"), QStringLiteral("垂距"), QStringLiteral("同心度")};
        ms.lstEnumValue = {QStringLiteral("distance"), QStringLiteral("angle"), QStringLiteral("intersect"), QStringLiteral("signed"), QStringLiteral("concentric")};
        v.push_back(ms);
        // 20260905 ZJH 评审已定下的哨兵纪律：varDefault 是哨兵值 ∓1e9 时，varMin/varMax 必须原样等于哨兵值，
        // 不能写成看似"合理"的较小上下界——否则 FlowEngine 两级 validate() 级联会把哨兵静默钳掉（Task 3 的教训）
        abi::ParamSpec vmin = spec("valueMin", "下限", T::Judge, "判定", P::Double, -1e9); vmin.varMin = -1e9; vmin.varMax = 1e9; vmin.nDecimals = 3;
        // 20260905 ZJH 评审 Important 2（Ruling 23）：intersect（交点）没有标量，这两个参数对它不参与判定——
        // 提示写进 strTip，避免用户以为给 intersect 设了下限就能卡掉"没求到交点"之类的场景
        vmin.strTip = QStringLiteral("对交点(intersect)度量无效——交点没有标量，判定只看是否求到交点");
        v.push_back(vmin);
        abi::ParamSpec vmax = spec("valueMax", "上限", T::Judge, "判定", P::Double, 1e9); vmax.varMin = -1e9; vmax.varMax = 1e9; vmax.nDecimals = 3;
        vmax.strTip = QStringLiteral("对交点(intersect)度量无效——交点没有标量，判定只看是否求到交点");
        v.push_back(vmax);
        return v;
    }();
    return s_vecSpecs;
}
bool GeoCalcParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strNodeA = c.value(QStringLiteral("nodeA")).toString();
    m_strKindA = c.value(QStringLiteral("kindA")).toString();
    m_strNodeB = c.value(QStringLiteral("nodeB")).toString();
    m_strKindB = c.value(QStringLiteral("kindB")).toString();
    m_strMeasure = c.value(QStringLiteral("measure")).toString();
    m_dValueMin = c.value(QStringLiteral("valueMin")).toDouble();
    m_dValueMax = c.value(QStringLiteral("valueMax")).toDouble();
    return true;
}
void GeoCalcParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("nodeA"), m_strNodeA);
    o.insert(QStringLiteral("kindA"), m_strKindA);
    o.insert(QStringLiteral("nodeB"), m_strNodeB);
    o.insert(QStringLiteral("kindB"), m_strKindB);
    o.insert(QStringLiteral("measure"), m_strMeasure);
    o.insert(QStringLiteral("valueMin"), m_dValueMin);
    o.insert(QStringLiteral("valueMax"), m_dValueMax);
}
void GeoCalcParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
