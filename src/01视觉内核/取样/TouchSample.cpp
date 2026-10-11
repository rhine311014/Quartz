// 20261012 ZJH Q5 easyTouch 式取样与一键调优（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §1）
#include "TouchSample.h"
#include <QCoreApplication>   // QCoreApplication::translate
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <vector>

namespace quartz::vision::touch {

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261012 ZJH π

// 20261012 ZJH 参数键（照插件 CaliperParams / FindCircleParams / FitLineParams；一致性由合同用例钉住）
const QString kKeyMeasureRoi = QStringLiteral("measureRoi");   // 卡尺的量测矩形（rect2）
const QString kKeyThreshold = QStringLiteral("threshold");     // 边幅值阈值 [1, 255]
const QString kKeyTransition = QStringLiteral("transition");   // 边极性
const QString kKeySigma = QStringLiteral("sigma");             // 平滑 σ
const QString kKeyMode = QStringLiteral("mode");               // 卡尺模式 pairs / pos

// 20261012 ZJH 写失败原因的统一出口
TouchProposal failed(TouchTool eTool, const QString& strWhy) {
    TouchProposal p;
    p.eTool = eTool;
    p.strWhy = strWhy;
    return p;
}

// 20261012 ZJH 工作图：多通道取第一通道；byte / uint2 / real 原样（量测与求导都认），其余类型转 real
HalconCpp::HImage workImage(const HalconCpp::HImage& hoImage) {
    HalconCpp::HImage img = hoImage;
    if (img.CountChannels().L() > 1) img = img.AccessChannel(1);   // 20261012 ZJH 第一通道（同工具：彩图只用红色通道）
    const QString strType = QString::fromUtf8(img.GetImageType().S().Text());   // 20261012 ZJH 像素类型
    if (strType != QStringLiteral("byte") && strType != QStringLiteral("uint2") && strType != QStringLiteral("real")) {
        img = img.ConvertImageType("real");   // 20261012 ZJH int1 / int2 / … 统一成 real
    }
    return img;
}

// 20261012 ZJH 局部窗口：光标为中心、半宽 dHalf，夹到图内；crop_part 出小图（坐标原点 dRow0 / dCol0）
struct Window {
    HalconCpp::HImage img;   // 小图
    double dRow0 = 0.0;      // 小图原点在原图里的行
    double dCol0 = 0.0;      // 列
    Hlong nW = 0;            // 小图宽
    Hlong nH = 0;            // 小图高
};
bool cropWindow(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, double dHalf, Window* pOut) {
    const Hlong nR0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dRow - dHalf)));            // 20261012 ZJH 上
    const Hlong nC0 = std::max<Hlong>(0, static_cast<Hlong>(std::floor(dCol - dHalf)));            // 20261012 ZJH 左
    const Hlong nR1 = std::min<Hlong>(nImgH - 1, static_cast<Hlong>(std::ceil(dRow + dHalf)));     // 20261012 ZJH 下
    const Hlong nC1 = std::min<Hlong>(nImgW - 1, static_cast<Hlong>(std::ceil(dCol + dHalf)));     // 20261012 ZJH 右
    if (nR1 - nR0 < 4 || nC1 - nC0 < 4) return false;   // 20261012 ZJH 窗口太小（光标贴着图边外）
    pOut->img = img.CropPart(nR0, nC0, nC1 - nC0 + 1, nR1 - nR0 + 1);
    pOut->dRow0 = static_cast<double>(nR0);
    pOut->dCol0 = static_cast<double>(nC0);
    pOut->nW = nC1 - nC0 + 1;
    pOut->nH = nR1 - nR0 + 1;
    return true;
}

// 20261012 ZJH 一条量测边（原图坐标）。dPos = 沿量测方向相对量测框中心的有符号位置
struct EdgePt {
    double dRow = 0.0;   // 行
    double dCol = 0.0;   // 列
    double dAmp = 0.0;   // 幅值（带符号：正 = 沿量测方向暗到亮）
    double dPos = 0.0;   // 有符号位置
};

// 20261012 ZJH 沿 rect2（中心、φ、半长、半宽）量全部边（阈值 1、极性 all）。量测方向 = rect2 主轴 (−sinφ, cosφ)（行、列），
// 位置投影同 CaliperTool：Δcol·cosφ − Δrow·sinφ
std::vector<EdgePt> measureAll(const HalconCpp::HImage& img, Hlong nW, Hlong nH, double dRow, double dCol, double dPhi, double dLen1, double dLen2,
                               double dSigma) {
    std::vector<EdgePt> vec;   // 20261012 ZJH 结果
    const HalconCpp::HMeasure m(dRow, dCol, dPhi, dLen1, dLen2, nW, nH, "bilinear");
    HalconCpp::HTuple htR, htC, htA, htD;   // 20261012 ZJH 行、列、幅值、相邻距离
    m.MeasurePos(img, dSigma, 1.0, "all", "all", &htR, &htC, &htA, &htD);
    for (Hlong i = 0; i < htA.Length(); ++i) {
        EdgePt e;
        e.dRow = htR[i].D();
        e.dCol = htC[i].D();
        e.dAmp = htA[i].D();
        e.dPos = (e.dCol - dCol) * std::cos(dPhi) - (e.dRow - dRow) * std::sin(dPhi);
        vec.push_back(e);
    }
    return vec;
}

// 20261012 ZJH 一组非负数的 q 分位（0–1；空 → dEmpty）
double quantile(std::vector<double> vec, double dQ, double dEmpty) {
    if (vec.empty()) return dEmpty;
    std::sort(vec.begin(), vec.end());
    const std::size_t k = static_cast<std::size_t>(std::clamp(dQ, 0.0, 1.0) * static_cast<double>(vec.size() - 1) + 0.5);
    return vec[std::min(k, vec.size() - 1)];
}

// 20261012 ZJH 角度归一到 (−π, π]
double wrapPi(double d) {
    while (d > kPi) d -= 2.0 * kPi;
    while (d <= -kPi) d += 2.0 * kPi;
    return d;
}

// 20261012 ZJH 阈值：0.5 × 幅值、不低于噪声 × 3，夹到 [1, 255] 取整（工具参数的上下限）
double thresholdOf(double dAmp, double dNoise) {
    return std::round(std::clamp(std::max(0.5 * std::fabs(dAmp), 3.0 * dNoise), 1.0, 255.0));
}

// 20261012 ZJH rect2 的四个角（原图坐标；x = 列、y = 行）——主轴 u = (−sinφ, cosφ)、副轴 v = (cosφ, sinφ)（行、列）
QVector<QPointF> rect2Corners(double dRow, double dCol, double dPhi, double dLen1, double dLen2) {
    const double dUr = -std::sin(dPhi), dUc = std::cos(dPhi);   // 20261012 ZJH 主轴（量测方向）
    const double dVr = std::cos(dPhi), dVc = std::sin(dPhi);    // 20261012 ZJH 副轴
    QVector<QPointF> vec;
    static const int s_arrSign[4][2] = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}};   // 20261012 ZJH 四个角：主轴 ±、副轴 ±（顺着走一圈）
    for (const auto& s : s_arrSign) {
        const double dR = dRow + s[0] * dLen1 * dUr + s[1] * dLen2 * dVr;
        const double dC = dCol + s[0] * dLen1 * dUc + s[1] * dLen2 * dVc;
        vec.push_back(QPointF(dC, dR));
    }
    vec.push_back(vec.first());   // 20261012 ZJH 闭合
    return vec;
}

// 20261012 ZJH 一条折线图元
abi::OverlayItem polyline(const QVector<QPointF>& pts) {
    abi::OverlayItem it;
    it.kind = abi::OverlayKind::Polyline;
    it.pts = pts;
    return it;
}

// 20261012 ZJH 过边点、沿副轴（边的切向）的一小段线：预览里标出量到的边
abi::OverlayItem edgeTick(const EdgePt& e, double dPhi, double dHalf) {
    const double dVr = std::cos(dPhi), dVc = std::sin(dPhi);   // 20261012 ZJH 切向
    return polyline({QPointF(e.dCol - dHalf * dVc, e.dRow - dHalf * dVr), QPointF(e.dCol + dHalf * dVc, e.dRow + dHalf * dVr)});
}

// 20261012 ZJH 光标处的边：局部窗口里高斯导数找幅值最大的像素，沿它的梯度方向（暗→亮）量出亚像素边点
struct CursorEdge {
    bool bOk = false;
    EdgePt e;                 // 原图坐标的亚像素边点（幅值为正：量测方向就是暗到亮）
    double dPhi = 0.0;        // 量测方向（暗→亮）对应的 rect2 φ
    double dWinNoise = 0.0;   // 窗口里梯度幅值的中位数（平坦处的噪声水平）
    double dLen2 = 3.0;       // 沿边能延伸的半长（夹到 [2, 20]）
    QString strWhy;
};
CursorEdge cursorEdge(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    CursorEdge out;
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);           // 20261012 ZJH 求导平滑（同工具 σ 的取值范围）
    const double dPick = std::clamp(opt.dPickRadiusPx, 1.0, 64.0);     // 20261012 ZJH 拾取半径
    Window w;
    if (!cropWindow(img, nImgW, nImgH, dRow, dCol, dPick + 24.0 + 3.0 * dSigma, &w)) {
        out.strWhy = QCoreApplication::translate("TouchSample", "光标贴着图边，取不出一块局部窗口");
        return out;
    }
    const HalconCpp::HImage hoGx = w.img.DerivateGauss(dSigma, "x");   // 20261012 ZJH ∂/∂列（列增大方向变亮为正）
    const HalconCpp::HImage hoGy = w.img.DerivateGauss(dSigma, "y");   // 20261012 ZJH ∂/∂行（行增大方向变亮为正）
    // 20261012 ZJH ① 窗口噪声：每 4 像素取一点的梯度幅值中位数（边只占少数像素，中位数落在平坦处）
    HalconCpp::HTuple htGr, htGc;
    for (Hlong r = 0; r < w.nH; r += 4) {
        for (Hlong c = 0; c < w.nW; c += 4) {
            htGr.Append(r);
            htGc.Append(c);
        }
    }
    const HalconCpp::HTuple htSx = hoGx.GetGrayval(htGr, htGc), htSy = hoGy.GetGrayval(htGr, htGc);
    std::vector<double> vecAmp;
    for (Hlong i = 0; i < htSx.Length(); ++i) vecAmp.push_back(std::hypot(htSx[i].D(), htSy[i].D()));
    out.dWinNoise = quantile(vecAmp, 0.5, 0.0);
    // 20261012 ZJH ② 拾取圆里幅值最大的像素
    const double dCr = dRow - w.dRow0, dCc = dCol - w.dCol0;   // 20261012 ZJH 光标的窗口坐标
    HalconCpp::HTuple htPr, htPc;
    const int nRad = static_cast<int>(std::ceil(dPick));
    for (int dr = -nRad; dr <= nRad; ++dr) {
        for (int dc = -nRad; dc <= nRad; ++dc) {
            const Hlong r = static_cast<Hlong>(std::lround(dCr)) + dr, c = static_cast<Hlong>(std::lround(dCc)) + dc;
            if (r < 0 || c < 0 || r >= w.nH || c >= w.nW) continue;                                            // 20261012 ZJH 窗口外
            if (std::hypot(static_cast<double>(r) - dCr, static_cast<double>(c) - dCc) > dPick + 0.5) continue;   // 20261012 ZJH 圆外
            htPr.Append(r);
            htPc.Append(c);
        }
    }
    if (htPr.Length() == 0) {
        out.strWhy = QCoreApplication::translate("TouchSample", "光标在图外");
        return out;
    }
    const HalconCpp::HTuple htPx = hoGx.GetGrayval(htPr, htPc), htPy = hoGy.GetGrayval(htPr, htPc);
    Hlong nBest = 0;
    double dBest = -1.0;
    for (Hlong i = 0; i < htPx.Length(); ++i) {
        const double dA = std::hypot(htPx[i].D(), htPy[i].D());
        if (dA > dBest) { dBest = dA; nBest = i; }
    }
    // 20261012 ZJH 太弱：不到平坦处噪声的 3 倍、或绝对值不到 2（灰度 / 像素）——光标附近没有边
    if (!(dBest >= std::max(2.0, 3.0 * out.dWinNoise))) {
        out.strWhy = QCoreApplication::translate("TouchSample", "光标附近没有边（把鼠标移到明暗交界上）");
        return out;
    }
    // 20261012 ZJH ③ 梯度方向 = 暗→亮。rect2 主轴 (−sinφ, cosφ) 要与 (gy, gx)（行、列）同向：φ = atan2(−gy, gx)
    const double dGx = htPx[nBest].D(), dGy = htPy[nBest].D();
    const double dPhi = std::atan2(-dGy, dGx);
    const double dPr = static_cast<double>(htPr[nBest].L()) + w.dRow0;   // 20261012 ZJH 拾取像素（原图坐标）
    const double dPc = static_cast<double>(htPc[nBest].L()) + w.dCol0;
    // 20261012 ZJH ④ 沿梯度方向过拾取像素量一次，取离它最近的正向边（量测方向就是暗→亮）
    const double dLen1 = std::max(4.0, dPick + 3.0 * dSigma + 2.0);
    const std::vector<EdgePt> vecE = measureAll(img, nImgW, nImgH, dPr, dPc, dPhi, dLen1, 2.0, dSigma);
    int nPick = -1;
    for (int i = 0; i < static_cast<int>(vecE.size()); ++i) {
        if (vecE[static_cast<std::size_t>(i)].dAmp <= 0.0) continue;   // 20261012 ZJH 只要暗→亮
        if (nPick < 0 || std::fabs(vecE[static_cast<std::size_t>(i)].dPos) < std::fabs(vecE[static_cast<std::size_t>(nPick)].dPos)) nPick = i;
    }
    if (nPick < 0) {
        out.strWhy = QCoreApplication::translate("TouchSample", "光标附近的边量不出来（太模糊或太短）");
        return out;
    }
    out.e = vecE[static_cast<std::size_t>(nPick)];
    out.dPhi = dPhi;
    // 20261012 ZJH ⑤ 沿边（切向）两侧各走到幅值掉到一半以下或方向偏出 25°，取两侧较短的那一半当量测框半宽
    const double dVr = std::cos(dPhi), dVc = std::sin(dPhi);   // 20261012 ZJH 切向（行、列）
    const double dUr = -std::sin(dPhi), dUc = std::cos(dPhi);  // 20261012 ZJH 法向（暗→亮）
    int arrExt[2] = {0, 0};
    for (int s = 0; s < 2; ++s) {
        const double dSign = s == 0 ? 1.0 : -1.0;
        for (int k = 1; k <= 20; ++k) {
            const double dR = out.e.dRow + dSign * k * dVr - w.dRow0, dC = out.e.dCol + dSign * k * dVc - w.dCol0;   // 20261012 ZJH 窗口坐标
            const Hlong r = static_cast<Hlong>(std::lround(dR)), c = static_cast<Hlong>(std::lround(dC));
            if (r < 0 || c < 0 || r >= w.nH || c >= w.nW) break;   // 20261012 ZJH 出窗口
            const double dX = hoGx.GetGrayval(r, c)[0].D(), dY = hoGy.GetGrayval(r, c)[0].D();
            const double dA = std::hypot(dX, dY);
            const double dCos = dA > 0.0 ? (dY * dUr + dX * dUc) / dA : 0.0;   // 20261012 ZJH 与法向夹角的余弦
            if (dA < 0.5 * dBest || dCos < std::cos(25.0 * kPi / 180.0)) break;
            arrExt[s] = k;
        }
    }
    out.dLen2 = std::clamp(static_cast<double>(std::min(arrExt[0], arrExt[1])), 2.0, 20.0);
    out.bOk = true;
    return out;
}

// 20261012 ZJH 卡尺取样（单边 / 边对）
TouchProposal proposeCaliper(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    const CursorEdge ce = cursorEdge(img, nImgW, nImgH, dRow, dCol, opt);
    if (!ce.bOk) return failed(TouchTool::Caliper, ce.strWhy);
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);   // 20261012 ZJH 量测平滑
    TouchProposal p;
    p.eTool = TouchTool::Caliper;
    p.strRoiKey = kKeyMeasureRoi;
    const bool bPos = opt.strCaliperMode == QStringLiteral("pos");   // 20261012 ZJH 单边找位（缺省边对）
    if (bPos) {
        // 20261012 ZJH 单边：量测框中心放在边点、方向取暗→亮（transition = positive，裁定 Q5-R4）
        const double dLen1 = std::max(10.0, 2.0 * opt.dPickRadiusPx + 4.0 * dSigma);
        const std::vector<EdgePt> vecE = measureAll(img, nImgW, nImgH, ce.e.dRow, ce.e.dCol, ce.dPhi, dLen1, ce.dLen2, dSigma);
        std::vector<double> vecNoise;   // 20261012 ZJH 框里除这条边以外的候选幅值
        for (const EdgePt& e : vecE) {
            if (std::fabs(e.dPos) > 1.5) vecNoise.push_back(std::fabs(e.dAmp));
        }
        const double dNoise = quantile(vecNoise, 0.9, std::max(1.0, ce.dWinNoise));
        p.roi = QVariantMap{{QStringLiteral("row"), ce.e.dRow}, {QStringLiteral("col"), ce.e.dCol}, {QStringLiteral("phi"), ce.dPhi},
                            {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), ce.dLen2}};
        p.params.insert(kKeyTransition, QStringLiteral("positive"));
        p.params.insert(kKeyThreshold, thresholdOf(ce.e.dAmp, dNoise));
        p.nPolarity = 1;
        p.dContrast = std::fabs(ce.e.dAmp);
        p.vecPreview.push_back(polyline(rect2Corners(ce.e.dRow, ce.e.dCol, ce.dPhi, dLen1, ce.dLen2)));
        p.vecPreview.push_back(edgeTick(ce.e, ce.dPhi, ce.dLen2 + 2.0));
        p.strSummary = QCoreApplication::translate("TouchSample", "单边 · 暗→亮 · 对比度 %1").arg(p.dContrast, 0, 'f', 0);
        p.bOk = true;
        return p;
    }
    // 20261012 ZJH 边对（MERLIC 对边口径）：光标在边的哪一侧，就往哪一侧找极性相反的下一条边
    const double dUr = -std::sin(ce.dPhi), dUc = std::cos(ce.dPhi);   // 20261012 ZJH 暗→亮方向（行、列）
    const double dSide = (dRow - ce.e.dRow) * dUr + (dCol - ce.e.dCol) * dUc;   // 20261012 ZJH 光标在亮侧为正
    const bool bAlong = dSide >= 0.0;                                     // 20261012 ZJH 往亮侧（沿 u）找；否则往暗侧（沿 −u）
    const double dPhiW = bAlong ? ce.dPhi : wrapPi(ce.dPhi + kPi);        // 20261012 ZJH 找对边的量测方向
    const double dWr = -std::sin(dPhiW), dWc = std::cos(dPhiW);
    const double dSearch = std::clamp(opt.dSearchHalfPx, 10.0, 2000.0);   // 20261012 ZJH 找多远（一侧）
    const double dLenS = 0.5 * (dSearch + 2.0);                            // 20261012 ZJH 量测框半长：从边点前 2 px 到 dSearch
    const double dCenR = ce.e.dRow + (dLenS - 2.0) * dWr, dCenC = ce.e.dCol + (dLenS - 2.0) * dWc;
    const std::vector<EdgePt> vecS = measureAll(img, nImgW, nImgH, dCenR, dCenC, dPhiW, dLenS, ce.dLen2, dSigma);
    const double dAmp1W = bAlong ? ce.e.dAmp : -ce.e.dAmp;   // 20261012 ZJH 第一条边沿找的方向的幅值（沿 u 为正，沿 −u 为负）
    int nPair = -1;
    std::vector<double> vecNoise;
    for (int i = 0; i < static_cast<int>(vecS.size()); ++i) {
        const EdgePt& e = vecS[static_cast<std::size_t>(i)];
        const double dT = e.dPos + (dLenS - 2.0);   // 20261012 ZJH 离第一条边的距离（沿找的方向）
        if (dT <= 1.5) continue;                     // 20261012 ZJH 第一条边自己（或它前面）
        const bool bOpposite = (e.dAmp > 0.0) != (dAmp1W > 0.0);
        if (nPair < 0 && bOpposite && std::fabs(e.dAmp) >= 0.4 * std::fabs(ce.e.dAmp)) {
            nPair = i;   // 20261012 ZJH 第一条够强的反号边
            continue;
        }
        vecNoise.push_back(std::fabs(e.dAmp));
    }
    if (nPair < 0) {
        return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "光标那一侧没有成对的边（要量另一侧，把光标挪到边的另一侧；只量一条边请把卡尺切成单边找位）"));
    }
    const EdgePt& e2 = vecS[static_cast<std::size_t>(nPair)];
    const double dWidth = std::hypot(e2.dRow - ce.e.dRow, e2.dCol - ce.e.dCol);   // 20261012 ZJH 两边间距
    const double dMidR = 0.5 * (ce.e.dRow + e2.dRow), dMidC = 0.5 * (ce.e.dCol + e2.dCol);
    const double dLen1 = 0.5 * dWidth + std::max(3.0 * dSigma, 3.0) + 2.0;   // 20261012 ZJH 两边各留余量
    const double dNoise = quantile(vecNoise, 0.9, std::max(1.0, ce.dWinNoise));
    const bool bLightBetween = dAmp1W > 0.0;   // 20261012 ZJH 第一条边沿找的方向是暗→亮 = 两边之间亮
    p.roi = QVariantMap{{QStringLiteral("row"), dMidR}, {QStringLiteral("col"), dMidC}, {QStringLiteral("phi"), dPhiW},
                        {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), ce.dLen2}};
    p.params.insert(kKeyTransition, bLightBetween ? QStringLiteral("positive") : QStringLiteral("negative"));   // 20261012 ZJH 第一条边的极性
    p.params.insert(kKeyThreshold, thresholdOf(std::min(std::fabs(ce.e.dAmp), std::fabs(e2.dAmp)), dNoise));
    p.nPolarity = bLightBetween ? 1 : -1;
    p.dContrast = std::min(std::fabs(ce.e.dAmp), std::fabs(e2.dAmp));
    p.vecPreview.push_back(polyline(rect2Corners(dMidR, dMidC, dPhiW, dLen1, ce.dLen2)));
    p.vecPreview.push_back(edgeTick(ce.e, dPhiW, ce.dLen2 + 2.0));
    p.vecPreview.push_back(edgeTick(e2, dPhiW, ce.dLen2 + 2.0));
    p.strSummary = (bLightBetween ? QCoreApplication::translate("TouchSample", "边对 · 宽 %1 px · 中间亮 · 对比度 %2")
                                  : QCoreApplication::translate("TouchSample", "边对 · 宽 %1 px · 中间暗 · 对比度 %2"))
                       .arg(dWidth, 0, 'f', 2)
                       .arg(p.dContrast, 0, 'f', 0);
    p.bOk = true;
    return p;
}

// 20261012 ZJH 一个 rect2 ROI 的尺寸（len1 / len2）是否为正有限
bool rect2Valid(const QVariantMap& roi, double* pdLen1) {
    bool bOk1 = false, bOk2 = false;
    const double dLen1 = roi.value(QStringLiteral("len1")).toDouble(&bOk1);
    const double dLen2 = roi.value(QStringLiteral("len2")).toDouble(&bOk2);
    if (pdLen1) *pdLen1 = dLen1;
    return bOk1 && bOk2 && std::isfinite(dLen1) && std::isfinite(dLen2) && dLen1 > 0.0 && dLen2 > 0.0;
}

}   // namespace

TouchTool touchToolOf(const QString& strType) {
    if (strType == QStringLiteral("Caliper")) return TouchTool::Caliper;      // 20261012 ZJH 卡尺
    if (strType == QStringLiteral("FindCircle")) return TouchTool::Circle;    // 20261012 ZJH 找圆
    if (strType == QStringLiteral("FitLine")) return TouchTool::Line;         // 20261012 ZJH 拟合直线
    return TouchTool::None;                                                   // 20261012 ZJH 别的工具不支持取样
}

QString touchToolType(TouchTool eTool) {
    switch (eTool) {
    case TouchTool::Caliper: return QStringLiteral("Caliper");
    case TouchTool::Circle: return QStringLiteral("FindCircle");
    case TouchTool::Line: return QStringLiteral("FitLine");
    case TouchTool::None: break;
    }
    return QString();   // 20261012 ZJH 不支持
}

TouchProposal touchPropose(const HalconCpp::HImage& hoImage, TouchTool eTool, double dRow, double dCol, const TouchOptions& opt) {
    if (eTool == TouchTool::None) return failed(eTool, QCoreApplication::translate("TouchSample", "这个工具不支持取样（只有卡尺、找圆、拟合直线）"));
    if (!hoImage.IsInitialized()) return failed(eTool, QCoreApplication::translate("TouchSample", "没有图"));
    if (!std::isfinite(dRow) || !std::isfinite(dCol)) return failed(eTool, QCoreApplication::translate("TouchSample", "光标在图外"));
    try {
        const HalconCpp::HImage img = workImage(hoImage);   // 20261012 ZJH 第一通道
        Hlong nW = 0, nH = 0;
        img.GetImageSize(&nW, &nH);
        if (dRow < -0.5 || dCol < -0.5 || dRow > static_cast<double>(nH) - 0.5 || dCol > static_cast<double>(nW) - 0.5) {
            return failed(eTool, QCoreApplication::translate("TouchSample", "光标在图外"));
        }
        switch (eTool) {
        case TouchTool::Caliper: return proposeCaliper(img, nW, nH, dRow, dCol, opt);
        case TouchTool::Circle:
        case TouchTool::Line:
            return failed(eTool, QStringLiteral("Q5-T2"));   // 20261012 ZJH 桩：T2 接上（i18n: skip）
        case TouchTool::None: break;
        }
    } catch (const HalconCpp::HException& ex) {
        return failed(eTool, QCoreApplication::translate("TouchSample", "取样算不成：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())));
    }
    return failed(eTool, QString());   // 20261012 ZJH 不该到这里
}

bool touchValidate(TouchTool eTool, const QVariantMap& roi, const QVariantMap& params, const QVariantMap& curParams, QString* pWhy) {
    auto bad = [pWhy](const QString& s) {
        if (pWhy) *pWhy = s;
        return false;
    };
    QVariantMap merged = curParams;   // 20261012 ZJH 建议叠在当前参数上
    for (auto it = params.cbegin(); it != params.cend(); ++it) merged.insert(it.key(), it.value());
    // 20261012 ZJH 阈值 [1, 255]（三类工具同）
    if (merged.contains(kKeyThreshold)) {
        bool bOk = false;
        const double d = merged.value(kKeyThreshold).toDouble(&bOk);
        if (!bOk || !(d >= 1.0 && d <= 255.0)) return bad(QCoreApplication::translate("TouchSample", "阈值 %1 不在 1–255 之间").arg(merged.value(kKeyThreshold).toString()));
    }
    switch (eTool) {
    case TouchTool::Caliper: {
        const QVariantMap r = roi.isEmpty() ? merged.value(kKeyMeasureRoi).toMap() : roi;   // 20261012 ZJH 没给新 ROI 就核当前的
        double dLen1 = 0.0;
        if (!rect2Valid(r, &dLen1)) return bad(QCoreApplication::translate("TouchSample", "量测矩形的半长 / 半宽要是正数"));
        const double dSigma = merged.value(kKeySigma, 1.0).toDouble();
        if (dSigma > 0.5 * dLen1 + 1e-9) {   // 20261012 ZJH 同插件的跨键约束：滤波核不能比量测框还长
            return bad(QCoreApplication::translate("TouchSample", "平滑 σ %1 超过量测半长 %2 的一半，量不到边").arg(dSigma).arg(dLen1));
        }
        const QString strTr = merged.value(kKeyTransition, QStringLiteral("all")).toString();
        const QStringList lstOk{QStringLiteral("all"), QStringLiteral("positive"), QStringLiteral("negative"),
                                QStringLiteral("all_strongest"), QStringLiteral("positive_strongest"), QStringLiteral("negative_strongest")};
        if (!lstOk.contains(strTr)) return bad(QCoreApplication::translate("TouchSample", "边极性「%1」不认识").arg(strTr));
        if (merged.value(kKeyMode).toString() == QStringLiteral("pos") && strTr.endsWith(QStringLiteral("_strongest"))) {
            return bad(QCoreApplication::translate("TouchSample", "单边找位不认「最强」档的边极性"));
        }
        return true;
    }
    case TouchTool::Circle:
    case TouchTool::Line:
        return true;   // 20261012 ZJH T2 接上
    case TouchTool::None: break;
    }
    return bad(QCoreApplication::translate("TouchSample", "这个工具不支持取样（只有卡尺、找圆、拟合直线）"));
}

}   // namespace quartz::vision::touch
