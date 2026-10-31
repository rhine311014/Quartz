#include "DataCodeParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：读码区域、类型、解码、判定、质量分级与专家档各键
const QVector<abi::ParamSpec>& DataCodeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序逐个加入
        // 20260905 ZJH ROI 只有 rect1 一种形状：不设「shape」切换参数，唯一的 Roi 参数自己声明形状即可（与一维码同款）
        abi::ParamSpec roi = spec("roi", "读码区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 479.0}, {"c2", 639.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};  // 20261031 ZJH 形状固定为轴对齐矩形，界面据此选编辑器
        // 20260929 ZJH 讲义精读 P2：文档两条都落在「框」上——码不完整在区域内时可能读不出；
        // 静区（码四周的空白边）不全时即使读出来，ISO 15415 等级也返回 -1（不可分级）
        // 20260929 ZJH B5 更正：补第三条——HALCON 会读出框外的码（文档 In rare cases…，实测框罩住码左边 30% 就读得出），
        // 本节点按码中心过滤，中心不在框内的一律剔除
        roi.strTip = QStringLiteral("把整个码**连同四周静区**（空白边，至少一个模块宽）框进去并留余量："
                                    "码不完整在框内时可能读不出；静区缺了即使读得出，质量等级也评不了（显示为不可分级）；"
                                    "**码中心不在框内的码会被剔除**——HALCON 有时会读出框外的码，挨着放的两个框不会互相读到");
        v.push_back(roi);  // 20261031 ZJH 加进规格表
        // 20260905 ZJH 符号类型枚举：create_data_code_2d_model.html 核实的合法 SymbolType 取值（brief 给定的 5 种），
        // 没有 "auto"——类型在建模时就定死，运行时不能像一维码那样临时切换判别
        abi::ParamSpec codeType = spec("codeType", "类型", T::Field, "解码", P::Enum, QStringLiteral("Data Matrix ECC 200"));
        // 20260913 ZJH M6d / A-28：类型补齐到 HALCON 26.05 全量 10 种（create_data_code_2d_model.html
        // 的 List of values 逐字抄）。补上 DotCode 与四种 GS1 变体——DotCode 是烟包 / 饮料行业的主力，
        // GS1 变体在解码时会按 GS1 规则拆应用标识符，与裸 DataMatrix 读出来的**码文不一样**
        codeType.lstEnumValue = {QStringLiteral("Data Matrix ECC 200"), QStringLiteral("QR Code"), QStringLiteral("Micro QR Code"),
                                  QStringLiteral("PDF417"), QStringLiteral("Aztec Code"), QStringLiteral("DotCode"),
                                  QStringLiteral("GS1 DataMatrix"), QStringLiteral("GS1 QR Code"),
                                  QStringLiteral("GS1 Aztec Code"), QStringLiteral("GS1 DotCode")};
        // 20260905 ZJH lstEnumText 是 QStringList、lstEnumValue 是 QVariantList，类型不同不能直接赋值；
        // 行业惯用英文名，不强行翻译（与一维码码制同一取舍），文本与取值逐一同名
        codeType.lstEnumText = {QStringLiteral("Data Matrix ECC 200"), QStringLiteral("QR Code"), QStringLiteral("Micro QR Code"),
                                 QStringLiteral("PDF417"), QStringLiteral("Aztec Code"), QStringLiteral("DotCode"),
                                 QStringLiteral("GS1 DataMatrix"), QStringLiteral("GS1 QR Code"),
                                 QStringLiteral("GS1 Aztec Code"), QStringLiteral("GS1 DotCode")};
        v.push_back(codeType);  // 20261031 ZJH 加进规格表
        // 20260905 ZJH 识别档位：set_data_code_2d_param.html 'default_parameters' 核实的三档取值，速度换识别率，
        // 默认给最快的 standard——现场读不出来再往上调，反过来（默认 maximum）会让节拍在没人察觉的情况下变慢
        abi::ParamSpec preset = spec("preset", "识别档位", T::Field, "解码", P::Enum, QStringLiteral("standard_recognition"));
        // 20261031 ZJH 存进配方的三档取值
        preset.lstEnumValue = {QStringLiteral("standard_recognition"), QStringLiteral("enhanced_recognition"), QStringLiteral("maximum_recognition")};
        preset.lstEnumText = {QStringLiteral("标准"), QStringLiteral("增强"), QStringLiteral("最高")};  // 20261031 ZJH 下拉框显示的文字
        v.push_back(preset);  // 20261031 ZJH 加进规格表
        // 20260905 ZJH 极性：set_data_code_2d_param.html 'polarity' 核实的三档取值，默认 any（不预设明暗关系，
        // 现场来料可能明暗不定）——该文档同时确认 polarity 适用于全部 5 种支持的符号类型（"All 2D code types" 分组）
        abi::ParamSpec polarity = spec("polarity", "极性", T::Field, "解码", P::Enum, QStringLiteral("any"));
        // 20261031 ZJH 存进配方的三档取值
        polarity.lstEnumValue = {QStringLiteral("any"), QStringLiteral("dark_on_light"), QStringLiteral("light_on_dark")};
        polarity.lstEnumText = {QStringLiteral("不限"), QStringLiteral("浅底深码"), QStringLiteral("深底浅码")};   // 20260910 ZJH Task7 评审顺带发现：文档 dark_on_light=「symbol dark on a light background」即浅底深码，原两档文案写反
        v.push_back(polarity);  // 20261031 ZJH 加进规格表
        // 20260905 ZJH timeout：set_data_code_2d_param.html 确认 2D 码同样支持该参数（毫秒，<=0 关闭超时），
        // Suggested values 给的是 20..100，这里默认 200 留出余量
        abi::ParamSpec timeout = spec("timeoutMs", "解码超时", T::Field, "解码", P::Int, 200); timeout.varMin = 1; timeout.varMax = 5000; timeout.strSuffix = QStringLiteral("ms"); v.push_back(timeout);
        // 20260905 ZJH Text 类型不需要 varMin/varMax：比对文本没有范围概念，非空即启用比对
        v.push_back(spec("expectText", "比对文本", T::Judge, "判定", P::Text, QString()));
        // ---- 20260913 ZJH M6d / A-28：多类型顺序判别 ----
        abi::ParamSpec codeTypes = spec("codeTypes", "多类型清单", T::Field, "解码", P::Text, QString());
        // 20261031 ZJH 悬停提示：没有自动判别，顺序有讲究
        codeTypes.strTip = QStringLiteral("逗号分隔，取值须在「类型」枚举内；非空时覆盖单选的「类型」。"
                                           "**HALCON 没有二维码的自动判别**——建模时类型就定死了，所以这里是"
                                           "「建 N 个模型按清单顺序试，第一个读到就收手」，N 种类型最坏要解 N 遍，节拍按最坏算。"
                                           "**顺序有讲究**：GS1 DataMatrix 与 Data Matrix ECC 200 会读出同一个物理符号"
                                           "（码文不同——GS1 那档会拆应用标识符），把想要的那一档排前面");
        v.push_back(codeTypes);  // 20261031 ZJH 加进规格表
        // ---- 镜像 ----
        abi::ParamSpec mirrored = spec("mirrored", "镜像", T::Field, "解码", P::Enum, QStringLiteral("any"));
        mirrored.lstEnumValue = {QStringLiteral("any"), QStringLiteral("no"), QStringLiteral("yes")};  // 20261031 ZJH 存进配方的三档取值
        mirrored.lstEnumText = {QStringLiteral("不限"), QStringLiteral("不镜像"), QStringLiteral("镜像")};    // 20261031 ZJH 下拉框显示的文字
        // 20261031 ZJH 悬停提示：定死不镜像能快一点
        mirrored.strTip = QStringLiteral("符号是否可能左右翻转（透明件背面拍、反射镜成像时会遇到）。"
                                          "HALCON 缺省就是「不限」，**定死成「不镜像」能少试一半姿态、快一点**，"
                                          "也少一分把噪声误读成镜像符号的机会");
        v.push_back(mirrored);  // 20261031 ZJH 加进规格表
        // ---- 20260913 ZJH M6d / A-28：ISO 15415 质量分级，缺省关（与一维码同一条口径） ----
        abi::ParamSpec grade = spec("gradeIso15415", "ISO 15415 分级", T::Field, "质量分级", P::Bool, false);
        // 20261031 ZJH 悬停提示：分级的开销与 Data Matrix 的额外分项
        grade.strTip = QStringLiteral("按 ISO/IEC 15415 评印刷质量，出 0–4 分（4 最好）。"
                                       "**缺省关**：与一维码一样要先开 HALCON 的 persistence 模式存解码中间结果，有实打实的开销。"
                                       "Data Matrix 还会额外出 SEMI T10 分项（半导体行业的直接标刻规范），"
                                       "评不了级时等级读数是 NaN，挂了下限就判 NG");
        v.push_back(grade);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 输入图键（专家档），缺省接图像源的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH countMax 默认 1e9，varMax 必须同为 1e9（Task 3 踩过的哨兵钳制坑：默认值必须落在 [varMin,varMax] 内，
        // 否则 FlowEngine 两级 validate() 会把哨兵钳掉，与一维码同一纪律）
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Double, 1.0); cmin.varMin = -1e9; cmin.varMax = 1e9; v.push_back(cmin);
        // 20261031 ZJH 个数上限：缺省 1e9 即不限
        abi::ParamSpec cmax = spec("countMax", "个数上限", T::Judge, "判定", P::Double, 1e9); cmax.varMin = -1e9; cmax.varMax = 1e9; v.push_back(cmax);
        // ---- 20260913 ZJH M6d / A-28：码文正则与等级下限（与一维码 A-27 同一套口径） ----
        abi::ParamSpec pattern = spec("pattern", "码文正则", T::Judge, "判定", P::Text, QString());
        // 20261031 ZJH 悬停提示：留空不校验，整串匹配
        pattern.strTip = QStringLiteral("留空 = 不校验。与「比对文本」是两件事：比对文本判「是不是这一个」，"
                                         "正则判「是不是这一类」——换型时料号会变而格式不变。**整串匹配**，不是找子串");
        v.push_back(pattern);  // 20261031 ZJH 加进规格表
        abi::ParamSpec gmin = spec("gradeMin", "质量等级下限", T::Judge, "判定", P::Double, -1e9);  // 20261031 ZJH 质量等级下限，缺省 -1e9 即不判
        gmin.varMin = -1e9; gmin.varMax = 1e9; gmin.nDecimals = 1;  // 20261031 ZJH 区间取到正负哨兵，一位小数
        // 20261031 ZJH 悬停提示：多个码取最差的
        gmin.strTip = QStringLiteral("ISO 15415 总评的下限（0–4）。多个码时取**最差**的那个。分级没打开时这一条不出现");
        v.push_back(gmin);  // 20261031 ZJH 加进规格表
        // 20260910 ZJH T2 P1 Task 7 八个新键一律追加在现有条目之后（JSON 按键名读写，顺序只影响属性表的排布，
        // 不影响老配方兼容）。适用码制全部按本机 26.05 文档 set_data_code_2d_param.html 的分组标题抄写，
        // 并已用探针逐一实测确认（不支持的组合 HALCON 抛 #8831 Unknown parameter name / #8834 Invalid symbol size）
        abi::ParamSpec stopNum = spec("stopAfterResultNum", "提前停止个数", T::Field, "解码", P::Int, 0);
        stopNum.varMin = 0; stopNum.varMax = 1000;  // 20261031 ZJH 0 到 1000
        // 20260910 ZJH 这个键走的是 find_data_code_2d 的 GenParam（不是模型参数），全部码制通用，不会被拒
        stopNum.strTip = QStringLiteral("find_data_code_2d 的 stop_after_result_num：成功解码 N 个即停；0=不限（内部按 1000 下发）");
        v.push_back(stopNum);                       // 20261031 ZJH 加进规格表
        abi::ParamSpec modMin = spec("moduleSizeMin", "模块尺寸下限", T::Expert, "解码", P::Int, 0);  // 20261031 ZJH 模块尺寸下限（专家档），缺省 0 不下发
        modMin.varMin = 0; modMin.varMax = 100; modMin.strSuffix = QStringLiteral("px");      // 20261031 ZJH 0 到 100，单位 px
        // 20261031 ZJH 悬停提示：文档取值与 PDF417 不支持
        modMin.strTip = QStringLiteral("set_data_code_2d_param 的 module_size_min（文档取值 1..100 px）：0=按识别档位预设不下发；PDF417 不支持该参数");
        v.push_back(modMin);  // 20261031 ZJH 加进规格表
        abi::ParamSpec modMax = spec("moduleSizeMax", "模块尺寸上限", T::Expert, "解码", P::Int, 0);  // 20261031 ZJH 模块尺寸上限（专家档），缺省 0 不下发
        modMax.varMin = 0; modMax.varMax = 100; modMax.strSuffix = QStringLiteral("px");      // 20261031 ZJH 0 到 100，单位 px
        // 20261031 ZJH 悬停提示：文档取值与 PDF417 不支持
        modMax.strTip = QStringLiteral("set_data_code_2d_param 的 module_size_max（文档取值 2..100 px）：0=按识别档位预设不下发；PDF417 不支持该参数");
        v.push_back(modMax);  // 20261031 ZJH 加进规格表
        // 20260910 ZJH symbol_size_* 的单位是「模块数」而不是像素，且合法区间随码制差很多（DM ECC200 是方形边长
        // 10..144 的偶数、QR 21..177、Micro QR 11..17、Aztec 11..151，PDF417 根本没有这两个键，用的是
        // symbol_cols_*/symbol_rows_*）。填错会被 HALCON 以 #8834 Invalid symbol size 拒掉，提示里必须把这层写清楚
        abi::ParamSpec symMin = spec("symbolSizeMin", "符号尺寸下限", T::Expert, "解码", P::Int, 0);
        symMin.varMin = 0; symMin.varMax = 200;  // 20261031 ZJH 0 到 200（模块数）
        // 20261031 ZJH 悬停提示：各码制的合法区间
        symMin.strTip = QStringLiteral("set_data_code_2d_param 的 symbol_size_min（模块数，含义随码制：DM=方形行列数 10..144 偶数、QR=21..177、Micro QR=11..17、Aztec=11..151）：0=按预设不下发；PDF417 不支持");
        v.push_back(symMin);                     // 20261031 ZJH 加进规格表
        abi::ParamSpec symMax = spec("symbolSizeMax", "符号尺寸上限", T::Expert, "解码", P::Int, 0);  // 20261031 ZJH 符号尺寸上限（专家档），缺省 0 不下发
        symMax.varMin = 0; symMax.varMax = 200;  // 20261031 ZJH 0 到 200（模块数）
        // 20261031 ZJH 悬停提示：各码制的合法区间
        symMax.strTip = QStringLiteral("set_data_code_2d_param 的 symbol_size_max（模块数，含义随码制：DM=方形行列数 10..144 偶数、QR=21..177、Micro QR=11..17、Aztec=11..151）：0=按预设不下发；PDF417 不支持");
        v.push_back(symMax);                     // 20261031 ZJH 加进规格表
        // 20260910 ZJH contrast_min 的适用码制是「除 Data Matrix ECC 200 / QR Code / Micro QR Code / DotCode 之外的全部」——
        // 也就是本算子 5 种码制里只有 PDF417 与 Aztec Code 能用。文档取值 1..255，这里的上界 100 按 T2 规格 §5.5 收窄
        // （100 以内全是合法值，收窄不会造出非法取值，只是够不到 100..255 这段极高对比度门槛）
        abi::ParamSpec conMin = spec("contrastMin", "最小对比度", T::Expert, "解码", P::Int, 0);
        conMin.varMin = 0; conMin.varMax = 100;  // 20261031 ZJH 0 到 100
        // 20261031 ZJH 悬停提示：只有 PDF417 与 Aztec 支持
        conMin.strTip = QStringLiteral("set_data_code_2d_param 的 contrast_min（前景/背景最小灰度差，文档取值 1..255）：0=按预设不下发；仅 PDF417/Aztec Code 支持，DM/QR/Micro QR 下发会被拒");
        v.push_back(conMin);                     // 20261031 ZJH 加进规格表
        // 20261031 ZJH 对比度容差（专家档），缺省按预设即不下发
        abi::ParamSpec conTol = spec("contrastTolerance", "对比度容差", T::Expert, "解码", P::Enum, QLatin1String(kDataCodePreset));
        // 20261031 ZJH 存进配方的取值，首项是「按预设」哨兵
        conTol.lstEnumValue = {QLatin1String(kDataCodePreset), QStringLiteral("low"), QStringLiteral("high"), QStringLiteral("any")};
        // 20261031 ZJH 下拉框显示的文字
        conTol.lstEnumText = {QStringLiteral("按预设"), QStringLiteral("低（快，常用）"), QStringLiteral("高（抗反光）"), QStringLiteral("两种都试")};
        // 20261031 ZJH 悬停提示：哪几种码制支持
        conTol.strTip = QStringLiteral("set_data_code_2d_param 的 contrast_tolerance：局部对比度变化（反光/眩光）容差；preset=不下发；仅 Data Matrix ECC 200 / QR Code / Micro QR Code 支持");
        v.push_back(conTol);  // 20261031 ZJH 加进规格表
        // 20260910 ZJH 形变容差**不是 QR 专属**：26.05 文档的分组标题是「Data Matrix ECC 200 and QR Code」，
        // 取值也只有 low/curved 两个（探针实测传 'high' 抛 #8857 Invalid value for 'deformation_tolerance'）
        abi::ParamSpec defTol = spec("deformationTolerance", "形变容差", T::Expert, "解码", P::Enum, QLatin1String(kDataCodePreset));
        // 20261031 ZJH 存进配方的取值，首项是「按预设」哨兵
        defTol.lstEnumValue = {QLatin1String(kDataCodePreset), QStringLiteral("low"), QStringLiteral("curved")};
        // 20261031 ZJH 下拉框显示的文字
        defTol.lstEnumText = {QStringLiteral("按预设"), QStringLiteral("低（不做补偿）"), QStringLiteral("曲面补偿")};
        // 20261031 ZJH 悬停提示：曲面补偿与支持的码制
        defTol.strTip = QStringLiteral("set_data_code_2d_param 的 deformation_tolerance：curved 启用曲面弯曲补偿（贴在圆柱/曲面上的码）；preset=不下发；仅 Data Matrix ECC 200 与 QR Code 支持");
        v.push_back(defTol);  // 20261031 ZJH 加进规格表
        return v;             // 20261031 ZJH 交回完整规格表
    }();
    return s_vecSpecs;        // 20261031 ZJH 返回同一份静态表
}
// 20261031 ZJH 校验参数集，再查类型清单、正则与两组尺寸上下限，全过才写成员
bool DataCodeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "DataCode")) return false;  // 20261031 ZJH 校验不过（如枚举不认识）一个字都不改
    // ---- 20260913 ZJH M6d / A-28：两条跨键 / 文本合法性校验，一律在写成员**之前**（拒绝 = 一个字都没改） ----
    // 多类型清单逐项核对：Text 类型 validate 完全不管内容，清单里写错一个字只会在 run() 里变成
    // 一次莫名的建模失败。与一维码的 codeTypes 校验同一手法（那边是同一条裁定的第一次落地）
    const QString strCodeTypesRaw = c.value(QStringLiteral("codeTypes")).toString();
    QStringList lstCodeTypeList;  // 20261031 ZJH 解析出来的多类型清单
    if (!strCodeTypesRaw.trimmed().isEmpty()) {  // 20261031 ZJH 清单非空才逐项核对
        QVariantList lstEnumValues;              // 20261031 ZJH 单选类型的全部合法取值
        // 20261031 ZJH 从规格表里找到「codeType」那一项，拿它的取值表
        for (const abi::ParamSpec& sp : specs()) { if (sp.strKey == QStringLiteral("codeType")) { lstEnumValues = sp.lstEnumValue; break; } }
        const QStringList lstRaw = strCodeTypesRaw.split(QLatin1Char(','));  // 20261031 ZJH 按逗号拆成各项
        for (const QString& strItem : lstRaw) {  // 20261031 ZJH 逐项核对
            const QString strTrim = strItem.trimmed();                       // 20261031 ZJH 去掉首尾空白
            if (strTrim.isEmpty()) continue;     // 20261031 ZJH 空项（连续逗号、首尾逗号）跳过
            if (!lstEnumValues.contains(strTrim)) {  // 20261031 ZJH 不在取值表里：拒绝
                // 20261031 ZJH 文案点名不认识的那一项
                if (pErr) *pErr = QCoreApplication::translate("DataCodeParams", "未知二维码类型：%1").arg(strTrim);
                return false;                        // 20261031 ZJH 拒绝：成员一个都不改
            }
            lstCodeTypeList.push_back(strTrim);      // 20261031 ZJH 合法：收进清单
        }
    }
    // 非法正则当场拒绝；用 anchoredPattern 包成整串匹配（理由与 BarCodeParams.cpp 同一处注释一致：
    // PCRE 是 leftmost-first，靠「长度等于串长」判整串会在 `A|AB` 这类模式上错判）
    const QString strPattern = c.value(QStringLiteral("pattern")).toString();
    QRegularExpression rePattern;  // 20261031 ZJH 编译好的正则，留空时保持空对象
    if (!strPattern.isEmpty()) {   // 20261031 ZJH 填了正则才编译
        const QRegularExpression re(QRegularExpression::anchoredPattern(strPattern));  // 20261031 ZJH 包成锚定式再编译，即整串匹配
        if (!re.isValid()) {       // 20261031 ZJH 编译失败：拒绝
            // 20261031 ZJH 文案带上出错原因与出错位置
            if (pErr) *pErr = QCoreApplication::translate("DataCodeParams", "码文正则不合法：%1（位置 %2）")
                                  .arg(re.errorString()).arg(re.patternErrorOffset());
            return false;          // 20261031 ZJH 拒绝：成员一个都不改
        }
        rePattern = re;            // 20261031 ZJH 合法才留下
    }
    // 20260910 ZJH T2 P1 Task 7：跨键校验必须在写成员**之前**做（与 BarCodeParams::fromSet 的
    // element_size_max<min、CaliperParams::fromSet 的 sigma≤0.5×len1 同一条纪律）：「拒绝」要等于「一个字都没改」，
    // 否则参数停在「一半新值一半旧值」的半成品状态，比整体保留旧值更糟——旧值至少自洽，还能继续正常跑。
    // 上下限反了 HALCON 未必当场报错（module_size 上限小于下限时只是搜不到候选），现场看到的是一次
    // 说不清原因的 NG；两端都非 0 才比（有一端是 0 表示那一端不下发，「不下发的一端」与另一端不构成区间矛盾）
    const int nModuleSizeMin = c.value(QStringLiteral("moduleSizeMin")).toInt();
    const int nModuleSizeMax = c.value(QStringLiteral("moduleSizeMax")).toInt();  // 20261031 ZJH 模块尺寸上限
    if (nModuleSizeMax > 0 && nModuleSizeMin > 0 && nModuleSizeMax < nModuleSizeMin) {  // 20261031 ZJH 两端都下发且上限比下限小：拒绝
        // 20261031 ZJH 文案带上两个值
        if (pErr) *pErr = QCoreApplication::translate("DataCodeParams", "module_size_max=%1 小于 module_size_min=%2").arg(nModuleSizeMax).arg(nModuleSizeMin);
        return false;  // 20261031 ZJH 拒绝：成员一个都不改
    }
    const int nSymbolSizeMin = c.value(QStringLiteral("symbolSizeMin")).toInt();  // 20261031 ZJH 符号尺寸下限
    const int nSymbolSizeMax = c.value(QStringLiteral("symbolSizeMax")).toInt();  // 20261031 ZJH 符号尺寸上限
    if (nSymbolSizeMax > 0 && nSymbolSizeMin > 0 && nSymbolSizeMax < nSymbolSizeMin) {  // 20261031 ZJH 两端都下发且上限比下限小：拒绝
        // 20261031 ZJH 文案带上两个值
        if (pErr) *pErr = QCoreApplication::translate("DataCodeParams", "symbol_size_max=%1 小于 symbol_size_min=%2").arg(nSymbolSizeMax).arg(nSymbolSizeMin);
        return false;  // 20261031 ZJH 拒绝：成员一个都不改
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    const QVariantMap roi = c.value(QStringLiteral("roi")).toMap();    // 20261031 ZJH 读码区域
    // 20261031 ZJH 左上角的行与列
    m_roi.dR1 = roi.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = roi.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角的行与列
    m_roi.dR2 = roi.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = roi.value(QStringLiteral("c2")).toDouble();
    m_strCodeType = c.value(QStringLiteral("codeType")).toString();    // 20261031 ZJH 单选类型
    m_strPreset = c.value(QStringLiteral("preset")).toString();        // 20261031 ZJH 识别档位
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();    // 20261031 ZJH 极性
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();       // 20261031 ZJH 解码超时
    m_strExpectText = c.value(QStringLiteral("expectText")).toString();  // 20261031 ZJH 比对文本
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble();        // 20261031 ZJH 个数下限
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();        // 20261031 ZJH 个数上限
    m_nStopAfterResultNum = c.value(QStringLiteral("stopAfterResultNum")).toInt();  // 20261031 ZJH 提前停止个数
    // 20260910 ZJH 复用上面跨键校验时已经读出来的四个局部变量，不再重复 c.value(...) 查一遍
    m_nModuleSizeMin = nModuleSizeMin;
    m_nModuleSizeMax = nModuleSizeMax;  // 20261031 ZJH 模块尺寸上限
    m_nSymbolSizeMin = nSymbolSizeMin;  // 20261031 ZJH 符号尺寸下限
    m_nSymbolSizeMax = nSymbolSizeMax;  // 20261031 ZJH 符号尺寸上限
    m_nContrastMin = c.value(QStringLiteral("contrastMin")).toInt();  // 20261031 ZJH 最小对比度
    m_strContrastTolerance = c.value(QStringLiteral("contrastTolerance")).toString();  // 20261031 ZJH 对比度容差
    m_strDeformationTolerance = c.value(QStringLiteral("deformationTolerance")).toString();  // 20261031 ZJH 形变容差
    m_strCodeTypes = strCodeTypesRaw;  // 20261031 ZJH 清单原文，按原样落盘往返
    m_lstCodeTypeList = lstCodeTypeList;  // 20261031 ZJH 已核对过的清单
    m_strMirrored = c.value(QStringLiteral("mirrored")).toString();  // 20261031 ZJH 镜像
    m_bGradeIso15415 = c.value(QStringLiteral("gradeIso15415")).toBool();  // 20261031 ZJH 分级开关
    m_dGradeMin = c.value(QStringLiteral("gradeMin")).toDouble();          // 20261031 ZJH 质量等级下限
    m_strPattern = strPattern;  // 20261031 ZJH 正则原文
    m_rePattern = rePattern;    // 20261031 ZJH 编译好的正则
    return true;                // 20261031 ZJH 校验通过、成员已更新
}
// 20261031 ZJH 全部参数写进配方 JSON
void DataCodeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 读码区域的四个角
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("codeType"), m_strCodeType);    // 20261031 ZJH 单选类型
    o.insert(QStringLiteral("preset"), m_strPreset);        // 20261031 ZJH 识别档位
    o.insert(QStringLiteral("polarity"), m_strPolarity);    // 20261031 ZJH 极性
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);    // 20261031 ZJH 解码超时
    o.insert(QStringLiteral("expectText"), m_strExpectText);  // 20261031 ZJH 比对文本
    o.insert(QStringLiteral("countMin"), m_dCountMin);        // 20261031 ZJH 个数下限
    o.insert(QStringLiteral("countMax"), m_dCountMax);        // 20261031 ZJH 个数上限
    // 20260910 ZJH 八个新键照常落盘；反向的 fromJson 走 ParamSet::validate，老配方缺这八个键时自动填 specs()
    // 的缺省（0/preset），等于「不下发」——老方案文件载入后解码行为与 Task 6 完全一致
    o.insert(QStringLiteral("stopAfterResultNum"), m_nStopAfterResultNum);
    o.insert(QStringLiteral("moduleSizeMin"), m_nModuleSizeMin);  // 20261031 ZJH 模块尺寸下限
    o.insert(QStringLiteral("moduleSizeMax"), m_nModuleSizeMax);  // 20261031 ZJH 模块尺寸上限
    o.insert(QStringLiteral("symbolSizeMin"), m_nSymbolSizeMin);  // 20261031 ZJH 符号尺寸下限
    o.insert(QStringLiteral("symbolSizeMax"), m_nSymbolSizeMax);  // 20261031 ZJH 符号尺寸上限
    o.insert(QStringLiteral("contrastMin"), m_nContrastMin);      // 20261031 ZJH 最小对比度
    o.insert(QStringLiteral("contrastTolerance"), m_strContrastTolerance);  // 20261031 ZJH 对比度容差
    o.insert(QStringLiteral("deformationTolerance"), m_strDeformationTolerance);  // 20261031 ZJH 形变容差
    // 20260913 ZJH M6d / A-28 五个新键
    o.insert(QStringLiteral("codeTypes"), m_strCodeTypes);
    o.insert(QStringLiteral("mirrored"), m_strMirrored);  // 20261031 ZJH 镜像
    o.insert(QStringLiteral("gradeIso15415"), m_bGradeIso15415);  // 20261031 ZJH 分级开关
    o.insert(QStringLiteral("gradeMin"), m_dGradeMin);            // 20261031 ZJH 质量等级下限
    o.insert(QStringLiteral("pattern"), m_strPattern);            // 20261031 ZJH 码文正则
}
// 20261031 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void DataCodeParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
