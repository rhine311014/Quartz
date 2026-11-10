// 20261021 ZJH Q16b 取样：斑点与三个匹配（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §1.2 / §1.3）。
// 两类都先「取光标下的件」（窗内大津阈值分两类、取光标所在的连通域）：斑点按件定灰度 / 面积范围，匹配按件的外接框定模型框。
// 参数键照插件 BlobParams / ShapeMatchParams / NccMatchParams / DeformableMatchParams 写一份，一致性由合同用例（TestTouchObjects 末尾几条）钉住
#include "TouchInternal.h"
#include "BaseTransform.h"     // 20261021 ZJH rect1 跟随基准的换算（与工具运行时同一套像素口径）
#include <QCoreApplication>   // QCoreApplication::translate
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <limits>

namespace quartz::vision::touch::detail {

namespace {

constexpr double kMinClassGap = 8.0;        // 20261021 ZJH 大津两类均值至少差这么多才算「分得开」（再小就是平图 / 噪声）
constexpr double kMinObjectArea = 3.0;      // 20261021 ZJH 件至少这么大（px²）：再小是噪点
constexpr double kAreaLoFrac = 0.5;         // 20261021 ZJH 面积下限 = 0.5 × 件面积
constexpr double kAreaHiFrac = 1.5;         // 20261021 ZJH 面积上限 = 1.5 × 件面积（粘连的两件约 2 倍，挡在外面）
constexpr double kDynOffsetFrac = 0.4;      // 20261021 ZJH 动态阈值偏移 = 0.4 × 件与周围的灰度差（件边缘处局部均值已混进一半背景）
constexpr int    kMaskMin = 3;              // 20261021 ZJH 掩码尺寸下限（同 BlobParams）
constexpr int    kMaskMax = 201;            // 20261021 ZJH 掩码尺寸上限（同 BlobParams）
constexpr double kAreaUnlimited = 1e9;      // 20261021 ZJH 斑点面积上限的缺省（= 不限）
constexpr double kModelBoxMin = 16.0;       // 20261021 ZJH 模型框每边至少这么长（px）：再小金字塔一层都建不起来
constexpr double kModelMarginFrac = 0.1;    // 20261021 ZJH 模型框外扩 = 0.1 × 件长边（至少 4 px）：边缘要整条在框里
constexpr double kMinModelEdges = 60.0;     // 20261021 ZJH 形状 / 形变：框内边缘点少于这个就提示「模型可能不稳」
constexpr double kMinNccDeviation = 6.0;    // 20261021 ZJH NCC：框内灰度标准差小于这个就提示「纹理太弱」
constexpr double kDefaultContrast = 20.0;   // 20261021 ZJH 工具对比度为 0（auto）或没写时数边缘点的门槛

// 20261021 ZJH 斑点参数键（照插件 BlobParams）
const QString kSegMode = QStringLiteral("segMode");
const QString kPolarity = QStringLiteral("polarity");  // 20261031 ZJH 自适应档的明暗
const QString kGrayMin = QStringLiteral("grayMin");    // 20261031 ZJH 固定阈值档的灰度下限
const QString kGrayMax = QStringLiteral("grayMax");    // 20261031 ZJH 固定阈值档的灰度上限
const QString kAreaMin = QStringLiteral("areaMin");    // 20261031 ZJH 面积下限
const QString kAreaMax = QStringLiteral("areaMax");    // 20261031 ZJH 面积上限
const QString kMaskSize = QStringLiteral("maskSize");  // 20261031 ZJH 动态 / 方差档的掩码尺寸
const QString kDynOffset = QStringLiteral("dynOffset");      // 20261031 ZJH 动态阈值档的偏移
const QString kVarAbs = QStringLiteral("varAbsThreshold");   // 20261021 ZJH 方差阈值档的最小灰度差（Q16b 评审 B-5：MERLIC Detect Stain 的 Stain Contrast）
const QString kBlockOffset = QStringLiteral("blockOffset");  // 20261021 ZJH 分段均值差档的格子灰度差
constexpr double kRetryWindowFactor = 4.0;   // 20261021 ZJH Q16b 评审 A-1：件挨着窗边时窗口放大这么多倍再取一次

// 20261021 ZJH 奇数化并夹到 [kMaskMin, kMaskMax]（BlobParams 要求奇数：mean_image 要唯一的中心像素）
int oddMask(double dSize) {
    int n = static_cast<int>(std::ceil(dSize));   // 20261021 ZJH 向上取整
    if (n % 2 == 0) ++n;                          // 20261021 ZJH 偶数加一
    return std::clamp(n, kMaskMin, kMaskMax);     // 20261021 ZJH 两端都是奇数，夹完仍是奇数
}

// 20261021 ZJH 8 位工作图：byte 原样；别的类型按全幅灰度拉到 0–255 再转 byte（匹配只要几何，不在乎灰度口径）
HalconCpp::HImage asByte(const HalconCpp::HImage& img) {
    const QString strType = QString::fromUtf8(img.GetImageType().S().Text());   // 20261021 ZJH 像素类型
    if (strType == QStringLiteral("byte")) return img;                            // 20261021 ZJH 已是 8 位
    return img.ScaleImageMax().ConvertImageType("byte");                          // 20261021 ZJH 拉伸到 0–255 再转
}

// 20261021 ZJH 一类（暗 [0, t] / 亮 [t + 1, 255]）在窗内的区域
HalconCpp::HRegion classRegion(const HalconCpp::HImage& imgWin, double dT, bool bLight) {
    return bLight ? imgWin.Threshold(dT + 1.0, 255.0) : imgWin.Threshold(0.0, dT);  // 20261031 ZJH 亮类取阈值之上，暗类取阈值及以下
}

// 20261021 ZJH 连通域外接框挨着窗口边（含图边：窗口被夹到图内时窗口边就是图边）
bool touchesWindow(const HalconCpp::HRegion& hoRegion, const DomainWindow& w) {
    Hlong nR1 = 0, nC1 = 0, nR2 = 0, nC2 = 0;           // 20261021 ZJH 外接框
    hoRegion.SmallestRectangle1(&nR1, &nC1, &nR2, &nC2);  // 20261031 ZJH 求连通域的外接框
    return nR1 <= w.nR0 || nC1 <= w.nC0 || nR2 >= w.nR1 || nC2 >= w.nC1;  // 20261031 ZJH 任一边碰到窗口边就算挨着
}

// 20261021 ZJH 一类里离光标最近、且在拾取半径内的那个连通域（没有返回空区域）
HalconCpp::HRegion nearestComponent(const HalconCpp::HRegion& hoClass, double dRow, double dCol, double dPick) {
    HalconCpp::HRegion hoDisc;                                   // 20261021 ZJH 拾取圆
    hoDisc.GenCircle(dRow, dCol, std::max(1.0, dPick));               // 20261031 ZJH 以光标为圆心、拾取半径为半径
    const HalconCpp::HRegion hoNear = hoClass.Intersection(hoDisc);   // 20261021 ZJH 圆里属于这一类的像素
    HalconCpp::HTuple htRows, htCols;                            // 20261021 ZJH 这些像素
    hoNear.GetRegionPoints(&htRows, &htCols);                    // 20261031 ZJH 取出这些像素的坐标
    const Hlong nCount = htRows.Length();                        // 20261021 ZJH 个数
    if (nCount == 0) return HalconCpp::HRegion();                // 20261021 ZJH 圆里没有这一类：没有可取的
    Hlong nBest = 0;                                             // 20261021 ZJH 最近像素的下标
    double dBest = std::numeric_limits<double>::infinity();      // 20261021 ZJH 最近距离²
    for (Hlong i = 0; i < nCount; ++i) {                         // 20261021 ZJH 逐像素比距离
        const double dr = htRows[i].D() - dRow, dc = htCols[i].D() - dCol;  // 20261031 ZJH 这个像素到光标的行、列差
        if (dr * dr + dc * dc < dBest) {  // 20261031 ZJH 比当前最近的还近
            dBest = dr * dr + dc * dc;    // 20261031 ZJH 更新最近距离²
            nBest = i;                    // 20261031 ZJH 记下下标
        }
    }
    // 20261021 ZJH 最近像素所在的那个连通域
    return hoClass.Connection().SelectRegionPoint(htRows[nBest].L(), htCols[nBest].L());
}

// 20261021 ZJH 区域是不是空（未初始化或 0 个对象或面积 0）
bool emptyRegion(const HalconCpp::HRegion& hoRegion) {
    if (!hoRegion.IsInitialized() || hoRegion.CountObj() < 1) return true;   // 20261021 ZJH 没有对象
    HalconCpp::HTuple htR, htC;  // 20261031 ZJH 面积算子顺带输出的中心行列，这里不用
    return hoRegion.AreaCenter(&htR, &htC)[0].D() <= 0.0;                   // 20261021 ZJH 空区域面积 0
}

// 20261021 ZJH 读斑点当前分割方式（没写 / 不认识按 fixed）
QString blobSegMode(const QVariantMap& mapCur) {
    const QString s = mapCur.value(kSegMode, QStringLiteral("fixed")).toString();   // 20261021 ZJH 插件缺省 fixed
    // 20261031 ZJH 插件认得的分割方式
    static const QStringList s_lstKnown{QStringLiteral("fixed"), QStringLiteral("auto"), QStringLiteral("dyn"), QStringLiteral("var"),
                                        QStringLiteral("block"), QStringLiteral("regionGrow"), QStringLiteral("watershed")};
    return s_lstKnown.contains(s) ? s : QStringLiteral("fixed");                   // 20261021 ZJH 不认识的按 fixed
}

}   // namespace

// 20261031 ZJH 失败的建议：带上工具种类与原因
TouchProposal failedProposal(TouchTool eTool, const QString& strWhy) {
    TouchProposal p;      // 20261021 ZJH bOk 缺省假
    p.eTool = eTool;      // 20261021 ZJH 哪类
    p.strWhy = strWhy;    // 20261021 ZJH 原因
    return p;             // 20261031 ZJH 返回失败建议
}

// 20261031 ZJH 光标周围取一个边长约 2·dHalf 的窗口，夹到图内，定义域缩到窗口
bool domainWindow(const HalconCpp::HImage& img, double dRow, double dCol, double dHalf, DomainWindow* pOut) {
    Hlong nW = 0, nH = 0;                     // 20261021 ZJH 原图尺寸
    img.GetImageSize(&nW, &nH);               // 20261031 ZJH 取原图宽高
    pOut->nImgW = nW;  // 20261031 ZJH 记下原图宽
    pOut->nImgH = nH;  // 20261031 ZJH 记下原图高
    pOut->nR0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dRow - dHalf)));        // 20261021 ZJH 上
    pOut->nC0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dCol - dHalf)));        // 20261021 ZJH 左
    pOut->nR1 = std::min<Hlong>(nH - 1, static_cast<Hlong>(std::ceil(dRow + dHalf)));    // 20261021 ZJH 下
    pOut->nC1 = std::min<Hlong>(nW - 1, static_cast<Hlong>(std::ceil(dCol + dHalf)));    // 20261021 ZJH 右
    if (pOut->nR1 - pOut->nR0 < 4 || pOut->nC1 - pOut->nC0 < 4) return false;            // 20261021 ZJH 光标在图外 / 窗口太小
    HalconCpp::HRegion hoRect;                                                            // 20261021 ZJH 窗口区域
    // 20261031 ZJH 生成窗口矩形
    hoRect.GenRectangle1(static_cast<double>(pOut->nR0), static_cast<double>(pOut->nC0), static_cast<double>(pOut->nR1), static_cast<double>(pOut->nC1));
    pOut->img = img.ReduceDomain(hoRect);     // 20261021 ZJH 定义域缩到窗口：后面的算子只算窗内，坐标仍是原图的
    return true;  // 20261031 ZJH 窗口可用
}

namespace {

// 20261021 ZJH 一个窗口里取一次件。返回值：0 = 取到；1 = 件挨着窗边（放大窗口可能取得到）；2 = 别的原因（pWhy 已写）；
// 3 = 窗里灰度太平（pWhy 已写；窗口整个落在大件里面时也是这样，放大窗口可能取得到）
int objectInWindow(const HalconCpp::HImage& img8, double dRow, double dCol, double dHalf, double dPick, PickedObject* pOut, QString* pWhy, bool* pAtImageEdge) {
    auto bad = [pWhy](const QString& s) {   // 20261021 ZJH 写原因、返回「别的原因」
        if (pWhy) *pWhy = s;                // 20261031 ZJH 调用方要原因才写
        return 2;  // 20261031 ZJH 返回「别的原因」
    };
    auto flat = [pWhy]() {                  // 20261021 ZJH 窗里太平：写原因、返回 3（调用方可放大窗口再试）
        if (pWhy) *pWhy = QCoreApplication::translate("TouchSample", "这里灰度太平，分不出件和背景");  // 20261031 ZJH 调用方要原因才写
        return 3;     // 20261031 ZJH 返回「太平」
    };
    DomainWindow w;   // 20261021 ZJH 窗口
    // 20261031 ZJH 窗口建不起来：光标在图外
    if (!domainWindow(img8, dRow, dCol, dHalf, &w)) return bad(QCoreApplication::translate("TouchSample", "光标在图外"));
    // 20261021 ZJH ① 窗内大津阈值：只要 UsedThreshold，两类按本模块口径（暗 [0, t]、亮 [t + 1, 255]）自己分，与写进斑点的灰度区间同一口径
    HalconCpp::HTuple htUsed;   // 20261021 ZJH 大津阈值
    w.img.BinaryThreshold(HalconCpp::HString("max_separability"), HalconCpp::HString("dark"), &htUsed);  // 20261031 ZJH 按最大可分性求阈值，结果区域不用
    const double dT = std::floor(htUsed[0].D());                                   // 20261021 ZJH 取整（区间按整数灰度）
    // 20261021 ZJH Q16b 评审 A-5：整窗饱和 / 全黑时大津落在两端，[t + 1, 255] 会上下限倒挂（HALCON 当场报错）——按「太平」拒绝
    if (dT < 0.0 || dT >= 254.0) return flat();
    const HalconCpp::HRegion hoDark = classRegion(w.img, dT, false);              // 20261021 ZJH 暗类
    const HalconCpp::HRegion hoLight = classRegion(w.img, dT, true);              // 20261021 ZJH 亮类
    if (emptyRegion(hoDark) || emptyRegion(hoLight)) return flat();                // 20261031 ZJH 有一类是空的：分不出件和背景
    HalconCpp::HTuple htDev;                                                       // 20261021 ZJH 标准差（不用）
    const double dMeanDark = hoDark.Intensity(w.img, &htDev)[0].D();              // 20261021 ZJH 暗类均值
    const double dMeanLight = hoLight.Intensity(w.img, &htDev)[0].D();            // 20261021 ZJH 亮类均值
    if (dMeanLight - dMeanDark < kMinClassGap) return flat();                     // 20261031 ZJH 两类均值差太小：分不开
    // 20261021 ZJH ② 光标像素属哪一类；取它所在的连通域
    // 20261021 ZJH 光标像素（夹到图内：光标停在最后半个像素上时 lround 会落到图外一格）
    const Hlong nRow = std::clamp<Hlong>(static_cast<Hlong>(std::lround(dRow)), 0, w.nImgH - 1);
    const Hlong nCol = std::clamp<Hlong>(static_cast<Hlong>(std::lround(dCol)), 0, w.nImgW - 1);  // 20261031 ZJH 光标列，夹到图内
    const double dGray = img8.GetGrayval(nRow, nCol)[0].D();                      // 20261021 ZJH 光标处灰度
    bool bLight = dGray > dT;                                                      // 20261021 ZJH 亮类
    // 20261031 ZJH 光标所在那一类里，含光标像素的连通域
    HalconCpp::HRegion hoObj = (bLight ? hoLight : hoDark).Connection().SelectRegionPoint(nRow, nCol);
    // 20261021 ZJH ③ 光标所在连通域挨着窗边 = 光标停在背景上（或件比窗大）：改取拾取半径内另一类最近的连通域
    if (emptyRegion(hoObj) || touchesWindow(hoObj, w)) {
        const HalconCpp::HRegion hoOther = nearestComponent(bLight ? hoDark : hoLight, dRow, dCol, dPick);  // 20261031 ZJH 另一类里离光标最近的连通域
        if (emptyRegion(hoOther) || touchesWindow(hoOther, w)) {  // 20261031 ZJH 也没有或也挨着窗边
            // 20261021 ZJH Q16b 评审 A-1：窗口四边有哪条就是图边（窗口被夹过），件贴图边时放大窗口也没用
            if (pAtImageEdge) *pAtImageEdge = w.nR0 == 0 || w.nC0 == 0 || w.nR1 == w.nImgH - 1 || w.nC1 == w.nImgW - 1;
            return 1;       // 20261031 ZJH 告诉调用方挨着窗边
        }
        hoObj = hoOther;    // 20261021 ZJH 换成另一类的那个件
        bLight = !bLight;   // 20261021 ZJH 明暗跟着换
    }
    // 20261021 ZJH ④ 件的面积、外接框、内外均值
    HalconCpp::HTuple htR, htC;
    const double dArea = hoObj.AreaCenter(&htR, &htC)[0].D();                     // 20261021 ZJH 面积
    // 20261031 ZJH 太小像噪点：拒绝
    if (dArea < kMinObjectArea) return bad(QCoreApplication::translate("TouchSample", "光标下的件太小（%1 px²），像噪点").arg(dArea));
    Hlong nR1 = 0, nC1 = 0, nR2 = 0, nC2 = 0;  // 20261031 ZJH 件的外接框
    hoObj.SmallestRectangle1(&nR1, &nC1, &nR2, &nC2);  // 20261031 ZJH 求件的外接框
    // 20261021 ZJH 周围一圈：外扩约四分之一短边（至少 3 px）减去件本身，限在窗内
    const double dRing = std::max(3.0, 0.25 * static_cast<double>(std::min(nR2 - nR1, nC2 - nC1) + 1));
    // 20261031 ZJH 外扩一圈、减掉件本身、限在窗内，得到周围的环
    const HalconCpp::HRegion hoRing = hoObj.DilationCircle(dRing).Difference(hoObj).Intersection(w.img.GetDomain());
    pOut->hoRegion = hoObj;  // 20261031 ZJH 记下件的区域
    pOut->dThreshold = dT;   // 20261031 ZJH 记下大津阈值
    pOut->bLight = bLight;   // 20261031 ZJH 记下件是亮是暗
    pOut->dArea = dArea;     // 20261031 ZJH 记下面积
    pOut->dRow1 = static_cast<double>(nR1);  // 20261031 ZJH 外接框上
    pOut->dCol1 = static_cast<double>(nC1);  // 20261031 ZJH 外接框左
    pOut->dRow2 = static_cast<double>(nR2);  // 20261031 ZJH 外接框下
    pOut->dCol2 = static_cast<double>(nC2);  // 20261031 ZJH 外接框右
    pOut->dMeanIn = hoObj.Intensity(img8, &htDev)[0].D();                                   // 20261021 ZJH 件内均值
    pOut->dMeanRing = emptyRegion(hoRing) ? pOut->dMeanIn : hoRing.Intensity(img8, &htDev)[0].D();   // 20261021 ZJH 外圈均值
    return 0;   // 20261021 ZJH 取到
}

}   // namespace

// 20261031 ZJH 从参数表里读一个数，读不出或非有限就用缺省
double numberOr(const QVariantMap& map, const QString& strKey, double dDefault) {
    bool bOk = false;                                   // 20261021 ZJH 读得出数
    const double d = map.value(strKey).toDouble(&bOk);  // 20261021 ZJH 字符串 / 数都认
    return bOk && std::isfinite(d) ? d : dDefault;      // 20261021 ZJH 读不出用缺省
}

// 20261031 ZJH 取光标下的件：先按原窗取，挨着窗边或灰度太平时放大窗口再取一次
bool objectAt(const HalconCpp::HImage& img8, double dRow, double dCol, double dHalf, double dPick, PickedObject* pOut, QString* pWhy) {
    bool bEdge = false;   // 20261021 ZJH 挨着的那条窗边是不是图边
    int nRc = objectInWindow(img8, dRow, dCol, dHalf, dPick, pOut, pWhy, &bEdge);  // 20261031 ZJH 先按原窗取
    if ((nRc == 1 && !bEdge) || nRc == 3) {  // 20261031 ZJH 挨着窗边但不贴图边，或窗里太平
        // 20261021 ZJH Q16b 评审 A-1：件比取样窗大（窗口受缩放上限所限，大件在任何缩放下都挨窗边），或窗口整个落在大件里面（看着是平的）：
        // 窗口放大四倍再取一次
        nRc = objectInWindow(img8, dRow, dCol, kRetryWindowFactor * dHalf, dPick, pOut, pWhy, &bEdge);
    }
    if (nRc == 1) {   // 20261021 ZJH 还是挨着窗边：说清是贴图边还是件太大
        if (pWhy) {   // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 按是否贴图边给出不同提示
            *pWhy = bEdge ? QCoreApplication::translate("TouchSample", "光标下的件贴着图边（或光标停在背景上）：换一个完整的件")
                          : QCoreApplication::translate("TouchSample", "光标下没有完整的件：停在件上（特别大的件取样取不到，手调参数）");
        }
        return false;  // 20261031 ZJH 取不到
    }
    return nRc == 0;   // 20261021 ZJH 取到 / 别的原因（pWhy 已写）
}

// 20261031 ZJH 区域轮廓转成叠加折线，每条轮廓点数抽稀到 nMaxPts 以内
QVector<abi::OverlayItem> regionOutlines(const HalconCpp::HRegion& hoRegion, int nMaxPts) {
    QVector<abi::OverlayItem> vec;                                                       // 20261021 ZJH 每条轮廓一条折线
    const HalconCpp::HXLDCont hoCont = hoRegion.GenContourRegionXld("border");           // 20261021 ZJH 不连通的区域出多条轮廓
    const Hlong nConts = hoCont.CountObj();                                              // 20261021 ZJH 轮廓条数
    for (Hlong k = 1; k <= nConts && k <= 64; ++k) {                                     // 20261021 ZJH 逐条（HALCON 1 起；最多画 64 条）
        abi::OverlayItem it;                                                             // 20261021 ZJH 折线图元
        it.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 图元种类：折线
        HalconCpp::HTuple htRows, htCols;                                                // 20261021 ZJH 这一条的点
        hoCont.SelectObj(k).GetContourXld(&htRows, &htCols);  // 20261031 ZJH 取第 k 条轮廓的点
        const Hlong nCount = htRows.Length();                                            // 20261021 ZJH 点数
        const Hlong nStep = std::max<Hlong>(1, (nCount + nMaxPts - 1) / std::max(1, nMaxPts));   // 20261021 ZJH 抽稀步长
        for (Hlong i = 0; i < nCount; i += nStep) it.pts.push_back(QPointF(htCols[i].D(), htRows[i].D()));   // 20261021 ZJH x = 列、y = 行
        if (it.pts.isEmpty()) continue;                                                  // 20261021 ZJH 空轮廓不画
        it.pts.push_back(it.pts.first());                                                // 20261021 ZJH 闭合
        vec.push_back(it);  // 20261031 ZJH 收下这一条
    }
    return vec;             // 20261031 ZJH 返回全部折线
}

// 20261031 ZJH 正框的四角闭合折线，供预览
abi::OverlayItem rect1Outline(double dR1, double dC1, double dR2, double dC2) {
    abi::OverlayItem it;   // 20261021 ZJH 四角闭合折线
    it.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 图元种类：折线
    // 20261031 ZJH 按列、行顺序依次连四角，回到起点闭合
    it.pts = {QPointF(dC1, dR1), QPointF(dC2, dR1), QPointF(dC2, dR2), QPointF(dC1, dR2), QPointF(dC1, dR1)};
    return it;             // 20261031 ZJH 返回折线
}

// 20261031 ZJH 上、左、下、右四个值组成 rect1 参数
QVariantMap rect1Map(double dR1, double dC1, double dR2, double dC2) {
    // 20261031 ZJH 键名 r1、c1、r2、c2
    return QVariantMap{{QStringLiteral("r1"), dR1}, {QStringLiteral("c1"), dC1}, {QStringLiteral("r2"), dR2}, {QStringLiteral("c2"), dC2}};
}

// 20261031 ZJH 正框四边各外扩 dMargin，夹到图内并取整到像素
void expandRect1(double* pR1, double* pC1, double* pR2, double* pC2, double dMargin, Hlong nImgW, Hlong nImgH) {
    *pR1 = std::max(0.0, std::floor(*pR1 - dMargin));                                    // 20261021 ZJH 上
    *pC1 = std::max(0.0, std::floor(*pC1 - dMargin));                                    // 20261021 ZJH 左
    *pR2 = std::min(static_cast<double>(nImgH - 1), std::ceil(*pR2 + dMargin));          // 20261021 ZJH 下
    *pC2 = std::min(static_cast<double>(nImgW - 1), std::ceil(*pC2 + dMargin));          // 20261021 ZJH 右
}

// 20261031 ZJH rect1 参数合不合法
bool rect1Valid(const QVariantMap& roi) {
    bool b1 = false, b2 = false, b3 = false, b4 = false;   // 20261021 ZJH 四个值都读得出数
    const double dR1 = roi.value(QStringLiteral("r1")).toDouble(&b1);  // 20261031 ZJH 读上
    const double dC1 = roi.value(QStringLiteral("c1")).toDouble(&b2);  // 20261031 ZJH 读左
    const double dR2 = roi.value(QStringLiteral("r2")).toDouble(&b3);  // 20261031 ZJH 读下
    const double dC2 = roi.value(QStringLiteral("c2")).toDouble(&b4);  // 20261031 ZJH 读右
    if (!(b1 && b2 && b3 && b4)) return false;                                                                   // 20261021 ZJH 缺键 / 不是数
    if (!std::isfinite(dR1) || !std::isfinite(dC1) || !std::isfinite(dR2) || !std::isfinite(dC2)) return false;  // 20261021 ZJH 非有限
    return dR1 < dR2 && dC1 < dC2;                                                                               // 20261021 ZJH 有面积
}

// 20261031 ZJH 斑点取样：取光标下的件，按当前分割方式写灰度或对比度，面积取件的 0.5 到 1.5 倍
TouchProposal proposeBlob(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt) {
    // 20261021 ZJH 斑点的灰度区间是 0–255 的灰度值：只认 8 位图（16 位图写进去的区间对不上工具读到的灰度）
    if (QString::fromUtf8(img.GetImageType().S().Text()) != QStringLiteral("byte")) {
        // 20261031 ZJH 返回失败：非 8 位图
        return failedProposal(TouchTool::Blob, QCoreApplication::translate("TouchSample", "斑点取样只认 8 位图"));
    }
    PickedObject obj;   // 20261021 ZJH 光标下的件
    QString strWhy;     // 20261031 ZJH 取不到件时的原因
    // 20261031 ZJH 取不到件：带原因返回失败
    if (!objectAt(img, dRow, dCol, 2.0 * opt.dSearchHalfPx, opt.dPickRadiusPx, &obj, &strWhy)) return failedProposal(TouchTool::Blob, strWhy);
    TouchProposal p;                  // 20261021 ZJH 建议
    p.bOk = true;                     // 20261031 ZJH 建议有效
    p.eTool = TouchTool::Blob;           // 20261031 ZJH 是斑点建议
    p.nPolarity = obj.bLight ? 1 : -1;   // 20261021 ZJH 明暗口径（放宽时比对）
    const QString strMode = blobSegMode(opt.mapCur);   // 20261021 ZJH 当前分割方式
    const double dLong = std::max(obj.dRow2 - obj.dRow1, obj.dCol2 - obj.dCol1) + 1.0;   // 20261021 ZJH 件外接框长边
    QString strGray;   // 20261021 ZJH 一句话里的分割部分
    if (strMode == QStringLiteral("fixed")) {          // 20261031 ZJH 固定阈值档
        // 20261021 ZJH 固定阈值：灰度区间（亮件 [t + 1, 255]、暗件 [0, t]），与取件同一口径
        p.params.insert(kGrayMin, obj.bLight ? obj.dThreshold + 1.0 : 0.0);
        p.params.insert(kGrayMax, obj.bLight ? 255.0 : obj.dThreshold);  // 20261031 ZJH 上限：亮件到 255，暗件到阈值
        // 20261031 ZJH 一句话里的灰度部分
        strGray = obj.bLight ? QCoreApplication::translate("TouchSample", "灰度 ≥ %1").arg(obj.dThreshold + 1.0)
                             : QCoreApplication::translate("TouchSample", "灰度 ≤ %1").arg(obj.dThreshold);
    } else {  // 20261031 ZJH 其余各档都是自适应
        // 20261021 ZJH 自适应各档：极性
        p.params.insert(kPolarity, obj.bLight ? QStringLiteral("light") : QStringLiteral("dark"));
        if (strMode == QStringLiteral("dyn") || strMode == QStringLiteral("var")) {  // 20261031 ZJH 动态与方差档才有掩码
            // 20261021 ZJH 动态 / 方差阈值：掩码要比件大（约两倍长边），局部均值才主要是背景
            p.params.insert(kMaskSize, oddMask(2.0 * dLong + 1.0));
        }
        // 20261021 ZJH 对比度类的键 = 0.4 × 件与周围的灰度差（Q16b 评审 B-5：MERLIC Detect Stain 的 Stain Contrast）：
        // dyn 写偏移（插件 2–255）、var 写最小灰度差（0–255）、block 写格子灰度差（0–255）；regionGrow / watershed 的容差不是对比度口径，不写
        const double dContrast = kDynOffsetFrac * std::abs(obj.dMeanIn - obj.dMeanRing);
        // 20261031 ZJH 动态档写偏移，夹到插件允许的范围
        if (strMode == QStringLiteral("dyn")) p.params.insert(kDynOffset, std::clamp(std::round(dContrast), 2.0, 255.0));
        // 20261031 ZJH 方差档写最小灰度差
        if (strMode == QStringLiteral("var")) p.params.insert(kVarAbs, std::clamp(std::round(dContrast), 0.0, 255.0));
        // 20261031 ZJH 分段均值差档写格子灰度差
        if (strMode == QStringLiteral("block")) p.params.insert(kBlockOffset, std::clamp(std::round(dContrast), 0.0, 255.0));
        strGray = QString();   // 20261021 ZJH 自适应档不报灰度
    }
    // 20261021 ZJH 面积范围：0.5–1.5 倍（下限至少 1，同插件 varMin）
    const double dAreaMin = std::max(1.0, std::floor(kAreaLoFrac * obj.dArea));
    const double dAreaMax = std::max(dAreaMin, std::ceil(kAreaHiFrac * obj.dArea));  // 20261031 ZJH 面积上限，至少不小于下限
    p.params.insert(kAreaMin, dAreaMin);            // 20261031 ZJH 写面积下限
    p.params.insert(kAreaMax, dAreaMax);            // 20261031 ZJH 写面积上限
    p.vecPreview += regionOutlines(obj.hoRegion);   // 20261021 ZJH 预览：件的轮廓
    // 20261031 ZJH 亮斑还是暗斑
    const QString strKind = obj.bLight ? QCoreApplication::translate("TouchSample", "亮斑") : QCoreApplication::translate("TouchSample", "暗斑");
    // 20261031 ZJH 面积说明：件面积与建议范围
    const QString strArea = QCoreApplication::translate("TouchSample", "面积 %1 px² → %2–%3").arg(obj.dArea).arg(dAreaMin).arg(dAreaMax);
    // 20261031 ZJH 摘要：固定档带灰度部分，自适应档不带
    p.strSummary = strGray.isEmpty() ? QStringLiteral("%1 · %2").arg(strKind, strArea) : QStringLiteral("%1 · %2 · %3").arg(strKind, strGray, strArea);
    return p;  // 20261031 ZJH 返回建议
}

// 20261031 ZJH Ctrl 单击放宽：新件的范围与当前参数取并集，明暗相反时失败
TouchProposal widenBlob(const TouchProposal& p, const QVariantMap& curParams) {
    if (!p.bOk || p.eTool != TouchTool::Blob) return p;   // 20261021 ZJH 不是斑点建议：原样
    TouchProposal q = p;                                  // 20261021 ZJH 放宽后的建议
    const QString strMode = blobSegMode(curParams);       // 20261021 ZJH 当前分割方式
    const QString strFlip = QCoreApplication::translate("TouchSample", "明暗与本工具相反，包不进来——另加一个斑点工具");  // 20261031 ZJH 明暗相反时的提示
    if (p.params.contains(kGrayMin)) {                    // 20261031 ZJH 建议里有灰度区间：是固定阈值档
        // 20261021 ZJH 固定阈值：当前区间是哪种口径（暗件 [0, x<255]、亮件 [x>0, 255]；两头都不贴 = 中间段，不判明暗）
        const double dCurMin = numberOr(curParams, kGrayMin, 0.0);
        const double dCurMax = numberOr(curParams, kGrayMax, 128.0);   // 20261021 ZJH 插件缺省 [0, 128]
        const bool bCurDark = dCurMin <= 0.5 && dCurMax < 254.5;     // 20261021 ZJH 暗件口径
        const bool bCurLight = dCurMax >= 254.5 && dCurMin > 0.5;    // 20261021 ZJH 亮件口径
        if ((p.nPolarity > 0 && bCurDark) || (p.nPolarity < 0 && bCurLight)) return failedProposal(TouchTool::Blob, strFlip);   // 20261021 ZJH 取舍 B-i
        q.params.insert(kGrayMin, std::min(dCurMin, p.params.value(kGrayMin).toDouble()));   // 20261021 ZJH 下限取小
        q.params.insert(kGrayMax, std::max(dCurMax, p.params.value(kGrayMax).toDouble()));   // 20261021 ZJH 上限取大
    } else if (strMode != QStringLiteral("fixed")) {  // 20261031 ZJH 非固定阈值的自适应档
        // 20261021 ZJH 自适应档：极性不同就包不进来
        if (curParams.value(kPolarity, QStringLiteral("light")).toString() != p.params.value(kPolarity).toString()) return failedProposal(TouchTool::Blob, strFlip);
        if (p.params.contains(kMaskSize)) q.params.insert(kMaskSize, std::max(static_cast<int>(numberOr(curParams, kMaskSize, kMaskMin)), p.params.value(kMaskSize).toInt()));   // 20261021 ZJH 掩码取大
        if (p.params.contains(kDynOffset)) q.params.insert(kDynOffset, std::min(numberOr(curParams, kDynOffset, 255.0), p.params.value(kDynOffset).toDouble()));   // 20261021 ZJH 偏移取小（更宽松）
        if (p.params.contains(kVarAbs)) q.params.insert(kVarAbs, std::min(numberOr(curParams, kVarAbs, 255.0), p.params.value(kVarAbs).toDouble()));             // 20261021 ZJH 最小灰度差取小
        if (p.params.contains(kBlockOffset)) q.params.insert(kBlockOffset, std::min(numberOr(curParams, kBlockOffset, 255.0), p.params.value(kBlockOffset).toDouble()));   // 20261021 ZJH 格子灰度差取小
    }
    // 20261021 ZJH 面积并集（当前上限是缺省 1e9 = 不限：并集仍不限）
    const double dAreaMin = std::min(numberOr(curParams, kAreaMin, 20.0), p.params.value(kAreaMin).toDouble());
    // 20261031 ZJH 面积上限取大
    const double dAreaMax = std::max(numberOr(curParams, kAreaMax, kAreaUnlimited), p.params.value(kAreaMax).toDouble());
    q.params.insert(kAreaMin, dAreaMin);  // 20261031 ZJH 写面积下限
    q.params.insert(kAreaMax, dAreaMax);  // 20261031 ZJH 写面积上限
    // 20261031 ZJH 面积说明：上限不限时只写下限
    const QString strArea = dAreaMax >= kAreaUnlimited ? QCoreApplication::translate("TouchSample", "面积 ≥ %1").arg(dAreaMin)
                                                       : QCoreApplication::translate("TouchSample", "面积 %1–%2").arg(dAreaMin).arg(dAreaMax);
    if (q.params.contains(kGrayMin)) {    // 20261031 ZJH 固定阈值档：摘要带灰度区间
        // 20261031 ZJH 摘要：放宽后的灰度区间与面积
        q.strSummary = QCoreApplication::translate("TouchSample", "放宽：灰度 %1–%2 · %3").arg(q.params.value(kGrayMin).toDouble()).arg(q.params.value(kGrayMax).toDouble()).arg(strArea);
    } else {  // 20261031 ZJH 自适应档
        q.strSummary = QCoreApplication::translate("TouchSample", "放宽：%1").arg(strArea);  // 20261031 ZJH 摘要只写面积
    }
    return q;  // 20261031 ZJH 返回放宽后的建议
}

// 20261031 ZJH 三个匹配的取样：件的外接框外扩成模型框，按工具类型核纹理或边缘够不够
TouchProposal proposeMatch(const HalconCpp::HImage& img, TouchTool eTool, double dRow, double dCol, const TouchOptions& opt) {
    const HalconCpp::HImage img8 = asByte(img);   // 20261021 ZJH 只要几何：非 8 位拉伸成 8 位
    PickedObject obj;   // 20261021 ZJH 光标下的件
    QString strWhy;     // 20261031 ZJH 取不到件时的原因
    // 20261031 ZJH 取不到件：带原因返回失败
    if (!objectAt(img8, dRow, dCol, 2.0 * opt.dSearchHalfPx, opt.dPickRadiusPx, &obj, &strWhy)) return failedProposal(eTool, strWhy);
    Hlong nW = 0, nH = 0;  // 20261031 ZJH 图宽、图高
    img8.GetImageSize(&nW, &nH);  // 20261031 ZJH 取图宽高，外扩时夹到图内
    // 20261021 ZJH 模型框 = 件的外接框外扩 0.1 × 长边（至少 4 px），夹到图内
    const double dLong = std::max(obj.dRow2 - obj.dRow1, obj.dCol2 - obj.dCol1) + 1.0;
    double dR1 = obj.dRow1, dC1 = obj.dCol1, dR2 = obj.dRow2, dC2 = obj.dCol2;  // 20261031 ZJH 件的外接框，下面就地外扩
    expandRect1(&dR1, &dC1, &dR2, &dC2, std::max(4.0, kModelMarginFrac * dLong), nW, nH);  // 20261031 ZJH 外扩 0.1 倍长边，至少 4 px
    if (dR2 - dR1 + 1.0 < kModelBoxMin || dC2 - dC1 + 1.0 < kModelBoxMin) {                // 20261031 ZJH 任一边不够长就建不起模型
        // 20261031 ZJH 返回失败，写明下限
        return failedProposal(eTool, QCoreApplication::translate("TouchSample", "件太小（模型框不到 %1 px）：换一个大一点的件").arg(kModelBoxMin));
    }
    TouchProposal p;   // 20261021 ZJH 建议
    p.bOk = true;      // 20261031 ZJH 建议有效
    p.eTool = eTool;   // 20261031 ZJH 是哪种匹配
    p.strRoiKey = QStringLiteral("modelRoi");   // 20261021 ZJH 三个匹配同名（rect1）
    p.roi = rect1Map(dR1, dC1, dR2, dC2);       // 20261031 ZJH 模型框参数
    HalconCpp::HRegion hoBox;                   // 20261021 ZJH 模型框区域
    hoBox.GenRectangle1(dR1, dC1, dR2, dC2);    // 20261031 ZJH 生成模型框区域
    // 20261031 ZJH 模型框尺寸说明
    const QString strSize = QCoreApplication::translate("TouchSample", "模型框 %1 × %2").arg(dC2 - dC1 + 1.0).arg(dR2 - dR1 + 1.0);
    if (eTool == TouchTool::NccMatch) {         // 20261031 ZJH 灰度匹配
        // 20261021 ZJH NCC 看纹理：框内灰度标准差
        HalconCpp::HTuple htDev;
        hoBox.Intensity(img8, &htDev);      // 20261031 ZJH 求框内灰度标准差
        const double dDev = htDev[0].D();   // 20261021 ZJH 标准差
        p.bPoor = dDev < kMinNccDeviation;   // 20261021 ZJH 纹理太弱
        // 20261031 ZJH 摘要：纹理太弱时提示可能不稳
        p.strSummary = p.bPoor ? QCoreApplication::translate("TouchSample", "%1 · 纹理太弱（σ %2），灰度匹配可能不稳").arg(strSize).arg(dDev, 0, 'f', 1)
                               : QCoreApplication::translate("TouchSample", "%1 · 纹理 σ %2").arg(strSize).arg(dDev, 0, 'f', 1);
    } else {  // 20261031 ZJH 形状匹配与形变匹配
        // 20261021 ZJH 形状 / 形变看边：框内 Sobel 幅值 ≥ 对比度门槛的像素数
        const double dContrast = numberOr(opt.mapCur, QStringLiteral("contrast"), 0.0);   // 20261021 ZJH 工具对比度（0 = auto）
        const double dGate = dContrast > 0.0 ? dContrast : kDefaultContrast;              // 20261021 ZJH 数边的门槛
        const HalconCpp::HImage hoAmp = img8.ReduceDomain(hoBox).SobelAmp("sum_abs", 3);   // 20261021 ZJH 框内梯度幅值
        HalconCpp::HTuple htR, htC;          // 20261031 ZJH 面积算子顺带输出的中心行列，这里不用
        const HalconCpp::HRegion hoEdge = hoAmp.Threshold(dGate, 65535.0);                // 20261021 ZJH 够强的边缘像素（上限放宽：幅值图可能不是 8 位）
        const double dEdges = emptyRegion(hoEdge) ? 0.0 : hoEdge.AreaCenter(&htR, &htC)[0].D();  // 20261031 ZJH 边缘像素数
        p.bPoor = dEdges < kMinModelEdges;   // 20261021 ZJH 边太少
        // 20261031 ZJH 摘要：边太少时提示可能不稳
        p.strSummary = p.bPoor ? QCoreApplication::translate("TouchSample", "%1 · 边太少（%2 点），模型可能不稳").arg(strSize).arg(dEdges)
                               : QCoreApplication::translate("TouchSample", "%1 · 边 %2 点").arg(strSize).arg(dEdges);
    }
    p.vecPreview += regionOutlines(obj.hoRegion);                   // 20261021 ZJH 预览：件的轮廓
    p.vecPreview.push_back(rect1Outline(dR1, dC1, dR2, dC2));       // 20261021 ZJH 与模型框
    return p;  // 20261031 ZJH 返回建议
}

// 20261031 ZJH 斑点与三个匹配的预检，不过时写原因
bool validateObjects(TouchTool eTool, const QVariantMap& roi, const QVariantMap& merged, QString* pWhy) {
    auto bad = [pWhy](const QString& s) {   // 20261021 ZJH 写原因、返回假
        if (pWhy) *pWhy = s;                // 20261031 ZJH 调用方要原因才写
        return false;                       // 20261031 ZJH 返回假
    };
    if (eTool == TouchTool::Blob) {         // 20261031 ZJH 斑点
        // 20261021 ZJH 斑点：灰度 / 面积区间不倒挂，掩码为 3–201 的奇数（同 BlobParams 的校验）
        if (numberOr(merged, kGrayMin, 0.0) > numberOr(merged, kGrayMax, 128.0)) return bad(QCoreApplication::translate("TouchSample", "灰度下限大于上限"));
        // 20261031 ZJH 面积区间倒挂
        if (numberOr(merged, kAreaMin, 20.0) > numberOr(merged, kAreaMax, kAreaUnlimited)) return bad(QCoreApplication::translate("TouchSample", "面积下限大于上限"));
        const int nMask = static_cast<int>(numberOr(merged, kMaskSize, 15.0));  // 20261031 ZJH 掩码尺寸，缺省 15
        // 20261031 ZJH 掩码不是 3 到 201 的奇数
        if (nMask < kMaskMin || nMask > kMaskMax || nMask % 2 == 0) return bad(QCoreApplication::translate("TouchSample", "掩码尺寸 %1 要是 3–201 的奇数").arg(nMask));
        return true;  // 20261031 ZJH 斑点各项都过
    }
    // 20261021 ZJH 三个匹配：模型框是有面积的 rect1
    const QVariantMap r = roi.isEmpty() ? merged.value(QStringLiteral("modelRoi")).toMap() : roi;
    // 20261109 ZJH R1：模型框也可能是转过的 rect2 五键（模板页拖过手柄）——五个数都是有限数、两个半长为正才算有面积；老四键照旧 rect1Valid
    if (r.contains(QStringLiteral("len1"))) {
        bool b1 = false, b2 = false, b3 = false, b4 = false, b5 = false;              // 20261109 ZJH 五个值都读得出数
        const double dRow = r.value(QStringLiteral("row")).toDouble(&b1);           // 20261109 ZJH 中心行
        const double dCol = r.value(QStringLiteral("col")).toDouble(&b2);           // 20261109 ZJH 中心列
        const double dPhi = r.value(QStringLiteral("phi")).toDouble(&b3);           // 20261109 ZJH 转角
        const double dLen1 = r.value(QStringLiteral("len1")).toDouble(&b4);         // 20261109 ZJH 半长
        const double dLen2 = r.value(QStringLiteral("len2")).toDouble(&b5);         // 20261109 ZJH 半宽
        const bool bOk = b1 && b2 && b3 && b4 && b5 && std::isfinite(dRow) && std::isfinite(dCol) && std::isfinite(dPhi)
                         && std::isfinite(dLen1) && std::isfinite(dLen2) && dLen1 > 0.0 && dLen2 > 0.0;   // 20261109 ZJH 有面积
        if (!bOk) return bad(QCoreApplication::translate("TouchSample", "模型框要有面积"));   // 20261109 ZJH 同下面那句
        return true;                                                                 // 20261109 ZJH 匹配各项都过
    }
    if (!rect1Valid(r)) return bad(QCoreApplication::translate("TouchSample", "模型框要有面积"));  // 20261031 ZJH 模型框无效
    return true;  // 20261031 ZJH 匹配各项都过
}

// 20261031 ZJH 这一帧的正框换到参考系：参考系里能盖住它的正框
QVariantMap rect1ToBase(const QVariantMap& roiImg, const HalconCpp::HHomMat2D& hoBase) {
    // 20261031 ZJH 读出这一帧正框的上、左
    const double dR1 = roiImg.value(QStringLiteral("r1")).toDouble(), dC1 = roiImg.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 读出这一帧正框的下、右
    const double dR2 = roiImg.value(QStringLiteral("r2")).toDouble(), dC2 = roiImg.value(QStringLiteral("c2")).toDouble();
    const double dHalfW = 0.5 * std::abs(dC2 - dC1), dHalfH = 0.5 * std::abs(dR2 - dR1);   // 20261021 ZJH 这一帧的半宽（列向）/ 半高（行向）
    const double dTheta = abi::rotationOfBase(hoBase);                                      // 20261021 ZJH 基准的旋转
    const double dCos = std::abs(std::cos(dTheta)), dSin = std::abs(std::sin(dTheta));      // 20261031 ZJH 旋转角的余弦、正弦取绝对值
    const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, 0.0);                    // 20261021 ZJH 同 placeRect1Roi：按参考系 φ = 0 取缩放
    // 20261021 ZJH 摆正后的框（方向 θ）要盖住这一帧的轴对齐框：取它在旋转系里的外接，再除以缩放回到参考系
    const double dRefHalfW = (dHalfW * dCos + dHalfH * dSin) / std::max(1e-12, sc.dAlongLen1);
    const double dRefHalfH = (dHalfW * dSin + dHalfH * dCos) / std::max(1e-12, sc.dAlongLen2);  // 20261031 ZJH 参考系半高
    const abi::BasePoint pt = abi::transformBasePoint(hoBase.HomMat2dInvert(), 0.5 * (dR1 + dR2), 0.5 * (dC1 + dC2));   // 20261021 ZJH 中心按逆变换
    // 20261031 ZJH 返回参考系里的正框
    return rect1Map(pt.dRow - dRefHalfH, pt.dCol - dRefHalfW, pt.dRow + dRefHalfH, pt.dCol + dRefHalfW);
}

// 20261031 ZJH 参考系里的正框换到这一帧：按基准摆正后的外接正框
QVariantMap rect1FromBase(const QVariantMap& roiRef, const HalconCpp::HHomMat2D& hoBase) {
    // 20261031 ZJH 读出参考系正框的上、左
    const double dR1 = roiRef.value(QStringLiteral("r1")).toDouble(), dC1 = roiRef.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 读出参考系正框的下、右
    const double dR2 = roiRef.value(QStringLiteral("r2")).toDouble(), dC2 = roiRef.value(QStringLiteral("c2")).toDouble();
    const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, 0.0);            // 20261021 ZJH 同 placeRect1Roi
    const double dLen1 = 0.5 * std::abs(dC2 - dC1) * sc.dAlongLen1;                  // 20261021 ZJH 摆正后的半长（沿 θ）
    const double dLen2 = 0.5 * std::abs(dR2 - dR1) * sc.dAlongLen2;                  // 20261021 ZJH 半宽
    const double dTheta = abi::rotationOfBase(hoBase);   // 20261031 ZJH 基准的旋转
    const double dCos = std::abs(std::cos(dTheta)), dSin = std::abs(std::sin(dTheta));  // 20261031 ZJH 旋转角的余弦、正弦取绝对值
    // 20261031 ZJH 中心按基准变换到这一帧
    const abi::BasePoint pt = abi::transformBasePoint(hoBase, 0.5 * (dR1 + dR2), 0.5 * (dC1 + dC2));
    const double dHalfW = dLen1 * dCos + dLen2 * dSin;   // 20261021 ZJH 旋转框在这一帧的外接半宽（列向）
    const double dHalfH = dLen1 * dSin + dLen2 * dCos;   // 20261021 ZJH 外接半高（行向）
    // 20261031 ZJH 返回这一帧的外接正框
    return rect1Map(pt.dRow - dHalfH, pt.dCol - dHalfW, pt.dRow + dHalfH, pt.dCol + dHalfW);
}

}   // namespace quartz::vision::touch::detail
