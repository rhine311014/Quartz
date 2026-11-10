#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 直线区域只有 rect2 一种形状（中心 + 方向 + 沿线半长 + 垂直半宽），不需要 C4 的三形状归一
struct Rect2Roi { double dRow = 100, dCol = 100, dPhi = 0, dLen1 = 60, dLen2 = 20; };
// 20260905 ZJH 拟合直线参数（T1 设计 §5.3）：metrology 直线量测，产出线段两端点、角度、长度
class FitLineParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验参数集并做跨键检查，通过后写进成员
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 恢复，走同一条校验
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键
    Rect2Roi roi() const { return m_roi; }                     // 20261031 ZJH 期望直线所在的旋转矩形
    double   measureWidth() const { return m_dMeasureWidth; }  // 20261031 ZJH 量测区沿线切向的半宽
    int      numMeasures() const { return m_nNumMeasures; }    // 20261031 ZJH 沿线布置的量测区个数
    double   threshold() const { return m_dThreshold; }           // 20261031 ZJH 边幅值阈值，也是速度的主开关
    bool     outputProfile() const { return m_bOutputProfile; }   // 20260922 ZJH 见 FitLineParams.cpp 那段注释
    // 20261110 ZJH 用户 11-10「找到的线要能选择显示拟合点，显示直线还是线段」：只管叠加怎么画，不改量测结果
    bool     showPoints() const { return m_bShowPoints; }           // 画不画各量测点（每点一个小叉）
    bool     drawFullLine() const { return m_strLineDisplay == QLatin1String("line"); }   // 真 = 画成贯穿整幅图的直线；假 = 两端点之间的线段
    QString  transition() const { return m_strTransition; }       // 20261031 ZJH 边极性：all / positive / negative
    double   minScore() const { return m_dMinScore; }             // 20261031 ZJH 拟合分数下限，低于它判拟合失败
    // 20260905 ZJH 评审修复轮 1：angleMin/angleMax（线性区间）换成 angleRef/angleTol（参考角+容差）——
    // phi 是循环量（无向直线模 180° 同一条），线性区间在归一化的环绕点（±90°）必然留盲区，
    // 见 FitLineTool.cpp 里 angularDiffDeg() 的注释与本文件外的评审记录
    double   angleRef() const { return m_dAngleRef; }
    double   angleTol() const { return m_dAngleTol; }  // 20261031 ZJH 角度容差，1e9 表示不判
    // 20260910 ZJH T2 P1 Task4：AddMetrologyObjectLineMeasure 的 MeasureSigma 位置参数（不再写死 1.0）
    double   sigma() const { return m_dSigma; }
    // 20260910 ZJH GenParam "distance_threshold"：RANSAC 判内点的最大距离，HALCON 缺省 3.5
    double   distanceThreshold() const { return m_dDistanceThreshold; }
    // 20260910 ZJH GenParam "rand_seed"：RANSAC 随机种子，HALCON 缺省 42，固定后同参数复算结果逐位一致
    int      randSeed() const { return m_nRandSeed; }
    // 20260912 ZJH A2-T3：GenParam "measure_interpolation"，缺省 bilinear（精度依据见 .cpp 的 ip 注释）
    QString  interpolation() const { return m_strInterpolation; }
    // 20260913 ZJH M6b / A-18 形位公差：直线度上限（1e9 = 不判）。定义与取值口径见 .cpp 的 st 注释
    double   straightnessMax() const { return m_dStraightnessMax; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");  // 20261031 ZJH 输入图键，缺省接图像源
    Rect2Roi m_roi;  // 20261031 ZJH 直线区域
    double   m_dMeasureWidth = 5.0;      // 20261031 ZJH 切向半宽缺省 5 px
    int      m_nNumMeasures = 30;        // 20261031 ZJH 缺省 30 个量测区
    double   m_dThreshold = 20.0;        // 20261031 ZJH 边幅值阈值缺省 20
    bool     m_bOutputProfile = false;   // 20260922 ZJH 输出幅值曲线（缺省关）
    bool     m_bShowPoints = true;                              // 20261110 ZJH 画量测点
    QString  m_strLineDisplay = QStringLiteral("segment");       // 20261110 ZJH 线的画法：segment / line
    QString  m_strTransition = QStringLiteral("all");  // 20261031 ZJH 缺省两种极性都收
    double   m_dMinScore = 0.5;                        // 20261031 ZJH 拟合分数下限缺省 0.5
    double   m_dAngleRef = 0.0, m_dAngleTol = 1e9;     // 20261031 ZJH 参考角 0°，容差缺省不判
    // 20260910 ZJH 缺省与 HALCON 算子缺省逐一对齐（measure_sigma=1.0 与旧写死值相同、distance_threshold=3.5、
    // rand_seed=42）：老配方没有这三个键时，validate() 缺省填入，结果与升级前逐位不变
    double   m_dSigma = 1.0, m_dDistanceThreshold = 3.5;
    int      m_nRandSeed = 42;  // 20261031 ZJH RANSAC 随机种子，与 HALCON 缺省一致
    QString  m_strInterpolation = QStringLiteral("bilinear");   // 20260912 ZJH A2-T3
    // 20260913 ZJH A-18：哨兵，varMin/varMax 必须原样等于它，否则两级 validate 会静默钳掉
    double   m_dStraightnessMax = 1e9;
};
}
