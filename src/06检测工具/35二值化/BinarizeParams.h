#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision，它有独立的二值化节点）：把一张灰度图变成**二值图**，
// 并把前景面积/占比作为读数输出。
//
// **与斑点节点的分工**：斑点也做分割，但它的产物是「一个个斑点的个数/面积/位置」，分割只是它内部的一步；
// 本节点的产物是**一张图**（下游把 imageFrom 指过来接着用）与整块前景的统计。现场真正需要它的场合有两类：
//   · 二值图要喂给下游（形态学、差分比对、轮廓提取都吃二值图），而不是只想数斑点；
//   · 只关心"黑/白占多少"（涂胶覆盖率、印刷有无、料位高低），一个数就判完，不必逐斑点统计。
//
// 四种阈值方式，覆盖 XXVision 的 BinaryThreshold + AdaptiveThreshold 两个节点：
//   · fixed（固定阈值）—— 最快，光照稳定时首选；
//   · otsu（大津法）—— 直方图双峰时自动取谷底，光照整体明暗变化能扛；
//   * dynamic（动态阈值）—— 与局部均值比（HALCON dyn_threshold），照明不均、渐变背景用它；
//   · range（灰度区间）—— 取 [下限, 上限] 之间的像素，专治"只要中间那一档灰度"（如既不要黑底也不要高光）。
//
// 极性（light/dark）决定谁是前景：亮件暗底选 light，反之选 dark。与斑点节点的同名参数一个口径。
class BinarizeParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString method() const { return m_strMethod; }
    QString polarity() const { return m_strPolarity; }
    double  threshold() const { return m_dThreshold; }
    double  grayMin() const { return m_dGrayMin; }
    double  grayMax() const { return m_dGrayMax; }
    int     maskSize() const { return m_nMaskSize; }
    double  dynOffset() const { return m_dDynOffset; }
    double  openRadius() const { return m_dOpenRadius; }
    double  closeRadius() const { return m_dCloseRadius; }
    double  ratioMin() const { return m_dRatioMin; }
    double  ratioMax() const { return m_dRatioMax; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strMethod = QStringLiteral("fixed");
    QString m_strPolarity = QStringLiteral("light");
    double  m_dThreshold = 128.0;
    double  m_dGrayMin = 0.0, m_dGrayMax = 255.0;
    int     m_nMaskSize = 15;
    double  m_dDynOffset = 15.0;
    double  m_dOpenRadius = 0.0, m_dCloseRadius = 0.0;
    double  m_dRatioMin = -1e9, m_dRatioMax = 1e9;
};

}   // namespace quartz::tools
