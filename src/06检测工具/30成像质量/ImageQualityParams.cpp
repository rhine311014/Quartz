#include "ImageQualityParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec()/field() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：属性表按它渲染，校验按它钳位、填缺省
const QVector<abi::ParamSpec>& ImageQualityParams::specs() {
    // 20261031 ZJH 静态局部表，首次调用时建一次
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个枚举的短别名
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 规格列表
        // 20261031 ZJH 区域形状，缺省矩形
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        // 20261031 ZJH 三档的显示文字
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        // 20261031 ZJH 三档的存盘值
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        // 20261031 ZJH 提示：区域必须罩在被测面上，不要用整幅
        shape.strTip = QStringLiteral("**必须把 ROI 罩在被测面上，不要用整幅**。画面里常有大片黑底或治具，"
                                      "整幅统计会被它们主导——一半画面是黑的时候，均值、对比度、削顶占比全都没有意义");
        v.push_back(shape);  // 20261031 ZJH 登记区域形状
        // 20261031 ZJH 矩形区域，缺省左上 (60, 60) 右下 (140, 140)
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        // 20261031 ZJH 形状 rect1，只在选矩形时显示，并登记
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        // 20261031 ZJH 旋转矩形区域，缺省中心 (100, 100)、两个半长 40
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        // 20261031 ZJH 形状 rect2，只在选旋转矩形时显示，并登记
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        // 20261031 ZJH 圆区域，缺省中心 (100, 100)、半径 40
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        // 20261031 ZJH 形状 circle，只在选圆时显示，并登记
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);

        // 20260913 ZJH 削顶/压黑电平。**缺省 250 不是 255** —— 见 ImageQualityParams.h 的成员注释
        abi::ParamSpec hi = spec("highLevel", "削顶电平", T::Field, "曝光", P::Int, 250);
        hi.varMin = 1; hi.varMax = 255;  // 20261031 ZJH 1 到 255
        // 20261031 ZJH 提示：缺省 250 的理由，以及按直方图怎么设
        hi.strTip = QStringLiteral("灰度 ≥ 它就算被削顶。**缺省 250 不是 255**：很多相机的实际天花板低于 255，"
                                   "照 255 判会得到「零削顶」的假结论。设置前先看一眼直方图最右端堆在哪一格，"
                                   "就填那一格减 2");
        v.push_back(hi);  // 20261031 ZJH 登记削顶电平
        abi::ParamSpec lo = spec("lowLevel", "压黑电平", T::Field, "曝光", P::Int, 5);  // 20261031 ZJH 压黑电平，缺省 5
        lo.varMin = 0; lo.varMax = 254;  // 20261031 ZJH 0 到 254
        // 20261031 ZJH 提示：灰度不高于它算压黑，暗部压到底就拉不回来
        lo.strTip = QStringLiteral("灰度 ≤ 它就算被压黑。暗部一旦压到底，后面再怎么拉伸也只是放大量化台阶");
        v.push_back(lo);                 // 20261031 ZJH 登记压黑电平

        // 20261031 ZJH 清晰度算法（专家档），缺省梯度能量
        abi::ParamSpec sm = spec("sharpMetric", "清晰度算法", T::Expert, "清晰度", P::Enum, QStringLiteral("tenengrad"));
        sm.lstEnumText = {QStringLiteral("梯度能量"), QStringLiteral("灰度方差")};  // 20261031 ZJH 两档的显示文字
        sm.lstEnumValue = {QStringLiteral("tenengrad"), QStringLiteral("variance")};  // 20261031 ZJH 两档的存盘值
        // 20261031 ZJH 提示：两档各自适合什么面
        sm.strTip = QStringLiteral("梯度能量（Tenengrad）对边缘敏感，适合有明确边或纹理的面；"
                                   "灰度方差更稳但也会把「件本身花」算成清晰。两者都已对亮度归一");
        v.push_back(sm);  // 20261031 ZJH 登记清晰度算法
        // 20261031 ZJH 对比度百分位（专家档），缺省 5
        abi::ParamSpec cp = spec("contrastPercent", "对比度百分位", T::Expert, "清晰度", P::Double, 5.0);
        cp.varMin = 0.0; cp.varMax = 49.0; cp.nDecimals = 1;  // 20261031 ZJH 0 到 49，一位小数
        // 20261031 ZJH 提示：去掉两端，不让坏点与反光决定读数
        cp.strTip = QStringLiteral("对比度 = (高百分位 − 低百分位) ÷ 均值。取 5 而不是 0，"
                                   "是为了不让几个坏点或一粒反光决定整幅的对比度读数");
        v.push_back(cp);  // 20261031 ZJH 登记对比度百分位
        // 20261031 ZJH 输入图键（专家档），缺省接图像源
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        // 20261031 ZJH 判定规格的构造糖：缺省由调用方给，上限给 1e9、下限给 -1e9 即不判
        auto judge = [](const char* szKey, const char* szLabel, const char* szUnit, double dDef, const char* szTip) {
            // 20261031 ZJH 判定档、判定组、双精度
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QString::fromUtf8(szUnit);   // 20260930 ZJH P6g 前置修复：按 UTF-8 转
            s.strTip = QString::fromUtf8(szTip);  // 20261031 ZJH 提示按 UTF-8 转
            return s;  // 20261031 ZJH 返回这条判定规格
        };
        // 20261031 ZJH 削顶占比上限（%），缺省不判
        v.push_back(judge("clipHighMax", "削顶占比上限", "%", 1e9,
                          "曝光或增益过头。削掉的像素**回不来**——任何锐化、反卷积在那片压平的台地上"
                          "只会造出假边缘，下游还会当真去测。这一条超了要去调光，不要去调算法"));
        // 20261031 ZJH 压黑占比上限（%），缺省不判
        v.push_back(judge("clipLowMax", "压黑占比上限", "%", 1e9,
                          "打光不足或被测面太暗。与削顶是同一枚硬币的两面"));
        // 20261031 ZJH 清晰度下限，缺省不判
        v.push_back(judge("sharpnessMin", "清晰度下限", "", -1e9,
                          "真·离焦。**读数已对亮度归一**，所以阈值不会跟着曝光漂；"
                          "示教时拿一件对好焦的正常件读一次，取它的六七成作下限"));
        // 20261031 ZJH 对比度下限，缺省不判
        v.push_back(judge("contrastMin", "对比度下限", "", -1e9,
                          "光路脏、镜头起雾、或者这一件本身反差就不够。它和清晰度不是一回事——"
                          "一幅低反差但边缘锐利的图，清晰度会被亮度归一救回来，对比度却仍然低"));
        return v;  // 20261031 ZJH 交出整张表
    }();
    return s_vecSpecs;  // 20261031 ZJH 返回静态表
}

// 20261031 ZJH 把值集校验后写进成员，被拒时成员一个不动
bool ImageQualityParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会钳位、填缺省
    if (!validateParams(specs(), c, pErr, "ImageQuality")) return false;  // 20261031 ZJH 单键校验（越界钳位并落日志），被拒就原样返回
    // 20260913 ZJH 跨键校验一律在写成员**之前**（拒绝 = 一个字都没改）。
    // 这里**只**写跨键约束：单键越界由 validate 静默钳位，写「越界就拒绝」永远不可达
    const int nHigh = c.value(QStringLiteral("highLevel")).toInt();
    const int nLow = c.value(QStringLiteral("lowLevel")).toInt();  // 20261031 ZJH 压黑电平
    if (nLow >= nHigh) {  // 20261031 ZJH 压黑不低于削顶：两个区间重叠
        // 20261031 ZJH 报出两个电平
        if (pErr) *pErr = QCoreApplication::translate("ImageQualityParams", "压黑电平 %1 不小于削顶电平 %2：这样每个像素都会同时算进两边")
                              .arg(nLow).arg(nHigh);
        return false;     // 20261031 ZJH 拒绝，成员不动
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();      // 20261031 ZJH 区域形状
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();  // 20261031 ZJH 矩形区域：左上、右下两角共四个坐标
    // 20261031 ZJH 左上角
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();  // 20261031 ZJH 旋转矩形区域
    // 20261031 ZJH 中心
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();             // 20261031 ZJH 方向角（弧度）
    // 20261031 ZJH 两个半长
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    // 20260913 ZJH 三组 ROI 无条件全读，不按 shape 挑着读：只读当前形状那组的话，
    // 另外两组会停在默认值上，toJson() 再把默认值写回去，用户在别的形状里调好的框就被静默冲掉了
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    // 20261031 ZJH 圆心
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();  // 20261031 ZJH 半径
    m_nHighLevel = nHigh;  // 20261031 ZJH 削顶电平（上面已取出）
    m_nLowLevel = nLow;    // 20261031 ZJH 压黑电平
    m_strSharpMetric = c.value(QStringLiteral("sharpMetric")).toString();  // 20261031 ZJH 清晰度算法
    m_dContrastPercent = c.value(QStringLiteral("contrastPercent")).toDouble();  // 20261031 ZJH 对比度百分位
    m_dClipHighMax = c.value(QStringLiteral("clipHighMax")).toDouble();          // 20261031 ZJH 削顶占比上限
    m_dClipLowMax = c.value(QStringLiteral("clipLowMax")).toDouble();            // 20261031 ZJH 压黑占比上限
    m_dSharpnessMin = c.value(QStringLiteral("sharpnessMin")).toDouble();        // 20261031 ZJH 清晰度下限
    m_dContrastMin = c.value(QStringLiteral("contrastMin")).toDouble();          // 20261031 ZJH 对比度下限
    return true;  // 20261031 ZJH 全部写入
}

// 20261031 ZJH 把当前参数写回配方 JSON，三组区域都存
void ImageQualityParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("shape"), m_roi.strShape);      // 20261031 ZJH 区域形状
    // 20261031 ZJH 矩形区域
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    // 20261031 ZJH 旋转矩形区域
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    // 20261031 ZJH 圆区域
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("highLevel"), m_nHighLevel);  // 20261031 ZJH 削顶电平
    o.insert(QStringLiteral("lowLevel"), m_nLowLevel);    // 20261031 ZJH 压黑电平
    o.insert(QStringLiteral("sharpMetric"), m_strSharpMetric);  // 20261031 ZJH 清晰度算法
    o.insert(QStringLiteral("contrastPercent"), m_dContrastPercent);  // 20261031 ZJH 对比度百分位
    o.insert(QStringLiteral("clipHighMax"), m_dClipHighMax);          // 20261031 ZJH 削顶占比上限
    o.insert(QStringLiteral("clipLowMax"), m_dClipLowMax);            // 20261031 ZJH 压黑占比上限
    o.insert(QStringLiteral("sharpnessMin"), m_dSharpnessMin);        // 20261031 ZJH 清晰度下限
    o.insert(QStringLiteral("contrastMin"), m_dContrastMin);          // 20261031 ZJH 对比度下限
}

// 20261031 ZJH 读盘：转成值集走 fromSet，被拒时成员保持原值，原因不外报
void ImageQualityParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
