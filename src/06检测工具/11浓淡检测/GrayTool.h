#pragma once
#include "GrayParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 浓淡检测（T1 设计 §5.1）：ROI 内灰度统计，五个统计量全出，statistic 选中的那个同时写进 value
class GrayTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Gray"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("浓淡检测"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return GrayParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    GrayParams m_params;
};
}
