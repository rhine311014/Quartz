#include "FindEllipseTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/rectOverlay/centerOutsideImage 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <cmath>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {
constexpr double kPi = 3.14159265358979323846;  // 20261031 ZJH 圆周率
constexpr double kRadToDeg = 180.0 / kPi;       // 20261031 ZJH 弧度转度的系数：输出角度按度
}   // namespace

// 20261031 ZJH 声明本节点的输出字段：界面绑定、下游引用与字段体检都按这张表
QVector<abi::FieldDesc> FindEllipseTool::outputFields() const {
    // 20261031 ZJH 中心、长轴角度、两个半轴、圆度比，加通用的通过 / 检查项 / 叠加
    return {field("row", "中心行", QMetaType::Double, "px"), field("col", "中心列", QMetaType::Double, "px"),
            field("angle", "长轴角度", QMetaType::Double, "°"),
            field("radius1", "长半轴", QMetaType::Double, "px"), field("radius2", "短半轴", QMetaType::Double, "px"),
            // 20260913 ZJH 圆度比单独成一个字段而不是让下游自己除：它是本节点的主判据，
            // 要能直接挂进检查项、能被几何运算引用，也要在结果面板上一眼看见
            field("ratio", "圆度比", QMetaType::Double),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 跑一轮：清输出，期望椭圆过基准，metrology 量边拟合，判长短半轴与圆度比，出叠加
abi::ToolStatus FindEllipseTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本轮结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖。不先写的话上一帧的读数
    // 会挂在表里被下游当成本帧的
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 六个读数先写 NaN，表示本轮还没量到
    for (const char* szKey : {"row", "col", "angle", "radius1", "radius2", "ratio"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261031 ZJH 上游没有这张输入图（节点名写错或上游没出图）：按输入错误返回
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 错误文案点名缺的是哪个上游图
        ctx.strError = QCoreApplication::translate("FindEllipseTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入缺失按接线错误报
    }
    try {  // 20261031 ZJH HALCON 调用全包在这里，异常转成失败
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游输入图
        const Hlong nW = img.Width(), nH = img.Height();                  // 20261031 ZJH 当前图幅，用来判模型要不要重建
        // 20261031 ZJH 首次运行、上一轮出过异常或图幅变了：重建测量模型
        if (!m_bModelReady || nW != m_nModelWidth || nH != m_nModelHeight) {
            m_model.CreateMetrologyModel();  // 20261031 ZJH 新建一个空的测量模型
            m_model.SetMetrologyModelImageSize(nW, nH);                   // 20261031 ZJH 设定图幅：量测句柄按这个图幅建
            m_nModelWidth = nW; m_nModelHeight = nH; m_bModelReady = true;  // 20261031 ZJH 记下模型对应的图幅，标记已就绪
        } else {  // 20261031 ZJH 图幅没变：沿用模型，只换测量对象
            m_model.ClearMetrologyObject("all");   // 位姿随基准系每轮不同：清掉重加，一个对象的开销可忽略
        }
        const EllipseRoi roi = m_params.roi();     // 20261031 ZJH 参考坐标系里的期望椭圆
        // 20260913 ZJH ROI 过基准系：中心走**像素口径**（abi::transformBasePoint），角度加基准旋转，
        // 两个半轴跟着基准尺度走。与八个带 ROI 的算子同一套约定（口径判定见 abi/BaseTransform.h）。
        // 半轴用 lengthScaleOfBase（沿 phi / 垂直 phi 两个方向各自的倍数）而不是找圆那个 radiusScaleOfBase：
        // 椭圆本来就区分长短轴，各向异性基准下两个方向的缩放本就该不同，正好用得上；
        // 找圆只有一个半径、没法分方向，那里才必须退回 sqrt(|det M|) 的等效半径
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dPhi = roi.dPhi + abi::rotationOfBase(ctx.hoBase);  // 20261031 ZJH 长轴方向角叠上基准旋转
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);  // 20261031 ZJH 沿长轴、沿短轴两个方向各自的基准尺度
        const double dR1Expected = roi.dRadius1 * sc.dAlongLen1;                       // 20261031 ZJH 长半轴乘沿长轴方向的尺度
        const double dR2Expected = roi.dRadius2 * sc.dAlongLen2;                       // 20261031 ZJH 短半轴乘垂直方向的尺度
        // 中心出图是**正常业务情形**（零件缺失、来料偏位），判业务 NG 而不是让 HALCON 抛异常记 Failed
        if (centerOutsideImage(ptBase.dRow, ptBase.dCol, static_cast<double>(nW), static_cast<double>(nH))) {
            // 20261031 ZJH 文案报出被推出去的中心坐标
            ctx.strError = QCoreApplication::translate("FindEllipseTool", "期望椭圆中心 (%1, %2) 被基准推出图外")
                               .arg(ptBase.dRow, 0, 'f', 1).arg(ptBase.dCol, 0, 'f', 1);
            return abi::ToolStatus::Ok;  // 20261031 ZJH 按业务 NG 返回：ok 仍为假，读数留 NaN
        }
        // 20260913 ZJH GenParam 名单与找圆一致（已核实 add_metrology_object_ellipse_measure 的
        // GenParamName「List of values」表含 num_measures / measure_transition / min_score /
        // distance_threshold / rand_seed / measure_interpolation）；measure_sigma 是**位置参数**、
        // 不在这张表内，塞进 GenParam 会被 HALCON 当未知参数名拒绝。
        // HTuple 没有多个 const char* 的构造重载，只能 Append 逐个拼（HTuple.h 确认）
        HalconCpp::HTuple htNames;
        htNames.Append("num_measures");  // 20261031 ZJH 扇区个数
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
        // 20261031 ZJH 按过完基准的位姿加一个椭圆测量对象，返回它在模型里的序号
        const Hlong nIndex = m_model.AddMetrologyObjectEllipseMeasure(
            ptBase.dRow, ptBase.dCol, dPhi, dR1Expected, dR2Expected,
            m_params.measureLength1(), m_params.measureLength2(), m_params.sigma(), m_params.threshold(),
            htNames, htValues);
        m_model.ApplyMetrologyModel(img);  // 20261031 ZJH 在当前图上量边并拟合
        // 20261031 ZJH 取拟合结果：中心行、中心列、长轴角、长半轴、短半轴，拟合不出时为空
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");

        QVector<abi::OverlayItem> ov;      // 20261031 ZJH 叠加图元
        // 20261031 ZJH 拟合读数先置 NaN，拟合不出时就留着
        double dFitRow = dNaN, dFitCol = dNaN, dFitPhi = dNaN, dR1 = dNaN, dR2 = dNaN, dRatio = dNaN;
        // 20261031 ZJH 拟合成功：结果至少有一组五个数
        if (htResult.Length() >= 5) {
            // 20261031 ZJH 取中心行、中心列与长轴角（弧度）
            dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dFitPhi = htResult[2].D();
            dR1 = htResult[3].D();     dR2 = htResult[4].D();  // 20261031 ZJH 取长半轴、短半轴
            // 圆度比恒在 (0, 1]：HALCON 约定 Radius1 ≥ Radius2，参数层也拦住了填反的情形
            if (dR1 > 0.0) dRatio = dR2 / dR1;
        } else {  // 20261031 ZJH 拟合不出：只写原因，读数留 NaN
            // 20261031 ZJH 原因点名分数下限，并提示两种常见成因
            ctx.strError = QCoreApplication::translate("FindEllipseTool", "椭圆拟合失败（minScore=%1）：点数不足或期望椭圆离真实轮廓太远").arg(m_params.minScore());
        }
        // 角度口径与拟合直线/位置修正同源（行向下为正，逆时针为正）：HALCON 的 Phi 所指的方向是
        // (−sinφ, cosφ)，而本项目的角度定义是 atan2(−Δrow, Δcol)，代进去正好还原成 φ——
        // 所以这里只需把弧度换成度，不需要取负
        const double dAngleDeg = std::isnan(dFitPhi) ? dNaN : dFitPhi * kRadToDeg;

        // 20261031 ZJH 长半轴在上下限内（NaN 判不过）
        const bool bR1Ok = abi::CheckItem::inRange(dR1, m_params.radius1Min(), m_params.radius1Max());
        // 20261031 ZJH 短半轴在上下限内
        const bool bR2Ok = abi::CheckItem::inRange(dR2, m_params.radius2Min(), m_params.radius2Max());
        // 20261031 ZJH 圆度比在上下限内
        const bool bRatioOk = abi::CheckItem::inRange(dRatio, m_params.ratioMin(), m_params.ratioMax());
        const bool bOk = bR1Ok && bR2Ok && bRatioOk;  // 20261031 ZJH 三项都过才算通过

        // 20261031 ZJH 拟合出了椭圆才画叠加
        if (!std::isnan(dR1)) {
            // 20260913 ZJH OverlayKind 没有 Ellipse 这一档（叠加是「算子只说几何、界面只管画」的窄接口，
            // 加一档要改 abi 与所有消费方）。折线近似 96 段：一个直径 200 px 的椭圆上，
            // 相邻两点间距约 6.5 px，弦高误差 < 0.06 px，肉眼与截图都看不出折角
            constexpr int kSeg = 96;
            abi::OverlayItem el; el.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 椭圆本身用闭合折线画
            el.color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 按整体判定取色
            el.pts.reserve(kSeg + 1);  // 20261031 ZJH 96 段要 97 个点（首尾重合以闭合）
            const double dCos = std::cos(dFitPhi), dSin = std::sin(dFitPhi);  // 20261031 ZJH 长轴角的余弦、正弦，循环里反复用
            // 20261031 ZJH 按参数角等分取点，含终点以闭合
            for (int k = 0; k <= kSeg; ++k) {
                const double t = 2.0 * kPi * (static_cast<double>(k) / kSeg);  // 20261031 ZJH 第 k 个点的参数角
                const double u = dR1 * std::cos(t), w = dR2 * std::sin(t);   // 椭圆自身坐标系
                // 转回图坐标：长轴方向 (−sinφ, cosφ)、短轴方向 (cosφ, sinφ)（两者正交，与 rect2 同一套约定）
                el.pts.push_back(QPointF(dFitCol + u * dCos + w * dSin, dFitRow - u * dSin + w * dCos));
            }
            ov.push_back(el);  // 20261031 ZJH 收进椭圆轮廓
            // 量测到的边缘点连成折线（青）：现场看得出哪一段没量到
            HalconCpp::HTuple htMRow, htMCol;
            m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);  // 20261031 ZJH 取各扇区实测到的边点
            // 20261031 ZJH 实测边点用信息色折线画
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            const Hlong nPts = htMRow.Length();  // 20261031 ZJH 实测边点个数
            // 只 reserve、不改取值方式：HTuple::DArr()/LArr() 要求整个元组是单一元素类型的连续数组，
            // 而 HALCON 出参不保证同型，用它会当场抛 #2「Illegal operation on tuple」（A3-T3 的定稿）
            pts.pts.reserve(static_cast<int>(nPts));
            // 20261031 ZJH 逐点转成叠加坐标（列为 x、行为 y）
            for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);  // 20261031 ZJH 至少两个点才连得成线
        }

        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});  // 20261031 ZJH 中心行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});  // 20261031 ZJH 中心列
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngleDeg});  // 20261031 ZJH 长轴角度（度）
        table.setScalar(ctx.strNode, QStringLiteral("radius1"), {dR1});      // 20261031 ZJH 长半轴
        table.setScalar(ctx.strNode, QStringLiteral("radius2"), {dR2});      // 20261031 ZJH 短半轴
        table.setScalar(ctx.strNode, QStringLiteral("ratio"), {dRatio});     // 20261031 ZJH 圆度比

        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项：长半轴、短半轴、圆度比三条
        // 20261031 ZJH 拼一条检查项：显示名、来源字段、实测值、上下限、单位、是否合格
        auto addItem = [&](const QString& strName, const char* szField, double dValue,
                           double dLo, double dHi, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;          // 20261031 ZJH 新的一条检查项
            it.strName = strName;       // 20261031 ZJH 显示名
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));  // 20261031 ZJH 来源写成「节点.字段」
            it.dValue = dValue; it.dMin = dLo; it.dMax = dHi;  // 20261031 ZJH 实测值与上下限
            it.strUnit = QString::fromUtf8(szUnit);   /* 20260930 ZJH P6g 前置修复：按 UTF-8 转 */ it.bOk = bItemOk;
            items.push_back(it);                      // 20261031 ZJH 收进检查项
        };
        // 20261031 ZJH 长半轴一条（px）
        addItem(QStringLiteral("长半轴"), "radius1", dR1, m_params.radius1Min(), m_params.radius1Max(), "px", bR1Ok);
        // 20261031 ZJH 短半轴一条（px）
        addItem(QStringLiteral("短半轴"), "radius2", dR2, m_params.radius2Min(), m_params.radius2Max(), "px", bR2Ok);
        // 20261031 ZJH 圆度比一条（无单位）
        addItem(QStringLiteral("圆度比"), "ratio", dRatio, m_params.ratioMin(), m_params.ratioMax(), "", bRatioOk);
        // 20261031 ZJH 检查项转成列表写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        return abi::ToolStatus::Ok;   // 拟合不出是业务结果，不是设备故障
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常：转成失败状态
        m_bModelReady = false;   // 模型状态不明就重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 算子异常按失败返回
    }
}

}   // namespace quartz::tools
