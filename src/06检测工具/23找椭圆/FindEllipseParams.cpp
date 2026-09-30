#include "FindEllipseParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QVector<abi::ParamSpec>& FindEllipseParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("ellipseRoi", "椭圆区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 80.0}, {"len2", 50.0}});
        // 形状只能是 rect1 / rect2 / circle 三选一（界面的 ROI 编辑只认这三种）。椭圆借 rect2：
        // 它的五个量与 HALCON 椭圆参数逐项同构，用户把框理解成「椭圆的外接矩形」即可
        roi.lstEnumText = {QStringLiteral("rect2")};
        roi.strTip = QStringLiteral("相对基准坐标系的期望椭圆，画出来是外接矩形：phi 为弧度，"
                                    "len1 = 沿 phi 的长半轴、len2 = 短半轴");
        v.push_back(roi);
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0);
        l1.varMin = 2.0; l1.varMax = 500.0;
        l1.strTip = QStringLiteral("每个量测扇区沿**法向**的搜索半长：期望椭圆与真实轮廓可能差多少，这个数就要罩得住");
        v.push_back(l1);
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0);
        l2.varMin = 1.0; l2.varMax = 100.0;
        l2.strTip = QStringLiteral("扇区沿**切向**的半宽。与找圆一样，它平均的是弦而不是弧，会把轮廓往内拉；"
                                   "椭圆的曲率沿周长在变，没有单一的解析修正量，所以本节点**不做**弧弦修正——"
                                   "把这个数取小（缺省 5，噪声小的图可以更小）比事后补偿更干净");
        v.push_back(l2);
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30);
        nm.varMin = 5; nm.varMax = 360;
        nm.strTip = QStringLiteral("椭圆有五个自由度（比圆多两个），点数要比找圆给得足；缺省 30 起步，长短轴差得多时往上加");
        v.push_back(nm);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")};
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")};
        v.push_back(tr);
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;
        sg.strTip = QStringLiteral("HALCON measure_sigma：须 ≤ 0.5×量测半长，否则一条边都量不到");
        v.push_back(sg);
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5);
        dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1; v.push_back(dt);
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42);
        rs.varMin = 0; rs.varMax = 1000000;
        rs.strTip = QStringLiteral("固定后同参数复算结果逐位一致；填 0 用当前时间做种，结果不可复现"); v.push_back(rs);
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        ip.strTip = QStringLiteral("扇区沿椭圆周排布，取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性");
        v.push_back(ip);

        auto judge = [](const char* szKey, const char* szLabel, double dDef, const char* szSuffix) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QString::fromUtf8(szSuffix);   // 20260930 ZJH P6g 前置修复：按 UTF-8 转
            return s;
        };
        v.push_back(judge("radius1Min", "长半轴下限", -1e9, "px"));
        v.push_back(judge("radius1Max", "长半轴上限", 1e9, "px"));
        v.push_back(judge("radius2Min", "短半轴下限", -1e9, "px"));
        v.push_back(judge("radius2Max", "短半轴上限", 1e9, "px"));
        // 20260913 ZJH 圆度比 = 短半轴 / 长半轴，恒在 (0, 1]，正圆是 1。
        // **这一条才是椭圆节点的主判据**：尺寸还在公差里但零件不圆了（冲压回弹、注塑收缩、镜片装夹变形），
        // 只有这个比值照得出来。给下限 0.98 就是「允许 2% 的椭圆度」
        abi::ParamSpec rmin = judge("ratioMin", "圆度比下限", -1e9, "");
        rmin.strTip = QStringLiteral("短半轴 ÷ 长半轴，正圆为 1。尺寸合格但「不圆了」只有这一条判得出来——"
                                     "填 0.98 就是允许 2% 椭圆度");
        v.push_back(rmin);
        v.push_back(judge("ratioMax", "圆度比上限", 1e9, ""));
        return v;
    }();
    return s_vecSpecs;
}

bool FindEllipseParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "FindEllipse")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();
    if (dSigma > 0.5 * dLen1) {
        if (pErr) *pErr = QCoreApplication::translate("FindEllipseParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;
    }
    const QVariantMap mapRoi = c.value(QStringLiteral("ellipseRoi")).toMap();
    const double dR1 = mapRoi.value(QStringLiteral("len1")).toDouble();
    const double dR2 = mapRoi.value(QStringLiteral("len2")).toDouble();
    // 校验：两个半轴都要为正，否则 HALCON 直接抛异常、整个节点记 Failed（故障色），
    // 而这其实只是参数填错——在这里拦住，现场当场就能改回来
    if (!(dR1 > 0.0) || !(dR2 > 0.0)) {
        if (pErr) *pErr = QCoreApplication::translate("FindEllipseParams", "椭圆半轴必须为正（当前 len1=%1、len2=%2）").arg(dR1, 0, 'f', 2).arg(dR2, 0, 'f', 2);
        return false;
    }
    // 校验：HALCON 约定 Radius1 ≥ Radius2（长半轴在前）。填反了 HALCON 不报错，
    // 但拟合出来的 Phi 会相差 90°，下游拿角度做位置修正时会整整歪一个直角——比报错更难查
    if (dR2 > dR1) {
        if (pErr) *pErr = QCoreApplication::translate("FindEllipseParams", "长半轴须不小于短半轴（当前 len1=%1 < len2=%2）：填反了拟合角度会差 90°")
                              .arg(dR1, 0, 'f', 2).arg(dR2, 0, 'f', 2);
        return false;
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.dRow = mapRoi.value(QStringLiteral("row")).toDouble();
    m_roi.dCol = mapRoi.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = mapRoi.value(QStringLiteral("phi")).toDouble();
    m_roi.dRadius1 = dR1;
    m_roi.dRadius2 = dR2;
    m_dLen1 = dLen1;
    m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();
    m_dSigma = dSigma;
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dDistanceThreshold = c.value(QStringLiteral("distanceThreshold")).toDouble();
    m_nRandSeed = c.value(QStringLiteral("randSeed")).toInt();
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();
    m_dRadius1Min = c.value(QStringLiteral("radius1Min")).toDouble();
    m_dRadius1Max = c.value(QStringLiteral("radius1Max")).toDouble();
    m_dRadius2Min = c.value(QStringLiteral("radius2Min")).toDouble();
    m_dRadius2Max = c.value(QStringLiteral("radius2Max")).toDouble();
    m_dRatioMin = c.value(QStringLiteral("ratioMin")).toDouble();
    m_dRatioMax = c.value(QStringLiteral("ratioMax")).toDouble();
    return true;
}

void FindEllipseParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    QJsonObject roi;
    roi.insert(QStringLiteral("row"), m_roi.dRow);
    roi.insert(QStringLiteral("col"), m_roi.dCol);
    roi.insert(QStringLiteral("phi"), m_roi.dPhi);
    roi.insert(QStringLiteral("len1"), m_roi.dRadius1);
    roi.insert(QStringLiteral("len2"), m_roi.dRadius2);
    o.insert(QStringLiteral("ellipseRoi"), roi);
    o.insert(QStringLiteral("measureLength1"), m_dLen1);
    o.insert(QStringLiteral("measureLength2"), m_dLen2);
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures);
    o.insert(QStringLiteral("sigma"), m_dSigma);
    o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition);
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("distanceThreshold"), m_dDistanceThreshold);
    o.insert(QStringLiteral("randSeed"), m_nRandSeed);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("radius1Min"), m_dRadius1Min);
    o.insert(QStringLiteral("radius1Max"), m_dRadius1Max);
    o.insert(QStringLiteral("radius2Min"), m_dRadius2Min);
    o.insert(QStringLiteral("radius2Max"), m_dRadius2Max);
    o.insert(QStringLiteral("ratioMin"), m_dRatioMin);
    o.insert(QStringLiteral("ratioMax"), m_dRatioMax);
}

void FindEllipseParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
