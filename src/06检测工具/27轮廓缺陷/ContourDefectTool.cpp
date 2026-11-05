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
    double dPeak = 0.0;  // 20261031 ZJH 段内偏得最远那一点的有符号残差
    double dLength = 0.0;  // 20261031 ZJH 段沿轮廓的弧长（px）
    double dRow = 0.0, dCol = 0.0;  // 20261031 ZJH 峰值点的行列坐标
};

// 20260913 ZJH 直线的有符号垂距。符号约定与 GeoCalcTool::signedDistToLine 同一套
//（以线的方向为行进方向，左侧为正），不另立一套
double signedResidualLine(double dR, double dC, double dR1, double dC1, double dR2, double dC2) {
    const double dDR = dR2 - dR1, dDC = dC2 - dC1;  // 20261031 ZJH 线段方向向量（行差、列差）
    const double dLen = std::hypot(dDR, dDC);       // 20261031 ZJH 线段长度，用来把叉积归一成距离
    if (!(dLen > 1e-12)) return std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 两端点重合时方向无定义，返回 NaN
    return ((dC - dC1) * dDR - (dR - dR1) * dDC) / dLen;                   // 20261031 ZJH 叉积除以长度即有符号垂距
}

// 20260913 ZJH 把连续超差的点并成段。**不逐点计数**：一个 40 px 宽的缺口是一个缺陷不是四十个。
// nGapMax 允许段内断开若干点，免得边缘噪声把一个缺口切成两半；
// 弧长小于 dMinLength 的段丢弃（单点毛刺多半是噪声）。
// 弧长按沿轮廓的折线长度累加，不是首末两点的直线距离——弯曲的边上两者差很多
QVector<DefectSeg> groupSegments(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols,
                                 const std::vector<double>& vecResidual,
                                 double dTol, int nGapMax, double dMinLength) {
    QVector<DefectSeg> out;  // 20261031 ZJH 并好的缺陷段
    const Hlong nN = htRows.Length();  // 20261031 ZJH 轮廓点数
    Hlong i = 0;                       // 20261031 ZJH 当前扫描到的点
    while (i < nN) {                   // 20261031 ZJH 从头到尾扫一遍轮廓点
        if (!(std::abs(vecResidual[static_cast<std::size_t>(i)]) > dTol)) { ++i; continue; }  // 20261031 ZJH 不超差（含 NaN）就看下一点
        DefectSeg seg;                 // 20261031 ZJH 以这一点为起点开一段
        seg.dPeak = vecResidual[static_cast<std::size_t>(i)];  // 20261031 ZJH 峰值先取起点的残差
        seg.dRow = htRows[i].D();      // 20261031 ZJH 峰值点行坐标先取起点
        seg.dCol = htCols[i].D();      // 20261031 ZJH 峰值点列坐标先取起点
        Hlong nEnd = i, nGap = 0;      // 20261031 ZJH 段尾下标与当前连续合格点数
        for (Hlong j = i + 1; j < nN; ++j) {  // 20261031 ZJH 从起点往后延伸这一段
            const double d = vecResidual[static_cast<std::size_t>(j)];  // 20261031 ZJH 这一点的有符号残差
            if (std::abs(d) > dTol) {         // 20261031 ZJH 超差：段延伸到这一点
                nEnd = j;                     // 20261031 ZJH 段尾推到这一点
                nGap = 0;                     // 20261031 ZJH 连续合格计数清零
                if (std::abs(d) > std::abs(seg.dPeak)) {  // 20261031 ZJH 比当前峰值偏得更远就换峰值
                    seg.dPeak = d;                        // 20261031 ZJH 记新峰值（带符号）
                    seg.dRow = htRows[j].D();             // 20261031 ZJH 新峰值点的行坐标
                    seg.dCol = htCols[j].D();             // 20261031 ZJH 新峰值点的列坐标
                }
            } else if (++nGap > nGapMax) {                // 20261031 ZJH 合格点，连续合格超过容忍数就收段
                break;
            }
        }
        double dLen = 0.0;  // 20261031 ZJH 段弧长累加器
        for (Hlong k = i; k < nEnd; ++k)  // 20261031 ZJH 从段首到段尾逐对相邻点累加折线长
            dLen += std::hypot(htRows[k + 1].D() - htRows[k].D(), htCols[k + 1].D() - htCols[k].D());
        seg.dLength = dLen;               // 20261031 ZJH 记下段弧长
        if (dLen >= dMinLength) out.push_back(seg);  // 20261031 ZJH 太短的段当噪声丢掉
        i = nEnd + 1;                     // 20261031 ZJH 下一轮从段尾的后一点接着扫
    }
    return out;  // 20261031 ZJH 返回全部缺陷段
}

}   // namespace

// 20261031 ZJH 输出字段声明：界面、判定和下游节点按这些名字取值
QVector<abi::FieldDesc> ContourDefectTool::outputFields() const {
    // 20261031 ZJH 缺陷统计、最大偏差点、拟合残差，加上通过、检查项、叠加三个保留字段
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

// 20261031 ZJH 每帧执行：提边、稳健拟合、逐点有符号残差、并段、判定，写结果表与叠加
abi::ToolStatus ContourDefectTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「量不出来」的占位值
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项先清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加先清空
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 缺陷个数先写 0
    // 20261031 ZJH 其余数值读数先写 NaN
    for (const char* szKey : {"maxOutward", "maxInward", "maxLength", "totalLength", "row", "col", "fitResidual"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 上游图不在表里：接线错误
        // 20261031 ZJH 报出缺的是哪张图
        ctx.strError = QCoreApplication::translate("ContourDefectTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入缺失按 BadInput 报
    }
    try {  // 20261031 ZJH HALCON 异常统一在末尾接住，判 Failed
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游图
        // 20261031 ZJH 图幅，判 ROI 中心有没有出图用
        const double dImgW = static_cast<double>(img.Width()), dImgH = static_cast<double>(img.Height());
        const DefectRoi roi = m_params.roi();  // 20261031 ZJH 参考图坐标里的检测区域
        // ROI 过基准系：中心走像素口径、角度加基准旋转、两个半长按各自方向的尺度缩放
        //（与八个带 ROI 的算子同一套约定，口径判定见 abi/BaseTransform.h）
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);  // 20261031 ZJH 区域角度叠加基准的旋转
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);  // 20261031 ZJH 基准在区域两个轴向上的尺度
        const double dLen1 = roi.dLen1 * sc.dAlongLen1, dLen2 = roi.dLen2 * sc.dAlongLen2;  // 20261031 ZJH 两个半长各按自己方向的尺度缩放
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 本帧的叠加列表
        ov.push_back(rectOverlay(ptBase.dRow, ptBase.dCol, dPhi, dLen1, dLen2));            // 20261031 ZJH 先画检测区域框
        if (centerOutsideImage(ptBase.dRow, ptBase.dCol, dImgW, dImgH)) {                   // 20261031 ZJH 中心被推出图外：按业务 NG 早退
            // 20261031 ZJH 报出中心被推到了哪里
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "检测区域中心 (%1, %2) 被基准推出图外")
                               .arg(ptBase.dRow, 0, 'f', 1).arg(ptBase.dCol, 0, 'f', 1);
            // 20261031 ZJH 早退前也把区域框写进叠加，现场看得到框在哪
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;   // 业务 NG，不是设备故障
        }

        HalconCpp::HRegion hoRoi;         // 20261031 ZJH 检测区域（过完基准的旋转矩形）
        hoRoi.GenRectangle2(ptBase.dRow, ptBase.dCol, dPhi, dLen1, dLen2);  // 20261031 ZJH 按过完基准的中心、角度、半长生成
        // 20260913 ZJH 提边在 ROI 内做：reduce_domain 之后 edges_sub_pix 只在域内算，
        // 既省时间又避免把 ROI 外的边引进来
        // 20260929 ZJH 讲义精读 P2：给 edges_sub_pix 套单帧上限（守卫出作用域即清——卡尺、找圆在同一工位线程上
        // 也调 edges_sub_pix，不清就漏给它们）。超时抛 #9400、结果全丢：只接这一个码，按业务 NG 早退，
        // 与上面「区域中心出图」、下面「提不到够长的轮廓」同一种早退；别的错照旧冒到外层判 Failed
        HalconCpp::HXLDCont hoEdges;  // 20261031 ZJH 提出的亚像素边
        try {  // 20261031 ZJH 这一层只接超时码，别的异常照常往外抛
            const ScopedOperatorTimeout guard("edges_sub_pix", m_params.timeoutMs());  // 20261031 ZJH 守卫：给提边设单帧上限，出作用域即清
            // 20260929 ZJH 规范审查 P0-4：阈值必须包成 HTuple、滤波器名写成 HString。原来直接传 ("canny", double, double, double)，
            // 重载决议落到 (const char*, double, Hlong, Hlong)——标准转换胜过用户定义转换，阈值的小数被静默截掉（界面填 20.5
            // 实际按 20），而 Qt 头全局关了 C4244，编译零告警。写法与 38边缘图 EdgeImageTool 同款
            hoEdges = img.ReduceDomain(hoRoi).EdgesSubPix(HalconCpp::HString("canny"), m_params.edgeAlpha(),
                                                          HalconCpp::HTuple(m_params.edgeLow()), HalconCpp::HTuple(m_params.edgeHigh()));
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 提边抛了异常
            if (e.ErrorCode() != kErrOperatorTimeout) throw;  // 20261031 ZJH 不是超时就交给外层判 Failed
            // 20261031 ZJH 超时：报出实际生效的上限和三条改法
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "提边超时（edges_sub_pix 超过 %1 ms）没提完：缩小检测区域、调高提边阈值，或调大「单帧提边上限」")
                               .arg(ScopedOperatorTimeout::effectiveMs(m_params.timeoutMs()));
            // 20261031 ZJH 早退前也把区域框写进叠加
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
        if (hoSel.CountObj() == 0) {  // 20261031 ZJH 一条够长的轮廓都没有：业务 NG
            // 20261031 ZJH 报出最短轮廓的门槛
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "区域内提不到够长的轮廓（最短轮廓 %1 px）：检查提边阈值与区域位置")
                               .arg(m_params.minContourLength(), 0, 'f', 1);
            // 20261031 ZJH 早退前也把区域框写进叠加
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;  // 20261031 ZJH 业务 NG，ok 开头已预写成假
        }
        // 20260916 ZJH M6e P3（书 10.3.2）：两种接法。端点相邻是原来的行为；共线只接同一条直线上的两截
        // （方向差 ≤ 0.1 rad、横向错位 ≤ 3 px），边被缺口/遮挡断开时不会把转角处的另一条边误接进来。
        // union_collinear_contours_xld 的 MaxDistRel 是「相对于两截长度」的间距上限，给 1.0 = 不由它限制，只由绝对间距管
        const HalconCpp::HXLDCont hoUnion = (m_params.joinMode() == QLatin1String("collinear"))
            ? hoSel.UnionCollinearContoursXld(m_params.joinGap(), 1.0, 3.0, 0.1, "attr_keep")
            : hoSel.UnionAdjacentContoursXld(m_params.joinGap(), 3.0, "attr_keep");
        HalconCpp::HXLDCont hoOne = hoUnion;  // 20261031 ZJH 只剩一条时就用它
        if (hoUnion.CountObj() > 1) {         // 20261031 ZJH 接完仍有多条：取最长的一条
            const HalconCpp::HTuple htLen = hoUnion.LengthXld();  // 20261031 ZJH 每条轮廓的长度
            Hlong nBest = 0;                  // 20261031 ZJH 最长那条的下标
            for (Hlong i = 1; i < htLen.Length(); ++i)            // 20261031 ZJH 逐条比长度
                if (htLen[i].D() > htLen[nBest].D()) nBest = i;
            hoOne = hoUnion.SelectObj(nBest + 1);   // HALCON 对象数组从 1 起
        }
        HalconCpp::HTuple htRows, htCols;           // 20261031 ZJH 轮廓点的行、列坐标
        hoOne.GetContourXld(&htRows, &htCols);      // 20261031 ZJH 取出这条轮廓的全部点
        const Hlong nPts = htRows.Length();         // 20261031 ZJH 轮廓点数
        if (nPts < 5) {  // 20261031 ZJH 点太少拟合不出：业务 NG
            // 20261031 ZJH 报出实际点数
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "轮廓点太少（%1 个），拟合不了").arg(static_cast<int>(nPts));
            // 20261031 ZJH 早退前也把区域框写进叠加
            table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
            return abi::ToolStatus::Ok;  // 20261031 ZJH 业务 NG
        }

        const bool bLine = m_params.shape() == QStringLiteral("line");  // 20261031 ZJH 理想几何是直线
        const bool bEllipse = m_params.shape() == QStringLiteral("ellipse");  // 20261031 ZJH 理想几何是椭圆（两者都不是就按圆）
        const std::string strAlgo = m_params.fitAlgorithm().toStdString();    // 20261031 ZJH 拟合算法名，HALCON 要窄字符串
        std::vector<double> vecResidual(static_cast<std::size_t>(nPts), 0.0);  // 20261031 ZJH 每个轮廓点的有符号残差
        double dFitResidual = dNaN;  // 20261031 ZJH 整条轮廓的均方根残差，三支各自算
        abi::OverlayItem itIdeal;    // 20261031 ZJH 理想几何的叠加
        if (bLine) {                 // 20261031 ZJH 直线：拟合后逐点算有符号垂距
            double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0, dNr = 0, dNc = 0, dDist = 0;  // 20261031 ZJH 拟合直线的两端点，以及法式的三个出参
            // FitLineContourXld(Algorithm, MaxNumPoints, ClippingEndPoints, Iterations, ClippingFactor, 7 个出参)
            // ——已核实 HXLDCont.h:286 的 double* 重载。MaxNumPoints=-1 表示全用
            hoOne.FitLineContourXld(strAlgo.c_str(), -1, 0, 5, 2.0, &dR1, &dC1, &dR2, &dC2, &dNr, &dNc, &dDist);
            // 20260913 ZJH **给拟合线定向**。HALCON 返回的起止点方向取决于轮廓的遍历顺序，
            // 同一条边换个提边参数就可能左右颠倒——而残差的符号完全由方向决定，
            // 颠倒一次「毛刺」和「缺口」就整体互换了。拿 **ROI 的长轴方向**去定向：
            // rect2 的主轴方向是 (−sinφ, cosφ)，拟合方向与它反向就把两端对调。
            // 于是符号只取决于用户怎么摆 ROI，把 ROI 转 180° 就能翻过来——这是可解释、可控制的
            const double dAxisR = -std::sin(dPhi), dAxisC = std::cos(dPhi);
            if ((dR2 - dR1) * dAxisR + (dC2 - dC1) * dAxisC < 0.0) {  // 20261031 ZJH 拟合方向与区域长轴反向
                std::swap(dR1, dR2);  // 20261031 ZJH 两端对调（行）
                std::swap(dC1, dC2);  // 20261031 ZJH 两端对调（列）
            }
            double dSumSq = 0.0;      // 20261031 ZJH 残差平方和
            for (Hlong i = 0; i < nPts; ++i) {  // 20261031 ZJH 逐点算有符号垂距
                // 20261031 ZJH 沿拟合方向看，左侧为正
                const double d = signedResidualLine(htRows[i].D(), htCols[i].D(), dR1, dC1, dR2, dC2);
                vecResidual[static_cast<std::size_t>(i)] = d;  // 20261031 ZJH 记下这一点的残差
                dSumSq += d * d;                // 20261031 ZJH 累加平方和
            }
            // 20260913 ZJH **`fit_line_contour_xld` 的 Dist 不是残差**，是直线的 Hesse 法式里那个
            // 「到原点的距离」（Nr·r + Nc·c − Dist = 0）。照着名字当残差用，一条行 199.5 的水平边
            // 会报出 fitResidual = 199.5（本任务实测踩到）。残差自己按均方根算，与圆那支同一口径。
            // dNr/dNc/dDist 三个出参这里都用不上，留着只为对上签名
            (void)dNr; (void)dNc; (void)dDist;
            dFitResidual = std::sqrt(dSumSq / static_cast<double>(nPts));  // 20261031 ZJH 均方根残差
            itIdeal.kind = abi::OverlayKind::Polyline;                     // 20261031 ZJH 理想直线画成两点折线
            itIdeal.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};          // 20261031 ZJH 叠加点按列在前、行在后
        } else if (bEllipse) {  // 20261031 ZJH 椭圆：到理想椭圆的距离，按在内在外定符号
            double dEr = 0, dEc = 0, dEPhi = 0, dR1 = 0, dR2 = 0, dStart = 0, dEnd = 0;  // 20261031 ZJH 椭圆中心、方向、两个半轴与起止角
            HalconCpp::HString hsOrder;  // 20261031 ZJH 点序出参，用不上，只为对上签名
            // FitEllipseContourXld(Algorithm, MaxNumPoints, MaxClosureDist, ClippingEndPoints,
            //                      **VossTabSize**, Iterations, ClippingFactor, 8 个出参)
            // ——已核实 HXLDCont.h:325。比圆多一个 VossTabSize（Voss 查表法的表长，官方例程用 200），
            // 漏掉它会挑到别的重载或直接编不过
            hoOne.FitEllipseContourXld(strAlgo.c_str(), -1, 0.0, 0, 200, 3, 2.0,
                                       &dEr, &dEc, &dEPhi, &dR1, &dR2, &dStart, &dEnd, &hsOrder);
            if (!(dR1 > 0.0) || !(dR2 > 0.0)) {  // 20261031 ZJH 半轴不为正（含 NaN）：拟合失败
                // 20261031 ZJH 报出两个半轴
                ctx.strError = QCoreApplication::translate("ContourDefectTool", "椭圆拟合失败（半轴 %1 / %2）：轮廓点不足或不成椭圆")
                                   .arg(dR1, 0, 'f', 2).arg(dR2, 0, 'f', 2);
                // 20261031 ZJH 早退前也把区域框写进叠加
                table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
                return abi::ToolStatus::Ok;  // 20261031 ZJH 业务 NG
            }
            // 20260913 ZJH 椭圆**没有闭式最近点**（点到椭圆要解四次方程）。做法：按细分辨率生成
            // 理想椭圆轮廓，再用 distance_pc 批量求距离。采样误差有界——分辨率 dRes 时相邻两点的
            // 弦高误差约 dRes²/(8·R_min)，取 1.0 px、R_min=80 时是 0.0016 px，远小于缺陷判据的量级
            HalconCpp::HXLDCont hoIdeal;
            // 20261031 ZJH 按 1 px 分辨率生成一整圈理想椭圆轮廓
            hoIdeal.GenEllipseContourXld(dEr, dEc, dEPhi, dR1, dR2, 0.0, 6.28318530717958647692,
                                         "positive", 1.0);
            HalconCpp::HTuple htDistMin, htDistMax;  // 20261031 ZJH 每个点到理想椭圆的最小、最大距离
            hoIdeal.DistancePc(htRows, htCols, &htDistMin, &htDistMax);  // 20261031 ZJH 批量求点到轮廓的无符号距离
            // **distance_pc 给的是无符号距离**，符号必须另判：把点转进椭圆自身坐标系，
            // 代进归一化式 (u/r1)²+(v/r2)²，大于 1 在外（正 = 毛刺）、小于 1 在内（负 = 缺口）。
            // 这一步写反的话缺口会跑进 maxOutward，而绝对值仍然是对的——只判深度的用例照不出来，
            // 所以用例里专门立了一条「内凹必须进 maxInward」（TestContourDefect ④）
            const double dCos = std::cos(dEPhi), dSin = std::sin(dEPhi);
            double dSumSq = 0.0;  // 20261031 ZJH 残差平方和
            for (Hlong i = 0; i < nPts; ++i) {               // 20261031 ZJH 逐点定符号
                const double dDr = htRows[i].D() - dEr, dDc = htCols[i].D() - dEc;  // 20261031 ZJH 点相对椭圆中心的偏移
                const double u = -dDr * dSin + dDc * dCos;   // 沿长轴（与 FindEllipse 的叠加同一套基）
                const double v = dDr * dCos + dDc * dSin;    // 沿短轴
                const double dNorm = (u / dR1) * (u / dR1) + (v / dR2) * (v / dR2);  // 20261031 ZJH 归一化半径的平方，大于 1 在椭圆外
                const double d = (dNorm >= 1.0 ? 1.0 : -1.0) * htDistMin[i].D();     // 20261031 ZJH 在外为正（毛刺），在内为负（缺口）
                vecResidual[static_cast<std::size_t>(i)] = d;                        // 20261031 ZJH 记下这一点的残差
                dSumSq += d * d;  // 20261031 ZJH 累加平方和
            }
            dFitResidual = std::sqrt(dSumSq / static_cast<double>(nPts));            // 20261031 ZJH 均方根残差
            // OverlayKind 没有 Ellipse 这一档，折线近似（与找椭圆 FindEllipseTool 同一套画法）
            itIdeal.kind = abi::OverlayKind::Polyline;
            constexpr int kSeg = 96;  // 20261031 ZJH 叠加用的折线段数
            itIdeal.pts.reserve(kSeg + 1);  // 20261031 ZJH 首尾闭合要多一个点
            for (int k = 0; k <= kSeg; ++k) {  // 20261031 ZJH 按参数角把一整圈等分
                const double t = 2.0 * 3.14159265358979323846 * (static_cast<double>(k) / kSeg);  // 20261031 ZJH 这一点的参数角
                const double uu = dR1 * std::cos(t), ww = dR2 * std::sin(t);                      // 20261031 ZJH 椭圆自身坐标系里的两个分量
                // 20261031 ZJH 转回图像坐标，叠加点按列在前、行在后
                itIdeal.pts.push_back(QPointF(dEc + uu * dCos + ww * dSin, dEr - uu * dSin + ww * dCos));
            }
        } else {  // 20261031 ZJH 其余按圆：到圆心的距离减半径即残差
            double dCr = 0, dCc = 0, dRad = 0, dStart = 0, dEnd = 0;  // 20261031 ZJH 圆心、半径与起止角
            HalconCpp::HString hsOrder;  // 20261031 ZJH 点序出参，用不上，只为对上签名
            // FitCircleContourXld(Algorithm, MaxNumPoints, MaxClosureDist, ClippingEndPoints,
            //                     Iterations, ClippingFactor, 6 个出参，最后一个是 HString*)
            hoOne.FitCircleContourXld(strAlgo.c_str(), -1, 0.0, 0, 3, 2.0, &dCr, &dCc, &dRad, &dStart, &dEnd, &hsOrder);
            // 圆的符号没有歧义：**离圆心更远为正**（毛刺），更近为负（缺口）
            double dSumSq = 0.0;
            for (Hlong i = 0; i < nPts; ++i) {  // 20261031 ZJH 逐点算到圆心的距离减去半径
                const double d = std::hypot(htRows[i].D() - dCr, htCols[i].D() - dCc) - dRad;  // 20261031 ZJH 离圆心比半径远为正
                vecResidual[static_cast<std::size_t>(i)] = d;  // 20261031 ZJH 记下这一点的残差
                dSumSq += d * d;                // 20261031 ZJH 累加平方和
            }
            // 20260913 ZJH 圆拟合不像直线那样直接给残差出参，自己算均方根。
            // 这里**不能**用「超差点也算进去」之外的花样——RMS 就是把全部点算进去，
            // 与直线那支的 Dist（同样是全部点的加权平均距离）口径一致
            dFitResidual = std::sqrt(dSumSq / static_cast<double>(nPts));
            itIdeal.kind = abi::OverlayKind::Circle;  // 20261031 ZJH 理想圆直接用圆形叠加
            itIdeal.dRow = dCr; itIdeal.dCol = dCc; itIdeal.dRadius = dRad;  // 20261031 ZJH 圆心与半径
        }

        // 20261031 ZJH 把连续超差的点并成缺陷段
        const QVector<DefectSeg> vecSegs = groupSegments(htRows, htCols, vecResidual,
                                                         m_params.tolerance(), m_params.gapMax(),
                                                         m_params.minDefectLength());
        // 20260913 ZJH 没有缺陷时极值是 **0** 不是 NaN：「一处也没超差」是一个有意义的读数，
        // 而 NaN 在本仓库的约定里表示「量不出来」。挂了上限时 0 自然合格，不需要为 NaN 另写特判
        double dMaxOut = 0.0, dMaxIn = 0.0, dMaxLen = 0.0, dTotalLen = 0.0;
        double dPeakRow = dNaN, dPeakCol = dNaN, dPeakAbs = 0.0;  // 20261031 ZJH 最大偏差点位置，没有缺陷时留 NaN
        for (const DefectSeg& s : vecSegs) {                      // 20261031 ZJH 汇总各段
            if (s.dPeak > dMaxOut) dMaxOut = s.dPeak;             // 20261031 ZJH 正峰值最大的就是毛刺高度
            if (-s.dPeak > dMaxIn) dMaxIn = -s.dPeak;             // 20261031 ZJH 负峰值取反后最大的就是缺口深度
            if (s.dLength > dMaxLen) dMaxLen = s.dLength;         // 20261031 ZJH 最长的一段
            dTotalLen += s.dLength;                // 20261031 ZJH 累加总长
            // 20261031 ZJH 绝对值最大的峰值点作为最大偏差点
            if (std::abs(s.dPeak) > dPeakAbs) { dPeakAbs = std::abs(s.dPeak); dPeakRow = s.dRow; dPeakCol = s.dCol; }
        }
        const qsizetype nCount = vecSegs.size();   // 20260929 ZJH 缺陷段数；与容器同型不收窄

        // 20261031 ZJH 不超上限即合格，上限为 1e9 哨兵表示没设
        auto le = [](double dValue, double dLimit) { return dLimit >= 1e9 || dValue <= dLimit; };
        const bool bOutOk = le(dMaxOut, m_params.outwardMax());  // 20261031 ZJH 毛刺高度判定
        const bool bInOk = le(dMaxIn, m_params.inwardMax());     // 20261031 ZJH 缺口深度判定
        const bool bCountOk = le(static_cast<double>(nCount), m_params.countMax());  // 20261031 ZJH 缺陷个数判定
        const bool bLenOk = le(dMaxLen, m_params.lengthMax());                       // 20261031 ZJH 最长缺陷判定
        const bool bOk = bOutOk && bInOk && bCountOk && bLenOk;                      // 20261031 ZJH 四项都过才算通过

        // 叠加：理想几何（Info）、实测轮廓（Info）、每段缺陷（判定色）、最大偏差点（十字）
        itIdeal.color = abi::OverlayColor::Info;
        ov.push_back(itIdeal);  // 20261031 ZJH 理想几何画进叠加
        {
            abi::OverlayItem itContour;  // 20261031 ZJH 实测轮廓的叠加
            itContour.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 画成折线
            itContour.color = abi::OverlayColor::Info;    // 20261031 ZJH 信息色
            // 20260913 ZJH 轮廓点上千时按步长抽稀：全推进显示包会把它撑大、拖慢界面线程。
            // 抽稀只影响画出来的线，不影响任何判定——判定用的是全部点
            const Hlong nStep = nPts > 2000 ? nPts / 2000 : 1;
            itContour.pts.reserve(static_cast<int>(nPts / nStep + 1));  // 20261031 ZJH 按抽稀后的点数预留
            for (Hlong i = 0; i < nPts; i += nStep)                     // 20261031 ZJH 按步长取点
                itContour.pts.push_back(QPointF(htCols[i].D(), htRows[i].D()));
            if (itContour.pts.size() >= 2) ov.push_back(itContour);     // 20261031 ZJH 至少两点才画得成线
        }
        {
            // 20260929 ZJH 规范审查 P1-1：画几段十字 = 段数与叠加上限取小；上限是 int 参数、段数受它约束，显式转换不会越界
            const int nDraw = (m_params.maxOverlay() > 0 && nCount > m_params.maxOverlay())
                                  ? m_params.maxOverlay() : static_cast<int>(nCount);
            for (int i = 0; i < nDraw; ++i) {  // 20261031 ZJH 每段画一个十字
                abi::OverlayItem mark;         // 20261031 ZJH 十字的一笔
                mark.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 折线
                mark.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 按整体判定着色
                // 每段画一个小十字标出峰值点——段本身已经在实测轮廓那条线上，再画一遍是重复
                constexpr double kCross = 6.0;
                // 20261031 ZJH 横的一笔
                mark.pts = {QPointF(vecSegs[i].dCol - kCross, vecSegs[i].dRow),
                            QPointF(vecSegs[i].dCol + kCross, vecSegs[i].dRow)};
                ov.push_back(mark);  // 20261031 ZJH 加进叠加
                // 20261031 ZJH 竖的一笔
                mark.pts = {QPointF(vecSegs[i].dCol, vecSegs[i].dRow - kCross),
                            QPointF(vecSegs[i].dCol, vecSegs[i].dRow + kCross)};
                ov.push_back(mark);  // 20261031 ZJH 加进叠加
            }
        }

        table.setScalar(ctx.strNode, QStringLiteral("count"), {nCount});  // 20261031 ZJH 缺陷个数，覆盖开头预写的 0
        table.setScalar(ctx.strNode, QStringLiteral("maxOutward"), {dMaxOut});  // 20261031 ZJH 毛刺高度
        table.setScalar(ctx.strNode, QStringLiteral("maxInward"), {dMaxIn});    // 20261031 ZJH 缺口深度
        table.setScalar(ctx.strNode, QStringLiteral("maxLength"), {dMaxLen});   // 20261031 ZJH 最长缺陷
        table.setScalar(ctx.strNode, QStringLiteral("totalLength"), {dTotalLen});  // 20261031 ZJH 缺陷总长
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dPeakRow});           // 20261031 ZJH 最大偏差点的行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dPeakCol});           // 20261031 ZJH 最大偏差点的列
        table.setScalar(ctx.strNode, QStringLiteral("fitResidual"), {dFitResidual});  // 20261031 ZJH 拟合残差

        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项列表
        // 20261031 ZJH 追加一条只判上限的检查项，来源指向本节点的字段
        auto addItem = [&](const QString& strName, const char* szField, double dValue,
                           double dMax, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;          // 20261031 ZJH 一条检查项
            it.strName = strName;       // 20261031 ZJH 显示名
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));  // 20261031 ZJH 来源字段键（本节点.字段）
            it.dValue = dValue; it.dMin = -1e9; it.dMax = dMax;  // 20261031 ZJH 读数与上下限，下限给哨兵即只判上限
            it.strUnit = QString::fromUtf8(szUnit);   /* 20260930 ZJH P6g 前置修复：「个」按 UTF-8 转 */ it.bOk = bItemOk;
            items.push_back(it);                      // 20261031 ZJH 追加进列表
        };
        // 20261031 ZJH 依次追加四条检查项：毛刺、缺口、个数、最长
        addItem(QStringLiteral("毛刺高度"), "maxOutward", dMaxOut, m_params.outwardMax(), "px", bOutOk);
        addItem(QStringLiteral("缺口深度"), "maxInward", dMaxIn, m_params.inwardMax(), "px", bInOk);  // 20261031 ZJH 缺口深度
        // 20261031 ZJH 缺陷个数，单位「个」
        addItem(QStringLiteral("缺陷个数"), "count", static_cast<double>(nCount), m_params.countMax(), "个", bCountOk);
        addItem(QStringLiteral("最长缺陷"), "maxLength", dMaxLen, m_params.lengthMax(), "px", bLenOk);  // 20261031 ZJH 最长缺陷
        // 20261031 ZJH 检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));   // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 最终判定
        if (!bOk) {  // 20261031 ZJH 不通过时给一句汇总
            // 20261031 ZJH 报出个数与三项极值
            ctx.strError = QCoreApplication::translate("ContourDefectTool", "轮廓有缺陷：%1 处，毛刺 %2、缺口 %3、最长 %4")
                               .arg(nCount).arg(dMaxOut, 0, 'f', 2).arg(dMaxIn, 0, 'f', 2).arg(dMaxLen, 0, 'f', 1);
        }
        return abi::ToolStatus::Ok;          // 20261031 ZJH 判完了（含 NG）都算正常运行
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 异常：算法故障
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 故障按 Failed 报
    }
}

}   // namespace quartz::tools
