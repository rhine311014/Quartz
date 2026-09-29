#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260916 ZJH 三形状共用一个结构，三套字段各存各的（BlobParams.h 定稿版本，逐字照抄）
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;
    double  dRow2 = 100, dCol2 = 100;
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;
    double  dRowC = 100, dColC = 100, dRadius = 40;
};
// 20260916 ZJH M6e P2 划痕（书 10.2.3 lines_gauss / 16.2 布料划痕）。
// 找的是**线状**缺陷——划痕、裂纹、拉丝、跳线——这是与既有两个缺陷节点不同的第三种形状：
//   轮廓缺陷：实测轮廓偏离理想几何多少（缺口/毛刺，挂在一条已知的边上）；
//   斑点：一片面积（污点、气泡，靠灰度分割）；
//   划痕：**细长**，面积小得分割不出来，但长度长得一眼可见。lines_gauss 用二阶导找「脊线」，
//   天然对细长结构敏感，且给出亚像素中心线与线宽——斑点那条路对它是盲的。
class ScratchLinesParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    ShapeRoi roi() const { return m_roi; }
    QString  lightDark() const { return m_strLightDark; }
    double   sigma() const { return m_dSigma; }
    double   lowThresh() const { return m_dLow; }
    double   highThresh() const { return m_dHigh; }
    bool     extractWidth() const { return m_bExtractWidth; }
    QString  lineModel() const { return m_strLineModel; }
    bool     completeJunctions() const { return m_bCompleteJunctions; }
    double   minLength() const { return m_dMinLength; }
    double   maxLength() const { return m_dMaxLength; }
    int      maxOverlay() const { return m_nMaxOverlay; }
    int      timeoutMs() const { return m_nTimeoutMs; }   // 20260929 ZJH lines_gauss 单帧上限（毫秒）；0 = 自动（10 s 兜底）
    double   countMax() const { return m_dCountMax; }
    double   lengthMax() const { return m_dLengthMax; }
    double   totalLengthMax() const { return m_dTotalLengthMax; }
    double   widthMax() const { return m_dWidthMax; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    ShapeRoi m_roi;
    QString  m_strLightDark = QStringLiteral("dark");
    double   m_dSigma = 1.5;
    double   m_dLow = 3.0, m_dHigh = 8.0;
    bool     m_bExtractWidth = true;
    QString  m_strLineModel = QStringLiteral("bar-shaped");
    bool     m_bCompleteJunctions = true;
    double   m_dMinLength = 20.0, m_dMaxLength = 1e9;
    int      m_nMaxOverlay = 100;
    int      m_nTimeoutMs = 0;   // 20260929 ZJH 0 = 自动（10 秒兜底）
    double   m_dCountMax = 1e9, m_dLengthMax = 1e9, m_dTotalLengthMax = 1e9, m_dWidthMax = 1e9;
};
}   // namespace quartz::tools
