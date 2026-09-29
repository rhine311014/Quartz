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

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

// 20260913 ZJH 一个卡尺的位姿：中心 + 方向角。方向角就是**量测方向**（垂直于路径），
// 与 HMeasure rect2 的 Phi 同义——rect2 的 Length1 沿 Phi，而 measure_pairs/measure_pos 正是沿 Length1 扫
struct CaliperPose {
    double dRow = 0.0, dCol = 0.0, dPhi = 0.0;
};

// 20260913 ZJH 一次量测的结果。dValue 是 NaN 表示这一处没量到——这是**业务结果**（那里可能真的没有特征），
// 不是故障；统计与判定都按「跳过 NaN」处理，而「量到几个」单独成为一条判定项
struct CaliperHit {
    double dValue = std::numeric_limits<double>::quiet_NaN();
    double dRow = std::numeric_limits<double>::quiet_NaN();   // 量到的边（边对模式取第一条边）
    double dCol = std::numeric_limits<double>::quiet_NaN();
    double dRow2 = std::numeric_limits<double>::quiet_NaN();  // 边对模式的第二条边
    double dCol2 = std::numeric_limits<double>::quiet_NaN();
};

}   // namespace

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

abi::ToolStatus CaliperArrayTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 在场性：每轮开头把全部输出写成「没量到」的样子，再让分支覆盖。不先写的话上一帧的读数会挂在
    // 表里被下游当成本帧的——阵列尤其致命，因为「某几个位置的值是旧的」看上去完全正常
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    for (const char* szKey : {"values", "rows", "cols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {0});
    for (const char* szKey : {"min", "max", "mean", "range", "stdDev"})
        table.setScalar(ctx.strNode, QLatin1String(szKey), {dNaN});
    if (!table.hasImage(m_params.imageFrom())) {
        ctx.strError = QCoreApplication::translate("CaliperArrayTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const Hlong nImgW = img.Width(), nImgH = img.Height();
        const double dImgW = static_cast<double>(nImgW), dImgH = static_cast<double>(nImgH);
        const int nCount = m_params.count();
        const bool bPos = m_params.mode() == QStringLiteral("pos");

        // ================= 1. 按路径算出 N 个卡尺的位姿（已过基准系）=================
        std::vector<CaliperPose> vecPose;
        vecPose.reserve(static_cast<std::size_t>(nCount));
        double dLen1 = m_params.measureLength1(), dLen2 = m_params.measureLength2();
        QVector<abi::OverlayItem> ovPath;
        if (m_params.pathKind() == QStringLiteral("line")) {
            // 20260913 ZJH 直线路径：把**两个端点**各自过基准系，再从变换后的两点算方向——
            // 这比「变换中心 + 方向角另外加基准旋转」更直接，也天然把基准的尺度算了进去
            const abi::BasePoint p1 = abi::transformBasePoint(ctx.hoBase, m_params.lineRow1(), m_params.lineCol1());
            const abi::BasePoint p2 = abi::transformBasePoint(ctx.hoBase, m_params.lineRow2(), m_params.lineCol2());
            const double dDR = p2.dRow - p1.dRow, dDC = p2.dCol - p1.dCol;
            const double dLen = std::hypot(dDR, dDC);
            if (!(dLen > 1e-9)) {
                // 参数层已拦住「参考系里两端点重合」，走到这里只可能是基准把路径压成了一点（退化矩阵）
                ctx.strError = QCoreApplication::translate("CaliperArrayTool", "路径经基准变换后退化成一点：基准矩阵可能是奇异的");
                return abi::ToolStatus::Ok;
            }
            const double dUR = dDR / dLen, dUC = dDC / dLen;   // 沿路径的单位向量
            // 量测方向 = 垂直路径 = (−u_col, u_row)。HMeasure rect2 的 Phi 满足「方向 = (−sinφ, cosφ)」，
            // 所以 sinφ = u_col、cosφ = u_row ⇒ φ = atan2(u_col, u_row)
            const double dPhi = std::atan2(dUC, dUR);
            for (int i = 0; i < nCount; ++i) {
                const double t = static_cast<double>(i) / static_cast<double>(nCount - 1);   // 首尾各占一个
                CaliperPose ps;
                ps.dRow = p1.dRow + t * dDR;
                ps.dCol = p1.dCol + t * dDC;
                ps.dPhi = dPhi;
                vecPose.push_back(ps);
            }
            // 半长/半宽跟着基准的尺度走：参考系里量测方向的角度就是「参考路径的垂线」，
            // 用它去问 lengthScaleOfBase（与八个带 ROI 的算子 A1-T4 同一条约定）
            const double dRefDR = m_params.lineRow2() - m_params.lineRow1();
            const double dRefDC = m_params.lineCol2() - m_params.lineCol1();
            const double dRefLen = std::hypot(dRefDR, dRefDC);
            const double dRefPhi = std::atan2(dRefDC / dRefLen, dRefDR / dRefLen);
            const abi::BaseLengthScale sc = abi::lengthScaleOfBase(ctx.hoBase, dRefPhi);
            dLen1 *= sc.dAlongLen1;
            dLen2 *= sc.dAlongLen2;
            abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = abi::OverlayColor::Info;
            seg.pts = {QPointF(p1.dCol, p1.dRow), QPointF(p2.dCol, p2.dRow)};
            ovPath.push_back(seg);
        } else {
            // 20260913 ZJH 圆弧路径：圆心过基准系、半径按基准尺度缩放、角度加基准旋转。
            // 角度约定与拟合直线/位置修正同源（行向下为正）：角 θ 处的点是
            // (cr − R·sinθ, cc + R·cosθ)，而**径向向外**的方向恰好是 (−sinθ, cosθ)——
            // 正是 rect2 的 Phi=θ 所对应的方向，所以圆弧上每个卡尺的 Phi 直接取该点的角度即可
            const abi::BasePoint c = abi::transformBasePoint(ctx.hoBase, m_params.arcRow(), m_params.arcCol());
            const double dScale = abi::radiusScaleOfBase(ctx.hoBase);
            const double dR = m_params.arcRadius() * dScale;
            const double dRot = abi::rotationOfBase(ctx.hoBase);
            const double dA0 = m_params.arcAngleStartDeg() * kDegToRad + dRot;
            const double dSpanDeg = m_params.arcAngleEndDeg() - m_params.arcAngleStartDeg();
            // 整圈时首尾两个卡尺会落在同一处：步长改按 N 分（而不是 N−1），N 个卡尺正好均分一圈、不重复
            const bool bFullCircle = std::abs(std::abs(dSpanDeg) - 360.0) < 1e-6;
            const double dStep = (bFullCircle ? dSpanDeg / nCount : dSpanDeg / (nCount - 1)) * kDegToRad;
            for (int i = 0; i < nCount; ++i) {
                const double dTheta = dA0 + dStep * i;
                CaliperPose ps;
                ps.dRow = c.dRow - dR * std::sin(dTheta);
                ps.dCol = c.dCol + dR * std::cos(dTheta);
                ps.dPhi = dTheta;
                vecPose.push_back(ps);
            }
            dLen1 *= dScale;
            dLen2 *= dScale;
            // 路径本身画成折线（OverlayKind 没有 Arc）：整圈就画整圈，一段弧就画那一段
            abi::OverlayItem arc; arc.kind = abi::OverlayKind::Polyline; arc.color = abi::OverlayColor::Info;
            constexpr int kArcSeg = 64;
            for (int k = 0; k <= kArcSeg; ++k) {
                const double dTheta = dA0 + dSpanDeg * kDegToRad * (static_cast<double>(k) / kArcSeg);
                arc.pts.push_back(QPointF(c.dCol + dR * std::cos(dTheta), c.dRow - dR * std::sin(dTheta)));
            }
            ovPath.push_back(arc);
        }

        // ================= 2. 句柄缓存（动机与收益见 .h 的注释）=================
        const QString strInterpQ = m_params.interpolation();
        bool bShapeSame = m_cache.bReady
                          && m_cache.vecMeasure.size() == static_cast<std::size_t>(nCount)
                          && m_cache.dLen1 == dLen1 && m_cache.dLen2 == dLen2
                          && m_cache.nWidth == nImgW && m_cache.nHeight == nImgH
                          && m_cache.strInterp == strInterpQ;
        if (bShapeSame) {
            for (int i = 0; i < nCount; ++i) {
                if (m_cache.vecPhi[static_cast<std::size_t>(i)] != vecPose[static_cast<std::size_t>(i)].dPhi) { bShapeSame = false; break; }
            }
        }
        const std::string strInterp = strInterpQ.toStdString();
        if (!bShapeSame) {
            m_cache.vecMeasure.clear();
            m_cache.vecRow.assign(static_cast<std::size_t>(nCount), 0.0);
            m_cache.vecCol.assign(static_cast<std::size_t>(nCount), 0.0);
            m_cache.vecPhi.assign(static_cast<std::size_t>(nCount), 0.0);
            m_cache.vecMeasure.reserve(static_cast<std::size_t>(nCount));
            for (int i = 0; i < nCount; ++i) {
                const CaliperPose& ps = vecPose[static_cast<std::size_t>(i)];
                m_cache.vecMeasure.emplace_back(ps.dRow, ps.dCol, ps.dPhi, dLen1, dLen2, nImgW, nImgH, strInterp.c_str());
                m_cache.vecRow[static_cast<std::size_t>(i)] = ps.dRow;
                m_cache.vecCol[static_cast<std::size_t>(i)] = ps.dCol;
                m_cache.vecPhi[static_cast<std::size_t>(i)] = ps.dPhi;
            }
            m_cache.dLen1 = dLen1; m_cache.dLen2 = dLen2;
            m_cache.nWidth = nImgW; m_cache.nHeight = nImgH;
            m_cache.strInterp = strInterpQ;
            m_cache.bReady = true;
        } else {
            for (int i = 0; i < nCount; ++i) {
                const std::size_t k = static_cast<std::size_t>(i);
                if (m_cache.vecRow[k] != vecPose[k].dRow || m_cache.vecCol[k] != vecPose[k].dCol) {
                    m_cache.vecMeasure[k].TranslateMeasure(vecPose[k].dRow, vecPose[k].dCol);
                    m_cache.vecRow[k] = vecPose[k].dRow;
                    m_cache.vecCol[k] = vecPose[k].dCol;
                }
            }
        }

        // ================= 3. 逐个量测 =================
        const std::string strTransition = m_params.transition().toStdString();
        const bool bStrongestEdge = m_params.edgeSelect() == QStringLiteral("strongest");
        const char* szPosSelect = bStrongestEdge ? "all"
                                                 : (m_params.edgeSelect() == QStringLiteral("last") ? "last" : "first");
        const char* szPairSelect = m_params.pairSelect() == QStringLiteral("first") ? "first"
                                  : m_params.pairSelect() == QStringLiteral("last") ? "last" : "all";
        std::vector<CaliperHit> vecHit(static_cast<std::size_t>(nCount));
        for (int i = 0; i < nCount; ++i) {
            const std::size_t k = static_cast<std::size_t>(i);
            const CaliperPose& ps = vecPose[k];
            // 中心出图的卡尺直接跳过：HALCON 在中心出图时会抛 #3022，而「阵列的一头探出了画面」
            // 是**正常业务情形**（零件偏了、路径给长了），不该让整个节点变成故障色。
            // 判据与八个带 ROI 的算子同一条（矩形必含自身中心，中心在图内已蕴含 ROI 与图有交集）
            if (centerOutsideImage(ps.dRow, ps.dCol, dImgW, dImgH)) continue;
            HalconCpp::HTuple r1, c1, a1, r2, c2, a2, intra, inter, posDist;
            if (bPos) {
                m_cache.vecMeasure[k].MeasurePos(img, m_params.sigma(), m_params.threshold(),
                                                 strTransition.c_str(), szPosSelect, &r1, &c1, &a1, &posDist);
                if (a1.Length() == 0) continue;
                Hlong nPick = 0;
                // 「最强」HALCON 的 Select 里没有这一档：先用 all 取回全部边再按 |Amplitude| 自己挑。
                // 严格大于 ⇒ 并列时保留先出现的那条（与单卡尺同一条约定）
                if (bStrongestEdge) {
                    for (Hlong j = 1; j < a1.Length(); ++j)
                        if (std::abs(a1[j].D()) > std::abs(a1[nPick].D())) nPick = j;
                }
                // 有符号位置：把「卡尺中心→边」这个向量投影到量测方向。取投影而不是欧氏距离，
                // 才分得出边在路径的哪一侧——量轮廓起伏/跳动时这个符号就是全部信息。
                // 量测方向是 (−sinφ, cosφ)（与 rect2 的主轴同义，扫描从 t=−Length1 走到 +Length1），
                // 所以行分量取**负**号。写成 +sin 会让符号整体反过来，而且在 φ=0 时看不出来——
                // 阵列里大多数卡尺都带角度，这种错只有用带角度的用例才照得出（见 TestCaliperArray ③）
                vecHit[k].dValue = (c1[nPick].D() - ps.dCol) * std::cos(ps.dPhi)
                                 - (r1[nPick].D() - ps.dRow) * std::sin(ps.dPhi);
                vecHit[k].dRow = r1[nPick].D();
                vecHit[k].dCol = c1[nPick].D();
            } else {
                m_cache.vecMeasure[k].MeasurePairs(img, m_params.sigma(), m_params.threshold(),
                                                   strTransition.c_str(), szPairSelect,
                                                   &r1, &c1, &a1, &r2, &c2, &a2, &intra, &inter);
                if (intra.Length() == 0) continue;
                Hlong nPick = 0;
                if (m_params.pairSelect() == QStringLiteral("widest")) {
                    for (Hlong j = 1; j < intra.Length(); ++j)
                        if (intra[j].D() > intra[nPick].D()) nPick = j;
                }
                vecHit[k].dValue = intra[nPick].D();
                vecHit[k].dRow = r1[nPick].D(); vecHit[k].dCol = c1[nPick].D();
                vecHit[k].dRow2 = r2[nPick].D(); vecHit[k].dCol2 = c2[nPick].D();
            }
        }

        // ================= 4. 统计 =================
        QVariantList lstValues, lstRows, lstCols;
        double dMin = dNaN, dMax = dNaN, dSum = 0.0, dSumSq = 0.0;
        int nHit = 0;
        for (const CaliperHit& h : vecHit) {
            // 列表长度恒等于卡尺个数、没量到的位置留 NaN（不压缩）：下游要按下标定位「第几个出了问题」
            lstValues.push_back(h.dValue);
            lstRows.push_back(h.dRow);
            lstCols.push_back(h.dCol);
            if (std::isnan(h.dValue)) continue;
            if (nHit == 0 || h.dValue < dMin) dMin = h.dValue;
            if (nHit == 0 || h.dValue > dMax) dMax = h.dValue;
            dSum += h.dValue;
            dSumSq += h.dValue * h.dValue;
            ++nHit;
        }
        const double dMean = nHit > 0 ? dSum / nHit : dNaN;
        const double dRange = nHit > 0 ? dMax - dMin : dNaN;
        // 总体标准差（不是样本）：这里的 N 个读数是「这一条路径上的全部测点」而不是从更大总体里抽的样，
        // 用总体式才与「极差」同一口径。nHit<2 时标准差没有意义，留 NaN 而不是 0
        double dStdDev = dNaN;
        if (nHit >= 2) {
            const double dVar = dSumSq / nHit - dMean * dMean;
            dStdDev = dVar > 0.0 ? std::sqrt(dVar) : 0.0;
        }

        // ================= 5. 判定 =================
        // 20260913 ZJH 四条合起来才是完整的均匀性口径：两条限极值、极差限离散度、个数限覆盖率。
        // 注意「最小值」这一行判的是**下限**、「最大值」判的是**上限**——各自只挂一边，
        // 挂两边会让面板上出现「最小值 12.3 / 10.0–20.0 ✓」这种看着像但其实没在判的行
        const bool bMinOk = nHit > 0 && abi::CheckItem::inRange(dMin, m_params.valueMin(), 1e9);
        const bool bMaxOk = nHit > 0 && abi::CheckItem::inRange(dMax, -1e9, m_params.valueMax());
        const bool bRangeOk = nHit > 0 && abi::CheckItem::inRange(dRange, -1e9, m_params.rangeMax());
        const bool bCountOk = m_params.countMin() <= 0 || nHit >= m_params.countMin();
        const bool bOk = bMinOk && bMaxOk && bRangeOk && bCountOk;

        table.setScalar(ctx.strNode, QStringLiteral("values"), lstValues);
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);
        table.setScalar(ctx.strNode, QStringLiteral("count"), {nHit});
        table.setScalar(ctx.strNode, QStringLiteral("min"), {dMin});
        table.setScalar(ctx.strNode, QStringLiteral("max"), {dMax});
        table.setScalar(ctx.strNode, QStringLiteral("mean"), {dMean});
        table.setScalar(ctx.strNode, QStringLiteral("range"), {dRange});
        table.setScalar(ctx.strNode, QStringLiteral("stdDev"), {dStdDev});

        QVector<abi::CheckItem> items;
        auto addItem = [&](const QString& strName, const char* szField, double dValue, double dLo, double dHi, bool bItemOk) {
            abi::CheckItem it;
            it.strName = strName;
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QLatin1String(szField));
            it.dValue = dValue; it.dMin = dLo; it.dMax = dHi;
            it.strUnit = QStringLiteral("px"); it.bOk = bItemOk;
            items.push_back(it);
        };
        addItem(QStringLiteral("最小值"), "min", dMin, m_params.valueMin(), 1e9, bMinOk);
        addItem(QStringLiteral("最大值"), "max", dMax, -1e9, m_params.valueMax(), bMaxOk);
        addItem(QStringLiteral("极差"), "range", dRange, -1e9, m_params.rangeMax(), bRangeOk);
        {
            abi::CheckItem it;
            it.strName = QStringLiteral("量到个数");
            it.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
            it.dValue = static_cast<double>(nHit);
            it.dMin = m_params.countMin() > 0 ? static_cast<double>(m_params.countMin()) : -1e9;
            it.dMax = 1e9;
            it.strUnit = QStringLiteral("个"); it.bOk = bCountOk;
            items.push_back(it);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(items));

        // ================= 6. 叠加 =================
        QVector<abi::OverlayItem> ov = ovPath;
        if (nCount <= m_params.maxOverlay()) {
            for (int i = 0; i < nCount; ++i) {
                const std::size_t k = static_cast<std::size_t>(i);
                ov.push_back(rectOverlay(vecPose[k].dRow, vecPose[k].dCol, vecPose[k].dPhi, dLen1, dLen2));
                if (std::isnan(vecHit[k].dValue)) continue;
                // 20260913 ZJH 每个卡尺**按自己的读数**取色，不跟整体判定走：阵列的价值就在于
                // 「哪几处不合格」一眼可见，全体同色等于把这个信息丢掉（这与单卡尺/斑点那种
                // 「整体判定决定颜色」的约定有意不同——那里只有一个读数，没有"哪一处"可言）
                const bool bThisOk = abi::CheckItem::inRange(vecHit[k].dValue, m_params.valueMin(), m_params.valueMax());
                const abi::OverlayColor color = bThisOk ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                abi::OverlayItem mark; mark.kind = abi::OverlayKind::Polyline; mark.color = color;
                if (!bPos && !std::isnan(vecHit[k].dRow2)) {
                    mark.pts = {QPointF(vecHit[k].dCol, vecHit[k].dRow), QPointF(vecHit[k].dCol2, vecHit[k].dRow2)};
                } else {
                    // 单边模式：在量到的边上画一个小十字的横杠，长度取卡尺半宽
                    const double dBx = dLen2 * std::sin(vecPose[k].dPhi), dBy = dLen2 * std::cos(vecPose[k].dPhi);
                    mark.pts = {QPointF(vecHit[k].dCol - dBx, vecHit[k].dRow - dBy),
                                QPointF(vecHit[k].dCol + dBx, vecHit[k].dRow + dBy)};
                }
                ov.push_back(mark);
            }
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        if (nHit == 0) {
            ctx.strError = QCoreApplication::translate("CaliperArrayTool", "%1 个卡尺一处也没量到（threshold=%2）：检查阈值、搜索半长与路径位置")
                               .arg(nCount).arg(m_params.threshold());
        } else if (!bOk) {
            ctx.strError = QCoreApplication::translate("CaliperArrayTool", "阵列不合格：量到 %1/%2，最小 %3、最大 %4、极差 %5")
                               .arg(nHit).arg(nCount)
                               .arg(dMin, 0, 'f', 3).arg(dMax, 0, 'f', 3).arg(dRange, 0, 'f', 3);
        }
        return abi::ToolStatus::Ok;   // 量不到是业务结果，不是设备故障
    } catch (HalconCpp::HException& e) {
        // 句柄状态不明就作废缓存，下一轮全部重建（与单卡尺 A2-T2 同一条纪律）
        m_cache.bReady = false;
        m_cache.vecMeasure.clear();
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
}

}   // namespace quartz::tools
