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
// 20261012 ZJH 噪声口径：低于最强幅值这个比例的候选才算噪声（框里另一条真边不能当噪声，否则阈值被抬到量不到边）
constexpr double kNoiseFrac = 0.25;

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
    double dGrad = 0.0;       // 20261012 ZJH Q5-T2 拾取像素的梯度幅值（找圆 / 找线的 canny 阈值按它定）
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
    out.dGrad = dBest;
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
        std::vector<double> vecNoise;   // 20261012 ZJH 框里除这条边以外、低于它 25% 的候选幅值（另一条真边不算噪声）
        for (const EdgePt& e : vecE) {
            if (std::fabs(e.dPos) > 1.5 && std::fabs(e.dAmp) < kNoiseFrac * std::fabs(ce.e.dAmp)) vecNoise.push_back(std::fabs(e.dAmp));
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
        if (std::fabs(e.dAmp) < kNoiseFrac * std::fabs(ce.e.dAmp)) vecNoise.push_back(std::fabs(e.dAmp));   // 20261012 ZJH 低于第一条 25% 的才算噪声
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

// 20261012 ZJH metrology 量测方向的口径（Q5-T2 合同用例实测定号，见 TestTouchContract：建议的极性找得到、反过来的找不到）：
// 圆的量测框由圆心指向外；直线的量测方向 = 起点→终点方向的**右侧**（图像坐标行向下：(cosφ, sinφ)，即 rect2 的 φ − π/2）。
// 注意 FitLineTool 的幅值曲线按 φ + π/2（左侧）重建量测框——曲线上边的幅值符号与工具的 transition 口径相反（插件既有行为，Q5 不动，记裁定）
constexpr bool kCircleMeasureOutward = true;   // 20261012 ZJH 真 = 由内向外（实测）
constexpr bool kLineMeasureLeft = false;       // 20261012 ZJH 假 = 起点→终点的右侧（实测：左侧口径下建议的 positive 拟合不出线、negative 拟合得出）

// 20261012 ZJH 一组量测框的取样：每个框里最强的那条边（带符号幅值，框里没有边记 0）与其余候选的 |幅值|（噪声）
struct Samples {
    std::vector<double> vecStrong;   // 每个框最强那条边的带符号幅值
    std::vector<double> vecOthers;   // 其余候选的 |幅值|
};
struct Box {
    double dRow = 0.0;   // 量测框中心行
    double dCol = 0.0;   // 列
    double dPhi = 0.0;   // rect2 φ（主轴 = 量测方向）
};
Samples sampleBoxes(const HalconCpp::HImage& img, Hlong nW, Hlong nH, const std::vector<Box>& vecBoxes, double dLen1, double dLen2, double dSigma) {
    Samples s;
    for (const Box& b : vecBoxes) {
        if (b.dRow < 0.0 || b.dCol < 0.0 || b.dRow > static_cast<double>(nH - 1) || b.dCol > static_cast<double>(nW - 1)) {
            s.vecStrong.push_back(0.0);   // 20261012 ZJH 中心在图外：这个框没有边
            continue;
        }
        const std::vector<EdgePt> vec = measureAll(img, nW, nH, b.dRow, b.dCol, b.dPhi, dLen1, dLen2, dSigma);
        int nBest = -1;
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {
            if (nBest < 0 || std::fabs(vec[static_cast<std::size_t>(i)].dAmp) > std::fabs(vec[static_cast<std::size_t>(nBest)].dAmp)) nBest = i;
        }
        s.vecStrong.push_back(nBest >= 0 ? vec[static_cast<std::size_t>(nBest)].dAmp : 0.0);
        for (int i = 0; i < static_cast<int>(vec.size()); ++i) {   // 20261012 ZJH 低于本框最强 25% 的才算噪声
            if (i != nBest && std::fabs(vec[static_cast<std::size_t>(i)].dAmp) < kNoiseFrac * std::fabs(vec[static_cast<std::size_t>(nBest)].dAmp)) {
                s.vecOthers.push_back(std::fabs(vec[static_cast<std::size_t>(i)].dAmp));
            }
        }
    }
    return s;
}

// 20261012 ZJH 取样的统计：极性（≥ 80% 同号取那个号，否则 0 = 不定）、对比度（同号最强幅值的中位数）、噪声（其余候选 90 分位）、
// 阈值、完整性（最强幅值 ≥ 阈值且极性对得上的框占比）、边太弱（对比度 < 2 × 噪声）
struct SampleStats {
    int nSign = 0;
    double dContrast = 0.0;
    double dNoise = 0.0;
    double dThreshold = 0.0;
    double dCompleteness = 0.0;
    bool bWeak = true;
};
SampleStats statsOf(const Samples& s) {
    SampleStats st;
    int nPos = 0, nNeg = 0;   // 20261012 ZJH 有边的框里正 / 负的个数
    for (double d : s.vecStrong) {
        if (d > 0.0) ++nPos;
        else if (d < 0.0) ++nNeg;
    }
    const int nHave = nPos + nNeg;
    if (nHave == 0) return st;   // 20261012 ZJH 一条边都没有
    st.nSign = nPos >= 0.8 * nHave ? 1 : (nNeg >= 0.8 * nHave ? -1 : 0);
    std::vector<double> vecMag;   // 20261012 ZJH 参与对比度的幅值
    for (double d : s.vecStrong) {
        if (d == 0.0) continue;
        if (st.nSign != 0 && (d > 0.0) != (st.nSign > 0)) continue;
        vecMag.push_back(std::fabs(d));
    }
    st.dContrast = quantile(vecMag, 0.5, 0.0);
    st.dNoise = quantile(s.vecOthers, 0.9, 1.0);
    st.dThreshold = thresholdOf(st.dContrast, st.dNoise);
    int nGood = 0;
    for (double d : s.vecStrong) {
        if (std::fabs(d) < st.dThreshold) continue;
        if (st.nSign != 0 && (d > 0.0) != (st.nSign > 0)) continue;
        ++nGood;
    }
    st.dCompleteness = s.vecStrong.empty() ? 0.0 : static_cast<double>(nGood) / static_cast<double>(s.vecStrong.size());
    st.bWeak = st.dContrast < 2.0 * st.dNoise;
    return st;
}

// 20261012 ZJH 沿圆的 n 个径向量测框（由内向外：中心 = 圆周上的点，φ = 该点的方位角，主轴 (−sinφ, cosφ) 即外法向）
std::vector<Box> circleBoxes(double dRow, double dCol, double dRadius, int nCount) {
    std::vector<Box> vec;
    for (int k = 0; k < nCount; ++k) {
        const double dT = 2.0 * kPi * k / nCount;   // 20261012 ZJH 方位角（逆时针，行向下时看起来是逆时针）
        Box b;
        b.dRow = dRow - dRadius * std::sin(dT);
        b.dCol = dCol + dRadius * std::cos(dT);
        b.dPhi = kCircleMeasureOutward ? dT : wrapPi(dT + kPi);
        vec.push_back(b);
    }
    return vec;
}

// 20261012 ZJH 沿线段的 n 个垂直量测框（中心均布、首末各内缩一个切向半宽，同 FitLineTool 幅值曲线的摆法；方向见 kLineMeasureLeft）
std::vector<Box> lineBoxes(double dRow, double dCol, double dPhi, double dLen1, double dHalfWidth, int nCount) {
    std::vector<Box> vec;
    const double dDr = -std::sin(dPhi), dDc = std::cos(dPhi);   // 20261012 ZJH 沿线方向（起点→终点）
    const double dInset = std::min(dHalfWidth, 0.45 * dLen1);   // 20261012 ZJH 段太短时少缩，别让首末中心越过彼此
    const double dSpan = 2.0 * (dLen1 - dInset);
    for (int k = 0; k < nCount; ++k) {
        const double dT = -(dLen1 - dInset) + (nCount > 1 ? dSpan * k / (nCount - 1) : 0.0);
        Box b;
        b.dRow = dRow + dT * dDr;
        b.dCol = dCol + dT * dDc;
        b.dPhi = wrapPi(dPhi + (kLineMeasureLeft ? 0.5 * kPi : -0.5 * kPi));
        vec.push_back(b);
    }
    return vec;
}

// 20261012 ZJH 光标附近的亚像素边（窗口坐标；canny，阈值按光标处的梯度定）→ 分段（lines_circles），取离光标边点最近的一段
struct NearSeg {
    bool bOk = false;
    HalconCpp::HXLDCont hoAll;    // 20261012 ZJH 全部分段
    HalconCpp::HXLDCont hoSeg;    // 20261012 ZJH 最近的那一段
    int nApprox = -1;             // 20261012 ZJH cont_approx：−1 直线、0 椭圆弧、1 圆弧
    Window w;                     // 20261012 ZJH 窗口
    QString strWhy;
};
NearSeg nearSegment(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, const CursorEdge& ce, double dHalf, double dSigma, double dPick,
                    const char* szMode) {
    NearSeg ns;
    if (!cropWindow(img, nImgW, nImgH, ce.e.dRow, ce.e.dCol, dHalf, &ns.w)) {
        ns.strWhy = QCoreApplication::translate("TouchSample", "光标贴着图边，取不出一块局部窗口");
        return ns;
    }
    const double dHigh = std::max({0.5 * ce.dGrad, 3.0 * ce.dWinNoise, 2.0});   // 20261012 ZJH 滞后高阈：光标处梯度的一半
    const double dLow = 0.5 * dHigh;                                           // 20261012 ZJH 低阈
    const HalconCpp::HXLDCont hoEdges = ns.w.img.EdgesSubPix(HalconCpp::HString("canny"), dSigma, HalconCpp::HTuple(dLow), HalconCpp::HTuple(dHigh));   // 20261012 ZJH 阈值包 HTuple（Hlong 重载会截断小数）
    if (hoEdges.CountObj() == 0) {
        ns.strWhy = QCoreApplication::translate("TouchSample", "光标附近没有边（把鼠标移到明暗交界上）");
        return ns;
    }
    ns.hoAll = hoEdges.SegmentContoursXld(szMode, 5, 4.0, 2.0);
    const double dEr = ce.e.dRow - ns.w.dRow0, dEc = ce.e.dCol - ns.w.dCol0;   // 20261012 ZJH 光标边点（窗口坐标）
    double dBest = 1e30;
    Hlong nBest = 0;
    const Hlong nCount = ns.hoAll.CountObj();
    for (Hlong i = 1; i <= nCount; ++i) {
        double dMin = 0.0, dMax = 0.0;
        ns.hoAll.SelectObj(i).DistancePc(dEr, dEc, &dMin, &dMax);
        if (dMin < dBest) { dBest = dMin; nBest = i; }
    }
    if (nBest == 0 || dBest > dPick + 2.0) {
        ns.strWhy = QCoreApplication::translate("TouchSample", "光标处没有连成线的边");
        return ns;
    }
    ns.hoSeg = ns.hoAll.SelectObj(nBest);
    ns.nApprox = static_cast<int>(ns.hoSeg.GetContourGlobalAttribXld("cont_approx")[0].D());
    ns.bOk = true;
    return ns;
}

// 20261012 ZJH 找圆取样
TouchProposal proposeCircle(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    const CursorEdge ce = cursorEdge(img, nImgW, nImgH, dRow, dCol, opt);
    if (!ce.bOk) return failed(TouchTool::Circle, ce.strWhy);
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);
    const double dPick = std::clamp(opt.dPickRadiusPx, 1.0, 64.0);
    // 20261012 ZJH ① 第一遍：光标附近一块窗口，最近的那段要是圆弧
    const NearSeg ns = nearSegment(img, nImgW, nImgH, ce, std::clamp(0.5 * opt.dSearchHalfPx, 40.0, 200.0), dSigma, dPick, "lines_circles");
    if (!ns.bOk) return failed(TouchTool::Circle, ns.strWhy);
    if (ns.nApprox == -1) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "光标处的边不像圆弧（直线边请用拟合直线）"));
    HalconCpp::HTuple htR, htC;
    ns.hoSeg.GetContourXld(&htR, &htC);
    if (htR.Length() < 12) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "光标处的圆弧太短，定不出圆"));
    double dCr = 0.0, dCc = 0.0, dRad = 0.0, dSp = 0.0, dEp = 0.0;
    HalconCpp::HString hsOrder;
    ns.hoSeg.FitCircleContourXld("algebraic", -1, 0.0, 0, 3, 2.0, &dCr, &dCc, &dRad, &dSp, &dEp, &hsOrder);
    dCr += ns.w.dRow0;
    dCc += ns.w.dCol0;
    if (!(dRad > 3.0 && dRad < 20000.0) || !std::isfinite(dCr) || !std::isfinite(dCc)) {
        return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "光标处的圆弧拟合不出合理的圆"));
    }
    // 20261012 ZJH ② 第二遍：整个圆的外接框（外扩 15%）里提边，收半径容差内的弧段，合起来精估（大圆缩到 1024 见方再找）
    const double dMargin = std::max(10.0, 0.15 * dRad);
    Window w2;
    if (!cropWindow(img, nImgW, nImgH, dCr, dCc, dRad + dMargin, &w2)) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "圆不在图里"));
    const double dScale = std::min(1.0, 1024.0 / static_cast<double>(std::max(w2.nW, w2.nH)));   // 20261012 ZJH 缩放比例
    const HalconCpp::HImage hoW2 = dScale < 1.0 ? w2.img.ZoomImageFactor(dScale, dScale, "constant") : w2.img;
    const double dHigh = std::max({0.5 * ce.dGrad, 3.0 * ce.dWinNoise, 2.0});
    const HalconCpp::HXLDCont hoEdges2 = hoW2.EdgesSubPix(HalconCpp::HString("canny"), dSigma, HalconCpp::HTuple(0.5 * dHigh), HalconCpp::HTuple(dHigh));
    const HalconCpp::HXLDCont hoSegs2 = hoEdges2.CountObj() > 0 ? hoEdges2.SegmentContoursXld("lines_circles", 5, 4.0, 2.0) : hoEdges2;
    const double dTol = std::max(3.0, 0.05 * dRad);   // 20261012 ZJH 半径容差（同 MERLIC「半径容差」的意思）
    HalconCpp::HTuple htAllR, htAllC;                 // 20261012 ZJH 收下的点（原图坐标）
    QVector<abi::OverlayItem> vecArcs;                // 20261012 ZJH 收下的弧段（预览）
    const Hlong nSegs = hoEdges2.CountObj() > 0 ? hoSegs2.CountObj() : 0;
    for (Hlong i = 1; i <= nSegs; ++i) {
        HalconCpp::HTuple htSr, htSc;
        hoSegs2.SelectObj(i).GetContourXld(&htSr, &htSc);
        if (htSr.Length() < 5) continue;   // 20261012 ZJH 碎点不收
        std::vector<double> vecRes;
        QVector<QPointF> vecPts;
        for (Hlong k = 0; k < htSr.Length(); ++k) {
            const double dR = (htSr[k].D() + 0.5) / dScale - 0.5 + w2.dRow0;   // 20261012 ZJH 缩放前的像素中心口径
            const double dC = (htSc[k].D() + 0.5) / dScale - 0.5 + w2.dCol0;
            vecRes.push_back(std::fabs(std::hypot(dR - dCr, dC - dCc) - dRad));
            if (k % 3 == 0) vecPts.push_back(QPointF(dC, dR));
        }
        if (quantile(vecRes, 0.5, 1e30) > dTol) continue;   // 20261012 ZJH 不在这个圆上
        for (Hlong k = 0; k < htSr.Length(); ++k) {
            htAllR.Append((htSr[k].D() + 0.5) / dScale - 0.5 + w2.dRow0);
            htAllC.Append((htSc[k].D() + 0.5) / dScale - 0.5 + w2.dCol0);
        }
        vecArcs.push_back(polyline(vecPts));
    }
    if (htAllR.Length() >= 12) {   // 20261012 ZJH 收到的点够：全部一起精估（geotukey 抗离群）
        double dR2 = 0.0, dC2 = 0.0, dRad2 = 0.0;
        HalconCpp::HXLDCont(htAllR, htAllC).FitCircleContourXld("geotukey", -1, 0.0, 0, 3, 2.0, &dR2, &dC2, &dRad2, &dSp, &dEp, &hsOrder);
        if (dRad2 > 3.0 && std::isfinite(dR2) && std::isfinite(dC2)) {
            dCr = dR2;
            dCc = dC2;
            dRad = dRad2;
        }
    }
    // 20261012 ZJH ③ 沿圆 36 个径向量测框取样：极性、对比度、阈值、完整性（有边的框占比，与工具 min_score 同口径）
    const double dMl1 = std::clamp(std::round(std::max(8.0, 0.1 * dRad)), 5.0, 60.0);   // 20261012 ZJH 径向搜索半长
    const SampleStats st = statsOf(sampleBoxes(img, nImgW, nImgH, circleBoxes(dCr, dCc, dRad, 36), dMl1, 2.0, std::min(dSigma, 0.5 * dMl1)));
    if (st.dContrast <= 0.0) return failed(TouchTool::Circle, QCoreApplication::translate("TouchSample", "沿这个圆量不到边"));
    TouchProposal p;
    p.eTool = TouchTool::Circle;
    p.strRoiKey = QStringLiteral("circleRoi");
    p.roi = QVariantMap{{QStringLiteral("row"), dCr}, {QStringLiteral("col"), dCc}, {QStringLiteral("radius"), dRad}};
    p.params.insert(QStringLiteral("measureLength1"), dMl1);
    p.params.insert(kKeyThreshold, st.dThreshold);
    // 20261012 ZJH 沿外法向的极性：正 = 由内向外暗→亮（暗盘）
    const QString strTr = st.nSign == 0 ? QStringLiteral("all") : (st.nSign > 0 ? QStringLiteral("positive") : QStringLiteral("negative"));
    p.params.insert(kKeyTransition, strTr);
    p.dCompleteness = st.dCompleteness;   // 20261012 ZJH 量测框口径
    p.params.insert(QStringLiteral("minScore"), std::round(std::clamp(0.7 * p.dCompleteness, 0.2, 0.9) * 100.0) / 100.0);
    if (opt.dSigma > 0.5 * dMl1) p.params.insert(kKeySigma, 0.5 * dMl1);   // 20261012 ZJH 跨键约束：σ ≤ 0.5 × 径向半长
    p.nPolarity = st.nSign > 0 ? -1 : (st.nSign < 0 ? 1 : 0);   // 20261012 ZJH 圆里的明暗：由内向外变亮 = 暗盘（−1）
    p.dContrast = st.dContrast;
    abi::OverlayItem circle;
    circle.kind = abi::OverlayKind::Circle;
    circle.dRow = dCr;
    circle.dCol = dCc;
    circle.dRadius = dRad;
    p.vecPreview.push_back(circle);
    for (const abi::OverlayItem& a : vecArcs) p.vecPreview.push_back(a);
    p.strSummary = QCoreApplication::translate("TouchSample", "圆 R = %1 px · %2 · 对比度 %3 · 完整性 %4%")
                       .arg(dRad, 0, 'f', 2)
                       .arg(p.nPolarity < 0 ? QCoreApplication::translate("TouchSample", "暗盘") : QCoreApplication::translate("TouchSample", "亮盘"))
                       .arg(st.dContrast, 0, 'f', 0)
                       .arg(static_cast<int>(std::round(p.dCompleteness * 100.0)));
    p.bOk = true;
    return p;
}

// 20261012 ZJH 拟合直线取样
TouchProposal proposeLine(const HalconCpp::HImage& img, Hlong nImgW, Hlong nImgH, double dRow, double dCol, const TouchOptions& opt) {
    const CursorEdge ce = cursorEdge(img, nImgW, nImgH, dRow, dCol, opt);
    if (!ce.bOk) return failed(TouchTool::Line, ce.strWhy);
    const double dSigma = std::clamp(opt.dSigma, 0.4, 10.0);
    const double dPick = std::clamp(opt.dPickRadiusPx, 1.0, 64.0);
    const double dHalf = std::clamp(opt.dSearchHalfPx, 40.0, 400.0);   // 20261012 ZJH 找线的窗口半宽
    const NearSeg ns = nearSegment(img, nImgW, nImgH, ce, dHalf, dSigma, dPick, "lines_circles");
    if (!ns.bOk) return failed(TouchTool::Line, ns.strWhy);
    if (ns.nApprox != -1) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处的边是弧，不像直线（圆请用找圆）"));
    // 20261012 ZJH 只留直线段，共线的接起来（间隙 ≤ 半个窗口、角度差 ≤ 3°），取含光标那一段的那一条
    HalconCpp::HXLDCont hoLines;
    hoLines.GenEmptyObj();
    const Hlong nCount = ns.hoAll.CountObj();
    for (Hlong i = 1; i <= nCount; ++i) {
        const HalconCpp::HXLDCont hoS = ns.hoAll.SelectObj(i);
        if (static_cast<int>(hoS.GetContourGlobalAttribXld("cont_approx")[0].D()) == -1) hoLines = hoLines.ConcatObj(hoS);
    }
    const HalconCpp::HXLDCont hoUnion = hoLines.UnionCollinearContoursXld(0.5 * dHalf, 1.0, 2.0, 3.0 * kPi / 180.0, "attr_keep");
    const double dEr = ce.e.dRow - ns.w.dRow0, dEc = ce.e.dCol - ns.w.dCol0;
    double dBest = 1e30;
    Hlong nBest = 0;
    for (Hlong i = 1; i <= hoUnion.CountObj(); ++i) {
        double dMin = 0.0, dMax = 0.0;
        hoUnion.SelectObj(i).DistancePc(dEr, dEc, &dMin, &dMax);
        if (dMin < dBest) { dBest = dMin; nBest = i; }
    }
    if (nBest == 0 || dBest > dPick + 2.0) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处没有连成线的边"));
    double dRb = 0.0, dCb = 0.0, dRe = 0.0, dCe = 0.0, dNr = 0.0, dNc = 0.0, dDist = 0.0;
    hoUnion.SelectObj(nBest).FitLineContourXld("tukey", -1, 0, 5, 2.0, &dRb, &dCb, &dRe, &dCe, &dNr, &dNc, &dDist);
    dRb += ns.w.dRow0; dRe += ns.w.dRow0;
    dCb += ns.w.dCol0; dCe += ns.w.dCol0;
    const double dLen = std::hypot(dRe - dRb, dCe - dCb);
    if (!(dLen >= 10.0)) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "光标处的线段太短（不到 10 px）"));
    double dPhi = std::atan2(-(dRe - dRb), dCe - dCb);   // 20261012 ZJH 同 FitLineTool：行向下为正，行差取负号
    if (dPhi > 0.5 * kPi) dPhi -= kPi;                   // 20261012 ZJH 归到 (−90°, 90°]（线不分正反）
    if (dPhi <= -0.5 * kPi) dPhi += kPi;
    const double dMidR = 0.5 * (dRb + dRe), dMidC = 0.5 * (dCb + dCe);
    const double dLen1 = 0.95 * 0.5 * dLen;                       // 20261012 ZJH 沿线半长（两端各留 5%）
    const double dLen2 = std::max(8.0, 4.0 * dSigma);             // 20261012 ZJH 垂直搜索半宽
    // 20261012 ZJH 沿线 20 个垂直量测框取样：极性、对比度、阈值、完整性
    const SampleStats st = statsOf(sampleBoxes(img, nImgW, nImgH, lineBoxes(dMidR, dMidC, dPhi, dLen1, 2.0, 20), dLen2, 2.0, std::min(dSigma, 0.5 * dLen2)));
    if (st.dContrast <= 0.0) return failed(TouchTool::Line, QCoreApplication::translate("TouchSample", "沿这条线量不到边"));
    TouchProposal p;
    p.eTool = TouchTool::Line;
    p.strRoiKey = QStringLiteral("lineRoi");
    p.roi = QVariantMap{{QStringLiteral("row"), dMidR}, {QStringLiteral("col"), dMidC}, {QStringLiteral("phi"), dPhi},
                        {QStringLiteral("len1"), dLen1}, {QStringLiteral("len2"), dLen2}};
    p.params.insert(kKeyThreshold, st.dThreshold);
    p.params.insert(kKeyTransition, st.nSign == 0 ? QStringLiteral("all") : (st.nSign > 0 ? QStringLiteral("positive") : QStringLiteral("negative")));
    p.dCompleteness = st.dCompleteness;
    p.params.insert(QStringLiteral("minScore"), std::round(std::clamp(0.7 * st.dCompleteness, 0.2, 0.9) * 100.0) / 100.0);
    if (opt.dSigma > 0.5 * dLen2) p.params.insert(kKeySigma, 0.5 * dLen2);   // 20261012 ZJH 跨键约束：σ ≤ 0.5 × 搜索半宽
    p.nPolarity = st.nSign;     // 20261012 ZJH 量测方向（线的左侧）上变亮为正
    p.dContrast = st.dContrast;
    p.vecPreview.push_back(polyline({QPointF(dCb, dRb), QPointF(dCe, dRe)}));
    p.vecPreview.push_back(polyline(rect2Corners(dMidR, dMidC, dPhi, dLen1, dLen2)));
    p.strSummary = QCoreApplication::translate("TouchSample", "直线 长 %1 px · 角度 %2° · 对比度 %3")
                       .arg(dLen, 0, 'f', 1)
                       .arg(dPhi * 180.0 / kPi, 0, 'f', 2)
                       .arg(st.dContrast, 0, 'f', 0);
    p.bOk = true;
    return p;
}

// 20261012 ZJH 一个 rect2 ROI 的尺寸（len1 / len2）是否为正有限（前置声明：一键调优在它前面用）
bool rect2Valid(const QVariantMap& roi, double* pdLen1);
// 20261012 ZJH 边极性的中文（摘要用）
QString transitionText(const QString& strTr) {
    if (strTr == QStringLiteral("positive")) return QCoreApplication::translate("TouchSample", "暗→亮");
    if (strTr == QStringLiteral("negative")) return QCoreApplication::translate("TouchSample", "亮→暗");
    return QCoreApplication::translate("TouchSample", "全部");
}

// 20261012 ZJH 一键调优的公共收尾：只交回真变了的键，摘要按「键 旧 → 新」写
TouchProposal tuneResult(TouchTool eTool, const QVariantMap& curParams, double dThreshold, const QString& strTr, double dMinScore, bool bHasMinScore,
                         double dContrast, double dCompleteness) {
    TouchProposal p;
    p.eTool = eTool;
    p.dContrast = dContrast;
    p.dCompleteness = dCompleteness;
    QStringList lstLines;   // 20261012 ZJH 摘要各段
    const double dThrOld = curParams.value(kKeyThreshold, 20.0).toDouble();
    if (std::fabs(dThrOld - dThreshold) >= 0.5) {   // 20261012 ZJH 阈值变了（取整后的差）
        p.params.insert(kKeyThreshold, dThreshold);
        lstLines << QCoreApplication::translate("TouchSample", "阈值 %1 → %2").arg(dThrOld).arg(dThreshold);
    }
    const QString strTrOld = curParams.value(kKeyTransition, QStringLiteral("all")).toString();
    if (strTrOld != strTr) {   // 20261012 ZJH 极性变了
        p.params.insert(kKeyTransition, strTr);
        lstLines << QCoreApplication::translate("TouchSample", "极性 %1 → %2").arg(transitionText(strTrOld), transitionText(strTr));
    }
    if (bHasMinScore) {
        const double dOld = curParams.value(QStringLiteral("minScore"), 0.5).toDouble();
        if (std::fabs(dOld - dMinScore) >= 0.01) {   // 20261012 ZJH 最小分数变了
            p.params.insert(QStringLiteral("minScore"), dMinScore);
            lstLines << QCoreApplication::translate("TouchSample", "最小分数 %1 → %2").arg(dOld).arg(dMinScore);
        }
    }
    p.strSummary = lstLines.isEmpty() ? QCoreApplication::translate("TouchSample", "已是合适的值（对比度 %1）").arg(dContrast, 0, 'f', 0)
                                      : lstLines.join(QStringLiteral(" · "));
    p.bOk = true;
    return p;
}

// 20261012 ZJH 卡尺的一键调优：沿 ROI 量全部候选。单边：最强的那条定极性，阈值压过它前面同极性的竞争边（工具取「首条」时不会先量到弱边）；
// 边对：最强的一对反号相邻边定极性（第一条的号）与对比度
TouchProposal tuneCaliper(const HalconCpp::HImage& img, Hlong nW, Hlong nH, const QVariantMap& roi, const QVariantMap& curParams) {
    double dLen1 = 0.0;
    if (!rect2Valid(roi, &dLen1)) return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "量测矩形的半长 / 半宽要是正数"));
    const double dSigma = std::clamp(curParams.value(kKeySigma, 1.0).toDouble(), 0.4, std::max(0.4, 0.5 * dLen1));
    const std::vector<EdgePt> vec = measureAll(img, nW, nH, roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble(),
                                               roi.value(QStringLiteral("phi")).toDouble(), dLen1, roi.value(QStringLiteral("len2")).toDouble(), dSigma);
    if (vec.empty()) return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "框里量不到边"));
    const bool bPos = curParams.value(kKeyMode, QStringLiteral("pairs")).toString() == QStringLiteral("pos");
    std::vector<double> vecAbs;   // 20261012 ZJH 全部候选的 |幅值|
    for (const EdgePt& e : vec) vecAbs.push_back(std::fabs(e.dAmp));
    if (bPos) {
        std::size_t nBest = 0;
        for (std::size_t i = 1; i < vec.size(); ++i) if (std::fabs(vec[i].dAmp) > std::fabs(vec[nBest].dAmp)) nBest = i;
        const double dContrast = std::fabs(vec[nBest].dAmp);
        std::vector<double> vecOthers;
        double dCompete = 0.0;   // 20261012 ZJH 最强那条前面（沿量测方向）同极性的竞争边里最强的
        for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i == nBest) continue;
            if (std::fabs(vec[i].dAmp) < kNoiseFrac * dContrast) vecOthers.push_back(std::fabs(vec[i].dAmp));   // 20261012 ZJH 低于 25% 才算噪声
            if (i < nBest && (vec[i].dAmp > 0.0) == (vec[nBest].dAmp > 0.0)) dCompete = std::max(dCompete, std::fabs(vec[i].dAmp));
        }
        const double dNoise = quantile(vecOthers, 0.9, 1.0);
        if (dContrast < 2.0 * dNoise) {
            return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，噪声 %2（阈值不改）").arg(dContrast, 0, 'f', 1).arg(dNoise, 0, 'f', 1));
        }
        double dThr = thresholdOf(dContrast, dNoise);
        if (dCompete > 0.0 && dCompete < 0.95 * dContrast) dThr = std::max(dThr, std::round(std::min(254.0, 1.2 * dCompete + 1.0)));   // 20261012 ZJH 压过竞争边
        dThr = std::clamp(dThr, 1.0, 255.0);
        return tuneResult(TouchTool::Caliper, curParams, dThr, vec[nBest].dAmp > 0.0 ? QStringLiteral("positive") : QStringLiteral("negative"), 0.0, false,
                          dContrast, 1.0);
    }
    // 20261012 ZJH 边对：先按最强幅值的 25% 分出显著边（阈值 1 量出来的候选里夹着大量噪声边，直接在相邻候选里配对会配到噪声上），
    // 在显著边里取相邻两条反号的、min(|两条|) 最大的那一对；噪声 = 其余不显著候选的 90 分位
    double dMaxAmp = 0.0;
    for (const EdgePt& e : vec) dMaxAmp = std::max(dMaxAmp, std::fabs(e.dAmp));
    std::vector<EdgePt> vecSig;      // 20261012 ZJH 显著边（保持沿量测方向的顺序）
    std::vector<double> vecOthers;   // 20261012 ZJH 不显著的候选
    for (const EdgePt& e : vec) {
        if (std::fabs(e.dAmp) >= kNoiseFrac * dMaxAmp) vecSig.push_back(e);
        else vecOthers.push_back(std::fabs(e.dAmp));
    }
    int nPair = -1;
    double dPairC = 0.0;
    for (std::size_t i = 0; i + 1 < vecSig.size(); ++i) {
        if ((vecSig[i].dAmp > 0.0) == (vecSig[i + 1].dAmp > 0.0)) continue;
        const double dC = std::min(std::fabs(vecSig[i].dAmp), std::fabs(vecSig[i + 1].dAmp));
        if (dC > dPairC) { dPairC = dC; nPair = static_cast<int>(i); }
    }
    if (nPair < 0) return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "框里量不到成对的边"));
    const double dNoise = quantile(vecOthers, 0.9, 1.0);
    if (dPairC < 2.0 * dNoise) {
        return failed(TouchTool::Caliper, QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，噪声 %2（阈值不改）").arg(dPairC, 0, 'f', 1).arg(dNoise, 0, 'f', 1));
    }
    return tuneResult(TouchTool::Caliper, curParams, thresholdOf(dPairC, dNoise),
                      vecSig[static_cast<std::size_t>(nPair)].dAmp > 0.0 ? QStringLiteral("positive") : QStringLiteral("negative"), 0.0, false, dPairC, 1.0);
}

// 20261012 ZJH 找圆 / 拟合直线的一键调优：照工具的量测摆法取样（圆：沿圆 numMeasures 个径向框；线：沿线 numMeasures 个垂直框）
TouchProposal tuneMetrology(const HalconCpp::HImage& img, Hlong nW, Hlong nH, TouchTool eTool, const QVariantMap& roi, const QVariantMap& curParams) {
    const int nMeasures = std::clamp(curParams.value(QStringLiteral("numMeasures"), 30).toInt(), 5, 360);   // 20261012 ZJH 量测框个数（同工具）
    const double dSigma = std::clamp(curParams.value(kKeySigma, 1.0).toDouble(), 0.4, 20.0);
    std::vector<Box> vecBoxes;
    double dBoxLen1 = 0.0, dBoxLen2 = 0.0;   // 20261012 ZJH 量测框的半长（垂直于边）与半宽（沿边）
    if (eTool == TouchTool::Circle) {
        bool bOk = false;
        const double dRad = roi.value(QStringLiteral("radius")).toDouble(&bOk);
        if (!bOk || !(dRad > 0.0)) return failed(eTool, QCoreApplication::translate("TouchSample", "圆的半径要是正数"));
        dBoxLen1 = std::clamp(curParams.value(QStringLiteral("measureLength1"), 20.0).toDouble(), 2.0, 500.0);
        dBoxLen2 = std::clamp(curParams.value(QStringLiteral("measureLength2"), 5.0).toDouble(), 1.0, 100.0);
        vecBoxes = circleBoxes(roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble(), dRad, nMeasures);
    } else {
        double dLen1 = 0.0;
        if (!rect2Valid(roi, &dLen1)) return failed(eTool, QCoreApplication::translate("TouchSample", "直线框的半长 / 半宽要是正数"));
        dBoxLen1 = roi.value(QStringLiteral("len2")).toDouble();   // 20261012 ZJH 垂直搜索半宽 = lineRoi.len2（同 FitLineTool 的 MeasureLength1）
        dBoxLen2 = std::clamp(curParams.value(QStringLiteral("measureWidth"), 5.0).toDouble(), 1.0, 100.0);
        vecBoxes = lineBoxes(roi.value(QStringLiteral("row")).toDouble(), roi.value(QStringLiteral("col")).toDouble(), roi.value(QStringLiteral("phi")).toDouble(),
                             dLen1, dBoxLen2, nMeasures);
    }
    const SampleStats st = statsOf(sampleBoxes(img, nW, nH, vecBoxes, dBoxLen1, dBoxLen2, std::min(dSigma, 0.5 * dBoxLen1)));
    if (st.dContrast <= 0.0) return failed(eTool, QCoreApplication::translate("TouchSample", "框里量不到边"));
    if (st.bWeak) {
        return failed(eTool, QCoreApplication::translate("TouchSample", "边太弱：对比度 %1，噪声 %2（阈值不改）").arg(st.dContrast, 0, 'f', 1).arg(st.dNoise, 0, 'f', 1));
    }
    const QString strTr = st.nSign == 0 ? QStringLiteral("all") : (st.nSign > 0 ? QStringLiteral("positive") : QStringLiteral("negative"));
    const double dMinScore = std::round(std::clamp(0.7 * st.dCompleteness, 0.2, 0.9) * 100.0) / 100.0;
    return tuneResult(eTool, curParams, st.dThreshold, strTr, dMinScore, true, st.dContrast, st.dCompleteness);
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

TouchOptions touchOptionsFrom(const QVariantMap& curParams, double dPickRadiusPx, double dSearchHalfPx) {
    TouchOptions opt;                                          // 20261012 ZJH 缺省：边对、σ 1
    opt.dPickRadiusPx = dPickRadiusPx;                         // 20261012 ZJH 宿主按缩放换算好的拾取半径
    opt.dSearchHalfPx = dSearchHalfPx;                         // 20261012 ZJH 宿主给的局部窗口半宽
    opt.strCaliperMode = curParams.value(kKeyMode).toString(); // 20261012 ZJH 卡尺模式（别的工具没有这个键：空串 = 缺省）
    bool bOk = false;                                          // 20261012 ZJH σ 读得出数
    const double dSigma = curParams.value(kKeySigma).toDouble(&bOk);
    if (bOk && std::isfinite(dSigma) && dSigma > 0.0) opt.dSigma = dSigma;   // 20261012 ZJH 合法才用（量测时还会夹到工具的取值范围）
    return opt;                                                // 20261012 ZJH 补全后的选项
}

QVariantMap touchCarryParams(TouchTool eTool, const QVariantMap& curParams) {
    QVariantMap map;                            // 20261012 ZJH 要照抄的键 → 值
    if (eTool == TouchTool::None) return map;   // 20261012 ZJH 不支持取样的工具：无可照抄
    if (curParams.contains(kKeySigma)) map.insert(kKeySigma, curParams.value(kKeySigma));   // 20261012 ZJH 三类都按 σ 量
    // 20261012 ZJH 卡尺另抄模式：单边 / 边对的建议长得不一样，模式不抄过去新卡尺会按缺省（边对）去量单边的框
    if (eTool == TouchTool::Caliper && curParams.contains(kKeyMode)) map.insert(kKeyMode, curParams.value(kKeyMode));
    return map;                                 // 20261012 ZJH 照抄清单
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
        case TouchTool::Circle: return proposeCircle(img, nW, nH, dRow, dCol, opt);   // 20261012 ZJH Q5-T2
        case TouchTool::Line: return proposeLine(img, nW, nH, dRow, dCol, opt);       // 20261012 ZJH Q5-T2
        case TouchTool::None: break;
        }
    } catch (const HalconCpp::HException& ex) {
        return failed(eTool, QCoreApplication::translate("TouchSample", "取样算不成：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())));
    }
    return failed(eTool, QString());   // 20261012 ZJH 不该到这里
}

TouchProposal touchTune(const HalconCpp::HImage& hoImage, TouchTool eTool, const QVariantMap& roi, const QVariantMap& curParams) {
    if (eTool == TouchTool::None) return failed(eTool, QCoreApplication::translate("TouchSample", "这个工具不支持一键调优（只有卡尺、找圆、拟合直线）"));
    if (!hoImage.IsInitialized()) return failed(eTool, QCoreApplication::translate("TouchSample", "没有图"));
    // 20261012 ZJH 没给 ROI 就用工具当前的
    const QString strRoiKey = eTool == TouchTool::Caliper ? kKeyMeasureRoi : (eTool == TouchTool::Circle ? QStringLiteral("circleRoi") : QStringLiteral("lineRoi"));
    const QVariantMap r = roi.isEmpty() ? curParams.value(strRoiKey).toMap() : roi;
    try {
        const HalconCpp::HImage img = workImage(hoImage);
        Hlong nW = 0, nH = 0;
        img.GetImageSize(&nW, &nH);
        switch (eTool) {
        case TouchTool::Caliper: return tuneCaliper(img, nW, nH, r, curParams);
        case TouchTool::Circle:
        case TouchTool::Line: return tuneMetrology(img, nW, nH, eTool, r, curParams);
        case TouchTool::None: break;
        }
    } catch (const HalconCpp::HException& ex) {
        return failed(eTool, QCoreApplication::translate("TouchSample", "一键调优算不成：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())));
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
    case TouchTool::Circle: {   // 20261012 ZJH Q5-T2 找圆：半径为正、σ ≤ 0.5 × 径向半长、minScore [0, 1]、边极性三档
        const QVariantMap r = roi.isEmpty() ? merged.value(QStringLiteral("circleRoi")).toMap() : roi;
        bool bOk = false;
        const double dRad = r.value(QStringLiteral("radius")).toDouble(&bOk);
        if (!bOk || !std::isfinite(dRad) || dRad <= 0.0) return bad(QCoreApplication::translate("TouchSample", "圆的半径要是正数"));
        const double dMl1 = merged.value(QStringLiteral("measureLength1"), 20.0).toDouble();
        const double dSigma = merged.value(kKeySigma, 1.0).toDouble();
        if (dSigma > 0.5 * dMl1 + 1e-9) {
            return bad(QCoreApplication::translate("TouchSample", "平滑 σ %1 超过径向搜索半长 %2 的一半，量不到边").arg(dSigma).arg(dMl1));
        }
        break;
    }
    case TouchTool::Line: {     // 20261012 ZJH Q5-T2 拟合直线：ROI 尺寸为正、σ ≤ 0.5 × 搜索半宽（lineRoi.len2）
        const QVariantMap r = roi.isEmpty() ? merged.value(QStringLiteral("lineRoi")).toMap() : roi;
        if (!rect2Valid(r, nullptr)) return bad(QCoreApplication::translate("TouchSample", "直线框的半长 / 半宽要是正数"));
        const double dLen2 = r.value(QStringLiteral("len2")).toDouble();
        const double dSigma = merged.value(kKeySigma, 1.0).toDouble();
        if (dSigma > 0.5 * dLen2 + 1e-9) {
            return bad(QCoreApplication::translate("TouchSample", "平滑 σ %1 超过垂直搜索半宽 %2 的一半，量不到边").arg(dSigma).arg(dLen2));
        }
        break;
    }
    case TouchTool::None: break;
    }
    if (eTool == TouchTool::None) return bad(QCoreApplication::translate("TouchSample", "这个工具不支持取样（只有卡尺、找圆、拟合直线）"));
    // 20261012 ZJH 找圆 / 拟合直线共用：minScore [0, 1]、边极性只认 all / positive / negative
    if (merged.contains(QStringLiteral("minScore"))) {
        const double d = merged.value(QStringLiteral("minScore")).toDouble();
        if (!(d >= 0.0 && d <= 1.0)) return bad(QCoreApplication::translate("TouchSample", "最小分数 %1 不在 0–1 之间").arg(d));
    }
    const QString strTr = merged.value(kKeyTransition, QStringLiteral("all")).toString();
    if (strTr != QStringLiteral("all") && strTr != QStringLiteral("positive") && strTr != QStringLiteral("negative")) {
        return bad(QCoreApplication::translate("TouchSample", "边极性「%1」不认识").arg(strTr));
    }
    return true;
}

}   // namespace quartz::vision::touch
