#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct NccRect1 { double dR1 = 0, dC1 = 0, dR2 = 100, dC2 = 100; };
// 20260916 ZJH M6e P4 灰度相关匹配（书 11.1.2 / 11.4.2，缺口存档 A-07）。
// 与形状匹配的分野（书表 11.1 说得最准）：形状匹配靠边缘梯度，**失焦、轻微形变、纹理复杂**的件上边缘一糊就没了；
// NCC 拿整块灰度做归一化互相关，对线性光照变化不敏感、对糊的图仍能找到。代价是不抗尺度缩放、不抗遮挡、不抗大旋转。
// 书的经验：尺寸会缩放选形状匹配；尺寸几乎不变但形状会轻微改变、或图容易糊，选 NCC。
//
// 训练/资产链路与差分比对同一套（递增计数器 + <stem>.ncm/<stem>.model.json + 先写 .tmp 再改名），不照抄形状匹配那套
// 带摘要与三份资产的重版本：NCC 模型只有一个文件、建模参数四个，摘要那层在这里是空转。
class NccMatchParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    QString  refImage() const { return m_strRefImage; }
    QString  modelFile() const { return m_strModelFile; }
    int      trainRequest() const { return m_nTrainRequest; }
    NccRect1 modelRoi() const { return m_roi; }
    int      numLevels() const { return m_nNumLevels; }
    double   angleStartDeg() const { return m_dAngleStart; }
    double   angleExtentDeg() const { return m_dAngleExtent; }
    double   angleStepDeg() const { return m_dAngleStep; }
    QString  metric() const { return m_strMetric; }
    double   minScore() const { return m_dMinScore; }
    int      numMatches() const { return m_nNumMatches; }
    bool     perInstance() const { return m_bPerInstance; }   // 20260928 ZJH ⑤b 逐个检测（引擎读参数展开区；算子自己据此在只找到一个时也标序号「#1」，P3a）
    // 20260928 ZJH ⑤b P5b 固定穴位（设计修订 v2 R9 / R11）：示教的穴位（JSON [{r,c}]，参考系坐标；空 = 变长模式）、
    // 容差（参考系像素，0 = 自动 = 相邻穴最小间距的一半）、示教时的模型指纹（模型改过时体检提醒重新示教）。三个都藏着，由「穴位」页写
    QString  cavities() const { return m_strCavities; }
    double   cavityTol() const { return m_dCavityTol; }
    QString  cavityFp() const { return m_strCavityFp; }
    double   maxOverlap() const { return m_dMaxOverlap; }
    QString  subpixel() const { return m_strSubpixel; }
    double   scoreMin() const { return m_dScoreMin; }
    int      countMin() const { return m_nCountMin; }
    // 20260928 ZJH HALCON 优化段 2：三个查找期参数（都不是建模输入，改了不用重训）
    QString  searchMode() const { return m_strSearchMode; }   // full = 整幅；roi = 只在 searchRoi 内找
    NccRect1 searchRoi() const { return m_searchRoi; }        // 搜索区域（参考图坐标，运行时跟随上游基准系）
    int      timeoutMs() const { return m_nTimeoutMs; }       // 单帧查找上限（毫秒）；0 = 自动（10 s 兜底）
    // 建模输入（ROI + 四个建模参数）变了 = 磁盘上的模型已过期；查找期参数变了不需要重训
    bool modelBuildInputsDiffer(const NccMatchParams& o) const {
        return m_roi.dR1 != o.m_roi.dR1 || m_roi.dC1 != o.m_roi.dC1 || m_roi.dR2 != o.m_roi.dR2 || m_roi.dC2 != o.m_roi.dC2
            || m_nNumLevels != o.m_nNumLevels || m_dAngleStart != o.m_dAngleStart || m_dAngleExtent != o.m_dAngleExtent
            || m_dAngleStep != o.m_dAngleStep || m_strMetric != o.m_strMetric;
    }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    QString  m_strRefImage, m_strModelFile;
    int      m_nTrainRequest = 0;
    NccRect1 m_roi;
    int      m_nNumLevels = 0;                 // 0 = auto
    double   m_dAngleStart = -30.0, m_dAngleExtent = 60.0, m_dAngleStep = 0.0;   // 度；step 0 = auto
    QString  m_strMetric = QStringLiteral("use_polarity");
    double   m_dMinScore = 0.5, m_dMaxOverlap = 0.5;
    int      m_nNumMatches = 1;
    bool     m_bPerInstance = false;   // 20260928 ZJH ⑤b 逐个检测
    QString  m_strCavities;            // 20260928 ZJH ⑤b P5b：示教的穴位（空 = 变长模式）
    double   m_dCavityTol = 0.0;       // 穴位容差（0 = 自动）
    QString  m_strCavityFp;            // 示教时的模型指纹
    QString  m_strSubpixel = QStringLiteral("true");
    double   m_dScoreMin = 0.7;
    int      m_nCountMin = 1;
    QString  m_strSearchMode = QStringLiteral("full");   // 20260928 ZJH 段 2：缺省整幅 = 老配方缺键时的行为逐位不变
    NccRect1 m_searchRoi;                                 // 20260928 ZJH 段 2：缺省 (0,0)-(100,100)，与参数规格缺省一致
    int      m_nTimeoutMs = 0;                            // 20260928 ZJH 段 2：0 = 自动，查找侧按 10 s 兜底下发
};
}   // namespace quartz::tools
