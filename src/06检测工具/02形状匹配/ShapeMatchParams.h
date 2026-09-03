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
    // 20260904 ZJH 终审 C1：原来一个 modelInputsDiffer 把两类完全不同的变化混在一起，applyParams 只能一视同仁地
    // 「作废模型 → 重新 loadModel」，于是改了模型区域也会把**按旧区域训出来的**那份 .shm 原样读回来，
    // 而 run() 的参考原点又取的是**新区域**中心 —— base 就带上两个中心之差的常量平移，一声不吭，下游 ROI 全体偏移。
    // 所以拆成两个谓词，各自对应一种正确处置：
    // ① 模型来源（refImage / modelFile / trainRequest）变了 = 磁盘上换了一份模型，重新读它是对的；
    // ② 建模输入（modelRoi 四角 / numLevels / contrast）变了 = 磁盘上那份已经过期，只能重训或作废，绝不许 loadModel
    bool modelSourceDiffers(const ShapeMatchParams& other) const;
    bool modelBuildInputsDiffer(const ShapeMatchParams& other) const;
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
