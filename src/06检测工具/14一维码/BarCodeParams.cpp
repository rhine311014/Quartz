#include "BarCodeParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& BarCodeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // 20260905 ZJH ROI 只有 rect1 一种形状：不设「shape」切换参数，唯一的 Roi 参数自己声明形状即可
        // （ParamSpec.h 约定：Roi 的形状写在 lstEnumText[0]，界面按它选编辑器，与是否存在 shape 依赖开关无关）
        abi::ParamSpec roi = spec("roi", "读码区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 479.0}, {"c2", 639.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        v.push_back(roi);
        // 20260905 ZJH 码制枚举：'auto' 之外的取值是标准码制的通用名（Code 128/EAN-13 等），现场沿用行业惯用英文名，
        // 不强行翻译成中文——翻译反而增加现场对照条码规格书时的认知负担
        abi::ParamSpec codeType = spec("codeType", "码制", T::Field, "解码", P::Enum, QStringLiteral("auto"));
        codeType.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("Code 128"), QStringLiteral("Code 39"), QStringLiteral("EAN-13"),
                                  QStringLiteral("EAN-8"), QStringLiteral("UPC-A"), QStringLiteral("2/5 Interleaved"), QStringLiteral("Codabar")};
        codeType.lstEnumText = {QStringLiteral("自动"), QStringLiteral("Code 128"), QStringLiteral("Code 39"), QStringLiteral("EAN-13"),
                                 QStringLiteral("EAN-8"), QStringLiteral("UPC-A"), QStringLiteral("2/5 Interleaved"), QStringLiteral("Codabar")};
        v.push_back(codeType);
        abi::ParamSpec esmin = spec("elementSizeMin", "最小模块宽", T::Field, "解码", P::Double, 1.5); esmin.varMin = 1.0; esmin.varMax = 50.0; v.push_back(esmin);
        abi::ParamSpec timeout = spec("timeoutMs", "解码超时", T::Field, "解码", P::Int, 100); timeout.varMin = 1; timeout.varMax = 5000; timeout.strSuffix = QStringLiteral("ms"); v.push_back(timeout);
        // 20260905 ZJH Text 类型不需要 varMin/varMax：比对文本没有范围概念，非空即启用比对
        v.push_back(spec("expectText", "比对文本", T::Judge, "判定", P::Text, QString()));
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH countMax 默认 1e9，varMax 必须同为 1e9（Task 3 踩过的哨兵钳制坑：默认值必须落在 [varMin,varMax] 内，
        // 否则 FlowEngine 两级 validate() 会把哨兵钳掉）；countMin 默认 1，varMin 用 -1e9 同样满足「默认值在范围内」
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Double, 1.0); cmin.varMin = -1e9; cmin.varMax = 1e9; v.push_back(cmin);
        abi::ParamSpec cmax = spec("countMax", "个数上限", T::Judge, "判定", P::Double, 1e9); cmax.varMin = -1e9; cmax.varMax = 1e9; v.push_back(cmax);
        return v;
    }();
    return s_vecSpecs;
}
bool BarCodeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap roi = c.value(QStringLiteral("roi")).toMap();
    m_roi.dR1 = roi.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = roi.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = roi.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = roi.value(QStringLiteral("c2")).toDouble();
    m_strCodeType = c.value(QStringLiteral("codeType")).toString();
    m_dElementSizeMin = c.value(QStringLiteral("elementSizeMin")).toDouble();
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();
    m_strExpectText = c.value(QStringLiteral("expectText")).toString();
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble();
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    return true;
}
void BarCodeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("codeType"), m_strCodeType);
    o.insert(QStringLiteral("elementSizeMin"), m_dElementSizeMin);
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);
    o.insert(QStringLiteral("expectText"), m_strExpectText);
    o.insert(QStringLiteral("countMin"), m_dCountMin);
    o.insert(QStringLiteral("countMax"), m_dCountMax);
}
void BarCodeParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
