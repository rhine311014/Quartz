#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct CircleRoi { double dRow = 256, dCol = 320, dRadius = 40; };
// 20260903 ZJH 找圆参数（S1 设计 §3.4）：metrology 圆量测
class FindCircleParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString   imageFrom() const { return m_strImageFrom; }
    CircleRoi roi() const { return m_roi; }
    double    measureLength1() const { return m_dLen1; }
    double    measureLength2() const { return m_dLen2; }
    int       numMeasures() const { return m_nNumMeasures; }
    double    threshold() const { return m_dThreshold; }
    QString   transition() const { return m_strTransition; }
    double    minScore() const { return m_dMinScore; }
    double    diameterMin() const { return m_dDiameterMin; }
    double    diameterMax() const { return m_dDiameterMax; }
    // 20260910 ZJH T2 P1 Task4：AddMetrologyObjectCircleMeasure 的 MeasureSigma 位置参数（不再写死 1.0）
    double    sigma() const { return m_dSigma; }
    // 20260910 ZJH GenParam "distance_threshold"：RANSAC 判内点的最大距离，HALCON 缺省 3.5
    double    distanceThreshold() const { return m_dDistanceThreshold; }
    // 20260910 ZJH GenParam "rand_seed"：RANSAC 随机种子，HALCON 缺省 42，固定后同参数复算结果逐位一致
    int       randSeed() const { return m_nRandSeed; }
    // 20260912 ZJH A2-T3：GenParam "measure_interpolation"，缺省 bilinear（精度依据见 .cpp 的 ip 注释）
    QString  interpolation() const { return m_strInterpolation; }
    // 20260912 ZJH A2-T4：弧-弦修正开关（缺省开）。量测框切向半宽 L 在圆周上平均的是弦而非弧，
    // 半径被系统性拉小 L²/(6R)；理由与实测标度律见 .cpp 的 ac 注释
    bool     arcCorrection() const { return m_bArcCorrection; }
    // 20260913 ZJH M6b / A-18 形位公差：圆度上限（1e9 = 不判）。定义与取值口径见 .cpp 的 rd 注释
    double   roundnessMax() const { return m_dRoundnessMax; }
private:
    QString   m_strImageFrom = QStringLiteral("图像源.image");
    CircleRoi m_roi;
    double    m_dLen1 = 20.0, m_dLen2 = 5.0;
    int       m_nNumMeasures = 30;
    double    m_dThreshold = 20.0;
    QString   m_strTransition = QStringLiteral("all");
    double    m_dMinScore = 0.5;
    double    m_dDiameterMin = -1e9, m_dDiameterMax = 1e9;
    // 20260910 ZJH 缺省与 HALCON 算子缺省逐一对齐（measure_sigma=1.0 与旧写死值相同、distance_threshold=3.5、
    // rand_seed=42）：老配方没有这三个键时，validate() 缺省填入，结果与升级前逐位不变
    double    m_dSigma = 1.0, m_dDistanceThreshold = 3.5;
    int       m_nRandSeed = 42;
    QString  m_strInterpolation = QStringLiteral("bilinear");   // 20260912 ZJH A2-T3
    bool     m_bArcCorrection = true;                           // 20260912 ZJH A2-T4
    // 20260913 ZJH A-18：哨兵，varMin/varMax 必须原样等于它，否则两级 validate 会静默钳掉
    double   m_dRoundnessMax = 1e9;
};
}
