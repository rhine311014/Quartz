#pragma once
#include "DlNode.h"
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QStringList>
#include <QVector>

namespace quartz::tools {

// 20260930 ZJH P7b 深度学习分类的参数（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md 裁定 P7-b / P7-f）：
// 共用五个（交付包、设备、检测区域、检测框、输入图，见 DlNode.h）+ 判定两个（合格类别、置信度下限）
class DlClassifyParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并装入参数，可选收钳位记录
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走同一条校验
    const dl::DlCommonParams& common() const { return m_common; }  // 20261031 ZJH 共用参数：交付包、设备、区域、输入图
    QStringList okClasses() const { return m_lstOkClasses; }   // 拆开的合格类别；空 = 包里的第一个类别
    double confidenceMin() const { return m_dConfidenceMin; }  // 20261031 ZJH 置信度下限，0 = 只看类别
private:
    dl::DlCommonParams m_common;          // 共用参数
    QString     m_strOkClasses;           // 合格类别原文（存盘照原样）
    QStringList m_lstOkClasses;           // 按逗号 / 顿号 / 分号拆开、去掉首尾空白
    double      m_dConfidenceMin = 0.0;   // 置信度下限：0 = 只看类别
};

}   // namespace quartz::tools
