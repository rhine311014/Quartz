#pragma once
#include "CalibCodedBoard.h"
#include "CalibQuality.h"
#include "ICalibView.h"
#include "CalibTable.h"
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
    QString strCameraType = QStringLiteral("area_scan_division");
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
    QVector<HalconCpp::HImage> vecImages;      // 多姿态图，**至少 3 张**，推荐 10–15 张
    CalibCameraSetup           setup;
    // 20260913 ZJH 拿哪一张的板位姿当「世界平面」。缺省第 0 张。
    // 这一张就定义了生产时的工件平面——现场应当把板**平放在工件所在的那个平面上**再拍这一张
    int    nRefPoseIndex = 0;
    // 20260913 ZJH 世界原点相对板原点的平移（mm）。板原点在板中心，而现场往往要以某个角或某个基准孔为原点
    double dOriginDxMm = 0.0;
    double dOriginDyMm = 0.0;
};

// 20260913 ZJH 求解报告。**失败也要能说清为什么**：标定失败在现场是家常便饭（板没拍全、反光、
// 姿态太单一），只回一个 false 会让人无从下手，所以逐张记下哪几张没检出
struct CalibSolveReport {
    bool         bOk = false;
    QString      strError;
    int          nUsedPoses = 0;        // 成功检出标定板的张数
    QVector<int> vecFailedImages;       // 没检出的图序号（0 基），给向导逐张标红用
    // 20260913 ZJH calibrate_cameras 自己返回的重投影误差（px）。HALCON 文档的经验值：
    // 与 0.1 px 相差很远就说明标定没做好（图质量差、姿态不够、板本身不准）
    double        dHalconErrorPx = 0.0;
    CalibResidual residual;             // 用**最终落盘的那套模型**回算的残差，见 CalibSolver.cpp 的说明
    // 20260913 ZJH M5-T2 Q1：质量评估（内参不确定度 + 覆盖度 + 姿态多样性 + 建议）。
    // 只有解算成功时才有内容；它回答的是「这套标定能保证多少」，与上面那个「拟合得多好」的残差不是一回事
    CalibQualityReport quality;
    // 20260913 ZJH 编码棋盘格模式下逐图的检测结果（圆点板模式恒为空）。
    // 现场排障最先看的就是它：哪张图几个码、几个角点、格距对不对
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
    CalibCodedBoardSpec        board;
    CalibCameraSetup           setup;
    int    nRefPoseIndex = 0;
    double dOriginDxMm = 0.0;
    double dOriginDyMm = 0.0;
};

struct CalibHoldoutResult {
    bool    bOk = false;
    QString strError;
    int     nTrainPoses = 0;
    int     nTestPoses = 0;
    int     nTestPoints = 0;
    double  dFitRmsPx = 0.0;        // 训练集上 calibrate_cameras 给的重投影（拟合残差）
    double  dHoldoutRmsPx = 0.0;    // 留出集上的重投影误差（**这才是精度**）
    double  dHoldoutMaxPx = 0.0;
    double  dHoldoutRmsMm = 0.0;    // 留出集上的世界坐标误差
    double  dHoldoutMaxMm = 0.0;
};

// 20260913 ZJH 实物校验：一段**已知**物理长度量出来偏多少。这是现场验收签字用的那个数
struct CalibLengthCheck {
    bool    bOk = false;
    QString strError;
    double  dNominalMm = 0.0;
    double  dMeasuredMm = 0.0;
    double  dDeviationMm = 0.0;     // 实测 − 标称，带符号（偏大还是偏小是两种不同的问题）
    double  dRelative = 0.0;        // 偏差 / 标称
};

class CalibSolver {
public:
    // 20260913 ZJH 比例标定：已知长度 / 它的像素长度。放在这里而不是让调用方自己除，
    // 是为了让「三种模式都从求解器出」这件事在界面侧是一致的，也集中做参数校验
    static bool solveScale(double dKnownLengthMm, double dPixelLength, CalibTable* pOut, QString* pErr);

    // 20260913 ZJH N 点标定。薄封装，残差由 CalibTable::setNPoint 自己算
    static bool solveNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective,
                            CalibTable* pOut, QString* pErr);

    // 20260913 ZJH 编码棋盘格标定。板上的点由 CalibCodedBoardDetector 找，之后走 HALCON 的
    // **自定义标定物**（3D 点列表 + 逐图观测），而不是 find_calib_object——后者只认 HALCON 自家的圆点板。
    // 每张图的初始位姿由 vector_to_pose 在起始内参下解出来（HALCON 要求给初值）
    static CalibSolveReport solveCodedBoard(const CalibCodedBoardInput& input, CalibTable* pOut);

    // 20260913 ZJH 标定板标定。**唯一能纠正非线性畸变与像面倾斜的一条路**
    static CalibSolveReport solvePlate(const CalibPlateInput& input, CalibTable* pOut);

    // 20260913 ZJH 留出法校验：前 nTrainPoses 张解标定，**剩下的全部**当从没见过的观测去量。
    // 测试图上的板位姿由 vector_to_pose 现场解（内参固定用训练出来的那套）——生产时本来就不知道
    // 工件的位姿，只知道相机的内参，所以这个划分与真实使用方式一致。
    // 误差走的是 CalibTable 的 pixelToWorldMm / worldMmToPixel，与生产**同一条代码路径**，
    // 不另写一套「测试专用」的算法（那样测的就不是要交付的东西了）
    static CalibHoldoutResult holdoutValidate(const CalibPlateInput& input, int nTrainPoses);

    // 20260913 ZJH 实物校验：给一段已知物理长度的两个端点像素坐标，报实测与偏差。
    // 走精确档（两端各自映到世界再求距离），不用局部比例近似
    static CalibLengthCheck verifyKnownLength(const abi::ICalibView& calib,
                                              double dRow1, double dCol1, double dRow2, double dCol2,
                                              double dNominalMm);

    // 20260913 ZJH 按型号拼起始内参（数值部分，不含型号字符串）。暴露出来有两个用处：
    // 向导要能预览「我这些数会变成什么」，单元测试要能直接拿它与 HALCON 文档的排布对照
    static QVector<double> startCamPar(const CalibCameraSetup& setup, int nWidth, int nHeight);
};

}   // namespace quartz::vision
