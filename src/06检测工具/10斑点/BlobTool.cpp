#include "BlobTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "BaseTransform.h"
#include <QMetaType>
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20260913 ZJH A4-T1：几何与口径搬进 00公共/ToolHelpers.h（三形状 rect1/rect2/circle 归一）。
// 这里只留一个别名与一层薄包装：调用点（run() 里的 placeRoi(...)）一个字不用改，
// 而「ROI 怎么过基准系」从此只有一处实现——A1-T4 给半长补尺度那种改动不会再漏文件
using PlacedRoi = PlacedShape;
inline PlacedRoi placeRoi(const ShapeRoi& roi, const HalconCpp::HHomMat2D& hoBase) { return placeShapeRoi(roi, hoBase); }

// 20261021 ZJH Q16a-P1（设计 R1，取舍 A-a / A-b）：逐斑列表最多几项（噪声图连通域能上万，整份进结果表会拖垮显示与外发）
constexpr int kMaxBlobList = 5000;

// 20261021 ZJH Q16a-P1：中位数（空 = 0）；排行 / 排列时用中位斑高 / 斑宽定「同一行 / 同一列」的容差
double medianOf(std::vector<double> v) {
    if (v.empty()) return 0.0;                                        // 20261021 ZJH 没有斑
    const std::size_t n = v.size() / 2;                               // 20261021 ZJH 中间那个的下标
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(n), v.end());
    return v[n];                                                      // 20261021 ZJH 偶数个取上中位（只当容差用，不求精确）
}

// 20261021 ZJH Q16a-P1：按 sortBy 给出逐斑的次序（下标）。
//   none     = 连通域原序（老行为）；areaDesc = 面积从大到小（同面积按原序，稳定）；
//   rowCol   = 阅读顺序：按行排，与**上一个**斑的行差 ≤ 中位斑高一半的归同一行（单链：Q16a 评审 A-A5——原先以带首为锚，
//              零件转了个小角度、一行往右上斜时同一行会被切开），行内从左到右；
//   colRow   = 同理先列后行（按中位斑宽）。
// vecMajor / vecMinor 两个方向分开传，rowCol 与 colRow 共用一套分带逻辑
std::vector<int> bandOrder(const std::vector<double>& vecMajor, const std::vector<double>& vecMinor, double dTol) {
    std::vector<int> idx(vecMajor.size());   // 20261021 ZJH 下标
    for (std::size_t i = 0; i < idx.size(); ++i) idx[i] = static_cast<int>(i);
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return vecMajor[static_cast<std::size_t>(a)] < vecMajor[static_cast<std::size_t>(b)]; });   // 20261021 ZJH 先按主方向
    std::vector<int> out;                    // 20261021 ZJH 结果
    out.reserve(idx.size());
    std::size_t nBand = 0;                   // 20261021 ZJH 当前这一带的起点（在 idx 里）
    while (nBand < idx.size()) {             // 20261021 ZJH 逐带
        std::size_t nEnd = nBand + 1;        // 20261021 ZJH 这一带的终点（不含）
        // 20261021 ZJH 单链：与上一个（排好序的前一个）主坐标差在容差内就归这一带——倾斜一行里相邻斑的差小，整行连得起来
        while (nEnd < idx.size() && vecMajor[static_cast<std::size_t>(idx[nEnd])] - vecMajor[static_cast<std::size_t>(idx[nEnd - 1])] <= dTol) ++nEnd;
        std::stable_sort(idx.begin() + static_cast<std::ptrdiff_t>(nBand), idx.begin() + static_cast<std::ptrdiff_t>(nEnd),
                         [&](int a, int b) { return vecMinor[static_cast<std::size_t>(a)] < vecMinor[static_cast<std::size_t>(b)]; });   // 20261021 ZJH 带内按次方向
        out.insert(out.end(), idx.begin() + static_cast<std::ptrdiff_t>(nBand), idx.begin() + static_cast<std::ptrdiff_t>(nEnd));
        nBand = nEnd;                        // 20261021 ZJH 下一带
    }
    return out;   // 20261021 ZJH 交回
}

std::vector<int> blobOrder(const QString& strSort, const std::vector<double>& vecRow, const std::vector<double>& vecCol, const std::vector<double>& vecArea,
                           const std::vector<double>& vecHeight, const std::vector<double>& vecWidth) {
    if (strSort == QLatin1String("rowCol")) return bandOrder(vecRow, vecCol, medianOf(vecHeight) * 0.5);   // 20261021 ZJH 阅读顺序
    if (strSort == QLatin1String("colRow")) return bandOrder(vecCol, vecRow, medianOf(vecWidth) * 0.5);    // 20261021 ZJH 先列后行
    std::vector<int> idx(vecArea.size());   // 20261021 ZJH 原序
    for (std::size_t i = 0; i < idx.size(); ++i) idx[i] = static_cast<int>(i);
    if (strSort == QLatin1String("areaDesc")) {   // 20261021 ZJH 面积从大到小（稳定：同面积按原序）
        std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) { return vecArea[static_cast<std::size_t>(a)] > vecArea[static_cast<std::size_t>(b)]; });
    }
    return idx;   // 20261021 ZJH none（与认不出的值）= 原序
}
// 20260910 ZJH T2 P1（设计 §5.3）四种分割方式收在一个出口：入参是已经 ReduceDomain 过的 ROI 图，
// 出参是二值区域。pdUsedThreshold 只有自动阈值那一支会写——另外三支的「实际阈值」本来就不存在
// （固定阈值是用户自己填的区间，动态/方差阈值是逐像素各不相同的阈值面），写任何数都是假读数。
// polarity（HALCON 的 LightDark）三支自适应阈值共用；固定阈值那支由 [grayMin,grayMax] 表达亮暗，不看 polarity
// 20260913 ZJH M6c / A-21：分段均值差。把 ROI 的外接框切成 blockRows×blockCols 个格子，
// 每格算均值，与**它 8 邻域格子的中位数**比，超差的格子整块标成缺陷。
//
// 两个选择都要写清楚，改的人容易想当然：
//   ① **与邻域比，不与全体比**。这是本档抗照明渐变的全部关键：线性渐变在格子尺度上局部对称，
//      邻域中位数≈本格值、差值≈0。若与全体格子的中位数比，一条 0→199 的斜坡两端与全局中位数
//      差近 100，会被整片报成缺陷——正好毁掉这一档存在的理由。用例里有一条「纯斜坡必须检出 0 个」
//      专照它（TestBlob.cpp「分段均值差」那条）。
//   ② **取中位数，不取均值**。一两个脏格子会把均值拉走，中位数不会。
//
// ROI 是圆或旋转矩形时，外接框四角的格子与 ROI 没有交集——那些格子记 NaN、既不参与判定也不当邻居，
// 不补零也不镜像（补出来的是假数据，会在 ROI 边缘造出一圈假缺陷）。
// 入参 roiImg 已经 ReduceDomain 过，它的**域**就是 ROI 区域，用 GetDomain() 取即可，不必另传一个参数
HalconCpp::HRegion blockMeanSegment(const HalconCpp::HImage& roiImg, const BlobParams& params) {
    const HalconCpp::HRegion hoDomain = roiImg.GetDomain();
    HalconCpp::HTuple htR1, htC1, htR2, htC2;
    hoDomain.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    // 20260913 ZJH 返回空区域必须用 gen_empty_region()。默认构造的 HRegion 是一个**未初始化**的
    // 句柄，不是"空区域"——后面 connection / select_shape 拿到它会抛异常（本任务实测踩到）
    HalconCpp::HRegion hoEmpty;
    hoEmpty.GenEmptyRegion();
    if (htR1.Length() == 0) return hoEmpty;                            // 空 ROI：没有格子可切
    const double dTop = htR1[0].D(), dLeft = htC1[0].D();
    const double dH = htR2[0].D() - dTop + 1.0, dW = htC2[0].D() - dLeft + 1.0;
    const int nR = params.blockRows(), nC = params.blockCols();        // fromSet 已保证 ≥2
    const std::size_t nCells = static_cast<std::size_t>(nR) * static_cast<std::size_t>(nC);
    std::vector<double> vecMean(nCells, std::numeric_limits<double>::quiet_NaN());
    std::vector<HalconCpp::HRegion> vecCell(nCells);
    for (int i = 0; i < nR; ++i) {
        for (int j = 0; j < nC; ++j) {
            HalconCpp::HRegion hoCell;
            hoCell.GenRectangle1(dTop + dH * i / nR, dLeft + dW * j / nC,
                                 dTop + dH * (i + 1) / nR - 1.0, dLeft + dW * (j + 1) / nC - 1.0);
            const HalconCpp::HRegion hoInter = hoCell.Intersection(hoDomain);
            HalconCpp::HTuple htRow, htCol;
            const HalconCpp::HTuple htArea = hoInter.AreaCenter(&htRow, &htCol);
            if (htArea.Length() == 0 || htArea[0].D() <= 0.0) continue;   // 与 ROI 无交集：留 NaN
            const std::size_t k = static_cast<std::size_t>(i) * static_cast<std::size_t>(nC) + j;
            HalconCpp::HTuple htDev;
            vecCell[k] = hoInter;
            vecMean[k] = hoInter.Intensity(roiImg, &htDev).D();
        }
    }
    const double dOff = params.blockOffset();
    const QString strPolarity = params.polarity();
    HalconCpp::HRegion hoOut;
    bool bAny = false;
    std::vector<double> vecNb;
    vecNb.reserve(8);
    for (int i = 0; i < nR; ++i) {
        for (int j = 0; j < nC; ++j) {
            const std::size_t k = static_cast<std::size_t>(i) * static_cast<std::size_t>(nC) + j;
            if (std::isnan(vecMean[k])) continue;
            vecNb.clear();
            for (int di = -1; di <= 1; ++di) {
                for (int dj = -1; dj <= 1; ++dj) {
                    if (di == 0 && dj == 0) continue;
                    const int ni = i + di, nj = j + dj;
                    if (ni < 0 || ni >= nR || nj < 0 || nj >= nC) continue;   // 图边：按实有的邻居算
                    const double d = vecMean[static_cast<std::size_t>(ni) * static_cast<std::size_t>(nC) + nj];
                    if (!std::isnan(d)) vecNb.push_back(d);
                }
            }
            if (vecNb.empty()) continue;   // 孤立格子没有参照，不判（宁可漏报也不凭空造一个基准）
            std::nth_element(vecNb.begin(), vecNb.begin() + vecNb.size() / 2, vecNb.end());
            const double dMedian = vecNb[vecNb.size() / 2];
            const double dDiff = vecMean[k] - dMedian;
            // 极性沿用斑点既有的 light / dark 两档（HALCON LightDark），不另起一套
            const bool bHit = (strPolarity == QLatin1String("dark")) ? (dDiff < -dOff) : (dDiff > dOff);
            if (!bHit) continue;
            hoOut = bAny ? hoOut.Union2(vecCell[k]) : vecCell[k];
            bAny = true;
        }
    }
    return bAny ? hoOut : hoEmpty;
}
// 20260916 ZJH M6e P3：从一堆均匀区里按极性挑出「斑」——区域均值比 ROI 整体均值暗（dark）/亮（light）至少 segMargin。
// 用 select_gray('mean') 一次筛完，不逐区域循环
HalconCpp::HRegion selectByPolarity(const HalconCpp::HRegion& hoRegions, const HalconCpp::HImage& roiImg, const BlobParams& params) {
    HalconCpp::HTuple htDev;
    const HalconCpp::HTuple htMean = roiImg.GetDomain().Intensity(roiImg, &htDev);
    const double dMean = htMean.Length() > 0 ? htMean[0].D() : 128.0;
    const bool bDark = params.polarity() == QLatin1String("dark");
    const double dMin = bDark ? -1.0 : dMean + params.segMargin();
    const double dMax = bDark ? dMean - params.segMargin() : 256.0;
    const HalconCpp::HRegion hoByGray = hoRegions.SelectGray(roiImg, HalconCpp::HString("mean"), HalconCpp::HString("and"), dMin, dMax);
    // 20260916 ZJH 背景规则：占 ROI 一半以上的那片当背景，不算斑。生长/分水岭给的是**全部**均匀区，背景自己就是
    // 最大的一片；极性选 light 而件是暗的时，亮背景比全区均值还亮、会被上一步选中——用例里就是这么露出来的。
    // 「斑」的语义是「面积远小于视野的东西」，一半是个宽松但不会误伤的门槛
    HalconCpp::HTuple htR, htC;
    const HalconCpp::HTuple htRoiArea = roiImg.GetDomain().AreaCenter(&htR, &htC);
    const double dRoiArea = htRoiArea.Length() > 0 ? htRoiArea[0].D() : 0.0;
    if (dRoiArea <= 0.0) return hoByGray;
    return hoByGray.SelectShape(HalconCpp::HString("area"), HalconCpp::HString("and"), 0.0, dRoiArea * 0.5);
}
HalconCpp::HRegion segmentRoi(const HalconCpp::HImage& roiImg, const BlobParams& params, double* pdUsedThreshold) {
    const QString strMode = params.segMode();
    // 20260910 ZJH HString 从 QString 转：先 toUtf8() 拿 QByteArray 临时量，HString 构造时复制一份，
    // 临时量活到本声明语句结束，够用；polarity 的取值受 ParamSpec 枚举表约束，只可能是 light / dark
    const HalconCpp::HString hoPolarity(params.polarity().toUtf8().constData());
    if (strMode == QLatin1String("auto")) {
        HalconCpp::HTuple htUsed;
        // 20260910 ZJH binary_threshold(Image, Region, Method, LightDark, UsedThreshold)：max_separability 就是
        // 大津法（类间方差最大）。HImage.h 里带 HTuple* 出参的重载要求 Method/LightDark 都是 HString，
        // 传 const char* 会挑到 Hlong* 出参那个重载，编译不过
        const HalconCpp::HRegion reg = roiImg.BinaryThreshold(HalconCpp::HString("max_separability"), hoPolarity, &htUsed);
        // 20260910 ZJH 空 HTuple 直接下标会越界：正常路径 UsedThreshold 必有一个元素，但不做假设，
        // 取不到就让调用方保持 NaN（「这一轮没算出阈值」比写个 0 诚实）
        if (pdUsedThreshold && htUsed.Length() > 0) *pdUsedThreshold = htUsed[0].D();
        return reg;
    }
    if (strMode == QLatin1String("dyn")) {
        const Hlong nMask = static_cast<Hlong>(params.maskSize());   // fromSet 已保证是 [3,201] 内的奇数
        // 20260910 ZJH dyn_threshold(OrigImage, ThresholdImage, Region, Offset, LightDark)：参照图用 mean_image
        // 现算，掩码取正方形（现场只给一个「掩码尺寸」，不分行列——分开给两个键在斑点这种各向同性的场景没有收益）
        return roiImg.DynThreshold(roiImg.MeanImage(nMask, nMask), params.dynOffset(), hoPolarity);
    }
    if (strMode == QLatin1String("var")) {
        const Hlong nMask = static_cast<Hlong>(params.maskSize());
        // 20260910 ZJH var_threshold(Image, Region, MaskWidth, MaskHeight, StdDevScale, AbsThreshold, LightDark)：
        // 阈值 = 当地均值 + StdDevScale×当地标准差，再要求与均值的差至少 AbsThreshold——后者是平坦区域的防噪底线
        return roiImg.VarThreshold(nMask, nMask, params.varStdDev(), params.varAbsThreshold(), hoPolarity);
    }
    // 20260913 ZJH M6c / A-21：分段均值差。它不产生 usedThreshold（每格各有各的邻域中位数，
    // 没有单一阈值可报），与动态/方差两档同理
    if (strMode == QLatin1String("block")) return blockMeanSegment(roiImg, params);
    // 20260916 ZJH M6e P3（书 6.2 / 6.3）：区域生长与分水岭。两档给出的都是「一片片均匀区」（背景也在里面），
    // 哪些算斑由 selectByPolarity 按极性 + 与 ROI 均值的最小差挑——不挑的话背景那一大片也会被数成斑
    if (strMode == QLatin1String("regionGrow")) {
        const Hlong nRaster = static_cast<Hlong>(params.growRaster());
        const HalconCpp::HRegion hoGrown = roiImg.Regiongrowing(nRaster, nRaster, params.growTolerance(),
                                                                static_cast<Hlong>(params.growMinSize()));
        return selectByPolarity(hoGrown, roiImg, params);
    }
    if (strMode == QLatin1String("watershed")) {
        // 分水岭切的是「粘连」：先按极性自动阈值拿到前景，再在前景的**距离变换**上求分水岭——
        // 两个相切的圆在灰度上是一片平的（没有岭），但在距离变换上各有一个峰、颈部是一道谷，
        // 反相后颈部就是岭，分水岭线正好落在颈部。书 6.3 的木材例子直接在灰度上做，那是因为它的目标
        // 本来就是灰度低洼；「切粘连」这个用途必须走距离变换，第一版在灰度上做就切不开相切圆
        HalconCpp::HTuple htUsed;
        const HalconCpp::HRegion hoFg = roiImg.BinaryThreshold(HalconCpp::HString("max_separability"), hoPolarity, &htUsed);
        if (pdUsedThreshold && htUsed.Length() > 0) *pdUsedThreshold = htUsed[0].D();
        // distance_transform 给 int4，转 byte（距离超过 255 px 的斑不在讨论范围）再反相：峰变谷、颈变岭
        const HalconCpp::HImage hoDist = hoFg.DistanceTransform(HalconCpp::HString("octagonal"), HalconCpp::HString("true"),
                                                                roiImg.Width(), roiImg.Height());
        const HalconCpp::HImage hoInv = hoDist.ConvertImageType(HalconCpp::HString("byte")).InvertImage();
        const HalconCpp::HRegion hoBasins = hoInv.WatershedsThreshold(static_cast<Hlong>(params.watershedThresh()));
        if (hoBasins.CountObj() <= 1) return hoFg;   // 只有一个盆地：没有可切的颈
        // 20260916 ZJH 切口 = 盆地之间的界线。不依赖 watersheds_threshold 是否把分水岭线留在盆地之外：
        // 取每个盆地的内边界（相邻两盆各贡献 1 px），再并上盆地并集之外的像素（若线被留在外面就是它），与前景求交。
        // 盆地是把整幅图（含背景）铺满的，两盆的界线从颈部穿出去进背景，不会沿着斑的外圈走，所以前景外圈不会被剥；
        // 也**不能**先把前景腐蚀再求交——颈部两端贴着外圈的那一两个像素切不到，两个斑照样连着（第二版就栽在这）
        const HalconCpp::HRegion hoBorders = hoBasins.Boundary(HalconCpp::HString("inner")).Union1().Union2(hoFg.Difference(hoBasins.Union1()));
        return hoFg.Difference(hoBorders.Intersection(hoFg));
    }
    // 20260910 ZJH 兜底就是老行为（fixed）：枚举表只有五个取值，走到这里必然是 fixed
    return roiImg.Threshold(params.grayMin(), params.grayMax());
}
// 20260910 ZJH T2 P1（设计 §5.3）三条形状筛选合成**一次** select_shape(Features, "and", Min, Max)：
// 拆成三次调用语义等价，但每次都要把区域列表重扫一遍、HALCON 也会把区域矩重算一遍，斑数上千时白白多两轮。
// 三条都用 0 表示「本条关闭」，理由是它们的有效取值都不含 0（圆度/矩形度为 0 的区域不存在，各向异性恒 ≥1）。
// 上下界的方向按各特征的物理含义定死：圆度/矩形度是「越大越像」，给下限、上界钉在 1；
// 各向异性是「越大越细长」，给上限、下界钉在 1（HALCON 的 anisometry = 等效椭圆长轴/短轴，恒 ≥1）。
// 这里不再判 anisometryMax 是否 ≥1：BlobParams::fromSet 已经把 (0,1) 的无意义取值拒在参数层了
// （HALCON 的 select_shape 在 Min > Max 时抛异常，不是筛出 0 个），到这里的值只可能是 0 或 ≥1
HalconCpp::HRegion selectShapeFilters(const HalconCpp::HRegion& blobs, const BlobParams& params) {
    HalconCpp::HTuple htFeatures, htMins, htMaxs;
    if (params.circularityMin() > 0.0)    { htFeatures.Append("circularity");    htMins.Append(params.circularityMin()); htMaxs.Append(1.0); }
    if (params.anisometryMax() > 0.0)     { htFeatures.Append("anisometry");     htMins.Append(1.0);                     htMaxs.Append(params.anisometryMax()); }
    if (params.rectangularityMin() > 0.0) { htFeatures.Append("rectangularity"); htMins.Append(params.rectangularityMin()); htMaxs.Append(1.0); }
    // 20260910 ZJH 三条全关时必须原样返回：select_shape 至少要一个特征名，空元组是无意义输入，
    // 不去赌 HALCON 对它的反应（同一个算子在 Min > Max 时就是抛异常的，见上面的注释）。
    // 而「三条筛选都没开」恰恰是缺省状态，也就是绝大多数老配方每一帧都会走的路径，赌不起
    if (htFeatures.Length() == 0) return blobs;
    return blobs.SelectShape(htFeatures, HalconCpp::HString("and"), htMins, htMaxs);
}
}
QVector<abi::FieldDesc> BlobTool::outputFields() const {
    // 20260910 ZJH T2 P1：usedThreshold 是自动阈值模式实际用上的那个灰度值，现场用它判断「大津法这一帧
    // 找的阈值合不合理」（照明飘了阈值就会跟着飘）。其余三种分割方式写 NaN，下游按缺读数处理。
    // 新字段插在数据字段末尾、ok/items/overlay 三个约定字段之前，与卡尺 T2 P1 的加法同一套排布
    return {field("count", "个数", QMetaType::Double), field("areaSum", "总面积", QMetaType::Double, "px2"),
            field("areaMax", "最大斑面积", QMetaType::Double, "px2"), field("row", "最大斑行", QMetaType::Double, "px"), field("col", "最大斑列", QMetaType::Double, "px"),
            field("usedThreshold", "自动阈值", QMetaType::Double),
            // 20260913 ZJH M6c / A-23：面积占比 = 斑点总面积 ÷ ROI 区域的真实面积。
            // 「有无判定」最直接的形态——占比低于下限即"没装上"
            field("areaRatio", "面积占比", QMetaType::Double),
            // 20261021 ZJH Q16a-P1（设计 R1）：逐斑列表，同轴 blob 等长同序（次序见参数「逐斑排序」，最多 5000 项）；
            // 给点集拟合 / 计算 / 外发用。轴不叫 instance：斑点不是逐个检测的实例源（Q16-R3）
            listField("rows", "各斑行", QMetaType::Double, "px", "blob"), listField("cols", "各斑列", QMetaType::Double, "px", "blob"),
            listField("areas", "各斑面积", QMetaType::Double, "px2", "blob"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
abi::ToolStatus BlobTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    table.setScalar(ctx.strNode, QStringLiteral("count"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("areaSum"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("areaMax"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("row"), {dNaN});
    table.setScalar(ctx.strNode, QStringLiteral("col"), {dNaN});
    // 20260910 ZJH T2 P1 在场性：usedThreshold 每轮**开头**就写成 NaN。只有自动阈值模式会在下面覆盖它，
    // 其余三种模式、出图分支、BadInput、HALCON 异常路径全都停在 NaN 上——否则用户从 auto 切回 fixed 后，
    // 面板上还挂着上一帧的阈值读数，看起来像是固定阈值模式也在自适应
    table.setScalar(ctx.strNode, QStringLiteral("usedThreshold"), {dNaN});
    // 20260913 ZJH M6c：占比同样每轮开头预写 NaN（出图分支与异常路径都停在这里）
    table.setScalar(ctx.strNode, QStringLiteral("areaRatio"), {dNaN});
    // 20261021 ZJH Q16a-P1：逐斑列表每轮开头清空（出图 / 没有输入图 / 异常路径都停在空列表，不留上一帧的斑）
    table.setScalar(ctx.strNode, QStringLiteral("rows"), {});
    table.setScalar(ctx.strNode, QStringLiteral("cols"), {});
    table.setScalar(ctx.strNode, QStringLiteral("areas"), {});
    if (!table.hasImage(m_params.imageFrom())) { ctx.strError = QCoreApplication::translate("BlobTool", "没有输入图：%1").arg(m_params.imageFrom()); return abi::ToolStatus::BadInput; }
    try {
        const HalconCpp::HImage img = table.image(m_params.imageFrom());
        const double dWidth = static_cast<double>(img.Width()), dHeight = static_cast<double>(img.Height());
        const PlacedRoi p = placeRoi(m_params.roi(), ctx.hoBase);
        // 20260904 ZJH 出图预检在生成区域之前：ReduceDomain 到一个完全在图外的区域，
        // 后续 Threshold/Connection 的行为依 HALCON 版本而异，不如自己先拦下来判业务 NG
        const bool bOutside = centerOutsideImage(p.dRow, p.dCol, dWidth, dHeight);
        QVector<abi::OverlayItem> ov;
        if (p.bCircle) { abi::OverlayItem c; c.kind = abi::OverlayKind::Circle; c.color = abi::OverlayColor::Info; c.dRow = p.dRow; c.dCol = p.dCol; c.dRadius = p.dRadius; ov.push_back(c); }
        else            ov.push_back(rectOverlay(p.dRow, p.dCol, p.dPhi, p.dLen1, p.dLen2));
        double dCount = dNaN, dAreaSum = dNaN, dAreaMax = dNaN, dMaxRow = dNaN, dMaxCol = dNaN;
        double dUsedThreshold = dNaN;   // 20260910 ZJH 只有自动阈值模式会被 segmentRoi 覆盖，见下
        double dAreaRatio = dNaN;       // 20260913 ZJH M6c / A-23
        // 20260906 ZJH Minor 2：提到这里声明——出图分支（bOutside）保持 false，NaN 判 inRange 天然不合格，
        // 不需要另写；扫了的分支在下面算出真实值后立即赋值，供轮廓叠加取色与最终 bOk 共用，不重复调用
        bool bCountOk = false, bAreaOk = false, bAreaMaxOk = false, bRatioOk = false;
        QVariantList lstRows, lstCols, lstAreas;   // 20261021 ZJH Q16a-P1：逐斑列表（出图分支留空）
        if (!bOutside) {
            const HalconCpp::HRegion reg = roiRegion(p);
            const HalconCpp::HImage roiImg = img.ReduceDomain(reg);
            // 20260910 ZJH T2 P1 流水顺序（设计 §5.3，逐步都有理由，不能对调）：
            //   ① 分割：四种方式共一个出口，自动阈值顺带回填 dUsedThreshold
            //   ② 开运算 → ③ 闭运算：都在 Connection **之前**——先删碎点再数个数，才不会把噪点数进来；
            //      先填窄缝再数个数，才不会把一个斑数成两个。顺序是先开后闭（先去噪再补缝），
            //      反过来会把噪点先粘到斑上再也去不掉
            //   ④ Connection 标记连通域 → ⑤ 面积筛选 → ⑥ 形状筛选（合成一次 select_shape）
            HalconCpp::HRegion segmented = segmentRoi(roiImg, m_params, &dUsedThreshold);
            if (m_params.openRadius() > 0.0)  segmented = segmented.OpeningCircle(m_params.openRadius());
            if (m_params.closeRadius() > 0.0) segmented = segmented.ClosingCircle(m_params.closeRadius());
            const HalconCpp::HRegion blobs = selectShapeFilters(segmented.Connection().SelectShape("area", "and", m_params.areaMin(), m_params.areaMax()), m_params);
            HalconCpp::HTuple htArea, htRow, htCol;
            // 20260904 ZJH 先查 HRegion.h：AreaCenter 对多连通域返回面积 HTuple、行列走出参；
            // 空区域时三个 HTuple 长度都是 0，不能直接下标
            htArea = blobs.AreaCenter(&htRow, &htCol);
            dCount = static_cast<double>(htArea.Length());
            dAreaSum = 0.0; dAreaMax = 0.0;
            Hlong nMax = -1;
            for (Hlong i = 0; i < htArea.Length(); ++i) {
                const double dA = htArea[i].D();
                dAreaSum += dA;
                if (dA > dAreaMax) { dAreaMax = dA; nMax = i; }
            }
            // 20260904 ZJH 修复轮 2（评审 Minor 3）：零个斑时循环不执行，dAreaMax 留在初始化的 0——
            // 看起来是一个合法读数，但「没有斑」时「最大斑面积」是未定义，不是 0。dMaxRow/dMaxCol 已经靠
            // nMax 停在 -1 正确留了 NaN，dAreaMax 必须补上同一条契约（Global Constraint 4：无数据→NaN）；
            // dAreaSum 不受影响——零个斑的总面积确实是 0，是有意义的读数，不是「未定义」
            if (nMax >= 0) { dMaxRow = htRow[nMax].D(); dMaxCol = htCol[nMax].D(); } else { dAreaMax = dNaN; }
            // 20261021 ZJH Q16a-P1（设计 R1）：逐斑列表。按「逐斑排序」排好、最多 kMaxBlobList 项（个数 count 照报全数，取舍 A-b）
            if (htArea.Length() > 0) {
                const std::size_t n = static_cast<std::size_t>(htArea.Length());   // 20261021 ZJH 斑数
                std::vector<double> vecRow(n), vecCol(n), vecArea(n), vecH, vecW;  // 20261021 ZJH 各斑的行 / 列 / 面积；高宽只在按行 / 列排时取
                for (std::size_t i = 0; i < n; ++i) {
                    vecRow[i] = htRow[static_cast<Hlong>(i)].D();
                    vecCol[i] = htCol[static_cast<Hlong>(i)].D();
                    vecArea[i] = htArea[static_cast<Hlong>(i)].D();
                }
                const QString strSort = m_params.sortBy();   // 20261021 ZJH 次序
                if (strSort == QLatin1String("rowCol") || strSort == QLatin1String("colRow")) {   // 20261021 ZJH 分带要中位斑高 / 斑宽
                    HalconCpp::HTuple htR1, htC1, htR2, htC2;   // 20261021 ZJH 各斑外接框
                    blobs.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
                    vecH.resize(n);
                    vecW.resize(n);
                    for (std::size_t i = 0; i < n; ++i) {
                        vecH[i] = htR2[static_cast<Hlong>(i)].D() - htR1[static_cast<Hlong>(i)].D() + 1.0;   // 20261021 ZJH 像素数（含两端）
                        vecW[i] = htC2[static_cast<Hlong>(i)].D() - htC1[static_cast<Hlong>(i)].D() + 1.0;
                    }
                }
                const std::vector<int> order = blobOrder(strSort, vecRow, vecCol, vecArea, vecH, vecW);   // 20261021 ZJH 次序
                const std::size_t nOut = std::min<std::size_t>(order.size(), static_cast<std::size_t>(kMaxBlobList));   // 20261021 ZJH 截到上限
                lstRows.reserve(static_cast<qsizetype>(nOut));
                lstCols.reserve(static_cast<qsizetype>(nOut));
                lstAreas.reserve(static_cast<qsizetype>(nOut));
                for (std::size_t k = 0; k < nOut; ++k) {
                    const std::size_t i = static_cast<std::size_t>(order[k]);   // 20261021 ZJH 第 k 个是哪个斑
                    lstRows << vecRow[i];
                    lstCols << vecCol[i];
                    lstAreas << vecArea[i];
                }
            }
            // 20260906 ZJH Minor 2：轮廓叠加色要随整体判定走——spec §5.1 写「Ok/Ng 配色」，一维码/二维码/OCR
            // 三个追溯类算子的符号框都是这个取舍（bSymbolOk 之类的命名），斑点这里之前恒为 Ok 色，个数超上限
            // 判 NG 时轮廓还是绿的，跟整体判定不一致。dCount/dAreaSum 到这里已经是本轮最终值，提前算出
            // bCountOk/bAreaOk（下面 bOk 计算时复用，避免重复调用 CheckItem::inRange）
            bCountOk = abi::CheckItem::inRange(dCount, m_params.countMin(), m_params.countMax());
            bAreaOk  = abi::CheckItem::inRange(dAreaSum, m_params.areaSumMin(), m_params.areaSumMax());
            // 20260913 ZJH M6c / A-23：占比的分母取 **ROI 区域的真实面积**（reg 已经过基准系），
            // 不是参数里的标称尺寸——ROI 被基准缩放过、或被图幅裁掉一角时标称值是错的，占比会算大。
            // 一个斑都没有时占比是 0（「缺陷面积为零」是有意义的读数），不是 NaN
            HalconCpp::HTuple htRoiRow, htRoiCol;
            const HalconCpp::HTuple htRoiArea = reg.AreaCenter(&htRoiRow, &htRoiCol);
            const double dRoiArea = htRoiArea.Length() > 0 ? htRoiArea[0].D() : 0.0;
            dAreaRatio = dRoiArea > 0.0 ? dAreaSum / dRoiArea : dNaN;
            bRatioOk = abi::CheckItem::inRange(dAreaRatio, m_params.areaRatioMin(), m_params.areaRatioMax());
            // 20260913 ZJH 最大斑面积的 NaN 含义是「一个斑都没有」而不是「量不出来」——
            // 「没有缺陷」是最好的结果，挂了上限也必须判**合格**。这与量测类算子「量不到判 NG」
            // 的方向正好相反，别顺手统一（inRange(NaN, ...) 恒 false，所以这里要显式特判）
            bAreaMaxOk = std::isnan(dAreaMax)
                             ? true
                             : abi::CheckItem::inRange(dAreaMax, -1e9, m_params.areaMaxLimit());
            // 20260904 ZJH 叠加轮廓上限：噪声图上斑点能上万，全画会把显示包撑爆、拖垮界面线程。
            // 超限就只留 ROI 框，现场看到「框在但没画斑」就知道该收紧面积下限
            if (htArea.Length() <= static_cast<Hlong>(m_params.maxOverlay())) {
                // 20260904 ZJH HALCON 偏差（HRegion.h 确认）：SelectObj 取单个对象的重载是 Hlong 下标，
                // HALCON 对象数组按惯例从 1 起（select_obj 算子文档），故循环变量 i+1
                for (Hlong i = 0; i < htArea.Length(); ++i) {
                    const HalconCpp::HRegion single = blobs.SelectObj(i + 1);
                    HalconCpp::HTuple htContourRow, htContourCol;
                    // 20260904 ZJH HALCON 偏差（HRegion.h 确认）：GetRegionContour 是 void 原地走两个出参 HTuple*，
                    // 不是返回 HTuple 的形式
                    single.GetRegionContour(&htContourRow, &htContourCol);
                    // 20260906 ZJH Minor 2：轮廓色跟着「本轮整体判定」走（bCountOk && bAreaOk），不再恒为 Ok——
                    // 通过/不通过是 count/areaSum 判定项的事，不是单个斑自己的事，不必按斑再分色，但整体 NG 时
                    // 轮廓也该显示 NG 色，跟一维码/二维码/OCR 三个追溯算子的符号框取色同一套约定
                    abi::OverlayItem contour; contour.kind = abi::OverlayKind::Polyline;
                    // 20260913 ZJH M6c：判定从两条变四条，轮廓色跟着**整体**判定走，四条都要算进来——
                    // 只看前两条的话，占比或最大斑面积超限时轮廓还是绿的，与整体 NG 自相矛盾
                    contour.color = (bCountOk && bAreaOk && bAreaMaxOk && bRatioOk) ? abi::OverlayColor::Ok : abi::OverlayColor::Ng;
                    // 20260912 ZJH A3-T3 热路径收敛：先 reserve 好点数，省掉 QVector 的一路扩容与逐点搬移。
                    // **只做 reserve，不碰取值方式**——这是本任务踩过一次坑之后的定稿。曾经想用 HTuple::DArr()/LArr()
                    // 直接拿底层数组取代 operator[]（后者每次访问要构造一个临时 HTupleElement），实测 HALCON 26.05
                    // 当场抛 #2「Illegal operation on tuple」：这两个访问器要求**整个元组是单一元素类型**的连续数组，
                    // 而 HALCON 出参元组的元素各自带类型、不保证同型（文档里标 real 的出参也可能把恰好整数的值存成 int）。
                    // 它们只对「自己按单一类型构造出来的元组」安全，不能当成读 HALCON 出参的通用快路。
                    // reserve 这一半没有这个前提，是纯收益，予以保留
                    // 20260919 ZJH 再收一道：点数超上限时等距抽稀（fillContourPoints，reserve 也挪进去了）。
                    // 20 MP 一个件的轮廓实测 15457 点、搬运 1.15 ms，而这条轮廓只用于显示、不参与任何判定；
                    // 抽到 4000 点后相邻间隔约 4 px，屏幕上看不出差别。判据与取舍见 ToolHelpers.h 的头注
                    fillContourPoints(htContourRow, htContourCol, &contour.pts);
                    if (contour.pts.size() >= 2) ov.push_back(contour);
                }
            }
        }
        // 20260906 ZJH Minor 2：bCountOk/bAreaOk 已经在 !bOutside 分支里算过（供轮廓取色用），这里不重复调用
        // CheckItem::inRange——出图分支两者仍是声明时的 false，NaN 判 inRange 本就恒不合格，结果一致
        const bool bOk = bCountOk && bAreaOk && bAreaMaxOk && bRatioOk;
        table.setScalar(ctx.strNode, QStringLiteral("count"), {dCount});
        table.setScalar(ctx.strNode, QStringLiteral("areaSum"), {dAreaSum});
        table.setScalar(ctx.strNode, QStringLiteral("areaMax"), {dAreaMax});
        table.setScalar(ctx.strNode, QStringLiteral("row"), {dMaxRow});
        table.setScalar(ctx.strNode, QStringLiteral("col"), {dMaxCol});
        table.setScalar(ctx.strNode, QStringLiteral("usedThreshold"), {dUsedThreshold});
        table.setScalar(ctx.strNode, QStringLiteral("areaRatio"), {dAreaRatio});
        table.setScalar(ctx.strNode, QStringLiteral("rows"), lstRows);     // 20261021 ZJH Q16a-P1：逐斑列表（同轴等长）
        table.setScalar(ctx.strNode, QStringLiteral("cols"), lstCols);
        table.setScalar(ctx.strNode, QStringLiteral("areas"), lstAreas);
        abi::CheckItem itCount;
        itCount.strName = QStringLiteral("个数"); itCount.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("count"));
        itCount.dValue = dCount; itCount.dMin = m_params.countMin(); itCount.dMax = m_params.countMax(); itCount.bOk = bCountOk;
        abi::CheckItem itArea;
        itArea.strName = QStringLiteral("总面积"); itArea.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("areaSum"));
        itArea.dValue = dAreaSum; itArea.dMin = m_params.areaSumMin(); itArea.dMax = m_params.areaSumMax();
        itArea.strUnit = QStringLiteral("px2"); itArea.bOk = bAreaOk;
        // 20260913 ZJH M6c：两条新检查项**追加在既有两条之后**，既有行的位置与名字一个不动——
        // 检查项的行数与顺序在配方之间要稳定，插在中间会让现场看板与外发报文的行错位
        abi::CheckItem itAreaMax;
        itAreaMax.strName = QStringLiteral("最大斑面积");
        itAreaMax.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("areaMax"));
        itAreaMax.dValue = dAreaMax; itAreaMax.dMin = -1e9; itAreaMax.dMax = m_params.areaMaxLimit();
        itAreaMax.strUnit = QStringLiteral("px2"); itAreaMax.bOk = bAreaMaxOk;
        abi::CheckItem itRatio;
        itRatio.strName = QStringLiteral("面积占比");
        itRatio.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral("areaRatio"));
        itRatio.dValue = dAreaRatio; itRatio.dMin = m_params.areaRatioMin(); itRatio.dMax = m_params.areaRatioMax();
        itRatio.bOk = bRatioOk;
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList({itCount, itArea, itAreaMax, itRatio}));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), abi::overlaysToList(ov));
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bOk});
        return abi::ToolStatus::Ok;
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
}
}
