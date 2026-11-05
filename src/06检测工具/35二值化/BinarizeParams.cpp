// 20260918 ZJH P3 二值化：见 BinarizeParams.h 头注
#include "BinarizeParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QtGlobal>
#include <initializer_list>   // 20260918 ZJH whenMethod 的可变枚举值列表
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份
// 20260918 ZJH 只在某一种阈值方式下显示的参数：与形状匹配的 scaleRange 同一套（strDependKey + lstShowWhen）。
// 摆一堆当前用不上的参数，比少几个参数更让人不知所措
abi::ParamSpec whenMethod(abi::ParamSpec s, std::initializer_list<const char*> lstMethods) {
    s.strDependKey = QStringLiteral("method");  // 20261031 ZJH 显示与否看阈值方式
    for (const char* sz : lstMethods) s.lstShowWhen << QString::fromUtf8(sz);  // 20261031 ZJH 列出的方式下才显示
    return s;  // 20261031 ZJH 交回补好显示条件的规格
}
}   // namespace

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& BinarizeParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表
        // ---- 现场 / 分割 ----
        abi::ParamSpec method = spec("method", "阈值方式", T::Field, "分割", P::Enum, QStringLiteral("fixed"));
        // 20261031 ZJH 下拉框显示名，与下面的取值一一对应
        method.lstEnumText = {QStringLiteral("固定阈值"), QStringLiteral("大津法（自动）"),
                              QStringLiteral("动态阈值（与邻域比）"), QStringLiteral("灰度区间")};
        // 20261031 ZJH 四种取值：固定 / 大津法 / 动态 / 灰度区间
        method.lstEnumValue = {QStringLiteral("fixed"), QStringLiteral("otsu"),
                               QStringLiteral("dynamic"), QStringLiteral("range")};
        // 20261031 ZJH 悬停提示：四种方式各自适合的场合
        method.strTip = QStringLiteral("固定：最快，光照稳定时首选；大津法：直方图双峰时自动取谷底，整体明暗变化能扛；"
                                       "动态：与局部均值比，照明不均/渐变背景用它；灰度区间：只要 [下限, 上限] 之间那一档");
        v.push_back(method);  // 20261031 ZJH 阈值方式登记进规格表
        // 20261031 ZJH 前景极性：缺省亮的是前景
        abi::ParamSpec polarity = spec("polarity", "前景极性", T::Field, "分割", P::Enum, QStringLiteral("light"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        polarity.lstEnumText = {QStringLiteral("亮的是前景"), QStringLiteral("暗的是前景")};
        polarity.lstEnumValue = {QStringLiteral("light"), QStringLiteral("dark")};  // 20261031 ZJH 取值：light / dark
        // 20261031 ZJH 提示：亮件暗底选亮，与斑点节点同一口径
        polarity.strTip = QStringLiteral("亮件暗底选「亮的是前景」，反之选暗。与斑点节点的同名参数一个口径");
        v.push_back(polarity);  // 20261031 ZJH 前景极性登记进规格表
        // 20261031 ZJH 固定阈值：0..255，缺省 128，只在固定方式下显示
        v.push_back(whenMethod(dbl("threshold", "阈值", T::Field, "分割", 128.0, 0.0, 255.0,
                                   "灰度高于（亮前景）或低于（暗前景）它的算前景"), {"fixed"}));
        // 20261031 ZJH 灰度区间下限：0..255，缺省 0，只在灰度区间方式下显示
        v.push_back(whenMethod(dbl("grayMin", "灰度下限", T::Field, "分割", 0.0, 0.0, 255.0,
                                   "灰度区间方式：只有落在 [下限, 上限] 之间的像素算前景（极性对这一档不起作用）"), {"range"}));
        // 20261031 ZJH 灰度区间上限：0..255，缺省 255，只在灰度区间方式下显示
        v.push_back(whenMethod(dbl("grayMax", "灰度上限", T::Field, "分割", 255.0, 0.0, 255.0), {"range"}));
        // 20261031 ZJH 邻域尺寸（整数），缺省 15
        abi::ParamSpec mask = spec("maskSize", "邻域尺寸", T::Field, "分割", P::Int, 15);
        mask.varMin = 3; mask.varMax = 501; mask.bOddOnly = true;  // 20261031 ZJH 3..501，只收奇数（均值核要奇数）
        // 20261031 ZJH 提示：邻域要比缺陷大、比照明变化小
        mask.strTip = QStringLiteral("动态阈值：与多大一片邻域的均值比。**要比缺陷大、比照明变化小**——"
                                     "取得太小，缺陷自己会把局部均值抬上去，反而检不出");
        v.push_back(whenMethod(mask, {"dynamic"}));                // 20261031 ZJH 只在动态方式下显示，登记进规格表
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
        // 20261031 ZJH 闭运算半径：0..50，缺省 0 不做
        v.push_back(dbl("closeRadius", "闭运算半径", T::Field, "形态学", 0.0, 0.0, 50.0,
                        "先膨胀后腐蚀：填掉比它小的孔洞、连上细断口。0 = 不做"));
        // ---- 判定 ----
        v.push_back(dbl("ratioMin", "前景占比下限", T::Judge, "判定", -1e9, -1e9, 1e9,
                        "前景面积 ÷ 图幅面积，0–1。涂胶覆盖率、印刷有无这类「一个数判完」的场合就用它"));
        // 20261031 ZJH 判定：前景占比上限，缺省 1e9 表示不限
        v.push_back(dbl("ratioMax", "前景占比上限", T::Judge, "判定", 1e9, -1e9, 1e9));
        // ---- 专家 ----
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;  // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;  // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把宿主给的参数值集校验后写进成员，灰度区间方式要先过跨键检查
bool BinarizeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位、补缺省
    if (!validateParams(specs(), c, pErr, "Binarize")) return false;  // 20261031 ZJH 按规格校验，越界钳位落 WARN，被拒就返回失败
    // 20260918 ZJH 跨键校验（单键范围交给 varMin/varMax，见 memory「validate 是钳位不是拒绝」）：
    // 灰度区间的下限必须小于上限，否则前景恒为空——那是一种"跑得通但永远判 NG"的静默错，比报错难查得多
    m_dGrayMin = c.value(QStringLiteral("grayMin")).toDouble();
    m_dGrayMax = c.value(QStringLiteral("grayMax")).toDouble();  // 20261031 ZJH 灰度区间上限
    // 20261031 ZJH 灰度区间方式下，下限不小于上限就拒绝
    if (c.value(QStringLiteral("method")).toString() == QLatin1String("range") && m_dGrayMin >= m_dGrayMax) {
        // 20261031 ZJH 报出两个值
        if (pErr) *pErr = QCoreApplication::translate("BinarizeParams", "灰度区间：下限（%1）必须小于上限（%2），否则一个前景像素都取不到")
                              .arg(m_dGrayMin).arg(m_dGrayMax);
        return false;  // 20261031 ZJH 拒绝（此时灰度上下限已写进成员）
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_strMethod = c.value(QStringLiteral("method")).toString();        // 20261031 ZJH 阈值方式
    m_strPolarity = c.value(QStringLiteral("polarity")).toString();    // 20261031 ZJH 前景极性
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();    // 20261031 ZJH 固定阈值
    m_nMaskSize = c.value(QStringLiteral("maskSize")).toInt();         // 20261031 ZJH 邻域尺寸
    m_dDynOffset = c.value(QStringLiteral("dynOffset")).toDouble();    // 20261031 ZJH 与邻域最小差
    m_dOpenRadius = c.value(QStringLiteral("openRadius")).toDouble();  // 20261031 ZJH 开运算半径
    m_dCloseRadius = c.value(QStringLiteral("closeRadius")).toDouble();  // 20261031 ZJH 闭运算半径
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();        // 20261031 ZJH 判定：占比下限
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();        // 20261031 ZJH 判定：占比上限
    return true;  // 20261031 ZJH 全部写进成员
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void BinarizeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("method"), m_strMethod);        // 20261031 ZJH 阈值方式
    o.insert(QStringLiteral("polarity"), m_strPolarity);    // 20261031 ZJH 前景极性
    o.insert(QStringLiteral("threshold"), m_dThreshold);    // 20261031 ZJH 固定阈值
    o.insert(QStringLiteral("grayMin"), m_dGrayMin);        // 20261031 ZJH 灰度区间下限
    o.insert(QStringLiteral("grayMax"), m_dGrayMax);        // 20261031 ZJH 灰度区间上限
    o.insert(QStringLiteral("maskSize"), m_nMaskSize);      // 20261031 ZJH 邻域尺寸
    o.insert(QStringLiteral("dynOffset"), m_dDynOffset);    // 20261031 ZJH 与邻域最小差
    o.insert(QStringLiteral("openRadius"), m_dOpenRadius);  // 20261031 ZJH 开运算半径
    o.insert(QStringLiteral("closeRadius"), m_dCloseRadius);  // 20261031 ZJH 闭运算半径
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);        // 20261031 ZJH 判定：占比下限
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);        // 20261031 ZJH 判定：占比上限
}

// 20261031 ZJH 从 JSON 读回参数：直接按键取值，不走校验
void BinarizeParams::fromJson(const QJsonObject& o) {
    // 20260918 ZJH 缺键一律回落到与 specs() 一致的缺省——老存档少一个键不该把参数读成 0
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strMethod = o.value(QStringLiteral("method")).toString(QStringLiteral("fixed"));  // 20261031 ZJH 阈值方式，缺省固定
    m_strPolarity = o.value(QStringLiteral("polarity")).toString(QStringLiteral("light"));  // 20261031 ZJH 前景极性，缺省亮
    m_dThreshold = o.value(QStringLiteral("threshold")).toDouble(128.0);                    // 20261031 ZJH 固定阈值，缺省 128
    m_dGrayMin = o.value(QStringLiteral("grayMin")).toDouble(0.0);                      // 20261031 ZJH 灰度区间下限，缺省 0
    m_dGrayMax = o.value(QStringLiteral("grayMax")).toDouble(255.0);                    // 20261031 ZJH 灰度区间上限，缺省 255
    m_nMaskSize = o.value(QStringLiteral("maskSize")).toInt(15);                        // 20261031 ZJH 邻域尺寸，缺省 15
    m_dDynOffset = o.value(QStringLiteral("dynOffset")).toDouble(15.0);                 // 20261031 ZJH 与邻域最小差，缺省 15
    m_dOpenRadius = o.value(QStringLiteral("openRadius")).toDouble(0.0);                // 20261031 ZJH 开运算半径，缺省 0
    m_dCloseRadius = o.value(QStringLiteral("closeRadius")).toDouble(0.0);              // 20261031 ZJH 闭运算半径，缺省 0
    m_dRatioMin = o.value(QStringLiteral("ratioMin")).toDouble(-1e9);                   // 20261031 ZJH 占比下限，缺省不限
    m_dRatioMax = o.value(QStringLiteral("ratioMax")).toDouble(1e9);                    // 20261031 ZJH 占比上限，缺省不限
}

}   // namespace quartz::tools
