#include "ScratchLinesTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>
#include "ToolHelpers.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
using PlacedRoi = PlacedShape;  // 20261031 ZJH 本文件沿用的旧名
// 20261031 ZJH 区域过基准系，转给公共的三形状实现
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }
}

// 20261031 ZJH 输出字段声明：四个汇总读数、四个逐条列表（同轴 scratch），加上通过、检查项、叠加三个保留字段
QVector<abi::FieldDesc> ScratchLinesTool::outputFields() const {
    // 20261031 ZJH 条数与最长，其后依次是总长、最宽、各条长度、平均宽、中心行列
    return {field("count", "条数", QMetaType::Double), field("maxLength", "最长", QMetaType::Double, "px"),
            field("totalLength", "总长", QMetaType::Double, "px"), field("maxWidth", "最宽", QMetaType::Double, "px"),
            listField("lengths", "各条长度", QMetaType::Double, "px", "scratch"), listField("widths", "各条平均宽", QMetaType::Double, "px", "scratch"),
            listField("rows", "各条中心行", QMetaType::Double, "", "scratch"), listField("cols", "各条中心列", QMetaType::Double, "", "scratch"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧执行：区域内提脊线、按长度筛、量长度与线宽，判条数、最长、总长、最宽
abi::ToolStatus ScratchLinesTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「量不出来」的占位值
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 判定先写不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项先清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加先清空
    // 20261031 ZJH 四个汇总读数先写 NaN
    for (const char* szKey : {"count", "maxLength", "totalLength", "maxWidth"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261031 ZJH 四个逐条列表先清空
    for (const char* szKey : {"lengths", "widths", "rows", "cols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    if (!table.hasImage(m_params.imageFrom())) {  // 20261031 ZJH 上游图不在表里：接线错误
        // 20261031 ZJH 报出缺的是哪张图
        ctx.strError = QCoreApplication::translate("ScratchLinesTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;         // 20261031 ZJH 输入缺失按 BadInput 报
    }
    try {  // 20261031 ZJH HALCON 异常统一在末尾接住
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游图
        // 20261031 ZJH 图幅，出图预检与求交用
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);         // 20261031 ZJH 区域过基准系
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);  // 20261031 ZJH 区域中心是否被推出图外
        QVector<abi::OverlayItem> ov;  // 20261031 ZJH 叠加列表，第一个元素是区域框
        // 20261031 ZJH 圆形区域：画圆形叠加（信息色）
        if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
        else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));  // 20261031 ZJH 矩形或旋转矩形：画四角叠加
        // 20260916 ZJH 与斑点同一套 NaN 语义：这是**缺陷类**节点，「一条都没有」是有意义的读数，
        // count/totalLength 扫了就是 0 不是 NaN；maxLength/maxWidth 没有对象可取时留 NaN 但**判合格**
        double dCount = dNaN, dMaxLen = dNaN, dTotalLen = dNaN, dMaxWidth = dNaN;
        QVariantList lstLen, lstWidth, lstRow, lstCol;  // 20261031 ZJH 各条的长度、平均宽、中心行、中心列
        bool bTimedOut = false;   // 20260929 ZJH lines_gauss 超了单帧上限：这一帧没扫完
        if (!bOutside) {          // 20261031 ZJH 区域中心在图内才提线
            HalconCpp::HRegion hoFull; hoFull.GenRectangle1(0.0, 0.0, dHeight - 1.0, dWidth - 1.0);  // 20261031 ZJH 整幅矩形
            const HalconCpp::HRegion reg = roiRegion(p).Intersection(hoFull);                        // 20261031 ZJH 区域与图幅求交
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);  // 20261031 ZJH 只在区域内提线
            // 20260929 ZJH 讲义精读 P2：给 lines_gauss 套单帧上限（守卫出作用域即清，不漏给同线程的别的节点）。
            // 超时抛 #9400、结果全丢：只接这一个码，按「没扫完」往下走；别的错照旧冒到外层判 Failed
            HalconCpp::HXLDCont hoLines;
            hoLines.GenEmptyObj();   // 超时时留**零个对象**（默认构造是未初始化句柄，CountObj 会抛）
            try {                    // 20261031 ZJH 这一层只接超时码
                const ScopedOperatorTimeout guard("lines_gauss", m_params.timeoutMs());  // 20261031 ZJH 守卫：给提线设单帧上限，出作用域即清
                // lines_gauss：ExtractWidth/CompleteJunctions 是字符串 'true'/'false'，不是 bool（HImage.h:2477 确认）
                hoLines = roiImg.LinesGauss(
                    m_params.sigma(), m_params.lowThresh(), m_params.highThresh(),
                    HalconCpp::HString(m_params.lightDark().toUtf8().constData()),
                    HalconCpp::HString(m_params.extractWidth() ? "true" : "false"),
                    HalconCpp::HString(m_params.lineModel().toUtf8().constData()),
                    HalconCpp::HString(m_params.completeJunctions() ? "true" : "false"));
            } catch (HalconCpp::HException& e) {  // 20261031 ZJH 提线抛了异常
                if (e.ErrorCode() != kErrOperatorTimeout) throw;  // 20261031 ZJH 不是超时就交给外层判 Failed
                bTimedOut = true;  // 20261031 ZJH 记下没扫完，按零个对象往下走
            }
            // 按长度筛：纹理自身的短脊线全靠 minLength 滤掉。select_contours_xld 的 Min2/Max2 对 contour_length 没有意义，传 -0.5/0.5
            const HalconCpp::HXLDCont hoSel = hoLines.SelectContoursXld(HalconCpp::HString("contour_length"),
                                                                        m_params.minLength(), m_params.maxLength(), -0.5, 0.5);
            const Hlong nLines = hoSel.CountObj();  // 20261031 ZJH 筛下来的条数
            dCount = static_cast<double>(nLines);   // 20261031 ZJH 条数
            dTotalLen = 0.0;                        // 20261031 ZJH 扫了就从 0 起累加
            for (Hlong i = 0; i < nLines; ++i) {    // 20261031 ZJH 逐条量
                const HalconCpp::HXLDCont one = hoSel.SelectObj(i + 1);  // 20261031 ZJH 第 i 条（HALCON 下标从 1 起）
                const double dLen = one.LengthXld()[0].D();              // 20261031 ZJH 这条线的长度
                dTotalLen += dLen;                  // 20261031 ZJH 累加总长
                if (std::isnan(dMaxLen) || dLen > dMaxLen) dMaxLen = dLen;  // 20261031 ZJH 记最长
                lstLen.push_back(dLen);             // 20261031 ZJH 记下这条的长度
                HalconCpp::HTuple htR, htC;         // 20261031 ZJH 线上各点的行列
                one.GetContourXld(&htR, &htC);      // 20261031 ZJH 取出这条线的点
                const Hlong nPts = htR.Length();    // 20261031 ZJH 点数
                double dRowSum = 0.0, dColSum = 0.0;  // 20261031 ZJH 行列坐标之和
                for (Hlong j = 0; j < nPts; ++j) { dRowSum += htR[j].D(); dColSum += htC[j].D(); }  // 20261031 ZJH 累加各点坐标
                lstRow.push_back(nPts > 0 ? dRowSum / nPts : dNaN);  // 20261031 ZJH 中心行 = 各点行坐标的均值
                lstCol.push_back(nPts > 0 ? dColSum / nPts : dNaN);  // 20261031 ZJH 中心列 = 各点列坐标的均值
                // 线宽：lines_gauss 在 ExtractWidth='true' 时给每个点的 width_left / width_right（到左右边的距离），
                // 一条线的宽 = 两者之和沿线平均。关着时属性不存在——留 NaN，不猜
                double dW = dNaN;
                if (m_params.extractWidth()) {  // 20261031 ZJH 量线宽开着才读宽度属性
                    try {                       // 20261031 ZJH 读属性出错就当没量到
                        // 20261031 ZJH 各点到左边的距离
                        const HalconCpp::HTuple htL = one.GetContourAttribXld(HalconCpp::HString("width_left"));
                        // 20261031 ZJH 各点到右边的距离
                        const HalconCpp::HTuple htRw = one.GetContourAttribXld(HalconCpp::HString("width_right"));
                        const Hlong n = std::min(htL.Length(), htRw.Length());  // 20261031 ZJH 两组取短的那个长度
                        // 20261031 ZJH 左右之和沿线平均，就是这条线的宽
                        if (n > 0) { double s = 0.0; for (Hlong j = 0; j < n; ++j) s += htL[j].D() + htRw[j].D(); dW = s / n; }
                    } catch (HalconCpp::HException&) { dW = dNaN; }             // 20261031 ZJH 读不到属性：宽度留 NaN
                }
                lstWidth.push_back(dW);  // 20261031 ZJH 记下这条的平均宽
                if (!std::isnan(dW) && (std::isnan(dMaxWidth) || dW > dMaxWidth)) dMaxWidth = dW;  // 20261031 ZJH 记最宽（NaN 不参与）
                if (static_cast<int>(i) < m_params.maxOverlay()) {  // 20261031 ZJH 只画前「maxOverlay」条
                    abi::OverlayItem line; line.kind = abi::OverlayKind::Polyline;                 // 20261031 ZJH 一条线画成折线
                    line.pts.reserve(static_cast<int>(nPts));       // 20261031 ZJH 预留点数
                    // 20261031 ZJH 逐点搬进叠加（列在前）
                    for (Hlong j = 0; j < nPts; ++j) line.pts.push_back(QPointF(htC[j].D(), htR[j].D()));
                    if (line.pts.size() >= 2) ov.push_back(line);   // 20261031 ZJH 至少两点才画得成线
                }
            }
        }
        // 20260929 ZJH 超时：零个对象会让上面算出「0 条」——那是**合格**读数，不能拿来冒充。
        // 一律改回「没量到」（NaN），条数判定因此不合格；条数项上写明原因
        if (bTimedOut) {
            dCount = dMaxLen = dTotalLen = dMaxWidth = dNaN;  // 20261031 ZJH 四个汇总读数改回 NaN
            lstLen.clear(); lstWidth.clear(); lstRow.clear(); lstCol.clear();  // 20261031 ZJH 逐条列表清空
        }
        const bool bCountOk = abi::CheckItem::inRange(dCount, -1e9, m_params.countMax());  // 20261031 ZJH 条数判上限（NaN 判不过）
        // 20261031 ZJH 最长：为 NaN（没有线或超时）时只要区域在图内就判合格，否则按上限判
        const bool bLenOk = std::isnan(dMaxLen) ? !bOutside : abi::CheckItem::inRange(dMaxLen, -1e9, m_params.lengthMax());
        const bool bTotalOk = abi::CheckItem::inRange(dTotalLen, -1e9, m_params.totalLengthMax());  // 20261031 ZJH 总长判上限
        // 最宽：没有线时 NaN 判合格；有线但没量宽（extractWidth 关）也是 NaN——此时挂了上限就判 NG，参数提示写明了
        const bool bWidthOk = std::isnan(dMaxWidth)
                                  ? (!bOutside && (dCount == 0.0 || abi::CheckItem::unlimited(m_params.widthMax())))
                                  : abi::CheckItem::inRange(dMaxWidth, -1e9, m_params.widthMax());
        const bool bOk = bCountOk && bLenOk && bTotalOk && bWidthOk;  // 20261031 ZJH 四项都过才算通过
        // 叠加色：ROI 框与各条线都按整体判定取色（第一个元素是 ROI）
        for (int i = 1; i < ov.size(); ++i) ov[i].color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});  // 20261031 ZJH 条数
        table.setScalar(ctx.strNode, QStringLiteral("maxLength"), {dMaxLen});  // 20261031 ZJH 最长
        table.setScalar(ctx.strNode, QStringLiteral("totalLength"), {dTotalLen});  // 20261031 ZJH 总长
        table.setScalar(ctx.strNode, QStringLiteral("maxWidth"), {dMaxWidth});     // 20261031 ZJH 最宽
        table.setScalar(ctx.strNode, QStringLiteral("lengths"), lstLen);           // 20261031 ZJH 各条长度
        table.setScalar(ctx.strNode, QStringLiteral("widths"), lstWidth);          // 20261031 ZJH 各条平均宽
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRow);              // 20261031 ZJH 各条中心行
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCol);              // 20261031 ZJH 各条中心列
        // 20261031 ZJH 造一条只判上限的检查项
        auto item = [&](const QString& strName, const QString& strKey, double dVal, double dMax, bool bItemOk) {
            // 20261031 ZJH 显示名与来源字段键
            abi::CheckItem it; it.strName = strName; it.strSource = abi::ResultTable::keyOf(ctx.strNode, strKey);
            it.dValue = dVal; it.dMin = -1e9; it.dMax = dMax; it.bOk = bItemOk; return it;  // 20261031 ZJH 读数、上下限与结论，交回
        };
        // 20261031 ZJH 条数这一项先单独造，超时要补备注
        abi::CheckItem itCount = item(QStringLiteral("条数"), QStringLiteral("count"), dCount, m_params.countMax(), bCountOk);
        // 20260929 ZJH 超时写明原因与实际上限（0 = 自动时也写出生效的毫秒数）
        if (bTimedOut) {
            // 20261031 ZJH 写明超时与实际生效的上限
            itCount.strNote = QCoreApplication::translate("ScratchLinesTool", "提线超时（lines_gauss 超过 %1 ms）没扫完：缩小检测区域、减小 sigma，或调大「单帧提线上限」")
                                  .arg(ScopedOperatorTimeout::effectiveMs(m_params.timeoutMs()));
        }
        // 20261031 ZJH 恒定四行检查项写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({
            itCount,  // 20261031 ZJH 条数（超时时带原因备注）
            item(QStringLiteral("最长划痕"), QStringLiteral("maxLength"), dMaxLen, m_params.lengthMax(), bLenOk),
            item(QStringLiteral("总长度"), QStringLiteral("totalLength"), dTotalLen, m_params.totalLengthMax(), bTotalOk),
            item(QStringLiteral("最宽划痕"), QStringLiteral("maxWidth"), dMaxWidth, m_params.widthMax(), bWidthOk)}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 最终判定
        return abi::ToolStatus::Ok;          // 20261031 ZJH 判完了（含 NG）都算正常运行
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 异常：算法故障
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 故障按 Failed 报
    }
}

}   // namespace quartz::tools
