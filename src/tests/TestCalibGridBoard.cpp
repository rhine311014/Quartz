// 20261107 ZJH 无码规则标定板（棋盘格 / 对称圆点 / 非对称圆点）检测与求解（用户 11-07「要支持 AlignSim 所有的标定板，这些都是现场用到的」）。
//
// 全部用合成图（CalibBoardSynth：照 AlignSim CalibBoard.cpp 的画法，按已知相机真投影 + 桶形畸变 + 噪声 + 杂物），所以每个特征点都有像素真值、
// 每套多姿态图都有内参真值——检测这一环比的是「点数、行列顺序、亚像素精度」，求解这一环比的是「焦距 / 主点 / 畸变」。
// 第一条先拿 HALCON 自己的 project_3d_point 对一遍合成器的正向投影，免得真值本身就是错的。
#include <doctest/doctest.h>
#include "CalibBoardSynth.h"
#include "CalibGridBoard.h"
#include "CalibSolver.h"
#include "CalibPlateFiles.h"   // 20261108 ZJH T3：缺省板描述文件写法（#8404 用例拿内置 caltab_100mm 找）

#include <QRectF>          // 20261109 ZJH T4：遮挡块（像素矩形）
#include <QString>
#include <algorithm>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::test;
using namespace HalconCpp;

namespace {

// 20261107 ZJH 检测用的相机：800×600、8 mm、5 µm 像元、轻度桶形畸变（视场角上约 3 px）、主点偏开图心几个像素
SynthCamera detCamera() {
    SynthCamera cam;          // 20261107 ZJH 交回值
    cam.dFocusM = 0.008;      // 20261107 ZJH 8 mm
    cam.dKappa = -2000.0;     // 20261107 ZJH 桶形
    cam.dSx = cam.dSy = 5.0e-6;   // 20261107 ZJH 5 µm
    cam.dCx = 405.0;          // 20261107 ZJH 主点列
    cam.dCy = 297.0;          // 20261107 ZJH 主点行
    cam.nWidth = 800;         // 20261107 ZJH 图宽
    cam.nHeight = 600;        // 20261107 ZJH 图高
    return cam;
}

// 20261107 ZJH AlignSim 缺省板（10 × 7、直径比 0.5）：对称圆点 / 棋盘格格距 3 mm，非对称每行横向占 2 格距所以格距 1.5 mm（整板一样宽）
CalibGridBoardSpec boardOf(CalibGridBoardType e) {
    CalibGridBoardSpec spec;     // 20261107 ZJH 交回值
    spec.eType = e;              // 20261107 ZJH 板型
    spec.nCols = 10;             // 20261107 ZJH 列数
    spec.nRows = 7;              // 20261107 ZJH 行数
    spec.dPitchMm = (e == CalibGridBoardType::CircleAsymmetric) ? 1.5 : 3.0;   // 20261107 ZJH 格距
    spec.dCircleRatio = 0.5;     // 20261107 ZJH 直径比
    return spec;
}

// 20261107 ZJH 近乎正对的位姿与明显透视的位姿
SynthPose frontPose() { SynthPose p; p.dTz = 0.16; p.dAlpha = 5.0; p.dBeta = -5.0; p.dGamma = 3.0; return p; }
SynthPose tiltPose() { SynthPose p; p.dTz = 0.17; p.dAlpha = 35.0; p.dBeta = -25.0; p.dGamma = 10.0; return p; }

// 20261107 ZJH T2：AlignSim 缺省 Halcon 风格圆点板：10 × 7、圆心距 3 mm、直径比 0.5
CalibGridBoardSpec hcBoard() {
    CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);   // 20261107 ZJH 底子同对称圆点
    spec.eType = CalibGridBoardType::HalconCircle;                             // 20261107 ZJH 板型
    return spec;
}

// 20261107 ZJH T2：找板用的镜头起始参数（同检测相机的标称）
CalibCameraSetup hcSetup() {
    CalibCameraSetup s;                                   // 20261107 ZJH 交回值
    s.strCameraType = QStringLiteral("area_scan_division");
    s.dFocusMm = 8.0;
    s.dPixelSizeUm = 5.0;
    return s;
}

// 20261107 ZJH T2：单张找板结果按真值逐点比（点是 x = 列、y = 行；点数不对交回 1e9）
double findMaxErr(const CalibBoardFindResult& r, const QVector<QPointF>& vecTruth) {
    if (r.vecPoints.size() != vecTruth.size() || vecTruth.isEmpty()) return 1e9;   // 20261107 ZJH 点数不对
    double dMax = 0.0;   // 20261107 ZJH 最大误差
    for (qsizetype k = 0; k < vecTruth.size(); ++k) dMax = std::max(dMax, std::hypot(r.vecPoints[k].x() - vecTruth[k].x(), r.vecPoints[k].y() - vecTruth[k].y()));
    return dMax;   // 20261107 ZJH 交回
}

// 20261107 ZJH 检测结果与真值的逐点误差（bReverse = 按倒序比：板转 180° 时原点换到另一角）
struct PointErr { double dMax = 1e9; double dRms = 1e9; };
PointErr compareToTruth(const CalibBoardDetection& det, const QVector<QPointF>& vecTruth, bool bReverse = false) {
    PointErr e;   // 20261107 ZJH 交回值
    if (det.vecCorners.size() != vecTruth.size() || vecTruth.isEmpty()) return e;   // 20261107 ZJH 点数不对：误差算无穷
    double dSum = 0.0, dMax = 0.0;   // 20261107 ZJH 平方和、最大值
    const qsizetype n = vecTruth.size();   // 20261107 ZJH 点数
    for (qsizetype k = 0; k < n; ++k) {   // 20261107 ZJH 逐点
        const QPointF& t = vecTruth[bReverse ? n - 1 - k : k];   // 20261107 ZJH 对应的真值
        const double d = std::hypot(det.vecCorners[k].dCol - t.x(), det.vecCorners[k].dRow - t.y());   // 20261107 ZJH 像素误差
        dSum += d * d;               // 20261107 ZJH 累加
        dMax = std::max(dMax, d);    // 20261107 ZJH 最大
    }
    e.dMax = dMax;                                    // 20261107 ZJH 最大误差
    e.dRms = std::sqrt(dSum / static_cast<double>(n));   // 20261107 ZJH 均方根
    return e;
}

// 20261107 ZJH 亚像素门槛（px）：按实测定，留约 2 倍余量（实测值见各板型 TEST_CASE 上的注释）。
// 圆心是覆盖率加权重心、角点是鞍点 + 梯度正交细化；合成图边缘 5×5 子采样抗锯齿、σ2 噪声
constexpr double kMaxErrFront = 0.05;       // 20261107 ZJH 圆点、近正对：实测最大 0.021–0.026
constexpr double kMaxErrTilt = 0.08;        // 20261107 ZJH 圆点、35° / 25° 透视：实测最大 0.035–0.043（多一项「椭圆重心 ≠ 圆心投影」的透视偏差）
constexpr double kMaxErrChess = 0.08;       // 20261107 ZJH 棋盘格（正对与透视）：实测最大 0.048–0.064（角点窗口里的噪声比圆心重心大）；只用 facet 鞍点不细化时透视下 0.087

// 20261107 ZJH 一种板的一组检测用例（正常 / 反色 / 透视 / 缺一个 / 多一个杂点 + 屏幕边框与黑块）
void checkBoardFamily(CalibGridBoardType eType) {
    const SynthCamera cam = detCamera();          // 20261107 ZJH 相机
    const CalibGridBoardSpec spec = boardOf(eType);   // 20261107 ZJH 板
    const int nExpect = calibGridBoardPointCount(spec);   // 20261107 ZJH 应有的点数
    const QString strType = calibGridBoardTypeName(eType);   // 20261107 ZJH 板型名（失败信息里带上）
    INFO("板型 ", strType.toStdString());
    const bool bChess = (eType == CalibGridBoardType::Chessboard);   // 20261107 ZJH 棋盘格门槛另算
    const double dTolFront = bChess ? kMaxErrChess : kMaxErrFront;   // 20261107 ZJH 近正对门槛
    const double dTolTilt = bChess ? kMaxErrChess : kMaxErrTilt;     // 20261107 ZJH 透视门槛
    SynthScene scene;          // 20261107 ZJH 场景
    scene.dNoiseSigma = 2.0;   // 20261107 ZJH 噪声 σ2
    // 20261107 ZJH ① 正常：点数对、顺序对、亚像素
    {
        QVector<QPointF> vecTruth;   // 20261107 ZJH 真值
        const HImage ho = renderSynthBoard(spec, cam, frontPose(), scene, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        CHECK(det.vecCorners.size() == nExpect);
        const PointErr e = compareToTruth(det, vecTruth);
        INFO("正常 最大 ", e.dMax, " px，RMS ", e.dRms, " px");
        CHECK(e.dMax < dTolFront);
        // 20261107 ZJH 物点：第 0 个是原点，行优先，格坐标 × 格距
        const QVector<QPointF> vecObj = calibGridBoardObjectPoints(spec);
        REQUIRE(vecObj.size() == det.vecCorners.size());
        bool bObj = true;   // 20261107 ZJH 物点逐个对上
        for (int k = 0; k < vecObj.size(); ++k) {
            if (std::fabs(det.vecCorners[k].dXMm - vecObj[k].x()) > 1e-9 || std::fabs(det.vecCorners[k].dYMm - vecObj[k].y()) > 1e-9) bObj = false;
        }
        CHECK(bObj);
    }
    // 20261107 ZJH ② 反色：图与规格都反色
    {
        CalibGridBoardSpec inv = spec;   // 20261107 ZJH 反色规格
        inv.bInvert = true;
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(inv, cam, frontPose(), scene, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, inv);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        const PointErr e = compareToTruth(det, vecTruth);
        INFO("反色 最大 ", e.dMax, " px");
        CHECK(e.dMax < dTolFront);
    }
    // 20261107 ZJH ③ 透视
    {
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(spec, cam, tiltPose(), scene, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        const PointErr e = compareToTruth(det, vecTruth);
        INFO("透视 最大 ", e.dMax, " px，RMS ", e.dRms, " px");
        CHECK(e.dMax < dTolTilt);
    }
    // 20261107 ZJH ④ 缺一个点：报找不全，说找到几个、要几个
    {
        SynthScene miss = scene;    // 20261107 ZJH 抹掉一个内部的点
        miss.nHideFeature = 23;
        const HImage ho = renderSynthBoard(spec, cam, frontPose(), miss, nullptr);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        CHECK_FALSE(det.bOk);
        CHECK(det.vecCorners.isEmpty());
        INFO("缺一个的原因：", det.strError.toStdString());
        CHECK(det.strError.contains(QStringLiteral("要 %1 个").arg(nExpect)));
        CHECK(det.strError.contains(QStringLiteral("找到 %1 个").arg(nExpect - 1)));
    }
    // 20261107 ZJH ⑤ 多一个杂点 + 视场边上的屏幕边框与黑块：扛住
    {
        SynthScene noisy = scene;   // 20261107 ZJH 杂物场景
        noisy.bScreenFrame = true;  // 20261107 ZJH 屏幕边框
        noisy.vecDarkBlocks = {QRectF(60, 60, 30, 30), QRectF(680, 470, 40, 25)};   // 20261107 ZJH 两个黑块（板外）
        if (eType == CalibGridBoardType::Chessboard) noisy.vecCheckerMarks = {QPointF(150, 300)};   // 20261107 ZJH 棋盘格的杂点：一个小 2×2 棋盘（出一个鞍点）
        else noisy.vecDarkDots = {QPointF(150, 300)};   // 20261107 ZJH 圆点板的杂点：一个大小相近的黑圆
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(spec, cam, frontPose(), noisy, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        const PointErr e = compareToTruth(det, vecTruth);
        INFO("杂物 最大 ", e.dMax, " px");
        CHECK(e.dMax < dTolFront);
    }
}

}   // namespace

TEST_CASE("CalibGridBoard 合成器: 正向投影与 HALCON project_3d_point 逐点一致（真值本身可信）") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleAsymmetric);
    QVector<double> vecX, vecY, vecZ;
    synthCameraPoints(spec, tiltPose(), &vecX, &vecY, &vecZ);
    const QVector<QPointF> vecMine = synthTruthPoints(spec, cam, tiltPose());
    REQUIRE(vecMine.size() == vecX.size());
    HTuple htX, htY, htZ, htRow, htCol;
    for (int k = 0; k < vecX.size(); ++k) { htX.Append(HTuple(vecX[k])); htY.Append(HTuple(vecY[k])); htZ.Append(HTuple(vecZ[k])); }
    HCamPar(synthCamParTuple(cam)).Project3dPoint(htX, htY, htZ, &htRow, &htCol);
    double dMax = 0.0;
    for (int k = 0; k < vecMine.size(); ++k) dMax = std::max(dMax, std::hypot(htCol[k].D() - vecMine[k].x(), htRow[k].D() - vecMine[k].y()));
    CHECK(dMax < 1e-6);
}

TEST_CASE("CalibGridBoard 规格: 点数、物点（左上第一个点为原点、非对称同行 2s）、不合法要说清") {
    CalibGridBoardSpec sym = boardOf(CalibGridBoardType::CircleSymmetric);
    CalibGridBoardSpec asym = boardOf(CalibGridBoardType::CircleAsymmetric);
    CalibGridBoardSpec chess = boardOf(CalibGridBoardType::Chessboard);
    CHECK(calibGridBoardPointCount(sym) == 70);
    CHECK(calibGridBoardPointCount(asym) == 70);
    CHECK(calibGridBoardPointCount(chess) == 54);   // 20261107 ZJH 内角点 9 × 6
    const QVector<QPointF> vecSym = calibGridBoardObjectPoints(sym);
    REQUIRE(vecSym.size() == 70);
    CHECK(vecSym[0] == QPointF(0, 0));
    CHECK(vecSym[1] == QPointF(3.0, 0));
    CHECK(vecSym[10] == QPointF(0, 3.0));
    const QVector<QPointF> vecAsym = calibGridBoardObjectPoints(asym);
    REQUIRE(vecAsym.size() == 70);
    CHECK(vecAsym[1] == QPointF(3.0, 0));     // 20261107 ZJH 同行相邻 2s
    CHECK(vecAsym[10] == QPointF(1.5, 1.5));  // 20261107 ZJH 第 1 行错开 s
    const QVector<QPointF> vecChess = calibGridBoardObjectPoints(chess);
    REQUIRE(vecChess.size() == 54);
    CHECK(vecChess[9] == QPointF(0, 3.0));    // 20261107 ZJH 每行 9 个内角点
    CHECK(calibGridBoardSpecProblem(sym).isEmpty());
    CalibGridBoardSpec bad = sym;
    bad.nCols = 2;
    CHECK_FALSE(calibGridBoardSpecProblem(bad).isEmpty());
    bad = sym;
    bad.dPitchMm = 0.0;
    CHECK(calibGridBoardSpecProblem(bad).contains(QStringLiteral("格距")));
    CHECK(calibGridBoardDescription(sym).contains(QStringLiteral("10×7")));
}

// 20261107 ZJH 亚像素实测（σ2 噪声，单点最大 / RMS，px）：对称圆点 正对 0.021 / 0.010、反色 0.023、透视 0.035 / 0.022；
// 非对称圆点 正对 0.023 / 0.012、反色 0.026、透视 0.043 / 0.020；棋盘格 正对 0.054 / 0.029、反色 0.064、透视 0.048 / 0.023。
// 门槛见 kMaxErrFront / kMaxErrTilt / kMaxErrChess；不细化（圆点只用二值重心、角点只用 facet 鞍点）时会越过门槛（变异 G1 / G2 钉住）
TEST_CASE("CalibGridBoard 对称圆点: 正常 / 反色 / 透视 / 缺一个报找不全 / 多一个杂点与屏幕边框扛住") {
    checkBoardFamily(CalibGridBoardType::CircleSymmetric);
}

TEST_CASE("CalibGridBoard 非对称圆点: 正常 / 反色 / 透视 / 缺一个报找不全 / 多一个杂点与屏幕边框扛住") {
    checkBoardFamily(CalibGridBoardType::CircleAsymmetric);
}

TEST_CASE("CalibGridBoard 棋盘格: 正常 / 反色 / 透视 / 缺一个角点报找不全 / 多一个鞍点与屏幕边框扛住") {
    checkBoardFamily(CalibGridBoardType::Chessboard);
}

TEST_CASE("CalibGridBoard 方向: 对称圆点转 180° 原点仍取图上最靠左上的点；棋盘格靠左上角黑格、非对称圆点靠交错，转 180° 仍认出原来的原点") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    SynthPose rot = frontPose();
    rot.dGamma = 183.0;   // 20261107 ZJH 板在图上倒过来
    // 20261107 ZJH 对称圆点：点阵 180° 对称，原点取图上左上角那个——与真值（板上的原点）正好倒序
    {
        const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(spec, cam, rot, scene, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        CHECK(compareToTruth(det, vecTruth, true).dMax < kMaxErrFront);
        // 20261107 ZJH 原点在图上最靠左上、行沿图像 x 增大
        CHECK(det.vecCorners[0].dCol + det.vecCorners[0].dRow < det.vecCorners[69].dCol + det.vecCorners[69].dRow);
        CHECK(det.vecCorners[1].dCol > det.vecCorners[0].dCol);
    }
    // 20261107 ZJH 棋盘格 10 × 7（行列和为奇）：左上角黑格定方向，转 180° 后原点仍是板上那个角（在图的右下）
    {
        const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::Chessboard);
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(spec, cam, rot, scene, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        CHECK(compareToTruth(det, vecTruth).dMax < kMaxErrChess);
    }
    // 20261107 ZJH 非对称圆点 7 行（奇数行）：交错自带方向
    {
        const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleAsymmetric);
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(spec, cam, rot, scene, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        CHECK(compareToTruth(det, vecTruth).dMax < kMaxErrFront);
    }
}

TEST_CASE("CalibGridBoard 说人话: 反色没选对、行列数填少、杂点刚好落在格的延长线上也扛住") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);
    // 20261107 ZJH 反色图、规格没勾反色：不认（不悄悄换极性），原因点名「反色」
    {
        CalibGridBoardSpec inv = spec;
        inv.bInvert = true;
        const HImage ho = renderSynthBoard(inv, cam, frontPose(), scene, nullptr);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        CHECK_FALSE(det.bOk);
        INFO(det.strError.toStdString());
        CHECK(det.strError.contains(QStringLiteral("反过来能找全 70 个")));
        CHECK(det.strError.contains(QStringLiteral("勾上「反色」")));
    }
    // 20261107 ZJH 列数填少了（板 10 列填 9）：排得出不止一种，不猜，说行列数
    {
        CalibGridBoardSpec few = spec;
        few.nCols = 9;
        const HImage ho = renderSynthBoard(spec, cam, frontPose(), scene, nullptr);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, few);
        CHECK_FALSE(det.bOk);
        INFO(det.strError.toStdString());
        CHECK(det.strError.contains(QStringLiteral("行列数")));
    }
    // 20261107 ZJH 杂点刚好落在第 3 行往左延长一格的位置：并进簇里也只有一种 10 × 7 的排法
    {
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, frontPose());
        SynthScene extra = scene;
        extra.vecDarkDots = {vecTruth[30] * 2.0 - vecTruth[31]};
        extra.dDotRadius = 7.0;
        const HImage ho = renderSynthBoard(spec, cam, frontPose(), extra, nullptr);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
        CHECK(compareToTruth(det, vecTruth).dMax < kMaxErrFront);
    }
    // 20261107 ZJH 缺一个圆、那个位置上放一个大小相近却不是圆的东西（细长条 = 划痕 / 字；圆环 = 不实心）：不许冒充圆点，照样报找不全
    {
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, frontPose());
        const QPointF ptMiss = vecTruth[23];   // 20261107 ZJH 被抹掉的那个圆的位置
        SynthScene bar = scene;                // 20261107 ZJH 细长条：4 × 32 px（面积约圆的 0.7、长短轴比约 8；两头离邻圆还有 6 px，不粘连）
        bar.nHideFeature = 23;
        bar.vecDarkBlocks = {QRectF(ptMiss.x() - 16.0, ptMiss.y() - 2.0, 32.0, 4.0)};
        const CalibBoardDetection detBar = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, frontPose(), bar, nullptr), spec);
        CHECK_FALSE(detBar.bOk);
        CHECK(detBar.strError.contains(QStringLiteral("找到 69 个")));
        SynthScene ring = scene;               // 20261107 ZJH 圆环：外 7.5 内 4.5 px（凸度约 0.6、不像实心椭圆）
        ring.nHideFeature = 23;
        ring.vecRings = {ptMiss};
        const CalibBoardDetection detRing = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, frontPose(), ring, nullptr), spec);
        CHECK_FALSE(detRing.bOk);
        CHECK(detRing.strError.contains(QStringLiteral("找到 69 个")));
        SynthScene big = scene;                // 20261107 ZJH 大黑圆：形状是圆、面积是圆点的 4 倍（半径 15 px，离邻圆还有 7 px）——大小对不上的不收
        big.nHideFeature = 23;
        big.vecDarkDots = {ptMiss};
        big.dDotRadius = 15.0;
        const CalibBoardDetection detBig = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, frontPose(), big, nullptr), spec);
        CHECK_FALSE(detBig.bOk);
        CHECK(detBig.strError.contains(QStringLiteral("找到 69 个")));
    }
    // 20261107 ZJH 最右一列圆心正好落在图边（半个圆在图外）：半个圆的重心是偏的，不收，报找不全（63 个）
    {
        SynthPose shifted;                 // 20261107 ZJH 正对（列是竖直的）、板往右挪，让第 9 列圆心都落到图的最右一列像素上
        shifted.dTz = 0.16;
        const QVector<QPointF> vecBase = synthTruthPoints(spec, cam, shifted);
        shifted.dTx += (cam.nWidth - 1 - vecBase[9].x()) * cam.dSx * shifted.dTz / cam.dFocusM;   // 20261107 ZJH 像素差折回板平移（近正对，一阶足够）
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, shifted, scene, nullptr), spec);
        CHECK_FALSE(det.bOk);
        INFO(det.strError.toStdString());
        CHECK(det.strError.contains(QStringLiteral("找到 63 个")));
    }
    // 20261107 ZJH 空白图：说没找到
    {
        const HImage ho = renderSynthBoard(spec, cam, frontPose(), scene, nullptr).ScaleImage(0.0, 128.0);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        CHECK_FALSE(det.bOk);
        CHECK_FALSE(det.strError.isEmpty());
    }
}

// ============================================================================
// 20261107 ZJH 求解：同一块板多姿态合成图（已知内参与畸变）→ 求出的焦距 / 主点 / 畸变与真值相符
// ============================================================================
namespace {

// 20261107 ZJH 求解用的相机：1024×768、12 mm、4.8 µm、κ = −1500 /m²（桶形，图角约 1%）、主点偏开图心
SynthCamera solveCamera() {
    SynthCamera cam;
    cam.dFocusM = 0.012;
    cam.dKappa = -1500.0;
    cam.dSx = cam.dSy = 4.8e-6;
    cam.dCx = 525.3;
    cam.dCy = 374.6;
    cam.nWidth = 1024;
    cam.nHeight = 768;
    return cam;
}

// 20261107 ZJH 10 个姿态：正对、四角平移、前后左右倾 20–35°、转 90°（覆盖整幅图，畸变才解得准）
QVector<SynthPose> solvePoses() {
    auto fn = [](double tx, double ty, double tz, double a, double b, double g) { SynthPose p; p.dTx = tx; p.dTy = ty; p.dTz = tz; p.dAlpha = a; p.dBeta = b; p.dGamma = g; return p; };
    return {fn(0.0, 0.0, 0.50, 0, 0, 0),
            fn(0.045, 0.03, 0.60, 20, 10, 0), fn(-0.045, 0.03, 0.60, -20, 10, 5),
            fn(0.045, -0.03, 0.60, 15, -20, -5), fn(-0.045, -0.03, 0.60, -15, -20, 10),
            fn(0.0, 0.0, 0.55, 35, 0, 0), fn(0.0, 0.0, 0.55, 0, 35, 0),
            fn(0.02, -0.01, 0.52, -30, 15, 20), fn(-0.02, 0.01, 0.52, 10, -30, -20),
            fn(0.0, 0.0, 0.62, 0, 0, 90)};
}

// 20261107 ZJH 跑一套求解（给定相机、姿态、起始焦距），交回报告与内参
// 20261107 ZJH pSolveSpec：求解时填的规格（可空 = 与画图的同一份；给了 = 模拟现场手填的与实物不一样）
CalibSolveReport solveSynthWith(const CalibGridBoardSpec& spec, const SynthCamera& cam, const QVector<SynthPose>& vecPoses, double dStartFocusMm, CalibTable* pCalib,
                                const CalibGridBoardSpec* pSolveSpec = nullptr) {
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    CalibGridBoardInput in;
    in.board = pSolveSpec ? *pSolveSpec : spec;
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = dStartFocusMm;
    in.setup.dPixelSizeUm = cam.dSx * 1e6;
    for (int i = 0; i < vecPoses.size(); ++i) {
        QVector<QPointF> vecTruth;
        in.vecImages.push_back(renderSynthBoard(spec, cam, vecPoses[i], scene, &vecTruth));
        bool bInside = true;   // 20261107 ZJH 合成姿态让整块板都在图内（真值点离图边 ≥ 10 px）
        for (const QPointF& p : vecTruth) if (p.x() < 10 || p.y() < 10 || p.x() > cam.nWidth - 10 || p.y() > cam.nHeight - 10) bInside = false;
        REQUIRE_MESSAGE(bInside, "姿态 ", i, " 的板出了图");
    }
    return CalibSolver::solveGridBoard(in, pCalib);
}

// 20261107 ZJH 标准相机 + 前 nPoses 个姿态，起始焦距偏 8%（现场只知道标称）
CalibSolveReport solveSynth(const CalibGridBoardSpec& spec, int nPoses, CalibTable* pCalib) {
    return solveSynthWith(spec, solveCamera(), solvePoses().mid(0, nPoses), 13.0, pCalib);
}

}   // namespace

// 20261107 ZJH 门槛理由（σ1 噪声、起始焦距偏 8%，实测见 INFO）：对称圆点 10 姿态实测 焦距 +0.005%、κ +0.05%、主点 (0.0, −0.07) px、HALCON 重投影 0.006 px。
// 门槛按实测放 5–10 倍，仍比「物点约定错 / 方向认错一张」造成的偏差小一个数量级以上（那种错重投影就是几个像素）
TEST_CASE("CalibGridBoard 求解: 对称圆点 10 姿态合成图 → 焦距 / 主点 / 畸变与真值相符，残差在亚像素") {
    const SynthCamera cam = solveCamera();
    CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);
    spec.dPitchMm = 10.0;   // 20261107 ZJH 整板 120 × 90 mm：在 0.5–0.6 m 处占画面一半以上（板太小主点解不准，实测 3 mm 格距时主点行偏 10 px）
    CalibTable calib;
    const CalibSolveReport rep = solveSynth(spec, 10, &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    CHECK(rep.nUsedPoses == 10);
    const QVector<double>& vec = calib.plate().vecCamPar;   // 20261107 ZJH [f, κ, sx, sy, cx, cy, w, h]
    REQUIRE(vec.size() == 8);
    INFO("f ", vec[0], " κ ", vec[1], " cx ", vec[4], " cy ", vec[5], " HALCON 重投影 ", rep.dHalconErrorPx, " 回算 RMS ", rep.residual.dRmsPx);
    CHECK(std::fabs(vec[0] - cam.dFocusM) / cam.dFocusM < 0.0005);
    CHECK(std::fabs(vec[1] - cam.dKappa) / std::fabs(cam.dKappa) < 0.01);
    CHECK(std::fabs(vec[4] - cam.dCx) < 1.0);
    CHECK(std::fabs(vec[5] - cam.dCy) < 1.0);
    CHECK(rep.dHalconErrorPx < 0.05);
    CHECK(rep.residual.dRmsPx < 0.05);
    CHECK(calib.mode() == CalibMode::Plate);
    CHECK(calib.nonlinear());
    CHECK(calib.plate().strPlateDescr.contains(QStringLiteral("对称圆点")));
    CHECK(rep.quality.bValid);
    CHECK(rep.quality.eBoard == CalibBoardKind::GridBoard);
}

// 20261107 ZJH 实测（8 姿态）：棋盘格 焦距 −0.035%、主点 (−1.2, −1.7) px、重投影 0.046 px；非对称圆点 焦距 −0.001%、主点 (0.2, 0.2) px、重投影 0.009 px。
// 棋盘格角点比圆心噪一些（见检测门槛），主点门槛放 3 px
TEST_CASE("CalibGridBoard 求解: 棋盘格与非对称圆点同一条路——物点约定对（重投影亚像素、焦距 / 主点对得上）") {
    const SynthCamera cam = solveCamera();
    for (CalibGridBoardType e : {CalibGridBoardType::Chessboard, CalibGridBoardType::CircleAsymmetric}) {
        CalibGridBoardSpec spec = boardOf(e);
        spec.dPitchMm = (e == CalibGridBoardType::CircleAsymmetric) ? 5.0 : 10.0;   // 20261107 ZJH 整板与对称圆点那条一样宽
        CalibTable calib;
        const CalibSolveReport rep = solveSynth(spec, 8, &calib);
        INFO("板型 ", calibGridBoardTypeName(e).toStdString());
        REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
        CHECK(rep.nUsedPoses == 8);
        const QVector<double>& vec = calib.plate().vecCamPar;   // 20261107 ZJH 内参
        REQUIRE(vec.size() == 8);
        INFO("f ", vec[0], " κ ", vec[1], " cx ", vec[4], " cy ", vec[5], " HALCON 重投影 ", rep.dHalconErrorPx);
        CHECK(std::fabs(vec[0] - cam.dFocusM) / cam.dFocusM < 0.002);
        CHECK(std::fabs(vec[4] - cam.dCx) < 3.0);
        CHECK(std::fabs(vec[5] - cam.dCy) < 3.0);
        CHECK(rep.dHalconErrorPx < 0.1);
    }
}

// 20261107 ZJH 圆心透视偏差校正：广角（4 mm）+ 大圆（直径比 0.7、近处直径约 40 px）时椭圆重心偏离圆心投影约 0.1–0.2 px，系统性地偏向一边，
// 不校正会被吸进焦距与畸变——实测不校正 焦距 −0.041%、κ +0.13%；校正后 焦距 +0.003%、κ +0.05%（主点两种都在 0.1 px 内）。
// 0.04% 的焦距就是 100 mm 视场里 40 µm 的比例误差，精密测量不能不管。
// 现场手填的直径比故意填错（实物 0.7、填 0.5）：校正用的是各张实测的直径比，不吃手填的（按 0.5 算只校正一半，焦距偏 0.02%）
TEST_CASE("CalibGridBoard 求解: 广角大圆点——圆心透视偏差校正后焦距 / 畸变回到真值（直径比用实测的，手填错了也不影响）") {
    SynthCamera cam = solveCamera();
    cam.dFocusM = 0.004;       // 20261107 ZJH 4 mm 广角
    cam.dKappa = -4000.0;      // 20261107 ZJH 图角约 4% 桶形
    CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);
    spec.dPitchMm = 20.0;      // 20261107 ZJH 大板
    spec.dCircleRatio = 0.7;   // 20261107 ZJH 大圆
    auto fn = [](double tx, double ty, double tz, double a, double b, double g) { SynthPose p; p.dTx = tx; p.dTy = ty; p.dTz = tz; p.dAlpha = a; p.dBeta = b; p.dGamma = g; return p; };
    const QVector<SynthPose> vecPoses = {fn(0, 0, 0.30, 0, 0, 0), fn(0.03, 0.02, 0.34, 25, 10, 0), fn(-0.03, 0.02, 0.34, -25, 10, 5), fn(0.03, -0.02, 0.34, 15, -25, -5),
                                         fn(-0.03, -0.02, 0.34, -15, -25, 10), fn(0, 0, 0.33, 40, 0, 0), fn(0, 0, 0.33, 0, 40, 0), fn(0.01, -0.01, 0.32, -35, 15, 20),
                                         fn(-0.01, 0.01, 0.32, 10, -35, -20), fn(0, 0, 0.36, 0, 0, 90)};
    CalibGridBoardSpec typed = spec;   // 20261107 ZJH 现场手填的规格：直径比填成 AlignSim 缺省 0.5
    typed.dCircleRatio = 0.5;
    CalibTable calib;
    const CalibSolveReport rep = solveSynthWith(spec, cam, vecPoses, 4.4, &calib, &typed);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    const QVector<double>& vec = calib.plate().vecCamPar;   // 20261107 ZJH 内参
    REQUIRE(vec.size() == 8);
    INFO("f ", vec[0], " κ ", vec[1], " cx ", vec[4], " cy ", vec[5], " HALCON 重投影 ", rep.dHalconErrorPx);
    CHECK(std::fabs(vec[0] - cam.dFocusM) / cam.dFocusM < 0.00015);
    CHECK(std::fabs(vec[1] - cam.dKappa) / std::fabs(cam.dKappa) < 0.001);
    CHECK(std::fabs(vec[4] - cam.dCx) < 0.5);
    CHECK(std::fabs(vec[5] - cam.dCy) < 0.5);
    // 20261107 ZJH 求解用的直径比是各张实测的（不是手填的）：报告里逐张检测的实测直径比贴近 0.7
    REQUIRE(!rep.vecBoardDetections.isEmpty());
    CHECK(rep.vecBoardDetections.first().dMarkDiameterRatio == doctest::Approx(0.7).epsilon(0.02));
}

// 20261107 ZJH T2：Halcon 风格圆点板求解。门槛同对称圆点那条（两条路的圆心都做圆心透视偏差校正）。实测（σ1、起始焦距偏 8%）：
// 正常（find_calib_object）焦距 +0.009%、κ −0.06%、主点 (0.0, −0.38) px、重投影 0.008 px；反色（圆点网格 + 定向三角）焦距 +0.008%、κ −0.04%、主点 (−0.03, −0.31) px、重投影 0.006 px。
// 正常图走 find_calib_object（gen_caltab 的 .descr），反色图走圆点网格 + 定向三角——两条路解出的内参都要对，报告逐张写走了哪条路
TEST_CASE("T2 Halcon 风格圆点板 求解: 10 姿态合成图（正常 / 反色）→ 焦距 / 主点 / 畸变与真值相符，逐张写走了哪条路") {
    const SynthCamera cam = solveCamera();
    for (bool bInvert : {false, true}) {
        CalibGridBoardSpec spec = hcBoard();
        spec.dPitchMm = 10.0;      // 20261107 ZJH 整板 120 × 90 mm（含外框留白，同对称圆点那条）
        spec.bInvert = bInvert;
        CalibTable calib;
        const CalibSolveReport rep = solveSynth(spec, 10, &calib);
        INFO((bInvert ? "反色" : "正常"), "：", rep.strError.toStdString(), " ", rep.lstFailedReasons.join(QStringLiteral(" / ")).toStdString());
        REQUIRE(rep.bOk);
        CHECK(rep.nUsedPoses == 10);
        const QVector<double>& vec = calib.plate().vecCamPar;   // 20261107 ZJH 内参
        REQUIRE(vec.size() == 8);
        INFO("f ", vec[0], " κ ", vec[1], " cx ", vec[4], " cy ", vec[5], " HALCON 重投影 ", rep.dHalconErrorPx, " 回算 RMS ", rep.residual.dRmsPx);
        CHECK(std::fabs(vec[0] - cam.dFocusM) / cam.dFocusM < 0.0005);
        CHECK(std::fabs(vec[1] - cam.dKappa) / std::fabs(cam.dKappa) < 0.01);
        CHECK(std::fabs(vec[4] - cam.dCx) < 1.0);
        CHECK(std::fabs(vec[5] - cam.dCy) < 1.0);
        CHECK(rep.dHalconErrorPx < 0.05);
        CHECK(calib.plate().strPlateDescr.contains(QStringLiteral("Halcon 风格圆点板")));
        for (const CalibBoardDetection& d : rep.vecBoardDetections) {   // 20261107 ZJH 逐张走了哪条路
            CHECK(d.strNote.contains(bInvert ? QStringLiteral("定向三角") : QStringLiteral("find_calib_object 找到")));
            CHECK(d.strNote.contains(QStringLiteral("定向三角")) == bInvert);   // 20261107 ZJH 正常图不该退到圆点网格那条
            // 20261107 ZJH 物点约定（两条路一样）：行优先、第 1 个 = (s, 0)、第 10 个（下一行第一个）= (0, s)——行列颠倒解得出内参，但量出的 x、y 对调
            REQUIRE(d.vecCorners.size() == 70);
            CHECK(d.vecCorners[1].dXMm == doctest::Approx(10.0));
            CHECK(d.vecCorners[1].dYMm == doctest::Approx(0.0));
            CHECK(d.vecCorners[10].dXMm == doctest::Approx(0.0));
            CHECK(d.vecCorners[10].dYMm == doctest::Approx(10.0));
            // 20261107 ZJH 两条路都量直径比（find_calib_object 那条按标志点轮廓面积），求解的圆心透视校正用实测的
            CHECK(d.dMarkDiameterRatio == doctest::Approx(0.5).epsilon(0.05));
        }
    }
}

TEST_CASE("CalibGridBoard 求解: 少于 3 张能用的图、规格不合法要说清") {
    CalibTable calib;
    CalibGridBoardInput in;
    in.board = boardOf(CalibGridBoardType::CircleSymmetric);
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    CHECK(CalibSolver::solveGridBoard(in, &calib).strError.contains(QStringLiteral("至少")));
    in.board.dPitchMm = -1.0;
    for (int i = 0; i < 3; ++i) in.vecImages.push_back(renderSynthBoard(boardOf(CalibGridBoardType::CircleSymmetric), detCamera(), frontPose(), SynthScene(), nullptr));
    CHECK(CalibSolver::solveGridBoard(in, &calib).strError.contains(QStringLiteral("格距")));
    CHECK_FALSE(calib.hasScale());
}

TEST_CASE("CalibGridBoard 单张找板: findGridBoardOne 找到 70 点（x = 列、y = 行），找不到给与求解同一句原因") {
    const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);
    QVector<QPointF> vecTruth;
    const HImage ho = renderSynthBoard(spec, detCamera(), frontPose(), SynthScene(), &vecTruth);
    const CalibBoardFindResult r = CalibSolver::findGridBoardOne(spec, ho);
    REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
    REQUIRE(r.vecPoints.size() == 70);
    CHECK(std::hypot(r.vecPoints[0].x() - vecTruth[0].x(), r.vecPoints[0].y() - vecTruth[0].y()) < kMaxErrFront);
    const CalibBoardFindResult rBlank = CalibSolver::findGridBoardOne(spec, ho.ScaleImage(0.0, 128.0));
    CHECK_FALSE(rBlank.bOk);
    CHECK(rBlank.vecPoints.isEmpty());
    CHECK(rBlank.strError == CalibGridBoardDetector::detect(ho.ScaleImage(0.0, 128.0), spec).strError);
}

// ============================================================================
// 20261107 ZJH T2：AlignSim 的 Halcon 风格圆点板（圆点阵列 + 外框 + 左上角定向三角，配套 gen_caltab 参数）。
// 检测两条路：① 按 gen_caltab(列, 行, 圆心距, 直径比) 生成 .descr，用 HALCON find_calib_object 找（AlignSim 画法实测也找得到）；
// ② 找不到（外框尺寸不同、反色等）退到「圆点网格（对称圆点检测器，外框与三角当杂物排除）+ 定向三角定方向」。两条路原点都是三角旁那个圆
// ============================================================================
TEST_CASE("T2 Halcon 风格圆点板 规格: 70 点、物点同对称圆点（原点 = 三角旁那个圆）、描述带板型名、直径比照查") {
    const CalibGridBoardSpec spec = hcBoard();
    CHECK(calibGridBoardPointCount(spec) == 70);
    const QVector<QPointF> vec = calibGridBoardObjectPoints(spec);
    REQUIRE(vec.size() == 70);
    CHECK(vec[0] == QPointF(0, 0));
    CHECK(vec[1] == QPointF(3.0, 0));
    CHECK(vec[10] == QPointF(0, 3.0));
    CHECK(calibGridBoardDescription(spec).contains(QStringLiteral("Halcon 风格圆点板 10×7")));
    CalibGridBoardSpec bad = spec;
    bad.dCircleRatio = 0.95;
    CHECK(calibGridBoardSpecProblem(bad).contains(QStringLiteral("直径比")));
}

// 20261107 ZJH 实测（σ2 噪声，单点最大 px）：正对 0.021、透视 0.035、转 180° 0.021、反色 0.024、官方外框 0.021（转 180° 同）、7 × 7 方板转 90° 0.022；
// 门槛同对称圆点（kMaxErrFront 0.05 / kMaxErrTilt 0.08）——圆心是同一个覆盖率重心。转 180° 时圆点阵列与正对那张逐像素一样、只有三角换了角，
// 认错方向就是整块倒序（红灯时实测最大 324 px）
TEST_CASE("T2 Halcon 风格圆点板 检测器（圆点网格 + 定向三角）: 正对 / 透视 / 反色点数与顺序对；转 180° 原点仍是三角旁那个；官方外框几何与方板转 90° 也认") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 2.0;
    const CalibGridBoardSpec spec = hcBoard();
    SynthPose rot = frontPose();
    rot.dGamma = 183.0;   // 20261107 ZJH 板在图上倒过来（三角跑到右下）
    struct Case { const char* szName; CalibGridBoardSpec spec; SynthPose pose; bool bOfficial; double dTol; };
    CalibGridBoardSpec inv = spec;
    inv.bInvert = true;
    CalibGridBoardSpec square = spec;   // 20261107 ZJH 7 × 7 方板：四个 90° 朝向都排得下，只有三角分得清
    square.nCols = 7;
    SynthPose rot90 = frontPose();
    rot90.dGamma = 93.0;
    const Case arr[] = {{"正对", spec, frontPose(), false, kMaxErrFront}, {"透视", spec, tiltPose(), false, kMaxErrTilt},
                        {"转 180°", spec, rot, false, kMaxErrFront}, {"反色", inv, frontPose(), false, kMaxErrFront},
                        {"官方外框", spec, frontPose(), true, kMaxErrFront}, {"官方外框转 180°", spec, rot, true, kMaxErrFront},
                        {"方板转 90°", square, rot90, false, kMaxErrFront}};
    for (const Case& c : arr) {
        SynthScene sc = scene;
        sc.bOfficialCaltab = c.bOfficial;
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(c.spec, cam, c.pose, sc, &vecTruth);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, c.spec);
        INFO(std::string(c.szName), "：", det.strError.toStdString(), " | ", det.strHint.toStdString());   // 20261107 ZJH const char* 要包成 string（doctest 会打成地址）
        REQUIRE(det.bOk);
        CHECK(det.vecCorners.size() == calibGridBoardPointCount(c.spec));
        const PointErr e = compareToTruth(det, vecTruth);   // 20261107 ZJH 按真值原序比：原点是板上三角旁那个圆，不随图上朝向变
        INFO("最大 ", e.dMax, " px，RMS ", e.dRms, " px");
        CHECK(e.dMax < c.dTol);
        CHECK(det.vecCorners[0].dXMm == 0.0);
        CHECK(det.vecCorners[1].dXMm == doctest::Approx(3.0));
    }
}

TEST_CASE("T2 Halcon 风格圆点板 检测器: 定向三角被挡住时不猜方向、说清；缺一个圆照样报找不全") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    const CalibGridBoardSpec spec = hcBoard();
    // 20261107 ZJH 三角处盖一块底色：四个角都像背景 → 不猜（对称圆点那条「最靠左上」的规则不用在这里）
    {
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, frontPose());
        const QPointF ptTri = vecTruth[0] - (vecTruth[1] - vecTruth[0]) * 0.7 - (vecTruth[10] - vecTruth[0]) * 0.7;   // 20261107 ZJH 三角重心附近
        const double dP = std::hypot(vecTruth[1].x() - vecTruth[0].x(), vecTruth[1].y() - vecTruth[0].y());           // 20261107 ZJH 圆心距（px）
        SynthScene hide = scene;
        hide.vecBrightBlocks = {QRectF(ptTri.x() - 0.3 * dP, ptTri.y() - 0.3 * dP, 0.6 * dP, 0.6 * dP)};
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, frontPose(), hide, nullptr), spec);
        INFO(det.strError.toStdString());
        CHECK_FALSE(det.bOk);
        CHECK(det.strError.contains(QStringLiteral("定向三角")));
    }
    // 20261107 ZJH 对角（右下）同一位置也放一块黑：两个角都像三角、分不清 → 不猜
    {
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, frontPose());
        const QPointF ptFake = vecTruth[69] + (vecTruth[69] - vecTruth[68]) * 0.7 + (vecTruth[69] - vecTruth[59]) * 0.7;   // 20261107 ZJH 右下角的三角位置
        const double dP = std::hypot(vecTruth[1].x() - vecTruth[0].x(), vecTruth[1].y() - vecTruth[0].y());              // 20261107 ZJH 圆心距（px）
        SynthScene fake = scene;
        fake.vecDarkBlocks = {QRectF(ptFake.x() - 0.15 * dP, ptFake.y() - 0.15 * dP, 0.3 * dP, 0.3 * dP)};
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, frontPose(), fake, nullptr), spec);
        INFO(det.strError.toStdString());
        CHECK_FALSE(det.bOk);
        CHECK(det.strError.contains(QStringLiteral("定向三角")));
    }
    // 20261107 ZJH 缺一个圆：说找到 69 个、要 70 个
    {
        SynthScene miss = scene;
        miss.nHideFeature = 23;
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, frontPose(), miss, nullptr), spec);
        CHECK_FALSE(det.bOk);
        INFO(det.strError.toStdString());
        CHECK(det.strError.contains(QStringLiteral("要 70 个")));
        // 20261109 ZJH T4：缺的那个夹在中间、那儿是空白板面（不是被挡住）——部分也不收，先说「有圆点没看见」
        CHECK(det.strError.startsWith(QStringLiteral("有圆点没看见")));
    }
}

// 20261107 ZJH 实测单点最大：find_calib_object 那条 正对 / 转 180° 0.024 px、透视 0.032 px；反色走圆点网格 + 定向三角 0.021 px
TEST_CASE("T2 Halcon 风格圆点板 单张找板: 先 find_calib_object（gen_caltab 生成的 .descr，AlignSim 画法也找得到），反色找不到退到圆点网格 + 定向三角；哪条路写在结果里；转 180° 两条路原点都对") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    const CalibGridBoardSpec spec = hcBoard();
    SynthPose rot = frontPose();
    rot.dGamma = 183.0;
    // 20261107 ZJH ① AlignSim 画法、正对与转 180°：find_calib_object 那条路
    for (const SynthPose& pose : {frontPose(), rot, tiltPose()}) {
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(spec, cam, pose, scene, &vecTruth);
        const CalibBoardFindResult r = CalibSolver::findGridBoardOne(spec, ho, hcSetup());
        INFO("γ=", pose.dGamma, " α=", pose.dAlpha, "：", r.strError.toStdString(), " | ", r.strNote.toStdString());
        REQUIRE(r.bOk);
        CHECK(r.strNote.contains(QStringLiteral("find_calib_object 找到")));
        CHECK_FALSE(r.strNote.contains(QStringLiteral("定向三角")));   // 20261107 ZJH 走的是 find_calib_object 那条，不是退下来的
        const double dErr = findMaxErr(r, vecTruth);
        INFO("最大 ", dErr, " px");
        CHECK(dErr < kMaxErrTilt);
    }
    // 20261107 ZJH ② 反色：find_calib_object 找不到（实测 #8431），退到圆点网格 + 定向三角；转 180° 原点照样对
    CalibGridBoardSpec inv = spec;
    inv.bInvert = true;
    for (const SynthPose& pose : {frontPose(), rot}) {
        QVector<QPointF> vecTruth;
        const HImage ho = renderSynthBoard(inv, cam, pose, scene, &vecTruth);
        const CalibBoardFindResult r = CalibSolver::findGridBoardOne(inv, ho, hcSetup());
        INFO("反色 γ=", pose.dGamma, "：", r.strError.toStdString(), " | ", r.strNote.toStdString());
        REQUIRE(r.bOk);
        CHECK(r.strNote.contains(QStringLiteral("定向三角")));
        CHECK_FALSE(r.strNote.contains(QStringLiteral("find_calib_object 找到")));
        CHECK(findMaxErr(r, vecTruth) < kMaxErrFront);
    }
    // 20261107 ZJH ③ 空白图：两条路都没找到，原因里两条都说
    const CalibBoardFindResult rBlank = CalibSolver::findGridBoardOne(spec, renderSynthBoard(spec, cam, frontPose(), scene, nullptr).ScaleImage(0.0, 128.0), hcSetup());
    CHECK_FALSE(rBlank.bOk);
    INFO(rBlank.strError.toStdString());
    CHECK(rBlank.strError.contains(QStringLiteral("gen_caltab")));
    CHECK(rBlank.vecPoints.isEmpty());
}

// 20261108 ZJH T3：追加那句改成中性的（用户 11-08：Halcon 风格圆点板有外框，原来那句「没有外框的圆点板改成对称 / 非对称圆点」指错了方向）——
// 有一大簇成格圆点时说「不是这个 .descr 描述的板：AlignSim 画的板请把板型改成对应的那种」，不再点名对称 / 非对称圆点；Halcon 风格圆点板上同样说；空白图不追加
TEST_CASE("CalibGridBoard #8404: 圆点板拿 HALCON 官方板去找，原因后面追加中性的「改板型」那一句（不点名对称 / 非对称）；Halcon 风格板同样；空白图不追加") {
    const CalibGridBoardSpec spec = boardOf(CalibGridBoardType::CircleSymmetric);
    const HImage ho = renderSynthBoard(spec, detCamera(), frontPose(), SynthScene(), nullptr);
    CHECK(CalibGridBoardDetector::largestCircleCluster(ho) >= 60);
    CHECK(CalibGridBoardDetector::largestCircleCluster(ho.ScaleImage(0.0, 128.0)) == 0);
    CalibCameraSetup setup;
    setup.strCameraType = QStringLiteral("area_scan_division");
    setup.dFocusMm = 8.0;
    setup.dPixelSizeUm = 5.0;
    const QString strTail = QStringLiteral("。图里有一大簇规则排布的圆点，不是这个 .descr 描述的板：AlignSim 画的板请把板型改成对应的那种");   // 20261108 ZJH 新句（整句钉住）
    const CalibBoardFindResult r = CalibSolver::findPlateOne(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr"), setup, ho);
    REQUIRE_FALSE(r.bOk);
    INFO(r.strError.toStdString());
    CHECK(r.strError.contains(QStringLiteral("#8404")));
    CHECK(r.strError.endsWith(strTail));                                   // 20261108 ZJH 追加在末尾、一字不差
    CHECK_FALSE(r.strError.contains(QStringLiteral("对称圆点")));          // 20261108 ZJH 不再点名对称 / 非对称圆点（指错方向的那句没了）
    CHECK_FALSE(r.strError.contains(QStringLiteral("没有外框")));
    // 20261108 ZJH Halcon 风格圆点板（有外框）拿 caltab_100mm 找：同一句中性的（不说「没有外框」）
    const HImage hoHc = renderSynthBoard(hcBoard(), detCamera(), frontPose(), SynthScene(), nullptr);
    const CalibBoardFindResult rHc = CalibSolver::findPlateOne(calibDefaultPlateRef(), setup, hoHc);
    INFO(rHc.strError.toStdString());
    REQUIRE_FALSE(rHc.bOk);
    CHECK((rHc.strError.contains(QStringLiteral("#8404")) == rHc.strError.endsWith(strTail)));   // 20261108 ZJH #8404 就追加、别的码不追加
    CHECK_FALSE(rHc.strError.contains(QStringLiteral("没有外框")));
    const CalibBoardFindResult rBlank = CalibSolver::findPlateOne(QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr"), setup, ho.ScaleImage(0.0, 128.0));
    CHECK_FALSE(rBlank.bOk);
    CHECK_FALSE(rBlank.strError.contains(strTail));
}

// ============================================================================
// 20261108 ZJH T3 认板型（用户 11-08 21:03「还是不行」：AlignSim 画的 Halcon 风格圆点板 10×7，向导板型停在 HALCON 官方板 → #8404）。
// CalibSolver::recognizeBoard：便宜的判据数行列（surveyCircles / surveyChess）→ 按优先序真找一遍，找到才算认出；
// 优先序：圆点方格网有定向三角 → Halcon 风格（带方向，对称圆点检测器在它上面也找得到 70 点）→ 对称圆点；交错 → 棋盘格 → 非对称圆点；
// 都不是 → 棋盘格 → DM 码棋盘格。先轮到当前板型就停（图上就是当前板型，行列数填错）
// ============================================================================
namespace {
// 20261108 ZJH 认板型用的基准规格：格距 / 直径比沿用（向导表单里的），板型与行列数由认板型改
CalibGridBoardSpec recogBase() {
    CalibGridBoardSpec spec;       // 20261108 ZJH 缺省 10 × 7、直径比 0.5
    spec.dPitchMm = 3.0;           // 20261108 ZJH 合成板的格距（认板型不改它）
    return spec;
}
// 20261108 ZJH DM 码棋盘格合成图（同场景 calibboards2：16 × 12、格距 2.5、AlignSim 口径；1280×960、12 mm、4.8 µm）
HImage dmImage() {
    SynthCamera cam;   // 20261108 ZJH 相机
    cam.dFocusM = 0.012; cam.dKappa = -1500.0; cam.dSx = cam.dSy = 4.8e-6; cam.dCx = 645.0; cam.dCy = 478.0; cam.nWidth = 1280; cam.nHeight = 960;
    SynthPose pose;    // 20261108 ZJH 位姿
    pose.dTz = 0.11; pose.dAlpha = 6.0; pose.dBeta = -4.0; pose.dGamma = 3.0;
    SynthScene scene;  // 20261108 ZJH 轻噪声
    scene.dNoiseSigma = 1.0;
    return renderSynthDmBoard(SynthDmBoard(), cam, pose, scene, nullptr);
}
// 20261108 ZJH 一张无码规则板的合成图（检测相机、近正对、轻噪声）
HImage gridImage(const CalibGridBoardSpec& spec, const SynthPose& pose = frontPose()) {
    SynthScene scene;           // 20261108 ZJH 轻噪声 + 屏幕边框（现场拍屏的样子）
    scene.dNoiseSigma = 1.0;
    scene.bScreenFrame = true;
    return renderSynthBoard(spec, detCamera(), pose, scene, nullptr);
}
}   // namespace

TEST_CASE("T3 认板型 数行列: 圆点方格网 / 交错 / 棋盘格各数出 AlignSim 口径的列 × 行；Halcon 风格板量出定向三角，转 90° 时按三角的板口径、对称板按图像方向") {
    // 20261108 ZJH 对称圆点 10 × 7：方格网、没三角
    CalibGridSurvey s = CalibGridBoardDetector::surveyCircles(gridImage(boardOf(CalibGridBoardType::CircleSymmetric)));
    CHECK(s.bShape);
    CHECK(s.eType == CalibGridBoardType::CircleSymmetric);
    CHECK((s.nCols == 10 && s.nRows == 7));
    CHECK_FALSE(s.bTriangle);
    CHECK_FALSE(s.bInvert);
    // 20261108 ZJH Halcon 风格 10 × 7：方格网 + 三角（板口径 10 × 7）
    s = CalibGridBoardDetector::surveyCircles(gridImage(hcBoard()));
    CHECK(s.bShape);
    CHECK((s.bTriangle && s.nTriCols == 10 && s.nTriRows == 7));
    CHECK((s.nCols == 10 && s.nRows == 7));
    // 20261108 ZJH 非对称 10 × 7：交错
    s = CalibGridBoardDetector::surveyCircles(gridImage(boardOf(CalibGridBoardType::CircleAsymmetric)));
    CHECK(s.bShape);
    CHECK(s.eType == CalibGridBoardType::CircleAsymmetric);
    CHECK((s.nCols == 10 && s.nRows == 7));
    // 20261108 ZJH 棋盘格 10 × 7（内角点 9 × 6）：鞍点那条数出方格数
    s = CalibGridBoardDetector::surveyChess(gridImage(boardOf(CalibGridBoardType::Chessboard)));
    CHECK(s.bShape);
    CHECK((s.nCols == 10 && s.nRows == 7));
    CHECK_FALSE(s.bInvert);
    // 20261108 ZJH 反色对称圆点：白点黑底 → 反色
    CalibGridBoardSpec inv = boardOf(CalibGridBoardType::CircleSymmetric);
    inv.bInvert = true;
    s = CalibGridBoardDetector::surveyCircles(gridImage(inv));
    CHECK((s.bShape && s.bInvert && s.nCols == 10 && s.nRows == 7));
    // 20261108 ZJH 板在图上转约 90°：对称圆点按图像方向数（行 = 更接近水平的那条格线）→ 7 × 10；Halcon 风格按三角定的板口径仍是 10 × 7
    SynthPose rot90 = frontPose();
    rot90.dGamma = 93.0;
    CalibGridBoardSpec small = boardOf(CalibGridBoardType::CircleSymmetric);   // 20261108 ZJH 转 90° 后竖着放得下：格距缩到 2 mm
    small.dPitchMm = 2.0;
    s = CalibGridBoardDetector::surveyCircles(gridImage(small, rot90));
    CHECK((s.bShape && s.nCols == 7 && s.nRows == 10));
    CalibGridBoardSpec smallHc = hcBoard();
    smallHc.dPitchMm = 2.0;
    s = CalibGridBoardDetector::surveyCircles(gridImage(smallHc, rot90));
    CHECK((s.bShape && s.bTriangle && s.nTriCols == 10 && s.nTriRows == 7));
    CHECK((s.nCols == 7 && s.nRows == 10));
    // 20261108 ZJH 空白图：什么都没有
    const HImage hoBlank = gridImage(boardOf(CalibGridBoardType::CircleSymmetric)).ScaleImage(0.0, 128.0);
    CHECK_FALSE(CalibGridBoardDetector::surveyCircles(hoBlank).bShape);
    CHECK_FALSE(CalibGridBoardDetector::surveyChess(hoBlank).bShape);
}

TEST_CASE("T3 认板型: 五种板各一张、当前板型故意选错 → 认出的板型与列行数对，找那一次的结果带过来；DM 码棋盘格 AlignSim 口径的 P 填成格距") {
    const CalibCameraSetup setup = hcSetup();   // 20261108 ZJH 镜头起始参数（Halcon 风格板 find_calib_object 用）
    struct Case { const char* szName; HImage ho; CalibBoardType eCurrent; CalibBoardType eExpect; int nCols; int nRows; int nPoints; };
    const Case arr[] = {
        {"棋盘格（当前官方板）", gridImage(boardOf(CalibGridBoardType::Chessboard)), CalibBoardType::HalconPlate, CalibBoardType::Chessboard, 10, 7, 54},
        {"对称圆点（当前棋盘格）", gridImage(boardOf(CalibGridBoardType::CircleSymmetric)), CalibBoardType::Chessboard, CalibBoardType::CircleSymmetric, 10, 7, 70},
        {"非对称圆点（当前对称圆点）", gridImage(boardOf(CalibGridBoardType::CircleAsymmetric)), CalibBoardType::CircleSymmetric, CalibBoardType::CircleAsymmetric, 10, 7, 70},
        {"Halcon 风格（当前官方板）", gridImage(hcBoard()), CalibBoardType::HalconPlate, CalibBoardType::HalconCircle, 10, 7, 70},
        {"Halcon 风格（当前棋盘格）", gridImage(hcBoard()), CalibBoardType::Chessboard, CalibBoardType::HalconCircle, 10, 7, 70},
    };
    for (const Case& c : arr) {
        const CalibBoardRecognition rec = CalibSolver::recognizeBoard(c.ho, c.eCurrent, recogBase(), 1.0, setup);
        INFO(std::string(c.szName), "：", rec.find.strError.toStdString(), " | ", rec.find.strNote.toStdString());   // 20261108 ZJH const char* 包成 string
        REQUIRE(rec.bOk);
        CHECK(rec.eType == c.eExpect);
        CHECK(rec.grid.eType == calibGridTypeOf(c.eExpect));
        CHECK(rec.grid.nCols == c.nCols);
        CHECK(rec.grid.nRows == c.nRows);
        CHECK(rec.grid.dPitchMm == 3.0);           // 20261108 ZJH 格距沿用（图上量不出）
        CHECK(rec.find.bOk);
        CHECK(rec.find.vecPoints.size() == c.nPoints);
    }
    // 20261108 ZJH DM 码棋盘格（当前棋盘格、格距 1）：码解得出就是它；码里 P2.5 判成格坐标口径 → 格距填成 2.5，找那一次按 2.5 找（补「格坐标」那句）
    const CalibBoardRecognition rDm = CalibSolver::recognizeBoard(dmImage(), CalibBoardType::Chessboard, recogBase(), 1.0, setup);
    INFO("DM：", rDm.find.strError.toStdString(), " | ", rDm.find.strNote.toStdString());
    REQUIRE(rDm.bOk);
    CHECK(rDm.eType == CalibBoardType::DmChessboard);
    CHECK(rDm.dCodedPitchMm == doctest::Approx(2.5));
    CHECK(rDm.find.vecPoints.size() >= 90);
    CHECK(rDm.find.strNote.contains(QStringLiteral("格坐标")));
    CHECK(calibBoardTypeName(rDm.eType) == QStringLiteral("DM 码棋盘格"));
    // 20261108 ZJH 现场真板口径的 DM 码（X,Y 写成毫米、P2 = 码跨 2 格）：P 不当格距；格距 1 填错被自检拦下时按量出来的 2.5 填
    {
        SynthCamera cam;   // 20261108 ZJH 同 dmImage
        cam.dFocusM = 0.012; cam.dKappa = -1500.0; cam.dSx = cam.dSy = 4.8e-6; cam.dCx = 645.0; cam.dCy = 478.0; cam.nWidth = 1280; cam.nHeight = 960;
        SynthPose pose;
        pose.dTz = 0.11; pose.dAlpha = 6.0; pose.dBeta = -4.0; pose.dGamma = 3.0;
        SynthScene scene;
        scene.dNoiseSigma = 1.0;
        SynthDmBoard mm;      // 20261108 ZJH 16 × 12、格距 2.5、码写毫米
        mm.bCodeInMm = true;
        const CalibBoardRecognition rMm = CalibSolver::recognizeBoard(renderSynthDmBoard(mm, cam, pose, scene, nullptr), CalibBoardType::Chessboard, recogBase(), 1.0, setup);
        INFO("DM 毫米口径：", rMm.find.strError.toStdString(), " | ", rMm.find.strNote.toStdString());
        REQUIRE(rMm.bOk);
        CHECK(rMm.eType == CalibBoardType::DmChessboard);
        CHECK(rMm.dCodedPitchMm == doctest::Approx(2.5).epsilon(0.02));   // 20261108 ZJH 量出来的格距（不是码里的 P2）
    }
    // 20261108 ZJH Halcon 风格板在图上转约 90°：列行按三角定的板口径（gen_caltab 的 10 × 7），不按图像方向（7 × 10）
    {
        CalibGridBoardSpec smallHc = hcBoard();
        smallHc.dPitchMm = 2.0;
        SynthPose rot90 = frontPose();
        rot90.dGamma = 93.0;
        CalibGridBoardSpec base = recogBase();
        base.dPitchMm = 2.0;
        const CalibBoardRecognition rRot = CalibSolver::recognizeBoard(gridImage(smallHc, rot90), CalibBoardType::HalconPlate, base, 1.0, setup);
        INFO("Halcon 风格转 90°：", rRot.find.strError.toStdString());
        REQUIRE(rRot.bOk);
        CHECK(rRot.eType == CalibBoardType::HalconCircle);
        CHECK((rRot.grid.nCols == 10 && rRot.grid.nRows == 7));
    }
}

TEST_CASE("T3 认板型 优先序: Halcon 风格板上对称圆点也找得到 70 点，仍认成 Halcon 风格；先轮到当前板型就停；空白图认不出；行列不是 10×7 的板也数对") {
    const CalibCameraSetup setup = hcSetup();
    const HImage hoHc = gridImage(hcBoard());
    // 20261108 ZJH 前提：对称圆点检测器在 Halcon 风格板上也找得到 70 点（两种都「找得到」才需要优先序）
    REQUIRE(CalibSolver::findGridBoardOne(recogBase(), hoHc, setup).bOk);
    // 20261108 ZJH 当前对称圆点：Halcon 风格排在对称圆点前（带方向），认成 Halcon 风格
    CalibBoardRecognition rec = CalibSolver::recognizeBoard(hoHc, CalibBoardType::CircleSymmetric, recogBase(), 1.0, setup);
    CHECK((rec.bOk && rec.eType == CalibBoardType::HalconCircle));
    // 20261108 ZJH 当前就是 Halcon 风格（行列数填错才没找到）：不推荐降成对称圆点
    rec = CalibSolver::recognizeBoard(hoHc, CalibBoardType::HalconCircle, recogBase(), 1.0, setup);
    CHECK_FALSE(rec.bOk);
    CHECK(rec.bLooksLikeCurrent);
    // 20261108 ZJH 对称圆点板、当前对称圆点：同样停（不认成别的）
    rec = CalibSolver::recognizeBoard(gridImage(boardOf(CalibGridBoardType::CircleSymmetric)), CalibBoardType::CircleSymmetric, recogBase(), 1.0, setup);
    CHECK((!rec.bOk && rec.bLooksLikeCurrent));
    // 20261108 ZJH 对称圆点板、当前 Halcon 风格（没有三角）：认成对称圆点
    rec = CalibSolver::recognizeBoard(gridImage(boardOf(CalibGridBoardType::CircleSymmetric)), CalibBoardType::HalconCircle, recogBase(), 1.0, setup);
    CHECK((rec.bOk && rec.eType == CalibBoardType::CircleSymmetric));
    // 20261108 ZJH 空白图：几种当前板型都认不出
    const HImage hoBlank = hoHc.ScaleImage(0.0, 128.0);
    for (CalibBoardType e : {CalibBoardType::HalconPlate, CalibBoardType::Chessboard, CalibBoardType::CircleSymmetric}) {
        rec = CalibSolver::recognizeBoard(hoBlank, e, recogBase(), 1.0, setup);
        CHECK_FALSE(rec.bOk);
        CHECK_FALSE(rec.bLooksLikeCurrent);
    }
    // 20261108 ZJH 行列不是缺省 10 × 7：8 × 5 的四种无码规则板各数对（当前官方板）
    for (CalibGridBoardType e : {CalibGridBoardType::CircleSymmetric, CalibGridBoardType::HalconCircle, CalibGridBoardType::CircleAsymmetric, CalibGridBoardType::Chessboard}) {
        CalibGridBoardSpec spec = boardOf(e);   // 20261108 ZJH 8 × 5
        spec.eType = e;
        spec.nCols = 8;
        spec.nRows = 5;
        rec = CalibSolver::recognizeBoard(gridImage(spec), CalibBoardType::HalconPlate, recogBase(), 1.0, setup);
        INFO("8×5 ", calibGridBoardTypeName(e).toStdString(), "：", rec.find.strError.toStdString());
        REQUIRE(rec.bOk);
        CHECK(rec.eType == calibBoardTypeOf(e));
        CHECK(rec.grid.nCols == 8);
        CHECK(rec.grid.nRows == 5);
    }
    // 20261108 ZJH 反色对称圆点（当前棋盘格）：反色一起判出来、按反色找到
    CalibGridBoardSpec inv = boardOf(CalibGridBoardType::CircleSymmetric);
    inv.bInvert = true;
    rec = CalibSolver::recognizeBoard(gridImage(inv), CalibBoardType::Chessboard, recogBase(), 1.0, setup);
    CHECK((rec.bOk && rec.eType == CalibBoardType::CircleSymmetric && rec.grid.bInvert && rec.find.vecPoints.size() == 70));
}

// ============================================================================
// 20261109 ZJH T4（用户 11-09 07:06「倾斜后都找不到」）：AlignSim 没全屏、板倾斜后一角压在任务栏下 / 出了屏幕，只看得见 96–97 / 98 个圆。
// ① 定向三角不许被屏幕黑边框冒充（原点圆只沿行向、只沿列向往外 0.6 格那两处要像板底色）；
// ② 提示先说网格那条路的原因（板没拍全 / 行列数 / 三角看不出），HALCON 那句放后面括号里；
// ③ Halcon 风格圆点板只看得见一部分时，定向三角唯一定出编号就只用看得见的点（缺的格位要么出了图、要么那儿不是空白板面）
// ============================================================================
namespace {
// 20261109 ZJH 用户那块板：Halcon 风格 14 × 7、圆心距 3 mm（检测相机上约 30 px 一格）
CalibGridBoardSpec hc14() {
    CalibGridBoardSpec spec = hcBoard();   // 20261109 ZJH 底子同 AlignSim 缺省 Halcon 风格板
    spec.nCols = 14;                       // 20261109 ZJH 14 列
    return spec;                           // 20261109 ZJH 交回
}
// 20261109 ZJH 斜放（同用户斜拍显示器：两轴都倾、略转）
SynthPose slantPose() { SynthPose p; p.dTz = 0.17; p.dAlpha = 20.0; p.dBeta = -18.0; p.dGamma = 4.0; return p; }
// 20261109 ZJH 第 k 个圆处的局部圆心距（px）：到同行 / 同列相邻圆心距离的最小值
double localPitchPx(const QVector<QPointF>& vecTruth, int k, int nCols) {
    double d = 1e300;                                          // 20261109 ZJH 交回值（最小距离）
    const int i = k % nCols, j = k / nCols;                    // 20261109 ZJH 列号、行号
    const int nRows = static_cast<int>(vecTruth.size()) / nCols;   // 20261109 ZJH 行数
    auto fn = [&](int ii, int jj) {                            // 20261109 ZJH 与 (ii, jj) 的距离（越界不算）
        if (ii < 0 || jj < 0 || ii >= nCols || jj >= nRows) return;
        const QPointF& q = vecTruth[jj * nCols + ii];
        d = std::min(d, std::hypot(q.x() - vecTruth[k].x(), q.y() - vecTruth[k].y()));
    };
    fn(i - 1, j); fn(i + 1, j); fn(i, j - 1); fn(i, j + 1);    // 20261109 ZJH 四邻
    return d;   // 20261109 ZJH 交回
}
// 20261109 ZJH 一块深色矩形只盖住 vecHide 这几个圆、不碰别的圆（每个圆按圆心 ± 0.3 格的方框算；直径比 0.5 的圆半径 0.25 格）
bool rectHidesOnly(const QRectF& rc, const QVector<QPointF>& vecTruth, const QVector<int>& vecHide, double dPitch) {
    for (int k = 0; k < vecTruth.size(); ++k) {   // 20261109 ZJH 逐个圆
        const QRectF box(vecTruth[k].x() - 0.3 * dPitch, vecTruth[k].y() - 0.3 * dPitch, 0.6 * dPitch, 0.6 * dPitch);   // 20261109 ZJH 圆的方框
        const bool bHide = vecHide.contains(k);         // 20261109 ZJH 要盖的
        if (bHide && !rc.contains(box)) return false;   // 20261109 ZJH 要盖的没整个盖住
        if (!bHide && rc.intersects(box)) return false; // 20261109 ZJH 不该盖的被碰到
    }
    return true;   // 20261109 ZJH 只盖住了要盖的
}
// 20261109 ZJH 部分检测结果按板格逐点对真值（真值第 j·列数 + i 个）：交回最大像素误差；格坐标越界、重号、物理坐标不是格坐标 × 格距都交回 1e9
double partialMaxErr(const CalibBoardDetection& det, const QVector<QPointF>& vecTruth, const CalibGridBoardSpec& spec) {
    double dMax = 0.0;                                 // 20261109 ZJH 最大误差
    QVector<bool> vecSeen(vecTruth.size(), false);     // 20261109 ZJH 格位出现过没有
    for (const CalibBoardCorner& c : det.vecCorners) { // 20261109 ZJH 逐个看得见的点
        if (c.nCellX < 0 || c.nCellY < 0 || c.nCellX >= spec.nCols || c.nCellY >= spec.nRows) return 1e9;   // 20261109 ZJH 编号越界
        const int k = c.nCellY * spec.nCols + c.nCellX;   // 20261109 ZJH 真值下标
        if (vecSeen[k]) return 1e9;                       // 20261109 ZJH 重号
        vecSeen[k] = true;
        if (std::fabs(c.dXMm - c.nCellX * spec.dPitchMm) > 1e-9 || std::fabs(c.dYMm - c.nCellY * spec.dPitchMm) > 1e-9) return 1e9;   // 20261109 ZJH 物理坐标不对
        dMax = std::max(dMax, std::hypot(c.dCol - vecTruth[k].x(), c.dRow - vecTruth[k].y()));   // 20261109 ZJH 像素误差
    }
    return dMax;   // 20261109 ZJH 交回
}
// 20261109 ZJH 14 × 7 斜放、右下角两个圆 (12, 6)、(13, 6) 连同到图右下角的一整块涂深（像压在任务栏下）
SynthScene coverBottomRight(const QVector<QPointF>& vecTruth, const SynthCamera& cam) {
    SynthScene scene;                                       // 20261109 ZJH 场景
    scene.dNoiseSigma = 1.0;                                // 20261109 ZJH 轻噪声
    const double dP = localPitchPx(vecTruth, 97, 14);       // 20261109 ZJH 那一角的圆心距
    const QRectF rc(QPointF(std::min(vecTruth[96].x(), vecTruth[97].x()) - 0.4 * dP, std::min(vecTruth[96].y(), vecTruth[97].y()) - 0.4 * dP),
                    QPointF(cam.nWidth, cam.nHeight));      // 20261109 ZJH 一直盖到图的右下角
    REQUIRE(rectHidesOnly(rc, vecTruth, {96, 97}, dP));     // 20261109 ZJH 场景本身对：只盖住这两个
    scene.vecDarkBlocks = {rc};                             // 20261109 ZJH 深色块
    return scene;                                           // 20261109 ZJH 交回
}
// 20261109 ZJH 同上，盖住的是左上定向三角那一角（原点圆 + 三角 + 外框角，到图的左上角）
SynthScene coverTopLeft(const QVector<QPointF>& vecTruth) {
    SynthScene scene;                                       // 20261109 ZJH 场景
    scene.dNoiseSigma = 1.0;                                // 20261109 ZJH 轻噪声
    const double dP = localPitchPx(vecTruth, 0, 14);        // 20261109 ZJH 那一角的圆心距
    const QRectF rc(QPointF(0.0, 0.0), QPointF(vecTruth[0].x() + 0.4 * dP, vecTruth[0].y() + 0.4 * dP));   // 20261109 ZJH 从图左上角盖到原点圆外 0.4 格
    REQUIRE(rectHidesOnly(rc, vecTruth, {0}, dP));          // 20261109 ZJH 只盖住原点那个圆
    scene.vecDarkBlocks = {rc};                             // 20261109 ZJH 深色块
    return scene;                                           // 20261109 ZJH 交回
}
}   // namespace

// 20261109 ZJH 部分找到：编号与真值逐点相等（门槛同透视 kMaxErrTilt），缺的格位按看得见的点推算、与真值差 < 1 px；单张找板带「部分」与缺位（图内）
TEST_CASE("T4 部分板: 14×7 斜放、右下角两个圆被深色块盖住（任务栏）→ 用看得见的 96 个，编号与真值逐点相等，缺的格位推算 < 1 px") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = hc14();
    const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, slantPose());
    REQUIRE(vecTruth.size() == 98);
    const HImage ho = renderSynthBoard(spec, cam, slantPose(), coverBottomRight(vecTruth, cam), nullptr);
    const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
    INFO(det.strError.toStdString(), " | ", det.strNote.toStdString());
    REQUIRE(det.bOk);
    CHECK(det.bPartial);
    CHECK(det.nMissing == 2);
    CHECK(det.vecCorners.size() == 96);
    const double dErr = partialMaxErr(det, vecTruth, spec);
    INFO("最大 ", dErr, " px");
    CHECK(dErr < kMaxErrTilt);
    REQUIRE(det.vecMissing.size() == 2);
    for (const CalibBoardCorner& m : det.vecMissing) {   // 20261109 ZJH 缺的就是被盖住的那两个，推算位置贴着真值
        const int k = m.nCellY * spec.nCols + m.nCellX;
        CHECK((k == 96 || k == 97));
        if (k == 96 || k == 97) CHECK(std::hypot(m.dCol - vecTruth[k].x(), m.dRow - vecTruth[k].y()) < 1.0);
    }
    CHECK(det.strNote.startsWith(QStringLiteral("板没拍全：用看得见的 96 / 98 个圆点")));
    CHECK(det.vecCluster.isEmpty());
    // 20261109 ZJH 单张找板（先 find_calib_object、找不到退到网格）：部分找到，缺的两个都在图内（向导画红叉）
    const CalibBoardFindResult r = CalibSolver::findGridBoardOne(spec, ho, hcSetup());
    INFO(r.strError.toStdString(), " | ", r.strNote.toStdString());
    REQUIRE(r.bOk);
    CHECK(r.bPartial);
    CHECK(r.nMissing == 2);
    CHECK(r.vecPoints.size() == 96);
    CHECK(r.vecMissing.size() == 2);
    CHECK(r.strNote.startsWith(QStringLiteral("板没拍全：用看得见的 96 / 98 个圆点")));
}

// 20261109 ZJH 挨着缺位的圆被浅色的东西切掉一块（真图 calib_024 的 (1, 6)、calib_025 的 (12, 0)：任务栏浅色图标、屏幕上沿外的标题栏）：
// 切剩的仍凸、像椭圆，分割认得出，重心却偏——不用它（算缺位、图上画叉），其余编号照旧与真值逐点相等
TEST_CASE("T4 部分板: 挨着缺位的圆被浅色东西切掉一块（重心偏）→ 不用它、算缺位；其余与真值逐点相等") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = hc14();
    const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, slantPose());
    SynthScene scene = coverBottomRight(vecTruth, cam);   // 20261109 ZJH (12, 6)、(13, 6) 盖深
    const double dP = localPitchPx(vecTruth, 95, 14);     // 20261109 ZJH (11, 6) 处的圆心距
    // 20261109 ZJH 浅色条（板底色）盖住 (11, 6) 圆心往下 0.05 格以下那截、右边接上深色块：切剩的上半截单独成斑
    const QRectF rcBright(QPointF(vecTruth[95].x() - 0.45 * dP, vecTruth[95].y() + 0.05 * dP), QPointF(scene.vecDarkBlocks[0].left() + 1.0, vecTruth[95].y() + 0.45 * dP));
    for (int k = 0; k < vecTruth.size(); ++k) {   // 20261109 ZJH 场景对：浅色条只碰 (11, 6)
        if (k == 95 || k == 96 || k == 97) continue;
        REQUIRE_FALSE(rcBright.intersects(QRectF(vecTruth[k].x() - 0.3 * dP, vecTruth[k].y() - 0.3 * dP, 0.6 * dP, 0.6 * dP)));
    }
    scene.vecBrightBlocks = {rcBright};
    const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, slantPose(), scene, nullptr), spec);
    INFO(det.strError.toStdString(), " | ", det.strNote.toStdString());
    REQUIRE(det.bOk);
    CHECK(det.bPartial);
    const double dErr = partialMaxErr(det, vecTruth, spec);
    INFO("最大 ", dErr, " px");
    CHECK(dErr < kMaxErrTilt);   // 20261109 ZJH 切掉一块的那个没混进来（混进来偏约 2 px）
    CHECK(det.vecCorners.size() == 95);
    CHECK(det.nMissing == 3);
    bool bCutIsMissing = false;   // 20261109 ZJH (11, 6) 算缺位
    for (const CalibBoardCorner& m : det.vecMissing) if (m.nCellX == 11 && m.nCellY == 6) bCutIsMissing = true;
    CHECK(bCutIsMissing);
}

TEST_CASE("T4 部分板: 板的一角出了图像边界（平移）→ 部分找到，出了图的格位推算照样贴真值；定向三角那一角被盖住 → 不收、第一句说三角") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = hc14();
    // 20261109 ZJH ① 往右挪：右下角 (13, 6) 的圆心挪到图右边外 0.3 格（斜放时一阶折算不准，按投影迭代几次）
    {
        SynthPose pose = slantPose();
        double dP = 0.0;   // 20261109 ZJH 那一角的圆心距（px）
        for (int nIter = 0; nIter < 5; ++nIter) {   // 20261109 ZJH 像素差折回板平移，迭代收敛
            const QVector<QPointF> vecBase = synthTruthPoints(spec, cam, pose);
            dP = localPitchPx(vecBase, 97, 14);
            pose.dTx += (cam.nWidth - 1 + 0.3 * dP - vecBase[97].x()) * cam.dSx * pose.dTz / cam.dFocusM;   // 20261109 ZJH 列方向
        }
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, pose);
        REQUIRE(vecTruth[97].x() > cam.nWidth - 1);                                           // 20261109 ZJH 场景对：那一角真出了图
        REQUIRE((vecTruth[0].x() > 2.0 * dP && vecTruth[0].y() > 2.0 * dP));                  // 20261109 ZJH 三角那一角在图里
        SynthScene scene;
        scene.dNoiseSigma = 1.0;
        const HImage ho = renderSynthBoard(spec, cam, pose, scene, nullptr);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        INFO(det.strError.toStdString(), " | ", det.strNote.toStdString());
        REQUIRE(det.bOk);
        CHECK(det.bPartial);
        CHECK(det.vecCorners.size() >= 49);
        CHECK(det.vecCorners.size() < 98);
        CHECK(det.nMissing == 98 - det.vecCorners.size());
        CHECK(partialMaxErr(det, vecTruth, spec) < kMaxErrTilt);
        CHECK(det.vecMissing.size() == det.nMissing);
        int nOut = 0;   // 20261109 ZJH 缺的格位里圆心真出了图的个数
        for (const CalibBoardCorner& m : det.vecMissing) {   // 20261109 ZJH 缺的都是贴着 / 出了图边的，推算贴真值
            const int k = m.nCellY * spec.nCols + m.nCellX;
            REQUIRE((k >= 0 && k < 98));
            const double dPk = localPitchPx(vecTruth, k, 14);
            CHECK((vecTruth[k].x() > cam.nWidth - 1 - 0.5 * dPk || vecTruth[k].y() > cam.nHeight - 1 - 0.5 * dPk));
            CHECK(std::hypot(m.dCol - vecTruth[k].x(), m.dRow - vecTruth[k].y()) < 1.0);
            if (vecTruth[k].x() > cam.nWidth - 1 || vecTruth[k].y() > cam.nHeight - 1) ++nOut;
        }
        CHECK(nOut >= 1);
        // 20261109 ZJH 单张找板只交回落在图内的缺位
        const CalibBoardFindResult r = CalibSolver::findGridBoardOne(spec, ho, hcSetup());
        REQUIRE_MESSAGE(r.bOk, r.strError.toStdString());
        CHECK(r.bPartial);
        CHECK(r.vecMissing.size() == r.nMissing - nOut);
        for (const QPointF& p : r.vecMissing) CHECK((p.x() >= 0.0 && p.y() >= 0.0 && p.x() <= cam.nWidth - 1 && p.y() <= cam.nHeight - 1));
    }
    // 20261109 ZJH ② 左上定向三角那一角被盖住：编号定不了，不收；第一句说板没拍全、三角那一角看不见
    {
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, slantPose());
        const HImage ho = renderSynthBoard(spec, cam, slantPose(), coverTopLeft(vecTruth), nullptr);
        const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
        INFO(det.strError.toStdString());
        CHECK_FALSE(det.bOk);
        CHECK(det.vecCorners.isEmpty());
        CHECK(det.strError.startsWith(QStringLiteral("板没拍全")));
        CHECK(det.strError.contains(QStringLiteral("定向三角")));
        CHECK(det.strError.contains(QStringLiteral("找到 97 个")));
        CHECK(det.vecCluster.size() == 97);   // 20261109 ZJH 没找到时带回最大那片格（向导用警示色画）
        const CalibBoardFindResult r = CalibSolver::findGridBoardOne(spec, ho, hcSetup());
        INFO(r.strError.toStdString());
        CHECK_FALSE(r.bOk);
        CHECK(r.vecPoints.isEmpty());
        CHECK(r.vecCluster.size() == 97);
        CHECK(r.strError.startsWith(QStringLiteral("板没拍全")));   // 20261109 ZJH 网格那条路的原因在前
        CHECK(r.strError.indexOf(QStringLiteral("find_calib_object")) > r.strError.indexOf(QStringLiteral("定向三角")));   // 20261109 ZJH HALCON 那句在后
    }
}

// 20261109 ZJH 部分收下的另两条：跨不到 3 行不收（10 × 3 板盖掉最下一行，剩 20 / 30 个、只有 2 行）；
// 两个角都像三角（底边中间缺一个、右下角外放一块假三角）时不猜编号
TEST_CASE("T4 部分板: 只剩 2 行（跨不到 3 行 3 列）不收；两个角都像三角分不清不收") {
    const SynthCamera cam = detCamera();
    // 20261109 ZJH ① 10 × 3 Halcon 风格板，最下一行连同到图底整块盖深：看得见 20 个（≥ 一半），只跨 2 行
    {
        CalibGridBoardSpec spec = hcBoard();
        spec.nRows = 3;
        SynthPose pose;    // 20261109 ZJH 正对不转（行水平，深色块的上沿好贴着最下一行放）
        pose.dTz = 0.16;
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, pose);
        const double dP = localPitchPx(vecTruth, 20, 10);   // 20261109 ZJH 最下一行的圆心距
        double dTop = 1e300;                                // 20261109 ZJH 最下一行最靠上的圆心
        for (int i = 0; i < 10; ++i) dTop = std::min(dTop, vecTruth[20 + i].y());
        const QRectF rc(QPointF(0.0, dTop - 0.4 * dP), QPointF(cam.nWidth, cam.nHeight));   // 20261109 ZJH 盖到图底
        REQUIRE(rectHidesOnly(rc, vecTruth, {20, 21, 22, 23, 24, 25, 26, 27, 28, 29}, dP));
        SynthScene scene;
        scene.dNoiseSigma = 1.0;
        scene.vecDarkBlocks = {rc};
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, scene, nullptr), spec);
        INFO(det.strError.toStdString());
        CHECK_FALSE(det.bOk);
        CHECK(det.strError.startsWith(QStringLiteral("板没拍全")));
        CHECK(det.strError.contains(QStringLiteral("找到 20 个")));
    }
    // 20261109 ZJH ② 14 × 7 底边中间 (6, 6) 盖住（两个角都看得见），右下角 (13, 6) 外侧三角位置放一块深色：两个朝向都像三角、分不清——不猜
    {
        const CalibGridBoardSpec spec = hc14();
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, slantPose());
        const double dP = localPitchPx(vecTruth, 90, 14);   // 20261109 ZJH (6, 6) 处的圆心距
        const QRectF rcHide(QPointF(vecTruth[90].x() - 0.4 * dP, vecTruth[90].y() - 0.4 * dP), QPointF(vecTruth[90].x() + 0.4 * dP, cam.nHeight));   // 20261109 ZJH 往下盖到图底
        REQUIRE(rectHidesOnly(rcHide, vecTruth, {90}, dP));
        const QPointF ptFake = vecTruth[97] + (vecTruth[97] - vecTruth[96]) * 0.7 + (vecTruth[97] - vecTruth[83]) * 0.7;   // 20261109 ZJH 右下角的「三角」位置
        const double dPf = localPitchPx(vecTruth, 97, 14);
        SynthScene scene;
        scene.dNoiseSigma = 1.0;
        scene.vecDarkBlocks = {rcHide, QRectF(ptFake.x() - 0.15 * dPf, ptFake.y() - 0.15 * dPf, 0.3 * dPf, 0.3 * dPf)};
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, slantPose(), scene, nullptr), spec);
        INFO(det.strError.toStdString(), " | ", det.strNote.toStdString());
        CHECK_FALSE(det.bOk);
        CHECK(det.strError.contains(QStringLiteral("定向三角")));
        // 20261109 ZJH 不放假三角：同一张照样部分收下（证明上面不收是因为分不清）
        SynthScene plain = scene;
        plain.vecDarkBlocks = {rcHide};
        const CalibBoardDetection detOk = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, slantPose(), plain, nullptr), spec);
        REQUIRE_MESSAGE(detOk.bOk, detOk.strError.toStdString());
        CHECK(detOk.bPartial);
        CHECK(partialMaxErr(detOk, vecTruth, spec) < kMaxErrTilt);
    }
}

// 20261109 ZJH 部分收下的门槛：看得见的不到一半不收（10 × 7 盖掉下面 4 行、剩 30 / 70）
TEST_CASE("T4 部分板: 看得见的不到一半（30 / 70）不收") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = hcBoard();
    SynthPose pose;    // 20261109 ZJH 正对不转（行水平，深色块的上沿好贴着第 3 行放）
    pose.dTz = 0.16;
    const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, pose);
    const double dP = localPitchPx(vecTruth, 30, 10);   // 20261109 ZJH 第 3 行的圆心距
    double dTop = 1e300;                                // 20261109 ZJH 第 3 行最靠上的圆心
    for (int i = 0; i < 10; ++i) dTop = std::min(dTop, vecTruth[30 + i].y());
    const QRectF rc(QPointF(0.0, dTop - 0.4 * dP), QPointF(cam.nWidth, cam.nHeight));   // 20261109 ZJH 第 3–6 行盖到图底
    QVector<int> vecHide;   // 20261109 ZJH 要盖的 40 个
    for (int k = 30; k < 70; ++k) vecHide << k;
    REQUIRE(rectHidesOnly(rc, vecTruth, vecHide, dP));
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    scene.vecDarkBlocks = {rc};
    const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, scene, nullptr), spec);
    INFO(det.strError.toStdString(), " | ", det.strNote.toStdString());
    CHECK_FALSE(det.bOk);
    CHECK(det.vecCorners.isEmpty());
    CHECK(det.strError.contains(QStringLiteral("找到 30 个")));
}

// 20261109 ZJH 编号不出镜像、不出转错：板在图上转 4 个方向（生长用的格向量左手 / 右手都会碰到），各盖住三角对角那个圆 (9, 6)，部分编号与真值逐点相等
TEST_CASE("T4 部分板: 板在图上转 0° / 90° / 180° / 270°，盖住一个角上的圆 → 部分编号照样与真值逐点相等（手性纠正）") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = hcBoard();
    for (double dGamma : {4.0, 94.0, 184.0, 274.0}) {   // 20261109 ZJH 四个方向
        SynthPose pose = frontPose();
        pose.dGamma = dGamma;
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, pose);
        const double dP = localPitchPx(vecTruth, 69, 10);   // 20261109 ZJH (9, 6) 处的圆心距
        const QRectF rc(vecTruth[69].x() - 0.4 * dP, vecTruth[69].y() - 0.4 * dP, 0.8 * dP, 0.8 * dP);   // 20261109 ZJH 只盖住 (9, 6) 的一块深色
        REQUIRE(rectHidesOnly(rc, vecTruth, {69}, dP));
        SynthScene scene;
        scene.dNoiseSigma = 1.0;
        scene.vecDarkBlocks = {rc};
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, scene, nullptr), spec);
        INFO("γ=", dGamma, "：", det.strError.toStdString(), " | ", det.strNote.toStdString());
        REQUIRE(det.bOk);
        CHECK(det.bPartial);
        CHECK(det.vecCorners.size() == 69);
        CHECK(partialMaxErr(det, vecTruth, spec) < kMaxErrFront);
    }
}

// 20261109 ZJH 缺位按局部射影推（不是整块一个射影）：强桶形畸变（图角约 5%）下整块一个射影在板角偏好几个像素，局部的仍 < 1 px；
// 畸变下挑偏离的也不误伤（看得见的 96 个一个不少）
TEST_CASE("T4 部分板: 强桶形畸变下缺位推算仍 < 1 px，挑偏离不误伤好圆") {
    SynthCamera cam = detCamera();
    cam.dKappa = -20000.0;   // 20261109 ZJH 强桶形
    const CalibGridBoardSpec spec = hc14();
    SynthPose pose = slantPose();
    pose.dTz = 0.12;         // 20261109 ZJH 板占满画面大半（畸变在板角上才明显）
    pose.dAlpha = 10.0;
    pose.dBeta = -8.0;
    const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, pose);
    const HImage ho = renderSynthBoard(spec, cam, pose, coverBottomRight(vecTruth, cam), nullptr);
    const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, spec);
    INFO(det.strError.toStdString(), " | ", det.strNote.toStdString());
    REQUIRE(det.bOk);
    CHECK(det.bPartial);
    CHECK(det.vecCorners.size() == 96);
    CHECK(partialMaxErr(det, vecTruth, spec) < kMaxErrTilt);
    REQUIRE(det.vecMissing.size() == 2);
    for (const CalibBoardCorner& m : det.vecMissing) {   // 20261109 ZJH 缺的两个推算位置贴真值
        const int k = m.nCellY * spec.nCols + m.nCellX;
        REQUIRE((k == 96 || k == 97));
        const double d = std::hypot(m.dCol - vecTruth[k].x(), m.dRow - vecTruth[k].y());
        INFO("缺位 ", k, " 推算偏 ", d, " px");
        CHECK(d < 1.0);
    }
}

TEST_CASE("T4 部分板: 画的 10×7、规格填 14×7（整块在画面里、外面是白屏）→ 缺位落在干净的板底色上，不收、说行列数填多了") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    scene.dOutside = scene.dBackground;   // 20261109 ZJH AlignSim 窗口是白底（板外与板底色一样）
    const HImage ho = renderSynthBoard(hcBoard(), cam, frontPose(), scene, nullptr);
    const CalibBoardDetection det = CalibGridBoardDetector::detect(ho, hc14());
    INFO(det.strError.toStdString());
    CHECK_FALSE(det.bOk);
    CHECK(det.strError.startsWith(QStringLiteral("行列数填多了")));
    CHECK(det.strError.contains(QStringLiteral("找到 70 个")));
    const CalibBoardFindResult r = CalibSolver::findGridBoardOne(hc14(), ho, hcSetup());
    INFO(r.strError.toStdString());
    CHECK_FALSE(r.bOk);
    CHECK(r.strError.startsWith(QStringLiteral("行列数填多了")));
}

// 20261109 ZJH calib_022 那种：整块板在画面里，左上定向三角那一角落在屏幕黑边框上——原来三角取样落在黑边上被当成三角（方向碰巧对，认反时世界原点转 180°）
TEST_CASE("T4 定向三角防误判: 三角那一角外侧整片深色（屏幕黑边框）→ 不当三角、说三角看不出；真三角、官方外框照旧认") {
    const SynthCamera cam = detCamera();
    const CalibGridBoardSpec spec = hc14();
    SynthPose pose;          // 20261109 ZJH 近正对、不转（第 0 列竖直，黑边框的右沿好贴着它放）
    pose.dTz = 0.17;
    pose.dAlpha = 3.0;
    const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, pose);
    const double dP = localPitchPx(vecTruth, 0, 14);   // 20261109 ZJH 圆心距（px）
    double dMinX = 1e300;    // 20261109 ZJH 第 0 列最靠左的圆心
    for (int j = 0; j < 7; ++j) dMinX = std::min(dMinX, vecTruth[j * 14].x());
    const QRectF rc(QPointF(0.0, 0.0), QPointF(dMinX - 0.4 * dP, cam.nHeight));   // 20261109 ZJH 第 0 列左边整片涂深（屏幕边框）
    REQUIRE(rectHidesOnly(rc, vecTruth, {}, dP));                                 // 20261109 ZJH 一个圆也不碰
    REQUIRE(vecTruth[0].x() - 0.65 * dP < rc.right());                            // 20261109 ZJH 原点圆往左 0.6 格那处落在深色里（场景本身对）
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    scene.vecDarkBlocks = {rc};
    const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, scene, nullptr), spec);
    INFO(det.strError.toStdString(), " | ", det.strHint.toStdString());
    CHECK_FALSE(det.bOk);
    CHECK(det.strError.startsWith(QStringLiteral("定向三角看不出")));
    CHECK(det.strError.contains(QStringLiteral("找到 98 个")));
    CHECK(det.vecCluster.size() == 98);
    // 20261109 ZJH 黑边框换到上边（第 0 行上方整片深色）：这回是列向外那一处落在深色里，同样不当三角
    {
        double dMinY = 1e300;    // 20261109 ZJH 第 0 行最靠上的圆心
        for (int i = 0; i < 14; ++i) dMinY = std::min(dMinY, vecTruth[i].y());
        const QRectF rcTop(QPointF(0.0, 0.0), QPointF(cam.nWidth, dMinY - 0.4 * dP));   // 20261109 ZJH 第 0 行上方整片涂深
        REQUIRE(rectHidesOnly(rcTop, vecTruth, {}, dP));                                // 20261109 ZJH 一个圆也不碰
        REQUIRE(vecTruth[0].y() - 0.65 * dP < rcTop.bottom());                          // 20261109 ZJH 原点圆往上 0.6 格那处落在深色里
        SynthScene top;
        top.dNoiseSigma = 1.0;
        top.vecDarkBlocks = {rcTop};
        const CalibBoardDetection detTop = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, top, nullptr), spec);
        INFO("上边框：", detTop.strError.toStdString(), " | ", detTop.strHint.toStdString());
        CHECK_FALSE(detTop.bOk);
        CHECK(detTop.strError.startsWith(QStringLiteral("定向三角看不出")));
    }
    // 20261109 ZJH 同一位姿不盖：真三角照样认、原点对
    SynthScene plain;
    plain.dNoiseSigma = 1.0;
    const CalibBoardDetection detOk = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, plain, nullptr), spec);
    REQUIRE_MESSAGE(detOk.bOk, detOk.strError.toStdString());
    CHECK_FALSE(detOk.bPartial);
    CHECK(compareToTruth(detOk, vecTruth).dMax < kMaxErrFront);
    // 20261109 ZJH 官方 caltab 外框几何（框宽 0.25、三角两腿 1 格从框外角起）：两侧取样照样是板底色，认得出
    SynthScene official = plain;
    official.bOfficialCaltab = true;
    const CalibBoardDetection detOff = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, pose, official, nullptr), spec);
    REQUIRE_MESSAGE(detOff.bOk, detOff.strError.toStdString());
    CHECK(compareToTruth(detOff, vecTruth).dMax < kMaxErrFront);
}

// 20261109 ZJH 部分观测进求解：点表取并集、观测带下标（同 DM 码棋盘格），参考姿态那张是部分的也行。门槛同 T2 Halcon 风格求解那条
TEST_CASE("T4 部分板 求解: 10 姿态里 4 张右下角一个圆被盖住（含参考姿态那张）→ 部分观测直接进求解，焦距 / 主点 / 畸变与真值相符") {
    const SynthCamera cam = solveCamera();
    CalibGridBoardSpec spec = hcBoard();
    spec.dPitchMm = 10.0;   // 20261109 ZJH 同 T2 求解那条
    const QVector<SynthPose> vecPoses = solvePoses();
    const QVector<int> vecCover = {0, 1, 5, 6};   // 20261109 ZJH 这几张（都不转，右下角就是 (9, 6)）盖住一个圆
    CalibGridBoardInput in;
    in.board = spec;
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 13.0;   // 20261109 ZJH 起始焦距偏 8%
    in.setup.dPixelSizeUm = cam.dSx * 1e6;
    for (int i = 0; i < vecPoses.size(); ++i) {
        SynthScene scene;
        scene.dNoiseSigma = 1.0;
        const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, vecPoses[i]);
        if (vecCover.contains(i)) {   // 20261109 ZJH 从 (9, 6) 往外 0.4 格盖到图右下角
            const double dP = localPitchPx(vecTruth, 69, 10);
            const QRectF rc(QPointF(vecTruth[69].x() - 0.4 * dP, vecTruth[69].y() - 0.4 * dP), QPointF(cam.nWidth, cam.nHeight));
            REQUIRE_MESSAGE(rectHidesOnly(rc, vecTruth, {69}, dP), "姿态 ", i, " 的遮挡块碰到了别的圆");
            scene.vecDarkBlocks = {rc};
        }
        in.vecImages.push_back(renderSynthBoard(spec, cam, vecPoses[i], scene, nullptr));
    }
    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solveGridBoard(in, &calib);
    INFO(rep.strError.toStdString(), " ", rep.lstFailedReasons.join(QStringLiteral(" / ")).toStdString());
    REQUIRE(rep.bOk);
    CHECK(rep.nUsedPoses == 10);
    int nPartial = 0;   // 20261109 ZJH 部分收下的张数
    for (int i = 0; i < rep.vecBoardDetections.size(); ++i) {
        if (!rep.vecBoardDetections[i].bPartial) continue;
        ++nPartial;
        CHECK(vecCover.contains(i));
        CHECK(rep.vecBoardDetections[i].vecCorners.size() == 69);
    }
    CHECK(nPartial == 4);
    const QVector<double>& vec = calib.plate().vecCamPar;   // 20261109 ZJH 内参
    REQUIRE(vec.size() == 8);
    INFO("f ", vec[0], " κ ", vec[1], " cx ", vec[4], " cy ", vec[5], " HALCON 重投影 ", rep.dHalconErrorPx, " 回算 RMS ", rep.residual.dRmsPx);
    CHECK(std::fabs(vec[0] - cam.dFocusM) / cam.dFocusM < 0.0005);
    CHECK(std::fabs(vec[1] - cam.dKappa) / std::fabs(cam.dKappa) < 0.01);
    CHECK(std::fabs(vec[4] - cam.dCx) < 1.0);
    CHECK(std::fabs(vec[5] - cam.dCy) < 1.0);
    CHECK(rep.dHalconErrorPx < 0.05);
    CHECK(rep.residual.nCount == 69);   // 20261109 ZJH 参考姿态（第 0 张）是部分的：残差按看得见的 69 个回算
}

TEST_CASE("T4 提示: 只差几个时第一句是「板没拍全」；棋盘格 / 对称圆点说没有方向标记要整块在画面里；Halcon 风格板 HALCON 那句在后") {
    const SynthCamera cam = detCamera();
    SynthScene scene;
    scene.dNoiseSigma = 1.0;
    // 20261109 ZJH 对称圆点 / 棋盘格：最右一列特征点挪到图的最右一列像素上（同「说人话」那条的挪法），少一列
    for (CalibGridBoardType e : {CalibGridBoardType::CircleSymmetric, CalibGridBoardType::Chessboard}) {
        const CalibGridBoardSpec spec = boardOf(e);
        const int nPerRow = (e == CalibGridBoardType::Chessboard) ? spec.nCols - 1 : spec.nCols;   // 20261109 ZJH 每行特征点数
        SynthPose shifted;
        shifted.dTz = 0.16;
        const QVector<QPointF> vecBase = synthTruthPoints(spec, cam, shifted);
        shifted.dTx += (cam.nWidth - 1 - vecBase[nPerRow - 1].x()) * cam.dSx * shifted.dTz / cam.dFocusM;   // 20261109 ZJH 最右一列落到图边
        const CalibBoardDetection det = CalibGridBoardDetector::detect(renderSynthBoard(spec, cam, shifted, scene, nullptr), spec);
        INFO(calibGridBoardTypeName(e).toStdString(), "：", det.strError.toStdString());
        CHECK_FALSE(det.bOk);
        CHECK(det.strError.startsWith(QStringLiteral("板没拍全")));
        CHECK(det.strError.contains(QStringLiteral("没有方向标记")));
        CHECK(det.strError.contains(QStringLiteral("要整块在画面里")));
        CHECK_FALSE(det.vecCluster.isEmpty());
    }
    // 20261109 ZJH Halcon 风格：三角那一角被盖（部分也收不下）→ 第一句「板没拍全」，HALCON find_calib_object 那句在后面括号里
    const CalibGridBoardSpec spec = hc14();
    const QVector<QPointF> vecTruth = synthTruthPoints(spec, cam, slantPose());
    const CalibBoardFindResult r = CalibSolver::findGridBoardOne(spec, renderSynthBoard(spec, cam, slantPose(), coverTopLeft(vecTruth), nullptr), hcSetup());
    INFO(r.strError.toStdString());
    CHECK_FALSE(r.bOk);
    CHECK(r.strError.startsWith(QStringLiteral("板没拍全")));
    const qsizetype nHalcon = r.strError.indexOf(QStringLiteral("（按 gen_caltab"));   // 20261109 ZJH HALCON 那句的括号
    CHECK(nHalcon > 0);
    CHECK(r.strError.indexOf(QStringLiteral("find_calib_object"), nHalcon) > nHalcon);
}
