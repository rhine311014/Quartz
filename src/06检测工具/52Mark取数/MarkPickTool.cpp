#include "MarkPickTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"      // 20261109 ZJH field / listField / readUpstreamNumber 的唯一出处
#include <QCoreApplication>   // 20261109 ZJH 界面文字的翻译
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261109 ZJH MSVC 缺省不给 M_PI
constexpr double kRadToDeg = 180.0 / kPi;         // 20261109 ZJH 弧度转度

// 20261109 ZJH 取一项的三种结局：取到了 / 接线错（节点名写错、上游没跑、字段不在 → BadInput）/ 上游这一轮没找到（→ Failed）
enum class Got { Ok, Bad, Lost };

// 20261109 ZJH 「节点.字段」按最后一个点拆开（节点名可以带点，字段名不带）；不是这个形状交回假
bool splitRef(const QString& strRef, QString* pNode, QString* pField) {
    const qsizetype nDot = strRef.lastIndexOf(QLatin1Char('.'));   // 20261109 ZJH 最后一个点
    if (nDot <= 0 || nDot + 1 >= strRef.size()) return false;      // 20261109 ZJH 没有点、点在最前或最后：不是引用
    *pNode = strRef.left(nDot);                                     // 20261109 ZJH 节点名
    *pField = strRef.mid(nDot + 1);                                 // 20261109 ZJH 字段名
    return true;
}

// 20261109 ZJH 结果表里有没有这个单值键（键在、至少一个值）
bool hasKey(const abi::ResultTable& t, const QString& strNode, const char* szField) {
    return !t.scalar(abi::ResultTable::keyOf(strNode, QLatin1String(szField))).isEmpty();
}

// 20261109 ZJH 上游这个工具这一轮找没找到：found 假（三个匹配）/ count ≤ 0（斑点等）/ ok 假（自己判 NG）都算没找到——
// 这些时候行列可能还留着上一次的数（同对位端口读 Mark 的口径：AssemblerPositionPort 看 found / count / ok）。键不在不看
bool sourceLost(const abi::ResultTable& t, const QString& strNode, QString* pWhy) {
    const QVariantList lstFound = t.scalar(abi::ResultTable::keyOf(strNode, QStringLiteral("found")));   // 20261109 ZJH 匹配的找到
    if (!lstFound.isEmpty() && !lstFound.first().toBool()) {
        *pWhy = QCoreApplication::translate("MarkPickTool", "「%1」没找到").arg(strNode);   // 20261109 ZJH 匹配没找到
        return true;
    }
    const QVariantList lstCount = t.scalar(abi::ResultTable::keyOf(strNode, QStringLiteral("count")));   // 20261109 ZJH 个数
    // 20261109 ZJH 卡尺的 count 是「边对数」，单边模式恒为 0（边 1 照样找到了）——卡尺不看它（边没找到时边 1 是 NaN，下面按 NaN 判）
    const bool bCaliper = hasKey(t, strNode, "edge1Row");
    if (!bCaliper && !lstCount.isEmpty() && !(lstCount.first().toDouble() > 0.0)) {
        *pWhy = QCoreApplication::translate("MarkPickTool", "「%1」一个都没找到").arg(strNode);   // 20261109 ZJH 斑点 / 边对一个都没有
        return true;
    }
    const QVariantList lstOk = t.scalar(abi::ResultTable::keyOf(strNode, QLatin1String(abi::kFieldOk)));   // 20261109 ZJH 自己的判定
    if (!lstOk.isEmpty() && !lstOk.first().toBool()) {
        *pWhy = QCoreApplication::translate("MarkPickTool", "「%1」判 NG").arg(strNode);   // 20261109 ZJH 工具自己判了 NG（圆度超限等）
        return true;
    }
    return false;   // 20261109 ZJH 找到了（或这种工具不报这几项）
}

// 20261109 ZJH 读一个数值：读不到 = 接线错（原因照 readUpstreamNumber 写的）
Got readNum(const abi::ResultTable& t, const QString& strNode, const QString& strField, double* pOut, QString* pErr) {
    return readUpstreamNumber(t, strNode, strField, pOut, pErr) == UpstreamRead::Ok ? Got::Ok : Got::Bad;
}

// 20261109 ZJH 读一个工具的点（行、列）。按这个顺序认：row / col（匹配中心、圆心、矩形中心、顶点、交点、最大斑中心）→
// 卡尺的边对中点（只量到边 1 取边 1）→ 线的两端中点（拟合直线、两点构线）。都没有 = 这个工具不出点（接线错）
Got readPoint(const abi::ResultTable& t, const QString& strNode, double* pRow, double* pCol, QString* pErr) {
    double dRow = std::numeric_limits<double>::quiet_NaN(), dCol = dRow;   // 20261109 ZJH 读到的点
    if (hasKey(t, strNode, "row") && hasKey(t, strNode, "col")) {          // 20261109 ZJH 自己出 row / col
        if (readNum(t, strNode, QStringLiteral("row"), &dRow, pErr) != Got::Ok) return Got::Bad;
        if (readNum(t, strNode, QStringLiteral("col"), &dCol, pErr) != Got::Ok) return Got::Bad;
    } else if (hasKey(t, strNode, "edge1Row") && hasKey(t, strNode, "edge1Col")) {   // 20261109 ZJH 卡尺：边对中点
        if (readNum(t, strNode, QStringLiteral("edge1Row"), &dRow, pErr) != Got::Ok) return Got::Bad;
        if (readNum(t, strNode, QStringLiteral("edge1Col"), &dCol, pErr) != Got::Ok) return Got::Bad;
        double dR2 = std::numeric_limits<double>::quiet_NaN(), dC2 = dR2;   // 20261109 ZJH 边 2（单边模式没有 / NaN）
        QString strIgnore;                                                   // 20261109 ZJH 边 2 读不到不算错
        if (readNum(t, strNode, QStringLiteral("edge2Row"), &dR2, &strIgnore) == Got::Ok
            && readNum(t, strNode, QStringLiteral("edge2Col"), &dC2, &strIgnore) == Got::Ok && std::isfinite(dR2) && std::isfinite(dC2)) {
            dRow = (dRow + dR2) * 0.5;   // 20261109 ZJH 两条边都量到：取中点（窄槽、细线的中心）
            dCol = (dCol + dC2) * 0.5;
        }
    } else if (hasKey(t, strNode, "row1") && hasKey(t, strNode, "col1") && hasKey(t, strNode, "row2") && hasKey(t, strNode, "col2")) {
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;   // 20261109 ZJH 线的两端
        if (readNum(t, strNode, QStringLiteral("row1"), &dR1, pErr) != Got::Ok || readNum(t, strNode, QStringLiteral("col1"), &dC1, pErr) != Got::Ok
            || readNum(t, strNode, QStringLiteral("row2"), &dR2, pErr) != Got::Ok || readNum(t, strNode, QStringLiteral("col2"), &dC2, pErr) != Got::Ok) {
            return Got::Bad;
        }
        dRow = (dR1 + dR2) * 0.5;   // 20261109 ZJH 线：两端中点
        dCol = (dC1 + dC2) * 0.5;
    } else {
        // 20261109 ZJH 节点不在、这一轮没跑、或这种工具不出点
        *pErr = QCoreApplication::translate("MarkPickTool", "读不到「%1」的点：节点名不对、这一轮没跑，或它不出点（要选匹配、找圆、交点、斑点这类出点的工具）").arg(strNode);
        return Got::Bad;
    }
    if (sourceLost(t, strNode, pErr)) return Got::Lost;   // 20261109 ZJH 上游没找到：不拿残留值
    if (!std::isfinite(dRow) || !std::isfinite(dCol)) {    // 20261109 ZJH 值是 NaN：这一轮没量到
        *pErr = QCoreApplication::translate("MarkPickTool", "「%1」这一轮没量到点").arg(strNode);
        return Got::Lost;
    }
    *pRow = dRow;   // 20261109 ZJH 交出
    *pCol = dCol;
    return Got::Ok;
}

// 20261109 ZJH 读一个「节点.字段」数值（按坐标的 X / Y、角度字段）：形状不对 = 接线错；上游没找到 / NaN = 没找到
Got readRef(const abi::ResultTable& t, const QString& strRef, double* pOut, QString* pNode, QString* pErr) {
    QString strNode, strField;   // 20261109 ZJH 拆出的节点与字段
    if (!splitRef(strRef, &strNode, &strField)) {
        *pErr = QCoreApplication::translate("MarkPickTool", "「%1」不是「工具.输出」的写法").arg(strRef);
        return Got::Bad;
    }
    *pNode = strNode;   // 20261109 ZJH 交出节点名（角度要按字段判正负号、失败要点名）
    double dValue = std::numeric_limits<double>::quiet_NaN();   // 20261109 ZJH 读到的值
    if (readNum(t, strNode, strField, &dValue, pErr) != Got::Ok) {
        *pErr = QCoreApplication::translate("MarkPickTool", "读不到「%1」：%2").arg(strRef, *pErr);   // 20261109 ZJH 点名引用
        return Got::Bad;
    }
    if (sourceLost(t, strNode, pErr)) return Got::Lost;   // 20261109 ZJH 上游没找到
    if (!std::isfinite(dValue)) {                         // 20261109 ZJH 没量到
        *pErr = QCoreApplication::translate("MarkPickTool", "「%1」这一轮没量到").arg(strRef);
        return Got::Lost;
    }
    *pOut = dValue;
    return Got::Ok;
}

// 20261109 ZJH 角度字段的正负号：各工具的角度口径不同，统一成对位库口径（屏幕顺时针为正，θ = −φ_HALCON）——
// 找顶点的 dir 已是顺时针（FindCornerTool：BV 号 = −φ_HALCON），原样；其余（三个匹配 / 找矩形的 angle、拟合直线的 phi……）
// 是 HALCON 逆时针为正，取反。与对位端口读 Mark 的读法表（AsmTrunk.cpp asmLocatorOutputs）同一口径
double angleSign(const QString& strField) {
    return strField == QLatin1String("dir") ? 1.0 : -1.0;
}

// 20261109 ZJH 角度折进 (-180, 180]
double wrapDeg(double d) {
    while (d > 180.0) d -= 360.0;     // 20261109 ZJH 大于半圈减一圈
    while (d <= -180.0) d += 360.0;   // 20261109 ZJH 不到负半圈加一圈
    return d;
}

// 20261109 ZJH 叠加：十字（两笔）画在 Mark 点上；有角度时再画一根 40 px 的方向线（屏幕顺时针为正，行向下）
QVector<abi::OverlayItem> markOverlay(double dRow, double dCol, double dAngleDeg, bool bAngle) {
    QVector<abi::OverlayItem> vec;   // 20261109 ZJH 交回的图元
    constexpr double kArm = 12.0;    // 20261109 ZJH 十字半臂长（px）
    abi::OverlayItem h;              // 20261109 ZJH 横的一笔
    h.kind = abi::OverlayKind::Polyline;
    h.color = abi::OverlayColor::Ok;
    h.pts = {QPointF(dCol - kArm, dRow), QPointF(dCol + kArm, dRow)};
    abi::OverlayItem v = h;          // 20261109 ZJH 竖的一笔
    v.pts = {QPointF(dCol, dRow - kArm), QPointF(dCol, dRow + kArm)};
    vec << h << v;
    if (bAngle) {                    // 20261109 ZJH 有角度：方向线
        const double dRad = dAngleDeg / kRadToDeg;   // 20261109 ZJH 度转弧度
        abi::OverlayItem a = h;
        a.pts = {QPointF(dCol, dRow), QPointF(dCol + 40.0 * std::cos(dRad), dRow + 40.0 * std::sin(dRad))};
        vec << a;
    }
    return vec;
}

}   // namespace

// 20261109 ZJH 声明输出：对位口径的 x / y / angle，另给 row / col（下游几何运算能直接当点用），找到、通过、叠加
QVector<abi::FieldDesc> MarkPickTool::outputFields() const {
    return {field("x", "Mark x（列）", QMetaType::Double, "px"),
            field("y", "Mark y（行）", QMetaType::Double, "px"),
            field("row", "Mark 行", QMetaType::Double, "px"),
            field("col", "Mark 列", QMetaType::Double, "px"),
            field("angle", "Mark 角度（顺时针为正）", QMetaType::Double, "°"),
            field("score", "分数（点的来源的匹配分）", QMetaType::Double),
            field("found", "找到", QMetaType::Bool),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261109 ZJH 每帧：先清输出，按引用取点、取角度，换成对位口径发布；取不到按三档报（配置错 / 接线错 / 没找到），原因点名那个工具
abi::ToolStatus MarkPickTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();                           // 20261109 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();    // 20261109 ZJH 「没取到」的占位值
    // 20261109 ZJH 每轮先清成缺省（单跑沿用上一轮的表时不留旧值，README 新增算子清单第 12 条）
    for (const char* szKey : {"x", "y", "row", "col", "angle", "score"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("found"), {false});            // 20261109 ZJH 没找到
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});      // 20261109 ZJH 不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});      // 20261109 ZJH 叠加清空

    // 20261109 ZJH 结局归档：接线错 → BadInput，没找到 → NotFound（业务结果，不是运行故障；评审次要 10）
    const auto fnStatus = [](Got g) { return g == Got::Bad ? abi::ToolStatus::BadInput : abi::ToolStatus::NotFound; };

    // ---- 点 ----
    double dRow = dNaN, dCol = dNaN;   // 20261109 ZJH Mark 点（行、列）
    const bool bByCoord = !m_params.xFrom().isEmpty() || !m_params.yFrom().isEmpty();   // 20261109 ZJH 按坐标（填了任一个就按它，缺一个报配置错）
    if (bByCoord) {
        if (m_params.xFrom().isEmpty() || m_params.yFrom().isEmpty()) {   // 20261109 ZJH 按坐标只填了一半
            ctx.strError = QCoreApplication::translate("MarkPickTool", "按坐标取点要 X、Y 都选上（现在只选了一个）");
            return abi::ToolStatus::ConfigError;
        }
        QString strNode;   // 20261109 ZJH 引用的节点（这里不用）
        const Got gx = readRef(table, m_params.xFrom(), &dCol, &strNode, &ctx.strError);   // 20261109 ZJH X = 列
        if (gx != Got::Ok) return fnStatus(gx);
        const Got gy = readRef(table, m_params.yFrom(), &dRow, &strNode, &ctx.strError);   // 20261109 ZJH Y = 行
        if (gy != Got::Ok) return fnStatus(gy);
    } else if (!m_params.pointFrom().isEmpty()) {   // 20261109 ZJH 按点
        const Got g = readPoint(table, m_params.pointFrom(), &dRow, &dCol, &ctx.strError);
        if (g != Got::Ok) return fnStatus(g);
    } else {   // 20261109 ZJH 点从哪来都没选
        ctx.strError = QCoreApplication::translate("MarkPickTool", "还没选 Mark 的点取自哪个工具");
        return abi::ToolStatus::ConfigError;
    }

    // ---- 角度 ----
    double dAngle = 0.0;     // 20261109 ZJH 对位口径的角度（不要角度 = 0，同找圆 / Blob 当 Mark）
    bool bAngle = false;     // 20261109 ZJH 有没有角度（叠加画方向线）
    if (!m_params.lineFrom().isEmpty()) {   // 20261109 ZJH 两点连线
        const QStringList lst = m_params.lineFrom().split(QLatin1Char(';'), Qt::SkipEmptyParts);   // 20261109 ZJH 两个节点名
        if (lst.size() != 2) {   // 20261109 ZJH 不是恰好两个
            ctx.strError = QCoreApplication::translate("MarkPickTool", "两点连线要选两个工具（现在是 %1 个）").arg(lst.size());
            return abi::ToolStatus::ConfigError;
        }
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;   // 20261109 ZJH 两个点
        const Got g1 = readPoint(table, lst.at(0).trimmed(), &dR1, &dC1, &ctx.strError);
        if (g1 != Got::Ok) return fnStatus(g1);
        const Got g2 = readPoint(table, lst.at(1).trimmed(), &dR2, &dC2, &ctx.strError);
        if (g2 != Got::Ok) return fnStatus(g2);
        if (std::hypot(dR2 - dR1, dC2 - dC1) < 1e-9) {   // 20261109 ZJH 两点重合：没有方向
            ctx.strError = QCoreApplication::translate("MarkPickTool", "「%1」和「%2」是同一个点，连不出方向").arg(lst.at(0), lst.at(1));
            return abi::ToolStatus::Failed;
        }
        // 20261109 ZJH 行向下的图像坐标里 atan2(Δ行, Δ列) 就是屏幕顺时针为正（对位口径），不取反
        dAngle = std::atan2(dR2 - dR1, dC2 - dC1) * kRadToDeg;
        bAngle = true;
    } else if (!m_params.angleFrom().isEmpty()) {   // 20261109 ZJH 取一个工具的角度
        QString strNode;   // 20261109 ZJH 角度来自哪个节点
        double dRaw = 0.0; // 20261109 ZJH 工具原样输出的角度（度）
        const Got g = readRef(table, m_params.angleFrom(), &dRaw, &strNode, &ctx.strError);
        if (g != Got::Ok) return fnStatus(g);
        QString strField;   // 20261109 ZJH 字段名（判正负号）
        splitRef(m_params.angleFrom(), &strNode, &strField);
        dAngle = angleSign(strField) * dRaw;   // 20261109 ZJH 统一成顺时针为正
        // 20261109 ZJH 评审重要 4：拟合直线的 phi 折进了 [-90°, 90°]（同一条线不分方向）——近竖直的边在 ±90° 两头抖，对位角会整跳 180°。
        // 它的两端（起点 → 终点，跟着搜索框的方向）是有向的：有端点就按端点算有向角（行向下的 atan2 本就是顺时针为正）
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;   // 20261109 ZJH 线的两端
        QString strIgnore;                                     // 20261109 ZJH 读不到不算错（不是线就照用 phi）
        if (strField == QLatin1String("phi") && readNum(table, strNode, QStringLiteral("row1"), &dR1, &strIgnore) == Got::Ok
            && readNum(table, strNode, QStringLiteral("col1"), &dC1, &strIgnore) == Got::Ok && readNum(table, strNode, QStringLiteral("row2"), &dR2, &strIgnore) == Got::Ok
            && readNum(table, strNode, QStringLiteral("col2"), &dC2, &strIgnore) == Got::Ok && std::hypot(dR2 - dR1, dC2 - dC1) > 1e-9) {
            dAngle = std::atan2(dR2 - dR1, dC2 - dC1) * kRadToDeg;
        }
        bAngle = true;
    }
    dAngle = wrapDeg(dAngle);   // 20261109 ZJH 折进 (-180, 180]

    // ---- 发布 ----
    table.setScalar(ctx.strNode, QStringLiteral("x"), {dCol});         // 20261109 ZJH 对位口径：x = 列
    table.setScalar(ctx.strNode, QStringLiteral("y"), {dRow});         // 20261109 ZJH y = 行
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});       // 20261109 ZJH 行（下游几何运算当点用）
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});       // 20261109 ZJH 列
    table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngle});   // 20261109 ZJH 角度（顺时针为正）
    table.setScalar(ctx.strNode, QStringLiteral("found"), {true});     // 20261109 ZJH 找到
    // 20261109 ZJH 评审次要 9：分数照点的来源报（匹配分；不出分数的工具记 1 = 找到了），对位记录里不再恒为 0
    {
        double dScore = 1.0;                                            // 20261109 ZJH 缺省：找到了
        QString strIgnore;                                              // 20261109 ZJH 读不到不算错
        const QString strSrc = m_params.xFrom().isEmpty() ? m_params.pointFrom() : QString();   // 20261109 ZJH 按点才有「那个工具」
        if (!strSrc.isEmpty() && hasKey(table, strSrc, "score")) readNum(table, strSrc, QStringLiteral("score"), &dScore, &strIgnore);
        table.setScalar(ctx.strNode, QStringLiteral("score"), {std::isfinite(dScore) ? dScore : 1.0});
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});   // 20261109 ZJH 通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(markOverlay(dRow, dCol, dAngle, bAngle)));   // 20261109 ZJH 十字与方向线
    return abi::ToolStatus::Ok;   // 20261109 ZJH 取到了
}

}
