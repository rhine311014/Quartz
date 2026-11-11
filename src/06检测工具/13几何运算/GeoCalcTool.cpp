#include "GeoCalcTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <memory>   // 20261111 ZJH 校正图换算的 unique_ptr
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260905 ZJH 一个几何元素的统一表示：点只用 dRow/dCol；圆多一个 dRadius；线用四个端点坐标。
// 三种形态塞一个结构而不是继承体系——这是纯数据，虚函数只会让调用点变复杂
struct GeoElem {
    QString strKind;  // 20261031 ZJH 元素类型：point / line / circle
    double  dRow = 0, dCol = 0, dRadius = 0;                     // point / circle
    double  dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;                  // line
    bool    bMissed = false;  // 20261110 ZJH 来源是卡尺且这一轮没抓到边（坐标是 NaN）；别的来源恒为假
    bool    bSingleEdge = false;  // 20261111 ZJH 来源是单边模式的卡尺、却要了第二边 / 两边中点（它只有第一边）；别的情形恒为假
};
// 20260928 ZJH ⑤a：读上游数值字段的 readOne 合进 ToolHelpers.h 的 readNumber（与像素转物理、位置修正三份合一，口径逐字相同，
// 多了「多值」一档：这里读的 row/col/radius/row1…col2 全仓都是单值，那一档实际走不到，合一是为了只剩一份口径）
// 20261110 ZJH 上游是不是卡尺：卡尺不出 row/col（点）也不出 row1..col2（线），只出 edge1Row 等边坐标。
// 键是否存在以本轮已写进结果表为准（卡尺每轮开头就把边坐标预写成 NaN，没抓到边也在）；圆没有卡尺来源
bool isCaliperSource(const abi::ResultTable& table, const QString& strNode, const QString& strKind) {
    if (strKind == QStringLiteral("circle")) return false;  // 20261110 ZJH 卡尺抓的是边，不当圆
    const bool bOwnKeys = strKind == QStringLiteral("line")  // 20261110 ZJH 线看 row1，点看 row：自己有这些键就按老办法读（拟合直线、构造出的点线等）
                              ? table.hasScalar(abi::ResultTable::keyOf(strNode, QStringLiteral("row1")))
                              : table.hasScalar(abi::ResultTable::keyOf(strNode, QStringLiteral("row")));
    return !bOwnKeys && table.hasScalar(abi::ResultTable::keyOf(strNode, QStringLiteral("edge1Row")));  // 20261110 ZJH 没有自己的键、有卡尺的边坐标才算
}
// 20261110 ZJH 读卡尺的一个边点：edge1 / edge2 / mid（两边中点）。NaN 原样带出（没抓到边由调用方按 bMissed 报）
// 20261111 ZJH pSingleEdge：要第二边 / 中点时，第一边量到了而第二边是 NaN——边对模式量到边是两条一起写的，只有单边模式会出现这种组合，据此认出「单边模式」
bool readCaliperPoint(const abi::ResultTable& table, const QString& strNode, const QString& strEdge, double* pRow, double* pCol, QString* pErr, bool* pSingleEdge = nullptr) {
    double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;  // 20261110 ZJH 两条边的行列
    if (pSingleEdge) *pSingleEdge = false;  // 20261111 ZJH 先当不是
    // 20261110 ZJH 第一边总要读（单边模式下它就是唯一的边）
    if (!readNumber(table, strNode, QStringLiteral("edge1Row"), &dR1, pErr) || !readNumber(table, strNode, QStringLiteral("edge1Col"), &dC1, pErr)) return false;
    if (strEdge == QStringLiteral("edge1")) { *pRow = dR1; *pCol = dC1; return true; }  // 20261110 ZJH 第一边：就是它
    // 20261110 ZJH 第二边与中点都要第二条边的坐标（单边模式它是 NaN，随后按没抓到边报）
    if (!readNumber(table, strNode, QStringLiteral("edge2Row"), &dR2, pErr) || !readNumber(table, strNode, QStringLiteral("edge2Col"), &dC2, pErr)) return false;
    // 20261111 ZJH 第一边量到了、第二边却是 NaN：单边模式的卡尺（它只写第一边）
    if (pSingleEdge) *pSingleEdge = std::isfinite(dR1) && std::isfinite(dC1) && !std::isfinite(dR2) && !std::isfinite(dC2);
    if (strEdge == QStringLiteral("edge2")) { *pRow = dR2; *pCol = dC2; return true; }  // 20261110 ZJH 第二边
    *pRow = (dR1 + dR2) * 0.5; *pCol = (dC1 + dC2) * 0.5;  // 20261110 ZJH 两边中点
    return true;  // 20261110 ZJH 中点读齐了
}
// 20261110 ZJH 把卡尺当线读：过边点、方向垂直于量测方向（卡尺输出 edgeDirRow/edgeDirCol 单位向量），线段取边点两侧各一个半长
bool readCaliperLine(const abi::ResultTable& table, const QString& strNode, const QString& strEdge, GeoElem* pOut, QString* pErr) {
    double dRow = 0, dCol = 0, dDirR = 0, dDirC = 0, dHalf = 0;  // 20261110 ZJH 边点、边线方向、半长
    if (!readCaliperPoint(table, strNode, strEdge, &dRow, &dCol, pErr, &pOut->bSingleEdge)) return false;  // 20261110 ZJH 边点读不到：接线错误
    if (!readNumber(table, strNode, QStringLiteral("edgeDirRow"), &dDirR, pErr) || !readNumber(table, strNode, QStringLiteral("edgeDirCol"), &dDirC, pErr)
        || !readNumber(table, strNode, QStringLiteral("edgeHalfLen"), &dHalf, pErr)) return false;  // 20261110 ZJH 方向与半长读不到：接线错误
    pOut->dR1 = dRow - dDirR * dHalf; pOut->dC1 = dCol - dDirC * dHalf;  // 20261110 ZJH 线起点：边点往反方向走半个边长
    pOut->dR2 = dRow + dDirR * dHalf; pOut->dC2 = dCol + dDirC * dHalf;  // 20261110 ZJH 线终点：边点往正方向走半个边长
    return true;  // 20261110 ZJH 线读齐了
}
bool readElem(const abi::ResultTable& table, const QString& strNode, const QString& strKind, const QString& strEdge, GeoElem* pOut, QString* pErr) {
    pOut->strKind = strKind;  // 20261031 ZJH 先记下类型，叠加与类型检查要用
    if (isCaliperSource(table, strNode, strKind)) {  // 20261110 ZJH 上游是卡尺：取它抓到的边点 / 边线
        if (strKind == QStringLiteral("line")) {  // 20261110 ZJH 当线：边线
            if (!readCaliperLine(table, strNode, strEdge, pOut, pErr)) return false;  // 20261110 ZJH 读不到是接线错误
            pOut->bMissed = !(std::isfinite(pOut->dR1) && std::isfinite(pOut->dC1) && std::isfinite(pOut->dR2) && std::isfinite(pOut->dC2));  // 20261110 ZJH 有 NaN = 没抓到边
        } else {  // 20261110 ZJH 当点：边点
            if (!readCaliperPoint(table, strNode, strEdge, &pOut->dRow, &pOut->dCol, pErr, &pOut->bSingleEdge)) return false;  // 20261110 ZJH 读不到是接线错误
            pOut->dRadius = 0.0;  // 20261110 ZJH 点：半径记 0
            pOut->bMissed = !(std::isfinite(pOut->dRow) && std::isfinite(pOut->dCol));  // 20261110 ZJH NaN = 没抓到边
        }
        return true;  // 20261110 ZJH 卡尺来源读完（NaN 顺着往下传，由 run 报错）
    }
    if (strKind == QStringLiteral("line"))  // 20261031 ZJH 线：读两端点四个坐标，任一读不到即失败
        return readNumber(table, strNode, QStringLiteral("row1"), &pOut->dR1, pErr)
            && readNumber(table, strNode, QStringLiteral("col1"), &pOut->dC1, pErr)
            && readNumber(table, strNode, QStringLiteral("row2"), &pOut->dR2, pErr)
            && readNumber(table, strNode, QStringLiteral("col2"), &pOut->dC2, pErr);
    if (!readNumber(table, strNode, QStringLiteral("row"), &pOut->dRow, pErr)) return false;  // 20261031 ZJH 点与圆：先读中心行
    if (!readNumber(table, strNode, QStringLiteral("col"), &pOut->dCol, pErr)) return false;  // 20261031 ZJH 再读中心列
    // 20260905 ZJH 点视为半径 0 的圆：同心度等度量对点和圆可以走同一条公式，不必分支
    if (strKind == QStringLiteral("circle")) return readNumber(table, strNode, QStringLiteral("radius"), &pOut->dRadius, pErr);
    pOut->dRadius = 0.0;  // 20261031 ZJH 点：半径记 0
    return true;          // 20261031 ZJH 点读齐了
}
// 20260905 ZJH 点到无穷直线的带符号垂距：叉积除以线长。线退化成一点（长度 0）时返回 NaN 而不是除零。
// 正负号约定（图像坐标系 row 向下、col 向右）：以线的方向向量 (line.dR2-dR1, line.dC2-dC1) 为「行进方向」，
// 点落在行进方向左侧（row 更小的一侧）时结果为正，右侧（row 更大的一侧）为负。例：线 (150,0)→(150,200)
// 方向沿 +col（水平向右）；点 (100,100) 的 row=100 比线的 150 小，在行进方向左侧，量出 +50；点 (200,100)
// 的 row=200 比 150 大，在右侧，量出 -50——这两个数字就是 TestGeoCalc.cpp 里 signed 正负号用例钉死的值
double signedDistToLine(double dRow, double dCol, const GeoElem& line) {
    const double dDR = line.dR2 - line.dR1, dDC = line.dC2 - line.dC1;  // 20261031 ZJH 线的方向向量（行、列分量）
    const double dLen = std::hypot(dDR, dDC);  // 20261031 ZJH 线段长度
    if (!(dLen > 1e-12)) return std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 线退化成一点：没有方向，返回 NaN
    return ((dCol - line.dC1) * dDR - (dRow - line.dR1) * dDC) / dLen;     // 20261031 ZJH 叉积除以线长：带符号垂距
}
// 20260905 ZJH 点到无穷直线的垂足（用于 distance/signed 叠加的连接线段一端）：t 沿方向向量投影，
// 线退化成一点（长度平方约 0）时垂足就取线本身那一点，不除零
QPointF footOnLine(double dRow, double dCol, const GeoElem& line) {
    const double dDR = line.dR2 - line.dR1, dDC = line.dC2 - line.dC1;  // 20261031 ZJH 线的方向向量
    const double dLen2 = dDR * dDR + dDC * dDC;  // 20261031 ZJH 方向向量长度的平方
    if (!(dLen2 > 1e-24)) return QPointF(line.dC1, line.dR1);           // 20261031 ZJH 线退化成一点：垂足取线的起点
    const double dT = ((dRow - line.dR1) * dDR + (dCol - line.dC1) * dDC) / dLen2;  // 20261031 ZJH 点在方向向量上的投影参数
    return QPointF(line.dC1 + dT * dDC, line.dR1 + dT * dDR);                       // 20261031 ZJH 垂足坐标（列为 x、行为 y）
}
// 20260905 ZJH 两条无穷直线的交点：叉积绝对值 < 1e-9 视为平行判无解。angle 测量画弧锚点与 intersect
// 测量本身共用这一个函数，避免同一套叉积代数抄两遍
bool lineIntersection(const GeoElem& a, const GeoElem& b, double* pRow, double* pCol) {
    const double dRA = a.dR2 - a.dR1, dCA = a.dC2 - a.dC1;  // 20261031 ZJH A 的方向向量
    const double dRB = b.dR2 - b.dR1, dCB = b.dC2 - b.dC1;  // 20261031 ZJH B 的方向向量
    const double dCross = dRA * dCB - dCA * dRB;            // 20261031 ZJH 两方向的叉积，接近 0 即平行
    // 20260905 ZJH 评审 Important 1（Ruling 22）：fail-closed 写法——判据取反用 `!(>=)`，不是把 `<` 简单地
    // 加个 `!`（那等价变换对普通数值没问题，但这里是刻意为 NaN 选边）。dCross 若因上游端点是 NaN 而是 NaN，
    // `NaN < 1e-9` 是 false（原写法据此判"不平行"，落进下面解方程的分支，用 NaN 算出 NaN 的 row/col，
    // 但外层的 value 之前被误设成常数，导致 NaN 输入被判定"合格"——这是修复前的真实 bug）；
    // `NaN >= 1e-9` 同样是 false，取反后 `!(NaN>=1e-9)` 为 true，让 NaN 和真正的平行一样落进「无解」分支
    // 返回 false。不需要额外 std::isnan 特判——NaN 走安全分支是比较运算符本身的语义决定的，不是分支硬编码出来的
    if (!(std::abs(dCross) >= 1e-9)) return false;
    const double dT = (dCB * (b.dR1 - a.dR1) - dRB * (b.dC1 - a.dC1)) / dCross;  // 20261031 ZJH 交点在 A 上的参数位置
    *pRow = a.dR1 + dT * dRA;  // 20261031 ZJH 交点行
    *pCol = a.dC1 + dT * dCA;  // 20261031 ZJH 交点列
    return true;               // 20261031 ZJH 求到交点
}
// 20260905 ZJH 小十字（两段折线画出「+」）：kind=点的元素与 intersect 的交点标记共用这一个画法
QVector<abi::OverlayItem> crossOverlay(double dRow, double dCol, abi::OverlayColor color) {
    constexpr double dHalf = 8.0;  // 20261031 ZJH 十字的半臂长 8 px
    abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = color;  // 20261031 ZJH 横的一笔
    h.pts = {QPointF(dCol - dHalf, dRow), QPointF(dCol + dHalf, dRow)};        // 20261031 ZJH 从左到右
    abi::OverlayItem v; v.kind = abi::OverlayKind::Polyline; v.color = color;  // 20261031 ZJH 竖的一笔
    v.pts = {QPointF(dCol, dRow - dHalf), QPointF(dCol, dRow + dHalf)};        // 20261031 ZJH 从上到下
    return {h, v};  // 20261031 ZJH 交回两笔
}
// 20260905 ZJH 参与运算的元素本体：线画两端点连线、圆画 Circle、点画小十字——现场排查接线错误的主要手段，
// 恒定用 Info 色（是否合格由「度量本身」那一笔的颜色表达，元素本体只负责画的是谁）
QVector<abi::OverlayItem> elemOverlay(const GeoElem& e, abi::OverlayColor color) {
    if (e.strKind == QStringLiteral("line")) {  // 20261031 ZJH 线：画两端点连线
        abi::OverlayItem it; it.kind = abi::OverlayKind::Polyline; it.color = color;  // 20261031 ZJH 折线一段
        it.pts = {QPointF(e.dC1, e.dR1), QPointF(e.dC2, e.dR2)};                      // 20261031 ZJH 两端点（列为 x、行为 y）
        return {it};  // 20261031 ZJH 交回这一笔
    }
    if (e.strKind == QStringLiteral("circle")) {  // 20261031 ZJH 圆：画圆
        abi::OverlayItem it; it.kind = abi::OverlayKind::Circle; it.color = color;  // 20261031 ZJH 圆形叠加
        it.dRow = e.dRow; it.dCol = e.dCol; it.dRadius = e.dRadius;                 // 20261031 ZJH 圆心与半径
        return {it};  // 20261031 ZJH 交回这一笔
    }
    return crossOverlay(e.dRow, e.dCol, color);   // point
}
// 20260905 ZJH 夹角弧线：在两线交点处画一段小圆弧近似夹角（OverlayKind 没有专门的 Arc，折线逼近）。
// 两个方向差 180° 是同一条线，取补角折到 [-90°,90°] 范围内扫，避免弧线绕远路；
// 两线平行时没有交点可锚，调用方跳过不画，不影响判定——纯装饰性叠加
QVector<QPointF> arcPoints(double dRow, double dCol, double dRA, double dCA, double dRB, double dCB) {
    constexpr double kPi = 3.14159265358979323846;   // MSVC 默认不给 M_PI
    constexpr double dRadius = 20.0;                 // 20261031 ZJH 弧的半径 20 px
    const double dA0 = std::atan2(dRA, dCA);         // 20261031 ZJH A 方向的角度，弧从这里起
    double dDiff = std::atan2(dRB, dCB) - dA0;       // 20261031 ZJH B 相对 A 转过的角度
    while (dDiff > kPi) dDiff -= 2 * kPi;            // 20261031 ZJH 大于 π 时减一圈
    while (dDiff < -kPi) dDiff += 2 * kPi;           // 20261031 ZJH 小于 -π 时加一圈
    if (dDiff > kPi / 2.0) dDiff -= kPi; else if (dDiff < -kPi / 2.0) dDiff += kPi;  // 20261031 ZJH 超过正负 90° 取补角，弧走近路
    constexpr int nSeg = 10;  // 20261031 ZJH 折线分 10 段逼近
    QVector<QPointF> pts;     // 20261031 ZJH 弧上的点
    // 20261031 ZJH 从 A 方向均匀扫到 B 方向，含首尾共 11 个点
    for (int i = 0; i <= nSeg; ++i) {
        const double dA = dA0 + dDiff * (static_cast<double>(i) / nSeg);  // 20261031 ZJH 第 i 个点的角度
        pts.push_back(QPointF(dCol + dRadius * std::cos(dA), dRow + dRadius * std::sin(dA)));  // 20261031 ZJH 弧上一点（列为 x、行为 y）
    }
    return pts;  // 20261031 ZJH 交回弧上各点
}
// 20260906 ZJH 叠加只收有限坐标：上游拟合失败时元素是 NaN，HALCON 的 DispCircle(NaN) 会抛 #3510，
// 运行画面的 redraw 虽有顶层 catch，但 FlushBuffer 在其后，该帧就不上屏了——NG 帧冻在上一帧是现场最难查的表现。
// 六个 ROI 算子都守住了「NaN 不推叠加」（找圆 FindCircleTool::run 里 isnan(dRadius) 守着叠加那段是成例），几何运算不能破例
bool finite(const GeoElem& e) {
    if (e.strKind == QStringLiteral("line"))  // 20261031 ZJH 线：四个端点坐标都要有限
        return std::isfinite(e.dR1) && std::isfinite(e.dC1) && std::isfinite(e.dR2) && std::isfinite(e.dC2);
    if (e.strKind == QStringLiteral("circle"))               // 20261031 ZJH 圆：圆心与半径都要有限
        return std::isfinite(e.dRow) && std::isfinite(e.dCol) && std::isfinite(e.dRadius);
    return std::isfinite(e.dRow) && std::isfinite(e.dCol);   // point
}
// 20261031 ZJH 一个点的行列都有限才算有效
bool finitePt(double dRow, double dCol) { return std::isfinite(dRow) && std::isfinite(dCol); }

// 20260913 ZJH M6b / A-14：元素的**代表点**。点用自身、圆用圆心、线用两端点的中点。
// 中点与两点构线要拿它当输入，「圆心的中点」「两个圆心的连线」都是现场常用的构造
// （两个定位孔连线定方向，是最常见的一种人工基准）
QPointF repPoint(const GeoElem& e) {
    // 20261031 ZJH 线：取两端点的中点
    if (e.strKind == QStringLiteral("line")) return QPointF((e.dC1 + e.dC2) * 0.5, (e.dR1 + e.dR2) * 0.5);
    return QPointF(e.dCol, e.dRow);  // 20261031 ZJH 点与圆：取中心
}
// 20260913 ZJH 线的单位方向向量（row, col 两个分量）。线退化成一点时返回 false，调用方按"构造失败"处理
bool unitDir(const GeoElem& line, double* pUr, double* pUc, double* pLen) {
    const double dR = line.dR2 - line.dR1, dC = line.dC2 - line.dC1;  // 20261031 ZJH 方向向量（行、列分量）
    const double dLen = std::hypot(dR, dC);  // 20261031 ZJH 线段长度
    if (!(dLen > 1e-12)) return false;       // 20261031 ZJH 退化成一点：没有方向
    *pUr = dR / dLen; *pUc = dC / dLen; *pLen = dLen;                 // 20261031 ZJH 单位化后的行、列分量与原长度
    return true;  // 20261031 ZJH 方向可用
}
// 20261111 ZJH 哪些度量是长度类：unit=mm 只对它们生效（距离 / 垂距 / 同心度 / 平行度 / 垂直度）；夹角、交点与五项构造不受 unit 影响
bool isLengthMeasure(const QString& strM) {
    return strM == QStringLiteral("distance") || strM == QStringLiteral("signed") || strM == QStringLiteral("concentric")
        || strM == QStringLiteral("parallel") || strM == QStringLiteral("perpendicular");  // 20261111 ZJH 五项长度类
}
// 20261111 ZJH 把一个元素从像素换到世界坐标（mm）——先换算再做几何运算，不是事后「像素距离 × 比例」：点取自身、圆取圆心并按两对对径弦换半径、
// 线取两端点，全部走「像素转物理」同一套（ToolHelpers.h 的 exactCircleDiameterMm 与 ICalibView::pixelToWorldMm）。
// 世界 X（沿列）放进 dCol 槽、世界 Y（沿行）放进 dRow 槽，下面沿用 (行, 列) 的几何公式，轴向与像素一致。
// 坐标不是有限数（上游没量到）的原样留着 NaN，由后面的算术顺成 NaN；有限却映不到世界平面的返回假，*pBadRow / *pBadCol 写出那个像素点
bool elemToWorldMm(const abi::ICalibView& calib, GeoElem* pE, double* pBadRow, double* pBadCol) {
    // 20261111 ZJH 映一个像素点：成功写 (Y, X) 进 (*pRow, *pCol)；非有限点原样放过；有限却映不到返回假
    auto fnMap = [&](double* pRow, double* pCol) {
        if (!std::isfinite(*pRow) || !std::isfinite(*pCol)) return true;  // 20261111 ZJH 没量到：留着 NaN
        double dX = 0.0, dY = 0.0;  // 20261111 ZJH 世界坐标（mm）
        if (!calib.pixelToWorldMm(*pRow, *pCol, &dX, &dY)) { *pBadRow = *pRow; *pBadCol = *pCol; return false; }  // 20261111 ZJH 映不到世界平面：记下问题点
        *pRow = dY;  // 20261111 ZJH 世界 Y（沿行）进行槽
        *pCol = dX;  // 20261111 ZJH 世界 X（沿列）进列槽
        return true;  // 20261111 ZJH 映好了
    };
    if (pE->strKind == QStringLiteral("line")) {  // 20261111 ZJH 线：两个端点各自映
        return fnMap(&pE->dR1, &pE->dC1) && fnMap(&pE->dR2, &pE->dC2);
    }
    if (pE->strKind == QStringLiteral("circle") && std::isfinite(pE->dRow) && std::isfinite(pE->dCol) && std::isfinite(pE->dRadius)) {  // 20261111 ZJH 圆：先换半径（要用像素圆心）
        double dDiaMm = 0.0;  // 20261111 ZJH 圆的真实直径（mm）
        if (!exactCircleDiameterMm(calib, pE->dRow, pE->dCol, pE->dRadius, &dDiaMm)) { *pBadRow = pE->dRow; *pBadCol = pE->dCol; return false; }  // 20261111 ZJH 圆周上的点映不到：记圆心
        pE->dRadius = 0.5 * dDiaMm;  // 20261111 ZJH 半径 = 直径的一半
    }
    return fnMap(&pE->dRow, &pE->dCol);  // 20261111 ZJH 点与圆：中心映到世界
}
// 20261111 ZJH 上游这一轮被跳过（条件没放行 / 逐个检测没有可测对象）时的说明；没被跳过返回空串。
// 引擎给这类节点写 <节点>.skipped 标记、不写任何测量字段——不单独认出来，调用方读不到 row 就会报「上游缺字段」，误导成接线错误
QString upstreamSkippedText(const abi::ResultTable& table, const QString& strNode) {
    if (!abi::isBranchSkipped(table, strNode)) return QString();  // 20261111 ZJH 没有跳过标记：正常
    if (abi::skipMarkerOf(table, strNode) == QLatin1String(abi::kSkipNoInstance)) {  // 20261111 ZJH 逐个检测的源这一件一个都没有
        return QCoreApplication::translate("GeoCalcTool", "上游节点「%1」这一轮没有可测对象（逐个检测的源「%2」这一件一个都没有），没有可用的值")
            .arg(strNode, abi::noInstanceSourceOf(table, strNode));
    }
    // 20261111 ZJH 条件没放行：这一轮没有运行
    return QCoreApplication::translate("GeoCalcTool", "上游节点「%1」这一轮没有运行（被条件跳过），没有可用的值").arg(strNode);
}
// 20261111 ZJH 上游节点这一轮在结果表里一个字段都没有（标量 / 图 / 坐标系都没有它的键）：被停用、或这一轮还没执行到它——引擎对停用节点什么都不写，不写 skipped 标记。
// 节点名为空（还没选）不算：交给 readElem 报「没填节点」。按键的最后一个点切出节点名、整段相等才算它的字段（节点名可以带点，同 ResultTable::removeNode 的口径）
bool upstreamHasNoField(const abi::ResultTable& table, const QString& strNode) {
    if (strNode.isEmpty()) return false;  // 20261111 ZJH 没选节点：不在这里判
    // 20261111 ZJH 逐个标量键看是不是这个节点的
    for (const QString& strKey : table.scalarKeys()) {
        const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));  // 20261111 ZJH 最后一个点：前面是节点名、后面是字段名
        if (nDot > 0 && QStringView(strKey).left(nDot) == strNode) return false;  // 20261111 ZJH 有它的字段：它这一轮跑过
    }
    // 20261111 ZJH 只写了图 / 坐标系的上游（标量表里没有）：常见的图像输出与基准键各看一个
    if (table.hasImage(abi::ResultTable::keyOf(strNode, QStringLiteral("image"))) || table.hasFrameMat(abi::ResultTable::keyOf(strNode, QStringLiteral("base")))) return false;
    return true;  // 20261111 ZJH 一个字段都没有
}
}
// 20261031 ZJH 声明输出字段：度量值、结果点、构造线两端点，以及通过、检查项、叠加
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
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20260905 ZJH 本工具不吃图、不碰 HALCON：C7 骨架删掉了 hasImage 检查这一行，也没有 try/catch
// （没有 HALCON 调用，没有异常来源；ITool::run 契约仍是"绝不抛异常"，纯数学分支本身不会抛）
abi::ToolStatus GeoCalcTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先清成缺省：未通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dNaN});        // 20261031 ZJH 度量值清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dNaN});          // 20261031 ZJH 结果点行清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dNaN});          // 20261031 ZJH 结果点列清成 NaN
    // 20261031 ZJH 构造线的四个端点坐标清成 NaN
    for (const char* szKey : {"row1", "col1", "row2", "col2"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261111 ZJH 毫米档：只有长度类度量才按 unit 换算（夹角、交点与构造不受影响，也就不需要标定）
    const bool bMm = m_params.unit() == QStringLiteral("mm") && isLengthMeasure(m_params.measure());
    const abi::ICalibView* pCalib = ctx.pRun ? ctx.pRun->pCalib : nullptr;  // 20261111 ZJH 标定视图：宿主没给「按节点问」的口子时（老宿主 / 用例）用它，没标定时为空
    // 20261111 ZJH 毫米档按「这一路相机的标定」换算（检测工位每台相机各一份标定），取法与「像素转物理」同一条：宿主按**本节点自己的名字**问（RunContext::pCalibs），
    // 宿主沿本节点的 nodeA / nodeB 引用追到图像源——两个输入来自同一台相机就给那台的标定；来自不同相机（各自的标定不保证在同一个世界坐标系，不能混进一次运算）、
    // 这一路没标定、读盘没指明相机、一路校正一路没有，一律 pCalib 为空并在 strWhy 里给人话原因，这里原样报配置错，**不回退借用别的路**。像素档不看标定，也就不问
    abi::CalibBinding binding;                    // 20261111 ZJH 本节点的绑定
    std::unique_ptr<RectifiedCalib> pRectCalib;   // 20261111 ZJH 校正图的换算（只在输入链经过几何校正时建）
    if (bMm && ctx.pRun && ctx.pRun->pCalibs) {
        binding = ctx.pRun->pCalibs->bindingOf(ctx.strNode);   // 20261111 ZJH 问宿主
        if (!binding.strWhy.isEmpty()) { ctx.strError = binding.strWhy; return abi::ToolStatus::ConfigError; }   // 20261111 ZJH 跨相机 / 这一路没标定 / 校正混接：原因原样交出
        pCalib = binding.pCalib;   // 20261111 ZJH 本节点那台相机的标定（单相机工位没标定为空，下面走老句子）
        // 20261111 ZJH 输入链上经过了几何校正：量到的是校正图上的坐标，按校正节点的 pixelSize / 原点直接换算，不再按原图标定去畸变（与像素转物理同一套）
        if (!binding.strRectifyNode.isEmpty()) {
            double dPx = 0.0, dOr = 0.0, dOc = 0.0;   // 20261111 ZJH 校正图的像素尺寸与原点
            if (!readRectifyGeometry(table, binding.strRectifyNode, &dPx, &dOr, &dOc)) {   // 20261111 ZJH 校正节点这一轮没出校正图
                ctx.strError = QCoreApplication::translate("GeoCalcTool", "上游量测在几何校正「%1」的校正图上做，但它这一轮没有给出像素尺寸 / 原点（校正失败或没跑）").arg(binding.strRectifyNode);
                return abi::ToolStatus::ConfigError;  // 20261111 ZJH 配置 / 上游错
            }
            pRectCalib = std::make_unique<RectifiedCalib>(dPx, dOr, dOc);   // 20261111 ZJH 建校正图的换算
            pCalib = pRectCalib.get();                                       // 20261111 ZJH 下面的换算全按它走
        }
    }
    // 20261111 ZJH 要毫米却没有可用的标定：明确报配置错，**不退回像素**——退回会给出量纲看着对、数值全错的读数，现场按毫米填的上下限就失去意义
    if (bMm && (!pCalib || !pCalib->hasScale())) {
        // 20261111 ZJH 有标定却不可用（映射是按旧内参去畸变后做的、内参变了 / 没了）要说人话原因，不笼统说「未标定」（同像素转物理）：那样现场会去重做内参，而该重做的是映射
        const QString strUnusable = pCalib ? pCalib->unusableReason() : QString();
        if (!strUnusable.isEmpty()) {
            ctx.strError = strUnusable;           // 20261111 ZJH 原因原样交出
            return abi::ToolStatus::ConfigError;  // 20261111 ZJH 配置错：标定要重做
        }
        ctx.strError = QCoreApplication::translate("GeoCalcTool", "工位未标定，无法按毫米输出：请在工位定义的 calibration 字段指一份 .calib.json，或先在标定页做一次标定；"
                                                                  "不想换算就把输出单位改回像素");
        return abi::ToolStatus::ConfigError;  // 20261111 ZJH 配置错：工位没标定
    }
    // 20261111 ZJH 上游这一轮被跳过：点名说清（否则落到下面「读不到 row」的缺字段报错，误导成接线错误）
    for (const QString& strUp : {m_params.nodeA(), m_params.nodeB()}) {
        const QString strSkipped = upstreamSkippedText(table, strUp);  // 20261111 ZJH 这个上游被跳过的说明，空 = 没被跳过
        if (!strSkipped.isEmpty()) { ctx.strError = strSkipped; return abi::ToolStatus::BadInput; }  // 20261111 ZJH 接线上读到了一个这一轮没运行的节点
    }
    // 20261111 ZJH 上游节点这一轮一个字段都没有（被停用、没执行到、被引擎挡下，或它自己早退没跑成）：点名说清、让用户去看它自己的报错，不落到「读不到 row」的缺字段报错；被条件跳过的上面已先报过
    for (const QString& strUp : {m_params.nodeA(), m_params.nodeB()}) {
        if (!upstreamHasNoField(table, strUp)) continue;  // 20261111 ZJH 它有字段：往下照旧读
        ctx.strError = QCoreApplication::translate("GeoCalcTool", "上游节点「%1」这一轮没有输出（被停用、没执行到，或它自己没跑成——看它的报错）").arg(strUp);  // 20261111 ZJH 点名说清
        return abi::ToolStatus::BadInput;  // 20261111 ZJH 接线上读到了一个这一轮没有任何输出的节点
    }
    GeoElem a, b;  // 20261031 ZJH 两个上游元素
    // 20260905 ZJH 上游键不存在（节点名写错、上游没跑）→ BadInput：这是接线错误，不是业务 NG，
    // 与"键在但值是 NaN"（下面算术里自然传播）严格分档，见任务说明的错误路径表
    if (!readElem(table, m_params.nodeA(), m_params.kindA(), m_params.edgeA(), &a, &ctx.strError)) return abi::ToolStatus::BadInput;
    // 20261031 ZJH 元素 B 同样读不到就报输入错误
    if (!readElem(table, m_params.nodeB(), m_params.kindB(), m_params.edgeB(), &b, &ctx.strError)) return abi::ToolStatus::BadInput;
    // 20261110 ZJH 上游卡尺这一轮没抓到边：坐标是 NaN，下面的算术让度量值顺成 NaN（判 NG，不会出 0）；这里只补一句点名的原因。
    // 不报 BadInput：没抓到边是业务结果（零件缺失、定位偏），与卡尺自己「量不到边是业务 NG、状态 Ok」同一口径
    if (a.bMissed || b.bMissed) {
        QStringList lstMissed;  // 20261110 ZJH 没抓到边的卡尺节点名
        QStringList lstSingle;  // 20261111 ZJH 单边模式却被要了第二边 / 中点的卡尺节点名
        if (a.bMissed) (a.bSingleEdge ? lstSingle : lstMissed) << m_params.nodeA();  // 20261110 ZJH 元素 A 的卡尺
        if (b.bMissed) (b.bSingleEdge ? lstSingle : lstMissed) << m_params.nodeB();  // 20261110 ZJH 元素 B 的卡尺
        QStringList lstWhy;  // 20261111 ZJH 两类原因各一句，连成一条
        // 20261111 ZJH 单边模式：它只有第一边，要第二边 / 两边中点是配置选错了，不是没抓到边
        if (!lstSingle.isEmpty()) lstWhy << QCoreApplication::translate("GeoCalcTool", "卡尺「%1」是单边模式，没有第二边（取卡尺的边请改选「第一边」）").arg(lstSingle.join(QStringLiteral("」「")));  // i18n: skip（节点名之间的分隔符）
        if (!lstMissed.isEmpty()) lstWhy << QCoreApplication::translate("GeoCalcTool", "上游卡尺「%1」这一轮没抓到边（或没有所选的那条边），量不出来").arg(lstMissed.join(QStringLiteral("」「")));  // i18n: skip（节点名之间的分隔符）
        ctx.strError = lstWhy.join(QCoreApplication::translate("GeoCalcTool", "；"));  // 20261111 ZJH 写进节点说明
    }
    // 20261111 ZJH 毫米档：参与长度类运算的元素副本（ea / eb）先换到世界坐标；叠加与夹角 / 交点 / 构造仍用像素元素 a / b。
    // 像素档 ea / eb 就是 a / b 的拷贝，后面的公式不分支
    GeoElem ea = a, eb = b;  // 20261111 ZJH 参与长度类运算的元素
    if (bMm) {
        double dBadRow = 0.0, dBadCol = 0.0;  // 20261111 ZJH 映不到世界平面的那个像素点
        if (!elemToWorldMm(*pCalib, &ea, &dBadRow, &dBadCol) || !elemToWorldMm(*pCalib, &eb, &dBadRow, &dBadCol)) {
            // 20261111 ZJH 有限的点却映不到世界平面：标定换算失败（同「像素转物理」的口径）
            ctx.strError = QCoreApplication::translate("GeoCalcTool", "标定换算失败：像素点 (%1, %2) 映不到世界平面").arg(dBadRow).arg(dBadCol);
            return abi::ToolStatus::Failed;  // 20261111 ZJH 失败
        }
    }
    const QString strM = m_params.measure();  // 20261031 ZJH 度量种类
    // 20261111 ZJH L3：带符号的量（signed、线 × 线的 distance）在毫米档的符号取像素档的：标定的世界坐标可能与像素手性相反（镜像），符号会翻；幅值仍取毫米档。
    // 像素档（bMm 假）或任一边不是有限数（上游没量到，值本就顺成 NaN）原样交回
    auto fnPxSign = [&](double dMm, double dPx) {
        if (!bMm || !std::isfinite(dMm) || !std::isfinite(dPx)) return dMm;   // 20261111 ZJH 不需要换符号
        return ((dPx < 0.0) != (dMm < 0.0)) ? -dMm : dMm;                      // 20261111 ZJH 两档符号不同就翻成像素档的符号
    };
    // 20260905 ZJH 类型要求先查，查不过是接线错误（BadInput），不是业务 NG——
    // 现场把「点」接到要求「线」的口上，应该立刻看到一条说得清的错误，而不是一个永远 NG 的节点
    auto typeErr = [&](const char* szWantA, const char* szWantB) {
        // 20261031 ZJH 文案点名度量、两个元素要求的类型与实际接上的类型
        ctx.strError = QCoreApplication::translate("GeoCalcTool", "度量 %1 要求 A 为 %2、B 为 %3，实得 %4/%5")
                           .arg(strM, QString::fromUtf8(szWantA), QString::fromUtf8(szWantB), a.strKind, b.strKind);
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 类型不符是接线错误
    };
    double dValue = dNaN, dRow = dNaN, dCol = dNaN;  // 20261031 ZJH 度量值与结果点，缺省 NaN
    // 20260905 ZJH intersect 专用：是否求到交点，独立于 dValue/inRange——见下面 Important 2 的处理。
    // 只有 measure=intersect 时才有意义，其余度量恒为 false，不参与它们的判定
    bool bFoundIntersect = false;
    // 20260913 ZJH M6b / A-14：构造出来的线（四个坐标）与「构造是否成功」。
    // 与 bFoundIntersect 分开而不是复用它：交点是 T1 就有的度量、它的判定语义与用例都已经钉死，
    // 不去动它一个字；构造是新增的一族，自己带自己的成功谓词
    double dL1r = dNaN, dL1c = dNaN, dL2r = dNaN, dL2c = dNaN;
    bool bConstructed = false;  // 20261031 ZJH 构造是否成功
    // 20260905 ZJH 只在两者都是线时才有意义；a/b 不是线时四个端点分量恒为 0（readElem 的默认值），
    // 提前算好给 angle/intersect 的判定分支与叠加的弧线锚点共用，不重复算
    const double dRA = a.dR2 - a.dR1, dCA = a.dC2 - a.dC1;
    const double dRB = b.dR2 - b.dR1, dCB = b.dC2 - b.dC1;  // 20261031 ZJH B 的方向向量（行、列分量）
    // 20261031 ZJH 夹角与交点：两个元素都必须是线
    if (strM == QStringLiteral("angle") || strM == QStringLiteral("intersect")) {
        // 20261031 ZJH 类型不符：报接线错误
        if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
        if (strM == QStringLiteral("angle")) {              // 20261031 ZJH 夹角
            // 20260905 ZJH 两方向向量单位化后取 |点积| 的 acos：|cos| 值域天然落在 [0,1]，acos 结果天然落在
            // [0°,90°]，不需要额外的归一化步骤。上游端点若是 NaN，dLenA/dLenB 或点积里带 NaN，
            // 除法与 acos 自然产出 NaN——不为 NaN 单独写分支，让它顺着传到 dValue
            const double dLenA = std::hypot(dRA, dCA), dLenB = std::hypot(dRB, dCB);
            double dCos = (dRA * dRB + dCA * dCB) / (dLenA * dLenB);         // 20261031 ZJH 两方向的点积除以两长度，即夹角余弦
            if (dCos > 1.0) dCos = 1.0; else if (dCos < -1.0) dCos = -1.0;   // 数值误差可能让 |cos| 略超 1，acos 对越界输入返回 NaN
            constexpr double kRadToDeg = 57.295779513082320876798154814105;   // 180/π，MSVC 默认不给 M_PI
            dValue = std::acos(std::abs(dCos)) * kRadToDeg;                   // 20261031 ZJH |cos| 的反余弦，落在 0° 到 90°
        } else {   // intersect：解二元一次方程，lineIntersection 内部的 fail-closed 判据把「平行」与「NaN 输入」
                   // 都归到"无解"，返回 false
            double dIR = dNaN, dIC = dNaN;
            bFoundIntersect = lineIntersection(a, b, &dIR, &dIC);  // 20261031 ZJH 平行或输入 NaN 时求不到
            if (bFoundIntersect) { dRow = dIR; dCol = dIC; }       // 20261031 ZJH 求到了：交点就是结果点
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
    } else if (strM == QStringLiteral("signed")) {  // 20261031 ZJH 带符号垂距：A 为点或圆，B 为线
        // 20261031 ZJH 类型不符：报接线错误
        if (b.strKind != QStringLiteral("line") || a.strKind == QStringLiteral("line")) return typeErr("point/circle", "line");
        // 20260906 ZJH Minor 3（Ruling 40）：signed 原来只用圆心、不减半径——kindA=circle 时结果其实是「圆心到线」
        // 而不是「圆周到线」，跟 distance 度量的圆-线公式（|垂距|−r）读数对不上，同一个圆算出两个不同口径的数。
        // 改成到圆周的带符号距离：d=圆心到线的带符号垂距，沿 d 的符号方向（离圆心更远的那一侧）退半径 r；
        // a.dRadius 对点恒为 0，这条公式对点天然退化成原来的写法，不必按 kind 分支。d==0（圆心正好在线上）时
        // 符号方向没有意义，按 +1 处理退出 −r——圆心在线上意味着线已经贯穿整个圆，与 distance 圆-线
        // 「负值=线穿透圆」是同一套约定，只是这里保留符号而不取 abs
        // 20261111 ZJH L3：毫米档时 ea / eb 已在世界坐标里；符号取像素档（a / b）算出的，幅值取毫米档——标定世界坐标手性相反时毫米档的符号会翻，与像素档不一致
        const double dCenter = fnPxSign(signedDistToLine(ea.dRow, ea.dCol, eb), signedDistToLine(a.dRow, a.dCol, b));
        const double dSign = (dCenter < 0.0) ? -1.0 : 1.0;  // 20261031 ZJH 圆心在线的哪一侧
        dValue = dCenter - dSign * ea.dRadius;              // 20261031 ZJH 沿同一侧退一个半径，得到圆周到线的带符号距离
    } else if (strM == QStringLiteral("concentric")) {      // 20261031 ZJH 同心度：两个点或圆的中心距
        // 20261031 ZJH 两者都不能是线
        if (a.strKind == QStringLiteral("line") || b.strKind == QStringLiteral("line")) return typeErr("point/circle", "point/circle");
        dValue = std::hypot(eb.dRow - ea.dRow, eb.dCol - ea.dCol);  // 20261031 ZJH 两中心之间的距离（毫米档在世界坐标里）
    } else if (strM == QStringLiteral("parallel") || strM == QStringLiteral("perpendicular")) {  // 20261031 ZJH 平行度与垂直度：两条线，出长度
        // 20260913 ZJH M6b / A-18 形位公差。两条都出**长度**（px）而不是角度，理由值得写清楚：
        // 图纸上的平行度/垂直度本来就是长度公差——「被测要素必须位于距离为 t 的两平行平面之间」。
        // 报角度的话，同一个 0.1° 的偏差，在 20 px 的短边上只差 0.03 px（完全无所谓），
        // 在 500 px 的长边上差 0.87 px（可能就超差了），一个角度数字说不清到底合不合格。
        // 出长度就天然包含了「在多长的范围上偏这么多」，与图纸同一口径，也便于 A-19 落地后直接换成 mm。
        //   · 平行度 = A 的两端点到 B 的**带符号**垂距之差的绝对值 = 这段长度上间隙变化了多少；
        //   · 垂直度 = A 的方向向量在 B 的方向上的投影长度 = A 偏离「B 的垂线」在这段长度上差了多少。
        // 两者都在理想时为 0，都随 A 的长度线性放大——所以示教时 A 要取图纸指定的那一段长度。
        if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
        double dUr = 0, dUc = 0, dLenB = 0;  // 20261031 ZJH B 的单位方向与长度
        if (!unitDir(eb, &dUr, &dUc, &dLenB)) {  // 20261031 ZJH B 退化成一点
            ctx.strError = QCoreApplication::translate("GeoCalcTool", "元素 B 退化成一点，没有方向");   // dValue 保持 NaN ⇒ 判不合格
        } else if (strM == QStringLiteral("parallel")) {  // 20261031 ZJH 平行度
            // 20261031 ZJH A 两端点到 B 的带符号垂距之差的绝对值
            dValue = std::abs(signedDistToLine(ea.dR1, ea.dC1, eb) - signedDistToLine(ea.dR2, ea.dC2, eb));
        } else {  // 20261031 ZJH 垂直度
            dValue = std::abs((ea.dR2 - ea.dR1) * dUr + (ea.dC2 - ea.dC1) * dUc);  // 20261031 ZJH A 的方向向量在 B 方向上的投影长度
        }
    } else if (strM == QStringLiteral("midpoint") || strM == QStringLiteral("lineThrough")  // 20261031 ZJH 五项几何构造：出新元素，不出量测值
               || strM == QStringLiteral("perpLine") || strM == QStringLiteral("paraLine")
               || strM == QStringLiteral("bisector")) {
        // 20260913 ZJH M6b / A-14 几何构造。共同约定（与 intersect 的 Ruling 26 一脉相承）：
        // 构造没有标量可判，所以 dValue 在**构造成功时取 1.0**、失败时留 NaN。
        // 1.0 而不是 0.0 也不是 NaN 的理由照抄那条裁定：界面有一条交叉验证不变量「NaN 永远不能显示绿」
        //（CheckItemRows.cpp），dValue 恒 NaN 会让构造成功的行被强制标红、与 ok=true 自相矛盾；
        // 取 0.0 又会被误读成「量出来的真实值是零」
        const QPointF ptA = repPoint(a), ptB = repPoint(b);
        if (strM == QStringLiteral("midpoint")) {  // 20261031 ZJH 中点：三种元素都可以
            // 中点对三种元素都有定义（线取自身中点），所以不限类型——两个孔心的中点、
            // 一条边与一个孔心的中点，现场都用得上
            dRow = (ptA.y() + ptB.y()) * 0.5;
            dCol = (ptA.x() + ptB.x()) * 0.5;  // 20261031 ZJH 两代表点列坐标的平均
            bConstructed = finitePt(dRow, dCol);  // 20261031 ZJH 坐标都有限才算构造成功
        } else if (strM == QStringLiteral("lineThrough")) {  // 20261031 ZJH 两点构线：两个点或圆
            // 20261031 ZJH 两者都不能是线
            if (a.strKind == QStringLiteral("line") || b.strKind == QStringLiteral("line")) return typeErr("point/circle", "point/circle");
            // 两点重合 ⇒ 方向没有定义，构造失败（不是判 NG 的"业务"失败，但也不该硬造一条线出来）
            if (std::hypot(ptB.y() - ptA.y(), ptB.x() - ptA.x()) > 1e-9) {
                dL1r = ptA.y(); dL1c = ptA.x(); dL2r = ptB.y(); dL2c = ptB.x();  // 20261031 ZJH 线从 A 的代表点连到 B 的代表点
                bConstructed = finitePt(dL1r, dL1c) && finitePt(dL2r, dL2c);     // 20261031 ZJH 端点都有限才算成功
            } else ctx.strError = QCoreApplication::translate("GeoCalcTool", "两个点重合，构不出直线");  // 20261031 ZJH 重合：记下原因，构造失败
        } else if (strM == QStringLiteral("perpLine") || strM == QStringLiteral("paraLine")) {  // 20261031 ZJH 垂线与平行线：A 为点或圆，B 为线
            // 20261031 ZJH 类型不符：报接线错误
            if (a.strKind == QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("point/circle", "line");
            double dUr = 0, dUc = 0, dLenB = 0;  // 20261031 ZJH B 的单位方向与长度
            if (!unitDir(b, &dUr, &dUc, &dLenB)) {  // 20261031 ZJH B 退化成一点
                // 20261031 ZJH 记下原因，构造失败
                ctx.strError = QCoreApplication::translate("GeoCalcTool", "元素 B 退化成一点，没有方向");
            } else {  // 20261031 ZJH B 有方向：过 A 作线
                // 构造出的线段**以 A 为中心、长度取 B 的长度**：以 A 为中心是因为"过点作线"里那个点
                // 是主角（垂足在哪由 B 决定，不该让线段一头长一头短）；长度取 B 是为了在画面上与 B 可比，
                // 也让下游拿它当元素时两条线的量程一致。方向：平行线取 B 的方向，垂线取 B 的法向 (−Uc, Ur)
                const double dHalf = dLenB * 0.5;
                const double dDr = (strM == QStringLiteral("paraLine")) ? dUr : -dUc;  // 20261031 ZJH 方向的行分量：平行线取 B 的方向，垂线取法向
                const double dDc = (strM == QStringLiteral("paraLine")) ? dUc : dUr;   // 20261031 ZJH 方向的列分量
                dL1r = ptA.y() - dHalf * dDr; dL1c = ptA.x() - dHalf * dDc;            // 20261031 ZJH 起点：A 往反方向走半个 B 长
                dL2r = ptA.y() + dHalf * dDr; dL2c = ptA.x() + dHalf * dDc;            // 20261031 ZJH 终点：A 往正方向走半个 B 长
                bConstructed = finitePt(dL1r, dL1c) && finitePt(dL2r, dL2c);           // 20261031 ZJH 端点都有限才算成功
            }
        } else {   // bisector：角平分线
            // 20261031 ZJH 角平分线：两个元素都必须是线
            if (a.strKind != QStringLiteral("line") || b.strKind != QStringLiteral("line")) return typeErr("line", "line");
            double dAr = 0, dAc = 0, dLenA = 0, dBr = 0, dBc = 0, dLenB = 0;  // 20261031 ZJH 两条线的单位方向与长度
            double dIR = dNaN, dIC = dNaN;  // 20261031 ZJH 两线交点，即角的顶点
            // 20261031 ZJH 任一条线退化成一点
            if (!unitDir(a, &dAr, &dAc, &dLenA) || !unitDir(b, &dBr, &dBc, &dLenB)) {
                // 20261031 ZJH 记下原因，构造失败
                ctx.strError = QCoreApplication::translate("GeoCalcTool", "有一条线退化成一点，没有方向");
            } else if (!lineIntersection(a, b, &dIR, &dIC) || !finitePt(dIR, dIC)) {  // 20261031 ZJH 求不到有效的顶点
                // 平行（含上游 NaN，lineIntersection 是 fail-closed 的）⇒ 没有顶点可平分
                ctx.strError = QCoreApplication::translate("GeoCalcTool", "两条线平行或上游无效，没有交点可平分");
            } else {  // 20261031 ZJH 有顶点也有方向：取锐角平分线
                // 20260913 ZJH 一条**无向**直线有两个方向，于是两条线之间有两条互相垂直的平分线。
                // 取哪一条必须说死，否则同一组输入在方向偶然翻转时会跳到另一条上——
                // 约定取**锐角平分线**：先把 B 的方向翻到与 A 同侧（点积 ≥ 0），再取两单位向量之和。
                // 这个选择是稳定的（不依赖上游端点谁先谁后），也是现场说「角平分线」时默认的那一条
                const double dSign = (dAr * dBr + dAc * dBc >= 0.0) ? 1.0 : -1.0;
                double dDr = dAr + dSign * dBr, dDc = dAc + dSign * dBc;  // 20261031 ZJH 两单位向量之和就是平分方向
                const double dNorm = std::hypot(dDr, dDc);                // 20261031 ZJH 平分方向的长度
                if (dNorm > 1e-12) {  // 20261031 ZJH 和向量不为零才有方向
                    dDr /= dNorm; dDc /= dNorm;                    // 20261031 ZJH 单位化
                    const double dHalf = (dLenA + dLenB) * 0.25;   // 两线长度的平均的一半
                    dL1r = dIR - dHalf * dDr; dL1c = dIC - dHalf * dDc;  // 20261031 ZJH 起点：顶点往反方向走
                    dL2r = dIR + dHalf * dDr; dL2c = dIC + dHalf * dDc;  // 20261031 ZJH 终点：顶点往正方向走
                    dRow = dIR; dCol = dIC;   // 顺带把顶点也发出去，下游常要用它
                    bConstructed = true;      // 20261031 ZJH 构造成功
                } else ctx.strError = QCoreApplication::translate("GeoCalcTool", "两条线反向重合，平分线没有定义");  // 20261031 ZJH 和向量为零：记下原因，构造失败
            }
        }
        if (bConstructed) dValue = 1.0;  // 20261031 ZJH 构造成功时度量值取 1.0
    } else {   // distance：按 A/B 的类型组合分派，点/圆×点/圆、线×线、点/圆×线（含圆-线）三条公式覆盖全部组合，无类型限制
        const bool bALine = a.strKind == QStringLiteral("line");  // 20261031 ZJH A 是不是线
        const bool bBLine = b.strKind == QStringLiteral("line");  // 20261031 ZJH B 是不是线
        if (bALine && bBLine) {  // 20261031 ZJH 线 × 线
            // 线线：A 起点到 B 的垂距，不取绝对值——两线不平行时该值无物理意义，但仍照算，由用户负责
            dValue = fnPxSign(signedDistToLine(ea.dR1, ea.dC1, eb), signedDistToLine(a.dR1, a.dC1, b));   // 20261111 ZJH L3：符号取像素档、幅值取毫米档
        } else if (!bALine && !bBLine) {  // 20261031 ZJH 点或圆 × 点或圆
            // 20260905 ZJH 评审 Important 3（Ruling 24）：点/圆 × 点/圆——中心距减两半径，**带符号**，
            // 撤销了原来套在外层的 abs。点半径为 0，这一条公式天然覆盖点点/点圆/圆圆三种情形，不必分支：
            // 点点两半径都是 0，hypot 本身非负，摘不摘 abs 结果一样，不受影响；点圆退化成"到圆周的带符号
            // 距离"，负值 = 点在圆内；圆圆负值 = 两圆重叠。不取 abs 的原因：套 abs 会把"重叠"这个真实的
            // 负值伪装成正的间隙——两个重叠 5 的孔，abs 会显示间隙 +5，把该判 NG 的重叠孔判成合格，
            // 是要命的假合格；不摘 abs，重叠孔如实显示 -5，配合 valueMin=0 之类的下限就能正确判 NG
            dValue = std::hypot(eb.dRow - ea.dRow, eb.dCol - ea.dCol) - ea.dRadius - eb.dRadius;
        } else {  // 20261031 ZJH 一个是线、另一个是点或圆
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
            const GeoElem& line       = bALine ? ea : eb;
            const GeoElem& circleLike = bALine ? eb : ea;  // 20261031 ZJH 另一个当作点或圆（毫米档两者都在世界坐标里）
            // 20261031 ZJH 中心到线的垂距绝对值减半径，负值表示线穿进圆内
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
    // 20261031 ZJH 交点看求到没有，构造看成功没有，其余度量值过上下限
    const bool bOk = bIsIntersect ? bFoundIntersect
                   : bIsConstruct ? bConstructed
                                  : abi::CheckItem::inRange(dValue, m_params.valueMin(), m_params.valueMax());
    const abi::OverlayColor colMeasure = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 度量那一笔按判定取色
    QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加列表
    // 20260906 ZJH Important 1（Ruling 38）：NaN 元素不推叠加，理由见上面 finite() 的注释
    if (finite(a)) ov += elemOverlay(a, abi::OverlayColor::Info);
    if (finite(b)) ov += elemOverlay(b, abi::OverlayColor::Info);  // 20261031 ZJH 元素 B 本体
    // 20261031 ZJH 距离与带符号垂距：画出量的是哪一段
    if (strM == QStringLiteral("distance") || strM == QStringLiteral("signed")) {
        // 20260905 ZJH 连接线段：两端各是"元素上离对方最近的代表点"——点/圆用中心，线用垂足；
        // 线线（distance 分支）取 A 起点到 B 垂足，跟数值公式用的是同一对点，画的是"到底量了哪一段"
        const bool bALine = a.strKind == QStringLiteral("line");
        const bool bBLine = b.strKind == QStringLiteral("line");  // 20261031 ZJH B 是不是线
        QPointF ptA, ptB;  // 20261031 ZJH 连接线段的两端
        if (bALine && bBLine)      { ptA = QPointF(a.dC1, a.dR1); ptB = footOnLine(a.dR1, a.dC1, b); }  // 20261031 ZJH 线 × 线：A 起点连到它在 B 上的垂足
        else if (bALine)           { ptA = footOnLine(b.dRow, b.dCol, a); ptB = QPointF(b.dCol, b.dRow); }  // 20261031 ZJH A 是线：B 的中心在 A 上的垂足连到 B 的中心
        else if (bBLine)           { ptA = QPointF(a.dCol, a.dRow); ptB = footOnLine(a.dRow, a.dCol, b); }  // 20261031 ZJH B 是线：A 的中心连到它在 B 上的垂足
        else                       { ptA = QPointF(a.dCol, a.dRow); ptB = QPointF(b.dCol, b.dRow); }        // 20261031 ZJH 都不是线：两个中心相连
        // 20260906 ZJH Important 1（Ruling 38）：两端点任一非有限（上游 NaN 顺传到端点或垂足）就跳过，不画半截线
        if (finitePt(ptA.y(), ptA.x()) && finitePt(ptB.y(), ptB.x())) {
            // 20261031 ZJH 连接线段按判定取色
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure; seg.pts = {ptA, ptB};
            ov.push_back(seg);  // 20261031 ZJH 加进叠加
        }
    } else if (strM == QStringLiteral("angle")) {  // 20261031 ZJH 夹角：在交点处画一段弧
        double dIR = dNaN, dIC = dNaN;  // 20261031 ZJH 弧的锚点（两线交点）
        // 20260906 ZJH Important 1（Ruling 38）：锚点非有限也跳过（fail-closed 的 lineIntersection 正常情况下
        // 已经把 NaN 输入挡在「无解」分支，这里的 finitePt 是双保险，不因为「看似不会发生」就省掉）
        if (lineIntersection(a, b, &dIR, &dIC) && finitePt(dIR, dIC)) {
            // 20261031 ZJH 弧线按判定取色
            abi::OverlayItem arc; arc.kind = abi::OverlayKind::Polyline; arc.color = colMeasure;
            arc.pts = arcPoints(dIR, dIC, dRA, dCA, dRB, dCB);  // 20261031 ZJH 从 A 方向扫到 B 方向的折线
            ov.push_back(arc);  // 20261031 ZJH 加进叠加
        }   // 平行：没有交点可锚，弧线跳过不画，不影响判定
    } else if (bIsIntersect && bFoundIntersect && finitePt(dRow, dCol)) {  // 20261031 ZJH 交点：求到了就在交点画十字
        ov += crossOverlay(dRow, dCol, colMeasure);  // 20261031 ZJH 十字按判定取色
    } else if (strM == QStringLiteral("parallel") || strM == QStringLiteral("perpendicular")) {  // 20261031 ZJH 平行度与垂直度：A 两端各向 B 引垂线
        // 20260913 ZJH 形位公差画的是「量在哪一段上」：A 的两个端点各自向 B 引垂线。
        // 两条垂足连线之间的那段 B，就是这条公差覆盖的长度——现场据此判断示教的段取对没有
        for (int i = 0; i < 2; ++i) {
            // 20261031 ZJH 第 i 个端点：0 是起点、1 是终点
            const double dPr = (i == 0) ? a.dR1 : a.dR2, dPc = (i == 0) ? a.dC1 : a.dC2;
            const QPointF ptFoot = footOnLine(dPr, dPc, b);  // 20261031 ZJH 它在 B 上的垂足
            if (!finitePt(dPr, dPc) || !finitePt(ptFoot.y(), ptFoot.x())) continue;  // 20261031 ZJH 端点或垂足无效就不画这一条
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure;  // 20261031 ZJH 垂线按判定取色
            seg.pts = {QPointF(dPc, dPr), ptFoot};           // 20261031 ZJH 端点连到垂足
            ov.push_back(seg);  // 20261031 ZJH 加进叠加
        }
    } else if (bIsConstruct && bConstructed) {               // 20261031 ZJH 构造成功：画出构造出的线或点
        // 构造出来的线画成一段（判定色），构造出来的点画成十字。两者不会同时有：
        // 中点只出点，另外四项出线（角平分线**两个都出**——它顺带把顶点也发了，画出来正好标明"平分的是哪个角"）
        if (finitePt(dL1r, dL1c) && finitePt(dL2r, dL2c)) {
            // 20261031 ZJH 构造线按判定取色
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = colMeasure;
            seg.pts = {QPointF(dL1c, dL1r), QPointF(dL2c, dL2r)};  // 20261031 ZJH 两端点（列为 x、行为 y）
            ov.push_back(seg);  // 20261031 ZJH 加进叠加
        }
        if (finitePt(dRow, dCol)) ov += crossOverlay(dRow, dCol, colMeasure);  // 20261031 ZJH 有结果点（中点或平分线顶点）就画十字
    }
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValue});           // 20261031 ZJH 发布度量值
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});               // 20261031 ZJH 发布结果点行
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});               // 20261031 ZJH 发布结果点列
    table.setScalar(ctx.strNode, QStringLiteral("row1"), {dL1r});              // 20261031 ZJH 发布构造线起点行
    table.setScalar(ctx.strNode, QStringLiteral("col1"), {dL1c});              // 20261031 ZJH 发布构造线起点列
    table.setScalar(ctx.strNode, QStringLiteral("row2"), {dL2r});              // 20261031 ZJH 发布构造线终点行
    table.setScalar(ctx.strNode, QStringLiteral("col2"), {dL2c});              // 20261031 ZJH 发布构造线终点列
    abi::CheckItem item;  // 20261031 ZJH 本节点唯一的检查项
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
    // 20261031 ZJH 来源字段：本节点的度量值
    item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
    item.dValue = dValue;  // 20261031 ZJH 读数
    if (bMm) item.strUnit = QStringLiteral("mm");  // 20261111 ZJH 毫米档带上单位（像素档保持原样不写，老界面零变化）
    // 20261031 ZJH 交点与构造用哨兵（界面显示不限），其余用用户的下限
    item.dMin = (bIsIntersect || bIsConstruct) ? -1e9 : m_params.valueMin();
    // 20261031 ZJH 交点与构造用哨兵，其余用用户的上限
    item.dMax = (bIsIntersect || bIsConstruct) ? 1e9 : m_params.valueMax();
    item.bOk = bOk;        // 20261031 ZJH 是否合格
    // 20261031 ZJH 发布检查项
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 发布叠加
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 发布判定结果
    return abi::ToolStatus::Ok;  // 20261031 ZJH 计算完成，合格与否看 ok
}
}
