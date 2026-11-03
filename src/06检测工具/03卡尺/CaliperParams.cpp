#include "CaliperParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 卡尺的参数规格表：属性表按它排行，ParamSet::validate 按它钳位、填缺省。首次调用时建好，之后一直复用
const QVector<abi::ParamSpec>& CaliperParams::specs() {
    // 20261031 ZJH 函数内静态量加立即调用的 lambda：整个进程只建一次，C++11 起初始化线程安全
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数分层（现场 / 判定 / 专家），P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按属性表的显示顺序逐条追加
        // 20261031 ZJH 量测矩形：类型是 Roi，缺省值是 rect2 的五个分量
        abi::ParamSpec roi = spec("measureRoi", "量测矩形", T::Field, "量测", P::Roi, QVariantMap{{"row", 256.0}, {"col", 320.0}, {"phi", 0.0}, {"len1", 100.0}, {"len2", 10.0}});
        // 20261031 ZJH 形状限定为 rect2，提示写明坐标口径，然后入表
        roi.lstEnumText = {QStringLiteral("rect2")}; roi.strTip = QStringLiteral("相对基准坐标系；phi 为弧度，len1 沿量测方向的半长"); v.push_back(roi);
        // 20261031 ZJH 平滑 σ：量程 0.4 到 10
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0); sg.varMin = 0.4; sg.varMax = 10.0;
        sg.strDependKey = QStringLiteral("method"); sg.lstShowWhen = {QStringLiteral("threshold")};   // 20261103 ZJH 自动档自己挑尺度：只在阈值档露
        // 20260910 ZJH 提示里点名 HALCON 的硬约束：gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1（量测半长），
        // 超了滤波核比量测框还长，一条边都量不到；applyParams 会按这条拒绝，提示先在界面上把话讲清楚
        sg.strTip = QStringLiteral("HALCON measure 的 Sigma：须 ≤ 0.5×量测半长（len1），否则量不到边"); v.push_back(sg);
        // 20261031 ZJH 边幅值阈值：量程 1 到 255，直接入表
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0;
        th.strDependKey = QStringLiteral("method"); th.lstShowWhen = {QStringLiteral("threshold")}; v.push_back(th);   // 20261103 ZJH 自动档按信噪比：只在阈值档露
        // 20261031 ZJH 边极性：缺省 all，两种极性都要
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20260910 ZJH T2 P1 追加三个 *_strongest：measure_pairs 的 Transition 认这六个取值。「最强」档的真实语义
        // （修复轮 1 实测）：连续同极性的一串边只取幅值最强的那条参与配对（all 取先出现的那条），不是「只出最强的一对」——
        // 边缘带毛刺/阶梯时能顶掉弱边，比事后在 all 里挑更抗噪；measure_pos 不认它们（见 fromSet 的校验 2）
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗"), QStringLiteral("全部·最强"), QStringLiteral("正向·最强"), QStringLiteral("负向·最强")};
        // 20261031 ZJH 存盘并传给 HALCON 的取值，与上一行的显示文字逐项对应
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative"), QStringLiteral("all_strongest"), QStringLiteral("positive_strongest"), QStringLiteral("negative_strongest")};
        // 20261031 ZJH 提示写明最强档的真实语义与只在边对模式可用，然后入表
        tr.strTip = QStringLiteral("measure_pairs 的 Transition；*_strongest：连续同极性的边只取幅值最强的一条参与配对（不是只出一对），仅边对模式可用"); v.push_back(tr);
        // 20261031 ZJH 取对：缺省 widest（最宽）
        abi::ParamSpec sel = spec("pairSelect", "取对", T::Field, "边提取", P::Enum, QStringLiteral("widest"));
        // 20261021 ZJH Q16a-P2（设计 R2，取舍 A-d）：加一档「全部」——测一排等距物的行间距（MERLIC Measure Row Spacing）：
        // 量测值 = 全部宽度的均值，另出间隙宽 gaps、中心距 pitches。「最宽」的语义不变（它本来也取全部、量测值取最宽）
        sel.lstEnumText = {QStringLiteral("首对"), QStringLiteral("末对"), QStringLiteral("最宽"), QStringLiteral("全部（测行间距）")};
        // 20261031 ZJH 存盘的取值，与上一行的显示文字逐项对应
        sel.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("widest"), QStringLiteral("all")};
        // 20261031 ZJH 取对的提示（两段字符串字面量拼成一句）
        sel.strTip = QStringLiteral("首对 / 末对 / 最宽：量测值取那一对的宽度；全部：量测值取全部宽度的均值。"
                                    "最宽与全部都会取回所有边对，拿到两对以上时另出间隙宽（gaps）、中心距（pitches）与节距统计");
        // 20260910 ZJH 取对只在边对模式下有意义，单边模式由 edgeSelect 说了算：给依赖键，界面切到 pos 时这一行自动收起
        sel.strDependKey = QStringLiteral("mode"); sel.lstShowWhen = {QStringLiteral("pairs")}; v.push_back(sel);
        // 20261031 ZJH 输入图键（专家层）：缺省读「图像源」节点的输出图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260910 ZJH T2 P1 标签由「宽度下/上限」改成「量测值下/上限」：同一对限值在边对模式限宽度、在单边模式限有符号位置，
        // 写死「宽度」在 pos 模式下就是错的（键名与语义都没变，只改现场看到的这行字）
        abi::ParamSpec mn = spec("min", "量测值下限", T::Judge, "判定", P::Double, -1e9); mn.varMin = -1e9; mn.varMax = 1e9; mn.strSuffix = QStringLiteral("px"); mn.nDecimals = 3; v.push_back(mn);
        // 20261031 ZJH 量测值上限：缺省 1e9 即不判，量程、单位、小数位与下限相同
        abi::ParamSpec mx = spec("max", "量测值上限", T::Judge, "判定", P::Double, 1e9); mx.varMin = -1e9; mx.varMax = 1e9; mx.strSuffix = QStringLiteral("px"); mx.nDecimals = 3; v.push_back(mx);
        // 20260910 ZJH T2 P1 新键一律追加在现有条目之后：JSON 按键名读写，顺序只影响属性表的排布，不影响老配方兼容
        abi::ParamSpec md = spec("mode", "量测模式", T::Field, "量测", P::Enum, QStringLiteral("pairs"));
        // 20261031 ZJH 量测模式的两档：边对量宽 pairs、单边找位 pos
        md.lstEnumText = {QStringLiteral("边对量宽"), QStringLiteral("单边找位")}; md.lstEnumValue = {QStringLiteral("pairs"), QStringLiteral("pos")};
        // 20260918 ZJH 用户现场：在卡尺里找不到「找直线」，只看到「取对」。卡尺天生是**一条量测线**上的量边工具（一对边量宽、
        // 或单边找位），要沿一条边拟合出**直线**（位置 + 角度 + 直线度）是「拟合直线」节点的活（它内部就是多把卡尺 + 拟合），
        // 提示里直接点名，省得在这里翻参数
        md.strTip = QStringLiteral("边对量宽 = measure_pairs 量一对边的宽度；单边找位 = measure_pos 找单条边的位置。"
                                   "要沿一条边**拟合直线**（角度/直线度）请用「拟合直线」节点；要一圈边拟合圆用「找圆」"); v.push_back(md);
        // 20261031 ZJH 取边（只在单边模式用）：缺省首边
        abi::ParamSpec es = spec("edgeSelect", "取边", T::Field, "量测", P::Enum, QStringLiteral("first"));
        // 20261031 ZJH 三档取边的显示文字与取值
        // 20261103 ZJH 加两档：离框中心最近（DEMO「离中点最近」，自动档新建缺省）、指定位置（波形上单击锁定那条边）
        es.lstEnumText = {QStringLiteral("首边"), QStringLiteral("末边"), QStringLiteral("最强"), QStringLiteral("离框中心最近"), QStringLiteral("指定位置（波形上单击锁定）")};
        es.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("strongest"), QStringLiteral("center"), QStringLiteral("position")};
        // 20260910 ZJH 「最强」HALCON 的 measure_pos Select 里没有这一档，实现里先用 all 取回全部边再按 |Amplitude| 挑
        es.strTip = QStringLiteral("measure_pos 的 Select；最强=幅值绝对值最大的那条边（并列取先出现的）");
        // 20261031 ZJH 只在量测模式为单边找位时显示这一行，然后入表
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
        // 20261031 ZJH 三档插值的显示文字
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 对应 gen_measure_rectangle2 认的三个取值
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20261031 ZJH 提示写明为什么缺省双线性，然后入表
        ip.strTip = QStringLiteral("gen_measure_rectangle2 的 Interpolation：框带角度时最近邻会把亚像素信息抹平（实测偏差约为双线性的 23 倍），缺省双线性；最近邻只在明确不需要亚像素精度且要极致节拍时选"); v.push_back(ip);
        // 20260913 ZJH M6b / U-06 调参辅助：灰度剖面与边候选列表。缺省**关**——
        // 剖面每帧几百个数、候选列表每帧几十条，产线运行时没人看，开着白占结果表与显示包的带宽。
        // 设置窗口那个可拖阈值线的曲线控件（ProfileChart，属界面线）在进入调参时把它打开就行。
        // 候选列表刻意按**极低阈值**取（不是按用户设的 threshold）：界面拖阈值线时靠这张全量表
        // 即时重画哪些候选在线上、哪些在线下，不必每拖一格就重跑一遍算子
        abi::ParamSpec op = spec("outputProfile", "输出幅值曲线", T::Expert, "输出", P::Bool, false);
        // 20261031 ZJH 提示：说明输出哪几样，并提醒产线运行时关掉
        op.strTip = QStringLiteral("输出沿量测方向的灰度剖面（profile）与全部边候选（edgePos/edgeAmp），"
                                   "供设置窗口画曲线、拖阈值线。产线运行时请关掉——每帧几百个数，没人看");
        v.push_back(op);  // 20261031 ZJH 入表
        // 20261021 ZJH Q16a-P2（设计 R2，取舍 A-c）：节距判定。缺省 ∓1e9 = 不判（老配方不变 NG）；
        // 下限管「最小节距」、上限管「最大节距」——一排里有一个间距不对就判不过。
        // Q16a 评审 B-S1：键按「检查项来源字段 + Min / Max」起名（来源是 pitchMin / pitchMax），判定页与运行画面的「改限」才找得到——
        // 原先叫 pitchLow / pitchHigh，改限找不到精确键就回落到裸 min / max（宽度限），改的是宽度。
        // 评审 A-A12 / B-M3：只在「最宽 / 全部」档显示（首对 / 末对只有一对，设了就恒 NG）
        abi::ParamSpec pl = spec("pitchMinMin", "最小节距下限", T::Judge, "判定", P::Double, -1e9);
        // 20261031 ZJH 量程放开到哨兵值，单位 px，三位小数
        pl.varMin = -1e9; pl.varMax = 1e9; pl.strSuffix = QStringLiteral("px"); pl.nDecimals = 3;
        // 20261031 ZJH 提示：节距的定义与什么时候才有节距
        pl.strTip = QStringLiteral("相邻两对中点的距离（中心距）里最小的那个不得低于它；取对选「最宽」或「全部」、拿到两对以上才有节距");
        // 20261031 ZJH 只在取对为最宽或全部时显示
        pl.strDependKey = QStringLiteral("pairSelect"); pl.lstShowWhen = {QStringLiteral("widest"), QStringLiteral("all")};
        v.push_back(pl);  // 20261031 ZJH 入表
        // 20261031 ZJH 最大节距上限：缺省 1e9 即不判
        abi::ParamSpec ph = spec("pitchMaxMax", "最大节距上限", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 量程、单位、小数位同最小节距下限
        ph.varMin = -1e9; ph.varMax = 1e9; ph.strSuffix = QStringLiteral("px"); ph.nDecimals = 3;
        ph.strTip = QStringLiteral("中心距里最大的那个不得高于它");  // 20261031 ZJH 提示文字
        // 20261031 ZJH 显示条件同最小节距下限
        ph.strDependKey = QStringLiteral("pairSelect"); ph.lstShowWhen = {QStringLiteral("widest"), QStringLiteral("all")};
        v.push_back(ph);  // 20261031 ZJH 入表
        // 20261103 ZJH 用户 11-03「还有找不到边的情况」：找边方法。缺省阈值（老卡尺不变）；新建节点由界面写成自动（ToolCatalog::newNodeParams）
        abi::ParamSpec me = spec("method", "找边方法", T::Field, "边提取", P::Enum, QStringLiteral("threshold"));
        me.lstEnumText = {QStringLiteral("自动（按信噪比）"), QStringLiteral("阈值（HALCON）")}; me.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("threshold")};
        me.strTip = QStringLiteral("自动：σ 1/2/4/8 多尺度、按信噪比选边、跨尺度确认，纹理强 / 边弱也找得到，不可靠就直说不给数（新建卡尺的缺省）；"
                                   "阈值：HALCON measure 按固定平滑 σ 与幅值阈值找边（老卡尺的做法，测量值不变）");
        v.push_back(me);  // 20261103 ZJH 入表
        abi::ParamSpec ms = spec("minSnr", "信噪比门槛", T::Field, "边提取", P::Double, 4.0); ms.varMin = 2.0; ms.varMax = 50.0; ms.nDecimals = 1;
        ms.strTip = QStringLiteral("边的响应要超过「门槛 × 局部噪声」才算可靠（波形上红虚线）；局部噪声含纹理，随位置起伏");
        ms.strDependKey = QStringLiteral("method"); ms.lstShowWhen = {QStringLiteral("auto")}; v.push_back(ms);   // 20261103 ZJH 只在自动档露
        abi::ParamSpec ch = spec("channel", "通道", T::Expert, "边提取", P::Enum, QStringLiteral("auto"));
        ch.lstEnumText = {QStringLiteral("自动"), QStringLiteral("灰度"), QStringLiteral("纹理")}; ch.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("gray"), QStringLiteral("texture")};
        ch.strTip = QStringLiteral("灰度 = 亮度台阶；纹理 = 粗糙 / 光滑分界（平均亮度几乎不变的网点区边界）；自动 = 两个都找、挑可靠的");
        ch.strDependKey = QStringLiteral("method"); ch.lstShowWhen = {QStringLiteral("auto")}; v.push_back(ch);   // 20261103 ZJH 只在自动档露
        // 20261103 ZJH 锁定的边：波形上单击一个峰写进来（取边 = 指定位置时用；手改也行）
        // 20261103 ZJH 评审：锁的是那条边在参考图上的点（挪框 / 改框长 / 基准带尺度都跟得上），不是「离框起点多远」
        abi::ParamSpec lr = spec("lockRow", "锁定点行", T::Expert, "量测", P::Double, 0.0); lr.varMin = -1e6; lr.varMax = 1e6; lr.strSuffix = QStringLiteral("px"); lr.nDecimals = 2;
        lr.strTip = QStringLiteral("要量的边上一点在参考图上的行（相对基准坐标系，同量测矩形）；锁定极性为 0 时不看");
        lr.strDependKey = QStringLiteral("edgeSelect"); lr.lstShowWhen = {QStringLiteral("position")}; v.push_back(lr);
        abi::ParamSpec lk = spec("lockCol", "锁定点列", T::Expert, "量测", P::Double, 0.0); lk.varMin = -1e6; lk.varMax = 1e6; lk.strSuffix = QStringLiteral("px"); lk.nDecimals = 2;
        lk.strTip = QStringLiteral("要量的边上一点在参考图上的列（相对基准坐标系，同量测矩形）；锁定极性为 0 时不看");
        lk.strDependKey = QStringLiteral("edgeSelect"); lk.lstShowWhen = {QStringLiteral("position")}; v.push_back(lk);
        abi::ParamSpec lo = spec("lockPolarity", "锁定极性", T::Expert, "量测", P::Int, 0); lo.varMin = -1; lo.varMax = 1;
        lo.strTip = QStringLiteral("+1 暗→亮、−1 亮→暗、0 没锁"); lo.strDependKey = QStringLiteral("edgeSelect"); lo.lstShowWhen = {QStringLiteral("position")}; v.push_back(lo);
        abi::ParamSpec ls = spec("lockSigma", "锁定尺度", T::Expert, "量测", P::Double, 0.0); ls.varMin = 0.0; ls.varMax = 8.0;
        ls.strTip = QStringLiteral("自动档锁定时选的尺度 σ（1 / 2 / 4 / 8）；0 = 没锁"); ls.strDependKey = QStringLiteral("edgeSelect"); ls.lstShowWhen = {QStringLiteral("position")}; v.push_back(ls);
        abi::ParamSpec lc = spec("lockContrast", "锁定对比度", T::Expert, "量测", P::Double, 0.0); lc.varMin = 0.0; lc.varMax = 1e6; lc.nDecimals = 2;
        lc.strTip = QStringLiteral("锁定时那条边的对比度；量到的边弱到它的一半以下判不可靠（多半抓到了旁边的弱边）；0 = 不比");
        lc.strDependKey = QStringLiteral("edgeSelect"); lc.lstShowWhen = {QStringLiteral("position")}; v.push_back(lc);
        abi::ParamSpec lt = spec("lockTol", "位置容差", T::Expert, "量测", P::Double, 0.0); lt.varMin = 0.0; lt.varMax = 1e6; lt.strSuffix = QStringLiteral("px"); lt.nDecimals = 1;
        lt.strTip = QStringLiteral("位置先验的标准差：锁定时取最近同极性邻峰距离的一半；0 = 自动 max(5, 0.15 × 框长)");
        lt.strDependKey = QStringLiteral("edgeSelect"); lt.lstShowWhen = {QStringLiteral("position")}; v.push_back(lt);
        return v;         // 20261031 ZJH 交出建好的规格表
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回全进程共享的那一份
}
// 20261031 ZJH 把参数集校验后写进成员。返回真 = 接受，返回假 = 拒绝，原因写进 pErr，成员一个都不改
bool CaliperParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验要就地钳位、填缺省，不动调用方的
    if (!validateParams(specs(), c, pErr, "Caliper")) return false;  // 20261031 ZJH 钳位填缺省，越界落 WARN，枚举不认就拒绝
    // 20260910 ZJH 跨键校验必须在写成员**之前**做（与 ParamSet::validate 终审 I4 同一条纪律）：
    // 「拒绝」要等于「一个字都没改」，否则界面回显的是一份既没被接受、也不等于用户输入的半成品参数
    const QVariantMap r = c.value(QStringLiteral("measureRoi")).toMap();
    const double dLen1 = r.value(QStringLiteral("len1")).toDouble();  // 20261031 ZJH 量测半长，校验 1 要用
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();  // 20261031 ZJH 平滑 σ，校验 1 要用
    const QString strMode = c.value(QStringLiteral("mode")).toString();  // 20261031 ZJH 量测模式，校验 2 要用
    const QString strTransition = c.value(QStringLiteral("transition")).toString();  // 20261031 ZJH 边极性，校验 2 要用
    // 20260910 ZJH 校验 1：HALCON gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1。越界时 HALCON 不报错，
    // 只是**一条边都量不到**——现场看到的是「零件明明没问题却一直 NG」，最难查。宁可在 applyParams 就拦下来说清楚
    // 20261103 ZJH 评审 Minor：自动档不用 sigma（参数也藏着），别拿它拦改框
    if (c.value(QStringLiteral("method")).toString() != QStringLiteral("auto") && dSigma > 0.5 * dLen1) {
        // 20261031 ZJH 拒绝原因带上当前 σ 与半长，现场一看就知道改哪个
        if (pErr) *pErr = QCoreApplication::translate("CaliperParams", "sigma=%1 过大：须 ≤ 0.5×量测半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员保持原样
    }
    // 20260910 ZJH 校验 2：measure_pos 的 Transition 只有 all/negative/positive 三档，*_strongest 是 measure_pairs 专有的。
    // 单边模式下选了它 HALCON 直接抛异常、整个节点记成 Failed（故障色）；在参数层拒绝，现场当场就能改回来
    if (strMode == QStringLiteral("pos") && strTransition.endsWith(QStringLiteral("_strongest"))) {
        // 20261031 ZJH 拒绝原因点名当前边极性，以及单边模式认的三档
        if (pErr) *pErr = QCoreApplication::translate("CaliperParams", "单边模式不支持 *_strongest（当前边极性 %1）：measure_pos 只认 all/positive/negative").arg(strTransition);
        return false;  // 20261031 ZJH 拒绝，成员保持原样
    }
    // 20261031 ZJH 两条跨键校验都过了，下面才逐项写成员
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    // 20261031 ZJH 量测矩形的中心行列与角度
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble(); m_roi.dPhi = r.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = dLen1; m_roi.dLen2 = r.value(QStringLiteral("len2")).toDouble();  // 20261031 ZJH 两个半长（len1 上面已取过）
    m_dSigma = dSigma;  // 20261031 ZJH 平滑 σ（已过校验 1）
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();                 // 20261031 ZJH 边幅值阈值
    m_strTransition = strTransition;  // 20261031 ZJH 边极性（已过校验 2）
    m_strPairSelect = c.value(QStringLiteral("pairSelect")).toString();             // 20261031 ZJH 取对方式
    m_strMode = strMode;              // 20261031 ZJH 量测模式
    m_strEdgeSelect = c.value(QStringLiteral("edgeSelect")).toString();     // 20261031 ZJH 单边模式的取边方式
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();       // 20261031 ZJH 量测插值方式
    m_bOutputProfile = c.value(QStringLiteral("outputProfile")).toBool();   // 20260913 ZJH U-06
    m_dMin = c.value(QStringLiteral("min")).toDouble();                     // 20261031 ZJH 量测值下限
    m_dMax = c.value(QStringLiteral("max")).toDouble();                     // 20261031 ZJH 量测值上限
    m_dPitchMinMin = c.value(QStringLiteral("pitchMinMin")).toDouble();     // 20261021 ZJH Q16a-P2：节距判定
    m_dPitchMaxMax = c.value(QStringLiteral("pitchMaxMax")).toDouble();     // 20261031 ZJH 最大节距上限
    m_strMethod = c.value(QStringLiteral("method")).toString();             // 20261103 ZJH 找边方法
    m_dMinSnr = c.value(QStringLiteral("minSnr")).toDouble();               // 20261103 ZJH 信噪比门槛
    m_strChannel = c.value(QStringLiteral("channel")).toString();           // 20261103 ZJH 通道
    m_dLockRow = c.value(QStringLiteral("lockRow")).toDouble();             // 20261103 ZJH 锁定点行（参考图）
    m_dLockCol = c.value(QStringLiteral("lockCol")).toDouble();             // 20261103 ZJH 锁定点列（参考图）
    m_nLockPolarity = c.value(QStringLiteral("lockPolarity")).toInt();      // 20261103 ZJH 锁定极性
    m_dLockSigma = c.value(QStringLiteral("lockSigma")).toDouble();         // 20261103 ZJH 锁定尺度
    m_dLockContrast = c.value(QStringLiteral("lockContrast")).toDouble();   // 20261103 ZJH 锁定对比度
    m_dLockTol = c.value(QStringLiteral("lockTol")).toDouble();             // 20261103 ZJH 位置容差
    return true;  // 20261031 ZJH 接受
}
// 20261031 ZJH 把成员按键名写进 JSON 存配方，键名与规格表一一对应
void CaliperParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 量测矩形按五个分量写成一个子对象
    o.insert(QStringLiteral("measureRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    // 20261031 ZJH 平滑 σ 与边幅值阈值
    o.insert(QStringLiteral("sigma"), m_dSigma); o.insert(QStringLiteral("threshold"), m_dThreshold);
    // 20261031 ZJH 边极性与取对方式
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("pairSelect"), m_strPairSelect);
    // 20260910 ZJH 三个新键照常落盘；反向的 fromJson 走 ParamSet::validate，老配方缺这三个键时自动填 specs() 的缺省
    o.insert(QStringLiteral("mode"), m_strMode); o.insert(QStringLiteral("edgeSelect"), m_strEdgeSelect); o.insert(QStringLiteral("interpolation"), m_strInterpolation);
    o.insert(QStringLiteral("outputProfile"), m_bOutputProfile);   // 20260913 ZJH U-06
    o.insert(QStringLiteral("min"), m_dMin); o.insert(QStringLiteral("max"), m_dMax);  // 20261031 ZJH 量测值上下限
    o.insert(QStringLiteral("pitchMinMin"), m_dPitchMinMin); o.insert(QStringLiteral("pitchMaxMax"), m_dPitchMaxMax);   // 20261021 ZJH Q16a-P2
    o.insert(QStringLiteral("method"), m_strMethod); o.insert(QStringLiteral("minSnr"), m_dMinSnr); o.insert(QStringLiteral("channel"), m_strChannel);   // 20261103 ZJH 自动找边
    o.insert(QStringLiteral("lockRow"), m_dLockRow); o.insert(QStringLiteral("lockCol"), m_dLockCol);   // 20261103 ZJH 锁定的边（参考图上的点）
    o.insert(QStringLiteral("lockPolarity"), m_nLockPolarity); o.insert(QStringLiteral("lockSigma"), m_dLockSigma);   // 20261103 ZJH 锁定的边
    o.insert(QStringLiteral("lockContrast"), m_dLockContrast); o.insert(QStringLiteral("lockTol"), m_dLockTol);   // 20261103 ZJH 锁定的边
}
// 20261031 ZJH 从配方 JSON 读回：经 fromSet 校验，缺键取缺省。被拒时原因丢掉，成员保持原样
void CaliperParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
