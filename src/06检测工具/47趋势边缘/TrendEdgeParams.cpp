#include "TrendEdgeParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 跨键校验的报错在产生处译（裁定 P6-e）
#include <cmath>

namespace quartz::tools {

TrendEdgeParams::TrendEdgeParams() {
    // 20260930 ZJH 与 specs() 的缺省逐项一致
    m_path.bLine = true;
    m_path.dLineRow1 = 100.0; m_path.dLineCol1 = 60.0; m_path.dLineRow2 = 100.0; m_path.dLineCol2 = 340.0;
    m_path.dArcRow = 200.0; m_path.dArcCol = 200.0; m_path.dArcRadius = 100.0;
    m_path.dArcStartDeg = 0.0; m_path.dArcEndDeg = 360.0;
    m_path.nCount = 100;
    m_path.dLen1 = 20.0;
    m_path.dLen2 = 1.0;
}

bool TrendEdgeParams::fullCircle() const {
    return !m_path.bLine && std::abs(std::abs(m_path.dArcEndDeg - m_path.dArcStartDeg) - 360.0) < 1e-6;
}

const QVector<abi::ParamSpec>& TrendEdgeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;

        // ---- 路径（同卡尺阵列）----
        abi::ParamSpec pk = spec("pathKind", "路径形状", T::Field, "路径", P::Enum, QStringLiteral("line"));
        pk.lstEnumText = {QStringLiteral("直线"), QStringLiteral("圆弧")};
        pk.lstEnumValue = {QStringLiteral("line"), QStringLiteral("arc")};
        pk.strTip = QStringLiteral("沿这条路径逐点找边，量测方向**垂直于路径**——圆弧上就是径向。"
                                   "直边（板边、封口、焊缝边）用直线，圆边（瓶口、垫圈、孔口）用圆弧");
        v.push_back(pk);
        auto lineKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("line")}; return s; };
        auto arcKey  = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("arc")};  return s; };
        auto coord = [](const char* szKey, const char* szLabel, double dDef) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Field, "路径", abi::ParamType::Double, dDef);
            s.varMin = -1e6; s.varMax = 1e6; s.nDecimals = 2; s.strSuffix = QStringLiteral("px");
            return s;
        };
        abi::ParamSpec l1 = coord("lineRow1", "起点行", 100.0);
        l1.strTip = QStringLiteral("相对基准坐标系。路径沿着要查的那条边画、落在边的附近：第一个点落在起点、最后一个落在终点");
        v.push_back(lineKey(l1));
        v.push_back(lineKey(coord("lineCol1", "起点列", 60.0)));
        v.push_back(lineKey(coord("lineRow2", "终点行", 100.0)));
        v.push_back(lineKey(coord("lineCol2", "终点列", 340.0)));
        v.push_back(arcKey(coord("arcRow", "圆心行", 200.0)));
        v.push_back(arcKey(coord("arcCol", "圆心列", 200.0)));
        abi::ParamSpec ar = coord("arcRadius", "半径", 100.0);
        ar.varMin = 1.0;
        ar.strTip = QStringLiteral("点落在这个半径上、沿径向找边——半径取边的大致位置，搜索半长罩住边可能偏到的范围");
        v.push_back(arcKey(ar));
        abi::ParamSpec a0 = spec("arcAngleStart", "起始角", T::Field, "路径", P::Double, 0.0);
        a0.varMin = -360.0; a0.varMax = 360.0; a0.nDecimals = 2; a0.strSuffix = QStringLiteral("°");
        v.push_back(arcKey(a0));
        abi::ParamSpec a1 = spec("arcAngleEnd", "终止角", T::Field, "路径", P::Double, 360.0);
        a1.varMin = -360.0; a1.varMax = 360.0; a1.nDecimals = 2; a1.strSuffix = QStringLiteral("°");
        a1.strTip = QStringLiteral("整圈填 0 与 360：整圈时首尾相接，跨过起点的缺口算一段");
        v.push_back(arcKey(a1));

        // ---- 卡尺 ----
        abi::ParamSpec cn = spec("count", "点数", T::Field, "卡尺", P::Int, 100);
        cn.varMin = 3; cn.varMax = 2000;
        cn.strTip = QStringLiteral("沿路径均匀找几个点。点距 = 路径长 ÷ (点数 − 1)，要比想抓的最小缺口窄一半以上——"
                                   "缺口只落在一个点上会被「缺陷最短点数」当噪声滤掉");
        v.push_back(cn);
        abi::ParamSpec ml1 = spec("measureLength1", "搜索半长", T::Field, "卡尺", P::Double, 20.0);
        ml1.varMin = 2.0; ml1.varMax = 500.0; ml1.nDecimals = 1; ml1.strSuffix = QStringLiteral("px");
        ml1.strTip = QStringLiteral("沿量测方向（垂直路径）的半长：要罩得住缺口 / 毛刺的深度，别大到扫进邻近的别的边");
        v.push_back(ml1);
        abi::ParamSpec ml2 = spec("measureLength2", "点半宽", T::Field, "卡尺", P::Double, 1.0);
        ml2.varMin = 0.5; ml2.varMax = 200.0; ml2.nDecimals = 1; ml2.strSuffix = QStringLiteral("px");
        ml2.strTip = QStringLiteral("沿路径方向每个点「多厚」：大一点抗噪，但会把窄缺口平均掉——不宜超过点距的一半");
        v.push_back(ml2);
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 10.0; sg.nDecimals = 1;
        sg.strTip = QStringLiteral("HALCON measure 的 Sigma：须 ≤ 0.5×搜索半长，否则一条边都量不到");
        v.push_back(sg);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0;
        v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")};
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")};
        v.push_back(tr);
        abi::ParamSpec es = spec("edgeSelect", "取边", T::Field, "边提取", P::Enum, QStringLiteral("first"));
        es.lstEnumText = {QStringLiteral("首边"), QStringLiteral("末边"), QStringLiteral("最强")};
        es.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("strongest")};
        es.strTip = QStringLiteral("一个点扫到几条边时取哪一条：首边 = 沿量测方向第一条（量测方向从路径一侧指向另一侧）");
        v.push_back(es);
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "卡尺", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        v.push_back(ip);

        // ---- 走势（裁定 P8-b / P8-c）----
        abi::ParamSpec rf = spec("reference", "基准", T::Field, "走势", P::Enum, QStringLiteral("fit"));
        rf.lstEnumText = {QStringLiteral("拟合"), QStringLiteral("中位数")};
        rf.lstEnumValue = {QStringLiteral("fit"), QStringLiteral("median")};
        rf.strTip = QStringLiteral("偏离是跟谁比。拟合：直线路径按直线、圆弧按正圆拟合边的走势——边整体斜一点、圆心偏一点都不算缺陷，只抓局部的缺口 / 毛刺。"
                                   "中位数：边应在路径上的固定位置（夹具定死），整体斜了也算偏离");
        v.push_back(rf);
        abi::ParamSpec dt = spec("deviationTol", "偏离容差", T::Field, "走势", P::Double, 2.0);
        dt.varMin = 0.1; dt.varMax = 1000.0; dt.nDecimals = 2; dt.strSuffix = QStringLiteral("px");
        dt.strTip = QStringLiteral("一个点的边位置偏离基准超过它才算「偏了」；连续偏了够「缺陷最短点数」个点才算一段缺陷");
        v.push_back(dt);
        abi::ParamSpec dl = spec("defectLenMin", "缺陷最短点数", T::Field, "走势", P::Int, 2);
        dl.varMin = 1; dl.varMax = 1000;
        dl.strTip = QStringLiteral("连续偏离的点数够这么多才算一段缺陷——滤掉单点的噪声（灰尘、反光）；没量到的点不打断一段");
        v.push_back(dl);

        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 60);
        mo.varMin = 0; mo.varMax = 2000;
        mo.strTip = QStringLiteral("点数超过它就不画每个量测框（只画路径、边的走势与缺陷段）");
        v.push_back(mo);

        // ---- 判定：键按「来源字段 + Min/Max」起名，改限找得到 ----
        abi::ParamSpec dm = spec("deviationMax", "偏离上限", T::Judge, "判定", P::Double, 1e9);
        dm.varMin = -1e9; dm.varMax = 1e9; dm.nDecimals = 3; dm.strSuffix = QStringLiteral("px");
        dm.strTip = QStringLiteral("最大偏离（绝对值）不许超过它。缺省不判——缺陷由「缺陷段数」管；要限缺口有多深就填它");
        v.push_back(dm);
        abi::ParamSpec jm = spec("jumpMax", "突变上限", T::Judge, "判定", P::Double, 1e9);
        jm.varMin = -1e9; jm.varMax = 1e9; jm.nDecimals = 3; jm.strSuffix = QStringLiteral("px");
        jm.strTip = QStringLiteral("相邻两个点的边位置差（绝对值）不许超过它：抓台阶、崩口这类「突然一跳」");
        v.push_back(jm);
        abi::ParamSpec dc = spec("defectCountMax", "缺陷段数上限", T::Judge, "判定", P::Int, 0);
        dc.varMin = 0; dc.varMax = 100000;
        dc.strTip = QStringLiteral("缺省 0：有一段缺陷就 NG");
        v.push_back(dc);
        abi::ParamSpec cm = spec("countMin", "量到个数下限", T::Judge, "判定", P::Int, 0);
        cm.varMin = 0; cm.varMax = 2000;
        cm.strTip = QStringLiteral("0 = 不判。一大段量不到边往往比偏离更严重——那里可能整块缺了");
        v.push_back(cm);
        return v;
    }();
    return s_vecSpecs;
}

bool TrendEdgeParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "TrendEdge", pCorrections)) return false;
    // 跨键校验一律在写成员之前（拒绝 = 一个字都没改），三条同卡尺阵列
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();
    if (dSigma > 0.5 * dLen1) {   // gen_measure_rectangle2 的硬约束：越界时 HALCON 不报错，只是一条边都量不到
        if (pErr) *pErr = QCoreApplication::translate("TrendEdgeParams", "sigma=%1 过大：须 ≤ 0.5×搜索半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;
    }
    const bool bLine = c.value(QStringLiteral("pathKind")).toString() == QLatin1String("line");
    if (bLine) {
        const double dR1 = c.value(QStringLiteral("lineRow1")).toDouble(), dC1 = c.value(QStringLiteral("lineCol1")).toDouble();
        const double dR2 = c.value(QStringLiteral("lineRow2")).toDouble(), dC2 = c.value(QStringLiteral("lineCol2")).toDouble();
        if (std::hypot(dR2 - dR1, dC2 - dC1) < 1e-6) {   // 两端点重合：方向没有定义
            if (pErr) *pErr = QCoreApplication::translate("TrendEdgeParams", "路径两端点重合（(%1, %2)）：方向没有定义").arg(dR1, 0, 'f', 2).arg(dC1, 0, 'f', 2);
            return false;
        }
    } else {
        const double dA0 = c.value(QStringLiteral("arcAngleStart")).toDouble();
        const double dA1 = c.value(QStringLiteral("arcAngleEnd")).toDouble();
        if (std::abs(dA1 - dA0) < 1e-6) {   // 起止角相等：所有点重合在一处
            if (pErr) *pErr = QCoreApplication::translate("TrendEdgeParams", "圆弧起止角相等（都是 %1°）：所有点会重合在一处；整圈请填 0 与 360").arg(dA0, 0, 'f', 2);
            return false;
        }
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_path.bLine = bLine;
    m_path.dLineRow1 = c.value(QStringLiteral("lineRow1")).toDouble();
    m_path.dLineCol1 = c.value(QStringLiteral("lineCol1")).toDouble();
    m_path.dLineRow2 = c.value(QStringLiteral("lineRow2")).toDouble();
    m_path.dLineCol2 = c.value(QStringLiteral("lineCol2")).toDouble();
    m_path.dArcRow = c.value(QStringLiteral("arcRow")).toDouble();
    m_path.dArcCol = c.value(QStringLiteral("arcCol")).toDouble();
    m_path.dArcRadius = c.value(QStringLiteral("arcRadius")).toDouble();
    m_path.dArcStartDeg = c.value(QStringLiteral("arcAngleStart")).toDouble();
    m_path.dArcEndDeg = c.value(QStringLiteral("arcAngleEnd")).toDouble();
    m_path.nCount = c.value(QStringLiteral("count")).toInt();
    m_path.dLen1 = dLen1;
    m_path.dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();
    m_dSigma = dSigma;
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_strEdgeSelect = c.value(QStringLiteral("edgeSelect")).toString();
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();
    m_eReference = c.value(QStringLiteral("reference")).toString() == QLatin1String("median") ? trend::RefMode::Median : trend::RefMode::Fit;
    m_dDeviationTol = c.value(QStringLiteral("deviationTol")).toDouble();
    m_nDefectLenMin = c.value(QStringLiteral("defectLenMin")).toInt();
    m_dDeviationMax = c.value(QStringLiteral("deviationMax")).toDouble();
    m_dJumpMax = c.value(QStringLiteral("jumpMax")).toDouble();
    m_nDefectCountMax = c.value(QStringLiteral("defectCountMax")).toInt();
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    return true;
}

void TrendEdgeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("pathKind"), m_path.bLine ? QStringLiteral("line") : QStringLiteral("arc"));
    o.insert(QStringLiteral("lineRow1"), m_path.dLineRow1);
    o.insert(QStringLiteral("lineCol1"), m_path.dLineCol1);
    o.insert(QStringLiteral("lineRow2"), m_path.dLineRow2);
    o.insert(QStringLiteral("lineCol2"), m_path.dLineCol2);
    o.insert(QStringLiteral("arcRow"), m_path.dArcRow);
    o.insert(QStringLiteral("arcCol"), m_path.dArcCol);
    o.insert(QStringLiteral("arcRadius"), m_path.dArcRadius);
    o.insert(QStringLiteral("arcAngleStart"), m_path.dArcStartDeg);
    o.insert(QStringLiteral("arcAngleEnd"), m_path.dArcEndDeg);
    o.insert(QStringLiteral("count"), m_path.nCount);
    o.insert(QStringLiteral("measureLength1"), m_path.dLen1);
    o.insert(QStringLiteral("measureLength2"), m_path.dLen2);
    o.insert(QStringLiteral("sigma"), m_dSigma);
    o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition);
    o.insert(QStringLiteral("edgeSelect"), m_strEdgeSelect);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("reference"), m_eReference == trend::RefMode::Median ? QStringLiteral("median") : QStringLiteral("fit"));
    o.insert(QStringLiteral("deviationTol"), m_dDeviationTol);
    o.insert(QStringLiteral("defectLenMin"), m_nDefectLenMin);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);
    o.insert(QStringLiteral("deviationMax"), m_dDeviationMax);
    o.insert(QStringLiteral("jumpMax"), m_dJumpMax);
    o.insert(QStringLiteral("defectCountMax"), m_nDefectCountMax);
    o.insert(QStringLiteral("countMin"), m_nCountMin);
}

void TrendEdgeParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
