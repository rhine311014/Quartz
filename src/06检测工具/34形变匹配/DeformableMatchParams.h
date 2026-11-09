#pragma once
#include "ModelBox.h"   // 20261109 ZJH R1：模型框的两种存法（老四键 / rect2 五键），口径只此一份
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20261031 ZJH 轴对齐矩形：左上角（dR1 行、dC1 列）到右下角（dR2 行、dC2 列），像素坐标，缺省 0..100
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
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，全部实例共用一份）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验值集并写进成员，失败时带回原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进 JSON（存盘用）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回参数
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键（节点.字段）
    QString  mode() const { return m_strMode; }                // 20261031 ZJH 形变类型：local / planar / descriptor
    QString  refImage() const { return m_strRefImage; }        // 20261031 ZJH 参考图路径（训练用）
    QString  modelFile() const { return m_strModelFile; }      // 20261031 ZJH 模型文件路径（落盘用）
    int      trainRequest() const { return m_nTrainRequest; }  // 20261031 ZJH 训练计数：递增一次重训一次
    abi::ModelBox modelRoi() const { return m_roi; }           // 20261031 ZJH 模型区域（参考图上的模板框；20261109 ZJH R1：能转，见 ModelBox.h）
    int      numLevels() const { return m_nNumLevels; }        // 20261031 ZJH 金字塔层数，0 为自动
    double   angleStartDeg() const { return m_dAngleStart; }   // 20261031 ZJH 起始角（度）
    double   angleExtentDeg() const { return m_dAngleExtent; }  // 20261031 ZJH 角度范围（度）
    double   angleStepDeg() const { return m_dAngleStep; }      // 20261031 ZJH 角度步长（度），0 为自动
    double   scaleMin() const { return m_dScaleMin; }           // 20261031 ZJH 行方向最小缩放
    double   scaleMax() const { return m_dScaleMax; }           // 20261031 ZJH 行方向最大缩放
    int      contrast() const { return m_nContrast; }           // 20261031 ZJH 模板边缘对比度，0 为自动
    int      minContrast() const { return m_nMinContrast; }     // 20261031 ZJH 查找时的最低对比度，0 为自动
    QString  detector() const { return m_strDetector; }         // 20261031 ZJH 描述符模式的角点检测器
    double   minScore() const { return m_dMinScore; }           // 20261031 ZJH 最低分数：低于它的候选不报
    int      numMatches() const { return m_nNumMatches; }     // 20261031 ZJH 查找个数，0 为找全部
    bool     perInstance() const { return m_bPerInstance; }   // 20260928 ZJH ⑤b 逐个检测（引擎读参数展开区；算子自己据此在只找到一个时也标序号「#1」，P3a）
    // 20260928 ZJH ⑤b P5b 固定穴位（设计修订 v2 R9 / R11）：示教的穴位（JSON [{r,c}]，参考系坐标；空 = 变长模式）、
    // 容差（参考系像素，0 = 自动 = 相邻穴最小间距的一半）、示教时的模型指纹（模型改过时体检提醒重新示教）。三个都藏着，由「穴位」页写
    QString  cavities() const { return m_strCavities; }
    double   cavityTol() const { return m_dCavityTol; }  // 20261031 ZJH 穴位容差（参考系像素，0 为自动）
    QString  cavityFp() const { return m_strCavityFp; }  // 20261031 ZJH 穴位示教时的模型指纹
    // 20260922 ZJH 列方向缩放单独成键（此前行列共用 scaleMin/scaleMax，用户想关也关不掉）。
    // HALCON 文档原话：「ScaleCMin and ScaleCMax should be set to 1.0. The search is then performed
    // with isotropic scaling only, **which is much faster**.」缺省 1.0/1.0 = 各向同性 = 快档
    double   scaleColMin() const { return m_dScaleColMin; }
    double   scaleColMax() const { return m_dScaleColMax; }  // 20261031 ZJH 列方向最大缩放
    // 20260922 ZJH 搜索范围（与形状匹配同一套语义）：full = 整幅；roi = 只在框里找
    QString  searchMode() const { return m_strSearchMode; }
    DefRect1 searchRoi() const { return m_searchRoi; }       // 20261031 ZJH 搜索区域（搜索范围为 roi 时用）
    double   maxOverlap() const { return m_dMaxOverlap; }    // 20261031 ZJH 最大重叠：实例重叠超过它只留一个
    double   greediness() const { return m_dGreediness; }    // 20261031 ZJH 贪婪度：越高越快、越容易漏
    double   scoreMin() const { return m_dScoreMin; }        // 20261031 ZJH 判定：分数下限
    int      countMin() const { return m_nCountMin; }        // 20261031 ZJH 判定：个数下限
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
        // 20261031 ZJH 任一建模输入不同就返回真：模式、模型区域、层数、角度步长、两个最小缩放、两个对比度、角点检测器
        return m_strMode != o.m_strMode
            || m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
            // 20261109 ZJH R1：转角与旋转框的中心 / 半长也是建模输入
            || m_roi.dPhi != o.m_roi.dPhi || m_roi.dRow != o.m_roi.dRow || m_roi.dCol != o.m_roi.dCol || m_roi.dLen1 != o.m_roi.dLen1 || m_roi.dLen2 != o.m_roi.dLen2
            || m_nNumLevels != o.m_nNumLevels
            || m_dAngleStep != o.m_dAngleStep
            || m_dScaleMin != o.m_dScaleMin || m_dScaleColMin != o.m_dScaleColMin
            || m_nContrast != o.m_nContrast || m_nMinContrast != o.m_nMinContrast || m_strDetector != o.m_strDetector;
    }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");  // 20261031 ZJH 输入图键，缺省接图像源的输出图
    QString  m_strMode = QStringLiteral("local");           // 20261031 ZJH 形变类型，缺省局部形变
    QString  m_strRefImage, m_strModelFile;                 // 20261031 ZJH 参考图路径、模型文件路径（空串表示没给）
    int      m_nTrainRequest = 0;  // 20261031 ZJH 训练计数
    abi::ModelBox m_roi;           // 20261031 ZJH 模型区域（20261109 ZJH R1：能转）
    int      m_nNumLevels = 0;                                                   // 0 = auto
    double   m_dAngleStart = -30.0, m_dAngleExtent = 60.0, m_dAngleStep = 0.0;   // 度；step 0 = auto
    double   m_dScaleMin = 0.9, m_dScaleMax = 1.1;                               // **行**方向缩放范围
    double   m_dScaleColMin = 1.0, m_dScaleColMax = 1.0;                         // 20260922 ZJH **列**方向；1.0/1.0 = 各向同性（快）
    QString  m_strSearchMode = QStringLiteral("full");                           // 20260922 ZJH full / roi
    DefRect1 m_searchRoi;  // 20261031 ZJH 搜索区域
    int      m_nContrast = 0, m_nMinContrast = 0;                                // 0 = auto
    QString  m_strDetector = QStringLiteral("harris_binomial");                  // 20261031 ZJH 角点检测器，缺省 Harris 二项式
    double   m_dMinScore = 0.5, m_dMaxOverlap = 0.5, m_dGreediness = 0.9;        // 20261031 ZJH 最低分数、最大重叠、贪婪度
    int      m_nNumMatches = 1;        // 20261031 ZJH 查找个数，缺省找 1 个
    bool     m_bPerInstance = false;   // 20260928 ZJH ⑤b 逐个检测
    QString  m_strCavities;            // 20260928 ZJH ⑤b P5b：示教的穴位（空 = 变长模式）
    double   m_dCavityTol = 0.0;       // 穴位容差（0 = 自动）
    QString  m_strCavityFp;            // 示教时的模型指纹
    double   m_dScoreMin = 0.6;        // 20261031 ZJH 判定：分数下限
    int      m_nCountMin = 1;          // 20261031 ZJH 判定：个数下限
};
}   // namespace quartz::tools
