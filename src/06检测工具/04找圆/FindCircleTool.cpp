#include "FindCircleTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <algorithm>   // 20261012 ZJH Q6-T5：std::min（内点行列两组取短的那组）
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
QVector<abi::FieldDesc> FindCircleTool::outputFields() const {
    return {field("row", "圆心行", QMetaType::Double, "px"), field("col", "圆心列", QMetaType::Double, "px"), field("radius", "半径", QMetaType::Double, "px"), field("diameter", "直径", QMetaType::Double, "px"),
            // 20260913 ZJH M6b / A-18 形位公差：圆度（最小包容环带宽度，定义见 FindCircleParams.cpp 的 rd 注释）
            field("roundness", "圆度", QMetaType::Double, "px"),
            // 20261012 ZJH Q6-T5 精度体检第 3 步（特征鲁棒性）：参与拟合的内点到圆心距离的均方根偏差（去掉均值 = 去掉半径本身），
            // 量的是「边点围着这个圆抖多少」。圆度仍按全部检出点（口径不变，见下面 run 里的说明）
            field("rms", "拟合残差 RMS", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
abi::ToolStatus FindCircleTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("roundness"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("rms"), {dNaN});   // 20261012 ZJH Q6-T5：拟合失败 / 内点不足时留 NaN
    // 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条）：圆心与半径原先没清——BadInput 与 HALCON 异常
    // 两条早退路径会留下上一轮的圆，单跑沿用上一轮的结果表时下游（位置修正、几何运算）读到的是旧圆
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dNaN});      // 20261029 ZJH 圆心行：没量到
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dNaN});      // 20261029 ZJH 圆心列：没量到
    table.setScalar(ctx.strNode, QStringLiteral("radius"), {dNaN});   // 20261029 ZJH 半径：没量到
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("FindCircleTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nW = img.Width(), nH = img.Height();
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();
            m_model.SetMetrologyModelImageSize(nW, nH);
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;
        } else {
            m_model.ClearMetrologyObject("all");   // 20260903 ZJH 圆心随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const CircleRoi roi = m_params.roi();
        // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
        // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
        // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dRow = ptBase.dRow;
        const double dCol = ptBase.dCol;
        // 20260912 ZJH A1-T4：期望圆的**半径**要跟着基准系的尺度走。此前只有圆心过了基准系
        // （transformBasePoint 套的是整个矩阵、含尺度，所以圆心一直是对的），半径原样不动——
        // 基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），零件大了一圈而期望圆
        // 还是原来那么大，量测扇区全落在真实圆周之外，现场看到的是「定位对着却拟合不出圆」。
        // 各向异性时圆的像本是椭圆，radiusScaleOfBase 取 sqrt(|det M|)（面积守恒的等效半径），
        // 理由与边界见 abi/BaseTransform.h 的注释。刚体基准系下恒为 1，既有方案一个数都不变。
        // 注意 measureLength1/2 **不**跟着缩放：它们是沿径向的搜索窗口深度，由边缘成像质量决定，
        // 不是零件尺寸的一部分；窗口本来就是套在（已经缩放过的）期望半径上的
        const double dRadiusExpected = roi.dRadius * abi::radiusScaleOfBase(ctx.hoBase);
        // 20260903 ZJH HALCON 偏差（HTuple.h 确认）：HTuple 没有三个 const char* 的构造重载，
        // htNames("num_measures","measure_transition","min_score") 编不过；改用 Append 逐个拼，跟 htValues 手法一致
        // 20260910 ZJH T2 P1 Task4 追加 distance_threshold/rand_seed 两对：已用 26.05 官方文档
        // add_metrology_object_circle_measure.html 的 GenParamName「List of values」核实过，这两个键在表内；
        // measure_sigma 不在表内——它是本调用下面的 MeasureSigma 位置参数，不走 GenParam（塞进 GenParam 会被
        // HALCON 当未知参数名拒绝），这也是为什么原来写死的 1.0 是替掉那个位置参数，不是从这里删掉
        HalconCpp::HTuple htNames;
        htNames.Append("num_measures");
        htNames.Append("measure_transition");
        htNames.Append("min_score");
        htNames.Append("distance_threshold");
        htNames.Append("rand_seed");
        // 20260912 ZJH A2-T3：插值档位。HALCON 键名 measure_interpolation，已核实它在本算子的
        // GenParamName「List of values」表内（文档说明「含义/用法/缺省同 gen_measure_rectangle2 的
        // Interpolation 参数」），与 measure_sigma 那种位置参数不同，这一个确实走 GenParam
        htNames.Append("measure_interpolation");
        HalconCpp::HTuple htValues;
        htValues.Append(static_cast<Hlong>(m_params.numMeasures()));
        htValues.Append(m_params.transition().toStdString().c_str());
        htValues.Append(m_params.minScore());
        htValues.Append(m_params.distanceThreshold());
        htValues.Append(static_cast<Hlong>(m_params.randSeed()));
        htValues.Append(m_params.interpolation().toStdString().c_str());
        // 20260903 ZJH HALCON 偏差（HMetrologyModel.h 确认）：AddMetrologyObjectCircleMeasure 返回 Hlong，不是 HTuple；
        // 存 Hlong 直传——GetMetrologyObjectResult 有 (Hlong Index, const char* Instance, …) 的精确重载；
        // GetMetrologyObjectMeasures 没有 Hlong 重载，但 HTuple(Hlong) 非 explicit，隐式转换匹配 (const HTuple&, …) 重载
        // 20260910 ZJH MeasureSigma 位置参数不再写死 1.0，改传 m_params.sigma()——缺省 1.0 与旧写死值相同，
        // 老配方（无 sigma 键）加载后这里的实参与升级前逐位一致
        const Hlong nIndex = m_model.AddMetrologyObjectCircleMeasure(dRow, dCol, dRadiusExpected, m_params.measureLength1(), m_params.measureLength2(), m_params.sigma(), m_params.threshold(), htNames, htValues);
        m_model.ApplyMetrologyModel(img);
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");
        QVector<abi::OverlayItem> ov;
        double dFitRow = dNaN, dFitCol = dNaN, dRadius = dNaN;
        double dRoundness = dNaN;   // 20260913 ZJH A-18：最小包容环带宽度
        double dRms = dNaN;         // 20261012 ZJH Q6-T5：内点径向距离的均方根偏差
        if (htResult.Length() >= 3) {
            dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dRadius = htResult[2].D();
            // 20260912 ZJH A2-T4 弧-弦修正：量测框沿切向有半宽 L（= measureLength2），它在圆周上平均到的是
            // **弦**而不是弧，于是量出来的半径系统性偏小。解析推导：切向偏移 t 处，圆周在量测框径向轴上的
            // 投影是 R−t²/(2R)；在 [−L, L] 上取平均得 R − L²/(6R)。所以补回 +L²/(6R)。
            // 这不是拟合出来的经验系数——A2-T4 的一次性诊断实测到两条标度律与它逐条吻合：偏差精确 ∝ 1/R
            //（bias×R ≈ 5.0 在 R=20…120 上恒定）且精确 ∝ L²（L=1…12），而与 PSF、与合成图子采样密度都无关；
            // 独立佐证是不带切向框的 XLD 路径在同一张图上偏差只有 1/7。修正后残差 L=5 时 −0.017 px（原 −0.086）。
            // 守两个边界：半径必须为正（除零），且修正量不得超过半径本身（L 大到离谱时不让结果失控）
            if (m_params.arcCorrection() && dRadius > 0.0) {
                const double dL = m_params.measureLength2();
                const double dDelta = (dL * dL) / (6.0 * dRadius);
                if (dDelta < dRadius) dRadius += dDelta;
            }
        } else ctx.strError = QCoreApplication::translate("FindCircleTool", "圆拟合失败（minScore=%1）").arg(m_params.minScore());
        // 20260913 ZJH M6b / A-18：实测边点在这里**一次取出**，后面判定与叠加共用。
        // 顺序是有讲究的——圆度要进判定，而叠加的颜色又要用判定结果，所以取点必须排在两者之前；
        // 原先这段在叠加块里，圆度会永远拿到 NaN（本任务自查出来的，没有落到用例上就先改对了）
        HalconCpp::HTuple htMRow, htMCol;
        double dMinR = 0.0, dMaxR = 0.0;
        Hlong nPts = 0;
        if (!std::isnan(dRadius)) {
            m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
            nPts = htMRow.Length();
            // 圆度 = 各点到**拟合圆心**的半径的 max − min（最小包容环带宽度，GB/T 1958）。
            // 与弧弦修正无关：那条修正给 dRadius 加一个常数，这里根本没用到 dRadius，
            // 用的是逐点到圆心的距离；常数在 max−min 里本来也会抵消。三个点以下不构成"环带"，留 NaN
            bool bFirstPt = true;
            for (Hlong i = 0; i < nPts; ++i) {
                const double dRad = std::hypot(htMRow[i].D() - dFitRow, htMCol[i].D() - dFitCol);
                if (bFirstPt) { dMinR = dMaxR = dRad; bFirstPt = false; }
                else if (dRad < dMinR) dMinR = dRad;
                else if (dRad > dMaxR) dMaxR = dRad;
            }
            if (nPts >= 3 && !bFirstPt) dRoundness = dMaxR - dMinR;
            // 20261012 ZJH Q6-T5：拟合残差 RMS 只用**参与拟合的内点**（used_edges，与拟合直线的直线度同一口径）——
            // 一个外点（灰尘、毛刺）就能把均方根拉到几个像素，读数就不再是「边点的抖动」了。
            // **圆度不改口径**、仍按上面的全部检出点（Q6 裁定 R8）：圆度是能挂上限的检查项，改成内点后
            // 比 distanceThreshold 还深的缺口会被当外点剔掉、圆度反而看不见它，已有方案的判定会跟着变
            HalconCpp::HTuple htFitRow, htFitCol;
            bool bInliers = true;   // 20261012 ZJH Q6 评审 A-M14：拿到的是内点（退回全部点时 rms 不给数）
            try {
                htFitRow = m_model.GetMetrologyObjectResult(nIndex, "all", "used_edges", "row");
                htFitCol = m_model.GetMetrologyObjectResult(nIndex, "all", "used_edges", "column");
            } catch (HalconCpp::HException&) {
                htFitRow = htMRow; htFitCol = htMCol;   // 取不到内点时退回全部点（只为不让这一路断掉；rms 不给数）
                bInliers = false;
            }
            if (htFitRow.Length() == 0 || htFitRow.Length() != htFitCol.Length()) { htFitRow = htMRow; htFitCol = htMCol; bInliers = false; }
            Hlong nResid = 0;       // 已累计的内点数
            double dMeanR = 0.0;    // 径向距离的滑动均值
            double dM2 = 0.0;       // 与均值之差的平方和（Welford 二阶量）
            const Hlong nFitPts = std::min(htFitRow.Length(), htFitCol.Length());
            for (Hlong i = 0; i < nFitPts; ++i) {
                const double dRad = std::hypot(htFitRow[i].D() - dFitRow, htFitCol[i].D() - dFitCol);   // 到拟合圆心的距离
                ++nResid;                                                 // 这一点进均方根
                const double dDelta = dRad - dMeanR;                      // 与旧均值之差
                dMeanR += dDelta / static_cast<double>(nResid);           // 更新均值
                dM2 += dDelta * (dRad - dMeanR);                          // 数值稳定的平方和
            }
            // 三点恒共圆、残差恒 0（会被读成「零噪声」），至少四个内点才给数。去均值后与弧弦修正无关（那条只给半径加常数）
            if (bInliers && nResid >= 4) dRms = std::sqrt(dM2 / static_cast<double>(nResid));
        }
        const double dDiameter = std::isnan(dRadius) ? dNaN : dRadius * 2.0;
        const bool bDiaOk = abi::CheckItem::inRange(dDiameter, m_params.diameterMin(), m_params.diameterMax());
        // 20260913 ZJH A-18：圆度独立成一条判定，与直径**各管各的**——一个零件可以直径合格而轮廓
        // 是椭圆或带缺口（圆度大），也可以很圆但整体偏大（直径超差）。不判时（哨兵 1e9）直接放行，
        // 一旦挂了上限，NaN 就判不合格（量不出来不能算合格）
        const bool bRoundOk = m_params.roundnessMax() >= 1e9
                                  ? true
                                  : (!std::isnan(dRoundness) && dRoundness <= m_params.roundnessMax());
        const bool bOk = bDiaOk && bRoundOk;
        if (!std::isnan(dRadius)) {
            abi::OverlayItem circle; circle.kind = abi::OverlayKind::Circle; circle.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
            circle.dRow = dFitRow; circle.dCol = dFitCol; circle.dRadius = dRadius;
            ov.push_back(circle);
            // 20260903 ZJH 量测到的边缘点连成折线（青）：现场看得出哪一段没量到。
            // 20260913 ZJH 点已经在上面算圆度时取过了，这里直接用，不再调一次 HALCON
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
            // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
            // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
            // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
            // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档标 real 的出参也可能把恰好整数的值存成 int）。
            // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
            // reserve 这一半没有这个前提，是纯收益，予以保留
            pts.pts.reserve(static_cast<int>(nPts));
            for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);
        }
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});
        table.setScalar(ctx.strNode, QStringLiteral("radius"), {dRadius});
        table.setScalar(ctx.strNode, QStringLiteral("diameter"), {dDiameter});
        table.setScalar(ctx.strNode, QStringLiteral("roundness"), {dRoundness});
        table.setScalar(ctx.strNode, QStringLiteral("rms"), {dRms});   // 20261012 ZJH Q6-T5
        abi::CheckItem item;
        item.strName = QStringLiteral("直径"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("diameter"));
        item.dValue = dDiameter; item.dMin = m_params.diameterMin(); item.dMax = m_params.diameterMax(); item.strUnit = QStringLiteral("px"); item.bOk = bDiaOk;
        // 20260913 ZJH A-18：圆度这一行恒定挂出来（不判时上限显示"不限"），不做成"设了才有"——
        // 检查项的行数在配方之间保持稳定，操作员与看板才不会因为换了个配方就少一行
        abi::CheckItem itemRound;
        itemRound.strName = QStringLiteral("圆度");
        itemRound.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("roundness"));
        itemRound.dValue = dRoundness; itemRound.dMin = -1e9; itemRound.dMax = m_params.roundnessMax();
        itemRound.strUnit = QStringLiteral("px"); itemRound.bOk = bRoundOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item, itemRound}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;   // 20260903 ZJH 模型状态不明就重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}
}
