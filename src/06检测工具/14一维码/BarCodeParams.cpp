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
        // 20260910 ZJH T2 P1 新键一律追加在现有条目之后（JSON 按键名读写，顺序不影响老配方兼容）：
        // 尺寸上限/方向/方向容差/量测阈值/提前停止/多码制清单，六键 + 输出新增 types（BarCodeTool.cpp）
        abi::ParamSpec esmax = spec("elementSizeMax", "最大模块宽", T::Expert, "解码", P::Double, 8.0);
        esmax.varMin = 1.0; esmax.varMax = 100.0; esmax.nDecimals = 1;
        esmax.strTip = QStringLiteral("HALCON find_bar_code 的 element_size_max：模块最大宽度（像素），非严格上限——超出仍可能被找到，用于圈定候选搜索范围");
        v.push_back(esmax);
        abi::ParamSpec ori = spec("orientation", "预期方向", T::Expert, "解码", P::Double, 0.0);
        ori.varMin = -90.0; ori.varMax = 90.0; ori.nDecimals = 1;
        ori.strTip = QStringLiteral("HALCON find_bar_code 的 orientation：条码预期方向角（度），配合 orientationTol 限定候选方向范围");
        v.push_back(ori);
        abi::ParamSpec oriTol = spec("orientationTol", "方向容差", T::Expert, "解码", P::Double, 90.0);
        oriTol.varMin = 0.0; oriTol.varMax = 90.0; oriTol.nDecimals = 1;
        oriTol.strTip = QStringLiteral("HALCON find_bar_code 的 orientation_tol：方向容差（度），有效范围 [orientation-tol, orientation+tol]；90=任意方向（不限）");
        v.push_back(oriTol);
        abi::ParamSpec measThresh = spec("measThresh", "量测阈值", T::Expert, "解码", P::Double, 0.05);
        // 20260910 ZJH 终审修复波 Minor：HALCON set_bar_code_param.html 原文 meas_thresh 取值域是 (0.0, .., 1.0]，不含 0.0——填 0 不会被这里挡住，会一路带到 run() 里才被 HALCON 拒绝抛异常，现场看到的是莫名其妙的 Failed（故障色），下限收紧到 0.01 把非法边界值挡在参数校验层
        measThresh.varMin = 0.01; measThresh.varMax = 1.0; measThresh.nDecimals = 2;
        measThresh.strTip = QStringLiteral("HALCON find_bar_code 的 meas_thresh：扫描线边缘检测阈值，相对灰度动态范围的比例值；噪声大/干扰多时适当调高");
        v.push_back(measThresh);
        abi::ParamSpec stopNum = spec("stopAfterResultNum", "提前停止个数", T::Field, "解码", P::Int, 0);
        stopNum.varMin = 0; stopNum.varMax = 100;
        stopNum.strTip = QStringLiteral("HALCON find_bar_code 的 stop_after_result_num：成功解码 N 个即停；0=不限（不下发该参数，保持全部解码）");
        v.push_back(stopNum);
        abi::ParamSpec codeTypes = spec("codeTypes", "多码制清单", T::Field, "解码", P::Text, QString());
        codeTypes.strTip = QStringLiteral("逗号分隔的多码制清单，取值须在「码制」枚举内（不含 auto）；非空时覆盖单选的「码制」参数，以多值传给 find_bar_code");
        v.push_back(codeTypes);
        return v;
    }();
    return s_vecSpecs;
}
bool BarCodeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    // 20260910 ZJH 修复轮 1（评审 Important I1）：element_size_max/element_size_min 跨键一致性——HALCON
    // set_bar_code_param.html 原文「the consistency of the parameters 'element_size_min' and
    // 'element_size_max' is verified. Both parameters should be set in the same call.」，两者不满足
    // max≥min 时 SetBarCodeParam 可能要到 run() 里才抛异常，现场看到的是一次莫名其妙的 Failed（故障色），
    // 而不是「参数填错了」。挪到这里当场拒绝，与下面 codeTypes 校验、CaliperParams::fromSet 的
    // sigma≤0.5×len1 同一条纪律：跨键校验必须在写成员之前做，拒绝要等于「一个字都没改」
    const double dElementSizeMin = c.value(QStringLiteral("elementSizeMin")).toDouble();
    const double dElementSizeMax = c.value(QStringLiteral("elementSizeMax")).toDouble();
    if (dElementSizeMax < dElementSizeMin) {
        // 20260910 ZJH 终审修复波 Minor：老配方若单独把 elementSizeMin 调大到超过缺省的 elementSizeMax（8.0）就会
        // 触发这条拒绝，文案补一句该调哪个键，不然用户只看到两个数值、不知道是该调低 min 还是调高 max
        if (pErr) *pErr = QStringLiteral("element_size_max=%1 小于 element_size_min=%2；请同时调高 elementSizeMax（缺省 8.0）").arg(dElementSizeMax, 0, 'f', 2).arg(dElementSizeMin, 0, 'f', 2);
        return false;
    }
    // 20260910 ZJH 跨键校验必须在写成员**之前**做（与 CaliperParams::fromSet 同一条纪律，ParamSet::validate
    // 终审 I4）：「拒绝」要等于「一个字都没改」。codeTypes 是自由文本，ParamSet::validate 的 Text 分支不做任何
    // 校验（见 ParamSet.cpp），每一项是否为合法码制只能在这里查——按 codeType 的枚举表逐项核对，不含 auto
    // （auto 不是「某个具体码制」，多码制清单里出现它没有意义，直接当未知码制拒绝）
    const QString strCodeTypesRaw = c.value(QStringLiteral("codeTypes")).toString();
    QStringList lstCodeTypeList;
    if (!strCodeTypesRaw.trimmed().isEmpty()) {
        QVariantList lstEnumValues;
        for (const abi::ParamSpec& s : specs()) { if (s.strKey == QStringLiteral("codeType")) { lstEnumValues = s.lstEnumValue; break; } }
        const QStringList lstRaw = strCodeTypesRaw.split(QLatin1Char(','));
        for (const QString& strItem : lstRaw) {
            const QString strTrim = strItem.trimmed();   // 20260910 ZJH 逗号后带空格也要认："EAN-13, Code 128"
            if (strTrim.isEmpty()) continue;              // 20260910 ZJH 去空项：连续逗号/首尾逗号不当成一个码制
            if (strTrim == QStringLiteral("auto") || !lstEnumValues.contains(strTrim)) {
                if (pErr) *pErr = QStringLiteral("未知码制：%1").arg(strTrim);
                return false;
            }
            lstCodeTypeList.push_back(strTrim);
        }
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap roi = c.value(QStringLiteral("roi")).toMap();
    m_roi.dR1 = roi.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = roi.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = roi.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = roi.value(QStringLiteral("c2")).toDouble();
    m_strCodeType = c.value(QStringLiteral("codeType")).toString();
    // 20260910 ZJH 修复轮 1：复用上面跨键校验时已经读出来的两个局部变量，不再重复 c.value(...) 查一遍
    m_dElementSizeMin = dElementSizeMin;
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();
    m_strExpectText = c.value(QStringLiteral("expectText")).toString();
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble();
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    m_dElementSizeMax = dElementSizeMax;
    m_dOrientation = c.value(QStringLiteral("orientation")).toDouble();
    m_dOrientationTol = c.value(QStringLiteral("orientationTol")).toDouble();
    m_dMeasThresh = c.value(QStringLiteral("measThresh")).toDouble();
    m_nStopAfterResultNum = c.value(QStringLiteral("stopAfterResultNum")).toInt();
    m_strCodeTypes = strCodeTypesRaw;
    m_lstCodeTypeList = lstCodeTypeList;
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
    // 20260910 ZJH 六个新键照常落盘；反向的 fromJson 走 ParamSet::validate，老配方缺这六个键时自动填 specs() 缺省
    o.insert(QStringLiteral("elementSizeMax"), m_dElementSizeMax);
    o.insert(QStringLiteral("orientation"), m_dOrientation);
    o.insert(QStringLiteral("orientationTol"), m_dOrientationTol);
    o.insert(QStringLiteral("measThresh"), m_dMeasThresh);
    o.insert(QStringLiteral("stopAfterResultNum"), m_nStopAfterResultNum);
    o.insert(QStringLiteral("codeTypes"), m_strCodeTypes);
}
void BarCodeParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
