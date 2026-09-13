#pragma once
#include "CalibQuality.h"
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
};

class CalibSolver {
public:
    // 20260913 ZJH 比例标定：已知长度 / 它的像素长度。放在这里而不是让调用方自己除，
    // 是为了让「三种模式都从求解器出」这件事在界面侧是一致的，也集中做参数校验
    static bool solveScale(double dKnownLengthMm, double dPixelLength, CalibTable* pOut, QString* pErr);

    // 20260913 ZJH N 点标定。薄封装，残差由 CalibTable::setNPoint 自己算
    static bool solveNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective,
                            CalibTable* pOut, QString* pErr);

    // 20260913 ZJH 标定板标定。**唯一能纠正非线性畸变与像面倾斜的一条路**
    static CalibSolveReport solvePlate(const CalibPlateInput& input, CalibTable* pOut);

    // 20260913 ZJH 按型号拼起始内参（数值部分，不含型号字符串）。暴露出来有两个用处：
    // 向导要能预览「我这些数会变成什么」，单元测试要能直接拿它与 HALCON 文档的排布对照
    static QVector<double> startCamPar(const CalibCameraSetup& setup, int nWidth, int nHeight);
};

}   // namespace quartz::vision
