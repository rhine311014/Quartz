#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6c 轮廓缺陷（缺口存档 A-17）。提亚像素轮廓 → 稳健拟合理想几何 →
// 逐点算**有符号**残差 → 把连续超差的点并成缺陷段。回答的是「哪儿缺了一块、缺多深」，
// 而拟合直线/找圆给的是拟合参数、M6b 起另给直线度与圆度两个**聚合**残差。
// 同一条边上一处 3 px 的缺口会让直线度变成 3.x，而本节点报的是「一个缺陷、深 3.0、长 5 px」。
//
// **为什么不引用上游的拟合结果**：算缺陷要的是**实测轮廓点**，而拟合直线/找圆/找椭圆导出的是
// 拟合参数（几个数），不是点序列。要改成导出点序列是另一件事，本节点自己提边。
struct DefectRoi { double dRow = 200, dCol = 200, dPhi = 0, dLen1 = 100, dLen2 = 20; };

// 20261031 ZJH 轮廓缺陷的参数：规格声明、校验后写进成员、方案 JSON 存取
class ContourDefectParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，不跑也能问）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写入：失败时成员不动、pErr 带原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写进方案 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从方案 JSON 恢复（走 fromSet 同一套校验）

    QString   imageFrom() const { return m_strImageFrom; }    // 20261031 ZJH 输入图键
    QString   shape() const { return m_strShape; }            // line / circle
    DefectRoi roi() const { return m_roi; }                   // 20261031 ZJH 检测区域（参考坐标系）
    double    edgeAlpha() const { return m_dEdgeAlpha; }      // 20261031 ZJH 提边平滑（edges_sub_pix 的 Alpha）
    double    edgeLow() const { return m_dEdgeLow; }          // 20261031 ZJH 提边低阈值
    double    edgeHigh() const { return m_dEdgeHigh; }        // 20261031 ZJH 提边高阈值
    double    minContourLength() const { return m_dMinContourLength; }  // 20261031 ZJH 最短轮廓（px），短于它当噪声丢
    int       timeoutMs() const { return m_nTimeoutMs; }   // 20260929 ZJH edges_sub_pix 单帧上限（毫秒）；0 = 自动（10 s 兜底）
    QString   fitAlgorithm() const { return m_strFitAlgorithm; }        // 20261031 ZJH 拟合算法名
    double    tolerance() const { return m_dTolerance; }                // 20261031 ZJH 缺陷容差（px）
    int       gapMax() const { return m_nGapMax; }                      // 20261031 ZJH 并段时允许断开的点数
    // 20260916 ZJH M6e P3（书 10.3.2 轮廓的连接）：碎片怎么接回一条
    QString   joinMode() const { return m_strJoinMode; }
    double    joinGap() const { return m_dJoinGap; }                    // 20261031 ZJH 连接最大间距（px）
    double    minDefectLength() const { return m_dMinDefectLength; }    // 20261031 ZJH 最短缺陷（px），短于它的段丢掉
    int       maxOverlay() const { return m_nMaxOverlay; }              // 20261031 ZJH 叠加上限：最多画几个缺陷标记

    double    outwardMax() const { return m_dOutwardMax; }              // 20261031 ZJH 判定：毛刺高度上限
    double    inwardMax() const { return m_dInwardMax; }                // 20261031 ZJH 判定：缺口深度上限
    double    countMax() const { return m_dCountMax; }                  // 20261031 ZJH 判定：缺陷个数上限
    double    lengthMax() const { return m_dLengthMax; }                // 20261031 ZJH 判定：最长缺陷上限

    // 20260913 ZJH 稳健算法名**三种形状各不相同**（HALCON 26.05 已核实）：
    // 线 tukey/huber（regression 非稳健）、圆 atukey/geotukey（algebraic/geometric 非稳健）。
    // 照着线的名字给圆填 tukey 会被 HALCON 直接拒绝，而那是运行期异常、整个节点记 Failed（故障色）；
    // 参数层按形状分表拦下来，现场当场能改回来
    static const QStringList& algorithmsFor(const QString& strShape);

private:
    QString   m_strImageFrom = QStringLiteral("图像源.image");  // 20261031 ZJH 缺省读图像源的原图
    QString   m_strShape = QStringLiteral("line");           // 20261031 ZJH 理想几何，缺省直线
    DefectRoi m_roi;              // 20261031 ZJH 检测区域，缺省值见结构体
    double    m_dEdgeAlpha = 1.0, m_dEdgeLow = 20.0, m_dEdgeHigh = 40.0;  // 20261031 ZJH 提边平滑 / 低阈值 / 高阈值
    double    m_dMinContourLength = 10.0;                    // 20261031 ZJH 最短轮廓（px）
    int       m_nTimeoutMs = 0;   // 20260929 ZJH 0 = 自动（10 秒兜底）
    QString   m_strFitAlgorithm = QStringLiteral("tukey");   // 20261031 ZJH 拟合算法，缺省直线的 tukey
    double    m_dTolerance = 1.0;  // 20261031 ZJH 缺陷容差（px）
    int       m_nGapMax = 2;       // 20261031 ZJH 允许断开点数
    QString   m_strJoinMode = QStringLiteral("adjacent");    // 20261031 ZJH 碎片连接方式，缺省端点相邻
    double    m_dJoinGap = 10.0;   // 20261031 ZJH 连接最大间距（px）
    double    m_dMinDefectLength = 3.0;                      // 20261031 ZJH 最短缺陷（px）
    int       m_nMaxOverlay = 100;  // 20261031 ZJH 叠加上限
    // 20260913 ZJH 哨兵纪律：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵
    double    m_dOutwardMax = 1e9, m_dInwardMax = 1e9, m_dCountMax = 1e9, m_dLengthMax = 1e9;
};

}   // namespace quartz::tools
