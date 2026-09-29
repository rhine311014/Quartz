#include "FindRectParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QVector<abi::ParamSpec>& FindRectParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("rectRoi", "矩形区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 80.0}, {"len2", 50.0}});
        roi.lstEnumText = {QStringLiteral("rect2")};
        roi.strTip = QStringLiteral("相对基准坐标系的期望矩形：phi 为弧度，len1 = 沿 phi 的半边长、len2 = 垂直方向半边长。"
                                    "**这个框的角度同时也是角度判定的参考角**——示教时摆正它就够了");
        v.push_back(roi);
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0);
        l1.varMin = 2.0; l1.varMax = 500.0;
        l1.strTip = QStringLiteral("每个扇区垂直于边的搜索半长：期望矩形与真实边可能差多少，这个数就要罩得住；"
                                   "但别大到把相邻那条边也扫进来（上限是短边长的一半）");
        v.push_back(l1);
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0);
        l2.varMin = 1.0; l2.varMax = 100.0;
        l2.strTip = QStringLiteral("扇区沿边方向的半宽。矩形的边是直的，没有找圆那种弧弦效应，这个数可以放心给大一点抗噪");
        v.push_back(l2);
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30);
        nm.varMin = 5; nm.varMax = 360;
        nm.strTip = QStringLiteral("四条边**合计**的扇区数，HALCON 按边长比例分配；缺省 30 相当于每条边 7–8 个");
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
        sg.strTip = QStringLiteral("HALCON measure_sigma：须 ≤ 0.5×量测半长，否则一条边都量不到"); v.push_back(sg);
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5);
        dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1; v.push_back(dt);
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42);
        rs.varMin = 0; rs.varMax = 1000000; v.push_back(rs);
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        v.push_back(ip);

        auto judge = [](const char* szKey, const char* szLabel, double dDef) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, dDef);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QStringLiteral("px");
            return s;
        };
        abi::ParamSpec wmin = judge("widthMin", "边长1下限", -1e9);
        wmin.strTip = QStringLiteral("「边长1」是**沿 ROI 角度方向**的那条边（= 2×len1），不是「较长的那条」——"
                                     "谁长谁短由零件决定，绑在方向上才能在零件转过来时仍然对应同一条边");
        v.push_back(wmin);
        v.push_back(judge("widthMax", "边长1上限", 1e9));
        v.push_back(judge("heightMin", "边长2下限", -1e9));
        v.push_back(judge("heightMax", "边长2上限", 1e9));
        // 20260913 ZJH 角度只给容差、不给上下限：角度是循环量，线性窗口在 ±90° 环绕点必然留盲区，
        // 裁定见 ToolHelpers.h 的 angularDiffDeg 注释。参考角就是 ROI 自身的角度，不另设参数
        abi::ParamSpec at = spec("angleTol", "角度容差", T::Judge, "判定", P::Double, 1e9);
        at.varMin = -1e9; at.varMax = 1e9; at.nDecimals = 3; at.strSuffix = QStringLiteral("°");
        at.strTip = QStringLiteral("量到的角度相对 ROI 角度允许偏多少度，1e9 = 不判。"
                                   "只给容差不给上下限是有意的：角度是循环量，上下限窗口在 ±90° 处必然留盲区");
        v.push_back(at);
        return v;
    }();
    return s_vecSpecs;
}

bool FindRectParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "FindRect")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();
    if (dSigma > 0.5 * dLen1) {
        if (pErr) *pErr = QCoreApplication::translate("FindRectParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;
    }
    const QVariantMap mapRoi = c.value(QStringLiteral("rectRoi")).toMap();
    const double dHalf1 = mapRoi.value(QStringLiteral("len1")).toDouble();
    const double dHalf2 = mapRoi.value(QStringLiteral("len2")).toDouble();
    if (!(dHalf1 > 0.0) || !(dHalf2 > 0.0)) {
        if (pErr) *pErr = QCoreApplication::translate("FindRectParams", "矩形半边长必须为正（当前 len1=%1、len2=%2）").arg(dHalf1, 0, 'f', 2).arg(dHalf2, 0, 'f', 2);
        return false;
    }
    // 20260913 ZJH 搜索半长不得超过较短那条边的一半：超了每个扇区就会扫到**对面**那条边，
    // HALCON 不报错，只是把对边的点也当成本边的内点，拟合出来的矩形会莫名其妙地小一圈或歪掉。
    // 这是本节点最容易踩、又最难从结果上看出来的一个坑，在参数层直接拦住
    const double dHalfMin = std::min(dHalf1, dHalf2);
    if (dLen1 > dHalfMin) {
        if (pErr) *pErr = QCoreApplication::translate("FindRectParams", "量测半长 %1 超过较短边的一半（%2）：扇区会扫到对面那条边，拟合结果会莫名歪掉")
                              .arg(dLen1, 0, 'f', 2).arg(dHalfMin, 0, 'f', 2);
        return false;
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.dRow = mapRoi.value(QStringLiteral("row")).toDouble();
    m_roi.dCol = mapRoi.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = mapRoi.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = dHalf1;
    m_roi.dLen2 = dHalf2;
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
    m_dWidthMin = c.value(QStringLiteral("widthMin")).toDouble();
    m_dWidthMax = c.value(QStringLiteral("widthMax")).toDouble();
    m_dHeightMin = c.value(QStringLiteral("heightMin")).toDouble();
    m_dHeightMax = c.value(QStringLiteral("heightMax")).toDouble();
    m_dAngleTol = c.value(QStringLiteral("angleTol")).toDouble();
    return true;
}

void FindRectParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    QJsonObject roi;
    roi.insert(QStringLiteral("row"), m_roi.dRow);
    roi.insert(QStringLiteral("col"), m_roi.dCol);
    roi.insert(QStringLiteral("phi"), m_roi.dPhi);
    roi.insert(QStringLiteral("len1"), m_roi.dLen1);
    roi.insert(QStringLiteral("len2"), m_roi.dLen2);
    o.insert(QStringLiteral("rectRoi"), roi);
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
    o.insert(QStringLiteral("widthMin"), m_dWidthMin);
    o.insert(QStringLiteral("widthMax"), m_dWidthMax);
    o.insert(QStringLiteral("heightMin"), m_dHeightMin);
    o.insert(QStringLiteral("heightMax"), m_dHeightMax);
    o.insert(QStringLiteral("angleTol"), m_dAngleTol);
}

void FindRectParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
