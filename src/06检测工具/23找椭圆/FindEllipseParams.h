#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6b 找椭圆（缺口存档 A-11）。与找圆同一套 metrology 骨架，换成
// add_metrology_object_ellipse_measure：沿期望椭圆布量测扇区、每个扇区量一条边、再拟合椭圆。
//
// 为什么单独一个节点而不是给找圆加个开关：椭圆有五个自由度（心 2 + 角 1 + 两个半轴），
// 判定口径也不同——找圆判直径一条就够，椭圆要判长半轴、短半轴，还要判**长短轴之比**（圆度）。
// 那个比值才是现场真正要的：冲压件回弹、注塑件收缩、镜片装夹变形，都表现为「尺寸还在公差里，
// 但它不圆了」。把它塞进找圆会让找圆的参数面板多出一半用不上的项。
//
// ROI 形状借用 **rect2**（中心 / 角度 / 两个半长）：这与 HALCON 的椭圆参数逐项同构
//（Row / Column / Phi / Radius1 / Radius2），界面上画出来是个旋转矩形，
// 用户把它理解成「椭圆的外接矩形」即可——长短半轴就是矩形的两个半长。
struct EllipseRoi { double dRow = 200, dCol = 200, dPhi = 0, dRadius1 = 80, dRadius2 = 50; };

// 20261031 ZJH 找椭圆的参数：规格声明、校验后写进成员、方案 JSON 存取
class FindEllipseParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，不跑也能问）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写入：失败时成员不动、pErr 带原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写进方案 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从方案 JSON 恢复（走 fromSet 同一套校验）

    QString    imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键
    EllipseRoi roi() const { return m_roi; }                 // 20261031 ZJH 期望椭圆（参考坐标系）
    double     measureLength1() const { return m_dLen1; }    // 20261031 ZJH 量测半长（沿法向）
    double     measureLength2() const { return m_dLen2; }    // 20261031 ZJH 量测半宽（沿切向）
    int        numMeasures() const { return m_nNumMeasures; }  // 20261031 ZJH 量测扇区个数
    double     sigma() const { return m_dSigma; }              // 20261031 ZJH 提边平滑 σ
    double     threshold() const { return m_dThreshold; }      // 20261031 ZJH 边幅值阈值
    QString    transition() const { return m_strTransition; }  // 20261031 ZJH 边极性：all / positive / negative
    double     minScore() const { return m_dMinScore; }        // 20261031 ZJH 拟合分数下限
    double     distanceThreshold() const { return m_dDistanceThreshold; }  // 20261031 ZJH RANSAC 距离阈值（px）
    int        randSeed() const { return m_nRandSeed; }                    // 20261031 ZJH RANSAC 随机种子
    QString    interpolation() const { return m_strInterpolation; }        // 20261031 ZJH 量测插值方式

    double     radius1Min() const { return m_dRadius1Min; }                // 20261031 ZJH 判定：长半轴下限
    double     radius1Max() const { return m_dRadius1Max; }                // 20261031 ZJH 判定：长半轴上限
    double     radius2Min() const { return m_dRadius2Min; }                // 20261031 ZJH 判定：短半轴下限
    double     radius2Max() const { return m_dRadius2Max; }                // 20261031 ZJH 判定：短半轴上限
    double     ratioMin() const { return m_dRatioMin; }                    // 20261031 ZJH 判定：圆度比下限
    double     ratioMax() const { return m_dRatioMax; }                    // 20261031 ZJH 判定：圆度比上限

private:
    QString    m_strImageFrom = QStringLiteral("图像源.image");               // 20261031 ZJH 缺省读图像源的原图
    EllipseRoi m_roi;  // 20261031 ZJH 期望椭圆，缺省值见结构体
    double     m_dLen1 = 20.0, m_dLen2 = 5.0;  // 20261031 ZJH 量测半长 / 半宽（px）
    int        m_nNumMeasures = 30;            // 20261031 ZJH 量测扇区个数
    // 20260913 ZJH 缺省与找圆逐项对齐（sigma=1.0 / distance_threshold=3.5 / rand_seed=42 / bilinear），
    // 现场把两个节点换着用时不会因为隐藏缺省不同而读出不一样的数
    double     m_dSigma = 1.0, m_dThreshold = 20.0;
    QString    m_strTransition = QStringLiteral("all");  // 20261031 ZJH 边极性，缺省两种都认
    double     m_dMinScore = 0.5, m_dDistanceThreshold = 3.5;  // 20261031 ZJH 拟合分数下限 / RANSAC 距离阈值
    int        m_nRandSeed = 42;  // 20261031 ZJH RANSAC 随机种子
    QString    m_strInterpolation = QStringLiteral("bilinear");  // 20261031 ZJH 量测插值，缺省双线性
    // 20260913 ZJH 哨兵纪律：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵
    double     m_dRadius1Min = -1e9, m_dRadius1Max = 1e9;
    double     m_dRadius2Min = -1e9, m_dRadius2Max = 1e9;        // 20261031 ZJH 短半轴上下限，缺省不限
    double     m_dRatioMin = -1e9, m_dRatioMax = 1e9;            // 20261031 ZJH 圆度比上下限，缺省不限
};

}   // namespace quartz::tools
