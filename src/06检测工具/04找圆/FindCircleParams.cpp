#include "FindCircleParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 找圆的参数规格表：属性表按它排行，ParamSet::validate 按它钳位、填缺省。首次调用时建好，之后一直复用
const QVector<abi::ParamSpec>& FindCircleParams::specs() {
    // 20261031 ZJH 函数内静态量加立即调用的 lambda：整个进程只建一次，C++11 起初始化线程安全
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数分层（现场 / 判定 / 专家），P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按属性表的显示顺序逐条追加
        // 20261031 ZJH 期望圆：类型是 Roi，缺省值是圆心与半径
        abi::ParamSpec roi = spec("circleRoi", "圆区域", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"radius", 40.0}});
        // 20261031 ZJH 形状限定为 circle，提示写明坐标口径，然后入表
        roi.lstEnumText = {QStringLiteral("circle")}; roi.strTip = QStringLiteral("相对基准坐标系的期望圆：圆心与半径"); v.push_back(roi);
        // 20261031 ZJH 量测半长（径向搜索窗）：量程 2 到 500
        abi::ParamSpec l1 = spec("measureLength1", "量测半长", T::Field, "量测", P::Double, 20.0); l1.varMin = 2.0; l1.varMax = 500.0; v.push_back(l1);
        // 20261031 ZJH 量测半宽（切向）：量程 1 到 100
        abi::ParamSpec l2 = spec("measureLength2", "量测半宽", T::Field, "量测", P::Double, 5.0); l2.varMin = 1.0; l2.varMax = 100.0; v.push_back(l2);
        // 20261031 ZJH 量测点数（沿圆周的量测框个数）：量程 5 到 360
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30); nm.varMin = 5; nm.varMax = 360; v.push_back(nm);
        // 20261031 ZJH 边幅值阈值：量程 1 到 255
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        // 20261031 ZJH 边极性：缺省 all，两种极性都要
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20261031 ZJH 三档极性的显示文字与取值，然后入表
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        // 20261031 ZJH 拟合分数下限：量程 0 到 1
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5); ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        // 20261031 ZJH 输入图键（专家层）：缺省读「图像源」节点的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20261031 ZJH 直径下限：缺省 -1e9 即不判，单位 px，三位小数
        abi::ParamSpec dmin = spec("diameterMin", "直径下限", T::Judge, "判定", P::Double, -1e9); dmin.varMin = -1e9; dmin.varMax = 1e9; dmin.strSuffix = QStringLiteral("px"); dmin.nDecimals = 3; v.push_back(dmin);
        // 20261031 ZJH 直径上限：缺省 1e9 即不判，量程、单位、小数位与下限相同
        abi::ParamSpec dmax = spec("diameterMax", "直径上限", T::Judge, "判定", P::Double, 1e9); dmax.varMin = -1e9; dmax.varMax = 1e9; dmax.strSuffix = QStringLiteral("px"); dmax.nDecimals = 3; v.push_back(dmax);
        // 20260910 ZJH T2 P1 Task4：新键一律追加在现有条目之后（JSON 按键名读写，顺序不影响老配方兼容）。
        // 三者对应 add_metrology_object_circle_measure 的 MeasureSigma 位置参数 + GenParam "distance_threshold"/
        // "rand_seed"（已用 HMetrologyModel.h 与 26.05 官方 html 文档核实：measure_sigma 是位置参数，不在这两个
        // 算子的 GenParamName 候选表内，不能塞进 GenParam；distance_threshold/rand_seed 才是真正的 GenParam）
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Expert, "量测", P::Double, 1.0); sg.varMin = 0.4; sg.varMax = 20.0; sg.nDecimals = 1;
        // 20261031 ZJH 提示点名 HALCON 的硬约束，然后入表
        sg.strTip = QStringLiteral("HALCON measure_sigma：高斯平滑 σ，须 ≤ 0.5×量测半长（measureLength1），否则量不到边"); v.push_back(sg);
        // 20261031 ZJH RANSAC 距离阈值：量程 0.1 到 100，一位小数
        abi::ParamSpec dt = spec("distanceThreshold", "RANSAC 距离阈值", T::Expert, "量测", P::Double, 3.5); dt.varMin = 0.1; dt.varMax = 100.0; dt.nDecimals = 1;
        // 20261031 ZJH 提示写明对应的 HALCON 参数，然后入表
        dt.strTip = QStringLiteral("HALCON distance_threshold：RANSAC 判内点的最大距离"); v.push_back(dt);
        // 20261031 ZJH 随机种子：量程 0 到 1000000
        abi::ParamSpec rs = spec("randSeed", "随机种子", T::Expert, "量测", P::Int, 42); rs.varMin = 0; rs.varMax = 1000000;
        // 20261031 ZJH 提示写明固定种子才能复现，然后入表
        rs.strTip = QStringLiteral("HALCON rand_seed：RANSAC 随机种子，固定后同参数复算结果逐位一致；填 0 表示用当前时间做种，结果不可复现"); v.push_back(rs);
        // 20260912 ZJH A2-T3：metrology 也补插值档位（HALCON 键名 measure_interpolation，已核实它在
        // add_metrology_object_{circle,line}_measure 的 GenParamName 表内，文档说明「含义/用法/缺省同
        // gen_measure_rectangle2 的 Interpolation 参数」）。缺省直接给 **bilinear**：量测扇区沿圆周/沿线
        // 排布，几乎每一个取样点都落在像素之间，最近邻会把亚像素信息抹平。依据见 A2-T1 评测台实测
        //（TestSubpixelAccuracy.cpp）：卡尺在旋转 ROI 下最近邻的偏差约为双线性的 23 倍，同一机理。
        // 影响面：老配方没有这个键，加载后落到新缺省，读数会有微小但非零的变化——用户 09-12「全做」已批准
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "量测", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 三档插值的显示文字
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 对应 HALCON 认的三个取值
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20261031 ZJH 提示写明为什么缺省双线性
        ip.strTip = QStringLiteral("HALCON measure_interpolation：量测扇区的取样点几乎都落在像素之间，最近邻会抹平亚像素信息；缺省双线性");
        v.push_back(ip);  // 20261031 ZJH 入表
        // 20260912 ZJH A2-T4：弧-弦修正。A2-T1 评测台发现半径**恒偏小**，A2-T4 用一次性诊断程序
        // 把来源钉死了（三条假设各有不同标度律，逐条排除）：
        //   · 与合成图的子采样密度无关（nSub 2→16 偏差恒为 −0.084）⇒ 不是渲染伪影
        //   · 与高斯 PSF 无关（PSF 0→1.6 偏差恒为 −0.084）⇒ 不是成像模糊
        //   · **精确 ∝ 1/R**（R=20/40/60/120 时偏差 −0.249/−0.125/−0.085/−0.041，bias×R ≈ 5.0 恒定）
        //   · **精确 ∝ L²**（L=1/2/3/5/8/12 时偏差 −0.008/−0.020/−0.036/−0.086/−0.202/−0.425）
        // 两条标度律合起来就是 L²/R 的形式，机理是纯几何：量测框沿切向有半宽 L，它在圆周上平均到的是
        // **弦**而不是弧。解析推导——切向偏移 t 处，圆周在量测框径向轴上的投影是 R−t²/(2R)；在 [−L, L]
        // 上取平均得 R − L²/(6R)，正是观测到的形状。独立佐证：不带切向框的 XLD 路径
        //（edges_sub_pix + fit_circle_contour_xld）在同一张图上偏差只有 −0.012，是 metrology 的 1/7。
        // 修正量就用这条解析式 +L²/(6R)，不是拟合出来的经验系数。实测残差（修正后）：
        //   L=1 −0.005 · L=5 −0.017 · L=12 −0.027，比修正前分别好 1.5 / 5 / 16 倍。
        // 缺省**开**：用户 09-12「全做」已批准「所有既有配方的直径读数平移」这条行为变更；
        // 需要与历史读数逐位对齐的场合可以关掉
        abi::ParamSpec ac = spec("arcCorrection", "弧弦修正", T::Expert, "量测", P::Bool, true);
        // 20261031 ZJH 提示写明偏差公式与量级
        ac.strTip = QStringLiteral("量测框沿切向平均的是弦而非弧，半径被系统性拉小 L²/(6R)（L=量测半宽、R=半径）；开启后按该解析式补偿。半宽越大、圆越小，影响越大：L=5、R=20 时半径偏小约 0.21 px");
        v.push_back(ac);  // 20261031 ZJH 入表
        // 20260913 ZJH M6b / A-18 形位公差：圆度。定义按 GB/T 1958 的**最小包容区域宽度**——
        // 各实测边点到拟合圆心的半径的 max − min，也就是「能把整条轮廓夹进去的两个同心圆相距多远」。
        // 口径三条：
        //   ① 统计全部实测边点（含 RANSAC 外点）。毛刺、崩边、压伤本身就是外点，剔掉等于把缺陷扔了；
        //      代价是噪声也顶高读数，噪声大就提 sigma 或 threshold，不要靠剔外点来"修"圆度。
        //   ② **与弧弦修正无关**：那条修正给半径加一个常数（+L²/(6R)），在 max−min 里整项抵消，
        //      所以开不开弧弦修正，圆度读数逐位相同。直径读数才受它影响。
        //   ③ 与直径判定各管各的：一个零件可以直径完全合格而轮廓是椭圆或带一个缺口（圆度大），
        //      也可以很圆但整体偏大（直径超差）。两条都挂上才是完整的口径
        abi::ParamSpec rd = spec("roundnessMax", "圆度上限", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 量程放开到哨兵值，三位小数，单位 px
        rd.varMin = -1e9; rd.varMax = 1e9; rd.nDecimals = 3; rd.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：圆度的定义，以及为什么与弧弦修正无关
        rd.strTip = QStringLiteral("全部实测边点到拟合圆心的半径的 max−min（最小包容环带宽度），1e9 = 不判。"
                                   "与弧弦修正无关——那是给半径加常数，在 max−min 里抵消");
        v.push_back(rd);  // 20261031 ZJH 入表
        return v;         // 20261031 ZJH 交出建好的规格表
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回全进程共享的那一份
}
// 20261031 ZJH 把参数集校验后写进成员。返回真 = 接受，返回假 = 拒绝，原因写进 pErr，成员一个都不改
bool FindCircleParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验要就地钳位、填缺省，不动调用方的
    if (!validateParams(specs(), c, pErr, "FindCircle")) return false;  // 20261031 ZJH 钳位填缺省，越界落 WARN，枚举不认就拒绝
    // 20260910 ZJH 跨键校验必须在写成员之前做（拒绝=一个字都没改，与 CaliperParams::fromSet 同一条纪律）：
    // measureLength1 与 sigma 都要先从校验完的 c 里取出来，判完再决定要不要往下写成员
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();  // 20261031 ZJH 平滑 σ，与半长一起做跨键校验
    // 20260910 ZJH HALCON add_metrology_object_circle_measure 的 MeasureSigma 须 ≤ 0.5×MeasureLength1，
    // 本算子调用时 MeasureLength1 传的正是 measureLength1（见 FindCircleTool.cpp）；超了高斯核比搜索窗还宽，
    // 圆一条边都量不到——现场看到的是「明明没问题却一直 NG」，宁可在 applyParams 就拦下来说清楚
    if (dSigma > 0.5 * dLen1) {
        // 20261031 ZJH 拒绝原因带上当前 σ 与半长，现场一看就知道改哪个
        if (pErr) *pErr = QCoreApplication::translate("FindCircleParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员保持原样
    }
    // 20261031 ZJH 跨键校验过了，下面才逐项写成员
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    const QVariantMap r = c.value(QStringLiteral("circleRoi")).toMap();  // 20261031 ZJH 期望圆的三个分量
    // 20261031 ZJH 圆心行列与半径
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dRadius = r.value(QStringLiteral("radius")).toDouble();
    m_dLen1 = dLen1; m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();  // 20261031 ZJH 量测半长（已过校验）与量测半宽
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();                  // 20261031 ZJH 量测点数
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();                   // 20261031 ZJH 边幅值阈值
    m_strTransition = c.value(QStringLiteral("transition")).toString();               // 20261031 ZJH 边极性
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();                     // 20261031 ZJH 拟合分数下限
    // 20261031 ZJH 直径上下限
    m_dDiameterMin = c.value(QStringLiteral("diameterMin")).toDouble(); m_dDiameterMax = c.value(QStringLiteral("diameterMax")).toDouble();
    m_dSigma = dSigma;  // 20261031 ZJH 平滑 σ（已过校验）
    m_dDistanceThreshold = c.value(QStringLiteral("distanceThreshold")).toDouble();   // 20261031 ZJH RANSAC 距离阈值
    m_nRandSeed = c.value(QStringLiteral("randSeed")).toInt();                  // 20261031 ZJH RANSAC 随机种子
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();   // 20260912 ZJH A2-T3
    m_bArcCorrection = c.value(QStringLiteral("arcCorrection")).toBool();       // 20260912 ZJH A2-T4
    m_dRoundnessMax = c.value(QStringLiteral("roundnessMax")).toDouble();   // 20260913 ZJH A-18
    return true;  // 20261031 ZJH 接受
}
// 20261031 ZJH 把成员按键名写进 JSON 存配方，键名与规格表一一对应
void FindCircleParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 期望圆按三个分量写成一个子对象
    o.insert(QStringLiteral("circleRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"radius", m_roi.dRadius}});
    // 20261031 ZJH 量测半长与半宽
    o.insert(QStringLiteral("measureLength1"), m_dLen1); o.insert(QStringLiteral("measureLength2"), m_dLen2);
    // 20261031 ZJH 量测点数与边幅值阈值
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures); o.insert(QStringLiteral("threshold"), m_dThreshold);
    // 20261031 ZJH 边极性与拟合分数下限
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("minScore"), m_dMinScore);
    // 20261031 ZJH 直径上下限
    o.insert(QStringLiteral("diameterMin"), m_dDiameterMin); o.insert(QStringLiteral("diameterMax"), m_dDiameterMax);
    // 20260910 ZJH 三个新键照常落盘；fromJson 走 ParamSet::validate，老配方缺这三个键时自动回落 specs() 缺省
    o.insert(QStringLiteral("sigma"), m_dSigma); o.insert(QStringLiteral("distanceThreshold"), m_dDistanceThreshold); o.insert(QStringLiteral("randSeed"), m_nRandSeed);
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);  // 20261031 ZJH 插值档
    o.insert(QStringLiteral("arcCorrection"), m_bArcCorrection);   // 20260912 ZJH A2-T4   // 20260912 ZJH A2-T3 照常落盘；老配方缺键时 validate 填 specs() 缺省
    o.insert(QStringLiteral("roundnessMax"), m_dRoundnessMax);   // 20260913 ZJH A-18
}
// 20261031 ZJH 从配方 JSON 读回：经 fromSet 校验，缺键取缺省。被拒时原因丢掉，成员保持原样
void FindCircleParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
