// 20260918 ZJH P3 图像运算：见 ImageMathParams.h 头注
#include "ImageMathParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
abi::ParamSpec dbl(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup,
                   double dDef, double dMin, double dMax, const char* szTip = "") {
    abi::ParamSpec s = spec(szKey, szLabel, tier, szGroup, abi::ParamType::Double, dDef);
    s.varMin = dMin; s.varMax = dMax; s.strTip = QString::fromUtf8(szTip);
    return s;
}
}   // namespace

const QVector<abi::ParamSpec>& ImageMathParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // ---- 现场 / 输入 ----
        // 20260918 ZJH 两张图都是现场档：本节点存在的理由就是"把哪两张放在一起算"，
        // 把它们藏进专家档等于把这个节点最该问的问题藏起来。第二张图没有缺省值——
        // 猜一个（比如「图像源.image」）会让用户在毫不知情的情况下把一张图和它自己相减，结果恒为全黑
        abi::ParamSpec a = spec("imageFrom", "图像 A", T::Field, "输入", P::Text, QStringLiteral("图像源.image"));
        a.strTip = QStringLiteral("第一张图的结果键。连线时会自动绑到上游（09-18 起）");
        v.push_back(a);
        abi::ParamSpec b = spec("imageFromB", "图像 B", T::Field, "输入", P::Text, QString());
        b.strTip = QStringLiteral("第二张图的结果键，如「存图.image」或另一个采集节点的输出。"
                                  "**必须填**——两张图是本节点的全部前提；两张图还必须同尺寸");
        v.push_back(b);
        // ---- 现场 / 运算 ----
        abi::ParamSpec op = spec("op", "运算", T::Field, "运算", P::Enum, QStringLiteral("absdiff"));
        op.lstEnumText = {QStringLiteral("绝对值差 |A−B|"), QStringLiteral("相减 A−B"), QStringLiteral("相加 A+B"),
                          QStringLiteral("相乘 A×B"), QStringLiteral("加权融合")};
        op.lstEnumValue = {QStringLiteral("absdiff"), QStringLiteral("sub"), QStringLiteral("add"),
                           QStringLiteral("mult"), QStringLiteral("weighted")};
        op.strTip = QStringLiteral("绝对值差：有无/异物比对最常用（不在乎谁亮谁暗）；相减：只要 A 比 B 亮的那部分；"
                                   "相加：多次曝光累加提亮；相乘：拿二值图当掩模只留一块区域；加权融合：按权重调和两张");
        v.push_back(op);
        abi::ParamSpec wa = dbl("weightA", "A 权重", T::Field, "运算", 0.5, 0.0, 10.0,
                                "加权融合：结果 = A×权重A + B×权重B + 偏移");
        wa.strDependKey = QStringLiteral("op"); wa.lstShowWhen = {QStringLiteral("weighted")};
        v.push_back(wa);
        abi::ParamSpec wb = dbl("weightB", "B 权重", T::Field, "运算", 0.5, 0.0, 10.0);
        wb.strDependKey = QStringLiteral("op"); wb.lstShowWhen = {QStringLiteral("weighted")};
        v.push_back(wb);
        abi::ParamSpec off = dbl("offset", "偏移", T::Field, "运算", 0.0, -255.0, 255.0,
                                 "加权融合后再加的常数：两张都偏暗时把整体抬起来");
        off.strDependKey = QStringLiteral("op"); off.lstShowWhen = {QStringLiteral("weighted")};
        v.push_back(off);
        // ---- 判定 ----
        // 20260918 ZJH 判结果图的**灰度均值**：绝对值差之后，均值就是"两张图差多少"的一个标量总结。
        // 有无检测里"没放件"与"放了件"的差值均值相差一个数量级，一条上限就判完了
        v.push_back(dbl("meanMin", "结果均值下限", T::Judge, "判定", -1e9, -1e9, 1e9,
                        "结果图的灰度均值。绝对值差之后它就是「两张图差多少」的标量总结——"
                        "有无检测里放件与不放件常差一个数量级，一条限值就判完"));
        v.push_back(dbl("meanMax", "结果均值上限", T::Judge, "判定", 1e9, -1e9, 1e9));
        return v;
    }();
    return s_vecSpecs;
}

bool ImageMathParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "ImageMath")) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strImageFromB = c.value(QStringLiteral("imageFromB")).toString();
    m_strOp = c.value(QStringLiteral("op")).toString();
    m_dWeightA = c.value(QStringLiteral("weightA")).toDouble();
    m_dWeightB = c.value(QStringLiteral("weightB")).toDouble();
    m_dOffset = c.value(QStringLiteral("offset")).toDouble();
    m_dMeanMin = c.value(QStringLiteral("meanMin")).toDouble();
    m_dMeanMax = c.value(QStringLiteral("meanMax")).toDouble();
    // 20260918 ZJH 跨键校验：两张图指向同一个键时，绝对值差恒为全黑、相减恒为 0——"跑得通但结果恒定"
    // 是最难查的一类配置错（用户会以为是相机或光源的问题）。当场拒绝，把话说明白
    if (!m_strImageFromB.isEmpty() && m_strImageFrom == m_strImageFromB) {
        if (pErr) *pErr = QCoreApplication::translate("ImageMathParams", "图像 A 与 图像 B 指向同一个键（%1）：结果恒定，没有意义").arg(m_strImageFrom);
        return false;
    }
    return true;
}

void ImageMathParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("imageFromB"), m_strImageFromB);
    o.insert(QStringLiteral("op"), m_strOp);
    o.insert(QStringLiteral("weightA"), m_dWeightA);
    o.insert(QStringLiteral("weightB"), m_dWeightB);
    o.insert(QStringLiteral("offset"), m_dOffset);
    o.insert(QStringLiteral("meanMin"), m_dMeanMin);
    o.insert(QStringLiteral("meanMax"), m_dMeanMax);
}

void ImageMathParams::fromJson(const QJsonObject& o) {
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strImageFromB = o.value(QStringLiteral("imageFromB")).toString();
    m_strOp = o.value(QStringLiteral("op")).toString(QStringLiteral("absdiff"));
    m_dWeightA = o.value(QStringLiteral("weightA")).toDouble(0.5);
    m_dWeightB = o.value(QStringLiteral("weightB")).toDouble(0.5);
    m_dOffset = o.value(QStringLiteral("offset")).toDouble(0.0);
    m_dMeanMin = o.value(QStringLiteral("meanMin")).toDouble(-1e9);
    m_dMeanMax = o.value(QStringLiteral("meanMax")).toDouble(1e9);
}

}   // namespace quartz::tools
