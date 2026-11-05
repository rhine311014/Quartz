// 20261021 ZJH Q16a-P4（设计 R4，取舍 A-f / A-g）：数据历史的参数——吃一个上游数值（节点.字段），环形缓冲出滑窗统计（MERLIC Determine Data History）
#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace quartz::tools {

// 20260903 ZJH 参数声明与「ParamSet 到成员」的映射单独一对文件（06检测工具 README 的分工）：算法文件里不出现字符串键
class DataHistoryParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并装入参数，可选收钳位记录
    void toJson(QJsonObject& o) const;                     // 20261031 ZJH 参数写成 JSON
    void fromJson(const QJsonObject& o);                   // 20261031 ZJH 从 JSON 读回，走同一条校验
    QString valueFrom() const { return m_strValueFrom; }   // 20261021 ZJH 上游字段「节点.字段」
    int     bufferSize() const { return m_nBufferSize; }   // 20261021 ZJH 最多留几个样本
    double  goodMin() const { return m_dGoodMin; }         // 20261021 ZJH 「好」的区间（算良率）
    double  goodMax() const { return m_dGoodMax; }             // 20261031 ZJH 「好」的区间上限
    int     resetRequest() const { return m_nResetRequest; }   // 20261021 ZJH 清空计数器（变了就清空一次）
    int     minSamples() const { return m_nMinSamples; }   // 20261021 ZJH 攒够几个才判
    double  meanMin() const { return m_dMeanMin; }         // 20261021 ZJH 判定：均值范围
    double  meanMax() const { return m_dMeanMax; }         // 20261031 ZJH 判定：均值上限
    double  stddevMax() const { return m_dStddevMax; }     // 20261021 ZJH 判定：标准差上限（键按来源字段 stddev 起名，评审 B-I1）
    double  goodRatioMin() const { return m_dGoodRatioMin; }   // 20261021 ZJH 判定：良率下限（0–1）
private:
    QString m_strValueFrom;              // 20261021 ZJH 与 specs() 缺省一致（空 = 没接）
    int     m_nBufferSize = 100;         // 20261031 ZJH 缓冲长度，缺省 100
    double  m_dGoodMin = -1e9, m_dGoodMax = 1e9;  // 20261031 ZJH 良品区间，缺省不限
    int     m_nResetRequest = 0;                  // 20261031 ZJH 清空计数，缺省 0
    int     m_nMinSamples = 1;                    // 20261031 ZJH 攒够几个才判，缺省 1
    double  m_dMeanMin = -1e9, m_dMeanMax = 1e9;  // 20261031 ZJH 均值范围，缺省不判
    double  m_dStddevMax = 1e9;                   // 20261031 ZJH 标准差上限，缺省不判
    double  m_dGoodRatioMin = 0.0;                // 20261031 ZJH 良率下限，缺省 0 不判
};

}
