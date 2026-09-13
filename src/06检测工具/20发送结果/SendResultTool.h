#pragma once
// 20260913 ZJH M4-P5 Task17：发送结果算子（A-42）。按模板拼报文并经通道发出。
// 只产载荷——起止符与校验归通道的协议加，见 SendResultParams.h 的职责分界注释
#include "ITool.h"
#include "SendResultParams.h"
namespace quartz::tools {
class SendResultTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("SendResult"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("发送结果"); }
    QString category() const override { return QStringLiteral("通信"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return SendResultParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    SendResultParams m_params;
};
}
