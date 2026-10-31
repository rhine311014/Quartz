#include "FindRectTool.h"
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
constexpr double kRadToDeg = 180.0 / kPi;       // 20261031 ZJH 弧度转度的系数：输出角度按度
}   // namespace

// 20261031 ZJH 声明本节点的输出字段：界面绑定、下游引用与字段体检都按这张表
QVector<abi::FieldDesc> FindRectTool::outputFields() const {
    // 20261031 ZJH 中心、角度、两条边长，加通用的通过 / 检查项 / 叠加
    return {field("row", "中心行", QMetaType::Double, "px"), field("col", "中心列", QMetaType::Double, "px"),
            field("angle", "角度", QMetaType::Double, "deg"),
            // 20260913 ZJH 「边长1/2」而不是「宽/高」：宽高在图上没有固定含义（零件一转就互换），
            // 而 1/2 是绑在 ROI 的角度方向上的，零件转过来时仍然对应同一条边
            field("length1", "边长1", QMetaType::Double, "px"), field("length2", "边长2", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 跑一轮：清输出，期望矩形过基准，metrology 量边拟合，判两条边长与角度，出叠加
abi::ToolStatus FindRectTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本轮结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 五个读数先写 NaN，表示本轮还没量到
    for (const char* szKey : {"row", "col", "angle", "length1", "length2"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261031 ZJH 上游没有这张输入图（节点名写错或上游没出图）：按输入错误返回
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 错误文案点名缺的是哪个上游图
        ctx.strError = QCoreApplication::translate("FindRectTool", "没有输入图：%1").arg(m_params.imageFrom());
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
            m_model.ClearMetrologyObject("all");  // 20261031 ZJH 位姿随基准每轮不同，清掉旧对象重加
        }
        const RectRoi roi = m_params.roi();       // 20261031 ZJH 参考坐标系里的期望矩形
        // ROI 过基准系：中心走像素口径、角度加基准旋转、半边长按两个方向各自的尺度缩放
        //（与八个带 ROI 的算子同一套约定，口径判定见 abi/BaseTransform.h）
        const abi::BasePoint ptBase = abi::transformBasePoint(ctx.hoBase, roi.dRow, roi.dCol);
        const double dPhiExpected = roi.dPhi + abi::rotationOfBase(ctx.hoBase);  // 20261031 ZJH 方向角叠上基准旋转
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, roi.dPhi);  // 20261031 ZJH 沿方向角、垂直方向两个方向各自的基准尺度
        const double dHalf1 = roi.dLen1 * sc.dAlongLen1;  // 20261031 ZJH 沿方向角的半边长乘对应尺度
        const double dHalf2 = roi.dLen2 * sc.dAlongLen2;  // 20261031 ZJH 垂直方向的半边长乘对应尺度
        // 20261031 ZJH 中心被基准推出图外：零件缺失或来料偏位，按业务 NG 处理
        if (centerOutsideImage(ptBase.dRow, ptBase.dCol, static_cast<double>(nW), static_cast<double>(nH))) {
            // 20261031 ZJH 文案报出被推出去的中心坐标
            ctx.strError = QCoreApplication::translate("FindRectTool", "期望矩形中心 (%1, %2) 被基准推出图外")
                               .arg(ptBase.dRow, 0, 'f', 1).arg(ptBase.dCol, 0, 'f', 1);
            return abi::ToolStatus::Ok;   // 业务 NG，不是设备故障
        }
        // GenParam 名单与找圆/找椭圆一致（已核实 add_metrology_object_rectangle2_measure 的
        // GenParamName「List of values」表含这六个键）；measure_sigma 是位置参数、不在表内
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
        // 20261031 ZJH 按过完基准的位姿加一个矩形测量对象，返回它在模型里的序号
        const Hlong nIndex = m_model.AddMetrologyObjectRectangle2Measure(
            ptBase.dRow, ptBase.dCol, dPhiExpected, dHalf1, dHalf2,
            m_params.measureLength1(), m_params.measureLength2(), m_params.sigma(), m_params.threshold(),
            htNames, htValues);
        m_model.ApplyMetrologyModel(img);  // 20261031 ZJH 在当前图上量边并拟合
        // 20261031 ZJH 取拟合结果：中心行、中心列、方向角、两个半边长，拟合不出时为空
        const HalconCpp::HTuple htResult = m_model.GetMetrologyObjectResult(nIndex, "all", "result_type", "all_param");

        QVector<abi::OverlayItem> ov;      // 20261031 ZJH 叠加图元
        // 20261031 ZJH 拟合读数先置 NaN，拟合不出时就留着
        double dFitRow = dNaN, dFitCol = dNaN, dFitPhi = dNaN, dLen1 = dNaN, dLen2 = dNaN;
        // 20261031 ZJH 拟合成功：结果至少有一组五个数
        if (htResult.Length() >= 5) {
            // 20261031 ZJH 取中心行、中心列与方向角（弧度）
            dFitRow = htResult[0].D(); dFitCol = htResult[1].D(); dFitPhi = htResult[2].D();
            dLen1 = htResult[3].D();   dLen2 = htResult[4].D();  // 20261031 ZJH 取两个半边长
        } else {  // 20261031 ZJH 拟合不出：只写原因，读数留 NaN
            // 20261031 ZJH 原因点名分数下限，并提示两种常见成因
            ctx.strError = QCoreApplication::translate("FindRectTool", "矩形拟合失败（minScore=%1）：点数不足或期望矩形离真实边太远").arg(m_params.minScore());
        }
        // 角度口径与拟合直线同源：HALCON 的 Phi 所指方向是 (−sinφ, cosφ)，而本项目的角度定义
        // 是 atan2(−Δrow, Δcol)，代进去正好还原成 φ，所以只换单位、不取负。
        // 归一到 [−90, 90]：φ 与 φ+180 是**同一个矩形**，不归一的话同一个零件会时而报 5°、时而报 185°
        double dAngleDeg = dNaN;
        // 20261031 ZJH 拟合出了角度才换算
        if (!std::isnan(dFitPhi)) {
            dAngleDeg = dFitPhi * kRadToDeg;  // 20261031 ZJH 弧度换成度
            if (dAngleDeg > 90.0)  dAngleDeg -= 180.0;  // 20261031 ZJH 超过 +90 度：翻到相差 180 度的等价角
            if (dAngleDeg < -90.0) dAngleDeg += 180.0;  // 20261031 ZJH 低于 −90 度：同样翻到等价角
        }
        // 输出的是**整条边长**（2×半边长）而不是半边长：现场图纸上标的是边长，
        // 让用户在判定里填半边长等于逼他每次心算除以 2
        const double dEdge1 = std::isnan(dLen1) ? dNaN : dLen1 * 2.0;
        const double dEdge2 = std::isnan(dLen2) ? dNaN : dLen2 * 2.0;  // 20261031 ZJH 边长2 同样换成整条边长

        // 20261031 ZJH 边长1 在上下限内（NaN 判不过）
        const bool bW = abi::CheckItem::inRange(dEdge1, m_params.widthMin(), m_params.widthMax());
        // 20261031 ZJH 边长2 在上下限内
        const bool bH = abi::CheckItem::inRange(dEdge2, m_params.heightMin(), m_params.heightMax());
        // 20260913 ZJH 角度判定走「参考角 + 容差」，参考角就是期望 ROI 自身的角度。
        // 不能用 inRange：角度是循环量，线性窗口在 ±90° 环绕点必然留盲区（裁定见 ToolHelpers.h）
        const double dRefDeg = dPhiExpected * kRadToDeg;
        const double dDiff = angularDiffDeg(dAngleDeg, dRefDeg);  // 20261031 ZJH 量到的角与参考角的无向角差（度）
        // 20261031 ZJH 角差算得出，且容差为不限或角差不超过容差，才算角度合格
        const bool bA = !std::isnan(dDiff) && (m_params.angleTol() >= 1e9 || dDiff <= m_params.angleTol());
        const bool bOk = bW && bH && bA;  // 20261031 ZJH 三项都过才算通过

        // 20261031 ZJH 拟合出了矩形才画叠加
        if (!std::isnan(dLen1)) {
            ov.push_back(rectOverlay(dFitRow, dFitCol, dFitPhi, dLen1, dLen2));  // 20261031 ZJH 拟合出的矩形四角框
            ov.back().color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;  // 20261031 ZJH 按整体判定取色
            // 量测到的边缘点连成折线（青）：现场看得出哪一条边没量到
            HalconCpp::HTuple htMRow, htMCol;
            m_model.GetMetrologyObjectMeasures(nIndex, "all", &htMRow, &htMCol);    // 20261031 ZJH 取各扇区实测到的边点
            // 20261031 ZJH 实测边点用信息色折线画
            abi::OverlayItem pts; pts.kind = abi::OverlayKind::Polyline; pts.color = abi::OverlayColor::Info;
            const Hlong nPts = htMRow.Length();  // 20261031 ZJH 实测边点个数
            // 只 reserve、不改取值方式（A3-T3 的定稿，理由见找圆的同段注释）
            pts.pts.reserve(static_cast<int>(nPts));
            // 20261031 ZJH 逐点转成叠加坐标（列为 x、行为 y）
            for (Hlong i = 0; i < nPts; ++i) pts.pts.push_back(QPointF(htMCol[i].D(), htMRow[i].D()));
            if (pts.pts.size() >= 2) ov.push_back(pts);  // 20261031 ZJH 至少两个点才连得成线
        }

        table.setScalar(ctx.strNode, QStringLiteral("row"), {dFitRow});  // 20261031 ZJH 中心行
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dFitCol});  // 20261031 ZJH 中心列
        table.setScalar(ctx.strNode, QStringLiteral("angle"), {dAngleDeg});  // 20261031 ZJH 角度（度，已归一）
        table.setScalar(ctx.strNode, QStringLiteral("length1"), {dEdge1});   // 20261031 ZJH 边长1（整条边长）
        table.setScalar(ctx.strNode, QStringLiteral("length2"), {dEdge2});   // 20261031 ZJH 边长2（整条边长）

        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项：两条边长与角度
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
        // 20261031 ZJH 边长1 一条（px）
        addItem(QStringLiteral("边长1"), "length1", dEdge1, m_params.widthMin(), m_params.widthMax(), "px", bW);
        // 20261031 ZJH 边长2 一条（px）
        addItem(QStringLiteral("边长2"), "length2", dEdge2, m_params.heightMin(), m_params.heightMax(), "px", bH);
        // 与拟合直线同款：检查项填的是**角差**（偏离参考角多少度），不是绝对角度——
        // 现场看「偏了 X 度」比看绝对角度直接得多，下限恒 0（角差非负）、上限是容差
        addItem(QStringLiteral("角度"), "angle", dDiff, 0.0, m_params.angleTol(), "deg", bA);
        // 20261031 ZJH 检查项转成列表写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        return abi::ToolStatus::Ok;          // 20261031 ZJH 拟合不出也是业务结果，照常返回 Ok
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常：转成失败状态
        m_bModelReady = false;               // 20261031 ZJH 模型状态不明，下一轮重建
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 算子异常按失败返回
    }
}

}   // namespace quartz::tools
