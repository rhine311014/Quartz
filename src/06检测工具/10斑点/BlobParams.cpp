#include "BlobParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& BlobParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        v.push_back(shape);
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);
        // 20260904 ZJH 裁定：brief 原有 polarity 参数在此删除（矛盾说明见 BlobParams.h 头注）；
        // 灰度区间只由 grayMin/grayMax 决定，暗斑亮斑都用同一个 [min,max] 区间表达
        abi::ParamSpec gmin = spec("grayMin", "灰度下限", T::Field, "分割", P::Double, 0.0); gmin.varMin = 0.0; gmin.varMax = 255.0; v.push_back(gmin);
        abi::ParamSpec gmax = spec("grayMax", "灰度上限", T::Field, "分割", P::Double, 128.0); gmax.varMin = 0.0; gmax.varMax = 255.0; v.push_back(gmax);
        abi::ParamSpec amin = spec("areaMin", "单斑面积下限", T::Field, "筛选", P::Double, 20.0); amin.varMin = 1.0; amin.varMax = 1e9; v.push_back(amin);
        abi::ParamSpec amax = spec("areaMax", "单斑面积上限", T::Field, "筛选", P::Double, 1e9); amax.varMin = 1.0; amax.varMax = 1e9; v.push_back(amax);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加轮廓上限", T::Expert, "显示", P::Int, 50); mo.varMin = 0; mo.varMax = 500; v.push_back(mo);
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Double, -1e9); cmin.varMin = -1e9; cmin.varMax = 1e9; v.push_back(cmin);
        abi::ParamSpec cmax = spec("countMax", "个数上限", T::Judge, "判定", P::Double, 1e9); cmax.varMin = -1e9; cmax.varMax = 1e9; v.push_back(cmax);
        abi::ParamSpec asmin = spec("areaSumMin", "总面积下限", T::Judge, "判定", P::Double, -1e9); asmin.varMin = -1e9; asmin.varMax = 1e9; asmin.strSuffix = QStringLiteral("px2"); asmin.nDecimals = 1; v.push_back(asmin);
        abi::ParamSpec asmax = spec("areaSumMax", "总面积上限", T::Judge, "判定", P::Double, 1e9); asmax.varMin = -1e9; asmax.varMax = 1e9; asmax.strSuffix = QStringLiteral("px2"); asmax.nDecimals = 1; v.push_back(asmax);
        return v;
    }();
    return s_vecSpecs;
}
bool BlobParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    // 20260904 ZJH 修复轮 1：三组 ROI 无条件全读，不再按 shape 挑着读。rect2 与 circle 现在各存各的中心
    // （dRow2/dCol2 与 dRowC/dColC），不存在「读哪个」的选择；若只读当前形状那组，另外两组会停在
    // ParamSpec 的默认值上，toJson() 再把默认值写回去，用户在非当前形状里调好的框就被静默冲掉了
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();
    m_dGrayMin = c.value(QStringLiteral("grayMin")).toDouble(); m_dGrayMax = c.value(QStringLiteral("grayMax")).toDouble();
    m_dAreaMin = c.value(QStringLiteral("areaMin")).toDouble(); m_dAreaMax = c.value(QStringLiteral("areaMax")).toDouble();
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble(); m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    m_dAreaSumMin = c.value(QStringLiteral("areaSumMin")).toDouble(); m_dAreaSumMax = c.value(QStringLiteral("areaSumMax")).toDouble();
    return true;
}
void BlobParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("shape"), m_roi.strShape);
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("grayMin"), m_dGrayMin); o.insert(QStringLiteral("grayMax"), m_dGrayMax);
    o.insert(QStringLiteral("areaMin"), m_dAreaMin); o.insert(QStringLiteral("areaMax"), m_dAreaMax);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);
    o.insert(QStringLiteral("countMin"), m_dCountMin); o.insert(QStringLiteral("countMax"), m_dCountMax);
    o.insert(QStringLiteral("areaSumMin"), m_dAreaSumMin); o.insert(QStringLiteral("areaSumMax"), m_dAreaSumMax);
}
void BlobParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
