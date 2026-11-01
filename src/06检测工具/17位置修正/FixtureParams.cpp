#include "FixtureParams.h"
#include "ToolText.h"   // 20260930 ZJH P6h：abi::toolText（报错里的枚举文字按界面语言）
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <cmath>           // 20260913 ZJH 两点重合校验用 std::hypot
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

// 20261031 ZJH 参数规格表：界面按它渲染属性，validate 按它钳位与补缺省。只在第一次调用时建一次
const QVector<abi::ParamSpec>& FixtureParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 函数内静态量，首次调用时由下面的 lambda 建好
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 档位与类型的短别名
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按界面显示顺序收集各参数规格
        // ---- 现场 / 来源 ----
        abi::ParamSpec sk = spec("sourceKind", "基准来源", T::Field, "来源", P::Enum, QStringLiteral("point"));
        // 20261031 ZJH 三种来源的显示文字
        sk.lstEnumText = {QStringLiteral("单点（不校正旋转）"), QStringLiteral("点 + 角度"), QStringLiteral("两点")};
        // 20261031 ZJH 取值，与显示文字一一对应
        sk.lstEnumValue = {QStringLiteral("point"), QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};
        // 20261031 ZJH 提示：三种来源各自取什么
        sk.strTip = QStringLiteral("单点=只跟平移；点+角度=位置取 A、角度取 B 的角度字段；两点=位置取 A、角度由 A→B 连线定（可再校正尺度）。"
                                   "找圆的圆心、几何运算的交点都直接当「点」用——它们输出的就是 row/col");
        v.push_back(sk);  // 20261031 ZJH 基准来源入表
        // 20261031 ZJH 位置来源节点（现场档），缺省空；20261101 ZJH 空着参数照收，run() 报配置错
        abi::ParamSpec na = spec("nodeA", "位置来源节点", T::Field, "来源", P::Text, QString());
        // 20261031 ZJH 提示：取它的 row/col
        na.strTip = QStringLiteral("取它的 row/col 当基准点。找圆、几何运算（交点）、形状匹配都输出这两个字段");
        v.push_back(na);  // 20261031 ZJH 位置来源入表
        // 20261031 ZJH 角度或第二点来源节点（现场档），缺省空
        abi::ParamSpec nb = spec("nodeB", "角度/第二点来源节点", T::Field, "来源", P::Text, QString());
        nb.strDependKey = QStringLiteral("sourceKind");  // 20261031 ZJH 显隐依赖基准来源
        nb.lstShowWhen = {QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};  // 20261031 ZJH 点 + 角度、两点时才显示
        // 20261031 ZJH 提示：两种来源下各取它的什么
        nb.strTip = QStringLiteral("点+角度：取它的角度字段；两点：取它的 row/col 当第二个点");
        v.push_back(nb);  // 20261031 ZJH 角度/第二点来源入表
        // 20261031 ZJH 角度字段（专家档），缺省 phi
        abi::ParamSpec af = spec("angleField", "角度字段", T::Expert, "来源", P::Text, QStringLiteral("phi"));
        af.strDependKey = QStringLiteral("sourceKind");  // 20261031 ZJH 显隐依赖基准来源
        af.lstShowWhen = {QStringLiteral("pointAngle")};  // 20261031 ZJH 只在点 + 角度时显示
        // 20261031 ZJH 提示：字段名与单位
        af.strTip = QStringLiteral("B 节点上取角度的字段名，单位**度**：拟合直线是 phi，形状匹配是 angle");
        v.push_back(af);  // 20261031 ZJH 角度字段入表
        abi::ParamSpec us = spec("useScale", "校正尺度", T::Field, "来源", P::Bool, false);  // 20261031 ZJH 校正尺度（现场档），缺省关
        us.strDependKey = QStringLiteral("sourceKind");  // 20261031 ZJH 显隐依赖基准来源
        us.lstShowWhen = {QStringLiteral("twoPoints")};  // 20261031 ZJH 只在两点来源时显示
        // 20261031 ZJH 提示：尺度怎么算、关掉时怎样
        us.strTip = QStringLiteral("按「当前两点距离 / 参考两点距离」一并校正整体缩放（工作距离变化、镜头畸变）。"
                                   "关掉则只校正平移与旋转，尺度恒为 1");
        v.push_back(us);  // 20261031 ZJH 校正尺度入表

        // ---- 现场 / 参考位姿（= 示教结果）----
        // 20260913 ZJH 范围给到 ±1e6：图幅再大也够，又不至于像 1e9 那样把界面 SpinBox 的步进搞得没法用。
        // 这几个不是哨兵参数（它们有真实的物理含义，不存在「不限」这一档），所以 varMin/varMax 按物理范围给即可
        abi::ParamSpec rr = spec("refRow", "参考行", T::Field, "参考位姿", P::Double, 0.0);
        rr.varMin = -1e6; rr.varMax = 1e6; rr.nDecimals = 3; rr.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，三位小数
        rr.strTip = QStringLiteral("示教：把本节点某一帧输出的 curRow 填到这里");  // 20261031 ZJH 提示：示教从哪儿抄
        v.push_back(rr);  // 20261031 ZJH 参考行入表
        abi::ParamSpec rc = spec("refCol", "参考列", T::Field, "参考位姿", P::Double, 0.0);               // 20261031 ZJH 参考列（现场档），缺省 0
        rc.varMin = -1e6; rc.varMax = 1e6; rc.nDecimals = 3; rc.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，三位小数
        rc.strTip = QStringLiteral("示教：把本节点某一帧输出的 curCol 填到这里");  // 20261031 ZJH 提示：示教从哪儿抄
        v.push_back(rc);  // 20261031 ZJH 参考列入表
        abi::ParamSpec ra = spec("refAngle", "参考角", T::Field, "参考位姿", P::Double, 0.0);             // 20261031 ZJH 参考角（现场档），缺省 0 度
        ra.varMin = -180.0; ra.varMax = 180.0; ra.nDecimals = 3; ra.strSuffix = QStringLiteral("°");  // 20261031 ZJH 量程 ±180 度，三位小数
        ra.strDependKey = QStringLiteral("sourceKind");  // 20261031 ZJH 显隐依赖基准来源
        ra.lstShowWhen = {QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};                 // 20261031 ZJH 点 + 角度、两点时才显示
        // 20261031 ZJH 提示：示教从哪儿抄，单点下不起作用
        ra.strTip = QStringLiteral("示教：把本节点某一帧输出的 curAngle 填到这里。单点来源不校正旋转，这一项不起作用");
        v.push_back(ra);  // 20261031 ZJH 参考角入表
        // 20260913 ZJH 两点来源的第二个参考点。缺省 (0,100) 而不是 (0,0)：两点重合时方向与距离都没有定义，
        // 给一个天然非退化的缺省，用户还没填就跑也不会撞进「零向量」那条错误路径
        abi::ParamSpec r2 = spec("refRow2", "参考行（第二点）", T::Field, "参考位姿", P::Double, 0.0);
        r2.varMin = -1e6; r2.varMax = 1e6; r2.nDecimals = 3; r2.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，三位小数
        // 20261031 ZJH 只在两点来源时显示
        r2.strDependKey = QStringLiteral("sourceKind"); r2.lstShowWhen = {QStringLiteral("twoPoints")};
        v.push_back(r2);  // 20261031 ZJH 第二参考点行入表
        // 20261031 ZJH 第二参考点列（现场档），缺省 100
        abi::ParamSpec c2 = spec("refCol2", "参考列（第二点）", T::Field, "参考位姿", P::Double, 100.0);
        c2.varMin = -1e6; c2.varMax = 1e6; c2.nDecimals = 3; c2.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，三位小数
        // 20261031 ZJH 只在两点来源时显示
        c2.strDependKey = QStringLiteral("sourceKind"); c2.lstShowWhen = {QStringLiteral("twoPoints")};
        v.push_back(c2);  // 20261031 ZJH 第二参考点列入表
        // 20261101 ZJH 用户 11-01「位置修正根本没法用」：参考位姿缺省 (0, 0)，没示教时基准把 (0, 0) 搬到当前点发出去，下游 ROI 整体甩飞、
        // 全报「量不到边」。这一键记「参考位姿已设」：由界面「把这一帧设为基准」按钮连同 refRow / refCol / refAngle（两点时连第二点）一起写，
        // 不是给人手填的，所以放隐藏档（键在、值在、算子照读，属性表不渲染）。没设时本节点不发基准、报配置错（FixtureTool::run）
        abi::ParamSpec tg = spec("refTaught", "参考位姿已设", T::Hidden, "参考位姿", P::Bool, false);
        // 20261101 ZJH 提示：谁来写、老方案怎么算
        tg.strTip = QStringLiteral("由「把这一帧设为基准」按钮写，不手填。老方案没有这个键时，参考位姿有一项不为缺省就算已设");
        v.push_back(tg);  // 20261101 ZJH 已设标记入表

        // ---- 专家 / 偏移 ----
        // 20260913 ZJH 偏移加在**当前位姿**上（当前图坐标），语义是「把基准原点再往这个方向挪一点」。
        // 不做成「参考系里的偏移」：现场看着当前图调框，所见即所得那一套更好对上
        abi::ParamSpec or_ = spec("offsetRow", "偏移行", T::Expert, "偏移", P::Double, 0.0);
        or_.varMin = -1e6; or_.varMax = 1e6; or_.nDecimals = 3; or_.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程 ±1e6 px，三位小数
        or_.strTip = QStringLiteral("在当前图坐标里把基准原点再挪一点；示教之后微调用");  // 20261031 ZJH 提示：示教之后微调用
        v.push_back(or_);  // 20261031 ZJH 偏移行入表
        abi::ParamSpec oc = spec("offsetCol", "偏移列", T::Expert, "偏移", P::Double, 0.0);                 // 20261031 ZJH 偏移列（专家档），缺省 0
        oc.varMin = -1e6; oc.varMax = 1e6; oc.nDecimals = 3; oc.strSuffix = QStringLiteral("px");      // 20261031 ZJH 量程 ±1e6 px，三位小数
        v.push_back(oc);   // 20261031 ZJH 偏移列入表
        abi::ParamSpec oa = spec("offsetAngle", "偏移角", T::Expert, "偏移", P::Double, 0.0);               // 20261031 ZJH 偏移角（专家档），缺省 0 度
        oa.varMin = -180.0; oa.varMax = 180.0; oa.nDecimals = 3; oa.strSuffix = QStringLiteral("°");   // 20261031 ZJH 量程 ±180 度，三位小数
        // 20261029 ZJH 全仓审核 A5 第 2 条：偏移角只在校正旋转的来源里进基准（单点来源只跟平移，算子里不加它），
        // 显隐与 refAngle 同一条依赖——单点下藏起来，免得现场以为它起作用
        oa.strDependKey = QStringLiteral("sourceKind");                                         // 20261029 ZJH 依赖基准来源
        oa.lstShowWhen = {QStringLiteral("pointAngle"), QStringLiteral("twoPoints")};           // 20261029 ZJH 点+角度 / 两点才显示
        // 20261031 ZJH 偏移角的提示：它绕谁转、哪些来源里生效
        oa.strTip = QStringLiteral("在当前角上再加这么多度，基准绕当前点多转这个角（两点 + 校正尺度时同样生效）。"
                                   "单点来源不校正旋转，这一项不起作用");                       // 20261029 ZJH 提示写清生效范围
        v.push_back(oa);  // 20261031 ZJH 偏移角入表

        // ---- 判定 ----
        // 20260913 ZJH 两条判定是「来料偏位/偏转超限」的直接抓手：位置修正跟得上不等于来料没问题，
        // 偏太多往往意味着上料机构松动或产品放反。哨兵 1e9 = 不判
        abi::ParamSpec sm = spec("shiftMax", "偏移量上限", T::Judge, "判定", P::Double, 1e9);
        sm.varMin = -1e9; sm.varMax = 1e9; sm.nDecimals = 3; sm.strSuffix = QStringLiteral("px");  // 20261031 ZJH 量程同哨兵 ±1e9，三位小数
        sm.strTip = QStringLiteral("当前位姿相对参考位姿的平移距离上限；超了判 NG（来料偏位）");  // 20261031 ZJH 提示：超了判来料偏位
        v.push_back(sm);  // 20261031 ZJH 偏移量上限入表
        abi::ParamSpec rt = spec("rotTol", "旋转量上限", T::Judge, "判定", P::Double, 1e9);               // 20261031 ZJH 旋转量上限（判定档），缺省 1e9 = 不判
        rt.varMin = -1e9; rt.varMax = 1e9; rt.nDecimals = 3; rt.strSuffix = QStringLiteral("°");   // 20261031 ZJH 量程同哨兵 ±1e9，三位小数
        // 20261031 ZJH 提示：按旋转量绝对值判
        rt.strTip = QStringLiteral("当前位姿相对参考位姿的旋转量绝对值上限；超了判 NG（来料放反/偏转）");
        v.push_back(rt);  // 20261031 ZJH 旋转量上限入表
        return v;         // 20261031 ZJH 交回建好的规格表
    }();
    return s_vecSpecs;    // 20261031 ZJH 交回静态规格表
}

// 20261031 ZJH 校验参数并写进成员：钳位补缺省之后做跨键校验（20261101 ZJH 原第 1 条挪到 run()，现剩三条），任一条不过就拒绝且一个字都不改
bool FixtureParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，validate 会就地钳位与补缺省
    if (!validateParams(specs(), c, pErr, "Fixture")) return false;  // 20261031 ZJH 单键校验不过就拒绝（原因已写进 pErr）
    // 20260913 ZJH 跨键校验一律在写成员**之前**（全仓库同一条纪律，源头是 ParamSet::validate 终审 I4）：
    // 「拒绝」要等于「一个字都没改」，否则界面回显的是一份既没被接受、也不等于用户输入的半成品参数
    const QString strKind = c.value(QStringLiteral("sourceKind")).toString();
    const QString strNodeA = c.value(QStringLiteral("nodeA")).toString();  // 20261031 ZJH 位置来源节点名
    const QString strNodeB = c.value(QStringLiteral("nodeB")).toString();  // 20261031 ZJH 角度/第二点来源节点名
    // 20261101 ZJH 原校验 1「位置来源必填」挪到 run()：在这里拒收会让 FlowEngine::instantiate 整份失败——整个工位起不来、试跑一帧都不出，
    // 而新插进流程的位置修正恰恰就是 nodeA 空的状态（用户 11-01 现场）。现在参数照收，run() 报配置错并说清去哪儿选（FixtureTool.cpp）
    // 校验 2：点+角度 / 两点 都要有 B 节点
    const bool bNeedB = (strKind == QStringLiteral("pointAngle") || strKind == QStringLiteral("twoPoints"));
    // 20261031 ZJH 需要 B 节点却没填
    if (bNeedB && strNodeB.trimmed().isEmpty()) {
        // 20261031 ZJH 拒绝原因：点名当前选的来源（按界面语言）
        if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "基准来源为「%1」时必须填角度/第二点来源节点")
                              .arg(abi::toolText(strKind == QStringLiteral("pointAngle") ? QStringLiteral("点 + 角度") : QStringLiteral("两点")));   // 20260930 ZJH P6h：枚举文字按界面语言（Tools 表，i18n: skip）
        return false;  // 20261031 ZJH 拒绝，成员一个字都没改
    }
    // 校验 3：两点来源时两个参考点不能重合——重合的话方向与距离都没有定义，
    // 基准的旋转分量会变成 atan2(0,0)、尺度会变成 0/0。这是纯参数问题，必须在参数层拦，
    // 不能留到运行期变成一个说不清原因的 NaN 基准（下游全部跟着 NaN，最难查）
    if (strKind == QStringLiteral("twoPoints")) {
        // 20261031 ZJH 第一个参考点
        const double dR1 = c.value(QStringLiteral("refRow")).toDouble(), dC1 = c.value(QStringLiteral("refCol")).toDouble();
        // 20261031 ZJH 第二个参考点
        const double dR2 = c.value(QStringLiteral("refRow2")).toDouble(), dC2 = c.value(QStringLiteral("refCol2")).toDouble();
        const double dDist = std::hypot(dR2 - dR1, dC2 - dC1);  // 20261031 ZJH 两个参考点的距离
        // 20261031 ZJH 近乎重合：拒绝
        if (dDist < 1e-6) {
            // 20261031 ZJH 拒绝原因：点名两个点的坐标
            if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "两点来源的两个参考点重合（(%1, %2) 与 (%3, %4)）：方向与距离都没有定义")
                                  .arg(dR1, 0, 'f', 3).arg(dC1, 0, 'f', 3).arg(dR2, 0, 'f', 3).arg(dC2, 0, 'f', 3);
            return false;  // 20261031 ZJH 拒绝，成员一个字都没改
        }
    }
    // 校验 4：角度字段名不能为空（只在点+角度下有意义）
    const QString strAngleField = c.value(QStringLiteral("angleField")).toString();
    // 20261031 ZJH 点 + 角度来源下角度字段为空：拒绝
    if (strKind == QStringLiteral("pointAngle") && strAngleField.trimmed().isEmpty()) {
        // 20261031 ZJH 拒绝原因：说清该填什么
        if (pErr) *pErr = QCoreApplication::translate("FixtureParams", "角度字段不能为空：拟合直线填 phi，形状匹配填 angle");
        return false;  // 20261031 ZJH 拒绝，成员一个字都没改
    }

    m_strSourceKind = strKind;  // 20261031 ZJH 校验都过了，开始写成员：基准来源
    m_strNodeA = strNodeA;      // 20261031 ZJH 位置来源节点
    m_strNodeB = strNodeB;      // 20261031 ZJH 角度/第二点来源节点
    m_strAngleField = strAngleField;  // 20261031 ZJH 角度字段名
    m_dRefRow = c.value(QStringLiteral("refRow")).toDouble();  // 20261031 ZJH 参考行
    m_dRefCol = c.value(QStringLiteral("refCol")).toDouble();  // 20261031 ZJH 参考列
    m_dRefAngleDeg = c.value(QStringLiteral("refAngle")).toDouble();  // 20261031 ZJH 参考角（度）
    m_dRefRow2 = c.value(QStringLiteral("refRow2")).toDouble();       // 20261031 ZJH 第二参考点行
    m_dRefCol2 = c.value(QStringLiteral("refCol2")).toDouble();       // 20261031 ZJH 第二参考点列
    m_bUseScale = c.value(QStringLiteral("useScale")).toBool();       // 20261031 ZJH 是否校正尺度
    m_dOffsetRow = c.value(QStringLiteral("offsetRow")).toDouble();   // 20261031 ZJH 偏移行
    m_dOffsetCol = c.value(QStringLiteral("offsetCol")).toDouble();   // 20261031 ZJH 偏移列
    m_dOffsetAngleDeg = c.value(QStringLiteral("offsetAngle")).toDouble();  // 20261031 ZJH 偏移角（度）
    m_dShiftMax = c.value(QStringLiteral("shiftMax")).toDouble();           // 20261031 ZJH 偏移量上限
    m_dRotTolDeg = c.value(QStringLiteral("rotTol")).toDouble();            // 20261031 ZJH 旋转量上限
    // 20261101 ZJH 参考位姿已设：标记为真，或（老方案兼容）参考值有一项不是缺省。
    // 为什么不按「方案里有没有这个键」判：FlowEngine::instantiate / applyParams 在调 applyParams 之前先 ParamSet::validate，
    // 缺键已经被补成缺省「假」，到这里分不出「老方案没这个键」与「新方案写了假」。所以退一步：标记 OR 参考值非缺省——
    // 老方案（没这个键、参考值手抄过）照旧算已设；新插进来的位置修正参考值全是缺省，算未设。
    // 代价：标记写了假、参考值却非缺省时也算已设——将来做「清除基准」要连参考值一起清回缺省
    const bool bRefMoved = m_dRefRow != 0.0 || m_dRefCol != 0.0 || m_dRefAngleDeg != 0.0;   // 20261101 ZJH 第一点或参考角动过（缺省全是 0）
    // 20261101 ZJH 两点来源再看第二点：它的缺省是 (0, 100)（不是 0，见 refCol2 的规格），按「不等于缺省」判
    const bool bRef2Moved = strKind == QStringLiteral("twoPoints") && (m_dRefRow2 != 0.0 || m_dRefCol2 != 100.0);
    m_bRefTaught = c.value(QStringLiteral("refTaught")).toBool() || bRefMoved || bRef2Moved;   // 20261101 ZJH 三者任一成立就算已设
    return true;  // 20261031 ZJH 全部写进成员，接受
}

// 20261031 ZJH 参数写进方案 JSON：键与规格表一一对应，漏一个就会存盘再开退回缺省
void FixtureParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("sourceKind"), m_strSourceKind);  // 20261031 ZJH 基准来源
    o.insert(QStringLiteral("nodeA"), m_strNodeA);            // 20261031 ZJH 位置来源节点
    o.insert(QStringLiteral("nodeB"), m_strNodeB);            // 20261031 ZJH 角度/第二点来源节点
    o.insert(QStringLiteral("angleField"), m_strAngleField);  // 20261031 ZJH 角度字段名
    o.insert(QStringLiteral("refRow"), m_dRefRow);            // 20261031 ZJH 参考行
    o.insert(QStringLiteral("refCol"), m_dRefCol);            // 20261031 ZJH 参考列
    o.insert(QStringLiteral("refAngle"), m_dRefAngleDeg);     // 20261031 ZJH 参考角（度）
    o.insert(QStringLiteral("refRow2"), m_dRefRow2);          // 20261031 ZJH 第二参考点行
    o.insert(QStringLiteral("refCol2"), m_dRefCol2);          // 20261031 ZJH 第二参考点列
    o.insert(QStringLiteral("useScale"), m_bUseScale);        // 20261031 ZJH 是否校正尺度
    o.insert(QStringLiteral("offsetRow"), m_dOffsetRow);      // 20261031 ZJH 偏移行
    o.insert(QStringLiteral("offsetCol"), m_dOffsetCol);      // 20261031 ZJH 偏移列
    o.insert(QStringLiteral("offsetAngle"), m_dOffsetAngleDeg);  // 20261031 ZJH 偏移角（度）
    o.insert(QStringLiteral("shiftMax"), m_dShiftMax);           // 20261031 ZJH 偏移量上限
    o.insert(QStringLiteral("rotTol"), m_dRotTolDeg);            // 20261031 ZJH 旋转量上限
    o.insert(QStringLiteral("refTaught"), m_bRefTaught);         // 20261101 ZJH 参考位姿已设（写判定后的值：老方案存一次就成了显式已设，往返稳定）
}

// 20261031 ZJH 从方案 JSON 装回：转成参数集走 fromSet，被拒时成员保持原样（原因丢弃）
void FixtureParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
