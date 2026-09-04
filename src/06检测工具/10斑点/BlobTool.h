#pragma once
#include "BlobParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260904 ZJH 斑点（T1 设计 §5.1）：ROI 内阈值分割 + 连通域 + 面积筛选，产出个数/总面积/最大斑信息
class BlobTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Blob"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("斑点"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return BlobParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    BlobParams m_params;
};
}
