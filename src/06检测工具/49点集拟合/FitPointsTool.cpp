// 20261021 ZJH Q16a-P3（设计 R3，取舍 A-e / A-h）：点集拟合——读上游节点的 rows / cols 两个同轴列表，拟合圆（≥ 3 点）或直线（≥ 2 点），
// 照 MERLIC 的 Fit Circle / Fit Segment。输出与找圆、拟合直线同名同口径（row / col / radius / diameter、row1…col2 / phi / length、
// rms = 内点的有符号距离去均值后的均方根，内点不够时 NaN），下游的几何运算、像素转物理直接能接
#include "FitPointsTool.h"
#include "ToolHelpers.h"   // 20260929 ZJH halconErrorText / field / listField
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <HalconCpp.h>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace quartz::tools {

namespace {
constexpr double kRadToDeg = 57.29577951308232;   // 20261021 ZJH 弧度 → 度（同拟合直线的 phi）
constexpr int kMaxPointOverlay = 500;             // 20261021 ZJH 各点小圈最多画几个（点多了显示包撑不住）
constexpr double kMadToSigma = 1.4826;            // 20261021 ZJH 中位绝对偏差 → 正态标准差的换算系数

// 20261021 ZJH 一个点
struct Pt { double dRow; double dCol; };

// 20261021 ZJH 点的二阶矩：质心与协方差的两个特征值（大、小）。判退化（共线 / 重合）与直线排序都用它
struct Moments { double dRow = 0.0, dCol = 0.0, dTheta = 0.0, dL1 = 0.0, dL2 = 0.0; };
Moments momentsOf(const std::vector<Pt>& pts) {
    Moments m;   // 20261021 ZJH 结果
    for (const Pt& p : pts) { m.dRow += p.dRow; m.dCol += p.dCol; }
    m.dRow /= static_cast<double>(pts.size());
    m.dCol /= static_cast<double>(pts.size());
    double dSrr = 0.0, dScc = 0.0, dSrc = 0.0;   // 20261021 ZJH 协方差（未归一）
    for (const Pt& p : pts) {
        dSrr += (p.dRow - m.dRow) * (p.dRow - m.dRow);
        dScc += (p.dCol - m.dCol) * (p.dCol - m.dCol);
        dSrc += (p.dRow - m.dRow) * (p.dCol - m.dCol);
    }
    const double n = static_cast<double>(pts.size());
    dSrr /= n;
    dScc /= n;
    dSrc /= n;
    m.dTheta = 0.5 * std::atan2(2.0 * dSrc, dScc - dSrr);                        // 20261021 ZJH 主方向（相对列轴）
    const double dMean = 0.5 * (dSrr + dScc), dDiff = std::sqrt(0.25 * (dScc - dSrr) * (dScc - dSrr) + dSrc * dSrc);
    m.dL1 = dMean + dDiff;   // 20261021 ZJH 大特征值（主方向的方差）
    m.dL2 = dMean - dDiff;   // 20261021 ZJH 小特征值（垂直方向的方差；共线时 ≈ 0）
    return m;
}

// 20261021 ZJH 拟合直线前按主方向的投影排：fit_line_contour_xld 的起止点是首末两个轮廓点在拟合线上的投影，
// 排好之后它们就是这组点沿线方向的两端（不排的话端点取决于上游给点的次序）
void sortAlongPrincipalAxis(std::vector<Pt>& pts, const Moments& m) {
    const double dUc = std::cos(m.dTheta), dUr = std::sin(m.dTheta);   // 20261021 ZJH 主方向单位向量（列, 行）
    std::stable_sort(pts.begin(), pts.end(), [&](const Pt& a, const Pt& b) {
        return (a.dCol - m.dCol) * dUc + (a.dRow - m.dRow) * dUr < (b.dCol - m.dCol) * dUc + (b.dRow - m.dRow) * dUr;
    });
}

// 20261021 ZJH 拟合圆前按绕质心的角度排：轮廓的点序就是 gen_contour_polygon_xld 连线的走向。
// 不能省（Q16a 评审 B-I3 提议删掉，实测反证）：12 个圆上点 + 2 个离群点按原序给，几何·Tukey 报 HALCON #3263「Circle fitting failed」；排好就正常
void sortAroundCentroid(std::vector<Pt>& pts, const Moments& m) {
    std::stable_sort(pts.begin(), pts.end(), [&](const Pt& a, const Pt& b) {
        return std::atan2(a.dRow - m.dRow, a.dCol - m.dCol) < std::atan2(b.dRow - m.dRow, b.dCol - m.dCol);   // 20261021 ZJH 图像坐标下的角度
    });
}

// 20261021 ZJH 中位数（副本上 nth_element）
double medianOf(std::vector<double> v) {
    const std::size_t n = v.size() / 2;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n), v.end());
    if (v.size() % 2 == 1) return v[n];
    const double dHi = v[n];
    return 0.5 * (*std::max_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n)) + dHi);   // 20261021 ZJH 偶数个：中间两个的均值
}

// 20261021 ZJH 鲁棒法（HALCON 的 Huber / Tukey / drop / gauss）——残差只算内点（取舍 A-h，同找圆只算 used_edges）
bool isRobust(const QString& strMethod) {
    return strMethod.contains(QLatin1String("huber")) || strMethod.contains(QLatin1String("tukey")) || strMethod == QLatin1String("drop") ||
           strMethod == QLatin1String("gauss");
}
}

QVector<abi::FieldDesc> FitPointsTool::outputFields() const {
    // 20261021 ZJH 两种形状的字段都声明（另一种写 NaN），下游按名取；名字口径同找圆 / 拟合直线
    return {field("row", "圆心行", QMetaType::Double, "px"), field("col", "圆心列", QMetaType::Double, "px"),
            field("radius", "半径", QMetaType::Double, "px"), field("diameter", "直径", QMetaType::Double, "px"),
            field("row1", "起点行", QMetaType::Double, "px"), field("col1", "起点列", QMetaType::Double, "px"),
            field("row2", "终点行", QMetaType::Double, "px"), field("col2", "终点列", QMetaType::Double, "px"),
            field("phi", "角度", QMetaType::Double, "deg"), field("length", "长度", QMetaType::Double, "px"),
            field("rms", "拟合残差 RMS", QMetaType::Double, "px"), field("maxDist", "最大残差", QMetaType::Double, "px"),
            field("count", "点数", QMetaType::Int), field("inliers", "内点数", QMetaType::Int),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

bool FitPointsTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    return m_params.fromSet(params, pErr);
}

abi::ToolStatus FitPointsTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260903 ZJH S1 约定：每轮先清本节点全部输出，失败路径下游看到的是「没有」而不是上一轮的旧值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"row", "col", "radius", "diameter", "row1", "col1", "row2", "col2", "phi", "length", "rms", "maxDist"}) {
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    }
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("inliers"), {0});
    // 20261021 ZJH 读点：上游缺字段 / 不等长 / 不是数 = 接线错误（BadInput）；NaN / Inf 的点 = 上游这一个没量到，跳过
    const QString strFrom = m_params.pointsFrom();   // 20261021 ZJH 上游节点名
    if (strFrom.isEmpty()) {
        ctx.strError = QCoreApplication::translate("FitPointsTool", "没填「点来自」（上游节点名）");
        return abi::ToolStatus::BadInput;
    }
    const QString strRowsKey = abi::ResultTable::keyOf(strFrom, QStringLiteral("rows"));   // 20261021 ZJH 行列表的键
    const QString strColsKey = abi::ResultTable::keyOf(strFrom, QStringLiteral("cols"));   // 20261021 ZJH 列列表的键
    if (!table.hasScalar(strRowsKey) || !table.hasScalar(strColsKey)) {
        ctx.strError = QCoreApplication::translate("FitPointsTool", "上游缺点列表：%1 / %2（要接斑点、匹配、卡尺阵列这类出 rows / cols 的节点）").arg(strRowsKey, strColsKey);
        return abi::ToolStatus::BadInput;
    }
    const QVariantList lstRows = table.scalar(strRowsKey), lstCols = table.scalar(strColsKey);   // 20261021 ZJH 两个列表
    if (lstRows.size() != lstCols.size()) {
        ctx.strError = QCoreApplication::translate("FitPointsTool", "上游的行、列列表不等长（%1 对 %2）").arg(lstRows.size()).arg(lstCols.size());
        return abi::ToolStatus::BadInput;
    }
    std::vector<Pt> pts;   // 20261021 ZJH 有效点
    pts.reserve(static_cast<std::size_t>(lstRows.size()));
    for (qsizetype i = 0; i < lstRows.size(); ++i) {
        const QVariant& vR = lstRows[i];
        const QVariant& vC = lstCols[i];
        if (vR.typeId() == QMetaType::QString || vC.typeId() == QMetaType::QString || !vR.canConvert<double>() || !vC.canConvert<double>()) {   // 20261021 ZJH 字符串当数会静默变 0：按接线错误
            ctx.strError = QCoreApplication::translate("FitPointsTool", "上游点列表第 %1 项不是数值").arg(i + 1);
            return abi::ToolStatus::BadInput;
        }
        const double dR = vR.toDouble(), dC = vC.toDouble();
        if (!std::isfinite(dR) || !std::isfinite(dC)) continue;   // 20261021 ZJH 这一个没量到（NaN）/ 算坏了（Inf，评审 A-A7）：跳过
        pts.push_back(Pt{dR, dC});
    }
    const bool bCircle = m_params.isCircle();   // 20261021 ZJH 拟合成圆
    const int nCount = static_cast<int>(pts.size());   // 20261021 ZJH 参与拟合的点数
    table.setScalar(ctx.strNode, QStringLiteral("count"), {nCount});
    const int nNeed = std::max(m_params.minPoints(), bCircle ? 3 : 2);   // 20261021 ZJH 至少几个
    const bool bCountOk = abi::CheckItem::inRange(static_cast<double>(nCount), m_params.countMin(), m_params.countMax());
    QVector<abi::OverlayItem> ov;   // 20261021 ZJH 叠加
    for (int i = 0; i < nCount && i < kMaxPointOverlay; ++i) {   // 20261021 ZJH 各点小圈（参与拟合的）
        abi::OverlayItem dot;
        dot.kind = abi::OverlayKind::Circle;
        dot.color = abi::OverlayColor::Info;
        dot.dRow = pts[static_cast<std::size_t>(i)].dRow;
        dot.dCol = pts[static_cast<std::size_t>(i)].dCol;
        dot.dRadius = 2.0;
        ov.push_back(dot);
    }
    double dRow = dNaN, dCol = dNaN, dRadius = dNaN;                     // 20261021 ZJH 圆
    double dR1 = dNaN, dC1 = dNaN, dR2 = dNaN, dC2 = dNaN, dPhiDeg = dNaN;   // 20261021 ZJH 线
    double dRms = dNaN, dMaxDist = dNaN;                                 // 20261021 ZJH 残差
    int nInliers = 0;                                                    // 20261021 ZJH 内点数
    QString strRmsNote;                                                  // 20261021 ZJH 残差没算的原因（检查项备注）
    const Moments mom = nCount > 0 ? momentsOf(pts) : Moments();         // 20261021 ZJH 二阶矩
    if (nCount < nNeed) {   // 20261021 ZJH 点不够：业务 NG（孔漏检、件没来），不是设备故障
        ctx.strError = QCoreApplication::translate("FitPointsTool", "点不够：%1 个（至少 %2 个）").arg(nCount).arg(nNeed);
    } else if (mom.dL1 < 1e-12) {   // 20261021 ZJH 评审 A-A10：点全重合——圆、线都拟合不了（业务 NG，不让 HALCON 抛成设备故障）
        ctx.strError = QCoreApplication::translate("FitPointsTool", "点全重合在一处，拟合不了");
    } else if (bCircle && mom.dL2 < 1e-9 * mom.dL1) {   // 20261021 ZJH 点全共线：拟合不了圆（半径趋于无穷）
        ctx.strError = QCoreApplication::translate("FitPointsTool", "点全在一条直线上，拟合不了圆");
    } else {
        try {
            if (bCircle) sortAroundCentroid(pts, mom);   // 20261021 ZJH 连成一圈（不排鲁棒法会拟不出，见函数注释）
            else sortAlongPrincipalAxis(pts, mom);       // 20261021 ZJH 首末是两端
            std::vector<double> vecR, vecC;   // 20261021 ZJH 点（一次构造 HTuple，评审 A-A11）
            vecR.reserve(pts.size());
            vecC.reserve(pts.size());
            for (const Pt& p : pts) {
                vecR.push_back(p.dRow);
                vecC.push_back(p.dCol);
            }
            HalconCpp::HXLDCont xld;
            xld.GenContourPolygonXld(HalconCpp::HTuple(vecR.data(), static_cast<Hlong>(vecR.size())), HalconCpp::HTuple(vecC.data(), static_cast<Hlong>(vecC.size())));
            std::vector<double> vecE;   // 20261021 ZJH 各点的有符号残差
            vecE.reserve(pts.size());
            QString strMethod;          // 20261021 ZJH 这次用的方法
            if (bCircle) {
                strMethod = m_params.circleMethod();
                const std::string strAlg = strMethod.toStdString();   // 20261021 ZJH Algorithm
                double dStart = 0.0, dEnd = 0.0;   // 20261021 ZJH 起止角（不出：点序不定，没有意义）
                HalconCpp::HString hsOrder;        // 20261021 ZJH 点序（不用）
                // 20261021 ZJH MaxNumPoints -1 = 全部点；MaxClosureDist 0、ClippingEndPoints 0；迭代 3 次（文档缺省）
                xld.FitCircleContourXld(strAlg.c_str(), -1, 0.0, 0, 3, m_params.clipFactor(), &dRow, &dCol, &dRadius, &dStart, &dEnd, &hsOrder);
                for (const Pt& p : pts) vecE.push_back(std::hypot(p.dRow - dRow, p.dCol - dCol) - dRadius);
            } else {
                strMethod = m_params.lineMethod();
                const std::string strAlg = strMethod.toStdString();   // 20261021 ZJH Algorithm
                double dNr = 0.0, dNc = 0.0, dDist = 0.0;   // 20261021 ZJH 法向与原点距离（Hesse 式）
                // 20261021 ZJH 迭代 5 次（文档缺省）；起止点 = 首末两个点在拟合线上的投影（已按主方向排过）
                xld.FitLineContourXld(strAlg.c_str(), -1, 0, 5, m_params.clipFactor(), &dR1, &dC1, &dR2, &dC2, &dNr, &dNc, &dDist);
                for (const Pt& p : pts) vecE.push_back(dNr * p.dRow + dNc * p.dCol - dDist);
                dPhiDeg = std::atan2(-(dR2 - dR1), dC2 - dC1) * kRadToDeg;   // 20261021 ZJH 同拟合直线：行向下为正，行差取负再 atan2
            }
            // 20261021 ZJH 残差（取舍 A-h，评审 A-A4 / B-I2）：最大残差按全部点；rms 只算内点、去均值——
            // 鲁棒法的内点 = |e − 中位| ≤ 剔除系数 × 1.4826 × MAD（与 HALCON 的 ClippingFactor 同一个意思）；最小二乘类全部点都是内点
            dMaxDist = 0.0;
            for (double e : vecE) dMaxDist = std::max(dMaxDist, std::abs(e));
            std::vector<double> vecIn;   // 20261021 ZJH 内点的残差
            if (isRobust(strMethod)) {
                const double dMed = medianOf(vecE);   // 20261021 ZJH 中位残差
                std::vector<double> vecAbs;
                vecAbs.reserve(vecE.size());
                for (double e : vecE) vecAbs.push_back(std::abs(e - dMed));
                const double dSigma = std::max(kMadToSigma * medianOf(vecAbs), 1e-6);   // 20261021 ZJH 稳健标准差（下限 1e-6：完美点 + 离群点时 MAD 为 0）
                for (double e : vecE) {
                    if (std::abs(e - dMed) <= m_params.clipFactor() * dSigma) vecIn.push_back(e);
                }
            } else {
                vecIn = vecE;
            }
            nInliers = static_cast<int>(vecIn.size());
            const int nMinIn = bCircle ? 4 : 3;   // 20261021 ZJH 同找圆 / 拟合直线：圆少于 4、线少于 3 个内点时没有自由度，rms 恒 0 没意义
            if (nInliers >= nMinIn) {
                double dMean = 0.0;
                for (double e : vecIn) dMean += e;
                dMean /= static_cast<double>(vecIn.size());
                double dSq = 0.0;
                for (double e : vecIn) dSq += (e - dMean) * (e - dMean);
                dRms = std::sqrt(dSq / static_cast<double>(vecIn.size()));
            } else {
                strRmsNote = QCoreApplication::translate("FitPointsTool", "内点只有 %1 个（圆要 4 个、线要 3 个才算残差）").arg(nInliers);
            }
        } catch (HalconCpp::HException& e) {
            ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
            return abi::ToolStatus::Failed;
        }
    }
    // 20261021 ZJH 判定：点数、（圆）直径、残差 RMS。检查项行数按形状定（形状是配方参数，一个配方之内稳定）。
    // rms 算不出（内点不够）时：没设上限就判过（写备注）、设了上限判不过（同卡尺节距的口径，取舍 A-c）
    const double dDiameter = std::isnan(dRadius) ? dNaN : 2.0 * dRadius;
    const bool bDiameterOk = !bCircle || abi::CheckItem::inRange(dDiameter, m_params.diameterMin(), m_params.diameterMax());
    // 20261021 ZJH 点重合 / 共线（拟合不了）时这一项也判不过、备注写原因——检查项里看得出整件为什么 NG
    if (nCount >= nNeed && !ctx.strError.isEmpty()) strRmsNote = ctx.strError;
    const bool bRmsOk = std::isnan(dRms) ? (nCount >= nNeed && ctx.strError.isEmpty() && m_params.rmsMax() >= 1e9) : dRms <= m_params.rmsMax();
    const bool bOk = bCountOk && nCount >= nNeed && ctx.strError.isEmpty() && bDiameterOk && bRmsOk;
    abi::CheckItem itCount;
    itCount.strName = QStringLiteral("点数");
    itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
    itCount.dValue = static_cast<double>(nCount);
    itCount.dMin = m_params.countMin();
    itCount.dMax = m_params.countMax();
    itCount.bOk = bCountOk && nCount >= nNeed;   // 20261021 ZJH 点不够拟合也算这一条不过（现场一眼看出是「少点」）
    QVector<abi::CheckItem> vecItems{itCount};
    if (bCircle) {
        abi::CheckItem itDia;
        itDia.strName = QStringLiteral("直径");
        itDia.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("diameter"));
        itDia.dValue = dDiameter;
        itDia.dMin = m_params.diameterMin();
        itDia.dMax = m_params.diameterMax();
        itDia.strUnit = QStringLiteral("px");
        itDia.bOk = bDiameterOk;
        vecItems << itDia;
    }
    abi::CheckItem itRms;
    itRms.strName = QStringLiteral("残差 RMS");
    itRms.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("rms"));
    itRms.dValue = dRms;
    itRms.dMin = -1e9;
    itRms.dMax = m_params.rmsMax();
    itRms.strUnit = QStringLiteral("px");
    itRms.bOk = bRmsOk;
    itRms.strNote = strRmsNote;   // 20261021 ZJH 没算的原因（评审 B-M5：NaN 判过时说明为什么）
    vecItems << itRms;
    const abi::OverlayColor color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;   // 20261021 ZJH 拟合几何的颜色跟整体判定
    if (bCircle && !std::isnan(dRadius)) {   // 20261021 ZJH 拟合圆
        abi::OverlayItem c;
        c.kind = abi::OverlayKind::Circle;
        c.color = color;
        c.dRow = dRow;
        c.dCol = dCol;
        c.dRadius = dRadius;
        ov.push_back(c);
    } else if (!bCircle && !std::isnan(dR1)) {   // 20261021 ZJH 拟合线段
        abi::OverlayItem l;
        l.kind = abi::OverlayKind::Polyline;
        l.color = color;
        l.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};   // 20261021 ZJH x = 列、y = 行
        ov.push_back(l);
    }
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dRow});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dCol});
    table.setScalar(ctx.strNode, QStringLiteral("radius"), {dRadius});
    table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dDiameter});
    table.setScalar(ctx.strNode, QStringLiteral("row1"), {dR1});
    table.setScalar(ctx.strNode, QStringLiteral("col1"), {dC1});
    table.setScalar(ctx.strNode, QStringLiteral("row2"), {dR2});
    table.setScalar(ctx.strNode, QStringLiteral("col2"), {dC2});
    table.setScalar(ctx.strNode, QStringLiteral("phi"), {dPhiDeg});
    table.setScalar(ctx.strNode, QStringLiteral("length"), {std::isnan(dR1) ? dNaN : std::hypot(dR2 - dR1, dC2 - dC1)});
    table.setScalar(ctx.strNode, QStringLiteral("rms"), {dRms});
    table.setScalar(ctx.strNode, QStringLiteral("maxDist"), {dMaxDist});
    table.setScalar(ctx.strNode, QStringLiteral("inliers"), {nInliers});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
    return abi::ToolStatus::Ok;   // 20261021 ZJH 点不够 / 退化 / 判不过都是业务结果：ok=false、状态 Ok
}

}
