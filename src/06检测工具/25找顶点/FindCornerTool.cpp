#include "FindCornerTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/rectOverlay/centerOutsideImage/angularDiffDeg 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率
constexpr double kRadToDeg = 180.0 / kPi;       // 20261031 ZJH 弧度转度的系数

// 20260913 ZJH 一条拟合出来的边：两端点 + 归一到 [−90,90] 的角度
struct FittedEdge {
    double dR1 = 0, dC1 = 0, dR2 = 0, dC2 = 0;  // 20261031 ZJH 线段起点行列、终点行列
    double dAngleDeg = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 边的角度（度），没拟合出来为 NaN
    bool   bOk = false;  // 20261031 ZJH 这条边拟合出来没有
};

// 20260913 ZJH ROI（rect2）过基准系后折成 metrology 要的**线段两端点**：
// 中心走像素口径、方向角加基准旋转、长半轴按基准尺度缩放，再沿方向各推半长
struct PlacedEdgeRoi {
    double dRowBegin = 0, dColBegin = 0, dRowEnd = 0, dColEnd = 0;  // 20261031 ZJH 量测线段的起点、终点（当前图坐标）
    double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0;   // 叠加用的 rect2 形态
};
// 20261031 ZJH 把一个边搜索框过基准，折成量测线段的两端与叠加用的 rect2
PlacedEdgeRoi placeEdge(const CornerRoi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedEdgeRoi p;  // 20261031 ZJH 交回的结果
    const abi::BasePoint pt = abi::transformBasePoint(hoBase, roi.dRow, roi.dCol);  // 20261031 ZJH 框中心变到当前图（像素口径）
    p.dRow = pt.dRow; p.dCol = pt.dCol;  // 20261031 ZJH 当前图上的框中心
    p.dPhi = roi.dPhi + abi::rotationOfBase(hoBase);  // 20261031 ZJH 方向角叠上基准旋转
    // 入参用 roi.dPhi（参考图里的方向角），不是已经加过基准旋转的 p.dPhi——
    // lengthScaleOfBase 问的是「参考系里沿这个方向的单位长度被拉成多少」，与拟合直线同一处约定
    const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, roi.dPhi);
    p.dLen1 = roi.dLen1 * sc.dAlongLen1;  // 20261031 ZJH 沿边半长乘对应尺度
    p.dLen2 = roi.dLen2 * sc.dAlongLen2;  // 20261031 ZJH 垂直搜索半宽乘对应尺度
    // rect2 的主轴方向是 (−sinφ, cosφ)：沿它推 ±Len1 就是线段的两端
    const double dSin = std::sin(p.dPhi), dCos = std::cos(p.dPhi);
    p.dRowBegin = p.dRow + dSin * p.dLen1; p.dColBegin = p.dCol - dCos * p.dLen1;  // 20261031 ZJH 起点：沿主轴反向推一个半长
    p.dRowEnd   = p.dRow - dSin * p.dLen1; p.dColEnd   = p.dCol + dCos * p.dLen1;  // 20261031 ZJH 终点：沿主轴正向推一个半长
    return p;  // 20261031 ZJH 交回过完基准的框
}
}   // namespace

// 20261031 ZJH 声明本节点的输出字段：界面绑定、下游引用与字段体检都按这张表
QVector<abi::FieldDesc> FindCornerTool::outputFields() const {
    // 20261031 ZJH 顶点行列、x / y、朝向、基准、两条边各自的角度、夹角，加通用的通过 / 检查项 / 叠加
    return {field("row", "顶点行", QMetaType::Double, "px"), field("col", "顶点列", QMetaType::Double, "px"),
            // 20261027 ZJH A2-a2b：给装配拍照位置当定位节点——x / y 同 col / row（端口按 x / y 读），dir = 顶点朝向（BV 号），base = 跟着它走的基准
            field("x", "顶点 x（列）", QMetaType::Double, "px"), field("y", "顶点 y（行）", QMetaType::Double, "px"),
            field("dir", "顶点朝向", QMetaType::Double, "deg"),
            field(abi::kFieldBase, "基准", QMetaType::UnknownType),
            field("angle1", "边1角度", QMetaType::Double, "deg"), field("angle2", "边2角度", QMetaType::Double, "deg"),
            // 20260913 ZJH 夹角是**有向**的 0–180°（见 .cpp 里的算法注释），与「两条无向直线的夹角」
            // 不是一回事——后者恒在 [0,90]，分不出 120° 的钝角和 60° 的锐角，而现场要判的正是这个区别
            field("angle", "夹角", QMetaType::Double, "deg"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 跑一轮：清输出，两条边各拟一条直线（卡尺或 AI 边缘），求交点与有向夹角，判夹角，按需发基准
abi::ToolStatus FindCornerTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本轮结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});                       // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});                     // 20261031 ZJH 叠加清空
    for (const char* szKey : {"row", "col", "angle1", "angle2", "angle", "x", "y", "dir"})   // 20261027 ZJH A2-a2a 加 x / y / dir
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261031 ZJH 上游没有这张输入图（节点名写错或上游没出图）：按输入错误返回
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 错误文案点名缺的是哪个上游图
        ctx.strError = QCoreApplication::translate("FindCornerTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入缺失按接线错误报
    }
    try {  // 20261031 ZJH HALCON 调用全包在这里，异常转成失败
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游输入图
        const Hlong nW = img.Width(), nH = img.Height();                  // 20261031 ZJH 当前图幅，用来判模型要不要重建
        // 20261027 ZJH A2 评审重要 3：apply_metrology_model / measure_pos 只收单通道——装配位置工位的图像源不转灰（为 BV 粗定位设的），彩色相机在这里转
        HalconCpp::HImage imgGray = img;
        const int nChannels = img.CountChannels().I();                    // 20261031 ZJH 通道数
        if (nChannels >= 3) imgGray = img.Rgb1ToGray();                   // 20261031 ZJH 三通道及以上：按 RGB 转灰
        else if (nChannels == 2) imgGray = img.AccessChannel(1);          // 20261031 ZJH 两通道：取第一个通道
        // 20261031 ZJH 首次运行、上一轮出过异常或图幅变了：重建测量模型
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();  // 20261031 ZJH 新建一个空的测量模型
            m_model.SetMetrologyModelImageSize(nW, nH);                   // 20261031 ZJH 设定图幅：量测句柄按这个图幅建
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;  // 20261031 ZJH 记下模型对应的图幅，标记已就绪
        } else {  // 20261031 ZJH 图幅没变：沿用模型，只换测量对象
            m_model.ClearMetrologyObject("all");  // 20261031 ZJH 位姿随基准每轮不同，清掉旧对象重加
        }
        // 20260913 ZJH GenParam 名单与拟合直线一致（已核实 add_metrology_object_line_measure 的
        // GenParamName 表含这六个键）；measure_sigma 是位置参数、不在表内
        HalconCpp::HTuple htNames;
        htNames.Append("num_measures");  // 20261031 ZJH 每条边的扇区个数
        htNames.Append("measure_transition");  // 20261031 ZJH 边极性
        htNames.Append("min_score");           // 20261031 ZJH 拟合分数下限
        htNames.Append("distance_threshold");  // 20261031 ZJH RANSAC 距离阈值
        htNames.Append("rand_seed");           // 20261031 ZJH RANSAC 随机种子
        htNames.Append("measure_interpolation");  // 20261031 ZJH 量测插值方式
        HalconCpp::HTuple htValues;               // 20261031 ZJH 与参数名逐个对应的取值
        htValues.Append(static_cast<Hlong>(m_params.numMeasures()));  // 20261031 ZJH 扇区个数（整数）
        htValues.Append(m_params.transition().toStdString().c_str());  // 20261031 ZJH 边极性串
        htValues.Append(m_params.minScore());     // 20261031 ZJH 拟合分数下限
        htValues.Append(m_params.distanceThreshold());                 // 20261031 ZJH RANSAC 距离阈值（px）
        htValues.Append(static_cast<Hlong>(m_params.randSeed()));      // 20261031 ZJH 随机种子（整数）
        htValues.Append(m_params.interpolation().toStdString().c_str());  // 20261031 ZJH 插值方式串

        // 20261031 ZJH 两个边搜索框各自过基准，折成量测线段
        const PlacedEdgeRoi placed[2] = {placeEdge(m_params.roiA(), ctx.hoBase),
                                         placeEdge(m_params.roiB(), ctx.hoBase)};
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加图元
        FittedEdge edge[2];            // 20261031 ZJH 两条边的拟合结果，缺省没拟合出来
        // 20260913 ZJH 两个对象**先都加进模型、只 apply 一次**。apply_metrology_model 是整模型一次跑完的，
        // 加一个跑一次等于把第一条边算两遍——两条边的场合只是白费一半时间，但这个写法一旦被后面
        //（比如轮廓缺陷那种要放几十个对象的节点）照抄就是 O(n²)，所以在这里就写成对的形态
        // 20261027 ZJH A2-a2a 一条拟合出的边写进 edge[i]：角度口径与拟合直线同源（行向下为正，行差取负再 atan2，归一到 [−90,90]）、画线段
        auto takeLine = [&](int i, double dR1, double dC1, double dR2, double dC2) {
            edge[i].dR1 = dR1; edge[i].dC1 = dC1;  // 20261031 ZJH 记下起点
            edge[i].dR2 = dR2; edge[i].dC2 = dC2;  // 20261031 ZJH 记下终点
            // 20261031 ZJH 起点指向终点的方向角（度），行差取负再 atan2
            double dDeg = std::atan2(-(edge[i].dR2 - edge[i].dR1), edge[i].dC2 - edge[i].dC1) * kRadToDeg;
            if (dDeg > 90.0)  dDeg -= 180.0;       // 20261031 ZJH 超过 +90 度：翻到相差 180 度的等价角
            if (dDeg < -90.0) dDeg += 180.0;       // 20261031 ZJH 低于 −90 度：同样翻到等价角
            edge[i].dAngleDeg = dDeg;              // 20261031 ZJH 这条边的角度
            edge[i].bOk = true;                    // 20261031 ZJH 标记这条边拟合出来了
            // 20261031 ZJH 拟合出的线段用折线画，先给信息色，判完再统一改色
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = abi::OverlayColor::Info;
            // 20261031 ZJH 线段两端（点按列、行给）
            seg.pts = {QPointF(edge[i].dC1, edge[i].dR1), QPointF(edge[i].dC2, edge[i].dR2)};
            ov.push_back(seg);                     // 20261031 ZJH 收进叠加
        };
        // 20261027 ZJH A2-a2a 边缘来源 = AI：边缘模型在两个框（过了基准）罩住的区域上出置信边，框里拟直线；之后求交 / 夹角照原来的
        const bool bAi = m_params.edgeSource() == QLatin1String("ai");   // 20261027 ZJH 边缘来源 = AI
        // 20261031 ZJH AI 边缘来源
        if (bAi) {
            // 20261027 ZJH 推理慢（CPU 上几百毫秒）：开跑前看一眼停止
            if (ctx.stopRequested()) {
                ctx.strError = QStringLiteral("stop requested");  // 20261031 ZJH 原因：运行侧发来了停止请求
                return abi::ToolStatus::Aborted;                  // 20261031 ZJH 按被停止返回，不算 NG
            }
            // 20261031 ZJH 两个过完基准的框转成 AI 边缘要的形态
            const AiEdgeBox boxes[2] = {{placed[0].dRow, placed[0].dCol, placed[0].dPhi, placed[0].dLen1, placed[0].dLen2},
                                        {placed[1].dRow, placed[1].dCol, placed[1].dPhi, placed[1].dLen1, placed[1].dLen2}};
            int nR0 = 0, nC0 = 0, nCw = 0, nCh = 0;   // 20261027 ZJH 推理区域
            QString strWhy;                           // 20261027 ZJH 不行的原因
            HalconCpp::HRegion hoEdges;               // 20261027 ZJH 置信边（整图坐标）
            // 20261027 ZJH 评审次要 10：外扩 16 px（框两端的边点离推理区边界远一点）
            if (!aiEdgeCropRect(boxes[0], boxes[1], static_cast<int>(nW), static_cast<int>(nH), 16, 2048, &nR0, &nC0, &nCw, &nCh, &strWhy)
                || !m_aiEdge.extract(img, nR0, nC0, nCw, nCh, m_params.edgeConfidence(), m_params.device(), &hoEdges, &strWhy)) {
                ctx.strError = strWhy;   // 20261027 ZJH 模型读不到 / 设备不可用 / 区域太大：节点失败、说原因（不悄悄退回卡尺）
                return abi::ToolStatus::Failed;  // 20261031 ZJH 按失败返回
            }
            // 20261031 ZJH 两条边逐条拟合
            for (int i = 0; i < 2; ++i) {
                if (centerOutsideImage(placed[i].dRow, placed[i].dCol, static_cast<double>(nW), static_cast<double>(nH))) continue;   // 20261027 ZJH 同卡尺：框被推出图外，这条边量不到
                // 20261027 ZJH 评审重要 6：至少框长 30% 的边像素（10 个点的碎片不算边）
                const int nMinPoints = std::max(10, static_cast<int>(std::ceil(0.6 * boxes[i].dLen1)));
                const AiEdgeLine coarse = aiEdgeFitLine(hoEdges, boxes[i], nMinPoints);  // 20261031 ZJH 在这个框里用置信边像素拟粗线
                if (!coarse.bOk) continue;  // 20261031 ZJH 粗线都没有：这条边没拟合出来
                // 20261027 ZJH 评审重要 5：AI 线是像素级的——拿它当种子，在两侧 ±半宽里逐个剖面取最强的灰度跳变（亚像素）再拟一次；
                // 精修不成（这一段灰度差实在太小）用 AI 线。半宽 ≥ 2σ（measure_pos 的平滑要放得下）
                const double dBand = std::max(3.0, 2.0 * m_params.sigma());
                // 20261031 ZJH 以粗线为种子做亚像素精修：剖面数取量测点数，至少三分之一（不少于 5 个）的剖面有边才算成
                const AiEdgeLine fine = aiEdgeRefineLine(imgGray, coarse, dBand, m_params.measureWidth(), m_params.sigma(), m_params.numMeasures(),
                                                         std::max(5, m_params.numMeasures() / 3), m_params.interpolation());
                const AiEdgeLine& use = fine.bOk ? fine : coarse;  // 20261031 ZJH 精修成了用精修线，否则用粗线
                takeLine(i, use.dR1, use.dC1, use.dR2, use.dC2);   // 20261031 ZJH 收下这条边
            }
        } else {  // 20261031 ZJH 卡尺来源（缺省）：metrology 拟直线
        Hlong nIndex[2] = {-1, -1};  // 20261031 ZJH 两条边在模型里的序号，−1 = 没加（框出图）
        // 20261031 ZJH 两条边各加一个直线测量对象
        for (int i = 0; i < 2; ++i) {
            const PlacedEdgeRoi& p = placed[i];  // 20261031 ZJH 这条边过完基准的框
            // 框中心被基准推出图外是**正常业务情形**（零件缺失、来料偏位）：这条边量不到，
            // 但另一条仍然照常量——留着它的读数，现场看叠加就知道是哪一侧丢了
            if (centerOutsideImage(p.dRow, p.dCol, static_cast<double>(nW), static_cast<double>(nH))) continue;
            // MeasureLength1 是**垂直于**对象的搜索半长（= ROI 短轴 len2），MeasureLength2 是沿边的
            // 切向半宽（= measureWidth）——与卡尺 HMeasure 的 len1/len2 语义相反，官方文档原文见
            // FitLineTool.cpp 的同段注释，这里不重复抄
            nIndex[i] = m_model.AddMetrologyObjectLineMeasure(
                p.dRowBegin, p.dColBegin, p.dRowEnd, p.dColEnd,
                p.dLen2, m_params.measureWidth(), m_params.sigma(), m_params.threshold(), htNames, htValues);
        }
        if (nIndex[0] >= 0 || nIndex[1] >= 0) m_model.ApplyMetrologyModel(imgGray);   // 20261027 ZJH 单通道
        // 20261031 ZJH 逐条取拟合结果
        for (int i = 0; i < 2; ++i) {
            if (nIndex[i] < 0) continue;  // 20261031 ZJH 这条边没加进模型：跳过
            // 20261031 ZJH 取拟合结果：线段起点行、列，终点行、列
            const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex[i], "all", "result_type", "all_param");
            if (htResult.Length() < 4) continue;  // 20261031 ZJH 拟合不出：这条边留着没拟合出来
            takeLine(i, htResult[0].D(), htResult[1].D(), htResult[2].D(), htResult[3].D());   // 20261027 ZJH A2-a2a 收成一处（同 AI 来源）
        }
        }   // 20261027 ZJH A2-a2a 卡尺来源

        double dCornerRow = dNaN, dCornerCol = dNaN, dIncludedDeg = dNaN;  // 20261031 ZJH 顶点行列与夹角，先置 NaN
        double dDirDeg = dNaN;   // 20261027 ZJH A2-a2b 顶点朝向（边 1 远端射线，BV 号 = −φ_HALCON）
        // 20261031 ZJH 至少一条边没拟合出来：没有顶点，只写原因
        if (!edge[0].bOk || !edge[1].bOk) {
            // 20261031 ZJH 点名是哪条边没拟合出来
            const QString strWhich = !edge[0].bOk && !edge[1].bOk ? QCoreApplication::translate("FindCornerTool", "两条边都没拟合出来")
                                                                  : (!edge[0].bOk ? QCoreApplication::translate("FindCornerTool", "边1 没拟合出来")
                                                                                  : QCoreApplication::translate("FindCornerTool", "边2 没拟合出来"));
            // 20261027 ZJH 评审重要 6：AI 来源说置信度（minScore / 阈值在 AI 下不管粗线）
            ctx.strError = bAi ? QCoreApplication::translate("FindCornerTool", "%1（AI 边缘，置信度 ≥ %2）：检查搜索框是否罩住了边、置信度是否过高")
                                     .arg(strWhich).arg(m_params.edgeConfidence())
                               : QCoreApplication::translate("FindCornerTool", "%1（minScore=%2）：检查搜索框是否罩住了边、阈值是否过高")
                                     .arg(strWhich).arg(m_params.minScore());
        } else {  // 20261031 ZJH 两条边都拟合出来：求交点与夹角
            // 20260913 ZJH 交点**自己算**，不用 HALCON 的 intersection_lines。已核实 26.05 官方文档
            // （doc_en_US/.../intersection_lines.html）：它的 IsOverlapping 只在「两条线**完全重合**」
            // 时给 1，对「平行但不重合」这种情形文档**不表态**——而平行不重合恰恰是本节点最常见的
            // 退化情形（两个框摆到了同一条边的两段上）。拿一个语义没定义的出参去守边界是靠不住的，
            // 不如自己算：两点式的交点是四则运算，分母就是两条方向向量的叉积，它同时也是
            // 「有多平行」的**数值判据**——除以两个方向向量的模之后正好是 |sin(夹角)|。
            // 阈值 1e-6 相当于夹角约 0.00006°，只挡真正的数值退化；示教期的「框摆平行」由参数层
            // 用 1° 的判据拦，两层各管各的：参数层管操作错误，这里管数值安全
            const double dUr = edge[0].dR2 - edge[0].dR1, dUc = edge[0].dC2 - edge[0].dC1;
            const double dVr = edge[1].dR2 - edge[1].dR1, dVc = edge[1].dC2 - edge[1].dC1;  // 20261031 ZJH 边2 的方向向量
            const double dDen = dUr * dVc - dUc * dVr;            // 叉积
            const double dNorm = std::hypot(dUr, dUc) * std::hypot(dVr, dVc);               // 20261031 ZJH 两方向向量的模之积
            // 20261031 ZJH 有退化的线段，或两线几乎平行：没有稳定的交点
            if (!(dNorm > 0.0) || std::abs(dDen) < 1e-6 * dNorm) {
                // 20261031 ZJH 原因点名两种常见成因
                ctx.strError = QCoreApplication::translate("FindCornerTool", "量到的两条边平行，没有交点：顶点可能被磨平，或两个框摆到了同一条边上");
            } else {  // 20261031 ZJH 正常相交：求交点
                // 解 (P0 + t·U) = (Q0 + s·V) 的 t：t = ((Q0−P0) × V) / (U × V)
                const double dWr = edge[1].dR1 - edge[0].dR1, dWc = edge[1].dC1 - edge[0].dC1;
                const double t = (dWr * dVc - dWc * dVr) / dDen;  // 20261031 ZJH 交点在边1 上的参数 t
                dCornerRow = edge[0].dR1 + t * dUr;               // 20261031 ZJH 顶点行
                dCornerCol = edge[0].dC1 + t * dUc;               // 20261031 ZJH 顶点列
                // 20260913 ZJH **有向**夹角（0–180°），不是「两条无向直线的夹角」（那个恒在 [0,90]，
                // 分不出 120° 的钝角与 60° 的锐角，而顶点判定要的正是这个区别）。
                // 做法：每条边取**离顶点远的那个端点**，构成从顶点出发的两条射线，再求两射线的夹角。
                // 之所以取远端：搜索框可能一头压过顶点一点点，近端会落在顶点另一侧、方向就反了；
                // 远端永远落在这条边真正延伸出去的那一侧。这也是「框要摆在顶点一侧」那条提示的由来
                auto farRay = [&](const FittedEdge& e) {
                    const double d1 = std::hypot(e.dR1 - dCornerRow, e.dC1 - dCornerCol);  // 20261031 ZJH 起点到顶点的距离
                    const double d2 = std::hypot(e.dR2 - dCornerRow, e.dC2 - dCornerCol);  // 20261031 ZJH 终点到顶点的距离
                    const double dR = (d1 >= d2 ? e.dR1 : e.dR2) - dCornerRow;             // 20261031 ZJH 远端相对顶点的行差
                    const double dC = (d1 >= d2 ? e.dC1 : e.dC2) - dCornerCol;             // 20261031 ZJH 远端相对顶点的列差
                    return QPointF(dC, dR);   // (x=列, y=行)
                };
                const QPointF u = farRay(edge[0]), w = farRay(edge[1]);                    // 20261031 ZJH 边1、边2 的远端射线
                // 20261027 ZJH A2-a2b（裁定 A2-3）朝向：边 1 远端射线的方向。HALCON φ = atan2(−Δ行, Δ列)，BV 号取负 = atan2(Δ行, Δ列)
                if (std::hypot(u.x(), u.y()) > 1e-9) dDirDeg = std::atan2(u.y(), u.x()) * kRadToDeg;
                // 20261031 ZJH 两条射线的长度
                const double dLenU = std::hypot(u.x(), u.y()), dLenW = std::hypot(w.x(), w.y());
                // 20261031 ZJH 两条射线都不退化才求夹角
                if (dLenU > 1e-9 && dLenW > 1e-9) {
                    // 点积给 [0,180]：acos 的值域正好是 0–π，不需要再折。夹紧到 [−1,1] 防浮点越界
                    double dCosA = (u.x() * w.x() + u.y() * w.y()) / (dLenU * dLenW);
                    dCosA = dCosA > 1.0 ? 1.0 : (dCosA < -1.0 ? -1.0 : dCosA);  // 20261031 ZJH 夹到 [−1, 1]
                    dIncludedDeg = std::acos(dCosA) * kRadToDeg;                // 20261031 ZJH 有向夹角（度）
                }
            }
        }

        // 20261031 ZJH 夹角偏离参考角多少度，没有夹角时为 NaN
        const double dDiff = std::isnan(dIncludedDeg) ? dNaN : std::abs(dIncludedDeg - m_params.angleRef());
        // 20260913 ZJH 这里用**普通绝对差**而不是 angularDiffDeg：有向夹角落在 [0,180]，
        // 0°（对折）与 180°（一条直线）是两个截然不同的形状、不该被当成同一个，
        // 所以它不是模 180 的循环量，没有环绕盲区问题。无向直线角度（边1/边2 各自的角度）才需要 angularDiffDeg
        const bool bOk = !std::isnan(dDiff) && (m_params.angleTol() >= 1e9 || dDiff <= m_params.angleTol());
        // 20261031 ZJH 按整体判定给已有叠加（拟合线段）统一改色
        for (abi::OverlayItem& it : ov) it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        // 20261031 ZJH 求出了顶点才画十字
        if (!std::isnan(dCornerRow)) {
            // 顶点画成一个小十字（两条短折线）：Circle 画出来像个孔，容易和找圆的结果混
            constexpr double kCross = 8.0;
            // 20261031 ZJH 横线：按判定取色
            abi::OverlayItem h; h.kind = abi::OverlayKind::Polyline; h.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            // 20261031 ZJH 横线两端：顶点左右各 8 px
            h.pts = {QPointF(dCornerCol - kCross, dCornerRow), QPointF(dCornerCol + kCross, dCornerRow)};
            abi::OverlayItem vt = h;  // 20261031 ZJH 竖线照抄横线的样式
            // 20261031 ZJH 竖线两端：顶点上下各 8 px
            vt.pts = {QPointF(dCornerCol, dCornerRow - kCross), QPointF(dCornerCol, dCornerRow + kCross)};
            ov.push_back(h);          // 20261031 ZJH 收进横线
            ov.push_back(vt);         // 20261031 ZJH 收进竖线
        }
        // 两个搜索框（青）永远画：量不到的时候现场要靠它看出「框摆哪了」
        for (const PlacedEdgeRoi& p : placed) ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));

        table.setScalar(ctx.strNode, QStringLiteral("row"), {dCornerRow});  // 20261031 ZJH 顶点行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dCornerCol});  // 20261031 ZJH 顶点列
        table.setScalar(ctx.strNode, QStringLiteral("angle1"), {edge[0].dAngleDeg});  // 20261031 ZJH 边1 角度
        table.setScalar(ctx.strNode, QStringLiteral("angle2"), {edge[1].dAngleDeg});  // 20261031 ZJH 边2 角度
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dIncludedDeg});        // 20261031 ZJH 有向夹角
        // 20261027 ZJH A2-a2b 装配端口要的 x / y / dir 与跟着走的基准：参考系里两个框中线的交点、边 1 中线的方向 → 这一帧的顶点与朝向（刚体，同 BV 粗定位的 +0.5 像素口径）
        table.setScalar(ctx.strNode, QStringLiteral("x"), {dCornerCol});
        table.setScalar(ctx.strNode, QStringLiteral("y"), {dCornerRow});              // 20261031 ZJH y 即顶点行
        table.setScalar(ctx.strNode, QStringLiteral("dir"), {dDirDeg});               // 20261031 ZJH 顶点朝向（度）
        // 20261027 ZJH A2 评审严重 1：只在开了「输出基准」时发（缺省关：老方案后面的工具照旧跟前面的基准）
        if (m_params.emitBase() && std::isfinite(dCornerRow) && std::isfinite(dDirDeg)) {
            const CornerRoi a = m_params.roiA(), b = m_params.roiB();   // 20261027 ZJH 参考系里的两个框
            const double dUr = -std::sin(a.dPhi), dUc = std::cos(a.dPhi);   // 20261027 ZJH 主轴方向（行、列）
            const double dVr = -std::sin(b.dPhi), dVc = std::cos(b.dPhi);   // 20261031 ZJH 框 B 的主轴方向
            const double dDen = dUr * dVc - dUc * dVr;                      // 20261031 ZJH 两主轴方向的叉积
            // 20261031 ZJH 两主轴不平行才有参考顶点
            if (std::abs(dDen) > 1e-9) {
                // 20261031 ZJH 参考顶点在框 A 主轴上的参数 t
                const double t = ((b.dRow - a.dRow) * dVc - (b.dCol - a.dCol) * dVr) / dDen;
                const double dRefRow = a.dRow + t * dUr, dRefCol = a.dCol + t * dUc;   // 20261027 ZJH 参考顶点
                // 20261027 ZJH 参考朝向（评审次要 11：与实测同一条规则）：参考顶点指向框 A 离它远的那一端，BV 号
                const double dEr1 = a.dRow + a.dLen1 * dUr, dEc1 = a.dCol + a.dLen1 * dUc;   // 20261027 ZJH 框 A 主轴的两端
                const double dEr2 = a.dRow - a.dLen1 * dUr, dEc2 = a.dCol - a.dLen1 * dUc;   // 20261031 ZJH 框 A 主轴的另一端
                // 20261031 ZJH 第一端离参考顶点更远（并列取第一端）
                const bool bFirst = std::hypot(dEr1 - dRefRow, dEc1 - dRefCol) >= std::hypot(dEr2 - dRefRow, dEc2 - dRefCol);
                // 20261031 ZJH 参考朝向：参考顶点指向远端（度，BV 号）
                const double dRefDir = std::atan2((bFirst ? dEr1 : dEr2) - dRefRow, (bFirst ? dEc1 : dEc2) - dRefCol) * kRadToDeg;
                HalconCpp::HHomMat2D hoBaseOut;  // 20261031 ZJH 要发的基准
                // 20261031 ZJH 刚体基准：参考顶点搬到这一帧的顶点、转过两者的朝向差（BV 号取负换成 HALCON 口径），行列各加 0.5 对齐像素口径
                hoBaseOut.VectorAngleToRigid(dRefRow + 0.5, dRefCol + 0.5, 0.0, dCornerRow + 0.5, dCornerCol + 0.5, -(dDirDeg - dRefDir) / kRadToDeg);
                table.setFrameMat(ctx.strNode, QLatin1String(abi::kFieldBase), hoBaseOut);  // 20261031 ZJH 发进结果表，下游跟着它走
            }
        }
        abi::CheckItem item;  // 20261031 ZJH 唯一一条检查项：夹角
        item.strName = QStringLiteral("夹角");  // 20261031 ZJH 显示名
        item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("angle"));  // 20261031 ZJH 来源写成「节点.angle」
        // 与拟合直线同款：填的是**偏离参考角多少度**，下限恒 0、上限是容差
        item.dValue = dDiff; item.dMin = 0.0; item.dMax = m_params.angleTol();
        item.strUnit = QStringLiteral("deg"); item.bOk = bOk;  // 20261031 ZJH 单位度，合格与否同节点判定
        // 20261031 ZJH 检查项转成列表写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        return abi::ToolStatus::Ok;          // 20261031 ZJH 量不到也是业务结果，照常返回 Ok
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常：转成失败状态
        m_bModelReady = false;               // 20261031 ZJH 模型状态不明，下一轮重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 算子异常按失败返回
    }
}

}   // namespace quartz::tools
