#include "OcrParams.h"
#include <QRegularExpression>
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
const QVector<abi::ParamSpec>& OcrParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // 20260905 ZJH ROI 只有 rect1 一种形状：不设「shape」切换参数，唯一的 Roi 参数自己声明形状即可（与一维码/二维码同款）
        abi::ParamSpec roi = spec("roi", "识别区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 479.0}, {"c2", 639.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        v.push_back(roi);
        // 20260905 ZJH 字体枚举：HALCON 26.05 装机自带（$HALCONROOT/ocr/），.omc 是 MLP 分类器、.occ 是 CNN 分类器。
        // 不做独立的 engine 参数——选字体已隐含分类器（brief 顶部核实块 + Step 5 分派注释同一取舍）
        // ---- 20261027 ZJH A1-a1b 识别引擎：传统字体（缺省：旧方案没有这个键 = 传统，逐字不变）/ 深度 OCR（HALCON 26.05 自带，免训练）----
        abi::ParamSpec engine = spec("engine", "识别引擎", T::Field, "识别", P::Enum, QStringLiteral("classic"));
        engine.lstEnumValue = {QStringLiteral("classic"), QStringLiteral("deep")};
        engine.lstEnumText = {QStringLiteral("传统字体"), QStringLiteral("深度 OCR（免训练）")};
        engine.strTip = QStringLiteral("传统字体：选字体、调分割（快，要调）。深度 OCR：HALCON 自带的找字 + 认字模型，免训练、自己找字、自己转正——"
                                       "多行、倾斜、背景乱时省事；CPU 上一帧几百毫秒。判定（字符数、置信度、比对文本、正则）两种共用");
        v.push_back(engine);
        abi::ParamSpec deepModel = spec("deepModel", "深度模型", T::Expert, "识别", P::Enum, QStringLiteral("compact"));
        deepModel.lstEnumValue = {QStringLiteral("compact"), QStringLiteral("default")};
        deepModel.lstEnumText = {QStringLiteral("精简（快）"), QStringLiteral("标准（准）")};
        deepModel.strTip = QStringLiteral("精简：模型小、CPU 上快一倍左右；标准：大一些、难认的字更稳");
        deepModel.strDependKey = QStringLiteral("engine"); deepModel.lstShowWhen = {QStringLiteral("deep")};
        v.push_back(deepModel);
        abi::ParamSpec device = spec("device", "推理设备", T::Expert, "识别", P::Enum, QStringLiteral("auto"));
        device.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("cpu"), QStringLiteral("gpu")};
        device.lstEnumText = {QStringLiteral("自动"), QStringLiteral("CPU"), QStringLiteral("GPU")};
        device.strTip = QStringLiteral("自动：有可用的 GPU 用 GPU，没有或用不了用 CPU");
        device.strDependKey = QStringLiteral("engine"); device.lstShowWhen = {QStringLiteral("deep")};
        v.push_back(device);
        abi::ParamSpec font = spec("font", "字体", T::Field, "识别", P::Enum, QStringLiteral("Universal_0-9A-Z_Rej.occ"));
        font.lstEnumValue = {QStringLiteral("Universal_0-9A-Z_Rej.occ"), QStringLiteral("Universal_0-9_Rej.occ"),
                              QStringLiteral("Industrial_0-9A-Z_Rej.omc"), QStringLiteral("DotPrint_0-9A-Z_Rej.omc"),
                              QStringLiteral("Document_0-9A-Z_Rej.omc"), QStringLiteral("OCRA_0-9A-Z_Rej.omc"),
                              QStringLiteral("OCRB_0-9A-Z_Rej.omc"), QStringLiteral("Pharma_0-9_Rej.omc"),
                              // 20260910 ZJH T2 P1 Task 8（规格 §5.6）：追加 SEMI 与 HandWritten_0-9——本机
                              // %HALCONROOT%/ocr 目录核实过（见 TestOcr.cpp 的存在性用例），只有 Rej 变体没有
                              // NoRej 变体的场景不存在（两个字体各自的 Rej/NoRej 都在），但现有 8 个条目清一色只用
                              // Rej（拒识）变体，没有一个 NoRej——同一口径下新增两项也只取 Rej，不引入 NoRej
                              QStringLiteral("SEMI_Rej.omc"), QStringLiteral("HandWritten_0-9_Rej.omc")};
        // 20260905 ZJH 修复轮 1（Ruling 33）：DotPrint 显示文本追加闭运算提示——闭运算默认改成 1×1（恒等）后，
        // 选点阵字体的人容易漏配 closeWidth/closeHeight，让提示跟着字体名走，选中那一刻就看得到
        font.lstEnumText = {QStringLiteral("通用 数字+大写"), QStringLiteral("通用 纯数字"), QStringLiteral("工业 数字+大写"),
                             QStringLiteral("点阵 数字+大写（配合闭运算 5~9）"), QStringLiteral("文档 数字+大写"), QStringLiteral("OCR-A"),
                             QStringLiteral("OCR-B"), QStringLiteral("医药 纯数字"),
                             // 20260910 ZJH 与上面 lstEnumValue 新增的两项一一对应，下标必须对齐
                             QStringLiteral("SEMI（半导体字体）"), QStringLiteral("手写数字")};
        v.push_back(font);
        // 20260905 ZJH 极性：分割阈值按哪一侧取字符。暗字亮底（如喷码常见）用 dark，亮字暗底用 bright
        // ---- 20260913 ZJH M6d / A-29：分割方式。manual = 原来那套阈值 + 宽高筛选 + 闭运算；
        // auto = find_text 自己找文本行。**缺省仍是 manual**，老配方调好的那几个数一个字都不能被悄悄换掉。
        // auto 只负责**分割**，分完仍走同一条 do_ocr_multi_class_* 分类路径——两档必须产出可比的
        // text / confidence / rejectCount，否则换个分割方式会把判定语义也悄悄换掉
        abi::ParamSpec segMode = spec("segMode", "分割方式", T::Field, "分割", P::Enum, QStringLiteral("manual"));
        segMode.lstEnumValue = {QStringLiteral("manual"), QStringLiteral("auto")};
        segMode.lstEnumText = {QStringLiteral("手动（阈值 + 宽高）"), QStringLiteral("自动（找文本行）")};
        segMode.strTip = QStringLiteral("手动：自己定阈值、字符宽高、闭运算核，**可控但要调**。"
                                         "自动：`find_text` 按局部对比度找文本行，**多行、倾斜、背景不匀时省事得多**，"
                                         "代价是能拧的旋钮少。字符粘连或点阵喷码这类要靠闭运算救的场景仍该用手动");
        v.push_back(segMode);
        abi::ParamSpec amh = spec("autoMinCharHeight", "最小字符高", T::Field, "分割", P::Int, 16);
        amh.varMin = 1; amh.varMax = 500; amh.strSuffix = QStringLiteral("px");
        amh.strDependKey = QStringLiteral("segMode"); amh.lstShowWhen = {QStringLiteral("auto")};
        amh.strTip = QStringLiteral("自动分割里**最要紧的一个数**：比它矮的东西一律不当字符。"
                                     "调大能一次滤掉大部分噪点与纹理；调小则会把污点也当字读");
        v.push_back(amh);
        abi::ParamSpec amc = spec("autoMinContrast", "最小对比度", T::Expert, "分割", P::Int, 0);
        amc.varMin = 0; amc.varMax = 255;
        amc.strDependKey = QStringLiteral("segMode"); amc.lstShowWhen = {QStringLiteral("auto")};
        amc.strTip = QStringLiteral("字与底的最小灰度差，**0 = 不下发**，交给 find_text 自己定。"
                                     "背景有渐变或反光时调大，能把「亮一点的底」挡在字符之外");
        v.push_back(amc);
        abi::ParamSpec aeb = spec("autoEliminateBorderBlobs", "剔除贴边区域", T::Expert, "分割", P::Bool, false);
        aeb.strDependKey = QStringLiteral("segMode"); aeb.lstShowWhen = {QStringLiteral("auto")};
        aeb.strTip = QStringLiteral("丢掉碰到 ROI 边界的区域。ROI 切在字上时它会把**半个真字符**一起丢掉，"
                                     "所以缺省关——要开就先把 ROI 放宽一点");
        v.push_back(aeb);
        // 20260929 ZJH 讲义精读 P2：find_text 的单帧上限（set_operator_timeout，文档写明它支持取消式超时；
        // 分类算子 do_ocr_multi_class_* 不支持，手动档因此没有这一项）。与形状匹配 / 灰度匹配同键同口径
        abi::ParamSpec tmo = spec("timeoutMs", "单帧找文本上限", T::Hidden, "分割", P::Int, 0);
        tmo.varMin = 0; tmo.varMax = 60000; tmo.strSuffix = QStringLiteral("ms");
        tmo.strDependKey = QStringLiteral("segMode"); tmo.lstShowWhen = {QStringLiteral("auto")};
        tmo.strTip = QStringLiteral("毫秒；0 = 自动（10 秒兜底）。超时按「没找完」判 NG，绝不无限期等待");
        v.push_back(tmo);
        // 20260913 ZJH 极性两档复用：manual 走阈值方向，auto 映射成 find_text 的 dark_on_light / light_on_dark。
        // 不另加一个「文本极性」参数——同一件事两个键，迟早对不上
        abi::ParamSpec polarity = spec("polarity", "字符极性", T::Field, "分割", P::Enum, QStringLiteral("dark"));
        polarity.lstEnumValue = {QStringLiteral("dark"), QStringLiteral("bright")};
        polarity.lstEnumText = {QStringLiteral("暗字"), QStringLiteral("亮字")};
        v.push_back(polarity);
        abi::ParamSpec threshold = spec("threshold", "分割阈值", T::Field, "分割", P::Double, 128.0); threshold.varMin = 0.0; threshold.varMax = 255.0; v.push_back(threshold);
        abi::ParamSpec cwMin = spec("charWidthMin", "字符最小宽", T::Field, "分割", P::Double, 3.0); cwMin.varMin = 1.0; cwMin.varMax = 500.0; v.push_back(cwMin);
        abi::ParamSpec cwMax = spec("charWidthMax", "字符最大宽", T::Field, "分割", P::Double, 200.0); cwMax.varMin = 1.0; cwMax.varMax = 500.0; v.push_back(cwMax);
        abi::ParamSpec chMin = spec("charHeightMin", "字符最小高", T::Field, "分割", P::Double, 5.0); chMin.varMin = 1.0; chMin.varMax = 500.0; v.push_back(chMin);
        abi::ParamSpec chMax = spec("charHeightMax", "字符最大高", T::Field, "分割", P::Double, 200.0); chMax.varMin = 1.0; chMax.varMax = 500.0; v.push_back(chMax);
        // 20260905 ZJH closeWidth/closeHeight：计划外补充（TDD RED 驱动，brief 已预先授权）。点阵喷码的字符由离散的点组成，
        // Threshold 直接 Connection 会把每个点切成一个独立区域，字符数暴涨、每个碎片单独送分类器全是垃圾结果；
        // 必须先用 ClosingRectangle1 把同一字符内的点粘合成一体。实测：3×3 时示例图 dot_print_01.png 的
        // charCount=136（RED，点被切碎）；7×7 收敛到 charCount=12，与再放大到 9×9 的结果完全一致（说明 7×7 已经
        // 把点粘合完整，再大没有收益、只会增加相邻字符被错误粘连的风险）。
        // 20260905 ZJH 修复轮 1（Ruling 33）：默认改成 1×1（恒等闭运算，对连续印刷字体零影响）而不是 7×7——
        // 7×7 对全部 8 种字体无条件生效，其中 7 种是连续印刷字体，从未验证过闭运算会不会把相邻字符错误粘连；
        // 与其找一张非点阵图去验证，不如让默认状态什么都不做，点阵/喷码字体现场按需调 5~9
        abi::ParamSpec closeW = spec("closeWidth", "闭运算宽", T::Field, "分割", P::Int, 1); closeW.varMin = 1; closeW.varMax = 50;
        closeW.strTip = QStringLiteral("点阵/喷码字体设 5~9 把点连成字符；连续印刷字体保持 1"); v.push_back(closeW);
        abi::ParamSpec closeH = spec("closeHeight", "闭运算高", T::Field, "分割", P::Int, 1); closeH.varMin = 1; closeH.varMax = 50;
        closeH.strTip = QStringLiteral("点阵/喷码字体设 5~9 把点连成字符；连续印刷字体保持 1"); v.push_back(closeH);
        // 20260905 ZJH 修复轮 1（Ruling 32）：ignoreReject 剔除 chr(26) 拒识占位符。HALCON 文档
        // create_ocr_class_mlp.html 原文："The rejection class is by convention an additional symbol chr(26)"——
        // 拒识段是"分割出来但不是字符"，混进 text/charCount/confidence 会让追溯工具最核心的用法（拿识别文本去比对
        // 人类可读的期望值）永远失败，默认剔除。rejectCount 单独出到输出字段，诊断用，不加判定参数（YAGNI）
        v.push_back(spec("ignoreReject", "忽略拒识段", T::Field, "识别", P::Bool, true));
        // ---- 20260930 ZJH P8b 字模比对（OCV，裁定 P8-d / P8-d′ / P8-e）：识别只管「认不认得出」，缺一笔、多一点墨、糊了的字照样认得出——
        // 字模比对逐字与示教的字模比灰度，专查印刷质量。分割与 OCR 同一套（先分割出字才谈得上比）；缺省关，老配方逐位不变
        auto ocvOnly = [](abi::ParamSpec& s) { s.strDependKey = QStringLiteral("ocvMode"); s.lstShowWhen = {QStringLiteral("true")}; };
        abi::ParamSpec ocvMode = spec("ocvMode", "字模比对", T::Field, "字模比对", P::Bool, false);
        ocvMode.strTip = QStringLiteral("打开后在识别之外逐字与示教的字模比：**缺笔、多墨、糊字**识别查不出，这里查得出。"
                                        "先把分割调好，再把「示教字模计数」加一示教；字按分割顺序一一对应，字数与字模数不同直接不合格");
        v.push_back(ocvMode);
        abi::ParamSpec ocvFile = spec("ocvFile", "字模文件", T::Field, "字模比对", P::File, QString());
        ocvFile.strFileFilter = QStringLiteral("字模 (*.hobj);;所有文件 (*)");
        ocvFile.strTip = QStringLiteral("示教的字模存在这里（HALCON 图像元组，每字一张），相对路径按配方目录解。"
                                        "**留空只在内存里**——换配方或重启就没了；正式配方一定要填");
        ocvOnly(ocvFile);
        v.push_back(ocvFile);
        // 递增计数器（同差分比对）：界面点一次加一，算子靠「与上次不同」认出点了示教；打开配方那一次装参数不算
        abi::ParamSpec ocvTeach = spec("ocvTeachRequest", "示教字模计数", T::Expert, "字模比对", P::Int, 0);
        ocvTeach.varMin = 0; ocvTeach.varMax = 1000000000;
        ocvTeach.strTip = QStringLiteral("递增一次 = 把下一帧分割出的字存成字模（外接框外扩 2 px，每字一张），填了字模文件就落盘。"
                                         "只认那一帧：示教时送一件印得好的");
        ocvOnly(ocvTeach);
        v.push_back(ocvTeach);
        abi::ParamSpec ocvAbs = spec("ocvAbsThreshold", "字模灰度容差", T::Field, "字模比对", P::Double, 30.0);
        ocvAbs.varMin = 0.0; ocvAbs.varMax = 255.0; ocvAbs.nDecimals = 1;
        ocvAbs.strTip = QStringLiteral("灰度差的下限（噪声地板）：笔画中间、底上这些平的地方，差过它才算不一样。印刷浓淡波动大就调大");
        ocvOnly(ocvAbs);
        v.push_back(ocvAbs);
        abi::ParamSpec ocvVar = spec("ocvVarThreshold", "边缘容差倍数", T::Field, "字模比对", P::Double, 1.0);
        ocvVar.varMin = 0.1; ocvVar.varMax = 20.0; ocvVar.nDecimals = 2;
        ocvVar.strTip = QStringLiteral("容差 = max(灰度容差, 倍数 × 字模在该处的边缘强度)：笔画边上自动放宽（半个像素的挪动在边上改的灰度都在容差里），平处不放。"
                                       "边上误报多就调大；要查细笔画（≤ 3 px）的缺笔就别调太大");
        ocvOnly(ocvVar);
        v.push_back(ocvVar);
        // 20260905 ZJH Text 类型不需要 varMin/varMax：比对文本没有范围概念，非空即启用比对
        // ---- 20260913 ZJH M6d / A-29：字符正则（与两个读码算子同一套口径） ----
        abi::ParamSpec pattern = spec("pattern", "字符正则", T::Judge, "判定", P::Text, QString());
        pattern.strTip = QStringLiteral("留空 = 不校验。与「比对文本」是两件事：比对文本判「是不是这一个」，"
                                         "正则判「是不是这一类」。OCR 上它比读码更有用——**认错一个字往往仍然像个合法料号**，"
                                         "格式约束能把「O 认成 0」这类错挡下来。**整串匹配**，不是找子串");
        v.push_back(pattern);
        abi::ParamSpec expectText = spec("expectText", "比对文本", T::Judge, "判定", P::Text, QString());
        expectText.strTip = QStringLiteral("与剔除拒识段后的识别文本全等比对；关闭『忽略拒识段』后比对原始文本（含占位符）");
        v.push_back(expectText);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH charCountMax 默认 1e9，varMax 必须同为 1e9（Task 3 踩过的哨兵钳制坑：默认值必须落在
        // [varMin,varMax] 内，否则 FlowEngine 两级 validate() 会把哨兵钳掉，与一维码/二维码同一纪律）
        // 20260906 ZJH Important 2（Ruling 37）：charCountMin 默认从 -1e9（哨兵，"不限"）改成 1——现场首次拖
        // OCR 节点上线不会去翻判定参数，默认「不限」意味着分割不到任何字符（接线错、ROI 错、字体错）也判合格，
        // 追溯工具的核心职责就是"认出字符"，没识别到东西必须默认判 NG，与一维码/二维码的 countMin 默认 1
        // 保持一致（BarCodeParams.cpp/DataCodeParams.cpp 的 countMin 默认都是 1.0，不是哨兵）。varMin 仍留
        // -1e9，可选文字场景（如刹车盘无字图案）现场把 charCountMin 手动调回 0 仍然合法（Ruling 35 用例）
        abi::ParamSpec ccMin = spec("charCountMin", "字符数下限", T::Judge, "判定", P::Double, 1.0); ccMin.varMin = -1e9; ccMin.varMax = 1e9;
        ccMin.strTip = QStringLiteral("默认 1：没识别到任何字符判 NG，与一维码/二维码一致；可选文字（如可能缺失的标签）设 0");
        v.push_back(ccMin);
        abi::ParamSpec ccMax = spec("charCountMax", "字符数上限", T::Judge, "判定", P::Double, 1e9); ccMax.varMin = -1e9; ccMax.varMax = 1e9; v.push_back(ccMax);
        // 20260906 ZJH Minor 6：confidenceMin 默认从 0.5 改成 0.3——confidence 是全字符最小值口径（一个字识错
        // 就拉低整体，不是平均），HALCON 自带点阵图两种字体实测最低置信度 0.437748/0.316585，默认 0.5 会让
        // 现场第一次配置点阵/喷码字体就直接撞 NG，误以为是接线或字体选错。0.3 在两个实测值下方留了余量
        abi::ParamSpec confMin = spec("confidenceMin", "置信度下限", T::Judge, "判定", P::Double, 0.3); confMin.varMin = 0.0; confMin.varMax = 1.0;
        confMin.strTip = QStringLiteral("按全部字符的最小置信度判定（一个字识错即拉低整体），点阵字体常见 0.3~0.5");
        v.push_back(confMin);
        // 20260930 ZJH P8b：键按「来源字段 + Max」起名（检查项「字模差异」的来源是 ocvDiff），改限找得到；追加在判定档末尾，既有各键的顺序不动
        abi::ParamSpec ocvMax = spec("ocvDiffMax", "字模差异上限", T::Judge, "判定", P::Double, 20.0);
        ocvMax.varMin = 0.0; ocvMax.varMax = 1e9; ocvMax.strSuffix = QStringLiteral("px2");
        ocvMax.strTip = QStringLiteral("每个字与字模不一样的像素数，取差得最多的那个字来判。缺省 20：一个 5×5 的墨点或断一小截笔画就超");
        ocvOnly(ocvMax);
        v.push_back(ocvMax);
        // 20261027 ZJH A1-a1b：传统专用的键在深度 OCR 下藏起来（已经跟着别的键显隐的——自动分割那几个、字模比对那几个——不动）
        static const QStringList s_lstClassicOnly = {QStringLiteral("font"), QStringLiteral("segMode"), QStringLiteral("polarity"), QStringLiteral("threshold"),
                                                     QStringLiteral("charWidthMin"), QStringLiteral("charWidthMax"), QStringLiteral("charHeightMin"),
                                                     QStringLiteral("charHeightMax"), QStringLiteral("closeWidth"), QStringLiteral("closeHeight"),
                                                     QStringLiteral("ignoreReject")};
        // 20261027 ZJH 评审重要 1：「字模比对」不藏——深度下开着它是配置错，得看得见才关得掉
        for (abi::ParamSpec& s : v) {
            if (!s_lstClassicOnly.contains(s.strKey) || !s.strDependKey.isEmpty()) continue;
            s.strDependKey = QStringLiteral("engine");
            s.lstShowWhen = {QStringLiteral("classic")};
        }
        return v;
    }();
    return s_vecSpecs;
}
bool OcrParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "Ocr")) return false;
    // 20260913 ZJH M6d / A-29：非法正则在参数层当场拒绝，并包成锚定式（理由与 BarCodeParams.cpp 同一处注释）
    const QString strPattern = c.value(QStringLiteral("pattern")).toString();
    QRegularExpression rePattern;
    if (!strPattern.isEmpty()) {
        const QRegularExpression re(QRegularExpression::anchoredPattern(strPattern));
        if (!re.isValid()) {
            if (pErr) *pErr = QCoreApplication::translate("OcrParams", "字符正则不合法：%1（位置 %2）")
                                  .arg(re.errorString()).arg(re.patternErrorOffset());
            return false;
        }
        rePattern = re;
    }
    // 20260912 ZJH A1-T3 跨键校验：字符宽/高的上下限倒置（min > max）必须在写任何成员**之前**拒绝
    //（「拒绝 = 一个字都没改」，与 CaliperParams/BlobParams/BarCodeParams 三处同一条纪律，源头是
    // ParamSet::validate 终审 I4）。为什么必须拦：这两对值直接喂给 OcrTool 里的
    // `select_shape(htFeatures, "and", htMin, htMax)`，区间为空时 HALCON **不是**筛出 0 个字符，而是
    // 直接抛异常 —— RED 实测 run() 返回 Failed，界面上是故障色，现场会去查相机和光源，查半天查不到
    // 「字符最大宽填得比最小宽还小」这一行参数上（与 BlobParams::fromSet 校验 2 记录的 select_shape
    // 行为完全一致）。报文点名两个具体数值，让人当场就能改回来
    const double dCharWidthMin = c.value(QStringLiteral("charWidthMin")).toDouble();
    const double dCharWidthMax = c.value(QStringLiteral("charWidthMax")).toDouble();
    if (dCharWidthMin > dCharWidthMax) {
        if (pErr) *pErr = QCoreApplication::translate("OcrParams", "字符最小宽 %1 大于最大宽 %2：筛选区间为空，HALCON select_shape 会直接报错")
                              .arg(dCharWidthMin, 0, 'f', 0).arg(dCharWidthMax, 0, 'f', 0);
        return false;
    }
    const double dCharHeightMin = c.value(QStringLiteral("charHeightMin")).toDouble();
    const double dCharHeightMax = c.value(QStringLiteral("charHeightMax")).toDouble();
    if (dCharHeightMin > dCharHeightMax) {
        if (pErr) *pErr = QCoreApplication::translate("OcrParams", "字符最小高 %1 大于最大高 %2：筛选区间为空，HALCON select_shape 会直接报错")
                              .arg(dCharHeightMin, 0, 'f', 0).arg(dCharHeightMax, 0, 'f', 0);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap roi = c.value(QStringLiteral("roi")).toMap();
    m_roi.dR1 = roi.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = roi.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = roi.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = roi.value(QStringLiteral("c2")).toDouble();
    m_strFont = c.value(QStringLiteral("font")).toString();
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    // 20260912 ZJH A1-T3：用上面校验过的四个局部量，不再从 c 里读第二遍（与 BlobParams 的 maskSize 同款写法）
    m_dCharWidthMin = dCharWidthMin;
    m_dCharWidthMax = dCharWidthMax;
    m_dCharHeightMin = dCharHeightMin;
    m_dCharHeightMax = dCharHeightMax;
    m_nCloseWidth = c.value(QStringLiteral("closeWidth")).toInt();
    m_nCloseHeight = c.value(QStringLiteral("closeHeight")).toInt();
    m_bIgnoreReject = c.value(QStringLiteral("ignoreReject")).toBool();
    m_strExpectText = c.value(QStringLiteral("expectText")).toString();
    m_strSegMode = c.value(QStringLiteral("segMode")).toString();
    m_nAutoMinCharHeight = c.value(QStringLiteral("autoMinCharHeight")).toInt();
    m_nAutoMinContrast = c.value(QStringLiteral("autoMinContrast")).toInt();
    m_bAutoEliminateBorderBlobs = c.value(QStringLiteral("autoEliminateBorderBlobs")).toBool();
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();   // 20260929 ZJH 旧配方没有这个键时 validate 补缺省 0
    m_strPattern = strPattern;
    m_rePattern = rePattern;
    m_dCharCountMin = c.value(QStringLiteral("charCountMin")).toDouble();
    m_dCharCountMax = c.value(QStringLiteral("charCountMax")).toDouble();
    m_dConfidenceMin = c.value(QStringLiteral("confidenceMin")).toDouble();
    // 20260930 ZJH P8b 字模比对六个键（单键范围由 varMin/varMax 钳，这里没有跨键约束）
    m_bOcvMode = c.value(QStringLiteral("ocvMode")).toBool();
    m_strOcvFile = c.value(QStringLiteral("ocvFile")).toString();
    m_nOcvTeachRequest = c.value(QStringLiteral("ocvTeachRequest")).toInt();
    m_dOcvAbsThreshold = c.value(QStringLiteral("ocvAbsThreshold")).toDouble();
    m_dOcvVarThreshold = c.value(QStringLiteral("ocvVarThreshold")).toDouble();
    m_dOcvDiffMax = c.value(QStringLiteral("ocvDiffMax")).toDouble();
    m_strEngine = c.value(QStringLiteral("engine")).toString();         // 20261027 ZJH A1-a1b
    m_strDeepModel = c.value(QStringLiteral("deepModel")).toString();
    m_strDevice = c.value(QStringLiteral("device")).toString();
    return true;
}
void OcrParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("font"), m_strFont);
    o.insert(QStringLiteral("polarity"), m_strPolarity);
    o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("charWidthMin"), m_dCharWidthMin);
    o.insert(QStringLiteral("charWidthMax"), m_dCharWidthMax);
    o.insert(QStringLiteral("charHeightMin"), m_dCharHeightMin);
    o.insert(QStringLiteral("charHeightMax"), m_dCharHeightMax);
    o.insert(QStringLiteral("closeWidth"), m_nCloseWidth);
    o.insert(QStringLiteral("closeHeight"), m_nCloseHeight);
    o.insert(QStringLiteral("ignoreReject"), m_bIgnoreReject);
    o.insert(QStringLiteral("expectText"), m_strExpectText);
    // 20260913 ZJH M6d / A-29 五个新键
    o.insert(QStringLiteral("segMode"), m_strSegMode);
    o.insert(QStringLiteral("autoMinCharHeight"), m_nAutoMinCharHeight);
    o.insert(QStringLiteral("autoMinContrast"), m_nAutoMinContrast);
    o.insert(QStringLiteral("autoEliminateBorderBlobs"), m_bAutoEliminateBorderBlobs);
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);   // 20260929 ZJH
    o.insert(QStringLiteral("pattern"), m_strPattern);
    o.insert(QStringLiteral("charCountMin"), m_dCharCountMin);
    o.insert(QStringLiteral("charCountMax"), m_dCharCountMax);
    o.insert(QStringLiteral("confidenceMin"), m_dConfidenceMin);
    // 20260930 ZJH P8b 字模比对六个键
    o.insert(QStringLiteral("ocvMode"), m_bOcvMode);
    o.insert(QStringLiteral("ocvFile"), m_strOcvFile);
    o.insert(QStringLiteral("ocvTeachRequest"), m_nOcvTeachRequest);
    o.insert(QStringLiteral("ocvAbsThreshold"), m_dOcvAbsThreshold);
    o.insert(QStringLiteral("ocvVarThreshold"), m_dOcvVarThreshold);
    o.insert(QStringLiteral("ocvDiffMax"), m_dOcvDiffMax);
    o.insert(QStringLiteral("engine"), m_strEngine);       // 20261027 ZJH A1-a1b
    o.insert(QStringLiteral("deepModel"), m_strDeepModel);
    o.insert(QStringLiteral("device"), m_strDevice);
}
void OcrParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
