#include "ShapeMatchParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault;
    return s;
}
}
const QVector<abi::ParamSpec>& ShapeMatchParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};   // 20260903 ZJH Roi 形状约定（ParamSpec.h 注释）
        roi.strTip = QStringLiteral("参考图上的模型区域；在图上画或填四个数");
        v.push_back(roi);
        abi::ParamSpec minScore = spec("minScore", "最低分数", T::Field, "查找", P::Double, 0.5); minScore.varMin = 0.1; minScore.varMax = 1.0; v.push_back(minScore);
        abi::ParamSpec a0 = spec("angleStart", "起始角", T::Field, "查找", P::Double, -180.0); a0.varMin = -180.0; a0.varMax = 180.0; a0.strSuffix = QStringLiteral("°"); a0.nDecimals = 1; v.push_back(a0);
        abi::ParamSpec ae = spec("angleExtent", "角度范围", T::Field, "查找", P::Double, 360.0); ae.varMin = 0.0; ae.varMax = 360.0; ae.strSuffix = QStringLiteral("°"); ae.nDecimals = 1; v.push_back(ae);
        abi::ParamSpec ov = spec("maxOverlap", "最大重叠", T::Field, "查找", P::Double, 0.5); ov.varMin = 0.0; ov.varMax = 1.0; v.push_back(ov);
        abi::ParamSpec train = spec("train", "训练", T::Field, "模型", P::Button, QVariant()); train.strTip = QStringLiteral("用当前冻结帧作参考图，按模型区域建模（界面动作，见设计 §6.4）"); v.push_back(train);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        v.push_back(spec("refImage", "参考图", T::Expert, "模型", P::Text, QString()));
        v.push_back(spec("modelFile", "模型文件", T::Expert, "模型", P::Text, QString()));
        abi::ParamSpec tr = spec("trainRequest", "训练计数", T::Expert, "模型", P::Int, 0); tr.varMin = 0; tr.varMax = 1000000000; v.push_back(tr);
        abi::ParamSpec lv = spec("numLevels", "金字塔层数", T::Expert, "建模", P::Int, 0); lv.varMin = 0; lv.varMax = 10; lv.strTip = QStringLiteral("0 = auto"); v.push_back(lv);
        abi::ParamSpec ct = spec("contrast", "对比度", T::Expert, "建模", P::Int, 0); ct.varMin = 0; ct.varMax = 255; ct.strTip = QStringLiteral("0 = auto"); v.push_back(ct);
        abi::ParamSpec gr = spec("greediness", "贪婪度", T::Expert, "查找", P::Double, 0.9); gr.varMin = 0.0; gr.varMax = 1.0; v.push_back(gr);
        abi::ParamSpec sp = spec("subpixel", "亚像素", T::Expert, "查找", P::Enum, QStringLiteral("least_squares"));
        sp.lstEnumText = {QStringLiteral("无"), QStringLiteral("插值"), QStringLiteral("最小二乘")}; sp.lstEnumValue = {QStringLiteral("none"), QStringLiteral("interpolation"), QStringLiteral("least_squares")}; v.push_back(sp);
        abi::ParamSpec sm = spec("scoreMin", "分数下限", T::Judge, "判定", P::Double, 0.7); sm.varMin = 0.0; sm.varMax = 1.0; v.push_back(sm);
        return v;
    }();
    return s_vecSpecs;
}
bool ShapeMatchParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strRefImage = c.value(QStringLiteral("refImage")).toString();
    m_strModelFile = c.value(QStringLiteral("modelFile")).toString();
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();
    const QVariantMap r = c.value(QStringLiteral("modelRoi")).toMap();
    m_roi.dR1 = r.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r.value(QStringLiteral("c2")).toDouble();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();
    m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();
    m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();
    m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();
    m_nContrast = c.value(QStringLiteral("contrast")).toInt();
    m_dGreediness = c.value(QStringLiteral("greediness")).toDouble();
    m_strSubpixel = c.value(QStringLiteral("subpixel")).toString();
    m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();
    return true;
}
// 20260904 ZJH 终审 C1 ①「模型来源」：指向哪一份模型变了。磁盘上换了一份 .shm（或换了参考图重新推导出的 .shm
// 路径），重新 loadModel/train 都是对的，不会产生「模型与参考原点错配」
bool ShapeMatchParams::modelSourceDiffers(const ShapeMatchParams& o) const {
    return m_strRefImage != o.m_strRefImage || m_strModelFile != o.m_strModelFile || m_nTrainRequest != o.m_nTrainRequest;
}
// 20260904 ZJH 终审 C1 ②「建模输入」：同一份 .shm 已经过期。modelRoi 四角决定 HALCON 的模型原点（ROI 外接矩形中心，
// 也就是 run() 里 base 的参考原点），numLevels/contrast 决定金字塔与边缘提取 —— 这三样任一变化，磁盘上那份
// 都不再是「用当前区域训出来的模型」，读回来就是静默系统偏移，只能重训或作废
bool ShapeMatchParams::modelBuildInputsDiffer(const ShapeMatchParams& o) const {
    return m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
        || m_nNumLevels != o.m_nNumLevels || m_nContrast != o.m_nContrast;
}
void ShapeMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("refImage"), m_strRefImage);
    o.insert(QStringLiteral("modelFile"), m_strModelFile);
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);
    o.insert(QStringLiteral("modelRoi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);
    o.insert(QStringLiteral("contrast"), m_nContrast);
    o.insert(QStringLiteral("greediness"), m_dGreediness);
    o.insert(QStringLiteral("subpixel"), m_strSubpixel);
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);
}
void ShapeMatchParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 20260903 ZJH 同一条校验路径：坏值钳回来，load(save()) 恒等
}
}
