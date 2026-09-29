// 20260918 ZJH P3 边缘图：见 EdgeImageParams.h 头注
#include "EdgeImageParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <initializer_list>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
abi::ParamSpec dbl(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup,
                   double dDef, double dMin, double dMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Double, dDef);
    s.varMin = dMin; s.varMax = dMax; s.strTip = QString::fromUtf8(szTip);
    return s;
}
// 20260918 ZJH 只在某一种方式下显示：sobel 与 canny 的参数毫不相干，全摆出来等于逼用户猜哪几个是活的
abi::ParamSpec whenMethod(abi::ParamSpec s, std::initializer_list<const char*> lstMethods) {
    s.strDependKey = QStringLiteral("method");
    for (const char* sz : lstMethods) s.lstShowWhen << QString::fromUtf8(sz);
    return s;
}
}   // namespace

const QVector<abi::ParamSpec>& EdgeImageParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // ---- 输入 ----
        abi::ParamSpec from = spec("imageFrom", "输入图", T::Field, "输入", P::Text, QStringLiteral("图像源.image"));
        from.strTip = QStringLiteral("要提边缘的图的结果键。连线时会自动绑到上游（09-18 起）");
        v.push_back(from);
        // ---- 提取 ----
        abi::ParamSpec method = spec("method", "提取方式", T::Field, "提取", P::Enum, QStringLiteral("sobel"));
        method.lstEnumText = {QStringLiteral("Sobel（幅值图，快）"), QStringLiteral("Canny（细化边缘，准）")};
        method.lstEnumValue = {QStringLiteral("sobel"), QStringLiteral("canny")};
        method.strTip = QStringLiteral("Sobel：一次卷积就出幅值图，边越陡越亮，光照稳定时首选；"
                                       "Canny：平滑 + 非极大值抑制 + 滞后阈值，边被压成一像素宽的干净线，"
                                       "慢几倍但接斑点/划痕时省掉一堆后处理");
        v.push_back(method);
        // Sobel 档
        abi::ParamSpec size = spec("filterSize", "Sobel 窗口", T::Field, "提取", P::Int, 3);
        size.varMin = 3; size.varMax = 13;
        size.strTip = QStringLiteral("必须是奇数（3/5/7…），会自动取到最近的合法值。"
                                     "窗口越大对噪声越不敏感，但细节边会被抹平");
        v.push_back(whenMethod(size, {"sobel"}));
        // Canny 档
        v.push_back(whenMethod(dbl("smooth", "Canny 平滑度", T::Field, "提取", 1.0, 0.2, 50.0,
                                   "高斯平滑的 sigma。噪点多就往大调（1.5~3），会同时抹掉细边；"
                                   "要保住细节就往小调"), {"canny"}));
        // 20260918 ZJH 下限取 1 不取 0：HALCON 对 edges_image 有一条硬性限制 **Low ≠ 0**
        // （0 会被当成"不做阈值"的哨兵与真正的 0 混淆）。validateParams 是钳位，所以填 0 会被夹到 1
        v.push_back(whenMethod(dbl("lowThreshold", "Canny 低阈", T::Field, "提取", 20.0, 1.0, 255.0,
                                   "滞后阈值的下限：幅值低于它的一律不是边。"
                                   "低阈与高阈之间的像素**只有连着高阈边**才被接上去，断头的边就是靠这个接起来的"),
                               {"canny"}));
        v.push_back(whenMethod(dbl("highThreshold", "Canny 高阈", T::Field, "提取", 40.0, 1.0, 255.0,
                                   "滞后阈值的上限：幅值高于它的一定是边。常取低阈的 2~3 倍"), {"canny"}));
        // ---- 输出 ----
        // 20260918 ZJH 边缘阈值与 canny 的低/高阈是**两件事**：前者只管"多亮才算一个边缘像素"（读数与
        // 二值输出用），后者是 canny 内部怎么连边。混成一个参数的话，调读数会连带改掉边的形状，越调越乱
        v.push_back(dbl("edgeThreshold", "边缘阈值", T::Field, "输出", 30.0, 0.0, 255.0,
                        "幅值达到它才算一个边缘像素。只影响下面的边缘点数/占比读数与二值输出，"
                        "不影响 Canny 内部怎么连边"));
        abi::ParamSpec bin = spec("binaryOut", "输出二值边缘图", T::Field, "输出", P::Bool, false);
        bin.strTip = QStringLiteral("关：输出灰度幅值图（边越陡越亮），适合人眼看与形状匹配；"
                                    "开：输出 0/255 的二值边缘图，适合直接接斑点数团、接划痕找线");
        v.push_back(bin);
        // ---- 判定 ----
        // 20260918 ZJH 边缘占比是本节点最省事的用法：干净表面它是个很小的常数，
        // 花了/锈了/印歪了都会把它顶上去。不用画 ROI、不用训模型，一条上限就判完
        v.push_back(dbl("ratioMin", "边缘占比下限", T::Judge, "判定", -1.0e9, -1.0e9, 1.0e9,
                        "边缘点数 ÷ 图幅。干净表面是个很小的常数，划伤/锈蚀/印歪都会把它顶上去——"
                        "不用画 ROI 也不用训模型，一条限值就判完"));
        v.push_back(dbl("ratioMax", "边缘占比上限", T::Judge, "判定", 1.0e9, -1.0e9, 1.0e9));
        // ---- 专家 ----
        abi::ParamSpec filt = spec("sobelFilter", "Sobel 合成方式", T::Expert, "专家", P::Enum,
                                   QStringLiteral("sum_abs"));
        filt.lstEnumText = {QStringLiteral("绝对值之和（快）"), QStringLiteral("平方和开方（准）")};
        filt.lstEnumValue = {QStringLiteral("sum_abs"), QStringLiteral("sum_sqrt")};
        filt.strTip = QStringLiteral("横竖两个方向的梯度怎么合成一个幅值。绝对值之和快约一倍，"
                                     "但对 45° 方向的边会高估约 40%；要各方向一视同仁就选平方和开方");
        v.push_back(whenMethod(filt, {"sobel"}));
        return v;
    }();
    return s_vecSpecs;
}

bool EdgeImageParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "EdgeImage")) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strMethod = c.value(QStringLiteral("method")).toString();
    m_strSobelFilter = c.value(QStringLiteral("sobelFilter")).toString();
    m_nFilterSize = c.value(QStringLiteral("filterSize")).toInt();
    m_dSmooth = c.value(QStringLiteral("smooth")).toDouble();
    m_dLowThreshold = c.value(QStringLiteral("lowThreshold")).toDouble();
    m_dHighThreshold = c.value(QStringLiteral("highThreshold")).toDouble();
    m_dEdgeThreshold = c.value(QStringLiteral("edgeThreshold")).toDouble();
    m_bBinaryOut = c.value(QStringLiteral("binaryOut")).toBool();
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();
    // 20260918 ZJH 跨键校验：HALCON 对 edges_image 明写 **High ≥ Low**，写反了它直接抛异常。
    // 与其把那句英文异常甩给现场，不如在参数这一关用中文说清是哪两个数写反了
    if (m_strMethod == QLatin1String("canny") && m_dLowThreshold > m_dHighThreshold) {
        if (pErr) *pErr = QCoreApplication::translate("EdgeImageParams", "Canny 低阈（%1）不能高于高阈（%2）：滞后阈值要求高阈在上，"
                                         "否则接不上断头的边")
                              .arg(m_dLowThreshold).arg(m_dHighThreshold);
        return false;
    }
    return true;
}

void EdgeImageParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("method"), m_strMethod);
    o.insert(QStringLiteral("sobelFilter"), m_strSobelFilter);
    o.insert(QStringLiteral("filterSize"), m_nFilterSize);
    o.insert(QStringLiteral("smooth"), m_dSmooth);
    o.insert(QStringLiteral("lowThreshold"), m_dLowThreshold);
    o.insert(QStringLiteral("highThreshold"), m_dHighThreshold);
    o.insert(QStringLiteral("edgeThreshold"), m_dEdgeThreshold);
    o.insert(QStringLiteral("binaryOut"), m_bBinaryOut);
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);
}

void EdgeImageParams::fromJson(const QJsonObject& o) {
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strMethod = o.value(QStringLiteral("method")).toString(QStringLiteral("sobel"));
    m_strSobelFilter = o.value(QStringLiteral("sobelFilter")).toString(QStringLiteral("sum_abs"));
    m_nFilterSize = o.value(QStringLiteral("filterSize")).toInt(3);
    m_dSmooth = o.value(QStringLiteral("smooth")).toDouble(1.0);
    m_dLowThreshold = o.value(QStringLiteral("lowThreshold")).toDouble(20.0);
    m_dHighThreshold = o.value(QStringLiteral("highThreshold")).toDouble(40.0);
    m_dEdgeThreshold = o.value(QStringLiteral("edgeThreshold")).toDouble(30.0);
    m_bBinaryOut = o.value(QStringLiteral("binaryOut")).toBool(false);
    m_dRatioMin = o.value(QStringLiteral("ratioMin")).toDouble(-1.0e9);
    m_dRatioMax = o.value(QStringLiteral("ratioMax")).toDouble(1.0e9);
}

}   // namespace quartz::tools
