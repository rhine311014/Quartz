#include "CaliperArrayParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QVector<abi::ParamSpec>& CaliperArrayParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;

        // ---- 路径 ----
        abi::ParamSpec pk = spec("pathKind", "路径形状", T::Field, "路径", P::Enum, QStringLiteral("line"));
        pk.lstEnumText = {QStringLiteral("直线"), QStringLiteral("圆弧")};
        pk.lstEnumValue = {QStringLiteral("line"), QStringLiteral("arc")};
        pk.strTip = QStringLiteral("N 个卡尺沿这条路径均匀排开，每个的量测方向**垂直于路径**——圆弧上就是径向。"
                                   "焊缝/划片道用直线，O 形圈/轴承/瓶口用圆弧");
        v.push_back(pk);
        auto lineKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("line")}; return s; };
        auto arcKey  = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("arc")};  return s; };
        auto coord = [](const char* szKey, const char* szLabel, const char* szGroup, double dDef) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Field, szGroup, abi::ParamType::Double, dDef);
            s.varMin = -1e6; s.varMax = 1e6; s.nDecimals = 2; s.strSuffix = QStringLiteral("px");
            return s;
        };
        abi::ParamSpec l1 = coord("lineRow1", "起点行", "路径", 100.0);
        l1.strTip = QStringLiteral("相对基准坐标系。第一个卡尺落在起点、最后一个落在终点，其余等距排在中间");
        v.push_back(lineKey(l1));
        v.push_back(lineKey(coord("lineCol1", "起点列", "路径", 60.0)));
        v.push_back(lineKey(coord("lineRow2", "终点行", "路径", 100.0)));
        v.push_back(lineKey(coord("lineCol2", "终点列", "路径", 340.0)));
        v.push_back(arcKey(coord("arcRow", "圆心行", "路径", 200.0)));
        v.push_back(arcKey(coord("arcCol", "圆心列", "路径", 200.0)));
        abi::ParamSpec ar = coord("arcRadius", "半径", "路径", 100.0);
        ar.varMin = 1.0;
        ar.strTip = QStringLiteral("卡尺中心落在这个半径上，量测方向沿径向——所以搜索半长要按「壁厚可能在哪个区间」给");
        v.push_back(arcKey(ar));
        abi::ParamSpec a0 = spec("arcAngleStart", "起始角", T::Field, "路径", P::Double, 0.0);
        a0.varMin = -360.0; a0.varMax = 360.0; a0.nDecimals = 2; a0.strSuffix = QStringLiteral("°");
        v.push_back(arcKey(a0));
        abi::ParamSpec a1 = spec("arcAngleEnd", "终止角", T::Field, "路径", P::Double, 360.0);
        a1.varMin = -360.0; a1.varMax = 360.0; a1.nDecimals = 2; a1.strSuffix = QStringLiteral("°");
        a1.strTip = QStringLiteral("整圈填 0 与 360。整圈时首尾两个卡尺会重合在同一处，算子会自动少布一个（见 .cpp 说明）");
        v.push_back(arcKey(a1));

        // ---- 卡尺 ----
        abi::ParamSpec cn = spec("count", "卡尺个数", T::Field, "卡尺", P::Int, 10);
        cn.varMin = 2; cn.varMax = 500;
        cn.strTip = QStringLiteral("均匀排开的卡尺数。个数直接决定耗时，也决定「均匀性」这个结论的分辨力——"
                                   "只布 3 个量不出中间的局部缩颈");
        v.push_back(cn);
        abi::ParamSpec ml1 = spec("measureLength1", "搜索半长", T::Field, "卡尺", P::Double, 30.0);
        ml1.varMin = 2.0; ml1.varMax = 500.0; ml1.nDecimals = 1; ml1.strSuffix = QStringLiteral("px");
        ml1.strTip = QStringLiteral("沿量测方向（垂直路径）的半长。要罩得住特征可能出现的整个范围，但别大到把邻近的别的边也扫进来");
        v.push_back(ml1);
        abi::ParamSpec ml2 = spec("measureLength2", "卡尺半宽", T::Field, "卡尺", P::Double, 5.0);
        ml2.varMin = 1.0; ml2.varMax = 200.0; ml2.nDecimals = 1; ml2.strSuffix = QStringLiteral("px");
        ml2.strTip = QStringLiteral("沿路径方向的半宽，相当于每个卡尺「多厚」。大一点更抗噪，但会把这一段内的变化平均掉——"
                                    "量均匀性时它不宜超过相邻卡尺间距的一半，否则相邻两个会互相重叠、读数不独立");
        v.push_back(ml2);
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 10.0; sg.nDecimals = 1;
        sg.strTip = QStringLiteral("HALCON measure 的 Sigma：须 ≤ 0.5×搜索半长，否则一条边都量不到。"
                                   "噪声大就往上提（A2 实测能改善重复性），代价是分辨不开靠得很近的两条边");
        v.push_back(sg);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗"),
                          QStringLiteral("全部·最强"), QStringLiteral("正向·最强"), QStringLiteral("负向·最强")};
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative"),
                           QStringLiteral("all_strongest"), QStringLiteral("positive_strongest"), QStringLiteral("negative_strongest")};
        tr.strTip = QStringLiteral("*_strongest 只有量宽模式可用（measure_pos 不认这三档），参数层会拦");
        v.push_back(tr);
        abi::ParamSpec md = spec("mode", "量测模式", T::Field, "卡尺", P::Enum, QStringLiteral("pairs"));
        md.lstEnumText = {QStringLiteral("边对量宽"), QStringLiteral("单边找位")};
        md.lstEnumValue = {QStringLiteral("pairs"), QStringLiteral("pos")};
        md.strTip = QStringLiteral("量宽=每个卡尺量一对边的距离（缝宽、壁厚）；找位=量单条边相对路径的有符号偏移（轮廓起伏、跳动）");
        v.push_back(md);
        abi::ParamSpec ps_ = spec("pairSelect", "取对", T::Field, "卡尺", P::Enum, QStringLiteral("widest"));
        ps_.lstEnumText = {QStringLiteral("首对"), QStringLiteral("末对"), QStringLiteral("最宽")};
        ps_.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("widest")};
        ps_.strDependKey = QStringLiteral("mode"); ps_.lstShowWhen = {QStringLiteral("pairs")};
        v.push_back(ps_);
        abi::ParamSpec es = spec("edgeSelect", "取边", T::Field, "卡尺", P::Enum, QStringLiteral("first"));
        es.lstEnumText = {QStringLiteral("首边"), QStringLiteral("末边"), QStringLiteral("最强")};
        es.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("strongest")};
        es.strDependKey = QStringLiteral("mode"); es.lstShowWhen = {QStringLiteral("pos")};
        v.push_back(es);
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "卡尺", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        ip.strTip = QStringLiteral("阵列里除少数几个外每个卡尺都带角度，取样点落在像素之间，最近邻会抹平亚像素信息；缺省双线性");
        v.push_back(ip);

        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 100);
        mo.varMin = 0; mo.varMax = 500;
        mo.strTip = QStringLiteral("卡尺数上百时全画会把显示包撑大、拖慢界面线程；超过这个数就只画路径不画每个框");
        v.push_back(mo);

        // ---- 判定 ----
        // 20260913 ZJH 四条合起来才是完整的「均匀性」口径：两条限住极值（有没有哪一处太窄/太宽），
        // 极差限住离散度（整体齐不齐——这一条才是均匀性本身），个数限住覆盖率（有没有几处根本没量到，
        // 那往往意味着那里根本没有特征，比"量到但超差"更严重）
        abi::ParamSpec vmin = spec("valueMin", "量测值下限", T::Judge, "判定", P::Double, -1e9);
        vmin.varMin = -1e9; vmin.varMax = 1e9; vmin.nDecimals = 3; vmin.strSuffix = QStringLiteral("px");
        vmin.strTip = QStringLiteral("对**每一个**卡尺的读数生效：最小的那个低于它就判 NG");
        v.push_back(vmin);
        abi::ParamSpec vmax = spec("valueMax", "量测值上限", T::Judge, "判定", P::Double, 1e9);
        vmax.varMin = -1e9; vmax.varMax = 1e9; vmax.nDecimals = 3; vmax.strSuffix = QStringLiteral("px");
        v.push_back(vmax);
        abi::ParamSpec rmax = spec("rangeMax", "极差上限", T::Judge, "判定", P::Double, 1e9);
        rmax.varMin = -1e9; rmax.varMax = 1e9; rmax.nDecimals = 3; rmax.strSuffix = QStringLiteral("px");
        rmax.strTip = QStringLiteral("最大读数减最小读数的上限——**均匀性本身**。上下限都合格但极差超了，说明这一条/这一圈不齐");
        v.push_back(rmax);
        abi::ParamSpec cmin = spec("countMin", "量到个数下限", T::Judge, "判定", P::Int, 0);
        cmin.varMin = 0; cmin.varMax = 500;
        cmin.strTip = QStringLiteral("0 = 不判。有几处根本量不到往往比「量到但超差」更严重——那说明那里压根没有特征");
        v.push_back(cmin);
        return v;
    }();
    return s_vecSpecs;
}

bool CaliperArrayParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "CaliperArray")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();
    // 校验 1：与单卡尺同一条 HALCON 硬约束——gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1。
    // 越界时 HALCON 不报错，只是**一条边都量不到**：现场看到的是「零件没问题却整排都 NG」，最难查
    if (dSigma > 0.5 * dLen1) {
        if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "sigma=%1 过大：须 ≤ 0.5×搜索半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;
    }
    // 校验 2：measure_pos 的 Transition 只有 all/negative/positive；*_strongest 是 measure_pairs 专有的。
    // 单边模式下选了它 HALCON 直接抛异常、整个节点记 Failed（故障色），在参数层拒绝现场当场就能改回来
    const QString strMode = c.value(QStringLiteral("mode")).toString();
    const QString strTransition = c.value(QStringLiteral("transition")).toString();
    if (strMode == QStringLiteral("pos") && strTransition.endsWith(QStringLiteral("_strongest"))) {
        if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "单边模式不支持 *_strongest（当前边极性 %1）：measure_pos 只认 all/positive/negative").arg(strTransition);
        return false;
    }
    const QString strPathKind = c.value(QStringLiteral("pathKind")).toString();
    if (strPathKind == QStringLiteral("line")) {
        // 校验 3：路径两端点重合 ⇒ 方向没有定义，N 个卡尺会全挤在一点、方向角是 atan2(0,0)
        const double dR1 = c.value(QStringLiteral("lineRow1")).toDouble(), dC1 = c.value(QStringLiteral("lineCol1")).toDouble();
        const double dR2 = c.value(QStringLiteral("lineRow2")).toDouble(), dC2 = c.value(QStringLiteral("lineCol2")).toDouble();
        if (std::hypot(dR2 - dR1, dC2 - dC1) < 1e-6) {
            if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "路径两端点重合（(%1, %2)）：方向没有定义，N 个卡尺会全挤在一点")
                                  .arg(dR1, 0, 'f', 2).arg(dC1, 0, 'f', 2);
            return false;
        }
    } else {
        // 校验 4：圆弧起止角相等 ⇒ 同上，所有卡尺重合在一处
        const double dA0 = c.value(QStringLiteral("arcAngleStart")).toDouble();
        const double dA1 = c.value(QStringLiteral("arcAngleEnd")).toDouble();
        if (std::abs(dA1 - dA0) < 1e-6) {
            if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "圆弧起止角相等（都是 %1°）：所有卡尺会重合在一处；整圈请填 0 与 360").arg(dA0, 0, 'f', 2);
            return false;
        }
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strPathKind = strPathKind;
    m_dLineRow1 = c.value(QStringLiteral("lineRow1")).toDouble();
    m_dLineCol1 = c.value(QStringLiteral("lineCol1")).toDouble();
    m_dLineRow2 = c.value(QStringLiteral("lineRow2")).toDouble();
    m_dLineCol2 = c.value(QStringLiteral("lineCol2")).toDouble();
    m_dArcRow = c.value(QStringLiteral("arcRow")).toDouble();
    m_dArcCol = c.value(QStringLiteral("arcCol")).toDouble();
    m_dArcRadius = c.value(QStringLiteral("arcRadius")).toDouble();
    m_dArcAngleStartDeg = c.value(QStringLiteral("arcAngleStart")).toDouble();
    m_dArcAngleEndDeg = c.value(QStringLiteral("arcAngleEnd")).toDouble();
    m_nCount = c.value(QStringLiteral("count")).toInt();
    m_dLen1 = dLen1;
    m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();
    m_dSigma = dSigma;
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = strTransition;
    m_strMode = strMode;
    m_strPairSelect = c.value(QStringLiteral("pairSelect")).toString();
    m_strEdgeSelect = c.value(QStringLiteral("edgeSelect")).toString();
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();
    m_dValueMin = c.value(QStringLiteral("valueMin")).toDouble();
    m_dValueMax = c.value(QStringLiteral("valueMax")).toDouble();
    m_dRangeMax = c.value(QStringLiteral("rangeMax")).toDouble();
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    return true;
}

void CaliperArrayParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("pathKind"), m_strPathKind);
    o.insert(QStringLiteral("lineRow1"), m_dLineRow1);
    o.insert(QStringLiteral("lineCol1"), m_dLineCol1);
    o.insert(QStringLiteral("lineRow2"), m_dLineRow2);
    o.insert(QStringLiteral("lineCol2"), m_dLineCol2);
    o.insert(QStringLiteral("arcRow"), m_dArcRow);
    o.insert(QStringLiteral("arcCol"), m_dArcCol);
    o.insert(QStringLiteral("arcRadius"), m_dArcRadius);
    o.insert(QStringLiteral("arcAngleStart"), m_dArcAngleStartDeg);
    o.insert(QStringLiteral("arcAngleEnd"), m_dArcAngleEndDeg);
    o.insert(QStringLiteral("count"), m_nCount);
    o.insert(QStringLiteral("measureLength1"), m_dLen1);
    o.insert(QStringLiteral("measureLength2"), m_dLen2);
    o.insert(QStringLiteral("sigma"), m_dSigma);
    o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition);
    o.insert(QStringLiteral("mode"), m_strMode);
    o.insert(QStringLiteral("pairSelect"), m_strPairSelect);
    o.insert(QStringLiteral("edgeSelect"), m_strEdgeSelect);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);
    o.insert(QStringLiteral("valueMin"), m_dValueMin);
    o.insert(QStringLiteral("valueMax"), m_dValueMax);
    o.insert(QStringLiteral("rangeMax"), m_dRangeMax);
    o.insert(QStringLiteral("countMin"), m_nCountMin);
}

void CaliperArrayParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
