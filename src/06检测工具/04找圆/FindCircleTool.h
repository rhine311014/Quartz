#pragma once
#include "FindCircleParams.h"
#include "ITool.h"
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 找圆（S1 设计 §3.4）：metrology 模型缓存在算子里（图幅变了才重建），每轮清掉对象、按基准系变换后的圆心重新加一个
class FindCircleTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("FindCircle"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("找圆"); }
    QString category() const override { return QStringLiteral("测量"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return FindCircleParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override { return m_params.fromSet(params, pErr); }
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    FindCircleParams              m_params;
    HalconCpp::HMetrologyModel    m_model;
    bool                          m_bModelReady = false;
    Hlong                         m_nModelWidth = 0, m_nModelHeight = 0;
};
}
