#pragma once
#include "CalibCodedBoard.h"   // 20261107 ZJH 检测结果复用 CalibBoardDetection / CalibBoardCorner（求解走同一条自定义标定物路）
#include <QPointF>
#include <QString>
#include <QVector>
#include <HalconCpp.h>

namespace quartz::vision {

// ============================================================================
// 20261107 ZJH 无码规则标定板检测：棋盘格 / 对称圆点 / 非对称圆点（用户 11-07「要支持 AlignSim 所有的标定板，这些都是现场用到的」）。
//
// 板的画法与坐标约定照 AlignSim 工程 src/sim/CalibBoard.h（只读规格来源）：
//   棋盘格     : nCols × nRows 个方格，内角点 (nCols−1) × (nRows−1)，左上角方格为黑（反色时为白）
//   对称圆点   : nCols × nRows 个圆，圆心 ((j+0.5)·p, (i+0.5)·p)
//   非对称圆点 : OpenCV ASYMMETRIC_GRID，第 i 行第 j 个圆心 x = (2j + i%2 + 0.5)·p, y = (i+0.5)·p
//   都可能反色；四周有白边（静区）
//
// 物点（板坐标，mm）一律以**左上第一个特征点为原点**，x 向右、y 向下：
//   棋盘格 (j·s, i·s)（j、i 是内角点的列 / 行号，0 起）；对称圆点 (j·s, i·s)；非对称圆点 ((2j + i%2)·s, i·s)，同行相邻圆心距 2s
//
// 方向：对称板（棋盘格在行列数之和为偶数时、对称圆点总是）转 180° 与自己重合，图上分不出哪个角是原点——
// 规则固定为「图上最靠左上的那个点为原点、行沿图像 x 增大」。点阵本身 180° 对称，所以这只改板坐标系的朝向、不改内参。
// 棋盘格行列数之和为奇数时左上角方格的颜色定得了方向（用它）；非对称圆点行数为奇数时自带方向。
//
// 工程没有 OpenCV：纯 HALCON + 本文件的网格认定（找出数量对、排布成格的那一簇），透视、轻度畸变、视场里的屏幕边框 / 桌面杂物都要扛住
// ============================================================================

// 20261107 ZJH 板型（数值不落盘，只在内存里用）
enum class CalibGridBoardType {
    Chessboard,         // 20261107 ZJH 棋盘格
    CircleSymmetric,    // 20261107 ZJH 对称圆点阵列
    CircleAsymmetric,   // 20261107 ZJH 非对称圆点阵列（OpenCV ASYMMETRIC_GRID）
    // 20261107 ZJH AlignSim 的 Halcon 风格圆点板：nCols × nRows 圆点阵列 + 外围黑色方框 + 左上角定向三角（近似 caltab，配套 gen_caltab 参数）。
    // 圆心在图案区 (j+1, i+1)·p（图案区 (nCols+1) × (nRows+1) 格距，外框厚 0.15 p、三角直角在左上框内角、两腿 0.45 p）；
    // 物点同对称圆点 (j·s, i·s)，原点 = 定向三角旁边那个圆（三角定方向，转 180° 也认得出）。
    // 检测器（本类）走「圆点网格 + 定向三角」那条路；求解 / 单张找板先按 gen_caltab 生成 .descr 用 find_calib_object 找（CalibSolver）
    HalconCircle,
};

// 20261107 ZJH 板规格：行列数与格距由现场照板填（AlignSim「列数 / 行数」同义），缺省对上 AlignSim 缺省（10 × 7、直径比 0.5）
struct CalibGridBoardSpec {
    CalibGridBoardType eType = CalibGridBoardType::CircleSymmetric;   // 20261107 ZJH 板型
    int    nCols = 10;            // 20261107 ZJH 列数：棋盘格 = 每行方格数；圆点 = 每行圆数
    int    nRows = 7;             // 20261107 ZJH 行数：棋盘格 = 方格行数；圆点 = 圆的行数
    double dPitchMm = 1.0;        // 20261107 ZJH 格距 / 圆心距（mm）：棋盘格是方格边长，圆点是 AlignSim 的格距 p（非对称板同行相邻圆心距 2p）
    double dCircleRatio = 0.5;    // 20261107 ZJH 直径比（圆直径 / 格距，圆点类）：只作检测参考（筛掉大小离谱的斑点），不进物点
    bool   bInvert = false;       // 20261107 ZJH 反色：白点黑底 / 左上角方格为白
};

// 20261107 ZJH 板型的界面名（棋盘格 / 对称圆点 / 非对称圆点）
QString calibGridBoardTypeName(CalibGridBoardType eType);
// 20261107 ZJH 规格合法性：交回空串 = 合法；否则是给现场看的原因（行列数太少、格距不是正数、直径比越界）
QString calibGridBoardSpecProblem(const CalibGridBoardSpec& spec);
// 20261107 ZJH 一块板的特征点数：棋盘格 (nCols−1)·(nRows−1) 个内角点；圆点 nCols·nRows 个圆
int calibGridBoardPointCount(const CalibGridBoardSpec& spec);
// 20261107 ZJH 特征点的板坐标（mm，行优先；第 0 个是原点 (0, 0)），x = 板 X、y = 板 Y
QVector<QPointF> calibGridBoardObjectPoints(const CalibGridBoardSpec& spec);
// 20261107 ZJH 记进标定文件的那句板描述（如「对称圆点 10×7，圆心距 1 mm」）——只作记录，运行期不读
QString calibGridBoardDescription(const CalibGridBoardSpec& spec);

// 20261107 ZJH T2：棋盘格角点亚像素细化（梯度正交法，同本类棋盘格那条：窗口半宽取到最近邻角点距离的 0.4，迭代 3 次），给编码板严格档复用。
// 参数：hoImage - 板图（任意位深 / 通道，内部转 8 位单通道）；pPts - 角点（x = 列、y = 行），就地改成细化后的；细化不了的点原样留着
void calibRefineChessCorners(const HalconCpp::HImage& hoImage, QVector<QPointF>* pPts);
// 20261107 ZJH T2：圆点板实测直径比（同检测器那条：各圆面积折成直径、除以该处局部格距，取中位数）。Halcon 风格圆点板走 find_calib_object 那条路时
// 按标志点轮廓面积量。参数：spec - 板规格；det - 排好行列的检测结果（行优先，点数齐）；vecAreaPx - 每个圆的面积（px²，与 det 同序）。量不了交回 0
// （20261109 ZJH T4 部分检出点数不齐，这里一律交回 0；部分检出的直径比由检测器自己按板格找邻点量好写进 dMarkDiameterRatio）
double calibGridMeasuredDiameterRatio(const CalibGridBoardSpec& spec, const CalibBoardDetection& det, const QVector<double>& vecAreaPx);

// 20261108 ZJH T3 认板型（用户 11-08「还是不行」：板型下拉停在 HALCON 官方板、图是 Halcon 风格圆点板）：一张图上最大一簇成格的点数出来的样子。
// 只长格、数行列、量三角，不做亚像素（便宜：每种极性一两次分割）。真要用哪种板由 CalibSolver::recognizeBoard 按优先序找一遍定
struct CalibGridSurvey {
    int  nCluster = 0;        // 20261108 ZJH 最大一簇成格的点数（圆点 / 内角点；诊断用）
    bool bShape = false;      // 20261108 ZJH 那一簇整块排成了一种板（下面几项才作数）
    // 20261108 ZJH 圆点：方格网 = CircleSymmetric（对称圆点 / Halcon 风格圆点板）、交错 = CircleAsymmetric；鞍点：Chessboard
    CalibGridBoardType eType = CalibGridBoardType::CircleSymmetric;
    // 20261108 ZJH 列数 × 行数，AlignSim 口径（棋盘格 = 方格数 = 内角点 + 1；圆点 = 每行圆数 × 行数）。板是对称的、图上分不出板的 x 方向，
    // 所以按图像方向数：「行」取图上更接近水平的那条格线（与检测器「行沿图像 x 增大」同一约定）；板在图上转了约 90° 时列行会互换
    int  nCols = 0;
    int  nRows = 0;           // 20261108 ZJH 行数（口径同上）
    bool bInvert = false;     // 20261108 ZJH 反色：白点黑底（圆点按分割极性）/ 左上角是白格（棋盘格按图上最靠左上那种放法的格色）
    // 20261108 ZJH 圆点方格网四角里有一个外侧有定向三角（Halcon 风格圆点板，判据同检测器）。三角定得出板的 x 方向，
    // 所以 nTriCols × nTriRows 按板自己的口径（gen_caltab 的 XNum × YNum），板转 90° 也不互换
    bool bTriangle = false;
    int  nTriCols = 0;        // 20261108 ZJH 有三角时的列数（板口径）
    int  nTriRows = 0;        // 20261108 ZJH 有三角时的行数（板口径）
};

// 20261107 ZJH 无码规则板检测器：只有静态入口
class CalibGridBoardDetector {
public:
    // 20261107 ZJH 检出一张图上的全部特征点并排好行列。
    // 交回 bOk = true 时 vecCorners 恰好 calibGridBoardPointCount 个、行优先（第 i 行第 j 个在下标 i·每行个数 + j），
    // nCellX / nCellY 是板格坐标（非对称板 nCellX = 2j + i%2），dXMm / dYMm = 格坐标 × 格距；dRow / dCol 亚像素。
    // 找不全（点数不对 / 排不成格 / 反色没选对）bOk = false，strError 写人话原因（找到 N 个、要 M 个、可能是什么），vecCluster 带回最大那片格的点。
    // 20261109 ZJH T4 Halcon 风格圆点板只看得见一部分（≥ 一半、跨 3 行 3 列）时：定向三角唯一定出编号、缺的格位都出了图或被挡住（不是干净的板底色）
    // 就收下——bOk = true、bPartial = true，vecCorners 只装看得见的（板格坐标、行优先），vecMissing 是缺的格位与推算像素，strNote 先说「板没拍全」
    static CalibBoardDetection detect(const HalconCpp::HImage& hoImage, const CalibGridBoardSpec& spec);
    // 20261107 ZJH #8404 追加提示用：图里最大一簇规则排布（成方格网）的圆点有几个（深浅两种极性都试，取大的）。看不出成格的圆点交回 0
    static int largestCircleCluster(const HalconCpp::HImage& hoImage);
    // 20261108 ZJH T3 认板型：圆点数行列——黑点 / 白点 × 三种分割依次试，最大一片格整块排成方格网（再量四角有没有定向三角）或交错就停。
    // 看不出成块的板交回 bShape = false（nCluster 照样写最大一簇）
    static CalibGridSurvey surveyCircles(const HalconCpp::HImage& hoImage);
    // 20261108 ZJH T3 认板型：棋盘格数行列——鞍点长格，整块排成方格网就停；列行 = 内角点 + 1，反色按格色判
    static CalibGridSurvey surveyChess(const HalconCpp::HImage& hoImage);
};

}   // namespace quartz::vision
