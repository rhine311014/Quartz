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

class ContourDefectParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString   imageFrom() const { return m_strImageFrom; }
    QString   shape() const { return m_strShape; }            // line / circle
    DefectRoi roi() const { return m_roi; }
    double    edgeAlpha() const { return m_dEdgeAlpha; }
    double    edgeLow() const { return m_dEdgeLow; }
    double    edgeHigh() const { return m_dEdgeHigh; }
    double    minContourLength() const { return m_dMinContourLength; }
    int       timeoutMs() const { return m_nTimeoutMs; }   // 20260929 ZJH edges_sub_pix 单帧上限（毫秒）；0 = 自动（10 s 兜底）
    QString   fitAlgorithm() const { return m_strFitAlgorithm; }
    double    tolerance() const { return m_dTolerance; }
    int       gapMax() const { return m_nGapMax; }
    // 20260916 ZJH M6e P3（书 10.3.2 轮廓的连接）：碎片怎么接回一条
    QString   joinMode() const { return m_strJoinMode; }
    double    joinGap() const { return m_dJoinGap; }
    double    minDefectLength() const { return m_dMinDefectLength; }
    int       maxOverlay() const { return m_nMaxOverlay; }

    double    outwardMax() const { return m_dOutwardMax; }
    double    inwardMax() const { return m_dInwardMax; }
    double    countMax() const { return m_dCountMax; }
    double    lengthMax() const { return m_dLengthMax; }

    // 20260913 ZJH 稳健算法名**三种形状各不相同**（HALCON 26.05 已核实）：
    // 线 tukey/huber（regression 非稳健）、圆 atukey/geotukey（algebraic/geometric 非稳健）。
    // 照着线的名字给圆填 tukey 会被 HALCON 直接拒绝，而那是运行期异常、整个节点记 Failed（故障色）；
    // 参数层按形状分表拦下来，现场当场能改回来
    static const QStringList& algorithmsFor(const QString& strShape);

private:
    QString   m_strImageFrom = QStringLiteral("图像源.image");
    QString   m_strShape = QStringLiteral("line");
    DefectRoi m_roi;
    double    m_dEdgeAlpha = 1.0, m_dEdgeLow = 20.0, m_dEdgeHigh = 40.0;
    double    m_dMinContourLength = 10.0;
    int       m_nTimeoutMs = 0;   // 20260929 ZJH 0 = 自动（10 秒兜底）
    QString   m_strFitAlgorithm = QStringLiteral("tukey");
    double    m_dTolerance = 1.0;
    int       m_nGapMax = 2;
    QString   m_strJoinMode = QStringLiteral("adjacent");
    double    m_dJoinGap = 10.0;
    double    m_dMinDefectLength = 3.0;
    int       m_nMaxOverlay = 100;
    // 20260913 ZJH 哨兵纪律：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵
    double    m_dOutwardMax = 1e9, m_dInwardMax = 1e9, m_dCountMax = 1e9, m_dLengthMax = 1e9;
};

}   // namespace quartz::tools
