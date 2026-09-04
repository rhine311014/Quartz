#pragma once
#include "FitLineParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260905 ZJH 拟合直线（T1 设计 §5.3）：metrology 直线量测，模型缓存写法与找圆逐字一致（按图幅重建、每轮清空对象）
class FitLineTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FitLine"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("拟合直线"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FitLineParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FitLineParams                 m_params;
    HalconCpp::HMetrologyModel    m_model;
    bool                          m_bModelReady = false;
    Hlong                         m_nModelWidth = 0, m_nModelHeight = 0;
};
}
