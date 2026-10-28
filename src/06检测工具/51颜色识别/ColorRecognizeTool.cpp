// 20261021 ZJH Q16c-P1（设计 R1，取舍 C-a / C-b / C-c / C-h）：颜色识别——彩图转 YUV，只用亮度归一化的 U / V（抗光照）；
// 识别框按格等分，每格网格取样，每个像素归到分数最高且 ≥ minScore 的颜色类，一格的颜色 = 归得最多的那一类（占比 < minRatio 记 unknown）
#include "ColorRecognizeTool.h"
#include "ToolHelpers.h"   // 20261021 ZJH field / listField / placeRect1Roi / rectOverlay / centerOutsideImage / halconErrorText
#include "CheckItem.h"
#include "Overlay.h"
#include <HalconCpp.h>
#include <QCoreApplication>   // 20261021 ZJH 界面文字的翻译
#include <QMetaType>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace quartz::tools {

namespace {
constexpr Hlong kCellSamplesMax = 40000;   // 20261021 ZJH 每格最多取这么多个点（大框按网格抽样，免得逐像素拖慢节拍）
const QString kUnknown = QStringLiteral("unknown");   // 20261021 ZJH 认不出（同 MERLIC 的字面）

// 20261021 ZJH 一格的识别结果
struct CellResult {
    QString strColor = kUnknown;                                   // 20261021 ZJH 颜色名（认不出 = unknown）
    double  dScore = 0.0;                                          // 20261021 ZJH 赢的那一类像素的平均分数（认不出 = 0）
    double  dRatio = 0.0;                                          // 20261021 ZJH 赢的那一类像素占比
    double  dRow = std::numeric_limits<double>::quiet_NaN();       // 20261021 ZJH 格中心
    double  dCol = std::numeric_limits<double>::quiet_NaN();
};

// 20261021 ZJH 识别一格：pU / pV 是格里取样点的 U / V；返回结果（不含中心）
CellResult classifyCell(const std::vector<double>& vecU, const std::vector<double>& vecV, const QVector<abi::ColorClass>& vecClasses,
                        double dMinScore, double dMinRatio, double dNoise) {
    CellResult r;   // 20261021 ZJH 缺省 unknown
    const std::size_t nPts = vecU.size();   // 20261021 ZJH 取样点数
    if (nPts == 0 || vecClasses.isEmpty()) return r;
    std::vector<double> vecCount(static_cast<std::size_t>(vecClasses.size()), 0.0);   // 20261021 ZJH 各类归到的点数
    std::vector<double> vecScoreSum(static_cast<std::size_t>(vecClasses.size()), 0.0);   // 20261021 ZJH 各类分数和
    for (std::size_t i = 0; i < nPts; ++i) {   // 20261021 ZJH 每个点归到分数最高且过门槛的类
        int nBest = -1;
        double dBest = dMinScore;
        for (int k = 0; k < vecClasses.size(); ++k) {
            const double p = abi::colorScore(vecClasses[k], vecU[i], vecV[i], dNoise);
            if (p >= dBest && (nBest < 0 || p > dBest)) {
                dBest = p;
                nBest = k;
            }
        }
        if (nBest < 0) continue;   // 20261021 ZJH 哪类都不像：不归类
        vecCount[static_cast<std::size_t>(nBest)] += 1.0;
        vecScoreSum[static_cast<std::size_t>(nBest)] += dBest;
    }
    const auto it = std::max_element(vecCount.begin(), vecCount.end());   // 20261021 ZJH 归得最多的类
    const std::size_t k = static_cast<std::size_t>(it - vecCount.begin());
    r.dRatio = *it / static_cast<double>(nPts);
    if (*it <= 0.0 || r.dRatio < dMinRatio) return r;   // 20261021 ZJH 占比不够：unknown（占比照报）
    r.strColor = vecClasses[static_cast<int>(k)].strName;
    r.dScore = vecScoreSum[k] / *it;
    return r;
}
}   // namespace

QVector<abi::FieldDesc> ColorRecognizeTool::outputFields() const {
    return {field("color", "颜色", QMetaType::QString), field("score", "分数", QMetaType::Double), field("ratio", "归类占比", QMetaType::Double),
            listField("colors", "各格颜色", QMetaType::QString, "", "cell"), listField("scores", "各格分数", QMetaType::Double, "", "cell"),
            listField("ratios", "各格占比", QMetaType::Double, "", "cell"), listField("rows", "格中心行", QMetaType::Double, "px", "cell"),
            listField("cols", "格中心列", QMetaType::Double, "px", "cell"), field("sequence", "颜色序列", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

abi::ToolStatus ColorRecognizeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    // 20261021 ZJH 每轮开头全部输出预清（提前返回时不留上一轮的结果）
    table.setScalar(ctx.strNode, QStringLiteral("color"), {QString()});
    table.setScalar(ctx.strNode, QStringLiteral("score"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("ratio"), {dNaN});
    for (const char* szKey : {"colors", "scores", "ratios", "rows", "cols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("sequence"), {QString()});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    if (!table.hasImage(m_params.imageFrom())) {   // 20261021 ZJH 没接图：接线错误
        ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;
    }
    if (m_params.classes().isEmpty()) {   // 20261021 ZJH 还没教颜色：配置没做完
        ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "还没教颜色：属性里填颜色名，开「取样」单击一块颜色");
        return abi::ToolStatus::BadInput;
    }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        if (img.CountChannels().L() < 3) {   // 20261021 ZJH 只认彩图（同 39颜色提取）
            ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "颜色识别要彩色图（三通道）：图像源别开「转灰度」");
            return abi::ToolStatus::BadInput;
        }
        // 20261021 ZJH Q16c 评审 A-1：只认 8 位。trans_from_rgb 对 uint2 按 0–65535、对 real 不平移，色度的 128 平移、亮度下限与教颜色的散度门槛
        //   都是按 8 位定的——16 位 / 浮点彩图会静默算错
        const QString strType = QString::fromUtf8(img.GetImageType().S().Text());
        if (strType != QLatin1String("byte")) {
            ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "颜色识别要 8 位彩图（这张是 %1）：上游先用预处理第⑥段转 8 位").arg(strType);
            return abi::ToolStatus::BadInput;
        }
        const Hlong nImgW = img.Width().L(), nImgH = img.Height().L();
        const double dW = static_cast<double>(nImgW), dH = static_cast<double>(nImgH);
        // 20261021 ZJH ① 识别框过基准，按格等分（取舍 C-b）；每格夹到图的 domain 里（Q16c 评审 A-9：domain 外的像素没算过），
        //   大格按网格点抽样（Q16c 评审 A-2：先取全部点再抽又慢又占内存，按光栅步长抽也不均匀）
        const PlacedRect p = placeRect1Roi(m_params.roi(), ctx.hoBase);
        QVector<abi::OverlayItem> ov;   // 20261021 ZJH 叠加
        const int nCells = std::max(1, m_params.cells());
        const bool bRows = m_params.cellsAlongRows();
        const double dAlong = bRows ? p.dLen2 : p.dLen1;   // 20261021 ZJH 沿分格方向的半长
        // 20261021 ZJH 分格方向的单位向量（行, 列）：沿列向 = rect2 的主轴 (−sinφ, cosφ)；沿行向 = 副轴 (cosφ, sinφ)
        const double dDirR = bRows ? std::cos(p.dPhi) : -std::sin(p.dPhi);
        const double dDirC = bRows ? std::sin(p.dPhi) : std::cos(p.dPhi);
        const double dCellHalf = dAlong / nCells;   // 20261021 ZJH 每格沿分格方向的半长
        const HalconCpp::HRegion hoDomain = img.GetDomain();   // 20261021 ZJH 图的 domain
        QVector<CellResult> vecCells;                          // 20261021 ZJH 各格结果（先填几何）
        QVector<abi::OverlayItem> vecRects;                    // 20261021 ZJH 各格的框
        std::vector<HalconCpp::HRegion> vecSample(static_cast<std::size_t>(nCells));   // 20261021 ZJH 各格的取样点（空 = 格中心在图外）
        HalconCpp::HRegion hoUnion;                            // 20261021 ZJH 各格取样点的并集（只在这里转 YUV）
        hoUnion.GenEmptyRegion();
        for (int k = 0; k < nCells; ++k) {   // 20261021 ZJH 逐格定几何与取样点
            const double dOff = -dAlong + (2.0 * k + 1.0) * dCellHalf;   // 20261021 ZJH 格中心离框中心的距离
            CellResult cr;
            cr.dRow = p.dRow + dOff * dDirR;
            cr.dCol = p.dCol + dOff * dDirC;
            const double dLen1 = bRows ? p.dLen1 : dCellHalf;   // 20261021 ZJH 这一格的 rect2 半长（沿 φ）
            const double dLen2 = bRows ? dCellHalf : p.dLen2;   // 20261021 ZJH 半宽
            vecRects.push_back(rectOverlay(cr.dRow, cr.dCol, p.dPhi, dLen1, dLen2));
            if (!centerOutsideImage(cr.dRow, cr.dCol, dW, dH)) {   // 20261021 ZJH 格中心在图外：这一格 unknown（业务 NG），不取样
                HalconCpp::HRegion hoCell;
                hoCell.GenRectangle2(cr.dRow, cr.dCol, p.dPhi, dLen1, dLen2);
                hoCell = hoCell.Intersection(hoDomain);   // 20261021 ZJH 夹到 domain 里
                double dCr = 0.0, dCc = 0.0;
                const double dArea = static_cast<double>(hoCell.AreaCenter(&dCr, &dCc));   // 20261021 ZJH 格内像素数
                if (dArea > static_cast<double>(kCellSamplesMax)) {   // 20261021 ZJH 超上限：与步长 s 的网格点求交，约剩 kCellSamplesMax 个、横竖均匀
                    const Hlong nStep = static_cast<Hlong>(std::ceil(std::sqrt(dArea / static_cast<double>(kCellSamplesMax))));
                    HalconCpp::HRegion hoGrid;
                    hoGrid.GenGridRegion(nStep, nStep, "points", nImgW, nImgH);
                    hoCell = hoCell.Intersection(hoGrid);
                }
                vecSample[static_cast<std::size_t>(k)] = hoCell;
                hoUnion = hoUnion.Union2(hoCell);
            }
            vecCells.push_back(cr);
        }
        // 20261021 ZJH ② 只在各格取样点的并集里转 YUV（整幅转一遍在 20 MP 上白花几十毫秒），只留 U / V 与亮度 Y（取舍 C-h 归一化要用）
        HalconCpp::HImage hoY, hoU, hoV;
        double dUr = 0.0, dUc = 0.0;
        if (hoUnion.AreaCenter(&dUr, &dUc) > 0) {
            const HalconCpp::HImage imgSub = img.ReduceDomain(hoUnion);
            HalconCpp::HImage hoG, hoB;
            const HalconCpp::HImage hoR = imgSub.Decompose3(&hoG, &hoB);
            hoY = hoR.TransFromRgb(hoG, hoB, &hoU, &hoV, "yuv");   // 20261021 ZJH 亮度 Y 是返回值
        }
        // 20261021 ZJH ③ 逐格取点分类
        for (int k = 0; k < nCells; ++k) {
            CellResult& cr = vecCells[k];
            const HalconCpp::HRegion& hoCell = vecSample[static_cast<std::size_t>(k)];
            HalconCpp::HTuple htR, htC;
            if (hoCell.IsInitialized()) hoCell.GetRegionPoints(&htR, &htC);   // 20261021 ZJH 没取样的格（图外）留空
            if (htR.Length() > 0) {
                const HalconCpp::HTuple htY = hoY.GetGrayval(htR, htC);   // 20261021 ZJH 这些点的 Y（一次批量读）
                const HalconCpp::HTuple htU = hoU.GetGrayval(htR, htC);   // 20261021 ZJH U
                const HalconCpp::HTuple htV = hoV.GetGrayval(htR, htC);   // 20261021 ZJH V
                std::vector<double> vecU(static_cast<std::size_t>(htU.Length())), vecV(static_cast<std::size_t>(htV.Length()));
                for (Hlong i = 0; i < htU.Length(); ++i) {   // 20261021 ZJH 亮度归一化的色度（取舍 C-h，与教颜色同一口径）
                    abi::chromaOf(htY[i].D(), htU[i].D(), htV[i].D(), &vecU[static_cast<std::size_t>(i)], &vecV[static_cast<std::size_t>(i)]);
                }
                const CellResult r = classifyCell(vecU, vecV, m_params.classes(), m_params.minScore(), m_params.minRatio(), m_params.noiseAug());
                cr.strColor = r.strColor;
                cr.dScore = r.dScore;
                cr.dRatio = r.dRatio;
            }
            abi::OverlayItem itRect = vecRects[k];
            itRect.color = cr.strColor == kUnknown ? abi::OverlayColor::Ng : abi::OverlayColor::Ok;   // 20261021 ZJH 认出 = 绿、unknown = 红
            ov.push_back(itRect);
            if (m_params.showName()) {   // 20261021 ZJH 格中心写颜色名
                abi::OverlayItem itText;
                itText.kind = abi::OverlayKind::Text;
                itText.color = itRect.color;
                itText.pts = {QPointF(cr.dCol, cr.dRow)};
                itText.strText = cr.strColor;
                ov.push_back(itText);
            }
        }
        // 20261021 ZJH ③ 输出
        QVariantList lstColors, lstScores, lstRatios, lstRows, lstCols;
        QStringList lstSeq;
        for (const CellResult& c : vecCells) {
            lstColors << c.strColor;
            lstScores << c.dScore;
            lstRatios << c.dRatio;
            lstRows << c.dRow;
            lstCols << c.dCol;
            lstSeq << c.strColor;
        }
        table.setScalar(ctx.strNode, QStringLiteral("color"), {vecCells.first().strColor});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {vecCells.first().dScore});
        table.setScalar(ctx.strNode, QStringLiteral("ratio"), {vecCells.first().dRatio});
        table.setScalar(ctx.strNode, QStringLiteral("colors"), lstColors);
        table.setScalar(ctx.strNode, QStringLiteral("scores"), lstScores);
        table.setScalar(ctx.strNode, QStringLiteral("ratios"), lstRatios);
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);
        const QString strSeq = lstSeq.join(QLatin1Char(','));
        table.setScalar(ctx.strNode, QStringLiteral("sequence"), {strSeq});
        // 20261021 ZJH ④ 判定：期望为空 → 每格都要认出；否则逐格比（* 不管），格数要对上
        const QStringList lstExpect = m_params.expect();
        int nMatched = 0;   // 20261021 ZJH 对上的格数
        for (int k = 0; k < vecCells.size(); ++k) {
            const QString& strGot = vecCells[k].strColor;
            bool bCell = strGot != kUnknown;   // 20261021 ZJH 没有期望：认出就算
            if (!lstExpect.isEmpty()) bCell = k < lstExpect.size() && (lstExpect[k] == QStringLiteral("*") || lstExpect[k] == strGot);
            if (bCell) ++nMatched;
        }
        const bool bCountOk = lstExpect.isEmpty() || lstExpect.size() == vecCells.size();   // 20261021 ZJH 期望的格数要对上
        const bool bOk = bCountOk && nMatched == vecCells.size();
        abi::CheckItem it;
        it.strName = vecCells.size() == 1 ? QStringLiteral("颜色") : QStringLiteral("颜色序列");
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, vecCells.size() == 1 ? QStringLiteral("color") : QStringLiteral("sequence"));
        it.dValue = nMatched;                                       // 20261021 ZJH 对上的格数
        it.dMin = static_cast<double>(vecCells.size());             // 20261021 ZJH 要全部对上
        it.dMax = 1e9;
        it.bOk = bOk;
        if (!bCountOk) {
            it.strNote = QCoreApplication::translate("ColorRecognizeTool", "期望写了 %1 格、框分了 %2 格").arg(lstExpect.size()).arg(vecCells.size());
        } else if (!bOk) {
            it.strNote = QCoreApplication::translate("ColorRecognizeTool", "看到：%1").arg(strSeq);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({it}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20261021 ZJH 原文后补出错的算子名（同其它算子）
        return abi::ToolStatus::Failed;
    }
}

}
