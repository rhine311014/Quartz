#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260916 ZJH 三形状共用一个结构，三套字段各存各的（BlobParams.h 定稿版本，逐字照抄）
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");  // 20261031 ZJH 当前形状：rect1、rect2、circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;  // 20261031 ZJH rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                  // 20261031 ZJH rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;          // 20261031 ZJH rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;    // 20261031 ZJH circle 的中心与半径
};
// 20260916 ZJH M6e P2 划痕（书 10.2.3 lines_gauss / 16.2 布料划痕）。
// 找的是**线状**缺陷——划痕、裂纹、拉丝、跳线——这是与既有两个缺陷节点不同的第三种形状：
//   轮廓缺陷：实测轮廓偏离理想几何多少（缺口/毛刺，挂在一条已知的边上）；
//   斑点：一片面积（污点、气泡，靠灰度分割）；
//   划痕：**细长**，面积小得分割不出来，但长度长得一眼可见。lines_gauss 用二阶导找「脊线」，
//   天然对细长结构敏感，且给出亚像素中心线与线宽——斑点那条路对它是盲的。
class ScratchLinesParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，进程内只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写进成员，被拒时成员一个不动
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 把当前参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，走同一套校验
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键（节点.字段）
    ShapeRoi roi() const { return m_roi; }                     // 20261031 ZJH 检测区域（参考图坐标，三种形状）
    QString  lightDark() const { return m_strLightDark; }      // 20261031 ZJH 线的极性：dark 暗线、light 亮线
    double   sigma() const { return m_dSigma; }                // 20261031 ZJH 平滑 σ
    double   lowThresh() const { return m_dLow; }              // 20261031 ZJH 滞后阈值的低档
    double   highThresh() const { return m_dHigh; }            // 20261031 ZJH 滞后阈值的高档
    bool     extractWidth() const { return m_bExtractWidth; }  // 20261031 ZJH 是否量线宽
    QString  lineModel() const { return m_strLineModel; }      // 20261031 ZJH 线形模型（只在量线宽时起作用）
    bool     completeJunctions() const { return m_bCompleteJunctions; }  // 20261031 ZJH 是否在交叉处补接断开的线
    double   minLength() const { return m_dMinLength; }                  // 20261031 ZJH 最短长度，更短的不算划痕
    double   maxLength() const { return m_dMaxLength; }                  // 20261031 ZJH 最长长度，更长的不算
    int      maxOverlay() const { return m_nMaxOverlay; }                // 20261031 ZJH 叠加里最多画几条线
    int      timeoutMs() const { return m_nTimeoutMs; }   // 20260929 ZJH lines_gauss 单帧上限（毫秒）；0 = 自动（10 s 兜底）
    double   countMax() const { return m_dCountMax; }     // 20261031 ZJH 条数上限（判定）
    double   lengthMax() const { return m_dLengthMax; }   // 20261031 ZJH 最长划痕上限（判定）
    double   totalLengthMax() const { return m_dTotalLengthMax; }  // 20261031 ZJH 总长度上限（判定）
    double   widthMax() const { return m_dWidthMax; }              // 20261031 ZJH 最宽划痕上限（判定）
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");         // 20261031 ZJH 输入图键，缺省接图像源
    ShapeRoi m_roi;  // 20261031 ZJH 检测区域，缺省矩形
    QString  m_strLightDark = QStringLiteral("dark");              // 20261031 ZJH 缺省找暗线
    double   m_dSigma = 1.5;  // 20261031 ZJH 平滑 σ 缺省 1.5
    double   m_dLow = 3.0, m_dHigh = 8.0;  // 20261031 ZJH 滞后阈值缺省 3 与 8
    bool     m_bExtractWidth = true;       // 20261031 ZJH 缺省量线宽
    QString  m_strLineModel = QStringLiteral("bar-shaped");  // 20261031 ZJH 缺省条形模型
    bool     m_bCompleteJunctions = true;                    // 20261031 ZJH 缺省补接断点
    double   m_dMinLength = 20.0, m_dMaxLength = 1e9;        // 20261031 ZJH 最短 20 px，最长不限
    int      m_nMaxOverlay = 100;  // 20261031 ZJH 叠加上限缺省 100
    int      m_nTimeoutMs = 0;   // 20260929 ZJH 0 = 自动（10 秒兜底）
    double   m_dCountMax = 1e9, m_dLengthMax = 1e9, m_dTotalLengthMax = 1e9, m_dWidthMax = 1e9;  // 20261031 ZJH 四条判定缺省都不判（哨兵）
};
}   // namespace quartz::tools
