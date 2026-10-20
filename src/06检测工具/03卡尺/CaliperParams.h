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
    // 20260913 ZJH M6b / U-06 调参辅助：是否输出灰度剖面与边候选列表（缺省关）。口径见 .cpp 的 op 注释
    bool    outputProfile() const { return m_bOutputProfile; }
    double  min() const { return m_dMin; }
    double  max() const { return m_dMax; }
    // 20261021 ZJH Q16a-P2：节距判定（最小节距 ≥ pitchMinMin、最大节距 ≤ pitchMaxMax；缺省 ∓1e9 = 不判）
    double  pitchMinMin() const { return m_dPitchMinMin; }
    double  pitchMaxMax() const { return m_dPitchMaxMax; }
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    Rect2   m_roi;
    double  m_dSigma = 1.0, m_dThreshold = 20.0;
    QString m_strTransition = QStringLiteral("all"), m_strPairSelect = QStringLiteral("widest");
    // 20260910 ZJH 缺省：边对量宽 + 首边。20260912 ZJH A2-T3：插值缺省由最近邻改双线性（精度依据见 .cpp）
    QString m_strMode = QStringLiteral("pairs"), m_strEdgeSelect = QStringLiteral("first");
    // 20260912 ZJH A2-T3：成员缺省与 specs() 的 varDefault 同步改成 bilinear（理由见 CaliperParams.cpp 的 ip 注释）
    QString m_strInterpolation = QStringLiteral("bilinear");
    bool    m_bOutputProfile = false;   // 20260913 ZJH U-06：缺省关，产线上没人看、白占结果表
    double  m_dMin = -1e9, m_dMax = 1e9;
    double  m_dPitchMinMin = -1e9, m_dPitchMaxMax = 1e9;   // 20261021 ZJH Q16a-P2：与 specs() 缺省一致（不判）
};
}
