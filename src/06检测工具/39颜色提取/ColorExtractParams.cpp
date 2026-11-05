// 20260918 ZJH P3 颜色提取：见 ColorExtractParams.h 头注
#include "ColorExtractParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <initializer_list>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
// 20260929 ZJH 规范审查 P2-a：dbl()（双精度参数规格）并进 06检测工具/00公共/ToolHelpers.h，七个 *Params.cpp 共用一份
// 20260918 ZJH 只在某一种模式下显示：通道提取与颜色距离的参数毫不相干
abi::ParamSpec whenMode(abi::ParamSpec s, std::initializer_list<const char*> lstModes) {
    s.strDependKey = QStringLiteral("mode");  // 20261031 ZJH 显示与否看提取方式
    for (const char* sz : lstModes) s.lstShowWhen << QString::fromUtf8(sz);  // 20261031 ZJH 列出的模式下才显示
    return s;  // 20261031 ZJH 交回补好显示条件的规格
}
}   // namespace

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& ColorExtractParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表
        // ---- 输入 ----
        abi::ParamSpec from = spec("imageFrom", "输入图", T::Field, "输入", P::Text, QStringLiteral("图像源.image"));
        // 20261031 ZJH 提示：必须是三通道彩色图，连线时自动绑到上游
        from.strTip = QStringLiteral("要提颜色的图的结果键，**必须是三通道彩色图**。"
                                     "连线时会自动绑到上游（09-18 起）");
        v.push_back(from);  // 20261031 ZJH 输入图登记进规格表
        // ---- 提取 ----
        abi::ParamSpec mode = spec("mode", "提取方式", T::Field, "提取", P::Enum, QStringLiteral("channel"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        mode.lstEnumText = {QStringLiteral("通道提取"), QStringLiteral("颜色距离"), QStringLiteral("拆成 R / G / B 三张"), QStringLiteral("转灰度")};
        mode.lstEnumValue = {QStringLiteral("channel"), QStringLiteral("distance"), QStringLiteral("split"), QStringLiteral("gray")};   // 20261021 ZJH Q16c-P4：MERLIC Get Color Channels / Transform to Grayscale
        // 20261031 ZJH 悬停提示：四种方式各出什么
        mode.strTip = QStringLiteral("通道提取：取 R/G/B/H/S/V 中的一个当灰度图交给下游；"
                                     "颜色距离：给一个参考色，输出「越像越暗」的距离图——"
                                     "一个容差顶三对通道阈值，整体明暗漂移时也不会全线失守；"
                                     "拆成三张：出 imageR / imageG / imageB（image = R）；转灰度：彩图转一张灰度图（中途的彩图要灰度时用）");
        v.push_back(mode);  // 20261031 ZJH 提取方式登记进规格表
        // 20261031 ZJH 通道，缺省 S 饱和度
        abi::ParamSpec ch = spec("channel", "通道", T::Field, "提取", P::Enum, QStringLiteral("s"));
        // 20261031 ZJH 下拉框显示名，与下面的取值一一对应
        ch.lstEnumText = {QStringLiteral("S 饱和度"), QStringLiteral("H 色调"), QStringLiteral("V 明度"),
                          QStringLiteral("R 红"), QStringLiteral("G 绿"), QStringLiteral("B 蓝")};
        // 20261031 ZJH 六种取值：s / h / v / r / g / b
        ch.lstEnumValue = {QStringLiteral("s"), QStringLiteral("h"), QStringLiteral("v"),
                           QStringLiteral("r"), QStringLiteral("g"), QStringLiteral("b")};
        // 20260918 ZJH 缺省给 S 而不是 R：彩色件在饱和度上与灰白底的反差，几乎总是大于它在任何一个
        // 原色通道上的反差——"把彩色的挑出来"这个最常见的需求，S 通道一刀就切开了
        ch.strTip = QStringLiteral("S（饱和度）最常用：彩色件与灰白底在这一档上反差最大，二值化一刀就切开。"
                                   "H（色调）用来分辨「是哪个颜色」，但它是**环形量**（0 和 255 都是红），"
                                   "件的颜色跨过红色时要改用颜色距离");
        v.push_back(whenMode(ch, {"channel"}));  // 20261031 ZJH 只在通道提取下显示，登记进规格表
        // ---- 参考色 ----
        v.push_back(whenMode(dbl("refR", "参考色 R", T::Field, "参考色", 255.0, 0.0, 255.0,
                                 "参考颜色的红分量。现场做法：先在图上把目标区域圈出来看一眼 RGB 读数，照着填"),
                             {"distance"}));
        // 20261031 ZJH 参考色 G：0..255，缺省 0，只在颜色距离下显示
        v.push_back(whenMode(dbl("refG", "参考色 G", T::Field, "参考色", 0.0, 0.0, 255.0), {"distance"}));
        // 20261031 ZJH 参考色 B：0..255，缺省 0，只在颜色距离下显示
        v.push_back(whenMode(dbl("refB", "参考色 B", T::Field, "参考色", 0.0, 0.0, 255.0), {"distance"}));
        // 20260918 ZJH 容差上界给 442：RGB 立方体的对角线长 √(3×255²) ≈ 441.7，
        // 也就是"任何两个颜色的距离都不会超过它"。填满 = 全图都算选中，是个有意义的极端而不是脏数据
        v.push_back(whenMode(dbl("tolerance", "颜色容差", T::Field, "参考色", 60.0, 0.0, 442.0,
                                 "距离在容差之内的像素算「选中」。RGB 立方体的对角线长约 442，"
                                 "填满等于全选。先填 60 试，选多了往小调、选漏了往大调"),
                             {"distance"}));
        // 20261031 ZJH 输出二值选中图，缺省关
        abi::ParamSpec bin = spec("binaryOut", "输出二值选中图", T::Field, "提取", P::Bool, false);
        // 20261031 ZJH 提示：关则出距离图，开则出 0/255 选中图
        bin.strTip = QStringLiteral("关：输出距离图（越像参考色越暗），适合人眼调容差；"
                                    "开：输出 0/255 的选中区域图，适合直接接斑点数团、接图像运算当掩模");
        v.push_back(whenMode(bin, {"distance"}));  // 20261031 ZJH 只在颜色距离下显示，登记进规格表
        // ---- 判定 ----
        // 20260918 ZJH 判定只在颜色距离档有意义：通道提取产出的是一张给下游用的灰度图，
        // 本身没有"选中"这回事。所以这两条也挂 showWhen——摆一对在当前模式下根本不参与判定的限值，
        // 比不摆更糟：用户会以为自己已经判过了
        v.push_back(whenMode(dbl("ratioMin", "选中占比下限", T::Judge, "判定", -1.0e9, -1.0e9, 1.0e9,
                                 "选中像素数 ÷ 图幅。印刷偏色、喷涂漏喷、指示灯没亮，都会让这个数掉下来"),
                             {"distance"}));
        // 20261031 ZJH 判定：选中占比上限，缺省 1e9 表示不限，只在颜色距离下显示
        v.push_back(whenMode(dbl("ratioMax", "选中占比上限", T::Judge, "判定", 1.0e9, -1.0e9, 1.0e9),
                             {"distance"}));
        return v;  // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;  // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把宿主给的参数值集校验后写进成员，最后拦「二值输出却容差为 0」
bool ColorExtractParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位、补缺省
    if (!validateParams(specs(), c, pErr, "ColorExtract")) return false;  // 20261031 ZJH 按规格校验，越界钳位落 WARN，被拒就返回失败
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();     // 20261031 ZJH 输入图键
    m_strMode = c.value(QStringLiteral("mode")).toString();               // 20261031 ZJH 提取方式
    m_strChannel = c.value(QStringLiteral("channel")).toString();         // 20261031 ZJH 通道
    m_dRefR = c.value(QStringLiteral("refR")).toDouble();                 // 20261031 ZJH 参考色 R
    m_dRefG = c.value(QStringLiteral("refG")).toDouble();                 // 20261031 ZJH 参考色 G
    m_dRefB = c.value(QStringLiteral("refB")).toDouble();                 // 20261031 ZJH 参考色 B
    m_dTolerance = c.value(QStringLiteral("tolerance")).toDouble();       // 20261031 ZJH 颜色容差
    m_bBinaryOut = c.value(QStringLiteral("binaryOut")).toBool();         // 20261031 ZJH 输出二值选中图
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();         // 20261031 ZJH 判定：占比下限
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();         // 20261031 ZJH 判定：占比上限
    // 20260918 ZJH 跨键校验：二值输出但容差为 0 = 只有与参考色**逐字节相同**的像素才被选中，
    // 实拍图上基本恒为空。这是个"跑得通但永远判 NG"的配置，当场说清楚
    if (m_strMode == QLatin1String("distance") && m_bBinaryOut && m_dTolerance <= 0.0) {
        // 20261031 ZJH 说清为什么不行、先填多少试
        if (pErr) *pErr = QCoreApplication::translate("ColorExtractParams", "颜色容差为 0 且要二值输出：只有与参考色逐字节相同的像素才算选中，"
                                         "实拍图上几乎恒为空。先填 60 试");
        return false;  // 20261031 ZJH 拒绝（此时成员已经写过）
    }
    return true;       // 20261031 ZJH 通过
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void ColorExtractParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("mode"), m_strMode);            // 20261031 ZJH 提取方式
    o.insert(QStringLiteral("channel"), m_strChannel);      // 20261031 ZJH 通道
    o.insert(QStringLiteral("refR"), m_dRefR);              // 20261031 ZJH 参考色 R
    o.insert(QStringLiteral("refG"), m_dRefG);              // 20261031 ZJH 参考色 G
    o.insert(QStringLiteral("refB"), m_dRefB);              // 20261031 ZJH 参考色 B
    o.insert(QStringLiteral("tolerance"), m_dTolerance);    // 20261031 ZJH 颜色容差
    o.insert(QStringLiteral("binaryOut"), m_bBinaryOut);    // 20261031 ZJH 输出二值选中图
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);      // 20261031 ZJH 判定：占比下限
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);      // 20261031 ZJH 判定：占比上限
}

// 20261031 ZJH 从 JSON 读回参数：直接按键取值，缺键用缺省，不走校验
void ColorExtractParams::fromJson(const QJsonObject& o) {
    // 20261031 ZJH 输入图键，缺省接图像源
    m_strImageFrom = o.value(QStringLiteral("imageFrom")).toString(QStringLiteral("图像源.image"));
    m_strMode = o.value(QStringLiteral("mode")).toString(QStringLiteral("channel"));  // 20261031 ZJH 提取方式，缺省通道提取
    m_strChannel = o.value(QStringLiteral("channel")).toString(QStringLiteral("s"));  // 20261031 ZJH 通道，缺省 S
    m_dRefR = o.value(QStringLiteral("refR")).toDouble(255.0);                        // 20261031 ZJH 参考色 R，缺省 255
    m_dRefG = o.value(QStringLiteral("refG")).toDouble(0.0);  // 20261031 ZJH 参考色 G，缺省 0
    m_dRefB = o.value(QStringLiteral("refB")).toDouble(0.0);  // 20261031 ZJH 参考色 B，缺省 0
    m_dTolerance = o.value(QStringLiteral("tolerance")).toDouble(60.0);               // 20261031 ZJH 颜色容差，缺省 60
    m_bBinaryOut = o.value(QStringLiteral("binaryOut")).toBool(false);                // 20261031 ZJH 缺省输出距离图
    m_dRatioMin = o.value(QStringLiteral("ratioMin")).toDouble(-1.0e9);               // 20261031 ZJH 占比下限，缺省不限
    m_dRatioMax = o.value(QStringLiteral("ratioMax")).toDouble(1.0e9);                // 20261031 ZJH 占比上限，缺省不限
}

}   // namespace quartz::tools
