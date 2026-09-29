// 20260918 ZJH P3 二值化：见 BinarizeParams.h 头注
#include "BinarizeParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QtGlobal>
#include <initializer_list>   // 20260918 ZJH whenMethod 的可变枚举值列表

namespace quartz::tools {
namespace {
abi::ParamSpec dbl(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup,
                   double dDef, double dMin, double dMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Double, dDef);
    s.varMin = dMin; s.varMax = dMax; s.strTip = QString::fromUtf8(szTip);
    return s;
}
// 20260918 ZJH 只在某一种阈值方式下显示的参数：与形状匹配的 scaleRange 同一套（strDependKey + lstShowWhen）。
// 摆一堆当前用不上的参数，比少几个参数更让人不知所措
abi::ParamSpec whenMethod(abi::ParamSpec s, std::initializer_list<const char*> lstMethods) {
    s.strDependKey = QStringLiteral("method");
    for (const char* sz : lstMethods) s.lstShowWhen << QString::fromUtf8(sz);
    return s;
}
}   // namespace

const QVector<abi::ParamSpec>& BinarizeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // ---- 现场 / 分割 ----
        abi::ParamSpec method = spec("method", "阈值方式", T::Field, "分割", P::Enum, QStringLiteral("fixed"));
        method.lstEnumText = {QStringLiteral("固定阈值"), QStringLiteral("大津法（自动）"),
                              QStringLiteral("动态阈值（与邻域比）"), QStringLiteral("灰度区间")};
        method.lstEnumValue = {QStringLiteral("fixed"), QStringLiteral("otsu"),
                               QStringLiteral("dynamic"), QStringLiteral("range")};
        method.strTip = QStringLiteral("固定：最快，光照稳定时首选；大津法：直方图双峰时自动取谷底，整体明暗变化能扛；"
                                       "动态：与局部均值比，照明不均/渐变背景用它；灰度区间：只要 [下限, 上限] 之间那一档");
        v.push_back(method);
        abi::ParamSpec polarity = spec("polarity", "前景极性", T::Field, "分割", P::Enum, QStringLiteral("light"));
        polarity.lstEnumText = {QStringLiteral("亮的是前景"), QStringLiteral("暗的是前景")};
        polarity.lstEnumValue = {QStringLiteral("light"), QStringLiteral("dark")};
        polarity.strTip = QStringLiteral("亮件暗底选「亮的是前景」，反之选暗。与斑点节点的同名参数一个口径");
        v.push_back(polarity);
        v.push_back(whenMethod(dbl("threshold", "阈值", T::Field, "分割", 128.0, 0.0, 255.0,
                                   "灰度高于（亮前景）或低于（暗前景）它的算前景"), {"fixed"}));
        v.push_back(whenMethod(dbl("grayMin", "灰度下限", T::Field, "分割", 0.0, 0.0, 255.0,
                                   "灰度区间方式：只有落在 [下限, 上限] 之间的像素算前景（极性对这一档不起作用）"), {"range"}));
        v.push_back(whenMethod(dbl("grayMax", "灰度上限", T::Field, "分割", 255.0, 0.0, 255.0), {"range"}));
        abi::ParamSpec mask = spec("maskSize", "邻域尺寸", T::Field, "分割", P::Int, 15);
        mask.varMin = 3; mask.varMax = 501; mask.bOddOnly = true;
        mask.strTip = QStringLiteral("动态阈值：与多大一片邻域的均值比。**要比缺陷大、比照明变化小**——"
                                     "取得太小，缺陷自己会把局部均值抬上去，反而检不出");
        v.push_back(whenMethod(mask, {"dynamic"}));
        // 20260929 ZJH 讲义精读 P2：下限由 0 提到 2。dyn_threshold 文档原文：Offset 取 −1～1「usually a very noisy region
        // is generated, requiring large storage」、「It is important not to set the parameter Offset to zero」，
        // 建议 5–40。0 与 1 在 150 MP 图上是一整片噪声区域、内存直接撑爆，不是「调得偏小」而是配错。
        // 引擎走 applyParams → validate：旧配方里的 0 / 1 会被钳到 2 并落 WARN（修正记录），不是静默改
        v.push_back(whenMethod(dbl("dynOffset", "与邻域最小差", T::Field, "分割", 15.0, 2.0, 255.0,
                                   "动态阈值：比邻域均值高（或低）这么多才算前景。**它就是噪声闸门**，"
                                   "取小了满屏麻点，取大了浅缺陷漏检。HALCON 文档建议 5–40；0 与 1 会生成满屏噪声区域、"
                                   "吃掉大量内存，所以下限是 2"), {"dynamic"}));
        // ---- 现场 / 形态学 ----
        v.push_back(dbl("openRadius", "开运算半径", T::Field, "形态学", 0.0, 0.0, 50.0,
                        "先腐蚀后膨胀：去掉比它小的孤立点。0 = 不做"));
        v.push_back(dbl("closeRadius", "闭运算半径", T::Field, "形态学", 0.0, 0.0, 50.0,
                        "先膨胀后腐蚀：填掉比它小的孔洞、连上细断口。0 = 不做"));
        // ---- 判定 ----
        v.push_back(dbl("ratioMin", "前景占比下限", T::Judge, "判定", -1e9, -1e9, 1e9,
                        "前景面积 ÷ 图幅面积，0–1。涂胶覆盖率、印刷有无这类「一个数判完」的场合就用它"));
        v.push_back(dbl("ratioMax", "前景占比上限", T::Judge, "判定", 1e9, -1e9, 1e9));
        // ---- 专家 ----
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;
    }();
    return s_vecSpecs;
}

bool BinarizeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "Binarize")) return false;
    // 20260918 ZJH 跨键校验（单键范围交给 varMin/varMax，见 memory「validate 是钳位不是拒绝」）：
    // 灰度区间的下限必须小于上限，否则前景恒为空——那是一种"跑得通但永远判 NG"的静默错，比报错难查得多
    m_dGrayMin = c.value(QStringLiteral("grayMin")).toDouble();
    m_dGrayMax = c.value(QStringLiteral("grayMax")).toDouble();
    if (c.value(QStringLiteral("method")).toString() == QLatin1String("range") && m_dGrayMin >= m_dGrayMax) {
        if (pErr) *pErr = QStringLiteral("灰度区间：下限（%1）必须小于上限（%2），否则一个前景像素都取不到")
                              .arg(m_dGrayMin).arg(m_dGrayMax);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strMethod = c.value(QStringLiteral("method")).toString();
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_nMaskSize = c.value(QStringLiteral("maskSize")).toInt();
    m_dDynOffset = c.value(QStringLiteral("dynOffset")).toDouble();
    m_dOpenRadius = c.value(QStringLiteral("openRadius")).toDouble();
    m_dCloseRadius = c.value(QStringLiteral("closeRadius")).toDouble();
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();
    return true;
}

void BinarizeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("method"), m_strMethod);
    o.insert(QStringLiteral("polarity"), m_strPolarity);
    o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("grayMin"), m_dGrayMin);
    o.insert(QStringLiteral("grayMax"), m_dGrayMax);
    o.insert(QStringLiteral("maskSize"), m_nMaskSize);
    o.insert(QStringLiteral("dynOffset"), m_dDynOffset);
    o.insert(QStringLiteral("openRadius"), m_dOpenRadius);
    o.insert(QStringLiteral("closeRadius"), m_dCloseRadius);
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);
}

void BinarizeParams::fromJson(const QJsonObject& o) {
    // 20260918 ZJH 缺键一律回落到与 specs() 一致的缺省——老存档少一个键不该把参数读成 0
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strMethod = o.value(QStringLiteral("method")).toString(QStringLiteral("fixed"));
    m_strPolarity = o.value(QStringLiteral("polarity")).toString(QStringLiteral("light"));
    m_dThreshold = o.value(QStringLiteral("threshold")).toDouble(128.0);
    m_dGrayMin = o.value(QStringLiteral("grayMin")).toDouble(0.0);
    m_dGrayMax = o.value(QStringLiteral("grayMax")).toDouble(255.0);
    m_nMaskSize = o.value(QStringLiteral("maskSize")).toInt(15);
    m_dDynOffset = o.value(QStringLiteral("dynOffset")).toDouble(15.0);
    m_dOpenRadius = o.value(QStringLiteral("openRadius")).toDouble(0.0);
    m_dCloseRadius = o.value(QStringLiteral("closeRadius")).toDouble(0.0);
    m_dRatioMin = o.value(QStringLiteral("ratioMin")).toDouble(-1e9);
    m_dRatioMax = o.value(QStringLiteral("ratioMax")).toDouble(1e9);
}

}   // namespace quartz::tools
