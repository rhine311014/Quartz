#include "BarCodeParams.h"
#include <QRegularExpression>
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：读码区域、解码、判定、质量分级与专家档各键
const QVector<abi::ParamSpec>& BarCodeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序逐个加入
        // 20260905 ZJH ROI 只有 rect1 一种形状：不设「shape」切换参数，唯一的 Roi 参数自己声明形状即可
        // （ParamSpec.h 约定：Roi 的形状写在 lstEnumText[0]，界面按它选编辑器，与是否存在 shape 依赖开关无关）
        abi::ParamSpec roi = spec("roi", "读码区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 479.0}, {"c2", 639.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};  // 20261031 ZJH 形状固定为轴对齐矩形，界面据此选编辑器
        v.push_back(roi);  // 20261031 ZJH 加进规格表
        // 20260905 ZJH 码制枚举：'auto' 之外的取值是标准码制的通用名（Code 128/EAN-13 等），现场沿用行业惯用英文名，
        // 不强行翻译成中文——翻译反而增加现场对照条码规格书时的认知负担
        abi::ParamSpec codeType = spec("codeType", "码制", T::Field, "解码", P::Enum, QStringLiteral("auto"));
        // 20260913 ZJH M6d / A-27：码制补齐到 HALCON 26.05 的**全量**清单（照 find_bar_code.html 的
        //「List of values」逐字抄，大小写与空格必须一字不差——HALCON 对码制名做精确匹配，
        // 写成 "CODE 128" 或 "Code128" 都会报未知码制）。原来只有 8 个，缺 Code 93 / GS1-128 /
        // GS1 DataBar 七种 / MSI / PharmaCode / Add-On 各种，都是包装与医药行业的常见码
        codeType.lstEnumValue = {QStringLiteral("auto"),
                                  QStringLiteral("Code 128"), QStringLiteral("Code 39"), QStringLiteral("Code 93"),
                                  QStringLiteral("Code 32"), QStringLiteral("Codabar"), QStringLiteral("MSI"),
                                  QStringLiteral("PharmaCode"),
                                  QStringLiteral("EAN-13"), QStringLiteral("EAN-13 Add-On 2"), QStringLiteral("EAN-13 Add-On 5"),
                                  QStringLiteral("EAN-8"), QStringLiteral("EAN-8 Add-On 2"), QStringLiteral("EAN-8 Add-On 5"),
                                  QStringLiteral("UPC-A"), QStringLiteral("UPC-A Add-On 2"), QStringLiteral("UPC-A Add-On 5"),
                                  QStringLiteral("UPC-E"), QStringLiteral("UPC-E Add-On 2"), QStringLiteral("UPC-E Add-On 5"),
                                  QStringLiteral("2/5 Industrial"), QStringLiteral("2/5 Interleaved"),
                                  QStringLiteral("GS1-128"),
                                  QStringLiteral("GS1 DataBar Omnidir"), QStringLiteral("GS1 DataBar Truncated"),
                                  QStringLiteral("GS1 DataBar Stacked"), QStringLiteral("GS1 DataBar Stacked Omnidir"),
                                  QStringLiteral("GS1 DataBar Limited"), QStringLiteral("GS1 DataBar Expanded"),
                                  QStringLiteral("GS1 DataBar Expanded Stacked")};
        // 20261031 ZJH 下拉框显示的文字，与上面的取值逐项对应
        codeType.lstEnumText = {QStringLiteral("自动"),
                                 QStringLiteral("Code 128"), QStringLiteral("Code 39"), QStringLiteral("Code 93"),
                                 QStringLiteral("Code 32（意大利药品）"), QStringLiteral("Codabar"), QStringLiteral("MSI"),
                                 QStringLiteral("PharmaCode（医药）"),
                                 QStringLiteral("EAN-13"), QStringLiteral("EAN-13 + 附加 2 位"), QStringLiteral("EAN-13 + 附加 5 位"),
                                 QStringLiteral("EAN-8"), QStringLiteral("EAN-8 + 附加 2 位"), QStringLiteral("EAN-8 + 附加 5 位"),
                                 QStringLiteral("UPC-A"), QStringLiteral("UPC-A + 附加 2 位"), QStringLiteral("UPC-A + 附加 5 位"),
                                 QStringLiteral("UPC-E"), QStringLiteral("UPC-E + 附加 2 位"), QStringLiteral("UPC-E + 附加 5 位"),
                                 QStringLiteral("2/5 工业"), QStringLiteral("2/5 交叉"),
                                 QStringLiteral("GS1-128"),
                                 QStringLiteral("GS1 DataBar 全向"), QStringLiteral("GS1 DataBar 截短"),
                                 QStringLiteral("GS1 DataBar 堆叠"), QStringLiteral("GS1 DataBar 堆叠全向"),
                                 QStringLiteral("GS1 DataBar 限定"), QStringLiteral("GS1 DataBar 扩展"),
                                 QStringLiteral("GS1 DataBar 扩展堆叠")};
        // 20261031 ZJH 悬停提示：能定死码制就别用自动
        codeType.strTip = QStringLiteral("**能定死就别用「自动」**：自动判别要把每种码制都试一遍，慢且更容易误判"
                                          "（相近码制之间本来就可能互相解得通）。真要多种混读，用下面的「多码制清单」"
                                          "只列会出现的那几种");
        v.push_back(codeType);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 最小模块宽 1 到 50 px，缺省 1.5
        abi::ParamSpec esmin = spec("elementSizeMin", "最小模块宽", T::Field, "解码", P::Double, 1.5); esmin.varMin = 1.0; esmin.varMax = 50.0; v.push_back(esmin);
        // 20261031 ZJH 解码超时 1 到 5000 ms，缺省 100
        abi::ParamSpec timeout = spec("timeoutMs", "解码超时", T::Field, "解码", P::Int, 100); timeout.varMin = 1; timeout.varMax = 5000; timeout.strSuffix = QStringLiteral("ms"); v.push_back(timeout);
        // 20260905 ZJH Text 类型不需要 varMin/varMax：比对文本没有范围概念，非空即启用比对
        v.push_back(spec("expectText", "比对文本", T::Judge, "判定", P::Text, QString()));
        // 20261031 ZJH 输入图键（专家档），缺省接图像源的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH countMax 默认 1e9，varMax 必须同为 1e9（Task 3 踩过的哨兵钳制坑：默认值必须落在 [varMin,varMax] 内，
        // 否则 FlowEngine 两级 validate() 会把哨兵钳掉）；countMin 默认 1，varMin 用 -1e9 同样满足「默认值在范围内」
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Double, 1.0); cmin.varMin = -1e9; cmin.varMax = 1e9; v.push_back(cmin);
        // 20261031 ZJH 个数上限：缺省 1e9 即不限
        abi::ParamSpec cmax = spec("countMax", "个数上限", T::Judge, "判定", P::Double, 1e9); cmax.varMin = -1e9; cmax.varMax = 1e9; v.push_back(cmax);
        // 20260910 ZJH T2 P1 新键一律追加在现有条目之后（JSON 按键名读写，顺序不影响老配方兼容）：
        // 尺寸上限/方向/方向容差/量测阈值/提前停止/多码制清单，六键 + 输出新增 types（BarCodeTool.cpp）
        abi::ParamSpec esmax = spec("elementSizeMax", "最大模块宽", T::Expert, "解码", P::Double, 8.0);
        esmax.varMin = 1.0; esmax.varMax = 100.0; esmax.nDecimals = 1;  // 20261031 ZJH 最大模块宽 1 到 100，一位小数
        // 20261031 ZJH 悬停提示：它不是严格上限
        esmax.strTip = QStringLiteral("HALCON find_bar_code 的 element_size_max：模块最大宽度（像素），非严格上限——超出仍可能被找到，用于圈定候选搜索范围");
        v.push_back(esmax);  // 20261031 ZJH 加进规格表
        abi::ParamSpec ori = spec("orientation", "预期方向", T::Expert, "解码", P::Double, 0.0);  // 20261031 ZJH 预期方向（专家档），缺省 0°
        ori.varMin = -90.0; ori.varMax = 90.0; ori.nDecimals = 1;  // 20261031 ZJH -90° 到 90°，一位小数
        // 20261031 ZJH 悬停提示：与方向容差配合限定候选方向
        ori.strTip = QStringLiteral("HALCON find_bar_code 的 orientation：条码预期方向角（度），配合 orientationTol 限定候选方向范围");
        v.push_back(ori);  // 20261031 ZJH 加进规格表
        abi::ParamSpec oriTol = spec("orientationTol", "方向容差", T::Expert, "解码", P::Double, 90.0);  // 20261031 ZJH 方向容差（专家档），缺省 90° 即不限
        oriTol.varMin = 0.0; oriTol.varMax = 90.0; oriTol.nDecimals = 1;  // 20261031 ZJH 0° 到 90°，一位小数
        // 20261031 ZJH 悬停提示：有效方向范围怎么算
        oriTol.strTip = QStringLiteral("HALCON find_bar_code 的 orientation_tol：方向容差（度），有效范围 [orientation-tol, orientation+tol]；90=任意方向（不限）");
        v.push_back(oriTol);  // 20261031 ZJH 加进规格表
        abi::ParamSpec measThresh = spec("measThresh", "量测阈值", T::Expert, "解码", P::Double, 0.05);  // 20261031 ZJH 量测阈值（专家档），缺省 0.05
        // 20260910 ZJH 终审修复波 Minor：HALCON set_bar_code_param.html 原文 meas_thresh 取值域是 (0.0, .., 1.0]，不含 0.0——填 0 不会被这里挡住，会一路带到 run() 里才被 HALCON 拒绝抛异常，现场看到的是莫名其妙的 Failed（故障色），下限收紧到 0.01 把非法边界值挡在参数校验层
        measThresh.varMin = 0.01; measThresh.varMax = 1.0; measThresh.nDecimals = 2;
        // 20261031 ZJH 悬停提示：噪声大时适当调高
        measThresh.strTip = QStringLiteral("HALCON find_bar_code 的 meas_thresh：扫描线边缘检测阈值，相对灰度动态范围的比例值；噪声大/干扰多时适当调高");
        v.push_back(measThresh);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 提前停止个数，缺省 0 即不限
        abi::ParamSpec stopNum = spec("stopAfterResultNum", "提前停止个数", T::Field, "解码", P::Int, 0);
        stopNum.varMin = 0; stopNum.varMax = 100;  // 20261031 ZJH 0 到 100
        // 20261031 ZJH 悬停提示：0 表示全部解码
        stopNum.strTip = QStringLiteral("HALCON find_bar_code 的 stop_after_result_num：成功解码 N 个即停；0=不限（不下发该参数，保持全部解码）");
        v.push_back(stopNum);                      // 20261031 ZJH 加进规格表
        // 20261031 ZJH 多码制清单，缺省为空即用单选码制
        abi::ParamSpec codeTypes = spec("codeTypes", "多码制清单", T::Field, "解码", P::Text, QString());
        // 20261031 ZJH 悬停提示：逗号分隔，非空时覆盖单选码制
        codeTypes.strTip = QStringLiteral("逗号分隔的多码制清单，取值须在「码制」枚举内（不含 auto）；非空时覆盖单选的「码制」参数，以多值传给 find_bar_code");
        v.push_back(codeTypes);                    // 20261031 ZJH 加进规格表

        // ---- 20260913 ZJH M6d / A-27：ISO 15416 印刷质量分级 ----
        // **缺省关**：HALCON 要求先把模型设成 persistence 模式（保留解码中间结果）才能评级，
        // 那是实打实的内存与时间开销。产线跑起来判的是「读没读到」，评级是送检 / 换标签料 /
        // 打印机点检时才用的东西——调参时打开，跑起来关掉
        abi::ParamSpec grade = spec("gradeIso15416", "ISO 15416 分级", T::Field, "质量分级", P::Bool, false);
        // 20261031 ZJH 悬停提示：评分范围、开销与评不了级时的表现
        grade.strTip = QStringLiteral("按 ISO/IEC 15416:2016 评印刷质量，出 0–4 分（4 最好，对应等级 A）。"
                                       "**缺省关**：评级要求 HALCON 开 persistence 模式存解码中间结果，有实打实的开销。"
                                       "**不是所有码制都支持**（如 PharmaCode）——评不了级时等级读数是 NaN，"
                                       "挂了下限就会判 NG。那是有意的：你要的保证给不出来，就不该说 OK");
        v.push_back(grade);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 白参考反射率（专家档），缺省 255
        abi::ParamSpec refl = spec("reflectanceRef", "白参考反射率", T::Expert, "质量分级", P::Int, 255);
        refl.varMin = 1; refl.varMax = 255;  // 20261031 ZJH 1 到 255
        // 20261031 ZJH 只在打开分级时显示
        refl.strDependKey = QStringLiteral("gradeIso15416"); refl.lstShowWhen = {QStringLiteral("true")};
        // 20261031 ZJH 悬停提示：只影响三项分项，要可比就拍一次白板
        refl.strTip = QStringLiteral("归一化用的白基准灰度（ISO/IEC 15416:2016 §5.2 的硫酸钡 / 氧化镁白板读数）。"
                                      "**它只影响符号对比度、最小反射率、最小边缘对比度三项**。"
                                      "缺省 255 等于假定画面里最白的就是标准白板；真要出可比对的评级数，"
                                      "得在同一光照下拍一次白板、把读数填进来");
        v.push_back(refl);  // 20261031 ZJH 加进规格表

        // ---- 20260913 ZJH M6d / A-27：码文正则校验 ----
        abi::ParamSpec pattern = spec("pattern", "码文正则", T::Judge, "判定", P::Text, QString());
        // 20261031 ZJH 悬停提示：留空不校验，整串匹配
        pattern.strTip = QStringLiteral("留空 = 不校验。与「比对文本」是两件事：比对文本判「是不是这一个」，"
                                         "正则判「是不是这一类」——换型时料号会变而格式不变，正则才是能长期挂着的那条。"
                                         "**整串匹配**（不是找子串）");
        v.push_back(pattern);  // 20261031 ZJH 加进规格表
        abi::ParamSpec gmin = spec("gradeMin", "质量等级下限", T::Judge, "判定", P::Double, -1e9);  // 20261031 ZJH 质量等级下限，缺省 -1e9 即不判
        gmin.varMin = -1e9; gmin.varMax = 1e9; gmin.nDecimals = 1;  // 20261031 ZJH 区间取到正负哨兵，一位小数
        // 20261031 ZJH 悬停提示：多个码取最差的来判
        gmin.strTip = QStringLiteral("ISO 15416 总评的下限（0–4）。多个码时取**最差**的那个来判——"
                                      "「这个件上每一个码都得能读」才是现场要的保证。分级没打开时这一条不出现");
        v.push_back(gmin);  // 20261031 ZJH 加进规格表
        return v;           // 20261031 ZJH 交回完整规格表
    }();
    return s_vecSpecs;      // 20261031 ZJH 返回同一份静态表
}
// 20261031 ZJH 校验参数集，再查模块宽上下限、多码制清单与正则，全过才写成员
bool BarCodeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "BarCode")) return false;  // 20261031 ZJH 校验不过（如枚举不认识）一个字都不改
    // 20260910 ZJH 修复轮 1（评审 Important I1）：element_size_max/element_size_min 跨键一致性——HALCON
    // set_bar_code_param.html 原文「the consistency of the parameters 'element_size_min' and
    // 'element_size_max' is verified. Both parameters should be set in the same call.」，两者不满足
    // max≥min 时 SetBarCodeParam 可能要到 run() 里才抛异常，现场看到的是一次莫名其妙的 Failed（故障色），
    // 而不是「参数填错了」。挪到这里当场拒绝，与下面 codeTypes 校验、CaliperParams::fromSet 的
    // sigma≤0.5×len1 同一条纪律：跨键校验必须在写成员之前做，拒绝要等于「一个字都没改」
    const double dElementSizeMin = c.value(QStringLiteral("elementSizeMin")).toDouble();
    const double dElementSizeMax = c.value(QStringLiteral("elementSizeMax")).toDouble();  // 20261031 ZJH 最大模块宽
    if (dElementSizeMax < dElementSizeMin) {  // 20261031 ZJH 上限比下限还小：拒绝
        // 20260910 ZJH 终审修复波 Minor：老配方若单独把 elementSizeMin 调大到超过缺省的 elementSizeMax（8.0）就会
        // 触发这条拒绝，文案补一句该调哪个键，不然用户只看到两个数值、不知道是该调低 min 还是调高 max
        if (pErr) *pErr = QCoreApplication::translate("BarCodeParams", "element_size_max=%1 小于 element_size_min=%2；请同时调高 elementSizeMax（缺省 8.0）").arg(dElementSizeMax, 0, 'f', 2).arg(dElementSizeMin, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝：成员一个都不改
    }
    // 20260910 ZJH 跨键校验必须在写成员**之前**做（与 CaliperParams::fromSet 同一条纪律，ParamSet::validate
    // 终审 I4）：「拒绝」要等于「一个字都没改」。codeTypes 是自由文本，ParamSet::validate 的 Text 分支不做任何
    // 校验（见 ParamSet.cpp），每一项是否为合法码制只能在这里查——按 codeType 的枚举表逐项核对，不含 auto
    // （auto 不是「某个具体码制」，多码制清单里出现它没有意义，直接当未知码制拒绝）
    const QString strCodeTypesRaw = c.value(QStringLiteral("codeTypes")).toString();
    QStringList lstCodeTypeList;  // 20261031 ZJH 解析出来的多码制清单
    if (!strCodeTypesRaw.trimmed().isEmpty()) {  // 20261031 ZJH 清单非空才逐项核对
        QVariantList lstEnumValues;              // 20261031 ZJH 单选码制的全部合法取值
        // 20261031 ZJH 从规格表里找到「codeType」那一项，拿它的取值表
        for (const abi::ParamSpec& s : specs()) { if (s.strKey == QStringLiteral("codeType")) { lstEnumValues = s.lstEnumValue; break; } }
        const QStringList lstRaw = strCodeTypesRaw.split(QLatin1Char(','));  // 20261031 ZJH 按逗号拆成各项
        for (const QString& strItem : lstRaw) {          // 20261031 ZJH 逐项核对
            const QString strTrim = strItem.trimmed();   // 20260910 ZJH 逗号后带空格也要认："EAN-13, Code 128"
            if (strTrim.isEmpty()) continue;              // 20260910 ZJH 去空项：连续逗号/首尾逗号不当成一个码制
            if (strTrim == QStringLiteral("auto") || !lstEnumValues.contains(strTrim)) {  // 20261031 ZJH 是 auto 或不在取值表里：拒绝
                // 20261031 ZJH 文案点名不认识的那一项
                if (pErr) *pErr = QCoreApplication::translate("BarCodeParams", "未知码制：%1").arg(strTrim);
                return false;  // 20261031 ZJH 拒绝：成员一个都不改
            }
            lstCodeTypeList.push_back(strTrim);  // 20261031 ZJH 合法：收进清单
        }
    }
    // 20260913 ZJH M6d / A-27：正则本身写错了要在参数层当场拒绝。ParamSet::validate 的 Text 分支
    // 不做任何校验，非法正则要是放过去，run() 里 QRegularExpression 会静默「永不匹配」——
    // 现场看到的是「每一件码文都不合格」，而真因是那串正则少了个右括号，几乎不可能查到
    const QString strPattern = c.value(QStringLiteral("pattern")).toString();
    QRegularExpression rePattern;  // 20261031 ZJH 编译好的正则，留空时保持空对象
    if (!strPattern.isEmpty()) {   // 20261031 ZJH 填了正则才编译
        // 20260913 ZJH 用 anchoredPattern 把表达式包成 \A(?:...)\z 再编译，**不要**在匹配时靠
        // 「起点为 0 且长度等于串长」来判整串。PCRE 是 leftmost-**first** 不是 leftmost-longest：
        // 模式 `A|AB` 匹配 "AB" 时会先命中长度 1 的 "A" 就收手，长度判据于是错判为「不匹配」，
        // 而这个模式本该整串匹配得上。包成锚定式后 PCRE 会自己回溯到 AB
        const QRegularExpression re(QRegularExpression::anchoredPattern(strPattern));
        if (!re.isValid()) {  // 20261031 ZJH 编译失败：拒绝
            // 20261031 ZJH 文案带上出错原因与出错位置
            if (pErr) *pErr = QCoreApplication::translate("BarCodeParams", "码文正则不合法：%1（位置 %2）")
                                  .arg(re.errorString()).arg(re.patternErrorOffset());
            return false;     // 20261031 ZJH 拒绝：成员一个都不改
        }
        rePattern = re;   // 合法才留下；不合法时上面已 return，成员一个字都没改
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    const QVariantMap roi = c.value(QStringLiteral("roi")).toMap();    // 20261031 ZJH 读码区域
    // 20261031 ZJH 左上角的行与列
    m_roi.dR1 = roi.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = roi.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角的行与列
    m_roi.dR2 = roi.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = roi.value(QStringLiteral("c2")).toDouble();
    m_strCodeType = c.value(QStringLiteral("codeType")).toString();    // 20261031 ZJH 单选码制
    // 20260910 ZJH 修复轮 1：复用上面跨键校验时已经读出来的两个局部变量，不再重复 c.value(...) 查一遍
    m_dElementSizeMin = dElementSizeMin;
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();       // 20261031 ZJH 解码超时
    m_strExpectText = c.value(QStringLiteral("expectText")).toString();  // 20261031 ZJH 比对文本
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble();        // 20261031 ZJH 个数下限
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();        // 20261031 ZJH 个数上限
    m_dElementSizeMax = dElementSizeMax;  // 20261031 ZJH 已过跨键检查的最大模块宽
    m_dOrientation = c.value(QStringLiteral("orientation")).toDouble();  // 20261031 ZJH 预期方向
    m_dOrientationTol = c.value(QStringLiteral("orientationTol")).toDouble();  // 20261031 ZJH 方向容差
    m_dMeasThresh = c.value(QStringLiteral("measThresh")).toDouble();          // 20261031 ZJH 量测阈值
    m_nStopAfterResultNum = c.value(QStringLiteral("stopAfterResultNum")).toInt();  // 20261031 ZJH 提前停止个数
    m_strCodeTypes = strCodeTypesRaw;  // 20261031 ZJH 清单原文，按原样落盘往返
    m_lstCodeTypeList = lstCodeTypeList;  // 20261031 ZJH 已核对过的清单
    m_strPattern = strPattern;            // 20261031 ZJH 正则原文
    m_rePattern = rePattern;              // 20261031 ZJH 编译好的正则
    m_bGradeIso15416 = c.value(QStringLiteral("gradeIso15416")).toBool();  // 20261031 ZJH 分级开关
    m_nReflectanceRef = c.value(QStringLiteral("reflectanceRef")).toInt();  // 20261031 ZJH 白参考反射率
    m_dGradeMin = c.value(QStringLiteral("gradeMin")).toDouble();           // 20261031 ZJH 质量等级下限
    return true;  // 20261031 ZJH 校验通过、成员已更新
}
// 20261031 ZJH 全部参数写进配方 JSON
void BarCodeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 读码区域的四个角
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("codeType"), m_strCodeType);    // 20261031 ZJH 单选码制
    o.insert(QStringLiteral("elementSizeMin"), m_dElementSizeMin);  // 20261031 ZJH 最小模块宽
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);            // 20261031 ZJH 解码超时
    o.insert(QStringLiteral("expectText"), m_strExpectText);        // 20261031 ZJH 比对文本
    o.insert(QStringLiteral("countMin"), m_dCountMin);              // 20261031 ZJH 个数下限
    o.insert(QStringLiteral("countMax"), m_dCountMax);              // 20261031 ZJH 个数上限
    // 20260910 ZJH 六个新键照常落盘；反向的 fromJson 走 ParamSet::validate，老配方缺这六个键时自动填 specs() 缺省
    o.insert(QStringLiteral("elementSizeMax"), m_dElementSizeMax);
    o.insert(QStringLiteral("orientation"), m_dOrientation);        // 20261031 ZJH 预期方向
    o.insert(QStringLiteral("orientationTol"), m_dOrientationTol);  // 20261031 ZJH 方向容差
    o.insert(QStringLiteral("measThresh"), m_dMeasThresh);          // 20261031 ZJH 量测阈值
    o.insert(QStringLiteral("stopAfterResultNum"), m_nStopAfterResultNum);  // 20261031 ZJH 提前停止个数
    o.insert(QStringLiteral("codeTypes"), m_strCodeTypes);                  // 20261031 ZJH 多码制清单原文
    // 20260913 ZJH M6d / A-27 四个新键
    o.insert(QStringLiteral("pattern"), m_strPattern);
    o.insert(QStringLiteral("gradeIso15416"), m_bGradeIso15416);            // 20261031 ZJH 分级开关
    o.insert(QStringLiteral("reflectanceRef"), m_nReflectanceRef);          // 20261031 ZJH 白参考反射率
    o.insert(QStringLiteral("gradeMin"), m_dGradeMin);                      // 20261031 ZJH 质量等级下限
}
// 20261031 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void BarCodeParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
