#include "FitLineTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
abi::OverlayItem rectOverlay(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    abi::OverlayItem it; it.kind = abi::OverlayKind::Rect; it.color = abi::OverlayColor::Info;
    const double c = std::cos(dPhi), s = std::sin(dPhi);
    // 20260905 ZJH 矩形四角（列=x 行=y）：长轴沿 phi，短轴垂直
    const double ax = dLen1 * c, ay = -dLen1 * s, bx = dLen2 * s, by = dLen2 * c;
    it.pts = {QPointF(dCol - ax - bx, dRow - ay - by), QPointF(dCol + ax - bx, dRow + ay - by), QPointF(dCol + ax + bx, dRow + ay + by), QPointF(dCol - ax + bx, dRow - ay + by)};
    return it;
}
// 20260905 ZJH 出图预检：ROI 被基准系推出图外是正常业务情形（零件缺失、来料偏位、定位到别处），
// 判业务 NG 而不是让 HALCON 抛异常记 Failed——现场看错误码看不懂，运行画面会画成故障色而非 NG 色，notOk 统计也串味。
// 判据只有一条「中心是否出图」，这就够了：矩形与圆都必然包含自己的中心，所以「中心在图内」已经蕴含
// 「ROI 与图必有交集」。既有 CaliperTool.cpp 在中心检查之后还算了一遍四角包围盒与 [0,H)×[0,W) 的相交，
// 并注释说它「盖住框整个飞走」——那段是死代码：中心检查放行后 dRow∈[0,H)，于是
// dR2 = dRow+|ay|+|by| ≥ 0 恒真、dR1 = dRow−|ay|−|by| < H 恒真，列同理，四个比较全假。
// 「框整个飞走但中心还在图内」这种情形不存在，不要把那段抄过来
bool centerOutsideImage(double dRow, double dCol, double dWidth, double dHeight) {
    return dRow < 0.0 || dRow >= dHeight || dCol < 0.0 || dCol >= dWidth;
}
// 20260905 ZJH 只有 rect2 一种形状，不需要 C4 的三形状归一：中心过基准系、方向角加基准系旋转
struct PlacedLine { double dRow = 0, dCol = 0, dPhi = 0, dLen1 = 0, dLen2 = 0; };
PlacedLine placeLine(const Rect2Roi& roi, const HalconCpp::HHomMat2D& hoBase) {
    PlacedLine p;
    // 20260909 ZJH T2 P1：ROI 中心过基准系统一走**像素口径**（abi::transformBasePoint），与形状匹配叠加轮廓
    // 用的 AffineTransContourXld 同口径；旧代码这里用 AffineTransPoint2d，基准系一带旋转就差整 1 px。
    // 口径判定与 HALCON 两个重载的形态说明见 abi/BaseTransform.h 与 src/tests/TestBaseTransform.cpp
    const abi::BasePoint ptBase = abi::transformBasePoint(hoBase, roi.dRow, roi.dCol);
    p.dRow = ptBase.dRow;
    p.dCol = ptBase.dCol;
    p.dPhi = roi.dPhi + abi::rotationOfBase(hoBase);
    // 20260912 ZJH A1-T4：半长要跟着基准系的**尺度**走。原注释「刚体变换无缩放，半长不变」这个前提
    // 只对纯刚体基准系成立——形状匹配 scaleMode=iso/aniso 时发出的 hom_mat_2d 里就带尺度，零件大了一圈
    // 而搜索带还是原来那么宽，线可能整段落到带外，现场看到的是「定位对着却拟合不出直线」。
    // 中心一直是对的（transformBasePoint 套的是整个矩阵、含尺度），漏的只有尺寸这一半。
    // 入参用 roi.dPhi（参考图坐标里的方向角），不是上一行已经加过基准系旋转的 p.dPhi
    const abi::BaseLengthScale scBase = abi::lengthScaleOfBase(hoBase, roi.dPhi);
    p.dLen1 = roi.dLen1 * scBase.dAlongLen1; p.dLen2 = roi.dLen2 * scBase.dAlongLen2;
    return p;
}
// 20260905 ZJH 无向直线的角差：先取模 180 落进 [0,180)，再折到 [0,90]——
// 一条线与它反向是同一条线，所以 179° 与 1° 的差是 2° 而不是 178°。
// NaN 原样传播：拟合失败时 dPhiDeg 是 NaN，角差也是 NaN，比较为 false，自然判不合格
double angularDiffDeg(double dA, double dB) {
    double d = std::fmod(std::abs(dA - dB), 180.0);
    return d > 90.0 ? 180.0 - d : d;
}
}
QVector<abi::FieldDesc> FitLineTool::outputFields() const {
    return {field("row1", "起点行", QMetaType::Double, "px"), field("col1", "起点列", QMetaType::Double, "px"),
            field("row2", "终点行", QMetaType::Double, "px"), field("col2", "终点列", QMetaType::Double, "px"),
            field("phi", "角度", QMetaType::Double, "deg"), field("length", "长度", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus FitLineTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("row1"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("col1"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("row2"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("col2"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("phi"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("length"), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QStringLiteral("没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nW = img.Width(), nH = img.Height();
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();
            m_model.SetMetrologyModelImageSize(nW, nH);
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;
        } else {
            m_model.ClearMetrologyObject("all");   // 20260905 ZJH 线的位置随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const PlacedLine p = placeLine(m_params.roi(), ctx.hoBase);
        // 20260905 ZJH 与 rectOverlay 同一套几何（列=x 行=y、长轴沿 phi）：
        // 保证「拟合用的线段」与「画出来的框」是同一个东西，现场看到的框就是实际扫描的范围
        const double dCos = std::cos(p.dPhi), dSin = std::sin(p.dPhi);
        const double dAx = p.dLen1 * dCos, dAy = -p.dLen1 * dSin;
        const double dRowBegin = p.dRow - dAy, dColBegin = p.dCol - dAx;
        const double dRowEnd   = p.dRow + dAy, dColEnd   = p.dCol + dAx;
        // 20260905 ZJH 出图预检：与卡尺同口径，框飞出图判业务 NG 而不是撞 HALCON 异常
        const double dWidth = static_cast<double>(nW), dHeight = static_cast<double>(nH);
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov{rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2)};
        double dR1 = dNaN, dC1 = dNaN, dR2 = dNaN, dC2 = dNaN, dPhiDeg = dNaN, dLength = dNaN;
        if (!bOutside) {
            // 20260905 ZJH HALCON 偏差（HTuple.h 确认）：HTuple 没有三个 const char* 的构造重载，
            // 逐个 Append 拼，与找圆同手法
            // 20260910 ZJH T2 P1 Task4 追加 distance_threshold/rand_seed 两对：已用 26.05 官方文档
            // add_metrology_object_line_measure.html 的 GenParamName「List of values」核实过，这两个键在表内；
            // measure_sigma 不在表内——它是下面的 MeasureSigma 位置参数，不走 GenParam（塞进 GenParam 会被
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
            m_model.ApplyMetrologyModel(img);
            const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");
            if (htResult.Length() >= 4) {
                dR1 = htResult[0].D(); dC1 = htResult[1].D(); dR2 = htResult[2].D(); dC2 = htResult[3].D();
                // 20260905 ZJH 行向下为正，所以行差取负号再 atan2，与 rectOverlay 的 phi 约定一致；
                // 归一到 [-90,90]：一条直线的方向与它反向是同一条线，180° 翻转不该让判定窗口失效
                constexpr double kRadToDeg = 57.295779513082320876798154814105;   // 180/π，MSVC 默认不给 M_PI，不要 include <math.h> 靠它
                dPhiDeg = std::atan2(-(dR2 - dR1), dC2 - dC1) * kRadToDeg;
                if (dPhiDeg > 90.0)  dPhiDeg -= 180.0;
                if (dPhiDeg < -90.0) dPhiDeg += 180.0;
                dLength = std::hypot(dR2 - dR1, dC2 - dC1);
                abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline;
                seg.pts = {QPointF(dC1, dR1), QPointF(dC2, dR2)};
                ov.push_back(seg);                                   // 颜色在判定算出后再定，见下
                // 20260905 ZJH 量测点折线（青）：现场看得出哪一段没量到，照找圆 FindCircleTool.cpp:67-71
                HalconCpp::HTuple htMRow, htMCol;
                m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);
                abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
                // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
                // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
                // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
                // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
                // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档标 real 的出参也可能把恰好整数的值存成 int）。
                // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
                // reserve 这一半没有这个前提，是纯收益，予以保留
                const Hlong nPts = htMRow.Length();
                pts.pts.reserve(static_cast<int>(nPts));
                for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
                if (pts.pts.size() >= 2) ov.push_back(pts);
            } else {
                ctx.strError = QStringLiteral("直线拟合失败（minScore=%1）").arg(m_params.minScore());
            }
        }
        // 20260905 ZJH 评审修复轮 1（Important）：不能用 abi::CheckItem::inRange(dPhiDeg, angleMin, angleMax) 判角度——
        // inRange 是纯线性区间比较（在 abi 里，不可改），phi 却是循环量（无向直线模 180° 同一条），
        // 归一到 [-90,90] 后线性窗口在环绕点（±90°）必然留盲区：90.3° 折成 -89.7°，[85,95] 这种窗口会把
        // 物理上几乎垂直的边挡在外面。换成「参考角+容差」原语：先算与参考角的模 180° 角差（angularDiffDeg，
        // 定义见上），再跟容差比，环绕点天然连续，不存在盲区
        const double dDiff = angularDiffDeg(dPhiDeg, m_params.angleRef());
        const bool bOk = !std::isnan(dDiff) && (m_params.angleTol() >= 1e9 || dDiff <= m_params.angleTol());
        // 20260905 ZJH 拟合线段的颜色要等判定出来才知道：上面先 push 了 Info 色，这里回填
        for (abi::OverlayItem& it : ov) if (it.kind == abi::OverlayKind::Polyline && it.pts.size() == 2) it.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        table.setScalar(ctx.strNode, QStringLiteral("row1"), {dR1});
        table.setScalar(ctx.strNode, QStringLiteral("col1"), {dC1});
        table.setScalar(ctx.strNode, QStringLiteral("row2"), {dR2});
        table.setScalar(ctx.strNode, QStringLiteral("col2"), {dC2});
        table.setScalar(ctx.strNode, QStringLiteral("phi"), {dPhiDeg});
        table.setScalar(ctx.strNode, QStringLiteral("length"), {dLength});
        abi::CheckItem item;
        item.strName = QStringLiteral("角度"); item.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("phi"));
        // 20260905 ZJH item.dValue 填角差（偏离参考角多少度），不是绝对角度 dPhiDeg 本身——
        // 现场看到「偏离参考角 X 度」比看绝对角度更直接，dMin=0（角差非负）、dMax=容差
        item.dValue = dDiff; item.dMin = 0.0; item.dMax = m_params.angleTol(); item.strUnit = QStringLiteral("deg"); item.bOk = bOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({item}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        m_bModelReady = false;   // 20260905 ZJH 模型状态不明就重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}
}
