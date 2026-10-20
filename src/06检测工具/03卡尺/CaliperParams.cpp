#include "CaliperParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
const QVector<abi::ParamSpec>& CaliperParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("measureRoi", "量测矩形", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"phi", 0.0}, {"len1", 100.0}, {"len2", 10.0}});
        roi.lstEnumText = {QStringLiteral("rect2")}; roi.strTip = QStringLiteral("相对基准坐标系；phi 为弧度，len1 沿量测方向的半长"); v.push_back(roi);
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0); sg.varMin = 0.4; sg.varMax = 10.0;
        // 20260910 ZJH 提示里点名 HALCON 的硬约束：gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1（量测半长），
        // 超了滤波核比量测框还长，一条边都量不到；applyParams 会按这条拒绝，提示先在界面上把话讲清楚
        sg.strTip = QStringLiteral("HALCON measure 的 Sigma：须 ≤ 0.5×量测半长（len1），否则量不到边"); v.push_back(sg);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20260910 ZJH T2 P1 追加三个 *_strongest：measure_pairs 的 Transition 认这六个取值。「最强」档的真实语义
        // （修复轮 1 实测）：连续同极性的一串边只取幅值最强的那条参与配对（all 取先出现的那条），不是「只出最强的一对」——
        // 边缘带毛刺/阶梯时能顶掉弱边，比事后在 all 里挑更抗噪；measure_pos 不认它们（见 fromSet 的校验 2）
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗"), QStringLiteral("全部·最强"), QStringLiteral("正向·最强"), QStringLiteral("负向·最强")};
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative"), QStringLiteral("all_strongest"), QStringLiteral("positive_strongest"), QStringLiteral("negative_strongest")};
        tr.strTip = QStringLiteral("measure_pairs 的 Transition；*_strongest：连续同极性的边只取幅值最强的一条参与配对（不是只出一对），仅边对模式可用"); v.push_back(tr);
        abi::ParamSpec sel = spec("pairSelect", "取对", T::Field, "边提取", P::Enum, QStringLiteral("widest"));
        // 20261021 ZJH Q16a-P2（设计 R2，取舍 A-d）：加一档「全部」——测一排等距物的行间距（MERLIC Measure Row Spacing）：
        // 量测值 = 全部宽度的均值，另出间隙宽 gaps、中心距 pitches。「最宽」的语义不变（它本来也取全部、量测值取最宽）
        sel.lstEnumText = {QStringLiteral("首对"), QStringLiteral("末对"), QStringLiteral("最宽"), QStringLiteral("全部（测行间距）")};
        sel.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("widest"), QStringLiteral("all")};
        sel.strTip = QStringLiteral("首对 / 末对 / 最宽：量测值取那一对的宽度；全部：量测值取全部宽度的均值。"
                                    "最宽与全部都会取回所有边对，拿到两对以上时另出间隙宽（gaps）、中心距（pitches）与节距统计");
        // 20260910 ZJH 取对只在边对模式下有意义，单边模式由 edgeSelect 说了算：给依赖键，界面切到 pos 时这一行自动收起
        sel.strDependKey = QStringLiteral("mode"); sel.lstShowWhen = {QStringLiteral("pairs")}; v.push_back(sel);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260910 ZJH T2 P1 标签由「宽度下/上限」改成「量测值下/上限」：同一对限值在边对模式限宽度、在单边模式限有符号位置，
        // 写死「宽度」在 pos 模式下就是错的（键名与语义都没变，只改现场看到的这行字）
        abi::ParamSpec mn = spec("min", "量测值下限", T::Judge, "判定", P::Double, -1e9); mn.varMin = -1e9; mn.varMax = 1e9; mn.strSuffix = QStringLiteral("px"); mn.nDecimals = 3; v.push_back(mn);
        abi::ParamSpec mx = spec("max", "量测值上限", T::Judge, "判定", P::Double, 1e9); mx.varMin = -1e9; mx.varMax = 1e9; mx.strSuffix = QStringLiteral("px"); mx.nDecimals = 3; v.push_back(mx);
        // 20260910 ZJH T2 P1 新键一律追加在现有条目之后：JSON 按键名读写，顺序只影响属性表的排布，不影响老配方兼容
        abi::ParamSpec md = spec("mode", "量测模式", T::Field, "量测", P::Enum, QStringLiteral("pairs"));
        md.lstEnumText = {QStringLiteral("边对量宽"), QStringLiteral("单边找位")}; md.lstEnumValue = {QStringLiteral("pairs"), QStringLiteral("pos")};
        // 20260918 ZJH 用户现场：在卡尺里找不到「找直线」，只看到「取对」。卡尺天生是**一条量测线**上的量边工具（一对边量宽、
        // 或单边找位），要沿一条边拟合出**直线**（位置 + 角度 + 直线度）是「拟合直线」节点的活（它内部就是多把卡尺 + 拟合），
        // 提示里直接点名，省得在这里翻参数
        md.strTip = QStringLiteral("边对量宽 = measure_pairs 量一对边的宽度；单边找位 = measure_pos 找单条边的位置。"
                                   "要沿一条边**拟合直线**（角度/直线度）请用「拟合直线」节点；要一圈边拟合圆用「找圆」"); v.push_back(md);
        abi::ParamSpec es = spec("edgeSelect", "取边", T::Field, "量测", P::Enum, QStringLiteral("first"));
        es.lstEnumText = {QStringLiteral("首边"), QStringLiteral("末边"), QStringLiteral("最强")}; es.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("strongest")};
        // 20260910 ZJH 「最强」HALCON 的 measure_pos Select 里没有这一档，实现里先用 all 取回全部边再按 |Amplitude| 挑
        es.strTip = QStringLiteral("measure_pos 的 Select；最强=幅值绝对值最大的那条边（并列取先出现的）");
        es.strDependKey = QStringLiteral("mode"); es.lstShowWhen = {QStringLiteral("pos")}; v.push_back(es);
        // 20260912 ZJH A2-T3：缺省由 nearest_neighbor 改成 **bilinear**（用户 09-12「全做」已批准这条行为变更）。
        // 依据是 A2-T1 评测台的实测（TestSubpixelAccuracy.cpp，合成阶跃边 + 高斯 PSF 0.8 px，八个亚像素相位）：
        // 量测框带 0.3 rad 旋转时，平均 |定位偏差| 最近邻 0.1199 px、双线性 0.0051 px、双三次 0.0079 px ——
        // 最近邻差约 23 倍。而位置修正（基准系）几乎必然带旋转角，所以旧缺省意味着现场跑的一直是最差那一档。
        // 耗时不再是换挡的阻力：A2-T2 把量测句柄改成缓存复用 + translate_measure 之后，双线性单次 7.9 μs，
        // 比原先「每帧重建 + 最近邻」的 9.8 μs 还快（实测表见 CaliperTool.h）。
        // 影响面：老配方**没有**存过这个键（实测 recipes/*.json 全无 interpolation），所以加载后一律落到新缺省，
        // 测量读数会有微小但非零的变化，判定上下限可能需要重标——这一条记在验收记录里，不是静默变更。
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        ip.strTip = QStringLiteral("gen_measure_rectangle2 的 Interpolation：框带角度时最近邻会把亚像素信息抹平（实测偏差约为双线性的 23 倍），缺省双线性；最近邻只在明确不需要亚像素精度且要极致节拍时选"); v.push_back(ip);
        // 20260913 ZJH M6b / U-06 调参辅助：灰度剖面与边候选列表。缺省**关**——
        // 剖面每帧几百个数、候选列表每帧几十条，产线运行时没人看，开着白占结果表与显示包的带宽。
        // 设置窗口那个可拖阈值线的曲线控件（ProfileChart，属界面线）在进入调参时把它打开就行。
        // 候选列表刻意按**极低阈值**取（不是按用户设的 threshold）：界面拖阈值线时靠这张全量表
        // 即时重画哪些候选在线上、哪些在线下，不必每拖一格就重跑一遍算子
        abi::ParamSpec op = spec("outputProfile", "输出幅值曲线", T::Expert, "输出", P::Bool, false);
        op.strTip = QStringLiteral("输出沿量测方向的灰度剖面（profile）与全部边候选（edgePos/edgeAmp），"
                                   "供设置窗口画曲线、拖阈值线。产线运行时请关掉——每帧几百个数，没人看");
        v.push_back(op);
        // 20261021 ZJH Q16a-P2（设计 R2，取舍 A-c）：节距判定。缺省 ∓1e9 = 不判（老配方不变 NG）；
        // 下限管「最小节距」、上限管「最大节距」——一排里有一个间距不对就判不过。
        // Q16a 评审 B-S1：键按「检查项来源字段 + Min / Max」起名（来源是 pitchMin / pitchMax），判定页与运行画面的「改限」才找得到——
        // 原先叫 pitchLow / pitchHigh，改限找不到精确键就回落到裸 min / max（宽度限），改的是宽度。
        // 评审 A-A12 / B-M3：只在「最宽 / 全部」档显示（首对 / 末对只有一对，设了就恒 NG）
        abi::ParamSpec pl = spec("pitchMinMin", "最小节距下限", T::Judge, "判定", P::Double, -1e9);
        pl.varMin = -1e9; pl.varMax = 1e9; pl.strSuffix = QStringLiteral("px"); pl.nDecimals = 3;
        pl.strTip = QStringLiteral("相邻两对中点的距离（中心距）里最小的那个不得低于它；取对选「最宽」或「全部」、拿到两对以上才有节距");
        pl.strDependKey = QStringLiteral("pairSelect"); pl.lstShowWhen = {QStringLiteral("widest"), QStringLiteral("all")};
        v.push_back(pl);
        abi::ParamSpec ph = spec("pitchMaxMax", "最大节距上限", T::Judge, "判定", P::Double, 1e9);
        ph.varMin = -1e9; ph.varMax = 1e9; ph.strSuffix = QStringLiteral("px"); ph.nDecimals = 3;
        ph.strTip = QStringLiteral("中心距里最大的那个不得高于它");
        ph.strDependKey = QStringLiteral("pairSelect"); ph.lstShowWhen = {QStringLiteral("widest"), QStringLiteral("all")};
        v.push_back(ph);
        return v;
    }();
    return s_vecSpecs;
}
bool CaliperParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "Caliper")) return false;
    // 20260910 ZJH 跨键校验必须在写成员**之前**做（与 ParamSet::validate 终审 I4 同一条纪律）：
    // 「拒绝」要等于「一个字都没改」，否则界面回显的是一份既没被接受、也不等于用户输入的半成品参数
    const QVariantMap r = c.value(QStringLiteral("measureRoi")).toMap();
    const double dLen1 = r.value(QStringLiteral("len1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();
    const QString strMode = c.value(QStringLiteral("mode")).toString();
    const QString strTransition = c.value(QStringLiteral("transition")).toString();
    // 20260910 ZJH 校验 1：HALCON gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1。越界时 HALCON 不报错，
    // 只是**一条边都量不到**——现场看到的是「零件明明没问题却一直 NG」，最难查。宁可在 applyParams 就拦下来说清楚
    if (dSigma > 0.5 * dLen1) {
        if (pErr) *pErr = QCoreApplication::translate("CaliperParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;
    }
    // 20260910 ZJH 校验 2：measure_pos 的 Transition 只有 all/negative/positive 三档，*_strongest 是 measure_pairs 专有的。
    // 单边模式下选了它 HALCON 直接抛异常、整个节点记成 Failed（故障色）；在参数层拒绝，现场当场就能改回来
    if (strMode == QStringLiteral("pos") && strTransition.endsWith(QStringLiteral("_strongest"))) {
        if (pErr) *pErr = QCoreApplication::translate("CaliperParams", "单边模式不支持 *_strongest（当前边极性 %1）：measure_pos 只认 all/positive/negative").arg(strTransition);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dPhi = r.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = dLen1; m_roi.dLen2 = r.value(QStringLiteral("len2")).toDouble();
    m_dSigma = dSigma;
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = strTransition;
    m_strPairSelect = c.value(QStringLiteral("pairSelect")).toString();
    m_strMode = strMode;
    m_strEdgeSelect = c.value(QStringLiteral("edgeSelect")).toString();
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();
    m_bOutputProfile = c.value(QStringLiteral("outputProfile")).toBool();   // 20260913 ZJH U-06
    m_dMin = c.value(QStringLiteral("min")).toDouble();
    m_dMax = c.value(QStringLiteral("max")).toDouble();
    m_dPitchMinMin = c.value(QStringLiteral("pitchMinMin")).toDouble();     // 20261021 ZJH Q16a-P2：节距判定
    m_dPitchMaxMax = c.value(QStringLiteral("pitchMaxMax")).toDouble();
    return true;
}
void CaliperParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("measureRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("sigma"), m_dSigma); o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("pairSelect"), m_strPairSelect);
    // 20260910 ZJH 三个新键照常落盘；反向的 fromJson 走 ParamSet::validate，老配方缺这三个键时自动填 specs() 的缺省
    o.insert(QStringLiteral("mode"), m_strMode); o.insert(QStringLiteral("edgeSelect"), m_strEdgeSelect); o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("outputProfile"), m_bOutputProfile);   // 20260913 ZJH U-06
    o.insert(QStringLiteral("min"), m_dMin); o.insert(QStringLiteral("max"), m_dMax);
    o.insert(QStringLiteral("pitchMinMin"), m_dPitchMinMin); o.insert(QStringLiteral("pitchMaxMax"), m_dPitchMaxMax);   // 20261021 ZJH Q16a-P2
}
void CaliperParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
