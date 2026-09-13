#include "GeoCalcTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
namespace quartz::tools {
namespace {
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
    // 20260906 ZJH Minor 4：上游字段类型要先查——QString("abc").canConvert<double>() 是 true（Qt 认为字符串
    // 「可以尝试转换」），但 toDouble() 真转不出来时静默得 0，会把一次接线错误伪装成「量出来的值就是 0」。
    // QString 必须显式排除（数值型字符串也当接线错误处理——上游几何输出从不会以字符串形式给数值）；
    // 其余能转 double 的类型（int/qlonglong/bool 等）放行
    const QVariant& v = lst[0];
    if (!v.canConvert<double>() || v.typeId() == QMetaType::QString) { *pErr = QStringLiteral("上游字段不是数值：%1").arg(strKey); return false; }
    *pOut = v.toDouble();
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
// 20260905 ZJH 点到无穷直线的带符号垂距：叉积除以线长。线退化成一点（长度 0）时返回 NaN 而不是除零。
// 正负号约定（图像坐标系 row 向下、col 向右）：以线的方向向量 (line.dR2-dR1, line.dC2-dC1) 为「行进方向」，
// 点落在行进方向左侧（row 更小的一侧）时结果为正，右侧（row 更大的一侧）为负。例：线 (150,0)→(150,200)
// 方向沿 +col（水平向右）；点 (100,100) 的 row=100 比线的 150 小，在行进方向左侧，量出 +50；点 (200,100)
// 的 row=200 比 150 大，在右侧，量出 -50——这两个数字就是 TestGeoCalc.cpp 里 signed 正负号用例钉死的值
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
    // 20260905 ZJH 评审 Important 1（Ruling 22）：fail-closed 写法——判据取反用 `!(>=)`，不是把 `<` 简单地
    // 加个 `!`（那等价变换对普通数值没问题，但这里是刻意为 NaN 选边）。dCross 若因上游端点是 NaN 而是 NaN，
    // `NaN < 1e-9` 是 false（原写法据此判"不平行"，落进下面解方程的分支，用 NaN 算出 NaN 的 row/col，
    // 但外层的 value 之前被误设成常数，导致 NaN 输入被判定"合格"——这是修复前的真实 bug）；
    // `NaN >= 1e-9` 同样是 false，取反后 `!(NaN>=1e-9)` 为 true，让 NaN 和真正的平行一样落进「无解」分支
    // 返回 false。不需要额外 std::isnan 特判——NaN 走安全分支是比较运算符本身的语义决定的，不是分支硬编码出来的
    if (!(std::abs(dCross) >= 1e-9)) return false;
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
// 20260906 ZJH 叠加只收有限坐标：上游拟合失败时元素是 NaN，HALCON 的 DispCircle(NaN) 会抛 #3510，
// 运行画面的 redraw 虽有顶层 catch，但 FlushBuffer 在其后，该帧就不上屏了——NG 帧冻在上一帧是现场最难查的表现。
// 六个 ROI 算子都守住了「NaN 不推叠加」（找圆 FindCircleTool.cpp:60 是成例），几何运算不能破例
bool finite(const GeoElem& e) {
    if (e.strKind == QStringLiteral("line"))
        return std::isfinite(e.dR1) && std::isfinite(e.dC1) && std::isfinite(e.dR2) && std::isfinite(e.dC2);
    if (e.strKind == QStringLiteral("circle"))
        return std::isfinite(e.dRow) && std::isfinite(e.dCol) && std::isfinite(e.dRadius);
    return std::isfinite(e.dRow) && std::isfinite(e.dCol);   // point
}
bool finitePt(double dRow, double dCol) { return std::isfinite(dRow) && std::isfinite(dCol); }

// 20260913 ZJH M6b / A-14：元素的**代表点**。点用自身、圆用圆心、线用两端点的中点。
// 中点与两点构线要拿它当输入，「圆心的中点」「两个圆心的连线」都是现场常用的构造
// （两个定位孔连线定方向，是最常见的一种人工基准）
QPointF repPoint(const GeoElem& e) {
    if (e.strKind == QStringLiteral("line")) return QPointF((e.dC1 + e.dC2) * 0.5, (e.dR1 + e.dR2) * 0.5);
    return QPointF(e.dCol, e.dRow);
}
// 20260913 ZJH 线的单位方向向量（row, col 两个分量）。线退化成一点时返回 false，调用方按"构造失败"处理
bool unitDir(const GeoElem& line, double* pUr, double* pUc, double* pLen) {
    const double dR = line.dR2 - line.dR1, dC = line.dC2 - line.dC1;
    const double dLen = std::hypot(dR, dC);
    if (!(dLen > 1e-12)) return false;
    *pUr = dR / dLen; *pUc = dC / dLen; *pLen = dLen;
    return true;
}
}
QVector<abi::FieldDesc> GeoCalcTool::outputFields() const {
    // 20260913 ZJH M6b / A-14：键名刻意与 readElem 期望的一致——点用 row/col、线用 row1/col1/row2/col2，
    // 于是构造出来的元素可以被**下游另一个几何运算**当 kindA/kindB 直接引用，几何运算就串得起来了
    //（例：两个孔心构一条线 → 再用这条线对第三个孔求垂距）。
    // 「交点行/列」这个显示名在 T1 就定了，现在它也承载中点/构造点，改叫「结果点行/列」更准确，
    // 但改显示名会让现场既有的看板列标题对不上，不值得——用途写在提示里
    return {field("value", "度量值", QMetaType::Double),
            field("row", "结果点行", QMetaType::Double, "px"),
            field("col", "结果点列", QMetaType::Double, "px"),
            field("row1", "构造线起点行", QMetaType::Double, "px"),
            field("col1", "构造线起点列", QMetaType::Double, "px"),
            field("row2", "构造线终点行", QMetaType::Double, "px"),
            field("col2", "构造线终点列", QMetaType::Double, "px"),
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
    for (const char* szKey : {"row1", "col1", "row2", "col2"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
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
    // 20260905 ZJH intersect 专用：是否求到交点，独立于 dValue/inRange——见下面 Important 2 的处理。
    // 只有 measure=intersect 时才有意义，其余度量恒为 false，不参与它们的判定
    bool bFoundIntersect = false;
    // 20260913 ZJH M6b / A-14：构造出来的线（四个坐标）与「构造是否成功」。
    // 与 bFoundIntersect 分开而不是复用它：交点是 T1 就有的度量、它的判定语义与用例都已经钉死，
    // 不去动它一个字；构造是新增的一族，自己带自己的成功谓词
    double dL1r = dNaN, dL1c = dNaN, dL2r = dNaN, dL2c = dNaN;
    bool bConstructed = false;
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
        } else {   // intersect：解二元一次方程，lineIntersection 内部的 fail-closed 判据把「平行」与「NaN 输入」
                   // 都归到"无解"，返回 false
            double dIR = dNaN, dIC = dNaN;
            bFoundIntersect = lineIntersection(a, b, &dIR, &dIC);
            if (bFoundIntersect) { dRow = dIR; dCol = dIC; }
            // 20260905 ZJH 评审 Ruling 26（修正 Important 2/Ruling 23 的后半段）：dValue 不能恒为 NaN——
            // `src/09界面/运行画面/CheckItemRows.cpp` 的 `strVerdict = (bOk && !bMissing) ? OK : NG`（U1-a Task 4
            // 起接手这条规则，逻辑与旧版面板的 `bRowFail = !item.bOk || bNanValue` 等价）是有意的交叉
            // 验证不变量（"NaN 永远不能显示绿"，即使上游漏判也不让量不出来的行画成合格），这是工厂 HMI 的
            // 安全网，不该为了 intersect 一个算子削弱它——若 dValue 恒 NaN，成功求到交点时面板会因为
            // bNanValue=true 强制显示"不合格"，跟 ok=true 自相矛盾。改成：求到交点 dValue=1.0（「交点
            // 个数」——line×line 只有 0 或 1 个交点，1.0 既不是 NaN（面板不会强制标红）也不是 0.0
            // （不会被误读成"量出来的真实值是零"）；平行或上游 NaN 时 dValue 保持默认的 dNaN 不变（面板
            // 正确标红，跟 ok=false 一致）。ok 依然只看 bFoundIntersect，不经过 inRange，valueMin/valueMax
            // 依然不参与 intersect 的判定——Ruling 23 关于"判定与上下限解耦"的部分不变，只有 value 的取值改了
            if (bFoundIntersect) dValue = 1.0;
        }
    } else if (strM == QStringLiteral("signed")) {
        if (b.strKind != QStringLiteral("line") || a.strKind == QStringLiteral("line")) return typeErr("point/circle", "line");
        // 20260906 ZJH Minor 3（Ruling 40）：signed 原来只用圆心、不减半径——kindA=circle 时结果其实是「圆心到线」
        // 而不是「圆周到线」，跟 distance 度量的圆-线公式（|垂距|−r）读数对不上，同一个圆算出两个不同口径的数。
        // 改成到圆周的带符号距离：d=圆心到线的带符号垂距，沿 d 的符号方向（离圆心更远的那一侧）退半径 r；
        // a.dRadius 对点恒为 0，这条公式对点天然退化成原来的写法，不必按 kind 分支。d==0（圆心正好在线上）时
        // 符号方向没有意义，按 +1 处理退出 −r——圆心在线上意味着线已经贯穿整个圆，与 distance 圆-线
        // 「负值=线穿透圆」是同一套约定，只是这里保留符号而不取 abs
        const double dCenter = signedDistToLine(a.dRow, a.dCol, b);
        const double dSign = (dCenter < 0.0) ? -1.0 : 1.0;
        dValue = dCenter - dSign * a.dRadius;
    } else if (strM == QStringLiteral("concentric")) {
        if (a.strKind == QStringLiteral("line") || b.strKind == QStringLiteral("line")) return typeErr("point/circle", "point/circle");
        dValue = std::hypot(b.dRow - a.dRow, b.dCol - a.dCol);
    } else if (strM == QStringLiteral("parallel") || strM == QStringLiteral("perpendicular")) {
        // 20260913 ZJH M6b / A-18 形位公差。两条都出**长度**（px）而不是角度，理由值得写清楚：
        // 图纸上的平行度/垂直度本来就是长度公差——「被测要素必须位于距离为 t 的两平行平面之间」。
        // 报角度的话，同一个 0.1° 的偏差，在 20 px 的短边上只差 0.03 px（完全无所谓），
        // 在 500 px 的长边上差 0.87 px（可能就超差了），一个角度数字说不清到底合不合格。
        // 出长度就天然包含了「在多长的范围上偏这么多」，与图纸同一口径，也便于 A-19 落地后直接换成 mm。
        //   · 平行度 = A 的两端点到 B 的**带符号**垂距之差的绝对值 = 这段长度上间隙变化了多少；
        //   · 垂直度 = A 的方向向量在 B 的方向上的投影长度 = A 偏离「B 的垂线」在这段长度上差了多少。
        // 两者都在理想时为 0，都随 A 的长度线性放大——所以示教时 A 要取图纸指定的那一段长度。
        if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
        double dUr = 0, dUc = 0, dLenB = 0;
        if (!unitDir(b, &dUr, &dUc, &dLenB)) {
            ctx.strError = QStringLiteral("元素 B 退化成一点，没有方向");   // dValue 保持 NaN ⇒ 判不合格
        } else if (strM == QStringLiteral("parallel")) {
            dValue = std::abs(signedDistToLine(a.dR1, a.dC1, b) - signedDistToLine(a.dR2, a.dC2, b));
        } else {
            dValue = std::abs((a.dR2 - a.dR1) * dUr + (a.dC2 - a.dC1) * dUc);
        }
    } else if (strM == QStringLiteral("midpoint") || strM == QStringLiteral("lineThrough")
               || strM == QStringLiteral("perpLine") || strM == QStringLiteral("paraLine")
               || strM == QStringLiteral("bisector")) {
        // 20260913 ZJH M6b / A-14 几何构造。共同约定（与 intersect 的 Ruling 26 一脉相承）：
        // 构造没有标量可判，所以 dValue 在**构造成功时取 1.0**、失败时留 NaN。
        // 1.0 而不是 0.0 也不是 NaN 的理由照抄那条裁定：界面有一条交叉验证不变量「NaN 永远不能显示绿」
        //（CheckItemRows.cpp），dValue 恒 NaN 会让构造成功的行被强制标红、与 ok=true 自相矛盾；
        // 取 0.0 又会被误读成「量出来的真实值是零」
        const QPointF ptA = repPoint(a), ptB = repPoint(b);
        if (strM == QStringLiteral("midpoint")) {
            // 中点对三种元素都有定义（线取自身中点），所以不限类型——两个孔心的中点、
            // 一条边与一个孔心的中点，现场都用得上
            dRow = (ptA.y() + ptB.y()) * 0.5;
            dCol = (ptA.x() + ptB.x()) * 0.5;
            bConstructed = finitePt(dRow, dCol);
        } else if (strM == QStringLiteral("lineThrough")) {
            if (a.strKind == QStringLiteral("line") || b.strKind == QStringLiteral("line")) return typeErr("point/circle", "point/circle");
            // 两点重合 ⇒ 方向没有定义，构造失败（不是判 NG 的"业务"失败，但也不该硬造一条线出来）
            if (std::hypot(ptB.y() - ptA.y(), ptB.x() - ptA.x()) > 1e-9) {
                dL1r = ptA.y(); dL1c = ptA.x(); dL2r = ptB.y(); dL2c = ptB.x();
                bConstructed = finitePt(dL1r, dL1c) && finitePt(dL2r, dL2c);
            } else ctx.strError = QStringLiteral("两个点重合，构不出直线");
        } else if (strM == QStringLiteral("perpLine") || strM == QStringLiteral("paraLine")) {
            if (a.strKind == QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("point/circle", "line");
            double dUr = 0, dUc = 0, dLenB = 0;
            if (!unitDir(b, &dUr, &dUc, &dLenB)) {
                ctx.strError = QStringLiteral("元素 B 退化成一点，没有方向");
            } else {
                // 构造出的线段**以 A 为中心、长度取 B 的长度**：以 A 为中心是因为"过点作线"里那个点
                // 是主角（垂足在哪由 B 决定，不该让线段一头长一头短）；长度取 B 是为了在画面上与 B 可比，
                // 也让下游拿它当元素时两条线的量程一致。方向：平行线取 B 的方向，垂线取 B 的法向 (−Uc, Ur)
                const double dHalf = dLenB * 0.5;
                const double dDr = (strM == QStringLiteral("paraLine")) ? dUr : -dUc;
                const double dDc = (strM == QStringLiteral("paraLine")) ? dUc : dUr;
                dL1r = ptA.y() - dHalf * dDr; dL1c = ptA.x() - dHalf * dDc;
                dL2r = ptA.y() + dHalf * dDr; dL2c = ptA.x() + dHalf * dDc;
                bConstructed = finitePt(dL1r, dL1c) && finitePt(dL2r, dL2c);
            }
        } else {   // bisector：角平分线
            if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
            double dAr = 0, dAc = 0, dLenA = 0, dBr = 0, dBc = 0, dLenB = 0;
            double dIR = dNaN, dIC = dNaN;
            if (!unitDir(a, &dAr, &dAc, &dLenA) || !unitDir(b, &dBr, &dBc, &dLenB)) {
                ctx.strError = QStringLiteral("有一条线退化成一点，没有方向");
            } else if (!lineIntersection(a, b, &dIR, &dIC) || !finitePt(dIR, dIC)) {
                // 平行（含上游 NaN，lineIntersection 是 fail-closed 的）⇒ 没有顶点可平分
                ctx.strError = QStringLiteral("两条线平行或上游无效，没有交点可平分");
            } else {
                // 20260913 ZJH 一条**无向**直线有两个方向，于是两条线之间有两条互相垂直的平分线。
                // 取哪一条必须说死，否则同一组输入在方向偶然翻转时会跳到另一条上——
                // 约定取**锐角平分线**：先把 B 的方向翻到与 A 同侧（点积 ≥ 0），再取两单位向量之和。
                // 这个选择是稳定的（不依赖上游端点谁先谁后），也是现场说「角平分线」时默认的那一条
                const double dSign = (dAr * dBr + dAc * dBc >= 0.0) ? 1.0 : -1.0;
                double dDr = dAr + dSign * dBr, dDc = dAc + dSign * dBc;
                const double dNorm = std::hypot(dDr, dDc);
                if (dNorm > 1e-12) {
                    dDr /= dNorm; dDc /= dNorm;
                    const double dHalf = (dLenA + dLenB) * 0.25;   // 两线长度的平均的一半
                    dL1r = dIR - dHalf * dDr; dL1c = dIC - dHalf * dDc;
                    dL2r = dIR + dHalf * dDr; dL2c = dIC + dHalf * dDc;
                    dRow = dIR; dCol = dIC;   // 顺带把顶点也发出去，下游常要用它
                    bConstructed = true;
                } else ctx.strError = QStringLiteral("两条线反向重合，平分线没有定义");
            }
        }
        if (bConstructed) dValue = 1.0;
    } else {   // distance：按 A/B 的类型组合分派，点/圆×点/圆、线×线、点/圆×线（含圆-线）三条公式覆盖全部组合，无类型限制
        const bool bALine = a.strKind == QStringLiteral("line");
        const bool bBLine = b.strKind == QStringLiteral("line");
        if (bALine && bBLine) {
            // 线线：A 起点到 B 的垂距，不取绝对值——两线不平行时该值无物理意义，但仍照算，由用户负责
            dValue = signedDistToLine(a.dR1, a.dC1, b);
        } else if (!bALine && !bBLine) {
            // 20260905 ZJH 评审 Important 3（Ruling 24）：点/圆 × 点/圆——中心距减两半径，**带符号**，
            // 撤销了原来套在外层的 abs。点半径为 0，这一条公式天然覆盖点点/点圆/圆圆三种情形，不必分支：
            // 点点两半径都是 0，hypot 本身非负，摘不摘 abs 结果一样，不受影响；点圆退化成"到圆周的带符号
            // 距离"，负值 = 点在圆内；圆圆负值 = 两圆重叠。不取 abs 的原因：套 abs 会把"重叠"这个真实的
            // 负值伪装成正的间隙——两个重叠 5 的孔，abs 会显示间隙 +5，把该判 NG 的重叠孔判成合格，
            // 是要命的假合格；不摘 abs，重叠孔如实显示 -5，配合 valueMin=0 之类的下限就能正确判 NG
            dValue = std::hypot(b.dRow - a.dRow, b.dCol - a.dCol) - a.dRadius - b.dRadius;
        } else {
            // 20260905 ZJH 点/圆 × 线（任一顺序）：圆心到线的垂距绝对值减半径，可为负表示线穿过圆。
            // 点视为半径 0 的圆在这里天然退化成"点线：垂距的绝对值"，所以点-线与圆-线不必分两条分支——
            // 按数学结构组织，不为了对齐度量表的分类去拆分支。评审裁定：原度量表漏列了圆-线这一条
            // （不是有意排除），已按「|点线垂距(圆心,线)| − r」补上，A/B 顺序不影响结果（下面统一按
            // 谁是线取出 line/circleLike）。
            // 20260905 ZJH 评审 Important 3（Ruling 24）补记：这里对垂距取 abs、上面圆-圆那条不取 abs，
            // 两者看似矛盾，其实是同一套"负值=穿透/重叠"的带符号约定在不同几何结构下的自然形状——
            // 垂距是"点到无穷直线的有向距离"，本身已经用符号区分了线的两侧，取 abs 只是把"在哪一侧"这个
            // 与本度量无关的信息丢掉，只留"多远"，再减半径后负值仍然如实表示"线穿进圆内部多深"；
            // 圆-圆的 hypot(中心距) 从定义上就是非负标量，没有"在哪一侧"可丢，外层 abs 只会把重叠的负值
            // 拗成正的假间隙。两条分支的 abs 用法各自成立、互不冲突，不能因为"看着像"就统一成同一种写法
            const GeoElem& line       = bALine ? a : b;
            const GeoElem& circleLike = bALine ? b : a;
            dValue = std::abs(signedDistToLine(circleLike.dRow, circleLike.dCol, line)) - circleLike.dRadius;
        }
    }
    // 20260905 ZJH 评审 Important 2（Ruling 23）：intersect 的 ok 不走 inRange——它是本度量自己的业务谓词
    // （有没有求到交点），不是对 NaN 的特判分支，直接取 bFoundIntersect 就是这条评审明确允许的写法。
    // 其余度量维持原样：dValue 与 valueMin/valueMax 一起过 inRange（NaN 恒不在范围内）
    const bool bIsIntersect = strM == QStringLiteral("intersect");
    // 20260913 ZJH M6b / A-14：五项构造与 intersect 同一条路子——它们的合格谓词是「构造出来没有」，
    // 不经过 inRange，valueMin/valueMax 不参与（提示里已经写明）
    const bool bIsConstruct = strM == QStringLiteral("midpoint") || strM == QStringLiteral("lineThrough")
                           || strM == QStringLiteral("perpLine") || strM == QStringLiteral("paraLine")
                           || strM == QStringLiteral("bisector");
    const bool bOk = bIsIntersect ? bFoundIntersect
                   : bIsConstruct ? bConstructed
                                  : abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
    const abi::OverlayColor colMeasure = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
    QVector<abi::OverlayItem> ov;
    // 20260906 ZJH Important 1（Ruling 38）：NaN 元素不推叠加，理由见上面 finite() 的注释
    if (finite(a)) ov += elemOverlay(a, abi::OverlayColor::Info);
    if (finite(b)) ov += elemOverlay(b, abi::OverlayColor::Info);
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
        // 20260906 ZJH Important 1（Ruling 38）：两端点任一非有限（上游 NaN 顺传到端点或垂足）就跳过，不画半截线
        if (finitePt(ptA.y(), ptA.x()) && finitePt(ptB.y(), ptB.x())) {
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure; seg.pts = {ptA, ptB};
            ov.push_back(seg);
        }
    } else if (strM == QStringLiteral("angle")) {
        double dIR = dNaN, dIC = dNaN;
        // 20260906 ZJH Important 1（Ruling 38）：锚点非有限也跳过（fail-closed 的 lineIntersection 正常情况下
        // 已经把 NaN 输入挡在「无解」分支，这里的 finitePt 是双保险，不因为「看似不会发生」就省掉）
        if (lineIntersection(a, b, &dIR, &dIC) && finitePt(dIR, dIC)) {
            abi::OverlayItem arc; arc.kind = abi::OverlayKind::Polyline; arc.color = colMeasure;
            arc.pts = arcPoints(dIR, dIC, dRA, dCA, dRB, dCB);
            ov.push_back(arc);
        }   // 平行：没有交点可锚，弧线跳过不画，不影响判定
    } else if (bIsIntersect && bFoundIntersect && finitePt(dRow, dCol)) {
        ov += crossOverlay(dRow, dCol, colMeasure);
    } else if (strM == QStringLiteral("parallel") || strM == QStringLiteral("perpendicular")) {
        // 20260913 ZJH 形位公差画的是「量在哪一段上」：A 的两个端点各自向 B 引垂线。
        // 两条垂足连线之间的那段 B，就是这条公差覆盖的长度——现场据此判断示教的段取对没有
        for (int i = 0; i < 2; ++i) {
            const double dPr = (i == 0) ? a.dR1 : a.dR2, dPc = (i == 0) ? a.dC1 : a.dC2;
            const QPointF ptFoot = footOnLine(dPr, dPc, b);
            if (!finitePt(dPr, dPc) || !finitePt(ptFoot.y(), ptFoot.x())) continue;
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure;
            seg.pts = {QPointF(dPc, dPr), ptFoot};
            ov.push_back(seg);
        }
    } else if (bIsConstruct && bConstructed) {
        // 构造出来的线画成一段（判定色），构造出来的点画成十字。两者不会同时有：
        // 中点只出点，另外四项出线（角平分线**两个都出**——它顺带把顶点也发了，画出来正好标明"平分的是哪个角"）
        if (finitePt(dL1r, dL1c) && finitePt(dL2r, dL2c)) {
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure;
            seg.pts = {QPointF(dL1c, dL1r), QPointF(dL2c, dL2r)};
            ov.push_back(seg);
        }
        if (finitePt(dRow, dCol)) ov += crossOverlay(dRow, dCol, colMeasure);
    }
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});
    table.setScalar(ctx.strNode, QStringLiteral("row1"), {dL1r});
    table.setScalar(ctx.strNode, QStringLiteral("col1"), {dL1c});
    table.setScalar(ctx.strNode, QStringLiteral("row2"), {dL2r});
    table.setScalar(ctx.strNode, QStringLiteral("col2"), {dL2c});
    abi::CheckItem item;
    // 20260905 ZJH 评审 Important 2（Ruling 23）+ Ruling 26：intersect 的 CheckItem 单独处理——名字改
    // 「交点个数」（不再是笼统的「度量」，也不是 Ruling 23 最初定的「交点」；dValue 现在真的是个数
    // ——见上面 intersect 分支 dValue=1.0 的注释，Ruling 26——叫「交点个数」跟这个数字对得上，操作员
    // 在检查项面板里看到"交点个数 1.000/ok=绿"或"交点个数 —（NaN）/ok=红"都读得懂，不会误读成零值测量）。
    // dMin/dMax 固定用哨兵 ∓1e9（无论用户在 valueMin/valueMax 里填了什么，intersect 不看这两个参数，
    // 界面按 unlimited() 识别哨兵会显示"不限"，不会把用户填的无关数字晃给操作员看，见 CheckItemRows.cpp 的
    // formatRange() 里的 unlimited() 用法）
    // 20260913 ZJH 构造那一族的检查项名叫「构造成功」，dValue 是 1.0/NaN（理由同交点，见上面的 Ruling 26 注释）；
    // 上下限固定用哨兵 ∓1e9，界面按 unlimited() 显示"不限"，不把用户填的无关数字晃给操作员看
    item.strName = bIsIntersect ? QStringLiteral("交点个数")
                 : bIsConstruct ? QStringLiteral("构造成功")
                                : QStringLiteral("度量");
    item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
    item.dValue = dValue;
    item.dMin = (bIsIntersect || bIsConstruct) ? -1e9 : m_params.valueMin();
    item.dMax = (bIsIntersect || bIsConstruct) ? 1e9 : m_params.valueMax();
    item.bOk = bOk;
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    return abi::ToolStatus::Ok;
}
}
