#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6a 预处理（缺口存档 A-01）。产出一张**处理过的图**放进结果表，下游算子把 imageFrom
// 指到这里就用上了；原图原样留在上游，随时可以对照。
//
// 形态上是一条**定序流水**，六段，每段可关：
//   ① 帧平均  ② 阴影校正  ③ 去噪  ④ 增强  ⑤ 灰度形态学  ⑥ 灰度映射（20261021 ZJH Q16c：反相 / 增益偏移 / 转 8 位，放最后——映射改的是灰度口径，前面五段都按原始口径调参）
// 为什么定序而不是像计划里写的「可串多步的步骤列表」：
//   · 顺序不是自由的，物理上有对错。帧平均必须在最前——它作用在**原始帧**上，放在滤波之后等于
//     把已经抹平过的数据再平均一遍，白白多一次模糊；阴影校正（低频）要在去噪（高频）之前，
//     两者作用的频段不同、互不干扰，反过来则会把校正引入的边界效应一起糊开；增强必须在去噪之后，
//     否则等于把噪声一起放大；形态学放最后，作用在已经干净的图上。把这条物理顺序固定下来，
//     等于消掉一整类「参数都对但顺序摆错」的现场故障。
//   · 定序之后每一个参数都是一等的 ParamSpec：属性面板今天就能渲染，带提示、带范围、带依赖显隐；
//     而一个 JSON 文本步骤列表这些全都没有，校验也只能整块解析、报错报不到具体哪一步。
// 真需要非常规顺序时，串两个预处理节点即可——这比给所有人一个容易摆错的自由列表划算。
//
// 帧平均是**唯一由我们自己写内核**的一段（quartz::foundation::simd），理由见 simd/Kernels.h：
// 它有跨帧状态（一个 uint32 累加器），HALCON 没有对应算子。其余四段一律交给 HALCON——
// 那些滤波它自己已经向量化且多线程，自研只会更慢还更容易错。
class PreprocessParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    // 20260913 ZJH 1 = 关（每帧原样出图）；≥2 = 攒够这么多帧出一张平均图
    int     frameAvg() const { return m_nFrameAvg; }
    QString shading() const { return m_strShading; }
    int     shadingMask() const { return m_nShadingMask; }
    double  shadingFactor() const { return m_dShadingFactor; }
    QString denoise() const { return m_strDenoise; }
    int     denoiseMask() const { return m_nDenoiseMask; }
    int     gaussSize() const { return m_nGaussSize; }
    QString enhance() const { return m_strEnhance; }
    int     enhanceMask() const { return m_nEnhanceMask; }
    double  enhanceFactor() const { return m_dEnhanceFactor; }
    QString morph() const { return m_strMorph; }
    int     morphMask() const { return m_nMorphMask; }
    // 20261021 ZJH Q16c-P4（设计 R4）：⑥ 灰度映射
    QString grayMap() const { return m_strGrayMap; }         // off / invert / gainOffset / byteScaled / byteClipped / range8
    double  gain() const { return m_dGain; }                 // 增益（0.2–5）
    double  offset() const { return m_dOffset; }             // 偏移（−255–255）
    QString rangeSource() const { return m_strRangeSource; } // 20261021 ZJH Q16c 评审 B-4：image（整幅里量，缺省）/ roi（区域里量）/ fixed（指定）
    double  rangeR1() const { return m_dRangeR1; }           // 量区间的区域（rect1）
    double  rangeC1() const { return m_dRangeC1; }
    double  rangeR2() const { return m_dRangeR2; }
    double  rangeC2() const { return m_dRangeC2; }
    double  rangeMin() const { return m_dRangeMin; }         // 指定区间
    double  rangeMax() const { return m_dRangeMax; }
    double  rangeExpand() const { return m_dRangeExpand; }   // 外扩（%）

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    int     m_nFrameAvg = 1;
    QString m_strShading = QStringLiteral("off");
    int     m_nShadingMask = 101;
    double  m_dShadingFactor = 1.0;
    QString m_strDenoise = QStringLiteral("off");
    int     m_nDenoiseMask = 5;
    int     m_nGaussSize = 5;
    QString m_strEnhance = QStringLiteral("off");
    int     m_nEnhanceMask = 7;
    double  m_dEnhanceFactor = 1.0;
    QString m_strGrayMap = QStringLiteral("off");   // 20261021 ZJH Q16c-P4 ⑥（缺省同 specs()）
    double  m_dGain = 1.0, m_dOffset = 0.0;
    QString m_strRangeSource = QStringLiteral("image");
    double  m_dRangeR1 = 0.0, m_dRangeC1 = 0.0, m_dRangeR2 = 100.0, m_dRangeC2 = 100.0;
    double  m_dRangeMin = 0.0, m_dRangeMax = 4095.0, m_dRangeExpand = 0.0;
    QString m_strMorph = QStringLiteral("off");
    int     m_nMorphMask = 5;
};

}   // namespace quartz::tools
