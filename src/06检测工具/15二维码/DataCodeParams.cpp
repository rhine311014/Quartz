#include "DataCodeParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& DataCodeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // 20260905 ZJH ROI 只有 rect1 一种形状：不设「shape」切换参数，唯一的 Roi 参数自己声明形状即可（与一维码同款）
        abi::ParamSpec roi = spec("roi", "读码区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 479.0}, {"c2", 639.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        v.push_back(roi);
        // 20260905 ZJH 符号类型枚举：create_data_code_2d_model.html 核实的合法 SymbolType 取值（brief 给定的 5 种），
        // 没有 "auto"——类型在建模时就定死，运行时不能像一维码那样临时切换判别
        abi::ParamSpec codeType = spec("codeType", "类型", T::Field, "解码", P::Enum, QStringLiteral("Data Matrix ECC 200"));
        codeType.lstEnumValue = {QStringLiteral("Data Matrix ECC 200"), QStringLiteral("QR Code"), QStringLiteral("Micro QR Code"),
                                  QStringLiteral("PDF417"), QStringLiteral("Aztec Code")};
        // 20260905 ZJH lstEnumText 是 QStringList、lstEnumValue 是 QVariantList，类型不同不能直接赋值；
        // 行业惯用英文名，不强行翻译（与一维码码制同一取舍），文本与取值逐一同名
        codeType.lstEnumText = {QStringLiteral("Data Matrix ECC 200"), QStringLiteral("QR Code"), QStringLiteral("Micro QR Code"),
                                 QStringLiteral("PDF417"), QStringLiteral("Aztec Code")};
        v.push_back(codeType);
        // 20260905 ZJH 识别档位：set_data_code_2d_param.html 'default_parameters' 核实的三档取值，速度换识别率，
        // 默认给最快的 standard——现场读不出来再往上调，反过来（默认 maximum）会让节拍在没人察觉的情况下变慢
        abi::ParamSpec preset = spec("preset", "识别档位", T::Field, "解码", P::Enum, QStringLiteral("standard_recognition"));
        preset.lstEnumValue = {QStringLiteral("standard_recognition"), QStringLiteral("enhanced_recognition"), QStringLiteral("maximum_recognition")};
        preset.lstEnumText = {QStringLiteral("标准"), QStringLiteral("增强"), QStringLiteral("最高")};
        v.push_back(preset);
        // 20260905 ZJH 极性：set_data_code_2d_param.html 'polarity' 核实的三档取值，默认 any（不预设明暗关系，
        // 现场来料可能明暗不定）——该文档同时确认 polarity 适用于全部 5 种支持的符号类型（"All 2D code types" 分组）
        abi::ParamSpec polarity = spec("polarity", "极性", T::Field, "解码", P::Enum, QStringLiteral("any"));
        polarity.lstEnumValue = {QStringLiteral("any"), QStringLiteral("dark_on_light"), QStringLiteral("light_on_dark")};
        polarity.lstEnumText = {QStringLiteral("不限"), QStringLiteral("深底浅码"), QStringLiteral("浅底深码")};
        v.push_back(polarity);
        // 20260905 ZJH timeout：set_data_code_2d_param.html 确认 2D 码同样支持该参数（毫秒，<=0 关闭超时），
        // Suggested values 给的是 20..100，这里默认 200 留出余量
        abi::ParamSpec timeout = spec("timeoutMs", "解码超时", T::Field, "解码", P::Int, 200); timeout.varMin = 1; timeout.varMax = 5000; timeout.strSuffix = QStringLiteral("ms"); v.push_back(timeout);
        // 20260905 ZJH Text 类型不需要 varMin/varMax：比对文本没有范围概念，非空即启用比对
        v.push_back(spec("expectText", "比对文本", T::Judge, "判定", P::Text, QString()));
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH countMax 默认 1e9，varMax 必须同为 1e9（Task 3 踩过的哨兵钳制坑：默认值必须落在 [varMin,varMax] 内，
        // 否则 FlowEngine 两级 validate() 会把哨兵钳掉，与一维码同一纪律）
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Double, 1.0); cmin.varMin = -1e9; cmin.varMax = 1e9; v.push_back(cmin);
        abi::ParamSpec cmax = spec("countMax", "个数上限", T::Judge, "判定", P::Double, 1e9); cmax.varMin = -1e9; cmax.varMax = 1e9; v.push_back(cmax);
        return v;
    }();
    return s_vecSpecs;
}
bool DataCodeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap roi = c.value(QStringLiteral("roi")).toMap();
    m_roi.dR1 = roi.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = roi.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = roi.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = roi.value(QStringLiteral("c2")).toDouble();
    m_strCodeType = c.value(QStringLiteral("codeType")).toString();
    m_strPreset = c.value(QStringLiteral("preset")).toString();
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();
    m_strExpectText = c.value(QStringLiteral("expectText")).toString();
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble();
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    return true;
}
void DataCodeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("codeType"), m_strCodeType);
    o.insert(QStringLiteral("preset"), m_strPreset);
    o.insert(QStringLiteral("polarity"), m_strPolarity);
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);
    o.insert(QStringLiteral("expectText"), m_strExpectText);
    o.insert(QStringLiteral("countMin"), m_dCountMin);
    o.insert(QStringLiteral("countMax"), m_dCountMax);
}
void DataCodeParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
