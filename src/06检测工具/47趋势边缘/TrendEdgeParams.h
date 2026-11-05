#pragma once
#include "CaliperPath.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include "TrendAnalysis.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::tools {

// 20260930 ZJH P8a 趋势边缘的参数（设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md 裁定 P8-a … P8-c）：
// 路径与卡尺同卡尺阵列（沿线 / 圆弧均布、量测方向垂直于路径、单边找位）；走势三个（基准、偏离容差、缺陷最短点数）；判定四条
class TrendEdgeParams {
public:
    TrendEdgeParams();   // 路径缺省与 specs() 里的缺省一致（没 applyParams 就 save 也不会写出两端点重合的路径）
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并装入参数，可选收钳位记录
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走同一条校验

    QString imageFrom() const { return m_strImageFrom; }         // 20261031 ZJH 输入图键
    const CaliperPathSpec& path() const { return m_path; }       // 路径、卡尺个数、搜索半长 / 半宽（参考系）
    bool    fullCircle() const;                                   // 圆弧路径且整圈（缺陷段与突变跨接缝相连）
    double  sigma() const { return m_dSigma; }                    // 20261031 ZJH 平滑 σ
    double  threshold() const { return m_dThreshold; }            // 20261031 ZJH 边幅值阈值
    QString transition() const { return m_strTransition; }        // 20261031 ZJH 边极性 all / positive / negative
    QString edgeSelect() const { return m_strEdgeSelect; }        // 20261031 ZJH 取边 first / last / strongest
    QString interpolation() const { return m_strInterpolation; }  // 20261031 ZJH 量测插值档
    trend::RefMode reference() const { return m_eReference; }     // 20261031 ZJH 基准：拟合或中位数
    double  deviationTol() const { return m_dDeviationTol; }      // 20261031 ZJH 偏离容差（px）
    int     defectLenMin() const { return m_nDefectLenMin; }      // 20261031 ZJH 缺陷段最少几个偏离的点
    double  deviationMax() const { return m_dDeviationMax; }      // 20261031 ZJH 最大偏离上限，1e9 = 不判
    double  jumpMax() const { return m_dJumpMax; }                // 20261031 ZJH 最大突变上限，1e9 = 不判
    int     defectCountMax() const { return m_nDefectCountMax; }  // 20261031 ZJH 缺陷段数上限
    int     countMin() const { return m_nCountMin; }              // 20261031 ZJH 量到个数下限，0 = 不判
    int     maxOverlay() const { return m_nMaxOverlay; }          // 20261031 ZJH 点数超过它就不画每个量测框

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");   // 输入图键
    CaliperPathSpec m_path;                                    // 路径与卡尺（缺省见 specs()）
    double  m_dSigma = 1.0;                                    // 平滑 σ
    double  m_dThreshold = 20.0;                               // 边幅值阈值
    QString m_strTransition = QStringLiteral("all");           // 边极性（measure_pos 只认 all / positive / negative）
    QString m_strEdgeSelect = QStringLiteral("first");         // 取边：首边 / 末边 / 最强
    QString m_strInterpolation = QStringLiteral("bilinear");   // 插值（量测框几乎都带角度，缺省双线性）
    trend::RefMode m_eReference = trend::RefMode::Fit;         // 基准：拟合 / 中位数
    double  m_dDeviationTol = 2.0;                             // 偏离容差（px）
    int     m_nDefectLenMin = 2;                               // 缺陷段最少几个偏离的点
    // 20260930 ZJH 哨兵纪律：varDefault 是 1e9 时 varMax 必须原样等于哨兵（不判）
    double  m_dDeviationMax = 1e9;                             // 最大偏离上限
    double  m_dJumpMax = 1e9;                                  // 最大突变上限
    int     m_nDefectCountMax = 0;                             // 缺陷段数上限（缺省 0：有一段就 NG）
    int     m_nCountMin = 0;                                   // 量到个数下限（0 = 不判）
    int     m_nMaxOverlay = 60;                                // 卡尺数超过它就不画每个框
};

}   // namespace quartz::tools
