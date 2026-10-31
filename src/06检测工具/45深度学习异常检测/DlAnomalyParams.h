#pragma once
#include "DlNode.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QStringList>
#include <QVector>

namespace quartz::tools {

// 20260930 ZJH P7c 深度学习异常检测的参数（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md 裁定 P7-b / P7-f）：
// 共用五个（交付包、设备、检测区域、检测框、输入图，见 DlNode.h）+ 判定一个（异常阈值：0 = 用交付包里的）
class DlAnomalyParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并装入参数，可选收钳位记录
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走同一条校验
    const dl::DlCommonParams& common() const { return m_common; }  // 20261031 ZJH 共用参数：交付包、设备、区域、输入图
    double threshold() const { return m_dThreshold; }   // 0 = 用交付包里的
private:
    dl::DlCommonParams m_common;      // 共用参数
    double m_dThreshold = 0.0;        // 异常阈值：分数 > 它判 NG；0 = 用交付包里的
};

}   // namespace quartz::tools
