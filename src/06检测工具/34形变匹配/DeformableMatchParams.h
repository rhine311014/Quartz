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
    bool     perInstance() const { return m_bPerInstance; }   // 20260928 ZJH ⑤b 逐个检测（引擎读参数展开区；算子自己据此在只找到一个时也标序号「#1」，P3a）
    // 20260928 ZJH ⑤b P5b 固定穴位（设计修订 v2 R9 / R11）：示教的穴位（JSON [{r,c}]，参考系坐标；空 = 变长模式）、
    // 容差（参考系像素，0 = 自动 = 相邻穴最小间距的一半）、示教时的模型指纹（模型改过时体检提醒重新示教）。三个都藏着，由「穴位」页写
    QString  cavities() const { return m_strCavities; }
    double   cavityTol() const { return m_dCavityTol; }
    QString  cavityFp() const { return m_strCavityFp; }
    // 20260922 ZJH 列方向缩放单独成键（此前行列共用 scaleMin/scaleMax，用户想关也关不掉）。
    // HALCON 文档原话：「ScaleCMin and ScaleCMax should be set to 1.0. The search is then performed
    // with isotropic scaling only, **which is much faster**.」缺省 1.0/1.0 = 各向同性 = 快档
    double   scaleColMin() const { return m_dScaleColMin; }
    double   scaleColMax() const { return m_dScaleColMax; }
    // 20260922 ZJH 搜索范围（与形状匹配同一套语义）：full = 整幅；roi = 只在框里找
    QString  searchMode() const { return m_strSearchMode; }
    DefRect1 searchRoi() const { return m_searchRoi; }
    double   maxOverlap() const { return m_dMaxOverlap; }
    double   greediness() const { return m_dGreediness; }
    double   scoreMin() const { return m_dScoreMin; }
    int      countMin() const { return m_nCountMin; }
    // 建模输入（模式 + ROI + 建模参数）变了 = 盘上的模型已过期；查找期参数变了不需要重训
    //
    // 20260922 ZJH **去掉了 angleStart / angleExtent / scaleMax 三个**——它们根本不是建模输入。
    // HALCON 文档在 create_local_deformable_model / create_planar_uncalib_deformable_model 的参数表里
    // 对 AngleStart / AngleExtent / ScaleRMax / ScaleCMax 四项逐条写着「This parameter is not used」：
    // 范围是在 **find_\* 时**给的，create 期只吃 NumLevels / AngleStep / ScaleRMin / ScaleRStep /
    // ScaleCMin / ScaleCStep / Optimization / Metric / Contrast / MinContrast。
    // 原先把它们算作建模输入的后果不是报错，而是**白付一次完整重训**：
    // 用户只想收窄角度窗来提速（纯查找期的事），却被强制重新建模一遍。
    // 与之对称，scaleMin / scaleColMin **留着**——那两个 create 期真的在用。
    bool modelBuildInputsDiffer(const DeformableMatchParams& o) const {
        return m_strMode != o.m_strMode
            || m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
            || m_nNumLevels != o.m_nNumLevels
            || m_dAngleStep != o.m_dAngleStep
            || m_dScaleMin != o.m_dScaleMin || m_dScaleColMin != o.m_dScaleColMin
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
    double   m_dScaleMin = 0.9, m_dScaleMax = 1.1;                               // **行**方向缩放范围
    double   m_dScaleColMin = 1.0, m_dScaleColMax = 1.0;                         // 20260922 ZJH **列**方向；1.0/1.0 = 各向同性（快）
    QString  m_strSearchMode = QStringLiteral("full");                           // 20260922 ZJH full / roi
    DefRect1 m_searchRoi;
    int      m_nContrast = 0, m_nMinContrast = 0;                                // 0 = auto
    QString  m_strDetector = QStringLiteral("harris_binomial");
    double   m_dMinScore = 0.5, m_dMaxOverlap = 0.5, m_dGreediness = 0.9;
    int      m_nNumMatches = 1;
    bool     m_bPerInstance = false;   // 20260928 ZJH ⑤b 逐个检测
    QString  m_strCavities;            // 20260928 ZJH ⑤b P5b：示教的穴位（空 = 变长模式）
    double   m_dCavityTol = 0.0;       // 穴位容差（0 = 自动）
    QString  m_strCavityFp;            // 示教时的模型指纹
    double   m_dScoreMin = 0.6;
    int      m_nCountMin = 1;
};
}   // namespace quartz::tools
