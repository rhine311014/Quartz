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
    double  dCol = std::numeric_limits<double>::quiet_NaN();       // 20261031 ZJH 格中心列
};

// 20261021 ZJH 识别一格：pU / pV 是格里取样点的 U / V；返回结果（不含中心）
CellResult classifyCell(const std::vector<double>& vecU, const std::vector<double>& vecV, const QVector<abi::ColorClass>& vecClasses,
                        double dMinScore, double dMinRatio, double dNoise) {
    CellResult r;   // 20261021 ZJH 缺省 unknown
    const std::size_t nPts = vecU.size();   // 20261021 ZJH 取样点数
    if (nPts == 0 || vecClasses.isEmpty()) return r;  // 20261031 ZJH 没点或没颜色类：unknown
    std::vector<double> vecCount(static_cast<std::size_t>(vecClasses.size()), 0.0);   // 20261021 ZJH 各类归到的点数
    std::vector<double> vecScoreSum(static_cast<std::size_t>(vecClasses.size()), 0.0);   // 20261021 ZJH 各类分数和
    for (std::size_t i = 0; i < nPts; ++i) {   // 20261021 ZJH 每个点归到分数最高且过门槛的类
        int nBest = -1;                        // 20261031 ZJH 归到哪一类，-1 = 都不像
        double dBest = dMinScore;              // 20261031 ZJH 至少要过分数下限
        // 20261031 ZJH 逐类算分
        for (int k = 0; k < vecClasses.size(); ++k) {
            const double p = abi::colorScore(vecClasses[k], vecU[i], vecV[i], dNoise);  // 20261031 ZJH 这一点对第 k 类的分数（含噪声扩展）
            // 20261031 ZJH 过门槛且严格更高才换，分数相同时留排在前面的那一类
            if (p >= dBest && (nBest < 0 || p > dBest)) {
                dBest = p;  // 20261031 ZJH 记下更高的分数
                nBest = k;  // 20261031 ZJH 记下这一类
            }
        }
        if (nBest < 0) continue;   // 20261021 ZJH 哪类都不像：不归类
        vecCount[static_cast<std::size_t>(nBest)] += 1.0;                 // 20261031 ZJH 这一类的点数加 1
        vecScoreSum[static_cast<std::size_t>(nBest)] += dBest;            // 20261031 ZJH 累加分数
    }
    const auto it = std::max_element(vecCount.begin(), vecCount.end());   // 20261021 ZJH 归得最多的类
    const std::size_t k = static_cast<std::size_t>(it - vecCount.begin());  // 20261031 ZJH 赢的那一类的下标
    r.dRatio = *it / static_cast<double>(nPts);         // 20261031 ZJH 赢的那一类占全部点的比例
    if (*it <= 0.0 || r.dRatio < dMinRatio) return r;   // 20261021 ZJH 占比不够：unknown（占比照报）
    r.strColor = vecClasses[static_cast<int>(k)].strName;                   // 20261031 ZJH 认出：取类名
    r.dScore = vecScoreSum[k] / *it;                    // 20261031 ZJH 这一类点的平均分数
    return r;  // 20261031 ZJH 交回结果
}
}   // namespace

// 20261031 ZJH 本节点输出的字段：首格的颜色、分数、占比，各格列表与颜色序列，以及判定、检查项、叠加
QVector<abi::FieldDesc> ColorRecognizeTool::outputFields() const {
    // 20261031 ZJH 各格列表同属 cell 轴，同序等长
    return {field("color", "颜色", QMetaType::QString), field("score", "分数", QMetaType::Double), field("ratio", "归类占比", QMetaType::Double),
            listField("colors", "各格颜色", QMetaType::QString, "", "cell"), listField("scores", "各格分数", QMetaType::Double, "", "cell"),
            listField("ratios", "各格占比", QMetaType::Double, "", "cell"), listField("rows", "格中心行", QMetaType::Double, "px", "cell"),
            listField("cols", "格中心列", QMetaType::Double, "px", "cell"), field("sequence", "颜色序列", QMetaType::QString),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap),
            listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}

// 20261031 ZJH 每帧运行：识别框过基准按格等分，每格取样算亮度归一化的色度、逐点归类，归得最多的一类就是这格的颜色，再与期望比
abi::ToolStatus ColorRecognizeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 没量到的数值统一写 NaN
    // 20261021 ZJH 每轮开头全部输出预清（提前返回时不留上一轮的结果）
    table.setScalar(ctx.strNode, QStringLiteral("color"), {QString()});
    table.setScalar(ctx.strNode, QStringLiteral("score"), {dNaN});  // 20261031 ZJH 分数置 NaN
    table.setScalar(ctx.strNode, QStringLiteral("ratio"), {dNaN});  // 20261031 ZJH 占比置 NaN
    // 20261031 ZJH 五个逐格列表清空
    for (const char* szKey : {"colors", "scores", "ratios", "rows", "cols"}) table.setScalar(ctx.strNode, QLatin1String(szKey), {});
    table.setScalar(ctx.strNode, QStringLiteral("sequence"), {QString()});  // 20261031 ZJH 颜色序列清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});    // 20261031 ZJH 判定先写不合格
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});      // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});    // 20261031 ZJH 叠加清空
    if (!table.hasImage(m_params.imageFrom())) {   // 20261021 ZJH 没接图：接线错误
        // 20261031 ZJH 报缺哪张图
        ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "没有输入图：%1").arg(m_params.imageFrom());
        return abi::ToolStatus::BadInput;          // 20261031 ZJH 接线错误
    }
    if (m_params.classes().isEmpty()) {   // 20261021 ZJH 还没教颜色：配置没做完
        // 20261031 ZJH 报还没教颜色，并说怎么教
        ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "还没教颜色：属性里填颜色名，开「取样」单击一块颜色");
        return abi::ToolStatus::BadInput;  // 20261031 ZJH 按输入不全报
    }
    try {  // 20261031 ZJH HALCON 运算可能抛异常，在末尾统一接
        const HalconCpp::HImage img = table.image(m_params.imageFrom());  // 20261031 ZJH 取输入图
        if (img.CountChannels().L() < 3) {   // 20261021 ZJH 只认彩图（同 39颜色提取）
            // 20261031 ZJH 报要三通道彩图
            ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "颜色识别要彩色图（三通道）：图像源别开「转灰度」");
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入不对
        }
        // 20261021 ZJH Q16c 评审 A-1：只认 8 位。trans_from_rgb 对 uint2 按 0–65535、对 real 不平移，色度的 128 平移、亮度下限与教颜色的散度门槛
        //   都是按 8 位定的——16 位 / 浮点彩图会静默算错
        const QString strType = QString::fromUtf8(img.GetImageType().S().Text());
        // 20261031 ZJH 不是 8 位
        if (strType != QLatin1String("byte")) {
            // 20261031 ZJH 报像素类型，提示先转 8 位
            ctx.strError = QCoreApplication::translate("ColorRecognizeTool", "颜色识别要 8 位彩图（这张是 %1）：上游先用预处理第⑥段转 8 位").arg(strType);
            return abi::ToolStatus::BadInput;  // 20261031 ZJH 输入不对
        }
        const Hlong nImgW = img.Width().L(), nImgH = img.Height().L();  // 20261031 ZJH 图宽高
        const double dW = static_cast<double>(nImgW), dH = static_cast<double>(nImgH);  // 20261031 ZJH 转成浮点，判出图用
        // 20261021 ZJH ① 识别框过基准，按格等分（取舍 C-b）；每格夹到图的 domain 里（Q16c 评审 A-9：domain 外的像素没算过），
        //   大格按网格点抽样（Q16c 评审 A-2：先取全部点再抽又慢又占内存，按光栅步长抽也不均匀）
        const PlacedRect p = placeRect1Roi(m_params.roi(), ctx.hoBase);
        QVector<abi::OverlayItem> ov;   // 20261021 ZJH 叠加
        const int nCells = std::max(1, m_params.cells());  // 20261031 ZJH 格数至少 1
        const bool bRows = m_params.cellsAlongRows();      // 20261031 ZJH 是不是竖排
        const double dAlong = bRows ? p.dLen2 : p.dLen1;   // 20261021 ZJH 沿分格方向的半长
        // 20261021 ZJH 分格方向的单位向量（行, 列）：沿列向 = rect2 的主轴 (−sinφ, cosφ)；沿行向 = 副轴 (cosφ, sinφ)
        const double dDirR = bRows ? std::cos(p.dPhi) : -std::sin(p.dPhi);
        const double dDirC = bRows ? std::sin(p.dPhi) : std::cos(p.dPhi);  // 20261031 ZJH 列分量（与上一行合成单位向量）
        const double dCellHalf = dAlong / nCells;   // 20261021 ZJH 每格沿分格方向的半长
        const HalconCpp::HRegion hoDomain = img.GetDomain();   // 20261021 ZJH 图的 domain
        QVector<CellResult> vecCells;                          // 20261021 ZJH 各格结果（先填几何）
        QVector<abi::OverlayItem> vecRects;                    // 20261021 ZJH 各格的框
        std::vector<HalconCpp::HRegion> vecSample(static_cast<std::size_t>(nCells));   // 20261021 ZJH 各格的取样点（空 = 格中心在图外）
        HalconCpp::HRegion hoUnion;                            // 20261021 ZJH 各格取样点的并集（只在这里转 YUV）
        hoUnion.GenEmptyRegion();            // 20261031 ZJH 并集从空区域开始
        for (int k = 0; k < nCells; ++k) {   // 20261021 ZJH 逐格定几何与取样点
            const double dOff = -dAlong + (2.0 * k + 1.0) * dCellHalf;   // 20261021 ZJH 格中心离框中心的距离
            CellResult cr;                   // 20261031 ZJH 这一格的结果，先填中心
            cr.dRow = p.dRow + dOff * dDirR;                    // 20261031 ZJH 格中心行
            cr.dCol = p.dCol + dOff * dDirC;                    // 20261031 ZJH 格中心列
            const double dLen1 = bRows ? p.dLen1 : dCellHalf;   // 20261021 ZJH 这一格的 rect2 半长（沿 φ）
            const double dLen2 = bRows ? dCellHalf : p.dLen2;   // 20261021 ZJH 半宽
            // 20261031 ZJH 这一格的框叠加（配色等判完再定）
            vecRects.push_back(rectOverlay(cr.dRow, cr.dCol, p.dPhi, dLen1, dLen2));
            if (!centerOutsideImage(cr.dRow, cr.dCol, dW, dH)) {   // 20261021 ZJH 格中心在图外：这一格 unknown（业务 NG），不取样
                HalconCpp::HRegion hoCell;                // 20261031 ZJH 这一格的旋转矩形区域
                hoCell.GenRectangle2(cr.dRow, cr.dCol, p.dPhi, dLen1, dLen2);              // 20261031 ZJH 按格中心、角度与半长半宽生成
                hoCell = hoCell.Intersection(hoDomain);   // 20261021 ZJH 夹到 domain 里
                double dCr = 0.0, dCc = 0.0;              // 20261031 ZJH 面积中心（不用）
                const double dArea = static_cast<double>(hoCell.AreaCenter(&dCr, &dCc));   // 20261021 ZJH 格内像素数
                if (dArea > static_cast<double>(kCellSamplesMax)) {   // 20261021 ZJH 超上限：与步长 s 的网格点求交，约剩 kCellSamplesMax 个、横竖均匀
                    // 20261031 ZJH 网格步长：面积除以上限再开方，向上取整
                    const Hlong nStep = static_cast<Hlong>(std::ceil(std::sqrt(dArea / static_cast<double>(kCellSamplesMax))));
                    HalconCpp::HRegion hoGrid;                        // 20261031 ZJH 网格点区域
                    hoGrid.GenGridRegion(nStep, nStep, "points", nImgW, nImgH);  // 20261031 ZJH 整幅图上按步长生成网格点
                    hoCell = hoCell.Intersection(hoGrid);                        // 20261031 ZJH 只留格里的网格点
                }
                vecSample[static_cast<std::size_t>(k)] = hoCell;                 // 20261031 ZJH 记下这一格的取样点
                hoUnion = hoUnion.Union2(hoCell);  // 20261031 ZJH 并进总取样区域
            }
            vecCells.push_back(cr);                // 20261031 ZJH 这一格入表
        }
        // 20261021 ZJH ② 只在各格取样点的并集里转 YUV（整幅转一遍在 20 MP 上白花几十毫秒），只留 U / V 与亮度 Y（取舍 C-h 归一化要用）
        HalconCpp::HImage hoY, hoU, hoV;
        double dUr = 0.0, dUc = 0.0;  // 20261031 ZJH 面积中心（不用）
        // 20261031 ZJH 有取样点才转换
        if (hoUnion.AreaCenter(&dUr, &dUc) > 0) {
            const HalconCpp::HImage imgSub = img.ReduceDomain(hoUnion);  // 20261031 ZJH 只保留取样点的图
            HalconCpp::HImage hoG, hoB;  // 20261031 ZJH 绿、蓝通道
            const HalconCpp::HImage hoR = imgSub.Decompose3(&hoG, &hoB);  // 20261031 ZJH 拆三个通道，返回红通道
            hoY = hoR.TransFromRgb(hoG, hoB, &hoU, &hoV, "yuv");   // 20261021 ZJH 亮度 Y 是返回值
        }
        // 20261021 ZJH ③ 逐格取点分类
        for (int k = 0; k < nCells; ++k) {
            CellResult& cr = vecCells[k];  // 20261031 ZJH 这一格的结果
            const HalconCpp::HRegion& hoCell = vecSample[static_cast<std::size_t>(k)];  // 20261031 ZJH 这一格的取样点
            HalconCpp::HTuple htR, htC;    // 20261031 ZJH 取样点的行列
            if (hoCell.IsInitialized()) hoCell.GetRegionPoints(&htR, &htC);   // 20261021 ZJH 没取样的格（图外）留空
            // 20261031 ZJH 有取样点才分类
            if (htR.Length() > 0) {
                const HalconCpp::HTuple htY = hoY.GetGrayval(htR, htC);   // 20261021 ZJH 这些点的 Y（一次批量读）
                const HalconCpp::HTuple htU = hoU.GetGrayval(htR, htC);   // 20261021 ZJH U
                const HalconCpp::HTuple htV = hoV.GetGrayval(htR, htC);   // 20261021 ZJH V
                // 20261031 ZJH 归一化色度的两组
                std::vector<double> vecU(static_cast<std::size_t>(htU.Length())), vecV(static_cast<std::size_t>(htV.Length()));
                for (Hlong i = 0; i < htU.Length(); ++i) {   // 20261021 ZJH 亮度归一化的色度（取舍 C-h，与教颜色同一口径）
                    // 20261031 ZJH 由 Y、U、V 算出与亮度无关的色度
                    abi::chromaOf(htY[i].D(), htU[i].D(), htV[i].D(), &vecU[static_cast<std::size_t>(i)], &vecV[static_cast<std::size_t>(i)]);
                }
                // 20261031 ZJH 按颜色类与门槛判这一格
                const CellResult r = classifyCell(vecU, vecV, m_params.classes(), m_params.minScore(), m_params.minRatio(), m_params.noiseAug());
                cr.strColor = r.strColor;  // 20261031 ZJH 颜色名
                cr.dScore = r.dScore;      // 20261031 ZJH 分数
                cr.dRatio = r.dRatio;      // 20261031 ZJH 占比
            }
            abi::OverlayItem itRect = vecRects[k];  // 20261031 ZJH 这一格的框
            itRect.color = cr.strColor == kUnknown ? abi::OverlayColor::Ng : abi::OverlayColor::Ok;   // 20261021 ZJH 认出 = 绿、unknown = 红
            ov.push_back(itRect);        // 20261031 ZJH 追加框
            if (m_params.showName()) {   // 20261021 ZJH 格中心写颜色名
                abi::OverlayItem itText;  // 20261031 ZJH 颜色名文字
                itText.kind = abi::OverlayKind::Text;  // 20261031 ZJH 文字类
                itText.color = itRect.color;           // 20261031 ZJH 与框同一配色
                itText.pts = {QPointF(cr.dCol, cr.dRow)};  // 20261031 ZJH 放在格中心
                itText.strText = cr.strColor;              // 20261031 ZJH 写颜色名
                ov.push_back(itText);                      // 20261031 ZJH 追加文字
            }
        }
        // 20261021 ZJH ③ 输出
        QVariantList lstColors, lstScores, lstRatios, lstRows, lstCols;
        QStringList lstSeq;  // 20261031 ZJH 颜色序列的各段
        // 20261031 ZJH 逐格收集到各列表
        for (const CellResult& c : vecCells) {
            lstColors << c.strColor;  // 20261031 ZJH 颜色
            lstScores << c.dScore;    // 20261031 ZJH 分数
            lstRatios << c.dRatio;    // 20261031 ZJH 占比
            lstRows << c.dRow;        // 20261031 ZJH 中心行
            lstCols << c.dCol;        // 20261031 ZJH 中心列
            lstSeq << c.strColor;     // 20261031 ZJH 序列一段
        }
        // 20261031 ZJH 单值输出取第 1 格
        table.setScalar(ctx.strNode, QStringLiteral("color"), {vecCells.first().strColor});
        table.setScalar(ctx.strNode, QStringLiteral("score"), {vecCells.first().dScore});  // 20261031 ZJH 第 1 格的分数
        table.setScalar(ctx.strNode, QStringLiteral("ratio"), {vecCells.first().dRatio});  // 20261031 ZJH 第 1 格的占比
        table.setScalar(ctx.strNode, QStringLiteral("colors"), lstColors);                 // 20261031 ZJH 写出各格颜色
        table.setScalar(ctx.strNode, QStringLiteral("scores"), lstScores);                 // 20261031 ZJH 写出各格分数
        table.setScalar(ctx.strNode, QStringLiteral("ratios"), lstRatios);                 // 20261031 ZJH 写出各格占比
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);                     // 20261031 ZJH 写出格中心行
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);                     // 20261031 ZJH 写出格中心列
        const QString strSeq = lstSeq.join(QLatin1Char(','));  // 20261031 ZJH 用逗号连成序列
        table.setScalar(ctx.strNode, QStringLiteral("sequence"), {strSeq});                // 20261031 ZJH 写出颜色序列
        // 20261021 ZJH ④ 判定：期望为空 → 每格都要认出；否则逐格比（* 不管），格数要对上
        const QStringList lstExpect = m_params.expect();
        int nMatched = 0;   // 20261021 ZJH 对上的格数
        // 20261031 ZJH 逐格比
        for (int k = 0; k < vecCells.size(); ++k) {
            const QString& strGot = vecCells[k].strColor;  // 20261031 ZJH 这一格认出的颜色
            bool bCell = strGot != kUnknown;   // 20261021 ZJH 没有期望：认出就算
            // 20261031 ZJH 有期望时：格号在期望内，且是星号或颜色相同才算对
            if (!lstExpect.isEmpty()) bCell = k < lstExpect.size() && (lstExpect[k] == QStringLiteral("*") || lstExpect[k] == strGot);
            if (bCell) ++nMatched;             // 20261031 ZJH 对上就记一格
        }
        const bool bCountOk = lstExpect.isEmpty() || lstExpect.size() == vecCells.size();   // 20261021 ZJH 期望的格数要对上
        const bool bOk = bCountOk && nMatched == vecCells.size();  // 20261031 ZJH 格数对上且全部格都对上才合格
        abi::CheckItem it;  // 20261031 ZJH 唯一的检查项
        // 20261031 ZJH 一格叫「颜色」，多格叫「颜色序列」
        it.strName = vecCells.size() == 1 ? QStringLiteral("颜色") : QStringLiteral("颜色序列");
        // 20261031 ZJH 来源字段：一格取 color，多格取 sequence
        it.strSource = abi::ResultTable::keyOf(ctx.strNode, vecCells.size() == 1 ? QStringLiteral("color") : QStringLiteral("sequence"));
        it.dValue = nMatched;                                       // 20261021 ZJH 对上的格数
        it.dMin = static_cast<double>(vecCells.size());             // 20261021 ZJH 要全部对上
        it.dMax = 1e9;  // 20261031 ZJH 上限不限
        it.bOk = bOk;   // 20261031 ZJH 结论
        // 20261031 ZJH 期望格数与分格数不同
        if (!bCountOk) {
            // 20261031 ZJH 备注期望几格、框分了几格
            it.strNote = QCoreApplication::translate("ColorRecognizeTool", "期望写了 %1 格、框分了 %2 格").arg(lstExpect.size()).arg(vecCells.size());
        } else if (!bOk) {  // 20261031 ZJH 格数对但有格没对上
            // 20261031 ZJH 备注实际看到的序列
            it.strNote = QCoreApplication::translate("ColorRecognizeTool", "看到：%1").arg(strSeq);
        }
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({it}));  // 20261031 ZJH 写出检查项
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));    // 20261031 ZJH 写出叠加
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});  // 20261031 ZJH 写出判定
        return abi::ToolStatus::Ok;          // 20261031 ZJH 正常结束（NG 也返回 Ok）
    } catch (HalconCpp::HException& e) {     // 20261031 ZJH HALCON 运算出错
        ctx.strError = halconErrorText(e);   // 20261021 ZJH 原文后补出错的算子名（同其它算子）
        return abi::ToolStatus::Failed;      // 20261031 ZJH 运行出错
    }
}

}
