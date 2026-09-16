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

enum class CalibWizardMode { Scale, NPoint, Plate };

QString calibWizardModeName(CalibWizardMode mode);   // 比例 / 九点 / 标定板

// 20260915 ZJH 三种模式的输入放一个结构里：向导各页往里填，最后一步一次性交给 solveWizard
struct CalibWizardInput {
    CalibWizardMode mode = CalibWizardMode::Scale;
    // ---- 比例 ----
    double dKnownLengthMm = 0.0;
    double dPixelLength = 0.0;
    // ---- 九点（N 点）----
    QVector<vision::CalibPointPair> vecPoints;
    bool bProjective = false;
    // ---- 标定板 ----
    QStringList              lstImagePaths;   // 多姿态图（至少 3 张）
    QString                  strPlateDescr;   // .descr / .cpd，可带 ${HALCONROOT}
    vision::CalibCameraSetup setup;
    int    nRefPose = 0;
    double dOriginDxMm = 0.0;
    double dOriginDyMm = 0.0;
};

struct CalibWizardOutcome {
    bool                     bOk = false;
    QString                  strError;
    vision::CalibSolveReport report;   // 只有标定板模式有内容
    QStringList              lstSummary;   // 给人看的几行：模式、比例、残差、质量结论、建议、失败图
};

// 20260915 ZJH 标定文件名约定（设计规格 §3.2）：<工位>.calib.json，相对 recipes/。工位名里的路径分隔符换成下划线
QString calibFileFor(const QString& strStation);
double  pixelDistance(double dRow1, double dCol1, double dRow2, double dCol2);
// 20260915 ZJH 求解：读图（标定板模式）→ CalibSolver → 摘要。失败时 strError 说清是哪一步（读不了哪张图、哪个参数不合法）
CalibWizardOutcome solveWizard(const CalibWizardInput& input, vision::CalibTable* pOut);
// 20260915 ZJH 摘要文案（也给「校验」页与已有标定的回显用）。pReport 可空（比例/九点没有求解报告）
QStringList calibSummaryLines(const vision::CalibTable& table, const vision::CalibSolveReport* pReport);

}
