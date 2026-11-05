// 20260918 ZJH P3 图像运算：见 ImageMathParams.h 头注
#include "ImageMathParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& ImageMathParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表
        // ---- 现场 / 输入 ----
        // 20260918 ZJH 两张图都是现场档：本节点存在的理由就是"把哪两张放在一起算"，
        // 把它们藏进专家档等于把这个节点最该问的问题藏起来。第二张图没有缺省值——
        // 猜一个（比如「图像源.image」）会让用户在毫不知情的情况下把一张图和它自己相减，结果恒为全黑
        abi::ParamSpec a = spec("imageFrom", "图像 A", T::Field, "输入", P::Text, QStringLiteral("图像源.image"));
        a.strTip = QStringLiteral("第一张图的结果键。连线时会自动绑到上游（09-18 起）");  // 20261031 ZJH 提示：连线时自动绑到上游
        v.push_back(a);  // 20261031 ZJH 图像 A 登记进规格表
        // 20261031 ZJH 图像 B：没有缺省值，必须由用户指定
        abi::ParamSpec b = spec("imageFromB", "图像 B", T::Field, "输入", P::Text, QString());
        // 20261031 ZJH 提示：必须填，两张图还要同尺寸
        b.strTip = QStringLiteral("第二张图的结果键，如「存图.image」或另一个采集节点的输出。"
                                  "**必须填**——两张图是本节点的全部前提；两张图还必须同尺寸");
        v.push_back(b);  // 20261031 ZJH 图像 B 登记进规格表
        // ---- 现场 / 运算 ----
        abi::ParamSpec op = spec("op", "运算", T::Field, "运算", P::Enum, QStringLiteral("absdiff"));
        // 20261031 ZJH 下拉框显示名，与下面的取值一一对应
        op.lstEnumText = {QStringLiteral("绝对值差 |A−B|"), QStringLiteral("相减 A−B"), QStringLiteral("相加 A+B"),
                          QStringLiteral("相乘 A×B"), QStringLiteral("加权融合")};
        // 20261031 ZJH 五种取值：绝对值差 / 相减 / 相加 / 相乘 / 加权融合
        op.lstEnumValue = {QStringLiteral("absdiff"), QStringLiteral("sub"), QStringLiteral("add"),
                           QStringLiteral("mult"), QStringLiteral("weighted")};
        // 20261031 ZJH 悬停提示：五种运算各自的现场用途
        op.strTip = QStringLiteral("绝对值差：有无/异物比对最常用（不在乎谁亮谁暗）；相减：只要 A 比 B 亮的那部分；"
                                   "相加：多次曝光累加提亮；相乘：拿二值图当掩模只留一块区域；加权融合：按权重调和两张");
        v.push_back(op);  // 20261031 ZJH 运算登记进规格表
        // 20261031 ZJH A 权重：0..10，缺省 0.5
        abi::ParamSpec wa = dbl("weightA", "A 权重", T::Field, "运算", 0.5, 0.0, 10.0,
                                "加权融合：结果 = A×权重A + B×权重B + 偏移");
        // 20261031 ZJH 只在加权融合时显示
        wa.strDependKey = QStringLiteral("op"); wa.lstShowWhen = {QStringLiteral("weighted")};
        v.push_back(wa);  // 20261031 ZJH A 权重登记进规格表
        // 20261031 ZJH B 权重：0..10，缺省 0.5
        abi::ParamSpec wb = dbl("weightB", "B 权重", T::Field, "运算", 0.5, 0.0, 10.0);
        // 20261031 ZJH 只在加权融合时显示
        wb.strDependKey = QStringLiteral("op"); wb.lstShowWhen = {QStringLiteral("weighted")};
        v.push_back(wb);  // 20261031 ZJH B 权重登记进规格表
        // 20261031 ZJH 偏移：-255..255，缺省 0
        abi::ParamSpec off = dbl("offset", "偏移", T::Field, "运算", 0.0, -255.0, 255.0,
                                 "加权融合后再加的常数：两张都偏暗时把整体抬起来");
        // 20261031 ZJH 只在加权融合时显示
        off.strDependKey = QStringLiteral("op"); off.lstShowWhen = {QStringLiteral("weighted")};
        v.push_back(off);  // 20261031 ZJH 偏移登记进规格表
        // ---- 判定 ----
        // 20260918 ZJH 判结果图的**灰度均值**：绝对值差之后，均值就是"两张图差多少"的一个标量总结。
        // 有无检测里"没放件"与"放了件"的差值均值相差一个数量级，一条上限就判完了
        v.push_back(dbl("meanMin", "结果均值下限", T::Judge, "判定", -1e9, -1e9, 1e9,
                        "结果图的灰度均值。绝对值差之后它就是「两张图差多少」的标量总结——"
                        "有无检测里放件与不放件常差一个数量级，一条限值就判完"));
        // 20261031 ZJH 判定：结果均值上限，缺省 1e9 表示不限
        v.push_back(dbl("meanMax", "结果均值上限", T::Judge, "判定", 1e9, -1e9, 1e9));
        return v;  // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;  // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把宿主给的参数值集校验后写进成员，最后核两张图不能是同一个键
bool ImageMathParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位、补缺省
    if (!validateParams(specs(), c, pErr, "ImageMath")) return false;  // 20261031 ZJH 按规格校验，越界钳位落 WARN，被拒就返回失败
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 图像 A 的结果键
    m_strImageFromB = c.value(QStringLiteral("imageFromB")).toString();  // 20261031 ZJH 图像 B 的结果键
    m_strOp = c.value(QStringLiteral("op")).toString();                  // 20261031 ZJH 运算
    m_dWeightA = c.value(QStringLiteral("weightA")).toDouble();          // 20261031 ZJH A 权重
    m_dWeightB = c.value(QStringLiteral("weightB")).toDouble();          // 20261031 ZJH B 权重
    m_dOffset = c.value(QStringLiteral("offset")).toDouble();            // 20261031 ZJH 偏移
    m_dMeanMin = c.value(QStringLiteral("meanMin")).toDouble();          // 20261031 ZJH 判定：均值下限
    m_dMeanMax = c.value(QStringLiteral("meanMax")).toDouble();          // 20261031 ZJH 判定：均值上限
    // 20260918 ZJH 跨键校验：两张图指向同一个键时，绝对值差恒为全黑、相减恒为 0——"跑得通但结果恒定"
    // 是最难查的一类配置错（用户会以为是相机或光源的问题）。当场拒绝，把话说明白
    if (!m_strImageFromB.isEmpty() && m_strImageFrom == m_strImageFromB) {
        // 20261031 ZJH 说清两边指向的是哪个键
        if (pErr) *pErr = QCoreApplication::translate("ImageMathParams", "图像 A 与 图像 B 指向同一个键（%1）：结果恒定，没有意义").arg(m_strImageFrom);
        return false;  // 20261031 ZJH 拒绝（此时成员已经写过）
    }
    return true;       // 20261031 ZJH 通过
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void ImageMathParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 图像 A 的结果键
    o.insert(QStringLiteral("imageFromB"), m_strImageFromB);  // 20261031 ZJH 图像 B 的结果键
    o.insert(QStringLiteral("op"), m_strOp);                  // 20261031 ZJH 运算
    o.insert(QStringLiteral("weightA"), m_dWeightA);          // 20261031 ZJH A 权重
    o.insert(QStringLiteral("weightB"), m_dWeightB);          // 20261031 ZJH B 权重
    o.insert(QStringLiteral("offset"), m_dOffset);            // 20261031 ZJH 偏移
    o.insert(QStringLiteral("meanMin"), m_dMeanMin);          // 20261031 ZJH 判定：均值下限
    o.insert(QStringLiteral("meanMax"), m_dMeanMax);          // 20261031 ZJH 判定：均值上限
}

// 20261031 ZJH 从 JSON 读回参数：直接按键取值，缺键用缺省，不走校验
void ImageMathParams::fromJson(const QJsonObject& o) {
    // 20261031 ZJH 图像 A，缺省接图像源的输出图
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strImageFromB = o.value(QStringLiteral("imageFromB")).toString();  // 20261031 ZJH 图像 B，缺省空串
    m_strOp = o.value(QStringLiteral("op")).toString(QStringLiteral("absdiff"));  // 20261031 ZJH 运算，缺省绝对值差
    m_dWeightA = o.value(QStringLiteral("weightA")).toDouble(0.5);                // 20261031 ZJH A 权重，缺省 0.5
    m_dWeightB = o.value(QStringLiteral("weightB")).toDouble(0.5);                // 20261031 ZJH B 权重，缺省 0.5
    m_dOffset = o.value(QStringLiteral("offset")).toDouble(0.0);                  // 20261031 ZJH 偏移，缺省 0
    m_dMeanMin = o.value(QStringLiteral("meanMin")).toDouble(-1e9);               // 20261031 ZJH 均值下限，缺省不限
    m_dMeanMax = o.value(QStringLiteral("meanMax")).toDouble(1e9);                // 20261031 ZJH 均值上限，缺省不限
}

}   // namespace quartz::tools
