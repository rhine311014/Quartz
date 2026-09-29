#include "SurfaceTextureParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
const QVector<abi::ParamSpec>& SurfaceTextureParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // ---- ① 增强档位 ----
        abi::ParamSpec mode = spec("mode", "增强方式", T::Field, "增强", P::Enum, QStringLiteral("fftLowpass"));
        mode.lstEnumValue = {QStringLiteral("off"), QStringLiteral("fftLowpass"), QStringLiteral("fftDoG"), QStringLiteral("fftSin"),
                             QStringLiteral("laws"), QStringLiteral("tophat"), QStringLiteral("bothat")};
        mode.lstEnumText = {QStringLiteral("关（只量特征）"), QStringLiteral("频域高斯低通"), QStringLiteral("频域高斯差分带通"),
                            QStringLiteral("频域正弦带通"), QStringLiteral("Laws 纹理滤波"), QStringLiteral("灰度顶帽"), QStringLiteral("灰度底帽")};
        mode.strTip = QStringLiteral("都是为了把背景压掉、让缺陷凸出来，各治一种背景：\n"
                                     "**高斯低通**——压细噪点，留划痕/破洞这类大一点的突变（书 16.2/16.3）；\n"
                                     "**高斯差分带通**——同时压掉细噪点**和**渐变照明，只留中间那一段尺度（书 16.5 污染区域）；\n"
                                     "**正弦带通**——专治**周期纹理**（网纹布、点阵、丝网），把那一个频率抠掉（书 16.4）；\n"
                                     "**Laws**——按方向找纹理异常（折痕、跳线）（书 7.4）；\n"
                                     "**顶帽**——只留比结构元**小**的亮东西（毛刺、亮点），**底帽**留暗的（书 8.3）");
        v.push_back(mode);
        abi::ParamSpec fs = spec("fftSigma", "低通 σ", T::Field, "增强", P::Double, 3.0);
        fs.varMin = 0.5; fs.varMax = 100.0; fs.nDecimals = 1; fs.strSuffix = QStringLiteral("px");
        fs.strDependKey = QStringLiteral("mode"); fs.lstShowWhen = {QStringLiteral("fftLowpass"), QStringLiteral("fftDoG")};
        fs.strTip = QStringLiteral("空域尺度：比它小的细节被压掉。差分带通里它是**窄**的那个高斯（书 16.5 用 3）");
        v.push_back(fs);
        abi::ParamSpec fsh = spec("fftSigmaHigh", "带通 σ 大", T::Field, "增强", P::Double, 30.0);
        fsh.varMin = 1.0; fsh.varMax = 500.0; fsh.nDecimals = 1; fsh.strSuffix = QStringLiteral("px");
        fsh.strDependKey = QStringLiteral("mode"); fsh.lstShowWhen = {QStringLiteral("fftDoG")};
        fsh.strTip = QStringLiteral("差分带通里**宽**的那个高斯（书 16.5 用 30）：比它大的东西（渐变照明、整体明暗）被压掉。"
                                    "**必须大于低通 σ**，否则带通是空的");
        v.push_back(fsh);
        abi::ParamSpec sf = spec("sinFrequency", "正弦带通频率", T::Field, "增强", P::Double, 0.2);
        sf.varMin = 0.01; sf.varMax = 1.0; sf.nDecimals = 3;
        sf.strDependKey = QStringLiteral("mode"); sf.lstShowWhen = {QStringLiteral("fftSin")};
        sf.strTip = QStringLiteral("带通峰值的位置，0–1 之间（1 = 奈奎斯特）。**留下的是这一档尺度的东西**：把它对准**缺陷**的尺度，"
                                   "比缺陷细得多的周期纹理（网纹、点阵）就被压掉了，比缺陷大得多的照明渐变也一并压掉。"
                                   "书 16.4 用 0.2。调时看输出图：纹理消失而缺陷还在就对了");
        v.push_back(sf);
        abi::ParamSpec lf = spec("lawsFilter", "Laws 滤波器", T::Field, "增强", P::Enum, QStringLiteral("el"));
        lf.lstEnumValue = {QStringLiteral("ll"), QStringLiteral("le"), QStringLiteral("ls"), QStringLiteral("lr"),
                           QStringLiteral("el"), QStringLiteral("ee"), QStringLiteral("es"), QStringLiteral("er"),
                           QStringLiteral("sl"), QStringLiteral("se"), QStringLiteral("ss"), QStringLiteral("sr"),
                           QStringLiteral("rl"), QStringLiteral("re"), QStringLiteral("rs"), QStringLiteral("rr")};
        lf.lstEnumText = lf.lstEnumValue.isEmpty() ? QStringList{} : QStringList{
            QStringLiteral("ll"), QStringLiteral("le"), QStringLiteral("ls"), QStringLiteral("lr"),
            QStringLiteral("el"), QStringLiteral("ee"), QStringLiteral("es"), QStringLiteral("er"),
            QStringLiteral("sl"), QStringLiteral("se"), QStringLiteral("ss"), QStringLiteral("sr"),
            QStringLiteral("rl"), QStringLiteral("re"), QStringLiteral("rs"), QStringLiteral("rr")};
        lf.strDependKey = QStringLiteral("mode"); lf.lstShowWhen = {QStringLiteral("laws")};
        lf.strTip = QStringLiteral("两个字母 = 行方向 × 列方向的核：l 平滑(level)、e 边缘(edge)、s 斑点(spot)、r 波纹(ripple)。"
                                   "书 7.4.2 用 **ls**（行平滑、列找斑）抓竖直方向的折痕，16.4 用 **el**。找横向缺陷就把两个字母换过来");
        v.push_back(lf);
        abi::ParamSpec lsh = spec("lawsShift", "Laws 位移", T::Expert, "增强", P::Int, 2);
        lsh.varMin = 0; lsh.varMax = 10;
        lsh.strDependKey = QStringLiteral("mode"); lsh.lstShowWhen = {QStringLiteral("laws")};
        lsh.strTip = QStringLiteral("输出右移的位数（除以 2^n），防止响应溢出 byte。核越大位移要越大");
        v.push_back(lsh);
        abi::ParamSpec lsz = spec("lawsSize", "Laws 核尺寸", T::Expert, "增强", P::Enum, 5);
        lsz.lstEnumValue = {3, 5, 7}; lsz.lstEnumText = {QStringLiteral("3"), QStringLiteral("5"), QStringLiteral("7")};
        lsz.strDependKey = QStringLiteral("mode"); lsz.lstShowWhen = {QStringLiteral("laws")};
        v.push_back(lsz);
        abi::ParamSpec se = spec("seSize", "结构元直径", T::Field, "增强", P::Int, 15);
        se.varMin = 3; se.varMax = 201; se.bOddOnly = true; se.strSuffix = QStringLiteral("px");
        se.strDependKey = QStringLiteral("mode"); se.lstShowWhen = {QStringLiteral("tophat"), QStringLiteral("bothat")};
        se.strTip = QStringLiteral("圆盘结构元。**比它小的**亮（顶帽）/暗（底帽）细节被留下，比它大的被当背景去掉——"
                                   "取「要找的缺陷最大尺寸」再放大一点");
        v.push_back(se);
        abi::ParamSpec ps = spec("postScale", "输出拉满量程", T::Field, "增强", P::Bool, true);
        ps.strTip = QStringLiteral("频域滤波与 Laws 的原始输出是有正有负的实数，得压回 0–255 才能给下游。"
                                   "**开**：按本帧极值拉满（对比最强，但阈值随帧漂）；"
                                   "**关**：带通类以 128 为零点、低通/顶帽保持原灰度（阈值稳定，对比弱）。下游用固定阈值时关");
        v.push_back(ps);
        // ---- ② 纹理特征的 ROI ----
        abi::ParamSpec shape = spec("shape", "特征区域形状", T::Field, "纹理特征", P::Enum, QStringLiteral("rect1"));
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        shape.strTip = QStringLiteral("共生矩阵四特征在这个区域里算（算的是**增强后**的图，mode 关时就是原图）");
        v.push_back(shape);
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "纹理特征", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "纹理特征", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "纹理特征", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);
        abi::ParamSpec ld = spec("coocLdGray", "灰度级数", T::Expert, "纹理特征", P::Int, 6);
        ld.varMin = 1; ld.varMax = 8;
        ld.strTip = QStringLiteral("共生矩阵把 256 级灰度量化成 2^n 级再统计（书 9.3.2：缺省 6）。级数越多越细也越慢");
        v.push_back(ld);
        abi::ParamSpec cd = spec("coocDirection", "邻接方向", T::Expert, "纹理特征", P::Enum, QStringLiteral("mean"));
        cd.lstEnumValue = {QStringLiteral("mean"), QStringLiteral("0"), QStringLiteral("45"), QStringLiteral("90"), QStringLiteral("135")};
        cd.lstEnumText = {QStringLiteral("四向平均"), QStringLiteral("0°"), QStringLiteral("45°"), QStringLiteral("90°"), QStringLiteral("135°")};
        cd.strTip = QStringLiteral("相邻像素对取哪个方向。缺省四向平均，方向性纹理（拉丝、织物）可指定一个方向看差异");
        v.push_back(cd);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // ---- ③ 判定：四个特征各一条，哨兵纪律（缺省 ∓1e9 且 varMin/varMax 等于哨兵） ----
        auto judge = [](const char* szKey, const char* szLabel, double dDef, const char* szTip) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 4; s.strTip = QString::fromUtf8(szTip);
            return s;
        };
        v.push_back(judge("energyMin", "能量下限", -1e9, "越平的表面能量越高（书表 9.1：平区 0.184，花区 0.013）。判「表面必须均匀」用它"));
        v.push_back(judge("correlationMin", "相关性下限", -1e9, "行/列方向纹理的相似程度。周期纹理断了、有折痕时会掉"));
        v.push_back(judge("homogeneityMin", "均匀性下限", -1e9, "局部变化越小越高"));
        v.push_back(judge("contrastMax", "对比度上限", 1e9, "灰度反差；花、有刮伤、有颗粒时会升（书表 9.1：花区 11.06，平区 0.59）"));
        return v;
    }();
    return s_vecSpecs;
}

bool SurfaceTextureParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "SurfaceTexture")) return false;
    // 20260916 ZJH 跨键校验在写成员之前（拒绝 = 一个字都没改）。只写跨键：单键越界已由 validate 钳位
    const double dSigma = c.value(QStringLiteral("fftSigma")).toDouble();
    const double dSigmaHigh = c.value(QStringLiteral("fftSigmaHigh")).toDouble();
    if (c.value(QStringLiteral("mode")).toString() == QLatin1String("fftDoG") && dSigmaHigh <= dSigma) {
        if (pErr) *pErr = QCoreApplication::translate("SurfaceTextureParams", "高斯差分带通要求「带通 σ 大」(%1) 大于「低通 σ」(%2)，否则通带是空的，输出全零")
                              .arg(dSigmaHigh, 0, 'f', 1).arg(dSigma, 0, 'f', 1);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strMode = c.value(QStringLiteral("mode")).toString();
    m_dFftSigma = dSigma;
    m_dFftSigmaHigh = dSigmaHigh;
    m_dSinFrequency = c.value(QStringLiteral("sinFrequency")).toDouble();
    m_strLawsFilter = c.value(QStringLiteral("lawsFilter")).toString();
    m_nLawsShift = c.value(QStringLiteral("lawsShift")).toInt();
    m_nLawsSize = c.value(QStringLiteral("lawsSize")).toInt();
    m_nSeSize = c.value(QStringLiteral("seSize")).toInt();
    m_bPostScale = c.value(QStringLiteral("postScale")).toBool();
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    // 三组 ROI 无条件全读（切形状不冲掉另一形状调好的框，BlobParams 同一裁定）
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();
    m_nCoocLdGray = c.value(QStringLiteral("coocLdGray")).toInt();
    m_strCoocDirection = c.value(QStringLiteral("coocDirection")).toString();
    m_dEnergyMin = c.value(QStringLiteral("energyMin")).toDouble();
    m_dCorrelationMin = c.value(QStringLiteral("correlationMin")).toDouble();
    m_dHomogeneityMin = c.value(QStringLiteral("homogeneityMin")).toDouble();
    m_dContrastMax = c.value(QStringLiteral("contrastMax")).toDouble();
    return true;
}

void SurfaceTextureParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("mode"), m_strMode);
    o.insert(QStringLiteral("fftSigma"), m_dFftSigma);
    o.insert(QStringLiteral("fftSigmaHigh"), m_dFftSigmaHigh);
    o.insert(QStringLiteral("sinFrequency"), m_dSinFrequency);
    o.insert(QStringLiteral("lawsFilter"), m_strLawsFilter);
    o.insert(QStringLiteral("lawsShift"), m_nLawsShift);
    o.insert(QStringLiteral("lawsSize"), m_nLawsSize);
    o.insert(QStringLiteral("seSize"), m_nSeSize);
    o.insert(QStringLiteral("postScale"), m_bPostScale);
    o.insert(QStringLiteral("shape"), m_roi.strShape);
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("coocLdGray"), m_nCoocLdGray);
    o.insert(QStringLiteral("coocDirection"), m_strCoocDirection);
    o.insert(QStringLiteral("energyMin"), m_dEnergyMin);
    o.insert(QStringLiteral("correlationMin"), m_dCorrelationMin);
    o.insert(QStringLiteral("homogeneityMin"), m_dHomogeneityMin);
    o.insert(QStringLiteral("contrastMax"), m_dContrastMax);
}

void SurfaceTextureParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
