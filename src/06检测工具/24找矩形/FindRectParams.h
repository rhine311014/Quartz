#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6b 找矩形（缺口存档 A-11）。metrology 骨架与找圆/找椭圆同构，
// 换成 add_metrology_object_rectangle2_measure：沿期望矩形的四条边布量测扇区，一次拟合出
// 中心、角度与两个边长。
//
// 与「四个拟合直线节点 + 几何运算求交」的分工：那条路能得到四个角点，但四条边是**各自独立**
// 拟合的，拟合出来的四边形不保证是矩形（对边可能不平行）；本节点是把矩形当成一个整体约束去拟合，
// 出来的边长与角度才是「这个零件的」边长与角度。要量矩形本身就用这个，要量某一条边或求某个角点，
// 用拟合直线 / 找顶点。
//
// 角度判定用「参考角 + 容差」而不是上下限：角度是循环量，线性窗口在 ±90° 环绕点必然留盲区，
// 裁定与推导见 ToolHelpers.h 的 angularDiffDeg 注释。
struct RectRoi { double dRow = 200, dCol = 200, dPhi = 0, dLen1 = 80, dLen2 = 50; };

class FindRectParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    RectRoi roi() const { return m_roi; }
    double  measureLength1() const { return m_dLen1; }
    double  measureLength2() const { return m_dLen2; }
    int     numMeasures() const { return m_nNumMeasures; }
    double  sigma() const { return m_dSigma; }
    double  threshold() const { return m_dThreshold; }
    QString transition() const { return m_strTransition; }
    double  minScore() const { return m_dMinScore; }
    double  distanceThreshold() const { return m_dDistanceThreshold; }
    int     randSeed() const { return m_nRandSeed; }
    QString interpolation() const { return m_strInterpolation; }

    double  widthMin() const { return m_dWidthMin; }
    double  widthMax() const { return m_dWidthMax; }
    double  heightMin() const { return m_dHeightMin; }
    double  heightMax() const { return m_dHeightMax; }
    double  angleTol() const { return m_dAngleTol; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    RectRoi m_roi;
    double  m_dLen1 = 20.0, m_dLen2 = 5.0;
    int     m_nNumMeasures = 30;
    double  m_dSigma = 1.0, m_dThreshold = 20.0;
    QString m_strTransition = QStringLiteral("all");
    double  m_dMinScore = 0.5, m_dDistanceThreshold = 3.5;
    int     m_nRandSeed = 42;
    QString m_strInterpolation = QStringLiteral("bilinear");
    // 20260913 ZJH 哨兵纪律：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵
    double  m_dWidthMin = -1e9, m_dWidthMax = 1e9;
    double  m_dHeightMin = -1e9, m_dHeightMax = 1e9;
    // 20260913 ZJH 角度容差（度），1e9 = 不判。参考角不另设参数：**期望 ROI 的角度就是参考角**——
    // 示教时把框摆正在零件上，那个角度天然就是"应该是多少"，再让用户抄一遍只会抄错
    double  m_dAngleTol = 1e9;
};

}   // namespace quartz::tools
