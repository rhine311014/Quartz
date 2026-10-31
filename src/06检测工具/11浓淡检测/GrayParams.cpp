#include "GrayParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
namespace quartz::tools {
// 20261031 ZJH 参数规格表：区域、统计量、极值百分位、直方图开关、输入图键与上下限
const QVector<abi::ParamSpec>& GrayParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序逐个加入
        // 20261031 ZJH 区域形状：矩形、旋转矩形、圆三选一，缺省矩形
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};  // 20261031 ZJH 下拉框显示的文字
        // 20261031 ZJH 存进配方的取值，与上一行一一对应
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        v.push_back(shape);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 矩形区域：左上与右下两个角，缺省 (60,60) 到 (140,140)
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        // 20261031 ZJH ROI 的形状写在 lstEnumText 首项，只在形状选矩形时显示
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        // 20261031 ZJH 旋转矩形区域：中心、方向角（弧度）与两个半长
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        // 20261031 ZJH 只在形状选旋转矩形时显示
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        // 20261031 ZJH 圆区域：圆心与半径
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        // 20261031 ZJH 只在形状选圆时显示
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);
        // 20261031 ZJH 统计量：选哪一个写进 value 参与判定，缺省均值
        abi::ParamSpec stat = spec("statistic", "统计量", T::Field, "统计", P::Enum, QStringLiteral("mean"));
        // 20261031 ZJH 下拉框显示的文字
        stat.lstEnumText = {QStringLiteral("均值"), QStringLiteral("标准差"), QStringLiteral("最小"), QStringLiteral("最大"), QStringLiteral("极差")};
        // 20261031 ZJH 存进配方的取值，与上一行一一对应
        stat.lstEnumValue = {QStringLiteral("mean"), QStringLiteral("deviation"), QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("range")};
        v.push_back(stat);  // 20261031 ZJH 加进规格表
        // 20260905 ZJH percent 是 min_max_gray 的百分位：0 取真正的极值，1~5 可以把单像素噪声排除在外；
        // 只影响 min/max/range，不影响 mean/deviation
        abi::ParamSpec pct = spec("percent", "极值百分位", T::Field, "统计", P::Double, 0.0); pct.varMin = 0.0; pct.varMax = 50.0; v.push_back(pct);
        // 20260913 ZJH M6c A-24：与卡尺的「输出幅值曲线」同一套约定（Expert / 输出 / 缺省关）。
        // 直方图是**调参辅助**不是判据：它不产生任何检查项，判定条数一个不变
        abi::ParamSpec oh = spec("outputHistogram", "输出直方图", T::Expert, "输出", P::Bool, false);
        // 20261031 ZJH 悬停提示：说明直方图做什么用、为什么缺省关
        oh.strTip = QStringLiteral("输出 ROI 内灰度的 256 桶绝对直方图（histogram），"
                                   "配合界面的直方图控件拖阈值线用。**缺省关**：逐帧 256 个数，"
                                   "产线运行时没人看，开着只是白占结果表与显示包的带宽。"
                                   "熵（entropy）不受此开关影响，恒输出");
        v.push_back(oh);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 输入图键（专家档），缺省接图像源的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20261031 ZJH 判定下限：缺省 -1e9 即不限，区间也取到哨兵
        abi::ParamSpec vmin = spec("valueMin", "下限", T::Judge, "判定", P::Double, -1e9); vmin.varMin = -1e9; vmin.varMax = 1e9; v.push_back(vmin);
        // 20261031 ZJH 判定上限：缺省 1e9 即不限
        abi::ParamSpec vmax = spec("valueMax", "上限", T::Judge, "判定", P::Double, 1e9); vmax.varMin = -1e9; vmax.varMax = 1e9; v.push_back(vmax);
        return v;  // 20261031 ZJH 交回完整规格表
    }();
    return s_vecSpecs;  // 20261031 ZJH 返回同一份静态表
}
// 20261031 ZJH 校验参数集（越界钳位、缺键填缺省），通过后写进成员
bool GrayParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "Gray")) return false;  // 20261031 ZJH 校验不过（如枚举不认识）一个字都不改
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();      // 20261031 ZJH 当前选用的形状
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();  // 20261031 ZJH 矩形区域的四个角坐标
    // 20261031 ZJH 左上角的行与列
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角的行与列
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();  // 20261031 ZJH 旋转矩形区域
    // 20261031 ZJH 旋转矩形的中心
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();             // 20261031 ZJH 方向角（弧度）
    // 20261031 ZJH 两个半长
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();  // 20261031 ZJH 圆区域
    // 20260905 ZJH 三组 ROI 无条件全读，不按 shape 挑着读（BlobParams.cpp 同款教训，见 GrayParams.h 头注）：
    // 只读当前形状那组的话，另外两组会停在 ParamSpec 默认值上，toJson() 再把默认值写回去，
    // 用户在非当前形状里调好的框就被静默冲掉了
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();              // 20261031 ZJH 圆半径
    m_strStatistic = c.value(QStringLiteral("statistic")).toString();           // 20261031 ZJH 选中的统计量
    m_dPercent = c.value(QStringLiteral("percent")).toDouble();                 // 20261031 ZJH 极值百分位
    m_bOutputHistogram = c.value(QStringLiteral("outputHistogram")).toBool();   // 20260913 ZJH M6c A-24
    // 20261031 ZJH 判定上下限
    m_dValueMin = c.value(QStringLiteral("valueMin")).toDouble(); m_dValueMax = c.value(QStringLiteral("valueMax")).toDouble();
    return true;  // 20261031 ZJH 校验通过、成员已更新
}
// 20261031 ZJH 全部参数写进配方 JSON，三组 ROI 不论当前形状都各写各的
void GrayParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("shape"), m_roi.strShape);      // 20261031 ZJH 当前形状
    // 20261031 ZJH 矩形区域的四个角
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    // 20261031 ZJH 旋转矩形的中心、角度与半长
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    // 20261031 ZJH 圆心与半径
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("statistic"), m_strStatistic);             // 20261031 ZJH 统计量
    o.insert(QStringLiteral("percent"), m_dPercent);                   // 20261031 ZJH 极值百分位
    o.insert(QStringLiteral("outputHistogram"), m_bOutputHistogram);   // 20260913 ZJH M6c A-24
    // 20261031 ZJH 判定上下限
    o.insert(QStringLiteral("valueMin"), m_dValueMin); o.insert(QStringLiteral("valueMax"), m_dValueMax);
}
// 20261031 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void GrayParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
