#include "TrendEdgeParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 跨键校验的报错在产生处译（裁定 P6-e）
#include <cmath>

namespace quartz::tools {

// 20261031 ZJH 构造：路径各项先按规格表的缺省填好
TrendEdgeParams::TrendEdgeParams() {
    // 20260930 ZJH 与 specs() 的缺省逐项一致
    m_path.bLine = true;
    // 20261031 ZJH 直线缺省从 (100, 60) 横到 (100, 340)
    m_path.dLineRow1 = 100.0; m_path.dLineCol1 = 60.0; m_path.dLineRow2 = 100.0; m_path.dLineCol2 = 340.0;
    m_path.dArcRow = 200.0; m_path.dArcCol = 200.0; m_path.dArcRadius = 100.0;  // 20261031 ZJH 圆弧缺省圆心 (200, 200)、半径 100
    m_path.dArcStartDeg = 0.0; m_path.dArcEndDeg = 360.0;                       // 20261031 ZJH 缺省整圈 0 到 360 度
    m_path.nCount = 100;  // 20261031 ZJH 缺省 100 个点
    m_path.dLen1 = 20.0;  // 20261031 ZJH 搜索半长 20 px
    m_path.dLen2 = 1.0;   // 20261031 ZJH 点半宽 1 px
}

// 20261031 ZJH 是不是整圈：圆弧路径且起止角正好差 360 度
bool TrendEdgeParams::fullCircle() const {
    // 20261031 ZJH 角差与 360 相差不到 1e-6 度就算整圈
    return !m_path.bLine && std::abs(std::abs(m_path.dArcEndDeg - m_path.dArcStartDeg) - 360.0) < 1e-6;
}

// 20261031 ZJH 趋势边缘的参数规格：路径、卡尺、边提取、走势、输入、显示、判定七组
const QVector<abi::ParamSpec>& TrendEdgeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 短别名，下面写规格省字
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个追加的规格

        // ---- 路径（同卡尺阵列）----
        abi::ParamSpec pk = spec("pathKind", "路径形状", T::Field, "路径", P::Enum, QStringLiteral("line"));
        pk.lstEnumText = {QStringLiteral("直线"), QStringLiteral("圆弧")};  // 20261031 ZJH 下拉显示的两种形状
        pk.lstEnumValue = {QStringLiteral("line"), QStringLiteral("arc")};  // 20261031 ZJH 存盘值 line / arc
        // 20261031 ZJH 提示：量测方向垂直于路径，直边用直线、圆边用圆弧
        pk.strTip = QStringLiteral("沿这条路径逐点找边，量测方向**垂直于路径**——圆弧上就是径向。"
                                   "直边（板边、封口、焊缝边）用直线，圆边（瓶口、垫圈、孔口）用圆弧");
        v.push_back(pk);  // 20261031 ZJH 路径形状入表
        // 20261031 ZJH 包一层：只在直线路径下显示
        auto lineKey = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("line")}; return s; };
        // 20261031 ZJH 包一层：只在圆弧路径下显示
        auto arcKey  = [](abi::ParamSpec s) { s.strDependKey = QStringLiteral("pathKind"); s.lstShowWhen = {QStringLiteral("arc")};  return s; };
        // 20261031 ZJH 坐标类参数的通用规格：现场档、路径组、像素单位
        auto coord = [](const char* szKey, const char* szLabel, double dDef) {
            // 20261031 ZJH 先按键、显示名、缺省值建规格
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Field, "路径", abi::ParamType::Double, dDef);
            s.varMin = -1e6; s.varMax = 1e6; s.nDecimals = 2; s.strSuffix = QStringLiteral("px");  // 20261031 ZJH 范围正负一百万像素，两位小数
            return s;  // 20261031 ZJH 交回坐标规格
        };
        abi::ParamSpec l1 = coord("lineRow1", "起点行", 100.0);  // 20261031 ZJH 起点行，缺省 100
        // 20261031 ZJH 提示：坐标相对基准坐标系，首点落起点、末点落终点
        l1.strTip = QStringLiteral("相对基准坐标系。路径沿着要查的那条边画、落在边的附近：第一个点落在起点、最后一个落在终点");
        v.push_back(lineKey(l1));  // 20261031 ZJH 起点行入表（只在直线下显示）
        v.push_back(lineKey(coord("lineCol1", "起点列", 60.0)));  // 20261031 ZJH 起点列，缺省 60
        v.push_back(lineKey(coord("lineRow2", "终点行", 100.0)));  // 20261031 ZJH 终点行，缺省 100
        v.push_back(lineKey(coord("lineCol2", "终点列", 340.0)));  // 20261031 ZJH 终点列，缺省 340
        v.push_back(arcKey(coord("arcRow", "圆心行", 200.0)));     // 20261031 ZJH 圆心行，缺省 200（只在圆弧下显示）
        v.push_back(arcKey(coord("arcCol", "圆心列", 200.0)));     // 20261031 ZJH 圆心列，缺省 200
        abi::ParamSpec ar = coord("arcRadius", "半径", 100.0);    // 20261031 ZJH 半径，缺省 100
        ar.varMin = 1.0;  // 20261031 ZJH 半径至少 1 px
        // 20261031 ZJH 提示：半径取边的大致位置，沿径向找边
        ar.strTip = QStringLiteral("点落在这个半径上、沿径向找边——半径取边的大致位置，搜索半长罩住边可能偏到的范围");
        v.push_back(arcKey(ar));  // 20261031 ZJH 半径入表
        abi::ParamSpec a0 = spec("arcAngleStart", "起始角", T::Field, "路径", P::Double, 0.0);  // 20261031 ZJH 起始角，缺省 0 度
        // 20261031 ZJH 范围正负 360 度，两位小数
        a0.varMin = -360.0; a0.varMax = 360.0; a0.nDecimals = 2; a0.strSuffix = QStringLiteral("°");
        v.push_back(arcKey(a0));  // 20261031 ZJH 起始角入表
        abi::ParamSpec a1 = spec("arcAngleEnd", "终止角", T::Field, "路径", P::Double, 360.0);  // 20261031 ZJH 终止角，缺省 360 度
        // 20261031 ZJH 范围正负 360 度，两位小数
        a1.varMin = -360.0; a1.varMax = 360.0; a1.nDecimals = 2; a1.strSuffix = QStringLiteral("°");
        a1.strTip = QStringLiteral("整圈填 0 与 360：整圈时首尾相接，跨过起点的缺口算一段");                      // 20261031 ZJH 提示：整圈填 0 与 360
        v.push_back(arcKey(a1));  // 20261031 ZJH 终止角入表

        // ---- 卡尺 ----
        abi::ParamSpec cn = spec("count", "点数", T::Field, "卡尺", P::Int, 100);
        cn.varMin = 3; cn.varMax = 2000;  // 20261031 ZJH 3 到 2000 个点
        // 20261031 ZJH 提示：点距要比想抓的最小缺口窄一半以上
        cn.strTip = QStringLiteral("沿路径均匀找几个点。点距 = 路径长 ÷ (点数 − 1)，要比想抓的最小缺口窄一半以上——"
                                   "缺口只落在一个点上会被「缺陷最短点数」当噪声滤掉");
        v.push_back(cn);                  // 20261031 ZJH 点数入表
        abi::ParamSpec ml1 = spec("measureLength1", "搜索半长", T::Field, "卡尺", P::Double, 20.0);  // 20261031 ZJH 搜索半长，缺省 20 px
        // 20261031 ZJH 2 到 500 px，一位小数
        ml1.varMin = 2.0; ml1.varMax = 500.0; ml1.nDecimals = 1; ml1.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：罩住缺口深度，别扫进邻近的边
        ml1.strTip = QStringLiteral("沿量测方向（垂直路径）的半长：要罩得住缺口 / 毛刺的深度，别大到扫进邻近的别的边");
        v.push_back(ml1);  // 20261031 ZJH 搜索半长入表
        abi::ParamSpec ml2 = spec("measureLength2", "点半宽", T::Field, "卡尺", P::Double, 1.0);  // 20261031 ZJH 点半宽，缺省 1 px
        // 20261031 ZJH 0.5 到 200 px，一位小数
        ml2.varMin = 0.5; ml2.varMax = 200.0; ml2.nDecimals = 1; ml2.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：大一点抗噪，但会把窄缺口平均掉
        ml2.strTip = QStringLiteral("沿路径方向每个点「多厚」：大一点抗噪，但会把窄缺口平均掉——不宜超过点距的一半");
        v.push_back(ml2);  // 20261031 ZJH 点半宽入表
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "边提取", P::Double, 1.0);  // 20261031 ZJH 平滑 σ，缺省 1，归「边提取」组
        sg.varMin = 0.4; sg.varMax = 10.0; sg.nDecimals = 1;  // 20261031 ZJH 0.4 到 10，一位小数
        sg.strTip = QStringLiteral("HALCON measure 的 Sigma：须 ≤ 0.5×搜索半长，否则一条边都量不到");  // 20261031 ZJH 提示：σ 不能超过搜索半长的一半
        v.push_back(sg);  // 20261031 ZJH 平滑 σ 入表
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0);  // 20261031 ZJH 边幅值阈值，缺省 20
        th.varMin = 1.0; th.varMax = 255.0;  // 20261031 ZJH 1 到 255
        v.push_back(th);                     // 20261031 ZJH 边幅值阈值入表
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));  // 20261031 ZJH 边极性，缺省全部
        // 20261031 ZJH 下拉显示：全部、暗到亮、亮到暗
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")};
        // 20261031 ZJH 存盘值就是 HALCON 认的三档
        tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")};
        v.push_back(tr);  // 20261031 ZJH 边极性入表
        abi::ParamSpec es = spec("edgeSelect", "取边", T::Field, "边提取", P::Enum, QStringLiteral("first"));  // 20261031 ZJH 取边，缺省首边
        // 20261031 ZJH 下拉显示：首边、末边、最强
        es.lstEnumText = {QStringLiteral("首边"), QStringLiteral("末边"), QStringLiteral("最强")};
        // 20261031 ZJH 存盘值 first / last / strongest
        es.lstEnumValue = {QStringLiteral("first"), QStringLiteral("last"), QStringLiteral("strongest")};
        // 20261031 ZJH 提示：一个点扫到几条边时取哪一条
        es.strTip = QStringLiteral("一个点扫到几条边时取哪一条：首边 = 沿量测方向第一条（量测方向从路径一侧指向另一侧）");
        v.push_back(es);  // 20261031 ZJH 取边入表
        // 20261031 ZJH 插值，专家档，缺省双线性
        abi::ParamSpec ip = spec("interpolation", "插值", T::Expert, "卡尺", P::Enum, QStringLiteral("bilinear"));
        // 20261031 ZJH 下拉显示：最近邻、双线性、双三次
        ip.lstEnumText = {QStringLiteral("最近邻"), QStringLiteral("双线性"), QStringLiteral("双三次")};
        // 20261031 ZJH 存盘值就是 HALCON 认的三档
        ip.lstEnumValue = {QStringLiteral("nearest_neighbor"), QStringLiteral("bilinear"), QStringLiteral("bicubic")};
        v.push_back(ip);  // 20261031 ZJH 插值入表

        // ---- 走势（裁定 P8-b / P8-c）----
        abi::ParamSpec rf = spec("reference", "基准", T::Field, "走势", P::Enum, QStringLiteral("fit"));
        rf.lstEnumText = {QStringLiteral("拟合"), QStringLiteral("中位数")};  // 20261031 ZJH 下拉显示：拟合、中位数
        rf.lstEnumValue = {QStringLiteral("fit"), QStringLiteral("median")};  // 20261031 ZJH 存盘值 fit / median
        // 20261031 ZJH 提示：拟合不把整体倾斜、偏心算缺陷，中位数会把它算作偏离
        rf.strTip = QStringLiteral("偏离是跟谁比。拟合：直线路径按直线、圆弧按正圆拟合边的走势——边整体斜一点、圆心偏一点都不算缺陷，只抓局部的缺口 / 毛刺。"
                                   "中位数：边应在路径上的固定位置（夹具定死），整体斜了也算偏离");
        v.push_back(rf);  // 20261031 ZJH 基准入表
        abi::ParamSpec dt = spec("deviationTol", "偏离容差", T::Field, "走势", P::Double, 2.0);  // 20261031 ZJH 偏离容差，缺省 2 px
        // 20261031 ZJH 0.1 到 1000 px，两位小数
        dt.varMin = 0.1; dt.varMax = 1000.0; dt.nDecimals = 2; dt.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：偏离超过它才算偏了，连续够数才算一段缺陷
        dt.strTip = QStringLiteral("一个点的边位置偏离基准超过它才算「偏了」；连续偏了够「缺陷最短点数」个点才算一段缺陷");
        v.push_back(dt);  // 20261031 ZJH 偏离容差入表
        abi::ParamSpec dl = spec("defectLenMin", "缺陷最短点数", T::Field, "走势", P::Int, 2);  // 20261031 ZJH 缺陷最短点数，缺省 2
        dl.varMin = 1; dl.varMax = 1000;  // 20261031 ZJH 1 到 1000 个点
        // 20261031 ZJH 提示：滤掉单点噪声，没量到的点不打断一段
        dl.strTip = QStringLiteral("连续偏离的点数够这么多才算一段缺陷——滤掉单点的噪声（灰尘、反光）；没量到的点不打断一段");
        v.push_back(dl);                  // 20261031 ZJH 缺陷最短点数入表

        // 20261031 ZJH 输入图键，专家档，缺省接图像源的图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 60);  // 20261031 ZJH 叠加上限，专家档，缺省 60
        mo.varMin = 0; mo.varMax = 2000;  // 20261031 ZJH 0 到 2000
        mo.strTip = QStringLiteral("点数超过它就不画每个量测框（只画路径、边的走势与缺陷段）");                   // 20261031 ZJH 提示：点多时不画每个量测框
        v.push_back(mo);                  // 20261031 ZJH 叠加上限入表

        // ---- 判定：键按「来源字段 + Min/Max」起名，改限找得到 ----
        abi::ParamSpec dm = spec("deviationMax", "偏离上限", T::Judge, "判定", P::Double, 1e9);
        // 20261031 ZJH 范围用哨兵正负 1e9（缺省不判），三位小数
        dm.varMin = -1e9; dm.varMax = 1e9; dm.nDecimals = 3; dm.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：限最大偏离的绝对值，缺省不判
        dm.strTip = QStringLiteral("最大偏离（绝对值）不许超过它。缺省不判——缺陷由「缺陷段数」管；要限缺口有多深就填它");
        v.push_back(dm);  // 20261031 ZJH 偏离上限入表
        abi::ParamSpec jm = spec("jumpMax", "突变上限", T::Judge, "判定", P::Double, 1e9);  // 20261031 ZJH 突变上限，判定档，缺省不判
        // 20261031 ZJH 范围用哨兵正负 1e9（缺省不判），三位小数
        jm.varMin = -1e9; jm.varMax = 1e9; jm.nDecimals = 3; jm.strSuffix = QStringLiteral("px");
        // 20261031 ZJH 提示：限相邻两点的位置差，抓台阶、崩口
        jm.strTip = QStringLiteral("相邻两个点的边位置差（绝对值）不许超过它：抓台阶、崩口这类「突然一跳」");
        v.push_back(jm);  // 20261031 ZJH 突变上限入表
        abi::ParamSpec dc = spec("defectCountMax", "缺陷段数上限", T::Judge, "判定", P::Int, 0);  // 20261031 ZJH 缺陷段数上限，缺省 0
        dc.varMin = 0; dc.varMax = 100000;  // 20261031 ZJH 0 到 100000 段
        dc.strTip = QStringLiteral("缺省 0：有一段缺陷就 NG");  // 20261031 ZJH 提示：缺省 0 有一段就 NG
        v.push_back(dc);                    // 20261031 ZJH 缺陷段数上限入表
        abi::ParamSpec cm = spec("countMin", "量到个数下限", T::Judge, "判定", P::Int, 0);  // 20261031 ZJH 量到个数下限，缺省 0 不判
        cm.varMin = 0; cm.varMax = 2000;    // 20261031 ZJH 0 到 2000 个
        cm.strTip = QStringLiteral("0 = 不判。一大段量不到边往往比偏离更严重——那里可能整块缺了");             // 20261031 ZJH 提示：一大段量不到边可能是整块缺了
        v.push_back(cm);                    // 20261031 ZJH 量到个数下限入表
        return v;  // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;                      // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员：先单键钳位，再做三条跨键校验，任何一条不过就返回假、成员不动
bool TrendEdgeParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "TrendEdge", pCorrections)) return false;  // 20261031 ZJH 单键校验不过（如枚举不认）就返回
    // 跨键校验一律在写成员之前（拒绝 = 一个字都没改），三条同卡尺阵列
    const double dLen1 = c.value(QStringLiteral("measureLength1")).toDouble();
    const double dSigma = c.value(QStringLiteral("sigma")).toDouble();               // 20261031 ZJH 平滑 σ（已钳位）
    if (dSigma > 0.5 * dLen1) {   // gen_measure_rectangle2 的硬约束：越界时 HALCON 不报错，只是一条边都量不到
        // 20261031 ZJH 报 σ 过大，带上当前搜索半长
        if (pErr) *pErr = QCoreApplication::translate("TrendEdgeParams", "sigma=%1 过大：须 ≤ 0.5×搜索半长（当前半长 %2）").arg(dSigma, 0, 'f', 2).arg(dLen1, 0, 'f', 2);
        return false;             // 20261031 ZJH 拒绝，成员一个都没改
    }
    const bool bLine = c.value(QStringLiteral("pathKind")).toString() == QLatin1String("line");  // 20261031 ZJH 路径形状是不是直线
    // 20261031 ZJH 直线路径：两端点不能重合
    if (bLine) {
        // 20261031 ZJH 起点行列
        const double dR1 = c.value(QStringLiteral("lineRow1")).toDouble(), dC1 = c.value(QStringLiteral("lineCol1")).toDouble();
        // 20261031 ZJH 终点行列
        const double dR2 = c.value(QStringLiteral("lineRow2")).toDouble(), dC2 = c.value(QStringLiteral("lineCol2")).toDouble();
        if (std::hypot(dR2 - dR1, dC2 - dC1) < 1e-6) {   // 两端点重合：方向没有定义
            // 20261031 ZJH 报两端点重合，带上重合点坐标
            if (pErr) *pErr = QCoreApplication::translate("TrendEdgeParams", "路径两端点重合（(%1, %2)）：方向没有定义").arg(dR1, 0, 'f', 2).arg(dC1, 0, 'f', 2);
            return false;  // 20261031 ZJH 拒绝
        }
    } else {               // 20261031 ZJH 圆弧路径：起止角不能相等
        const double dA0 = c.value(QStringLiteral("arcAngleStart")).toDouble();  // 20261031 ZJH 起始角
        const double dA1 = c.value(QStringLiteral("arcAngleEnd")).toDouble();    // 20261031 ZJH 终止角
        if (std::abs(dA1 - dA0) < 1e-6) {   // 起止角相等：所有点重合在一处
            // 20261031 ZJH 报起止角相等，提示整圈填 0 与 360
            if (pErr) *pErr = QCoreApplication::translate("TrendEdgeParams", "圆弧起止角相等（都是 %1°）：所有点会重合在一处；整圈请填 0 与 360").arg(dA0, 0, 'f', 2);
            return false;                   // 20261031 ZJH 拒绝
        }
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_path.bLine = bLine;  // 20261031 ZJH 路径形状
    m_path.dLineRow1 = c.value(QStringLiteral("lineRow1")).toDouble();  // 20261031 ZJH 直线起点行
    m_path.dLineCol1 = c.value(QStringLiteral("lineCol1")).toDouble();  // 20261031 ZJH 直线起点列
    m_path.dLineRow2 = c.value(QStringLiteral("lineRow2")).toDouble();  // 20261031 ZJH 直线终点行
    m_path.dLineCol2 = c.value(QStringLiteral("lineCol2")).toDouble();  // 20261031 ZJH 直线终点列
    m_path.dArcRow = c.value(QStringLiteral("arcRow")).toDouble();      // 20261031 ZJH 圆心行
    m_path.dArcCol = c.value(QStringLiteral("arcCol")).toDouble();      // 20261031 ZJH 圆心列
    m_path.dArcRadius = c.value(QStringLiteral("arcRadius")).toDouble();  // 20261031 ZJH 半径
    m_path.dArcStartDeg = c.value(QStringLiteral("arcAngleStart")).toDouble();  // 20261031 ZJH 起始角（度）
    m_path.dArcEndDeg = c.value(QStringLiteral("arcAngleEnd")).toDouble();      // 20261031 ZJH 终止角（度）
    m_path.nCount = c.value(QStringLiteral("count")).toInt();                   // 20261031 ZJH 点数
    m_path.dLen1 = dLen1;  // 20261031 ZJH 搜索半长（上面已读过）
    m_path.dLen2 = c.value(QStringLiteral("measureLength2")).toDouble();        // 20261031 ZJH 点半宽
    m_dSigma = dSigma;     // 20261031 ZJH 平滑 σ（上面已读过）
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();             // 20261031 ZJH 边幅值阈值
    m_strTransition = c.value(QStringLiteral("transition")).toString();         // 20261031 ZJH 边极性
    m_strEdgeSelect = c.value(QStringLiteral("edgeSelect")).toString();         // 20261031 ZJH 取边
    m_strInterpolation = c.value(QStringLiteral("interpolation")).toString();   // 20261031 ZJH 插值
    // 20261031 ZJH 基准：只有 median 是中位数，其余都按拟合
    m_eReference = c.value(QStringLiteral("reference")).toString() == QLatin1String("median") ? trend::RefMode::Median : trend::RefMode::Fit;
    m_dDeviationTol = c.value(QStringLiteral("deviationTol")).toDouble();       // 20261031 ZJH 偏离容差
    m_nDefectLenMin = c.value(QStringLiteral("defectLenMin")).toInt();          // 20261031 ZJH 缺陷最短点数
    m_dDeviationMax = c.value(QStringLiteral("deviationMax")).toDouble();       // 20261031 ZJH 偏离上限
    m_dJumpMax = c.value(QStringLiteral("jumpMax")).toDouble();                 // 20261031 ZJH 突变上限
    m_nDefectCountMax = c.value(QStringLiteral("defectCountMax")).toInt();      // 20261031 ZJH 缺陷段数上限
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();                  // 20261031 ZJH 量到个数下限
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();              // 20261031 ZJH 叠加上限
    return true;  // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致（漏一个，存盘再打开就退回缺省）
void TrendEdgeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 路径形状存成 line / arc
    o.insert(QStringLiteral("pathKind"), m_path.bLine ? QStringLiteral("line") : QStringLiteral("arc"));
    o.insert(QStringLiteral("lineRow1"), m_path.dLineRow1);  // 20261031 ZJH 直线起点行
    o.insert(QStringLiteral("lineCol1"), m_path.dLineCol1);  // 20261031 ZJH 直线起点列
    o.insert(QStringLiteral("lineRow2"), m_path.dLineRow2);  // 20261031 ZJH 直线终点行
    o.insert(QStringLiteral("lineCol2"), m_path.dLineCol2);  // 20261031 ZJH 直线终点列
    o.insert(QStringLiteral("arcRow"), m_path.dArcRow);      // 20261031 ZJH 圆心行
    o.insert(QStringLiteral("arcCol"), m_path.dArcCol);      // 20261031 ZJH 圆心列
    o.insert(QStringLiteral("arcRadius"), m_path.dArcRadius);  // 20261031 ZJH 半径
    o.insert(QStringLiteral("arcAngleStart"), m_path.dArcStartDeg);  // 20261031 ZJH 起始角
    o.insert(QStringLiteral("arcAngleEnd"), m_path.dArcEndDeg);      // 20261031 ZJH 终止角
    o.insert(QStringLiteral("count"), m_path.nCount);                // 20261031 ZJH 点数
    o.insert(QStringLiteral("measureLength1"), m_path.dLen1);        // 20261031 ZJH 搜索半长
    o.insert(QStringLiteral("measureLength2"), m_path.dLen2);        // 20261031 ZJH 点半宽
    o.insert(QStringLiteral("sigma"), m_dSigma);                     // 20261031 ZJH 平滑 σ
    o.insert(QStringLiteral("threshold"), m_dThreshold);             // 20261031 ZJH 边幅值阈值
    o.insert(QStringLiteral("transition"), m_strTransition);         // 20261031 ZJH 边极性
    o.insert(QStringLiteral("edgeSelect"), m_strEdgeSelect);         // 20261031 ZJH 取边
    o.insert(QStringLiteral("interpolation"), m_strInterpolation);   // 20261031 ZJH 插值
    // 20261031 ZJH 基准存成 median / fit
    o.insert(QStringLiteral("reference"), m_eReference == trend::RefMode::Median ? QStringLiteral("median") : QStringLiteral("fit"));
    o.insert(QStringLiteral("deviationTol"), m_dDeviationTol);       // 20261031 ZJH 偏离容差
    o.insert(QStringLiteral("defectLenMin"), m_nDefectLenMin);       // 20261031 ZJH 缺陷最短点数
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);           // 20261031 ZJH 叠加上限
    o.insert(QStringLiteral("deviationMax"), m_dDeviationMax);       // 20261031 ZJH 偏离上限
    o.insert(QStringLiteral("jumpMax"), m_dJumpMax);                 // 20261031 ZJH 突变上限
    o.insert(QStringLiteral("defectCountMax"), m_nDefectCountMax);   // 20261031 ZJH 缺陷段数上限
    o.insert(QStringLiteral("countMin"), m_nCountMin);               // 20261031 ZJH 量到个数下限
}

// 20261031 ZJH 从存盘 JSON 恢复参数
void TrendEdgeParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
