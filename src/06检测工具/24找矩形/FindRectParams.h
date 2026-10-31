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

// 20261031 ZJH 找矩形的参数：规格声明、校验后写进成员、方案 JSON 存取
class FindRectParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，不跑也能问）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写入：失败时成员不动、pErr 带原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写进方案 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从方案 JSON 恢复（走 fromSet 同一套校验）

    QString imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键
    RectRoi roi() const { return m_roi; }                 // 20261031 ZJH 期望矩形（参考坐标系）
    double  measureLength1() const { return m_dLen1; }    // 20261031 ZJH 量测半长（垂直于边）
    double  measureLength2() const { return m_dLen2; }    // 20261031 ZJH 量测半宽（沿边方向）
    int     numMeasures() const { return m_nNumMeasures; }  // 20261031 ZJH 四条边合计的扇区个数
    double  sigma() const { return m_dSigma; }              // 20261031 ZJH 提边平滑 σ
    double  threshold() const { return m_dThreshold; }      // 20261031 ZJH 边幅值阈值
    QString transition() const { return m_strTransition; }  // 20261031 ZJH 边极性：all / positive / negative
    double  minScore() const { return m_dMinScore; }        // 20261031 ZJH 拟合分数下限
    double  distanceThreshold() const { return m_dDistanceThreshold; }  // 20261031 ZJH RANSAC 距离阈值（px）
    int     randSeed() const { return m_nRandSeed; }                    // 20261031 ZJH RANSAC 随机种子
    QString interpolation() const { return m_strInterpolation; }        // 20261031 ZJH 量测插值方式

    double  widthMin() const { return m_dWidthMin; }                    // 20261031 ZJH 判定：边长1下限（沿 ROI 角度方向那条边）
    double  widthMax() const { return m_dWidthMax; }                    // 20261031 ZJH 判定：边长1上限
    double  heightMin() const { return m_dHeightMin; }                  // 20261031 ZJH 判定：边长2下限（垂直方向那条边）
    double  heightMax() const { return m_dHeightMax; }                  // 20261031 ZJH 判定：边长2上限
    double  angleTol() const { return m_dAngleTol; }                    // 20261031 ZJH 判定：角度容差（度），1e9 = 不判

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");               // 20261031 ZJH 缺省读图像源的原图
    RectRoi m_roi;  // 20261031 ZJH 期望矩形，缺省值见结构体
    double  m_dLen1 = 20.0, m_dLen2 = 5.0;  // 20261031 ZJH 量测半长 / 半宽（px）
    int     m_nNumMeasures = 30;            // 20261031 ZJH 四条边合计的扇区个数
    double  m_dSigma = 1.0, m_dThreshold = 20.0;  // 20261031 ZJH 平滑 σ / 边幅值阈值
    QString m_strTransition = QStringLiteral("all");  // 20261031 ZJH 边极性，缺省两种都认
    double  m_dMinScore = 0.5, m_dDistanceThreshold = 3.5;  // 20261031 ZJH 拟合分数下限 / RANSAC 距离阈值
    int     m_nRandSeed = 42;                     // 20261031 ZJH RANSAC 随机种子
    QString m_strInterpolation = QStringLiteral("bilinear");  // 20261031 ZJH 量测插值，缺省双线性
    // 20260913 ZJH 哨兵纪律：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵
    double  m_dWidthMin = -1e9, m_dWidthMax = 1e9;
    double  m_dHeightMin = -1e9, m_dHeightMax = 1e9;          // 20261031 ZJH 边长2上下限，缺省不限
    // 20260913 ZJH 角度容差（度），1e9 = 不判。参考角不另设参数：**期望 ROI 的角度就是参考角**——
    // 示教时把框摆正在零件上，那个角度天然就是"应该是多少"，再让用户抄一遍只会抄错
    double  m_dAngleTol = 1e9;
};

}   // namespace quartz::tools
