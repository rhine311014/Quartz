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
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，进程内只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写进成员，被拒时成员一个不动
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 把当前参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，走同一套校验
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键（节点.字段）
    QString  mode() const { return m_strMode; }                // 20261031 ZJH 增强档位（off 只量特征）
    double   fftSigma() const { return m_dFftSigma; }          // 20261031 ZJH 低通 σ（差分带通里的窄高斯）
    double   fftSigmaHigh() const { return m_dFftSigmaHigh; }  // 20261031 ZJH 差分带通里宽高斯的 σ
    double   sinFrequency() const { return m_dSinFrequency; }  // 20261031 ZJH 正弦带通的峰值频率（0 到 1）
    QString  lawsFilter() const { return m_strLawsFilter; }    // 20261031 ZJH Laws 滤波器名（两个字母）
    int      lawsShift() const { return m_nLawsShift; }        // 20261031 ZJH Laws 输出右移的位数
    int      lawsSize() const { return m_nLawsSize; }          // 20261031 ZJH Laws 核尺寸（3、5、7）
    int      seSize() const { return m_nSeSize; }              // 20261031 ZJH 顶帽、底帽的圆盘结构元直径
    bool     postScale() const { return m_bPostScale; }        // 20261031 ZJH 是否按本帧极值拉满 0 到 255
    ShapeRoi roi() const { return m_roi; }                     // 20261031 ZJH 纹理特征区域（参考图坐标，三种形状）
    int      coocLdGray() const { return m_nCoocLdGray; }      // 20261031 ZJH 共生矩阵灰度级数的指数（2 的 n 次方级）
    QString  coocDirection() const { return m_strCoocDirection; }  // 20261031 ZJH 共生矩阵的邻接方向
    double   energyMin() const { return m_dEnergyMin; }            // 20261031 ZJH 能量下限（判定）
    double   correlationMin() const { return m_dCorrelationMin; }  // 20261031 ZJH 相关性下限（判定）
    double   homogeneityMin() const { return m_dHomogeneityMin; }  // 20261031 ZJH 均匀性下限（判定）
    double   contrastMax() const { return m_dContrastMax; }        // 20261031 ZJH 对比度上限（判定）
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");         // 20261031 ZJH 输入图键，缺省接图像源
    QString  m_strMode = QStringLiteral("fftLowpass");             // 20261031 ZJH 缺省频域高斯低通
    double   m_dFftSigma = 3.0;  // 20261031 ZJH 低通 σ 缺省 3
    double   m_dFftSigmaHigh = 30.0;  // 20261031 ZJH 宽高斯 σ 缺省 30
    double   m_dSinFrequency = 0.2;   // 20261031 ZJH 正弦带通频率缺省 0.2
    QString  m_strLawsFilter = QStringLiteral("el");  // 20261031 ZJH Laws 缺省 el
    int      m_nLawsShift = 2;                        // 20261031 ZJH 右移缺省 2 位
    int      m_nLawsSize = 5;         // 20261031 ZJH 核尺寸缺省 5
    int      m_nSeSize = 15;          // 20261031 ZJH 结构元直径缺省 15
    bool     m_bPostScale = true;     // 20261031 ZJH 缺省拉满量程
    ShapeRoi m_roi;                   // 20261031 ZJH 特征区域，缺省矩形
    int      m_nCoocLdGray = 6;       // 20261031 ZJH 缺省 2 的 6 次方 = 64 级
    QString  m_strCoocDirection = QStringLiteral("mean");  // 20261031 ZJH 缺省四向平均
    // 20261031 ZJH 四条判定缺省都不判（哨兵）
    double   m_dEnergyMin = -1e9, m_dCorrelationMin = -1e9, m_dHomogeneityMin = -1e9, m_dContrastMax = 1e9;
};
}   // namespace quartz::tools
