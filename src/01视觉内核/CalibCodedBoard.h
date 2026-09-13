#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
#include <HalconCpp.h>

namespace quartz::vision {

// ============================================================================
// 20260913 ZJH M5-T2 Q4 DataMatrix 编码棋盘格检测（设计规格
// docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md）。
//
// 板长这样（**用户实拍图 1234.bmp 实测得到，不是照标准猜的**）：
//   · 普通黑白棋盘格，格边长 1 mm（实测该图 52.5 px）；
//   · 每隔 10 格嵌一个 DataMatrix ECC200，10×10 模块、dark_on_light，约占 2×2 格；
//   · 码内容是 `"X,Y"`——**以格为单位的板坐标**。实测四个码 "80,10" "80,20" "90,10" "90,20"，
//     内容每差 10 个单位、像素距离 527 px，除下来 52.7 px/单位，与实测格边长 52.5 px 吻合。
//     格距 1 mm 时这对数字直接就是毫米。
//
// **为什么要用编码板，而不是普通棋盘格**：普通棋盘格的角点是一堆没有身份的点，
// 要靠「数格子」从某个角落推过去——板拍不全、被遮挡、或者转了 90°/180° 时就会整体错位，
// 而错位之后标定照样解得出来，只是每个读数都错。码给的是**绝对身份**：一个码就钉死了
// 一整片角点的板坐标，拍到哪一块用哪一块，转多少度都不含糊。
//
// 检测分三步，每一步都只做自己那件事：
//   ① 码 → 身份。解出若干 `"X,Y"`，用它们的中心与板坐标拟一个**近似**的板→像素映射。
//   ② 鞍点 → 精度。`points_sojka` 在全图找亚像素角点（它的定义正是「两条非共线灰度边的交点」，
//      就是棋盘格角点）。这一步只管准，不管身份。
//   ③ 用①的映射把②的角点投回板坐标、四舍五入到整格，落在容差内的就接受并赋予板坐标。
//      顺带把码内部的、噪声的、板外的角点全滤掉——它们投回去不会落在格点上。
//
// 输出的是「亚像素像素坐标 ↔ 精确板坐标（mm）」的点对，直接喂 HALCON 的自定义标定物
//（`set_calib_data_calib_object` 吃 3D 点列表 + `set_calib_data_observ_points`），
// 之后 CalibTable / CalibSolver / 质量评估 / 留出法校验全部原样复用。
// ============================================================================

// 20260913 ZJH 板规格。**格距是唯一必须由现场给的数**，其余都能从图上量出来
struct CalibCodedBoardSpec {
    double  dCellPitchMm = 1.0;          // 格边长（mm）。用户 09-13 确认这块板是 1 mm
    // 20260913 ZJH 码内容的分隔符。做成参数而不是写死逗号：换一批板很可能换成分号或 'x'，
    // 那时不该改代码
    QString strCodeSeparator = QStringLiteral(",");
    // 20260913 ZJH 角点投回板坐标后，离整格点多远仍然认。0.25 格是个有余量又不会误收的值：
    // 再大就会把码内部那些乱七八糟的角点也收进来，再小则容不下镜头畸变在视场边缘的偏移
    double  dSnapToleranceCell = 0.25;
    // 20260913 ZJH points_sojka 的两个门槛。太低会收进噪声，太高会漏掉对比度差的角落。
    // 其余几个参数（掩模、两个 sigma、最小夹角）用 HALCON 文档缺省值，且 sigma 有硬性取值区间
    // （SigmaW ∈ [2,3]、SigmaD ∈ [0.6,1]），越界报的是「控制参数 3 取值错误」这种看不出是哪一个的错
    double  dMinGrad = 20.0;
    double  dMinApparentness = 90.0;
};

// 20260913 ZJH 一个已确定身份的棋盘格角点
struct CalibBoardCorner {
    double dRow = 0.0, dCol = 0.0;       // 像素（亚像素）
    int    nCellX = 0, nCellY = 0;       // 板格坐标（整数）
    double dXMm = 0.0, dYMm = 0.0;       // 板物理坐标 = 格坐标 × 格距
};

// 20260913 ZJH 一个解出来的码，留着给界面显示与排障
struct CalibBoardCode {
    QString strText;                     // 原文，如 "80,10"
    double  dRow = 0.0, dCol = 0.0;      // 码中心像素
    int     nCellX = 0, nCellY = 0;      // 解析出的板格坐标
};

struct CalibBoardDetection {
    bool                      bOk = false;
    QString                   strError;
    QVector<CalibBoardCode>   vecCodes;
    QVector<CalibBoardCorner> vecCorners;
    // ---- 诊断。现场看这几个数判断「这张图能不能用」 ----
    int    nRawCorners = 0;              // points_sojka 原始检出数（含码内部与噪声）
    double dCellPitchPx = 0.0;           // 实测格距（像素），与标称对不上就是板/镜头选错了
    double dSnapRmsCell = 0.0;           // 角点吸附到格点的残差（格），大了说明映射没拟好
    QString strHint;
};

class CalibCodedBoardDetector {
public:
    // 20260913 ZJH 检出一张图上的全部角点与身份。至少要 2 个码才定得出板的姿态；
    // 少于 2 个就明确报错而不是硬推——推错了标定照样解得出，只是每个读数都错，最难查
    static CalibBoardDetection detect(const HalconCpp::HImage& hoImage, const CalibCodedBoardSpec& spec);
};

}   // namespace quartz::vision
