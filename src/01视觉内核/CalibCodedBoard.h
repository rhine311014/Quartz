#pragma once
#include <QPointF>   // 20261109 ZJH T4：没找到时最大那片格的点（CalibBoardDetection::vecCluster）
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
//   · 码内容有**两种**格式，都实测见过：
//       - 简式 `"80,10"`——一对板坐标，单位是**格**，乘格距得毫米；
//       - 全式 `"75,95 V1 P2 MM"`——`X,Y` 之后跟 `V<格式版本>`、`P<符号跨几格>`、`<单位>`。
//         单位字段给了 `MM` 时，那对数字**本身就是毫米**，要除以格距才折回「格」。
//     实测生产板 BH-CF240-R1.0 走的是全式：16×16 模块、light_on_dark、符号跨 2 格、码每 5 格一个；
//     另一块样图走简式：10×10 模块、dark_on_light、码每 10 格一个。两种都要认。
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
    // 20260913 ZJH 格边长（mm）。用户 09-13 确认这块板是 1 mm。
    // 码内容自带单位（如 MM）时这个数**填错会被当场查出来**（见 CalibBoardDetection 的三个对照数）；
    // 简式内容那一档查不了——数字本身就是格，一格几毫米是板的制造参数，图里没有答案
    double  dCellPitchMm = 1.0;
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
    double  dMinApparentness = 90.0;  // 20261031 ZJH 角点显著度下限
    // 20260913 ZJH DataMatrix 模块尺寸的**搜索梯队**（像素）。不是「开一个大范围」——实测
    // 开成 2–100 时 3648×5472 的真图上**一个码都解不出来**（搜索空间炸了），
    // 缩到 15–60 立刻解出 13 个。而不同放大倍率下模块能差一个数量级
    //（裁剪样图 9.5 px、生产全幅 18.4 px），一个固定窗口盖不住。
    // 所以按窗口逐档试，first-hit 即停。**100 是 HALCON 的硬上限**（文档 2…100 px），
    // 填 120 报的是「Invalid module size」这种看不出是哪头越界的话
    QVector<QPair<int, int>> vecModuleWindows = {{2, 20}, {12, 40}, {25, 70}, {50, 100}};
};

// 20260913 ZJH 一个已确定身份的棋盘格角点
struct CalibBoardCorner {
    double dRow = 0.0, dCol = 0.0;       // 像素（亚像素）
    int    nCellX = 0, nCellY = 0;       // 板格坐标（整数）
    double dXMm = 0.0, dYMm = 0.0;       // 板物理坐标 = 格坐标 × 格距
};

// 20260913 ZJH 一个解出来的码，留着给界面显示与排障
struct CalibBoardCode {
    QString strText;                     // 原文，如 "80,10" 或 "75,95 V1 P2 MM"
    double  dRow = 0.0, dCol = 0.0;      // 码中心像素
    // 20260913 ZJH 码内容里那对数字的原值。**单位看 bUnitFromCode**：
    // 为假时是「格」，为真时是 strUnit 所写的物理单位（目前只见过 MM）
    // 20261029 ZJH 全仓审核 A2-17：这一对是取整后的（给界面显示）；折算格坐标用下面不取整的原值
    int     nCellX = 0, nCellY = 0;
    // 20261029 ZJH 全仓审核 A2-17：码文里那对数字的原值（不取整）。小数毫米格距的板（0.5 mm 板写「2.5,5 … MM」）先取整就错格：
    // lround(2.5) = 3 → 6 格，真值 5 格。折成格坐标一律用它（calibBoardCodeCell）
    double  dCodeX = 0.0, dCodeY = 0.0;
    // 20260913 ZJH 内容里带了单位字段（如 MM）时为 true。此时上面那对数字是**毫米**，
    // 检测器会先除以格距把它折成「格」再去拟板→像素映射——折在入口一处，
    // 下游的吸附、去重、物理坐标就只有一条路径，不必到处判这个标志
    bool    bUnitFromCode = false;
    QString strUnit;                     // 内容里写的单位，没有则空
    // 20261107 ZJH 全式码里的 P 字段（如 "P2"、"P2.5"）。**两种口径含义不同**：现场真板 BH-CF240 是「符号跨几格」（实测都是 P2），
    // AlignSim 生成的 DM 码棋盘格是「格距（mm）」。只有判定为 AlignSim 口径时才拿它核对填的格距（见 calibJudgeCodeUnits）
    bool    bHasP = false;               // 20261107 ZJH 码里有 P 字段
    double  dCodeP = 0.0;                // 20261107 ZJH P 后面那个数（没有为 0）
};

// 20261107 ZJH 码里那对数字 X,Y 的口径（用户 11-07「要支持 AlignSim 所有的标定板」）：
//   · 现场真板（09-13 两块实测）：全式 "75,95 V1 P2 MM" 的 X,Y **本身是毫米**，除以格距才是格；
//   · AlignSim 的 DM 码棋盘格：全式 "10,10 V1 P2.5 MM" 的 X,Y 是**角点格坐标**（0 起、左上为原点），物理 = X·格距，P 是格距。
// 格距 = 1 mm 时两种读法数值一样；其余格距必须分清，不然整块板的读数按格距倍数缩放（检测照样「成功」）
enum class CalibCodeUnits {
    Cells,         // 20261107 ZJH 格坐标（AlignSim 口径；简式码也是格）
    Millimeters,   // 20261107 ZJH 毫米（现场真板口径，带单位全式码的现有读法）
};

// 20261107 ZJH 口径判定结果（calibJudgeCodeUnits 交回）
struct CalibCodeUnitsJudgement {
    CalibCodeUnits eUnits = CalibCodeUnits::Millimeters;   // 20261107 ZJH 最终按哪种口径读
    bool    bJudged = false;          // 20261107 ZJH 几何判出来了；假 = 判不出、按现有口径（简式 = 格，带单位 = 毫米）
    bool    bReject = false;          // 20261107 ZJH 判出来与填的格距矛盾：拒（strReason 写原因）
    bool    bAmbiguousP2 = false;     // 20261107 ZJH 码值差 / 格数 ≈ 1、码里 P2 又正好等于填的格距：真板「码跨 2 格」与 AlignSim「格距 2」同形、分不出
    double  dMeasuredPitchMm = 0.0;   // 20261107 ZJH 拒时：按毫米口径量到的格距（该填多少）；不拒为 0
    QString strReason;                // 20261107 ZJH 一句说明：拒的原因 / 判定依据 / 判不出的原因
    QString strNote;                  // 20261107 ZJH AlignSim 口径下 P（格距）与填的格距不一致时的一句（不拒，只说）
};

// 20261107 ZJH 码坐标口径判定（纯函数，用例直接钉）。判据是几何关系：两个码的码值差与它们之间实测角点格数之比 dRatio
//（检测器在码值空间里量角点格的周期）——≈ 1 是格坐标，≈ 格距是毫米。规则（相对容差 kCodeRatioTol）：
//   0. 码不带单位（简式）→ 格坐标，不判；
//   1. 少于 2 个码或比值量不出 → 判不出，按现有口径（毫米）；
//   2. 比值 ≈ 1 且格距 ≈ 1 → 两种读法一样、判不出，按现有口径；
//   3. 比值 ≈ 格距（格距 ≉ 1）→ 毫米（真板口径：P = 码跨几格，不核对）；
//   4. 比值 ≈ 1（格距 ≉ 1）且有 P、P ≠ 2 → 格坐标（AlignSim 口径）：P 当格距核对填的格距，不一致说一句（strNote）；
//   5. 比值 ≈ 1（格距 ≉ 1）但没有 P 或 P = 2 → 判不出，按现有口径（P2 与真板「码跨 2 格」同形；现有格距自检照旧拦）；
//   6. 比值既不 ≈ 1 也不 ≈ 格距 → 拒：码坐标只能是毫米、格距应是比值那么多 mm，与填的矛盾。
// 参数：bUnitFromCode - 码带单位字段；nCodes - 解出的码数；dRatio - 码值差 / 实测格数（量不出给 0）；
//       dPitchMm - 填的格距；bHasP / dP - 码里的 P 字段。返回：判定结果
CalibCodeUnitsJudgement calibJudgeCodeUnits(bool bUnitFromCode, int nCodes, double dRatio, double dPitchMm, bool bHasP, double dP);

// 20261029 ZJH 全仓审核 A2-17：码文本 → CalibBoardCode（检测器内部原来的 parseCodeText，公开出来给用例直接钉）。
// 参数：strText - 码原文；strSep - X 与 Y 之间的分隔符；pOut - 解析结果。返回：对得上约定（两段数字，可带 V/P/单位字段）
bool calibParseBoardCode(const QString& strText, const QString& strSep, CalibBoardCode* pOut);
// 20261029 ZJH 全仓审核 A2-17：一个码在板上的格坐标（拟板→像素映射用的那一对数）。码带单位（MM）时按格距折成格，简式就是格本身。
// 参数：code - 解析好的码；dCellPitchMm - 格距（mm，> 0）；pCellX / pCellY - 回写格坐标
void calibBoardCodeCell(const CalibBoardCode& code, double dCellPitchMm, double* pCellX, double* pCellY);

// 20261031 ZJH 一张图的检测结果：成败、解出的码、定了身份的角点，以及诊断数
struct CalibBoardDetection {
    bool                      bOk = false;  // 20261031 ZJH 检测是否成功
    QString                   strError;     // 20261031 ZJH 失败原因，成功时为空
    QVector<CalibBoardCode>   vecCodes;     // 20261031 ZJH 解出的全部码
    QVector<CalibBoardCorner> vecCorners;   // 20261031 ZJH 定了身份的角点
    // ---- 诊断。现场看这几个数判断「这张图能不能用」 ----
    int    nRawCorners = 0;              // points_sojka 原始检出数（含码内部与噪声）
    double dCellPitchPx = 0.0;           // 实测格距（像素），与标称对不上就是板/镜头选错了
    // 20260913 ZJH 角点吸附到格点的残差（格），大了说明映射没拟好。
    // **不要再加一个「最坏值」**：超过 dSnapToleranceCell 的点根本不会被收进来，
    // 所以最坏值在构造上一定 ≈ 那个容差。实测四张真图上它一律是 0.248–0.250（容差 0.25），
    // 量的是门槛不是镜头。加过一次，测出来才发现，删掉并把结论留在这里
    double dSnapRmsCell = 0.0;
    // 20260913 ZJH 自检判定格距填错时，这里给出**该填多少**（mm）；没判错则为 0。
    // 只有码内容自带单位时才查得了——简式内容里数字就是格，一格几毫米在图里没有答案
    double dMeasuredPitchMm = 0.0;
    // 20260913 ZJH 自检的三个对照数：按填写的格距、加密一倍、放粗一倍各吸到了几个格点。
    // 加密后远多于整格 ⇒ 格距填大了；放粗后仍与整格相当 ⇒ 格距填小了。
    // 留在结构体里是为了排障时能直接看见判据本身，而不是只看到一句结论
    int    nSnapAtFullPeriod = 0;
    int    nSnapAtHalfPeriod = 0;  // 20261031 ZJH 格距按一半吸附时吸到的格点数
    int    nSnapAtDoublePeriod = 0;  // 20261031 ZJH 格距按两倍吸附时吸到的格点数
    // 20260913 ZJH 最终用上的是 vecModuleWindows 里的第几档（-1 = 一个码都没解出）。
    // 现场排障时这个数最有用：它直接告诉你这套光学放大下模块有多大，下次可以把梯队调窄
    int    nModuleWindowUsed = -1;
    QString strHint;  // 20261031 ZJH 给操作员看的一句提示
    // 20261107 ZJH 圆点板（CalibGridBoardDetector）：实测直径比 = 圆直径 / 格距（各圆覆盖面积折成直径、除以该处的局部格距，取中位数；
    // 局部仿射下不变，所以倾斜的图也量得准）。求解做圆心透视偏差校正时用它（不信手填的直径比）；编码板与棋盘格恒为 0
    double dMarkDiameterRatio = 0.0;
    // 20261107 ZJH DM 码棋盘格（带单位的全式码）：码值差与实测角点格数之比（码值单位 / 格），口径判定的依据；没量（简式码 / 无码板）为 0
    double dCodeRatio = 0.0;
    CalibCodeUnits eCodeUnits = CalibCodeUnits::Cells;   // 20261107 ZJH 码坐标按哪种口径读的（简式码 / 无码板恒为格）
    bool   bCodeUnitsJudged = false;                      // 20261107 ZJH 口径是几何判出来的（假 = 判不出按现有口径，或根本不用判）
    // 20261107 ZJH 给单张找板结果补的一句：DM 码口径判定（含 P 与格距不一致）、Halcon 风格圆点板走了哪条路；没有为空
    QString strNote;
    // 20261109 ZJH T4 板不全也能用（用户 11-09「倾斜后都找不到」：板一角压在任务栏下 / 出了画面，只看得见 97 / 98 个圆）——只限 Halcon 风格圆点板：
    // 定向三角唯一定出编号时只用看得见的点。为真时 vecCorners 只装看得见的（nCellX / nCellY 照旧是板格坐标），nMissing = 整块点数 − 看得见的
    bool bPartial = false;
    int  nMissing = 0;                       // 20261109 ZJH 缺几个（整块收下时为 0）
    // 20261109 ZJH 部分收下时缺的那些格位：nCellX / nCellY / dXMm / dYMm = 板格与物理坐标，dRow / dCol = 按看得见的点局部射影拟合推算的像素（可能在图外）
    QVector<CalibBoardCorner> vecMissing;
    // 20261109 ZJH 没找到时（无码规则板）：最大那片格的点（圆心 / 角点粗位置，x = 列、y = 行）——向导用警示色画出来，一眼看出缺在哪一角
    QVector<QPointF> vecCluster;
};

// 20261031 ZJH 编码棋盘格检测器，只有一个静态入口
class CalibCodedBoardDetector {
public:
    // 20260913 ZJH 检出一张图上的全部角点与身份。至少要 2 个码才定得出板的姿态；
    // 少于 2 个就明确报错而不是硬推——推错了标定照样解得出，只是每个读数都错，最难查
    static CalibBoardDetection detect(const HalconCpp::HImage& hoImage, const CalibCodedBoardSpec& spec);
};

}   // namespace quartz::vision
