#include "GeoCalcParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
namespace quartz::tools {
const QVector<abi::ParamSpec>& GeoCalcParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        v.push_back(spec("nodeA", "元素 A 节点", T::Field, "输入", P::Text, QString()));
        abi::ParamSpec ka = spec("kindA", "元素 A 类型", T::Field, "输入", P::Enum, QStringLiteral("point"));
        ka.lstEnumText = {QStringLiteral("点"), QStringLiteral("线"), QStringLiteral("圆")};
        ka.lstEnumValue = {QStringLiteral("point"), QStringLiteral("line"), QStringLiteral("circle")};
        v.push_back(ka);
        v.push_back(spec("nodeB", "元素 B 节点", T::Field, "输入", P::Text, QString()));
        abi::ParamSpec kb = spec("kindB", "元素 B 类型", T::Field, "输入", P::Enum, QStringLiteral("line"));
        kb.lstEnumText = {QStringLiteral("点"), QStringLiteral("线"), QStringLiteral("圆")};
        kb.lstEnumValue = {QStringLiteral("point"), QStringLiteral("line"), QStringLiteral("circle")};
        v.push_back(kb);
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
        ms.lstEnumText = {QStringLiteral("距离"), QStringLiteral("夹角"), QStringLiteral("交点"), QStringLiteral("垂距"), QStringLiteral("同心度"),
                          QStringLiteral("平行度"), QStringLiteral("垂直度"),
                          QStringLiteral("中点"), QStringLiteral("两点构线"), QStringLiteral("垂线"), QStringLiteral("平行线"), QStringLiteral("角平分线")};
        ms.lstEnumValue = {QStringLiteral("distance"), QStringLiteral("angle"), QStringLiteral("intersect"), QStringLiteral("signed"), QStringLiteral("concentric"),
                           QStringLiteral("parallel"), QStringLiteral("perpendicular"),
                           QStringLiteral("midpoint"), QStringLiteral("lineThrough"), QStringLiteral("perpLine"), QStringLiteral("paraLine"), QStringLiteral("bisector")};
        ms.strTip = QStringLiteral("平行度/垂直度出的是**长度**（px）不是角度：把 A 的两端投到 B 上，"
                                   "量的是「这段长度上偏了多少」，与图纸的形位公差同一口径。"
                                   "后五项是**构造**——不出量测值，出一个新的几何元素供下游引用");
        v.push_back(ms);
        // 20260905 ZJH 评审已定下的哨兵纪律：varDefault 是哨兵值 ∓1e9 时，varMin/varMax 必须原样等于哨兵值，
        // 不能写成看似"合理"的较小上下界——否则 FlowEngine 两级 validate() 级联会把哨兵静默钳掉（Task 3 的教训）
        abi::ParamSpec vmin = spec("valueMin", "下限", T::Judge, "判定", P::Double, -1e9); vmin.varMin = -1e9; vmin.varMax = 1e9; vmin.nDecimals = 3;
        // 20260905 ZJH 评审 Important 2（Ruling 23）：intersect（交点）没有标量，这两个参数对它不参与判定——
        // 提示写进 strTip，避免用户以为给 intersect 设了下限就能卡掉"没求到交点"之类的场景
        vmin.strTip = QStringLiteral("对交点与五项构造（中点/两点构线/垂线/平行线/角平分线）无效——它们没有标量，判定只看构造是否成功");
        v.push_back(vmin);
        abi::ParamSpec vmax = spec("valueMax", "上限", T::Judge, "判定", P::Double, 1e9); vmax.varMin = -1e9; vmax.varMax = 1e9; vmax.nDecimals = 3;
        vmax.strTip = QStringLiteral("对交点与五项构造（中点/两点构线/垂线/平行线/角平分线）无效——它们没有标量，判定只看构造是否成功");
        v.push_back(vmax);
        return v;
    }();
    return s_vecSpecs;
}
bool GeoCalcParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "GeoCalc")) return false;
    m_strNodeA = c.value(QStringLiteral("nodeA")).toString();
    m_strKindA = c.value(QStringLiteral("kindA")).toString();
    m_strNodeB = c.value(QStringLiteral("nodeB")).toString();
    m_strKindB = c.value(QStringLiteral("kindB")).toString();
    m_strMeasure = c.value(QStringLiteral("measure")).toString();
    m_dValueMin = c.value(QStringLiteral("valueMin")).toDouble();
    m_dValueMax = c.value(QStringLiteral("valueMax")).toDouble();
    return true;
}
void GeoCalcParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("nodeA"), m_strNodeA);
    o.insert(QStringLiteral("kindA"), m_strKindA);
    o.insert(QStringLiteral("nodeB"), m_strNodeB);
    o.insert(QStringLiteral("kindB"), m_strKindB);
    o.insert(QStringLiteral("measure"), m_strMeasure);
    o.insert(QStringLiteral("valueMin"), m_dValueMin);
    o.insert(QStringLiteral("valueMax"), m_dValueMax);
}
void GeoCalcParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
