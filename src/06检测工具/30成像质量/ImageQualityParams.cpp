#include "ImageQualityParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec()/field() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
const QVector<abi::ParamSpec>& ImageQualityParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        shape.strTip = QStringLiteral("**必须把 ROI 罩在被测面上，不要用整幅**。画面里常有大片黑底或治具，"
                                      "整幅统计会被它们主导——一半画面是黑的时候，均值、对比度、削顶占比全都没有意义");
        v.push_back(shape);
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);

        // 20260913 ZJH 削顶/压黑电平。**缺省 250 不是 255** —— 见 ImageQualityParams.h 的成员注释
        abi::ParamSpec hi = spec("highLevel", "削顶电平", T::Field, "曝光", P::Int, 250);
        hi.varMin = 1; hi.varMax = 255;
        hi.strTip = QStringLiteral("灰度 ≥ 它就算被削顶。**缺省 250 不是 255**：很多相机的实际天花板低于 255，"
                                   "照 255 判会得到「零削顶」的假结论。设置前先看一眼直方图最右端堆在哪一格，"
                                   "就填那一格减 2");
        v.push_back(hi);
        abi::ParamSpec lo = spec("lowLevel", "压黑电平", T::Field, "曝光", P::Int, 5);
        lo.varMin = 0; lo.varMax = 254;
        lo.strTip = QStringLiteral("灰度 ≤ 它就算被压黑。暗部一旦压到底，后面再怎么拉伸也只是放大量化台阶");
        v.push_back(lo);

        abi::ParamSpec sm = spec("sharpMetric", "清晰度算法", T::Expert, "清晰度", P::Enum, QStringLiteral("tenengrad"));
        sm.lstEnumText = {QStringLiteral("梯度能量"), QStringLiteral("灰度方差")};
        sm.lstEnumValue = {QStringLiteral("tenengrad"), QStringLiteral("variance")};
        sm.strTip = QStringLiteral("梯度能量（Tenengrad）对边缘敏感，适合有明确边或纹理的面；"
                                   "灰度方差更稳但也会把「件本身花」算成清晰。两者都已对亮度归一");
        v.push_back(sm);
        abi::ParamSpec cp = spec("contrastPercent", "对比度百分位", T::Expert, "清晰度", P::Double, 5.0);
        cp.varMin = 0.0; cp.varMax = 49.0; cp.nDecimals = 1;
        cp.strTip = QStringLiteral("对比度 = (高百分位 − 低百分位) ÷ 均值。取 5 而不是 0，"
                                   "是为了不让几个坏点或一粒反光决定整幅的对比度读数");
        v.push_back(cp);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        auto judge = [](const char* szKey, const char* szLabel, const char* szUnit, double dDef, const char* szTip) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QString::fromUtf8(szUnit);   // 20260930 ZJH P6g 前置修复：按 UTF-8 转
            s.strTip = QString::fromUtf8(szTip);
            return s;
        };
        v.push_back(judge("clipHighMax", "削顶占比上限", "%", 1e9,
                          "曝光或增益过头。削掉的像素**回不来**——任何锐化、反卷积在那片压平的台地上"
                          "只会造出假边缘，下游还会当真去测。这一条超了要去调光，不要去调算法"));
        v.push_back(judge("clipLowMax", "压黑占比上限", "%", 1e9,
                          "打光不足或被测面太暗。与削顶是同一枚硬币的两面"));
        v.push_back(judge("sharpnessMin", "清晰度下限", "", -1e9,
                          "真·离焦。**读数已对亮度归一**，所以阈值不会跟着曝光漂；"
                          "示教时拿一件对好焦的正常件读一次，取它的六七成作下限"));
        v.push_back(judge("contrastMin", "对比度下限", "", -1e9,
                          "光路脏、镜头起雾、或者这一件本身反差就不够。它和清晰度不是一回事——"
                          "一幅低反差但边缘锐利的图，清晰度会被亮度归一救回来，对比度却仍然低"));
        return v;
    }();
    return s_vecSpecs;
}

bool ImageQualityParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "ImageQuality")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（拒绝 = 一个字都没改）。
    // 这里**只**写跨键约束：单键越界由 validate 静默钳位，写「越界就拒绝」永远不可达
    const int nHigh = c.value(QStringLiteral("highLevel")).toInt();
    const int nLow = c.value(QStringLiteral("lowLevel")).toInt();
    if (nLow >= nHigh) {
        if (pErr) *pErr = QCoreApplication::translate("ImageQualityParams", "压黑电平 %1 不小于削顶电平 %2：这样每个像素都会同时算进两边")
                              .arg(nLow).arg(nHigh);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    // 20260913 ZJH 三组 ROI 无条件全读，不按 shape 挑着读：只读当前形状那组的话，
    // 另外两组会停在默认值上，toJson() 再把默认值写回去，用户在别的形状里调好的框就被静默冲掉了
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();
    m_nHighLevel = nHigh;
    m_nLowLevel = nLow;
    m_strSharpMetric = c.value(QStringLiteral("sharpMetric")).toString();
    m_dContrastPercent = c.value(QStringLiteral("contrastPercent")).toDouble();
    m_dClipHighMax = c.value(QStringLiteral("clipHighMax")).toDouble();
    m_dClipLowMax = c.value(QStringLiteral("clipLowMax")).toDouble();
    m_dSharpnessMin = c.value(QStringLiteral("sharpnessMin")).toDouble();
    m_dContrastMin = c.value(QStringLiteral("contrastMin")).toDouble();
    return true;
}

void ImageQualityParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("shape"), m_roi.strShape);
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("highLevel"), m_nHighLevel);
    o.insert(QStringLiteral("lowLevel"), m_nLowLevel);
    o.insert(QStringLiteral("sharpMetric"), m_strSharpMetric);
    o.insert(QStringLiteral("contrastPercent"), m_dContrastPercent);
    o.insert(QStringLiteral("clipHighMax"), m_dClipHighMax);
    o.insert(QStringLiteral("clipLowMax"), m_dClipLowMax);
    o.insert(QStringLiteral("sharpnessMin"), m_dSharpnessMin);
    o.insert(QStringLiteral("contrastMin"), m_dContrastMin);
}

void ImageQualityParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
