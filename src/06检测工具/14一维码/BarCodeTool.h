#pragma once
#include "BarCodeParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 一维码（T1 设计 §5.5，首个追溯类算子）：HBarCode 句柄建一次缓存在成员里（建模型比 SetBarCodeParam 贵得多），
// 参数每轮热改下发；读不到码/解码超时是产线上的正常 NG（Ok+ok=false），不是设备故障——Failed 只留给 HALCON 抛异常
class BarCodeTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("BarCode"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("一维码"); }
    QString category() const override { return QStringLiteral("追溯"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return BarCodeParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    BarCodeParams       m_params;
    HalconCpp::HBarCode m_model;
    bool                m_bModelReady = false;
};
}
