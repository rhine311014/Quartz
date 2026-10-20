// 20261021 ZJH Q16a-P3（设计 R3，取舍 A-e）：点集拟合的参数——吃上游节点的 rows / cols 两个同轴列表，拟合圆或直线（MERLIC Fit Circle / Fit Segment）
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::tools {

// 20260903 ZJH 参数声明与「ParamSet 到成员」的映射单独一对文件（06检测工具 README 的分工）：算法文件里不出现字符串键
class FitPointsParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString pointsFrom() const { return m_strPointsFrom; }   // 20261021 ZJH 上游节点名（读它的 rows / cols）
    bool    isCircle() const { return m_strShape != QLatin1String("line"); }   // 20261021 ZJH 拟合圆（否则直线）
    QString circleMethod() const { return m_strCircleMethod; }   // 20261021 ZJH fit_circle_contour_xld 的 Algorithm
    QString lineMethod() const { return m_strLineMethod; }       // 20261021 ZJH fit_line_contour_xld 的 Algorithm
    double  clipFactor() const { return m_dClipFactor; }         // 20261021 ZJH 鲁棒法的剔除系数（ClippingFactor）
    int     minPoints() const { return m_nMinPoints; }           // 20261021 ZJH 至少几个点才拟合
    double  countMin() const { return m_dCountMin; }             // 20261021 ZJH 判定：点数
    double  countMax() const { return m_dCountMax; }
    double  diameterMin() const { return m_dDiameterMin; }       // 20261021 ZJH 判定：直径（只拟合圆时；同找圆，评审 B-M7）
    double  diameterMax() const { return m_dDiameterMax; }
    double  rmsMax() const { return m_dRmsMax; }                 // 20261021 ZJH 判定：残差 RMS 上限（键按来源字段 rms 起名，评审 B-I1）
private:
    QString m_strPointsFrom = QStringLiteral("斑点");            // 20261021 ZJH 与 specs() 缺省一致
    QString m_strShape = QStringLiteral("circle");
    QString m_strCircleMethod = QStringLiteral("geometric");
    QString m_strLineMethod = QStringLiteral("regression");
    double  m_dClipFactor = 2.0;
    int     m_nMinPoints = 2;
    double  m_dCountMin = -1e9, m_dCountMax = 1e9;
    double  m_dDiameterMin = -1e9, m_dDiameterMax = 1e9;
    double  m_dRmsMax = 1e9;
};

}
