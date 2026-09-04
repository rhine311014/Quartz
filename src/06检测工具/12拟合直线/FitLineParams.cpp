#include "FitLineParams.h"
#include <QVariantMap>
namespace quartz::tools {
namespace {
abi::ParamSpec spec(const char* szKey, const char* szLabel, abi::ParamTier tier, const char* szGroup, abi::ParamType type, const QVariant& varDefault) {
    abi::ParamSpec s; s.strKey = QLatin1String(szKey); s.strLabel = QString::fromUtf8(szLabel); s.tier = tier; s.strGroup = QString::fromUtf8(szGroup); s.type = type; s.varDefault = varDefault; return s;
}
}
const QVector<abi::ParamSpec>& FitLineParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // 20260905 ZJH 只有 rect2 一种形状（lstEnumText 单元素声明形状，界面据此选编辑器），无 strDependKey——
        // 不像斑点/浓淡那样要在三种 ROI 形状间切换显示
        abi::ParamSpec roi = spec("lineRoi", "直线区域", T::Field, "量测", P::Roi,
                                  QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 60.0}, {"len2", 20.0}});
        roi.lstEnumText = {QStringLiteral("rect2")};
        roi.strTip = QStringLiteral("相对基准坐标系的期望直线：长轴沿边、短轴是垂直搜索半宽");
        v.push_back(roi);
        abi::ParamSpec mw = spec("measureWidth", "量测切向半宽", T::Field, "量测", P::Double, 5.0); mw.varMin = 1.0; mw.varMax = 100.0; v.push_back(mw);
        abi::ParamSpec nm = spec("numMeasures", "量测点数", T::Field, "量测", P::Int, 30); nm.varMin = 5; nm.varMax = 360; v.push_back(nm);
        abi::ParamSpec th = spec("threshold", "边幅值阈值", T::Field, "边提取", P::Double, 20.0); th.varMin = 1.0; th.varMax = 255.0; v.push_back(th);
        abi::ParamSpec tr = spec("transition", "边极性", T::Field, "边提取", P::Enum, QStringLiteral("all"));
        tr.lstEnumText = {QStringLiteral("全部"), QStringLiteral("暗→亮"), QStringLiteral("亮→暗")}; tr.lstEnumValue = {QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative")}; v.push_back(tr);
        abi::ParamSpec ms = spec("minScore", "拟合分数下限", T::Field, "量测", P::Double, 0.5); ms.varMin = 0.0; ms.varMax = 1.0; v.push_back(ms);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20260905 ZJH 评审修复轮 1（Important）：angleMin/angleMax（线性区间）换成 angleRef/angleTol（参考角+容差）。
        // phi 是无向直线的角度，模 180° 后与它反向的角是同一条线，归一到 [-90,90] 后再用线性 CheckItem::inRange
        // 判定，会在归一化的环绕点（±90°）留一圈盲区——90.3° 折成 -89.7°，[85,95] 这种线性窗口会把它挡在外面，
        // 而 90.3° 与 90° 物理上几乎是同一条边。CheckItem::inRange 是纯线性比较、在 abi 里不可改，只能换判据类型：
        // 参考角 + 容差 + 模 180° 的角差（见 FitLineTool.cpp 的 angularDiffDeg），任何窄于 180° 的窗口都能
        // 等价表示（原 [10,50] 就是 ref=30,tol=20），表达力不损失
        abi::ParamSpec aref = spec("angleRef", "参考角", T::Judge, "判定", P::Double, 0.0); aref.varMin = -90.0; aref.varMax = 90.0; aref.strSuffix = QStringLiteral("°"); aref.nDecimals = 3; v.push_back(aref);
        // 20260905 ZJH 评审修复轮 2：varMax 必须等于哨兵值 1e9，不能钳到 90——
        // 全仓库既有哨兵参数（BlobParams.areaMax、FindCircleParams.diameterMax、CaliperParams、GrayParams）
        // varDefault 与 varMax 无一例外相等；这里若像修复轮 1 那样把 varMax 写成"物理合理上界"90，会撞
        // ParamSet::validate() 的两级钳制暗坑：FlowEngine::instantiate() 第一次 validate() 时键缺省，
        // 原样填入未裁剪的 1e9（ParamSet.cpp:21 缺省分支）；紧接着 applyParams()→fromSet() 内部第二次
        // validate() 时键已存在，落进 Double 钳制分支，1e9>varMax 就被静默钳成 90——FlowEngine.applyParams()
        // 热更新路径同构地重复一次。判定结果不受影响（angularDiffDeg 值域本就是 [0,90]，dDiff<=90 恒真，
        // 与"不限"效果等价），但两个真实副作用：① item.dMax 存的是 90 而非 1e9，CheckItem::unlimited(90)
        // 返回 false，界面会把「不限」显示成一个看似真实存在的具体限值 90.000；② 持久化快照与运行期生效值
        // 不一致（save 出去的应是生效值，FlowEngine.cpp:114 的设计承诺）。varMax 放宽到 1e9 后这两条都不
        // 会发生，且不影响任何判定——见 TestFitLine.cpp 里模拟两级 validate 级联的回归用例
        abi::ParamSpec atol = spec("angleTol", "角度容差", T::Judge, "判定", P::Double, 1e9); atol.varMin = 0.0; atol.varMax = 1e9; atol.strSuffix = QStringLiteral("°"); atol.nDecimals = 3; v.push_back(atol);
        return v;
    }();
    return s_vecSpecs;
}
bool FitLineParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!abi::ParamSet::validate(specs(), c, pErr)) return false;
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    const QVariantMap r = c.value(QStringLiteral("lineRoi")).toMap();
    m_roi.dRow = r.value(QStringLiteral("row")).toDouble(); m_roi.dCol = r.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r.value(QStringLiteral("len2")).toDouble();
    m_dMeasureWidth = c.value(QStringLiteral("measureWidth")).toDouble();
    m_nNumMeasures = c.value(QStringLiteral("numMeasures")).toInt();
    m_dThreshold = c.value(QStringLiteral("threshold")).toDouble();
    m_strTransition = c.value(QStringLiteral("transition")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dAngleRef = c.value(QStringLiteral("angleRef")).toDouble(); m_dAngleTol = c.value(QStringLiteral("angleTol")).toDouble();
    return true;
}
void FitLineParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("lineRoi"), QJsonObject{{"row", m_roi.dRow}, {"col", m_roi.dCol}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("measureWidth"), m_dMeasureWidth);
    o.insert(QStringLiteral("numMeasures"), m_nNumMeasures); o.insert(QStringLiteral("threshold"), m_dThreshold);
    o.insert(QStringLiteral("transition"), m_strTransition); o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("angleRef"), m_dAngleRef); o.insert(QStringLiteral("angleTol"), m_dAngleTol);
}
void FitLineParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }
}
