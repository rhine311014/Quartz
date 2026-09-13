#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6b 卡尺阵列（缺口存档 A-15）。沿一条**线**或一段**圆弧**均匀布 N 个卡尺，
// 每个卡尺的量测方向**垂直于路径**（圆弧上就是径向），逐点量同一种特征，再把 N 个读数做统计。
//
// 与单个卡尺的分工，一句话：单卡尺回答「这一处是多少」，本节点回答「这一圈/这一条上均匀不均匀」。
// 现场要的往往是后者——缝宽沿焊缝的一致性、连接器引脚宽度的齐整度、O 形圈沿圆周的壁厚、
// 晶圆划片道在多个位置的宽度。这些用单卡尺只能一处一处摆，摆二十个节点既难维护又没有统一的统计口径。
//
// **不要与单卡尺的 distances 输出混淆**：那一个是「一条扫描线上依次遇到的多对边」（齿距、栅格），
// 量的是**沿扫描方向**的间隔；本节点是「N 条互相平行/放射的扫描线，每条各量一次」，
// 量的是**垂直于路径**的尺寸在不同位置的分布。两者解决的问题不同，都要留着。
//
// 判定给四条，合起来正好覆盖「均匀性检查」的完整口径：
//   最小值下限（有没有哪一处太窄）、最大值上限（有没有哪一处太宽）、
//   极差上限（整体齐不齐——这一条才是均匀性本身）、量到个数下限（有没有哪几处根本没量到）。
class CaliperArrayParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString pathKind() const { return m_strPathKind; }
    // line：路径两端点（参考图坐标，跟随基准）
    double  lineRow1() const { return m_dLineRow1; }
    double  lineCol1() const { return m_dLineCol1; }
    double  lineRow2() const { return m_dLineRow2; }
    double  lineCol2() const { return m_dLineCol2; }
    // arc：圆心、半径、起止角（度）
    double  arcRow() const { return m_dArcRow; }
    double  arcCol() const { return m_dArcCol; }
    double  arcRadius() const { return m_dArcRadius; }
    double  arcAngleStartDeg() const { return m_dArcAngleStartDeg; }
    double  arcAngleEndDeg() const { return m_dArcAngleEndDeg; }

    int     count() const { return m_nCount; }
    double  measureLength1() const { return m_dLen1; }   // 沿量测方向（垂直路径）的搜索半长
    double  measureLength2() const { return m_dLen2; }   // 沿路径方向的半宽（每个卡尺"多厚"）
    double  sigma() const { return m_dSigma; }
    double  threshold() const { return m_dThreshold; }
    QString transition() const { return m_strTransition; }
    QString mode() const { return m_strMode; }           // pairs=量宽 / pos=量边位置
    QString pairSelect() const { return m_strPairSelect; }
    QString edgeSelect() const { return m_strEdgeSelect; }
    QString interpolation() const { return m_strInterpolation; }

    double  valueMin() const { return m_dValueMin; }
    double  valueMax() const { return m_dValueMax; }
    double  rangeMax() const { return m_dRangeMax; }
    int     countMin() const { return m_nCountMin; }
    int     maxOverlay() const { return m_nMaxOverlay; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strPathKind = QStringLiteral("line");
    double  m_dLineRow1 = 100.0, m_dLineCol1 = 60.0, m_dLineRow2 = 100.0, m_dLineCol2 = 340.0;
    double  m_dArcRow = 200.0, m_dArcCol = 200.0, m_dArcRadius = 100.0;
    double  m_dArcAngleStartDeg = 0.0, m_dArcAngleEndDeg = 360.0;
    int     m_nCount = 10;
    double  m_dLen1 = 30.0, m_dLen2 = 5.0;
    double  m_dSigma = 1.0, m_dThreshold = 20.0;
    QString m_strTransition = QStringLiteral("all");
    QString m_strMode = QStringLiteral("pairs");
    QString m_strPairSelect = QStringLiteral("widest");
    QString m_strEdgeSelect = QStringLiteral("first");
    // 20260913 ZJH 缺省双线性，与 A2-T3 给卡尺/找圆/拟合直线定下的口径一致：量测框几乎必然带角度
    //（阵列里除了少数几个，其余每个卡尺的方向都不是轴对齐的），最近邻会把亚像素信息抹平
    QString m_strInterpolation = QStringLiteral("bilinear");
    // 20260913 ZJH 哨兵纪律：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵
    double  m_dValueMin = -1e9, m_dValueMax = 1e9, m_dRangeMax = 1e9;
    int     m_nCountMin = 0;
    int     m_nMaxOverlay = 100;
};

}   // namespace quartz::tools
