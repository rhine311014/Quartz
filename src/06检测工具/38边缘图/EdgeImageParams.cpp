// 20260918 ZJH P3 边缘图：见 EdgeImageParams.h 头注
#include "EdgeImageParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <initializer_list>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份
// 20260918 ZJH 只在某一种方式下显示：sobel 与 canny 的参数毫不相干，全摆出来等于逼用户猜哪几个是活的
abi::ParamSpec whenMethod(abi::ParamSpec s, std::initializer_list<const char*> lstMethods) {
    s.strDependKey = QStringLiteral("method");  // 20261031 ZJH 显示与否看提取方式
    for (const char* sz : lstMethods) s.lstShowWhen << QString::fromUtf8(sz);  // 20261031 ZJH 列出的方式下才显示
    return s;  // 20261031 ZJH 交回补好显示条件的规格
}
}   // namespace

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& EdgeImageParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表
        // ---- 输入 ----
        abi::ParamSpec from = spec("imageFrom", "输入图", T::Field, "输入", P::Text, QStringLiteral("图像源.image"));
        // 20261031 ZJH 提示：连线时自动绑到上游
        from.strTip = QStringLiteral("要提边缘的图的结果键。连线时会自动绑到上游（09-18 起）");
        v.push_back(from);  // 20261031 ZJH 输入图登记进规格表
        // ---- 提取 ----
        abi::ParamSpec method = spec("method", "提取方式", T::Field, "提取", P::Enum, QStringLiteral("sobel"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        method.lstEnumText = {QStringLiteral("Sobel（幅值图，快）"), QStringLiteral("Canny（细化边缘，准）")};
        method.lstEnumValue = {QStringLiteral("sobel"), QStringLiteral("canny")};  // 20261031 ZJH 取值：sobel / canny
        // 20261031 ZJH 悬停提示：两种方式的快慢与产物
        method.strTip = QStringLiteral("Sobel：一次卷积就出幅值图，边越陡越亮，光照稳定时首选；"
                                       "Canny：平滑 + 非极大值抑制 + 滞后阈值，边被压成一像素宽的干净线，"
                                       "慢几倍但接斑点/划痕时省掉一堆后处理");
        v.push_back(method);  // 20261031 ZJH 提取方式登记进规格表
        // Sobel 档
        abi::ParamSpec size = spec("filterSize", "Sobel 窗口", T::Field, "提取", P::Int, 3);
        size.varMin = 3; size.varMax = 13;  // 20261031 ZJH 3..13，运行时再取成奇数
        // 20261031 ZJH 提示：必须是奇数，窗口越大越抗噪、细节越少
        size.strTip = QStringLiteral("必须是奇数（3/5/7…），会自动取到最近的合法值。"
                                     "窗口越大对噪声越不敏感，但细节边会被抹平");
        v.push_back(whenMethod(size, {"sobel"}));  // 20261031 ZJH 只在 Sobel 下显示，登记进规格表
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
        // 20261031 ZJH Canny 高阈：1..255，缺省 40，只在 Canny 下显示
        v.push_back(whenMethod(dbl("highThreshold", "Canny 高阈", T::Field, "提取", 40.0, 1.0, 255.0,
                                   "滞后阈值的上限：幅值高于它的一定是边。常取低阈的 2~3 倍"), {"canny"}));
        // ---- 输出 ----
        // 20260918 ZJH 边缘阈值与 canny 的低/高阈是**两件事**：前者只管"多亮才算一个边缘像素"（读数与
        // 二值输出用），后者是 canny 内部怎么连边。混成一个参数的话，调读数会连带改掉边的形状，越调越乱
        v.push_back(dbl("edgeThreshold", "边缘阈值", T::Field, "输出", 30.0, 0.0, 255.0,
                        "幅值达到它才算一个边缘像素。只影响下面的边缘点数/占比读数与二值输出，"
                        "不影响 Canny 内部怎么连边"));
        // 20261031 ZJH 输出二值边缘图，缺省关
        abi::ParamSpec bin = spec("binaryOut", "输出二值边缘图", T::Field, "输出", P::Bool, false);
        // 20261031 ZJH 提示：关则出幅值图，开则出 0/255 二值图
        bin.strTip = QStringLiteral("关：输出灰度幅值图（边越陡越亮），适合人眼看与形状匹配；"
                                    "开：输出 0/255 的二值边缘图，适合直接接斑点数团、接划痕找线");
        v.push_back(bin);  // 20261031 ZJH 输出二值边缘图登记进规格表
        // ---- 判定 ----
        // 20260918 ZJH 边缘占比是本节点最省事的用法：干净表面它是个很小的常数，
        // 花了/锈了/印歪了都会把它顶上去。不用画 ROI、不用训模型，一条上限就判完
        v.push_back(dbl("ratioMin", "边缘占比下限", T::Judge, "判定", -1.0e9, -1.0e9, 1.0e9,
                        "边缘点数 ÷ 图幅。干净表面是个很小的常数，划伤/锈蚀/印歪都会把它顶上去——"
                        "不用画 ROI 也不用训模型，一条限值就判完"));
        // 20261031 ZJH 判定：边缘占比上限，缺省 1e9 表示不限
        v.push_back(dbl("ratioMax", "边缘占比上限", T::Judge, "判定", 1.0e9, -1.0e9, 1.0e9));
        // ---- 专家 ----
        abi::ParamSpec filt = spec("sobelFilter", "Sobel 合成方式", T::Expert, "专家", P::Enum,
                                   QStringLiteral("sum_abs"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        filt.lstEnumText = {QStringLiteral("绝对值之和（快）"), QStringLiteral("平方和开方（准）")};
        filt.lstEnumValue = {QStringLiteral("sum_abs"), QStringLiteral("sum_sqrt")};  // 20261031 ZJH 取值：sum_abs / sum_sqrt
        // 20261031 ZJH 提示：绝对值之和快，但斜边会高估
        filt.strTip = QStringLiteral("横竖两个方向的梯度怎么合成一个幅值。绝对值之和快约一倍，"
                                     "但对 45° 方向的边会高估约 40%；要各方向一视同仁就选平方和开方");
        v.push_back(whenMethod(filt, {"sobel"}));  // 20261031 ZJH 只在 Sobel 下显示，登记进规格表
        return v;  // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;  // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把宿主给的参数值集校验后写进成员，Canny 方式下再核低阈不高于高阈
bool EdgeImageParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位、补缺省
    if (!validateParams(specs(), c, pErr, "EdgeImage")) return false;  // 20261031 ZJH 按规格校验，越界钳位落 WARN，被拒就返回失败
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_strMethod = c.value(QStringLiteral("method")).toString();        // 20261031 ZJH 提取方式
    m_strSobelFilter = c.value(QStringLiteral("sobelFilter")).toString();  // 20261031 ZJH Sobel 合成方式
    m_nFilterSize = c.value(QStringLiteral("filterSize")).toInt();         // 20261031 ZJH Sobel 窗口
    m_dSmooth = c.value(QStringLiteral("smooth")).toDouble();              // 20261031 ZJH Canny 平滑度
    m_dLowThreshold = c.value(QStringLiteral("lowThreshold")).toDouble();  // 20261031 ZJH Canny 低阈
    m_dHighThreshold = c.value(QStringLiteral("highThreshold")).toDouble();  // 20261031 ZJH Canny 高阈
    m_dEdgeThreshold = c.value(QStringLiteral("edgeThreshold")).toDouble();  // 20261031 ZJH 边缘阈值
    m_bBinaryOut = c.value(QStringLiteral("binaryOut")).toBool();            // 20261031 ZJH 输出二值边缘图
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();            // 20261031 ZJH 判定：占比下限
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();            // 20261031 ZJH 判定：占比上限
    // 20260918 ZJH 跨键校验：HALCON 对 edges_image 明写 **High ≥ Low**，写反了它直接抛异常。
    // 与其把那句英文异常甩给现场，不如在参数这一关用中文说清是哪两个数写反了
    if (m_strMethod == QLatin1String("canny") && m_dLowThreshold > m_dHighThreshold) {
        // 20261031 ZJH 说清两个阈值写反了
        if (pErr) *pErr = QCoreApplication::translate("EdgeImageParams", "Canny 低阈（%1）不能高于高阈（%2）：滞后阈值要求高阈在上，"
                                         "否则接不上断头的边")
                              .arg(m_dLowThreshold).arg(m_dHighThreshold);
        return false;  // 20261031 ZJH 拒绝（此时成员已经写过）
    }
    return true;       // 20261031 ZJH 通过
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void EdgeImageParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("method"), m_strMethod);        // 20261031 ZJH 提取方式
    o.insert(QStringLiteral("sobelFilter"), m_strSobelFilter);  // 20261031 ZJH Sobel 合成方式
    o.insert(QStringLiteral("filterSize"), m_nFilterSize);      // 20261031 ZJH Sobel 窗口
    o.insert(QStringLiteral("smooth"), m_dSmooth);              // 20261031 ZJH Canny 平滑度
    o.insert(QStringLiteral("lowThreshold"), m_dLowThreshold);  // 20261031 ZJH Canny 低阈
    o.insert(QStringLiteral("highThreshold"), m_dHighThreshold);  // 20261031 ZJH Canny 高阈
    o.insert(QStringLiteral("edgeThreshold"), m_dEdgeThreshold);  // 20261031 ZJH 边缘阈值
    o.insert(QStringLiteral("binaryOut"), m_bBinaryOut);          // 20261031 ZJH 输出二值边缘图
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);            // 20261031 ZJH 判定：占比下限
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);            // 20261031 ZJH 判定：占比上限
}

// 20261031 ZJH 从 JSON 读回参数：直接按键取值，缺键用缺省，不走校验
void EdgeImageParams::fromJson(const QJsonObject& o) {
    // 20261031 ZJH 输入图键，缺省接图像源
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strMethod = o.value(QStringLiteral("method")).toString(QStringLiteral("sobel"));  // 20261031 ZJH 提取方式，缺省 Sobel
    // 20261031 ZJH Sobel 合成方式，缺省绝对值之和
    m_strSobelFilter = o.value(QStringLiteral("sobelFilter")).toString(QStringLiteral("sum_abs"));
    m_nFilterSize = o.value(QStringLiteral("filterSize")).toInt(3);                     // 20261031 ZJH Sobel 窗口，缺省 3
    m_dSmooth = o.value(QStringLiteral("smooth")).toDouble(1.0);                        // 20261031 ZJH Canny 平滑度，缺省 1.0
    m_dLowThreshold = o.value(QStringLiteral("lowThreshold")).toDouble(20.0);           // 20261031 ZJH Canny 低阈，缺省 20
    m_dHighThreshold = o.value(QStringLiteral("highThreshold")).toDouble(40.0);         // 20261031 ZJH Canny 高阈，缺省 40
    m_dEdgeThreshold = o.value(QStringLiteral("edgeThreshold")).toDouble(30.0);         // 20261031 ZJH 边缘阈值，缺省 30
    m_bBinaryOut = o.value(QStringLiteral("binaryOut")).toBool(false);                  // 20261031 ZJH 缺省输出幅值图
    m_dRatioMin = o.value(QStringLiteral("ratioMin")).toDouble(-1.0e9);                 // 20261031 ZJH 占比下限，缺省不限
    m_dRatioMax = o.value(QStringLiteral("ratioMax")).toDouble(1.0e9);                  // 20261031 ZJH 占比上限，缺省不限
}

}   // namespace quartz::tools
