// 20261021 ZJH Q16b 取样：一维码、二维码、OCR（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §1.4–§1.6）。
// 读码两类：光标附近开窗按工具当前码制解一次码，取光标下的那个符号，写读码框（与码制 / 极性 / 镜像）；
// OCR：窗内大津阈值、少数类当字，取光标下的字符并按行串起来，写识别框与分割参数。
// 参数键照插件 BarCodeParams / DataCodeParams / OcrParams 写一份，一致性由合同用例（TestTouchReaders 末尾那条）钉住
#include "TouchInternal.h"
#include <QCoreApplication>   // QCoreApplication::translate
#include <QPointF>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace quartz::vision::touch::detail {

namespace {

constexpr double kCodeWindowMin = 300.0;    // 20261021 ZJH 读码窗半宽下限（px）：码常比找边的窗口大
constexpr double kOcrWindowMin = 200.0;     // 20261021 ZJH OCR 窗半宽下限（px）
constexpr double kCodeMarginFrac = 0.15;    // 20261021 ZJH 读码框外扩 = 0.15 × 符号长边（至少 10 px）：静区与定位偏一点都还在框里
constexpr double kCodeMarginMin = 10.0;     // 20261021 ZJH 读码框外扩下限
constexpr double kCodeTimeoutMs = 200.0;    // 20261021 ZJH 取样解码的超时上限（ms）：停一次手不能卡太久
constexpr double kOcrPickMin = 20.0;        // 20261021 ZJH OCR 找起点字符的半径下限（px）：字间有空白，光标常停在字缝里
constexpr double kLineRowTol = 0.6;         // 20261021 ZJH 同一行：中心行差 ≤ 0.6 × 起点字高
constexpr double kLineGapFrac = 1.5;        // 20261021 ZJH 行内相邻字符的间隙 ≤ 1.5 × 中位字高
constexpr double kCharMinHeight = 4.0;      // 20261021 ZJH 比这矮的连通域不当字（噪点、标点）
constexpr double kCharMinArea = 3.0;        // 20261021 ZJH 比这小的连通域不当字
constexpr double kOcrTextSide = 0.25;       // 20261021 ZJH OCR 阈值：从字的均值往背景均值走这么多（取舍 B-l）
constexpr double kOcrMinClassGap = 8.0;     // 20261021 ZJH Q16b 变异 R14：两类均值至少差这么多才算有字（同斑点 / 匹配的取件；平的噪声背景不当字）
constexpr double kOcrStripFactor = 3.0;     // 20261021 ZJH Q16b 评审 A-4 / A-7：串字的横条向左右各放到取样窗半宽的这么多倍（不拉整幅宽）
constexpr double kCodeTypeMinMs = 30.0;     // 20261021 ZJH Q16b 评审 A-7：二维码按清单逐个试时每种类型至少给这么多毫秒（总预算 200 ms 平分）

// 20261021 ZJH 区域是不是空（未初始化 / 0 个对象 / 面积 0）
bool emptyText(const HalconCpp::HRegion& hoRegion) {
    if (!hoRegion.IsInitialized() || hoRegion.CountObj() < 1) return true;
    HalconCpp::HTuple htR, htC;
    return hoRegion.AreaCenter(&htR, &htC)[0].D() <= 0.0;
}

// 20261021 ZJH 逗号分隔的清单（去空白、去空项）
QStringList listOf(const QString& str) {
    QStringList lst;   // 20261021 ZJH 结果
    for (const QString& s : str.split(QLatin1Char(','))) {
        const QString t = s.trimmed();
        if (!t.isEmpty()) lst.push_back(t);
    }
    return lst;
}

// 20261021 ZJH 一个符号 / 字符的外接框与离光标的远近
struct Hit {
    int    nIndex = -1;                                            // 20261021 ZJH 第几个（0 起）
    double dDist = std::numeric_limits<double>::infinity();        // 20261021 ZJH 光标到外接框的距离（框内为 0）
};
// 20261021 ZJH 点到 rect1 的距离（框内 0）
double distToRect(double dRow, double dCol, double dR1, double dC1, double dR2, double dC2) {
    const double dr = dRow < dR1 ? dR1 - dRow : (dRow > dR2 ? dRow - dR2 : 0.0);   // 20261021 ZJH 行向超出
    const double dc = dCol < dC1 ? dC1 - dCol : (dCol > dC2 ? dCol - dC2 : 0.0);   // 20261021 ZJH 列向超出
    return std::hypot(dr, dc);
}

// 20261021 ZJH 读码框：符号外接框外扩，夹到图内
QVariantMap codeRoi(double dR1, double dC1, double dR2, double dC2, Hlong nW, Hlong nH, QVector<abi::OverlayItem>* pPreview) {
    const double dLong = std::max(dR2 - dR1, dC2 - dC1) + 1.0;   // 20261021 ZJH 符号长边
    expandRect1(&dR1, &dC1, &dR2, &dC2, std::max(kCodeMarginMin, kCodeMarginFrac * dLong), nW, nH);
    pPreview->push_back(rect1Outline(dR1, dC1, dR2, dC2));        // 20261021 ZJH 预览：读码框
    return rect1Map(dR1, dC1, dR2, dC2);
}

// 20261021 ZJH 码文截短（一句话里放得下）
QString shortText(const QString& s) { return s.size() > 24 ? s.left(24) + QStringLiteral("…") : s; }

}   // namespace

TouchProposal proposeBarCode(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt) {
    DomainWindow w;   // 20261021 ZJH 窗口
    if (!domainWindow(img, dRow, dCol, std::max(kCodeWindowMin, 2.0 * opt.dSearchHalfPx), &w)) {
        return failedProposal(TouchTool::BarCode, QCoreApplication::translate("TouchSample", "光标在图外"));
    }
    // 20261021 ZJH 码制：多码制清单非空用清单（同插件：清单盖过单选），否则单选（auto 原样交给 HALCON）
    const QString strType = opt.mapCur.value(QStringLiteral("codeType"), QStringLiteral("auto")).toString();
    const QStringList lstTypes = listOf(opt.mapCur.value(QStringLiteral("codeTypes")).toString());
    HalconCpp::HTuple htTypes;   // 20261021 ZJH 交给 find_bar_code 的码制
    if (lstTypes.isEmpty()) {
        htTypes.Append(strType.toStdString().c_str());
    } else {
        for (const QString& s : lstTypes) htTypes.Append(s.toStdString().c_str());
    }
    HalconCpp::HBarCode model;   // 20261021 ZJH 这一次的读码模型（局部量）
    model.CreateBarCodeModel(HalconCpp::HTuple(), HalconCpp::HTuple());
    // 20261021 ZJH 模块宽照抄工具（同一次调用下发两个：插件注释里的 HALCON 要求）；超时取 min(工具, 200 ms)
    HalconCpp::HTuple htNames, htValues;
    htNames.Append("element_size_min");
    htValues.Append(numberOr(opt.mapCur, QStringLiteral("elementSizeMin"), 1.5));
    htNames.Append("element_size_max");
    htValues.Append(numberOr(opt.mapCur, QStringLiteral("elementSizeMax"), 8.0));
    model.SetBarCodeParam(htNames, htValues);
    model.SetBarCodeParam("timeout", std::min(kCodeTimeoutMs, numberOr(opt.mapCur, QStringLiteral("timeoutMs"), 100.0)));
    HalconCpp::HTuple htStrings;   // 20261021 ZJH 各符号的码文
    const HalconCpp::HRegion hoSymbols = model.FindBarCode(w.img, htTypes, &htStrings);
    const Hlong nCount = hoSymbols.IsInitialized() ? hoSymbols.CountObj() : 0;   // 20261021 ZJH 读到几个
    if (nCount < 1) return failedProposal(TouchTool::BarCode, QCoreApplication::translate("TouchSample", "光标附近没读到一维码（码制「%1」）").arg(lstTypes.isEmpty() ? strType : lstTypes.join(QStringLiteral(", "))));
    // 20261021 ZJH 取光标下的那个：外接框含光标的优先，否则拾取半径内最近的
    HalconCpp::HTuple htR1, htC1, htR2, htC2;
    hoSymbols.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    Hit best;
    for (Hlong i = 0; i < nCount; ++i) {
        const double d = distToRect(dRow, dCol, htR1[i].D(), htC1[i].D(), htR2[i].D(), htC2[i].D());
        if (d < best.dDist) best = Hit{static_cast<int>(i), d};
    }
    if (best.nIndex < 0 || best.dDist > opt.dPickRadiusPx) return failedProposal(TouchTool::BarCode, QCoreApplication::translate("TouchSample", "光标不在读到的码上：停在码上再取"));
    const Hlong k = best.nIndex;   // 20261021 ZJH 选中的符号
    TouchProposal p;
    p.bOk = true;
    p.eTool = TouchTool::BarCode;
    p.strRoiKey = QStringLiteral("roi");   // 20261021 ZJH 一维码的读码框（rect1）
    p.vecPreview += regionOutlines(hoSymbols.SelectObj(k + 1));   // 20261021 ZJH 预览：符号区域（Q16b 评审 A-10：不连通也逐条画）
    p.roi = codeRoi(htR1[k].D(), htC1[k].D(), htR2[k].D(), htC2[k].D(), w.nImgW, w.nImgH, &p.vecPreview);
    const QString strDecoded = QString::fromUtf8(model.GetBarCodeResult(HalconCpp::HTuple(k), "decoded_types")[0].S().Text());   // 20261021 ZJH 解出的码制
    // 20261021 ZJH 取舍 B-f：auto 且没用清单时写成解出的码制；用清单时单选被盖着，不写
    if (strType == QStringLiteral("auto") && lstTypes.isEmpty() && !strDecoded.isEmpty()) p.params.insert(QStringLiteral("codeType"), strDecoded);
    p.strSummary = QCoreApplication::translate("TouchSample", "%1 ·「%2」").arg(strDecoded, shortText(QString::fromUtf8(htStrings[k].S().Text())));
    return p;
}

TouchProposal proposeDataCode(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt) {
    DomainWindow w;   // 20261021 ZJH 窗口
    if (!domainWindow(img, dRow, dCol, std::max(kCodeWindowMin, 2.0 * opt.dSearchHalfPx), &w)) {
        return failedProposal(TouchTool::DataCode, QCoreApplication::translate("TouchSample", "光标在图外"));
    }
    // 20261021 ZJH 取舍 B-e：只按工具当前类型找（多类型清单非空时按清单逐个），不自动猜
    const QString strType = opt.mapCur.value(QStringLiteral("codeType"), QStringLiteral("Data Matrix ECC 200")).toString();
    QStringList lstTypes = listOf(opt.mapCur.value(QStringLiteral("codeTypes")).toString());
    if (lstTypes.isEmpty()) lstTypes.push_back(strType);
    const QString strPreset = opt.mapCur.value(QStringLiteral("preset"), QStringLiteral("standard_recognition")).toString();
    // 20261021 ZJH Q16b 评审 A-7：停一次手总共最多约 200 ms——清单里有几种类型就平分（每种至少 30 ms），不让四种类型各 200 ms 卡住界面
    const Hlong nTimeoutMs = static_cast<Hlong>(std::max(kCodeTypeMinMs, kCodeTimeoutMs / static_cast<double>(lstTypes.size())));
    for (const QString& strTry : lstTypes) {   // 20261021 ZJH 逐个类型试，读到就停
        HalconCpp::HDataCode2D model;          // 20261021 ZJH 这一次的模型（局部量）
        model.CreateDataCode2dModel(strTry.toStdString().c_str(), HalconCpp::HTuple(), HalconCpp::HTuple());
        model.SetDataCode2dParam(HalconCpp::HTuple("default_parameters"), HalconCpp::HTuple(strPreset.toStdString().c_str()));
        model.SetDataCode2dParam(HalconCpp::HTuple("polarity"), HalconCpp::HTuple("any"));   // 20261021 ZJH 明暗两种都找，读到再定
        model.SetDataCode2dParam(HalconCpp::HTuple("mirrored"), HalconCpp::HTuple("any"));   // 20261021 ZJH 镜像同理
        model.SetDataCode2dParam(HalconCpp::HTuple("timeout"), HalconCpp::HTuple(nTimeoutMs));
        HalconCpp::HTuple htHandles, htStrings;   // 20261021 ZJH 结果句柄、码文
        const HalconCpp::HXLDCont hoSymbols = model.FindDataCode2d(w.img, HalconCpp::HTuple(), HalconCpp::HTuple(), &htHandles, &htStrings);
        const Hlong nCount = htHandles.Length();   // 20261021 ZJH 读到几个
        if (nCount < 1) continue;                  // 20261021 ZJH 这个类型没读到：试下一个
        HalconCpp::HTuple htR1, htC1, htR2, htC2;
        hoSymbols.SmallestRectangle1Xld(&htR1, &htC1, &htR2, &htC2);
        Hit best;
        for (Hlong i = 0; i < nCount; ++i) {
            const double d = distToRect(dRow, dCol, htR1[i].D(), htC1[i].D(), htR2[i].D(), htC2[i].D());
            if (d < best.dDist) best = Hit{static_cast<int>(i), d};
        }
        if (best.nIndex < 0 || best.dDist > opt.dPickRadiusPx) continue;   // 20261021 ZJH 读到的不在光标下
        const Hlong k = best.nIndex;
        TouchProposal p;
        p.bOk = true;
        p.eTool = TouchTool::DataCode;
        p.strRoiKey = QStringLiteral("roi");   // 20261021 ZJH 二维码的读码框（rect1）
        HalconCpp::HTuple htCr, htCc;          // 20261021 ZJH 符号轮廓
        hoSymbols.SelectObj(k + 1).GetContourXld(&htCr, &htCc);
        abi::OverlayItem it;
        it.kind = abi::OverlayKind::Polyline;
        for (Hlong j = 0; j < htCr.Length(); ++j) it.pts.push_back(QPointF(htCc[j].D(), htCr[j].D()));
        p.vecPreview.push_back(it);   // 20261021 ZJH 预览：符号轮廓
        p.roi = codeRoi(htR1[k].D(), htC1[k].D(), htR2[k].D(), htC2[k].D(), w.nImgW, w.nImgH, &p.vecPreview);
        // 20261021 ZJH 极性与镜像按读到的定（工具缺省 any：定下来更快）；某类型查不到这一项就不写（不让取样整个失败）
        const HalconCpp::HTuple htOne = htHandles.TupleSelect(k);   // 20261021 ZJH 这个符号的结果句柄
        auto resultText = [&model, &htOne](const char* szName) {
            try {
                return QString::fromUtf8(model.GetDataCode2dResults(htOne, HalconCpp::HTuple(szName))[0].S().Text());
            } catch (const HalconCpp::HException&) {
                return QString();   // 20261021 ZJH 这一项不可查
            }
        };
        const QString strPol = resultText("polarity");
        if (strPol == QStringLiteral("dark_on_light") || strPol == QStringLiteral("light_on_dark")) p.params.insert(QStringLiteral("polarity"), strPol);
        const QString strMir = resultText("mirrored");
        if (strMir == QStringLiteral("yes") || strMir == QStringLiteral("no")) p.params.insert(QStringLiteral("mirrored"), strMir);
        p.nPolarity = strPol == QStringLiteral("light_on_dark") ? 1 : (strPol == QStringLiteral("dark_on_light") ? -1 : 0);   // 20261021 ZJH 码的明暗
        p.strSummary = QCoreApplication::translate("TouchSample", "%1 ·「%2」").arg(strTry, shortText(QString::fromUtf8(htStrings[k].S().Text())));
        return p;
    }
    return failedProposal(TouchTool::DataCode, QCoreApplication::translate("TouchSample", "光标附近没读到「%1」：类型不对先在参数里换").arg(lstTypes.join(QStringLiteral(", "))));
}

TouchProposal proposeOcr(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt) {
    // 20261021 ZJH 分割阈值是 0–255 的灰度值：只认 8 位图
    if (QString::fromUtf8(img.GetImageType().S().Text()) != QStringLiteral("byte")) {
        return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "OCR 取样只认 8 位图"));
    }
    DomainWindow w;   // 20261021 ZJH 窗口
    if (!domainWindow(img, dRow, dCol, std::max(kOcrWindowMin, 2.0 * opt.dSearchHalfPx), &w)) {
        return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "光标在图外"));
    }
    // 20261021 ZJH ① 取样窗内大津阈值；面积小的那一类当字（字是少数像素）。Q16b 评审 A-4：极性与阈值只在取样窗里算——
    // 远处的大片暗 / 亮背景（深色皮带上的白标签）进来会把「哪一类是少数」翻过来
    HalconCpp::HTuple htUsed;
    w.img.BinaryThreshold(HalconCpp::HString("max_separability"), HalconCpp::HString("dark"), &htUsed);
    const double dOtsu = std::floor(htUsed[0].D());                  // 20261021 ZJH 大津阈值（只用来分两类求均值）
    if (dOtsu < 0.0 || dOtsu >= 254.0) return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "这里灰度太平，没有字"));   // 20261021 ZJH Q16b 评审 A-5：整窗饱和
    HalconCpp::HTuple htR, htC, htDev;
    const HalconCpp::HRegion hoDark0 = w.img.Threshold(0.0, dOtsu);
    const HalconCpp::HRegion hoLight0 = w.img.Threshold(dOtsu + 1.0, 255.0);
    if (hoDark0.AreaCenter(&htR, &htC)[0].D() <= 0.0 || hoLight0.AreaCenter(&htR, &htC)[0].D() <= 0.0) {
        return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "这里灰度太平，没有字"));
    }
    // 20261021 ZJH 字是哪一类：大津分开后面积小的那一类（字是少数像素）
    const bool bDark = hoDark0.AreaCenter(&htR, &htC)[0].D() <= hoLight0.AreaCenter(&htR, &htC)[0].D();
    // 20261021 ZJH 写进工具的阈值（取舍 B-l）：从字那一类的均值往背景那一类的均值走四分之一——笔画偏细，相邻的点 / 字不粘。
    // 实测 dot_print_01（点阵字，点边缘一大圈过渡灰）：阈值 128–135 九个字全对；大津 159、两类均值中点 159、两类芯的中点 150 都读错（点被分得过粗）
    const double dMeanDark = hoDark0.Intensity(w.img, &htDev)[0].D();     // 20261021 ZJH 暗类均值
    const double dMeanLight = hoLight0.Intensity(w.img, &htDev)[0].D();   // 20261021 ZJH 亮类均值
    if (dMeanLight - dMeanDark < kOcrMinClassGap) return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "这里灰度太平，没有字"));   // 20261021 ZJH 噪声分出来的两类不算字
    const double dT = bDark ? std::floor(dMeanDark + kOcrTextSide * (dMeanLight - dMeanDark))     // 20261021 ZJH 暗字：[0, t]
                            : std::floor(dMeanLight - kOcrTextSide * (dMeanLight - dMeanDark));   // 20261021 ZJH 亮字：[t + 1, 255]
    // 20261021 ZJH 一行字常比取样窗长（实测 dot_print_01 九个字只串到四个）：串字用的横条行向同取样窗、列向左右各放到 3 倍窗口半宽（夹到图内）
    {
        const double dHalfStrip = kOcrStripFactor * std::max(kOcrWindowMin, 2.0 * opt.dSearchHalfPx);   // 20261021 ZJH 横条半宽
        w.nC0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dCol - dHalfStrip)));
        w.nC1 = std::min<Hlong>(w.nImgW - 1, static_cast<Hlong>(std::ceil(dCol + dHalfStrip)));
        HalconCpp::HRegion hoStrip;   // 20261021 ZJH 横条
        hoStrip.GenRectangle1(static_cast<double>(w.nR0), static_cast<double>(w.nC0), static_cast<double>(w.nR1), static_cast<double>(w.nC1));
        w.img = img.ReduceDomain(hoStrip);
    }
    const HalconCpp::HRegion hoDark = w.img.Threshold(0.0, dT);            // 20261021 ZJH 暗类 [0, t]
    const HalconCpp::HRegion hoLight = w.img.Threshold(dT + 1.0, 255.0);   // 20261021 ZJH 亮类 [t + 1, 255]
    if (emptyText(bDark ? hoDark : hoLight)) return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "这里灰度太平，没有字"));
    // 20261021 ZJH ② 字类按工具当前闭运算核连起来（点阵字靠它连成一个字），切连通域，去掉噪点
    const Hlong nCloseW = std::max<Hlong>(1, static_cast<Hlong>(numberOr(opt.mapCur, QStringLiteral("closeWidth"), 1.0)));
    const Hlong nCloseH = std::max<Hlong>(1, static_cast<Hlong>(numberOr(opt.mapCur, QStringLiteral("closeHeight"), 1.0)));
    const HalconCpp::HRegion hoChars = (bDark ? hoDark : hoLight).ClosingRectangle1(nCloseW, nCloseH).Connection();
    HalconCpp::HTuple htR1, htC1, htR2, htC2;
    hoChars.SmallestRectangle1(&htR1, &htC1, &htR2, &htC2);
    const HalconCpp::HTuple htArea = hoChars.AreaCenter(&htR, &htC);
    struct Box { double dR1, dC1, dR2, dC2; };   // 20261021 ZJH 一个候选字符的外接框
    std::vector<Box> vecBox;                     // 20261021 ZJH 去掉噪点后的候选
    for (Hlong i = 0; i < htR1.Length(); ++i) {
        const Box b{htR1[i].D(), htC1[i].D(), htR2[i].D(), htC2[i].D()};
        if (htArea[i].D() < kCharMinArea || b.dR2 - b.dR1 + 1.0 < kCharMinHeight) continue;   // 20261021 ZJH 噪点、标点
        // 20261021 ZJH 挨着窗边的连通域多半是背景 / 边框（或字被窗切了一半），不当字
        if (b.dR1 <= static_cast<double>(w.nR0) || b.dC1 <= static_cast<double>(w.nC0) || b.dR2 >= static_cast<double>(w.nR1) || b.dC2 >= static_cast<double>(w.nC1)) continue;
        vecBox.push_back(b);
    }
    // 20261021 ZJH ③ 起点：光标所在或半径内最近的字符
    int nStart = -1;                                                     // 20261021 ZJH 起点下标
    double dBest = std::max(kOcrPickMin, opt.dPickRadiusPx);             // 20261021 ZJH 最远认到这里
    for (int i = 0; i < static_cast<int>(vecBox.size()); ++i) {
        const double d = distToRect(dRow, dCol, vecBox[i].dR1, vecBox[i].dC1, vecBox[i].dR2, vecBox[i].dC2);
        if (d <= dBest) {
            dBest = d;
            nStart = i;
        }
    }
    if (nStart < 0) return failedProposal(TouchTool::Ocr, QCoreApplication::translate("TouchSample", "光标处没认出字：停在一行字上"));
    // 20261021 ZJH ④ 按行串：中心行与起点相近、高度相当的候选按列排，从起点向两侧串，间隙超过 1.5 × 中位字高就断
    const Box& s = vecBox[static_cast<std::size_t>(nStart)];
    const double dHs = s.dR2 - s.dR1 + 1.0;                 // 20261021 ZJH 起点字高
    const double dRowS = 0.5 * (s.dR1 + s.dR2);             // 20261021 ZJH 起点中心行
    std::vector<int> vecRow;                                // 20261021 ZJH 同一行的候选（下标）
    for (int i = 0; i < static_cast<int>(vecBox.size()); ++i) {
        const Box& b = vecBox[static_cast<std::size_t>(i)];
        const double dH = b.dR2 - b.dR1 + 1.0;
        if (std::abs(0.5 * (b.dR1 + b.dR2) - dRowS) <= kLineRowTol * dHs && dH >= 0.3 * dHs && dH <= 3.0 * dHs) vecRow.push_back(i);
    }
    std::sort(vecRow.begin(), vecRow.end(), [&vecBox](int a, int b) { return vecBox[static_cast<std::size_t>(a)].dC1 < vecBox[static_cast<std::size_t>(b)].dC1; });
    const auto itS = std::find(vecRow.begin(), vecRow.end(), nStart);   // 20261021 ZJH 起点在行里的位置（一定在：它自己满足条件）
    // 20261021 ZJH 间隙上限按同一行候选的中位字高（Q16b 评审 A-11：起点若是「-」这类矮块，按它的高度一个字都串不上）
    std::vector<double> vecRowH;   // 20261021 ZJH 同一行候选的字高
    for (int i : vecRow) vecRowH.push_back(vecBox[static_cast<std::size_t>(i)].dR2 - vecBox[static_cast<std::size_t>(i)].dR1 + 1.0);
    std::nth_element(vecRowH.begin(), vecRowH.begin() + static_cast<std::ptrdiff_t>(vecRowH.size() / 2), vecRowH.end());
    const double dGapMax = kLineGapFrac * std::max(dHs, vecRowH[vecRowH.size() / 2]);   // 20261021 ZJH 间隙上限
    auto itLo = itS, itHi = itS;                                        // 20261021 ZJH 串到的左右端
    while (itLo != vecRow.begin()) {   // 20261021 ZJH 向左串
        const Box& a = vecBox[static_cast<std::size_t>(*(itLo - 1))];
        const Box& b = vecBox[static_cast<std::size_t>(*itLo)];
        if (b.dC1 - a.dC2 > dGapMax) break;
        --itLo;
    }
    while (itHi + 1 != vecRow.end()) {   // 20261021 ZJH 向右串（间隙按已串最右端算：重叠的字符框不打断）
        double dRight = -std::numeric_limits<double>::infinity();
        for (auto it = itLo; it <= itHi; ++it) dRight = std::max(dRight, vecBox[static_cast<std::size_t>(*it)].dC2);
        if (vecBox[static_cast<std::size_t>(*(itHi + 1))].dC1 - dRight > dGapMax) break;
        ++itHi;
    }
    // 20261021 ZJH ⑤ 统计：字宽最小 / 最大、字高中位 / 最大，行外接框
    std::vector<double> vecH;   // 20261021 ZJH 各字高
    double dWMin = std::numeric_limits<double>::infinity(), dWMax = 0.0, dHMax = 0.0, dHMin = std::numeric_limits<double>::infinity();
    double dR1 = std::numeric_limits<double>::infinity(), dC1 = dR1, dR2 = -dR1, dC2 = -dR1;
    TouchProposal p;
    for (auto it = itLo; it <= itHi; ++it) {
        const Box& b = vecBox[static_cast<std::size_t>(*it)];
        const double dW = b.dC2 - b.dC1 + 1.0, dH = b.dR2 - b.dR1 + 1.0;
        vecH.push_back(dH);
        dWMin = std::min(dWMin, dW);
        dWMax = std::max(dWMax, dW);
        dHMax = std::max(dHMax, dH);
        dHMin = std::min(dHMin, dH);
        dR1 = std::min(dR1, b.dR1);
        dC1 = std::min(dC1, b.dC1);
        dR2 = std::max(dR2, b.dR2);
        dC2 = std::max(dC2, b.dC2);
        p.vecPreview.push_back(rect1Outline(b.dR1, b.dC1, b.dR2, b.dC2));   // 20261021 ZJH 预览：各字符框
    }
    std::sort(vecH.begin(), vecH.end());
    const double dHMed = vecH[vecH.size() / 2];   // 20261021 ZJH 中位字高
    expandRect1(&dR1, &dC1, &dR2, &dC2, std::max(4.0, 0.5 * dHMed), w.nImgW, w.nImgH);
    p.bOk = true;
    p.eTool = TouchTool::Ocr;
    p.strRoiKey = QStringLiteral("roi");          // 20261021 ZJH OCR 的识别框（rect1）
    p.roi = rect1Map(dR1, dC1, dR2, dC2);
    p.vecPreview.push_back(rect1Outline(dR1, dC1, dR2, dC2));   // 20261021 ZJH 与行框
    p.nPolarity = bDark ? -1 : 1;
    p.params.insert(QStringLiteral("polarity"), bDark ? QStringLiteral("dark") : QStringLiteral("bright"));
    if (opt.mapCur.value(QStringLiteral("segMode"), QStringLiteral("manual")).toString() == QStringLiteral("auto")) {
        // 20261021 ZJH 自动档：最小字符高 = 0.7 × 中位字高（夹到插件范围 1–500）
        p.params.insert(QStringLiteral("autoMinCharHeight"), static_cast<int>(std::clamp(std::floor(0.7 * dHMed), 1.0, 500.0)));
    } else {
        // 20261021 ZJH 手动档：阈值与字宽高范围（插件暗字取 [0, 阈值]、亮字取 [阈值, 255]：亮字写 t + 1，两种都与本模块的分类同口径）
        p.params.insert(QStringLiteral("threshold"), bDark ? dT : dT + 1.0);
        p.params.insert(QStringLiteral("charWidthMax"), std::clamp(std::ceil(1.5 * dWMax), 1.0, 500.0));
        p.params.insert(QStringLiteral("charHeightMax"), std::clamp(std::ceil(1.4 * dHMax), 1.0, 500.0));
        // 20261021 ZJH 下限只往下放、不往上提（取舍 B-k）：点阵字闭运算后仍有碎块（实测 dot_print_01 的「4」带两块 5 × 8 的碎点），
        // 下限按整字定会把碎块滤掉、整字读错。工具当前下限比最窄字宽 / 最矮字高还大（整字都会被滤掉）时才降到它的一半（Q16b 评审 A-6）
        if (numberOr(opt.mapCur, QStringLiteral("charWidthMin"), 3.0) > dWMin) p.params.insert(QStringLiteral("charWidthMin"), std::clamp(std::floor(0.5 * dWMin), 1.0, 500.0));
        if (numberOr(opt.mapCur, QStringLiteral("charHeightMin"), 5.0) > dHMin) p.params.insert(QStringLiteral("charHeightMin"), std::clamp(std::floor(0.5 * dHMin), 1.0, 500.0));
    }
    const int nChars = static_cast<int>(itHi - itLo) + 1;   // 20261021 ZJH 串到的字符数
    p.strSummary = QCoreApplication::translate("TouchSample", "一行 %1 个字符 · %2 · 字高 %3 px")
                       .arg(nChars)
                       .arg(bDark ? QCoreApplication::translate("TouchSample", "暗字") : QCoreApplication::translate("TouchSample", "亮字"))
                       .arg(dHMed);
    return p;
}

bool validateReaders(TouchTool eTool, const QVariantMap& roi, const QVariantMap& merged, QString* pWhy) {
    auto bad = [pWhy](const QString& s) {   // 20261021 ZJH 写原因、返回假
        if (pWhy) *pWhy = s;
        return false;
    };
    const QVariantMap r = roi.isEmpty() ? merged.value(QStringLiteral("roi")).toMap() : roi;   // 20261021 ZJH 三类都叫 roi（rect1）
    if (!rect1Valid(r)) return bad(eTool == TouchTool::Ocr ? QCoreApplication::translate("TouchSample", "识别框要有面积") : QCoreApplication::translate("TouchSample", "读码框要有面积"));
    if (eTool == TouchTool::Ocr) {
        // 20261021 ZJH OCR：字宽 / 字高下限 ≤ 上限（同 OcrParams 的跨键校验）
        if (numberOr(merged, QStringLiteral("charWidthMin"), 3.0) > numberOr(merged, QStringLiteral("charWidthMax"), 200.0)) return bad(QCoreApplication::translate("TouchSample", "字符最小宽大于最大宽"));
        if (numberOr(merged, QStringLiteral("charHeightMin"), 5.0) > numberOr(merged, QStringLiteral("charHeightMax"), 200.0)) return bad(QCoreApplication::translate("TouchSample", "字符最小高大于最大高"));
    }
    return true;
}

}   // namespace quartz::vision::touch::detail
