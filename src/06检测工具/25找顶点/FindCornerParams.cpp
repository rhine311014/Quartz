#include "FindCornerParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QVariantMap>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260913 ZJH 两个 ROI 的规格逐字相同，只差键名与缺省——写成一个小工厂，
// 免得改了一个忘了另一个（那种错在界面上看不出来，只在现场调第二条边时才发作）
abi::ParamSpec cornerRoiSpec(const char* szKey, const char* szLabel, const QVariantMap& mapDefault) {
    abi::ParamSpec roi = spec(szKey, szLabel, abi::ParamTier::Field, "量测", abi::ParamType::Roi, mapDefault);
    roi.lstEnumText = {QStringLiteral("rect2")};
    roi.strTip = QStringLiteral("相对基准坐标系：长轴（len1）沿这条边、短轴（len2）是垂直搜索半宽。"
                                "**框要摆在顶点的一侧、不要跨过顶点**——跨过去的话拟合会把另一条边的点也吃进来");
    return roi;
}
}   // namespace

const QVector<abi::ParamSpec>& FindCornerParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        v.push_back(cornerRoiSpec("roiA", "边1区域",
                                  QVariantMap{{"row", 100.0}, {"col", 160.0}, {"phi", 0.0}, {"len1", 50.0}, {"len2", 20.0}}));
        v.push_back(cornerRoiSpec("roiB", "边2区域",
                                  QVariantMap{{"row", 160.0}, {"col", 100.0}, {"phi", 1.5707963267948966}, {"len1", 50.0}, {"len2", 20.0}}));
        abi::ParamSpec mw = spec("measureWidth", "量测切向半宽", T::Field, "量测", P::Double, 5.0);
        mw.varMin = 1.0; mw.varMax = 100.0;
        mw.strTip = QStringLiteral("每个扇区沿边方向的半宽，与拟合直线同义。垂直方向的搜索半长取的是 ROI 的短轴 len2");
        v.push_back(mw);
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30);
        nm.varMin = 5; nm.varMax = 360;
        nm.strTip = QStringLiteral("**每条边**的扇区数（两条边各用这个数，不是两条合计）"); v.push_back(nm);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")};
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")};
        tr.strTip = QStringLiteral("两条边共用一个极性。一明一暗的场合（比如顶点在明暗交界处）请用两个拟合直线节点 + 几何运算求交");
        v.push_back(tr);
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));

        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;
        sg.strTip = QStringLiteral("HALCON measure_sigma：须 ≤ 0.5×**ROI 短轴**（垂直搜索半长），否则一条边都量不到");
        v.push_back(sg);
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5);
        dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1; v.push_back(dt);
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42);
        rs.varMin = 0; rs.varMax = 1000000; v.push_back(rs);
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        v.push_back(ip);

        // 20261027 ZJH A2-a2a 边缘来源：低对比、反光、毛刺边时卡尺的梯度不可靠，换 HALCON 自带的边缘模型（免训练）出边点
        abi::ParamSpec es = spec("edgeSource", "边缘来源", T::Field, "边提取", P::Enum, QStringLiteral("caliper"));
        es.lstEnumValue = {QStringLiteral("caliper"), QStringLiteral("ai")};
        es.lstEnumText = {QStringLiteral("卡尺"), QStringLiteral("AI 边缘")};
        es.strTip = QStringLiteral("卡尺：沿框垂直方向找灰度跳变（快、明暗清楚时最准）。AI 边缘：HALCON 自带的边缘模型在两个框罩住的区域出边，"
                                   "框里取置信的边点拟直线——低对比、反光、毛刺边时用它（CPU 上每帧慢几十到几百毫秒）");
        v.push_back(es);
        // 20261027 ZJH A2 评审重要 4：模型是二分类，判成边的像素置信度恒 ≥ 0.5——下限 0.5 以下等于不滤；缺省取官方例程的 0.8
        abi::ParamSpec ec = spec("edgeConfidence", "AI 边缘置信度", T::Field, "边提取", P::Double, 0.8);
        ec.varMin = 0.5; ec.varMax = 1.0; ec.nDecimals = 2;
        ec.strTip = QStringLiteral("AI 边缘：边像素的置信度下限（0.5–1；0.5 = 不滤）。假边多就调高，边断了就调低");
        v.push_back(ec);
        abi::ParamSpec dv = spec("device", "AI 推理设备", T::Expert, "边提取", P::Enum, QStringLiteral("auto"));
        dv.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("cpu"), QStringLiteral("gpu")};
        dv.lstEnumText = {QStringLiteral("自动"), QStringLiteral("CPU"), QStringLiteral("GPU")};
        dv.strTip = QStringLiteral("自动：有可用的 GPU 用 GPU，没有或用不了用 CPU");
        v.push_back(dv);
        // 20261027 ZJH A2 评审严重 1：基准只在开了时发——老方案「找顶点 → 后面的工具」后面照旧跟前面的基准（自己发了 base 会覆盖继承）
        abi::ParamSpec eb = spec("emitBase", "输出基准", T::Field, "输出", P::Bool, false);
        eb.strTip = QStringLiteral("开：发以顶点为原点、边 1 朝向为转角的基准（参考 = 两个框摆的位置），挂在后面的工具跟着走。"
                                   "关（缺省）：不发，后面的工具照旧跟前面的基准。装配拍照位置的找顶点节点自动打开");
        v.push_back(eb);

        abi::ParamSpec ar = spec("angleRef", "夹角参考", T::Judge, "判定", P::Double, 90.0);
        ar.varMin = 0.0; ar.varMax = 180.0; ar.nDecimals = 3; ar.strSuffix = QStringLiteral("°");
        ar.strTip = QStringLiteral("顶点应当是多少度。这里的夹角是**有向**的 0–180°：90 是直角、180 是一条直线、"
                                   "小于 90 是锐角——与「两条无向直线的夹角」不同，后者分不出 120° 和 60°");
        v.push_back(ar);
        abi::ParamSpec at = spec("angleTol", "夹角容差", T::Judge, "判定", P::Double, 1e9);
        at.varMin = -1e9; at.varMax = 1e9; at.nDecimals = 3; at.strSuffix = QStringLiteral("°");
        at.strTip = QStringLiteral("允许偏离参考角多少度，1e9 = 不判");
        v.push_back(at);
        return v;
    }();
    return s_vecSpecs;
}

bool FindCornerParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "FindCorner")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const QVariantMap mapA = c.value(QStringLiteral("roiA")).toMap();
    const QVariantMap mapB = c.value(QStringLiteral("roiB")).toMap();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();
    auto readRoi = [](const QVariantMap& m) {
        CornerRoi r;
        r.dRow = m.value(QStringLiteral("row")).toDouble();
        r.dCol = m.value(QStringLiteral("col")).toDouble();
        r.dPhi = m.value(QStringLiteral("phi")).toDouble();
        r.dLen1 = m.value(QStringLiteral("len1")).toDouble();
        r.dLen2 = m.value(QStringLiteral("len2")).toDouble();
        return r;
    };
    const CornerRoi a = readRoi(mapA), b = readRoi(mapB);
    // 校验 1：与拟合直线同一条 HALCON 硬约束——sigma ≤ 0.5×垂直搜索半长（= ROI 的短轴 len2）。
    // 注意是 len2 不是 len1：add_metrology_object_line_measure 的 MeasureLength1 是**垂直于**对象的
    // 搜索半长，对应 ROI 的短轴（官方文档原文见 FitLineTool.cpp 的同段注释）
    for (int i = 0; i < 2; ++i) {
        const CornerRoi& r = (i == 0) ? a : b;
        if (dSigma > 0.5 * r.dLen2) {
            if (pErr) *pErr = QCoreApplication::translate("FindCornerParams", "sigma=%1 对边%2 过大：须 ≤ 0.5×该框短轴（当前短轴 %3）")
                                  .arg(dSigma, 0, 'f', 2).arg(i + 1).arg(r.dLen2, 0, 'f', 2);
            return false;
        }
        if (!(r.dLen1 > 0.0) || !(r.dLen2 > 0.0)) {
            if (pErr) *pErr = QCoreApplication::translate("FindCornerParams", "边%1 区域的半长必须为正（当前 len1=%2、len2=%3）")
                                  .arg(i + 1).arg(r.dLen1, 0, 'f', 2).arg(r.dLen2, 0, 'f', 2);
            return false;
        }
    }
    // 校验 2：两个框的方向不能平行。平行的两条边**没有交点**，本节点每一帧都会给 NaN；
    // 这几乎必然是示教时把两个框摆在了同一条边上（最常见的误操作），在参数层直接说破，
    // 比让现场对着满屏 NaN 猜要好。判据用模 180 的角差（无向直线），容差 1°——
    // 真正的顶点不会做到 1° 以内还指望求出稳定的交点：夹角越小，交点对拟合噪声越敏感
    const double dDiffDeg = angularDiffDeg(a.dPhi * 180.0 / 3.14159265358979323846,
                                           b.dPhi * 180.0 / 3.14159265358979323846);
    if (dDiffDeg < 1.0) {
        if (pErr) *pErr = QCoreApplication::translate("FindCornerParams", "两个搜索框几乎平行（夹角 %1°）：平行的边没有交点，"
                                         "检查是不是把两个框摆在了同一条边上").arg(dDiffDeg, 0, 'f', 2);
        return false;
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roiA = a;
    m_roiB = b;
    m_dMeasureWidth = c.value(QStringLiteral("measureWidth")).toDouble();
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();
    m_dSigma = dSigma;
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dDistanceThreshold = c.value(QStringLiteral("distanceThreshold")).toDouble();
    m_nRandSeed = c.value(QStringLiteral("randSeed")).toInt();
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();
    m_dAngleRef = c.value(QStringLiteral("angleRef")).toDouble();
    m_dAngleTol = c.value(QStringLiteral("angleTol")).toDouble();
    m_strEdgeSource = c.value(QStringLiteral("edgeSource")).toString();   // 20261027 ZJH A2-a2a
    m_dEdgeConfidence = c.value(QStringLiteral("edgeConfidence")).toDouble();
    m_strDevice = c.value(QStringLiteral("device")).toString();
    m_bEmitBase = c.value(QStringLiteral("emitBase")).toBool();   // 20261027 ZJH A2 评审严重 1
    return true;
}

void FindCornerParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    auto roiJson = [](const CornerRoi& r) {
        QJsonObject j;
        j.insert(QStringLiteral("row"), r.dRow);
        j.insert(QStringLiteral("col"), r.dCol);
        j.insert(QStringLiteral("phi"), r.dPhi);
        j.insert(QStringLiteral("len1"), r.dLen1);
        j.insert(QStringLiteral("len2"), r.dLen2);
        return j;
    };
    o.insert(QStringLiteral("roiA"), roiJson(m_roiA));
    o.insert(QStringLiteral("roiB"), roiJson(m_roiB));
    o.insert(QStringLiteral("measureWidth"), m_dMeasureWidth);
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures);
    o.insert(QStringLiteral("sigma"), m_dSigma);
    o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition);
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("distanceThreshold"), m_dDistanceThreshold);
    o.insert(QStringLiteral("randSeed"), m_nRandSeed);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("angleRef"), m_dAngleRef);
    o.insert(QStringLiteral("angleTol"), m_dAngleTol);
    o.insert(QStringLiteral("edgeSource"), m_strEdgeSource);         // 20261027 ZJH A2-a2a
    o.insert(QStringLiteral("edgeConfidence"), m_dEdgeConfidence);
    o.insert(QStringLiteral("device"), m_strDevice);
    o.insert(QStringLiteral("emitBase"), m_bEmitBase);
}

void FindCornerParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
