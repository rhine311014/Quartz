#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct DefRect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; };
// 20260916 ZJH M6e P5 形变匹配（书 11.4.5–11.4.7）：一个节点三种模式，用户按「件怎么变」选——
//   local      局部形变：件本身会弯/胀（薄膜、软包、印刷品），结果是位置 + 分数 + **变形后的模型轮廓**（叠加画出来）；
//              HALCON 只回位置不回角度，angle 输出 NaN，base 只有平移
//   planar     透视形变：件是刚性平面、相机斜着看（标签、板卡），结果是**单应矩阵**（hom）+ 分数；
//   descriptor 描述符匹配：纹理丰富、有透视、还要快（自然纹理、印刷图案），Harris 点 + 描述符，结果同样是单应矩阵，
//              分数是内点比例（inlier_ratio, 0..1），与另外两种同一口径
// base 的口径（与形状匹配/NCC 同一条契约「参考图坐标 → 当前图坐标」）：planar/descriptor 是透视变换，下游基准系只吃仿射，
// 于是 base = 单应在**模型区域四角**上的最小二乘仿射逼近（vector_to_hom_mat2d），角度从它取；完整单应另给 hom（9 个数）
class DeformableMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    QString  mode() const { return m_strMode; }
    QString  refImage() const { return m_strRefImage; }
    QString  modelFile() const { return m_strModelFile; }
    int      trainRequest() const { return m_nTrainRequest; }
    DefRect1 modelRoi() const { return m_roi; }
    int      numLevels() const { return m_nNumLevels; }
    double   angleStartDeg() const { return m_dAngleStart; }
    double   angleExtentDeg() const { return m_dAngleExtent; }
    double   angleStepDeg() const { return m_dAngleStep; }
    double   scaleMin() const { return m_dScaleMin; }
    double   scaleMax() const { return m_dScaleMax; }
    int      contrast() const { return m_nContrast; }
    int      minContrast() const { return m_nMinContrast; }
    QString  detector() const { return m_strDetector; }
    double   minScore() const { return m_dMinScore; }
    int      numMatches() const { return m_nNumMatches; }
    double   maxOverlap() const { return m_dMaxOverlap; }
    double   greediness() const { return m_dGreediness; }
    double   scoreMin() const { return m_dScoreMin; }
    int      countMin() const { return m_nCountMin; }
    // 建模输入（模式 + ROI + 建模参数）变了 = 盘上的模型已过期；查找期参数变了不需要重训
    bool modelBuildInputsDiffer(const DeformableMatchParams& o) const {
        return m_strMode != o.m_strMode
            || m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
            || m_nNumLevels != o.m_nNumLevels || m_dAngleStart != o.m_dAngleStart || m_dAngleExtent != o.m_dAngleExtent
            || m_dAngleStep != o.m_dAngleStep || m_dScaleMin != o.m_dScaleMin || m_dScaleMax != o.m_dScaleMax
            || m_nContrast != o.m_nContrast || m_nMinContrast != o.m_nMinContrast || m_strDetector != o.m_strDetector;
    }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    QString  m_strMode = QStringLiteral("local");
    QString  m_strRefImage, m_strModelFile;
    int      m_nTrainRequest = 0;
    DefRect1 m_roi;
    int      m_nNumLevels = 0;                                                   // 0 = auto
    double   m_dAngleStart = -30.0, m_dAngleExtent = 60.0, m_dAngleStep = 0.0;   // 度；step 0 = auto
    double   m_dScaleMin = 0.9, m_dScaleMax = 1.1;                               // 行列同一个范围（各向同性）
    int      m_nContrast = 0, m_nMinContrast = 0;                                // 0 = auto
    QString  m_strDetector = QStringLiteral("harris_binomial");
    double   m_dMinScore = 0.5, m_dMaxOverlap = 0.5, m_dGreediness = 0.9;
    int      m_nNumMatches = 1;
    double   m_dScoreMin = 0.6;
    int      m_nCountMin = 1;
};
}   // namespace quartz::tools
