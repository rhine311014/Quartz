#include "ContourDefectTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/rectOverlay/centerOutsideImage 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <string>
#include <vector>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

// 20260913 ZJH 一段缺陷。dPeak 带符号：正 = 毛刺（凸出理想几何）、负 = 缺口（凹进去）
struct DefectSeg {
    double dPeak = 0.0;
    double dLength = 0.0;
    double dRow = 0.0, dCol = 0.0;
};

// 20260913 ZJH 直线的有符号垂距。符号约定与 GeoCalcTool::signedDistToLine 同一套
//（以线的方向为行进方向，左侧为正），不另立一套
double signedResidualLine(double dR, double dC, double dR1, double dC1, double dR2, double dC2) {
    const double dDR = dR2 - dR1, dDC = dC2 - dC1;
    const double dLen = std::hypot(dDR, dDC);
    if (!(dLen > 1e-12)) return std::numeric_limits<double>::quiet_NaN();
    return ((dC - dC1) * dDR - (dR - dR1) * dDC) / dLen;
}

// 20260913 ZJH 把连续超差的点并成段。**不逐点计数**：一个 40 px 宽的缺口是一个缺陷不是四十个。
// nGapMax 允许段内断开若干点，免得边缘噪声把一个缺口切成两半；
// 弧长小于 dMinLength 的段丢弃（单点毛刺多半是噪声）。
// 弧长按沿轮廓的折线长度累加，不是首末两点的直线距离——弯曲的边上两者差很多
QVector<DefectSeg> groupSegments(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols,
                                 const std::vector<double>& vecResidual,
                                 double dTol, int nGapMax, double dMinLength) {
    QVector<DefectSeg> out;
    const Hlong nN = htRows.Length();
    Hlong i = 0;
    while (i < nN) {
        if (!(std::abs(vecResidual[static_cast<std::size_t>(i)]) > dTol)) { ++i; continue; }
        DefectSeg seg;
        seg.dPeak = vecResidual[static_cast<std::size_t>(i)];
        seg.dRow = htRows[i].D();
        seg.dCol = htCols[i].D();
        Hlong nEnd = i, nGap = 0;
        for (Hlong j = i + 1; j < nN; ++j) {
            const double d = vecResidual[static_cast<std::size_t>(j)];
            if (std::abs(d) > dTol) {
                nEnd = j;
                nGap = 0;
                if (std::abs(d) > std::abs(seg.dPeak)) {
                    seg.dPeak = d;
                    seg.dRow = htRows[j].D();
                    seg.dCol = htCols[j].D();
                }
            } else if (++nGap > nGapMax) {
                break;
            }
        }
        double dLen = 0.0;
        for (Hlong k = i; k < nEnd; ++k)
            dLen += std::hypot(htRows[k + 1].D() - htRows[k].D(), htCols[k + 1].D() - htCols[k].D());
        seg.dLength = dLen;
        if (dLen >= dMinLength) out.push_back(seg);
        i = nEnd + 1;
    }
    return out;
}

}   // namespace

QVector<abi::FieldDesc> ContourDefectTool::outputFields() const {
    return {field("count", "缺陷个数", QMetaType::Int),
            field("maxOutward", "毛刺高度", QMetaType::Double, "px"),
            field("maxInward", "缺口深度", QMetaType::Double, "px"),
            field("maxLength", "最长缺陷", QMetaType::Double, "px"),
            field("totalLength", "缺陷总长", QMetaType::Double, "px"),
            field("row", "最大偏差行", QMetaType::Double, "px"), field("col", "最大偏差列", QMetaType::Double, "px"),
            // 20260913 ZJH 整条轮廓与理想几何的**聚合**残差，与形位公差（M6b 给拟合直线/找圆加的
            // 直线度/圆度）是同一类读数；本节点的 count/maxInward 才是「哪儿、多深」
            field("fitResidual", "拟合残差", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ContourDefectTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    for (const char* szKey : {"maxOutward", "maxInward", "maxLength", "totalLength", "row", "col", "fitResidual"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("ContourDefectTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dImgW = static_cast<double>(img.Width()), dImgH = static_cast<double>(img.Height());
        const DefectRoi roi = m_params.roi();
        // ROI 过基准系：中心走像素口径、角度加基准旋转、两个半长按各自方向的尺度缩放
        //（与八个带 ROI 的算子同一套约定，口径判定见 abi/BaseTransform.h）
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);
        const double dLen1 = roi.dLen1 * sc.dAlongLen1, dLen2 = roi.dLen2 * sc.dAlongLen2;
        QVector<abi::OverlayItem> ov;
        ov.push_back(rectOverlay(ptBase.dRow, ptBase.dCol, dPhi, dLen1, dLen2));
        if (centerOutsideImage(ptBase.dRow, ptBase.dCol, dImgW, dImgH)) {
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "检测区域中心 (%1, %2) 被基准推出图外")
                               .arg(ptBase.dRow, 0, 'f', 1).arg(ptBase.dCol, 0, 'f', 1);
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;   // 业务 NG，不是设备故障
        }

        HalconCpp::HRegion hoRoi;
        hoRoi.GenRectangle2(ptBase.dRow, ptBase.dCol, dPhi, dLen1, dLen2);
        // 20260913 ZJH 提边在 ROI 内做：reduce_domain 之后 edges_sub_pix 只在域内算，
        // 既省时间又避免把 ROI 外的边引进来
        // 20260929 ZJH 讲义精读 P2：给 edges_sub_pix 套单帧上限（守卫出作用域即清——卡尺、找圆在同一工位线程上
        // 也调 edges_sub_pix，不清就漏给它们）。超时抛 #9400、结果全丢：只接这一个码，按业务 NG 早退，
        // 与上面「区域中心出图」、下面「提不到够长的轮廓」同一种早退；别的错照旧冒到外层判 Failed
        HalconCpp::HXLDCont hoEdges;
        try {
            const ScopedOperatorTimeout guard("edges_sub_pix", m_params.timeoutMs());
            // 20260929 ZJH 规范审查 P0-4：阈值必须包成 HTuple、滤波器名写成 HString。原来直接传 ("canny", double, double, double)，
            // 重载决议落到 (const char*, double, Hlong, Hlong)——标准转换胜过用户定义转换，阈值的小数被静默截掉（界面填 20.5
            // 实际按 20），而 Qt 头全局关了 C4244，编译零告警。写法与 38边缘图 EdgeImageTool 同款
            hoEdges = img.ReduceDomain(hoRoi).EdgesSubPix(HalconCpp::HString("canny"), m_params.edgeAlpha(),
                                                          HalconCpp::HTuple(m_params.edgeLow()), HalconCpp::HTuple(m_params.edgeHigh()));
        } catch (HalconCpp::HException& e) {
            if (e.ErrorCode() != kErrOperatorTimeout) throw;
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "提边超时（edges_sub_pix 超过 %1 ms）没提完：缩小检测区域、调高提边阈值，或调大「单帧提边上限」")
                               .arg(ScopedOperatorTimeout::effectiveMs(m_params.timeoutMs()));
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;   // 业务 NG（ok 在开头已预写成 false），不是设备故障
        }
        // 20260913 ZJH 选轮廓：提边常把一条边打断成几截（噪声、对比度起伏），所以
        //   ① 先按长度筛掉碎片；
        //   ② 再把**端点相邻**的接回去（union_adjacent_contours_xld）——不接的话，
        //      一条边会被当成几条，每条各拟合一次，缺陷段也会在接缝处被切开；
        //   ③ 最后取**最长**的那条来拟合与并段。段不跨轮廓，否则两条不相邻的轮廓会被接缝粘成一段。
        // 「框里只能有想检的那条边」由用户画 ROI 保证——算子不猜「该拟合哪一条」，
        // 猜错了现场根本看不出来（与卡尺/拟合直线同一条约定）
        const HalconCpp::HXLDCont hoSel = hoEdges.SelectContoursXld(
            "contour_length", m_params.minContourLength(), 1e9, -0.5, 0.5);
        if (hoSel.CountObj() == 0) {
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "区域内提不到够长的轮廓（最短轮廓 %1 px）：检查提边阈值与区域位置")
                               .arg(m_params.minContourLength(), 0, 'f', 1);
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;
        }
        // 20260916 ZJH M6e P3（书 10.3.2）：两种接法。端点相邻是原来的行为；共线只接同一条直线上的两截
        // （方向差 ≤ 0.1 rad、横向错位 ≤ 3 px），边被缺口/遮挡断开时不会把转角处的另一条边误接进来。
        // union_collinear_contours_xld 的 MaxDistRel 是「相对于两截长度」的间距上限，给 1.0 = 不由它限制，只由绝对间距管
        const HalconCpp::HXLDCont hoUnion = (m_params.joinMode() == QLatin1String("collinear"))
            ? hoSel.UnionCollinearContoursXld(m_params.joinGap(), 1.0, 3.0, 0.1, "attr_keep")
            : hoSel.UnionAdjacentContoursXld(m_params.joinGap(), 3.0, "attr_keep");
        HalconCpp::HXLDCont hoOne = hoUnion;
        if (hoUnion.CountObj() > 1) {
            const HalconCpp::HTuple htLen = hoUnion.LengthXld();
            Hlong nBest = 0;
            for (Hlong i = 1; i < htLen.Length(); ++i)
                if (htLen[i].D() > htLen[nBest].D()) nBest = i;
            hoOne = hoUnion.SelectObj(nBest + 1);   // HALCON 对象数组从 1 起
        }
        HalconCpp::HTuple htRows, htCols;
        hoOne.GetContourXld(&htRows, &htCols);
        const Hlong nPts = htRows.Length();
        if (nPts < 5) {
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "轮廓点太少（%1 个），拟合不了").arg(static_cast<int>(nPts));
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;
        }

        const bool bLine = m_params.shape() == QStringLiteral("line");
        const bool bEllipse = m_params.shape() == QStringLiteral("ellipse");
        const std::string strAlgo = m_params.fitAlgorithm().toStdString();
        std::vector<double> vecResidual(static_cast<std::size_t>(nPts), 0.0);
        double dFitResidual = dNaN;
        abi::OverlayItem itIdeal;
        if (bLine) {
            double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0, dNr = 0, dNc = 0, dDist = 0;
            // FitLineContourXld(Algorithm, MaxNumPoints, ClippingEndPoints, Iterations, ClippingFactor, 7 个出参)
            // ——已核实 HXLDCont.h:286 的 double* 重载。MaxNumPoints=-1 表示全用
            hoOne.FitLineContourXld(strAlgo.c_str(), -1, 0, 5, 2.0, &dR1, &dC1, &dR2, &dC2, &dNr, &dNc, &dDist);
            // 20260913 ZJH **给拟合线定向**。HALCON 返回的起止点方向取决于轮廓的遍历顺序，
            // 同一条边换个提边参数就可能左右颠倒——而残差的符号完全由方向决定，
            // 颠倒一次「毛刺」和「缺口」就整体互换了。拿 **ROI 的长轴方向**去定向：
            // rect2 的主轴方向是 (−sinφ, cosφ)，拟合方向与它反向就把两端对调。
            // 于是符号只取决于用户怎么摆 ROI，把 ROI 转 180° 就能翻过来——这是可解释、可控制的
            const double dAxisR = -std::sin(dPhi), dAxisC = std::cos(dPhi);
            if ((dR2 - dR1) * dAxisR + (dC2 - dC1) * dAxisC < 0.0) {
                std::swap(dR1, dR2);
                std::swap(dC1, dC2);
            }
            double dSumSq = 0.0;
            for (Hlong i = 0; i < nPts; ++i) {
                const double d = signedResidualLine(htRows[i].D(), htCols[i].D(), dR1, dC1, dR2, dC2);
                vecResidual[static_cast<std::size_t>(i)] = d;
                dSumSq += d * d;
            }
            // 20260913 ZJH **`fit_line_contour_xld` 的 Dist 不是残差**，是直线的 Hesse 法式里那个
            // 「到原点的距离」（Nr·r + Nc·c − Dist = 0）。照着名字当残差用，一条行 199.5 的水平边
            // 会报出 fitResidual = 199.5（本任务实测踩到）。残差自己按均方根算，与圆那支同一口径。
            // dNr/dNc/dDist 三个出参这里都用不上，留着只为对上签名
            (void)dNr; (void)dNc; (void)dDist;
            dFitResidual = std::sqrt(dSumSq / static_cast<double>(nPts));
            itIdeal.kind = abi::OverlayKind::Polyline;
            itIdeal.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};
        } else if (bEllipse) {
            double dEr = 0, dEc = 0, dEPhi = 0, dR1 = 0, dR2 = 0, dStart = 0, dEnd = 0;
            HalconCpp::HString hsOrder;
            // FitEllipseContourXld(Algorithm, MaxNumPoints, MaxClosureDist, ClippingEndPoints,
            //                      **VossTabSize**, Iterations, ClippingFactor, 8 个出参)
            // ——已核实 HXLDCont.h:325。比圆多一个 VossTabSize（Voss 查表法的表长，官方例程用 200），
            // 漏掉它会挑到别的重载或直接编不过
            hoOne.FitEllipseContourXld(strAlgo.c_str(), -1, 0.0, 0, 200, 3, 2.0,
                                       &dEr, &dEc, &dEPhi, &dR1, &dR2, &dStart, &dEnd, &hsOrder);
            if (!(dR1 > 0.0) || !(dR2 > 0.0)) {
                ctx.strError = QCoreApplication::translate("ContourDefectTool", "椭圆拟合失败（半轴 %1 / %2）：轮廓点不足或不成椭圆")
                                   .arg(dR1, 0, 'f', 2).arg(dR2, 0, 'f', 2);
                table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
                return abi::ToolStatus::Ok;
            }
            // 20260913 ZJH 椭圆**没有闭式最近点**（点到椭圆要解四次方程）。做法：按细分辨率生成
            // 理想椭圆轮廓，再用 distance_pc 批量求距离。采样误差有界——分辨率 dRes 时相邻两点的
            // 弦高误差约 dRes²/(8·R_min)，取 1.0 px、R_min=80 时是 0.0016 px，远小于缺陷判据的量级
            HalconCpp::HXLDCont hoIdeal;
            hoIdeal.GenEllipseContourXld(dEr, dEc, dEPhi, dR1, dR2, 0.0, 6.28318530717958647692,
                                         "positive", 1.0);
            HalconCpp::HTuple htDistMin, htDistMax;
            hoIdeal.DistancePc(htRows, htCols, &htDistMin, &htDistMax);
            // **distance_pc 给的是无符号距离**，符号必须另判：把点转进椭圆自身坐标系，
            // 代进归一化式 (u/r1)²+(v/r2)²，大于 1 在外（正 = 毛刺）、小于 1 在内（负 = 缺口）。
            // 这一步写反的话缺口会跑进 maxOutward，而绝对值仍然是对的——只判深度的用例照不出来，
            // 所以用例里专门立了一条「内凹必须进 maxInward」（TestContourDefect ④）
            const double dCos = std::cos(dEPhi), dSin = std::sin(dEPhi);
            double dSumSq = 0.0;
            for (Hlong i = 0; i < nPts; ++i) {
                const double dDr = htRows[i].D() - dEr, dDc = htCols[i].D() - dEc;
                const double u = -dDr * dSin + dDc * dCos;   // 沿长轴（与 FindEllipse 的叠加同一套基）
                const double v = dDr * dCos + dDc * dSin;    // 沿短轴
                const double dNorm = (u / dR1) * (u / dR1) + (v / dR2) * (v / dR2);
                const double d = (dNorm >= 1.0 ? 1.0 : -1.0) * htDistMin[i].D();
                vecResidual[static_cast<std::size_t>(i)] = d;
                dSumSq += d * d;
            }
            dFitResidual = std::sqrt(dSumSq / static_cast<double>(nPts));
            // OverlayKind 没有 Ellipse 这一档，折线近似（与找椭圆 FindEllipseTool 同一套画法）
            itIdeal.kind = abi::OverlayKind::Polyline;
            constexpr int kSeg = 96;
            itIdeal.pts.reserve(kSeg + 1);
            for (int k = 0; k <= kSeg; ++k) {
                const double t = 2.0 * 3.14159265358979323846 * (static_cast<double>(k) / kSeg);
                const double uu = dR1 * std::cos(t), ww = dR2 * std::sin(t);
                itIdeal.pts.push_back(QPointF(dEc + uu * dCos + ww * dSin, dEr - uu * dSin + ww * dCos));
            }
        } else {
            double dCr = 0, dCc = 0, dRad = 0, dStart = 0, dEnd = 0;
            HalconCpp::HString hsOrder;
            // FitCircleContourXld(Algorithm, MaxNumPoints, MaxClosureDist, ClippingEndPoints,
            //                     Iterations, ClippingFactor, 6 个出参，最后一个是 HString*)
            hoOne.FitCircleContourXld(strAlgo.c_str(), -1, 0.0, 0, 3, 2.0, &dCr, &dCc, &dRad, &dStart, &dEnd, &hsOrder);
            // 圆的符号没有歧义：**离圆心更远为正**（毛刺），更近为负（缺口）
            double dSumSq = 0.0;
            for (Hlong i = 0; i < nPts; ++i) {
                const double d = std::hypot(htRows[i].D() - dCr, htCols[i].D() - dCc) - dRad;
                vecResidual[static_cast<std::size_t>(i)] = d;
                dSumSq += d * d;
            }
            // 20260913 ZJH 圆拟合不像直线那样直接给残差出参，自己算均方根。
            // 这里**不能**用「超差点也算进去」之外的花样——RMS 就是把全部点算进去，
            // 与直线那支的 Dist（同样是全部点的加权平均距离）口径一致
            dFitResidual = std::sqrt(dSumSq / static_cast<double>(nPts));
            itIdeal.kind = abi::OverlayKind::Circle;
            itIdeal.dRow = dCr; itIdeal.dCol = dCc; itIdeal.dRadius = dRad;
        }

        const QVector<DefectSeg> vecSegs = groupSegments(htRows, htCols, vecResidual,
                                                         m_params.tolerance(), m_params.gapMax(),
                                                         m_params.minDefectLength());
        // 20260913 ZJH 没有缺陷时极值是 **0** 不是 NaN：「一处也没超差」是一个有意义的读数，
        // 而 NaN 在本仓库的约定里表示「量不出来」。挂了上限时 0 自然合格，不需要为 NaN 另写特判
        double dMaxOut = 0.0, dMaxIn = 0.0, dMaxLen = 0.0, dTotalLen = 0.0;
        double dPeakRow = dNaN, dPeakCol = dNaN, dPeakAbs = 0.0;
        for (const DefectSeg& s : vecSegs) {
            if (s.dPeak > dMaxOut) dMaxOut = s.dPeak;
            if (-s.dPeak > dMaxIn) dMaxIn = -s.dPeak;
            if (s.dLength > dMaxLen) dMaxLen = s.dLength;
            dTotalLen += s.dLength;
            if (std::abs(s.dPeak) > dPeakAbs) { dPeakAbs = std::abs(s.dPeak); dPeakRow = s.dRow; dPeakCol = s.dCol; }
        }
        const qsizetype nCount = vecSegs.size();   // 20260929 ZJH 缺陷段数；与容器同型不收窄

        auto le = [](double dValue, double dLimit) { return dLimit >= 1e9 || dValue <= dLimit; };
        const bool bOutOk = le(dMaxOut, m_params.outwardMax());
        const bool bInOk = le(dMaxIn, m_params.inwardMax());
        const bool bCountOk = le(static_cast<double>(nCount), m_params.countMax());
        const bool bLenOk = le(dMaxLen, m_params.lengthMax());
        const bool bOk = bOutOk && bInOk && bCountOk && bLenOk;

        // 叠加：理想几何（Info）、实测轮廓（Info）、每段缺陷（判定色）、最大偏差点（十字）
        itIdeal.color = abi::OverlayColor::Info;
        ov.push_back(itIdeal);
        {
            abi::OverlayItem itContour;
            itContour.kind = abi::OverlayKind::Polyline;
            itContour.color = abi::OverlayColor::Info;
            // 20260913 ZJH 轮廓点上千时按步长抽稀：全推进显示包会把它撑大、拖慢界面线程。
            // 抽稀只影响画出来的线，不影响任何判定——判定用的是全部点
            const Hlong nStep = nPts > 2000 ? nPts / 2000 : 1;
            itContour.pts.reserve(static_cast<int>(nPts / nStep + 1));
            for (Hlong i = 0; i < nPts; i += nStep)
                itContour.pts.push_back(QPointF(htCols[i].D(), htRows[i].D()));
            if (itContour.pts.size() >= 2) ov.push_back(itContour);
        }
        {
            // 20260929 ZJH 规范审查 P1-1：画几段十字 = 段数与叠加上限取小；上限是 int 参数、段数受它约束，显式转换不会越界
            const int nDraw = (m_params.maxOverlay() > 0 && nCount > m_params.maxOverlay())
                                  ? m_params.maxOverlay() : static_cast<int>(nCount);
            for (int i = 0; i < nDraw; ++i) {
                abi::OverlayItem mark;
                mark.kind = abi::OverlayKind::Polyline;
                mark.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                // 每段画一个小十字标出峰值点——段本身已经在实测轮廓那条线上，再画一遍是重复
                constexpr double kCross = 6.0;
                mark.pts = {QPointF(vecSegs[i].dCol - kCross, vecSegs[i].dRow),
                            QPointF(vecSegs[i].dCol + kCross, vecSegs[i].dRow)};
                ov.push_back(mark);
                mark.pts = {QPointF(vecSegs[i].dCol, vecSegs[i].dRow - kCross),
                            QPointF(vecSegs[i].dCol, vecSegs[i].dRow + kCross)};
                ov.push_back(mark);
            }
        }

        table.setScalar(ctx.strNode, QStringLiteral("count"), {nCount});
        table.setScalar(ctx.strNode, QStringLiteral("maxOutward"), {dMaxOut});
        table.setScalar(ctx.strNode, QStringLiteral("maxInward"), {dMaxIn});
        table.setScalar(ctx.strNode, QStringLiteral("maxLength"), {dMaxLen});
        table.setScalar(ctx.strNode, QStringLiteral("totalLength"), {dTotalLen});
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dPeakRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dPeakCol});
        table.setScalar(ctx.strNode, QStringLiteral("fitResidual"), {dFitResidual});

        QVector<abi::CheckItem> items;
        auto addItem = [&](const QString& strName, const char* szField, double dValue,
                           double dMax, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;
            it.strName = strName;
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));
            it.dValue = dValue; it.dMin = -1e9; it.dMax = dMax;
            it.strUnit = QString::fromUtf8(szUnit);   /* 20260930 ZJH P6g 前置修复：「个」按 UTF-8 转 */ it.bOk = bItemOk;
            items.push_back(it);
        };
        addItem(QStringLiteral("毛刺高度"), "maxOutward", dMaxOut, m_params.outwardMax(), "px", bOutOk);
        addItem(QStringLiteral("缺口深度"), "maxInward", dMaxIn, m_params.inwardMax(), "px", bInOk);
        addItem(QStringLiteral("缺陷个数"), "count", static_cast<double>(nCount), m_params.countMax(), "个", bCountOk);
        addItem(QStringLiteral("最长缺陷"), "maxLength", dMaxLen, m_params.lengthMax(), "px", bLenOk);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        if (!bOk) {
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "轮廓有缺陷：%1 处，毛刺 %2、缺口 %3、最长 %4")
                               .arg(nCount).arg(dMaxOut, 0, 'f', 2).arg(dMaxIn, 0, 'f', 2).arg(dMaxLen, 0, 'f', 1);
        }
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
