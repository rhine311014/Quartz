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
using PlacedRoi = PlacedShape;
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }
}

QVector<abi::FieldDesc> ScratchLinesTool::outputFields() const {
    return {field("count", "条数", QMetaType::Double), field("maxLength", "最长", QMetaType::Double, "px"),
            field("totalLength", "总长", QMetaType::Double, "px"), field("maxWidth", "最宽", QMetaType::Double, "px"),
            listField("lengths", "各条长度", QMetaType::Double, "px", "scratch"), listField("widths", "各条平均宽", QMetaType::Double, "px", "scratch"),
            listField("rows", "各条中心行", QMetaType::Double, "", "scratch"), listField("cols", "各条中心列", QMetaType::Double, "", "scratch"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ScratchLinesTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"count", "maxLength", "totalLength", "maxWidth"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    for (const char* szKey : {"lengths", "widths", "rows", "cols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("ScratchLinesTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
        else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        // 20260916 ZJH 与斑点同一套 NaN 语义：这是**缺陷类**节点，「一条都没有」是有意义的读数，
        // count/totalLength 扫了就是 0 不是 NaN；maxLength/maxWidth 没有对象可取时留 NaN 但**判合格**
        double dCount = dNaN, dMaxLen = dNaN, dTotalLen = dNaN, dMaxWidth = dNaN;
        QVariantList lstLen, lstWidth, lstRow, lstCol;
        bool bTimedOut = false;   // 20260929 ZJH lines_gauss 超了单帧上限：这一帧没扫完
        if (!bOutside) {
            HalconCpp::HRegion hoFull; hoFull.GenRectangle1(0.0, 0.0, dHeight - 1.0, dWidth - 1.0);
            const HalconCpp::HRegion reg = roiRegion(p).Intersection(hoFull);
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
            // 20260929 ZJH 讲义精读 P2：给 lines_gauss 套单帧上限（守卫出作用域即清，不漏给同线程的别的节点）。
            // 超时抛 #9400、结果全丢：只接这一个码，按「没扫完」往下走；别的错照旧冒到外层判 Failed
            HalconCpp::HXLDCont hoLines;
            hoLines.GenEmptyObj();   // 超时时留**零个对象**（默认构造是未初始化句柄，CountObj 会抛）
            try {
                const ScopedOperatorTimeout guard("lines_gauss", m_params.timeoutMs());
                // lines_gauss：ExtractWidth/CompleteJunctions 是字符串 'true'/'false'，不是 bool（HImage.h:2477 确认）
                hoLines = roiImg.LinesGauss(
                    m_params.sigma(), m_params.lowThresh(), m_params.highThresh(),
                    HalconCpp::HString(m_params.lightDark().toUtf8().constData()),
                    HalconCpp::HString(m_params.extractWidth() ? "true" : "false"),
                    HalconCpp::HString(m_params.lineModel().toUtf8().constData()),
                    HalconCpp::HString(m_params.completeJunctions() ? "true" : "false"));
            } catch (HalconCpp::HException& e) {
                if (e.ErrorCode() != kErrOperatorTimeout) throw;
                bTimedOut = true;
            }
            // 按长度筛：纹理自身的短脊线全靠 minLength 滤掉。select_contours_xld 的 Min2/Max2 对 contour_length 没有意义，传 -0.5/0.5
            const HalconCpp::HXLDCont hoSel = hoLines.SelectContoursXld(HalconCpp::HString("contour_length"),
                                                                        m_params.minLength(), m_params.maxLength(), -0.5, 0.5);
            const Hlong nLines = hoSel.CountObj();
            dCount = static_cast<double>(nLines);
            dTotalLen = 0.0;
            for (Hlong i = 0; i < nLines; ++i) {
                const HalconCpp::HXLDCont one = hoSel.SelectObj(i + 1);
                const double dLen = one.LengthXld()[0].D();
                dTotalLen += dLen;
                if (std::isnan(dMaxLen) || dLen > dMaxLen) dMaxLen = dLen;
                lstLen.push_back(dLen);
                HalconCpp::HTuple htR, htC;
                one.GetContourXld(&htR, &htC);
                const Hlong nPts = htR.Length();
                double dRowSum = 0.0, dColSum = 0.0;
                for (Hlong j = 0; j < nPts; ++j) { dRowSum += htR[j].D(); dColSum += htC[j].D(); }
                lstRow.push_back(nPts > 0 ? dRowSum / nPts : dNaN);
                lstCol.push_back(nPts > 0 ? dColSum / nPts : dNaN);
                // 线宽：lines_gauss 在 ExtractWidth='true' 时给每个点的 width_left / width_right（到左右边的距离），
                // 一条线的宽 = 两者之和沿线平均。关着时属性不存在——留 NaN，不猜
                double dW = dNaN;
                if (m_params.extractWidth()) {
                    try {
                        const HalconCpp::HTuple htL = one.GetContourAttribXld(HalconCpp::HString("width_left"));
                        const HalconCpp::HTuple htRw = one.GetContourAttribXld(HalconCpp::HString("width_right"));
                        const Hlong n = std::min(htL.Length(), htRw.Length());
                        if (n > 0) { double s = 0.0; for (Hlong j = 0; j < n; ++j) s += htL[j].D() + htRw[j].D(); dW = s / n; }
                    } catch (HalconCpp::HException&) { dW = dNaN; }
                }
                lstWidth.push_back(dW);
                if (!std::isnan(dW) && (std::isnan(dMaxWidth) || dW > dMaxWidth)) dMaxWidth = dW;
                if (static_cast<int>(i) < m_params.maxOverlay()) {
                    abi::OverlayItem line; line.kind = abi::OverlayKind::Polyline;
                    line.pts.reserve(static_cast<int>(nPts));
                    for (Hlong j = 0; j < nPts; ++j) line.pts.push_back(QPointF(htC[j].D(), htR[j].D()));
                    if (line.pts.size() >= 2) ov.push_back(line);
                }
            }
        }
        // 20260929 ZJH 超时：零个对象会让上面算出「0 条」——那是**合格**读数，不能拿来冒充。
        // 一律改回「没量到」（NaN），条数判定因此不合格；条数项上写明原因
        if (bTimedOut) {
            dCount = dMaxLen = dTotalLen = dMaxWidth = dNaN;
            lstLen.clear(); lstWidth.clear(); lstRow.clear(); lstCol.clear();
        }
        const bool bCountOk = abi::CheckItem::inRange(dCount, -1e9, m_params.countMax());
        const bool bLenOk = std::isnan(dMaxLen) ? !bOutside : abi::CheckItem::inRange(dMaxLen, -1e9, m_params.lengthMax());
        const bool bTotalOk = abi::CheckItem::inRange(dTotalLen, -1e9, m_params.totalLengthMax());
        // 最宽：没有线时 NaN 判合格；有线但没量宽（extractWidth 关）也是 NaN——此时挂了上限就判 NG，参数提示写明了
        const bool bWidthOk = std::isnan(dMaxWidth)
                                  ? (!bOutside && (dCount == 0.0 || abi::CheckItem::unlimited(m_params.widthMax())))
                                  : abi::CheckItem::inRange(dMaxWidth, -1e9, m_params.widthMax());
        const bool bOk = bCountOk && bLenOk && bTotalOk && bWidthOk;
        // 叠加色：ROI 框与各条线都按整体判定取色（第一个元素是 ROI）
        for (int i = 1; i < ov.size(); ++i) ov[i].color = bOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});
        table.setScalar(ctx.strNode, QStringLiteral("maxLength"), {dMaxLen});
        table.setScalar(ctx.strNode, QStringLiteral("totalLength"), {dTotalLen});
        table.setScalar(ctx.strNode, QStringLiteral("maxWidth"), {dMaxWidth});
        table.setScalar(ctx.strNode, QStringLiteral("lengths"), lstLen);
        table.setScalar(ctx.strNode, QStringLiteral("widths"), lstWidth);
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRow);
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCol);
        auto item = [&](const QString& strName, const QString& strKey, double dVal, double dMax, bool bItemOk) {
            abi::CheckItem it; it.strName = strName; it.strSource = abi::ResultTable::keyOf(ctx.strNode, strKey);
            it.dValue = dVal; it.dMin = -1e9; it.dMax = dMax; it.bOk = bItemOk; return it;
        };
        abi::CheckItem itCount = item(QStringLiteral("条数"), QStringLiteral("count"), dCount, m_params.countMax(), bCountOk);
        // 20260929 ZJH 超时写明原因与实际上限（0 = 自动时也写出生效的毫秒数）
        if (bTimedOut) {
            itCount.strNote = QCoreApplication::translate("ScratchLinesTool", "提线超时（lines_gauss 超过 %1 ms）没扫完：缩小检测区域、减小 sigma，或调大「单帧提线上限」")
                                  .arg(ScopedOperatorTimeout::effectiveMs(m_params.timeoutMs()));
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({
            itCount,
            item(QStringLiteral("最长划痕"), QStringLiteral("maxLength"), dMaxLen, m_params.lengthMax(), bLenOk),
            item(QStringLiteral("总长度"), QStringLiteral("totalLength"), dTotalLen, m_params.totalLengthMax(), bTotalOk),
            item(QStringLiteral("最宽划痕"), QStringLiteral("maxWidth"), dMaxWidth, m_params.widthMax(), bWidthOk)}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
