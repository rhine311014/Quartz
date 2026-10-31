#pragma once
// 20260915 ZJH M5-T2（标定页向导 O-10）：向导的非界面部分——三种模式的输入结构、求解入口、结果摘要文案、文件名约定。
// 标定线（09-13）已交付 CalibTable / CalibSolver / 残差 / 质量报告，本层只把它们串成"向导要的那几步"，不另写算法。
// 不含 QWidget：TestCalibWizardLogic.cpp 用 HALCON 自带资产把三种模式各走一遍（"一次性驱动走通三种模式"的验收就是它）
#include "CalibSolver.h"
#include "CalibTable.h"

#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20260929 ZJH 讲义精读 P1 段 5：加编码棋盘格模式（生产板 BH-CF240 就是这种板，此前求解器有、向导没有入口）。
// 加在**末尾**：向导按枚举值当输入页下标用，插在中间会让已有三种模式错页
enum class CalibWizardMode { Scale, NPoint, Plate, CodedBoard };

QString calibWizardModeName(CalibWizardMode mode);   // 比例 / 九点 / 标定板 / 编码棋盘格

// 20260915 ZJH 三种模式的输入放一个结构里：向导各页往里填，最后一步一次性交给 solveWizard
struct CalibWizardInput {
    CalibWizardMode mode = CalibWizardMode::Scale;  // 20261031 ZJH 当前选的模式，决定求解时读下面哪一组字段
    // ---- 比例 ----
    double dKnownLengthMm = 0.0;
    double dPixelLength = 0.0;                      // 20261031 ZJH 已知长度在图上量出来的像素长度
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
double  pixelDistance(double dRow1, double dCol1, double dRow2, double dCol2);  // 20261031 ZJH 两个像素点之间的直线距离（像素），比例模式与实物校验量两点长度用
// 20260915 ZJH 求解：读图（标定板模式）→ CalibSolver → 摘要。失败时 strError 说清是哪一步（读不了哪张图、哪个参数不合法）
CalibWizardOutcome solveWizard(const CalibWizardInput& input, vision::CalibTable* pOut);
// 20260915 ZJH 摘要文案（也给「校验」页与已有标定的回显用）。pReport 可空（比例/九点没有求解报告）
QStringList calibSummaryLines(const vision::CalibTable& table, const vision::CalibSolveReport* pReport);

}
