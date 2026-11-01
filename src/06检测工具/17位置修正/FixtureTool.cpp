#include "FixtureTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

constexpr double kPi = 3.14159265358979323846;   // MSVC 默认不给 M_PI
constexpr double kRadToDeg = 180.0 / kPi;        // 20261031 ZJH 弧度换度
constexpr double kDegToRad = kPi / 180.0;        // 20261031 ZJH 度换弧度

// ============================================================================
// 20260913 ZJH 坐标口径——**本文件最要紧的一件事**，写在最前面。
//
// HALCON 对同一个 hom_mat_2d 有两套坐标口径（abi/BaseTransform.h 有完整说明）：
//   · point_2d 口径：直接把矩阵套到坐标上，原点在左上像素的**中心**；
//     `vector_angle_to_rigid` / `vector_to_similarity` 这类**从坐标构造矩阵**的算子用的就是它
//     ——它们解的方程是「A·P + t = Q」，P/Q 就是喂进去的那两个数。
//   · 像素口径：先把坐标从「原点在左上像素中心」挪到「原点在左上像素左上角」（各 +0.5），
//     套完矩阵再挪回来。变换图元的算子（affine_trans_contour_xld / _region / _image）走这一套，
//     **下游算子消费 base 时用的 abi::transformBasePoint 也走这一套**。
//
// 两者只在矩阵的线性部分不是单位阵时才分家：设线性部分为 A、平移为 t，
//   point_2d：Q = A·P + t
//   像素：    Q = A·(P + h) + t − h，其中 h = (0.5, 0.5)
// 两者相差 (A − I)·h。纯平移时 A = I，差为零，所以「只平移」的基准怎么建都对；一旦带旋转就分家，
// 180° 时整整差 1 px（T2 P1 修的就是这个，判据见 src/tests/TestBaseTransform.cpp）。
//
// 所以本节点**必须把喂给构造算子的坐标先 +0.5**：让原语解出的矩阵满足 A·(P+h) + t = Q+h，
// 于是下游按像素口径应用时得到 A·(P+h) + t − h = Q，正好落在量到的那个点上。
// 角度不受影响（±0.5 的平移只动平移分量，不动线性部分），所以只挪坐标、不动角度。
// 这条由 TestFixture.cpp 的第一条判据直接钉住：transformBasePoint(base, 参考点) 必须精确等于当前点。
constexpr double kPixelShift = 0.5;

// 20260913 ZJH 位姿：一个点 + 一个方向角（度）+ 一个尺度。参考位姿来自参数（示教结果），
// 当前位姿每帧从上游算。两者配成一对就唯一确定了基准
struct Pose {
    double dRow = 0.0, dCol = 0.0, dAngleDeg = 0.0, dScale = 1.0;  // 20261031 ZJH 行、列、方向角（度）、尺度，缺省原点、0 度、1 倍
};

// 20260928 ZJH ⑤a：读上游数值字段的 readNumber 挪进 ToolHelpers.h（与像素转物理、几何运算三份合一），多了「多值」一档

// 20260913 ZJH 由两点定方向角（度），与拟合直线 FitLineTool 的公式**逐字同源**：
// 行向下为正，所以行差取负号再 atan2。两处必须一致——现场常见的拼法是「拟合直线给角度」与
// 「两点连线给角度」混用（比如一条边用拟合、另一处用两个孔），两套约定不同的话示教值就不能互换
double angleOfTwoPointsDeg(double dR1, double dC1, double dR2, double dC2) {
    return std::atan2(-(dR2 - dR1), dC2 - dC1) * kRadToDeg;  // 20261031 ZJH 行差取负再 atan2（行向下为正），弧度换成度
}

// 20260913 ZJH 把角度差折到 (−180, 180]。基准的旋转量是循环量，直接相减会在 ±180 附近跳变：
// 参考 179°、当前 −179° 的真实旋转量是 2°，不是 358°。判定用的是它的绝对值，折错了会把
// 一件完全正常的来料判成「转了 358 度」
double normalizeDeltaDeg(double dDeg) {
    double d = std::fmod(dDeg + 180.0, 360.0);  // 20261031 ZJH 平移半圈后对 360 取余
    if (d < 0.0) d += 360.0;                    // 20261031 ZJH 取余为负时补一圈
    return d - 180.0;  // 20261031 ZJH 减回半圈，落在正负 180 之间
}

// 20260913 ZJH 位姿处的十字 + 方向短线。方向线只在真的校正旋转时画（单点来源画了会误导——
// 那条线指的方向并不参与任何计算）
QVector<abi::OverlayItem> poseOverlay(const Pose& pose, bool bWithAngle, abi::OverlayColor color) {
    constexpr double dHalf = 10.0;  // 20261031 ZJH 十字的半臂长（px）
    constexpr double dArm = 26.0;   // 20261031 ZJH 方向线长（px）
    QVector<abi::OverlayItem> vec;  // 20261031 ZJH 交回的叠加项
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color;  // 20261031 ZJH 十字的横线，颜色由调用方给
    h.pts = {QPointF(pose.dCol - dHalf, pose.dRow), QPointF(pose.dCol + dHalf, pose.dRow)};  // 20261031 ZJH 沿列方向左右各一个半臂长
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color;                // 20261031 ZJH 十字的竖线
    v.pts = {QPointF(pose.dCol, pose.dRow - dHalf), QPointF(pose.dCol, pose.dRow + dHalf)};  // 20261031 ZJH 沿行方向上下各一个半臂长
    vec.push_back(h);  // 20261031 ZJH 横线收进
    vec.push_back(v);  // 20261031 ZJH 竖线收进
    // 20261031 ZJH 校正旋转的来源才画方向线
    if (bWithAngle) {
        // 与 angleOfTwoPointsDeg 同一套约定：列方向 +cos、行方向 −sin
        const double dRad = pose.dAngleDeg * kDegToRad;
        abi::OverlayItem a; a.kind = abi::OverlayKind::Polyline; a.color = color;  // 20261031 ZJH 方向短线
        // 20261031 ZJH 从位姿点出发，沿方向角伸出一个线长
        a.pts = {QPointF(pose.dCol, pose.dRow),
                 QPointF(pose.dCol + dArm * std::cos(dRad), pose.dRow - dArm * std::sin(dRad))};
        vec.push_back(a);  // 20261031 ZJH 方向线收进
    }
    return vec;            // 20261031 ZJH 交回十字（与方向线）
}

// 20261031 ZJH 位姿四个分量是否都是有限数（NaN 或无穷说明上游没量到）
bool finitePose(const Pose& p) {
    // 20261031 ZJH 四个分量都有限才算可用
    return std::isfinite(p.dRow) && std::isfinite(p.dCol) && std::isfinite(p.dAngleDeg) && std::isfinite(p.dScale);
}

}   // namespace

// 20261031 ZJH 声明本节点的输出字段（界面与下游按它列字段）
QVector<abi::FieldDesc> FixtureTool::outputFields() const {
    // 20260913 ZJH base 与形状匹配同名同义：下游八个带 ROI 的算子都按 kFieldBase 这个键去结果表里找。
    // cur* 三项既是诊断读数，也是**示教的来源**——用户把它们抄进 refRow/refCol/refAngle 就完成示教
    return {field(abi::kFieldBase, "基准坐标系", QMetaType::UnknownType),
            field("curRow", "当前行", QMetaType::Double, "px"), field("curCol", "当前列", QMetaType::Double, "px"),
            field("curAngle", "当前角", QMetaType::Double, "°"), field("curScale", "当前尺度", QMetaType::Double),
            // 20261101 ZJH 两点来源的第二个当前点（含偏移，与 curRow / curCol 同一口径）：「把这一帧设为基准」按钮抄进 refRow2 / refCol2；其余来源为 NaN
            field("curRow2", "当前行（第二点）", QMetaType::Double, "px"), field("curCol2", "当前列（第二点）", QMetaType::Double, "px"),
            field("shift", "偏移量", QMetaType::Double, "px"), field("rotation", "旋转量", QMetaType::Double, "°"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 跑一帧：读上游拼当前位姿、取参考位姿、加偏移，建基准矩阵并判偏移量与旋转量，最后发布基准与读数
abi::ToolStatus FixtureTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」用的 NaN
    // 20260913 ZJH 在场性：每轮开头先把全部输出写成「没算出来」的样子，再让分支去覆盖。
    // 不先写的话，上一帧的位姿会一直挂在结果表里被下游当成本帧的——基准这种全局量串帧尤其致命，
    // 因为下游每一个 ROI 都会跟着错，而各自的读数看上去都「像那么回事」
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 八个读数先置 NaN（20261101 ZJH 加了两点来源的第二个当前点）
    for (const char* szKey : {"curRow", "curCol", "curAngle", "curScale", "curRow2", "curCol2", "shift", "rotation"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20260913 ZJH **不发 base** 是失败路径的正确做法，不是疏漏：反过来若发一个含 NaN 的矩阵，下游每个 ROI 的中心都会变成 NaN，
    // HALCON 那边报出来的是一串与真实原因（上游没量到）毫无关系的错误码。
    // 20261101 ZJH 不发之后下游怎样：引擎记下「这条基准链在本节点断了」，跟随基准的下游这一轮不量、按失败报
    // 「上游「本节点」没出位置基准：<本节点的原因>」（FlowEngine.cpp 的基准缺口）。原来下游拿到单位阵在参考位置照量，报「量不到边」，看不出真原因

    const QString strKind = m_params.sourceKind();
    const bool bWithAngle = (strKind != QStringLiteral("point"));  // 20261031 ZJH 单点之外的两种来源都校正旋转
    const bool bTwoPoints = (strKind == QStringLiteral("twoPoints"));  // 20261031 ZJH 是否两点来源

    // ---- 0. 20261101 ZJH 还没选位置来源：配置错（原在 fromSet 拒收，那会让整条流程实例化失败、工位起不来）----
    if (m_params.nodeA().trimmed().isEmpty()) {
        // 20261101 ZJH 说清去哪儿选、选什么（现场看得懂；原来是「上游缺字段：.row」）
        ctx.strError = QCoreApplication::translate("FixtureTool", "还没选位置来源：在工具面板的「位置来源」里选上游的匹配 / 找圆等工具");
        return abi::ToolStatus::ConfigError;  // 20261101 ZJH 配置错，不发基准
    }
    // ---- 0b. 20261101 ZJH F2 小尾巴：点 + 角度 / 两点来源还没选 B——同 nodeA，原在 fromSet 拒收（整条流程起不来），现在这里报配置错 ----
    if (bWithAngle && m_params.nodeB().trimmed().isEmpty()) {
        // 20261101 ZJH 两种来源缺的东西不一样：点 + 角度缺角度、两点缺第二个点；都说清去哪儿选、选什么
        ctx.strError = bTwoPoints
            ? QCoreApplication::translate("FixtureTool", "还没选第二点来源：在工具面板的「角度来源 / 第二点来源」里选上游的找圆 / 匹配等工具")
            : QCoreApplication::translate("FixtureTool", "还没选角度来源：在工具面板的「角度来源 / 第二点来源」里选上游的匹配 / 拟合直线等工具");
        return abi::ToolStatus::ConfigError;  // 20261101 ZJH 配置错，不发基准
    }

    // ---- 1. 读上游，拼出当前位姿 ----
    Pose cur;
    // 20261031 ZJH 读 A 节点的行，读不到按坏输入返回（原因已写进 strError）
    if (!readNumber(table, m_params.nodeA(), QStringLiteral("row"), &cur.dRow, &ctx.strError)) return abi::ToolStatus::BadInput;
    // 20261031 ZJH 读 A 节点的列，同上
    if (!readNumber(table, m_params.nodeA(), QStringLiteral("col"), &cur.dCol, &ctx.strError)) return abi::ToolStatus::BadInput;
    double dCurRow2 = dNaN, dCurCol2 = dNaN;   // 两点来源的第二个当前点，叠加与尺度都要用
    // 20261031 ZJH 点 + 角度：角度取 B 节点的角度字段
    if (strKind == QStringLiteral("pointAngle")) {
        // 20261031 ZJH 读不到按坏输入返回
        if (!readNumber(table, m_params.nodeB(), m_params.angleField(), &cur.dAngleDeg, &ctx.strError)) return abi::ToolStatus::BadInput;
    } else if (bTwoPoints) {                   // 20261031 ZJH 两点：读第二个点，角度由连线定
        // 20261031 ZJH 读 B 节点的行
        if (!readNumber(table, m_params.nodeB(), QStringLiteral("row"), &dCurRow2, &ctx.strError)) return abi::ToolStatus::BadInput;
        // 20261031 ZJH 读 B 节点的列
        if (!readNumber(table, m_params.nodeB(), QStringLiteral("col"), &dCurCol2, &ctx.strError)) return abi::ToolStatus::BadInput;
        cur.dAngleDeg = angleOfTwoPointsDeg(cur.dRow, cur.dCol, dCurRow2, dCurCol2);  // 20261031 ZJH 当前角由 A→B 连线定
    }

    // ---- 2. 参考位姿（示教结果）与尺度 ----
    Pose ref;
    ref.dRow = m_params.refRow();  // 20261031 ZJH 参考行（示教值）
    ref.dCol = m_params.refCol();  // 20261031 ZJH 参考列（示教值）
    // 20261029 ZJH 全仓审核 A5 第 2 条：单点来源「只跟平移」，参考角强制为 0——refAngle 在单点下被隐藏但值还留着
    // （先按点+角度示教过再切回单点），原先照样进 VectorAngleToRigid，基准带着一个看不见的旋转发出去
    if (bTwoPoints) {
        // 20261029 ZJH 两点：参考角由两个参考点的连线定
        ref.dAngleDeg = angleOfTwoPointsDeg(ref.dRow, ref.dCol, m_params.refRow2(), m_params.refCol2());
    } else if (bWithAngle) {  // 20261031 ZJH 点 + 角度
        // 20261029 ZJH 点+角度：参考角就是示教值
        ref.dAngleDeg = m_params.refAngleDeg();
    } else {  // 20261031 ZJH 单点
        // 20261029 ZJH 单点：不校正旋转，参考角恒 0（与当前角恒 0 配对，基准的旋转分量为 0）
        ref.dAngleDeg = 0.0;
    }
    // 20261031 ZJH 两点且校正尺度：尺度按两点距离之比
    if (bTwoPoints && m_params.useScale()) {
        // 20260913 ZJH 尺度 = 当前两点距离 / 参考两点距离。参考距离为零已在参数层拒绝（fromSet 校验 3），
        // 所以这里除法安全；当前两点重合（上游两个孔量到同一处）则是**业务异常**，
        // 交给下面的有限性检查按业务 NG 处理，不在这里抛
        const double dRefDist = std::hypot(m_params.refRow2() - ref.dRow, m_params.refCol2() - ref.dCol);
        const double dCurDist = std::hypot(dCurRow2 - cur.dRow, dCurCol2 - cur.dCol);  // 20261031 ZJH 当前两点距离
        cur.dScale = dCurDist / dRefDist;              // 20261031 ZJH 尺度 = 当前距离 / 参考距离
        if (!(cur.dScale > 1e-9)) cur.dScale = dNaN;   // 当前两点重合/负零：不是一个可用的尺度
    }

    // ---- 3. 偏移加在**当前位姿**上（当前图坐标，所见即所得）----
    cur.dRow += m_params.offsetRow();
    cur.dCol += m_params.offsetCol();  // 20261031 ZJH 列也加偏移
    // 20261029 ZJH 全仓审核 A5 第 2 条：偏移角只在真校正旋转的来源里生效。单点来源当前角恒 0，加上偏移角
    // 就等于让基准绕当前点转 offsetAngle——与「只跟平移」矛盾，且单点不出旋转量检查项、不画方向线，现场看不出来
    if (bWithAngle) cur.dAngleDeg += m_params.offsetAngleDeg();
    // 20261101 ZJH 两点来源的第二个当前点也加偏移——与下面喂给 vector_to_similarity 的第二对点同一口径，按钮抄进 refRow2 / refCol2 才配得上
    const double dCurRow2Out = bTwoPoints ? dCurRow2 + m_params.offsetRow() : dNaN;
    const double dCurCol2Out = bTwoPoints ? dCurCol2 + m_params.offsetCol() : dNaN;  // 20261101 ZJH 第二个当前点的列（含偏移），其余来源 NaN

    // ---- 3b. 20261101 ZJH 还没设基准（用户 11-01：基准只用按钮设，不自动设）----
    // 照算当前位姿并写 cur* 与叠加——界面「把这一帧设为基准」按钮就是取这几个值；但**不发基准**、报配置错。
    // 原来缺省参考 (0, 0) 照样建矩阵发出去，把 (0, 0) 搬到当前点，下游 ROI 整体甩出几百像素、全报「量不到边」
    if (!m_params.refTaught()) {
        table.setScalar(ctx.strNode, QStringLiteral("curRow"), {cur.dRow});      // 20261101 ZJH 当前行（含偏移）
        table.setScalar(ctx.strNode, QStringLiteral("curCol"), {cur.dCol});      // 20261101 ZJH 当前列（含偏移）
        table.setScalar(ctx.strNode, QStringLiteral("curAngle"), {cur.dAngleDeg});   // 20261101 ZJH 当前角（单点恒 0）
        table.setScalar(ctx.strNode, QStringLiteral("curRow2"), {dCurRow2Out});   // 20261101 ZJH 第二个当前点行（两点来源才有值）
        table.setScalar(ctx.strNode, QStringLiteral("curCol2"), {dCurCol2Out});   // 20261101 ZJH 第二个当前点列
        // 20261101 ZJH 尺度、偏移量、旋转量都是相对参考的，没有参考就没有，留开头写的 NaN
        // 20261101 ZJH 叠加：当前位姿画成青色（现场看得到「设为基准」会设在哪儿）；上游没量到时不画
        if (std::isfinite(cur.dRow) && std::isfinite(cur.dCol) && std::isfinite(cur.dAngleDeg)) {
            QVector<abi::OverlayItem> ov = poseOverlay(cur, bWithAngle, abi::OverlayColor::Info);   // 20261101 ZJH 当前位姿
            // 20261101 ZJH 两点来源再画第二个点的十字（不画方向线：方向由两点连线定，第一点那条已经画了）
            if (bTwoPoints && std::isfinite(dCurRow2Out) && std::isfinite(dCurCol2Out)) {
                Pose p2;              // 20261101 ZJH 第二个当前点
                p2.dRow = dCurRow2Out;  // 20261101 ZJH 行
                p2.dCol = dCurCol2Out;  // 20261101 ZJH 列
                ov += poseOverlay(p2, false, abi::OverlayColor::Info);   // 20261101 ZJH 只画十字
            }
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));   // 20261101 ZJH 写回叠加
        }
        // 20261101 ZJH 说清是什么没做、怎么做（下游跟随基准的工具会把这句带进「上游没出位置基准」的原因里）
        ctx.strError = QCoreApplication::translate("FixtureTool", "还没设基准：先试跑一帧，再在工具面板点「把这一帧设为基准」");
        return abi::ToolStatus::ConfigError;  // 20261101 ZJH 配置错，ok 留假、不发基准
    }

    // ---- 4. 上游没量到（NaN 顺传到这里）：业务 NG，状态仍 Ok ----
    if (!finitePose(cur)) {
        // 20261031 ZJH 说明：哪个节点没量到，基准不发布（20261101 ZJH 去掉「下游 ROI 停在参考位置」：下游跟随基准的工具现在不量、按失败报）
        ctx.strError = QCoreApplication::translate("FixtureTool", "上游这一帧没量到位姿（%1 的 row/col%2）：基准未发布")
                           .arg(m_params.nodeA(), bWithAngle ? QCoreApplication::translate("FixtureTool", "、%1 的角度/第二点").arg(m_params.nodeB()) : QString());
        // 参考位姿是已知的，照样画出来——现场一眼看得出「基准该在哪，而这一帧什么都没量到」
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay),
                        abi::overlaysToList(poseOverlay(ref, bWithAngle, abi::OverlayColor::Info)));
        return abi::ToolStatus::Ok;  // 20261031 ZJH 状态仍是 Ok，ok 留假（业务 NG）
    }

    try {  // 20261031 ZJH HALCON 异常统一在末尾转成失败
        // ---- 5. 建基准矩阵。坐标一律 +kPixelShift（口径说明见本文件顶部）----
        HalconCpp::HHomMat2D hoBase;
        // 20261031 ZJH 两点且校正尺度：解相似变换
        if (bTwoPoints && m_params.useScale()) {
            // 20260913 ZJH 带尺度：用 vector_to_similarity 从**两对点**解相似变换（旋转 + 等比缩放 + 平移，
            // 4 个自由度，两对点正好定死）。HALCON 偏差（HHomMat2D.h:205 确认）：只有 HTuple 重载，
            // 没有逐个 double 的版本，所以四个坐标要各自拼成 2 元素 HTuple。
            // Px/Py 的 x/y 就是 row/col（HALCON《2D Transformations》：row 对内部坐标的第一分量），
            // 与 TestBaseTransform.cpp 里「hom_mat_2d 用 (Px,Py)=(Row,Col) 喂图像坐标」是同一条约定
            HalconCpp::HTuple htPx, htPy, htQx, htQy;
            // 20261031 ZJH 参考两点的行（+0.5 换口径）
            htPx.Append(ref.dRow + kPixelShift);                    htPx.Append(m_params.refRow2() + kPixelShift);
            // 20261031 ZJH 参考两点的列
            htPy.Append(ref.dCol + kPixelShift);                    htPy.Append(m_params.refCol2() + kPixelShift);
            // 20261031 ZJH 当前两点的行（第二点也加偏移）
            htQx.Append(cur.dRow + kPixelShift);                    htQx.Append(dCurRow2 + m_params.offsetRow() + kPixelShift);
            // 20261031 ZJH 当前两点的列
            htQy.Append(cur.dCol + kPixelShift);                    htQy.Append(dCurCol2 + m_params.offsetCol() + kPixelShift);
            hoBase.VectorToSimilarity(htPx, htPy, htQx, htQy);  // 20261031 ZJH 两对点解相似变换（原地写入）
            // 20261029 ZJH 全仓审核 A5 第 3 条：vector_to_similarity 只吃两对点，偏移角进不去；原先 offsetAngle 只进了
            // curAngle / rotation（判定与输出），矩阵里没有——同一组参数开关一个「校正尺度」，下游 ROI 的旋转差一个偏移角。
            // 这里在相似变换之后再绕**当前第一点**转 offsetAngle（与刚体分支「当前角 + 偏移角」同一语义：参考第一点仍精确落到当前点）。
            // 绕的中心与上面喂给原语的坐标同一口径（+kPixelShift），否则又会在带旋转时差出 (R−I)·h
            hoBase = hoBase.HomMat2dRotate(m_params.offsetAngleDeg() * kDegToRad, cur.dRow + kPixelShift, cur.dCol + kPixelShift);
        } else {  // 20261031 ZJH 不校正尺度：刚体变换
            // 20260913 ZJH 刚体：vector_angle_to_rigid 正是「一对点 + 一对角度 → 刚体变换」，
            // 与本节点要做的事一一对应，不必自己按 平移→旋转→平移 拼矩阵（那样还要赌 HALCON 的
            // 矩阵乘法是左乘还是右乘，赌错了方向就整个反过来）。
            // HHomMat2D.h:188 确认有逐个 double 的重载，且是 **void、原地改写自身**，不是返回新对象
            hoBase.VectorAngleToRigid(ref.dRow + kPixelShift, ref.dCol + kPixelShift, ref.dAngleDeg * kDegToRad,
                                      cur.dRow + kPixelShift, cur.dCol + kPixelShift, cur.dAngleDeg * kDegToRad);
        }

        // ---- 6. 判定：偏移量与旋转量 ----
        const double dShift = std::hypot(cur.dRow - ref.dRow, cur.dCol - ref.dCol);
        const double dRotation = normalizeDeltaDeg(cur.dAngleDeg - ref.dAngleDeg);  // 20261031 ZJH 旋转量：角度差折到正负 180 之间
        const bool bShiftOk = abi::CheckItem::inRange(dShift, -1e9, m_params.shiftMax());  // 20261031 ZJH 偏移量不超上限才合格
        // 20260913 ZJH 旋转量判的是**绝对值**：转 +5° 与 −5° 对「来料偏转」是同一回事
        const bool bRotOk = !bWithAngle || abi::CheckItem::inRange(std::abs(dRotation), -1e9, m_params.rotTolDeg());
        const bool bOk = bShiftOk && bRotOk;  // 20261031 ZJH 两项都过才合格

        // ---- 7. 发布 ----
        table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), hoBase);
        table.setScalar(ctx.strNode, QStringLiteral("curRow"), {cur.dRow});  // 20261031 ZJH 写回当前行
        table.setScalar(ctx.strNode, QStringLiteral("curCol"), {cur.dCol});  // 20261031 ZJH 写回当前列
        table.setScalar(ctx.strNode, QStringLiteral("curAngle"), {cur.dAngleDeg});  // 20261031 ZJH 写回当前角
        table.setScalar(ctx.strNode, QStringLiteral("curScale"), {cur.dScale});     // 20261031 ZJH 写回当前尺度
        table.setScalar(ctx.strNode, QStringLiteral("curRow2"), {dCurRow2Out});     // 20261101 ZJH 写回第二个当前点行（两点来源才有值）
        table.setScalar(ctx.strNode, QStringLiteral("curCol2"), {dCurCol2Out});     // 20261101 ZJH 写回第二个当前点列
        table.setScalar(ctx.strNode, QStringLiteral("shift"), {dShift});            // 20261031 ZJH 写回偏移量
        table.setScalar(ctx.strNode, QStringLiteral("rotation"), {dRotation});      // 20261031 ZJH 写回旋转量

        QVector<abi::CheckItem> items;  // 20261031 ZJH 本帧检查项
        abi::CheckItem itShift;         // 20261031 ZJH 偏移量这一项
        itShift.strName = QStringLiteral("偏移量");  // 20261031 ZJH 检查项名
        itShift.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("shift"));  // 20261031 ZJH 来源字段：本节点的偏移量
        itShift.dValue = dShift; itShift.dMin = -1e9; itShift.dMax = m_params.shiftMax();   // 20261031 ZJH 读数、下限不限、上限
        itShift.strUnit = QStringLiteral("px"); itShift.bOk = bShiftOk;                     // 20261031 ZJH 单位与结论
        items.push_back(itShift);  // 20261031 ZJH 偏移量一项入表
        // 20261031 ZJH 校正旋转的来源才出旋转量这一项
        if (bWithAngle) {
            // 20260913 ZJH 单点来源不校正旋转，旋转量恒为 0——那样一条恒真的判定项只会占地方，
            // 与一维码「expectText 为空就不加比对项」同一条取舍
            abi::CheckItem itRot;
            itRot.strName = QStringLiteral("旋转量");  // 20261031 ZJH 检查项名
            itRot.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("rotation"));  // 20261031 ZJH 来源字段：本节点的旋转量
            // 20261031 ZJH 读数取绝对值，下限不限、上限
            itRot.dValue = std::abs(dRotation); itRot.dMin = -1e9; itRot.dMax = m_params.rotTolDeg();
            itRot.strUnit = QStringLiteral("°"); itRot.bOk = bRotOk;  // 20261031 ZJH 单位与结论
            items.push_back(itRot);  // 20261031 ZJH 旋转量一项入表
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));  // 20261031 ZJH 写回检查项

        // 叠加：参考位姿（青）+ 当前位姿（判定色）+ 两者连线（判定色，直观看出偏了多少）
        QVector<abi::OverlayItem> ov = poseOverlay(ref, bWithAngle, abi::OverlayColor::Info);
        const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 当前位姿的颜色跟判定
        ov += poseOverlay(cur, bWithAngle, color);  // 20261031 ZJH 画当前位姿
        // 20261031 ZJH 偏了才画参考到当前的连线
        if (dShift > 1e-6) {
            // 20261031 ZJH 连线叠加项，颜色跟判定
            abi::OverlayItem link; link.kind = abi::OverlayKind::Polyline; link.color = color;
            link.pts = {QPointF(ref.dCol, ref.dRow), QPointF(cur.dCol, cur.dRow)};  // 20261031 ZJH 从参考点到当前点
            ov.push_back(link);  // 20261031 ZJH 连线收进
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 写回叠加
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 写回整体判定
        // 20261031 ZJH 不合格时把偏移与旋转写进说明
        if (!bOk) {
            // 20261031 ZJH 说明：偏移、旋转与各自上限（1e9 显示「不限」）
            ctx.strError = QCoreApplication::translate("FixtureTool", "来料偏位：偏移 %1 px（上限 %2）、旋转 %3°（上限 %4）")
                               .arg(dShift, 0, 'f', 2)
                               .arg(abi::CheckItem::unlimited(m_params.shiftMax()) ? QCoreApplication::translate("FixtureTool", "不限") : QString::number(m_params.shiftMax(), 'f', 2))
                               .arg(dRotation, 0, 'f', 2)
                               .arg(abi::CheckItem::unlimited(m_params.rotTolDeg()) ? QCoreApplication::translate("FixtureTool", "不限") : QString::number(m_params.rotTolDeg(), 'f', 2));
        }
        return abi::ToolStatus::Ok;          // 20261031 ZJH 跑成了（判定结果在 ok 里）
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛了异常
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按失败返回
    }
}

}   // namespace quartz::tools
