#include "PreprocessParams.h"
#include "ToolText.h"   // 20260930 ZJH P6h：abi::toolText（报错里的参数名按界面语言）
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260913 ZJH 奇数掩码校验在本文件里出现四次，抽成一个出口：报文统一、日后改措辞只改一处。
// 为什么是**拒绝**而不是像 ParamSpec::bOddOnly 那样「偶数自动加一」：偶数掩码没有唯一的中心像素，
// 滤波结果会相对原图整体偏半个像素——那正是 A2 一整个切片在追的那种亚像素级系统偏差。
// 静默加一虽然也能跑，但现场填 30 拿到的是按 31 算的结果、面板上还显示着 30，对不上账
bool requireOdd(int nValue, const char* szLabel, QString* pErr) {
    if (nValue % 2 != 0) return true;
    if (pErr) *pErr = QCoreApplication::translate("PreprocessParams", "%1 = %2 须为奇数：偶数掩码没有唯一的中心像素，滤波结果会相对原图整体偏半个像素")
                          .arg(abi::toolText(QString::fromUtf8(szLabel))).arg(nValue);   // 20260930 ZJH P6h：名字是参数标签，按界面语言（Tools 表）
    return false;
}
}   // namespace

const QVector<abi::ParamSpec>& PreprocessParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;

        // ---- ① 帧平均 ----
        abi::ParamSpec fa = spec("frameAvg", "帧平均张数", T::Field, "① 帧平均", P::Int, 1);
        fa.varMin = 1; fa.varMax = 64;
        fa.strTip = QStringLiteral("1 = 关。≥2 时攒够这么多帧出一张平均图，噪声按约 √N 下降（A2 实测重复性随噪声线性变差，这一段直接买精度）。"
                                   "两个前提：场景必须**静止**（动的东西会被抹成拖影），且输出比输入**滞后最多 N 帧**（攒满一组才换一张）。"
                                   "单次触发一帧一件的产线用不上它——那种场合一次运行只有一帧");
        v.push_back(fa);

        // ---- ② 阴影校正 ----
        abi::ParamSpec sh = spec("shading", "阴影校正", T::Field, "② 阴影校正", P::Enum, QStringLiteral("off"));
        sh.lstEnumText = {QStringLiteral("关"), QStringLiteral("照度均匀化")};
        sh.lstEnumValue = {QStringLiteral("off"), QStringLiteral("illuminate")};
        sh.strTip = QStringLiteral("HALCON illuminate：把低频的照明不均压平。掩码要**比目标特征大得多**（它估的是背景），"
                                   "放在去噪之前——两者作用的频段不同，互不干扰");
        v.push_back(sh);
        abi::ParamSpec shm = spec("shadingMask", "校正掩码", T::Field, "② 阴影校正", P::Int, 101);
        shm.varMin = 3; shm.varMax = 501; shm.strSuffix = QStringLiteral("px");
        shm.strDependKey = QStringLiteral("shading"); shm.lstShowWhen = {QStringLiteral("illuminate")};
        shm.strTip = QStringLiteral("须为奇数。取「照明变化的空间尺度」，通常是目标特征的好几倍——取小了会把特征本身当成背景减掉");
        v.push_back(shm);
        abi::ParamSpec shf = spec("shadingFactor", "校正强度", T::Expert, "② 阴影校正", P::Double, 1.0);
        shf.varMin = 0.1; shf.varMax = 2.0; shf.nDecimals = 2;
        shf.strDependKey = QStringLiteral("shading"); shf.lstShowWhen = {QStringLiteral("illuminate")};
        shf.strTip = QStringLiteral("illuminate 的 Factor：1.0 = 完全压平，小于 1 保留一部分原有明暗");
        v.push_back(shf);

        // ---- ③ 去噪 ----
        abi::ParamSpec dn = spec("denoise", "去噪", T::Field, "③ 去噪", P::Enum, QStringLiteral("off"));
        dn.lstEnumText = {QStringLiteral("关"), QStringLiteral("均值"), QStringLiteral("中值"), QStringLiteral("高斯")};
        dn.lstEnumValue = {QStringLiteral("off"), QStringLiteral("mean"), QStringLiteral("median"), QStringLiteral("gauss")};
        dn.strTip = QStringLiteral("均值最快但最糊边；中值专治椒盐/孤立坏点、保边好；高斯折中，是测量前最常用的一档。"
                                   "注意去噪会让边缘变缓，卡尺的平滑 σ 要相应下调，别两处重复平滑");
        v.push_back(dn);
        abi::ParamSpec dnm = spec("denoiseMask", "去噪掩码", T::Field, "③ 去噪", P::Int, 5);
        dnm.varMin = 3; dnm.varMax = 201; dnm.strSuffix = QStringLiteral("px");
        dnm.strDependKey = QStringLiteral("denoise"); dnm.lstShowWhen = {QStringLiteral("mean"), QStringLiteral("median")};
        dnm.strTip = QStringLiteral("须为奇数。均值是掩码边长，中值取的是半径（边长 = 2×半径+1，算子内部换算）");
        v.push_back(dnm);
        abi::ParamSpec gs = spec("gaussSize", "高斯尺寸", T::Field, "③ 去噪", P::Enum, 5);
        // 20260913 ZJH 做成枚举而不是 Int：HALCON gauss_filter 的 Size **只认 3/5/7/9/11** 这五个值
        //（官方文档把每个值对应的 σ 都列了出来），做成 Int 就得再写一条跨键校验去挡非法值，
        // 而枚举从界面上就选不出错的来。括号里的 σ 直接抄自文档，现场按需要的平滑量挑
        gs.lstEnumText = {QStringLiteral("3 (σ=0.60)"), QStringLiteral("5 (σ=1.08)"), QStringLiteral("7 (σ=1.55)"),
                          QStringLiteral("9 (σ=2.03)"), QStringLiteral("11 (σ=2.55)")};
        gs.lstEnumValue = {3, 5, 7, 9, 11};
        gs.strDependKey = QStringLiteral("denoise"); gs.lstShowWhen = {QStringLiteral("gauss")};
        v.push_back(gs);

        // ---- ④ 增强 ----
        abi::ParamSpec en = spec("enhance", "增强", T::Field, "④ 增强", P::Enum, QStringLiteral("off"));
        en.lstEnumText = {QStringLiteral("关"), QStringLiteral("锐化"), QStringLiteral("直方图均衡"), QStringLiteral("拉满量程")};
        en.lstEnumValue = {QStringLiteral("off"), QStringLiteral("emphasize"), QStringLiteral("equHisto"), QStringLiteral("scaleMax")};
        en.strTip = QStringLiteral("锐化 emphasize 提高边缘对比；直方图均衡与拉满量程都是**全局**变换，"
                                   "会改变灰度分布——下游若用固定灰度阈值（斑点的固定阈值档、浓淡检测的上下限）必须一起重标");
        v.push_back(en);
        abi::ParamSpec enm = spec("enhanceMask", "锐化掩码", T::Field, "④ 增强", P::Int, 7);
        enm.varMin = 3; enm.varMax = 201; enm.strSuffix = QStringLiteral("px");
        enm.strDependKey = QStringLiteral("enhance"); enm.lstShowWhen = {QStringLiteral("emphasize")};
        enm.strTip = QStringLiteral("须为奇数。取目标边缘的宽度量级");
        v.push_back(enm);
        abi::ParamSpec enf = spec("enhanceFactor", "锐化强度", T::Field, "④ 增强", P::Double, 1.0);
        enf.varMin = 0.1; enf.varMax = 10.0; enf.nDecimals = 2;
        enf.strDependKey = QStringLiteral("enhance"); enf.lstShowWhen = {QStringLiteral("emphasize")};
        enf.strTip = QStringLiteral("emphasize 的 Factor：越大越锐，也越放大噪声——先把 ③ 去噪调好再加这个");
        v.push_back(enf);

        // ---- ⑤ 灰度形态学 ----
        abi::ParamSpec mp = spec("morph", "灰度形态学", T::Field, "⑤ 形态学", P::Enum, QStringLiteral("off"));
        mp.lstEnumText = {QStringLiteral("关"), QStringLiteral("开运算"), QStringLiteral("闭运算"),
                          QStringLiteral("膨胀"), QStringLiteral("腐蚀")};
        mp.lstEnumValue = {QStringLiteral("off"), QStringLiteral("open"), QStringLiteral("close"),
                           QStringLiteral("dilate"), QStringLiteral("erode")};
        mp.strTip = QStringLiteral("作用在**灰度**上（不是二值区域）：开运算压掉比掩码小的亮细节、闭运算填掉暗细节，"
                                   "常用来把纹理背景估出来再做差。放在最后，作用在已经干净的图上");
        v.push_back(mp);
        abi::ParamSpec mpm = spec("morphMask", "结构元尺寸", T::Field, "⑤ 形态学", P::Int, 5);
        mpm.varMin = 3; mpm.varMax = 101; mpm.strSuffix = QStringLiteral("px");
        mpm.strDependKey = QStringLiteral("morph");
        mpm.lstShowWhen = {QStringLiteral("open"), QStringLiteral("close"), QStringLiteral("dilate"), QStringLiteral("erode")};
        mpm.strTip = QStringLiteral("须为奇数。矩形结构元的边长");
        v.push_back(mpm);

        // 20261021 ZJH Q16c-P4（设计 R4，取舍 C-g）：⑥ 灰度映射——MERLIC 的反相 / 调整亮度 / 转换像素类型 / 灰度区间缩放到 8 位并成一段，放在最后
        abi::ParamSpec gm = spec("grayMap", "灰度映射", T::Field, "⑥ 灰度映射", P::Enum, QStringLiteral("off"));
        gm.lstEnumText = {QStringLiteral("关"), QStringLiteral("反相"), QStringLiteral("增益 / 偏移"), QStringLiteral("转 8 位（拉伸）"),
                          QStringLiteral("转 8 位（截断）"), QStringLiteral("按灰度区间缩放到 8 位")};
        gm.lstEnumValue = {QStringLiteral("off"), QStringLiteral("invert"), QStringLiteral("gainOffset"), QStringLiteral("byteScaled"),
                           QStringLiteral("byteClipped"), QStringLiteral("range8")};
        gm.strTip = QStringLiteral("反相=8 位图 255−g（暗件变亮件），有符号 / 浮点图取负；增益 / 偏移=g×增益+偏移（8 位图截到 0–255）；"
                                   "转 8 位拉伸=整幅灰度拉满 0–255、截断=超出的截掉；"
                                   "按区间缩放=把 [下限, 上限]（整幅或区域里量出来，或指定）线性拉到 0–255——16 位相机、高度图转给只认 8 位的工具用");
        v.push_back(gm);
        auto whenMap = [](abi::ParamSpec s, std::initializer_list<const char*> lst) {   // 20261021 ZJH 只在对应档露
            s.strDependKey = QStringLiteral("grayMap");
            for (const char* sz : lst) s.lstShowWhen << QString::fromLatin1(sz);
            return s;
        };
        abi::ParamSpec gn = spec("gain", "增益", T::Field, "⑥ 灰度映射", P::Double, 1.0);
        gn.varMin = 0.2;
        gn.varMax = 5.0;
        gn.nDecimals = 2;
        v.push_back(whenMap(gn, {"gainOffset"}));
        abi::ParamSpec of = spec("offset", "偏移", T::Field, "⑥ 灰度映射", P::Double, 0.0);
        of.varMin = -255.0;
        of.varMax = 255.0;
        of.nDecimals = 1;
        v.push_back(whenMap(of, {"gainOffset"}));
        // 20261021 ZJH Q16c 评审 B-4：缺省整幅里量（MERLIC 不画 ROI 就是整幅）；区域里量的框不跟随基准
        abi::ParamSpec rs = spec("rangeSource", "区间来源", T::Field, "⑥ 灰度映射", P::Enum, QStringLiteral("image"));
        rs.lstEnumText = {QStringLiteral("整幅里量"), QStringLiteral("区域里量"), QStringLiteral("指定")};
        rs.lstEnumValue = {QStringLiteral("image"), QStringLiteral("roi"), QStringLiteral("fixed")};
        rs.strTip = QStringLiteral("整幅 / 区域里量 = 每张图重新量最小 / 最大灰度（彩图取三个通道合起来的）；指定 = 用下面两个数");
        v.push_back(whenMap(rs, {"range8"}));
        abi::ParamSpec rr = spec("rangeRoi", "量区间的区域", T::Field, "⑥ 灰度映射", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        rr.lstEnumText = {QStringLiteral("rect1")};
        rr.strTip = QStringLiteral("区间来源=区域里量时，取这块（夹到图内）的最小 / 最大灰度当区间；不跟随基准");
        v.push_back(whenMap(rr, {"range8"}));
        abi::ParamSpec rmin = spec("rangeMin", "区间下限", T::Field, "⑥ 灰度映射", P::Double, 0.0);
        rmin.varMin = -1e6;
        rmin.varMax = 1e6;
        rmin.strTip = QStringLiteral("区间来源=指定时用");
        v.push_back(whenMap(rmin, {"range8"}));
        abi::ParamSpec rmax = spec("rangeMax", "区间上限", T::Field, "⑥ 灰度映射", P::Double, 4095.0);
        rmax.varMin = -1e6;
        rmax.varMax = 1e6;
        rmax.strTip = QStringLiteral("区间来源=指定时用（缺省 4095 = 12 位相机满量程）");
        v.push_back(whenMap(rmax, {"range8"}));
        abi::ParamSpec rx = spec("rangeExpand", "区间外扩", T::Field, "⑥ 灰度映射", P::Double, 0.0);
        rx.varMin = 0.0;
        rx.varMax = 100.0;
        rx.nDecimals = 1;
        rx.strSuffix = QStringLiteral("%");
        rx.strTip = QStringLiteral("按区间宽度的这么多算出外扩量，两头各扩一半（同 MERLIC Range Expansion：1000–1500 扩 1% → 997.5–1502.5）：留余量免得边上的灰度被截平");
        v.push_back(whenMap(rx, {"range8"}));

        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;
    }();
    return s_vecSpecs;
}

bool PreprocessParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "Preprocess")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改。
    // 四个掩码只在各自那一段真的开着时才校验——关着的段留个偶数值不该拦住用户保存
    const QString strShading = c.value(QStringLiteral("shading")).toString();
    const QString strDenoise = c.value(QStringLiteral("denoise")).toString();
    const QString strEnhance = c.value(QStringLiteral("enhance")).toString();
    const QString strMorph = c.value(QStringLiteral("morph")).toString();
    const int nShadingMask = c.value(QStringLiteral("shadingMask")).toInt();
    const int nDenoiseMask = c.value(QStringLiteral("denoiseMask")).toInt();
    const int nEnhanceMask = c.value(QStringLiteral("enhanceMask")).toInt();
    const int nMorphMask = c.value(QStringLiteral("morphMask")).toInt();
    if (strShading == QStringLiteral("illuminate") && !requireOdd(nShadingMask, "校正掩码", pErr)) return false;
    if ((strDenoise == QStringLiteral("mean") || strDenoise == QStringLiteral("median"))
        && !requireOdd(nDenoiseMask, "去噪掩码", pErr)) return false;
    if (strEnhance == QStringLiteral("emphasize") && !requireOdd(nEnhanceMask, "锐化掩码", pErr)) return false;
    if (strMorph != QStringLiteral("off") && !requireOdd(nMorphMask, "结构元尺寸", pErr)) return false;
    // 20261021 ZJH Q16c-P4：指定区间要上限大于下限（等于时除零）
    const QString strGrayMap = c.value(QStringLiteral("grayMap")).toString();
    if (strGrayMap == QStringLiteral("range8") && c.value(QStringLiteral("rangeSource")).toString() == QStringLiteral("fixed")
        && !(c.value(QStringLiteral("rangeMax")).toDouble() > c.value(QStringLiteral("rangeMin")).toDouble())) {
        if (pErr) *pErr = QCoreApplication::translate("PreprocessParams", "区间上限要大于下限");
        return false;
    }
    if (strGrayMap == QStringLiteral("range8") && c.value(QStringLiteral("rangeSource")).toString() == QStringLiteral("roi")) {
        // 20261021 ZJH Q16c 评审 A-6：区域里量时框要有面积（gen_rectangle1 要 r2 ≥ r1，倒挂会在运行时抛异常）
        const QVariantMap r = c.value(QStringLiteral("rangeRoi")).toMap();
        if (!(r.value(QStringLiteral("r2")).toDouble() > r.value(QStringLiteral("r1")).toDouble())
            || !(r.value(QStringLiteral("c2")).toDouble() > r.value(QStringLiteral("c1")).toDouble())) {
            if (pErr) *pErr = QCoreApplication::translate("PreprocessParams", "量区间的区域要有面积（r1 < r2、c1 < c2）");
            return false;
        }
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_nFrameAvg = c.value(QStringLiteral("frameAvg")).toInt();
    m_strShading = strShading;
    m_nShadingMask = nShadingMask;
    m_dShadingFactor = c.value(QStringLiteral("shadingFactor")).toDouble();
    m_strDenoise = strDenoise;
    m_nDenoiseMask = nDenoiseMask;
    m_nGaussSize = c.value(QStringLiteral("gaussSize")).toInt();
    m_strEnhance = strEnhance;
    m_nEnhanceMask = nEnhanceMask;
    m_dEnhanceFactor = c.value(QStringLiteral("enhanceFactor")).toDouble();
    m_strMorph = strMorph;
    m_nMorphMask = nMorphMask;
    m_strGrayMap = strGrayMap;   // 20261021 ZJH Q16c-P4 ⑥
    m_dGain = c.value(QStringLiteral("gain")).toDouble();
    m_dOffset = c.value(QStringLiteral("offset")).toDouble();
    m_strRangeSource = c.value(QStringLiteral("rangeSource")).toString();   // 20261021 ZJH image / roi / fixed（validate 已钳到枚举里）
    {
        const QVariantMap r = c.value(QStringLiteral("rangeRoi")).toMap();
        m_dRangeR1 = r.value(QStringLiteral("r1")).toDouble();
        m_dRangeC1 = r.value(QStringLiteral("c1")).toDouble();
        m_dRangeR2 = r.value(QStringLiteral("r2")).toDouble();
        m_dRangeC2 = r.value(QStringLiteral("c2")).toDouble();
    }
    m_dRangeMin = c.value(QStringLiteral("rangeMin")).toDouble();
    m_dRangeMax = c.value(QStringLiteral("rangeMax")).toDouble();
    m_dRangeExpand = c.value(QStringLiteral("rangeExpand")).toDouble();
    return true;
}

void PreprocessParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("frameAvg"), m_nFrameAvg);
    o.insert(QStringLiteral("shading"), m_strShading);
    o.insert(QStringLiteral("shadingMask"), m_nShadingMask);
    o.insert(QStringLiteral("shadingFactor"), m_dShadingFactor);
    o.insert(QStringLiteral("denoise"), m_strDenoise);
    o.insert(QStringLiteral("denoiseMask"), m_nDenoiseMask);
    o.insert(QStringLiteral("gaussSize"), m_nGaussSize);
    o.insert(QStringLiteral("enhance"), m_strEnhance);
    o.insert(QStringLiteral("enhanceMask"), m_nEnhanceMask);
    o.insert(QStringLiteral("enhanceFactor"), m_dEnhanceFactor);
    o.insert(QStringLiteral("morph"), m_strMorph);
    o.insert(QStringLiteral("morphMask"), m_nMorphMask);
    o.insert(QStringLiteral("grayMap"), m_strGrayMap);   // 20261021 ZJH Q16c-P4 ⑥
    o.insert(QStringLiteral("gain"), m_dGain);
    o.insert(QStringLiteral("offset"), m_dOffset);
    o.insert(QStringLiteral("rangeSource"), m_strRangeSource);
    o.insert(QStringLiteral("rangeRoi"), QJsonObject{{"r1", m_dRangeR1}, {"c1", m_dRangeC1}, {"r2", m_dRangeR2}, {"c2", m_dRangeC2}});
    o.insert(QStringLiteral("rangeMin"), m_dRangeMin);
    o.insert(QStringLiteral("rangeMax"), m_dRangeMax);
    o.insert(QStringLiteral("rangeExpand"), m_dRangeExpand);
}

void PreprocessParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
