#pragma once
#include "DlNode.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QStringList>
#include <QVector>

namespace quartz::tools {

// 20260930 ZJH P7d 深度学习分割的参数（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md 裁定 P7-b / P7-f）：
// 共用五个（交付包、设备、检测区域、检测框、输入图，见 DlNode.h）+ 最小区域（碎点不计）+ 判定一个（缺陷面积上限，一个上限管全部缺陷类）
class DlSegmentParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并装入参数，可选收钳位记录
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走同一条校验
    const dl::DlCommonParams& common() const { return m_common; }  // 20261031 ZJH 共用参数：交付包、设备、区域、输入图
    double minRegion() const { return m_dMinRegion; }              // 20261031 ZJH 最小区域（平方像素）
    double areaMax() const { return m_dAreaMax; }                  // 20261031 ZJH 每个缺陷类的面积上限
private:
    dl::DlCommonParams m_common;      // 共用参数
    double m_dMinRegion = 0.0;        // 最小区域（原图 px²）：比它小的连通块不计
    double m_dAreaMax = 0.0;          // 每个缺陷类的面积上限（原图 px²）：0 = 一个缺陷像素都不许有
};

}   // namespace quartz::tools
