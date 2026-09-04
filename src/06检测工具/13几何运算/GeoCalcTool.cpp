#include "GeoCalcTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
// 20260905 ZJH 一个几何元素的统一表示：点只用 dRow/dCol；圆多一个 dRadius；线用四个端点坐标。
// 三种形态塞一个结构而不是继承体系——这是纯数据，虚函数只会让调用点变复杂
struct GeoElem {
    QString strKind;
    double  dRow = 0, dCol = 0, dRadius = 0;                     // point / circle
    double  dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;                  // line
};
// 20260905 ZJH 缺键返回 false（→ BadInput，接线错误）；键在但值是 NaN 返回 true 并把 NaN 带出去
//（→ 业务 NG 顺传）。两者分档的理由见任务说明的错误路径表
bool readOne(const abi::ResultTable& table, const QString& strNode, const QString& strField, double* pOut, QString* pErr) {
    const QString strKey = abi::ResultTable::keyOf(strNode, strField);
    if (!table.hasScalar(strKey)) { *pErr = QStringLiteral("上游缺字段：%1").arg(strKey); return false; }
    const QVariantList lst = table.scalar(strKey);
    if (lst.isEmpty()) { *pErr = QStringLiteral("上游字段为空：%1").arg(strKey); return false; }
    *pOut = lst[0].toDouble();
    return true;
}
bool readElem(const abi::ResultTable& table, const QString& strNode, const QString& strKind, GeoElem* pOut, QString* pErr) {
    pOut->strKind = strKind;
    if (strKind == QStringLiteral("line"))
        return readOne(table, strNode, QStringLiteral("row1"), &pOut->dR1, pErr)
            && readOne(table, strNode, QStringLiteral("col1"), &pOut->dC1, pErr)
            && readOne(table, strNode, QStringLiteral("row2"), &pOut->dR2, pErr)
            && readOne(table, strNode, QStringLiteral("col2"), &pOut->dC2, pErr);
    if (!readOne(table, strNode, QStringLiteral("row"), &pOut->dRow, pErr)) return false;
    if (!readOne(table, strNode, QStringLiteral("col"), &pOut->dCol, pErr)) return false;
    // 20260905 ZJH 点视为半径 0 的圆：同心度等度量对点和圆可以走同一条公式，不必分支
    if (strKind == QStringLiteral("circle")) return readOne(table, strNode, QStringLiteral("radius"), &pOut->dRadius, pErr);
    pOut->dRadius = 0.0;
    return true;
}
// 20260905 ZJH 点到无穷直线的带符号垂距：叉积除以线长。线退化成一点（长度 0）时返回 NaN 而不是除零
double signedDistToLine(double dRow, double dCol, const GeoElem& line) {
    const double dDR = line.dR2 - line.dR1, dDC = line.dC2 - line.dC1;
    const double dLen = std::hypot(dDR, dDC);
    if (!(dLen > 1e-12)) return std::numeric_limits<double>::quiet_NaN();
    return ((dCol - line.dC1) * dDR - (dRow - line.dR1) * dDC) / dLen;
}
// 20260905 ZJH 点到无穷直线的垂足（用于 distance/signed 叠加的连接线段一端）：t 沿方向向量投影，
// 线退化成一点（长度平方约 0）时垂足就取线本身那一点，不除零
QPointF footOnLine(double dRow, double dCol, const GeoElem& line) {
    const double dDR = line.dR2 - line.dR1, dDC = line.dC2 - line.dC1;
    const double dLen2 = dDR * dDR + dDC * dDC;
    if (!(dLen2 > 1e-24)) return QPointF(line.dC1, line.dR1);
    const double dT = ((dRow - line.dR1) * dDR + (dCol - line.dC1) * dDC) / dLen2;
    return QPointF(line.dC1 + dT * dDC, line.dR1 + dT * dDR);
}
// 20260905 ZJH 两条无穷直线的交点：叉积绝对值 < 1e-9 视为平行判无解。angle 测量画弧锚点与 intersect
// 测量本身共用这一个函数，避免同一套叉积代数抄两遍
bool lineIntersection(const GeoElem& a, const GeoElem& b, double* pRow, double* pCol) {
    const double dRA = a.dR2 - a.dR1, dCA = a.dC2 - a.dC1;
    const double dRB = b.dR2 - b.dR1, dCB = b.dC2 - b.dC1;
    const double dCross = dRA * dCB - dCA * dRB;
    if (std::abs(dCross) < 1e-9) return false;
    const double dT = (dCB * (b.dR1 - a.dR1) - dRB * (b.dC1 - a.dC1)) / dCross;
    *pRow = a.dR1 + dT * dRA;
    *pCol = a.dC1 + dT * dCA;
    return true;
}
// 20260905 ZJH 小十字（两段折线画出「+」）：kind=点的元素与 intersect 的交点标记共用这一个画法
QVector<abi::OverlayItem> crossOverlay(double dRow, double dCol, abi::OverlayColor color) {
    constexpr double dHalf = 8.0;
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color;
    h.pts = {QPointF(dCol - dHalf, dRow), QPointF(dCol + dHalf, dRow)};
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color;
    v.pts = {QPointF(dCol, dRow - dHalf), QPointF(dCol, dRow + dHalf)};
    return {h, v};
}
// 20260905 ZJH 参与运算的元素本体：线画两端点连线、圆画 Circle、点画小十字——现场排查接线错误的主要手段，
// 恒定用 Info 色（是否合格由「度量本身」那一笔的颜色表达，元素本体只负责画的是谁）
QVector<abi::OverlayItem> elemOverlay(const GeoElem& e, abi::OverlayColor color) {
    if (e.strKind == QStringLiteral("line")) {
        abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;
        it.pts = {QPointF(e.dC1, e.dR1), QPointF(e.dC2, e.dR2)};
        return {it};
    }
    if (e.strKind == QStringLiteral("circle")) {
        abi::OverlayItem it; it.kind = abi::OverlayKind::Circle; it.color = color;
        it.dRow = e.dRow; it.dCol = e.dCol; it.dRadius = e.dRadius;
        return {it};
    }
    return crossOverlay(e.dRow, e.dCol, color);   // point
}
// 20260905 ZJH 夹角弧线：在两线交点处画一段小圆弧近似夹角（OverlayKind 没有专门的 Arc，折线逼近）。
// 两个方向差 180° 是同一条线，取补角折到 [-90°,90°] 范围内扫，避免弧线绕远路；
// 两线平行时没有交点可锚，调用方跳过不画，不影响判定——纯装饰性叠加
QVector<QPointF> arcPoints(double dRow, double dCol, double dRA, double dCA, double dRB, double dCB) {
    constexpr double kPi = 3.14159265358979323846;   // MSVC 默认不给 M_PI
    constexpr double dRadius = 20.0;
    const double dA0 = std::atan2(dRA, dCA);
    double dDiff = std::atan2(dRB, dCB) - dA0;
    while (dDiff > kPi) dDiff -= 2 * kPi;
    while (dDiff < -kPi) dDiff += 2 * kPi;
    if (dDiff > kPi / 2.0) dDiff -= kPi; else if (dDiff < -kPi / 2.0) dDiff += kPi;
    constexpr int nSeg = 10;
    QVector<QPointF> pts;
    for (int i = 0; i <= nSeg; ++i) {
        const double dA = dA0 + dDiff * (static_cast<double>(i) / nSeg);
        pts.push_back(QPointF(dCol + dRadius * std::cos(dA), dRow + dRadius * std::sin(dA)));
    }
    return pts;
}
}
QVector<abi::FieldDesc> GeoCalcTool::outputFields() const {
    return {field("value", "度量值", QMetaType::Double),
            field("row", "交点行", QMetaType::Double, "px"),
            field("col", "交点列", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true),
            field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
// 20260905 ZJH 本工具不吃图、不碰 HALCON：C7 骨架删掉了 hasImage 检查这一行，也没有 try/catch
// （没有 HALCON 调用，没有异常来源；ITool::run 契约仍是"绝不抛异常"，纯数学分支本身不会抛）
abi::ToolStatus GeoCalcTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dNaN});
    GeoElem a, b;
    // 20260905 ZJH 上游键不存在（节点名写错、上游没跑）→ BadInput：这是接线错误，不是业务 NG，
    // 与"键在但值是 NaN"（下面算术里自然传播）严格分档，见任务说明的错误路径表
    if (!readElem(table, m_params.nodeA(), m_params.kindA(), &a, &ctx.strError)) return abi::ToolStatus::BadInput;
    if (!readElem(table, m_params.nodeB(), m_params.kindB(), &b, &ctx.strError)) return abi::ToolStatus::BadInput;
    const QString strM = m_params.measure();
    // 20260905 ZJH 类型要求先查，查不过是接线错误（BadInput），不是业务 NG——
    // 现场把「点」接到要求「线」的口上，应该立刻看到一条说得清的错误，而不是一个永远 NG 的节点
    auto typeErr = [&](const char* szWantA, const char* szWantB) {
        ctx.strError = QStringLiteral("度量 %1 要求 A 为 %2、B 为 %3，实得 %4/%5")
                           .arg(strM, QString::fromUtf8(szWantA), QString::fromUtf8(szWantB), a.strKind, b.strKind);
        return abi::ToolStatus::BadInput;
    };
    double dValue = dNaN, dRow = dNaN, dCol = dNaN;
    // 20260905 ZJH 只在两者都是线时才有意义；a/b 不是线时四个端点分量恒为 0（readElem 的默认值），
    // 提前算好给 angle/intersect 的判定分支与叠加的弧线锚点共用，不重复算
    const double dRA = a.dR2 - a.dR1, dCA = a.dC2 - a.dC1;
    const double dRB = b.dR2 - b.dR1, dCB = b.dC2 - b.dC1;
    if (strM == QStringLiteral("angle") || strM == QStringLiteral("intersect")) {
        if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
        if (strM == QStringLiteral("angle")) {
            // 20260905 ZJH 两方向向量单位化后取 |点积| 的 acos：|cos| 值域天然落在 [0,1]，acos 结果天然落在
            // [0°,90°]，不需要额外的归一化步骤。上游端点若是 NaN，dLenA/dLenB 或点积里带 NaN，
            // 除法与 acos 自然产出 NaN——不为 NaN 单独写分支，让它顺着传到 dValue
            const double dLenA = std::hypot(dRA, dCA), dLenB = std::hypot(dRB, dCB);
            double dCos = (dRA * dRB + dCA * dCB) / (dLenA * dLenB);
            if (dCos > 1.0) dCos = 1.0; else if (dCos < -1.0) dCos = -1.0;   // 数值误差可能让 |cos| 略超 1，acos 对越界输入返回 NaN
            constexpr double kRadToDeg = 57.295779513082320876798154814105;   // 180/π，MSVC 默认不给 M_PI
            dValue = std::acos(std::abs(dCos)) * kRadToDeg;
        } else {   // intersect：解二元一次方程，叉积绝对值 < 1e-9 视为平行 → value/row/col 全 NaN（默认值原样保留）
            double dIR = dNaN, dIC = dNaN;
            if (lineIntersection(a, b, &dIR, &dIC)) {
                dRow = dIR; dCol = dIC;
                // 20260905 ZJH brief 未定义 intersect 的"度量值"是什么——row/col 才是这个度量的主产出。
                // 取 0.0（"求解无偏差"）而不是留 NaN：留 NaN 会让下面通用的 inRange(dValue,...) 恒为 false，
                // 交点找到了却永远报 NG，与"求到交点就是这个度量成功了"的直觉矛盾；平行(无解)时 dValue
                // 保持 dNaN 不变，NG 判定仍然成立。valueMin/valueMax 对 intersect 没有天然物理意义，
                // 默认哨兵(∓1e9)下这个选择不影响任何判定，只是让"找到即合格"的默认行为符合直觉
                dValue = 0.0;
            }
        }
    } else if (strM == QStringLiteral("signed")) {
        if (b.strKind != QStringLiteral("line") || a.strKind == QStringLiteral("line")) return typeErr("point/circle", "line");
        dValue = signedDistToLine(a.dRow, a.dCol, b);
    } else if (strM == QStringLiteral("concentric")) {
        if (a.strKind == QStringLiteral("line") || b.strKind == QStringLiteral("line")) return typeErr("point/circle", "point/circle");
        dValue = std::hypot(b.dRow - a.dRow, b.dCol - a.dCol);
    } else {   // distance：按 A/B 的类型组合分派，五种合法组合见任务说明的度量表；圆-线未定义，判类型不匹配
        const bool bALine = a.strKind == QStringLiteral("line");
        const bool bBLine = b.strKind == QStringLiteral("line");
        if (bALine && bBLine) {
            // 线线：A 起点到 B 的垂距，不取绝对值——两线不平行时该值无物理意义，但仍照算，由用户负责
            dValue = signedDistToLine(a.dR1, a.dC1, b);
        } else if (!bALine && !bBLine) {
            // 点/圆 × 点/圆：中心距减两半径的绝对值。点半径为 0，天然退化成点点(0)/点圆(单半径)/圆圆(双半径)
            // 三种情形，不必分支——这正是"点视为半径 0 的圆"这条约定在 distance 度量下的体现
            dValue = std::abs(std::hypot(b.dRow - a.dRow, b.dCol - a.dCol) - a.dRadius - b.dRadius);
        } else if (a.strKind == QStringLiteral("point") || b.strKind == QStringLiteral("point")) {
            const GeoElem& line = bALine ? a : b;
            const GeoElem& pt   = bALine ? b : a;
            dValue = std::abs(signedDistToLine(pt.dRow, pt.dCol, line));   // 点线：垂距的绝对值
        } else {
            // 剩下唯一的组合是圆-线：度量表没有为它定义公式（只列了点点/点线/点圆/线线/圆圆），
            // 不是"点视为半径 0 的圆"能自动兜住的情形——半径非零的圆到直线的"距离"该不该减去半径，
            // 度量表没说，宁可拒绝也不要凭空造一个没人验证过的公式
            ctx.strError = QStringLiteral("度量 distance 不支持 %1/%2 组合（仅支持 点+点、点+线、点+圆、线+线、圆+圆）").arg(a.strKind, b.strKind);
            return abi::ToolStatus::BadInput;
        }
    }
    const bool bOk = abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
    const abi::OverlayColor colMeasure = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
    QVector<abi::OverlayItem> ov;
    ov += elemOverlay(a, abi::OverlayColor::Info);
    ov += elemOverlay(b, abi::OverlayColor::Info);
    if (strM == QStringLiteral("distance") || strM == QStringLiteral("signed")) {
        // 20260905 ZJH 连接线段：两端各是"元素上离对方最近的代表点"——点/圆用中心，线用垂足；
        // 线线（distance 分支）取 A 起点到 B 垂足，跟数值公式用的是同一对点，画的是"到底量了哪一段"
        const bool bALine = a.strKind == QStringLiteral("line");
        const bool bBLine = b.strKind == QStringLiteral("line");
        QPointF ptA, ptB;
        if (bALine && bBLine)      { ptA = QPointF(a.dC1, a.dR1); ptB = footOnLine(a.dR1, a.dC1, b); }
        else if (bALine)           { ptA = footOnLine(b.dRow, b.dCol, a); ptB = QPointF(b.dCol, b.dRow); }
        else if (bBLine)           { ptA = QPointF(a.dCol, a.dRow); ptB = footOnLine(a.dRow, a.dCol, b); }
        else                       { ptA = QPointF(a.dCol, a.dRow); ptB = QPointF(b.dCol, b.dRow); }
        abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure; seg.pts = {ptA, ptB};
        ov.push_back(seg);
    } else if (strM == QStringLiteral("angle")) {
        double dIR = dNaN, dIC = dNaN;
        if (lineIntersection(a, b, &dIR, &dIC)) {
            abi::OverlayItem arc; arc.kind = abi::OverlayKind::Polyline; arc.color = colMeasure;
            arc.pts = arcPoints(dIR, dIC, dRA, dCA, dRB, dCB);
            ov.push_back(arc);
        }   // 平行：没有交点可锚，弧线跳过不画，不影响判定
    } else if (strM == QStringLiteral("intersect") && !std::isnan(dRow)) {
        ov += crossOverlay(dRow, dCol, colMeasure);
    }
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});
    abi::CheckItem item;
    item.strName = QStringLiteral("度量"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
    item.dValue = dValue; item.dMin = m_params.valueMin(); item.dMax = m_params.valueMax(); item.bOk = bOk;
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    return abi::ToolStatus::Ok;
}
}
