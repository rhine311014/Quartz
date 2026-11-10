#pragma once
// 20261107 ZJH 无码规则标定板的合成图生成器（用例专用）：照 AlignSim src/sim/CalibBoard.cpp 的画法画三种板
//（棋盘格左上角为黑、对称圆点、非对称圆点；格距、直径比、留白、反色），再按**已知**的相机（area_scan_division：焦距 + 除式畸变 +
// 像元 + 主点）与板位姿逐像素反投影上色——透视与桶形畸变都是真投影出来的，不是事后扭图，所以多张图之间有一个自洽的相机模型，
// 求解出来的内参可以拿真值比。边缘像素按 5×5 子采样求覆盖率（抗锯齿，同 AlignSim「圆点开启抗锯齿」），其余像素直接取色。
// 另可加：高斯噪声、视场边上一圈黑边框（屏幕边框）、几个黑块、一个杂点（小黑圆 / 小 2×2 棋盘）、抹掉某一个特征点。
// 真值像素用同一套正向投影算（用例「合成器」那条拿 HALCON project_3d_point 逐点对过）
#include "CalibGridBoard.h"

#include <HalconCpp.h>
#include <QPoint>    // 20261107 ZJH T2：DM 码放码的内角点（格坐标）
#include <QPointF>
#include <QRectF>
#include <QString>   // 20261107 ZJH T2：DM 码内容
#include <QVector>

namespace quartz::test {

// 20261107 ZJH 合成相机（area_scan_division，单位同 HALCON：米、1/m²、像素）
struct SynthCamera {
    double dFocusM = 0.008;    // 20261107 ZJH 焦距（米）
    double dKappa = 0.0;       // 20261107 ZJH 除式畸变系数（1/m²，负 = 桶形）
    double dSx = 5.0e-6;       // 20261107 ZJH 像元宽（米）
    double dSy = 5.0e-6;       // 20261107 ZJH 像元高（米）
    double dCx = 400.0;        // 20261107 ZJH 主点列
    double dCy = 300.0;        // 20261107 ZJH 主点行
    int    nWidth = 800;       // 20261107 ZJH 图宽
    int    nHeight = 600;      // 20261107 ZJH 图高
};

// 20261107 ZJH 板（图案中心）在相机系下的位姿：平移米、转角度，HALCON 'Rp+T' 'gba' 'point'
struct SynthPose {
    double dTx = 0.0;       // 20261107 ZJH 板中心 X（米）
    double dTy = 0.0;       // 20261107 ZJH 板中心 Y（米）
    double dTz = 0.16;      // 20261107 ZJH 板中心 Z（米，离镜头多远）
    double dAlpha = 0.0;    // 20261107 ZJH 绕 x 轴（度）
    double dBeta = 0.0;     // 20261107 ZJH 绕 y 轴（度）
    double dGamma = 0.0;    // 20261107 ZJH 绕 z 轴（度）
};

// 20261107 ZJH 场景：板的灰度、板外的灰度与杂物
struct SynthScene {
    int    nMarginPitch = 1;        // 20261107 ZJH 四周留白（格距数，AlignSim nMarginPitch）
    double dForeground = 25.0;      // 20261107 ZJH 图案色（不反色时是黑点 / 黑格）
    double dBackground = 230.0;     // 20261107 ZJH 底色（不反色时是白底）
    double dOutside = 110.0;        // 20261107 ZJH 板外（屏幕上别的东西）的灰度
    double dNoiseSigma = 0.0;       // 20261107 ZJH 高斯噪声标准差（灰度级）
    unsigned nSeed = 1;             // 20261107 ZJH 噪声种子（固定，用例可复现）
    bool   bScreenFrame = false;    // 20261107 ZJH 视场边上一圈黑边框（屏幕边框）
    QVector<QRectF>  vecDarkBlocks; // 20261107 ZJH 黑块（像素，x = 列、y = 行）
    QVector<QPointF> vecDarkDots;   // 20261107 ZJH 杂点：小黑圆（圆心像素）
    double dDotRadius = 7.0;        // 20261107 ZJH 杂点半径（像素）
    QVector<QPointF> vecRings;      // 20261107 ZJH 杂点：黑圆环（圆心像素；不凸、不像实心椭圆）
    double dRingOuter = 7.5;        // 20261107 ZJH 圆环外半径（像素）
    double dRingInner = 4.5;        // 20261107 ZJH 圆环内半径（像素）
    QVector<QPointF> vecCheckerMarks;   // 20261107 ZJH 杂点：小 2×2 棋盘（中心像素，会出一个鞍点）
    double dCheckerHalf = 8.0;      // 20261107 ZJH 小棋盘半边长（像素）
    int    nHideFeature = -1;       // 20261107 ZJH 抹掉第几个特征点（行优先，-1 = 不抹）：圆涂成底色、内角点盖一块底色圆
    // 20261107 ZJH T2：Halcon 风格圆点板的外框画法。假 = AlignSim 画法（框厚 0.15 p、三角直角在框内角、两腿 0.45 p）；
    // 真 = gen_caltab 官方几何（框厚 0.25 p、三角直角在框外角、两腿 1 p，与外框连成一片）
    bool   bOfficialCaltab = false;
    QVector<QRectF>  vecBrightBlocks;   // 20261107 ZJH T2：亮块（像素，x = 列、y = 行）——遮住一段外框之类
};

// 20261107 ZJH T2：DM 码棋盘格（照 AlignSim CalibBoard.cpp：棋盘格左上角为黑；码中心落在内角点 (X,Y)，以它为中心 2×2 格涂成图案色、
// 码的深色模块用底色画 → 黑底白码 light_on_dark，四周留 1 模块黑边；码在交错网格上：X、Y 同为码间距 s 的整数倍，或同为 s/2 的奇数倍）
struct SynthDmBoard {
    int    nCols = 16;            // 20261107 ZJH 方格列数
    int    nRows = 12;            // 20261107 ZJH 方格行数
    double dPitchMm = 2.5;        // 20261107 ZJH 格距（mm）
    int    nCodeSpacing = 6;      // 20261107 ZJH 码间距（格，偶数）
    // 20261107 ZJH 码内容口径：假 = AlignSim（"X,Y V1 P<格距> MM"，X,Y = 角点格坐标）；
    // 真 = 现场真板（"X·s,Y·s V1 P2 MM"，X,Y 写成毫米、P2 = 码跨 2 格）
    bool   bCodeInMm = false;
    int    nPitchPx = 40;         // 20261107 ZJH 模块布局按这个像素格距算（AlignSim dmLayout：模块取整数像素、符号居中）
    bool   bInvert = false;       // 20261107 ZJH 黑白反色
};
// 20261107 ZJH DM 码棋盘格的一个内角点真值
struct SynthDmCorner {
    int     nX = 0;      // 20261107 ZJH 格坐标 X（列，1..nCols−1）
    int     nY = 0;      // 20261107 ZJH 格坐标 Y（行，1..nRows−1）
    QPointF ptPx;        // 20261107 ZJH 像素（x = 列、y = 行）
};
// 20261107 ZJH 放码的内角点（格坐标，行优先；同 AlignSim dmCodeCorners）
QVector<QPoint> synthDmCodeCorners(const SynthDmBoard& board);
// 20261107 ZJH 角点 (nX, nY) 处的码内容
QString synthDmCodeText(const SynthDmBoard& board, int nX, int nY);
// 20261107 ZJH 渲染一张 DM 码棋盘格：pTruth（可空）交回全部内角点的真值（含被码块盖掉的，用例按格坐标对）
HalconCpp::HImage renderSynthDmBoard(const SynthDmBoard& board, const SynthCamera& cam, const SynthPose& pose,
                                     const SynthScene& scene, QVector<SynthDmCorner>* pTruth);

// 20261107 ZJH 渲染一张：交回 8 位灰度图；pTruth（可空）交回各特征点的真值像素（x = 列、y = 行，行优先，与检测器同序）
HalconCpp::HImage renderSynthBoard(const vision::CalibGridBoardSpec& spec, const SynthCamera& cam, const SynthPose& pose,
                                   const SynthScene& scene, QVector<QPointF>* pTruth);
// 20261107 ZJH 特征点的真值像素（同 renderSynthBoard 的 pTruth，只算点不画图）
QVector<QPointF> synthTruthPoints(const vision::CalibGridBoardSpec& spec, const SynthCamera& cam, const SynthPose& pose);
// 20261107 ZJH 相机内参 tuple（'area_scan_division', f, κ, sx, sy, cx, cy, w, h）——拿 HALCON 对照正向投影用
HalconCpp::HTuple synthCamParTuple(const SynthCamera& cam);
// 20261107 ZJH 特征点在相机系下的 3D 坐标（米，行优先）——拿 HALCON project_3d_point 对照用
void synthCameraPoints(const vision::CalibGridBoardSpec& spec, const SynthPose& pose,
                       QVector<double>* pX, QVector<double>* pY, QVector<double>* pZ);

}   // namespace quartz::test
