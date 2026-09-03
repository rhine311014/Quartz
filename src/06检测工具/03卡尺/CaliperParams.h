#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct Rect2 { double dRow = 256, dCol = 320, dPhi = 0, dLen1 = 100, dLen2 = 10; };
// 20260903 ZJH 卡尺参数（S1 设计 §3.3）：量测矩形（参考图坐标）、边提取参数、取对方式、限值
class CaliperParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    Rect2   roi() const { return m_roi; }
    double  sigma() const { return m_dSigma; }
    double  threshold() const { return m_dThreshold; }
    QString transition() const { return m_strTransition; }
    QString pairSelect() const { return m_strPairSelect; }
    double  min() const { return m_dMin; }
    double  max() const { return m_dMax; }
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    Rect2   m_roi;
    double  m_dSigma = 1.0, m_dThreshold = 20.0;
    QString m_strTransition = QStringLiteral("all"), m_strPairSelect = QStringLiteral("widest");
    double  m_dMin = -1e9, m_dMax = 1e9;
};
}
