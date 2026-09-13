#pragma once
#include "CalibTable.h"
#include <QString>
#include <QStringList>
#include <QVector>
#include <HalconCpp.h>

namespace quartz::vision {

// ============================================================================
// 20260913 ZJH M5-T2 Q1 标定质量评估（设计规格
// docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md）。
//
// **它回答的是「这套标定能保证多少微米、我凭什么信它」，不是「拟合得多好」。**
//
// M5-T1 只能给一个重投影误差。那个数有三处不够：
//   ① 它是**拟合残差**，不是精度。参数多了残差自然小——多项式永远比除式好看，哪怕在过拟合。
//      拿残差当精度，等于拿「考卷是自己出的」当成绩。
//   ② 它不说**是哪里**不确定。焦距估得准不准、主点跑没跑偏、畸变系数是真解出来的还是噪声，
//      三者对读数的影响完全不同。
//   ③ 它不告诉人**怎么改进**。标定不好时现场要的是「再拍几张、把板斜过来」这种可执行的话。
//
// 于是本文件给三样东西，都从观测数据直接算得出，不需要额外硬件：
//   · 每个内参的标准差（HALCON 的 params_deviations），按槽位表配上人看得懂的名字；
//   · 观测的**覆盖度**与**姿态多样性**——标定失败最常见的两个原因都不是算法问题，是图没拍够样；
//   · 一句人话的结论 + 具体到动作的改进建议。
//
// 留出法校验（把一部分姿态留着当"没见过的观测"去量）在 CalibSolver 里，那是 Q2。
// ============================================================================

// 20260913 ZJH 一个内参的不确定度。报**相对**不确定度而不是裸 σ：焦距的 σ 是 1e-6 m 量级、
// 主点的 σ 是 0.1 px 量级，两个裸数并排放着没人读得懂，除以各自的量值才可比
struct CalibParamUncertainty {
    CamParSlot slot = CamParSlot::Focus;
    QString    strName;        // 「焦距」「主点列 Cx」这类中文名，界面直接显示
    double     dValue = 0.0;   // 估计值（HALCON 原始单位：长度是米、角度是度、主点是像素）
    double     dSigma = 0.0;   // 标准差，同单位
    // 20260913 ZJH σ/|值|。值接近 0 的参数（畸变系数起始就是 0，解出来也可能很小）没有相对量可言，
    // 此时置 NaN 而不是除出一个巨大的数——那种数会让界面上一片红，掩盖真正有问题的参数
    double     dRelative = 0.0;
    bool       bEstimated = true;   // 文档里标 * 的固定参数（多数型号的 Sy）不参与估计，σ 恒 0
};

// 20260913 ZJH 观测的分布情况。两个数各自对应一种典型的坏样本
struct CalibCoverage {
    // 20260913 ZJH 全部姿态的标记点在图像平面上的并集，取凸包面积 / 图面积。
    // 「怕拍不全总把板摆正中」的后果是边缘畸变**根本没有观测**，外插出去的读数没有依据
    double dHullRatio = 0.0;
    int    nCornerQuadrantsHit = 0;   // 四个边角区各有没有点（0–4）。中间铺满而四角全空是最典型的坏样本
    int    nTotalPoints = 0;
    int    nPoseCount = 0;
    // 20260913 ZJH 各姿态的板法向与光轴夹角（度）。看**分布**不看均值：
    // 全部 < 5° 就是「所有姿态都摆正了」，那时焦距与工作距离在数学上分不开
    //（同一组观测既能解释成"镜头长、离得远"也能解释成"镜头短、离得近"），焦距的 σ 会大得离谱
    double dTiltMinDeg = 0.0;
    double dTiltMaxDeg = 0.0;
    double dTiltSpreadDeg = 0.0;      // max − min，就是「姿态多样性」这一项的判据
};

// 20260913 ZJH 总评。bUsable 是给界面一个红/绿灯，lstAdvice 才是现场真正要看的东西
struct CalibQualityReport {
    bool                          bValid = false;
    QString                       strError;
    double                        dReprojectionPx = 0.0;   // HALCON 的重投影误差，照实带着
    QVector<CalibParamUncertainty> vecUncertainty;
    CalibCoverage                 coverage;
    bool                          bUsable = false;
    QString                       strVerdict;              // 一句人话
    QStringList                   lstAdvice;               // 具体到动作的改进建议，可能为空
};

// 20260913 ZJH 从一次已完成的标定里把质量报告读出来。要传 HCalibData 而不是 CalibTable——
// 不确定度与逐姿态观测只在标定句柄里有，落进 calib.json 的只是最终参数。
// 所以本函数只在**刚解完**的那一刻能调，由 CalibSolver 在 solvePlate 末尾顺手取。
// 重投影误差单独当参数传进来而不在这里查：它是 calibrate_cameras 的**返回值**，调用方本来就拿在手上，
// 再去句柄里翻一遍只是多一处会写错的地方
CalibQualityReport calibAssessQuality(const HalconCpp::HCalibData& calibData,
                                      const QString& strCameraType,
                                      int nImageWidth, int nImageHeight,
                                      const QVector<int>& vecPoseIndices,
                                      double dReprojectionPx);

// 20260913 ZJH 槽位 → 中文名。界面与报告共用一份，不各写各的
QString calibSlotName(CamParSlot slot);

}   // namespace quartz::vision
