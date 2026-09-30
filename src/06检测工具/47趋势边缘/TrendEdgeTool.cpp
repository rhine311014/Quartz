#include "TrendEdgeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260930 ZJH field / listField / rectOverlay / centerOutsideImage 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH 报错在产生处译（裁定 P6-e）
#include <QMetaType>
#include <QPointF>
#include <QVariantList>
#include <cmath>
#include <limits>
#include <string>

namespace quartz::tools {

namespace {
// 20260930 ZJH 把下标 [nFrom, nTo]（整圈时可能 nFrom > nTo，跨接缝）上量到的边点连成折线；没量到的点处断开
void appendEdgePolylines(const std::vector<CaliperEdge>& vecEdge, int nFrom, int nTo, abi::OverlayColor color, QVector<abi::OverlayItem>* pOv) {
    const int n = static_cast<int>(vecEdge.size());
    if (n == 0) return;
    abi::OverlayItem cur;
    cur.kind = abi::OverlayKind::Polyline;
    cur.color = color;
    const auto flush = [&]() {
        if (cur.pts.size() >= 2) pOv->push_back(cur);
        cur.pts.clear();
    };
    const int nSpan = nFrom <= nTo ? nTo - nFrom + 1 : n - nFrom + nTo + 1;
    for (int j = 0; j < nSpan; ++j) {
        const int i = (nFrom + j) % n;
        const CaliperEdge& e = vecEdge[static_cast<std::size_t>(i)];
        if (std::isnan(e.dPos)) { flush(); continue; }
        cur.pts.push_back(QPointF(e.dCol, e.dRow));
    }
    flush();
}
}   // namespace

QVector<abi::FieldDesc> TrendEdgeTool::outputFields() const {
    // 20260930 ZJH 逐点列表（轴 scan）长度恒等于点数、没量到的留 NaN（不压缩：下游要按下标定位「第几个点出了问题」，同卡尺阵列）；
    // 缺陷段三个列表（轴 defect）同序等长
    return {listField("positions", "各点边位置", QMetaType::Double, "px", "scan"),
            listField("deviations", "各点偏离", QMetaType::Double, "px", "scan"),
            listField("rows", "各点边行", QMetaType::Double, "px", "scan"),
            listField("cols", "各点边列", QMetaType::Double, "px", "scan"),
            field("count", "量到个数", QMetaType::Int),
            field("min", "最小位置", QMetaType::Double, "px"), field("max", "最大位置", QMetaType::Double, "px"),
            field("range", "位置极差", QMetaType::Double, "px"),
            field("deviation", "最大偏离", QMetaType::Double, "px"), field("jump", "最大突变", QMetaType::Double, "px"),
            field("defectCount", "缺陷段数", QMetaType::Int),
            listField("defectStarts", "缺陷起点", QMetaType::Int, "", "defect"),
            listField("defectEnds", "缺陷终点", QMetaType::Int, "", "defect"),
            listField("defectPeaks", "缺陷峰值", QMetaType::Double, "px", "defect"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus TrendEdgeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20260930 ZJH 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖（上一帧的读数不许挂在表里）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"positions", "deviations", "rows", "cols", "defectStarts", "defectEnds", "defectPeaks"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {0});
    for (const char* szKey : {"min", "max", "range", "deviation", "jump"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("TrendEdgeTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nImgW = img.Width(), nImgH = img.Height();
        // ---- 1. 路径（跟着基准走；几何约定见 CaliperPath.h）----
        const CaliperPath path = placeCaliperPath(m_params.path(), ctx.hoBase);
        if (path.bDegenerate) {   // 参数层已拦住两端点重合，走到这里只可能是基准把路径压成了一点
            ctx.strError = QCoreApplication::translate("TrendEdgeTool", "路径经基准变换后退化成一点：基准矩阵可能是奇异的");
            return abi::ToolStatus::Ok;
        }
        const int nCount = static_cast<int>(path.vecPose.size());
        // ---- 2. 句柄缓存 ----
        m_cache.ensure(path, nImgW, nImgH, m_params.interpolation());
        // ---- 3. 逐点单边找位 ----
        const std::string strTransition = m_params.transition().toStdString();
        std::vector<CaliperEdge> vecEdge(static_cast<std::size_t>(nCount));
        std::vector<double> vecPos(static_cast<std::size_t>(nCount), dNaN);
        for (int i = 0; i < nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);
            const CaliperPose& ps = path.vecPose[k];
            // 中心出图的点跳过（HALCON 会抛 #3022；路径一头探出画面是正常业务情形，同卡尺阵列）
            if (centerOutsideImage(ps.dRow, ps.dCol, static_cast<double>(nImgW), static_cast<double>(nImgH))) continue;
            vecEdge[k] = measureSingleEdge(m_cache.vecMeasure[k], img, ps, m_params.sigma(), m_params.threshold(), strTransition, m_params.edgeSelect());
            vecPos[k] = vecEdge[k].dPos;
        }
        // ---- 4. 走势分析（裁定 P8-b / P8-c）----
        const trend::TrendResult res = trend::analyzeTrend(vecPos, path.vecT, !m_params.path().bLine, m_params.fullCircle(),
                                                          m_params.reference(), m_params.deviationTol(), m_params.defectLenMin());
        QVariantList lstPos, lstDev, lstRows, lstCols, lstStarts, lstEnds, lstPeaks;
        for (int i = 0; i < nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);
            lstPos.push_back(vecPos[k]);
            lstDev.push_back(res.vecDev[k]);
            lstRows.push_back(vecEdge[k].dRow);
            lstCols.push_back(vecEdge[k].dCol);
        }
        for (const trend::Defect& d : res.vecDefects) {
            lstStarts.push_back(d.nStart);
            lstEnds.push_back(d.nEnd);
            lstPeaks.push_back(d.dPeak);
        }
        const int nDefects = static_cast<int>(res.vecDefects.size());
        table.setScalar(ctx.strNode, QStringLiteral("positions"), lstPos);
        table.setScalar(ctx.strNode, QStringLiteral("deviations"), lstDev);
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);
        table.setScalar(ctx.strNode, QStringLiteral("count"), {res.nValid});
        table.setScalar(ctx.strNode, QStringLiteral("min"), {res.dMin});
        table.setScalar(ctx.strNode, QStringLiteral("max"), {res.dMax});
        table.setScalar(ctx.strNode, QStringLiteral("range"), {res.dRange});
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {res.dMaxDev});
        table.setScalar(ctx.strNode, QStringLiteral("jump"), {res.dMaxJump});
        table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {nDefects});
        table.setScalar(ctx.strNode, QStringLiteral("defectStarts"), lstStarts);
        table.setScalar(ctx.strNode, QStringLiteral("defectEnds"), lstEnds);
        table.setScalar(ctx.strNode, QStringLiteral("defectPeaks"), lstPeaks);

        // ---- 5. 判定：四条（最大偏离、最大突变、缺陷段数、量到个数）----
        const bool bDevOk = res.nValid > 0 && abi::CheckItem::inRange(res.dMaxDev, -1e9, m_params.deviationMax());
        const bool bJumpOk = abi::CheckItem::inRange(res.dMaxJump, -1e9, m_params.jumpMax());   // 量到不足两个点：NaN 恒不合格
        const bool bDefectOk = res.nValid > 0 && nDefects <= m_params.defectCountMax();
        const bool bCountOk = m_params.countMin() <= 0 || res.nValid >= m_params.countMin();
        const bool bOk = bDevOk && bJumpOk && bDefectOk && bCountOk;
        QVector<abi::CheckItem> items;
        const auto addItem = [&](const QString& strName, const char* szField, double dValue, double dLo, double dHi, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;
            it.strName = strName;   // 检查项名是键：固定中文原文，显示处查表（裁定 P6-d）
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));
            it.dValue = dValue; it.dMin = dLo; it.dMax = dHi;
            it.strUnit = QString::fromUtf8(szUnit); it.bOk = bItemOk;
            items.push_back(it);
        };
        addItem(QStringLiteral("最大偏离"), "deviation", res.dMaxDev, -1e9, m_params.deviationMax(), "px", bDevOk);
        addItem(QStringLiteral("最大突变"), "jump", res.dMaxJump, -1e9, m_params.jumpMax(), "px", bJumpOk);
        addItem(QStringLiteral("缺陷段数"), "defectCount", static_cast<double>(nDefects), -1e9, static_cast<double>(m_params.defectCountMax()), "个", bDefectOk);
        addItem(QStringLiteral("量到个数"), "count", static_cast<double>(res.nValid), m_params.countMin() > 0 ? static_cast<double>(m_params.countMin()) : -1e9, 1e9, "个", bCountOk);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));

        // ---- 6. 叠加：路径、（点不多时）每个量测框、边的走势（合格色）、缺陷段（NG 色）、超限的最大突变（NG 色）----
        QVector<abi::OverlayItem> ov = path.ovPath;
        if (nCount <= m_params.maxOverlay()) {
            for (const CaliperPose& ps : path.vecPose) ov.push_back(rectOverlay(ps.dRow, ps.dCol, ps.dPhi, path.dLen1, path.dLen2));
        }
        appendEdgePolylines(vecEdge, 0, nCount - 1, abi::OverlayColor::Ok, &ov);
        for (const trend::Defect& d : res.vecDefects) appendEdgePolylines(vecEdge, d.nStart, d.nEnd, abi::OverlayColor::Ng, &ov);
        if (!bJumpOk && res.nJumpIndex >= 0) {
            // 最大突变：连到它前一个量到的点（整圈时第一个点的前一个是最后一个）
            int nPrev = res.nJumpIndex;
            for (int j = 1; j < nCount; ++j) {
                const int i = (res.nJumpIndex - j + nCount) % nCount;
                if (!std::isnan(vecEdge[static_cast<std::size_t>(i)].dPos)) { nPrev = i; break; }
            }
            if (nPrev != res.nJumpIndex) {
                const CaliperEdge& a = vecEdge[static_cast<std::size_t>(nPrev)];
                const CaliperEdge& b = vecEdge[static_cast<std::size_t>(res.nJumpIndex)];
                abi::OverlayItem jump; jump.kind = abi::OverlayKind::Polyline; jump.color = abi::OverlayColor::Ng;
                jump.pts = {QPointF(a.dCol, a.dRow), QPointF(b.dCol, b.dRow)};
                ov.push_back(jump);
            }
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        if (res.nValid == 0) {
            ctx.strError = QCoreApplication::translate("TrendEdgeTool", "%1 个点一处也没找到边（threshold=%2）：检查阈值、搜索半长与路径位置")
                               .arg(nCount).arg(m_params.threshold());
        } else if (!bOk) {
            ctx.strError = QCoreApplication::translate("TrendEdgeTool", "边的走势不合格：缺陷 %1 段，最大偏离 %2，最大突变 %3，量到 %4/%5")
                               .arg(nDefects).arg(res.dMaxDev, 0, 'f', 2).arg(res.dMaxJump, 0, 'f', 2).arg(res.nValid).arg(nCount);
        }
        return abi::ToolStatus::Ok;   // 找不到边、走势不合格都是业务结果，不是设备故障
    } catch (const HalconCpp::HException& e) {
        m_cache.reset();   // 句柄状态不明就作废，下一轮全部重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
