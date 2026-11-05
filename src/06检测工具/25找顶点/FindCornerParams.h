#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6b 找顶点（缺口存档 A-11）。在**两条边**上各拟合一条直线，求交点作为顶点，
// 同时给出两条边各自的角度与顶点的夹角。
//
// **为什么不用 points_foerstner / corner_response**（缺口存档列的是这两个算子，这里有意换法，
// 理由写在这里而不是只留在提交信息里）：那两个是**灰度结构**角点检测器，输出的是「图上哪些点
// 看起来像角」，没有边的归属、没有夹角、对纹理和反光极其敏感，而且没有一个能让现场调的物理量
//（阈值调的是响应强度，不是「这条边在哪」）。对标的海康「顶点查找」、创科「检测顶点」都是
// 两边求交这一套，基恩士的交点工具同理——因为产线上要的顶点必定是**两条已知边的交点**，
// 而不是「图上最像角的那个像素」。两边求交还天然是亚像素的（两条线各自由几十个亚像素边点拟合），
// 精度比角点响应高一个量级。灰度角点那条路留给将来真的要「找一堆未知角点」的场合（A-12 路径提取之类）。
//
// 与「两个拟合直线节点 + 几何运算求交」的分工：那条路能得到同样的交点，但要摆三个节点、
// 跨节点引用两组坐标，且夹角要自己算。本节点是那条路的成品封装——现场最常见的一种组合，
// 值得一个节点。要量的是边本身（长度、直线度）时仍然用拟合直线。
struct CornerRoi { double dRow = 100, dCol = 100, dPhi = 0, dLen1 = 60, dLen2 = 20; };

// 20261031 ZJH 找顶点的参数：规格声明、校验后写进成员、方案 JSON 存取
class FindCornerParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，不跑也能问）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写入：失败时成员不动、pErr 带原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写进方案 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从方案 JSON 恢复（走 fromSet 同一套校验）

    QString   imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键
    CornerRoi roiA() const { return m_roiA; }               // 20261031 ZJH 边1 的搜索框（参考坐标系）
    CornerRoi roiB() const { return m_roiB; }               // 20261031 ZJH 边2 的搜索框（参考坐标系）
    double    measureWidth() const { return m_dMeasureWidth; }  // 20261031 ZJH 量测切向半宽（沿边方向）
    int       numMeasures() const { return m_nNumMeasures; }    // 20261031 ZJH 每条边的扇区个数
    double    sigma() const { return m_dSigma; }                // 20261031 ZJH 提边平滑 σ
    double    threshold() const { return m_dThreshold; }        // 20261031 ZJH 边幅值阈值
    QString   transition() const { return m_strTransition; }    // 20261031 ZJH 边极性：all / positive / negative
    double    minScore() const { return m_dMinScore; }          // 20261031 ZJH 拟合分数下限
    double    distanceThreshold() const { return m_dDistanceThreshold; }  // 20261031 ZJH RANSAC 距离阈值（px）
    int       randSeed() const { return m_nRandSeed; }                    // 20261031 ZJH RANSAC 随机种子
    QString   interpolation() const { return m_strInterpolation; }        // 20261031 ZJH 量测插值方式

    double    angleRef() const { return m_dAngleRef; }                    // 20261031 ZJH 判定：夹角参考（度）
    double    angleTol() const { return m_dAngleTol; }                    // 20261031 ZJH 判定：夹角容差（度），1e9 = 不判
    // 20261027 ZJH A2-a2a（设计 docs/superpowers/specs/2026-10-27-quartz-a2-ai-corner-design.md）：边点从哪来——caliper（metrology 卡尺，缺省、原样）/ ai（HALCON 自带的边缘模型）
    QString   edgeSource() const { return m_strEdgeSource; }
    double    edgeConfidence() const { return m_dEdgeConfidence; }   // 20261027 ZJH AI 边缘的置信度下限
    QString   device() const { return m_strDevice; }                 // 20261027 ZJH AI 推理设备 auto / cpu / gpu
    bool      emitBase() const { return m_bEmitBase; }               // 20261027 ZJH A2 评审严重 1：发不发基准

private:
    QString   m_strImageFrom = QStringLiteral("图像源.image");          // 20261031 ZJH 缺省读图像源的原图
    // 20260913 ZJH 两个框的缺省摆成一个直角：A 沿列（phi=0）、B 沿行（phi=π/2），
    // 交点在 (100, 100) 附近。拖进流程里就已经是个能跑的直角顶点，不必从零开始摆
    CornerRoi m_roiA{100.0, 160.0, 0.0, 50.0, 20.0};
    CornerRoi m_roiB{160.0, 100.0, 1.5707963267948966, 50.0, 20.0};  // 20261031 ZJH 边2：沿行方向（phi = π/2）
    double    m_dMeasureWidth = 5.0;  // 20261031 ZJH 量测切向半宽（px）
    int       m_nNumMeasures = 30;    // 20261031 ZJH 每条边的扇区个数
    double    m_dSigma = 1.0, m_dThreshold = 20.0;                   // 20261031 ZJH 平滑 σ / 边幅值阈值
    QString   m_strTransition = QStringLiteral("all");               // 20261031 ZJH 边极性，缺省两种都认
    double    m_dMinScore = 0.5, m_dDistanceThreshold = 3.5;         // 20261031 ZJH 拟合分数下限 / RANSAC 距离阈值
    int       m_nRandSeed = 42;  // 20261031 ZJH RANSAC 随机种子
    QString   m_strInterpolation = QStringLiteral("bilinear");       // 20261031 ZJH 量测插值，缺省双线性
    // 20260913 ZJH 夹角判定：参考角缺省 90°（绝大多数顶点是直角），容差 1e9 = 不判
    double    m_dAngleRef = 90.0, m_dAngleTol = 1e9;
    QString   m_strEdgeSource = QStringLiteral("caliper");   // 20261027 ZJH A2-a2a 缺省卡尺（旧方案没有这个键 = 卡尺）
    double    m_dEdgeConfidence = 0.8;                      // 20261027 ZJH 置信度下限（评审重要 4：0.5 = 不滤）
    QString   m_strDevice = QStringLiteral("auto");          // 20261027 ZJH 推理设备
    bool      m_bEmitBase = false;                          // 20261027 ZJH 发不发基准（缺省不发：老方案行为不变）
};

}   // namespace quartz::tools
