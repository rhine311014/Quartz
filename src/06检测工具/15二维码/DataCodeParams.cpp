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
        polarity.lstEnumText = {QStringLiteral("不限"), QStringLiteral("浅底深码"), QStringLiteral("深底浅码")};   // 20260910 ZJH Task7 评审顺带发现：文档 dark_on_light=「symbol dark on a light background」即浅底深码，原两档文案写反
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
        // 20260910 ZJH T2 P1 Task 7 八个新键一律追加在现有条目之后（JSON 按键名读写，顺序只影响属性表的排布，
        // 不影响老配方兼容）。适用码制全部按本机 26.05 文档 set_data_code_2d_param.html 的分组标题抄写，
        // 并已用探针逐一实测确认（不支持的组合 HALCON 抛 #8831 Unknown parameter name / #8834 Invalid symbol size）
        abi::ParamSpec stopNum = spec("stopAfterResultNum", "提前停止个数", T::Field, "解码", P::Int, 0);
        stopNum.varMin = 0; stopNum.varMax = 1000;
        // 20260910 ZJH 这个键走的是 find_data_code_2d 的 GenParam（不是模型参数），全部码制通用，不会被拒
        stopNum.strTip = QStringLiteral("find_data_code_2d 的 stop_after_result_num：成功解码 N 个即停；0=不限（内部按 1000 下发）");
        v.push_back(stopNum);
        abi::ParamSpec modMin = spec("moduleSizeMin", "模块尺寸下限", T::Expert, "解码", P::Int, 0);
        modMin.varMin = 0; modMin.varMax = 100; modMin.strSuffix = QStringLiteral("px");
        modMin.strTip = QStringLiteral("set_data_code_2d_param 的 module_size_min（文档取值 1..100 px）：0=按识别档位预设不下发；PDF417 不支持该参数");
        v.push_back(modMin);
        abi::ParamSpec modMax = spec("moduleSizeMax", "模块尺寸上限", T::Expert, "解码", P::Int, 0);
        modMax.varMin = 0; modMax.varMax = 100; modMax.strSuffix = QStringLiteral("px");
        modMax.strTip = QStringLiteral("set_data_code_2d_param 的 module_size_max（文档取值 2..100 px）：0=按识别档位预设不下发；PDF417 不支持该参数");
        v.push_back(modMax);
        // 20260910 ZJH symbol_size_* 的单位是「模块数」而不是像素，且合法区间随码制差很多（DM ECC200 是方形边长
        // 10..144 的偶数、QR 21..177、Micro QR 11..17、Aztec 11..151，PDF417 根本没有这两个键，用的是
        // symbol_cols_*/symbol_rows_*）。填错会被 HALCON 以 #8834 Invalid symbol size 拒掉，提示里必须把这层写清楚
        abi::ParamSpec symMin = spec("symbolSizeMin", "符号尺寸下限", T::Expert, "解码", P::Int, 0);
        symMin.varMin = 0; symMin.varMax = 200;
        symMin.strTip = QStringLiteral("set_data_code_2d_param 的 symbol_size_min（模块数，含义随码制：DM=方形行列数 10..144 偶数、QR=21..177、Micro QR=11..17、Aztec=11..151）：0=按预设不下发；PDF417 不支持");
        v.push_back(symMin);
        abi::ParamSpec symMax = spec("symbolSizeMax", "符号尺寸上限", T::Expert, "解码", P::Int, 0);
        symMax.varMin = 0; symMax.varMax = 200;
        symMax.strTip = QStringLiteral("set_data_code_2d_param 的 symbol_size_max（模块数，含义随码制：DM=方形行列数 10..144 偶数、QR=21..177、Micro QR=11..17、Aztec=11..151）：0=按预设不下发；PDF417 不支持");
        v.push_back(symMax);
        // 20260910 ZJH contrast_min 的适用码制是「除 Data Matrix ECC 200 / QR Code / Micro QR Code / DotCode 之外的全部」——
        // 也就是本算子 5 种码制里只有 PDF417 与 Aztec Code 能用。文档取值 1..255，这里的上界 100 按 T2 规格 §5.5 收窄
        // （100 以内全是合法值，收窄不会造出非法取值，只是够不到 100..255 这段极高对比度门槛）
        abi::ParamSpec conMin = spec("contrastMin", "最小对比度", T::Expert, "解码", P::Int, 0);
        conMin.varMin = 0; conMin.varMax = 100;
        conMin.strTip = QStringLiteral("set_data_code_2d_param 的 contrast_min（前景/背景最小灰度差，文档取值 1..255）：0=按预设不下发；仅 PDF417/Aztec Code 支持，DM/QR/Micro QR 下发会被拒");
        v.push_back(conMin);
        abi::ParamSpec conTol = spec("contrastTolerance", "对比度容差", T::Expert, "解码", P::Enum, QLatin1String(kDataCodePreset));
        conTol.lstEnumValue = {QLatin1String(kDataCodePreset), QStringLiteral("low"), QStringLiteral("high"), QStringLiteral("any")};
        conTol.lstEnumText = {QStringLiteral("按预设"), QStringLiteral("低（快，常用）"), QStringLiteral("高（抗反光）"), QStringLiteral("两种都试")};
        conTol.strTip = QStringLiteral("set_data_code_2d_param 的 contrast_tolerance：局部对比度变化（反光/眩光）容差；preset=不下发；仅 Data Matrix ECC 200 / QR Code / Micro QR Code 支持");
        v.push_back(conTol);
        // 20260910 ZJH 形变容差**不是 QR 专属**：26.05 文档的分组标题是「Data Matrix ECC 200 and QR Code」，
        // 取值也只有 low/curved 两个（探针实测传 'high' 抛 #8857 Invalid value for 'deformation_tolerance'）
        abi::ParamSpec defTol = spec("deformationTolerance", "形变容差", T::Expert, "解码", P::Enum, QLatin1String(kDataCodePreset));
        defTol.lstEnumValue = {QLatin1String(kDataCodePreset), QStringLiteral("low"), QStringLiteral("curved")};
        defTol.lstEnumText = {QStringLiteral("按预设"), QStringLiteral("低（不做补偿）"), QStringLiteral("曲面补偿")};
        defTol.strTip = QStringLiteral("set_data_code_2d_param 的 deformation_tolerance：curved 启用曲面弯曲补偿（贴在圆柱/曲面上的码）；preset=不下发；仅 Data Matrix ECC 200 与 QR Code 支持");
        v.push_back(defTol);
        return v;
    }();
    return s_vecSpecs;
}
bool DataCodeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    // 20260910 ZJH T2 P1 Task 7：跨键校验必须在写成员**之前**做（与 BarCodeParams::fromSet 的
    // element_size_max<min、CaliperParams::fromSet 的 sigma≤0.5×len1 同一条纪律）：「拒绝」要等于「一个字都没改」，
    // 否则参数停在「一半新值一半旧值」的半成品状态，比整体保留旧值更糟——旧值至少自洽，还能继续正常跑。
    // 上下限反了 HALCON 未必当场报错（module_size 上限小于下限时只是搜不到候选），现场看到的是一次
    // 说不清原因的 NG；两端都非 0 才比（有一端是 0 表示那一端不下发，「不下发的一端」与另一端不构成区间矛盾）
    const int nModuleSizeMin = c.value(QStringLiteral("moduleSizeMin")).toInt();
    const int nModuleSizeMax = c.value(QStringLiteral("moduleSizeMax")).toInt();
    if (nModuleSizeMax > 0 && nModuleSizeMin > 0 && nModuleSizeMax < nModuleSizeMin) {
        if (pErr) *pErr = QStringLiteral("module_size_max=%1 小于 module_size_min=%2").arg(nModuleSizeMax).arg(nModuleSizeMin);
        return false;
    }
    const int nSymbolSizeMin = c.value(QStringLiteral("symbolSizeMin")).toInt();
    const int nSymbolSizeMax = c.value(QStringLiteral("symbolSizeMax")).toInt();
    if (nSymbolSizeMax > 0 && nSymbolSizeMin > 0 && nSymbolSizeMax < nSymbolSizeMin) {
        if (pErr) *pErr = QStringLiteral("symbol_size_max=%1 小于 symbol_size_min=%2").arg(nSymbolSizeMax).arg(nSymbolSizeMin);
        return false;
    }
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
    m_nStopAfterResultNum = c.value(QStringLiteral("stopAfterResultNum")).toInt();
    // 20260910 ZJH 复用上面跨键校验时已经读出来的四个局部变量，不再重复 c.value(...) 查一遍
    m_nModuleSizeMin = nModuleSizeMin;
    m_nModuleSizeMax = nModuleSizeMax;
    m_nSymbolSizeMin = nSymbolSizeMin;
    m_nSymbolSizeMax = nSymbolSizeMax;
    m_nContrastMin = c.value(QStringLiteral("contrastMin")).toInt();
    m_strContrastTolerance = c.value(QStringLiteral("contrastTolerance")).toString();
    m_strDeformationTolerance = c.value(QStringLiteral("deformationTolerance")).toString();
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
    // 20260910 ZJH 八个新键照常落盘；反向的 fromJson 走 ParamSet::validate，老配方缺这八个键时自动填 specs()
    // 的缺省（0/preset），等于「不下发」——老方案文件载入后解码行为与 Task 6 完全一致
    o.insert(QStringLiteral("stopAfterResultNum"), m_nStopAfterResultNum);
    o.insert(QStringLiteral("moduleSizeMin"), m_nModuleSizeMin);
    o.insert(QStringLiteral("moduleSizeMax"), m_nModuleSizeMax);
    o.insert(QStringLiteral("symbolSizeMin"), m_nSymbolSizeMin);
    o.insert(QStringLiteral("symbolSizeMax"), m_nSymbolSizeMax);
    o.insert(QStringLiteral("contrastMin"), m_nContrastMin);
    o.insert(QStringLiteral("contrastTolerance"), m_strContrastTolerance);
    o.insert(QStringLiteral("deformationTolerance"), m_strDeformationTolerance);
}
void DataCodeParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
