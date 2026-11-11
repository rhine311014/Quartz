#pragma once
#include "CalibCodedBoard.h"
#include "CalibGridBoard.h"   // 20261107 ZJH 无码规则板（棋盘格 / 对称圆点 / 非对称圆点）的规格与检测器
#include "CalibQuality.h"
#include "ICalibView.h"
#include "CalibTable.h"
#include <QPointF>   // 20261107 ZJH 单张找板结果里的点与轮廓（x = 列、y = 行）
#include <QString>
#include <QStringList>
#include <QVector>
#include <HalconCpp.h>

namespace quartz::vision {

// ============================================================================
// 20260913 ZJH M5 P2 标定求解器（设计规格 §5 P2）。
//
// 与 CalibTable 分家的理由：CalibTable 是**运行期**的东西，每个工位都要 new 一个注入 RunContext，
// 必须轻——读个 JSON、建两个矩阵就完事。求解只在标定向导与单元测试里发生（一年几次），却要拖进
// 标定板检测、多姿态非线性优化那一整套，不该出现在生产路径上。
//
// 本类只有静态函数，不持有状态：一次求解的全部输入进去、一个 CalibTable 加一份报告出来。
// ============================================================================

// 20260913 ZJH 现场要填的几个数。**刻意只有这几个**——起始内参一共 8 到 15 个，
// 让现场去填一串陌生数字是标定向导最劝退的地方（基恩士那套界面的反面教材）。
// 其余槽位由 startCamPar() 按型号补：畸变系数起始取 0、主点起始取图心、
// 像面距起始取焦距、倾斜角起始取 0——这些都是 HALCON 文档推荐的起始值。
struct CalibCameraSetup {
    QString strCameraType = QStringLiteral("area_scan_division");  // 20261031 ZJH 镜头型号（HALCON 的面阵型号名）
    // 20260913 ZJH 焦距（mm）。投影型号的首参就是它；**远心型号的首参是放大倍率不是焦距**，
    // 但带倾斜的远心型号仍有 ImagePlaneDist 这一槽，其起始值还是取焦距，所以两个字段都留着
    double  dFocusMm = 8.0;
    double  dMagnification = 1.0;      // 放大倍率（远心型号的首参）
    double  dPixelSizeUm = 3.45;       // 像元尺寸（µm，方像元；非方像元的场合另说，本阶段不做）
};

// 20260913 ZJH 标定板求解的输入
struct CalibPlateInput {
    // 20260913 ZJH 板描述文件（.descr 或 .cpd）。HALCON 自带的在 %HALCONROOT%\calib\，
    // 其中 caltab_650um.descr（板宽 650 µm、点距 140 µm）与 caltab_2500um.descr 是芯片级量级的板
    QString                    strPlateDescr;
    // 20260929 ZJH 推荐张数改按 26.05 文档：矩形点阵板（.descr）至少 15 张，六边形点阵板（.cpd）至少 6 张、其中至少 4 张倾斜
    QVector<HalconCpp::HImage> vecImages;      // 多姿态图，**至少 3 张**（求解下限）
    CalibCameraSetup           setup;          // 20261031 ZJH 相机与镜头的起始参数
    // 20260913 ZJH 拿哪一张的板位姿当「世界平面」。缺省第 0 张。
    // 这一张就定义了生产时的工件平面——现场应当把板**平放在工件所在的那个平面上**再拍这一张
    int    nRefPoseIndex = 0;
    // 20260913 ZJH 世界原点相对板原点的平移（mm）。板原点在板中心，而现场往往要以某个角或某个基准孔为原点
    double dOriginDxMm = 0.0;
    double dOriginDyMm = 0.0;  // 20261031 ZJH 世界原点相对板原点的 Y 向平移（mm）
    // 20260929 ZJH 测量面高度补偿（讲义精读 P1 段 2，7 门课交叉印证；HALCON 的做法是
    // set_origin_pose(板位姿, 0, 0, 板厚 − 工件高)，板 z 轴朝板里）。
    // 标定解出的平面是**板面**（标志点那一面），生产要量的却是**工件被测面**。板与工件平放在同一个放置面上时，
    // 被测面比板面高出「工件高 − 板厚」。不补这一段，透视镜头下量出的尺寸按「板面距离 / 被测面距离」整体偏大，
    // 位置也随离光轴远近系统性地偏。两个量都从放置面量起、单位 mm；都为 0 = 就在板面上量（旧行为）。
    // 残差照旧在板面上回算——只有板面有真值；抬高那一段的精度取决于这两个数本身量得准不准
    double dPlateThicknessMm = 0.0;   // 标定板厚度：放置面到标志点所在板面（含基材），不能为负
    double dPartHeightMm = 0.0;       // 工件被测面高度：从放置面量起；被测面低于放置面（凹槽底）时为负
};

// 20260913 ZJH 求解报告。**失败也要能说清为什么**：标定失败在现场是家常便饭（板没拍全、反光、
// 姿态太单一），只回一个 false 会让人无从下手，所以逐张记下哪几张没检出
struct CalibSolveReport {
    bool         bOk = false;           // 20261031 ZJH 求解是否成功
    QString      strError;              // 20261031 ZJH 失败原因，成功时为空
    int          nUsedPoses = 0;        // 成功检出标定板的张数
    QVector<int> vecFailedImages;       // 没检出的图序号（0 基），给向导逐张标红用
    // 20260929 ZJH 与 vecFailedImages 一一对应：每张没检出的原因——「第 N 张：中文原因与动作（HALCON #码）」。
    // 原来只记序号，HALCON 的错误原文直接丢了，现场只知道「这张不行」不知道为什么
    QStringList  lstFailedReasons;
    // 20260929 ZJH 默认参数没找到板、放宽平滑重试一次才找到的图（圆点板模式）。这几张能用但偏噪 / 偏暗，提示重拍
    QStringList  lstRetriedNotes;
    // 20260913 ZJH calibrate_cameras 自己返回的重投影误差（px）。HALCON 文档的经验值：
    // 与 0.1 px 相差很远就说明标定没做好（图质量差、姿态不够、板本身不准）
    double        dHalconErrorPx = 0.0;
    CalibResidual residual;             // 用**最终落盘的那套模型**回算的残差，见 CalibSolver.cpp 的说明
    // 20260913 ZJH M5-T2 Q1：质量评估（内参不确定度 + 覆盖度 + 姿态多样性 + 建议）。
    // 只有解算成功时才有内容；它回答的是「这套标定能保证多少」，与上面那个「拟合得多好」的残差不是一回事
    CalibQualityReport quality;
    // 20260913 ZJH 编码棋盘格模式下逐图的检测结果（圆点板模式恒为空）。
    // 现场排障最先看的就是它：哪张图几个码、几个角点、格距对不对
    // 20261107 ZJH 无码规则板（solveGridBoard）也填：逐图排好行列的特征点；圆点板的圆心是做过透视偏差校正之后、实际喂给标定的那一份
    QVector<CalibBoardDetection> vecBoardDetections;
};

// ============================================================================
// 20260913 ZJH M5-T2 Q2 校验（设计规格 §2.3）。
//
// **重投影误差不是精度。** 它是拟合残差：参数越多残差越小，哪怕在过拟合。Q1 已经用
// 「多项式重投影赢一个数量级、焦距不确定度输 28 倍」证明了这一点。要说出「这套标定能保证多少微米」，
// 只有一条诚实的路——**拿没参与解算的观测去量**。
// ============================================================================

// 20260913 ZJH 留出法校验的结果。dFitRmsPx 与 dHoldoutRmsPx 摆在一起才有意义：
// 前者是「考卷自己出的」成绩，后者才是精度。两者差得越远，过拟合越重
// 20260913 ZJH M5-T2 Q5：DataMatrix 编码棋盘格的标定输入。与 CalibPlateInput 并列——
// 区别只在「板上的点是怎么找出来的」：HALCON 圆点板走 find_calib_object，编码板走
// CalibCodedBoardDetector（码给身份、鞍点给精度）。找出来之后喂进 HALCON 的路径是同一条：
// set_calib_data_calib_object 吃一个 3D 点列表、set_calib_data_observ_points 吃观测，
// 再往后 CalibTable / 质量评估 / 留出法校验全部原样复用
struct CalibCodedBoardInput {
    QVector<HalconCpp::HImage> vecImages;     // 多姿态图，**至少 3 张**
    CalibCodedBoardSpec        board;         // 20261031 ZJH 编码板规格（格距、分隔符、检测门槛）
    CalibCameraSetup           setup;         // 20261031 ZJH 相机与镜头的起始参数
    int    nRefPoseIndex = 0;                 // 20261031 ZJH 哪一张的板位姿当世界平面，缺省第 0 张
    double dOriginDxMm = 0.0;                 // 20261031 ZJH 世界原点相对板原点的 X 向平移（mm）
    double dOriginDyMm = 0.0;                 // 20261031 ZJH 世界原点相对板原点的 Y 向平移（mm）
    // 20260929 ZJH 测量面高度补偿，含义与 CalibPlateInput 同名字段完全一致（见那边的说明）。
    // 编码板的 x/y 方向由板上印的码决定，z 轴朝不朝相机不一定——求解器按位姿自己判朝向，这里只管填高度
    double dPlateThicknessMm = 0.0;   // 标定板厚度（mm），不能为负
    double dPartHeightMm = 0.0;       // 工件被测面高度（mm），从放置面量起
};

// 20261107 ZJH 无码规则板（棋盘格 / 对称圆点 / 非对称圆点，AlignSim 的板）的标定输入。与编码板并列——点由 CalibGridBoardDetector 找、
// 排好行列，之后喂 HALCON 的路与编码板同一条（自定义标定物：全局 3D 点表 + 逐图观测），残差 / 质量评估原样复用
struct CalibGridBoardInput {
    QVector<HalconCpp::HImage> vecImages;     // 20261107 ZJH 多姿态图，**至少 3 张**（整块板要在图内）
    CalibGridBoardSpec         board;         // 20261107 ZJH 板规格（板型、行列数、格距、直径比、反色）
    CalibCameraSetup           setup;         // 20261107 ZJH 相机与镜头的起始参数
    int    nRefPoseIndex = 0;                 // 20261107 ZJH 哪一张的板位姿当世界平面，缺省第 0 张
    double dOriginDxMm = 0.0;                 // 20261107 ZJH 世界原点相对板原点（左上第一个特征点）的 X 向平移（mm）
    double dOriginDyMm = 0.0;                 // 20261107 ZJH 世界原点相对板原点的 Y 向平移（mm）
    double dPlateThicknessMm = 0.0;           // 20261107 ZJH 标定板厚度（mm），含义同 CalibPlateInput
    double dPartHeightMm = 0.0;               // 20261107 ZJH 工件被测面高度（mm），含义同 CalibPlateInput
};

// 20261031 ZJH 留出法校验结果
struct CalibHoldoutResult {
    bool    bOk = false;  // 20261031 ZJH 校验是否成功
    QString strError;     // 20261031 ZJH 失败原因
    int     nTrainPoses = 0;        // 20261031 ZJH 参与解算的姿态张数
    int     nTestPoses = 0;         // 20261031 ZJH 留出当测试的姿态张数
    int     nTestPoints = 0;        // 20261031 ZJH 测试集上参与换算的标记点数
    double  dFitRmsPx = 0.0;        // 训练集上 calibrate_cameras 给的重投影（拟合残差）
    double  dHoldoutRmsPx = 0.0;    // 留出集上的重投影误差（**这才是精度**）
    double  dHoldoutMaxPx = 0.0;    // 20261031 ZJH 留出集上的重投影误差最大值
    double  dHoldoutRmsMm = 0.0;    // 留出集上的世界坐标误差
    double  dHoldoutMaxMm = 0.0;    // 20261031 ZJH 留出集上世界坐标误差最大值
};

// 20261012 ZJH Q6-T5 精度体检第 5 步（畸变与内参）：一张新拍的板图，按工位**已有的内参**现解这一张的位姿再回算。
// 与留出法同一条换算（共用一段代码），只是「留出集」只有这一张、内参也不重新解。
// 内参没变时读数落在噪声水平（多项式型号在 HALCON 自带图上约 0.02 px）；镜头被碰过、调过焦、换过镜头时
// 畸变对不上，读数成倍变大——那就该重标了
struct CalibPlateReprojection {
    bool    bOk = false;        // 20261031 ZJH 换算是否成功
    QString strError;           // 20261031 ZJH 失败原因
    int     nPoints = 0;        // 参与换算的标记点数
    double  dRmsPx = 0.0;       // 像素重投影 RMS（体检门槛比的就是它）
    double  dMaxPx = 0.0;       // 像素重投影最大值
    double  dRmsMm = 0.0;       // 换到世界坐标的误差 RMS（mm）
    double  dMaxMm = 0.0;       // 世界坐标误差最大值（mm）
};

// 20261107 ZJH 标定向导「从相机采一张」：单张板图当场找一遍板的结果（用户 11-07「内参标定不能直接相机采图做标定」）。
// 找板走的是求解同一段（圆点板 findCalibObjectWithRetry 含放宽重试；编码板 CalibCodedBoardDetector + 同一条「能不能用」判据），
// 所以这里说「没找到」的图，求解时同样会进 vecFailedImages，原因字句也一样
struct CalibBoardFindResult {
    bool    bOk = false;        // 20261107 ZJH 找到板（编码板 = 检出且定了身份的角点够 4 个）
    QString strError;           // 20261107 ZJH 没找到的原因：与求解报告 lstFailedReasons 里「第 N 张：」后面那一段同一句
    bool    bRetried = false;   // 20261107 ZJH 圆点板：默认参数没找到、放宽平滑才找到（能用但偏噪 / 偏暗，建议重拍）
    QVector<QPointF> vecPoints;             // 20261107 ZJH 找到的标志点（圆点板）/ 定了身份的角点（编码板），x = 列、y = 行（像素）；没找到为空
    QVector<QVector<QPointF>> vecContours;  // 20261107 ZJH 圆点板的标志点轮廓（每条一个椭圆，x = 列、y = 行）；编码板与没找到时为空
    // 20261107 ZJH 补一句（找到时）：DM 码棋盘格的码坐标口径（含 P 与填的格距不一致）、Halcon 风格圆点板走了哪条路；没有为空
    QString strNote;
    // 20261109 ZJH T4 板不全也能用（只限 Halcon 风格圆点板）：找到的只是看得见的那部分（vecPoints 只装它们），定向三角定了编号
    bool    bPartial = false;
    int     nMissing = 0;                   // 20261109 ZJH 部分找到时缺几个
    QVector<QPointF> vecMissing;            // 20261109 ZJH 部分找到时缺的格位按看得见的点推算的像素（只留落在图内的，x = 列、y = 行）——向导画红叉
    QVector<QPointF> vecCluster;            // 20261109 ZJH 没找到时（无码规则板）最大那片格的点（x = 列、y = 行）——向导用警示色画出来，看得出缺在哪一角
};

// 20261108 ZJH T3：标定板的全部板型（向导 ② 板型下拉同序，数值只在内存里用、不落盘）。
// 前五种照 AlignSim「内参标定板」页的「图案」下拉（src/sim/CalibBoard.h BoardType 同序同名）；HALCON 官方标定板（MVTec 实物板 + .descr / .cpd）AlignSim 里没有，放最后
enum class CalibBoardType {
    Chessboard,         // 20261107 ZJH 棋盘格
    CircleSymmetric,    // 20261107 ZJH 对称圆点（AlignSim「对称圆点」，阵列、无外框）
    CircleAsymmetric,   // 20261107 ZJH 非对称圆点（OpenCV ASYMMETRIC_GRID）
    HalconCircle,       // 20261107 ZJH Halcon 风格圆点板（圆点阵列 + 外框 + 左上角定向三角）
    DmChessboard,       // 20261107 ZJH DM 码棋盘格
    HalconPlate,        // 20261108 ZJH HALCON 官方标定板（实物板 + .descr / .cpd）
};
// 20261108 ZJH 板型的界面名（前五种同 AlignSim 界面字；无码规则板四种与 calibGridBoardTypeName 同一句）
QString calibBoardTypeName(CalibBoardType eType);
// 20261108 ZJH 板型 → 无码规则板的板型（只对棋盘格 / 两种圆点 / Halcon 风格圆点板有意义；*pOk 写是不是这四种之一）
CalibGridBoardType calibGridTypeOf(CalibBoardType eType, bool* pOk = nullptr);
// 20261108 ZJH 无码规则板的板型 → 板型（四种一一对应）
CalibBoardType calibBoardTypeOf(CalibGridBoardType eType);

// 20261108 ZJH T3 认板型的结果（CalibSolver::recognizeBoard 交回）：认出时板型 + 列数 + 行数（DM 码棋盘格没有）+ 按它找那一次的结果
struct CalibBoardRecognition {
    bool    bOk = false;                                // 20261108 ZJH 认出来了（且按认出的板型真找到了板）
    CalibBoardType eType = CalibBoardType::HalconPlate; // 20261108 ZJH 认出的板型（bOk 时作数）
    // 20261108 ZJH 无码规则板四种：板型 + 列数 + 行数 + 反色是图上数 / 判出来的；格距、直径比沿用调用方给的（格距图上量不出，要照板上标称填）
    CalibGridBoardSpec grid;
    // 20261108 ZJH DM 码棋盘格：码里的 P 判为 AlignSim 口径的格距时（码坐标是格坐标、P ≠ 2）就是格距，填上；判不出为 0（照调用方给的格距）
    double  dCodedPitchMm = 0.0;
    CalibBoardFindResult find;                          // 20261108 ZJH 按认出的规格（含上面的格距）找那一次的结果：点数、strNote
    // 20261108 ZJH 图上那块板像是「当前板型」本身（行列数 / 反色不对才没找到）：不推荐换板型，原因照原来的那句（bOk 恒假）
    bool    bLooksLikeCurrent = false;
};

// 20260913 ZJH 实物校验：一段**已知**物理长度量出来偏多少。这是现场验收签字用的那个数
struct CalibLengthCheck {
    bool    bOk = false;  // 20261031 ZJH 校验是否成功
    QString strError;     // 20261031 ZJH 失败原因
    double  dNominalMm = 0.0;       // 20261031 ZJH 标称长度（mm）
    double  dMeasuredMm = 0.0;      // 20261031 ZJH 实测长度（mm）
    double  dDeviationMm = 0.0;     // 实测 − 标称，带符号（偏大还是偏小是两种不同的问题）
    double  dRelative = 0.0;        // 偏差 / 标称
};

// 20261031 ZJH 标定求解器：只有静态函数，不持有状态，输入进去、一个标定表加一份报告出来
class CalibSolver {
public:
    // 20260913 ZJH 比例标定：已知长度 / 它的像素长度。放在这里而不是让调用方自己除，
    // 是为了让「三种模式都从求解器出」这件事在界面侧是一致的，也集中做参数校验。
    // 20261111 ZJH 两层共存（solveScaleXY / solveNPoint 同）：只换 pOut 的映射层，pOut 里已有的内参层原样保留；
    // pOut 有内参层（且去得了畸变）时新映射自动建立在「按内参去畸变后的像素」上，没有内参层就基于原始像素
    static bool solveScale(double dKnownLengthMm, double dPixelLength, CalibTable* pOut, QString* pErr);

    // 20261111 ZJH P1：比例标定的第二种输入——直接填像素当量，X（沿列、横向）/ Y（沿行、纵向）分开，mm/px，都必须是有限正数
    static bool solveScaleXY(double dXMmPerPixel, double dYMmPerPixel, CalibTable* pOut, QString* pErr);

    // 20260913 ZJH N 点标定。薄封装，残差由 CalibTable::setNPoint 自己算
    static bool solveNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective,
                            CalibTable* pOut, QString* pErr);

    // 20260913 ZJH 编码棋盘格标定。板上的点由 CalibCodedBoardDetector 找，之后走 HALCON 的
    // **自定义标定物**（3D 点列表 + 逐图观测），而不是 find_calib_object——后者只认 HALCON 自家的圆点板。
    // 每张图的初始位姿由 vector_to_pose 在起始内参下解出来（HALCON 要求给初值）
    static CalibSolveReport solveCodedBoard(const CalibCodedBoardInput& input, CalibTable* pOut);

    // 20260913 ZJH 标定板标定。**唯一能纠正非线性畸变与像面倾斜的一条路**
    static CalibSolveReport solvePlate(const CalibPlateInput& input, CalibTable* pOut);

    // 20261107 ZJH 单张图找圆点标定板（标定向导采一张就当场找一遍）：起始内参按 setup 与这张图的图幅拼（同 solvePlate），
    // 找板先默认参数、失败按板型放宽平滑再试一次（与 solvePlate 逐张找板是同一个函数）。
    // 参数: strPlateDescr - 板描述文件（.descr / .cpd，可带 ${HALCONROOT}、相对 recipes/）；setup - 镜头型号与起始参数；hoImage - 这张板图
    // 返回: 找到 bOk=true 带标志点与轮廓；型号不认识 / 没给或找不到板描述文件 / 没图 / 没找到板时 bOk=false 并写原因
    static CalibBoardFindResult findPlateOne(const QString& strPlateDescr, const CalibCameraSetup& setup, const HalconCpp::HImage& hoImage);
    // 20261107 ZJH 单张图找编码棋盘格：检测器同 solveCodedBoard，「这张能不能用」的判据也是同一个（检出且角点 ≥ 4）。
    // 参数: spec - 板规格（格距等）；hoImage - 这张板图。返回: 能用 bOk=true 带角点；否则 bOk=false 并写原因
    static CalibBoardFindResult findCodedBoardOne(const CalibCodedBoardSpec& spec, const HalconCpp::HImage& hoImage);

    // 20261107 ZJH 无码规则板标定（棋盘格 / 对称圆点 / 非对称圆点）：逐图 CalibGridBoardDetector 找点、排行列，
    // 再走与编码板同一条自定义标定物路（solveCodedBoard 抽出来的那一段），残差 / 质量评估照旧
    static CalibSolveReport solveGridBoard(const CalibGridBoardInput& input, CalibTable* pOut);
    // 20261107 ZJH 单张图找无码规则板：检测器同 solveGridBoard，「这张能不能用」的判据也是同一个（检出且点数齐；20261109 ZJH T4 Halcon 风格圆点板部分检出也算）。
    // 参数: spec - 板规格；hoImage - 这张板图。返回: 能用 bOk=true 带特征点（行优先，x = 列、y = 行）；否则 bOk=false 并写原因（与求解同一句）
    // 20261107 ZJH Halcon 风格圆点板（HalconCircle）先按 gen_caltab 参数生成 .descr 用 find_calib_object 找（起始内参按 setup 与图幅拼），
    // 找不到再退到检测器的「圆点网格 + 定向三角」；哪条路成了写在 strNote 里。其余板型不看 setup
    static CalibBoardFindResult findGridBoardOne(const CalibGridBoardSpec& spec, const HalconCpp::HImage& hoImage,
                                                 const CalibCameraSetup& setup = CalibCameraSetup());

    // 20261108 ZJH T3 认板型（用户 11-08：板型下拉停在 HALCON 官方板、图是 Halcon 风格圆点板 → #8404 没找到）：按当前板型没找到时，
    // 在「当前板型以外」的板型里找能认出的那种。先用便宜的判据看图上是什么（CalibGridBoardDetector::surveyCircles / surveyChess 数行列），
    // 再按优先序真找一遍（找到才算认出）：
    //   圆点方格网：有定向三角 → Halcon 风格圆点板（带方向，优先）→ 对称圆点；交错：棋盘格（深色方格分得开时会像交错圆点）→ 非对称圆点；
    //   都不是、图里也没有一大簇成格的圆点 → 棋盘格 → DM 码棋盘格（码解得出就是它）。HALCON 官方标定板不试（实物板现场知道买的哪块）。
    // 优先序里先轮到「当前板型」就停：图上那块板就是当前板型（行列数 / 反色填错），不推荐换（bLooksLikeCurrent）。
    // 参数: hoImage - 板图；eCurrent - 当前板型；gridBase - 当前的无码规则板规格（格距 / 直径比沿用）；dCodedPitchMm - 当前 DM 格距；setup - 镜头起始参数（Halcon 风格圆点板用）
    static CalibBoardRecognition recognizeBoard(const HalconCpp::HImage& hoImage, CalibBoardType eCurrent, const CalibGridBoardSpec& gridBase,
                                                double dCodedPitchMm, const CalibCameraSetup& setup);

    // 20260913 ZJH 留出法校验：前 nTrainPoses 张解标定，**剩下的全部**当从没见过的观测去量。
    // 测试图上的板位姿由 vector_to_pose 现场解（内参固定用训练出来的那套）——生产时本来就不知道
    // 工件的位姿，只知道相机的内参，所以这个划分与真实使用方式一致。
    // 误差走的是 CalibTable 的 pixelToWorldMm / worldMmToPixel，与生产**同一条代码路径**，
    // 不另写一套「测试专用」的算法（那样测的就不是要交付的东西了）
    static CalibHoldoutResult holdoutValidate(const CalibPlateInput& input, int nTrainPoses);

    // 20261012 ZJH Q6-T5：单张板图按已有内参算重投影（精度体检第 5 步）。
    // 板描述文件要调用方给全路径（可带 ${HALCONROOT}）：标定只记了文件名（CalibPlateData::strPlateDescr），
    // 编码棋盘格记的是一句描述——它们都不能直接拿来找板。编码棋盘格不走这里（find_calib_object 只认 HALCON 自家的板）
    // 参数: plate - 工位现用的板标定（型号 + 内参 + 图幅）；strPlateDescr - 板描述文件（.descr / .cpd）；hoImage - 新拍的一张板图
    // 返回: 成功 bOk=true 带 RMS；没内参 / 没给板描述文件 / 没图 / 图幅与标定时不同 / 没找到板 / 一个点都换算不了时 bOk=false 并写原因
    static CalibPlateReprojection plateReprojection(const CalibPlateData& plate, const QString& strPlateDescr,
                                                    const HalconCpp::HImage& hoImage);

    // 20260913 ZJH 实物校验：给一段已知物理长度的两个端点像素坐标，报实测与偏差。
    // 走精确档（两端各自映到世界再求距离），不用局部比例近似
    static CalibLengthCheck verifyKnownLength(const abi::ICalibView& calib,
                                              double dRow1, double dCol1, double dRow2, double dCol2,
                                              double dNominalMm);

    // 20260913 ZJH 按型号拼起始内参（数值部分，不含型号字符串）。暴露出来有两个用处：
    // 向导要能预览「我这些数会变成什么」，单元测试要能直接拿它与 HALCON 文档的排布对照
    static QVector<double> startCamPar(const CalibCameraSetup& setup, int nWidth, int nHeight);

    // 20260929 ZJH 平面点（标定板 z 恒 0）解位姿时 vector_to_pose 该用哪一档 Method。
    // 26.05 文档把 Method 按镜头分成两张表：透视面阵用 analytic / iterative / planar_analytic，
    // 远心用 telecentric / telecentric_robust / telecentric_planar / telecentric_planar_robust。
    // 物方远心（首个内参是放大倍率的 6 种，含双侧远心）传 planar_analytic 会报 #1307「第 7 个参数值不对」；
    // 像侧远心与超远心在物方仍是透视投影，照旧用 planar_analytic。
    // 返回: "telecentric_planar" 或 "planar_analytic"；不认识的型号按透视处理（型号合法性由调用方另行校验）
    static QString planarPoseMethodFor(const QString& strCameraType);

    // 20260929 ZJH 把世界平面沿板法线**朝镜头**平移 dLiftMm（mm，朝镜头为正），用于测量面高度补偿。
    // 朝向按位姿自己判，不假设板 z 轴朝哪：HALCON 自家板 z 轴朝板里，编码板取决于码的印法。
    // 判据是板 z 轴与相机系 +z 的夹角——透视与超远心下相机系 +z 都从镜头指向景物
    //（超远心的投影中心在物方、位姿 z 为负，09-29 用 hrun 实测过），物方远心同理。
    // 透视 / 像侧远心 / 超远心还要求挪完的平面**不越过投影中心**（越过了是物理上不可能的输入）；
    // 物方远心没有有限远的投影中心、位姿的 z 平移本就解不出，不做这一条。
    // 参数: vecPose - 7 元位姿（米、度、表示码）；strCameraType - 镜头型号；pOut - 输出挪好的 7 元位姿
    // 返回: 成功 true；失败 false 并在 pErr 写原因（输入非法 / 板面几乎平行于光轴 / 越过投影中心）
    static bool liftPlanePose(const QVector<double>& vecPose, double dLiftMm, const QString& strCameraType,
                              QVector<double>* pOut, QString* pErr);

    // 20260929 ZJH HALCON 标定相关错误码（83xx–84xx，含义照 HErrorDef.h 的原注释）→ 中文原因 + 该怎么办。
    // 不认识的码返回空串，由调用方退回 HALCON 原文
    static QString halconErrorHint(int nCode);
    // 20260929 ZJH 给现场看的一句错误：认识的码出「中文原因（HALCON #码）」，不认识的出「HALCON #码：原文」
    static QString describeHalconError(int nCode, const QString& strHalconMessage);
};

}   // namespace quartz::vision
