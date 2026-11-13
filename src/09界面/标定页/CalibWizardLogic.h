#pragma once
// 20260915 ZJH M5-T2（标定页向导 O-10）：向导的非界面部分——三种模式的输入结构、求解入口、结果摘要文案、文件名约定。
// 标定线（09-13）已交付 CalibTable / CalibSolver / 残差 / 质量报告，本层只把它们串成"向导要的那几步"，不另写算法。
// 不含 QWidget：TestCalibWizardLogic.cpp 用 HALCON 自带资产把三种模式各走一遍（"一次性驱动走通三种模式"的验收就是它）
#include "CalibSolver.h"
#include "CalibTable.h"
#include "Overlay.h"   // 20261107 ZJH 单张找板结果画在图上的图元（calibFindOverlays）
#include "abi/Frame.h" // 20261111 ZJH P4：calibFrameOfCamera 用 abi::FramePtr

#include <QDateTime>   // 20261107 ZJH 采来的板图文件名带时刻（nextCalibImageName）
#include <QJsonObject> // 20261108 ZJH T3：打开已有标定时按标定文件还原（calibRecordedSetup）
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision { class Solution; }   // 20261107 ZJH 前置声明：calibGrabSources 只读方案

namespace quartz::ui {

// 20260929 ZJH 讲义精读 P1 段 5：加编码棋盘格模式（生产板 BH-CF240 就是这种板，此前求解器有、向导没有入口）。
// 加在**末尾**：向导按枚举值当输入页下标用，插在中间会让已有三种模式错页
// 20261107 ZJH 加 GridBoard（无码规则板：棋盘格 / 对称圆点 / 非对称圆点，AlignSim 的板），同样加在末尾。
// 向导第 ① 步「标定板」一张卡、第 ② 步「板型」下拉：HALCON 标准板 → Plate、DM 码棋盘格 → CodedBoard、其余 → GridBoard（见 calibModeForBoard）。
// 模式不落盘（标定文件记的是 CalibTable 的 plate 模式 + 一句板描述），老标定文件 / 老方案照旧能读
enum class CalibWizardMode { Scale, NPoint, Plate, CodedBoard, GridBoard };

QString calibWizardModeName(CalibWizardMode mode);   // 比例 / 九点 / 标定板 / 编码棋盘格 / 无码规则板

// 20261107 ZJH 第 ② 步「板型」下拉的选项（顺序即下拉顺序；数值只在内存里用，下拉按项数据找项、不按序号）
// 20261108 ZJH T3：挪进视觉层（vision::CalibBoardType，认板型要交回板型），这里起别名、原来的写法照用。
// 用户 11-08 21:13：前五项顺序与字照 AlignSim「图案」下拉（棋盘格 / 对称圆点 / 非对称圆点 / Halcon 风格圆点板 / DM 码棋盘格），
// 「HALCON 官方标定板（实物板 + .descr / .cpd）」挪到最后；新开向导缺省 = 棋盘格（同 AlignSim 缺省）
using CalibBoardChoice = vision::CalibBoardType;
// 20261107 ZJH 板型 → 向导模式：HALCON 标准板 → Plate；DM 码棋盘格 → CodedBoard；棋盘格 / 两种圆点 / Halcon 风格圆点板 → GridBoard
//（T2：Halcon 风格圆点板在求解器里先按 gen_caltab 参数生成 .descr 用 find_calib_object 找，找不到再按圆点网格 + 定向三角）
CalibWizardMode calibModeForBoard(CalibBoardChoice eChoice);
// 20261107 ZJH 板型 → 无码规则板的板型（只对棋盘格 / 两种圆点 / Halcon 风格圆点板有意义，其余交回对称圆点）
vision::CalibGridBoardType calibGridTypeForBoard(CalibBoardChoice eChoice);

// 20260915 ZJH 三种模式的输入放一个结构里：向导各页往里填，最后一步一次性交给 solveWizard
struct CalibWizardInput {
    CalibWizardMode mode = CalibWizardMode::Scale;  // 20261031 ZJH 当前选的模式，决定求解时读下面哪一组字段
    // ---- 比例 ----
    double dKnownLengthMm = 0.0;
    double dPixelLength = 0.0;                      // 20261031 ZJH 已知长度在图上量出来的像素长度
    // 20261111 ZJH P1（用户 11-11「更新一个手动输入像素当量功能」）：比例标定的第二种输入方式——直接填像素当量，X / Y 分开。
    // bScaleDirect = 真时不看上面两项，按下面两个数装比例（X = 沿列、横向；Y = 沿行、纵向；都 > 0）
    bool   bScaleDirect = false;
    double dPixelEqXMm = 0.0;                       // 20261111 ZJH 直接填：X 方向（横向，列）mm/px
    double dPixelEqYMm = 0.0;                       // 20261111 ZJH 直接填：Y 方向（纵向，行）mm/px
    // ---- 九点（N 点）----
    QVector<vision::CalibPointPair> vecPoints;
    bool bProjective = false;                 // 20261031 ZJH 真 = 透视变换（至少 4 点），假 = 仿射（至少 3 点）
    // ---- 标定板 / 编码棋盘格（两者共用这一组，差别只在「板描述文件」与「格距」）----
    QStringList              lstImagePaths;   // 多姿态图（至少 3 张）
    QString                  strPlateDescr;   // .descr / .cpd，可带 ${HALCONROOT}；编码棋盘格不用
    vision::CalibCameraSetup setup;           // 20261031 ZJH 相机型号、焦距、像元尺寸等起始参数
    int    nRefPose = 0;                      // 20261031 ZJH 拿第几张图的板位姿当世界平面（下标，缺省第 0 张）
    double dOriginDxMm = 0.0;                 // 20261031 ZJH 世界原点相对板原点的 X 平移（mm）
    double dOriginDyMm = 0.0;        // 20261031 ZJH 世界原点相对板原点的 Y 平移（mm）
    double dCellPitchMm = 1.0;       // 20260929 ZJH 编码棋盘格的格距（mm），标定板不用
    // 20261107 ZJH 无码规则板（GridBoard）的规格：板型、行列数、格距 / 圆心距、直径比、反色（缺省对上 AlignSim：对称圆点 10 × 7、直径比 0.5）
    vision::CalibGridBoardSpec gridBoard;
    // 20260929 ZJH 测量面高度补偿（含义见 CalibPlateInput）：两个都从放置面量起，都为 0 = 就在板面上量
    double dPlateThicknessMm = 0.0;  // 标定板厚度
    double dPartHeightMm = 0.0;      // 工件被测面高度
};

// 20261031 ZJH 求解的结果：成没成、失败原因、求解报告和给人看的摘要
struct CalibWizardOutcome {
    bool                     bOk = false;  // 20261031 ZJH 求解成功
    QString                  strError;     // 20261031 ZJH 失败时说清是哪一步出的错
    vision::CalibSolveReport report;   // 只有标定板 / 编码棋盘格模式有内容
    QStringList              lstSummary;   // 给人看的几行：模式、比例、残差、质量结论、建议、失败图
};

// 20260915 ZJH 标定文件名约定（设计规格 §3.2）：<工位>.calib.json，相对 recipes/。工位名里的路径分隔符换成下划线
QString calibFileFor(const QString& strStation);
// 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：某台相机的标定文件名——主相机（空串）沿用 <工位>.calib.json（老方案 / 改名 / 撤销备份都不用变），
// 其余相机 <工位>.<相机>.calib.json（相机名里的路径分隔符同样换成下划线）
QString calibFileFor(const QString& strStation, const QString& strCamera);
// 20261111 ZJH P4：向导底图——从调机图这一帧（可能带同组其它相机的帧）里挑这台相机的；对不上（这一轮没有它的图、或帧来源不明：盘上的图）
// 退回原帧并置 *pbFallback，调用方在向导里明说（评审 I4）。没帧 / 没指定相机（单相机工位）原样、不置
abi::FramePtr calibFrameOfCamera(const abi::FramePtr& pFrame, const QString& strCamera, bool* pbFallback);
// 20261111 ZJH 向导底图的取法（组合根标定入口用）：先看编辑器给的「这台相机所在那一路的调机图」pCameraSetupFrame（FlowEditController::setupFrameOfCamera）——
// 有就直接用、不置回退标志；没有（那一路没钉图 / 来源不明）退回老办法 calibFrameOfCamera(pStationFrame, …)，回退标志照老逻辑置。没指定相机（单相机工位）一律原样交站里的帧、不看 pCameraSetupFrame
abi::FramePtr calibBaseFrame(const abi::FramePtr& pCameraSetupFrame, const abi::FramePtr& pStationFrame, const QString& strCamera, bool* pbFallback);
double  pixelDistance(double dRow1, double dCol1, double dRow2, double dCol2);  // 20261031 ZJH 两个像素点之间的直线距离（像素），比例模式与实物校验量两点长度用
// 20260915 ZJH 求解：读图（标定板模式）→ CalibSolver → 摘要。失败时 strError 说清是哪一步（读不了哪张图、哪个参数不合法）
CalibWizardOutcome solveWizard(const CalibWizardInput& input, vision::CalibTable* pOut);
// 20260915 ZJH 摘要文案（也给「校验」页与已有标定的回显用）。pReport 可空（比例/九点没有求解报告）
QStringList calibSummaryLines(const vision::CalibTable& table, const vision::CalibSolveReport* pReport);

// 20261111 ZJH P2（两层共存）：已有标定每一层一行——先「内参层」后「映射层」，没有的写「无」；有记录就带上做的时间；
// 映射层说清是不是基于去畸变像素、与当前内参是否一致（没叠用 / 内参变了要重做都在这里明说）
QStringList calibLayerLines(const vision::CalibTable& table);
// 20261111 ZJH P2：这次选的模式会替换哪一层、保留哪一层的一句话（比例 / 九点 → 替换映射层、保留内参层；各种板 → 替换内参层、保留映射层）。
// 已有标定没有任何层时说「新建」；换内参会让「基于旧内参去畸变」的映射作废，也在这句里提醒
QString calibPlanText(const vision::CalibTable& existing, CalibWizardMode mode);

// ============================================================================
// 20261107 ZJH 标定向导「从相机采一张」（用户 11-07「这个内参标定不能直接相机采图做标定」）：采来的板图放哪、叫什么、当场找一遍板、能从哪几台相机采
// ============================================================================

// 20261107 ZJH 标定图文件夹（相对 recipes/）：<工位>.calibimages——与 calibFileFor 同目录、工位名同一套换写（斜杠换下划线），按工位分开
QString calibImageDirFor(const QString& strStation);
// 20261107 ZJH 采来的板图在文件夹 strAbsDir 里的下一个文件名（只给文件名）：calib_<三位序号>_<yyyyMMdd-HHmmss-zzz>.png。
// 序号 = 文件夹里已有 calib_<数字>_ 开头文件的最大号 + 1（删过的号不复用）——算出的名字一定还不在，绝不覆盖
QString nextCalibImageName(const QString& strAbsDir, const QDateTime& dtNow);
// 20261107 ZJH 单张找板：按 input.mode 分派——标定板走 CalibSolver::findPlateOne（板描述文件 + 镜头起始参数），
// 编码棋盘格走 CalibSolver::findCodedBoardOne（格距），无码规则板走 CalibSolver::findGridBoardOne（gridBoard 规格 + 镜头起始参数）；比例 / 九点不找板（bOk=false 并说明）
vision::CalibBoardFindResult calibFindBoardOne(const CalibWizardInput& input, const HalconCpp::HImage& hoImage);
// 20261107 ZJH 找板结果的一句话（缩略图悬停、提示行用）：找到 = 「找到 N 个标志点」（编码板说角点；无码规则板圆点说圆点、棋盘格说角点），没找到 = 「没找到板：原因」。
// 20261107 ZJH T2：找到时结果里有补充（DM 码坐标口径、Halcon 风格圆点板走了哪条路）就接在后面
// eGridType 只在 mode = GridBoard 时用
QString calibFindNote(const vision::CalibBoardFindResult& r, CalibWizardMode mode,
                      vision::CalibGridBoardType eGridType = vision::CalibGridBoardType::CircleSymmetric);
// 20261107 ZJH 找板结果画在图上的图元：找到 = 标志点轮廓（没有轮廓时画点）+ 一行绿字写点数；没找到 = 一行红字写原因。
// 20261109 ZJH T4：没找到时结果里带了最大那片格（vecCluster）就用警示色（Ng）画成小圆；部分找到时缺的格位（vecMissing，图内的）画红叉。
// nImageWidth：这张图的宽（点的小圆半径随图幅放大，大图上也看得见）
QVector<abi::OverlayItem> calibFindOverlays(const vision::CalibBoardFindResult& r, CalibWizardMode mode, int nImageWidth,
                                            vision::CalibGridBoardType eGridType = vision::CalibGridBoardType::CircleSymmetric);

// ============================================================================
// 20261108 ZJH T3 认板型（用户 11-08「还是不行」）：单张找板按当前板型没找到时认一下图上是哪种板
// ============================================================================

// 20261108 ZJH 认板型（纯函数）：当前板型 + 表单里的规格交给 CalibSolver::recognizeBoard（格距 / 直径比 / 镜头参数沿用表单的）
vision::CalibBoardRecognition calibRecognizeBoard(const CalibWizardInput& input, CalibBoardChoice eCurrent, const HalconCpp::HImage& hoImage);
// 20261108 ZJH 认出的板一句话：「Halcon 风格圆点板 10×7」「DM 码棋盘格」（无码规则板带列 × 行）
QString calibRecognizedBoardText(const vision::CalibBoardRecognition& rec);
// 20261108 ZJH 认板型之后提示行那句：
//   bApplied = 真（前面没有按当前板型找到的图，已改好）→「按『原板型』没找到；这张认出是『新板型 列×行』，已改好板型与列数行数——格距请照板上标称填」
//     （DM 码棋盘格填了格距：「……已改好板型，格距按码里的 P 填成 2.5 mm」；没填：「……已改好板型——格距请照板上标称填」）；
//   bApplied = 假（前面已有按当前板型找到的图，不改）→「按『原板型』没找到；这张像是『新板型 列×行』，跟前面几张不是同一块板？」。
// 没认出不调这个（原来的原因照旧）
QString calibRecognizeHint(CalibBoardChoice eOld, const vision::CalibBoardRecognition& rec, bool bApplied);

// 20261108 ZJH T3 打开已有标定时还原向导（用户 11-08 21:13：新缺省改成棋盘格后，老的 plate 标定打开仍要是官方板，不被新缺省冲掉）。
// 标定文件里没有下拉序号：记的是模式（scale / nPoint / plate）+ plate.plateDescr（官方板 = 板描述文件名；DM = 「DataMatrix 编码棋盘格，格距 x mm」；
// 无码规则板 = calibGridBoardDescription 那句，如「对称圆点 10×7，圆心距 1 mm」）——按这些还原
struct CalibRecordedSetup {
    bool    bValid = false;                                   // 20261108 ZJH 读出了模式（下面才作数）
    CalibWizardMode mode = CalibWizardMode::Scale;            // 20261108 ZJH 模式：比例 / 九点 / 板（板时下面的板型作数）
    bool    bBoardKnown = false;                              // 20261108 ZJH 板型认出来了（认不出：板模式但板型照缺省）
    CalibBoardChoice eBoard = CalibBoardChoice::Chessboard;   // 20261108 ZJH 板型
    QString strPlateRef;                                      // 20261108 ZJH 官方板：板描述文件写法（内置的规整成 ${APPDIR}/calib/<名>）
    int     nCols = 0;                                        // 20261108 ZJH 无码规则板：列数（读不出为 0）
    int     nRows = 0;                                        // 20261108 ZJH 行数
    double  dPitchMm = 0.0;                                   // 20261108 ZJH 格距 / 圆心距（读不出为 0）
    bool    bInvert = false;                                  // 20261108 ZJH 反色
};
// 20261108 ZJH 标定文件 JSON → 还原什么（纯函数；不装模型，只读 mode 与 plate.plateDescr）
CalibRecordedSetup calibRecordedSetup(const QJsonObject& o);

// 20261107 ZJH 能从哪台相机采：相机名 + 替它取图的工位（产线在跑时宿主拿这个工位的最近一帧）
struct CalibGrabSource {
    QString strCamera;   // 20261107 ZJH 相机名（方案 cameras 段的键）
    QString strStation;  // 20261107 ZJH 替它取图的工位：普通工位 = 自己；对位（装配）工位 = 用这台相机的位置工位
    bool operator==(const CalibGrabSource& o) const { return strCamera == o.strCamera && strStation == o.strStation; }   // 20261107 ZJH 用例比对
};
// 20261107 ZJH 一个工位的标定向导能从哪几台相机采图：
//   普通工位 = 它自己的相机（去空、去重、保序）；对位（装配）工位 = 位置表里用到的相机（按表序去重，各配第一个用它的位置工位）；
//   图像源读图片文件 / 文件夹的工位（或位置工位）不算——它不开相机，宿主取不到相机帧。工位不在方案里交回空
QVector<CalibGrabSource> calibGrabSources(const vision::Solution& sol, const QString& strStation);

}
