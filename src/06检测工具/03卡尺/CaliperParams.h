#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
struct Rect2 { double dRow = 256, dCol = 320, dPhi = 0, dLen1 = 100, dLen2 = 10; };
// 20260903 ZJH 卡尺参数（S1 设计 §3.3）：量测矩形（参考图坐标）、边提取参数、取对方式、限值
class CaliperParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString imageFrom() const { return m_strImageFrom; }
    Rect2   roi() const { return m_roi; }
    double  sigma() const { return m_dSigma; }
    double  threshold() const { return m_dThreshold; }
    QString transition() const { return m_strTransition; }
    QString pairSelect() const { return m_strPairSelect; }
    // 20260910 ZJH T2 P1：量测模式 pairs=边对量宽（measure_pairs）/ pos=单边找位（measure_pos）
    QString mode() const { return m_strMode; }
    // 20260910 ZJH 单边模式的取边方式 first/last/strongest；strongest 是本项目自己挑的（HALCON 的 Select 没有这一档）
    QString edgeSelect() const { return m_strEdgeSelect; }
    // 20260910 ZJH gen_measure_rectangle2 的 Interpolation：nearest_neighbor / bilinear / bicubic
    QString interpolation() const { return m_strInterpolation; }
    double  min() const { return m_dMin; }
    double  max() const { return m_dMax; }
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    Rect2   m_roi;
    double  m_dSigma = 1.0, m_dThreshold = 20.0;
    QString m_strTransition = QStringLiteral("all"), m_strPairSelect = QStringLiteral("widest");
    // 20260910 ZJH 缺省保持老行为：边对量宽 + 首边 + 最近邻插值，老配方（没有这三个键）加载后跑出来的结果一个字都不变
    QString m_strMode = QStringLiteral("pairs"), m_strEdgeSelect = QStringLiteral("first"), m_strInterpolation = QStringLiteral("nearest_neighbor");
    double  m_dMin = -1e9, m_dMax = 1e9;
};
}
