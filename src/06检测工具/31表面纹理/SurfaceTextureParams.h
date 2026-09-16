#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260916 ZJH 三形状共用一个结构，三套字段各存各的（BlobParams.h 定稿版本，逐字照抄）
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");            // rect1 / rect2 / circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;      // rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                      // rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;              // rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;        // circle 的中心与半径
};
// 20260916 ZJH M6e P1 表面纹理（书《Halcon 机器视觉算法原理与编程实战》7.4 / 8.3 / 9.3 / 16.3–16.5）。
// 一个节点管两件事：
//   ① **把背景压掉、让缺陷凸出来**（出一张增强图给下游斑点用）——六档：
//      频域高斯低通 / 高斯差分带通 / 正弦带通（书 16.3–16.5 的三个案例）、Laws 纹理滤波（7.4）、
//      灰度顶帽 / 底帽（8.3）。它们解决的是同一个问题：周期纹理、渐变照明、细小噪点把缺陷淹了。
//   ② **量这一片表面「花不花」**（灰度共生矩阵四特征，书 9.3）——能量 / 相关性 / 局部均匀性 / 对比度，
//      各挂一条判定。书表 9.1 给的方向：花的区域能量低、对比度高；平的区域反之。
class SurfaceTextureParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    QString  mode() const { return m_strMode; }
    double   fftSigma() const { return m_dFftSigma; }
    double   fftSigmaHigh() const { return m_dFftSigmaHigh; }
    double   sinFrequency() const { return m_dSinFrequency; }
    QString  lawsFilter() const { return m_strLawsFilter; }
    int      lawsShift() const { return m_nLawsShift; }
    int      lawsSize() const { return m_nLawsSize; }
    int      seSize() const { return m_nSeSize; }
    bool     postScale() const { return m_bPostScale; }
    ShapeRoi roi() const { return m_roi; }
    int      coocLdGray() const { return m_nCoocLdGray; }
    QString  coocDirection() const { return m_strCoocDirection; }
    double   energyMin() const { return m_dEnergyMin; }
    double   correlationMin() const { return m_dCorrelationMin; }
    double   homogeneityMin() const { return m_dHomogeneityMin; }
    double   contrastMax() const { return m_dContrastMax; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    QString  m_strMode = QStringLiteral("fftLowpass");
    double   m_dFftSigma = 3.0;
    double   m_dFftSigmaHigh = 30.0;
    double   m_dSinFrequency = 0.2;
    QString  m_strLawsFilter = QStringLiteral("el");
    int      m_nLawsShift = 2;
    int      m_nLawsSize = 5;
    int      m_nSeSize = 15;
    bool     m_bPostScale = true;
    ShapeRoi m_roi;
    int      m_nCoocLdGray = 6;
    QString  m_strCoocDirection = QStringLiteral("mean");
    double   m_dEnergyMin = -1e9, m_dCorrelationMin = -1e9, m_dHomogeneityMin = -1e9, m_dContrastMax = 1e9;
};
}   // namespace quartz::tools
