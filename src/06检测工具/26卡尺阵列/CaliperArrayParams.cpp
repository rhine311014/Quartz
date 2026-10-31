#include "CaliperArrayParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

// 20261031 ZJH 卡尺阵列的参数规格表：界面按它渲染属性面板，宿主按它校验与钳位
const QVector<abi::ParamSpec>& CaliperArrayParams::specs() {
    // 20261031 ZJH 函数内静态表：首次调用时由下面的 lambda 建好一次，之后一直复用
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名，让下面的表写得短些
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序收各项规格

        // ---- 路径 ----
        abi::ParamSpec pk = spec("pathKind", "路径形状", T::Field, "路径", P::Enum, QStringLiteral("line"));
        pk.lstEnumText = {QStringLiteral("直线"), QStringLiteral("圆弧")};  // 20261031 ZJH 下拉框显示：直线、圆弧
        pk.lstEnumValue = {QStringLiteral("line"), QStringLiteral("arc")};  // 20261031 ZJH 对应取值 line / arc
        // 20261031 ZJH 提示：量测方向约定与两种路径各自的典型场合
        pk.strTip = QStringLiteral("N 个卡尺沿这条路径均匀排开，每个的量测方向**垂直于路径**——圆弧上就是径向。"
                                   "焊缝/划片道用直线，O 形圈/轴承/瓶口用圆弧");
        v.push_back(pk);  // 20261031 ZJH 收进路径形状
        // 20261031 ZJH 只在路径为直线时显示的参数：按 pathKind 显隐
        auto lineKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("line")}; return s; };
        // 20261031 ZJH 只在路径为圆弧时显示的参数
        auto arcKey  = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("arc")};  return s; };
        // 20261031 ZJH 坐标类参数的构造糖：现场档、双精度，组名与缺省值由调用方给
        auto coord = [](const char* szKey, const char* szLabel, const char* szGroup, double dDef) {
            // 20261031 ZJH 建一条双精度规格
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Field, szGroup, abi::ParamType::Double, dDef);
            // 20261031 ZJH 量程 ±1e6、两位小数、单位 px
            s.varMin = -1e6; s.varMax = 1e6; s.nDecimals = 2; s.strSuffix = QStringLiteral("px");
            return s;  // 20261031 ZJH 返回填好的坐标规格
        };
        abi::ParamSpec l1 = coord("lineRow1", "起点行", "路径", 100.0);  // 20261031 ZJH 直线起点行，缺省 100
        // 20261031 ZJH 提示：坐标相对基准坐标系，首末卡尺落在两端点
        l1.strTip = QStringLiteral("相对基准坐标系。第一个卡尺落在起点、最后一个落在终点，其余等距排在中间");
        v.push_back(lineKey(l1));  // 20261031 ZJH 收进起点行（直线时显示）
        v.push_back(lineKey(coord("lineCol1", "起点列", "路径", 60.0)));  // 20261031 ZJH 直线起点列，缺省 60
        v.push_back(lineKey(coord("lineRow2", "终点行", "路径", 100.0)));  // 20261031 ZJH 直线终点行，缺省 100
        v.push_back(lineKey(coord("lineCol2", "终点列", "路径", 340.0)));  // 20261031 ZJH 直线终点列，缺省 340
        v.push_back(arcKey(coord("arcRow", "圆心行", "路径", 200.0)));     // 20261031 ZJH 圆心行，缺省 200（圆弧时显示）
        v.push_back(arcKey(coord("arcCol", "圆心列", "路径", 200.0)));     // 20261031 ZJH 圆心列，缺省 200
        abi::ParamSpec ar = coord("arcRadius", "半径", "路径", 100.0);    // 20261031 ZJH 圆弧半径，缺省 100
        ar.varMin = 1.0;  // 20261031 ZJH 半径至少 1 px
        // 20261031 ZJH 提示：卡尺中心落在这个半径上，量测沿径向
        ar.strTip = QStringLiteral("卡尺中心落在这个半径上，量测方向沿径向——所以搜索半长要按「壁厚可能在哪个区间」给");
        v.push_back(arcKey(ar));  // 20261031 ZJH 收进半径（圆弧时显示）
        // 20261031 ZJH 起始角（度），缺省 0
        abi::ParamSpec a0 = spec("arcAngleStart", "起始角", T::Field, "路径", P::Double, 0.0);
        // 20261031 ZJH 量程 ±360、两位小数、单位度
        a0.varMin = -360.0; a0.varMax = 360.0; a0.nDecimals = 2; a0.strSuffix = QStringLiteral("°");
        v.push_back(arcKey(a0));  // 20261031 ZJH 收进起始角（圆弧时显示）
        // 20261031 ZJH 终止角（度），缺省 360
        abi::ParamSpec a1 = spec("arcAngleEnd", "终止角", T::Field, "路径", P::Double, 360.0);
        // 20261031 ZJH 量程 ±360、两位小数、单位度
        a1.varMin = -360.0; a1.varMax = 360.0; a1.nDecimals = 2; a1.strSuffix = QStringLiteral("°");
        // 20261031 ZJH 提示：整圈怎么填，以及首尾重合时算子会少布一个
        a1.strTip = QStringLiteral("整圈填 0 与 360。整圈时首尾两个卡尺会重合在同一处，算子会自动少布一个（见 .cpp 说明）");
        v.push_back(arcKey(a1));  // 20261031 ZJH 收进终止角（圆弧时显示）

        // ---- 卡尺 ----
        abi::ParamSpec cn = spec("count", "卡尺个数", T::Field, "卡尺", P::Int, 10);
        cn.varMin = 2; cn.varMax = 500;  // 20261031 ZJH 量程 2–500 个
        // 20261031 ZJH 提示：个数决定耗时与均匀性结论的分辨力
        cn.strTip = QStringLiteral("均匀排开的卡尺数。个数直接决定耗时，也决定「均匀性」这个结论的分辨力——"
                                   "只布 3 个量不出中间的局部缩颈");
        v.push_back(cn);                 // 20261031 ZJH 收进卡尺个数
        // 20261031 ZJH 搜索半长：沿量测方向（垂直路径）的半长，缺省 30 px
        abi::ParamSpec ml1 = spec("measureLength1", "搜索半长", T::Field, "卡尺", P::Double, 30.0);
        // 20261031 ZJH 量程 2–500、一位小数、单位 px
        ml1.varMin = 2.0; ml1.varMax = 500.0; ml1.nDecimals = 1; ml1.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：罩住特征可能出现的范围，又别扫进邻近的边
        ml1.strTip = QStringLiteral("沿量测方向（垂直路径）的半长。要罩得住特征可能出现的整个范围，但别大到把邻近的别的边也扫进来");
        v.push_back(ml1);  // 20261031 ZJH 收进搜索半长
        // 20261031 ZJH 卡尺半宽：沿路径方向的半宽，缺省 5 px
        abi::ParamSpec ml2 = spec("measureLength2", "卡尺半宽", T::Field, "卡尺", P::Double, 5.0);
        // 20261031 ZJH 量程 1–200、一位小数、单位 px
        ml2.varMin = 1.0; ml2.varMax = 200.0; ml2.nDecimals = 1; ml2.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：半宽的取舍，量均匀性时别超过相邻间距的一半
        ml2.strTip = QStringLiteral("沿路径方向的半宽，相当于每个卡尺「多厚」。大一点更抗噪，但会把这一段内的变化平均掉——"
                                    "量均匀性时它不宜超过相邻卡尺间距的一半，否则相邻两个会互相重叠、读数不独立");
        v.push_back(ml2);  // 20261031 ZJH 收进卡尺半宽
        // 20261031 ZJH 平滑 σ：提边前沿剖面高斯平滑的尺度，缺省 1.0
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0);
        sg.varMin = 0.4; sg.varMax = 10.0; sg.nDecimals = 1;  // 20261031 ZJH 量程 0.4–10，一位小数
        // 20261031 ZJH 提示：σ 与搜索半长的约束，以及提高 σ 的得失
        sg.strTip = QStringLiteral("HALCON measure 的 Sigma：须 ≤ 0.5×搜索半长，否则一条边都量不到。"
                                   "噪声大就往上提（A2 实测能改善重复性），代价是分辨不开靠得很近的两条边");
        v.push_back(sg);  // 20261031 ZJH 收进平滑 σ
        // 20261031 ZJH 边幅值阈值：灰度跳变至少多大才算边，缺省 20
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);
        th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);  // 20261031 ZJH 量程 1–255，收进阈值
        // 20261031 ZJH 边极性：六档，缺省全部，带「最强」的三档只有量宽模式能用
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        // 20261031 ZJH 下拉框的六个中文选项
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗"),
                          QStringLiteral("全部·最强"), QStringLiteral("正向·最强"), QStringLiteral("负向·最强")};
        // 20261031 ZJH 与上面逐项对应的 HALCON 取值
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative"),
                           QStringLiteral("all_strongest"), QStringLiteral("positive_strongest"), QStringLiteral("negative_strongest")};
        // 20261031 ZJH 提示：最强三档只在量宽模式可用
        tr.strTip = QStringLiteral("*_strongest 只有量宽模式可用（measure_pos 不认这三档），参数层会拦");
        v.push_back(tr);  // 20261031 ZJH 收进边极性
        // 20261031 ZJH 量测模式：边对量宽 / 单边找位，缺省量宽
        abi::ParamSpec md = spec("mode", "量测模式", T::Field, "卡尺", P::Enum, QStringLiteral("pairs"));
        md.lstEnumText = {QStringLiteral("边对量宽"), QStringLiteral("单边找位")};  // 20261031 ZJH 下拉框的两个中文选项
        md.lstEnumValue = {QStringLiteral("pairs"), QStringLiteral("pos")};  // 20261031 ZJH 对应取值 pairs / pos
        // 20261031 ZJH 提示：两种模式各量什么
        md.strTip = QStringLiteral("量宽=每个卡尺量一对边的距离（缝宽、壁厚）；找位=量单条边相对路径的有符号偏移（轮廓起伏、跳动）");
        v.push_back(md);  // 20261031 ZJH 收进量测模式
        // 20261031 ZJH 取对：一个卡尺里量到多对边时取哪一对，缺省最宽
        abi::ParamSpec ps_ = spec("pairSelect", "取对", T::Field, "卡尺", P::Enum, QStringLiteral("widest"));
        // 20261031 ZJH 下拉框：首对、末对、最宽
        ps_.lstEnumText = {QStringLiteral("首对"), QStringLiteral("末对"), QStringLiteral("最宽")};
        // 20261031 ZJH 对应取值 first / last / widest
        ps_.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("widest")};
        // 20261031 ZJH 只在量宽模式下显示
        ps_.strDependKey = QStringLiteral("mode"); ps_.lstShowWhen = {QStringLiteral("pairs")};
        v.push_back(ps_);  // 20261031 ZJH 收进取对
        // 20261031 ZJH 取边：单边找位时取哪一条边，缺省首边
        abi::ParamSpec es = spec("edgeSelect", "取边", T::Field, "卡尺", P::Enum, QStringLiteral("first"));
        // 20261031 ZJH 下拉框：首边、末边、最强
        es.lstEnumText = {QStringLiteral("首边"), QStringLiteral("末边"), QStringLiteral("最强")};
        // 20261031 ZJH 对应取值 first / last / strongest
        es.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("strongest")};
        es.strDependKey = QStringLiteral("mode"); es.lstShowWhen = {QStringLiteral("pos")};  // 20261031 ZJH 只在单边找位模式下显示
        v.push_back(es);  // 20261031 ZJH 收进取边
        // 20261031 ZJH 插值（专家级）：卡尺取样时的插值方式，缺省双线性
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "卡尺", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 下拉框的三个中文选项
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 逐项对应的 HALCON 插值名
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        // 20261031 ZJH 提示：为什么缺省用双线性
        ip.strTip = QStringLiteral("阵列里除少数几个外每个卡尺都带角度，取样点落在像素之间，最近邻会抹平亚像素信息；缺省双线性");
        v.push_back(ip);  // 20261031 ZJH 收进插值

        // 20261031 ZJH 输入图键（专家级）：读哪个上游节点的哪张图，缺省图像源的原图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20261031 ZJH 叠加上限（专家级）：卡尺数超过它就只画路径，缺省 100
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 100);
        mo.varMin = 0; mo.varMax = 500;  // 20261031 ZJH 量程 0–500
        // 20261031 ZJH 提示：卡尺数多时为什么要限画
        mo.strTip = QStringLiteral("卡尺数上百时全画会把显示包撑大、拖慢界面线程；超过这个数就只画路径不画每个框");
        v.push_back(mo);                 // 20261031 ZJH 收进叠加上限

        // ---- 判定 ----
        // 20260913 ZJH 四条合起来才是完整的「均匀性」口径：两条限住极值（有没有哪一处太窄/太宽），
        // 极差限住离散度（整体齐不齐——这一条才是均匀性本身），个数限住覆盖率（有没有几处根本没量到，
        // 那往往意味着那里根本没有特征，比"量到但超差"更严重）
        abi::ParamSpec vmin = spec("valueMin", "量测值下限", T::Judge, "判定", P::Double, -1e9);
        // 20261031 ZJH 量程 ±1e9（缺省取哨兵即不限）、三位小数、单位 px
        vmin.varMin = -1e9; vmin.varMax = 1e9; vmin.nDecimals = 3; vmin.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：下限对每一个读数生效
        vmin.strTip = QStringLiteral("对**每一个**卡尺的读数生效：最小的那个低于它就判 NG");
        v.push_back(vmin);  // 20261031 ZJH 收进量测值下限
        // 20261031 ZJH 量测值上限（判定）：最大的那个读数超过它就 NG，缺省不限
        abi::ParamSpec vmax = spec("valueMax", "量测值上限", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 量程 ±1e9、三位小数、单位 px
        vmax.varMin = -1e9; vmax.varMax = 1e9; vmax.nDecimals = 3; vmax.strSuffix = QStringLiteral("px");
        v.push_back(vmax);  // 20261031 ZJH 收进量测值上限
        // 20261031 ZJH 极差上限（判定）：最大读数减最小读数的上限，缺省不限
        abi::ParamSpec rmax = spec("rangeMax", "极差上限", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 量程 ±1e9、三位小数、单位 px
        rmax.varMin = -1e9; rmax.varMax = 1e9; rmax.nDecimals = 3; rmax.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：极差就是均匀性本身
        rmax.strTip = QStringLiteral("最大读数减最小读数的上限——**均匀性本身**。上下限都合格但极差超了，说明这一条/这一圈不齐");
        v.push_back(rmax);  // 20261031 ZJH 收进极差上限
        // 20261031 ZJH 量到个数下限（判定）：缺省 0 即不判
        abi::ParamSpec cmin = spec("countMin", "量到个数下限", T::Judge, "判定", P::Int, 0);
        cmin.varMin = 0; cmin.varMax = 500;  // 20261031 ZJH 量程 0–500 个
        // 20261031 ZJH 提示：量不到为什么往往更严重
        cmin.strTip = QStringLiteral("0 = 不判。有几处根本量不到往往比「量到但超差」更严重——那说明那里压根没有特征");
        v.push_back(cmin);                   // 20261031 ZJH 收进个数下限
        return v;  // 20261031 ZJH 建好的规格表交给静态变量
    }();
    return s_vecSpecs;                       // 20261031 ZJH 返回同一份静态表
}

// 20261031 ZJH 收一组参数：先按规格校验钳位，再做跨键校验，全过了才写进成员。返回假时 pErr 带原因、成员一个都没改
bool CaliperArrayParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份：校验会就地钳位修正
    if (!validateParams(specs(), c, pErr, "CaliperArray")) return false;  // 20261031 ZJH 按规格校验：越界钳位并落日志，枚举值不认就拒绝
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律）：拒绝 = 一个字都没改
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();    // 20261031 ZJH 平滑 σ，下面与搜索半长一起校验
    // 校验 1：与单卡尺同一条 HALCON 硬约束——gen_measure_rectangle2 要求 Sigma ≤ 0.5×Length1。
    // 越界时 HALCON 不报错，只是**一条边都量不到**：现场看到的是「零件没问题却整排都 NG」，最难查
    if (dSigma > 0.5 * dLen1) {
        // 20261031 ZJH 文案带上当前 σ 与半长，方便现场改
        if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "sigma=%1 过大：须 ≤ 0.5×搜索半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    // 校验 2：measure_pos 的 Transition 只有 all/negative/positive；*_strongest 是 measure_pairs 专有的。
    // 单边模式下选了它 HALCON 直接抛异常、整个节点记 Failed（故障色），在参数层拒绝现场当场就能改回来
    const QString strMode = c.value(QStringLiteral("mode")).toString();
    const QString strTransition = c.value(QStringLiteral("transition")).toString();  // 20261031 ZJH 边极性，下面与模式一起校验
    // 20261031 ZJH 单边找位选了最强三档：measure_pos 不认，拒绝
    if (strMode == QStringLiteral("pos") && strTransition.endsWith(QStringLiteral("_strongest"))) {
        // 20261031 ZJH 文案点名当前极性与 measure_pos 认的三档
        if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "单边模式不支持 *_strongest（当前边极性 %1）：measure_pos 只认 all/positive/negative").arg(strTransition);
        return false;  // 20261031 ZJH 拒绝，成员不动
    }
    const QString strPathKind = c.value(QStringLiteral("pathKind")).toString();  // 20261031 ZJH 路径形状
    // 20261031 ZJH 直线路径：两端点不能重合
    if (strPathKind == QStringLiteral("line")) {
        // 校验 3：路径两端点重合 ⇒ 方向没有定义，N 个卡尺会全挤在一点、方向角是 atan2(0,0)
        const double dR1 = c.value(QStringLiteral("lineRow1")).toDouble(), dC1 = c.value(QStringLiteral("lineCol1")).toDouble();
        // 20261031 ZJH 终点行列
        const double dR2 = c.value(QStringLiteral("lineRow2")).toDouble(), dC2 = c.value(QStringLiteral("lineCol2")).toDouble();
        // 20261031 ZJH 两端点距离几乎为零：方向没有定义
        if (std::hypot(dR2 - dR1, dC2 - dC1) < 1e-6) {
            // 20261031 ZJH 文案报出重合的那个点
            if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "路径两端点重合（(%1, %2)）：方向没有定义，N 个卡尺会全挤在一点")
                                  .arg(dR1, 0, 'f', 2).arg(dC1, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝，成员不动
        }
    } else {               // 20261031 ZJH 圆弧路径：起止角不能相等
        // 校验 4：圆弧起止角相等 ⇒ 同上，所有卡尺重合在一处
        const double dA0 = c.value(QStringLiteral("arcAngleStart")).toDouble();
        const double dA1 = c.value(QStringLiteral("arcAngleEnd")).toDouble();  // 20261031 ZJH 终止角（度）
        // 20261031 ZJH 起止角几乎相等：所有卡尺会重合
        if (std::abs(dA1 - dA0) < 1e-6) {
            // 20261031 ZJH 文案报出当前角度，并提示整圈的填法
            if (pErr) *pErr = QCoreApplication::translate("CaliperArrayParams", "圆弧起止角相等（都是 %1°）：所有卡尺会重合在一处；整圈请填 0 与 360").arg(dA0, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝，成员不动
        }
    }

    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 全部校验通过，开始写成员：输入图键
    m_strPathKind = strPathKind;  // 20261031 ZJH 路径形状
    m_dLineRow1 = c.value(QStringLiteral("lineRow1")).toDouble();      // 20261031 ZJH 直线起点行
    m_dLineCol1 = c.value(QStringLiteral("lineCol1")).toDouble();      // 20261031 ZJH 直线起点列
    m_dLineRow2 = c.value(QStringLiteral("lineRow2")).toDouble();      // 20261031 ZJH 直线终点行
    m_dLineCol2 = c.value(QStringLiteral("lineCol2")).toDouble();      // 20261031 ZJH 直线终点列
    m_dArcRow = c.value(QStringLiteral("arcRow")).toDouble();          // 20261031 ZJH 圆心行
    m_dArcCol = c.value(QStringLiteral("arcCol")).toDouble();          // 20261031 ZJH 圆心列
    m_dArcRadius = c.value(QStringLiteral("arcRadius")).toDouble();    // 20261031 ZJH 圆弧半径
    m_dArcAngleStartDeg = c.value(QStringLiteral("arcAngleStart")).toDouble();  // 20261031 ZJH 起始角（度）
    m_dArcAngleEndDeg = c.value(QStringLiteral("arcAngleEnd")).toDouble();      // 20261031 ZJH 终止角（度）
    m_nCount = c.value(QStringLiteral("count")).toInt();                        // 20261031 ZJH 卡尺个数
    m_dLen1 = dLen1;  // 20261031 ZJH 搜索半长
    m_dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();             // 20261031 ZJH 卡尺半宽
    m_dSigma = dSigma;  // 20261031 ZJH 平滑 σ
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();             // 20261031 ZJH 边幅值阈值
    m_strTransition = strTransition;  // 20261031 ZJH 边极性
    m_strMode = strMode;              // 20261031 ZJH 量测模式
    m_strPairSelect = c.value(QStringLiteral("pairSelect")).toString();         // 20261031 ZJH 取对规则
    m_strEdgeSelect = c.value(QStringLiteral("edgeSelect")).toString();         // 20261031 ZJH 取边规则
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();   // 20261031 ZJH 插值方式
    m_dValueMin = c.value(QStringLiteral("valueMin")).toDouble();               // 20261031 ZJH 量测值下限
    m_dValueMax = c.value(QStringLiteral("valueMax")).toDouble();               // 20261031 ZJH 量测值上限
    m_dRangeMax = c.value(QStringLiteral("rangeMax")).toDouble();               // 20261031 ZJH 极差上限
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();                  // 20261031 ZJH 量到个数下限
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();              // 20261031 ZJH 叠加上限
    return true;  // 20261031 ZJH 参数已全部生效
}

// 20261031 ZJH 参数写进方案 JSON：键名与规格表一致，漏写一项则存盘再打开就退回缺省
void CaliperArrayParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("pathKind"), m_strPathKind);    // 20261031 ZJH 路径形状
    o.insert(QStringLiteral("lineRow1"), m_dLineRow1);      // 20261031 ZJH 直线起点行
    o.insert(QStringLiteral("lineCol1"), m_dLineCol1);      // 20261031 ZJH 直线起点列
    o.insert(QStringLiteral("lineRow2"), m_dLineRow2);      // 20261031 ZJH 直线终点行
    o.insert(QStringLiteral("lineCol2"), m_dLineCol2);      // 20261031 ZJH 直线终点列
    o.insert(QStringLiteral("arcRow"), m_dArcRow);          // 20261031 ZJH 圆心行
    o.insert(QStringLiteral("arcCol"), m_dArcCol);          // 20261031 ZJH 圆心列
    o.insert(QStringLiteral("arcRadius"), m_dArcRadius);    // 20261031 ZJH 圆弧半径
    o.insert(QStringLiteral("arcAngleStart"), m_dArcAngleStartDeg);  // 20261031 ZJH 起始角（度）
    o.insert(QStringLiteral("arcAngleEnd"), m_dArcAngleEndDeg);      // 20261031 ZJH 终止角（度）
    o.insert(QStringLiteral("count"), m_nCount);                     // 20261031 ZJH 卡尺个数
    o.insert(QStringLiteral("measureLength1"), m_dLen1);             // 20261031 ZJH 搜索半长
    o.insert(QStringLiteral("measureLength2"), m_dLen2);             // 20261031 ZJH 卡尺半宽
    o.insert(QStringLiteral("sigma"), m_dSigma);                     // 20261031 ZJH 平滑 σ
    o.insert(QStringLiteral("threshold"), m_dThreshold);             // 20261031 ZJH 边幅值阈值
    o.insert(QStringLiteral("transition"), m_strTransition);         // 20261031 ZJH 边极性
    o.insert(QStringLiteral("mode"), m_strMode);                     // 20261031 ZJH 量测模式
    o.insert(QStringLiteral("pairSelect"), m_strPairSelect);         // 20261031 ZJH 取对规则
    o.insert(QStringLiteral("edgeSelect"), m_strEdgeSelect);         // 20261031 ZJH 取边规则
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);   // 20261031 ZJH 插值方式
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);           // 20261031 ZJH 叠加上限
    o.insert(QStringLiteral("valueMin"), m_dValueMin);               // 20261031 ZJH 量测值下限
    o.insert(QStringLiteral("valueMax"), m_dValueMax);               // 20261031 ZJH 量测值上限
    o.insert(QStringLiteral("rangeMax"), m_dRangeMax);               // 20261031 ZJH 极差上限
    o.insert(QStringLiteral("countMin"), m_nCountMin);               // 20261031 ZJH 量到个数下限
}

// 20261031 ZJH 读盘：JSON 转成参数集走同一套校验，校验不过就保持原值（原因丢弃）
void CaliperArrayParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
