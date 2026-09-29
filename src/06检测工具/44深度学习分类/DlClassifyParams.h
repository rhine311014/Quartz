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
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    const dl::DlCommonParams& common() const { return m_common; }
    QStringList okClasses() const { return m_lstOkClasses; }   // 拆开的合格类别；空 = 包里的第一个类别
    double confidenceMin() const { return m_dConfidenceMin; }
private:
    dl::DlCommonParams m_common;          // 共用参数
    QString     m_strOkClasses;           // 合格类别原文（存盘照原样）
    QStringList m_lstOkClasses;           // 按逗号 / 顿号 / 分号拆开、去掉首尾空白
    double      m_dConfidenceMin = 0.0;   // 置信度下限：0 = 只看类别
};

}   // namespace quartz::tools
