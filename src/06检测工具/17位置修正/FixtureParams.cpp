#include "FixtureParams.h"
#include "ToolText.h"   // 20260930 ZJH P6h：abi::toolText（报错里的枚举文字按界面语言）
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <cmath>           // 20260913 ZJH 两点重合校验用 std::hypot
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

const QVector<abi::ParamSpec>& FixtureParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // ---- 现场 / 来源 ----
        abi::ParamSpec sk = spec("sourceKind", "基准来源", T::Field, "来源", P::Enum, QStringLiteral("point"));
        sk.lstEnumText = {QStringLiteral("单点（不校正旋转）"), QStringLiteral("点 + 角度"), QStringLiteral("两点")};
        sk.lstEnumValue = {QStringLiteral("point"), QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};
        sk.strTip = QStringLiteral("单点=只跟平移；点+角度=位置取 A、角度取 B 的角度字段；两点=位置取 A、角度由 A→B 连线定（可再校正尺度）。"
                                   "找圆的圆心、几何运算的交点都直接当「点」用——它们输出的就是 row/col");
        v.push_back(sk);
        abi::ParamSpec na = spec("nodeA", "位置来源节点", T::Field, "来源", P::Text, QString());
        na.strTip = QStringLiteral("取它的 row/col 当基准点。找圆、几何运算（交点）、形状匹配都输出这两个字段");
        v.push_back(na);
        abi::ParamSpec nb = spec("nodeB", "角度/第二点来源节点", T::Field, "来源", P::Text, QString());
        nb.strDependKey = QStringLiteral("sourceKind");
        nb.lstShowWhen = {QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};
        nb.strTip = QStringLiteral("点+角度：取它的角度字段；两点：取它的 row/col 当第二个点");
        v.push_back(nb);
        abi::ParamSpec af = spec("angleField", "角度字段", T::Expert, "来源", P::Text, QStringLiteral("phi"));
        af.strDependKey = QStringLiteral("sourceKind");
        af.lstShowWhen = {QStringLiteral("pointAngle")};
        af.strTip = QStringLiteral("B 节点上取角度的字段名，单位**度**：拟合直线是 phi，形状匹配是 angle");
        v.push_back(af);
        abi::ParamSpec us = spec("useScale", "校正尺度", T::Field, "来源", P::Bool, false);
        us.strDependKey = QStringLiteral("sourceKind");
        us.lstShowWhen = {QStringLiteral("twoPoints")};
        us.strTip = QStringLiteral("按「当前两点距离 / 参考两点距离」一并校正整体缩放（工作距离变化、镜头畸变）。"
                                   "关掉则只校正平移与旋转，尺度恒为 1");
        v.push_back(us);

        // ---- 现场 / 参考位姿（= 示教结果）----
        // 20260913 ZJH 范围给到 ±1e6：图幅再大也够，又不至于像 1e9 那样把界面 SpinBox 的步进搞得没法用。
        // 这几个不是哨兵参数（它们有真实的物理含义，不存在「不限」这一档），所以 varMin/varMax 按物理范围给即可
        abi::ParamSpec rr = spec("refRow", "参考行", T::Field, "参考位姿", P::Double, 0.0);
        rr.varMin = -1e6; rr.varMax = 1e6; rr.nDecimals = 3; rr.strSuffix = QStringLiteral("px");
        rr.strTip = QStringLiteral("示教：把本节点某一帧输出的 curRow 填到这里");
        v.push_back(rr);
        abi::ParamSpec rc = spec("refCol", "参考列", T::Field, "参考位姿", P::Double, 0.0);
        rc.varMin = -1e6; rc.varMax = 1e6; rc.nDecimals = 3; rc.strSuffix = QStringLiteral("px");
        rc.strTip = QStringLiteral("示教：把本节点某一帧输出的 curCol 填到这里");
        v.push_back(rc);
        abi::ParamSpec ra = spec("refAngle", "参考角", T::Field, "参考位姿", P::Double, 0.0);
        ra.varMin = -180.0; ra.varMax = 180.0; ra.nDecimals = 3; ra.strSuffix = QStringLiteral("°");
        ra.strDependKey = QStringLiteral("sourceKind");
        ra.lstShowWhen = {QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};
        ra.strTip = QStringLiteral("示教：把本节点某一帧输出的 curAngle 填到这里。单点来源不校正旋转，这一项不起作用");
        v.push_back(ra);
        // 20260913 ZJH 两点来源的第二个参考点。缺省 (0,100) 而不是 (0,0)：两点重合时方向与距离都没有定义，
        // 给一个天然非退化的缺省，用户还没填就跑也不会撞进「零向量」那条错误路径
        abi::ParamSpec r2 = spec("refRow2", "参考行（第二点）", T::Field, "参考位姿", P::Double, 0.0);
        r2.varMin = -1e6; r2.varMax = 1e6; r2.nDecimals = 3; r2.strSuffix = QStringLiteral("px");
        r2.strDependKey = QStringLiteral("sourceKind"); r2.lstShowWhen = {QStringLiteral("twoPoints")};
        v.push_back(r2);
        abi::ParamSpec c2 = spec("refCol2", "参考列（第二点）", T::Field, "参考位姿", P::Double, 100.0);
        c2.varMin = -1e6; c2.varMax = 1e6; c2.nDecimals = 3; c2.strSuffix = QStringLiteral("px");
        c2.strDependKey = QStringLiteral("sourceKind"); c2.lstShowWhen = {QStringLiteral("twoPoints")};
        v.push_back(c2);

        // ---- 专家 / 偏移 ----
        // 20260913 ZJH 偏移加在**当前位姿**上（当前图坐标），语义是「把基准原点再往这个方向挪一点」。
        // 不做成「参考系里的偏移」：现场看着当前图调框，所见即所得那一套更好对上
        abi::ParamSpec or_ = spec("offsetRow", "偏移行", T::Expert, "偏移", P::Double, 0.0);
        or_.varMin = -1e6; or_.varMax = 1e6; or_.nDecimals = 3; or_.strSuffix = QStringLiteral("px");
        or_.strTip = QStringLiteral("在当前图坐标里把基准原点再挪一点；示教之后微调用");
        v.push_back(or_);
        abi::ParamSpec oc = spec("offsetCol", "偏移列", T::Expert, "偏移", P::Double, 0.0);
        oc.varMin = -1e6; oc.varMax = 1e6; oc.nDecimals = 3; oc.strSuffix = QStringLiteral("px");
        v.push_back(oc);
        abi::ParamSpec oa = spec("offsetAngle", "偏移角", T::Expert, "偏移", P::Double, 0.0);
        oa.varMin = -180.0; oa.varMax = 180.0; oa.nDecimals = 3; oa.strSuffix = QStringLiteral("°");
        // 20261029 ZJH 全仓审核 A5 第 2 条：偏移角只在校正旋转的来源里进基准（单点来源只跟平移，算子里不加它），
        // 显隐与 refAngle 同一条依赖——单点下藏起来，免得现场以为它起作用
        oa.strDependKey = QStringLiteral("sourceKind");                                         // 20261029 ZJH 依赖基准来源
        oa.lstShowWhen = {QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};           // 20261029 ZJH 点+角度 / 两点才显示
        oa.strTip = QStringLiteral("在当前角上再加这么多度，基准绕当前点多转这个角（两点 + 校正尺度时同样生效）。"
                                   "单点来源不校正旋转，这一项不起作用");                       // 20261029 ZJH 提示写清生效范围
        v.push_back(oa);

        // ---- 判定 ----
        // 20260913 ZJH 两条判定是「来料偏位/偏转超限」的直接抓手：位置修正跟得上不等于来料没问题，
        // 偏太多往往意味着上料机构松动或产品放反。哨兵 1e9 = 不判
        abi::ParamSpec sm = spec("shiftMax", "偏移量上限", T::Judge, "判定", P::Double, 1e9);
        sm.varMin = -1e9; sm.varMax = 1e9; sm.nDecimals = 3; sm.strSuffix = QStringLiteral("px");
        sm.strTip = QStringLiteral("当前位姿相对参考位姿的平移距离上限；超了判 NG（来料偏位）");
        v.push_back(sm);
        abi::ParamSpec rt = spec("rotTol", "旋转量上限", T::Judge, "判定", P::Double, 1e9);
        rt.varMin = -1e9; rt.varMax = 1e9; rt.nDecimals = 3; rt.strSuffix = QStringLiteral("°");
        rt.strTip = QStringLiteral("当前位姿相对参考位姿的旋转量绝对值上限；超了判 NG（来料放反/偏转）");
        v.push_back(rt);
        return v;
    }();
    return s_vecSpecs;
}

bool FixtureParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "Fixture")) return false;
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律，源头是 ParamSet::validate 终审 I4）：
    // 「拒绝」要等于「一个字都没改」，否则界面回显的是一份既没被接受、也不等于用户输入的半成品参数
    const QString strKind = c.value(QStringLiteral("sourceKind")).toString();
    const QString strNodeA = c.value(QStringLiteral("nodeA")).toString();
    const QString strNodeB = c.value(QStringLiteral("nodeB")).toString();
    // 校验 1：位置来源必填。留空时 run() 只能报「上游缺字段：.row」这种看不懂的话，不如在这里说清楚
    if (strNodeA.trimmed().isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "位置来源节点不能为空：填一个输出 row/col 的节点名（找圆、几何运算、形状匹配）");
        return false;
    }
    // 校验 2：点+角度 / 两点 都要有 B 节点
    const bool bNeedB = (strKind == QStringLiteral("pointAngle") || strKind == QStringLiteral("twoPoints"));
    if (bNeedB && strNodeB.trimmed().isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "基准来源为「%1」时必须填角度/第二点来源节点")
                              .arg(abi::toolText(strKind == QStringLiteral("pointAngle") ? QStringLiteral("点 + 角度") : QStringLiteral("两点")));   // 20260930 ZJH P6h：枚举文字按界面语言（Tools 表，i18n: skip）
        return false;
    }
    // 校验 3：两点来源时两个参考点不能重合——重合的话方向与距离都没有定义，
    // 基准的旋转分量会变成 atan2(0,0)、尺度会变成 0/0。这是纯参数问题，必须在参数层拦，
    // 不能留到运行期变成一个说不清原因的 NaN 基准（下游全部跟着 NaN，最难查）
    if (strKind == QStringLiteral("twoPoints")) {
        const double dR1 = c.value(QStringLiteral("refRow")).toDouble(), dC1 = c.value(QStringLiteral("refCol")).toDouble();
        const double dR2 = c.value(QStringLiteral("refRow2")).toDouble(), dC2 = c.value(QStringLiteral("refCol2")).toDouble();
        const double dDist = std::hypot(dR2 - dR1, dC2 - dC1);
        if (dDist < 1e-6) {
            if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "两点来源的两个参考点重合（(%1, %2) 与 (%3, %4)）：方向与距离都没有定义")
                                  .arg(dR1, 0, 'f', 3).arg(dC1, 0, 'f', 3).arg(dR2, 0, 'f', 3).arg(dC2, 0, 'f', 3);
            return false;
        }
    }
    // 校验 4：角度字段名不能为空（只在点+角度下有意义）
    const QString strAngleField = c.value(QStringLiteral("angleField")).toString();
    if (strKind == QStringLiteral("pointAngle") && strAngleField.trimmed().isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "角度字段不能为空：拟合直线填 phi，形状匹配填 angle");
        return false;
    }

    m_strSourceKind = strKind;
    m_strNodeA = strNodeA;
    m_strNodeB = strNodeB;
    m_strAngleField = strAngleField;
    m_dRefRow = c.value(QStringLiteral("refRow")).toDouble();
    m_dRefCol = c.value(QStringLiteral("refCol")).toDouble();
    m_dRefAngleDeg = c.value(QStringLiteral("refAngle")).toDouble();
    m_dRefRow2 = c.value(QStringLiteral("refRow2")).toDouble();
    m_dRefCol2 = c.value(QStringLiteral("refCol2")).toDouble();
    m_bUseScale = c.value(QStringLiteral("useScale")).toBool();
    m_dOffsetRow = c.value(QStringLiteral("offsetRow")).toDouble();
    m_dOffsetCol = c.value(QStringLiteral("offsetCol")).toDouble();
    m_dOffsetAngleDeg = c.value(QStringLiteral("offsetAngle")).toDouble();
    m_dShiftMax = c.value(QStringLiteral("shiftMax")).toDouble();
    m_dRotTolDeg = c.value(QStringLiteral("rotTol")).toDouble();
    return true;
}

void FixtureParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("sourceKind"), m_strSourceKind);
    o.insert(QStringLiteral("nodeA"), m_strNodeA);
    o.insert(QStringLiteral("nodeB"), m_strNodeB);
    o.insert(QStringLiteral("angleField"), m_strAngleField);
    o.insert(QStringLiteral("refRow"), m_dRefRow);
    o.insert(QStringLiteral("refCol"), m_dRefCol);
    o.insert(QStringLiteral("refAngle"), m_dRefAngleDeg);
    o.insert(QStringLiteral("refRow2"), m_dRefRow2);
    o.insert(QStringLiteral("refCol2"), m_dRefCol2);
    o.insert(QStringLiteral("useScale"), m_bUseScale);
    o.insert(QStringLiteral("offsetRow"), m_dOffsetRow);
    o.insert(QStringLiteral("offsetCol"), m_dOffsetCol);
    o.insert(QStringLiteral("offsetAngle"), m_dOffsetAngleDeg);
    o.insert(QStringLiteral("shiftMax"), m_dShiftMax);
    o.insert(QStringLiteral("rotTol"), m_dRotTolDeg);
}

void FixtureParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
