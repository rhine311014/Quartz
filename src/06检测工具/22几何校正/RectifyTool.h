#pragma once
#include "RectifyParams.h"
#include "ITool.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {

// 20260913 ZJH M6a 几何校正（A-02）。与预处理的分工：预处理改灰度，本节点改几何。
// 三种模式与各自的用途见 RectifyParams.h 的头注。无状态：每轮只按参数与基准重采样一次
class RectifyTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("Rectify"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("几何校正"); }
    // 20260913 ZJH 与预处理同归「采集」：都处在链条前端、产出的是图而不是测量读数
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return RectifyParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    RectifyParams m_params;
};

}   // namespace quartz::tools
