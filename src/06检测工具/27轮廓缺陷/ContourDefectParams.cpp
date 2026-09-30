#include "ContourDefectParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QStringList>
#include <QVariantMap>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QStringList& ContourDefectParams::algorithmsFor(const QString& strShape) {
    // 20260913 ZJH 每张表的**第一个**是该形状的缺省稳健算法，界面的枚举缺省也取它
    static const QStringList s_lstLine{QStringLiteral("tukey"), QStringLiteral("huber"), QStringLiteral("regression")};
    static const QStringList s_lstCircle{QStringLiteral("atukey"), QStringLiteral("geotukey"),
                                         QStringLiteral("algebraic"), QStringLiteral("geometric")};
    static const QStringList s_lstEllipse{QStringLiteral("ftukey"), QStringLiteral("geotukey"),
                                          QStringLiteral("fitzgibbon"), QStringLiteral("geometric")};
    if (strShape == QStringLiteral("circle")) return s_lstCircle;
    if (strShape == QStringLiteral("ellipse")) return s_lstEllipse;
    return s_lstLine;
}

const QVector<abi::ParamSpec>& ContourDefectParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec sh = spec("shape", "理想几何", T::Field, "量测", P::Enum, QStringLiteral("line"));
        sh.lstEnumText = {QStringLiteral("直线"), QStringLiteral("圆"), QStringLiteral("椭圆")};
        sh.lstEnumValue = {QStringLiteral("line"), QStringLiteral("circle"), QStringLiteral("ellipse")};
        sh.strTip = QStringLiteral("拿什么当「本该是什么样」的参照。轮廓与它的偏差就是缺陷。椭圆那一档比线/圆慢一些——椭圆没有闭式最近点，算残差要先生成一条稠密的理想轮廓再逐点求距离");
        v.push_back(sh);
        abi::ParamSpec roi = spec("roi", "检测区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 200.0}, {"col", 200.0}, {"phi", 0.0}, {"len1", 100.0}, {"len2", 20.0}});
        roi.lstEnumText = {QStringLiteral("rect2")};
        roi.strTip = QStringLiteral("框住要检的那一段边。**框里只能有想检的那条边**——算子不猜「该拟合哪一条」，"
                                    "猜错了现场根本看不出来。直线模式下长轴（phi 方向）要顺着边摆，"
                                    "**符号也由它定**：正 = 沿长轴方向的左侧，把 ROI 转 180° 就能翻过来");
        v.push_back(roi);

        abi::ParamSpec ea = spec("edgeAlpha", "提边平滑", T::Field, "边提取", P::Double, 1.0);
        ea.varMin = 0.2; ea.varMax = 10.0; ea.nDecimals = 1;
        ea.strTip = QStringLiteral("edges_sub_pix 的 Alpha：越大越平滑、越抗噪，但小缺陷会被抹掉");
        v.push_back(ea);
        abi::ParamSpec el = spec("edgeLow", "提边低阈值", T::Field, "边提取", P::Double, 20.0);
        el.varMin = 1.0; el.varMax = 255.0; el.nDecimals = 1; v.push_back(el);
        abi::ParamSpec eh = spec("edgeHigh", "提边高阈值", T::Field, "边提取", P::Double, 40.0);
        eh.varMin = 1.0; eh.varMax = 255.0; eh.nDecimals = 1;
        eh.strTip = QStringLiteral("canny 的滞后阈值，须**高于**低阈值：高阈值决定哪些点算起点，低阈值决定沿着边跟多远");
        v.push_back(eh);
        abi::ParamSpec mcl = spec("minContourLength", "最短轮廓", T::Field, "边提取", P::Double, 10.0);
        mcl.varMin = 1.0; mcl.varMax = 10000.0; mcl.nDecimals = 1;
        mcl.strTip = QStringLiteral("短于它的轮廓当噪声丢掉。提边常把一条边打断成几截，算子会先把相邻的接回去，"
                                    "再取**最长**的那条来拟合");
        v.push_back(mcl);
        // 20260929 ZJH 讲义精读 P2：edges_sub_pix 的单帧上限（set_operator_timeout，文档写明它支持取消式超时）。
        // 与形状匹配 / 灰度匹配同键同口径：0 = 自动（10 秒兜底）
        abi::ParamSpec tmo = spec("timeoutMs", "单帧提边上限", T::Hidden, "边提取", P::Int, 0);
        tmo.varMin = 0; tmo.varMax = 60000; tmo.strSuffix = QStringLiteral("ms");
        tmo.strTip = QStringLiteral("毫秒；0 = 自动（10 秒兜底）。超时按业务 NG 处理（没提完边），绝不无限期等待");
        v.push_back(tmo);

        abi::ParamSpec fa = spec("fitAlgorithm", "拟合算法", T::Field, "拟合", P::Enum, QStringLiteral("tukey"));
        // 20260913 ZJH 枚举表把**两种形状的算法名合在一起列**，再由 fromSet 按形状拦住跨用的组合。
        // 为什么不做成随形状切换的两张表：ParamSpec 的 lstEnumValue 是静态的，
        // 界面按它渲染下拉框、没有「随另一个键换表」的机制（strDependKey 只管显示与否）。
        // 合表 + 跨键校验是现有机制下唯一能做对的形态，错误文案会把该形状的可选值列出来
        // 20260913 ZJH 注意 geotukey / geometric 两个名字**圆与椭圆共用**（HALCON 就是这么定的），
        // 所以这张合表里它们各只出现一次，跨键校验按形状各自的白名单判
        fa.lstEnumText = {QStringLiteral("直线·tukey 稳健"), QStringLiteral("直线·huber 稳健"), QStringLiteral("直线·regression 非稳健"),
                          QStringLiteral("圆·atukey 稳健"), QStringLiteral("圆·algebraic 非稳健"),
                          QStringLiteral("椭圆·ftukey 稳健"), QStringLiteral("椭圆·fitzgibbon 非稳健"),
                          QStringLiteral("圆/椭圆·geotukey 稳健"), QStringLiteral("圆/椭圆·geometric 非稳健")};
        fa.lstEnumValue = {QStringLiteral("tukey"), QStringLiteral("huber"), QStringLiteral("regression"),
                           QStringLiteral("atukey"), QStringLiteral("algebraic"),
                           QStringLiteral("ftukey"), QStringLiteral("fitzgibbon"),
                           QStringLiteral("geotukey"), QStringLiteral("geometric")};
        fa.strTip = QStringLiteral("**必须用稳健算法**（tukey / huber 族），这是本节点成败的关键："
                                   "普通最小二乘会被大缺口整体拽偏，于是缺口把自己藏掉一半，而且**缺口越大藏得越多**——"
                                   "恰好在最该报警的时候最不准。非稳健档只留给诊断用。"
                                   "注意算法名三种形状各不相同：直线 tukey/huber、圆 atukey、椭圆 ftukey（geotukey 圆与椭圆共用）");
        v.push_back(fa);

        abi::ParamSpec tol = spec("tolerance", "缺陷容差", T::Field, "判据", P::Double, 1.0);
        tol.varMin = 0.01; tol.varMax = 1000.0; tol.nDecimals = 3; tol.strSuffix = QStringLiteral("px");
        tol.strTip = QStringLiteral("残差绝对值超过它才算缺陷。取值要盖过正常的边缘抖动（完好件上的 fitResidual 是参考）");
        v.push_back(tol);
        // ---- 20260916 ZJH M6e P3（书 10.3.2）：提边碎片怎么接回一条 ----
        abi::ParamSpec jm = spec("joinMode", "碎片连接方式", T::Field, "提边", P::Enum, QStringLiteral("adjacent"));
        jm.lstEnumValue = {QStringLiteral("adjacent"), QStringLiteral("collinear")};
        jm.lstEnumText = {QStringLiteral("端点相邻"), QStringLiteral("共线")};
        jm.strTip = QStringLiteral("**端点相邻**（union_adjacent_contours_xld）：两截的端点离得近就接，不管方向——转角处会把相交的另一条边也接进来。"
                                   "**共线**（union_collinear_contours_xld）：只接落在同一条直线上的两截，方向差、横向错位都有上限——"
                                   "边被一个缺口/遮挡断成两截时用它，缺口对面的边不会被误接。书 10.3.2：共线用 collinear、同向邻近用 straight、端点邻近用 adjacent");
        v.push_back(jm);
        abi::ParamSpec jg = spec("joinGap", "连接最大间距", T::Field, "提边", P::Double, 10.0);
        jg.varMin = 0.0; jg.varMax = 1000.0; jg.nDecimals = 1; jg.strSuffix = QStringLiteral("px");
        jg.strTip = QStringLiteral("两截端点相距不超过它才接。共线模式下可以放大到缺口的尺寸——只接共线的，放大不会误接转角");
        v.push_back(jg);
        abi::ParamSpec gm = spec("gapMax", "允许断开点数", T::Field, "判据", P::Int, 2);
        gm.varMin = 0; gm.varMax = 50;
        gm.strTip = QStringLiteral("并段时允许中间有几个点回到容差内。设成 0 的话，边缘噪声会把一个缺口切成好几个");
        v.push_back(gm);
        abi::ParamSpec mdl = spec("minDefectLength", "最短缺陷", T::Field, "判据", P::Double, 3.0);
        mdl.varMin = 0.0; mdl.varMax = 10000.0; mdl.nDecimals = 1; mdl.strSuffix = QStringLiteral("px");
        mdl.strTip = QStringLiteral("弧长短于它的段丢掉——单点毛刺多半是噪声");
        v.push_back(mdl);

        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 100);
        mo.varMin = 0; mo.varMax = 500; v.push_back(mo);

        auto judge = [](const char* szKey, const char* szLabel, const char* szTip, const char* szUnit) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, 1e9);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; s.strSuffix = QString::fromUtf8(szUnit);   // 20260930 ZJH P6g 前置修复：「个」按 UTF-8 转
            s.strTip = QString::fromUtf8(szTip);
            return s;
        };
        // 20260913 ZJH 毛刺与缺口**分开判**：两者是不同的缺陷，公差往往也不同
        //（毛刺 0.1 mm 可接受、缺口 0.05 mm 就报废）。合成一条「最大偏差」等于把这个区别丢掉
        v.push_back(judge("outwardMax", "毛刺高度上限", "凸出理想几何的最大偏差。与缺口分开判——两者是不同的缺陷，公差往往也不同", "px"));
        v.push_back(judge("inwardMax", "缺口深度上限", "凹进理想几何的最大偏差（取绝对值）", "px"));
        v.push_back(judge("countMax", "缺陷个数上限", "连续超差的点并成一段算一个缺陷，不是逐点计数", "个"));
        v.push_back(judge("lengthMax", "最长缺陷上限", "单个缺陷段的弧长上限。一条浅而长的划伤与一个深而窄的崩边，靠它区分", "px"));
        return v;
    }();
    return s_vecSpecs;
}

bool ContourDefectParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "ContourDefect")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const QString strShape = c.value(QStringLiteral("shape")).toString();
    const QString strAlgo = c.value(QStringLiteral("fitAlgorithm")).toString();
    const QStringList& lstOk = algorithmsFor(strShape);
    if (!lstOk.contains(strAlgo)) {
        if (pErr) *pErr = QCoreApplication::translate("ContourDefectParams", "形状「%1」不支持拟合算法「%2」，可选：%3。"
                                         "HALCON 的稳健算法名三种形状各不相同：直线 tukey/huber、圆 atukey/geotukey、椭圆 ftukey/geotukey")
                              .arg(strShape, strAlgo, lstOk.join(QStringLiteral(" / ")));
        return false;
    }
    // 20260913 ZJH **不要在这里写「单键越出自己 varMin/varMax 就拒绝」的检查——那是死代码。**
    // 本函数开头那句 validate() 对越界值是**静默钳到边界**、不是拒绝，所以走到这里的每个键
    // 都已经落在自己的 [varMin, varMax] 里。容差的 varMin=0.01 已经保证了它大于 0，
    // 再写一条 `<= 0 就拒绝` 永远进不去；JSON 路径也绕不过去（fromJson → fromSet → 同一句 validate）。
    // 只有**跨键**约束（如下面那条高阈值必须大于低阈值）才是这里该管的事。
    // 这条教训在本切片犯了两次（斑点的格子数、这里的容差），记在两处
    const double dTol = c.value(QStringLiteral("tolerance")).toDouble();
    const double dLow = c.value(QStringLiteral("edgeLow")).toDouble();
    const double dHigh = c.value(QStringLiteral("edgeHigh")).toDouble();
    if (dHigh <= dLow) {
        if (pErr) *pErr = QCoreApplication::translate("ContourDefectParams", "提边高阈值 %1 必须大于低阈值 %2：canny 的滞后阈值，高的决定起点、低的决定跟多远")
                              .arg(dHigh, 0, 'f', 1).arg(dLow, 0, 'f', 1);
        return false;
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strShape = strShape;
    const QVariantMap mapRoi = c.value(QStringLiteral("roi")).toMap();
    m_roi.dRow = mapRoi.value(QStringLiteral("row")).toDouble();
    m_roi.dCol = mapRoi.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = mapRoi.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = mapRoi.value(QStringLiteral("len1")).toDouble();
    m_roi.dLen2 = mapRoi.value(QStringLiteral("len2")).toDouble();
    m_dEdgeAlpha = c.value(QStringLiteral("edgeAlpha")).toDouble();
    m_dEdgeLow = dLow;
    m_dEdgeHigh = dHigh;
    m_dMinContourLength = c.value(QStringLiteral("minContourLength")).toDouble();
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();   // 20260929 ZJH 旧配方没有这个键时 validate 补缺省 0
    m_strFitAlgorithm = strAlgo;
    m_dTolerance = dTol;
    m_nGapMax = c.value(QStringLiteral("gapMax")).toInt();
    m_strJoinMode = c.value(QStringLiteral("joinMode")).toString();
    m_dJoinGap = c.value(QStringLiteral("joinGap")).toDouble();
    m_dMinDefectLength = c.value(QStringLiteral("minDefectLength")).toDouble();
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    m_dOutwardMax = c.value(QStringLiteral("outwardMax")).toDouble();
    m_dInwardMax = c.value(QStringLiteral("inwardMax")).toDouble();
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    m_dLengthMax = c.value(QStringLiteral("lengthMax")).toDouble();
    return true;
}

void ContourDefectParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("shape"), m_strShape);
    QJsonObject roi;
    roi.insert(QStringLiteral("row"), m_roi.dRow);
    roi.insert(QStringLiteral("col"), m_roi.dCol);
    roi.insert(QStringLiteral("phi"), m_roi.dPhi);
    roi.insert(QStringLiteral("len1"), m_roi.dLen1);
    roi.insert(QStringLiteral("len2"), m_roi.dLen2);
    o.insert(QStringLiteral("roi"), roi);
    o.insert(QStringLiteral("edgeAlpha"), m_dEdgeAlpha);
    o.insert(QStringLiteral("edgeLow"), m_dEdgeLow);
    o.insert(QStringLiteral("edgeHigh"), m_dEdgeHigh);
    o.insert(QStringLiteral("minContourLength"), m_dMinContourLength);
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);   // 20260929 ZJH
    o.insert(QStringLiteral("fitAlgorithm"), m_strFitAlgorithm);
    o.insert(QStringLiteral("tolerance"), m_dTolerance);
    o.insert(QStringLiteral("gapMax"), m_nGapMax);
    o.insert(QStringLiteral("joinMode"), m_strJoinMode);
    o.insert(QStringLiteral("joinGap"), m_dJoinGap);
    o.insert(QStringLiteral("minDefectLength"), m_dMinDefectLength);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);
    o.insert(QStringLiteral("outwardMax"), m_dOutwardMax);
    o.insert(QStringLiteral("inwardMax"), m_dInwardMax);
    o.insert(QStringLiteral("countMax"), m_dCountMax);
    o.insert(QStringLiteral("lengthMax"), m_dLengthMax);
}

void ContourDefectParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
