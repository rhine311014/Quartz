#include "PixelToPhysicalTool.h"
#include "CheckItem.h"
#include "ICalibView.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field() 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <HalconCpp.h>
#include <QStringList>   // 20260929 ZJH ③ 修复（P4-1）：锚点兜底扫结果表的键
#include <algorithm>     // 20260929 ZJH ③ 修复（P4-1）：std::sort（键排序后取第一个，结果稳定）
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

constexpr double kPi = 3.14159265358979323846;   // MSVC 默认不给 M_PI
constexpr double kDegToRad = kPi / 180.0;
const double kNaN = std::numeric_limits<double>::quiet_NaN();

// ============================================================================
// 20260913 ZJH 精确档与近似档 —— 本文件最要紧的分野。
//
// 非线性标定（标定板解出的畸变 + 位姿）下，「1 px 等于多少 mm」**在画面不同位置、不同方向上并不相等**。
// 于是一个像素读数换算成物理量有两种做法：
//
//   精确：把这段量测的**端点各自**映到世界坐标，再在世界里算距离。
//         畸变把物理上的直边在图上弯了，但两个端点的世界坐标仍然是那条边的两端，
//         弦长就是真长度。代价只是多一次点映射，却是无近似的。
//   近似：在一个锚点处取局部比例（雅可比），乘上像素读数。
//         跨越大畸变区时会有偏差——因为这一段上各处的比例并不相同。
//
// 能走精确就绝不走近似。只有当上游给出的**本来就是一个标量**（卡尺的 value、斑点的 area，
// 端点信息已经在上游被丢掉了）才没有别的办法。
//
// 圆直径特意做成精确档：找圆是测量类最常用的一个，「半径 × 比例」在畸变下会明显偏。
// 做法是取圆周上互相垂直的两对对径点，各自映到世界求弦长再平均——四个点、两条弦，
// 既避开了「只取一个方向」的方向偏差，也避开了「按半径折算」的位置偏差。
// ============================================================================

// 20260928 ZJH ⑤a：读上游数值字段的 readNumber 挪进 ToolHelpers.h（与位置修正、几何运算三份合一），多了「多值」一档——
// 原先三份都取 lst[0]，一图多件时静默只用第一个件的值。三档口径见那里的注释

// 20260913 ZJH 两个像素点之间的**真实**距离（mm）。精确档的核心：两端各自映到世界再算
bool exactDistanceMm(const abi::ICalibView& calib, double dR1, double dC1, double dR2, double dC2,
                     double* pMm) {
    double dX1 = 0.0, dY1 = 0.0, dX2 = 0.0, dY2 = 0.0;
    if (!calib.pixelToWorldMm(dR1, dC1, &dX1, &dY1)) return false;
    if (!calib.pixelToWorldMm(dR2, dC2, &dX2, &dY2)) return false;
    *pMm = std::hypot(dX2 - dX1, dY2 - dY1);
    return true;
}


// 20260929 ZJH ③ 修复（P4-1）：一对位置字段——两个都读到且都是有限数才算；任一个多值 → 接线错误（pMulti 置真、pErr 写原因）
bool readPair(const abi::ResultTable& table, const QString& strNode, const QString& strA, const QString& strB,
              double* pA, double* pB, bool* pMulti, QString* pErr) {
    QString strE;
    const UpstreamRead ra = readUpstreamNumber(table, strNode, strA, pA, &strE);
    if (ra == UpstreamRead::Multi) { *pMulti = true; if (pErr) *pErr = strE; return false; }
    const UpstreamRead rb = readUpstreamNumber(table, strNode, strB, pB, &strE);
    if (rb == UpstreamRead::Multi) { *pMulti = true; if (pErr) *pErr = strE; return false; }
    return ra == UpstreamRead::Ok && rb == UpstreamRead::Ok && std::isfinite(*pA) && std::isfinite(*pB);
}

// 20260929 ZJH ③ 修复（P4-1）：近似档的锚点，不依赖本轮的帧（见调用处）。取不到返回假、pErr 写给人看的原因
bool anchorOf(const abi::ResultTable& table, const QString& strNode, const abi::ToolContext& ctx, double* pRow, double* pCol, QString* pErr) {
    bool bMulti = false;
    // ① 上游自己的位置（斑点、找圆、匹配……）
    if (readPair(table, strNode, QStringLiteral("row"), QStringLiteral("col"), pRow, pCol, &bMulti, pErr)) return true;
    if (bMulti) return false;
    // ② 两端点中点（拟合直线、几何运算给的 row1/col1/row2/col2）
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
    if (readPair(table, strNode, QStringLiteral("row1"), QStringLiteral("col1"), &dR1, &dC1, &bMulti, pErr)
        && readPair(table, strNode, QStringLiteral("row2"), QStringLiteral("col2"), &dR2, &dC2, &bMulti, pErr)) {
        *pRow = 0.5 * (dR1 + dR2);
        *pCol = 0.5 * (dC1 + dC2);
        return true;
    }
    if (bMulti) return false;
    // ③ 两条边中点（卡尺没有 row/col，只有 edge1 / edge2）
    if (readPair(table, strNode, QStringLiteral("edge1Row"), QStringLiteral("edge1Col"), &dR1, &dC1, &bMulti, pErr)
        && readPair(table, strNode, QStringLiteral("edge2Row"), QStringLiteral("edge2Col"), &dR2, &dC2, &bMulti, pErr)) {
        *pRow = 0.5 * (dR1 + dR2);
        *pCol = 0.5 * (dC1 + dC2);
        return true;
    }
    if (bMulti) return false;
    // ④ 结果表里图像源的图幅中心（全仓只有图像源出 width / height；键排序后取第一个两样都有的，结果稳定）
    QStringList lstKeys = table.scalarKeys();
    std::sort(lstKeys.begin(), lstKeys.end());
    for (const QString& strKey : lstKeys) {
        if (!strKey.endsWith(QStringLiteral(".width"))) continue;
        const QString strOwner = strKey.left(strKey.size() - 6);   // 去掉「.width」
        double dW = 0.0, dH = 0.0;
        QString strE;
        if (readUpstreamNumber(table, strOwner, QStringLiteral("width"), &dW, &strE) != UpstreamRead::Ok
            || readUpstreamNumber(table, strOwner, QStringLiteral("height"), &dH, &strE) != UpstreamRead::Ok) continue;
        if (!(dW > 0.0) || !(dH > 0.0)) continue;
        *pRow = 0.5 * dH;
        *pCol = 0.5 * dW;
        return true;
    }
    // ⑤ 本轮的图（先判有没有图：产线文件来源的节拍帧有壳没图，原来这里 Height() 抛异常、每件 Failed）
    const abi::Frame* pFrame = ctx.frame();
    try {
        if (pFrame && pFrame->hoImage.IsInitialized()) {
            *pRow = 0.5 * pFrame->hoImage.Height();
            *pCol = 0.5 * pFrame->hoImage.Width();
            return true;
        }
    } catch (HalconCpp::HException&) {
        // 落到下面：说清要一个位置
    }
    if (pErr) *pErr = QCoreApplication::translate("PixelToPhysicalTool", "近似换算要一个位置：上游 %1 没有 row/col（也没有两端点、两条边），结果表里也没有图像源的图幅").arg(strNode);
    return false;
}

}   // namespace

QVector<abi::FieldDesc> PixelToPhysicalTool::outputFields() const {
    // 20260913 ZJH 单位栏写「mm/um」而不是某一个：本节点的单位由参数决定，字段描述是**静态**的
    //（paramSpecs 那套契约要求「不跑也能问」），这里没法知道运行时选了哪个。真正的单位在
    // 检查项的 strUnit 里逐条带着走，界面按那个显示
    return {field("value", "物理量", QMetaType::Double, "mm/um"),
            field("x", "世界 X", QMetaType::Double, "mm/um"),
            field("y", "世界 Y", QMetaType::Double, "mm/um"),
            field("mmPerPixel", "标称比例", QMetaType::Double, "mm/px"),
            field("nonlinear", "非线性标定", QMetaType::Bool),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20260913 ZJH 本工具不吃图，几乎不碰 HALCON——标定的 HALCON 调用都在 ICalibView 的实现里，
// 且那一侧的契约就是「绝不抛，失败返回 false / NaN」。全函数只有一处直接的 HALCON 调用
// （近似档取不到锚点时问图幅宽高），try/catch 就只包那一处，不把整个函数罩起来：
// 罩起来会让「纯数学分支里出了逻辑错」也被吞成一句 HALCON 错误
abi::ToolStatus PixelToPhysicalTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    // 20260913 ZJH S1 约定：每轮先清本节点的输出，失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"value", "x", "y", "mmPerPixel"}) {
        table.setScalar(ctx.strNode, QLatin1String(szKey), {kNaN});
    }
    table.setScalar(ctx.strNode, QStringLiteral("nonlinear"), {false});

    // ---- 标定 ----
    const abi::ICalibView* pCalib = ctx.pRun ? ctx.pRun->pCalib : nullptr;
    // 20260913 ZJH 没有标定 → ConfigError，**绝不**退化成 1 mm/px。退化会给出一个量纲看着对、
    // 数值完全错的读数，而现场的判定上下限是按真实物理量填的，于是每一件都判 NG 或每一件都判 OK，
    // 却没有任何一条错误信息指向「这个工位没标定」
    if (!pCalib || !pCalib->hasScale()) {
        ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "本工位没有标定：请在工位定义的 calibration 字段指一份 .calib.json，"
                                      "或先在标定页做一次标定");
        return abi::ToolStatus::ConfigError;
    }
    const QString strUnit = m_params.unit();
    const bool bUm = (strUnit == QStringLiteral("um"));
    // mm → 显示单位。µm 时乘 1000；标定内部一律 mm（设计规格 §0 ③）
    const double dUnitScale = bUm ? 1000.0 : 1.0;
    table.setScalar(ctx.strNode, QStringLiteral("mmPerPixel"), {pCalib->mmPerPixel()});
    table.setScalar(ctx.strNode, QStringLiteral("nonlinear"), {pCalib->nonlinear()});

    // ---- 按换算形状取上游、算物理量 ----
    const QString strKind = m_params.kind();
    const QString strNodeA = m_params.nodeA();
    QString strErr;
    double dValueMm = kNaN;          // 待判定的那个量（长度/直径/面积），单位 mm 或 mm²
    double dWorldXMm = kNaN, dWorldYMm = kNaN;
    QString strItemName;
    QVector<abi::OverlayItem> vecOverlay;
    // 20260913 ZJH 面积的单位后缀要跟着变（mm² / µm²），且它的换算系数是**长度系数的平方**
    // ——这一处写漏平方是面积换算最典型的错，且量纲看着还挺像，所以单列一个变量而不是就地乘
    const bool bArea = (strKind == QStringLiteral("area"));
    const double dValueScale = bArea ? dUnitScale * dUnitScale : dUnitScale;

    if (strKind == QStringLiteral("point")) {
        double dRow = 0.0, dCol = 0.0;
        if (!readNumber(table, strNodeA, QStringLiteral("row"), &dRow, &strErr)
            || !readNumber(table, strNodeA, QStringLiteral("col"), &dCol, &strErr)) {
            ctx.strError = strErr;
            return abi::ToolStatus::BadInput;
        }
        if (std::isnan(dRow) || std::isnan(dCol)) {
            // 20260913 ZJH 上游这一帧没量到：业务 NG，不是设备故障。发一条 NaN 检查项让判定去收
            strItemName = QStringLiteral("世界坐标");
        } else if (pCalib->pixelToWorldMm(dRow, dCol, &dWorldXMm, &dWorldYMm)) {
            // 20260913 ZJH 单点没有「一个待判定的标量」，把到世界原点的距离当 value——
            // 现场用单点模式多半是要看「这个特征离基准原点多远」，判定项按这个量填上下限才有意义
            dValueMm = std::hypot(dWorldXMm, dWorldYMm);
            strItemName = QStringLiteral("离原点距离");
            abi::OverlayItem pt;
            pt.kind = abi::OverlayKind::Circle; pt.color = abi::OverlayColor::Info;
            pt.dRow = dRow; pt.dCol = dCol; pt.dRadius = 4.0;
            vecOverlay.push_back(pt);
        } else {
            ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：像素点 (%1, %2) 映不到世界平面").arg(dRow).arg(dCol);
            return abi::ToolStatus::Failed;
        }
    } else if (strKind == QStringLiteral("twoPoints")) {
        // 20260913 ZJH 第二个点两种来法：另一个节点的 row/col，或同一节点的 row2/col2。
        // 后者对应拟合直线与几何运算——它们输出的就是一条线段的两端，最常见的量距用法
        double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;
        const bool bTwoNodes = !m_params.nodeB().trimmed().isEmpty();
        const bool bGot = bTwoNodes
            ? (readNumber(table, strNodeA, QStringLiteral("row"), &dR1, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("col"), &dC1, &strErr)
               && readNumber(table, m_params.nodeB(), QStringLiteral("row"), &dR2, &strErr)
               && readNumber(table, m_params.nodeB(), QStringLiteral("col"), &dC2, &strErr))
            : (readNumber(table, strNodeA, QStringLiteral("row1"), &dR1, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("col1"), &dC1, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("row2"), &dR2, &strErr)
               && readNumber(table, strNodeA, QStringLiteral("col2"), &dC2, &strErr));
        if (!bGot) { ctx.strError = strErr; return abi::ToolStatus::BadInput; }
        strItemName = QStringLiteral("两点距离");
        if (!std::isnan(dR1) && !std::isnan(dC1) && !std::isnan(dR2) && !std::isnan(dC2)) {
            if (!exactDistanceMm(*pCalib, dR1, dC1, dR2, dC2, &dValueMm)) {
                ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：这两个点映不到世界平面");
                return abi::ToolStatus::Failed;
            }
            // 起点的世界坐标一并给出去，下游要引用位置时用得上
            pCalib->pixelToWorldMm(dR1, dC1, &dWorldXMm, &dWorldYMm);
            abi::OverlayItem seg;
            seg.kind = abi::OverlayKind::Polyline; seg.color = abi::OverlayColor::Info;
            seg.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};   // 叠加坐标是 (col=x, row=y)
            vecOverlay.push_back(seg);
        }
    } else if (strKind == QStringLiteral("circle")) {
        double dRow = 0.0, dCol = 0.0, dRadius = 0.0;
        if (!readNumber(table, strNodeA, QStringLiteral("row"), &dRow, &strErr)
            || !readNumber(table, strNodeA, QStringLiteral("col"), &dCol, &strErr)
            || !readNumber(table, strNodeA, QStringLiteral("radius"), &dRadius, &strErr)) {
            ctx.strError = strErr;
            return abi::ToolStatus::BadInput;
        }
        strItemName = QStringLiteral("直径");
        if (!std::isnan(dRow) && !std::isnan(dCol) && !std::isnan(dRadius)) {
            // 20260913 ZJH 精确档：取圆周上互相垂直的两对对径点，各自映到世界求弦长再平均。
            // 不用「半径 × 标称比例」——那是近似档，在畸变下会明显偏；也不只取一个方向——
            // 各向异性（或斜视）下横直径与竖直径本来就不等，平均才是这个圆的代表直径
            double dHoriz = 0.0, dVert = 0.0;
            const bool bH = exactDistanceMm(*pCalib, dRow, dCol - dRadius, dRow, dCol + dRadius, &dHoriz);
            const bool bV = exactDistanceMm(*pCalib, dRow - dRadius, dCol, dRow + dRadius, dCol, &dVert);
            if (!bH || !bV) {
                ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：圆周上的点映不到世界平面");
                return abi::ToolStatus::Failed;
            }
            dValueMm = 0.5 * (dHoriz + dVert);
            pCalib->pixelToWorldMm(dRow, dCol, &dWorldXMm, &dWorldYMm);
            abi::OverlayItem circ;
            circ.kind = abi::OverlayKind::Circle; circ.color = abi::OverlayColor::Info;
            circ.dRow = dRow; circ.dCol = dCol; circ.dRadius = dRadius;
            vecOverlay.push_back(circ);
        }
    } else if (strKind == QStringLiteral("length") || bArea) {
        double dRaw = 0.0;
        if (!readNumber(table, strNodeA, m_params.valueField(), &dRaw, &strErr)) {
            ctx.strError = strErr;
            return abi::ToolStatus::BadInput;
        }
        strItemName = bArea ? QStringLiteral("面积") : QStringLiteral("长度");
        // 20260929 ZJH ③ 修复（P4-1）：这一件没量到（NaN）直接业务 NG——不去找锚点（没量到时上游的位置多半也是 NaN，
        // 原来会一路退到「本轮图的中心」，产线节拍帧没图就 Failed，把「这一件不合格」变成「设备出错」）
        if (!std::isnan(dRaw)) {
            // 20260913 ZJH 近似档的锚点：优先取上游那一处量测的位置。**位置很重要**——非线性标定下画面中心与边缘的比例能差百分之几。
            // 20260929 ZJH ③ 修复（P4-1）：不再依赖本轮的帧——依次取 row/col → 两端点中点（拟合直线、几何运算）→ 两条边中点（卡尺）
            // → 结果表里图像源的图幅中心 → 本轮的图（先判有没有图）；多值照报 BadInput（⑤a：一图多件的列表是接线错误）
            double dAnchorRow = 0.0, dAnchorCol = 0.0;
            if (!anchorOf(table, strNodeA, ctx, &dAnchorRow, &dAnchorCol, &strErr)) {
                ctx.strError = strErr;
                return abi::ToolStatus::BadInput;
            }
            dValueMm = bArea ? pCalib->areaMm2At(dAnchorRow, dAnchorCol, dRaw)
                             : pCalib->lengthMmAt(dAnchorRow, dAnchorCol, dRaw, m_params.dirDeg() * kDegToRad);
            if (std::isnan(dValueMm)) {
                ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "标定换算失败：锚点 (%1, %2) 处算不出局部比例")
                                   .arg(dAnchorRow).arg(dAnchorCol);
                return abi::ToolStatus::Failed;
            }
            pCalib->pixelToWorldMm(dAnchorRow, dAnchorCol, &dWorldXMm, &dWorldYMm);
        }
    } else {
        // 20260913 ZJH 参数校验已经把枚举挡在外面了，这里是防御：真走到说明 specs() 与本函数的分支不同步
        ctx.strError = QCoreApplication::translate("PixelToPhysicalTool", "未知的换算对象：%1").arg(strKind);
        return abi::ToolStatus::ConfigError;
    }

    // ---- 换单位、判定、发结果 ----
    const double dValueOut = std::isnan(dValueMm) ? kNaN : dValueMm * dValueScale;
    const double dXOut = std::isnan(dWorldXMm) ? kNaN : dWorldXMm * dUnitScale;
    const double dYOut = std::isnan(dWorldYMm) ? kNaN : dWorldYMm * dUnitScale;
    table.setScalar(ctx.strNode, QStringLiteral("value"), {dValueOut});
    table.setScalar(ctx.strNode, QStringLiteral("x"), {dXOut});
    table.setScalar(ctx.strNode, QStringLiteral("y"), {dYOut});

    abi::CheckItem item;
    item.strName = strItemName;
    item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("value"));
    item.dValue = dValueOut;
    item.dMin = m_params.valueMin();
    item.dMax = m_params.valueMax();
    // 20260913 ZJH 单位后缀带上平方：面积是 mm² / µm²。界面直接显示这个字符串，
    // 写成 mm 会让现场以为是长度
    item.strUnit = bArea ? (bUm ? QStringLiteral("um²") : QStringLiteral("mm²")) : strUnit;
    // 20260913 ZJH NaN 永远不在范围内（CheckItem::inRange 的契约）：上游没量到就是 NG，
    // 不是「没有限值所以通过」
    item.bOk = abi::CheckItem::inRange(item.dValue, item.dMin, item.dMax);
    for (abi::OverlayItem& ov : vecOverlay) ov.color = item.bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;

    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(vecOverlay));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {item.bOk});
    // 20260913 ZJH 判定不通过**不是**算子失败：算子成功地量到了一个不合格的值，返回 Ok，
    // 由判定节点去汇总 NG（全仓库一致的分工）
    return abi::ToolStatus::Ok;
}

}   // namespace quartz::tools
