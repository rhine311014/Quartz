// 20261021 ZJH Q16a-P3（设计 R3）：点集拟合的参数声明与读写
#include "FitPointsParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams / spec / dbl 的唯一出处

namespace quartz::tools {

// 20261031 ZJH 点集拟合的参数规格：输入、拟合、判定三组
const QVector<abi::ParamSpec>& FitPointsParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier;  // 20261031 ZJH 层级简写
        using P = abi::ParamType;  // 20261031 ZJH 类型简写
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个追加的规格
        // 20261021 ZJH 点从哪来：上游节点名（裸名）。读它的 rows / cols（斑点的各斑行列、三个匹配的各实例行列都叫这两个名字，取舍 A-e）
        abi::ParamSpec pf = spec("pointsFrom", "点来自", T::Field, "输入", P::Text, QStringLiteral("斑点"));
        pf.strTip = QStringLiteral("上游节点名：读它的 rows / cols 两个列表（斑点的各斑行列、形状 / 灰度 / 形变匹配的各实例行列、卡尺阵列 / 趋势边缘的各点边位置、颜色识别的格中心）");   // 20261021 ZJH Q16a 评审 B-M2：输入面写全
        v.push_back(pf);  // 20261031 ZJH 点来自入表
        abi::ParamSpec sh = spec("shape", "拟合成", T::Field, "拟合", P::Enum, QStringLiteral("circle"));  // 20261031 ZJH 拟合成：现场档，缺省圆
        sh.lstEnumText = {QStringLiteral("圆"), QStringLiteral("直线")};  // 20261031 ZJH 下拉显示：圆、直线
        sh.lstEnumValue = {QStringLiteral("circle"), QStringLiteral("line")};  // 20261031 ZJH 存盘值 circle / line
        sh.strTip = QStringLiteral("圆：至少 3 个点（孔位分布圆 PCD）；直线：至少 2 个点（多点定基准边）");                        // 20261031 ZJH 提示：圆至少 3 点，直线至少 2 点
        v.push_back(sh);  // 20261031 ZJH 拟合成入表
        // 20261021 ZJH 方法取值就是 HALCON fit_circle_contour_xld / fit_line_contour_xld 的 Algorithm 原值（26.05 文档核过）
        abi::ParamSpec mc = spec("circleMethod", "拟合方法", T::Field, "拟合", P::Enum, QStringLiteral("geometric"));
        // 20261031 ZJH 下拉显示的六种圆拟合方法
        mc.lstEnumText = {QStringLiteral("代数"), QStringLiteral("几何"), QStringLiteral("代数·Huber"), QStringLiteral("代数·Tukey"),
                          QStringLiteral("几何·Huber"), QStringLiteral("几何·Tukey")};
        // 20261031 ZJH 存盘值就是 HALCON 的 Algorithm 原值
        mc.lstEnumValue = {QStringLiteral("algebraic"), QStringLiteral("geometric"), QStringLiteral("ahuber"), QStringLiteral("atukey"),
                           QStringLiteral("geohuber"), QStringLiteral("geotukey")};
        // 20261031 ZJH 提示：几何准、代数快，有离群点用鲁棒法
        mc.strTip = QStringLiteral("几何 = 最小化点到圆的距离（准）；代数更快；Huber / Tukey 是鲁棒法：有离群点（漏检、多检的孔）时用，Tukey 直接剔除");
        mc.strDependKey = QStringLiteral("shape");  // 20261031 ZJH 依赖「拟合成」
        mc.lstShowWhen = {QStringLiteral("circle")};  // 20261031 ZJH 只在拟合圆时显示
        v.push_back(mc);  // 20261031 ZJH 圆拟合方法入表
        // 20261031 ZJH 直线拟合方法：现场档，缺省最小二乘
        abi::ParamSpec ml = spec("lineMethod", "拟合方法", T::Field, "拟合", P::Enum, QStringLiteral("regression"));
        // 20261031 ZJH 下拉显示的五种直线拟合方法
        ml.lstEnumText = {QStringLiteral("最小二乘"), QStringLiteral("Huber"), QStringLiteral("Tukey"), QStringLiteral("剔除（drop）"), QStringLiteral("Gauss")};
        // 20261031 ZJH 存盘值就是 HALCON 的 Algorithm 原值
        ml.lstEnumValue = {QStringLiteral("regression"), QStringLiteral("huber"), QStringLiteral("tukey"), QStringLiteral("drop"), QStringLiteral("gauss")};
        ml.strTip = QStringLiteral("最小二乘最快；其余是鲁棒法，有离群点时用");  // 20261031 ZJH 提示：有离群点时用鲁棒法
        ml.strDependKey = QStringLiteral("shape");           // 20261031 ZJH 依赖「拟合成」
        ml.lstShowWhen = {QStringLiteral("line")};           // 20261031 ZJH 只在拟合直线时显示
        v.push_back(ml);  // 20261031 ZJH 直线拟合方法入表
        // 20261031 ZJH 剔除系数：专家档，1 到 10，缺省 2
        v.push_back(dbl("clipFactor", "剔除系数", T::Expert, "拟合", 2.0, 1.0, 10.0, "鲁棒法的 ClippingFactor：离群判据 = 系数 × 残差的标准差，越小剔得越狠"));
        abi::ParamSpec mp = spec("minPoints", "最少点数", T::Expert, "拟合", P::Int, 2);   // 20261021 ZJH Q16a 评审 B-I4：缺省 2（直线 2 点即可，圆另由 3 兜底）
        mp.varMin = 2;    // 20261031 ZJH 至少 2 个点
        mp.varMax = 100000;  // 20261031 ZJH 上限 100000
        mp.strTip = QStringLiteral("点不够就不拟合（业务 NG）；圆至少按 3 算、直线至少按 2 算");             // 20261031 ZJH 提示：点不够不拟合，判业务 NG
        v.push_back(mp);     // 20261031 ZJH 最少点数入表
        abi::ParamSpec cmin = spec("countMin", "点数下限", T::Judge, "判定", P::Double, -1e9);  // 20261031 ZJH 点数下限：判定档，缺省不判
        cmin.varMin = -1e9;  // 20261031 ZJH 哨兵下界
        cmin.varMax = 1e9;   // 20261031 ZJH 哨兵上界
        v.push_back(cmin);   // 20261031 ZJH 点数下限入表
        abi::ParamSpec cmax = spec("countMax", "点数上限", T::Judge, "判定", P::Double, 1e9);  // 20261031 ZJH 点数上限：判定档，缺省不判
        cmax.varMin = -1e9;  // 20261031 ZJH 哨兵下界
        cmax.varMax = 1e9;   // 20261031 ZJH 哨兵上界
        v.push_back(cmax);   // 20261031 ZJH 点数上限入表
        // 20261021 ZJH Q16a 评审 B-M7：判直径（同找圆：PCD 的 D 就是直径，图纸按直径标）
        abi::ParamSpec rmin = spec("diameterMin", "直径下限", T::Judge, "判定", P::Double, -1e9);
        rmin.varMin = -1e9;  // 20261031 ZJH 哨兵下界
        rmin.varMax = 1e9;   // 20261031 ZJH 哨兵上界
        rmin.strSuffix = QStringLiteral("px");  // 20261031 ZJH 单位像素
        rmin.nDecimals = 3;                     // 20261031 ZJH 三位小数
        rmin.strDependKey = QStringLiteral("shape");  // 20261031 ZJH 依赖「拟合成」
        rmin.lstShowWhen = {QStringLiteral("circle")};  // 20261031 ZJH 只在拟合圆时显示
        v.push_back(rmin);                      // 20261031 ZJH 直径下限入表
        abi::ParamSpec rmax = spec("diameterMax", "直径上限", T::Judge, "判定", P::Double, 1e9);  // 20261031 ZJH 直径上限：判定档，缺省不判
        rmax.varMin = -1e9;                     // 20261031 ZJH 哨兵下界
        rmax.varMax = 1e9;                      // 20261031 ZJH 哨兵上界
        rmax.strSuffix = QStringLiteral("px");  // 20261031 ZJH 单位像素
        rmax.nDecimals = 3;                     // 20261031 ZJH 三位小数
        rmax.strDependKey = QStringLiteral("shape");  // 20261031 ZJH 依赖「拟合成」
        rmax.lstShowWhen = {QStringLiteral("circle")};  // 20261031 ZJH 只在拟合圆时显示
        v.push_back(rmax);                      // 20261031 ZJH 直径上限入表
        // 20261021 ZJH Q16a 评审 B-I1：键按「来源字段 + Max」起名（来源 rms），判定页与运行画面的「改限」才找得到
        abi::ParamSpec res = spec("rmsMax", "残差 RMS 上限", T::Judge, "判定", P::Double, 1e9);
        res.varMin = -1e9;                      // 20261031 ZJH 哨兵下界
        res.varMax = 1e9;                       // 20261031 ZJH 哨兵上界
        res.strSuffix = QStringLiteral("px");   // 20261031 ZJH 单位像素
        res.nDecimals = 3;                      // 20261031 ZJH 三位小数
        // 20261031 ZJH 提示：内点残差去均值后的均方根，点位偏离时变大
        res.strTip = QStringLiteral("内点到拟合圆 / 线的有符号距离去均值后的均方根（同找圆、拟合直线：鲁棒法剔掉的点不算；圆内点不到 4 个、线不到 3 个时不算）；点位偏离（孔位置度）时变大");
        v.push_back(res);                       // 20261031 ZJH 残差上限入表
        return v;  // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;  // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员。pCorrections 收钳位记录，校验不过返回假
bool FitPointsParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "FitPoints", pCorrections)) return false;  // 20261031 ZJH 校验不过（如枚举不认）就不动成员
    m_strPointsFrom = c.value(QStringLiteral("pointsFrom")).toString();   // 20261021 ZJH 裸节点名（不去空白：与别的引用槽同口径，体检报「首尾空白对不上」才是实情，评审 B-I8）
    m_strShape = c.value(QStringLiteral("shape")).toString();             // 20261031 ZJH 拟合成圆或直线
    m_strCircleMethod = c.value(QStringLiteral("circleMethod")).toString();          // 20261031 ZJH 圆拟合方法
    m_strLineMethod = c.value(QStringLiteral("lineMethod")).toString();              // 20261031 ZJH 直线拟合方法
    m_dClipFactor = c.value(QStringLiteral("clipFactor")).toDouble();                // 20261031 ZJH 剔除系数
    m_nMinPoints = c.value(QStringLiteral("minPoints")).toInt();                     // 20261031 ZJH 最少点数
    m_dCountMin = c.value(QStringLiteral("countMin")).toDouble();                    // 20261031 ZJH 点数下限
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();                    // 20261031 ZJH 点数上限
    m_dDiameterMin = c.value(QStringLiteral("diameterMin")).toDouble();              // 20261031 ZJH 直径下限
    m_dDiameterMax = c.value(QStringLiteral("diameterMax")).toDouble();              // 20261031 ZJH 直径上限
    m_dRmsMax = c.value(QStringLiteral("rmsMax")).toDouble();                        // 20261031 ZJH 残差 RMS 上限
    return true;  // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void FitPointsParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("pointsFrom"), m_strPointsFrom);  // 20261031 ZJH 点来自
    o.insert(QStringLiteral("shape"), m_strShape);            // 20261031 ZJH 拟合成
    o.insert(QStringLiteral("circleMethod"), m_strCircleMethod);  // 20261031 ZJH 圆拟合方法
    o.insert(QStringLiteral("lineMethod"), m_strLineMethod);      // 20261031 ZJH 直线拟合方法
    o.insert(QStringLiteral("clipFactor"), m_dClipFactor);        // 20261031 ZJH 剔除系数
    o.insert(QStringLiteral("minPoints"), m_nMinPoints);          // 20261031 ZJH 最少点数
    o.insert(QStringLiteral("countMin"), m_dCountMin);            // 20261031 ZJH 点数下限
    o.insert(QStringLiteral("countMax"), m_dCountMax);            // 20261031 ZJH 点数上限
    o.insert(QStringLiteral("diameterMin"), m_dDiameterMin);      // 20261031 ZJH 直径下限
    o.insert(QStringLiteral("diameterMax"), m_dDiameterMax);      // 20261031 ZJH 直径上限
    o.insert(QStringLiteral("rmsMax"), m_dRmsMax);                // 20261031 ZJH 残差 RMS 上限
}

// 20261021 ZJH 读盘走同一条校验（缺键填缺省、越界钳到边）
void FitPointsParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);  // 20261031 ZJH 缺键填缺省、越界钳位
}

}
