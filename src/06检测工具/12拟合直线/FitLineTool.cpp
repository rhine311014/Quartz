#include "FitLineTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <algorithm>   // 20261110 ZJH std::max / std::min（画直线时夹到图框）
#include <cmath>
#include <limits>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260905 ZJH 只有 rect2 一种形状，不需要 C4 的三形状归一：中心过基准系、方向角加基准系旋转
struct PlacedLine { double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0; };
// 20261031 ZJH 直线区域过上游基准：中心走像素口径，方向角加基准旋转，半长随基准尺度缩放
PlacedLine placeLine(const Rect2Roi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedLine p;  // 20261031 ZJH 这一帧的直线区域
    // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
    // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
    // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
    const abi::BasePoint ptBase = abi::transformBasePoint(hoBase, roi.dRow, roi.dCol);
    p.dRow = ptBase.dRow;  // 20261031 ZJH 变换后的中心行
    p.dCol = ptBase.dCol;  // 20261031 ZJH 变换后的中心列
    p.dPhi = roi.dPhi + abi::rotationOfBase(hoBase);  // 20261031 ZJH 方向角加上基准的旋转
    // 20260912 ZJH A1-T4：半长要跟着基准系的**尺度**走。原注释「刚体变换无缩放，半长不变」这个前提
    // 只对纯刚体基准系成立——形状匹配 scaleMode=iso/aniso 时发出的 hom_mat_2d 里就带尺度，零件大了一圈
    // 而搜索带还是原来那么宽，线可能整段落到带外，现场看到的是「定位对着却拟合不出直线」。
    // 中心一直是对的（transformBasePoint 套的是整个矩阵、含尺度），漏的只有尺寸这一半。
    // 入参用 roi.dPhi（参考图坐标里的方向角），不是上一行已经加过基准系旋转的 p.dPhi
    const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(hoBase, roi.dPhi);
    // 20261031 ZJH 沿线半长与垂直搜索半宽各乘对应方向的倍数
    p.dLen1 = roi.dLen1 * scBase.dAlongLen1; p.dLen2 = roi.dLen2 * scBase.dAlongLen2;
    return p;  // 20261031 ZJH 交回这一帧的直线区域
}
// 20260913 ZJH M6b：angularDiffDeg 原本在这里，已抽到 ToolHelpers.h 作为唯一出处
// （找矩形与找顶点也要判角度，三处逐字相同）。判角度不许用 CheckItem::inRange 的裁定
// 也一并搬到了那里的注释里——那是本函数存在的全部理由，不该只留在本文件
}
// 20261031 ZJH 声明输出字段：两端点、角度、长度、直线度、残差、幅值曲线，以及通过、检查项、叠加
QVector<abi::FieldDesc> FitLineTool::outputFields() const {
    // 20261031 ZJH 端点坐标单位都是像素
    return {field("row1", "起点行", QMetaType::Double, "px"), field("col1", "起点列", QMetaType::Double, "px"),
            field("row2", "终点行", QMetaType::Double, "px"), field("col2", "终点列", QMetaType::Double, "px"),
            field("phi", "角度", QMetaType::Double, "deg"), field("length", "长度", QMetaType::Double, "px"),
            // 20260913 ZJH M6b / A-18 形位公差：直线度（最小包容带宽度，定义见 FitLineParams.cpp 的 st 注释）
            field("straightness", "直线度", QMetaType::Double, "px"),
            // 20261012 ZJH Q6-T5 精度体检第 3 步（特征鲁棒性）：参与拟合的内点到拟合线的法向残差均方根（去掉整体偏移）。
            // 它量的是「边点围着这条线抖多少」，也就是这条边在这张图上的定位噪声；直线度量的是最外两点的带宽，两者各管各的
            field("rms", "拟合残差 RMS", QMetaType::Double, "px"),
            // 20260922 ZJH 用户 09-22「找线工具要像康耐视基恩士一样显示找线的曲线图」。
            // 键名与 x 轴口径**与卡尺逐字相同**（CaliperTool.cpp 那三个字段是样板）：
            // 节点设置窗口那段接线是按键名通用写的、不认算子类型，改键名它就认不出来了。
            // 只在「输出幅值曲线」打开时写，缺省是空表。
            // **与卡尺的唯一差别**：卡尺只有 1 个量测框 ⇒ 1 条剖面；拟合直线有 numMeasures 个
            // 量测区（缺省 30）⇒ **30 条**。30 条首尾相接扁平存进 profile，
            // 每条多长由 profileLen 给——界面据此切开叠画（用户 09-22 选的就是叠画：
            // 一眼看得出哪几个量测点没测到边，那正是调阈值时最想知道的事）
            listField("profile", "灰度剖面", QMetaType::Double, "", ""),
            field("profileLen", "每条剖面长度", QMetaType::Int),
            listField("edgePos", "边候选位置", QMetaType::Double, "", ""),
            listField("edgeAmp", "边候选幅值", QMetaType::Double, "", ""),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
// 20261031 ZJH 每帧执行：直线区域过基准，metrology 沿线量边拟合，再判角度与直线度
abi::ToolStatus FitLineTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 先清成缺省：未通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 直线度清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("straightness"), {std::numeric_limits<double>::quiet_NaN()});
    table.setScalar(ctx.strNode, QStringLiteral("rms"), {dNaN});   // 20261012 ZJH Q6-T5：出图 / 拟合失败 / 内点不足时留 NaN
    table.setScalar(ctx.strNode, QStringLiteral("row1"), {dNaN});  // 20261031 ZJH 起点行清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("col1"), {dNaN});  // 20261031 ZJH 起点列清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("row2"), {dNaN});  // 20261031 ZJH 终点行清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("col2"), {dNaN});  // 20261031 ZJH 终点列清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("phi"), {dNaN});   // 20261031 ZJH 角度清成 NaN
    table.setScalar(ctx.strNode, QStringLiteral("length"), {dNaN});  // 20261031 ZJH 长度清成 NaN
    // 20261029 ZJH 全仓审核 A5「违反模块规定」第 1 条（README 新增算子清单第 12 条）：幅值曲线四项只在「输出幅值曲线」打开时写，
    // 原先开头不清——关掉之后（或早退时）单跑沿用上一轮的结果表，节点设置窗口照样画出上一轮的剖面。缺省 = 空表（字段注释「缺省是空表」）
    for (const char* szKey : {"profile", "profileLen", "edgePos", "edgeAmp"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});   // 20261029 ZJH 四项清空
    // 20261031 ZJH 没有输入图（上游没出图或键名写错）：报输入错误
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("FitLineTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {  // 20261031 ZJH HALCON 调用全部兜住，异常时作废模型
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 输入图
        const Hlong nW = img.Width(), nH = img.Height();                  // 20261031 ZJH 图幅，模型按它建
        // 20261031 ZJH 第一次跑、上次异常作废过、或图幅变了：重建 metrology 模型
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();  // 20261031 ZJH 新建一个空模型
            m_model.SetMetrologyModelImageSize(nW, nH);                   // 20261031 ZJH 告诉模型图幅
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;  // 20261031 ZJH 记下建模图幅，标记可用
        } else {  // 20261031 ZJH 模型可用且图幅没变
            m_model.ClearMetrologyObject("all");   // 20260905 ZJH 线的位置随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const PlacedLine p = placeLine(m_params.roi(), ctx.hoBase);  // 20261031 ZJH 直线区域跟随上游基准落到这一帧上
        // 20260905 ZJH 与 rectOverlay 同一套几何（列=x 行=y、长轴沿 phi）：
        // 保证「拟合用的线段」与「画出来的框」是同一个东西，现场看到的框就是实际扫描的范围
        const double dCos = std::cos(p.dPhi), dSin = std::sin(p.dPhi);
        const double dAx = p.dLen1 * dCos, dAy = -p.dLen1 * dSin;  // 20261031 ZJH 沿线半长分解到列与行上的分量
        const double dRowBegin = p.dRow - dAy, dColBegin = p.dCol - dAx;  // 20261031 ZJH 线段起点：中心往反方向走一个半长
        const double dRowEnd   = p.dRow + dAy, dColEnd   = p.dCol + dAx;  // 20261031 ZJH 线段终点：中心往正方向走一个半长
        // 20260905 ZJH 出图预检：与卡尺同口径，框飞出图判业务 NG 而不是撞 HALCON 异常
        const double dWidth = static_cast<double>(nW), dHeight = static_cast<double>(nH);
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);  // 20261031 ZJH 中心在图外：跳过量测，判业务 NG
        QVector<abi::OverlayItem> ov{rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2)};  // 20261031 ZJH 叠加先放扫描框
        // 20261031 ZJH 各读数缺省 NaN，出图或拟合失败时就这样写出去
        double dR1 = dNaN, dC1 = dNaN, dR2 = dNaN, dC2 = dNaN, dPhiDeg = dNaN, dLength = dNaN;
        double dStraightness = dNaN;   // 20260913 ZJH A-18：最小包容带宽度
        double dRms = dNaN;            // 20261012 ZJH Q6-T5：内点法向残差的均方根（去均值）
        if (!bOutside) {               // 20261031 ZJH 中心在图内才量
            // 20260905 ZJH HALCON 偏差（HTuple.h 确认）：HTuple 没有三个 const char* 的构造重载，
            // 逐个 Append 拼，与找圆同手法
            // 20260910 ZJH T2 P1 Task4 追加 distance_threshold/rand_seed 两对：已用 26.05 官方文档
            // add_metrology_object_line_measure.html 的 GenParamName「List of values」核实过，这两个键在表内；
            // measure_sigma 不在表内——它是下面的 MeasureSigma 位置参数，不走 GenParam（塞进 GenParam 会被
            // HALCON 当未知参数名拒绝），这也是为什么原来写死的 1.0 是替掉那个位置参数，不是从这里删掉
            HalconCpp::HTuple htNames;
            htNames.Append("num_measures");  // 20261031 ZJH 量测区个数
            htNames.Append("measure_transition");  // 20261031 ZJH 边极性
            htNames.Append("min_score");           // 20261031 ZJH 拟合分数下限
            htNames.Append("distance_threshold");  // 20261031 ZJH RANSAC 判内点的最大距离
            htNames.Append("rand_seed");           // 20261031 ZJH RANSAC 随机种子
            // 20260912 ZJH A2-T3：插值档位。HALCON 键名 measure_interpolation，已核实它在本算子的
            // GenParamName「List of values」表内（文档说明「含义/用法/缺省同 gen_measure_rectangle2 的
            // Interpolation 参数」），与 measure_sigma 那种位置参数不同，这一个确实走 GenParam
            htNames.Append("measure_interpolation");
            HalconCpp::HTuple htValues;  // 20261031 ZJH 与上面的参数名逐个对应的取值
            htValues.Append(static_cast<Hlong>(m_params.numMeasures()));  // 20261031 ZJH 量测区个数（整数）
            htValues.Append(m_params.transition().toStdString().c_str());  // 20261031 ZJH 边极性串
            htValues.Append(m_params.minScore());  // 20261031 ZJH 拟合分数下限
            htValues.Append(m_params.distanceThreshold());                 // 20261031 ZJH RANSAC 距离阈值
            htValues.Append(static_cast<Hlong>(m_params.randSeed()));      // 20261031 ZJH 随机种子（整数）
            htValues.Append(m_params.interpolation().toStdString().c_str());  // 20261031 ZJH 插值档位串
            // 20260905 ZJH add_metrology_object_line_measure 的两个 MeasureLength 与卡尺 HMeasure 的 len1/len2
            // 语义相反——已用 HMetrologyModel.h 与 HALCON 官方算子文档
            // （doc_en_US/html/reference/operators/add_metrology_object_line_measure.html）核对：
            // "MeasureLength1: Half length of the measure regions perpendicular to the boundary."
            // "MeasureLength2: Half length of the measure regions tangential to the boundary."
            // 即 MeasureLength1 是垂直于对象的搜索半长（= ROI 短轴 p.dLen2），MeasureLength2 是沿对象切向的
            // 半宽（= measureWidth）；brief 给的映射与官方文档逐字一致，不是凭 brief 断言直接抄
            // 20260910 ZJH MeasureSigma 位置参数不再写死 1.0，改传 m_params.sigma()——缺省 1.0 与旧写死值相同，
            // 老配方（无 sigma 键）加载后这里的实参与升级前逐位一致。FitLineParams::fromSet 的半长校验用的
            // 正是这里的 p.dLen2（= lineRoi.len2），与 MeasureLength1 实参保持同一个键，不是 measureWidth
            const Hlong nIndex = m_model.AddMetrologyObjectLineMeasure(dRowBegin, dColBegin, dRowEnd, dColEnd,
                                                                      p.dLen2, m_params.measureWidth(), m_params.sigma(), m_params.threshold(), htNames, htValues);
            m_model.ApplyMetrologyModel(img);  // 20261031 ZJH 在这一帧上量边并拟合
            // 20261031 ZJH 取拟合结果：起止两端点的行列
            const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");
            if (htResult.Length() >= 4) {      // 20261031 ZJH 拟合成功（四个数齐了）
                // 20261031 ZJH 起点行列与终点行列
                dR1 = htResult[0].D(); dC1 = htResult[1].D(); dR2 = htResult[2].D(); dC2 = htResult[3].D();
                // 20260905 ZJH 行向下为正，所以行差取负号再 atan2，与 rectOverlay 的 phi 约定一致；
                // 归一到 [-90,90]：一条直线的方向与它反向是同一条线，180° 翻转不该让判定窗口失效
                constexpr double kRadToDeg = 57.295779513082320876798154814105;   // 180/π，MSVC 默认不给 M_PI，不要 include <math.h> 靠它
                dPhiDeg = std::atan2(-(dR2 - dR1), dC2 - dC1) * kRadToDeg;        // 20261031 ZJH 起点指向终点的方向角，单位度
                if (dPhiDeg > 90.0)  dPhiDeg -= 180.0;  // 20261031 ZJH 大于 90° 折回到 [-90,90]
                if (dPhiDeg < -90.0) dPhiDeg += 180.0;  // 20261031 ZJH 小于 -90° 同样折回
                dLength = std::hypot(dR2 - dR1, dC2 - dC1);          // 20261031 ZJH 拟合线段长度
                abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 叠加：拟合出的线段
                seg.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};    // 20261031 ZJH 两端点（列为 x、行为 y）
                // 20261110 ZJH 用户 11-10「显示直线还是线段」：选了直线就沿方向延长到图框（只改画法，row1 / col1 … 结果字段照旧是两端点）
                if (m_params.drawFullLine()) {
                    const double dDx = dC2 - dC1, dDy = dR2 - dR1;   // 方向（列、行）
                    double dT0 = -1e18, dT1 = 1e18;                  // 参数区间：点 = 起点 + t × 方向，落在图框里的那一段
                    bool bHit = std::hypot(dDx, dDy) > 1e-9;         // 两端点重合：没有方向，照线段画
                    // 逐轴夹（Liang–Barsky）：p = 起点坐标、d = 方向分量、[0, dMax] = 这一轴的图框
                    const auto fnClip = [&dT0, &dT1, &bHit](double p, double d, double dMax) {
                        if (std::abs(d) < 1e-12) {           // 平行于这一轴的边：起点在框外就整条不进框
                            if (p < 0.0 || p > dMax) bHit = false;
                            return;
                        }
                        const double dA = (0.0 - p) / d, dB = (dMax - p) / d;   // 进 / 出这一轴两条边的参数
                        dT0 = std::max(dT0, std::min(dA, dB));
                        dT1 = std::min(dT1, std::max(dA, dB));
                    };
                    fnClip(dC1, dDx, dWidth - 1.0);    // 列方向
                    fnClip(dR1, dDy, dHeight - 1.0);   // 行方向
                    if (bHit && dT0 < dT1) seg.pts = {QPointF(dC1 + dT0 * dDx, dR1 + dT0 * dDy), QPointF(dC1 + dT1 * dDx, dR1 + dT1 * dDy)};
                }
                ov.push_back(seg);                                   // 颜色在判定算出后再定，见下
                // 20260905 ZJH 量测点折线（青）：现场看得出哪一段没量到，照找圆 FindCircleTool::run 里量测点折线那段
                // ================= 20260922 ZJH 幅值曲线（用户 09-22 点名要的那张图）=================
                // **为什么要自己建量测框、不能问 metrology 要**：官方文档对
                // get_metrology_object_measures 明写「these points 的顺序未定义，而且**无法把边定位结果
                // 归属到具体的量测区**」，metrology 模型也没有任何吐剖面的出口。
                // 所以沿线自己按 HALCON 文档描述的摆法重建 N 个 gen_measure_rectangle2，各自 measure_projection。
                //
                // 几何口径（与上面 AddMetrologyObjectLineMeasure 的实参一一对应，别弄反）：
                //   · 量测方向 = **垂直于直线**。gen_measure_rectangle2 的 Phi 是主轴方向，
                //     所以 Phi = 线的 phi + 90°；
                //   · Length1（沿主轴的半长）= p.dLen2，正是 MeasureLength1「垂直于对象的半长」；
                //   · Length2（垂直主轴的半宽）= measureWidth，正是 MeasureLength2「沿对象切向的半宽」。
                //   · 中心均布在线上，**但首末两个各自从端点内缩一个切向半宽**。
                //     09-22 第一版按"端到端均布"写、注释里标成"假设"；09-23 用
                //     get_metrology_object_measures 返回的那批**HALCON 实际用的**量测区核了一遍
                //     （TestFitLine 那条「量测区中心的分布假设」用例），实测最大差 **5.0 px**，
                //     而当时的 measureWidth 正好也是 5.0——不是巧合。按内缩公式重算后差值掉到亚像素。
                //     **假设已经验掉，不再是假设。**
                if (m_params.outputProfile()) {
                    const int nMeas = std::max(2, m_params.numMeasures());  // 20261031 ZJH 量测框个数，至少两个
                    constexpr double kHalfPi = 1.5707963267948966192313216916398;  // 20261031 ZJH 90° 的弧度
                    const double dPhiMeas = p.dPhi + kHalfPi;   // 垂直于线 = 量测方向
                    QVariantList lstProfile, lstPos, lstAmp;    // 20261031 ZJH 剖面首尾相接、边候选位置、边候选幅值
                    int nProfLen = 0;  // 20261031 ZJH 每条剖面的长度，以第一条为准
                    // 20260923 ZJH 内缩量 = 切向半宽占整段的比例。段太短时不缩——
                    // 缩过头会让首末两个中心越过彼此，那比偏几个像素糟得多
                    const double dSegLen = std::hypot(dRowEnd - dRowBegin, dColEnd - dColBegin);
                    // 20261031 ZJH 段长超过两个切向半宽才内缩，内缩量按比例算
                    const double dShrink = (dSegLen > 2.0 * m_params.measureWidth())
                                               ? (m_params.measureWidth() / dSegLen) : 0.0;
                    // 20261031 ZJH 逐个量测框：取剖面与边候选
                    for (int i = 0; i < nMeas; ++i) {
                        // 中心沿 ROI 线段均布，首末各内缩一个切向半宽（见上面那段核验记录）
                        const double tRaw = (nMeas > 1) ? (static_cast<double>(i) / (nMeas - 1)) : 0.5;
                        const double t = dShrink + tRaw * (1.0 - 2.0 * dShrink);  // 20261031 ZJH 内缩后的参数位置
                        const double dCenterRow = dRowBegin + (dRowEnd - dRowBegin) * t;  // 20261031 ZJH 量测框中心行
                        const double dCenterCol = dColBegin + (dColEnd - dColBegin) * t;  // 20261031 ZJH 量测框中心列
                        try {  // 20261031 ZJH 单个框失败只跳过它
                            // 20261031 ZJH 按与 metrology 相同的几何建一个量测框
                            HalconCpp::HMeasure meas(dCenterRow, dCenterCol, dPhiMeas, p.dLen2, m_params.measureWidth(),
                                                     nW, nH, m_params.interpolation().toStdString().c_str());   // 20260929 ZJH 图宽高传 Hlong 原值，不经 double
                            const HalconCpp::HTuple htProf = meas.MeasureProjection(img);                       // 20261031 ZJH 沿量测方向的灰度剖面
                            const Hlong nProf = htProf.Length();  // 20261031 ZJH 剖面长度
                            if (nProf <= 0) continue;             // 20261031 ZJH 取不到剖面就跳过这个框
                            // 20260922 ZJH 逐条长度必须一致，界面才能按固定步长切开。理论上同几何同插值一定一致；
                            // 万一不一致（HALCON 对贴边的框可能截短），**以第一条为准，后面长度不同的整条丢掉**——
                            // 宁可少画一条，也不要让切分错位、把两条曲线接成一条锯齿
                            if (nProfLen == 0) nProfLen = static_cast<int>(nProf);
                            else if (static_cast<int>(nProf) != nProfLen) continue;  // 20261031 ZJH 长度对不上整条丢掉
                            // 20261031 ZJH 剖面追加到总表尾部
                            for (Hlong k = 0; k < nProf; ++k) lstProfile.push_back(htProf[k].D());
                            // 候选按**极低阈值 1.0 + transition=all** 取（不是用户设的 threshold）：
                            // 界面拖阈值线时靠这张全量表即时重画，不必每拖一格重跑算子。同卡尺口径
                            HalconCpp::HTuple pr, pc, pa, pd;
                            // 20261031 ZJH 极低阈值、两种极性、全部边，取全量候选
                            meas.MeasurePos(img, m_params.sigma(), 1.0, "all", "all", &pr, &pc, &pa, &pd);
                            // 位置换算成**剖面下标**，与曲线共用一根 x 轴（公式同卡尺：沿量测方向投影）
                            const double dSpan = (nProf > 1) ? (2.0 * p.dLen2) : 0.0;
                            // 20261031 ZJH 每个边候选换成剖面下标并记下幅值
                            for (Hlong k = 0; k < pa.Length(); ++k) {
                                // 20261031 ZJH 候选点相对框中心、沿量测方向的有符号位置
                                const double tt = (pc[k].D() - dCenterCol) * std::cos(dPhiMeas)
                                                - (pr[k].D() - dCenterRow) * std::sin(dPhiMeas);
                                // 20261031 ZJH 位置平移到从 0 起，再按剖面长度缩放成下标
                                lstPos.push_back(dSpan > 0.0 ? (tt + p.dLen2) / dSpan * static_cast<double>(nProf - 1) : 0.0);
                                lstAmp.push_back(pa[k].D());  // 20261031 ZJH 带符号的边幅值
                            }
                        } catch (HalconCpp::HException&) {    // 20261031 ZJH 这一个框失败
                            // 20260922 ZJH 单个量测框失败（贴边、尺寸非法）不该让整条线的判定跟着失败——
                            // 这张图是**调参辅助**，少一条曲线只是少看一点信息。跳过它，别往上抛
                            continue;
                        }
                    }
                    table.setScalar(ctx.strNode, QStringLiteral("profile"), lstProfile);  // 20261031 ZJH 发布剖面
                    // 20261031 ZJH 发布每条剖面的长度
                    table.setScalar(ctx.strNode, QStringLiteral("profileLen"), QVariantList{nProfLen});
                    table.setScalar(ctx.strNode, QStringLiteral("edgePos"), lstPos);      // 20261031 ZJH 发布边候选位置（剖面下标）
                    table.setScalar(ctx.strNode, QStringLiteral("edgeAmp"), lstAmp);      // 20261031 ZJH 发布边候选幅值
                }

                HalconCpp::HTuple htMRow, htMCol;  // 20261031 ZJH metrology 实际检出的全部边点
                m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);  // 20261031 ZJH 取全部边点（含外点），叠加用
                // 20261031 ZJH 叠加：全部量测点连成折线
                abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
                // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
                // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
                // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
                // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
                // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档标 real 的出参也可能把恰好整数的值存成 int）。
                // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
                // reserve 这一半没有这个前提，是纯收益，予以保留
                const Hlong nPts = htMRow.Length();
                pts.pts.reserve(static_cast<int>(nPts));  // 20261031 ZJH 先按点数预留
                // 20260919 ZJH 直线度改用**参与拟合的内点**（用户 09-19「压到 ms 级」一轮里发现的缺陷）。
                // 原先用的是 get_metrology_object_measures 的**全部**检出点，里面含着 RANSAC 判定为外点、
                // 根本不属于这条边的东西（纹理点、过曝毛刺）。后果是读数被单个外点支配：
                // AA 区实测「直线度」给到 100–200 px，而那条边本身是直的——判据完全失去判别力
                // （上限设到 200 才有 20/20 通过，那等于没判）。
                // HALCON 给得出内点：get_metrology_object_result 的 'used_edges' 档
                //（文档原文「the edge points, that were actually used for a fitted metrology object」）。
                // **叠加层仍画全部测量点**——现场要看得见哪些点被剔除了，那是调参的依据；
                // 变的只是直线度这一个读数的口径：它现在量的是零件的边，不是噪声
                HalconCpp::HTuple htFitRow, htFitCol;
                bool bInliers = true;   // 20261012 ZJH Q6 评审 A-M14：拿到的是内点（退回全部点时 rms 不给数：含外点的均方根会冒充边点的抖动）
                try {                   // 20261031 ZJH 取参与拟合的内点
                    // 20261031 ZJH 内点行坐标
                    htFitRow = m_model.GetMetrologyObjectResult(nIndex, "all", "used_edges", "row");
                    // 20261031 ZJH 内点列坐标
                    htFitCol = m_model.GetMetrologyObjectResult(nIndex, "all", "used_edges", "column");
                } catch (HalconCpp::HException&) {  // 20261031 ZJH 取不到内点
                    // 取不到内点（老版本/异常）时退回全部点：宁可给个偏大的读数，也不要让这一路断掉
                    htFitRow = htMRow; htFitCol = htMCol;
                    bInliers = false;  // 20261031 ZJH 标记退回了全部点
                }
                // 20261031 ZJH 内点不足两个或行列不等长：同样退回全部点
                if (htFitRow.Length() < 2 || htFitRow.Length() != htFitCol.Length()) { htFitRow = htMRow; htFitCol = htMCol; bInliers = false; }
                // 20260913 ZJH M6b / A-18：顺手把直线度算出来。
                // 直线度用内点、叠加层用全部点，所以下面是两个各自的循环。
                // 直线度 = 各点到拟合线的**带符号**法向距离的 max − min（最小包容带宽度，GB/T 1958）。
                // 用带符号而不是 |d| 的 max：|d| 的最大值是"最远那一点离中线多远"，
                // 而包容带宽度是"最外的两点相距多远"——一条整体向一侧鼓起的边，前者会低报一半。
                // 分母 dLength 是拟合线段长度，退化成一点时留 NaN（不除零）
                const double dNr = -(dC2 - dC1), dNc = (dR2 - dR1);   // 法向（未归一）
                const double dNorm = std::hypot(dNr, dNc);            // 20261031 ZJH 法向向量的长度
                // 叠加层：全部测量点都画出来（含被剔除的，现场靠它看出参数该怎么调）
                for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
                // 直线度：只用内点
                double dMinD = 0.0, dMaxD = 0.0;
                bool bFirst = true;     // 20261031 ZJH 还没取到第一个点
                // 20261012 ZJH Q6-T5：残差均方根与直线度同一批内点、同一个带符号距离，Welford 一遍累计（不存点）
                Hlong nResid = 0;       // 已累计的内点数
                double dMeanD = 0.0;    // 带符号距离的滑动均值
                double dM2 = 0.0;       // 与均值之差的平方和（Welford 二阶量）
                const Hlong nFitPts = htFitRow.Length();  // 20261031 ZJH 内点个数
                // 20261031 ZJH 逐个内点算到拟合线的带符号距离，线段退化时不算
                for (Hlong i = 0; i < nFitPts && dNorm > 1e-12; ++i) {
                    // 20261031 ZJH 点到拟合线的带符号法向距离
                    const double d = ((htFitRow[i].D() - dR1) * dNr + (htFitCol[i].D() - dC1) * dNc) / dNorm;
                    if (bFirst) { dMinD = dMaxD = d; bFirst = false; }       // 20261031 ZJH 第一个点同时是最小与最大
                    else if (d < dMinD) dMinD = d;  // 20261031 ZJH 更新最小
                    else if (d > dMaxD) dMaxD = d;  // 20261031 ZJH 更新最大
                    ++nResid;                                                // 20261012 ZJH 这一点进均方根
                    const double dDelta = d - dMeanD;                        // 与旧均值之差
                    dMeanD += dDelta / static_cast<double>(nResid);          // 更新均值
                    dM2 += dDelta * (d - dMeanD);                            // 新旧两个差相乘：数值稳定的平方和
                }
                // 一个点连"带"都构不成（宽度恒 0，报出去会被误读成"完美笔直"），至少两个点才给数
                if (nFitPts >= 2 && !bFirst) dStraightness = dMaxD - dMinD;
                // 20261012 ZJH Q6-T5：两点恒共线、残差恒 0（报出去会被读成「零噪声」），至少三个内点才给数。
                // 去掉均值再求均方根：拟合线若因稳健加权没穿过点的重心，那段整体偏移是拟合口径，不是边的抖动
                if (bInliers && nResid >= 3) dRms = std::sqrt(dM2 / static_cast<double>(nResid));
                // 20261110 ZJH 用户 11-10「要能选择显示拟合点」：原来把全部量测点连成一条折线（看不出一个个点），改成每点一个小叉；关了不画。
                // 一个叉是一条 5 点折线（不能是两点：两点的折线下面会被当成拟合线段按判定上色）；叉的大小按图的短边取，大图上也看得见
                if (m_params.showPoints()) {
                    const double dS = std::max(2.0, std::min(dWidth, dHeight) / 400.0);   // 叉的半边长（像素）
                    for (const QPointF& pt : pts.pts) {
                        abi::OverlayItem cross; cross.kind = abi::OverlayKind::Polyline; cross.color = abi::OverlayColor::Info;
                        cross.pts = {QPointF(pt.x() - dS, pt.y() - dS), QPointF(pt.x() + dS, pt.y() + dS), pt,
                                     QPointF(pt.x() - dS, pt.y() + dS), QPointF(pt.x() + dS, pt.y() - dS)};
                        ov.push_back(cross);
                    }
                }
            } else {  // 20261031 ZJH 拟合失败（分数或点数不够）
                // 20261031 ZJH 记下原因（带当前分数下限），读数留 NaN，后面判不合格
                ctx.strError = QCoreApplication::translate("FitLineTool", "直线拟合失败（minScore=%1）").arg(m_params.minScore());
            }
        }
        // 20260905 ZJH 评审修复轮 1（Important）：不能用 abi::CheckItem::inRange(dPhiDeg, angleMin, angleMax) 判角度——
        // inRange 是纯线性区间比较（在 abi 里，不可改），phi 却是循环量（无向直线模 180° 同一条），
        // 归一到 [-90,90] 后线性窗口在环绕点（±90°）必然留盲区：90.3° 折成 -89.7°，[85,95] 这种窗口会把
        // 物理上几乎垂直的边挡在外面。换成「参考角+容差」原语：先算与参考角的模 180° 角差（angularDiffDeg，
        // 定义见上），再跟容差比，环绕点天然连续，不存在盲区
        const double dDiff = angularDiffDeg(dPhiDeg, m_params.angleRef());
        // 20261031 ZJH 角差不是 NaN，且容差为哨兵或角差在容差内，才算角度合格
        const bool bAngleOk = !std::isnan(dDiff) && (m_params.angleTol() >= 1e9 || dDiff <= m_params.angleTol());
        // 20260913 ZJH A-18：直线度独立成一条判定。注意它与角度**各管各的**——一条线可以角度完全
        // 正确而边是波浪形，也可以笔直但整条歪了。不判时（哨兵 1e9）拟合失败的 NaN 也不该拖累整体，
        // 所以哨兵这一档直接放行；一旦挂了上限，NaN 就判不合格（量不出来不能算合格）
        const bool bStraightOk = m_params.straightnessMax() >= 1e9
                                     ? true
                                     : (!std::isnan(dStraightness) && dStraightness <= m_params.straightnessMax());
        const bool bOk = bAngleOk && bStraightOk;  // 20261031 ZJH 两条判定都过才合格
        // 20260905 ZJH 拟合线段的颜色要等判定出来才知道：上面先 push 了 Info 色，这里回填
        for (abi::OverlayItem& it : ov) if (it.kind == abi::OverlayKind::Polyline && it.pts.size() == 2) it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        table.setScalar(ctx.strNode, QStringLiteral("row1"), {dR1});  // 20261031 ZJH 发布起点行
        table.setScalar(ctx.strNode, QStringLiteral("col1"), {dC1});  // 20261031 ZJH 发布起点列
        table.setScalar(ctx.strNode, QStringLiteral("row2"), {dR2});  // 20261031 ZJH 发布终点行
        table.setScalar(ctx.strNode, QStringLiteral("col2"), {dC2});  // 20261031 ZJH 发布终点列
        table.setScalar(ctx.strNode, QStringLiteral("phi"), {dPhiDeg});  // 20261031 ZJH 发布角度
        table.setScalar(ctx.strNode, QStringLiteral("length"), {dLength});  // 20261031 ZJH 发布长度
        table.setScalar(ctx.strNode, QStringLiteral("straightness"), {dStraightness});  // 20261031 ZJH 发布直线度
        table.setScalar(ctx.strNode, QStringLiteral("rms"), {dRms});   // 20261012 ZJH Q6-T5
        abi::CheckItem item;  // 20261031 ZJH 检查项一：角度
        // 20261031 ZJH 名称与来源字段
        item.strName = QStringLiteral("角度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("phi"));
        // 20260905 ZJH item.dValue 填角差（偏离参考角多少度），不是绝对角度 dPhiDeg 本身——
        // 现场看到「偏离参考角 X 度」比看绝对角度更直接，dMin=0（角差非负）、dMax=容差
        item.dValue = dDiff; item.dMin = 0.0; item.dMax = m_params.angleTol(); item.strUnit = QStringLiteral("deg"); item.bOk = bAngleOk;
        // 20260913 ZJH A-18：直线度这一行恒定挂出来（不判时上限显示"不限"），不做成"设了才有"——
        // 检查项的行数在配方之间保持稳定，操作员与看板才不会因为换了个配方就少一行
        abi::CheckItem itemStraight;
        itemStraight.strName = QStringLiteral("直线度");  // 20261031 ZJH 检查项二的名称
        // 20261031 ZJH 来源字段：本节点的直线度
        itemStraight.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("straightness"));
        // 20261031 ZJH 读数与上限，下限取哨兵
        itemStraight.dValue = dStraightness; itemStraight.dMin = -1e9; itemStraight.dMax = m_params.straightnessMax();
        itemStraight.strUnit = QStringLiteral("px"); itemStraight.bOk = bStraightOk;  // 20261031 ZJH 单位与是否合格
        // 20261031 ZJH 两条检查项一起发布
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item, itemStraight}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 发布叠加：扫描框、线段与量测点
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});            // 20261031 ZJH 发布判定结果
        return abi::ToolStatus::Ok;          // 20261031 ZJH 本帧量测完成
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常
        m_bModelReady = false;   // 20260905 ZJH 模型状态不明就重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 按运行失败返回
    }
}
}
