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
private:
    QString   m_strImageFrom = QStringLiteral("图像源.image");
    CircleRoi m_roi;
    double    m_dLen1 = 20.0, m_dLen2 = 5.0;
    int       m_nNumMeasures = 30;
    double    m_dThreshold = 20.0;
    QString   m_strTransition = QStringLiteral("all");
    double    m_dMinScore = 0.5;
    double    m_dDiameterMin = -1e9, m_dDiameterMax = 1e9;
};
}
