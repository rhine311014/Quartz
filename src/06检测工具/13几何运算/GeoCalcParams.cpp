#include "GeoCalcParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
namespace quartz::tools {
namespace {
// 20261110 ZJH 「取卡尺的哪条边」参数规格：三项下拉，缺省第一边；两个元素共用，免得抄两遍
abi::ParamSpec edgeSpec(const char* szKey, const char* szLabel) {
    abi::ParamSpec e = spec(szKey, szLabel, abi::ParamTier::Field, "输入", abi::ParamType::Enum, QStringLiteral("edge1"));
    e.lstEnumText = {QStringLiteral("第一边"), QStringLiteral("第二边"), QStringLiteral("两边中点")};  // 20261110 ZJH 下拉框显示的文字
    e.lstEnumValue = {QStringLiteral("edge1"), QStringLiteral("edge2"), QStringLiteral("mid")};       // 20261110 ZJH 存进配方的取值
    // 20261110 ZJH 悬停提示：只对卡尺节点有用；点取边点，线取过边点且垂直于量测方向的直线
    e.strTip = QStringLiteral("上游节点是卡尺时才用：当「点」取这条边抓到的边点，当「线」取过这个点、垂直于量测方向的直线。"
                              "第二边与两边中点只有卡尺在边对模式下才有（单边模式只有第一边，选了第二边或两边中点会报「是单边模式，没有第二边」）");
    return e;  // 20261110 ZJH 交出规格
}
}
// 20261031 ZJH 参数规格表：两个上游元素（节点与类型）、度量种类、上下限
const QVector<abi::ParamSpec>& GeoCalcParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时构造一次，之后复用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个短别名，下面的行写得下
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序逐个加入
        // 20261031 ZJH 元素 A 的上游节点名，缺省为空
        v.push_back(spec("nodeA", "元素 A 节点", T::Field, "输入", P::Text, QString()));
        // 20261031 ZJH 元素 A 的类型：点、线、圆，缺省点
        abi::ParamSpec ka = spec("kindA", "元素 A 类型", T::Field, "输入", P::Enum, QStringLiteral("point"));
        ka.lstEnumText = {QStringLiteral("点"), QStringLiteral("线"), QStringLiteral("圆")};  // 20261031 ZJH 下拉框显示的文字
        // 20261031 ZJH 存进配方的取值，与上一行一一对应
        ka.lstEnumValue = {QStringLiteral("point"), QStringLiteral("line"), QStringLiteral("circle")};
        v.push_back(ka);  // 20261031 ZJH 加进规格表
        // 20261110 ZJH 元素 A 接的是卡尺时取哪条边（接别的工具时不看）：边对模式下可选第二边与两边中点，单边模式只有第一边
        v.push_back(edgeSpec("edgeA", "元素 A 取卡尺的边"));
        // 20261031 ZJH 元素 B 的上游节点名，缺省为空
        v.push_back(spec("nodeB", "元素 B 节点", T::Field, "输入", P::Text, QString()));
        // 20261031 ZJH 元素 B 的类型，缺省线
        abi::ParamSpec kb = spec("kindB", "元素 B 类型", T::Field, "输入", P::Enum, QStringLiteral("line"));
        kb.lstEnumText = {QStringLiteral("点"), QStringLiteral("线"), QStringLiteral("圆")};  // 20261031 ZJH 下拉框显示的文字
        // 20261031 ZJH 存进配方的取值，与上一行一一对应
        kb.lstEnumValue = {QStringLiteral("point"), QStringLiteral("line"), QStringLiteral("circle")};
        v.push_back(kb);  // 20261031 ZJH 加进规格表
        // 20261110 ZJH 元素 B 同样可选取卡尺的哪条边
        v.push_back(edgeSpec("edgeB", "元素 B 取卡尺的边"));
        // 20260913 ZJH M6b：度量表分三段，新键一律**追加在现有条目之后**（JSON 按字符串值读写，
        // 顺序不影响老配方兼容，但追加在后面能让界面上的排列与「先度量后构造」的思路一致）：
        //   · 原有五项（距离 / 夹角 / 交点 / 垂距 / 同心度）——T1 落地，一个字不动；
        //   · A-18 形位公差两项（平行度 / 垂直度）——出**长度**不是角度，理由见 GeoCalcTool.cpp 的算法注释；
        //   · A-14 几何构造五项（中点 / 两点构线 / 垂线 / 平行线 / 角平分线）——它们不产生量测值，
        //     产生的是**新的几何元素**，可以被下游另一个几何运算当 kindA/kindB 直接引用（键名刻意
        //     与 readElem 期望的一致：点用 row/col、线用 row1/col1/row2/col2），于是几何运算可以串起来用。
        // 没做的部分与理由写在 README：圆-线交点要出**两个**点、三点构圆与多点拟合要吃 **N 个**上游元素，
        // 两者都不是往这张枚举表里加一项就能了事的，得先改节点的输入/输出形状，属另一个切片
        abi::ParamSpec ms = spec("measure", "度量", T::Field, "计算", P::Enum, QStringLiteral("distance"));
        // 20261031 ZJH 下拉框显示的文字：五项度量、两项形位公差、五项构造
        ms.lstEnumText = {QStringLiteral("距离"), QStringLiteral("夹角"), QStringLiteral("交点"), QStringLiteral("垂距"), QStringLiteral("同心度"),
                          QStringLiteral("平行度"), QStringLiteral("垂直度"),
                          QStringLiteral("中点"), QStringLiteral("两点构线"), QStringLiteral("垂线"), QStringLiteral("平行线"), QStringLiteral("角平分线")};
        // 20261031 ZJH 存进配方的取值，与上面的文字逐项对应
        ms.lstEnumValue = {QStringLiteral("distance"), QStringLiteral("angle"), QStringLiteral("intersect"), QStringLiteral("signed"), QStringLiteral("concentric"),
                           QStringLiteral("parallel"), QStringLiteral("perpendicular"),
                           QStringLiteral("midpoint"), QStringLiteral("lineThrough"), QStringLiteral("perpLine"), QStringLiteral("paraLine"), QStringLiteral("bisector")};
        // 20261031 ZJH 悬停提示：平行度与垂直度出长度，后五项是构造
        ms.strTip = QStringLiteral("平行度/垂直度出的是**长度**（px）不是角度：把 A 的两端投到 B 上，"
                                   "量的是「这段长度上偏了多少」，与图纸的形位公差同一口径。"
                                   "后五项是**构造**——不出量测值，出一个新的几何元素供下游引用");
        v.push_back(ms);  // 20261031 ZJH 加进规格表
        // 20261111 ZJH 输出单位：px（缺省，老配方没有这个键、行为不变）/ mm。选 mm 时先把参与运算的点（线取两端点、圆取圆心与半径）
        // 经这一路相机的标定换到物理坐标再运算，value 与上下限都按毫米；只管长度类度量，角度、交点与构造不受影响，所以只在长度类度量下露出
        abi::ParamSpec un = spec("unit", "输出单位", T::Field, "计算", P::Enum, QStringLiteral("px"));
        un.lstEnumText = {QStringLiteral("像素（px）"), QStringLiteral("毫米（mm）")};  // 20261111 ZJH 下拉框显示的文字
        un.lstEnumValue = {QStringLiteral("px"), QStringLiteral("mm")};                 // 20261111 ZJH 存进配方的取值
        // 20261111 ZJH 悬停提示：做法、适用度量、没标定时的行为
        un.strTip = QStringLiteral("毫米：先把参与运算的点（线取两端点、圆取圆心与半径）经这一路相机的标定换算到物理坐标，再做几何运算——"
                                   "不是「像素距离 × 一个比例」，各向比例不同或有畸变时才算得对；下限与上限也按毫米填。"
                                   "只对距离 / 垂距 / 同心度 / 平行度 / 垂直度有效，夹角、交点与构造不受影响。这一路没标定（或两个输入来自不同相机）时本节点报错，不会静默退回像素");
        un.strDependKey = QStringLiteral("measure");  // 20261111 ZJH 只在长度类度量下露出
        un.lstShowWhen = {QStringLiteral("distance"), QStringLiteral("signed"), QStringLiteral("concentric"), QStringLiteral("parallel"), QStringLiteral("perpendicular")};
        v.push_back(un);  // 20261111 ZJH 加进规格表（紧跟度量之后）
        // 20260905 ZJH 评审已定下的哨兵纪律：varDefault 是哨兵值 ∓1e9 时，varMin/varMax 必须原样等于哨兵值，
        // 不能写成看似"合理"的较小上下界——否则 FlowEngine 两级 validate() 级联会把哨兵静默钳掉（Task 3 的教训）
        abi::ParamSpec vmin = spec("valueMin", "下限", T::Judge, "判定", P::Double, -1e9); vmin.varMin = -1e9; vmin.varMax = 1e9; vmin.nDecimals = 3;
        // 20260905 ZJH 评审 Important 2（Ruling 23）：intersect（交点）没有标量，这两个参数对它不参与判定——
        // 提示写进 strTip，避免用户以为给 intersect 设了下限就能卡掉"没求到交点"之类的场景
        vmin.strTip = QStringLiteral("对交点与五项构造（中点/两点构线/垂线/平行线/角平分线）无效——它们没有标量，判定只看构造是否成功");
        v.push_back(vmin);  // 20261031 ZJH 加进规格表
        // 20261031 ZJH 判定上限：缺省 1e9 即不限，区间取到正负哨兵
        abi::ParamSpec vmax = spec("valueMax", "上限", T::Judge, "判定", P::Double, 1e9); vmax.varMin = -1e9; vmax.varMax = 1e9; vmax.nDecimals = 3;
        // 20261031 ZJH 提示同下限：交点与构造不看它
        vmax.strTip = QStringLiteral("对交点与五项构造（中点/两点构线/垂线/平行线/角平分线）无效——它们没有标量，判定只看构造是否成功");
        v.push_back(vmax);  // 20261031 ZJH 加进规格表
        return v;           // 20261031 ZJH 交回完整规格表
    }();
    return s_vecSpecs;      // 20261031 ZJH 返回同一份静态表
}
// 20261031 ZJH 校验参数集（越界钳位、缺键填缺省），通过后写进成员
bool GeoCalcParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会就地改写
    if (!validateParams(specs(), c, pErr, "GeoCalc")) return false;  // 20261031 ZJH 校验不过（如枚举不认识）一个字都不改
    m_strNodeA = c.value(QStringLiteral("nodeA")).toString();        // 20261031 ZJH 元素 A 节点名
    m_strKindA = c.value(QStringLiteral("kindA")).toString();        // 20261031 ZJH 元素 A 类型
    m_strNodeB = c.value(QStringLiteral("nodeB")).toString();        // 20261031 ZJH 元素 B 节点名
    m_strKindB = c.value(QStringLiteral("kindB")).toString();        // 20261031 ZJH 元素 B 类型
    m_strEdgeA = c.value(QStringLiteral("edgeA")).toString();        // 20261110 ZJH 元素 A 取卡尺的哪条边
    m_strEdgeB = c.value(QStringLiteral("edgeB")).toString();        // 20261110 ZJH 元素 B 取卡尺的哪条边
    m_strMeasure = c.value(QStringLiteral("measure")).toString();    // 20261031 ZJH 度量种类
    m_strUnit = c.value(QStringLiteral("unit")).toString();          // 20261111 ZJH 输出单位（缺键时 validate 已补成缺省 px）
    m_dValueMin = c.value(QStringLiteral("valueMin")).toDouble();    // 20261031 ZJH 下限
    m_dValueMax = c.value(QStringLiteral("valueMax")).toDouble();    // 20261031 ZJH 上限
    return true;  // 20261031 ZJH 校验通过、成员已更新
}
// 20261031 ZJH 全部参数写进配方 JSON
void GeoCalcParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("nodeA"), m_strNodeA);  // 20261031 ZJH 元素 A 节点名
    o.insert(QStringLiteral("kindA"), m_strKindA);  // 20261031 ZJH 元素 A 类型
    o.insert(QStringLiteral("nodeB"), m_strNodeB);  // 20261031 ZJH 元素 B 节点名
    o.insert(QStringLiteral("kindB"), m_strKindB);  // 20261031 ZJH 元素 B 类型
    o.insert(QStringLiteral("edgeA"), m_strEdgeA);  // 20261110 ZJH 元素 A 取卡尺的哪条边
    o.insert(QStringLiteral("edgeB"), m_strEdgeB);  // 20261110 ZJH 元素 B 取卡尺的哪条边
    o.insert(QStringLiteral("measure"), m_strMeasure);  // 20261031 ZJH 度量种类
    o.insert(QStringLiteral("unit"), m_strUnit);        // 20261111 ZJH 输出单位
    o.insert(QStringLiteral("valueMin"), m_dValueMin);  // 20261031 ZJH 下限
    o.insert(QStringLiteral("valueMax"), m_dValueMax);  // 20261031 ZJH 上限
}
// 20261031 ZJH 从配方 JSON 恢复：转成参数集走同一条校验，失败原因不往外报
void GeoCalcParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
