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
    const int n = static_cast<int>(vecEdge.size());  // 20261031 ZJH 点数（整圈时取模用）
    if (n == 0) return;  // 20261031 ZJH 没有点就不画
    abi::OverlayItem cur;  // 20261031 ZJH 正在攒的一段折线
    cur.kind = abi::OverlayKind::Polyline;           // 20261031 ZJH 折线类
    cur.color = color;     // 20261031 ZJH 调用方给的配色（合格或 NG）
    // 20261031 ZJH 收尾当前这段：够两个点才画，然后清空重攒
    const auto flush = [&]() {
        if (cur.pts.size() >= 2) pOv->push_back(cur);  // 20261031 ZJH 一个点画不成线
        cur.pts.clear();   // 20261031 ZJH 清空，开始下一段
    };
    // 20261031 ZJH 要走几个点：不跨接缝时直接相减，跨接缝时绕过末尾再接回开头
    const int nSpan = nFrom <= nTo ? nTo - nFrom + 1 : n - nFrom + nTo + 1;
    // 20261031 ZJH 从 nFrom 起依次走 nSpan 个点
    for (int j = 0; j < nSpan; ++j) {
        const int i = (nFrom + j) % n;  // 20261031 ZJH 取模，跨接缝时回到开头
        const CaliperEdge& e = vecEdge[static_cast<std::size_t>(i)];  // 20261031 ZJH 这个点的找边结果
        if (std::isnan(e.dPos)) { flush(); continue; }                // 20261031 ZJH 没量到：断开，前面那段先收尾
        cur.pts.push_back(QPointF(e.dCol, e.dRow));                   // 20261031 ZJH 边点入段（x 为列、y 为行）
    }
    flush();  // 20261031 ZJH 最后一段收尾
}
}   // namespace

// 20261031 ZJH 本节点输出的字段：逐点列表、位置统计、缺陷段列表，以及判定、检查项、叠加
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

// 20261031 ZJH 每帧运行：沿路径布卡尺逐点找边，分析边的走势，按四条判据判定并画叠加
abi::ToolStatus TrendEdgeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的数值统一写 NaN
    // 20260930 ZJH 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖（上一帧的读数不许挂在表里）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 七个列表字段清空
    for (const char* szKey : {"positions", "deviations", "rows", "cols", "defectStarts", "defectEnds", "defectPeaks"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 量到个数清零
    table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {0});     // 20261031 ZJH 缺陷段数清零
    // 20261031 ZJH 五个位置统计量置 NaN
    for (const char* szKey : {"min", "max", "range", "deviation", "jump"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261031 ZJH 上游没有这张输入图
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 报缺哪张图
        ctx.strError = QCoreApplication::translate("TrendEdgeTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 接线错误
    }
    try {  // 20261031 ZJH HALCON 运算可能抛异常，在末尾统一接
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取输入图
        const Hlong nImgW = img.Width(), nImgH = img.Height();            // 20261031 ZJH 图宽高，判出图与建量测句柄用
        // ---- 1. 路径（跟着基准走；几何约定见 CaliperPath.h）----
        const CaliperPath path = placeCaliperPath(m_params.path(), ctx.hoBase);
        if (path.bDegenerate) {   // 参数层已拦住两端点重合，走到这里只可能是基准把路径压成了一点
            // 20261031 ZJH 报路径退化成一点
            ctx.strError = QCoreApplication::translate("TrendEdgeTool", "路径经基准变换后退化成一点：基准矩阵可能是奇异的");
            return abi::ToolStatus::Ok;  // 20261031 ZJH 按业务结果返回（判定保持不合格）
        }
        const int nCount = static_cast<int>(path.vecPose.size());  // 20261031 ZJH 实际布下的卡尺个数
        // ---- 2. 句柄缓存 ----
        m_cache.ensure(path, nImgW, nImgH, m_params.interpolation());
        // ---- 3. 逐点单边找位 ----
        const std::string strTransition = m_params.transition().toStdString();
        std::vector<CaliperEdge> vecEdge(static_cast<std::size_t>(nCount));  // 20261031 ZJH 每个点的找边结果，缺省全 NaN
        std::vector<double> vecPos(static_cast<std::size_t>(nCount), dNaN);  // 20261031 ZJH 每个点的有符号边位置，没量到为 NaN
        // 20261031 ZJH 逐个卡尺找单边
        for (int i = 0; i < nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);               // 20261031 ZJH 下标转无符号
            const CaliperPose& ps = path.vecPose[k];  // 20261031 ZJH 这个卡尺的位姿（当前图坐标）
            // 中心出图的点跳过（HALCON 会抛 #3022；路径一头探出画面是正常业务情形，同卡尺阵列）
            if (centerOutsideImage(ps.dRow, ps.dCol, static_cast<double>(nImgW), static_cast<double>(nImgH))) continue;
            // 20261031 ZJH 用缓存的句柄找单边：平滑、阈值、极性与取边档
            vecEdge[k] = measureSingleEdge(m_cache.vecMeasure[k], img, ps, m_params.sigma(), m_params.threshold(), strTransition, m_params.edgeSelect());
            vecPos[k] = vecEdge[k].dPos;  // 20261031 ZJH 记下有符号位置
        }
        // ---- 4. 走势分析（裁定 P8-b / P8-c）----
        const trend::TrendResult res = trend::analyzeTrend(vecPos, path.vecT, !m_params.path().bLine, m_params.fullCircle(),
                                                          m_params.reference(), m_params.deviationTol(), m_params.defectLenMin());
        QVariantList lstPos, lstDev, lstRows, lstCols, lstStarts, lstEnds, lstPeaks;  // 20261031 ZJH 要写进结果表的七个列表
        // 20261031 ZJH 逐点列表照点的顺序写，没量到的留 NaN、不压缩
        for (int i = 0; i < nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);                        // 20261031 ZJH 下标转无符号
            lstPos.push_back(vecPos[k]);  // 20261031 ZJH 边位置
            lstDev.push_back(res.vecDev[k]);  // 20261031 ZJH 偏离基准的量
            lstRows.push_back(vecEdge[k].dRow);  // 20261031 ZJH 边点行
            lstCols.push_back(vecEdge[k].dCol);  // 20261031 ZJH 边点列
        }
        // 20261031 ZJH 每段缺陷记起点、终点与峰值
        for (const trend::Defect& d : res.vecDefects) {
            lstStarts.push_back(d.nStart);       // 20261031 ZJH 段里第一个偏离的点
            lstEnds.push_back(d.nEnd);           // 20261031 ZJH 段里最后一个偏离的点
            lstPeaks.push_back(d.dPeak);         // 20261031 ZJH 段里绝对值最大的那个偏离量（带符号）
        }
        const int nDefects = static_cast<int>(res.vecDefects.size());  // 20261031 ZJH 缺陷段数
        table.setScalar(ctx.strNode, QStringLiteral("positions"), lstPos);  // 20261031 ZJH 写出各点边位置
        table.setScalar(ctx.strNode, QStringLiteral("deviations"), lstDev);  // 20261031 ZJH 写出各点偏离
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);       // 20261031 ZJH 写出各点边行
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);       // 20261031 ZJH 写出各点边列
        table.setScalar(ctx.strNode, QStringLiteral("count"), {res.nValid});  // 20261031 ZJH 量到的点数
        table.setScalar(ctx.strNode, QStringLiteral("min"), {res.dMin});      // 20261031 ZJH 位置最小
        table.setScalar(ctx.strNode, QStringLiteral("max"), {res.dMax});      // 20261031 ZJH 位置最大
        table.setScalar(ctx.strNode, QStringLiteral("range"), {res.dRange});  // 20261031 ZJH 位置极差
        table.setScalar(ctx.strNode, QStringLiteral("deviation"), {res.dMaxDev});  // 20261031 ZJH 最大偏离（绝对值）
        table.setScalar(ctx.strNode, QStringLiteral("jump"), {res.dMaxJump});      // 20261031 ZJH 最大突变（绝对值）
        table.setScalar(ctx.strNode, QStringLiteral("defectCount"), {nDefects});   // 20261031 ZJH 缺陷段数
        table.setScalar(ctx.strNode, QStringLiteral("defectStarts"), lstStarts);   // 20261031 ZJH 各段起点
        table.setScalar(ctx.strNode, QStringLiteral("defectEnds"), lstEnds);       // 20261031 ZJH 各段终点
        table.setScalar(ctx.strNode, QStringLiteral("defectPeaks"), lstPeaks);     // 20261031 ZJH 各段峰值

        // ---- 5. 判定：四条（最大偏离、最大突变、缺陷段数、量到个数）----
        const bool bDevOk = res.nValid > 0 && abi::CheckItem::inRange(res.dMaxDev, -1e9, m_params.deviationMax());
        const bool bJumpOk = abi::CheckItem::inRange(res.dMaxJump, -1e9, m_params.jumpMax());   // 量到不足两个点：NaN 恒不合格
        const bool bDefectOk = res.nValid > 0 && nDefects <= m_params.defectCountMax();         // 20261031 ZJH 段数不超上限，且至少量到一个点
        const bool bCountOk = m_params.countMin() <= 0 || res.nValid >= m_params.countMin();    // 20261031 ZJH 下限 0 不判，否则量到个数要够
        const bool bOk = bDevOk && bJumpOk && bDefectOk && bCountOk;  // 20261031 ZJH 四条都过才合格
        QVector<abi::CheckItem> items;  // 20261031 ZJH 四条检查项
        // 20261031 ZJH 追加一条检查项：名、来源字段、实测值、上下限、单位、结论
        const auto addItem = [&](const QString& strName, const char* szField, double dValue, double dLo, double dHi, const char* szUnit, bool bItemOk) {
            abi::CheckItem it;      // 20261031 ZJH 新的一条
            it.strName = strName;   // 检查项名是键：固定中文原文，显示处查表（裁定 P6-d）
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));  // 20261031 ZJH 来源字段：本节点的这个字段
            it.dValue = dValue; it.dMin = dLo; it.dMax = dHi;  // 20261031 ZJH 实测值与上下限
            it.strUnit = QString::fromUtf8(szUnit); it.bOk = bItemOk;                     // 20261031 ZJH 单位按 UTF-8 解码，写结论
            items.push_back(it);  // 20261031 ZJH 入表
        };
        // 20261031 ZJH 最大偏离对偏离上限
        addItem(QStringLiteral("最大偏离"), "deviation", res.dMaxDev, -1e9, m_params.deviationMax(), "px", bDevOk);
        addItem(QStringLiteral("最大突变"), "jump", res.dMaxJump, -1e9, m_params.jumpMax(), "px", bJumpOk);  // 20261031 ZJH 最大突变对突变上限
        // 20261031 ZJH 缺陷段数对段数上限
        addItem(QStringLiteral("缺陷段数"), "defectCount", static_cast<double>(nDefects), -1e9, static_cast<double>(m_params.defectCountMax()), "个", bDefectOk);
        // 20261031 ZJH 量到个数对下限，下限 0 时不限
        addItem(QStringLiteral("量到个数"), "count", static_cast<double>(res.nValid), m_params.countMin() > 0 ? static_cast<double>(m_params.countMin()) : -1e9, 1e9, "个", bCountOk);
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));     // 20261031 ZJH 写出检查项

        // ---- 6. 叠加：路径、（点不多时）每个量测框、边的走势（合格色）、缺陷段（NG 色）、超限的最大突变（NG 色）----
        QVector<abi::OverlayItem> ov = path.ovPath;
        // 20261031 ZJH 点不多时才画每个量测框
        if (nCount <= m_params.maxOverlay()) {
            // 20261031 ZJH 每个卡尺画一个旋转矩形
            for (const CaliperPose& ps : path.vecPose) ov.push_back(rectOverlay(ps.dRow, ps.dCol, ps.dPhi, path.dLen1, path.dLen2));
        }
        appendEdgePolylines(vecEdge, 0, nCount - 1, abi::OverlayColor::Ok, &ov);  // 20261031 ZJH 全部边点连成折线，合格配色
        // 20261031 ZJH 缺陷段的边点再画一遍，NG 配色
        for (const trend::Defect& d : res.vecDefects) appendEdgePolylines(vecEdge, d.nStart, d.nEnd, abi::OverlayColor::Ng, &ov);
        // 20261031 ZJH 最大突变超限：把突变的那一跳画出来
        if (!bJumpOk && res.nJumpIndex >= 0) {
            // 最大突变：连到它前一个量到的点（整圈时第一个点的前一个是最后一个）
            int nPrev = res.nJumpIndex;  // 20261031 ZJH 突变点前一个量到的点，先假定找不到
            // 20261031 ZJH 往前逐个找，最多绕一圈
            for (int j = 1; j < nCount; ++j) {
                const int i = (res.nJumpIndex - j + nCount) % nCount;  // 20261031 ZJH 往前第 j 个，取模绕回
                if (!std::isnan(vecEdge[static_cast<std::size_t>(i)].dPos)) { nPrev = i; break; }  // 20261031 ZJH 量到了就是它
            }
            // 20261031 ZJH 找到了前一个点才画
            if (nPrev != res.nJumpIndex) {
                const CaliperEdge& a = vecEdge[static_cast<std::size_t>(nPrev)];                   // 20261031 ZJH 突变前的点
                const CaliperEdge& b = vecEdge[static_cast<std::size_t>(res.nJumpIndex)];          // 20261031 ZJH 突变后的点
                // 20261031 ZJH 一条 NG 配色的折线
                abi::OverlayItem jump; jump.kind = abi::OverlayKind::Polyline; jump.color = abi::OverlayColor::Ng;
                jump.pts = {QPointF(a.dCol, a.dRow), QPointF(b.dCol, b.dRow)};                     // 20261031 ZJH 两点连线
                ov.push_back(jump);  // 20261031 ZJH 追加到叠加
            }
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));  // 20261031 ZJH 写出叠加
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 写出判定
        // 20261031 ZJH 一个点都没量到
        if (res.nValid == 0) {
            // 20261031 ZJH 说明里报点数与阈值，提示查阈值、半长与路径
            ctx.strError = QCoreApplication::translate("TrendEdgeTool", "%1 个点一处也没找到边（threshold=%2）：检查阈值、搜索半长与路径位置")
                               .arg(nCount).arg(m_params.threshold());
        } else if (!bOk) {  // 20261031 ZJH 量到了但走势不合格
            // 20261031 ZJH 说明里报缺陷段数、最大偏离、最大突变与量到个数
            ctx.strError = QCoreApplication::translate("TrendEdgeTool", "边的走势不合格：缺陷 %1 段，最大偏离 %2，最大突变 %3，量到 %4/%5")
                               .arg(nDefects).arg(res.dMaxDev, 0, 'f', 2).arg(res.dMaxJump, 0, 'f', 2).arg(res.nValid).arg(nCount);
        }
        return abi::ToolStatus::Ok;   // 找不到边、走势不合格都是业务结果，不是设备故障
    } catch (const HalconCpp::HException& e) {  // 20261031 ZJH HALCON 运算出错
        m_cache.reset();   // 句柄状态不明就作废，下一轮全部重建
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 交出 HALCON 的错误原文
        return abi::ToolStatus::Failed;  // 20261031 ZJH 运行出错
    }
}

}   // namespace quartz::tools
