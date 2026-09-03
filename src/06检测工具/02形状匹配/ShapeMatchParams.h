#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260903 ZJH 形状匹配参数（S1 设计 §3.2）。ROI rect1 存成四个 double；角度对外是度
struct Rect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; double centerRow() const { return (dR1 + dR2) / 2.0; } double centerCol() const { return (dC1 + dC2) / 2.0; } };
class ShapeMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    QString refImage() const { return m_strRefImage; }
    QString modelFile() const { return m_strModelFile; }
    int     trainRequest() const { return m_nTrainRequest; }
    Rect1   modelRoi() const { return m_roi; }
    double  minScore() const { return m_dMinScore; }
    double  angleStartDeg() const { return m_dAngleStart; }
    double  angleExtentDeg() const { return m_dAngleExtent; }
    double  maxOverlap() const { return m_dMaxOverlap; }
    int     numLevels() const { return m_nNumLevels; }
    int     contrast() const { return m_nContrast; }
    double  greediness() const { return m_dGreediness; }
    QString subpixel() const { return m_strSubpixel; }
    double  scoreMin() const { return m_dScoreMin; }
    // 20260903 ZJH 建模相关键（ROI、参考图、模型文件、专家层建模参数）是否与另一份不同：applyParams 用它决定要不要重建
    bool modelInputsDiffer(const ShapeMatchParams& other) const;
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strRefImage, m_strModelFile;
    int     m_nTrainRequest = 0;
    Rect1   m_roi;
    double  m_dMinScore = 0.5, m_dAngleStart = -180.0, m_dAngleExtent = 360.0, m_dMaxOverlap = 0.5;
    int     m_nNumLevels = 0, m_nContrast = 0;
    double  m_dGreediness = 0.9;
    QString m_strSubpixel = QStringLiteral("least_squares");
    double  m_dScoreMin = 0.7;
};
}
