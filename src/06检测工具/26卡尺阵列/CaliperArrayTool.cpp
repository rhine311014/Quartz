#include "CaliperArrayTool.h"
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field()/rectOverlay() 的唯一出处
#include <QMetaType>
#include <QPointF>
#include <QVariantList>
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

// 20260930 ZJH P8a：卡尺位姿（CaliperPose）、路径几何、句柄缓存、单边找位搬进 00公共/CaliperPath.h，与趋势边缘共用

// 20260913 ZJH 一次量测的结果。dValue 是 NaN 表示这一处没量到——这是**业务结果**（那里可能真的没有特征），
// 不是故障；统计与判定都按「跳过 NaN」处理，而「量到几个」单独成为一条判定项
struct CaliperHit {
    double dValue = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 这一处的读数（量宽为宽度、找位为有符号位置），NaN = 没量到
    double dRow = std::numeric_limits<double>::quiet_NaN();   // 量到的边（边对模式取第一条边）
    double dCol = std::numeric_limits<double>::quiet_NaN();   // 20261031 ZJH 量到的边的列
    double dRow2 = std::numeric_limits<double>::quiet_NaN();  // 边对模式的第二条边
    double dCol2 = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 第二条边的列
};

}   // namespace

// 20261031 ZJH 声明本节点的输出字段：界面绑定、下游引用与字段体检都按这张表
QVector<abi::FieldDesc> CaliperArrayTool::outputFields() const {
    // 20260913 ZJH values 与 rows/cols 按下标一一对应，长度恒等于卡尺个数（没量到的位置是 NaN，
    // **不压缩**）——下游要按位置定位「第几个卡尺出了问题」，压缩掉就对不上号了。
    // 统计量单独给，是因为「均匀性」这个结论靠的是它们而不是逐个读数
    return {listField("values", "各点量测值", QMetaType::Double, "px", "caliper"),
            listField("rows", "各点边行", QMetaType::Double, "px", "caliper"),
            listField("cols", "各点边列", QMetaType::Double, "px", "caliper"),
            field("count", "量到个数", QMetaType::Int),
            field("min", "最小值", QMetaType::Double, "px"), field("max", "最大值", QMetaType::Double, "px"),
            field("mean", "均值", QMetaType::Double, "px"), field("range", "极差", QMetaType::Double, "px"),
            field("stdDev", "标准差", QMetaType::Double, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool),
            listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 跑一轮：清输出，按路径布 N 个卡尺逐个量，统计最小 / 最大 / 均值 / 极差 / 标准差，判四条，出叠加
abi::ToolStatus CaliperArrayTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本轮结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 「没量到」的占位值
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖。不先写的话上一帧的读数会挂在
    // 表里被下游当成本帧的——阵列尤其致命，因为「某几个位置的值是旧的」看上去完全正常
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    // 20261031 ZJH 三个逐点列表清成空列表
    for (const char* szKey : {"values", "rows", "cols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});           // 20261031 ZJH 量到个数缺省 0
    // 20261031 ZJH 五个统计量先写 NaN
    for (const char* szKey : {"min", "max", "mean", "range", "stdDev"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    // 20261031 ZJH 上游没有这张输入图（节点名写错或上游没出图）：按输入错误返回
    if (!table.hasImage(m_params.imageFrom())) {
        // 20261031 ZJH 错误文案点名缺的是哪个上游图
        ctx.strError = QCoreApplication::translate("CaliperArrayTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入缺失按接线错误报
    }
    try {  // 20261031 ZJH HALCON 调用全包在这里，异常转成失败
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取上游输入图
        const Hlong nImgW = img.Width(), nImgH = img.Height();            // 20261031 ZJH 图幅（整数），建量测句柄用
        // 20261031 ZJH 图幅（浮点），判卡尺中心出图用
        const double dImgW = static_cast<double>(nImgW), dImgH = static_cast<double>(nImgH);
        const int nCount = m_params.count();  // 20261031 ZJH 卡尺个数
        const bool bPos = m_params.mode() == QStringLiteral("pos");       // 20261031 ZJH 单边找位模式，否则是边对量宽

        // ================= 1. 按路径算出 N 个卡尺的位姿（已过基准系；几何约定见 00公共/CaliperPath.h）=================
        CaliperPathSpec spec;
        spec.bLine = m_params.pathKind() == QStringLiteral("line");  // 20261031 ZJH 路径形状：直线还是圆弧
        spec.dLineRow1 = m_params.lineRow1(); spec.dLineCol1 = m_params.lineCol1();  // 20261031 ZJH 直线起点
        spec.dLineRow2 = m_params.lineRow2(); spec.dLineCol2 = m_params.lineCol2();  // 20261031 ZJH 直线终点
        // 20261031 ZJH 圆心与半径
        spec.dArcRow = m_params.arcRow(); spec.dArcCol = m_params.arcCol(); spec.dArcRadius = m_params.arcRadius();
        // 20261031 ZJH 圆弧起止角（度）
        spec.dArcStartDeg = m_params.arcAngleStartDeg(); spec.dArcEndDeg = m_params.arcAngleEndDeg();
        spec.nCount = nCount;  // 20261031 ZJH 卡尺个数
        spec.dLen1 = m_params.measureLength1(); spec.dLen2 = m_params.measureLength2();  // 20261031 ZJH 搜索半长与卡尺半宽
        const CaliperPath path = placeCaliperPath(spec, ctx.hoBase);                     // 20261031 ZJH 按路径算 N 个卡尺的位姿（过基准）与路径叠加
        // 20261031 ZJH 直线路径经基准变换后退化成一点：量不了
        if (path.bDegenerate) {
            // 参数层已拦住「参考系里两端点重合」，走到这里只可能是基准把路径压成了一点（退化矩阵）
            ctx.strError = QCoreApplication::translate("CaliperArrayTool", "路径经基准变换后退化成一点：基准矩阵可能是奇异的");
            return abi::ToolStatus::Ok;  // 20261031 ZJH 照常返回 Ok：ok 仍为假，读数留缺省
        }
        const std::vector<CaliperPose>& vecPose = path.vecPose;  // 20261031 ZJH N 个卡尺的位姿（当前图坐标）
        const double dLen1 = path.dLen1, dLen2 = path.dLen2;     // 20261031 ZJH 跟着基准尺度缩放后的半长与半宽
        const QVector<abi::OverlayItem>& ovPath = path.ovPath;   // 20261031 ZJH 路径本身的叠加

        // ================= 2. 句柄缓存（动机与收益见 00公共/CaliperPath.h 的 CaliperMeasureCache）=================
        m_cache.ensure(path, nImgW, nImgH, m_params.interpolation());

        // ================= 3. 逐个量测 =================
        const std::string strTransition = m_params.transition().toStdString();
        // 20261031 ZJH 取对规则换成 HALCON 的 Select：首对、末对照传，最宽先要全部再自己挑
        const char* szPairSelect = m_params.pairSelect() == QStringLiteral("first") ? "first"
                                  : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
        std::vector<CaliperHit> vecHit(static_cast<std::size_t>(nCount));  // 20261031 ZJH 逐个卡尺的结果，缺省都没量到
        // 20261031 ZJH 逐个卡尺量测
        for (int i = 0; i < nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);             // 20261031 ZJH 第 i 个卡尺的下标
            const CaliperPose& ps = vecPose[k];  // 20261031 ZJH 第 i 个卡尺的位姿
            // 中心出图的卡尺直接跳过：HALCON 在中心出图时会抛 #3022，而「阵列的一头探出了画面」
            // 是**正常业务情形**（零件偏了、路径给长了），不该让整个节点变成故障色。
            // 判据与八个带 ROI 的算子同一条（矩形必含自身中心，中心在图内已蕴含 ROI 与图有交集）
            if (centerOutsideImage(ps.dRow, ps.dCol, dImgW, dImgH)) continue;
            HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter;  // 20261031 ZJH 量宽出参：两条边的行、列、幅值，对内宽度与对间距离
            // 20261031 ZJH 单边找位
            if (bPos) {
                // 单边找位：有符号位置（投影到量测方向）与「最强」的挑法见 00公共/CaliperPath.h 的 measureSingleEdge
                const CaliperEdge e = measureSingleEdge(m_cache.vecMeasure[k], img, ps, m_params.sigma(), m_params.threshold(),
                                                        strTransition, m_params.edgeSelect());
                if (std::isnan(e.dPos)) continue;  // 20261031 ZJH 没量到：这一处留 NaN
                vecHit[k].dValue = e.dPos;         // 20261031 ZJH 读数取有符号位置
                vecHit[k].dRow = e.dRow;           // 20261031 ZJH 边的行
                vecHit[k].dCol = e.dCol;           // 20261031 ZJH 边的列
            } else {  // 20261031 ZJH 边对量宽
                // 20261031 ZJH 用缓存的句柄量边对：按平滑 σ、阈值、极性与取对规则
                m_cache.vecMeasure[k].MeasurePairs(img, m_params.sigma(), m_params.threshold(),
                                                   strTransition.c_str(), szPairSelect,
                                                   &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
                if (intra.Length() == 0) continue;  // 20261031 ZJH 一对都没量到：这一处留 NaN
                Hlong nPick = 0;                    // 20261031 ZJH 取返回结果的第几对：首对 / 末对时只回那一对，取下标 0
                // 20261031 ZJH 取最宽：在全部边对里挑宽度最大的
                if (m_params.pairSelect() == QStringLiteral("widest")) {
                    // 20261031 ZJH 从第二对起逐个比，更宽才换（并列留先出现的）
                    for (Hlong j = 1; j < intra.Length(); ++j)
                        if (intra[j].D() > intra[nPick].D()) nPick = j;
                }
                vecHit[k].dValue = intra[nPick].D();  // 20261031 ZJH 读数取这一对的宽度
                vecHit[k].dRow = r1[nPick].D(); vecHit[k].dCol = c1[nPick].D();  // 20261031 ZJH 第一条边的行列
                vecHit[k].dRow2 = r2[nPick].D(); vecHit[k].dCol2 = c2[nPick].D();  // 20261031 ZJH 第二条边的行列
            }
        }

        // ================= 4. 统计 =================
        QVariantList lstValues, lstRows, lstCols;
        double dMin = dNaN, dMax = dNaN, dSum = 0.0, dSumSq = 0.0;  // 20261031 ZJH 最小、最大、和、平方和
        int nHit = 0;  // 20261031 ZJH 量到的个数
        // 20261031 ZJH 逐个读数累计（按卡尺顺序）
        for (const CaliperHit& h : vecHit) {
            // 列表长度恒等于卡尺个数、没量到的位置留 NaN（不压缩）：下游要按下标定位「第几个出了问题」
            lstValues.push_back(h.dValue);
            lstRows.push_back(h.dRow);  // 20261031 ZJH 边行，同序
            lstCols.push_back(h.dCol);  // 20261031 ZJH 边列，同序
            if (std::isnan(h.dValue)) continue;  // 20261031 ZJH 没量到的不进统计
            if (nHit == 0 || h.dValue < dMin) dMin = h.dValue;  // 20261031 ZJH 更新最小值（第一个直接取）
            if (nHit == 0 || h.dValue > dMax) dMax = h.dValue;  // 20261031 ZJH 更新最大值（第一个直接取）
            dSum += h.dValue;                    // 20261031 ZJH 累加和
            dSumSq += h.dValue * h.dValue;       // 20261031 ZJH 累加平方和
            ++nHit;  // 20261031 ZJH 计入量到的个数
        }
        const double dMean = nHit > 0 ? dSum / nHit : dNaN;  // 20261031 ZJH 均值，一个都没量到为 NaN
        const double dRange = nHit > 0 ? dMax - dMin : dNaN;  // 20261031 ZJH 极差，一个都没量到为 NaN
        // 总体标准差（不是样本）：这里的 N 个读数是「这一条路径上的全部测点」而不是从更大总体里抽的样，
        // 用总体式才与「极差」同一口径。nHit<2 时标准差没有意义，留 NaN 而不是 0
        double dStdDev = dNaN;
        // 20261031 ZJH 至少两个读数才算标准差
        if (nHit >= 2) {
            const double dVar = dSumSq / nHit - dMean * dMean;  // 20261031 ZJH 总体方差：平方的均值减均值的平方
            dStdDev = dVar > 0.0 ? std::sqrt(dVar) : 0.0;       // 20261031 ZJH 浮点误差可能让方差略小于 0，这时记 0
        }

        // ================= 5. 判定 =================
        // 20260913 ZJH 四条合起来才是完整的均匀性口径：两条限极值、极差限离散度、个数限覆盖率。
        // 注意「最小值」这一行判的是**下限**、「最大值」判的是**上限**——各自只挂一边，
        // 挂两边会让面板上出现「最小值 12.3 / 10.0–20.0 ✓」这种看着像但其实没在判的行
        const bool bMinOk = nHit > 0 && abi::CheckItem::inRange(dMin, m_params.valueMin(), 1e9);
        // 20261031 ZJH 最大值只判上限（一个都没量到判不过）
        const bool bMaxOk = nHit > 0 && abi::CheckItem::inRange(dMax, -1e9, m_params.valueMax());
        // 20261031 ZJH 极差只判上限
        const bool bRangeOk = nHit > 0 && abi::CheckItem::inRange(dRange, -1e9, m_params.rangeMax());
        const bool bCountOk = m_params.countMin() <= 0 || nHit >= m_params.countMin();  // 20261031 ZJH 个数下限为 0 即不判，否则量到个数要够
        const bool bOk = bMinOk && bMaxOk && bRangeOk && bCountOk;                      // 20261031 ZJH 四条都过才算通过

        table.setScalar(ctx.strNode, QStringLiteral("values"), lstValues);              // 20261031 ZJH 逐点读数（长度 = 卡尺个数，没量到为 NaN）
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);                  // 20261031 ZJH 逐点边行
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);                  // 20261031 ZJH 逐点边列
        table.setScalar(ctx.strNode, QStringLiteral("count"), {nHit});                  // 20261031 ZJH 量到个数
        table.setScalar(ctx.strNode, QStringLiteral("min"), {dMin});                    // 20261031 ZJH 最小值
        table.setScalar(ctx.strNode, QStringLiteral("max"), {dMax});                    // 20261031 ZJH 最大值
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});                  // 20261031 ZJH 均值
        table.setScalar(ctx.strNode, QStringLiteral("range"), {dRange});                // 20261031 ZJH 极差
        table.setScalar(ctx.strNode, QStringLiteral("stdDev"), {dStdDev});              // 20261031 ZJH 标准差

        QVector<abi::CheckItem> items;  // 20261031 ZJH 检查项：最小值、最大值、极差、量到个数四条
        // 20261031 ZJH 拼一条检查项（单位 px）：显示名、来源字段、实测值、上下限、是否合格
        auto addItem = [&](const QString& strName, const char* szField, double dValue, double dLo, double dHi, bool bItemOk) {
            abi::CheckItem it;          // 20261031 ZJH 新的一条检查项
            it.strName = strName;       // 20261031 ZJH 显示名
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));  // 20261031 ZJH 来源写成「节点.字段」
            it.dValue = dValue; it.dMin = dLo; it.dMax = dHi;  // 20261031 ZJH 实测值与上下限
            it.strUnit = QStringLiteral("px"); it.bOk = bItemOk;  // 20261031 ZJH 单位 px，合格与否由调用方给
            items.push_back(it);  // 20261031 ZJH 收进检查项
        };
        addItem(QStringLiteral("最小值"), "min", dMin, m_params.valueMin(), 1e9, bMinOk);  // 20261031 ZJH 最小值一条：只挂下限
        addItem(QStringLiteral("最大值"), "max", dMax, -1e9, m_params.valueMax(), bMaxOk);  // 20261031 ZJH 最大值一条：只挂上限
        // 20261031 ZJH 极差一条：只挂上限
        addItem(QStringLiteral("极差"), "range", dRange, -1e9, m_params.rangeMax(), bRangeOk);
        {
            abi::CheckItem it;  // 20261031 ZJH 量到个数一条，单位是「个」，单独拼
            it.strName = QStringLiteral("量到个数");  // 20261031 ZJH 显示名
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));  // 20261031 ZJH 来源字段 count
            it.dValue = static_cast<double>(nHit);  // 20261031 ZJH 实测值：量到个数
            // 20261031 ZJH 下限：设了才挂，没设显示成不限
            it.dMin = m_params.countMin() > 0 ? static_cast<double>(m_params.countMin()) : -1e9;
            it.dMax = 1e9;  // 20261031 ZJH 上限不限
            it.strUnit = QStringLiteral("个"); it.bOk = bCountOk;  // 20261031 ZJH 单位个，合格与否取个数判定
            items.push_back(it);  // 20261031 ZJH 收进检查项
        }
        // 20261031 ZJH 检查项转成列表写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));

        // ================= 6. 叠加 =================
        QVector<abi::OverlayItem> ov = ovPath;
        // 20261031 ZJH 卡尺数不超过叠加上限才画每个框与读数，否则只画路径
        if (nCount <= m_params.maxOverlay()) {
            // 20261031 ZJH 逐个卡尺画
            for (int i = 0; i < nCount; ++i) {
                const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 第 i 个卡尺的下标
                // 20261031 ZJH 卡尺框（信息色）
                ov.push_back(rectOverlay(vecPose[k].dRow, vecPose[k].dCol, vecPose[k].dPhi, dLen1, dLen2));
                if (std::isnan(vecHit[k].dValue)) continue;         // 20261031 ZJH 没量到：只画框，不画读数标记
                // 20260913 ZJH 每个卡尺**按自己的读数**取色，不跟整体判定走：阵列的价值就在于
                // 「哪几处不合格」一眼可见，全体同色等于把这个信息丢掉（这与单卡尺/斑点那种
                // 「整体判定决定颜色」的约定有意不同——那里只有一个读数，没有"哪一处"可言）
                const bool bThisOk = abi::CheckItem::inRange(vecHit[k].dValue, m_params.valueMin(), m_params.valueMax());
                // 20261031 ZJH 按自己的读数取色
                const abi::OverlayColor color = bThisOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                // 20261031 ZJH 读数标记用折线画
                abi::OverlayItem mark; mark.kind = abi::OverlayKind::Polyline; mark.color = color;
                // 20261031 ZJH 量宽模式：从第一条边连到第二条边
                if (!bPos && !std::isnan(vecHit[k].dRow2)) {
                    // 20261031 ZJH 两条边的点（按列、行给）
                    mark.pts = {QPointF(vecHit[k].dCol, vecHit[k].dRow), QPointF(vecHit[k].dCol2, vecHit[k].dRow2)};
                } else {  // 20261031 ZJH 单边模式：在边上画一道横杠
                    // 单边模式：在量到的边上画一个小十字的横杠，长度取卡尺半宽
                    const double dBx = dLen2 * std::sin(vecPose[k].dPhi), dBy = dLen2 * std::cos(vecPose[k].dPhi);
                    // 20261031 ZJH 横杠垂直于量测方向（沿路径），两头各伸出一个卡尺半宽
                    mark.pts = {QPointF(vecHit[k].dCol - dBx, vecHit[k].dRow - dBy),
                                QPointF(vecHit[k].dCol + dBx, vecHit[k].dRow + dBy)};
                }
                ov.push_back(mark);  // 20261031 ZJH 收进读数标记
            }
        }
        // 20261031 ZJH 叠加写进结果表
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 本节点判定
        // 20261031 ZJH 一处都没量到：原因里提示查阈值、搜索半长与路径
        if (nHit == 0) {
            // 20261031 ZJH 原因带上卡尺个数与阈值
            ctx.strError = QCoreApplication::translate("CaliperArrayTool", "%1 个卡尺一处也没量到（threshold=%2）：检查阈值、搜索半长与路径位置")
                               .arg(nCount).arg(m_params.threshold());
        } else if (!bOk) {  // 20261031 ZJH 量到了但不合格：原因里报出统计
            // 20261031 ZJH 原因带上量到几个、最小、最大与极差
            ctx.strError = QCoreApplication::translate("CaliperArrayTool", "阵列不合格：量到 %1/%2，最小 %3、最大 %4、极差 %5")
                               .arg(nHit).arg(nCount)
                               .arg(dMin, 0, 'f', 3).arg(dMax, 0, 'f', 3).arg(dRange, 0, 'f', 3);
        }
        return abi::ToolStatus::Ok;   // 量不到是业务结果，不是设备故障
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 抛异常：作废句柄缓存，转成失败状态
        // 句柄状态不明就作废缓存，下一轮全部重建（与单卡尺 A2-T2 同一条纪律）
        m_cache.reset();
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;      // 20261031 ZJH 算子异常按失败返回
    }
}

}   // namespace quartz::tools
